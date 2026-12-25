#include "stdafx.h"
#include "ModelTypes.h"
#include "ObjectPose.h"
#include "ObjectBounds.h"
#include "functions.h"
#include "globals.h"
#include "TransformWorkers.h"
#include "TransformMath.h"
#include "ResourceTables.h"
#include "ClothTypes.h"

// IDA: preparación de pose de Calc_RenderObject (0x004FAA70).
// El destino explícito permite preparar huesos SIM sin utilizar el buffer
// de la entidad que el render puede sobrescribir con una pose interpolada.
static void PrepareContext(OBJECT* entity, void* model)
{
    BMD& context = *AsModel(model);
    // Copiar los bits, incluidas cargas NaN y ceros con signo, como los DWORD originales.
    memcpy(&context.BodyScale, &entity->Scale, sizeof(context.BodyScale));
    context.CurrentAction = entity->CurrentAction;
    memcpy(context.BodyOrigin, entity->Position, sizeof(context.BodyOrigin));
    // Desplazamiento Y especial para la elfa (0x14B) y su variante (0x14A).
    short cls = AsObject(entity)->Type;
    if (cls == 0x14b) {
        context.BodyOrigin[1] = entity->Position[1] + 60.0f;
    } else if (cls == 0x14a) {
        context.BodyOrigin[1] = entity->Position[1] + 120.0f;
    }
}
static bool ReuseBones(OBJECT*, void*, float*, char) { return false; }
void ObjectPose_PrepareBones(OBJECT* entity, void* model, float* bones, char translate)
{
    PrepareContext(entity,model);
    if (ReuseBones(entity,model,bones,translate)) return;
    DWORD priorFrame;
    memcpy(&priorFrame, &AsObject(entity)->PriorAnimationFrame, sizeof(priorFrame));
    BMD_Animation(model, bones, AsObject(entity)->AnimationFrame, priorFrame,
                  AsObject(entity)->PriorAction, reinterpret_cast<unsigned int*>(entity->Angle),
                  entity->HeadAngle, '\0', translate == '\0');
}

// La caja normal no depende de mallas ni huesos. Sólo el editor 2 necesita
// transformar la geometría para obtener sus extremos; LOD 0 no dibuja.
void ObjectPose_PrepareBounds(OBJECT* entity, char translate)
{
    OBJECT &o = *AsObject(entity);
    if (o.Alpha < 0.01f) return;
    if (EditFlag == 2) {
        Calc_RenderObject(entity, translate, 0);
        return;
    }
    float origin[3] = { o.Position[0], o.Position[1], o.Position[2] };
    if (o.Type == 0x14b) origin[1] += 60.0f;
    else if (o.Type == 0x14a) origin[1] += 120.0f;
    ObjectBounds_Build(o.BoundingBoxMin, o.BoundingBoxMax, origin, o.OBB);
}

void ObjectPose_PrepareSimulation(OBJECT* entity, char translate)
{
    OBJECT &o = *AsObject(entity);
    if (o.Alpha < 0.01f) return;
    if (EditFlag == 2) {
        Calc_RenderObject(entity, translate, 0);
        return;
    }
    BMD* model = AsModel(ModelsBase) + o.Type;
    model->BodyHeight = 0.0f;
    float *bones = o.EnableBoneMatrix ? (float *)o.BoneMatrices : (float *)&BoneScratchRoot;
    ObjectPose_PrepareBones(entity, model, bones, translate);
    ObjectPose_PrepareBounds(entity, translate);
}

