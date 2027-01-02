#pragma once
// TerrainLightCache.h — 3x3-cell (48x48-tile) windowed terrain light/height cache
// for the Dreamcast build. Reads pre-baked TLB2 TerrainLightCells.bin chunks from
// the CD on demand with hysteresis, instead of keeping full 256x256 float maps in
// 16 MB main RAM. Ported from branches/dc in plain C style.

namespace TerrainLightCache {
bool Open(const char* lightAssetPath);
bool BeginFrame(int minGridX, int maxGridX, int minGridY, int maxGridY);
bool IsConfigured();
const float* GetByIndex(int index);
float* GetMutableByGrid(int x, int y);
float GetHeightByIndex(int index);
float GetHeightByGrid(int x, int y);
float* LiveData();
float* HeightData();
const float* LegacyMapPointer();
const float* LegacyHeightPointer();
}
