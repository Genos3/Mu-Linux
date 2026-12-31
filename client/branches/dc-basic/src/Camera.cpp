// Camera.cpp — merged from Camera.cpp, Camera3D.cpp, Camera_Login.cpp, Camera_Movement.cpp, Camera_Unproject.cpp.

#include "stdafx.h"
#include "Gfx.h"
#include "ContentCatalog.h"
#include "Camera.h"
#include "Materials.h"
#include "Camera3D.h"
#include "globals.h"
#include "functions.h"
#include "MuEmu.h"
#include "Net.h"
#include "Window.h"

#pragma warning(disable: 4554 4244 4700)

// External math helpers are declared in functions.h (included via stdafx.h)

// ── FUN_004F9050 @ 0x004F9050 — Camera_SetupFrustum ─────────────────────────
// Computes view frustum from camera position + FOV, then derives tile-space
// bounding boxes for the terrain chunk-cull loop, and 5 frustum half-planes.
//
// param_1: screen width ratio = Screen_GetWidth() * ConvertXScaleBits
// param_2: camera world position [x, y, z]
void __cdecl Camera_SetupFrustum(float param_1, float *param_2)
{
    // Min/max world-space trackers for frustum corners
    float local_7c = 25600.0f;   // min X (init to big value)
    float local_84 = 25600.0f;   // min Y
    float local_80 = 0.0f;       // max X
    float local_88 = 0.0f;       // max Y

    // Vec3_Transform output buffer.
    // VectorIRotate (Vector_InverseRotate) escribe un float[3] contiguo (en el
    // binario original: ebp-0x78/-0x74/-0x70). Tiene que ser un array real: con
    // locals sueltas MSVC no garantiza el layout y el frustum colapsa. Mismo
    // patrón que CreateTerrainNormal.
    float out3[3];

    // 5 frustum corners × 3 floats (contiguous, passed by pointer to Vector_InverseRotate)
    // Corner 0 = apex (at camera, origin in view space)
    // Corners 1–4 = near-plane corners: TL, TR, BR, BL
    float corners[15];

    float local_30[12];  // view rotation matrix from GL

    // Step 1 — FOV half-extents ───────────────────────────────────────────────
    // near_w = tan(FOV * PI/180) * (near_clip * viewscale) * screen_ratio + tile_scale
    // near_h = near_w * aspect_ratio
    long double fov_tan = tanl((long double)Ff(CameraFOVStorage) * (long double)HalfDegToRad);
    long double near_w  = fov_tan * (long double)(Ff(CameraViewFarStorage) * 0.9f) *
                          (long double)param_1 + (long double)GridToWorldScale;
    long double near_h  = near_w * (long double)AspectRatioScale;
    // DESVIACION (in-game): la pirámide del binario es más angosta que la
    // vista real: usa tan(FOV/2) como semiancho sin el aspecto 4:3 y el alto
    // en 0.75 de eso.  Con el FOV de 35 alcanzaba; con 50 cortaba objetos y
    // terreno en los bordes.  Acá se arma con la proyección de verdad
    // (gluPerspective: semialto tan(FOV/2), semiancho * W/H de la ventana,
    // que en pantallas anchas no es 4:3).
    if (SceneFlag == 5 || gWindow.IsWide()) {
        const long double depth = (long double)(Ff(CameraViewFarStorage) * 0.9f);
        near_h = fov_tan * depth + (long double)GridToWorldScale;
        const long double aspect = (gWindow.GetHeight() > 0)
            ? (long double)gWindow.GetRealWidth() / (long double)gWindow.GetHeight() : (4.0L / 3.0L);
        near_w = fov_tan * depth * (long double)param_1 * aspect + (long double)GridToWorldScale;
    }
    // En selección y login anchos se usa también el semialto de la proyección:
    // ensanchar sólo near_w conserva un frustum demasiado bajo y recorta terreno.
    float near_dist     = -(Ff(CameraViewFarStorage) * 0.9f);  // negative near depth

    // Step 2 — 5 view-space corners ───────────────────────────────────────────
    corners[0]  = 0.0f;           // apex (origin)
    corners[1]  = 0.0f;
    corners[2]  = 0.0f;
    corners[3]  = (float)-near_w; // corner 1: top-left
    corners[4]  = (float) near_h;
    corners[5]  = near_dist;
    corners[6]  = (float) near_w; // corner 2: top-right
    corners[7]  = (float) near_h;
    corners[8]  = near_dist;
    corners[9]  = (float) near_w; // corner 3: bottom-right
    corners[10] = (float)-near_h;
    corners[11] = near_dist;
    corners[12] = (float)-near_w; // corner 4: bottom-left
    corners[13] = (float)-near_h;
    corners[14] = near_dist;

    // Step 3 — Rotate to world space + track min/max ──────────────────────────
    GL_GetModelViewMatrix((unsigned int *)local_30);  // get current GL modelview rotation

    for (int i = 0; i < 5; i++)
    {
        Vector_InverseRotate(&corners[i * 3], local_30, out3);

        // World corner = camera_pos + rotated_view_corner
        float wx = CameraPositionX + out3[0];
        float wy = CameraPositionY + out3[1];
        float wz = CameraPositionZ + out3[2];

        // Store to global frustum corner array
        switch (i) {
        case 0: FrustrumVertex=wx; FrustrumCorner0Y=wy; FrustrumCorner0Z=wz; break;
        case 1: FrustrumCorner1X=wx; FrustrumCorner1Y=wy; FrustrumCorner1Z=wz; break;
        case 2: FrustrumCorner2X=wx; FrustrumCorner2Y=wy; FrustrumCorner2Z=wz; break;
        case 3: FrustrumCorner3X=wx; FrustrumCorner3Y=wy; FrustrumCorner3Z=wz; break;
        case 4: FrustrumCorner4X=wx; FrustrumCorner4Y=wy; FrustrumCorner4Z=wz; break;
        }

        if (wx < local_7c) local_7c = wx;
        if (wy < local_84) local_84 = wy;
        if (local_80 < wx) local_80 = wx;
        if (local_88 < wy) local_88 = wy;
    }

    // Step 4 — World coords → tile indices with 4-tile alignment margin ───────
    // Faithful to Ghidra: floor4(tile_index) ± 4, clamped.
    // The compiler used fchs + __ftol; equivalent: (int)(v/scale)/4*4 ± 4.
    auto floor4tile_min = [](float world, float scale) -> int {
        int t = (int)(world / scale);
        return ((t + (t >> 31 & 3)) >> 2) * 4 - 4;
    };
    auto floor4tile_max = [](float world, float scale) -> int {
        int t = (int)(world / scale);
        return ((t + (t >> 31 & 3)) >> 2) * 4 + 4;
    };

    // Near tile bounds — clamped [0, 0xFB = 251]
    int iVar2 = floor4tile_min(local_7c, GridToWorldScale);
    FrustrumBoundMinX_1 = iVar2;
    int iVar3 = floor4tile_min(local_84, GridToWorldScale);
    FrustrumBoundMinY_1 = iVar3;
    int iVar1 = floor4tile_max(local_80, GridToWorldScale);
    FrustrumBoundMaxX_1 = iVar1;
    FrustrumBoundMaxY_1 = floor4tile_max(local_88, GridToWorldScale);

    if (iVar2 < 0)              { iVar2 = 0; FrustrumBoundMinX_1 = 0; }
    if (iVar3 < 0)              { iVar3 = 0; FrustrumBoundMinY_1 = 0; }
    if (iVar1 < 0)              { iVar1 = 0; FrustrumBoundMaxX_1 = 0; }
    if ((int)FrustrumBoundMaxY_1 < 0)  FrustrumBoundMaxY_1 = 0;
    if (0xfb < iVar2)           FrustrumBoundMinX_1 = 0xfb;
    if (0xfb < iVar3)           FrustrumBoundMinY_1 = 0xfb;
    if (0xfb < iVar1)           FrustrumBoundMaxX_1 = 0xfb;
    if (0xfb < (int)FrustrumBoundMaxY_1) FrustrumBoundMaxY_1 = 0xfb;

    // Extended (far) tile bounds — clamped [0, 0xEF = 239]
    iVar2 = floor4tile_min(local_7c, GridToWorldScale);
    FrustrumBoundMinX_2 = iVar2;
    iVar3 = floor4tile_min(local_84, GridToWorldScale);
    FrustrumBoundMinY_2 = iVar3;
    iVar1 = floor4tile_max(local_80, GridToWorldScale);
    FrustrumBoundMaxX_2 = iVar1;
    FrustrumBoundMaxY_2 = floor4tile_max(local_88, GridToWorldScale);

    if (iVar2 < 0)              { iVar2 = 0; FrustrumBoundMinX_2 = 0; }
    if (iVar3 < 0)              { iVar3 = 0; FrustrumBoundMinY_2 = 0; }
    if (iVar1 < 0)              { iVar1 = 0; FrustrumBoundMaxX_2 = 0; }
    if ((int)FrustrumBoundMaxY_2 < 0)  FrustrumBoundMaxY_2 = 0;
    if (0xef < iVar2)           FrustrumBoundMinX_2 = 0xef;
    if (0xef < iVar3)           FrustrumBoundMinY_2 = 0xef;
    if (0xef < iVar1)           FrustrumBoundMaxX_2 = 0xef;
    if (0xef < (int)FrustrumBoundMaxY_2) FrustrumBoundMaxY_2 = 0xef;

    // Step 5 — 5 frustum plane normals ────────────────────────────────────────
    // Planes from: apex + 2 adjacent near corners; near plane from 3 near corners.
    float plane0[3], plane1[3], plane2[3], plane3[3], plane4[3];
    float c0[3] = { FrustrumVertex, FrustrumCorner0Y, FrustrumCorner0Z };  // apex
    float c1[3] = { FrustrumCorner1X, FrustrumCorner1Y, FrustrumCorner1Z };  // top-left
    float c2[3] = { FrustrumCorner2X, FrustrumCorner2Y, FrustrumCorner2Z };  // top-right
    float c3[3] = { FrustrumCorner3X, FrustrumCorner3Y, FrustrumCorner3Z };  // bot-right
    float c4[3] = { FrustrumCorner4X, FrustrumCorner4Y, FrustrumCorner4Z };  // bot-left

    // IDA Camera_SetupFrustum L169-173 — los 4 planos laterales salen del ápice
    // y el quinto es la BASE de la pirámide (el que corta por distancia):
    //     FaceNormalize(V[0], V[1], V[2], normal[0]);
    //     FaceNormalize(V[0], V[2], V[3], normal[1]);
    //     FaceNormalize(V[0], V[3], V[4], normal[2]);
    //     FaceNormalize(V[0], V[4], V[1], normal[3]);
    //     FaceNormalize(V[3], V[2], V[1], normal[4]);   <-- base, NO el ápice
    // El D del quinto plano se referencia a V[1]. Afecta a TODO lo que pasa por
    // sub_4F9590.
    Triangle_ComputeNormal(c0, c1, c2, plane0);
    Triangle_ComputeNormal(c0, c2, c3, plane1);
    Triangle_ComputeNormal(c0, c3, c4, plane2);
    Triangle_ComputeNormal(c0, c4, c1, plane3);
    Triangle_ComputeNormal(c3, c2, c1, plane4);

    // Store plane normals to globals (read by Frustum_IsVisible)
    FrustrumFaceNormal = plane0[0]; FrustrumPlane0NormalY = plane0[1]; FrustrumPlane0NormalZ = plane0[2];
    FrustrumPlane1NormalX = plane1[0]; FrustrumPlane1NormalY = plane1[1]; FrustrumPlane1NormalZ = plane1[2];
    FrustrumPlane2NormalX = plane2[0]; FrustrumPlane2NormalY = plane2[1]; FrustrumPlane2NormalZ = plane2[2];
    FrustrumPlane3NormalX = plane3[0]; FrustrumPlane3NormalY = plane3[1]; FrustrumPlane3NormalZ = plane3[2];
    FrustrumPlane4NormalX = plane4[0]; FrustrumPlane4NormalY = plane4[1]; FrustrumPlane4NormalZ = plane4[2];

    // Step 6 — Plane D values: D = -(normal · reference_point) ───────────────
    // Los planos 0-3 se referencian al ápice (V[0] = c0); el 4 a V[1] = c1
    // (IDA L186-188: `FrustrumFaceD[4] = -(dot(normal[4], FrustrumVertex[1]))`).
    Ff(FrustrumFaceD) = -(plane0[0]*c0[0] + plane0[1]*c0[1] + plane0[2]*c0[2]);
    Ff(FrustrumPlane1Dist) = -(plane1[0]*c0[0] + plane1[1]*c0[1] + plane1[2]*c0[2]);
    Ff(FrustrumPlane2Dist) = -(plane2[0]*c0[0] + plane2[1]*c0[1] + plane2[2]*c0[2]);
    Ff(FrustrumPlane3Dist) = -(plane3[0]*c0[0] + plane3[1]*c0[1] + plane3[2]*c0[2]);
    Ff(FrustrumPlane4Dist) = -(plane4[0]*c1[0] + plane4[1]*c1[1] + plane4[2]*c1[2]);

    // Step 7 — Apply camera view matrix
    CreateFrustrum2D(param_2);
}

