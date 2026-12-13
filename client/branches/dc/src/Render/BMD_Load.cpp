// BMD_Load.cpp
//
// BMD (Mu Online 3D model format) loaders:
//   BMD__Open (BMD::Open)              — load compressed BMD file into model slot
//   BMD__FindTriangleForEdge (BMD_BuildAdjacentFaceTable)
//   BMD__FindNearTriangle (BMD_InitAdjFaceTable)
//   BMD_CreateBoundingBox (BMD_ComputeBounds)
//   BMD__Init (BMD_ResetAnimState)
//   BMD__Save (BMD_SaveToFile)

#include "stdafx.h"
#include "Platform/Text.h"
#include "globals.h"
#include "functions.h"
#include "Model/BMDFileTypes.h"
#include "Render/Texture/Texture.h"
#include "Render/MeshTopology.h"
#include "Scene/ModelRing.h"
#include "Platform/Dreamcast/MUTrace.h"

extern "C" void DbgLogPublic(const char* msg);

static std::uint32_t D3M_Crc32(const unsigned char* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
static int s_ringAllocType = -1;
static void* BMD_ModelAlloc(BMD* model, std::size_t bytes) {
    if (s_ringAllocType >= 0 && model == AsModel(ModelsBase) + s_ringAllocType)
        return ModelRing_LoadAlloc(static_cast<unsigned>(bytes));
    return operator_new(bytes);
}

static bool D3M_ReadAt(FILE* fp, int fileSize, std::uint32_t offset, void* dst, std::size_t bytes) {
    if (offset > static_cast<std::uint32_t>(fileSize) || bytes > static_cast<std::size_t>(fileSize - offset))
        return false;
    return std::fseek(fp, static_cast<long>(offset), SEEK_SET) == 0 &&
           std::fread(dst, 1, bytes, fp) == bytes;
}

static std::uint32_t D3M_Crc32Update(std::uint32_t crc, const unsigned char* data, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

// D3M is streamed from disk directly into the model's final storage. For map
// scenery ModelRing_LoadAlloc supplies a 32-byte-aligned extent, so there is no
// whole-file heap staging buffer and no second geometry copy.
// Sidecar meshlet table keyed by ClothModelMesh* so ClothModelMesh stays 40 bytes (0x28).
namespace {
constexpr std::size_t kMeshletTableSize = 2048;
struct MeshletEntry {
    const ClothModelMesh* key;
    const Meshlet* meshlets;
    int count;
};
MeshletEntry g_meshletTable[kMeshletTableSize] = {};

std::size_t MeshletHash(const ClothModelMesh* p) {
    const std::uintptr_t v = reinterpret_cast<std::uintptr_t>(p);
    return ((v >> 5) * 2654435761u) & (kMeshletTableSize - 1);
}
} // namespace

void BMD_SetMeshlets(const ClothModelMesh* mesh, const Meshlet* meshlets, int count) {
    if (!mesh) return;
    std::size_t idx = MeshletHash(mesh);
    for (std::size_t i = 0; i < kMeshletTableSize; ++i) {
        auto& e = g_meshletTable[(idx + i) & (kMeshletTableSize - 1)];
        if (!e.key || e.key == mesh) {
            e.key = mesh;
            e.meshlets = meshlets;
            e.count = count;
            return;
        }
    }
}

const Meshlet* BMD_GetMeshlets(const ClothModelMesh* mesh, int* outCount) {
    if (outCount) *outCount = 0;
    if (!mesh) return nullptr;
    std::size_t idx = MeshletHash(mesh);
    for (std::size_t i = 0; i < kMeshletTableSize; ++i) {
        const auto& e = g_meshletTable[(idx + i) & (kMeshletTableSize - 1)];
        if (!e.key) return nullptr;
        if (e.key == mesh) {
            if (outCount) *outCount = e.count;
            return e.meshlets;
        }
    }
    return nullptr;
}

void BMD_ClearMeshlets(const ClothModelMesh* meshes, int meshCount) {
    if (!meshes || meshCount <= 0) return;
    for (int m = 0; m < meshCount; ++m) {
        const ClothModelMesh* mesh = meshes + m;
        std::size_t idx = MeshletHash(mesh);
        for (std::size_t i = 0; i < kMeshletTableSize; ++i) {
            auto& e = g_meshletTable[(idx + i) & (kMeshletTableSize - 1)];
            if (!e.key) break;
            if (e.key == mesh) {
                e.meshlets = nullptr;
                e.count = 0;
                break;
            }
        }
    }
}

static bool BMD_OpenD3M(BMD* model, FILE* fp, int fileSize, const char* path) {
    BmdFile::D3MHeader h{};
    if (fileSize < static_cast<int>(sizeof(h)) || !D3M_ReadAt(fp, fileSize, 0, &h, sizeof(h))) return false;
    const std::uint64_t tableEnd = static_cast<std::uint64_t>(h.MeshTableOffset) +
                                   static_cast<std::uint64_t>(h.MeshCount) * sizeof(BmdFile::D3MMesh);
    const std::uint64_t tailEnd = static_cast<std::uint64_t>(h.TailOffset) + h.TailBytes;
    if (std::memcmp(h.Magic, "D3M\0", 4) != 0 || (h.Version != 1 && h.Version != 2) || h.HeaderBytes != sizeof(h) ||
        h.FileBytes != static_cast<std::uint32_t>(fileSize) || h.RuntimeBytes == 0 || (h.RuntimeBytes & 31u) ||
        h.MeshCount > 512 || h.BoneCount > 512 || h.ActionCount > 512 ||
        (h.MeshTableOffset & 31u) || (h.TailOffset & 31u) ||
        h.MeshTableOffset < sizeof(h) || tableEnd > static_cast<std::uint32_t>(fileSize) ||
        h.TailOffset < tableEnd || tailEnd > static_cast<std::uint32_t>(fileSize)) return false;

    std::uint32_t crc = 0xFFFFFFFFu;
    alignas(32) unsigned char scratch[256];
    std::uint32_t pos = sizeof(h);
    while (pos < static_cast<std::uint32_t>(fileSize)) {
        const std::size_t chunk = (fileSize - pos) < static_cast<int>(sizeof(scratch))
            ? static_cast<std::size_t>(fileSize - pos) : sizeof(scratch);
        if (!D3M_ReadAt(fp, fileSize, pos, scratch, chunk)) return false;
        crc = D3M_Crc32Update(crc, scratch, chunk);
        pos += static_cast<std::uint32_t>(chunk);
    }
    if (~crc != h.Crc32) return false;

    const int type = ModelsBase && reinterpret_cast<std::uintptr_t>(model) >= ModelsBase
        ? static_cast<int>((reinterpret_cast<std::uintptr_t>(model) - ModelsBase) / sizeof(BMD)) : -1;
    const bool requested = ModelRing_LoadRequested(type);
    if (requested && !ModelRing_BeginLoad(type, h.RuntimeBytes)) {
        ++g_ModelRingFailures;
        return false;
    }
    const bool direct = requested;
    if (direct) s_ringAllocType = type;
    pos = 0;

    model->Version = 0x0A;
    model->NumMeshs = static_cast<short>(h.MeshCount);
    model->NumBones = static_cast<short>(h.BoneCount);
    model->NumActions = static_cast<short>(h.ActionCount);
    std::memcpy(model->Name, h.Name, sizeof(model->Name));
    model->BodyLight[0] = model->BodyLight[1] = model->BodyLight[2] = 1.0f;
    const int nM = h.MeshCount ? h.MeshCount : 1;
    const int nB = h.BoneCount ? h.BoneCount : 1;
    const int nA = h.ActionCount ? h.ActionCount : 1;
    model->Meshs = static_cast<BYTE*>(BMD_ModelAlloc(model, nM * sizeof(ClothModelMesh)));
    model->Bones = static_cast<BYTE*>(BMD_ModelAlloc(model, nB * sizeof(ModelAnimationBone)));
    model->Actions = static_cast<BYTE*>(BMD_ModelAlloc(model, nA * sizeof(ModelAnimationAction)));
    model->Textures = static_cast<BYTE*>(BMD_ModelAlloc(model, nM * 32));
    model->IndexTexture = static_cast<short*>(BMD_ModelAlloc(model, nM * sizeof(std::int16_t)));
    if (!model->Meshs || !model->Bones || !model->Actions || !model->Textures || !model->IndexTexture) goto fail;
    std::memset(model->Meshs, 0, nM * sizeof(ClothModelMesh));
    std::memset(model->Bones, 0, nB * sizeof(ModelAnimationBone));
    std::memset(model->Actions, 0, nA * sizeof(ModelAnimationAction));

    for (int m = 0; m < h.MeshCount; ++m) {
        BmdFile::D3MMesh d{};
        if (!D3M_ReadAt(fp, fileSize, h.MeshTableOffset + m * sizeof(d), &d, sizeof(d))) goto fail;
        if (d.VertexCount < 0 || d.NormalCount < 0 || d.TexCoordCount < 0 || d.TriangleCount < 0 ||
            (d.VerticesOffset & 31u) || (d.NormalsOffset & 31u) || (d.TexCoordsOffset & 31u) ||
            (d.TrianglesOffset & 31u) || (d.TextureNameOffset & 31u)) goto fail;
        const std::uint64_t vEnd = static_cast<std::uint64_t>(d.VerticesOffset) + static_cast<std::uint64_t>(d.VertexCount) * BmdFile::VertexBytes;
        const std::uint64_t nEnd = static_cast<std::uint64_t>(d.NormalsOffset) + static_cast<std::uint64_t>(d.NormalCount) * BmdFile::NormalBytes;
        const std::uint64_t uvEnd = static_cast<std::uint64_t>(d.TexCoordsOffset) + static_cast<std::uint64_t>(d.TexCoordCount) * BmdFile::TexCoordBytes;
        const std::uint64_t triEnd = static_cast<std::uint64_t>(d.TrianglesOffset) + static_cast<std::uint64_t>(d.TriangleCount) * BmdFile::TriangleBytes;
        const std::uint64_t meshletEnd = static_cast<std::uint64_t>(d.MeshletsOffset) +
                                         static_cast<std::uint64_t>(d.MeshletCount) * sizeof(BmdFile::D3MMeshlet);
        if (vEnd > h.TailOffset || nEnd > h.TailOffset || uvEnd > h.TailOffset || triEnd > h.TailOffset ||
            static_cast<std::uint64_t>(d.TextureNameOffset) + 32 > h.TailOffset ||
            (h.Version >= 2 && ((d.MeshletsOffset & 31u) || d.MeshletCount > 512 ||
                                meshletEnd > h.TailOffset))) goto fail;
        auto* mesh = reinterpret_cast<ClothModelMesh*>(model->Meshs) + m;
        mesh->VertexCount = d.VertexCount; mesh->NormalCount = d.NormalCount;
        mesh->TexCoordCount = d.TexCoordCount; mesh->TriangleCount = d.TriangleCount;
        mesh->TextureIndex = d.TextureIndex;
        mesh->Vertices = static_cast<BYTE*>(BMD_ModelAlloc(model, d.VertexCount * BmdFile::VertexBytes));
        mesh->Normals = BMD_ModelAlloc(model, d.NormalCount * BmdFile::NormalBytes);
        mesh->TexCoords = BMD_ModelAlloc(model, d.TexCoordCount * BmdFile::TexCoordBytes);
        mesh->Triangles = static_cast<BYTE*>(BMD_ModelAlloc(model, d.TriangleCount * sizeof(ModelRuntimeTriangle)));
        if (!mesh->Vertices || !mesh->Normals || !mesh->TexCoords || !mesh->Triangles ||
            !D3M_ReadAt(fp, fileSize, d.VerticesOffset, mesh->Vertices, d.VertexCount * BmdFile::VertexBytes) ||
            !D3M_ReadAt(fp, fileSize, d.NormalsOffset, mesh->Normals, d.NormalCount * BmdFile::NormalBytes) ||
            !D3M_ReadAt(fp, fileSize, d.TexCoordsOffset, mesh->TexCoords, d.TexCoordCount * BmdFile::TexCoordBytes)) goto fail;
        alignas(32) unsigned char face[BmdFile::TriangleBytes];
        for (int f = 0; f < d.TriangleCount; ++f) {
            if (!D3M_ReadAt(fp, fileSize, d.TrianglesOffset + f * BmdFile::TriangleBytes, face, sizeof(face))) goto fail;
            std::memcpy(mesh->Triangles + f * sizeof(ModelRuntimeTriangle), face, sizeof(ModelRuntimeTriangle));
        }
        if (h.Version >= 2 && d.MeshletCount > 0) {
            auto* meshlets = static_cast<Meshlet*>(BMD_ModelAlloc(model, d.MeshletCount * sizeof(Meshlet)));
            if (!meshlets) goto fail;
            std::memset(meshlets, 0, d.MeshletCount * sizeof(Meshlet));
            for (int cluster = 0; cluster < d.MeshletCount; ++cluster) {
                BmdFile::D3MMeshlet record{};
                const std::uint32_t offset = d.MeshletsOffset + cluster * sizeof(record);
                if (!D3M_ReadAt(fp, fileSize, offset, &record, sizeof(record))) goto fail;
                if ((record.VertexMapOffset & 31u) || (record.IndicesOffset & 31u) ||
                    record.VertexCount > 64 || record.IndexCount > 384) goto fail;
                auto& out = meshlets[cluster];
                out.VertexCount = record.VertexCount;
                out.IndexCount = record.IndexCount;
                if (record.VertexCount > 0) {
                    auto* map = static_cast<std::uint16_t*>(BMD_ModelAlloc(model, record.VertexCount * sizeof(std::uint16_t)));
                    if (!map || !D3M_ReadAt(fp, fileSize, record.VertexMapOffset, map, record.VertexCount * sizeof(std::uint16_t))) goto fail;
                    out.VertexMap = map;
                }
                if (record.IndexCount > 0) {
                    auto* idx = static_cast<std::uint16_t*>(BMD_ModelAlloc(model, record.IndexCount * sizeof(std::uint16_t)));
                    if (!idx || !D3M_ReadAt(fp, fileSize, record.IndicesOffset, idx, record.IndexCount * sizeof(std::uint16_t))) goto fail;
                    out.Indices = idx;
                }
            }
            BMD_SetMeshlets(mesh, meshlets, d.MeshletCount);
        } else {
            BMD_SetMeshlets(mesh, nullptr, 0);
        }
        char* tex = reinterpret_cast<char*>(model->Textures) + m * 32;
        if (!D3M_ReadAt(fp, fileSize, d.TextureNameOffset, tex, 32)) goto fail;
        char nameCopy[33]; std::memcpy(nameCopy, tex, 32); nameCopy[32] = '\0';
        char* us = std::strchr(nameCopy, '_');
        if (us) {
            unsigned char flags[4] = {};
            bool valid = true; int count = 0;
            for (int k = 1; k <= 4; ++k) {
                const char c = us[k]; if (c == '.' || c == '\0') break;
                if      (c == 'R') flags[0] = 1;
                else if (c == 'H') flags[1] = 1;
                else if (c == 'S') flags[2] = 1;
                else if (c == 'N') flags[3] = 1;
                else { valid = false; break; }
                ++count;
            }
            if (valid && count) {
                mesh->TextureFlags = BMD_ModelAlloc(model, 4);
                if (!mesh->TextureFlags) goto fail;
                std::memcpy(mesh->TextureFlags, flags, 4);
            }
        }
    }

    pos = h.TailOffset;
    for (int a = 0; a < h.ActionCount; ++a) {
        BmdFile::ActionHeader ah{};
        if (!D3M_ReadAt(fp, fileSize, pos, &ah, sizeof(ah))) goto fail;
        pos += sizeof(ah);
        auto& action = reinterpret_cast<ModelAnimationAction*>(model->Actions)[a];
        action.FrameCount = ah.FrameCount; action.LockPositions = ah.LockPositions;
        if (ah.FrameCount < 0) goto fail;
        if (ah.LockPositions) {
            const std::uint32_t bytes = static_cast<std::uint32_t>(ah.FrameCount) * BmdFile::VectorBytes;
            action.Positions = static_cast<float*>(BMD_ModelAlloc(model, bytes));
            if (!action.Positions || !D3M_ReadAt(fp, fileSize, pos, action.Positions, bytes)) goto fail;
            pos += bytes;
        }
    }
    for (int b = 0; b < h.BoneCount; ++b) {
        unsigned char dummy = 0;
        if (!D3M_ReadAt(fp, fileSize, pos++, &dummy, 1)) goto fail;
        auto& bone = reinterpret_cast<ModelAnimationBone*>(model->Bones)[b];
        bone.Dummy = dummy;
        if (dummy != 0) continue;
        BmdFile::BoneHeader bh{};
        if (!D3M_ReadAt(fp, fileSize, pos, &bh, sizeof(bh))) goto fail;
        pos += sizeof(bh);
        std::memcpy(bone.Name, bh.Name, sizeof(bone.Name)); bone.Parent = bh.Parent;
        bone.Keys = static_cast<ModelAnimationKeys*>(BMD_ModelAlloc(model, h.ActionCount * sizeof(ModelAnimationKeys)));
        if (!bone.Keys) goto fail;
        std::memset(bone.Keys, 0, h.ActionCount * sizeof(ModelAnimationKeys));
        for (int a = 0; a < h.ActionCount; ++a) {
            auto& keys = bone.Keys[a];
            const int frames = reinterpret_cast<ModelAnimationAction*>(model->Actions)[a].FrameCount;
            const std::uint32_t bytes = static_cast<std::uint32_t>(frames) * BmdFile::VectorBytes;
            keys.Positions = static_cast<float*>(BMD_ModelAlloc(model, bytes));
            keys.EulerAngles = static_cast<float*>(BMD_ModelAlloc(model, bytes));
            keys.Quaternions = static_cast<float*>(BMD_ModelAlloc(model, frames * 4 * sizeof(float)));
            if (!keys.Positions || !keys.EulerAngles || !keys.Quaternions ||
                !D3M_ReadAt(fp, fileSize, pos, keys.Positions, bytes) ||
                !D3M_ReadAt(fp, fileSize, pos + bytes, keys.EulerAngles, bytes)) goto fail;
            pos += bytes * 2;
            for (int frame = 0; frame < frames; ++frame)
                EulerToQuat(keys.EulerAngles + frame * 3, keys.Quaternions + frame * 4, 0, 0);
        }
    }
    if (pos > h.TailOffset + h.TailBytes) goto fail;
    BMD__FindNearTriangle(model);
    MeshTopology::BumpDataEpoch();
    if (direct && !ModelRing_EndLoad(type)) goto fail;
    if (direct) s_ringAllocType = -1;
    BMD__Init(model, '\0');
    (void)path;
    return true;

fail:
    if (direct) {
        ModelRing_AbortLoad(type);
        s_ringAllocType = -1;
    }
    DbgLogPublic("D3M model read/arena failure");
    return false;
}

// ── BMD loaders ──────────────────────────────────────────────────────────────
// BMD::Open @0x004423E0: archivo normalizado con mallas(+36), huesos(+38), acciones(+40).
// Cabeceras de disco sin punteros; tablas de ejecución con tipos nativos.
// Se conservan v10/v12 y las inicializaciones defensivas del port existente.
void __cdecl BMD__Open(BMD* param_1, const char* param_2, const char* param_3, int param_4)
{
    (void)param_4;
    BMD* model = param_1;
    void* thisPtr = model;
    const char *path     = param_2;
    const char *filename = param_3;

    // VERY-EARLY defensive BodyLight init: done BEFORE fopen so even if file
    // can't be opened the slot has sane (1,1,1) instead of the pre-existing
    // garbage pattern (0xF5F5F5F5 from the random model pool offset).
    model->BodyLight[0] = 1.0f;
    model->BodyLight[1] = 1.0f;
    model->BodyLight[2] = 1.0f;

    char local_4c[64];
    crt_sprintf(local_4c, "%s%s", path, filename);

    // Unconditional entry log for Logo/Ship so we can confirm we actually
    // reach this function for those slots and know what thisPtr they use.
    {
        if (strstr(local_4c, "Logo") || strstr(local_4c, "Ship")) {
        }
    }

    // DESVIACION (pack HD): con texturas HD, un modelo de Data\HD\<ruta> con el
    // mismo nombre reemplaza al original. Ver Texture_HDAssetPath.
    char hdPath[300];
    FILE *fp = crt_fopen(Texture_HDAssetPath(local_4c, hdPath, sizeof(hdPath)), FopenModeRb);
    if (!fp) {
        return;
    }

    fseek(fp, 0, SEEK_END);
    int fileSize = (int)ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (fileSize < static_cast<int>(sizeof(BmdFile::Header))) {
        char diag[200];
        Platform::TextFormatTruncated(diag, sizeof(diag), Platform::TruncateText, "BMD::Open too-small: %s size=%d", local_4c, fileSize);
        DbgLogPublic(diag);
        fclose(fp);
        return;
    }
    unsigned char fileMagic[4] = {};
    if (fread(fileMagic, 1, sizeof(fileMagic), fp) == sizeof(fileMagic) &&
        std::memcmp(fileMagic, "D3M\0", sizeof(fileMagic)) == 0) {
        std::fseek(fp, 0, SEEK_SET);
        (void)BMD_OpenD3M(model, fp, fileSize, local_4c);
        fclose(fp);
        return;
    }
    std::fseek(fp, 0, SEEK_SET);
    unsigned char *Buffer = (unsigned char *)operator_new(fileSize);
    if (!Buffer) { fclose(fp); return; }
    const std::size_t readBytes = fread(Buffer, 1, fileSize, fp);
    fclose(fp);
    if (readBytes != static_cast<std::size_t>(fileSize)) {
        operator_delete(Buffer);
        return;
    }

    const bool isD3M = fileSize >= static_cast<int>(sizeof(BmdFile::D3MHeader)) &&
                       std::memcmp(Buffer, "D3M\0", 4) == 0;
    BmdFile::D3MHeader d3mHeader{};
    if (isD3M) {
        std::memcpy(&d3mHeader, Buffer, sizeof(d3mHeader));
        const std::uint64_t tableEnd = static_cast<std::uint64_t>(d3mHeader.MeshTableOffset) +
                                       static_cast<std::uint64_t>(d3mHeader.MeshCount) * sizeof(BmdFile::D3MMesh);
        const std::uint64_t tailEnd = static_cast<std::uint64_t>(d3mHeader.TailOffset) + d3mHeader.TailBytes;
        if (d3mHeader.Version != 1 || d3mHeader.HeaderBytes != sizeof(d3mHeader) ||
            d3mHeader.FileBytes != static_cast<std::uint32_t>(fileSize) ||
            d3mHeader.MeshCount > 512 || d3mHeader.BoneCount > 512 || d3mHeader.ActionCount > 512 ||
            d3mHeader.RuntimeBytes == 0 || (d3mHeader.RuntimeBytes & 31u) != 0 ||
            d3mHeader.MeshTableOffset < sizeof(d3mHeader) || tableEnd > static_cast<std::uint32_t>(fileSize) ||
            d3mHeader.TailOffset < tableEnd || tailEnd > static_cast<std::uint32_t>(fileSize) ||
            D3M_Crc32(Buffer + sizeof(d3mHeader), fileSize - sizeof(d3mHeader)) != d3mHeader.Crc32) {
            DbgLogPublic("D3M invalid header/CRC");
            operator_delete(Buffer);
            return;
        }
    }

    const int modelType = ModelsBase && reinterpret_cast<std::uintptr_t>(model) >= ModelsBase
        ? static_cast<int>((reinterpret_cast<std::uintptr_t>(model) - ModelsBase) / sizeof(BMD)) : -1;
    bool directRingLoad = false;
    if (isD3M && ModelRing_LoadRequested(modelType)) {
        if (!ModelRing_BeginLoad(modelType, d3mHeader.RuntimeBytes)) {
            ++g_ModelRingFailures;
            operator_delete(Buffer);
            return;
        }
        s_ringAllocType = modelType;
        directRingLoad = true;
    }

    // --- header ---
    // BMD v10: "BMD\x0A" + plain payload (97k original format)
    // BMD v12: "BMD\x0C" + [long encSize] + encrypted payload (XOR+sub).
    //   Clave XOR de 16 bytes + running byte sub; ver MapFileDecrypt abajo.
    //   Al descifrar, el payload queda idéntico a v10: name[32], counts,
    //   mesh/bone/action blobs. Por eso, tras descifrar, normalizamos el
    //   Buffer reconstruyendo el header "BMD\x0C" + payload descifrado,
    //   de modo que el resto del parser (name en Buffer+4, counts en
    //   Buffer+0x24..) funciona sin cambios.
    unsigned char verByte = isD3M ? 0x0A : Buffer[3];
    if (!isD3M && (Buffer[0] != 'B' || Buffer[1] != 'M' || Buffer[2] != 'D' ||
        (verByte != 0x0A && verByte != 0x0C)))
    {
        char line[160];
        Platform::TextFormatTruncated(line, sizeof(line), Platform::TruncateText,
            "BMD skip (unsupported): %s ver=0x%02x size=%d",
            local_4c, verByte, fileSize);
        DbgLogPublic(line);
        operator_delete(Buffer);
        return;
    }

    if (verByte == 0x0C) {
        if (fileSize < 0x2a + 4) {
            char line[160];
            Platform::TextFormatTruncated(line, sizeof(line), Platform::TruncateText,
                "BMD v12 too-small: %s size=%d", local_4c, fileSize);
            DbgLogPublic(line);
            operator_delete(Buffer);
            return;
        }
        std::int32_t encSize;
        memcpy(&encSize, Buffer + 4, sizeof(encSize));
        if (encSize <= 0 || encSize > fileSize - 8) {
            char line[160];
            Platform::TextFormatTruncated(line, sizeof(line), Platform::TruncateText,
                "BMD v12 bad encSize: %s encSize=%d file=%d",
                local_4c, encSize, fileSize);
            DbgLogPublic(line);
            operator_delete(Buffer);
            return;
        }
        unsigned char *decBuf = (unsigned char *)operator_new(encSize + 4);
        if (!decBuf) {
            operator_delete(Buffer);
            return;
        }
        // Reconstruir header para mantener layout v10 en el resto del parser.
        decBuf[0] = 'B'; decBuf[1] = 'M'; decBuf[2] = 'D'; decBuf[3] = 0x0C;
        // MapFileDecrypt: XOR rotativo + substracción con key derivada del
        // byte cifrado anterior. Inicial wMapKey = 0x5E.
        static const unsigned char bmdMapXorKey[16] = {
            0xD1, 0x73, 0x52, 0xF6, 0xD2, 0x9A, 0xCB, 0x27,
            0x3E, 0xAF, 0x59, 0x31, 0x37, 0xB3, 0xE7, 0xA2
        };
        unsigned char wMapKey = 0x5E;
        const unsigned char *enc = Buffer + 8;
        for (int i = 0; i < encSize; i++) {
            unsigned char src = enc[i];
            decBuf[4 + i] = (unsigned char)((src ^ bmdMapXorKey[i & 0xF]) - wMapKey);
            wMapKey = (unsigned char)(src + 0x3D);
        }
        operator_delete(Buffer);
        Buffer = decBuf;
        fileSize = encSize + 4;
    }

    BmdFile::Header fileHeader{};
    if (isD3M) {
        fileHeader.Signature[0] = 'B'; fileHeader.Signature[1] = 'M'; fileHeader.Signature[2] = 'D';
        fileHeader.Version = 0x0A;
        std::memcpy(fileHeader.Name, d3mHeader.Name, sizeof(fileHeader.Name));
        fileHeader.MeshCount = static_cast<std::int16_t>(d3mHeader.MeshCount);
        fileHeader.BoneCount = static_cast<std::int16_t>(d3mHeader.BoneCount);
        fileHeader.ActionCount = static_cast<std::int16_t>(d3mHeader.ActionCount);
    } else {
        memcpy(&fileHeader, Buffer, sizeof(fileHeader));
    }
    model->Version = fileHeader.Version;
    // El nombre se lee de Buffer+4 (Ghidra: puVar7+1 antes del body).
    memcpy(model->Name, fileHeader.Name, sizeof(fileHeader.Name));

    // EARLY defensive BodyLight init: write (1,1,1) BEFORE any parsing path that
    // could early-return. Any subsequent type-specific caller will overwrite as
    // needed (BMD_SetupRender, Entity_DrawByType), but the slot never holds the
    // uninitialized CD/FD pattern that manifested as -1.695e+37 garbage on Logo01.
    model->BodyLight[0] = 1.0f;
    model->BodyLight[1] = 1.0f;
    model->BodyLight[2] = 1.0f;

    const short numMeshes = fileHeader.MeshCount;
    const short numBones = fileHeader.BoneCount;
    const short numActions = fileHeader.ActionCount;

    // Sanity check: counts razonables
    if (numMeshes < 0 || numMeshes > 512 ||
        numBones < 0 || numBones > 512 ||
        numActions  < 0 || numActions  > 512) {
        model->NumBones = 0;
        model->NumMeshs = 0;
        model->NumActions = 0;
        model->Meshs = nullptr;
        model->Bones = nullptr;
        model->Actions = nullptr;
        model->Textures = nullptr;
        model->IndexTexture = nullptr;
        {
            char line[200];
            Platform::TextFormatTruncated(line, sizeof(line), Platform::TruncateText,
                "BMD_SanityFail: %s nMesh=%d nAction=%d nBone=%d  thisPtr=%p",
                local_4c, (int)numMeshes, (int)numBones, (int)numActions, thisPtr);
            DbgLogPublic(line);
        }
        operator_delete(Buffer);
        return;
    }

    {
        // Filter: log only non-Player models (skip the noisy ArmorClass/BootClass
        // spam to reserve counter slots for login-scene models like Logos/Ship).
        bool isPlayer = (strstr(local_4c, "Player\\") != NULL) ||
                        (strstr(local_4c, "Player/") != NULL);
        static int s_parsed = 0;
        if (!isPlayer && s_parsed < 200) {
            s_parsed++;
        }
    }

    model->NumMeshs = numMeshes;
    model->NumBones = numBones;
    model->NumActions = numActions;

    // Reservas de ejecución, separadas de las cabeceras de archivo.
    const int nM = numMeshes > 0 ? numMeshes : 1;
    const int nB = numBones > 0 ? numBones : 1;
    const int nA = numActions > 0 ? numActions : 1;
    model->Meshs = static_cast<BYTE*>(BMD_ModelAlloc(model, nM * sizeof(ClothModelMesh)));
    model->Bones = static_cast<BYTE*>(BMD_ModelAlloc(model, nB * sizeof(ModelAnimationBone)));
    model->Actions = static_cast<BYTE*>(BMD_ModelAlloc(model, nA * sizeof(ModelAnimationAction)));
    model->Textures = static_cast<BYTE*>(BMD_ModelAlloc(model, nM * 32));
    model->IndexTexture = static_cast<short*>(BMD_ModelAlloc(model, nM * sizeof(std::int16_t)));
    int cursor = sizeof(BmdFile::Header);

    // Caras de archivo: 64 bytes; vista de ejecución: 36 bytes.
    for (int m = 0; m < numMeshes; ++m) {
        auto* mesh = reinterpret_cast<ClothModelMesh*>(model->Meshs) + m;
        BmdFile::MeshHeader header;
        const unsigned char* vertexSrc;
        const unsigned char* normalSrc;
        const unsigned char* texCoordSrc;
        const unsigned char* triangleSrc;
        const unsigned char* textureNameSrc;
        if (isD3M) {
            BmdFile::D3MMesh descriptor;
            std::memcpy(&descriptor, Buffer + d3mHeader.MeshTableOffset + m * sizeof(descriptor), sizeof(descriptor));
            header = {descriptor.VertexCount, descriptor.NormalCount, descriptor.TexCoordCount,
                      descriptor.TriangleCount, descriptor.TextureIndex};
            const std::uint64_t vEnd = static_cast<std::uint64_t>(descriptor.VerticesOffset) +
                                       static_cast<std::uint64_t>(header.VertexCount) * BmdFile::VertexBytes;
            const std::uint64_t nEnd = static_cast<std::uint64_t>(descriptor.NormalsOffset) +
                                       static_cast<std::uint64_t>(header.NormalCount) * BmdFile::NormalBytes;
            const std::uint64_t uvEnd = static_cast<std::uint64_t>(descriptor.TexCoordsOffset) +
                                        static_cast<std::uint64_t>(header.TexCoordCount) * BmdFile::TexCoordBytes;
            const std::uint64_t triEnd = static_cast<std::uint64_t>(descriptor.TrianglesOffset) +
                                         static_cast<std::uint64_t>(header.TriangleCount) * BmdFile::TriangleBytes;
            if (header.VertexCount < 0 || header.NormalCount < 0 || header.TexCoordCount < 0 || header.TriangleCount < 0 ||
                vEnd > static_cast<std::uint32_t>(fileSize) || nEnd > static_cast<std::uint32_t>(fileSize) ||
                uvEnd > static_cast<std::uint32_t>(fileSize) || triEnd > static_cast<std::uint32_t>(fileSize) ||
                static_cast<std::uint64_t>(descriptor.TextureNameOffset) + 32 > static_cast<std::uint32_t>(fileSize)) {
                operator_delete(Buffer);
                return;
            }
            vertexSrc = Buffer + descriptor.VerticesOffset;
            normalSrc = Buffer + descriptor.NormalsOffset;
            texCoordSrc = Buffer + descriptor.TexCoordsOffset;
            triangleSrc = Buffer + descriptor.TrianglesOffset;
            textureNameSrc = Buffer + descriptor.TextureNameOffset;
        } else {
            memcpy(&header, Buffer + cursor, sizeof(header)); cursor += sizeof(header);
            vertexSrc = Buffer + cursor; cursor += header.VertexCount * BmdFile::VertexBytes;
            normalSrc = Buffer + cursor; cursor += header.NormalCount * BmdFile::NormalBytes;
            texCoordSrc = Buffer + cursor; cursor += header.TexCoordCount * BmdFile::TexCoordBytes;
            triangleSrc = Buffer + cursor; cursor += header.TriangleCount * BmdFile::TriangleBytes;
            textureNameSrc = Buffer + cursor; cursor += 32;
        }
        mesh->VertexCount = header.VertexCount;
        mesh->NormalCount = header.NormalCount;
        mesh->TexCoordCount = header.TexCoordCount;
        mesh->TriangleCount = header.TriangleCount;
        mesh->TextureIndex = header.TextureIndex;
        mesh->Unknown0[0] = 0;
        const int vertexBytes = header.VertexCount * BmdFile::VertexBytes;
        const int normalBytes = header.NormalCount * BmdFile::NormalBytes;
        const int texCoordBytes = header.TexCoordCount * BmdFile::TexCoordBytes;
        mesh->Vertices = static_cast<BYTE*>(BMD_ModelAlloc(model, vertexBytes));
        mesh->Normals = BMD_ModelAlloc(model, normalBytes);
        mesh->TexCoords = BMD_ModelAlloc(model, texCoordBytes);
        mesh->Triangles = static_cast<BYTE*>(BMD_ModelAlloc(model, header.TriangleCount * sizeof(ModelRuntimeTriangle)));
        memcpy(mesh->Vertices, vertexSrc, vertexBytes);
        memcpy(mesh->Normals, normalSrc, normalBytes);
        memcpy(mesh->TexCoords, texCoordSrc, texCoordBytes);
        for (int f = 0; f < header.TriangleCount; ++f) {
            memcpy(mesh->Triangles + f * sizeof(ModelRuntimeTriangle), triangleSrc + f * BmdFile::TriangleBytes, sizeof(ModelRuntimeTriangle));
        }
        char* texSlot = reinterpret_cast<char*>(model->Textures) + m * 32;
        memcpy(texSlot, textureNameSrc, 32);
        // TextureScript parse (BMD::Open + parsingTScript @ 0x40C190, fiel a IDA).
        // El nombre de textura puede llevar un marcador `_XYZ` (tras '_') con chars
        // R/H/S/N que activan flags de render por-mesh:
        //   R→script[0] (blend aditivo/glow)   H→script[1] (hidden)
        //   S→script[2] (wave/scroll)          N→script[3] (no-depth)
        // parsingTScript aborta (sin script) si tras '_' hay algún char no R/H/S/N.
        {
            unsigned char ts0 = 0, ts1 = 0, ts2 = 0, ts3 = 0, ts4 = 0;
            char nameCopy[33];
            memcpy(nameCopy, texSlot, 32);
            nameCopy[32] = '\0';
            char *us = strchr(nameCopy, '_');
            if (us) {
                bool valid = true;
                int count = 0;
                for (int k = 1; k <= 4; k++) {
                    char c = us[k];
                    if (c == '.' || c == '\0') break;
                    if      (c == 'R') ts0 = 1;
                    else if (c == 'H') ts1 = 1;
                    else if (c == 'S') ts2 = 1;
                    else if (c == 'N') ts3 = 1;
                    else { valid = false; break; }   // char inválido → aborta (IDA: return 0)
                    count++;
                }
                if (valid && count > 0) ts4 = 1;
            }
            if (ts4) {
                char *strObj = (char *)BMD_ModelAlloc(model, 4);
                if (strObj) { strObj[0] = ts0; strObj[1] = ts1; strObj[2] = ts2; strObj[3] = ts3; }
                mesh->TextureFlags = strObj;
            } else {
                mesh->TextureFlags = nullptr;
            }
        }
    }

    if (isD3M) cursor = static_cast<int>(d3mHeader.TailOffset);

    BMD__FindNearTriangle(thisPtr);
    // Nuevos buffers de malla: la caché de topología debe revalidar cualquier
    // dirección que el asignador reutilice para este modelo.
    MeshTopology::BumpDataEpoch();

    // Acciones: cabeceras de archivo de tres bytes, sin punteros.
    auto* actions = reinterpret_cast<ModelAnimationAction*>(model->Actions);
    for (int action = 0; action < numActions; ++action) {
        BmdFile::ActionHeader header;
        memcpy(&header, Buffer + cursor, sizeof(header)); cursor += sizeof(header);
        actions[action].Speed = 0.0f;
        actions[action].FrameCount = header.FrameCount;
        actions[action].LockPositions = header.LockPositions;
        if (header.LockPositions != 0) {
            const int bytes = header.FrameCount * BmdFile::VectorBytes;
            actions[action].Positions = static_cast<float*>(BMD_ModelAlloc(model, bytes));
            memcpy(actions[action].Positions, Buffer + cursor, bytes); cursor += bytes;
        }
    }
    // Huesos y claves: mismo orden de lectura y de reservas que en x86.
    auto* bones = reinterpret_cast<ModelAnimationBone*>(model->Bones);
    for (int bone = 0; bone < numBones; ++bone) {
        bones[bone].Dummy = Buffer[cursor++];
        if (bones[bone].Dummy == 0) {
            BmdFile::BoneHeader header;
            memcpy(&header, Buffer + cursor, sizeof(header)); cursor += sizeof(header);
            memcpy(bones[bone].Name, header.Name, sizeof(header.Name));
            bones[bone].Parent = header.Parent;
            bones[bone].Keys = static_cast<ModelAnimationKeys*>(BMD_ModelAlloc(model, numActions * sizeof(ModelAnimationKeys)));
            for (int action = 0; action < numActions; ++action) {
                auto& entry = bones[bone].Keys[action];
                const int frames = actions[action].FrameCount;
                const int bytes = frames * BmdFile::VectorBytes;
                entry.Positions = static_cast<float*>(BMD_ModelAlloc(model, bytes));
                entry.EulerAngles = static_cast<float*>(BMD_ModelAlloc(model, bytes));
                entry.Quaternions = static_cast<float*>(BMD_ModelAlloc(model, frames * 4 * sizeof(float)));
                memcpy(entry.Positions, Buffer + cursor, bytes); cursor += bytes;
                memcpy(entry.EulerAngles, Buffer + cursor, bytes); cursor += bytes;
                for (int frame = 0; frame < frames; ++frame)
                    EulerToQuat(entry.EulerAngles + frame * 3, entry.Quaternions + frame * 4, 0, 0);
            }
        }
    }

    // Defensive BodyLight init: BMD_SetupRenderByType's default path calls
    // BMD__RenderBody without writing +0x48..+0x50, so they'd read whatever was
    // left in memory (observed: R=1.0, G/B=-1.69e37 garbage → negative alpha
    // triangles). Default to white (1,1,1) so BMD_DrawMesh reads sane color
    // for models that never go through a type-specific colorization branch
    // (ships, logos, UI items, etc.). Callers that need colored models will
    // overwrite these fields before BMD__RenderBody as in BMD_SetupRender.cpp.
    model->BodyLight[0] = 1.0f;
    model->BodyLight[1] = 1.0f;
    model->BodyLight[2] = 1.0f;

    // DIAG: log any non-Player BMD that finishes parsing + the actual values
    // persisted at +0x48..+0x50 after defensive init. This tells us if Logo01
    // (v=0x0c) really reaches here — vs being intercepted by some other write.
    {
        bool isPlayer = (strstr(local_4c, "Player\\") != NULL) ||
                        (strstr(local_4c, "Player/") != NULL);
        bool isLoginScene = (strstr(local_4c, "Logo") != NULL) ||
                            (strstr(local_4c, "Ship") != NULL);
        static int s_end = 0;
        // Always log Logo/Ship (login scene) even if 30-cap reached.
        if (isLoginScene || (!isPlayer && s_end < 30)) {
            char line[220];
            float r = model->BodyLight[0];
            float g = model->BodyLight[1];
            float b = model->BodyLight[2];
            s_end++;
        }
    }

    operator_delete(Buffer);
    if (directRingLoad) {
        if (!ModelRing_EndLoad(modelType)) ModelRing_AbortLoad(modelType);
        s_ringAllocType = -1;
    }
    BMD__Init(thisPtr, '\0');
}

// BMD__FindTriangleForEdge @ 0x004422F0 — BMD_BuildAdjacentFaceTable
// For each face in bone param_1, and each edge param_3 (0-2): finds the adjacent face sharing
// the flipped edge and stores the adjacency index in psVar1[faceIdx*0x12 + edgeIdx + 0xd].
void __cdecl BMD__FindTriangleForEdge(void *pThis, int meshIndex, int faceIndex, int edge)
{
    auto* model = AsModel(pThis);
    auto& mesh = reinterpret_cast<ClothModelMesh*>(model->Meshs)[meshIndex];
    auto* triangles = reinterpret_cast<ModelRuntimeTriangle*>(mesh.Triangles);
    auto& face = triangles[faceIndex];
    if (face.Adjacent[edge] != -1) return;
    for (int other = 0; other < mesh.TriangleCount; ++other) {
        if (other == faceIndex) continue;
        auto& candidate = triangles[other];
        for (int candidateEdge = 0; candidateEdge < 3; ++candidateEdge) {
            if (candidate.Adjacent[candidateEdge] == -1 &&
                face.VertexIndex[edge] == candidate.VertexIndex[(candidateEdge + 1) % 3] &&
                face.VertexIndex[(edge + 1) % 3] == candidate.VertexIndex[candidateEdge]) {
                face.Adjacent[edge] = static_cast<short>(other);
                candidate.Adjacent[candidateEdge] = static_cast<short>(faceIndex);
                return;
            }
        }
    }
}

// BMD__FindNearTriangle @ 0x00442260 — BMD_InitAdjFaceTable
// For each action/bone, resets adjacency table to -1, then calls BMD__FindTriangleForEdge on each face×edge.
void __cdecl BMD__FindNearTriangle(void *pThis)
{
    auto* model = AsModel(pThis);
    auto* meshes = reinterpret_cast<ClothModelMesh*>(model->Meshs);
    for (int m = 0; m < model->NumMeshs; ++m) {
        if (meshes[m].TriangleCount <= 0) continue;
        auto* triangles = reinterpret_cast<ModelRuntimeTriangle*>(meshes[m].Triangles);
        for (int f = 0; f < meshes[m].TriangleCount; ++f)
            for (int edge = 0; edge < 3; ++edge) triangles[f].Adjacent[edge] = -1;
        for (int f = 0; f < meshes[m].TriangleCount; ++f)
            for (int edge = 0; edge < 3; ++edge) BMD__FindTriangleForEdge(pThis, m, f, edge);
    }
}

// BMD_CreateBoundingBox @ 0x00442E60 — BMD_ComputeBounds
// Computes per-bone bounding boxes by scanning vertex positions; stores into bbox arrays.
void __cdecl BMD_CreateBoundingBox(BMD* model)
{
    // IDA 0x00442E60: conservar centinelas, comparaciones y contador de 16 bits.
    auto* counts = reinterpret_cast<std::uint16_t*>(BoneVertexCounts);
    float* maximum = BoneBBoxMax;
    float* minimum = BoneBBoxMin;
    constexpr std::uint32_t lowerBits = 0xc61c3c00, upperBits = 0x461c3c00;
    for (int b = 0; b < model->NumBones; ++b) {
        counts[b] = 0;
        for (int axis = 0; axis < 3; ++axis) {
            memcpy(maximum + b * 3 + axis, &lowerBits, sizeof(float));
            memcpy(minimum + b * 3 + axis, &upperBits, sizeof(float));
        }
    }
    const ClothModelMesh* meshes = model->NumMeshs > 0 ? reinterpret_cast<const ClothModelMesh*>(model->Meshs) : nullptr;
    for (int m = 0; m < model->NumMeshs; ++m) {
        if (meshes[m].VertexCount <= 0) continue;
        const auto* vertices = reinterpret_cast<const ModelRuntimeVertex*>(meshes[m].Vertices);
        for (int v = 0; v < meshes[m].VertexCount; ++v) {
            const auto& vertex = vertices[v];
            for (int axis = 0; axis < 3; ++axis) {
                const int index = vertex.Bone * 3 + axis;
                if (vertex.Position[axis] < minimum[index]) minimum[index] = vertex.Position[axis];
                if (maximum[index] < vertex.Position[axis]) maximum[index] = vertex.Position[axis];
            }
            ++counts[vertex.Bone];
        }
    }
    auto* bones = model->NumBones > 0 ? reinterpret_cast<ModelAnimationBone*>(model->Bones) : nullptr;
    constexpr unsigned corners[8] = {7, 3, 5, 1, 6, 2, 4, 0};
    for (int b = 0; b < model->NumBones; ++b) {
        bones[b].BoundingBoxEnabled = counts[b] == 0 ? 0 : 1;
        for (int corner = 0; corner < 8; ++corner)
            for (int axis = 0; axis < 3; ++axis) {
                const float* source = (corners[corner] & (1u << axis)) ? maximum : minimum;
                // El original copia DWORD: conservar cargas NaN y ceros con signo.
                memcpy(&bones[b].BoundingBox[corner][axis], source + b * 3 + axis, sizeof(float));
            }
    }
}

// BMD__Init @ 0x00442E00 — BMD_ResetAnimState
// If flag!=0: scan action array (stride 0x8c), mark entries Du/non-Du;
// then reset frame index and call BMD_CreateBoundingBox (BMD_ComputeBounds).
void __cdecl BMD__Init(void *pThis, char flag)
{
    auto* model = AsModel(pThis);
    if (flag != 0 && model->NumBones > 0) {
        auto* bones = reinterpret_cast<ModelAnimationBone*>(model->Bones);
        for (int b = 0; b < model->NumBones; ++b)
            bones[b].Dummy = bones[b].Name[0] == 'D' && bones[b].Name[1] == 'u' ? 1 : 0;
    }
    model->BoneHead = -1;
    const BYTE unset = 0xff;
    memcpy(&model->StreamMesh, &unset, sizeof(unset));
    BMD_CreateBoundingBox(model);
}

// BMD__Save @ 0x00442A60 — BMD_SaveToFile
// Writes BMD model structure to binary file param_1+param_2 (concatenated paths).
// Writes header 'B'/'M'/'D', then mesh/bone/action data via crt_fwrite (fwrite).
undefined4 __cdecl BMD__Save(intptr_t thisModel, char *param_1, char *param_2)
{
    char local_40[64];
    // concatenate param_1 + param_2
    strncpy(local_40, param_1, sizeof(local_40)-1); local_40[63] = '\0';
    size_t len1 = strlen(local_40);
    strncpy(local_40 + len1, param_2, sizeof(local_40)-len1-1);
    local_40[63] = '\0';

    FILE *pFVar4 = (FILE *)crt_fopen(local_40, &FopenModeWb);
    if (!pFVar4) return 0;

    putc(0x42, (int *)pFVar4);  // 'B'
    putc(0x4d, (int *)pFVar4);  // 'M'
    putc(0x44, (int *)pFVar4);  // 'D'
    crt_fwrite((char *)(thisModel + 0x20), 1, 1, (int *)pFVar4);
    crt_fwrite((char *)thisModel, 0x20, 1, (int *)pFVar4);
    crt_fwrite((char *)(thisModel + 0x24), 2, 1, (int *)pFVar4);
    crt_fwrite((char *)(thisModel + 0x22), 2, 1, (int *)pFVar4);
    crt_fwrite((char *)(thisModel + 0x26), 2, 1, (int *)pFVar4);

    // Write mesh data
    int param_1i = 0;
    if (0 < AsModel(thisModel)->NumMeshs) {
        int local_50 = 0, local_48 = 0;
        do {
            intptr_t iVar8 = (intptr_t)AsModel(thisModel)->Meshs + local_50;
            crt_fwrite((char *)(iVar8 + 4), 2, 1, (int *)pFVar4);
            crt_fwrite((char *)(iVar8 + 6), 2, 1, (int *)pFVar4);
            crt_fwrite((char *)(iVar8 + 8), 2, 1, (int *)pFVar4);
            short *psVar1 = (short *)(iVar8 + 10);
            crt_fwrite((char *)psVar1, 2, 1, (int *)pFVar4);
            crt_fwrite((char *)(iVar8 + 2), 2, 1, (int *)pFVar4);
            crt_fwrite(*(char **)(iVar8 + 0x10), (int)*(short *)(iVar8 + 4) << 4, 1, (int *)pFVar4);
            crt_fwrite(*(char **)(iVar8 + 0x14), *(short *)(iVar8 + 6) * 0x14, 1, (int *)pFVar4);
            crt_fwrite(*(char **)(iVar8 + 0x18), (int)*(short *)(iVar8 + 8) << 3, 1, (int *)pFVar4);
            int local_4c = 0;
            if (0 < *psVar1) {
                char *param_2p = (char *)0;
                do {
                    // IDA 0x442A60: archivo64/runtime36. Los28 bytes restantes
                    // no existen en este registro; no leer la cara vecina ni el heap.
                    char fileFace[64] = {};
                    memcpy(fileFace, param_2p + *(int *)(iVar8 + 0x1c), 36);
                    crt_fwrite(fileFace, sizeof(fileFace), 1, (int *)pFVar4);
                    param_2p += 0x24;
                    local_4c++;
                } while (local_4c < *psVar1);
            }
            crt_fwrite((char *)((intptr_t)AsModel(thisModel)->Textures + local_48), 0x20, 1, (int *)pFVar4);
            local_50 += 0x28;
            param_1i++;
            local_48 += 0x20;
        } while (param_1i < (int)AsModel(thisModel)->NumMeshs);
    }
    // Write action data
    param_1i = 0;
    if (0 < AsModel(thisModel)->NumActions) {
        char *param_2p = (char *)0;
        do {
            intptr_t iVar8 = (intptr_t)AsModel(thisModel)->Actions;
            crt_fwrite(param_2p + iVar8 + 8, 2, 1, (int *)pFVar4);
            crt_fwrite(param_2p + iVar8 + 10, 1, 1, (int *)pFVar4);
            if (*(param_2p + iVar8 + 10) != '\0')
                crt_fwrite(*(char **)(param_2p + iVar8 + 0xc), *(short *)(param_2p + iVar8 + 8) * 0xc, 1, (int *)pFVar4);
            param_1i++;
            param_2p += 0x10;
        } while (param_1i < (int)AsModel(thisModel)->NumActions);
    }
    // Write bone data
    param_1i = 0;
    if (0 < AsModel(thisModel)->NumBones) {
        intptr_t local_50 = 0;
        do {
            char *pcVar11 = (char *)(local_50 + (intptr_t)AsModel(thisModel)->Bones);
            crt_fwrite(pcVar11 + 0x22, 1, 1, (int *)pFVar4);
            if (pcVar11[0x22] == '\0') {
                crt_fwrite(pcVar11, 0x20, 1, (int *)pFVar4);
                crt_fwrite(pcVar11 + 0x20, 2, 1, (int *)pFVar4);
                int iVar8 = 0, local_48 = 0;
                if (0 < AsModel(thisModel)->NumActions) {
                    char *param_2p = (char *)0;
                    do {
                        int iVar3 = *(int *)(pcVar11 + 0x24);
                        crt_fwrite(*(char **)(param_2p + iVar3), *(short *)((intptr_t)AsModel(thisModel)->Actions + 8 + iVar8) * 0xc, 1, (int *)pFVar4);
                        crt_fwrite(*(char **)(param_2p + iVar3 + 4), *(short *)((intptr_t)AsModel(thisModel)->Actions + 8 + iVar8) * 0xc, 1, (int *)pFVar4);
                        param_2p += 0xc;
                        local_48++;
                        iVar8 += 0x10;
                    } while (local_48 < AsModel(thisModel)->NumActions);
                }
            }
            local_50 += 0x8c;
            param_1i++;
        } while (param_1i < (int)AsModel(thisModel)->NumBones);
    }
    crt_fclose(pFVar4);
    return 1;
}
