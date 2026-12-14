#pragma once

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
