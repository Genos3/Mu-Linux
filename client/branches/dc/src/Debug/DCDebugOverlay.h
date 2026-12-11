#pragma once
#include <cstddef>

// DCDebugOverlay — opt-in yellow stats HUD for the Dreamcast build.
//
// Enable with the global `g_DebugMode` (declared in globals.h, defined in
// globals.cpp). With it at 0 nothing is drawn and no work is done.
//
// The overlay shows, in the top-left:
//   - triangles submitted during the frame
//   - live scene objects (SceneObjects registry)
//   - main RAM currently used by malloc (16 MB DC)
//   - PVR texture memory in use
//
// Triangle counting hooks BufferedDraw::GL::Submit in the DC PVR backend;
// MeshDraw::GL::Draw expands into that same submit path, so both are counted.

// Per-frame counter. Reset by DCDebugHud_BeginFrame().
extern unsigned int g_DcTrianglesThisFrame;

void DCDebugHud_BeginFrame();
void DCDebugHud_AddTriangles(unsigned int triangles);

// Draw the overlay. Must be called while the 2D HUD pass is still open
// (g_dcRenderPhase == 2, between GL_Begin2D and GL_End2D).
void DCDebugHud_Draw();

// Implemented in Render/Backend/DC/DCPVR.cpp: sum of current PVR texture
// allocations (g_textures is private to that translation unit).
std::size_t DCPVR_TextureMemoryBytes();
