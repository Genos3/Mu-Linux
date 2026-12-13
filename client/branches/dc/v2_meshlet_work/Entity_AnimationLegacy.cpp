#include <cstdint>
// Animación de modelos (Calc_RenderObject, BMD_Animation, Skeleton_Transform)
// y algunos helpers sueltos (CIsin, Screen_ToGLx/y).

#include "stdafx.h"
#include "Model/ModelTypes.h"
#include "Platform/Text.h"
#include "globals.h"
#include "functions.h"
#include "Net/Net.h"
#include "Entity/ObjectBounds.h"
#include "Entity/ObjectPose.h"
#include "Render/Skinning.h"
#include "Platform/Dreamcast/MUTrace.h"

extern "C" void DbgLogPublic(const char* msg);
extern void __cdecl operator_delete(void* ptr);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y)       (0)
#endif

#ifndef LODWORD
#define LODWORD(x)           (*((DWORD*)&(x)))
#define HIDWORD(x)           (*(((DWORD*)&(x))+1))
#define SLOBYTE(x)           (*((char*)&(x)))
#define SLOWORD(x)           (*((short*)&(x)))
#define SLODWORD(x)          (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x)            (*((unsigned char*)&(x)))
#define HIBYTE(x)            (*(((unsigned char*)&(x))+1))
#define LOWORD(x)            (*((unsigned short*)&(x)))
#define HIWORD(x)            (*(((unsigned short*)&(x))+1))
#endif


