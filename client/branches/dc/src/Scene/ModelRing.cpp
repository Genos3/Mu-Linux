// ModelRing.cpp - bounded model-data cache (user's r_buffer design).
//
// A loaded BMD consists of many separately allocated buffers. To make it
// cacheable in one contiguous ring, we serialize them into a single blob and
// rewrite every pointer in the BMD/mesh structures to point into that blob.
// The original allocations are freed. Entries track enabled/offset/prev/next;
// disabled entries at the ring tail are overwritten first.

#define MU_STATIC_MAP_MODEL_ARENA_ENABLED 0
#if MU_STATIC_MAP_MODEL_ARENA_ENABLED
#define MU_STATIC_MAP_MODEL_ARENA
#endif

#include "stdafx.h"
#include "Scene/ModelRing.h"
#include "Platform/Dreamcast/MUTrace.h"
#include "globals.h"
#include "functions.h"
#include "Model/ModelTypes.h"
#include "Model/BMDFileTypes.h"
#include "Physics/ClothTypes.h"
#include "Render/MeshTopology.h"
#include <cstring>
#include <new>

extern void __cdecl operator_delete(void* ptr);

namespace {
struct Entry {
    uint16_t type = 0;
    uint16_t enabled = 0;
    uint32_t offset = 0;
    uint32_t size = 0;
    int16_t prev = -1, next = -1;
};

Entry    s_entries[160];
bool     s_wasSerialized[160] = {};  // sticky: slot ever serialized into the ring
bool     s_pinned[160] = {};         // type has live instances; do not evict
#if defined(MU_STATIC_MAP_MODEL_ARENA)
constexpr uint32_t kStaticModelArenaBytes = 2u * 1024u * 1024u;
alignas(32) uint8_t s_staticArena[kStaticModelArenaBytes];
uint32_t s_staticUsed = 0;
#endif
uint8_t* s_buf = nullptr;
#if !defined(MU_STATIC_MAP_MODEL_ARENA)
uint8_t* s_allocation = nullptr;
#endif
uint32_t s_capacity = 0;
int16_t  s_headIdx = -1, s_tailIdx = -1;
struct FreeBlock { uint32_t offset, size; };
FreeBlock s_free[161] = {};
uint16_t s_freeCount = 0;
bool s_loadRequested[160] = {};
bool s_reserveFailed[160] = {};
uint32_t s_failedNeed[160] = {};
uint32_t s_failedUsed[160] = {};
uint32_t s_failedUnpinEpoch[160] = {};
uint32_t s_unpinEpoch = 0;
int s_loadingType = -1;
uint32_t s_loadingOffset = 0, s_loadingCapacity = 0, s_loadingCursor = 0;

uint32_t Align32(uint32_t v) { return (v + 31u) & ~31u; }

// Sorted fixed-size extent list. With at most 160 live models, 161 holes are
// sufficient; adjacent extents are merged as soon as a model is evicted.
[[maybe_unused]] void FreeInsert(uint32_t offset, uint32_t size) {
    if (!size || s_freeCount >= 161) return;
    size = Align32(size);
    uint16_t at = 0;
    while (at < s_freeCount && s_free[at].offset < offset) ++at;
    for (uint16_t i = s_freeCount; i > at; --i) s_free[i] = s_free[i - 1];
    s_free[at] = {offset, size};
    ++s_freeCount;
    if (at && s_free[at - 1].offset + s_free[at - 1].size == s_free[at].offset) {
        s_free[at - 1].size += s_free[at].size;
        for (uint16_t i = at; i + 1 < s_freeCount; ++i) s_free[i] = s_free[i + 1];
        --s_freeCount;
        --at;
    }
    if (at + 1 < s_freeCount && s_free[at].offset + s_free[at].size == s_free[at + 1].offset) {
        s_free[at].size += s_free[at + 1].size;
        for (uint16_t i = at + 1; i + 1 < s_freeCount; ++i) s_free[i] = s_free[i + 1];
        --s_freeCount;
    }
}

[[maybe_unused]] uint32_t FreeTake(uint32_t bytes) {
    bytes = Align32(bytes);
    for (uint16_t i = 0; i < s_freeCount; ++i) {
        if (s_free[i].size < bytes) continue;
        const uint32_t offset = s_free[i].offset;
        s_free[i].offset += bytes;
        s_free[i].size -= bytes;
        if (!s_free[i].size) {
            for (uint16_t j = i; j + 1 < s_freeCount; ++j) s_free[j] = s_free[j + 1];
            --s_freeCount;
        }
        return offset;
    }
    return 0xFFFFFFFFu;
}

void ListRemove(int16_t i) {
    if (i < 0) return;
    if (s_entries[i].prev >= 0) s_entries[s_entries[i].prev].next = s_entries[i].next;
    else s_headIdx = s_entries[i].next;
    if (s_entries[i].next >= 0) s_entries[s_entries[i].next].prev = s_entries[i].prev;
    else s_tailIdx = s_entries[i].prev;
    s_entries[i].prev = s_entries[i].next = -1;
}

void ListAppend(int16_t i) {
    s_entries[i].prev = s_tailIdx;
    s_entries[i].next = -1;
    if (s_tailIdx >= 0) s_entries[s_tailIdx].next = i;
    else s_headIdx = i;
    s_tailIdx = i;
}

// A model serialized into the ring keeps NumMeshs > 0 and pointers into s_buf.
// If its block is later overwritten, LoadMapObjectModel() would early-return
// ("already loaded") and hand us stale/garbage pointers. Force a real reload by
// clearing the slot before the BMD loader touches it again.
static void ResetModelSlot(int type) {
    if (!ModelsBase) return;
    BMD* m = AsModel(ModelsBase) + type;
    m->NumMeshs = 0;
    m->NumBones = 0;
    m->NumActions = 0;
    m->Meshs = nullptr;
    m->Bones = nullptr;
    m->Actions = nullptr;
    m->Textures = nullptr;
    m->IndexTexture = nullptr;
    m->LightMaps = nullptr;
    MeshTopology::BumpDataEpoch();
}

// Copy src into the ring at cursor, rewrite the caller's pointer, advance.
template<class T>
uint8_t* Put(uint8_t*& cursor, T*& ptr, uint32_t bytes) {
    uint8_t* dst = cursor;
    if (ptr && bytes) std::memcpy(dst, ptr, bytes);
    ptr = reinterpret_cast<T*>(dst);
    cursor += Align32(bytes);
    return dst;
}
}

