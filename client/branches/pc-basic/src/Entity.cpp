// Entity.cpp — merged from Entity_ActionLegacy.cpp, Entity_AnimationLegacy.cpp, Entity_BoneEffects.cpp, Entity_DrawAt.cpp, Entity_DrawByType.cpp, Entity_DrawSetup.cpp, Entity_HeadMotion.cpp, Entity_Init.cpp, Entity_LegacyEffects.cpp, Entity_LegacyPoolCleanup.cpp, Entity_LegacyTeleport.cpp, Entity_Lookup.cpp, Entity_MoveClient.cpp, Entity_PrepareRender.cpp, Entity_Render.cpp, Entity_RenderAll_3D.cpp, Entity_Render_3D.cpp, Entity_Reset.cpp, Entity_Spawn.cpp, Entity_UpdateRender.cpp.

#include "stdafx.h"
#include "globals.h"
#include "functions.h"
#include "Net.h"
#include <cstdint>
#include "ModelTypes.h"
#include "Text.h"
#include "ObjectBounds.h"
#include "ObjectPose.h"
#include "Skinning.h"
#include "TransformMath.h"
#include "TransformWorkers.h"
#include <vector>
#include "EquipmentVisuals.h"
#include "Entity_DrawAt.h"
#include "BMDDevice.h"
#include "BufferedDraw.h"
#include "RenderInterpolation.h"
#include "RenderInterpolationMath.h"
#include "structs.h"
#include "PlatformHeaders.h"
#include <math.h>
#include <unordered_map>
#include "Entity_Render_3D.h"
#include "ObjectRegistry.h"
#include "Gfx.h"
#include "ContentCatalog.h"
#include "UserSettings.h"
#include "IFileSystem.h"
#include "ClothTypes.h"
#include "HealthBar.h"
#include "Party.h"
#include <cstring>
#include "MuEmu.h"
#include "Camera.h"
#include "Entity_PrepareRender.h"
#include "Entity_Render.h"
#include "Entity_RenderAll_3D.h"
#include "WorldEffects.h"
#include <stdio.h>
#include "MaterialVisuals.h"
#include "RenderSnapshots.h"
#include "EntityTypes.h"
#include "EntityName.h"
#include "ITimer.h"
#include "MapManager.h"
#include "CharacterEffects.h"

// Entity_ActionLegacy.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// Definidas en Physics/Cloth_Simulation.cpp (Cloth_Integrate) y Net/Crypto.cpp (Cloth_Solve).
void __fastcall Cloth_Integrate(int*, float);
int  __cdecl    Cloth_Solve(DWORD *a1);


extern "C" BYTE OffsetInventoryItems[];
extern void __cdecl operator_delete(void* ptr);
extern void MapFileDecrypt(BYTE* buf, int size);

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



// SetAction @ 0x0043E820 — SetAction(object_ptr, action)
// Sets animation action on an OBJECT. Checks action < Models[type].numActions,
// with exceptions for actions 77 and 76. If action changes, saves prior state.
//
// Models base = ModelsBase (already a pointer, no extra indirection).
// Per disasm @ 0x0043e830-0x0043e836:
//   ECX = [0x05828d58]                       ; table base
//   slot offset = type * 47 * 4 = type*0xBC
//   numLimit = *(short*)(ECX + slot_off + 0x26)
// El offset 0x26 en el slot BMD es nBones (no nActions); el original valida
// el action_id contra ese campo igualmente — replicamos sin reinterpretar.
//
// IDA: SetAction (0x0043E820)
void* __cdecl SetAction(OBJECT* entity_ptr, int anim_id)
{
    if (entity_ptr == 0) return NULL;
    if (ModelsBase == 0) return NULL;           // tabla aún no inicializada
    short objType = AsObject(entity_ptr)->Type; // OBJECT.Type
    short numActions = *(short*)(ModelsBase + (int)objType * BMD_STRIDE + 0x26);

    // Allow action if < numActions, or if it's 77 (0x4D) or 76 (0x4C)
    if (anim_id >= numActions && anim_id != 77 && anim_id != 76)
        return NULL;

    BYTE curAction = AsObject(entity_ptr)->CurrentAction; // OBJECT.CurrentAction
    if ((int)(unsigned int)curAction != anim_id) {
        AsObject(entity_ptr)->PriorAction = curAction;             // PriorAction
        AsObject(entity_ptr)->PriorAnimationFrame = AsObject(entity_ptr)->AnimationFrame; // PriorAnimationFrame = AnimationFrame
        AsObject(entity_ptr)->CurrentAction = (BYTE)anim_id;         // CurrentAction
        AsObject(entity_ptr)->AnimationFrame = 0.0f;                 // AnimationFrame = 0
    }
    return (void*)entity_ptr;
}

// Animación de modelos (Calc_RenderObject, BMD_Animation, Skeleton_Transform)
// y algunos helpers sueltos (CIsin, Screen_ToGLx/y).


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
    // itere por normales y v37 += 15000 al final del mesh avance a la base del
    // siguiente mesh ABSOLUTAMENTE. Con un único puntero se acumularía el offset
    // de normales y se desalinearían los slots que BMD_DrawMesh lee en
    // IntensityTransformBuf + meshIdx*15000.
    float* local_68_base = (float*)&IntensityTransformBuf;  // base del mesh actual
    float* local_68      = local_68_base;          // puntero de trabajo
    intptr_t local_74;

    // ── DIAG: log Translate flag + scale + world offset for first N calls ────
    // Restrict to in-game and Lorencia-area entities to avoid log flood.
    static int s_xform_dbg = 0;
    int  diag_this_call = s_xform_dbg;
    bool diagInGame = (SceneFlag == 5);
    if (diagInGame && s_xform_dbg < 200) {
        char b[256];
        float sc = *(float*)&((BMD*)(uintptr_t)(this_))->BodyScale;
        float px = *(float*)&((BMD*)(uintptr_t)(this_))->BodyOrigin[0];
        float py = *(float*)&((BMD*)(uintptr_t)(this_))->BodyOrigin[1];
        float pz = *(float*)&((BMD*)(uintptr_t)(this_))->BodyOrigin[2];
        short nm = *(short*)((char*)this_ + 0x24);
    }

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
    // DESVIACION: agrupar sólo matemática independiente (IDA 0x004404E0).
    // Editor y datos inválidos conservan el recorrido original y sus diagnósticos.
    std::size_t transformCount = 0;
    bool parallelSafe = EditFlag != 2;
    for (int i=0; parallelSafe && i<meshCount; ++i) {
        const char* mesh=(const char*)(uintptr_t)(uintptr_t)((BMD*)(uintptr_t)(this_))->Meshs+i*sizeof(ClothModelMesh);
        const int vc=*(const short*)(mesh+4), nc=*(const short*)(mesh+6);
        if(vc<0 || nc<0) { parallelSafe=false; break; }
        transformCount+=vc+nc;
    }
    // No despertar trabajadores para las numerosas mallas pequeñas del juego.
    const float transformCoefficients[3]={0.8f,0.4f,0.2f};
    bool transformed = parallelSafe && ObjectPose_RestoreGeometry(this_,(const float*)(uintptr_t)param_1,
        EntityLodScale,param_5,local_54+6,transformCoefficients,(float*)&BoneVertBufBase,
        (float*)&TransformedNormalBuf,(float*)&IntensityTransformBuf);
    if (!transformed && parallelSafe && transformCount >= 4096) {
        static std::vector<TransformMath::Mesh> transformMeshes;
        transformMeshes.clear();
        for(int i=0;i<meshCount;++i) {
            const char* mesh=(const char*)(uintptr_t)(uintptr_t)((BMD*)(uintptr_t)(this_))->Meshs+i*sizeof(ClothModelMesh);
            const int vc=*(const short*)(mesh+4), nc=*(const short*)(mesh+6);
            const auto* vp=(const unsigned char*)(uintptr_t)(intptr_t)((ClothModelMesh*)(uintptr_t)mesh)->Vertices;
            const auto* np=(const unsigned char*)(uintptr_t)(intptr_t)((ClothModelMesh*)(uintptr_t)mesh)->Normals;
            // Si se superponen slots de salida, conservar el orden secuencial.
            if((uintptr_t)vp<0x10000u || (uintptr_t)np<0x10000u ||
               vc>15000 || nc>15000) { parallelSafe=false; break; }
            transformMeshes.push_back({vp,np,(float*)((char*)&BoneVertBufBase+i*180000),
                (float*)((char*)&TransformedNormalBuf+i*180000),(float*)&IntensityTransformBuf+i*15000,
                (std::size_t)vc,(std::size_t)nc});
        }
        const int nBones=*(const short*)((char*)this_+0x22);
        for (const auto& mesh : transformMeshes) {
            for(std::size_t i=0;i<mesh.vertexCount;++i) {
                const int bone=*(const short*)(mesh.vertices+i*16);
                if(bone<0 || bone>=200 || (nBones>0 && bone>=nBones)) parallelSafe=false;
            }
            for(std::size_t i=0;i<mesh.normalCount;++i) {
                const int bone=*(const short*)(mesh.normals+i*20);
                if(bone<0 || bone>=200 || (nBones>0 && bone>=nBones)) parallelSafe=false;
            }
        }
        if(parallelSafe) {
            TransformMath::Batch batch{transformMeshes.data(),transformMeshes.size(),
                (const float*)(uintptr_t)param_1,EntityLodScale,*(float*)&((BMD*)(uintptr_t)(this_))->BodyScale,
                {*(float*)&((BMD*)(uintptr_t)(this_))->BodyOrigin[0],*(float*)&((BMD*)(uintptr_t)(this_))->BodyOrigin[1],*(float*)&((BMD*)(uintptr_t)(this_))->BodyOrigin[2]},
                {local_54[6],local_54[7],local_54[8]},
                {0.8f,0.4f,0.2f},
                EntityLodScale==1.0f,param_5!='\0',*(char*)&((BMD*)(uintptr_t)(this_))->LightEnable!='\0'};
            auto& workers=TransformWorkers::SharedTeam();
            workers.Run(transformCount,&batch,TransformMath::Run);
            transformed=true;
        }
    }
    if (!transformed)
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
                local_6c += sizeof(ClothModelMesh);
                local_68_base += 15000;
                local_64 += 180000;
                continue;
            }
        }
        local_74 = -(reinterpret_cast<intptr_t>(&BoneVertBufBase) + local_64);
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
        // ── DIAG: dump first transformed vertex of mesh 0 on first call ──
        if (diagInGame && diag_this_call < 200 && local_58 == 0 && vertCount > 0) {
            float* pfFirst = (float*)((char*)&BoneVertOutBase + 0);
        }
        local_6c += sizeof(ClothModelMesh);
        // Avanzar la BASE del mesh 15000 floats (60000 bytes)
        // ABSOLUTAMENTE — equivale a `v37 += 15000` en IDA line 206.
        local_68_base += 15000;
        local_64 += 180000;
    }
    // DESVIACION: capturar huesos/atributos de esta pose antes de que otro
    // objeto reutilice los scratch CPU. No retirar los consumidores lógicos.
    static std::vector<Skinning::Source> skinSources;
    skinSources.clear();
    for(int i=0;i<meshCount;++i) {
        const char* mesh=(const char*)(uintptr_t)(uintptr_t)((BMD*)(uintptr_t)(this_))->Meshs+i*sizeof(ClothModelMesh);
        const int vc=*(const short*)(mesh+4),nc=*(const short*)(mesh+6);
        const auto* vp=(const unsigned char*)(uintptr_t)(intptr_t)((ClothModelMesh*)(uintptr_t)mesh)->Vertices;
        const auto* np=(const unsigned char*)(uintptr_t)(intptr_t)((ClothModelMesh*)(uintptr_t)mesh)->Normals;
        if((uintptr_t)vp<0x10000u || (uintptr_t)np<0x10000u || vc<=0 || vc>20000 || nc<0 || nc>20000) continue;
        skinSources.push_back({mesh,vp,np,(const float*)((const char*)&BoneVertBufBase+i*180000),
            (const float*)&IntensityTransformBuf+i*15000,vc,nc});
    }
    const float zero[3]{},coefficients[3]{0.8f,0.4f,0.2f};
    Skinning::Capture(this_,(const float*)(uintptr_t)param_1,(std::min)(200,int(*(short*)((char*)this_+0x22))),
        EntityLodScale,param_5?*(float*)&((BMD*)(uintptr_t)(this_))->BodyScale:1.f,
        param_5?(float*)((char*)this_+0x6c + BMD_FIELD_SHIFT):zero,local_54+6,coefficients,skinSources.data(),skinSources.size());
    if (diagInGame && s_xform_dbg < 200) s_xform_dbg++;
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
// Particle_Spawn — implemented in src/Particle_Spawn.cpp (Particle_Spawn)
// CreateSprite — implemented in src/Particle.cpp (Effect_Spawn, returns int)
// PressKey — implemented in src/Input.cpp
// UIChatLogWindow_AddText — UIChatLogWindow_AddText — implemented above as UIChatLogWindow_AddText
// TestFrustrum2D — implemented in src/Terrain_Utils.cpp
// OpenJPG — implemented in src/Texture.cpp (Texture_Load)
// ═════════════════════════════════════════════════════════════════════════════

// CSimpleModulus crypto (CSimpleModulus_Encode/cd20/cca0/ce30 + helpers) vive en
// src/Crypto.cpp.

// Chat_ValidateInputCommand — implemented in src/Chat.cpp
// GL_DrawTexture — implemented in src/GL_2D.cpp
// RenderSprite_0 — implemented in src/Sprite.cpp (Sprite_DrawTexturedQuad)

// CIsin @ 0x005433b0 — GetTickCount-based time accumulator
// Takes x87 FPU float10 (in_ST0) from the FPU stack, converts to double, passes to
// checkTOS_withFB (store low DWORD) + FUN_005433cd (return via x87). Returns float10.
// Ghidra shows void; real calling convention returns value on x87 stack.
float10 __cdecl CIsin(void) { return 0.0L; }

// ── Screen coordinate converters (@ 0x00511950 / 0x00511980) ─────────────────
float __cdecl Screen_ToGLx(float x) { return x; }
float __cdecl Screen_ToGLy(float y) { return y; }

// ── AttackEffect / UseSkillWarrior ────────────────────────────────────────────

// Entity_BoneEffects.cpp — efectos atados a huesos (Entity_SpawnBoneEffect,
// Entity_SpawnBoneRangeEffect).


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

// IDA Hex-Rays intrinsic shims.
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


// DESVIACION: estos helpers sólo tienen callers en los emisores SIM del personaje.
// Sus sprites se publican en la muestra de presentación.
// Entity_SpawnBoneEffect @ 0x00456590 — Entity_SpawnBoneEffect(entity, effectType, scale, bone, x, flags, yOff)
// Transforms an offset vector through the entity's bone matrix, then spawns a particle
// effect at the resulting world position with a pulsing light color.
void* __cdecl Entity_SpawnBoneEffect(intptr_t entity, int effectType, float scale, int bone, float x, int flags, float yOff)
{
    // offset vector at bone position + x/yOff
    // IDA sub_456590 arma v9[0]=a5, v9[1]=a6, v9[2]=a7 y pasa v9 (desde el indice 0).
    float offset[3];
    offset[0] = x;
    offset[1] = (float)flags;   // param_6 (undefined4 packed as float here)
    offset[2] = yOff;

    float outPos[3];
    void *modelPtr = (void *)(ModelsBase + *(short *)(entity + 2) * BMD_STRIDE);
    float *boneMat = (float *)((intptr_t)((OBJECT*)(uintptr_t)(entity))->BoneMatrices + bone * 0x30);
    BMD_TransformPosition(modelPtr, boneMat, offset, outPos, '\x01');

    // Pulsing light: sin(animTick * period) * amp + base
    float sinVal = (float)fsin((double)WorldTime * (double)ZBobFreq);
    float light[3];
    light[0] = sinVal * 0.3f + 0.7f;
    light[1] = light[0] * 0.6f;
    light[2] = light[0] * 0.4f;

    // IDA sub_456590: CreateSprite(Type, Position, Scale, Light, Owner, 0.0, 0) —
    // el 3er argumento es la ESCALA, no el tipo.
    Equipment_AddSprite((unsigned short)effectType, outPos, scale, light, entity, 0.0f, 0);
    return (void *)entity;
}

// Entity_SpawnBoneRangeEffect @ 0x00456650 — Entity_SpawnBoneRangeEffect(entity, bone1, bone2, scale)
// Spawns beam effects between two bones of the entity, and writes bone2 world pos to entity+0x40.
void* __cdecl Entity_SpawnBoneRangeEffect(intptr_t entity, intptr_t bone1, intptr_t bone2, float scale)
{
    float sinVal = (float)fsin((double)WorldTime * (double)ZBobFreq);
    void *modelPtr = (void *)(ModelsBase + *(short *)(entity + 2) * BMD_STRIDE);

    float light0 = sinVal * 0.3f + 0.8f;
    float light[3] = { light0, light0, light0 };

    // Bone1: offset {5, 0, 0} → spawn at world pos
    float vec1[4] = { 5.0f, 0.0f, 0.0f, 0.0f };
    float outPos1[4];
    BMD_TransformPosition(modelPtr, (float *)(bone1 * 0x30 + (intptr_t)((OBJECT*)(uintptr_t)(entity))->BoneMatrices), vec1, outPos1, '\x01');
    Equipment_AddSprite(0x4d1, outPos1, scale, light, 0, 0.0f, 0);

    // Bone2: offset {-5, 0, 0} → spawn at world pos, write result to entity+0x40
    vec1[0] = -5.0f;
    float outPos2[4];
    BMD_TransformPosition(modelPtr, (float *)(bone2 * 0x30 + (intptr_t)((OBJECT*)(uintptr_t)(entity))->BoneMatrices), vec1, outPos2, '\x01');
    Equipment_AddSprite(0x4d1, outPos2, scale, light, 0, 0.0f, 0);

    *(float *)(entity + 0x40) = outPos2[0];
    *(float *)(entity + 0x44) = outPos2[1];
    *(float *)(entity + 0x48) = outPos2[2];
    return (void *)entity;
}

// Entity_DrawAt.cpp
// Entity_DrawAt @ 0x00505A10  (73 lines, 23 basic blocks)
//
// Renderiza una entidad como sprite en una posición/ángulo dados.
// Llamada por Entity_Render_Sprites para la entidad principal y para los nodos
// de la cadena de trail (tipo 0x35f).
//
// ── SIGNATURA ─────────────────────────────────────────────────────────────────
//
//   void __cdecl RenderPartObject(
//     int   param_1,   // entity ptr
//     int   param_2,   // class code (entity type)
//     uint  param_3,   // slot / extra param (unused here, passed through)
//     float*param_4,   // angle_ptr (terrain slope angle XYZ)
//     float param_5,   // rotation angle (world rot)
//     uint  param_6,   // state flags
//     byte  param_7,   // misc byte
//     char  param_8,   // bone select flag: '\0' → use entity's own bone ptr, else use BoneScratchRoot
//     byte  param_9,   // extra byte → this[+0x99]
//     char  param_10,  // passed to Skeleton_Transform and Entity_RenderSlotWith
//     int   param_11,  // scale mode: 0=1.0, 1=shadow, 2=0.8, 3=1.4
//     uint  param_12   // extra uint → RenderPartObjectEffect
//   )
//
// ── GUARD ─────────────────────────────────────────────────────────────────────
//
//   if (param_5 <= 0.01f) return   // cull: rot <= tile_scale → too small/far, skip
//
// ── CLASS REMAP ───────────────────────────────────────────────────────────────
//
//   if param_2 == 0x35c:
//     sub = (param_6 >> 3) & 0xf
//     if sub == 0: param_2 = 0x3b3
//     if sub == 2: param_2 = 0x3b4
//   this = ModelsBase + param_2 * 0xbc   → sprite model entry
//
// ── COPIA DE ESTADO DESDE ENTIDAD ────────────────────────────────────────────
//
//   this[+0x99] = param_9
//   this[+0x68] = entity[+0x0c]      (animation frame float)
//   this[+0x45] = entity[+0xe4]      (byte misc A)
//   this[+0x44] = entity[+0xdc]      (byte misc B)
//   this[+0x6c] = entity[+0x10]      (world X)
//   this[+0x70] = entity[+0x14]      (world Y)
//   this[+0x74] = entity[+0x18]      (world Z)
//   EntityLodScaleBits = 1.0f              (global scale = 1.0 por defecto)
//
// ── SCALE POR PARAM_11 ────────────────────────────────────────────────────────
//
//   param_11 == 3 → EntityLodScaleBits = 1.4f  (agrandado)
//   param_11 == 2 → EntityLodScaleBits = 1.2f  (ligeramente agrandado)
//   param_11 == 1 → shadow pass:
//     if entity[+0x84] == '\x04':
//       this[+0x48] = 0.02f, this[+0x4c] = 0.1f   (shadow color dark)
//     else:
//       this[+0x48] = 0.1f,  this[+0x4c] = 0.025f  (shadow color medium)
//     this[+0x50] = 0
//     Entity_RenderSlotWith(this, entity, 0x40, param_10, 0.8f)  → Sprite_DrawShadow(model, e, 64, ...)
//     (segundo pass con colores invertidos)
//
// ── SETUP ANIMACIÓN ──────────────────────────────────────────────────────────
//
//   Entity_GetLightScale(entity, this)   → Sprite_SetupAnim(entity, model)
//                                  Copia datos de animación desde entidad al modelo
//
// ── BONE POINTER ──────────────────────────────────────────────────────────────
//
//   if param_8 == '\0': puVar2 = *(undefined**)(entity + 0x114)  (hueso propio)
//   else:               puVar2 = &BoneScratchRoot                   (hueso raíz global)
//
// ── DRAW CALL ─────────────────────────────────────────────────────────────────
//
//   Skeleton_Transform(this, puVar2, entity+0x118, entity+0x124, entity+0x130, param_10)
//     → Sprite_DrawBone(model, bone, anim_A, anim_B, anim_C, blend_factor)
//
//   RenderPartObjectEffect(entity, class, angle_ptr, rot, state_flags, misc_byte, scale_mode, extra)
//     → Entity_DrawSprite(entity, class, angle, rot, flags, byte, mode, extra)
//     Función final que hace los calls OpenGL reales (glVertex, glTexCoord, etc.)
//
// ── FUNCIÓN CROSS-REFERENCE ───────────────────────────────────────────────────
//
//   ModelsBase  → sprite model table (stride 0xbc por clase)
//   0.01f  → g_TileScale (culling threshold)
//   EntityLodScaleBits  → global sprite scale factor
//   Entity_GetLightScale  → Sprite_SetupAnim(entity, model)
//   Entity_RenderSlotWith  → Sprite_DrawShadow(model, entity, param, blend, alpha)
//   Skeleton_Transform  → Sprite_DrawBone(model, bone, anim[3], blend)
//   RenderPartObjectEffect  → Entity_DrawSprite(entity, class, angle_ptr, rot, flags, byte, mode, extra)
//   BoneScratchRoot  → root bone data (pose matrix, usado como fallback)


// Entity_DrawAt @ 0x00505A10 (73 lines)
// Sets up model state (pos, scale, flags) and draws entity sprite + shadow.
// param_11: LOD level (0=normal, 1=shadow, 2=mid, 3=far)
void __cdecl Entity_DrawAt(intptr_t param_1, int param_2, undefined4 param_3, float *param_4,
                           float param_5, uint param_6, byte param_7, char param_8,
                           undefined1 param_9, char param_10, int param_11, uint param_12)
{
    void      *pModel;
    uint       uVar1;
    undefined *puVar2;

    if (0.01f >= param_5)   // cull: scale too small
        return;

    // Resolve sub-class for DarkKnight (0x35c → 0x3b3/0x3b4)
    if (param_2 == 0x35c) {
        uVar1 = (int)param_6 >> 3 & 0xf;
        if      (uVar1 == 0) param_2 = 0x3b3;
        else if (uVar1 == 2) param_2 = 0x3b4;
    }

    pModel = (void *)(ModelsBase + param_2 * BMD_STRIDE);

    // Copy entity fields into model block
    *(undefined1 *)&((BMD*)(uintptr_t)(pModel))->HideSkin = param_9;
    *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyScale = *(undefined4 *)(param_1 + 0xc);    // scale
    *(undefined1 *)&((BMD*)(uintptr_t)(pModel))->ContrastEnable = *(undefined1 *)(param_1 + 0xe4);   // flag A
    *(undefined1 *)&((BMD*)(uintptr_t)(pModel))->LightEnable = *(undefined1 *)(param_1 + 0xdc);   // flag B
    *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyOrigin[0] = *(undefined4 *)(param_1 + 0x10);   // world X
    *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyOrigin[1] = *(undefined4 *)(param_1 + 0x14);   // world Y
    *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyOrigin[2] = *(undefined4 *)(param_1 + 0x18);   // world Z

    // LOD transparency scale
    // NOTE: EntityLodScale is typed `float` in globals.cpp. Writing the raw
    // bit pattern as integer (0x3f800000) causes an int→float conversion,
    // which stored 1065353216.0f instead of 1.0f → vertex positions
    // scaled by ~1e9. Use float literals directly.
    EntityLodScale = 1.0f;
    if      (param_11 == 3) EntityLodScale = 1.4f;
    else if (param_11 == 2) EntityLodScale = 1.2f;
    else if (param_11 == 1) {
        // Shadow draw: two-pass with different alpha
        if (*(char *)(param_1 + 0x84) == '\x04') {
            *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[0] = 0x3ca3d70a;  // 0.02
            *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[1] = 0x3dcccccd;  // 0.1
        } else {
            *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[0] = 0x3dcccccd;  // 0.1
            *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[1] = 0x3cf5c28f;  // 0.03
        }
        *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[2] = 0;
        Entity_RenderSlotWith(pModel, (void*)param_1, 0x40, param_10, 0x3f99999a);  // Sprite_DrawShadow pass 1

        if (*(char *)(param_1 + 0x84) == '\x04') {
            *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[0] = 0x3e23d70a;  // 0.16
            *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[1] = 0x3f333333;  // 0.7
        } else {
            *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[0] = 0x3f333333;  // 0.7
            *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[1] = 0x3e4ccccd;  // 0.2
        }
        *(undefined4 *)&((BMD*)(uintptr_t)(pModel))->BodyLight[2] = 0;
        Entity_RenderSlotWith(pModel, (void*)param_1, 0x40, param_10, 0x3f8a3d71);  // Sprite_DrawShadow pass 2
    }

    Entity_GetLightScale(param_1, reinterpret_cast<uintptr_t>(pModel));   // Sprite_SetupAnim

    // Bone selection: param_8 = use entity's bone ptr or fallback to root
    if (param_8 == '\0')
        puVar2 = *(undefined **)&((OBJECT*)(uintptr_t)(param_1))->BoneMatrices;
    else
        puVar2 = (undefined*)&BoneScratchRoot;

    Skeleton_Transform(pModel, reinterpret_cast<float*>(puVar2),
                 (float *)(param_1 + EntityOffset(0x118)),
                 (float *)(param_1 + EntityOffset(0x124)),
                 (float *)(param_1 + EntityOffset(0x130)),
                 param_10);   // Sprite_DrawBone(model, bone, anim[3], blend)

    RenderPartObjectEffect(param_1, param_2, param_4, param_5, param_6,
                 param_7, param_11, param_12);   // Entity_DrawSprite
}

// Entity_DrawByType.cpp — Draw_RenderObject @ 0x004fae00
// Dispatches entity render based on entity type (*(short*)(param_1+2)).
//
// param_1 = entity data pointer (stride 0x394, entity array at CharactersClient)
// param_2 = second entity pointer (unused in most cases)
// param_3 = extra param (used in type 0x14a HashTable block)
// param_4 = flag byte (player-focused override for some types)
//
// Render model context:
//   this = (void*)(ModelsBase + entity_type * 0xbc)
//   this+0x48/4c/50 = tint RGB floats
//   this+0x88       = render layer mask
//
// Entity fields used:
//   param_1+0x02  = entity_type (short)
//   param_1+0x04  = unk_04 (int)
//   param_1+0x58  = facing/anim_id (float/int) — -2 = invisible guard
//   param_1+0x68  = world_x
//   param_1+0x6c  = world_y
//   param_1+0x70  = world_z
//   param_1+0x74  = render_mode byte
//   param_1+0x78  = entity_flags (uint) — bit0=player flag, bit1=PvP
//   param_1+0x7c  = unk_7c byte
//   param_1+0x84  = alive state
//   param_1+0x8b  = flash counter (10=full red, >0=fading)
//   param_1+0x105 = anim_state (byte) — 6=death trigger
//   param_1+0x168 = scale float
//   param_1+0x17c = base level (int)
//   param_1+100   = height_int
//
// ── Anti-tamper note ──────────────────────────────────────────────────────────
// Type 0x14a contains an ~300-line HashTable encode/decode block operating on
// MoveSceneFrame (a local slot key). This is anti-tamper obfuscation,
// not game logic. The post-hash render logic IS implemented.



// fsin is an x87 FPU intrinsic declared in math.h — no separate extern needed

// ─────────────────────────────────────────────────────────────────────────────

// ─────────────────────────────────────────────────────────────────────────────
// Silueta de Molt — clase de vtable off_552588 (IDA sub_40A660).
//
// Vtable: [0] 0x40A6C0 dtor, [1] 0x40A6F0 armar, [2] 0x40A830 liberar.  Layout
// (0x20 bytes): +0 vtable, +4 short, +8 buffer, +12..+20 direccion de la luz,
// +24 cantidad de aristas, +28 aristas (10 bytes c/u: v0, v1, malla, uv0, uv1).
//
// Desviacion: el binario hace `operator_new(0x20)` en CADA frame y nunca libera
// el objeto (el metodo [2] solo libera sus buffers), y llama a los metodos por
// la vtable.  Aca el objeto vive en el stack y los metodos se llaman directo:
// mismo resultado, sin la fuga (la vtable nunca se instala: WidgetB_CtorFull
// la saltea).
// ─────────────────────────────────────────────────────────────────────────────
struct MoltSilhouette {
    void          *vtable;
    short          f4;
    void          *buf8;
    float          dir[3];     // +12
    int            count;      // +24
    unsigned char *edges;      // +28
};

extern void __cdecl Obj_DrawEdge(void *obj, float *p1, float *p2);   // sub_40A8F0

// IDA sub_40A110 (0x40A110): agrega la arista `edge` del triangulo `triIdx` si
// es de borde (sin vecino, o el vecino no mira a la luz).
static void MoltSilhouette_AddEdge(MoltSilhouette *s, short a, short b, short mesh,
                                   int triIdx, int edge, unsigned char *tris)
{
    unsigned char *tri = tris + 36 * triIdx;
    const short adj = *(short *)(tri + 2 * edge + 26);
    if (adj != -1 && tris[36 * adj + 34] != 0) return;
    unsigned char *out = s->edges + 10 * s->count;
    *(short *)(out + 0) = a;
    *(short *)(out + 2) = b;
    *(short *)(out + 4) = mesh;
    *(short *)(out + 6) = *(short *)(tri + 2 * edge + 10);
    *(short *)(out + 8) = *(short *)(tri + 2 * ((edge + 1) % 3) + 10);
    s->count++;
}

// IDA sub_40A1C0 (0x40A1C0): marca cada triangulo segun mire o no a la luz
// (byte +34) y junta las aristas de silueta de los que miran.
static void MoltSilhouette_BuildMesh(MoltSilhouette *s, short mesh, unsigned char *verts,
                                     short numTri, unsigned char *tris)
{
    const int base = 15000 * mesh;
    for (int i = 0; i < numTri; ++i) {
        unsigned char *tri = tris + 36 * i;
        float normal[3] = { 0.0f, 0.0f, 0.0f };
        FaceNormalize((float *)(verts + 12 * (base + *(short *)(tri + 2))),
                      (float *)(verts + 12 * (base + *(short *)(tri + 4))),
                      (float *)(verts + 12 * (base + *(short *)(tri + 6))), normal);
        tri[34] = (normal[2] * s->dir[2] + normal[1] * s->dir[1] + normal[0] * s->dir[0] <= 0.0f);
    }
    for (int i = 0; i < numTri; ++i) {
        unsigned char *tri = tris + 36 * i;
        if (!tri[34]) continue;
        MoltSilhouette_AddEdge(s, *(short *)(tri + 2), *(short *)(tri + 4), mesh, i, 0, tris);
        MoltSilhouette_AddEdge(s, *(short *)(tri + 4), *(short *)(tri + 6), mesh, i, 1, tris);
        MoltSilhouette_AddEdge(s, *(short *)(tri + 6), *(short *)(tri + 2), mesh, i, 2, tris);
    }
}

