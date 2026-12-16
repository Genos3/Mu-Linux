// DCPVR.cpp - first real Dreamcast render backend (2D path).
//
// Implements the GL-named symbols the dispatch layer binds (Dispatch.cpp)
// against KOS/PVR directly. BufferedDraw batches become PVR polygons and
// uploaded RGBA buffers become twiddled 16-bit PVR textures. MeshDraw and
// Skinning stay no-ops until the 3D pass exists.
//
// Frame bracket: GfxDevice::Clear() opens the PVR scene; DCPresent::Present()
// calls DCPVR_SceneFinish() to close it. Submit() opens defensively so a
// caller that skips Clear still emits valid primitives.

#include "Render/Backend/Api.h"
#include "Render/Backend/GfxDevice.h"
#include "Render/Gfx.h"
#include "Render/RenderState.h"
#include "Render/TerrainDraw.h"
#include "Render/MeshTopology.h"
#include "Render/RenderBackend.h"
#include "Render/RenderProfile.h"
#include "Render/Backend/GL/ProfileQueries.h"
#include "Render/Backend/GL/TerrainRenderer.h"
#include "Render/DebugViews.h"
#include "Debug/DCDebugOverlay.h"
#include "Core/Window.h"
#include "globals.h"
#include "Platform/Dreamcast/DCPlatform.h"
#include "Platform/Dreamcast/DCAssetCache.h"
#include "Platform/IFileSystem.h"
#include <dc/pvr.h>
#include <sh4zam/shz_sh4zam.h>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------------------
// bruces_balls-style helpers (direct rendering via pvr_dr + sh4zam).
// ---------------------------------------------------------------------------
//! Precomputes and caches the polygon header
__attribute__((unused)) static void cache_polygon_header(pvr_poly_hdr_t* poly_header) {
    pvr_poly_cxt_t cxt;
    shz_dcache_alloc_line(poly_header);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    pvr_poly_compile(poly_header, &cxt);
}

//! Submits the polygon header for a vertex strip to the PowerVR GPU.
__attribute__((unused)) static void submit_polygon_header(const pvr_poly_hdr_t* poly_header) {
    SHZ_PREFETCH(poly_header);
    shz_sq_memcpy32_1(pvr_dr_target(), poly_header);
}

//! Sets up and caches our projection view matrix for use later.
__attribute__((unused)) static void setup_projection_view(shz_mat4x4_t* mat) {
    constexpr float screen_width  = 640.0f;
    constexpr float screen_height = 480.0f;
    constexpr float near_z        = 0.0f;
    constexpr float fov           = SHZ_DEG_TO_RAD(60.0f);
    constexpr float aspect        = screen_width / screen_height;
    shz_dcache_alloc_line(mat);
    shz_xmtrx_init_permutation_wxyz();
    shz_xmtrx_apply_screen(screen_width, screen_height);
    shz_dcache_alloc_line(((void*)mat) + 32);
    shz_xmtrx_apply_perspective(fov, aspect, near_z);
    shz_xmtrx_store_4x4(mat);
}

//! Ensures the final transform for a given object occupies XMTRX.
__attribute__((unused)) static void apply_model_matrix(shz_vec3_t pos,
                               shz_vec2_t rot,
                               const shz_mat4x4_t* proj_view) {
    shz_xmtrx_load_4x4(proj_view);
    shz_xmtrx_translate(pos.x, pos.y, -pos.z);
    shz_xmtrx_apply_rotation_x(rot.x);
    shz_xmtrx_apply_rotation_y(rot.y);
}

extern int TestSceneMapId;
int g_dcRenderPhase = 0;   // 1 = 3D scene, 2 = 2D HUD (set by Render_Frame.cpp)
// Terrain and HUD are background/overlay layers: they are drawn with the depth
// test and depth writes off (Render_Frame.cpp brackets the passes). Terrain is
// emitted first, so it never needs to occlude anything; the HUD must always
// land on top of the 3D scene.
bool g_DcNoDepthPass = false;
bool g_DebugMaterialViewer = false;
bool g_DebugDepthViewer = false;

