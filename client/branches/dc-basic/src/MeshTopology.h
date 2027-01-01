#pragma once
#include "MeshDraw.h"
#include "Skinning.h"
#include <cstdint>
#include "MuContainers.h"
#include "MuMinMax.h"

// Topología de las mallas BMD, común a los backends: las esquinas únicas
// (posición, normal, UV) con sus índices, y los vértices fijos en el espacio
// del hueso para dibujarlas residentes en la GPU. Cada backend crea sus
// buffers a partir de esto y los rehace cuando cambia la revisión.
namespace MeshTopology {
struct Corner { int position,normal,uv; };
MU_VEC_TYPE(unsigned char, ByteVec);
MU_VEC_TYPE(Corner, CornerVec);
MU_VEC_TYPE(unsigned, UintVec);
MU_VEC_TYPE(int, IntVec);
MU_VEC_TYPE(Skinning::StaticVertex, StaticVertexVec);
struct Mesh {
    ByteVec faces;
    // Origen y muestra de las caras ya verificadas: si coinciden, el modelo
    // no cambió y se evita comparar todas las caras en cada envío.
    const unsigned char* facesSource=nullptr;unsigned int facesSample=0;
    CornerVec corners;
    UintVec indices;
    Corner minimum{},maximum{};
    IntVec positions,normals;
    unsigned long long revision=0;           // cambia cada vez que se rearma
    // Malla residente (Skinning::StaticVertex), armada a pedido.
    const unsigned char* residentVertices=nullptr;
    bool residentTried=false;
    int maxBone=-1;
    StaticVertexVec resident;
    unsigned long long residentRevision=0;
};
// La malla de input.key, rearmada si las caras cambiaron; nula si no sirve.
Mesh* Get(const MeshDraw::Input& input);
// Vértices residentes de la malla (Mesh::resident); false si no admite el camino.
bool Resident(Mesh& mesh,const MeshDraw::Input& input);
void Release();
}