// IDA sub_40A6F0 (0x40A6F0), con a5 = 1.  La "luz" es la direccion camara ->
// heroe; solo se procesa la malla 1.
static void MoltSilhouette_Build(MoltSilhouette *s, unsigned char *verts,
                                 unsigned char *model, unsigned char *o)
{
    unsigned char *hero = (unsigned char *)Hero;
    s->dir[0] = *(float *)(hero + 16) - CameraPositionX;   // CameraPosition
    s->dir[1] = *(float *)(hero + 20) - CameraPositionY;
    s->dir[2] = *(float *)(hero + 24) - CameraPositionZ;
    Vec3_Normalize(s->dir);
    if (!(*(float *)&((OBJECT*)(uintptr_t)(o))->Alpha >= 0.0099999998f)) return;
    const short hidden = *(short *)(o + 88);
    const short blend  = *(short *)(o + 100);
    if (hidden == -2 || blend == -2) return;

    unsigned char *meshes = *(unsigned char **)&((BMD*)(uintptr_t)(model))->Meshs;
    const short texIdx = *(short *)(*(unsigned char **)&((BMD*)(uintptr_t)(model))->IndexTexture + 2);
    const bool  alphaTex = (Bitmaps[texIdx].Components == 4);
    int numTri = 0;
    if (hidden != 1 && blend != 1 && !alphaTex)
        numTri = *(short *)(meshes + 50);
    s->count = 0;
    s->edges = (unsigned char *)operator new(30 * numTri);
    if (hidden != 1 && blend != 1 && !alphaTex)
        MoltSilhouette_BuildMesh(s, 1, verts, *(short *)(meshes + 50),
                                 *(unsigned char **)(meshes + 68));
}

namespace pc_m4_1 {
struct MoltEdgeSample { float p1[3], p2[3], jitter; short first,second,mesh; };
struct MoltSample {
    float direction[3];
    std::uint64_t generation;
    bool registered;
    std::vector<MoltEdgeSample> edges;
    std::unordered_map<std::uint64_t,size_t> edgeIndex;
};
std::unordered_map<const void *, MoltSample> moltSamples, previousMoltSamples;
std::uint64_t MoltEdgeKey(const MoltEdgeSample &edge) {
    return (std::uint64_t)(unsigned short)edge.first | ((std::uint64_t)(unsigned short)edge.second<<16) |
        ((std::uint64_t)(unsigned short)edge.mesh<<32);
}
int moltScene=-1, moltWorld=-1;
}
using namespace pc_m4_1;
void MoltSilhouette_BeginStep() {
    previousMoltSamples.swap(moltSamples);
    if (moltScene!=SceneFlag || moltWorld!=gMapManager.GetCurrentMap()) previousMoltSamples.clear();
    moltSamples.clear();
    moltScene=SceneFlag; moltWorld=gMapManager.GetCurrentMap();
}
void MoltSilhouette_Invalidate(const void *entity) { moltSamples.erase(entity); previousMoltSamples.erase(entity); }
// DESVIACION: geometría y una muestra de azar por arista desde la pose SIM.
// No se consume azar ni se modifican marcas de triángulos en los draws extra.
void MoltSilhouette_Tick(OBJECT* entity, void *model, float *bones, char translate) {
    OBJECT &o=*AsObject(entity);
    if (!o.Live || o.Type!=319 || o.Alpha<0.01f || o.RenderType==0x80 ||
        (EditFlag==0 && o.HiddenMesh==-2)) return;
    float bounds[15];
    const float lod=EntityLodScale;
    EntityLodScale=1.0f;
    Skeleton_Transform(model, bones, o.BoundingBoxMin, o.BoundingBoxMax, bounds, translate);
    EntityLodScale=lod;
    MoltSilhouette silhouette={};
    auto *vertices=(unsigned char *)&BoneVertBufBase;
    MoltSilhouette_Build(&silhouette, vertices, (unsigned char *)model, (unsigned char *)entity);
    MoltSample &sample=moltSamples[(void *)entity];
    sample.edges.clear(); sample.edgeIndex.clear();
    sample.registered=SceneObjects::Contains((void *)entity);
    sample.generation=SceneObjects::Generation((void *)entity);
    memcpy(sample.direction, silhouette.dir, sizeof(sample.direction));
    for (int i=0; i<silhouette.count; ++i) {
        const short *edge=(const short *)(silhouette.edges+10*i);
        const int base=15000*edge[2];
        MoltEdgeSample value; value.first=edge[0]; value.second=edge[1]; value.mesh=edge[2];
        memcpy(value.p1, vertices+12*(base+edge[0]), sizeof(value.p1));
        memcpy(value.p2, vertices+12*(base+edge[1]), sizeof(value.p2));
        value.jitter=(float)((double)(rand()%100)*0.0099999998);
        sample.edgeIndex.emplace(MoltEdgeKey(value),sample.edges.size());
        sample.edges.push_back(value);
    }
    operator delete(silhouette.edges);
    if (silhouette.buf8) operator delete(silhouette.buf8);
}
static void MoltSilhouette_Render(unsigned char *, unsigned char *o) {
    if (moltScene!=SceneFlag || moltWorld!=gMapManager.GetCurrentMap()) return;
    const auto found=moltSamples.find(o);
    if (found==moltSamples.end()) return;
    MoltSample &sample=found->second;
    if (sample.registered && (!SceneObjects::Contains(o) ||
        SceneObjects::Generation(o)!=sample.generation)) return;
    MoltSilhouette silhouette={};
    memcpy(silhouette.dir, sample.direction, sizeof(silhouette.dir));
    extern void MoltSilhouette_DrawEdge(void *, float *, float *, float);
    const auto previous=previousMoltSamples.find(o);
    const bool continuous=RenderInterpolation_OwnerContinuous(o) && previous!=previousMoltSamples.end() &&
        previous->second.generation==sample.generation && previous->second.registered==sample.registered;
    for (const MoltEdgeSample &edge:sample.edges) {
        float p1[3],p2[3]; memcpy(p1,edge.p1,sizeof(p1)); memcpy(p2,edge.p2,sizeof(p2));
        if (continuous) {
            const auto found=previous->second.edgeIndex.find(MoltEdgeKey(edge));
            if (found!=previous->second.edgeIndex.end()) {
                const MoltEdgeSample &old=previous->second.edges[found->second];
                for (int axis=0;axis<3;++axis) {
                    p1[axis]=RenderBlend(old.p1[axis],edge.p1[axis],RenderInterpolation_Alpha());
                    p2[axis]=RenderBlend(old.p2[axis],edge.p2[axis],RenderInterpolation_Alpha());
                }
            }
        }
        MoltSilhouette_DrawEdge(&silhouette,p1,p2,edge.jitter);
    }
}

void __cdecl Draw_RenderObject(void *param_1_v, int param_2, int param_3, char param_4)
{
    unsigned char *param_1 = (unsigned char *)param_1_v;
    // Model context for this entity type
    void *model = (void *)(ModelsBase + AsObject(param_1)->Type * BMD_STRIDE);


    // Invisible guard — IDA Draw_RenderObject L82:
    //     if ( !EditFlag && *(_DWORD *)(o + 88) == -2 ) return;
    // `+0x58` (88) es HiddenMesh; -2 = objeto entero invisible (marcadores como
    // PoseBox01 / Light01-03). `EditFlag` es EditFlag y vale 0 fuera del
    // editor, así que este return SÍ dispara.
    if (EditFlag == 0 && AsObject(param_1)->HiddenMesh == -2)
        return;

    // ── Tint overrides based on game sub-state / type ──────────────────────────

    // Sub-state 10 (dense rain) + type 0x12d → blue-tinted tint
    if (gMapManager.GetCurrentMap() == 10 && AsObject(param_1)->Type == 0x12d) {
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.02f;          // 0x3ca3d70a R
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.05f;          // 0x3d4ccccd G
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.15f;          // 0x3e19999a B
        goto LAB_render_dispatch;
    }

    // Sub-state 9 (snow) + type 0x120 → icy tint
    if (gMapManager.GetCurrentMap() == 9 && AsObject(param_1)->Type == 0x120) {
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.3f;           // 0x3e99999a G
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;            // 0x3f800000 B
    }

LAB_render_dispatch:
    // param_4 + type 0x129 → pure-blue override
    if (param_4 != '\0' && AsObject(param_1)->Type == 0x129) {
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
    }

    // Render mode 0x80: special full render + return
    if (AsObject(param_1)->RenderType == (unsigned char)0x80) {
        BMD__RenderBody(model, 0x82,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                     0xffffffff);
        return;
    }

    short sType = AsObject(param_1)->Type;

    // ── Type dispatch ──────────────────────────────────────────────────────────

    if (sType == 0x128) {
        // Double-pass: dim orange first, then normal
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.4f;    // 0x3ecccccd R
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.6f;    // 0x3f19999a G
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
        *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 0;
        BMD__RenderBody(model, 2,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                     0x492);
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
        *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 0xff;
        goto LAB_simple_render;
    }

    if (sType == 0x10b)
        goto LAB_simple_render;

    if (gMapManager.GetCurrentMap() == 0) {
        if (sType == 0x69) {
            // IDA 0x004FAE00: Waterspout01 in Lorencia renders 4 explicit mesh
            // passes with mesh indices 0..3 and object fields as the remaining
            // parameters. Our prior decompile treated small integer args as
            // denormal floats, collapsing mesh selection and blend args.
            BMD__BeginRender();
            BMD__RenderMesh(model, 0.0f, 2,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight, 0.0f, 0.0f, 0xffffffff);
            BMD__RenderMesh(model, 1.0f, 2,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight, 0.0f, 0.0f, 0xffffffff);
            BMD__RenderMesh(model, 2.0f, 2,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight, 0.0f, 0.0f, 0xffffffff);
            BMD__RenderMesh(model, 3.0f, 2,
                         AsObject(param_1)->Alpha, 3,
                         AsObject(param_1)->BlendMeshLight, AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  0xffffffff);
            BMDDevice::EndModel();
            return;
        }
    } else if (gMapManager.GetCurrentMap() == 4) {
        // Char-select scene: specific entity types get extra render passes
        if (sType == 0x17 || sType == 0x13 || sType == 0x14 || sType == 3 || sType == 4) {
            sType = AsObject(param_1)->Type;
            if (sType == 0x17) {
                // Normal char-select render
                goto LAB_substate4_done;
            }
            if (sType == 0x13 || sType == 0x14) {
                // Save tint, render with warm overlay, restore
                float savedR = *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0];
                float savedG = *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1];
                float savedB = *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2];
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.2f;   // 0x3e4ccccd
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.1f;   // 0x3dcccccd
                *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 2;
                BMD__RenderBody(model, 2,
                             AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                             AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                             AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                             0x492);
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = savedR;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = savedG;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = savedB;
                *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 0xff;
            } else {
                if (sType != 3 && sType != 4) return;
                // Decoration objects: same warm overlay
                float savedR = *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0];
                float savedG = *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1];
                float savedB = *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2];
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.2f;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.1f;
                *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 1;
                BMD__RenderBody(model, 2,
                             AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                             AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                             AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                             0x492);
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = savedR;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = savedG;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = savedB;
                *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 0xff;
            }
LAB_substate4_done:
            BMD__RenderBody(model, 2,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                         0xffffffff);
            return;
        }
    } else if (gMapManager.GetCurrentMap() == 8) {
        if (sType == 0x51) {
            // Map transition portal
            BMD__BeginRender();
            BMD__RenderMesh(model, 0.0f,  2,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  0xffffffff);
            BMD__RenderMesh(model, 0.0f,  0x44,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  0x492);
            BMDDevice::EndModel();
            return;
        }
    } else if (gMapManager.GetCurrentMap() > 10 && gMapManager.GetCurrentMap() < 0x11) {
        if (sType == 0x1c || sType == 0x1d) {
            // Map-load transition: render + shadow drop
            BMD__BeginRender();
            BMD__RenderBody(model, 2,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                         0xffffffff);
            BMDDevice::EndModel();
            BMDDevice::Select({BMDDevice::Pass::ShadowBlend});
            BufferedDraw::Color4f(0.0f, 0.0f, 0.0f, 1.0f);
            float wx = AsObject(param_1)->Position[0];
            float wy = AsObject(param_1)->Position[1];
            *(float *)&((BMD*)(uintptr_t)(model))->BodyOrigin[2] = RequestTerrainHeight(wx, wy);
            *(float *)&((BMD*)(uintptr_t)(model))->BodyOrigin[0] = wx;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyOrigin[1] = wy;
            AsObject(param_1)->HiddenMesh = 2;
            BMD__RenderBodyShadow(model, AsObject(param_1)->BlendMesh, 2);
            AsObject(param_1)->HiddenMesh = -1;
            return;
        }
    }

    // ── Entity flag tint (PvP/party) ───────────────────────────────────────────
    {
        unsigned char flags = (unsigned char)*(unsigned int *)(param_1 + 0x78);
        if (flags & 1) {
            if (flags & 2) {
                // PvP player: yellow-green
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 1.0f;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.3f;   // 0x3e99999a
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.8f;   // 0x3f4ccccd
            } else {
                // Party player: yellow
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 1.0f;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.3f;
                *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.5f;   // 0x3f000000
            }
        } else if (flags & 2) {
            // PvP non-party: blue-orange
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.3f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.5f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
        }
    }

    // ── Flash / hit-flash counter (param_1+0x8b) ─────────────────────────────
    {
        unsigned char flashCtr = param_1[0x8b];
        if (flashCtr == 10) {
            // Full red flash
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.3f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.3f;
            param_1[0x8b] = flashCtr - 1;
        } else if (flashCtr != 0) {
            // Fading flash
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
            float fade = (float)(10 - (int)flashCtr) * 0.05f + 0.3f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = fade;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = fade;
            param_1[0x8b] = flashCtr - 1;
        }
    }

    // ── Type-specific render dispatch ─────────────────────────────────────────
    sType = AsObject(param_1)->Type;

    // Scale fixup for types 0x131/0x11d/0x140/0x141 at specific scale+x
    if ((sType == 0x131 || sType == 0x11d || sType == 0x140 || sType == 0x141) &&
        *(int *)&AsObject(param_1)->Alpha == 0x3f800000 &&
        *(int *)&AsObject(param_1)->BlendMeshLight  == 0x3d4ccccd) {
        AsObject(param_1)->BlendMeshLight = 1.0f;
    }

    if (sType == 0x138 && AsObject(param_1)->SubType == 1) {
        // Wave-bobbing object (water lily etc.)
        BMD__BeginRender();
        float wave = (float)(fsin((long double)WorldTime * (long double)ZBobFreq)
                     * (long double)0.01f + (long double)1.0f);
        BMD__RenderMesh(model, 0.0f,        0x42,
                     AsObject(param_1)->Alpha, 0, wave,
                     AsObject(param_1)->BlendMeshTexCoordU,  AsObject(param_1)->BlendMeshTexCoordV, 0x56c);
        BMD__RenderMesh(model, 1.4013e-45f, 0x42,
                     AsObject(param_1)->Alpha, 1, wave,
                     AsObject(param_1)->BlendMeshTexCoordU,  AsObject(param_1)->BlendMeshTexCoordV, 0x56b);
        BMD__RenderMesh(model, 2.8026e-45f, 0x42,
                     AsObject(param_1)->Alpha, 1, wave,
                     AsObject(param_1)->BlendMeshTexCoordU,  AsObject(param_1)->BlendMeshTexCoordV, 0xffffffff);
        BMD__RenderMesh(model, 2.8026e-45f, 0x42,
                     AsObject(param_1)->Alpha, 1, wave,
                     AsObject(param_1)->BlendMeshTexCoordU,  AsObject(param_1)->BlendMeshTexCoordV, 0xffffffff);
        BMDDevice::EndModel();
        goto LAB_postprocess;
    }

    if (sType == 0x14c) {
        // Double render (main + overlay at scale 1.0)
        BMD__RenderBody(model, 2,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                     0xffffffff);
        BMD__RenderMesh(model, 2.8026e-45f, 2,
                     AsObject(param_1)->Alpha, 2, 1.0f,
                     AsObject(param_1)->BlendMeshTexCoordU,  AsObject(param_1)->BlendMeshTexCoordV, 0xffffffff);
        goto LAB_postprocess;
    }

    if (sType == 0x13f) {
        // Molt (monstruo 68, modelo 319).  IDA Draw_RenderObject case 319:
        // dibuja la malla 0 y encima las aristas de silueta de la malla 1, con
        // la clase de vtable off_552588 (sub_40A660).  Ver MoltSilhouette_*.
        BMD__BeginRender();
        BMD__RenderMesh(model, 0.0f, 2,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  0xffffffff);
        BMDDevice::EndModel();
        MoltSilhouette_Render((unsigned char *)model, param_1);
        goto LAB_postprocess;
    }

    if (sType == 0x144) {
        if (param_4 != '\0') {
            // Colored dual render
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.1f;   // 0x3dcccccd
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.1f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.1f;
            BMD__RenderBody(model, 2,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  1, 0xffffffff);
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.1f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.1f;
            BMD__RenderMesh(model, 1.4013e-45f, 2,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  0xffffffff);
            goto LAB_postprocess;
        }
        goto LAB_standard_render;
    }

    if (sType == 0x142) {
        // Double-pass with mid tint + optional PvP override
        *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 0;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.4f;   // 0x3ecccccd
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.3f;   // 0x3e99999a
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.5f;   // 0x3f000000
        BMD__RenderBody(model, 2,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                     0x4f6);
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.5f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.5f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.5f;
        *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 0xff;
        if (param_4 != '\0') {
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.1f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 1.0f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.8f;  // 0x3f4ccccd
        }
        goto LAB_standard_render;
    }

    if (sType == 0x143) {
        // Purple-tint render (chest/relic)
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.9f;   // 0x3f666666
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.8f;   // 0x3f4ccccd
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
        BMD__RenderBody(model, 4,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                     0x493);
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
        goto LAB_standard_render;
    }

    if (sType == 0x141) {
        BMD__RenderBody(model, 2,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  1, 0xffffffff);
        BMD__RenderMesh(model, 1.4013e-45f, 0x402,
                     0.5f, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  *(unsigned int *)&AsObject(param_1)->HiddenMesh);
        BMD__RenderMesh(model, 1.4013e-45f, 0x402,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  *(unsigned int *)&AsObject(param_1)->HiddenMesh);
        goto LAB_postprocess;
    }

    if (sType == 0x146) {
        // White then gray dual render
        *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 0;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
        BMD__RenderBody(model, 0x42,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                     0x492);
        *(unsigned char *)&((BMD*)(uintptr_t)(model))->StreamMesh = 0xff;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.6f;    // 0x3f19999a
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.6f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 0.6f;
        goto LAB_standard_render;
    }

    if (sType == 0x10c) {
        // Direct render at facing=0
        BMD__RenderBody(model, 0x402,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  1, 0xffffffff);
        goto LAB_postprocess;
    }

    if (sType == 0x14b) {
        if (AsObject(param_1)->CurrentAction == '\x06') {
            // Death animation trigger
            // El evento de muerte se resuelve con la pose SIM.

            goto LAB_postprocess;
        }
        goto LAB_standard_render;
    }

    if (sType == 0x14a) {
        // ── Estatua de Blood Castle (entidad 330) ────────────────────────────
        // IDA Draw_RenderObject (0x4FAE00) case 330:
        //     if ( o->CurrentAction == 6 ) goto LABEL_137;   // MONSTER01_DIE
        //     <bloque de hash-table que descifra MoveSceneFrame>
        //     if ( MoveSceneFrame - o[380] >= 25 ) { <3 capas>; goto LABEL_146; }
        //     if ( o->CurrentAction == 6 ) { LABEL_137: *(BYTE *)o = 0; }
        //     PlayBuffer(106);
        //     sub_441BE0(o->model, 0, 260);
        //
        // O sea la rama de FRAGMENTOS (mesh 260 + sonido 106) se usa para dos
        // cosas: los primeros 25 frames desde el spawn (la estatua se
        // materializa rompiendose) y la MUERTE, que ademas desactiva la entidad
        // (`*(BYTE *)o = 0`) para que corra un unico frame.
        //
        // `o + 380` lo siembra CreateCharacterPointer con el MoveSceneFrame del
        // spawn. La resta es contra MoveSceneFrame (no contra param_3), y con
        // `CurrentAction == 6` se va a la rama de fragmentos.
        const bool bDead = (AsObject(param_1)->CurrentAction == 6);
        bool bNormalRender = false;

        if (!bDead) {
            const int msf = (int)MoveSceneFrame;              // MoveSceneFrame
            bNormalRender = (msf - AsObject(param_1)->InitialSceneFrame >= 0x19);
        }

        if (bNormalRender) {
            BMD__RenderBody(model, 2,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                         0xffffffff);
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 1.0f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
            BMD__RenderBody(model, 0x44,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                         0x492);
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.3f;
            *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.3f;
            BMD__RenderBody(model, 0x48,
                         AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                         AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                         AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                         0x492);
        }
        goto LAB_postprocess;
    }

    if (sType == 0x104 || sType == 0x105) {
        // Multi-layer entity: base + armor + weapon
        BMD__RenderBody(model, 2,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                     0xffffffff);
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
        BMD__RenderBody(model, 0x44,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                     0x492);
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[2] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[0] = 0.3f;
        *(float *)&((BMD*)(uintptr_t)(model))->BodyLight[1] = 0.3f;
        BMD__RenderBody(model, 0x48,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                     AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                     0x492);
        goto LAB_postprocess;
    }

LAB_standard_render:
    BMD__RenderBody(model, 2,
                 AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                 AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                 AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                 0xffffffff);
    goto LAB_postprocess;

LAB_simple_render:
    BMD__RenderBody(model, 2,
                 AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                 AsObject(param_1)->BlendMeshLight,  AsObject(param_1)->BlendMeshTexCoordU,
                 AsObject(param_1)->BlendMeshTexCoordV,  AsObject(param_1)->HiddenMesh,
                 0xffffffff);

LAB_postprocess:
    // ── Post-render: PvP outline ───────────────────────────────────────────────
    if (((unsigned char)*(unsigned int *)(param_1 + 0x78) & 2) == 2) {
        BMD__RenderBody(model, 2,
                     AsObject(param_1)->Alpha, -2, 1.0f,   // IDA L845: BlendMesh -2
                     AsObject(param_1)->BlendMeshTexCoordU,  AsObject(param_1)->BlendMeshTexCoordV,
                     AsObject(param_1)->HiddenMesh,  0xffffffff);
    }

    // ── Type 0x133: wave-bobbing shadow ───────────────────────────────────────
    if (AsObject(param_1)->Type == 0x133) {
        BMD__BeginRender();
        float wave2 = (float)(fsin((long double)WorldTime * (long double)ZBobFreq)
                      * (long double)0.3f + (long double)HalfScale);
        int texFrame = *(short *)((intptr_t)((BMD*)(uintptr_t)(model))->IndexTexture + 0xc);   // IDA: (std::int16_t) de la malla 0
        BMD__RenderMesh(model, 0.0f, 2,
                     AsObject(param_1)->Alpha, 0, wave2,
                     AsObject(param_1)->BlendMeshTexCoordU, AsObject(param_1)->BlendMeshTexCoordV,
                     texFrame);
        // Modulo-100 periodic shadow offset (based on frame counter)
        int framemod = (int)((long long)WorldTime % 100);
        float modFrac = -(float)(framemod * 0.01f);
        BMD__RenderMesh(model, 4.2039e-45f, 0x44,
                     AsObject(param_1)->Alpha, 3, wave2,
                     AsObject(param_1)->BlendMeshTexCoordU, modFrac, 0xffffffff);
        BMDDevice::EndModel();
    }

    // ── Types 0x178/0x177: extra zero-position render ─────────────────────────
    if (AsObject(param_1)->Type == 0x178 || AsObject(param_1)->Type == 0x177) {
        BMD__RenderMesh(model, 0.0f, 0x42,
                     AsObject(param_1)->Alpha, AsObject(param_1)->BlendMesh,
                     AsObject(param_1)->BlendMeshLight,  0.0f, 0.0f, 0xffffffff);
    }
}

// Entity_DrawSetup.cpp
// IDA: RenderPartObjectEffect (0x00504B50)
//
// Entity_SetColorAndRender — resolves anim-mode, sets model color from light
// array, dispatches to BMD_SetupRenderByType / RenderPartObjectBodyColor / Entity_SetModelColorAlt, applies
// optional "flashing" effect on buffed entities.
//
// Signature (faithful Ghidra port):
//   void __cdecl RenderPartObjectEffect(int param_1, int param_2, float *param_3,
//                              float param_4, uint param_5, byte param_6,
//                              undefined4 param_7, uint param_8)
//
// param_1 — entity pointer
// param_2 — model slot index → this = ModelsBase + param_2 * 0xbc
// param_3 — float[3] light color (R,G,B)
// param_4 — animation frame / scale
// param_5 — raw flags (anim_mode = (param_5 >> 3) & 0xf)
// param_6 — status bits; (param_6 & 0x3f) != 0 → buff flashing
// param_7 — pass-through (unused in default path)
// param_8 — draw flags (bit 0x400 forces anim_mode 0; bit 0x100 passed to subs)
//
// La rama default NO llama BMD__RenderBody: sólo BMD_SetupRenderByType, que
// toma 5 args (this, entity, model_slot, scale, flags).
//
// ── Entity-type switches ───────────────────────────────────────────────────────
// Los tipos especiales (505, 788-790, 831, 833, 834, 865-869, 958, ...) tienen
// su rama propia. Player (0x186) y body-parts (0x390-0x3ac) no coinciden con
// ninguna y caen al default path.
//
// Called from: Entity_DrawAt @ 0x00505A10


