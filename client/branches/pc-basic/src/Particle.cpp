// Particle.cpp — merged from Particle.cpp, Particle_Draw.cpp, Particle_Legacy.cpp, Particle_Move.cpp, Particle_Render.cpp, Particle_Spawn.cpp.

#include <cstdint>
#include "stdafx.h"
#include "Text.h"
#include "Particle_Draw.h"
#include "globals.h"
#include "functions.h"
#include "MuEmu.h"
#include "Net.h"
#include "Camera.h"
#include "Particle_Render.h"
#include "RenderFxSnapshots.h"
#include <array>

// Particle.cpp
extern "C" { void DbgLogPublic(const char* msg); }
// IDA: Alpha (0x0043E5C0)
// Particle_PathUpdate @ 0x0043e680  — Particle_PathUpdate
// SetAction @ 0x0043e820  — Particle_SetAnimation
//
// Particle_FinalizeAlpha (Alpha):
//   Smoothly blends particle alpha (field +0x168) toward target (field
//   +0x164). Behavior depends on flag at +0x161:
//     0 — lerp toward target using 0.1f factor
//     non-zero — step toward target by AlphaFadeStep; clamp to [0,1]
//   Clamps display alpha (+0x68) to the computed value.
//
// Particle_PathUpdate (Particle_PathUpdate):
//   Steers a particle toward the average direction of nearby active
//   particles in the pool (stride 0x1bc = 0x6f*4).  Uses a proximity
//   threshold (WeatherMaxAltitude) and a half-way distance (80.0f).
//   Writes the resulting steering angle to field +0x24 via
//   Math_GetAngleFromPoints (IDA: FUN_0043e430) / Angle_Clamp.
//
// Particle_SetAnimation (SetAction):
//   Sets the current animation index (+0x105) for a particle/entity.
//   Validates range against the model's animation count
//   (ModelsBase + 0x26 + type*0xbc).  Special values 0x4c and 0x4d
//   bypass the range check.  Saves the previous animation to +0x106
//   and resets the frame counter (+0x108) when the animation changes.
//
// Globals / constants:
//   0.1f — alpha lerp factor
//   FloatZeroB — float 0.0
//   1.0f — float 1.0
//   AlphaFadeStep — alpha step delta
//   WeatherMaxAltitude — proximity threshold (squared)
//   80.0f — half-way distance
//   ModelsBase  — monster/entity base table



/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

// IDA 0x0043E5C0: el argumento es la base de OBJECT, no un entero de 32 bits.
void __cdecl Alpha(OBJECT* object)

