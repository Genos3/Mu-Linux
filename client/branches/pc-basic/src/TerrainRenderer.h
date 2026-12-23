#pragma once
#include "TerrainDraw.h"
namespace TerrainRendererGL {
TerrainDraw::Result Draw(const TerrainDraw::FrameData& frame,const std::vector<TerrainDraw::Tile>& tiles);
bool BoundSourceTexture();
bool SourceTexture(unsigned int handle);
void Release();
}