// IDA: Draw_RenderObject (0x004FAE00), estatuas de Blood Castle.
// DESVIACION: fragmentos, audio y desactivación se producen en SIM, aun sin draw.
void ObjectPose_TickMeshEvents(OBJECT* entity, void *model, float *bones, char translate)
{
    OBJECT &o = *AsObject(entity);
    if (!o.Live || o.Alpha < 0.01f) return;
    const bool dead = o.CurrentAction == 6;
    const bool materializing = o.Type == 330 && (int)MoveSceneFrame - o.InitialSceneFrame < 25;
    if (!((o.Type == 331 && dead) || (o.Type == 330 && (dead || materializing)))) return;
    float bounds[15];
    Skeleton_Transform(model, bones, o.BoundingBoxMin, o.BoundingBoxMax, bounds, translate);
    if (dead) o.Live = 0;
    PlayBuffer(106, 0, 0);
    BMD__RenderMeshEffect(model, 0, o.Type == 330 ? 260 : 262);
}

// IDA: BMD_Animation (0x00440060)
// Computes animated bone transforms for the current frame.
// param_1 = bone transform array (param_1[bone * 0x30] = 3x4 matrix per bone)
// param_2 = anim speed (float), param_3 = RGBA color, param_4 = current anim index,
// param_5 = RGBA ptr (root-bone position hint), param_6 = position offset float[3],
// param_7/8 = flags for root-bone translation.
// Output: bone quaternion+position stored in BoneQuaternionScratch (bone*0x10 stride).
//         Final bone matrices written to param_1 (3x4 per bone).
// DESVIACION: scratch explícito para calcular poses independientes en un lote.
// La entrada histórica de BMD conserva sus temporales y escrituras originales.
static void AnimateWithScratch(void* this_, float* param_1, float param_2, unsigned int param_3,
                           unsigned char param_4, unsigned int* param_5,
                           float* param_6, char param_7, char param_8,
                           char* quaternionScratch, float* parentScratch) {
    BMD& model = *AsModel(this_);
    // clamp anim indices to bone count
    short boneCount = model.NumActions;
    if (boneCount <= (short)(unsigned short)param_4)
        param_4 = 0;
    if (boneCount <= (short)(unsigned short)model.CurrentAction)
        model.CurrentAction = 0;
    // store current color/frame in model header
    memcpy(&model.BodyAngle[0], param_5 + 0, sizeof(float));
    memcpy(&model.BodyAngle[1], param_5 + 1, sizeof(float));
    memcpy(&model.BodyAngle[2], param_5 + 2, sizeof(float));
    model.CurrentAnimation = param_2;
    // compute fractional frame and frame indices
    long long lv = (long long)(int)param_2;
    short curFrame = (short)lv;
    model.CurrentAnimationFrame = curFrame;
    float fFrac = param_2 - (float)(int)curFrame;
    float fFrac2 = 1.0f - fFrac;
    // param_3 es realmente `float PriorFrame` (IDA firma), no un entero. La firma
    // C nuestra lo declara `unsigned int` porque el caller en Calc_RenderObject lo
    // carga con *(DWORD*)(entity+0x10c) y los bits del float caben en un DWORD.
    // Hay que reinterpretar las bits → float y truncar a int
    // (== IDA: v12 = (long long)PriorFrame; v39 = v12).
    float priorFrame;
    memcpy(&priorFrame, &param_3, 4);
    int v39 = (int)priorFrame;
    if (boneCount > 0) {
        const ModelAnimationAction* actions = reinterpret_cast<const ModelAnimationAction*>(model.Actions);
        const ModelAnimationAction* animA = actions + param_4;
        if (animA->FrameCount <= v39) v39 = 0;
        // IDA también clamp this[+0xA8] contra anim[this+0xA0]'s length:
        //   if ( v11 >= *(short *)(16 * *(unsigned char*)(This+160) + v13 + 8) )
        //       *(_WORD *)&((BMD*)(uintptr_t)(This))->CurrentAnimationFrame = 0;
        int animBIdxClamp = model.CurrentAction;
        const ModelAnimationAction* animBHdr = actions + animBIdxClamp;
        if (animBHdr->FrameCount <= model.CurrentAnimationFrame)
            model.CurrentAnimationFrame = 0;
        // per-bone loop: interpolate quaternions and build transforms
        for (int boneIdx = 0; boneIdx < (int)(short)model.NumBones; boneIdx++) {
            const ModelAnimationBone* bonePtr = reinterpret_cast<const ModelAnimationBone*>(model.Bones) + boneIdx;
            if (bonePtr->Dummy == '\0') {
                const ModelAnimationKeys* animPtrA = bonePtr->Keys + param_4;
                const ModelAnimationKeys* animPtrB = bonePtr->Keys + model.CurrentAction;
                float quatA[4], quatB[4];
                if (boneIdx == model.BoneHead) {
                    // root bone: leer Euler angles (3 floats, stride 0xc) y
                    // convertir a quat via EulerToQuat (EulerToQuat), con los 3 componentes:
                    // EulerToQuat lee también Y (línea 25: v5 = a1[1]*0.5).
                    // IDA: v43[1] = *(_DWORD *)(v21 + 4); (Y sin ajuste HeadAngle)
                    float posA[4], posB[4];
                    int   curFrameB = model.CurrentAnimationFrame;
                    posA[0] = animPtrA->EulerAngles[v39 * 3 + 0]     - param_6[0] * DegToRad2;
                    posA[1] = animPtrA->EulerAngles[v39 * 3 + 1];
                    posA[2] = animPtrA->EulerAngles[v39 * 3 + 2] - param_6[1] * DegToRad2;
                    posB[0] = animPtrB->EulerAngles[curFrameB * 3 + 0]     - param_6[0] * DegToRad2;
                    posB[1] = animPtrB->EulerAngles[curFrameB * 3 + 1];
                    posB[2] = animPtrB->EulerAngles[curFrameB * 3 + 2] - param_6[1] * DegToRad2;
                    EulerToQuat(posA, quatA, 0, 0);
                    EulerToQuat(posB, quatB, 0, 0);
                } else {
                    // regular bone: read quaternion from anim table
                    int frameOff = v39 * 0x10;
                    quatA[0] = animPtrA->Quaternions[frameOff / 4 + 0];
                    quatA[1] = animPtrA->Quaternions[frameOff / 4 + 1];
                    quatA[2] = animPtrA->Quaternions[frameOff / 4 + 2];
                    quatA[3] = animPtrA->Quaternions[frameOff / 4 + 3];
                    int frameOffB = model.CurrentAnimationFrame * 0x10;
                    quatB[0] = animPtrB->Quaternions[frameOffB / 4 + 0];
                    quatB[1] = animPtrB->Quaternions[frameOffB / 4 + 1];
                    quatB[2] = animPtrB->Quaternions[frameOffB / 4 + 2];
                    quatB[3] = animPtrB->Quaternions[frameOffB / 4 + 3];
                }
                // slerp between quatA and quatB
                // IDA: `(char *)&unk_5826E18 + 16 * boneIdx` — paso de 16 BYTES.
                // Con `&BoneQuaternionScratch` (DWORD*) el paso salía de 64 bytes.
                int quatBone = boneIdx;
                if (quatBone < 0 || quatBone >= 200) quatBone = 0;   // guard: la tabla es de 200 huesos
                float* outQuat = (float*)(quaternionScratch + quatBone * 0x10);
                int same = Terrain_QuadEqual(quatA, quatB, 0, 0);
                if (!same)
                    QuatSlerp(quatA, quatB, fFrac, outQuat);
                else { outQuat[0]=quatA[0]; outQuat[1]=quatA[1]; outQuat[2]=quatA[2]; outQuat[3]=quatA[3]; }
                // quaternion to 3x3 rotation matrix, embedded in a 3x4.
                // QuatToMatrix solo escribe posiciones [0,1,2,4,5,6,8,9,10] (9 floats de
                // 3x3). Las posiciones 3,7,11 (columna de translación) las lee
                // R_ConcatTransforms: zero-init + inyectar tX/tY/tZ abajo.
                float rot33[12] = {0};
                QuatToMatrix(outQuat, rot33, 0, 0);
                // get translation from frame keys (3 floats × priorFrameInt)
                float* ptransA = animPtrA->Positions + v39 * 3;
                float* ptransB = animPtrB->Positions + model.CurrentAnimationFrame * 3;
                float tX, tY, tZ;
                if (boneIdx == 0 &&
                    (actions[param_4].LockPositions != '\0' ||
                     actions[model.CurrentAction].LockPositions != '\0')) {
                    // root-bone override: IDA toma frame 0 de animB (NO animA)
                    //   v52 = **(float **)v17;              // v17 = animB
                    //   v53 = *(float *)(*(_DWORD *)v17+4);
                    // Antes usábamos *animPtrA → offset origen equivocado en anim
                    // de transición entre acciones (animA≠animB).
                    tX = animPtrB->Positions[0];
                    tY = animPtrB->Positions[1];
                    tZ = fFrac * ptransB[2] + fFrac2 * ptransA[2] + model.BodyHeight;
                } else {
                    tX = fFrac2 * ptransA[0] + fFrac * ptransB[0];
                    tY = fFrac * ptransB[1] + fFrac2 * ptransA[1];
                    tZ = fFrac * ptransB[2] + fFrac2 * ptransA[2];
                }
                // apply parent transform
                short parentIdx = bonePtr->Parent;
                float* parentMat;
                if (parentIdx == -1) {
                    if (param_7 == '\0') {
                        Matrix_BuildFromEuler(model.BodyAngle, parentScratch);
                        if (param_8 != '\0') {
                            // Se escalan los 9 elementos rotacionales (3x3 completa), no sólo la
                            // diagonal (cross-ref con 5.2 ZzzBMD.cpp:153-159; el decompile de IDA se lee
                            // mal ahí):
                            //   for (y=0; y<3; y++)
                            //     for (x=0; x<3; x++)
                            //       ParentMatrix[y][x] *= BodyScale;
                            // Translate flag escribe BodyOrigin en columna [3].
                            float sc = model.BodyScale;
                            float* pm = parentScratch;
                            // Scale full 3x3 rotation block (rows 0..2, cols 0..2).
                            // Layout: pm[y*4 + x] for row y, col x.
                            for (int y = 0; y < 3; ++y) {
                                for (int x = 0; x < 3; ++x) {
                                    pm[y * 4 + x] *= sc;
                                }
                            }
                            // Translation column [y][3] = BodyOrigin[y].
                            pm[3]  = model.BodyOrigin[0];  // BodyOrigin[0]
                            pm[7]  = model.BodyOrigin[1];  // BodyOrigin[1]
                            pm[11] = model.BodyOrigin[2];  // BodyOrigin[2]
                        }
                    }
                    parentMat = parentScratch;
                } else {
                    parentMat = param_1 + parentIdx * 12;
                }
                // Inject bone translation into rot33's 3x4 translation column.
                rot33[3]  = tX;
                rot33[7]  = tY;
                rot33[11] = tZ;
                R_ConcatTransforms(parentMat, rot33, param_1 + boneIdx * 12);
            }
        }
    }
}


void __cdecl BMD_Animation(void* model, float* bones, float frame, unsigned int priorFrame,
    unsigned char priorAction, unsigned int* angles, float* head, char special, char translate)
{
    AnimateWithScratch(model,bones,frame,priorFrame,priorAction,angles,head,special,translate,
        BoneQuaternionScratch,&RootBoneMatrix);
}

// Sin lote paralelo de poses: el cliente 0.97d calcula cada pose en serie.
void ObjectPose_BeginBatch() {}
void ObjectPose_EndBatch() {}
bool ObjectPose_RestoreGeometry(void*,const float*,float,char,
    const float*,const float*,float*,float*,float*) { return false; }
