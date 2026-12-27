// Texture.cpp
// OZJ / OZT texture loading + OpenGL upload pipeline
//
// Entry points:
//   Texture_Load      @ 0x00529740  (280 lines) — load OZJ/OZT → GPU
//   Texture_Unload    @ 0x0052a050  ( 29 lines) — ref-counted free
//   GL_BindTextureSlot    @ 0x00511480  ( 15 lines) — cached glBindTexture
//   Texture_Draw2D    @ 0x005125a0  ( 51 lines) — textured screen quad
//   Texture_LoadFile  @ 0x00529130  (224 lines) — inner file-load worker
//
// ── TEXTURE SLOT TABLE ────────────────────────────────────────────────────────
//
//   Base: LegacyBitmapTable     stride: 0x38 bytes = 14 dwords per slot
//   Max:  ~256 slots (IDs 0 .. 0xFF used; HUD reaches 0xF9)
//
//   Slot layout (byte offsets within each 0x38-byte entry):
//     +0x00  byte   active           set to 0 on Texture_Unload
//     +0x20  float  width            pow-of-2 width uploaded to GL
//     +0x24  float  height           pow-of-2 height uploaded to GL
//     +0x28  byte   bpp              bytes-per-pixel (always 3 = RGB)
//     +0x2C  uint   gl_handle        glGenTextures result
//     +0x30  byte   ref_count        Texture_Load increments, Unload decrements
//     +0x34  ptr    pixels           malloc'd RGB pixel buffer
//
//   Helper addresses for per-slot fields:
//     LegacyBitmapTable  = slot[0].active
//     BitmapsWidth  = slot[0].width      (float)
//     BitmapsHeight  = slot[0].height     (float)
//     BitmapsBpp  = slot[0].bpp        (byte)
//     BitmapsGlHandle  = slot[0].gl_handle  (uint)
//     BitmapsRefCount  = slot[0].ref_count  (byte)
//     DAT_083a7cd4  = slot[0].pixels     (ptr)
//
//   Accessed as: (&BitmapsGlHandle)[id * 0xE]  (uint* stride = 4 → 0xE*4 = 0x38)
//                (&BitmapsBpp)[id * 0x38] (byte* stride = 1)
//
// ── GLOBAL STATE ──────────────────────────────────────────────────────────────
//
//   BoundTextureSlotCache   int   g_bound_texture_id   last texture bound (avoids redundant calls)
//   DAT_00561570   int   g_screen_height      used in Texture_Draw2D for Y-flip
//   m_dwUsedTextureMemory   int   g_vram_used          running tally of texture memory (bpp*w*h bytes)
//
// File decoding: stb_image, pinned in lib/stb. OZJ skips 24 bytes, OZT 4.
// JPEG is RGB top-down; legacy TGA is raw 32-bit BGRA, reversed to RGBA.
// Zero-filled power-of-two padding and GL_MAX_TEXTURE_SIZE apply to both.
//
// ── TEXTURE PATH MODES ────────────────────────────────────────────────────────
//
//   g_tex_ext_mode == 0  →  Standard mode:
//       Full path = Data2PathPrefix (base dir) + param_1 (filename)
//       SaveImage(id, extension, path, NULL, 0) handles the actual I/O.
//
//   g_tex_ext_mode != 0  →  Extension-swap mode (OZJ ↔ OZT):
//       Strips extension from filename up to the last '.'.
//       Appends DataPathPrefix (e.g. ".OZJ") for high-quality textures,
//       or TextureExtJpgStr (e.g. ".OZT") for low-quality / alternate.
//       Used to transparently switch texture quality level at runtime.
//
// ── COORDINATE SYSTEM (Texture_Draw2D) ───────────────────────────────────────
//
//   Screen Y is inverted: OpenGL origin is bottom-left.
//   top_gl_y = screen_height - screen_y
//   bot_gl_y = screen_height - screen_y - height
//
//   param_10 (scale_wh): if set, w and h are scaled via Screen_ToGLX / Screen_ToGLY
//   param_11 (scale_xy): if set, x and y are scaled
//   Scale factor: DAT_0056156c * ConvertXScaleBits  (set from ChangeDisplaySettings)
//
//   glBegin(6) = GL_QUAD_STRIP → draws 4 vertices (BL, BR, TL, TR) with texcoords
//
// ── GL CONSTANTS ──────────────────────────────────────────────────────────────
//   0xDE1  = GL_TEXTURE_2D
//   0x1907 = GL_RGB
//   0x1401 = GL_UNSIGNED_BYTE
//   0x2800 = GL_TEXTURE_MAG_FILTER    (param_3 in Texture_Load)
//   0x2801 = GL_TEXTURE_MIN_FILTER    (param_3)
//   0x2802 = GL_TEXTURE_WRAP_S        (param_4)
//   0x2803 = GL_TEXTURE_WRAP_T        (param_4)

