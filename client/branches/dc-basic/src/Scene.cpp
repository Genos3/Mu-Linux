// Scene.cpp — merged from Scene_AssetLoad.cpp, Scene_CharPreview.cpp, Scene_CharSelect.cpp, Scene_CharSelect_Nav.cpp, Scene_Dispatch.cpp, Scene_EntityLifecycle.cpp, Scene_Intro.cpp, Scene_LegacyCleanup.cpp, Scene_LegacyHelpers.cpp, Scene_Loading.cpp, Scene_Login.cpp, Scene_Login_ServerSelect.cpp, Scene_MapTick.cpp, Scene_ObjectInteraction.cpp, Scene_ObjectLegacy.cpp, Scene_Objects.cpp, Scene_ObjectTick.cpp, Scene_ObjectUpdate.cpp, Scene_OpenWorld.cpp, Scene_Resources.cpp, Scene_ServerSelect_Input.cpp.

#include "stdafx.h"
#include "ClientText.h"
#include "TextCore.h"
#include "globals.h"
#include "functions.h"
#include "Gfx.h"
#include "EntityName.h"
#include "UserSettings.h"
#include "Text.h"
#include "ITimer.h"
#include "Scene_CharSelect.h"
#include <cstdint>
#include "ModelTypes.h"
#include "RenderFxSnapshots.h"
#include "ISocket.h"
#include "IFileSystem.h"
#include "ContentCatalog.h"
#include "ServerCharacterStats.h"
#include "MapManager.h"
#include "Scene_Dispatch.h"
#include "Scene_Intro.h"
#include "Scene_Loading.h"
#include "Game_MainLoop.h"
#include "Net.h"
#include <stdlib.h>   // for rand()
#include "ObjectRegistry.h"
#include "structs.h"
#include "IAudio.h"
#include "Scene_Login.h"
#include "Scene_Login_ServerSelect.h"
#include "Scene.h"
#include "ResourceTables.h"
#include "GuardedOperation.h"
#include "ItemDefines.h"
#include "MuEmu.h"
#include "Camera.h"
#include <array>
#include "MeshDraw.h"
#include <vector>
#include <algorithm>
#include "PlatformHeaders.h"

// Scene_AssetLoad.cpp


// IDA: OpenBasicData @ 0x00510320 — Scene_LoadGameAssets
// Loads: cursor TGAs (slots 2-10), interface JPGs (0xE6-0x101, 0x500-0x507),
// effect JPGs/TGAs (0x47E-0x567), then invokes all model, data and sound preload routines.
void __cdecl Scene_LoadGameAssets(void) {
    CHAR local_64[100];
    // Cursor sprites
    OpenPNG("Interface/Cursor.tga",          2,  0x2601, 0x2900, 0, '\x01');
    OpenPNG("Interface/CursorPush.tga",       3,  0x2601, 0x2900, 0, '\x01');
    OpenPNG("Interface/CursorAttack.tga",     4,  0x2601, 0x2900, 0, '\x01');
    OpenPNG("Interface/CursorGet.tga",        5,  0x2601, 0x2900, 0, '\x01');
    OpenPNG("Interface/CursorTalk.tga",       6,  0x2601, 0x2900, 0, '\x01');
    OpenPNG("Interface/CursorRepair.tga",     7,  0x2601, 0x2900, 0, '\x01');
    OpenPNG("Interface/CursorLeanAgainst.tga",8,  0x2601, 0x2900, 0, '\x01');
    OpenPNG("Interface/CursorSitDown.tga",    9,  0x2601, 0x2900, 0, '\x01');
    OpenPNG("Interface/CursorDontMove.tga",  10,  0x2601, 0x2900, 0, '\x01');
    // Interface / HUD JPGs
    OpenPNG("Interface/Menu01_new.jpg",  0xe6, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Menu02.jpg",      0xe7, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Menu03_new.jpg",  0xe8, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Menu04.tga",      0xe9, 0x2600, 0x2900, 0, '\x01');
    // DESVIACION (Fase 4, pantalla ancha; DLL CWideScreen WDecorOld): cabezas de
    // dragon que reemplazan a las de Menu04 en las esquinas de la barra.
    OpenPNG("Interface/WDecorOld.tga",   0x5f0, 0x2600, 0x2900, 0, '');
    OpenPNG("Interface/Menu_Red.jpg",    0xea, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Menu_Blue.jpg",   0xeb, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Menu_Party.jpg",  0xec, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Menu_Character.jpg",  0xed, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Menu_Inventory.jpg",  0xee, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/dialogue2_1.jpg", 0xef, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Message_box.jpg", 0xf0, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/ok.jpg",          0xf1, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/ok2.jpg",         0xf2, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/cancel.jpg",      0xf3, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/cancel2.jpg",     0xf4, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Level_box.jpg",   0xf5, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/level01.jpg",     0xf6, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Menu_Green.jpg",  0xf7, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/dialogue1.jpg",   0xf8, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/dialogue2.jpg",   0xf9, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Guild.jpg",       0xfa, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Message_box1.jpg",0xfb, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Message_box2.jpg",0xfc, 0x2600, 0x2900, 0, '\x01');
    // NIS (new interface system) frames
    OpenPNG("Interface/nis_rsframe.tga", 0x500, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/nis_vframe.jpg",  0x501, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/nis_bar.jpg",     0x502, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/nis_back.jpg",    0x503, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/nis_btnarrow.jpg",0x504, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/nis_btnchat.jpg", 0x505, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/nis_btnsize.jpg", 0x506, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/nis_btnalpha.jpg",0x507, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/nis_btndance.jpg",0x508, 0x2600, 0x2900, 0, '\x01');   // menu de emotes (propio)
    OpenPNG("Interface/nis_btngesture.jpg",0x509, 0x2600, 0x2900, 0, '\x01');   // menu de gestos clasicos (propio)
    OpenPNG("Interface/bar.jpg",         0xfd, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/back1.jpg",       0xfe, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/back2.jpg",       0xff, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/back3.jpg",      0x100, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/Menu03_new_AG.jpg",0x101,0x2600, 0x2900, 0, '\x01');
    // Effect textures
    OpenPNG("Effect/Fire01.jpg",     0x4ab, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Fire02.jpg",     0x4ac, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Fire03.jpg",     0x4ad, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/PoundingBall.jpg",0x567,0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/fi01.jpg",       0x565, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/fi02.tga",       0x566, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Flame01.jpg",    0x4b0, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/flare01.jpg",    0x47e, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Magic_Ground2.jpg",0x4f0,0x2601,0x2900, 0, '\x01');
    OpenPNG("Effect/Magic_Circle1.jpg",0x4f1,0x2601,0x2900, 0, '\x01');
    OpenPNG("Effect/Spark02.jpg",    0x497, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Spark03.jpg",    0x498, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/smoke01.jpg",    0x4c4, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/smoke02.tga",    0x4c5, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/blood01.tga",    0x4b5, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/blood.tga",      0x4b6, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Explotion01.jpg",0x4bf, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/DinoE.jpg",      0x4c0, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Shiny01.jpg",    0x4ce, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Shiny02.jpg",    0x4cf, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Shiny03.jpg",    0x4d0, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/eye01.jpg",      0x4d1, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/ring.jpg",       0x4d2, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Chrome01.jpg",   0x492, 0x2601, 0x2901, 0, '\x01');
    OpenPNG("Effect/blur01.jpg",     0x48d, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Effect/bab2.jpg",       0x493, 0x2601, 0x2901, 0, '\x01');
    OpenPNG("Effect/motion_blur.jpg",0x48e, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Effect/motion_blur_r.jpg",0x48f,0x2600,0x2900, 0, '\x01');
    OpenPNG("Effect/lightning2.jpg", 0x4a7, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Thunder01.jpg",  0x49c, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Spark01.jpg",    0x4e9, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/JointThunder01.jpg",0x4e6,0x2601,0x2900,0,'\x01');
    OpenPNG("Effect/JointSpirit01.jpg", 0x4e5,0x2601,0x2900,0,'\x01');
    OpenPNG("Effect/JointLaser01.jpg",  0x4ea,0x2601,0x2900,0,'\x01');
    OpenPNG("Effect/JointEnergy01.jpg", 0x4eb,0x2601,0x2900,0,'\x01');
    OpenPNG("Effect/JointLaser02.jpg",  0x4ed,0x2601,0x2901,0,'\x01');
    OpenPNG("Monster/iui03.jpg",     0x4f6, 0x2601, 0x2901, 0, '\x01');
    OpenPNG("Monster/magic_H.tga",   0x4fb, 0x2601, 0x2901, 0, '\x01');
    OpenPNG("Item/lower_14m.tga",    0x4fc, 0x2601, 0x2901, 0, '\x01');
    OpenPNG("Skill/Skull.jpg",       0x4fa, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Effect/motion_blur_r2.jpg",0x4ee,0x2601,0x2901,0,'\x01');
    OpenPNG("Effect/Fire04.jpg",     0x4df, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Flare.jpg",      0x4e1, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Chrome02.jpg",   0x4f2, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Effect/flareBlue.jpg",  0x4fd, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/NSkill.jpg",     0x4fe, 0x2601, 0x2900, 0, '\x01');
    OpenPNG("Effect/Flare02.jpg",    0x4e2, 0x2601, 0x2901, 0, '\x01');
    // Model loaders
    Model_LoadPlayerAndItemMeshes(); Model_LoadPlayerEquipmentTextures(); Model_LoadItemMeshes();
    Model_AssignItemTexturePrefixes(); Model_LoadSkillEffectAssets(); UI_LoadInterfaceTextures(); Sound_LoadGameSamples();
    // Data/BMD loaders (locale-sensitive)
    if (g_tex_ext_mode == '\0') {
        crt_sprintf(local_64, "Data2/Local/item_%s.txt", (char*)Data2PathPrefix);
        Item_LoadTextData(local_64);
        Item_SaveBMD("Data/Local/Item.bmd");
        crt_sprintf(local_64, "Data2/Local/skill_%s.txt", (char*)Data2PathPrefix);
        Skill_LoadTextData(local_64);
        Skill_SaveBMD("Data/Local/Skill.bmd");
        Gate_LoadTextData("Data2/Gate.txt");
        Gate_SaveBMD("Data/Gate.bmd");
        crt_sprintf(local_64, "Data2/Local/Filter_%s.txt", (char*)Data2PathPrefix);
        Filter_LoadTextFile(local_64);
        Filter_SaveBMD("Data/Local/Filter.bmd");
        crt_sprintf(local_64, "Data2/Local/FilterName_%s.txt", (char*)Data2PathPrefix);
        FilterName_LoadData(local_64);
        FilterName_SaveBMD("Data/Local/FilterName.bmd");
        // OJO: copy-paste sin corregir — esto carga Dialog_%s.txt con el loader
        // de FilterName y lo guarda encima de FilterName.bmd, o sea pisa el
        // archivo anterior y nunca produce Dialog.bmd.  Ademas IDA usa
        // "Data2\\Local\\Dialog(%s).txt" (parentesis, no guion bajo).  No se
        // corrige porque no existen Dialog_LoadData/Dialog_SaveBMD y toda esta
        // rama es codigo muerto: g_tex_ext_mode ya vale 1 (igual que en el
        // binario), asi que el convertidor Data2 -> .bmd no corre nunca.
        crt_sprintf(local_64, "Data2/Local/Dialog_%s.txt", (char*)Data2PathPrefix);
        FilterName_LoadData(local_64);
        FilterName_SaveBMD("Data/Local/FilterName.bmd");
    } else {
        Item_LoadBMD("Data/Local/Item.bmd");
        Skill_LoadBMD("Data/Local/Skill.bmd");
        Gate_LoadBMD("Data/Gate.bmd");
        OpenFilterFile("Data/Local/Filter.bmd");
        OpenNameFilterFile("Data/Local/FilterName.bmd");
        // IDA abre "Data\\Local\\Dialog.bmd" (string en 0x560B4C), igual que
        // Text.bmd.  El comentario anterior decia que solo existian las
        // variantes Dialog_{Eng,Por,Spn}.bmd y no es cierto: Dialog.bmd esta en
        // Data/Local y es byte por byte identico a Dialog_Spn.bmd, asi que esto
        // no cambia nada hoy — solo deja de hardcodear el idioma.
        // DESVIACION (DLL Language.cpp): Dialog_<idioma>.bmd si hay selección.
        char dialogPath[MAX_PATH];
        Dialog_LoadBMD(LocalizedDataPath("Data/Local/Dialog", ".bmd", dialogPath, sizeof(dialogPath)));
        CSQuest_OpenQuestScript(reinterpret_cast<BYTE*>(g_csQuest), "Data/Local/Quest.bmd");
    }
    crt_sprintf(local_64, "Data/Local/NPCName.txt");   // cliente: archivo sin sufijo de locale
    NPCName_LoadTextData(local_64);
    // DESVIACION (Fase 4, texto Unicode): las palabras de los filtros de chat y
    // de nombres (Filter.bmd / FilterName.bmd, 1000 x 20 bytes) a UTF-8;
    // lo que ya es UTF-8 se deja y el resto se
    // toma como Windows-1252 (NormalizeTextFileInPlace).
    for (int i = 0; i < 1000; ++i) {
        TextEngine::NormalizeTextFileInPlace(WordFilterTable + i * 0x14, 0x14);
        TextEngine::NormalizeTextFileInPlace(NameFilterTable + i * 0x14, 0x14);
    }
    // Sound preloads (tail of OpenBasicData @ 0x00510F65-0x00510FC5).
    // IDs y filenames verificados contra IDA Hex-Rays 00510320_OpenBasicData.c
    // y los binary patches del companion project (Mu-linux-97K/Source/Client/
    // Main/Sound.cpp:162-166). Ghidra había inventado los nombres
    // iPickUp/iGet/iDrop/iEquip — no existen como archivos .wav en Data/Sound.
    LoadWaveFile(4,    "Data\\Sound\\iTitle.wav",        1, '\0');
    LoadWaveFile(0x1b, "Data\\Sound\\iButtonMove.wav",   2, '\0');  // 27
    LoadWaveFile(0x19, "Data\\Sound\\iButtonClick.wav",  1, '\0');  // 25
    LoadWaveFile(0x1a, "Data\\Sound\\iButtonError.wav",  1, '\0');  // 26
    LoadWaveFile(0x1c, "Data\\Sound\\iCreateWindow.wav", 1, '\0');  // 28
    LoadWaveFile(0x25, "Data\\Sound\\iRepair.wav",       1, '\0');  // 37
    LoadWaveFile(0x26, "Data\\Sound\\iWhisper.wav",      1, '\0');  // 38
}
// Monster_LoadStartupData (IDA: Monster_Data_Load) — implemented in src/Monster_Data.cpp
// GL_CaptureScreenshot — implemented in src/GL_State.cpp
// GL_GetModelViewMatrix — implemented in src/GL_State.cpp

// Scene_CharPreview.cpp
// 3D character preview rendering during login and character selection screens.
//
// RenderInfomation3D @ 0x0051e0c0 - Scene_CharPreview
// CharSelect_UpdateInput @ 0x005239a0 - UI_DrawLoginBg


// IDA: RenderInfomation3D (0x0051E0C0)
void RenderInfomation3D(void)
{
  float aspect;
  short itemType;
  byte option1;
  uint level;

  if (InGameUiState == 0x97) {
    if (ItemActionMode != 1) {
      return;
    }
  }
  else if (InGameUiState != 0x99) {
    return;
  }

  Gfx::MatrixMode(Gfx::Matrix::Projection);
  Gfx::PushMatrix();
  Gfx::LoadIdentity();
  GL_SetViewport(0, 0, gWindow.GetRealWidth(), gWindow.GetHeight());
  aspect = (float)((double)gWindow.GetRealWidth() / (double)(int)gWindow.GetHeight());
  GL_SetPerspective(0x3f800000, aspect, (int)CameraViewNearStorage, CameraViewFarStorage);

  Gfx::MatrixMode(Gfx::Matrix::ModelView);
  Gfx::PushMatrix();
  Gfx::LoadIdentity();
  GL_GetModelViewMatrix((unsigned int *)&CameraMatrix);
  GL_EnableDepthTest();
  GL_EnableDepthWrites();

  level = PickedItemLevel;
  itemType = *(short*)PickedItemData;
  option1 = PickedItemDurExtra;
  if (InGameUiState == 0x99) {
    level = PreviewItemLevel;
    itemType = *(short*)PreviewItemData;
    option1 = PreviewItemOption1;
  }

  RenderItem3D(245.0f, 115.0f, 40.0f, 60.0f, (int)itemType, level, option1, 0, '\x01');

  Gfx::PopMatrix();
  Gfx::MatrixMode(Gfx::Matrix::Projection);
  Gfx::PopMatrix();
  Gfx::MatrixMode(Gfx::Matrix::ModelView);
}

void CharSelect_UpdateInput(void)
{
  GL_SetBlendSrcOver('\x01');
  Gfx::Color3f(1.0f, 1.0f, 1.0f);
  // DESVIACION (Fase 4, pantalla ancha; DLL WRenderInterfaceEdge): el marco se
  // pega a los bordes de la ventana (`s` unidades de más a cada lado) y las
  // barras de arriba y de abajo se estiran para cerrar el hueco.  Con 4:3, s = 0.
  const float s = (float)gWindow.GetRightShift();
  GL_DrawTexture(0xc,320.0,0.0,256.0f + s,86.0,0.0,0.0,1.0,0.671875,'','');
  GL_DrawTexture(0xc,64.0f - s,0.0,256.0f + s,86.0,1.0,0.0,-1.0,0.671875,'','');
  GL_DrawTexture(0xd,576.0f + s,0.0,64.0,256.0,0.0,0.0,1.0,1.0,'','');
  GL_DrawTexture(0xd,-s,0.0,64.0,256.0,1.0,0.0,-1.0,1.0,'','');
  GL_DrawTexture(0xe,576.0f + s,256.0,64.0,224.0,0.0,0.0,1.0,0.875,'','');
  GL_DrawTexture(0xe,-s,256.0,64.0,224.0,1.0,0.0,-1.0,0.875,'','');
  GL_DrawTexture(0xf,320.0,448.0,256.0f + s,32.0,0.0,0.0,1.0,1.0,'','');
  GL_DrawTexture(0xf,64.0f - s,448.0,256.0f + s,32.0,1.0,0.0,-1.0,1.0,'','');
}

// Scene_CharSelect.cpp
// Scene_CharSelect @ 0x00523B30  (410 lines, decompile completo)
//
// Pantalla de selección de personaje: fondo 3D + UI 2D.
// Brillo oscilante por sinusoide, órbita de partículas, name labels con color por clase.
//
// ── SIGNATURA ─────────────────────────────────────────────────────────────────
//
//   int Scene_CharSelect(void)
//   returns: low byte != 0 → SwapBuffers; 0 → skip
//
// ── GUARDS ────────────────────────────────────────────────────────────────────
//
//   if (CharSelectSceneInitialized == '\0') return 0; // IDA: DAT_083a7c4b
//   if (0x32 >= CurrentProtocolState) { ... }   // timer guard → solo setup parcial
//
// ── BRILLO OSCILANTE ──────────────────────────────────────────────────────────
//
//   fVar11 = fsin(WorldTime * ZBobFreq)
//   local_70 = (float)(fVar11 * 0.2f + 0.9f)  // range ~0.3..1.0
//   if (SelectedCharConfirm != -1) local_70 = 0.2;   // char hovereado → dim otros más
//
//   // Setear color por slot:
//   for (iVar7 = 0; iVar7 < 5; iVar7++) {
//     entity = CharactersClient + iVar7 * 0x394;
//     if (iVar7 == SelectedHero || iVar7 == SelectedCharacter) {
//       color = (1.0, 1.0, 1.0);    // seleccionado/hover → full bright
//     } else {
//       color = (local_70 * 0.5f, local_70 * 0.5f, local_70 * 0.5f);
//     }
//     entity[0xec..0xf0] = color;   // RGB floats de la entidad
//     if (entity.class == 0x333) entity.y_offset = 20.0;   // Dark Knight offset
//   }
//
// ── PARTÍCULAS ÓRBITALES ──────────────────────────────────────────────────────
//
//   if (SelectedHero != -1 && entity[selected].active) {
//     GL_SetBlendAdditive();   → Frame_UpdateTimer()
//     local_6c = ftol() % 0xe10;   // modulo 3600
//     local_70 = (float)local_6c * JointLerpStep;   // ángulo en radianes
//     Effect_DrawRing(0x4f1, pos, 0x420c0000, 0x425c0000, 0x43160000, +local_70, 0, 0.0);
//     Effect_DrawRing(0x4f1, pos, 0x420c0000, 0x425c0000, 0x43160000, -local_70, 0, 0.0);
//     // 0x4f1 = tipo partícula orbital, ±ángulo = dos partículas en órbita opuesta
//   }
//
// ── RENDER 3D ─────────────────────────────────────────────────────────────────
//
//   glClearColor(0,0,0,1.0);
//   GL_BeginViewport(0, 0, 0x280, 0x1e0);
//   Camera_BuildMouseRay(MouseX, MouseY, &MouseRayEndPoint); → Camera_Update(mx,my,mat)
//   Terrain_Render();     → Terrain_Render()
//   CharSelColorR = 1.0; CharSelColorG = 0.9; CharSelColorB = 0.8;
//   if (SelectedCharConfirm == -1): Mouse_UpdateHoverTargets(); → CharPreview_Render()
//   Entity_RenderAll_3D();     → Entity_RenderAll_3D()
//   RenderBugs();     → Entity_Render_Sprites()
//   FUN_0046c3e0();     → Particle_Render()
//   GL_SetBlendSrcOver('\x01'); GL_SetMode(1)
//   GL_BindTextureSlot(0x15); glColor4f(1,1,1,0.8);
//   GL_BeginSprite();     → SkillEffect_Render_2()
//   Render_DrawSpritePool();     → Portal_Render()
//   RenderParticles();     → ItemDrop_Render_2()
//   glPopMatrix();
//   GL_Begin2D();     → GL_SetupOrtho2D()
//
// ── NAME LABELS (cuando SelectedCharConfirm == -1: ninguno hovereado) ───────────────
//
//   for (iVar9 = 0; iVar9 < 0x11e4; iVar9 += 0x394):
//     entity = CharactersClient + iVar9
//     if (entity[0] != '\0'):
//       Camera_ProjectWorldToScreen(&pos, &screenX, &screenY)   → World_ToScreen(pos, &x, &y)
//       flags = entity[0x1c0]
//       if   flags & 1:  color = 0x8000ffff (cyan)     // Elf?
//       elif flags & 0x12: color = 0x80ffff00 (yellow)  // GM?
//       elif flags & 4:  color = 0x80ffffff (white)
//       elif flags & 8:  color = 0x80ff0000 (red)       // PK
//       else:            color = 0xffffc8b4 (gold)       // normal
//       DrawText(screenX - cx/2, screenY - cy - 3, class_name, font_small)
//       DrawText(screenX - cx/2, screenY,           "%s %d", font_normal)
//
// ── WARNING TEXT (CharSelectWarningFlag != '\0') ──────────────────────────────────────
//
//   color = 0x80ffff00 (yellow)
//   DrawText_Centered(0x140, 0x14a, MsgAccountBlocked)   // "Cannot create..."
//   DrawText_Centered(0x140, 0x15c, MsgContactOperator)
//
// ── SERVER INFO (bottom right, color 0xff67bfdf) ────────────────────────────
//
//   DrawText_Centered(0x1b8, 0x186, &ServerInfoLine1)
//   DrawText_Centered(0x1b8, 0x19a, &ServerInfoLine2)
//   DrawText_Centered(0x1b8, 0x1ae, &ServerInfoLine3)
//
// ── PANEL INFO (estados 0x1b..0x1c: create character) ────────────────────────
//
//   Texture_Draw2D(0x16, 214, iVar9,        213, 256, ...)  // panel principal
//   Texture_Draw2D(0x17, 214, iVar9+0x100,  213, 119, ...)  // panel inferior
//   Flechas de stats (tex 0x1a/0x1b, 0x1c/0x1d) con hit-test mouse
//   Botón OK (tex 0x18 @ 235, iVar9+0x15d, 72×21) — hover tex 0x18/0x19
//   Botón Cancel (tex 0x19 @ 335, iVar9+0x15d, 72×21)
//   Class shadow/highlight si CharSelPageSlot & 0xff == 0: glColor4f(0,0,0,0.3)
//   DrawText(0x11d, iVar9+0xb4, 0) si server seleccionado
//   DrawText_ClassLine(0x11d, iVar9+200, ClassNameTable + class*300)
//
// ── RENDER CHAR PREVIEW (panel create, iVar9 >= 0) ───────────────────────────
//
//   (oscila fsin → CharSelColorR..140 = brillo)
//   fStack_5c = -8.0; uStack_58 = 0xc4480000; fStack_54 = 79.0;
//   CameraFOVStorage = 0x41200000;
//   Matrix_BuildFromEuler(&angles, mat);   → Matrix_FromEuler()
//   Vector_InverseRotate(&pos, mat, &screenPt); → Transform + project
//   CameraPositionX = screenPt.x + CharSelCamOffsetX;
//   CameraPositionY = screenPt.y + CharSelCamOffsetY;
//   GL_BeginViewport(0x11d, iVar9+0x5a, 0x4a, 0x4f);
//   RenderCharacter(&entity, &entity, NULL);   → Entity_UpdateRender()
//   GL_PopMatrixAll();
//
// ── PANEL SERVER SELECT (SelectedCharConfirm == -1, bottom) ─────────────────────────
//
//   // Dimmer basado en si hay slots vacíos:
//   if any_slot_empty: color=1.0 else: color=0.5
//   Texture_Draw2D(0x10, 221, iVar9, 199, 109, 0, 0, 0.777, 0.852, ...)
//   Texture_Draw2D(0x11, 286, iVar9+0x4b, 70, 25, ...) si mouse en zona
//   // Botones Left/Right char:
//   Texture_Draw2D(0x12, AnimatedCameraX, 116, 205, 88, 0, 0, 0.801, 0.688, ...)
//   Texture_Draw2D(0x13, fVar1+0x80, 148, 70, 19, ...) si mouse en zona
//   Texture_Draw2D(0x14, -(int)AnimatedCameraX+0x1b2, 116, 205, 88, ...)
//   Texture_Draw2D(0x15, -(int)AnimatedCameraX+0x1b9, 148, 70, 19, ...) si mouse
//
// ── SUBSISTEMAS FINALES ───────────────────────────────────────────────────────
//
//   CharSelect_UpdateInput()  → CharSelect_UpdateInput()
//   RenderErrorMessage()  → Chat_Render()
//   Scene_MapTick()  → UI_Render()
//   UI_RenderNotices()  → StatusBar_Render()
//   UI_RenderChatLogOverlay()  → Mouse_Render()
//   UI_UpdateFpsCounter/4c3530/4bffa0/0051e0c0/5124b0 → UI finalizadores
//   GL_PopMatrixAll()
//   return CONCAT31(..., 1)  → low byte 1 = SwapBuffers
//
// ── GLOBALS ───────────────────────────────────────────────────────────────────
//
//   CharSelectSceneInitialized (IDA: DAT_083a7c4b) — init flag (guard)
//   CurrentProtocolState   — timer guard (> 0x32 para renderizar)
//   FogEnable   — frame counter reset
//   WorldTime   — frame time accumulator (usado en fsin para brillo)
//   SelectedHero   — selected char index (-1=ninguno)
//   SelectedCharConfirm   — hovered char index (-1=ninguno)
//   SelectedCharacter   — slot local player index
//   DAT_083a021c   — puntero a entidad del char hovereado
//   MouseRayEndPoint   — camera matrix output
//   MouseX   — mouse X
//   MouseY   — mouse Y
//   CharSelectWarningFlag   — warning flag
//   CharSelPageSlot   — char class byte (low byte = slot)
//   DAT_0056156c   — screen_width
//   RenderSubModeFlag   — render sub-mode flag
//   CameraFOVStorage   — camera param
//   CharSelColorR..140 — RGB color del preview local
//   CharSelCamOffsetX..068 — camera offset
//   AnimatedCameraX   — posición X botones left/right
//   ClassNameTable   — tabla de nombres de clase (stride 300 bytes)
//
// ── FUNCIÓN CROSS-REFERENCE ───────────────────────────────────────────────────
//
//   Terrain_Render   → Terrain_Render()
//   Entity_RenderAll_3D   → Entity_RenderAll_3D()
//   RenderBugs   → Entity_Render_Sprites()
//   FUN_0046c3e0   → Particle_Render()
//   Effect_DrawRing   → Particle_Spawn(type, pos, r0, r1, r2, angle, ?, z)
//   Camera_BuildMouseRay   → Camera_Update(mx, my, mat)
//   Camera_ProjectWorldToScreen   → World_ToScreen(pos, &x, &y)
//   Mouse_UpdateHoverTargets   → CharPreview_Render()
//   CharSelect_UpdateInput   → CharSelect_UpdateInput()
//   RenderCharacter   → Entity_UpdateRender(entity, entity, is_local)
//   Vector_InverseRotate   → Matrix_TransformVec(pos, mat, out)
//   Matrix_BuildFromEuler   → Matrix_FromEuler(angles, out)
//   GL_BindTextureSlot   → Particle_SetTexture(type)
//   GL_SetBlendSrcOver   → GL_SetMode(mode)
//   GL_SetBlendAdditive   → Frame_UpdateTimer()



// Scene_CharSelect @ 0x00523B30
// Renders the character selection screen (3D world + 2D UI).
// Returns low byte 1 = SwapBuffers, 0 = skip.

// IDA: iluminación de OpenCharacterScene (0x00523B30).
// DESVIACION: preparar también en SIM, antes de capturar el equipo. El draw
// vuelve a evaluar el pulso y el hover con su WorldTime y restaura su estado.
void SceneCharSelect_PrepareLighting()
{
    const float pulse=(float)((float10)sinl((long double)WorldTime *
        (long double)ZBobFreq) * (float10)0.2f + (float10)0.9f);
    // El slot de creación usa DWORD con sentinel -1; IDA lo compara con signo.
    const float brightness=(int)SelectedCharConfirm>=0 ? 0.2f : pulse;
    if (g_ObjectBucketGrid[0].Head) {
        OBJECT &hover=*AsObject(g_ObjectBucketGrid[0].Head);
        hover.Light[0]=hover.Light[1]=hover.Light[2]=brightness;
        hover.BlendMeshLight=brightness;
    }
    for (int slot=0;slot<5;++slot) {
        OBJECT &o=((CHARACTER *)CharactersClient)[slot].Object;
        const float light=slot==SelectedHero || slot==SelectedCharacter ?
            1.0f : brightness*HalfScale;
        o.Light[0]=o.Light[1]=o.Light[2]=light;
    }
}

int Scene_CharSelect(void)
{
    float     fVar1;
    byte      bVar2;
    uint3     uVar6 = 0;
    float    *pfVar3;
    int       iVar4, iVar7, iVar9;
    char     *pcVar5;
    uint      uVar8;
    bool      bVar10;
    float10   fVar11;
    ulonglong uVar12;
    undefined4 uVar13, uVar14, uVar16;
    tagSIZE   tStack_68;
    float     local_70, fStack_60, fStack_5c, fStack_54;
    int       local_6c;
    undefined4 uStack_58;
    CHAR      aCStack_50[32];
    float     afStack_30[12];

    if (CharSelectSceneInitialized == '\0')
        return (uint)uVar6 << 8;

    if (0x32 < CurrentProtocolState) {
        FogEnable = 0;
        HudTextVisibleFlag = 0;
        // 0x3f800000 son los bits de 1.0f, no la magnitud.
        Gfx::ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        GL_BeginViewport(0, 0, 0x280, 0x1e0);
        Camera_BuildMouseRay(MouseX, MouseY, (float *)&MouseRayEndPoint);

        SceneCharSelect_PrepareLighting();

        Terrain_Render();   // Terrain_Render

        CharSelColorR = 1.0f;
        CharSelColorG = 0.9f;
        CharSelColorB = 0.8f;

        // La selección de preview se publica al terminar el paso lógico.

        // La luz ya está preparada; se conserva la corrección de altura legacy.
        iVar4 = SelectedHero;
        iVar9 = SelectedCharacter;
        iVar7 = 0;
        CharSelectResetScratch = 0;
        do {
            CHARACTER* preview = AsCharacter(CharactersClient) + iVar7;
            if (preview->Helper.Type == 0x333)
                preview->Object.Position[2] = 20.0f;
            iVar7++;
        } while (iVar7 < 5);

        // ── DIAG: log 5 slots once a second so we can verify MG entity state ──
        {
            static DWORD s_lastDiag = 0;
            DWORD now = Platform::GetTimer().Ticks();
            if (now - s_lastDiag > 1000) {
                s_lastDiag = now;
                for (int s = 0; s < 5; ++s) {
                    BYTE* e = (BYTE*)(CharactersClient + s * CHARACTER_STRIDE);
                }
            }
        }
        // ── DIAG: dump camera + current-camera state once/sec
        {
            static DWORD s_lastCAM = 0;
            DWORD now = Platform::GetTimer().Ticks();
            if (now - s_lastCAM > 1000) {
                s_lastCAM = now;
            }
        }
        Entity_RenderAll_3D();

        // Orbital particles for selected char
        if ((SelectedHero != -1) && (((char*)CharactersClient)[SelectedHero * CHARACTER_STRIDE] != '\0')) {
            GL_SetBlendAdditive();   // Frame_UpdateTimer
            uVar12  = (unsigned int)(*(float*)&WorldTime);
            local_6c = (int)((longlong)((ulonglong)(uint)((int)uVar12 >> 0x1f) << 0x20 | uVar12 & 0xffffffff) % 0xe10);
            local_70 = (float)local_6c * JointLerpStep;
            Effect_DrawRing(0x4f1, (float *)(CharactersClient + SelectedHero * CHARACTER_STRIDE + 0x10),
                         0x420c0000, 0x425c0000, 0x43160000,  local_70, 0, 0.0f);
            Effect_DrawRing(0x4f1, (float *)(CharactersClient + SelectedHero * CHARACTER_STRIDE + 0x10),
                         0x420c0000, 0x425c0000, 0x43160000, -local_70, 0, 0.0f);
        }

        RenderBugs();                    // Entity_Render_Sprites
        // MEJORA DEL DLL (no esta en IDA): el binario solo llama RenderBlurs en
        // 0x00523D80; el DLL (Patchs.cpp RenderBlurs_RenderCharacterScene)
        // agrega RenderJoints + RenderEffects para dibujar el efecto de las alas.
        ItemDrop_Render();
        EffectPool_RenderAll();            // RenderEffects (0x0046BBA0)
        Trail_RenderAll();
        GL_SetBlendSrcOver('\x01');              // GL_SetMode(1)
        GL_BindTextureSlot(0x15);
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 0.8f);
        GL_BeginSprite();                    // SkillEffect_Render_2
        Render_DrawSpritePool();                    // Portal_Render
        RenderParticles();                    // ItemDrop_Render_2
        Gfx::PopMatrix();
        // DESVIACION: antialiasing y nitidez opcionales sobre la imagen 3D.
        Gfx::PostProcess(gUserSettings.GetAntialiasing(), gUserSettings.SharpnessAmount());
        GL_Begin2D();                    // GL_SetupOrtho2D
        Gfx::Color3f(1.0f, 1.0f, 1.0f);
        GL_SetBlendSrcOver('\x01');
        GL_ResetState();

        // ── Name labels (no char hovered) ────────────────────────────────────
        {
            static DWORD s_lastNL = 0;
            DWORD now = Platform::GetTimer().Ticks();
            if (now - s_lastNL > 1000) {
                s_lastNL = now;
            }
        }
        if (SelectedCharConfirm == -1) {
            GL_SetBlendSrcOver('\x01');
            Gfx::Color3f(1.0f, 1.0f, 1.0f);
            iVar9 = 0;
            pcVar5 = (char*)CharactersClient;
            do {
                if (pcVar5[iVar9] != '\0') {
                    // ── fStack_5c/uStack_58/fStack_54 del decomp son 3 locales separadas que MSVC
                    // no garantiza contiguas; Camera_ProjectWorldToScreen lee [0]/[1]/[2], así que
                    // se usa un array contiguo posBuf[3].
                    float posBuf[3];
                    posBuf[0] = *(float *)(pcVar5 + iVar9 + 0x10);
                    posBuf[1] = *(float *)(pcVar5 + iVar9 + 0x14);
                    // DESVIACION (Fase 4): se sube la etiqueta sobre la altura original para
                    // que las alas, que sobresalen de la cabeza, no la tapen. Va en unidades
                    // del mundo para que escale con la distancia de cada personaje.
                    constexpr float kLabelLift = 70.0f;
                    posBuf[2] = *(float *)(pcVar5 + iVar9 + 0x18) + 190.0f + kLabelLift;
                    fStack_5c = posBuf[0];
                    uStack_58 = *(undefined4 *)&posBuf[1];
                    fStack_54 = posBuf[2];
                    {
                        static DWORD s_lastNI[5] = {0};
                        int slotIdx = iVar9 / CHARACTER_STRIDE;
                        DWORD now2 = Platform::GetTimer().Ticks();
                        if (slotIdx >= 0 && slotIdx < 5 && now2 - s_lastNI[slotIdx] > 1000) {
                            s_lastNI[slotIdx] = now2;
                            char b[400];
                            const char* nm = EntityName::Get((BYTE*)CharactersClient + iVar9);
                            float* M = (float*)&CameraMatrix;
                        }
                    }
                    // ── Camera_ProjectWorldToScreen escribe un int: se usa un int local para la
                    // proyección (en el decomp local_70 era float y se leía como float→int).
                    int nameProjY = 0;
                    Camera_ProjectWorldToScreen(posBuf, &local_6c, &nameProjY);
                    {
                        static DWORD s_lastNO[5] = {0};
                        int slotIdx2 = iVar9 / CHARACTER_STRIDE;
                        DWORD now3 = Platform::GetTimer().Ticks();
                        if (slotIdx2 >= 0 && slotIdx2 < 5 && now3 - s_lastNO[slotIdx2] > 1000) {
                            s_lastNO[slotIdx2] = now3;
                        }
                    }
                    bVar2 = ((byte*)CharactersClient)[iVar9 + EntityOffset(0x1c0)];
                    // Color by class/flags
                    if      (bVar2 & 1)    { SetBackgroundTextColor = 0x8000ffff; m_dwTextColor = 0xff000000; }
                    else if (bVar2 & 0x12) { SetBackgroundTextColor = 0x80ffff00; m_dwTextColor = 0xff000000; }
                    else if (bVar2 & 4)    { SetBackgroundTextColor = 0x80ffffff; m_dwTextColor = 0xff000000; }
                    else if (bVar2 & 8)    { SetBackgroundTextColor = 0x80ff0000; m_dwTextColor = 0xff000000; }
                    else                   { SetBackgroundTextColor = 0x80000000; m_dwTextColor = 0xffffc8b4; }
                    // Name (top, bold font) — IDA L194-198: sprintf(String, "%s", entity+449)
                    gFont.SelectFont((HDC)(uintptr_t)gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_BOLD));
                    {
                        const char* charName = EntityName::Get((BYTE*)CharactersClient + iVar9);
                        crt_sprintf(aCStack_50, CharSelectNameFormat, charName);
                    }
                    iVar4 = Platform::TextLength(aCStack_50);
                    gFont.MeasureText((HDC)(uintptr_t)gFont.GetTextDC(), aCStack_50, iVar4, &tStack_68);
                    // MeasureText mide en píxeles de la ventana y nameProjY está en la grilla
                    // de 640: el alto se pasa a la grilla igual que el ancho. Sin esto el
                    // nombre quedaba tantos píxeles más arriba como escala la resolución.
                    const int nameHeight = (int)(((uint)tStack_68.cy * 0x280) / gWindow.GetWidth());
                    UI_RenderText(local_6c - (uint)((tStack_68.cx / 2) * 0x280) / gWindow.GetWidth(),
                                 (nameProjY - nameHeight) + -3,
                                 aCStack_50, (LPSIZE)0x0, '\0', 3);
                    // Class name + level (bottom, normal font) — IDA L202-209:
                    //   sprintf(String, "%s %d",
                    //           ClassNameTable + 300 * ((klass & 7) + 4 * (klass >> 3)),
                    //           level)
                    // klass byte at entity+0x1bc (444): DW=0, DK=1, ELF=2, MG=3, SM=8, BK=9, ME=10
                    SetBackgroundTextColor = 0x80000000; m_dwTextColor = 0xffffffff;
                    gFont.SelectFont((HDC)(uintptr_t)gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_NORMAL));
                    {
                        BYTE klass = ((BYTE*)CharactersClient)[iVar9 + EntityOffset(0x1bc)];
                        WORD lvl   = *(WORD*)((BYTE*)CharactersClient + iVar9 + EntityOffset(0x1be));
                        int  cidx  = (klass & 7) + 4 * (klass >> 3);
                        // 0.97k tiene DW/DK/ELF/MG y evolved SM/BK/ME (no DL).
                        static const char* kClassNames[16] = {
                            /* 0 */ "Dark Wizard",
                            /* 1 */ "Dark Knight",
                            /* 2 */ "Fairy Elf",
                            /* 3 */ "Magic Gladiator",
                            /* 4 */ "Soul Master",
                            /* 5 */ "Blade Knight",
                            /* 6 */ "Muse Elf",
                            /* 7 */ "",
                            /* 8.. */ "", "", "", "", "", "", "", ""
                        };
                        const char* cn = kClassNames[cidx & 0xF];
                        crt_sprintf(aCStack_50, Fmt_NameSpLevel, cn, (int)lvl);
                    }
                    iVar4 = Platform::TextLength(aCStack_50);
                    gFont.MeasureText((HDC)(uintptr_t)gFont.GetTextDC(), aCStack_50, iVar4, &tStack_68);
                    UI_RenderText(local_6c - (uint)((tStack_68.cx / 2) * 0x280) / gWindow.GetWidth(),
                                 nameProjY, aCStack_50, (LPSIZE)0x0, '\0', 0);
                    pcVar5 = (char*)CharactersClient;
                }
                iVar9 += CHARACTER_STRIDE;
            } while (iVar9 < 5 * CHARACTER_STRIDE);
        }

        // ── Warning text ──────────────────────────────────────────────────────
        if (CharSelectWarningFlag != '\0') {
            SetBackgroundTextColor = 0x80ffff00; m_dwTextColor = 0xff000000;
            gFont.SelectFont((HDC)(uintptr_t)gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_NORMAL));
            iVar9 = Platform::TextLength((LPCSTR)MsgAccountBlocked);
            gFont.MeasureText((HDC)(uintptr_t)gFont.GetTextDC(), (LPCSTR)MsgAccountBlocked, iVar9, &tStack_68);
            UI_RenderText(0x140 - ((uint)(tStack_68.cx * 0x280) / gWindow.GetWidth() >> 1), 0x14a,
                         (LPCSTR)MsgAccountBlocked, (LPSIZE)0x0, '\0', 0);
            iVar9 = Platform::TextLength((LPCSTR)MsgContactOperator);
            gFont.MeasureText((HDC)(uintptr_t)gFont.GetTextDC(), (LPCSTR)MsgContactOperator, iVar9, &tStack_68);
            UI_RenderText(0x140 - ((uint)(tStack_68.cx * 0x280) / gWindow.GetWidth() >> 1), 0x15c,
                         (LPCSTR)MsgContactOperator, (LPSIZE)0x0, '\0', 0);
        }

        // ── Server info text (bottom right, blue) ─────────────────────────────
        SetBackgroundTextColor = 0x80000000; m_dwTextColor = 0xff67bfdf;
        gFont.SelectFont((HDC)(uintptr_t)gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_NORMAL));
        iVar9 = Platform::TextLength((LPCSTR)&ServerInfoLine1);
        gFont.MeasureText((HDC)(uintptr_t)gFont.GetTextDC(), (LPCSTR)&ServerInfoLine1, iVar9, &tStack_68);
        UI_RenderText(0x1b8 - ((uint)(tStack_68.cx * 0x280) / gWindow.GetWidth() >> 1), 0x186,
                     (LPCSTR)&ServerInfoLine1, (LPSIZE)0x0, '\0', 0);
        iVar9 = Platform::TextLength((LPCSTR)&ServerInfoLine2);
        gFont.MeasureText((HDC)(uintptr_t)gFont.GetTextDC(), (LPCSTR)&ServerInfoLine2, iVar9, &tStack_68);
        UI_RenderText(0x1b8 - ((uint)(tStack_68.cx * 0x280) / gWindow.GetWidth() >> 1), 0x19a,
                     (LPCSTR)&ServerInfoLine2, (LPSIZE)0x0, '\0', 0);
        iVar9 = Platform::TextLength((LPCSTR)&ServerInfoLine3);
        gFont.MeasureText((HDC)(uintptr_t)gFont.GetTextDC(), (LPCSTR)&ServerInfoLine3, iVar9, &tStack_68);
        UI_RenderText(0x1b8 - ((uint)(tStack_68.cx * 0x280) / gWindow.GetWidth() >> 1), 0x1ae,
                     (LPCSTR)&ServerInfoLine3, (LPSIZE)0x0, '\0', 0);

        GL_End2D();
        GL_PopMatrixAll();

        // ── Create character panel (states 0x1b..0x1c) ────────────────────────
        if ((0x1a < LoginSubState) && (LoginSubState < 0x1d)) {
            GL_BeginViewport(0, 0, 0x280, 0x1e0);
            GL_Begin2D();
            GL_SetBlendSrcOver('\x01');
            Gfx::Color3f(1.0f, 1.0f, 1.0f);

            iVar9 = AnimatedDialogY;
            uVar8 = 2;
            iVar4 = 5;
            pcVar5 = (char*)CharactersClient;
            do {
                if ((*pcVar5 != '\0') && (0xdb < *(ushort *)(pcVar5 + EntityOffset(0x1be))))
                    uVar8 = 3;
                pcVar5 += CHARACTER_STRIDE;
            } while (--iVar4 != 0);

            local_6c = AnimatedDialogY;
            GL_DrawTexture(0x16, 214.0f, (float)AnimatedDialogY, 213.0f, 256.0f, 0.0f, 0.0f, 0.83203125f, 1.0f, '\x01', '\x01');
            local_6c = iVar9 + 0x100;
            GL_DrawTexture(0x17, 214.0f, (float)local_6c, 213.0f, 119.0f, 0.0f, 0.0f, 0.83203125f, 0.9296875f, '\x01', '\x01');

            fVar1 = (float)(iVar9 + 0xc4);
            local_70 = fVar1;
            // Arrow up (stat increment): tex 0x1a or 0x1b depending on hover
            if ((((0x16a < MouseX) && (MouseX < 0x17f)) && ((int)fVar1 <= MouseY)) &&
                ((MouseY < iVar9 + 0xd7) && (MouseLButton != '\0')))
            {
                GL_DrawTexture(0x1a, 363.0f, (float)(int)fVar1, 20.0f, 19.0f, 0.0f, 0.0f, 0.625f, 0.59375f, '\x01', '\x01');
            }
            if ((char)CharSelPageSlot == '\0') {
                // 0x3f4ccccd son los bits de 0.8f (pasado como int sería 1062836429.0f).
                Gfx::Color4f(0.0f, 0.0f, 0.0f, 0.8f);
                GL_DrawRect(364.0f, (float)(int)local_70, 20.0f, 19.0f);
                Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
            }
            local_70 = fVar1;
            if (((0x17f < MouseX) && (MouseX < 0x194)) &&
                (((int)fVar1 <= MouseY) && ((MouseY < iVar9 + 0xd7) && (MouseLButton != '\0'))))
            {
                GL_DrawTexture(0x1b, 384.0f, (float)(int)fVar1, 20.0f, 19.0f, 0.0f, 0.0f, 0.625f, 0.59375f, '\x01', '\x01');
            }
            if (uVar8 <= (CharSelPageSlot & 0xff)) {
                // IDA RenderColor(384, dialogY+196, ...): el overlay de "flecha derecha
                // bloqueada" usa la misma Y que la izquierda.
                Gfx::Color4f(0.0f, 0.0f, 0.0f, 0.8f);
                GL_DrawRect(384.0f, (float)(int)local_70, 20.0f, 19.0f);
                Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
            }

            GL_SetBlendSrcOver('\x01');
            fVar1 = (float)(iVar9 + 0xd7);
            // Arrow down (stat decrement): tex 0x1c or 0x1d
            if ((((0x16a < MouseX) && (MouseX < 0x17f)) && ((int)fVar1 <= MouseY)) &&
                ((MouseY < iVar9 + 0xe9) && (MouseLButton != '\0')))
            {
                local_70 = fVar1;
                GL_DrawTexture(0x1c, 363.0f, (float)(int)fVar1, 20.0f, 18.0f, 0.0f, 0.0f, 0.625f, 0.5625f, '\x01', '\x01');
            }
            if (((0x17f < MouseX) && (MouseX < 0x194)) &&
                (((int)fVar1 <= MouseY) && ((MouseY < iVar9 + 0xe9) && (MouseLButton != '\0'))))
            {
                local_70 = fVar1;
                GL_DrawTexture(0x1d, 384.0f, (float)(int)fVar1, 20.0f, 18.0f, 0.0f, 0.0f, 0.625f, 0.5625f, '\x01', '\x01');
            }

            // OK button (tex 0x18/0x19)
            fVar1 = (float)(iVar9 + 0x15d);
            if ((((0xea < MouseX) && (MouseX < 0x133)) && ((int)fVar1 <= MouseY)) &&
                (MouseY < iVar9 + 0x172))
            {
                local_70 = fVar1;
                GL_DrawTexture(0x18, 235.0f, (float)(int)fVar1, 72.0f, 21.0f, 0.0f, 0.0f, 0.5625f, 0.65625f, '\x01', '\x01');
            }
            local_70 = fVar1;
            if (((0x14e < MouseX) && (MouseX < 0x197)) &&
                (((int)fVar1 <= MouseY) && (MouseY < iVar9 + 0x172)))
            {
                GL_DrawTexture(0x19, 335.0f, (float)(int)fVar1, 72.0f, 21.0f, 0.0f, 0.0f, 0.5625f, 0.65625f, '\x01', '\x01');
            }

            gFont.SelectFont((HDC)(uintptr_t)gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_NORMAL));
            LegacyInputTextWidth = 0x49;
            // IDA: `if (dword_5616B0 >= 0)`. SelectedCharConfirm es DWORD (unsigned): comparar
            // con signo, `-1 < SelectedCharConfirm` sería siempre falso.
            if ((int)SelectedCharConfirm >= 0)
                UI_RenderInputField(0x11d, iVar9 + 0xb4, 0);
            UI_RenderText(0x11d, iVar9 + 200, ClassNameTable + (CharSelPageSlot & 0xff) * 300, (LPSIZE)0x0, '\0', 0);

            GL_End2D();
            GL_PopMatrixAll();

            // Character preview sub-render
            if (-1 < iVar9) {
                RenderSubModeFlag = 0;
                fVar11 = (float10)sinl((long double)WorldTime * (long double)ZBobFreq);
                CameraFOVStorage = 0x41200000;   // CameraFOV = 10.0
                LegacyCameraAngle0 = 0; LegacyCameraAngle1 = 0; LegacyCameraAngle2 = 0;   // CameraAngle = {0,0,0}
                fVar11 = fVar11 * (float10)0.2f + (float10)1.0f;
                CharSelColorR = (float)fVar11;
                CharSelColorG = (float)(fVar11 * (float10)0.8f);
                CharSelColorB = (float)(fVar11 * (float10)HalfScale);
                Matrix_BuildFromEuler((float *)&LegacyCameraAngle0, afStack_30);   // AngleMatrix(CameraAngle, matrix)
                // La entrada in1={-8,-800,79} y la salida de VectorIRotate van en arrays
                // contiguos y la salida se lee reinterpretando los bits float (IDA-fiel).
                {
                    float camIn[3]  = { -8.0f, -800.0f, 79.0f };   // in1
                    float camOut[3];                                // VectorIRotate out
                    Vector_InverseRotate(camIn, afStack_30, camOut);        // VectorIRotate(in1, matrix, out)
                    CameraPositionX = camOut[0] + CharSelCamOffsetX;      // CameraPosition[0]
                    LegacyCameraAngle0 = 0xc2b40000;                      // CameraAngle[0] = -90.0
                    CameraPositionY = camOut[1] + CharSelCamOffsetY;      // CameraPosition[1]
                    CameraPositionZ = camOut[2] + CharSelCamOffsetZ;      // CameraPosition[2]
                }
                GL_BeginViewport(0x11d, iVar9 + 0x5a, 0x4a, 0x4f);
                // _DAT_07abf0?? (hoy CharSelCamOffset*) están tipados `float`: se asignan los valores (5.0f / 1.0f),
                // no los bit-patterns 0x40a00000 / 0x3f800000.
                // Escala y ángulos del preview preparados en el paso lógico.
                CharSelColorR = 0.8f; CharSelColorG = 0.8f; CharSelColorB = 0.8f;
                RenderCharacter((undefined4 *)&CharSelPreviewEntity, (undefined4 *)&CharSelPreviewEntity, (undefined4 *)0x0);
                GL_PopMatrixAll();
                RenderSubModeFlag = 1;
            }
        }

        // ── Bottom panels / buttons ───────────────────────────────────────────
        GL_BeginViewport(0, 0, 0x280, 0x1e0);
        // Reset entity[0] world pos
        Hero = (char*)CharactersClient;
        pcVar5 = (char*)CharactersClient;
        pcVar5[0x10] = '\0'; pcVar5[0x11] = '\0'; pcVar5[0x12] = '\0'; pcVar5[0x13] = '\0';
        pcVar5[0x14] = '\0'; pcVar5[0x15] = '\0'; pcVar5[0x16] = '\0'; pcVar5[0x17] = '\0';
        GL_Begin2D();

        if (SelectedCharConfirm == -1) {
            GL_SetBlendSrcOver('\x01');
            // Check if any slot is empty
            bVar10 = false;
            iVar9 = 5;
            pcVar5 = (char*)CharactersClient;
            do {
                if (*pcVar5 == '\0') bVar10 = true;
                pcVar5 += CHARACTER_STRIDE;
            } while (--iVar9 != 0);

            // Create button brightness
            // Los uVar* del decomp eran uint con bit-patterns (0x3f800000 = 1.0f,
            // 0x3f000000 = 0.5f); glColor3f espera floats: se usan literales float.
            float fR, fG, fB;
            if (bVar10) { fR = fG = fB = 1.0f; }
            else         { fR = fG = fB = 0.5f; }
            Gfx::Color3f(fR, fG, fB);

            iVar9 = AnimatedDialogY;
            local_6c = AnimatedDialogY;
            GL_DrawTexture(0x10, 221.0f, (float)AnimatedDialogY, 199.0f, 109.0f, 0.0f, 0.0f, 0.77734375f, 0.8515625f, '\x01', '\x01');
            local_70 = (float)(iVar9 + 0x4b);
            // Como el original, el hover-text "NEW CHARACTER" (sprite 0x11) sólo se muestra
            // si queda algún slot libre (`bVar10`, el mismo gate del botón base 0x10).
            if (bVar10 && ((0x11d < MouseX) && (MouseX < 0x164)) &&
                (((int)local_70 <= MouseY) && (MouseY < iVar9 + 100)))
            {
                GL_DrawTexture(0x11, 286.0f, (float)(int)local_70, 70.0f, 25.0f, 0.0f, 0.0f, 0.546875f, 0.78125f, '\x01', '\x01');
            }

            bVar10 = (SelectedHero == -1);
            // Delete char button brightness (literales float, igual que arriba)
            if (bVar10) { fR = fG = fB = 0.5f; }
            else         { fR = fG = fB = 1.0f; }
            Gfx::Color3f(fR, fG, fB);

            // Left/right navigation arrows
            // DESVIACION (Fase 4, pantalla ancha): los brazos DELETE y OK se pegan
            // al marco, que va en los bordes de la ventana (s unidades de más).
            const int s = gWindow.GetRightShift();
            fVar1 = AnimatedCameraX;
            local_70 = AnimatedCameraX;
            GL_DrawTexture(0x12, (float)((int)AnimatedCameraX - s), 116.0f, 205.0f, 88.0f, 0.0f, 0.0f, 0.80078125f, 0.6875f, '\x01', '\x01');
            local_70 = (float)((int)fVar1 + 0x80 - s);
            if ((((!bVar10) && ((int)local_70 <= (int)MouseX)) && ((int)MouseX < (int)fVar1 + 0xc6 - s)) &&
                ((0x93 < MouseY) && (MouseY < 0xa7)))
            {
                GL_DrawTexture(0x13, (float)(int)local_70, 148.0f, 70.0f, 19.0f, 0.0f, 0.0f, 0.546875f, 0.59375f, '\x01', '\x01');
            }

            iVar9 = -(int)AnimatedCameraX;
            local_70 = (float)(iVar9 + 0x1b2 + s);
            GL_DrawTexture(0x14, (float)(int)local_70, 116.0f, 205.0f, 88.0f, 0.0f, 0.0f, 0.80078125f, 0.6875f, '\x01', '\x01');
            local_70 = (float)(iVar9 + 0x1b9 + s);
            if (((!bVar10) && ((int)local_70 <= (int)MouseX)) &&
                (((int)MouseX < iVar9 + 0x1ff + s) && ((0x93 < MouseY) && (MouseY < 0xa7))))
            {
                GL_DrawTexture(0x15, (float)(int)local_70, 148.0f, 70.0f, 19.0f, 0.0f, 0.0f, 0.546875f, 0.59375f, '\x01', '\x01');
            }
        }

        // ── Final subsystems ──────────────────────────────────────────────────
        CharSelect_UpdateInput();   // CharSelect_UpdateInput
        RenderErrorMessage();   // Chat_Render
        Scene_MapTick();   // UI_Render
        UI_RenderNotices();   // StatusBar_Render
        if ((g_bUseChatListBox == 1) || (SceneFlag != 5))
            UI_RenderChatLogOverlay();   // Mouse_Render
        UI_UpdateFpsCounter();
        RenderHelpWindow();
        Cursor_Render();
        RenderInfomation3D();
        GL_End2D();
        uVar13 = GL_PopMatrixAll();
        return ((uint)uVar13 & 0xFFFFFF00u) | 1u;
    }
    return (uint)uVar6 << 8;
}

// Scene_CharSelect_Nav.cpp
//
// Char-select slot navigation helpers:
//   CSQuest_FindQuestContext (IDA: FUN_004011D0)
//   CSQuest_CheckActCondition (IDA: FUN_00401650)
//   CSQuest_ShowDialogText (IDA: FUN_004017E0)
//   CSQuest_clearQuest (slot-list navigation forward)
//   CSQuest_ClickDialogAnswers (slot-list navigation back)
//   ... and related slot scroll/select helpers.
//
// Manejan el scroll del panel de char-select / lista de clases y la elección de slot.


extern "C" float __cdecl CalcDurabilityPercent(BYTE dur, BYTE maxDur, int Level, int option);
extern "C" void __cdecl PlusSpecial(unsigned short *Value, int Special, const ITEM* Item);
// -- Declaraciones de funciones que viven en otros modulos --------------
// Migrar a functions.h mas adelante.
int __cdecl LevelConvert(BYTE Level);
int __cdecl Net_Disconnect(void* ctx);



extern "C" void DbgLogPublic(const char* msg);
extern void __cdecl operator_delete(void* ptr);

#ifndef __OFSUB__
#define __OFSUB__(x,y)       (0)
#endif

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif

// IDA Hex-Rays intrinsic shims.
#ifndef LODWORD
#define LODWORD(x)           (*((DWORD*)&(x)))
#define HIDWORD(x)           (*(((DWORD*)&(x))+1))
#define SLOBYTE(x)           (*((char*)&(x)))
#define SHIBYTE(x)           (*(((char*)&(x))+1))
#define SLOWORD(x)           (*((short*)&(x)))
#define SLODWORD(x)          (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x)            (*((unsigned char*)&(x)))
#define HIBYTE(x)            (*(((unsigned char*)&(x))+1))
#define LOWORD(x)            (*((unsigned short*)&(x)))
#define HIWORD(x)            (*(((unsigned short*)&(x))+1))
#endif

// ── Char-select slot navigation helpers ────────────────────────────────────────

// CSQuest::FindQuestContext @ 0x004011D0 (IDA: FUN_004011D0).
short __fastcall CSQuest_FindQuestContext(void *pThis, short *param_1, int param_2)
{
    BYTE* quest = static_cast<BYTE*>(pThis);
    int iVar1 = 0;
    char *pcVar2 = reinterpret_cast<char*>(param_1) + *(quest + 4) + 0x2c;
    if (0 < *param_1) {
        do {
            if (*pcVar2 != '\0') {
                return param_1[param_2 + iVar1 * 9 + 0x18];
            }
            iVar1++;
            pcVar2 += 0x12;
        } while (iVar1 < *param_1);
    }
    *(char *)(quest + 0x1c87a) = *(char *)(quest + 0x1c87a) - 1;
    CSQuest_CheckQuestState(pThis, -1);
    return *(short *)(quest + 0x1c880);
}

// CSQuest::getQuestState @ 0x004016E0 (IDA: FUN_004016E0).
void __fastcall CSQuest_GetQuestState(void *pThis, int param_1)
{
    BYTE* quest = static_cast<BYTE*>(pThis);
    uint uVar2;
    if (param_1 == -1) {
        uVar2 = 0;
    } else {
        uVar2 = (uint)(*(quest + 0x1c87a) >> 2);
    }
    int iVar3 = *(quest + 0x1c87a) - (int)uVar2;
    BYTE bVar1;
    if (iVar3 == 0) {
        bVar1 = *(quest + uVar2 + 0x1c848);
    } else {
        bVar1 = *(quest + uVar2 + 0x1c848) >> (((BYTE)iVar3 & 0xf) << 1);
    }
    if (param_1 == -1) {
        *(quest + 0x1c882) = bVar1 & 3;
    }
}

// CSQuest::CheckActCondition @ 0x00401650 (IDA: FUN_00401650).
uint __fastcall CSQuest_CheckActCondition(void *pThis, short *param_1)
{
    BYTE* quest = static_cast<BYTE*>(pThis);
    BYTE* record = reinterpret_cast<BYTE*>(param_1);
    uint legacyResult = 0;
    int iVar3 = 0;
    if (0 < *param_1) {
        BYTE *pbVar4 = record + 0x28;
        do {
            // IDA 0x401669/0x401678: se cancela la base; EAX contiene un índice.
            legacyResult = static_cast<uint>(pbVar4 - record - 0x28) + *(quest + 4);
            if ((*(pbVar4 + 4 + *(quest + 4)) == 1) &&
                ((legacyResult = static_cast<uint>(pbVar4[-1] - 1)), legacyResult == 0)) {
                int iVar2 = CSQuest_FindQuestItemsInInven(
                    (uint)pbVar4[1] + (uint)*pbVar4 * 0x20,
                    (uint)pbVar4[2], 0xffffffff);
                if (iVar2 != 0) {
                    short sVar1 = CSQuest_FindQuestContext(pThis, param_1, 1);
                    *(short *)(quest + 0x1c880) = sVar1;
                    // Se conservan los bits del retorno legado; el llamador sólo lee AL.
                    return static_cast<uint>(reinterpret_cast<uintptr_t>(pThis)) & 0xffffff00u;
                }
                legacyResult = 0;
            }
            iVar3++;
            pbVar4 += 0x12;
        } while (iVar3 < *param_1);
    }
    return (legacyResult & 0xffffff00u) | 1u;
}

// CSQuest::CheckQuestState @ 0x00401730 (IDA: FUN_00401730).
void __fastcall CSQuest_CheckQuestState(void *pThis, char param_1)
{
    BYTE* quest = static_cast<BYTE*>(pThis);
    short *psVar1 = reinterpret_cast<short*>(quest + (uint)*(quest + 0x1c87a) * 0x248 + 8);
    if (param_1 == -1) {
        CSQuest_GetQuestState(pThis, -1);
    } else {
        *(char *)(quest + 0x1c882) = param_1;
    }
    char cVar2 = *(char *)(quest + 0x1c882);
    if (cVar2 == '\x01') {
        uint uVar5 = CSQuest_CheckActCondition(pThis, psVar1);
        if ((char)uVar5 != '\0') {
            short sVar3 = CSQuest_FindQuestContext(pThis, psVar1, 2);
            *(short *)(quest + 0x1c880) = sVar3;
            *(quest + 0x1c882) = 1;
        }
    } else if (cVar2 == '\x02') {
        short sVar3 = CSQuest_FindQuestContext(pThis, psVar1, 3);
        *(short *)(quest + 0x1c880) = sVar3;
    } else if (cVar2 == '\x03') {
        uint uVar4 = CSQuest_CheckRequestCondition(pThis, psVar1, '\0');
        if ((char)uVar4 != '\0') {
            short sVar3 = CSQuest_FindQuestContext(pThis, psVar1, 0);
            *(short *)(quest + 0x1c880) = sVar3;
        }
    }
}

// CSQuest::CheckRequestCondition @ 0x00401230 (IDA: FUN_00401230).
uint __fastcall CSQuest_CheckRequestCondition(void *pThis, short *param_1, char param_2)
{
    BYTE* quest = static_cast<BYTE*>(pThis);
    BYTE* record = reinterpret_cast<BYTE*>(param_1);
    int iVar8 = 0;
    int local_8 = 0;
    if (0 < *param_1) {
        int local_10 = 0;
        char *local_c = reinterpret_cast<char*>(record + 0x2b);
        do {
            if ((uint)*(record + *(quest + 4) + local_10 + 0x2c) ==
                *(quest + 5) + 1) {
                iVar8 = 0;
                char cVar1 = *local_c;
                if (0 < param_1[1]) {
                    short *puVar12 = (short *)(param_1 + 0xa6);
                    do {
                        if ((*(reinterpret_cast<char*>(puVar12) - 3) == cVar1) ||
                            (*(reinterpret_cast<char*>(puVar12) - 3) == -1)) {
                            ushort uVar3 = *(ushort *)((BYTE *)CharacterAttributePtr + 0xe);
                            if (*puVar12 != 0 && uVar3 < *puVar12) {
                                *(short *)(quest + 0x1c880) = param_1[iVar8 * 8 + 0xaa];
                                *(quest + 0x1c882) = 5;
                                return static_cast<uint>(reinterpret_cast<uintptr_t>(pThis)) & 0xffffff00u;
                            }
                            if (puVar12[1] != 0 && puVar12[1] < uVar3) {
                                short sVar4 = param_1[iVar8 * 8 + 0xaa];
                                *(quest + 0x1c882) = 5;
                                *(short *)(quest + 0x1c880) = sVar4;
                                return static_cast<uint>(reinterpret_cast<uintptr_t>(pThis)) & 0xffffff00u;
                            }
                            if (*(int *)(puVar12 + 2) != 0) {
                                if (param_2 == '\0') {
                                    *(int *)(quest + 0x1c884) = *(int *)(puVar12 + 2);
                                } else {
                                    int iVar5 = ((int *)CharacterMachinePtr)[0x152];
                                    int iVar6 = *(int *)(puVar12 + 2);
                                    *(int *)(quest + 0x1c884) = iVar6;
                                    if (iVar5 < iVar6) {
                                        short sVar4 = param_1[iVar8 * 8 + 0xaa];
                                        *(quest + 0x1c882) = 5;
                                        *(short *)(quest + 0x1c880) = sVar4;
                                        return static_cast<uint>(reinterpret_cast<uintptr_t>(pThis)) & 0xffffff00u;
                                    }
                                }
                            }
                        }
                        iVar8++;
                        puVar12 += 8;
                    } while (iVar8 < param_1[1]);
                }
            }
            local_10 += 0x12;
            local_c += 0x12;
            local_8++;
        } while (local_8 < *param_1);
    }
    return (static_cast<uint>(iVar8) & 0xffffff00u) | 1u;
}


// ─────────────────────────────────────────────────────────────────────────────
// Math utilities
// ─────────────────────────────────────────────────────────────────────────────

// Math_Fmin @ 0x00512A10 — Math_Fmin(a, b) → min(a,b)
// Math_Fmin (IDA-activated)
double __cdecl Math_Fmin(float a1, float a2)
{
  if ( a1 <= (double)a2 )
  {
    return a1;
  }
  else
  {
    return a2;
  }
}


// Math_Fmax @ 0x00512A30 — Math_Fmax(a, b) → max(a,b)
// Math_Fmax (IDA-activated)
double __cdecl Math_Fmax(float a1, float a2)
{
  if ( a1 <= (double)a2 )
  {
    return a2;
  }
  else
  {
    return a1;
  }
}


// ─────────────────────────────────────────────────────────────────────────────
// Vec3 math helpers
// ─────────────────────────────────────────────────────────────────────────────

// Vec3_Multiply @ 0x004F9CB0 — Vec3_Multiply(a, b, out) — component-wise multiply
void __cdecl Vec3_Multiply(float *param_1, float *param_2, float *param_3)
{
    *param_3     = *param_1 * *param_2;
    param_3[1]   = param_1[1] * param_2[1];
    param_3[2]   = param_1[2] * param_2[2];
}

// Vec3_Cross @ 0x004F9D20 — Vec3_Cross(a, b, out) — standard cross product
void __cdecl Vec3_Cross(float *param_1, float *param_2, float *param_3)
{
    *param_3     = param_2[2] * param_1[1] - param_1[2] * param_2[1];
    param_3[1]   = param_1[2] * *param_2  - *param_1  * param_2[2];
    param_3[2]   = *param_1   * param_2[1] - *param_2  * param_1[1];
}

// ─────────────────────────────────────────────────────────────────────────────
// GuildMark helpers
// ─────────────────────────────────────────────────────────────────────────────

// ClearActionObject @ 0x004FA5A0 - ClearActionObject (NO es "GuildMark_ResetTarget",
// esa etiqueta era un mismap del port).  Deja los tres parametros de
// SetActionObject en -1 y el acumulador de velocidad en -1.0f, o sea desarma la
// animacion de derrumbe de la puerta del evento.  La llama MoveObject_Special
// (0x4FA5F0) cuando el contador llega a 0.
void ClearActionObject(void)
{
    ViewportHeightF = -1.0f;  // 0xbf800000 in IEEE 754
    ActionObjCollapseType  = 0xffffffff;
    ActionObjWorldId  = 0xffffffff;
    ActionObjFrameCount  = 0xffffffff;
}

// ─────────────────────────────────────────────────────────────────────────────
// Entity / Character helpers
// ─────────────────────────────────────────────────────────────────────────────

// SetPlayerTeleport @ 0x00444B30 - SetPlayerTeleport (nombre confirmado contra el
// source de MU 5.2, ZzzCharacter.cpp:1243; alli toma CHARACTER* y usa &c->Object,
// que en el 0.97k es el mismo puntero).
// Anima el casteo de teleport: jugador (tipo 0x186 = MODEL_PLAYER) -> accion 0x57
// (PLAYER_SKILL_TELEPORT), cualquier otra entidad -> 5 (MONSTER01_SHOCK).
// Su unico caller en el binario es Attack (0x0049CBF0), en las colas de los
// skills 6 (teleport propio) y 15 (recall de party).
// El nombre viejo ("Entity_SetIdleAction", "DK") era una suposicion del port.
void __cdecl SetPlayerTeleport(OBJECT* param_1)
{
    if (param_1->Type == 0x186) {
        SetAction(param_1, 0x57);
    } else {
        SetAction(param_1, 5);
    }
}

// IDA: FUN_0047E350 (0x0047E350)
// Calcula la experiencia que falta para el nivel siguiente y la guarda en
// el struct de datos del personaje, en el offset +0x34.
// Formula: (lvl+9)*lvl²*10, plus cubic correction term if lvl > 255.
void __fastcall CalculateNextExperince(void* machine)
{
    BYTE* param_1 = static_cast<BYTE*>(machine);
    uint uVar1 = (uint)*(ushort *)(param_1 + 0xe);
    int  iVar2 = (uVar1 + 9) * uVar1 * uVar1 * 10;
    *(int *)(param_1 + 0x34) = iVar2;
    if (uVar1 > 0xff) {
        *(uint *)(param_1 + 0x34) = iVar2 +
            (uVar1 - 0xf6) * (uVar1 - 0xff) * (uVar1 - 0xff) * 1000;
    }
}

// HotkeyBar_FindFreeSlot @ 0x0047E3A0 — HotkeyBar_FindFreeSlot
// Scans 12 hotkey bar slots (stride 0x44) starting at CharData+0x232.
// Returns slot index with low byte = 1 on success, or raw index (no flag) if full.
// HotkeyBar_FindFreeSlot (IDA-activated)
char __cdecl HotkeyBar_FindFreeSlot(char *_this)
{
  int v1; // eax
  BYTE *i; // ecx

  v1 = 0;
  for ( i = (BYTE *)(_this + 562); *i; i += 68 )
  {
    if ( ++v1 >= 12 )
    {
      return 0;
    }
  }
  return 1;
}


// Character_FindByKey_WithClear @ 0x0045ACC0 — Character_FindByKey_WithClear
// Scans entity array (stride 0x394, 400 entries) for an entity whose
// la clave (short en +0x1dc) coincide con param_1. Limpia el byte +0x2e8 de cada
// entidad durante el escaneo. Devuelve el índice coincidente, o 400 si no lo encontró.
// Character_FindByKey_WithClear (IDA-activated)
int __cdecl Character_FindByKey_WithClear(int a1)
{
  int v1; // esi
  int result; // eax
  int i; // ecx

  v1 = 0;
  result = 400;
  for ( i = 0; i < 400 * CHARACTER_STRIDE; i += CHARACTER_STRIDE )
  {
    if ( *(BYTE *)(i + CharactersClient) )
    {
      if ( *(short *)(i + CharactersClient + EntityOffset(476)) == a1 )
      {
        result = v1;
      }
    }
    *(BYTE *)(i + CharactersClient + EntityOffset(744)) = 0;
    ++v1;
  }
  return result;
}


// Characters_SetActionAll @ 0x0045AD10 — Characters_SetActionAll
// Setea la acción dada en todas las entidades vivas de tipo DK (0x186).
// Resetea el Angle a (0, 0, 180°) antes de aplicar la acción.
// Characters_SetActionAll (IDA-activated)
void __cdecl Characters_SetActionAll(int Action)
{
  int i; // esi
  uintptr_t v2; // eax
  uintptr_t v3; // [esp-8h] [ebp-14h]

  for ( i = 0; i < 400 * CHARACTER_STRIDE; i += CHARACTER_STRIDE )
  {
    v2 = i + CharactersClient;
    if ( *(BYTE *)(i + CharactersClient) )
    {
      if ( *(WORD *)(v2 + 2) == 390 )
      {
        v3 = i + CharactersClient;
        *(DWORD *)(v2 + 28) = 0;
        *(DWORD *)(v2 + 32) = 0;
        *(DWORD *)(v2 + 36) = 1127481344;
        SetAction(AsObject(v3), Action);
      }
    }
  }
}


// Characters_FreeAllBMDBuffers @ 0x0045AD60 — Characters_FreeAllBMDBuffers
// Libera los buffers de heap de BMD por entidad (puntero en entity+0x114) de todo el array,
// y después libera el buffer BMD extra compartido (CharExtraBmdBuffer).
// Characters_FreeAllBMDBuffers (IDA-activated)
void Characters_FreeAllBMDBuffers()
{
  int i; // edi
  LPVOID *v1; // esi

  for ( i = 0; i < 400 * CHARACTER_STRIDE; i += CHARACTER_STRIDE )
  {
    v1 = (LPVOID *)(i + CharactersClient + EntityOffset(276));
    if ( *v1 )
    {
      delete__(*v1);
      *v1 = 0;
    }
  }
  if ( CharExtraBmdBuffer )
  {
    delete__(CharExtraBmdBuffer);
    CharExtraBmdBuffer = 0;
  }
}


// Character_UpdateEquipSlotAnimations @ 0x0045C720 — Character_UpdateEquipSlotAnimations
// Para personajes de tipo DK: valida el estado de animación y actualiza los cinco
// equipment-slot model indices, selecting the correct animated variant based
// on Class (bits 0-2 = clase, bits 3+ = segunda clase).
void __cdecl Character_UpdateEquipSlotAnimations(CHARACTER* param_1)
{
    if (AsCharacter(param_1)->Object.Type != 0x186) return;

    BYTE v1 = AsCharacter(param_1)->Object.CurrentAction;
    bool v2 = true;
    if (v1 >= 0x85u && v1 <= 0x8Cu) {
        v2 = false;
    }
    if ((v1 < 0x22u || v1 > 0x5Bu) && v2) {
        SetPlayerStop(AsCharacter(param_1));
    }

    int v3 = AsCharacter(param_1)->Class & 7;
    int v4 = AsCharacter(param_1)->Class >> 3;
    if (AsCharacter(param_1)->BodyPart[1].Type == v3 + 912) {
        AsCharacter(param_1)->BodyPart[1].Level = 0;
        *(WORD *)&AsCharacter(param_1)->BodyPart[1].Type = (WORD)(v3 + 4 * v4 + 912);
        AsCharacter(param_1)->BodyPart[1].Option1 = 0;
    }
    if (AsCharacter(param_1)->BodyPart[3].Type == v3 + 919) {
        AsCharacter(param_1)->BodyPart[2].Level = 0;
        *(WORD *)&AsCharacter(param_1)->BodyPart[2].Type = (WORD)(v3 + 4 * v4 + 919);
        AsCharacter(param_1)->BodyPart[2].Option1 = 0;
    }
    if (AsCharacter(param_1)->BodyPart[4].Type == v3 + 926) {
        AsCharacter(param_1)->BodyPart[3].Level = 0;
        *(WORD *)&AsCharacter(param_1)->BodyPart[3].Type = (WORD)(v3 + 4 * v4 + 926);
        AsCharacter(param_1)->BodyPart[3].Option1 = 0;
    }
    if (AsCharacter(param_1)->BodyPart[5].Type == v3 + 933) {
        AsCharacter(param_1)->BodyPart[4].Level = 0;
        *(WORD *)&AsCharacter(param_1)->BodyPart[4].Type = (WORD)(v3 + 4 * v4 + 933);
        AsCharacter(param_1)->BodyPart[4].Option1 = 0;
    }
    if (AsCharacter(param_1)->Weapon[0].Type == v3 + 940) {
        AsCharacter(param_1)->BodyPart[5].Level = 0;
        *(WORD *)&AsCharacter(param_1)->BodyPart[5].Type = (WORD)(v3 + 4 * v4 + 940);
        AsCharacter(param_1)->BodyPart[5].Option1 = 0;
    }
    SetCharacterScale(AsCharacter(param_1));
}

// ─────────────────────────────────────────────────────────────────────────────
// Sound
// ─────────────────────────────────────────────────────────────────────────────

// Sound_PlayFootstep @ 0x00451A90 — Sound_PlayFootstep
// Plays a terrain-appropriate footstep sound.
//   World 2 (Devias): tile < 10 and != 3 → snd 10
//   World 0 or 3 (Lorencia/Noria): tile == 0 → snd 9
//   mapa con nado (Atlans) fuera de zona segura → snd 11
//   Default → snd 8
// Sound_PlayFootstep (IDA-activated)
char Sound_PlayFootstep()
{
  char result; // al

  result = *(BYTE *)&((OBJECT*)(uintptr_t)(Hero))->CurrentAction;
  if ( result != 30 && result != 31 )
  {
    if ( gMapManager.GetCurrentMap() == 2 )
    {
      if ( HeroTile != 3 && HeroTile < 10 )
      {
        return PlayBuffer(10, 0, 0);
      }
    }
    else if ( gMapManager.GetCurrentMap() && gMapManager.GetCurrentMap() != 3 )
    {
      if ( gMapManager.IsSwimmable(gMapManager.GetCurrentMap()) && !*(BYTE *)&((CHARACTER*)(uintptr_t)(Hero))->SafeZone )   // IDA: World == 7
      {
        return PlayBuffer(11, 0, 0);
      }
    }
    else if ( !HeroTile )
    {
      return PlayBuffer(9, 0, 0);
    }
    return PlayBuffer(8, 0, 0);
  }
  return result;
}


// ─────────────────────────────────────────────────────────────────────────────
// Network helpers
// ─────────────────────────────────────────────────────────────────────────────

// NetContext_ClearSendBuffer @ 0x0043DAF0 — NetContext_ClearSendBuffer
// Pone en cero la cola grande de paquetes de envío (0x96258 DWORDs = ~600 KB) y resetea
// los dos contadores de longitud en los offsets +0x4014 y +0x4018.
uintptr_t __fastcall NetContext_ClearSendBuffer(uintptr_t param_1)
{
    DWORD *puVar2 = (DWORD *)(param_1 + 0x401c);
    for (int i = 0x96258; i != 0; i--) *puVar2++ = 0;
    *(DWORD *)(param_1 + 0x4014) = 0;
    *(DWORD *)(param_1 + 0x4018) = 0;
    return param_1;
}

// CWsctlc_FDWriteSend @ 0x0043DDD0 — Net_FlushSendBuffer
// Manda la cola de salida pendiente vía send(); maneja WSAEWOULDBLOCK
// con elegancia (devuelve 1). Llama a CWsctlc_Close ante errores fatales de socket (devuelve 0).
// Devuelve 1 si tuvo éxito o si el bloqueo no es fatal.
// IDA: sub_43DDD0; 5.2: CWsctlc::FDWriteSend (0x0043DDD0)
int __fastcall CWsctlc_FDWriteSend(uintptr_t param_1)
{
    char* buffer = (char*)(param_1 + 0xc);
    int& pending = *(int*)(param_1 + 0x200c);
    while (pending > 0) {
        const int sent = send(*(SOCKET*)(param_1 + 8), buffer, pending, 0);
        if (sent == -1 && Platform::GetSocket().LastError() == Platform::SocketWouldBlock) return 1;
        if (sent <= 0) { CWsctlc_Close(param_1); return 0; }
        if (*(int*)(param_1 + 0x4014) != 0) Net_FlushQueue();
        pending -= sent;
        // Conserva sólo la cola no enviada, incluso si el siguiente send bloquea.
        if (pending > 0) memmove(buffer, buffer + sent, pending);
    }
    return 1;
}

// CWsctlc_nRecv @ 0x0043DE70 — Net_Recv
// Lee los datos entrantes del socket al buffer de recepción del contexto, y después despacha
// todos los paquetes completos vía CPacketQueue_PushPacket. Los paquetes parciales los maneja corriendo
// los bytes restantes al frente del buffer.
// Returns 0 on clean dispatch, 1 on no data / WSAEWOULDBLOCK, 3 on incomplete header.
// IDA: sub_43DE70; 5.2: CWsctlc::nRecv (0x0043DE70)
int __fastcall CWsctlc_nRecv(void *context)
{
    BYTE* param_1 = static_cast<BYTE*>(context);
    int iVar2 = Platform::GetSocket().Receive(*(SOCKET *)(param_1 + 8),
                     (char *)(*(int *)(param_1 + 0x4010) + 0x2010 + param_1),
                     0x2000 - *(int *)(param_1 + 0x4010), 0);
    if (iVar2 == 0) { DbgLogPublic("NET: Net_Recv recv=0 (peer closed)"); return 1; }
    if (iVar2 == -1) {
        int err = Platform::GetSocket().LastError();
        char dbg[96];
        Platform::TextFormat(dbg, "NET: Net_Recv recv=-1 WSA=%d", err);
        DbgLogPublic(dbg);
        return 1;
    }
    // Port del fix del cliente 0.97.32: conservar los bytes crudos del header
    // (antes del descifrado) para el log de diagnóstico, y el tamaño del buffer
    // antes de recibir.
    const int bufferedBefore = *(int *)(param_1 + 0x4010);
    BYTE rawHead[4] = { 0, 0, 0, 0 };
    // MuEmu: decrypt the fresh chunk in place (no-op for vanilla servers).
    // Esto tiene que pasar ANTES de que el parser de headers C1/C2/C3/C4 vea nada,
    // porque cada byte del cable — headers incluidos — viene encriptado.
    {
        BYTE *pNew = (BYTE*)(param_1 + 0x2010) + *(int *)(param_1 + 0x4010);
        const int rawCount = iVar2 < (int)sizeof(rawHead) ? iVar2 : (int)sizeof(rawHead);
        memcpy(rawHead, pNew, (size_t)rawCount);
        MuEmu::DecryptRecv(pNew, iVar2);
    }
    {
        BYTE *p = (BYTE*)(param_1 + 0x2010) + *(int *)(param_1 + 0x4010);
        int nShow = iVar2 > 24 ? 24 : iVar2;
        char hex[73] = "";
        char text[25] = "";
        int hex_len = 0;

        for (int i = 0; i < nShow; ++i) {
            hex_len += Platform::TextFormat(hex + hex_len, "%02X ", p[i]);
            text[i] = (p[i] >= 32 && p[i] <= 126) ? p[i] : '.';
        }

        text[nShow] = '\0';

        char dbg[256];
        Platform::TextFormat(dbg, "NET: recv socket=%d bytes=%d data=%s | %s",
            (int)*(SOCKET *)((param_1 + 8)), iVar2, hex, text);
        DbgLogPublic(dbg);
    }

    iVar2 = *(int *)(param_1 + 0x4010) + iVar2;
    *(int *)(param_1 + 0x4010) = iVar2;
    if (iVar2 < 3) return 3;

    int iOff = 0;
    while (true) {
        BYTE *pBase = (BYTE *)(param_1 + 0x2010);
        BYTE  hdr   = pBase[iOff];
        BYTE *pPkt  = pBase + iOff;
        uint  uLen;
        if ((hdr == 0xc1) || (hdr == 0xc3)) {
            uLen = pBase[iOff + 1];
        } else if ((hdr == 0xc2) || (hdr == 0xc4)) {
            uLen = (uint)pBase[iOff + 1] * 0x100 + pBase[iOff + 2];
        } else {
            // Después de MuEmu::DecryptRecv los bytes nuevos ya son texto plano,
            // así que cualquier cosa que no arranque con C1/C2/C3/C4 es un error real
            // de protocolo — se descarta el buffer y se sale.
            // (Port del fix del 0.97.32: el log incluye el conteo del buffer,
            // los bytes crudos del header y el estado de las claves MuEmu.)
            char dbg[192];
            Platform::TextFormat(dbg,
                "NET: Net_Recv UNKNOWN hdr=%02X off=%d buffered=%d raw=%02X %02X %02X %02X keys=%02X/%02X active=%d → discard",
                hdr, iOff, bufferedBefore, rawHead[0], rawHead[1], rawHead[2], rawHead[3],
                MuEmu::g_EncKey1, MuEmu::g_EncKeyAdd,
                MuEmu::IsActive() ? 1 : 0);
            DbgLogPublic(dbg);
            *(int *)(param_1 + 0x4010) = 0;
            return 0;
        }
        if (uLen == 0) return 0;
        if (*(int *)(param_1 + 0x4010) < (int)uLen) break;

        CPacketQueue_PushPacket(reinterpret_cast<uintptr_t>(param_1), pPkt, uLen);
        if (*(int *)(param_1 + 0x4014) != 0) Net_FlushQueue();
        iOff += uLen;
        int rem = *(int *)(param_1 + 0x4010) - uLen;
        *(int *)(param_1 + 0x4010) = rem;
        if (rem < 1) return 0;
    }

    if (iOff < 1) return 0;
    uint uRem = (uint)*(int *)(param_1 + 0x4010);
    if ((int)uRem < 1) return 0;

    // Corre los bytes restantes al frente del buffer
    BYTE *pDst = (BYTE *)(param_1 + 0x2010);
    BYTE *pSrc = pDst + iOff;
    for (uint i = uRem >> 2; i != 0; i--, pDst += 4, pSrc += 4)
        *(DWORD *)pDst = *(DWORD *)pSrc;
    for (uint i = uRem & 3; i != 0; i--)
        *pDst++ = *pSrc++;
    return 0;
}

// CWsctlc_GetReadMsg @ 0x0043E010 — NetContext_AllocSlot
// Scans 300 packet slots (stride 0x2008) looking for a free slot (flag==1).
// Si tiene éxito lo marca como usado (flag=0) y devuelve el puntero a su región de datos (+0x4024).
// Returns NULL if no free slot is available.
// IDA: CWsctlc::GetReadMsg (0x0043E010)
BYTE* __fastcall CWsctlc_GetReadMsg(uintptr_t param_1)
{
    int iVar1 = 0;
    int *piVar2 = (int *)(param_1 + 0x401c);
    do {
        if (*piVar2 == 1) {
            uintptr_t slotBase = param_1 + iVar1 * 0x2008;
            *(DWORD *)(slotBase + 0x401c) = 0;
            return reinterpret_cast<BYTE*>(slotBase + 0x4024);
        }
        iVar1++;
        piVar2 = reinterpret_cast<int*>(reinterpret_cast<BYTE*>(piVar2) + 0x2008);
    } while (iVar1 < 300);
    return 0;
}

// ─────────────────────────────────────────────────────────────────────────────
// Effect physics
// ─────────────────────────────────────────────────────────────────────────────

// Effect_PhysicsTick @ 0x0046CA00 — Effect_PhysicsTick
// Actualización física por frame de una partícula de efecto a nivel del piso (p.ej. una moneda o un drop).
// Si el héroe está atacando y el efecto está en rango, lo atrae hacia
// el héroe con una velocidad proporcional al delta y un factor de fricción que decae.
// Effect_PhysicsTick (IDA-activated)
// IDA 0x0046CA00: Object se desreferencia como dirección durante todo el tick.
void __cdecl Effect_PhysicsTick(uintptr_t Object)
{
  unsigned char v2; // al
  double v3; // st7
  double v4; // st6
  double v5; // st7
  float v6; // [esp+4h] [ebp-1Ch]
  float v7; // [esp+8h] [ebp-18h]
  float v8; // [esp+Ch] [ebp-14h]
  float v9; // [esp+10h] [ebp-10h]
  float Objecta; // [esp+24h] [ebp+4h]
  float Objectb; // [esp+24h] [ebp+4h]

  v2 = *(BYTE *)&((OBJECT*)(uintptr_t)(Hero))->CurrentAction;
  if ( v2 >= 0xDu && v2 <= 0x21u && *(float *)(Object + 192) < 0.1 )
  {
    v3 = *(float *)(Hero + 16) - *(float *)(Object + 16);
    v4 = *(float *)(Hero + 20) - *(float *)(Object + 20);
    Objecta = v4;
    if ( sqrt(v4 * Objecta + v3 * v3) < 50.0 )
    {
      *(DWORD *)(Object + 200) = 0;
      *(float *)(Object + 192) = v3 * -0.40000001;
      *(float *)(Object + 196) = Objecta * -0.40000001;
      *(float *)(Object + 44) = v3 * -4.0;
      *(float *)(Object + 40) = Objecta * -4.0;
      PlayBuffer(94, AsObject(Object), 0);
    }
  }
  v5 = *(float *)(Object + 192) * 0.60000002;
  *(float *)(Object + 192) = v5;
  Objectb = *(float *)(Object + 196) * 0.60000002;
  *(float *)(Object + 196) = Objectb;
  v6 = *(float *)(Object + 200) * 0.60000002;
  *(float *)(Object + 200) = v6;
  v7 = *(float *)(Object + 40) * 0.60000002;
  *(float *)(Object + 40) = v7;
  v8 = *(float *)(Object + 44) * 0.60000002;
  *(float *)(Object + 44) = v8;
  v9 = *(float *)(Object + 48) * 0.60000002;
  *(float *)(Object + 48) = v9;
  *(float *)(Object + 16) = v5 + *(float *)(Object + 16);
  *(float *)(Object + 20) = Objectb + *(float *)(Object + 20);
  *(float *)(Object + 24) = v6 + *(float *)(Object + 24);
  *(float *)(Object + 28) = v7 + *(float *)(Object + 28);
  *(float *)(Object + 32) = v8 + *(float *)(Object + 32);
  *(float *)(Object + 36) = v9 + *(float *)(Object + 36);
}


// ─────────────────────────────────────────────────────────────────────────────
// Floating labels
// ─────────────────────────────────────────────────────────────────────────────

// FloatingLabel_Add @ 0x004793F0 — FloatingLabel_Add
// Agrega al pool una etiqueta flotante de daño/curación (base LegacyPointerPoolBase, stride 0x70,
// hasta el límite del pool en 0x7c8588f). Elige el slot con la "edad" más chica
// value. Special range 0x4b5–0x4d8 gets a randomised lifetime (50+rand%32).
// param_1 = label text or ID, param_2 = world position (float[3]),
// param_3 = color/type, param_4 = screen offset (float[3]), param_5 = extra data.
// FloatingLabel_Add (IDA-activated)
int __cdecl FloatingLabel_Add(intptr_t a1, DWORD *a2, int a3, DWORD *a4, int a5)
{
  BYTE *v5; // edx
  int v6; // ecx
  DWORD *v7; // esi
  int result; // eax

  v5 = (BYTE *)a1;
  v6 = 9999;
  v7 = (DWORD *)g_PointerPool;
  int index=0;
  while ( *(BYTE *)v7 )
  {
    result = v7[14];
    if ( v6 > result )
    {
      v6 = v7[14];
      v5 = (BYTE *)v7;
    }
    v7 += 28;
    if ( ++index>=100 )
    {
      *v5 = 0;
      return result;
    }
  }
  RenderFxSnapshots_New(v7);
  *(BYTE *)v7 = 1;
  v7[1] = a1;
  v7[4] = *a2;
  v7[5] = a2[1];
  v7[6] = a2[2];
  v7[10] = *a4;
  v7[11] = a4[1];
  v7[12] = a4[2];
  result = a5;
  v7[9] = a3;
  v7[13] = 1065353216;
  v7[3] = a5;
  if ( a1 >= 1205 && (a1 <= 1206 || a1 == 1240) )
  {
    result = rand() % 32 + 50;
    v7[14] = result;
  }
  return result;
}


// ─────────────────────────────────────────────────────────────────────────────
// SkillAttribute loaders
// ─────────────────────────────────────────────────────────────────────────────

// SkillAttribute_LoadNames @ 0x004797B0 — SkillAttribute_LoadNames (text file)
// Parsea un archivo de texto: lee pares de índice de skill + nombre vía GetToken y guarda
// cada string de nombre en SkillAttribute[index*300 + 4].
void __cdecl SkillAttribute_LoadNames(const char *param_1)
{
    BmdFileHandle = (FILE *)Platform::GetFileSystem().Open(param_1, (const char *)FopenModeRb);
    if (BmdFileHandle == NULL) return;

    int iVar2;
    while ((iVar2 = GetToken()) != 2) {
        if (iVar2 == 1) {
            long long lVar7 = (longlong)ParserTokenNumber;   // IDA: (long long)TokenNumber  (ParserTokenNumber)
            GetToken();
            // Copia TokenString a la entrada de SkillAttribute en el índice lVar7
            size_t uLen = strlen(TokenString) + 1;
            char  *pSrc = TokenString;
            char  *pDst = reinterpret_cast<char *>(&SkillAttribute) + (int)lVar7 * 300 + 4;
            for (size_t i = uLen >> 2; i; i--, pDst += 4, pSrc += 4)
                *(DWORD *)pDst = *(DWORD *)pSrc;
            for (size_t i = uLen & 3; i; i--)
                *pDst++ = *pSrc++;
        }
    }
}

// LoadGlobalTextBin @ 0x00479830 — LoadGlobalTextBin (NOT SkillAttribute_LoadBin!)
// Mal nombrada por Ghidra. IDA confirma que es el loader del pool de strings localizados:
// lee Data\Local\Text.bmd (300000 bytes), lo desencripta con BuxConvert_0 y llena
// el array GlobalText[] de 1000 × 300 bytes. La implementación real vive en
// src/Text_Data.cpp como LoadTextData_Bin(); acá ruteamos el nombre FUN_ hacia allá
// para que cualquier cosa enlazada contra el símbolo del decompile funcione.
void __cdecl LoadGlobalTextBin(const char *param_1)
{
    LoadTextData_Bin(param_1);
}

// SkillAttribute_SaveBin @ 0x00479950 — SkillAttribute_SaveBin (binary file)
// Guarda la tabla SkillAttribute a un archivo binario, encriptando con XOR cada
// entrada de 300 bytes con BuxConvert_0 antes de escribirla.
void __cdecl SkillAttribute_SaveBin(const char *param_1)
{
    return;  // AUTO-SKIP: absolute end-bound loop (Ghidra artifact — pool not populated in our build).
    FILE *pFile = Platform::GetFileSystem().Open(param_1, (const char *)&FopenModeWb);
    BYTE *Buffer = (BYTE *)operator_new(300);

    char *pcVar3 = reinterpret_cast<char *>(&SkillAttribute) + 4;
    int nRowGT = 0;
    do {
        BYTE *pBuf = Buffer;
        char *pcVar4 = pcVar3;
        for (int i = 0x4b; i != 0; i--, pcVar4 += 4, pBuf += 4)
            *(DWORD *)pBuf = *(DWORD *)pcVar4;
        BuxConvert_0(Buffer, 300);
        crt_fwrite((char *)Buffer, 300, 1, (int *)pFile);
        pcVar3 += 300;
        // IDA usa la dirección absoluta 0x7d73104 como bound. La base es
        // `&SkillAttribute + 4` = 0x07D29D24 = GlobalText[0], y
        // (0x7D73104 - 0x7D29D24) / 300 = 1000 -- las 1000 filas de GlobalText.
        // (Confirma que esta funcion escribe GlobalText, no SkillAttribute.)
        if (++nRowGT >= 1000) break;
    } while (true);

    operator_delete(Buffer);
    fclose(pFile);
}

// ─────────────────────────────────────────────────────────────────────────────
// Terrain helpers
// ─────────────────────────────────────────────────────────────────────────────

// Terrain_SpawnAmbientObjects @ 0x004F7060 — Terrain_SpawnAmbientObjects
// Itera la tabla de atributos del terreno (base LegacyTerrainObjTable, stride 8) y
// spawns ambient world objects (type 8) at non-zero flag positions.
void Terrain_SpawnAmbientObjects(void)
{
    // IDA: base 0x081CB2ED, bound 0x081CB60D → (0x320)/8 = 100 iteraciones. El
    // bound es un contador: la dirección absoluta del binario no sirve en nuestro
    // build.
    BYTE *pbVar1 = (BYTE *)&LegacyTerrainObjTable;
    for (int i = 0; i < 100; i++, pbVar1 += 8) {
        if (pbVar1[-5] != 0) {
            float scale = (float)((double)pbVar1[1] * 1.4117647);
            RenderTerrainBitmap(8, (int)pbVar1[-1], (int)*pbVar1, scale);
        }
    }
}

// Terrain_WaterWaveUpdate @ 0x004F9A30 — Terrain_WaterWaveUpdate
// Simulación de olas de agua por frame: mezcla los valores de altura adyacentes del
// buffer de olas anterior en el buffer actual, para una grilla de terreno de 256×256.
// param_1 selects between the two ping-pong buffers (0 or 1).
// Terrain_WaterWaveUpdate (IDA-activated)
int __cdecl Terrain_WaterWaveUpdate(int a1)
{
  char *v1; // ebx
  int v2; // esi
  int result; // eax
  int v4; // edi
  char *v5; // edx
  char *v6; // ecx
  int v7; // eax
  char *v8; // [esp+14h] [ebp+4h]

  v1 = (char *)&GrassWindWaveBuffer + 0x40000 * a1;
  v2 = 257;
  v8 = (char *)&GrassWindWaveBuffer + 0x40000 * (a1 ^ 1);
  do
  {
    result = v2 + 254;
    if ( !__OFSUB__(v2, v2 + 254) )
    {
      v4 = 254;
      v5 = &v1[4 * v2];
      v6 = &v8[4 * v2 + 1024];
      v2 += 254;
      do
      {
        v7 = ((*(DWORD *)v6 + *((DWORD *)v6 - 255) + *((DWORD *)v6 - 257) + *((DWORD *)v6 - 512)) >> 1)
           - *(DWORD *)v5;
        v6 += 4;
        v5 += 4;
        result = v7 - (v7 >> 4);
        --v4;
        *((DWORD *)v5 - 1) = result;
      }
      while ( v4 );
    }
    v2 += 2;
  }
  while ( v2 < 65280 );
  return result;
}


// ─────────────────────────────────────────────────────────────────────────────
// Collision / intersection helpers
// ─────────────────────────────────────────────────────────────────────────────

// Collision_PointInPolygon @ 0x00512A50 — Collision_PointInPolygon
// Tests whether a 3D point (param_1,param_2,param_3) lies inside the polygon
// formado por param_4 vértices (los punteros están en el array param_5..param_8).
// param_9 elige el plano de proyección (1=YZ, 2=XZ, 4=XY y las variantes en sentido horario).
// Umbral param_10: si es > FloatZeroB (0.0f), param_9 se corre 3 bits a la izquierda.
// Devuelve 1 si está adentro, 0 si está afuera.
// Collision_PointInPolygon (IDA-activated)
int __cdecl Collision_PointInPolygon(float a1, float a2, float a3, int a4, const float* a5, const float* a6, const float* a7, const float* a8, int a9, float a10)
{
  int v10; // esi
  int v11; // edx
  int v12; // edi
  int v14; // esi
  int v15; // edx
  int v16; // edi
  int v17; // esi
  int v18; // edi
  const float *v19; // eax
  int v20; // esi
  int v21; // edx
  int v22; // edi
  int v23; // esi
  int v24; // edx
  int v25; // edi
  int v26; // esi
  int v27; // edi
  const float *v28; // eax
  const float* v29[4]; // [esp+0h] [ebp-10h]

  if ( a10 > 0.0 )
  {
    a9 *= 8;
  }
  v29[0] = a5;
  v29[2] = a7;
  v29[3] = a8;
  v29[1] = a6;
  switch ( a9 )
  {
    case 1:
      v10 = 0;
      if ( a4 <= 0 )
      {
        return 1;
      }
      v11 = a4 - 1;
      do
      {
        v12 = v10;
        if ( (v29[v11][2] - a3) * (v29[v10][1] - a2)
           - (v29[v11][1] - a2) * (v29[v10][2] - a3) <= 0.0 )
        {
          return 0;
        }
        ++v10;
        v11 = v12;
      }
      while ( v10 < a4 );
      return 1;
    case 2:
      v14 = 0;
      if ( a4 <= 0 )
      {
        return 1;
      }
      v15 = a4 - 1;
      while ( 1 )
      {
        v16 = v14;
        if ( (v29[v14][2] - a3) * (*v29[v15] - a1)
           - (v29[v15][2] - a3) * (v29[v14][0] - a1) <= 0.0 )
        {
          break;
        }
        ++v14;
        v15 = v16;
        if ( v14 >= a4 )
        {
          return 1;
        }
      }
      return 0;
    case 4:
      v17 = 0;
      if ( a4 <= 0 )
      {
        return 1;
      }
      v18 = a4 - 1;
      while ( 1 )
      {
        v19 = v29[v18];
        v18 = v17;
        if ( (v19[1] - a2) * (v29[v17][0] - a1) - (v29[v17][1] - a2) * (*v19 - a1) <= 0.0 )
        {
          break;
        }
        if ( ++v17 >= a4 )
        {
          return 1;
        }
      }
      return 0;
    case 8:
      v20 = 0;
      if ( a4 <= 0 )
      {
        return 1;
      }
      v21 = a4 - 1;
      while ( 1 )
      {
        v22 = v20;
        if ( (v29[v21][2] - a3) * (v29[v20][1] - a2)
           - (v29[v21][1] - a2) * (v29[v20][2] - a3) >= 0.0 )
        {
          break;
        }
        ++v20;
        v21 = v22;
        if ( v20 >= a4 )
        {
          return 1;
        }
      }
      return 0;
    case 16:
      v23 = 0;
      if ( a4 <= 0 )
      {
        return 1;
      }
      v24 = a4 - 1;
      while ( 1 )
      {
        v25 = v23;
        if ( (v29[v23][2] - a3) * (*v29[v24] - a1)
           - (v29[v24][2] - a3) * (v29[v23][0] - a1) >= 0.0 )
        {
          break;
        }
        ++v23;
        v24 = v25;
        if ( v23 >= a4 )
        {
          return 1;
        }
      }
      return 0;
    case 32:
      v26 = 0;
      if ( a4 <= 0 )
      {
        return 1;
      }
      v27 = a4 - 1;
      break;
    default:
      return 1;
  }
  while ( 1 )
  {
    v28 = v29[v27];
    v27 = v26;
    if ( (v28[1] - a2) * (v29[v26][0] - a1) - (v29[v26][1] - a2) * (*v28 - a1) >= 0.0 )
    {
      break;
    }
    if ( ++v26 >= a4 )
    {
      return 1;
    }
  }
  return 0;
}


// AABB_IntersectOBB @ 0x005130F0 — AABB_IntersectOBB
// Separating-axis test between an OBB (param_4..param_15) and an AABB defined
// by two corner vectors (param_2, param_3) projected onto axis param_1.
// Devuelve 1 si se superponen, 0 si están separados.
int __cdecl AABB_IntersectOBB(float *param_1, float *param_2, float *param_3,
                          float param_4,  float param_5,  float param_6,
                          float param_7,  float param_8,  float param_9,
                          float param_10, float param_11, float param_12,
                          float param_13, float param_14, float param_15)
{
    float fVar2 = *param_1 * *param_2 + param_2[2] * param_1[2] + param_2[1] * param_1[1];
    float fVar3 = *param_1 * *param_3 + param_3[2] * param_1[2] + param_3[1] * param_1[1];
    float fMax  = Math_Fmax(fVar2, fVar3);
    float fMin  = Math_Fmin(fVar2, fVar3);

    float fV3 = param_6  * param_1[2] + param_4  * *param_1 + param_5  * param_1[1];
    float fV5 = param_9  * param_1[2] + param_7  * *param_1 + param_8  * param_1[1];
    float fV6 = param_12 * param_1[2] + param_10 * *param_1 + param_11 * param_1[1];
    float fV7 = param_15 * param_1[2] + param_13 * *param_1 + param_14 * param_1[1];

    float fOMin = fV3, fOMax = fV3;
    if (fV5 <= FloatZeroB) fOMin += fV5; else fOMax = fV3 + fV5;
    if (fV6 <= FloatZeroB) fOMin += fV6; else fOMax += fV6;
    if (fV7 <= FloatZeroB) fOMin += fV7; else fOMax += fV7;

    if (fMin >= fOMax) return 0;
    if (fOMin >= fMax) return 0;
    return 1;
}

// ─────────────────────────────────────────────────────────────────────────────

// IDA: FUN_00401010 @ 0x00401010 — calls quest table init
void Quest_InitializeStaticState(void) { Quest_FullInit((void *)&QuestTableBase); }

// Los wrappers de atexit registraban callbacks en direcciones literales del
// binario (0x004XXXXX), que en nuestro build no son código: quedan neutralizados.

// Quest_RegisterStaticDtor @ 0x00401020 (12 bytes) - IDA: Fn_00401020
// `crt_atexit(&dtor de QuestTableBase @0x567500)`; neutralizado en este build
// (no replicamos la tabla de inicializadores dinamicos del CRT).
void Quest_RegisterStaticDtor(void) {}

// BuxConvert_1 @ 0x00401120 (IDA: BuxConvert_1; name from 5.2).
// 3-byte repeating XOR key at bBuxCode.
void __cdecl BuxConvert_1(void* buffer, int size) {
    // IDA 0x00401120 recorre el buffer con un puntero a byte.
    byte* buf = static_cast<byte*>(buffer);
    for (int i = 0; i < size; i++)
        *(byte *)(buf + i) ^= (byte)bBuxCode[i % 3];
}

// CSQuest::ShowDialogText @ 0x004017E0 (IDA: FUN_004017E0).
void __fastcall CSQuest_ShowDialogText(int param_1)
{
    char local_48[72];

    // Los accesos a la tabla de dialogos van por la struct DIALOG_SCRIPT (ver
    // globals.h).
    if (param_1 < 0 || param_1 >= DIALOG_SCRIPT_COUNT) return;   // guard de port
    const DIALOG_SCRIPT *dlg = &g_DialogScript[param_1];

    g_iCurrentDialogScript = param_1;
    MessageBoxLineCount = SeparateTextIntoLines(
        dlg->m_lpszText,
        (char *)&MessageBoxCustomBuf, 7, 0x26);

    // Zero the name display buffer (0x5f DWORD-slots = 0x17c bytes)
    int *puVar8 = (int *)DialogAnswerBuffer;
    for (int i = 0x5f; i != 0; i--)
        *puVar8++ = 0;

    int iVar3 = 0;
    DialogAnswerCountA = 0;

    int charCount = dlg->m_iNumAnswer;
    if (charCount > 10) charCount = 10;   // la tabla tiene 10 slots de respuesta
    if (charCount > 0) {
        char *pbVar6 = (char *)DialogAnswerBuffer;
        int iVar7 = 0;
        do {
            iVar3 = iVar7 + 1;
            Platform::TextFormat((LPSTR)local_48, Fmt_IntSpStr, iVar3,
                      dlg->m_lpszAnswer[iVar7]);
            int iVar2 = SeparateTextIntoLines(local_48, pbVar6, 1, 0x26);
            if (iVar2 < 0) {
                ((char *)DialogAnswerBuffer)[(iVar2 + iVar7) * 0x26] = 0;
            }
            DialogAnswerCountA = DialogAnswerCountA + 1;
            pbVar6 += 0x26;
            iVar7 = iVar3;
        } while (iVar3 < charCount);
    }

    if (charCount == 0) {
        // Sin respuestas: el binario ofrece la de cerrar, GlobalText[609]
        // (disasm 0x4018B9: `push offset GlobalText+2C9Ah`, y 0x2C9AC/300 = 609).
        Platform::TextFormat((LPSTR)local_48, Fmt_IntSpStr, iVar3 + 1, GlobalText[609]);
        // Copy string to DialogAnswerBuffer
        uint uVar4 = (uint)strlen(local_48) + 1;
        DialogAnswerCountA = 1;
        char *pbVar6 = local_48;
        char *pbVar9 = (char *)DialogAnswerBuffer;
        for (uint u5 = uVar4 >> 2; u5 != 0; u5--)
        { *(int *)pbVar9 = *(int *)pbVar6; pbVar6 += 4; pbVar9 += 4; }
        for (uint u4 = uVar4 & 3; u4 != 0; u4--)
        { *pbVar9++ = *pbVar6++; }
    }

    SetErrorMessage(0);
}

// Declaraciones adelantadas de los helpers definidos más abajo en este archivo
void __fastcall CSQuest_clearQuest(void*);
void __fastcall CSQuest_ClickDialogAnswers(void*);
void __fastcall Cloth_Integrate(int*, float);

// Packet_ParseType2 @ 0x00402F40 — Packet_ParseType2 (char-select click handler type 2)
// Variante más simple: actualiza el flag de hover, llama a CSQuest_ClickDialogAnswers para procesar el click en el personaje,
// y después chequea un hotspot secundario para el envío de keepalive / reintento.
// El tipo de retorno es undefined4, según la declaración de functions.h.
unsigned int __cdecl Packet_ParseType2(void *param_1) {
    if (Ui::QuestBounds(gWindow.GetRightShift()).Contains((int)MouseX, (int)MouseY))
        MouseOnWindowFlag = 1;
    CSQuest_ClickDialogAnswers(param_1);
    if (Ui::QuestClose(gWindow.GetRightShift()).Contains((int)MouseX, (int)MouseY) &&
        (IsClickPushed())) {
        MouseLButtonPush = '\0';
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
        CSQuest_clearQuest(param_1);
    }
    return 1;
}

// CSQuest_ClickDialogAnswers @ 0x00401AF0 — CSQuest: click sobre las respuestas del dialogo
// (NO es char-select): hit-test sobre las lineas de respuesta del panel de
// quest, y despacho por m_iReturnForAnswer del dialogo activo.
//   1 = aceptar la quest  -> CheckRequestCondition(bLastCheck=1); si falla,
//                            muestra el dialogo de rechazo y no manda nada.
//   2 = cerrar            -> CSQuest::clearQuest
//   3 = continuar         -> manda el paquete sin verificar condiciones
// Todas las ramas convergen en LABEL_107 (PlayBuffer 28 + encadenar
// m_iLinkForAnswer si es > 0 y no hubo rechazo).
// Paquete cliente->server de quest.  IDA sub_401AF0 arma en los dos sitios
// (L152-199 y L399-446) exactamente el mismo buffer:
//     *(DWORD*)v103 = 0x01C10003   -> len=3, packet = C1 ?? A2
//     v103[4] = 0xA2               -> opcode
//     append  *(BYTE*)(this + 116858)   (indice de quest actual)
//     append  1
// = [C1][05][A2][questIndex][01].  El wrapper anti-tamper lo mete en un frame
// C3 (`local_914[0] = 0xC3`), que es lo que corresponde: HackPacketCheck.txt
// da Encrypt = 1 para el indice 162 (0xA2), o sea C3/C4 con serial.
// El server (Protocol.cpp case 0xA2 -> CGQuestStateRecv) sólo lee QuestIndex y
// avanza el estado él mismo; el byte 1 del final lo ignora.
// Se manda con el sender estandar del proyecto.
static void Quest_SendState(void *pThis)
{
    BYTE pkt[5];
    pkt[0] = 0xC1;
    pkt[1] = 0x05;
    pkt[2] = 0xA2;
    pkt[3] = *(static_cast<BYTE*>(pThis) + 0x1c87a);   // índice de quest actual
    pkt[4] = 0x01;
    gNetwork.Send(pkt, 5);
}

void __fastcall CSQuest_ClickDialogAnswers(void *param_1)
{
    BYTE* quest = static_cast<BYTE*>(param_1);
    // Compute Y-base of char list
    int yBase;
    if (*(char *)(quest + 0x1c882) != '\x01' &&
        *(char *)(quest + 0x1c87f) == '\x01') {
        yBase = 0xfa;
    } else {
        yBase = ((7 - ((int)DialogAnswerCountA + (int)MessageBoxLineCount)) * 0x12) / 2
                + 0x42 + (int)MessageBoxLineCount * 0x12;
    }

    if ((int)MouseY < 0)  return;
    if ((int)DialogAnswerCountA * 0x12 <= (int)MouseY - yBase)  return;

    int distS = Ui::QuestAnswerCenter(gWindow.GetRightShift()) - (int)MouseX;
    if (distS < 0) distS = -distS;
    if (0x6a < distS)  return;

    if (!IsClickPushed())  return;
    MouseLButtonPush = 0;

    int slot = ((int)MouseY - yBase) / 0x12;
    MouseLButton = 0;
    MoveDebounceCounter = 0;
    MouseUpdateTimeMax = 6;

    if (slot < 0) {
        MouseLButtonPush = 0;
        MouseLButton = 0;
        return;
    }

    char local_d29 = '\0';

    // Lee el tipo de slot de la tabla
    // m_iReturnForAnswer[slot] del dialogo activo (IDA sub_401AF0 0x401BE4:
    // `mov eax, [eax*4 + 0x07CF5760]` con eax = curScript*0x100 + slot).
    int curScript = g_iCurrentDialogScript;
    int slotType  = 0;
    if (curScript >= 0 && curScript < DIALOG_SCRIPT_COUNT && slot >= 0 && slot < 10)
        slotType = g_DialogScript[curScript].m_iReturnForAnswer[slot];


    if (slotType == 1) {
        short *slotData = reinterpret_cast<short*>(quest
                          + (uint)*(quest + 0x1c87a) * 0x248 + 8);
        uint ok = CSQuest_CheckRequestCondition(param_1, slotData, '\x01');
        if ((char)ok == '\0') {
            local_d29 = '\x01';
            // IDA L145: `v65 = *(short *)(v1 + 116864);` — es un SHORT.
            // Leerlo como int se lleva ademas el byte de estado (0x1c882),
            // que CheckRequestCondition acaba de poner en 5, asi que el
            // indice salia con 5<<16 y el dialogo de fallo nunca se mostraba.
            CSQuest_ShowDialogText(*(short *)(quest + 0x1c880));
            goto done;
        }
        Quest_SendState(param_1);
    } else if (slotType == 2) {
        MouseLButtonPush = 0;
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
        CSQuest_clearQuest(param_1);
    } else if (slotType == 3) {
        MouseLButtonPush = 0;
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
        Quest_SendState(param_1);
    }

done:
    PlayBuffer(0x1c, 0, 0);
    // m_iLinkForAnswer[slot] = indice del dialogo siguiente (IDA sub_401AF0
    // L387: `v64 = g_DialogScript[g_iCurrentDialogScript].m_iLinkForAnswer[v100];`
    // y solo encadena `if (v64 > 0 && !v98)`).
    {
        int cur = g_iCurrentDialogScript;
        if (cur >= 0 && cur < DIALOG_SCRIPT_COUNT && slot >= 0 && slot < 10) {
            int link = g_DialogScript[cur].m_iLinkForAnswer[slot];
            if (link > 0 && local_d29 == '\0') CSQuest_ShowDialogText(link);
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
// BATCH 17 — Other addresses: entity, combat, rendering, IME, chat, particles
// ═══════════════════════════════════════════════════════════════════════════════

// Send_ActionRequest @ 0x0043CE50 (~217 lines) — builds C1 packet opcode 0x81 (action request)
void __cdecl Send_ActionRequest(unsigned char param_1, int param_2) {
    // 0x0043CE50 — Build and send C1 packet opcode 0x81 (action request)
    // param_1 = action sub-type (unused in payload beyond opcode), param_2 = 4-byte payload data
    // Packet format: [C1][len][01][81][...payload XOR-encrypted...]
    // Usa la clave XOR de 32 bytes (la misma que la encriptación del login).
    // Anti-tamper: local_d58[0..0x1f] re-initialized repeatedly — compiler artifact, skipped.
    // Envío por socket vía SocketClientSocket, con cola de WSAEWOULDBLOCK en SocketClientSendBuffer.


    // Build packet buffer (max 0x401 bytes)
    unsigned char pktBuf[0x401];
    memset(pktBuf, 0, sizeof(pktBuf));

    // Header: C1 packet, opcode area
    pktBuf[0] = 0xC1;      // packet type
    pktBuf[2] = 0x01;      // sequence/sub-opcode
    pktBuf[3] = 0x81;      // opcode: action request

    // Encripta con XOR el byte del índice 3 con la clave
    {
        unsigned int idx = 3;
        unsigned int keyIdx = idx & 0x1f;
        pktBuf[idx] = pktBuf[idx] ^ CNetwork::XorKey[keyIdx] ^ pktBuf[idx - 2];
    }

    // Escribe el payload de 4 bytes en el offset 4, y después lo encripta con XOR
    unsigned short payloadLen = 4;
    if (payloadLen + 4 < 0x401) {
        *(int*)(pktBuf + payloadLen) = param_2;
        for (unsigned int i = payloadLen; i < payloadLen + 4; i++) {
            unsigned int keyIdx = i & 0x1f;
            pktBuf[i] = pktBuf[i] ^ CNetwork::XorKey[keyIdx] ^ pktBuf[i - 2];
        }
        payloadLen = 8;
    }

    // Set packet length field
    if (pktBuf[0] == 0xC1) {
        pktBuf[1] = (unsigned char)payloadLen;
    } else if (pktBuf[0] == 0xC2) {
        *(unsigned short*)(pktBuf + 1) = payloadLen;
    }

    gNetwork.Send(pktBuf, payloadLen);
}

// IDA: STRUCT_ENCRYPT (0x0043D1D0)
void* __cdecl STRUCT_ENCRYPT(void *ctx, void *chardata) { return nullptr; }

// Net_FlushQueue @ 0x0043DE60 — NOP (empty function in original binary).
// IDA live/raw: nullsub_2 (`retn 8`), not a send-queue drain.
void Net_FlushQueue(void) {}

// CPacketQueue_PushPacket @ 0x0043DF90 (38 lines) — Net_EnqueuePacket: copies packet into 300-slot queue
// Cola en this+0x401c, cada slot = 0x2008 bytes (flag de 4 bytes, largo de 4 bytes, 0x2000 de datos).
// Returns: 0=success, 1=queue full, 2=packet too large.
// IDA: sub_43DF90; 5.2: CPacketQueue::PushPacket (0x0043DF90)
void __cdecl CPacketQueue_PushPacket(uintptr_t param_1, const void* param_2, int param_3) {
    // param_1 = net context ptr, param_2 = packet data ptr, param_3 = packet length
    if ((int)param_3 > 0x2000) return; // packet too large

    int *piSlot = (int *)(param_1 + 0x401c);
    for (int i = 0; i < 300; i++) {
        if (*piSlot == 0) {
            // Mark slot as occupied
            *(int *)(param_1 + i * 0x2008 + 0x401c) = 1;
            // Store length
            *(int *)(param_1 + i * 0x2008 + 0x4020) = param_3;
            // Copy packet data (DWORD-aligned copy + trailing bytes)
            DWORD *pDst = (DWORD *)(param_1 + i * 0x2008 + 0x4024);
            const DWORD *pSrc = static_cast<const DWORD*>(param_2);
            unsigned int dwords = (unsigned int)param_3 >> 2;
            for (unsigned int d = 0; d < dwords; d++) { *pDst++ = *pSrc++; }
            unsigned int trail = (unsigned int)param_3 & 3;
            BYTE *bDst = (BYTE *)pDst; const BYTE *bSrc = reinterpret_cast<const BYTE*>(pSrc);
            for (unsigned int b = 0; b < trail; b++) { *bDst++ = *bSrc++; }
            return;
        }
        piSlot += 0x802; // stride 0x2008 bytes = 0x802 ints
    }
    // queue full — packet dropped
}

// Movement / pathfinding
// IDA: Movement_Tick (0x0043E050)
// Calcula el ángulo (en grados, 0..360) del punto (x1,y1) al (x2,y2).
// Usa atan2 para el caso general; trata aparte los casos de dx o dy cercanos a cero.
// Constants: FloatEpsilon ~ 0.0001 (epsilon), RadToDeg = 57.29578 (180/pi),
//            90.0f = 90.0, AngleDeg180 = 180.0, AngleDeg360 = 360.0,
//            FloatZeroB = 0.0, AngleDeg270 = 270.0
float __cdecl CreateAngle(float x1, float y1, float x2, float y2)
{
    float dx = x2 - x1;
    float dy = y2 - y1;

    if (fabsf(dx) < FloatEpsilon) {
        // Nearly vertical — return 0 or 180
        if (dy < FloatZeroB) {
            return FloatZeroB; // 0 degrees
        }
        return AngleDeg180; // 180 degrees
    }
    if (fabsf(dy) >= FloatEpsilon) {
        // General case — PORT FIEL 1:1 (0x43E0DA): el IDA usa atan2(dy/dx, 1.0)
        // (= atan del RATIO, rango [-90,90]) y RECONSTRUYE el cuadrante con +180 si
        // dx<0. Antes usábamos atan2f(dy,dx) (dos args, que YA resuelve el cuadrante)
        // Y ADEMÁS sumábamos +180 → doble corrección de 180° cuando dx<0 → el hada
        // (y todo facing hacia la izquierda) apuntaba al revés. dx≠0 aquí (guard arriba).
        float angle = atan2f(dy / dx, 1.0f) * RadToDeg + 90.0f;
        if (dx < FloatZeroB) {
            angle += AngleDeg180; // +180 if dx negative (reconstrucción de cuadrante)
        }
        return angle;
    }
    // Nearly horizontal — return 90 or 270
    if (dx < FloatZeroB) {
        return AngleDeg270; // 270 degrees
    }
    return 90.0f; // 90 degrees
}

// Angle_Clamp @ 0x0043E120 — Angle_Clamp(current, target, maxDelta)
// Clampea la diferencia angular entre el ángulo actual y el objetivo a ±maxDelta,
// y la devuelve como el ángulo nuevo módulo 360. Todos los ángulos en unidades del juego (0..0x167).
int __cdecl Angle_Clamp(int param_1, int param_2, int param_3) {
    unsigned int uVar5 = (unsigned int)(param_1 - param_2);
    int iVar3 = (int)((uVar5 ^ ((int)uVar5 >> 0x1f)) - ((int)uVar5 >> 0x1f)); // abs
    int iVar2 = param_1;
    if (param_2 < param_1) {
        unsigned int uVar1 = (unsigned int)(param_2 - param_1) + 0x168u;
        unsigned int uVar4 = (unsigned int)((int)uVar1 >> 0x1f);
        if (iVar3 < (int)((uVar1 ^ uVar4) - uVar4)) {
            iVar2 = param_3;
            if (iVar3 <= param_3) iVar2 = iVar3;
            iVar2 = -iVar2;
        } else {
            iVar2 = iVar3;
            if (param_3 < iVar3) iVar2 = param_3;
        }
    }
    if (param_1 < param_2) {
        unsigned int uVar1 = uVar5 + 0x168u;
        unsigned int uVar4 = (unsigned int)((int)uVar1 >> 0x1f);
        if (iVar3 < (int)((uVar1 ^ uVar4) - uVar4)) {
            iVar2 = iVar3;
            if (param_3 < iVar3) iVar2 = param_3;
        } else {
            if (iVar3 <= param_3) param_3 = iVar3;
            iVar2 = -param_3;
        }
    }
    return (iVar2 + 0x168 + param_1) % 0x168;
}

// IDA: TurnAngle2 (0x0043E1B0)
// Avanza curAngle hacia tgtAngle a lo sumo 'step' grados, manejando la vuelta de 360.
// Devuelve tgtAngle directo si está dentro del rango de step; si no, curAngle +/- step.
//
// El decomp de IDA deja 5 flags FPU x87 sin reconstruir (`v5/v7/v9/v12/v14`):
// esto es la reconstrucción con matemática estándar ("smooth turn-toward con
// wrap de 360°"): snap si |delta| <= step, si no avanzar `step` grados por el
// camino más corto.
float __cdecl TurnAngle2(float a1, float a2, float a3)
{
  if ( a1 < 0.0f ) a1 += 360.0f;
  if ( a2 < 0.0f ) a2 += 360.0f;

  // Shortest signed delta in (-180, +180]
  float delta = a2 - a1;
  if      ( delta >  180.0f ) delta -= 360.0f;
  else if ( delta < -180.0f ) delta += 360.0f;

  // Snap if target within step
  if ( delta >= 0.0f )
  {
    if ( delta <= a3 ) return a2;
    float next = a1 + a3;
    if ( next >= 360.0f ) next -= 360.0f;
    return next;
  }
  else
  {
    if ( -delta <= a3 ) return a2;
    float next = a1 - a3;
    if ( next < 0.0f ) next += 360.0f;
    return next;
  }
}

// SetPlayerAttack @ 0x00444410 (1627 bytes) — port FIEL desde IDA.
// Setea la animación de ataque + el sonido de la entidad según:
//   - Entity type (c+2): non-player (39/40/51/302/default) vs player (390)
//   - Para el jugador: helper (c+696)=818/819 → a distancia, si no las armas izquierda/derecha
//     (c+624 LH, c+648 RH) determine animation 34..89.
// Calls: SetAction, CreateEffect, PlayBuffer,
//   SetAttackSpeed. All implemented.
//
// functions.h declara 4 argumentos pero IDA usa sólo 1 (DWORD c). Los extra se ignoran.
// IDA: SetPlayerAttack (0x00444410)
void __cdecl SetPlayerAttack(CHARACTER* character, int /*type*/, int /*flag*/, int /*extra*/) {
    BYTE* c = reinterpret_cast<BYTE*>(character);
    if (c == 0) return;
    short v1 = AsCharacter(c)->Object.Type;

    if (v1 != 390) {
        // Non-player entities
        switch (v1) {
        case 39:
            CreateEffect(209, (float*)(c + 16), (float*)(c + 28), (float*)(c + 232),
                         nullptr, nullptr, (float*)(uintptr_t)-1, nullptr, 0);
            PlayBuffer(16, AsObject(c), 0);
            break;
        case 40:
            SetAction(AsObject(c), 1);
            PlayBuffer(16, AsObject(c), 0);
            break;
        case 51:
            CreateEffect(1196, (float*)(c + 16), (float*)(c + 28), (float*)(c + 232),
                         nullptr, nullptr, (float*)(uintptr_t)-1, nullptr, 0);
            PlayBuffer(91, 0, 0);
            break;
        case 302: {
            int r = rand() % 8;
            if (r <= 2) {
                SetAction(AsObject(c), (r <= 0) ? 9 : 8);
            } else {
                SetAction(AsObject(c), rand() % 2 + 3);
            }
            break;
        }
        default:
            if (*(unsigned char*)&((CHARACTER*)(uintptr_t)(c))->SwordCount % 3) {
                SetAction(AsObject(c), 4);
            } else {
                SetAction(AsObject(c), 3);
            }
            ++*(unsigned char*)&((CHARACTER*)(uintptr_t)(c))->SwordCount;
            break;
        }
        goto LABEL_85;
    }

    // Player path
    SetAttackSpeed();  // SetAttackSpeed
    { // El salto de salida no entra en el ámbito de estas variables.
    short v2 = AsCharacter(c)->Helper.Type;  // Helper.Type

    // Helper path (818/819 = pet/fairy ranged)
    if ((v2 != 818 && v2 != 819) || AsCharacter(c)->SafeZone) {
        // No helper → weapon-based
        short v5 = AsCharacter(c)->Weapon[0].Type;  // Helmet/LH? Actually weapon left
        if (v5 != -1 || *(unsigned short *)&AsCharacter(c)->Weapon[1].Type != 0xFFFF) {
            // Sword (400-495) — ItemAttribute[v5-399].TwoHand at offset -34
            if (v5 >= 400 && v5 < 496) {
                if (*((unsigned char*)&((ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase)[v5 - 399] - 34)) {
                    if (v5 == 431) {
                        SetAction(AsObject(c), 81);
                    } else {
                        SetAction(AsObject(c), *(unsigned char*)&((CHARACTER*)(uintptr_t)(c))->SwordCount % 3 + 39);
                    }
                } else {
                    short v6 = AsCharacter(c)->Weapon[1].Type;
                    if (v6 < 400 || v6 >= 496) {
                        SetAction(AsObject(c), (*(unsigned char*)&((CHARACTER*)(uintptr_t)(c))->SwordCount & 1) + 35);
                    } else {
                        switch (*(unsigned char*)&((CHARACTER*)(uintptr_t)(c))->SwordCount & 3) {
                        case 0: SetAction(AsObject(c), 35); break;
                        case 1: SetAction(AsObject(c), 37); break;
                        case 2: SetAction(AsObject(c), 36); break;
                        case 3: SetAction(AsObject(c), 38); break;
                        }
                    }
                }
                goto LABEL_85;
            }
            short v7 = AsCharacter(c)->Weapon[1].Type;
            if (v7 >= 400 && v7 < 496) {
                SetAction(AsObject(c), rand() % 2 + 37);
                goto LABEL_85;
            }
            // Spear (560-591)
            if (v5 >= 560 && v5 < 592) {
                if (*((unsigned char*)&((ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase)[v5 - 399] - 34)) {
                    SetAction(AsObject(c), rand() % 2 + 84);
                } else {
                    SetAction(AsObject(c), rand() % 2 + 35);
                }
                goto LABEL_85;
            }
            // Mace 497/498
            if (v5 == 497 || v5 == 498) {
                SetAction(AsObject(c), 42);
                goto LABEL_85;
            }
            // Mace/staff (496-527)
            if (v5 >= 496 && v5 < 528) {
                SetAction(AsObject(c), *(unsigned char*)&((CHARACTER*)(uintptr_t)(c))->SwordCount % 3 + 43);
                goto LABEL_85;
            }
            // Bow/crossbow type detection on right hand
            if ((v7 >= 528 && v7 < 535) || v7 == 545) {
                SetAction(AsObject(c), (*(unsigned short *)&AsCharacter(c)->Wing.Type == 0xFFFF) ? 46 : 48);
                goto LABEL_85;
            }
            if ((v5 >= 536 && v5 < 543) || (v5 >= 544 && v5 < 545) || v5 == 546) {
                SetAction(AsObject(c), (*(unsigned short *)&AsCharacter(c)->Wing.Type == 0xFFFF) ? 47 : 49);
                goto LABEL_85;
            }
        }
        SetAction(AsObject(c), 34);
        goto LABEL_85;
    }

    // Helper-active path (helper attack animations)
    {
        short v3 = AsCharacter(c)->Weapon[0].Type;
        if (v3 < 496) {
            // fall through to LABEL_11 (right-hand weapon check)
        } else if (v3 < 501) {
            SetAction(AsObject(c), 52);
            goto LABEL_85;
        } else if (v3 >= 528) {
            // continue to LABEL_11
        } else {
            SetAction(AsObject(c), 53);
            goto LABEL_85;
        }
        // LABEL_11: weapon checks
        short v4 = AsCharacter(c)->Weapon[1].Type;
        if ((v4 >= 528 && v4 < 535) || v4 == 545) {
            SetAction(AsObject(c), 54);
        } else if ((v3 >= 536 && v3 < 543) || (v3 >= 544 && v3 < 545) || v3 == 546) {
            SetAction(AsObject(c), 55);
        } else if (v3 != -1 &&
                   *((unsigned char*)&((ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase)[v3 - 399] - 34)) {
            SetAction(AsObject(c), 51);
        } else {
            SetAction(AsObject(c), 50);
        }
    }

    }
LABEL_85:
    if (AsCharacter(c)->Object.AnimationFrame == 0.0f) {
        if (AsCharacter(c)->Object.Type == 390) {
            int v13 = AsCharacter(c)->Object.SubType;
            if (v13 < 206 || v13 > 208) {
                short v14 = AsCharacter(c)->Weapon[1].Type;
                if ((v14 >= 528 && v14 < 535) || v14 == 545) {
                    PlayBuffer(65, AsObject(c), 0);
                } else {
                    short v15 = AsCharacter(c)->Weapon[0].Type;
                    if ((v15 >= 536 && v15 < 543) || (v15 >= 544 && v15 < 545) || v15 == 546) {
                        PlayBuffer(66, AsObject(c), 0);
                    } else if (v15 == 410 || v15 == 496) {
                        PlayBuffer(42, AsObject(c), 0);
                    } else if (v15 != -1 || v14 != -1) {
                        PlayBuffer(rand() % 2 + 40, AsObject(c), 0);
                    }
                }
            } else {
                int v17 = AsCharacter(c)->Object.SubType;
                if (v17 >= 206 && v17 <= 208) {
                    PlayBuffer(rand() % 2 + 40, AsObject(c), 0);
                }
                short modelType = AsCharacter(c)->Object.Type;
                const BYTE* modelBase = reinterpret_cast<const BYTE*>(ModelsBase) + BMD_STRIDE * modelType;
                if (*(const unsigned short*)&((BMD*)(uintptr_t)(modelBase))->Sounds[2] != 0xFFFF) {
                    const BMD* soundModel = AsModel(modelBase);
                    PlayBuffer(soundModel->Sounds[2 + rand() % 2] + 170, AsObject(c), 0);
                }
            }
        } else {
            int v17 = AsCharacter(c)->Object.SubType;
            if (v17 >= 206 && v17 <= 208) {
                PlayBuffer(rand() % 2 + 40, AsObject(c), 0);
            }
            short modelType = AsCharacter(c)->Object.Type;
            const BYTE* modelBase = reinterpret_cast<const BYTE*>(ModelsBase) + BMD_STRIDE * modelType;
            if (*(const unsigned short*)&((BMD*)(uintptr_t)(modelBase))->Sounds[2] != 0xFFFF) {
                const BMD* soundModel = AsModel(modelBase);
                PlayBuffer(soundModel->Sounds[2 + rand() % 2] + 170, AsObject(c), 0);
            }
        }
    }
    ++*(unsigned char*)&((CHARACTER*)(uintptr_t)(c))->SwordCount;
}

// SetPlayerMagic @ 0x00444a80 (38 líneas) — setea la animación de casteo en la entidad del héroe
// Si el tipo de entidad != 0x186: alterna la acción 3/4 según el contador de combo % 3
// If entity type == 0x186 (special): SetAttackSpeed, class-specific action (0x52/0x53 random, 0x56 swim, 0x5b certain classes)
// Declarada en functions.h como SetPlayerMagic(CHARACTER* c)
// IDA: SetPlayerMagic (0x00444A80)
void __cdecl SetPlayerMagic(CHARACTER* c) {
    if (c == 0) return;
    short entityType = AsCharacter(c)->Object.Type;
    if (entityType != 0x186) {
        int action;
        if ((UINT)AsCharacter(c)->SwordCount % 3 == 0) {
            action = 3;
        } else {
            action = 4;
        }
        // SetAction(entity, action) — SetAction
        SetAction(AsObject(c), action);
        *(char *)&AsCharacter(c)->SwordCount = *(char *)&AsCharacter(c)->SwordCount + 1;
        return;
    }
    // Special entity type 0x186: SetAttackSpeed then class-based action
    SetAttackSpeed();  // SetAttackSpeed
    short charClass = AsCharacter(c)->Helper.Type;
    if ((charClass == 0x332 || charClass == 0x333) && *(char *)&AsCharacter(c)->SafeZone == '\0') {
        SetAction(AsObject(c), 0x5b);
        return;
    }
    if ((AsCharacter(c)->Class & 7) == 2) {
        SetAction(AsObject(c), 0x56);
        return;
    }
    int r = rand();
    UINT v = r & 0x80000001;
    if ((int)v < 0) {
        v = (v - 1 | 0xFFFFFFFE) + 1;
    }
    SetAction(AsObject(c), (int)(v + 0x52));
}

// SetPlayerShock @ 0x00444B60 — SetPlayerShock(DWORD c, int Hit)
// Reproduce la reacción de "me pegaron" (anim 130 para el jugador, anim 5 para los monstruos) más
// a hit-grunt sound (PlayBuffer). Port FIEL desde IDA decompile (546 bytes).
//
// El parche `IgnoreRandomStuck` del DLL companion (Patchs.cpp:291) saltea el
// *shock aleatorio del 50%* que se tira en ReceiveAttackDamage cuando la
// entidad es el jugador (tipo 390) — ése es un arreglo de gameplay, no de esta
// función. Los llamadores que quieran el comportamiento IgnoreRandom deberían
// gatear con `*(WORD*)(c+2) != 390` antes de llamar.
//
// Layout de la entidad (CHARACTER / OBJECT): Entity/EntityTypes.h.
// Forward decls (signatures match functions.h / existing impls — return type
// de SetAction en algunos headers es `void*`, así que delegamos vía el global
// header rather than re-declaring locally).

// IDA: SetPlayerShock (0x00444B60)
void __cdecl SetPlayerShock(CHARACTER* c, int Hit)
{
    if (!c) return;
    if (AsCharacter(c)->Dead) return;            // already dead
    short v2 = AsCharacter(c)->Helper.Type;
    if (v2 == 818 || v2 == 819) return;      // mount-skip
    BYTE v3 = AsCharacter(c)->Object.CurrentAction;
    if (v3 == 62 || v3 == 63 || Hit <= 0) return; // dying anim or no damage

    short etype = AsCharacter(c)->Object.Type;
    if (etype == 390) {
        // Player: shock anim, clear alive flag
        (void)SetAction(AsObject(c), 130);
        AsCharacter(c)->Movement = 0;
    } else if (v3 < 3 || v3 > 4) {
        // Monstruos/NPCs (que no estén en las anims de caminar/correr 3-4): anim de shock genérica
        (void)SetAction(AsObject(c), 5);
    }

    // Sonido: sólo cuando no está a mitad de una animación (frame == 0)
    if (AsCharacter(c)->Object.AnimationFrame == 0.0f) {
        if (etype == 390) {
            int sub = AsCharacter(c)->Object.SubType;
            if (sub < 206 || sub > 208) {
                if ((AsCharacter(c)->Class & 7) == 2) {
                    // Swimming: alternate splash sound 79 or 80
                    int v7 = rand() % 2;
                    PlayBuffer(v7 + 79, AsObject(c), 0);
                    goto label_26;
                }
                int v6 = rand() % 3 + 75;     // generic player hit grunt
                PlayBuffer(v6, AsObject(c), 0);
                goto label_26;
            }
        }
        int v8 = AsCharacter(c)->Object.SubType;
        if (v8 >= 206 && v8 <= 208) {
            PlayBuffer(93, AsObject(c), 0);           // Lorencia skeleton-NPC hit sound
            goto label_26;
        }
        if (etype != 284) {
            // Monster-table sound lookup: Models[etype].Sound[rand()%2]
            const BYTE* modelsBase = reinterpret_cast<const BYTE*>(ModelsBase);
            const short* sndTbl = reinterpret_cast<const short*>(modelsBase + BMD_STRIDE * etype + 174 + BMD_FIELD_SHIFT);
            if ((unsigned short)*sndTbl != 0xFFFF) {
                int v6 = sndTbl[rand() % 2] + 170;
                PlayBuffer(v6, AsObject(c), 0);
            }
        }
    }
label_26:
    // Special case: monster type 331 — shower of sparkles around victim
    if (etype == 331) {
        for (int i = 5; i > 0; --i) {
            // 50% chance per spark
            unsigned r = (unsigned)rand() & 0x80000001u;
            bool fire = (r == 0) || (((int)r < 0) && (((char)r - 1) | (int)0xFFFFFFFE) == -1);
            if (fire) {
                int v12 = rand() % 128;
                float pos[3];
                pos[0] = (float)(v12 - 64) + AsCharacter(c)->Object.Position[0];
                pos[1] = AsCharacter(c)->Object.Position[1];
                pos[2] = (float)(rand() % 50) + AsCharacter(c)->Object.Position[2] + 200.0f;
                Particle_Spawn(1221, pos, c->Object.Angle, c->Object.Light, 0, 1.0f, 0);
            }
        }
        PlayBuffer(105, 0, 0);
    }
}

// IDA: FindCharacterIndex (0x0045AC80)
// Devuelve el índice de slot 0-399, o 400 si no lo encontró.
int __cdecl FindCharacterIndex(int param_1)
{
    char *pcVar2 = (char*)(uintptr_t)CharactersClient;
    for (int iVar1 = 0; iVar1 <= 399; iVar1++, pcVar2 += CHARACTER_STRIDE) {
        if (*pcVar2 != '\0' && *(short*)&((CHARACTER*)(uintptr_t)(pcVar2))->Key == (short)param_1)
            return iVar1;
    }
    return 400;
}

// IDA: ChangeCharacterExt (0x0045C8C0)
// Decodes a 10-byte CharSet[] payload (helmet/armor/pants/gloves/boots type+level packed bits) and
// escribe campos WORD/BYTE repartidos por el slot de entidad en +624..+651 (slots de cabeza/alas) y
// +504..+603 (5 body parts × 24-byte stride: type, lvl, exc-flag).
// Side effects:
//   • DeleteBug(c)       — limpia las mariposas de FX de clase viejas atadas al personaje
//   • CreateBug(...)     — spawn new wing FX (type 816/195/267/819) per Equipment[4]&3
//   • SetCharacterScale  — recompute height/weight after equipment changes
// Guard: sólo corre cuando la clase de la entidad (+2) == 390 (jugador). 0xFF en un slot de equipo = "vacío"
// (writes -1/0 sentinel). Bit-pattern (Equipment[2/3/4]>>4) + ((Equipment[8] >> N) & 1) == 31
// indica un set "antiguo/especial", que usa entity+444 (el nibble de skin de clase) como ID de sprite.
// Ported verbatim from IDA reference 0045C8C0_ChangeCharacterExt.c.
// IDA: ChangeCharacterExt (0x0045C8C0)
void __cdecl ChangeCharacterExt(int Key, BYTE *Equipment) {
    // CharactersClient guarda la dirección base del array de entidades como entero.
    // 916 (0x394) = entity stride. Slot at CharactersClient + 916*Key.
    intptr_t c = CharactersClient + CHARACTER_STRIDE * Key;
    if (*(WORD *)&AsCharacter(c)->Object.Type != 390) return;
    // 0.97.20: el CharSet sólo lleva vanilla; el único agregado que viaja es
    // el ala custom (más abajo).
    gContentCatalog.ClearEntityParts((const void*)(uintptr_t)c);

    // Helmet (slot 0)
    if (Equipment[0] == 0xFF) {
        *(WORD *)&AsCharacter(c)->Weapon[0].Type = (WORD)-1;
        AsCharacter(c)->Weapon[0].Option1 = 0;
    } else {
        *(WORD *)&AsCharacter(c)->Weapon[0].Type = (WORD)(Equipment[0] + 400);
    }
    // Armor (slot 1)
    BYTE Type = Equipment[1];
    if (Type == 0xFF) {
        *(WORD *)&AsCharacter(c)->Weapon[1].Type = (WORD)-1;
        AsCharacter(c)->Weapon[1].Option1 = 0;
    } else {
        *(WORD *)&AsCharacter(c)->Weapon[1].Type = (WORD)(Type + 400);
    }
    // Right-hand weapon (slot at +672 / 0x2A0)
    if (((Equipment[4] >> 2) & 3) == 3) {
        if ((Equipment[8] & 7) != 0) {
            *(WORD *)&AsCharacter(c)->Wing.Type = (WORD)((Equipment[8] & 7) + 786);
        } else {
            *(WORD *)&AsCharacter(c)->Wing.Type = (WORD)-1;
            AsCharacter(c)->Wing.Option1 = 0;
        }
    } else if ((Equipment[8] & 7) != 0) {
        // DESVIACION (DLL CustomWingChangeCharacterExt, ahora catálogo
        // 0.97.20): con los bits del ala vanilla en 0..2, Equipment[8] & 7 es
        // el índice + 1 del ala custom (ObjectManager del server).
        const int wingItem = gContentCatalog.GetWingItem((Equipment[8] & 7) - 1);
        if (wingItem >= 0) {
            *(WORD *)&AsCharacter(c)->Wing.Type = (WORD)ItemEntityModel(wingItem);
            gContentCatalog.SetEntityPart((const void*)(uintptr_t)c, 7, wingItem);
        } else {
            *(WORD *)&AsCharacter(c)->Wing.Type = (WORD)-1;
            AsCharacter(c)->Wing.Option1 = 0;
        }
    } else {
        *(WORD *)&AsCharacter(c)->Wing.Type = (WORD)(((Equipment[4] >> 2) & 3) + 784);
    }

    // Wings: clear class-FX, then spawn type-specific
    DeleteBug(c);  // DeleteBug
    Type = Equipment[4] & 3;
    if (Type == 3) {
        if ((Equipment[9] & 1) == 1) {
            *(WORD *)&AsCharacter(c)->Helper.Type = 819;
            float* pos = (float*)(c + 16);
            CreateBug(267, (void*)pos, (void*)(uintptr_t)c, 0);
        } else {
            *(WORD *)&AsCharacter(c)->Helper.Type = (WORD)-1;
            AsCharacter(c)->Helper.Option1 = 0;
        }
    } else {
        *(WORD *)&AsCharacter(c)->Helper.Type = (WORD)(Type + 816);
        float* pos = (float*)(c + 16);
        if (Type == 0) {
            CreateBug(816, (void*)pos, (void*)(uintptr_t)c, 0);
        } else if (Type == 2) {
            CreateBug(195, (void*)pos, (void*)(uintptr_t)c, 0);
        } else if (Type == 3) {
            // inalcanzable — ya se atrapó arriba; se deja por paridad con IDA
            CreateBug(267, (void*)pos, (void*)(uintptr_t)c, 0);
        }
    }

    // 19-bit packed level field (Equipment[5..7] bigendian)
    int Level = Equipment[7] + ((Equipment[6] + (Equipment[5] << 8)) << 8);
    AsCharacter(c)->Weapon[0].Level = (BYTE)LevelConvert(Equipment[7] & 7);          // weapon[0] exc lvl
    AsCharacter(c)->Weapon[1].Level = (BYTE)LevelConvert((Level >> 3) & 7);          // weapon[1] exc lvl
    char Change = *(char *)&AsCharacter(c)->Change;  // class change flag
    AsCharacter(c)->Wing.Level = 0;
    AsCharacter(c)->Helper.Level = 0;
    if (Change) return;  // class-changed chars get default body parts; skip detailed slots

    // 5 body-part slots at c+504, +528, +552, +576, +600 (stride 24)
    {
        short v7 = Equipment[2] >> 4;
        if ((BYTE)v7 + 16 * (Equipment[8] >> 7) == 31) {
            BYTE v8 = AsCharacter(c)->Class;
            v7 = v8 >> 3;
            *(WORD *)&AsCharacter(c)->BodyPart[1].Type = (WORD)((v8 & 7) + 4 * (BYTE)v7 + 912);
        } else {
            v7 = (BYTE)v7 + 16 * (Equipment[8] >> 7);
            *(WORD *)&AsCharacter(c)->BodyPart[1].Type = (WORD)((BYTE)v7 + 624);
        }
    }
    {
        short v9 = Equipment[2] & 0xF;
        if ((BYTE)v9 + 16 * ((Equipment[8] & 0x40) != 0) == 31) {
            BYTE b = AsCharacter(c)->Class;
            *(WORD *)&AsCharacter(c)->BodyPart[2].Type = (WORD)((b & 7) + 4 * (b >> 3) + 919);
        } else {
            v9 = (BYTE)v9 + 16 * ((Equipment[8] & 0x40) != 0);
            *(WORD *)&AsCharacter(c)->BodyPart[2].Type = (WORD)((BYTE)v9 + 656);
        }
    }
    {
        char v10 = Equipment[3] >> 4;
        if (v10 + 16 * ((Equipment[8] & 0x20) != 0) == 31) {
            BYTE b = AsCharacter(c)->Class;
            *(WORD *)&AsCharacter(c)->BodyPart[3].Type = (WORD)((b & 7) + 4 * (b >> 3) + 926);
        } else {
            *(WORD *)&AsCharacter(c)->BodyPart[3].Type = (WORD)((BYTE)(v10 + 16 * ((Equipment[8] & 0x20) != 0)) + 688);
        }
    }
    {
        char v11 = Equipment[3] & 0xF;
        if (v11 + 16 * ((Equipment[8] & 0x10) != 0) == 31) {
            BYTE b = AsCharacter(c)->Class;
            *(WORD *)&AsCharacter(c)->BodyPart[4].Type = (WORD)((b & 7) + 4 * (b >> 3) + 933);
        } else {
            *(WORD *)&AsCharacter(c)->BodyPart[4].Type = (WORD)((BYTE)(v11 + 16 * ((Equipment[8] & 0x10) != 0)) + 720);
        }
    }
    {
        char v12 = Equipment[4] >> 4;
        if (v12 + 16 * ((Equipment[8] & 8) != 0) == 31) {
            BYTE b = AsCharacter(c)->Class;
            *(WORD *)&AsCharacter(c)->BodyPart[5].Type = (WORD)((b & 7) + 4 * (b >> 3) + 940);
        } else {
            *(WORD *)&AsCharacter(c)->BodyPart[5].Type = (WORD)((BYTE)(v12 + 16 * ((Equipment[8] & 8) != 0)) + 752);
        }
    }
    AsCharacter(c)->BodyPart[1].Level = (BYTE)LevelConvert((Level >> 6) & 7);
    AsCharacter(c)->BodyPart[2].Level = (BYTE)LevelConvert((Level >> 9) & 7);
    AsCharacter(c)->BodyPart[3].Level = (BYTE)LevelConvert((Level >> 12) & 7);
    AsCharacter(c)->BodyPart[4].Level = (BYTE)LevelConvert((Level >> 15) & 7);
    AsCharacter(c)->BodyPart[5].Level = (BYTE)LevelConvert((Level >> 18) & 7);
    AsCharacter(c)->BodyPart[1].Option1 = Equipment[9] >> 7;
    AsCharacter(c)->BodyPart[2].Option1 = (Equipment[9] & 0x40) != 0;
    AsCharacter(c)->BodyPart[3].Option1 = (Equipment[9] & 0x20) != 0;
    AsCharacter(c)->BodyPart[4].Option1 = (Equipment[9] & 0x10) != 0;
    AsCharacter(c)->BodyPart[5].Option1 = (Equipment[9] & 8) != 0;
    AsCharacter(c)->Weapon[0].Option1 = (Equipment[9] & 4) != 0;
    AsCharacter(c)->Weapon[1].Option1 = (Equipment[9] & 2) != 0;
    SetCharacterScale(AsCharacter(c));
}

// Object_SpawnAmbientFX @ 0x0046C7F0 — Object_SpawnAmbientFX(kind, o, dx, dy, dz)
// Port FIEL de IDA `sub_46C7F0`. Es el spawner de fuego/humo de los objetos
// del mundo: lo llama `MoveObjects` (0x4FDC00) para los braseros, la forja del
// herrero, las chimeneas y los faroles.
//
//   kind 0 → llama de fuego: partícula 1195 (subtipo aleatorio 0..3, 50% de
//            las veces) + `AddTerrainLight` con tinte naranja (radio 4).
//   kind 1 → HUMO: partícula 1220, subtipo 0, 50% de las veces.
//   kind 2 → HUMO: partícula 1220, subtipo 2, 50% de las veces.
//
// (dx,dy,dz) es un desplazamiento LOCAL que se rota por los ángulos del objeto
// (`o+28`) — así el efecto sale del punto correcto del modelo (la boca de la
// chimenea, la punta del farol). Luego se le suma la posición del objeto
// (`o+16`) y un jitter de ±8 por eje.
void __cdecl Object_SpawnAmbientFX(int param_1, OBJECT* object, float param_3, float param_4, float param_5) {
    // IDA 0x0046C7F0: a2 es la base del objeto; sus ángulos empiezan en a2+7.
    float *a2 = reinterpret_cast<float*>(object);
    if (!a2) return;

    float *v5 = a2 + 7;          // o+28  = Angle[3]
    float in2[3][4];
    AngleMatrix(v5, in2);

    float in1[3] = { param_3, param_4, param_5 };
    float out[3];
    Vector_Rotate(in1, (float *)in2, out);      // VectorRotate

    out[0] += a2[4];             // o+16 = Position[0]
    out[1] += a2[5];
    out[2] += a2[6];
    out[0] += (float)(rand() % 16 - 8);
    out[1] += (float)(rand() % 16 - 8);
    out[2] += (float)(rand() % 16 - 8);

    if (param_1 == 0) {
        float v10 = (float)(rand() % 6 + 6) * 0.1f;
        float Light[3] = { v10, v10 * 0.60000002f, v10 * 0.40000001f };
        if ((rand() % 2) == 0)
            Particle_Spawn(1195, out, v5, Light, rand() % 4, 1.0f, 0);
        AddTerrainLight(out[0], out[1], (float*)Light, 4, (float*)PrimaryTerrainLight[0]);
    } else if (param_1 == 1) {
        if ((rand() % 2) == 0)
            Particle_Spawn(1220, out, v5, a2 + 58, 0, 1.0f, 0);   // o+232 = Light
    } else if (param_1 == 2) {
        if ((rand() % 2) == 0)
            Particle_Spawn(1220, out, v5, a2 + 58, 2, 1.0f, 0);
    }
}

// CheckSprites @ 0x00479790 — Effect_UpdateAll
// Marca todos los slots activos del pool de personajes/efectos (EffectPoolArray, stride 0x1BC)
// para el tick de render, poniendo el byte [+0x160] = 1 en cada entrada activa (flag de activo distinto de cero).
// Se llama una vez por frame antes del loop de render, para que cada slot se procese exactamente una vez.
void CheckSprites(void)
{
    char *pcVar1 = EffectPoolArray;
    for (int i = 0; i < kSpritePoolSize; ++i, pcVar1 += OBJECT_STRIDE) {
        if (*pcVar1 != '\0')
            pcVar1[EntityOffset(0x160)] = '\x01';
    }
}

// BuxConvert_0 @ 0x00479910 — XOR-cipher buffer in-place (3-byte key: FC CF AB)
void __cdecl BuxConvert_0(void* buffer, int len) {
    BYTE* buf = static_cast<BYTE*>(buffer);
    for (int i = 0; i < len; i++)
        *(BYTE *)(buf + i) ^= (BYTE)BuxConvertXorKeyA[i % 3];
}

// sub_47DAE0 @ 0x0047DAE0 (618 bytes) — Stats_CalcMagicDmgRange.
// Calcula el daño mágico mínimo/máximo en this[+70]/this[+72]:
//   min = Energy/9
//   max = Energy>>2 (= Energy/4)
//   + el special 61 de las Alas (this+1012) (escalado por durabilidad)
//   + el special 60 (o 61 para wand=31) de WeaponL (this+536) — escalado por durabilidad
//   + special 75 (flat add) on WeaponL
//   + special 76 (percent +2%) on WeaponL
//   + el special 75 + el special 76 (2%) del Ring1 (this+1148)
const ITEM* __cdecl Stats_CalcMagicDmgRange(BYTE* param_1) {
    // DESVIACION MuEmu F3/E1: fórmula local sólo sin cálculo recibido.
    if (gServerCharacterStats.Apply((void*)param_1)) return 0;
    unsigned short energy = *(unsigned short*)(param_1 + 26);
    unsigned short *minPtr = (unsigned short*)(param_1 + 70);
    unsigned short *maxPtr = (unsigned short*)(param_1 + 72);
    *minPtr = energy / 9;
    *maxPtr = energy >> 2;

    BYTE* itemRing1 = param_1 + 1148;
    BYTE* weaponL = param_1 + 536;

    // Wings (this+1012) magic damage bonus, durability scaled
    short wingsType = *(short*)(param_1 + 1012);
    if (wingsType != -1) {
        ITEM_ATTRIBUTE* attr = &((ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase)[wingsType];
        float durP = CalcDurabilityPercent(*(unsigned char*)(param_1 + 1038),
                                           attr->Durability,
                                           *(int*)(param_1 + 1016), 0);
        unsigned short minBonus = 0, maxBonus = 0;
        PlusSpecial(&minBonus, 61, AsItem((param_1 + 1012)));
        PlusSpecial(&maxBonus, 61, AsItem((param_1 + 1012)));
        unsigned short minRed = (unsigned short)((double)minBonus * (double)durP);
        unsigned short maxRed = (unsigned short)((double)maxBonus * (double)durP);
        *minPtr += minBonus - minRed;
        *maxPtr += maxBonus - maxRed;
    }

    // WeaponL (this+536) magic damage bonus
    if (*(unsigned short*)weaponL != 0xFFFF) {
        unsigned char dur = AsItem(weaponL)->Durability;
        if (dur != 0) {
            short type = *(short*)weaponL;
            ITEM_ATTRIBUTE* attr = &((ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase)[type];
            float durP = CalcDurabilityPercent(dur, attr->Durability,
                                               AsItem(weaponL)->Level,
                                               AsItem(weaponL)->Option1);
            int specId = (type == 31) ? 60 : 61;  // Wand uses special 60
            unsigned short minBonus = 0, maxBonus = 0;
            PlusSpecial(&minBonus, specId, AsItem(weaponL));
            PlusSpecial(&maxBonus, specId, AsItem(weaponL));
            *minPtr += (unsigned short)(minBonus - (unsigned short)((double)minBonus * (double)durP));
            *maxPtr += (unsigned short)(maxBonus - (unsigned short)((double)maxBonus * (double)durP));
            PlusSpecial(minPtr, 75, AsItem(weaponL));
            PlusSpecial(maxPtr, 75, AsItem(weaponL));
            PlusSpecialPercent((short*)minPtr, 76, AsItem(weaponL), 2);
            PlusSpecialPercent((short*)maxPtr, 76, AsItem(weaponL), 2);
        }
    }

    // Ring1 (this+1148) magic damage bonus
    if (*(unsigned short*)itemRing1 != 0xFFFF) {
        if (*(unsigned char*)(itemRing1 + 26) != 0) {
            PlusSpecial(minPtr, 75, AsItem(itemRing1));
            PlusSpecial(maxPtr, 75, AsItem(itemRing1));
            PlusSpecialPercent((short*)minPtr, 76, AsItem(itemRing1), 2);
            return PlusSpecialPercent((short*)maxPtr, 76, AsItem(itemRing1), 2);
        }
    }
    return AsItem(itemRing1);
}

// IDA: CHARACTER_MACHINE::GetMagicSkillDamage (0x0047E4F0).  Fuera del ruido
// anti-tamper (que descifra el registro de SkillAttribute; el nuestro ya esta en
// claro): el dano del skill es el BYTE +0x21 del registro de 40 bytes, y se suma
// al rango magico de CHARACTER_MACHINE (+70 / +72); el maximo lleva +50%.
void __cdecl GetMagicSkillDamage(const BYTE* This, int iType, int* piMinDamage, int* piMaxDamage)
{
    const BYTE damage = (BYTE)SkillAttribute.Raw[40 * (iType & 0xFF) + 0x21];
    *piMinDamage = damage + *(unsigned short*)(This + 70);
    *piMaxDamage = (damage >> 1) + damage + *(unsigned short*)(This + 72);
}

// sub_47DD50 @ 0x0047DD50 (39 bytes) — Stats_CalcAddStrength (or similar).
// Computes a derived stat from CharacterMachine fields:
//   this[29] = 5*this[7] + (this[10] >> 2) + (this[11] * 3) / 2
// donde this es un puntero WORD; los offsets +14, +20, +22 y +58 van en bytes.
int __cdecl Stats_CalcAddStrength(short *param_1) {
    // DESVIACION MuEmu F3/E1: fórmula local sólo sin cálculo recibido.
    if (gServerCharacterStats.Apply((void*)param_1)) return 0;
    int v = 5 * (unsigned short)param_1[7]
          + ((unsigned short)param_1[10] >> 2)
          + ((unsigned short)param_1[11] * 3) / 2;
    param_1[29] = (short)v;
    return v;
}

// IDA: CHARACTER_MACHINE::CalculateAttackSpeed (0x0047DD80)
// CHARACTER_MACHINE::CalculateAttackSpeed @ 0x0047DD80 (598 bytes).
// Calcula la velocidad de ataque/magia en this[+0x38] / this[+0x44] (o +56/+68
// for non-class-1/2/3 = elf/etc).
//   Formulas based on (CharAttribute[+11] & 7) class:
//     class 2 (Wizard): atk = Dex/50, mag = Dex/50
//     class 1/3 (DK/MG): atk = Dex/15, mag = Dex/20
//     el resto: atk = (this+22)/20, mag = (this+22)/10
//   Después los bonus de velocidad de arma de WeaponL/R (slots 0/1).
//   Pants (slot 5 = this+876) speed bonus.
//   Flag de estado (this+40 bit 0): +20 a los dos.
//   PlusSpecial(77) on WeaponL/R, Ring1, Helmet/byte 1080.
int __cdecl CalculateAttackSpeed(BYTE* param_1) {
    // DESVIACION MuEmu F3/E1: fórmula local sólo sin cálculo recibido.
    if (gServerCharacterStats.Apply((void*)param_1)) return 0;
    const BYTE* charAttr = static_cast<const BYTE*>(CharacterAttributePtr);
    if (!charAttr) return 0;
    int charClass = *(unsigned char*)(charAttr + 11) & 7;

    unsigned short *atkPtr;
    unsigned short *magPtr;
    if (charClass == 2) {
        atkPtr = (unsigned short*)(param_1 + 0x38);
        magPtr = (unsigned short*)(param_1 + 0x44);
        unsigned short dex = *(unsigned short*)(param_1 + 0x16);
        *atkPtr = dex / 50;
        *magPtr = dex / 50;
    } else if (charClass == 1 || charClass == 3) {
        atkPtr = (unsigned short*)(param_1 + 0x38);
        magPtr = (unsigned short*)(param_1 + 0x44);
        unsigned short dex = *(unsigned short*)(param_1 + 0x16);
        *atkPtr = dex / 15;
        *magPtr = dex / 20;
    } else {
        atkPtr = (unsigned short*)(param_1 + 56);
        magPtr = (unsigned short*)(param_1 + 68);
        unsigned short v = *(unsigned short*)(param_1 + 22);
        *atkPtr = v / 20;
        *magPtr = v / 10;
    }

    BYTE* weaponR = param_1 + 604;  // WeaponR
    BYTE* weaponL = param_1 + 536;  // WeaponL
    BYTE* pants   = param_1 + 876;  // Pants

    // Skip ItemPickedFlag/pPickedItem hover preview for non-runtime simplicity.

    bool weaponLValid = false, weaponRValid = false, pantsValid = false;
    if (*(unsigned char*)(weaponL + 26)) {
        short t = *(short*)weaponL;
        if (t != 135 && t != 143 && t >= 0 && t < 192) weaponLValid = true;
    }
    if (*(unsigned char*)(weaponR + 26)) {
        short t = *(short*)weaponR;
        if (t != 135 && t != 143 && t >= 0 && t < 192) weaponRValid = true;
    }
    if (*(unsigned char*)(pants + 26) && *(unsigned short*)pants != 0xFFFF) {
        pantsValid = true;
    }

    int magBonus = 0;
    if (weaponLValid) {
        if (weaponRValid) {
            *atkPtr += (*(unsigned char*)(weaponL + 22) + *(unsigned char*)(weaponR + 22)) / 2;
            magBonus = (*(unsigned char*)(weaponL + 22) + *(unsigned char*)(weaponR + 22)) / 2;
        } else {
            *atkPtr += *(unsigned char*)(weaponL + 22);
            magBonus = *(unsigned char*)(weaponL + 22);
        }
        *magPtr += (unsigned short)magBonus;
    } else if (weaponRValid) {
        *atkPtr += *(unsigned char*)(weaponR + 22);
        magBonus = *(unsigned char*)(weaponR + 22);
        *magPtr += (unsigned short)magBonus;
    }

    if (pantsValid) {
        *atkPtr += *(unsigned char*)(pants + 22);
        *magPtr += *(unsigned char*)(pants + 22);
    }

    if ((*(unsigned char*)(param_1 + 40) & 1) != 0) {
        *atkPtr += 20;
        *magPtr += 20;
    }

    PlusSpecial(atkPtr, 77, AsItem((param_1 + 536)));
    PlusSpecial(magPtr, 77, AsItem((param_1 + 536)));
    PlusSpecial(atkPtr, 77, AsItem((param_1 + 604)));
    PlusSpecial(magPtr, 77, AsItem((param_1 + 604)));
    PlusSpecial(atkPtr, 77, AsItem((param_1 + 1148)));
    PlusSpecial(magPtr, 77, AsItem((param_1 + 1148)));
    BYTE* helm = param_1 + 1080;
    PlusSpecial(atkPtr, 77, AsItem(helm));
    PlusSpecial(magPtr, 77, AsItem(helm));
    return 0;
}

// sub_47DFE0 @ 0x0047DFE0 (369 bytes) — Stats_CalcDefense.
// Calcula el stat de defensa en this[+76]:
//   class==2 (Wizard): defense = Vit/4 (this[+22]>>2)
//   else: defense = Vit/3
//   + el Escudo (this+604), con la defensa escalada por durabilidad
//   + los bonus porcentuales de cada slot de equipo (special 70)
const ITEM* __cdecl Stats_CalcDefense(BYTE* param_1) {
    // DESVIACION MuEmu F3/E1: fórmula local sólo sin cálculo recibido.
    if (gServerCharacterStats.Apply((void*)param_1)) return 0;
    const BYTE* charAttr = static_cast<const BYTE*>(CharacterAttributePtr);
    if (!charAttr) return 0;
    int charClass = *(unsigned char*)(charAttr + 11) & 7;

    unsigned short *defPtr = (unsigned short*)(param_1 + 76);
    if (charClass == 2) {
        *defPtr = (unsigned short)(*(unsigned short*)(param_1 + 22) >> 2);
    } else {
        *defPtr = (unsigned short)(*(unsigned short*)(param_1 + 22) / 3);
    }

    short v3 = *(short*)(param_1 + 0x25C);  // WeaponR/Shield item type
    if (v3 != -1) {
        unsigned char dur = *(unsigned char*)(param_1 + 0x276);  // escudo +26: Durability (CharacterMachine, no CHARACTER)
        if (dur != 0) {
            unsigned char maxDur = ((ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase)[v3].Durability;
            int level = *(int *)(param_1 + 0x260);  // escudo +4: Level
            unsigned char opt = *(unsigned char*)(param_1 + 631);
            float durP = CalcDurabilityPercent(dur, maxDur, level, opt);
            unsigned char defenseBase = *(unsigned char*)(param_1 + 0x26C);
            unsigned short reduction = (unsigned short)((double)defenseBase * (double)durP);
            *defPtr += defenseBase - reduction;

            // Shield "Plus Defense" special (62)
            unsigned short Value = 0;
            PlusSpecial(&Value, 62, AsItem((param_1 + 604)));
            *defPtr += (unsigned short)(Value - (unsigned short)((double)Value * (double)durP));

            PlusSpecialPercent((short*)defPtr, 70, AsItem(param_1 + 604), 10);
        }
    }
    // Apply percent defense bonuses from all equipment slots
    PlusSpecialPercent((short*)defPtr, 70, AsItem(param_1 + 672), 10);  // Pendant
    PlusSpecialPercent((short*)defPtr, 70, AsItem(param_1 + 740), 10);  // Armor
    PlusSpecialPercent((short*)defPtr, 70, AsItem(param_1 + 808), 10);  // Pants
    PlusSpecialPercent((short*)defPtr, 70, AsItem(param_1 + 876), 10);  // Gloves
    PlusSpecialPercent((short*)defPtr, 70, AsItem(param_1 + 944), 10);  // Boots
    PlusSpecialPercent((short*)defPtr, 70, AsItem(param_1 + 1284), 10);  // Necklace
    return PlusSpecialPercent((short*)defPtr, 70, AsItem(param_1 + 1216), 10);  // Ring2
}

// sub_47E160 @ 0x0047E160 (383 bytes) — Stats_CalcCritBase / DefRate.
// Calcula el stat de tasa de defensa en this[+78]:
//   class 0 (Knight): Vit/4   (>>2)
//   class 1 (DK?):    Vit/3
//   class 2 (Wiz):    Vit/10
//   class 3+ (DL?):   Vit/5
// Then iterates 7 equipment slots checking durability-scaled rate bonus.
// Más un +5% / +10% si g_bAddDefense y EquipmentLevelSet == 10/11.
int __cdecl Stats_CalcDefenseRate(BYTE* param_1) {
    // DESVIACION MuEmu F3/E1: fórmula local sólo sin cálculo recibido.
    if (gServerCharacterStats.Apply((void*)param_1)) return 0;
    const BYTE* charAttr = static_cast<const BYTE*>(CharacterAttributePtr);
    if (!charAttr) return 0;
    int charClass = *(unsigned char*)(charAttr + 11) & 7;
    unsigned short vit = *(unsigned short*)(param_1 + 22);

    int v4;
    if (charClass == 2)       v4 = vit / 10;
    else if (charClass == 1)  v4 = vit / 3;
    else if (charClass != 0)  v4 = vit / 5;
    else                       v4 = vit >> 2;
    *(short*)(param_1 + 78) = (short)v4;

    int totalReduction = 0;
    for (int i = 1; i <= 7; ++i) {
        BYTE* slotPtr = param_1 + 68 * i;
        if (*(unsigned char*)(slotPtr + 562)) {  // slot's [+26] = 0x22A; 8*68+0x22 hmm let me recalc
            unsigned int v7 = Item_GetDefenseWithSpecial(0, (short*)(slotPtr + 536));
            ITEM_ATTRIBUTE* v8 = &((ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase)[*(short*)&((CHARACTER*)(uintptr_t)(slotPtr))->BodyPart[2].AnimationFrame];
            float durP;
            if (i == 7) {
                durP = CalcDurabilityPercent(*(unsigned char*)(param_1 + 1038),
                                             v8->Durability,
                                             *(int*)(param_1 + 1016), 0);
            } else {
                durP = CalcDurabilityPercent(*(unsigned char*)(slotPtr + 562),
                                             v8->Durability,
                                             *(int*)&((CHARACTER*)(uintptr_t)(slotPtr))->BodyPart[2].PriorAnimationFrame,
                                             *(unsigned char*)(slotPtr + 563));
            }
            int reduction = (int)((double)(unsigned short)v7 * (double)durP);
            totalReduction += (int)v7 - reduction;
        }
    }
    *(short*)(param_1 + 78) += (short)totalReduction;

    // Bonus de set completo (IDA L68-83). g_bAddDefense la escribe CheckFullSet
    // (0x451B20); EquipmentLevelSet es el MIN level de las 5 piezas del set.
    short defBefore = *(short*)(param_1 + 78);   // DEFRATE probe
    if (g_bAddDefense) {
        double v11 = 0.0;
        if (EquipmentLevelSet == 10)      v11 = 0.050000001;
        else if (EquipmentLevelSet == 11) v11 = 0.1;
        *(short*)(param_1 + 78) = (short)(*(short*)(param_1 + 78)
                                          + (int)((double)*(unsigned short*)(param_1 + 78) * v11));
    }

    // ── DEFRATE (temporal): verificación del bonus de set completo del +10/+11.
    // Loguea SÓLO cuando cambia algo, así se ve el antes/después al sacarse una
    // pieza del set. Esperado con set completo +11: bonus=+10%; al sacar una
    // pieza, EquipmentLevelSet cae a 0 y el bonus desaparece.
    {
        static int  s_add = -1, s_els = -1;
        static short s_before = -1, s_after = -1;
        short defAfter = *(short*)(param_1 + 78);
        if (g_bAddDefense != s_add || EquipmentLevelSet != s_els ||
            defBefore != s_before || defAfter != s_after) {
            s_add = g_bAddDefense; s_els = EquipmentLevelSet;
            s_before = defBefore;  s_after = defAfter;
        }
    }
    return *(short*)(param_1 + 78);
}

// sub_47E2E0 @ 0x0047E2E0 (46 bytes) — Stats_CalcExtraOption1.
// Iterates 6 equipment slots (CharacterMachine + 672 .. + 1012, stride 68
// bytes = tamaño de ITEM). Por cada slot con Option1 (byte +26) seteado, llama a
// Item_GetField14 (accesor de item +0x14). Guarda el último resultado válido en
// CharacterMachine + 80 (this[40] si es puntero WORD).
int __cdecl Stats_ExtraOptionEquip6(short *param_1) {
    short *slot = param_1 + 336;  // CharacterMachine + 672 (Pendant)
    short last = 0;
    for (int n = 0; n < 6; ++n) {
        if (*((unsigned char*)slot + 26)) {
            last = Item_GetField14(slot);
            param_1[40] = last;  // CharacterMachine + 80
        }
        slot += 34;  // +68 bytes (next ITEM)
    }
    return (int)(unsigned char)last;
}

// sub_47E310 @ 0x0047E310 (63 bytes) — Stats_CalcExtraOption2.
// Lee el Option1 (byte +26 dentro de ITEM) de los slots de Guantes y Alas. Por cada uno:
//   Guantes (Option1 en +970, ITEM en +944): this+82 = Item_GetField18(guantes)
//   Alas    (Option1 en +1038, ITEM en +1012): this+82 += Item_GetField18(alas)
// Orden: primero los guantes (reemplaza), después las alas (suma).
int __cdecl Stats_ExtraOptionGlovesWings(BYTE* param_1) {
    short v = 0;
    if (*(unsigned char*)(param_1 + 970)) {
        *(short*)(param_1 + 82) = Item_GetField18((short*)(param_1 + 944));
    }
    if (*(unsigned char*)(param_1 + 1038)) {
        v = Item_GetField18((short*)(param_1 + 1012));
        *(short*)(param_1 + 82) += v;
    }
    return (int)(unsigned char)v;
}

// IDA: Terrain_QuadEqual (0x004F9C70), compara cuatro componentes por dirección.
int __cdecl Terrain_QuadEqual(const float* param_1, const float* param_2, int param_3, int param_4) {
    const float* p2 = param_2;
    int iVar1 = 0;
    do {
        float diff = param_1[iVar1] - *p2;
        if (diff < 0.0f) diff = -diff;
        if (MsToSeconds < diff)
            return 0;
        iVar1++;
        p2++;
    } while (iVar1 < 4);
    (void)param_3; (void)param_4;
    return 1;
}

// VectorMA @ 0x004F9CE0 — VectorMA(va, scale, vb, vc): vc = va + scale*vb
// IDA-ported: 3-vector multiply-add (Quake-style).
void __cdecl VectorMA(float *va, float scale, float *vb, float *vc) {
    vc[0] = scale * vb[0] + va[0];
    vc[1] = scale * vb[1] + va[1];
    vc[2] = scale * vb[2] + va[2];
}

// Vec3_Normalize @ 0x004F9D60 — Vec3_Normalize(vec[3])
// Normalises a 3-component float vector in-place.
void __cdecl Vec3_Normalize(float *vec) {
    float len = sqrtf(vec[0]*vec[0] + vec[1]*vec[1] + vec[2]*vec[2]);
    if (len > 0.0f) { vec[0] /= len; vec[1] /= len; vec[2] /= len; }
}

// Collision_SegmentToOBB @ 0x00513260 - test de interseccion SEGMENTO vs OBB por ejes
// separadores (SAT).  El "OBB" son los 12 floats que `Calc_RenderObject` deja en
// `objeto + 0x130` via `sub_4404E0`: centro (box[0..2]) y tres semi-ejes
// (box[3..5], box[6..8], box[9..11]).
//
// IDA prueba SEIS ejes y exige que TODOS solapen:
//     cross(dir, eje0), cross(dir, eje1), cross(dir, eje2), eje0, eje1, eje2
// con `dir = rayTarget - rayOrigin`.  La proyeccion de cada uno la hace
// `sub_5130F0` (AABB_IntersectOBB), que ya estaba portada fiel mas arriba.
bool __cdecl Collision_SegmentToOBB(float *rayOrigin, float *rayTarget, const float *box)
{
    if (!rayOrigin || !rayTarget || !box) return false;

    float dir[3] = { rayTarget[0] - rayOrigin[0],
                     rayTarget[1] - rayOrigin[1],
                     rayTarget[2] - rayOrigin[2] };

    float n0[3], n1[3], n2[3];
    Vec3_Cross(dir, (float *)(box + 3), n0);
    Vec3_Cross(dir, (float *)(box + 6), n1);
    Vec3_Cross(dir, (float *)(box + 9), n2);

    float *axes[6] = { n0, n1, n2,
                       (float *)(box + 3), (float *)(box + 6), (float *)(box + 9) };

    for (int i = 0; i < 6; ++i) {
        if (!AABB_IntersectOBB(axes[i], rayOrigin, rayTarget,
                          box[0], box[1], box[2],
                          box[3], box[4], box[5],
                          box[6], box[7], box[8],
                          box[9], box[10], box[11]))
            return false;
    }
    return true;
}

// Scene_Dispatch.cpp
// Scene_Dispatch @ 0x005274A8
//
// Main per-frame dispatcher. Called from the PeekMessage loop in WinMain.
// Dispatches to the active scene via SceneFlag, then handles keepalive
// re-authentication and anti-tamper obfuscation (HashTable ref-count).
//
// Signature: void __cdecl Scene_Dispatch(HDC param_1)
//
// Globals:
//   SceneFlag  — SceneFlag (dispatch switch)
//   WorldTime  — frame time accumulator
//   LoginBgAnimValue  — login background animation angle
//   g_iNoMouseTime  — keepalive counter (> 0x1f → send re-auth)
//   SocketClientSocket  — socket handle
//   SocketClientSendBuffer  — send buffer (WSAEWOULDBLOCK queue, max 0x2001)
//   SocketClientSendBufferLength  — send buffer byte count
//   EnterKeyPressedFlag  — post-send flag (cleared at end of function)
//   LegacyPacketSerialSend  — packet sequence counter
//   LegacyPacketXorKey16  — 16-byte XOR key for keepalive re-randomization

// (_rand ya está definido como `_rand() rand()` en stdafx.h)
// OpenGL_Release: declared static in WinMain.cpp; forward-declare here
extern void OpenGL_Release(void);

// Same 32-byte XOR key used in login packets

void __cdecl Scene_Dispatch(HDC param_1)
{
    // ── FRAME ANGLE ANIMATION ─────────────────────────────────────────────────
    // Original stored WorldTime * 0.004f into local_41c (unused after);
    // omitted here — same effect, no observable side effect.
    {
        // 0.97k @ 005274A8: the item-level glow pulse is driven directly from
        // WorldTime.  The former intermediary is an unported stub returning 0,
        // which froze LoginBgAnimValue and therefore all +3..+6 item glow colours.
        const float phase = (float)WorldTime * 0.0040000002f;
        LoginBgAnimValue = sinf(phase) * 0.15000001f + 0.60000002f;
    }

    // ── SCENE DISPATCH ────────────────────────────────────────────────────────
    switch (SceneFlag) {
    case 1: Scene_Intro(param_1);    break;
    case 2:
    case 4:
    case 5: Game_MainLoop(param_1);  break;
    case 3: Scene_Loading(param_1);  break;
    }

    // ── KEEPALIVE COUNTER: HASH TABLE REF-COUNT TRACKING ─────────────────────
    // (anti-tamper obfuscation — tracks g_iNoMouseTime via a reference-count table)
    {
        unsigned idx = HashTable_GetIndex(&MAIN_HASH_CLASS, &g_iNoMouseTime);
        if (idx == 0xffffffff) {
            void* node = AntiTamper_HashNode();
            *((BYTE*)node + 4) = 1;
            HashTable_Insert(&MAIN_HASH_CLASS, node, &g_iNoMouseTime);
        }
    }

    // ── RE-AUTH PACKET SEND (when keepalive counter > 0x1f) ──────────────────
    //
    // Desactivado para MuEmu: el 0.97 original manda un re-auth [C3][len][crc
    // payload] crudo por send() (sin el cifrado MuEmu) cuando g_iNoMouseTime
    // pasa de 0x1f (es un ping de GameGuard); MuEmu no lo espera, no lo puede
    // decodificar y cierra el socket. El bookkeeping de hash-table de abajo sigue
    // corriendo (ref-count anti-tamper, inofensivo).
    #if 0
    if (g_iNoMouseTime > 0x1f) {
        // Build a 6-byte re-auth packet: [0xC1, len, 0xF1, b3, b2, b0]
        // Each byte after the header is XOR-encrypted with CNetwork::XorKey.
        BYTE pkt[8];
        pkt[0] = 0xC1;
        pkt[1] = 6;      // packet length
        pkt[2] = 0xF1;   // opcode
        pkt[3] = 3;      // field 3
        pkt[4] = 2;      // field 4
        pkt[5] = 0;      // field 5

        // XOR-encrypt fields 3..5
        for (int i = 3; i < 6; i++) {
            int ki = i & 0x1f;
            pkt[i] ^= CNetwork::XorKey[ki] ^ pkt[i - 1];
        }

        // Append random byte
        pkt[6] = (BYTE)_rand();

        // Sequence counter tracking (anti-tamper)
        {
            unsigned idx2 = HashTable_GetIndex(&MAIN_HASH_CLASS, &LegacyPacketSerialSend);
            if (idx2 == 0xffffffff) {
                void* node = AntiTamper_HashNode();
                *((BYTE*)node + 1) = 1;
                HashTable_Insert(&MAIN_HASH_CLASS, node, &LegacyPacketSerialSend);
            } else {
                BYTE* node = (BYTE*)HashTable_GetNode(&MAIN_HASH_CLASS, &LegacyPacketSerialSend);
                node[1]++;
                if (node[1] < 2)
                    Packet_DecryptByte((BYTE*)&LegacyPacketSerialSend, node);
            }
        }

        // Place seq byte, advance counter
        int seqOff = 1; // ((pkt[0] != 0xC1) ? 1 : 0) + 2 - 1 = 1
        pkt[seqOff] = LegacyPacketSerialSend;
        LegacyPacketSerialSend++;

        // Decrement next seq slot ref-count
        {
            unsigned idx3 = HashTable_GetIndex(&MAIN_HASH_CLASS, &LegacyPacketSerialSend);
            if (idx3 != 0xffffffff) {
                BYTE* node = (BYTE*)HashTable_GetNode(&MAIN_HASH_CLASS, &LegacyPacketSerialSend);
                node[1]--;
                if (node[1] == 0)
                    Packet_EncryptByte(node, &LegacyPacketSerialSend);
            }
        }

        // Compute CRC and send
        int payStart = seqOff;
        int payLen   = 6 - seqOff;
        int crc = CSimpleModulus_Encode(0, pkt + payStart, payLen);

        if (crc < 0x100) {
            // Small packet: [0xC3][total_len][payload...]
            char sbuf[260];
            int  total = crc + 2;
            sbuf[0] = (char)0xC3;
            sbuf[1] = (char)total;
            CSimpleModulus_Encode(reinterpret_cast<BYTE*>(sbuf + 2), pkt + payStart, payLen);
            int sent = 0, rem = total;
            if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
                do {
                    int n = send(SocketClientSocket, sbuf + sent, rem - sent, 0);
                    if (n == -1) {
                        int err = Platform::GetSocket().LastError();
                        if (err == WSAEWOULDBLOCK && (int)(SocketClientSendBufferLength + total) < 0x2001) {
                            memcpy(SocketClientSendBuffer + SocketClientSendBufferLength, sbuf, total);
                            SocketClientSendBufferLength += total;
                        } else {
                            Net_Disconnect(SocketClient);
                        }
                        goto send_done;
                    }
                    if (n == 0) break;
                    if (SocketClientLogPrint) Net_FlushQueue();
                    sent += n; rem -= n;
                } while (rem > 0);
            }
        } else {
            // Large packet: [0xC4][len_hi][len_lo][payload...]
            char lbuf[1028];
            int  total = crc + 3;
            lbuf[0] = (char)0xC4;
            lbuf[1] = (char)((total + ((total >> 31) & 0xff)) >> 8);
            lbuf[2] = (char)total;
            CSimpleModulus_Encode(reinterpret_cast<BYTE*>(lbuf + 3), pkt + payStart, payLen);
            int sent = 0, rem = total;
            if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
                do {
                    int n = send(SocketClientSocket, lbuf + sent, rem - sent, 0);
                    if (n == -1) {
                        int err = Platform::GetSocket().LastError();
                        if (err == WSAEWOULDBLOCK && (int)(SocketClientSendBufferLength + total) < 0x2001) {
                            memcpy(SocketClientSendBuffer + SocketClientSendBufferLength, lbuf, total);
                            SocketClientSendBufferLength += total;
                        } else {
                            Net_Disconnect(SocketClient);
                        }
                        goto send_done;
                    }
                    if (n == 0) break;
                    if (SocketClientLogPrint) Net_FlushQueue();
                    sent += n; rem -= n;
                } while (rem > 0);
            }
        }
send_done:
        OpenGL_Release();
    }
    #endif  // re-auth packet block disabled for MuEmu

    // DESVIACION: en escenas jugables Enter vive hasta el próximo paso SIM;
    // un render sin paso no debe consumir la confirmación de login/selección.
    if (SceneFlag!=2 && SceneFlag!=4 && SceneFlag!=5) EnterKeyPressedFlag = 0;
}

// Scene_EntityLifecycle.cpp


// SaveMacro @ 0x0050F700 -- guarda Data\Macro.txt (10 lineas de hasta 256).
// IDA (0x50F700):
//
//   v1 = fopen(FileName, "wt");
//   v2 = &MacroText;
//   do { fprintf(v1, "%s\n", v2); v2 += 256; } while ((int)v2 < (int)&ItemKey);
//   return fclose(v1);
//
// El bound `&ItemKey` (0x07E109C8) es el final del array: (0x7E109C8 -
// 0x7E0FFC8) / 256 = 10 entradas.  La llaman los tres puntos de salida de
// UI_InGameMenu, al lado de SaveOptionsToServer97k (sub_50F7A0).
//
// Guard propio del port: el original no chequea el fopen y deferencia el NULL.
void __cdecl SaveMacro(const char* map_name)
{
    FILE* fp = Platform::GetFileSystem().Open(map_name, "wt");
    if (!fp) return;
    for (int i = 0; i < 10; ++i)
        fprintf(fp, "%s\n", &MacroText[i * 0x100]);
    fclose(fp);
}

// Preservar los patrones de bits del binario al pasar a campos float.
static void SceneObject_StoreFloatBits(float& value, unsigned int bits)
{
    memcpy(&value, &bits, sizeof(value));
}

// IDA: CreateObject (0x004FF5A0)
// Allocates 0x1BC-byte entity node, zeroes it, links into doubly-linked list
// at DAT_083A021C[cell]/DAT_083A0220[cell] (16x16 grid, 4-DWORD stride).
//
// Cálculo de celda (verbatim contra asm @ 0x4ff5a7):
//   FLD [pos.x]  FMUL [WorldToBucketGridBits]  __ftol  → grid_x
//   FLD [pos.y]  FMUL [WorldToBucketGridBits]  __ftol  → grid_y
//   WorldToBucketGridBits = 6.25e-4f = 1/1600  (cell = 1600 unidades de mundo)
// __ftol usa el modo de redondeo actual (por defecto nearest-even), no
// truncate-toward-zero. Para los mocks del login todos caen en (0,0)/(0,1).
// Rechaza si grid_x<0 || grid_y<0 || grid_x>15 || grid_y>15.
void* __cdecl CreateObject(int param_1, float* param_2, float* param_3, float param_4) {
    // __ftol implementa truncate-toward-zero (semántica de cast C de float→int),
    // no nearest-even: no usar lrintf (diverge en negativos).
    int igx = (int)(param_2[0] * WorldToBucketGrid);
    int igy = (int)(param_2[1] * WorldToBucketGrid);
    if (igx < 0 || igy < 0 || igx > 15 || igy > 15) return nullptr;
    BYTE  bVar4 = (BYTE)((char)igx * 0x10 + (char)igy);
    UINT  uVar2 = (UINT)bVar4;

    UINT* puVar3 = (UINT*)operator_new(sizeof(OBJECT));
    if (!puVar3) return nullptr;
    SceneObjects::Register(puVar3);
    memset(puVar3, 0, sizeof(OBJECT));

    // IDA 0x004FF5A0: insertar al final de la celda correspondiente.
    SceneObjectCell& cell = g_ObjectBucketGrid[uVar2];
    OBJECT& sceneObject = *AsObject(puVar3);
    if (cell.Head == nullptr) {
        sceneObject.ScenePrevious = nullptr;
        sceneObject.SceneNext = nullptr;
        cell.Head = puVar3;
    } else {
        OBJECT* prevTail = AsObject(cell.Tail);
        prevTail->SceneNext = &sceneObject;
        sceneObject.ScenePrevious = prevTail;
        sceneObject.SceneNext = nullptr;
    }
    cell.Tail = puVar3;

    // common initialisation
    // IDA 0x004FF5A0: campos comunes. El contrato se comprueba antes de
    // ampliar pools; los enlaces y la cola por dominio siguen pendientes.
    OBJECT& object = *AsObject(puVar3);
    object.Live = 1;
    object.Visible = 0;
    object.AlphaEnable = 0;
    object.LightEnable = 1;
    object.ContrastEnable = 0;
    object.EnableBoneMatrix = 0;
    object.Type = (short)param_1;
    memcpy(&object.Scale, &param_4, sizeof(object.Scale));
    object.Alpha = object.AlphaTarget = 1.0f;
    object.Velocity = 0.16f;
    object.ShadowScale = 50.0f;
    object.HiddenMesh = -1;
    object.CurrentAction = object.PriorAction = 0;
    object.AnimationFrame = object.PriorAnimationFrame = 0.0f;
    // La cola se interpreta como enlaces únicamente para objetos de escena.
    object.SceneCell = bVar4;
    object.BlendMesh = -1;
    object.BlendMeshLight = 1.0f;
    object.BlendMeshTexCoordU = object.BlendMeshTexCoordV = 0.0f;
    memset(object._unk075 + 3, 0, 4); // Bits de +0x78, sin semántica nueva.
    object.CollisionRange = -30.0f;
    object.Timer = 0.0f;
    // Conservar los bits de los argumentos, incluidos NaN y ceros con signo.
    memcpy(object.Position, param_2, sizeof(object.Position));
    memcpy(object.Angle, param_3, sizeof(object.Angle));
    object.BoundingBoxMin[0] = object.BoundingBoxMin[1] = -40.0f;
    object.BoundingBoxMin[2] = 0.0f;
    for (int axis = 0; axis < 3; ++axis)
        object.Light[axis] = object.HeadAngle[axis] = object.Direction[axis] = 0.0f;
    object.BoundingBoxMax[0] = object.BoundingBoxMax[1] = 40.0f;
    object.BoundingBoxMax[2] = 80.0f;

    // login/char-select scene type overrides (SceneFlag 2 or 4)
    if (SceneFlag == 2 || SceneFlag == 4) {
        switch (param_1) {
        case 0x3c:
            SceneObject_StoreFloatBits(object.Scale, 0x3f4ccccd); for (int axis=0; axis<3; ++axis) SceneObject_StoreFloatBits(object.Light[axis], 0x3e4ccccd);
            object.LightEnable=1; break;
        case 0xa0:
            SceneObject_StoreFloatBits(object.Scale, 0x3d343958); object.BlendMesh=1; SceneObject_StoreFloatBits(object.BlendMeshLight, 0x3f800000);
            for (int axis=0; axis<3; ++axis) SceneObject_StoreFloatBits(object.Light[axis], 0x3f800000);
            object.LightEnable=0; break;
        case 0xa1:
            SceneObject_StoreFloatBits(object.Scale, 0x3f4ccccd); object.BlendMesh=0; SceneObject_StoreFloatBits(object.BlendMeshLight, 0x3f800000);
            for (int axis=0; axis<3; ++axis) SceneObject_StoreFloatBits(object.Light[axis], 0x3f800000); break;
        case 0xa2:
            // IDA-faithful MODEL_MUGAME (case 3 en byte_4FFAA4[Type-60]):
            //   scale=0.6, [0x64]=1, [0xDC]=0. No escribe offsets 58/59/60
            //   (bodyLight). memset(0) previo deja bodyLight=0, pero lightEnable=0
            //   → nunca se lee.
            SceneObject_StoreFloatBits(object.Scale, 0x3f19999a); object.BlendMesh=1;
            object.LightEnable=0; break;
        case 0xa3:
            SceneObject_StoreFloatBits(object.Scale, 0x40400000); object.BlendMesh=0;
            for (int axis=0; axis<3; ++axis) SceneObject_StoreFloatBits(object.Light[axis], 0x3f000000); break;
        case 0xa4:
            object.BlendMesh=10;
            for (int axis=0; axis<3; ++axis) SceneObject_StoreFloatBits(object.Light[axis], 0x3f800000); break;
        }
    }

    // game-substate overrides; some cases return directly (skipping Entity_InitRenderState),
    // others call it and return; fall-through also calls it.
    switch (gMapManager.GetCurrentMap()) {
    case 0:
        switch (param_1) {
        default: goto lbl_skip_init;
        case 6: case 0x91: case 0x92: break;
        case 0x34: object.BlendMesh=1; return puVar3;
        case 0x3b: SceneObject_StoreFloatBits(object.Velocity, 0); return puVar3;
        case 0x50: SceneObject_StoreFloatBits(object.CollisionRange, 0xc2480000); return puVar3;
        case 0x5a: case 0x96: object.BlendMesh=1; [[fallthrough]];
        case 0x60: case 0x61: SceneObject_StoreFloatBits(object.Velocity, 0x3e99999a); return puVar3;
        case 0x62: case 0x77: object.BlendMesh=2; return puVar3;
        case 0x69: object.BlendMesh=3; return puVar3;
        case 0x75: case 0x7a: object.BlendMesh=4; return puVar3;
        case 0x76: object.BlendMesh=8; return puVar3;
        case 0x85:
            Entity_InitRenderState(puVar3);
            SceneObject_StoreFloatBits(object.BoundingBoxMax[0], 0x42200000); SceneObject_StoreFloatBits(object.BoundingBoxMax[1], 0x42200000); SceneObject_StoreFloatBits(object.BoundingBoxMax[2], 0x43200000);
            object.HiddenMesh=-2; return puVar3;
        }
        break;
    case 1:
        if (param_1==0x3b) break;
        if (param_1==0x3c) {
            Entity_InitRenderState(puVar3);
            SceneObject_StoreFloatBits(object.BoundingBoxMax[0], 0x42200000); SceneObject_StoreFloatBits(object.BoundingBoxMax[1], 0x42200000); SceneObject_StoreFloatBits(object.BoundingBoxMax[2], 0x43200000);
            object.HiddenMesh=-2;
        }
        return puVar3;
    case 2:
        switch (param_1) {
        default: goto lbl_skip_init;
        case 0x13: case 0x5c: case 0x5d: object.BlendMesh=0; return puVar3;
        case 0x14: case 0x41: case 0x56: case 0x58:
            // Puertas de Devias (20/65/86/88).  Guarda el estado de REPOSO que
            // usa la animacion de apertura de `sub_4FDC00` case World 2:
            //   HeadAngle[0..2]       (+40,+44,+48) = Angle[0..2]
            //   HeadTargetAngle[0..2] (+52,+56,+60) = Position[0..2]
            // y normaliza el giro:  Angle[2] = HeadAngle[2] = (int)Angle[2] % 360.
            // El `% 360` es sobre el VALOR truncado, no sobre los bits del float (IDA:
            // `(long long)*((float *)v6 + 9) % 360`); el tick compara HeadAngle[2] con
            // 90/270/0/180.
            memcpy(object.HeadAngle, object.Angle, sizeof(object.HeadAngle));
            memcpy(object.HeadTargetAngle, object.Position, sizeof(object.HeadTargetAngle));
            {
                const float normalized = (float)(long long)(((long long)object.Angle[2]) % 360);
                object.Angle[2] = object.HeadAngle[2] = normalized;
            }
            return puVar3;
        case 0x16: case 0x19: case 0x28: case 0x2d: case 0x37: case 0x49: break;
        case 0x36: case 0x38: object.BlendMesh=1; return puVar3;
        case 0x4e: object.BlendMesh=3; return puVar3;
        case 0x5b:
            Entity_InitRenderState(puVar3);
            SceneObject_StoreFloatBits(object.BoundingBoxMax[0], 0x42200000); SceneObject_StoreFloatBits(object.BoundingBoxMax[1], 0x42200000); SceneObject_StoreFloatBits(object.BoundingBoxMax[2], 0x43200000);
            object.HiddenMesh=-2; return puVar3;
        case 100: object.HiddenMesh=-2; return puVar3;
        }
        // IDA cierra el case 2 con `break` (0x4FF5A0 L292), y esa salida del switch
        // exterior es la que llega al `sub_4FF580` del final -- el LABEL_43 del
        // decompile, o sea el REGISTRO del objeto en la lista `Operates` (los tipos
        // 22/25/40/45/55/73 de Devias tienen que quedar clickeables). No poner
        // `[[fallthrough]]`.
        break;
    case 3:
        switch (param_1) {
        default: goto lbl_skip_init;
        case 1: object.BlendMesh=1; return puVar3;
        case 8: break;
        case 9: object.BlendMesh=3; return puVar3;
        case 0x11: case 0x13: case 0x25: object.BlendMesh=0; return puVar3;
        case 0x12: object.BlendMesh=2; return puVar3;
        case 0x26: Entity_InitRenderState(puVar3); object.HiddenMesh=-2; return puVar3;
        }
        // Idem: IDA cierra el case 3 con `break` (L292), así el tipo 8 de Noria
        // (sentarse) llega al registro.
        break;
    default:
        goto lbl_skip_init;
    case 7:
        if (param_1==0x27) { Entity_InitRenderState(puVar3); object.HiddenMesh=-2; return puVar3; }
        return puVar3;
    case 8:
        if (param_1==0x4e) { Entity_InitRenderState(puVar3); goto lbl_skip_init; }
        return puVar3;
    }
    Entity_InitRenderState(puVar3);
lbl_skip_init:
    return puVar3;
}
// IDA: DeleteBug (0x004FFFA0)
// Walk butterfly slot array (10 entries × 0x1BC stride at ButterflyObjectPool..ButterflyObjectPool+0x1158),
// clear active flag (slot[0]=0) on every slot whose owner field (slot+0xFC = DWORD index 63)
// matches `Owner`. Each slot occupies 111 DWORDs (= 0x1BC bytes); we step in DWORD units.
// Ported verbatim from IDA reference 0045C8C0_ChangeCharacterExt's helper.
void __cdecl DeleteBug(intptr_t Owner) {
    DWORD* Butterflies = (DWORD*)ButterflyObjectPool;
    for (int slot = 0; slot < 10; ++slot) {
        if (*(BYTE*)Butterflies) {
            if ((intptr_t)AsObject(Butterflies)->Owner == Owner) {
                *(BYTE*)Butterflies = 0;
            }
        }
        Butterflies += OBJECT_STRIDE / 4;
    }
}

// IDA: CreateBug (0x004FFFD0)
// Allocates a free slot in butterfly/effect array at ButterflyObjectPool (stride 0x1BC, 10 entries up
// to ButterflyObjectPool+0x1158). Initialises slot from owner entity (param_3) and world_pos (param_2).
// Per IDA: only spawns when owner class==390 OR Type==816.
// Special cases: type 0x330(816)/0x331(817) → randomise spawn XY around owner pos.
//                type 0xC3(195)/0x10B(267)  → set bug-color tint to 0.9 (0x3F666666 = "fff?").
// Note: original IDA signature has 5th `LinkBone` param but it's never read; our 4-arg form
// is functionally identical. The Ghidra decompile labelled this Entity_Spawn — that was wrong.
void __cdecl CreateBug(int param_1, void *param_2_v, void *param_3_v, int param_4) {
    DWORD *param_2 = (DWORD*)param_2_v;
    intptr_t param_3 = (intptr_t)param_3_v;
    if ((*(short*)(param_3 + 2) == 0x186) || (param_1 == 0x330)) {
        // El original corta en 0x83A236F (fin del pool en el binario); acá el
        // pool es ButterflyObjectPool: 10 slots de 0x1BC.
        char *pcVar5 = ButterflyObjectPool;
        while (*pcVar5 != '\0') {
            pcVar5 += OBJECT_STRIDE;
            if (pcVar5 >= ButterflyObjectPool + 10 * OBJECT_STRIDE) return;
        }
        RenderFxSnapshots_New(pcVar5);
        *(DWORD *)&AsObject(pcVar5)->SubType   = param_4;
        pcVar5[0x58] = pcVar5[0x59] = pcVar5[0x5a] = pcVar5[0x5b] = -1;
        pcVar5[100]  = pcVar5[0x65] = pcVar5[0x66] = pcVar5[0x67] = -1;
        AsObject(pcVar5)->Type   = (short)param_1;
        pcVar5[0x68] = pcVar5[0x69] = '\0'; pcVar5[0x6a] = (char)0x80; pcVar5[0x6b] = '?';
        AsObject(pcVar5)->AlphaTarget = 1.0f;
        *pcVar5 = '\x01';
        *(char *)&AsObject(pcVar5)->Visible = '\0';
        *(char *)&AsObject(pcVar5)->LightEnable  = '\x01';
        *(char *)&AsObject(pcVar5)->ContrastEnable  = '\0';
        *(char *)&AsObject(pcVar5)->AlphaEnable = '\0';
        *(char *)&AsObject(pcVar5)->EnableBoneMatrix = '\0';
        AsObject(pcVar5)->Owner = (OBJECT*)param_3;
        pcVar5[0x0c]='3'; pcVar5[0x0d]='3'; pcVar5[0x0e]='3'; pcVar5[0x0f]='?';
        pcVar5[0x60]='\x1e'; pcVar5[0x61]=pcVar5[0x62]=pcVar5[63]='\0';
        AsObject(pcVar5)->Alpha = 0.0f;
        *(DWORD *)&AsObject(pcVar5)->Position[0]=param_2[0]; *(DWORD *)&AsObject(pcVar5)->Position[1]=param_2[1]; *(DWORD *)&AsObject(pcVar5)->Position[2]=param_2[2];
        *(DWORD *)&AsObject(pcVar5)->Angle[0]=*(DWORD*)(param_3+0x1c);
        *(DWORD *)&AsObject(pcVar5)->Angle[1]=*(DWORD*)(param_3+0x20);
        *(DWORD *)&AsObject(pcVar5)->Angle[2]=*(DWORD*)(param_3+0x24);
        pcVar5[0x10c + OBJECT_FIELD_SHIFT]=pcVar5[0x10d + OBJECT_FIELD_SHIFT]=pcVar5[0x10e + OBJECT_FIELD_SHIFT]=pcVar5[0x10f + OBJECT_FIELD_SHIFT]='\0';
        pcVar5[0x108 + OBJECT_FIELD_SHIFT]=pcVar5[0x109 + OBJECT_FIELD_SHIFT]=pcVar5[0x10a + OBJECT_FIELD_SHIFT]=pcVar5[0x10b + OBJECT_FIELD_SHIFT]='\0';
        pcVar5[0xe8]=pcVar5[0xe9]='\0'; pcVar5[0xea]=pcVar5[0xeb]='@';
        pcVar5[0xec]=pcVar5[0xed]='\0'; pcVar5[0xee]=pcVar5[0xef]='@';
        pcVar5[0xf0]=pcVar5[0xf1]='\0'; pcVar5[0xf2]=pcVar5[0xf3]='@';
        pcVar5[0xcc]=pcVar5[0xcd]=pcVar5[0xce]='\0'; pcVar5[0xcf]='?';
        short sVar4 = (short)param_1;
        if (sVar4 == 0x330) {
            UINT u; int v;
            u=_rand()&0x800001ff; if((int)u<0)u=(u-1|0xfffffe00)+1; AsObject(pcVar5)->Position[0]=(float)(int)(u-0x100)+*(float*)(param_3+0x10);
            u=_rand()&0x800001ff; if((int)u<0)u=(u-1|0xfffffe00)+1; AsObject(pcVar5)->Position[1]=(float)(int)(u-0x100)+*(float*)(param_3+0x14);
            u=_rand()&0x8000007f; if((int)u<0)u=(u-1|0xffffff80)+1; AsObject(pcVar5)->Position[2]=(float)(int)(u+0x80)+*(float*)(param_3+0x18);
        } else if (sVar4 == 0x331) {
            UINT u;
            u=_rand()&0x8000007f; if((int)u<0)u=(u-1|0xffffff80)+1; AsObject(pcVar5)->Position[0]=(float)(int)(u-0x40)+*(float*)(param_3+0x10);
            u=_rand()&0x8000007f; if((int)u<0)u=(u-1|0xffffff80)+1; AsObject(pcVar5)->Position[1]=(float)(int)(u-0x40)+*(float*)(param_3+0x14);
            *(DWORD *)&AsObject(pcVar5)->Position[2]=*(DWORD*)(param_3+0x18);
            AsObject(pcVar5)->Position[2]=(float)(_rand()%100)+RequestTerrainHeight(AsObject(pcVar5)->Position[0], AsObject(pcVar5)->Position[1]);
        } else if ((sVar4==0xc3)||(sVar4==0x10b)) {
            strncpy(pcVar5+0x0c,"fff?",4);
        }
    }
}
// RenderBugs — implemented in src/Entity_Render.cpp
// Weather_Update — implemented in src/Weather.cpp (Weather_Update)
// AmbientParticles_Update (IDA: Ambient_ParticleUpdate) — implemented in src/Ambient_Particles.cpp
// MoveItems — implemented in src/Misc.cpp
// Entity_SetGravity — implemented in src/Entity_Render.cpp
// RenderPartObjectEffect — implemented in src/Entity_DrawSetup.cpp (Entity_SetColorAndRender)
// Entity_RenderSlotWith — implemented in src/Entity_Render.cpp
// RenderPartObject — implemented in src/Entity_Render.cpp

// Scene_Intro.cpp
// Scene_Intro @ 0x005137A0  (230 lines, decompile completo)
//
// Pantalla de intro: logo Webzen + badge "Everyone". Al terminar:
//   InGameModeFlag == '\0' → SceneFlag = 2 (Login, flujo normal)
//   InGameModeFlag != '\0' → SceneFlag = 5 (InGame directo, modo bypass/debug)
//
// ── DECOMPILE COMPLETO ────────────────────────────────────────────────────────
//
//   void __cdecl Scene_Intro(HDC param_1)
//   {
//     // Reset array BitmapsRefCount (stride 0x38, hasta 0x83bba00)
//     puVar3 = (undefined1*)&BitmapsRefCount;
//     do {
//       *(undefined4*)(puVar3 + 4) = 0;
//       *puVar3 = 0;
//       puVar3 += 0x38;
//     } while ((int)puVar3 < 0x83bba00);
//
//     OpenFont();                          → World_Init()
//     ClearInput(1);                         → CharList_Init(1)
//
//     OpenPNG("Local/Webzenlogo.jpg", 0xc, 0x2600, 0x2900, 0, '\x01');
//     OpenPNG("Local/Everyone.jpg",   0xd, 0x2600, 0x2900, 0, '\x01');
//
//     FogEnable = 0;
//     GL_BeginViewport(0, 0, 0x280, 0x1e0);       // Viewport_Set(0,0,640,480)
//     glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
//     GL_Begin2D();                           // GL_SetupOrtho2D()
//     glColor3f(1.0, 1.0);
//
//     // Logo Webzen centrado (usa DAT_0056156c = screen_width)
//     GL_DrawTexture(0xc,
//       (float)DAT_0056156c * 0.5f - 128.0f,
//       (float)DAT_0056156c * IntroLogoFactorY - IntroLogoOffsetY,
//       256.0, 195.0, 0.0, 0.0, 1.0, 0.76171875, '\0', '\0');
//
//     // Badge "Everyone" (esquina derecha)
//     GL_DrawTexture(0xd,
//       (float)DAT_0056156c - 120.0f,
//       0.0, 120.0, 60.0, 0.0, 0.0, 0.9375, 0.9375, '\0', '\0');
//
//     // Debug overlay (solo si bypass activo)
//     if (InGameModeFlag != '\0') {
//       gFont.SelectFont(DAT_055c9fec, DAT_055ca00c);
//       UI_RenderText(0, 0, &IntroDebugString, NULL, '\0', 0);
//     }
//
//     GL_End2D();   // GL_End2D()
//     GL_PopMatrixAll();
//     glFlush();
//     SwapBuffers(param_1);
//
//     UnloadImage(0xd);   // Texture_Unload("Everyone.jpg")
//     UnloadImage(0xc);   // Texture_Unload("Webzenlogo.jpg")
//
//     // PATH NORMAL: ir a Login
//     if (InGameModeFlag == '\0') {
//       CErrorReport_Write(&ErrorReportCtx, "> Loading ok...");
//       SceneFlag = 2;   // SceneFlag = Login
//       Scene_LoadGameAssets() (IDA: OpenBasicData);
//       return;
//     }
//
//     // PATH BYPASS: ir directo a InGame
//     SceneFlag = 5;   // SceneFlag = InGame
//     EnableMainRender = 1;   // render enable flag
//     Scene_LoadGameAssets() (IDA: OpenBasicData);
//     OpenWorld();      // World_Load()
//     HeroKey = 0;
//
//     // Spawn entidad local en posición hardcodeada
//     // CreateHero(0, 0, 0, 5414.4f, 21981.5f)
//     //   → Entity_Create(type=0, ..., world_x=0x44a8c000, world_y=0x46a9ec00)
//     // + HashTable tracking (anti-tamper, omitido)
//   }
//
// ── LAYOUT TEXTURAS ───────────────────────────────────────────────────────────
//
//   0xc  → Webzenlogo.jpg  256×195 UV(0,0,1.0,0.762)  centrado en pantalla
//   0xd  → Everyone.jpg    120×60  UV(0,0,0.9375,0.9375) esquina superior derecha
//
// ── PATHS ─────────────────────────────────────────────────────────────────────
//
//   InGameModeFlag == '\0':  → Login (estado normal del juego)
//   InGameModeFlag != '\0':  → InGame directo (debug/autotest, bypasea login)
//                              + World_Load() + Entity_Create en pos hardcodeada
//
// ── GLOBALS ───────────────────────────────────────────────────────────────────
//
//   BitmapsRefCount  — array reseteado al inicio (stride 0x38, hasta 0x83bba00)
//   InGameModeFlag  — bypass flag (0=normal, 1=bypass a InGame)
//   SceneFlag  — SceneFlag
//   EnableMainRender  — render enable flag
//   HeroKey  — counter reset
//   DAT_0056156c  — screen_width (para posicionamiento centrado)
//   IntroDebugString  — debug string (mostrado si bypass activo)
//   128.0f — offset X logo (centering adjust)
//   IntroLogoFactorY — factor Y logo
//   IntroLogoOffsetY — offset Y logo
//   120.0f — offset X "Everyone" badge
//
// ── FUNCIÓN CROSS-REFERENCE ───────────────────────────────────────────────────
//
//   OpenFont  → World_Init()
//   ClearInput  → CharList_Init(mode)
//   OpenPNG  → Texture_Load(path, id, w, h, flag, mipmap)
//   GL_BeginViewport  → Viewport_Set(x, y, w, h)
//   GL_Begin2D  → GL_SetupOrtho2D()
//   GL_DrawTexture  → Texture_Draw2D(id, x, y, w, h, u0, v0, u1, v1, fx, fy)
//   GL_End2D  → GL_End2D()
//   UnloadImage  → Texture_Unload(id)
//   Scene_LoadGameAssets (IDA: OpenBasicData) → shared asset loader
//   OpenWorld  → World_Load()
//   CreateHero  → Entity_Create(type, ?, ?, world_x, world_y)
//   CErrorReport_Write  → Log(hashtable, msg)


// Debug trace (defined in WinMain.cpp)

// Scene_Intro @ 0x005137A0
// Splash: Webzen logo + ESRB badge. Transitions to Login (normal) or InGame (bypass/debug).
void __cdecl Scene_Intro(HDC param_1)
{
    undefined4 *puVar1;
    char        cVar2;
    undefined1 *puVar3;
    uint        uVar4;
    void       *pvVar5;
    undefined4 *puVar6;
    intptr_t         iVar7, iVar8;
    byte       *pbVar9, *pbVar10, *pbVar11;
    bool        bVar12, bVar13;
    uint        uVar14;
    intptr_t         iStack_10;
    undefined4 *local_c;
    undefined1 *local_8;
    uint        uStack_4;
    DWORD       stack_ec;   // local hash-compare buffer (4 bytes at EBP-0x14)
    DWORD       stack_e8;   // local hash-compare buffer (4 bytes at EBP-0x18)

    // Reset Bitmaps table (stride 0x38, ~1414 entries = 0x13D30 bytes)
    for (int i = 0; i < 0x13D30 / 0x38; ++i) {
        Bitmaps[i].Ref = 0;
        Bitmaps[i].Buffer = nullptr;
    }

    OpenFont();    // World_Init
    ClearInput(1);   // CharList_Init(1)

    // Load splash textures
    OpenPNG(Img_LocalWebzenlogoJpg, 0xc, 0x2600, 0x2900, 0, '\x01');
    OpenPNG(Img_LocalEveryoneJpg,   0xd, 0x2600, 0x2900, 0, '\x01');

    FogEnable = 0;
    // Nota: el iTitle.wav (id 4) lo dispara el original con PlayBuffer(4,...)
    // en Game_SceneUpdate al entrar a Login — ruteado via PlayBuffer +
    // kUISounds mapping en Sound_DS3D.cpp. NO tocar aquí (sonaría 2x).
    GL_BeginViewport(0, 0, 0x280, 0x1e0);   // Viewport_Set(0,0,640,480)
    Gfx::Clear(Gfx::ClearColorBuffer | Gfx::ClearDepthBuffer);
    GL_Begin2D();                       // GL_SetupOrtho2D
    Gfx::Color3f(1.0f, 1.0f, 1.0f);

    // DESVIACION: IDA 0x005137A0 deduce la altura desde el ancho (4:3).
    // Centrar con la altura real conserva 4:3 y corrige pantallas wide.
    // Webzen logo — centered
    uStack_4 = 0;
    GL_DrawTexture(0xc,
        (float)gWindow.GetWidth() * HalfScale - 128.0f,
        (float)gWindow.GetHeight() * HalfScale - IntroLogoOffsetY,
        256.0f, 195.0f, 0.0f, 0.0f, 1.0f, 0.76171875f, '\0', '\0');

    // ESRB "Everyone" badge — top right
    uStack_4 = 0;
    GL_DrawTexture(0xd,
        (float)gWindow.GetWidth() - 120.0f,
        0.0f, 120.0f, 60.0f, 0.0f, 0.0f, 0.9375f, 0.9375f, '\0', '\0');

    // Debug overlay (only in bypass mode)
    if (InGameModeFlag != '\0') {
        gFont.SelectFont((HDC)(uintptr_t)gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_NORMAL));
        UI_RenderText(gWindow.PanelOrigin(Ui::WindowLeft), 0, (LPCSTR)&IntroDebugString, (LPSIZE)0x0, '\0', 0);
    }

    GL_End2D();           // GL_End2D
    GL_PopMatrixAll();
    Gfx::Flush();
    gWindow.Present();

    // Unload splash textures immediately after display
    UnloadImage(0xd);   // Texture_Unload(Everyone)
    UnloadImage(0xc);   // Texture_Unload(Webzenlogo)

    // Normal path → Login
    if (InGameModeFlag == '\0') {
        CErrorReport_Write(&ErrorReportCtx, "> Loading ok...");
        SceneFlag = 2;   // SceneFlag = Login
        Scene_LoadGameAssets();
        return;
    }

    // Bypass/debug path → skip login, go straight to InGame
    SceneFlag = 5;    // SceneFlag = InGame
    EnableMainRender = 1;
    Scene_LoadGameAssets();
    OpenWorld();      // World_Load
    HeroKey = 0;

    // Spawn at the canonical Lorencia grid (125,125) -> world (12550,12550),
    // matching the DC test scene for side-by-side comparison. Legacy bypass
    // position (1350,21742) was an Atlans-era coordinate.
    float spawnX = TestSceneMode ? 12550.0f : 1350.0f;
    float spawnY = TestSceneMode ? 12550.0f : 21742.0f;
    if (TestSceneMode) {
        char cfgPath[512] = {};
        Platform::GetFileSystem().WorkingDirectory(sizeof(cfgPath), cfgPath);
        size_t plen = strlen(cfgPath);
        if (plen && cfgPath[plen - 1] != '\\') { cfgPath[plen++] = '\\'; cfgPath[plen] = 0; }
        Platform::TextConcatSecure(cfgPath, sizeof(cfgPath), "Config.ini");
        char val[32] = {};
        if (Platform::GetFileSystem().ReadIniString("Test", "TestPosX", "", val, sizeof(val), cfgPath) > 0)
            spawnX = (float)atof(val) * 100.0f;
        if (Platform::GetFileSystem().ReadIniString("Test", "TestPosY", "", val, sizeof(val), cfgPath) > 0)
            spawnY = (float)atof(val) * 100.0f;
    }
    int spawnTileX = (int)(spawnX / 100.0f), spawnTileY = (int)(spawnY / 100.0f);
    if (spawnTileX < 0) spawnTileX = 0; if (spawnTileX > 255) spawnTileX = 255;
    if (spawnTileY < 0) spawnTileY = 0; if (spawnTileY > 255) spawnTileY = 255;
    float spawnZ = BackTerrainHeight[spawnTileY * 256 + spawnTileX];
    local_8 = (undefined1 *)CreateHero(0, 0, 0, spawnX, spawnY, 0.0f);
    AsCharacter(local_8)->Object.Position[2] = spawnZ;
    // Anti-tamper hash code below treats iStack_10 as an object base pointer
    // (see LAB_00513b4e). In the bypass it was left uninitialized (often 0),
    // causing a write to absolute address 0x3CC -> access violation.
    iStack_10 = reinterpret_cast<intptr_t>(local_8);

    // The normal server path (Recv_Character.cpp:504) initialises target_grid
    // and the walker state. Without it TargetX/Y stay 0 and Entity_AdvancePath
    // walks the hero to the map corner through walls. Also set idle anim
    // (anim_state 1) so the full body renders from the first frame.
    if (TestSceneMode && local_8) {
        const int gx = (int)(spawnX * 0.01f), gy = (int)(spawnY * 0.01f);
        // CreateHero calls CreateCharacterPointer(...,0,0,...) so grid coords
        // stay 0,0 while only Object.Position gets the world coords. The
        // walker uses PositionX/Y (grid) and would start from the map corner.
        AsCharacter(local_8)->PositionX = gx;
        AsCharacter(local_8)->PositionY = gy;
        AsCharacter(local_8)->TargetX = gx;
        AsCharacter(local_8)->TargetY = gy;
        AsCharacter(local_8)->JumpTime = 0;
        AsCharacter(local_8)->PathCurrent = 0;
        AsCharacter(local_8)->PathSubstep = 0;
        AsCharacter(local_8)->PathNum = 0;
        AsCharacter(local_8)->Object.CurrentAction = 1;
        AsCharacter(local_8)->Object.PriorAction = 1;
        AsCharacter(local_8)->Object.AnimationFrame = 0.0f;
        AsCharacter(local_8)->Object.Kind = 1;
        AsCharacter(local_8)->Skin = 0;
        *(unsigned int*)&AsCharacter(local_8)->Object.Light[0] = 0x3e99999a;
        *(unsigned int*)&AsCharacter(local_8)->Object.Light[1] = 0x3e99999a;
        *(unsigned int*)&AsCharacter(local_8)->Object.Light[2] = 0x3e99999a;
    }
    puVar1  = (undefined4 *)(local_8 + EntityOffset(0x388));
    local_c = puVar1;
    uVar4   = (**(code **)(MAIN_HASH_CLASS + 3 * sizeof(void*)))(puVar1);

    // HashTable anti-tamper tracking (ref-count register/unregister, not game logic)
    uVar14 = 0;
    if (HashTableCapacity != 0) {
        do {
            bVar12 = false; iVar8 = 0; bVar13 = true;
            pbVar11 = (byte *)(HashTableKeys + uVar4 * 4);
            iVar7 = 4;
            pbVar9 = (byte*)&stack_ec; pbVar10 = pbVar11;
            do {
                if (iVar7 == 0) break;
                iVar7--;
                bVar12 = *pbVar9 < *pbVar10;
                bVar13 = *pbVar9 == *pbVar10;
                pbVar9++; pbVar10++;
            } while (bVar13);
            if (!bVar13) iVar8 = (1 - (uint)bVar12) - (uint)(bVar12 != 0);
            if (iVar8 == 0) goto LAB_00513a36;
            iVar7 = 4; bVar12 = false; iVar8 = 0; bVar13 = true;
            pbVar9 = (byte *)&iStack_10;
            do {
                if (iVar7 == 0) break;
                iVar7--;
                bVar12 = *pbVar9 < *pbVar11;
                bVar13 = *pbVar9 == *pbVar11;
                pbVar9++; pbVar11++;
            } while (bVar13);
            if (!bVar13) iVar8 = (1 - (uint)bVar12) - (uint)(bVar12 != 0);
            if (iVar8 == 0) {
                if (uVar4 == 0xffffffff) goto LAB_00513a36;
                puVar6 = (undefined4 *)HashTable_GetNode(&MAIN_HASH_CLASS, puVar1);
                cVar2  = *(char *)(puVar6 + 1);
                *(byte *)(puVar6 + 1) = cVar2 + 1U;
                if ((byte)(cVar2 + 1U) < 2)
                    Packet_DecryptDword(puVar1, puVar6);
            }
            uVar4 = (uVar4 + 1) % HashTableCapacity;
            uVar14++;
        } while (uVar14 < HashTableCapacity);
    }
    CErrorReport_Write(&ErrorReportCtx, Err_HashTableFullGetIndex);

LAB_00513a36:
    pvVar5 = AntiTamper_HashNode();
    static_cast<BYTE*>(pvVar5)[4] = 1;
    HashTable_Insert(&MAIN_HASH_CLASS, pvVar5, puVar1);

LAB_00513a50:
    iVar7 = MAIN_HASH_CLASS;
    *puVar1 = 0xd;
    uVar4 = (**(code **)(MAIN_HASH_CLASS + 3 * sizeof(void*)))(puVar1);
    uStack_4 = 0;
    if (HashTableCapacity != 0) {
        do {
            iVar8 = 4; pbVar11 = (byte *)(HashTableKeys + uVar4 * 4);
            bVar12 = false; iVar7 = 0; bVar13 = true;
            pbVar9 = (byte*)&stack_ec; pbVar10 = pbVar11;
            do {
                if (iVar8 == 0) break; iVar8--;
                bVar12 = *pbVar9 < *pbVar10; bVar13 = *pbVar9 == *pbVar10;
                pbVar9++; pbVar10++;
            } while (bVar13);
            if (!bVar13) iVar7 = (1 - (uint)bVar12) - (uint)(bVar12 != 0);
            if (iVar7 == 0) goto LAB_00513b4e;
            iVar8 = 4; bVar12 = false; iVar7 = 0; bVar13 = true;
            pbVar9 = (byte*)&stack_e8;
            do {
                if (iVar8 == 0) break; iVar8--;
                bVar12 = *pbVar9 < *pbVar11; bVar13 = *pbVar9 == *pbVar11;
                pbVar9++; pbVar11++;
            } while (bVar13);
            if (!bVar13) iVar7 = (1 - (uint)bVar12) - (uint)(bVar12 != 0);
            if (iVar7 == 0) {
                if (uVar4 != 0xffffffff) {
                    puVar6 = (undefined4 *)HashTable_GetNode(&MAIN_HASH_CLASS, puVar1);
                    cVar2  = *(char *)(puVar6 + 1);
                    *(char *)(puVar6 + 1) = cVar2 - 1;
                    if ((char)(cVar2 - 1) == '\0')
                        Packet_EncryptDword(puVar6, puVar1);
                }
                goto LAB_00513b4e;
            }
            uVar4 = (uVar4 + 1) % HashTableCapacity;
            uStack_4++;
        } while (uStack_4 < HashTableCapacity);
    }
    CErrorReport_Write(&ErrorReportCtx, Err_HashTableFullGetIndex);

LAB_00513b4e:
    puVar1 = (undefined4 *)(iStack_10 + EntityOffset(0x38c));
    uVar4  = HashTable_GetIndex(&MAIN_HASH_CLASS, puVar1);
    if (uVar4 == 0xffffffff) {
        pvVar5 = AntiTamper_HashNode();
        static_cast<BYTE*>(pvVar5)[4] = 1;
        HashTable_Insert(&MAIN_HASH_CLASS, pvVar5, puVar1);
    }
    *puVar1 = 0xd9;

    // The anti-tamper block above writes directly through &PositionX/Y
    // (Packet_DecryptDword and the final *puVar1 = 0xd9), scrambling the grid
    // coords. Re-apply them last so the walker starts at the spawn tile.
    if (TestSceneMode && local_8) {
        const int gx2 = (int)(spawnX * 0.01f), gy2 = (int)(spawnY * 0.01f);
        AsCharacter(local_8)->PositionX = gx2;
        AsCharacter(local_8)->PositionY = gy2;
        AsCharacter(local_8)->TargetX = gx2;
        AsCharacter(local_8)->TargetY = gy2;
    }
}

extern "C" DWORD GoldenArcherOpenType;   // Golden Archer panel flag (globals.cpp)
extern void __cdecl operator_delete(void* ptr);
extern void ClearActionObject(void);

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
#define ITEM_SPECIAL_SKILL_OPTION             0
#define ITEM_SPECIAL_LUCK_OPTION              1
#define ITEM_OPTION_ADD_PHYSI_DAMAGE_CODE     60
#define ITEM_OPTION_ADD_MAGIC_DAMAGE_CODE     61
#define ITEM_OPTION_ADD_DEFENSE_RATE_CODE     62
#define ITEM_OPTION_ADD_DEFENSE_CODE          63
#define ITEM_OPTION_ADD_EXCELLENT_DAMAGE_CODE 72
// DeleteObjects, DeleteNpcs, DeleteMonsters, ClearItems y ClearCharacters
// viven en Render/SMD_Parser.cpp y Terrain/Terrain_LegacyLoad.cpp (con el
// nombre de IDA); acá no hay puentes.


// CSQuest__CheckQuestState @ 0x00401730
// Delega en el port fiel de la misma dirección, CSQuest_CheckQuestState
// (Scene_CharSelect_Nav.cpp; despacha por estado 1/2/3 a CheckActCondition /
// FindQuestContext / CheckRequestCondition).
void __fastcall CSQuest_CheckQuestState(void *pThis, char param_1); // IDA: FUN_00401730
void __fastcall CSQuest__CheckQuestState(void *This, int state) {
    if (!This) return;
    CSQuest_CheckQuestState(This, (char)state);
}

// CSQuest__ShowDialogText @ 0x004017E0
// Delega en el port fiel de la misma dirección, CSQuest_ShowDialogText
// (Scene_CharSelect_Nav.cpp).
// El 2do parámetro no existe en IDA (`CSQuest::ShowDialogText(This, iDialogIndex)`
// es thiscall; el índice es el único dato que se usa).
void __fastcall CSQuest_ShowDialogText(int param_1); // IDA: FUN_004017E0
void __cdecl CSQuest__ShowDialogText(int param_1, int param_2) {
    (void)param_2;
    CSQuest_ShowDialogText(param_1);
}

// Scene_LegacyHelpers.cpp


// WidgetB_CtorFull @ 0x0040A660 — WidgetB_CtorFull: construct two linked WidgetB objects.
// Calls WidgetB_Ctor on self, sets vtable, then constructs a local WidgetB and copies it.
void* __fastcall WidgetB_CtorFull(void *param_1)
{
    WidgetB_Ctor(param_1);
    // vtable = &PTR_FUN_00552588 — skipped

    // local_2c is a stack-local WidgetB (0x20 bytes, 8 dwords)
    int local_2c[8] = {};
    WidgetB_Ctor(local_2c);
    WidgetB_SetVtable(local_2c);
    return param_1;
}

// VTable_Release @ 0x0040A860 — VTable_Release
// Iterates object->edge_list and calls Obj_DrawEdge on each edge.
void __cdecl VTable_Release(void *obj, float* vertices)
{
    char *this_ = (char*)obj;
    int count = *(int*)(this_ + 0x18);
    if (count <= 0) return;
    for (int i = 0; i < count; i++) {
        short *psVar1 = (short*)(*(int*)(this_ + 0x1c) + i * 10);
        int iVar2 = (int)psVar1[2] * 15000;
        float *p1 = vertices + (*psVar1 + iVar2) * 3;
        float *p2 = vertices + (psVar1[1] + iVar2) * 3;
        Obj_DrawEdge(obj, p1, p2);
    }
}

// ── Scene entity grid helpers ─────────────────────────────────────────────────
// Entity_GridUnlink @ 0x004FFCC0 — Entity_GridUnlink(node, cell_ptr)
// Unlinks node from its doubly-linked list in the 16x16 scene grid.
void __cdecl Entity_GridUnlink(void *param_1_v, void* cell) {
    OBJECT* param_1 = AsObject(param_1_v);
    SceneObjectCell* param_2 = static_cast<SceneObjectCell*>(cell);
    if (!param_1) return;
    SceneObjects::Unregister(param_1);
    OBJECT* iVar1 = param_1->SceneNext;
    OBJECT* iVar2 = param_1->ScenePrevious;
    if (iVar1 != 0) {
        if (iVar2 != 0) {
            iVar2->SceneNext = iVar1;
            iVar1->ScenePrevious = param_1->ScenePrevious;
            operator_delete(param_1);
            return;
        }
        iVar1->ScenePrevious = nullptr;
        param_2->Head = iVar1;
        operator_delete(param_1);
        return;
    }
    if (iVar2 != 0) {
        iVar2->SceneNext = nullptr;
        param_2->Tail = iVar2;
        operator_delete(param_1);
        return;
    }
    param_2->Head = nullptr;
    param_2->Tail = nullptr;
    operator_delete(param_1);
}

// Sound_ReleaseBuffer @ 0x00404AD0 (IDA: FUN_00404AD0; 5.2: ReleaseBuffer).
// Releases DirectSound buffers for the given slot (all loaded channels),
// resets slot count and 3D-anchor table.
//
// Desviaciones respecto de IDA (que indexa `g_lpDSBuffer[0][v3]` con
// v3 = 4*Buffer + channel, sin clamp):
//   1. Indexar con 2D plano: g_lpDSBuffer[Buffer][channel].
//   2. Clamp MaxBufferChannel a [0, 4] — array tiene exactamente 4 canales.
//   3. Bounds-check Buffer < 420.
//   4. Enable3DSound check usa el slot Buffer, no v2 (era bug del IDA).
HRESULT __cdecl Sound_ReleaseBuffer(int Buffer)
{
    if (!g_EnableSound || Buffer < 0 || Buffer >= 420) return 0;
    const HRESULT result = Platform::GetAudio().ReleaseBuffer(Buffer);
    MaxBufferChannel[Buffer] = 0;
    for (int channel = 0; channel < 4; ++channel) Object3DSound[Buffer][channel] = 0;
    if (SoundLoadCount > 0) --SoundLoadCount;
    return result;
}

// Scene_Loading.cpp
// Scene_Loading @ 0x00524B20  (34 lines, decompile completo)
//
// Carga 3 JPGs de loading, los dibuja side-by-side, SwapBuffers,
// setea SceneFlag=5 (InGame), descarga texturas, llama CharList_Init(1).
//
// ── DECOMPILE COMPLETO ────────────────────────────────────────────────────────
//
//   void __cdecl Scene_Loading(HDC param_1)
//   {
//     if (InitSceneLoading == '\0') {
//       InitSceneLoading = '\x01';
//       OpenPNG("Local/Loading01.jpg", 0x1e, 0x2600, 0x2900, 0, '\x01');
//       OpenPNG("Local/Loading02.jpg", 0x1f, 0x2600, 0x2900, 0, '\x01');
//       OpenPNG("Local/Loading03.jpg", 0x20, 0x2600, 0x2900, 0, '\x01');
//     }
//     FogEnable = 0;
//     GL_BeginViewport(0, 0, 0x280, 0x1e0);
//     glClear(0x4100);
//     GL_Begin2D();
//     glColor3f(1.0, 1.0, 1.0);
//     GL_DrawTexture(0x1e,   0.0, 100.0, 256.0, 256.0, 0.0, 0.0, 1.0, 1.0, '\x01', '\x01');
//     GL_DrawTexture(0x1f, 256.0, 100.0, 128.0, 256.0, 0.0, 0.0, 1.0, 1.0, '\x01', '\x01');
//     GL_DrawTexture(0x20, 384.0, 100.0, 256.0, 256.0, 0.0, 0.0, 1.0, 1.0, '\x01', '\x01');
//     GL_End2D();
//     GL_PopMatrixAll();
//     glFlush();
//     SwapBuffers(param_1);
//     SceneFlag = 5;          // SceneFlag = InGame
//     int iVar1 = 0;
//     do {
//       UnloadImage(iVar1 + 0x1e);   // Texture_Unload(0x1e..0x20)
//       iVar1++;
//     } while (iVar1 < 3);
//     ClearInput(1);
//   }
//
// ── TEXTURAS ──────────────────────────────────────────────────────────────────
//
//   0x1e  → "Local/Loading01.jpg"  posición (0,   100) tamaño 256×256
//   0x1f  → "Local/Loading02.jpg"  posición (256, 100) tamaño 128×256
//   0x20  → "Local/Loading03.jpg"  posición (384, 100) tamaño 256×256
//
// ── GLOBALS ───────────────────────────────────────────────────────────────────
//
//   InitSceneLoading  — init flag (carga solo una vez)
//   FogEnable  — reset a 0 cada frame
//   SceneFlag  — SceneFlag → seteado a 5 (InGame) al final
//
// ── FUNCIÓN CROSS-REFERENCE ───────────────────────────────────────────────────
//
//   OpenPNG  → Texture_Load(path, id, w, h, flag, mipmap)
//   GL_BeginViewport  → Viewport_Set(x, y, w, h)
//   GL_Begin2D  → GL_SetupOrtho2D()
//   GL_DrawTexture  → Texture_Draw2D(id, x, y, w, h, u0, v0, u1, v1, fx, fy)
//   GL_End2D  → GL_End2D()
//   UnloadImage  → Texture_Unload(id)
//   ClearInput  → CharList_Init(mode)


// Scene_Loading @ 0x00524B20 (34 lines)
// Loading screen: loads 3 JPGs, draws them tiled, swaps, then transitions to InGame.
void __cdecl Scene_Loading(HDC param_1)
{
    int iVar1;

    // Load textures once (guarded by init flag)
    if (InitSceneLoading == '\0') {
        InitSceneLoading = '\x01';
        OpenPNG(Img_LocalLoading01Jpg, 0x1e, 0x2600, 0x2900, 0, '\x01');
        OpenPNG(Img_LocalLoading02Jpg, 0x1f, 0x2600, 0x2900, 0, '\x01');
        OpenPNG(Img_LocalLoading03Jpg, 0x20, 0x2600, 0x2900, 0, '\x01');
    }

    FogEnable = 0;
    GL_BeginViewport(0, 0, 0x280, 0x1e0);   // Viewport_Set(0,0,640,480)
    Gfx::Clear(Gfx::ClearColorBuffer | Gfx::ClearDepthBuffer);
    GL_Begin2D();                       // GL_SetupOrtho2D
    Gfx::Color3f(1.0f, 1.0f, 1.0f);

    // Draw 3 loading tiles: 256×256 + 128×256 + 256×256 at y=100
    GL_DrawTexture(0x1e,   0.0f, 100.0f, 256.0f, 256.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
    GL_DrawTexture(0x1f, 256.0f, 100.0f, 128.0f, 256.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
    GL_DrawTexture(0x20, 384.0f, 100.0f, 256.0f, 256.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');

    GL_End2D();    // GL_End2D
    GL_PopMatrixAll();
    Gfx::Flush();
    gWindow.Present();

    // Transition to InGame
    SceneFlag = 5;

    // Unload loading textures
    iVar1 = 0;
    do {
        UnloadImage(iVar1 + 0x1e);
        iVar1++;
    } while (iVar1 < 3);

    ClearInput(1);   // CharList_Init(1)
    // DESVIACION: las pulsaciones del login/selección no son atajos del mundo.
    // Consumir el bit pendiente y recordar las teclas aún mantenidas evita
    // abrir paneles al entrar, sin repetirlas hasta una pulsación nueva.
    for (int key=8;key<256;++key) (void)PressKey(key);
}

// Scene_Login.cpp
// Scene_Login @ 0x00521630  (port directo desde IDA Hex-Rays)
//
// Renderiza el fondo 3D + UI 2D de la pantalla de login.
// Delega a Scene_Login_ServerSelect cuando sub-estado == 0.
//
// ── SIGNATURA ─────────────────────────────────────────────────────────────────
//
//   bool __cdecl Scene_Login(HDC hDC)
//
// ── MAPEO FUN_XXXX → nombre real IDA ──────────────────────────────────────────
//   GL_BeginViewport → BeginOpengl(x,y,w,h)          — setup 3D: push PROJ+MV, persp, rota cam
//   Terrain_Render → Terrain_Render()
//   Entity_RenderAll_3D → Entity_RenderAll_3D()
//   RenderBugs → RenderBugs()                  — (no era Entity_Render_Sprites)
//   FUN_0046c3e0 → Trail_RenderAll()             — (no era Particle_Render)
//   GL_BeginSprite → BeginSprite()                 — sólo push MV + loadIdentity
//   Render_DrawSpritePool → RenderSprites()               — (no era Portal_Render)
//   RenderParticles → RenderParticles()             — (no era ItemDrop_Render_2)
//   GL_Begin2D → BeginBitmap()                 — setup 2D ortho
//   GL_SetBlendSrcOver → EnableAlphaTest(flag)         — (no era GL_SetMode)
//   GL_DrawTexture → RenderBitmap(id,x,y,w,h,u0,v0,u1,v1,fx,fy)
//   UI_RenderText → RenderText
//   UI_RenderInputField → RenderInputText
//   GL_SetBlendAdditive → EnableAlphaBlend()            — (no era Frame_UpdateTimer)
//   GL_ResetState → DisableAlphaBlend()           — (no era GL_ResetBlend)
//   RenderErrorMessage → RenderErrorMessage()          — (no era Chat_Render)
//   Scene_MapTick → Scene_MapTick()               — (no era UI_Render)
//   UI_RenderNotices → RenderNotices()               — (no era StatusBar_Render)
//   UI_RenderChatLogOverlay → sub_480980 (chat log render)  — g_bUseChatListBox
//   UI_UpdateFpsCounter → RenderDebugWindow()
//   RenderHelpWindow → RenderHelpWindow()
//   Cursor_Render → RenderCursor()                — (no era Minimap_Render)
//   RenderInfomation3D → RenderInfomation3D()          — (no era Cursor_Render)
//   GL_End2D → EndBitmap()                   — 2x glPopMatrix (balancea BeginBitmap+BeginSprite)
//   GL_EndOpenGL → EndOpengl()                   — pop MV + pop PROJ (balancea BeginOpengl)
//
// ── GLOBALS ───────────────────────────────────────────────────────────────────
//   InitLogIn   — InitLogIn (guard)
//   LoginSubState   — login sub-state
//   FogEnable   — FogEnable
//   HudTextVisibleFlag   — byte flag reset
//   LegacyInputTextWidth   — InputTextWidth
//   m_dwTextColor   — m_dwTextColor
//   SetBackgroundTextColor   — m_dwBackColor
//   DAT_055c9fec   — m_hFontDC (HDC usado para GetTextExtentPointA)
//   DAT_055ca00c   — g_hFont
//   AnimatedDialogY   — base Y panel credenciales
//   MouseX/4278 — MouseX/MouseY
//   ConnectStartTick   — tick base progress bar
//   CameraWalkCut   — fade state
//   CurrentCameraCount   — fade counter
//   DAT_0056156c   — WindowWidth
//   g_bUseChatListBox   — g_bUseChatListBox
//   SceneFlag   — SceneFlag
//   LoginRetryCount   — retry counter



// Scene_Login @ 0x00521630


uint Scene_Login(void)
{
    char     cVar1;
    int      iVar2, iVar3;
    DWORD    DVar4;
    uint     uVar6, uVar7;
    char    *pcVar8, *pcVar9;
    tagSIZE *ptVar10;
    tagSIZE  tStack_74, tStack_6c;
    char     acStack_64[100];

    if (InitLogIn == '\0')
        return 0;

    FogEnable = 0;
    HudTextVisibleFlag = 0;
    Gfx::ClearColor(0, 0, 0, 1.0f);
    GL_BeginViewport(0, 0x50, 0x280, 0x140);   // BeginOpengl(0, 80, 640, 320)

    // ── 3D background render (orden exacto de IDA) ───────────────────────────
    Terrain_Render();    // Terrain_Render
    Entity_RenderAll_3D();
    RenderBugs();    // RenderBugs
    Trail_RenderAll();
    GL_BeginSprite();    // BeginSprite — push MV, loadIdentity
    Render_DrawSpritePool();    // RenderSprites
    RenderParticles();    // RenderParticles
    Gfx::PopMatrix();     // balancea BeginSprite
    // DESVIACION: antialiasing y nitidez opcionales sobre la imagen 3D.
    Gfx::PostProcess(gUserSettings.GetAntialiasing(), gUserSettings.SharpnessAmount());
    GL_Begin2D();    // BeginBitmap — setup 2D ortho

    // ── Font / color setup ────────────────────────────────────────────────────
    LegacyInputTextWidth = 0x77;                  // InputTextWidth = 119
    GL_SetBlendSrcOver('\x01');                 // EnableAlphaTest(1)
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    m_dwTextColor = 0xffd2e6ff;            // m_dwTextColor
    SetBackgroundTextColor = 0;                     // m_dwBackColor
    gFont.SelectFont((HDC)(uintptr_t)gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_NORMAL));

    // ── Credential input panel (sub-states 2..3) ─────────────────────────────
    iVar3 = AnimatedDialogY;
    if ((1 < LoginSubState) && (LoginSubState < 4)) {
        tStack_74.cx = AnimatedDialogY;
        GL_DrawTexture(0xc, 195.0f, (float)AnimatedDialogY, 250.0f, 216.0f,
                     0.0f, 0.0f, 0.9765625f, 0.84375f, '\x01', '\x01');
        // Username field
        // IDA 0x521630 L57-60: RenderText(227, y, GlobalText[450]) y [451] son
        // las etiquetas "Cuenta"/"Contrasena".  El port pasaba (LPCSTR)LegacyUsernameDispBuf,
        // o sea el VALOR del global como puntero en vez de la direccion del buffer
        // (LegacyUsernameDispBuf = GlobalText[450]; LegacyChatFilterWords = [457] ya estaba mapeado y
        // 0x07d4b4b0 - 0x07d4ac7c = 2100 = 7*300).
        UI_RenderText(0xe3, iVar3 + 0x32, GlobalText[450], (LPSIZE)0x0, '\0', 0);
        UI_RenderInputField(0x127, iVar3 + 0x32, 0);
        // Password field
        UI_RenderText(0xe3, iVar3 + 0x48, GlobalText[451], (LPSIZE)0x0, '\0', 0);
        UI_RenderInputField(0x127, iVar3 + 0x48, 1);

        // OK button hit-test
        tStack_74.cx = iVar3 + 0x5f;
        if ((0x142 < MouseX) &&
            ((MouseX < 0x189) && (tStack_74.cx <= MouseY)) &&
            (MouseY < iVar3 + 0x72))
        {
            GL_DrawTexture(0xd, 323.0f, (float)tStack_74.cx, 70.0f, 19.0f,
                         0.0f, 0.0f, 0.546875f, 0.59375f, '\x01', '\x01');
        }
        ptVar10 = &tStack_74;
        iVar2 = Platform::TextLength((LPCSTR)BtnTextOk);
        gFont.MeasureText(gFont.GetTextDC(), (LPCSTR)BtnTextOk, iVar2, ptVar10);
        UI_RenderText(0x165 - ((uint)(tStack_74.cx * 0x280) / gWindow.GetWidth() >> 1),
                     iVar3 + 100, (LPCSTR)BtnTextOk, (LPSIZE)0x0, '\0', 0);

        // Exit/Cancel button hit-test
        tStack_74.cx = iVar3 + 0xb4;
        if (((0x11c < MouseX) && (MouseX < 0x163)) &&
            ((tStack_74.cx <= MouseY) && (MouseY < iVar3 + 200)))
        {
            GL_DrawTexture(0xe, 285.0f, (float)tStack_74.cx, 70.0f, 20.0f,
                         0.0f, 0.0f, 0.546875f, 0.625f, '\x01', '\x01');
        }
        ptVar10 = &tStack_74;
        iVar2 = Platform::TextLength((LPCSTR)BtnTextExit);
        gFont.MeasureText(gFont.GetTextDC(), (LPCSTR)BtnTextExit, iVar2, ptVar10);
        UI_RenderText(0x13f - ((uint)(tStack_74.cx * 0x280) / gWindow.GetWidth() >> 1),
                     iVar3 + 0xb9, (LPCSTR)BtnTextExit, (LPSIZE)0x0, '\0', 0);
    }

    // ── Version strings (bottom of screen) ───────────────────────────────────
    LegacyInputTextWidth = 0x100;                 // InputTextWidth = 256
    Gfx::Color3f(0.8f, 0.7f, 0.6f);
    uVar6 = 0xffffffff;
    m_dwTextColor = 0xffffffff;

    // Version string 1 (memcpy loop generado por MSVC)
    pcVar8 = &LegacyVersionStr1;
    do {
        pcVar9 = pcVar8;
        if (uVar6 == 0) break;
        uVar6--;
        pcVar9 = pcVar8 + 1;
        cVar1  = *pcVar8;
        pcVar8 = pcVar9;
    } while (cVar1 != '\0');
    uVar6 = ~uVar6;
    pcVar8 = pcVar9 - uVar6;
    pcVar9 = acStack_64;
    for (uVar7 = uVar6 >> 2; uVar7 != 0; uVar7--) {
        *(undefined4 *)pcVar9 = *(undefined4 *)pcVar8;
        pcVar8 += 4; pcVar9 += 4;
    }
    SetBackgroundTextColor = 0x80000000;
    for (uVar6 = uVar6 & 3; uVar6 != 0; uVar6--) {
        *pcVar9 = *pcVar8; pcVar8++; pcVar9++;
    }
    ptVar10 = &tStack_6c;
    iVar3   = Platform::TextLength(acStack_64);
    gFont.MeasureText(gFont.GetTextDC(), acStack_64, iVar3, ptVar10);
    UI_RenderText(0x14f - (uint)(tStack_6c.cx * 0x280) / gWindow.GetWidth(),
                 0x1df - (uint)(tStack_6c.cy * 0x280) / gWindow.GetWidth(),
                 acStack_64, (LPSIZE)0x0, '\0', 0);

    // GlobalText[455] = ' Todos los derechos reservados.' (arranca en x=335)
    uVar6  = 0xffffffff;
    pcVar8 = &LegacyVersionStr2;
    do {
        pcVar9 = pcVar8;
        if (uVar6 == 0) break;
        uVar6--;
        pcVar9 = pcVar8 + 1;
        cVar1  = *pcVar8;
        pcVar8 = pcVar9;
    } while (cVar1 != '\0');
    uVar6 = ~uVar6;
    pcVar8 = pcVar9 - uVar6;
    pcVar9 = acStack_64;
    for (uVar7 = uVar6 >> 2; uVar7 != 0; uVar7--) {
        *(undefined4 *)pcVar9 = *(undefined4 *)pcVar8;
        pcVar8 += 4; pcVar9 += 4;
    }
    for (uVar6 = uVar6 & 3; uVar6 != 0; uVar6--) {
        *pcVar9 = *pcVar8; pcVar8++; pcVar9++;
    }
    ptVar10 = &tStack_6c;
    iVar3   = Platform::TextLength(acStack_64);
    gFont.MeasureText(gFont.GetTextDC(), acStack_64, iVar3, ptVar10);
    // IDA 0x521630 L92: `RenderText(335, 479 - 640*cy/WindowWidth, String, 0,0,0)`.
    // Estaba en x=0 y la de abajo en 335, o sea cruzadas: el copyright y la
    // version salian pegados en el centro.
    UI_RenderText(0x14f, 0x1df - (uint)(tStack_6c.cy * 0x280) / gWindow.GetWidth(),
                 acStack_64, (LPSIZE)0x0, '\0', 0);

    // GlobalText[456] = 'Version: %s - by kayito' (borde izquierdo)
    // IDA 0x521630 L93: `sprintf(String, GlobalText[456], m_ExeVersion)`.
    // Faltaba el segundo argumento, asi que el %s de
    // "Version: %s - by kayito" tomaba basura del stack.  m_ExeVersion es
    // ConfigLoginVersion, que Config_Load llena desde config.ini [LOGIN]/Version;
    // si esa clave no existe queda vacio, que es lo fiel.
    crt_sprintf(acStack_64, &LegacyVersionStr3Fmt, ConfigLoginVersion);
    ptVar10 = &tStack_6c;
    iVar3   = Platform::TextLength(acStack_64);
    gFont.MeasureText(gFont.GetTextDC(), acStack_64, iVar3, ptVar10);
    // IDA 0x521630 L96: esta va en x=0.
    UI_RenderText(gWindow.PanelOrigin(Ui::WindowLeft), 0x1df - (uint)(tStack_6c.cy * 0x280) / gWindow.GetWidth(),
                 acStack_64, (LPSIZE)0x0, '\0', 0);

    // ── Sub-state dispatch ────────────────────────────────────────────────────
    if (LoginSubState == 0)
        Scene_Login_ServerSelect();

    if ((LoginSubState == 1) || (LoginSubState == 0xc)) {
        // Connecting / Timeout: progress bar + cancel button
        Gfx::Color3f(0.5f, 0.5f, 0.5f);
        GL_DrawTexture(0xf0, 213.0f, 228.0f, 213.0f, 64.0f,
                     0.0f, 0.0f, 0.83203125f, 1.0f, '\x01', '\x01');
        Gfx::Color3f(1.0f, 1.0f, 1.0f);
        GL_SetBlendAdditive();   // EnableAlphaBlend

        // Progress bar track
        GL_DrawTexture(0x13, 220.0f, 240.0f, 200.0f, 16.0f,
                     0.0f, 0.0f, 0.78125f, 1.0f, '\x01', '\x01');

        // Progress bar fill
        DVar4 = Platform::GetTimer().Ticks();
        if (DVar4 - ConnectStartTick < 15000) {
            DVar4 = Platform::GetTimer().Ticks();
            iVar3 = DVar4 - ConnectStartTick;
        } else {
            iVar3 = 15000;
        }
        tStack_74.cx = (LONG)(float)(((uint)(iVar3 * 200) / 75000) * 5);
        GL_DrawTexture(0x14, 220.0f, 240.0f, (float)tStack_74.cx, 16.0f,
                     0.0f, 0.0f, (float)tStack_74.cx * 0.00390625f, 1.0f, '\x01', '\x01');
        GL_ResetState();   // DisableAlphaBlend

        // Cancel button (0xf3=normal, 0xf4=highlighted)
        if (((((MouseX < 0x11d) || (0x162 < MouseX)) ||
              (MouseY < 0x106)) || (0x119 < MouseY)) ||
            ((LoginSubState == 0xc) && (LoginRetryCount < 4)))
        {
            iVar3 = 0xf3;
        } else {
            iVar3 = 0xf4;
        }
        GL_DrawTexture(iVar3, 285.0f, 262.0f, 70.0f, 20.0f,
                     0.0f, 0.0f, 0.546875f, 0.625f, '\x01', '\x01');

        GL_SetBlendSrcOver('\x01');
        ptVar10 = &tStack_74;
        SetBackgroundTextColor = 0x80000000;
        // IDA 0x00521630 L134-136: these reference GlobalText[471] (localized
        // "Conectando..." status string), not the standalone empty buffer
        // MsgConnecting that Ghidra emitted.
        iVar3 = Platform::TextLength((LPCSTR)GlobalText[471]);
        gFont.MeasureText(gFont.GetTextDC(), (LPCSTR)GlobalText[471], iVar3, ptVar10);
        UI_RenderText(0x140 - ((uint)(tStack_74.cx * 0x280) / gWindow.GetWidth() >> 1), 0xd0,
                     (LPCSTR)GlobalText[471], (LPSIZE)0x0, '\0', 0);
    }

    // ── Fade-in effect ────────────────────────────────────────────────────────
    if (CameraWalkCut == 1) {
        if (CurrentCameraCount < 0x10) {
            tStack_74.cx = (LONG)((float)(0x10 - CurrentCameraCount) * 0.0625f);
            Gfx::Color3f((float)tStack_74.cx, (float)tStack_74.cx * 0.9f, (float)tStack_74.cx * 0.8f);
        } else {
            CameraWalkCut = 2;
        }
    }

    // ── Final subsystems (nombres corregidos desde IDA) ──────────────────────
    RenderErrorMessage();    // RenderErrorMessage
    Scene_MapTick();    // Scene_MapTick
    UI_RenderNotices();    // RenderNotices
    if ((g_bUseChatListBox == 1) || (SceneFlag != 5))
        UI_RenderChatLogOverlay();   // sub_480980 — chat log render
    UI_UpdateFpsCounter();    // RenderDebugWindow
    RenderHelpWindow();    // RenderHelpWindow
    Cursor_Render();    // RenderCursor
    RenderInfomation3D();    // RenderInfomation3D

    // ── Teardown (port exacto de IDA: EndBitmap + EndOpengl) ─────────────────
    GL_End2D();    // EndBitmap  — 2x glPopMatrix
    GL_EndOpenGL();    // EndOpengl  — pop MV + pop PROJ
    return 1;
}

// Scene_Login_ServerSelect.cpp
// Scene_Login_ServerSelect @ 0x0051F020   (375 lines decompiled)
//
// Renders the server-selection panel shown in Login sub-state 0.
// Called directly from Scene_Login when LoginSubState == 0.
//
// ─── SERVER LIST DATA ──────────────────────────────────────────────────────────
//
//  Base array : ServerListBuffer
//  Stride     : 0x21e bytes per server-group entry
//  Count      : 24 entries  (0x83a7ac6 - 0x83a45d8) / 0x21e
//
//  Server group entry layout (offsets from entry base):
//    +0x00  char[20]  name          — display name of the server group
//    +0x14  byte      num_channels  — how many sub-servers/channels
//    +0x15  byte      pvp_flag      — 0 = Non-PVP column, 1 = PVP column
//                                    (derived in 2nd pass: name contains '2' → PVP)
//    +0x2c  ushort    channel_id    — first channel's ID (mod 20 + 1 = display index)
//    +0x2e  byte      load          — server load byte:
//                                      0x80+ = FULL  (red tint)
//                                      0..99 = LOW   (green tint)
//                                      100+  = NORMAL (white tint)
//
//  Sub-server (channel) stride within entry: 0x1a bytes
//  So channel[i] load is at: entry+0x2e + i*0x1a
//      channel[i] id  is at: entry+0x2c + i*0x1a  (ushort)
//
//  ServerEntryActiveFlag = &ServerListBuffer + 0x14  (alias: start of num_channels field)
//  ServerChannelLoad = &ServerListBuffer + 0x2e  (alias: start of load bytes)
//
// ─── SELECTION STATE ───────────────────────────────────────────────────────────
//
//  ServerSelectHi  g_SelectedServer     — index of highlighted server group (-1 = none)
//  ServerSelectLo  g_SelectedChannel    — index of highlighted channel within group
//  LegacyInputTextWidth                       — set to 0x100 on entry (scissor/clip enable?)
//  m_dwTextColor                       — set to 0xffffffff (clip mask full)
//  SetBackgroundTextColor                       — set to 0 then 0x80000000
//
// ─── RENDERING LAYOUT (640×480 reference coords) ───────────────────────────────
//
//  PASS 1 — format server name strings into stack buffer (100 bytes each):
//    Uses crt_sprintf(buf, fmt) to build display strings like:
//      "%s %s"          → single channel entry (offline/maintenance)
//      "%s %d Non-PVP %s" → non-PVP channel with number and load status
//      "%s %d PVP %s"    → PVP channel with number and load status
//    Format string addresses encode load status:
//      Fmt_ServerRowFull_A   = full  (server full)
//      Fmt_ServerRowFull_B   = normal
//      Fmt_ServerRowFull_C   = low load
//      Fmt_ServerRow_A = PVP + channel_num + full
//      Fmt_ServerRow_B = PVP + channel_num + normal
//      Fmt_ServerRow_C = PVP + channel_num + low
//      Fmt_ServerRow_D = Non-PVP + channel_num + full
//      Fmt_ServerRow_E = Non-PVP + channel_num + normal
//      Fmt_ServerRow_F = Non-PVP + channel_num + low
//
//  PASS 2 — tag PVP servers:
//    For each entry: if server_name[X] == '2' → pvp_flag=1, else pvp_flag=0
//    Counts: iVar8 = num PVP servers, iVar10 = num Non-PVP servers
//
//  PASS 3 — draw server group list (two columns):
//    Non-PVP column  x=0x96 (150px),  row y advances +16 per entry
//    PVP    column   x=0x177 (375px), row y advances +16 per entry
//
//    Per entry:
//      If selected (iVar8 == ServerSelectHi):
//        Tex 0x12 quad at (0xa0, y, 160, 16)   Non-PVP selected
//        Tex 0x12 quad at (0x16d, y, 160, 16)  PVP selected
//        glColor3f(1.0, 1.0, 1.0)              — full brightness
//      Else:
//        Tex 0x12 quad at (0x96, y, 150, 16)   Non-PVP normal
//        Tex 0x12 quad at (0x177, y, 150, 16)  PVP normal
//        glColor3f(0.8, 0.8, 0.8)              — dimmed
//      Text via UI_RenderText: centered at column_x, y+2
//        Width from GetTextExtentPointA → used to center string
//
//  PASS 4 — draw channel sub-list (right panel, only if g_SelectedServer != -1):
//    Panel x=230, w=134, h=20 per channel row
//    Channel count = server[g_SelectedServer].num_channels
//    Max visible channels = (0x18 - num_channels) * 0x14  (scroll clamped)
//
//    Per channel row:
//      Color (R,G,B):
//        load & 0x80 → (1.0 * 0.7f, 1.0 * HalfScale)  = RED   (full)
//        load < 100  → (1.0, 1.0, var)                              = GREEN (low)
//          special: if channel_id%20==0 or ==0xe: B = 0.7f (teal)
//        else        → (0.4f, 0.4f, 0.4f)= WHITE (normal)
//      Selected channel: same colors but at full brightness (fVar3=1.0)
//      Non-selected: fVar3=0.8 (dimmed)
//      Tex 0x12 quad at (230, y, 134, 20)
//      Text: UI_RenderText(0x129 - textWidth/2, y+1, channelNameBuf)
//
//    Load bar (for non-full servers, below channel text):
//      Position: x = ServerSelectX, y = channel_y + ServerSelectRowStep
//      Filled dots  (0..load/5): Tex 0xf6 at (x+i*5, y, 3, 3)
//        Color fades: brighter at right end (iStack00000020 counts 20→0 * fVar3 * 0.1f)
//      Empty dots (load/5..20): Tex 0xf6, gray (fVar3 * 0.1f)
//
//  PASS 5 — selected server IP display:
//    Compares selected server name vs ServerSelectRenderFlag (currently connected server)
//    If match:
//      glColor3f(1.0, 0.3, 0.1)  — orange-red
//      UI_RenderText(0x96, y-0x2e, LegacyServerGroupStr)   — server IP line 1
//      UI_RenderText(0x96, y-0x1f, LegacyServerChanStr)   — server IP line 2
//
// ─── HELPER FUNCTIONS ──────────────────────────────────────────────────────────
//  __chkstk_probe (0x00541c10)
//                — MSVC CRT stack-probe stub, NOT game logic.
//                  Called automatically by the compiler because this function
//                  allocates ~48 KB of locals (24 groups × 20 channels × 100 chars).
//                  Loop: while(EAX > 0x1000) { probe page; EAX -= 0x1000; }
//                  Renamed __chkstk_probe in Ghidra.
//  crt_sprintf(buf,fmt) — sprintf-like into stack buffer
//  GL_DrawTexture(tex,x,y,w,h,u0,v0,u1,v1,f1,f2) — draw textured quad
//  UI_RenderText(x,y,str,sizeOut,center,shadow)   — draw text string
//  Packet_IsValidSockType(a,b)     — lookup/flag check (returns 0 or non-zero → PVP type)



// Scene_Login_ServerSelect @ 0x0051F020
// Renders the server-group + channel selection panel inside the login screen.
// Server list: ServerListBuffer, stride 0x21e, 24 entries.
// Stack allocates ~48 KB of display strings (triggers __chkstk_probe).
int Scene_Login_ServerSelect(void)
{

    char        cVar1;
    byte        bVar2;
    float       fVar3, fVar18, fVar20;
    // fVar4: "current Y of last drawn row" en Pass 3 (float-but-really-int).
    // Pass 4 la lee para posicionar la columna de canales. Se inicializa a 0xdd
    // (221, el tope que asigna iStartY cuando hay poca lista) para que, si
    // ServerSelectHi != -1, Pass 4 use un Y razonable. Pass 3 usa iYNonPvp/iYPvp
    // locales y sincroniza fVar4 al final.
    float       fVar4 = 0.0f;
    int         iVar5, iVar8, iVar10;
    uint        uVar6;
    char       *pcVar7, *pcVar13;
    undefined1 *puVar9, *puVar12;
    byte       *pbVar11, *pbVar14;
    LPCSTR      lpString;
    bool        bVar15;
    undefined8  uVar16;
    // float (en el decomp era undefined4): glColor3f recibe el valor, no el bit-pattern.
    float       uVar17;
    int         iStack00000004;
    float       fStack00000008, fStack0000000c, fStack00000014, fStack00000018;
    int         iStack0000001c, iStack00000020;
    LPSIZE      ptVar19;
    undefined1 *puStack00000010;
    // Grupos de servidor x canales x 100 bytes por nombre.
    //
    // DESBORDE (2026-10-02): estaba en 24 grupos, pero el loop de Pass 1 recorre
    // 25 -- su cota es `ServerListBuffer + 0x34ee` y 0x34ee/0x21e = 25, y el array
    // global da para eso (0x3600 = 13824 >= 25*0x21e).  El grupo 24 escribia en
    // chan_buf + 24*20*100 = 48000, o sea el primer byte DESPUES del buffer.
    // En Debug el padding del frame se lo comia; en Release reventaba la cookie
    // de /GS -- y como esta funcion se inlinea dentro de Scene_Login, la cookie
    // que saltaba era la de Scene_Login (de ahi el stack confuso).
    // El slot 24 lo usa el protocolo: Recv_ServerList manda ahi al grupo 12.
    enum { SRV_GROUPS = 25, SRV_CHANS = 20, SRV_NAMELEN = 100 };
    char        chan_buf[SRV_GROUPS * SRV_CHANS * SRV_NAMELEN];
    SIZE        text_size;

    /* __chkstk_probe(); */  // MSVC stack-frame allocator stub, not game logic

    iVar8  = 0;
    puVar9 = (undefined1*)chan_buf;
    LegacyInputTextWidth = 0x100;
    iStack00000004 = 0;
    puVar12 = (undefined1*)&ServerListBuffer;

    // ── PASS 1: format channel name strings ──────────────────────────────────
    // IDA reference (0x0051F020):
    //   Single-ch : sprintf(buf, "%s %s", name, status)
    //   Multi NON-PVP channel: sprintf(buf, "%s-%d(Non-PVP) %s", name, chNum, status)
    //   Multi PVP channel:     sprintf(buf, "%s-%d %s", name, chNum, status)
    //   status = GlobalText[560/561/562]   (FULL/NORMAL/LOW)
    //
    // Desviación: status con strings fijos (acá no hay GlobalText[] cargado).
    {
        const char* STATUS_FULL   = "FULL";
        const char* STATUS_NORMAL = "NORMAL";
        const char* STATUS_LOW    = "LOW";

        do {
            pbVar11 = puVar12 + 0x2e;   // load byte of first channel
            puStack00000010 = puVar9;
            const char* serverName = (const char*)puVar12;    // +0x00 = name (null-term)
            unsigned char numCh    = (unsigned char)puVar12[0x14];
            // numCh sale crudo del paquete F4/02 (un byte, hasta 255) mientras
            // que chan_buf reserva SRV_CHANS por grupo: sin este clamp un server
            // que reporte mas canales escribe sobre el grupo siguiente y, en el
            // ultimo, fuera del buffer.
            if (numCh > SRV_CHANS) numCh = SRV_CHANS;

            if (numCh == 1) {
                // Single-channel entry
                const char* status;
                if ((*pbVar11 & 0x80) == 0x80)            status = STATUS_FULL;
                else if ((*pbVar11 & 0x7f) < 100)         status = STATUS_LOW;
                else                                       status = STATUS_NORMAL;
                crt_sprintf((char*)puVar9, "%s %s", serverName, status);
                puStack00000010 = puVar9;
            } else if (numCh != 0) {
                iVar10 = 0;
                do {
                    int chNum = (int)((unsigned)*(unsigned short *)(pbVar11 - 2) % 0x14 + 1);
                    int isPvp = Packet_IsValidSockType(iStack00000004, chNum);
                    const char* status;
                    if ((*pbVar11 & 0x80) == 0x80)        status = STATUS_FULL;
                    else if ((*pbVar11 & 0x7f) < 100)     status = STATUS_LOW;
                    else                                   status = STATUS_NORMAL;

                    char* outBuf = chan_buf + (iVar8 + iVar10) * 100;
                    if (isPvp == 0) {
                        // Non-PVP channel
                        crt_sprintf(outBuf, "%s-%d(Non-PVP) %s", serverName, chNum, status);
                    } else {
                        // PVP channel (Open-PVP i.e. sin etiqueta)
                        crt_sprintf(outBuf, "%s-%d %s", serverName, chNum, status);
                    }
                    iVar10++;
                    pbVar11 = pbVar11 + 0x1a;   // next channel (stride 0x1a)
                } while (iVar10 < (int)numCh);
            }
            puVar12 = puVar12 + 0x21e;   // next server group
            iStack00000004++;
            puVar9 = puStack00000010 + 2000;
            iVar8  = iVar8 + 0x14;
        } while (reinterpret_cast<char*>(puVar12) < ServerListBuffer + 0x34ee);
    }

    // ── PASS 2: tag PVP/non-PVP groups, count each ───────────────────────────
    iVar8  = 0;   // PVP count
    iVar10 = 0;   // non-PVP count
    pcVar7 = (char*)&ServerEntryActiveFlag;   // pvp_flag field of first entry (+0x14 from base)
    do {
        if (*pcVar7 != '\0') {
            // strlen of server name (pcVar7 - 0x14)
            uVar6  = 0xffffffff;
            pcVar13 = pcVar7 - 0x14;
            do {
                if (uVar6 == 0) break;
                uVar6--;
                cVar1 = *pcVar13;
                pcVar13++;
            } while (cVar1 != '\0');
            // If last relevant char in name == '2' → PVP server
            if (pcVar7[static_cast<ptrdiff_t>(~uVar6) - 0x16] == '2') {
                pcVar7[1] = '\x01';   // pvp_flag = 1
                iVar8++;
            } else {
                pcVar7[1] = '\0';
                iVar10++;
            }
        }
        pcVar7 = pcVar7 + 0x21e;
    } while (pcVar7 < ServerListBuffer + 0x3502);

    // ── PASS 3: draw two-column server group list ─────────────────────────────
    puStack00000010 = puVar9;
    Gfx::Color3f(1.0f, 1.0f, 1.0f);

    // Compute base Y for non-PVP column
    // Los slots de Y son int32 (Ghidra los tipó float, pero el asm los usa como
    // int, bit-pattern 0xdd=221): Y_top = min(0x1bc - 16*N, 0xdd).
    int iYNonPvp;   // current non-PVP row Y (bumped +16 per entry)
    int iYPvp;      // current PVP row Y
    {
        int iStartY = iVar10 * -0x10 + 0x1bc;   // 444 - 16*non_pvp_count
        // IDA: v10 = 220 default; if (444-16*v8 <= 220) v10 = 444-16*v8.
        // Equivale a min(220, 444-16*v8). Cap a 0xdc=220, NO 0xdd=221.
        if (iStartY > 0xdc)                      // cap top at Y=220
            iStartY = 0xdc;
        iYNonPvp = iStartY;
        iYPvp    = ((iVar10 - iVar8) + -1) * 0x10 + iStartY;
        // Bridge: Pass 4/5 leen fStack00000008 como "PVP base Y" y fVar4 como
        // "non-PVP base Y" para posicionar la columna de canales. IDA usa v10
        // (non-PVP base Y) en `v21 = 16 * v23 - 10 * v20 + v10 + 8`.
        fStack00000008 = (float)iYPvp;
        fVar4          = (float)iStartY;   // non-PVP base Y, leído por Pass 4
    }

    m_dwTextColor = 0xffffffff;
    iVar8 = 0;
    SetBackgroundTextColor = 0;
    lpString = (LPCSTR)&ServerListBuffer;

    do {
        if (lpString[0x14] != '\0') {
            int iDrawY;   // Y where this row's quad + text draw
            if (lpString[0x15] == '\0') {
                // Non-PVP entry
                iVar10 = 0x96;
                iDrawY = iYNonPvp;
                iYNonPvp += 0x10;
                iStack00000004 = 0x96;
                if (iVar8 != ServerSelectHi) goto LAB_0051f314;
                iVar10 = 0xa0;
                uVar17 = 1.0f;         // selected: full brightness
                iStack00000004 = 0xa0;
            } else {
                // PVP entry
                iVar10 = 0x177;
                iDrawY = iYPvp;
                iYPvp += 0x10;
                iStack00000004 = 0x177;
                if (iVar8 == ServerSelectHi) {
                    iVar10 = 0x16d;
                    uVar17 = 1.0f;         // selected
                    iStack00000004 = 0x16d;
                } else {
LAB_0051f314:
                    uVar17 = 0.8f;         // not selected: dimmed
                }
            }
            Gfx::Color3f(uVar17, uVar17, uVar17);
            GL_DrawTexture(0x12, (float)iStack00000004, (float)iDrawY,
                         70.0f, 16.0f, 0.0f, 0.0f, 0.5234375f, 0.9375f, '\x01', '\x01');
            ptVar19 = &text_size;
            iVar5 = Platform::TextLength(lpString);
            gFont.MeasureText(gFont.GetTextDC(), lpString, iVar5, ptVar19);
            UI_RenderText((iVar10 - ((uint)(text_size.cx * 0x280) / gWindow.GetWidth() >> 1)) + 0x23,
                         iDrawY + 2, lpString, (LPSIZE)0x0, '\0', 0);
        }
        lpString = lpString + 0x21e;
        iVar8++;
    } while (lpString < ServerListBuffer + 0x34ee);

    // ── PASS 4: draw channel sub-list for selected server ─────────────────────
    iVar8 = ServerSelectHi;
    if (ServerSelectHi != -1) {
        iVar8 = ServerSelectHi * 0x21e;
        if ((&ServerEntryGroupFlag)[iVar8] == '\0') {
            // Non-PVP server: find Y position by counting preceding non-PVP entries
            iStack00000004 = 0;
            pcVar7 = (char*)&ServerEntryActiveFlag;
            do {
                pbVar14 = (byte*)&ServerListBuffer + iVar8;
                pbVar11 = (byte *)(pcVar7 - 0x14);
                do {
                    bVar2 = *pbVar11;
                    bVar15 = bVar2 < *pbVar14;
                    if (bVar2 != *pbVar14) { iVar10 = (1 - (uint)bVar15) - (uint)(bVar15 != 0); goto LAB_0051f4b0; }
                    if (bVar2 == 0) break;
                    bVar2 = pbVar11[1]; bVar15 = bVar2 < pbVar14[1];
                    if (bVar2 != pbVar14[1]) { iVar10 = (1 - (uint)bVar15) - (uint)(bVar15 != 0); goto LAB_0051f4b0; }
                    pbVar11 += 2; pbVar14 += 2;
                } while (bVar2 != 0);
                iVar10 = 0;
LAB_0051f4b0:
                iVar5 = iStack00000004;
                if (iVar10 == 0) goto LAB_0051f4d9;
                if ((*pcVar7 != '\0') && (pcVar7[1] == '\0'))
                    iStack00000004++;
                pcVar7 = pcVar7 + 0x21e;
            } while (pcVar7 < ServerListBuffer + 0x3502);
            iVar5 = 0;
LAB_0051f4d9:
            // ServerEntryActiveFlag es `*(DWORD*)(...)` lvalue → &DAT es DWORD*, así que
            // (&DAT)[iVar8] avanzaría iVar8*4 bytes. Disasm @ 0x0051f44e/4db
            // muestra `MOV AL, byte ptr [ECX + 0x83a45ec]` con ECX=iVar8 (byte
            // offset): se castea la base a char* para byte arith.
            uVar6  = (uint)*((unsigned char*)&ServerEntryActiveFlag + iVar8);
            iVar10 = iVar5 * 0x10 + uVar6 * -10 + 8 + (int)fVar4;
        } else {
            // PVP server: find Y position by counting preceding PVP entries
            iStack00000004 = 0;
            pcVar7 = (char*)&ServerEntryActiveFlag;
            do {
                pbVar11 = (byte *)(pcVar7 - 0x14);
                pbVar14 = (byte*)&ServerListBuffer + iVar8;
                do {
                    bVar2 = *pbVar11; bVar15 = bVar2 < *pbVar14;
                    if (bVar2 != *pbVar14) { iVar10 = (1 - (uint)bVar15) - (uint)(bVar15 != 0); goto LAB_0051f428; }
                    if (bVar2 == 0) break;
                    bVar2 = pbVar11[1]; bVar15 = bVar2 < pbVar14[1];
                    if (bVar2 != pbVar14[1]) { iVar10 = (1 - (uint)bVar15) - (uint)(bVar15 != 0); goto LAB_0051f428; }
                    pbVar11 += 2; pbVar14 += 2;
                } while (bVar2 != 0);
                iVar10 = 0;
LAB_0051f428:
                iVar5 = iStack00000004;
                if (iVar10 == 0) goto LAB_0051f44c;
                if ((*pcVar7 != '\0') && (pcVar7[1] == '\x01'))
                    iStack00000004++;
                pcVar7 = pcVar7 + 0x21e;
            } while (pcVar7 < ServerListBuffer + 0x3502);
            iVar5 = 0;
LAB_0051f44c:
            uVar6  = (uint)*((unsigned char*)&ServerEntryActiveFlag + iVar8);  // byte arith (ver arriba)
            iVar10 = iVar5 * 0x10 + uVar6 * -10 + 8 + (int)fStack00000008;
        }

        // Clamp scroll
        iVar5 = (0x18 - uVar6) * 0x14;
        if (iVar5 <= iVar10) iVar10 = iVar5;

        // Render each channel row
        iVar5 = 0;
        if (uVar6 != 0) {
            fStack00000018 = 0.0f;
            iStack00000004 = iVar10;
            do {
                fVar4 = fStack00000018;
                fVar3 = 1.0f;
                if (iVar5 != ServerSelectLo)
                    fVar3 = 0.8f;   // not selected → dim

                // Color by load
                // ServerChannelLoad es `*(WORD*)(...)` y ServerChannelId es `*(DWORD*)(...)`
                // lvalues: indexar `(&DAT)[idx]` o `&DAT+idx` multiplicaría el offset por
                // 2/4. Disasm @ 0x0051f538/540:
                //   MOV AX,word ptr [ECX+EBP*1+0x83a4604]   ; channel_id
                //   MOV CL,byte ptr [ECX+EBP*1+0x83a4606]   ; load byte
                // ECX=server*0x21e, EBP=chan*0x1a (ambos byte offsets).
                if ((*((unsigned char*)&ServerChannelLoad + (int)fStack00000018 + iVar8) & 0x80) == 0x80) {
                    // FULL: red-ish
                    fVar18 = fVar3 * 0.7f;
                    fVar20 = fVar3 * HalfScale;
                } else if ((*((unsigned char*)&ServerChannelLoad + (int)fStack00000018 + iVar8) & 0x7f) < 100) {
                    // LOW: greenish; special teal for channel_id % 20 == 0 or 14
                    fVar18 = fVar3;
                    if (((uint)*(ushort *)((char*)&ServerChannelId + (int)fStack00000018 + iVar8) % 0x14 == 0) ||
                        (fVar20 = fVar3,
                         (uint)*(ushort *)((char*)&ServerChannelId + (int)fStack00000018 + iVar8) % 0x14 == 0xe))
                    {
                        fVar20 = fVar3 * 0.7f;
                    }
                } else {
                    // NORMAL: white
                    fStack00000008 = fVar3 * 0.4f;
                    fVar18 = fStack00000008; fVar20 = fStack00000008;
                }
                Gfx::Color3f(fVar3, fVar18, fVar20);

                // Channel background quad
                fVar18 = (float)iStack00000004;
                GL_DrawTexture(0x12, 230.0f, fVar18, 134.0f, 20.0f,
                             0.0f, 0.0f, 0.5234375f, 0.9375f, '\x01', '\x01');

                // Channel name text
                // El indice sale de ServerSelectHi (grupo elegido) y iVar5
                // (canal).  Con el flujo ConnectServer el server cae en el slot
                // 23, o sea pegado al borde del buffer, asi que se acota antes
                // de leer en vez de confiar en los dos valores.
                {
                    int chanIdx = iVar5 + ServerSelectHi * SRV_CHANS;
                    if (chanIdx < 0) chanIdx = 0;
                    if (chanIdx >= SRV_GROUPS * SRV_CHANS) chanIdx = SRV_GROUPS * SRV_CHANS - 1;
                    char* chanName = chan_buf + chanIdx * SRV_NAMELEN;

                    ptVar19 = &text_size;
                    iVar8 = Platform::TextLength(chanName);
                    gFont.MeasureText(gFont.GetTextDC(), chanName, iVar8, ptVar19);
                    UI_RenderText(0x129 - ((uint)(text_size.cx * 0x280) / gWindow.GetWidth() >> 1),
                                 iStack00000004 + 1, chanName, (LPSIZE)0x0, '\0', 0);
                }

                // Load bar (only for non-full servers)
                // WORD lvalue → byte arith (char* cast), igual que arriba.
                if ((*((unsigned char*)&ServerChannelLoad + ServerSelectHi * 0x21e + (int)fVar4) & 0x80) != 0x80) {
                    uVar6 = *((unsigned char*)&ServerChannelLoad + ServerSelectHi * 0x21e + (int)fVar4) & 0x7f;
                    if (100 < uVar6) uVar6 = 100;
                    uVar6 = uVar6 / 5;   // 0..20 dots
                    fStack00000008 = 0.0f;
                    if (uVar6 != 0) {
                        // Filled dots (gradient: darker on left, brighter on right)
                        fVar20 = fVar18 + ServerSelectRowStep;
                        iStack0000001c = 0;
                        iStack00000020 = 0x14;
                        do {
                            iVar8 = (int)fStack00000008;
                            fStack0000000c = (float)iStack00000020 * fVar3 * 0.1f;
                            Gfx::Color3f((float)(int)fStack00000008 * fVar3 * 0.1f, fStack0000000c, fStack0000000c);
                            GL_DrawTexture(0xf6, (float)iStack0000001c + ServerSelectX,
                                         fVar20, 3.0f, 3.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
                            fStack00000008 = (float)(iVar8 + 1);
                            iStack00000020--;
                            iStack0000001c += 5;
                            fVar4 = fStack00000018;
                        } while ((int)fStack00000008 < (int)uVar6);
                    }
                    // Empty dots (gray)
                    fStack00000008 = fVar3 * 0.1f;
                    Gfx::Color3f(fStack00000008, fStack00000008, fStack00000008);
                    if (uVar6 < 0x14) {
                        fVar18 = fVar18 + ServerSelectRowStep;
                        fVar3  = (float)(uVar6 * 5);
                        fStack0000000c = fVar18;
                        do {
                            GL_DrawTexture(0xf6, (float)(int)fVar3 + ServerSelectX,
                                         fVar18, 3.0f, 3.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
                            fVar3 = (float)((int)fVar3 + 5);
                        } while ((int)fVar3 < 100);
                    }
                }

                iVar5++;
                iVar8 = ServerSelectHi * 0x21e;
                iStack00000004 += 0x14;
                fStack00000018 = (float)((int)fVar4 + 0x1a);
            } while (iVar5 < (int)(uint)*((unsigned char*)&ServerEntryActiveFlag + iVar8));  // byte arith
        }

        // ── PASS 5: selected server IP display ───────────────────────────────
        m_dwTextColor = 0xffffffff;
        SetBackgroundTextColor = 0x80000000;
        // Literales float (no bit-patterns 0x3fxxxxxx).
        Gfx::Color3f(1.0f, 0.2f, 0.1f);   // orange-red (IP text)

        fVar4   = (float)(int)(intptr_t)puStack00000010;
        pbVar14 = (byte*)&ServerSelectRenderFlag;
        pbVar11 = (byte*)&ServerListBuffer + ServerSelectHi * 0x21e;
        do {
            bVar2 = *pbVar11; bVar15 = bVar2 < *pbVar14;
            if (bVar2 != *pbVar14) { iVar8 = (1 - (uint)bVar15) - (uint)(bVar15 != 0); goto LAB_0051f8b4; }
            if (bVar2 == 0) break;
            bVar2 = pbVar11[1]; bVar15 = bVar2 < pbVar14[1];
            if (bVar2 != pbVar14[1]) { iVar8 = (1 - (uint)bVar15) - (uint)(bVar15 != 0); goto LAB_0051f8b4; }
            pbVar11 += 2; pbVar14 += 2;
        } while (bVar2 != 0);
        iVar8 = 0;
LAB_0051f8b4:
        if (iVar8 == 0) {
            // Currently connected to this server → show IP
            UI_RenderText(0x96, (intptr_t)puStack00000010 - 0x2e, (char*)&LegacyServerGroupStr, (LPSIZE)0x0, '\0', 0);
            UI_RenderText(0x96, (int)fVar4 - 0x1f, (char*)&LegacyServerChanStr, (LPSIZE)0x0, '\0', 0);
            iVar8  = 0;
        }
    }
    return iVar8;
}

// Scene_MapTick.cpp
// Per-frame map/tile update and walk-mode tile dispatch.
//
// Scene_MapTick @ 0x004f64d0 — Scene_MapTick
//
// Manages the map-tile hash table for the current player position.
// Uses HashTable at MAIN_HASH_CLASS and player position at CharacterMachinePtr.
// Dispatches to RenderItemInfo (walk map) or RenderRepairInfo (alt map)
// based on boundary conditions.



// Scene_MapTick — Scene_MapTick
// Updates the tile hash table entry for the local player's tile position.
// If the player has moved outside the current map tile bounds, reloads the map:
//   - Checks bounds: x in [InventoryStartY..0x27f], y in [InventoryStartX..0x1df]
//   - Calls RenderItemInfo or RenderRepairInfo to reload walk/alt map
// Also handles HoveredSkillIndex as a pending map-change request.
void Scene_MapTick(void)
{
  uint uVar2;
  void *pvVar3;
  undefined4 *puVar5;

  GL_ResetState();
  puVar5 = (undefined4*)CharacterMachinePtr;
  HudTextVisibleFlag = 0;
  // IDA Scene_MapTick L32-38: RepairEnable_0 sólo se NORMALIZA a 1; nunca se
  // apaga acá (RepairEnable, 0x07EAA138, vale 0 siempre que la tienda está
  // abierta, y apagarlo cortaría el modo reparación del herrero).
  if (RepairEnableFlag != 0) {
    RepairEnableFlag = 1;
  }
  if (CheckInventoryPtr == 0) {
    if ((((ItemActionMode == 1) && (InvCursorBoundXMin <= (float)MouseX)) &&
        ((float)MouseX < InvCursorBoundXMax)) &&
       ((115.0f <= (float)MouseY && ((float)MouseY < InvCursorBoundYMax)))) {
      uVar2 = HashTable_GetIndex(&MAIN_HASH_CLASS,CharacterMachinePtr);
      if (uVar2 == 0xffffffff) {
        pvVar3 = AntiTamper_HashNode();
        static_cast<BYTE*>(pvVar3)[0x584] = 1;
        HashTable_Insert(&MAIN_HASH_CLASS,pvVar3,puVar5);
      }
      RenderItemInfo((void*)0x109,(void*)0x78,PickedItemData,'\0');
      puVar5 = (undefined4*)CharacterMachinePtr;
    }
    goto LAB_004f6824;
  }
  if ((((int)MouseX < (int)InventoryStartX) || ((int)MouseX >= gWindow.PanelOrigin(Ui::WindowRight))) ||
     ((MouseY < InventoryStartY || ((0x1df < MouseY || (RepairEnableFlag == 0)))))) {
    uVar2 = HashTable_GetIndex(&MAIN_HASH_CLASS,CharacterMachinePtr);
    if (uVar2 == 0xffffffff) {
      pvVar3 = AntiTamper_HashNode();
      static_cast<BYTE*>(pvVar3)[0x584] = 1;
      HashTable_Insert(&MAIN_HASH_CLASS,pvVar3,puVar5);
    }
    RenderItemInfo((void*)(uintptr_t)TooltipPosX,(void*)(uintptr_t)TooltipPosY,(void*)(uintptr_t)CheckInventoryPtr,(int)ItemRenderMode);
    puVar5 = (undefined4*)CharacterMachinePtr;
  }
  else {
    uVar2 = HashTable_GetIndex(&MAIN_HASH_CLASS,CharacterMachinePtr);
    if (uVar2 == 0xffffffff) {
      pvVar3 = AntiTamper_HashNode();
      static_cast<BYTE*>(pvVar3)[0x584] = 1;
      HashTable_Insert(&MAIN_HASH_CLASS,pvVar3,puVar5);
    }
    RenderRepairInfo((void*)(uintptr_t)TooltipPosX,(int)TooltipPosY,(void*)(uintptr_t)CheckInventoryPtr);
    puVar5 = (undefined4*)CharacterMachinePtr;
  }
LAB_004f6824:
  // Clamp de HoveredSkillIndex al rango de slots de skill (0..19) antes de llamar al
  // tooltip: un valor basura haría lecturas fuera de rango.
  if ((int)HoveredSkillIndex >= 0 && (int)HoveredSkillIndex < 20) {
    // Skill tooltip render. Args resolved from IDA: (float Y, int X, int hoveredSkillIdx).
    // Ghidra mis-decoded the 3rd arg as a stack write; it is the real 3rd param.
    RenderSkillTooltip(*(float*)&TooltipPosX, (int)TooltipPosY, (int)HoveredSkillIndex);
  }
  return;
}

// Scene_ObjectInteraction.cpp
//
// Updates de objetos especiales de la escena y mouse picking.


extern void ClearActionObject(void);
// MoveObject_Special @ 0x004FA5F0 (~93 lines) — castle gate destruction animation
// Gate objects in castle siege world. Decrements counter, plays sound 0x6c,
// spawns 10 dust particles at height 80, clears terrain on completion.
// MoveObject_Special (0x004FA5F0) vive en Render/Render_LegacyLinker.cpp.

// PickObject_Mouse @ 0x004FA7C0 (~90 lines) — mouse-picking scene objects
// Iterates 0x10 * 0x10 object lists. Per visible object:
// BMD::Animation + Transform, then CollisionDetectLineToMesh vs MousePosition/Target.
char* __stdcall PickObject_Mouse(void) {
    // 0x004FA7C0 — Mouse-picking scene objects.
    // Recorre las listas de las 256 celdas en el orden original.
    // Per visible object: sets up BMD model data, calls BMD::Animation + Transform,
    // copies OBB data (48 bytes), then CollisionDetectLineToMesh vs MousePosition/MouseTarget.
    // Returns pointer to picked object, or NULL.
    //
    // NOTE: Ghidra shows phantom registers (unaff_EBX/EBP/ESI/EDI) in BMD::Animation
    // and BMD::CollisionDetectLineToMesh calls — these are anti-tamper artifacts.
    // The actual logic is faithful but some inner call args are approximate.

    char* result = NULL;

    Map_InitRayCast();  // Map_InitRayCast — sets up MousePosition/MouseTarget ray

    SceneObjectCell* pCell = g_ObjectBucketGrid;
    do {
        int cellCount = 0x10;
        do {
            char* obj = static_cast<char*>(pCell->Head);
            // SEH alrededor del recorrido de la lista de buckets (punteros next corruptos),
            // igual que el guard de MoveObjects.
            Platform::RunValidatedOperation([&]() {
            int pickIter = 0;
            while (obj != NULL && pickIter++ < 4096 &&
                   SceneObjects::Contains(obj)) {
                // Check: object alive, visible, and alpha above threshold
                if ((*(char *)&AsObject(obj)->Live != '\0') && (*(char *)&AsObject(obj)->Visible != '\0') &&
                    (0.01f <= AsObject(obj)->Alpha))
                {
                    // Get model from entity type
                    short modelType = AsObject(obj)->Type;
                    if (modelType < 0 || modelType >= ResourceTables::ModelCount() || !ModelsBase) {
                        obj = reinterpret_cast<char*>(AsObject(obj)->SceneNext);
                        continue;
                    }
                    BMD* model = AsModel(ModelsBase) + modelType;

                    // Copiar los campos del objeto al modelo conservando los bits de float.
                    memcpy(&model->BodyScale, &AsObject(obj)->Scale, sizeof(float));
                    model->CurrentAction = AsObject(obj)->CurrentAction;
                    memcpy(model->BodyOrigin, AsObject(obj)->Position, sizeof(model->BodyOrigin));

                    // BMD::Animation — set up bone matrices
                    // BMD_Animation(model, BoneTransform, frame, priorFrame, priorAction, angles, headAngles, parent, translate)
                    // Phantom regs make exact mapping impractical; the key effect is populating BoneTransform.
                    float angles[3] = { 0.0f, 0.0f, AsObject(obj)->HeadAngle[0] };
                    float headAngles[3] = { 0.0f, 0.0f, 0.0f };
                    // Conservar el byte que consume el port actual, sin depender del offset x86.
                    BYTE angleByte;
                    memcpy(&angleByte, AsObject(obj)->Angle, sizeof(angleByte));
                    BMD_Animation(model, 0, AsObject(obj)->PriorAnimationFrame,
                                 (unsigned int)AsObject(obj)->PriorAction,
                                 angleByte, (unsigned int*)angles, headAngles,
                                 0, 0);

                    // BMD::Transform — compute world-space OBB
                    float bbMin[3];
                    // Conservar los argumentos existentes; OBB no es BoundingBoxMax.
                    BMD_TransformPosition(model, AsObject(obj)->BoundingBoxMin, AsObject(obj)->OBB, bbMin, 0);

                    // Copiar los doce componentes del OBB desde su campo nativo.
                    float obb[12];
                    memcpy(obb, AsObject(obj)->OBB, sizeof(obb));

                    // Check ray intersection with bounding volume
                    bool hit = Collision_SegmentToOBB((float*)&CameraRayOriginX, (float*)&MouseRayEndPoint, obb);
                    if ((char)hit != '\0') {
                        // IDA 0x004FA7C0: actualiza el hit más cercano sin excluir caras.
                        if (BMD__CollisionDetectLineToMesh(
                                model, (float*)&CameraRayOriginX, (float*)&MouseRayEndPoint,
                                true, -1, -1)) {
                            result = obj;
                        }
                    }
                }
                obj = reinterpret_cast<char*>(AsObject(obj)->SceneNext);
            }
            }); // Windows conserva SEH; POSIX valida cada nodo antes de leerlo.
            ++pCell;
            cellCount--;
        } while (cellCount != 0);
    } while (pCell < g_ObjectBucketGrid + 256);

    return result;
}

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
#ifndef IDA_PORT_004FDC00   // desactivado: el port FULL vive en Scene_ObjectUpdate.cpp
// 0x004FDC00 — MoveObjects: tick per-frame de cada objeto visible del mundo.
//
// Versión mínima DESACTIVADA (IDA_PORT_004FDC00 está definida en globals.h):
// la copia viva es el port completo de Object_TickUpdate en Scene_ObjectUpdate.cpp,
// en el orden del binario:
//   World 9 → World 0/2 toggles → Alpha → early-return → PlayAnimation →
//   bloque de login (160/161/162) → switch por World.
void __cdecl Object_TickUpdate(OBJECT* object) {
    if (object == nullptr) return;
    MoveObject_PerWorld(object);
}
#endif  // IDA_PORT_004FDC00 (minimal disabled)

// Map_LoadObjectModels — port alternativo de 0x0050c4d0
// La versión activa (linkeada) es OpenWorldModels, en
// Terrain/Terrain_LegacyLoad.cpp. Este port tiene strings distintos (ej.
// "SeaCreature" vs "SummonMonster") y quedó fuera del build.
// Se deja como documentación / referencia.
#if 0
void Map_LoadObjectModels(void)
{
    return;  // DISABLED: port alternativo, no usado
    char  cVar2;
    int   iVar3;
    int   iVar7;
    char  local_384[32];
    char  local_364[100];
    char  local_300[256];
    char  local_200[256];
    char  local_100[256];

    cVar2 = g_tex_ext_mode;
    if (InGameModeFlag != '\0') {
        g_tex_ext_mode = '\0';
        gMapManager.SetCurrentMap(7);
    }

    // Global drop texture always loaded
    OpenPNG("Object8/drop01.jpg", 0x4d9, 0x2600, 0x2900, 0, '\x01');

    if (g_tex_ext_mode != '\0') goto section2;

    // ── Section 1: per-zone animated creature BMD loads ─────────────────────
    switch (gMapManager.GetCurrentMap()) {
    case 0: // Lorencia
        OpenModel(0xae, "Data2/Object1/Animal/", "bird.smd");
        OpenModel(0xb5, "Data2/Object1/Animal/", "fish.smd");
        break;
    case 1:
    case 4: // Dungeon
        OpenModel(0xd7, "Data2/Object2/", "DungeonStone.smd" /* DungeonStoneModelName */);
        OpenModel(0xb0, "Data2/Object2/", "Bat.smd");
        OpenModel(0xb1, "Data2/Object2/", "mouse.smd");
        break;
    case 3: // Noria
        OpenModel(0xaf, "Data2/Object1/Animal/", "butterfly.smd");
        break;
    case 5: // LostTower
        OpenModel(0xe4, "Data2/Object6/", "Meteo1.smd"    /* Meteo1ModelName */);
        OpenModel(0xe5, "Data2/Object6/", "Meteo2.smd"    /* Meteo2ModelName */);
        OpenModel(0xe6, "Data2/Object6/", "Meteo3.smd"    /* Meteo3ModelName */);
        OpenModel(0xe7, "Data2/Object6/", "Meteo4.smd"    /* Meteo4ModelName */);
        OpenModel(0xe8, "Data2/Object6/", "Meteo5.smd"    /* Meteo5ModelName */);
        OpenModel(0xea, "Data2/Monster/", "BossHead.smd"  /* BossHeadModelName */);
        OpenModel(0xeb, "Data2/Object6/", "Princess.smd"  /* PrincessModelName */);
        break;
    case 6: // Atlans
        OpenModel(0xb2, "Data2/Object7/", "SeaCreature.smd" /* SeaCreatureModelName */);
        *(BYTE *)((uintptr_t)AsModel(ModelsBase + BMD_STRIDE * 178)->Actions + 0x1a) = 1;
        break;
    case 7: // Icarus
        OpenModel(0xb6, "Data2/Object8/", "IcarusWing1.smd" /* IcarusWing1ModelName */);
        OpenModel(0xb7, "Data2/Object8/", "IcarusWing2.smd" /* ModelNameIcarusWing2 */);
        OpenModel(0xb8, "Data2/Object8/", "IcarusWing3.smd" /* ModelNameIcarusWing3 */);
        OpenModel(0xb9, "Data2/Object8/", "IcarusWing4.smd" /* ModelNameIcarusWing4 */);
        OpenModel(0xba, "Data2/Object8/", "IcarusWing5.smd" /* ModelNameIcarusWing5 */);
        OpenModel(0xbb, "Data2/Object8/", "IcarusWing6.smd" /* ModelNameIcarusWing6 */);
        OpenModel(0xbc, "Data2/Object8/", "IcarusWing7.smd" /* ModelNameIcarusWing7 */);
        OpenModel(0xbd, "Data2/Object8/", "IcarusWing8.smd" /* ModelNameIcarusWing8 */);
        // Mark Icarus objects as billboard-capable (type range 0xbc..0x69b step 0xbc)
        iVar7 = 0xbc;
        do {
            iVar3 = iVar7 + 0xbc;
            *(BYTE *)((intptr_t)AsModel(ModelsBase + BMD_STRIDE * (181 + iVar7 / 0xbc))->Actions + 10) = 1;
            iVar7 = iVar3;
        } while (iVar3 < 0x69c);
        break;
    case 8: // Barracks
        OpenModel(0xb3, "Data2/Object9/", "Barracks1.smd" /* ModelNameBarracks1 */);
        break;
    case 10: // Clouds
        OpenPNG("Effect/clouds.jpg", 0x4f4, 0x2601, 0x2900, 0, '\x01');
        OpenModel(0xb6, "Data2/Object11/", "cloud.smd");
        AccessModel(0xb6, "Data/Object11/", "cloud", -1);
        OpenTexture(0xb6, "Object11/", 0x2600, '\x01');
        OpenPNG("Effect/cloudLight.jpg", 0x4f5, 0x2601, 0x2900, 0, '\x01');
        break;
    case 0xb:
    case 0xc:
    case 0xd:
    case 0xe:
    case 0xf:
    case 0x10: // BloodCastle
        OpenModel(0xb8, "Data2/Object12/", "BC_Gate.smd" /* ModelNameBCGateSmd */);
        break;
    }

section2:
    // ── Section 2: per-zone animation + texture loads ────────────────────────
    SetMaxTextures(0x69);

    switch (gMapManager.GetCurrentMap()) {
    case 0: // Lorencia
        AccessModel(0xae, "Data/Object1/", "bird"   /* ModelNameBird */, 1);
        OpenTexture(0xae, "Object1/", 0x2600, '\x01');
        AccessModel(0xb5, "Data/Object1/", "fish"   /* ModelNameFish */, 1);
        OpenTexture(0xb5, "Object1/", 0x2600, '\x01');
        break;
    case 1:
    case 4: // Dungeon
        AccessModel(0xd7, "Data/Object2/", "DungeonStone", 1);
        OpenTexture(0xd7, "Object2/", 0x2600, '\x01');
        AccessModel(0xb0, "Data/Object2/", "Bat"   /* PTR_DAT_0055f31c */, 1);
        OpenTexture(0xb0, "Object2/", 0x2600, '\x01');
        AccessModel(0xb1, "Data/Object2/", "mouse" /* PTR_DAT_0055f318 */, 1);
        OpenTexture(0xb1, "Object2/", 0x2600, '\x01');
        break;
    case 3: // Noria
        AccessModel(0xaf, "Data/Object1/", "Butterfly", 1);
        OpenTexture(0xaf, "Object1/", 0x2600, '\x01');
        break;
    case 5: // LostTower — Meteo1..5, BossHead, Princess
        iVar7 = 0xe4;
        do {
            AccessModel(iVar7, "Data/Object6/", "Meteo", iVar7 + -0xe3);
            iVar3 = iVar7 + -0xe3;
            iVar7 = iVar7 + 1;
        } while (iVar3 < 5);
        AccessModel(0xea, "Data/Object6/", "BossHead", 1);
        AccessModel(0xeb, "Data/Object6/", "Princess", 1);
        iVar7 = 0xe4;
        do {
            OpenTexture(iVar7, "Object6/", 0x2600, '\x01');
            iVar7 = iVar7 + 1;
        } while (iVar7 < 0xec);
        break;
    case 6: // Atlans
        AccessModel(0xb2, "Data/Object7/", "SeaCreature" /* PTR_DAT_0055f2cc */, 1);
        OpenTexture(0xb2, "Object7/", 0x2600, '\x01');
        break;
    case 7: // Icarus — animated wings + water textures
        iVar7 = 0xb6;
        do {
            AccessModel(iVar7, "Data/Object8/", "fish" /* ModelNameFish */, iVar7 + -0xb4);
            OpenTexture(iVar7, "Object8/", 0x2600, '\x01');
            iVar3 = iVar7 + -0xb4;
            iVar7 = iVar7 + 1;
        } while (iVar3 < 9);
        // Load water tile textures into IcarusWaterTileNameTable array (32 entries × 0x38 stride).
        //
        // Acceso indexado (IDA usa las direcciones absolutas `0x83a8d08`/`0x83a91d8`
        // como bounds). Las primeras 10 entradas (0x83a8d08 - 0x83a8ad8 = 0x230 =
        // 10 × 0x38) llevan "wt0_%d.jpg".
        for (int texIdx = 0; texIdx < 32; ++texIdx) {
            char* pEntry = &IcarusWaterTileNameTable[texIdx * 0x38];
            const char* fmtPath = (texIdx < 10) ? "Object8/wt0_%d.jpg" : "Object8/wt_%d.jpg";
            const char* fmtName = (texIdx < 10) ? "wt0_%d.jpg"         : "wt_%d.jpg";
            crt_sprintf(local_364, fmtPath);
            OpenPNG(local_364, texIdx + 0x41, 0x2601, 0x2901, 0, '\0');
            crt_sprintf(local_364, fmtName);
            // strcpy local_364 into pEntry (string + null)
            char* pDst = pEntry;
            const char* pSrc = local_364;
            while ((*pDst++ = *pSrc++) != '\0') { /* copy */ }
        }
        break;
    case 8: // Barracks — sand + impact textures
        OpenPNG("Object9/sand01.jpg",    0x494, 0x2601, 0x2901, 0, '\x01');
        OpenPNG("Object9/sand02.jpg",    0x495, 0x2601, 0x2901, 0, '\x01');
        OpenPNG("Object9/Impack03.jpg",  0x597, 0x2601, 0x2900, 0, '\x01');
        AccessModel(0xb3, "Data/Object9/", "Barracks" /* PTR_DAT_0055f2cc */, 2);
        OpenTexture(0xb3, "Object9/", 0x2600, '\x01');
        break;
    case 10: // Clouds
        OpenPNG("Effect/clouds.jpg",     0x4f4, 0x2601, 0x2900, 0, '\x01');
        AccessModel(0xb6, "Data/Object11/", "cloud", -1);
        OpenTexture(0xb6, "Object11/", 0x2600, '\x01');
        OpenPNG("Effect/cloudLight.jpg", 0x4f5, 0x2601, 0x2900, 0, '\x01');
        break;
    case 0xb:
    case 0xc:
    case 0xd:
    case 0xe:
    case 0xf:
    case 0x10: // BloodCastle
        if (g_tex_ext_mode == '\0') {
            OpenModel(0xb8,  "Data2/Object12/", "BC_Gate.smd"    /* ModelNameBCGateSmd */);
            OpenModel(0x106, "Data2/Object12/", "BC_Statue1.smd" /* ModelNameBCStatue1 */);
            OpenModel(0x107, "Data2/Object12/", "BC_Statue2.smd" /* ModelNameBCStatue2 */);
            OpenModel(0x104, "Data2/Object12/", "BC_Coffin1.smd" /* ModelNameBCCoffin1 */);
            OpenModel(0x105, "Data2/Object12/", "BC_Coffin2.smd" /* ModelNameBCCoffin2 */);
            OpenModel(0xb9,  "Data2/Object12/", "BC_Shine.smd"   /* ModelNameBCShine */);
        }
        AccessModel(0xb8,  "Data/Object12/", "BC_Gate"    /* ModelNameBCGate */, 1);
        OpenTexture(0xb8,  "Object12/", 0x2600, '\x01');
        AccessModel(0x106, "Data/Object12/", "BC_Statue"  /* ModelNameBCStatue */, 1);
        AccessModel(0x107, "Data/Object12/", "BC_Statue"  /* ModelNameBCStatue */, 2);
        AccessModel(0x104, "Data/Object12/", "StoneCoffin", 1);
        AccessModel(0x105, "Data/Object12/", "StoneCoffin", 2);
        iVar7 = 0;
        do {
            OpenTexture(iVar7 + 0x106, "Monster/", 0x2600, '\x01');
            iVar7 = iVar7 + 1;
        } while (iVar7 < 2);
        iVar7 = 0;
        do {
            OpenTexture(iVar7 + 0x104, "Monster/", 0x2600, '\x01');
            iVar7 = iVar7 + 1;
        } while (iVar7 < 2);
        AccessModel(0xb9,  "Data/Object12/", "Shine", 1);
        OpenTexture(0xb9,  "Object12/", 0x2600, '\x01');
        OpenPNG("Effect/clouds.jpg", 0x4f4, 0x2601, 0x2900, 0, '\x01');
        LoadWaveFile(0x6e, "Data/Sound/iBloodCastle.wav", 1, '\0');
        g_tex_ext_mode = '\x01';
        break;
    }

    // ── Section 3: main object set (Lorencia ~100 BMDs or custom map file) ──
    SetMaxTextures(0x2ee);

    if (gMapManager.GetCurrentMap() == 0) {
        // Lorencia: load all object models if not yet cached
        if (g_tex_ext_mode == '\0') {
            // Trees
            OpenModel(0x00, "Data2/Object1/", "treesmall.smd");
            OpenModel(0x01, "Data2/Object1/", "treebig.smd");
            OpenModel(0x02, "Data2/Object1/", "treea_01.smd");
            OpenModel(0x03, "Data2/Object1/", "treea_02.smd");
            OpenModel(0x04, "Data2/Object1/", "treea_03.smd");
            OpenModel(0x05, "Data2/Object1/", "treea_04.smd");
            OpenModel(0x06, "Data2/Object1/", "treea_05.smd");
            OpenModel(0x07, "Data2/Object1/", "treea_06.smd");
            OpenModel(0x08, "Data2/Object1/", "treea_07.smd");
            OpenModel(0x09, "Data2/Object1/", "treea_08.smd");
            OpenModel(0x0a, "Data2/Object1/", "treea_09.smd");
            OpenModel(0x0b, "Data2/Object1/", "treea_10.smd");
            OpenModel(0x0c, "Data2/Object1/", "treea_11.smd");
            // Grass
            OpenModel(0x14, "Data2/Object1/", "grass_01.smd");
            OpenModel(0x15, "Data2/Object1/", "grass_02.smd");
            OpenModel(0x16, "Data2/Object1/", "grass_03.smd");
            OpenModel(0x17, "Data2/Object1/", "grass_04.smd");
            OpenModel(0x18, "Data2/Object1/", "grass_05.smd");
            OpenModel(0x19, "Data2/Object1/", "grass_06.smd");
            // Mushrooms
            OpenModel(0x1e, "Data2/Object1/", "mushroom_01.smd");
            OpenModel(0x1f, "Data2/Object1/", "mushroom_02.smd");
            // Stones
            OpenModel(0x28, "Data2/Object1/", "Ston_01.smd");
            OpenModel(0x29, "Data2/Object1/", "Ston_02.smd");
            OpenModel(0x2a, "Data2/Object1/", "Ston_03.smd");
            OpenModel(0x2b, "Data2/Object1/", "Ston_04.smd");
            OpenModel(0x2c, "Data2/Object1/", "Ston_05.smd");
            // Statues / grave markers
            OpenModel(0x32, "Data2/Object1/", "stone_statue01.smd");
            OpenModel(0x33, "Data2/Object1/", "stone_statue02.smd");
            OpenModel(0x34, "Data2/Object1/", "Angel_Stone.smd");
            // Gates / doors
            OpenModel(0x35, "Data2/Object1/", "steel_barred_door_side.smd");
            // Tomb decorations
            OpenModel(0x36, "Data2/Object1/", "Tomb_arc.smd");
            OpenModel(0x37, "Data2/Object1/", "Tomb_cross.smd");
            OpenModel(0x38, "Data2/Object1/", "TombStone.smd");
            // Lights / fire
            OpenModel(0x3c, "Data2/Object1/", "fire_light.smd");
            OpenModel(0x3d, "Data2/Object1/", "Fire_Light_01.smd");
            OpenModel(0x3e, "Data2/Object1/", "Fire.smd");
            // Dungeon gate
            OpenModel(0x3f, "Data2/Object1/", "dungeon_gate_01.smd");
            // Misc props
            OpenModel(0x46, "Data2/Object1/", "Drum.smd");
            OpenModel(0x47, "Data2/Object1/", "Treasure_Chest.smd");
            OpenModel(0x48, "Data2/Object1/", "ship.smd");
            // Walls
            OpenModel(0x50, "Data2/Object1/", "wall_01.smd");
            OpenModel(0x51, "Data2/Object1/", "wall_02.smd");
            OpenModel(0x52, "Data2/Object1/", "wall_03.smd");
            OpenModel(0x53, "Data2/Object1/", "wall_04.smd");
            OpenModel(0x54, "Data2/Object1/", "wall_05.smd");
            OpenModel(0x55, "Data2/Object1/", "wall_06.smd");
            OpenModel(0x56, "Data2/Object1/", "c_wall01.smd");
            OpenModel(0x57, "Data2/Object1/", "c_wall02.smd");
            OpenModel(0x58, "Data2/Object1/", "c_wall03.smd");
            OpenModel(0x59, "Data2/Object1/", "c_wall04.smd");
            OpenModel(0x5a, "Data2/Object1/", "c_wall05.smd");
            OpenModel(0x5b, "Data2/Object1/", "c_wall06.smd");
            OpenModel(0x5c, "Data2/Object1/", "c_wall07.smd");
            OpenModel(0x5d, "Data2/Object1/", "steel_barred_02.smd");
            OpenModel(0x5e, "Data2/Object1/", "steel_barred_03.smd");
            OpenModel(0x5f, "Data2/Object1/", "steel_barred_01.smd");
            OpenModel(0x60, "Data2/Object1/", "steel_barred_door.smd");
            // Cannons / guns
            OpenModel(0x64, "Data2/Object1/", "gun_01.smd");
            OpenModel(0x65, "Data2/Object1/", "gun_02.smd");
            OpenModel(0x66, "Data2/Object1/", "gun_03.smd");
            // Bridges / fences
            OpenModel(0x67, "Data2/Object1/", "bridge_01.smd");
            OpenModel(0x68, "Data2/Object1/", "fence.smd");
            OpenModel(0x69, "Data2/Object1/", "joint_01.smd");
            OpenModel(0x6a, "Data2/Object1/", "joint_02.smd");
            OpenModel(0x6b, "Data2/Object1/", "joint_03.smd");
            OpenModel(0x6c, "Data2/Object1/", "bridge_02.smd");
            // Town decorations
            OpenModel(0x6d, "Data2/Object1/", "StreetLight.smd");
            OpenModel(0x6e, "Data2/Object1/", "badge_01.smd");
            OpenModel(0x6f, "Data2/Object1/", "horse_drawn.smd");
            OpenModel(0x70, "Data2/Object1/", "carriage_01.smd");
            OpenModel(0x71, "Data2/Object1/", "carriage_02.smd");
            OpenModel(0x72, "Data2/Object1/", "carriage_03.smd");
            OpenModel(0x73, "Data2/Object1/", "rice_01.smd");
            OpenModel(0x74, "Data2/Object1/", "rice_02.smd");
            OpenModel(0x75, "Data2/Object1/", "signboard_up.smd");
            OpenModel(0x76, "Data2/Object1/", "signboard_down.smd");
            OpenModel(0x77, "Data2/Object1/", "monster_a.smd");
            OpenModel(0x78, "Data2/Object1/", "monster_b.smd");
            OpenModel(0x79, "Data2/Object1/", "waterspout.smd");
            // Jars
            OpenModel(0x7a, "Data2/Object1/", "jar_01.smd");
            OpenModel(0x7b, "Data2/Object1/", "jar_02.smd");
            OpenModel(0x7c, "Data2/Object1/", "jar_03.smd");
            OpenModel(0x7d, "Data2/Object1/", "jar_04.smd");
            // Execution ground
            OpenModel(0x7e, "Data2/Object1/", "execution_ground_01.smd");
            // Buildings
            OpenModel(0x7f, "Data2/Object1/", "house_stone_01.smd");
            OpenModel(0x80, "Data2/Object1/", "house_stone_02.smd");
            OpenModel(0x81, "Data2/Object1/", "house_smith.smd");
            OpenModel(0x82, "Data2/Object1/", "house_science.smd");
            OpenModel(0x83, "Data2/Object1/", "house_mill.smd");
            OpenModel(0x84, "Data2/Object1/", "tent_01.smd");
            OpenModel(0x85, "Data2/Object1/", "stairs.smd");
            // House joints (structural connectors)
            OpenModel(0x86, "Data2/Object1/", "house_joint_01.smd");
            OpenModel(0x87, "Data2/Object1/", "house_joint_02.smd");
            OpenModel(0x88, "Data2/Object1/", "house_joint_03.smd");
            OpenModel(0x89, "Data2/Object1/", "house_joint_04.smd");
            OpenModel(0x8a, "Data2/Object1/", "house_joint_05.smd");
            OpenModel(0x8b, "Data2/Object1/", "house_joint_06.smd");
            OpenModel(0x8c, "Data2/Object1/", "c_wall07.smd");
            OpenModel(0x8d, "Data2/Object1/", "house.smd");
            OpenModel(0x8e, "Data2/Object1/", "cage.smd");
            // Effects
            OpenModel(0x8f, "Data2/Object1/", "effect.smd");
            OpenModel(0x90, "Data2/Object1/", "effect.smd");
            OpenModel(0x91, "Data2/Object1/", "effect.smd");
            OpenModel(0x92, "Data2/Object1/", "pose_box.smd");
            // House interiors
            OpenModel(0x93, "Data2/Object1/", "house_in_01.smd");
            OpenModel(0x94, "Data2/Object1/", "house_in_02.smd");
            OpenModel(0x95, "Data2/Object1/", "house_in_03.smd");
            OpenModel(0x96, "Data2/Object1/", "house_in_04.smd");
            OpenModel(0x97, "Data2/Object1/", "house_in_05.smd");
            OpenModel(0x98, "Data2/Object1/", "house_in_06.smd");
            OpenModel(0x99, "Data2/Object1/", "house_in_07.smd");
            // Candle
            OpenModel(0x9a, "Data2/Object1/", "candle.smd");
            // Beer barrels / tavern props
            OpenModel(0x9b, "Data2/Object1/", "house_in_beer_01.smd");
            OpenModel(0x9c, "Data2/Object1/", "house_in_beer_02.smd");
            OpenModel(0x9d, "Data2/Object1/", "house_in_beer_03.smd");

            LorenciaModelsLoadedFlag = 1;
        }

        // Animation + texture setup for Lorencia objects
        // Trees 0x00..0x0c → anim "Tree" index 1..13
        iVar7 = 0;
        do {
            iVar3 = iVar7 + 1;
            AccessModel(iVar7, "Data/Object1/", "Tree" /* ModelNameTree */, iVar3);
            iVar7 = iVar3;
        } while (iVar3 < 0xd);
        // Grass 0x14..0x19 → anim "Grass" index 1..6
        iVar7 = 0x14;
        do {
            AccessModel(iVar7, "Data/Object1/", "Grass", iVar7 - 0x13);
            iVar7++;
        } while (iVar7 < 0x1a);
        // Textures for all Lorencia objects 0x00..0x9f
        iVar7 = 0;
        do {
            OpenTexture(iVar7, "Object1/", 0x2600, '\x01');
            iVar7 = iVar7 + 1;
        } while (iVar7 < 0xa0);
    } else {
        // Custom / unknown map — load models from a data file
        if (g_tex_ext_mode == '\0') {
            crt_sprintf(local_384, "%d" /* MapObjPathFmt format: zone index path */);
            ParserFileHandle = (FILE*)crt_fopen(local_384, FopenModeRb);
            if (ParserFileHandle != NULL) {
                while (true) {
                    int typeId = ParseNextToken();
                    long long lv = (longlong)ParserTokenNumber;   // IDA: (long long)TokenNumber  (ParserTokenNumber)
                    int puVar10 = (int)lv;
                    if (typeId == 2) break;
                    ParseNextToken();
                    // local_300 ← ParserTokenString (filename token)
                    memcpy(local_300, &ParserTokenString, sizeof(local_300));
                    ParseNextToken();
                    memcpy(local_200, &ParserTokenString, sizeof(local_200));
                    ParseNextToken();
                    memcpy(local_100, &ParserTokenString, sizeof(local_100));
                    crt_sprintf(local_384, "Data2/Object/%d/");
                    // If local_200 is empty, load model with just local_300
                    OpenModel(puVar10, local_384, local_300);
                }
                crt_fclose(ParserFileHandle);
            }
        }
        // Animations for custom map objects 0x00..0x9f
        crt_sprintf(local_384, "Data/Object/%d/");
        iVar7 = 0;
        do {
            iVar3 = iVar7 + 1;
            AccessModel(iVar7, local_384, "Object", iVar3);
            iVar7 = iVar3;
        } while (iVar3 < 0xa0);
        SetMaxTextures(0x2ee);
        // Texture prefix for custom map objects
        crt_sprintf(local_384, "Object/%d/");
        iVar7 = 0;
        do {
            OpenTexture(iVar7, local_384, 0x2600, '\x01');
            iVar7 = iVar7 + 1;
        } while (iVar7 < 0xa0);
        // Zone-specific post-load fixups
        if (gMapManager.GetCurrentMap() == 1) {
            // Dungeon: set a float property on model slot 0x76 (offset 0x1d90 into table)
            *(float *)((uintptr_t)AsModel(ModelsBase + BMD_STRIDE * 40)->Actions + sizeof(ModelAnimationAction) + 4) = 0.4f; // 0x3ecccccd
        } else if (gMapManager.GetCurrentMap() == 8) {
            // Barracks: clear animated flags on several model slots
            *(BYTE *)(ModelsBase + BMD_STRIDE * 11 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(BYTE *)(ModelsBase + BMD_STRIDE * 12 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(BYTE *)(ModelsBase + BMD_STRIDE * 13 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(BYTE *)(ModelsBase + BMD_STRIDE * 73 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(BYTE *)(ModelsBase + BMD_STRIDE * 75 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(BYTE *)(ModelsBase + BMD_STRIDE * 79 + 0x88 + BMD_FIELD_SHIFT) = 0;
        }
    }

    if (InGameModeFlag != '\0') {
        g_tex_ext_mode = cVar2;
    }
}
#endif // disabled alternate Map_LoadObjectModels port

// Scene_ObjectTick.cpp


// ── Named aliases ────────────────────────────────────────────────────────────

// Object_MoveUpdate — alias for MoveObjects (FUN_004FF260, per-frame
// world-objects animation/render-update dispatcher). The CALLERS
// (Game_SceneUpdate / Game_EnterWorldTick / Game_CharSelectTick) want a
// per-frame objects tick, which IS MoveObjects (0x004FF260).
//
// Sólo con SceneFlag == 5: MoveObjects recorre la grilla de buckets de objetos
// (DAT_083a021c..), que sólo está poblada con un mundo cargado; en
// Login/CharSelect/Loading los punteros de la lista no son válidos.
extern void __stdcall MoveObjects(void);
void __cdecl Object_MoveUpdate(void) {
    if (SceneFlag == 5) {
        MoveObjects();
        return;
    }

    // Login / CharSelect: este camino queda inerte. Los objetos de la escena de
    // login no se mueven desde acá (el mover genérico crasheaba al segundo frame);
    // el logo y los brillos de los barcos salen del lado del render.
    if (SceneFlag == 2 || SceneFlag == 4) {
        return;
    }
}

// Scene_ObjectUpdate.cpp
//
// Update/render por frame de los objetos de la escena y de los bugs ambientales.


extern void __cdecl Effect_PhysicsTick(uintptr_t Object);
// MoveObject_PerWorld @ 0x004FDC00 (~608 lines) — SUMMARY STUB, sin llamadores:
// la copia viva es el port de Object_TickUpdate más abajo en este archivo.
// Per-world object animation. Per-frame for each visible scene object.
// World 9: random terrain lights. World 0: toggle objects by HeroTile.
// Then: Alpha(), BMD setup, animate, render via RenderPartObject.
float* __cdecl MoveObject_PerWorld(OBJECT* object) {
    // 0x004FDC00 — Per-world object animation (608 lines decompiled).
    // IDA 0x004FDD00 usa el argumento como dirección de OBJECT, sin conversión numérica.
    // Per-frame update for visible scene objects: toggle visibility by HeroTile,
    // call Alpha(), set up BMD animation, then per-world switch for special effects.
    //
    // Ghidra uses unaff_EBX/EBP/ESI/EDI phantom register params throughout;
    // these carry context from the MoveObjects caller loop. We implement only
    // the real logic paths that don't depend on phantom registers.

    const uintptr_t objPtr = reinterpret_cast<uintptr_t>(object);
    if (objPtr == 0) return (float*)0;
    extern void __cdecl AddTerrainLight(float x, float y, float* light, int range, float* buffer);

    short objType = AsObject(objPtr)->Type;

    // ── World 9: random terrain lights ──
    if (gMapManager.GetCurrentMap() == 9) {
        // IDA 0x004FDC00: the storm flash is independent from the object type.
        // It happens during the first quarter of the 4-second cycle, one time
        // in 100, around the local player.  The former port kept only sound.
        if (((long long)WorldTime % 4000) < 1000 && !(rand() % 100) && Hero) {
            const float intensity = (float)(rand() % 12 + 4) * 0.1f;
            float light[3] = { intensity * 0.2f, intensity * 0.3f, intensity * 0.5f };
            const float x = (float)(rand() % 1200) + *(float*)(Hero + 16) - 600.0f;
            const float y = (float)(rand() % 1200) + *(float*)(Hero + 20) - 600.0f;
            AddTerrainLight(x, y, (float*)light, 12, (float*)PrimaryTerrainLight[0]);
        }
        PlayBuffer(1, 0, 1);
    }

    // ── World 0: toggle torch/fire objects by HeroTile ──
    if (gMapManager.GetCurrentMap() == 0) {
        if (objType == 0x7d || objType == 0x7e) {
            if (HeroTile == 4) {
                *(DWORD *)&AsObject(objPtr)->AlphaTarget = 0;        // hide (alpha=0)
            } else {
                *(DWORD *)&AsObject(objPtr)->AlphaTarget = 0x3f800000; // show (alpha=1.0f)
            }
        }
    }

    // ── World 2: toggle water objects by HeroTile ──
    if (gMapManager.GetCurrentMap() == 2) {
        short s = AsObject(objPtr)->Type;
        if (s == 0x51 || s == 0x52 || s == 0x60 || s == 0x62 || s == 99) {
            if (HeroTile == 3 || HeroTile > 9) {
                *(DWORD *)&AsObject(objPtr)->AlphaTarget = 0;
            } else {
                *(DWORD *)&AsObject(objPtr)->AlphaTarget = 0x3f800000;
            }
        }
    }

    // Alpha fade — Alpha(entity_ptr)
    Alpha(AsObject(objPtr));

    // Check alpha > 0
    float alpha = AsObject(objPtr)->Alpha;
    if (alpha < 0.01f) {
        return (float*)0;  // invisible, skip
    }

    // Setup BMD model: Models base = ModelsBase, stride = sizeof(BMD) = 188 (0xBC)
    int modelIdx = (int)AsObject(objPtr)->Type;
    char* model = (char*)(ModelsBase + modelIdx * BMD_STRIDE);
    *(char *)&AsModel(model)->CurrentAction = *(char *)&AsObject(objPtr)->CurrentAction;  // set current action

    float animSpeed = AsObject(objPtr)->Velocity;
    if (gMapManager.GetCurrentMap() == 8 && AsObject(objPtr)->Type == 8) {
        animSpeed = animSpeed * 4.0f;  // slow down lava objects
    }

    // Play animation — BMD__PlayAnimation(model, frame*, scale*, extra, speed)
    // Ghidra sig: BMD::PlayAnimation(this, frame*, priorFrame*, priorAction*, speed, pos*, angle*)
    // Our declaration has 5 params; pass what fits
    BMD__PlayAnimation((void*)model, (float*)(objPtr + EntityOffset(0x108)), (float*)(objPtr + EntityOffset(0x10c)),
                 (void*)(objPtr + EntityOffset(0x106)), animSpeed);

    // ── Escena de login / char-select (IDA sub_4FDC00, bloque previo al switch)
    // En el orden del binario: después de PlayAnimation, antes del switch.
    //   160 = Logo01 (cielo) y 161 = Logo02 (olas): scroll de la V de textura.
    //   162 = Logo03 (banner MU): rampa de Light + alpha-scalar. Sin esto el
    //         banner queda con bodyLight=(0,0,0) → rectángulo negro.
    if (SceneFlag == 2 || SceneFlag == 4) {
        short t = AsObject(objPtr)->Type;
        if (t == 160 || t == 161) {
            AsObject(objPtr)->BlendMeshTexCoordV = -((float)((long long)WorldTime % 4000) * 0.00025f);
        } else if (t == 162) {
            // CameraWalkCut → over-bright final; si no, rampa 0..0.08.
            float v8 = (CameraWalkCut != 0) ? 1.5f
                                           : (float)(int)CurrentCameraCount * 0.002f;
            AsObject(objPtr)->Light[0] = v8;   // Light[0]
            AsObject(objPtr)->Light[1] = v8;   // Light[1]
            AsObject(objPtr)->Light[2] = v8;   // Light[2]
            AsObject(objPtr)->BlendMeshLight = v8;   // alpha-scalar (+0x68)
        }
    }

    // ── Per-world special effects (large switch) ──
    // The original has a huge switch(World) with sub-switches on objType.
    // Most branches call Object_SpawnAmbientFX (directional effects), CreateEffect,
    // or manipulate rotation/scale based on WorldTime with sin() waves.
    // These are cosmetic ambient effects. Key patterns:
    //
    // World 0: types 0x32-0x34 → Object_SpawnAmbientFX (fire effects)
    //          types 0x75,0x7a → random scale
    //          types 0x76,0x77 → WorldTime-based rotation
    //          types 0x82-0x84 → Object_SpawnAmbientFX + SubType=-2
    // World 1: types 0x16-0x18 → WorldTime%1000 rotation
    //          type 0x29,0x2a → Object_SpawnAmbientFX
    // World 2: types 0x14,0x41,0x56,0x58 → follow hero (gates)
    //          types 0x1e,0x42 → Object_SpawnAmbientFX
    // World 3: type 0x12 → WorldTime rotation
    //          type 0x27 → SubType=1
    //          types 0x2a,0x2b → WorldTime scale
    // World 4: types 3,4 → WorldTime rotation
    //          type 0x18 → CreateEffect(0x4b0) on 1/64 chance
    //          types 0x26,0x27 → Effect_PhysicsTick
    // World 5: type 2 → SubType=0, type 3 → random scale
    // World 6: type 0x15 → WorldTime rotation, type 0x26 → SubType=-2
    // World 7: type 0x16 → pulsing scale with CreateParticle
    //          type 0x17 → sin(WorldTime) scale
    //          types 0x20,0x22 → sin(WorldTime) scale
    // World 8: type 2 → WorldTime rotation
    //          type 4 → sin(WorldTime) scale + rotation
    //          type 7 → phase-shifted sin scale
    //          types 0x3d,0x41,0x42 → WorldTime rotation + sin scale
    //          type 0x52 → white light (1,1,1)
    // Worlds 0xb-0x10: types 9,10 → SubType check, type with action==4 → SubType=-2

    // Implement key patterns that affect gameplay visibility:
    switch (gMapManager.GetCurrentMap()) {
    case 0:
        switch (objType) {
        case 0x32: Object_SpawnAmbientFX(0, AsObject(objPtr), 0.0f, 0.0f, 200.0f); return (float*)0;       // 0x43480000
        case 0x33: Object_SpawnAmbientFX(0, AsObject(objPtr), 0.0f, -30.0f, 60.0f); return (float*)0;      // 0xc1f00000, 0x42700000
        case 0x34:
            Object_SpawnAmbientFX(0, AsObject(objPtr), 0.0f, 0.0f, 60.0f);
            AsObject(objPtr)->BlendMeshLight = (float)(rand() % 6 + 4) * 0.1f;
            return (float*)0;
        case 0x37:
            Object_SpawnAmbientFX(0, AsObject(objPtr), -150.0f, -150.0f, 140.0f);   // 0xc3160000, 0x430c0000
            Object_SpawnAmbientFX(0, AsObject(objPtr), 150.0f, -150.0f, 140.0f);
            return (float*)0;
        case 0x50:
            Object_SpawnAmbientFX(0, AsObject(objPtr), 90.0f, -200.0f, 30.0f);     // 0xc3480000, 0x41f00000
            Object_SpawnAmbientFX(0, AsObject(objPtr), 90.0f, 200.0f, 30.0f);       // 0x43480000, 0x41f00000
            return (float*)0;
        case 0x5A: {
            float light = (float)(rand() % 2 + 6) * 0.1f;
            float terrainLight[3];
            terrainLight[0] = light;
            terrainLight[1] = light * 0.8f;
            terrainLight[2] = light * 0.6f;
            AddTerrainLight(AsObject(objPtr)->Position[0], AsObject(objPtr)->Position[1], (float*)terrainLight, 3, (float*)PrimaryTerrainLight[0]);
            return (float*)0;
        }
        case 0x75:
        case 0x7A:
            AsObject(objPtr)->BlendMeshLight = (float)(rand() % 4 + 4) * 0.1f;
            break;
        case 0x76:
        case 0x77:
            AsObject(objPtr)->BlendMeshTexCoordV = (float)(-((long long)WorldTime % 1000)) * 0.001f;
            break;
        case 0x82:
        case 0x83:
        case 0x84: {
            // Light01/02/03: marcadores de humo. `HiddenMesh = -2` oculta la caja
            // (8 vértices, textura dummy `ston03` 2x2 negra) y sub_46C7F0 emite
            // el fuego/humo. IDA sub_4FDC00, World 0.
            int kind = objType - 0x82;
            Object_SpawnAmbientFX(kind, AsObject(objPtr), 0.0f, 0.0f, 0.0f);
            AsObject(objPtr)->HiddenMesh = -2;
            return (float*)0;
        }
        case 0x96: {
            float light = (float)(rand() % 4 + 3) * 0.1f;
            float terrainLight[3];
            terrainLight[0] = light;
            terrainLight[1] = light * 0.6f;
            terrainLight[2] = light * 0.2f;
            AddTerrainLight(AsObject(objPtr)->Position[0], AsObject(objPtr)->Position[1], (float*)terrainLight, 3, (float*)PrimaryTerrainLight[0]);
            return (float*)0;
        }
        }
        break;

    case 1:
        switch (objType) {
        case 0x16:
        case 0x17:
        case 0x18:
            // IDA writes the model loop flag (+136) and scrolls texture V.
            AsModel(model)->StreamMesh = 1;
            AsObject(objPtr)->BlendMeshTexCoordV = -(float)((long long)WorldTime % 1000) * 0.001f;
            break;
        case 0x27:
        case 0x28:
        case 0x33:
            AsObject(objPtr)->HiddenMesh = -2;
            break;
        case 0x29: Object_SpawnAmbientFX(0, AsObject(objPtr), 0.0f, -30.0f, 240.0f); return (float*)0;     // 0xc1f00000, 0x43700000
        case 0x2a: Object_SpawnAmbientFX(0, AsObject(objPtr), 0.0f, 0.0f, 190.0f); return (float*)0;       // 0x433e0000
        case 0x34:
            if (!(rand() % 3)) {
                CreateEffect(215, (float*)(objPtr + 16), (float*)(objPtr + 28),
                              (float*)(objPtr + 232), 0, 0,
                              (float*)(uintptr_t)0xffffffffu, 0, 0);
                AsObject(objPtr)->HiddenMesh = -2;
            }
            break;
        }
        break;

    case 2:
        switch (objType) {
        case 20:
        case 65:
        case 86:
        case 88:
            // IDA's moving gate/bridge objects chase their target coordinate
            // until they are close enough, then select the correct turn arc.
            // This is visual state only; it must not synthesize a gate packet.
            if (!EditFlag && Hero) {
                const float dx = *(float*)(Hero + 16) - AsObject(objPtr)->HeadTargetAngle[0];
                const float dy = *(float*)(Hero + 20) - AsObject(objPtr)->HeadTargetAngle[1];
                const float distance = sqrtf(dx * dx + dy * dy);
                if (distance >= 200.0f) {
                    AsObject(objPtr)->Angle[2] = TurnAngle2(AsObject(objPtr)->Angle[2], AsObject(objPtr)->HeadAngle[2], 10.0f);
                    AsObject(objPtr)->Position[0] += (AsObject(objPtr)->HeadTargetAngle[0] - AsObject(objPtr)->Position[0]) * 0.2f;
                    AsObject(objPtr)->Position[1] += (AsObject(objPtr)->HeadTargetAngle[1] - AsObject(objPtr)->Position[1]) * 0.2f;
                } else if (objType == 86) {
                    const float heading = AsObject(objPtr)->Angle[2];
                    if (heading == 90.0f)  AsObject(objPtr)->Position[1] = AsObject(objPtr)->HeadTargetAngle[1] + 2.0f * (200.0f - distance);
                    if (heading == 270.0f) AsObject(objPtr)->Position[1] = AsObject(objPtr)->HeadTargetAngle[1] - 2.0f * (200.0f - distance);
                    if (heading == 0.0f)   AsObject(objPtr)->Position[0] = AsObject(objPtr)->HeadTargetAngle[0] + 2.0f * (200.0f - distance);
                    if (heading == 180.0f) AsObject(objPtr)->Position[0] = AsObject(objPtr)->HeadTargetAngle[0] - 2.0f * (200.0f - distance);
                    PlayBuffer(18, 0, 0);
                } else {
                    const float targetHeading = AsObject(objPtr)->HeadAngle[2];
                    if (targetHeading == 90.0f)  AsObject(objPtr)->Angle[2] = 30.0f - (200.0f - distance) * 0.5f;
                    if (targetHeading == 270.0f) AsObject(objPtr)->Angle[2] = 330.0f + (200.0f - distance) * 0.5f;
                    if (targetHeading == 0.0f)   AsObject(objPtr)->Angle[2] = 300.0f - (200.0f - distance) * 0.5f;
                    if (targetHeading == 180.0f) AsObject(objPtr)->Angle[2] = 240.0f + (200.0f - distance) * 0.5f;
                    PlayBuffer(17, 0, 0);
                }
            }
            break;
        case 0x1e:
        case 0x42: Object_SpawnAmbientFX(0, AsObject(objPtr), 0.0f, 0.0f, 50.0f); return (float*)0;        // 0x42480000
        }
        break;

    case 3:
        switch (objType) {
        case 0x12:
            AsObject(objPtr)->BlendMeshTexCoordV = (float)((long long)WorldTime % 1000) * 0.001f;
            break;
        case 0x27:
            AsObject(objPtr)->BlendMesh = 1;
            break;
        case 0x29:
            AsObject(objPtr)->BlendMesh = 0;
            AsObject(objPtr)->BlendMeshTexCoordV = (float)((long long)WorldTime % 2000) * 0.0005f;
            break;
        case 0x2a:
            AsModel(model)->StreamMesh = 0;
            AsObject(objPtr)->BlendMeshTexCoordU = (float)((long long)WorldTime % 500) * -0.002f;
            break;
        case 0x2b:
            AsModel(model)->StreamMesh = 0;
            AsObject(objPtr)->BlendMeshTexCoordU = (float)((long long)WorldTime % 500) * 0.002f;
            break;
        }
        break;

    case 4:
        switch (objType) {
        case 3:
        case 4:
            AsObject(objPtr)->BlendMeshTexCoordU = -(float)((long long)WorldTime % 1000) * 0.001f;
            break;
        case 0x12:
        case 0x17:
            AsObject(objPtr)->BlendMesh = 1;
            break;
        case 0x13:
        case 0x14:
            AsObject(objPtr)->BlendMesh = 4;
            AsObject(objPtr)->BlendMeshTexCoordU = -(float)((long long)WorldTime % 1000) * 0.001f;
            break;
        case 0x18:
            AsObject(objPtr)->HiddenMesh = -2;
            if (!(rand() % 64))
                CreateEffect(1200, (float*)(objPtr + 16), (float*)(objPtr + 28),
                              (float*)(objPtr + 232), 0, 0,
                              (float*)(uintptr_t)0xffffffffu, 0, 0);
            break;
        case 0x19:
            AsObject(objPtr)->HiddenMesh = -2;
            break;
        case 0x26:
        case 0x27: Effect_PhysicsTick(objPtr); return (float*)0;
        }
        break;

    case 5:
        if (objType == 2) {
            AsObject(objPtr)->BlendMesh = 0;
        } else if (objType == 3) {
            AsObject(objPtr)->BlendMesh = 0;
            AsObject(objPtr)->BlendMeshLight = (float)(rand() % 4 + 6) * 0.1f;
        }
        break;

    case 6:
        if (objType == 0x15) {
            AsObject(objPtr)->BlendMesh = 3;
            AsObject(objPtr)->BlendMeshTexCoordV = -(float)((long long)WorldTime % 1000) * 0.001f;
        } else if (objType == 0x26) {
            AsObject(objPtr)->HiddenMesh = -2;  // SubType = -2
        }
        break;

    case 7:
        switch (objType) {
        case 0x16:
            AsObject(objPtr)->Timer += 0.1f;
            AsObject(objPtr)->HiddenMesh = -2;
            if (AsObject(objPtr)->Timer > 10.0f) AsObject(objPtr)->Timer = 0.0f;
            if (AsObject(objPtr)->Timer > 5.0f)
                Particle_Spawn(1241, (float*)(objPtr + 16), (float*)(objPtr + 28),
                               (float*)(objPtr + 232), 0, 1.0f, 0);
            break;
        case 0x17:
            AsObject(objPtr)->BlendMesh = 0;
            AsObject(objPtr)->BlendMeshLight = sinf((float)WorldTime * 0.002f) * 0.3f + 0.5f;
            break;
        case 0x20:
        case 0x22:
            AsObject(objPtr)->BlendMesh = 1;
            AsObject(objPtr)->BlendMeshLight = (sinf((float)WorldTime * 0.004f) + 1.0f) * 0.5f;
            break;
        case 0x26:
            AsObject(objPtr)->BlendMesh = 0;
            break;
        case 0x28:
            AsObject(objPtr)->BlendMesh = 0;
            AsObject(objPtr)->Velocity = 0.03f;
            AsObject(objPtr)->BlendMeshLight = sinf((float)WorldTime * 0.004f) * 0.3f + 0.5f;
            break;
        }
        break;

    case 8:
        if (objType == 2) {
            AsObject(objPtr)->BlendMesh = 0;
            AsObject(objPtr)->BlendMeshTexCoordU = -(float)((long long)WorldTime % 1000) * 0.001f;
            return (float*)0;
        }
        if (objType == 4) {
            const float wave = sinf((float)WorldTime * 0.002f) * 0.35f + 0.65f;
            AsObject(objPtr)->BlendMesh = 0;
            AsObject(objPtr)->BlendMeshLight = wave;
            AsObject(objPtr)->BlendMeshTexCoordV = -(float)((long long)WorldTime % 10000) * 0.0001f;
        } else if (objType == 7) {
            const float wave = sinf((AsObject(objPtr)->Angle[2] * 100.0f + (float)WorldTime) * 0.002f) * 0.35f + 0.65f;
            float light[3] = { wave, wave * 0.6f, wave * 0.2f };
            AsObject(objPtr)->BlendMesh = 0;
            AsObject(objPtr)->BlendMeshLight = wave;
            AddTerrainLight(AsObject(objPtr)->Position[0], AsObject(objPtr)->Position[1], (float*)light, 3, (float*)PrimaryTerrainLight[0]);
            return (float*)0;
        } else if (objType == 0x0b) {
            AsObject(objPtr)->BlendMeshTexCoordV = -(float)((long long)WorldTime % 10000) * 0.0002f;
            return (float*)0;
        } else if (objType == 0x0c) {
            const float scroll = -(float)((long long)WorldTime % 50000) * 0.00005f;
            AsObject(objPtr)->BlendMeshTexCoordU = scroll;
            AsObject(objPtr)->BlendMeshTexCoordV = scroll;
            return (float*)0;
        } else if (objType == 0x0d) {
            AsObject(objPtr)->BlendMeshTexCoordV = -(float)((long long)WorldTime % 10000) * 0.0002f;
            return (float*)0;
        } else if (objType == 0x3d || objType == 0x41 || objType == 0x42) {
            const float scroll = -(float)((long long)WorldTime % 1000) * 0.001f;
            const float wave = sinf((float)WorldTime * 0.002f) * 0.35f + 0.65f;
            float light[3] = { wave, wave * 0.6f, wave * 0.2f };
            AsObject(objPtr)->BlendMesh = 1;
            AsObject(objPtr)->BlendMeshTexCoordV = scroll;
            AddTerrainLight(AsObject(objPtr)->Position[0], AsObject(objPtr)->Position[1], (float*)light, 2, (float*)PrimaryTerrainLight[0]);
        } else if (objType == 0x3f || objType == 0x40) {
            AsObject(objPtr)->HiddenMesh = -2;
        } else if (objType == 0x48) {
            AsObject(objPtr)->BlendMesh = 0;
            AsObject(objPtr)->BlendMeshTexCoordV = -(float)((long long)WorldTime % 10000) * 0.0002f;
        } else if (objType == 0x49 || objType == 0x4b || objType == 0x4f) {
            AsObject(objPtr)->BlendMeshTexCoordV = -(float)((long long)WorldTime % 10000) * 0.0002f;
        } else if (objType == 0x52) {
            *(DWORD *)&AsObject(objPtr)->BlendMesh = 0;
            *(DWORD *)&AsObject(objPtr)->Light[0] = 0x3f800000;  // light R = 1.0
            *(DWORD *)&AsObject(objPtr)->Light[1] = 0x3f800000;  // light G = 1.0
            *(DWORD *)&AsObject(objPtr)->Light[2] = 0x3f800000;  // light B = 1.0
        }
        break;
    }

    // For worlds 0xb..0x10: check object type 9/10 visibility
    if (gMapManager.GetCurrentMap() >= 0xb && gMapManager.GetCurrentMap() <= 0x10) {
        int t = (int)AsObject(objPtr)->Type;
        if (t >= 9 && t <= 10) {
            if (AsObject(objPtr)->PKKey == 4) {
                return (float*)0;
            }
            AsObject(objPtr)->HiddenMesh = -2;  // SubType = -2
        }
    }

    return (float*)0;
}

// MoveHeavenThunder @ 0x004FED90 (~472 lines) — SUMMARY STUB
// Lightning storm for World 10 (Icarus). Random bolts via CreateEffect(0xb6).
// Adds terrain light flash, returns nonzero when strike occurs.
int __stdcall MoveHeavenThunder(void) {
    // Port fiel de IDA MoveHeavenThunder (0x004FED90).
    //
    // `CreateEffect(182, ...)`: el tipo 182 es el modelo `cloud`
    // (`OpenWorldModels` case 10 hace `AccessModelWithTextures(182, "Data\Object11", "cloud", -1)`
    // + `OpenPNG("Effect\clouds.jpg", 1268)`), y `RenderEffects` lo dibuja por su
    // `case 182:`. O sea ESTE es el generador de las nubes de Icarus.
    //
    // Devuelve `objectCount` — un indice de objeto al azar que MoveObjects usa
    // para elegir a cual colgarle el rayo.
    int objectCount = 0;

    if (rand() % 50) return 0;

    float Position[3], Light[3], Angle[3];

    // Flash de luz sobre el terreno.
    Position[0] = (float)(rand() % 300) + *(float *)(Hero + 16) - 150.0f;
    Position[1] = *(float *)(Hero + 20);
    Position[2] = 0.0f;
    rand();                                    // IDA descarta este rand()
    {
        const float lum = (float)(rand() % 4 + 4) * 0.050000001f;
        Light[0] = lum * 0.30000001f;
        Light[1] = Light[0];
        Light[2] = lum * 0.081f;
    }
    AddTerrainLight(Position[0], Position[1], (float*)Light, 2, (float*)PrimaryTerrainLight[0]);

    // La NUBE: efecto 182 en la posicion del heroe (no en Position).
    memset(Angle, 0, sizeof(Angle));
    CreateEffect(182, (float *)(Hero + 16), Angle, Light,
                  (float *)0, (float *)0, (float *)0xffffffff, (float *)0, 0);

    if (VisibleObjectCount) objectCount = rand() % (int)VisibleObjectCount;

    // Segunda fase (20%): rayo bifurcado.
    if (rand() % 5) return objectCount;

    float angle[3] = { 0.0f, 0.0f, -45.0f };
    float Matrix1[12], Matrix2[12];
    float position[3], pos[3];
    Matrix_BuildFromEuler(angle, Matrix1);

    switch (rand() % 4) {
    case 0:
        position[0] = -400.0f; position[1] = -1000.0f; position[2] = 0.0f;
        Vector_Rotate(position, Matrix1, position);
        pos[0] = position[0] + *(float *)(Hero + 16);
        pos[1] = position[1] + *(float *)(Hero + 20);
        pos[2] = position[2] + *(float *)(Hero + 24);
        angle[0] = 0.0f; angle[1] = 0.0f; angle[2] = 240.0f;
        Matrix_BuildFromEuler(angle, Matrix2);
        position[0] = -200.0f; position[1] = -1000.0f;
        break;
    case 1:
        position[0] = -300.0f; position[1] = -400.0f; position[2] = 0.0f;
        Vector_Rotate(position, Matrix1, position);
        // OJO: este caso RESTA (los otros tres suman). Es asi en IDA.
        pos[0] = *(float *)(Hero + 16) - position[0];
        pos[1] = *(float *)(Hero + 20) - position[1];
        pos[2] = *(float *)(Hero + 24) - position[2];
        angle[0] = 0.0f; angle[1] = 0.0f; angle[2] = 210.0f;
        Matrix_BuildFromEuler(angle, Matrix2);
        position[0] = -500.0f; position[1] = -1000.0f;
        break;
    case 2:
        position[0] = -200.0f; position[1] = -400.0f; position[2] = 0.0f;
        Vector_Rotate(position, Matrix1, position);
        pos[0] = position[0] + *(float *)(Hero + 16);
        pos[1] = position[1] + *(float *)(Hero + 20);
        pos[2] = position[2] + *(float *)(Hero + 24);
        angle[0] = 0.0f; angle[1] = 0.0f; angle[2] = 235.0f;
        Matrix_BuildFromEuler(angle, Matrix2);
        position[0] = -1000.0f; position[1] = -1500.0f;
        break;
    default:
        position[0] = -200.0f; position[1] = 400.0f; position[2] = 0.0f;
        Vector_Rotate(position, Matrix1, position);
        pos[0] = position[0] + *(float *)(Hero + 16);
        pos[1] = position[1] + *(float *)(Hero + 20);
        pos[2] = position[2] + *(float *)(Hero + 24);
        angle[0] = 0.0f; angle[1] = 0.0f; angle[2] = 200.0f;
        Matrix_BuildFromEuler(angle, Matrix2);
        position[0] = -600.0f; position[1] = -1200.0f;
        break;
    }
    position[2] = 0.0f;

    Vector_Rotate(position, Matrix2, position);
    angle[2] = 0.0f;
    Position[0] = pos[0] - position[0];
    Position[1] = pos[1] - position[1];
    Position[2] = pos[2] - position[2] - 300.0f;
    position[0] = pos[0] + position[0];
    position[1] = pos[1] + position[1];
    position[2] = pos[2] + position[2] - 300.0f;

    for (int n = 0; n < 2; ++n) {
        const float scale = (float)(rand() % 10) + 40.0f;
        Joint_Create(1255, position, Position, angle, 9, 0, scale, -1, 0);
    }
    return objectCount;
}

// MoveObjects @ 0x004FF260 (~169 lines) — per-frame object update dispatcher
// World 10: MoveHeavenThunder. World 11..16: ambient particles.
// Iterates all object lists calling MoveObject_Special or Object_TickUpdate (el tick por objeto).
void __stdcall MoveObjects(void) {
    // 0x004FF260 — Per-frame object update dispatcher.
    // World 10: calls MoveHeavenThunder. World 11..16: spawn ambient particles.
    // Then iterates all object bucket lists (16 buckets per block, from DAT_083a021c)
    // calling MoveObject_Special (Object_AnimUpdate) or Object_TickUpdate (Object_RenderUpdate).
    // In World 10 with thunder active, spawns lightning joints on random objects.

    float Scale = 0.0f;
    if (gMapManager.GetCurrentMap() == 10) {
        Scale = (float)MoveHeavenThunder();
    }
    else if (gMapManager.GetCurrentMap() > 10 && gMapManager.GetCurrentMap() < 0x11) {
        // Worlds 11..16: spawn ambient particle near hero
        // IDA 004FF260: Angle is cleared and Light is full white.
        float light[3] = { 1.0f, 1.0f, 1.0f };
        float angle[3] = { 0.0f, 0.0f, 0.0f };
        float pos[3];
        pos[0] = (float)(rand() % 900 - 300) + *(float*)((char*)Hero + 0x10);
        pos[1] = (float)(rand() % 900 - 300) + *(float*)((char*)Hero + 0x14);
        pos[2] = (float)(rand() % 50) + *(float*)((char*)Hero + 0x18) + 250.0f;
        unsigned int r = rand() & 0x80000003;
        if ((int)r < 0) r = (r - 1 | 0xFFFFFFFC) + 1;
        if (r == 0) {
            // CreateParticle(0x4E1, pos, angle, light, 0, 1.0f, 0) — ambient dust
            // Signature confirmed from Ghidra:
            //   int CreateParticle(Type, float Position[3], float Angle[3], float Light[3],
            //                      int SubType, float Scale, DWORD Owner)
            Particle_Spawn(0x4E1, pos, angle, light, 3, 0.19f, 0);
        }
    }

    VisibleObjectCount = 0;  // reset visible object counter

    // IDA 0x004FF260: recorrer las 256 celdas en bloques de 16.
    SceneObjectCell* puVar4 = g_ObjectBucketGrid;
    do {
        int bucketsLeft = 0x10;
        do {
            char* pcVar6;
            char bucketFlag = static_cast<char>(puVar4->Visible);

            // Cada enlace debe identificar un nodo aun vivo de CreateObject.
            int bucketIter = 0;
            const int kBucketIterMax = 4096;

            Platform::RunValidatedOperation([&]() {
            if (bucketFlag == '\0') {
                // Static objects: just animate, don't render-update
                pcVar6 = static_cast<char*>(puVar4->Head);
                while (pcVar6 != NULL && SceneObjects::Contains(pcVar6) &&
                       ++bucketIter < kBucketIterMax) {
                    if (*pcVar6 != '\0') {
                        MoveObject_Special(AsObject(pcVar6));
                    }
                    pcVar6[EntityOffset(0x160)] = '\0';
                    pcVar6 = reinterpret_cast<char*>(AsObject(pcVar6)->SceneNext);
                }
            }
            else {
                // Dynamic objects: render-update + animate
                pcVar6 = static_cast<char*>(puVar4->Head);
                while (pcVar6 != NULL && SceneObjects::Contains(pcVar6) &&
                       ++bucketIter < kBucketIterMax) {
                    if (*pcVar6 != '\0' && pcVar6[EntityOffset(0x160)] != '\0') {
                        // IDA 0x004FF3B7: push edi pasa la dirección del objeto, no un float.
                        Object_TickUpdate(AsObject(pcVar6));
                        VisibleObjectCount++;

                        // Este bloque vive en **MoveObjects (0x004FF260)**, la funcion que contiene
                        // este mismo loop (no en `sub_4FDC00`, el tick por objeto), literal:
                        //
                        //   if ( World == 10 && objCount ) {
                        //     if ( rand() % 10 || (v5 = *(_WORD *)(v4 + 2), v5 < 0) || v5 > 5 )
                        //       --VisibleObjectCount;
                        //     else {
                        //       Light[i] = (double)(rand() % 10) * 0.02;
                        //       CreateSprite(1269, (float *)(v4 + 16), 0.5, Light, Hero, 0.0, 0);
                        //       Scale  = (double)(rand() % 20) + 10.0;
                        //       CreateJoint(1254, v4+16, v4+16, v4+28, 6, v4, Scale,  -1, 0);
                        //       Scalea = (double)(rand() % 20) + 10.0;
                        //       CreateJoint(1254, v4+16, v4+16, v4+28, 6, v4, Scalea, -1, 0);
                        //     }
                        //   }
                        //
                        // Son los rayos de tormenta que caen sobre los objetos del mapa en Icarus.
                        if (gMapManager.GetCurrentMap() == 10 && Scale != 0.0f) {
                            int r2 = rand();
                            if (r2 % 10 == 0 &&
                                *(short*)(pcVar6 + 2) >= 0 &&
                                *(short*)(pcVar6 + 2) < 6)
                            {
                                float light[3];
                                light[0] = (float)(rand() % 10) * 0.02f;
                                light[1] = (float)(rand() % 10) * 0.02f;
                                light[2] = (float)(rand() % 10) * 0.02f;
                                CreateSprite(1269, (float*)(pcVar6 + 16), 0.5f,
                                             light, (intptr_t)Hero, 0.0f, 0);
                                Scale = (float)(rand() % 20) + 10.0f;
                                Joint_Create(1254, (float*)(pcVar6 + 16),
                                             (float*)(pcVar6 + 16), (float*)(pcVar6 + 28),
                                             6, (intptr_t)pcVar6, Scale, -1, 0);
                                Scale = (float)(rand() % 20) + 10.0f;
                                Joint_Create(1254, (float*)(pcVar6 + 16),
                                             (float*)(pcVar6 + 16), (float*)(pcVar6 + 28),
                                             6, (intptr_t)pcVar6, Scale, -1, 0);
                            }
                            else {
                                VisibleObjectCount--;
                            }
                        }
                        MoveObject_Special(AsObject(pcVar6));
                    }
                    pcVar6 = reinterpret_cast<char*>(AsObject(pcVar6)->SceneNext);
                } // end while linked list
            }
            }); // Windows conserva la proteccion SEH del recorrido.
            ++puVar4;
            bucketsLeft--;
        } while (bucketsLeft != 0);

        // El límite es el final real de la grilla, independiente de sizeof(void*).
        if (puVar4 >= g_ObjectBucketGrid + 256) {
            return;
        }
    } while (true);
}

// MoveBugs @ 0x005001F0 — PORT FIEL 1:1 desde IDA (sub_5001F0).
// Butterfly/mount/ambient update: chequea owner vivo, fade de
// alpha, copia pos del owner, dispatch de acción por CurrentAction del owner,
// avanza el BMD, y para el hada/uniria-helper (816/817) hace el follow-movement.
//
// Layout de entry (base = e, stride 0x1BC, 10 entries en ButterflyObjectPool):
//   +0x00 BYTE Live      +0x02 short type    +0x04 DWORD subType
//   +0x10 posX +0x14 posY +0x18 posZ   +0x1c angleX +0x20 angleY +0x24 angleZ
//   +0xC0 velX +0xC4 velY +0xC8 velZ   +0xCC animSpeed
//   +0xFC DWORD Owner    +0x105 curAction  +0x106 priorAction
//   +0x108 frame +0x10C priorFrame        +0x168 alpha-target
// Owner (CharactersClient) offsets: +0x10/14/18 pos, +0x1c/20/24 ang,
//   +0x7c(124) state, +0x84(132) Kind, +0x105(261) CurrentAction.
// CustomPet: movimiento del bug de un pet del catálogo.  `orbit` da vueltas
// alrededor del dueño (el "stand" del Collecter del 5.2: radio, período y
// altura); `follow` se queda detrás del dueño.  En los dos acerca la posición
// al objetivo y mira hacia donde va.
static void CustomPet_Move(char* e, const BYTE* owner, const Proto::CATALOG_PET& pet)
{
    if (!owner) return;
    float target[3];
    const float* ownerPos = (const float*)(owner + 0x10);

    // Collecter del 5.2: si hay zen cerca del dueño, va hasta el más cercano y
    // da vueltas cortas sobre él hasta que el server lo levanta (y el zen
    // desaparece del suelo).  El server decide; esto es sólo lo que se ve.
    const float* zen = nullptr;
    if ((pet.Flags & Proto::CATALOG_PET_FLAG_COLLECT) && GroundItemPool) {
        const float range = (float)pet.CollectRange * 100.0f + 50.0f;
        float best = range * range;
        for (int i = 0; i < 1000; ++i) {
            const BYTE* ip = (const BYTE*)GroundItemPool + i * GROUND_ITEM_STRIDE;
            if (ip[72] == 0 || *(const short*)(ip + 74) != 863) continue;   // zen
            const float* p = (const float*)(ip + 88);
            const float dx = p[0] - ownerPos[0], dy = p[1] - ownerPos[1];
            const float d = dx * dx + dy * dy;
            if (d < best) { best = d; zen = p; }
        }
    }

    if (zen) {
        const float t = (float)(Platform::GetTimer().Ticks() % 2000) / 2000.0f * 6.2831853f;
        target[0] = zen[0] + sinf(t) * 20.0f;
        target[1] = zen[1] + cosf(t) * 20.0f;
        target[2] = zen[2] + pet.Height;
    } else if (pet.Movement == Proto::CATALOG_PET_MOVE_ORBIT) {
        const float t = (float)(Platform::GetTimer().Ticks() % (DWORD)pet.Period) / pet.Period * 6.2831853f;
        target[0] = ownerPos[0] + sinf(t) * pet.Radius;
        target[1] = ownerPos[1] + cosf(t) * pet.Radius;
    } else {
        const float a = *(const float*)(owner + 0x24) * 0.017453292f;
        target[0] = ownerPos[0] + sinf(a) * pet.Radius;
        target[1] = ownerPos[1] - cosf(a) * pet.Radius;
    }
    if (!zen) target[2] = ownerPos[2] + pet.Height;

    float* pos = (float*)(e + 0x10);
    const float dx = target[0] - pos[0], dy = target[1] - pos[1];
    if (dx * dx + dy * dy > 900.0f * 900.0f) {
        pos[0] = target[0]; pos[1] = target[1];   // teleport o muy lejos
    } else {
        pos[0] += dx * 0.2f;
        pos[1] += dy * 0.2f;
    }
    pos[2] += (target[2] - pos[2]) * 0.2f;
    if (dx * dx + dy * dy > 4.0f)
        *(float*)(e + 0x24) = TurnAngle2(*(float*)(e + 0x24), CreateAngle(pos[0], pos[1], target[0], target[1]), 20.0f);

    *(float*)(e + 0x0C) = pet.Scale;                // Scale
    *(float*)&((OBJECT*)(uintptr_t)(e))->Alpha = 1.0f;                    // Alpha
    if (pet.BlendMesh != 0xFF) {
        *(int*)(e + 100) = pet.BlendMesh;           // BlendMesh
        *(float*)(e + 104) = 1.0f;                  // BlendMeshLight
    }
    SetAction(AsObject(e), pet.Action);
    if (*(float*)(e + 0xCC) <= 0.0f) *(float*)(e + 0xCC) = 0.25f;
}

void __stdcall MoveBugs(void) {
    extern unsigned char* TerrainWall;

    char*  base = (char*)ButterflyObjectPool;
    DWORD* v0   = (DWORD*)(base + 0xFC);      // = &unk_83A1314 (owner field de entry 0)
    for (int slot = 0; slot < 10; ++slot) {
        char* e = (char*)v0 - offsetof(OBJECT, Owner);           // v1 — entry base
        if (*(BYTE*)e == 0)                    // !Live
            goto next_bug;

    { // El salto de salida no entra en el ámbito de estas variables.
        intptr_t owner = (intptr_t)AsObject(e)->Owner;                     // *v0 — Owner ptr
        if (SceneFlag == 5) {               // SceneFlag == InGame
            if (owner == 0 || *(BYTE*)owner == 0 || *(BYTE*)(owner + 132) != 1) {
                *(BYTE*)e = 0;                 // kill: owner muerto / Kind != 1
                goto next_bug;
            }
        }
        Alpha(AsObject(e));              // Actualiza el alpha sin truncar la dirección.

        {
        intptr_t   v2 = (intptr_t)owner;
        float x2 = *(float*)(v2 + 16);         // owner posX
        float y2 = *(float*)(v2 + 20);         // owner posY
        int   v4 = AsObject(e)->Type;           // type
        char* v40 = (char*)(ModelsBase + BMD_STRIDE * v4);   // Models[v4]
        float v36 = 0.0f;                      // trackDist (solo usado por 816/817)

        if (v4 > 267) {
            int v25 = v4 - 816;
            if (v25 == 0) {
                // v4 == 816 (hada): 4× polvo brillante (Particle_Spawn 1175)
                float v49[3] = { 0.40000001f, 0.40000001f, 0.40000001f };
                for (int v26 = 4; v26; --v26) {
                    float v45[3];
                    v45[0] = (float)(rand() % 16 - 8);
                    v45[1] = (float)(rand() % 16 - 8);
                    int v27 = rand() % 16;
                    v45[0] = v45[0] + AsObject(e)->Position[0];
                    v45[1] = v45[1] + AsObject(e)->Position[1];
                    v45[2] = (float)(v27 - 8) + AsObject(e)->Position[2];
                    Particle_Spawn(1175, v45, (float*)(e + 0x1c), v49, 1, 1.0f, 0);
                }
                v36 = 150.0f;
            } else if (v25 == 1) {
                // v4 == 817
                v36 = 150.0f;
            }
            // else: v4 > 267 pero no 816/817 → cae a LABEL_72 con v36=0
        }
        else if (v4 == 267 || v4 == 195) {
            // ── LABEL_16 — montura (195=Uniria / 267=Dinorant) ──────────────
            int idx = (unsigned char)(int)(*(float*)(v2 + 16) * 0.0099999998f)
                    + (((unsigned char)(int)(*(float*)(v2 + 20) * 0.0099999998f)) << 8);
            if ((TerrainWall[idx] & 1) == 1) {
                *(DWORD *)&AsObject(e)->Alpha = 0;      // en muro: apaga alpha, no copia pos
            } else {
                intptr_t  v8 = owner;
                char v9 = *(BYTE*)(v8 + 124);
                if (v9 == 1 || v9 == 2) {
                    float v10 = AsObject(e)->Alpha - 0.1f;
                    AsObject(e)->Alpha = v10;
                    if (v10 < 0.0f) *(DWORD *)&AsObject(e)->Alpha = 0;
                } else {
                    *(DWORD *)&AsObject(e)->Alpha = 0x3F800000;   // 1.0f
                }
                *(DWORD *)&AsObject(e)->Position[0] = *(DWORD*)(v8 + 16);   // posX
                short v11 = AsObject(e)->Type;               // type
                *(DWORD *)&AsObject(e)->Position[1] = *(DWORD*)(v8 + 20);   // posY
                int   v12 = gMapManager.GetCurrentMap();
                float v37 = *(float*)(v8 + 24);
                AsObject(e)->Position[2] = v37;                  // posZ
                if (v11 == 267) {
                    if (v12 == 8 || v12 == 10)   AsObject(e)->Position[2] = v37 - 10.0f;
                    else if (v12 != -1)          AsObject(e)->Position[2] = v37 - 30.0f;
                }
                *(DWORD *)&AsObject(e)->Angle[0] = *(DWORD*)(v8 + 28);   // angleX
                *(DWORD *)&AsObject(e)->Angle[1] = *(DWORD*)(v8 + 32);   // angleY
                *(DWORD *)&AsObject(e)->Angle[2] = *(DWORD*)(v8 + 36);   // angleZ
                BYTE v14 = *(BYTE*)(v8 + EntityOffset(261));              // owner CurrentAction
                if ((v14 >= 13 && v14 <= 33) || v14 == 76 || v14 == 77) {
                    if (v11 == 267 && (v12 == 8 || v12 == 10)) SetAction(AsObject(e), 3);
                    else                                       SetAction(AsObject(e), 2);
                    if ((rand() & 1) == 0 && gMapManager.GetCurrentMap() != 10) {
                        float Light[3] = { 1.0f, 1.0f, 1.0f };
                        float Position[3];
                        Position[0] = (float)(rand() % 64 - 32) + AsObject(e)->Position[0];
                        Position[1] = (float)(rand() % 64 - 32) + AsObject(e)->Position[1];
                        Position[2] = (float)(rand() % 32 - 16) + AsObject(e)->Position[2];
                        if (gMapManager.GetCurrentMap() == 2) Particle_Spawn(1220, Position, (float*)(e + 0x1c), Light, 0, 1.0f, 0);
                        else            Particle_Spawn(1221, Position, (float*)(e + 0x1c), Light, 0, 1.0f, 0);
                    }
                    *(DWORD *)&AsObject(e)->Velocity = 0x3EAE147B;        // animSpeed = 0.34f
                    *(BYTE*)e = *(BYTE*)owner;               // Live = owner.Live
                } else if (v14 == 64 || v14 == 65) {
                    if (v12 == 8 || v12 == 10) SetAction(AsObject(e), 7);
                    else                       SetAction(AsObject(e), 6);
                    *(DWORD *)&AsObject(e)->Velocity = 0x3EAE147B;
                    *(BYTE*)e = *(BYTE*)owner;
                } else if (v14 < 0x22 || v14 > 0x37) {
                    if (v11 == 267 && (v12 == 8 || v12 == 10)) SetAction(AsObject(e), 1);
                    else                                       SetAction(AsObject(e), 0);
                    *(DWORD *)&AsObject(e)->Velocity = 0x3EAE147B;
                    *(BYTE*)e = *(BYTE*)owner;
                } else if (v11 == 267) {
                    if (v12 == 8 || v12 == 10) SetAction(AsObject(e), 5);
                    else                       SetAction(AsObject(e), 4);
                    *(DWORD *)&AsObject(e)->Velocity = 0x3EAE147B;
                    *(BYTE*)e = *(BYTE*)owner;
                } else {
                    SetAction(AsObject(e), 3);
                    *(DWORD *)&AsObject(e)->Velocity = 0x3EAE147B;
                    *(BYTE*)e = *(BYTE*)owner;
                }
            }
        }
        else {
            int v5 = v4 - 175;
            if (v5 == 0) {
                // v4 == 175 (criatura ambiental)
                v36 = 100.0f;
                float Light[3] = { 0.40000001f, 0.60000002f, 1.0f };
                if ((rand() & 1) == 0) {
                    Particle_Spawn(1220, (float*)(e + 0x10), (float*)(e + 0x1c), Light, 1, 1.0f, 0);
                }
            }
            // else: v4 no es 175/195/267 → cae a LABEL_72 con v36=0
        }

        // ── LABEL_72 — avance BMD común + follow (solo 816/817) ─────────────
        {
        float* v28 = (float*)(e + 0x10);
        *(BYTE*)(v40 + 160 + BMD_FIELD_SHIFT) = AsObject(e)->CurrentAction;          // model.CurrentAction
        BMD__PlayAnimation((void*)v40, (float*)(e + EntityOffset(0x108)), (float*)(e + EntityOffset(0x10C)),
                     (void*)(e + EntityOffset(0x106)), AsObject(e)->Velocity);   // sub_440AA0 (a6/a7 unused)

        short v29 = AsObject(e)->Type;
        // 0.97.20: pet custom (Data/Custom/Pets del server).
        if (const Proto::CATALOG_PET* pet = gContentCatalog.GetPetByModel(v29)) {
            CustomPet_Move(e, (BYTE*)owner, *pet);
        }
        if (v29 == 816 || v29 == 817) {
            float v30 = AsObject(e)->Position[1];                // posY
            float x1  = *v28;                                // posX
            float v31 = (y2 - v30) * (y2 - v30) + (x2 - x1) * (x2 - x1);
            float v38 = v36 * v36;
            if (v31 >= v38) {
                float v41 = CreateAngle(x1, v30, x2, y2);   // Movement_Tick (CreateAngle)
                AsObject(e)->Angle[2] = TurnAngle2(AsObject(e)->Angle[2], v41, 20.0f);
            }
            // PORT FIEL 1:1: el ASM (0x5007DB) escribe la matriz de
            // AngleMatrix en `[esi+0x90]` (campo scratch), NO en 0x24. Hex-Rays lo
            // decompiló como `(float*)v1+9`=0x24 pero es un artefacto: el disasm real
            // es `lea ebx,[esi+90h]`. angleZ (0x24) queda intacto → TurnAngle acumula
            // el giro y el hada ORBITA al char (movimiento tangencial cuando está lejos).
            Matrix_BuildFromEuler((float*)(e + 0x1c), (float*)(e + 0x90));   // AngleMatrix → scratch 0x90
            float out[3];
            Vector_Rotate((float*)(e + 0xC0), (float*)(e + 0x90), out);   // VectorRotate(vel@0xC0, mat@0x90)
            *v28 = out[0] + *v28;
            AsObject(e)->Position[1] = out[1] + AsObject(e)->Position[1];
            AsObject(e)->Position[2] = out[2] + AsObject(e)->Position[2];
            AsObject(e)->Position[2] = (float)(rand() % 16 - 8) + AsObject(e)->Position[2];
            if ((rand() & 0x1F) == 0) {
                if (v31 < v38) {
                    AsObject(e)->Direction[1] = (float)(rand() % 64 + 16) * -0.1f;
                    AsObject(e)->Angle[2] = (float)(rand() % 360);
                } else {
                    AsObject(e)->Direction[1] = (float)(rand() % 64 + 128) * -0.1f;
                }
                *(DWORD *)&AsObject(e)->Direction[0] = 0;
                AsObject(e)->Direction[2] = (float)(rand() % 64 - 32) * 0.1f;
            }
            intptr_t v35 = owner;
            if (*(float*)(owner + 24) + 100.0f > AsObject(e)->Position[2])
                AsObject(e)->Direction[2] = AsObject(e)->Direction[2] + 1.5f;
            if (*(float*)(v35 + 24) + 200.0f < AsObject(e)->Position[2])
                AsObject(e)->Direction[2] = AsObject(e)->Direction[2] - 1.5f;
        }
        }
        }

    }
next_bug:
        v0 += OBJECT_STRIDE / 4;                              // +0x1BC bytes
    }
}

namespace pc_m17_1 {
// IDA: sub_4FDC00 (0x004FDC00), emisores fijos de Lorencia, Dungeon y Devias.
struct SceneFlamePreset {
    int Variant;
    int Count;
    float Offset[2][3];
    bool RandomAlpha;
    bool HideMesh;
};
constexpr SceneFlamePreset SceneFlames[] = {
    { 0, 1, {{0, 0, 200}}, false, false },
    { 0, 1, {{0, -30, 60}}, false, false },
    { 0, 1, {{0, 0, 60}}, true, false },
    { 0, 2, {{-150, -150, 140}, {150, -150, 140}}, false, false },
    { 0, 2, {{90, -200, 30}, {90, 200, 30}}, false, false },
    { 0, 1, {{0, 0, 0}}, false, true },
    { 1, 1, {{0, 0, 0}}, false, true },
    { 2, 1, {{0, 0, 0}}, false, true },
    { 0, 1, {{0, -30, 240}}, false, false },
    { 0, 1, {{0, 0, 190}}, false, false },
    { 0, 1, {{0, 0, 50}}, false, false },
};
struct FlameIndexTable {
    unsigned char indices[133];
    constexpr unsigned char operator[](int i) const { return indices[i]; }
};
constexpr FlameIndexTable MakeLorenciaFlameIndices()
{
    FlameIndexTable table{};
    unsigned char* indices = table.indices;
    indices[50] = 0; indices[51] = 1; indices[52] = 2;
    indices[55] = 3; indices[80] = 4;
    indices[130] = 5; indices[131] = 6; indices[132] = 7;
    return table;
}
constexpr auto LorenciaFlameIndices = MakeLorenciaFlameIndices();

void EmitSceneFlames(char* object, const SceneFlamePreset& preset)
{
    for (int i = 0; i < preset.Count; ++i) {
        const auto& offset = preset.Offset[i];
        Object_SpawnAmbientFX(preset.Variant, AsObject(object), offset[0], offset[1], offset[2]);
    }
    if (preset.RandomAlpha)
        *(float*)(object + 104) = (double)(rand() % 6 + 4) * 0.1;
    if (preset.HideMesh)
        *(int*)(object + 88) = -2;
}
} // namespace
using namespace pc_m17_1;

// === Object_TickUpdate / MoveObjects (0x004FDC00) ===
// Gateada por IDA_PORT_004FDC00, que esta definida.
// Es la copia VIVA: el `MoveObject_PerWorld` de mas arriba en este archivo es
// el resumen viejo y no tiene llamadores (su unico call site, en
// Scene_ObjectLegacy.cpp, esta bajo `#ifndef IDA_PORT_004FDC00`).
// Alias locales para este port. #undef al final del bloque.
#define Models      ModelsBase
extern void __cdecl Effect_PhysicsTick(uintptr_t Object); // Efectos del mapa 4
extern "C" void DbgLogPublic(const char*);        // [DIAG activación temporal]
void __cdecl Object_TickUpdate(OBJECT* object)
{
  // IDA 0x004FDD00/0x004FDD0D: carga la dirección y lee Type en +2.
  // Se conserva la aritmética en bytes hasta migrar los layouts en su propia capa.
  const uintptr_t o = reinterpret_cast<uintptr_t>(object);
  double v1; // st7
  short v3; // ax
  short v4; // ax
  uintptr_t v5; // Dirección del modelo, IDA 0x004FDC00.
  float *v6; // ebp
  float *v7; // edi
  double v8; // st7
  double v9; // st7
  double v10; // st7
  long double v11; // st7
  long double v12; // st7
  short v13; // cx
  double v14; // st6
  double v15; // st4
  long double v16; // st7
  int v17; // eax
  bool v18; // zf
  signed int v19; // eax
  int v20; // eax
  double v21; // st7
  long double v22; // st7
  long double v23; // st7
  double v24; // st7
  double v25; // st7
  long double v26; // st7
  int v27; // eax
  float xf; // [esp+0h] [ebp-40h]
  float yf; // [esp+4h] [ebp-3Ch]
  float v30[3]; // [esp+28h] [ebp-18h] BYREF
  float Light[3]; // [esp+34h] [ebp-Ch] BYREF
  float oa; // [esp+44h] [ebp+4h]
  float ob; // [esp+44h] [ebp+4h]

  if ( gMapManager.GetCurrentMap() == 9 )
  {
    if ( (long long)WorldTime % 4000 < 1000 && !(rand() % 100) )
    {
      v1 = (double)(rand() % 12 + 4) * 0.1;
      Light[0] = v1 * 0.2;
      Light[1] = v1 * 0.30000001;
      Light[2] = v1 * 0.5;
      yf = (double)(rand() % 1200) + *(float *)(Hero + 20) - 600.0;
      xf = (double)(rand() % 1200) + *(float *)(Hero + 16) - 600.0;
      AddTerrainLight(xf, yf, (float*)Light, 12, (float*)PrimaryTerrainLight[0]);
    }
    PlayBuffer(1, 0, 1);
  }
  if ( !gMapManager.GetCurrentMap() )
  {
    v3 = *(WORD *)(o + 2);
    if ( v3 != 125 && v3 != 126 )
    {
      goto LABEL_22;
    }
    if ( HeroTile == 4 )
    {
      *(DWORD *)&((OBJECT*)(uintptr_t)(o))->AlphaTarget = 0;
    }
    else
    {
      *(DWORD *)&((OBJECT*)(uintptr_t)(o))->AlphaTarget = 1065353216;
    }
  }
  if ( gMapManager.GetCurrentMap() == 2 )
  {
    v4 = *(WORD *)(o + 2);
    if ( v4 == 81 || v4 == 82 || v4 == 96 || v4 == 98 || v4 == 99 )
    {
      if ( HeroTile == 3 || HeroTile >= 10 )
      {
        *(DWORD *)&((OBJECT*)(uintptr_t)(o))->AlphaTarget = 0;
      }
      else
      {
        *(DWORD *)&((OBJECT*)(uintptr_t)(o))->AlphaTarget = 1065353216;
      }
    }
  }
LABEL_22:
  Alpha(AsObject(o));
  if ( *(float *)&((OBJECT*)(uintptr_t)(o))->Alpha < 0.0099999998 )
  {
    return;
  }
  v5 = Models + BMD_STRIDE * *(short *)(o + 2);
  *(BYTE *)(v5 + 160 + BMD_FIELD_SHIFT) = *(BYTE *)&((OBJECT*)(uintptr_t)(o))->CurrentAction;
  oa = *(float *)(o + 204);
  if ( gMapManager.GetCurrentMap() == 8 && *(WORD *)(o + 2) == 8 )
  {
    oa = oa * 4.0;
  }
  v6 = (float *)(o + 28);
  v7 = (float *)(o + 16);
  // NOTA: nuestro BMD__PlayAnimation (BMD_Anim.cpp) es la variante de 5 args (avanza
  // el frame). El IDA sub_440AA0 toma 7 (los 2 últimos = pos/vel para root-motion
  // de la animación). Los omitimos: el avance de frame —lo que faltaba— funciona.
  BMD__PlayAnimation((void*)v5, (float*)(o + EntityOffset(264)), (float*)(o + EntityOffset(268)),
               (void*)(o + EntityOffset(262)), oa);
  if ( SceneFlag == 2 || SceneFlag == 4 )
  {
    if ( *(WORD *)(o + 2) == 160 )
    {
      v9 = (double)((long long)WorldTime % 4000);
    }
    else
    {
      if ( *(WORD *)(o + 2) != 161 )
      {
        if ( *(WORD *)(o + 2) == 162 )
        {
          if ( CameraWalkCut )
          {
            v8 = 1.5;
          }
          else
          {
            v8 = (double)CurrentCameraCount * 0.0020000001;
          }
          *(float *)(o + 232) = v8;
          *(float *)(o + 236) = v8;
          *(float *)(o + 240) = v8;
          *(float *)(o + 104) = v8;
        }
        goto LABEL_38;
      }
      v9 = (double)((long long)WorldTime % 4000);
    }
    *(float *)(o + 112) = -(v9 * 0.00025000001);
  }
LABEL_38:
  switch ( gMapManager.GetCurrentMap() )
  {
    case 0:
      switch ( *(WORD *)(o + 2) )
      {
        case 0x32: case 0x33: case 0x34: case 0x37: case 0x50:
        case 0x82: case 0x83: case 0x84:
          EmitSceneFlames((char*)o, SceneFlames[LorenciaFlameIndices[*(WORD*)(o + 2)]]);
          break;
        case 0x5A:
          v10 = (double)(rand() % 2 + 6) * 0.1;
          v30[0] = v10;
          v30[1] = v10 * 0.80000001;
          v11 = v10 * 0.60000002;
          goto LABEL_116;
        case 0x75:
        case 0x7A:
          goto LABEL_59;
        case 0x76:
        case 0x77:
          *(float *)(o + 112) = (double)(-(long long)WorldTime % 1000) * 0.001;
          break;
        case 0x96:
          v12 = (double)(rand() % 4 + 3) * 0.1;
          goto LABEL_51;
        default:
          return;
      }
      break;
    case 1:
      switch ( *(WORD *)(o + 2) )
      {
        case 0x16:
        case 0x17:
        case 0x18:
          *(BYTE *)(Models + BMD_STRIDE * *(short *)(o + 2) + 136 + BMD_FIELD_SHIFT) = 1;
          *(float *)(o + 112) = (double)((long long)WorldTime % 1000) * -0.001;
          break;
        case 0x27:
        case 0x28:
        case 0x33:
          goto LABEL_132;
        case 0x29:
          EmitSceneFlames((char*)o, SceneFlames[8]);
          break;
        case 0x2A:
          EmitSceneFlames((char*)o, SceneFlames[9]);
          break;
        case 0x34:
          if ( rand() % 3 )
          {
            goto LABEL_132;
          }
          CreateEffect(
            215,
            (float *)(o + 16),
            (float *)(o + 28),
            (float *)(o + 232),
            0,
            0,
            (float *)-1,
            0,
            0);
          *(DWORD *)(o + 88) = -2;
          break;
        default:
          return;
      }
      break;
    case 2:
      v13 = *(WORD *)(o + 2);
      switch ( v13 )
      {
        case 20:
        case 65:
        case 86:
        case 88:
          if ( !EditFlag )
          {
            v14 = *(float *)(Hero + 20) - *(float *)(o + 56);
            v15 = *(float *)(Hero + 16) - *(float *)(o + 52);
            v16 = sqrt(v14 * v14 + v15 * v15);
            ob = v16;
            if ( v16 >= 200.0 )
            {
              *(float *)(o + 36) = TurnAngle2(*(float *)(o + 36), *(float *)(o + 48), 10.0);
              *v7 = (*(float *)(o + 52) - *v7) * 0.2 + *v7;
              *(float *)(o + 20) = (*(float *)(o + 56) - *(float *)(o + 20)) * 0.2
                                          + *(float *)(o + 20);
            }
            else if ( v13 == 86 )
            {
              if ( *(DWORD *)(o + 36) == 1119092736 )
              {
                *(float *)(o + 20) = 200.0 - ob + 200.0 - ob + *(float *)(o + 56);
              }
              if ( *(DWORD *)(o + 36) == 1132920832 )
              {
                *(float *)(o + 20) = *(float *)(o + 56) - (200.0 - ob + 200.0 - ob);
              }
              if ( *(float *)(o + 36) == 0.0 )
              {
                *v7 = 200.0 - ob + 200.0 - ob + *(float *)(o + 52);
              }
              if ( *(DWORD *)(o + 36) == 1127481344 )
              {
                *v7 = *(float *)(o + 52) - (200.0 - ob + 200.0 - ob);
              }
              PlayBuffer(18, 0, 0);
            }
            else
            {
              if ( *(DWORD *)(o + 48) == 1119092736 )
              {
                *(float *)(o + 36) = 30.0 - (200.0 - ob) * 0.5;
              }
              if ( *(DWORD *)(o + 48) == 1132920832 )
              {
                *(float *)(o + 36) = (200.0 - ob) * 0.5 + 330.0;
              }
              if ( *(float *)(o + 48) == 0.0 )
              {
                *(float *)(o + 36) = 300.0 - (200.0 - ob) * 0.5;
              }
              if ( *(DWORD *)(o + 48) == 1127481344 )
              {
                *(float *)(o + 36) = (200.0 - ob) * 0.5 + 240.0;
              }
              PlayBuffer(17, 0, 0);
            }
          }
          break;
        case 30:
        case 66:
          EmitSceneFlames((char*)o, SceneFlames[10]);
          break;
        case 78:
LABEL_59:
          *(float *)(o + 104) = (double)(rand() % 4 + 4) * 0.1;
          break;
        default:
          return;
      }
      break;
    case 3:
      v17 = *(short *)(o + 2);
      switch ( *(WORD *)(o + 2) )
      {
        case 0x12:
          *(float *)(o + 112) = (double)((long long)WorldTime % 1000) * 0.001;
          break;
        case 0x27:
          goto LABEL_92;
        case 0x29:
          *(DWORD *)(o + 100) = 0;
          *(float *)(o + 112) = (double)((long long)WorldTime % 2000) * 0.00050000002;
          break;
        case 0x2A:
          *(BYTE *)(Models + BMD_STRIDE * v17 + 136 + BMD_FIELD_SHIFT) = 0;
          *(float *)(o + 108) = (double)((long long)WorldTime % 500) * -0.0020000001;
          break;
        case 0x2B:
          *(BYTE *)(Models + BMD_STRIDE * v17 + 136 + BMD_FIELD_SHIFT) = 0;
          *(float *)(o + 108) = (double)((long long)WorldTime % 500) * 0.0020000001;
          break;
        default:
          return;
      }
      break;
    case 4:
      switch ( *(WORD *)(o + 2) )
      {
        case 3:
        case 4:
          *(float *)(o + 108) = (double)(-(long long)WorldTime % 1000) * 0.001;
          break;
        case 0x12:
        case 0x17:
LABEL_92:
          *(DWORD *)(o + 100) = 1;
          break;
        case 0x13:
        case 0x14:
          *(DWORD *)(o + 100) = 4;
          *(float *)(o + 108) = (double)(-(long long)WorldTime % 1000) * 0.001;
          break;
        case 0x18:
          *(DWORD *)(o + 88) = -2;
          v19 = rand() & 0x8000003F;
          v18 = v19 == 0;
          if ( v19 < 0 )
          {
            v18 = (((BYTE)v19 - 1) | 0xFFFFFFC0) == -1;
          }
          if ( v18 )
          {
            CreateEffect(1200, v7, v6, (float *)(o + 232), 0, 0, (float *)-1, 0, 0);
          }
          break;
        case 0x19:
          goto LABEL_132;
        case 0x26:
        case 0x27:
          Effect_PhysicsTick(o);
          break;
        default:
          return;
      }
      break;
    case 5:
      if ( *(WORD *)(o + 2) == 2 )
      {
LABEL_111:
        *(DWORD *)(o + 100) = 0;
      }
      else if ( *(WORD *)(o + 2) == 3 )
      {
        *(DWORD *)(o + 100) = 0;
        *(float *)(o + 104) = (double)(rand() % 4 + 6) * 0.1;
      }
      break;
    case 6:
      v20 = *(short *)(o + 2);
      if ( v20 == 21 )
      {
        *(DWORD *)(o + 100) = 3;
        *(float *)(o + 112) = (double)(-(long long)WorldTime % 1000) * 0.001;
      }
      else if ( v20 == 38 )
      {
        *(DWORD *)(o + 88) = -2;
      }
      break;
    case 7:
      switch ( *(WORD *)(o + 2) )
      {
        case 0x16:
          v21 = *(float *)(o + 128) + 0.1;
          *(DWORD *)(o + 88) = -2;
          *(float *)(o + 128) = v21;
          if ( v21 > 10.0 )
          {
            *(DWORD *)(o + 128) = 0;
          }
          if ( *(float *)(o + 128) > 5.0 )
          {
            Particle_Spawn(1241, v7, v6, (float *)(o + 232), 0, 1.0, 0);
          }
          break;
        case 0x17:
          *(DWORD *)(o + 100) = 0;
          *(float *)(o + 104) = sin(WorldTime * 0.0020000001) * 0.30000001 + 0.5;
          break;
        case 0x20:
        case 0x22:
          *(DWORD *)(o + 100) = 1;
          *(float *)(o + 104) = (sin(WorldTime * 0.0040000002) + 1.0) * 0.5;
          break;
        case 0x26:
          goto LABEL_111;
        case 0x28:
          *(DWORD *)(o + 100) = 0;
          v22 = WorldTime * 0.0040000002;
          *(DWORD *)(o + 204) = 1028443341;
          *(float *)(o + 104) = sin(v22) * 0.30000001 + 0.5;
          break;
        default:
          return;
      }
      break;
    case 8:
      switch ( *(WORD *)(o + 2) )
      {
        case 2:
          *(DWORD *)(o + 100) = 0;
          *(float *)(o + 108) = (double)(-(long long)WorldTime % 1000) * 0.001;
          return;
        case 4:
          v23 = WorldTime * 0.0020000001;
          *(DWORD *)(o + 100) = 0;
          v11 = sin(v23) * 0.34999999 + 0.64999998;
          *(float *)(o + 104) = v11;
          *(float *)(o + 112) = (double)(-(long long)WorldTime % 10000) * 0.000099999997;
          v30[0] = v11;
          v30[1] = v11;
          goto LABEL_116;
        case 7:
          v24 = *(float *)(o + 36) * 100.0 + WorldTime;
          *(DWORD *)(o + 100) = 0;
          v12 = sin(v24 * 0.0020000001) * 0.34999999 + 0.64999998;
          *(float *)(o + 104) = v12;
LABEL_51:
          v30[0] = v12;
          v30[1] = v12 * 0.60000002;
          v11 = v12 * 0.2;
LABEL_116:
          v30[2] = v11;
          AddTerrainLight(*v7, *(float *)(o + 20), v30, 3, PrimaryTerrainLight[0]);
          return;
        case 0xB: case 0xD: case 0x49: case 0x4B: case 0x4F:
          *(float *)(o + 112) = (double)(-(long long)WorldTime % 10000) * 0.00019999999;
          return;
        case 0xC:
          *(float *)(o + 108) = (double)(-(long long)WorldTime % 50000) * 0.000049999999;
          *(float *)(o + 112) = (double)(-(long long)WorldTime % 50000) * 0.000049999999;
          return;
        case 0x3D:
          *(DWORD *)(o + 100) = 1;
          v25 = (double)(-(long long)WorldTime % 1000);
          goto LABEL_123;
        case 0x3F:
        case 0x40:
          goto LABEL_132;
        case 0x41:
        case 0x42:
          *(DWORD *)(o + 100) = 1;
          v25 = (double)(-(long long)WorldTime % 1000);
LABEL_123:
          *(float *)(o + 112) = v25 * 0.001;
          v26 = sin(WorldTime * 0.0020000001) * 0.34999999 + 0.64999998;
          v30[0] = v26;
          v30[1] = v26 * 0.60000002;
          v30[2] = v26 * 0.2;
          AddTerrainLight(*v7, *(float *)(o + 20), v30, 2, PrimaryTerrainLight[0]);
          break;
        case 0x48:
          *(DWORD *)(o + 100) = 0;
          *(float *)(o + 112) = (double)(-(long long)WorldTime % 10000) * 0.00019999999;
          break;
        case 0x52:
          *(DWORD *)(o + 100) = 0;
          *(DWORD *)(o + 232) = 1065353216;
          *(DWORD *)(o + 236) = 1065353216;
          *(DWORD *)(o + 240) = 1065353216;
          break;
        default:
          return;
      }
      break;
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
    case 16:
      v27 = *(short *)(o + 2);
      if ( v27 >= 9 && v27 <= 10 && *(WORD *)(o + 134) != 4 )
      {
LABEL_132:
        *(DWORD *)(o + 88) = -2;
      }
      break;
    default:
      return;
  }
}
#undef Models
#undef EditFlag

// Scene_OpenWorld.cpp


// IDA: OpenWorld (0x0050E5A0)
// Per IDA decompile (1500 bytes).
// Loads all terrain and tile textures for the current world map.
//
// World name = "World<N>" where N = World+1 (capped at 12 for dungeons 11-16).
// Loads Terrain.map, Terrain<N>.att, terrain.obj (or terrain<N>.obj for maps 2/3),
// TerrainHeight.bmp, TerrainLight.jpg, then 14 tile JPGs (slots 0x23-0x30) +
// 3 alpha-overlay TGAs (slots 0x32-0x34) + leaf01/02 + rain01/02 (always from
// World1) + rain03 (always from World10).
// Paths como IDA: "World%d", "Data/%s/Terrain%d", "Data/%s/terrain%d"; rain01/02
// usan "World1" y rain03 "World10" fijos.
void __cdecl OpenWorld(void) {
    BYTE  uVar1;
    CHAR  world_name[32];
    CHAR  local_40[64];

    DeleteObjects();             // DeleteObjects
    DeleteNpcs();             // DeleteNpcs
    DeleteMonsters();             // DeleteMonsters
    ClearItems();             // ClearItems
    ClearCharacters(HeroKey); // ClearCharacters(HeroKey)

    RenderFxSnapshots_Reset();
    // Limpiar TODOS los pools de char-select que sobreviven al world load (si no,
    // los tick-functions iteran slots con punteros basura).
    memset(SpritePoolBase, 0, sizeof(SpritePoolBase));   // particle pool (3000×0x70)
    memset(SkillEffectPool, 0, sizeof(SkillEffectPool));   // skill effect pool (200×0x70)
    memset(EffectPoolBase, 0, sizeof(EffectPoolBase));   // effect pool (124×0x1bc)
    memset(JointPoolBase, 0, sizeof(JointPoolBase));   // joint pool (200×0x9d8)
    memset(g_PlayerRenderPool, 0, sizeof(g_PlayerRenderPool)); // planos: 100×0x1bc
    memset(SparkEffectPool, 0, sizeof(SparkEffectPool));   // spark pool (100×0x70)
    memset(g_PointerPool, 0, sizeof(g_PointerPool)); // pointers: 100×0x70
    memset(FishObjectPool, 0, sizeof(FishObjectPool));   // boids + partículas ambientales (10×0x1bc)
    memset(ChatBubblePool, 0, sizeof(ChatBubblePool));   // tooltip pool (26×0x254)

    OpenWorldModels();             // OpenWorldModels

    int iVar2 = gMapManager.GetCurrentMap() + 1;
    if (gMapManager.GetCurrentMap() >= 11 && gMapManager.GetCurrentMap() <= 16) iVar2 = 12;

    crt_sprintf(world_name, "World%d", iVar2);

    // Desviación: los archivos reales del cliente son EncTerrain%d.{map,att,obj}
    // (versiones encriptadas), y los loaders de map/att/obj no tienen fallback de
    // extensión como el de texturas.
    crt_sprintf(local_40, "Data/%s/EncTerrain%d.map", world_name, iVar2);
    OpenTerrainMapping(local_40);     // OpenTerrainMapping

    // `EncTerrain%d.att` mide 131076 bytes (formato encriptado custom) y
    // `OpenTerrainAttribute` solo acepta 65539 (formato vanilla 0.97k): se prueba
    // primero el `Terrain%d.att` sin encriptar (el formato que espera IDA) y si no
    // existe, EncTerrain*.att.
    crt_sprintf(local_40, "Data/%s/Terrain%d.att", world_name, iVar2);
    if (OpenTerrainAttribute(local_40) == 0) {
        crt_sprintf(local_40, "Data/%s/EncTerrain%d.att", world_name, iVar2);
        OpenTerrainAttribute(local_40);     // OpenTerrainAttribute(FileName)
    }

    crt_sprintf(local_40, "Data/%s/EncTerrain%d.obj", world_name, iVar2);
    OpenObjectsEnc(local_40);     // OpenObjectsEnc

    uVar1 = g_tex_ext_mode;
    // Test viewer keeps mode 1 (Data/) so .OZB/.OZJ textures
    // resolve; mode 0 points at the non-existent Data2/ directory.
    if (InGameModeFlag != '\0' && TestSceneMode == 0) g_tex_ext_mode = 0;

    // Desviación: los archivos reales son OZ* (encriptados), no .bmp/.jpg/.tga, y
    // OpenPNG sólo cambia la extensión si g_tex_ext_mode != 0 (in-game vale 0): se
    // usan las extensiones reales.
    crt_sprintf(local_40, "%s/TerrainHeight.OZB", world_name); CreateTerrain(local_40);
    crt_sprintf(local_40, "%s/TerrainLight.OZJ",  world_name); OpenTerrainLight(local_40);

    // Tile textures (OZJ: slots 0x23-0x30; OZT alpha overlays: slots 0x32-0x34)
    crt_sprintf(local_40, "%s/TileGrass01.OZJ",  world_name); OpenPNG(local_40, 0x23, 0x2600, 0x2901, 0, '\x01');
    crt_sprintf(local_40, "%s/TileGrass01.OZT",  world_name); OpenPNG(local_40, 0x32, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileGrass02.OZT",  world_name); OpenPNG(local_40, 0x33, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileGrass03.OZT",  world_name); OpenPNG(local_40, 0x34, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileGrass02.OZJ",  world_name); OpenPNG(local_40, 0x24, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileGround01.OZJ", world_name); OpenPNG(local_40, 0x25, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileGround02.OZJ", world_name); OpenPNG(local_40, 0x26, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileGround03.OZJ", world_name); OpenPNG(local_40, 0x27, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileWater01.OZJ",  world_name); OpenPNG(local_40, 0x28, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileWood01.OZJ",   world_name); OpenPNG(local_40, 0x29, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileRock01.OZJ",   world_name); OpenPNG(local_40, 0x2a, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileRock02.OZJ",   world_name); OpenPNG(local_40, 0x2b, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileRock03.OZJ",   world_name); OpenPNG(local_40, 0x2c, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileRock04.OZJ",   world_name); OpenPNG(local_40, 0x2d, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileRock05.OZJ",   world_name); OpenPNG(local_40, 0x2e, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileRock06.OZJ",   world_name); OpenPNG(local_40, 0x2f, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/TileRock07.OZJ",   world_name); OpenPNG(local_40, 0x30, 0x2600, 0x2901, 0, '\0');
    crt_sprintf(local_40, "%s/leaf01.OZT",  world_name); OpenPNG(local_40, 100,  0x2600, 0x2900, 0, '\0');
    crt_sprintf(local_40, "%s/leaf01.OZJ",  world_name); OpenPNG(local_40, 100,  0x2600, 0x2900, 0, '\0');
    crt_sprintf(local_40, "%s/leaf02.OZJ",  world_name); OpenPNG(local_40, 0x65, 0x2600, 0x2900, 0, '\0');
    // rain01/02 always loaded from World1; rain03 always from World10 (per IDA).
    crt_sprintf(local_40, "World1/rain01.OZT"); OpenPNG(local_40, 0x66, 0x2600, 0x2900, 0, '\0');
    crt_sprintf(local_40, "World1/rain02.OZT"); OpenPNG(local_40, 0x67, 0x2600, 0x2900, 0, '\0');
    crt_sprintf(local_40, "World10/rain03.OZT"); OpenPNG(local_40, 0x68, 0x2600, 0x2900, 0, '\0');

    if (InGameModeFlag != '\0') g_tex_ext_mode = uVar1;
}

// IDA: OpenFont (0x0050F690)
// Resets font state, loads FontInput.tga (slot 0) and FontTest.tga (slot 1) as TGA,
// then builds the font DIB (FUN_0050f5f0) and renderer (FUN_0040f570).
void __cdecl OpenFont(void) {
    PathFinder_ResetContext();
    OpenPNG("Interface/FontInput.tga", 0, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface/FontTest.tga",  1, 0x2600, 0x2900, 0, '\x01');
    Font_CreateTextDib(((DWORD)(uintptr_t)gWindow.GetHdc()));
    Font_CreateRenderer(UiRenderTextObj, static_cast<int>(TextOutMode), ((DWORD)(uintptr_t)gWindow.GetHdc()));
}
// Scene resource load/unload routines are implemented in src/Scene_Resources.cpp.

// Scene_Resources.cpp
// Texture and model resource loading/unloading for login/account/char-select scenes.
//
// OpenLogoSceneData @ 0x0050fcf0 — Scene_LoadAccountResources
// OpenCharacterSceneData @ 0x0050ff50 — Scene_LoadCharSelectResources
// ReleaseLogoSceneData @ 0x0050ff10 — Scene_UnloadAccountResources
// IDA: ReleaseCharacterSceneData (0x005102C0)


namespace pc_m19_1 {
bool selectBackdropWide = false;
int selectBackdropTextures[256];
int selectBackdropTextureCount = 0;

const char* SelectBackdropPath()
{
  return gWindow.IsWide() ? "Data\\Logo\\Wide\\" : Dir_DataLogo;
}
}
using namespace pc_m19_1;

void Scene_RefreshCharSelectBackdrop()
{
  if (selectBackdropWide == gWindow.IsWide()) return;
  BMD* model = AsModel(ModelsBase) + 0xa4;
  // Mantener las texturas de ambas variantes durante esta escena. El modelo
  // comparte texturas con otras mallas y puede alternar repetidas veces.
  const int count = model->NumMeshs;
  const short* textures = model->IndexTexture;
  for (int i = 0; i < count; ++i) {
    const int id = textures[i];
    bool found = false;
    for (int j = 0; j < selectBackdropTextureCount; ++j)
      if (selectBackdropTextures[j] == id) { found = true; break; }
    if (!found && selectBackdropTextureCount < 256) {
      ++g_BitmapsRaw[id * TEXTURE_STRIDE + 0x30];
      selectBackdropTextures[selectBackdropTextureCount++] = id;
    }
  }
  // Las mallas residentes guardan punteros a la topología que se libera.
  MeshDraw::Release();
  BMD__Release(model);
  AccessModel(0xa4,SelectBackdropPath(),(const char*)&ModelBaseNameLogo,5);
  OpenTexture(0xa4,Dir_Logo,0x2601,'\x01');
  selectBackdropWide = gWindow.IsWide();
}


// OpenLogoSceneData — Scene_LoadAccountResources
// Loads textures and 3D models for the Account Creation / New Character screens.
// Textures: Logo_0Account_new.tga, On_Botton.jpg, etc. (slots 0xc–0x14).
// Models: ship.smd (0x3c), logo objects (0xa0–0xa3).
// Preloads model data and activates rendering for slots 0x2601.
// IDA: FUN_0050FCF0
void Scene_LoadAccountResources(void)
{
  int iVar1;
  int iVar2;

  OpenPNG(Img_LogoAccountNew,0xc,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_LogoOnButton,0xd,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_LogoOnButton2,0xe,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_LogoTextBox,0xf,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_LogoNewAccount01,0x10,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_LogoNewAccount02,0x11,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_LogoBox,0x12,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_ProgressBack,0x13,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_Progress,0x14,0x2600,0x2900,0,'\x01');
  if (g_tex_ext_mode == '\0') {
    OpenModel(0x3c,Dir_Data2Object1,Smd_Ship);
    OpenModel(0xa0,Dir_Data2Logo,(const char*)&SmdNameBackground);
    OpenModel(0xa1,Dir_Data2Logo,(const char*)&SmdNameBackground2);
    OpenModel(0xa2,Dir_Data2Logo,Smd_Mu);
    OpenModel(0xa3,Dir_Data2Logo,Smd_Sun);
  }
  AccessModel(0x3c,Dir_DataObject1,(const char*)&ModelBaseNameShip,1);
  iVar2 = 0xa0;
  do {
    AccessModel(iVar2,Dir_DataLogo,(const char*)&ModelBaseNameLogo,iVar2 + -0x9f);
    iVar1 = iVar2 + -0x9f;
    iVar2 = iVar2 + 1;
  } while (iVar1 < 4);
  SetMaxTextures(0x56a);
  OpenTexture(0x3c,Dir_Object1,0x2601,'\x01');
  iVar2 = 0;
  do {
    OpenTexture(iVar2 + 0xa0,Dir_Logo,0x2601,'\x01');
    iVar2 = iVar2 + 1;
  } while (iVar2 < 4);
  return;
}


// OpenCharacterSceneData — Scene_LoadCharSelectResources
// Loads textures and 3D models for the Character Selection screen.
// Textures: Logo_Interface01–04.tga, New_Character201.tga, etc. (slots 0xc–0x1d).
// Models: main.smd (0xa4), warrior/fairy/dark/etc. (0xaa–0xad).
// Also sets scale for character preview models (0xbc–0x2f0) from ModelsBase.
// IDA: FUN_0050FF50
void Scene_LoadCharSelectResources(void)
{
  int iVar1;
  intptr_t iVar2;

  OpenPNG(Img_LogoInterface01,0xc,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_LogoInterface02,0xd,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_LogoInterface03,0xe,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_LogoInterface04,0xf,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacter201,0x10,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacter202,0x11,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_Delete01,0x12,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_Delete02,0x13,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_Ok01,0x14,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_Ok02,0x15,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacter01,0x16,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacter02,0x17,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacterCancel,0x18,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacterOk,0x19,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacter001,0x1a,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacter002,0x1b,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacter003,0x1c,0x2600,0x2900,0,'\x01');
  OpenPNG(Img_NewCharacter004,0x1d,0x2600,0x2900,0,'\x01');
  if (g_tex_ext_mode == '\0') {
    OpenModel(0xa4,Dir_Data2Logo,Smd_Main);
    OpenModel(0xaa,Dir_Data2Logo,(const char*)&SmdNameWizardFace);
    OpenModel(0xab,Dir_Data2Logo,Smd_Warrior);
    OpenModel(0xac,Dir_Data2Logo,Smd_Fairy);
    OpenModel(0xad,Dir_Data2Logo,(const char*)&SmdNameSwordsmanFace);
  }
  // El diorama clásico termina en los bordes del encuadre 4:3. La variante
  // amplia agrega suelo y bosque lateral para el viewport real del mundo.
  AccessModel(0xa4,SelectBackdropPath(),(const char*)&ModelBaseNameLogo,5);
  selectBackdropWide = gWindow.IsWide();
  iVar2 = 0xaa;
  do {
    AccessModel(iVar2,Dir_DataLogo,(const char*)&ModelBaseNameFace,iVar2 + -0xa9);
    iVar1 = iVar2 + -0xa9;
    iVar2 = iVar2 + 1;
  } while (iVar1 < 4);
  SetMaxTextures(0x56a);
  OpenTexture(0xa4,Dir_Logo,0x2601,'\x01');
  iVar2 = 0;
  do {
    OpenTexture(iVar2 + 0xaa,Dir_Logo,0x2600,'\x01');
    iVar2 = iVar2 + 1;
  } while (iVar2 < 4);
  iVar2 = 0;
  do {
    iVar1 = iVar2 + 0xbc;
    ModelActionSpeed(AsModel(ModelsBase + BMD_STRIDE * (170 + iVar2 / 0xbc))->Actions, 0) = 0.3f;
    ModelActionSpeed(AsModel(ModelsBase + BMD_STRIDE * (170 + iVar2 / 0xbc))->Actions, 1) = 0.3f;
    iVar2 = iVar1;
  } while (iVar1 < 0x2f0);
  return;
}


// ReleaseLogoSceneData — Scene_UnloadAccountResources
// Frees texture slots 0xc–0x14 and 0x56a–0x5a9 used by the account scene,
// then calls DeleteObjects (clear model cache) and ClearCharacters(-1) (reset entities).
// IDA: FUN_0050FF10
void Scene_UnloadAccountResources(void)
{
  int iVar1;

  iVar1 = 0;
  do {
    UnloadImage(iVar1 + 0xc);
    iVar1 = iVar1 + 1;
  } while (iVar1 < 9);
  iVar1 = 0x56a;
  do {
    UnloadImage(iVar1);
    iVar1 = iVar1 + 1;
  } while (iVar1 < 0x5aa);
  DeleteObjects();
  ClearCharacters(-1);
  return;
}


// IDA: ReleaseCharacterSceneData (0x005102C0)
// Frees texture slots 0xc–0x1d and 0x56a–0x5a9 used by the char-select scene,
// clears model data for slots 0x7cd8–0x7fc8 (stride 0xbc),
// then calls DeleteObjects and ClearCharacters(-1).
// IDA: ReleaseCharacterSceneData (0x005102C0)
void ReleaseCharacterSceneData(void)
{
  int iVar1;

  for (int j = 0; j < selectBackdropTextureCount; ++j) UnloadImage(selectBackdropTextures[j]);
  selectBackdropTextureCount = 0;

  iVar1 = 0;
  do {
    UnloadImage(iVar1 + 0xc);
    iVar1 = iVar1 + 1;
  } while (iVar1 < 0x12);
  iVar1 = 0x56a;
  do {
    UnloadImage(iVar1);
    iVar1 = iVar1 + 1;
  } while (iVar1 < 0x5aa);
  DeleteObjects();
  for (int slot = 0xaa; slot < 0xae; ++slot)
    BMD__Release(AsModel(ModelsBase) + slot);
  ClearCharacters(-1);
  return;
}

// Scene_ServerSelect_Input.cpp — CServerSelWin_UpdateWhileActive @ 0x0051e7e0
// Server-select UI: mouse hit-test for group buttons + individual server entries.
//
// Called each frame during server select to handle mouse clicks.
// Server list: ServerListBuffer, stride 0x21e, 24 entries.
//   +0x00: server name (null-terminated)
//   +0x14: active flag (ServerEntryActiveFlag offset)
//   +0x15: group flag: 0=group1, 1=group2 (ServerEntryGroupFlag offset)
//
// Screen layout (X axis):
//   Group 1 button:  X = 0x96..0xdc  (150..220)
//   Group 2 button:  X = 0x177..0x1bd (375..445)
//   Server entries:  X = 0xe5..0x16c  (229..364), Y stacked by 0x14 per entry
//
// Mouse position: MouseX = cursor X, MouseY = cursor Y
// Click flag:     MouseLButtonPush — set by WndProc on left click, cleared here after handling
//
// On group button click:
//   Sends 4-byte packet [0xC1][0x04][0xF4][?] to select server group.
//   Saves selected group index to ServerSelectHi; resets ServerSelectLo = -1.
//   Calls PlayBuffer(0x19, 0, 0) (BGM_Play).
//
// On server entry click (if group already selected, ping < 100, no cooldown):
//   Saves channel = (port % 0x14 + 1) to ServerLocalSelect.
//   Sends 6-byte packet [0xC1][0x06][0xF4][?][portLo][portHi].
//   Sets connect timer: ConnectStartTick = GetTickCount().
//   Calls UIChatLogWindow_AddText twice to copy IP/port into connection context.
//   Sets cooldown: ServerClickCooldown = 0x32 frames.
//
// Packet buffer layout (stack, sent via send() with WOULDBLOCK fallback):
//   Group select (4 bytes):  { 0xC1, 0x04, 0xF4, subcode }
//   Server select (6 bytes): { 0xC1, 0x06, 0xF4, subcode, portLo, portHi }
//
// Related globals:
//   InGameUiState / _7c28 — UI flash/cooldown counters
//   ServerClickCooldown          — server click cooldown (decremented per frame)
//   LoginRetryCount          — reset to 0 on server select
//   SelectedServerCode          — updated with selected port


// ─────────────────────────────────────────────────────────────────────────────

// IDA: CServerSelWin::UpdateWhileActive (0x0051E7E0)
void CServerSelWin_UpdateWhileActive(void)
{
    // Re-enabled: la lista estática poblada en WinMain (entry "MuServer") hace
    // que el loop tenga algo que procesar. Sin populate el Pass 1 no encontraba
    // entries y el `do...while ((int)local_830 < 0x83a7adb);` podía divergir —
    // por eso el AUTO-SKIP original. Ahora que hay ≥1 entry, el loop termina
    // correctamente en 24 iteraciones.
    // ── Pass 1: classify servers into group1 / group2; compute button Y coords ─
    int iVar8  = 0;   // group1 count
    int iVar10 = 0;   // group2 count

    // IDA: for ( i = 0; i < 13550; i += 542 )  — 25 iterations (0x34ee / 0x21e).
    // `(&ServerEntryActiveFlag)[i]` sería DWORD* (scale 4); IDA usa byte arith:
    //   `*((_BYTE*)&ServerEntryActiveFlag + i)`.
    for (int iVar12 = 0; iVar12 < 0x34ee; iVar12 += 0x21e) {
        if (*((unsigned char*)&ServerEntryActiveFlag + iVar12) != '\0') {
            // Check if server name ends with '2' → group 2
            // IDA: unk_83A45D7 + i + strlen(&ServerList[i]) == 50   (50 = '2')
            const char *name = (const char*)ServerListBuffer + iVar12;
            int len = 0;
            while (name[len]) len++;
            if (len > 0 && name[len - 1] == '2') {
                *((unsigned char*)&ServerEntryGroupFlag + iVar12) = 1;
                iVar10++;
            } else {
                *((unsigned char*)&ServerEntryGroupFlag + iVar12) = 0;
                iVar8++;
            }
        }
    }

    // Y position base for each group column
    int iVar12 = iVar8 * -0x10 + 0x1bc;
    if (iVar12 > 0xdc) iVar12 = 0xdc;
    int iVar4 = ((iVar8 - iVar10) - 1) * 0x10 + iVar12;

    // Y base guardada ANTES de que Pass 2 mute iVar12/iVar4.
    // IDA: v38 = v3 (non-PVP base), v40 = v7 (PVP base) — usadas en Pass 3.
    const int iYNonPvpBase = iVar12;
    const int iYPvpBase    = iVar4;

    int local_834 = 0;
    const char *local_830 = &ServerEntryGroupFlag;
    int local_820 = iVar12;
    int local_824 = iVar4;

    // ── Pass 2: hit-test group buttons ───────────────────────────────────────
    do {
        if (local_830[-1] != '\0') {
            int iVar9, iVar3, iVar6;
            if (*local_830 == '\0') {
                // Group 1 entry
                iVar6 = 0x96;
                iVar9 = iVar12;
                iVar3 = iVar12 + 0x10;
                iVar12 = iVar3;
                local_820 = iVar3;
            } else {
                // Group 2 entry
                iVar6 = 0x177;
                iVar9 = iVar4;
                iVar3 = iVar4 + 0x10;
                iVar4 = iVar3;
                local_824 = iVar3;
            }

            // Check mouse in button rect and click pending
            if (iVar6 <= (int)MouseX && (int)MouseX < iVar6 + 0x46 &&
                iVar9 <= (int)MouseY && (int)MouseY < iVar3 &&
                MouseLButtonPush != '\0')
            {
                CErrorReport_Write(&ErrorReportCtx, "> Server group selected");
                MouseLButtonPush = '\0';

                // Build and send 4-byte group-select packet
                // IDA: buf[2]=-63(0xC1), buf[3]=4(len), v49=-12(0xF4), v50=2(subcode)
                // Ghidra malinterpretó v50 como 0xC1 (era 2). F4/02 = server list req.
                char pkt[4];
                pkt[0] = (char)0xC1;
                pkt[1] = 4;
                pkt[2] = (char)0xF4;
                pkt[3] = 2;            // subcode 2 (F4/02 = request server list)

                gNetwork.SendToConnectServer((const BYTE*)pkt, 4);

                ServerSelectHi = local_834;
                ServerSelectLo = -1;
                PlayBuffer(0x19, 0, 0);
                iVar12 = local_820;
                iVar4  = local_824;
            }
        }
        local_830 += 0x21e;
        local_834++;
    // IDA recorre 25 entradas de 0x21e bytes. La cota por contador conserva
    // ese recorrido sin depender de los bits de la dirección base.
    } while (local_834 < 0x34ee / 0x21e);

    // ── Pass 3: hit-test individual server entries in selected group ──────────
    if ((int)ServerSelectHi == -1) goto done;

    {
        int iVar10b = (int)ServerSelectHi * 0x21e;
        int iVar8b;

        // IDA Pass 3 uses v38 (non-PVP base) / v40 (PVP base), NOT the mutated
        // v4/v7. Mismatch de 16px hacía que ciertas zonas del hit-area no
        // coincidieran con el render.
        unsigned char numCh = *((unsigned char*)&ServerEntryActiveFlag + iVar10b);
        if (*((unsigned char*)&ServerEntryGroupFlag + iVar10b) == 0) {
            // Non-PVP server: cnt = posición en la lista non-PVP (antes de este)
            // Para single-entry, cnt=0. Scan strcmp omitido (solo relevante con >1 server).
            int cnt = 0;
            iVar8b = cnt * 0x10 + (int)numCh * -10 + 8 + iYNonPvpBase;
        } else {
            // PVP server
            int cnt = 0;
            iVar8b = cnt * 0x10 + (int)numCh * -10 + 8 + iYPvpBase;
        }

        int server_count = (int)numCh;   // reuse byte-correct numCh from above
        if (server_count == 0) goto done;

        // Max Y extent check
        int iVar12b = (0x18 - server_count) * 0x14;
        if (iVar12b <= iVar8b) iVar8b = iVar12b;

        ServerSelectLo = -1;
        int local_834b = 0;
        int local_830b = 0;   // byte offset into server port/flag arrays for this group

        do {
            // Check mouse in entry rect (X=0xe5..0x16c) and server not full (flag & 0x80 == 0)
            if (0xe5 <= (int)MouseX && (int)MouseX < 0x16c &&
                iVar8b <= (int)MouseY && (int)MouseY < iVar8b + 0x14)
            {
                // Byte arith: ServerChannelId es *(DWORD*) y ServerChannelLoad *(WORD*) lvalues →
                // `&DAT + i` / `(&DAT)[i]` escalarían el offset ×4/×2. Igual que en el render
                // (Scene_Login_ServerSelect), se castea a char*/unsigned char*.
                ServerLocalSelect = (unsigned int)
                    *(unsigned short *)((char*)&ServerChannelId + iVar10b + local_830b) % 0x14 + 1;
                ServerSelectLo = local_834b;

                bool full = ((*((unsigned char*)&ServerChannelLoad + iVar10b + local_830b)) & 0x80) == 0x80;
                bool ping_ok = ((*((unsigned char*)&ServerChannelLoad + iVar10b + local_830b)) & 0x7f) < 100;

                if (!full && MouseLButtonPush != '\0') {
                    MouseLButtonPush = '\0';
                    PlayBuffer(0x19, 0, 0);

                    if (ping_ok && ServerClickCooldown == 0) {
                        ServerLocalSelect = (unsigned int)
                            *(unsigned short *)((char*)&ServerChannelId + (int)ServerSelectHi * 0x21e + local_830b)
                            % 0x14 + 1;
                        CErrorReport_Write(&ErrorReportCtx, "> Server selected");

                        ServerClickCooldown = 0x32;
                        InGameUiState = InGameUiStateNext;
                        InGameUiStateNext = 0;
                        ConnectStartTick = Platform::GetTimer().Ticks();
                        LoginRetryCount = 0;

                        // Selected server's ServerCode (channel_id, +0x2c field).
                        unsigned short serverCode =
                            *(unsigned short *)((char*)&ServerChannelId + (int)ServerSelectHi * 0x21e + local_830b);
                        SelectedServerCode = (SelectedServerCode & 0xffff0000) | serverCode;

                        if (gNetwork.IsConnectServerMode()) {
                            // ── Flujo ConnectServer (fiel al binario original) ──
                            // Mandar F4/03 (server-info request) al ConnectServer.
                            // Responde F4/03 con IP:port del GameServer →
                            // Recv_Redirect (Net_Process.cpp) desconecta del CS,
                            // conecta al GameServer y arranca el login (JoinServer).
                            // IDA CServerSelWin: v43[2]=0xC1, v43[3]=6, v44=0xF4,
                            // v45=3, v46=LOWORD(ServerCode).
                            BYTE pkt6[6] = { 0xC1, 0x06, 0xF4, 0x03,
                                             (BYTE)(serverCode & 0xff),
                                             (BYTE)(serverCode >> 8) };
                            gNetwork.SendToConnectServer(pkt6, 6);
                        } else {
                            // ── Flujo directo (sin ConnectServer) ──────────────
                            // No hay ConnectServer: conectar directo al GameServer
                            // de ServerConfig.h. La transición a state 1 (Connecting)
                            // arranca el progress bar + espera JoinServer.
                            extern void CreateSocket(const char *server, unsigned int port);
                            CreateSocket(szServerIpAddress,
                                         (unsigned int)g_ServerPort);
                        }
                        LoginSubState = 1;   // state = Connecting

                        // IDA 0x0051E7E0 L315-316 (CServerSelWin): these are
                        // GlobalText[470]/[471], not the standalone buffers
                        // LegacyConnectStatusStr / MsgConnecting that Ghidra split.
                        UIChatLogWindow_AddText(ServerIpString, GlobalText[470], 1);
                        UIChatLogWindow_AddText((const char*)&ServerSelectLogLabel, GlobalText[471], 1);

                    } else if (ping_ok) {
                        // Already has cooldown — flash counters
                        if (InGameUiState == 0) InGameUiState = 0x18;
                        else                    InGameUiStateNext = 0x18;
                    }
                }
            }

            local_834b++;
            iVar8b    += 0x14;
            local_830b += 0x1a;   // stride in port/flag arrays
        } while (local_834b < server_count);
    }

done:
    // Decrement per-frame cooldown
    if (ServerClickCooldown > 0)
        ServerClickCooldown--;
}