{
  const uintptr_t param_1 = reinterpret_cast<uintptr_t>(object);
  float fVar1;

  if (*(char *)&((OBJECT*)(uintptr_t)(param_1))->AlphaEnable == '\0') {
    *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha =
         (*(float *)&((OBJECT*)(uintptr_t)(param_1))->AlphaTarget - *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha) * 0.1f +
         *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha;
  }
  else if (*(float *)&((OBJECT*)(uintptr_t)(param_1))->AlphaTarget <= *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha) {
    if ((*(float *)&((OBJECT*)(uintptr_t)(param_1))->AlphaTarget < *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha) &&
       (fVar1 = *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha - AlphaFadeStep, *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha = fVar1,
       fVar1 < FloatZeroB)) {
      *(undefined4 *)&((OBJECT*)(uintptr_t)(param_1))->Alpha = 0;
    }
  }
  else {
    fVar1 = *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha + AlphaFadeStep;
    *(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha = fVar1;
    if (1.0f < fVar1) {
      *(undefined4 *)&((OBJECT*)(uintptr_t)(param_1))->Alpha = 0x3f800000;
    }
  }
  if (*(float *)&((OBJECT*)(uintptr_t)(param_1))->Alpha < *(float *)(param_1 + 0x68)) {
    *(undefined4 *)(param_1 + 0x68) = *(undefined4 *)&((OBJECT*)(uintptr_t)(param_1))->Alpha;
  }
  return;
}


/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

void __cdecl Particle_PathUpdate(OBJECT* object, int param_2, const void* table, int param_4)

{
  BYTE* param_1 = reinterpret_cast<BYTE*>(object);
  const BYTE* param_3 = static_cast<const BYTE*>(table);
  float fVar1;
  float fVar2;
  float fVar3;
  float fVar4;
  float fVar5;
  const float *pfVar6;
  int iVar7;
  int iVar8;
  longlong lVar9;

  iVar8 = 0;
  iVar7 = 0;
  if (0 < param_4) {
    pfVar6 = reinterpret_cast<const float*>(param_3 + 0x14);
    fVar3 = FloatZeroB;
    fVar5 = FloatZeroB;
    do {
      if (((*reinterpret_cast<const char*>(pfVar6 + -5) != '\0') && (iVar7 != param_2)) &&
         (fVar1 = *(float *)(param_1 + 0x10) - pfVar6[-1],
         fVar2 = *(float *)(param_1 + 0x14) - *pfVar6, fVar1 = SQRT(fVar1 * fVar1 + fVar2 * fVar2),
         fVar1 < WeatherMaxAltitude)) {
        fVar2 = pfVar6[0x2b] - *(float *)(param_1 + 0x10);
        if (80.0f <= fVar1) {
          fVar2 = fVar2 + (pfVar6[0x2b] - pfVar6[-1]);
          fVar1 = (pfVar6[0x2c] - *(float *)(param_1 + 0x14)) + (pfVar6[0x2c] - *pfVar6);
        }
        else {
          fVar2 = (pfVar6[0x2b] - pfVar6[-1]) - fVar2;
          fVar1 = (pfVar6[0x2c] - *pfVar6) - (pfVar6[0x2c] - *(float *)(param_1 + 0x14));
        }
        iVar8 = iVar8 + 1;
        fVar4 = SQRT(fVar2 * fVar2 + fVar1 * fVar1);
        fVar3 = fVar2 / fVar4 + fVar3;
        fVar5 = fVar1 / fVar4 + fVar5;
      }
      iVar7 = iVar7 + 1;
      pfVar6 = pfVar6 + OBJECT_STRIDE / 4;
    } while (iVar7 < param_4);
    if (0 < iVar8) {
      fVar1 = *(float *)(param_1 + 0x10);
      fVar2 = *(float *)(param_1 + 0x14);
      lVar9 = (longlong)(*(float *)(param_1 + 0xd8));   // IDA sub_43E680: (long long)*(float*)(a1+216)
      iVar7 = (int)lVar9;
      iVar8 = Math_GetAngleFromPoints(fVar1,fVar2,fVar3 / (float)iVar8 + fVar1,fVar5 / (float)iVar8 + fVar2);
      lVar9 = (longlong)(*(float *)(param_1 + 0x24));   // IDA sub_43E680: (long long)*(float*)(a1+36)
      iVar7 = Angle_Clamp((int)lVar9,iVar8,iVar7);
      *(float *)(param_1 + 0x24) = (float)iVar7;
      return;
    }
  }
  return;
}


// SetAction @ 0x0043E820 — definicion unica en Entity/Entity_ActionLegacy.cpp.
// No agregar otra con firma distinta: C++ las trata como sobrecargas y cada
// caller elegiria una segun el tipo de sus argumentos.


// IDA: CreateSprite (0x004795C0)
//
// Effect_Spawn — allocates a free slot in the effect pool and initialises it.
//
// Scans the effect pool starting at EffectPoolArray (stride 0x1bc = 444 bytes)
// for the first inactive slot (byte 0 == 0).  On finding one, fills fields:
//   +0x02 (short) = param_1 (effect type)
//   +0x04        = param_7
//   +0xfc        = param_5 (flags)
//   +0x0c        = param_3 (sub-type)
//   +0x24        = param_6 (scale)
//   +0x00        = 1 (mark active)
//   +0x108..10b  = 0x3f800000 (1.0f alpha)
//   +0x10..18    = position (param_2)
//   +0x170..178  = prev position (param_2 copy)
//   +0xe8..f0    = direction (param_4)
// Returns slot index (0-based), or 0 if pool is full.
//
// Globals:
//   EffectPoolArray — effect pool base (stride 0x1bc, ends at 0x7cf1ef0)

int __cdecl
CreateSprite(unsigned short param_1, float *param_2, float param_3, float *param_4,
             intptr_t param_5, float param_6, int param_7)
{
  // El pool EffectPoolArray (kSpritePoolSize slots; IDA: 1002) se itera por índice acotado, no
  // por la dirección absoluta del binario.

  // DESVIACION: guard de NULL en param_2 (pos) y param_4 (dir); el binario no lo
  // tiene. Algún caller del char-select pasaba NULL. Se loguea una vez y se
  // devuelve 0 (slot inválido).
  if (!param_2 || !param_4) {
    static bool s_logged = false;
    if (!s_logged) {
      s_logged = true;
      char b[256];
      Platform::TextFormatTruncated(b, sizeof(b), Platform::TruncateText,
        "CreateSprite NULL-arg: type=0x%x scale=%.3f param_2=%p param_4=%p param_5=%d param_7=%d",
        param_1, param_3, param_2, param_4, param_5, param_7);
      DbgLogPublic(b);
    }
    return 0;
  }
  const int kPoolSlots = kSpritePoolSize;
  char *pcVar2 = EffectPoolArray;
  for (int iVar1 = 0; iVar1 < kPoolSlots; ++iVar1, pcVar2 += OBJECT_STRIDE) {
    if (*pcVar2 == '\0') {
      *(unsigned short *)(pcVar2 + 2) = param_1;
      *(int *)(pcVar2 + 4) = param_7;
      *(OBJECT**)&((OBJECT*)(uintptr_t)(pcVar2))->Owner = (OBJECT*)param_5;
      *(float *)(pcVar2 + 0xc) = param_3;
      *(float *)(pcVar2 + 0x24) = param_6;
      *pcVar2 = '\x01';
      pcVar2[EntityOffset(0x108)] = '\0';
      pcVar2[EntityOffset(0x109)] = '\0';
      pcVar2[EntityOffset(0x10a)] = -0x80;
      pcVar2[EntityOffset(0x10b)] = '?';
      *(float *)(pcVar2 + 0x10) = param_2[0];
      *(float *)(pcVar2 + 0x14) = param_2[1];
      *(float *)(pcVar2 + 0x18) = param_2[2];
      *(float *)&((OBJECT*)(uintptr_t)(pcVar2))->StartPosition[0] = param_2[0];
      *(float *)&((OBJECT*)(uintptr_t)(pcVar2))->StartPosition[1] = param_2[1];
      *(float *)&((OBJECT*)(uintptr_t)(pcVar2))->StartPosition[2] = param_2[2];
      *(float *)(pcVar2 + 0xe8) = param_4[0];
      *(float *)(pcVar2 + 0xec) = param_4[1];
      *(float *)(pcVar2 + 0xf0) = param_4[2];
      return iVar1;
    }
  }
  return 0;  // pool full
}

// Particle_Draw.cpp
// Particle_Draw @ 0x004F8BB0  (106 lines, decompile completo)
//
// Dibuja una partícula individual como un quad billboarded en el mundo.
// Proyecta la posición mundo a coordenadas de pantalla, rota el quad según la
// matriz de vista, y llama al draw final por cada tile de la cuadrícula.
//
// ── SIGNATURA ─────────────────────────────────────────────────────────────────
//
//   void __cdecl RenderTerrainAlphaBitmap(
//     int        param_1,  // particle type (0x4a7=spark, 0x4b0=snow, 0x4f0=glow, etc.)
//     float      param_2,  // world X
//     float      param_3,  // world Y
//     float      param_4,  // size width
//     float      param_5,  // size height (max(param_4, param_5) usado como tamaño efectivo)
//     undefined4*param_6,  // color ptr: RGB floats [r,g,b]
//     undefined4 param_7,  // world Z (como undefined4, reinterpretado como float)
//     float      param_8   // alpha [0.0-1.0]; si == 1.0 → glColor3fv, sino → glColor4f
//   )
//
// ── COLOR SETUP ───────────────────────────────────────────────────────────────
//
//   if param_8 == 1.0f (1.0f):
//     glColor3fv(param_6)             → color sólido sin alpha
//   else:
//     glColor4f(param_6[0], param_6[1], param_6[2], param_8)  → color con alpha
//
// ── ROTACIÓN DE VISTA ─────────────────────────────────────────────────────────
//
//   local_9c = {0.0, 0.0}; local_94 = param_7 (Z como float)
//   Matrix_BuildFromEuler(&local_9c, local_30)
//     → Matrix_FromEuler({0,0,Z}, out_mat[12])   (solo rotación en Z = spin angle)
//
//   GL_BindTextureSlot(param_1)
//     → Particle_SetTexture(type)   — bind textura según tipo de partícula
//
// ── PROYECCIÓN MUNDO→PANTALLA ─────────────────────────────────────────────────
//
//   fVar3 = param_2 * EffectScaleUnit   (world_X * cam_scale → screen tile X)
//   fVar5 = param_3 * EffectScaleUnit   (world_Y * cam_scale → screen tile Y)
//   lVar14 = ftol(fVar3)              (tile X entero)
//   lVar15 = ftol(fVar5)              (tile Y entero)
//
//   Tamaño efectivo: fVar2 = max(param_4, param_5)
//   fVar6 = fVar2 * HalfScale     (half_size en unidades de tile)
//   fVar7 = lVar14 - fVar3 + fVar6    (offset desde esquina del tile)
//   fVar2 = 1.0 / fVar2               (reciprocal para UV calc)
//   lVar16 = ftol(fVar3)              (tile entero para loop)
//   fVar3 = float(lVar16 + 1)
//
// ── LOOP DE TILES ────────────────────────────────────────────────────────────
//
//   for fVar11 = -fVar3 to fVar3 step 1.0:    (loop Y tiles del quad)
//     for local_d0 = -fVar3 to fVar3 step 1.0: (loop X tiles del quad)
//
//       // Calcular UV y posición de este sub-tile del quad
//       local_90[1] = fVar9 = (fVar11 + lVar15 - fVar5 + fVar6) * fVar2  (UV Y top)
//       local_90[0] = (local_d0 + fVar7) * fVar2                          (UV X left)
//       local_90[2] = 0.0
//       local_90[4] = fVar9                                               (UV Y bottom = same)
//       local_90[3] = (fVar10 + local_d0) * fVar2                        (UV X right)
//       local_7c = 0; local_74 = fVar8; local_70 = 0
//       local_68 = fVar8; local_64 = 0
//       local_78 = local_90[3]; local_6c = local_90[0]
//
//       // Transformar 4 esquinas del quad con la matriz de rotación
//       for iVar12 = 0 to 0x30 step 0xc:    (4 esquinas × 3 floats = 12 bytes)
//         local_90[iVar12/4]   -= HalfScale   (centrar UV)
//         local_90[iVar12/4+1] -= HalfScale
//         Vector_Rotate(&local_90[iVar12/4], local_30, &local_60[iVar12/4])
//           → Matrix_TransformPoint(corner_uv, rotation_mat, out_corner)
//         local_60[iVar12/4] = (param_4/param_5) * local_60[iVar12/4] + HalfScale
//         local_60[iVar12/4+1] += HalfScale
//
//       // Draw call por sub-tile
//       Terrain_RenderQuad(lVar14 + local_d0, lVar15 + fVar11, 1.0, 1, local_60, '\0', param_8)
//         → Particle_DrawQuad(tile_x, tile_y, scale, flag, corners[4][3], solid, alpha)
//
// ── CONSTANTES ────────────────────────────────────────────────────────────────
//
//   EffectScaleUnit  — cam_scale: factor world→tile (world_pos / tile_size → tile index)
//   HalfScale  — 0.5f (half para centrar)
//   1.0f  — 1.0f (constante "full alpha")
//
// ── FUNCIÓN CROSS-REFERENCE ───────────────────────────────────────────────────
//
//   Matrix_BuildFromEuler  → Matrix_FromEuler(angles[3], out_mat[12])
//   GL_BindTextureSlot  → Particle_SetTexture(type)  — bind GL texture por tipo
//   Vector_Rotate  → Matrix_TransformPoint(pt, mat, out)
//   Terrain_RenderQuad  → Particle_DrawQuad(x, y, scale, flag, corners, solid, alpha)
//                   Función que hace los calls glVertex3f / glTexCoord2f reales
//   glColor3fv    → OpenGL color sin alpha
//   glColor4f     → OpenGL color con alpha

// Particle_Legacy.cpp


// Character_UpdateAll @ 0x00479730 — Particle_RenderAll.
// Iterates effect/particle pool (base EffectPoolArray, stride 0x1BC).
// For each active slot: sets GL blend mode (0=normal,1=additive,2=alpha),
// calls Render_DrawSprite to draw it, then clears the active flag.
// Itera por índice acotado (1002 slots).
void __cdecl Character_UpdateAll(void) {
    char *pcVar2 = EffectPoolArray;
    for (int i = 0; i < kSpritePoolSize; ++i, pcVar2 += OBJECT_STRIDE) {
        if (*pcVar2 != '\0') {
            int blend = *(int*)(pcVar2 + 4);
            if      (blend == 0) GL_SetBlendAdditive();
            else if (blend == 1) GL_SetBlendSrcAlpha();
            else if (blend == 2) GL_SetBlendSrcOver('\x01');
            Render_DrawSprite(AsObject(pcVar2));
            *pcVar2 = 0;
        }
    }
}

// Effect_UpdateAll @ 0x00479790 — marks all active particle entries dirty (+0x160 = 1).
// Itera por índice acotado (1002 slots).
void __cdecl Effect_UpdateAll(void) {
    char *pcVar1 = EffectPoolArray;
    for (int i = 0; i < kSpritePoolSize; ++i, pcVar1 += OBJECT_STRIDE) {
        if (*pcVar1 != '\0')
            pcVar1[EntityOffset(0x160)] = '\x01';
    }
}

// Particle_Move.cpp


// MoveParticles @ 0x00477090 (~1130 lines) — FULL IMPLEMENTATION
// Per-frame particle system update.
// 1. Random particle drift with clamping (not the camera's EarthQuake)
// 2. Per active particle: decrement lifetime, MovePosition,
//    switch on type for gravity/terrain snap/fade/scale/color
//
// Particle slot layout (stride 0x70, base SpritePoolBase):
//   +0x00 active  +0x04 type  +0x08 sub  +0x0C scale
//   +0x10 posX    +0x14 posY  +0x18 posZ
//   +0x1C dirX    +0x20 angle
//   +0x28 lightR  +0x2C lightG +0x30 lightB
//   +0x38 lifetime +0x3C entity_ptr +0x40 rotation +0x44 frame
//   +0x48 gravity  +0x4C velX +0x50 velY +0x54 velZ
//   +0x58 extra0   +0x5C extra1 +0x60 extra2
//   +0x64 targetX  +0x68 targetY +0x6C targetZ
//
// NOTE: Ghidra shows unaff_EBX/EBP/ESI/EDI phantom params in the AngleMatrix/VectorRotate
//       calls for type 0x4c6 — these are 63 phantom stack params (anti-tamper artifact).
//       The AngleMatrix+VectorRotate path for type 0x4c6 is implemented structurally but
//       the phantom register values cannot be reconstructed; it runs the math correctly
//       with the actual particle data.
//
// Bitmaps access: LegacyBitmapTable + type * 0x38 + 0x24 = height field per bitmap slot.
// Models access: ModelsBase + entity_type * 0xBC = BMD struct base.
// WorldTime = WorldTime (global animation tick).

// Helper macros for particle field access
// SpritePoolBase es un array `char[N]`: usarlo directo (decae a char*). Con
// `&SpritePoolBase` sería pointer-to-array (aritmética × sizeof[N]).
#define P_BASE      (SpritePoolBase)
#define P_ACTIVE(o) (*(char*)(P_BASE + (o)))
#define P_TYPE(o)   (*(int*)(P_BASE + (o) + 0x04))
#define P_SUB(o)    (*(int*)(P_BASE + (o) + 0x08))
#define P_SCALE(o)  (*(float*)(P_BASE + (o) + 0x0C))
#define P_POSX(o)   (*(float*)(P_BASE + (o) + 0x10))
#define P_POSY(o)   (*(float*)(P_BASE + (o) + 0x14))
#define P_POSZ(o)   (*(float*)(P_BASE + (o) + 0x18))
#define P_DIRX(o)   (*(float*)(P_BASE + (o) + 0x1C))
#define P_ANGLE(o)  (*(float*)(P_BASE + (o) + 0x20))
#define P_LR(o)     (*(float*)(P_BASE + (o) + 0x28))
#define P_LG(o)     (*(float*)(P_BASE + (o) + 0x2C))
#define P_LB(o)     (*(float*)(P_BASE + (o) + 0x30))
#define P_LIFE(o)   (*(int*)(P_BASE + (o) + 0x38))
#define P_ENT(o)    (g_ParticleOwner[(o) / 0x70])
#define P_ROT(o)    (*(float*)(P_BASE + (o) + 0x40))
#define P_FRAME(o)  (*(int*)(P_BASE + (o) + 0x44))
#define P_GRAV(o)   (*(float*)(P_BASE + (o) + 0x48))
#define P_VELX(o)   (*(float*)(P_BASE + (o) + 0x4C))
#define P_VELY(o)   (*(float*)(P_BASE + (o) + 0x50))
#define P_VELZ(o)   (*(float*)(P_BASE + (o) + 0x54))
#define P_EX0(o)    (*(float*)(P_BASE + (o) + 0x58))
#define P_EX1(o)    (*(float*)(P_BASE + (o) + 0x5C))
#define P_EX2(o)    (*(float*)(P_BASE + (o) + 0x60))
#define P_TGX(o)    (*(float*)(P_BASE + (o) + 0x64))
#define P_TGY(o)    (*(float*)(P_BASE + (o) + 0x68))
#define P_TGZ(o)    (*(float*)(P_BASE + (o) + 0x6C))
// Bitmaps height: g_BitmapsRaw + type * 0x38 + 0x24 = height field per bitmap slot
#define BMP_HEIGHT(t)  (*(float*)(g_BitmapsRaw + (t) * TEXTURE_STRIDE + 0x24))

void __stdcall MoveParticles(void)
{
    float fVar15, fVar19, fVar3;
    float10 fVar11, fVar12;
    int iVar4, iVar5, iVar6, iVar9;
    unsigned int uVar7;

    // ── 1. Particle drift: random perturbation + clamping ───────────────────
    // Velocity array: LegacyParticleDriftVelX (X), LegacyParticleDriftVelY (Y) — two floats
    float* shakeVel = g_ParticleDriftVelocity;
    for (int s = 0; s < 2; s++) {
        iVar4 = _rand();
        fVar19 = (float)(iVar4 % 0x7d1 - 1000) * ShakeRandomScale + shakeVel[s];
        fVar15 = fVar19;
        if (fVar19 < 0.6f && fVar19 >= ShakeBounce) {
            // nop — keep fVar15 = fVar19
        } else {
            fVar15 = 0.6f;
        }
        if (fVar19 < ShakeBounce) {
            fVar15 = ShakeBounce;
        }
        shakeVel[s] = fVar15;
    }

    // Accumulate shake velocity into position, clamp
    // LegacyParticleDriftPosX (X), LegacyParticleDriftPosY (Y) — two floats
    float* shakePos = g_ParticleDriftPosition;
    for (int s = 0; s < 2; s++) {
        fVar19 = shakeVel[s] + shakePos[s];
        shakePos[s] = fVar19;
        fVar15 = fVar19;
        if (fVar19 < ShakeClampMax && fVar19 >= ShakeClampMin) {
            // nop
        } else {
            fVar15 = ShakeClampMax;
        }
        if (fVar19 < ShakeClampMin) {
            fVar15 = ShakeClampMin;
        }
        shakePos[s] = fVar15;
    }

    // ── 2. Per-particle update loop ──────────────────────────────────────────
    for (iVar4 = 0; iVar4 < kParticlePoolSize; iVar4++) {
        iVar9 = iVar4 * 0x70;

        if (P_ACTIVE(iVar9) == '\0') continue;

        // Decrement lifetime
        iVar5 = P_LIFE(iVar9);
        P_LIFE(iVar9) = iVar5 - 1;
        if (iVar5 - 1 < 1) {
            P_ACTIVE(iVar9) = '\0';
        }

        // MovePosition(pos, dir, vel) — advances position along velocity rotated by direction
        float* pPos = &P_POSX(iVar9);
        float* pDir = &P_DIRX(iVar9);
        float* pVel = &P_VELX(iVar9);
        Vector_AddRotated(pPos, pDir, pVel);

        fVar15 = 1.0f;
        iVar5 = P_TYPE(iVar9);

        // ── Main type switch ─────────────────────────────────────────────────
        // The original binary has a complex nested switch. We replicate the
        // structure exactly, including fall-through and goto patterns.

        // IDA 0.98j MoveParticles (sub_484310): tipos 103/104, el polvo que
        // levanta el Tamachan al caminar (no existen en el 0.97k).
        //     if (life <= 0) flag = 0;
        //     Scale = SubType == 1 ? Scale + (+72) : Scale + 0.03;
        //     Light[0..2] -= 0.05;
        if (iVar5 == 103 || iVar5 == 104) {
            if (P_LIFE(iVar9) <= 0) P_ACTIVE(iVar9) = 0;
            if (P_SUB(iVar9) == 1) P_SCALE(iVar9) = P_GRAV(iVar9) + P_SCALE(iVar9);
            else                   P_SCALE(iVar9) = P_SCALE(iVar9) + 0.03f;
            P_LR(iVar9) -= 0.05f;
            P_LG(iVar9) -= 0.05f;
            P_LB(iVar9) -= 0.05f;
            continue;
        }

        if (iVar5 > 0x4c4) {
            // High type range: 0x4c5..0x599
            switch (iVar5) {

            case 0x4c5: {
                fVar15 = (float)P_LIFE(iVar9) * 0.03125f;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                P_SCALE(iVar9) += 0.08f;
                P_POSX(iVar9) += P_VELX(iVar9);
                P_POSY(iVar9) += P_VELY(iVar9);
                P_POSZ(iVar9) += P_VELZ(iVar9);
                P_VELX(iVar9) *= 0.9f;
                P_VELY(iVar9) *= 0.9f;
                P_VELZ(iVar9) *= 0.9f;
                fVar15 = RequestTerrainHeight(P_POSX(iVar9), P_POSY(iVar9));
                P_POSZ(iVar9) = BMP_HEIGHT(P_TYPE(iVar9)) * P_SCALE(iVar9) * HalfScale + fVar15;
                break;
            }

            case 0x4c6: {
                if (P_LIFE(iVar9) < 10) {
                    fVar15 = 1.0f - (float)(10 - P_LIFE(iVar9)) * 0.1f;
                }
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                // AngleMatrix + VectorRotate to transform local offset by entity bone
                // NOTE: Ghidra shows phantom register args (unaff_EBX/EBP/ESI/EDI).
                // We use the particle's stored direction as angles and target as local offset.
                {
                    float angles3[3], mat3x4[3][4];
                    // (audit #11) removed unused: float in1_3[3], in2_3[3][4], out3[3];
                    angles3[0] = P_DIRX(iVar9);
                    angles3[1] = 0.0f;
                    angles3[2] = 0.0f;
                    AngleMatrix(angles3, mat3x4);
                    // VectorRotate: transform stored offset by matrix
                    float localOff[3];
                    localOff[0] = P_TGX(iVar9);
                    localOff[1] = P_TGY(iVar9);
                    localOff[2] = P_TGZ(iVar9); // placeholder
                    float worldOff[3];
                    Vector_Rotate(localOff, (float*)mat3x4, worldOff);
                    // Add to entity position
                    intptr_t entPtr = P_ENT(iVar9);
                    P_POSX(iVar9) = worldOff[0] + *(float*)(entPtr + 0x10);
                    P_POSY(iVar9) = worldOff[1] + *(float*)(entPtr + 0x14);
                    P_POSZ(iVar9) = worldOff[2] + *(float*)(entPtr + 0x18);
                }
                P_ANGLE(iVar9) += 5.0f;
                P_SCALE(iVar9) -= 0.01f;
                break;
            }

            case 0x4ce: {
                fVar11 = (float10)fsin((float10)P_LIFE(iVar9) * (float10)ParticleWaveFreqC);
                P_SCALE(iVar9) = (float)fVar11;
                if (P_SUB(iVar9) == 1) {
                    P_SCALE(iVar9) = (float)(fVar11 * (float10)AspectRatioScale);
                    P_ROT(iVar9) -= 12.0f;
                }
                break;
            }

            case 0x4cf: {
                if (P_SUB(iVar9) == 99) {
                    intptr_t entPtr = P_ENT(iVar9);
                    P_POSX(iVar9) = *(float*)(entPtr + 0x10);
                    P_POSY(iVar9) = *(float*)(entPtr + 0x14);
                    P_POSZ(iVar9) = *(float*)(entPtr + 0x18) + 50.0f;
                    P_ROT(iVar9) -= 1.0f;
                } else {
                    fVar12 = (float10)fsin((float10)P_LIFE(iVar9) * (float10)ParticleWaveFreqB);
                    fVar11 = (float10)5.0f;
                    P_SCALE(iVar9) = (float)(fVar12 * fVar11);
                    if (P_SUB(iVar9) < 2) {
                        ItemDrop_SetupRenderRef(reinterpret_cast<BYTE*>(P_BASE + iVar9));
                    } else {
                        P_SCALE(iVar9) = (float)(fVar12 * fVar11 * (float10)AspectRatioScale);
                        P_ROT(iVar9) -= 12.0f;
                        ItemDrop_SetupRenderRef(reinterpret_cast<BYTE*>(P_BASE + iVar9));
                    }
                }
                break;
            }

            case 0x4d0: {
                fVar11 = (float10)fsin((float10)P_LIFE(iVar9) * (float10)ParticleWaveFreqC);
                P_SCALE(iVar9) = (float)(fVar11 * (float10)3.0f);
                ItemDrop_SetupRenderRef(reinterpret_cast<BYTE*>(P_BASE + iVar9));
                break;
            }

            case 0x4d2: {
                if (P_SUB(iVar9) == 0) {
                    fVar11 = (float10)fsin((float10)P_LIFE(iVar9) * (float10)ParticleWaveFreqC);
                    P_SCALE(iVar9) = (float)(fVar11 * (float10)3.0f + (float10)2.0f);
                }
                fVar15 = (float)P_LIFE(iVar9) * ParticleLightC;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                break;
            }

            case 0x4d9: {
                P_FRAME(iVar9) += 1;
                iVar5 = _rand();
                P_POSX(iVar9) += (float)(iVar5 % 0x14 - 10) * P_SCALE(iVar9) * LightningSpeed;
                iVar5 = _rand();
                P_POSY(iVar9) += (float)(iVar5 % 0x14 - 10) * P_SCALE(iVar9) * LightningSpeed;
                iVar5 = _rand();
                P_POSZ(iVar9) += (float)(iVar5 % 0x14 + 10) * P_SCALE(iVar9) * LightningSpeed;
                break;
            }

            case 0x4da:
            case 0x4db:
            case 0x4dc: {
                if (P_FRAME(iVar9) == 0) {
                    uVar7 = _rand();
                    uVar7 = uVar7 & 0x8000001f;
                    if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xffffffe0) + 1;
                    P_VELX(iVar9) += (float)(int)(uVar7 - 0x10) * 0.1f;

                    uVar7 = _rand();
                    uVar7 = uVar7 & 0x8000001f;
                    if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xffffffe0) + 1;
                    P_VELY(iVar9) += (float)(int)(uVar7 - 0x10) * 0.1f;

                    uVar7 = _rand();
                    uVar7 = uVar7 & 0x8000001f;
                    if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xffffffe0) + 1;
                    P_VELZ(iVar9) += (float)(int)(uVar7 - 0x10) * 0.1f;

                    P_POSX(iVar9) += P_VELX(iVar9);
                    P_POSY(iVar9) += P_VELY(iVar9);
                    P_POSZ(iVar9) += P_VELZ(iVar9);
                }
                fVar15 = RequestTerrainHeight(P_POSX(iVar9), P_POSY(iVar9));
                if (P_POSZ(iVar9) < fVar15) {
                    P_POSZ(iVar9) = fVar15;
                    P_FRAME(iVar9) = 1;
                    P_VELX(iVar9) = 0.0f;
                    P_VELY(iVar9) = 0.0f;
                    P_VELZ(iVar9) = 0.0f;
                }
                uVar7 = _rand();
                uVar7 = uVar7 & 0x8000000f;
                if ((int)uVar7 < 0) uVar7 = ((uVar7 - 1) | 0xfffffff0) + 1;
                P_ROT(iVar9) += (float)(int)uVar7;
                break;
            }

            case 0x4df: {
                P_VELZ(iVar9) -= HalfScale;
                break;
            }

            case 0x4e1: {
                iVar5 = P_SUB(iVar9);
                float lifeF = (float)P_LIFE(iVar9);
                if (iVar5 == 0 || iVar5 == 3) {
                    fVar11 = ((float10)(int)P_LIFE(iVar9) + (float10)P_VELX(iVar9)) * (float10)0.1f;
                    fVar12 = (float10)fsin((double)fVar11);
                    P_POSX(iVar9) = (float)(fVar12 * (float10)40.0f + (float10)P_TGX(iVar9));
                    fVar11 = (float10)fcos((double)fVar11);
                    P_POSY(iVar9) = (float)((float10)P_TGY(iVar9) - fVar11 * (float10)40.0f);
                    fVar15 = P_GRAV(iVar9);
                    P_POSZ(iVar9) += fVar15;
                    P_SCALE(iVar9) -= ZBobFreq;
                } else if (iVar5 == 2) {
                    P_POSX(iVar9) = P_TGX(iVar9);
                    P_POSY(iVar9) = P_TGY(iVar9);
                    float steps = (float)((0x3c - P_LIFE(iVar9)) / 10);
                    fVar15 = steps * P_GRAV(iVar9);
                    P_POSZ(iVar9) += fVar15;
                    P_SCALE(iVar9) -= ZBobFreq;
                }

                if (iVar5 == 4) {
                    fVar11 = ((float10)(int)lifeF + (float10)P_VELX(iVar9)) * (float10)0.1f;
                    fVar12 = (float10)fsin((double)fVar11);
                    P_POSX(iVar9) = (float)(fVar12 * (float10)40.0f + (float10)P_TGX(iVar9));
                    fVar11 = (float10)fcos((double)fVar11);
                    P_POSY(iVar9) = (float)((float10)P_TGY(iVar9) - fVar11 * (float10)40.0f);
                    P_POSZ(iVar9) += P_GRAV(iVar9);
                    P_SCALE(iVar9) -= 0.004f;
                    if ((int)lifeF < 0x1f) {
                        goto label_color_decay;
                    }
                } else if ((int)lifeF < 0x15) {
                    label_color_decay:
                    P_LR(iVar9) *= ParticleColorDecayA;
                    P_LG(iVar9) *= ParticleColorDecayA;
                    P_LB(iVar9) *= ParticleColorDecayA;
                }

                if (iVar5 == 0) {
                    unsigned char animState = *(unsigned char*)(P_ENT(iVar9) + EntityOffset(0x105));
                    if ((animState > 0xc && animState < 0x22) || (animState > 0x37 && animState < 0x3d)) {
                        P_SUB(iVar9) = 1;
                        if ((int)lifeF > 0x14) {
                            lifeF = 20.0f;
                        }
                        P_LIFE(iVar9) = (int)lifeF;
                        P_VELX(iVar9) = 0.0f;
                        P_VELY(iVar9) = 0.0f;
                        P_VELZ(iVar9) = 0.0f;
                        P_TGY(iVar9) = P_POSY(iVar9);
                        P_TGX(iVar9) = P_POSX(iVar9);
                        P_TGZ(iVar9) = P_POSZ(iVar9);
                    }
                }
                break;
            }

            case 0x4f4: {
                if (P_SUB(iVar9) == 6) {
                    P_POSX(iVar9) += P_VELX(iVar9);
                    P_POSY(iVar9) += P_VELY(iVar9);
                    P_POSZ(iVar9) += P_VELZ(iVar9);
                    P_VELX(iVar9) *= ParticleDampGeneral;
                    P_VELY(iVar9) *= ParticleDampGeneral;
                    P_VELZ(iVar9) += 0.6f;

                    uVar7 = _rand(); uVar7 &= 0x80000003;
                    if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xfffffffc) + 1;
                    P_POSX(iVar9) += (float)(int)(uVar7 - 2);

                    uVar7 = _rand(); uVar7 &= 0x80000003;
                    if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xfffffffc) + 1;
                    P_POSY(iVar9) += (float)(int)(uVar7 - 2);

                    uVar7 = _rand(); uVar7 &= 0x80000003;
                    if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xfffffffc) + 1;
                    P_POSZ(iVar9) += (float)(int)(uVar7 - 2) * 0.8f;

                    P_SCALE(iVar9) += AlphaFadeStep;
                    fVar15 = (float)P_LIFE(iVar9) * EntitySinPeriod;
                    P_LR(iVar9) = fVar15;
                    P_LG(iVar9) = fVar15;
                    P_LB(iVar9) = fVar15;

                    uVar7 = _rand(); uVar7 &= 0x80000001;
                    if ((int)uVar7 < 0) uVar7 = ((uVar7 - 1) | 0xfffffffe) + 1;
                    P_ROT(iVar9) += (float)(int)uVar7 + 1.0f;
                } else {
                    // Non-sub6: check entity death flag
                    if (*(char*)(P_ENT(iVar9) + EntityOffset(0x160)) == '\x01') {
                        P_LIFE(iVar9) = 0x32;
                    }
                    if (P_LIFE(iVar9) < 1) {
                        *(int*)(P_ENT(iVar9) + 0x58) = 0;
                        P_ACTIVE(iVar9) = '\0';
                    }
                    fVar11 = (float10)fsin(((float10)WorldTime + (float10)P_GRAV(iVar9)) * (float10)ParticleWaveFreqE);
                    P_POSZ(iVar9) = (float)(fVar11 * (float10)20.0f + (float10)P_TGZ(iVar9));
                }
                // Sub-type rotation
                switch (P_SUB(iVar9)) {
                case 1:
                case 4:
                    P_ROT(iVar9) = (float)WorldTime * P_EX0(iVar9) * AnimSpeedB + P_TGY(iVar9);
                    break;
                case 2:
                case 5:
                    P_ROT(iVar9) = (float)WorldTime * P_EX0(iVar9) * AnimSpeedA + P_TGY(iVar9);
                    break;
                }
                break;
            }

            case 0x565: {
                P_POSX(iVar9) += P_VELX(iVar9);
                P_POSY(iVar9) += P_VELY(iVar9);
                P_POSZ(iVar9) += P_VELZ(iVar9);
                P_VELX(iVar9) *= ParticleDampGeneral;
                P_VELY(iVar9) *= ParticleDampGeneral;
                fVar15 = (float)P_LIFE(iVar9) * JointLerpStep;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                P_VELZ(iVar9) += 0.3f;
                if (P_SUB(iVar9) == 0) {
                    P_SCALE(iVar9) += ParticleScaleDeltaB;
                } else {
                    P_SCALE(iVar9) += ParticleScaleDeltaA;
                }
                break;
            }

            case 0x566: {
                P_POSX(iVar9) += P_VELX(iVar9);
                P_POSY(iVar9) += P_VELY(iVar9);
                P_POSZ(iVar9) += P_VELZ(iVar9);
                P_VELX(iVar9) *= ParticleDampGeneral;
                P_VELY(iVar9) *= ParticleDampGeneral;
                P_VELZ(iVar9) += 0.6f;

                uVar7 = _rand(); uVar7 &= 0x80000003;
                if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xfffffffc) + 1;
                P_POSX(iVar9) += (float)(int)(uVar7 - 2);

                uVar7 = _rand(); uVar7 &= 0x80000003;
                if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xfffffffc) + 1;
                P_POSY(iVar9) += (float)(int)(uVar7 - 2);

                uVar7 = _rand(); uVar7 &= 0x80000003;
                if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xfffffffc) + 1;
                P_POSZ(iVar9) += (float)(int)(uVar7 - 2) * 0.8f;

                P_SCALE(iVar9) += AlphaFadeStep;
                fVar15 = (float)P_LIFE(iVar9) * 0.04f;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;

                uVar7 = _rand(); uVar7 &= 0x80000001;
                if ((int)uVar7 < 0) uVar7 = ((uVar7 - 1) | 0xfffffffe) + 1;
                P_ROT(iVar9) += (float)(int)uVar7 + 1.0f;
                break;
            }

            case 0x567: {
                fVar15 = P_GRAV(iVar9) + 0.004f;
                P_GRAV(iVar9) = fVar15;
                P_SCALE(iVar9) -= AnimSpeedB;
                fVar15 = fVar15 * 10.0f;
                P_FRAME(iVar9) = (0x17 - P_LIFE(iVar9)) / 6;
                P_POSZ(iVar9) += fVar15;
                break;
            }

            case 0x596: {
                P_FRAME(iVar9) = P_SUB(iVar9);
                break;
            }

            case 0x598: {
                float lifeF2 = (float)P_LIFE(iVar9);
                P_GRAV(iVar9) = (float)(5 - P_LIFE(iVar9)) * 0.222222224f;
                fVar15 = lifeF2 * SpriteSheetColStep;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                break;
            }

            case 0x599: {
                float grav = P_GRAV(iVar9);
                P_GRAV(iVar9) = grav - 0.2f;
                fVar12 = (float10)fsin((float10)P_LIFE(iVar9) * (float10)ParticleWaveFreqA);
                P_SCALE(iVar9) = (float)(fVar12 + (float10)(grav - 0.2f) + (float10)1.0f);
                fVar15 = (float)P_LIFE(iVar9) * CameraLerpSpeed;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                break;
            }

            default:
                break;
            } // end high-type switch
            continue;
        } // end if iVar5 > 0x4c4

        if (iVar5 == 0x4c4) {
            // ── Type 0x4c4: multi-sub particle (flame/fire) ──────────────────
            switch (P_SUB(iVar9)) {
            case 0: {
                fVar15 = (float)P_LIFE(iVar9) * ParticleLightB;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                goto label_4c4_0_4_shared;
            }
            case 1: {
                fVar15 = (float)P_LIFE(iVar9) * EntitySinPeriod;
                P_LR(iVar9) = fVar15 * HalfScale;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15 * 0.8f;
                P_VELX(iVar9) *= 0.4f;
                P_VELY(iVar9) *= 0.4f;
                P_VELZ(iVar9) *= 0.4f;
                P_SCALE(iVar9) += AlphaFadeStep;
                break;
            }
            case 2: {
                fVar15 = (float)P_LIFE(iVar9) * EntitySinPeriod;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                fVar15 = P_GRAV(iVar9) - 0.1f;
                P_GRAV(iVar9) = fVar15;
                P_POSX(iVar9) -= fVar15 * 0.2f;
                P_POSZ(iVar9) += fVar15;
                P_SCALE(iVar9) -= 0.01f;
                break;
            }
            case 3: {
                fVar15 = (float)P_LIFE(iVar9) * ParticleLightB;
                fVar3 = fVar15 * 0.8f;
                P_LR(iVar9) = fVar3;
                P_LG(iVar9) = fVar3;
                P_LB(iVar9) = fVar15;
                P_VELX(iVar9) *= 0.4f;
                P_VELY(iVar9) *= 0.4f;
                P_VELZ(iVar9) *= 0.4f;
                P_SCALE(iVar9) += 0.1f;
                break;
            }
            case 4: {
                fVar15 = (float)P_LIFE(iVar9) * ParticleLightB;
                P_LR(iVar9) = fVar15 * ParticleRedFactorC;
                P_LG(iVar9) = fVar15 * ParticleGreenFactorC;
                fVar15 = fVar15 * ParticleBlueFactorC;
                label_4c4_0_4_shared:
                P_LB(iVar9) = fVar15;
                fVar15 = P_GRAV(iVar9) + 0.2f;
                P_GRAV(iVar9) = fVar15;
                P_POSZ(iVar9) += fVar15;
                P_SCALE(iVar9) += AlphaFadeStep;
                break;
            }
            case 5: {
                fVar15 = (float)P_LIFE(iVar9) * JointLerpStep;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                P_GRAV(iVar9) -= 0.1f;
                uVar7 = _rand(); uVar7 &= 0x80000001;
                if ((int)uVar7 < 0) uVar7 = ((uVar7 - 1) | 0xfffffffe) + 1;
                P_POSX(iVar9) -= (float)(int)(uVar7 + 1) * 0.2f * P_GRAV(iVar9);
                P_POSZ(iVar9) += P_GRAV(iVar9);
                P_SCALE(iVar9) -= 0.01f;
                break;
            }
            case 6: {
                fVar11 = (float10)WorldTime;
                P_LIFE(iVar9) = 10;
                fVar11 = (float10)fsin((double)((fVar11 + (float10)P_GRAV(iVar9)) * (float10)ParticleWaveFreqE));
                P_POSZ(iVar9) = (float)(fVar11 * (float10)20.0f + (float10)P_ROT(iVar9));
                {
                    unsigned long long uv = (unsigned long long)(long long)(double)((float10)WorldTime * (float10)SinFreqWorldTime);
                    int modVal = (int)((long long)uv % 0x708);
                    P_LR(iVar9) = 0.36f;  // 0x3eb851ec
                    P_LG(iVar9) = 0.3f;   // 0x3e99999a
                    P_LB(iVar9) = 0.24f;  // 0x3e75c290
                    fVar11 = (float10)fsin((float10)modVal * (float10)ParticleWaveFreqD);
                    P_SCALE(iVar9) = (float)(fVar11 * (float10)HalfScale + (float10)1.8f);
                }
                break;
            }
            case 7: {
                P_SCALE(iVar9) += GemScaleStep;
                float lifeF3 = (float)P_LIFE(iVar9);
                fVar3 = P_GRAV(iVar9) + 1.0f;
                P_GRAV(iVar9) = fVar3;
                P_VELY(iVar9) -= 0.1f;
                P_POSZ(iVar9) -= fVar3;
                if (P_LIFE(iVar9) < 5) {
                    fVar15 = lifeF3 * ParticleLightB;
                    P_SCALE(iVar9) -= 0.1f;
                }
                P_LR(iVar9) = fVar15 * ParticleRedFactorB;
                P_LG(iVar9) = fVar15 * ParticleGreenFactorB;
                P_LB(iVar9) = fVar15 * ParticleBlueFactorB;
                break;
            }
            case 8: {
                fVar15 = P_GRAV(iVar9) + AnimSpeedB;
                float lifeF4 = (float)P_LIFE(iVar9);
                P_GRAV(iVar9) = fVar15;
                if (P_LIFE(iVar9) < 6) {
                    fVar15 = P_LR(iVar9) * HalfScale;
                    P_VELX(iVar9) = 0.0f;
                    P_VELY(iVar9) = 0.0f;
                    P_VELZ(iVar9) = 0.0f;
                    P_LR(iVar9) = fVar15;
                    P_LG(iVar9) *= HalfScale;
                    P_LB(iVar9) *= HalfScale;
                } else {
                    P_SCALE(iVar9) += fVar15;
                    P_POSZ(iVar9) += fVar15 * 20.0f;
                    fVar15 = lifeF4 * ParticleLightA;
                    P_LR(iVar9) = fVar15;
                    P_LG(iVar9) = fVar15;
                    P_LB(iVar9) = fVar15;
                    P_VELX(iVar9) *= ParticleDampA;
                    P_VELY(iVar9) *= ParticleDampA;
                    P_VELZ(iVar9) *= ParticleDampA;
                }
                break;
            }
            case 9: {
                P_LB(iVar9) = 0.0f;
                fVar15 = (float)P_LIFE(iVar9) * JointLerpStep;
                P_LR(iVar9) = fVar15 * ParticleRedFactorA;
                P_LG(iVar9) = fVar15 * ParticleGreenFactorA;
                fVar15 = P_GRAV(iVar9) + HalfScale;
                P_GRAV(iVar9) = fVar15;
                P_POSZ(iVar9) += fVar15;
                P_SCALE(iVar9) += 0.1f;
                break;
            }
            case 10: {
                fVar15 = (float)P_LIFE(iVar9) * 0.0625f;
                P_LR(iVar9) = fVar15;
                fVar15 = fVar15 * 0.1f;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                P_SCALE(iVar9) += AlphaFadeStep;
                break;
            }
            case 0xb: {
                fVar15 = (float)P_LIFE(iVar9) * EntitySinPeriod;
                P_LR(iVar9) = fVar15 * P_EX0(iVar9);
                P_LG(iVar9) = fVar15 * P_EX1(iVar9);
                P_LB(iVar9) = fVar15 * P_EX2(iVar9);
                P_VELX(iVar9) *= 0.4f;
                P_VELY(iVar9) *= 0.4f;
                P_VELZ(iVar9) *= 0.4f;
                P_SCALE(iVar9) += AlphaFadeStep;
                P_POSZ(iVar9) -= 1.0f;
                break;
            }
            } // end 0x4c4 sub switch
            continue;
        } // end iVar5 == 0x4c4

        // ── Low type range: 0x67..0x4c3 ──────────────────────────────────────
        if (iVar5 < 0x4a7) {
            if (iVar5 == 0x4a6) {
                // Type 0x4a6: terrain light particle
                uVar7 = _rand(); uVar7 &= 0x80000003;
                if ((int)uVar7 < 0) uVar7 = (uVar7 - 1 | 0xfffffffc) + 1;
                P_FRAME(iVar9) = (int)uVar7;
                float lightF = (float)P_LIFE(iVar9) * ParticleLightC;
                P_LR(iVar9) = lightF;
                P_LG(iVar9) = lightF;
                P_LB(iVar9) = lightF;
                // AddTerrainLight — first call
                {
                    float lt0[3];
                    lt0[0] = lightF;  // placeholder
                    lt0[1] = lightF;
                    lt0[2] = lightF;
                    AddTerrainLight(P_POSX(iVar9), P_POSY(iVar9), (float*)lt0, 6, (float*)&PrimaryTerrainLightStorage[0]);
                }
                // AddTerrainLight — second call with color modulation
                {
                    float lt1[3];
                    lt1[0] = lightF * 0.2f;
                    lt1[1] = lightF * 0.4f;
                    lt1[2] = lightF;
                    AddTerrainLight(P_POSX(iVar9), P_POSY(iVar9), (float*)lt1, 4, (float*)&PrimaryTerrainLightStorage[0]);
                }
                continue;
            }

            if (iVar5 > 0x497) {
                if (iVar5 == 0x498) {
                    // Type 0x498: multi-sub particle
                    switch (P_SUB(iVar9)) {
                    case 0:
                        fVar15 = P_SCALE(iVar9) - HalfScale;
                        P_SCALE(iVar9) = fVar15;
                        if (fVar15 < 0.2f) P_ACTIVE(iVar9) = '\0';
                        break;
                    case 1:
                        fVar15 = P_SCALE(iVar9) - 2.0f;
                        P_SCALE(iVar9) = fVar15;
                        if (fVar15 < 0.2f) P_ACTIVE(iVar9) = '\0';
                        break;
                    case 2:
                        if (P_LIFE(iVar9) < 1) P_ACTIVE(iVar9) = '\0';
                        if (P_LIFE(iVar9) > 5 &&
                            *reinterpret_cast<const char*>(P_ENT(iVar9)) == '\0') {
                            // El owner conserva su campo de 32 bits; no depende de la base del pool.
                            P_LIFE(iVar9) = 5;
                        }
                        {
                            float lt2 = (float)P_LIFE(iVar9) * ParticleLightC;
                            P_LR(iVar9) = lt2;
                            P_LG(iVar9) = lt2;
                            P_LB(iVar9) = lt2;
                        }
                        P_SCALE(iVar9) += AlphaFadeStep;
                        P_POSX(iVar9) = P_TGX(iVar9) + P_VELX(iVar9);
                        {
                            float newY = P_VELY(iVar9) + P_TGY(iVar9);
                            P_POSY(iVar9) = newY;
                            float newZ = P_VELZ(iVar9) + P_TGZ(iVar9);
                            P_TGY(iVar9) = newY;
                            P_POSZ(iVar9) = newZ;
                            P_TGX(iVar9) += P_VELX(iVar9);
                            P_TGZ(iVar9) = newZ;
                        }
                        break;
                    case 3:
                        P_SCALE(iVar9) *= 0.8f;
                        break;
                    }
                } else {
                    if (iVar5 == 0x499) goto label_4b5;
                    if (iVar5 == 0x49c) {
                        P_ROT(iVar9) += 20.0f;
                    }
                }
                continue;
            }

            if (iVar5 == 0x497) {
                // Type 0x497: bounce + glow decay
                fVar15 = (float)P_LIFE(iVar9) * 0.0625f;
                P_LR(iVar9) = fVar15;
                P_LG(iVar9) = fVar15;
                P_LB(iVar9) = fVar15;
                P_POSZ(iVar9) += P_GRAV(iVar9);
                P_GRAV(iVar9) -= 2.0f;
                fVar15 = RequestTerrainHeight(P_POSX(iVar9), P_POSY(iVar9));
                if (P_POSZ(iVar9) < fVar15) {
                    P_POSZ(iVar9) = fVar15;
                    fVar15 = P_GRAV(iVar9) * ShakeBounce;
                    P_LIFE(iVar9) -= 4;
                    P_GRAV(iVar9) = fVar15;
                }
                P_POSX(iVar9) += P_VELX(iVar9);
                P_POSY(iVar9) += P_VELY(iVar9);
                P_POSZ(iVar9) += P_VELZ(iVar9);
                continue;
            }

            // Types < 0x497
            if (iVar5 > 0x47f) {
                if (iVar5 == 0x490) {
                    fVar15 = P_GRAV(iVar9) + 0.01f;
                    P_GRAV(iVar9) = fVar15;
                    P_SCALE(iVar9) += fVar15;
                    fVar15 = (float)P_LIFE(iVar9) * JointLerpStep;
                    P_LR(iVar9) = fVar15;
                    P_LG(iVar9) = fVar15;
                    P_LB(iVar9) = fVar15;
                }
                continue;
            }

            if (iVar5 == 0x47f) {
                P_POSZ(iVar9) -= P_GRAV(iVar9);
                P_POSY(iVar9) -= 1.0f;
                P_GRAV(iVar9) += 1.0f;
                P_SCALE(iVar9) *= ParticleDampGeneral;
                continue;
            }

            if (iVar5 < 0x67) continue;

            if (iVar5 > 0x68) {
                if (iVar5 == 0x47e) {
                    // Type 0x47e: complex multi-sub with camera shake
                    iVar5 = P_SUB(iVar9);
                    if (iVar5 == 0) {
                        fVar19 = 0.5f;
                    } else if (iVar5 == 2) {
                        fVar19 = 4.0f;
                    } else if (iVar5 == 1 || iVar5 == 5) {
                        P_LR(iVar9) *= 0.9f;
                        P_LG(iVar9) *= 0.9f;
                        P_LB(iVar9) *= 0.9f;
                        P_SCALE(iVar9) *= ParticleDampGeneral;
                        continue;
                    } else if (iVar5 == 3) {
                        intptr_t entPtr = P_ENT(iVar9);
                        P_LR(iVar9) *= 0.9f;
                        P_LG(iVar9) *= 0.9f;
                        P_LB(iVar9) *= 0.9f;
                        P_SCALE(iVar9) *= ParticleDampD;
                        fVar15 = P_GRAV(iVar9) + 5.0f;
                        P_GRAV(iVar9) = fVar15;
                        P_POSX(iVar9) = *(float*)(entPtr + 0x10);
                        fVar3 = P_POSX(iVar9) + 2.0f;
                        P_POSY(iVar9) = *(float*)(entPtr + 0x14);
                        P_POSZ(iVar9) = *(float*)(entPtr + 0x18);
                        P_POSX(iVar9) = fVar3;
                        P_POSY(iVar9) -= 2.0f;
                        P_POSZ(iVar9) += fVar15;
                        continue;
                    } else if (iVar5 == 4) {
                        // Subtipo 4: la particula se RE-ANCLA cada tick a un hueso
                        // del dueño.  Es lo que hace que el aura de Swell Life
                        // (efecto 0x47e/1, que spawnea estas particulas) siga al
                        // personaje en vez de quedarse donde se casteo.
                        //
                        // IDA 0x477090:
                        //   TransformPosition(Models + 188*ownerType, boneMatrix,
                        //                     Position, (float*)v5 + 4, 0);
                        //   *v8             = *(float*)(v14+16) + *v8;
                        //   *((float*)v5+5) = *(float*)(v14+20) + ...;
                        //   *((float*)v5+6) = *(float*)(v14+24) + ...;
                        //
                        // El indice de hueso vive en +0x40 (P_ROT): lo escribe
                        // Particle_Spawn case 4 con su parametro Scale, que el
                        // caller toma de la tabla ParticleEffectIdTable {25,26,27,20,34,
                        // 35,36,0}.  El +0x0C del slot queda fijo en 2.0f, asi
                        // que leer el hueso de ahi daba siempre el mismo.
                        intptr_t entPtr = P_ENT(iVar9);
                        if (entPtr != 0) {
                            float localP[3] = { 0.0f, 0.0f, 0.0f };
                            void* mdl = (void*)((char*)ModelsBase + *(short*)(entPtr + 2) * BMD_STRIDE);
                            intptr_t boneTab = *(intptr_t*)&AsObject(entPtr)->BoneMatrices;
                            long long lBone = (long long)(double)P_ROT(iVar9); // __ftol analog
                            // Guard del port (IDA no lo tiene): sin tabla de huesos
                            // el deref cae fuera de todo lo mapeado, y un indice
                            // mayor que numBones (model+34) lee pasado el alloc.
                            int nBones = (boneTab != 0) ? (int)*(short*)((char*)mdl + 34) : 0;
                            if (boneTab != 0 && lBone >= 0 && (int)lBone < nBones) {
                                // BMD__TransformPosition(this, BoneMatrix, Pos, WorldPos, Translate)
                                BMD_TransformPosition(mdl,
                                    (float*)((intptr_t)lBone * 0x30 + boneTab),
                                    localP, &P_POSX(iVar9), 0);
                                P_POSX(iVar9) += *(float*)(entPtr + 0x10);
                                P_POSY(iVar9) += *(float*)(entPtr + 0x14);
                                P_POSZ(iVar9) += *(float*)(entPtr + 0x18);
                            }
                        }
                        iVar5 = _rand();
                        P_GRAV(iVar9) += (float)(iVar5 % 0x28 + 0x3c) * ParticleGravScale;
                        iVar5 = _rand();
                        P_SCALE(iVar9) -= (float)(iVar5 % 400 + 400) * ParticleScaleDecay;
                        P_POSZ(iVar9) += P_GRAV(iVar9);
                        P_LR(iVar9) *= ParticleColorDecayB;
                        P_LG(iVar9) *= ParticleColorDecayB;
                        P_LB(iVar9) *= ParticleColorDecayB;
                        continue;
                    } else {
                        continue;
                    }
                    // Shared path for sub 0 and 2: camera shake + drift
                    iVar5 = P_SUB(iVar9);
                    iVar6 = _rand();
                    fVar15 = (float)(_rand() % 0x7d1 - 1000) * ParticleDriftScale;
                    float fDrift = (float)(iVar6 % 0x7d1 - 1000) * ParticleDriftScale + LegacyParticleDriftPosY;
                    float fShakeZ = ParticleDriftPositionZ * fVar19;
                    P_POSX(iVar9) += (LegacyParticleDriftPosX + fVar15) * fVar19;
                    P_POSY(iVar9) += fDrift * fVar19;
                    P_POSZ(iVar9) += fVar19 * 5.0f + fShakeZ;
                    if (iVar5 == 0) {
                        fVar15 = P_SCALE(iVar9) - AlphaFadeStep;
                    } else if (iVar5 == 1) {
                        fVar15 = P_SCALE(iVar9) * ParticleDampC;
                    } else {
                        fVar15 = P_SCALE(iVar9) * ParticleDampGeneral;
                    }
                    P_SCALE(iVar9) = fVar15;
                    P_LR(iVar9) = fVar15;
                    P_LG(iVar9) = fVar15;
                    P_LB(iVar9) = fVar15;
                    if (iVar5 == 1) {
                        fVar15 = P_SCALE(iVar9) * 0.3f;
                        P_LR(iVar9) = fVar15;
                        P_LG(iVar9) = fVar15;
                        P_LB(iVar9) = fVar15;
                    }
                    if (iVar5 == 5) {
                        fVar15 = P_SCALE(iVar9) * 0.3f;
                        P_LR(iVar9) = fVar15;
                        P_LG(iVar9) = fVar15;
                        P_LB(iVar9) = fVar15;
                    }
                    if ((iVar5 == 0 && P_SCALE(iVar9) <= 0.1f) ||
                        (iVar5 == 2 && P_SCALE(iVar9) <= 0.3f)) {
                        P_LIFE(iVar9) = -1;
                        P_ACTIVE(iVar9) = '\0';
                    }
                    continue;
                }
                continue; // types between 0x68 and 0x47e not handled above
            }

            // Types 0x67..0x68: glow + fade
            if (P_LIFE(iVar9) < 1) P_ACTIVE(iVar9) = '\0';
            if (P_SUB(iVar9) == 1) {
                fVar15 = P_GRAV(iVar9) + P_SCALE(iVar9);
            } else {
                fVar15 = P_SCALE(iVar9) + GemScaleStep;
            }
            P_SCALE(iVar9) = fVar15;
            {
                float lt3[3] = { 0.05f, 0.05f, 0.05f };
                // fall through to color decay label
            }
            goto label_light_decay;
        } // end iVar5 < 0x4a7

        // ── Types 0x4a7..0x4c3 ───────────────────────────────────────────────
        switch (iVar5) {

        case 0x4a7: {
            // Terrain light + positioning
            unsigned long long uv = (unsigned long long)(long long)(double)((float10)WorldTime * (float10)SinFreqWorldTime);
            P_ROT(iVar9) = (float)(int)((long long)(uv) % 1000) * SinFreqWorldTime;
            float lightA = (float)P_LIFE(iVar9) * JointLerpStep;
            float ltA0 = lightA * HalfScale;
            float ltA1 = lightA;
            float ltA2 = lightA * 0.8f;
            {
                float ltBuf[3] = { ltA0, ltA1, ltA2 };
                AddTerrainLight(P_POSX(iVar9), P_POSY(iVar9), (float*)ltBuf, 3, (float*)&PrimaryTerrainLightStorage[0]);
            }
            if (P_SUB(iVar9) == 2) {
                intptr_t entPtr = P_ENT(iVar9);
                P_LR(iVar9) = ltA0;
                P_LG(iVar9) = ltA1;
                P_SCALE(iVar9) += 0.1f;
                P_LB(iVar9) = ltA2;
                P_POSX(iVar9) = *(float*)(entPtr + 0x10);
                P_POSY(iVar9) = *(float*)(entPtr + 0x14);
                P_POSZ(iVar9) = *(float*)(entPtr + 0x18) + 80.0f;
            }
            break;
        }

        case 0x4ab:
        case 0x4ad: {
            float grav2 = P_GRAV(iVar9) + 0.004f;
            P_GRAV(iVar9) = grav2;
            switch (P_SUB(iVar9)) {
            case 5:
            case 6:
                P_SCALE(iVar9) -= 0.04f;
                P_ROT(iVar9) += 5.0f;
                break;
            case 7:
                P_FRAME(iVar9) = (0xf - P_LIFE(iVar9)) / 6;
                // fall through
            case 0:
                P_SCALE(iVar9) -= 0.04f;
                break;
            case 8:
                P_SCALE(iVar9) *= ParticleDampGeneral;
                P_ROT(iVar9) += 5.0f;
                break;
            case 9: {
                intptr_t entPtr = P_ENT(iVar9);
                P_POSX(iVar9) = *(float*)(entPtr + 0x10) + P_TGX(iVar9);
                P_POSY(iVar9) = *(float*)(entPtr + 0x14) + P_TGY(iVar9);
                P_POSZ(iVar9) = *(float*)(entPtr + 0x18) + P_TGZ(iVar9);
                iVar5 = _rand();
                float rndG = (float)((iVar5 % 0x3c + 0x3c) / 100);
                fVar15 = P_GRAV(iVar9);
                P_GRAV(iVar9) = rndG + fVar15;
                P_SCALE(iVar9) -= (rndG + fVar15) * 0.0111111114f;
                break;
            }
            case 10:
                P_SCALE(iVar9) *= ParticleDampGeneral;
                break;
            default:
                P_SCALE(iVar9) = grav2 + P_SCALE(iVar9);
                P_VELX(iVar9) *= ParticleDampC;
                P_VELY(iVar9) *= ParticleDampC;
                P_VELZ(iVar9) *= ParticleDampC;
                break;
            }
            P_POSZ(iVar9) += P_GRAV(iVar9) * 10.0f;
            P_FRAME(iVar9) = (0x17 - P_LIFE(iVar9)) / 6;
            break;
        }

        case 0x4ac: {
            fVar15 = P_GRAV(iVar9) + AnimSpeedB;
            P_GRAV(iVar9) = fVar15;
            P_SCALE(iVar9) += fVar15;
            P_VELX(iVar9) *= ParticleDampB;
            P_VELY(iVar9) *= ParticleDampB;
            P_VELZ(iVar9) *= ParticleDampB;
            P_POSZ(iVar9) += fVar15 * 20.0f;
            fVar15 = (float)P_LIFE(iVar9) * 0.2f;
            P_LR(iVar9) = fVar15;
            P_LG(iVar9) = fVar15;
            P_LB(iVar9) = fVar15;
            break;
        }

        case 0x4b0: {
            if (P_LIFE(iVar9) < 1) P_ACTIVE(iVar9) = '\0';
            switch (P_SUB(iVar9)) {
            case 1:
                if (P_LIFE(iVar9) == 10) {
                    P_VELY(iVar9) += ParticleVelYAdd;
                    P_SCALE(iVar9) -= 0.15f;
                }
                fVar15 = (float)(_rand() % 0x168);
                break;
            case 2:
                fVar15 = (float)(_rand() % 0x168);
                break;
            case 3:
                P_ROT(iVar9) = (float)(_rand() % 0x168);
                continue;
            case 4: {
                intptr_t entPtr = P_ENT(iVar9);
                P_POSX(iVar9) += *(float*)(entPtr + 0x10) - P_TGX(iVar9);
                P_POSY(iVar9) += *(float*)(entPtr + 0x14) - P_TGY(iVar9);
                P_POSZ(iVar9) += *(float*)(entPtr + 0x18) - P_TGZ(iVar9) + P_GRAV(iVar9);
                fVar15 = P_GRAV(iVar9) + 0.1f;
                P_TGX(iVar9) = *(float*)(entPtr + 0x10);
                P_TGY(iVar9) = *(float*)(entPtr + 0x14);
                P_TGZ(iVar9) = *(float*)(entPtr + 0x18);
                P_GRAV(iVar9) = fVar15;
                fVar15 = (float)(_rand() % 0x168);
                break;
            }
            case 5:
                if (P_LIFE(iVar9) == 10) {
                    P_VELY(iVar9) += ParticleVelYAdd;
                    P_SCALE(iVar9) *= 0.8f;
                }
                fVar15 = (float)(_rand() % 0x168);
                break;
            default:
                continue;
            }
            P_ROT(iVar9) = fVar15;
            label_light_decay:
            P_LR(iVar9) -= AlphaFadeStep;
            P_LG(iVar9) -= AlphaFadeStep;
            P_LB(iVar9) -= AlphaFadeStep;
            break;
        }

        case 0x4b5:
        case 0x4b6:
        label_4b5: {
            fVar15 = P_VELX(iVar9) * ParticleDampGeneral;
            P_VELX(iVar9) = fVar15;
            float vy = P_VELY(iVar9) * ParticleDampGeneral;
            P_VELY(iVar9) = vy;
            float vz = P_VELZ(iVar9) * ParticleDampGeneral;
            P_VELZ(iVar9) = vz;
            P_FRAME(iVar9) = (0xc - P_LIFE(iVar9)) / 3;
            P_POSX(iVar9) += fVar15;
            P_POSY(iVar9) += vy;
            P_POSZ(iVar9) += vz;
            break;
        }

        case 0x4bf: {
            P_FRAME(iVar9) = (0x14 - P_LIFE(iVar9)) / 2;
            if (P_SUB(iVar9) != 1) {
                float ltBF = (float)P_LIFE(iVar9) * 0.05f;
                float lt4[3] = { ltBF * HalfScale, ltBF * 0.3f, ltBF * 0.1f };
                AddTerrainLight(P_POSX(iVar9), P_POSY(iVar9), (float*)lt4, 4, (float*)&PrimaryTerrainLightStorage[0]);
            }
            break;
        }

        case 0x4c0: {
            P_FRAME(iVar9) = (0xc - P_LIFE(iVar9)) / 3;
            break;
        }

        default:
            break;
        } // end types 0x4a7..0x4c3 switch

    } // end particle loop
}