#include "stdafx.h"
#include <deque>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <chrono>
#include "Gfx.h"
#include "ResourceTables.h"
#include "BufferedDraw.h"
#include "RenderState.h"
#include "Text.h"
#include "IWindow.h"
#include "IFileSystem.h"
#include "Texture.h"

#include "ImageCodec.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <cstdio>
#include <vector>

extern "C" { void DbgLogPublic(const char* msg); }

// Texture table base
// Bitmaps table is now a contiguous array (g_BitmapsRaw in globals.h)
#define TEX_STRIDE   0x38

struct TexSlot
{
    BYTE     active;         // +0x00
    BYTE     _pad[0x1F];
    float    width;          // +0x20
    float    height;         // +0x24
    BYTE     bpp;            // +0x28
    BYTE     _pad2[3];
    UINT     gl_handle;      // +0x2C
    BYTE     ref_count;      // +0x30
    BYTE     _pad3[3];
    void*    pixels;         // +0x34
};

#define TexTable ((TexSlot*)ResourceTables::TextureBase())

extern int  g_bound_texture_id;   // BoundTextureSlotCache
extern int  g_screen_height;      // DAT_00561570
extern int  g_vram_used;          // m_dwUsedTextureMemory
// g_tex_ext_mode is declared via #define in globals.h as g_tex_ext_mode (char)
extern char g_tex_base_dir[];     // Data2PathPrefix  base directory string
// Nota: los viejos externs g_tex_ext_hq/g_tex_ext_lq nunca tuvieron definicion;
// las cadenas de extension reales son TextureExtJpgStr ("OZJ") y TextureExtTgaStr ("OZT").
extern float g_scale_x;           // DAT_0056156c  screen scale X
extern float g_scale_y;           // ConvertXScaleBits  screen scale Y


// ============================================================
// Texture_BindLocalCached — module-local compatibility helper.
// Wrapper around glBindTexture that avoids redundant state changes.
//   id >= 0 : look up gl_handle from texture table slot [id]
//   id <  0 : use -id directly as GL texture handle (raw GL object)
// ============================================================
void Texture_BindLocalCached(int id)
{
    // ⚠ ESTE **NO** ES EL BIND QUE USA EL RENDER.
    //
    // El bind real del pipeline es `GL_BindTextureSlot` (0x00511480, en GL_State.cpp):
    // ése es el que llaman BMD_DrawMesh, los efectos, los sprites y el HUD.
    // Esta función es un equivalente funcional sin callers vivos — su único
    // caller es `Texture_Draw2D`, que a su vez tampoco tiene callers.
    //
    // Peor: mantiene su PROPIO cache (`g_bound_texture_id`) distinto del de
    // GL_BindTextureSlot (`BoundTextureSlotCache`). Si algún día se la vuelve a usar, los dos
    // caches se desincronizan y se omiten binds → textura equivocada.
    //
    // Se conserva porque forma parte del port de este módulo, pero NO
    // instrumentar acá para diagnosticar el render: un probe acá da 0 hits
    // aunque las texturas estén mal.
    if (g_bound_texture_id == id)
        return;
    g_bound_texture_id = id;

    if (id >= 0)
        Gfx::BindTexture(TexTable[id].gl_handle);
    else
        Gfx::BindTexture((UINT)(-id));
}


