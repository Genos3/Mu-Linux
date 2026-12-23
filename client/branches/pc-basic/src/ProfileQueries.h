#pragma once
#include "RenderProfile.h"
namespace RenderProfileGL {
void BeginFrame(int map);
void SetPass(RenderProfile::Pass pass);
void EndFrame();
void Release();
unsigned long long SkippedFrames();
unsigned long long SkippedSegments();
bool Supported();
// Sólo se usa al perfilar; consulta el binding previo, no mantiene otro caché.
void ObserveProgram(unsigned program);
void ObserveTexture(unsigned target,unsigned texture);
}
