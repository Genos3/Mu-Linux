// Game.cpp — merged from Game_MainLoop.cpp, Game_CharSelectTick.cpp, Game_EnterWorldTick.cpp, Game_SceneUpdate.cpp, Timer.cpp, FrameLimiter.cpp, HeroVitals.cpp, MapManager.cpp, Movement.cpp, RenderDerivedState.cpp, RenderSnapshots.cpp, RenderInterpolation.cpp, RenderInterpolationMath.cpp, SimulationPreparation.cpp, CheckGate.cpp, Player_InputTick.cpp.

#include "stdafx.h"
#include "EntityName.h"
#include "Gfx.h"
#include "RenderProfile.h"
#include "TerrainDraw.h"
#include "Materials.h"
#include "UserSettings.h"
#include "MaterialVisuals.h"
#include "IFileSystem.h"
#include "ISocket.h"
#include "Text.h"
#include "ITimer.h"
#include "IInput.h"
#include "Reconnect.h"
#include "CharacterAttributeView.h"
#include "ServerCharacterStats.h"
#include "FrameLimiter.h"
#include "Input.h"
#include "Ping.h"
#include "EmoteSound.h"
#include "MapManager.h"
#include "Game_MainLoop.h"
#include "SimulationPreparation.h"
#include "RenderSnapshots.h"
#include "Game_SceneUpdate.h"
#include "Game_EnterWorldTick.h"
#include "Game_CharSelectTick.h"
#include "Scene_Login.h"
#include "Scene_CharSelect.h"
#include "Render.h"
#include "Net.h"
#include "MuEmu.h"
#include <stdlib.h>
#include "EmoteMenu.h"
#include "ChatListBox.h"
#include "NetText.h"
#include "TextCore.h"
#include <algorithm>
#include "PacketFrame.h"
#include "Network.h"
#include "HeroVitals.h"
#include "SoundManager.h"
#include <cctype>
#include <filesystem>
#include <vector>
#include "Movement.h"
#include "ResourceTables.h"
#include "RenderDerivedState.h"
#include "RenderFxSnapshots.h"
#include "ObjectRegistry.h"
#include "ItemDefines.h"
#include "FramePointerSet.h"
#include "Entity_Render_3D.h"
#include "EquipmentVisuals.h"
#include "ClothPresentation.h"
#include <cmath>
#include <cstdint>
#include "RenderInterpolation.h"
#include "RenderInterpolationMath.h"
#include <cstring>
#include "LooseWingVisuals.h"
#include "CharacterCloth.h"
#include "CharacterEffects.h"
#include "ObjectPose.h"
#include "ContentCatalog.h"
#include "Terrain_Render.h"
#include "Camera.h"
#include "WorldEffects.h"
#include "Particle_Render.h"
#include "Party.h"
#include "BufferedDraw.h"
#include "ObjectBounds.h"
#include "RightClickMove.h"
#include "structs.h"
#include "globals.h"
#include "functions.h"
#include "EmojiPicker.h"
#include "Camera3D.h"
#include "MiniMap.h"
#include "EventTimer.h"
#include "MoveList.h"
#include "PlatformHeaders.h"
#include <string.h>

// Game_MainLoop.cpp
// Game_MainLoop @ 0x00525D40
//
// Main frame loop for SceneFlag 2/4/5 (Login/CharSelect/InGame).
// Called every frame from Scene_Dispatch.
// Handles: 25fps frame limiter, game logic tick, render, audio, BGM state machine.
//
// Signature: void __cdecl Game_MainLoop(HDC param_1)
//
// Frame structure:
//   1. Net_Recv() poll
//   2. Pasos lógicos acumulados de 40 ms; conservan la recuperación tras demoras.
//   3. GL clear + scene render
//   4. SwapBuffers
//   5. Post-render 25fps limiter
//   6. BGM state machine
//   7. Window title updates
//
// Globals:
//   SceneFlag  — SceneFlag
//   World  — World
//   TimeRemain  — frame budget accumulator (adds actual frame ms each frame)
//   TestTime  — total frame counter
//   MoveSceneFrame  — anti-tamper tick counter
//   AppQuitFlag  — socket error flag (abort if set)
//   ScreenshotModeFlag  — screenshot mode toggle (Print Screen)
//   ConnectionCheckEnable  — connection check enable
//   DisconnectDialogShown  — disconnect dialog shown flag
//   WorldMapType  — world/map type
//   WeatherIntensityCurrent  — BGM track 1 enable flag
//   Hero  — local player entity pointer
//   ChatTime  — countdown counter A
//   MacroCooldown  — countdown counter B
//   WaterTextureNumber  — frame index mod 32

static void Game_TickAmbientAudio();
void Sprite_ClearStep();
void Chat_TickPresentation();
void HUD_TickGridPresentation();
void ItemNames_TickInput();
// (_rand ya está definido como `_rand() rand()` en stdafx.h)


// Freno de rendimiento, no es parte del port: ChkHeapPublic() llama a
// _CrtCheckMemory(), que recorre TODO el heap de debug, y abajo se invoca 16
// veces por frame. Es instrumentación nuestra para rastrear corrupción de heap
// (ver ChkHeapPublic en WinMain.cpp). Apagado por defecto; poner en 1 para
// reactivarlo.
#define ML_HEAP_CHECK 0
#if ML_HEAP_CHECK
#define CHK(tag) ChkHeapPublic(tag)
#else
#define CHK(tag) ((void)0)
#endif

void __cdecl Game_MainLoop(HDC param_1)
{
    char   titleBuf[64];
    char   nameBuf[256];
    char   tickBuf[100];
    int    renderFlag = 0;
    // DESVIACION: el presupuesto de 40 ms incluye SIM, preparación y draw;
    // comenzar sólo al dibujar sumaba ese trabajo a la espera y ralentizaba SIM.
    const CFrameLimiter::StartTime renderStart = gFrameLimiter.Start();
    TimeRemain += gFrameLimiter.Advance(renderStart);
    RenderProfile::Frame profile(SceneFlag==5,gMapManager.GetCurrentMap());
    if(RenderProfile::active)RenderProfile::Configuration(gWindow.GetRealWidth(),gWindow.GetHeight(),gUserSettings.GetFpsLimit(),gUserSettings.GetVSync(),gUserSettings.GetRenderDecoupled(),TerrainDraw::Requested(),TerrainDraw::Composition(),Materials::Enabled(),true);
    int    shiftHeld;

    CHK("ML/enter");

    // Diagnóstico: log de entrada, limitado por estado.
    {
        static int s_lastEnterState = -1;
        static DWORD s_lastEnterT = 0;
        DWORD now = Platform::GetTimer().Ticks();
        if (SceneFlag != s_lastEnterState || now - s_lastEnterT > 2000) {
            s_lastEnterState = SceneFlag;
            s_lastEnterT = now;
        }
    }

    // ── RECEIVE INCOMING PACKETS ─────────────────────────────────────────────
    Timer_UpdateFrameTiming();
    gWindow.UpdateTitle();
    CHK("ML/post_recv");

    // ── MULTI-TICK FRAME LIMITER LOOP (25fps / 40ms per tick) ────────────────
    // Runs once per accumulated 40ms budget. Processes game logic each tick.
    // DESVIACION: hasta cinco pasos por draw sin descartar deuda lógica;
    // incluso bajo recuperación se dibuja y se vuelve al despacho de eventos.
    { RenderProfile::Scope measured(RenderProfile::Pass::Simulation);
    int simulationSteps=0;
    while (TimeRemain > 0x27 && simulationSteps<5) {
        ++simulationSteps;
        // Start of SIM step: drop sprites left over from the previous step.
        // The renderer no longer consumes them, so they survive render-only frames.
        Sprite_ClearStep();
        // DESVIACION: capturas externas por paso, también al recuperar demoras.
        RenderSnapshots_BeginStep();

        // Anti-tamper: periodically re-randomize hash table when counter hits
        // a specific residue (0x39 mod 0x139). Not game logic.
        if (MoveSceneFrame % 0x139 == 0x39) {
            // Hash table rehash: reallocate with random offsets
            if (HashTableBaseAlloc != NULL)
                operator_delete((BYTE*)HashTableBaseAlloc);
            HashTableBaseAlloc = (BYTE*)operator_new(_rand() % 0xcc7 + 0x159);

            BYTE* old_bcc = (BYTE*)HashTableValues;
            BYTE* old_bd0 = (BYTE*)HashTableKeys;
            BYTE* old_be8 = (BYTE*)HashValuesAlloc;
            BYTE* old_bec = (BYTE*)HashKeysAlloc;

            HashValuesAlloc = (BYTE*)operator_new(HashTableCapacity * 4 + 0x100);
            HashKeysAlloc = (BYTE*)operator_new(HashTableCapacity * 4 + 0x100);

            unsigned rnd1 = (unsigned)(_rand() & 0x3f);
            unsigned rnd2 = (unsigned)(_rand() & 0x3f);
            HashTableValues = (uintptr_t)((BYTE*)HashValuesAlloc + rnd1 * 4);
            HashTableKeys = (uintptr_t)((BYTE*)HashKeysAlloc + rnd2 * 4);

            memset((void*)HashTableValues, 0, HashTableCapacity * 4);
            memset((void*)HashTableKeys, 0, HashTableCapacity * 4);

            HashTableResizeScatter = ((_rand() % 0xf0) / 2) * 2 + 0x6f;

            // Re-insert all existing entries into new table
            for (unsigned i = 0; i < (unsigned)HashTableCapacity; i++) {
                if (((DWORD*)old_bd0)[i] != 0) {
                    DWORD key = ((DWORD*)old_bd0)[i];
                    DWORD val = ((DWORD*)old_bcc)[i];
                    // HashTable_Insert equivalent
                    unsigned h = (**(unsigned(__cdecl**)(DWORD))(MAIN_HASH_CLASS + 3 * sizeof(void*)))(key);
                    while (((DWORD*)HashTableKeys)[h] != 0 && ((DWORD*)HashTableKeys)[h] != key)
                        h = (h + 1) % HashTableCapacity;
                    ((DWORD*)HashTableValues)[h] = val;
                    ((DWORD*)HashTableKeys)[h] = key;
                }
            }
            operator_delete(old_be8);
            operator_delete(old_bec);
        }

        Simulation_RestorePickingCamera();
        UI_InGameMenu();

        CHK("ML/pre_tick");
        // IDA: los previews emitían después del mundo. Sus joints de vida 0
        // deben atravesar MoveJoints antes de la próxima pasada; los sprites
        // pendientes sí llegan al próximo RenderSprites. Nunca emitir al final
        // de SIM: haría visibles en el mundo esos joints efímeros de UI.
        MaterialVisuals_TickWingPreviews();

        // Dispatch per-state game logic
        if (SceneFlag == 2) { Game_SceneUpdate();     CHK("ML/post_SceneUpdate"); }
        if (SceneFlag == 4) { Game_EnterWorldTick();  CHK("ML/post_EnterWorld"); }
        if (SceneFlag == 5) { Game_CharSelectTick();  CHK("ML/post_CharSelectTick"); }

        // IDA 0x52626B: cinco pasos de fisica por frame con fTime = 0.005
        // (0x3BA3D70A).  Ademas del recorrido de la lista (vacia en el 0.97k:
        // nadie registra objetos en g_PhysicsManager), cada paso mueve el
        // viento ClothWindKey que usa la tela (sub_4089B0).
        for (int i = 0; i < 5; i++) CPhysicsManager_Move(g_PhysicsManager, 0.005f);

        // Input update
        Chat_TickNoticeTimer();   CHK("ML/post_0047fcb0");
        Chat_TickMessageTimer();   CHK("ML/post_00480950");

        // DESVIACION: F12 alterna el contador FPS una vez por pulsación.
        if (PressKey(VK_F12)) ToggleFpsCounter();

        // Print Screen conserva su captura independiente.
        if (PressKey(0x2c) & 0xff)
            ScreenshotModeFlag ^= 1;

        // Decrement countdown counters
        if (ChatTime > 0) ChatTime--;
        EmoteSound_Update();   // sonidos de los emotes propios
        if (MacroCooldown > 0) MacroCooldown--;

        // Frame index mod 32
        WaterTextureNumber = (WaterTextureNumber + 1) & 0x1f;

        // Anti-tamper: track MoveSceneFrame ref-count, then increment
        {
            unsigned idx = HashTable_GetIndex(&MAIN_HASH_CLASS, &MoveSceneFrame);
            if (idx == 0xffffffff) {
                void* node = AntiTamper_HashNode(); *((BYTE*)node + 4) = 1;
                HashTable_Insert(&MAIN_HASH_CLASS, node, &MoveSceneFrame);
            }
        }
        MoveSceneFrame++;
        Simulation_PrepareStep();
        Chat_TickPresentation();
        MaterialVisuals_TickUi();
        HUD_TickGridPresentation();
        ItemNames_TickInput();
        Game_TickAmbientAudio();
        RenderSnapshots_EndStep();
        // IDA: Scene_Dispatch limpiaba Enter después del frame ligado a SIM.
        // DESVIACION: consumirlo una sola vez por paso, no por draw desacoplado.
        EnterKeyPressedFlag=0;

        // Consume 40ms of budget, count frame
        TimeRemain  -= 0x28;
        TestTime  += 1;
        crt_sprintf(tickBuf, (const char*)&TickFormatStub);
    }

    }
    // ── ABORT IF SOCKET ERROR ─────────────────────────────────────────────────
    if (AppQuitFlag != '\0') return;

    // ── PRE-RENDER SETUP ──────────────────────────────────────────────────────
    gReconnect.Tick();   // DESVIACION (DLL Reconnect.cpp, 0x00525995)
    Sound_Update3DPositions();
    {
        const auto st = Platform::GetTimer().LocalTime();
        // IDA 0x525D40 L308:
        //   sprintf(GrabFileName, "Screen(%02d_%02d-%02d_%02d)-%04d.png",
        //           st.wMonth, st.wDay, st.wHour, st.wMinute, GrabScreen);
        // GrabScreen (ScreenshotCounter) lo incrementa SaveScreen modulo 10000.
        //
        // DESVIACION DELIBERADA (pedido del usuario): el binario
        // guarda en la RAIZ del cliente -- GrabFileName no lleva ruta.  Para
        // no ensuciarla, las capturas van a "Screenshots/".  La carpeta se
        // crea una sola vez por sesion y, si no se puede crear, se cae a la
        // raiz, que es el comportamiento original.
        //
        // Se usa barra normal a proposito: fopen la acepta en Windows y es lo
        // que ya usa el resto del archivo (ver Monster_SaveSetBase mas abajo).
        //
        // SCREENSHOT_DIR_DEVIATION en 0 devuelve el comportamiento de IDA.
        #define SCREENSHOT_DIR_DEVIATION 1
        const char* shotDir = "";
#if SCREENSHOT_DIR_DEVIATION
        {
            static int s_dirReady = -1;   // -1 sin probar, 1 lista, 0 fallback
            if (s_dirReady < 0) {
                s_dirReady = Platform::GetFileSystem().EnsureDirectory("Screenshots") ? 1 : 0;
            }
            if (s_dirReady == 1) shotDir = "Screenshots/";
        }
#endif
        crt_sprintf((char*)&GrabFileName, "%sScreen(%02d_%02d-%02d_%02d)-%04d.png",
                    shotDir, (int)st.wMonth, (int)st.wDay, (int)st.wHour,
                    (int)st.wMinute, (int)ScreenshotCounter);
    }
    // IDA L309: sprintf(strText, GlobalText[459], GrabFileName).
    // GlobalText[459] es "%s: La captura fue guardada." -- lleva un %s con el
    // nombre del archivo. El port no pasaba el argumento, asi que el %s
    // consumia un valor cualquiera de la pila.
    crt_sprintf(nameBuf, (const char*)&LegacyCharNameFmt, (const char*)&GrabFileName);

    // Build window title: serverName + " " + charName
    {
        // ServerSelectHi es signed en el original (Game_SceneUpdate lo setea a -1
        // cuando "no server selected"). Tratarlo como unsigned haría si=0x1e y
        // leer OOB de ServerListBuffer[0x3600] → strlen de basura → overflow del
        // titleBuf[64] → /GS cookie fail al retornar Game_MainLoop.
        int idx = (int)ServerSelectHi;
        int si  = (idx < 0x1e) ? idx : 0x1e;
        if (si < 0) si = 0;
        const char* serverName = (const char*)&ServerListBuffer + si * 0x21e;
        const char* charName   = Hero ? EntityName::Get(Hero) : "";
        // Copia defensiva con tope: %s puede ser largo si Hero+0x1c1
        // apunta a bytes no-inicializados; wsprintfA no trunca.
        char srvTrim[32];  Platform::TextCopySecure(srvTrim, sizeof(srvTrim), serverName, 30); srvTrim[31] = 0;
        char chrTrim[32];  Platform::TextCopySecure(chrTrim, sizeof(chrTrim), charName,   30); chrTrim[31] = 0;
        Platform::TextFormat(titleBuf, " [%s / %s]", srvTrim, chrTrim);   // IDA L334
        // Append titleBuf to nameBuf
        int tlen = (int)strlen(titleBuf);
        int nlen = (int)strlen(nameBuf);
        if (nlen + tlen + 1 < (int)sizeof(nameBuf))
            memcpy(nameBuf + nlen, titleBuf, tlen + 1);
    }

    shiftHeld = 1;
    if ((Platform::GetInput().KeyState(VK_SHIFT) >> 8) != 0)
        shiftHeld = 1 - shiftHeld;

    if (ScreenshotModeFlag != '\0' && shiftHeld == 1)
        UIChatLogWindow_AddText((const char*)&ScreenshotLogLabelA, nameBuf, 1);

    // ── GL CLEAR ──────────────────────────────────────────────────────────────
    if (gMapManager.GetCurrentMap() == 10) {
        // Sub-state 10: teal clear color
        Gfx::ClearColor(*(float*)"\x00\x00\x40\x3c", // 0.047f
                     *(float*)"\x00\x00\xc8\x3d", // 0.098f
                     *(float*)"\x00\x00\x30\x3e", // 0.172f
                     1.0f);
    } else {
        // Original: clear color negro (la captura del binario real lo confirma).
        Gfx::ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    }
    GL_BeginViewport(0, 0, 0x280, 0x1e0);   // BeginOpengl(0,0,640,480) → push PROJECTION+MODELVIEW
    CHK("ML/post_viewport");
    { RenderProfile::Scope measured(RenderProfile::Pass::Scene);Gfx::Clear(Gfx::ClearColorBuffer | Gfx::ClearDepthBuffer); }  // GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT
    // IDA Game_MainLoop (0x525D40): BeginOpengl(0,0,640,480); glClear; EndOpengl();
    // EndOpengl balancea el BeginOpengl (pop MODELVIEW + PROJECTION).
    GL_EndOpenGL();   // EndOpengl → pop MODELVIEW + PROJECTION (balancea el BeginOpengl)
    CHK("ML/post_PopMatrix");

    // ── HARD GL STATE RESET (post-clear, pre-scene) ──────────────────────────
    // Sincroniza ESTADO REAL + CACHES que usan GL_SetBlendSrcOver/710/790/600 y
    // GL_BeginViewport. Los setter de escena hacen `if (cache==X) skip glEnable(...)`,
    // así que si el cache quedó desincronizado por cualquier frame previo la
    // UI se dibuja con state incorrecto (blend off → quads opacos sobre negro,
    // textura off → rectángulos negros, etc). Aquí forzamos ambos en sync.
    //
    // Defaults elegidos para coincidir con lo que GL_BeginViewport deja tras su
    // primer push (Scene_Login llama GL_BeginViewport como primera acción).
    Gfx::Disable(Gfx::Cap::Blend);       BlendModeCache = 0;    // blend OFF (setters lo activarán)
    Gfx::Enable(Gfx::Cap::CullFace);    CullFaceEnableCache = 1;
    Gfx::Enable(Gfx::Cap::Texture2D);   Texture2DEnableCache = 1;
    Gfx::Disable(Gfx::Cap::AlphaTest);  AlphaTestEnableCache = 0;
    Gfx::Enable(Gfx::Cap::DepthTest);   DepthTestEnableCache = 1;
    Gfx::DepthMask(true);      DepthMaskCache = 1;
    Gfx::Disable(Gfx::Cap::Fog);         /* FogEnable es "fog-is-on" flag global del scene */
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    // Invalidar cache de última textura ligada para forzar rebind
    BoundTextureSlotCache = 0xFFFFFFFFu;

    // NOTA: el workaround `glDisable(GL_CULL_FACE)` aquí era no-op: cada
    // Scene_* llama GL_BeginViewport después y ese re-habilita GL_CULL_FACE
    // (+ cache CullFaceEnableCache=1). Movido al inicio de cada scene render
    // (ver Scene_Login.cpp / Scene_CharSelect.cpp) donde sí surte efecto.
    // Los blend-setters 2D (GL_SetBlendSrcOver/710/790) ya llaman GL_DisableCullFace
    // (DisableCullFace) antes de dibujar sprites, pero la geometría 3D
    // de fondo (terrain/entidades) necesita el disable explícito hasta que
    // auditemos winding en los emitters.

    { RenderProfile::Scope measured(RenderProfile::Pass::Prepare);Simulation_BeginRender(); }
    renderFlag  = 0;

    { RenderProfile::Scope sceneMeasured(RenderProfile::Pass::Scene);
    // ── SCENE RENDER ──────────────────────────────────────────────────────────
    if (SceneFlag == 2) { renderFlag = (char)Scene_Login();      CHK("ML/post_Scene_Login"); }
    if (SceneFlag == 4) { renderFlag = (char)Scene_CharSelect(); CHK("ML/post_Scene_CharSelect"); }
    if (SceneFlag == 5) { renderFlag = (char)Game_RenderTick();  CHK("ML/post_RenderTick"); }

    // (renderFlag=1 forzado para state==2 removido: Scene_Login ya devuelve
    //  bool correctamente ahora que el init-loop no se repite por frame y el
    //  buffer de bones no desborda. Forzarlo causaba SwapBuffers prematuro.)

    CPhysicsManager_Render(g_PhysicsManager);   // IDA 0x5269C3: CPhysicsManager::Render
    }
    { RenderProfile::Scope measured(RenderProfile::Pass::Restore);Simulation_EndRender(); }

    if (ScreenshotModeFlag != '\0') {
        if (InGameModeFlag != '\0')
            Monster_SaveSetBase("Data2/MonsterSetBase2.txt");
        GL_CaptureScreenshot();
    }

    if (ScreenshotModeFlag != '\0' && shiftHeld == 0)
        UIChatLogWindow_AddText((const char*)&ScreenshotLogLabelB, nameBuf, 1);

    ScreenshotModeFlag = '\0';

    CHK("ML/pre_swap");
    // ── SWAP BUFFERS ──────────────────────────────────────────────────────────
    if (renderFlag & 0xff) {
        RenderProfile::Scope measured(RenderProfile::Pass::Swap);
        Gfx::Flush();
        gWindow.Present();
    }
    CHK("ML/post_swap");

    // ── LÍMITE DE PRESENTACIÓN DESPUÉS DEL RENDER ──────────────────────────────────────
    { RenderProfile::Scope measured(RenderProfile::Pass::Wait);gFrameLimiter.Wait(renderStart); }

    // ── CONNECTION CHECK (desactivado) ────────────────────────────────────────
    // En el original SocketClient es un Object* con un Type en +8; en nuestro port
    // es un buffer estático sin esa estructura, así que este chequeo leería basura.
    // La desconexión se detecta por el FD_CLOSE en WinMain, que setea
    // AppQuitFlag y ya bloquea Game_MainLoop al inicio.
    #if 0
    if (ConnectionCheckEnable != '\0' && SceneFlag == 5) {
        if (CWsctlc_GetSocket(reinterpret_cast<uintptr_t>(SocketClient)) == -1) {
            if (DisconnectDialogShown == 0) {
                DisconnectDialogShown = 1;
                CErrorReport_Write(&ErrorReportCtx, "> Connection closed...");
                CErrorReport_WriteCurrentTime(1); // IDA: FUN_004055A0
            }
            SetErrorMessage(0x71);
        }
    }
    #endif

    // ── LIVECLIENT KEEPALIVE (opcode 0x0E) ────────────────────────────────────
    // El server MuEmu (CGLiveClientRecv) espera C3/0E cada ~1-3 s después de
    // OBJECT_LOGGED; si no llega, manda F1/02 sub=0 (Exit). Se envía también desde
    // char-select y durante la carga del mapa, porque el server cierra el socket
    // si el cliente queda en silencio en esa transición.
    //
    // DESVIACION MuEmu: Protocol.h::PMSG_LIVE_CLIENT_RECV, 12 bytes con padding.
    // HackPacketCheck exige C3; gNetwork recibe el C1 lógico y lo cifra.
    #if 1
    if (Platform::GetSocket().IsOpen(SocketClientSocket) &&
        (SceneFlag == 4 || SceneFlag == 5 || gMapManager.GetCurrentMap() == 7)) {
        static DWORD s_lastLive = 0;
        DWORD now = Platform::GetTimer().Ticks();
        if (now - s_lastLive >= 1000) {
            s_lastLive = now;
            Proto::PMSG_LIVE_CLIENT_RECV pkt{};
            pkt.header = { 0xC1, sizeof(pkt), 0x0E };
            pkt.TickCount = now;
            // F3/E1 ya trae la velocidad del server: no descontar bebida dos veces.
            if (!gServerCharacterStats.GetSpeeds(pkt.PhysiSpeed, pkt.MagicSpeed) && CharacterAttribute) {
                const CharacterAttributeView attributes((void*)(uintptr_t)CharacterAttribute);
                const WORD physical = attributes.PhysicalSpeed();
                const WORD magic = attributes.MagicSpeed();
                // Respaldo local como CGLiveClientSend del DLL, sin underflow.
                const WORD drink = (attributes.Effects() & 9) ? 20 : 0;
                pkt.PhysiSpeed = physical >= drink ? physical - drink : 0;
                pkt.MagicSpeed = magic >= drink ? magic - drink : 0;
            }
            gPing.RecordSend(pkt.TickCount);
            gNetwork.Send((const BYTE*)&pkt, sizeof(pkt));
        }
    }
    #endif

}

// DESVIACION: azar y decisiones de audio a 25 Hz, también sin dibujo.
static void Game_TickAmbientAudio()
{
    // DESVIACION: IDA 0x525D40 pide g_lpszMp3[1] (MuTheme) en el login, el
    // mismo tema que Lorencia. Acá el login pide su propio archivo,
    // Data\Music\MuTheme.mp3, como el DLL (Patchs.cpp parchea ese nombre en
    // 0x5616D0). El pack no lo trae, así que PlayMp3 no encuentra el archivo y
    // el login queda sin música, como en el 0.97k con la opción de música en su
    // default (apagada). Para tener música en el login alcanza con dejar un mp3
    // con ese nombre. MuTheme es el Lorencia.mp3 del pack (mismo MD5).
    if (SceneFlag == 2)
        Music_PlayTrack("Data\\Music\\MuTheme.mp3", 0);

    if (SceneFlag != 5) return;

    // ── Sonidos ambientales por mapa ───────────────────────────────────────
    switch (gMapManager.GetCurrentMap()) {
    case 0:  // Lorencia
        if (WorldMapType == 4) {
            Sound_StopBuffer(0); Sound_StopBuffer(1);
        } else {
            PlayBuffer(0, 0, 1);
            if (WeatherIntensityCurrent > 0)
                PlayBuffer(1, 0, 1);
        }
        break;
    case 1:  // Dungeon
        PlayBuffer(3, 0, 1);
        break;
    case 2:  // Devias
        if (WorldMapType == 3 || WorldMapType > 9)
            Sound_StopBuffer(0);
        else
            PlayBuffer(0, 0, 1);
        break;
    case 3:  // Noria
        PlayBuffer(0, 0, 1);
        if ((_rand() & 0x1ff) == 0)
            PlayBuffer(2, 0, 0);  // ambient rare
        break;
    case 4:
        PlayBuffer(5, 0, 1); break;
    case 7:
        PlayBuffer(6, 0, 1); break;
    case 8:
        PlayBuffer(7, 0, 1); break;
    case 10:
        PlayBuffer(0x14, 0, 1);
        if (_rand() % 100 != 0) _rand();
        break;
    }

    // Corta los ambientales de los otros mapas
    if (gMapManager.GetCurrentMap() != 0 && gMapManager.GetCurrentMap() != 2 && gMapManager.GetCurrentMap() != 3) Sound_StopBuffer(0);
    if (gMapManager.GetCurrentMap() != 0 && gMapManager.GetCurrentMap() != 9)                       Sound_StopBuffer(1);
    if (gMapManager.GetCurrentMap() != 1)                                             Sound_StopBuffer(3);
    if (gMapManager.GetCurrentMap() != 3)                                             Sound_StopBuffer(2);
    if (gMapManager.GetCurrentMap() != 4)                                             Sound_StopBuffer(5);
    if (gMapManager.GetCurrentMap() != 7)                                             Sound_StopBuffer(6);
    if (gMapManager.GetCurrentMap() != 8)                                             Sound_StopBuffer(7);
    if (gMapManager.GetCurrentMap() != 10)                                            Sound_StopBuffer(0x14);

    // Música de fondo del mapa (IDA 0x00526D0C..0x00527475): ver CMapManager.
    gMapManager.UpdateMusic();
}

// Game_CharSelectTick.cpp
// Game_CharSelectTick @ 0x00524E30
//
// In-game per-frame tick called once the character enters the world.
// Two phases:
//   1) First call (InitMainScene == 0): send 0xC1/0xF3 char-select packet, init subsystems.
//   2) Every call: wait for server ack (CurrentProtocolState == 0x3d → EnableMainRender=1),
//      then run the full per-frame update pipeline.
//
// Packet sent (first call, if InGameModeFlag == 0):
//   [0xC1][len][0xF3][charName(10B, zero-padded, XOR-enc)][slot_byte]
//
// Globals:
//   InitMainScene  — one-time init guard
//   EnableMainRender  — server ack flag (gates per-frame logic)
//   CurrentProtocolState  — server response: 0x3c=sent, 0x3d=confirmed
//   CameraTopViewEnabled  — special viewport mode flag
//   g_bUseChatListBox  — flag enabling anti-tamper block
//   World  — World
//   TradeOpened  — anti-tamper sequence counter
//   CharacterOpened/117 — anti-tamper flags
//   DAT_007eaa118..11c — anti-tamper bytes


extern "C" void Bisect_ChatMode(const char* tag);


void Game_CharSelectTick(void)
{
    EmoteMenu::ApplyPending();   // emote elegido en la lista del chat
    // ── ONE-TIME INIT ─────────────────────────────────────────────────────────
    if (InitMainScene == '\0') {
        CErrorReport_Write(&ErrorReportCtx, "> Character selected <%d> %s");
        InitMainScene = 1;

        // IDA 0x524E30 L80-219: el F3/03 (pedir entrar con el personaje) sale
        // ACA, antes del flush del chat y del clear del listbox. Asi la
        // respuesta (JoinMapServer + avisos de bienvenida) llega DESPUES del
        // clear y queda visible in-game.
        // Desviacion: IDA copia strlen(nombre) bytes sin padding; mandamos el
        // name[40] completo con relleno en cero (el server copia el campo
        // entero y sin padding leeria basura del buffer).
        if (InGameModeFlag == 0) {
            CurrentProtocolState = 0x3c;   // CurrentProtocolState = 60
            BYTE pkt[4 + NetText::CharacterNameSize] = { 0xC1, (BYTE)(4 + NetText::CharacterNameSize), 0xF3, 0x03 };
            NetText::ToServer(pkt + 4, NetText::CharacterNameSize, EntityName::Selected());
            gNetwork.SendC1(pkt, sizeof(pkt));
        }

        // Init in-game subsystems
        Monster_LoadStartupData();
        // IDA 0x525384: mov [CameraAngle+8], 0xC2340000 (= float -45.0).
        CameraAngle[2] = -45.0f;  // yaw = -45° (iso rotation around Z)
        ClearInput(1);
        InputEnable = 0;
        ImeModeFlag = 0;
        LegacyInputTextWidth = 0x100;
        // IDA: InputTextMax[0] = 42, [1] = 10. Desde 0.97.40 son caracteres:
        // el mensaje entra en 199 bytes y el nombre del susurro en 40.
        Input_SetLimit(0, (int)NetText::ChatMessageSize - 1, 0x2a);
        Input_SetLimit(1, (int)NetText::CharacterNameSize, (int)NetText::CharacterNameClusters);
        InputNumber = 2;

        // 120× widget draw
        for (int i = 0x78; i > 0; i--)
            UIChatLogWindow_AddText((const char*)&CharSelectLogLabel, (const char*)&CharSelectLogText, 0);

        ((BYTE*)&ScreenBannerText)[0] = 0;
        CharSelectClearScratch = 0;
        // ChatHistoryWidget = ChatListBox engine object.  Vtable slot at +0x28
        // (= slot 10) is ChatLB_clearList — a __fastcall method that
        // expects `this` in ECX.  The previous Ghidra-style stub dispatch
        // here was `__cdecl` with no args, which left ECX = garbage, and
        // the called clearList walked random "list" data → AV reading
        // 0x81EC8B55 (instruction bytes — i.e. node[1] pointed into
        // .text).  Use the proper fastcall dispatch.
        if (ChatHistoryWidget && ChatWidget_GetVTable(ChatHistoryWidget)) {
            DWORD* obj = (DWORD*)ChatHistoryWidget;
            void** vt  = ChatWidget_GetVTable(obj);
            typedef void (__fastcall *FnClear)(DWORD*);
            ((FnClear)vt[10])(obj);
            Object_ClearMembers(ChatHistoryWidget);
        }
        CErrorReport_Write(&ErrorReportCtx, "> Main Scene init success");
        CErrorReport_WriteCurrentTime(1); // IDA: FUN_004055A0
    }

    // ── WAIT FOR SERVER ACK ───────────────────────────────────────────────────
    // IDA 0x524E30 L281-287: EnableMainRender (EnableMainRender) se prende recien
    // cuando JoinMapServer deja CurrentProtocolState en 61. Mientras tanto no
    // corre el tick ni el render (Game_RenderTick tiene el mismo gate), asi que
    // queda en pantalla el ultimo frame de la carga.
    if (CurrentProtocolState == 0x3d) {
        EnableMainRender = 1;
    } else if (EnableMainRender == 0) {
        return;
    }

    // ── PER-FRAME UPDATE ──────────────────────────────────────────────────────
    Bisect_ChatMode("CST_pre_4f95e0");    // IDA 00524E30: EarthQuake * 0.2.  This is a fixed
    // per-frame decay, not g_DeltaTime; using the latter removes the visible
    // camera impulse generated by effects such as Hell Fire.
    EarthQuakeStrength *= 0.2f;

    Terrain_Water();  // world tick
    Bisect_ChatMode("CST_post_4f95e0");
    CheckInventoryPtr  = 0;
    HoveredSkillIndex  = 0xffffffff;
    MouseOnWindowFlag  = 0;

    // DESVIACION (DLL Antilag, 0x00525483): sin interfaz se saltea como en la vista cenital.
    if (CameraTopViewEnabled == '\0' && !gUserSettings.GetAntilag(ANTILAG_INTERFACE)) {
        // Standard viewport mode
        MouseOnWindowFlag = (MouseY > 0x1af) ? 1 : 0;
        ChatFocusIdB = 0;
        if (ChatHistoryWidget && ChatWidget_GetVTable(ChatHistoryWidget)) {
            // vtable[+0x14] = slot 5 = ChatLB_tick (__fastcall, takes this+arg).
            DWORD* obj = (DWORD*)ChatHistoryWidget;
            void** vt  = ChatWidget_GetVTable(obj);
            typedef int (__fastcall *FnTick)(DWORD*, int /*edx*/, int);
            ((FnTick)vt[5])(obj, 0, 0);
        }
        Bisect_ChatMode("CST_post_chatLB");        UpdateWindowsMouse();
        Bisect_ChatMode("CST_post_4ecb00");        Packet_ParseReceived((void*)(uintptr_t)g_csQuest);
        Bisect_ChatMode("CST_post_402fd0");        Chat_InputTick();
        Bisect_ChatMode("CST_post_4b14f0_ChatInputTick");
        // ── Reposición per-frame del ChatListBox ────────────────────────────
        //
        // Las 3 posiciones (verificadas en el binario en 0x5258D8: tres pares
        // de `push` que convergen en el mismo `call sub_40C690`) son:
        //     (186, 420)  sin paneles abiertos
        //     (  0, 420)  con inventario/character/trade/shop/etc. abiertos
        //     (-10,  81)  con el ChatListBox APAGADO → historial arriba-izquierda
        // La estructura es idéntica a CheckFunctionButtons (0x4C04A0).
        //
        // Las filas se posicionan SIEMPRE en `this[11]+10, this[12]-13*n-16`
        // (IDA sub_40D610), así que mover el widget es lo único que las mueve.
        if (g_bUseChatListBox == 1) {
            int y, x;
            if (InventoryOpened == '\0') {
                y = 0x1a4; x = 0xba;
            } else {
                if (CharacterOpened == '\0') {
                    // Anti-tamper: track TradeOpened ref-count
                    unsigned idx = HashTable_GetIndex(&MAIN_HASH_CLASS, &TradeOpened);
                    if (idx == 0xffffffff) {
                        void* node = AntiTamper_HashNode(); *((BYTE*)node+1)=1;
                        HashTable_Insert(&MAIN_HASH_CLASS, node, &TradeOpened);
                    }
                    // TradeOpened (11b) + Warehouse (119) + ChaosMix (11a) +
                    // EventWindow (11c); después ShopOpened (118).  Per IDA,
                    // el primer grupo NO incluye 118 — acá se leía 118 en lugar
                    // de 11b.  Si TODOS están cerrados, el chat va a (186,420).
                    if (TradeOpened == '\0' && WarehouseOpened == '\0' &&
                        ChaosMixOpened == '\0' && EventWindowOpened == '\0' &&
                        ((BYTE*)&ShopOpened)[0] == '\0')
                    {
                        y = 0x1a4; x = 0xba;
                    } else {
                        y = 0x1a4; x = 0;
                    }
                } else {
                    // CharacterOpened != 0 → LABEL_32 = (0, 420).
                    // Acá había (-10, 81), que es la posición del modo APAGADO.
                    y = 0x1a4; x = 0;
                }
            }
            if (ChatHistoryWidget) {
                Object_SetRectFields((void*)(uintptr_t)ChatHistoryWidget, x, y);
            }
        } else if (ChatHistoryWidget) {
            // ChatListBox apagado: historial como overlay arriba-izquierda.
            Object_SetRectFields((void*)(uintptr_t)ChatHistoryWidget, (int)0xfffffff6, 0x51);
        }
    }

    if (InGameUiState != 0)
        MouseOnWindowFlag = 1;

    if (CameraTopViewEnabled == '\0')
        MoveItems();
    Bisect_ChatMode("CST_post_503760");
    // Gate de MoveLeaves (hojas / lluvia / niebla). IDA 00524E30 L508-527:
    //
    //   if ( World ) {
    //       if ( World == 2 ) { if ( HeroTile == 3 || HeroTile >= 10 ) goto LABEL_108; }
    //       else if ( World != 3 && World != 7 && World != 9 && World != 10 ) goto LABEL_108;
    //   }
    //   else if ( HeroTile == 4 ) goto LABEL_108;
    //   MoveLeaves();
    //
    // O sea LABEL_108 es SALTEAR.
    bool doLeaves;
    if (gMapManager.GetCurrentMap() == 0)
        doLeaves = (WorldMapType != 4);
    else if (gMapManager.GetCurrentMap() == 2)
        doLeaves = !(WorldMapType == 3 || WorldMapType >= 10);
    else
        doLeaves = (gMapManager.GetCurrentMap() == 3 || gMapManager.GetCurrentMap() == 7 ||
                    gMapManager.GetCurrentMap() == 9 || gMapManager.GetCurrentMap() == 10);
    if (doLeaves) WeatherParticles_Update();
    Bisect_ChatMode("CST_post_skillFX");
    // Full world pipeline
    Weather_Update();           Bisect_ChatMode("CST_post_500e80");    AmbientParticles_Update(); Bisect_ChatMode("CST_post_502320");    Object_MoveUpdate();      Bisect_ChatMode("CST_post_ObjMove");    UI_TickHoverBubbles();           Bisect_ChatMode("CST_post_4821a0");    Player_ProcessInput();    Bisect_ChatMode("CST_post_PlayerInput");
    // Tick por entidad: MoveCharactersClient (MoveCharacterClient →
    // MoveMonsterClient, el path-walker de cada entidad).
    //   MoveMonsterClient — path tick: pathfind (+0x306/7 target ≠ cached) y
    //                  advance waypoint cuando arrived. NO se llama para el
    //                  hero (Player_InputTick maneja su propio path/motion).
    //   MoveCharacterVisual — copia entity.action y world pos al model. SÍ para
    //                  todos los entities (incl hero).
    //   CharacterAnimation — avanza entity[+0x108] (frame counter). Para todos.
    // El loop manual de abajo está desactivado (`false &&`).
    {
        intptr_t heroEnt = (intptr_t)Hero;
        intptr_t base = (intptr_t)CharactersClient;
        MoveCharactersClient();
        for (int s = 0; false && s < 400; ++s) {
            intptr_t e = base + s * CHARACTER_STRIDE;
            if (*(char*)e == '\0') continue;   // inactive
            if (e != heroEnt) {
                MoveMonsterClient(AsCharacter(e), AsObject(e));            // path tick (skip hero)
            }
            MoveCharacterVisual(e);                   // action → model (incl hero)
            CharacterAnimation(e, e);          // advance anim frame (incl hero)
        }
    }

    // IDA Game_CharSelectTick (00524E30 L531) llama MoveBugs(): hace fade-in del
    // alpha de las entidades "bug" y posiciona/anima las MONTURAS (Uniria bug=195 /
    // Dinorant bug=267) siguiendo al owner. Sin él la montura queda con alpha 0 y
    // Calc_RenderObject la cullea.
    extern void __stdcall MoveBugs(void);
    MoveBugs();

    // No llamar acá a RenderSprites (0x479730): dibuja el pool de sprites y les
    // limpia el flag. En IDA sólo lo llaman Game_RenderTick, Scene_Login y
    // Scene_CharSelect; el tick del mundo (0x524E30) no.
    DamageNumbers_Tick();
    Effect_TickFade();
    Effect_TickAll();
    Joint_TickAll();
    // IDA Game_CharSelectTick (00524E30 L539) llama MoveParticles() acá: decrementa
    // el lifetime de las partículas y las despawnea.
    extern void __stdcall MoveParticles(void);
    MoveParticles();   // MoveParticles (0x477090)
    // (Tambien habia un `Effect_UpdateAll()` = 0x479790 = CheckSprites; su unico
    //  caller en IDA es Game_RenderTick, que ya lo llama antes de RenderSprites.)
    Effect_TickFlare();

    // IDA: Game_CharSelectTick (0x00524E30): conserva las dos llamadas de diagnóstico.
    if (TerrainNoDrawFlag != '\0' && EditFlag == 0) {
        CWsctlc__LogPrintOn();
        CWsctlc__LogPrintOn();
    }

    Input_ProcessFunctionKeys();
}