// Undefine particle helper macros to avoid polluting other translation units
#undef P_BASE
#undef P_ACTIVE
#undef P_TYPE
#undef P_SUB
#undef P_SCALE
#undef P_POSX
#undef P_POSY
#undef P_POSZ
#undef P_DIRX
#undef P_ANGLE
#undef P_LR
#undef P_LG
#undef P_LB
#undef P_LIFE
#undef P_ENT
#undef P_ROT
#undef P_FRAME
#undef P_GRAV
#undef P_VELX
#undef P_VELY
#undef P_VELZ
#undef P_EX0
#undef P_EX1
#undef P_EX2
#undef P_TGX
#undef P_TGY
#undef P_TGZ
#undef BMP_HEIGHT

// Particle_Render.cpp
// Particle_Render @ 0x0046BE40  (145 lines, 36 basic blocks)
//
// Updates particle simulation state and renders all active particles each frame.
// Called from Game_RenderTick after Terrain_Render().
//
// ── PARTICLE POOL ─────────────────────────────────────────────────────────────
//
//   Base:   ParticlePoolBase
//   Stride: 0x6f * 4 = 0x1bc bytes per entry
//   Count:  500 entries (pool ends at 0x7b271af = base + 500*0x1bc - 4)
//
//   Particle struct (offsets relative to piVar2, each field in int-size units):
//     piVar2[-0x18]    — byte: active flag (0 = slot free, skip)
//     piVar2[+0x40]    — byte: visible / renderable flag (0 = skip)
//     piVar2[-0x5e]    — ushort: particle type code
//     piVar2[-0x17]    — int: sub-type (color variant selector, 0-4)
//     piVar2[-0x15]    — int: lifetime counter (incremented by 1.0 per frame for 0x4a7)
//     piVar2[-0x14]    — float: world X position
//     piVar2[-0x13]    — float: world Y position
//     piVar2[-0x0f]    — float: world Z position (negated when passed to draw)
//     piVar2[+0x00]    — int: used for 0x4f0/0x4f1 size/countdown
//
// ── PER-FRAME UPDATES (each active particle) ─────────────────────────────────
//
//   _rand()                — advance RNG state
//   GL_SetBlendAdditive()         — frame counter / timing update (used for 0x4f1 orbit angle)
//
// ── PARTICLE TYPE SWITCH ──────────────────────────────────────────────────────
//
//   case 0x4a7  (Linear / fire spark):
//     piVar2[-0x15] += 0.2f     (lifetime += delta_time)
//     size = piVar2[0] * 0.1f  (base_size * tile_scale)
//     RGB = (constant R, G, B based on velocity)
//     gravity = -(float)piVar2[-0xf]
//     → RenderTerrainAlphaBitmap(0x4a7, x, y, size, size, &color_r, z_neg, 1.0)
//
//   case 0x4b0  (Random walk / snow):
//     uVar1 = rand() & 0x80000003   (small random int)
//     size  = (uVar1 + 8) * 0.1f
//     RGB   = constant
//     → RenderTerrainAlphaBitmap(0x4b0, x, y, 2.0, 2.0, &color_r, z_neg, 1.0)
//
//   case 0x4f0  (Fade / glow):
//     Lifetime fade:
//       if piVar2[0] < 5: fVar3 -= (5 - count) * delta
//       if piVar2[-0x17] == 4: local_18 = (float)piVar2[-0x15]
//                              special sin-based size for type 4
//       else: local_18 = (0x14 - piVar2[0]) * 0.052f  (linear scale-down)
//     Color by sub-type (piVar2[-0x17]):
//       0, 1: local_c = fVar3*0x48B, local_8 = fVar3*0x53C, local_4 = fVar3
//       2:    local_c = fVar3*0x48B, local_8 = fVar3,       local_4 = fVar3*0x53C
//       3:    local_c = fVar3,       local_8 = fVar3*0x53C, local_4 = fVar3*0x48B
//       4:    local_c = fVar3,       local_8 = fVar3*0x50C, local_4 = fVar3*0x24F
//       (warm orange/red, warm reverse, cool blue-green, fire red-orange)
//     → RenderTerrainAlphaBitmap(0x4f0, x, y, scale, scale, &local_c, z_neg, 1.0)
//
//   case 0x4f1  (Circular orbit / portal ring):
//     GL_SetBlendAdditive()   — get frame time
//     fVar6 = (frame_counter % 0xe10) * JointLerpStep  (rotation angle, 0-3600°)
//     if piVar2[-0x17] == 2:
//       if piVar2[0] < 0xb: size = 1.0 - (10-count)*1.0
//       else: local_18 = (0x14-count) * some_scale; size = 1.0
//     else:
//       Effect_DrawRing(0x4f1, pos, 360, 520, 600, +fVar6, 0, 0.0)  → Orbit+
//       Effect_DrawRing(0x4f1, pos, 360, 520, 600, -fVar6, 0, 0.0)  → Orbit-
//     → RenderTerrainAlphaBitmap(0x4f0, x, y, size, size, &local_c, z_neg, 1.0)
//
//   default (0x4a8 and all others):
//     goto switchD_0046be8b_caseD_4a8 → skip directly to:
//     RenderTerrainAlphaBitmap(type, x, y, piVar2[-0x17], local_18, &local_c, z_neg, 1.0)
//     (passes sub-type as 'w', local_18 as extra param)
//     Note: 0x4a8 case falls through to default dispatch.
//
// ── PARTICLE DRAW CALL ────────────────────────────────────────────────────────
//
//   RenderTerrainAlphaBitmap(type, x, y, w, h, color_ptr, z, alpha)
//     → Particle_Draw(type, world_x, world_y, size_w, size_h, &rgba, world_z, alpha)
//     Likely: project world coords to screen, call glVertex/glTexCoord, set glColor.
//     type selects texture or render mode (0x4a7=spark, 0x4b0=snowflake, 0x4f0=glow blob)
//
// ── FUNCTION CROSS-REFERENCE ─────────────────────────────────────────────────
//
//   RenderTerrainAlphaBitmap  → Particle_Draw(type, x, y, w, h, color, z, alpha)
//   GL_SetBlendAdditive  → Frame_GetTime() or Frame_UpdateCounter()
//   Effect_DrawRing  → Particle_SpawnOrbit(type, pos, r_min, r_mid, r_max, angle, flag, param)
//   _rand         → MSVC rand()
//   0.2f  → g_DeltaTime (float, seconds per frame)
//   0.1f  → g_TileScale (float, world units per tile)
//   1.0f  → particle max intensity / base_size constant



