// DCFileSystem.cpp - file access over KOS's filesystems (ISO9660 / VMU / SD / RAM).
// Plain C-style: fixed arrays instead of char[] / table.
// The GD-ROM (ISO9660) is case-insensitive-ish at level 2 but file extensions in
// the MU data set are mixed case, so Open() retries the leaf in lowercase and
// uppercase before giving up. Writable state (Config.ini, debug.log, HWID
// secret) lives on VMU or SD; the IFileSystem contract takes an explicit path.

#include "DCPlatform.h"
#include "IFileSystem.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

namespace Platform {
namespace {
#if defined(__DREAMCAST__)
constexpr int kMaxIniEntries = 128;
#else
constexpr int kMaxIniEntries = 512;
#endif
constexpr int kSectionLen = 48;
constexpr int kKeyLen = 64;
constexpr int kValueLen = 256;
constexpr int kPathLen = 256;

struct IniEntry {
    char section[kSectionLen];
    char key[kKeyLen];
    char value[kValueLen];
};

struct IniCache {
    char path[kPathLen];
    bool loaded = false;
    IniEntry entries[kMaxIniEntries];
    int count = 0;
};

IniCache s_iniCache[2];
int s_iniCacheCount = 0;

void Lower(char* s) { for (; *s; ++s) if (*s >= 'A' && *s <= 'Z') *s += 32; }
void Upper(char* s) { for (; *s; ++s) if (*s >= 'a' && *s <= 'z') *s -= 32; }

void Trim(char* out, size_t cap, const char* src)
{
    while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') ++src;
    size_t n = strlen(src);
    while (n && (src[n - 1] == ' ' || src[n - 1] == '\t' || src[n - 1] == '\r' || src[n - 1] == '\n')) --n;
    if (n >= cap) n = cap - 1;
    memcpy(out, src, n);
    out[n] = 0;
}

void Fold(char* out, size_t cap, const char* src)
{
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    for (size_t i = 0; i < n; ++i) out[i] = (src[i] == '\\') ? '/' : src[i];
    out[n] = 0;
    // KOS: bare "Data/..." paths resolve against /cd (GD-ROM mount point).
    if (n && out[0] != '/') {
        memmove(out + 4, out, n + 1);
        memcpy(out, "/cd/", 4);
    }
}

IniCache* IniFor(const char* path)
{
    char folded[kPathLen];
    Fold(folded, sizeof(folded), path ? path : "");
    for (int i = 0; i < s_iniCacheCount; ++i)
        if (strcmp(s_iniCache[i].path, folded) == 0) return s_iniCache[i].loaded ? &s_iniCache[i] : nullptr;
    if (s_iniCacheCount >= (int)(sizeof(s_iniCache) / sizeof(s_iniCache[0]))) return nullptr;
    IniCache& cache = s_iniCache[s_iniCacheCount++];
    snprintf(cache.path, sizeof(cache.path), "%s", folded);
    cache.loaded = false;
    cache.count = 0;

    FILE* file = fopen(folded, "rb");
    if (!file) return nullptr;
    char section[kSectionLen] = {};
    char line[512];
    while (fgets(line, sizeof(line), file)) {
        char text[512];
        Trim(text, sizeof(text), line);
        if (!text[0] || text[0] == ';' || text[0] == '#') continue;
        size_t len = strlen(text);
        if (text[0] == '[' && text[len - 1] == ']') {
            char inner[kSectionLen];
            Trim(inner, sizeof(inner), text + 1);
            // Strip trailing ']' left by Trim if it stopped at ']'
            size_t il = strlen(inner);
            if (il && inner[il - 1] == ']') inner[il - 1] = 0;
            Lower(inner);
            snprintf(section, sizeof(section), "%s", inner);
            continue;
        }
        char* eq = strchr(text, '=');
        if (!eq) continue;
        *eq = 0;
        char key[kKeyLen], value[kValueLen];
        Trim(key, sizeof(key), text);
        Trim(value, sizeof(value), eq + 1);
        Lower(key);
        if (cache.count >= kMaxIniEntries) break;
        IniEntry& e = cache.entries[cache.count++];
        snprintf(e.section, sizeof(e.section), "%s", section);
        snprintf(e.key, sizeof(e.key), "%s", key);
        snprintf(e.value, sizeof(e.value), "%s", value);
    }
    fclose(file);
    cache.loaded = true;
    return &cache;
}
} // namespace

class DCFileSystem final : public IFileSystem {
    char workingDirectory_[kPathLen] = "/cd";
public:
    FILE* Open(const char* path, const char* mode) override
    {
        if (!path || !mode) return nullptr;
        char normalized[kPathLen];
        Fold(normalized, sizeof(normalized), path);
        if (FILE* file = fopen(normalized, mode)) return file;
        // ISO9660: retry the leaf lowercased, then the full path lowercased.
        char* slash = strrchr(normalized, '/');
        char* leaf = slash ? slash + 1 : normalized;
        char saved = *leaf;
        *leaf = 0;
        char lowerLeaf[kPathLen];
        snprintf(lowerLeaf, sizeof(lowerLeaf), "%s%s", normalized, leaf + (saved ? 1 : 0));
        *leaf = saved;
        Lower(leaf);
        if (FILE* file = fopen(lowerLeaf, mode)) return file;
        char lowerFull[kPathLen];
        snprintf(lowerFull, sizeof(lowerFull), "%s", normalized);
        Lower(lowerFull);
        if (FILE* file = fopen(lowerFull, mode)) return file;
        // ISO9660 level-2 names are often UPPERCASE.
        char upperLeaf[kPathLen];
        snprintf(upperLeaf, sizeof(upperLeaf), "%s", normalized);
        char* uslash = strrchr(upperLeaf, '/');
        Upper(uslash ? uslash + 1 : upperLeaf);
        if (FILE* file = fopen(upperLeaf, mode)) return file;
        char upperFull[kPathLen];
        snprintf(upperFull, sizeof(upperFull), "%s", normalized);
        Upper(upperFull);
        return fopen(upperFull, mode);
    }