namespace {
// The game uses < 200 concurrent handles; 2048 entries wasted ~100 KB of BSS
// and the guest hit std::bad_alloc at the login screen with only 16 MB RAM.
constexpr int kMaxTextures = 1024;   // object textures live in slots >= 0x300
// pvrtex .dt header (32 bytes, little-endian) - see kos/utils/pvrtex/file_dctex.h
struct DtHeader {
    char fourcc[4];
    uint32_t chunk_size;
    uint8_t version, header_size, codebook_size, colors_used;
    uint16_t w, h;
    uint32_t pvr_type, pad1, pad2, pad3;
};
constexpr uint32_t kDtModeMask = 0xFC000000;
constexpr uint32_t kDtSizeMask = 0x0000003F;
// PVR pixel-format bits (PVR_TXRFMT_*): 0 = ARGB1555, 1 = RGB565,
// 2 = ARGB4444. 1555/4444 carry an alpha channel which GL consumed through
// GL_ALPHA_TEST; on PVR those draws must go to the translucent list or the
// transparent texels are painted as solid colour.
constexpr uint32_t kFmtMask = 7u << 27;
struct Tex {
    pvr_ptr_t ptr = nullptr;
    int w = 0, h = 0;
    uint32_t fmt = PVR_TXRFMT_RGB565;
    DtHeader dt{};        // non-zero fourcc => native VQ texture
    bool used = false;
};
// Effective PVR format used in the compiled header (see Submit()).
uint32_t TexFormat(const Tex& tex) {
    return tex.dt.fourcc[0] == 'D' ? (tex.dt.pvr_type & kDtModeMask) : tex.fmt;
}
bool TexHasAlpha(const Tex& tex) {
    const uint32_t base = TexFormat(tex) & kFmtMask;
    return base == PVR_TXRFMT_ARGB1555 || base == PVR_TXRFMT_ARGB4444;
}
Tex g_textures[kMaxTextures];
Gfx::Texture g_bound = 0;
bool g_blend = false, g_alphaTest = false, g_textureEnabled = true;
Gfx::Factor g_blendSrc = Gfx::Factor::SrcAlpha;
Gfx::Factor g_blendDst = Gfx::Factor::OneMinusSrcAlpha;
bool g_depthTest = true;   // game toggles this: 3D on, 2D UI off
bool g_depthMask = true;   // glDepthMask(false) passes must still read depth
float g_clear[4] = {0, 0, 0, 1};
bool g_sceneOpen = false;
// GL emits CCW front faces in a Y-up viewport. DCPVR flips Y when mapping NDC
// to the PVR framebuffer, which reverses winding in TA space. Verified in
// Flycast: PVR_CULLING_CCW discarded the visible walls/roofs, so the TA keeps
// the CW faces. Set to false for a two-sided debug view.
bool g_DcCullEnabled = true;

// bruces_balls-style header cache: compile each distinct state once, keep the
// 32-byte headers cache-line resident, and push them through the store queue
// with shz_sq_memcpy32_1() instead of recompiling per batch.
// The cache is fixed at kMaxHeaders; once full, new states reuse the last slot.
// Batches therefore keep their own copy of the header (see Batch below): a
// shared pointer would make every aliased batch draw with the last state's
// texture, which showed up as texture corruption when the camera saw many
// distinct terrain states at once.
// Key on the state that feeds pvr_poly_compile(), not on the compiled header:
// this way a hit avoids the compile entirely (the old CacheHeader only saved a
// copy of an already-compiled header, which was useless once every Batch got
// its own header copy in 4ab9b8f0).
struct HeaderContextKey {
    uint32_t list = 0, texFmt = 0, texW = 0, texH = 0;
    uintptr_t texPtr = 0;
    uint8_t uvClamp = 0;
    uint8_t blendSrcEnable = 0, blendDstEnable = 0;
    uint8_t blendSrc = 0, blendDst = 0;
    uint8_t depthCmp = 0, depthWrite = 0, culling = 0;
    uint64_t vqAdjusted = 0, vqSizeMode = 0;
    bool operator==(const HeaderContextKey& o) const {
        return list == o.list && texFmt == o.texFmt && texW == o.texW && texH == o.texH &&
               texPtr == o.texPtr && uvClamp == o.uvClamp &&
               blendSrcEnable == o.blendSrcEnable && blendDstEnable == o.blendDstEnable &&
               blendSrc == o.blendSrc && blendDst == o.blendDst &&
               depthCmp == o.depthCmp && depthWrite == o.depthWrite && culling == o.culling &&
               vqAdjusted == o.vqAdjusted && vqSizeMode == o.vqSizeMode;
    }
};
constexpr int kMaxHeaders = 256;
alignas(32) pvr_poly_hdr_t s_headers[kMaxHeaders];
HeaderContextKey s_headerKeys[kMaxHeaders];
int s_headerCount = 0;
const pvr_poly_hdr_t& CachedHeader(const HeaderContextKey& key, const pvr_poly_cxt_t& cxt) {
    for (int i = 0; i < s_headerCount; ++i)
        if (s_headerKeys[i] == key) return s_headers[i];
    const int slot = s_headerCount < kMaxHeaders ? s_headerCount++ : kMaxHeaders - 1;
    shz_dcache_alloc_line(&s_headers[slot]);   // zero + validate the cache line first
    pvr_poly_compile(&s_headers[slot], &cxt);
    s_headerKeys[slot] = key;
    return s_headers[slot];
}

uint32_t ToArgb(const float* c)
{
    auto part = [](float v) -> uint32_t {
        int n = static_cast<int>(v * 255.0f);
        return static_cast<uint32_t>(n < 0 ? 0 : (n > 255 ? 255 : n));
    };
    return (part(c[3]) << 24) | (part(c[0]) << 16) | (part(c[1]) << 8) | part(c[2]);
}
// Depth viewer: projected Z as grayscale (white = near, black = far).
uint32_t ZArgb(float z)
{
    // Stretch the narrow Z range this game produces (~0.001..0.06) so faces
    // show visible grayscale differences. Near = small Z -> white.
    float vf = 1.0f - z * 10.0f;
    int n = static_cast<int>(vf * 255.0f);
    uint8_t v = static_cast<uint8_t>(n < 0 ? 0 : (n > 255 ? 255 : n));
    return 0xFF000000u | (static_cast<uint32_t>(v) * 0x00010101u);
}
uint16_t Pack565(unsigned char r, unsigned char g, unsigned char b)
{
    return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
uint16_t Pack4444(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    return static_cast<uint16_t>(((a >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
}
int Pow2(int v)
{
    int n = 1;
    while (n < v && n < 1024) n <<= 1;
    return n;
}
pvr_blend_mode_t ToPvrBlend(Gfx::Factor f)
{
    // PVR2 exposes only 8 factors. The src-color variants have no direct
    // hardware equivalent; approximate them rather than leaving them unset.
    switch (f) {
    case Gfx::Factor::Zero:                return PVR_BLEND_ZERO;
    case Gfx::Factor::One:                 return PVR_BLEND_ONE;
    case Gfx::Factor::SrcColor:            return PVR_BLEND_ONE;
    case Gfx::Factor::OneMinusSrcColor:    return PVR_BLEND_ZERO;
    case Gfx::Factor::SrcAlpha:            return PVR_BLEND_SRCALPHA;
    case Gfx::Factor::OneMinusSrcAlpha:    return PVR_BLEND_INVSRCALPHA;
    case Gfx::Factor::DstAlpha:            return PVR_BLEND_DESTALPHA;
    case Gfx::Factor::OneMinusDstAlpha:    return PVR_BLEND_INVDESTALPHA;
    case Gfx::Factor::DstColor:            return PVR_BLEND_DESTCOLOR;
    case Gfx::Factor::OneMinusDstColor:    return PVR_BLEND_INVDESTCOLOR;
    case Gfx::Factor::SrcAlphaSaturate:    return PVR_BLEND_SRCALPHA;
    }
    return PVR_BLEND_ONE;
}
struct alignas(8) Batch {
    pvr_poly_hdr_t hdr;          // own copy: the shared cache may evict a slot
    uint32_t offset = 0;
    uint32_t count = 0;
};
std::vector<Batch> g_opaque, g_translucent;
std::vector<pvr_vertex_t> g_opVerts, g_trVerts;
void Emit(std::vector<pvr_vertex_t>& out, const float* xyz, const float* uv, uint32_t argb, bool eol)
{
    pvr_vertex_t v;
    std::memset(&v, 0, sizeof(v));
    v.flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    v.x = xyz[0]; v.y = xyz[1]; v.z = xyz[2];
    // The PVR repeats/tiles UVs in hardware (uv_clamp = PVR_UVCLAMP_NONE), so
    // terrain tile-space values (e.g. 58.5) wrap on their own. CPU-flooring
    // every UV distorted any triangle straddling an integer boundary: 0.9 and
    // 1.1 became 0.9 and 0.1, so interpolation ran backwards across the whole
    // triangle and smeared statues, bridges, trees and the grass billboards.
    v.u = uv[0]; v.v = uv[1];
    v.argb = argb; v.oargb = 0;
    out.push_back(v);
}
void FlushList(pvr_list_t list, std::vector<Batch>& batches, std::vector<pvr_vertex_t>& verts)
{
    if (batches.empty()) { verts.clear(); return; }
    pvr_list_begin(list);
    for (const Batch& batch : batches) {
        if (batch.count == 0) continue;
        // Direct rendering (bruces_balls method): submit the polygon header
        // via the SH4 store queues (shazam) and each vertex via pvr_dr_target/
        // pvr_dr_commit. pvr_prim() is deliberately NOT used (too slow).
        submit_polygon_header(&batch.hdr);
        const pvr_vertex_t* vptr = verts.data() + batch.offset;
        for (uint32_t i = 0; i < batch.count; ++i) {
            pvr_vertex_t* pv = (pvr_vertex_t*)pvr_dr_target();
            *pv = vptr[i];
            pvr_dr_commit(pv);
        }
    }
    pvr_list_finish();
    batches.clear();
    verts.clear();
}
} // namespace

// Current PVR texture occupancy. g_textures is private to this translation
// unit, so the HUD asks through this accessor instead of duplicating the table.
std::size_t DCPVR_TextureMemoryBytes()
{
    std::size_t bytes = 0;
    for (int i = 0; i < kMaxTextures; ++i) {
        const Tex& tex = g_textures[i];
        if (!tex.used || tex.ptr == nullptr) continue;
        if (tex.dt.fourcc[0] == 'D') {
            // Native VQ .dt image: payload includes codebook + texture.
            bytes += static_cast<std::size_t>(tex.dt.chunk_size);
        } else {
            // GL-style uploads are always packed to 16 bits per pixel here.
            bytes += static_cast<std::size_t>(tex.w) * static_cast<std::size_t>(tex.h) * 2u;
        }
    }
    return bytes;
}

void DCPVR_SceneBegin()
{
    if (g_sceneOpen) return;
    // Reserve the outer batch lists once. Only Batch objects (not their
    // per-frame vertex buffers) are retained, which is safe on the KOS heap.
    static bool s_listsReserved = false;
    if (!s_listsReserved) {
        g_opaque.reserve(256);
        g_translucent.reserve(256);
        g_opVerts.reserve(16384);
        g_trVerts.reserve(8192);
        s_listsReserved = true;
    }
    pvr_scene_begin();
    g_sceneOpen = true;
}
void DCPVR_SceneFinish()
{
    if (!g_sceneOpen) return;
    FlushList(PVR_LIST_OP_POLY, g_opaque, g_opVerts);
    FlushList(PVR_LIST_TR_POLY, g_translucent, g_trVerts);
    pvr_scene_finish();
    g_sceneOpen = false;
}

// Upload a validated .dt payload to PVR VRAM. Source is either an open disc
// file (streamed in 16 KB pieces) or a cached in-memory copy from the ring.
static bool UploadDt(const DtHeader& hdr, std::FILE* f,
                     const unsigned char* mem, unsigned memSize,
                     unsigned* outHandle, int* outW, int* outH)
{
    const std::size_t headerBytes = (std::size_t)(hdr.header_size + 1) * 32;
    if (headerBytes > hdr.chunk_size) return false;
    const std::size_t payloadSize = hdr.chunk_size - headerBytes;
    pvr_ptr_t vram = pvr_mem_malloc(payloadSize);
    if (!vram) { Platform::DCLog("DTFAIL vram %u bytes", (unsigned)payloadSize); return false; }

    alignas(32) unsigned char scratch[16384];
    std::size_t offset = 0;
    while (offset < payloadSize) {
        const std::size_t chunk = std::min(sizeof(scratch), payloadSize - offset);
        const unsigned char* src;
        if (mem) {
            src = mem + headerBytes + offset;   // aligned: malloc + 32-byte header + 16 KB steps
        } else {
            if (::fread(scratch, 1, chunk, f) != chunk) { pvr_mem_free(vram); return false; }
            src = scratch;
        }
        pvr_txr_load(src, (pvr_ptr_t)((char*)vram + offset), chunk);
        offset += chunk;
    }

    for (int i = 0; i < kMaxTextures; ++i) {
        if (g_textures[i].used) continue;
        Tex& tex = g_textures[i];
        tex = Tex{};
        tex.used = true;
        tex.ptr = vram;
        tex.dt = hdr;
        tex.w = 1 << (((hdr.pvr_type >> 3) & 7) + 3);
        tex.h = 1 << ((hdr.pvr_type & 7) + 3);
        tex.fmt = 0;
        if (outHandle) *outHandle = static_cast<unsigned>(i + 1);
        if (outW) *outW = tex.w;
        if (outH) *outH = tex.h;
        return true;
    }
    pvr_mem_free(vram);
    return false;
}

static bool ValidDt(const DtHeader& hdr, unsigned fileSize)
{
    return fileSize >= sizeof(DtHeader) &&
           ::memcmp(hdr.fourcc, "DcTx", 4) == 0 && hdr.version <= 1 &&
           hdr.chunk_size > sizeof(DtHeader) && hdr.chunk_size <= 4 * 1024 * 1024 &&
           hdr.chunk_size == fileSize;
}

// Load a pre-converted pvrtex .dt texture straight into PVR VRAM. No stb
// decode, no RGBA staging buffer in main RAM: essential for 16 MB.
extern "C" bool DCPVR_LoadDT(const char* path, unsigned* outHandle, int* outW, int* outH)
{
    // Ring-cache hit: prefetched bytes are already in main RAM, no disc read.
    unsigned cachedSize = 0;
    const unsigned char* cached = DCAssetCache::Acquire(path, &cachedSize);
    if (cached) {
        DtHeader hdr{};
        std::memcpy(&hdr, cached, sizeof(hdr));
        const bool valid = ValidDt(hdr, cachedSize);
        const bool ok = valid &&
                  UploadDt(hdr, nullptr, cached, cachedSize, outHandle, outW, outH);
        if (!valid || !ok)
            Platform::DCLog("DTFAIL cache %s size=%u valid=%d up=%d fourcc=%.4s chunk=%u hdrsz=%u",
                            path, cachedSize, (int)valid, (int)ok, hdr.fourcc,
                            hdr.chunk_size, hdr.header_size);
        DCAssetCache::Release(path);
        return ok;
    }

    // Route through the DC filesystem so relative "Data\..." paths get the
    // /cd/ prefix + backslash folding (raw fopen can't resolve them on KOS).
    DCAssetCache::LockFile();
    std::FILE* f = Platform::GetFileSystem().Open(path, "rb");
    if (!f) { Platform::DCLog("DTFAIL open %s", path); DCAssetCache::UnlockFile(); return false; }
    DtHeader hdr{};
    if (::fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        Platform::DCLog("DTFAIL short-read %s", path);
        ::fclose(f); DCAssetCache::UnlockFile(); return false;
    }
    if (::memcmp(hdr.fourcc, "DcTx", 4) != 0 || hdr.version > 1 ||
        hdr.chunk_size <= sizeof(hdr) || hdr.chunk_size > 4 * 1024 * 1024) {
        Platform::DCLog("DTFAIL head %s fourcc=%.4s ver=%u chunk=%u",
                        path, hdr.fourcc, hdr.version, hdr.chunk_size);
        ::fclose(f); DCAssetCache::UnlockFile(); return false;
    }
    const std::size_t headerBytes = (std::size_t)(hdr.header_size + 1) * 32;
    if (::fseek(f, (long)headerBytes, SEEK_SET) != 0) {
        Platform::DCLog("DTFAIL seek %s", path);
        ::fclose(f); DCAssetCache::UnlockFile(); return false;
    }
    bool ok = UploadDt(hdr, f, nullptr, 0, outHandle, outW, outH);
    if (!ok) Platform::DCLog("DTFAIL upload %s chunk=%u", path, hdr.chunk_size);
    ::fclose(f);
    DCAssetCache::UnlockFile();
    return ok;
}

// --- GfxDevice -----------------------------------------------------------
namespace GfxDevice { namespace GL {
void Reset() {
    g_bound = 0; g_blend = false; g_alphaTest = false; g_textureEnabled = true;
    g_depthTest = true; g_depthMask = true;
    g_blendSrc = Gfx::Factor::SrcAlpha;
    g_blendDst = Gfx::Factor::OneMinusSrcAlpha;
}
void ApplyCap(Gfx::Cap cap, bool on)
{
    if (cap == Gfx::Cap::Blend) g_blend = on;
    else if (cap == Gfx::Cap::AlphaTest) g_alphaTest = on;
    else if (cap == Gfx::Cap::Texture2D) g_textureEnabled = on;
    else if (cap == Gfx::Cap::DepthTest) g_depthTest = on;
}
void ApplyBlend(Gfx::Factor source, Gfx::Factor destination)
{
    g_blendSrc = source;
    g_blendDst = destination;
    g_blend = !(source == Gfx::Factor::One && destination == Gfx::Factor::Zero);
}
void ApplyDepthFunc(Gfx::Compare) {}
void ApplyDepthMask(bool write) { g_depthMask = write; }
void ApplyTexture(Gfx::Texture texture) { g_bound = texture; }
void ApplyViewport(int, int, int, int) {}
void ClearColor(float r, float g, float b, float a)
{
    g_clear[0] = r; g_clear[1] = g; g_clear[2] = b; g_clear[3] = a;
    pvr_set_bg_color(r, g, b);
}
void Clear(unsigned)
{
    DCPVR_SceneBegin();   // frame bracket starts here
    pvr_set_bg_color(g_clear[0], g_clear[1], g_clear[2]);
}
void Flush() {}
void ClearErrors() {}
void PostProcess(bool, float) {}
bool SupportsShadowMaps() { return false; }
void ShadowScene(bool, const float*, float) {}
void ShadowCasting(bool) {}
void Atmosphere(int, const float*, float, float) {}
void ReadPixelsRGB(int, int, int, int, void*) {}
int MaxTextureSize() { return 1024; }
void MaxViewportDims(int out[2]) { if (out) { out[0] = 640; out[1] = 480; } }
const char* GetDeviceInfo(Gfx::DeviceInfo info)
{
    switch (info) {
    case Gfx::DeviceInfo::Vendor: return "Sega";
    case Gfx::DeviceInfo::Renderer: return "PowerVR2 (KOS)";
    default: return "KallistiOS";
    }
}
Gfx::Texture CreateTexture()
{
    for (int i = 0; i < kMaxTextures; ++i) {
        if (!g_textures[i].used) {
            g_textures[i] = Tex{};
            g_textures[i].used = true;
            return static_cast<Gfx::Texture>(i + 1);
        }
    }
    return 0;
}
void DeleteTexture(Gfx::Texture texture)
{
    if (texture == 0 || texture > kMaxTextures) return;
    Tex& tex = g_textures[texture - 1];
    if (tex.ptr) pvr_mem_free(tex.ptr);
    tex = Tex{};
    if (g_bound == texture) g_bound = 0;
}
void TexImage2D(int components, int width, int height, Gfx::Format format, const void* pixels)
{
    if (g_bound == 0 || g_bound > kMaxTextures || !pixels || width <= 0 || height <= 0) return;
    Tex& tex = g_textures[g_bound - 1];
    const int w = Pow2(width), h = Pow2(height);
    if (w > 1024 || h > 1024) return;
    if (tex.ptr) { pvr_mem_free(tex.ptr); tex.ptr = nullptr; }
    tex.w = w; tex.h = h;

    const unsigned char* src = static_cast<const unsigned char*>(pixels);
    const int bpp = components == 3 ? 3 : 4;   // HUD/UI bitmaps can be RGB-only
    const bool hasAlpha = format == Gfx::Format::RGBA && components == 4;
    bool useAlpha = false;
    if (hasAlpha) {
        // Only scan the source pixels: the PVR padding is not in `pixels`.
        for (std::size_t i = 3; i < (std::size_t)width * height * bpp; i += bpp) {
            if (src[i] != 255) { useAlpha = true; break; }
        }
    }
    tex.fmt = useAlpha ? PVR_TXRFMT_ARGB4444 : PVR_TXRFMT_RGB565;
    // PVR needs power-of-two dimensions; zero-fill the padding cells instead
    // of reading past the end of a non-power-of-two source buffer.
    std::vector<uint16_t> converted(static_cast<std::size_t>(w) * h, 0);
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width; ++col) {
            const unsigned char* s = src + ((std::size_t)row * width + col) * bpp;
            converted[(std::size_t)row * w + col] =
                useAlpha ? Pack4444(s[0], s[1], s[2], s[3]) : Pack565(s[0], s[1], s[2]);
        }
    }
    tex.ptr = pvr_mem_malloc(converted.size() * sizeof(uint16_t));
    if (!tex.ptr) {
        Platform::DCLog("PVR tex %u: out of VRAM (%dx%d)", g_bound, w, h);
        return;
    }
    pvr_txr_load_ex(converted.data(), tex.ptr, static_cast<uint32_t>(w), static_cast<uint32_t>(h), PVR_TXRLOAD_16BPP);
}
void TexSubImage2D(int x, int y, int w, int h, Gfx::Format format, const void* pixels)
{
    if (g_bound == 0 || g_bound > kMaxTextures || !pixels) return;
    Tex& tex = g_textures[g_bound - 1];
    if (!tex.ptr || tex.w <= 0 || tex.h <= 0 || w <= 0 || h <= 0) return;
    if (x < 0 || y < 0 || x + w > tex.w || y + h > tex.h) return;

    // Write directly into the twiddled VRAM layout (no CPU shadow - RAM is tight).
    // pvr_txr_load_ex twiddles by default, so the atlas uses the same layout.
    const uint8_t* src = (const uint8_t*)pixels;
    uint16_t* dst = (uint16_t*)tex.ptr;
    const bool useAlpha = (tex.fmt == PVR_TXRFMT_ARGB4444);
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            const int px = x + col, py = y + row;
            unsigned idx = 0, bit = 1;
            int shift = 0;
            while (bit < (unsigned)tex.w) {
                // KOS TWIDOUT(x,y) = TWIDTAB(y) | (TWIDTAB(x) << 1):
                // y bits go to even positions, x bits to odd positions.
                if (py & (int)bit) idx |= 1u << (2 * shift);
                if (px & (int)bit) idx |= 1u << (2 * shift + 1);
                bit <<= 1; ++shift;
            }
            const uint8_t* s = src + ((size_t)row * w + col) * 4;
            dst[idx] = useAlpha ? Pack4444(s[0], s[1], s[2], s[3])
                                : Pack565(s[0], s[1], s[2]);
        }
    }
}
void TexParameter(Gfx::TexParam, Gfx::TexValue) {}
void TexBorderColor(const float*) {}
void SetUnpackAlignment(int) {}
int UnpackAlignment() { return 4; }
}} // namespace GfxDevice::GL