namespace pc_m4_1 {
struct ParticleSample { bool valid = false; short type = 0; int variant = 0; float puff = 1.0f; };
ParticleSample samples[kEffectPoolSize];
}
using namespace pc_m4_1;
void Particle_InvalidateRender(const void *entity) {
    const uintptr_t offset = (uintptr_t)entity - (uintptr_t)EffectPoolBase;
    // El índice es por OBJECT_STRIDE: con 0x1bc, en x64 pasaba de 199 y pisaba
    // los globals siguientes (la burbuja de chat pendiente: crash en Blood Castle).
    if (offset < (uintptr_t)kEffectPoolSize * OBJECT_STRIDE && offset % OBJECT_STRIDE == 0) samples[offset / OBJECT_STRIDE].valid = false;
}
// DESVIACION: el pool se muestrea antes del pase de personajes, a 25 Hz.
void Particle_PrepareRender() {
    for (int i = 0; i < kEffectPoolSize; ++i) {
        char *slot = (char *)EffectPoolBase + i * OBJECT_STRIDE;
        ParticleSample &sample = samples[i];
        sample.valid = slot[0] && slot[EntityOffset(352)];
        if (!sample.valid) continue;
        sample.type = *(short *)(slot + 2);
        sample.variant = *(int *)(slot + 4);
        _rand(); // IDA consume esta muestra incluso para tipos sin draw propio.
        if (sample.type == 1191) *(float *)(slot + 12) += 0.2f;
        if (sample.type == 1200) sample.puff = (float)(_rand() % 4 + 8) * 0.1f;
    }
}

