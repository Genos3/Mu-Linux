#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <cstddef>

// Registros temporales y de ejecución; nunca se serializan como structs nativos.
// IDA 0x40AB90..0x40C16D. Límites derivados de las tablas originales.
namespace Smd {
using Vector = std::array<float, 3>;
struct Node {
    std::string Name;
    short Parent;
};
struct Pose {
    std::vector<Vector> Positions, Angles;
};
struct Corner {
    short Bone;
    Vector Position, Normal;
    std::array<float, 2> UV;
};
struct Triangle {
    std::string Material;
    std::array<Corner, 3> Corners;
};
#pragma pack(push, 1)
struct Vertex {
    short Bone;
    unsigned char Padding[2];
    float Position[3];
};
struct Normal {
    short Bone;
    unsigned char Padding[2];
    float Direction[3];
    short Vertex;
    unsigned char Padding18[2];
};
struct UV {
    float U, V;
};
struct Face {
    unsigned char Count, Padding;
    short Vertices[4], Normals[4], UVs[4], Adjacent[4];
    unsigned char Padding34[2];
};
struct Mesh {
    unsigned char Unknown0[2];
    short Texture, VertexCount, NormalCount, UVCount, FaceCount;
    unsigned char Unknown12[4];
    Vertex *Vertices;
    Normal *Normals;
    UV *UVs;
    Face *Faces;
    unsigned char Unknown32[4];
    unsigned char *Script;
};
struct Keys {
    float *Positions;
    float *Angles;
    float *Quaternions;
};
struct Bone {
    char Name[32];
    short Parent;
    unsigned char Dummy, Padding35;
    Keys *Actions;
    unsigned char BoundsEnabled, Padding[3];
    float Bounds[8][3];
};
struct Action {
    unsigned char Flags[8];
    short Frames;
    unsigned char Lock, Padding11;
    float *Positions;
};
#pragma pack(pop)
static_assert(sizeof(Vertex) == 16 && offsetof(Vertex, Position) == 4);
static_assert(sizeof(Normal) == 20 && offsetof(Normal, Vertex) == 16);
static_assert(sizeof(UV) == 8 && sizeof(Face) == 36 && offsetof(Face, Adjacent) == 26);
static_assert(sizeof(Mesh) == 20 + 5 * sizeof(void *) && offsetof(Mesh, Vertices) == 16);
static_assert(offsetof(Mesh, Script) == 20 + 4 * sizeof(void *));
static_assert(sizeof(Keys) == 3 * sizeof(void *) && sizeof(Bone) == 136 + sizeof(void *));
static_assert(offsetof(Bone, Actions) == 36 && offsetof(Bone, Bounds) == 40 + sizeof(void *));
static_assert(sizeof(Action) == 12 + sizeof(void *) && offsetof(Action, Positions) == 12);
struct BuiltMesh {
    std::string Material;
    std::vector<Vertex> Vertices;
    std::vector<Normal> Normals;
    std::vector<UV> UVs;
    std::vector<Face> Faces;
};
struct Document {
    std::vector<Node> Nodes;
    Pose Bind;
    std::vector<Pose> Frames;
    size_t FrameCount = 0;
    std::vector<Triangle> Triangles;
    std::vector<BuiltMesh> Meshes;
};
bool Read(FILE *file, int type, bool flip);
bool Fixup();
const Document &Current();
bool BuildModel(void *model, int capacity);
bool AddAnimation(void *model, bool lock);
bool SelectModel(void *model);
void Forget(void *model);
const char *LastError();
} // namespace Smd