// --- BufferedDraw --------------------------------------------------------
namespace BufferedDraw { namespace GL {
bool Initialize() { return true; }
void Release() {}
void Suspend() {}
void Activate(unsigned, unsigned, unsigned) {}
void DrawIndexed(unsigned, unsigned, const Vertex*, std::size_t, std::size_t) {}
static void SubmitCore(unsigned mode, const Vertex* vertices, std::size_t count,
                       const unsigned* indices, std::size_t icount)
{
    if (!vertices || count == 0) return;
    if (count > 200000) {
        Platform::DCLog("PVR BADCOUNT: %u vertices dropped", (unsigned)count);
        return;
    }
    ++g_DcSubmitsThisFrame;
    // With an index buffer, icount is the number of indices (== vertices for
    // GL_TRIANGLES); otherwise count is the vertex count.
    const std::size_t drawCount = indices ? icount : count;
    // Debug HUD: count the triangles this batch will produce. GL primitive
    // numbers are used by the dispatch layer (4=TRIANGLES ... 9=POLYGON).
    switch (mode) {
    case 4: DCDebugHud_AddTriangles((unsigned int)(drawCount / 3)); break;
    case 5: // triangle strip
    case 6: // triangle fan
    case 9: // polygon
        DCDebugHud_AddTriangles(drawCount > 2 ? (unsigned int)(drawCount - 2) : 0u);
        break;
    case 7: DCDebugHud_AddTriangles((unsigned int)(drawCount / 4) * 2u); break;
    case 8: { // quad strip
        const std::size_t rows = drawCount / 2;
        DCDebugHud_AddTriangles(rows > 1 ? (unsigned int)((rows - 1) * 2) : 0u);
        break;
    }
    default: break;   // points/lines have no triangles
    }
    DCPVR_SceneBegin();

    // Only the in-game 3D scene: keep the 2D HUD and the login / logo screens
    // using their original textures.
    // Depth view is the only mode that needs to override colour here: the
    // material viewer colours meshes at the BMD level. Scoped to the 3D test
    // scene so the HUD and login/logo screens keep their textures.
    const bool depthView = g_DebugDepthViewer && g_dcRenderPhase == 1 && TestSceneMapId >= 0;
    // Phase 2 is the 2D HUD/UI pass, which is submitted last but still shares
    // the single PVR scene (and therefore the translucent list) with the 3D
    // pass. The TA sorts that list back-to-front by Z, so 2D polys sitting at
    // the ortho mid-plane (Z=0.5) lose to near 3D translucent geometry (e.g.
    // the terrain detail layer under the camera, bottom-left of the screen).
    // Park overlay polys at the very front of the depth range so they are
    // always drawn after every 3D translucent poly.
    const bool overlay = g_dcRenderPhase == 2;
    const Tex* tex = (g_textureEnabled && g_bound && g_bound <= kMaxTextures)
                   ? &g_textures[g_bound - 1] : nullptr;
    const bool textured = tex && tex->ptr && tex->w > 0 && !depthView;
    if (g_bound >= 0x300) {
        static int s_hiLog = 0;
        if (s_hiLog < 6) {
            ++s_hiLog;
            Platform::DCLog("HITEX: bound=%u textured=%d ptr=%p w=%u",
                            g_bound, (int)textured, tex ? (void*)tex->ptr : nullptr,
                            tex ? tex->w : 0);
        }
    }
    if (TestSceneMapId >= 0 && count > 200) {
        static int s_submitLog = 0;
        if (s_submitLog < 4) {
            ++s_submitLog;
            Platform::DCLog("PVR_SUBMIT[%d]: n=%u texEnabled=%d bound=%u textured=%d depth=%d dw=%d nd=%d cull=%d blend=%d mvpT=(%.0f,%.0f,%.0f)",
                            s_submitLog, (unsigned)count, (int)g_textureEnabled, g_bound,
                            (int)textured, (int)g_depthTest, (int)g_depthMask,
                            (int)g_DcNoDepthPass,
                            (int)RenderState::Enabled(Gfx::Cap::CullFace), (int)g_blend,
                            RenderState::ModelViewProjection()[12],
                            RenderState::ModelViewProjection()[13],
                            RenderState::ModelViewProjection()[14]);
        }
    }
    // GL_ALPHA_TEST has no PVR equivalent. Textures whose pixel format carries
    // alpha (ARGB1555/4444) must go through the translucent list with real
    // SRCALPHA blending, otherwise their transparent texels are painted as
    // solid quads and the mesh behind them vanishes. This is the main reason
    // "textures and objects were not visible" in the 3D pass.
    // Any texture carrying alpha must go through the translucent list: the
    // TA has no alpha-test, so drawing it opaque paints transparent texels
    // as solid quads (the grey/white "flowers" artifact). Blend with the
    // texture's own alpha so low-alpha foliage/flowers are simply skipped.
    const bool alphaCutout = g_alphaTest && textured && TexHasAlpha(*tex);
    bool translucent = g_blend || alphaCutout;
    for (std::size_t i = 0; i < count && !translucent; ++i)
        if (((vertices[i].color >> 24) & 0xffu) < 255u) translucent = true;
    // Glyph quads are solid coverage rectangles - opaque list avoids the
    // translucent-list alpha modulation that was dropping them entirely.
    if (!textured && count > 100 && !g_depthTest) translucent = false;
    if (depthView) translucent = false;   // depth view: no blending
    // The HUD must be drawn after BOTH the 3D opaque list and the 3D
    // translucent list (semi-transparent terrain/water/effects). The PVR
    // renders OP first and TR second, so the entire overlay pass goes into the
    // TR list. This does NOT make opaque HUD quads transparent: the blend
    // enables below are tied to `translucent`, not to the list, so a quad
    // without alpha/blend still renders fully opaque - it is only re-ordered.
    const pvr_list_t list = (overlay || translucent) ? PVR_LIST_TR_POLY
                                                     : PVR_LIST_OP_POLY;

    pvr_poly_cxt_t cxt;
    if (textured)
        pvr_poly_cxt_txr(&cxt, list, TexFormat(*tex), tex->w, tex->h, tex->ptr,
                         PVR_FILTER_NEAREST);
    else
        pvr_poly_cxt_col(&cxt, list);
    // Terrain UVs are tile-space (e.g. 58.5); force repeat/tile so the hardware
    // samples the wrapped texel instead of clamping to the edge.
    if (textured) cxt.txr.uv_clamp = PVR_UVCLAMP_NONE;
    cxt.blend.src_enable = translucent;
    cxt.blend.dst_enable = translucent;
    if (translucent) {
        if (g_blend) {
            // Honour the factors the game selected (additive SrcAlpha/One, etc).
            cxt.blend.src = ToPvrBlend(g_blendSrc);
            cxt.blend.dst = ToPvrBlend(g_blendDst);
        } else {
            // Alpha-test-only draw: pvr_poly_cxt_txr already picked
            // SRCALPHA/INVSRCALPHA for the translucent list. Keep those.
            cxt.blend.src = PVR_BLEND_SRCALPHA;
            cxt.blend.dst = PVR_BLEND_INVSRCALPHA;
        }
    }
    // Use the real Z buffer for 3D (game has depth test enabled); for 2D UI
    // the game disables it - use DEPTHCMP_ALWAYS so the TA's sort is harmless.
    // Translucent polys are TA-autosorted (autosort_disabled = 0); KOS libGL
    // uses GEQUAL for that list so equal-depth fragments survive the sort.
    // Opaque keeps GREATER (near = larger after the Z flip).
    // The depth viewer needs real depth testing so faces occlude each other;
    // otherwise its grayscale values are meaningless. Terrain/HUD passes opt
    // out entirely (g_DcNoDepthPass): ALWAYS + no writes, see Render_Frame.cpp.
    const bool useDepth = ((g_depthTest && !g_DcNoDepthPass && !overlay) || depthView);
    cxt.depth.comparison = useDepth
        ? (translucent ? PVR_DEPTHCMP_GEQUAL : PVR_DEPTHCMP_GREATER)
        : PVR_DEPTHCMP_ALWAYS;
    // KOS quirk: pvr_poly_cxt_t.depth.write feeds the PVR "Z write disable" bit
    // (pvr_header.h: depth_write_dis, ISP/TSP bit 26) without inverting it, and
    // PVR_DEPTHWRITE_ENABLE is 0. So `= true` DISABLES depth writes - which
    // left the whole 3D pass with no Z buffer at all: opaque polys painted in
    // submission order and translucent ones always passed the test (depth
    // stayed at the 0 clear value), so they showed through walls in front.
    // KOS's own pvr_poly_cxt_txr() sets the field to PVR_DEPTHWRITE_ENABLE to
    // get writes. Map our GL-style flag onto those constants explicitly.
    cxt.depth.write = (useDepth && g_depthMask) ? PVR_DEPTHWRITE_ENABLE
                                                : PVR_DEPTHWRITE_DISABLE;
    // GL front faces are CCW in a Y-up viewport; project() flips Y for the PVR
    // framebuffer, which reverses the winding in TA space. Culling with
    // PVR_CULLING_CW therefore threw away every front face (objects vanished).
    // Keep everything two-sided until the emitters' winding is audited; set
    // g_DcCullEnabled = true and switch to PVR_CULLING_CCW afterwards.
    cxt.gen.culling = (g_DcCullEnabled && RenderState::Enabled(Gfx::Cap::CullFace)
                       && !translucent) ? PVR_CULLING_CW : PVR_CULLING_NONE;
    // Cache the compiled polygon header like bruces_balls: build a key from the
    // state BEFORE compiling, so a hit skips pvr_poly_compile entirely.
    HeaderContextKey hkey;
    hkey.list = static_cast<uint32_t>(list);
    if (textured) {
        hkey.texFmt = static_cast<uint32_t>(TexFormat(*tex));
        hkey.texW = static_cast<uint32_t>(tex->w);
        hkey.texH = static_cast<uint32_t>(tex->h);
        hkey.texPtr = reinterpret_cast<uintptr_t>(tex->ptr);
        hkey.uvClamp = static_cast<uint8_t>(cxt.txr.uv_clamp);
        if (tex->dt.fourcc[0] == 'D' && (tex->dt.pvr_type & (1u << 30))) {
            const unsigned codebook = (tex->dt.codebook_size + 1) * 8;
            hkey.vqAdjusted = reinterpret_cast<uintptr_t>(tex->ptr) - 2048 + codebook;
            hkey.vqSizeMode = (tex->dt.pvr_type & kDtSizeMask) | (tex->dt.pvr_type & kDtModeMask);
        }
    }
    hkey.blendSrcEnable = cxt.blend.src_enable;
    hkey.blendDstEnable = cxt.blend.dst_enable;
    hkey.blendSrc = cxt.blend.src;
    hkey.blendDst = cxt.blend.dst;
    hkey.depthCmp = static_cast<uint8_t>(cxt.depth.comparison);
    hkey.depthWrite = static_cast<uint8_t>(cxt.depth.write);
    hkey.culling = static_cast<uint8_t>(cxt.gen.culling);
    const pvr_poly_hdr_t& cachedHdr = CachedHeader(hkey, cxt);

    // Each Batch still owns its header copy (4ab9b8f0) so aliased batches can
    // never draw with another texture's state.
    Batch batch;
    batch.hdr = cachedHdr;
    if (hkey.vqAdjusted != 0) {
        // VQ: codebook occupies the low 2 KB before the texture base.
        batch.hdr.mode2 = (batch.hdr.mode2 & ~kDtSizeMask) |
                          static_cast<uint32_t>(hkey.vqSizeMode & kDtSizeMask);
        batch.hdr.mode3 = (hkey.vqSizeMode & kDtModeMask) |
                          static_cast<uint32_t>(0x1ffffffu & (hkey.vqAdjusted >> 3));
    }
    // Reserve the expected vertex count once so Emit's push_back never has to
    // grow/reallocate the buffer. Clipping can add a few vertices, so allow a
    // small margin. The vector is still freed with the batch each frame (the
    // old batch pool caused KOS heap corruption).
    std::vector<pvr_vertex_t>& batchVerts = (overlay || translucent) ? g_trVerts : g_opVerts;
    const uint32_t batchStart = static_cast<uint32_t>(batchVerts.size());
    static std::vector<pvr_vertex_t> wireVerts;
    wireVerts.clear();
    {
        std::size_t estimated = 0;
        switch (mode) {
        case 4: estimated = drawCount; break;                       // GL_TRIANGLES: drawCount is vertices
        case 5: estimated = count > 2 ? (count - 2) * 3 : 0; break; // strip
        case 6: case 9: estimated = count > 2 ? (count - 2) * 3 : 0; break;
        case 7: estimated = (count / 4) * 6; break;                 // quads
        case 8: estimated = count / 2 > 1 ? ((count / 2) - 1) * 6 : 0; break;
        default: break;
        }
        batchVerts.reserve(batchStart + estimated + 32);
    }

    // Optional magenta wireframe. The textured triangles above are still
    // submitted; this adds thin opaque edge quads on top so extra/hidden
    // faces become visible. Restricted to the 3D pass (phase 1) to keep the
    // HUD readable.
    const bool wireframe = (g_DebugWireframe != 0) && (g_dcRenderPhase == 1);
    Batch wire;
    if (wireframe) {
        // Same list/blend setup the HUD glyph quads use (proven on PVR).
        // Alpha is 255, so the magenta lines are fully opaque.
        pvr_poly_cxt_t wctx;
        pvr_poly_cxt_col(&wctx, PVR_LIST_TR_POLY);
        wctx.blend.src_enable = 1;
        wctx.blend.dst_enable = 1;
        wctx.blend.src = PVR_BLEND_SRCALPHA;
        wctx.blend.dst = PVR_BLEND_INVSRCALPHA;
        wctx.depth.comparison = PVR_DEPTHCMP_ALWAYS;
        wctx.depth.write = PVR_DEPTHWRITE_DISABLE;
        wctx.gen.culling = PVR_CULLING_NONE;
        pvr_poly_compile(&wire.hdr, &wctx);
    }
    constexpr uint32_t kWireArgb = 0xFFFF00FFu;   // AARRGGBB: magenta

    // The GL backend transforms vertices in its vertex shader; the DC backend
    // must do it here. Producers pass world/object-space positions for 3D and
    // already-ortho screen coordinates for 2D - both go through MVP + viewport
    // exactly like SetRasterPosition(). Without this, the login background is
    // drawn with raw world coordinates (thousands of pixels) and its textures
    // tile across the whole framebuffer.
    const int* vp = RenderState::Get().viewport;
    // bruces_balls projection: load the combined model-view-projection matrix
    // into XMTRX once for the whole batch, then transform each vertex on the
    // SH4 FPU (shz_xmtrx_transform_vec4) instead of hand-multiplying a 4x4 in
    // C++. Perspective division uses shazam's hardware reciprocal
    // (shz_invf_fsrra), exactly like the Bruce's Balls example. The final
    // NDC->screen-space + viewport mapping matches the PVR requirement of
    // top-down framebuffer coords and 1/w depth (cleared to 0, GREATER).
    // Temporary verification counters: how many triangles the near-plane clip
    // dropped (fully behind) vs rebuilt (straddling). Logged once.
    static unsigned s_clipDropped = 0, s_clipClipped = 0;
    alignas(8) shz_mat4x4_t shm;
    std::memcpy(shm.elem, RenderState::ModelViewProjection(), 16 * sizeof(float));
    shz_xmtrx_load_4x4(&shm);
    // Homogeneous clip-space transform, kept separate from the perspective
    // divide. The GL backend leaves clipping to the GPU, but the TA has no
    // vertex stage: a vertex behind the eye (clip.w <= 0) must be clipped
    // against the near plane BEFORE dividing, otherwise the old 0.0001 clamp
    // sent it to +/-billions and its triangle stretched across the whole
    // screen (the "polygon pulled to the map origin" bug).
    auto transform = [&](const float* in, float* clip) {
        shz_vec4_t c = shz_xmtrx_transform_vec4(
            shz_vec3_vec4(shz_vec3_init(in[0], in[1], in[2]), 1.0f));
        clip[0] = c.x; clip[1] = c.y; clip[2] = c.z; clip[3] = c.w;
    };
    // Perspective divide + viewport mapping. Only valid for clip[3] > 0.
    auto divide = [&](const float* clip, float* out) {
        float cw = clip[3];
        // Clipped vertices satisfy |x|,|y| <= w, so a tiny positive w still maps
        // to a bounded screen coordinate - no explosion.
        if (cw < 0.000001f) cw = 0.000001f;
        const float invw = shz_invf_fsrra(cw);
        out[0] = vp[0] + (clip[0] * invw + 1.0f) * vp[2] * 0.5f;
        // GL viewport coords are bottom-up; PVR's framebuffer is top-down.
        // vp[1] is the GL bottom edge, so the viewport's top-down top row is
        // (framebufferHeight - vp[1] - vp[3]). The old `vp[1] + vp[3] - ...`
        // treated vp[1] as a top-down origin and shifted the whole 3D image
        // down by vp[1] pixels (a 48 px clear-colour band at the top).
        const float fbH = (float)gWindow.GetHeight();
        out[1] = (fbH - (float)vp[1] - (float)vp[3]) +
                 (1.0f - clip[1] * invw) * (float)vp[3] * 0.5f;
        // PVR depth is cleared to 0 and uses GREATER, so near must map to 1.
        out[2] = 1.0f - (clip[2] * invw + 1.0f) * 0.5f;
        // 2D overlay (HUD): pin to the very front of the depth range so no 3D
        // poly - opaque or translucent - can be drawn in front of it. Overlay
        // polys are all in the translucent list (see `list` above) and sorted
        // back-to-front, so equal Z=1.0 keeps their submission order.
        if (overlay) out[2] = 1.0f;
    };

    // Screen-space magenta edges for one triangle. Each edge is a thin quad in
    // the same PVR vertex stream, so no extra primitive format is needed.
    auto addWire = [&](const float* a, const float* b, const float* c) {
        const float uv[2] = {0.0f, 0.0f};
        auto edge = [&](const float* p, const float* q) {
            const float dx = q[0] - p[0], dy = q[1] - p[1];
            const float len = sqrtf(dx * dx + dy * dy);
            if (len < 0.5f) return;
            const float hw = 1.0f;
            const float nx = -dy / len * hw, ny = dx / len * hw;
            // Pin to the very front so the TA's translucent sort cannot bury
            // the edges behind the textured faces of the same mesh.
            const float v0[3] = {p[0] + nx, p[1] + ny, 1.0f};
            const float v1[3] = {q[0] + nx, q[1] + ny, 1.0f};
            const float v2[3] = {p[0] - nx, p[1] - ny, 1.0f};
            const float v3[3] = {q[0] - nx, q[1] - ny, 1.0f};
            Emit(wireVerts, v0, uv, kWireArgb, false);
            Emit(wireVerts, v1, uv, kWireArgb, false);
            Emit(wireVerts, v2, uv, kWireArgb, false);
            Emit(wireVerts, v3, uv, kWireArgb, true);
        };
        edge(a, b); edge(b, c); edge(c, a);
    };

    // One vertex promoted to clip space, carrying the interpolants needed to
    // rebuild a clipped edge exactly (position for shadows, uv/colour for the
    // raster).
    struct ClipVertex {
        float clip[4], position[3], uv[4], color[4];
        float screen[3];
        uint32_t argb;
        uint8_t mask;
    };
    const bool farClip = DcFarPlaneClip != 0;
    auto toClip = [&](const Vertex& v) {
        ClipVertex c;
        transform(v.position, c.clip);
        std::memcpy(c.position, v.position, sizeof(c.position));
        c.uv[0]=v.uv[0];c.uv[1]=v.uv[1];c.uv[2]=0.0f;c.uv[3]=1.0f;
        BufferedDraw::UnpackRGBA8(v.color, c.color);
        const float cw = c.clip[3];
        uint8_t mask = 0;
        if (cw <= 0.0f) mask |= 64;
        if (c.clip[2] + cw < 0.0f) mask |= 1;
        if (c.clip[0] + cw < 0.0f) mask |= 2;
        if (cw - c.clip[0] < 0.0f) mask |= 4;
        if (c.clip[1] + cw < 0.0f) mask |= 8;
        if (cw - c.clip[1] < 0.0f) mask |= 16;
        if (farClip && cw - c.clip[2] < 0.0f) mask |= 32;
        c.mask = mask;
        if (mask == 0) {
            divide(c.clip, c.screen);
            c.argb = depthView ? ZArgb(c.screen[2]) : ToArgb(c.color);
        }
        return c;
    };

    // Project each input vertex ONCE. Indexed meshes reference the same corner
    // from 2-6 triangles; projecting per triangle was the dominant object cost.
    // Scratch storage is function-local (never retained in a Batch) so the KOS
    // heap corruption that killed the old batch pool cannot recur.
    static std::vector<ClipVertex> s_clips;
    s_clips.clear();
    s_clips.reserve(count);
    for (std::size_t i = 0; i < count; ++i) s_clips.push_back(toClip(vertices[i]));
    const auto indexAt = [&](std::size_t i) -> std::size_t {
        return indices ? indices[i] : i;
    };

    auto lerpClip = [](const ClipVertex& a, const ClipVertex& b, float t) {
        ClipVertex r;
        for (int i = 0; i < 4; ++i) r.clip[i] = a.clip[i] + (b.clip[i] - a.clip[i]) * t;
        for (int i = 0; i < 3; ++i) r.position[i] = a.position[i] + (b.position[i] - a.position[i]) * t;
        for (int i = 0; i < 4; ++i) {
            r.uv[i] = a.uv[i] + (b.uv[i] - a.uv[i]) * t;
            r.color[i] = a.color[i] + (b.color[i] - a.color[i]) * t;
        }
        return r;
    };
    auto emitClip = [&](const ClipVertex& c, bool eol) {
        float p[3];
        divide(c.clip, p);
        Emit(batchVerts, p, c.uv, depthView ? ZArgb(p[2]) : ToArgb(c.color), eol);
    };

    // Frustum planes in homogeneous clip space (inside = dot >= 0):
    // near z>=-w, left x>=-w, right x<=w, bottom y>=-w, top y<=w, far z<=w.
    // The TA has no vertex stage and does not reliably clip huge projected
    // coordinates, so every triangle is clipped to the frustum here BEFORE the
    // perspective divide. A vertex just in front of the eye but far to the side
    // otherwise projects to +/-300000 and the triangle becomes a long streak
    // across the whole screen.
    //
    // The FAR plane is toggleable (DcFarPlaneClip, default off): terrain ignores
    // depth testing, so before this CPU clip it kept drawing past the draw
    // distance (the PVR clamps z and fog hides it). Clipping z <= w erased that
    // distant terrain and left a hard background band at the top of the screen.
    // Only x/y matter for screen-space bounding, so the side + near planes do
    // the real work; far stays available for inspection.
    static constexpr float kPlanes[6][4] = {
        {0, 0,  1, 1},
        {1, 0,  0, 1}, {-1, 0, 0, 1},
        {0, 1,  0, 1}, {0, -1, 0, 1},
        {0, 0, -1, 1},
    };
    const int planeCount = farClip ? 6 : 5;
    auto planeDist = [](const float* c, const float* p) {
        return c[0] * p[0] + c[1] * p[1] + c[2] * p[2] + c[3] * p[3];
    };

    // Terrain tile-space UVs are wrapped by the PVR itself (UVCLAMP_NONE), so
    // no per-vertex flooring is needed here; see Emit().
    auto triangle = [&](std::size_t ia, std::size_t ib, std::size_t ic, bool eol) {
        const ClipVertex& a = s_clips[ia];
        const ClipVertex& b = s_clips[ib];
        const ClipVertex& c = s_clips[ic];
        // Fast path: all 3 vertices inside every enabled plane (already divided + packed).
        if ((a.mask | b.mask | c.mask) == 0) {
            Emit(batchVerts, a.screen, a.uv, a.argb, false);
            Emit(batchVerts, b.screen, b.uv, b.argb, false);
            Emit(batchVerts, c.screen, c.uv, c.argb, eol);
            if (wireframe) addWire(a.screen, b.screen, c.screen);
            return;
        }
        // Trivial reject: all 3 vertices outside the same frustum plane.
        if ((a.mask & b.mask & c.mask) != 0) return;
        // Clip the triangle against the side + near planes (Sutherland-Hodgman).
        // A triangle can gain at most one vertex per plane, so 10 slots suffice.
        ClipVertex bufA[10], bufB[10];
        bufA[0] = a; bufA[1] = b; bufA[2] = c;
        ClipVertex* src = bufA;
        ClipVertex* dst = bufB;
        int n = 3;
        for (int pi = 0; pi < planeCount && n >= 3; ++pi) {
            const float* pl = kPlanes[pi];
            int m = 0;
            for (int i = 0; i < n; ++i) {
                const ClipVertex& cur = src[i];
                const ClipVertex& nxt = src[(i + 1) % n];
                const float dc = planeDist(pl, cur.clip);
                const float dn = planeDist(pl, nxt.clip);
                const bool ci = dc >= 0.0f, ni = dn >= 0.0f;
                if (ci) {
                    if (m >= 10) { n = 0; break; }  // guard fixed clip buffer
                    dst[m++] = cur;
                }
                if (ci != ni) {
                    if (m >= 10) { n = 0; break; }
                    const float t = dc / (dc - dn);
                    dst[m++] = lerpClip(cur, nxt, t);
                }
            }
            n = m;
            ClipVertex* tmp = src; src = dst; dst = tmp;
        }
        if (n < 3) { ++s_clipDropped; return; }
        ++s_clipClipped;
        for (int i = 1; i + 1 < n; ++i) {
            emitClip(src[0], false);
            emitClip(src[i], false);
            emitClip(src[i + 1], true);
            if (wireframe) {
                float p0[3], p1[3], p2[3];
                divide(src[0].clip, p0);
                divide(src[i].clip, p1);
                divide(src[i + 1].clip, p2);
                addWire(p0, p1, p2);
            }
        }
    };
    switch (mode) {
    case 4: // Triangles - each triangle is an independent PVR strip. Without
            // EOL per triangle the TA chains them into one strip and fills the
            // gaps between disconnected shapes (e.g. ship rigging ropes).
        for (std::size_t i = 0; i + 2 < drawCount; i += 3)
            triangle(indexAt(i), indexAt(i + 1), indexAt(i + 2), true);
        break;
    case 5: // TriangleStrip - one continuous strip, EOL only at the very end.
        for (std::size_t i = 0; i + 2 < drawCount; ++i)
            triangle(indexAt(i), indexAt(i + 1), indexAt(i + 2), i + 3 >= drawCount);
        break;
    case 6: // TriangleFan
    case 9: // Polygon
        for (std::size_t i = 1; i + 1 < drawCount; ++i)
            triangle(indexAt(0), indexAt(i), indexAt(i + 1), true);
        break;
    case 7: // Quads
        for (std::size_t i = 0; i + 3 < drawCount; i += 4) {
            triangle(indexAt(i), indexAt(i + 1), indexAt(i + 2), true);
            triangle(indexAt(i), indexAt(i + 2), indexAt(i + 3), true);
        }
        break;
    case 8: // QuadStrip
        for (std::size_t i = 0; i + 3 < drawCount; i += 2) {
            triangle(indexAt(i), indexAt(i + 1), indexAt(i + 3), true);
            triangle(indexAt(i), indexAt(i + 3), indexAt(i + 2), true);
        }
        break;
    default: break;   // points/lines: nothing drawable on PVR TA yet
    }
    static bool s_clipLogged = false;
    if (!s_clipLogged && (s_clipDropped || s_clipClipped)) {
        s_clipLogged = true;
        Platform::DCLog("PVR_CLIP dropped=%u clipped=%u", s_clipDropped, s_clipClipped);
    }
    // Route by LIST, not by blend mode: overlay polys are compiled for the
    // translucent list (see `list`) so they must be flushed in that list even
    // when they are opaque. Otherwise the header says TR but the batch is
    // submitted into OP, which draws before every 3D translucent poly.
    // In wireframe mode the filled/textured triangles are suppressed; only
    // the magenta edges are submitted.
    batch.offset = batchStart;
    batch.count = static_cast<uint32_t>(batchVerts.size()) - batchStart;
    if (batch.count > 0 && !wireframe)
        ((overlay || translucent) ? g_translucent : g_opaque).push_back(batch);
    else if (wireframe && batch.count > 0)
        batchVerts.resize(batchStart);
    if (!wireVerts.empty()) {
        wire.offset = static_cast<uint32_t>(g_trVerts.size());
        wire.count = static_cast<uint32_t>(wireVerts.size());
        g_trVerts.insert(g_trVerts.end(), wireVerts.begin(), wireVerts.end());
        g_translucent.push_back(wire);
    }
}

void Submit(unsigned mode, const Vertex* vertices, std::size_t count)
{
    SubmitCore(mode, vertices, count, nullptr, 0);
}
}} // namespace BufferedDraw::GL

