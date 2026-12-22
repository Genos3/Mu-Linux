// MathLib.cpp — 3D vector/matrix, legacy angle and BMD transform helpers.
// Merged from Math_3D.cpp, Math_LegacyAngle.cpp and Math_LegacyTransforms.cpp.

#include "stdafx.h"
#include "ITimer.h"
#include <cstdint>
#include "globals.h"
#include "functions.h"
#include "Net.h"
#include "structs.h"

// Math_3D.cpp
// Vector_Rotate @ 0x004fa0b0  — Vec3_TransformByMatrix
// Matrix_BuildFromEuler @ 0x004f9db0  — EulerToMatrix3x4
//
// Vec3_TransformByMatrix:
//   Transforms a 3-component vector (param_1) by a 3x4 column-major
//   rotation/scale matrix (param_2) and stores the result in param_3.
//   param_2 layout (float[]): [0,1,2] col0, [4,5,6] col1, [8,9,10] col2
//
// EulerToMatrix3x4:
//   Builds a 3x4 rotation matrix from Euler angles (param_1[0]=X,
//   param_1[1]=Y, param_1[2]=Z, in degrees).
//   Multiplies each angle by Math_DegreesToRadians (degrees-to-radians: π/180).
//   Translation column (indices 3,7,11) is zeroed.
//
// Globals:
//   Math_DegreesToRadians — degrees-to-radians constant (π/180)



float* __cdecl Vector_Rotate(float *param_1,float *param_2,float *param_3)

{
  *param_3 = *param_1 * *param_2 + param_2[2] * param_1[2] + param_2[1] * param_1[1];
  param_3[1] = param_2[6] * param_1[2] + param_2[5] * param_1[1] + param_2[4] * *param_1;
  param_3[2] = param_2[10] * param_1[2] + param_2[9] * param_1[1] + param_2[8] * *param_1;
  return param_3;
}

/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

void __cdecl Matrix_BuildFromEuler(float *param_1,float *param_2)

{
  float fVar1;
  float fVar2;
  float fVar3;
  float fVar4;
  float fVar5;
  float10 fVar6;
  float10 fVar7;
  float10 fVar8;

  fVar6 = (float10)fsin((float10)param_1[2] * (float10)Math_DegreesToRadians);
  fVar1 = (float)fVar6;
  fVar7 = (float10)fcos((float10)param_1[2] * (float10)Math_DegreesToRadians);
  fVar6 = (float10)fsin((float10)param_1[1] * (float10)Math_DegreesToRadians);
  fVar2 = (float)fVar6;
  fVar6 = (float10)fcos((float10)param_1[1] * (float10)Math_DegreesToRadians);
  fVar3 = (float)fVar6;
  fVar4 = *param_1;
  fVar6 = (float10)Math_DegreesToRadians;
  fVar8 = (float10)fsin((float10)fVar4 * fVar6);
  param_2[3] = 0.0;
  param_2[7] = 0.0;
  param_2[0xb] = 0.0;
  fVar5 = (float)fVar8;
  fVar6 = (float10)fcos((float10)fVar4 * fVar6);
  fVar4 = (float)fVar6;
  *param_2 = (float)((float10)fVar3 * fVar7);
  param_2[4] = fVar3 * fVar1;
  param_2[8] = -fVar2;
  param_2[1] = (float)((float10)fVar5 * (float10)fVar2 * fVar7 - (float10)fVar4 * (float10)fVar1);
  param_2[5] = (float)((float10)fVar4 * fVar7 + (float10)fVar5 * (float10)fVar2 * (float10)fVar1);
  param_2[9] = fVar5 * fVar3;
  param_2[2] = (float)((float10)fVar5 * (float10)fVar1 + (float10)fVar4 * (float10)fVar2 * fVar7);
  param_2[6] = (float)((float10)fVar4 * (float10)fVar2 * (float10)fVar1 - (float10)fVar5 * fVar7);
  param_2[10] = fVar4 * fVar3;
  return;
}