void __cdecl RenderPartObjectEffect(intptr_t param_1, int param_2, float *param_3,
                           float param_4, uint param_5, byte param_6,
                           undefined4 param_7, uint param_8)
{
    BYTE   *this_;
    short   sVar3;
    short   effectType;
    byte    bVar4;
    float10 fVar10;
    int     ItemLevelFx;

    // ── Anim-mode extraction (bits 3-6 of param_5) ────────────────────────────
    param_5 = ((int)param_5 >> 3) & 0xf;
    if ((param_8 & 0x400) != 0) {
        param_5 = 0;
    }
    ItemLevelFx = (int)param_5;
    // 0.97.20: un modelo del catálogo usa el brillo por nivel del vanilla que
    // imita (las alas, por ejemplo, no brillan).
    const int fxType = gContentCatalog.LogicModel(param_2);
    if (fxType > 867) {
        switch (fxType) {
        case 868:
        case 952:
        case 953:
            ItemLevelFx = 9;
            break;
        case 870:
        case 873:
        case 874:
        case 947:
        case 948:
        case 956:
            ItemLevelFx = 8;
            break;
        case 951:
        case 954:
        case 955:
        case 958:
            ItemLevelFx = 0;   // IDA LABEL_17
            break;
        case 957:
            ItemLevelFx = ItemLevelFx * 2 - 15;
            break;
        default:
            break;
        }
    }
    else if (fxType >= 865) {
        ItemLevelFx *= 2;
    }
    else if (fxType > 799) {
        switch (fxType) {
        case 800:
        case 801:
        case 802:
        case 803:
            ItemLevelFx = 9;
            break;
        case 819:
        case 860:
        case 861:
        case 862:
        case 864:
            ItemLevelFx = 8;
            break;
        case 826:
            ItemLevelFx = 8;
            break;
        default:
            break;
        }
    }
    else if (fxType == 799) {
        ItemLevelFx = 8;
    }
    else if (fxType > 791) {
        switch (fxType) {
        case 795:
            ItemLevelFx = 0;   // IDA LABEL_17
            break;
        case 796:
        case 797:
        case 798:
            ItemLevelFx = 9;
            break;
        default:
            break;
        }
    }
    else if (fxType == 791) {
        ItemLevelFx = 9;
    }
    else if (fxType > 543) {
        if (fxType >= 784) {
            ItemLevelFx = 0;
        }
    }
    else if (fxType == 543 || fxType == 535) {
        ItemLevelFx = (ItemLevelFx < 1) ? 0 : (ItemLevelFx * 2 + 1);
    }

    // NOTE: el 0.97k (RenderPartObjectEffect @0x504B50) tiene UN SOLO switch de
    // remap de ItemLevelFx (el de arriba) y luego va directo al switch de tipo de
    // entidad (v11 = *(o+2)). Los dos switches extra que había acá (casos
    // MODEL_WING/MODEL_POTION/MODEL_HELPER/MODEL_EVENT de alto índice) provienen de
    // una versión posterior de MU y NO existen en el binario 0.97k. Colisionaban
    // con los tipos de cuerpo desnudo (armor-skin = 919+Class → 920/921/922/925 =
    // MODEL_WING+136/137/138/141) forzando ItemLevelFx=8 → glow fantasma en el
    // pecho de los personajes demo del server-select (sin armadura). Eliminados
    // para ser fieles a IDA.

    this_ = reinterpret_cast<BYTE*>(ModelsBase + param_2 * BMD_STRIDE);
    sVar3 = *(short *)(param_1 + 2);
    effectType = sVar3;

    if (effectType == 505) {
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0.5f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0.5f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 1.5f;
        *(char *)&((BMD*)(uintptr_t)(this_))->StreamMesh = 0;
        BMD__RenderBody(this_, 2, *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha, *(int *)(param_1 + 100),
                     *(float *)(param_1 + 0x68), *(float *)(param_1 + 0x6c),
                     *(float *)(param_1 + 0x70), *(int *)(param_1 + 0x58), 1170);
        *(char *)&((BMD*)(uintptr_t)(this_))->StreamMesh = -1;
    }
    else if (effectType == 831) {
        if (ItemLevelFx == 0) {
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0.0f;
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0.5f;
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 1.0f;
        }
        else if (ItemLevelFx == 1) {
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 1.0f;
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0.2f;
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 0.0f;
        }
        else if (ItemLevelFx == 2) {
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 1.0f;
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0.8f;
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 0.0f;
        }
        else if (ItemLevelFx == 3) {
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0.65f;
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0.8f;
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 0.4f;
        }
        BMD__RenderBody(this_, 8, *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha, *(int *)(param_1 + 100),
                     *(float *)(param_1 + 0x68), *(float *)(param_1 + 0x6c),
                     *(float *)(param_1 + 0x70), *(int *)(param_1 + 0x58), 1171);
        BMD__RenderBody(this_, 0x44, *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha, *(int *)(param_1 + 100),
                     *(float *)(param_1 + 0x68), *(float *)(param_1 + 0x6c),
                     *(float *)(param_1 + 0x70), *(int *)(param_1 + 0x58), 1171);
        return;
    }
    else if (effectType == 958) {
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 1.0f;
        BMD__RenderBody(this_, 2, *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha, *(int *)(param_1 + 100),
                     *(float *)(param_1 + 0x68), *(float *)(param_1 + 0x6c),
                     *(float *)(param_1 + 0x70), -1, -1);
        BMD__RenderBody(this_, 0x44, 0.5f, *(int *)(param_1 + 100),
                     *(float *)(param_1 + 0x68), *(float *)(param_1 + 0x6c),
                     *(float *)(param_1 + 0x70), -1, 1171);
        return;
    }

    // ── Status-flag tints (entity +0x78 bits) ─────────────────────────────────
    else if (effectType == 833) {
        float rotU;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0.9f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0.1f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 0.1f;
        rotU = sinf((float)gMapManager.GetCurrentMap() * 0.0001f);
        *(float *)(param_1 + 0x6c) = rotU;
        *(float *)(param_1 + 0x70) = (float)WorldTime * -0.0005f;
        *(char *)(ModelsBase + effectType * BMD_STRIDE + 0x88 + BMD_FIELD_SHIFT) = 0;
        BMD__RenderBody(this_, 2, *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha, *(int *)(param_1 + 100),
                     *(float *)(param_1 + 0x68), *(float *)(param_1 + 0x6c),
                     *(float *)(param_1 + 0x70), *(int *)(param_1 + 0x58), 1170);
        *(char *)(ModelsBase + effectType * BMD_STRIDE + 0x88 + BMD_FIELD_SHIFT) = -1;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 1.0f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 1.0f;
        BMD__RenderBody(this_, 2, *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha, *(int *)(param_1 + 100),
                     *(float *)(param_1 + 0x68), *(float *)(param_1 + 0x6c),
                     *(float *)(param_1 + 0x70), *(int *)(param_1 + 0x58), -1);
        return;
    }
    else if (effectType == 834) {
        float pulse;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0.8f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0.8f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 0.8f;
        pulse = sinf((float)WorldTime * 0.002f) * 0.3f + 0.7f;
        BMD__RenderBody(this_, 0x42, 1.0f, 0, pulse,
                     *(float *)(param_1 + 0x6c), *(float *)(param_1 + 0x70),
                     *(int *)(param_1 + 0x58), -1);
        return;
    }
    else if (effectType == 865) {
        float wave;
        *(int *)(param_1 + 100) = 1;
        wave = sinf((float)WorldTime * 0.002f) * 10.0f + 15.65f;
        *(float *)(param_1 + 104) = wave;
        *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha = 2.0f;
        *(float *)(param_1 + 0x70) = (float)((long long)WorldTime % 2000) * 0.0005f;
        *(float *)(param_1 + 0xe8) = wave * 0.2f;
        *(float *)(param_1 + 0xec) = wave * 0.2f;
        *(float *)(param_1 + 0xf0) = wave * 0.2f;
    }
    else if (effectType == 866) {
        float zeroPos[3] = { 0.0f, 0.0f, 0.0f };
        float targetPos[3];
        float fxLight[3];
        float lum;
        float scale;
        lum = sinf((float)WorldTime * 0.002f) * 0.35f + 0.65f;
        scale = lum * 0.8f;
        fxLight[0] = lum * 2.0f;
        fxLight[1] = lum * 0.32f;
        fxLight[2] = fxLight[1];
        BMD__TransformPosition(this_, (float (*)[4])&BoneScratchSecA, zeroPos, targetPos, false);
        targetPos[0] += *(float *)(param_1 + 0x10);
        targetPos[1] += *(float *)(param_1 + 0x14);
        targetPos[2] += *(float *)(param_1 + 0x18);
        CreateSprite(1176, targetPos, scale, fxLight, param_1, 0.0f, 0);
        BMD__TransformPosition(this_, (float (*)[4])&BoneScratchSlot060, zeroPos, targetPos, false);
        targetPos[0] += *(float *)(param_1 + 0x10);
        targetPos[1] += *(float *)(param_1 + 0x14);
        targetPos[2] += *(float *)(param_1 + 0x18);
        CreateSprite(1176, targetPos, scale, fxLight, param_1, 0.0f, 0);
    }
    else if (effectType == 867) {
        float zeroPos[3] = { 0.0f, 0.0f, 0.0f };
        float targetPos[3];
        float fxLight[3];
        float lum;
        float scale;
        lum = sinf((float)WorldTime * 0.002f) * 0.35f + 0.65f;
        scale = lum * 0.8f;
        fxLight[0] = lum * 2.0f;
        fxLight[1] = lum * 0.32f;
        fxLight[2] = fxLight[1];
        BMD__TransformPosition(this_, (float (*)[4])&BoneScratchFireB, zeroPos, targetPos, false);
        targetPos[0] += *(float *)(param_1 + 0x10);
        targetPos[1] += *(float *)(param_1 + 0x14);
        targetPos[2] += *(float *)(param_1 + 0x18);
        CreateSprite(1176, targetPos, scale, fxLight, param_1, 0.0f, 0);
        BMD__TransformPosition(this_, (float (*)[4])&BoneScratchFireC, zeroPos, targetPos, false);
        targetPos[0] += *(float *)(param_1 + 0x10);
        targetPos[1] += *(float *)(param_1 + 0x14);
        targetPos[2] += *(float *)(param_1 + 0x18);
        CreateSprite(1176, targetPos, scale, fxLight, param_1, 0.0f, 0);
    }
    else if (effectType == 869) {
        float fxLight[3];
        float lum;
        lum = sinf((float)WorldTime * 0.002f) * 0.25f + 0.75f;
        fxLight[0] = lum;
        fxLight[1] = lum * 0.5f;
        fxLight[2] = 0.0f;
        CreateSprite(1176, (float *)(param_1 + 0x10), 2.5f, fxLight, param_1, 0.0f, 0);
    }
    else if (effectType == 789) {
        *(float *)(param_1 + 104) = (sinf((float)WorldTime * 0.001f) + 1.0f) * 0.25f;
    }
    else if (effectType == 788) {
        *(float *)(param_1 + 104) = sinf((float)WorldTime * 0.001f) + 1.1f;
    }
    // IDA RenderPartObjectEffect 0x504B50: after the type-specific effects,
    // o+140 chooses a projected shadow, not another opaque body pass.
    // RenderCharacter already drew the body through Entity_PrepareRender.
    if (*(BYTE *)(param_1 + 140) != 0) {
        if (gMapManager.GetCurrentMap() == 7) {
            EnableAlphaTest(true);
            Gfx::Color4f(0.0f, 0.0f, 0.0f, 0.2f);
        } else {
            GL_ResetState();
            Gfx::Color3f(0.0f, 0.0f, 0.0f);
        }
        if (gMapManager.GetCurrentMap() != 10)
            BMD__RenderBodyShadow(this_, *(int *)(param_1 + 100), *(int *)(param_1 + 88));
        return;
    }

    bVar4 = (byte)*(uint *)(param_1 + 0x78);
    if ((*(uint *)(param_1 + 0x78) & 1) == 1) {
        // bit 0 set → poisoned/slowed color (green-tinted)
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0.3f;   // 0x3e99999a
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 1.0f;   // 0x3f800000
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = ((bVar4 & 2) == 2) ? 1.0f : 0.5f;
    }
    else if ((bVar4 & 2) == 2) {
        // bit 1 set → frozen color (blue-tinted)
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0.3f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0.5f;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 1.0f;
    }
    else {
        // ── +N item-level glow (IDA RenderPartObjectEffect L415-510) ───────────
        // El glow visible de +9/+11 viene de un DOBLE render vía
        // RenderPartObjectBodyColor con flags 0x44 + 0x48.
        //
        // ItemLevelFx ya es el ItemLevel: al principio se hizo
        // `param_5 = ((int)param_5 >> 3) & 0xf;` — no volver a shiftear.
        // DESVIACION (antilag propio): sin el brillo de los +N.
        uint ItemLevel = gUserSettings.GetAntilag(ANTILAG_GLOW) ? 0u : (uint)ItemLevelFx;

        bool didExtraRender = false;
        if (ItemLevel > 2 && effectType != 863) {
            if (ItemLevel < 5) {
                // +3, +4 — mezcla con factor 0.6f ≈ 0.4
                // Los 3 floats: (X, X*0.4, X*0.4) donde X = LoginBgAnimValue (anim brightness)
                float baseB = LoginBgAnimValue;
                float mixR  = baseB;
                float mixG  = baseB * 0.60000002f;
                float mixB  = mixG;
                // Component-wise multiply: model.color[i] = mix[i] * light[i]
                *(float*)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = mixR * param_3[0];
                *(float*)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = mixG * param_3[1];
                *(float*)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = mixB * param_3[2];
                BMD_SetupRenderByType(this_, param_1, param_2, param_4, param_8);
                didExtraRender = true;
            }
            else if (ItemLevel < 7) {
                // +5, +6 — mezcla diferente
                float baseB = LoginBgAnimValue;
                float mixR  = baseB * 0.5f;
                float mixG  = baseB * 0.69999999f;
                float mixB  = baseB;
                *(float*)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = mixR * param_3[0];
                *(float*)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = mixG * param_3[1];
                *(float*)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = mixB * param_3[2];
                BMD_SetupRenderByType(this_, param_1, param_2, param_4, param_8);
                didExtraRender = true;
            }
            else if (ItemLevel < 8) {
                // +7 — tint * 0.4 + 1 extra body color render
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = param_3[0] * 0.80000001f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = param_3[1] * 0.80000001f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = param_3[2] * 0.80000001f;
                BMD_SetupRenderByType(this_, param_1, param_2, param_4, param_8);
                RenderPartObjectBodyColor(this_, param_1, param_2, param_4, 0x44, 1.0f, 0xffffffff);
                didExtraRender = true;
            }
            else if (ItemLevel == 8) {
                // +8 — same as +7 (caída por else)
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = param_3[0] * 0.80000001f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = param_3[1] * 0.80000001f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = param_3[2] * 0.80000001f;
                BMD_SetupRenderByType(this_, param_1, param_2, param_4, param_8);
                RenderPartObjectBodyColor(this_, param_1, param_2, param_4, 0x44, 1.0f, 0xffffffff);
                didExtraRender = true;
            }
            else if (ItemLevel < 10) {
                // +9 — tint * 0.9 + DOUBLE body color render (0x44 y 0x48)
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = param_3[0] * 0.89999998f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = param_3[1] * 0.89999998f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = param_3[2] * 0.89999998f;
                BMD_SetupRenderByType(this_, param_1, param_2, param_4, param_8);
                uint extraFlag = param_8 & 0x100u;
                RenderPartObjectBodyColor(this_, param_1, param_2, param_4, extraFlag | 0x44, 1.0f, 0xffffffff);
                RenderPartObjectBodyColor(this_, param_1, param_2, param_4, extraFlag | 0x48, 1.0f, 0xffffffff);
                didExtraRender = true;
            }
            else if (ItemLevel < 11) {
                // +10 — same pattern
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = param_3[0] * 0.89999998f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = param_3[1] * 0.89999998f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = param_3[2] * 0.89999998f;
                BMD_SetupRenderByType(this_, param_1, param_2, param_4, param_8);
                uint extraFlag = param_8 & 0x100u;
                RenderPartObjectBodyColor(this_, param_1, param_2, param_4, extraFlag | 0x44, 1.0f, 0xffffffff);
                RenderPartObjectBodyColor(this_, param_1, param_2, param_4, extraFlag | 0x48, 1.0f, 0xffffffff);
                didExtraRender = true;
            }
            else if (ItemLevel < 12) {
                // +11 — además Entity_SetModelColorAlt con flag 0x240 (extra mesh)
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = param_3[0] * 0.89999998f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = param_3[1] * 0.89999998f;
                *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = param_3[2] * 0.89999998f;
                BMD_SetupRenderByType(this_, param_1, param_2, param_4, param_8);
                uint extraFlag = param_8 & 0x100u;
                Entity_SetModelColorAlt(this_, param_1, param_2, param_4, extraFlag | 0x240, 1.0f, 0xffffffff);
                RenderPartObjectBodyColor(this_, param_1, param_2, param_4, extraFlag | 0x48, 1.0f, 0xffffffff);
                RenderPartObjectBodyColor(this_, param_1, param_2, param_4, extraFlag | 0x44, 1.0f, 0xffffffff);
                didExtraRender = true;
            }
        }

        if (!didExtraRender) {
            // ── Normal path (level 0-2): copy light directly ────────────────
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = param_3[0];
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = param_3[1];
            *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = param_3[2];
            BMD_SetupRenderByType(this_, param_1, param_2, param_4, param_8);
        }
        // skip the unconditional BMD_SetupRenderByType below (we already called it)
        goto LAB_after_render;
    }

    // ── Main dispatch: setup + render ────────────────────────────────────────
    // Ghidra/IDA: BMD_SetupRenderByType(this, entity, model_type, alpha, draw_flags)
    BMD_SetupRenderByType(this_, param_1, param_2, param_4, param_8);
LAB_after_render: ;

    // ── Optional flashing tint for buffed entities ───────────────────────────
    // Aplica sólo si param_6 tiene bits 0..5 activos y el tipo no está en el
    // rango de skill-FX (0x310..0x316). Genera un pulso sinusoidal que pinta
    // por encima con BMD__RenderBody flags=0x42.
    short pulseType = *(short*)(param_1 + 2);
    if (((param_6 & 0x3f) != 0) && ((pulseType < 0x310) || (0x316 < pulseType))) {
        fVar10 = (float10)fsin((float10)WorldTime * (float10)ZBobFreq);
        fVar10 = (fVar10 + (float10)1.0f) * (float10)HalfScale;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = (float)fVar10;
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = (float)(fVar10 * (float10)0.3f);
        *(float *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = (float)((float10)1.0f - fVar10);

        // flags=0x42 (int flags, NOT a pointer!), f1=1.0, then anim data
        BMD__RenderBody(this_, 0x42, 1.0f,
                     *(int *)(param_1 + 100),
                     *(float*)(param_1 + 0x68),
                     *(float*)(param_1 + 0x6c),
                     *(float*)(param_1 + 0x70),
                     -1, 0xffffffff);
    }
}

void Equipment_EmitWing790(void *this_, intptr_t param_1, intptr_t owner) {

        float fxLight[3];
        float zeroPos[3];
        float targetPos[3];
        float worldPos[3];
        float targetScale;
        float scale2;
        float spriteScale;
        const int fromA[5] = { 0x420, 0x3F0, 0x3C0, 0x390, 0x360 };
        const int toA[5]   = { 0x5A0, 0x570, 0x540, 0x510, 0x4E0 };
        const int fromB[5] = { 0x150, 0x120, 0x0F0, 0x0C0, 0x090 };
        const int toB[5]   = { 0x210, 0x240, 0x270, 0x2A0, 0x2D0 };
        int i;

        fxLight[0] = 0.60000002f;
        fxLight[1] = 0.30000001f;
        fxLight[2] = 0.80000001f;
        zeroPos[0] = 0.0f;
        zeroPos[1] = 0.0f;
        zeroPos[2] = 0.0f;

        targetScale = (sinf((float)WorldTime * 0.0040000002f) + 1.0f) * 0.30000001f * 10.0f + 20.0f;
        scale2 = targetScale + 5.0f;
        spriteScale = targetScale * 0.035714287f;

        for (i = 0; i < 5; ++i) {
            BMD__TransformPosition(this_,
                (float (*)[4])(g_BoneScratch + fromA[i]),
                zeroPos, targetPos, true);
            BMD__TransformPosition(this_,
                (float (*)[4])(g_BoneScratch + toA[i]),
                zeroPos, worldPos, true);
            Joint_Create(1254, worldPos, targetPos, (float *)(param_1 + 28), 14, owner, targetScale, -1, 0);
            Joint_Create(1253, targetPos, worldPos, (float *)(param_1 + 28), 4, owner, scale2, -1, 0);
            Equipment_WingSprite(1277, targetPos, spriteScale, fxLight, owner, 0.0f, 0);
        }

        for (i = 0; i < 5; ++i) {
            BMD__TransformPosition(this_,
                (float (*)[4])(g_BoneScratch + fromB[i]),
                zeroPos, targetPos, true);
            BMD__TransformPosition(this_,
                (float (*)[4])(g_BoneScratch + toB[i]),
                zeroPos, worldPos, true);
            Joint_Create(1254, worldPos, targetPos, (float *)(param_1 + 28), 14, owner, targetScale, -1, 0);
            Joint_Create(1253, targetPos, worldPos, (float *)(param_1 + 28), 4, owner, scale2, -1, 0);
            Equipment_WingSprite(1277, targetPos, spriteScale, fxLight, owner, 0.0f, 0);
        }

}

// Entity_HeadMotion.cpp


// IDA: FUN_0043E890 @ 0x0043E890 — LookAtTarget (~38 lines), rotates entity head toward target character.
// Computes angle between entity and target, sets HeadTargetAngle if within threshold.
void __cdecl LookAtTarget(OBJECT* o, const CHARACTER* TargetCharacter) {
    // 0x0043E890 — Rotates entity head toward target character
    // o = OBJECT* (entity), TargetCharacter = CHARACTER* (target, OBJECT at offset 0)
    // OBJECT struct (from Ghidra, size 0x1BC):
    //   +0x10 = Position[3] (float), +0x1C = Angle[3] (float, [2]=facing)
    //   +0x34 = HeadTargetAngle[3] (float)
    // 90.0f = angle threshold (~80.0f)
    // 50.0f = height offset, 0.2f = vertical angle scale
    // FloatZeroB = -180.0f guard, AngleDeg360 = 360.0f wrap

    if (!TargetCharacter) return;

    float oX = o->Position[0];      // o->Position[0]
    float oY = o->Position[1];      // o->Position[1]
    float oZ = o->Position[2];      // o->Position[2]
    float oFacing = o->Angle[2]; // o->Angle[2]  — offset 0x1C + 8 = 0x24

    float tX = TargetCharacter->Object.Position[0];  // target->Object.Position[0]
    float tY = TargetCharacter->Object.Position[1];  // target->Object.Position[1]
    float tZ = TargetCharacter->Object.Position[2];  // target->Object.Position[2]

    // CreateAngle @ 0x0043e050: declared as CreateAngle with wrong sig; cast to correct prototype
    typedef float (__cdecl *CreateAngleFn)(float, float, float, float);
    float angle = ((CreateAngleFn)&CreateAngle)(oX, oY, tX, tY);

    // FarAngle(oFacing, angle, 1) — angular distance
    double deltaAngle = (double)FarAngle(oFacing, angle, '\x01');

    float* headTarget = o->HeadTargetAngle;  // o->HeadTargetAngle[3]

    if (deltaAngle < (double)90.0f) {
        // Within threshold: compute head rotation
        headTarget[0] = oFacing - angle;
        headTarget[1] = (tZ - (oZ + 50.0f)) * 0.2f;

        // Wrap angles if < -180.0f
        for (int i = 0; i < 2; i++) {
            if (headTarget[i] < FloatZeroB) {
                headTarget[i] = headTarget[i] + AngleDeg360;
            }
        }
    } else {
        // Outside threshold: reset head to neutral
        headTarget[0] = 0.0f;
        headTarget[1] = 0.0f;
    }
}

// IDA: FUN_0043E940 @ 0x0043E940 — MoveHead (~56 lines), random/tracked head movement for entities.
void __cdecl MoveHead(CHARACTER* character) {
    BYTE* param_1 = reinterpret_cast<BYTE*>(character);
    char anim = *(char*)&((OBJECT*)(uintptr_t)(param_1))->CurrentAction;
    if (anim == '\x06') return; // dead — no head movement

    if (anim == '\0') {
        // Idle: 1/32 chance random head look
        unsigned int r = rand();
        unsigned int masked = r & 0x8000001f;
        bool isZero = (masked == 0);
        if ((int)masked < 0) {
            isZero = ((masked - 1 | 0xffffffe0) == 0xffffffff);
        }
        if (isZero) {
            float* pfVar4 = (float*)(param_1 + 0x34);
            *pfVar4 = (float)(rand() % 128 - 64);          // 0043E940: -64..+63
            *(float*)(param_1 + 0x38) = (float)(rand() % 48 - 16); // -16..+31
            // Clamp both head angles toward 0 by AngleDeg360 if below FloatZeroB
            int iVar5 = 2;
            do {
                if (*pfVar4 < FloatZeroB) {
                    *pfVar4 = *pfVar4 + AngleDeg360;
                }
                pfVar4 = pfVar4 + 1;
                iVar5 = iVar5 - 1;
            } while (iVar5 != 0);
            return;
        }
    }
    else if ((anim == '\x02') && (*(short*)&((CHARACTER*)(uintptr_t)(param_1))->TargetCharacter != -1)) {
        // Combat: mirar al blanco del ataque.
        // IDA (0x43E940): sub_43E890(a1, COERCE_FLOAT(CharactersClient + 916 * v7)),
        // con `v7 = *(_WORD *)(a1 + 784)` = el indice de la entidad objetivo.
        // 916 = 0x394 es el stride del array de entidades.
        LookAtTarget(&character->Object,
                     AsCharacter(CharactersClient + CHARACTER_STRIDE * (int)character->TargetCharacter));
        return;
    }
    else {
        // Default: reset head angles to 0
        *(DWORD*)(param_1 + 0x34) = 0;
        *(DWORD*)(param_1 + 0x38) = 0;
    }
}

// Entity_Init.cpp
// Entity slot initialisation and position persistence.
//
// IDA: CreateHero (0x0045F930)
// SaveMonsters @ 0x0045fa20 — Monster_SaveSetBase
//
// Entity pool base: CharactersClient
// Stride: 0x394 bytes per slot
// Max slots: 0x59740 / 0x394 = 640



// CreateHero — CreateHero (Ghidra-confirmed signature)
//   CHARACTER* CreateHero(int Index, int Class, int Skin,
//                         float x, float y, float Rotate)
// Creates hero character slot at Index. Calls CreateCharacterPointer with
// Type=0x186 (hero placeholder). Sets light, position, class, skin, body
// parts, weapon/wing/helper slots to -1. Calls SetCharacterScale +
// SetPlayerStop.
// IDA: CreateHero (0x0045F930)
unsigned char * __cdecl
CreateHero(int Index, int Class, int Skin, float x, float y, float Rotate)
{
  unsigned char *puVar1;
  unsigned short uVar2;

  puVar1 = (unsigned char *)(CharactersClient + Index * CHARACTER_STRIDE);
  CreateCharacterPointer(puVar1, 0x186, 0, 0, Rotate);

  // Object.Light[0..2] = 0.3f (0x3e99999a)
  *(unsigned int *)&AsCharacter(puVar1)->Object.Light[0] = 0x3e99999a;
  *(unsigned int *)&AsCharacter(puVar1)->Object.Light[1] = 0x3e99999a;
  *(unsigned int *)&AsCharacter(puVar1)->Object.Light[2] = 0x3e99999a;

  // Object.Position[0..1] = (x, y) — world coords for char-preview slots
  AsCharacter(puVar1)->Object.Position[0] = x;
  AsCharacter(puVar1)->Object.Position[1] = y;

  // c->Class (byte), c->Skin (byte)
  AsCharacter(puVar1)->Class = (unsigned char)Class;
  AsCharacter(puVar1)->Skin = (unsigned char)Skin;

  // BodyPart[1..5].Type and Weapon/Wing/Helper types
  uVar2 = (unsigned short)Class & 7;
  *(unsigned short *)&AsCharacter(puVar1)->BodyPart[1].Type = uVar2 + 0x390;  // BodyPart[1]
  *(unsigned short *)&AsCharacter(puVar1)->BodyPart[2].Type = uVar2 + 0x397;  // BodyPart[2]
  *(short *)&AsCharacter(puVar1)->Key = (short)Index;
  *(unsigned short *)&AsCharacter(puVar1)->BodyPart[5].Type   = uVar2 + 0x3ac;  // BodyPart[5]
  *(unsigned short *)&AsCharacter(puVar1)->BodyPart[3].Type = uVar2 + 0x39e;  // BodyPart[3]
  *(unsigned short *)&AsCharacter(puVar1)->BodyPart[4].Type = uVar2 + 0x3a5;  // BodyPart[4]
  *(unsigned short *)&AsCharacter(puVar1)->Weapon[0].Type = 0xffff;         // Weapon[0].Type
  *(unsigned short *)&AsCharacter(puVar1)->Weapon[1].Type = 0xffff;         // Weapon[1].Type
  *(unsigned short *)&AsCharacter(puVar1)->Wing.Type = 0xffff;         // Wing.Type
  *(unsigned short *)&AsCharacter(puVar1)->Helper.Type = 0xffff;         // Helper.Type

  SetCharacterScale(AsCharacter(puVar1));    // SetCharacterScale
  SetPlayerStop(AsCharacter(puVar1));    // SetPlayerStop
  return puVar1;
}


// IDA: SaveMonsters (0x0045FA20).
// Exporta posiciones de monstruos; las coordenadas se truncan antes de reducir a byte.
void __cdecl Monster_SaveSetBase(LPCSTR path)
{
  FILE* file = Platform::GetFileSystem().Open(path, "wt");
  // DESVIACION: si falla la apertura, no escribir mediante un FILE nulo.
  if (!file) return;
  fprintf(file, "2\n");
  for (int offset = 0; offset < 400 * CHARACTER_STRIDE; offset += CHARACTER_STRIDE) {
    const unsigned char* entity = (const unsigned char*)(uintptr_t)CharactersClient + offset;
    if (entity[0] && entity[0x84] == 32) {
      const unsigned char x = (unsigned char)(long long)(*(const float*)(entity + 0x10) * 0.0099999998);
      const unsigned char y = (unsigned char)(long long)(*(const float*)(entity + 0x14) * 0.0099999998);
      fprintf(file, "%4d %4d 30 %4d %4d -1\n", entity[EntityOffset(0x2eb)], gMapManager.GetCurrentMap(), x, y);
    }
  }
  fprintf(file, "end\n");
  fclose(file);
}

// Entity_LegacyEffects.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// Definidas en Physics/Cloth_Simulation.cpp (Cloth_Integrate) y Net/Crypto.cpp (Cloth_Solve).
void __fastcall Cloth_Integrate(int*, float);
int  __cdecl    Cloth_Solve(DWORD *a1);


extern "C" BYTE OffsetInventoryItems[];
extern void __cdecl operator_delete(void* ptr);
extern void MapFileDecrypt(BYTE* buf, int size);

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


// ItemAngle @ 0x005030C0 — Entity_GravityInit(entity_ptr)
// Sets initial gravity velocity components at +0x1c/+0x20/+0x24 and scale +0x0c
// based on entity type (short at +2). Each entity type has hardcoded float offsets.
// IDA: ItemAngle (0x005030C0)
void __cdecl ItemAngle(OBJECT* object) {
    BYTE* param_1 = reinterpret_cast<BYTE*>(object);
    short sVar1 = *(short*)(param_1 + 2);
    *(unsigned int*)(param_1 + 0x1c) = 0;
    *(unsigned int*)(param_1 + 0x20) = 0;
    *(unsigned int*)(param_1 + 0x24) = 0xc2340000; // -45.0f
    if ((399 < sVar1) && (sVar1 < 0x1d0)) {
        *(unsigned int*)(param_1 + 0x1c) = 0x42700000; // 60.0f
        if (sVar1 == 0x1a3)
            *(unsigned int*)(param_1 + 0xc) = 0x3f333333; // 0.7f
        return;
    }
    if (((0x217 < sVar1) && (sVar1 < 0x221)) || sVar1 == 0x222) {
        *(unsigned int*)(param_1 + 0x1c) = 0x42b40000; // 90.0f
        *(unsigned int*)(param_1 + 0x20) = 0;
        return;
    }
    if (sVar1 < 0x1d0) {
        if (!(0x24f < sVar1)) { *(unsigned int*)(param_1 + 0x1c) = 0; return; }
    } else {
        if (sVar1 < 0x250) {
            *(unsigned int*)(param_1 + 0x1c) = 0;
            *(unsigned int*)(param_1 + 0x20) = 0x43870000; // 270.0f
            return;
        }
        if (sVar1 < 0x270) {
            *(unsigned int*)(param_1 + 0x20) = 0x43870000;
            *(unsigned int*)(param_1 + 0x24) = 0x43610000; // 225.0f
            return;
        }
    }
    if ((0x28f < sVar1) && (sVar1 < 0x2f0)) { *(unsigned int*)(param_1 + 0x1c) = 0x43870000; return; }
    // [0x310, 0x32f]: x=270 + z=45
    if (!((sVar1 < 0x310) || (0x32f < sVar1))) { *(unsigned int*)(param_1 + 0x1c) = 0x43870000; goto lbl_z45; }
    if (sVar1 == 0x3b7) { *(unsigned int*)(param_1 + 0x1c) = 0x42b40000; return; }
    if ((sVar1 == 0x3bb) || (sVar1 == 0x3bc)) { *(unsigned int*)(param_1 + 0x1c) = 0x43870000; goto lbl_z45; }
    if (sVar1 == 0x3bd) { *(unsigned int*)(param_1 + 0xc) = 0x3e4ccccd; return; }
    if (sVar1 == 0x3b8) {
        *(unsigned int*)(param_1 + 0x1c) = 0;
        *(unsigned int*)(param_1 + 0x24) = 0x42340000; // 45.0f
        *(unsigned int*)(param_1 + 0xc)  = 0x3f8ccccd;
        return;
    }
    if (sVar1 == 0x367) {
        *(unsigned int*)(param_1 + 0x20) = 0x42340000;
        *(unsigned int*)(param_1 + 0x24) = 0x42340000;
        return;
    }
    if ((sVar1 == 0x368)||(sVar1 == 0x369)||(sVar1 == 0x36a)||(sVar1 == 0x33e)) goto lbl_z45;
    if (sVar1 == 0x361) { *(unsigned int*)(param_1 + 0x1c) = 0x42b40000; return; }
    if (sVar1 == 0x362) { *(unsigned int*)(param_1 + 0x24) = 0x43870000; *(unsigned int*)(param_1 + 0x1c) = 0x43870000; return; }
    if (sVar1 == 0x363) { *(unsigned int*)(param_1 + 0x1c) = 0x43870000; *(unsigned int*)(param_1 + 0x24) = 0x42b40000; return; }
    if (sVar1 == 0x3be) {
        *(unsigned int*)(param_1 + 0x1c) = 0x42e60000; *(unsigned int*)(param_1 + 0x20) = 0x42960000;
        *(unsigned int*)(param_1 + 0x24) = 0x41000000; *(unsigned int*)(param_1 + 0xc)  = 0x3ecccccd;
        return;
    }
    if (sVar1 == 0x365) { *(unsigned int*)(param_1 + 0x1c) = 0x43870000; *(unsigned int*)(param_1 + 0x24) = 0x42b40000; return; }
    if ((sVar1 == 0x3ba) || (sVar1 == 0x364)) goto lbl_z45;
    *(unsigned int*)(param_1 + 0x1c) = 0;
    return;
lbl_z45:
    *(unsigned int*)(param_1 + 0x24) = 0x42340000; // 45.0f
}

// FUN_00503650 @ 0x00503650 — Entity_UpdateSparkleEffect(entity_ptr)
// Every 0x30 ticks spawns two Shiny01 particles (type 0x4ce) at random direction offset
// from entity's facing matrix. Stack layout: {local_48[3], 0, local_34} = random XZ offsets.
void __cdecl Entity_UpdateSparkleEffect(OBJECT* object)
{
    BYTE* param_1 = reinterpret_cast<BYTE*>(object);
    int iVar2 = *(int *)(param_1 + 4);
    *(int *)(param_1 + 4) = iVar2 + 1;
    if (iVar2 % 0x30 == 0) {
        float *pfVar1 = (float *)(param_1 + 0x1c);
        float local_30[12];
        Matrix_BuildFromEuler(pfVar1, local_30);

        unsigned int uVar4 = (unsigned int)_rand() & 0x8000001f;
        if ((int)uVar4 < 0) uVar4 = (uVar4 - 1 | 0xffffffe0) + 1;
        float angX = (float)(int)(uVar4 + 0x10);

        uVar4 = (unsigned int)_rand() & 0x8000001f;
        if ((int)uVar4 < 0) uVar4 = (uVar4 - 1 | 0xffffffe0) + 1;
        float angZ = (float)(int)(uVar4 + 0x10);

        // Original stack layout: {angX, 0.0f, angZ} passed as float[3] to Matrix_TransformPoint
        float inVec[3] = { angX, 0.0f, angZ };
        float outPos[3];
        Vector_Rotate(inVec, local_30, outPos);
        outPos[0] += *(float *)(param_1 + 0x10);
        outPos[1] += *(float *)(param_1 + 0x14);
        outPos[2] += *(float *)(param_1 + 0x18);

        float size[4] = { 1.0f, 1.0f, 1.0f, angX };
        Particle_Spawn(0x4ce, outPos, pfVar1, size, 0, 1.0f, 0);
        Particle_Spawn(0x4ce, outPos, pfVar1, size, 1, 1.0f, 0);
    }
}


// Sound_UpdateChannel3D_Tick @ 0x00408940 — Sound_UpdateChannel3D_Tick(channel)
// Updates 3D sound position sin/cos from entity facing angle at param_1[1]+0x24,
// scaled by random key ClothWindKey. Calls constraint update and validity check.
// IDA `sub_408940` devuelve `sub_408E30(this) != 0` — el "¿convergió?" que usa
// el bucle de `sub_408900`. El port lo descartaba (void).
int __cdecl Sound_UpdateChannel3D_Tick(int *param_1, float dt) {
    double angle = (ClothSystem(param_1).Owner->Angle[2] + *(float*)&AngleDeg180) * *(float*)&DegToRad;
    ClothWindSin = (float)(sin(angle)  * *(float*)&ClothWindKey);
    ClothWindCos = (float)(-cos(angle) * *(float*)&ClothWindKey);
    Cloth_Integrate(param_1, dt);
    return Cloth_Solve((DWORD *)param_1) != 0;
}

// Entity_LegacyPoolCleanup.cpp — DeleteCharacter y DeleteEffect.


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


// IDA: DeleteCharacter (0x0045AC20)
// Linear-scans CharactersClient (400 slots × 0x394) for entity_id (+0x1DC).
// On match, marks slot inactive (+0 = 0), kills any butterfly that owned this
// character (Butterfles[+0xFC] == slot_ptr → +0 = 0), then calls DeleteCloth.

extern "C" void __cdecl DeleteCharacter(int Key)
{
    gHealthBar.Remove((WORD)Key);
    uintptr_t v1 = CharactersClient;
    int v2 = 0;
    while (!*(BYTE*)v1 || *(short*)&((CHARACTER*)(uintptr_t)(v1))->Key != (short)Key) {
        ++v2;
        v1 += CHARACTER_STRIDE;  // 0x394
        if (v2 >= 400) return;
    }
    *(BYTE*)v1 = 0;

    // Walk Butterfles pool: each entry 0x1BC bytes (= 111 dwords = 444b),
    // entry layout has Owner at +0xFC (= dword[63]).
    DWORD* v3 = (DWORD*)&ButterflyObjectPool;
    DWORD* end = (DWORD*)((char*)&ButterflyObjectPool + 10 * OBJECT_STRIDE);
    while (v3 < end) {
        if (*(BYTE*)v3 != 0 && AsObject(v3)->Owner == AsObject(v1)) {
            *(BYTE*)v3 = 0;
        }
        v3 += OBJECT_STRIDE / 4;  // stride 444 bytes = 0x1BC
    }

    DeleteCloth(AsCharacter(static_cast<uintptr_t>(v1)), AsObject(static_cast<uintptr_t>(v1)), nullptr);

    // The reconstructed Party table is separate storage, so re-arm the
    // original runtime sentinels at the entity-destruction boundary instead
    // of retaining a destroyed/reused CharactersClient index.
    Party_RefreshViewportLinks();
}

// FUN_00460d20 @ 0x00460D20 — DeleteEffect(int Type, intptr_t Owner, int iSubType)
// (69 bytes) — walks Effects pool EffectPoolBase (200 × 0x1BC), zeroes any slot
// whose Type/Owner/SubType match. Active flag at slot+0; Type at slot+2 (short);
// SubType at slot+4 (dword); Owner at slot+248 (= dword[62]).
//
// Slot anchor: original IDA points `o` at slot+4 (so `o[-4]` = active flag,
// `o[-2]` (short) = Type, o[0] = SubType, o[62] = Owner). Stride is 111 dwords.
extern "C" void __cdecl DeleteEffect(int Type, intptr_t Owner, int iSubType)
{
    DWORD* o = (DWORD*)((char*)&EffectPoolBase[0] + 4);
    // El pool de efectos tiene 200 slots (IDA acota con `&unk_7B27154`:
    // (0x07B27154 - 0x07B11674) / 0x1BC = 200): se recorre el array entero.
    DWORD* end = (DWORD*)((char*)&EffectPoolBase[0] + sizeof(EffectPoolBase) + 4);
    while (o < end) {
        if (*((BYTE*)o - 4) != 0 &&
            *((short*)o - 1) == (short)Type &&
            (iSubType == -1 || (int)*o == iSubType) &&
            (intptr_t)AsObject((char*)o - 4)->Owner == Owner)
        {
            *((BYTE*)o - 4) = 0;
        }
        o += OBJECT_STRIDE / 4;  // stride 0x1BC
    }
}

// Entity_LegacyTeleport.cpp — DeleteJoint, CreatePoint y CreateTeleportBegin/End.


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


// Apaga los joints activos con ese Type, Target y SubType (-1 = cualquiera).
extern "C" void __cdecl DeleteJoint(int Type, intptr_t Target, int SubType)
{
    JOINT* joints = AsJoint(JointPoolBase);
    const int count = (int)(sizeof(JointPoolBase) / sizeof(JOINT));   // kJointPoolSize
    for (int i = 0; i < count; ++i) {
        JOINT* j = &joints[i];
        if (j->Live != 0 &&
            j->Type == Type &&
            (intptr_t)j->Target == Target &&
            (SubType == -1 || j->SubType == SubType))
        {
            j->Live = 0;
        }
    }
}

// IDA: CreatePoint (0x004792C0)
// CreatePoint(float Position[3], int Value,
//   float Color[3], float scale)  (101 bytes)
//
// Spawns a damage popup / floating text in the point pool DamagePointPool
// (100 × 0x70 bytes). La usa Net_Process para los numeros de dano.
//
// El cuerpo vive en `Entity_TeleportAnim` (Combat/Skills_WarriorLegacy.cpp), un
// nombre heredado que no corresponde: no es un efecto de teleport (esos son
// CreateTeleportBegin/End, mas abajo). Este wrapper expone el nombre de IDA.
extern void __cdecl Entity_TeleportAnim(float* world_pos,
    float entity_id, float* dst_pos, float param_4);
extern "C" void __cdecl CreatePoint(float Position[3], int Value,
                                    float Color[3], float scale)
{
    // bit-cast Value → float for the existing impl's "entity_id" slot
    // (matches IDA: stores Value as int at +4 / float at +4 alias).
    float val_as_float;
    std::memcpy(&val_as_float, &Value, sizeof(Value));
    Entity_TeleportAnim(Position, val_as_float, Color, scale);
}
// FUN_004742b0 @ 0x004742B0 — CreateTeleportBegin(DWORD o)  (83 bytes)
// Per IDA decompile. Begins teleport animation: anim 87, alpha=0 (fade out),
// state byte 1, sparkle effect 1176. Sound 88 (whoosh).
// SetAttackSpeed / SetAction / CreateEffect / PlayBuffer decls in functions.h.
extern "C" void __cdecl CreateTeleportBegin(OBJECT* o)
{
    if (!o) return;
    SetAttackSpeed();                                  // SetAttackSpeed
    (void)SetAction(o, 87);
    o->AlphaTarget = 0.0f;
    o->Teleport = 1;
    (void)CreateEffect(1176, o->Position, o->Angle,
                       o->Light, nullptr, nullptr,
                       (float*)(uintptr_t)0xFFFFFFFFu, nullptr, 0);
    PlayBuffer(88, 0, 0);                          // PlayBuffer(88) whoosh
}

// FUN_00474310 @ 0x00474310 — CreateTeleportEnd(DWORD o)  (93 bytes)
// Per IDA decompile. Completes teleport:
// anim 87, anim_speed +0x108=5.0f (0x40A00000), state byte 3, alpha=1.0f
// (fade-in), sparkle effect 1176, sound 88.
extern "C" void __cdecl CreateTeleportEnd(OBJECT* o)
{
    if (!o) return;
    SetAttackSpeed();
    (void)SetAction(o, 87);
    o->AnimationFrame = 5.0f;
    o->Teleport = 3;
    o->AlphaTarget = 1.0f;
    (void)CreateEffect(1176, o->Position, o->Angle,
                       o->Light, nullptr, nullptr,
                       (float*)(uintptr_t)0xFFFFFFFFu, nullptr, 0);
    PlayBuffer(88, 0, 0);
}

// Combat_UseWarriorSkill @ 0x00485780 — UseSkillWarrior(c=CHARACTER*, o=OBJECT*)

// Entity_Lookup.cpp


// ── Entity_FindById @ 0x0045ac80 ─────────────────────────────────────────────
// Linear scan of entity array (stride 0x394, count 400) for entity_id at +476.
// Returns slot index (0-399), or 400 if not found.  Per IDA FindCharacterIndex
// (50-byte original): also requires the active flag at +0 to be non-zero, AND
// returns 400 (sentinel) on not-found — NOT 0 (slot 0 is the local player).
int __cdecl Entity_FindById(int entity_id) {
    BYTE* base = (BYTE*)CharactersClient;
    if (!base) return 400;
    for (int i = 0; i < 400; i++) {
        BYTE* ent = base + i * CHARACTER_STRIDE;
        if (*(BYTE*)ent != 0 && *(short*)&((CHARACTER*)(uintptr_t)(ent))->Key == (short)entity_id)
            return i;
    }
    return 400;
}

// Entity_MoveClient.cpp


// IDA: MoveCharactersClient @ 0x00455010 — MoveCharactersClient (~169 lines), summary stub.
// Per-frame entity update. Clears terrain walk flags, then for each alive character:
// decrypt movement via hash table, tick movement, re-encrypt, update cached waypoints.
void __stdcall MoveCharactersClient(void) {
    // 0x00455010 — Per-frame entity update
    // Phase 1: Clear bit 2 from all terrain walk flags (0x10000 tiles)
    // Phase 2: For each alive entity, decrypt movement waypoints via hash table,
    //          compute terrain index, set walk-occupied bit
    // Phase 3: Call MoveCharacterClient for each entity, then MoveBlurs

    // Phase 1: Clear walk-occupied bit from terrain
    char* terrainWall = (char*)&TerrainWallFlags;
    for (int i = 0; i < 0x10000; i++) {
        if ((terrainWall[i] & 2) == 2) {
            terrainWall[i] = terrainWall[i] - 2;
        }
    }

    // Phase 2: Per-entity terrain flag update
    int offset = 0;
    char* entBase = (char*)(uintptr_t)CharactersClient;
    do {
        char* ent = entBase + offset;
        // entity alive check: *(char *)&AsCharacter(ent)->Object.Live != 0, *(char *)&AsCharacter(ent)->Dead == 0, *(char *)&AsCharacter(ent)->Object.Kind != 8
        if (*(char *)&AsCharacter(ent)->Object.Live != '\0' && *(char *)&AsCharacter(ent)->Dead == '\0' && *(char *)&AsCharacter(ent)->Object.Kind != '\x08') {
            // anti-tamper hash table — skipped (encrypt ent+0x38c waypoint)
            // anti-tamper hash table — skipped (decrypt ent+0x38c waypoint)

            int val_38c = AsCharacter(ent)->PositionY;

            // anti-tamper hash table — skipped (encrypt ent+0x388 waypoint)
            // anti-tamper hash table — skipped (decrypt ent+0x388 waypoint)

            int val_388 = AsCharacter(ent)->PositionX;

            // Compute terrain index from cached waypoints and set walk-occupied bit
            // Call order from asm: Terrain_GetTileIndex(val_388, val_38c)
            int terrainIdx = Terrain_GetTileIndex((unsigned int)val_388, (unsigned int)val_38c);
            terrainWall[terrainIdx] = terrainWall[terrainIdx] | 2;
        }
        offset += CHARACTER_STRIDE;
    } while (offset < 400 * CHARACTER_STRIDE);

    // Phase 3: Tick movement for each entity, then blur trails
    offset = 0;
    do {
        MoveCharacterClient((float*)(entBase + offset));
        offset += CHARACTER_STRIDE;
    } while (offset < 400 * CHARACTER_STRIDE);

    MoveBlurs();
}

// AE_SkillRead @ 0x0045FAE0 (~175 lines) — hash table: read 1-byte encrypted value
unsigned char __cdecl AE_SkillRead(DWORD ecx, unsigned char* param_1) {
    // 0x0045FAE0 — anti-tamper hash table: read 1-byte encrypted value
    // Original is __thiscall on the hash table object (ecx = this).
    // Looks up param_1 key in hash table, allocates+decrypts a 1-byte node,
    // writes decrypted value to *param_1, then releases the node.
    //
    // Decryption: val = ((stored_byte - 0x23) ^ LegacyPacketXorKey16) + 0xb9
    //
    // anti-tamper hash table — skipped
    // Since the hash table encrypt/decrypt is anti-tamper obfuscation and not real game logic,
    // this function is a no-op. The byte at *param_1 is left unchanged (already correct
    // in the unprotected build).
    (void)ecx;
    (void)param_1;
    return *param_1;
}

// Entity_PrepareRender.cpp
// Entity_PrepareRender @ 0x004FC030  (13 lines, 3 basic blocks)
//
// Thin wrapper: comprueba si la entidad es renderable y si es así llama al setup GL.
// Llamada por Terrain_Render para cada entidad en la lista enlazada por tile.
//
// ── DECOMPILE COMPLETO ────────────────────────────────────────────────────────
//
//   void __cdecl Entity_PrepareRender(undefined1 *entity, undefined4 slot, int flag, char mode)
//   {
//     undefined4 uVar1 = Calc_RenderObject((int)entity, (char)slot, flag);
//     if ((char)uVar1 != '\0') {
//       Draw_RenderObject(entity, slot, flag, mode);
//     }
//   }
//
// ── LÓGICA ────────────────────────────────────────────────────────────────────
//
//   1. Calc_RenderObject(entity, slot, flag) → Entity_IsRenderable(entity, slot, flag)
//        Devuelve char: '\0' = no renderizar, != '\0' = sí renderizar
//        Probablemente verifica: flag de visibilidad, distancia, estado activo, LOD
//
//   2. Si es renderable:
//        Draw_RenderObject(entity, slot, flag, mode) → Entity_SetupGL(entity, slot, flag, mode)
//        Configura el estado OpenGL para esta entidad antes de Entity_Render_3D
//
// ── PATRONES DE LLAMADA ───────────────────────────────────────────────────────
//
//   Terrain_Render llama siempre como:
//     Entity_PrepareRender(entity, 0, 0, '\0')   → Entity_PrepareRender(entity, 0, 0, normal)
//   Inmediatamente seguido de:
//     Entity_SpawnEffects(entity)               → Entity_Render_3D(entity)
//
// ── FUNCIÓN CROSS-REFERENCE ───────────────────────────────────────────────────
//
//   Calc_RenderObject  → Entity_IsRenderable(entity, slot, flag)  — cull / LOD check
//   Draw_RenderObject  → Entity_SetupGL(entity, slot, flag, mode) — glPushMatrix, texture bind, etc.


// Entity_PrepareRender @ 0x004FC030 (13 lines)
// Cull + GL setup: si la entidad es visible, llama a Entity_SetupGL.
void __cdecl Entity_PrepareRender(void *param_1, int param_2, int param_3, char param_4)
{
    int uVar1 = Calc_RenderObject(AsObject(param_1), (char)param_2, param_3);  // Entity_IsRenderable
    if ((char)uVar1 != '\0')
        Draw_RenderObject(param_1, param_2, param_3, param_4);                   // Entity_SetupGL
}

// Entity_Render.cpp
// Entity_Render_Sprites @ 0x005038E0  (147 lines, 26 basic blocks)
//
// Renders all active entities as 2D sprites (billboard quads) in the 3D world.
// Called from Game_RenderTick after Terrain_Render (and only in normal view mode).
// This is the "2D-in-3D" character/NPC sprite pass — distinct from the 3D geometry
// pass done inside Terrain_Render via Entity_Render_3D.
//
// ── ENTITY ARRAY ─────────────────────────────────────────────────────────────
//
//   Base:   PlayerSpritePoolBase
//   Stride: 0x204 bytes per entry (512 bytes)
//   Count:  ends when pointer > 0x7e908e5
//     → 500 entities: (0x7e908e5 - 0x07e12945) / 0x204 ≈ 500
//
//   Entity struct (offsets relative to puVar9):
//     puVar9[-0x105]   — byte: active flag (0 = slot unused, skip)
//     puVar9[-0xf5]    — float: world X position
//     puVar9[-0xf1]    — float: world Y position
//     puVar9[-0xed]    — float: world Z position
//     puVar9[-0x103]   — short: entity class code (drives model lookup)
//     puVar9[-0x145]   — uint:  entity state flags (byte>>3 & 0xf = sub-class)
//     puVar9[-0x12e]   — byte:  — (passed to RenderPartObject)
//     puVar9[-0x1d..]  — floats: position-related offsets (for name tag placement)
//     puVar9[+0x03]    — float: rotation angle
//     puVar9[+0x07]    — float: — (model param)
//     puVar9[+0x01]    — byte:  — (passed to BMD_Animation)
//     puVar9[+0x63]    — float: — (passed to RenderPartObject as 'rot')
//     puVar9[-0xa9]    — short: screen X (world_to_screen result, written here)
//     puVar9[-0xa7]    — short: screen Y (world_to_screen result, written here)
//     puVar9[+0x5b]    — byte:  frustum visibility flag (written here)
//
// ── GLOBALS ───────────────────────────────────────────────────────────────────
//
//   ModelsBase  — sprite model table base (model entries at base + class * 0xbc)
//   Hero  — local player entity (stride 0x394); byte+0x1bc & 7 = equipped weapon slot
//   World  — World (== 10 → apply Z oscillation)
//   WorldTime  — frame oscillation counter (for Z bob)
//   local_9c      — running counter incremented each active entity
//   local_98      — angle accumulator for Z bob (+=0x4d5 per entity)
//
// ── MAIN LOOP ─────────────────────────────────────────────────────────────────
//
//   puVar9 = &PlayerSpritePoolBase
//   do {
//     if puVar9[-0x105] == '\0': goto next_entity
//
//     pfVar1 = &puVar9[-0xf5]           // position pointer
//     sVar6 = Frustum_TestSphere(pfVar1, 400.0)  → FrustumCull_2D(pos, 400.0)
//     puVar9[0x5b] = (char)sVar6         // store visibility
//     if sVar6 == '\0': goto next_entity  // frustum culled
//
//     // Class code → model index
//     sVar6 = *(short*)(puVar9 - 0x103)  (entity class code)
//     iVar7 = (int)sVar6                 (default model index = class code)
//
//     if 0x270 <= sVar6 <= 0x30f:        // standard playable classes (0x270-0x30f range)
//       iVar7 = 0x186                    // remap all player classes to DW model index
//     else if sVar6 == 0x35c:            // special NPC type 0x35c
//       sub = (entity_state >> 3) & 0xf  (state-driven sub-class)
//       if sub == 0: iVar7 = 0x3b3
//       if sub == 2: iVar7 = 0x3b4
//     // else: iVar7 = sVar6 (use class code directly as model index)
//
//     this = (void*)(ModelsBase + iVar7 * 0xbc)  // model data for class
//
//     // Set model fields from entity
//     this[+0xa0] = 0
//     this[+0x98] = local_player.byte1bc & 7     (equipped weapon type)
//     this[+0xa0] = puVar9[0]                    (entity byte at +0x00)
//
//     // Copy position to model
//     this[+0x6c] = puVar9[-0xf5]   (world X)
//     this[+0x70] = puVar9[-0xf1]   (world Y)
//     this[+0x74] = puVar9[-0xed]   (world Z)
//
//     Entity_SetGravity(class, this) → Sprite_SetupAnimation(class, model)
//     BMD_Animation(this, 0x6970a9c, rot, pos, scale, ptr1, ptr2, '\0', '\0')
//         → Sprite_Draw(model, flags=0x6970a9c, rot, pos, scale, ...) — main draw call
//
//     // Terrain slope angle for grounding
//     RequestTerrainLight(x, y, &local_74) → Terrain_GetAngle(x, y, out_angle)
//     local_74 += puVar9[-0x1d]   (entity Z angle offset)
//     local_70 += puVar9[-0x19]   (entity X angle offset)
//     local_6c += puVar9[-0x15]   (entity Y angle offset)
//
//     // Caso especial: modelo 0x35f (863 = Gold01, el Zen del suelo)
//     if sVar6 == 0x35f:
//       n = ftol(sqrt(cantidad de Zen) / 2)  acotado a [3, 80]
//       for i in 1..n:
//         // desplazamiento en círculo tomado de RandomTable (RandomTable)
//         local_60 = {random_angle, 0, 0}
//         local_3c = {random_radius, 0, 0}
//         Matrix_BuildFromEuler(local_60, local_3c+3) → Matrix_FromEuler
//         Vector_Rotate(local_3c, local_3c+3, &local_54) → Matrix_Transform
//         offset_pos = base_pos + local_54
//         RenderPartObject(entity, class, 0, &local_74, rot, state_flags, ...)
//             → Entity_DrawAt(entity, class, 0, angle, rot, flags, ...) (trail node)
//       // restore original pos
//
//     // Main sprite draw
//     RenderPartObject(entity, class, 0, &local_74, rot, state_flags, ...)
//         → Entity_DrawAt(entity, class, 0, angle, rot, flags, ...)
//
//     // Z oscillation (when World == 10)
//     if World == 10:
//       puVar9[-0xed] += sin(local_98 + WorldTime) * 10.0f
//
//     // World-to-screen projection for UI (HP bars, name tags)
//     Camera_ProjectWorldToScreen(&pos, (int*)local_68, (int*)local_64)
//         → World_ToScreen(pos, &screen_x, &screen_y)
//     puVar9[-0xa9] = local_68[0]   (screen X)
//     puVar9[-0xa7] = local_64[0]   (screen Y)
//
//   next_entity:
//     puVar9 += 0x204
//     local_94 += 1
//     local_9c += 0x14
//     local_98 += 0x4d5
//   } while puVar9 < 0x7e908e5
//
// ── MODEL TABLE (ModelsBase) ────────────────────────────────────────────────
//
//   Stride: 0xbc (188 bytes) per class entry
//   Indexed by iVar7 (class code or remapped code):
//     0x186  = Dark Wizard (or player class remap)
//     0x3b3  = special NPC sub-type 0
//     0x3b4  = special NPC sub-type 2
//     0x35f  = Zen del suelo (dibuja N copias del modelo de moneda)
//
//   Model entry fields:
//     +0x6c  float: world X
//     +0x70  float: world Y
//     +0x74  float: world Z
//     +0x98  byte:  weapon slot (from local player)
//     +0xa0  byte:  entity flag (copied from entity[0])
//
// ── FUNCTION CROSS-REFERENCE ─────────────────────────────────────────────────
//
//   Frustum_TestSphere  → FrustumCull_2D(float *pos, float max_dist) — returns short
//   Entity_SetGravity  → Sprite_SetupAnimation(class, model_ptr)
//   BMD_Animation  → Sprite_Draw(model, flags, rot, pos_ptr, scale_ptr, anim_ptr, dir_ptr, a, b)
//   RenderPartObject  → Entity_DrawAt(entity, class, slot, angle_ptr, rot, state, byte, a, b, c, d, e)
//   RequestTerrainLight  → Terrain_GetAngle(world_x, world_y, out_angle_xyz)
//   Camera_ProjectWorldToScreen  → World_ToScreen(pos[3], out_x, out_y)
//   Matrix_BuildFromEuler  → Matrix_FromEuler(angles[3], out_mat[12])
//   Vector_Rotate  → Matrix_TransformPoint(pt, mat, out)
//   RandomTable  → RandomTable (100 ints; reparte en círculo las monedas del Zen)
//   WorldTime  → frame oscillation counter (for Z bob in sub-state 10)
//   30.0f  → Z bob amplitude constant
//   10.0f  → Z oscillation scale factor



// Entity_Render (0x005038E0) vive en src/Render_WorldHelpers.cpp.


// Entity_PrepareRender @ 0x004fc030
//
// Entity_PrepareRender — validates an entity then sets up its render state.
// Calls Calc_RenderObject (Entity_IsVisible) and, if non-zero, Draw_RenderObject
// (Entity_SetupRenderState) to configure matrices/culling for the entity.

// Entity_PrepareRender (0x004FC030) vive en src/Entity_PrepareRender.cpp.
// Aca habia una copia identica bajo el nombre Entity_PrepareRender -- mismo cuerpo, solo
// cambiaban los tipos de los parametros.  Eliminada.


// MoveCharacterClient — Entity_UpdateVisibility
// Updates one entity's visibility flag and per-frame state.
// param_1: entity pointer (float*)
// Checks active flag (byte at param_1+0), runs frustum test, then calls:
//   TestFrustrum2D  — Frustum_TestPoint2D (returns visible flag)
//   MoveMonsterClient  — update animation frame
//   MoveCharacter  — compute screen position
//   MoveCharacterVisual  — update entity state
// IDA: MoveCharacterClient (0x00454FC0)
void __cdecl MoveCharacterClient(float *param_1)
{
  undefined2 uVar1;

  if (*(char *)param_1 != '\0') {
    uVar1 = TestFrustrum2D(param_1[4] * 0.01f,param_1[5] * 0.01f,-20.0);
    AsObject(param_1)->Visible = (BYTE)uVar1;
    MoveMonsterClient(AsCharacter(param_1), AsObject(param_1));
    MoveCharacter((intptr_t)param_1);
    MoveCharacterVisual((intptr_t)param_1);
  }
  return;
}


// Entity_RenderAll_3D — Entity_TickAll  (desactivada: definición duplicada;
// la versión activa está en src/Entity_RenderAll_3D.cpp)
#if 0
void Entity_RenderAll_3D(void)
{
  char *pcVar1;
  int iVar2;
  int iVar3;
  undefined4 *puVar4;

  iVar3 = 0;
  VisibleEntityCount = 0;
  RenderExtraFlag = 0;
  iVar2 = 0;
  do {
    pcVar1 = (char *)(CharactersClient + iVar3);
    if (((pcVar1 == Hero) && ((Hero[EntityOffset(0x1c0)] & 4U) != 0)) && (SceneFlag == 5)) {
      pcVar1[EntityOffset(0x130)] = '\0';
      pcVar1[EntityOffset(0x131)] = '\0';
      pcVar1[EntityOffset(0x132)] = 'z';
      pcVar1[EntityOffset(0x133)] = 'D';
      pcVar1[EntityOffset(0x15c)] = '\0';
      pcVar1[EntityOffset(0x15d)] = '\0';
      pcVar1[EntityOffset(0x15e)] = -0x80;
      pcVar1[EntityOffset(0x15f)] = '?';
      pcVar1[EntityOffset(0x14c)] = '\0';
      pcVar1[EntityOffset(0x14d)] = '\0';
      pcVar1[EntityOffset(0x14e)] = -0x80;
      pcVar1[EntityOffset(0x14f)] = '?';
      pcVar1[EntityOffset(0x13c)] = '\0';
      pcVar1[EntityOffset(0x13d)] = '\0';
      pcVar1[EntityOffset(0x13e)] = -0x80;
      pcVar1[EntityOffset(0x13f)] = '?';
    }
    else if ((*pcVar1 != '\0') && (pcVar1[EntityOffset(0x160)] != '\0')) {
      VisibleEntityCount = VisibleEntityCount + 1;
      if ((iVar2 == SelectedCharacter) || (iVar2 == SelectedNpc)) {
        puVar4 = (undefined4 *)0x1;
      }
      else {
        puVar4 = (undefined4 *)0x0;
      }
      RenderCharacter((undefined4 *)pcVar1,(undefined4 *)pcVar1,puVar4);
    }
    iVar3 = iVar3 + CHARACTER_STRIDE;
    iVar2 = iVar2 + 1;
  } while (iVar3 < 400 * CHARACTER_STRIDE);
  return;
}
#endif  // duplicate Entity_RenderAll_3D disabled — use Entity_RenderAll_3D.cpp


// RenderBugs — RenderBugs (Entity_VisibilityCheckAll)
// Itera el pool de butterflies/effect-entities (ButterflyObjectPool, 10 entries × 0x1BC).
// Por cada entry activo: frustum test, si visible y (owner es player o type==0x330)
// llama a Entity_PrepareRender (render). Type 0x330 además spawnea sparkle.
//
// El original usa pcVar4 = pool_base + 0x160 con índices negativos
// (-0x160 = +0); aquí se indexa directo desde el base del entry.
//
// Entry layout (offsets desde base):
//   +0x000  byte   active flag
//   +0x002  short  Type (816=butterfly, 195=elf-bug, 267=MG fire, 0x330=special)
//   +0x010  float  pos.x
//   +0x014  float  pos.y
//   +0x018  float  pos.z
//   +0x0FC  DWORD  owner (entity ptr)
//   +0x160  byte   visibility flag (escrito por frustum test)
uint RenderBugs(void)
{
    // Port FIEL de IDA RenderBugs (0x00500970).
    //
    // Pool: ButterflyObjectPool (10 entries × 0x1BC = 4440 bytes).
    // Slot layout:
    //   +0     active flag (byte)
    //   +2     type code (WORD): 195=elf-bug, 267=MG fire, 816=butterfly, 0x330=special
    //   +16    pos.x (float)
    //   +20    pos.y (float)
    //   +0xFC  owner entity ptr (DWORD)
    //   +0x160 visible flag (byte)
    //
    // Logic per IDA: if active → frustum test → if visible AND (owner is
    // player [type 390] or type==816) → PrepareRender + sparkle for type 816.
    // DESVIACION: el IDA no tiene gate interno de escena (Scene_CharSelect
    // 0x523B30 L142 la llama directo); acá se limita a SceneFlag 5/4/2. El 4
    // (char-select) tiene que estar: las monturas (Uniria bug=195 / Dinorant
    // bug=267) se crean con CreateBug y se dibujan acá vía Entity_PrepareRender →
    // Draw_RenderObject.
    if (!(SceneFlag == 5 || SceneFlag == 4 || SceneFlag == 2)) return 0;

    char* base = (char*)&ButterflyObjectPool[0];
    for (int i = 0; i < 10; ++i) {
        char* slot = base + i * OBJECT_STRIDE;
        if (slot[0] == 0) continue;            // not active

        float posX = *(float*)(slot + 16);
        float posY = *(float*)(slot + 20);
        unsigned short vis = TestFrustrum2D(posX * 0.01f, posY * 0.01f, -20.0f);
        AsObject(slot)->Visible = (BYTE)(vis != 0);
        if (!vis) continue;

        intptr_t ownerPtr = (intptr_t)AsObject(slot)->Owner;
        short typeCode = *(short*)(slot + 2);

        bool ownerIsPlayer = false;
        if (ownerPtr) {
            short ownerType = *(short*)(ownerPtr + 2);
            ownerIsPlayer = (ownerType == 390);
        }

        if (ownerIsPlayer || typeCode == 0x330) {
            // 0.97.20: el pet o la montura se dibuja con el modelo propio del
            // helper puesto (catálogo); la lógica del bug sigue con el tipo vanilla.
            const int ownModel = ownerPtr ? gContentCatalog.EntityHelperModel((const void*)(uintptr_t)ownerPtr) : -1;
            const int drawModel = (ownModel >= 0) ? ownModel : typeCode;
            *(short*)(slot + 2) = (short)drawModel;
            Entity_PrepareRender((unsigned char*)slot, 0u, 0, 0);
            *(short*)(slot + 2) = typeCode;

        }
    }
    return 0;
}


// IDA: sub_503830 (0x00503830)
// BodyHeight de las piezas de armadura en el suelo: se dibujan sobre el
// esqueleto del jugador y hay que bajarlas hasta el piso.
void __cdecl Entity_SetGravity(intptr_t param_1, void* model)
{
  float bodyHeight = 0.0f;
  if (param_1 >= 624 && param_1 < 656)      bodyHeight = -156.0f;  // cascos
  else if (param_1 >= 656 && param_1 < 688) bodyHeight = -96.0f;   // armaduras
  else if (param_1 >= 688 && param_1 < 720) bodyHeight = -48.0f;   // pantalones
  else if (param_1 >= 720 && param_1 < 752) bodyHeight = -72.0f;   // guantes
  AsModel(model)->BodyHeight = bodyHeight;
}


// Entity_RenderSlotWith — Entity_RenderSlotWith
// Sets up render parameters for one entity from entity data at param_2,
// then delegates to Skeleton_Transform (model-matrix setup) and BMD__RenderBody (draw).
// param_1: render object (void*)
// param_2: entity data ptr
// param_3: LOD/flag
// param_4: alpha param (char)
// param_5: alpha scale global override
void __cdecl Entity_RenderSlotWith(void *param_1,void *param_2_v,int param_3,char param_4,int param_5)
{
  undefined *puVar1;
  intptr_t param_2 = (intptr_t)param_2_v;

  // BMD+0x44 (x86) = LightEnable: el contorno de selección se dibuja sin luz,
  // con el color de BodyLight (dorado). En x64 el offset crudo caía dentro de
  // un puntero del modelo y el contorno salía iluminado (plateado).
  AsModel(param_1)->LightEnable = 0;
  // EntityLodScale is float; param_5 is a float passed as undefined4. Reinterpret
  // the bit pattern (cast through uint) so we don't do an int→float conversion.
  *(unsigned int *)&EntityLodScale = (unsigned int)param_5;
  if (*(char *)&AsObject(param_2)->EnableBoneMatrix == '\x01') {
    puVar1 = *(undefined **)(param_2 + EntityOffset(0x114));
  }
  else {
    param_4 = '\0';
    puVar1 = (undefined*)&BoneScratchRoot;
  }
  Skeleton_Transform(param_1,reinterpret_cast<float*>(puVar1),(float *)(param_2 + EntityOffset(0x118)),(float *)(param_2 + EntityOffset(0x124)),
               (float *)(param_2 + EntityOffset(0x130)),param_4);
  BMD__RenderBody(param_1,(uint)param_3,AsObject(param_2)->Alpha,AsObject(param_2)->BlendMesh,
               AsObject(param_2)->BlendMeshLight,AsObject(param_2)->BlendMeshTexCoordU,AsObject(param_2)->BlendMeshTexCoordV,
               AsObject(param_2)->HiddenMesh,0xffffffff);
  EntityLodScale = 1.0f;   // reset LOD scale
  return;
}


// RenderPartObject — Entity_RenderFull
// Full entity render with LOD selection and double-pass for shadow/highlight.
// param_11: quality level (0/1/2/3) controlling alpha and double-draw.
// Skips if param_5 (distance) is below epsilon. Adjusts model type for
// class 0x35c by sub-class bits. Copies position/flag fields from entity
// to render object, then calls RenderPartObjectEffect for final draw.
void __cdecl
RenderPartObject(intptr_t param_1,int param_2,const PART_t* param_3,float *param_4,float param_5,uint param_6,
            byte param_7,char param_8,undefined1 param_9,char param_10,int param_11,uint param_12)
{
  void *this_;
  uint uVar1;
  undefined *puVar2;

  if (0.01f < param_5) {
    if (param_2 == 0x35c) {
      uVar1 = (int)param_6 >> 3 & 0xf;
      if (uVar1 == 0) {
        param_2 = 0x3b3;
      }
      else if (uVar1 == 2) {
        param_2 = 0x3b4;
      }
    }
    this_ = (void *)(ModelsBase + param_2 * BMD_STRIDE);
    *(undefined1 *)&((BMD*)(uintptr_t)(this_))->HideSkin = param_9;
    *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyScale = *(undefined4 *)(param_1 + 0xc);
    *(undefined1 *)&((BMD*)(uintptr_t)(this_))->ContrastEnable = *(undefined1 *)(param_1 + 0xe4);
    *(undefined1 *)&((BMD*)(uintptr_t)(this_))->LightEnable = *(undefined1 *)(param_1 + 0xdc);
    *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyOrigin[0] = *(undefined4 *)(param_1 + 0x10);
    *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyOrigin[1] = *(undefined4 *)(param_1 + 0x14);
    *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyOrigin[2] = *(undefined4 *)(param_1 + 0x18);
    EntityLodScale = 1.0f;
    if (param_11 == 3) {
      EntityLodScale = 1.4f;
    }
    else if (param_11 == 2) {
      EntityLodScale = 1.2f;
    }
    else if (param_11 == 1) {
      if (*(char *)(param_1 + 0x84) == '\x04') {
        *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0x3ca3d70a;
        *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0x3dcccccd;
      }
      else {
        *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0x3dcccccd;
        *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0x3cf5c28f;
      }
      *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 0;
      Entity_RenderSlotWith(this_,(void*)param_1,0x40,param_10,0x3f99999a);
      if (*(char *)(param_1 + 0x84) == '\x04') {
        *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0x3e23d70a;
        *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0x3f333333;
      }
      else {
        *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[0] = 0x3f333333;
        *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[1] = 0x3e4ccccd;
      }
      *(undefined4 *)&((BMD*)(uintptr_t)(this_))->BodyLight[2] = 0;
      Entity_RenderSlotWith(this_,(void*)param_1,0x40,param_10,0x3f8a3d71);
    }
    Entity_GetLightScale(param_1,reinterpret_cast<uintptr_t>(this_));
    if (param_8 == '\0') {
      puVar2 = *(undefined **)&((OBJECT*)(uintptr_t)(param_1))->BoneMatrices;
    }
    else {
      puVar2 = (undefined*)&BoneScratchRoot;
    }
    Skeleton_Transform(this_,reinterpret_cast<float*>(puVar2),(float *)(param_1 + EntityOffset(0x118)),(float *)(param_1 + EntityOffset(0x124)),
                 (float *)(param_1 + EntityOffset(0x130)),param_10);
    // DESVIACION: falda de los pants Divine del 0.99 (ver Physics/Cloth_Simulation.cpp).
    // Va aca, entre la transformacion y el dibujado, igual que en 5.2.
    DivineSkirt_Apply(AsObject(static_cast<intptr_t>(param_1)), param_2, param_3, this_);
    RenderPartObjectEffect(param_1,param_2,param_4,param_5,param_6,param_7,param_11,param_12);
  }
  return;
}

// Entity_RenderAll_3D.cpp
// Entity_RenderAll_3D @ 0x0045AB00  (51 lines, decompile completo)
//
// Itera el array global de entidades y para cada una activa y visible llama
// a Entity_UpdateRender. También aplica overrides de física al player local
// cuando está en juego (SceneFlag == 5) y tiene flag de colisión activo.
//
// ── ARRAY DE ENTIDADES ────────────────────────────────────────────────────────
//
//   Base:   CharactersClient
//   Stride: 0x394 bytes por entidad
//   Límite: iVar3 < 0x59740  → ~409 entidades máximo
//   Local player: Hero (apunta a la primera entrada del array + stride del slot)
//
// ── DECOMPILE COMPLETO ────────────────────────────────────────────────────────
//
//   void Entity_RenderAll_3D(void)
//   {
//     int iVar3 = 0;
//     VisibleEntityCount = 0;          // reset contador de entidades visibles
//     RenderExtraFlagBits = 0;          // reset flag extra
//     int iVar2 = 0;             // índice entidad
//     do {
//       char *pcVar1 = (char*)(CharactersClient + iVar3);   // puntero entidad
//
//       if (pcVar1 == Hero                       // es el player local
//        && (Hero[0x1c0] & 4) != 0              // flag de colisión/física activo
//        && SceneFlag == 5) {                         // SceneFlag == InGame
//
//         // Override de física: fuerza velocidades a valores fijos
//         // Probablemente resetea velocidad al colisionar con terreno
//         pcVar1[0x130] = '\0'; pcVar1[0x131] = '\0';
//         pcVar1[0x132] = 'z';  pcVar1[0x133] = 'D';   // float: ~0x447a0000 ≈ 1000.0f (vel X)
//         pcVar1[0x15c] = '\0'; pcVar1[0x15d] = '\0';
//         pcVar1[0x15e] = -0x80; pcVar1[0x15f] = '?';  // float: ~0x3f800000 = 1.0f (vel Y?)
//         pcVar1[0x14c] = '\0'; pcVar1[0x14d] = '\0';
//         pcVar1[0x14e] = -0x80; pcVar1[0x14f] = '?';  // float: ~0x3f800000 = 1.0f
//         pcVar1[0x13c] = '\0'; pcVar1[0x13d] = '\0';
//         pcVar1[0x13e] = -0x80; pcVar1[0x13f] = '?';  // float: ~0x3f800000 = 1.0f
//       }
//       else if (pcVar1[0] != '\0'                      // entidad activa
//             && pcVar1[0x160] != '\0') {               // entidad visible (frustum)
//
//         VisibleEntityCount += 1;                            // contador visibles
//         // Determina si es el jugador local (slot especial)
//         uint is_local = (iVar2 == SelectedCharacter || iVar2 == SelectedNpc) ? 1 : 0;
//         RenderCharacter(entity, entity, is_local);        // Entity_UpdateRender
//       }
//
//       iVar3 += 0x394;   // siguiente entidad
//       iVar2 += 1;
//     } while (iVar3 < 0x59740);
//   }
//
// ── CAMPOS DE ENTIDAD ─────────────────────────────────────────────────────────
//
//   entity[+0x00]   — byte: active flag
//   entity[+0x160]  — byte: frustum visibility (escrito por Terrain_Render)
//   entity[+0x1c0]  — uint: flags; bit 2 (0x4) = colisión/física activa
//   entity[+0x130]  — float: override velocidad A (=1000.0f cuando bit2 activo)
//   entity[+0x13c]  — float: override velocidad B (=1.0f)
//   entity[+0x14c]  — float: override velocidad C (=1.0f)
//   entity[+0x15c]  — float: override velocidad D (=1.0f)
//
// ── GLOBALS ───────────────────────────────────────────────────────────────────
//
//   CharactersClient  — base del array de entidades
//   VisibleEntityCount  — contador de entidades visibles este frame (reset aquí)
//   Hero  — puntero a la entidad del jugador local (dentro del array)
//   RenderExtraFlagBits  — flag extra (reset a 0)
//   SceneFlag  — SceneFlag (5 = InGame)
//   SelectedCharacter  — slot index A del jugador local (para identificación)
//   SelectedNpc  — slot index B del jugador local
//
// ── FUNCIÓN CROSS-REFERENCE ───────────────────────────────────────────────────
//
//   RenderCharacter  → Entity_UpdateRender(entity, entity, is_local_player)
//                   Actualiza el estado de renderizado de la entidad (animación, posición, etc.)



// IDA: Entity_RenderAll_3D (0x0045AB00)
// Iterates entity array, resets the local player's velocity fields if in InGame,
// then calls Entity_UpdateRender for each active entity.
// Defined as Entity_RenderAll_3D to match callers (Scene_Login, Scene_CharSelect, etc.).
void Entity_RenderAll_3D(void)
{
    char       *pcVar1;
    int         iVar2;   // entity slot index
    int         iVar3;   // byte offset
    undefined4 *puVar4;


    ObjectPose_BeginBatch();
    iVar3 = 0;
    VisibleEntityCount = 0;
    RenderExtraFlag = 0;
    iVar2 = 0;

    do {
        pcVar1 = (char *)(CharactersClient + iVar3);


        // DESVIACION: las branches del IDA original tienen condiciones que en nuestro
        // build nunca matchean (flag bit 2, visibility flag), así que el héroe se
        // detecta ANTES que cualquier otra cosa y se fuerza su render.
        if (pcVar1 == Hero && SceneFlag == 5 && *pcVar1 != '\0') {
            // Reset velocity / motion fields (per IDA original).
            pcVar1[EntityOffset(0x130)] = '\0'; pcVar1[EntityOffset(0x131)] = '\0';
            pcVar1[EntityOffset(0x132)] = 'z';  pcVar1[EntityOffset(0x133)] = 'D';
            pcVar1[EntityOffset(0x15c)] = '\0'; pcVar1[EntityOffset(0x15d)] = '\0';
            pcVar1[EntityOffset(0x15e)] = -0x80; pcVar1[EntityOffset(0x15f)] = '?';
            pcVar1[EntityOffset(0x14c)] = '\0'; pcVar1[EntityOffset(0x14d)] = '\0';
            pcVar1[EntityOffset(0x14e)] = -0x80; pcVar1[EntityOffset(0x14f)] = '?';
            pcVar1[EntityOffset(0x13c)] = '\0'; pcVar1[EntityOffset(0x13d)] = '\0';
            pcVar1[EntityOffset(0x13e)] = -0x80; pcVar1[EntityOffset(0x13f)] = '?';

            pcVar1[EntityOffset(0x160)] = 1;   // force visible flag
            // El 3er param de RenderCharacter es el flag de HOVER/highlight (dibuja el
            // borde de selección). El IDA pasa `(slot == SelectedCharacter || SelectedNpc)`
            // y el Hero está EXCLUIDO de esos: va 0.
            RenderCharacter((undefined4 *)pcVar1, (undefined4 *)pcVar1, (undefined4 *)0);
        } else if ((*pcVar1 != '\0') && (pcVar1[EntityOffset(0x160)] != '\0')) {
            VisibleEntityCount = VisibleEntityCount + 1;
            // is_local_player = (slot == SelectedCharacter || slot == SelectedNpc)
            puVar4 = ((iVar2 == SelectedCharacter) || (iVar2 == SelectedNpc))
                     ? (undefined4 *)0x1 : (undefined4 *)0x0;
            RenderCharacter((undefined4 *)pcVar1, (undefined4 *)pcVar1, puVar4);
        }

        iVar3 += CHARACTER_STRIDE;
        iVar2++;
    } while (iVar3 < 400 * CHARACTER_STRIDE);   // 0x59740 = 400 entities × 0x394
    ObjectPose_EndBatch();
}

// Entity_Render_3D.cpp
// Entity_Render_3D @ 0x004FC070  (667 lines, decompile completo)
//
// Función de renderizado 3D por entidad. Selecciona el tipo de partícula/efecto/spawn
// según SceneFlag + entity.type, y llama a los emitters correspondientes.
// Es en realidad un "efecto-spawn" por entidad, no dibujo directo de geometría.
//
// ── SIGNATURA ─────────────────────────────────────────────────────────────────
//
//   float * __cdecl Entity_SpawnEffects(int param_1)
//     param_1 = puntero a entidad
//
// ── SETUP INICIAL ─────────────────────────────────────────────────────────────
//
//   this = ModelsBase + entity[+2] * 0xbc    → model data para la clase de entidad
//   fVar14 = (rand() % 30 + 70) * g_TileScale  → tamaño base aleatorio [70-99] × tile_scale
//
// ── SWITCH PRINCIPAL: World ──────────────────────────
//
//   case 0 (login/connecting):
//     switch entity.type (*(short*)(param_1+2)):
//       0x38 (type 56 — portal/gate):
//         local_24 = fVar14 * 0.804f, local_20 = fVar14 * 0.25f
//         local_1c = fVar14 * 0.36f,  local_30 = fVar14 * 0.5f
//         BMD_TransformPosition(model, &EffectPortalBoneA, offset, &local_18, '\0')  → Bone_GetTransform
//         WorldEffects_AddSprite(0x47e, &local_18, 0.5f, &local_24, entity, 0, 0) → Particle_Spawn(0x47e=fire)
//         BMD_TransformPosition(model, &BoneScratchPortalB, offset, &local_18, '\0')
//         WorldEffects_AddSprite(0x47e, ...)
//
//       0x69 (type 105 — NPC with random behavior):
//         entity[+0x68] = 1.0f (scale)
//         entity[+0x70] = -(ftol() % 1000) * scale  (Y offset cycling)
//         if rand()&1 == 0:
//           Two calls BMD_TransformPosition + Particle_Spawn(0x4c4, ...) — spawn smoke/dust effect
//           (offsets: local_c.y = -20.0 for low, -80.0 for high puff)
//
//       0x67 (type 103 — weapon spark check):
//         Lookup animation frame from model table at model[+0x30]+param_4*0x10+8
//         If current anim frame == expected: if rand()&0x1f==0:
//           SetAction(entity, 1) or SetAction(entity, 0)
//           → Entity_SetWeaponEffect(entity, trail_enable)
//
//   case 2 (in-world):
//     switch entity.type:
//       0x64 (type 100 — player character in world):
//         local_24 = fVar14, local_20 = fVar14
//         local_c = {0, 0, 150.0}
//         local_30 = ftol() % 360 (random rotation angle)
//         BMD_TransformPosition(model, &BoneScratchRoot, offset, &local_18, '\0')
//         WorldEffects_AddSprite(0x4a7, &local_18, 3.04f, &local_24, entity, angle, 0)  → fire spark
//         WorldEffects_AddSprite(0x4a7, &local_18, 3.04f, &local_24, entity, -angle, 0) → mirror spark
//
//   case 3 (char select):
//     switch entity.type:
//       1: 3 bone transforms + WorldEffects_AddSprite(0x47e, ..., 0.5f) ×3 — 3 fire jets (gate)
//       9: BMD_TransformPosition + fVar14=1.5 → single fire + Particle_Spawn
//       0x11: 4 bone transforms + WorldEffects_AddSprite(0x47e, ..., 1.0f) ×4 + fVar14=1.0
//       0x23: BMD_TransformPosition + WorldEffects_AddSprite(0x47e, ..., 1.5f) → 1 fire
//       0x27 (type 39 — special portal with sparks):
//         2× WorldEffects_AddSprite(0x4a7) rotating sparks
//         Loop 4 bone nodes: BMD_TransformPosition + WorldEffects_AddSprite(0x47e, ..., 1.0f)
//         if rand()&7==0: Particle_Spawn(0x4ce, ...) ×2  → spawn extra effects
//         if rand()&7==0: 8 iterations of Joint_Create(0x4e9, ...) → particle burst
//       ... (667 líneas totales, continúa con más tipos)
//
// ── FUNCIONES IDENTIFICADAS ───────────────────────────────────────────────────
//
//   BMD_TransformPosition  → Bone_GetWorldTransform(model, bone_ptr, offset_xyz, out_mat, flag)
//                   Obtiene la transformación en espacio mundo de un hueso del modelo.
//                   bone_ptr = puntero a datos de hueso (en sección de datos 0x069xxxxx)
//
//   CreateSprite  → Particle_Spawn(type, bone_mat, scale, rgb_ptr, entity, angle, flag)
//                   Crea una partícula en la posición del hueso.
//                   type: 0x47e=fuego/llama, 0x4a7=chispa lineal, 0x4ce=humo, 0x4e9=burst
//
//   Particle_Spawn  → Effect_Spawn(type, bone_mat, pos_ptr, size_ptr, flag, alpha, mode)
//                   Crea un efecto visual (no partícula) — humo, resplandor, etc.
//
//   Joint_Create  → Burst_Spawn(type, mat, mat2, angle_ptr, flag1, flag2, speed, dir, mode)
//                   Explosión/burst de partículas en N direcciones.
//
//   SetAction  → Entity_SetWeaponEffect(entity, enable)
//                   Activa/desactiva el efecto de trail de arma.
//
//   _rand         → MSVC rand() — usado para variación aleatoria de efectos
//   __ftol        → float-to-long (conversión para ángulos discretos)
//
// ── DATOS DE HUESOS (sección 0x069xxxxx) ─────────────────────────────────────
//
//   BoneScratchRoot  — hueso raíz (posición base entidad)
//   BoneScratchSecA  — hueso secundario A
//   BoneScratchSecB  — hueso secundario B
//   BoneScratchTertiary  — hueso terciario
//   BoneScratchQuaternary  — hueso cuaternario
//   EffectBoneD  — hueso D
//   EffectFireBoneA  — hueso fuego A
//   BoneScratchFireB  — hueso fuego B
//   BoneScratchFireC  — hueso fuego C
//   EffectFireBoneD  — hueso fuego D
//   EffectPortalBoneA  — hueso portal A
//   BoneScratchPortalB  — hueso portal B
//   EffectPortalBoneC  — hueso portal C
//   EffectPortalBoneArr..0x69716cd — array de 4 huesos portal (stride 0x30, loop)
//
// ── NOTA ARQUITECTURAL ────────────────────────────────────────────────────────
//
//   Esta función NO dibuja geometría directamente: spawna partículas/efectos
//   asociados a la entidad (fuego de antorchas, chispas de portales, humo, etc.).
//   El nombre Entity_Render_3D es engañoso; en realidad es Entity_SpawnEffects.
//   Los 667 líneas son principalmente switch/case por (World, entity.type).


// IDA: Entity_SpawnEffects (0x004FC070)
// DESVIACION: sólo se llama desde WorldEffects_Tick, con huesos SIM frescos.
// Emite partículas/joints y publica sprites; el draw reproduce esa muestra.
// Switch principal: World × entity.type.
float * __cdecl Entity_SpawnEffects(intptr_t param_1)
{
    void     *pModel;
    float     fVar14;
    int       iVar2, iVar7;
    int       entityType;
    float    *pfVar3;
    uint      uVar4;
    intptr_t      randomRemainder;
    unsigned short uVar5;
    float    *pfVar6, *pfVar12, *pfVar13, *pfVar15, *pfVar16, *pfVar17;
    bool      bVar8;
    float10   fVar9;
    longlong  lVar10;
    ulonglong uVar11;
    byte      bVar18;
    float     local_30;
    // local_24/20/1c son slots CONSECUTIVOS del frame original y varios sitios
    // pasan `&local_24` como el vec3 de Light a CreateSprite / Particle_Spawn.
    // Como escalares sueltos MSVC no garantiza contiguidad y los canales G y B
    // salian de basura (mismo patron que las nubes de Icarus, y que ya mordio en
    // Weather_Update, MoveJoint y CreateJoint).
    float     __lt[3] = { 0.0f, 0.0f, 0.0f };
    float    &local_24 = __lt[0], &local_20 = __lt[1], &local_1c = __lt[2];
    // Many paths pass &local_18 as if it were a contiguous float[3]
    // to TransformPosition / CreateSprite / Particle_Spawn. Keep the original
    // names as aliases over a real 3-float buffer so world positions are stable.
    // DESVIACION: valor inicial explícito para no heredar residuos del render.
    float     local_pos_buf[3] = {};
    #define local_18 local_pos_buf[0]
    #define local_14 local_pos_buf[1]
    #define local_10 local_pos_buf[2]
    float     local_c[3];
    float     local_light_rgb[3];

    pModel = (void *)(ModelsBase + *(short *)(param_1 + 2) * BMD_STRIDE);
    iVar2  = _rand();
    fVar14 = (float)(iVar2 % 0x1e + 0x46) * 0.01f;

    // Login scene special-case: SceneFlag==2, entity type 0x3c.
    if ((SceneFlag == 2) && (*(short *)(param_1 + 2) == 0x3c)) {
        local_light_rgb[0] = fVar14;
        local_light_rgb[1] = fVar14 * 0.5f;
        local_light_rgb[2] = fVar14 * 0.2f;
        local_c[0] = 0.0f; local_c[1] = 0.0f; local_c[2] = 0.0f;
        // translate=0 (fiel al IDA Entity_SpawnEffects): la bone matrix ya está en
        // world-space. El barco tiene 2 antorchas (bones c1c/c4c).
        BMD_TransformPosition(pModel, (float *)&EffectFireBoneA, local_c, &local_18, '\0');
        WorldEffects_AddSprite(0x47e, &local_18, 1.0f, local_light_rgb, param_1, 0, 0);
        BMD_TransformPosition(pModel, (float *)&BoneScratchFireB, local_c, &local_18, '\0');
        WorldEffects_AddSprite(0x47e, &local_18, 1.0f, local_light_rgb, param_1, 0, 0);
    }

    local_c[0] = 0.0f; local_c[1] = 0.0f; local_c[2] = 0.0f;
    pfVar3 = (float *)(intptr_t)gMapManager.GetCurrentMap();

    switch (gMapManager.GetCurrentMap()) {
    // ── case 0: login / connecting ────────────────────────────────────────────
    case 0:
        pfVar3 = (float *)(intptr_t)*(short *)(param_1 + 2);
        if (pfVar3 == (float *)0x38) {
            // Type 56 — portal gate: two fire jets from bone data
            local_30 = fVar14 * 5.0f;
            local_24 = fVar14 * 0.6f;
            local_20 = fVar14 * 0.3f;
            local_1c = fVar14 * 0.1f;
            BMD_TransformPosition(pModel, (float *)&EffectPortalBoneA, &local_18, local_c, '\0');
            float fSave = local_30;
            WorldEffects_AddSprite(0x47e, local_c, local_30, &local_24, param_1, 0, 0);
            BMD_TransformPosition(pModel, (float *)&BoneScratchPortalB, &local_18, local_c, '\0');
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x47e, local_c, fSave, &local_24, param_1, 0, 0);
            return pfVar3;
        }
        if (pfVar3 == (float *)0x69) {
            // Type 105 — NPC: Y-offset scroll + random smoke puffs (50% chance)
            *(undefined4 *)(param_1 + 0x68) = 0x3f800000;
            lVar10 = (longlong)WorldTime;   // IDA: (-(std::int64_t)WorldTime % 1000) * 0.001
            *(float *)(param_1 + 0x70) = (float)(-(int)lVar10 % 1000) * SinFreqWorldTime;
            uVar4 = _rand();
            randomRemainder = uVar4 & 0x80000001;
            if ((int)randomRemainder < 0)
                randomRemainder = ((randomRemainder - 1U | 0xfffffffe) + 1);
            pfVar3 = (float *)randomRemainder;
            if (randomRemainder == 0) {
                // Low puff: y=-20
                uVar4 = _rand() & 0x8000001f;
                if ((int)uVar4 < 0) uVar4 = (uVar4 - 1 | 0xffffffe0) + 1;
                local_c[1] = -20.0f;
                local_c[0] = (float)(int)(uVar4 - 0x10);
                uVar4 = _rand() & 0x8000001f;
                if ((int)uVar4 < 0) uVar4 = (uVar4 - 1 | 0xffffffe0) + 1;
                local_c[2] = (float)(int)(uVar4 - 0x10);
                BMD_TransformPosition(pModel, (float *)&BoneScratchSecA, local_c, &local_18, '\0');
                Particle_Spawn(0x4c4, &local_18, (float *)(param_1 + 0x1c), (float *)(param_1 + 0xe8), 0, 1.0f, 0);
                // High puff: y=-80
                uVar4 = _rand() & 0x8000001f;
                if ((int)uVar4 < 0) uVar4 = (uVar4 - 1 | 0xffffffe0) + 1;
                local_c[1] = -80.0f;
                local_c[0] = (float)(int)(uVar4 - 0x10);
                uVar4 = _rand() & 0x8000001f;
                if ((int)uVar4 < 0) uVar4 = (uVar4 - 1 | 0xffffffe0) + 1;
                local_c[2] = (float)(int)(uVar4 - 0x10);
                BMD_TransformPosition(pModel, (float *)&BoneScratchTertiary, local_c, &local_18, '\0');
                pfVar3 = (float *)(intptr_t)Particle_Spawn(0x4c4, &local_18, (float *)(param_1 + 0x1c), (float *)(param_1 + 0xe8), 0, 1.0f, 0);
                return pfVar3;
            }
        }
        break;

    // ── case 2: in-world ──────────────────────────────────────────────────────
    case 2:
        pfVar3 = (float *)(intptr_t)*(short *)(param_1 + 2);
        if (pfVar3 == (float *)0x64) {
            // Type 100 — player: rotating spark pair at z=150
            local_24 = fVar14; local_20 = fVar14; local_1c = fVar14;
            uVar11 = (longlong)(WorldTime * 0.1f);   // IDA: (int)(std::int64_t)(WorldTime*0.1) % 360
            local_c[0] = 0.0f; local_c[1] = 0.0f; local_c[2] = 150.0f;
            local_30 = (float)(int)((longlong)((ulonglong)(uint)((int)uVar11 >> 0x1f) << 0x20
                                               | uVar11 & 0xffffffff) % 0x168);
            BMD_TransformPosition(pModel, (float *)&BoneScratchRoot, local_c, &local_18, '\0');
            WorldEffects_AddSprite(0x4a7, &local_18, 2.5f,&local_24, param_1,  local_30, 0);
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x4a7, &local_18, 2.5f,&local_24, param_1, -local_30, 0);
            return pfVar3;
        }
        // Type 103 — weapon spark trigger (once per anim cycle, 1/32 chance)
        if ((pfVar3 == (float *)0x67) &&
            (pfVar3 = (float *)(intptr_t)(*(short *)((intptr_t)AsObject(param_1)->CurrentAction * sizeof(ModelAnimationAction) + 8
                                           + (intptr_t)AsModel(pModel)->Actions) + -1),
             (float *)(intptr_t)*(short *)(static_cast<unsigned char*>(pModel) + 0xa8 + BMD_FIELD_SHIFT) == pfVar3))
        {
            uVar4 = _rand() & 0x8000001f;
            bVar8 = (uVar4 == 0);
            if ((int)uVar4 < 0) bVar8 = ((uVar4 - 1 | 0xffffffe0) == 0xffffffff);
            if (bVar8) { pfVar3 = (float *)SetAction(AsObject(param_1), 1); return pfVar3; }
            pfVar3 = (float *)SetAction(AsObject(param_1), 0);
            return pfVar3;
        }
        break;

    // ── case 3: char-select scene ─────────────────────────────────────────────
    case 3:
        pfVar3 = (float *)(intptr_t)(*(short *)(param_1 + 2) + -1);
        switch (*(short *)(param_1 + 2)) {
        case 1:
            local_24 = fVar14 * 0.4f;
            local_20 = fVar14 * 0.7f;
            local_1c = fVar14;
            BMD_TransformPosition(pModel, (float *)&BoneScratchSlot060, local_c, &local_18, '\0');
            WorldEffects_AddSprite(0x47e, &local_18, 0.5f,&local_24, param_1, 0, 0);
            BMD_TransformPosition(pModel, (float *)&BoneScratchTertiary, local_c, &local_18, '\0');
            WorldEffects_AddSprite(0x47e, &local_18, 0.5f,&local_24, param_1, 0, 0);
            BMD_TransformPosition(pModel, (float *)&BoneScratchQuaternary, local_c, &local_18, '\0');
            fVar14 = 0.5f;
            break;
        case 9:
            local_24 = fVar14 * 0.4f;
            local_20 = fVar14 * 0.7f;
            local_1c = fVar14;
            BMD_TransformPosition(pModel, (float *)&BoneScratchSecA, local_c, &local_18, '\0');
            fVar14 = 1.5f;
            break;
        case 0x11:
            local_24 = fVar14 * 0.4f;
            local_20 = fVar14 * 0.7f;
            local_1c = fVar14;
            BMD_TransformPosition(pModel, (float *)&BoneScratchTertiary, local_c, &local_18, '\0');
            WorldEffects_AddSprite(0x47e, &local_18, 1.0f,&local_24, param_1, 0, 0);
            BMD_TransformPosition(pModel, (float *)&EffectBoneD, local_c, &local_18, '\0');
            WorldEffects_AddSprite(0x47e, &local_18, 1.0f,&local_24, param_1, 0, 0);
            BMD_TransformPosition(pModel, (float *)&BoneScratchFireC, local_c, &local_18, '\0');
            WorldEffects_AddSprite(0x47e, &local_18, 1.0f,&local_24, param_1, 0, 0);
            BMD_TransformPosition(pModel, (float *)&EffectFireBoneD, local_c, &local_18, '\0');
            pfVar3 = &local_18;
            fVar14 = 1.0f;
            goto LAB_004fc55a;
        case 0x23:
            local_24 = fVar14 * 0.4f;
            local_20 = fVar14 * 0.7f;
            local_1c = fVar14;
            BMD_TransformPosition(pModel, (float *)&BoneScratchSecB, local_c, &local_18, '\0');
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x47e, &local_18, 1.5f,&local_24, param_1, 0, 0);
            return pfVar3;
        case 0x27:
            // Special portal: 2 rotating sparks + 4-bone fire loop + optional burst
            local_24 = fVar14 * 0.4f;
            local_20 = fVar14 * 0.8f;
            local_1c = fVar14;
            uVar11 = (longlong)(WorldTime * 0.1f);   // IDA: (int)(std::int64_t)(WorldTime*0.1) % 360
            local_30 = (float)(int)((longlong)((ulonglong)(uint)((int)uVar11 >> 0x1f) << 0x20
                                               | uVar11 & 0xffffffff) % 0x168);
            BMD_TransformPosition(pModel, (float *)&BoneScratchPortalB, local_c, &local_18, '\0');
            WorldEffects_AddSprite(0x4a7, &local_18, 1.0f,&local_24, param_1,  local_30, 0);
            WorldEffects_AddSprite(0x4a7, &local_18, 1.0f,&local_24, param_1, -local_30, 0);
            local_24 = 1.0f; local_20 = 1.0f; local_1c = 1.0f;
            // El bound del original `< 0x69716cd` es una dirección absoluta del binario
            // (= &EffectPortalBoneArr + 0xC1); EffectPortalBoneArr es un macro a g_BoneScratch en
            // nuestro build, así que se itera por cantidad: 4 huesos de portal, stride 0x30.
            pfVar3 = (float *)&EffectPortalBoneArr;
            for (int boneIdx = 0; boneIdx < 4; ++boneIdx, pfVar3 += 0xc) {
                BMD_TransformPosition(pModel, pfVar3, local_c, &local_18, '\0');
                WorldEffects_AddSprite(0x47e, &local_18, 1.0f,&local_24, param_1, 0, 0);
                uVar4 = _rand() & 0x8000001f;
                bVar8 = (uVar4 == 0);
                if ((int)uVar4 < 0) bVar8 = ((uVar4 - 1 | 0xffffffe0) == 0xffffffff);
                if (bVar8) {
                    Particle_Spawn(0x4ce, &local_18, (float *)(param_1 + 0x1c), &local_24, 0, 1.0f, 0);
                    Particle_Spawn(0x4ce, &local_18, (float *)(param_1 + 0x1c), &local_24, 1, 1.0f, 0);
                }
            }
            BMD_TransformPosition(pModel, (float *)&EffectPortalBoneC, local_c, &local_18, '\0');
            uVar4 = _rand() & 0x80000007;
            randomRemainder = uVar4;
            if ((int)randomRemainder < 0) randomRemainder = ((randomRemainder - 1U | 0xfffffff8) + 1);
            pfVar3 = (float *)randomRemainder;
            if (randomRemainder == 0) {
                iVar2 = 8;
                do {
                    iVar7 = _rand();
                    float angle[3] = {(float)(iVar7 % 0x3c + 0x3c), 140.0f, 0.0f};
                    iVar7 = _rand();
                    angle[2] = (float)(iVar7 % 0x1e);
                    pfVar3 = (float *)Joint_Create(0x4e9, &local_18, &local_18, angle, 0, 0, 10.0f, -1, 0);
                    iVar2--;
                } while (iVar2 != 0);
                return pfVar3;
            }
            goto switchD_004fc1a7_caseD_1;
        default:
            goto switchD_004fc1a7_caseD_1;
        }
        pfVar3 = &local_18;
        goto LAB_004fc55a;

    // ── case 4: in-world variant ──────────────────────────────────────────────
    case 4:
        pfVar3 = (float *)(intptr_t)*(short *)(param_1 + 2);
        entityType = *(short *)(param_1 + 2);
        if (entityType > 0x12 && entityType < 0x15) {
            if (*(short *)(param_1 + 2) == 0x13) {
                uVar5 = 0x4f0; local_1c = 0.0f;
                local_24 = fVar14; local_20 = 0.2f;
            } else {
                local_24 = fVar14 * 0.4f;
                uVar5 = 0x4a7; local_1c = fVar14; local_20 = 0.8f;
            }
            local_20 = fVar14 * local_20;
            uVar11 = (longlong)(WorldTime * 0.1f);   // IDA: (int)(std::int64_t)(WorldTime*0.1) % 360
            local_30 = (float)(int)((longlong)((ulonglong)(uint)((int)uVar11 >> 0x1f) << 0x20
                                               | uVar11 & 0xffffffff) % 0x168);
            BMD_TransformPosition(pModel, (float *)&SpriteAnchorPosA, local_c, &local_18, '\0');
            float fAngle1 = local_30;
            float fAngleN = -local_30;
            WorldEffects_AddSprite(uVar5, &local_18, 0.3f,&local_24, param_1, local_30,  0);
            WorldEffects_AddSprite(uVar5, &local_18, 0.3f,&local_24, param_1, fAngleN,   0);
            BMD_TransformPosition(pModel, (float *)&SpriteAnchorPosB, local_c, &local_18, '\0');
            WorldEffects_AddSprite(uVar5, &local_18, 0.3f,&local_24, param_1, fAngle1,   0);
            WorldEffects_AddSprite(uVar5, &local_18, 0.3f,&local_24, param_1, fAngleN,   0);
            BMD_TransformPosition(pModel, (float *)&SpriteAnchorPosC, local_c, &local_18, '\0');
            WorldEffects_AddSprite(uVar5, &local_18, 1.5f,&local_24, param_1, fAngle1,   0);
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(uVar5, &local_18, 1.5f,&local_24, param_1, fAngleN, 0);
        } else if (pfVar3 == (float *)0x28) {
            local_24 = fVar14; local_20 = fVar14; local_1c = fVar14;
            uVar11 = (longlong)(WorldTime * 0.1f);   // IDA: (int)(std::int64_t)(WorldTime*0.1) % 360
            local_c[0] = 0.0f; local_c[1] = 0.0f; local_c[2] = 260.0f;
            local_14 = *(float *)(param_1 + 0x14);
            local_30 = (float)(int)((longlong)((ulonglong)(uint)((int)uVar11 >> 0x1f) << 0x20
                                               | uVar11 & 0xffffffff) % 0x168);
            local_18 = *(float *)(param_1 + 0x10);
            local_10 = *(float *)(param_1 + 0x18) + 260.0f;
            WorldEffects_AddSprite(0x4a7, &local_18, 2.5f,&local_24, param_1,  local_30, 0);
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x4a7, &local_18, 2.5f,&local_24, param_1, -local_30, 0);
        }
        // fallthrough to case 6
    case 6:
        if (*(short *)(param_1 + 2) == 9) {
            local_24 = fVar14 * 0.6f;
            local_20 = fVar14 * 0.3f;
            local_1c = fVar14 * 0.1f;
            // IDA pasa como entrada `Position`, que en este camino nadie
            // inicializó; en el binario ese lugar del stack vale cero.  Acá
            // era basura y el resplandor de la antorcha (Lost Tower, mapa 6)
            // nacía en cualquier lado.
            local_pos_buf[0] = 0.0f; local_pos_buf[1] = 0.0f; local_pos_buf[2] = 0.0f;
            BMD_TransformPosition(pModel, (float *)&BoneScratchSecA, &local_18, local_c, '\0');
            fVar14 = fVar14 * 5.0f;
            pfVar3 = local_c;
LAB_004fc55a:
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x47e, pfVar3, fVar14, &local_24, param_1, 0, 0);
            return pfVar3;
        }
        break;

    // ── case 8: various special types ─────────────────────────────────────────
    case 8:
        pfVar3 = (float *)(intptr_t)*(short *)(param_1 + 2);
        entityType = *(short *)(param_1 + 2);
        switch (entityType) {
        case 0:
            fVar9 = (float10)fsin((float10)WorldTime * (float10)ZBobFreq);
            fVar9 = fVar9 * (float10)0.3f + (float10)0.7f;
            local_24 = (float)(fVar9 * (float10)0.588235259f);
            local_20 = (float)fVar9; local_1c = (float)fVar9;
            BMD_TransformPosition(pModel, (float *)&BoneScratchQuaternary, local_c, &local_18, '\0');
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x498, &local_18, (float)fVar9 * 5.0f, &local_24, param_1, 0, 0);
            return pfVar3;
        case 0x3c:
            if (*(int *)(param_1 + 0x58) != -2) {
                iVar2 = 0x14;
                do {
                    pfVar3 = (float *)(intptr_t)Particle_Spawn(0x4c4, (float *)(param_1 + 0x10), (float *)(param_1 + 0x1c), (float *)(param_1 + 0xe8), 6, *(float *)(param_1 + 0xc), 0);
                } while (--iVar2 != 0);
            }
            *(undefined4 *)(param_1 + 0x58) = 0xfffffffe;
            return pfVar3;
        case 0x3f:
            fVar9 = (float10)fsin(((float10)*(float *)(param_1 + 0x24) * (float10)5.0f
                                   + (float10)WorldTime) * (float10)ZBobFreq);
            fVar9 = fVar9 * (float10)0.3f + (float10)0.7f;
            local_24 = (float)(fVar9 * (float10)0.588235259f);
            local_20 = (float)fVar9; local_1c = (float)fVar9;
            BMD_TransformPosition(pModel, (float *)&BoneScratchSlot060, local_c, &local_18, '\0');
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x597, &local_18, (float)fVar9 * 1.5f, &local_24, param_1, 0, 0);
            return pfVar3;
        case 0x40:
            fVar9 = (float10)fsin(((float10)*(float *)(param_1 + 0x24) * (float10)5.0f
                                   + (float10)WorldTime) * (float10)ZBobFreq);
            fVar14 = (float)(fVar9 * (float10)0.3f + (float10)0.7f);
            local_20 = fVar14 * 0.32f;
            local_24 = fVar14; local_1c = local_20;
            BMD_TransformPosition(pModel, (float *)&BoneScratchSlot060, local_c, &local_18, '\0');
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x597, &local_18, fVar14 * 1.5f, &local_24, param_1, 0, 0);
            return pfVar3;
        case 0x46:
            *(undefined4 *)(param_1 + 0x58) = 0xfffffffe;
            iVar2 = _rand();
            if (iVar2 % 5 == 0) {
                pfVar3 = (float *)(intptr_t)Particle_Spawn(0x4c4, (float *)(param_1 + 0x10), (float *)(param_1 + 0x1c), (float *)(param_1 + 0xe8), 7, *(float *)(param_1 + 0xc), 0);
                return pfVar3;
            }
            break;
        case 0x4c:
            *(undefined4 *)(param_1 + 0x58) = 0xfffffffe;
            uVar11 = (longlong)WorldTime;   // IDA: (std::int64_t)WorldTime % 5000 > 4500
            uVar11 = (ulonglong)(uint)((int)uVar11 >> 0x1f) << 0x20 | uVar11 & 0xffffffff;
            if (0x1194 < (int)((longlong)uVar11 % 5000)) {
                pfVar3 = (float *)(intptr_t)Particle_Spawn(0x4c4, (float *)(param_1 + 0x10), (float *)(param_1 + 0x1c), (float *)(param_1 + 0xe8), 4, *(float *)(param_1 + 0xc), 0);
                return pfVar3;
            }
            break;
        case 0x53:
            *(undefined4 *)(param_1 + 0x58) = 0xfffffffe;
            lVar10 = (longlong)(*(float *)(param_1 + 0x24));   // IDA: 10 * (std::int64_t)*(float*)(o+36)
            iVar7 = (int)lVar10 * 10;
            uVar11 = (longlong)WorldTime;   // IDA: (std::int64_t)WorldTime % 10000
            iVar2 = (int)((longlong)((ulonglong)(uint)((int)uVar11 >> 0x1f) << 0x20 | uVar11 & 0xffffffff) % 10000);
            if (((int)(iVar7 + 0xdac) < iVar2) && (iVar2 < iVar7 + 4000)) {
                pfVar13 = (float *)(param_1 + 0xe8);
                pfVar6  = (float *)(param_1 + 0x1c);
                pfVar12 = (float *)(param_1 + 0x10);
                local_24 = 1.0f; local_20 = 1.0f; local_1c = 1.0f;
                Particle_Spawn(0x4c4, pfVar12, pfVar6, pfVar13, 8, *(float *)(param_1 + 0xc), 0);
                iVar2 = _rand();
                if (iVar2 % 3 == 0) {
                    uVar4 = _rand() & 0x8000007f;
                    if ((int)uVar4 < 0) uVar4 = (uVar4 - 1 | 0xffffff80) + 1;
                    local_18 = (float)(int)(uVar4 - 0x40) + *pfVar12;
                    uVar4 = _rand() & 0x8000007f;
                    if ((int)uVar4 < 0) uVar4 = (uVar4 - 1 | 0xffffff80) + 1;
                    local_10 = *(float *)(param_1 + 0x18);
                    local_14 = (float)(int)(uVar4 - 0x40) + *(float *)(param_1 + 0x14);
                    Particle_Spawn(0x4c4, &local_18, pfVar6, pfVar13, 4, *(float *)(param_1 + 0xc) * HalfScale, 0);
                    bVar18 = 0;
                    pfVar17 = (float *)0x0; pfVar16 = (float *)0xffffffff;
                    pfVar15 = (float *)0x0; pfVar3  = (float *)0x0;
                    uVar4 = _rand() & 0x80000001;
                    if ((int)uVar4 < 0) uVar4 = (uVar4 - 1 | 0xfffffffe) + 1;
                    pfVar3 = (float*)CreateEffect(uVar4 + 0xc5, pfVar12, pfVar6, pfVar13, pfVar3, pfVar15, pfVar16, pfVar17, bVar18);
                    return pfVar3;
                }
            }
            break;
        }
        break;

    // ── case 9: sub-type 2 (entity type 2) — slash trails ────────────────────
    case 9:
        pfVar3 = (float *)(intptr_t)(*(short *)(param_1 + 2) + -2);
        if (pfVar3 == (float *)0x0) {
            local_24 = 1.0f; local_20 = 1.0f; local_1c = 1.0f;
            local_c[0] = -15.0f; local_c[1] = 0.0f; local_c[2] = 0.0f;
            uVar4 = _rand() & 0x80000003;
            bVar8 = (uVar4 == 0);
            if ((int)uVar4 < 0) bVar8 = ((uVar4 - 1 | 0xfffffffc) == 0xffffffff);
            if (bVar8) {
                BMD_TransformPosition(pModel, (float *)&BoneScratchSlot450, local_c, &local_18, '\0');
                Particle_Spawn(0x68, &local_18, (float *)(param_1 + 0x1c), &local_24, 0, 1.0f, 0);
            }
            uVar4 = _rand() & 0x80000003;
            bVar8 = (uVar4 == 0);
            if ((int)uVar4 < 0) bVar8 = ((uVar4 - 1 | 0xfffffffc) == 0xffffffff);
            if (bVar8) {
                BMD_TransformPosition(pModel, (float *)&SpriteAnchorPosD, local_c, &local_18, '\0');
                Particle_Spawn(0x68, &local_18, (float *)(param_1 + 0x1c), &local_24, 0, 1.0f, 0);
            }
            local_c[0] = -15.0f; local_c[1] = 0.0f; local_c[2] = 0.0f;
            BMD_TransformPosition(pModel, (float *)&BoneScratchSlot450, local_c, &local_18, '\0');
            pfVar3 = (float *)(intptr_t)Particle_Spawn(0x68, &local_18, (float *)(param_1 + 0x1c), &local_24, 0, 1.0f, 0);
            return pfVar3;
        }
        break;

    // ── case 0xa: skill particle emitters (types 0–5, 0xa) ───────────────────
    case 0xa:
        pfVar3 = (float *)(intptr_t)*(short *)(param_1 + 2);
        entityType = *(short *)(param_1 + 2);
        switch (entityType) {
        case 0: case 1: case 2: {
            if (*(int *)(param_1 + 0x58) != -2) {
                // IDA pasa `Angle` (reusado como Light) = (0.1, 0.1, 0.1) a
                // Particle_Spawn. Estaban como tres escalares sueltos y se pasaba
                // &loc30 como vec3: sin contiguidad garantizada los canales G y B
                // salian de basura — las nubes de Icarus se veian verdes y magenta.
                float loc30[3] = { 0.1f, 0.1f, 0.1f };
                int nIter = 0x14;
                do { pfVar3 = (float *)(intptr_t)Particle_Spawn(0x4f4, (float *)(param_1 + 0x10), (float *)(param_1 + 0x1c), loc30, (int)*(short *)(param_1 + 2), *(float *)(param_1 + 0xc), param_1); } while (--nIter);
            }
            *(undefined4 *)(param_1 + 0x58) = 0xfffffffe;
            return pfVar3;
        }
        case 3: case 4: case 5: {
            if (*(int *)(param_1 + 0x58) != -2) {
                // IDA pasa `Angle` (reusado como Light) = (0.1, 0.1, 0.1) a
                // Particle_Spawn. Estaban como tres escalares sueltos y se pasaba
                // &loc30 como vec3: sin contiguidad garantizada los canales G y B
                // salian de basura — las nubes de Icarus se veian verdes y magenta.
                float loc30[3] = { 0.1f, 0.1f, 0.1f };
                int nIter = 10;
                do { pfVar3 = (float *)(intptr_t)Particle_Spawn(0x4f4, (float *)(param_1 + 0x10), (float *)(param_1 + 0x1c), loc30, (int)*(short *)(param_1 + 2), *(float *)(param_1 + 0xc), param_1); } while (--nIter);
            }
            *(undefined4 *)(param_1 + 0x58) = 0xfffffffe;
            return pfVar3;
        }
        case 0xa:
            local_c[0] = 0.0f; local_c[1] = 0.0f; local_c[2] = 0.0f;
            BMD_TransformPosition(pModel, (float *)&BoneScratchSecB, local_c, &local_18, '\0');
            local_24 = 1.0f; local_20 = 1.0f; local_1c = 1.0f;
            pfVar3 = (float *)(intptr_t)Particle_Spawn(0x47e, &local_18, (float *)(param_1 + 0x1c), &local_24, 0, 1.0f, 0);
            return pfVar3;
        }
        break;

    // ── cases 0xb–0x10: misc particle types ──────────────────────────────────
    case 0xb: case 0xc: case 0xd: case 0xe: case 0xf: case 0x10:
        iVar2 = (int)*(short *)(param_1 + 2);
        if (iVar2 == 0xb) {
            // IDA 0x004FC070: Angle[0] contiene bytes {1,2,4,6}; los tres
            // bytes siguientes son {9,10,11}. No son un float sin inicializar.
            const unsigned char waveBones[7] = {1, 2, 4, 6, 9, 10, 11};
            iVar7 = 0;
            fVar9 = (float10)fsin(((float10)*(float *)(param_1 + 0x24) * (float10)20.0f
                                   + (float10)WorldTime) * (float10)SinFreqWorldTime);
            fVar9 = (fVar9 + (float10)1.0f) * (float10)HalfScale;
            local_24 = (float)fVar9;
            local_20 = (float)(fVar9 * (float10)HalfScale);
            do {
                local_c[0] = 0.0f; local_c[1] = 0.0f; local_c[2] = 2.0f;
                BMD_TransformPosition(pModel,
                    // byte-level indexing into g_BoneScratch: bone_idx * 0x30 bytes.
                    // (char*) cast is mandatory — without it DWORD* stride multiplies by 4.
                    (float *)((char *)&BoneScratchRoot + waveBones[iVar7] * 0x30),
                    local_c, &local_18, '\0');
                pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x47e, &local_18, 0.5f,&local_24, param_1, 0, 0);
                iVar7++;
            } while (iVar7 < 7);
        } else if (iVar2 == 0xd) {
            fVar9 = (float10)fsin((float10)WorldTime * (float10)SinFreqWorldTime);
            local_c[0] = 0.0f; local_c[1] = 0.0f; local_c[2] = 0.0f;
            fVar9 = fVar9 * (float10)0.3f + (float10)0.7f;
            local_24 = (float)fVar9; local_20 = (float)fVar9; local_1c = (float)fVar9;
            BMD_TransformPosition(pModel, (float *)&BoneScratchSecB, local_c, &local_18, '\0');
            pfVar3 = (float *)(intptr_t)WorldEffects_AddSprite(0x4e1, &local_18, (float)fVar9 + HalfScale, &local_24, param_1, 0, 0);
            return pfVar3;
        } else if ((iVar2 - 0x25) == 0) {
            // Type 0x25 — occasional lightning streaks
            local_24 = 1.0f; local_20 = 1.0f; local_1c = 1.0f;
            uVar4 = _rand() & 0x80000001;
            bVar8 = (uVar4 == 0);
            if ((int)uVar4 < 0) bVar8 = ((uVar4 - 1 | 0xfffffffe) == 0xffffffff);
            if (bVar8) {
                uVar11 = (longlong)(*(float *)(param_1 + 0x80) + 2.0f);   // IDA: (int)(std::int64_t)(*(float*)(o+128)+2.0) % 4
                uVar4 = (uint)uVar11 & 0x80000003;
                bVar8 = ((uVar11 & 0x80000003) == 0);
                if ((int)uVar4 < 0) bVar8 = ((uVar4 - 1 | 0xfffffffc) == 0xffffffff);
                *(float *)(param_1 + 0x80) = *(float *)(param_1 + 0x80) + 1.0f;
                if (bVar8) {
                    Particle_Spawn(0x566, (float *)(param_1 + 0x10), (float *)(param_1 + 0x1c), &local_24, 0, 1.0f, 0);
                    Particle_Spawn(0x565, (float *)(param_1 + 0x10), (float *)(param_1 + 0x1c), &local_24, 0, 1.0f, 0);
                }
            }
            uVar4 = _rand() & 0x80000001;
            randomRemainder = uVar4;
            if ((int)randomRemainder < 0) randomRemainder = ((randomRemainder - 1U | 0xfffffffe) + 1);
            pfVar3 = (float *)randomRemainder;
            if (randomRemainder == 0) {
                uVar11 = (longlong)(*(float *)(param_1 + 0x80));   // IDA: (std::int64_t)*(float*)(o+128) % 4
                randomRemainder = (uint)uVar11 & 0x80000003;
                bVar8 = ((uVar11 & 0x80000003) == 0);
                if ((int)randomRemainder < 0) {
                    randomRemainder = ((randomRemainder - 1U | 0xfffffffc) + 1);
                    bVar8 = (randomRemainder == 0);
                }
                pfVar3 = (float *)randomRemainder;
                *(float *)(param_1 + 0x80) = *(float *)(param_1 + 0x80) + 1.0f;
                if (bVar8) {
                    pfVar3 = (float *)(param_1 + 0x1c);
                    pfVar6 = (float *)(param_1 + 0x10);
                    Particle_Spawn(0x4f4, pfVar6, pfVar3, &local_24, 6, 1.0f, 0);
                    Particle_Spawn(0x565, pfVar6, pfVar3, &local_24, 1, 1.0f, 0);
                    local_24 = 1.0f; local_20 = 0.8f; local_1c = 0.8f;
                    pfVar3 = (float *)(intptr_t)Particle_Spawn(0x4e1, pfVar6, pfVar3, &local_24, 4, 0.19f, 0);
                    return pfVar3;
                }
            }
        }
        break;
    }