static uint32_t MakeRoom(uint32_t need, int type);

// Diagnostic counters (global visibility so the debug HUD can read them).
unsigned g_ModelRingFailures  = 0;
unsigned g_ModelRingEvictions = 0;
unsigned g_ModelRingCompactions = 0;

void ModelRing_Init(unsigned capacityBytes) {
    ModelRing_Shutdown();
#if defined(MU_STATIC_MAP_MODEL_ARENA)
    (void)capacityBytes;
    s_capacity = kStaticModelArenaBytes;
    s_buf = s_staticArena;
    s_staticUsed = 0;
    s_freeCount = 0;
#else
    s_capacity = Align32(capacityBytes);
    if (s_capacity < 64 * 1024) s_capacity = 64 * 1024;
    s_allocation = new (std::nothrow) uint8_t[s_capacity + 31];
    if (!s_allocation) { MU_TRACE("MODELRING: OOM allocating %u bytes", s_capacity); s_capacity = 0; return; }
    s_buf = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(s_allocation) + 31u) & ~uintptr_t(31u));
    s_freeCount = 1;
    s_free[0] = {0, s_capacity};
#endif
    s_headIdx = s_tailIdx = -1;
    for (int i = 0; i < 160; ++i) {
        s_entries[i] = Entry();
        s_entries[i].prev = s_entries[i].next = -1;
        s_pinned[i] = false;
    }
#if defined(MU_STATIC_MAP_MODEL_ARENA)
    MU_TRACE("MODELRING: static model arena %u KB", s_capacity / 1024);
#else
    MU_TRACE("MODELRING: %u KB", s_capacity / 1024);
#endif
}