// Vector_InverseRotate @ 0x004fa110
//
// Vec3_TransformByMatrix_RowMajor — transforms a 3-component vector by a
// row-major 3x4 matrix (contrast with Vector_Rotate which uses column-major).
// param_2 layout: [0,1,2] row0, [4,5,6] row1, [8,9,10] row2
//   out[0] = dot(in, col0) = m[0]*x + m[4]*y + m[8]*z
//   out[1] = dot(in, col1) = m[1]*x + m[5]*y + m[9]*z
//   out[2] = dot(in, col2) = m[2]*x + m[6]*y + m[10]*z

void __cdecl Vector_InverseRotate(float *param_1,float *param_2,float *param_3)

{
  *param_3 = *param_1 * *param_2 + param_2[4] * param_1[1] + param_2[8] * param_1[2];
  param_3[1] = param_2[5] * param_1[1] + param_2[9] * param_1[2] + param_2[1] * *param_1;
  param_3[2] = param_2[6] * param_1[1] + param_2[10] * param_1[2] + param_2[2] * *param_1;
  return;
}


// Triangle_ComputeNormal @ 0x004fa4d0
//
// Vec3_TriangleNormal — computes the normalized surface normal of a triangle
// defined by three points (param_1, param_2, param_3), storing the result in
// param_4.  Uses the cross product of the two edge vectors:
//   edge1 = param_2 - param_1
//   edge2 = param_3 - param_1
//   normal = normalize(cross(edge2, edge1))
// No-op if the cross product length is zero (degenerate triangle).
//
// Globals:
//   FloatZero — float constant 0.0 (degenerate-length guard)

/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

void __cdecl Triangle_ComputeNormal(float *param_1,float *param_2,float *param_3,float *param_4)

{
  float fVar1;
  float fVar2;
  float fVar3;
  float fVar4;

  fVar1 = (param_3[2] - param_1[2]) * (param_2[1] - param_1[1]) -
          (param_3[1] - param_1[1]) * (param_2[2] - param_1[2]);
  fVar2 = (*param_3 - *param_1) * (param_2[2] - param_1[2]) -
          (*param_2 - *param_1) * (param_3[2] - param_1[2]);
  fVar3 = (*param_2 - *param_1) * (param_3[1] - param_1[1]) -
          (*param_3 - *param_1) * (param_2[1] - param_1[1]);
  fVar4 = SQRT(fVar1 * fVar1 + fVar2 * fVar2 + fVar3 * fVar3);
  if (fVar4 != (float)FloatZero) {
    *param_4 = fVar1 / fVar4;
    param_4[1] = fVar2 / fVar4;
    param_4[2] = fVar3 / fVar4;
    return;
  }
  return;
}


// Vector_Transform @ 0x004fa170 — Vec3_TransformByMatrix_WithTranslate
// Transforms a 3-component vector (param_1) by a 3x4 matrix (param_2)
// where the translation column is included (indices 3, 7, 11).
// Contrast with Vector_Rotate which uses pure rotation (no translation term).
// Used by Sprite_DrawTexturedQuad (RenderSprite_0) to project world→screen.
void __cdecl Vector_Transform(float *param_1,float *param_2,float *param_3)
{
  *param_3 = *param_1 * *param_2 + param_2[2] * param_1[2] + param_2[1] * param_1[1] + param_2[3];
  param_3[1] = param_2[6] * param_1[2] + param_2[5] * param_1[1] + param_2[4] * *param_1 +
               param_2[7];
  param_3[2] = param_2[10] * param_1[2] + param_2[9] * param_1[1] + param_2[8] * *param_1 +
               param_2[0xb];
  return;
}


// IDA: TransformPosition (0x004409A0)
// BMD_TransformPosition @ 0x004409a0 — Matrix_TransformPoint (thiscall)
// Transforms param_2 by matrix param_1 (via Vector_Transform).
// If param_4 != 0: applies scale (this->+0x68) + offset (this->+0x6c/70/74).
// Otherwise: pure transform, result in param_3.
//
// Ojo: Vector_Transform escribe 3 floats contiguos: el destino tiene que ser un
// array, no tres locales sueltas (MSVC no garantiza que queden contiguas).
void __cdecl BMD_TransformPosition(void *this_,float *param_1,float *param_2,float *param_3,char param_4)
{
  if (param_4 != '\0') {
    float local_buf[3];   // contiguo
    Vector_Transform(param_2,param_1, local_buf);
    const BMD& model = *AsModel(this_);
    float scale = model.BodyScale;
    // ── DIAG: log first call per second per slot to see this_ + 0x6c..74
    {
      static DWORD s_lastTP = 0;
      DWORD now = Platform::GetTimer().Ticks();
      if (now - s_lastTP > 1000) {
        s_lastTP = now;
      }
    }
    param_3[0] = scale * local_buf[0] + model.BodyOrigin[0];
    param_3[1] = scale * local_buf[1] + model.BodyOrigin[1];
    param_3[2] = scale * local_buf[2] + model.BodyOrigin[2];
    return;
  }
  Vector_Transform(param_2,param_1,param_3);
  return;
}