// ============================================================
// Texture_Unload  @ 0x0052a050
// Ref-counted texture free. Decrements ref_count; when it reaches 0:
//   glDeleteTextures, free pixel buffer, update g_vram_used.
// ============================================================
void Texture_Unload(int id)
{
    ResourceTables::EnsureTextures(size_t(id)+1);
    TexSlot* slot = &TexTable[id];
    if (slot->pixels == nullptr)
        return;

    float w = slot->width;
    float h = slot->height;

    if (slot->ref_count != 0)
    {
        slot->ref_count--;
        if (slot->ref_count == 0)
        {
            Gfx::DeleteTexture(slot->gl_handle);
            slot->active = 0;
            operator_delete(slot->pixels);
            slot->pixels = nullptr;
            g_vram_used -= (int)slot->bpp * (int)w * (int)h;
        }
    }
}


// ============================================================
// Texture_Load  @ 0x00529740
// Load a texture from disk (OZJ or OZT) and upload to GPU.
//
//   path     — relative filename (e.g. "Interface/GFx/main.ozj")
//   id       — texture slot index
//   min_filt — GL_TEXTURE_MIN/MAG_FILTER value (e.g. GL_NEAREST=0x2600, GL_LINEAR=0x2601)
//   wrap     — GL_TEXTURE_WRAP_S/T value      (e.g. GL_REPEAT=0x2901, GL_CLAMP=0x2900)
//   flag     — if non-zero: texture name is printed in error path
//   show_err — if non-zero: show MessageBox + close window when file not found
//
// Returns 1 on success, 0 on failure.
//
// Path construction (before fopen):
//   g_tex_ext_mode == 0:
//     full_path = g_tex_base_dir + path  (used as-is)
//   g_tex_ext_mode != 0:
//     Strip extension from path (up to last '.').
//     Append g_tex_ext_hq or g_tex_ext_lq based on current quality mode.
//
// Decode completes before replacing a slot. Invalid/missing data returns 0.
// Padding stays zero; texture size is bounded by tex_max_size().
// ============================================================
// Swap file extension in-place: "Local/Webzenlogo.jpg" -> "Local/Webzenlogo.OZJ"
static void tex_swap_ext(char* path, const char* newExt /*"OZJ"/"OZT"*/)
{
    char* dot = strrchr(path, '.');
    if (!dot) { strcat(path, "."); strcat(path, newExt); return; }
    dot[1] = newExt[0]; dot[2] = newExt[1]; dot[3] = newExt[2]; dot[4] = '\0';
}

// DESVIACION (DLL Patchs.cpp 0x005299E7..0x00529E8B, "Remove JPG/TGA size
// limit"): el binario rechaza texturas de más de 256 (el port ya las subía a
// 1024).  El techo ahora es el que admite la placa, para assets custom
// grandes.  Sin contexto GL todavía, 4096.
static int tex_max_size(void)
{
    static int s_max = 0;
    if (s_max <= 0) {
        int v = Gfx::MaxTextureSize();
        s_max = (v >= 256) ? (int)v : 0;
        if (s_max == 0) return 4096;
    }
    return s_max;
}

// Internal: decode OZJ (JPEG with 24-byte prefix) into TexSlot + GPU upload
static int tex_load_png(const char* fullPath, int id, int min_filt, int wrap)
{
    char hdPath[300];
    FILE* f = Platform::GetFileSystem().Open(fullPath, "rb");
    if (!f) return 0;

    ImageCodec::Image image;
    const bool decoded = ImageCodec::DecodePng(f, 3, tex_max_size(), image);
    fclose(f);
    if (!decoded) return 0;
    int w = ImageCodec::PaddedExtent(image.width, tex_max_size());
    int h = ImageCodec::PaddedExtent(image.height, tex_max_size());

    // DIAG: log actual dimensions and decode success

    ResourceTables::EnsureTextures(size_t(id)+1);
    TexSlot* slot = &TexTable[id];
    Texture_Unload(id);   // free any previous slot pixels + GL handle

    slot->active    = 1;
    slot->bpp       = 3;
    slot->width     = (float)w;
    slot->height    = (float)h;
    slot->pixels    = (void*)new BYTE[w * h * 3];
    memset(slot->pixels, 0, w * h * 3);
    g_vram_used    += 3 * w * h;

    for (int y = 0; y < image.height; ++y)
        memcpy((BYTE*)slot->pixels + y * w * 3, image.pixels + y * image.width * 3,
            image.width * 3);

    slot->ref_count++;
    slot->gl_handle = Gfx::CreateTexture();
    Gfx::BindTexture(slot->gl_handle);
    Gfx::TexImage2D(3, w, h, Gfx::Format::RGB, slot->pixels);
    Gfx::TexParameter(Gfx::TexParam::MagFilter, Gfx::TexValueFromLegacy(min_filt));
    Gfx::TexParameter(Gfx::TexParam::MinFilter, Gfx::TexValueFromLegacy(min_filt));
    Gfx::TexParameter(Gfx::TexParam::WrapS, Gfx::TexValueFromLegacy(wrap));
    Gfx::TexParameter(Gfx::TexParam::WrapT, Gfx::TexValueFromLegacy(wrap));

    return 1;
}