    bool SetWorkingDirectory(const char* path) override
    {
        snprintf(workingDirectory_, sizeof(workingDirectory_), "%s", path ? path : "/cd");
        return true;
    }
    uint32_t WorkingDirectory(uint32_t capacity, char* output) override {
        if (output && capacity) snprintf(output, capacity, "%s", workingDirectory_);
        return (uint32_t)(strlen(workingDirectory_) + 1);
    }
    bool EnsureDirectory(const char*) override { DC_NYI("EnsureDirectory (no mkdir on vmufs/iso9660)"); return false; }
    bool Exists(const char* path) override {
        if (FILE* file = Open(path, "rb")) { fclose(file); return true; }
        return false;
    }
    uint32_t ExecutablePath(char* output, uint32_t capacity) override {
        static const char kPath[] = "/cd/mu.elf";
        if (output && capacity) snprintf(output, capacity, "%s", kPath);
        return (uint32_t)sizeof(kPath);
    }
    uint32_t ReadIniString(const char* section, const char* key, const char* fallback,
                           char* output, uint32_t capacity, const char* path) override
    {
        if (!output || capacity == 0) return 0;
        output[0] = 0;
        const IniCache* cache = IniFor(path);
        if (cache) {
            char sec[kSectionLen], k[kKeyLen];
            snprintf(sec, sizeof(sec), "%s", section ? section : ""); Lower(sec);
            snprintf(k, sizeof(k), "%s", key ? key : ""); Lower(k);
            for (int i = 0; i < cache->count; ++i) {
                const IniEntry& e = cache->entries[i];
                if (strcmp(e.section, sec) == 0 && strcmp(e.key, k) == 0) {
                    snprintf(output, capacity, "%s", e.value);
                    return (uint32_t)(strlen(output) + 1);
                }
            }
        }
        if (fallback) snprintf(output, capacity, "%s", fallback);
        return (uint32_t)(strlen(output) + 1);
    }
    uint32_t ReadIniSection(const char* section, char* output, uint32_t capacity, const char* path) override
    {
        if (!output || capacity == 0) return 0;
        output[0] = 0;
        const IniCache* cache = IniFor(path);
        if (!cache) return 0;
        char sec[kSectionLen];
        snprintf(sec, sizeof(sec), "%s", section ? section : ""); Lower(sec);
        uint32_t position = 0;
        for (int i = 0; i < cache->count; ++i) {
            const IniEntry& e = cache->entries[i];
            if (strcmp(e.section, sec) != 0) continue;
            int n = snprintf(output + position, capacity - position, "%s=%s", e.key, e.value);
            if (n < 0 || (uint32_t)n >= capacity - position) break;
            position += (uint32_t)n + 1;   // include NUL
        }
        if (position) output[position++] = '\0';
        return position;
    }
    bool WriteIniString(const char*, const char*, const char*, const char*) override {
        DC_NYI("WriteIniString (writable Config.ini on VMU/SD not mounted yet)");
        return false;
    }
};

IFileSystem& GetFileSystem()
{
    static DCFileSystem fileSystem;
    return fileSystem;
}
} // namespace Platform