void ModelRing_Shutdown() {
    for (int i = 0; i < 160; ++i)
        if (s_entries[i].size) ResetModelSlot(i);
#if defined(MU_STATIC_MAP_MODEL_ARENA)
    s_buf = nullptr;
    s_staticUsed = 0;
#else
    delete[] s_allocation; s_allocation = nullptr; s_buf = nullptr;
#endif
    s_capacity = 0;
    s_freeCount = 0;
    s_loadingType = -1;
    s_loadingOffset = s_loadingCapacity = s_loadingCursor = 0;
    for (int i = 0; i < 160; ++i) s_loadRequested[i] = false;
    for (int i = 0; i < 160; ++i) {
        s_reserveFailed[i] = false;
        s_failedNeed[i] = s_failedUsed[i] = s_failedUnpinEpoch[i] = 0;
    }
    s_unpinEpoch = 0;
    s_headIdx = s_tailIdx = -1;
    for (int i = 0; i < 160; ++i) {
        s_entries[i] = Entry();
        s_entries[i].prev = s_entries[i].next = -1;
        s_wasSerialized[i] = false;
        s_pinned[i] = false;
    }
}

int ModelRing_Ready() { return s_buf ? static_cast<int>(s_capacity) : 0; }

unsigned ModelRing_BytesUsed() {
#if defined(MU_STATIC_MAP_MODEL_ARENA)
    return s_staticUsed;
#else
    uint32_t freeBytes = 0;
    for (uint16_t i = 0; i < s_freeCount; ++i) freeBytes += s_free[i].size;
    return s_capacity >= freeBytes ? s_capacity - freeBytes : 0;
#endif
}

bool ModelRing_LoadRequested(int type) {
    return type >= 0 && type < 160 && s_loadRequested[type];
}

bool ModelRing_BeginLoad(int type, unsigned bytes) {
    if (type < 0 || type >= 160 || !s_loadRequested[type] || s_loadingType >= 0) return false;
    const uint32_t offset = MakeRoom(bytes, type);
    if (offset == 0xFFFFFFFFu) {
        uint32_t freeBytes = 0, largestBlock = 0;
        unsigned pinned = 0;
        for (uint16_t i = 0; i < s_freeCount; ++i) {
            freeBytes += s_free[i].size;
            if (s_free[i].size > largestBlock) largestBlock = s_free[i].size;
        }
        for (int i = 0; i < 160; ++i) if (s_entries[i].size && s_pinned[i]) ++pinned;
        MU_TRACE("MODELRING: reserve failed id=%d need=%u free=%u largest=%u pinned=%u cap=%u",
                 type, Align32(bytes), freeBytes, largestBlock, pinned, s_capacity);
        s_reserveFailed[type] = true;
        s_failedNeed[type] = Align32(bytes);
        s_failedUsed[type] = ModelRing_BytesUsed();
        s_failedUnpinEpoch[type] = s_unpinEpoch;
        return false;
    }
    s_reserveFailed[type] = false;
    s_loadingType = type;
    s_loadingOffset = offset;
    s_loadingCapacity = Align32(bytes);
    s_loadingCursor = 0;
    return true;
}

void* ModelRing_LoadAlloc(unsigned bytes) {
    if (s_loadingType < 0) return nullptr;
    const uint32_t aligned = Align32(bytes);
    if (s_loadingCursor > s_loadingCapacity || aligned > s_loadingCapacity - s_loadingCursor) {
        ++g_ModelRingFailures;
        MU_TRACE("MODELRING: arena overflow id=%d req=%u cursor=%u cap=%u",
                 s_loadingType, aligned, s_loadingCursor, s_loadingCapacity);
        return nullptr;
    }
    void* result = s_buf + s_loadingOffset + s_loadingCursor;
    s_loadingCursor += aligned;
    return result;
}

bool ModelRing_EndLoad(int type) {
    if (type != s_loadingType || type < 0) return false;
    const uint32_t used = Align32(s_loadingCursor);
#if defined(MU_STATIC_MAP_MODEL_ARENA)
    s_staticUsed = s_loadingOffset + used;
#else
    if (used < s_loadingCapacity) FreeInsert(s_loadingOffset + used, s_loadingCapacity - used);
#endif
    Entry& entry = s_entries[type];
    entry = Entry();
    entry.type = static_cast<uint16_t>(type);
    entry.enabled = 1;
    entry.offset = s_loadingOffset;
    entry.size = used;
    entry.prev = entry.next = -1;
    ListAppend(type);
    s_wasSerialized[type] = true;
    MeshTopology::BumpDataEpoch();
    s_loadingType = -1;
    s_loadingOffset = s_loadingCapacity = s_loadingCursor = 0;
    return true;
}