// Game_EnterWorldTick.cpp
// Game_EnterWorldTick @ 0x00521D80
//
// Character-select scene tick. Called every frame while SceneFlag==4.
// Drives the character list display, selection, and world-entry sequence.
//
// Entry guard: if CurrentProtocolState < 0x33 → return (not ready yet).
//
// Sub-states (LoginSubState):
//   0x14  — show char list (no free slot)
//   0x15  — show char list (free slot available)
//   0x16  — slide out (char chosen) → transition
//   0x17  — camera slide (equip view) → left
//   0x18  — slide out → send char-select 0xC1/0xF3 packet
//   0x19  — slide in → enter world (SceneFlag = 3)
//   0x1a  — camera slide right
//   0x1b  — slide in to Y=0xd
//   0x1c  — slide out to transition / back to char list
//
// Globals:
//   CharSelectSceneInitialized (IDA: DAT_083a7c4b) — one-time init guard
//   InitSceneLoading   — clear before Loading transition
//   SelectedHero   — selected character slot (-1 = none)
//   SelectedCharConfirm   — selected char confirmation (-1 = pending)
//   AnimatedDialogY   — animated dialog Y (lerped each frame)
//   AnimatedCameraX   — animated camera X offset (lerped each frame)
//   CharSelPreviewEntity   — character state struct for slot 0
//   CharSelPageSlot   — character page/slot counter
//   CharacterMachinePtr   — character data pointer
//   CharacterAttributePtr   — character name buffer
//   GuildOpened..  — anti-tamper counters
//   CurrentProtocolState   — server response code
//     0x33 = char list received
//     0x34 = char-select request sent
//     0x35-0x37 = char create/delete responses
//     0x39 = delete confirm
//     0x3a = enter world confirm
//   EnterKeyPressedFlag   — "select" button confirm flag


extern "C" void DbgLogPublic(const char*);

// ── CLICK-FLAG WATCHDOG ─────────────────────────────────────────────────────
// MouseLButtonPush (MouseLButtonPush) only toma valores {0,1} en el código fuente
// (WndProc lo settea a 1 en LBUTTONDOWN, todos los handlers lo limpian a 0).
// El runtime mostraba clk=1133983066 (0x4397355A) cada frame en char-select →
// phantom slot-clicks → state oscilando 0x18↔0x17.  La causa es algún stomp
// (probablemente buffer overflow en un struct adyacente).  Esta macro loggea
// cuándo aparece el valor wild para bisectar el corrupter, y la función
// IsClickPushed() filtra valores != 1 para suprimir phantom clicks mientras
// tanto.
static void Clk_Watch(const char* label)
{
    DWORD v = MouseLButtonPush;
    if (v != 0 && v != 1) {
        static unsigned s_count = 0;
        if (s_count < 60) {
            s_count++;
            char dbg[160];
            Platform::TextFormat(dbg, "CLK-CORRUPT @ %s: 0x%08X (decimal %u)", label, v, v);
            DbgLogPublic(dbg);
        }
        MouseLButtonPush = 0;  // clamp — only WndProc-set value 1 is trusted
    }
}
#define CLK_WATCH(LABEL) Clk_Watch(LABEL)
// IsClickPushed() ahora vive en globals.h para que todo módulo lo use.


// Paquete ya enmarcado (chain-XOR aplicado): lo manda CNetwork.
static void Pkt_Send(const BYTE* pkt_in, int len)
{
    gNetwork.SendRaw((const char*)pkt_in, len);
}

// Send the character-enter-world packet:
// [0xC1][len][0xF3] + username(10B, XOR) + padding(zeros, XOR) + slot_byte(XOR)
//
// El buffer arranca en 0 y el XOR encadena con el byte ANTERIOR ya codificado
// (`pkt[i] ^= pkt[i-1] ^ key[i]`), que es como lo descifra el server (XorData,
// recorriendo hacia atrás). Mismo patrón que gNetwork.Send.
static void Send_CharSelectPacket(void)
{
    // C1 LL F3 03 + name[40] + slot (0.97.40).
    const int NAME = (int)NetText::CharacterNameSize;
    const int LEN  = 4 + NAME + 1;
    BYTE pkt[64];
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = 0xC1;
    pkt[1] = (BYTE)LEN;
    pkt[2] = 0xF3;
    pkt[3] = 0x03;

    NetText::ToServer(pkt + 4, NAME, (const char*)InputTextBuffers);

    // Char slot byte: CharSelPageSlot low nibble * 0x10 + high nibble
    pkt[4 + NAME] = (BYTE)((char)CharSelPageSlot * 0x10 + ((BYTE*)&CharSelPageSlot)[1]);

    // Forward chain XOR using PREVIOUS byte (matches server's reverse XorData).
    for (int i = 3; i < LEN; i++) {
        pkt[i] ^= pkt[i - 1] ^ CNetwork::XorKey[i & 0x1f];
    }

    // Pkt_Send aplica MuEmu byte-XOR + send (C1 path, no SerialModulus).
    Pkt_Send(pkt, LEN);
}

// Send the character-CREATE packet:
//   [0xC1][45][0xF3][0x01][name(40)][Class] — server PMSG_CHARACTER_CREATE_RECV.
// Class = page*16 (DB_CLASS_DW=0, DK=16, FE=32, MG=48) — la fórmula
// `page*0x10 + byte1` del IDA da ese valor.
static void Send_CharCreatePacket(void)
{
    const int NAME = (int)NetText::CharacterNameSize;
    const int LEN  = 4 + NAME + 1;
    BYTE pkt[64];
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = 0xC1;
    pkt[1] = (BYTE)LEN;
    pkt[2] = 0xF3;
    pkt[3] = 0x01;      // sub 0x01 = CREATE

    NetText::ToServer(pkt + 4, NAME, (const char*)InputTextBuffers);   // typed char name (InputText[0])

    // Class byte: page*0x10 + byte1 → 0/16/32/48 = DW/DK/FE/MG.
    pkt[4 + NAME] = (BYTE)((char)CharSelPageSlot * 0x10 + ((BYTE*)&CharSelPageSlot)[1]);

    for (int i = 3; i < LEN; i++) {
        pkt[i] ^= pkt[i - 1] ^ CNetwork::XorKey[i & 0x1f];
    }
    Pkt_Send(pkt, LEN);
}

void Game_EnterWorldTick(void)
{
    // ── ENTRY GUARD ───────────────────────────────────────────────────────────
    if (CurrentProtocolState < 0x33) return;

    // Count free entity slots (first 5 entries in entity array)
    bool hasFreeSlot = false;
    {
        char* e = (char*)CharactersClient;
        for (int i = 0; i < 5; i++, e += CHARACTER_STRIDE) {
            if (*e == '\0') { hasFreeSlot = true; break; }
        }
    }

    // ── ONE-TIME INIT ─────────────────────────────────────────────────────────
    if (CharSelectSceneInitialized == '\0') {
        CharSelectSceneInitialized = 1;

        // Limpia flags de click heredados de la escena anterior: un doble click en
        // login/server-select deja MouseDblClickFlag=1 y en char-select dispararía la
        // entrada al mundo sin elegir slot. También se limpia MouseLButtonPush.
        MouseDblClickFlag = 0;   // double-click flag
        MouseLButtonPush = 0;   // single-click flag
        Clk_Watch("scene-init");

        Scene_LoadCharSelectResources(); // OpenCharacterSceneData (IDA)
        Clk_Watch("after-OpenCharacterSceneData");

        // Spawn background object 0xA4 at origin
        float pos3[3] = {0,0,0}, rot3[3] = {0,0,0};
        CreateObject(0xa4, pos3, rot3, 1.0f);

        CreateCharacterPointer((unsigned char*)&CharSelPreviewEntity, 0xab, 0, 0, 0.0f);
        CharSelPageSlot = (CharSelPageSlot & 0xffffff00) | 1;
        CharSelPreviewF084  = 0;

        SelectedHero  = -1;
        SelectedCharConfirm  = -1;
        DeleteCharSlotIdx  = -1;
        MouseOnWindowFlag  = 0;
        LoginNextSubState  = 0;
        AnimatedDialogY  = -100;

        if (!hasFreeSlot) {
            LoginSubState = 0x14;  // no free slot: char list only
        } else {
            LoginSubState = 0x15;  // free slot: can create char
            PlayBuffer(0x1b, 0, 0);
        }

        ClearInventory();

        // Anti-tamper: register CharacterMachinePtr in hash table
        {
            unsigned idx = HashTable_GetIndex(&MAIN_HASH_CLASS, CharacterMachinePtr);
            if (idx == 0xffffffff) {
                void* node = AntiTamper_HashNode();
                *((BYTE*)node + 0x584) = 1;
                HashTable_Insert(&MAIN_HASH_CLASS, node, CharacterMachinePtr);
            }
        }

        // Clear char data buffers
        {
            char* p = (char*)CharacterAttributePtr;
            for (int i = 0x56; i <= 0x6a; i++) p[i] = '\0';
            int* q = (int*)((char*)CharacterMachinePtr + 0x87 * 4);
            for (int i = 7; i >= 0; i--, q += 0x11) *q = 0;
        }

        // Re-register new entry
        {
            unsigned idx = HashTable_GetIndex(&MAIN_HASH_CLASS, CharacterMachinePtr);
            if (idx == 0xffffffff) {
                void* node = AntiTamper_HashNode();
                *((BYTE*)node + 0x584) = 1;
                HashTable_Insert(&MAIN_HASH_CLASS, node, CharacterMachinePtr);
            }
        }

        // Clear anti-tamper counters
        GuildOpened = 0; PartyOpened = 0;
        CharacterOpened = 0; InventoryOpened = 0;
        ShopOpened = 0; WarehouseOpened = 0;
        TradeOpened = 0;
        GuildCreatorOpened = 0; g_iKeyPadEnable = 0;
        PinInputModeState = 0;

        GuildInputEnable = 0; ImeModeFlag = 0; GoldInputEnable = 0;
        InputEnable = 1;
        ClearInput(1);
        ActiveInputIndex = 0;
        LegacyInputTextWidth = 0x5a;
        InputNumber = 1;

        // 120× widget draw
        for (int i = 0x78; i > 0; i--)
            UIChatLogWindow_AddText((const char*)&EnterWorldLogLabel, (const char*)&EnterWorldLogText, 0);

        // Clear entity local player ptr if null
        if (Hero == 0) {
            GuardPageScratch_10 = 0; GuardPageScratch_14 = 0; GuardPageScratch_18 = 0;
            GuardPageScratch_1C = 0; GuardPageScratch_20 = 0; GuardPageScratch_24 = 0;
        }

        // Set camera to char-select world position (slot 5 of CameraWalk).
        // CameraWalk5PosX..0056167b son aliases DWORD& sobre el storage float de
        // CameraWalkTable[30..35]: se leen como float para no convertir int→float.
        LegacyCurrentCamAngle0  = *(float*)&CameraWalk5Pitch;
        LegacyCurrentCamAngle1  = *(float*)&CameraWalk5Yaw;
        LegacyCurrentCamAngle2  = *(float*)&CameraWalk5Roll;
        CameraWalkType = 0;
        CameraNumber = 5;
        CurrentCameraCount = 0;
        LegacyCurrentCamPos0  = CameraWalk5PosX;     // DWORD&=DWORD ok
        LegacyCurrentCamPos1  = CameraWalk5PosY;     // DWORD&=DWORD ok
        CurrentCameraPosZ = *(float*)&CameraWalk5PosZ;

        CErrorReport_Write(&ErrorReportCtx, "> Character scene init success");
    }

    // ── PER-FRAME UPDATES ─────────────────────────────────────────────────────
    // Recargar sólo el fondo cuando cambia el aspecto, antes de simularlo.
    Scene_RefreshCharSelectBackdrop();
    CLK_WATCH("frame-start");
    // Este es el tick de char-select (Game_MainLoop state 4 → esta fn, pese al
    // nombre "EnterWorldTick"). IDA 0x521D80 L401 llama MoveBugs() acá, primero:
    // fade-in del alpha de las entidades "bug" y posición/animación de las
    // MONTURAS (Uniria bug=195 / Dinorant bug=267).
    { extern void __stdcall MoveBugs(void); MoveBugs(); }
    CLK_WATCH("after-MoveBugs");
    Object_MoveUpdate();         CLK_WATCH("after-Object_MoveUpdate");
    // MoveParticles decrementa el lifetime de cada particle del pool SpritePoolBase.
    // MEJORA DEL DLL (no esta en IDA): el binario solo llama MoveParticles en
    // 0x005223EE; el DLL (Patchs.cpp MoveParticles_MoveCharacterScene) agrega
    // MoveEffects + MoveJoints para que el efecto de las alas se vea en
    // char-select.  Sin el tick de joints los de vida 0 no morian nunca aca.
    Effect_TickAll();            // MoveEffects (0x0046B790)
    Joint_TickAll();             // MoveJoints  (0x004736E0)
    MoveParticles();        CLK_WATCH("after-MoveParticles");
    MoveCharacterClient((float*)&CharSelPreviewEntity); CLK_WATCH("after-MoveCharacterClient");

    // ── Per-character animation tick ──────────────────────────────────────────
    // En el binario original MoveCharactersClient (0x00455010) itera todas las
    // entidades y por cada slot activo llama MoveCharacterClient (0x00454FC0) →
    //   TestFrustrum2D + MoveMonsterClient + MoveCharacter + MoveCharacterVisual
    // donde MoveCharacter (0x00449900, 2773 lines) llama CharacterAnimation
    // (0x00448600) que avanza entity[+0x108] vía sub_440AA0.
    //
    // En nuestro port MoveCharacter es un stub vacío y MoveCharacter está sin
    // portar (es enorme, 90% es lógica de combate/mov in-game irrelevante para
    // char-select). Pero los chars en char-select necesitan que su frame de
    // animación avance cada tick para que la idle se vea animada.
    //
    // Solución mínima: aquí, por slot 0..7, llamar MoveCharacterVisual (escribe
    // model.action desde entity[+0x105]) seguido de CharacterAnimation (avanza
    // el frame). Sin MoveCharacterVisual el modelo lee acción 0 y todos los
    // chars correrían la misma anim.
    {
        for (int s = 0; s < 8; ++s) {
            intptr_t e = (intptr_t)CharactersClient + s * CHARACTER_STRIDE;
            if (*(char*)e != '\0') {
                MoveCharacterVisual(e);            // MoveCharacterVisual: model.action ← entity.action
                CharacterAnimation(e, e);   // advance entity[+0x108] (anim frame)
            }
        }
    } CLK_WATCH("after-CharAnim");
    Login_CameraUpdate();        CLK_WATCH("after-Login_CameraUpdate");
    // MoveCamera @ 0x0051E4E0 — actualiza CameraPosition/CameraAngle desde
    // CurrentCameraPosition/CurrentCameraAngle (lerp hacia wp5 = char-select).
    // Sin esta llamada la cámara queda anclada donde la dejó el login (~0,-1100,500)
    // y char-select se ve sin pitch correcto, los 5 personajes fuera de cuadro.
    // En IDA Game_EnterWorldTick (00521D80) llama MoveCamera() después de MoveParticles().
    MoveCamera();           CLK_WATCH("after-MoveCamera");

    // Delete entity if server confirmed (0x39 = delete ack)
    if (CurrentProtocolState == 0x39) {
        ((char*)CharactersClient)[DeleteCharSlotIdx * CHARACTER_STRIDE] = '\0';
    }

    int mouseX = MouseX;

    // ── CHARACTER SELECTION (no char selected yet) ────────────────────────────
    if (SelectedCharConfirm == -1) {
        GL_ResetState();  // render char list
        CLK_WATCH("after-GL_ResetState");

        int dialogY = AnimatedDialogY;

        // Click arrow → select char (0x11d-0x164, Y in [dialogY+0x4b, dialogY+0x64])
        if (hasFreeSlot &&
            mouseX > 0x11d && mouseX < 0x164 &&
            MouseY >= dialogY + 0x4b &&
            MouseY < dialogY + 0x64 &&
            IsClickPushed())
        {
            MouseLButtonPush = '\0';
            InGameUiState = InGameUiStateNext;
            InGameUiStateNext = 0;

            // Find first free entity slot
            int slotFound = SelectedCharConfirm;
            char* e = (char*)CharactersClient;
            for (int i = 0; i < 5; i++, e += CHARACTER_STRIDE) {
                if (*e == '\0') { slotFound = i; break; }
                slotFound = SelectedCharConfirm;
            }
            SelectedCharConfirm = slotFound;
            PlayBuffer(0x19, 0, 0);
            LoginSubState = 0x16;
            LoginNextSubState = 0x1b;
            PlayBuffer(0x1b, 0, 0);
            ClearInput(1);
            InputEnable = 1;
            InputNumber = 1;
            Input_SetLimit(0, (int)NetText::CharacterNameSize, (int)NetText::CharacterNameClusters);
        }

        // Update free slot flag after possible change
        hasFreeSlot = (SelectedHero != -1);

        // Click equip/select button (AnimatedCameraX+0x80..0xc6, Y 0x93-0xa7)
        if (hasFreeSlot &&
            mouseX >= (int)AnimatedCameraX + 0x80 - gWindow.GetRightShift() &&
            mouseX < (int)AnimatedCameraX + 0xc6 - gWindow.GetRightShift() &&
            MouseY > 0x93 && MouseY < 0xa7 &&
            IsClickPushed())
        {
            MouseLButtonPush = '\0';
            ushort lvl = *(ushort*)(CharactersClient + SelectedHero * CHARACTER_STRIDE + EntityOffset(0x1be));
            BYTE   flags = ((BYTE*)CharactersClient)[SelectedHero * CHARACTER_STRIDE + EntityOffset(0x1c0)];

            if (lvl < 40) {
                // Level too low error
                if (flags & 0x12) {
                    if (InGameUiState == 0) InGameUiState = 0x19; else InGameUiStateNext = 0x19;
                } else {
                    if (InGameUiState == 0) InGameUiState = 0x72; else InGameUiStateNext = 0x72;
                    ClearInput(1);
                    InputEnable = 1; InputNumber = 1;
                    InputTextMax = PinUiHeightParam;
                    InputFieldFlags[0] = 1;
                }
            } else {
                if (InGameUiState == 0) InGameUiState = 0x84; else InGameUiStateNext = 0x84;
            }
            PlayBuffer(0x19, 0, 0);
        }

        // Las flechas de cambio de clase van en el bloque `else if (SelectedCharConfirm != -1)`
        // (create/name view): en IDA el input del create-panel (flechas de clase,
        // OK/Cancel, nombre) corre cuando `SelectedCharConfirm >= 0`, no en la lista.

        // El bloque "back/delete/Enter" va en el `else if (SelectedCharConfirm != -1)` más
        // abajo (rama name-input), como en IDA (00521D80), no en la rama lista.

        // Entity slot click detection (5 slots)
        {
            int slotY = dialogY + 0x32;
            bool confirmed = false;
            int  selSlot   = SelectedHero;
            int  pendingB  = InGameUiStateNext;

            for (int i = 0; i < 5; i++, slotY += 0x14) {
                if (i == SelectedCharacter) {
                    if (MouseDblClickFlag != '\0') {
                        MouseDblClickFlag = '\0';
                        InGameUiStateNext = 0;
                        confirmed = true;
                        selSlot   = i;
                        pendingB  = 0;
                        SelectedHero = i;
                        InGameUiState = pendingB;
                    } else if (IsClickPushed()) {
                        // ── DIAGNOSTIC: capture state at slot-click trigger ──
                        MouseLButtonPush = '\0';
                        InGameUiStateNext = 0;
                        SelectedHero = i;
                        InGameUiState = pendingB;
                        PlayBuffer(0x19, 0, 0);
                        if (LoginSubState != 0x17 && LoginSubState != 0x15)
                            PlayBuffer(0x1b, 0, 0);
                        LoginSubState = 0x18;
                        LoginNextSubState = 0x17;
                        selSlot = SelectedHero;
                        pendingB = InGameUiStateNext;
                    }
                }
                pendingB = InGameUiStateNext;
            }

            // IDA original (00521D80) gates the dword_83A7C14 = 25 path with:
            //   if (!v103) goto LABEL_117;     // v103 = (SelectedHero != -1)
            //   if (!ErrorMessage && EnterKeyPressedFlag) v40 = 1;
            //   if (selectButtonClicked) { ... fall through to flag check }
            //   else { LABEL_117: if (!v40) goto LABEL_124; }
            //   // flag check → state = 25

            bool selectClicked = false;
            if (SelectedHero != -1) {
                // v40 = 1 path (line 545 IDA): confirm flag from button trigger
                if (hasFreeSlot && !confirmed) {
                    if (InGameUiState == 0 && EnterKeyPressedFlag != '\0') {
                        EnterKeyPressedFlag = '\0';
                        InGameUiStateNext = 0;
                        confirmed = true;
                        InGameUiState = pendingB;
                        PlayBuffer(0x19, 0, 0);
                    }
                }

                // Boton OK / entrar al juego (IDA 0x521D80 L556):
                //   MouseX >= 441 - AnimatedCameraX && MouseX < 441 - AnimatedCameraX + 70
                //   && MouseY >= 148 && MouseY < 167
                if (mouseX >= 441 - (int)AnimatedCameraX + gWindow.GetRightShift() &&
                    mouseX < 441 - (int)AnimatedCameraX + gWindow.GetRightShift() + 70 &&
                    MouseY >= 148 && MouseY < 167 &&
                    IsClickPushed())
                {
                    MouseLButtonPush = '\0';
                    InGameUiStateNext = 0;
                    InGameUiState = pendingB;
                    PlayBuffer(0x19, 0, 0);
                    selectClicked = true;
                }
            }

            // Flag check ONLY si v103 (char válido) Y (selectClick OR v40):
            // corresponde a IDA `if (!v40) goto LABEL_124` y precondición
            // SelectedHero != -1.  Sin esto, cada frame disparaba state=0x19.
            if (SelectedHero != -1 && (selectClicked || confirmed)) {
                BYTE flags = ((BYTE*)CharactersClient)[SelectedHero * CHARACTER_STRIDE + EntityOffset(0x1c0)];
                // Precedence-fix: IDA `(flags & 1) == 0`, no `!flags & 1`.
                if ((flags & 1) == 0) {
                    LoginSubState = 0x19;
                    PlayBuffer(0x1b, 0, 0);
                } else {
                    if (InGameUiState == 0) InGameUiState = 0x85; else InGameUiStateNext = 0x85;
                }
            }
        }
    }
    // ── NAME-INPUT VIEW (slot reservado para nuevo char): b0 != -1 ────────────
    // IDA: `if (-1 < SelectedCharConfirm)`. Aquí Enter (EnterKeyPressedFlag) y los botones
    // back (mouseX 0xea..0x133) / OK (mouseX 0x14f..0x196) operan sobre el
    // diálogo de nombre del nuevo personaje.
    else if ((int)SelectedCharConfirm != -1) {
        int dialogY = AnimatedDialogY;

        // ── Class rotate arrows (create-panel) — IDA: corre con dword_5616B0 >= 0.
        // Fila superior (dialogY+196..215 = 0xc4..0xd7): flecha izq [0x16b,0x17f)=clase--,
        // flecha der [0x180,0x194)=clase++. Re-crea el preview char (tipo = clase+170).
        if (mouseX > 0x16a && mouseX < 0x17f &&
            MouseY >= dialogY + 0xc4 && MouseY < dialogY + 0xd7 &&
            IsClickPushed())
        {
            MouseLButtonPush = '\0';
            if ((char)CharSelPageSlot == '\0') {
                PlayBuffer(0x1a, 0, 0);
            } else {
                BYTE b = (BYTE)((char)CharSelPageSlot - 1);
                CharSelPageSlot = (CharSelPageSlot & 0xffffff00) | b;
                CreateCharacterPointer((unsigned char*)&CharSelPreviewEntity, b + 0xaa, 0, 0, 0.0f);
                CharSelPreviewF084 = 0;
                PlayBuffer(0x19, 0, 0);
            }
        }
        unsigned maxPage = 2;   // rotate limit: 3 si algún char >= lvl 220
        {
            char* e = (char*)CharactersClient;
            for (int i = 0; i < 5; i++, e += CHARACTER_STRIDE)
                if (*e != '\0' && *(ushort*)&((CHARACTER*)(uintptr_t)(e))->Level > 0xdb) { maxPage = 3; break; }
        }
        if (mouseX > 0x17f && mouseX < 0x194 &&
            MouseY >= dialogY + 0xc4 && MouseY < dialogY + 0xd7 &&
            IsClickPushed())
        {
            MouseLButtonPush = '\0';
            if ((CharSelPageSlot & 0xff) >= maxPage) {
                // Tope de rotacion: sonido de "bloqueado". Faltaba — IDA
                // Game_EnterWorldTick L635-638 tiene las dos ramas.
                PlayBuffer(0x1a, 0, 0);   // PlayBuffer(26)
            } else {
                BYTE b = (BYTE)((char)CharSelPageSlot + 1);
                CharSelPageSlot = (CharSelPageSlot & 0xffffff00) | b;
                CreateCharacterPointer((unsigned char*)&CharSelPreviewEntity, b + 0xaa, 0, 0, 0.0f);
                CharSelPreviewF084 = 0;
                PlayBuffer(0x19, 0, 0);
            }
        }

        bool backClick = (mouseX > 0xea && mouseX < 0x133 &&
                          MouseY >= dialogY + 0x15d &&
                          MouseY < dialogY + 0x172 &&
                          IsClickPushed());
        bool clearBtn = (EnterKeyPressedFlag != '\0');
        if (clearBtn) EnterKeyPressedFlag = '\0';

        // "Back" path — pure cancel back to slot list (IDA path A)
        if (backClick) {
            MouseLButtonPush = '\0';
            SelectedCharConfirm = -1;
            PlayBuffer(0x19, 0, 0);
            LoginSubState = 0x1c;
            LoginNextSubState = 0x15;
            PlayBuffer(0x1b, 0, 0);
        }
        else {
            // "OK button" hit-test (0x14f..0x196)
            bool okClick = (mouseX >= 0x14f && mouseX <= 0x196 &&
                            MouseY >= dialogY + 0x15d &&
                            MouseY < dialogY + 0x172 &&
                            IsClickPushed());
            if (okClick || clearBtn) {
                if (okClick) MouseLButtonPush = '\0';
                SelectedCharConfirm = -1;
                PlayBuffer(0x19, 0, 0);
                LoginSubState = 0x1c;
                LoginNextSubState = 0x15;
                PlayBuffer(0x1b, 0, 0);

                // Validate username length
                int ulen = (int)strlen((char*)InputTextBuffers);
                if (ulen < 4) {
                    if (InGameUiState == 0) InGameUiState = 0x7a; else InGameUiStateNext = 0x7a;
                } else {
                    if (Chat_ValidateInputCommand() == '\0' && !CheckSpecialText((const BYTE*)InputTextBuffers)) { // IDA: FUN_00406B30
                        LoginNextSubState = 0x1c;
                        InGameUiState = InGameUiStateNext;
                        InGameUiStateNext = 0;
                        CurrentProtocolState = 0x34;
                        Send_CharCreatePacket();   // F3/01 crear (no F3/03 select)
                    } else {
                        if (InGameUiState == 0) InGameUiState = 0x73; else InGameUiStateNext = 0x73;
                    }
                }
            }
        }
    }

    // ── DIAGNOSTIC: log substate transitions (only when state changes) ───────
    {
        static int s_lastSubState = -1;
        static int s_lastDialogY  = -999999;
        static int s_lastCamX     = -999999;
        if ((int)LoginSubState != s_lastSubState) {
            s_lastSubState = (int)LoginSubState;
        }
        // Also log dialog Y / camera X every ~32 frames if state is steady so we
        // can see if positions are bouncing without a state change.
        static int s_frameCtr = 0;
        if ((++s_frameCtr & 0x1f) == 0) {
            if ((int)AnimatedDialogY != s_lastDialogY || (int)AnimatedCameraX != s_lastCamX) {
                s_lastDialogY = (int)AnimatedDialogY;
                s_lastCamX    = (int)AnimatedCameraX;
            }
        }
    }

    // ── ANIMATION STATE MACHINE ───────────────────────────────────────────────
    switch (LoginSubState) {
    case 0x15:  // Ease dialog Y to 6
        AnimatedDialogY += (6 - AnimatedDialogY) / 3;
        break;

    case 0x16:  // Slide dialog off screen (down)
        AnimatedDialogY -= (AnimatedDialogY + 0x102) / 2;
        if (AnimatedDialogY < -0xff) {
            LoginSubState = LoginNextSubState;
            PlayBuffer(0x1b, 0, 0);
        }
        break;

    case 0x17:  // Camera slide left
    case 0x1a:  // Camera slide right
        {
            int d = (int)((unsigned long long)((long long)AnimatedCameraX * 0x55555555LL) >> 32) - AnimatedCameraX;
            AnimatedCameraX += (d >> 1) - (d >> 31);
        }
        break;

    case 0x18:  // Slide panel off, send char-select
        AnimatedCameraX -= (AnimatedCameraX + 0xca) / 2;
        if (AnimatedCameraX < -199) {
            LoginSubState = LoginNextSubState;
            PlayBuffer(0x1b, 0, 0);
            if (CurrentProtocolState == 0x3a) {
                int code = CurrentProtocolState;
                if (InGameUiState == 0) { InGameUiState = 0x3a; CurrentProtocolState = 0x33; }
                else                   { InGameUiStateNext = 0x3a; CurrentProtocolState = 0x33; }
            }
        }
        break;

    case 0x19:  // Slide off; on reach: copiar datos del personaje y pasar a Loading
        AnimatedCameraX -= (AnimatedCameraX + 0xca) / 2;
        if (AnimatedCameraX < -200) {
            int code = CurrentProtocolState;
            bool validCode = (code == 0x33 || code == 0x35 || code == 0x36 ||
                              code == 0x37 || code == 0x39 || code == 0x3a);
            if (validCode) {
                // Build and send world-enter packet with username + anti-tamper data
                {
                    // Copy char name from selected slot
                    // 0.97.40: CharacterMachine guarda 10 bytes; el nombre completo
                    // queda en EntityName::Selected().
                    const char* charName = EntityName::Get((const void*)(uintptr_t)(CharactersClient + SelectedHero * CHARACTER_STRIDE));
                    EntityName::SetSelected(charName);
                    TextEngine::CopyTruncated((char*)CharacterAttributePtr, 11, charName);
                    *(ushort*)((char*)CharacterAttributePtr + 0xe) = *(ushort*)(CharactersClient + SelectedHero * CHARACTER_STRIDE + EntityOffset(0x1be));
                    ((char*)CharacterAttributePtr)[0xb] = ((char*)CharactersClient)[SelectedHero * CHARACTER_STRIDE + EntityOffset(0x1bc)];
                    ((char*)CharacterAttributePtr)[0xc] = ((char*)CharactersClient)[SelectedHero * CHARACTER_STRIDE + EntityOffset(0x1bd)];
                }
                // El F3/03 NO sale de aca: IDA 0x521D80 case 25 solo copia los
                // datos del personaje y pasa a Loading. Lo manda el init de
                // Game_CharSelectTick (IDA 0x524E30 L80-219).

                // Handle specific response codes
                if (code == 0x36 || code == 0x37) {
                    int r = code;
                    if (InGameUiState == 0) { InGameUiState = r; }
                    else { InGameUiStateNext = r; }
                }

                // ── WORLD ENTRY: copy char data → transition to Loading ──────
                // Va DENTRO de case 25, tras el Pkt_Send y el check de validCode (IDA
                // 0x00521D80:1150); fuera del switch correría cada frame.
                {
                    const char* charName = EntityName::Get((const void*)(uintptr_t)(CharactersClient + SelectedHero * CHARACTER_STRIDE));
                    char* charData = (char*)CharacterAttributePtr;
                    EntityName::SetSelected(charName);
                    TextEngine::CopyTruncated(charData, 11, charName);
                    *(ushort*)(charData + 0xe) = *(ushort*)(CharactersClient + SelectedHero * CHARACTER_STRIDE + EntityOffset(0x1be));
                    charData[0xb] = ((char*)CharactersClient)[SelectedHero * CHARACTER_STRIDE + EntityOffset(0x1bc)];
                    charData[0xc] = ((char*)CharactersClient)[SelectedHero * CHARACTER_STRIDE + EntityOffset(0x1bd)];
                }

                SceneFlag  = 3;  // SceneFlag = Loading
                InitSceneLoading  = 0;  // reset Scene_Loading init guard
                ReleaseCharacterSceneData(); // IDA: ReleaseCharacterSceneData (0x005102C0) — world loading kickoff
                Sound_StopBuffer(5);
            }
        }
        break;

    case 0x1b:  // Ease dialog to Y=0xd
        AnimatedDialogY += (0xd - AnimatedDialogY) / 3;
        break;

    case 0x1c:  // Slide off; transition to char list or create
        AnimatedDialogY -= (AnimatedDialogY + 0x192) / 2;
        if (AnimatedDialogY < -399) {
            int code = CurrentProtocolState;
            if (code == 0x35 || code == 0x36 || code == 0x37) {
                // Check if any slot is free
                bool anyFree = false;
                char* e = (char*)CharactersClient;
                for (int i = 0; i < 5; i++, e += CHARACTER_STRIDE)
                    if (*e == '\0') { anyFree = true; break; }

                if (anyFree) {
                    LoginSubState = 0x15;
                    PlayBuffer(0x1b, 0, 0);
                } else {
                    LoginSubState = 0x14;
                }

                // Propagate response code
                if (code == 0x36 || code == 0x37) {
                    int r = code;
                    if (CurrentProtocolState == 0) { InGameUiStateNext = r; InGameUiState = InGameUiStateNext; }
                    else if (InGameUiState == 0) { InGameUiState = r; }
                    else { InGameUiStateNext = r; }
                }
            } else if (LoginNextSubState == 0x15) {
                LoginSubState = 0x15;
            }
        }
        break;

    default:
        // Fall through — default animation stop
        break;
    }
}