// =============================================================================
// IDA: FUN_0046be40 @ 0x0046BE40 — Particle_RenderAll
// Itera el effect pool EffectPoolBase (kEffectPoolSize slots; IDA: 200). Para cada slot
// activo y visible, despacha por type code (1191/1200/1264/1265) llamando a
// RenderTerrainAlphaBitmap con escala/color/rotación per-tipo:
//   1191 = scaling glow (incrementa scale 0.2/frame, color desde counter)
//   1200 = animated puff (random scale 0.8..1.1)
//   1264 = colored puff con palette de 5 variantes (var=0..4)
//   1265 = special rotating effect con 2 sprites + var-dependent fade
//
// IDA walker: v1 = (float*)(pool_base + 0x60), stride 111 floats = 0x1BC.
// Slot offsets (relativos a v1, byte offsets):
//   +0     active flag (byte at v1-96)
//   +2     type code (WORD at v1-94)
//   +4     variant/palette (int at v1-92, = "v4" 0..4)
//   +12    scale increment field (float at v1-84)
//   +16    pos.x (float)
//   +20    pos.y (float)
//   +36    rotation (float, NEGATED on render)
//   +96    lifetime counter (int at v1+0)
//   +352   visible flag (byte at v1+256)
// (RenderTerrainAlphaBitmap declared in functions.h; Effect_DrawRing too)
void __cdecl Particle_RenderAll(void)
{
    char* base = (char*)&EffectPoolBase[0];
    for (int i = 0; i < kEffectPoolSize; ++i) {
        char* slot = base + i * OBJECT_STRIDE;
        if (slot[0] == 0) continue;          // inactive
        if (slot[EntityOffset(352)] == 0) continue;         // not visible

        WORD typeCode = *(WORD*)(slot + 2);
        int  variant  = *(int*)(slot + 4);
        int  counter  = *(int*)(slot + 96);
        float posX    = *(float*)(slot + 16);
        float posY    = *(float*)(slot + 20);
        float rot     = *(float*)(slot + 36);
        float scaleF  = *(float*)(slot + 12);

        const ParticleSample &sample = samples[i];
        if (!sample.valid || sample.type != typeCode || sample.variant != variant) continue;
        // IDA 0046BE40: EnableAlphaBlend().  00511790 is the separate
        // "minus" blend mode; using it here makes the normal particle pass
        // differ from the original blend equation.
        GL_SetBlendAdditive();

        switch (typeCode) {
        case 1191: {
            float newScale = scaleF;
            float color[3];
            color[0] = color[1] = color[2] = (float)counter * 0.1f;
            RenderTerrainAlphaBitmap(1191, posX, posY, newScale, newScale,
                                     color, -rot, 1.0f);
            break;
        }
        case 1200: {
            float color[3];
            color[0] = color[1] = color[2] = sample.puff;
            RenderTerrainAlphaBitmap(1200, posX, posY, 2.0f, 2.0f,
                                     color, -rot, 1.0f);
            break;
        }
        case 1264: {
            float v3 = 1.0f;
            if (counter < 5) v3 = 1.0f - (float)(5 - counter) * 0.2f;
            float v21;
            if (variant == 4) {
                v21 = scaleF;
                if (v3 == 1.0f) {
                    v3 = (float)sin((double)(60 - counter) * 0.05) + 0.5f;
                }
            } else {
                v21 = (float)(20 - counter) * 0.15f;
            }
            float color[3];
            switch (variant) {
            case 0: case 1:
                color[0] = v3 * 0.4f;
                color[1] = v3 * 0.6f;
                color[2] = v3;
                break;
            case 2:
                color[0] = v3 * 0.4f;
                color[1] = v3;
                color[2] = v3 * 0.6f;
                break;
            case 3:
                color[0] = v3;
                color[1] = v3 * 0.6f;
                color[2] = v3 * 0.4f;
                break;
            case 4:
                color[0] = v3;
                color[1] = v3 * 0.5f;
                color[2] = v3 * 0.1f;
                break;
            default:
                color[0] = color[1] = color[2] = v3;
                break;
            }
            RenderTerrainAlphaBitmap(1264, posX, posY, v21, v21,
                                     color, -rot, 1.0f);
            break;
        }
        case 1265: {
            // IDA repeats EnableAlphaBlend for type 1265.
            GL_SetBlendAdditive();
            float v24 = (float)(((long long)WorldTime) % 3600) * 0.1f;
            float v5 = 1.0f;
            float v0val = 0.0f;
            if (variant == 2) {
                if (counter <= 10) {
                    v5 = 1.0f - (float)(10 - counter) * 0.1f;
                } else {
                    v0val = (float)(20 - counter) * 0.55f;
                }
            } else {
                // 2 sprites con rotación opuesta usando sub_473EA0
                // sub_473EA0 (Particle_Spawn) — IDA passes integer bit
                // patterns 1119092736/1124204544/1128792064 = floats 90/130/180.
                // Per functions.h:350 sig is (int, float*, uint, uint, uint,
                // float, uint, float) — we pass slot pos pointer.
                float* slotPosPtr = (float*)(slot + 16);
                Effect_DrawRing(1265, slotPosPtr,
                             0x42B40000u, 0x43020000u, 0x43340000u,
                             v24, 0u, 0.0f);
                Effect_DrawRing(1265, slotPosPtr,
                             0x42B40000u, 0x43020000u, 0x43340000u,
                             -v24, 0u, 0.0f);
                if (counter >= 5) v5 = 1.0f;
                else v5 = 1.0f - (float)(5 - counter) * 0.2f;
                v0val = (float)(20 - counter) * 0.15f;
            }
            float color[3];
            color[0] = v5;
            color[1] = v5 * 0.4f;
            color[2] = v5 * 0.2f;
            RenderTerrainAlphaBitmap(1264, posX, posY, v0val, v0val,
                                     color, -rot, 1.0f);
            break;
        }
        default:
            break;
        }
    }
}

