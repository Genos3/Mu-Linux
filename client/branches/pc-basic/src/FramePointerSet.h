#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// Deduplicates frame pointers via open addressing, no per-node allocation.
class FramePointerSet {
    static constexpr size_t kCapacity = 4096;
    const void* slots[kCapacity];
    size_t used = 0;
    size_t Index(const void* key) const {
        uintptr_t value = reinterpret_cast<uintptr_t>(key);
        value ^= value >> 4; value *= 0x9e3779b9u; value ^= value >> 16;
        return static_cast<size_t>(value) & (kCapacity - 1);
    }
public:
    FramePointerSet() { Reset(); }
    void Reset() { memset(slots, 0, sizeof(slots)); used = 0; }
    bool Insert(const void* key) {
        if (!key) return false;
        size_t index = Index(key);
        while (slots[index]) {
            if (slots[index] == key) return false;
            index = (index + 1) & (kCapacity - 1);
        }
        slots[index] = key; ++used;
        return true;
    }
};