switchD_004fc1a7_caseD_1:
    return pfVar3;
}

// Entity_Reset.cpp
// ItemObjectAttribute @ 0x00502BA0 — Entity_Reset
// Initializes/resets an effect-entity slot with default field values,
// then applies type-specific overrides via a switch on entity type.
// Returns an integer state value (type-dependent, usually 0).
//
// Called from: Particle_Spawn when allocating a new slot.
// param_1: pointer to the effect entity struct (stride 0x1bc in the effect pool).
//
// Field layout (relevant offsets):
//   +0x02 short  entity type
//   +0x0c float  scale / color multiplier
//   +0x10 float  world X (also used as phase/timer)
//   +0x14 float  unused / random offset Y
//   +0x58 uint   render type (0xffffffff=default, 1=add, 2=blend)
//   +0x64 uint   lifetime/frame count (-1=no limit)
//   +0x68 float  size / scale value
//   +0x6c float  spin speed X
//   +0x70 float  spin speed Y
//   +0x78 uint   flags
//   +0x8c byte   extra flag
//   +0xcc uint   color flags
//   +0xd0 float  max lifetime
//   +0xd8 uint   ???
//   +0xdc byte   visible flag
//   +0xe8..0xf0 float[3] color (R,G,B) — default 0.3f each
//   +0x105 byte  anim_state_prev
//   +0x106 byte  anim_state
//   +0x108 uint  ???
//   +0x10c uint  ???
//   +0x161 byte  active flag
//   +0x168 float alpha