// Particle_Spawn.cpp — IDA: FUN_00475220 @ 0x00475220
// Allocates a free slot in the particle pool and initialises it.
// The pool starts at SpritePoolBase; each slot is 0x70 bytes.
// Overflow guard: if the slot pointer exceeds 0x7b1166f, returns 0.
//
// Slot layout (offsets within each 0x70 block):
//   +0x00  char     active flag (0=free, 1=alive)
//   +0x04  int      effect_type  (param_1)
//   +0x08  int      sub_type     (param_5)
//   +0x0c  float    scale        (param_6)
//   +0x10  float[3] world_xyz    (param_2)
//   +0x1c  float[3] dir_xyz      (param_3)
//   +0x28  float[3] color_rgb    (param_4)
//   +0x38  int      lifetime     (default 2)
//   +0x3c  int      entity_ptr   (param_7)
//   +0x40  float    rotation
//   +0x44  float    (clear)
//   +0x48  float    extra2
//   +0x4c  float    extra3
//   +0x50  float[3] vel_xyz
//   +0x5c  float[3] color_copy   (set to color_rgb for some types)
//   +0x64  float[3] prev_xyz     (copy of world_xyz for some types)



namespace pc_m5_1 {
// IDA: Particle_Spawn (0x00475220). Presets sin azar; el switch limita
// la consulta a estos siete tipos. Los demás conservan su inicialización.
enum class ParticleRenderSetup : unsigned char { None, Always, ExceptSubtype99 };
struct ParticlePreset {
    int Lifetime;
    bool Angle45;
    bool UnitScale;
    bool ImpactSound;
    ParticleRenderSetup RenderSetup;
};

constexpr int FirstPresetType = 0x4bf;
struct ParticlePresetTable {
    ParticlePreset presets[0x596 - FirstPresetType + 1];
    constexpr ParticlePreset& operator[](int i) { return presets[i]; }
    constexpr const ParticlePreset& operator[](int i) const { return presets[i]; }
};
constexpr ParticlePresetTable MakeParticlePresets()
{
    ParticlePresetTable presets{};
    presets[0x4bf - FirstPresetType] = { 20, false, false, true, ParticleRenderSetup::None };
    presets[0x4c0 - FirstPresetType] = { 12, false, false, true, ParticleRenderSetup::None };
    presets[0x4ce - FirstPresetType] = { 18, true, false, false, ParticleRenderSetup::None };
    presets[0x4cf - FirstPresetType] = { 36, true, false, false, ParticleRenderSetup::ExceptSubtype99 };
    presets[0x4d0 - FirstPresetType] = { 18, false, false, false, ParticleRenderSetup::Always };
    presets[0x4d2 - FirstPresetType] = { 20, false, false, false, ParticleRenderSetup::None };
    presets[0x596 - FirstPresetType] = { 1, false, true, false, ParticleRenderSetup::None };
    return presets;
}
constexpr auto ParticlePresets = MakeParticlePresets();
constexpr int ParticleScaleOffset = 0x0c;
constexpr int ParticleAngleOffset = 0x1c;
constexpr int ParticleLifetimeOffset = 0x38;

void ApplyParticlePreset(char* particle, int type, int subtype)
{
    const auto& preset = ParticlePresets[type - FirstPresetType];
    *(int*)(particle + ParticleLifetimeOffset) = preset.Lifetime;
    if (preset.Angle45) *(float*)(particle + ParticleAngleOffset) = 45.0f;
    if (preset.UnitScale) *(float*)(particle + ParticleScaleOffset) = 1.0f;
    if (preset.ImpactSound) PlayBuffer(0x2c, 0, 0);
    if (preset.RenderSetup == ParticleRenderSetup::Always ||
        (preset.RenderSetup == ParticleRenderSetup::ExceptSubtype99 && subtype != 99))
        ItemDrop_SetupRenderRef(reinterpret_cast<BYTE*>(particle));
}
// IDA: Particle_Spawn (0x00475220), tipos 1241..1244.
// rand() es no negativo: los restos conservan el orden y número de llamadas.
struct ParticleDispersion {
    int MinimumLifetime;
    int ScaleVariants;
    bool HasVelocity;
};
constexpr ParticleDispersion ParticleDispersions[] = {
    { 30, 6, false },
    { 15, 8, true },
    { 15, 8, true },
    { 15, 8, true },
};
constexpr int ParticleColorOffset = 0x28;
constexpr int ParticleDriftOffset = 0x4c;

void ApplyParticleDispersion(char* particle, int type)
{
    const auto& definition = ParticleDispersions[type - 1241];
    *(int*)(particle + ParticleLifetimeOffset) = _rand() % 10 + definition.MinimumLifetime;
    const int scaleStep = _rand() % definition.ScaleVariants;
    float* color = (float*)(particle + ParticleColorOffset);
    color[0] = 1.0f;
    color[1] = 1.0f;
    color[2] = 1.0f;
    *(float*)(particle + ParticleScaleOffset) = (float)(scaleStep + 4) * GemScaleStep;
    if (definition.HasVelocity) {
        float* drift = (float*)(particle + ParticleDriftOffset);
        drift[0] = (float)(_rand() % 32 - 16) * 0.1f;
        drift[1] = (float)(_rand() % 32 - 16) * 0.1f;
        drift[2] = (float)(_rand() % 32 - 32) * 0.1f;
    }
}
// IDA: Particle_Spawn (0x00475220), tipos 1221/1222. Cada trayectoria
// conserva sus matrices, destino y orden de rand; los vectores son contiguos.
constexpr int ParticlePositionOffset = 0x10;
constexpr int ParticlePreviousPositionOffset = 0x64;

void InitializeDirectedParticle(char* particle, int subtype, float* sourceAngle)
{
    float* position = (float*)(particle + ParticlePositionOffset);
    float* angle = (float*)(particle + ParticleAngleOffset);
    *(float*)(particle + ParticleScaleOffset) = (float)(_rand() % 32 + 32) * 0.01f;
    position[0] = (float)(_rand() % 16 - 8) + position[0];
    position[1] = (float)(_rand() % 16 - 8) + position[1];
    float matrix[12];
    float direction[3] = { 0.0f, 3.0f, 0.0f };
    if (subtype == 0) {
        Matrix_BuildFromEuler(sourceAngle, matrix);
    } else {
        angle[2] = (float)(_rand() % 360);
        Matrix_BuildFromEuler(angle, matrix);
        direction[1] = 15.0f;
    }
    Vector_Rotate(direction, matrix, (float*)(particle + ParticleDriftOffset));
    angle[0] = (float)(_rand() % 360);
}

void InitializeRadialParticle(char* particle, int, float*)
{
    float* angle = (float*)(particle + ParticleAngleOffset);
    const int scaleStep = _rand() % 32;
    angle[0] = 0.0f;
    angle[1] = 0.0f;
    *(float*)(particle + ParticleScaleOffset) = (float)(scaleStep + 64) * 0.01f;
    angle[2] = (float)(_rand() % 360);
    float matrix[12];
    Matrix_BuildFromEuler(angle, matrix);
    float direction[3];
    direction[0] = 0.0f;
    direction[1] = (float)(_rand() % 64);
    direction[2] = (float)(_rand() % 16 + 16);
    Vector_Rotate(direction, matrix, (float*)(particle + ParticlePreviousPositionOffset));
    angle[0] = 0.0f;
    angle[1] = 0.0f;
    angle[2] = 0.0f;
}

struct ParticleTrajectory {
    int Lifetime;
    void (*Initialize)(char*, int, float*);
};
constexpr ParticleTrajectory ParticleTrajectories[] = {
    { 32, InitializeDirectedParticle }, // 1221: dirección de entrada o giro aleatorio.
    { 50, InitializeRadialParticle },   // 1222: offset rotado, ángulos finales a cero.
};
// IDA: Particle_Spawn (0x00475220), tipos 1196/1383.
// Desplazamiento en Y: se conserva el orden del azar y la escala de cada tipo.
struct ParticleLinearMotion {
    int Lifetime;
    int SpeedVariants;
    const float* SpeedFactor;
    bool RandomScaleAndGray;
};
constexpr ParticleLinearMotion ParticleLinearMotions[] = {
    { 12, 8, &SmokeDriftFactor, false }, // 1196: escala fija, color de entrada.
    { 24, 16, &PuffDriftFactor, true }, // 1383: escala aleatoria, gris.
};
constexpr int ParticleRotationOffset = 0x40;

void ApplyParticleLinearMotion(char* particle, const ParticleLinearMotion& definition)
{
    *(int*)(particle + ParticleLifetimeOffset) = definition.Lifetime;
    float* drift = (float*)(particle + ParticleDriftOffset);
    drift[0] = 0.0f;
    const int speedStep = _rand() % definition.SpeedVariants;
    drift[2] = 0.0f;
    if (!definition.RandomScaleAndGray)
        *(float*)(particle + ParticleScaleOffset) = 0.8f;
    drift[1] = (float)(speedStep + 32) * *definition.SpeedFactor;
    if (definition.RandomScaleAndGray)
        *(float*)(particle + ParticleScaleOffset) = (float)(_rand() % 128 + 128) * 0.01f;
    const int rotation = _rand() % 360;
    if (definition.RandomScaleAndGray) {
        float* color = (float*)(particle + ParticleColorOffset);
        color[0] = 0.5f;
        color[1] = 0.5f;
        color[2] = 0.5f;
    }
    *(float*)(particle + ParticleRotationOffset) = (float)rotation;
}
// IDA: Particle_Spawn (0x00475220), tipos 1268/subtipo 6 y 1382.
void InitializeRotatingImpulse(char* particle, float scale)
{
    *(int*)(particle + ParticleLifetimeOffset) = _rand() % 5 + 25;
    const int rotation = _rand() % 360;
    *(float*)(particle + ParticleScaleOffset) = scale;
    *(float*)(particle + ParticleRotationOffset) = (float)rotation;
    const int speedStep = _rand() % 10;
    float* drift = (float*)(particle + ParticleDriftOffset);
    drift[1] = 0.0f;
    drift[0] = (float)(speedStep + 5) * 0.4f;
    drift[2] = (float)(_rand() % 10 + 5) * 0.2f;
}

// IDA: Particle_Spawn (0x00475220), tipo 1381: cero y no cero son variantes distintas.
struct ParticleImpulse {
    const float* ScaleFactor;
    const float* ScaleBase;
    const float* HorizontalFactor;
    const float* VerticalFactor;
};
constexpr ParticleImpulse ParticleImpulses[] = {
    { &AnimSpeedB, &HalfScale, &ImpulseDriftHorizA, &ImpulseDriftVertA },
    { &ImpulseDriftVertB, &ImpulseScaleBaseB, &ImpulseDriftVertA, &ImpulseDriftVertB },
};

void InitializeParticleImpulse(char* particle, int subtype)
{
    const int lifetime = _rand() % 5 + 20;
    *(float*)(particle + ParticleRotationOffset) = 0.0f;
    *(int*)(particle + ParticleLifetimeOffset) = lifetime;
    const auto& definition = ParticleImpulses[subtype != 0 ? 1 : 0];
    *(float*)(particle + ParticleScaleOffset) =
        (float)(_rand() % 10) * *definition.ScaleFactor + *definition.ScaleBase;
    float* drift = (float*)(particle + ParticleDriftOffset);
    drift[0] = (float)(_rand() % 10 + 5) * *definition.HorizontalFactor;
    drift[1] = (float)(_rand() % 10 - 5) * *definition.HorizontalFactor;
    drift[2] = (float)(_rand() % 10 + 5) * *definition.VerticalFactor;
}
// IDA: Particle_Spawn (0x00475220), tipo 1191: sólo subtipos 0..3.
struct ParticleScalePreset { int Lifetime; float Scale; };
constexpr ParticleScalePreset ParticleScalePresets[] = {
    { -1, 0.15f }, { 10, 0.0f }, { 20, 1.0f }, { 1, -1.0f },
};
// IDA: Particle_Spawn (0x00475220), fuego 1220/subtipos 1, 3 y 11.
struct ParticleFirePreset {
    int Lifetime;
    bool RandomScale;
    bool OffsetPosition;
    bool CopyColor;
};
constexpr ParticleFirePreset ParticleFires[] = {
    { 50, true, true, false }, { 10, true, false, false }, { 50, false, true, true },
};
constexpr int ParticleSecondaryColorOffset = 0x58;
constexpr float ParticleFixedRotations[] = { 0.0f, 45.0f, 315.0f };

void InitializeFireParticle(char* particle, const ParticleFirePreset& preset)
{
    *(int*)(particle + ParticleLifetimeOffset) = preset.Lifetime;
    if (preset.RandomScale)
        *(float*)(particle + ParticleScaleOffset) = (float)(_rand() % 32 + 80) * 0.01f;
    if (preset.OffsetPosition) {
        float* position = (float*)(particle + ParticlePositionOffset);
        position[0] = (float)(_rand() % 64 - 32) + position[0];
        position[1] = (float)(_rand() % 64 - 32) + position[1];
        position[2] = (float)(_rand() % 64 + 32) + position[2];
    }
    float* angle = (float*)(particle + ParticleAngleOffset);
    angle[0] = (float)(_rand() % 90 - 45);
    const int rotation = _rand() % 360;
    float* drift = (float*)(particle + ParticleDriftOffset);
    drift[0] = 0.0f;
    if (preset.CopyColor) {
        auto* color = (unsigned int*)(particle + ParticleColorOffset);
        auto* copy = (unsigned int*)(particle + ParticleSecondaryColorOffset);
        copy[1] = color[1]; copy[2] = color[2]; copy[0] = color[0];
    }
    angle[2] = (float)rotation;
    const int speedStep = _rand() % 8;
    drift[2] = 0.0f;
    drift[1] = -(float)(speedStep + 40);
}
} // namespace
using namespace pc_m5_1;