// FUN_004FAA70 @ 0x004FAA70 — Entity_PrepareRenderData(entity_ptr, shadow_pass, lod).
// Copies entity data into the class render struct at ModelsBase + entity_type*0xBC.
// Guards on entity visibility (entity+0x168 >= 0).
// Calls Sprite_Draw (BMD_Animation) and shadow/bone pass (Skeleton_Transform, BMD__RenderBody).
// Returns 1 on success, 0 if out of range.
// IDA: Calc_RenderObject (0x004FAA70)
int __cdecl Calc_RenderObject(OBJECT* object, char param_2, int param_3) {
    BYTE* param_1 = reinterpret_cast<BYTE*>(object);
    float fVar2 = AsObject(param_1)->Alpha;
    if (fVar2 < 0.01f)
        return 0;
    BMD* this_ = AsModel(ModelsBase) + object->Type;
    this_->BodyHeight = 0.0f;
    this_->ContrastEnable = AsObject(param_1)->ContrastEnable;
    Entity_GetLightScale(reinterpret_cast<uintptr_t>(param_1), reinterpret_cast<uintptr_t>(this_));
    void* puVar3 = AsObject(param_1)->EnableBoneMatrix == 0 ? (void*)&BoneScratchRoot
                                                                  : AsObject(param_1)->BoneMatrices;
    ObjectPose_PrepareBones(object, this_, (float*)puVar3, param_2);
    short cls = AsObject(param_1)->Type;
    EntityLodScale = 1.0f;
    if      (param_3 == 3) EntityLodScale = 1.4f;
    else if (param_3 == 2) EntityLodScale = 1.2f;
    else if (param_3 == 1) {
        // Contorno de seleccion (hover sobre monstruo/NPC).  IDA 0x4FAA70
        // case 1: DOS pasadas en RENDER_COLOR (flag 64), primero un contorno
        // ancho y oscuro y despues uno mas fino y claro, con un color por
        // pasada que depende de Kind (4 = NPC), y el caso Kind == 4 en el
        // factor de escala.
        this_->LightEnable = 0;
        const bool npc = (*(char *)&AsObject(param_1)->Kind == '\x04');
        for (int pass = 0; pass < 2; ++pass) {
            if (npc) {
                this_->BodyLight[0] = pass ? 0.16f : 0.02f;
                this_->BodyLight[1] = pass ? 0.7f  : 0.1f;
                EntityLodScale = pass ? 1.08f : 1.2f;
            } else {
                this_->BodyLight[0] = pass ? 0.7f  : 0.1f;
                this_->BodyLight[1] = pass ? 0.07f : 0.01f;
                if (cls == 0x12e)
                    EntityLodScale = pass ? 1.08f : 1.2f;
                else
                    EntityLodScale = (pass ? 0.039999999f : 0.1f) / AsObject(param_1)->Scale + 1.0f;
            }
            this_->BodyLight[2] = 0.0f;
            puVar3 = (*(char *)&AsObject(param_1)->EnableBoneMatrix=='\0') ? &BoneScratchRoot : static_cast<void*>(object->BoneMatrices);
            // IDA pasa `Translate` tal cual a sub_4404E0 (BMD_Animation recibe !Translate).
            Skeleton_Transform(this_, reinterpret_cast<float*>(puVar3), object->BoundingBoxMin,
                         object->BoundingBoxMax, object->OBB, param_2);
            BMD__RenderBody(this_, 0x40,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh, 0xffffffff);
        }
        Entity_GetLightScale(reinterpret_cast<uintptr_t>(param_1), reinterpret_cast<uintptr_t>(this_));
        EntityLodScale = 1.0f;
    }
    puVar3 = (*(char *)&AsObject(param_1)->EnableBoneMatrix=='\0') ? (void*)&BoneScratchRoot : static_cast<void*>(object->BoneMatrices);
    Skeleton_Transform(this_, reinterpret_cast<float*>(puVar3), object->BoundingBoxMin,
                 object->BoundingBoxMax, object->OBB, param_2);
    return 1;
}
// Skeleton_Transform @ 0x004404e0 — Skeleton_Transform (thiscall: bone→vertex pipeline)
// Applies bone matrices from param_1 to all mesh vertices; stores results in
// BoneVertOutBase (vertex buffer, stride 3 floats per vertex, indexed by sub-mesh).
// param_1  = bone transform array (param_1[bone*0x30] = 3x4 matrix)
// param_2  = AABB min ptr (in), param_3 = AABB max ptr (in)
// param_4  = AABB output ptr [12 floats: min.xyz, size.xyz, 3 zeros, size.w]
// param_5  = if non-zero: also applies entity scale+offset (this+0x68/6c/70/74)
// Uses EntityLodScale scale flag: if != 1.0 → calls Vector_Rotate (scaled transform).
void __cdecl Skeleton_Transform(void* this_, float* boneMatrices, float* param_2, float* param_3,
                           float* param_4, char param_5) {
    // [0-2]=AABB min, [3-5]=AABB max / work dir, [6..8]=transformed dir.
    // In the Ghidra decompile local_54[7]/[8] appear as adjacent stack slots
    // local_38/local_34. A previous port declared those as separate floats, so
    // Vector_InverseRotate writing 3 floats at &local_54[6] overflowed past local_54's
    // 7-elem bound → /GS stack-cookie corruption. Keep them as one 9-elem array
    // and reference [7]/[8] directly where the Ghidra names appear.
    BYTE* param_1 = reinterpret_cast<BYTE*>(boneMatrices);
    Skinning::Invalidate();
    float local_54[9];
    // Inicializar sólo la dirección capturada cuando la iluminación está desactivada.
    local_54[6]=local_54[7]=local_54[8]=0.f;
    float local_30[12];
    int   local_58 = 0;
    int   local_64 = 0, local_6c = 0;
    // El original (IDA sub_4404E0 lines 84/172/206) mantiene DOS punteros — v37
    // es la BASE del mesh actual y v35 = v37 al entrar a cada mesh, para que ++v35
    // itere por normales y v37 += kMeshVertStride al final del mesh avance a la base del
    // siguiente mesh ABSOLUTAMENTE. Con un único puntero se acumularía el offset
    // de normales y se desalinearían los slots que BMD_DrawMesh lee en
    // IntensityTransformBuf + meshIdx*kMeshVertStride.
    float* local_68_base = (float*)&IntensityTransformBuf;  // base del mesh actual
    float* local_68;                                  // light-buffer cursor

    // optional lighting direction compute
    if (*(char*)&((BMD*)(uintptr_t)(this_))->LightEnable != '\0') {
        if (RenderSubModeFlag == '\0') {
            local_54[3] = 0.0f; local_54[4] = -1.5f; local_54[5] = 0.0f;
        } else {
            local_54[3] = 1.3f; local_54[4] = 0.0f; local_54[5] = 2.0f;
        }
        Matrix_BuildFromEuler((float*)((char*)this_ + 0x8c + BMD_FIELD_SHIFT), local_30);
        Vector_InverseRotate(local_54 + 3, local_30, local_54 + 6);
    }
    // init AABB for bounding-box mode
    if (EditFlag == 2) {
        local_54[0]=999999.0f; local_54[1]=999999.0f; local_54[2]=999999.0f;
        local_54[3]=-999999.0f; local_54[4]=-999999.0f; local_54[5]=-999999.0f;
    }
    // per-sub-mesh bone transform loop
    int meshCount = (int)(short)*(short*)((char*)this_ + 0x24);
    // GUARD (desviación): si el modelo (this_) tiene el puntero Meshs (+0x28)
    // NULL/basura o un meshCount insano (preview char del panel crear-personaje sin
    // modelo válido), abortar antes de deferenciar.
    {
        uintptr_t meshsPtr = (uintptr_t)((BMD*)(uintptr_t)(this_))->Meshs;
        if (meshsPtr < 0x10000u || meshCount < 0 || meshCount > 200) {
            static bool s_loggedNoMeshs = false;
            if (!s_loggedNoMeshs) {
                s_loggedNoMeshs = true;
                char _nb[120];
                Platform::TextFormatTruncated(_nb, sizeof(_nb), Platform::TruncateText,
                    "XFORM_NO_MESHS etype=%d meshsPtr=%08x meshCount=%d",
                    (int)*(short*)((char*)this_ + 2), meshsPtr, meshCount);
                DbgLogPublic(_nb);
            }
            return;
        }
    }
    // DC: single sequential pass. PC's pose-cache and parallel-worker paths are
    // not needed here - the legacy renderer reads the bone pools directly, and
    // the models are small enough that one clear loop is cheaper than dispatch.
    for (local_58 = 0; local_58 < meshCount; local_58++) {
        intptr_t meshPtr = (intptr_t)((BMD*)(uintptr_t)(this_))->Meshs + local_6c;
        int vertCount = (int)(short)*(short*)(meshPtr + 4);
        // GUARD (desviación): el preview char del panel crear-personaje puede quedar
        // con una malla cuyo array de vértices/normales es NULL (modelo sin cargar).
        // Si la malla es inválida, se saltea (avanzando los offsets per-mesh) y se
        // loguea una vez el entity_type.
        {
            intptr_t vArr = (intptr_t)((ClothModelMesh*)(uintptr_t)meshPtr)->Vertices;
            intptr_t nArr = (intptr_t)((ClothModelMesh*)(uintptr_t)meshPtr)->Normals;
            int nCount = (int)(short)*(short*)(meshPtr + 6);
            bool bad = (vArr < 0x10000u ||
                        nArr < 0x10000u ||
                        vertCount < 0 || vertCount > 20000 ||
                        nCount   < 0 || nCount   > 20000);
            if (bad) {
                static bool s_loggedInvMesh = false;
                if (!s_loggedInvMesh) {
                    s_loggedInvMesh = true;
                    char _ib[160];
                    Platform::TextFormatTruncated(_ib, sizeof(_ib), Platform::TruncateText,
                        "XFORM_INVALID_MESH etype=%d meshsPtr=%p mesh=%d/%d vArr=%08x nArr=%08x vc=%d nc=%d",
                        (int)*(short*)((char*)this_ + 2), (void*)(intptr_t)(intptr_t)((BMD*)(uintptr_t)(this_))->Meshs,
                        local_58, meshCount, vArr, nArr, vertCount, nCount);
                    DbgLogPublic(_ib);
                }
                // The renderer reads every vertex slot unconditionally (see
                // BMD__RenderMeshTranslate). Leaving this mesh's slots holding
                // the previous model/pose makes triangles connect to stale
                // vertices and stretch across the screen. Collapse the whole
                // mesh to the entity origin instead so it degenerates harmlessly.
                {
                    const float* origin = (const float*)((char*)this_ + 0x6c);
                    float* skipped = (float*)((char*)&BoneVertOutBase + local_64);
                    for (int v = 0; v < kMeshVertStride; ++v) {
                        skipped[v * 3 + 0] = origin[0];
                        skipped[v * 3 + 1] = origin[1];
                        skipped[v * 3 + 2] = origin[2];
                    }
                }
                local_6c += sizeof(ClothModelMesh);
                local_68_base += kMeshVertStride;
                local_64 += kMeshVertStride * 12;
                continue;
            }
        }
        float* pfOut = (float*)((char*)&BoneVertOutBase + local_64);
        // GUARD (desviación): el indice de hueso del vertice (`*vs`) indexa
        // `BoneTransform` con stride 0x30, y ese bloque lo aloca
        // CreateCharacterPointer como `operator_new(48 * numBones)`.  Un vertice
        // que referencie un hueso fuera de rango lee fuera del bloque -> AV dentro de
        // Vector_Transform.
        //
        // El original no acota; aca se saltea el vertice y se loguea UNA vez con
        // el tipo de entidad, el modelo y los dos numeros, para poder atacar la
        // causa (que el modelo y el BoneTransform no correspondan) con datos.
        const int nBonesGuard = (int)(short)*(short*)((char*)this_ + 0x22);
        const ClothModelMesh* meshInfo = reinterpret_cast<const ClothModelMesh*>(meshPtr);
        if (g_DcMeshletsEnabled && meshInfo->MeshletCount > 0 && param_5 == '\0' && EntityLodScale == 1.0f) {
            // D3M v2 meshlets: skin one small cluster into a reusable workspace,
            // scatter the results into the shared scratch slots, then reuse the
            // workspace for the next cluster. No culling, no baked vertices.
            static float meshletWorkspace[3 * kMeshVertStride];
            for (int cluster = 0; cluster < meshInfo->MeshletCount; ++cluster) {
                const Meshlet& meshlet = meshInfo->Meshlets[cluster];
                for (int local = 0; local < meshlet.VertexCount; ++local) {
                    const int source = meshlet.VertexMap[local];
                    if (source < 0 || source >= vertCount) continue;
                    short* vs = reinterpret_cast<short*>(
                        (char*)(source * 0x10) + (intptr_t)meshInfo->Vertices);
                    const int boneIdx = (int)*vs;
                    float* dst = meshletWorkspace + local * 3;
                    if (boneIdx < 0 || (nBonesGuard > 0 && boneIdx >= nBonesGuard) || boneIdx >= 200) {
                        const float* origin = (const float*)((char*)this_ + 0x6c);
                        dst[0] = origin[0]; dst[1] = origin[1]; dst[2] = origin[2];
                    } else {
                        Vector_Transform((float*)(vs + 2), (float*)(boneIdx * 0x30 + param_1), dst);
                    }
                }
                for (int local = 0; local < meshlet.VertexCount; ++local) {
                    const int source = meshlet.VertexMap[local];
                    if (source < 0 || source >= vertCount) continue;
                    // Renderer reads BoneVertBufBase (+0), not BoneVertOutBase (+8).
                    float* dst = reinterpret_cast<float*>(
                        (char*)&BoneVertBufBase + local_64 + source * 12);
                    std::memcpy(dst, meshletWorkspace + local * 3, 3 * sizeof(float));
                }
            }
            pfOut += vertCount * 3;
        } else {
        for (intptr_t vi = 0; vi < vertCount; vi++) {
            short* vs = (short*)((char*)(vi * 0x10) + (intptr_t)((ClothModelMesh*)(uintptr_t)meshPtr)->Vertices);
            const int boneIdx = (int)*vs;
            if (boneIdx < 0 || (nBonesGuard > 0 && boneIdx >= nBonesGuard) || boneIdx >= 200) {
                static bool s_loggedBadBone = false;
                if (!s_loggedBadBone) {
                    s_loggedBadBone = true;
                    char _bb[180];
                    Platform::TextFormatTruncated(_bb, sizeof(_bb), Platform::TruncateText,
                        "XFORM_BAD_BONE etype=%d mesh=%d/%d vert=%d/%d bone=%d nBones=%d bt=%p",
                        (int)*(short*)((char*)this_ + 2), local_58, meshCount,
                        vi, vertCount, boneIdx, nBonesGuard, (void*)param_1);
                    DbgLogPublic(_bb);
                }
                // Never leave the slot untouched: BMD__RenderMeshTranslate
                // consumes it anyway, and a stale vertex from another pose/model
                // produces a long stretched triangle (often toward map origin).
                // Collapse it to the entity's world origin so the triangle
                // degenerates to a point instead.
                {
                    const float* origin = (const float*)((char*)this_ + 0x6c);
                    pfOut[-2] = origin[0];
                    pfOut[-1] = origin[1];
                    pfOut[0]  = origin[2];
                }
                pfOut += 3;
                continue;
            }
            float* pfDst = pfOut - 2;
            if (EntityLodScale == 1.0f) {
                Vector_Transform((float*)(vs + 2), (float*)(*vs * 0x30 + param_1), pfDst);
                if (param_5 != '\0') {
                    float sc = *(float*)&((BMD*)(uintptr_t)(this_))->BodyScale;
                    pfDst[0] *= sc; pfOut[-1] *= sc; *pfOut *= sc;
                }
            } else {
                Vector_Rotate((float*)(vs + 2), (float*)(*vs * 0x30 + param_1), pfDst);
                pfDst[0]  = EntityLodScale * pfDst[0]  + *(float*)(*vs * 0x30 + 0x0c + param_1);
                pfOut[-1] = EntityLodScale * pfOut[-1] + *(float*)(*vs * 0x30 + 0x1c + param_1);
                *pfOut    = EntityLodScale * *pfOut    + *(float*)(*vs * 0x30 + 0x2c + param_1);
                if (param_5 != '\0') {
                    float sc = *(float*)&((BMD*)(uintptr_t)(this_))->BodyScale;
                    pfDst[0] *= sc; pfOut[-1] *= sc; *pfOut *= sc;
                }
            }
            if (EditFlag == 2) {
                // update AABB (min/max per axis)
                if (pfDst[0] < local_54[0]) local_54[0] = pfDst[0];
                if (local_54[3] < pfDst[0]) local_54[3] = pfDst[0];
                if (pfOut[-1] < local_54[1]) local_54[1] = pfOut[-1];
                if (local_54[4] < pfOut[-1]) local_54[4] = pfOut[-1];
                if (*pfOut < local_54[2]) local_54[2] = *pfOut;
                if (local_54[5] < *pfOut) local_54[5] = *pfOut;
            }
            if (param_5 != '\0') {
                pfDst[0]  += *(float*)&((BMD*)(uintptr_t)(this_))->BodyOrigin[0];
                pfOut[-1] += *(float*)&((BMD*)(uintptr_t)(this_))->BodyOrigin[1];
                *pfOut    += *(float*)&((BMD*)(uintptr_t)(this_))->BodyOrigin[2];
            }
            pfOut += 3;
        }
        }
        // normal transform + per-vertex lighting (IDA sub_4404E0 L172-206).
        // Son DOS buffers separados:
        //   • normal transformada → NORMAL buffer (TransformedNormalBuf + local_64,
        //     stride 3 floats), que lee el chrome env-map en BMD_DrawMesh.
        //   • intensidad de luz (dot con la dir de luz) → LIGHT buffer
        //     (IntensityTransformBuf, stride 1 float).
        // `v20 = &TransformedNormalBuf + v9` (normal) y `v35 = v37` (light) son punteros
        // independientes, fiel a IDA.
        local_68 = local_68_base;   // v35 — light buffer (1 float/vertex)
        float* pfNrmBase = (float*)((char*)&TransformedNormalBuf + local_64);  // v20 — normal buffer (3 floats/normal)
        int normCount = (int)(short)*(short*)(meshPtr + 6);
        for (intptr_t ni = 0; ni < normCount; ni++) {
            short* ns = (short*)(ni * 0x14 + (intptr_t)((ClothModelMesh*)(uintptr_t)meshPtr)->Normals);
            // VectorRotate(normal_src, boneMatrix, dst=normal buffer)
            Vector_Rotate((float*)(ns + 2), (float*)(*ns * 0x30 + param_1), pfNrmBase);
            if (*(char*)&((BMD*)(uintptr_t)(this_))->LightEnable != '\0') {
                // dot(transformed_light_dir, transformed_normal):
                // Ghidra local_38 == local_54[7] (Y), local_34 == local_54[8] (Z).
                float lit = (local_54[7] * pfNrmBase[1] + local_54[6] * pfNrmBase[0] + local_54[8] * pfNrmBase[2])
                            * 0.8f + 0.4f;
                if (lit < 0.2f) lit = 0.2f;
                *local_68 = lit;
            }
            local_68++;       // light buffer += 1 float
            pfNrmBase += 3;   // normal buffer += 3 floats
        }
        local_6c += sizeof(ClothModelMesh);
        // Avanzar la BASE del mesh kMeshVertStride floats (60000 bytes)
        // ABSOLUTAMENTE — equivale a `v37 += kMeshVertStride` en IDA line 206.
        local_68_base += kMeshVertStride;
        local_64 += kMeshVertStride * 12;
    }
    // El editor usa los extremos de la malla; la ruta normal, los bounds locales.
    const float* boundsMin = EditFlag == 2 ? local_54 : param_2;
    const float* boundsMax = EditFlag == 2 ? local_54 + 3 : param_3;
    ObjectBounds_Build(boundsMin, boundsMax, (float*)((char*)this_ + 0x6c + BMD_FIELD_SHIFT), param_4);
    // compute largest dimension for bounding radius
    float dx=local_54[3]-local_54[0], dy=local_54[4]-local_54[1], dz=local_54[5]-local_54[2];
    float maxD = (dy > dx ? dy : dx);
    if (dz > maxD) maxD = (dx <= dy ? dy : dx);
    *(float*)((char*)this_ + 0xb4 + BMD_FIELD_SHIFT) = maxD;
}
// BMD_TransformPosition — implemented in src/Math/Math_3D.cpp (Bone_TransformVertex)
// Triangle_ComputeNormal — implemented in src/Math/Math_3D.cpp
// Particle_Spawn — implemented in src/Render/Particle_Spawn.cpp (Particle_Spawn)
// CreateSprite — implemented in src/Render/Particle.cpp (Effect_Spawn, returns int)
// PressKey — implemented in src/Input/Input.cpp
// UIChatLogWindow_AddText — UIChatLogWindow_AddText — implemented above as UIChatLogWindow_AddText
// TestFrustrum2D — implemented in src/Terrain/Terrain_Utils.cpp
// OpenJPG — implemented in src/Render/Texture/Texture.cpp (Texture_Load)
// ═════════════════════════════════════════════════════════════════════════════

// CSimpleModulus crypto (CSimpleModulus_Encode/cd20/cca0/ce30 + helpers) vive en
// src/Net/Crypto.cpp.

// Chat_ValidateInputCommand — implemented in src/UI/Chat.cpp
// GL_DrawTexture — implemented in src/Render/GL_2D.cpp
// RenderSprite_0 — implemented in src/Render/Sprite.cpp (Sprite_DrawTexturedQuad)

// CIsin @ 0x005433b0 — GetTickCount-based time accumulator
// Takes x87 FPU float10 (in_ST0) from the FPU stack, converts to double, passes to
// checkTOS_withFB (store low DWORD) + FUN_005433cd (return via x87). Returns float10.
// Ghidra shows void; real calling convention returns value on x87 stack.
float10 __cdecl CIsin(void) { return 0.0L; }

// ── Screen coordinate converters (@ 0x00511950 / 0x00511980) ─────────────────
float __cdecl Screen_ToGLx(float x) { return x; }
float __cdecl Screen_ToGLy(float y) { return y; }

// ── AttackEffect / UseSkillWarrior ────────────────────────────────────────────