void ModelRing_AbortLoad(int type) {
    if (type != s_loadingType || type < 0) return;
#if defined(MU_STATIC_MAP_MODEL_ARENA)
    s_staticUsed = s_loadingOffset;
#else
    FreeInsert(s_loadingOffset, s_loadingCapacity);
#endif
    ResetModelSlot(type);
    s_loadingType = -1;
    s_loadingOffset = s_loadingCapacity = s_loadingCursor = 0;
}

// Return the serialized size of a loaded model.
static uint32_t ModelBytes(BMD* m) {
    uint32_t n = sizeof(BMD);
    n = Align32(n);
    n += Align32(static_cast<uint32_t>(m->NumMeshs) * sizeof(ClothModelMesh));
    n += Align32(static_cast<uint32_t>(m->NumBones) * sizeof(ModelAnimationBone));
    n += Align32(static_cast<uint32_t>(m->NumActions) * sizeof(ModelAnimationAction));
    n += Align32(static_cast<uint32_t>(m->NumMeshs) * 32);
    n += Align32(static_cast<uint32_t>(m->NumMeshs) * sizeof(int16_t));
    if (m->LightMaps) n += Align32(4096);
    const auto* actions = reinterpret_cast<const ModelAnimationAction*>(m->Actions);
    for (int i = 0; i < m->NumActions; ++i)
        if (actions[i].Positions)
            n += Align32(static_cast<uint32_t>(actions[i].FrameCount) * BmdFile::VectorBytes);
    const auto* bones = reinterpret_cast<const ModelAnimationBone*>(m->Bones);
    for (int i = 0; i < m->NumBones; ++i) {
        if (!bones[i].Keys) continue;
        n += Align32(static_cast<uint32_t>(m->NumActions) * sizeof(ModelAnimationKeys));
        for (int a = 0; a < m->NumActions; ++a) {
            const uint32_t frames = actions[a].FrameCount > 0 ? static_cast<uint32_t>(actions[a].FrameCount) : 0;
            if (bones[i].Keys[a].Positions) n += Align32(frames * BmdFile::VectorBytes);
            if (bones[i].Keys[a].EulerAngles) n += Align32(frames * BmdFile::VectorBytes);
            if (bones[i].Keys[a].Quaternions) n += Align32(frames * 4u * sizeof(float));
        }
    }
    for (int i = 0; i < m->NumMeshs; ++i) {
        ClothModelMesh* mesh = reinterpret_cast<ClothModelMesh*>(m->Meshs) + i;
        n += Align32(static_cast<uint32_t>(mesh->VertexCount) * BmdFile::VertexBytes);
        n += Align32(static_cast<uint32_t>(mesh->NormalCount) * BmdFile::NormalBytes);
        n += Align32(static_cast<uint32_t>(mesh->TexCoordCount) * BmdFile::TexCoordBytes);
        n += Align32(static_cast<uint32_t>(mesh->TriangleCount) * sizeof(ModelRuntimeTriangle));
        if (mesh->TextureFlags) n += Align32(4);
    }
    return n;
}

template<class T>
static void ShiftRingPointer(T*& pointer, uintptr_t oldBegin, uintptr_t oldEnd, intptr_t delta) {
    const uintptr_t value = reinterpret_cast<uintptr_t>(pointer);
    if (value >= oldBegin && value <= oldEnd)
        pointer = reinterpret_cast<T*>(value + delta);
}