// Game_SceneUpdate.cpp
// Game_SceneUpdate @ 0x0051F900
//
// Login scene tick — called every frame from Game_MainLoop while in login state.
// Drives the entire login → character-select pipeline as a state machine.
//
// ── LOGIN SUB-STATE (LoginSubState) ───────────────────────────────────────────
//   0   ServerSelect    — Scene_Login_ServerSelect() rendered
//   1   Connecting      — progress bar; keep-alive 0xC1 every 3000 ms
//   2   CredentialInput — username/password dialog
//   3   AwaitLoginResp  — packet sent; waiting for server response
//   4   LoginFailed     — error dialog
//   8   CharSelectInit  — ClearInput(1); char select setup
//  12   Error/Timeout   — retry path (up to 4 retries)
//
// ── SERVER RESPONSE CODE (CurrentProtocolState) ──────────────────────────────────────
//   0x0b  Login OK      → state=2
//   0x0c  Login fail A  → state=4
//   0x0d  Login fail B  → state=4, ActiveInputIndex=6
//   0x14  Char list rdy → sends 0xC1/0xF3; transitions to char-select
//   0x15-0x26 errors    → state=2, various ActiveInputIndex values
//   0x3e  special       → state=8, CharSelect_Init, InputPasswordMaskFlag=2
//   0x40-0x47 success   → state=2, CharSelect_Init, restore version→username
//
// ── ANIMATION (AnimatedDialogY = dialog Y lerp) ─────────────────────────────────
//   state 0         : Y eases to 0x108 (ServerSelect bar)
//   state 1,3,5,7,9 : Y eases to 0x1c4 (credentials up)
//   state 2,4,6,8   : Y eases to 0x93  (credentials panel)


extern "C" void DbgLogPublic(const char* msg);
extern "C" { void DbgLogPublic(const char*); }
#pragma warning(disable: 4554 4244 4018 4146)


static void LoginScene_ApplySafeObjectAnim()
{
    if (!(SceneFlag == 2 || SceneFlag == 4))
        return;

    extern float WorldTime;  // WorldTime
    extern void __cdecl MoveObject_Special(OBJECT* object); // Actualización especial de objetos del login.
    extern int __cdecl Calc_RenderObject(OBJECT* param_1, char param_2, int param_3);  // Calc_RenderObject
    extern void __stdcall MoveBugs(void);  // butterfly/helper owner-follow update

    for (int i = 0; i < 9; ++i) {
        char* obj = (char*)g_LoginSceneObjects[i];
        if (!obj || *obj == '\0')
            continue;

        // Match the original order more closely: Alpha(o) runs before the
        // animation tick and can early-out nearly invisible objects.
        MoveObject_Special(AsObject(obj));
        if (AsObject(obj)->Alpha < 0.01f)
            continue;

        short type = AsObject(obj)->Type;
        char* model = (char*)(ModelsBase + type * BMD_STRIDE);
        if (model) {
            AsModel(model)->CurrentAction = AsObject(obj)->CurrentAction;
            BMD__PlayAnimation((void*)model,
                (float*)(obj + EntityOffset(0x108)),
                (float*)(obj + EntityOffset(0x10c)),
                (void*)(obj + EntityOffset(0x106)),
                AsObject(obj)->Velocity);
        }

        if (type == 160 || type == 161) {
            float v = (float)((long long)WorldTime % 4000);
            AsObject(obj)->BlendMeshTexCoordV = -(v * 0.00025f);
            continue;
        }

        if (type == 162) {
            float ramp = (CameraWalkCut != 0) ? 1.5f : ((float)(int)CurrentCameraCount * 0.002f);
            AsObject(obj)->Light[0] = ramp;
            AsObject(obj)->Light[1] = ramp;
            AsObject(obj)->Light[2] = ramp;
            AsObject(obj)->BlendMeshLight = ramp;
        }

        // La pose y las antorchas del barco se publican después de este tick
        // desde Terrain_PrepareSimulation/WorldEffects_Tick.
    }

    // Login uses the Butterfles pool for the floating fairy/angel helper
    // created by CreateBug(0x330). Spawning it without the pool tick leaves
    // it frozen at its randomized birth offset; run the safe pool follower
    // update here so it tracks the elf preview like the original scene.
    if (SceneFlag == 2) {
        MoveBugs();
    }
}

static void LoginScene_ClearPreviewEquipmentMeta(unsigned char* c)
{
    if (!c) return;

    const int bodyMetaOff[7] = {
        0x1e2, 0x1fa, 0x212, 0x22a, 0x242, 0x25a, 0x272
    };

    for (int i = 0; i < 7; ++i) {
        c[EntityOffset(bodyMetaOff[i]) + 0] = 0;
        c[EntityOffset(bodyMetaOff[i]) + 1] = 0;
        c[EntityOffset(bodyMetaOff[i]) + 2] = 0;
        c[EntityOffset(bodyMetaOff[i]) + 3] = 0;
    }

    AsCharacter(c)->Weapon[1].Level = 0;
    AsCharacter(c)->Weapon[1].Option1 = 0;
    AsCharacter(c)->Weapon[1].LinkBone = 0;
    AsCharacter(c)->Weapon[1].CurrentAction = 0;
    AsCharacter(c)->Wing.Level = 0;
    AsCharacter(c)->Wing.Option1 = 0;
    AsCharacter(c)->Wing.LinkBone = 0;
    AsCharacter(c)->Wing.CurrentAction = 0;
    AsCharacter(c)->Helper.Level = 0;
    AsCharacter(c)->Helper.Option1 = 0;
    AsCharacter(c)->Helper.LinkBone = 0;
    AsCharacter(c)->Helper.CurrentAction = 0;
}

// Encrypt bytes [start..end) in pkt using the login XOR key.
// Each byte: pkt[i] ^= key[i & 0x1f] ^ pkt[i] (Ghidra pattern)
static void Pkt_XorRange(BYTE* pkt, int start, int end)
{
    for (int i = start; i < end; i++)
        pkt[i] ^= CNetwork::XorKey[i & 0x1f] ^ pkt[i + 1];
}


extern "C" { void DbgLogPublic(const char*); }

int Game_SceneUpdate(void)
{
    // ── ONE-TIME INIT ─────────────────────────────────────────────────────────
    if (InitLogIn == '\0') {
        InitLogIn = 1;
        gMapManager.SetCurrentMap(0xffffffff);
        CurrentProtocolState  = 0;

        // NOTE: the canonical IDA init at 0x0051F900 lines 220-289 does NOT
        // call Net_Connect here. The socket is opened only when the user
        // picks a server in the ServerSelect UI (state 0 → 1 transition),
        // which is how the login scene gets its connecting-progressbar.
        // Calling CreateSocket at scene-init bypasses ServerSelect entirely
        // (the server responds with JoinServer before the user ever sees the
        // list), so we leave it commented out. See IDA line 238+ — only the
        // state/UI globals are initialized here.
        // CreateSocket(szServerIpAddress,
        //              (unsigned)(0 | (g_ServerPort)));
        ConnectionCheckEnable = 1;
        ServerListCount = 0;

        // ── Flujo ConnectServer ──────────────────────────────────
        // Si ServerConfig tiene ConnectServer (ConnectServerPort != 0), conectamos YA
        // al ConnectServer para recibir la lista real + el load. A diferencia
        // del GameServer, el ConnectServer NO responde JoinServer al conectar:
        // espera nuestro request C1 04 F4 02 (enviado en FD_CONNECT) y responde
        // con F4/04 (nombres) + F4/02 (load). Al elegir server mandamos F4/03 y
        // el redirect nos lleva al GameServer. Si NO hay línea 2, queda el flujo
        // directo clásico (conectar al elegir server).
        if (gNetwork.HasConnectServer()) {
            gNetwork.BeginConnectServerSession();
            // CRÍTICO: el ConnectServer usa paquetes PLANOS (sin el byte-XOR
            // MuEmu del GameServer). Desactivamos la capa MuEmu mientras hablamos
            // con el CS; Recv_Redirect la reactiva al saltar al GameServer.
            MuEmu::SetActive(false);
            extern void CreateSocket(const char *server, unsigned int port);
            CreateSocket(szServerIpAddress, (unsigned)g_ServerPort);
        }

        // Load login-scene resources (sounds, textures)
        Scene_LoadAccountResources(); // OpenLogoSceneData (IDA)

        // Clear 8 entity slots at base entity array + 0x168 (stride sizeof(CHARACTER))
        {
            CHARACTER* chars = AsCharacter(CharactersClient);
            for (int i = 7; i >= 0; i--)
                chars[i].Object.Alpha = 0.0f;
        }

        // Spawn background world objects.
        // Valores de Ghidra @ 0x0051F900 (MoveLogInScene) líneas 100-260. `rot` se
        // resetea antes del mu banner (0xA2) y del sky4 (0xA3).
        {
            // ── VALORES CANÓNICOS ─────────────────────────────
            // Restaurados desde Ghidra/IDA @ 0x0051F900 líneas 150-235.
            // CreateObject aplica scale override vía
            // byte_4FFAA4[type-60] cuando SceneFlag==2||4:
            //   type 60  (ship)    → scale 0.8
            //   type 160 (sky)     → scale 0.0438
            //   type 161 (wave)    → scale 0.8
            //   type 162 (banner)  → scale 0.6
            //   type 163 (sun)     → scale 3.0
            // No hacer hacks de scale ni de rot aquí — si algo no renderiza,
            // el bug está upstream en el pipeline (no en los valores).
            float pos[3], rot[3], scale = 1.0f;

            for (int i = 0; i < 9; ++i) g_LoginSceneObjects[i] = 0;

            // Sky 0xA0 @ (0, -520, 0) — rot (0,0,0)
            rot[0] = 0.0f; rot[1] = 0.0f; rot[2] = 0.0f;
            pos[0] = 0.0f; pos[1] = -520.0f; pos[2] = 0.0f;
            g_LoginSceneObjects[0] = CreateObject(0xa0, pos, rot, scale);

            // Ships + Waves: rot (0, 0, 180) canónico.
            float rotShip[3] = { 0.0f, 0.0f, 180.0f };

            // Ship 1 + wave 1 @ (-700, 700, 0)
            pos[0] = -700.0f; pos[1] = 700.0f; pos[2] = 0.0f;
            g_LoginSceneObjects[1] = CreateObject(0x3c, pos, rotShip, scale);
            g_LoginSceneObjects[2] = CreateObject(0xa1, pos, rotShip, scale);

            // Ship 2 + wave 2 @ (400, 400, 0)
            pos[0] = 400.0f; pos[1] = 400.0f; pos[2] = 0.0f;
            g_LoginSceneObjects[3] = CreateObject(0x3c, pos, rotShip, scale);
            g_LoginSceneObjects[4] = CreateObject(0xa1, pos, rotShip, scale);

            // Ship 3 + wave 3 @ (-200, -400, 0)
            pos[0] = -200.0f; pos[1] = -400.0f; pos[2] = 0.0f;
            g_LoginSceneObjects[5] = CreateObject(0x3c, pos, rotShip, scale);
            g_LoginSceneObjects[6] = CreateObject(0xa1, pos, rotShip, scale);

            // Mu banner 0xA2 @ (0, -600, 480)
            rot[0] = 0.0f; rot[1] = 0.0f; rot[2] = 0.0f;
            pos[0] = 0.0f; pos[1] = -600.0f; pos[2] = 480.0f;
            g_LoginSceneObjects[7] = CreateObject(0xa2, pos, rot, scale);

            // Sun 0xA3 @ (-110, 1600, 50)
            pos[0] = -110.0f; pos[1] = 1600.0f; pos[2] = 50.0f;
            g_LoginSceneObjects[8] = CreateObject(0xa3, pos, rot, scale);
        }

        // Spawn 3 background characters (entity id, class, 0, 0, 0)
        unsigned char* loginPreview1 = CreateHero(1, 1, 0, 0.0f, 0.0f, 0.0f);
        LoginScene_ClearPreviewEquipmentMeta(loginPreview1);
        {
            intptr_t base = CharactersClient;
            // Entity 0 (slot 0) — scale + position
            *(float*)(base + CHARACTER_STRIDE * 1 + 0xc) = 0.6f;
            *(int*)  (base + CHARACTER_STRIDE * 1 + 0x1c) = 0;
            *(int*)  (base + CHARACTER_STRIDE * 1 + 0x20) = 0;
            *(float*)(base + CHARACTER_STRIDE * 1 + 0x24) = 180.0f;
            *(float*)(base + CHARACTER_STRIDE * 1 + 0x10) = -200.0f;
            *(float*)(base + CHARACTER_STRIDE * 1 + 0x14) = -750.0f;
            *(float*)(base + CHARACTER_STRIDE * 1 + 0x18) = 250.0f;
        }

        unsigned char* loginPreview2 = CreateHero(2, 0, 0, 0.0f, 0.0f, 0.0f);
        LoginScene_ClearPreviewEquipmentMeta(loginPreview2);
        {
            intptr_t base = CharactersClient;
            // Entity 2 (elf).
            // Ghidra @ 0x0051F900 línea 239: CharactersClient[2].Position[1] = -770.0
            *(float*)(base + CHARACTER_STRIDE * 2 + 0xc) = 0.6f;
            *(int*)  (base + CHARACTER_STRIDE * 2 + 0x1c) = 0;
            *(int*)  (base + CHARACTER_STRIDE * 2 + 0x20) = 0;
            *(float*)(base + CHARACTER_STRIDE * 2 + 0x24) = 180.0f;
            *(float*)(base + CHARACTER_STRIDE * 2 + 0x10) = -240.0f;
            *(float*)(base + CHARACTER_STRIDE * 2 + 0x14) = -770.0f;
            *(float*)(base + CHARACTER_STRIDE * 2 + 0x18) = 250.0f;
        }

        unsigned char* loginPreview3 = CreateHero(3, 2, 0, 0.0f, 0.0f, 0.0f);
        LoginScene_ClearPreviewEquipmentMeta(loginPreview3);
        {
            intptr_t base  = CharactersClient;
            intptr_t slot3 = base + CHARACTER_STRIDE * 3 + 0x0;  // entity 3 base
            *(float*)(base + CHARACTER_STRIDE * 3 + 0xc) = 0.6f;
            *(int*)  (base + CHARACTER_STRIDE * 3 + 0x1c) = 0;
            *(int*)  (base + CHARACTER_STRIDE * 3 + 0x20) = 0;
            *(float*)(base + CHARACTER_STRIDE * 3 + 0x24) = 180.0f;
            *(float*)(base + CHARACTER_STRIDE * 3 + 0x10) = 400.0f;
            *(float*)(base + CHARACTER_STRIDE * 3 + 0x14) = 50.0f;
            *(float*)(base + CHARACTER_STRIDE * 3 + 0x18) = 250.0f;
            CreateBug(0x330, (void*)(base + CHARACTER_STRIDE * 3 + 0x10), (void*)slot3, 0);
        }

        // Initialize state variables
        LoginSubState = 0;       // state = ServerSelect
        LoginNextSubState = 0;
        AnimatedDialogY = 0x1e0;   // dialog Y start
        AnimatedCameraX = (int)0xffffff38;
        ServerSelectHi = -1;      // no server selected
        ServerSelectLo = -1;      // no channel selected
        ServerClickCooldown = 0;
        GuildInputEnable = 0;
        ImeModeFlag = 0;
        GoldInputEnable = 0;
        InputEnable = 1;
        ClearInput(1);        // CharSelect_Init

        // Copy version string → username buffer
        {
            int vlen = (int)strlen((char*)SavedUsernameBuf);
            memcpy(InputTextBuffers, SavedUsernameBuf, vlen + 1);
            // InputTextMax is a per-slot array. IDA canonical init sets BOTH
            // slots so password accepts input too; only setting slot 0 used to
            // silently reject every keystroke in the password field.
            ((int*)&InputTextMax)[0] = 10;  // InputTextMax[0] = username max
            ((int*)&InputTextMax)[1] = 10;  // InputTextMax[1] = password max
            InputNumber = 2;
            InputPasswordMaskFlag = 1;
            *(DWORD*)InputTextLengths = vlen;
            ActiveInputIndex = (vlen != 0) ? 1 : 0;
        }

        // Populate server list UI (120 × Widget_Draw)
        for (int i = 0x78; i > 0; i--)
            UIChatLogWindow_AddText((const char*)&ServerListLogLabel, (const char*)&ServerListLogText, 0);

        // En el binario original el check es `if (Hero == NULL)` donde Hero es
        // la base del array de personajes (constante, nunca NULL). Ghidra lo
        // tradujo como Hero == 0 (byte en offset 0x8 de entity 0) que
        // SÍ es 0 tras el spawn → escribiría a 0x10/0x14/0x18 (null deref).
        // Branch muerto en el exe real; lo deshabilitamos.
        #if 0
        if (Hero == 0) {
            GuardPageScratch_10 = 0;
            GuardPageScratch_14 = 0;
            GuardPageScratch_18 = 0;
        }
        #endif

        // Camera initial position from server-slot table
        // CameraWalk0PosX/f0/f4/f8/fc/600 son aliases DWORD& sobre el storage float
        // CameraWalkTable[]: se leen vía float* para no convertir int→float.
        CameraPositionX = 0; CameraPositionY = 0; CameraPositionZ = 0;
        LegacyCameraAngle0 = 0;
        LegacyCurrentCamAngle0  = *((float*)&CameraWalk0Pitch + CameraNumber * 6);
        LegacyCurrentCamAngle1  = *((float*)&CameraWalk0Yaw + CameraNumber * 6);
        LegacyCurrentCamAngle2  = *((float*)&CameraWalk0Roll + CameraNumber * 6);
        LegacyCurrentCamPos0  = (&CameraWalk0PosX)[CameraNumber * 6];   // DWORD&=DWORD ok
        LegacyCurrentCamPos1  = (&CameraWalk0PosY)[CameraNumber * 6];   // DWORD&=DWORD ok
        CurrentCameraPosZ = *((float*)&CameraWalk0PosZ + CameraNumber * 6);
        LegacyCameraAngle1 = 0;
        LegacyCameraAngle2 = 0;
        CurrentCameraCount = -1;

        // Los defaults de camara (FOV/Near/Far) salen de globals.cpp (valores
        // del .data del PE: 55.0 / 20.0 / 2000.0) y MoveCamera arma pose+angulo
        // cada frame desde la tabla contigua CameraWalkTable[].


        CErrorReport_Write(&ErrorReportCtx, "> Login Scene init success");
    }

    // ── PER-FRAME UPDATES ─────────────────────────────────────────────────────
    Object_MoveUpdate();
    // IDA Game_SceneUpdate (0x51F900) llama MoveParticles() cada frame: tickea y
    // expira las partículas. Nuestro Particle_Update() es en realidad
    // Trail_RenderAll (0x46C3E0, mal nombrado) y no decrementa el lifetime.
    MoveParticles();

    // ── Per-character animation tick (login scene) ────────────────────────────
    // En el binario original MoveCharactersClient (0x00455010) corre cada frame
    // y llama MoveCharacter → CharacterAnimation → sub_440AA0 para avanzar
    // entity[+0x108] (frame). Sin esta llamada el ship + el barbarian del login
    // se quedan congelados en frame 0 (cambian de pose abruptamente cuando se
    // setea entity[+0x105], pero no animan).
    {
        for (int s = 0; s < 8; ++s) {
            intptr_t e = (intptr_t)CharactersClient + s * CHARACTER_STRIDE;
            if (*(char*)e != '\0') {
                MoveCharacterVisual(e);            // model.action ← entity.action
                CharacterAnimation(e, e);   // advance entity[+0x108]
            }
        }
    }

    Login_CameraUpdate();
    // MoveCamera @ 0x0051E4E0 — login scene camera fly-through. Reads
    // CameraWalkTable[] and writes CameraAngle/CameraPosition each frame.
    // Missing this call left the camera at (0,0,0) with angles (0,0,0).
    MoveCamera();
    LoginScene_ApplySafeObjectAnim();

    // Random preview-character action changes (IDA 0x0051F900):
    // the login scene nudges the three background characters into alternate
    // idle/gesture actions with a 1/128 chance each frame.
    {
        std::uintptr_t e3 = CharactersClient + CHARACTER_STRIDE * 3;  // entity 3
        if ((_rand() & 0x7f) == 0) SetAction(AsObject(e3), 113);
        if ((_rand() & 0x7f) == 0) SetAction(AsObject(e3), 99);

        std::uintptr_t e2 = CharactersClient + CHARACTER_STRIDE * 2;  // entity 2
        if ((_rand() & 0x7f) == 0) SetAction(AsObject(e2), 115);
        if ((_rand() & 0x7f) == 0) SetAction(AsObject(e2), 111);

        std::uintptr_t e1 = CharactersClient + CHARACTER_STRIDE;  // entity 1
        if ((_rand() & 0x7f) == 0) SetAction(AsObject(e1), 101);
        if ((_rand() & 0x7f) == 0) SetAction(AsObject(e1), 111);
    }

    // Optional UI scene load if CameraWalkCut == 1 && no server selected
    if (CameraWalkCut == 1 && CurrentCameraCount == 0)
        PlayBuffer(4, 0, 0);

    // ── STATE 0: SERVER SELECT ────────────────────────────────────────────────
    if (LoginSubState == 0) {
        CServerSelWin_UpdateWhileActive();  // Scene_Login_ServerSelect
    }

    // ── STATE 1 / 12: CONNECTING / ERROR ─────────────────────────────────────
    if (LoginSubState == 1 || LoginSubState == 0xc) {
        DWORD now = Platform::GetTimer().Ticks();
        DWORD elapsed = now - ConnectStartTick;

        if (elapsed < 0x3a99) {
            // Progress bar
            DWORD clamped = (elapsed < 15000) ? elapsed : 15000;

            // Send keep-alive every 3000 ms
            if (LoginRetryCount < (int)(clamped / 3000)) {
                LoginRetryCount++;
                if (LoginSubState == 1) {
                    // Build 6-byte keep-alive: [0xC1][6][0x05][seq][0][0]
                    BYTE pkt[6];
                    pkt[0] = 0xC1; pkt[1] = 6; pkt[2] = 0x05;
                    pkt[3] = (BYTE)SelectedServerCode;
                    pkt[4] = 0; pkt[5] = 0;
                    gNetwork.SendRaw((char*)pkt, 6);
                    // IDA 0x0051F900 L445-446: these are GlobalText[470]/[471],
                    // not independent empty buffers.
                    UIChatLogWindow_AddText((const char*)&ServerConnectLogLabelA, GlobalText[470], 1);
                    UIChatLogWindow_AddText((const char*)&ServerConnectLogLabelB, GlobalText[471], 1);
                }
            }
        } else if (LoginSubState == 1) {
            // Timeout: reset to ServerSelect
            LoginSubState = 0;
            ServerClickCooldown = 0;
        } else {
            // state == 12: restart timestamp
            if (LoginSubState == 0xc)
                ConnectStartTick = Platform::GetTimer().Ticks();
        }

        // Click "back" button (0x11d-0x162, Y: 0x106-0x119)
        if (MouseX >= 0x11d && MouseX <= 0x162 &&
            MouseY >= 0x106 && MouseY <= 0x119 &&
            IsClickPushed())
        {
            MouseLButtonPush = '\0';
            if (LoginSubState == 1) {
                LoginSubState = 0;
                ServerClickCooldown = 0;
            } else if (LoginSubState == 0xc) {
                if (LoginRetryCount < 4) {
                    // Retry: disconnect and reconnect
                    goto LAB_00520fd8;
                }
                LoginSubState = 0;
                ServerClickCooldown = 0;
                Net_Disconnect(SocketClient);
                CurrentProtocolState = 0;
                CreateSocket(szServerIpAddress,
                             (unsigned)g_ServerPort);
            }
        }
        goto LAB_00520fd8;
    }

    // ── STATE 2-3: CREDENTIAL INPUT / AWAIT LOGIN RESPONSE ───────────────────
    if (LoginSubState >= 2 && LoginSubState <= 3) {
        int dialogY = AnimatedDialogY;

        // Account list click: entries at Y = dialogY+0x32, stride 0x14
        {
            int entryY = dialogY + 0x32;
            for (int i = 0; i < InputNumber; i++, entryY += 0x14) {
                if (MouseX > 0x124 && MouseX < 0x1a1 &&
                    MouseY >= entryY && MouseY < entryY + 0x14 &&
                    IsClickPushed())
                {
                    MouseLButtonPush = '\0';
                    ActiveInputIndex = (unsigned)i;
                    InGameUiState = InGameUiStateNext;
                    InGameUiStateNext = 0;
                }
            }
        }

        // Login trigger: Enter key (EnterKeyPressedFlag) OR click on Login button.
        // Canonical IDA @0x0051F900 gates the entire credential-check +
        // login-send path on this compound trigger — without it the block
        // below fires every frame as soon as JoinServer sets code=2, which
        // spams the server with an empty-creds login and gets the connection
        // dropped.
        bool loginTrigger = (EnterKeyPressedFlag != '\0');
        if (loginTrigger) EnterKeyPressedFlag = '\0';

        // Login button rect: MouseX in [0x143,0x188], Y in [dialogY+0x5f,+0x72].
        // IDA: if login-click THEN consume click + fall-through; else if (!v41)
        //      goto LABEL_194 (skip login logic).
        bool loginClick = (MouseX >= 0x143 && MouseX <= 0x188 &&
                           MouseY >= dialogY + 0x5f &&
                           MouseY <= dialogY + 0x72 &&
                           IsClickPushed());
        if (loginClick) {
            MouseLButtonPush = '\0';
            loginTrigger = true;
        }

        if (loginTrigger && CurrentProtocolState != 0) {
            // Reset slot selection
            InGameUiState = InGameUiStateNext;
            InGameUiStateNext = 0;
            PlayBuffer(0x19, 0, 0);

            // Check username empty
            int ulen = (int)strlen((char*)InputTextBuffers);
            if (ulen == 0) {
                // No username: set slot error
                if (InGameUiState == 0) { InGameUiState = 100; }
                else                   { InGameUiStateNext = 100; }
                ActiveInputIndex = 0;
                LoginErrorFlag = 1;
            } else {
                int plen = (int)strlen((char*)PasswordInputBuffer);
                if (plen == 0) {
                    if (InGameUiState == 0) { InGameUiState = 0x65; }
                    else                   { InGameUiStateNext = 0x65; }
                    ActiveInputIndex = 1;
                    LoginErrorFlag = 1;
                }
            }

        // Login packet send — ONLY when user actually pressed login.
        if (InGameUiState == 0) {
            int code = CurrentProtocolState;
            bool validCode = (code == 2 || code == 0xb || code == 0xc || code == 0xd ||
                              (code > 0x14 && code < 0x22));
            if (validCode) {
                CErrorReport_Write(&ErrorReportCtx, "> Login Request");
                ConnectStartTick = Platform::GetTimer().Ticks();
                LoginRetryCount = 0;
                CErrorReport_Write(&ErrorReportCtx, "> Try to Login ... %s",
                             (char*)InputTextBuffers);

                // Copy username to packet staging buffer
                int ulen = (int)strlen((char*)InputTextBuffers) + 1;
                memcpy(LogInID, InputTextBuffers, ulen);
                LogIn = 1;
                CurrentProtocolState = 0x13;

                // Build login packet [0xC1][0xF1] + user(10) + pass(10) + tick(4) + 5 obf + 16 raw
                BYTE user[10] = {0}, pass[10] = {0};
                memcpy(user, InputTextBuffers, (std::min)(ulen - 1, 10));
                memcpy(pass, PasswordInputBuffer, (std::min)((int)strlen((char*)PasswordInputBuffer), 10));
                // NOTE: companion client (Mu-linux-97K/Source/Client/Main/Reconnect.cpp:222-224)
                // does NOT pre-process account/password — they're fed RAW into
                // PacketArgumentEncrypt (the 3-byte XOR below).  We used to call
                // Buffer_XorKey3 (Buffer_XorKey3) here, which mangled the strings
                // (server saw 'emap...' for input "emanuel...") and the server
                // silently dropped the packet.  Removed.

                // Packet layout matches companion client's PMSG_CONNECT_ACCOUNT_SEND
                // (Mu-linux-97K/Source/Client/Main/Protocol.h:370,
                //  Reconnect.cpp:218 build sequence):
                //   pkt[0]=0xC1 placeholder (send-wrapper replaces with 0xC3),
                //   pkt[1]=size placeholder (stomped with serial in gNetwork.Send),
                //   pkt[2]=0xF1 (head — plaintext),
                //   pkt[3]=0x01 (subh — plaintext, was wrong before → server saw 0x79),
                //   pkt[4..13]=account (XOR'd with {0xFC,0xCF,0xAB} via
                //                       PacketArgumentEncrypt — 3-byte rotating key),
                //   pkt[14..23]=password (same 3-byte XOR),
                //   pkt[24..27]=TickCount (plaintext, little-endian DWORD),
                //   pkt[28..32]=ClientVersion[5] with (v[i] - i - 1) obfuscation,
                //   pkt[33..48]=ClientSerial[16] raw copy.
                // Total plaintext = 49 bytes. CSM expands 48 payload bytes → 66 cipher.
                // Previous implementation XOR-chained every byte starting at pkt[3],
                // which corrupted the subh byte (server saw 0x79 instead of 0x01) and
                // caused LoginResult code=0x05 (blacklist path: empty HardwareID).
                // Armado del F1/01 en CNetwork::SendLogin (lo comparte la reconexión).
                gNetwork.SendLogin((const char*)user, (const char*)pass);
                gReconnect.OnLoginSent((const char*)user, (const char*)pass);

                // Diagnóstico: log de cada intento de login (longitudes + serial actual,
                // nunca la password), para correlacionar con "F1/01 LOGIN-RESULT code=..."
                // en Net_Process.
                {
                    static int s_loginAttempt = 0;
                    s_loginAttempt++;
                }

                // Post-login status dialog.  In the original binary (IDA
                // 0x0051F900 L1074-1075) these were GlobalText[472] / [473] —
                // loaded from Data\Local\Text.bmd.  Ghidra split them into the
                // independent empty buffers LegacyCharNameSendBuf / LegacyCharNameConfBuf, which
                // is why the user saw "cartel sin texto".  Read the real
                // localized strings directly from the GlobalText[] pool.
                UIChatLogWindow_AddText((const char*)&PostLoginLogLabelA, GlobalText[472], 1);
                UIChatLogWindow_AddText((const char*)&PostLoginLogLabelB, GlobalText[473], 1);
                LoginSubState = 3;
                LoginNextSubState = 0xc;
            } else {
                LoginNextSubState = 3;
            }
        } else {
            LoginSubState = 3;
            LoginNextSubState = 2;
        }
        PlayBuffer(0x1b, 0, 0);
        } // end if (loginTrigger && CurrentProtocolState != 0)
    }

    // Login/Start button click (0x11c-0x163, Y in [dialogY+0xb4, dialogY+0xc8])
    {
        int dialogY = AnimatedDialogY;
        // Diagnostic: dump every frame where the click flag is set inside the
        // Exit X band, so we can see whether a click is hitting the button or
        // getting eaten by something earlier.
        if (IsClickPushed() &&
            MouseX > 0x100 && MouseX < 0x180)
        if (MouseX > 0x11c && MouseX < 0x163 &&
            MouseY >= dialogY + 0xb4 && MouseY < dialogY + 200 &&
            IsClickPushed())
        {
            CErrorReport_Write(&ErrorReportCtx, "> Login Scene - Exit");
            MouseLButtonPush = '\0';
            InGameUiState = InGameUiStateNext;
            InGameUiStateNext = 0;
            PlayBuffer(0x19, 0, 0);
            LoginSubState = 3;
            LoginNextSubState = 0x1d;
            ExitGameTriggerFlag = 1;
            ExitGameCountdown = 0x32;
            Net_Disconnect(SocketClient);
            PlayBuffer(0x1b, 0, 0);
        }
    }

    // ── STATE ANIMATION + SERVER RESPONSE SWITCH ─────────────────────────────
LAB_00520fd8:
    {
        int  state   = LoginSubState;
        int  respCode = CurrentProtocolState;
        int  slotA   = InGameUiState;
        int  slotB   = InGameUiStateNext;
        int  iVar11  = 0;

        // Tabla de salto del binario (0x0052159C, `state - 2` en 0..9):
        // estado 2 (usuario/contraseña) baja el panel a Y=0x108; los pares
        // 4..10 lo suben a 0x93; los impares 3..11 lo sacan a 0x1C4 y
        // atienden la respuesta del server.  El port le daba 0x108 al
        // estado 0 (que en el binario no anima) y 0x93 al 2: el panel
        // quedaba 117 px más arriba que en el original.
        switch (state - 2) {
        case 0:  // state 2
            iVar11 = -(0x108 - AnimatedDialogY >> 0x1f);
            AnimatedDialogY += (0x108 - AnimatedDialogY) / 3;
            break;

        case 1:  // state 3
        case 3:  // state 5
        case 5:  // state 7
        case 7:  // state 9
        case 9:  // state 11
        case -1: // state 1 (no está en la tabla del binario; el flujo de
                 // conexión del port pasa por acá)
            // Ease dialog up to Y=0x1c4
            iVar11 = (0x1c4 - AnimatedDialogY) / 2;
            AnimatedDialogY += iVar11;
            if (AnimatedDialogY < 0x1c3) {
                return iVar11;
            }

            // ── SERVER RESPONSE HANDLER ──────────────────────────────────────
            switch (respCode) {
            case 0x0b: // Login OK
                LoginSubState = 2;
                ActiveInputIndex = 0;
                InputNumber = 2;
                if (respCode == 0) {
                    InGameUiStateNext = 0; CurrentProtocolState = 2; InGameUiState = slotB;
                } else if (slotA == 0) {
                    CurrentProtocolState = 2; InGameUiState = respCode;
                } else {
                    CurrentProtocolState = 2; InGameUiStateNext = respCode;
                }
                break;

            case 0x0c:
            case 0x0d:
                if (respCode == 0x0d) {
                    ActiveInputIndex = 6;
                } else {
                    ActiveInputIndex = 0;
                    if (respCode == 0) {
                        InGameUiStateNext = 0;
                        goto state_fail_common;
                    }
                }
                {
                    int r = respCode;
                    if (slotA != 0) { InGameUiStateNext = respCode; r = slotA; }
                    InGameUiState = r;
                }
state_fail_common:
                CurrentProtocolState = 2;
                LoginSubState = 4;
                break;

            case 0x14: // Character list ready
                CErrorReport_Write(&ErrorReportCtx, "> Request Character list");
                SceneFlag = 4;
                CurrentProtocolState = 0x32;
                {
                    // Send 0xC1/0xF3/0x00 char-list request (4 bytes).
                    //
                    // El chain XOR también se aplica a los C1: el companion
                    // (CPacketManager::ExtractPacket) llama XorData con start=3, end=size sobre el
                    // buffer completo antes de decidir el wrap C3. Fórmula:
                    // `pkt[i] ^= pkt[i-1] ^ key[i]`; con totalLen=4 es una sola iteración,
                    // `pkt[3] ^= pkt[2] ^ key[3]`.
                    BYTE pkt[4];
                    pkt[0] = 0xC1; pkt[1] = 4; pkt[2] = 0xF3;
                    pkt[3] = 0;
                    // Chain XOR (formula universal: pkt[i] ^= pkt[i-1] ^ key[i])
                    pkt[3] ^= pkt[2] ^ CNetwork::XorKey[3 & 0x1f];
                    gNetwork.SendRaw((char*)pkt, 4);
                }
                Scene_UnloadAccountResources(); // ReleaseLogoSceneData (IDA)
                return 0;

            // IDA: Game_SceneUpdate (0x0051F900), errores de login 21..38.
            // El estado 19 espera la respuesta: no abre un mensaje de error.
            case 0x15: case 0x16: case 0x17: case 0x18:
            case 0x19: case 0x1a: case 0x1b: case 0x1c: case 0x1d: case 0x1e:
            case 0x1f: case 0x20: case 0x21: case 0x22: case 0x23: case 0x24:
            case 0x25: case 0x26:
                if (respCode == 0x15) {
                    ActiveInputIndex = 1;
                } else {
                    ActiveInputIndex = 0;
                    if (respCode == 0) {
                        LoginSubState = 2;
                        InGameUiStateNext = 0; CurrentProtocolState = 2; InGameUiState = slotB;
                        break;
                    }
                }
                if (slotA == 0) {
                    LoginSubState = 2; CurrentProtocolState = 2; InGameUiState = respCode;
                } else {
                    LoginSubState = 2; CurrentProtocolState = 2; InGameUiStateNext = respCode;
                }
                break;

            case 0x3c: // 0x3e
                CurrentProtocolState = 2;
                LoginSubState = 8;
                PlayBuffer(0x1b, 0, 0);
                ClearInput(1);
                InputNumber = 2;
                ActiveInputSlot = 1;
                InputTextMax = 0x1e;
                InputTextMaxB = 0xe;
                InputPasswordMaskFlag = 2;
                return 0;

            case 0x3d: // 0x3f
                if (respCode != 0) goto state_alt_error;
                LoginSubState = 2; InGameUiStateNext = 0; CurrentProtocolState = 2; InGameUiState = slotB;
                break;

            // Success variants 0x40-0x47
            case 0x3e: case 0x3f: case 0x40: case 0x41:
            case 0x42: case 0x43: case 0x44: case 0x45:
                if (respCode == 0) {
                    InGameUiStateNext = 0;
                } else {
                    int r = respCode;
                    if (slotA != 0) { InGameUiStateNext = respCode; r = slotA; }
                    InGameUiState = r;
                }
                CurrentProtocolState = 2;
                LoginSubState = 2;
                PlayBuffer(0x1b, 0, 0);
                ClearInput(1);
                {
                    int vlen = (int)strlen((char*)SavedUsernameBuf);
                    memcpy(InputTextBuffers, SavedUsernameBuf, vlen + 1);
                    InputPasswordMaskFlag = 1;
                    InputNumber = 2;
                    *(DWORD*)InputTextLengths = vlen;
                    InputTextMax = 10;
                    InputTextMaxB = 10;
                    ActiveInputIndex = (vlen != 0) ? 1 : 0;
                }
                return 10;

            default:
state_alt_error:
                if (LoginErrorFlag == '\0' &&
                    LoginNextSubState != 4 && LoginNextSubState != 10 &&
                    LoginNextSubState != 6 && LoginNextSubState != 1 &&
                    LoginNextSubState != 0xc)
                {
                    return LoginNextSubState;
                }
                LoginErrorFlag = '\0';
                LoginSubState = LoginNextSubState;
                break;
            }

            PlayBuffer(0x1b, 0, 0);
            break;

        case 2:  // state 4
        case 4:  // state 6
        case 6:  // state 8
        case 8:  // state 10
            // Ease dialog down to Y=0x93
            iVar11 = (0x93 - AnimatedDialogY) * 0x55555556;
            AnimatedDialogY += (0x93 - AnimatedDialogY) / 3;
            break;
        }

        return iVar11;
    }
}

