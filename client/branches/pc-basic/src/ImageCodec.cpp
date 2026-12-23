#include "ImageCodec.h"
#include <cstdlib>
#include <cstring>
#include <climits>
#include <memory>

#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "../lib/stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../lib/stb/stb_image_write.h"

namespace ImageCodec {
Image::~Image() { stbi_image_free(pixels); }

int PaddedExtent(int size, int maxSize)
{
    if (size <= 0 || size > maxSize) return 0;
    int padded = 1;
    while (padded < size) {
        if (padded > maxSize / 2) return 0;
        padded *= 2;
    }
    return padded <= maxSize ? padded : 0;
}

bool DecodePng(FILE* file, int channels, int maxSize, Image& out)
{
    if (!file || (channels != 3 && channels != 4) || maxSize <= 0 || fseek(file, 0, SEEK_END)) return false;
    const long end = ftell(file);
    if (end <= 8 || end > INT_MAX || fseek(file, 0, SEEK_SET)) return false;
    std::unique_ptr<unsigned char, decltype(&free)> bytes(static_cast<unsigned char*>(malloc(size_t(end))), &free);
    if (!bytes || fread(bytes.get(), 1, size_t(end), file) != size_t(end)) return false;
    return DecodePngBuffer(bytes.get(), size_t(end), channels, maxSize, out);
}

bool DecodePngBuffer(const unsigned char* data, size_t length, int channels, int maxSize, Image& out)
{
    if (!data || length <= 8 || length > INT_MAX || (channels != 3 && channels != 4) || maxSize <= 0) return false;
    const int end = int(length);
    static const unsigned char signature[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    if (memcmp(data, signature, 8)) return false;
    int width = 0, height = 0, sourceChannels = 0;
    if (!stbi_info_from_memory(data, int(end), &width, &height, &sourceChannels) ||
        width <= 0 || height <= 0 || width > maxSize || height > maxSize) return false;
    unsigned char* pixels = stbi_load_from_memory(data, int(end), &width, &height, &sourceChannels, channels);
    if (!pixels) return false;
    stbi_image_free(out.pixels);
    out.pixels = pixels;
    out.width = width; out.height = height; out.channels = channels;
    return true;
}

struct Writer { FILE* file; bool ok; };
static void Write(void* context, void* data, int size)
{
    Writer* writer = static_cast<Writer*>(context);
    if (writer->ok && fwrite(data, 1, size, writer->file) != static_cast<size_t>(size))
        writer->ok = false;
}
bool WritePng(FILE* file, int width, int height, const void* framebuffer)
{
    if (!file || !framebuffer || width <= 0 || height <= 0 || width > 65535 || height > 65535 ||
        static_cast<size_t>(width) * height > static_cast<size_t>(INT_MAX) / 3) return false;
    const size_t stride = static_cast<size_t>(width) * 3;
    std::unique_ptr<unsigned char, decltype(&free)> topDown(
        static_cast<unsigned char*>(malloc(stride * height)), &free);
    if (!topDown) return false;
    for (int y = 0; y < height; ++y)
        memcpy(topDown.get() + y * stride,
            static_cast<const unsigned char*>(framebuffer) + (height - 1 - y) * stride, stride);
    Writer writer = { file, true };
    const int result = stbi_write_png_to_func(Write, &writer, width, height, 3, topDown.get(), int(stride));
    return result != 0 && writer.ok && !ferror(file);
}
}