// ── FUN_005112F0 @ 0x005112F0 — Camera_MouseRay ─────────────────────────────
// Converts screen-space mouse position to world-space ray direction.
// out_ray[0..2] = world-space ray direction vector
void __cdecl Camera_MouseRay(int mouseX, int mouseY, float *out_ray)
{
    float view_x = ((float)gWindow.PixelFromUiX(mouseX) - Ff(ViewportCenterX)) *
                   Ff(PerspectiveScaleXBits) * Ff(CameraViewFarStorage);
    float view_y = -((float)gWindow.GetHeight() * (float)mouseY / 0x1e0 - Ff(ViewportCenterY)) *
                   Ff(PerspectiveScaleYBits) * Ff(CameraViewFarStorage);
    float view_z = -Ff(CameraViewFarStorage);

    // Camera forward (negated local-space)
    float cam_fwd_neg[3] = {
        -Ff(CameraTranslateXBits),
        -Ff(CameraTranslateYBits),
        -Ff(CameraTranslateZBits)
    };
    float view_dir[3] = { view_x, view_y, view_z };

    // Transform to world space using stored view matrix
    Vector_InverseRotate(cam_fwd_neg, (float*)&CameraMatrix, (float*)&CameraRayOriginX);
    Vector_InverseRotate(view_dir,    (float*)&CameraMatrix, out_ray);

    out_ray[0] += Ff(CameraRayOriginX);
    out_ray[1] += Ff(CameraRayOriginY);
    out_ray[2] += Ff(CameraRayOriginZ);
}