int Texture_Load(const char* path, int id,
                 int min_filt, int wrap,
                 int flag, char show_err)
{
    (void)flag;

    // Build full path and swap extension based on source ext.
    //   `Cliente armado\` layout: exe vive al lado de Data\, la mayoría de los
    //   callers pasan paths como "Local/..." / "Interface/..." sin prefijo.
    //   Prependemos "Data\\" salvo que el caller ya lo haya incluido.
    char full[512];
    bool hasDataPrefix =
        (path[0]=='D' || path[0]=='d') && (path[1]=='a' || path[1]=='A') &&
        (path[2]=='t' || path[2]=='T') && (path[3]=='a' || path[3]=='A') &&
        (path[4]=='/' || path[4]=='\\');
    if (hasDataPrefix) {
        strncpy(full, path, sizeof(full) - 8);
    } else {
        Platform::TextFormatTruncated(full, Platform::TruncateText, "Data\\%s", path);
    }
    full[sizeof(full) - 8] = '\0';

    // Detect source extension (case-insensitive)
    char* dot = strrchr(full, '.');
    bool isTga = false;
    if (dot) {
        char extBuf[8] = {0};
        for (int i = 0; i < 4 && dot[1 + i]; i++) extBuf[i] = (char)tolower((unsigned char)dot[1 + i]);
        isTga = (strcmp(extBuf, "tga") == 0 || strcmp(extBuf, "ozt") == 0);
    }
    tex_swap_ext(full, "png");

    int ok = tex_load_png(full, id, min_filt, wrap);

    if (!ok && show_err) {
        char msg[600];
        Platform::TextFormatTruncated(msg, Platform::TruncateText, "File not found:\n%s", full);
        Platform::GetWindow().ShowError(msg, "IError", true, false);
        if (Platform::GetWindow().IsCreated()) Platform::GetWindow().CloseWindow();
    }
    return ok;
}


// ============================================================
// Texture_Draw2D  @ 0x005125a0
// Draw a textured screen-space quad.
//
//   id         — texture slot (passed to GL_BindTextureSlot)
//   x, y       — screen position of top-left corner (pixels, Y from top)
//   w, h       — width and height (pixels)
//   u0, v0     — top-left UV  (normalized 0.0-1.0)
//   u1, v1     — bottom-right UV delta (added to u0/v0)
//   scale_wh   — if non-0: scale w,h via screen→GL coord transform
//   scale_xy   — if non-0: scale x,y via screen→GL coord transform
//
// Coordinate transform (Screen_ToGLX / Screen_ToGLY):
//   screen_x → gl_x:  x * g_scale_x * g_scale_y  (DAT_0056156c * ConvertXScaleBits)
//   screen_y → gl_y:  y * (similar Y scale)
//
// GL Y-flip: OpenGL origin is bottom-left.
//   gl_top    = g_screen_height - y
//   gl_bottom = g_screen_height - y - h
//
// Vertex layout (GL_QUAD_STRIP, glBegin(6), 4 vertices):
//   [0] (u0,    v0+v1) → (x,   top)     top-left
//   [1] (u0,    v0)    → (x,   bottom)  bottom-left
//   [2] (u0+u1, v0+v1) → (x+w, top)     top-right
//   [3] (u0+u1, v0)    → (x+w, bottom)  bottom-right
//   (loop: 4 iterations, iVar1 += 8 each step through local_40 interleaved array)
// ============================================================
void Texture_Draw2D(int id,
                    float x, float y, float w, float h,
                    float u0, float v0, float u1, float v1,
                    char scale_wh, char scale_xy)
{
    // Scale coordinates if requested
    if (scale_xy)
    {
        x = Screen_ToGLx(x);   // Screen_ToGLX
        y = Screen_ToGLy(y);   // Screen_ToGLY
    }
    if (scale_wh)
    {
        w = Screen_ToGLx(w);
        h = Screen_ToGLy(h);
    }

    Texture_BindLocalCached(id);

    // Build vertex + UV array (16 floats: 4 pairs of [u,v] + 4 pairs of [x,y])
    float gl_top    = (float)g_screen_height - y;
    float gl_bottom = gl_top - h;

    // UV quad: top-left, bottom-left, top-right, bottom-right
    float uvs[8] = {
        u0,       v0 + v1,   // vertex 0 texcoord
        u0,       v0,        // vertex 1 texcoord
        u0 + u1,  v0 + v1,   // vertex 2 texcoord
        u0 + u1,  v0,        // vertex 3 texcoord
    };
    float pos[8] = {
        x,     gl_top,       // vertex 0 position
        x,     gl_bottom,    // vertex 1 position
        x + w, gl_top,       // vertex 2 position
        x + w, gl_bottom,    // vertex 3 position
    };

    BufferedDraw::Begin(BufferedDraw::Primitive::QuadStrip);  // 6 = GL_QUAD_STRIP
    for (int i = 0; i < 4; i++)
    {
        BufferedDraw::TexCoord2f(uvs[i*2], uvs[i*2+1]);
        BufferedDraw::Vertex2f(pos[i*2], pos[i*2+1]);
    }
    BufferedDraw::End();
}


