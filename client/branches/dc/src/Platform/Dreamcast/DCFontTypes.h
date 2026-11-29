#pragma once
#include <cstdint>
#include <vector>

// DC-only font value types. These mirror the layout of the portable
// Platform::FontGlyph / FontMetrics so Core/Font.h stays unchanged, without
// pulling in the SDL/FreeType font header (and its dependencies) on Dreamcast.
namespace Platform {
struct FontGlyph {
    int advance = 0;
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    std::vector<uint8_t> coverage;   // rows top-to-bottom, 0..255
    std::vector<uint8_t> rgba;       // colour glyph, same rows
};
struct FontMetrics {
    int ascent = 0;
    int height = 0;
};
} // namespace Platform