// Math_LegacyAngle.cpp — Math_GetAngleFromPoints.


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


// Particle / angle helpers

// IDA: FUN_0043e430 @ 0x0043E430 — Math_GetAngleFromPoints(x1,y1,x2,y2)
// Computes clockwise angle 0..359 from point (x1,y1) toward (x2,y2).
// Uses x87 fpatan(dy/dx,1) then ftol; adds 180 if x2<x1; wraps negative.
int __cdecl Math_GetAngleFromPoints(float param_1, float param_2, float param_3, float param_4) {
    double fVar2;
    if ((double)param_3 - (double)param_1 == 0.0) {
        fVar2 = 0.0;
    } else {
        fVar2 = ((double)param_2 - (double)param_4) / ((double)param_3 - (double)param_1);
    }
    // IDA: (std::int64_t)(atan2(v5, 1.0) * 57.295776) -- en GRADOS.  El port
    // truncaba los radianes (quedaba en -1..1), asi que el agrupamiento de los
    // pajaros (sub_43E680, unico caller) solo giraba hacia 0 o 180 grados y no
    // formaban los circulos del original.
    int iVar1 = (int)(long long)(atan2(fVar2, 1.0) * 57.295776);
    if (param_3 < param_1) iVar1 += 0xb4;   // 180
    if (iVar1 < 0)         iVar1 += 0x168;  // 360
    return (0x168 - iVar1) % 0x168;
}


// Monster/Scene data loaders

// Math_LegacyTransforms.cpp — AngleMatrix, VectorIRotate, BMD__TransformPosition y FaceNormalize.

extern "C" DWORD GoldenArcherOpenType;
extern void __cdecl operator_delete(void* ptr);
extern void ClearActionObject(void);
#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y) (0)
#endif
#ifndef LODWORD
#define LODWORD(x) (*((DWORD*)&(x)))
#define HIDWORD(x) (*(((DWORD*)&(x))+1))
#define SLOBYTE(x) (*((char*)&(x)))
#define SLOWORD(x) (*((short*)&(x)))
#define SLODWORD(x) (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x) (*((unsigned char*)&(x)))
#define HIBYTE(x) (*(((unsigned char*)&(x))+1))
#define LOWORD(x) (*((unsigned short*)&(x)))
#define HIWORD(x) (*(((unsigned short*)&(x))+1))
#endif
#define ITEM_SPECIAL_SKILL_OPTION 0
#define ITEM_SPECIAL_LUCK_OPTION 1
#define ITEM_OPTION_ADD_PHYSI_DAMAGE_CODE 60
#define ITEM_OPTION_ADD_MAGIC_DAMAGE_CODE 61
#define ITEM_OPTION_ADD_DEFENSE_RATE_CODE 62
#define ITEM_OPTION_ADD_DEFENSE_CODE 63
#define ITEM_OPTION_ADD_EXCELLENT_DAMAGE_CODE 72
// AngleMatrix @ 0x004F9DB0 (50 lines) — Build 3x4 rotation matrix from Euler angles
// Standard Quake/Half-Life convention:
//   angles[0] = PITCH (rotation around Y)
//   angles[1] = YAW   (rotation around Z)
//   angles[2] = ROLL  (rotation around X)
// Mapeo sP→angles[0], sY→angles[1], sR→angles[2] (verificado contra 0x004F9DB0).
// Ojo: combinarlos con otra convencion deja rot=(0,0,180) como Rx(180) (modelo
// patas arriba) en vez de Rz(180).
void __cdecl AngleMatrix(float *angles, float (*matrix)[4]) {
    float deg2rad = 0.017453292f; // pi/180 = DAT_00552ce8
    float sP = sinf(angles[0] * deg2rad), cP = cosf(angles[0] * deg2rad); // pitch
    float sY = sinf(angles[1] * deg2rad), cY = cosf(angles[1] * deg2rad); // yaw
    float sR = sinf(angles[2] * deg2rad), cR = cosf(angles[2] * deg2rad); // roll

    matrix[0][0] = cY * cR;
    matrix[0][1] = sP * sY * cR - cP * sR;
    matrix[0][2] = sP * sR + cP * sY * cR;
    matrix[0][3] = 0.0f;
    matrix[1][0] = cY * sR;
    matrix[1][1] = cP * cR + sP * sY * sR;
    matrix[1][2] = cP * sY * sR - sP * cR;
    matrix[1][3] = 0.0f;
    matrix[2][0] = -sY;
    matrix[2][1] = sP * cY;
    matrix[2][2] = cP * cY;
    matrix[2][3] = 0.0f;
}

