#pragma once

// Bounded model-data cache: resident models live in one fixed-size ring
// buffer. Entries carry the user's 32x-style enabled/offset/prev/next state.
void ModelRing_Init(unsigned capacityBytes);
void ModelRing_Shutdown();
bool ModelRing_Take(int type);     // ensure model data resident + enabled
void ModelRing_Release(int type);  // no active instances left for this type
void ModelRing_Pin(int type, bool pinned);  // protect a type with live instances
int  ModelRing_Ready();
// Diagnostics for the debug HUD.
extern unsigned g_ModelRingFailures;   // Take() refused (ring full / pinned)
extern unsigned g_ModelRingEvictions;  // entries invalidated by a wrap/no-room
