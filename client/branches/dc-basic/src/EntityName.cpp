#include "stdafx.h"
#include "globals.h"
#include "EntityName.h"

#include "EntityTypes.h"
#include "TextCore.h"

#include <cstdint>
#include <cstring>

namespace EntityName {

namespace {

constexpr size_t PoolSize = 400;
constexpr size_t Stride = sizeof(CHARACTER);
constexpr size_t IdOffset = 0x1C1;
constexpr size_t IdCapacity = 0x1DA - 0x1C1;   // hasta GuildMarkIndex

char s_Names[PoolSize][Capacity];
char s_Selected[Capacity];

int SlotOf(const void* character)
{
    if (!character || !CharactersClient) return -1;
    const uintptr_t base = (uintptr_t)CharactersClient;
    const uintptr_t p = (uintptr_t)character;
    if (p < base) return -1;
    const uintptr_t offset = p - base;
    if (offset % Stride != 0 || offset / Stride >= PoolSize) return -1;
    return (int)(offset / Stride);
}

}

const char* Get(const void* character)
{
    const int slot = SlotOf(character);
    if (slot >= 0 && s_Names[slot][0]) return s_Names[slot];
    return character ? (const char*)character + IdOffset : "";
}

void Set(void* character, const char* text, size_t length)
{
    if (!character) return;
    size_t used = 0;
    while (text && used < length && text[used]) ++used;
    char* value = (char*)malloc(used + 1);
    if (!value) return;
    memcpy(value, text ? text : "", used);
    value[used] = 0;
    TextEngine::CopyTruncated((char*)character + IdOffset, IdCapacity, value);
    const int slot = SlotOf(character);
    if (slot >= 0) TextEngine::CopyTruncated(s_Names[slot], Capacity, value);
    free(value);
}

void Set(void* character, const char* text)
{
    Set(character, text, text ? strlen(text) : 0);
}

void Clear(void* character)
{
    if (!character) return;
    memset((char*)character + IdOffset, 0, IdCapacity);
    const int slot = SlotOf(character);
    if (slot >= 0) s_Names[slot][0] = 0;
}

void SetSelected(const char* name)
{
    TextEngine::CopyTruncated(s_Selected, Capacity, name ? name : "");
}

const char* Selected()
{
    return s_Selected;
}

}
