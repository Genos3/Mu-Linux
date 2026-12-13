#pragma once
#include <cstddef>
#include <cstdint>
#include <type_traits>

// Cabeceras de archivo .bmd normalizado, independientes de los punteros nativos.
// IDA BMD::Open 0x004423E0; v12 conserva el mismo payload después de descifrar.
namespace BmdFile {
#pragma pack(push, 1)
struct Header {
    char Signature[3];
    std::uint8_t Version;
    char Name[32];
    std::int16_t MeshCount;
    std::int16_t BoneCount;
    std::int16_t ActionCount;
};
struct MeshHeader {
    std::int16_t VertexCount, NormalCount, TexCoordCount, TriangleCount, TextureIndex;
};
struct ActionHeader {
    std::int16_t FrameCount;
    std::uint8_t LockPositions;
};
struct BoneHeader {
    char Name[32];
    std::int16_t Parent;
};
// Dreamcast on-disc model container. Geometry payload offsets and every data
// block emitted by the converter are 32-byte aligned (SH-4 cache-line size).
// The animation/bone tail retains the source scalar records but contains no
// BMD signature, encryption wrapper, or native pointers.
struct D3MHeader {
    char Magic[4];                 // "D3M\0"
    std::uint16_t Version;
    std::uint16_t HeaderBytes;
    std::uint32_t FileBytes;
    std::uint16_t MeshCount, BoneCount, ActionCount, Flags;
    std::uint32_t MeshTableOffset;
    std::uint32_t TailOffset, TailBytes;
    std::uint32_t Crc32;            // bytes [HeaderBytes, FileBytes)
    std::uint32_t RuntimeBytes;     // exact 32-byte arena requirement
    char Name[32];
    std::uint8_t Reserved[24];
};
struct D3MMesh {
    std::int16_t VertexCount, NormalCount, TexCoordCount, TriangleCount, TextureIndex;
    std::uint32_t VerticesOffset, NormalsOffset, TexCoordsOffset;
    std::uint32_t TrianglesOffset, TextureNameOffset;
    // v2 only: meshlet descriptor table (compact vertex map + local indices).
    std::uint32_t MeshletsOffset;
    std::uint16_t MeshletCount;
};
struct D3MMeshlet {
    std::uint32_t VertexMapOffset, IndicesOffset;
    std::uint16_t VertexCount, IndexCount;
    std::uint32_t Reserved;
};
#pragma pack(pop)
static_assert(sizeof(Header) == 42 && offsetof(Header, Name) == 4);
static_assert(offsetof(Header, MeshCount) == 36 && offsetof(Header, BoneCount) == 38 && offsetof(Header, ActionCount) == 40);
static_assert(sizeof(MeshHeader) == 10 && offsetof(MeshHeader, TextureIndex) == 8);
static_assert(sizeof(ActionHeader) == 3 && offsetof(ActionHeader, LockPositions) == 2);
static_assert(sizeof(BoneHeader) == 34 && offsetof(BoneHeader, Parent) == 32);
static_assert(sizeof(D3MHeader) == 96 && offsetof(D3MHeader, RuntimeBytes) == 36 && offsetof(D3MHeader, Name) == 40);
static_assert(sizeof(D3MMesh) == 36 && offsetof(D3MMesh, VerticesOffset) == 10 &&
              offsetof(D3MMesh, MeshletsOffset) == 30);
static_assert(sizeof(D3MMeshlet) == 16 && offsetof(D3MMeshlet, IndicesOffset) == 4);
static_assert(alignof(Header) == 1 && alignof(MeshHeader) == 1 && alignof(ActionHeader) == 1 && alignof(BoneHeader) == 1);
static_assert(std::is_standard_layout_v<Header> && std::is_trivially_copyable_v<Header>);
static_assert(std::is_standard_layout_v<MeshHeader> && std::is_trivially_copyable_v<MeshHeader>);
static_assert(std::is_standard_layout_v<ActionHeader> && std::is_trivially_copyable_v<ActionHeader>);
static_assert(std::is_standard_layout_v<BoneHeader> && std::is_trivially_copyable_v<BoneHeader>);
static_assert(std::is_standard_layout_v<D3MHeader> && std::is_trivially_copyable_v<D3MHeader>);
static_assert(std::is_standard_layout_v<D3MMesh> && std::is_trivially_copyable_v<D3MMesh>);
inline constexpr std::size_t VectorBytes = 12, VertexBytes = 16, NormalBytes = 20, TexCoordBytes = 8, TriangleBytes = 64;
}