// If resident models split free space into holes smaller than the next model,
// pack the blobs toward the beginning of the ring and rebase every pointer.
// Model slots themselves live outside the ring; bump the topology epoch after
// moving data so no pointer-keyed mesh cache survives relocation.
[[maybe_unused]] static void CompactResidentModels() {
    if (!s_buf || !ModelsBase) return;
    int16_t order[160];
    int count = 0;
    for (int i = 0; i < 160; ++i) {
        if (!s_entries[i].size) continue;
        int at = count++;
        while (at > 0 && s_entries[order[at - 1]].offset > s_entries[i].offset) {
            order[at] = order[at - 1];
            --at;
        }
        order[at] = static_cast<int16_t>(i);
    }

    uint32_t checkEnd = 0;
    for (int n = 0; n < count; ++n) {
        const Entry& entry = s_entries[order[n]];
        if (checkEnd > s_capacity || checkEnd > entry.offset || entry.size > s_capacity - checkEnd) {
            MU_TRACE("MODELRING: compaction validation failed id=%d offset=%u packed=%u size=%u",
                     order[n], entry.offset, checkEnd, entry.size);
            return;
        }
        checkEnd += entry.size;
    }

    uint32_t packedEnd = 0;
    for (int n = 0; n < count; ++n) {
        const int type = order[n];
        Entry& entry = s_entries[type];
        const uint32_t oldOffset = entry.offset;
        const uint32_t newOffset = packedEnd;
        if (newOffset != oldOffset) {
            const uintptr_t oldBegin = reinterpret_cast<uintptr_t>(s_buf + oldOffset);
            const uintptr_t oldEnd = oldBegin + entry.size;
            const intptr_t delta = static_cast<intptr_t>(newOffset) - oldOffset;
            BMD* model = AsModel(ModelsBase) + type;
            std::memmove(s_buf + newOffset, s_buf + oldOffset, entry.size);

            ShiftRingPointer(model->Meshs, oldBegin, oldEnd, delta);
            ShiftRingPointer(model->Bones, oldBegin, oldEnd, delta);
            ShiftRingPointer(model->Actions, oldBegin, oldEnd, delta);
            ShiftRingPointer(model->Textures, oldBegin, oldEnd, delta);
            ShiftRingPointer(model->IndexTexture, oldBegin, oldEnd, delta);
            ShiftRingPointer(model->LightMaps, oldBegin, oldEnd, delta);

            auto* meshes = reinterpret_cast<ClothModelMesh*>(model->Meshs);
            for (int m = 0; m < model->NumMeshs; ++m) {
                ShiftRingPointer(meshes[m].Vertices, oldBegin, oldEnd, delta);
                ShiftRingPointer(meshes[m].Normals, oldBegin, oldEnd, delta);
                ShiftRingPointer(meshes[m].TexCoords, oldBegin, oldEnd, delta);
                ShiftRingPointer(meshes[m].Triangles, oldBegin, oldEnd, delta);
                ShiftRingPointer(meshes[m].TextureFlags, oldBegin, oldEnd, delta);
            }
            auto* actions = reinterpret_cast<ModelAnimationAction*>(model->Actions);
            for (int a = 0; a < model->NumActions; ++a)
                ShiftRingPointer(actions[a].Positions, oldBegin, oldEnd, delta);
            auto* bones = reinterpret_cast<ModelAnimationBone*>(model->Bones);
            for (int b = 0; b < model->NumBones; ++b) {
                ShiftRingPointer(bones[b].Keys, oldBegin, oldEnd, delta);
                if (!bones[b].Keys) continue;
                for (int a = 0; a < model->NumActions; ++a) {
                    ShiftRingPointer(bones[b].Keys[a].Positions, oldBegin, oldEnd, delta);
                    ShiftRingPointer(bones[b].Keys[a].EulerAngles, oldBegin, oldEnd, delta);
                    ShiftRingPointer(bones[b].Keys[a].Quaternions, oldBegin, oldEnd, delta);
                }
            }
            entry.offset = newOffset;
        }
        packedEnd += entry.size;
    }

    s_freeCount = packedEnd < s_capacity ? 1 : 0;
    s_free[0] = {packedEnd, s_capacity - packedEnd};
    MeshTopology::BumpDataEpoch();
    MU_TRACE("MODELRING: compacted %d resident models, used=%u/%u",
             count, packedEnd, s_capacity);
}

