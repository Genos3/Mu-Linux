// Font.cpp — CFont. Ver Font.h.

#include "stdafx.h"
#include "GlyphAtlas.h"
#include <algorithm>
#include <cstdlib>
#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#endif
#include "Font.h"
#include "UserSettings.h"
#include "TextCore.h"

CFont gFont;

HGDIOBJ CFont::SelectFont(HDC dc, HGDIOBJ font)
{
#ifdef _WIN32
    return ::SelectObject(dc, font);
#else
    if (dc != m_hTextDC) return nullptr;
    for (int i = 0; i < MAX_FONT_TYPES; ++i) {
        if (font == m_Fonts[i]) {
            auto previous = m_Fonts[m_SelectedFont];
            m_SelectedFont = i;
            return previous;
        }
    }
    return nullptr;
#endif
}
HFONT CFont::CurrentFont(HDC dc) const
{
#ifdef _WIN32
    return (HFONT)::GetCurrentObject(dc, OBJ_FONT);
#else
    return dc == m_hTextDC ? m_Fonts[m_SelectedFont] : nullptr;
#endif
}


void CFont::Create(DWORD windowWidth)
{
    const UserFontSettings& cfg = gUserSettings.GetFont();
    if (cfg.present) {
        // DESVIACION (DLL, Font.cpp): la fuente sale de Config.ini [Font]. El
        // alto es fijo (no depende de la resolución), con tope 25; la fuente
        // común puede ir en negrita (FontBold) y la grande mide el doble.
        m_Height = cfg.height;
        const DWORD pitch = DEFAULT_PITCH;
        m_Fonts[FONT_NORMAL] = CreateFontA(m_Height, cfg.width, 0, 0,
                                           cfg.bold ? FW_BOLD : FW_NORMAL,
                                           cfg.italic, cfg.underline, cfg.strikeOut,
                                           cfg.charset, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           cfg.quality, pitch, cfg.faceName);
        m_Fonts[FONT_BOLD]   = CreateFontA(m_Height, cfg.width, 0, 0, FW_BOLD,
                                           cfg.italic, cfg.underline, cfg.strikeOut,
                                           cfg.charset, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           cfg.quality, pitch, cfg.faceName);
        m_Fonts[FONT_BIG]    = CreateFontA(m_Height * 2, cfg.width, 0, 0, FW_BOLD,
                                           cfg.italic, cfg.underline, cfg.strikeOut,
                                           cfg.charset, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           cfg.quality, pitch, cfg.faceName);
        CreatePortableFonts(windowWidth);
        return;
    }

    // Sin [Font] en Config.ini: como el binario (WinMain, paso 15). El alto
    // depende de la resolución.
    int fontSize = 0x0c;                              // 640x480
    if      (windowWidth == 0x320) fontSize = 0x0d;   // 800
    else if (windowWidth == 0x400) fontSize = 0x0e;   // 1024
    else if (windowWidth >= 0x500) fontSize = 0x0f;   // 1280 o más
    m_Height = fontSize;

    // DESVIACION: el binario usa 129 (HANGEUL_CHARSET) porque su Text.bmd es
    // coreano. El nuestro está en Windows-1252, y con HANGEUL_CHARSET la GDI
    // toma los bytes 0x81..0xFE como primer byte de un par DBCS y se come el
    // carácter siguiente ("da? o" en vez de "daño"). En el original sale de
    // g_dwCharSet según el idioma; para datos en 1252 corresponde DEFAULT_CHARSET.
    const DWORD charSet = DEFAULT_CHARSET;

    m_Fonts[FONT_NORMAL] = CreateFontA(fontSize, 0, 0, 0, 400, 0, 0, 0, charSet, 0, 0, 0, 0, "Arial");
    m_Fonts[FONT_BOLD]   = CreateFontA(fontSize, 0, 0, 0, 700, 0, 0, 0, charSet, 0, 0, 0, 0, "Arial");
    // IDA WinMain 0x41F151: el doble de la base (m_Height - 1), bold.
    m_Fonts[FONT_BIG]    = CreateFontA(2 * (fontSize - 1), 0, 0, 0, 700, 0, 0, 0, charSet, 0, 0, 0, 0, "Arial");
    CreatePortableFonts(windowWidth);
}

void CFont::CreateTextSurface(HDC hdc, LONG width, LONG height)
{
    m_SurfaceWidth = width;
    m_SurfaceHeight = height;
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = width;
    bmi.bmiHeader.biHeight      = -height;   // de arriba hacia abajo
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    m_hTextBitmap = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &m_pTextBits, nullptr, 0);
    m_hTextDC     = CreateCompatibleDC(hdc);
    SelectObject(m_hTextDC, m_hTextBitmap);
    SetBkMode(m_hTextDC, TRANSPARENT);
}