// ============================================================
// Texture_LoadFile  @ 0x00529130  (inner worker, 224 lines)
// Called by Texture_Load when g_tex_ext_mode == 0.
// Builds path from g_tex_base_dir + filename, opens file, decodes,
// uploads — same pipeline as Texture_Load but with explicit params:
//   param_1 = texture_id  (0x18 in practice = internal slot)
//   param_2 = extension   (ptr to extension string like ".ozj")
//   param_3 = path        (filename relative to base dir)
//   param_4 = extra_path  (NULL for simple load)
//   param_5 = flag
// Not called directly from game code outside Texture_Load.
// ============================================================
// (Implementation not reproduced — same pipeline as Texture_Load above)



// ── OpenPNG @ 0x00529740 — Texture_Load (OZJ/JPEG) ─────────────────────
// Loads JPEG or OZJ texture from disk, decompresses with stb_image, uploads to GL.
// Path mode:
//   g_tex_ext_mode == 0 → full_path = g_tex_base_dir + filename
//   g_tex_ext_mode != 0 → strip extension, try g_tex_ext_hq then g_tex_ext_lq
// OZJ files: fseek(f, 24, SEEK_SET) to skip 24-byte Webzen header before JPEG data.
// Limits: GL_MAX_TEXTURE_SIZE (tex_max_size), rounds to power-of-2 before GL upload.
int __cdecl OpenPNG(const char* path, int id, int filter, int wrap, int bFullPath, char bCheck)
{
    (void)bFullPath; (void)bCheck;
    char full_path[256];
    const char* nameForPath = path ? path : "";
    if (nameForPath[0] == 'D' || nameForPath[0] == 'd') {
        if (nameForPath[1] == 'a' || nameForPath[1] == 'A') {
            if (nameForPath[2] == 't' || nameForPath[2] == 'T') {
                if (nameForPath[3] == 'a' || nameForPath[3] == 'A') {
                    if (nameForPath[4] == '\\' || nameForPath[4] == '/')
                        nameForPath += 5;
                }
            }
        }
    }
    // The original engine uses Bitmaps[].Components (3 for OZJ/JPG, 4 for
    // OZT/TGA) to select blending and alpha-test paths. Keep that distinction
    // while reading the converted .png file.
    const char* dot = strchr(nameForPath, '.');
    const bool alphaSrc = dot && (_stricmp(dot, ".OZT") == 0 || _stricmp(dot, ".tga") == 0);
    const int comp = alphaSrc ? 4 : 3;
    const size_t stemLen = dot ? (size_t)(dot - nameForPath) : strlen(nameForPath);
    const char* base = (const char*)DataPathPrefix;   // "Data\"
    const size_t bl = strlen(base);
    if (bl + stemLen + 5 >= sizeof(full_path)) return 0;
    memcpy(full_path, base, bl);
    memcpy(full_path + bl, nameForPath, stemLen);
    memcpy(full_path + bl + stemLen, alphaSrc ? "_a.png" : ".png", alphaSrc ? 7 : 5);

    FILE* f = Platform::GetFileSystem().Open(full_path, "rb");
    if (!f) return 0;
    ImageCodec::Image image;
    const bool decoded = ImageCodec::DecodePng(f, comp, tex_max_size(), image);
    fclose(f);
    if (!decoded) return 0;

    const int img_w = image.width, img_h = image.height;
    const int pw = ImageCodec::PaddedExtent(img_w, tex_max_size());
    const int ph = ImageCodec::PaddedExtent(img_h, tex_max_size());
    if (!pw || !ph) return 0;

    ResourceTables::EnsureTextures(size_t(id) + 1);
    UnloadImage(id);
    BITMAP_t* slot = &Bitmaps[id];
    slot->Components = (char)comp;
    slot->Width = (float)pw;
    slot->Height = (float)ph;

    BYTE* pixels = (BYTE*)operator_new((size_t)pw * ph * comp);
    memset(pixels, 0, (size_t)pw * ph * comp);
    slot->Buffer = pixels;
    *(int*)&m_dwUsedTextureMemory += comp * pw * ph;
    for (int y = 0; y < img_h; ++y)
        memcpy(pixels + y * pw * comp, image.pixels + y * img_w * comp, (size_t)img_w * comp);
    slot->Ref++;

    slot->TextureNumber = Gfx::CreateTexture();
    Gfx::BindTexture(slot->TextureNumber);
    Gfx::TexImage2D(comp, pw, ph, comp == 4 ? Gfx::Format::RGBA : Gfx::Format::RGB, pixels);
    Gfx::TexEnvMode(Gfx::TexEnv::Modulate);
    Gfx::TexParameter(Gfx::TexParam::MinFilter, Gfx::TexValueFromLegacy(filter));
    Gfx::TexParameter(Gfx::TexParam::MagFilter, Gfx::TexValueFromLegacy(filter));
    Gfx::TexParameter(Gfx::TexParam::WrapS, Gfx::TexValueFromLegacy(wrap));
    Gfx::TexParameter(Gfx::TexParam::WrapT, Gfx::TexValueFromLegacy(wrap));
    return 1;
}