// Timer.cpp
// IDA: CalcFPS @ 0x0043fd70 — Timer_FrameUpdate
//
// Called once per frame to update timing globals:
//   WorldTime  — current absolute time (ms, as float)
//   FrameTimeCurrentMs  — last frame timestamp (ms)
//   DeltaT — delta time (seconds per frame, clamped to 0.0001 min)
//   FPS — smoothed FPS (frames per second)
//
// Also maintains a 5-second sliding FPS average window.
//
// Globals:
//   FpsWindowStartMs/04/10/14 — FPS accumulator ring buffer
//   MsToSeconds — reciprocal of 1000 (ms→s)
//   FloatZero — float 0.0 (guard for division)
//   FpsWindowSec — FPS window interval (5.0 seconds)
//   DeltaTimeScale — delta-time scale (1/1000)



/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

// Base de tiempo de WorldTime: ms desde el arranque del proceso (ver abajo).
static DWORD WorldTimeEpochMs = 0;

void Timer_UpdateFrameTiming(void)
{
  double dVar1;
  DWORD DVar2;
  undefined8 local_8;

  if (FpsTimerInitialized == 0) {
    FpsWindowFrameCount = 0;
    FpsWindowStartTimeMs = Platform::GetTimer().MultimediaTicks();
    FpsTimerInitialized = 1;
  }
  FpsWindowFrameCount = FpsWindowFrameCount + 1;
  FpsFrameCountB = FpsFrameCountB + 1;
  DVar2 = Platform::GetTimer().MultimediaTicks();
  // DESVIACION DELIBERADA.  El binario hace
  // `fild qword [timeGetTime()]; fstp dword WorldTime`, o sea guarda los ms
  // DESDE EL ARRANQUE DE WINDOWS en un float de 4 bytes.  Pasadas ~13 horas de
  // uptime el ULP del float supera 1 ms y WorldTime deja de poder representar
  // cada milisegundo; con 34 dias encendido el ULP es de 256 ms, asi que
  // WorldTime se queda quieto ~6 frames y despues salta de golpe.  Eso se ve en
  // el reloj de Blood Castle (`sub_4BF2D0` imprime `WorldTime % 60`), y tambien
  // en el cursor, el agua y las UV animadas -- todos consumidores del mismo
  // global (ver la nota de `(int)WorldTime` que satura a los 24.8 dias).
  //
  // El cliente de referencia NO tiene el problema porque el DLL de inyeccion
  // reemplaza CalcFPS entero (`SetCompleteHook(0xE9, 0x0043FD70, ...)`) y ahi
  // hace `WorldTime = (float)clock()`, o sea ms desde que arranco el PROCESO.
  // Se adopta la misma base: contando desde el arranque del cliente el float
  // conserva precision de 1 ms durante 4.6 horas y de 2 ms hasta las 9.3.
  if (WorldTimeEpochMs == 0) WorldTimeEpochMs = DVar2;
  local_8 = (double)(ulonglong)(DWORD)(DVar2 - WorldTimeEpochMs);
  WorldTime = (float)(longlong)local_8;
  FrameTimeCurrentMs = Platform::GetTimer().MultimediaTicks();
  dVar1 = (double)(int)(FrameTimeCurrentMs - FpsWindowStartTimeMs) * MsToSeconds;
  if (dVar1 == FloatZero) {
    local_8 = -1.0;
  }
  else {
    local_8 = (double)FpsWindowFrameCount / dVar1;
  }
  if ((FpsWindowSec < dVar1) && (10 < FpsWindowFrameCount)) {
    FpsWindowStartTimeMs = FpsWindowStartMs;
    FpsWindowFrameCount = FpsFrameCountB;
    FpsWindowStartMs = Platform::GetTimer().MultimediaTicks();
    FpsFrameCountB = 0;
  }
  DeltaT = (float)(int)(FrameTimeCurrentMs - FrameTimePreviousMs) * DeltaTimeScale;
  if (FrameTimeCurrentMs == FrameTimePreviousMs) {
    DeltaT = 0.000100000005;
  }
  FrameTimePreviousMs = FrameTimeCurrentMs;
  FPS = (float)local_8;
  return;
}

CFrameLimiter gFrameLimiter;
CFrameLimiter::~CFrameLimiter() { Shutdown(); }
CFrameLimiter::StartTime CFrameLimiter::Start() { return Platform::GetTimer().Start(); }
// DESVIACION: acumular de entrada a entrada incluye espera, trabajo posterior
// al swap y despacho de eventos. Wait sólo limita y no suma tiempo dos veces.
uint32_t CFrameLimiter::Advance(const StartTime& start)
{
    if (!m_HasPreviousStart) { m_PreviousStart=start; m_HasPreviousStart=true; return 0; }
    const auto frequency=Platform::GetTimer().CounterFrequency();
    const double elapsed=start.counter && m_PreviousStart.counter && frequency>0 ?
        (start.counter-m_PreviousStart.counter)*1000.0/frequency :
        (double)(uint32_t)(start.ticks-m_PreviousStart.ticks);
    m_PreviousStart=start;
    const double total=elapsed+m_SimulationFraction;
    const uint32_t milliseconds=(uint32_t)total;
    m_SimulationFraction=total-milliseconds;
    return milliseconds;
}
// IDA: Game_MainLoop (0x00525D40): paso fijo de 40 ms y fracciones acumuladas.
uint32_t CFrameLimiter::Wait(const StartTime& start)
{
    // DESVIACION: desacoplado usa FpsLimit/VSync; el modo ligado conserva 40 ms.
    const double minimum = !m_RenderDecoupled ? 40.0 : (m_FpsLimit ? 1000.0 / m_FpsLimit : 0.0);
    const double elapsed = Platform::GetTimer().Wait(start, minimum) + m_FractionMilliseconds;
    const uint32_t milliseconds = (uint32_t)elapsed;
    m_FractionMilliseconds = elapsed - milliseconds;
    return milliseconds;
}
void CFrameLimiter::DiscardElapsed()
{
    m_PreviousStart=Start(); m_HasPreviousStart=true;
}
void CFrameLimiter::Shutdown()
{
    Platform::GetTimer().Shutdown();
    m_FractionMilliseconds = 0;
    m_SimulationFraction = 0; m_HasPreviousStart=false;
}

CHeroVitals gHeroVitals;

namespace pc_m6_1 {
// Offsets en CharacterAttribute (actual / máximo): vida, mana, AG.
constexpr int CurrentOffset[MAX_HERO_VITAL] = { 0x1C, 0x1E, 0x24 };
constexpr int MaxOffset[MAX_HERO_VITAL]     = { 0x20, 0x22, 0x26 };

WORD ReadWord(int offset)
{
    const BYTE* ca = (const BYTE*)(uintptr_t)CharacterAttribute;
    return ca ? *(const WORD*)(ca + offset) : 0;
}
}
using namespace pc_m6_1;

void CHeroVitals::Reset()
{
    *this = CHeroVitals{};
}

void CHeroVitals::SetCurrent(eHeroVital vital, DWORD value)
{
    m_Current[vital] = value;
    m_HasCurrent[vital] = true;
}

void CHeroVitals::SetMax(eHeroVital vital, DWORD value)
{
    m_Max[vital] = value;
    m_HasMax[vital] = true;
}

DWORD CHeroVitals::Resolve(DWORD value, bool known, int offset) const
{
    // El WORD puede venir recortado por el cliente (ClampToWord, 65535) o por el
    // server (GET_MAX_WORD_VALUE de User.h, 65000): cualquiera de los dos
    // corresponde al mismo valor completo.
    const WORD stored = ReadWord(offset);
    const WORD clientClamp = value > 0xFFFF ? 0xFFFF : (WORD)value;
    const WORD serverClamp = value > 65000 ? 65000 : (WORD)value;
    return known && (stored == clientClamp || stored == serverClamp) ? value : stored;
}

DWORD CHeroVitals::GetCurrent(eHeroVital vital) const
{
    return Resolve(m_Current[vital], m_HasCurrent[vital], CurrentOffset[vital]);
}

DWORD CHeroVitals::GetMax(eHeroVital vital) const
{
    return Resolve(m_Max[vital], m_HasMax[vital], MaxOffset[vital]);
}

// MapManager.cpp — CMapManager. Ver MapManager.h.


CMapManager gMapManager;

namespace pc_m7_1 {
// Rutas de la tabla g_lpszMp3 del binario (IDA 0x005615C4). El binario apunta a
// nombres coreanos que el pack no trae; nuestro pack los tiene renombrados:
//   [0] taberna = Pub   [1] MuTheme = Lorencia   [2] catedral = Cathedral
//   [3] Devias          [4] Noria                [5] Dungeon
// La catedral es el Church.mp3 del cliente japonés 0.98.
const char kMusicPub[]       = "Data\\Music\\Pub.mp3";
const char kMusicLorencia[]  = "Data\\Music\\Lorencia.mp3";
const char kMusicCathedral[] = "Data\\Music\\Cathedral.mp3";
const char kMusicDevias[]    = "Data\\Music\\Devias.mp3";
const char kMusicNoria[]     = "Data\\Music\\Noria.mp3";
const char kMusicDungeon[]   = "Data\\Music\\Dungeon.mp3";

constexpr int kLorencia = 0;
constexpr int kDungeon  = 1;
constexpr int kDevias   = 2;
constexpr int kNoria    = 3;
constexpr int kLostTower = 4;
constexpr int kDungeon2 = 5;   // el binario le pone la música del Dungeon
constexpr int kAtlans   = 7;
constexpr int kMapCount = 17;  // mapas del 0.97k: 0..16 (Blood Castle 1..6 = 11..16)

// HeroTile 4 = el piso de la taberna de Lorencia.
constexpr int kPubTile = 4;

constexpr char kMusicDir[] = "Data\\Music\\";

// Nombre con que se busca el mp3 de cada mapa en Data/Music (los mismos que las
// carpetas Data/Maps del server).  Blood Castle 1..6 comparte uno.
const char* const kMusicFileNames[] = {
    "Lorencia", "Dungeon", "Devias", "Noria", "LostTower", "Exile", "Arena",
    "Atlans", "Tarkan", "DevilSquare", "Icarus",
    "BloodCastle", "BloodCastle", "BloodCastle", "BloodCastle", "BloodCastle", "BloodCastle",
};

// Para comparar nombres: minúsculas y sin '_', '-' ni espacios, así
// "lost_tower_a" y "LostTower" se reconocen igual.
std::string MusicKey(const std::string& name)
{
    std::string key;
    for (unsigned char c : name)
        if (std::isalnum(c)) key += (char)std::tolower(c);
    return key;
}

bool ValidMusicName(const char* name)
{
    const size_t length = name ? strlen(name) : 0;
    if (length == 0 || length > 27) return false;
    for (const char* p = name; *p; ++p)
        if (!std::isalnum((unsigned char)*p) && *p != '_' && *p != '-') return false;
    return true;
}

bool InSafeZone()
{
    return Hero && *(Hero + EntityOffset(0x34E)) != 0;   // c->SafeZone
}

// IDA Game_MainLoop: la catedral de Devias es el rectángulo de celdas
// 205..214 x 13..31 (lee Hero+904 / Hero+908).
bool InDeviasCathedral()
{
    if (!Hero) return false;
    const int x = *(int*)&((CHARACTER*)(uintptr_t)(Hero))->PositionX;
    const int y = *(int*)&((CHARACTER*)(uintptr_t)(Hero))->PositionY;
    return x > 204 && x < 215 && y > 12 && y < 32;
}

// Pisos 5 a 7 de Lost Tower.  Cada piso es un área separada por paredes en
// Terrain5.att: 1 = x 162..247 y 1..138, 2 = x 162..248 y 164..250,
// 3 = x 80..135 y 165..250, 4 = x 80..135 y 85..140, 5 = x 80..135 y 5..60,
// 6 = x 2..57 y 5..60, 7 = x 2..57 y 85..250.
bool InLostTowerUpperFloors()
{
    if (!Hero) return false;
    const int x = *(int*)&((CHARACTER*)(uintptr_t)(Hero))->PositionX;
    const int y = *(int*)&((CHARACTER*)(uintptr_t)(Hero))->PositionY;
    return x < 70 || (x < 140 && y < 70);
}
}
using namespace pc_m7_1;

CMapManager::CMapManager()
{
    MapInfo& lorencia = m_Maps[kLorencia];
    lorencia.music = kMusicLorencia;
    lorencia.musicSafeZoneOnly = true;

    MapInfo& devias = m_Maps[kDevias];
    devias.music = kMusicDevias;
    devias.musicSafeZoneOnly = true;

    MapInfo& noria = m_Maps[kNoria];
    noria.music = kMusicNoria;
    noria.musicSafeZoneOnly = true;

    m_Maps[kDungeon].music  = kMusicDungeon;
    m_Maps[kDungeon2].music = kMusicDungeon;

    m_Maps[kAtlans].swimmable = true;

    // Como el MapManager.txt del DLL: minimapa completo en todos los mapas.
    for (int map = 0; map < kMapCount; ++map)
        m_Maps[map].miniMap = MiniMapMode::FullMap;
}

const CMapManager::MapInfo* CMapManager::Get(int map) const
{
    if (map < 0 || map >= MaxMaps) return nullptr;
    return &m_Maps[map];
}

// IDA: GetMapName (0x004EF120), con el nombre propio de la tabla adelante.
const char* CMapManager::GetName(int map) const
{
    const MapInfo* info = Get(map);
    if (info && info->name) return info->name;

    if (map >= 11 && map <= 16) return GlobalText[56];   // Blood Castle
    if (map == 10)              return GlobalText[55];   // Icarus
    if (map < 17)               return GlobalText[map + 30];
    return GlobalText[map + 40];
}

bool CMapManager::IsSwimmable(int map) const
{
    const MapInfo* info = Get(map);
    return info && info->swimmable;
}

CMapManager::MiniMapMode CMapManager::GetMiniMap(int map) const
{
    const MapInfo* info = Get(map);
    return info ? info->miniMap : MiniMapMode::None;
}

const char* CMapManager::ResolveMusic(int map) const
{
    if (map < 0 || map >= MaxMaps) return nullptr;
    if (!m_ServerMusic[map].empty()) return m_ServerMusic[map].c_str();
    if (m_Maps[map].music) return m_Maps[map].music;
    DetectMusicFiles();
    return m_DetectedMusic[map].empty() ? nullptr : m_DetectedMusic[map].c_str();
}

// Busca una vez los mp3 de Data/Music que llevan el nombre de un mapa: el nombre
// exacto (Atlans.mp3), o con una letra o un número de variante
// (lost_tower_a.mp3).  Si hay varias variantes gana la primera en orden
// alfabético, como 5.2, que en Lost Tower sólo usa lost_tower_a.  Las que llevan
// una palabra después (devil_square_intro.mp3) no cuentan: son cortinas de un
// evento, no el tema del mapa.
void CMapManager::DetectMusicFiles() const
{
    if (m_MusicDetected) return;
    m_MusicDetected = true;
    namespace fs = std::filesystem;
    std::vector<std::string> files;
    std::error_code error;
    for (fs::directory_iterator it("Data/Music", error), end; !error && it != end; it.increment(error)) {
        const fs::path& path = it->path();
        std::string ext = path.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (ext == ".mp3" && it->is_regular_file(error)) files.push_back(path.filename().string());
    }
    std::sort(files.begin(), files.end());
    const int count = (int)(sizeof(kMusicFileNames) / sizeof(kMusicFileNames[0]));
    for (int map = 0; map < count && map < MaxMaps; ++map) {
        const std::string want = MusicKey(kMusicFileNames[map]);
        std::string exact;
        std::vector<std::string> variants;
        for (const std::string& file : files) {
            const std::string key = MusicKey(fs::path(file).stem().string());
            if (key == want && exact.empty()) exact = file;
            else if (key.size() == want.size() + 1 && key.compare(0, want.size(), want) == 0)
                variants.push_back(file);
        }
        const std::string& found = !exact.empty() ? exact : (variants.empty() ? exact : variants[0]);
        if (!found.empty()) m_DetectedMusic[map] = std::string(kMusicDir) + found;
        if (exact.empty() && variants.size() > 1) m_DetectedSecond[map] = std::string(kMusicDir) + variants[1];
    }
}

bool CMapManager::SetServerMusic(int map, const char* name)
{
    if (map < 0 || map >= MaxMaps || !ValidMusicName(name)) return false;
    m_ServerMusic[map] = std::string(kMusicDir) + name + ".mp3";
    return true;
}

void CMapManager::ClearServerMusic()
{
    for (std::string& music : m_ServerMusic) music.clear();
}

// Temas de una zona del mapa que reemplazan al del mapa (reglas del binario).
const char* CMapManager::SelectZoneMusic(int map) const
{
    if (map >= 0 && map < MaxMaps && !m_ServerMusic[map].empty()) return nullptr;
    if (map == kLorencia && HeroTile == kPubTile) return kMusicPub;
    if (map == kDevias && InDeviasCathedral())     return kMusicCathedral;
    if (map == kLostTower && InLostTowerUpperFloors()) {
        DetectMusicFiles();
        if (!m_DetectedSecond[map].empty()) return m_DetectedSecond[map].c_str();
    }
    return nullptr;
}

bool CMapManager::IsMapTrack(int map, const char* track) const
{
    const MapInfo* info = Get(map);
    if (!info) return false;
    const char* music = ResolveMusic(map);
    if (music && Platform::TextCompareIgnoreCase(music, track) == 0) return true;
    if (map == kLorencia && Platform::TextCompareIgnoreCase(kMusicPub, track) == 0) return true;
    if (map == kDevias && Platform::TextCompareIgnoreCase(kMusicCathedral, track) == 0) return true;
    if (!m_DetectedSecond[map].empty() && Platform::TextCompareIgnoreCase(m_DetectedSecond[map].c_str(), track) == 0) return true;
    return false;
}

bool CMapManager::IsAnyMapTrack(const char* track) const
{
    for (int map = 0; map < MaxMaps; ++map) {
        if (IsMapTrack(map, track)) return true;
    }
    return false;
}

// IDA Game_MainLoop (0x00526D0C..0x00527475), con g_GameState == 5:
//   - Lorencia, Devias y Noria: en zona segura suena el tema del mapa (o el de
//     la taberna / la catedral); fuera de la zona segura no se toca nada, así
//     que el tema que estaba sonando sigue hasta terminar.
//   - Dungeon (1 y 5): suena siempre.
//   - Cualquier tema de otro mapa se corta (StopMp3 de los 6 de la tabla).
// El último punto también corta el tema del login (MuTheme): en el binario el
// login usa el mismo tema que Lorencia, así que entra en ese corte.
void CMapManager::UpdateMusic() const
{
    if (gSound.GetCurrentTrack()[0] && !IsMapTrack(gMapManager.GetCurrentMap(), gSound.GetCurrentTrack()))
        Music_StopTrack(gSound.GetCurrentTrack(), 0);

    const MapInfo* info = Get(gMapManager.GetCurrentMap());
    const char* music = ResolveMusic(gMapManager.GetCurrentMap());
    if (!info || !music) return;
    if (info->musicSafeZoneOnly && !InSafeZone()) return;

    const char* track = SelectZoneMusic(gMapManager.GetCurrentMap());
    Music_PlayTrack(track ? track : music, 0);
}

// IDA: StopMusic (0x00513420) recorre los 6 temas de g_lpszMp3 con StopMp3; o
// sea corta el que esté sonando si es un tema de mapa.
void CMapManager::StopMusic() const
{
    if (gSound.GetCurrentTrack()[0] && IsAnyMapTrack(gSound.GetCurrentTrack()))
        Music_StopTrack(gSound.GetCurrentTrack(), 0);
}

// Movement.cpp
// Sistema de movimiento de entidades — decompile completo
//
// Cubre: sistema de waypoints, interpolación de posición, animaciones de caminata,
//        funciones de ángulo/dirección, y handlers de paquetes de movimiento del servidor.
//
// ─────────────────────────────────────────────────────────────────────────────
// COORDENADAS
// ─────────────────────────────────────────────────────────────────────────────
//
// Sistema dual de coordenadas:
//   Grid  — byte (0..255), representa casilla del mapa 256×256
//   World — float, coordenada 3D para OpenGL
//
// Conversión grid → world:
//   worldX = (float(gridX) + HalfScaleBits) * GridToWorldScaleBits
//   HalfScaleBits = 0.5f  (centrado en casilla)
//   GridToWorldScaleBits = escala global (≈ tamaño de casilla en unidades de render)
//
// Elevación (Z) se obtiene por RequestTerrainHeight() — lectura del heightmap del mapa.
//
// ─────────────────────────────────────────────────────────────────────────────
// ESTRUCTURA DE ENTIDAD — CAMPOS DE MOVIMIENTO
// ─────────────────────────────────────────────────────────────────────────────
//
//   Stride del array: 0x394 bytes por entidad
//   Base del array:   CharactersClient (aleatorizada con rand()%0x80*0x394 al inicio)
//   Entidad del jugador: Hero (= base + 0x394)
//
//   Campos: Entity/EntityTypes.h (CHARACTER / OBJECT).
//
// ─────────────────────────────────────────────────────────────────────────────
// IDs DE ANIMACIÓN (entity+0x105)
// ─────────────────────────────────────────────────────────────────────────────
//
//   0x00  Idle (con jitter aleatorio de orientación)
//   0x02  Walk estándar (NPC/mob)
//   0x06  Muerte / no animar
//   0x0D  Walk normal (player sin arma pesada)
//   0x0E  Run / carrera con arma
//   0x0F  Walk con arma ligera
//   0x10  Walk con arma pesada (spear/staff)
//   0x11  Run montado
//   0x12  Run con arma
//   0x13  Walk con escudo
//   0x14  Walk doble arma
//   0x15  Walk rápido (monte)
//   0x16  Walk agotado (stamina >= 0x28)
//   0x17  Walk en agua (nado superficial)
//   0x18  Nado con ambas manos
//   0x1B  Walk mago con escudo
//   0x1C  Walk con escudo alternativo
//   0x1D  Walk super-agotado
//   0x1E  Walk con objetivo en rango
//   0x1F  Walk con objetivo en rango + escudo
//   0x20  DK idle (sin ataque activo)
//   0x21  DK walk con ataque
//   0x4C  DW idle (World=8 o 10, sin objetivo)
//   0x4D  DW walk con objetivo
//   0x4E  Walk arma especial 0x1AF
//   0x4F  Walk arma 0x1AF con objetivo
//   0x50  Walk mago con escudo y arma especial
//
// ─────────────────────────────────────────────────────────────────────────────
// FUNCIONES DE ÁNGULO Y DIRECCIÓN
// ─────────────────────────────────────────────────────────────────────────────

// 0x0043e050  Entity_GetDirCode(float x1, float y1, float x2, float y2) → ushort
//   Calcula el código de dirección (ángulo) desde (x1,y1) hacia (x2,y2).
//   Usa fpatan (atan2 x87) para la dirección real.
//   Retorna ushort con bits de comparación del FPU (formato interno de ángulo).
//   Llamado por: Entity_FaceTarget, Entity_MoveAlongPath, PacketHandler_0x10.
float Entity_GetDirCode(float x1, float y1, float x2, float y2);

// 0x0043e1b0  Angle_ShortestLerp(float current, float target, float step) → float
//   Interpolación suavizada del ángulo más corto entre current y target.
//   Maneja el wrap-around de 360° correctamente.
//   AngleDeg180Bits = 180.0f (punto de inflexión del wrap)
//   AngleDeg360Bits = 360.0f
//   Si current >= 180: intenta reducir wrap-around por ambos lados.
//   Retorna el ángulo interpolado (float10 → float).
float Angle_ShortestLerp(float current, float target, float step);

// 0x0043e370  Angle_Delta(float a, float b, char abs_flag) → float
//   Calcula la diferencia angular mínima entre a y b (con wrap 360°).
//   Si abs_flag==1: retorna valor absoluto (siempre positivo).
//   Normaliza ambos ángulos a [0,360) antes de calcular.
float Angle_Delta(float a, float b, char abs_flag);

// 0x0043e4a0  Entity_UpdateFacing(float* pos, float* entity, float* target, float step)
//   Llama Entity_GetDirCode(pos, target) → dirCode
//   Llama Angle_ShortestLerp(entity[2], dirCode, step) → entity[2] (ángulo)
//   Calcula distancia 3D y actualiza ángulo de elevación.
void Entity_UpdateFacing(float* pos, float* entity_angle, float* target, float step);

// 0x0043e570  Entity_ApplyRotation(float* out, float* quat, float* vec)
//   Matrix_BuildFromEuler(quat, mat4x3)  — quaternion → matriz rotación 4×3
//   Vector_Rotate(vec, mat4x3, &local)  — matriz × vector → local
//   out[0..2] += local[0..2]  (aplica la rotación al offset out)
void Entity_ApplyRotation(float* out, float* quat, float* vec);

// 0x0043e5c0  Entity_SmoothAngle(intptr_t entity)
//   Lee entity+0x161 (flag):
//     0 → lerp suave: entity+0x168 += (entity+0x164 - entity+0x168) * 0.1f
//   Flag ≠ 0 → avanza/retrocede AlphaFadeStepBits directamente (snap incremental).
//   Clamp a [0,1] (1.0f).
//   Actualiza entity+0x68 si entity+0x168 < entity+0x68.
void Entity_SmoothAngle(intptr_t entity);

// 0x0043e680  Entity_SteerAvoid(intptr_t entity, int self_idx, intptr_t entity_array, int count)
//   Steering de evasión: itera el array de entidades (stride 0x1BC).
//   Para cada entidad dentro de WeatherMaxAltitudeBits unidades:
//     Calcula vector de repulsión ponderado.
//   Promedia todos los vectores de repulsión.
//   Llama Entity_GetDirCode y Angle_ShortestLerp para actualizar entity+0x24.
void Entity_SteerAvoid(intptr_t entity, int self_idx, intptr_t entity_array, int count);

// ─────────────────────────────────────────────────────────────────────────────
// FUNCIONES DE ANIMACIÓN
// ─────────────────────────────────────────────────────────────────────────────

// 0x0043e820  Entity_SetAnimation(intptr_t entity, uint animId)
//   Valida animId:
//     animId < animData[entity.type * 0xbc + 0x26]  (máximo del tipo)
//     o animId == 0x4C/0x4D (excepciones fijas)
//   Si animId != anim actual (entity+0x105):
//     entity+0x106 = entity+0x105  (guarda anim anterior para blending)
//     entity+0x10c = entity+0x108  (guarda timer anterior)
//     entity+0x105 = animId
//     entity+0x108 = 0             (reinicia timer)
void Entity_SetAnimation(intptr_t entity, uint animId);

// 0x0043e890  Entity_FaceTarget(intptr_t entity, int target)
//   Si target != 0:
//     Entity_GetDirCode(entity.pos, target.pos) → dirCode
//     Angle_Delta(entity.angle, dirCode, 1) → delta
//     Si delta < 90.0f (umbral):
//       entity+0x34 = entity.angle - dirCode  (jitter X)
//       entity+0x38 = (target.z - entity.z - 0.5) * sin_factor  (jitter Y / elevación)
//       Normaliza ambos a [0, 360)
//     Si delta >= umbral: reset jitter a (0, 0).
void Entity_FaceTarget(intptr_t entity, int target);

// 0x0043e940  Entity_AnimTick(intptr_t entity)
//   Máquina de estados de animación por frame.
//   Lee entity+0x105 (anim_state):
//     0x06 (muerte): no avanzar animación.
//     0x00 (idle):   con rand()&0x1F==0, asigna jitter aleatorio a entity+0x34/+0x38.
//     0x02 (walk NPC): si entity+0x310 != -1:
//                        Entity_FaceTarget(entity, target_entity)
//     Otros: reset entity+0x34=0, entity+0x38=0.
//   Nota: el avance real de frames de animación está en BMD_Animation (AnimTimer_Tick).
void Entity_AnimTick(intptr_t entity);

// ─────────────────────────────────────────────────────────────────────────────
// MOVIMIENTO POR WAYPOINTS
// ─────────────────────────────────────────────────────────────────────────────

// 0x0043ea20  Entity_MoveAlongPath(intptr_t entity, char update_angle) → int
//   Tick de movimiento a lo largo de la lista de waypoints.
//   Retorna 0 si no hay movimiento (path_current_wp >= path_wp_count).
//
//   PATH WAYPOINT SYSTEM:
//     - Hasta 15 waypoints en arrays entity+0x357 (X) y entity+0x366 (Y).
//     - path_current_wp (byte +0x354) = índice del waypoint en curso.
//     - path_substep    (byte +0x355) = sub-paso 0..3 dentro del waypoint.
//     - path_wp_count   (byte +0x356) = número de waypoints total.
//
//   INTERPOLACIÓN (4 sub-pasos por waypoint):
//     Para cada sub-paso 0..3 se calcula la posición objetivo como combinación
//     lineal de los 4 waypoints circundantes con diferentes coeficientes
//     (constantes 0.0703125f..0x52888C — spline cúbica de Catmull-Rom o similar).
//     Casos por entity+0x355:
//       0: coef (0x52880, 0x5288c, 0x52888, 0x52884)
//       1: coef (0x5287c, 0x5287c, 0x526dc, 0x526dc)
//       2: coef (0x5288c, 0x52884, 0x52880, 0x52888)
//       3: posición directa del waypoint (sin interpolación)
//
//   AVANCE:
//     - Si distancia al sub-objetivo < 20.0f (epsilon):
//         path_substep += 1
//         Si path_substep >= 4:
//             path_substep = 0
//             path_current_wp += 1
//     - Al llegar al último waypoint: marcar entidad como estacionaria.
//
//   ACTUALIZACIÓN DE ÁNGULO (si update_angle != 0):
//     Entity_GetDirCode(entity.pos, target_pos) → dirCode
//     Angle_Delta(entity+0x24, dirCode, 1) → delta
//     Si delta >= 45.0f: Angle_ShortestLerp(entity+0x24, dirCode, delta*0.5)
//     Si delta < threshold:     entity+0x24 = dirCode  (snap)
//
//   HASH TABLE ANTI-TAMPER:
//     Las coordenadas cached en entity+0x388/+0x38c se pasan por la misma
//     rutina HashTable_GetIndex/Insert que en otros lugares del código.
//     Es obfuscación de posición; las coordenadas reales están en +0x10/+0x14.
int Entity_MoveAlongPath(intptr_t entity, char update_angle);

// ─────────────────────────────────────────────────────────────────────────────
// SELECCIÓN DE ANIMACIÓN DE CAMINATA
// ─────────────────────────────────────────────────────────────────────────────

// 0x004430c0  Entity_SetWalkAnimation(intptr_t entity)
//   Determina y aplica el ID de animación de caminata correcta según contexto.
//   Llama Terrain_GetTileIndex(x, y) = GetTileType para detectar agua/terreno especial.
//   ItemAttributeBase = tabla de propiedades de tiles (flags de terreno, stride 0x40).
//   Lógica de selección:
//     entity_type == 0x186 → animaciones especiales (skip; ver Entity_UpdateWalkAnim)
//     entity+0x34e (dead)  → skip
//     entity+0x2b8 (class 0x332/0x333):
//       sin objetivo: animId = 0x0B (DK idle) o 0x0C
//       con objetivo: animId = 0x0C
//     entity+0x2a0 != -1 (montado):
//       con objetivo en rango [0x218..0x21F] o 0x220/0x222: animId = 0x0A
//       sin objetivo: animId = 0x09
//     entity+0x1bc bits 0-2:
//       2 → nado: animId = 0x02
//       1 → caminata: selección por arma/escudo (0x0D..0x14, ver tabla arriba)
//     Exhausto (entity+0x300 >= 0x28): animId = 0x16
//   Aplica con Entity_SetAnimation(entity, animId).
//   Tras setear anim, con rand()&0xF==0 llama PlayBuffer(soundId, entity, 0) — sonido de paso.
void Entity_SetWalkAnimation(intptr_t entity);

// 0x00443930  Entity_UpdateWalkAnim(intptr_t entity)
//   Versión extendida de Entity_SetWalkAnimation para entidad type==0x186 (y otras).
//   Gestiona adicionalmente:
//     c->Run (+0x300): contador de cansancio; se incrementa al correr.
//     Si entity_type == 0x186: inicializa tabla de bone weights en ModelsBase+0x11E98:
//       Offsets 0xD0..0x140 (step 0x10): peso = 0x3EA8F5C3 (≈ 0.083f)
//       Offsets 0x160..0x210 (step 0x10): peso = 0x3EAE147B (≈ 0.085f)
//       Si entity+0x78 bit1==1: multiplica por HalfScaleBits (0.5f)
//     Luego, lógica completa de selección de animación (similar a Entity_SetWalkAnimation)
//     con más casos para estados de juego (World==7, 8, 10).
//     Finaliza con Entity_SetAnimation + PlayBuffer para sonidos.
void Entity_UpdateWalkAnim(intptr_t entity);

// ─────────────────────────────────────────────────────────────────────────────
// HANDLERS DE PAQUETES DE MOVIMIENTO DEL SERVIDOR
// ─────────────────────────────────────────────────────────────────────────────

// 0x00427b90  PacketHandler_0x10(int packet)
//   Paquete: [C1][len][0x10][entityId_hi][entityId_lo][gridX][gridY][speed_flags]
//   Actualiza posición destino de la entidad.
//
//   entity = FindCharacterIndex(byte[3]<<8 | byte[4])  — busca entidad por ID de red
//   entity+0x2fc = byte[7] >> 4                   — speed tier
//
//   SI es el jugador (entityId == HeroKey):
//     Actualiza entity+0x388 = byte[5] (X grid start)
//     Actualiza entity+0x38c = byte[6] (Y grid start)
//     Si entity+0x2ec == 0: enqueue inmediato.
//
//   SI otra entidad:
//     entity+0x306 = byte[5]  (target X grid)
//     entity+0x307 = byte[6]  (target Y grid)
//     Caso especial type==0x142 (objeto/efecto especial):
//       Actualiza entity+0x388/38c, calcula ángulo, llama Entity_UpdateWalkAnim.
//       entity+0x305 = 1 (trigger inmediato).
//     Caso normal (entity+0x350 == 0):
//       FUN_0043d3e0 / Path_FindRoute → PacketQueue_Enqueue con coordenadas
//       Si cola disponible: entity+0x2ec = 1 (movimiento en cola)
//       Else: entity+0x2ec = 0, SetPlayerStop (ejecutar animación inmediata)
void PacketHandler_0x10(int packet);

