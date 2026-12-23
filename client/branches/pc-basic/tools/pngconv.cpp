// pngconv: one-time asset tool for pc-basic. Converts the prefix-stripped
// Webzen .jpg/.tga assets in raw_assets/ to .png, preserving relative paths.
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
    if (argc < 3) {
        fprintf(stderr, "usage: pngconv <raw_assets_dir> <out_dir>\n");
        return 1;
    }
    const char* srcRoot = argv[1];
    const char* dstRoot = argv[2];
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
        int isJpg = _stricmp(ext, ".jpg") == 0;
        int isTga = _stricmp(ext, ".tga") == 0;
        if (!isJpg && !isTga) { skipped++; continue; }

        size_t rootLen = strlen(srcRoot);
        const char* rel = line + rootLen;
        while (*rel == '/' || *rel == '\\') rel++;
        if (!*rel) continue;

        char out[1024];
        snprintf(out, sizeof(out), "%s/%s", dstRoot, rel);
        char* dot = strrchr(out, '.');
        if (dot) strcpy(dot, ".png");
        else strcat(out, ".png");
        for (char* p = out; *p; ++p) if (*p == '\\') *p = '/';

        ensure_dir(out);

        int w = 0, h = 0, channels = 0;
        unsigned char* pixels = stbi_load(line, &w, &h, &channels, isTga ? 4 : 3);
        if (!pixels) { fprintf(stderr, "decode failed: %s\n", line); failed++; continue; }
        int comp = isTga ? 4 : 3;
        int stride = w * comp;
        int res = stbi_write_png(out, w, h, comp, pixels, stride);
        stbi_image_free(pixels);
        if (!res) { fprintf(stderr, "write failed: %s\n", out); failed++; }
        else ok++;
    }
    _pclose(list);
    printf("pngconv: ok=%d skipped=%d failed=%d\n", ok, skipped, failed);
    return failed ? 1 : 0;
}
