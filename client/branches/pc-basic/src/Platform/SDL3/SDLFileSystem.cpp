// Plain C Win32 filesystem for the MinGW build. Windows path lookup is already
// case-insensitive, so the POSIX std::filesystem case-resolution cache is not needed.
#include "IFileSystem.h"
#include <cstdio>
#include <cstring>
#include <windows.h>

namespace Platform {
namespace {
static uint32_t CopyStr(const char* value, char* output, uint32_t capacity) {
    if (!output || !capacity) return 0;
    if (!value) { output[0] = 0; return 0; }
    size_t n = strlen(value);
    if (n >= capacity) n = capacity - 1;
    memcpy(output, value, n);
    output[n] = 0;
    return (uint32_t)n;
}
}

class SDLFileSystem final : public IFileSystem {
public:
    FILE* Open(const char* path, const char* mode) override {
        if (!path || !*path) return nullptr;
        FILE* f = fopen(path, mode);
        if (!f) {
            char cwd[MAX_PATH] = {};
            GetCurrentDirectoryA(sizeof(cwd), cwd);
            fprintf(stderr, "FSFAIL: fopen cwd=%s path=%s\n", cwd, path);
            fflush(stderr);
        }
        return f;
    }
    bool EnsureDirectory(const char* path) override {
        if (!path || !*path) return false;
        return CreateDirectoryA(path, nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
    }
    bool Exists(const char* path) override {
        return path && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
    }
    bool SetWorkingDirectory(const char* path) override {
        return path && SetCurrentDirectoryA(path) != FALSE;
    }
    uint32_t WorkingDirectory(uint32_t capacity, char* output) override {
        return GetCurrentDirectoryA(capacity, output);
    }
    uint32_t ExecutablePath(char* output, uint32_t capacity) override {
        return GetModuleFileNameA(nullptr, output, capacity);
    }
    uint32_t ReadIniString(const char* section, const char* key, const char* fallback,
        char* output, uint32_t capacity, const char* path) override {
        return GetPrivateProfileStringA(section, key, fallback, output, capacity, path);
    }
    uint32_t ReadIniSection(const char* section, char* output, uint32_t capacity, const char* path) override {
        return GetPrivateProfileSectionA(section, output, capacity, path);
    }
    bool WriteIniString(const char* section, const char* key, const char* value, const char* path) override {
        return WritePrivateProfileStringA(section, key, value, path) != FALSE;
    }
};
IFileSystem& GetFileSystem() { static SDLFileSystem fileSystem; return fileSystem; }
}
