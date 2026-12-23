// pngconv: one-time asset tool for pc-basic. Converts the original PC client
// Data/**/*.OZJ and *.OZT textures to .png in place (same relative paths).
// OZJ = 24-byte Webzen prefix + JPEG; OZT = 4-byte prefix + TGA.
// Uses the same pinned stb libraries as the client.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <direct.h>

#define STB_IMAGE_IMPLEMENTATION
#include "../lib/stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../lib/stb/stb_image_write.h"

static int ensure_dir(const char* path) {
    char tmp[1024];
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return 0;
    memcpy(tmp, path, n + 1);
    for (size_t i = 0; i < n; ++i) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            tmp[i] = '\0';
            if (tmp[0] && _mkdir(tmp) != 0 && errno != EEXIST) return 0;
            tmp[i] = '/';
        }
    }
    return 1;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: pngconv <Data_dir> [out_dir]\n");
        return 1;
    }
    const char* srcRoot = argv[1];
    const char* dstRoot = (argc >= 3) ? argv[2] : srcRoot;
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "dir /b /s /a-d \"%s\"", srcRoot);
    FILE* list = _popen(cmd, "r");
    if (!list) { perror("_popen"); return 1; }

    char line[1024];
    int ok = 0, skipped = 0, failed = 0;
    while (fgets(line, sizeof(line), list)) {
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len < 4) continue;
        const char* ext = line + len - 4;
        int isOzj = _stricmp(ext, ".ozj") == 0;
        int isOzt = _stricmp(ext, ".ozt") == 0;
        if (!isOzj && !isOzt) { skipped++; continue; }

        FILE* in = fopen(line, "rb");
        if (!in) { fprintf(stderr, "open failed: %s\n", line); failed++; continue; }
        fseek(in, 0, SEEK_END);
        long size = ftell(in);
        fseek(in, 0, SEEK_SET);
        const int prefix = isOzj ? 24 : 4;
        if (size <= prefix) { fclose(in); failed++; continue; }
        size_t payload = (size_t)(size - prefix);
        unsigned char* bytes = (unsigned char*)malloc(payload);
        if (!bytes || fseek(in, prefix, SEEK_SET) || fread(bytes, 1, payload, in) != payload) {
            free(bytes); fclose(in); failed++; continue;
        }
        fclose(in);

        size_t rootLen = strlen(srcRoot);
        const char* rel = line + rootLen;
        while (*rel == '/' || *rel == '\\') rel++;
        char out[1024];
        snprintf(out, sizeof(out), "%s/%s", dstRoot, rel);
        char* dot = strrchr(out, '.');
        if (dot) strcpy(dot, ".png");
        else strcat(out, ".png");
        for (char* p = out; *p; ++p) if (*p == '\\') *p = '/';
        ensure_dir(out);

        // When both .OZJ and .OZT exist for one texture, keep the OZJ (higher detail).
        struct stat existing;
        if (isOzt && stat(out, &existing) == 0) {
            free(bytes); skipped++; continue;
        }

        int w = 0, h = 0, srcChannels = 0;
        const int comp = isOzt ? 4 : 3;
        unsigned char* pixels = stbi_load_from_memory(bytes, (int)payload, &w, &h, &srcChannels, comp);
        free(bytes);
        if (!pixels) { fprintf(stderr, "decode failed: %s\n", line); failed++; continue; }
        int res = stbi_write_png(out, w, h, comp, pixels, w * comp);
        stbi_image_free(pixels);
        if (!res) { fprintf(stderr, "write failed: %s\n", out); failed++; }
        else ok++;
    }
    _pclose(list);
    printf("pngconv: ok=%d skipped=%d failed=%d\n", ok, skipped, failed);
    return failed ? 1 : 0;
}