// IDA: ItemObjectAttribute (0x00502BA0)
static int ItemObjectAttributeImpl(OBJECT* object, const int *samples)
{
  BYTE* param_1 = reinterpret_cast<BYTE*>(object);
  int cursor=0;
  const auto random=[&]() { return samples ? samples[cursor++] : _rand(); };
  short sVar1;
  int iVar2;
  int iVar3;
  float10 fVar4;
  ulonglong uVar5;

  *(undefined4 *)&AsObject(param_1)->BlendMesh = 0xffffffff;          // lifetime = -1 (no limit)
  *(undefined4 *)&AsObject(param_1)->HiddenMesh = 0xffffffff;          // render type = default
  sVar1 = AsObject(param_1)->Type;                       // entity type
  *(undefined4 *)&AsObject(param_1)->Light[0] = 0x3e99999a;          // color R = 0.3f
  *(undefined4 *)&AsObject(param_1)->Light[1] = 0x3e99999a;          // color G = 0.3f
  *(undefined4 *)&AsObject(param_1)->Light[2] = 0x3e99999a;          // color B = 0.3f
  iVar2 = 0;
  AsObject(param_1)->LightEnable = 1;                   // visible = true
  AsObject(param_1)->AlphaEnable = 0;                  // active flag = 0
  AsObject(param_1)->EnableShadow = 0;                   // extra flag = 0
  *(undefined4 *)&AsObject(param_1)->Velocity = 0;                   // color flags = 0
  *(undefined4 *)&AsObject(param_1)->CollisionRange = 0x42480000;          // max lifetime = 50.0f
  *(undefined4 *)&AsObject(param_1)->PriorAnimationFrame = 0;
  *(undefined4 *)&AsObject(param_1)->AnimationFrame = 0;
  AsObject(param_1)->PriorAction = 0;                  // anim state = 0
  AsObject(param_1)->CurrentAction = 0;                  // anim state prev = 0
  *(undefined4 *)&AsObject(param_1)->Gravity = 0;
  *(undefined4 *)&AsObject(param_1)->Alpha = 0x3f800000;         // alpha = 1.0f
  *(undefined4 *)&AsObject(param_1)->BlendMeshLight = 0x3f800000;          // scale = 1.0f
  *(undefined4 *)&AsObject(param_1)->BlendMeshTexCoordU = 0;                   // spin X = 0
  *(undefined4 *)&AsObject(param_1)->BlendMeshTexCoordV = 0;                   // spin Y = 0
  *(undefined4 *)&AsObject(param_1)->Scale = 0x3f4ccccd;           // color mul = 0.8f
  *(undefined4 *)(param_1 + 0x78) = 0;                   // flags = 0

  // Reduce color multiplier for entity types 0x1f0..0x24f
  if ((0x1ef < sVar1) && (sVar1 < 0x250)) {
    *(undefined4 *)&AsObject(param_1)->Scale = 0x3f333333;         // color mul = 0.7f
  }

  iVar3 = (int)sVar1;
  if (iVar3 < 0x231) {
    if (iVar3 == 0x230) {
      *(undefined4 *)&AsObject(param_1)->BlendMesh = 2;
      return iVar2;
    }
    switch (iVar3) {
    case 0x195:
    case 0x19d:
      goto switchD_00502c73_caseD_195;
    default:
      goto switchD_00502c73_caseD_196;
    case 0x19a:
    case 0x1d6:
    case 0x1f0:
      goto switchD_00502c73_caseD_19a;
    case 0x19e:
      *(undefined4 *)&AsObject(param_1)->BlendMesh = 1;
      iVar3 = random();
      iVar2 = iVar3 / 10;
      AsObject(param_1)->BlendMeshTexCoordU = (float)(iVar3 % 10) * 0.1f;
      break;
    case 0x1af:
    case 0x1d7:
switchD_00502c73_caseD_1af:
      *(undefined4 *)&AsObject(param_1)->HiddenMesh = 2;
      return iVar2;
    case 0x1d4:
      *(undefined4 *)&AsObject(param_1)->BlendMesh = 1;
      fVar4 = (float10)fsin((float10)WorldTime * (float10)0.004f);
      AsObject(param_1)->BlendMeshLight = (float)(fVar4 * (float10)0.2f + (float10)0.8f);
      return iVar2;
    case 0x1d5:
      goto switchD_00502c73_caseD_1d5;
    case 0x1f9:
      uVar5 = (longlong)WorldTime;   // IDA ItemObjectAttribute case 505: (std::int64_t)WorldTime % 2000
      uVar5 = (ulonglong)(uint)((int)uVar5 >> 0x1f) << 0x20 | uVar5 & 0xffffffff;
      AsObject(param_1)->BlendMeshTexCoordV = (float)(int)((longlong)uVar5 % 2000) * SpinFreqTime;
      return (int)((longlong)uVar5 / 2000);
    case 0x1fa:
      *(undefined4 *)&AsObject(param_1)->HiddenMesh = 1;
      return iVar2;
    case 0x216:
    case 0x21d:
    case 0x21e:
      *(undefined4 *)&AsObject(param_1)->BlendMesh = 0xfffffffe;
      break;
    case 0x220:
switchD_00502c73_caseD_220:
      *(undefined4 *)&AsObject(param_1)->BlendMesh = 0xfffffffe;
      fVar4 = (float10)fsin((float10)WorldTime * (float10)0.004f);
      AsObject(param_1)->BlendMeshLight = (float)(fVar4 * (float10)0.2f + (float10)0.9f);
      return iVar2;
    }
  }
  else {
    if (0x25d < iVar3) {
      if (0x31b < iVar3) {
        iVar2 = iVar3 + -0x330;
        switch (iVar3) {
        case 0x330:
          goto switchD_00502c73_caseD_195;
        default:
switchD_00502c73_caseD_196:
          return iVar2;
        case 0x351:
          *(undefined4 *)&AsObject(param_1)->Scale = 0x3f800000;   // color mul = 1.0f
          return iVar2;
        case 0x365:
          *(undefined4 *)&AsObject(param_1)->Scale = 0x3f000000;   // color mul = 0.5f
          return iVar2;
        case 0x370:
          *(undefined4 *)&AsObject(param_1)->Scale = 0x3f333333;   // color mul = 0.7f
          return iVar2;
        }
      }
      if (iVar3 < 0x318) {
        switch (iVar3) {
        case 0x25e:
          *(undefined4 *)&AsObject(param_1)->BlendMesh = 1;
          iVar2 = random();
          AsObject(param_1)->BlendMeshTexCoordU = (float)(iVar2 % 10) * 0.1f;
          iVar2 = random();
          AsObject(param_1)->BlendMeshTexCoordV = (float)(iVar2 % 10) * 0.1f;
          return iVar2 / 10;
        default:
          goto switchD_00502c73_caseD_196;
        case 0x260:
          goto switchD_00502c73_caseD_1af;
        case 0x310:
          break;
        case 0x313:
          *(undefined4 *)&AsObject(param_1)->Scale = 0x3f000000;   // color mul = 0.5f
        }
      }
switchD_00502c73_caseD_1d5:
      *(undefined4 *)&AsObject(param_1)->BlendMesh = 0;
      return iVar2;
    }
    if (iVar3 < 0x25b) {
      iVar2 = iVar3 + -0x235;
      switch (iVar2) {
      case 0:
        *(undefined4 *)&AsObject(param_1)->BlendMesh = 2;
        iVar2 = random();
        AsObject(param_1)->BlendMeshTexCoordU = (float)(iVar2 % 10) * 0.1f;
        iVar2 = random();
        AsObject(param_1)->BlendMeshTexCoordV = (float)(iVar2 % 10) * 0.1f;
        return iVar2 / 10;
      case 1:
        *(undefined4 *)&AsObject(param_1)->BlendMesh = 0xfffffffe;
        fVar4 = (float10)fsin((float10)WorldTime * (float10)0.004f);
        AsObject(param_1)->BlendMeshLight =
             (float)(fVar4 * (float10)0.3f + (float10)0.7f);
        return iVar2;
      case 2:
        *(undefined4 *)&AsObject(param_1)->BlendMesh = 1;
        iVar2 = random();
        AsObject(param_1)->BlendMeshLight = (float)(iVar2 % 0xb) * 0.1f;
        return iVar2 / 0xb;
      case 3:
        goto switchD_00502c73_caseD_220;
      case 4:
        goto switchD_00502c73_caseD_195;
      default:
        goto switchD_00502c73_caseD_196;
      }
    }
switchD_00502c73_caseD_19a:
    *(undefined4 *)&AsObject(param_1)->BlendMesh = 1;
  }
  fVar4 = (float10)fsin((float10)WorldTime * (float10)0.004f);
  AsObject(param_1)->BlendMeshLight = (float)(fVar4 * (float10)0.3f + (float10)0.7f);
  return iVar2;
switchD_00502c73_caseD_195:
  *(undefined4 *)&AsObject(param_1)->BlendMesh = 1;
  return iVar2;
}

