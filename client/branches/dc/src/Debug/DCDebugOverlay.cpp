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
unsigned int g_DcTransformedVertices = 0;
unsigned int g_DcProjectedVertices = 0;
unsigned int g_DcSubmitsThisFrame = 0;

float g_DcMsSimulation   = 0.0f;
float g_DcMsScene        = 0.0f;
float g_DcMsTerrain      = 0.0f;
float g_DcMsObjects      = 0.0f;
float g_DcMsHud          = 0.0f;
float g_DcMsSubmit       = 0.0f;
float g_DcMsPresentWait  = 0.0f;
float g_DcMsTotal        = 0.0f;

void DCDebugHud_BeginFrame()
{
    g_DcTrianglesThisFrame = 0;
    g_DcSubmitsThisFrame = 0;
    g_DcTransformedVertices = 0;
    g_DcProjectedVertices = 0;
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
    const float exactFps = (g_DcMsTotal > 0.01f) ? (1000.0f / g_DcMsTotal) : FPS;
    Platform::TextFormatSecure(line, "FPS: %.2f", exactFps);
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "Skin verts: %u", g_DcTransformedVertices);
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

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

    Platform::TextFormatSecure(line, "Arena evict=%u compact=%u fail=%u",
                               g_ModelRingEvictions, g_ModelRingCompactions,
                               g_ModelRingFailures);
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "Static arena: %u/%u KB",
                               ModelRing_BytesUsed() / 1024,
                               static_cast<unsigned>(ModelRing_Ready()) / 1024);
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "Submits: %u", g_DcSubmitsThisFrame);
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "Sim %.1f Scene %.1f ms",
                               g_DcMsSimulation, g_DcMsScene);
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "TA %.1f Wait %.1f Tot %.1f ms",
                               g_DcMsSubmit, g_DcMsPresentWait, g_DcMsTotal);
    RenderText(4, y, line, maxWidth, 0, nullptr);
    y += step;

    Platform::TextFormatSecure(line, "Terr %.1f Obj %.1f HUD %.1f ms",
                               g_DcMsTerrain, g_DcMsObjects, g_DcMsHud);
    RenderText(4, y, line, maxWidth, 0, nullptr);

    m_dwTextColor = savedText;
    SetBackgroundTextColor = savedBack;
    Gfx::Color4fv(savedColor);
}
