// Topología de las mallas BMD, común a los backends (ver MeshTopology.h).
#include "MeshTopology.h"
#include <algorithm>
#include <cstring>

namespace MeshTopology {
namespace {
MU_MAP_TYPE(const void*, Mesh, MeshMap); MeshMap meshes = MU_MAP_ZERO(const void*, Mesh);
unsigned long long nextRevision=1;
short ReadShort(const unsigned char* p) { short value;memcpy(&value,p,sizeof(value));return value; }
unsigned int FacesSample(const unsigned char* faces,size_t size) {
    // FNV-1a de la primera y la última cara: barato y suficiente para
    // reconocer un modelo recargado en la misma dirección.
    unsigned int hash=2166136261u;
    auto mix=[&](const unsigned char* p,size_t n){ for(size_t i=0;i<n;++i){hash^=p[i];hash*=16777619u;} };
    mix(faces,MU_MIN(size,size_t(36)));if(size>36) mix(faces+size-36,36);
    return hash;
}
void Clear(Mesh& m) {
    m.corners.clear();m.indices.clear();m.faces.clear();m.positions.clear();m.normals.clear();
    m.facesSource=nullptr;m.facesSample=0;
    m.residentVertices=nullptr;m.residentTried=false;m.maxBone=-1;m.resident.clear();
}
}
Mesh* Get(const MeshDraw::Input& input) {
    auto& m=meshes[input.key];
    const size_t size=size_t(input.faceCount)*36;
    const unsigned int sample=FacesSample(input.faces,size);
    if(m.facesSource==input.faces && m.faces.size()==size && m.facesSample==sample) return &m;
    if(m.faces.size()==size && !memcmp(m.faces.data(),input.faces,size)) {
        m.facesSource=input.faces;m.facesSample=sample;return &m;
    }
    Clear(m);m.revision=nextRevision++;
    MU_MAP_TYPE(unsigned long long, unsigned, UniqueMap); UniqueMap unique = MU_MAP_ZERO(unsigned long long, unsigned);
    for(int f=0;f<input.faceCount;++f) {
        const auto* face=input.faces+f*36;const int n=static_cast<signed char>(*face);
        if(n>4) { Clear(m);return nullptr; }
        for(int v=0;v<n;++v) {
            const Corner c{ReadShort(face+2+v*2),ReadShort(face+10+v*2),ReadShort(face+18+v*2)};
            const auto key=static_cast<unsigned long long>(static_cast<unsigned short>(c.position)) |
                (static_cast<unsigned long long>(static_cast<unsigned short>(c.normal))<<16) | (static_cast<unsigned long long>(static_cast<unsigned short>(c.uv))<<32);
            if(!unique.find(key)) { unique.emplace(key,(unsigned)m.corners.size()); m.corners.push_back(c); }
            m.indices.push_back(unique[key]);
        }
    }
    if(m.corners.empty()) { Clear(m);return nullptr; }
    for(const auto& c:m.corners) { m.positions.push_back(c.position);m.normals.push_back(c.normal); }
    m.minimum=m.maximum=m.corners.front();
    for(const auto& c:m.corners) {
        m.minimum.position=MU_MIN(m.minimum.position,c.position);m.maximum.position=MU_MAX(m.maximum.position,c.position);
        m.minimum.normal=MU_MIN(m.minimum.normal,c.normal);m.maximum.normal=MU_MAX(m.maximum.normal,c.normal);
        m.minimum.uv=MU_MIN(m.minimum.uv,c.uv);m.maximum.uv=MU_MAX(m.maximum.uv,c.uv);
    }
    m.faces.assign(input.faces,input.faces+size);m.facesSource=input.faces;m.facesSample=sample;
    return &m;
}
// DESVIACION: los datos fijos de cada esquina (posición y normal en el
// espacio del hueso, hueso y UV) se suben una vez por malla. Por cuadro sólo
// viaja la paleta de huesos; el color y el desplazamiento de UV son uniformes.
bool Resident(Mesh& m,const MeshDraw::Input& input) {
    if(!m.resident.empty() && m.residentVertices==input.rawVertices) return true;
    if(m.residentTried && m.residentVertices==input.rawVertices) return false;
    m.resident.clear();m.residentTried=true;m.residentVertices=input.rawVertices;m.maxBone=-1;
    if(!input.rawVertices) return false;
    StaticVertexVec data = MU_VEC_ZERO(Skinning::StaticVertex); data.resize(m.corners.size()); memset(data.data(),0,data.size()*sizeof(Skinning::StaticVertex));
    int maxBone=-1;
    for(size_t i=0;i<m.corners.size();++i) {
        const auto& c=m.corners[i];auto& v=data[i];
        short bone;memcpy(&bone,input.rawVertices+c.position*16,2);
        if(bone<0) return false;
        memcpy(v.position,input.rawVertices+c.position*16+4,sizeof(v.position));v.bone=float(bone);
        maxBone=MU_MAX(maxBone,int(bone));
        v.normal[0]=v.normal[1]=v.normal[2]=v.normal[3]=0;
        if(input.rawNormals && c.normal>=0 && c.normal<input.normalCount) {
            short normalBone;memcpy(&normalBone,input.rawNormals+c.normal*20,2);
            if(normalBone<0) return false;
            memcpy(v.normal,input.rawNormals+c.normal*20+4,3*sizeof(float));v.normal[3]=float(normalBone);
            maxBone=MU_MAX(maxBone,int(normalBone));
        }
        v.uv[0]=v.uv[1]=0;
        if(input.uv && c.uv>=0 && c.uv<input.uvCount) { v.uv[0]=input.uv[c.uv*2];v.uv[1]=input.uv[c.uv*2+1]; }
    }
    m.resident.ptr=data.ptr;m.resident.len=data.len;m.resident.cap=data.cap;data.ptr=nullptr;data.len=data.cap=0;
    m.maxBone=maxBone;m.residentRevision=nextRevision++;
    return true;
}
void Release() { meshes.clear(); }
}
