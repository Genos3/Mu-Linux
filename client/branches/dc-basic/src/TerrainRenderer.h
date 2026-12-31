#pragma once
#include "TerrainDraw.h"
#include "MuContainers.h"
MU_VEC_TYPE(TerrainDraw::Tile, TileVec);
namespace TerrainRendererGL {
TerrainDraw::Result Draw(const TerrainDraw::FrameData& frame,const TileVec& tiles);
bool BoundSourceTexture();
bool SourceTexture(unsigned int handle);
void Release();
}