// ── Compatibility helper; no standalone IDA function ─────────────────────────
// CÓDIGO MUERTO: esta función NO se llama. Es una decompilación errónea
// que asume corners en FrustrumCorner1X..1e8 (que ya están en world coords post
// Camera_SetupFrustum). La verdadera FUN_004F8EB0 (CreateFrustrum2D) vive en
// src/Terrain_RenderTerrain.cpp — usa 4 corners hardcoded escalados por
// GetScreenWidth(), rotados Z=45°, trasladados por cam_pos. Se mantiene por la
// declaración en Camera.h pero no debe llamarse.
void __cdecl Camera_SetMatrix(float *cam_pos)
{
    float angles[3] = { 0.0f, 0.0f, 45.0f };  // fixed roll=45°
    float rot_mat[12];

    Matrix_BuildFromEuler(angles, rot_mat);  // build rotation from euler

    // Transform the 4 near corners (skipping apex at index 0)
    float corners_world[4][3];
    float near_corners[4][3] = {
        { FrustrumCorner1X, FrustrumCorner1Y, FrustrumCorner1Z },  // TL
        { FrustrumCorner2X, FrustrumCorner2Y, FrustrumCorner2Z },  // TR
        { FrustrumCorner3X, FrustrumCorner3Y, FrustrumCorner3Z },  // BR
        { FrustrumCorner4X, FrustrumCorner4Y, FrustrumCorner4Z },  // BL
    };

    for (int i = 0; i < 4; i++)
    {
        float out[3];
        Vector_Rotate(near_corners[i], rot_mat, out);
        corners_world[i][0] = out[0] + cam_pos[0];
        corners_world[i][1] = out[1] + cam_pos[1];
        corners_world[i][2] = out[2] + cam_pos[2];
    }

    // TestFrustrum2D (Frustum_IsVisible) hace test point-in-quad usando los
    // 4 vertices en FrustrumX[0..3] (X) y FrustrumY[0..3] (Y): hay que escribir
    // los 4 (loop de 4 iteraciones, stride 1 float, como el original).
    float* outX = (float*)&FrustrumX;
    float* outY = (float*)&FrustrumY;
    for (int i = 0; i < 4; i++) {
        outX[i] = corners_world[i][0] / GridToWorldScale;  // tile-space X
        outY[i] = corners_world[i][1] / GridToWorldScale;  // tile-space Y
    }
}


