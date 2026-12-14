#include "Render/Texture/ImageCodec.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
constexpr int kMapSize = 256;
constexpr int kCellTiles = 16;
constexpr int kCellCount = kMapSize / kCellTiles;
constexpr int kChannels = 3;
constexpr int kChunkExtent = kCellTiles + 1;
constexpr unsigned kCellSamples = kChunkExtent * kChunkExtent;
constexpr unsigned kChunkBytes = kCellSamples * (1 + kChannels);
constexpr float kGridToWorldScale = 100.0f;
constexpr float kHeightNormScale = 0.00392156886f;

int Index(int x, int y)
{
    return (y & 0xff) * kMapSize + (x & 0xff);
}

bool BakeWorld(const char* worldPath)
{
    char lightPath[512], heightPath[512], outputPath[512];
    std::snprintf(lightPath, sizeof(lightPath), "%s/TerrainLight.OZJ", worldPath);
    std::snprintf(heightPath, sizeof(heightPath), "%s/TerrainHeight.OZB", worldPath);
    std::snprintf(outputPath, sizeof(outputPath), "%s/TerrainLightCells.bin", worldPath);

    FILE* lightFile = std::fopen(lightPath, "rb");
    if (!lightFile) {
        std::fprintf(stderr, "Cannot open %s\n", lightPath);
        return false;
    }
    ImageCodec::Image image;
    const bool decoded = ImageCodec::Decode(lightFile, 24, ImageCodec::Format::Jpeg,
                                             kMapSize, image);
    std::fclose(lightFile);
    if (!decoded || image.width != kMapSize || image.height != kMapSize) {
        std::fprintf(stderr, "Invalid 256x256 terrain light: %s\n", lightPath);
        return false;
    }

    unsigned char heightBytes[kMapSize * kMapSize]{};
    FILE* heightFile = std::fopen(heightPath, "rb");
    if (!heightFile || std::fseek(heightFile, 4 + 1080, SEEK_SET) != 0) {
        if (heightFile) std::fclose(heightFile);
        std::fprintf(stderr, "Invalid terrain height data: %s\n", heightPath);
        return false;
    }
    const std::size_t heightRead = std::fread(heightBytes, 1, sizeof(heightBytes), heightFile);
    std::fclose(heightFile);
    if (heightRead < sizeof(heightBytes)) {
        if (heightRead + 2 != sizeof(heightBytes)) {
            std::fprintf(stderr, "Invalid terrain height data: %s (%u bytes missing)\n",
                         heightPath, static_cast<unsigned>(sizeof(heightBytes) - heightRead));
            return false;
        }
        std::fprintf(stderr, "Warning: %s is missing its final two height samples; padding with zero\n",
                     heightPath);
    }

    float heights[kMapSize * kMapSize];
    for (int i = 0; i < kMapSize * kMapSize; ++i)
        heights[i] = static_cast<float>(heightBytes[i]) * 1.5f;

    unsigned char baked[kMapSize * kMapSize * kChannels];
    for (int y = 0; y < kMapSize; ++y) {
        const int nextY = y + 1;
        const float y0 = static_cast<float>(y) * kGridToWorldScale;
        const float y1 = static_cast<float>(nextY) * kGridToWorldScale;
        for (int x = 0; x < kMapSize; ++x) {
            const int nextX = x + 1;
            const float x0 = static_cast<float>(x) * kGridToWorldScale;
            const float x1 = static_cast<float>(nextX) * kGridToWorldScale;

            const float p1[3] = {x1, y0, heights[Index(nextX, y)]};
            const float p2[3] = {x1, y1, heights[Index(nextX, nextY)]};
            const float p3[3] = {x0, y1, heights[Index(x, nextY)]};
            float nx = (p3[2] - p1[2]) * (p2[1] - p1[1]) -
                       (p3[1] - p1[1]) * (p2[2] - p1[2]);
            float ny = (p3[0] - p1[0]) * (p2[2] - p1[2]) -
                       (p2[0] - p1[0]) * (p3[2] - p1[2]);
            float nz = (p2[0] - p1[0]) * (p3[1] - p1[1]) -
                       (p3[0] - p1[0]) * (p2[1] - p1[1]);
            const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (length != 0.0f) {
                nx /= length;
                ny /= length;
                nz /= length;
            }

            float lighting = ((nx + nz) * 0.5f - ny * 0.5f) + 0.5f;
            lighting = std::max(0.0f, std::min(lighting, 1.0f));
            const int mapIndex = Index(x, y);
            const int sourceY = kMapSize - 1 - y;
            const unsigned char* ambient =
                image.pixels + (sourceY * kMapSize + x) * kChannels;
            for (int channel = 0; channel < kChannels; ++channel) {
                const float source = static_cast<float>(ambient[channel]) * kHeightNormScale;
                const float value = lighting * source;
                baked[mapIndex * kChannels + channel] =
                    static_cast<unsigned char>(std::max(0.0f, std::min(value * 255.0f + 0.5f, 255.0f)));
            }
        }
    }

    FILE* output = std::fopen(outputPath, "wb");
    if (!output) {
        std::fprintf(stderr, "Cannot write %s\n", outputPath);
        return false;
    }
    unsigned char header[16] = {
        'T', 'L', 'B', '2', 2, kCellTiles,
        0, 1, 0, 1, kChannels, 1,
        static_cast<unsigned char>(kChunkBytes & 0xff),
        static_cast<unsigned char>((kChunkBytes >> 8) & 0xff), 0, 0
    };
    bool ok = std::fwrite(header, 1, sizeof(header), output) == sizeof(header);
    unsigned char chunk[kChunkBytes];
    for (int cellY = 0; ok && cellY < kCellCount; ++cellY) {
        for (int cellX = 0; ok && cellX < kCellCount; ++cellX) {
            for (int y = 0; y < kChunkExtent; ++y) {
                for (int x = 0; x < kChunkExtent; ++x) {
                    const int mapIndex = Index(cellX * kCellTiles + x,
                                               cellY * kCellTiles + y);
                    const int cellIndex = y * kChunkExtent + x;
                    chunk[cellIndex] = heightBytes[mapIndex];
                    std::memcpy(chunk + kCellSamples + cellIndex * kChannels,
                                baked + mapIndex * kChannels, kChannels);
                }
            }
            ok = std::fwrite(chunk, 1, sizeof(chunk), output) == sizeof(chunk);
        }
    }
    if (std::fclose(output) != 0) ok = false;
    if (!ok) {
        std::fprintf(stderr, "Failed writing baked lightmap: %s\n", outputPath);
        return false;
    }
    std::printf("Baked %s (%u bytes)\n", outputPath,
                16u + static_cast<unsigned>(kCellCount * kCellCount) * kChunkBytes);
    return true;
}
}

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "Usage: bake_terrain_light <dc_assets/Data>\n");
        return 2;
    }
    for (int world = 1; world <= 12; ++world) {
        char path[512];
        std::snprintf(path, sizeof(path), "%s/World%d", argv[1], world);
        if (!BakeWorld(path)) return 1;
    }
    return 0;
}