// First try existing holes. On a miss, discard every inactive cached model,
// compact the still-pinned/live models, then make one fresh allocation attempt.
static uint32_t MakeRoom(uint32_t need, int type) {
    if (!s_buf || need > s_capacity) return 0xFFFFFFFFu;
#if defined(MU_STATIC_MAP_MODEL_ARENA)
    (void)type;
    need = Align32(need);
    if (s_staticUsed > s_capacity || need > s_capacity - s_staticUsed)
        return 0xFFFFFFFFu;
    const uint32_t offset = s_staticUsed;
    s_staticUsed += need;
    return offset;
#else
    uint32_t offset = FreeTake(need);
    if (offset != 0xFFFFFFFFu) return offset;

    uint32_t freeBefore = 0;
    for (uint16_t i = 0; i < s_freeCount; ++i) freeBefore += s_free[i].size;
    MU_TRACE("MODELRING: pressure begin id=%d need=%u used=%u free=%u extents=%u",
             type, Align32(need), ModelRing_BytesUsed(), freeBefore, s_freeCount);

    unsigned purged = 0;
    for (int victim = 0; victim < 160; ++victim) {
        Entry& old = s_entries[victim];
        if (!old.size || s_pinned[victim]) continue;
        ResetModelSlot(victim);
        FreeInsert(old.offset, old.size);
        ++g_ModelRingEvictions;
        ListRemove(victim);
        old = Entry();
        old.prev = old.next = -1;
        ++purged;
    }

    MU_TRACE("MODELRING: purge done id=%d purged=%u used=%u freeExtents=%u",
             type, purged, ModelRing_BytesUsed(), s_freeCount);

    ++g_ModelRingCompactions;
    MU_TRACE("MODELRING: compact begin id=%d need=%u", type, Align32(need));
    CompactResidentModels();
    MU_TRACE("MODELRING: compact done id=%d used=%u", type, ModelRing_BytesUsed());
    offset = FreeTake(need);
    MU_TRACE("MODELRING: pressure %s id=%d need=%u used=%u",
             offset == 0xFFFFFFFFu ? "failed" : "recovered", type,
             Align32(need), ModelRing_BytesUsed());
    return offset;
#endif
}

