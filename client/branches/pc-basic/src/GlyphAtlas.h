#pragma once
#include <vector>

// Glyph bitmap data for GDI GetGlyphOutlineA; the SDL atlas renders are gone.
namespace GlyphAtlas {
struct Bitmap {
    int left=0,bottom=0,width=0,height=0;
    float advanceX=0,advanceY=0;
    std::vector<unsigned char> coverage;
};
inline bool Build(unsigned, const Bitmap*, unsigned) { return false; }
inline bool Draw(unsigned, float, float, const char*, int, int, int) { return false; }
inline void Forget(unsigned) {}
inline void Release() {}
}