// 0x00427f40  PacketHandler_0x11(int packet)
//   Paquete: [C1][len][0x11][entityId_hi][entityId_lo][gridX][gridY]
//   Teleport / warp o actualización directa de posición (sin path).
//
//   Caso especial type==0xEC (flecha/proyectil):
//     entity+0xD8 = 20.0f (velocidad inicial)
//     entity+0xC4 = (byte[5] - entity.x) * WeatherMaxAltitudeBits  (velocidad X)
//     entity+0xC0 = (entity.y - byte[6]) * WeatherMaxAltitudeBits  (velocidad Y)
//     PlayBuffer(0x1B, ...) — notificación UI
//     Effect_SpawnSmokeBurst(entity+0x10, 0) — aplicar fuerza/posición
//   Caso general:
//     entity+0x388 = byte[5]  (target X grid)
//     entity+0x38c = byte[6]  (target Y grid)
//     entity+0x306 = byte[5]
//     entity+0x307 = byte[6]
//     entity+0x305 = 1       (trigger movimiento)
void PacketHandler_0x11(int packet);

// 0x00427a00  PacketHandler_0x0D(int packet)
//   Paquete de chat/notificación del servidor (NO es movimiento).
//   byte[3] sub-tipo:
//     0: UI_AddNotice(packet+4, 0)      — broadcast/aviso de sistema
//     1: UIChatLogWindow_AddText(..., packet+4, 1) — mensaje de GM
//     2: Copia string de packet+4 a ScreenBannerText (max 14 chars)
//                                        para banner de texto en pantalla
void PacketHandler_0x0D(int packet);

// ─────────────────────────────────────────────────────────────────────────────
// OTRAS FUNCIONES AUXILIARES DE MOVIMIENTO (documentadas en Net_Process.cpp)
// ─────────────────────────────────────────────────────────────────────────────
//
//   0x0043f3e0  PacketQueue_Enqueue(uint id, float current, uint x, uint y, void* pathState, float t)
//     Wrapper → PATH_FindPath(PathFindContext, id, t, x, y, 1, 2, t)
//     Inserta movimiento en la cola de acciones de red (predicción de cliente).
//
//   0x0043f500  ActionQueue_Insert(this, int id, float t, int x, int y, int p5, int p6, float p7)
//     Cola circular de acciones de movimiento con timestamps.
//     Gestiona overwrite de slots por prioridad.
//
//   0x0043fd30  Queue_SetRange(this, int param)
//     Control del rango circular del buffer de acciones.
//     Actualiza write ptr (this+0x400) y read ptr (this+0x404).
//
//   0x0043fd70  AnimTimer_Update(void)
//     Inicia/actualiza timer global de animación con timeGetTime().
//     FpsWindowStartTimeMs = timestamp base; FpsWindowFrameCount = delta por frame.
//     Usado por Entity_AnimTick para avanzar frames.
//
//   0x004f6c40  GetTileType(uint x, uint y) → int
//     Devuelve tipo de tile del mapa en posición grid (x, y).
//     TerrainWallFlags = tabla de atributos de tile del mapa cargado.
//     Bit 0 = walkable, bit otros = agua, obstáculo, etc.
//
//   0x0045ac80  Entity_FindByNetId(uint netId) → int
//     Busca el índice en el array de entidades por ID de red (0..0x7FFF).
//     Retorna índice (0-based); entidad = CharactersClient + ret * 0x394.
//
// ─────────────────────────────────────────────────────────────────────────────
// POOLS DE ENTIDADES (identificados en este análisis)
// ─────────────────────────────────────────────────────────────────────────────
//
//   CharactersClient  Main entity array        stride 0x394, ≥8 entidades (login scene)
//   RenderPoolA  Render entity pool A     stride 0x1BC, 12 entidades (visible list)
//   RenderPoolB  Render entity pool B     stride 0x1BC, 10 entidades (NPC/effect)
//   Hero  Player entity            = base + 0x394 (primer slot)
//
// ─────────────────────────────────────────────────────────────────────────────
// FLUJO COMPLETO DE UN PASO DE MOVIMIENTO
// ─────────────────────────────────────────────────────────────────────────────
//
//   1. Servidor envía C1 0x10 [entityId][gridX][gridY][speed]
//   2. PacketHandler_0x10 actualiza entity+0x306/307 (destino grid)
//   3. PacketQueue_Enqueue inserta acción en cola (o ejecuta inmediato)
//   4. Game_MainLoop → Game_SceneUpdate → Entity_MoveAlongPath(entity, 1)
//      por cada entidad activa en el tick de juego
//   5. Entity_MoveAlongPath avanza path_substep; calcula posición world interpolada
//   6. Entity_SetWalkAnimation selecciona animId según equipo/terreno/estado
//   7. Entity_SetAnimation aplica animId con blending desde anim anterior
//   8. Entity_AnimTick genera efectos secundarios (jitter idle, face target)
//   9. En el render: Entity_PrepareRender → Sprite_Draw usa entity+0x10/14/24
//                    para posicionar y orientar el sprite/modelo

namespace pc_m9_1 {
struct Block {
    void *address;
    const void *owner;
    std::uint64_t generation;
    bool registered, bones, valid=true;
    std::vector<unsigned char> bytes;
};
std::vector<Block> blocks;
FramePointerSet savedObjects;
std::size_t used=0;
bool active=false;
int scene=-1, world=-1;
intptr_t models=0;
void Save(void *address, std::size_t size, const void *owner=nullptr,
    bool registered=false, bool bones=false) {
    if (!address || !size) return;
    // Incluir capturas diferidas durante el dibujo, sin duplicar el ámbito inicial.
    RenderProfile::InterpolationScope measured(RenderProfile::InterpolationWork::Capture);
    if (used==blocks.size()) blocks.emplace_back();
    Block &block=blocks[used++];
    block.address=address; block.owner=owner;
    block.registered=registered; block.bones=bones; block.valid=true;
    block.generation=registered ? SceneObjects::Generation(owner) : 0;
    block.bytes.resize(size);
    memcpy(block.bytes.data(),address,size);
}
void SaveObject(void *address, std::size_t size, bool registered=false) {
    if (!address || !savedObjects.Insert(address)) return;
    Save(address,size,address,registered);
    const auto found=SceneObjects::Bones().find(address);
    if (found!=SceneObjects::Bones().end() &&
        found->second.buffer==AsObject(address)->BoneMatrices)
        Save((void *)found->second.buffer,found->second.bytes,address,registered,true);
}
}
using namespace pc_m9_1;
// DESVIACION: los cambios de presentación viven durante la pasada completa,
// conservando su orden interno. Ninguna pose/OBB/material interpolados llegan
// al siguiente input o tick. Las altas invalidan su copia previa; no se
// suprimen llamadas a creadores. Los sprites conservan su Capture/ReplayStep.
void RenderDerivedState_Begin() {
    active=false; used=0; savedObjects.Reset();
    const bool ready=SceneFlag==2 ? InitLogIn!=0 :
        SceneFlag==4 ? CharSelectSceneInitialized && CurrentProtocolState>50 :
        SceneFlag==5 && EnableMainRender && InputCooldownTicks<=30;
    if (!ready) return;
    active=true; scene=SceneFlag; world=gMapManager.GetCurrentMap(); models=ModelsBase;
    // DESVIACION: los slots libres de personajes e items no se dibujan ni se
    // interpolan; copiar sólo los vivos.
    if (CharactersClient) for (int slot=0; slot<400; ++slot) {
        auto *character=(CHARACTER *)CharactersClient+slot;
        if (character->Object.Live) SaveObject(character,sizeof(CHARACTER));
    }
    SaveObject(CharSelPreviewEntity,sizeof(CHARACTER));
    if (GroundItemPool) for (int slot=0; slot<1000; ++slot) {
        auto *item=(BYTE *)GroundItemPool+slot*GROUND_ITEM_STRIDE+72;
        if (AsObject(item)->Live) SaveObject(item,sizeof(OBJECT));
    }
    for (int slot=0; slot<kEffectPoolSize; ++slot) SaveObject(EffectPoolBase+slot*OBJECT_STRIDE,sizeof(OBJECT));
    for (int slot=0; slot<40; ++slot) SaveObject(g_WeatherSlotPool+slot*OBJECT_STRIDE,sizeof(OBJECT));
    for (int slot=0; slot<10; ++slot) SaveObject(ButterflyObjectPool+slot*OBJECT_STRIDE,sizeof(OBJECT));
    // Los objetos del mapa se guardan al tocarlos (RenderDerivedState_SaveObject):
    // el dibujo sólo modifica los visibles y la interpolación los que se movieron.
    RenderFxSnapshots_SaveRenderState();
    if (models) Save((void *)models,ResourceTables::ModelCount()* BMD_STRIDE);
    Save(BoneQuaternionScratch,sizeof(BoneQuaternionScratch));
    Save(g_BoneScratch,sizeof(g_BoneScratch));
    Save(&RootBoneMatrix,12*sizeof(float));
    Save(&EntityLodScale,sizeof(EntityLodScale));
    Save(&ObjectSelect_Type,sizeof(ObjectSelect_Type));
    Save(&ObjectSelect_Angle,sizeof(ObjectSelect_Angle));
    Save(&ItemRenderRotY,sizeof(ItemRenderRotY));
    Save(&ItemRenderRotZ,sizeof(ItemRenderRotZ));
    Save(&ObjectSelect_HeadAngle,sizeof(ObjectSelect_HeadAngle));
    Save(&ObjectSelect_AnimationFrame,sizeof(ObjectSelect_AnimationFrame));
    Save(&ObjectSelect_PriorAnimationFrame,sizeof(ObjectSelect_PriorAnimationFrame));
    Save(&ObjectSelect_PriorAction,sizeof(ObjectSelect_PriorAction));
}
void RenderDerivedState_SaveObject(void *node) {
    if (active && node) SaveObject(node,sizeof(OBJECT),true);
}
void RenderDerivedState_SaveFx(void *slot, std::size_t size) {
    if (active && savedObjects.Insert(slot)) Save(slot,size,slot);
}
// Una recarga puede conservar escena/mapa/base BMD: invalida explícitamente.
void RenderDerivedState_Cancel() { active=false; }
void RenderDerivedState_Forget(const void *owner) {
    if (!active) return;
    for (std::size_t i=0; i<used; ++i) if (blocks[i].owner==owner) blocks[i].valid=false;
}
void RenderDerivedState_End() {
    if (!active) return;
    active=false;
    if (scene!=SceneFlag || world!=gMapManager.GetCurrentMap() || models!=ModelsBase) return;
    for (std::size_t i=0; i<used; ++i) {
        Block &block=blocks[i];
        if (!block.valid) continue;
        // Validar antes de leer o escribir una dirección que pudo liberarse.
        if (block.registered && (!SceneObjects::Contains(block.owner) ||
            SceneObjects::Generation(block.owner)!=block.generation)) continue;
        if (block.bones && !SceneObjects::HasBoneRange(block.owner,block.address,0,block.bytes.size())) continue;
        memcpy(block.address,block.bytes.data(),block.bytes.size());
    }
}

namespace pc_m10_1 {
float Blend(float a, float b, float alpha) {
    if (alpha <= 0.0f) return a;
    if (alpha >= 1.0f) return b;
    return a + (b - a) * alpha;
}
float BlendAngle(float a, float b, float alpha) {
    if (alpha <= 0.0f) return a;
    if (alpha >= 1.0f) return b;
    // Los objetos quietos no requieren dos fmod por ángulo en cada draw.
    // Sólo el intervalo ya normalizado conserva exactamente el resultado;
    // los demás valores siguen el camino general (incluidos 360 y negativos).
    if (a==b && a>=0 && a<360 && std::isfinite(alpha)) return a+0.0f;
    // DESVIACION: fmod es identidad dentro de (-360, 360); evitar la
    // llamada sin alterar bordes, ceros con signo ni valores no finitos.
    float delta = b - a;
    if (!(delta > -360.0f && delta < 360.0f)) delta = std::fmod(delta, 360.0f);
    if (delta > 180.0f) delta -= 360.0f;
    if (delta < -180.0f) delta += 360.0f;
    float result = a + delta * alpha;
    if (!(result > -360.0f && result < 360.0f)) result = std::fmod(result, 360.0f);
    if (result < 0.0f) result += 360.0f;
    return result;
}
struct Sample {
    RenderPose pose;
    std::uint64_t generation = 0;
    std::uintptr_t owner = 0;
    int key = 0, type = 0, detail = 0;
    bool live = false;
    int teleport = 0;
};
struct Track {
    Sample previous, current;
    bool published = false, continuous = false;
};
Track characters[401], parts[401][11], items[1000], points[100];
std::unordered_map<const void*,Track> objects;
std::vector<const void*> movingObjects;
std::uint64_t characterGeneration[401] = {}, itemGeneration[1000] = {}, pointGeneration[100] = {};
int scene = -1, world = -1;
RenderCameraPair camera;
bool cameraPublished=false, cameraLive=false;
const void* cameraOwner=nullptr;

bool SameCameraMode(const RenderCameraPose& a, const RenderCameraPose& b) {
    return a.mode==b.mode && !memcmp(a.viewport,b.viewport,sizeof(a.viewport));
}
void CaptureCamera(bool begin, bool sameScene) {
    RenderCameraPose pose;
    const bool live=Simulation_ReadCameraPose(pose);
    const void* owner=SceneFlag==5 ? Hero : nullptr;
    if (begin) {
        camera.continuous=sameScene && cameraPublished && cameraLive && live && cameraOwner==owner &&
            SameCameraMode(camera.current,pose);
        camera.previous=pose;
    } else {
        camera.continuous=camera.continuous && sameScene && cameraLive && live && cameraOwner==owner &&
            SameCameraMode(camera.previous,pose);
        camera.current=pose;
        cameraPublished=true;
    }
    cameraLive=live; cameraOwner=owner;
}

bool SamePose(const RenderPose& a, const RenderPose& b) {
    return !memcmp(a.position,b.position,sizeof(a.position)) && !memcmp(a.angle,b.angle,sizeof(a.angle)) &&
           !memcmp(a.headAngle,b.headAngle,sizeof(a.headAngle)) && a.animationFrame==b.animationFrame &&
           a.priorAnimationFrame==b.priorAnimationFrame && a.action==b.action && a.priorAction==b.priorAction &&
           a.scale==b.scale && a.alpha==b.alpha;
}
bool SameIdentity(const Sample& a, const Sample& b) {
    return a.live && b.live && a.generation == b.generation && a.owner == b.owner &&
           a.key == b.key && a.type == b.type && a.detail == b.detail;
}
// OBJECT::Teleport: 1 desvaneciendo, 2 oculto, 3 terminado. El 3 queda puesto
// tras CreateTeleportEnd y los skills de guerrero (igual que en el original), así
// que sólo el cambio de estado o el fundido cortan la interpolación.
bool TeleportStable(int state) { return state != 1 && state != 2; }
bool Same(const Sample& a, const Sample& b) {
    return SameIdentity(a, b) && a.teleport == b.teleport && TeleportStable(b.teleport);
}
void Begin(Track& track, const Sample& sample, bool sameScene) {
    track.continuous = sameScene && track.published && Same(track.current, sample);
    track.previous = sample;
}
void End(Track& track, const Sample& sample, bool sameScene) {
    track.continuous = track.continuous && sameScene && Same(track.previous, sample);
    track.current = sample;
    track.published = true;
}
CHARACTER* Character(int slot) {
    if (slot == 400) return (CHARACTER*)CharSelPreviewEntity;
    return CharactersClient ? ((CHARACTER*)CharactersClient) + slot : nullptr;
}
int CharacterSlot(const void* entity) {
    if (entity == CharSelPreviewEntity) return 400;
    const std::uintptr_t address = (std::uintptr_t)entity, base = (std::uintptr_t)CharactersClient;
    if (!base || address < base || address - base >= 400 * sizeof(CHARACTER)) return -1;
    const std::uintptr_t offset = address - base;
    return offset % sizeof(CHARACTER) == 0 ? (int)(offset / sizeof(CHARACTER)) : -1;
}
Sample ObjectSample(const OBJECT& object) {
    Sample sample;
    sample.live = object.Live != 0;
    if (!sample.live) return sample; // El payload de un slot libre puede no estar inicializado.
    sample.type = object.Type;
    sample.teleport = object.Teleport;
    memcpy(sample.pose.position, object.Position, sizeof(sample.pose.position));
    memcpy(sample.pose.angle, object.Angle, sizeof(sample.pose.angle));
    memcpy(sample.pose.headAngle, object.HeadAngle, sizeof(sample.pose.headAngle));
    sample.pose.animationFrame = object.AnimationFrame;
    sample.pose.priorAnimationFrame = object.PriorAnimationFrame;
    sample.pose.action = object.CurrentAction;
    sample.pose.priorAction = object.PriorAction;
    sample.pose.scale = object.Scale;
    sample.pose.alpha = object.Alpha;
    return sample;
}
Sample CharacterSample(int slot) {
    CHARACTER* character = Character(slot);
    if (!character) return {};
    Sample sample = ObjectSample(character->Object);
    sample.owner = (std::uintptr_t)character;
    sample.generation = characterGeneration[slot];
    if (sample.live) sample.key = character->Key;
    return sample;
}
PART_t* Part(CHARACTER& c, int part) {
    if (part < 6) return &c.BodyPart[part];
    if (part < 8) return &c.Weapon[part - 6];
    if (part == 8) return &c.Wing;
    if (part == 9) return &c.Helper;
    return &c.Flag;
}
Sample PartSample(int slot, int index) {
    Sample sample = CharacterSample(slot);
    CHARACTER* character = Character(slot);
    if (!character || !sample.live) return sample;
    const PART_t& part = *Part(*character, index);
    sample.live = part.Type != -1;
    if (!sample.live) return sample;
    sample.type = part.Type;
    // Cambiar nivel/opción/hueso sustituye la pieza aunque conserve el modelo.
    sample.detail = part.Level | (part.Option1 << 8) | (part.LinkBone << 16);
    sample.pose = {};
    sample.pose.animationFrame = part.AnimationFrame;
    sample.pose.priorAnimationFrame = part.PriorAnimationFrame;
    sample.pose.action = part.CurrentAction;
    sample.pose.priorAction = part.PriorAction;
    return sample;
}
Sample ItemSample(int slot) {
    Sample sample = ObjectSample(*(OBJECT*)(GroundItemPool + slot * GROUND_ITEM_STRIDE + 72));
    sample.owner = (std::uintptr_t)GroundItemPool;
    sample.generation = itemGeneration[slot];
    return sample;
}
Sample PointSample(int slot) {
    const DamagePoint& point = DamagePointPool[slot];
    Sample sample;
    sample.live = point.Active != 0;
    if (!sample.live) return sample;
    sample.generation = pointGeneration[slot];
    sample.key = point.Value;
    memcpy(sample.pose.position, point.Position, sizeof(sample.pose.position));
    sample.pose.scale = point.Scale;
    sample.pose.alpha = point.LifeTime * 0.40000001f;
    return sample;
}
void Capture(bool begin) {
    const bool sameScene = scene == SceneFlag && world == gMapManager.GetCurrentMap();
    CaptureCamera(begin,sameScene);
    if (!sameScene) objects.clear();
    for (auto it=objects.begin();it!=objects.end();) {
        if (!SceneObjects::Contains(it->first)) it=objects.erase(it);
        else ++it;
    }
    if (!begin) movingObjects.clear();
    for (const void *node:SceneObjects::LiveNodes()) {
        Sample sample=ObjectSample(*(const OBJECT *)node);
        sample.owner=(std::uintptr_t)node; sample.generation=SceneObjects::Generation(node);
        Track& track=objects[node];
        if (begin) { Begin(track,sample,sameScene); continue; }
        End(track,sample,sameScene);
        if (!track.continuous || !SamePose(track.previous.pose,track.current.pose)) movingObjects.push_back(node);
    }
    for (int slot = 0; slot < 401; ++slot) {
        if (begin) Begin(characters[slot], CharacterSample(slot), sameScene);
        else End(characters[slot], CharacterSample(slot), sameScene);
        for (int part = 0; part < 11; ++part) {
            if (begin) Begin(parts[slot][part], PartSample(slot, part), sameScene);
            else End(parts[slot][part], PartSample(slot, part), sameScene);
        }
    }
    for (int slot = 0; slot < 1000; ++slot) {
        if (begin) Begin(items[slot], ItemSample(slot), sameScene);
        else End(items[slot], ItemSample(slot), sameScene);
    }
    for (int slot = 0; slot < 100; ++slot) {
        if (begin) Begin(points[slot], PointSample(slot), sameScene);
        else End(points[slot], PointSample(slot), sameScene);
    }
    scene = SceneFlag; world = gMapManager.GetCurrentMap();
}
bool Read(const Track& track, const Sample& live, RenderPosePair& out) {
    if (!live.live) return false;
    out.previous = live.pose;
    out.current = live.pose;
    out.continuous = false;
    if (!track.published || scene != SceneFlag || world != gMapManager.GetCurrentMap() ||
        !SameIdentity(track.current, live)) return true;
    out.previous = track.previous.pose;
    out.current = track.current.pose;
    out.continuous = track.continuous && TeleportStable(live.teleport);
    return true;
}
void LimitDisplacement(RenderPosePair& pair, float maximum) {
    float square = 0.0f;
    for (int axis = 0; axis < 3; ++axis) {
        const float delta = pair.current.position[axis] - pair.previous.position[axis];
        square += delta * delta;
    }
    pair.continuous = pair.continuous && maximum >= 0.0f && square <= maximum * maximum;
}
}
using namespace pc_m10_1;

float RenderSnapshots_Alpha(int remainder) {
    return remainder <= 0 ? 0.0f : remainder >= 40 ? 1.0f : remainder / 40.0f;
}
RenderPose RenderSnapshots_Interpolate(const RenderPosePair& pair, float alpha) {
    if (!pair.continuous || alpha >= 1.0f) return pair.current;
    RenderPose pose = pair.current;
    if (alpha < 0.0f) alpha = 0.0f;
    for (int axis = 0; axis < 3; ++axis) {
        pose.position[axis] = Blend(pair.previous.position[axis], pair.current.position[axis], alpha);
        pose.angle[axis] = BlendAngle(pair.previous.angle[axis], pair.current.angle[axis], alpha);
        pose.headAngle[axis] = BlendAngle(pair.previous.headAngle[axis], pair.current.headAngle[axis], alpha);
    }
    const bool sameAction = pair.previous.action == pose.action && pair.previous.priorAction == pose.priorAction;
    if (sameAction && pose.animationFrame >= pair.previous.animationFrame &&
        pose.priorAnimationFrame >= pair.previous.priorAnimationFrame) {
        pose.animationFrame = Blend(pair.previous.animationFrame, pose.animationFrame, alpha);
        // IDA: BMD__PlayAnimation (0x00440AA0) cambia PriorFrame al cruzar
        // una clave entera; BMD_Animation lo trunca para indexar esa clave.
        // DESVIACION: elegir el índice de la pareja correspondiente al frame
        // visual, sin interpolarlo como un contador continuo.
        pose.priorAnimationFrame = (int)pose.animationFrame == (int)pair.previous.animationFrame ?
            pair.previous.priorAnimationFrame : pair.current.priorAnimationFrame;
    }
    pose.scale = Blend(pair.previous.scale, pose.scale, alpha);
    pose.alpha = Blend(pair.previous.alpha, pose.alpha, alpha);
    return pose;
}
void RenderSnapshots_BeginStep() { ClothPresentation_BeginStep(); Capture(true); RenderFxSnapshots_BeginStep(); }
void RenderSnapshots_EndStep() { Capture(false); RenderFxSnapshots_EndStep(); }
// DESVIACION: generaciones externas identifican reuso incluso dentro del mismo
// paso, sin ampliar CHARACTER, PART_t, ITEM_t ni los pools del binario.
void RenderSnapshots_NewCharacter(const void* entity) {
    RenderDerivedState_Forget(entity);
    Equipment_Invalidate(entity);
    MoltSilhouette_Invalidate(entity);
    const int slot = CharacterSlot(entity);
    if (slot >= 0) ++characterGeneration[slot];
}
void RenderSnapshots_NewItem(int slot) {
    if (slot<0 || slot>=1000) return;
    RenderDerivedState_Forget((BYTE *)GroundItemPool+slot*GROUND_ITEM_STRIDE+72);
    ++itemGeneration[slot];
}
void RenderSnapshots_NewDamagePoint(int slot) { if (slot >= 0 && slot < 100) ++pointGeneration[slot]; }
bool RenderSnapshots_Character(int slot, float maximum, RenderPosePair& out) {
    if (slot < 0 || slot >= 401 || !Read(characters[slot], CharacterSample(slot), out)) return false;
    LimitDisplacement(out, maximum);
    return true;
}
bool RenderSnapshots_Part(int slot, int part, float maximum, RenderPosePair& out) {
    if (slot < 0 || slot >= 401 || part < 0 || part >= 11 || !Read(parts[slot][part], PartSample(slot, part), out))
        return false;
    RenderPosePair owner;
    if (!RenderSnapshots_Character(slot, maximum, owner)) return false;
    // Una pieza tampoco mezcla animación si su propietario saltó de posición.
    out.continuous = out.continuous && owner.continuous;
    return true;
}
bool RenderSnapshots_Item(int slot, float maximum, RenderPosePair& out) {
    if (slot < 0 || slot >= 1000 || !Read(items[slot], ItemSample(slot), out)) return false;
    LimitDisplacement(out, maximum);
    return true;
}
bool RenderSnapshots_DamagePoint(int slot, RenderPosePair& out) {
    return slot >= 0 && slot < 100 && Read(points[slot], PointSample(slot), out);
}

// DESVIACION: publicar cámara previa/actual sin aplicarla al render todavía.
bool RenderSnapshots_Camera(float maximum, RenderCameraPair& out) {
    RenderCameraPose live;
    if (!Simulation_ReadCameraPose(live)) return false;
    out.previous=out.current=live; out.continuous=false;
    if (!cameraPublished || !cameraLive || scene!=SceneFlag ||
        world!=gMapManager.GetCurrentMap() || !SameCameraMode(camera.current,live)) return true;
    out=camera;
    float square=0;
    for (int axis=0;axis<3;++axis) {
        const float delta=out.current.position[axis]-out.previous.position[axis];
        square+=delta*delta;
    }
    out.continuous=out.continuous && maximum>=0 && square<=maximum*maximum;
    // Un respawn/teleport del seguido corta también la pareja de cámara.
    if (SceneFlag==5) {
        RenderPosePair followed;
        const int slot=CharacterSlot(Hero);
        out.continuous=out.continuous && cameraOwner==Hero &&
            RenderSnapshots_Character(slot,maximum,followed) && followed.continuous;
    }
    return true;
}

const std::vector<const void*>& RenderSnapshots_MovingObjects() { return movingObjects; }
// Los nodos de CreateObject pueden liberarse entre pasos: validar antes de leer.
bool RenderSnapshots_Object(const void* node, float maximum, RenderPosePair& out) {
    if (!SceneObjects::Contains(node)) return false;
    Sample live=ObjectSample(*(const OBJECT *)node);
    live.owner=(std::uintptr_t)node; live.generation=SceneObjects::Generation(node);
    const auto found=objects.find(node);
    const Track empty;
    if (!Read(found!=objects.end() ? found->second : empty,live,out)) return false;
    LimitDisplacement(out,maximum);
    return true;
}

namespace pc_m11_1 {
bool active=false;
float fraction=1;
int CharacterSlot(const void *owner) {
    if (owner==CharSelPreviewEntity) return 400;
    const uintptr_t offset=(uintptr_t)owner-(uintptr_t)CharactersClient;
    return CharactersClient && offset<400*sizeof(CHARACTER) && offset%sizeof(CHARACTER)==0 ? (int)(offset/sizeof(CHARACTER)) : -1;
}
void ApplyObject(OBJECT &object, const RenderPosePair &pair) {
    const RenderPose pose=RenderSnapshots_Interpolate(pair,fraction);
    memcpy(object.Position,pose.position,sizeof(pose.position));
    memcpy(object.Angle,pose.angle,sizeof(pose.angle));
    memcpy(object.HeadAngle,pose.headAngle,sizeof(pose.headAngle));
    object.AnimationFrame=pose.animationFrame; object.PriorAnimationFrame=pose.priorAnimationFrame;
    object.Scale=pose.scale; object.Alpha=pose.alpha;
}
RenderPose Pose(const unsigned char *bytes) {
    OBJECT object; memcpy(&object,bytes,sizeof(object));
    RenderPose pose;
    memcpy(pose.position,object.Position,sizeof(pose.position));
    memcpy(pose.angle,object.Angle,sizeof(pose.angle));
    memcpy(pose.headAngle,object.HeadAngle,sizeof(pose.headAngle));
    pose.animationFrame=object.AnimationFrame; pose.priorAnimationFrame=object.PriorAnimationFrame;
    pose.scale=object.Scale; pose.alpha=object.Alpha; pose.action=object.CurrentAction; pose.priorAction=object.PriorAction;
    return pose;
}
bool Near(const float *a, const float *b) {
    float square=0;
    for (int i=0;i<3;++i) { const float delta=b[i]-a[i]; square+=delta*delta; }
    return square<=RenderInterpolation_MaxDisplacement*RenderInterpolation_MaxDisplacement;
}
template<class T> T Load(const unsigned char *p, int offset) { T v; memcpy(&v,p+offset,sizeof(v)); return v; }
void BlendField(unsigned char *out, const RenderFxView &view, int offset, bool angle=false) {
    const float a=Load<float>(view.previous,offset),b=Load<float>(view.current,offset);
    const float value=angle ? RenderBlendAngle(a,b,fraction) : RenderBlend(a,b,fraction);
    memcpy(out+offset,&value,sizeof(value));
}
void BlendVector(unsigned char *out, const RenderFxView &view, int offset, bool angle=false) {
    for (int i=0;i<3;++i) BlendField(out,view,offset+i*4,angle);
}
bool Near(const RenderFxView &view, int offset) {
    float a[3],b[3]; memcpy(a,view.previous+offset,12); memcpy(b,view.current+offset,12);
    return Near(a,b);
}
void ApplyFx() {
    struct Source { void *base; int stride; };
    const Source sources[]={
        {EffectPoolBase,OBJECT_STRIDE},{JointPoolBase,JOINT_STRIDE},{SpritePoolBase,0x70},
        {SkillEffectPool,0x70},{g_WeatherSlotPool,OBJECT_STRIDE},{ButterflyObjectPool,OBJECT_STRIDE},
        {FishObjectPool,OBJECT_STRIDE},{g_RenderPool,0x2f0},
        {g_PlayerRenderPool,OBJECT_STRIDE},{g_PointerPool,0x70}
    };
    static_assert(sizeof(sources)/sizeof(sources[0])==(int)RenderFxPool::Count,"Pools interpolados");
    for (int domain=0;domain<(int)RenderFxPool::Count;++domain) {
        const auto pool=(RenderFxPool)domain;
        for (int index=0;index<RenderFxSnapshots_Count(pool);++index) {
            RenderFxView view;
            if (!RenderFxSnapshots_Read(pool,index,view) || !view.continuous) continue;
            auto *out=(unsigned char *)sources[domain].base+index*sources[domain].stride;
            if (pool==RenderFxPool::Effects || pool==RenderFxPool::Weather ||
                pool==RenderFxPool::Bugs || pool==RenderFxPool::Ambient || pool==RenderFxPool::Fades) {
                RenderPosePair pair{Pose(view.previous),Pose(view.current),true};
                OBJECT current; memcpy(&current,view.current,sizeof(current));
                OBJECT previous; memcpy(&previous,view.previous,sizeof(previous));
                pair.continuous=current.Teleport==previous.Teleport && current.Teleport!=1 && current.Teleport!=2 &&
                    Near(pair.previous.position,pair.current.position);
                ApplyObject(*(OBJECT *)out,pair);
            } else if (pool==RenderFxPool::Joints) {
                const int targetOffset=(int)offsetof(JOINT,TargetPosition),countOffset=(int)offsetof(JOINT,NumTails);
                const int maxOffset=(int)offsetof(JOINT,MaxTails),tailsOffset=(int)offsetof(JOINT,Tails);
                if (!Near(view,0x10) || !Near(view,targetOffset)) continue;
                const int previousCount=Load<int>(view.previous,countOffset),count=Load<int>(view.current,countOffset);
                if (previousCount<0 || count<0 || previousCount>=MAX_JOINT_TAILS || count>=MAX_JOINT_TAILS ||
                    Load<int>(view.previous,maxOffset)!=Load<int>(view.current,maxOffset)) continue;
                BlendVector(out,view,0x10); BlendVector(out,view,0x28,true); BlendVector(out,view,targetOffset);
                BlendVector(out,view,0x34); BlendField(out,view,0x0c);
                // La cola nueva nace colapsada en el último extremo previo;
                // NumTails/MaxTails y lifetime conservan siempre su valor SIM.
                for (int row=0;row<=count;++row) for (int component=0;component<12;++component) {
                    const int oldOffset=tailsOffset+(std::min)(row,previousCount)*48+component*4;
                    const int offset=tailsOffset+row*48+component*4;
                    const float value=RenderBlend(Load<float>(view.previous,oldOffset),Load<float>(view.current,offset),fraction);
                    memcpy(out+offset,&value,4);
                }
            } else if (pool==RenderFxPool::Trails) {
                const int oldCount=Load<int>(view.previous,16),count=Load<int>(view.current,16);
                if (oldCount<1 || oldCount>30 || count<1 || count>30) continue;
                if (!Near(view,32) || !Near(view,392)) continue;
                for (int start:{32,392}) for (int row=0;row<count;++row) for (int axis=0;axis<3;++axis) {
                    const int offset=start+row*12+axis*4,oldOffset=start+(std::min)(row,oldCount-1)*12+axis*4;
                    const float value=RenderBlend(Load<float>(view.previous,oldOffset),Load<float>(view.current,offset),fraction);
                    memcpy(out+offset,&value,4);
                }
                BlendVector(out,view,20);
            } else {
                if (!Near(view,0x10)) continue;
                BlendVector(out,view,0x10);
                if (pool==RenderFxPool::Particles || pool==RenderFxPool::Leaves) {
                    BlendField(out,view,0x0c); BlendVector(out,view,0x1c,true); BlendVector(out,view,0x28);
                    if (pool==RenderFxPool::Particles) { BlendField(out,view,0x40,true); BlendField(out,view,0x48); }
                } else if (pool==RenderFxPool::Flares) {
                    BlendField(out,view,0x0c); BlendField(out,view,0x24,true);
                    BlendVector(out,view,0x28); BlendField(out,view,0x34);
                }
            }
        }
    }
}
}
using namespace pc_m11_1;
float RenderInterpolation_Alpha() { return active ? fraction : 1.0f; }
bool RenderInterpolation_OwnerContinuous(const void *owner) {
    RenderPosePair pair;
    const int slot=CharacterSlot(owner);
    if (!active) return false;
    if (slot>=0) return RenderSnapshots_Character(slot,RenderInterpolation_MaxDisplacement,pair) && pair.continuous;
    if (SceneObjects::Contains(owner)) return RenderSnapshots_Object(owner,RenderInterpolation_MaxDisplacement,pair) && pair.continuous;
    const uintptr_t itemOffset=(uintptr_t)owner-((uintptr_t)GroundItemPool+72);
    if (GroundItemPool && itemOffset<1000*GROUND_ITEM_STRIDE && itemOffset%GROUND_ITEM_STRIDE==0)
        return RenderSnapshots_Item((int)(itemOffset/GROUND_ITEM_STRIDE),RenderInterpolation_MaxDisplacement,pair) && pair.continuous;
    RenderFxView view;
    return RenderFxSnapshots_Owner(owner,view) && view.bytes!=0x2f0 && view.continuous && Near(view,0x10);
}
void RenderInterpolation_Begin(int remainder) {
    active=true; fraction=RenderSnapshots_Alpha(remainder);
    // DESVIACION: sólo campos de presentación; el guard ya capturó SIM.
    RenderCameraPair camera;
    if (RenderSnapshots_Camera(RenderInterpolation_MaxDisplacement,camera) && camera.continuous) {
        for (int axis=0;axis<3;++axis) {
            CameraPosition[axis]=RenderBlend(camera.previous.position[axis],camera.current.position[axis],fraction);
            CameraAngle[axis]=RenderBlendAngle(camera.previous.angle[axis],camera.current.angle[axis],fraction);
        }
        CameraFOV=RenderBlend(camera.previous.fov,camera.current.fov,fraction);
        CameraViewFar=RenderBlend(camera.previous.farPlane,camera.current.farPlane,fraction);
        CameraDistance=RenderBlend(camera.previous.distance,camera.current.distance,fraction);
    }
    for (int slot=0;slot<401;++slot) {
        auto *c=slot==400 ? (CHARACTER *)CharSelPreviewEntity : CharactersClient ? (CHARACTER *)CharactersClient+slot : nullptr;
        RenderPosePair pair;
        if (!c || !RenderSnapshots_Character(slot,RenderInterpolation_MaxDisplacement,pair)) continue;
        ApplyObject(c->Object,pair);
        for (int part=0;part<11;++part) {
            if (!RenderSnapshots_Part(slot,part,RenderInterpolation_MaxDisplacement,pair)) continue;
            PART_t *piece=part<6 ? &c->BodyPart[part] : part<8 ? &c->Weapon[part-6] : part==8 ? &c->Wing : part==9 ? &c->Helper : &c->Flag;
            const RenderPose pose=RenderSnapshots_Interpolate(pair,fraction);
            piece->AnimationFrame=pose.animationFrame; piece->PriorAnimationFrame=pose.priorAnimationFrame;
        }
    }
    if (GroundItemPool) for (int slot=0;slot<1000;++slot) {
        RenderPosePair pair;
        if (RenderSnapshots_Item(slot,RenderInterpolation_MaxDisplacement,pair))
            ApplyObject(*(OBJECT *)((unsigned char *)GroundItemPool+slot*GROUND_ITEM_STRIDE+72),pair);
    }
    // DESVIACION: sólo los objetos que se movieron; en los quietos la pose
    // interpolada es la que ya tienen. Guardarlos antes de escribir.
    for (const void *node:RenderSnapshots_MovingObjects()) {
        RenderPosePair pair;
        if (!RenderSnapshots_Object(node,RenderInterpolation_MaxDisplacement,pair)) continue;
        RenderDerivedState_SaveObject((void *)node);
        ApplyObject(*(OBJECT *)node,pair);
    }
    ApplyFx();
}
void RenderInterpolation_End() { active=false; fraction=1; }