// FUN_004F9590 @ 0x004F9590 — Frustum_TestSphere
// Tests if a world-space point is inside the view frustum.
// param_1: xyz position (float[3])
// param_2: radius (frustum half-width extension)
// Returns a short: low byte 1 if inside all planes, high byte flags if outside.
// Recorre los 5 planos del frustum (normales desde FrustrumFaceNormal /
// FrustrumPlane0NormalY.., distancias desde FrustrumFaceD). El original camina las
// normales con un puntero acotado por el literal `< 0x838b804`; acá cada
// componente es un global SEPARADO (el linker no garantiza contigüidad), así
// que se leen por nombre, desenrollado 5×. Los escribe Camera_SetupFrustum.
int __cdecl Frustum_TestSphere(float *param_1, float param_2)
{
    float fVar1 = -param_2;
    byte  bVar3 = 0;

    #define PLANE_TEST(nx, ny, nz, d_global)                                   \
    do {                                                                       \
        float fVar2 = (nx) * param_1[0] + (ny) * param_1[1] + (nz) * param_1[2]\
                    + *(float*)&(d_global);                                    \
        bool ltf = fVar2 < fVar1;                                              \
        bool eqf = fVar2 == fVar1;                                             \
        bVar3 |= (byte)(ltf ? 1 : 0)                                           \
              |  (byte)((ltf || eqf) ? 0x40 : 0);                              \
        if (ltf) return (int)bVar3 << 8;                                       \
    } while (0)

    PLANE_TEST(FrustrumFaceNormal, FrustrumPlane0NormalY, FrustrumPlane0NormalZ, FrustrumFaceD);
    PLANE_TEST(FrustrumPlane1NormalX, FrustrumPlane1NormalY, FrustrumPlane1NormalZ, FrustrumPlane1Dist);
    PLANE_TEST(FrustrumPlane2NormalX, FrustrumPlane2NormalY, FrustrumPlane2NormalZ, FrustrumPlane2Dist);
    PLANE_TEST(FrustrumPlane3NormalX, FrustrumPlane3NormalY, FrustrumPlane3NormalZ, FrustrumPlane3Dist);
    PLANE_TEST(FrustrumPlane4NormalX, FrustrumPlane4NormalY, FrustrumPlane4NormalZ, FrustrumPlane4Dist);

    #undef PLANE_TEST

    return ((int)bVar3 << 8) | 1;  // CONCAT11(bVar3, 1)
}


// FUN_004FA5C0 @ 0x004FA5C0 — Camera_SetViewport
// Stores viewport parameters into globals.
// param_1: x offset,  param_2: y offset
// param_3: width,     param_4: height (int → converted to float at ViewportHeightF)
// Globals: ActionObjCollapseType/b4/b8/bc
// IDA: SetActionObject (0x004FA5C0)
void __cdecl SetActionObject(int param_1,int param_2,int param_3,int param_4)
{
  ActionObjWorldId = param_1;
  ViewportHeightF = (float)param_4;
  ActionObjCollapseType = param_2;
  ActionObjFrameCount = param_3;
  return;
}


// FUN_005113F0 @ 0x005113F0 — Camera_ProjectWorldToScreen (World_ToScreen)
// Projects a 3D world-space point to 2D screen pixel coordinates (640×480 logical).
// param_1: world xyz (float[3])
// param_2: output screen X (int*)
// param_3: output screen Y (int*)
void __cdecl Camera_ProjectWorldToScreen(float *param_1,int *param_2,int *param_3)
{
  // Port directo del IDA Projection (sub_5113F0). Usa la matriz de cámara
  // GUARDADA en CameraMatrix[12] (poblada por GetOpenGLMatrix tras BeginOpengl)
  // en lugar de gluProject sobre el GL state actual. Esto permite proyectar
  // posiciones del mundo a coords de pantalla EVEN AFTER haber cambiado a
  // 2D ortho (necesario para los name labels del char-select que se renderan
  // tras el `glPopMatrix` y `BeginBitmap`).
  float TPos[3];
  Vector_Transform(param_1, (float*)&CameraMatrix, TPos);

  // Perspective divide (eye-space → NDC → window pixels)
  if (TPos[2] == 0.0f) { *param_2 = -1000; *param_3 = -1000; return; }
  float invZ = 1.0f / TPos[2];
  int sx = (int)ViewportCenterX - (int)(TPos[0] * invZ / PerspectiveScaleX);
  int sy = (int)ViewportCenterY + (int)(TPos[1] * invZ / PerspectiveScaleY);

  // Scale from real-window pixels to logical 640×480
  // IDA: `*sx = 640 * *sx / (int)WindowWidth;` — aritmetica CON SIGNO (el cast
  // a (int) del divisor esta justamente para eso).
  int wh = (int)gWindow.GetHeight();
  if (wh == 0) wh = 480;
  int outX = gWindow.UiXFromPixel(sx);
  int outY = 480 * sy / wh;



  *param_2 = outX;
  *param_3 = outY;
}


