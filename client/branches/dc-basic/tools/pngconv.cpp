// pngconv: one-time asset tool for pc-basic. Reads the original PC client
// Data folder without modifying it: converts *.OZJ / *.OZT textures to .png
// and copies all other assets verbatim (same relative paths) into
// pc-basic/bin/Client/Data by default.
// OZJ = 24-byte Webzen prefix + JPEG; OZT = 4-byte prefix + TGA.
// Uses the same pinned stb libraries as the client.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <direct.h>
#include <windows.h>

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

// Quita separadores finales: además de normalizar rutas, evita que una barra
// final escape la comilla de cierre en `dir /b /s "%s"` (que hacía que cmd
// imprimiera rutas relativas cortas y pngconv escribiera archivos basura).
static void strip_trailing_sep(char* p) {
    size_t n = strlen(p);
    while (n > 1 && (p[n - 1] == '\\' || p[n - 1] == '/')) p[--n] = '\0';
}

// Default destination: ../bin/Client/Data next to the tools/ folder.
static const char* default_out_dir(void) {
    static char out[1024];
    char exe[1024];
    DWORD n = GetModuleFileNameA(NULL, exe, (DWORD)sizeof(exe));
    if (!n || n >= sizeof(exe)) return "../bin/Client/Data";
    char* slash = strrchr(exe, '\\');
    if (!slash) slash = strrchr(exe, '/');
    if (!slash) return "../bin/Client/Data";
    *slash = '\0';
    snprintf(out, sizeof(out), "%s/../bin/Client/Data", exe);
    return out;
}

static int ok = 0, copied = 0, skipped = 0, failed = 0;

static void convert_file(const char* srcPath, const char* rel,
                         const char* srcRoot, const char* dstRoot)
{
    const size_t relLen = strlen(rel);
    if (relLen < 4 || relLen > 960) return;
    const char* ext = rel + relLen - 4;
    const int isOzj = _stricmp(ext, ".ozj") == 0;
    const int isOzt = _stricmp(ext, ".ozt") == 0;

    char out[1024];
    snprintf(out, sizeof(out), "%s/%s", dstRoot, rel);
    if (isOzj || isOzt) {
        char* dot = strrchr(out, '.');
        if (!dot) { fprintf(stderr, "bad texture path: %s\n", rel); failed++; return; }
        *dot = '\0';
        strcat(out, isOzt ? "_a.png" : ".png");
    }
    for (char* p = out; *p; ++p) if (*p == '\\') *p = '/';
    if (!ensure_dir(out)) { fprintf(stderr, "mkdir failed: %s\n", out); failed++; return; }

    // Non-texture assets (BMD, WAV, MP3, world data, ...) are copied verbatim.
    if (!isOzj && !isOzt) {
        struct stat dstStat, srcStat;
        if (stat(out, &dstStat) == 0 && stat(srcPath, &srcStat) == 0 &&
            dstStat.st_size == srcStat.st_size && dstStat.st_mtime >= srcStat.st_mtime) {
            skipped++;
            return;
        }
        FILE* src = fopen(srcPath, "rb");
        FILE* dst = fopen(out, "wb");
        if (!src || !dst) {
            if (src) fclose(src);
            if (dst) fclose(dst);
            fprintf(stderr, "copy failed: %s\n", srcPath);
            failed++;
            return;
        }
        char buf[65536];
        size_t n;
        int bad = 0;
        while ((n = fread(buf, 1, sizeof(buf), src)) > 0)
            if (fwrite(buf, 1, n, dst) != n) { bad = 1; break; }
        int readErr = ferror(src);
        fclose(src);
        fclose(dst);
        if (bad || readErr) { fprintf(stderr, "copy failed: %s\n", srcPath); failed++; }
        else copied++;
        return;
    }

    {
        struct stat dstStat, srcStat;
        if (stat(out, &dstStat) == 0 && stat(srcPath, &srcStat) == 0 &&
            dstStat.st_mtime >= srcStat.st_mtime) { skipped++; return; }
    }
    FILE* in = fopen(srcPath, "rb");
    if (!in) { fprintf(stderr, "open failed: %s\n", srcPath); failed++; return; }
    fseek(in, 0, SEEK_END);
    long size = ftell(in);
    fseek(in, 0, SEEK_SET);
    const int prefix = isOzj ? 24 : 4;
    if (size <= prefix) { fclose(in); failed++; return; }
    size_t payload = (size_t)(size - prefix);
    unsigned char* bytes = (unsigned char*)malloc(payload);
    if (!bytes || fseek(in, prefix, SEEK_SET) || fread(bytes, 1, payload, in) != payload) {
        free(bytes); fclose(in); failed++; return;
    }
    fclose(in);

    int w = 0, h = 0, srcChannels = 0;
    const int comp = isOzt ? 4 : 3;
    unsigned char* pixels = stbi_load_from_memory(bytes, (int)payload, &w, &h, &srcChannels, comp);
    free(bytes);
    if (!pixels) { fprintf(stderr, "decode failed: %s\n", srcPath); failed++; return; }
    int res = stbi_write_png(out, w, h, comp, pixels, w * comp);
    stbi_image_free(pixels);
    if (!res) { fprintf(stderr, "write failed: %s\n", out); failed++; }
    else ok++;
}

// Recorrido recursivo con FindFirstFileA: sin _popen("dir"), sin problemas de
// comillas ni de longitud de línea, y cada ruta se construye a partir del
// directorio padre + nombre de entrada (nunca se rebanan cadenas).
static void walk(const char* srcRoot, const char* dstRoot,
                 const char* dirRel, const char* dirAbs)
{
    char pattern[1024];
    snprintf(pattern, sizeof(pattern), "%s\\*", dirAbs);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        char childAbs[1024], childRel[1024];
        snprintf(childAbs, sizeof(childAbs), "%s\\%s", dirAbs, fd.cFileName);
        snprintf(childRel, sizeof(childRel), "%s%s%s", dirRel, dirRel[0] ? "\\" : "", fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            walk(srcRoot, dstRoot, childRel, childAbs);
        } else {
            convert_file(childAbs, childRel, srcRoot, dstRoot);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: pngconv <original_Data_dir> [pc-basic_Data_dir]\n");
        return 1;
    }
    char srcRoot[1024], dstRoot[1024];
    snprintf(srcRoot, sizeof(srcRoot), "%s", argv[1]);
    snprintf(dstRoot, sizeof(dstRoot), "%s", (argc >= 3) ? argv[2] : default_out_dir());
    strip_trailing_sep(srcRoot);
    strip_trailing_sep(dstRoot);

    walk(srcRoot, dstRoot, "", srcRoot);
    printf("pngconv: png=%d copied=%d skipped=%d failed=%d\n", ok, copied, skipped, failed);
    return failed ? 1 : 0;
}
