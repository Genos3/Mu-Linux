#include "stdafx.h"
#include "GlyphAtlas.h"
#include "BufferedDraw.h"

namespace GlyphAtlas {
namespace {
constexpr int kGlyphs = 256;
#if defined(__DREAMCAST__)
constexpr int kAtlases = 2;
#else
constexpr int kAtlases = 8;
#endif
struct Atlas {
    unsigned key = 0;
    Bitmap glyphs[kGlyphs];
};
Atlas s_atlases[kAtlases];

Atlas* Find(unsigned key) {
    if (!key) return nullptr;
    for (int i = 0; i < kAtlases; ++i)
        if (s_atlases[i].key == key) return &s_atlases[i];
    return nullptr;
}
}

bool Build(unsigned key, const Bitmap* glyphs, unsigned count) {
    if (!key || !glyphs || count > kGlyphs) return false;
    Atlas* slot = nullptr;
    for (int i = 0; i < kAtlases; ++i)
        if (s_atlases[i].key == 0) { slot = &s_atlases[i]; break; }
    if (!slot) slot = Find(key);
    if (!slot) return false;
    memset(slot->glyphs, 0, sizeof(slot->glyphs));
    memcpy(slot->glyphs, glyphs, (size_t)count * sizeof(Bitmap));
    slot->key = key;
    return true;
}

void Forget(unsigned key) {
    Atlas* slot = Find(key);
    if (slot) { slot->key = 0; memset(slot->glyphs, 0, sizeof(slot->glyphs)); }
}

void Release() {
    for (int i = 0; i < kAtlases; ++i) {
        s_atlases[i].key = 0;
        memset(s_atlases[i].glyphs, 0, sizeof(s_atlases[i].glyphs));
    }
}

bool Draw(unsigned key, float x, float y, const char* text, int len, int left, int right, int vh) {
    const Atlas* atlas = Find(key);
    if (!atlas || !text || len <= 0) return false;
    float penX = x;
    float color[4];
    memcpy(color, BufferedDraw::stream.color, sizeof(color));
    BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
    BufferedDraw::Color4f(color[0], color[1], color[2], color[3]);
    for (int i = 0; i < len; ++i) {
        const unsigned char ch = (unsigned char)text[i];
        const Bitmap& g = atlas->glyphs[ch];
        if (g.width > 0 && g.height > 0 && g.width <= 64 && g.height <= 64 &&
            (size_t)g.width * (size_t)g.height <= sizeof(g.coverage)) {
            const float gx = penX + (float)g.left;
            const float gy = y + (float)g.bottom;
            for (int row = 0; row < g.height; ++row) {
                const unsigned char* bits = g.coverage + (size_t)row * g.width;
                const float py = gy + (float)row;
                if (vh > 0 && (py < 0.0f || py >= (float)vh)) continue;
                int col = 0;
                while (col < g.width) {
                    if (!bits[col]) { ++col; continue; }
                    const int start = col;
                    while (col < g.width && bits[col]) ++col;
                    const float px0 = gx + (float)start;
                    const float px1 = gx + (float)col;
                    if (px1 < (float)left) continue;
                    if (px0 >= (float)right) continue;
                    BufferedDraw::Vertex2f(px0, py);
                    BufferedDraw::Vertex2f(px1, py);
                    BufferedDraw::Vertex2f(px1, py + 1.0f);
                    BufferedDraw::Vertex2f(px0, py + 1.0f);
                }
            }
        }
        penX += g.advanceX;
    }
    BufferedDraw::End();
    return true;
}
}