// IDA: Particle_Spawn (0x00475220)
int __cdecl Particle_Spawn(int param_1, float *param_2, float *param_3, float *param_4,
                         int param_5, float param_6, intptr_t param_7)
{
    float *pfVar1;
    float *pfVar2;
    float *pfVar3;
    float fVar4;
    float fVar5;
    int   iVar6;
    int   iVar7;
    unsigned int uVar8;
    int   iVar9;
    int   iVar10;
    char *pcVar11;
    long double fVar12;
    long double fVar13;
    // Locales contiguos: IDA Particle_Spawn (0x00475220) declara `float in1[3]`
    // en [ebp-3Ch] y lo pasa entero a VectorRotate.  Ghidra lo emitio como TRES
    // escalares sueltos (local_3c/38/34 = ebp-0x3C/-0x38/-0x34) y los seis call
    // sites de esta funcion hacen `Vector_Rotate(&local_3c, ...)`, o sea leen 3
    // floats contiguos desde el primero.  MSVC no garantiza ese layout, asi que
    // se usa un array real.
    float in1_3c[3];
    float &local_3c = in1_3c[0];
    float &local_38 = in1_3c[1];
    float &local_34 = in1_3c[2];
    float local_30[12];

    // ── scan pool for free slot ────────────────────────────────────────────────
    // Pool de kParticlePoolSize slots: se itera por índice, no por el end-bound absoluto
    // 0x7b1166f del binario.
    iVar6 = 0;
    pcVar11 = SpritePoolBase;
    while (*pcVar11 != '\0') {
        pcVar11 = pcVar11 + 0x70;
        iVar6 = iVar6 + 1;
        if (iVar6 >= kParticlePoolSize)
            return 0;
    }

    RenderFxSnapshots_New(pcVar11);

    // ── base initialisation ────────────────────────────────────────────────────
    *(int *)(pcVar11 + 8)  = param_5;
    *pcVar11               = '\x01';               // mark active
    *(int *)(pcVar11 + 4)  = param_1;              // effect_type
    pfVar1 = (float *)(pcVar11 + 0x10);
    pfVar2 = (float *)(pcVar11 + 0x1c);
    *pfVar1                    = *param_2;
    *(float *)(pcVar11 + 0x14) = param_2[1];
    *(float *)(pcVar11 + 0x18) = param_2[2];
    // prev_xyz = world_xyz
    *(float *)(pcVar11 + 100)  = *param_2;          // +0x64
    *(float *)(pcVar11 + 0x68) = param_2[1];
    *(float *)(pcVar11 + 0x6c) = param_2[2];
    // color
    *(float *)(pcVar11 + 0x28) = *param_4;
    *(float *)(pcVar11 + 0x2c) = param_4[1];
    *(float *)(pcVar11 + 0x30) = param_4[2];
    // scale
    *(float *)(pcVar11 + 0x0c) = param_6;
    // clear extra / rotation fields
    *(float*)(pcVar11 + 0x48) = 0.0f;
    *(float*)(pcVar11 + 0x44) = 0.0f;
    *(float*)(pcVar11 + ParticleRotationOffset) = 0.0f;
    // lifetime default = 2
    *(int*)(pcVar11 + ParticleLifetimeOffset) = 2;
    *(int *)(pcVar11 + 0x3c) = (int)param_7;       // entity_ptr
    g_ParticleOwner[iVar6] = (uintptr_t)param_7;
    // dir
    *pfVar2                    = *param_3;
    *(float *)(pcVar11 + 0x20) = param_3[1];
    *(float *)(pcVar11 + 0x24) = param_3[2];
    pfVar3 = (float *)(pcVar11 + 0x4c);
    *pfVar3 = 0.0f;
    // clear vel
    *(float*)(pcVar11 + ParticleDriftOffset + 4) = 0.0f;
    *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;

    // IDA: Particle_Spawn (0x00475220). Despacho directo por tipo;
    // cada familia conserva sus subtipos y el orden de inicialización.
    switch (param_1) {
    case 1220: {
        // 0x4c4 — fire/ember type; sub_type selects variant
        switch (param_5) {
        case 0: case 4: case 9:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 16;
            uVar8 = _rand() % 32;
            *(float *)(pcVar11 + 0x0c) = (float)(int)(uVar8 + 0x30) * 0.01f;
            iVar7 = _rand();
            *pfVar2 = (float)(iVar7 % 0x168);
            // IDA: `*((float *)v8 + 16) = (float)((long long)WorldTime % 360);`
            *(float *)(pcVar11 + 0x40) = (float)(int)((long long)WorldTime % 360);
            return iVar6;
        case 1: case 3: case 11:
            InitializeFireParticle(pcVar11, ParticleFires[param_5 == 1 ? 0 : (param_5 == 3 ? 1 : 2)]);
            return iVar6;
        case 2: case 5:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = param_5 == 2 ? 50 : 20;
            uVar8 = _rand() % 64;
            *(float *)(pcVar11 + 0x0c) = (float)(int)(uVar8 + (param_5 == 2 ? 0x40 : 0x62)) * 0.01f;
            iVar7 = _rand();
            *(float *)(pcVar11 + 0x40) = (float)(iVar7 % 0x168);
            uVar8 = _rand() % 32;
            *(float *)(pcVar11 + 0x48) = (float)(int)(uVar8 + 0x3c) * 0.1f;
            return iVar6;
        case 6:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 30;
            iVar7 = _rand();
            *(float *)(pcVar11 + 0x48) = (float)(iVar7 % 1000);
            iVar7 = _rand();
            *(float *)(pcVar11 + 0x0c) = (float)(iVar7 % 0x14 + 0xb4) * 0.01f;
            iVar7 = _rand();
            *pfVar1 = (float)(iVar7 % 200 + -100) * param_6 + *pfVar1;
            iVar7 = _rand();
            *(float *)(pcVar11 + 0x14) = (float)(iVar7 % 200 + -100) * param_6 + *(float *)(pcVar11 + 0x14);
            iVar7 = _rand();
            *pfVar3 = 0.0f;
            *(float*)(pcVar11 + ParticleDriftOffset + 4) = 0.0f;
            *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
            fVar4 = (float)(iVar7 % 0x14 + 0x14) + *(float *)(pcVar11 + 0x18);
            *(float *)(pcVar11 + 0x18) = fVar4;
            *(float *)(pcVar11 + 0x40) = fVar4;
            return iVar6;
        case 7:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 30;
            *pfVar3 = 0.0f;
            uVar8 = _rand() % 4;
            *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
            *(float *)(pcVar11 + 0x50) = (float)(int)(uVar8 + 6) * *(float *)(pcVar11 + 0x0c);
            iVar7 = _rand();
            *(float *)(pcVar11 + 0x48) = (float)(iVar7 % 200) * WindRotScale;
            iVar7 = _rand();
            *(float *)(pcVar11 + 0x0c) =
                (float)(iVar7 % 0x14 + 0x78) * *(float *)(pcVar11 + 0x0c) * 0.01f;
            iVar7 = _rand();
            *(float *)(pcVar11 + 0x40) = (float)(iVar7 % 0x168);
            return iVar6;
        case 8:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 24;
            *pfVar3 = 0.0f;
            uVar8 = _rand() % 8;
            *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
            *(float *)(pcVar11 + 0x50) = (float)(int)(uVar8 + 0x20) * (-0.3f);
            *(float *)(pcVar11 + 0x0c) = *(float *)(pcVar11 + 0x0c) * 0.8f;
            iVar7 = _rand();
            *(float *)(pcVar11 + 0x40) = (float)(iVar7 % 0x168);
            return iVar6;
        case 10:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 16;
            return iVar6;
        default:
            return iVar6;
        }
    }
    case 1190: {
        // 0x4a6 — up-burst with fixed scale
        *(int*)(pcVar11 + ParticleLifetimeOffset) = 10;
        *(float*)(pcVar11 + ParticleScaleOffset) = 1.8f;
        *pfVar2 = 30.0f;
        uVar8 = _rand() % 4;
        *(float *)(pcVar11 + 0x28) = (float)(int)(uVar8 + 6) * 0.1f;
        uVar8 = _rand() % 4;
        *(float *)(pcVar11 + 0x2c) = (float)(int)(uVar8 + 6) * 0.1f;
        uVar8 = _rand() % 4;
        *(float *)(pcVar11 + 0x30) = (float)(int)(uVar8 + 6) * 0.1f;
        *(float *)(pcVar11 + 0x18) = *(float *)(pcVar11 + 0x18) + 260.0f;
        return iVar6;
    }
    case 1175: {
        // 0x497 — matrix-transformed directional burst
        uVar8 = _rand() % 4;
        iVar7 = *(int *)(pcVar11 + 8);
        *(float *)(pcVar11 + 0x0c) = (float)(int)(uVar8 + 4) * 0.1f;
        if (((iVar7 != 0) && (iVar7 != 2)) && (iVar7 != 3)) {
            uVar8 = _rand() % 8;
            *(unsigned int *)(pcVar11 + 0x38) = uVar8 + 8;
            return iVar6;
        }
        uVar8 = _rand() % 16;
        *(unsigned int *)(pcVar11 + 0x38) = uVar8 + 0x18;
        iVar7 = _rand();
        *(float *)(pcVar11 + 0x24) = (float)(iVar7 % 0x168);
        Matrix_BuildFromEuler(pfVar2, local_30);
        uVar8 = _rand() % 16;
        local_3c = 0.0f;
        *(float *)(pcVar11 + 0x48) = (float)(int)(uVar8 + 6);
        iVar7 = _rand();
        local_38 = (float)(iVar7 % 0x14 + 0x14) * 0.1f;
        if (*(int *)(pcVar11 + 8) == 2) {
            *(float *)(pcVar11 + 0x0c) = *(float *)(pcVar11 + 0x0c) + *(float *)(pcVar11 + 0x0c);
            local_3c = local_3c * 3.0f;
            local_38 = local_38 * 3.0f;
        }
        local_34 = 0.0f;
        Vector_Rotate(&local_3c, local_30, pfVar3);
        return iVar6;
    }
    case 1168: {
        // 0x490 — glow with RGBA
        fVar4 = *(float *)(pcVar11 + 0x24) + ParticleZOffset;
        *(int*)(pcVar11 + ParticleLifetimeOffset) = 10;
        *(float*)(pcVar11 + 0x48) = 0.1f;
        *(float *)(pcVar11 + 0x40) = fVar4;
        return iVar6;
    }
    case 1151: {
        // IDA 0x475220 L810-814: `if (Type == 1151) { life =
        // rand() % 8 + 20; return; }`.  El port lo mandaba con un
        // goto al codigo de 0x4ab (vida 24), y el cuerpo real de
        // 1151 habia quedado suelto mas abajo (ver la nota del
        // bloque `< 0x4a7`).
        *(int *)(pcVar11 + 0x38) = _rand() % 8 + 20;
        return iVar6;
    }
    // IDA 0.98j: polvo de Tamachan, tipos 103/104; se conserva el camino activo.
    case 103: case 104: {
        *(int*)(pcVar11 + ParticleLifetimeOffset) = 20;
        iVar7 = _rand();
        *(float *)(pcVar11 + 0x0c) = (float)(iVar7 % 6 + 8) * 0.1f;
        if ((*(int *)(pcVar11 + 4) != 0x68) && (*(int *)(pcVar11 + 8) != 1))
            return iVar6;
        iVar7 = _rand(); *pfVar1 = (float)(iVar7 % 10 + -5) + *pfVar1;
        iVar7 = _rand(); *(float *)(pcVar11 + 0x14) = (float)(iVar7 % 10 + -5) + *(float *)(pcVar11 + 0x14);
        iVar7 = _rand(); *(float *)(pcVar11 + 0x18) = (float)(iVar7 % 10 + -5) + *(float *)(pcVar11 + 0x18);
        if (*(int *)(pcVar11 + 8) != 1) return iVar6;
        *(float *)(pcVar11 + 0x0c) = param_6;
        iVar7 = _rand();
        *(float*)(pcVar11 + ParticleDriftOffset + 4) = 1.0f;
        *(float *)(pcVar11 + 0x48) = (float)(iVar7 % 100) * DeltaTimeScale;
        return iVar6;
    }
    case 1150: {
        // 0x47e — misc bubble/spark
        if (param_5 == 0 || param_5 == 2) {
            iVar7 = _rand(); *(int *)(pcVar11 + 0x38) = iVar7 % 10 + 10;
            iVar7 = _rand(); *(float *)(pcVar11 + 0x48) = (float)(iVar7 % 10) + 10.0f;
            iVar7 = _rand();
        } else if (param_5 == 1) {
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 50;
            return iVar6;
        } else if (param_5 == 3) {
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 10;
            return iVar6;
        } else if (param_5 == 4) {
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 10;
            *(float*)(pcVar11 + 0x48) = 0.0f;
            *(float *)(pcVar11 + 0x40) = param_6;
            *(float*)(pcVar11 + ParticleScaleOffset) = 2.0f;
            return iVar6;
        } else if (param_5 == 5) {
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 25;
            return iVar6;
        } else {
            return iVar6;
        }
        *(float *)(pcVar11 + 0x0c) =
            ((float)(iVar7 % 0x32) + 50.0f) * param_6 * EffectScaleUnit;
        return iVar6;
    }
    case 1176: {
        // 0x498 — directional smoke/mist
        if (param_5 == 1) {
            iVar7 = _rand(); *pfVar2 = (float)(iVar7 % 0x168);
            iVar7 = _rand(); *(float *)(pcVar11 + 0x20) = (float)(iVar7 % 0x168);
            iVar7 = _rand(); *(float *)(pcVar11 + 0x24) = (float)(iVar7 % 0x168);
            Matrix_BuildFromEuler(pfVar2, local_30);
            local_3c = 0.0f; local_38 = -50.0f; local_34 = 0.0f;
            Vector_Rotate(&local_3c, local_30, pfVar3);
            return iVar6;
        }
        if (param_5 == 3) {
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 5;
            return iVar6;
        }
        if (param_5 == 2) {
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 15;
            *pfVar2 = 0.0f;
            *(float*)(pcVar11 + ParticleAngleOffset + 4) = 0.0f;
            *(float*)(pcVar11 + ParticleAngleOffset + 8) = 0.0f;
            *(unsigned int *)(pcVar11 + 0x68) = *(unsigned int *)(pcVar11 + 0x14);
            *(float *)(pcVar11 + 100) = *pfVar1;
            *(unsigned int *)(pcVar11 + 0x6c) = *(unsigned int *)(pcVar11 + 0x18);
            *pfVar3 = (*(float *)(param_7 + 0x10) - *pfVar1) * JointLerpStep;
            *(float *)(pcVar11 + 0x50) =
                (*(float *)(param_7 + 0x14) - *(float *)(pcVar11 + 0x14)) * JointLerpStep;
            *(float *)(pcVar11 + 0x54) =
                (*(float *)(param_7 + 0x18) - *(float *)(pcVar11 + 0x18)) * JointLerpStep;
            return iVar6;
        }
        return iVar6;
    }
    case 1177: case 1205: case 1206: {
        *(int*)(pcVar11 + ParticleLifetimeOffset) = 12;
        uVar8 = _rand() % 4;
        *(float *)(pcVar11 + 0x0c) = (float)(int)(uVar8 + 8) * AlphaFadeStep;
        iVar7 = _rand(); *pfVar2 = (float)(iVar7 % 0x168);
        Matrix_BuildFromEuler(param_3, local_30);
        local_3c = 0.0f;
        uVar8 = _rand() % 16;
        local_38 = -(float)(int)(uVar8 + 8);
        iVar7 = _rand(); local_34 = (float)(iVar7 % 6 + -3);
        Vector_Rotate(&local_3c, local_30, pfVar3);
        if (*(int *)(pcVar11 + 4) == 0x4b6) {
            *(float*)(pcVar11 + ParticleColorOffset) = 0.1f;
            *(float*)(pcVar11 + ParticleColorOffset + 4) = 0.0f;
            *(float*)(pcVar11 + ParticleColorOffset + 8) = 0.0f;
        }
        return iVar6;
    }
    case 1180: {
        uVar8 = _rand() % 8;
        *(float *)(pcVar11 + 0x0c) = (float)(int)(uVar8 + 6) * param_6 * 0.1f;
        iVar7 = _rand();
        *(float *)(pcVar11 + 0x40) = (float)(iVar7 % 0x168);
        return iVar6;
    }
    case 0x4a7: {
        if (param_5 >= 0 && param_5 < 4) {
            const auto& preset = ParticleScalePresets[param_5];
            if (preset.Lifetime >= 0)
                *(int*)(pcVar11 + ParticleLifetimeOffset) = preset.Lifetime;
            *(float*)(pcVar11 + ParticleScaleOffset) = param_5 == 3 ? param_6 : preset.Scale;
        }
        *(float *)(pcVar11 + 0x28) = *param_4    + HalfScale;
        *(float *)(pcVar11 + 0x2c) = param_4[1]  + HalfScale;
        *(float *)(pcVar11 + 0x30) = param_4[2]  + HalfScale;
        return iVar6;
    }

    case 0x4ab:
    case 0x4ad:
        goto switchD_4ab_impl;

    case 0x4ac:
    case 0x567:
        ApplyParticleLinearMotion(pcVar11, ParticleLinearMotions[param_1 == 0x4ac ? 0 : 1]);
        return iVar6;

    case 0x4b0: {
        switch (param_5) {
        case 0:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 20;
            *pfVar3 = 0.0f;
            *(float*)(pcVar11 + ParticleDriftOffset + 4) = 0.0f;
            uVar8 = _rand() % 128;
            *(float *)(pcVar11 + 0x54) = (float)(int)(uVar8 + 0x80) * 0.15f;
            uVar8 = _rand() % 64;
            *(float *)(pcVar11 + 0x0c) = (float)(int)(uVar8 + 0x40) * 0.01f;
            return iVar6;
        case 1:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 15;
            uVar8 = _rand() % 32;
            *pfVar3 = 0.0f;
            *(float *)(pcVar11 + 0x0c) =
                (float)(int)(uVar8 + 0x20) * 0.01f + *(float *)(pcVar11 + 0x0c);
            uVar8 = _rand() % 4;
            break;
        case 2:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 10;
            uVar8 = _rand() % 32;
            *(float *)(pcVar11 + 0x0c) =
                (float)(int)(uVar8 + 0x20) * 0.01f + *(float *)(pcVar11 + 0x0c);
            iVar7 = _rand();
            fVar4 = *param_4; *pfVar3 = 0.0f;
            *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
            fVar5 = (float)(iVar7 % 0x50) * fVar4 * EffectScaleUnit;
            *(float *)(pcVar11 + 0x50) = fVar5;
            Vector_AddRotated(pfVar1, pfVar2, pfVar3);
            fVar4 = *param_4; *pfVar3 = 0.0f;
            fVar4 = (fVar4 - fVar5) * 0.0666666701f;
            *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
            *(float *)(pcVar11 + 0x50) = fVar4;
            fVar13 = (long double)fsin((long double)WorldTime * (long double)ZBobFreq);
            fVar13 = fVar13 * (long double)0.3f + (long double)0.7f;
            *(float *)(pcVar11 + 0x28) = (float)fVar13;
            fVar13 = fVar13 * (long double)HalfScale;
            *(float *)(pcVar11 + 0x2c) = (float)fVar13;
            *(float *)(pcVar11 + 0x30) = (float)fVar13;
            return iVar6;
        case 3:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 10;
            uVar8 = _rand() % 32;
            *pfVar3 = 0.0f;
            *(float*)(pcVar11 + ParticleDriftOffset + 4) = 0.0f;
            fVar4 = (float)(int)(uVar8 + 0x20) * 0.01f;
            *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
            *(float *)(pcVar11 + 0x0c) = fVar4 + *(float *)(pcVar11 + 0x0c);
            fVar13 = (long double)fsin((long double)WorldTime * (long double)ZBobFreq);
            fVar13 = fVar13 * (long double)0.3f + (long double)0.7f;
            *(float *)(pcVar11 + 0x28) = (float)fVar13;
            fVar13 = fVar13 * (long double)HalfScale;
            *(float *)(pcVar11 + 0x2c) = (float)fVar13;
            *(float *)(pcVar11 + 0x30) = (float)fVar13;
            return iVar6;
        case 4:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 5;
            uVar8 = _rand() % 32;
            *(float*)(pcVar11 + 0x48) = 10.0f;
            *(float *)(pcVar11 + 0x0c) =
                (float)(int)(uVar8 + 0x20) * 0.01f + *(float *)(pcVar11 + 0x0c);
            fVar12 = (long double)WorldTime;
            fVar13 = (long double)ZBobFreq;
            *(unsigned int *)(pcVar11 + 100) = *(unsigned int *)(param_7 + 0x10);
            fVar13 = (long double)fsin(fVar12 * fVar13);
            *(unsigned int *)(pcVar11 + 0x68) = *(unsigned int *)(param_7 + 0x14);
            *(unsigned int *)(pcVar11 + 0x6c) = *(unsigned int *)(param_7 + 0x18);
            fVar13 = fVar13 * (long double)0.3f + (long double)0.7f;
            *(float *)(pcVar11 + 0x28) = (float)fVar13;
            fVar13 = fVar13 * (long double)HalfScale;
            *(float *)(pcVar11 + 0x2c) = (float)fVar13;
            *(float *)(pcVar11 + 0x30) = (float)fVar13;
            return iVar6;
        case 5:
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 4;
            *pfVar3 = 0.0f;
            uVar8 = _rand() % 4;
            break;
        default:
            return iVar6;
        }
        fVar4 = (float)(int)(uVar8 + 4) * 0.15f;
        *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
        *(float *)(pcVar11 + 0x50) = fVar4;
        return iVar6;
    }

    case 0x4bf: case 0x4c0: case 0x4ce: case 0x4cf:
    case 0x4d0: case 0x4d2: case 0x596:
        ApplyParticlePreset(pcVar11, param_1, param_5);
        return iVar6;

    case 0x4c5: case 0x4c6: {
        const auto& trajectory = ParticleTrajectories[param_1 - 1221];
        *(int*)(pcVar11 + ParticleLifetimeOffset) = trajectory.Lifetime;
        trajectory.Initialize(pcVar11, param_5, param_3);
        return iVar6;
    }

    case 0x4d9: case 0x4da: case 0x4db: case 0x4dc:
        ApplyParticleDispersion(pcVar11, param_1);
        return iVar6;

    case 0x4df:
        *(float*)(pcVar11 + ParticleAngleOffset + 8) = 0.0f;
        *(float*)(pcVar11 + ParticleAngleOffset + 4) = 0.0f;
        *pfVar2 = 0.0f;
        iVar7 = _rand(); *(float *)(pcVar11 + 0x40) = (float)(iVar7 % 0x168);
        if (param_5 != -1) {
            iVar7 = param_5 + 0xf;
            iVar10 = iVar7 / 2;
            iVar9 = _rand(); *pfVar3                  = (float)(iVar9 % iVar7 - iVar10) * 0.15f;
            iVar9 = _rand(); *(float *)(pcVar11 + 0x50) = (float)(iVar9 % iVar7 - iVar10) * 0.15f;
            iVar9 = _rand();
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 50;
            *(float*)(pcVar11 + ParticleScaleOffset) = 0.1f;
            *(float *)(pcVar11 + 0x54) = (float)(iVar9 % iVar7 - iVar10) * 0.15f + 10.0f;
            return iVar6;
        }
        *(int*)(pcVar11 + ParticleLifetimeOffset) = 2;
        *(float*)(pcVar11 + ParticleScaleOffset) = 0.25f;
        return iVar6;

    case 0x4e1: {
        *(int*)(pcVar11 + ParticleLifetimeOffset) = 60;
        if ((param_5 == 0) || (param_5 == 3)) {
            iVar7 = _rand();
            fVar4 = (float)(iVar7 % 100) * EffectScaleUnit * 4.0f;
            fVar4 = fVar4 + 1.0f;
        } else if (param_5 == 4) {
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 40;
            iVar7 = _rand();
            fVar4 = (float)(iVar7 % 100) * EffectScaleUnit * 5.0f;
            fVar4 = fVar4 + 1.0f;
        } else if (param_5 == 2) {
            iVar7 = _rand();
            fVar4 = ((float)(iVar7 % 100) * EffectScaleUnit + 1.0f) * 5.0f;
        } else {
            goto lab_4e1_skip_size;
        }
        *(float *)(pcVar11 + 0x48) = fVar4;
lab_4e1_skip_size:
        iVar7 = _rand(); *pfVar3 = (float)(iVar7 % 300 + -0x96);
        iVar7 = _rand(); *(float *)(pcVar11 + 0x0c) = (float)(iVar7 % 6) * 0.01f + param_6;
        iVar7 = _rand();
        *pfVar2 = 0.0f;
        *(float*)(pcVar11 + ParticleAngleOffset + 4) = 0.0f;
        *(float*)(pcVar11 + ParticleAngleOffset + 8) = 0.0f;
        *(unsigned int *)(pcVar11 + 0x68) = *(unsigned int *)(pcVar11 + 0x14);
        *(unsigned int *)(pcVar11 + 0x6c) = *(unsigned int *)(pcVar11 + 0x18);
        *(float *)(pcVar11 + 100) = *pfVar1;
        *(float *)(pcVar11 + 0x40) = (float)(iVar7 % 0x168);
        return iVar6;
    }

    case 0x4f4:
        if (param_5 != 6) {
            *(int*)(pcVar11 + ParticleLifetimeOffset) = 30;
            iVar7 = _rand(); *(float *)(pcVar11 + 0x48) = (float)(iVar7 % 1000);
            iVar7 = _rand(); *pfVar1 = (float)(iVar7 % 500 + -0xfa) + *pfVar1;
            iVar7 = _rand(); *(float *)(pcVar11 + 0x14) = (float)(iVar7 % 500 + -0xfa) + *(float *)(pcVar11 + 0x14);
            iVar7 = _rand(); *(float *)(pcVar11 + 0x18) = (float)(iVar7 % 0x14 + 0x14) + *(float *)(pcVar11 + 0x18);
            iVar7 = _rand();
            *(unsigned int *)(pcVar11 + 0x6c) = *(unsigned int *)(pcVar11 + 0x18);
            *(float *)(pcVar11 + 0x68) = (float)(iVar7 % 100) * EffectScaleUnit;
            iVar7 = _rand(); *(float *)(pcVar11 + 0x0c) = (float)(iVar7 % 0x14 + 0xb4) * 0.01f;
            iVar7 = _rand();
            *pfVar3 = 0.0f;
            *(float*)(pcVar11 + ParticleDriftOffset + 4) = 0.0f;
            *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
            *(float *)(pcVar11 + 0x58) = (float)(iVar7 % 0x1e) * EffectScaleUnit + param_6;
            return iVar6;
        }
        InitializeRotatingImpulse(pcVar11, 0.2f);
        return iVar6;

    case 0x565:
        InitializeParticleImpulse(pcVar11, param_5);
        return iVar6;

    case 0x566:
        InitializeRotatingImpulse(pcVar11, 0.5f);
        return iVar6;

    case 0x598:
        *(int*)(pcVar11 + ParticleLifetimeOffset) = 5;
        *(float*)(pcVar11 + 0x48) = 0.0f;
        *(float*)(pcVar11 + ParticleScaleOffset) = 4.0f;
        if (param_5 >= 0 && param_5 < 3)
            *(float*)(pcVar11 + ParticleRotationOffset) = ParticleFixedRotations[param_5];
        return iVar6;

    case 0x599:
        *(int*)(pcVar11 + ParticleLifetimeOffset) = 7;
        iVar7 = _rand();
        *(float*)(pcVar11 + ParticleScaleOffset) = 1.2f;
        *(float *)(pcVar11 + 0x48) = (float)(iVar7 % 0x32 + 0x96) * EffectScaleUnit;
        iVar7 = _rand();
        *(float *)(pcVar11 + 0x40) = (float)(iVar7 % 0x168);
        return iVar6;

    default:
        return iVar6;
    }

    // ── 0x4ab/0x4ad shared implementation ──────────────────────────────
switchD_4ab_impl:
    *(int*)(pcVar11 + ParticleLifetimeOffset) = 24;
    *pfVar3 = 0.0f;
    uVar8 = _rand() % 16;
    *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
    iVar7 = *(int *)(pcVar11 + 8);
    *(float *)(pcVar11 + 0x50) = (float)(int)(uVar8 + 0x20) * (-0.1f);
    if ((iVar7 == 0) || (iVar7 == 5)) {
        uVar8 = _rand() % 64;
        fVar4 = (float)(int)(uVar8 + 0x80) * 0.01f;
    } else if (iVar7 == 7) {
        *pfVar3 = 0.0f;
        uVar8 = _rand() % 32;
        *(float*)(pcVar11 + ParticleDriftOffset + 8) = 0.0f;
        *(float *)(pcVar11 + 0x50) = (float)(int)(uVar8 - 0x10) * (-0.1f);
        uVar8 = _rand() % 64;
        fVar4 = (float)(int)(uVar8 + 0x80) * BigSmokeSizeScale;
    } else if (iVar7 == 9) {
        iVar7 = _rand();
        int s = iVar7 % 0x3c - 0x1e;
        *(float *)(pcVar11 + 100) = (float)(int)s;
        *(float *)(pcVar11 + 0x68) = (float)(int)s;
        *(float *)(pcVar11 + 0x6c) =
            190.0f -
            (float)(int)((s ^ (s >> 0x1f)) - (s >> 0x1f)) * 1.5f;
        goto lab_4ab_setscale;
    } else {
        goto lab_4ab_setscale;
    }
    *(float *)(pcVar11 + 0x0c) = fVar4;
lab_4ab_setscale:
    if (*(int *)(pcVar11 + 8) == 1) {
        uVar8 = _rand() % 4;
        *(float *)(pcVar11 + 0x0c) = (float)(int)(uVar8 + 10) * 0.01f;
    }
    iVar7 = _rand();
    *(float *)(pcVar11 + 0x40) = (float)(iVar7 % 0x168);
    return iVar6;
}