void CFont::Reload(DWORD windowWidth)
{
    for (HFONT& font : m_Fonts) {
#ifdef _WIN32
        if (font) DeleteObject(font);
#endif
        font = nullptr;
    }
    Create(windowWidth);
    if (m_hTextDC) SelectFont(m_hTextDC, m_Fonts[FONT_NORMAL]);
}

void CFont::Release()
{
    for (HFONT& font : m_Fonts) {
#ifdef _WIN32
        if (font) DeleteObject(font);
#endif
        font = nullptr;
    }
#ifdef _WIN32
    if (m_hTextDC)     DeleteDC(m_hTextDC);
    if (m_hTextBitmap) DeleteObject(m_hTextBitmap);
#else
#endif
    m_hTextDC     = NULL;
    m_hTextBitmap = NULL;
    m_pTextBits   = nullptr;
}

#ifdef _WIN32
namespace {
int CALLBACK CollectFace(const LOGFONTA* lf, const TEXTMETRICA*, DWORD, LPARAM param)
{
    // Las familias con '@' son las variantes verticales de las fuentes asiáticas.
    char (*faces)[32] = (char (*)[32])param;
    for (int i = 0; i < 256; ++i) {
        if (!faces[i][0]) { snprintf(faces[i], 32, "%s", lf->lfFaceName); break; }
        if (_stricmp(faces[i], lf->lfFaceName) == 0) break;
    }
    return 1;
}
}

#endif
int CFont::GetFaceCount()
{
    if (m_FaceCount < 0) {
        memset(m_Faces, 0, sizeof(m_Faces));
        LOGFONTA lf = {};
        lf.lfCharSet = DEFAULT_CHARSET;
        HDC dc = GetDC(NULL);
        EnumFontFamiliesExA(dc, &lf, CollectFace, (LPARAM)m_Faces, 0);
        ReleaseDC(NULL, dc);
        int count = 0;
        while (count < 256 && m_Faces[count][0]) ++count;
        qsort(m_Faces, count, sizeof(m_Faces[0]), [](const void* a, const void* b) {
            return _stricmp(*(const char (*)[32])a, *(const char (*)[32])b);
        });
        int unique = 0;
        for (int i = 0; i < count; ++i)
            if (!unique || _stricmp(m_Faces[unique - 1], m_Faces[i]) != 0)
                strcpy(m_Faces[unique++], m_Faces[i]);
        m_FaceCount = unique;
    }
    return m_FaceCount;
}

const char* CFont::GetFaceName(int index)
{
    return index >= 0 && index < GetFaceCount() ? m_Faces[index] : "";
}

int CFont::FindFace(const char* name)
{
    const int count = GetFaceCount();
    for (int i = 0; i < count; ++i)
        if (_stricmp(m_Faces[i], name) == 0) return i;
    return -1;
}

void CFont::CreatePortableFonts(DWORD windowWidth)
{
    ++m_Generation;
    (void)windowWidth;
}

int CFont::SelectedFont(HDC dc) const
{
    const auto selected = CurrentFont(dc);
    for (int i = 0; i < MAX_FONT_TYPES; ++i) if (selected == m_Fonts[i]) return i;
    return FONT_NORMAL;
}

const TextEngine::ShapedText* CFont::Shape(HDC dc, LPCSTR text, int count)
{
    (void)dc; (void)text; (void)count;
    return nullptr;
}

