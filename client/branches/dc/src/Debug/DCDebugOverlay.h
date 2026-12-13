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
extern unsigned int g_DcTransformedVertices;   // bone-skinned vertices this frame
extern unsigned int g_DcProjectedVertices;     // vertices projected through MVP this frame
extern unsigned int g_DcSubmitsThisFrame;

// Phase timings in milliseconds (measured with the DC microsecond timer).
extern float g_DcMsSimulation;    // multi-tick game logic
extern float g_DcMsScene;         // Render_Scene3D (3D + HUD)
extern float g_DcMsTerrain;       // terrain tile pass
extern float g_DcMsObjects;       // streamed map objects (BMD meshes)
extern float g_DcMsHud;           // 2D HUD pass
extern float g_DcMsSubmit;        // DCPVR_SceneFinish (TA flush)
extern float g_DcMsPresentWait;   // pvr_wait_ready
extern float g_DcMsTotal;         // whole Game_MainLoop

void DCDebugHud_BeginFrame();
void DCDebugHud_AddTriangles(unsigned int triangles);

// Draw the overlay. Must be called while the 2D HUD pass is still open
// (g_dcRenderPhase == 2, between GL_Begin2D and GL_End2D).
void DCDebugHud_Draw();

// Implemented in Render/Backend/DC/DCPVR.cpp: sum of current PVR texture
// allocations (g_textures is private to that translation unit).
std::size_t DCPVR_TextureMemoryBytes();