bool RenderInterpolation_OwnerOffset(const void *owner, float *offset) {
    if (!RenderInterpolation_OwnerContinuous(owner)) return false;
    RenderPosePair pair;
    bool pose=false;
    const int slot=CharacterSlot(owner);
    if (slot>=0) pose=RenderSnapshots_Character(slot,RenderInterpolation_MaxDisplacement,pair);
    else if (SceneObjects::Contains(owner)) pose=RenderSnapshots_Object(owner,RenderInterpolation_MaxDisplacement,pair);
    else {
        const uintptr_t itemOffset=(uintptr_t)owner-((uintptr_t)GroundItemPool+72);
        if (GroundItemPool && itemOffset<1000*GROUND_ITEM_STRIDE && itemOffset%GROUND_ITEM_STRIDE==0)
            pose=RenderSnapshots_Item((int)(itemOffset/GROUND_ITEM_STRIDE),RenderInterpolation_MaxDisplacement,pair);
    }
    if (!pose) {
        RenderFxView view;
        if (!RenderFxSnapshots_Owner(owner,view)) return false;
        memcpy(pair.previous.position,view.previous+0x10,12);
        memcpy(pair.current.position,view.current+0x10,12);
    }
    for (int axis=0;axis<3;++axis) offset[axis]=RenderBlend(pair.previous.position[axis],pair.current.position[axis],fraction)-pair.current.position[axis];
    return true;
}

float RenderBlend(float a, float b, float t) {
    return t<=0 ? a : t>=1 ? b : a+(b-a)*t;
}
float RenderBlendAngle(float a, float b, float t) {
    if (t<=0) return a;
    if (t>=1) return b;
    // Los objetos quietos no requieren dos fmod por ángulo en cada draw.
    // Sólo el intervalo ya normalizado conserva exactamente el resultado;
    // los demás valores siguen el camino general (incluidos 360 y negativos).
    if (a==b && a>=0 && a<360 && std::isfinite(t)) return a+0.0f;
    // DESVIACION: fmod es identidad dentro de (-360, 360); conservar
    // el camino general en los bordes y para valores no finitos.
    float delta=b-a;
    if (!(delta> -360 && delta<360)) delta=std::fmod(delta,360.0f);
    if (delta>180) delta-=360;
    if (delta< -180) delta+=360;
    float angle=a+delta*t;
    if (!(angle> -360 && angle<360)) angle=std::fmod(angle,360.0f);
    return angle<0 ? angle+360 : angle;
}
namespace pc_m12_1 {
struct Rotation { float q[4], scale[3]; };
bool Decompose(const float *m, Rotation &r) {
    float a[9];
    for (int column=0;column<3;++column) {
        const float length=std::sqrt(m[column]*m[column]+m[4+column]*m[4+column]+m[8+column]*m[8+column]);
        if (!(length>0)) return false;
        r.scale[column]=length;
    }
    const float determinant=m[0]*(m[5]*m[10]-m[6]*m[9])-m[1]*(m[4]*m[10]-m[6]*m[8])+m[2]*(m[4]*m[9]-m[5]*m[8]);
    if (determinant<0) r.scale[0]=-r.scale[0];
    for (int row=0;row<3;++row) for (int col=0;col<3;++col) a[row*3+col]=m[row*4+col]/r.scale[col];
    const float trace=a[0]+a[4]+a[8];
    if (trace>0) {
        const float s=std::sqrt(trace+1)*2;
        r.q[3]=s*.25f; r.q[0]=(a[7]-a[5])/s; r.q[1]=(a[2]-a[6])/s; r.q[2]=(a[3]-a[1])/s;
    } else {
        int i=a[4]>a[0] ? 1 : 0;
        if (a[8]>a[i*3+i]) i=2;
        const int j=(i+1)%3,k=(i+2)%3;
        const float s=std::sqrt(1+a[i*3+i]-a[j*3+j]-a[k*3+k])*2;
        if (!(s>0)) return false;
        r.q[i]=s*.25f; r.q[j]=(a[j*3+i]+a[i*3+j])/s; r.q[k]=(a[k*3+i]+a[i*3+k])/s;
        r.q[3]=(a[k*3+j]-a[j*3+k])/s;
    }
    return true;
}
}
using namespace pc_m12_1;
void RenderBlendMatrix(const float *a, const float *b, float t, float *out) {
    if (t<=0 || t>=1) { memcpy(out,t<=0 ? a : b,12*sizeof(float)); return; }
    Rotation previous,current;
    if (!Decompose(a,previous) || !Decompose(b,current)) {
        // Una matriz colapsada no define rotación; conservar su colapso lineal.
        for (int i=0;i<12;++i) out[i]=RenderBlend(a[i],b[i],t);
        return;
    }
    float dot=0;
    for (int i=0;i<4;++i) dot+=previous.q[i]*current.q[i];
    if (dot<0) { for (float &value:current.q) value=-value; dot=-dot; }
    float wa=1-t,wb=t;
    if (dot<.9995f) {
        const float theta=std::acos(dot), sine=std::sin(theta);
        wa=std::sin((1-t)*theta)/sine; wb=std::sin(t*theta)/sine;
    }
    float q[4],norm=0;
    for (int i=0;i<4;++i) { q[i]=wa*previous.q[i]+wb*current.q[i]; norm+=q[i]*q[i]; }
    norm=std::sqrt(norm);
    for (float &value:q) value/=norm;
    const float x=q[0],y=q[1],z=q[2],w=q[3];
    const float rotation[9]={1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),
        2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),
        2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)};
    for (int row=0;row<3;++row) {
        for (int col=0;col<3;++col) out[row*4+col]=rotation[row*3+col]*RenderBlend(previous.scale[col],current.scale[col],t);
        out[row*4+3]=RenderBlend(a[row*4+3],b[row*4+3],t);
    }
}

bool RenderInverseMatrix(const float *m, float *out) {
    const float determinant=m[0]*(m[5]*m[10]-m[6]*m[9])-m[1]*(m[4]*m[10]-m[6]*m[8])+m[2]*(m[4]*m[9]-m[5]*m[8]);
    if (determinant==0 || !std::isfinite(determinant)) return false;
    const float inv=1/determinant;
    out[0]=(m[5]*m[10]-m[6]*m[9])*inv; out[1]=(m[2]*m[9]-m[1]*m[10])*inv; out[2]=(m[1]*m[6]-m[2]*m[5])*inv;
    out[4]=(m[6]*m[8]-m[4]*m[10])*inv; out[5]=(m[0]*m[10]-m[2]*m[8])*inv; out[6]=(m[2]*m[4]-m[0]*m[6])*inv;
    out[8]=(m[4]*m[9]-m[5]*m[8])*inv; out[9]=(m[1]*m[8]-m[0]*m[9])*inv; out[10]=(m[0]*m[5]-m[1]*m[4])*inv;
    for (int row=0;row<3;++row) out[row*4+3]=-(out[row*4]*m[3]+out[row*4+1]*m[7]+out[row*4+2]*m[11]);
    return true;
}

void Fauna_TickSprites();
void EffectPool_TickRenderState();

void DivineSkirt_Tick(const OBJECT* entity, int modelType, const PART_t* part, void *model);
extern "C" void HeroEquipWatchdog(CHARACTER* entity);

namespace pc_m13_1 {
struct CameraPose {
    float position[3], angles[3], fov, farPlane, distance;
};
struct PickingCamera : CameraPose {
    bool valid = false;
    int scene, world, mode;
    DWORD matrix[12], origin[3], centerX, centerY;
    DWORD width, height, x, y, projectionBits[2];
    float target[3], projection[2], centerYFlip;
};
PickingCamera camera;
CameraPose renderCamera;

void CapturePose(CameraPose &pose) {
    memcpy(pose.position, CameraPosition, sizeof(pose.position));
    memcpy(pose.angles, CameraAngle, sizeof(pose.angles));
    pose.fov = CameraFOV; pose.farPlane = CameraViewFar; pose.distance = CameraDistance;
}
void ApplyPose(const CameraPose &pose) {
    memcpy(CameraPosition, pose.position, sizeof(pose.position));
    memcpy(CameraAngle, pose.angles, sizeof(pose.angles));
    CameraFOV = pose.fov; CameraViewFar = pose.farPlane; CameraDistance = pose.distance;
}

void CaptureCamera() {
    camera.valid = true;
    camera.scene = SceneFlag; camera.world = gMapManager.GetCurrentMap();
    memcpy(camera.matrix, CameraMatrix, sizeof(camera.matrix));
    memcpy(camera.origin, CameraRayOriginX_arr, sizeof(camera.origin));
    memcpy(camera.target, &MouseRayEndPoint, sizeof(camera.target));
    CapturePose(camera);
    camera.mode=CameraTopViewEnabled ? 1 : 0;
    camera.centerX = ViewportCenterX; camera.centerY = ViewportCenterY;
    camera.width = OpenglWindowWidth; camera.height = OpenglWindowHeight;
    camera.x = OpenglWindowX; camera.y = OpenglWindowY;
    camera.projection[0] = PerspectiveScaleX; camera.projection[1] = PerspectiveScaleY;
    camera.projectionBits[0] = PerspectiveScaleXBits; camera.projectionBits[1] = PerspectiveScaleYBits;
    camera.centerYFlip = ScreenCenterYFlip;
}

void PrepareCamera() {
    if (SceneFlag == 5) {
        // DESVIACION: cámara y suavizado avanzan una vez por paso de 40 ms.
        MoveMainCamera();
        float origin[3] = {};
        if (Hero) memcpy(origin, AsObject(Hero)->Position, sizeof(origin));
        const int width = gWindow.IsWide() ? 640 : GetScreenWidth();
        GL_BeginViewport(0, 0, width, 48);
        Camera_SetupFrustum(gWindow.ViewportFraction((int)width), origin);
        GL_EndOpenGL();
        const bool full = CameraTopViewEnabled || gUserSettings.GetAntilag(ANTILAG_INTERFACE) || gWindow.IsWide();
        GL_BeginViewport(0, 0, width, full ? 480 : 432);
    } else if (SceneFlag == 4) {
        GL_BeginViewport(0, 0, 640, 480);
    } else {
        GL_BeginViewport(0, 80, 640, 320);
    }
    // Se reutiliza la preparación GL/CPU existente, sin comandos de dibujo.
    // Los pushes se balancean aquí; no queda una pasada abierta entre ticks.
    Camera_BuildMouseRay(MouseX, MouseY, (float *)&MouseRayEndPoint);
    CaptureCamera();
    GL_EndOpenGL();
}

void PrepareItems() {
    if (SceneFlag != 5 || CameraTopViewEnabled) return;
    BYTE *items = (BYTE *)GroundItemPool;
    for (int slot = 0; slot < 1000; ++slot) {
        BYTE *base = items + slot * GROUND_ITEM_STRIDE;
        if (!base[72]) continue;
        OBJECT &o = *(OBJECT *)(base + 72);
        const char visible = (char)Frustum_TestSphere(o.Position, 400.0f);
        base[72 + EntityOffset(0x160)] = visible;
        if (!visible) continue;
        int type = o.Type;
        if (type >= 624 && type < 784) type = 390;
        else if (type == 860) {
            const int variant = (*(int *)(base + 8) >> 3) & 15;
            if (variant == 0) type = 947;
            else if (variant == 2) type = 948;
        }
        if (type < 0 || type >= 1200) continue;
        LooseWingVisuals_TickGround((intptr_t)&o);
        MaterialVisuals_PrepareObject(&o,o.Type,false,o.Alpha>0.01f && !*((BYTE *)&o+140));
        float point[3] = { o.Position[0], o.Position[1], o.Position[2] + 30.0f };
        int x, y;
        Camera_ProjectWorldToScreen(point, &x, &y);
        *(short *)(base + 164) = (short)x;
        *(short *)(base + 166) = (short)y;
    }
}

void PrepareCharacter(CHARACTER &c) {
    OBJECT &o = c.Object;
    void *model = (void *)(ModelsBase + o.Type * BMD_STRIDE);
    if (*(short *)((char *)model + 0x26) == 0) return;
    // DESVIACION: la sincronización del equipo puede cambiar piezas/acción y
    // liberar tela. Debe preceder a su pose SIM y no ejecutarse desde el draw.
    if (SceneFlag == 5 && (void *)&c == (void *)Hero) {
        HeroEquipWatchdog(&c);
        model = (void *)(ModelsBase + o.Type * BMD_STRIDE);
    }
    char context[sizeof(BMD)];
    memcpy(context, model, sizeof(context));
    if ((void *)&c == (void *)Hero && SceneFlag == 5) o.Visible = 1;
    ObjectPose_PrepareSimulation(AsObject(&c), 1);
    ObjectPose_TickMeshEvents(AsObject(&c), model,
        o.EnableBoneMatrix ? (float *)o.BoneMatrices : (float *)g_BoneScratch, 1);
    MoltSilhouette_Tick(AsObject(&c), model,
        o.EnableBoneMatrix ? (float *)o.BoneMatrices : (float *)g_BoneScratch, 1);
    MaterialVisuals_TickObjectDraw(&o);
    CharacterCloth_Tick(&c);
    const int slot = (int)(((uintptr_t)&c - (uintptr_t)CharactersClient) / sizeof(CHARACTER));
    const bool hero = (void *)&c == (void *)Hero && SceneFlag == 5;
    const int highlighted = !hero && (slot == SelectedCharacter || slot == SelectedNpc);
    CharacterEffectScratch effects;
    Equipment_BeginCharacter(&c);
    Equipment_SetStage(CharacterEffects_EarlyStage);
    CharacterEffects_TickEarly((intptr_t)&c, effects);
    Equipment_EndCharacter();
    Equipment_Tick((intptr_t)&c, highlighted);
    Equipment_BeginCharacter(&c);
    Equipment_SetStage(CharacterEffects_LateStage);
    CharacterEffects_TickLate((intptr_t)&c, effects);
    Equipment_EndCharacter();
    memcpy(model, context, sizeof(context));
    const bool subtypeNpc = o.Type == 390 && o.SubType >= 206 && o.SubType <= 208;
    if (!subtypeNpc && !c.Change) {
        for (int part = 0; part < 6; ++part) {
            PART_t &piece = c.BodyPart[part];
            if (piece.Type == -1) continue;
            const int type = gContentCatalog.EntityDrawModel(&c, piece.Type);
            if (type != 707 || o.Alpha <= 0.01f) continue;
            void *pants = (void *)(ModelsBase + type * BMD_STRIDE);
            memcpy(context, pants, sizeof(context));
            *(float *)((char *)pants + 0x68 + BMD_FIELD_SHIFT) = o.Scale;
            memcpy((char *)pants + 0x6c + BMD_FIELD_SHIFT, o.Position, sizeof(o.Position));
            DivineSkirt_Tick(&c.Object, type, &piece, pants);
            memcpy(pants, context, sizeof(context));
        }
    }
}

bool SceneReady() {
    if (SceneFlag == 2) return InitLogIn != 0;
    if (SceneFlag == 4) return CharSelectSceneInitialized != 0 && CurrentProtocolState > 50;
    return SceneFlag == 5 && EnableMainRender != 0 && InputCooldownTicks <= 30;
}
}
using namespace pc_m13_1;

bool Simulation_ReadCameraPose(RenderCameraPose& out) {
    if (!camera.valid || !SceneReady() || camera.scene!=SceneFlag ||
        camera.world!=gMapManager.GetCurrentMap()) return false;
    memcpy(out.position,camera.position,sizeof(out.position));
    memcpy(out.angle,camera.angles,sizeof(out.angle));
    out.fov=camera.fov; out.farPlane=camera.farPlane; out.distance=camera.distance;
    out.viewport[0]=(int)camera.x; out.viewport[1]=(int)camera.y;
    out.viewport[2]=(int)camera.width; out.viewport[3]=(int)camera.height;
    out.mode=camera.mode;
    return true;
}

void Simulation_PrepareStep()
{
    MaterialVisuals_BeginStep();
    Equipment_BeginStep();
    WorldEffects_BeginStep();
    MoltSilhouette_BeginStep();
    camera.valid=false;
    if (!SceneReady() || !CharactersClient || !ModelsBase) return;
    if (SceneFlag==4) SceneCharSelect_PrepareLighting();
    PrepareCamera();
    // BMD_Animation usa estos temporales compartidos; la publicación SIM sólo
    // conserva sus matrices de salida, sin filtrar contexto a otros callers.
    char quaternions[sizeof(BoneQuaternionScratch)];
    char bonesScratch[sizeof(g_BoneScratch)];
    float root[12];
    memcpy(quaternions, BoneQuaternionScratch, sizeof(quaternions));
    memcpy(bonesScratch, g_BoneScratch, sizeof(bonesScratch));
    memcpy(root, &RootBoneMatrix, sizeof(root));
    const float lod = EntityLodScale;
    Terrain_TickRenderWater();
    Terrain_PrepareSimulation();
    if (SceneFlag == 5) Particle_PrepareRender();
    Fauna_TickSprites();
    for (int slot = 0; slot < 400; ++slot) {
        CHARACTER &c = ((CHARACTER *)CharactersClient)[slot];
        const OBJECT &o = c.Object;
        if (!o.Live || (!o.Visible && !((void *)&c == (void *)Hero && SceneFlag == 5))) continue;
        PrepareCharacter(c);
    }
    // El panel de creación dibuja otra CHARACTER fuera del pool de 400.
    if (SceneFlag == 4 && LoginSubState > 26 && LoginSubState < 29 && AnimatedDialogY >= 0) {
        CHARACTER &preview = *(CHARACTER *)CharSelPreviewEntity;
        preview.Object.Angle[0] = 0.0f;
        preview.Object.Angle[1] = 5.0f;
        preview.Object.Scale = 1.0f;
        PrepareCharacter(preview);
    }
    // IDA: la pasada de picking del editor sigue a los personajes.
    if (SceneFlag == 5 && EditFlag != 0) RenderTerrain(1);
    EffectPool_TickRenderState();
    memcpy(BoneQuaternionScratch, quaternions, sizeof(quaternions));
    memcpy(g_BoneScratch, bonesScratch, sizeof(bonesScratch));
    memcpy(&RootBoneMatrix, root, sizeof(root));
    EntityLodScale = lod;
    PrepareItems();
    // DESVIACION: selección una vez tras cada paso, también al recuperar
    // demoras. El input siguiente consume estos targets con la latencia previa.
    if (SceneFlag == 5 || (SceneFlag == 4 && SelectedCharConfirm == -1))
        Mouse_UpdateHoverTargets();
}

void Simulation_RestorePickingCamera()
{
    if (!camera.valid || camera.scene != SceneFlag || camera.world != gMapManager.GetCurrentMap()) return;
    memcpy(CameraMatrix, camera.matrix, sizeof(camera.matrix));
    memcpy(CameraRayOriginX_arr, camera.origin, sizeof(camera.origin));
    memcpy(&MouseRayEndPoint, camera.target, sizeof(camera.target));
    // No restaurar la pose aquí: Camera3D puede haber recibido un giro nuevo.
    // El rayo conserva su muestra SIM y el giro se aplicará en el próximo tick.
    ViewportCenterX = camera.centerX; ViewportCenterY = camera.centerY;
    OpenglWindowWidth = camera.width; OpenglWindowHeight = camera.height;
    OpenglWindowX = camera.x; OpenglWindowY = camera.y;
    PerspectiveScaleX = camera.projection[0]; PerspectiveScaleY = camera.projection[1];
    PerspectiveScaleXBits = camera.projectionBits[0]; PerspectiveScaleYBits = camera.projectionBits[1];
    ScreenCenterYFlip = camera.centerYFlip;
}

void Simulation_BeginRender()
{
    { RenderProfile::InterpolationScope measured(RenderProfile::InterpolationWork::Capture);
      RenderDerivedState_Begin(); }
    MaterialVisuals_BeginRender();
    LooseWingVisuals_BeginRender();
    // Conservar también cambios de Camera3D recibidos entre pasos: un draw sin
    // tick no debe consumirlos ni dejar la pose del preview como estado lógico.
    CapturePose(renderCamera);
    Simulation_RestorePickingCamera();
    if (camera.valid && camera.scene == SceneFlag && camera.world == gMapManager.GetCurrentMap())
        ApplyPose(camera);
    { RenderProfile::InterpolationScope measured(RenderProfile::InterpolationWork::Apply);
      RenderInterpolation_Begin(TimeRemain); }
}

void Simulation_EndRender()
{
    LooseWingVisuals_EndRender();
    { RenderProfile::InterpolationScope measured(RenderProfile::InterpolationWork::Restore);
      RenderInterpolation_End();
      RenderDerivedState_End(); }
    ApplyPose(renderCamera);
    Simulation_RestorePickingCamera();
}

// CheckGate.cpp
// Entrada a los gates (portales) del mapa.
extern "C" const char* Guild_GetMarkName(int row);
void Terrain_BeginBufferedPass();

// El rango de guild pide C1 plano (Encrypt=0).
extern "C" void GuildCreator_CloseFromResult(void);

// Inventory pool bases — defined in src/HUD_Pass3.cpp.
// Lo usan los llamadores de Inventory_ClickHandler de abajo para recorrer los arrays de grilla correctos.
extern "C" BYTE OffsetInventoryItems[];
extern "C" BOOL ChaosBoxRequestClose(void);
extern "C" BYTE Inventory[];
extern "C" BYTE ShopItems[];   // pool dedicado de la tienda
extern "C" BYTE OffsetTradeItems[];
extern "C" BYTE OffsetWarehouseItems[];
extern "C" BYTE OffsetMixItems[];

// IDA: CheckGate (0x004AC140)
void __cdecl CheckGate(void)
{
    if (!GateAttribute || !Hero || !CharacterAttribute)
        return;

    const BYTE* const gates = reinterpret_cast<const BYTE*>(GateAttribute);
    BYTE* const hero = (BYTE*)Hero;
    const WORD& level = *(WORD*)((BYTE*)CharacterAttribute + 14);

    for (int gateIndex = 0; gateIndex < 100; ++gateIndex) {
        const BYTE* const gate = gates + gateIndex * 9; // IDA: GateAttribute + 9*i
        if (gate[0] != 1 || gate[1] != (BYTE)gMapManager.GetCurrentMap())
            continue;
        const int heroX = *(const int*)&((CHARACTER*)(uintptr_t)(hero))->PositionX;
        const int heroY = *(const int*)&((CHARACTER*)(uintptr_t)(hero))->PositionY;
        if (heroX < gate[2] || heroY < gate[3] || heroX > gate[4] || heroY > gate[5])
            continue;
        if (InputCooldownTicks != 0 || hero[EntityOffset(773)] != 0)          // LoadingWorld
            continue;

        // DESVIACION (Fase 5): con gates del server el nivel viene en 16 bits.
        unsigned int requiredLevel = (unsigned int)gContentCatalog.GetGateLevel(gateIndex, gate[8]);
        if ((hero[EntityOffset(444)] & 7) == 3) // Magic Gladiator: dos tercios.
            requiredLevel = (requiredLevel * 2) / 3;

        // El gate 28 no entra a la rama comun si no llega al nivel.
        if (gateIndex == 28 && level < requiredLevel)
            continue;

        // Atlans/Tarkan: no con Uniria/Dinorant equipado o agarrado.
        if ((gateIndex >= 45 && gateIndex <= 49) ||
            (gateIndex >= 55 && gateIndex <= 56)) {
            const WORD helper = (WORD)ItemBehaviorType(*(const short*)((const BYTE*)CharacterMachine + 1080));
            const WORD picked = (WORD)ItemBehaviorType(*(const short*)PickedItemData);
            if ((helper >= 418 && helper <= 419) ||
                (ItemPickedFlag > 0 && picked >= 418 && picked <= 419)) {
                UIChatLogWindow_AddText("", GlobalText[261], 2);
                continue;
            }
        }

        // Icarus (62..65): alas (384..390) o Dinorant (419); la Uniria no.
        if (gateIndex >= 62 && gateIndex <= 65) {
            const WORD wings = (WORD)ItemBehaviorType(*(const short*)((const BYTE*)CharacterMachine + 1012));
            const WORD helper = (WORD)ItemBehaviorType(*(const short*)((const BYTE*)CharacterMachine + 1080));
            if ((wings < 384 || wings > 390) && helper != 419) {
                UIChatLogWindow_AddText("", GlobalText[263], 2);
                if (level < requiredLevel) {
                    char levelMessage[100];
                    Platform::TextFormatSecure(levelMessage, GlobalText[350], requiredLevel);
                    UIChatLogWindow_AddText("", levelMessage, 2);
                }
                continue;
            }
            if (helper == 418) {
                UIChatLogWindow_AddText("", GlobalText[569], 2);
                continue;
            }
        }

        if (level < requiredLevel) {
            InputCooldownTicks = 50;                                  // LoadingWorld
            char message[100];
            Platform::TextFormatSecure(message, GlobalText[350], requiredLevel);
            UIChatLogWindow_AddText("", message, 2);
            continue;
        }

        InputCooldownTicks = 9999999;                                 // LoadingWorld
        if (Teleport || NpcDialogActiveFlag || Platform::GetTimer().Ticks() - NpcKeepaliveTick < 3000) {
            NpcDialogActiveFlag = 0;
            InputCooldownTicks = 0;
            continue;
        }

        if (gateIndex == 0)
            Teleport = 1;                                   // Teleport

        const BYTE packet[6] = { 0xC1, 0x06, 0x1C, (BYTE)gateIndex, 0, 0 };
        gNetwork.Send(packet, sizeof(packet));

        SelectedItem = -1;
        SelectedNpc = -1;
        SelectedCharacter = -1;
        SelectedOperate = -1;
        Attacking = -1;                                      // Attacking
        NpcDialogActiveFlag = 1;
        MoveStepCounter = 0;
    }
}

extern "C" int __cdecl GetScreenWidth(void);
extern "C" void Net_SendNpcTalkClose(void);
extern "C" BOOL ChaosBoxRequestClose(void);

static bool HUD_IsQuestPanelOpenRuntime(void);
static bool HUD_IsGoldenArcherPanelRuntime(void);
static bool HUD_IsInventoryFamilyActive(void);
extern "C" int g_nGuildMemberCount;
static bool HUD_IsAnyRightPanelOpen(void);
static bool HUD_IsGuildCreationRuntime(void);
static bool HUD_IsGuildListRuntime(void);
static bool HUD_IsCharacterInfoRuntime(void);

// Bottom-bar HUD button hit-test.
// Los rectángulos son los mismos que usan los tooltips de hover y el
// resaltado de "panel abierto" en HUD_Pass5.cpp. Con un LButton release (no
// drag), toggles the corresponding panel flag.
//
// Gated by:
//   - sólo en estado in-game (SceneFlag == 5)
//   - released-click signal (MouseLButtonPop) so holding doesn't repeat
//   - limpiar MouseLButtonPop después de consumirlo, para que otra parte de la UI no lo maneje dos veces
//
// En el binario 0.97k original esto estaba inline dentro del ruido anti-tamper de
// sub_004B82xx; acá lo reimplementamos limpio.
//
// `MouseOnWindow` (IDA Player_InputTick:416,566 + sub_402F40:9) es un solo
// global del binario, 0x07D78094 (= MouseOnWindowFlag): se setea cada frame si el
// mouse está sobre algún panel de UI abierto y gatea el GroundClick, para que
// clickear adentro de un panel no haga caminar al jugador. Lo escribe
// CheckInventory (sub_4E6550) con los seis rects de panel; g_MouseOnWindow es
// un alias.
#define g_MouseOnWindow MouseOnWindowFlag

// IDA `Attacking` — estado del auto-ataque: -1 = ninguno, 1 = ataque iniciado
// desde Player_InputTick (L942), 2 = desde Attack (0x49CBF0 L1323).
// Lo resetean a -1 InitGame, ReceiveTeleport, CheckGate y varios paths de
// Attack. Con -1 (el default) el head-tracking hacia el mouse queda ACTIVO,
// que es el comportamiento normal fuera de combate.
// IDA `Attacking` vive en 0x00559C58 = Attacking (lo escriben InitGame,
// Player_InputTick L942 y Attack 0x49CBF0).  `g_Attacking` era una copia
// paralela que nadie escribia; se deja como alias de lectura para no romper
// declaraciones externas.
#define g_Attacking Attacking

// El ChatListBox publica su propio hit-test acá (definido en
// src/ChatListBox.cpp). Su tick corre ANTES que esta función dentro del
// mismo frame, así que el latch está fresco. Sin esto, clickear dentro del
// recuadro del chat mandaría a caminar al personaje.
extern "C" int g_ChatLB_MouseOnWindow;

// Resetea y puebla MouseOnWindow al inicio del frame. La llama Player_InputTick.
static void MouseOnWindow_Update(void)
{
    // Sin reset: el valor del frame lo fija `Game_CharSelectTick` (IDA L298,
    // `MouseOnWindow = MouseY > 431`) y a partir de ahi los productores solo
    // SUMAN -- este, `sub_4E6550` y el widget de chat.  El reset que habia aca
    // borraba el aporte de los paneles si corria despues de CheckInventory.

    int mx = (int)MouseX;
    int my = (int)MouseY;

    if (g_ChatLB_MouseOnWindow) { g_MouseOnWindow = 1; return; }

    // El selector local de Chaos (ErrorMessage 143) es un modal de 213x210;
    // el original bloquea el click de mundo mientras está presente.  Sin este
    // gate, sus botones pueden atravesar hacia los paneles o el mapa.
    if (InGameUiState == 143 &&
        mx >= 213 && mx < 426 && my >= 120 && my < 330) {
        g_MouseOnWindow = 1;
        return;
    }

    // IDA: RenderErrorMessage dibuja los modales 126/152 desde (213,60)
    // hasta (426,124), incluidos el campo de Personal Code y sus botones.
    // Ese diálogo es modal: su click no puede seguir al recorrido de mundo.
    if ((InGameUiState == 126 || InGameUiState == 152) &&
        mx >= 213 && mx < 426 && my >= 60 && my < 124) {
        g_MouseOnWindow = 1;
        return;
    }

    // Selector de emojis del chat (su grilla se abre sobre el mundo).
    if (EmojiPicker::Contains(mx, my)) { g_MouseOnWindow = 1; return; }
    if (EmoteMenu::Contains(mx, my)) { g_MouseOnWindow = 1; return; }

    // Bottom HUD (y >= 432) — per IDA Game_CharSelectTick:298.
    if (my >= 432) { g_MouseOnWindow = 1; return; }

    // Top quick buttons / small HUD icons rendered by Render_QuickButtons.
    if (HUD_IsGuildCreationRuntime()) {
        // IDA: estos rectángulos comparten el origen guardado por
        // RenderGuildCreation. El port ya no usa Inventory[32] para ese
        // scratch, porque dicho slot pertenece al pool de tienda.
        int btnX = (int)((float)g_GuildCreatorScratchX + 20.0f);
        int btnY = (int)((float)g_GuildCreatorScratchY + 350.0f);
        if (mx >= btnX && mx < btnX + 70 && my >= btnY && my < btnY + 21) {
            g_MouseOnWindow = 1; return;
        }
        // IDA `sub_4E4760` L446 (igual que el render): el segundo botón va en
        // [origin+100, origin+170).
        btnX = (int)((float)g_GuildCreatorScratchX + 100.0f);
        if (mx >= btnX && mx < btnX + 70 && my >= btnY && my < btnY + 21) {
            g_MouseOnWindow = 1; return;
        }
    }

    if (HUD_IsGuildListRuntime()) {
        int iconX = (int)((float)GuildListStartXStorage + 25.0f);
        int iconY = (int)((float)GuildListStartYStorage + 395.0f);
        if (mx >= iconX && mx < iconX + 24 && my >= iconY && my < iconY + 24) {
            g_MouseOnWindow = 1; return;
        }
    }

    if (HUD_IsCharacterInfoRuntime()) {
        int iconX = (int)CharacterInfoStartXStorage + 25;
        int iconY = (int)CharacterInfoStartYStorage + 395;
        if (mx >= iconX && mx < iconX + 24 && my >= iconY && my < iconY + 24) {
            g_MouseOnWindow = 1; return;
        }
    }

    // Skill bar expanded list (cells at y=370..411 cuando ItemSelectMenuFlag=1, el user
    // expandió el menú con click en el icono central): un click en una cell no
    // tiene que caer como move click.
    //
    // Chat_InputTick (corre ANTES) resetea ItemSelectMenuFlag a 0 cuando el user clickea
    // una cell, así que acá se usa un latch del frame anterior para que el click
    // "tail" siga viendo el menú como abierto.
    static char s_lastMenuOpen = 0;
    char menuOpen = (ItemSelectMenuFlag != '\0') ? (char)1 : (char)0;
    if ((menuOpen || s_lastMenuOpen) && my >= 370 && my < 412) {
        // Cell range x es variable por slot count, pero conservadoramente el
        // skill list expandido vive entre x=180..460 (centrado en 320 con ~10
        // slots × 32 px).
        if (mx >= 180 && mx < 460) {
            g_MouseOnWindow = 1;
            s_lastMenuOpen = menuOpen;
            return;
        }
    }
    s_lastMenuOpen = menuOpen;

    // Captura de UI consciente de los paneles. El cliente original usa el mismo helper
    // de "ancho de pantalla" que el HUD para decidir dónde empieza el área de click libre al mundo.
    // That collapses:
    //   inventory only                   -> 450..640
    //   character/party/guild/guild ui  -> 450..640
    //   inventory + side panel pair     -> 260..640
    // en vez de mantener acá una lista paralela de rectángulos.
    if (HUD_IsAnyRightPanelOpen()) {
        int panelStartX = GetScreenWidth();
        const int rightEdge = gWindow.PanelOrigin(Ui::WindowRight);
        if (panelStartX < rightEdge) {
            if (mx >= panelStartX && mx < rightEdge && my >= 0 && my < 433) {
                g_MouseOnWindow = 1; return;
            }
        }
    }
}

// Cola comun de Chat_InputTick (0x4B14F0) al abrir guild/party/personaje y al
// cerrar el inventario, en sus dos versiones (teclas G/P/C/I/V L4921-6414 y
// botones de la barra L1116-2214):
//   TradeOpened      -> cancelar el trade (C3 0x3D)
//   WarehouseOpened  -> con EquipmentItem pendiente no se puede; si no, cerrar
//                       ventanas, devolver el item agarrado y mandar 0x82
//   ChaosMixOpened   -> 0x87 si la caja esta vacia y no hay item agarrado; si
//                       no, aviso 593
//   si no            -> apagar los paneles que no conviven y cerrar ventanas
//                       (CloseInventoryRelatedWindows ya manda el 0x31 de la
//                       tienda, fix del DLL)
// Devuelve false cuando la ventana del NPC no se pudo cerrar (la tecla apaga
enum HudPanelTail { TAIL_GUILD, TAIL_PARTY, TAIL_CHARACTER, TAIL_INVENTORY_CLOSE };
static bool HUD_PanelTail97k(HudPanelTail kind)
{
    extern void __cdecl CloseInventoryRelatedWindows(void);
    if (TradeOpened) {                                     // TradeOpened
        const BYTE pkt[3] = { 0xC1, 0x03, 0x3D };
        gNetwork.Send(pkt, sizeof(pkt));
        return true;
    }
    if (WarehouseOpened) {                                     // WarehouseOpened
        if (ItemMoveInFlightFlag) return false;                     // EquipmentItem
        InventoryOpened = 0;                                   // InventoryOpened
        CloseInventoryRelatedWindows();
        if ((int)ItemPickedFlag > 0) Item_ReturnPickedItem();
        const BYTE pkt[3] = { 0xC1, 0x03, 0x82 };
        gNetwork.SendC1(pkt, sizeof(pkt));
        return true;
    }
    if (ChaosMixOpened)                                       // ChaosMixOpened
        return ChaosBoxRequestClose() != FALSE;             // aviso 593 incluido
    switch (kind) {
    case TAIL_GUILD:     InventoryOpened = 0; CharacterOpened = 0; break;
    case TAIL_PARTY:     InventoryOpened = 0; TradeOpened = 0; CharacterOpened = 0; break;
    case TAIL_CHARACTER: GuildOpened = 0; PartyOpened = 0; break;
    case TAIL_INVENTORY_CLOSE: InventoryOpened = 0; break;
    }
    CloseInventoryRelatedWindows();
    return true;
}