BOOL CFont::MeasureText(HDC dc, LPCSTR text, int count, SIZE* size)
{
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Measure);
    // DESVIACION (Fase 4): el texto está en UTF-8; GDI ANSI recibe 1252.
    const size_t n = text ? size_t(count > 0 ? count : 0) : 0;
    char* src = (char*)malloc(n + 1);
    if (!src) return FALSE;
    memcpy(src, text ? text : "", n); src[n] = 0;
    char legacy[1024];
    TextEngine::ToWindows1252(src, legacy, sizeof(legacy));
    free(src);
    return GetTextExtentPointA(dc, legacy, (int)strlen(legacy), size);
}
BOOL CFont::MeasureText32(HDC dc, LPCSTR text, int count, SIZE* size)
{
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Measure);
    const size_t n = text ? size_t(count > 0 ? count : 0) : 0;
    char* src = (char*)malloc(n + 1);
    if (!src) return FALSE;
    memcpy(src, text ? text : "", n); src[n] = 0;
    char legacy[1024];
    TextEngine::ToWindows1252(src, legacy, sizeof(legacy));
    free(src);
    return GetTextExtentPoint32A(dc, legacy, (int)strlen(legacy), size);
}
BOOL CFont::TextMetrics(HDC dc, TEXTMETRICA* metrics)
{
    return GetTextMetricsA(dc, metrics);
}
void CFont::SetMaskColor(DWORD color)
{
    m_MaskColor = color;
#ifdef _WIN32
    SetTextColor(m_hTextDC, color);
#endif
}
void CFont::BeginTextMask()
{
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Raster);
}
BOOL CFont::DrawTextMask(HDC dc, int x, int y, LPCSTR text, int count)
{
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Raster);
    const size_t n = text ? size_t(count > 0 ? count : 0) : 0;
    char* src = (char*)malloc(n + 1);
    if (!src) return FALSE;
    memcpy(src, text ? text : "", n); src[n] = 0;
    char legacy[1024];
    TextEngine::ToWindows1252(src, legacy, sizeof(legacy));
    free(src);
    return TextOutA(dc, x, y, legacy, (int)strlen(legacy));
}
BOOL CFont::BuildGlyphs(HDC dc, unsigned first, unsigned count, GlyphAtlas::Bitmap* out)
{
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Raster);
#ifdef __DREAMCAST__
    // Glifos pre-horneados offline (DCFontBaked.cpp), sin GDI ni FreeType.
    (void)dc;
    bool DCFont_BakedGlyph(uint32_t cp, int& advance, int& left, int& top,
                           int& w, int& h, const uint8_t*& cov);
    for (unsigned i = 0; i < count; ++i) {
        GlyphAtlas::Bitmap& glyph = out[i];
        glyph = GlyphAtlas::Bitmap();
        int advance = 0, left = 0, top = 0, w = 0, h = 0;
        const uint8_t* cov = nullptr;
        if (!DCFont_BakedGlyph(first + i, advance, left, top, w, h, cov)) continue;
        glyph.advanceX = (float)advance;
        glyph.advanceY = 0;
        glyph.left = (float)left;
        glyph.bottom = (float)(-h);
        glyph.width = w;
        glyph.height = h;
        if (w > 0 && h > 0 && size_t(w) * h <= sizeof(glyph.coverage))
            memcpy(glyph.coverage, cov, size_t(w) * h);
    }
    return TRUE;
#elif defined(MU_SDL_FONTS)
    (void)dc; (void)first; (void)count; (void)out;
    return FALSE;
#else
    // Mismos datos que wglUseFontBitmaps le pasa a glBitmap: caja negra,
    // origen del glifo y avance de celda; filas de arriba hacia abajo,
    // alineadas a 32 bits, que se invierten para la máscara.
    static const MAT2 identity = { {0, 1}, {0, 0}, {0, 0}, {0, 1} };
    unsigned char* bits = nullptr; DWORD bitsCapacity = 0;
    for (unsigned i = 0; i < count; ++i) {
        GlyphAtlas::Bitmap& glyph = out[i];
        glyph = GlyphAtlas::Bitmap();
        GLYPHMETRICS gm = {};
        const DWORD size = GetGlyphOutlineA(dc, first + i, GGO_BITMAP, &gm, 0, nullptr, &identity);
        if (size == GDI_ERROR) {
            INT advance = 0;
            if (GetCharWidth32A(dc, first + i, first + i, &advance)) glyph.advanceX = float(advance);
            continue;
        }
        glyph.advanceX = float(gm.gmCellIncX);
        glyph.advanceY = float(gm.gmCellIncY);
        if (!size) continue;
        bits = (unsigned char*)calloc(size, 1); bitsCapacity = size;
        if (!bits || GetGlyphOutlineA(dc, first + i, GGO_BITMAP, &gm, size, bits, &identity) == GDI_ERROR) { free(bits); bits = nullptr; continue; }
        const int width = int(gm.gmBlackBoxX), height = int(gm.gmBlackBoxY);
        const int stride = ((width + 31) / 32) * 4;
        if (width <= 0 || height <= 0 || size_t(stride) * height > bitsCapacity || size_t(width) * height > sizeof(glyph.coverage)) { free(bits); bits = nullptr; continue; }
        glyph.left = gm.gmptGlyphOrigin.x;
        glyph.bottom = gm.gmptGlyphOrigin.y - height;
        glyph.width = width;
        glyph.height = height;
        memset(glyph.coverage, 0, size_t(width) * height);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                if (bits[size_t(y) * stride + x / 8] & (0x80 >> (x % 8)))
                    glyph.coverage[size_t(height - 1 - y) * width + x] = 255;
        free(bits); bits = nullptr;
    }
    return TRUE;
#endif
}
