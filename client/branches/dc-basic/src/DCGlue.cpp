// DCGlue.cpp - Dreamcast-only adapters for shared code whose PC implementations
// are GL 4.3 / PNG-file based (ImageCodec, OpenPNG, MeshDraw, Skinning).
// The actual DC drawing goes through DCPVR.cpp (PVR2 via BufferedDraw::Backend).
#include "stdafx.h"
#ifdef __DREAMCAST__

#include "ImageCodec.h"
#include "MeshTopology.h"
#include "Skinning.h"
#include "RenderState.h"
#include <stdlib.h>
#include <string.h>

// --- ImageCodec ------------------------------------------------------------
// DC assets are pre-converted offline (.dt PVR textures / .bin terrain streams);
// there is no runtime PNG decode or screenshot PNG encode on the console.
namespace ImageCodec {
Image::~Image() { free(pixels); pixels = nullptr; }
bool DecodePng(FILE*, int, int, Image&) { return false; }
bool WritePng(FILE*, int, int, const void*) { return false; }
}

// --- Texture loader entry point -------------------------------------------
int Texture_Load(const char* path, int id, int min_filt, int wrap, int flag, char show_err);
int __cdecl OpenPNG(const char* path, int id, int filter, int wrap, int bFullPath, char bCheck)
{
    return Texture_Load(path, id, filter, wrap, bFullPath, bCheck);
}

// --- Skinning --------------------------------------------------------------
// The PVR TA has no programmable vertex stage. BMD poses are transformed on
// the CPU into MeshDraw::Input::positions before reaching this layer.
namespace Skinning {
bool Draw(const void*, const void*, unsigned, const BufferedDraw::Vertex*,
          const int*, const int*, size_t, size_t,
          const float*, int, const float*, bool, const float*) { return false; }
void ResidentLayout(unsigned) {}
bool DrawResident(const ResidentDraw&) { return false; }
void Release() {}
}

// --- MeshDraw: BMD geometry through the SH4ZAM direct-rendering path --------
// MeshTopology provides de-duplicated corners + indices; expand once into a
// BufferedDraw::Vertex array and submit triangles to the common PVR backend.
namespace BufferedDraw { namespace Backend {
void SubmitCore(unsigned mode, const Vertex* vertices, size_t count,
                const unsigned* indices, size_t icount);
}}

namespace MeshDraw {
namespace {
void SetCurrent(const float* color, const float* uv)
{
    float* s = RenderState::Mutable().color;
    memcpy(s, color, 4 * sizeof(float));
    float* t = RenderState::Mutable().uv;
    t[0] = uv[0]; t[1] = uv[1]; t[2] = 0.0f; t[3] = 1.0f;
}
MU_VEC_TYPE(BufferedDraw::Vertex, CornerVec);
static CornerVec s_corners;
}

bool DrawShadow(const void*, const char*, const float*, const float*) { return false; }
void Release() { MeshTopology::Release(); s_corners.clear(); }
void ToggleResident() {}

bool Draw(const Input& input)
{
    if (input.faceCount <= 0 || input.positionCount <= 0 || !input.faces || !input.positions) return false;
    const bool lit = input.mode == 2 && input.light;
    const bool chrome = input.mode == 4, textured = input.mode == 2;
    if ((lit || chrome) && (input.normalCount <= 0 || !(chrome ? input.chromeUV : input.colors))) return false;
    if (textured && (input.uvCount <= 0 || !input.uv)) return false;
    MeshTopology::Mesh* mesh = MeshTopology::Get(input);
    if (!mesh || mesh->indices.size() < 3) return false;
    if (mesh->minimum.position < 0 || mesh->maximum.position >= input.positionCount) return false;
    if ((lit || chrome) && (mesh->minimum.normal < 0 || mesh->maximum.normal >= input.normalCount)) return false;
    if (textured && (mesh->minimum.uv < 0 || mesh->maximum.uv >= input.uvCount)) return false;

    const BufferedDraw::Vertex captured = input.attributes
        ? *input.attributes
        : BufferedDraw::CaptureAttributes(!lit && !chrome, !textured && !chrome);
    float color[4];
    memcpy(color, captured.color, sizeof(color));
    float uv[4] = { captured.uv[0], captured.uv[1], 0.0f, 1.0f };
    if (chrome && input.bodyLight) {
        memcpy(color, input.bodyLight, 3 * sizeof(float));
        color[3] = input.alpha < 1.0f ? input.alpha : 1.0f;
    } else if (lit) {
        color[3] = input.alpha < 1.0f ? input.alpha : 1.0f;
    }

    s_corners.resize(mesh->corners.size());
    BufferedDraw::Vertex* corners = s_corners.data();
    for (size_t i = 0; i < mesh->corners.size(); ++i) {
        const MeshTopology::Corner& c = mesh->corners[i];
        BufferedDraw::Vertex& v = corners[i];
        memcpy(v.position, input.positions + c.position * 3, sizeof(v.position));
        memcpy(v.color, color, sizeof(v.color));
        if (lit) {
            memcpy(v.color, input.colors + c.normal * 3, 3 * sizeof(float));
            v.color[3] = color[3];
        }
        v.uv[0] = captured.uv[0]; v.uv[1] = captured.uv[1]; v.uv[2] = 0.0f; v.uv[3] = 1.0f;
        if (textured || chrome) {
            const float* t = chrome ? input.chromeUV + c.normal * 2 : input.uv + c.uv * 2;
            v.uv[0] = t[0]; v.uv[1] = t[1];
            if (textured && input.offset) { v.uv[0] += input.u; v.uv[1] += input.v; }
        }
    }
    BufferedDraw::Flush();
    BufferedDraw::Backend::SubmitCore(4 /* GL_TRIANGLES */, corners, s_corners.size(),
                                      mesh->indices.data(), mesh->indices.size());
    const BufferedDraw::Vertex& last = corners[mesh->indices.back()];
    SetCurrent(last.color, last.uv);
    return true;
}
} // namespace MeshDraw

#endif // __DREAMCAST__
