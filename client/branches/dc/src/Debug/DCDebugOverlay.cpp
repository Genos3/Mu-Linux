// DCDebugOverlay.cpp — opt-in yellow stats HUD for the Dreamcast build.
//
// Uses the same RenderText/TextAtlas path as the FPS counter, so the glyphs go
// through BufferedDraw and end up in the PVR translucent list at Z=1 (on top).

#include "stdafx.h"
#include "Debug/DCDebugOverlay.h"
#include "Scene/ObjectRegistry.h"
#include "Scene/ModelRing.h"
#include "Platform/Text.h"

#if defined(__DREAMCAST__)
#include <malloc.h>   // mallinfo()
#endif

unsigned int g_DcTrianglesThisFrame = 0;

void DCDebugHud_BeginFrame()
{
    g_DcTrianglesThisFrame = 0;
}

void DCDebugHud_AddTriangles(unsigned int triangles)
{
    g_DcTrianglesThisFrame += triangles;
}

// Main RAM used by the malloc heap. On DC this is the meaningful "RAM used"
// figure; the static .data/.bss arrays are always resident.
static std::size_t DCDebugHud_RamUsedBytes()
{
#if defined(__DREAMCAST__)
    struct mallinfo info = mallinfo();
    return static_cast<std::size_t>(info.uordblks);
#else
    return 0;
#endif
}

void DCDebugHud_Draw()
{
    if (g_DebugMode == 0) {
        return;
    }

    // Snapshot before emitting our own text quads so the count describes the
    // scene, not the overlay itself.
    const unsigned int triangles = g_DcTrianglesThisFrame;
    const std::size_t objects = SceneObjects::LiveNodes().size();
    const std::size_t ramBytes = DCDebugHud_RamUsedBytes();
    const std::size_t vramBytes = DCPVR_TextureMemoryBytes();

    // Keep the rest of the HUD's text state intact.
    float savedColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    Gfx::CurrentColor(savedColor);
    const DWORD savedText = m_dwTextColor;
    const DWORD savedBack = SetBackgroundTextColor;

    gFont.SelectFont(gFont.GetTextDC(),
                     (HGDIOBJ)(uintptr_t)gFont.GetFont(FONT_NORMAL));

    // Text renderer multiplies the glyph colour by the caller's Gfx colour,
    // so force white to get the exact yellow below at full brightness.
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    m_dwTextColor = 0xFF00FFFF;      // yellow in ABGR (A=FF B=00 G=FF R=FF)
    SetBackgroundTextColor = 0;      // transparent background

    char line[128];
    int y = 4;
    const int maxWidth = (int)(620 * gWindow.GetWidth() / 640);
    const int step = 18;

    // p2 must be 0: UI_RenderText turns non-zero into "centered" (style 2).
    Platform::TextFormatSecure(line, "Triangles/frame: %u", triangles);
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "Objects: %lu", (unsigned long)objects);
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "RAM: %.2f MB used",
                               (double)ramBytes / (1024.0 * 1024.0));
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "VRAM (textures): %.2f MB",
                               (double)vramBytes / (1024.0 * 1024.0));
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "Ring evict=%u fail=%u",
                               g_ModelRingEvictions, g_ModelRingFailures);
    RenderText(4, y, line, maxWidth, 0, nullptr);

    m_dwTextColor = savedText;
    SetBackgroundTextColor = savedBack;
    Gfx::Color4fv(savedColor);
}
