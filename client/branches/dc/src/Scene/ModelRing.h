#pragma once

// Model data cache. Set MU_STATIC_MAP_MODEL_ARENA_ENABLED to 1 in ModelRing.cpp
// to select the fixed, non-evicting fallback instead of the bounded ring.
void ModelRing_Init(unsigned capacityBytes);
void ModelRing_Shutdown();
bool ModelRing_Take(int type);     // ensure model data resident + enabled
void ModelRing_Release(int type);  // no active instances left for this type
void ModelRing_Pin(int type, bool pinned);  // protect a type with live instances
int  ModelRing_Ready();
unsigned ModelRing_BytesUsed();
// D3M loaders reserve one aligned extent and place all runtime arrays directly
// into it, avoiding the legacy heap-then-copy path.
bool ModelRing_LoadRequested(int type);
bool ModelRing_BeginLoad(int type, unsigned bytes);
void* ModelRing_LoadAlloc(unsigned bytes);
bool ModelRing_EndLoad(int type);
void ModelRing_AbortLoad(int type);
// Diagnostics for the debug HUD.
extern unsigned g_ModelRingFailures;   // Take() refused (ring full / pinned)
extern unsigned g_ModelRingEvictions;  // entries invalidated by a wrap/no-room
extern unsigned g_ModelRingCompactions; // no-room compaction attempts