// VectorIRotate @ 0x004FA110 (20 lines) — Inverse-rotate vector by matrix (transpose multiply)
// out = M^T * in1 (rotation only, ignores translation column)
void __cdecl VectorIRotate(float *in1, float (*matrix)[4], float *out) {
    out[0] = in1[0] * matrix[0][0] + in1[1] * matrix[1][0] + in1[2] * matrix[2][0];
    out[1] = in1[0] * matrix[0][1] + in1[1] * matrix[1][1] + in1[2] * matrix[2][1];
    out[2] = in1[0] * matrix[0][2] + in1[1] * matrix[1][2] + in1[2] * matrix[2][2];
}

// BMD__TransformPosition @ 0x004409A0 (67 lines) — Transform position through bone matrix
// If Translate: result = scale * (Matrix * Pos) + origin
// If !Translate: result = Matrix * Pos (direct transform)
void __fastcall BMD__TransformPosition(void *This, float (*BoneMatrix)[4], float *Pos, float *WorldPos, bool Translate) {
    // VectorTransform: WorldPos = BoneMatrix * Pos
    float temp[3];
    float *dst = Translate ? temp : WorldPos;
    dst[0] = Pos[0] * BoneMatrix[0][0] + Pos[1] * BoneMatrix[0][1] + Pos[2] * BoneMatrix[0][2] + BoneMatrix[0][3];
    dst[1] = Pos[0] * BoneMatrix[1][0] + Pos[1] * BoneMatrix[1][1] + Pos[2] * BoneMatrix[1][2] + BoneMatrix[1][3];
    dst[2] = Pos[0] * BoneMatrix[2][0] + Pos[1] * BoneMatrix[2][1] + Pos[2] * BoneMatrix[2][2] + BoneMatrix[2][3];

    if (Translate) {
        // Scale by BMD scale factor and add origin
        const BMD& model = *AsModel(This);
        float scale = model.BodyScale;
        const float *origin = model.BodyOrigin;
        WorldPos[0] = scale * temp[0] + origin[0];
        WorldPos[1] = scale * temp[1] + origin[1];
        WorldPos[2] = scale * temp[2] + origin[2];
    }
}


// IDA: FaceNormalize (0x004FA4D0).  Normal de la cara (v1,v2,v3), normalizada.
// Si el largo es 0 no toca Normal.
void __cdecl FaceNormalize(float v1[3], float v2[3], float v3[3], float Normal[3]) {
    const double ay = v2[1] - v1[1];
    const double bz = v3[2] - v1[2];
    const double az = v2[2] - v1[2];
    const float  by = v3[1] - v1[1];
    const float  nx = (float)(bz * ay - by * az);
    const float  bx = v3[0] - v1[0];
    const float  ax = v2[0] - v1[0];
    const float  ny = (float)(bx * az - ax * bz);
    const double nz = ax * by - bx * ay;
    const double len = sqrt(nz * nz + ny * ny + nx * nx);
    if (len != 0.0) {
        Normal[0] = (float)(nx / len);
        Normal[1] = (float)(ny / len);
        Normal[2] = (float)(nz / len);
    }
}

// CollisionDetectLineToFace (0x00512D40) vive en Terrain/Terrain_RayCollision.cpp.
