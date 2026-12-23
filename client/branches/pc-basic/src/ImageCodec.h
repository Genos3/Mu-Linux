#pragma once
#include <cstdio>
#include <cstddef>

// PNG-only image codec (plain C style, stb_image for decode / stb_image_write for screenshots).
namespace ImageCodec {
struct Image {
    unsigned char* pixels = nullptr;
    int width = 0, height = 0, channels = 0;
    Image() = default;
    ~Image();
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
};
int PaddedExtent(int size, int maxSize);
bool DecodePngBuffer(const unsigned char* data, size_t length, int channels, int maxSize, Image& out);
bool DecodePng(FILE* file, int channels, int maxSize, Image& out);
// Framebuffer is RGB, bottom-up. Writes through the caller's filesystem FILE.
bool WritePng(FILE* file, int width, int height, const void* framebuffer);
}
