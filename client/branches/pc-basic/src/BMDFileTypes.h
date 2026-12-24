#pragma once
#include <cstddef>
#include <cstdint>

// Cabeceras de archivo .bmd normalizado, independientes de los punteros nativos.
// IDA BMD::Open 0x004423E0; v12 conserva el mismo payload después de descifrar.
namespace BmdFile {
#pragma pack(push, 1)
struct Header {
    char Signature[3];
    unsigned char Version;
    char Name[32];
    short MeshCount;
    short BoneCount;
    short ActionCount;
};
struct MeshHeader {
    short VertexCount, NormalCount, TexCoordCount, TriangleCount, TextureIndex;
};
struct ActionHeader {
    short FrameCount;
    unsigned char LockPositions;
};
struct BoneHeader {
    char Name[32];
    short Parent;
};
#pragma pack(pop)
static_assert(sizeof(Header) == 42 && offsetof(Header, Name) == 4);
static_assert(offsetof(Header, MeshCount) == 36 && offsetof(Header, BoneCount) == 38 && offsetof(Header, ActionCount) == 40);
static_assert(sizeof(MeshHeader) == 10 && offsetof(MeshHeader, TextureIndex) == 8);
static_assert(sizeof(ActionHeader) == 3 && offsetof(ActionHeader, LockPositions) == 2);
static_assert(sizeof(BoneHeader) == 34 && offsetof(BoneHeader, Parent) == 32);
static_assert(alignof(Header) == 1 && alignof(MeshHeader) == 1 && alignof(ActionHeader) == 1 && alignof(BoneHeader) == 1);
inline constexpr size_t VectorBytes = 12, VertexBytes = 16, NormalBytes = 20, TexCoordBytes = 8, TriangleBytes = 64;
}