// FUN_005119B0 @ 0x005119B0 — GL_BeginViewport (GL_SetupView)
// Configures the full 3D projection + modelview matrix for a sub-viewport.
// param_1/2/3/4: logical tile coordinates mapped from the 640x480 grid.
// Sets perspective, camera rotation (yaw/pitch/roll), translation, enables
// depth test, blending, fog; saves modelview matrix to CameraMatrix.
void __cdecl GL_BeginViewport(int param_1,int param_2,int param_3,int param_4)
{
  uint uVar1;
  uint uVar2;
  uint uVar3;
  uint uVar4;

  int viewportX, viewportWidth;
  gWindow.ViewportX(param_1, param_3, viewportX, viewportWidth);
  uVar2 = gWindow.GetHeight() * param_2;
  uVar3 = (uint)viewportWidth;
  uVar4 = (uint)(gWindow.GetHeight() * param_4) / 0x1e0;
  Gfx::MatrixMode(Gfx::Matrix::Projection);
  Gfx::PushMatrix();
  Gfx::LoadIdentity();
  GL_SetViewport(viewportX,uVar2 / 0x1e0,uVar3,uVar4);
  // CameraViewFarStorage es DWORD (bit-pattern float): reinterpretar con Ff() antes de
  // multiplicar. `CameraViewFarStorage * float` haría int→float (0x461c4000=10000.0f
  // pasaría a 1.17e9) y daría un far plane astronómico.
  //
  // FOV y Near pasan crudos como `int` — GL_SetPerspective (GL_LegacyState.cpp)
  // los recibe como `int fov, int near_clip` y hace `Ff()` internamente.
  // Pasarles Ff() aquí causaría DOBLE reinterpretación:
  // 55.0f→int 55→Ff(55)=7.7e-44 → FOV≈0 → pantalla negra.
  // Solo el far necesita Ff() en el caller porque lo multiplicamos por PerspectiveFarScale
  // (1.4f) ANTES de pasarlo — la multiplicación es en float-space aquí.
  GL_SetPerspective(CameraFOVStorage,(float)uVar3 / (float)uVar4,CameraViewNearStorage,Ff(CameraViewFarStorage) * PerspectiveFarScale);
  Gfx::MatrixMode(Gfx::Matrix::ModelView);
  Gfx::PushMatrix();
  Gfx::LoadIdentity();
  // Los ángulos LegacyCameraAngle0/bc/c0 son DWORD (bit-pattern de float): en el asm
  // original FLD los lee como float. Pasarlos directo a glRotatef haría int→float
  // (pitch=-40.0f, 0xc2200000, saldría 3.26e9°): se reinterpretan con Ff(). El
  // eje va como 1.0f literal, no como el bit pattern 0x3f800000.
  Gfx::Rotate(Ff(LegacyCameraAngle1), 0.0f, 1.0f, 0.0f);
  if (CameraTopViewEnabled == '\0') {
    Gfx::Rotate(Ff(LegacyCameraAngle0), 1.0f, 0.0f, 0.0f);
  }
  Gfx::Rotate(Ff(LegacyCameraAngle2), 0.0f, 0.0f, 1.0f);
  Gfx::Translate(-CameraPositionX, -CameraPositionY, -CameraPositionZ);
  // DESVIACION R4g: el productor declara su entrada; el backend aplica los
  // mismos campos que la referencia, sin normalizar blend ni bindings.
  // El color de la niebla legacy sin catálogo aún no tiene un recurso RGBA
  // propio: conservar esa rama de referencia hasta resolver su almacenamiento.
  // DESVIACION: la niebla del server usa sus distancias por mapa (2000..2700
  // si no las manda), calibradas para el alcance normal; se estiran con el
  // alcance de la cámara (cámara 3D y distancia de dibujado), si no con el
  // alcance ampliado tapa todo lo lejano.
  const float fogScale = Ff(CameraViewFarStorage) > 3000.0f ? Ff(CameraViewFarStorage) / 3000.0f : 1.0f;
  float fogStart, fogEnd;
  gContentCatalog.GetFogRange((int)gMapManager.GetCurrentMap(), fogStart, fogEnd);
  if(Materials::Enabled() && (FogEnable=='\0'||gContentCatalog.HasMapFog())){
    Materials::ViewState state;
    if(FogEnable!='\0'){
      state.fog=Materials::ViewFog::Linear;state.fogStart=fogStart*fogScale;state.fogEnd=fogEnd*fogScale;
      gContentCatalog.GetFogColor((int)gMapManager.GetCurrentMap(),state.fogColor);
    }
    Materials::BeginView(state);
    GL_GetModelViewMatrix((unsigned int *)&CameraMatrix);
    return;
  }
  Gfx::Disable(Gfx::Cap::AlphaTest);   // GL_ALPHA_TEST
  Gfx::Enable(Gfx::Cap::Texture2D);    // GL_TEXTURE_2D
  Gfx::Enable(Gfx::Cap::DepthTest);    // GL_DEPTH_TEST
  Gfx::Enable(Gfx::Cap::CullFace);    // GL_CULL_FACE (matches original binary)
  Gfx::DepthMask(true);
  AlphaTestEnableCache = 0;
  Texture2DEnableCache = 1;
  DepthTestEnableCache = 1;
  CullFaceEnableCache = 1;
  DepthMaskCache = 1;
  Gfx::DepthFunc(Gfx::Compare::LessEqual);
  // 0.25f literal: 0x3e800000 es el bit pattern de 0.25f y glAlphaFunc espera
  // GLclampf. Como int se convertiría a 1048576000.0f → clamp a 1.0 → el test
  // "alpha > 1.0" siempre falla y todo el UI con alpha-test queda invisible.
  Gfx::AlphaFunc(Gfx::Compare::Greater, 0.25f);
  if (FogEnable != '\0' && gContentCatalog.HasMapFog()) {
    // DESVIACION (DLL MapFog glEnableFog, ahora catálogo 0.97.20): niebla
    // lineal 2000..2700 con el color del mapa.
    float fog[4];
    gContentCatalog.GetFogColor((int)gMapManager.GetCurrentMap(), fog);
    Gfx::Enable(Gfx::Cap::Fog);
    Gfx::SetFogMode(Gfx::FogMode::Linear);
    Gfx::FogStart(fogStart * fogScale);
    Gfx::FogEnd(fogEnd * fogScale);
    Gfx::FogColor(fog);
    GL_GetModelViewMatrix((unsigned int *)&CameraMatrix);
    return;
  }
  if (FogEnable != '\0') {
    Gfx::Enable(Gfx::Cap::Fog);
    Gfx::SetFogMode(Gfx::FogMode::Exp2);
    Gfx::FogDensity(FogStartDistance);
    Gfx::FogColor((const float*)&FogColor);
    GL_GetModelViewMatrix((unsigned int *)&CameraMatrix);
    return;
  }
  Gfx::Disable(Gfx::Cap::Fog);
  GL_GetModelViewMatrix((unsigned int *)&CameraMatrix);
  return;
}

