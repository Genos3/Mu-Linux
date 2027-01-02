#pragma once

// GDI glyph bitmaps (GetGlyphOutlineA) drawn as batched textured/flat quads.
namespace GlyphAtlas {
struct Bitmap {
    int left=0, bottom=0, width=0, height=0;
    float advanceX=0, advanceY=0;
#if defined(__DREAMCAST__)
    unsigned char coverage[1024];
#else
    unsigned char coverage[4096];
#endif
};
bool Build(unsigned key, const Bitmap* glyphs, unsigned count);
bool Draw(unsigned key, float x, float y, const char* text, int len, int left, int right, int vh);
void Forget(unsigned key);
void Release();
}