// --- MeshDraw: BMD geometry through the same SH4ZAM direct-rendering path --
// No GL objects exist on DC: MeshTopology gives us the de-duplicated corners
// and index stream, we expand them into a triangle vertex stream, and the
// common BufferedDraw::Submit projects/commits it via pvr_dr_target/commit.
namespace MeshDraw { namespace GL {
namespace {
void SetCurrent(const float* color, const float* uv) {
    auto& s = RenderState::Mutable();
    std::memcpy(s.color, color, 4 * sizeof(float));
    s.uv[0] = uv[0];
    s.uv[1] = uv[1];
    s.uv[2] = 0.0f;
    s.uv[3] = 1.0f;
}
void SetCurrent(std::uint32_t color, const float* uv) {
    float rgba[4];
    BufferedDraw::UnpackRGBA8(color, rgba);
    SetCurrent(rgba, uv);
}
}
bool DrawShadow(const void*, const char*, const float*, const float*) { return false; }
void Release() { MeshTopology::Release(); }
void ToggleResident() {}   // no GPU-resident vertex buffers on the TA path
bool Draw(const Input& input) {
    if (input.faceCount <= 0 || input.positionCount <= 0 || !input.faces || !input.positions) return false;
    const bool lit = input.mode == 2 && input.light;
    const bool chrome = input.mode == 4, textured = input.mode == 2;
    if ((lit || chrome) && (input.normalCount <= 0 || !(chrome ? input.chromeUV : input.colors))) return false;
    if (textured && (input.uvCount <= 0 || !input.uv)) return false;
    MeshTopology::Mesh* mesh = MeshTopology::Get(input);
    if (!mesh || mesh->indices.size() < 3) return false;
    if (mesh->minimum.position < 0 || mesh->maximum.position >= input.positionCount) return false;
    if ((lit || chrome) && (mesh->minimum.normal < 0 || mesh->maximum.normal >= input.normalCount)) return false;
    if (textured && (mesh->minimum.uv < 0 || mesh->maximum.uv >= input.uvCount)) return false;

    const auto captured = input.attributes ? *input.attributes
        : BufferedDraw::CaptureAttributes(!lit && !chrome, !textured && !chrome);
    float color[4], uv[4]{0,0,0,1};
    BufferedDraw::UnpackRGBA8(captured.color, color);
    std::copy(captured.uv, captured.uv + 2, uv);
    if (chrome) {
        std::copy(input.bodyLight, input.bodyLight + 3, color);
        color[3] = input.alpha < 1.0f ? input.alpha : 1.0f;
    } else if (lit) {
        color[3] = input.alpha < 1.0f ? input.alpha : 1.0f;
    }

    // Reuse a 32-byte aligned scratch buffer to avoid ~300 heap allocations/frame.
    static std::vector<BufferedDraw::Vertex> cornersScratch;
    cornersScratch.resize(mesh->corners.size());
    BufferedDraw::Vertex* corners = cornersScratch.data();
    for (std::size_t i = 0; i < mesh->corners.size(); ++i) {
        const auto& c = mesh->corners[i];
        auto& v = corners[i];
        std::memcpy(v.position, input.positions + c.position * 3, sizeof(v.position));
        float vertexColor[4]{color[0],color[1],color[2],color[3]};
        if (lit) std::memcpy(vertexColor, input.colors + c.normal * 3, sizeof(float) * 3);
        v.color = BufferedDraw::PackRGBA8(vertexColor[0],vertexColor[1],vertexColor[2],vertexColor[3]);
        std::copy(uv, uv + 2, v.uv);
        if (textured || chrome) {
            const float* t = chrome ? input.chromeUV + c.normal * 2 : input.uv + c.uv * 2;
            v.uv[0] = t[0]; v.uv[1] = t[1];
            if (textured && input.offset) { v.uv[0] += input.u; v.uv[1] += input.v; }
        }
    }
    // Submit the de-duplicated corners with their index stream: SubmitCore
    // projects each corner once instead of re-transforming the same vertex
    // 2-6 times after expanding indices into a temporary triangle vector.
    BufferedDraw::Flush();   // keep draw order: submit anything still pending
    BufferedDraw::GL::SubmitCore(4 /* GL_TRIANGLES */, corners, mesh->corners.size(),
                                 mesh->indices.data(), mesh->indices.size());
    const auto& last = corners[mesh->indices.back()];
    SetCurrent(last.color, last.uv);
    return true;
}
}} // namespace MeshDraw::GL