CCamera3D gCamera3D;

namespace {
    const float kDefaultFov    = 50.0f;
    const float kDefaultPitch  = 48.5f;
    const float kDefaultHeight = 150.0f;
    const float kDefaultYaw    = -45.0f;   // Game_CharSelectTick
}

void CCamera3D::Toggle()
{
    if (SceneFlag != 5) return;
    m_Enabled = !m_Enabled;
    m_Dragging = false;
    UI_AddNotice((char*)(m_Enabled ? "Camara 3D activada" : "Camara 3D desactivada"), 1);
}

void CCamera3D::Restore()
{
    if (!m_Enabled || SceneFlag != 5) return;
    m_Fov = kDefaultFov;
    m_Pitch = kDefaultPitch;
    m_Height = kDefaultHeight;
    CameraAngle[2] = kDefaultYaw;
    UI_AddNotice((char*)"Camara 3D restaurada", 1);
}

void CCamera3D::BeginDrag(int x, int y)
{
    if (!m_Enabled || SceneFlag != 5) return;
    m_Dragging = true;
    m_CursorX = x;
    m_CursorY = y;
}

// Pasos y topes del DLL: 6 grados de giro por evento, 2.42 de inclinación y
// 44 de altura, inclinación entre 22.5 y 90.
void CCamera3D::Drag(int x, int y)
{
    if (!m_Enabled || !m_Dragging || SceneFlag != 5) return;
    if (x > m_CursorX) CameraAngle[2] += 6.0f;
    if (x < m_CursorX) CameraAngle[2] -= 6.0f;
    if (CameraAngle[2] > 315.0f || CameraAngle[2] < -405.0f) CameraAngle[2] = kDefaultYaw;
    if (y > m_CursorY && m_Pitch > 22.5f) { m_Pitch -= 2.42f; m_Height -= 44.0f; }
    if (y < m_CursorY && m_Pitch < 90.0f) { m_Pitch += 2.42f; m_Height += 44.0f; }
    m_CursorX = x;
    m_CursorY = y;
}

// Rueda hacia atrás aleja (más FOV), hacia adelante acerca; entre el 50 % y
// el 200 % del valor inicial, de a 2 grados.
bool CCamera3D::Wheel(int delta)
{
    if (!m_Enabled || m_Dragging || SceneFlag != 5 || delta == 0) return false;
    if (delta < 0 && m_Fov <= kDefaultFov * 2.0f) m_Fov += 2.0f;
    if (delta > 0 && m_Fov >= kDefaultFov * 0.5f) m_Fov -= 2.0f;
    return true;
}

float CCamera3D::GetViewFar() const
{
    const float lift = m_Height - kDefaultHeight;
    // DESVIACION: al alejar con la rueda (más FOV) también crece el alcance.
    const float zoom = m_Fov > kDefaultFov ? m_Fov / kDefaultFov : 1.0f;
    return (3000.0f + (lift < 0.0f ? -lift : lift) * 3.0f) * zoom;
}

// Camera_Login.cpp
// Cámara de la escena de login (Login_CameraUpdate).


