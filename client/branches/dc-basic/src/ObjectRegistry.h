#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// Sólo nodos creados por CreateObject y aún no liberados.
// Tabla abierta sin límite fijo: Lost Tower tiene 5380 objetos de escena y
// el registro lineal de 4096 entradas hacía desaparecer todo lo que viniera
// después (una línea recta en el mapa con objetos arriba y vacío abajo).
namespace SceneObjects {
inline bool IsSlot(const void* pointer, const void* base, size_t bytes, size_t stride)
{
    const uintptr_t address = reinterpret_cast<uintptr_t>(pointer);
    const uintptr_t start = reinterpret_cast<uintptr_t>(base);
    return start && address >= start && address - start < bytes &&
           (address - start) % stride == 0;
}
struct BoneAllocation { const void* object; const void* buffer; size_t bytes; };
inline BoneAllocation* BonesTable() {
    static BoneAllocation bones[4096];
    return bones;
}
inline int& BoneCount() { static int n = 0; return n; }
inline void RegisterBones(const void* object, const void* buffer, size_t bytes)
{
    BoneAllocation* bones = BonesTable();
    for (int i = 0; i < BoneCount(); ++i)
        if (bones[i].object == object) { bones[i].buffer = buffer; bones[i].bytes = bytes; return; }
    if (BoneCount() >= 4096) return;
    bones[BoneCount()] = { object, buffer, bytes };
    ++BoneCount();
}
inline void UnregisterBones(const void* object)
{
    BoneAllocation* bones = BonesTable();
    for (int i = 0; i < BoneCount(); ++i) if (bones[i].object == object) {
        bones[i] = bones[BoneCount() - 1]; --BoneCount(); return;
    }
}
inline bool HasBoneRange(const void* object, const void* buffer, size_t offset, size_t bytes)
{
    BoneAllocation* bones = BonesTable();
    for (int i = 0; i < BoneCount(); ++i)
        if (bones[i].object == object)
            return buffer && bones[i].buffer == buffer &&
                   offset <= bones[i].bytes && bytes <= bones[i].bytes - offset;
    return false;
}

struct NodeEntry { const void* node; unsigned long long generation; };
inline NodeEntry*& NodesTable() { static NodeEntry* nodes = nullptr; return nodes; }
inline size_t& NodeCapacity() { static size_t cap = 0; return cap; }
inline size_t& NodeCount() { static size_t count = 0; return count; }
inline size_t& NodeUsed() { static size_t used = 0; return used; }
inline unsigned long long& NextGeneration() { static unsigned long long gen = 0; return gen; }

// Sentinelas de tabla abierta: NULL = libre, (const void*)-1 = borrado.
inline const void* NodeTombstone() { return reinterpret_cast<const void*>(~(uintptr_t)0); }
inline size_t NodeHash(const void* node)
{
    uintptr_t v = reinterpret_cast<uintptr_t>(node);
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return (size_t)v;
}
inline void NodeRehash(size_t newCap)
{
    NodeEntry* old = NodesTable();
    const size_t oldCap = NodeCapacity();
    NodeEntry* next = (NodeEntry*)calloc(newCap, sizeof(NodeEntry));
    if (!next) abort();
    for (size_t i = 0; i < oldCap; ++i) {
        const void* node = old[i].node;
        if (!node || node == NodeTombstone()) continue;
        size_t at = NodeHash(node) & (newCap - 1);
        while (next[at].node) at = (at + 1) & (newCap - 1);
        next[at] = old[i];
    }
    free(old);
    NodesTable() = next;
    NodeCapacity() = newCap;
    NodeUsed() = NodeCount();
}
inline NodeEntry* NodeFind(const void* node)
{
    if (!NodesTable() || !node) return nullptr;
    const size_t mask = NodeCapacity() - 1;
    size_t at = NodeHash(node) & mask;
    for (size_t probe = 0; probe <= mask; ++probe) {
        NodeEntry* e = &NodesTable()[at];
        if (!e->node) return nullptr;
        if (e->node == node) return e;
        at = (at + 1) & mask;
    }
    return nullptr;
}
inline unsigned long long Generation(const void* node)
{
    const NodeEntry* found = NodeFind(node);
    return found ? found->generation : 0;
}
inline void Register(const void* node)
{
    if (!node) return;
    const size_t cap = NodeCapacity();
    if (!cap || (NodeUsed() + 1) * 4 >= cap * 3)
        NodeRehash(cap ? cap * 2 : 256);
    const size_t mask = NodeCapacity() - 1;
    size_t at = NodeHash(node) & mask;
    for (;;) {
        NodeEntry* e = &NodesTable()[at];
        if (!e->node || e->node == NodeTombstone()) {
            if (e->node != NodeTombstone()) ++NodeUsed();
            e->node = node;
            e->generation = ++NextGeneration();
            ++NodeCount();
            return;
        }
        if (e->node == node) { e->generation = ++NextGeneration(); return; }
        at = (at + 1) & mask;
    }
}
inline void Unregister(const void* node)
{
    NodeEntry* found = NodeFind(node);
    if (!found) return;
    found->node = NodeTombstone();
    found->generation = 0;
    --NodeCount();
}
inline bool Contains(const void* node) { return NodeFind(node) != nullptr; }
}