int __cdecl ItemObjectAttribute(OBJECT* entity) { return ItemObjectAttributeImpl(entity,nullptr); }
int ItemObjectAttributeForRender(OBJECT* entity) {
    const auto *sample=MaterialVisuals_Current();
    const int zero[2]={};
    return ItemObjectAttributeImpl(entity, sample && sample->model==AsObject(entity)->Type ? sample->attribute : zero);
}

// IDA: CreateCharacterPointer (0x0045ADC0)
// Inicializa una entidad del pool CharactersClient. El layout está en
// Entity/EntityTypes.h.
//
// El binario rodea las escrituras de PositionX/PositionY (0x388/0x38C) con la
// hash-table anti-tamper (líneas 1-480 del decompile); acá se escriben directo.


// IDA: CreateCharacterPointer (0x0045ADC0)
void __cdecl CreateCharacterPointer(unsigned char *param_1, int Type,
                          int PositionX, int PositionY, float Rotation)
{
    RenderSnapshots_NewCharacter(param_1);
    CHARACTER* c = AsCharacter(param_1);
    OBJECT*    o = &c->Object;

    // 0.97.20: la entidad nueva no hereda los modelos propios del slot.
    gContentCatalog.ClearEntityParts(param_1);
    // 0.97.40: el nombre completo del slot anterior no se hereda.
    EntityName::Clear(param_1);

    unsigned int grid_x      = (unsigned int)PositionX;
    unsigned int grid_y      = (unsigned int)PositionY;
    unsigned int entity_type = (unsigned int)Type;

    *(unsigned int *)&c->PositionX = grid_x;
    *(unsigned int *)&c->PositionY = grid_y;
    // IDA L354-355: la casilla destino arranca en la de spawn.
    c->TargetX = (unsigned char)PositionX;
    c->TargetY = (unsigned char)PositionY;

    // Atributo del terreno en la posición de spawn → SafeZone (+0x34E)
    int terrainAttr = Terrain_GetTileIndex((int)grid_x, (int)grid_y);
    if ((unsigned char)TerrainWallFlags[terrainAttr] & 1) {
        c->SafeZone = 1;   // spawn dentro de zona segura
    } else {
        c->SafeZone = 0;
    }

    // Reset movement/path state
    c->PathNum     = 0;
    c->PathCurrent = 0;
    c->Movement    = 0;

    // Mark active + reset anim/combat fields
    o->Live             = 1;
    o->Visible          = 0;
    o->AlphaEnable      = 1;
    o->LightEnable      = 1;
    o->ContrastEnable   = 0;
    o->EnableBoneMatrix = 1;
    o->EnableShadow     = 0;
    c->Dead             = 0;
    c->Blood            = 0;
    c->GuildTeam        = 0;
    c->Run              = 0;

    // Entity type and initial values
    c->GuildMarkIndex          = (short)0xffff;
    c->PK                      = 3;
    o->Type                    = (short)entity_type;
    o->Scale                   = 0.9f;         // 0x3f666666
    *(int *)&o->Timer          = 0;
    o->Alpha                   = 1.0f;
    o->AlphaTarget             = 1.0f;
    *(int *)&o->Velocity       = 0;
    *(int *)&o->ShadowScale    = 0;
    param_1[EntityOffset(0x194)] = 0;

    // Class: se limpia salvo para los tipos 0xaa..0xad
    if ((int)entity_type < 0xaa || 0xad < (int)entity_type) {
        c->Class = 0;
    }

    // IDA L458-466: acción 1 sólo para el jugador (Type 390)
    if (entity_type == 0x186) {
        o->PriorAction   = 1;
        o->CurrentAction = 1;
    } else {
        o->PriorAction   = 0;
        o->CurrentAction = 0;
    }

    *(int *)&o->AnimationFrame      = 0;
    *(int *)&o->PriorAnimationFrame = 0;
    c->JumpTime                     = 0;
    o->HiddenMesh                   = -1;
    *(short *)&c->MoveSpeed         = 10;
    *(int *)(param_1 + 0x78)        = 0;
    o->Teleport                     = 0;
    o->Kind                         = 1;
    c->Change                       = 0;
    o->SubType                      = 0;
    c->MonsterIndex                 = 0xff;
    o->BlendMeshTexCoordU           = 0.0f;
    o->BlendMeshTexCoordV           = 0.0f;

    // ── Posición de mundo desde la casilla ───────────────────────────────────
    o->Position[0] = (float)(int)grid_x * GridToWorldScale + 50.0f;
    o->Position[1] = (float)(int)grid_y * GridToWorldScale + 50.0f;

    // World Z: terrain height + height offset based on entity type / state
    float terrainH = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (gMapManager.GetCurrentMap() == -1 ||
        c->Helper.Type != (short)0x333 ||
        c->SafeZone != '\0')
    {
        // Normal spawn
    }
    else if (gMapManager.GetCurrentMap() == 8 || gMapManager.GetCurrentMap() == 10) {
        terrainH += (float)90.0f;
    }
    else {
        terrainH += (float)30.0f;
    }
    o->Position[2] = terrainH;

    // ── Object.Angle init + Rotation (IDA L640-651) ──────────────────────────
    *(int *)&o->Angle[0] = 0;
    *(int *)&o->Angle[1] = 0;
    o->Angle[2]          = Rotation;

    // IDA L641-642: -1032847360 = 0xC2700000 = -60.0f.
    *(int *)&o->BoundingBoxMin[0] = 0xc2700000;   // -60.0f
    *(int *)&o->BoundingBoxMin[1] = 0xc2700000;
    *(int *)&c->Light[0]          = 0;   // IDA L645 (+800)
    *(int *)&c->Light[1]          = 0;
    *(int *)&c->Light[2]          = 0;
    *(int *)&o->Light[0]          = 0;
    *(int *)&o->Light[1]          = 0;
    *(int *)&o->Light[2]          = 0;
    *(int *)&o->BoundingBoxMin[2] = 0;            // IDA L651

    // ── Per-Type bounding box (IDA L652-704) ─────────────────────────────────
    switch ((int)entity_type) {
        case 272: case 276: case 279: case 287: case 289: case 290:
            *(int *)&o->BoundingBoxMax[0] = 1112014848;
            *(int *)&o->BoundingBoxMax[1] = 1112014848;
            *(int *)&o->BoundingBoxMax[2] = 1117782016;
            break;
        case 281: case 301: case 309: case 312: case 314:
            *(int *)&o->BoundingBoxMax[0] = 1116471296;
            *(int *)&o->BoundingBoxMax[1] = 1116471296;
            *(int *)&o->BoundingBoxMax[2] = 1132068864;
            break;
        case 307:
            *(int *)&o->BoundingBoxMax[0] = 1120403456;
            *(int *)&o->BoundingBoxMax[1] = 1120403456;
            *(int *)&o->BoundingBoxMax[2] = 1125515264;
            break;
        case 330:
            *(int *)&o->BoundingBoxMin[0] = (int)0xC2380000;  // -46.0
            *(int *)&o->BoundingBoxMin[1] = (int)0xC2200000;  // -40.0
            *(int *)&o->BoundingBoxMin[2] = 0;
            *(int *)&o->BoundingBoxMax[0] = 1119092736;
            *(int *)&o->BoundingBoxMax[1] = 1112014848;
            *(int *)&o->BoundingBoxMax[2] = 1128792064;
            break;
        case 331:
            *(int *)&o->BoundingBoxMin[2] = 0;
            *(int *)&o->BoundingBoxMin[0] = (int)0xC2C00000;
            *(int *)&o->BoundingBoxMin[1] = (int)0xC2C00000;
            *(int *)&o->BoundingBoxMax[0] = 1120403456;
            *(int *)&o->BoundingBoxMax[1] = 1120403456;
            *(int *)&o->BoundingBoxMax[2] = 1133903872;
            break;
        case 390:  // hero (CRITICAL for char-select rendering)
            *(int *)&o->BoundingBoxMax[0] = 1109393408;  // 40.0f
            *(int *)&o->BoundingBoxMax[1] = 1109393408;  // 40.0f
            *(int *)&o->BoundingBoxMax[2] = 1123024896;  // 120.0f
            break;
        default:
            *(int *)&o->BoundingBoxMax[0] = 1112014848;
            *(int *)&o->BoundingBoxMax[1] = 1112014848;
            *(int *)&o->BoundingBoxMax[2] = 1125515264;
            break;
    }

    o->InitialSceneFrame = MoveSceneFrame;

    // ── BoneTransform ─────────────────────────────────────────────────────────
    // Una matriz 3x4 (0x30 bytes) por hueso; la cantidad es el short en +0x22
    // del MODEL_t, el mismo campo que recorre BMD_Animation.
    SceneObjects::UnregisterBones(param_1);
    if (*(unsigned char **)&o->BoneMatrices != NULL) {
        operator_delete(*(unsigned char **)&o->BoneMatrices);
        *(int *)&o->BoneMatrices = 0;
    }
    {
        short etype     = o->Type;
        short boneCount = *(short *)(ModelsBase + etype * BMD_STRIDE + 0x22);
        if (boneCount < 0) boneCount = 0;   // defense: short garbage → signed neg
        void *boneBuf = operator_new((unsigned int)boneCount * 0x30);
        // DESVIACION: IDA 0045ADC0 L710 hace `operator_new` sin inicializar y el buffer
        // se LEE antes de escribirse (el tick del spawn, MoveCharacterVisual 0x4520C0,
        // transforma huesos que Calc_RenderObject todavia no lleno).  En release eso son
        // paginas frescas del OS (ceros); con el relleno 0xCD del CRT debug los joints
        // nacen en ~-5.6e8 y dibujan haces que cruzan la pantalla.  Se inicializa a
        // cero, que es lo que el original obtiene de hecho.
        if (boneBuf && boneCount > 0)
            memset(boneBuf, 0, (size_t)boneCount * 0x30);
        *(void **)&o->BoneMatrices = boneBuf;
        SceneObjects::RegisterBones(param_1, boneBuf, (size_t)boneCount * 0x30);
    }

    // ── Partes ────────────────────────────────────────────────────────────────
    // Weapon[0..1]
    {
        for (int i = 0; i < 2; i++) {
            c->Weapon[i].Type = (short)0xffff;
            c->Weapon[i].Level = 0;
            c->Weapon[i].Option1 = 0;
        }
    }
    // BodyPart[0..5]
    {
        for (int i = 0; i < 6; i++) {
            c->BodyPart[i].Type = (short)0xffff;
            c->BodyPart[i].Level = 0;
            c->BodyPart[i].Option1 = 0;
        }
    }

    // ── Final fixed values ────────────────────────────────────────────────────
    c->Wing.Type                 = (short)0xffff;
    c->Helper.Type               = (short)0xffff;
    c->Flag.Type                 = (short)0xffff;
    c->LongRangeAttack           = -1;              // 0xffffffff
    c->CollisionTime             = 0;
    *(int *)&o->CollisionRange   = 0x43480000;      // 200.0f
    *(int *)&c->Rot              = 0;
    *(short *)&c->Level          = 0;
    c->Item                      = -1;
    o->BlendMesh                 = -1;
    o->BlendMeshLight            = 1.0f;

    // Weapon attachment bones. IDA 0045ADC0 L744-857 selects these from the
    // parent model; RenderLinkObject then uses Weapon[n].LinkBone.
    BYTE& lb0 = c->Weapon[0].LinkBone;
    BYTE& lb1 = c->Weapon[1].LinkBone;
    switch ((int)entity_type) {
        case 270: case 300: lb0 = 42; lb1 = 33; break;
        case 271:           lb0 = 19; lb1 = 14; break;
        case 273:           lb0 = 26; lb1 = 36; break;
        case 274: case 275: case 280: lb0 = 41; lb1 = 32; break;
        case 278:           lb0 = 29; lb1 = 38; break;
        case 281: case 286: case 299: case 304: case 305: case 323: case 327:
                            lb0 = 30; lb1 = 39; break;
        case 288:           lb0 = 26; lb1 = 35; break;
        case 289:           lb0 = 31; lb1 = 22; break;
        case 291:           lb0 = 24; lb1 = 19; break;
        case 292:           lb0 = 25; lb1 = 16; break;
        case 294:           lb0 = 39; lb1 = 30; break;
        case 296:           lb0 = 16; lb1 = 25; break;
        case 297:           lb0 = 17; lb1 = 28; break;
        case 306:           lb0 = 52; lb1 = 65; break;
        case 310:           lb0 = 20; lb1 = 33; break;
        case 311:           lb0 = 23; break;
        case 312:           lb0 = 43; break;
        case 314:           lb0 = 55; lb1 = 70; break;
        case 316:           lb0 = 39; lb1 = 39; break;
        case 317:           lb0 = 27; lb1 = 38; break;
        case 318:           lb0 = 32; lb1 = 43; break;
        case 322:           lb0 = 36; lb1 = 45; break;
        case 325:           lb0 = 27; lb1 = 18; break;
        case 329:           lb0 = 33; lb1 = 20; break;
        case 330:           lb0 = 1;  lb1 = 1;  break;
        default:            lb0 = 33; lb1 = 42; break;
    }
}