// FUN_004F8EB0 @ 0x004F8EB0 — Login_CameraUpdate; wrapper signature differs.
// Real: void Login_CameraUpdate(float *entity_pos). Builds login-screen orbit camera:
// timer-driven rotation (FUN_004CB520 * ConvertXScaleBits * cos/sin constants),
// applies rotation matrix (FUN_004F9DB0 + FUN_004FA0B0) and writes to
// FrustrumX/FrustrumY (login camera world positions).
// Se mantiene void(): los callers (Game_SceneUpdate / Game_EnterWorldTick) no pasan la posición.
void __cdecl Login_CameraUpdate(void) {
    // Wrapper: calls CreateFrustrum2D with login-scene entity[0] world position (+0x10).
    CreateFrustrum2D((float *)(CharactersClient + 0x10));
}

// Camera_Movement.cpp
//
// Animación del recorrido de cámara de la intro/login.


// FUN_0051E4E0 @ 0x0051E4E0 — MoveCamera; intro/login camera walk animation
// Drives camera walk paths using CameraWalk[] waypoints (6 floats each: pos+angle).
// Two modes: lerp (type 0) or linear delta (type 1).
// SceneFlag==2: random waypoint selection. Otherwise: fixed waypoint 5.
void __stdcall MoveCamera(void) {
    // 0x0051E4E0 — Intro/login camera walk animation
    // CameraWalk[] = CameraWalk0PosX (waypoints: 6 floats per entry = pos[3] + angle[3])
    // CurrentCameraCount = CurrentCameraCount, CurrentCameraNumber = CameraNumber
    // CurrentCameraWalkType = CameraWalkType, CameraWalkCut = CameraWalkCut
    // CurrentCameraPosition = LegacyCurrentCamPos0[3], CurrentCameraAngle = LegacyCurrentCamAngle0[3]
    // CurrentCameraWalkDelta = CurrentCameraWalkDelta[6] (pos delta[3] + angle delta[3])
    // 0.0078125f = step scale, CameraLerpSpeed = lerp speed
    // SceneFlag = LegacySceneFlag, CameraFOV = CameraFOVStorage
    // CameraAngle = float[3] at 0x083a42b8, CameraPosition = float[3] at 0x083a42d4

    // Usar los arrays concretos en vez de `(float*)&DAT_*`: los DAT_* son
    // referencias (float&/DWORD&) y tomar `&` sobre una referencia no siempre da el
    // address que uno espera con MSVC/extern (CurrentCameraAngle quedaba en
    // (0,0,0) y la escena se veía sin pitch).
    float* CamWalk = CameraWalkTable;        // concrete float[36]
    float* CurPos = CurrentCameraPosition;       // concrete float[3]
    float* CurAngle = CurrentCameraAngle;        // concrete float[3]
    float* CurDelta = CurrentCameraWalkDelta;              // CurrentCameraWalkDelta[6]
    DWORD walkType = CameraWalkType;
    int camNum = (int)CameraNumber;

    // First frame init: count==-1
    if ((int)CurrentCameraCount == -1) {
        CurAngle[0] = CamWalk[3];
        CurAngle[1] = CamWalk[4];
        CurAngle[2] = CamWalk[5];
        CurPos[0] = CamWalk[0];
        CurPos[1] = CamWalk[1];
        CurPos[2] = CamWalk[2];
        camNum = 1;
        walkType = 1;
        CameraNumber = 1;
        CameraWalkType = 1;
        for (int i = 0; i < 3; i++) {
            CurDelta[i]     = (CamWalk[6 + i] - CurPos[i]) * 0.0078125f;
            CurDelta[i + 3] = (CamWalk[9 + i] - CurAngle[i]) * 0.0078125f;
        }
    }

    CurrentCameraCount = CurrentCameraCount + 1;

    // Check if we should advance to next waypoint
    bool advance = false;
    if (CameraWalkCut == 0) {
        if (CurrentCameraCount >= 0x28) advance = true;
    } else if (CameraWalkCut >= 1 && CurrentCameraCount >= 0x80) {
        advance = true;
    }

    if (advance) {
        CurrentCameraCount = 0;
        if (CameraWalkCut == 0) {
            CameraWalkCut = 1;
        } else if (SceneFlag == 2) {
            // El decompile usaba LegacySceneFlag (una variable que NO existe como xref en el
            // binario; siempre 0). La instrucción real en PE @ 0x0051E5D5 es
            // `CMP [0x005615c0], 2` → SceneFlag.
            // SceneFlag==2 (login): random waypoint 1..4, random walk type 0..1
            unsigned int r = rand();
            unsigned int rMod = r & 0x80000003;
            if ((int)rMod < 0) rMod = (rMod - 1 | 0xfffffffc) + 1;
            camNum = rMod + 1;
            CameraNumber = camNum;
            r = rand();
            walkType = r & 0x80000001;
            if ((int)walkType < 0) walkType = (walkType - 1 | 0xfffffffe) + 1;
            CameraWalkType = walkType;
        } else {
            // Other scenes: fixed waypoint 5, lerp mode
            walkType = 0;
            camNum = 5;
            CameraNumber = 5;
            CameraWalkType = 0;
        }
        // Recompute deltas for new target waypoint
        float* target = CamWalk + camNum * 6;
        for (int i = 0; i < 3; i++) {
            CurDelta[i]     = (target[i] - CurPos[i]) * 0.0078125f;
            CurDelta[i + 3] = (target[i + 3] - CurAngle[i]) * 0.0078125f;
        }
    }

    // Update camera position based on walk type
    if (walkType == 0) {
        // Lerp mode: smooth approach to target
        float* target = CamWalk + camNum * 6;
        for (int i = 0; i < 3; i++) {
            CurPos[i]   = (target[i] - CurPos[i]) * CameraLerpSpeed + CurPos[i];
            CurAngle[i] = (target[i + 3] - CurAngle[i]) * CameraLerpSpeed + CurAngle[i];
        }
    } else {
        // Linear delta mode: add delta each frame (only X and Y)
        for (int i = 0; i < 2; i++) {
            CurPos[i] = CurDelta[i] + CurPos[i];
        }
    }

    // Apply to actual camera: build rotation matrix from angle, transform position
    CameraFOV = 45.0f;
    CameraAngle[0] = 0.0f;
    CameraAngle[1] = 0.0f;
    CameraAngle[2] = CurAngle[2];

    float angles[3] = { CameraAngle[0], CameraAngle[1], CameraAngle[2] };
    float matrix[3][4];
    AngleMatrix(angles, matrix);

    float outPos[3];
    VectorIRotate(CurPos, matrix, outPos);

    CameraPosition[0] = outPos[0];
    CameraPosition[1] = outPos[1];
    CameraPosition[2] = outPos[2];
    CameraAngle[0] = CurAngle[0];

    // DIAG: log camera state every ~20 frames to trace abrupt jumps
    {
        static int s_f = 0;
        if ((s_f % 20) == 0) {
        }
        s_f++;
    }
}

