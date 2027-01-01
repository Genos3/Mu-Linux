// FontFrontendDC.cpp — CFont implementation for the Dreamcast build.
// No Win32 GDI: text metrics and glyph bitmaps come from the offline-baked
// Arial coverage table (DCFontBaked.cpp), through the GlyphAtlas GPU cache.
#include "stdafx.h"
#include "Font.h"
#include "GlyphAtlas.h"
#include "Text.h"
#include <string.h>

#ifdef __DREAMCAST__

bool DCFont_BakedGlyph(uint32_t cp, int& advance, int& left, int& top,
                       int& w, int& h, const uint8_t*& cov);

namespace {
int s_height = 13;
int s_selected = FONT_NORMAL;
unsigned s_generation = 1;
const char* const kFaceNames[] = { "Arial" };
}

CFont gFont;

void CFont::Create(DWORD /*windowWidth*/) { s_height = 13; ++s_generation; }
void CFont::Reload(DWORD windowWidth) { Create(windowWidth); }
int CFont::GetFaceCount() { return 1; }
const char* CFont::GetFaceName(int index) { return (index == 0) ? kFaceNames[0] : ""; }
int CFont::FindFace(const char* name) {
    return (name && strcmp(name, kFaceNames[0]) == 0) ? 0 : -1;
}
void CFont::Release() { ++s_generation; }
void CFont::CreateTextSurface(HDC, LONG, LONG) {}
HGDIOBJ CFont::SelectFont(HDC, HGDIOBJ font) {
    s_selected = (font == (HGDIOBJ)2) ? FONT_BIG : (font == (HGDIOBJ)1) ? FONT_BOLD : FONT_NORMAL;
    return font;
}
HFONT CFont::CurrentFont(HDC) const { return (HFONT)(uintptr_t)(s_selected + 1); }
BOOL CFont::MeasureText(HDC, LPCSTR text, int count, SIZE* size) {
    if (!size) return FALSE;
    int width = 0;
    if (text && count > 0) {
        for (int i = 0; i < count; ++i) {
            int adv = 0, l = 0, t = 0, w = 0, h = 0;
            const uint8_t* cov = nullptr;
            width += DCFont_BakedGlyph((unsigned char)text[i], adv, l, t, w, h, cov) ? adv : s_height / 2;
        }
    }
    size->cx = width;
    size->cy = s_height;
    return TRUE;
}
BOOL CFont::MeasureText32(HDC dc, LPCSTR text, int count, SIZE* size) {
    return MeasureText(dc, text, count, size);
}
BOOL CFont::TextMetrics(HDC, TEXTMETRICA* metrics) {
    if (!metrics) return FALSE;
    memset(metrics, 0, sizeof(*metrics));
    metrics->tmHeight = s_height;
    metrics->tmAscent = (s_height * 3) / 4;
    metrics->tmDescent = s_height - metrics->tmAscent;
    metrics->tmAveCharWidth = s_height / 2;
    metrics->tmMaxCharWidth = s_height;
    return TRUE;
}
BOOL CFont::DrawTextMask(HDC, int, int, LPCSTR, int) { return TRUE; }
BOOL CFont::BuildGlyphs(HDC, unsigned first, unsigned count, GlyphAtlas::Bitmap* out) {
    if (!out) return FALSE;
    for (unsigned i = 0; i < count; ++i) {
        GlyphAtlas::Bitmap& g = out[i];
        g = GlyphAtlas::Bitmap();
        int adv = 0, l = 0, t = 0, w = 0, h = 0;
        const uint8_t* cov = nullptr;
        if (!DCFont_BakedGlyph(first + i, adv, l, t, w, h, cov)) continue;
        g.advanceX = (float)adv;
        g.advanceY = 0;
        g.left = (float)l;
        g.bottom = (float)(-h);
        g.width = w;
        g.height = h;
        if (w > 0 && h > 0 && size_t(w) * h <= sizeof(g.coverage))
            memcpy(g.coverage, cov, size_t(w) * h);
    }
    return TRUE;
}
void CFont::BeginTextMask() {}
void CFont::SetMaskColor(DWORD color) { m_MaskColor = color; }
const TextEngine::ShapedText* CFont::Shape(HDC, LPCSTR, int) { return nullptr; }

#endif