static bool Serialize(int type, uint32_t offset, uint32_t& used) {
    BMD* m = AsModel(ModelsBase) + type;
    if (m->NumMeshs <= 0) return false;
    uint8_t* cursor = s_buf + offset;
    uint8_t* begin = cursor;
    uint32_t bytes = ModelBytes(m);
    if (offset > s_capacity || bytes > s_capacity - offset) return false;
    // Refuse malformed models before any write into the ring.
    if (m->NumMeshs <= 0 || m->NumMeshs > 160) return false;
    for (int i = 0; i < m->NumMeshs; ++i) {
        const ClothModelMesh* mesh = reinterpret_cast<const ClothModelMesh*>(m->Meshs) + i;
        if (mesh->VertexCount > kMeshVertStride || mesh->NormalCount > kMeshVertStride ||
            mesh->TexCoordCount > kMeshVertStride || mesh->TriangleCount > kMeshVertStride * 2)
            return false;
    }

    // Save original pointers before Put() rewrites them.
    void* pMeshs = m->Meshs;
    void* pBones = m->Bones;
    void* pActions = m->Actions;
    void* pTextures = m->Textures;
    void* pIndex = m->IndexTexture;
    void* pLight = m->LightMaps;

    const int meshes = m->NumMeshs;
    const int bones = m->NumBones, actions = m->NumActions;
    cursor += Align32(sizeof(BMD)); // reserve the global model slot's header footprint
    Put(cursor, m->Meshs,    static_cast<uint32_t>(meshes) * sizeof(ClothModelMesh));
    Put(cursor, m->Bones,    static_cast<uint32_t>(bones) * sizeof(ModelAnimationBone));
    Put(cursor, m->Actions,  static_cast<uint32_t>(actions) * sizeof(ModelAnimationAction));
    Put(cursor, m->Textures, static_cast<uint32_t>(meshes) * 32);
    Put(cursor, m->IndexTexture, static_cast<uint32_t>(meshes) * sizeof(int16_t));
    if (m->LightMaps) Put(cursor, m->LightMaps, 4096);

    auto* actionData = reinterpret_cast<ModelAnimationAction*>(m->Actions);
    for (int i = 0; i < actions; ++i) {
        const uint32_t bytes = actionData[i].FrameCount > 0
            ? static_cast<uint32_t>(actionData[i].FrameCount) * BmdFile::VectorBytes : 0;
        if (actionData[i].Positions) Put(cursor, actionData[i].Positions, bytes);
    }
    auto* boneData = reinterpret_cast<ModelAnimationBone*>(m->Bones);
    for (int i = 0; i < bones; ++i) {
        if (!boneData[i].Keys) continue;
        Put(cursor, boneData[i].Keys, static_cast<uint32_t>(actions) * sizeof(ModelAnimationKeys));
        for (int a = 0; a < actions; ++a) {
            ModelAnimationKeys& keys = boneData[i].Keys[a];
            const uint32_t frames = actionData[a].FrameCount > 0
                ? static_cast<uint32_t>(actionData[a].FrameCount) : 0;
            if (keys.Positions) Put(cursor, keys.Positions, frames * BmdFile::VectorBytes);
            if (keys.EulerAngles) Put(cursor, keys.EulerAngles, frames * BmdFile::VectorBytes);
            if (keys.Quaternions) Put(cursor, keys.Quaternions, frames * 4u * sizeof(float));
        }
    }

    for (int i = 0; i < meshes; ++i) {
        ClothModelMesh* mesh = reinterpret_cast<ClothModelMesh*>(m->Meshs) + i;
        Put(cursor, mesh->Vertices,  static_cast<uint32_t>(mesh->VertexCount)   * BmdFile::VertexBytes);
        Put(cursor, mesh->Normals,   static_cast<uint32_t>(mesh->NormalCount)   * BmdFile::NormalBytes);
        Put(cursor, mesh->TexCoords, static_cast<uint32_t>(mesh->TexCoordCount) * BmdFile::TexCoordBytes);
        Put(cursor, mesh->Triangles, static_cast<uint32_t>(mesh->TriangleCount) * sizeof(ModelRuntimeTriangle));
        if (mesh->TextureFlags) Put(cursor, mesh->TextureFlags, 4);
    }

    // Free the original scattered allocations. The per-mesh buffers are read
    // from pMeshs, so that array must be freed LAST: dlmalloc overwrites a
    // freed chunk's payload with its free-list pointers, and reading
    // mesh->Vertices after operator_delete(pMeshs) yields garbage that then
    // gets freed again, corrupting the heap (hang in mALLOc while streaming
    // models during camera movement).
    auto* oldActions = reinterpret_cast<ModelAnimationAction*>(pActions);
    for (int i = 0; i < actions && oldActions; ++i)
        if (oldActions[i].Positions) operator_delete(oldActions[i].Positions);
    auto* oldBones = reinterpret_cast<ModelAnimationBone*>(pBones);
    for (int i = 0; i < bones && oldBones; ++i) {
        ModelAnimationKeys* keys = oldBones[i].Keys;
        if (!keys) continue;
        for (int a = 0; a < actions; ++a) {
            if (keys[a].Positions) operator_delete(keys[a].Positions);
            if (keys[a].EulerAngles) operator_delete(keys[a].EulerAngles);
            if (keys[a].Quaternions) operator_delete(keys[a].Quaternions);
        }
        operator_delete(keys);
    }
    if (pBones) operator_delete(pBones);
    if (pActions) operator_delete(pActions);
    if (pTextures) operator_delete(pTextures);
    if (pIndex) operator_delete(pIndex);
    if (pLight) operator_delete(pLight);
    for (int i = 0; i < meshes && pMeshs; ++i) {
        ClothModelMesh* mesh = reinterpret_cast<ClothModelMesh*>(pMeshs) + i;
        if (mesh->Vertices) operator_delete(mesh->Vertices);
        if (mesh->Normals) operator_delete(mesh->Normals);
        if (mesh->TexCoords) operator_delete(mesh->TexCoords);
        if (mesh->Triangles) operator_delete(mesh->Triangles);
        if (mesh->TextureFlags) operator_delete(mesh->TextureFlags);
    }
    if (pMeshs) operator_delete(pMeshs);

    used = static_cast<uint32_t>(cursor - begin);
    if (used > bytes) {
        MU_TRACE("RING OVERFLOW: id=%d used=%u computed=%u", type, used, bytes);
        return false;
    }
    return true;
}