// Botones de la barra inferior.  En el binario esto vive dentro de
// `Chat_InputTick` (0x4B14F0); aca corre desde Player_InputTick, que se ejecuta
// antes de la logica de click al mundo.
//
// Como en IDA: inventario y personaje conviven (por eso GetScreenWidth
// devuelve 260 justo para esa combinacion); el click se toma de
// `MouseLButtonPush` (MouseLButtonPush) y se CONSUME poniendolo en 0, que es lo
// que evita el auto-repeat; y toda la fila se apaga mientras hay un modal.
//
// Rects (IDA L1130, L1455, L1775, L2078):
//   guild      (582..634, 459..477)
//   party      (348..372, 452..476)
//   personaje  (379..403, 452..476)
//   inventario (410..434, 452..476)
extern "C" void HUD_BottomBarButtons_HitTest(void);
void HUD_BottomBarButtons_HitTest(void)
{
    if (SceneFlag != 5) return;          // SceneFlag: only in-game
    if (!IsClickPushed()) return;

    // Gate de IDA L1116-1128: con un modal o el creador de guild abiertos, la
    // fila entera de botones no responde.  (`GuildInputEnable` del original no
    // existe en este arbol; GuildCreatorOpened cubre el mismo estado.)
    if (TradeOpened ||                      // TradeOpened
        GuildCreatorOpened ||                      // GuildCreatorOpened
        InGameUiState == 126 ||               // ErrorMessage: expulsar del guild
        InGameUiState == 152 ||
        _g_bEventChipDialogEnable ||
        ServerDivisionOpened ||                      // g_bServerDivisionEnable
        HUD_IsQuestPanelOpenRuntime())
        return;

    const int mx = (int)MouseX;       // 640-space mouse X
    const int my = (int)MouseY;       // 480-space mouse Y

    // -- Guild --
    if (mx >= 582 && mx < 634 && my >= 459 && my < 477) {
        MouseLButtonPush = 0;                    // MouseLButtonPush = 0
        PartyOpened = 0;                    // PartyOpened = 0
        if (GuildOpened) {                  // GuildOpened
            GuildOpened = 0;
        } else {
            // 0x52 pide Encrypt=0 en HackPacketCheck.txt -> frame C1 plano.
            const BYTE guildListPkt[3] = { 0xC1, 0x03, 0x52 };
            gNetwork.SendC1(guildListPkt, sizeof(guildListPkt));
            g_nGuildMemberCount = -1;
            GuildOpened = 1;
            HUD_PanelTail97k(TAIL_GUILD);
        }
        PlayBuffer(0x19, 0, 0);            // IDA LABEL_123: en las dos ramas
        PlayBuffer(0x1c, 0, 0);
        return;
    }

    // -- Party --
    if (mx >= 348 && mx < 372 && my >= 452 && my < 476) {
        MouseLButtonPush = 0;
        GuildOpened = 0;                    // GuildOpened
        if (PartyOpened) {
            PartyOpened = 0;
            PlayBuffer(0x19, 0, 0);
            PlayBuffer(0x1c, 0, 0);
        } else {
            PartyNumber = 0;
            const BYTE partyListPkt[3] = { 0xC1, 0x03, 0x42 };
            gNetwork.SendC1(partyListPkt, sizeof(partyListPkt));
            PartyOpened = 1;
            HUD_PanelTail97k(TAIL_PARTY);
        }
        return;
    }

    // -- Personaje --
    if (mx >= 379 && mx < 403 && my >= 452 && my < 476) {
        MouseLButtonPush = 0;
        if (CharacterOpened) {                  // CharacterOpened
            CharacterOpened = 0;
            PlayBuffer(0x19, 0, 0);
            PlayBuffer(0x1c, 0, 0);
        } else {
            CharacterOpened = 1;
            HUD_PanelTail97k(TAIL_CHARACTER);
        }
        return;
    }

    // -- Inventario --
    if (mx >= 410 && mx < 434 && my >= 452 && my < 476) {
        MouseLButtonPush = 0;
        if (!InventoryOpened) {                 // InventoryOpened
            InventoryOpened = 1;
            GuildOpened = 0;                // GuildOpened = 0
            PartyOpened = 0;                // PartyOpened = 0
        } else {
            HUD_PanelTail97k(TAIL_INVENTORY_CLOSE);
        }
        return;
    }
}

// Hotkeys de UI por frame para el HUD in-game (C/V/I).
// En el binario 0.97k original, los botones de la barra inferior (y estos
// atajos de teclado) invierten los flags de un byte DAT_07eaa11x que gatean cada
// bloque de render del HUD. La rutina dedicada que hacía esto estaba enterrada en
// 0x004B8xxx anti-tamper hash-table noise; this clean reimplementation
// cubre el mismo comportamiento observable para el usuario.
//
// Se suprime mientras haya algún modo de entrada de texto activo (chat, IME, texto de login)
// para que tipear letras en el chat no invierta paneles sin querer.
// Guard defensivo: GuildInputEnable/d71 (ChatMode/IME) aparecen corrompidos a
// 0xFF poco después de abrir el inventario (escritor no encontrado); se clampea
// a 0 cualquier valor fuera de {0,1} y se loguean las primeras ocurrencias.
extern char g_PadBeforeChatMode[64];
extern char g_PadAfterChatMode[64];
static void ClampChatModeIME(const char* tag)
{
    static int s_logs = 0;
    BYTE chat = (BYTE)GuildInputEnable;
    BYTE ime  = (BYTE)ImeModeFlag;
    if (chat > 1 || ime > 1) {
        if (s_logs < 8) {
            s_logs++;
        }
        if (chat > 1) GuildInputEnable = 0;
        if (ime  > 1) ImeModeFlag = 0;
    }

    // Detector de la transición 0→1 de ChatMode: el clamp de arriba sólo atrapa
    // valores >1, pero un `1` espurio abre la caja de chat/whisper con un carácter
    // suelto. Se loguea el punto del frame donde se encendió para ubicar al escritor.
    {
        static BYTE s_prevChat = 0;
        BYTE now = (BYTE)GuildInputEnable;
        if (now == 1 && s_prevChat == 0) {
            static int s_onLogs = 0;
            if (s_onLogs < 12) {
                s_onLogs++;
            }
        }
        s_prevChat = now;
    }
}

// Alias público para que otras unidades de traducción puedan llamar al bisect.
extern "C" void Bisect_ChatMode(const char* tag) { ClampChatModeIME(tag); }

static bool HUD_IsQuestPanelOpenRuntime(void)
{
    return (g_csQuest != 0) &&
           (*(char*)((uintptr_t)g_csQuest + 0x1c87f) != 0);
}

static bool HUD_IsGoldenArcherPanelRuntime(void)
{
    return (GoldenArcherOpenType != 0 && GoldenArcherOpenType != 3);
}

static bool HUD_IsGuildCreationRuntime(void)
{
    return GuildCreatorOpened != 0;
}

static bool HUD_IsGuildListRuntime(void)
{
    return GuildOpened != 0;
}

static bool HUD_IsCharacterInfoRuntime(void)
{
    return CharacterOpened != 0;
}

static bool HUD_IsInventoryFamilyActive(void)
{
    return (InventoryOpened != 0) ||   // InventoryOpened
           (CharacterOpened != 0) ||   // CharacterOpened
           (ShopOpened != 0) ||   // ShopOpened
           (WarehouseOpened != 0) ||   // WarehouseOpened
           (ChaosMixOpened != 0) ||   // ChaosMixOpened
           (TradeOpened != 0) ||   // TradeOpened
           (EventWindowOpened != 0) ||   // EventWindowOpened
           (GuildCreatorOpened != 0) ||   // GuildCreatorOpened
           HUD_IsGoldenArcherPanelRuntime() ||
           (ServerDivisionOpened != 0) ||   // ServerDivisionOpened
           HUD_IsQuestPanelOpenRuntime();
}

static bool HUD_IsAnyRightPanelOpen(void)
{
    return HUD_IsInventoryFamilyActive() ||
           (PartyOpened != 0) ||   // PartyOpened
           (GuildOpened != 0) ||   // GuildOpened
           gEventTimer.IsOpen();    // DESVIACION: panel H
}

// DESVIACION (MU 5.2 NewUIHotKey.cpp, DLL Controller.cpp): Espacio levanta el
// primer item visible a menos de 300 unidades del héroe.  Como en el 5.2, se
// pide directo (g_bAutoGetItem) en vez de caminar hasta él; el DLL no lo hace
// y sólo funcionaba con el item al lado.
extern bool g_bAutoGetItem;
static void HUD_PickUpNearestItem(void)
{
    if (!Hero || (int)ItemPickedFlag > 0) return;                 // item en el cursor
    if ((int)MouseX >= GetScreenWidth() || (int)MouseY >= 429) return;
    const float heroX = *(const float*)(Hero + 16);
    const float heroY = *(const float*)(Hero + 20);
    for (int i = 0; i < 1000; ++i) {
        const BYTE* item = &GroundItemPool[0] + (size_t)i * GROUND_ITEM_STRIDE;
        if (!item[72] || !item[72 + EntityOffset(0x160)]) continue;                   // vivo y visible
        const float dx = *(const float*)(item + 88) - heroX;
        const float dy = *(const float*)(item + 92) - heroY;
        if (dx * dx + dy * dy >= 300.0f * 300.0f) continue;
        *(unsigned char*)&((CHARACTER*)(uintptr_t)(Hero))->MovementType = 1;                     // MOVEMENT_GET
        ItemKey = (DWORD)i;
        TargetX = (DWORD)(int)(*(const float*)(item + 88) / 100.0f);
        TargetY = (DWORD)(int)(*(const float*)(item + 92) / 100.0f);
        g_bAutoGetItem = true;
        Action((intptr_t)Hero, (intptr_t)Hero);
        g_bAutoGetItem = false;
        *(unsigned char*)&((CHARACTER*)(uintptr_t)(Hero))->MovementType = 0;
        return;
    }
}

static void HUD_HotkeyTick(void)
{
    ClampChatModeIME("HKT_enter");
    // DESVIACION: consumir también los atajos bloqueados por texto o paneles;
    // una letra escrita no debe quedar pendiente hasta cerrar ese contexto.
    // Cada llamada a Key_IsJustPressed tiene efectos secundarios de detección por flanco, así que
    // capturamos los resultados antes de combinarlos (V o I invierten el inventario).
    int kC = PressKey(0x43); // 'C'  Character info
    int kV = PressKey(0x56); // 'V'  Inventory (alt)
    int kI = PressKey(0x49); // 'I'  Inventory
    int kG = PressKey(0x47); // 'G'  Guild
    int kP = PressKey(0x50); // 'P'  Party
    int kH = PressKey('H');
    int kM = PressKey('M');
    int kTab = PressKey(VK_TAB);
    int kSpace = PressKey(VK_SPACE);
    int kF10 = PressKey(VK_F10);
    int kF11 = PressKey(VK_F11);

    if (GuildInputEnable != '\0') return;  // g_ChatMode
    if (InputEnable != '\0') return;  // g_TextMode (login / dialog text)
    if (ImeModeFlag != '\0') return;  // g_IME_Mode
    // IDA Chat_InputTick L3976-3985: ANTES de mirar cualquier hotkey de panel,
    // el original corta la funcion entera con esta lista:
    //
    //   TradeOpened || GuildCreatorOpened || GuildInputEnable
    //   || ErrorMessage == 126 || ErrorMessage == 152
    //   || g_bEventChipDialogEnable
    //   || *(BYTE*)(g_csQuest + 116863) == 1
    //   || g_bServerDivisionEnable
    //
    // Con g_bEventChipDialogEnable (Golden Archer) abierto, la V dibujaría el
    // inventario encima del panel (los dos van a x=450) y al cerrarlo
    // CloseInventoryRelatedWindows limpiaría el flag sin avisarle al server, que
    // después rechaza /move. Con el gate, esa ventana solo se cierra por su X o
    // caminando, que son los caminos que mandan el 0x31.
    if (TradeOpened ||                      // TradeOpened
        GuildCreatorOpened ||                      // GuildCreatorOpened
        InGameUiState == 126 ||               // ErrorMessage: expulsar del guild
        InGameUiState == 152 ||
        _g_bEventChipDialogEnable ||         // Golden Archer / chip de evento
        ServerDivisionOpened ||                      // g_bServerDivisionEnable
        HUD_IsQuestPanelOpenRuntime())
        return;

    // DESVIACION (DLL Controller.cpp): H abre los horarios recibidos del server.
    if (kH) gEventTimer.Toggle();
    // DESVIACION (DLL Controller.cpp): menú M con destinos recibidos del server.
    if (kM) gMoveList.Toggle();
    // DESVIACION (DLL Controller.cpp): Tab abre el mapa.
    if (kTab) gMiniMap.Toggle();
    // DESVIACION (MU 5.2): Espacio levanta el primer ítem cercano.
    if (kSpace) HUD_PickUpNearestItem();
    // DESVIACION (DLL Controller.cpp): F10 activa la cámara 3D, F11 la restaura.
    if (kF10) gCamera3D.Toggle();
    if (kF11) gCamera3D.Restore();

    // IDA Chat_InputTick L4921-6414.  Al abrir con tecla, si la ventana del
    // NPC no se pudo cerrar (baul con EquipmentItem, Chaos con items) el panel
    // queda cerrado.  Los sonidos 25/28 salen al cerrar y al abrir el
    // inventario.
    if (kG) {
        PartyOpened = 0;                    // PartyOpened
        if (GuildOpened) {
            GuildOpened = 0;
            PlayBuffer(0x19, 0, 0);
            PlayBuffer(0x1c, 0, 0);
        } else {
            // 0x52: Encrypt=0 en HackPacketCheck.txt -> C1 plano.
            const BYTE guildListPkt[3] = { 0xC1, 0x03, 0x52 };
            gNetwork.SendC1(guildListPkt, sizeof(guildListPkt));
            g_nGuildMemberCount = -1;
            GuildOpened = 1;
            if (!HUD_PanelTail97k(TAIL_GUILD)) GuildOpened = 0;
        }
    }
    if (kP) {
        GuildOpened = 0;                    // GuildOpened
        if (PartyOpened) {
            PartyOpened = 0;
            PlayBuffer(0x19, 0, 0);
            PlayBuffer(0x1c, 0, 0);
        } else {
            PartyNumber = 0;
            const BYTE partyListPkt[3] = { 0xC1, 0x03, 0x42 };
            gNetwork.SendC1(partyListPkt, sizeof(partyListPkt));
            PartyOpened = 1;
            if (!HUD_PanelTail97k(TAIL_PARTY)) PartyOpened = 0;
        }
    }
    if (kC) {
        if (CharacterOpened) {
            CharacterOpened = 0;
            PlayBuffer(0x19, 0, 0);
            PlayBuffer(0x1c, 0, 0);
        } else {
            CharacterOpened = 1;
            if (!HUD_PanelTail97k(TAIL_CHARACTER)) CharacterOpened = 0;
        }
    }
    if (kV || kI) {
        if (!InventoryOpened) {                 // InventoryOpened
            TradeOpened = 0;                // IDA: TradeOpened = 0 al abrir
            InventoryOpened = 1;
            GuildOpened = 0;                // GuildOpened
            PartyOpened = 0;                // PartyOpened
            PlayBuffer(0x19, 0, 0);
            PlayBuffer(0x1c, 0, 0);
        } else {
            HUD_PanelTail97k(TAIL_INVENTORY_CLOSE);
        }
    }
}

// IDA: Player_InputTick — Player_InputTick (0x004acef0, 1688 lines)
//
// Procesador de input del jugador por frame. Se llama desde el camino de render del HUD/UI en cada frame.
// Responsibilities:
//   1. Cooldown gate (InputCooldownTicks must be <= 0x1e)
//   2. Second-password auto-fill from hover entity name
//   3. Camera update + facing angle packet [0xC1][0x18][0x66]
//   4. Sub-tick via CheckGate
//   5. Movement debounce (MoveDebounceCounter >= MouseUpdateTimeMax and !MoveLockFlag)
//   6. Animation state exit: swimming, normal walk, cancel
//   7. Click sobre mob/jugador (SelectedCharacter): pathfind + Combat_SendMovePathPacket
//   8. Click sobre NPC (SelectedNpc): pathfind alternativo
//   9. Click sobre objeto especial (SelectedOperate): pathfind + lookup de entity_type
//  10. Click en suelo (ray cast RenderTerrain + RenderTerrainTile): chequeo de terreno + pathfind
//  11. Actualización de estado de entidad: Combat_DispatchHeroSkillAttack
//  12. Atributo de terreno bajo el cursor → WorldMapType
//
// Los bloques de ofuscación por HashTable repartidos por la función (~70 % del código) se omiten
// (ver docs/analisis/hashtable-anti-tamper.md del tag 0.97.21).
//
// Key globals:
//   Hero          — local player entity ptr
//   CharactersClient          — entity array base (stride 0x394)
//   CharacterMachinePtr          — g_CharData (XOR-encoded char-select data block)
//   WorldTime          — frame counter (float-compatible tick)
//   DeltaTimeScale         — speed scale (dt multiplier)
//   FacingDtMax         — max facing dt threshold
//   0.7f         — min entity speed for facing packet
//   MouseUpdateTimeMax          — movement debounce threshold
//   MoveDebounceCounter          — movement debounce counter
//   MoveStepCounter          — contador de pasos (tiene que ser > 0x27 para el facing)
//   SelectedCharacter          — hover mob/player entity index
//   SelectedNpc          — hover NPC entity index
//   SelectedOperate          — hover special-object index
//   SelectedItem          — hover ground item index
//   SpecialObjPtrTable          — special-object entity pointer table (stride 3*int)
//
// Packet formats (all XOR-encoded before send):
//   Facing:       [0xC1][0x07][0x0F] + encoded direction byte
//   Walk/swim:    [0xC1][0x11] + grid_x,grid_y

// Paquete ya enmarcado (chain-XOR aplicado): lo manda CNetwork.
static void SendPacket(const char *buf, unsigned int len)
{
    gNetwork.SendRaw(buf, (int)len);
}