extern "C" const char* Guild_GetMarkName(int row);
#pragma warning(disable: 4244 4305 4701 4702 4700)
// Entity_UpdateRender.cpp  —  RenderCharacter @ 0x00456770  (2195 lines in Ghidra)
//
// Per-frame visual update for a single entity.  Called from Entity_RenderAll_3D
// for every visible entity.  Drives:
//   - Skill-channel widget objects  (channeling beams / barriers)
//   - Entity_PrepareRender          (bone + AABB compute)
//   - Per-skill / per-anim-state particle effects on entity bones
//   - Weapon-slot rendering         (RenderLinkObject)
//   - Per-entity-type NPC / monster special effects (large outer switch)
//
// param_1  — player / local entity  (int*, stride 0x394, base CharactersClient[0])
// param_2  — entity being rendered  (undefined4* / puVar13 in Ghidra)
// param_3  — zone-id or context param (treated as int for zone-scale calc)
//
// Anti-tamper: ~30 HashTable_GetIndex / HashTable_Insert / XOR-encode blocks are
// interspersed throughout; those are pure obfuscation and are omitted.

// All FUN_* prototypes and DAT_* globals come from stdafx.h → functions.h / globals.h


// ── RenderCharacter  Entity_UpdateRender ──────────────────────────────────────
extern "C" {
    // From Render_PlayerEquipment.cpp
    void Render_PlayerHelper(intptr_t c, intptr_t o);
    void Render_PlayerWeaponLoop(intptr_t c, intptr_t o);
    // Back-weapon render decision. Returns 1 if weapon was rendered
    // on back (LinkBone 47). When 1, Render_PlayerWeaponLoop should be skipped.
    int  RenderCharacterBackItem(intptr_t c, intptr_t o);
}

// IDA: RenderGuildMarkOnShield — dibuja la textura 34 ya compuesta por CreateGuildMark
// sobre el hueso 26 del modelo de jugador. El segundo parámetro es el escudo
// equipado; sólo modifica el desplazamiento vertical del emblema.
void __cdecl RenderGuildMarkOnShield(intptr_t entity, int shield_id)
{
    BYTE* object = (BYTE*)(uintptr_t)entity;

    EnableAlphaTest(true);
    GL_EnableCullFace();
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    GL_BindTextureSlot(34);
    Gfx::PushMatrix();

    float angles[3] = {
        *(float*)(object + 28) + 80.0f,
        *(float*)(object + 32) + 45.0f,
        *(float*)(object + 36) + 135.0f,
    };
    float localMatrix[12] = {};
    AngleMatrix(angles, (float (*)[4])localMatrix);
    localMatrix[3] = 20.0f;
    localMatrix[7] = -5.0f;
    localMatrix[11] = (shield_id == 676) ? -18.0f : -10.0f;

    // `object+276` es el buffer de matrices animadas; 26 * 48 = 1248.
    float* bone26 = (float*)((BYTE*)(uintptr_t)(intptr_t)((OBJECT*)(uintptr_t)(object))->BoneMatrices + 1248);
    R_ConcatTransforms(bone26, localMatrix, &RootBoneMatrix);

    Gfx::Translate(*(float*)(object + 16), *(float*)(object + 20), *(float*)(object + 24));
    GL_DrawBillboard(5.0f, 7.0f, &RootBoneMatrix);
    Gfx::PopMatrix();
    GL_DisableCullFace();
}

// IDA: RenderCharacter (0x00456770), case 390: brillo de Greater Damage en las
// manos. DESVIACION: tambien se dibuja en monstruos (invocaciones), para que el
// aura siga visible mientras el buff este activo; ahi solo si el hueso es valido.
static void RenderAttackBuffSparkles(BYTE* entity)
{
    OBJECT& object = *AsObject(entity);
    if ((*(DWORD*)(entity + 120) & 4) == 0 || !object.BoneMatrices) return;
    void* model = (void*)(uintptr_t)(ModelsBase + object.Type * BMD_STRIDE);
    const int boneCount = AsModel(model)->NumBones;
    const float* bones = (const float*)object.BoneMatrices;
    float offset[3] = { 0.0f, 0.0f, 0.0f };
    for (int hand = 0; hand < 2; ++hand) {
        const int bone = AsCharacter(entity)->Weapon[hand].LinkBone;
        if (bone < 7 || bone >= boneCount) continue;
        const float brightness = (float)(rand() % 30 + 70) * 0.01f;
        float light[3] = { brightness, brightness * 0.3f, brightness * 0.2f };
        for (int back : { 0, 6, 7 }) {
            float position[3];
            BMD_TransformPosition(model, (float*)(bones + 12 * (bone - back)), offset, position, 1);
            CreateSprite(1231, position, 1.5f, light, (intptr_t)entity, 0.0f, 0);
        }
    }
}