bool ModelRing_Take(int type) {
    if (!s_buf || type < 0 || type >= 160) return false;
    Entry& e = s_entries[type];
    if (e.type == type && e.size) {
        // Block is still intact because only free extents can be overwritten.
        e.enabled = 1;
        ListRemove(type);
        ListAppend(type);
        return true;
    }

    // A denied load remains a visible missing record for subsequent frames.
    // Do not reopen/reparse it every frame while ring capacity is unchanged;
    // retry after some model is unpinned or total ring usage falls.
    if (s_reserveFailed[type]) {
        const uint32_t used = ModelRing_BytesUsed();
        if (s_failedNeed[type] > s_capacity ||
            (s_unpinEpoch == s_failedUnpinEpoch[type] && used >= s_failedUsed[type]))
            return false;
        s_reserveFailed[type] = false;
    }

    // A previously serialized model still has NumMeshs > 0 with pointers into
    // ring memory that may have been overwritten. Clear the slot so the loader
    // actually re-reads the BMD instead of early-returning on stale pointers.
    if (s_wasSerialized[type]) ResetModelSlot(type);
    s_loadRequested[type] = true;
    LoadMapObjectModel(type);
    s_loadRequested[type] = false;
    if (e.type == type && e.size) return true; // D3M was parsed directly in the ring
    BMD* m = AsModel(ModelsBase) + type;
    if (m->NumMeshs <= 0) return false;
    const uint32_t need = ModelBytes(m);
    uint32_t offset = MakeRoom(need, type);
    if (offset == 0xFFFFFFFFu) {
        ++g_ModelRingFailures;
        MU_TRACE("MODELRING: OOM full, cannot cache id %d (%u bytes of %u)",
                 type, need, s_capacity);
        return false;
    }
    if (offset == 0xFFFFFFFFu) {
        ++g_ModelRingFailures;
        MU_TRACE("MODELRING: no free extent for id %d (%u bytes of %u)",
                 type, need, s_capacity);
        return false;
    }

    uint32_t used = 0;
    if (!Serialize(type, offset, used)) {
#if defined(MU_STATIC_MAP_MODEL_ARENA)
        s_staticUsed = offset;
#else
        FreeInsert(offset, need);
#endif
        MU_TRACE("MODELRING: OOM serialize failed for id %d (%u bytes at %u)",
                 type, need, offset);
        return false;
    }
#if defined(MU_STATIC_MAP_MODEL_ARENA)
    s_staticUsed = offset + Align32(used);
#endif
    s_wasSerialized[type] = true;
    // Los buffers de malla del modelo acaban de moverse al ring: cualquier
    // dirección reutilizada por otro modelo debe invalidar la caché de topología.
    MeshTopology::BumpDataEpoch();
    static int s_takeLog = 0;
    if (s_takeLog < 8) {
        ++s_takeLog;
        MU_TRACE("MODELRING: cached id=%d bytes=%u used=%u/%u", type, need, used, s_capacity);
    }
    e.type = static_cast<uint16_t>(type);
    e.enabled = 1;
    e.offset = offset;
    e.size = used;
    e.prev = e.next = -1;
    ListAppend(type);
    return true;
}

void ModelRing_Release(int type) {
    if (!s_buf || type < 0 || type >= 160) return;
    Entry& e = s_entries[type];
    if (e.type == type && e.enabled) {
        e.enabled = 0;
        ++s_unpinEpoch;
    }
}

// Pin/unpin a type that currently has live instances. A pinned model is never
// recycled by MakeRoom, so streaming cannot reset a model
// that is still being drawn.
void ModelRing_Pin(int type, bool pinned) {
    if (type < 0 || type >= 160) return;
    if (s_pinned[type] && !pinned) ++s_unpinEpoch;
    s_pinned[type] = pinned;
}
