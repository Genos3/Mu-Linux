#pragma once
#include <cstdint>
#include <cstddef>

// Only objects created by CreateObject and not yet freed. Single-threaded scene.
namespace SceneObjects {
inline bool IsSlot(const void* pointer, const void* base, size_t bytes, size_t stride)
{
    const uintptr_t address = reinterpret_cast<uintptr_t>(pointer);
    const uintptr_t start = reinterpret_cast<uintptr_t>(base);
    return start && address >= start && address - start < bytes &&
           (address - start) % stride == 0;
}
struct BoneAllocation { const void* object; const void* buffer; size_t bytes; };
constexpr int kMaxRegistryEntries = 4096;
struct NodeEntry { const void* node; unsigned long long generation; };

inline BoneAllocation* BonesTable() {
    static BoneAllocation bones[kMaxRegistryEntries];
    return bones;
}
inline int& BoneCount() { static int n = 0; return n; }
inline NodeEntry* NodesTable() {
    static NodeEntry nodes[kMaxRegistryEntries];
    return nodes;
}
inline int& NodeCount() { static int n = 0; return n; }

inline void RegisterBones(const void* object, const void* buffer, size_t bytes)
{
    BoneAllocation* bones = BonesTable();
    for (int i = 0; i < BoneCount(); ++i)
        if (bones[i].object == object) { bones[i].buffer = buffer; bones[i].bytes = bytes; return; }
    if (BoneCount() >= kMaxRegistryEntries) return;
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
inline unsigned long long Generation(const void* node)
{
    NodeEntry* nodes = NodesTable();
    for (int i = 0; i < NodeCount(); ++i)
        if (nodes[i].node == node) return nodes[i].generation;
    return 0;
}
inline void Register(const void* node)
{
    static unsigned long long nextGeneration = 0;
    NodeEntry* nodes = NodesTable();
    for (int i = 0; i < NodeCount(); ++i)
        if (nodes[i].node == node) { nodes[i].generation = ++nextGeneration; return; }
    if (NodeCount() >= kMaxRegistryEntries) return;
    nodes[NodeCount()] = { node, ++nextGeneration };
    ++NodeCount();
}
inline void Unregister(const void* node)
{
    NodeEntry* nodes = NodesTable();
    for (int i = 0; i < NodeCount(); ++i) if (nodes[i].node == node) {
        nodes[i] = nodes[NodeCount() - 1]; --NodeCount(); return;
    }
}
inline bool Contains(const void* node)
{
    NodeEntry* nodes = NodesTable();
    for (int i = 0; i < NodeCount(); ++i) if (nodes[i].node == node) return true;
    return false;
}
}