// Scene/render helpers
// UnloadImage @ 0x0052A050 — Texture_FreeSlot
// Decrements ref-count at slot (stride 0x38); when reaches 0, calls glDeleteTextures
// and operator_delete on the pixel buffer.
// IDA: UnloadImage (0x0052A050)
void __cdecl UnloadImage(int param_1)
{
    ResourceTables::EnsureTextures(size_t(param_1)+1);
    int iVar1 = param_1 * TEXTURE_STRIDE;
    char  *texArr_cc8 = (char*) &BitmapsBpp;
    char  *texArr_cd0 = (char*) &BitmapsRefCount;
    DWORD *texArr_ccc = (DWORD*)&BitmapsGlHandle;
    DWORD *texArr_ca0 = (DWORD*)&LegacyBitmapTable;
    if (!Bitmaps[param_1].Buffer) return;
    char cVar2 = texArr_cc8[iVar1];
    // __ftol calls were computing width/height — skip since we don't have the floats
    char *ref = texArr_cd0 + iVar1;
    if (*ref != '\0') {
        char cVar4 = *ref - 1;
        *ref = cVar4;
        if (cVar4 == '\0') {
            unsigned int glHandle = texArr_ccc[param_1 * TEXTURE_STRIDE_DWORDS];
            Gfx::DeleteTexture(glHandle);
            void *pixels = Bitmaps[param_1].Buffer;
            texArr_ca0[param_1 * TEXTURE_STRIDE_DWORDS] = 0;  // approximated from (&LegacyBitmapTable)[iVar1]
            operator_delete((unsigned char*)pixels);
            Bitmaps[param_1].Buffer = nullptr;
            (void)cVar2; // used in original for m_dwUsedTextureMemory -= cVar2 * w * h
        }
    }
}