// Camera_Unproject.cpp
// Rayo del mouse en coordenadas de mundo (Camera_BuildMouseRay).


// FUN_005112F0 @ 0x005112F0 — Screen_UnprojectRay(screenX, screenY, outRay).
// Converts screen pixel (param_1, param_2) to a world-space ray direction for mouse picking.
// Uses viewport (DAT_0056156C=W, DAT_00561570=H), projection offsets (DAT_083A429C/A0),
// projection scale (PerspectiveScaleXBits/A8), z-depth CameraViewFarStorage, and view matrix CameraMatrix.
// DESVIACION (DLL Camera3D.cpp, SetDword 0x00511332/60/6C -> 0x005528CC):
// la profundidad del punto sale de una constante de 2000 y no de
// CameraViewFar, para que agrandar el alcance no cambie la posición de los
// items 3D del inventario (RenderItem3D interpola sobre este punto).
static const float kScreenVectorDepth = 2000.0f;

// FUN_005112F0
void __cdecl Camera_BuildMouseRay(int param_1, int param_2, float *param_3) {
    // El original usa locals contiguas en stack (local_18/14/10 es un vec3,
    // local_c/8/4 es otro). Ghidra los declaró como floats separados, y el
    // compilador C++ los puede reubicar en cualquier orden, así que tienen que ser
    // arrays reales: Vector_InverseRotate lee/escribe 3 floats secuenciales.
    // El rayo del mouse (MouseTarget, MouseRayEndPoint) es un SEGMENTO para
    // CollisionDetectLineToFace: el piso más lejos que su extremo no se puede
    // clickear. Con la cámara 3D alejada el fondo de la pantalla queda a más de
    // 2000 y el personaje no caminaba hacia allá. Para ese rayo se vuelve a la
    // profundidad del original, CameraViewFar (que la cámara 3D agranda); la
    // constante del DLL queda sólo para los items 3D del inventario.
    const float depth = (param_3 == (float*)&MouseRayEndPoint && CameraViewFar > kScreenVectorDepth)
                      ? CameraViewFar : kScreenVectorDepth;
    float view_dir[3];
    view_dir[0] =  (float)(int)((UINT)gWindow.PixelFromUiX(param_1) - ViewportCenterX)
                 * PerspectiveScaleX * depth;
    view_dir[1] = -((float)(int)((UINT)(gWindow.GetHeight() * param_2) / 0x1e0 - ViewportCenterY)
                 * PerspectiveScaleY * depth);
    view_dir[2] = -depth;

    float cam_fwd_neg[3] = {
        -CameraTranslateX,
        -CameraTranslateY,
        -CameraTranslateZ
    };

    // Step 1: transform negated view-translation by view rotation → camera world pos
    Vector_InverseRotate(cam_fwd_neg, (float*)&CameraMatrix, (float*)&CameraRayOriginX);
    // Step 2: transform view-space direction by view rotation → world-space direction
    float world_dir[3];
    Vector_InverseRotate(view_dir,    (float*)&CameraMatrix, world_dir);

    // Endpoint = camera position + world-space direction
    param_3[0] = _CameraRayOriginX + world_dir[0];
    param_3[1] = _CameraRayOriginY + world_dir[1];
    param_3[2] = _CameraRayOriginZ + world_dir[2];
}
// Camera_ProjectWorldToScreen — implemented in src/Camera.cpp
// GL_BindTextureSlot — implemented in src/GL_State.cpp
// GL_ResetState — implemented in src/GL_State.cpp
// GL_SetBlendSrcOver — implemented in src/GL_State.cpp
// GL_SetBlendAdditive — implemented in src/GL_State.cpp
// GL_BeginViewport — implemented in src/Camera.cpp
// GL_DrawBillboard — implemented in src/GL_2D.cpp
// GL_BeginSprite — implemented in src/GL_State.cpp
// GL_Begin2D — implemented in src/GL_2D.cpp
// GL_End2D — implemented in src/GL_2D.cpp
// GL_DrawRect — implemented in src/GL_2D.cpp
// SetErrorMessage — implemented in src/GL_State.cpp
// UI_InGameMenu — implemented in src/UI_InGameMenu.cpp (UI_InGameMenu state machine)
