#include "stdafx.h"
#include "Terrain/TerrainLightCache.h"
#include "Platform/Dreamcast/MUTrace.h"
#include "Platform/IFileSystem.h"
#include "globals.h"
#include <cstdio>
#include <cstring>

namespace TerrainLightCache {
namespace {
constexpr int kMapSize = 256;
constexpr int kCellTiles = 16;
constexpr int kWindowCells = 3;
constexpr int kWindowSize = kCellTiles * kWindowCells + 1;
constexpr int kChannels = 3;
constexpr int kCellExtent = kCellTiles + 1;
constexpr unsigned kCellSamples = kCellExtent * kCellExtent;
constexpr unsigned kChunkBytes = kCellSamples * (1 + kChannels);
constexpr unsigned kHeaderBytes = 16;

unsigned char s_baked[kWindowSize * kWindowSize * kChannels];
float s_live[kWindowSize * kWindowSize * kChannels];
float s_height[kWindowSize * kWindowSize];
char s_path[128];
int s_originX = -1;
int s_originY = -1;
bool s_configured = false;
bool s_loaded = false;
unsigned s_loadFailures = 0;

bool ValidHeader(FILE* file)
{
    unsigned char header[kHeaderBytes];
    return std::fread(header, 1, sizeof(header), file) == sizeof(header) &&
           std::memcmp(header, "TLB2", 4) == 0 &&
           header[4] == 2 && header[5] == kCellTiles &&
           header[6] == 0 && header[7] == 1 &&
           header[8] == 0 && header[9] == 1 &&
           header[10] == kChannels && header[11] == 1 &&
           header[12] == (kChunkBytes & 0xff) &&
           header[13] == ((kChunkBytes >> 8) & 0xff) &&
           header[14] == 0 && header[15] == 0;
}

FILE* OpenCellFile()
{
    FILE* file = Platform::GetFileSystem().Open(s_path, "rb");
    if (!file) return nullptr;
    if (!ValidHeader(file)) {
        std::fclose(file);
        return nullptr;
    }
    return file;
}

bool ReadCell(FILE* file, int cellX, int cellY, int dstX, int dstY)
{
    unsigned char chunk[kChunkBytes];
    const long offset = static_cast<long>(kHeaderBytes) +
        static_cast<long>(cellY * 16 + cellX) * kChunkBytes;
    if (std::fseek(file, offset, SEEK_SET) != 0 ||
        std::fread(chunk, 1, sizeof(chunk), file) != sizeof(chunk))
        return false;

    const unsigned char* heightChunk = chunk;
    const unsigned char* lightChunk = chunk + kCellSamples;
    for (int y = 0; y <= kCellTiles; ++y) {
        const int row = dstY + y;
        float* heightDst = s_height + row * kWindowSize + dstX;
        const unsigned char* heightSrc = heightChunk + y * kCellExtent;
        unsigned char* lightDst = s_baked +
            (row * kWindowSize + dstX) * kChannels;
        const unsigned char* lightSrc = lightChunk + y * kCellExtent * kChannels;
        for (int x = 0; x <= kCellTiles; ++x) {
            heightDst[x] = static_cast<float>(heightSrc[x]) * 1.5f;
            std::memcpy(lightDst + x * kChannels,
                        lightSrc + x * kChannels, kChannels);
        }
    }
    return true;
}

bool ReadWindow(int firstCellX, int firstCellY)
{
    FILE* file = OpenCellFile();
    if (!file) return false;
    bool ok = true;
    for (int cy = 0; ok && cy < kWindowCells; ++cy) {
        for (int cx = 0; ok && cx < kWindowCells; ++cx)
            ok = ReadCell(file, firstCellX + cx, firstCellY + cy,
                          cx * kCellTiles, cy * kCellTiles);
    }
    std::fclose(file);
    return ok;
}

bool ShiftWindow(int firstCellX, int firstCellY, unsigned& loadedCells)
{
    const int oldFirstCellX = s_originX / kCellTiles;
    const int oldFirstCellY = s_originY / kCellTiles;
    const int dx = firstCellX - oldFirstCellX;
    const int dy = firstCellY - oldFirstCellY;
    if (dx < -1 || dx > 1 || dy < -1 || dy > 1) return false;
    if (dx == 0 && dy == 0) return true;

    FILE* file = OpenCellFile();
    if (!file) return false;

    const int srcX = dx > 0 ? kCellTiles : 0;
    const int dstX = dx < 0 ? kCellTiles : 0;
    const int copyWidth = dx == 0 ? kWindowSize : 2 * kCellTiles + 1;
    const int srcY = dy > 0 ? kCellTiles : 0;
    const int dstY = dy < 0 ? kCellTiles : 0;
    const int copyHeight = dy == 0 ? kWindowSize : 2 * kCellTiles + 1;
    for (int i = 0; i < copyHeight; ++i) {
        const int row = dy < 0 ? copyHeight - 1 - i : i;
        const int sourceRow = srcY + row;
        const int destinationRow = dstY + row;
        std::memmove(s_height + destinationRow * kWindowSize + dstX,
                     s_height + sourceRow * kWindowSize + srcX,
                     copyWidth * sizeof(s_height[0]));
        std::memmove(s_baked + (destinationRow * kWindowSize + dstX) * kChannels,
                     s_baked + (sourceRow * kWindowSize + srcX) * kChannels,
                     copyWidth * kChannels);
    }

    loadedCells = 0;
    bool ok = true;
    for (int cy = 0; ok && cy < kWindowCells; ++cy) {
        for (int cx = 0; ok && cx < kWindowCells; ++cx) {
            const int cellX = firstCellX + cx;
            const int cellY = firstCellY + cy;
            const bool retainedX = cellX >= oldFirstCellX &&
                                   cellX < oldFirstCellX + kWindowCells;
            const bool retainedY = cellY >= oldFirstCellY &&
                                   cellY < oldFirstCellY + kWindowCells;
            if (retainedX && retainedY) continue;
            ok = ReadCell(file, cellX, cellY,
                          cx * kCellTiles, cy * kCellTiles);
            if (ok) ++loadedCells;
        }
    }
    std::fclose(file);
    return ok;
}

int CacheCoordinate(int coordinate, int origin)
{
    coordinate &= 0xff;
    int local = coordinate - origin;
    if (local < 0) local += kMapSize;
    return local >= 0 && local < kWindowSize ? local : -1;
}

void RestoreLiveLight()
{
    for (int i = 0; i < kWindowSize * kWindowSize * kChannels; ++i)
        s_live[i] = static_cast<float>(s_baked[i]) * (1.0f / 255.0f);
}

bool LoadWindow(int firstCellX, int firstCellY)
{
    const int originX = firstCellX * kCellTiles;
    const int originY = firstCellY * kCellTiles;
    if (s_loaded && originX == s_originX && originY == s_originY) return true;
    unsigned loadedCells = kWindowCells * kWindowCells;
    const int dx = firstCellX - s_originX / kCellTiles;
    const int dy = firstCellY - s_originY / kCellTiles;
    const bool canShift = s_loaded && dx >= -1 && dx <= 1 &&
                          dy >= -1 && dy <= 1;
    const bool ok = canShift
        ? ShiftWindow(firstCellX, firstCellY, loadedCells)
        : ReadWindow(firstCellX, firstCellY);
    if (!ok) {
        s_loaded = false;
        if (s_loadFailures++ < 4)
            MU_TRACE("TERRAIN_CACHE: failed to load %s window=(%d,%d)",
                     s_path, firstCellX, firstCellY);
        return false;
    }
    s_originX = originX;
    s_originY = originY;
    s_loaded = true;
    // Live-light restore is the caller's job (BeginFrame / EnsureWindowForPoint),
    // so a shift cannot restore it twice in the same frame.
    if (loadedCells == kWindowCells * kWindowCells) {
        MU_TRACE("TERRAIN_CACHE: loaded %s window=(%d,%d) cells=%u ram=%u",
                 s_path, firstCellX, firstCellY, loadedCells,
                 static_cast<unsigned>(sizeof(s_baked) + sizeof(s_live) + sizeof(s_height)));
    } else {
        MU_TRACE("TERRAIN_CACHE: shifted %s window=(%d,%d) cells=%u",
                 s_path, firstCellX, firstCellY, loadedCells);
    }
    return true;
}

bool EnsureWindowForPoint(int x, int y)
{
    x &= 0xff;
    y &= 0xff;
    if (s_loaded && CacheCoordinate(x, s_originX) >= 0 &&
        CacheCoordinate(y, s_originY) >= 0)
        return true;
    int firstCellX = x / kCellTiles - 1;
    int firstCellY = y / kCellTiles - 1;
    if (firstCellX < 0) firstCellX = 0;
    if (firstCellY < 0) firstCellY = 0;
    if (firstCellX > 13) firstCellX = 13;
    if (firstCellY > 13) firstCellY = 13;
    if (!LoadWindow(firstCellX, firstCellY)) return false;
    RestoreLiveLight();
    return true;
}

float* At(int x, int y)
{
    const int localX = CacheCoordinate(x, s_originX);
    const int localY = CacheCoordinate(y, s_originY);
    if (!s_loaded || localX < 0 || localY < 0) return nullptr;
    return s_live + (localY * kWindowSize + localX) * kChannels;
}
}

bool Open(const char* lightAssetPath)
{
    s_configured = false;
#if defined(__DREAMCAST__)
    if (!lightAssetPath) return false;
    const char* slash = std::strrchr(lightAssetPath, '/');
    const char* backslash = std::strrchr(lightAssetPath, '\\');
    if (!slash || (backslash && backslash > slash)) slash = backslash;
    if (!slash || slash == lightAssetPath) return false;

    const std::size_t worldLength = static_cast<std::size_t>(slash - lightAssetPath);
    if (worldLength + sizeof("Data/TerrainLightCells.bin") >= sizeof(s_path)) return false;
    snprintf(s_path, sizeof(s_path), "Data/%.*s/TerrainLightCells.bin",
             static_cast<int>(worldLength), lightAssetPath);
    s_originX = s_originY = -1;
    s_loaded = false;
    s_configured = true;
    return true;
#else
    (void)lightAssetPath;
    s_configured = true;
    return true;
#endif
}

bool BeginFrame(int minGridX, int maxGridX, int minGridY, int maxGridY)
{
#if defined(__DREAMCAST__)
    if (!s_configured) return false;

    // Hysteresis: the 3x3 window (48x48 tiles) is kept as long as the requested
    // view still fits inside it with one cell of slack on each side. Recomputing
    // the window from the view centre every frame made the origin flip between
    // adjacent cells whenever the frustum jittered across a cell boundary
    // (window=(6,6) <-> (6,7) every frame). Only recenter when the view actually
    // leaves the current window, then load just the cells the new window needs.
    if (s_loaded) {
        const int slack = kCellTiles;
        if (minGridX >= s_originX - slack &&
            maxGridX <= s_originX + kWindowSize - 1 + slack &&
            minGridY >= s_originY - slack &&
            maxGridY <= s_originY + kWindowSize - 1 + slack) {
            RestoreLiveLight();
            return true;
        }
    }

    const int centerX = (minGridX + maxGridX) / 2;
    const int centerY = (minGridY + maxGridY) / 2;
    const int centerCellX = centerX < 0 ? 0 : centerX >= kMapSize ? 15 : centerX / kCellTiles;
    const int centerCellY = centerY < 0 ? 0 : centerY >= kMapSize ? 15 : centerY / kCellTiles;
    int firstCellX = centerCellX - 1;
    int firstCellY = centerCellY - 1;
    if (firstCellX < 0) firstCellX = 0;
    if (firstCellY < 0) firstCellY = 0;
    if (firstCellX > 13) firstCellX = 13;
    if (firstCellY > 13) firstCellY = 13;
    if (!LoadWindow(firstCellX, firstCellY)) return false;
    RestoreLiveLight();
    return true;
#else
    (void)minGridX; (void)maxGridX; (void)minGridY; (void)maxGridY;
    return true;
#endif
}

bool IsConfigured() { return s_configured; }

const float* GetByIndex(int index)
{
    if (index < 0 || index >= kMapSize * kMapSize) return nullptr;
#if defined(__DREAMCAST__)
    return At(index & 0xff, (index >> 8) & 0xff);
#else
    return &PrimaryTerrainLightStorage[index * kChannels];
#endif
}

float* GetMutableByGrid(int x, int y)
{
#if defined(__DREAMCAST__)
    return At(x, y);
#else
    return &PrimaryTerrainLightStorage[((y & 0xff) * kMapSize + (x & 0xff)) * kChannels];
#endif
}

float GetHeightByIndex(int index)
{
    if (index < 0 || index >= kMapSize * kMapSize) return 0.0f;
#if defined(__DREAMCAST__)
    const int x = index & 0xff;
    const int y = (index >> 8) & 0xff;
    if (!EnsureWindowForPoint(x, y)) return 0.0f;
    const int localX = CacheCoordinate(x, s_originX);
    const int localY = CacheCoordinate(y, s_originY);
    return s_height[localY * kWindowSize + localX];
#else
    return BackTerrainHeight[index];
#endif
}

float GetHeightByGrid(int x, int y)
{
    return GetHeightByIndex(((y & 0xff) << 8) | (x & 0xff));
}

float* LiveData()
{
#if defined(__DREAMCAST__)
    return s_live;
#else
    return &PrimaryTerrainLightStorage[0];
#endif
}

float* HeightData()
{
#if defined(__DREAMCAST__)
    return s_height;
#else
    return &BackTerrainHeight[0];
#endif
}

const float* LegacyMapPointer()
{
#if defined(__DREAMCAST__)
    return nullptr;
#else
    return &PrimaryTerrainLightStorage[0];
#endif
}

const float* LegacyHeightPointer()
{
#if defined(__DREAMCAST__)
    return nullptr;
#else
    return &BackTerrainHeight[0];
#endif
}

}