void* __cdecl RenderCharacter(void *param_1_, void *param_2_, void *param_3)
{
    int *param_1  = (int *)param_1_;
    int *puVar13  = (int *)param_2_;   // Ghidra alias for param_2

    // ── 1. Setup ─────────────────────────────────────────────────────────────
    short sVar2    = *(short *)((intptr_t)puVar13 + 2);        // entity_type

    intptr_t  entity_type = (int)sVar2;
    void *model = (void *)(ModelsBase + entity_type * BMD_STRIDE);



    // Early-out: no animation data in this model slot
    if (*(short *)((char *)model + 0x26) == 0)
        return (void *)entity_type;

    float local_60_buf[3] = {1.0f, 1.0f, 1.0f};
    #define local_60 (local_60_buf[0])
    #define local_5c (local_60_buf[1])
    #define local_58 (local_60_buf[2])

    // ── 2. Switch por TIPO DE MONSTRUO (+0x2EB) ──────────────────────────────
    char cVar6 = *(char *)&((CHARACTER*)(uintptr_t)(param_1))->MonsterIndex;  // tipo de monstruo
    switch (cVar6) {
    case 'Y': case '_': case 'p': case 'v': case '|':
    case (char)-0x7e: case (char)-0x78:
    {
        // Skill channel active — beam/barrier widget path
        unsigned int uVar11 = (unsigned int)(size_t)Calc_RenderObject(AsObject(puVar13), '\x01', (intptr_t)param_3);
        if (AsObject(param_1)->Cloth) BMD_RenderMesh((void *)AsObject(param_1)->Cloth);
        if ((BYTE)uVar11 != 0)
            Draw_RenderObject(puVar13, 1, (intptr_t)param_3, '\0');
        break;
    }
    default:
        // Normal state — prepare entity render (bone / AABB)
        cVar6 = ((cVar6 == 'C') || (cVar6 == 'J') || (cVar6 == 'K')) ? '\x01' : '\0';
        Entity_PrepareRender((unsigned char *)puVar13, 1, (intptr_t)param_3, cVar6);
        break;
    }
    // IDA RenderCharacter 0x456770: draw the projected shadow immediately
    // after Entity_PrepareRender and BEFORE monster glow/equipment passes.
    // o+140 selects the shadow branch in RenderPartObjectEffect (0x504B50).
    // A late opaque body pass here would cover Silver Valkyrie's glow.
    if (sVar2 != 0x186 && *(BYTE *)((char *)puVar13 + 0x84) != 8) {
        BYTE v11 = *(BYTE *)&((CHARACTER*)(uintptr_t)(param_1))->MonsterIndex;   // *(c + 747)
        // Use the global World; a same-name local here was self-initialized.
        float alpha = *(float *)&((OBJECT*)(uintptr_t)(puVar13))->Alpha;   // o + 360

        if (v11 != 25 && v11 != 22 && v11 != 42 && v11 != (BYTE)-14 &&
            v11 != 59 && v11 != 63 &&
            gMapManager.GetCurrentMap() != 10 && alpha >= 0.3f)
        {
            // Blood Castle (11..16): clamp Z to terrain height when
            // entity is dead+action-start (Blood Castle special case).
            if (gMapManager.GetCurrentMap() >= 11 && gMapManager.GetCurrentMap() <= 16) {
                if (*(BYTE *)&((OBJECT*)(uintptr_t)(puVar13))->ActionStart != 0 &&     // o+405 m_bActionStart
                    *(BYTE *)&((CHARACTER*)(uintptr_t)(param_1))->Dead != 0) {     // c+765 Dead>0 byte
                    float wx = *(float *)((char *)puVar13 + 0x10);
                    float wy = *(float *)((char *)puVar13 + 0x14);
                    float th = RequestTerrainHeight(wx, wy);
                    if (th < *(float *)((char *)puVar13 + 0x18)) {
                        *(float *)((char *)puVar13 + 0x18) = th;
                    }
                }
            }

            // Special status -24/-23 (=232/233 unsigned) → set HiddenMesh=2
            if (v11 == (BYTE)-24 || v11 == (BYTE)-23) {
                *(int *)((char *)puVar13 + 0x58) = 2;
            }

            short v15 = sVar2;
            if (v15 != 330 && v15 != 331) {
                *(BYTE *)((char *)puVar13 + 0x8C) = 1;       // EnableShadow = 1
                RenderPartObject((intptr_t)param_1,
                             (int)v15,
                             0,
                             (float *)((int *)((char *)param_1 + EntityOffset(200 * 4))),       // c+800 Light
                             alpha,
                             0, 0, '\0', 0, '\x01',
                             0, 2);
                *(BYTE *)((char *)puVar13 + 0x8C) = 0;       // EnableShadow = 0
            }

            // Status -24/-23 → render alpha bitmap on terrain (water reflection)
            if (v11 == (BYTE)-24 || v11 == (BYTE)-23) {
                EnableAlphaBlend();
                float wx = *(float *)((char *)puVar13 + 0x10);
                float wy = *(float *)((char *)puVar13 + 0x14);
                double t  = (double)WorldTime * 0.0015;
                float lum = (float)(sin(t) * 0.30000001 + 0.80000001);
                float Light[3] = { lum * 0.5f, lum * 0.5f, lum };
                float Rotation = -*(float *)((char *)puVar13 + 0x24);
                RenderTerrainAlphaBitmap(1264, wx, wy, 2.7f, 2.7f, Light,
                                         Rotation, 1.0f);
                *(int *)((char *)puVar13 + 0x58) = -1;   // HiddenMesh = -1
            }
        }
    }

    Equipment_Draw(AsCharacter(param_1), CharacterEffects_EarlyStage);

    // ── 4. Skill-state / anim-state particle effects ─────────────────────────
    BYTE bVar7 = *(BYTE *)&((CHARACTER*)(uintptr_t)(param_1))->MonsterIndex;   // tipo de monstruo

    // IDA 00456770 groups these MonsterIDs before the individual Icarus
    // branches.  43 and 78..83 need the first 0x48 pass; 67 uses 0x144 for
    // its second pass; 59 is the only half-bright member of the group.
    // DESVIACION (DLL CustomMonsterGolden, ahora catálogo 0.97.20): un
    // monstruo marcado golden en el server se dibuja como los Golden 78..83.
    const CatalogMonster* catalogMonster = (entity_type != 390) ? gContentCatalog.GetMonster(bVar7) : nullptr;
    const bool catalogGolden = catalogMonster && catalogMonster->Golden;
    if (bVar7 == 38 || bVar7 == 43 || bVar7 == 52 || bVar7 == 59 ||
        bVar7 == 67 || (bVar7 >= 78 && bVar7 <= 83) || catalogGolden) {
        const float bodyBright = (bVar7 == 59) ? 0.5f : 1.0f;
        if (bVar7 == 43 || (bVar7 >= 78 && bVar7 <= 83) || catalogGolden) {
            RenderPartObjectBodyColor(model, reinterpret_cast<uintptr_t>(puVar13), entity_type,
                         *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4))), 0x48, bodyBright, 0xffffffff);
        }
        const int secondFlags = (bVar7 == 67) ? 0x144 : 0x44;
        RenderPartObjectBodyColor(model, reinterpret_cast<uintptr_t>(puVar13), entity_type,
                     *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4))), secondFlags, bodyBright, 0xffffffff);
    }
    else if (bVar7 == 0x45 || bVar7 == 0x46) {
        // Los sprites se reproducen desde la muestra SIM de esta entidad.
    }
    else if ((bVar7 == 0x47) || (bVar7 == 0x4a)) {
        if (AsObject(param_1)->Cloth) BMD_RenderMesh((void *)AsObject(param_1)->Cloth);
    }
    else if (bVar7 == 0x49) {
        // Drakan (73): IDA emite DOS pases distintos, no un 0x344 combinado.
        // El segundo es RenderPartObjectBodyColorAlt (sub_504AC0, flags 592).
        RenderPartObjectBodyColor(model, reinterpret_cast<uintptr_t>(puVar13), entity_type,
                     *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4))), 0x44, 1.0f, 0xffffffff);
        Entity_SetModelColorAlt(model, reinterpret_cast<uintptr_t>(puVar13), entity_type,
                     *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4))), 0x250, 1.0f, 0xffffffff);
    }
    else if (bVar7 == 0x4b) {
        // Giant Drakan (75): a diferencia de Drakan (73), IDA hace UN solo
        // pase con flags (0x100 | 0x44) = 0x144 y sin sub_504AC0.
        RenderPartObjectBodyColor(model, reinterpret_cast<uintptr_t>(puVar13), entity_type,
                     *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4))), 0x144, 1.0f, 0xffffffff);
    }
    else if (bVar7 == 0x4d) {
        // Phoenix of Darkness (MonsterID 77): IDA 00456770 case 'M'.
        // Its body pass pulses and then prepares three pose variants before
        // caching the attack-effect bones and ticking the cloth widget.
        const float targetLight = (sinf(fmodf(WorldTime, 10000.0f) * 0.001f) + 1.0f) * 0.5f;
        const float bodyBright = targetLight * 0.7f + 0.3f;
        RenderPartObjectBodyColor(model, reinterpret_cast<uintptr_t>(puVar13), entity_type,
                     *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4))), 0x44, bodyBright, 0xffffffff);

        // IDA temporarily changes the render pose components, prepares slots
        // 2 and 3, restores X, increments ModelID for the Select pose, then
        // restores it after the cloth/effect pass.
        *(int *)((BYTE *)(int *)((char *)puVar13 + EntityOffset(100 * 4))) = 0;
        *(float *)((BYTE *)(int *)((char *)puVar13 + EntityOffset(104 * 4))) = (2.0f - targetLight) * 0.3f;
        Entity_PrepareRender((unsigned char *)puVar13, 1, 2, 0);
        Entity_PrepareRender((unsigned char *)puVar13, 1, 3, 0);

        *(int *)((BYTE *)(int *)((char *)puVar13 + EntityOffset(100 * 4))) = -1;
        ++*(short *)((BYTE *)puVar13 + 2);
        Entity_PrepareRender((unsigned char *)puVar13, 1, (intptr_t)param_3, 0);


        if (AsObject(param_1)->Cloth) BMD_RenderMesh((void *)AsObject(param_1)->Cloth);
        --*(short *)((BYTE *)puVar13 + 2);
    }

    // Taikan (53) y Soldier (54). IDA 00456770 L616-627: un pase de cuerpo
    // EXTRA, despues del switch por MonsterID, con flags 72 (0x48) y — a
    // diferencia del resto — una textura FIJA (1231) en vez de -1.
    // Faltaba entero en el port.
    if (bVar7 == 53 || bVar7 == 54) {
        RenderPartObjectBodyColor(model, reinterpret_cast<uintptr_t>(puVar13), entity_type,
                     *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4))), 0x48, 1.0f, 1231);
    }

    Equipment_Draw(AsCharacter(param_1), 0);

    // ── 5-bis. Sombra del jugador (RenderPartObject con el modelo 391) ───────
    // IDA RenderCharacter L750-772.  Faltaba entera: los jugadores se dibujaban
    // sin sombra.  El gate salteando la sombra cuando se va montado en Uniria
    // (818) o Dinorant (819) fuera de zona segura es del binario, no una
    // simplificacion nuestra.
    {
        char *o = (char *)puVar13;
        if (*(float *)&((OBJECT*)(uintptr_t)(o))->Alpha >= 0.5f && gMapManager.GetCurrentMap() != 10 &&
            *(short *)(o + 2) == 390)
        {
            const unsigned short helper = *(unsigned short *)&((CHARACTER*)(uintptr_t)(param_1))->Helper.Type;
            if (helper < 818 || helper > 819 || *((char *)param_1 + EntityOffset(846)) != 0) {
                // Blood Castle (11..16): si esta muerto sobre el puente, la
                // sombra se pega al terreno en vez de quedar flotando.
                if (gMapManager.GetCurrentMap() >= 11 && gMapManager.GetCurrentMap() <= 16 &&
                    *(BYTE *)&((OBJECT*)(uintptr_t)(o))->ActionStart != 0 && *((BYTE *)param_1 + EntityOffset(765)) != 0)
                {
                    float th = RequestTerrainHeight(*(float *)(o + 16), *(float *)(o + 20));
                    if (th < *(float *)(o + 24)) *(float *)(o + 24) = th;
                }
                const float shadowAlpha = *(float *)&((OBJECT*)(uintptr_t)(o))->Alpha;
                *(BYTE *)(o + 140) = 1;              // EnableShadow
                RenderPartObject((intptr_t)param_1, 391, 0,
                             (float *)((char *)param_1 + EntityOffset(800)), shadowAlpha,
                             0, 0, '\0', 0, '\x01', 0, 2);
                *(BYTE *)(o + 140) = 0;
            }
        }
    }

    // ── 6. Scale / color from zone param + entity sub-state ──────────────────

    // IDA RenderCharacter: siempre arma c+800/804/808 desde
    // RequestTerrainLight(o.x, o.y, Light) + o.ColorOffset[232..240].
    {
        float terrainLight[3] = { 0.0f, 0.0f, 0.0f };
        float wx = *(float*)((char*)puVar13 + 16);
        float wy = *(float*)((char*)puVar13 + 20);
        RequestTerrainLight(wx, wy, terrainLight);
        local_60 = terrainLight[0];
        local_5c = terrainLight[1];
        local_58 = terrainLight[2];
    }

    // Luz base del cuerpo, desde el terreno + el ColorOffset del objeto.
    // IDA RenderCharacter L775-779.
    //
    // El binario escribe la luz del cuerpo en DOS momentos distintos:
    //
    //   L775-779   c+800 = Light[] + ColorOffset      <- luz base (aca)
    //   L786       if (c == Hero) -> (1,1,1) x bebida
    //   L1020-1057 RenderPartObject ...................  el CUERPO usa esa luz
    //   L2310-2317 PK: si >= 6 -> (1.0, 0.1, 0.1)     <- segunda escritura
    //   L2342      RenderLinkObject(c + 672) .........  las ALAS usan el rojo
    //
    // O sea el rojo del PK se escribe DESPUES de dibujar el cuerpo, asi que en
    // el original solo alcanza a lo que se dibuja despues: las alas.  Por eso
    // aca va solo la luz base; la segunda escritura (PK) vive mas abajo, justo
    // antes del bloque de armas y alas.
    *(float *)((int *)((char *)param_1 + EntityOffset(200 * 4)))  = local_60 + *(float *)(puVar13 + 0x3a);
    *(float *)((int *)((char *)param_1 + EntityOffset(0xc9 * 4))) = local_5c + *(float *)(puVar13 + 0x3b);
    *(float *)((int *)((char *)param_1 + EntityOffset(0xca * 4))) = local_58 + *(float *)(puVar13 + 0x3c);

    // IDA RenderCharacter: ModelID 325 (Phoenix of Darkness) overrides the
    // final terrain-derived BodyLight before the body and attachment passes.
    if (sVar2 == 325) {
        *(float *)((int *)((char *)param_1 + EntityOffset(200 * 4))) = 0.6f;
        *(float *)((int *)((char *)param_1 + EntityOffset(0xc9 * 4))) = 0.3f;
        *(float *)((int *)((char *)param_1 + EntityOffset(0xca * 4))) = 0.3f;
    }

    // ── BodyLight del heroe + tinte de las bebidas (IDA RenderCharacter
    //    L786-L1009, `if (c == Hero)`) ──────────────────────────────────────
    // El heroe NO usa la luz del terreno que se acaba de calcular: la pisa con
    // (1,1,1) y despues le aplica el tinte segun los dos bits de bebida activa
    // de `CharacterAttribute + 40`, que escribe el handler del 0x29
    // (ReceiveHelperItem / PMSG_ITEM_SPECIAL_TIME_SEND) y limpia el timer.
    //   bit 0 -> Ale             (0.9, 0.5, 0.5) = rojizo
    //   bit 1 -> Remedy of Love  multiplica (0.5, 0.9, 0.5)
    // Todo lo que IDA tiene entre el gate y estas tres escrituras es el ruido
    // de hash-table que descifra CharacterMachine para leer el byte (omitido
    // por ser anti-tamper).
    //
    // Va ANTES del render del cuerpo y ANTES de la segunda escritura de luz
    // (la del PK, mas abajo), igual que en IDA: L786 el heroe, L2310 el PK.
    if ((void *)param_1 == Hero) {
        float L0 = 1.0f, L1 = 1.0f, L2 = 1.0f;
        const unsigned char drink = CharacterAttribute
            ? *((unsigned char *)(uintptr_t)CharacterAttribute + 40) : 0;
        if (drink & 1) { L0 = 0.9f;   L1 = 0.5f;   L2 = 0.5f;   }
        if (drink & 2) { L0 *= 0.5f;  L1 *= 0.9f;  L2 *= 0.5f;  }
        *(float *)((int *)((char *)param_1 + EntityOffset(200 * 4)))  = L0;
        *(float *)((int *)((char *)param_1 + EntityOffset(0xc9 * 4))) = L1;
        *(float *)((int *)((char *)param_1 + EntityOffset(0xca * 4))) = L2;
    }

    Equipment_Draw(AsCharacter(param_1), 1);

    // ── Restaurar la luz base antes de las partes del cuerpo ────────────────
    //
    // DESVIACION FORZADA por el orden de este port.  En el binario las partes
    // del cuerpo se dibujan ANTES que las alas (L1020 vs L1239/L2342), asi que
    // el tinte de PK -- que se escribe entre medio, en L2310 -- alcanza solo a
    // las alas.  Aca el orden esta invertido: alas arriba, cuerpo abajo, con
    // lo cual una sola escritura no puede dejar las alas rojas y el cuerpo
    // normal: lo que tinta las alas tinta tambien el cuerpo.
    //
    // Se vuelve a poner la luz base justo antes del loop de partes.  El efecto
    // final es el del binario (alas rojas, cuerpo con su luz normal) sin tener
    // que reordenar los dos bloques de render, que estan muy anidados.
    *(float *)((int *)((char *)param_1 + EntityOffset(200 * 4)))  = local_60 + *(float *)(puVar13 + 0x3a);
    *(float *)((int *)((char *)param_1 + EntityOffset(0xc9 * 4))) = local_5c + *(float *)(puVar13 + 0x3b);
    *(float *)((int *)((char *)param_1 + EntityOffset(0xca * 4))) = local_58 + *(float *)(puVar13 + 0x3c);
    if ((void *)param_1 == Hero) {
        // El heroe no usa la luz del terreno (ver el bloque de mas arriba).
        float L0 = 1.0f, L1 = 1.0f, L2 = 1.0f;
        const unsigned char drink = CharacterAttribute
            ? *((unsigned char *)(uintptr_t)CharacterAttribute + 40) : 0;
        if (drink & 1) { L0 = 0.9f;   L1 = 0.5f;   L2 = 0.5f;   }
        if (drink & 2) { L0 *= 0.5f;  L1 *= 0.9f;  L2 *= 0.5f;  }
        *(float *)((int *)((char *)param_1 + EntityOffset(200 * 4)))  = L0;
        *(float *)((int *)((char *)param_1 + EntityOffset(0xc9 * 4))) = L1;
        *(float *)((int *)((char *)param_1 + EntityOffset(0xca * 4))) = L2;
    }

    // ── 7b. Body-part render loop (Ghidra RenderCharacter lines 1622-1700) ──────
    // Player.bmd is skeleton-only (numMesh=0); body geometry lives in separate
    // BMD models (HelmClass##/ArmorClass##/PantClass##/GloveClass##/BootClass##)
    // referenced by entity equipment slots and rendered here via RenderPartObject
    // (Entity_DrawAt) using the parent entity's animated bones.
    //
    // Equipment slot layout (6 entries, stride 0x18 bytes):
    //   [0] +0x1e0  BodyPart[0] (extra / unused)
    //   [1] +0x1f8  BodyPart[1]  — Helm    (HelmClass## 0x390-0x393)
    //   [2] +0x210  BodyPart[2]  — Armor   (ArmorClass## 0x397-0x39a)
    //   [3] +0x228  BodyPart[3]  — Pant    (PantClass## 0x39e-0x3a1)
    //   [4] +0x240  BodyPart[4]  — Glove   (GloveClass## 0x3a5-0x3a8)
    //   [5] +0x258  BodyPart[5]  — Boot    (BootClass## 0x3ac-0x3af)
    // Per slot layout:
    //   +0x00 short  model_idx (-1 if empty)
    //   +0x02 byte   level
    //   +0x03 byte   option
    // Gate: *(param_1 + 0x34f) == 0 (not hide-equipment state).
    // ── 7a-bis. NPC con modelo de jugador + SubType propio (IDA L1012-1042) ──
    // Caso del Golden Archer / esqueleto de Lorencia. CreateMonster case 236
    // (0x45CCF0 L803) crea la entidad como
    //     OpenNpc(390); c = CreateCharacter(Key, 390, ...);
    //     o->SubType (o+4) = 207;  o->Kind (o+132) = 4;  c+446 = 8;
    // o sea Type = 390 = MODEL_PLAYER. Con Type 390 el render cae en el loop de
    // body-parts de abajo, pero este NPC no tiene NINGUNA parte equipada
    // (+0x1e0…+0x258 todos -1) → no se dibujaría nada.
    //
    // El original tiene una rama previa: si Type == 390 y SubType está en
    // [206, 208] (MODEL_SKELETON1..3 — Data\Skill\Bones_Warrior / Bone_A /
    // Bone_C, cargados por OpenSkills 0x50B710), la entidad se dibuja como UN
    // solo modelo con RenderPartObject(SubType) y se SALTEA el loop de partes.
    // Hay dos variantes: NPC (Kind==4) en Lorencia (World==0) pasa
    // `8 * *(WORD*)(c+446)` como flags de render; el resto pasa 0.
    bool bSubTypeNpcRendered = false;
    if (sVar2 == 0x186) {
        int subType = *(int *)((char *)puVar13 + 4);
        if (subType >= 206 && subType <= 208) {
            float alphaST = *(float *)&((OBJECT*)(uintptr_t)(puVar13))->Alpha;
            int   flags   = 0;
            if (*(BYTE *)((char *)puVar13 + 0x84) == 4 && (int)gMapManager.GetCurrentMap() == 0) {
                flags = 8 * (int)*(unsigned short *)&((CHARACTER*)(uintptr_t)(param_1))->Level;
            }
            RenderPartObject((intptr_t)param_1, subType, 0,
                         (float *)((int *)((char *)param_1 + EntityOffset(200 * 4))), alphaST,
                         flags, 0, '\0', 0, '\x01', 0, 2);
            bSubTypeNpcRendered = true;
        }
    }

    if (!bSubTypeNpcRendered && *(char *)&((CHARACTER*)(uintptr_t)(param_1))->Change == '\0') {
        PART_t *piVar16 = AsCharacter(param_1)->BodyPart;   // int*-index: byte offset +0x1f4
        for (int nSlot = 6; nSlot > 0; nSlot--) {
            short sSlot = piVar16->Type;   // slot model_idx at -20 bytes
            if (sSlot != (short)-1) {
                int iVar9 = (int)sSlot;
                // Class byte @ entity+0x1BC (IDA sub_456770: *(BYTE*)(c + 444))
                // Original Ghidra port had `(int)param_1 + 0x6f` — 0x6f*4 = 0x1bc,
                // so the decomp was int-indexed (param_1[0x6f]) not byte-offset.
                // Byte-offset 0x6f is an unrelated field; reading it here made all
                // login demo characters render as DW (class=0). Fixed to 0x1bc.
                // 0.97.20: modelo propio de la pieza (catálogo).
                iVar9 = gContentCatalog.EntityDrawModel(param_1, iVar9);
                BYTE bClassByte = *(BYTE *)&((CHARACTER*)(uintptr_t)(param_1))->Class;
                *(BYTE *)(ModelsBase + iVar9 * BMD_STRIDE + 0x98 + BMD_FIELD_SHIFT) =
                    (BYTE)(((bClassByte & 7) << 1) | (bClassByte >> 3));
                // ── DIAG: log per-call to RenderPartObject (Entity_DrawAt) for char-select
                // dump scale, model addr, animCount@26, and 0 (cull thresh).
                if (SceneFlag == 4) {
                    int csSlot = (int)(((uintptr_t)param_1_ - (uintptr_t)CharactersClient) / CHARACTER_STRIDE);
                    if (csSlot >= 0 && csSlot < 5) {
                        static DWORD s_lastDA[5] = {0,0,0,0,0};
                        DWORD now = Platform::GetTimer().Ticks();
                        if (now - s_lastDA[csSlot] > 1000) {
                            // log only the FIRST body-part draw of this slot per second
                            s_lastDA[csSlot] = now;
                            void* bm = (void*)(ModelsBase + iVar9 * BMD_STRIDE);
                            float fScale = *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4)));
                        }
                    }
                }
                {
                    BYTE rawLvl = piVar16->Level;
                    BYTE rawOpt = piVar16->Option1;
                    // c+482 es el nivel RAW (0-15) del equipo; el shift <<3 lo
                    // encoda para que RenderPartObjectEffect lo decodifique con
                    // (val>>3)&0xF. FIEL a IDA (8 * *(BYTE*)(v76-18)).
                    UINT shiftedLvl = (UINT)rawLvl << 3;
                    RenderPartObject((intptr_t)param_1,
                                 iVar9,
                                 piVar16,
                                 (float *)((int *)((char *)param_1 + EntityOffset(200 * 4))),
                                 *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4))),
                                 shiftedLvl,
                                 rawOpt,
                                 '\0', 0, '\x01',
                                 (int)(size_t)param_3, 2);
                }
                // IDA RenderCharacter (0x456770 L1070-1104): la tela de los
                // pants Grand Soul (modelo 706 = MODEL_PANTS + 18).  Cada pieza
                // guarda su tela en part+0x14 (el DWORD al que apunta piVar16).
                // El port lo salteaba con la etiqueta "guild-mark related",
                // que era incorrecta: la capita de atras se movia pegada al
                // cuerpo en vez de simularse.
                if (iVar9 == 706 && piVar16->Cloth && *(float *)((int *)((char *)puVar13 + EntityOffset(0x5a * 4))) > 0.01f)
                    BMD_RenderMesh(piVar16->Cloth);

            }
            ++piVar16;   // advance to next slot (+0x18 bytes)
        }
        // IDA: RenderCharacter llama CreateGuildMark/RenderGuildMarkOnShield después de
        // renderizar las seis piezas, sólo para modelos de jugador visibles.
        const short guildMarkIndex = *(short*)&((CHARACTER*)(uintptr_t)(param_1))->GuildMarkIndex;
        if (guildMarkIndex >= 0 &&
            *(short*)((BYTE*)puVar13 + 2) == 390 &&
            *(float*)&((OBJECT*)(uintptr_t)(puVar13))->Alpha != 0.0f) {
            CreateGuildMark(guildMarkIndex, true);
            RenderGuildMarkOnShield((intptr_t)puVar13,
                          *(short*)&((CHARACTER*)(uintptr_t)(param_1))->BodyPart[2].Type);
        }
    }

    Equipment_Draw(AsCharacter(param_1), 2);

    if (sVar2 == 390) {
        // ── Capa del Magic Gladiator (IDA RenderCharacter L667-743) ───────────
        // La capa NO es una malla del modelo: es un objeto de **tela**
        // (cloth/verlet) construido con `sub_408130`, texturizado con
        // Robe01.jpg/Robe02.jpg = slots 490/491 (los carga `OpenPlayerTextures`
        // 0x507610, en Model/Model_Monsters.cpp).
        //
        //   Targetd = 0;
        //   if ((c[444] & 7) == 3 && o->Type == 390) Targetd = 1;   // clase 3 = MG
        //   if (c[747] == 55)                        Targetd = 1;   // evento
        //   if (EnableSoccer && guild == hero-guild/rival-guild) Targetd = 1;
        //   if (SoccerObserver && guild == either observer team) Targetd = 1;
        //   if (Targetd && !c->Cloth) { crear + anclar; }
        //   luego: si sub_408900(0.005,5) → tick por vtable+0xC, si no DeleteCloth
        //
        // Slot: `o + 384` = flag creada, `o + 388` = puntero al sistema de tela
        // (mismo par que usan los otros dos cloth ya portados en este archivo).
        {
            BYTE* cb = (BYTE*)param_1_;
            bool bCape = false;
            if (((AsCharacter(cb)->Class & 7) == 3) && (*(short*)((char*)puVar13 + 2) == 390))
                bCape = true;                    // Magic Gladiator
            if (AsCharacter(cb)->MonsterIndex == 55)
                bCape = true;

            // IDA RenderCharacter: Soccer gives the standard cloth cape to
            // both participating guilds.  The observer branch is also kept
            // because it is part of the same original predicate, even though
            // the current MuEmu build does not emit F3/23 observer state.
            const short guildIndex = AsCharacter(cb)->GuildMarkIndex;
            if (guildIndex != -1) {
                const char* guildName = Guild_GetMarkName(guildIndex);
                if (EnableSoccer && Hero) {
                    const short heroGuild = *(short*)&((CHARACTER*)(uintptr_t)(Hero))->GuildMarkIndex;
                    if (heroGuild != -1 &&
                        (strcmp(Guild_GetMarkName(heroGuild), guildName) == 0 ||
                         strcmp(GuildWarName, guildName) == 0)) {
                        bCape = true;
                    }
                }
                if (SoccerObserver &&
                    (strcmp(SoccerTeamName[0], guildName) == 0 ||
                     strcmp(SoccerTeamName[1], guildName) == 0)) {
                    bCape = true;
                }
            }

            if (bCape && AsObject(param_1)->Cloth)
                BMD_RenderMesh((void *)AsObject(param_1)->Cloth);
        }
    }
    RenderAttackBuffSparkles((BYTE*)param_1);
    Equipment_Draw(AsCharacter(param_1), CharacterEffects_LateStage);
    return puVar13;
}

#undef local_60
#undef local_5c
#undef local_58

// IDA: bloques de equipo de RenderCharacter (0x00456770).
// DESVIACION: avanzan y emiten una vez por paso, con huesos de simulación.
void Equipment_Tick(intptr_t entity, int highlighted)
{
    int *param_1 = (int *)entity, *puVar13 = (int *)entity;
    short sVar2 = AsObject(entity)->Type;
    BYTE bVar7 = AsCharacter(entity)->MonsterIndex;
    bool bDeferWing = false;
    UINT local_74 = 0;
    float fVar32 = (float)highlighted * 0.01f;
    float savedLight[3];
    memcpy(savedLight, (char *)param_1 + EntityOffset(800), sizeof(savedLight));
    Equipment_BeginCharacter(AsCharacter(static_cast<intptr_t>(entity)));
    EntityLodScale = 1.0f;
    Equipment_SetStage(0);
    // ── 5. Dual-wield / shield-glow weapon cases ─────────────────────────────
    if (bVar7 == 0x2a) {
        // Dual-axe: right weapon at Z=-40, left at Y=-40 angle=45
        short *psVar1 = (short *)((int *)((char *)param_1 + EntityOffset(0xa8 * 4)));
        *psVar1 = 0xea;
        *(char *)((int *)((char *)param_1 + EntityOffset(0xa9 * 4))) = 9;
        *(int*)&((CHARACTER*)(uintptr_t)param_1)->Wing.PlaySpeed = 0x3e4ccccd; // 0.2f alpha
        RenderLinkObject(0.0f, 0.0f, -40.0f, (intptr_t)param_1, (intptr_t)psVar1,
                     0xea, '\0', 0, '\0', '\x01', 0);
        *psVar1 = 0xeb;
        *(char *)((int *)((char *)param_1 + EntityOffset(0xa9 * 4))) = 0x3d;
        RenderLinkObject(0.0f, -40.0f, 45.0f, (intptr_t)param_1, (intptr_t)psVar1,
                     0xeb, '\0', 0, '\0', '\x01', 0);
    }
    else if ((bVar7 > 0x83) && (bVar7 < 0x87)) {
        // Special class shield / weapon glow
        short *psVar1 = (short *)((int *)((char *)param_1 + EntityOffset(0xa8 * 4)));
        *(char *)((int *)((char *)param_1 + EntityOffset(0xa9 * 4))) = 1;
        *(int*)&((CHARACTER*)(uintptr_t)param_1)->Wing.PlaySpeed = 0x3e4ccccd;
        if (bVar7 == 0x84) *psVar1 = 0x23a;
        if (bVar7 == 0x85) *psVar1 = 0x1a3;
        if (bVar7 == 0x86) { *psVar1 = 0x222; *(int *)(puVar13 + 3) = 0x3f666666; }
        RenderLinkObject(0.0f, 0.0f, 0.0f, (intptr_t)param_1, (intptr_t)psVar1,
                     (int)*psVar1, '\0', 0, '\x01', '\x01', 0);
    }


    float light[3];
    RequestTerrainLight(AsObject(entity)->Position[0], AsObject(entity)->Position[1], light);
    float local_60 = light[0], local_5c = light[1], local_58 = light[2];
    Equipment_SetStage(1);
    // ── 7. Entity type 0x186 weapon-slot arm render ──────────────────────────
    // (Local_74 = `Bind` de IDA RenderCharacter: arma a la espalda.)
    // +0x34E es SafeZone (NO dead_flag — el dead real es +0x2FD). Sólo se
    // renombró la variable; la lógica queda tal cual el decompile.
    {
        bool bSafeZone = *(char *)&((CHARACTER*)(uintptr_t)(param_1))->SafeZone != '\0';
        BYTE bAnim = *(BYTE *)&((OBJECT*)(uintptr_t)(puVar13))->CurrentAction;
        local_74 = (bSafeZone || (bAnim >= 0x5d && bAnim <= 0x7c)) ? 0 : 1;
        if (gMapManager.IsSwimmable(gMapManager.GetCurrentMap()) && (bAnim == 0x15 || bAnim == 0x1d))   // IDA: World == 7
            local_74 = 1;
        if (gMapManager.GetCurrentMap() > 10 && gMapManager.GetCurrentMap() < 0x11)
            local_74 = 0;
    }

    // ── Tinte de PK / de zona (IDA RenderCharacter L2310-2317) ──────────────
    //
    // SEGUNDA escritura de la luz del cuerpo.  Va aca a proposito: el cuerpo y
    // sus partes ya se dibujaron mas arriba con la luz base, asi que esto solo
    // afecta a lo que se renderiza DESPUES -- el bloque de armas y alas que
    // sigue (RenderLinkObject sobre c + 672).  De ahi que un PK se vea con el
    // cuerpo normal y las ALAS rojas, y no rojo entero.
    //
    // El `goto` del decompile (que saltaba de la rama de zona al cuerpo del
    // else) se reescribe con un flag: las dos ramas terminan poniendo 0.1 en
    // verde y azul, solo cambia el rojo.
    {
        const BYTE pkLevel = *(BYTE *)&((CHARACTER*)(uintptr_t)(param_1))->PK;
        bool bTint = false;
        if (pkLevel < 6) {
            // IDA L1137-1139: la rama `< 6` REESCRIBE la luz base.  No es un
            // duplicado de la escritura de mas arriba: es el reset que separa
            // lo ya dibujado de lo que viene.  En el binario borra aca el
            // tinte de las bebidas que dejo el bloque del heroe, de modo que
            // el CUERPO (L1020, antes) lo tiene y las ALAS (L1239, despues) no.
            // Sacarlo hace que el Ale tina tambien las alas.
            *(float *)((int *)((char *)param_1 + EntityOffset(200 * 4)))  = local_60 + *(float *)(puVar13 + 0x3a);
            *(float *)((int *)((char *)param_1 + EntityOffset(0xc9 * 4))) = local_5c + *(float *)(puVar13 + 0x3b);
            *(float *)((int *)((char *)param_1 + EntityOffset(0xca * 4))) = local_58 + *(float *)(puVar13 + 0x3c);

            // Override de escala por zona (World - 9 en [1..7])
            const int iSub = (int)gMapManager.GetCurrentMap() - 9;
            const BYTE bv2 = *(BYTE *)&((CHARACTER*)(uintptr_t)(param_1))->MonsterIndex;
            const bool bInRange =
                (0x55 < bv2 && bv2 < 0x5a) || (0x5b < bv2 && bv2 < 0x60) ||
                (0x72 < bv2 && bv2 < 0x77) || (0x78 < bv2 && bv2 < 0x7d) ||
                (0x7e < bv2 && bv2 < 0x83) || (0x84 < bv2 && bv2 < 0x89);
            if ((0 < iSub) && (iSub < 8) && bInRange && ((iSub / 3) != 0)) {
                *(float *)((int *)((char *)param_1 + EntityOffset(200 * 4))) = (float)(iSub / 3) * HalfScale;
                bTint = true;
            }
        } else {
            *(float *)((int *)((char *)param_1 + EntityOffset(200 * 4))) = 1.0f;   // PKLVL_KILLER: rojo
            bTint = true;
        }
        if (bTint) {
            *(float *)((int *)((char *)param_1 + EntityOffset(0xc9 * 4))) = 0.1f;
            *(float *)((int *)((char *)param_1 + EntityOffset(0xca * 4))) = 0.1f;
        }
    }

    bool bSkipWeaponLoop = false;
    if (sVar2 == 0x186) {
        // Equipped back items are rendered once by RenderCharacterBackItem below.
        // IDA 0x4582BC..0x45830A: Bind = SafeZone || greeting (93..124) ||
        // (World == 7 && swimming (21/29)), then cleared in Blood Castle.
        // Icarus (World == 10) does NOT set Bind. The duplicate block here used
        // World 10..16 + !SafeZone, drawing the elf's bow on bone 47 as well
        // as the normal hand attachment while flying in Icarus.

        // -- Arma del evento de Blood Castle sobre la espalda (EtcPart) -------
        // IDA LABEL_308: `if (World >= 11 && World <= 16 && c->EtcPart)`, con
        //     EtcPart 1 -> 570 (Staff)   2 -> 419 (Sword)   3 -> 546 (Bow)
        // y LinkBone 47.  `c->EtcPart` es el byte +0x2E8 (= param_1[0xba] con
        // param_1 como int*), que escribe el handler del 0x9B con el
        // EventItemLevel que manda el server.
        //
        // No va dentro de `if (Bind)`: en IDA vive en la rama contraria (`!Back ||
        // Type == -1`) y ademas Bind se fuerza a 0 en Blood Castle, asi que
        // siempre se alcanza.
        if ((gMapManager.GetCurrentMap() >= 11) && (gMapManager.GetCurrentMap() <= 16) &&
            (*(char *)((int *)((char *)param_1 + EntityOffset(0xba * 4))) != 0)) {
            *(BYTE *)((int *)((char *)param_1 + EntityOffset(0xa9 * 4))) = 0x2f;   // LinkBone = 47
            BYTE bAnim = *(BYTE *)&((OBJECT*)(uintptr_t)(puVar13))->CurrentAction;
            *(int*)&((CHARACTER*)(uintptr_t)param_1)->Wing.PlaySpeed = ((bAnim == 0x1e) || (bAnim == 0x1f)) ? 0x3f800000 : 0x3e800000;
            char cType = *(char *)((int *)((char *)param_1 + EntityOffset(0xba * 4)));
            int iSecType = (cType == 1) ? 0x23a :   // 570 Staff
                           (cType == 2) ? 0x1a3 :   // 419 Sword
                           (cType == 3) ? 0x222 : 0; // 546 Bow
            if (iSecType != 0) {
                RenderLinkObject(0.0f, 0.0f, 15.0f, (intptr_t)param_1, (intptr_t)((int *)((char *)param_1 + EntityOffset(0xa8 * 4))),
                             iSecType, 0, 0, 1, 1, 0);
            }
        }

        // Alas (c + 0x2A0).  DESVIACION (DLL WeaponView.cpp): se pueden ocultar.
        // DESVIACION (0.97.20): un ala con modelo del catálogo se dibuja después
        // del cuerpo, como en el 5.2 (RenderParts y después el ala): sus mallas
        // aditivas no escriben profundidad y el cuerpo la taparía siempre.
        if (*(short *)((int *)((char *)param_1 + EntityOffset(0xa8 * 4))) != -1 && !gUserSettings.GetAntilag(ANTILAG_WINGS) &&
            gContentCatalog.EntityDrawModel(param_1, *(short *)((int *)((char *)param_1 + EntityOffset(0xa8 * 4)))) >= MODEL_MAX_VANILLA) {
            bDeferWing = true;
        } else if (*(short *)((int *)((char *)param_1 + EntityOffset(0xa8 * 4))) != -1 && !gUserSettings.GetAntilag(ANTILAG_WINGS)) {
            *(BYTE *)((int *)((char *)param_1 + EntityOffset(0xa9 * 4))) = 0x2f;
            BYTE bAnim = *(BYTE *)&((OBJECT*)(uintptr_t)(puVar13))->CurrentAction;
            *(int*)&((CHARACTER*)(uintptr_t)param_1)->Wing.PlaySpeed = ((bAnim == 0x1e) || (bAnim == 0x1f)) ? 0x3f800000 : 0x3e800000;
            RenderLinkObject(0.0f, 0.0f, 15.0f, (intptr_t)param_1, (intptr_t)((int *)((char *)param_1 + EntityOffset(0xa8 * 4))),
                         (int)*(short *)((int *)((char *)param_1 + EntityOffset(0xa8 * 4))),
                         *(char *)&((CHARACTER*)(uintptr_t)(param_1))->Wing.Level,
                         *(BYTE *)&((CHARACTER*)(uintptr_t)(param_1))->Wing.Option1, '\0', '\x01', 0);
        }

        // Wings / shield bone (slot 0xae == 0x331)
        if (*(short *)((int *)((char *)param_1 + EntityOffset(0xae * 4))) == 0x331) {
            *(BYTE *)((int *)((char *)param_1 + EntityOffset(0xaf * 4))) = 0x22;
            *(int*)&((CHARACTER*)(uintptr_t)param_1)->Helper.PlaySpeed = 0x3f000000; // 0.5f
            RenderLinkObject(20.0f, 0.0f, 0.0f, (intptr_t)param_1, (intptr_t)((int *)((char *)param_1 + EntityOffset(0xae * 4))),
                         0x331,
                         *(char *)&((CHARACTER*)(uintptr_t)(param_1))->Helper.Level,
                         local_74, '\0', '\x01', 0);
            // Trail spawn at transformed bone position
            float fOff[3] = { 20.0f, 0.0f, 15.0f };
            float fWorldPos[3];
            BMD_TransformPosition((void *)(ModelsBase + (int)*(short *)((intptr_t)puVar13 + 2) * BMD_STRIDE),
                         (float *)((intptr_t)AsCharacter(puVar13)->Helper.LinkBone * 0x30 + (intptr_t)AsObject(puVar13)->BoneMatrices),
                         fOff, fWorldPos, '\x01');
            float fColor2[3] = { fVar32 * HalfScale, 0.0f, 0.0f };
            Equipment_AddSprite(0x47e, fWorldPos, 1.5f, fColor2, (intptr_t)puVar13, 0, 0);
        }

        // ── Helper render (IDA 1267-1288) ──────────────────────────────────
        // Pet helper (Type 817) attached at bone 34 of player.
        Render_PlayerHelper((intptr_t)param_1, (intptr_t)puVar13);

        // ── Back-render decision (port WeaponView.cpp:49) ───────────────────
        // Si bBindBack=1, renderiza armas en la espalda (LinkBone
        // 47) y se SALTA Render_PlayerWeaponLoop. Caso típico: safe-zone.
        int bBindBack = RenderCharacterBackItem((intptr_t)param_1, (intptr_t)puVar13);

        bSkipWeaponLoop = bBindBack != 0;
    }

    // IDA LABEL_330 is reached by every entity. Only the back-item/wing/helper
    // block above is player-specific; ordinary monster weapons continue through
    // the shared two-slot renderer.
    if (!bSkipWeaponLoop)
        Render_PlayerWeaponLoop((intptr_t)param_1, (intptr_t)puVar13);


    Equipment_SetStage(2);
    if (bDeferWing) {
        *(BYTE *)((int *)((char *)param_1 + EntityOffset(0xa9 * 4))) = 0x2f;
        BYTE bAnim = *(BYTE *)&((OBJECT*)(uintptr_t)(puVar13))->CurrentAction;
        *(int*)&((CHARACTER*)(uintptr_t)param_1)->Wing.PlaySpeed = ((bAnim == 0x1e) || (bAnim == 0x1f)) ? 0x3f800000 : 0x3e800000;
        RenderLinkObject(0.0f, 0.0f, 15.0f, (intptr_t)param_1, (intptr_t)((int *)((char *)param_1 + EntityOffset(0xa8 * 4))),
                     (int)*(short *)((int *)((char *)param_1 + EntityOffset(0xa8 * 4))),
                     *(char *)&((CHARACTER*)(uintptr_t)(param_1))->Wing.Level,
                     *(BYTE *)&((CHARACTER*)(uintptr_t)(param_1))->Wing.Option1, '\0', '\x01', 0);
    }


    memcpy((char *)param_1 + EntityOffset(800), savedLight, sizeof(savedLight));
    Equipment_EndCharacter();
}