// Skinning stays on the CPU on DC (input.positions is already posed); the TA
// has no programmable vertex stage, so the resident-buffer API is not used.
namespace Skinning { namespace GL {
#define MU_PVR_STUB(ret, name, params, args) ret name params { return ret{}; }
MU_SKINNING_API(MU_PVR_STUB)
#undef MU_PVR_STUB
}}

// GL-direct profiling / terrain entry points excluded from the KOS build.
namespace RenderProfileGL {
void BeginFrame(int) {}
void SetPass(RenderProfile::Pass) {}
void EndFrame() {}
void Release() {}
std::uint64_t SkippedFrames() { return 0; }
std::uint64_t SkippedSegments() { return 0; }
bool Supported() { return false; }
void ObserveProgram(unsigned) {}
void ObserveTexture(unsigned, unsigned) {}
} // namespace RenderProfileGL
namespace TerrainRendererGL {
TerrainDraw::Result Draw(const TerrainDraw::FrameData&, const std::vector<TerrainDraw::Tile>&)
{
    TerrainDraw::Result result{};
    result.drawn = false;
    result.reason = "Terreno: sin backend PVR";
    return result;
}
bool BoundSourceTexture() { return false; }
bool SourceTexture(std::uint32_t) { return false; }
void Release() {}
} // namespace TerrainRendererGL