// IDA: Player_InputTick
void __cdecl Player_ProcessInput(void)
{
    // El procesamiento de hotkeys de UI va PRIMERO, para que los toggles funcionen
    // incluso cuando los gates de abajo saldrían temprano (p.ej. durante un cooldown).
    HUD_HotkeyTick();
    // Poblar el flag MouseOnWindow (per IDA) ANTES de la lógica de GroundClick,
    // así clickear adentro de un panel no hace caminar al jugador.
    MouseOnWindow_Update();
    // MouseOnWindowFlag y g_MouseOnWindow son la misma memoria (la escribe
    // CheckInventory por los paneles): no copiar uno en el otro acá.
    // Los botones de la barra inferior se atienden desde `Chat_InputTick`
    // (0x4B14F0), que es donde los tiene el binario.

    // ── Guard: entity visibility / renderable flag ─────────────────────────────
    if (*(static_cast<const char*>(Hero) + EntityOffset(0x2fd)) != '\0')
        return;

    // ── LoadingWorld cooldown ────────────────────────────────────────────────
    // IDA 0.97K Player_InputTick @ 0x004ACF9B..0x004AD04D: once per input
    // tick, LoadingWorld is decremented while positive, then the resulting
    // value is compared with 30. CheckGate @ 0x004AC140 subsequently requires
    // this same global to be exactly zero.  Omitting the decrement left the
    // value written by ReceiveTeleport (30) permanently nonzero, preventing
    // every subsequent automatic map gate from ever sending C3:06:1C.
    if (InputCooldownTicks > 0)
        --InputCooldownTicks;

    if (InputCooldownTicks > 0x1e)
        return;

    // ── Second-password auto-fill from hover entity name ──────────────────────
    // Si el modo de segunda contraseña está activo, la entidad bajo el mouse está muerta y el índice de hover es válido:
    //   copy entity name (entity+0x1c1) to password buffer PasswordInputBuffer,
    //   después poner en cero y volver a copiar vía el buffer intermedio ChatHistoryBuffer.
    if (InputEnable != '\0'
        && *(static_cast<const char*>(Hero) + EntityOffset(0x34e)) != '\0'
        && SelectedCharacter != -1
        && MouseRButtonPush != '\0')
    {
        unsigned char *hoverEntity = (unsigned char*)(CharactersClient + SelectedCharacter * CHARACTER_STRIDE);
        const unsigned char *nameSrc = (const unsigned char*)EntityName::Get(hoverEntity);

        // Copy name into password buffer
        memcpy(PasswordInputBuffer, nameSrc, 0x40);

        // El slot del historial es ChatHistoryIndex (0..4), NO SelectedCharacter.
        // IDA Player_InputTick L344-349:
        //     v11 = ChatHistoryIndex;
        //     v12 = &ChatHistoryBuffer[256 * v11];
        int histSlot = (int)ChatHistoryIndex;
        if (histSlot < 0 || histSlot > 4) histSlot = 0;
        memcpy((void*)(ChatHistoryBuffer + histSlot * 0x100), nameSrc, 0x40);

        // Pone en cero el buffer de contraseña y después copia de vuelta desde el slot preparado
        memset(PasswordInputBuffer, 0, 0x40 * sizeof(DWORD));
        memcpy(PasswordInputBuffer, (void*)(ChatHistoryBuffer + histSlot * 0x100), 0x40);

        // Setea el largo de la contraseña y dispara el BGM 0x19
        InputLength1 = (DWORD)strlen((char*)PasswordInputBuffer);
        PlayBuffer(0x19, 0, 0);
    }

    // ── Head-tracking hacia el mouse (IDA Player_InputTick L353-385) ──────
    //
    // Layout de la entidad, confirmado con la struct de MU 5.2 (`w_ObjectInfo.h`):
    //     +28 Angle[3]      +40 HeadAngle[3]      +52 HeadTargetAngle[3]
    bool bHeadTrackActive = false;
    float fHalfScreenW = 320.0f;
    {
        unsigned char* ent = (unsigned char*)Hero;
        if (ent) {
            // En pantalla ancha el mundo ocupa toda la ventana: su centro es 320.
            fHalfScreenW = gWindow.IsWide() ? 320.0f : (float)(GetScreenWidth() / 2);
            const float mouseX = (float)(int)MouseX;
            const float mouseY = (float)(int)MouseY;

            // Ángulo del mouse respecto del centro del viewport, llevado al marco
            // del cuerpo y clampeado a [120, 240]: la cabeza sólo gira ~±60°.
            const float angMouse = CreateAngle(fHalfScreenW, 180.0f, mouseX, mouseY);
            int v16 = (int)((int)(angMouse + AsCharacter(ent)->Object.Angle[2]) + 315) % 360;
            if (v16 >= 120) { if (v16 > 240) v16 = 240; }
            else            { v16 = 120; }

            *(DWORD *)&AsCharacter(ent)->Object.HeadTargetAngle[2] = 0;                          // HeadTargetAngle[2]

            // IDA L374: el tracking se apaga durante el auto-ataque y con la
            // animación de muerte (62).
            if ((AutoAttackFlag == 0 || g_Attacking == -1 || gMapManager.GetCurrentMap() == 6)
                && AsCharacter(ent)->Object.CurrentAction != 62)
            {
                bHeadTrackActive = true;
                AsCharacter(ent)->Object.HeadTargetAngle[0] = (float)((v16 + 180) % 360);   // yaw
                AsCharacter(ent)->Object.HeadTargetAngle[1] = (float)(180 - (int)MouseY) * 0.050000001f; // pitch
            }
            else
            {
                *(DWORD *)&AsCharacter(ent)->Object.HeadTargetAngle[0] = 0;
                *(DWORD *)&AsCharacter(ent)->Object.HeadTargetAngle[1] = 0;
            }
        }
    }

    // ── Sub-tick (handles animation transitions etc.) ────────────────────────
    CheckGate();

    // ── WALKER (corre cada tick, INDEPENDIENTE de gates) ─────────────────────
    // Va fuera del gate de debounce `bec <= d28` (que se setea a `wpCount*3+4` en
    // cada envío de camino) y ARRIBA del gate `MouseOnWindowFlag` (hover sobre la skill
    // bar): el walker se ejecuta SIEMPRE; solo el envío de packets y el
    // procesamiento de clicks nuevos van gateados.
    {
        unsigned char *ent = (unsigned char*)Hero;
        if (*(unsigned char*)(ent + 0x78) & 0x20) {
            SetPlayerStop(AsCharacter(ent));
        } else {
            // El chequeo isIdle va ANTES de SetPlayerWalk: si está idle (sin path activo)
            // no hay que setear la acción de caminar cada frame (resetearía el frame
            // counter de la animación).
            // IDA gatea todo este walker con Hero+748. Los contadores de waypoint
            // son internos a MovePath y no hay que usarlos para enganchar la posición
            // de mundo mientras el runner de camino está inactivo.
            bool isIdle = (AsCharacter(ent)->Movement == 0);
            if (!isIdle) {
                SetPlayerWalk(AsCharacter(ent));
            }
            if (!isIdle) {
                unsigned int moveOk = Entity_AdvancePath(ent, '\x01');
                if ((char)moveOk == '\0') {
                    MoveCharacterPosition(AsCharacter(ent));
                } else {
                    // Al llegar al destino se resetean wp_count + cur_wp para que isIdle sea true
                    // en el frame siguiente.
                    AsCharacter(ent)->PathCurrent = 0;   // cur_wp
                    AsCharacter(ent)->PathSubstep = 0;   // substep
                    AsCharacter(ent)->PathNum = 0;   // wp_count
                    AsCharacter(ent)->JumpTime = 0;   // move_pending:
                    // sin esto isIdle queda false → walker sigue ejecutando
                    // SetPlayerWalk cada frame → action=walk persistente.
                    AsCharacter(ent)->Movement = 0;
                    // IDA Player_InputTick L399: `*(_BYTE *)(v0 + 748) = 0;`
                    // Es la UNICA escritura a +748 que tiene esa funcion en el
                    // binario: sin ella el walker nunca se apaga.
                    AsCharacter(ent)->Movement = 0;
                    SetPlayerStop(AsCharacter(ent));
                    // IDA L401: `dword_7E11DBC = (std::int64_t)*(float *)(v0 + 36);`
                    // — es el FACING del héroe, no un timestamp.
                    FacingAngle = (int)AsCharacter(ent)->Object.Angle[2];
                    MoveStepCounter = 0;
                    // IDA L397-403: al terminar el camino, Action(c, c) con
                    // la cola que haya (0 = nada).  El port despachaba por
                    // tipo de cola con atajos propios (talk directo, pickup,
                    // solo ataque) y dejaba la cola 4 a un tick secundario.
                    Action((intptr_t)ent, (intptr_t)ent);
                }
            }
            else
            {
                // ── Rotación del cuerpo hacia el mouse (IDA L419-440) ────────
                // Sólo cuando el héroe está PARADO (sin path activo) — por eso
                // vive en el `else` de `isIdle`, igual que el binario, que lo
                // pone en el `else if (!EditFlag)` del walker.
                //
                // El cuerpo no sigue al mouse de forma continua: se compara el
                // OCTANTE (360/8 = 45°, de ahí el * 1/45 = 0.022222223) del
                // facing actual contra el del mouse, y sólo si cambió se rota.
                // Además espera 40 ticks (~1.6 s a 25 fps) entre rotaciones.
                ++MoveStepCounter;
                if (MoveStepCounter >= 40 && !g_MouseOnWindow && !AsCharacter(ent)->Dead)
                {
                    const BYTE act = AsCharacter(ent)->Object.CurrentAction;
                    // 139/140/133/135 = animaciones de gate/teleport: no rotar.
                    // DESVIACION: tampoco rota durante un gesto (68..73 de 5.2,
                    // 93..124 y las acciones propias >= 141). En 5.2 y en IDA sí
                    // rota, y el [C1][05][18][dir][102] que manda corta el gesto
                    // en los demas jugadores (102 = SetPlayerStop), cosa muy visible
                    // con el Dance. Un gesto dura hasta que termina o se cancela
                    // caminando.
                    const bool inGesture = (act >= 68 && act <= 73) || (act >= 93 && act <= 124) || act >= 141;
                    if (act != 139 && act != 140 && act != 133 && act != 135 && !inGesture
                        && bHeadTrackActive && !AsCharacter(ent)->SkillStage)
                    {
                        MoveStepCounter = 0;
                        const float mouseX = (float)(int)MouseX;
                        const float mouseY = (float)(int)MouseY;
                        const int   angToMouse =
                            (int)CreateAngle(mouseX, mouseY, fHalfScreenW, 180.0f);

                        const float curFacing = AsCharacter(ent)->Object.Angle[2];
                        const int   curOct = (int)((curFacing + 22.5f) * 0.022222223f + 1.0f) & 7;

                        FacingAngle = (405 - angToMouse) % 360;
                        const float newFacing = (float)FacingAngle;
                        const int   newOct = (int)((newFacing + 22.5f) * 0.022222223f + 1.0f) & 7;

                        if (curOct != newOct) {
                            AsCharacter(ent)->Object.Angle[2] = newFacing;
                            // IDA L440-470: avisa el giro con PMSG_ACTION_RECV
                            // [C1][05][18][dir][102]; sin esto los demás
                            // jugadores no ven hacia dónde mira el héroe parado.
                            BYTE pkt[5] = { 0xC1, 0x05, 0x18, (BYTE)newOct, 102 };
                            gNetwork.SendC1(pkt, sizeof(pkt));
                        }
                    }
                }
            }
        }
    }

    // ── obsolete inline mini-attack disabled below ──────────────────────────
    #if 0
    {
        unsigned char *ent = (unsigned char*)Hero;
        if (ent && AsCharacter(ent)->MovementType == 3 && AsCharacter(ent)->PathNum == 0) {
            int targetIdx = (int)HoverTargetIndex;
            if (targetIdx >= 0 && targetIdx < 400) {
                unsigned char *tgt = (unsigned char*)(CharactersClient + (uintptr_t)targetIdx * CHARACTER_STRIDE);
                if (AsCharacter(tgt)->Object.Live != 0 && AsCharacter(tgt)->SafeZone == 0) {
                    int hxg = (int)AsCharacter(ent)->PositionX;
                    int hyg = (int)AsCharacter(ent)->PositionY;
                    int txg = (int)AsCharacter(tgt)->PositionX;
                    int tyg = (int)AsCharacter(tgt)->PositionY;
                    int dx = (hxg - txg < 0) ? -(hxg - txg) : (hxg - txg);
                    int dy = (hyg - tyg < 0) ? -(hyg - tyg) : (hyg - tyg);
                    int cheb = (dx > dy) ? dx : dy;
                    if (cheb <= 2) {
                        WORD targetId = AsCharacter(tgt)->Key;
                        extern float __cdecl CreateAngle(float, float, float, float);
                        float ex = AsCharacter(ent)->Object.Position[0];
                        float ey = AsCharacter(ent)->Object.Position[1];
                        float ttx = AsCharacter(tgt)->Object.Position[0];
                        float tty = AsCharacter(tgt)->Object.Position[1];
                        float facing = CreateAngle(ex, ey, ttx, tty);
                        AsCharacter(ent)->Object.Angle[2] = facing;
                        int dirCode = ((int)((facing + 22.5f) * (1.0f / 45.0f))) & 7;
                        unsigned char pkt[8];
                        pkt[0] = 0xC1;
                        pkt[1] = 0x07;
                        pkt[2] = 0x15;
                        pkt[3] = (unsigned char)((targetId >> 8) & 0xFF);
                        pkt[4] = (unsigned char)(targetId & 0xFF);
                        pkt[5] = 0x64;
                        pkt[6] = (unsigned char)dirCode;
                        for (int i = 3; i < 7; ++i) {
                            pkt[i] ^= pkt[i - 1] ^ CNetwork::XorKey[i & 0x1f];
                        }
                        MuEmu::EncryptSend(pkt, 7);
                        if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
                            ::send(SocketClientSocket, (const char*)pkt, 7, 0);
                        }
                        SetPlayerAttack(AsCharacter(ent), 0, 0, 0);
                    }
                }
            }
            AsCharacter(ent)->MovementType = 0;  // consume attack mode
        }
    }
    #endif // obsolete inline mini-attack disabled

    // ── Salida temprana si el movimiento está bloqueado o la UI activa (post-walker) ──
    // El gate va DESPUÉS del walker, así el walker siempre avanza incluso con
    // MouseOnWindowFlag seteado (mouse sobre la barra de skills).
    if (EditFlag != 0 || g_MouseOnWindow != 0)
        goto end_tick;

    // ── Movement debounce gate (controla envío de packets/clicks, NO walker) ─
    // Desviación: con el walker idle (wp_count == 0) los clicks se aceptan de
    // inmediato; mientras se mueve se mantiene el gate por tiempo para no spamear
    // el server con paths intermedios.
    { // El salto de salida no entra en el ámbito de estas variables.
    bool walkerIdle = (((unsigned char*)Hero)[EntityOffset(0x356)] == 0);
    // MoveLockFlag ("movement lock flag B"): según IDA solo lo escriben Attack
    // (0x49CC50) y Chat_InputTick (0x4B6630). Attack es stub vacío en nuestro build
    // y el port de Chat_InputTick no tiene ese write, así que su valor fiel es 0;
    // se fuerza acá porque se observó corrompido (-44) por un buffer adyacente.
    // Revisar al portar Attack.
    MoveLockFlag = 0;
    if ((MouseUpdateTimeMax <= MoveDebounceCounter) && MoveLockFlag == '\0') {

        // Un click = un GroundClick.
        //
        // Race condition entre WM_LBUTTONUP y este tick (PIT corre a 25 Hz / 40 ms).
        // Tres casos a manejar:
        //   1. Held click (DOWN > 40 ms): primer tick ve 4124=1 → procesar.
        //      Ticks siguientes mientras held: ya no debería dispararse otra vez.
        //   2. Tap rápido (DOWN+UP < 40 ms): nunca vemos 4124=1, solo 413c=1.
        //   3. Tras un Held: el UP setea 413c=1 — lo cual VOLVERÍA a disparar
        //      en el tick siguiente si solo miramos los flags directos.
        //
        // Solución: edge-guard que cubre un ciclo entero (DOWN→UP→idle).
        // El ciclo se abre con cualquier flag activo y se cierra cuando todo
        // queda idle (sin click held, sin latch, sin pending).
        static bool s_clickCycleConsumed = false;
        // Trackea si el evento de click ABAJO pasó sobre una ventana. Si sí, todo el
        // ciclo del click (ARRIBA/soltar) también se trata como "click de panel",
        // aunque el usuario haya movido el mouse al mundo antes de soltar.
        static bool s_clickStartedOnWindow = false;

        // Al entrar al mundo (SceneFlag == 5) se consumen los click flags que quedaron
        // del "Enter" de CharSelect (si no, el héroe atacaría al primer mob visible).
        {
            static int s_lastGameState = -1;
            int curState = (int)SceneFlag;
            if (curState != s_lastGameState) {
                if (curState == 5) {
                    // Entró al mundo en este frame — consume cualquier flag de click viejo.
                    MouseLButtonPush = '\0';
                    MouseLButtonPop = '\0';
                    MouseLButton = 0;
                    // Limpia los objetivos de hover para evitar arrastre de estado del char-select.
                    SelectedCharacter = -1;
                    SelectedNpc = -1;
                    SelectedItem = -1;
                    SelectedOperate = -1;
                    Attacking = -1;
                    HoverAttackTarget = -1;
                    HoverTargetIndex = -1;
                    // Clear hero action queue (+0x2ED) so secondary tick
                    // doesn't fire Action() with garbage. NO tocar +0x2EC —
                    // ése es un state flag (is_moving / in_action) que server
                    // maneja, no un "alive" flag (per IDA ReceiveAction:20
                    // setea a 0 durante acciones de entidades vivas).
                    //
                    // También se resetean anim_state a idle (1) y el path state: el héroe hereda
                    // el anim_state del preview de CharSelect.
                    if (Hero) {
                        BYTE* hero = (BYTE*)Hero;
                        *(char *)&AsCharacter(hero)->MovementType = 0;            // action queue
                        *(char *)&AsCharacter(hero)->Object.CurrentAction = 1;            // anim_state = idle
                        *(char *)&AsCharacter(hero)->Object.PriorAction = 1;            // anim_state_prev
                        AsCharacter(hero)->Object.AnimationFrame = 0.0f;  // anim frame
                        *(char *)&AsCharacter(hero)->PathCurrent = 0;            // path_current_wp
                        *(char *)&AsCharacter(hero)->PathSubstep = 0;            // path_substep
                        *(char *)&AsCharacter(hero)->PathNum = 0;            // path_wp_count
                        *(char *)&AsCharacter(hero)->JumpTime = 0;            // move_pending
                    }
                    // NO wipear el entity pool aquí: Player_InputTick corre DESPUÉS de que F3/03
                    // JoinMapServer pobló el pool con los viewport spawns (0x12/0x13). El wipe se
                    // hace en el handler F3/03 de Net_Process, ANTES de cargar OpenWorld.
                }
                s_lastGameState = curState;
            }
        }

        // Semántica per IDA Player_InputTick:
        //   MouseLButtonPush = MouseLButtonPush (DOWN pulse, ONE-SHOT)
        //                  Lo setea WndProc en WM_LBUTTONDOWN si MouseLButton==0.
        //                  IDA consume: `if (Push) { Push=0; v32=1; }`.
        //   MouseLButton = MouseLButton (estado de mantenido: se setea al bajar, se limpia al soltar)
        //   MouseLButtonPop = MouseLButtonPop (set on UP no-drag)
        //
        // PUSH es one-shot — set en DOWN, consumed por nosotros aquí, no se
        // dispara again hasta el next DOWN.
        // HELD es continuous — refleja el real-time mouse button state.
        // POP es UP-edge — set en UP no-drag, consumed por dialog buttons etc.
        bool bMousePush    = (MouseLButtonPush == 1);   // DOWN pulse this tick
        bool bClickHeld    = (MouseLButton != 0);   // real-time held state
        bool bClickLatched = (MouseLButtonPop == 1);   // UP no-drag latch
        bool bAnyPending   = bClickHeld || bClickLatched || bMousePush;

        if (!bAnyPending) {
            // Idle: cierra ciclo previo, listo para uno nuevo.
            s_clickCycleConsumed = false;
            s_clickStartedOnWindow = false;
        }

        // Capture: si el click recién empezó (DOWN edge) y mouse está sobre
        // window, marcar para todo el ciclo.
        if (bClickHeld && !s_clickCycleConsumed && g_MouseOnWindow) {
            s_clickStartedOnWindow = true;
        }

        // Si cambia el target de hover con el click mantenido (p.ej. muere el mob A y
        // el mouse pasa a B), es un intent nuevo: se resetea el ciclo. Sólo con
        // bClickHeld; un latch colgado más un cambio de hover atacaría al pasar el mouse.
        static int s_lastHoverMob = -1;
        int curHoverMob = (int)SelectedCharacter;
        if (curHoverMob != -1 && curHoverMob != s_lastHoverMob && bClickHeld) {
            // Cambió el objetivo bajo el mouse Y el mouse está efectivamente apretado → intención de arrastre.
            s_clickCycleConsumed = false;
        }
        s_lastHoverMob = curHoverMob;

        // Detectar el flanco DOWN del click: cada click nuevo dispara un ciclo nuevo,
        // aunque sea sobre el mismo mob.
        static bool s_prevClickHeld = false;
        if (bClickHeld && !s_prevClickHeld) {
            // Rising edge: new click started
            s_clickCycleConsumed = false;
        }
        s_prevClickHeld = bClickHeld;

        // bClickEdge = bMousePush: el push pulse YA es one-shot (como en IDA). Después
        // del click handler se CONSUME (MouseLButtonPush = 0).
        //
        // Push semantics:
        //   - DOWN: WndProc sets MouseLButtonPush=1, MouseLButton=1.
        //   - InputTick this frame: bMousePush=true → process → consume (=0).
        //   - Held: 4124=0 (consumed), 42c4=1 (still held).
        //   - UP: WndProc clears 4124 (already 0), 42c4=0, sets 413c=1.
        //   - Next InputTick: bMousePush=false, all clean.
        //
        // El bClickLatched (POP/UP-edge) sigue funcionando como respaldo para
        // dialogs/menus que necesiten detectar UP. NO se usa aquí para
        // attack-arm (dispararía ataques al pasar el mouse).
        bool bClickEdge = bMousePush;
        // Solo consumir el push pulse si el click NO está sobre una ventana de UI: el
        // click handler de ESA ventana (Inventory_ClickHandler, llamado más tarde desde
        // RenderInventoryWindow / RenderShopInterface / etc.) necesita ver
        // `MouseLButtonPush == 1`. `g_MouseOnWindow` lo setea HUD_HitTest_AllWindows según
        // las flags de panel abierto + bounding box.
        if (bMousePush && !g_MouseOnWindow) {
            MouseLButtonPush = 0;
        }

        // Hard-consume del latch POP también, por si quedó stale.
        // Mismo razonamiento: solo consumir si NO estamos sobre UI.
        if (bClickLatched && !g_MouseOnWindow) {
            MouseLButtonPop = 0;
        }

        // Durante los primeros 10 frames in-world, bClickEdge=false: cubre un
        // MouseLButtonPush=1 colgado de la transición CharSelect → World.
        {
            static int s_inWorldFramesEdge = 0;
            if (SceneFlag == 5) s_inWorldFramesEdge++;
            else                   s_inWorldFramesEdge = 0;
            if (s_inWorldFramesEdge < 10) {
                bClickEdge = false;
            }
        }

        // IDA Player_InputTick:599 sólo sigue con el combate si `m_bAutoAttack &&
        // Attacking==1 && SelectedCharacter!=-1` o hay click (v32); si no, sale.
        bool bHoverActive = false;
        // IDA Player_InputTick L590-598 no tiene ningun concepto de "ciclo
        // consumido":
        //     v32 = 0;
        //     if ( MouseLButtonPush ) { MouseLButtonPush = 0; v32 = 1; }
        //     if ( MouseLButton )     { v32 = 1; }      // MANTENIDO
        // o sea con el boton apretado el click se procesa en CADA apertura
        // del gate, y el throttle es el propio MouseUpdateTimeMax -- que ya
        // gatea todo este bloque. No agregar `&& !s_clickCycleConsumed`: como
        // `MouseUpdateTime = 0` vive en el camino de procesar el click, el contador
        // no se resetearía nunca.
        if (bClickHeld || bClickLatched) {
            bHoverActive = true;
            s_clickCycleConsumed = true;
            // NO consumir MouseLButtonPush cuando el mouse está sobre
            // un panel — el render-phase de RenderCharacterInfoWindow / etc.
            // necesita ese flag para detectar clicks en sus botones (X close,
            // [+] stat add, etc.).  Solo consumir cuando el click ES para el ground
            // (mouse fuera de panels).
            if (!g_MouseOnWindow) {
                MouseLButtonPush = '\0';
                MouseLButtonPop = '\0';   // consume ambos flags
            }
        }
        // Si el mouse está sobre un panel (HUD bottom, skill expanded list, panels
        // right-side), bHoverActive=false para que los alt-targets (hover target, NPC
        // click, tertiary) NO procesen el click como movement. También se consume
        // MouseLButton y se resetean SelectedCharacter/4c/48 (hover targets), para que
        // un hover target stale no dispare pathfind.
        if (g_MouseOnWindow || s_clickStartedOnWindow) {
            bHoverActive = false;
            // Consume los flags de click para que no se propaguen al tick
            // alt-target processing. Panel handlers se registraron via
            // Chat_InputTick (corre antes); ya no necesitamos los flags.
            MouseLButtonPush = '\0';
            MouseLButtonPop = '\0';
            MouseLButton = 0;
        }

        // Si el user NO está clickeando activamente (no held, no latched), forzar
        // MouseLButton=0 también, para que un click mal consumido no deje el flag activo.
        if (!bClickHeld && !bClickLatched) {
            MouseLButton = 0;
        }

        // IDA 0x004ACEF0 L599-604: si NO hay click (v32 = MouseLButtonPush ||
        // MouseLButton) y el auto-ataque no esta enganchado, el original sale
        // por LABEL_390 SIN tocar MouseUpdateTime:
        //     if ( (!m_bAutoAttack || World == 6 || Attacking != 1
        //           || SelectedCharacter == -1) && !v32 )
        //     { FacingDelta = 0.0; FacingLastWorldTime = WorldTime; goto LABEL_390; }
        //
        // Faltaba, y es la causa de "hay que clickear varias veces para
        // caminar".  El `MouseUpdateTime = 0` de LABEL_190 (mas abajo) corria
        // en CADA frame en que el gate de debounce estaba abierto, aunque no
        // hubiera click, asi que el contador quedaba en diente de sierra
        // 0..max en vez de saturar en max.  Solo el frame exacto en que
        // llegaba a max aceptaba un click: con MouseUpdateTimeMax = 3*wp+4
        // (31 tras una ruta de 9 waypoints) eso es 1 de cada 31 frames.
        {
            const bool bHasClick = (bMousePush || bClickHeld || bClickLatched);
            const bool bAutoAttackEngaged = (m_bAutoAttack != 0)
                                         && (gMapManager.GetCurrentMap() != 6)
                                         && (g_Attacking == 1)
                                         && (SelectedCharacter != -1);
            if (!bAutoAttackEngaged && !bHasClick) {
                FacingDelta = 0.0f;
                FacingLastWorldTime = WorldTime;      // WorldTime
                goto end_tick_inc;                 // IDA: goto LABEL_390
            }
        }

        // (Walker movido arriba del gate — ya corrió al inicio del tick.)
        unsigned char *ent = (unsigned char*)Hero;

        FacingDelta = (WorldTime - FacingLastWorldTime) * DeltaTimeScale;

        // IDA 0x004ACEF0 L613-625: ANTES de procesar el click, el original lo
        // descarta mientras el heroe no puede actuar:
        //   accion 130 (golpeado), c+124 == 1 o 2, alpha (c+360) < 0.7, o una
        //   animacion de ataque/skill (34..91) — salvo las 78..80.
        // Faltaba: spameando clicks durante el golpe se re-disparaba Action y
        // el ataque se reiniciaba (doble golpe en la misma animacion).
        if (ent) {
            const unsigned char act = AsCharacter(ent)->Object.CurrentAction;
            const unsigned char st  = AsCharacter(ent)->Object.Teleport;
            if (act == 0x82 || st == 1 || st == 2 ||
                AsCharacter(ent)->Object.Alpha < 0.69999999f ||
                (act >= 0x22 && act <= 0x5B)) {
                // DESVIACION DELIBERADA: la excepcion de IDA es 0x4E..0x50
                // (78..80 = stop/walk/run_TwoHandTwo).  La extendemos a
                // 0x4C (76) para cubrir tambien 76 y 77, Pegasus_fly y
                // Pegasus_fly_weapon -- el Dinorant volando en Tarkan e
                // Icarus.
                //
                // El rango bloqueante 0x22..0x5B empieza en attack_fist (34),
                // o sea esta pensado para no aceptar clicks durante un ataque.
                // Las acciones de caminar quedan debajo (las de montura son 32
                // y 33), y las tres de TwoHandTwo caen dentro solo por quedar
                // numeradas despues de los ataques -- de ahi que las exceptuen
                // a mano.  Con 76/77 se olvidaron, y son del mismo tipo:
                // animaciones de desplazamiento, no de ataque.
                //
                // Con 76/77 bloqueadas el camino no se encadena y SetPlayerStop pasa un
                // frame por la pose de parado cada ~1.08 s.  Es el mismo artefacto
                // que Webzen describe en 5.2 ("애니메이션 튀는거", la animacion
                // salta) y que alla resolvieron dejando de usar 76/77.
                // Extender la excepcion es mas acotado: conserva la eleccion de
                // accion de SetPlayerWalk y solo destraba el input.
                // Los gestos de 5.2 que viven en los huecos 68..73 de player.bmd
                // (Hustle, Provocation, Look around, Cheers, Rush, Dance) tambien
                // quedan exceptuados: son gestos, no ataques, y el jugador tiene
                // que poder cancelarlos caminando como a los de 93..124.
                if ((act < 0x4C || act > 0x50) && (act < 68 || act > 73))
                    goto end_tick_inc;                 // IDA: goto LABEL_390
            }
        }

        // IDA 0x004ACEF0 LABEL_190 (raw L716-718):
        //     LABEL_190: v86 = *(_BYTE *)(v34 + 846);   // SafeZone
        //                MouseUpdateTime = 0;
        //                if ( !v86 && CheckAttack() ) ...
        // El reset es INCONDICIONAL y es el punto de merge de todo el bloque de
        // accion del click (ataque a mob, ground click, operate).  Junto con el
        // gate `MouseUpdateTimeMax <= MouseUpdateTime` de mas arriba es el
        // debounce real del original: SendMove (0x00491C40 L128-146) deja
        // MouseUpdateTimeMax = 0 si la ruta tiene <= 2 waypoints (click corto,
        // sin throttle) y 3*wp+4 si es mas larga, asi que mientras se camina una
        // ruta larga no se acepta otro click.
        //
        // La nota anterior decia "NO resetear aca"; era incorrecta.  Sin este
        // reset el contador crecia sin techo, el gate quedaba abierto en todos
        // los frames y con el boton mantenido el bloque corria dos veces por
        // tick: el primer paso armaba el ataque (AsCharacter(ent)->MovementType=3 + ruta al mob) y
        // el segundo caia en el ground click, repathfindeaba al tile del cursor
        // y pisaba la ruta.  Como el heroe quedaba siempre caminando,
        // `AsCharacter(ent)->MovementType==3 && AsCharacter(ent)->PathNum==0` nunca se cumplia, Action nunca corria
        // y el cursor parpadeaba entre ataque y movimiento.
        MoveDebounceCounter = 0;

        // ── Movement/attack packet for swimming anim ─────────────────────────
        // Si la entidad está viva y CanAct y en movimiento de nado:
        if (*(char *)&AsCharacter(ent)->SafeZone == '\0') {
            unsigned int canAct = CheckAttack();
            // Desviación: CheckAttack retorna 0 cuando no hay entidad bajo el mouse
            // (SelectedCharacter == -1); con bHoverActive (click real) se pasa igual, para
            // que el click al suelo llegue al pathfind. Los handlers internos siguen
            // gateados por SelectedCharacter/4c/48/54 != -1.
            if ((char)canAct != '\0' || bHoverActive) {
                if (*(char *)&AsCharacter(ent)->Movement != '\0'
                    && *(char *)&AsCharacter(ent)->MovementType == '\0'
                    && (AsCharacter(ent)->Class & 7) == 2)
                {
                    short animA = *(short*)((unsigned char*)CharacterMachinePtr + 0x86);
                    short animB = *(short*)((unsigned char*)CharacterMachinePtr + 0x97);

                    // Anim ranges for movement packet [0xC1][0x11]
                    bool sendMovePkt =
                        (animA > 0x87 && animA < 0x8f)
                     || (animA > 0x8f && animA < 0xa0)
                     || (animB > 0x7f && animB < 0x87)
                     || (animB == 0x91);

                    if (sendMovePkt) {
                        // Build [0xC1][0x11] movement packet
                        // Payload: grid_x (entity+0x388), grid_y (entity+0x38c)
                        unsigned char movePkt[6];
                        movePkt[0] = 0xC1;
                        movePkt[1] = 1;     // len placeholder
                        movePkt[2] = 0x11;
                        movePkt[3] = (unsigned char)(AsCharacter(ent)->PositionX);  // src_x
                        movePkt[4] = (unsigned char)(AsCharacter(ent)->PositionY);  // src_y
                        movePkt[5] = 0;
                        SendPacket((char*)movePkt, 6);
                    }
                }

                // ── Hover entity attack (SelectedCharacter valid) ─────────────────
                // Filtro: mobs MUERTOS no son targeteables (ver abajo).
                // IDA 0x004ACEF0 L590-603 no exige el flanco:
                //   v32 = MouseLButtonPush || MouseLButton;
                //   if ((!m_bAutoAttack || World == 6 || Attacking != 1 ||
                //        SelectedCharacter == -1) && !v32) goto LABEL_390;
                // O sea con el boton MANTENIDO se sigue atacando (el gate de
                // animacion de mas arriba marca el ritmo), y con m_bAutoAttack
                // el ataque continua al soltar mientras el objetivo siga
                // vivo (sub_4B0310 lo mantiene fijo).
                const bool bAutoAttackGoOn = m_bAutoAttack != 0          // m_bAutoAttack
                                          && gMapManager.GetCurrentMap() != 6           // World
                                          && (int)Attacking == 1;     // Attacking
                if (SelectedCharacter > -1 && (bClickEdge || bClickHeld || bAutoAttackGoOn)) {
                    // IDA Player.cpp (0x004ACEF0) gates the character-attack
                    // path with CheckAttack before it reaches Action().  Action
                    // itself intentionally sends 0x15 without rechecking it.
                    // Keep the earlier bHoverActive relaxation only for ground
                    // movement; applying it here allowed neutral players to be
                    // queued as attack targets without Ctrl after Guild War.
                    if ((char)canAct == '\0') {
                        goto end_tick_inc;
                    }
                    BYTE* hoverEnt = (BYTE*)(uintptr_t)CharactersClient
                                   + (uintptr_t)SelectedCharacter * CHARACTER_STRIDE;
                    // Muerto = +0x2FD (IDA ReceiveDie:18). No usar +0x2EC (state flag que el
                    // server también pone en 0 en ReceiveAction) ni +0x34E (es SafeZone: dejaría
                    // sin targetear a todo NPC del pueblo).
                    if (hoverEnt[EntityOffset(0x2FD)] != 0) {
                        // Muerto — limpia el estado de hover para que el click siguiente no quede
                        // pegado al cadáver, y sale.
                        SelectedCharacter = -1;
                        SelectedOperate = -1;
                        Attacking = 0;
                        HoverAttackTarget = -1;
                        goto end_tick_inc;
                    }
                    intptr_t tgtEntityBase = (intptr_t)(CharactersClient + SelectedCharacter * CHARACTER_STRIDE);
                    int dstX = AsCharacter(tgtEntityBase)->PositionX;
                    int dstY = AsCharacter(tgtEntityBase)->PositionY;

                    HoverTargetIndex = SelectedCharacter;
                    Attacking  = 1;
                    AsCharacter(ent)->MovementType = 3;
                    // Destino = grid del MOB target (no WorldTime, que es el tick counter).
                    TargetX = (DWORD)dstX;
                    TargetY = (DWORD)dstY;

                    HoverTargetType    = (int)AsCharacter(tgtEntityBase)->Object.Type;
                    FacingAnglePacket   = *(DWORD *)&AsCharacter(tgtEntityBase)->Object.Angle[2];
                    HoverAttackTarget    = SelectedCharacter;

                    // Pathfind to hover target
                    int srcX = AsCharacter(ent)->PositionX;
                    int srcY = AsCharacter(ent)->PositionY;

                    // IDA 0x004ACEF0 L986-988: `if (!CheckWall(hx, hy, TargetX,
                    // TargetY)) goto LABEL_390;` — con una pared entre el heroe y
                    // el objetivo no se camina ni se ataca (el objetivo y la cola
                    // ya quedaron fijados arriba, igual que en el original).
                    // Faltaba: el heroe salia a caminar o pegaba a traves de la
                    // pared y el server descartaba el golpe.
                    if (!Path_IsLineClear(srcX, srcY, dstX, dstY))
                        goto end_tick_inc;

                    // IDA 0x004ACEF0 L1027-1131 — tres salidas, no dos:
                    //
                    //   if ( !PathFinding2(hx, hy, TargetX, TargetY, c + 852, 0.0) )
                    //   {                                   // ya adyacente / sin ruta
                    //       if ( !CheckArrow() ) return;
                    //       Action(c, c);  goto LABEL_390;
                    //   }
                    //   ...
                    //   if ( v265 >= 136 && v265 < 143 || v265 >= 144 && v265 < 160
                    //     || v264 >= 128 && v264 < 135 || v264 == 145 )
                    //       v148 = c;                       // ARMA A DISTANCIA
                    //   else
                    //   {
                    //       v148 = c;
                    //       if ( *(_BYTE *)(c + 747) != 9 )
                    //       {
                    //           SendMove(c, c);             // MELEE: caminar
                    //           goto LABEL_390;
                    //       }
                    //   }
                    //   if ( !CheckArrow() ) return;
                    //   Action(v148, v148);                 // dispara desde donde esta
                    //   goto LABEL_390;
                    //
                    // v265/v264 son los mismos tipos de item que lee Action para
                    // elegir Range (CharacterMachine + 536 / + 604), y los mismos
                    // del gate de L762.  O sea: con arco o ballesta el original NO
                    // manda el paquete de movimiento aunque exista ruta -- llama
                    // Action directo y ahi el gate de distancia usa Range = 6.0.
                    //
                    // El port mandaba SIEMPRE a caminar cuando habia ruta, y en la
                    // rama sin ruta mandaba un move en vez de Action: de ahi que la
                    // elfa se acercara al cuerpo a cuerpo para poder pegar.
                    unsigned int ok2 = Path_FindRoute(srcX, srcY,
                                                     dstX, dstY,
                                                     ent + EntityOffset(0x354), 0.0f);
                    if ((char)ok2 == 0) {
                        // Sin ruta (ya esta al lado, o inalcanzable) -> atacar.
                        if (Combat_CheckArrowRequirement() == 0)
                            goto end_tick;              // IDA: return (sin ++MouseUpdateTime)
                        Action((intptr_t)ent,
                                                   (intptr_t)ent);
                        goto end_tick_inc;
                    }
                    {
                        const char* const CM = (const char*)(uintptr_t)CharacterMachinePtr;
                        const int lh = CM ? ItemBehaviorType(*(const short*)(CM + 536)) : -1;  // IDA: v265
                        const int rh = CM ? ItemBehaviorType(*(const short*)(CM + 604)) : -1;  // IDA: v264
                        const bool bRanged = (lh >= 136 && lh < 143)
                                          || (lh >= 144 && lh < 160)
                                          || (rh >= 128 && rh < 135)
                                          || (rh == 145);
                        if (!bRanged && AsCharacter(ent)->MonsterIndex != 9) {
                            Combat_SendMovePathPacket(AsCharacter(ent), AsObject(ent));   // IDA: SendMove
                            goto end_tick_inc;
                        }
                    }
                    if (Combat_CheckArrowRequirement() == 0)
                        goto end_tick;                  // IDA: return
                    Action((intptr_t)ent,
                                               (intptr_t)ent);
                    goto end_tick_inc;
                }

                // IDA 0x004ACEF0 L719-1132: el bloque `if (!SafeZone && CheckAttack())`
                // es EXCLUYENTE — todas sus salidas hacen `goto LABEL_390`; nunca cae al
                // click de NPC / item / suelo que viene despues.
                //
                // Nuestro port le agrego `&& bClickEdge` al gate de la rama del mob, asi
                // que con el boton MANTENIDO esa rama no se tomaba y la ejecucion seguia
                // hasta el ground click, que repathfindeaba al tile del cursor y mandaba
                // un move: por eso el heroe caminaba hasta donde estaba el monstruo
                // despues de matarlo.
                //
                // El `|| bHoverActive` de mas arriba es una relajacion del port para que
                // el ground click funcione cuando CheckAttack() da 0 (sin objetivo), asi
                // que la exclusividad se aplica SOLO con canAct != 0, que es el gate real
                // del binario.
                if ((char)canAct != 0)
                    goto end_tick_inc;
            }
        }

        // ── Alt-target: NPC/item (SelectedNpc != -1) ────────────────────────
        // En IDA los dos son `if` HERMANOS y el de SelectedOperate va primero:
        //     if ( SelectedOperate != -1 ) { ... }
        //     if ( SelectedNpc != -1 )     { ... }
        // Objeto interactuable bajo el cursor (sillas, bancos, barandas,
        // orbes de Noria).  IDA 0x4ACEF0 L1133-1195.
        //
        // En IDA la cadena es secuencial y SelectedOperate se chequea ANTES del ramo
        // de movimiento por terreno (no sólo con Shift):
        //     if ( SelectedOperate != -1 ) { ... goto LABEL_340/LABEL_312; }
        //     ...
        //     if ( GetAsyncKeyState(16) >> 8 != 0x80 ) { RenderTerrain(1); ... }
        // y las dos salidas del bloque saltan al final del tick, o sea
        // tienen PRECEDENCIA sobre el click al suelo.
        // IDA L590-598: las ramas de mobiliario, NPC e item corren con
        //     v32 = MouseLButtonPush || MouseLButton
        // o sea con el boton MANTENIDO tambien, igual que el click al suelo.
        const bool bClickNow = bClickEdge || MouseLButton != 0;   // MouseLButton
        if (SelectedOperate != -1 && bClickNow) {
            // Gate de montura (IDA L1135): solo se opera si NO se va
            // montado, o si se esta en zona segura.
            const unsigned short helper = *(unsigned short *)&AsCharacter(ent)->Helper.Type;
            const bool mountOk = ((helper != 818 && helper != 819)
                                  || AsCharacter(ent)->SafeZone != 0);
            const int iSrc = SelectedOperate;
            // Bound check (no esta en IDA): SelectedOperate viene del
            // picker del frame anterior.
            const int nOper = (int)(sizeof(OperateEntryPool) / 0xc);
            const intptr_t tgtEntityPtr = (iSrc >= 0 && iSrc < nOper)
                                   ? g_OperateObjects[iSrc] : 0;

            if (mountOk && tgtEntityPtr != 0) {
                // TargetX/TargetY salen de la POSICION DEL OBJETO, no del tile bajo el
                // cursor.  IDA L1138:
                //     TargetX = (std::int64_t)(o->Position[0] * 0.01);
                //     TargetY = (std::int64_t)(o->Position[1] * 0.01);
                TargetX = (DWORD)(int)(*(float*)(tgtEntityPtr + 0x10) * 0.01f);
                TargetY = (DWORD)(int)(*(float*)(tgtEntityPtr + 0x14) * 0.01f);

                const int attrIdx = TERRAIN_INDEX((int)TargetX, (int)TargetY);
                if (((unsigned char*)&TerrainWallFlags)[attrIdx] < 2
                    && *(char *)&AsCharacter(ent)->Movement == 0)
                {
                    AsCharacter(ent)->MovementType = 4;   // MOVEMENT_OPERATE
                    HoverTargetType  = (int)*(short*)(tgtEntityPtr + 2);
                    FacingAnglePacket = *(DWORD*)(tgtEntityPtr + 0x24);

                    const int srcX = AsCharacter(ent)->PositionX;
                    const int srcY = AsCharacter(ent)->PositionY;
                    unsigned int ok = Path_FindRoute(srcX, srcY,
                                                     TargetX, TargetY,
                                                     ent + EntityOffset(0x354), 0.0f);
                    if ((char)ok == 0) {
                        // LABEL_312: sin camino (ya estamos al lado) ->
                        // ejecutar la accion ahora.  El port mandaba otro
                        // paquete de movimiento y NUNCA llamaba a Action,
                        // asi que sentarse no se disparaba nunca.
                        Action((intptr_t)ent, (intptr_t)ent);
                    } else {
                        // LABEL_340: hay camino -> caminar hasta el objeto.
                        Combat_SendMovePathPacket(AsCharacter(ent), AsObject(ent));
                    }
                    goto end_tick_inc;
                }
            }
        }

        if (SelectedOperate == -1
            || ((AsCharacter(ent)->Helper.Type == 0x332 || AsCharacter(ent)->Helper.Type == 0x333)
                && *(char *)&AsCharacter(ent)->SafeZone == '\0'))
        {
            if (SelectedNpc != -1 && bClickNow) {
                // Click sobre un NPC: setea el objetivo de movimiento y pathfindea (gateado por
                // un click real, bClickEdge, no bHoverActive).
                if (ShopOpened == '\0' && WarehouseOpened == '\0') {
                    AsCharacter(ent)->MovementType = 2;
                    HoverTargetIndex = SelectedNpc;
                    intptr_t tgtBase = (intptr_t)(CharactersClient + SelectedNpc * CHARACTER_STRIDE);
                    HoverTargetType  = (int)AsCharacter(tgtBase)->Object.Type;
                    FacingAnglePacket = *(DWORD *)&AsCharacter(tgtBase)->Object.Angle[2];
                    HoverAttackTarget  = SelectedNpc;

                    int srcX = AsCharacter(ent)->PositionX;
                    int srcY = AsCharacter(ent)->PositionY;
                    int dstX = AsCharacter(tgtBase)->PositionX;
                    int dstY = AsCharacter(tgtBase)->PositionY;
                    // Destino = grid del NPC.
                    TargetX = (DWORD)dstX;
                    TargetY = (DWORD)dstY;

                    unsigned int ok = Path_FindRoute(srcX, srcY,
                                                    dstX, dstY,
                                                    ent + EntityOffset(0x354), 0.0f);
                    if ((char)ok == '\0') {
                        // IDA L1210: sin camino -> LABEL_312 (Action manda el 0x30).
                        Action((intptr_t)ent, (intptr_t)ent);
                    } else {
                        Combat_SendMovePathPacket(AsCharacter(ent), AsObject(ent));
                    }
                    goto end_tick_inc;
                }
            }

            // ── Tertiary target (SelectedItem) ───────────────────────────────
            if (SelectedItem != -1 && bClickNow) {
                // bClickEdge, no bHoverActive (igual que el handler de ataque).
                AsCharacter(ent)->MovementType = 1;
                ItemKey = (DWORD)SelectedItem;   // latch, IDA L1281
                // SelectedItem es índice del pool de items del suelo (GroundItemPool, stride
                // 0x204), NO del pool de personajes (CharactersClient, stride 0x394). El tile del
                // item = worldXY/100.
                int itemSlotIdx = (int)SelectedItem;
                BYTE* itemEnt = (BYTE*)&GroundItemPool[0]
                              + (uintptr_t)itemSlotIdx * GROUND_ITEM_STRIDE;
                // La posición world del item la escribe CreateItem en ip+88/92 (el render la
                // lee en v1+16 = ip+72+16 = ip+88); itemEnt = ip.
                int dstX = (int)(*(float*)(itemEnt + 88) / 100.0f);
                int dstY = (int)(*(float*)(itemEnt + 92) / 100.0f);
                TargetX = (DWORD)dstX;
                TargetY = (DWORD)dstY;
                int srcX = AsCharacter(ent)->PositionX;
                int srcY = AsCharacter(ent)->PositionY;

                unsigned int ok = Path_FindRoute(srcX, srcY,
                                                dstX, dstY,
                                                ent + EntityOffset(0x354), 0.0f);
                if ((char)ok == '\0') {
                    // IDA L1318: sin camino -> Action y cola en 0.
                    Action((intptr_t)ent, (intptr_t)ent);
                    AsCharacter(ent)->MovementType = 0;
                } else {
                    Combat_SendMovePathPacket(AsCharacter(ent), AsObject(ent));
                }
                goto end_tick_inc;
            }

            // ── Ground click: ray cast → terrain check → pathfind ────────────
            // Como el original, MANTENER el botón camina de forma continua.
            // MoveHero @ 0x004ACEF0:
            //     bVar32 = MouseLButtonPush != false;
            //     if (bVar32) MouseLButtonPush = false;      // consume el flanco
            //     bVar31 = MouseLButton != false || bVar32;  // ESTADO SOSTENIDO || flanco
            //     if (MouseLButton == false && !bVar32) { ...sale sin mover... }
            // La repetición la limita el debounce (MouseUpdateTimeMax <= MoveDebounceCounter), igual
            // que el original la limita con MouseUpdateTimeMax <= MouseUpdateTime.
            //
            // Se lee MouseLButton EN VIVO, no la copia bClickHeld: más arriba se limpian
            // los flags cuando el cursor pasa sobre una ventana, y con la copia el hold
            // seguiría recalculando el destino un frame más (como la cámara sigue al
            // héroe, el destino huiría con ella).
            if (MouseLButton == 0 && !bClickEdge) goto end_tick_inc;
            // Per IDA Player_InputTick:416,566: bloquear el ground click cuando el mouse
            // está sobre cualquier panel abierto (MouseOnWindow=1).
            if (g_MouseOnWindow) goto end_tick_inc;
            // IDA: el click al mundo NO cierra ventanas de NPC acá. Lo hace
            // SendMove (0x491C40) al mandar el movimiento: el personaje camina
            // y la ventana se cierra con su paquete (Combat.cpp,
            // SendMove_CloseWindows97k). MuEmu no rechaza el 0x10 con la
            // interfaz abierta (CGMoveRecv no la chequea).
            // También se bloquea si el click se inició sobre una ventana (p.ej. una
            // skill cell que Chat_InputTick ya consumió).
            if (s_clickStartedOnWindow) goto end_tick_inc;
            // Hard gate: si la skill expanded list estuvo abierta este frame O el
            // anterior, ningún ground click vale (race entre el reset de Chat_InputTick
            // y este chequeo).
            {
                static char s_lastSkillMenu = 0;
                char skillMenuNow = (ItemSelectMenuFlag != '\0') ? (char)1 : (char)0;
                bool skillMenuActive = (skillMenuNow || s_lastSkillMenu);
                s_lastSkillMenu = skillMenuNow;
                if (skillMenuActive) {
                    int my = (int)MouseY;
                    int mx = (int)MouseX;
                    // si mouse está cerca de la skill bar zone, ignorar click
                    if (my >= 350 && my < 460 && mx >= 180 && mx < 460) {
                        goto end_tick_inc;
                    }
                }
            }
            {
                SHORT shift = Platform::GetInput().KeyState(0x10);
                bool shiftHeld = ((char)((unsigned short)shift >> 8) == -0x80);
                if (!shiftHeld) {
                    // Reset del closest-hit sentinel ANTES de cada scan: si RayCastClosestT (t_max)
                    // quedó de un frame previo, CollisionDetectLineToFace rechaza todos los hits.
                    extern void Map_InitRayCast(void);
                    Map_InitRayCast();
                    TilePickResultFlag = 0;             // reset hit flag
                    RenderTerrain('\x01');         // iterate tiles + raycast

                    char cHit = (TilePickResultFlag != 0) ? '\x01' : '\0';

                    if (cHit != '\0') {
                        // SelectXF/28c ya viene en grid coords (e.g. 218.0): el picker
                        // (RenderTerrain) hace la conversión interna con GridToWorldScale. Cast directo a
                        // int, sin dividir por 100.
                        float pickWX = *(float*)&SelectXF;
                        float pickWY = *(float*)&SelectYF;
                        TargetX = (DWORD)(int)pickWX;
                        TargetY = (DWORD)(int)pickWY;
                        // DontMoveFlag es `DontMove` (0x07E11D64 en el binario), NO un
                        // "walkable": es COSMETICO, sólo elige el sprite del cursor
                        // (10 = prohibido / 3 = mover) en el render del puntero. No
                        // bloquea nada, ni acá ni en el original — que también lo usa
                        // sólo para eso (3 xrefs: dos escrituras en MoveHero y una
                        // lectura en el dibujo del cursor).
                        //
                        // MoveHero @ 0x004ACEF0 lo calcula con un operador coma:
                        //     if ((TerrainWall[idx] < 8) ||
                        //        (DontMove = true, (TerrainWall[idx] & 0x20) == 0x20)) {
                        //         DontMove = false;
                        //     }
                        // o sea DontMove = true  <=>  attr >= 8 && !(attr & 0x20),
                        // que es exactamente lo que hace la forma de abajo. Es fiel;
                        // el nombre "walkability" del comentario viejo confundía.
                        int terrIdx = TargetX + TargetY * 0x100;
                        unsigned char terrAttr = ((unsigned char*)&TerrainWallFlags)[terrIdx];
                        if (terrAttr < 8 || (terrAttr & 0x20) == 0x20)
                            DontMoveFlag = 0;   // DontMove = false
                        else
                            DontMoveFlag = 1;   // DontMove = true

                        // La rama de piso de 004ACEF0 no rechaza una animación de
                        // acción/ataque activa. Resuelve el click sobre el terreno
                        // y reemplaza la acción pendiente por un movimiento.
                        // El gate viejo del DLL companion sobre +0x2EC y la acción
                        // ranges made a completed cast permanently block all
                        // subsequent ground clicks.
                        {
                            int srcX = AsCharacter(ent)->PositionX;
                            int srcY = AsCharacter(ent)->PositionY;

                            // IDA 0x4ACEF0 L1344-1381, dos gates que faltaban.
                            //
                            // 1) Mientras el heroe camina (c+748), el inicio
                            //    cacheado (c+904/908) tiene que estar a menos de
                            //    2 tiles de su posicion real; si no, se saltea el
                            //    click (solo ++MouseUpdateTime).  Sin esto el
                            //    port recalculaba la ruta desde un tile que el
                            //    heroe ya habia dejado y mandaba un movimiento
                            //    que arranca en otro lado.
                            // 2) Si el destino es el tile donde ya arranca la
                            //    ruta y sigue caminando, no se re-rutea: solo
                            //    MouseUpdateTime = 0 (IDA LABEL_389).
                            {
                                const int heroGX = (int)(AsCharacter(ent)->Object.Position[0] * 0.01f);
                                const int heroGY = (int)(AsCharacter(ent)->Object.Position[1] * 0.01f);
                                const bool bMoving = (AsCharacter(ent)->Movement != 0);
                                if (bMoving) {
                                    if (abs(srcX - heroGX) >= 2) goto end_tick_inc;
                                    if (abs(srcY - heroGY) >= 2) goto end_tick_inc;
                                }
                                if (bMoving &&
                                    srcX == (int)TargetX && srcY == (int)TargetY) {
                                    MoveDebounceCounter = 0;          // IDA LABEL_389
                                    goto end_tick_inc;
                                }
                            }

                            unsigned int ok = Path_FindRoute(srcX, srcY,
                                                            TargetX, TargetY,
                                                            ent + EntityOffset(0x354), 0.0f);
                            if ((char)ok != '\0') {
                                AsCharacter(ent)->MovementType = 0;
                                Combat_SendMovePathPacket(AsCharacter(ent), AsObject(ent));
                                goto end_tick_inc;
                            }
                        }
                        MoveDebounceCounter = 0;
                    }
                }
            }
                }
    }
    // IDA Player_InputTick (0x4ACEF0 L586-588) NO borra los flags de click cuando
    // el gate de debounce bloquea:
    //     if ( MouseUpdateTime < MouseUpdateTimeMax || MoveLockFlag )
    //         goto LABEL_390;            // == ++MouseUpdateTime; salir
    // Los dos flags solo se limpian en el anti-AFK de L607-611 (boton
    // sostenido 3600 s). O sea el click PENDIENTE sobrevive al bloqueo y lo
    // procesa el primer tick que pase el gate.

end_tick_inc:
    MoveDebounceCounter = MoveDebounceCounter + 1;

    }
end_tick:
    // ── Per-frame entity state update ─────────────────────────────────────────
    Combat_DispatchHeroSkillAttack(Hero);

    // ── HeroTile: atributo de terreno bajo el HÉROE ───────────────────────────
    // IDA Player_InputTick L570-582:
    //     v227 = (std::int64_t)*(float *)(Hero + 16) / 100
    //          + (((std::int64_t)*(float *)(Hero + 20) / 100) << 8);
    //     clamp [0, 0xFFFF]
    //     HeroTile = TerrainMappingLayer1[v227];
    //
    // `HeroTile` es lo que gatea el **techo transparente**: `MoveObjects`
    // (0x4FDC00) pone AlphaTarget=0 en los objetos de techo cuando el héroe
    // entra bajo uno — Lorencia (World 0) tipos 125/126 con HeroTile==4, y
    // Devias (World 2) tipos 81/82/96/98/99 con HeroTile==3 o >=10. Ese bloque
    // YA estaba portado y activo; sólo recibía un HeroTile sin sentido, así que
    // el techo nunca se volvía transparente y tapaba al personaje.
    // Lo leen además Render_Frame (2da pasada de SkillEffect_Render) y
    // Scene_CharSelect_Nav.
    {
        const char* hero = (const char*)Hero;
        if (hero) {
            int gx = (int)(*(const float*)(hero + 16)) / 100;   // world X → celda
            int gy = (int)(*(const float*)(hero + 20)) / 100;   // world Y → celda
            int idx = gx + (gy << 8);
            if (idx < 0)       idx = 0;
            if (idx > 0xffff)  idx = 0xffff;
            WorldMapType = ((unsigned char*)&TerrainMappingLayer1)[idx];
        }
    }
}
