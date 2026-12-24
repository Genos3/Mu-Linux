// Recv.cpp — merged from Recv_Account.cpp, Recv_Character.cpp, Recv_Chat.cpp, Recv_Combat.cpp, Recv_Event.cpp, Recv_Guild.cpp, Recv_Item.cpp, Recv_Party.cpp, Recv_Quest.cpp, Recv_Trade.cpp, Recv_Viewport.cpp, Recv_World.cpp.

#include "stdafx.h"
#include "NetText.h"
#include "ISocket.h"
#include "Text.h"
#include "ITimer.h"
#include "Reconnect.h"
#include "EventTimer.h"
#include "MoveList.h"
#include "Ping.h"
#include "HealthBar.h"
#include "NetRecv.h"
#include "ServerCharacterStats.h"
#include "UserSettings.h"
#include "HWID.h"
#include "ContentCatalog.h"
#include "BuffBar.h"
#include "ChatListBox.h"
#include "EntityName.h"
#include "FrameLimiter.h"
#include "ItemDefines.h"
#include "HeroVitals.h"
#include "Model_CustomAnim.h"
#include "EmoteSound.h"
#include "TextCore.h"
#include "GameServerProtocol.h"
#include "ChaosMixRates.h"
#include "RenderSnapshots.h"

// Recv_Account.cpp — paquetes del server: cuenta y conexión: login, lista de servers, redirect, logout.
//
// Ver Net/Recv/NetRecv.h.


// IDA: FUN_00433A80 ReceiveGGAuth. Pertenece al flujo de protocolo/autenticación,
// no a Party: un 0x73 sin cifrar solicita la respuesta cifrada F1/03/00/F1,
// El 0x73 cifrado pertenecía al pipe GameGuard desactivado.
void ReceiveGGAuth97k(BYTE* packet, int size, bool encrypted)
{
    // El pipe de GameGuard nunca se inicializa en este port.
    // Conserva el bypass existente sin interpretar punteros recibidos por red.
    if (encrypted) return;

    const BYTE reply[6] = { 0xC1, 0x06, 0xF1, 0x03, 0x00, 0xF1 };
    gNetwork.Send(reply, sizeof(reply));
}

// ---------------------------------------------------------------------------
// F1/00 — ReceiveJoinServer  (@ 0x00424010)
// Server saluda tras conectar. Sub-byte Msg[4]: 1=OK, otro=fail.
// ---------------------------------------------------------------------------
void Recv_JoinServer(const BYTE* Msg)
{
    gNetwork.ResetSessionData();
    if (Msg[4] == 1) {
        g_HeroKey      = (unsigned short)(Msg[6] | (Msg[5] << 8));
        // HeroKey (el que usa ClearCharacters vía OpenWorld) tiene que llevar el Key
        // real: con 0, ClearCharacters(0) conservaría las entidades con Key==0
        // (el Hero stale del slot 0) → fantasma renderizado + hover pegado.
        HeroKey   = g_HeroKey;
        CurrentProtocolState   = 2;
        LoginSubState   = 2;          // login sub-state = CredentialInput
        PlayBuffer(27, 0, 0);
        NetLog("NET:    JoinServer OK: HeroKey=%d state→2/2", g_HeroKey);
        // ── F1/05 HWID (desviación MuEmu) ──────────────────────────────────────────
        // El server MuEmu requiere F1/05 SetHwid antes del F1/01 — sin él,
        // CheckHardwareID en Blacklist.cpp considera el HWID vacío como
        // blacklisted y devuelve code 05.
        //
        // DESVIACION (DLL Language.cpp, SendLanguage): F1/04 con el idioma de
        // Config.ini, para que el server elija el idioma de sus mensajes.  Sin
        // selección no se manda y el server usa su default.
        if (gUserSettings.GetLanguage() != USER_LANG_DEFAULT)
            Lang_Send(gUserSettings.GetLanguage());
        HWID_Send();
        gContentCatalog.SendCacheList();   // DESVIACION (Fase 5): caché del catálogo
        gReconnect.OnJoinServer();   // DESVIACION: la reconexión reenvía el login
    } else {
        NetLog("NET:    JoinServer FAIL code=%d → SetErrorMessage(113)", Msg[4]);
        SetErrorMessage(113);        // "Connecting error"
    }
    // Version sanity: bytes 7..11 deben ser Version[i]-i-1. No bloqueante.
}

// ---------------------------------------------------------------------------
// F1/01 — Login result  (inline en ProtocolCore, cases 0..0x11/0xC0..0xD2)
// Sub-byte Msg[4] → mapea a CurrentProtocolState = 20..38.
// ---------------------------------------------------------------------------
void Recv_LoginResult(const BYTE* Msg)
{
    // DESVIACION (DLL Reconnect.cpp): durante la reconexión no se vuelve al login.
    if (gReconnect.OnLoginResult(Msg[4])) return;
    DWORD state;
    switch (Msg[4]) {
        case 0x00: state = 21; break;
        case 0x01: state = 20; break;   // LogIn success → LogIn=2, CheckHack
        case 0x02: state = 22; break;
        case 0x03: state = 23; break;
        case 0x04: state = 24; break;
        case 0x05: state = 25; break;
        case 0x06: state = 26; break;   // version mismatch
        case 0x08: state = 28; break;
        case 0x09: state = 37; break;
        case 0x0A: state = 29; break;
        case 0x0B: state = 30; break;
        case 0x0C: state = 31; break;
        case 0x0D: state = 32; break;
        case 0x11: state = 38; break;
        case 0xC0: case 0xD0: state = 34; break;
        case 0xC1: case 0xD1: state = 35; break;
        case 0xC2: case 0xD2: state = 36; break;
        default:   state = 27; break;
    }
    CurrentProtocolState = state;
    LoginSubState = 3;
    // Log del resultado de login crudo por intento.  Msg[4]=code server,
    // state=nuestro CurrentProtocolState.
    NetLog("NET:  → F1/01 LOGIN-RESULT code=0x%02X -> state=%u (t=%lu)",
           Msg[4], state, (unsigned long)Platform::GetTimer().Ticks());

    // DESVIACIÓN: auto-reintento del PRIMER login fallido con code 0x02.  Contra
    // MuEmu el 1er F1/01 se rechaza (0x02 = pass incorrecta) con datos IDÉNTICOS al
    // 2do intento que SÍ entra (0x01) — quirk del primer paquete C3, no es la
    // contraseña.  Reintentamos UNA sola vez simulando Enter (EnterKeyPressedFlag),
    // que hace que Game_SceneUpdate re-envíe las MISMAS credenciales.  Si la
    // pass fuera realmente incorrecta, el 2do intento también da 0x02 y ahí sí
    // se muestra el error.  Sólo 0x02 — no reintentamos banned/already-online/
    // version-mismatch para no enmascararlos.
    {
        static int s_loginAutoRetried = 0;
        if (Msg[4] == 0x02 && !s_loginAutoRetried) {
            s_loginAutoRetried = 1;
            EnterKeyPressedFlag = 1;   // simula Enter → re-envía el login (mismas creds)
            NetLog("NET:    F1/01 AUTO-RETRY (first 0x02 = likely first-packet quirk)");
        } else {
            s_loginAutoRetried = 0;   // reset en éxito o en 2do fallo
        }
    }
}

// ---------------------------------------------------------------------------
// F1/02 — ReceiveLogOut  (@ 0x004247D0)
// Respuesta del server al packet C1/05/F1/02/<sub> que envía UI_InGameMenu
// (botones Salir / Ir-a-otro-server / Ir-a-otro-char).  Sub-byte Msg[4]:
//   0 = Exit:   WM_DESTROY (cierra el proceso).
//   1 = JoinChar (volver a char-select sin reconectar): mantiene socket,
//       SceneFlag=4, descarga in-game scene, pide F3/00 char list.
//   2 = JoinSrv (volver a server-select): cierra socket, SceneFlag=2,
//       reset login init flags, vuelve a Scene_Login_ServerSelect.
//
// IDA hace además un ack-resend del packet cuando bEncrypted=false (echo),
// pero para nuestro flujo MuEmu-encrypted basta con la transición de estado.
// ---------------------------------------------------------------------------
void Recv_LogOut(const BYTE* Msg)
{
    BYTE sub = Msg[4];
    if (sub == 1) gNetwork.ResetCharacterData();
    else gNetwork.ResetSessionData();
    NetLog("NET:    F1/02 LogOut sub=%d gs=%d", sub, (int)SceneFlag);

    if (sub == 0) {
        // Exit: WM_DESTROY → WndProc cleanup → PostQuitMessage
        gWindow.RequestCloseApplication();
        return;
    }

    if (sub == 1) {
        // JoinChar — back to char-select, keep connection open
        if (SceneFlag == 5) {
            StopMusic();
            AllStopSound();
            Item_ReturnPickedItem();              // CharPreview_Refresh
            ReleaseMainData();
        }
        SceneFlag = 4;                // SceneFlag = CharSelect
        LoginSubState = 0;                // sub-state reset (will be set to 0x14/0x15 by EnterWorldTick init)
        LoginNextSubState = 0;
        CurrentProtocolState = 50;               // CurrentProtocolState
        // RESET de las guardas de init de escena. EnterWorldTick (state=4) y
        // CharSelectTick (state=5) tienen guardas de init (IDA: DAT_083a7c4b/4c) que
        // sólo permiten re-inicializar la escena la PRIMERA vez. Sin reset, el
        // substate LoginSubState heredado del primer login (0x1c, post-OK-click)
        // dispararía un F3/03 select-char inmediato → el server respondería con
        // JoinMapServer → el cliente recargaría el mapa en vez de mostrar char-select.
        CharSelectSceneInitialized = 0;
        InitMainScene = 0;                // CharSelect per-tick init
        EnableMainRender = 0;                // IDA: EnableMainRender (0x083A7C10)
        MouseDblClickFlag = 0;                // double-click flag
        MouseLButtonPush = 0;                // single-click flag
        SelectedHero = -1;               // selected slot
        SelectedCharConfirm = -1;               // creation slot
        // Manda el pedido de lista de personajes F3/00 vía gNetwork.Send para que
        // salga como C3 (encriptado) con el contador de serial correcto + chain-XOR. Los
        // envíos C1 planos, sin serial, el server los descartaba en silencio en
        // CheckSerial (SocketManager.cpp:328-330) — lee DecBuff[1] como
        // DecSerial y rechaza el paquete si se rompe la monotonía.
        BYTE pkt[4] = { 0xC1, 0x04, 0xF3, 0x00 };
        NetLog("NET:    F3/00 char-list request (post-JoinChar)");
        gNetwork.Send(pkt, 4);

        // ── Cola de ReceiveLogOut ──────────────────────────────────────────────────
        // IDA 0x4247D0 LABEL_117: DESPUÉS del send, la rama sub==1 hace
        // `CurrentProtocolState = 0` e `InitGame()`, igual que la rama sub==2.
        // El `World = -1` de InitGame importa porque nuestro RequestTerrainHeight
        // (Terrain_Utils.cpp) gatea con `World < 0` en vez del `SceneFlag != 5` del
        // original — una desviación deliberada por el orden del JoinMapServer. Con el
        // World anterior y su heightmap todavía cargado, CreateCharacterPointer le
        // daría a cada personaje del char-select la altura del terreno de ese mapa.
        CurrentProtocolState = 0;                // CurrentProtocolState
        InitGame();
        return;
    }

    if (sub == 2) {
        // JoinSrv — back to login/server-select, close socket
        if (SceneFlag == 5) {
            StopMusic();
            AllStopSound();
            Item_ReturnPickedItem();
            ReleaseMainData();
        }
        CWsctlc_Close(reinterpret_cast<uintptr_t>(SocketClient));  // Net_Disconnect (close socket)
        ReleaseCharacterSceneData(); // IDA: ReleaseCharacterSceneData (0x005102C0)
        SceneFlag = 2;                // SceneFlag = Login
        LoginSubState = 0;                // sub-state = ServerSelect
        LoginNextSubState = 0;
        CurrentProtocolState = 0;                // CurrentProtocolState
        ConnectionCheckEnable = 0;                // ConnectionCheckEnable
        InitLogIn = 0;                // InitLogIn
        CharSelectSceneInitialized = 0;
        InitMainScene = 0;                // InitMainScene
        EnableMainRender = 0;                // IDA: EnableMainRender (0x083A7C10)
        InitGame();
        return;
    }
}

// ---------------------------------------------------------------------------
// F4/04 — CustomServerList (ConnectServer CCCustomServerListSend)
// Pobla la tabla local de nombres ServerNameTable (stride 300, indexada por
// ServerCode/20) que ReceiveServerList (F4/02) lee para el nombre de cada
// grupo. Formato (C2 header):
//   [C2][sizeHB][sizeLB][F4][04][countHB][countLB] + count × {WORD ServerCode; char Name[32]}
//   → entry stride 34 bytes.
// ---------------------------------------------------------------------------
void Recv_CustomServerList(const BYTE* Msg)
{
    int count = (Msg[5] << 8) | Msg[6];   // SET_NUMBERHB/LB → HB en [5], LB en [6]
    const BYTE* p = Msg + 7;
    for (int i = 0; i < count && i < 24; i++) {
        unsigned short serverCode = (unsigned short)(p[0] | (p[1] << 8));
        const char* name = (const char*)(p + 2);
        int group = serverCode / 20;
        if (group >= 0 && group < 24)
            NetText::FromServer(ServerNameTable + 300 * group, 32, name, 32);  // deja hueco null-term
        p += 34;
    }
    NetLog("NET:  → F4/04 CustomServerList count=%d (names populated)", count);
}

// ---------------------------------------------------------------------------
// F4/02 — ReceiveServerList  (@ 0x00423E10)  — port FIEL desde IDA.
// Lista de game servers publicada por el ConnectServer. Cada entrada trae
// {WORD ServerCode; BYTE UserTotal; pad} (stride 4). UserTotal (0..100) es el
// load que Scene_Login_ServerSelect Pass 4 dibuja como cuadros llenos.
// El nombre de cada grupo se copia desde ServerNameTable (poblada por F4/04).
// Layout del display array (ServerListBuffer, stride 542 por slot):
//   +0x14 num_channels · +0x2c channel_id (stride 26) · +0x2e load (stride 26)
// Slot destino = 23 - (ServerCode/20)  (o 24 para el grupo evento 12).
// ---------------------------------------------------------------------------
void Recv_ServerList(const BYTE* Msg)
{
    unsigned char count = Msg[5];
    ServerListCount = count;

    // Clear num_channels (+0x14) de todos los slots (25). Repuebla desde el
    // paquete; esto también elimina la entrada estática "MuServer" del slot 0.
    for (int s = 0; s < 25; s++)
        *(unsigned char*)(ServerListBuffer + 542 * s + 0x14) = 0;

    if (count == 0)
        return;

    const BYTE* entry = Msg + 6;
    for (int i = 0; i < count; i++, entry += 4) {
        unsigned short serverCode = (unsigned short)(entry[0] | (entry[1] << 8));
        unsigned char  load       = entry[2];
        int group = serverCode / 20;
        int slot;
        if (group == 12) {
            slot = 24;
            // grupo evento: nombre desde GlobalText[559] (si existe)
            if (GlobalText[559]) Platform::TextCopy(DisplaySlot24Name, (const char*)GlobalText[559], 20);
        } else {
            slot = 23 - group;
            if (slot < 0 || slot > 24) continue;
            // nombre desde la tabla local poblada por F4/04
            Platform::TextCopy(ServerListBuffer + 542 * slot, ServerNameTable + 300 * group, 20);
        }
        char* slotBase = ServerListBuffer + 542 * slot;
        unsigned char chan = *(unsigned char*)(slotBase + 0x14);   // num_channels actual
        *(unsigned short*)(slotBase + 0x2c + 26 * chan) = serverCode;  // channel_id
        *(unsigned char*) (slotBase + 0x2e + 26 * chan) = load;        // load (UserTotal)
        *(unsigned char*) (slotBase + 0x14) = chan + 1;               // ++num_channels
    }
    NetLog("NET:  → F4/02 ServerList parsed count=%d (loads applied)", count);
}

// ---------------------------------------------------------------------------
// F4/03 — Server redirect: cerrar socket, reconnect a (IpAddr, port)
// ---------------------------------------------------------------------------
void Recv_Redirect(const BYTE* Msg)
{
    char IpAddr[16] = {0};
    // Msg+4..Msg+19 = IP string (16 bytes), Msg+20..21 = port
    for (int i = 0; i < 15 && Msg[4 + i]; ++i) IpAddr[i] = (char)Msg[4 + i];
    unsigned short port = (unsigned short)(Msg[20] | (Msg[21] << 8));

    NetLog("NET:    Redirect → Disconnect + Connect(%s:%d)", IpAddr, port);
    // Salimos del modo ConnectServer: el socket nuevo habla con el GameServer,
    // que responderá con JoinServer (F1/00) y arranca el login normal.
    // Reactivamos la capa MuEmu (byte-XOR) que el GameServer sí usa.
    gNetwork.EndConnectServerSession();
    MuEmu::SetActive(true);
    CWsctlc_Close(reinterpret_cast<uintptr_t>(SocketClient));   // Net_Disconnect
    CreateSocket(IpAddr, port);                   // Net_Connect
    g_bGameServerConnected = 1;                              // g_bGameServerConnected
}

// ---------------------------------------------------------------------------
// F4/05 — Vuelta a estado Connecting
// ---------------------------------------------------------------------------
void Recv_BackToConnecting(void)
{
    CurrentProtocolState = 1;
    LoginSubState = 1;
}

// 0xF1
void NetRecv_F1(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    switch (sub) {
        case 0x00:
            NetLog("NET:  → F1/00 JoinServer result=%d hero=%d",
                   Msg[4], Msg[5] | (Msg[6] << 8));
            Recv_JoinServer(Msg);
            break;
        case 0x01:
            NetLog("NET:  → F1/01 LoginResult code=%02X", Msg[4]);
            Recv_LoginResult(Msg);
            break;
        case 0x02:
            NetLog("NET:  → F1/02 LogOut sub=%02X", Msg[4]);
            Recv_LogOut(Msg);
            break;
        default:
            NetLog("NET:  → F1/%02X unhandled", sub);
            break;
    }
}

// 0xF4
void NetRecv_F4(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    switch (sub) {
        case 0x02:
            NetLog("NET:  → F4/02 ServerList count=%d", Msg[5]);
            Recv_ServerList(Msg);
            break;
        case 0x04:
            NetLog("NET:  → F4/04 CustomServerList");
            Recv_CustomServerList(Msg);
            break;
        case 0x03:
            NetLog("NET:  → F4/03 Redirect ip=%.15s port=%d",
                   (const char*)(Msg + 4), Msg[20] | (Msg[21] << 8));
            Recv_Redirect(Msg);
            break;
        case 0x05:
            NetLog("NET:  → F4/05 BackToConnecting");
            Recv_BackToConnecting();
            break;
        default:
            NetLog("NET:  → F4/%02X unhandled", sub);
            break;
    }
}

// 0x0E
void NetRecv_0E(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    if (!Msg || Size != sizeof(Proto::PMSG_LIVE_CLIENT_SEND)) return;
    Proto::PMSG_LIVE_CLIENT_SEND packet;
    memcpy(&packet, Msg, sizeof(packet));
    gPing.Receive(packet.TickCount);
}

// 0x03
void NetRecv_03(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // HackPacketCheck.txt del server marca el opcode 3 (MainCheck) con
    // Encrypt=1: el ACK tiene que salir C3.  Mandado como C1 plano (con el
    // MuEmu byte-XOR) el server ve encrypt=0 → "Packet encryption error"
    // (Index: 3, Value: -1, Encrypt: [0][1]) → CloseClient.
    //
    // gNetwork.Send wrap correcto: chain-XOR + serial counter
    // + SimpleModulus + envelope C3.
    NetLog("NET:  → op=0x03 MainCheck challenge size=%d, sending ACK (C3)", Size);
    if (Platform::GetSocket().IsOpen(SocketClientSocket) && Size >= 3) {
        BYTE ack[16];
        int ackSize = Size > (int)sizeof(ack) ? (int)sizeof(ack) : Size;
        ack[0] = 0xC1;
        ack[1] = (BYTE)ackSize;
        ack[2] = 0x03;
        // Devuelve la clave como eco (el server no valida cuando MainChecksum=0)
        if (Size > 3) {
            memcpy(ack + 3, Msg + 3, ackSize - 3);
        }
        gNetwork.Send(ack, ackSize);
    }
}

// 0x73
void NetRecv_73(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: FUN_00433A80 ReceiveGGAuth (no pertenece a Party).
    NetLog("NET:  → 0x73 GGAuth size=%d encrypted=%d", Size, (int)bEncrypted);
    ReceiveGGAuth97k(Msg, Size, bEncrypted);
}

// Recv_Character.cpp — paquetes del server: el personaje propio: lista, creación, entrada al mapa, stats, vida y maná.
//
// Ver Net/Recv/NetRecv.h.


void Recv_NewCharacterInfo(const BYTE* Msg, int Size)
{
    if (Size < sizeof(Proto::PMSG_NEW_CHARACTER_INFO_SEND)) return;
    BYTE* CA = (BYTE*)(uintptr_t)CharacterAttribute;
    if (!CA) return;
    Proto::PMSG_NEW_CHARACTER_INFO_SEND packet;
    memcpy(&packet, Msg, sizeof(packet));

    // DESVIACION MuEmu: Protocol.h, PMSG_NEW_CHARACTER_INFO_SEND (F3/E0).
    *(WORD*)(CA + 0x0E) = ClampToWord(packet.Level);
    *(WORD*)(CA + 0x54) = ClampToWord(packet.LevelUpPoint);
    *(WORD*)(CA + 0x14) = ClampToWord(packet.Strength);
    *(WORD*)(CA + 0x16) = ClampToWord(packet.Dexterity);
    *(WORD*)(CA + 0x18) = ClampToWord(packet.Vitality);
    *(WORD*)(CA + 0x1A) = ClampToWord(packet.Energy);
    *(WORD*)(CA + 0x1C) = ClampToWord(packet.Life);
    *(WORD*)(CA + 0x20) = ClampToWord(packet.MaxLife);
    *(WORD*)(CA + 0x1E) = ClampToWord(packet.Mana);
    *(WORD*)(CA + 0x22) = ClampToWord(packet.MaxMana);
    *(WORD*)(CA + 0x24) = ClampToWord(packet.BP);
    *(WORD*)(CA + 0x26) = ClampToWord(packet.MaxBP);
    *(WORD*)(CA + 0x2E) = ClampToWord(packet.FruitAddPoint);
    *(WORD*)(CA + 0x30) = ClampToWord(packet.MaxFruitAddPoint);
    *(DWORD*)(CA + 0x10) = packet.Experience;
    *(DWORD*)(CA + 0x34) = packet.NextExperience;
    gMoveList.SetResets(packet.ViewReset);
    gHeroVitals.SetCurrent(VITAL_LIFE, packet.Life);
    gHeroVitals.SetMax(VITAL_LIFE, packet.MaxLife);
    gHeroVitals.SetCurrent(VITAL_MANA, packet.Mana);
    gHeroVitals.SetMax(VITAL_MANA, packet.MaxMana);
    gHeroVitals.SetCurrent(VITAL_AG, packet.BP);
    gHeroVitals.SetMax(VITAL_AG, packet.MaxBP);
}

BYTE s_PendingSkillKey[10];

bool s_HasPendingSkillKey = false;

void ApplySkillKeyMap(void)
{
    if (!s_HasPendingSkillKey || !CharacterAttribute) return;
    const int hero = (int)SelectedHero;                  // SelectedHero
    if (hero < 0 || hero > 4) return;

    BYTE* attr   = (BYTE*)(uintptr_t)CharacterAttribute;
    BYTE* keyMap = attr + 215 + (hero << 6);
    memset(keyMap, 0xFF, 0x40);
    int applied = 0;
    for (int i = 0; i < 10; ++i) {
        const BYTE sk = s_PendingSkillKey[i];
        if (sk == 255) continue;
        for (int j = 0; j < 64; ++j) {
            if (sk == attr[j + 87]) { keyMap[j] = (BYTE)i; ++applied; break; }
        }
    }
    NetLog("NET:    skill-keys aplicadas: %d de 10 (hero=%d)", applied, hero);
}

// DESVIACION MuEmu: Protocol.h, PMSG_NEW_CHARACTER_CALC_SEND (F3/E1).
// Los recursos se actualizan una vez; los cálculos derivados conservan prioridad.
void Recv_NewCharacterCalc(const BYTE* Msg, int Size)
{
    if (Size < sizeof(Proto::PMSG_NEW_CHARACTER_CALC_SEND)) return;
    BYTE* CA = (BYTE*)(uintptr_t)CharacterAttribute;
    if (!CA) return;
    Proto::PMSG_NEW_CHARACTER_CALC_SEND packet;
    memcpy(&packet, Msg, sizeof(packet));
    *(WORD*)(CA + 0x1C) = ClampToWord(packet.ViewCurHP);
    *(WORD*)(CA + 0x20) = ClampToWord(packet.ViewMaxHP);
    *(WORD*)(CA + 0x1E) = ClampToWord(packet.ViewCurMP);
    *(WORD*)(CA + 0x22) = ClampToWord(packet.ViewMaxMP);
    *(WORD*)(CA + 0x24) = ClampToWord(packet.ViewCurBP);
    *(WORD*)(CA + 0x26) = ClampToWord(packet.ViewMaxBP);
    gHeroVitals.SetCurrent(VITAL_LIFE, packet.ViewCurHP);
    gHeroVitals.SetMax(VITAL_LIFE, packet.ViewMaxHP);
    gHeroVitals.SetCurrent(VITAL_MANA, packet.ViewCurMP);
    gHeroVitals.SetMax(VITAL_MANA, packet.ViewMaxMP);
    gHeroVitals.SetCurrent(VITAL_AG, packet.ViewCurBP);
    gHeroVitals.SetMax(VITAL_AG, packet.ViewMaxBP);
    gServerCharacterStats.Set(packet);
    gServerCharacterStats.Apply(CA);
}

// ── Globals del state machine de login (mapping IDA → nuestro codebase) ────
// IDA                            | nuestro
// -------------------------------|----------------------------
// CurrentProtocolState           | CurrentProtocolState (server response code)
// 0x083A7C14                  | LoginSubState (login sub-state)
// HeroKey                        | g_HeroKey (nuevo)

unsigned short g_HeroKey = 0;

// Compatibilidad de ciclo de vida: MuEmu puede entregar 0x5C mientras F3/03
// todavía está dentro de OpenWorld. El binario procesa el viewport sobre un
// héroe ya reconstruido; en nuestro pump reentrante la asociación podía caer
// en el slot anterior y el reinicio del pool la borraba. Se conserva sólo la
// fila ya creada por FUN_00434DC0 y se aplica al nuevo héroe al terminarlo.
bool s_IsRebuildingHero = false;

bool s_HasPendingHeroGuildMark = false;

short s_PendingHeroGuildMarkRow = -1;

// ---------------------------------------------------------------------------
// F3/00 — ReceiveCharacterList  (@ 0x00424240)
// Lista de personajes del account después de login OK.
//
// PACKET LAYOUT (post-C3 decrypt; Msg = full C1-framed buffer):
//   Msg[0] = 0xC1
//   Msg[1] = plainLen (size byte)
//   Msg[2] = 0xF3 (opcode)
//   Msg[3] = 0x00 (sub)
//   Msg[4] = count (número de chars en la cuenta, 0..5)
//   Msg[5+k*26 .. Msg[5+k*26+25]] = record k
//
// PER-RECORD (stride 26 bytes):
//   +0     slot (BYTE)        — índice de slot 0..4
//   +1..10 Name[10]           — nombre ASCII (puede no estar null-terminated)
//   +11    reserved
//   +12,13 Level (WORD LE)
//   +14    CtlCode (BYTE)     — bit 4 (0x10) = AccountBlockItem
//   +15..25 CharSet[11]       — equipment data; CharSet[0] codifica clase
//
// Acciones:
//   1. Reset entity slot active flags (CharactersClient+0x2D2 = 0)
//   2. Para cada record: CreateHero(slot, class, 0, x, y, rotate)
//      donde x=slot*100, y=slot*50-50, rotate=(slot-1)*15
//   3. Escribe Level (entity+0x1BE), CtlCode (entity+0x1C0), Name (entity+0x1C1..)
//   4. (TODO) ChangeCharacterExt(slot, &CharSet[1]) — visualiza equipment
//   5. CurrentProtocolState = 51 (entra a estado char-select activo)
// ---------------------------------------------------------------------------
void Recv_CharList(const BYTE* Msg, int Size)
{
    // DESVIACION (DLL Reconnect.cpp): durante la reconexión se entra directo
    // con el mismo personaje, sin pasar por char-select.
    if (gReconnect.OnCharacterList()) return;
    const int CHAR_STRIDE  = CHARACTER_STRIDE;
    const int CHAR_SLOT_AT = (int)EntityOffset(0x2D2);   // entity+0x2D2 = "selected" flag
    const int MAX_PREVIEW  = 5;            // slots renderizados en char-select

    // 1) Limpiar flags de los 5 slots previos
    for (int i = 0; i < MAX_PREVIEW; ++i) {
        BYTE* slot = (BYTE*)(uintptr_t)(CharactersClient + i * CHAR_STRIDE);
        // El campo +0 (active) lo (re)setea CreateHero. Aquí limpiamos el flag
        // de "char seleccionado" que el F3/01 ChangeCharacter marca con 1.
        slot[CHAR_SLOT_AT] = 0;
    }

    BYTE count = Msg[4];
    NetLog("NET:    F3/00 char count=%d", count);

    if (count == 0) {
        CurrentProtocolState = 51;
        return;
    }

    if (count > MAX_PREVIEW) count = MAX_PREVIEW;

    // PMSG_CHARACTER_LIST (0.97.40): slot, Name[40], padding, Level, CtlCode,
    // CharSet[11]; 56 bytes por registro.
    const int NAME = (int)NetText::CharacterNameSize;
    const BYTE* rec = Msg + 5;
    for (int i = 0; i < (int)count; ++i, rec += NAME + 16) {
        BYTE  slot     = rec[0];
        WORD  level    = (WORD)(rec[NAME + 2] | (rec[NAME + 3] << 8));
        BYTE  ctlCode  = rec[NAME + 4];
        BYTE  csByte0  = rec[NAME + 5];

        // class = ((CharSet[0] >> 4) | (CharSet[0] & 0x10)) >> 1
        int   klass    = ((csByte0 >> 4) | (csByte0 & 0x10)) >> 1;

        // Posición de preview por slot
        float x        = (float)slot * 100.0f;
        float y        = (float)slot * 50.0f - 50.0f;
        float rotate   = (float)((int)slot - 1) * 15.0f;

        unsigned char* c = CreateHero((int)slot, klass, 0, x, y, rotate);
        if (!c) {
            NetLog("NET:    F3/00 slot=%d CreateHero FAILED", slot);
            continue;
        }

        // entity+0x1BE = Level (WORD)
        AsCharacter(c)->Level = level;
        // entity+0x1C0 = CtlCode (BYTE)
        c[EntityOffset(0x1C0)] = ctlCode;
        char name[EntityName::Capacity];
        NetText::FromServer(name, sizeof(name), rec + 1, NAME);
        EntityName::Set(c, name);
        // entity+444 (0x1BC) = clase (BYTE) — lo necesita Recv_JoinMapServer para
        // propagarlo a la entidad del héroe al entrar al mundo.
        AsCharacter(c)->Class = (BYTE)klass;

        NetLog("NET:    F3/00 slot=%d class=%d level=%d name='%s'",
               slot, klass, level, name);

        // Equipment visuals: CharSet[1..10] (10 bytes packed).
        // Pipeline ya completo (LevelConvert + DeleteBug + CreateBug + ChangeCharacterExt).
        ChangeCharacterExt((int)slot, (BYTE*)&rec[NAME + 6]);

        // CreateHero llamó SetPlayerStop con las alas todavía en -1, así que
        // dejó action=1 (idle pegado al piso). Re-llamamos ahora que las alas
        // están equipadas para que action pase a 9 (float-idle) y los chars
        // con alas aparezcan flotando como en el cliente original.
        SetPlayerStop(AsCharacter(c));
    }

    // CurrentProtocolState = 51 → Scene_CharSelect lo usa como gate de render
    CurrentProtocolState = 51;
}

// ---------------------------------------------------------------------------
// F3/01 — ReceiveCreateCharacter  (@ 0x00424390)
// Server response al "create character" lanzado desde Scene_CharSelect.
// Layout (C1):
//   [0]=C1 [1]=len [2]=F3 [3]=01 [4]=result
//     result==1 → success. payload at [5..] (PMSG_CHARACTER_CREATE_SEND, 0.97.40):
//       [5..44]  Name (40B)
//       [45]     SlotIndex
//       [46..]   equipment
//     result==2 → blocked (CurrentProtocolState=55)
//     other     → failed  (CurrentProtocolState=54)
// Si tiene éxito: CreateHero en el slot, setea los flags de la entidad, copia el nombre, CurrentProtocolState=53.
// Ported verbatim from IDA reference 00424390_ReceiveCreateCharacter.c.
// ---------------------------------------------------------------------------
void Recv_CreateChar(const BYTE* Msg)
{
    BYTE result = Msg[4];
    if (result == 1) {
        BYTE slot = Msg[5 + NetText::CharacterNameSize];
        // Posición preview: y = slot*50 - 50, x = slot*100
        float x = (float)slot * 100.0f;
        float y = (float)slot * 50.0f - 50.0f;
        // CharSelPageSlot: low byte = class, high byte = skin
        int klass = (int)(CharSelPageSlot & 0xFF);
        int skin  = (int)((CharSelPageSlot >> 8) & 0xFF);
        unsigned char* c = CreateHero((int)slot, klass, skin, x, y, 0.0f);
        CurrentProtocolState = 53;  // CurrentProtocolState — char created OK
        if (!c) {
            NetLog("NET:    F3/01 slot=%d CreateHero FAILED", slot);
            return;
        }
        // +446 (WORD) = 1 — selected/visible flag; el nombre va desde Msg+5.
        *(WORD*)(c + EntityOffset(446)) = 1;
        char name[EntityName::Capacity];
        NetText::FromServer(name, sizeof(name), Msg + 5, NetText::CharacterNameSize);
        EntityName::Set(c, name);
        NetLog("NET:    F3/01 slot=%d class=%d created", slot, klass);
    } else if (result == 2) {
        CurrentProtocolState = 55;  // blocked / name-taken
        NetLog("NET:    F3/01 create blocked (result=2)");
    } else {
        CurrentProtocolState = 54;  // generic failure
        NetLog("NET:    F3/01 create failed (result=%d)", result);
    }
}

// ---------------------------------------------------------------------------
// F3/02 — ReceiveDeleteCharacter (inline en ProtocolCore @ 0x004389A0:1581)
// Layout (C1): [0]=C1 [1]=len [2]=F3 [3]=02 [4]=result
//   result==1 → success → CurrentProtocolState = 57 (0x39)
//   else      → failed  → DeleteCharResult = result; CurrentProtocolState = 58 (0x3A)
// La eliminación visual del slot ocurre en respuesta al state 57 vía Scene_CharSelect.
// ---------------------------------------------------------------------------
void Recv_DeleteChar(const BYTE* Msg)
{
    BYTE result = Msg[4];
    if (result == 1) {
        CurrentProtocolState = 57;
        NetLog("NET:    F3/02 delete OK");
    } else {
        DeleteCharResult = result;
        CurrentProtocolState = 58;
        NetLog("NET:    F3/02 delete failed reason=%d", result);
    }
}

// ---------------------------------------------------------------------------
// F3/03 — ReceiveJoinMapServer  (@ 0x00425840, IDA: ReceiveJoinMapServer/3204B)
// El servidor confirma la entrada al mundo. Layout del packet (rama bEncrypted):
//   Msg[ 4] = PosX (grid)
//   Msg[ 5] = PosY (grid)
//   Msg[ 6] = World (map number, 0..16)
//   Msg[ 7] = Direction (0..7) → Rotation = (Direction-1)*45°
//   Msg[ 8.. 9] = stat dword (strength offset)
//   Msg[16..17] = HP / first stat word
//   Msg[44]     = anti-skill bonus
//   Msg[45]     = magic bonus
//   ... (resto: stats, monedas, atributos)
//
// Pipeline IDA (líneas 124-386):
//   1. Hash-table re-key sobre CharacterMachine / CharacterAttribute (anti-tamper, no-op).
//   2. Volcar palabras stat de Msg+8..+50 a CharacterAttribute+0x10..+0x30.
//   3. World = Msg[6]; OpenWorld(World) — carga mapa, terrain, tiles.
//   4. HeroIndex = rand() % 400; v50 = CharactersClient + 916*HeroIndex.
//   5. CreateCharacterPointer(v50, 390, PosX, PosY, (Direction-1)*45);
//   6. Hero = v50; Hero+0x1DC = HeroKey; Hero+444 = char.class; Hero+445 = 0;
//      Hero+746 = Msg[44]; Hero+448 = Msg[45]; Hero+132 = 1; SetCharacterClass(Hero).
//   7. Copia 11 bytes de CharacterAttribute → Hero+449.
//   8. Reset 12 quest slots (Hero+540..+540+12*68).
//   9. Hero+459 = 0; CreateEffect(1265 = teleport-in, &Hero.pos, &Hero.angle, &Hero+232,
//      0, Hero, -1, 0, 0).
//  10. CurrentProtocolState = 61; LockInputStatus = 0; CheckIME_Status(1, 0).
//  11. Si World < 11 || > 16: StopBuffer(110, 1) (silenciar dungeon BGM).
//
// La rama bEncrypted=false es un re-handshake GameGuard (build/firma de packet
// 5 bytes XOR); sin GG real basta con el state advance.
// ---------------------------------------------------------------------------
void Recv_JoinMapServer(const BYTE* Msg, int bEncrypted)
{
    gNetwork.ResetCharacterData();
    // El F3/03 que envía el server MuEmu (Protocol.cpp GDCharacterInfoSend →
    // DataServer → DGCharacterInfoRecv → cliente) llega con bEncrypted=false: el
    // dispatcher nunca lo setea. El IDA original 0.97K diferenciaba ambos paths
    // para soportar re-handshakes de GameGuard; nuestro server MuEmu no usa GG,
    // así que ejecutamos siempre el world-load path (no hacer early-return).
    (void)bEncrypted;

    // Debe activarse antes de OpenWorld: ése es el tramo que permite que el
    // socket procese 0x5C de forma reentrante mientras el pool aún contiene
    // la entidad anterior del héroe.
    s_IsRebuildingHero = true;
    s_HasPendingHeroGuildMark = false;

    const BYTE PosX      = Msg[4];
    const BYTE PosY      = Msg[5];
    const BYTE world     = Msg[6];
    const BYTE direction = Msg[7];

    // (1-2) Stat parse — populate CharacterAttribute from packet bytes 8..50.
    // Sin esto el panel C aparece con todo en 0 (stat points, HP cur, mana,
    // damage, etc.).  Layout per IDA ReceiveJoinMapServer (lines 166-200):
    //
    //   ReceiveBuffer offset → CharacterAttribute offset
    //   ----------------------------------------------------
    //    +8  (dword)  → CA+16  (current experience)
    //   +12  (dword)  → CA+52  (next-level experience)
    //   +16  (word)   → CA+84  (zone level)
    //   +18  (word)   → CA+20  (Strength)
    //   +20  (word)   → CA+22  (Agility / Dexterity)
    //   +22  (word)   → CA+24  (Vitality)
    //   +24  (word)   → CA+26  (Energy)
    //   +26  (word)   → CA+28  (HP current)
    //   +28  (word)   → CA+32  (HP max)
    //   +30  (word)   → CA+30  (MP current)
    //   +32  (word)   → CA+34  (MP max)
    //   +34  (word)   → CA+36
    //   +36  (word)   → CA+38
    //   +46  (word)   → CA+46  (LevelUpPoint = available stat points)
    //   +48  (word)   → CA+48  (max LevelUpPoint)
    //
    //   CA+40, CA+42, CA+44 cleared to 0.
    if (CharacterAttribute) {
        BYTE* CA = (BYTE*)CharacterAttribute;
        const BYTE* RB = Msg;

        // Experience
        *(DWORD*)(CA + 16) = *(const DWORD*)(RB +  8);   // current
        *(DWORD*)(CA + 52) = *(const DWORD*)(RB + 12);   // next

        // Zone level + stats
        *(WORD*)(CA + 84) = *(const WORD*)(RB + 16);
        *(WORD*)(CA + 20) = *(const WORD*)(RB + 18);     // Strength
        *(WORD*)(CA + 22) = *(const WORD*)(RB + 20);     // Agility
        *(WORD*)(CA + 24) = *(const WORD*)(RB + 22);     // Vitality
        *(WORD*)(CA + 26) = *(const WORD*)(RB + 24);     // Energy

        // HP / MP
        *(WORD*)(CA + 28) = *(const WORD*)(RB + 26);     // HP cur
        *(WORD*)(CA + 32) = *(const WORD*)(RB + 28);     // HP max
        *(WORD*)(CA + 30) = *(const WORD*)(RB + 30);     // MP cur
        *(WORD*)(CA + 34) = *(const WORD*)(RB + 32);     // MP max

        // Misc stats
        *(WORD*)(CA + 36) = *(const WORD*)(RB + 34);
        *(WORD*)(CA + 38) = *(const WORD*)(RB + 36);

        // Reset PvP/etc fields
        *(BYTE*)(CA + 40) = 0;
        *(WORD*)(CA + 42) = 0;
        *(WORD*)(CA + 44) = 0;

        // ** LevelUpPoint (stat points to allocate) **
        *(WORD*)(CA + 46) = *(const WORD*)(RB + 46);     // available
        *(WORD*)(CA + 48) = *(const WORD*)(RB + 48);     // max

        // PMSG_CHARACTER_INFO_SEND (F3/03) trae Money (DWORD) en offset 40 — la
        // struct NO es pack(1): tras MaxBP (WORD@36) hay 2 bytes de padding porque
        // Money (DWORD) se alinea a 4 → offset 40. El zen se muestra desde
        // CharacterMachine+1352 (= CharacterMachinePtr+1352).
        if (CharacterMachinePtr != 0) {
            DWORD money = *(const DWORD*)(RB + 40);
            *(DWORD*)((BYTE*)(uintptr_t)CharacterMachinePtr + 1352) = money;
            NetLog("NET:    F3/03 Money=%u -> CharacterMachine+1352", money);
        }

        // PMSG_CHARACTER_INFO_SEND trae PKLevel (BYTE) justo después de Money →
        // offset 44. El render aplica el tinte rojo (1.0,0.1,0.1) cuando
        // entity+0x2EA >= 6 (Entity_UpdateRender.cpp). Entity_Spawn inicializa ese
        // campo en 3 para los mobs, pero el HÉROE no pasa por ese path, así que se
        // guarda el PKLevel real que manda el server.
        if (Hero) {
            BYTE pk = RB[44];
            if (pk > 6) pk = 0;                   // valor fuera de rango → normal
            *(BYTE*)((BYTE*)(uintptr_t)Hero + EntityOffset(0x2ea)) = pk;
            NetLog("NET:    F3/03 PKLevel=%u -> hero+0x2EA", (unsigned)pk);
        }

        NetLog("NET:    F3/03 stats: Str=%u Agi=%u Vit=%u Ene=%u HP=%u/%u MP=%u/%u "
               "LevelUpPts=%u(CA+84) ResetPts=%u/%u(CA+46/48)",
               *(WORD*)(CA + 20), *(WORD*)(CA + 22),
               *(WORD*)(CA + 24), *(WORD*)(CA + 26),
               *(WORD*)(CA + 28), *(WORD*)(CA + 32),
               *(WORD*)(CA + 30), *(WORD*)(CA + 34),
               *(WORD*)(CA + 84),
               *(WORD*)(CA + 46), *(WORD*)(CA + 48));

        // Volcado hex de la región del paquete con los stats, para verificación
        char hexBuf[256];
        int hexN = 0;
        hexN = Platform::TextFormat(hexBuf, "NET:    F3/03 RB[8..50] hex:");
        for (int i = 8; i <= 50 && hexN < (int)sizeof(hexBuf) - 4; ++i) {
            hexN += Platform::TextFormat(hexBuf + hexN, " %02X", RB[i]);
        }
        NetLog("%s", hexBuf);
    }

    // (3) World setup: mapa, terreno, tiles.
    gMapManager.SetCurrentMap(world);

    // WIPE del entity pool de slots stale del CharSelect ANTES de OpenWorld +
    // hero spawn: si no, los slots de chars del CharSelect quedan activos con sus
    // nombres en +0x1C1 y aparecen como "NPCs" fantasma cuando el hover detect
    // los recoge.
    //
    // Wipea TODOS los slots (FULL: slot[0]=0 + 0x84=0 + 0x160=0 + 0x1C1=0) — el
    // nuevo hero se crea via CreateCharacterPointer a unas líneas más abajo
    // (paso 4-5) en un slot random. Los mobs/players del world via 0x12/0x13
    // viewport packets llegan DESPUÉS del OpenWorld y populan el pool limpio.
    if (CharactersClient) {
        // Full memset del pool para garantizar todos los bytes limpios.
        // 400 slots × 0x394 = ~366 KB. CreateCharacterPointer + viewport spawn
        // packets repopulan los campos relevantes después.
        memset((void*)(uintptr_t)CharactersClient, 0, 400 * CHARACTER_STRIDE);
        // Reset hero pointer too — el siguiente CreateCharacterPointer setea uno nuevo.
        Hero = nullptr;
    }

    // OpenWorld bloquea ~2 segundos cargando BMDs. Los dos pumps de mensajes
    // alrededor de la carga quedan desactivados (`false &&`): el drenaje del socket
    // durante la carga lo hace AccessModel (ver `g_WorldLoading` abajo).
    // Pump desactivado en el original de esta ruta: no despachar antes del héroe.

    // OpenWorld tarda ~2 s cargando BMDs y, para que el server no cierre por
    // backpressure, AccessModel pumpea la cola de mensajes cada 8 modelos.  Ese
    // pump entrega WM_USER -> Net_Recv -> **Net_ProcessPacket**, o sea los
    // handlers correrian RE-ENTRANTES en mitad de la carga (p.ej. un
    // `0x13 ViewportMonster` creando monstruos cuyo modelo todavia no esta abierto).
    //
    // `g_WorldLoading` deja que el pump siga DRENANDO el socket (que es lo que
    // evita el backpressure) pero suspende el dispatch: los paquetes quedan en la
    // cola y se procesan al terminar la carga.
    ++g_WorldLoading;
    OpenWorld();              // OpenWorld(World) — BMD load (~2s)
    --g_WorldLoading;
    gFrameLimiter.DiscardElapsed();

    // Pump messages POST-load para drenar lo que llegó durante el bloqueo.
    // Pump desactivado en el original de esta ruta: no despachar antes del héroe.

    // (4-5) Random hero slot + spawn at packet position.
    HeroIndex = (DWORD)(_rand() % 400);
    unsigned int heroIndex = HeroIndex;
    unsigned char* heroPtr = (unsigned char*)(uintptr_t)CharactersClient + (heroIndex * CHARACTER_STRIDE);
    float Rotation = ((float)direction - 1.0f) * 45.0f;
    CreateCharacterPointer(heroPtr, 390, PosX, PosY, Rotation);

    // CreateCharacterPointer setea PositionX/Y (+0x388/0x38c) pero NO
    // target_grid (+0x306/0x307). El per-frame walker Entity_AdvancePath en
    // Player_InputTick lee target_grid: con 0,0 el hero caminaría solo a la
    // esquina del mapa.
    // Forzar target == position para que el walker quede idle hasta el primer click.
    AsCharacter(heroPtr)->TargetX = PosX;
    AsCharacter(heroPtr)->TargetY = PosY;
    AsCharacter(heroPtr)->JumpTime = 0;             // move-pending OFF
    AsCharacter(heroPtr)->PathCurrent = 0;             // path_current_wp = 0
    AsCharacter(heroPtr)->PathSubstep = 0;             // path_substep = 0
    AsCharacter(heroPtr)->PathNum = 0;             // path_wp_count = 0
    // Init de anim_state post-wipe: el wipe deja 0x105=0 y anim 0 puede no ser
    // "idle" para algunos models. anim_state=1 es el idle1 standard.
    AsCharacter(heroPtr)->Object.CurrentAction = 1;             // anim_state = idle
    AsCharacter(heroPtr)->Object.PriorAction = 1;             // anim_state_prev
    AsCharacter(heroPtr)->Object.AnimationFrame = 0.0f;  // anim_frame

    // (6) Hero binding + class/skill bonus bytes from packet.
    AsCharacter(heroPtr)->Key = g_HeroKey;
    BYTE* charAttr = (BYTE*)CharacterAttribute;
    AsCharacter(heroPtr)->Class = charAttr[11];

    // El ReceiveJoinMapServer de IDA NO espeja el cuerpo/equipo desde
    // las entidades del char-select. Asocia al Hero, copia clase/flags, y después reconstruye
    // desde CharacterMachine vía SetCharacterClass(). Acá dejamos sólo la
    // siembra de luz, porque CreateCharacterPointer deja Light en 0.
    *(unsigned int *)&AsCharacter(heroPtr)->Object.Light[0] = 0x3e99999a; // 0.3f
    *(unsigned int *)&AsCharacter(heroPtr)->Object.Light[1] = 0x3e99999a;
    *(unsigned int *)&AsCharacter(heroPtr)->Object.Light[2] = 0x3e99999a;
    AsCharacter(heroPtr)->Skin = 0;
    AsCharacter(heroPtr)->PK = Msg[44];      // skill bonus / curse-of-equipment slot
    heroPtr[EntityOffset(448)] = Msg[45];      // magic bonus / second-pwd flag
    AsCharacter(heroPtr)->Object.Kind = 1;            // alive flag
    Hero = (char*)heroPtr;   // bind global Hero pointer

    // Si C1:5C llegó durante OpenWorld, la tabla de marks ya contiene la
    // marca real; falta únicamente restaurar su fila sobre el nuevo Character.
    if (s_HasPendingHeroGuildMark) {
        AsCharacter(heroPtr)->GuildMarkIndex = s_PendingHeroGuildMarkRow;
        s_HasPendingHeroGuildMark = false;
        s_PendingHeroGuildMarkRow = -1;
        GuildWar_UpdateEntityRelation(reinterpret_cast<uintptr_t>(heroPtr), 0, 0, 0);
    }
    s_IsRebuildingHero = false;
    HeroEquipWatchdog(AsCharacter(heroPtr));
    // IDA copia los 10 bytes de nombre de CharacterAttribute; desde 0.97.40 el
    // nombre completo viene de EntityName::Selected().
    if (EntityName::Selected()[0]) EntityName::Set(heroPtr, EntityName::Selected());
    else                           EntityName::Set(heroPtr, (const char*)charAttr, 10);
    NetLog("NET:    F3/03 hero spawn: heroSlot=%d heroClass=%d",
           (int)heroIndex, (int)AsCharacter(heroPtr)->Class);

    // Dejamos intacto el equipo de CharacterMachine. En nuestro cliente 97k ésa es la
    // fuente viva tanto para reconstruir el cuerpo en el mundo como para sincronizar el panel/HUD.
    // Limpiarlo acá estaba arrancando casco/armadura/pantalones/guantes/botas justo
    // después de que SetCharacterClass reconstruyera al héroe.

    // Drop stale post-select / PvP outline bit on world enter.
    *(DWORD*)(heroPtr + 0x78) &= ~2u;

    // (9) entity+459 = 0 (status flag) + teleport-in effect 1265.
    heroPtr[EntityOffset(459)] = 0;
    // CreateEffect(1265, Hero.Position, Hero.Angle, Hero+232, 0, Hero, -1, 0, 0)
    // Effect_Spawn signature: see src/Particle_Spawn.cpp / Particle_Spawn.
    // Wire-up TODO: nuestro Effect_Spawn aún no está parameterizado igual; la
    // entrada al mundo funciona sin el efecto visual.

    // (10) Avanzar state machine.
    CurrentProtocolState = 61;           // CurrentProtocolState → enter-world fade
    // IDA ReceiveJoinMapServer L380: LockInputStatus = 0 (0x07E11D6F, el gate
    // del IME que WndProc pone en 1 al abrir el chat).  CheckIME_Status(1, 0)
    // queda pendiente: nuestro CheckIME_Status no reproduce todavia el
    // guardado/restaurado del estado de conversion.
    LockInputStatus = 0;            // LockInputStatus

    // Envíos post-F3/03: el binario original 0.97k (FUN_00425840 Recv_JoinMapServer)
    // en el path bEncrypted=TRUE (= C3 packet, como manda MuEmu) NO envía
    // NINGÚN packet post-F3/03. Solo procesa los datos del char y carga el
    // mundo. El send de F3/12 ViewportEnable solo ocurre en el path
    // bEncrypted=FALSE (no aplica con MuEmu C3).
    //
    // No agregar acá 0x0E keepalive ni F3/12: el keepalive 1Hz en Game_MainLoop
    // ya cubre el liveness check post-F3/03, y en MuEmu el server-tick lleva
    // RegenOk (=2 normalmente seteado por F3/12) a 0 (OBJECT_PLAYING) sin
    // necesidad del F3/12 desde cliente.

    // (11) Stop dungeon BGM 110 si no estamos en mapa-evento (11..16).
    if (world < 11 || world > 16) {
        // FUN_00404c60(110, 1) — StopBuffer; existe en Sound.cpp
        // FUN_00404c60(110);  // (firma simplificada en nuestro port)
    }

    NetLog("NET:    F3/03 JoinMapServer world=%d pos=(%d,%d) dir=%d rot=%.1f heroIdx=%d",
           world, PosX, PosY, direction, Rotation, (int)heroIndex);
    gReconnect.OnCharacterInfo();   // fin de la reconexión, si la había
}

// ---------------------------------------------------------------------------
// F3/04 — ReceiveRevival  (@ 0x004264D0)
//
// Respawn tras la muerte.  El server MuEmu lo manda SOLO, por timer: al morir
// pone `DieRegen = 1` (ObjectManager.cpp:2759 / Monster.cpp), y el tick
// `ObjectSetStateCreate` (ObjectManager.cpp:80) lo pasa a 2 cuando venció
// `MaxRegenTime + 1000`; ahí `CObjectManager::Run` (ObjectManager.cpp:262-341)
// restaura Life/Mana/BP, reubica al pj (`CharacterGetRespawnLocation`) y llama
// `GCCharacterRegenSend`.  El cliente NO pide nada: sólo tiene que procesar
// este paquete.
//
// PMSG_CHARACTER_REGEN_SEND (Protocol.h:426, `setE` → frame C3), con el
// padding de MSVC:
//    +0..3   PSBMSG_HEAD (C3, size, F3, 04)
//    +4      BYTE  X
//    +5      BYTE  Y
//    +6      BYTE  Map
//    +7      BYTE  Dir
//    +8      WORD  Life
//    +10     WORD  Mana
//    +12     WORD  BP
//    +14,15  padding (Experience DWORD se alinea a 4)
//    +16     DWORD Experience
//    +20     DWORD Money
//    +24     DWORD ViewCurHP   (GAMESERVER_EXTRA)
//    +28     DWORD ViewCurMP
//    +32     DWORD ViewCurBP
// Los offsets +8/+10/+12/+16/+20 coinciden exactamente con los que lee IDA
// (`*((_WORD *)ReceiveBuffer + 4/5/6)`, `*((_DWORD *)ReceiveBuffer + 4/5)`).
//
// El ruido de hash-table (STRUCT_DECRYPT/ENCRYPT sobre CharacterMachine, ~60%
// del decompile) se omite por policy del proyecto.
// ---------------------------------------------------------------------------
void Recv_Revival(const BYTE* Msg, int Size)
{
    // El paquete sin los View* mide 24 bytes (header 4 + hasta Money en +20).
    if (Size < 24) {
        NetLog("NET:    F3/04 Revival paquete corto (Size=%d) - descartado", Size);
        return;
    }

    const BYTE PosX      = Msg[4];
    const BYTE PosY      = Msg[5];
    const BYTE map       = Msg[6];
    const BYTE direction = Msg[7];

    NetLog("NET:  → F3/04 Revival map=%d pos=(%d,%d) dir=%d HP=%u MP=%u",
           map, PosX, PosY, direction,
           (unsigned)*(const WORD*)(Msg + 8), (unsigned)*(const WORD*)(Msg + 10));

    // (1) Reset de input + estado de teleport, y baja del slot del héroe viejo.
    MouseLButton = 0;                                  // MouseLButton = 0
    Teleport = 0;                                  // Teleport = 0
    if (Hero) *(BYTE*)Hero = 0;        // *(BYTE *)Hero = 0

    // (2) Stats desde el paquete.
    if (CharacterAttribute) {
        BYTE* CA = (BYTE*)CharacterAttribute;
        *(WORD*)(CA + 28) = *(const WORD*)(Msg +  8);  // Life  → HP actual
        *(WORD*)(CA + 30) = *(const WORD*)(Msg + 10);  // Mana  → MP actual
        *(WORD*)(CA + 36) = *(const WORD*)(Msg + 12);  // BP
        *(DWORD*)(CA + 16) = *(const DWORD*)(Msg + 16);// Experience
        if (Size >= 36) {                              // ViewCurHP/MP/BP (EXTRA)
            gHeroVitals.SetCurrent(VITAL_LIFE, *(const DWORD*)(Msg + 24));
            gHeroVitals.SetCurrent(VITAL_MANA, *(const DWORD*)(Msg + 28));
            gHeroVitals.SetCurrent(VITAL_AG, *(const DWORD*)(Msg + 32));
        }
    }
    if (CharacterMachinePtr) {
        // Money → CharacterMachine + 1352 (mismo campo que puebla el F3/03).
        *(DWORD*)((BYTE*)(uintptr_t)CharacterMachinePtr + 1352) = *(const DWORD*)(Msg + 20);
    }

    if (!CharactersClient) return;

    // (3) Desactiva las 400 entidades del pool (el server reenvía el viewport).
    for (int i = 0; i < 400; ++i)
        *((BYTE*)(uintptr_t)CharactersClient + i * CHARACTER_STRIDE) = 0;

    // (4) Se preservan dos campos del héroe viejo antes de re-crearlo:
    //     +474 (WORD) y +746 (BYTE, skill/curse slot que llega en el F3/03).
    WORD savedW474 = 0;
    BYTE saved746  = 0;
    if (Hero) {
        savedW474 = *(const WORD*)((BYTE*)Hero + EntityOffset(474));
        saved746  = *((const BYTE*)Hero + EntityOffset(746));
    }

    // (5) Re-crea al héroe EN EL MISMO SLOT (HeroIndex no cambia).
    unsigned char* heroPtr =
        (unsigned char*)(uintptr_t)CharactersClient + (HeroIndex * CHARACTER_STRIDE);
    const float Rotation = ((float)direction - 1.0f) * 45.0f;
    CreateCharacterPointer(heroPtr, 390, PosX, PosY, Rotation);

    AsCharacter(heroPtr)->Key = g_HeroKey;

    // (6) Clase / flags.
    AsCharacter(heroPtr)->Skin = 0;
    if (CharacterAttribute)
        AsCharacter(heroPtr)->Class = *((const BYTE*)CharacterAttribute + 11);
    AsCharacter(heroPtr)->PK = saved746;
    AsCharacter(heroPtr)->Object.Kind = 1;                                  // vivo
    *(WORD *)&AsCharacter(heroPtr)->GuildMarkIndex = savedW474;
    AsCharacter(heroPtr)->SafeZone = 1;                                  // SafeZone (ver +0x34E)

    Hero = (char*)heroPtr;                     // re-bind del puntero Hero

    // (7) Reconstruye el cuerpo desde CharacterMachine y corta la animación
    //     de muerte; después el efecto visual de aparición.
    SetCharacterClass(AsCharacter(heroPtr));             // SetCharacterClass
    SetPlayerStop(AsCharacter(heroPtr));             // SetPlayerStop
    CreateEffect(1265, (float*)(heroPtr + 16), (float*)(heroPtr + 28),
                 (float*)(heroPtr + 232), nullptr, (float*)heroPtr,
                 (float*)-1, nullptr, 0);              // CreateEffect(1265)

    // (8) Si había una tienda abierta, se cierra el inventario asociado.
    if (ShopOpened) {
        InventoryOpened = 0;
        CloseInventoryRelatedWindows();
    }

    ClearItems();
    ClearCharacters(g_HeroKey);

    // (9) Cambio de mapa (respawn en otro mapa) + altura del terreno.
    if ((int)gMapManager.GetCurrentMap() == (int)map) {
        SummonLife = 0;   // SummonLife = 0
        return;
    }

    gMapManager.SetCurrentMap(map);
    // OpenWorld tarda ~2 s cargando BMDs y, para que el server no cierre por
    // backpressure, AccessModel pumpea la cola de mensajes cada 8 modelos.  Ese
    // pump entrega WM_USER -> Net_Recv -> **Net_ProcessPacket**, o sea los
    // handlers correrian RE-ENTRANTES en mitad de la carga (p.ej. un
    // `0x13 ViewportMonster` creando monstruos cuyo modelo todavia no esta abierto).
    //
    // `g_WorldLoading` deja que el pump siga DRENANDO el socket (que es lo que
    // evita el backpressure) pero suspende el dispatch: los paquetes quedan en la
    // cola y se procesan al terminar la carga.
    ++g_WorldLoading;
    OpenWorld();                                    // OpenWorld(World)
    --g_WorldLoading;
    gFrameLimiter.DiscardElapsed();

    float z;
    if ((int)gMapManager.GetCurrentMap() == -1 ||
        *(const WORD*)(heroPtr + EntityOffset(696)) != 819 ||        // sin Dinorant
        AsCharacter(heroPtr)->SafeZone != 0) {
        z = RequestTerrainHeight(AsCharacter(heroPtr)->Object.Position[0], AsCharacter(heroPtr)->Object.Position[1]);
    } else if (gMapManager.GetCurrentMap() == 8 || gMapManager.GetCurrentMap() == 10) {
        z = RequestTerrainHeight(AsCharacter(heroPtr)->Object.Position[0], AsCharacter(heroPtr)->Object.Position[1]) + 90.0f;
    } else {
        z = RequestTerrainHeight(AsCharacter(heroPtr)->Object.Position[0], AsCharacter(heroPtr)->Object.Position[1]) + 30.0f;
    }
    AsCharacter(heroPtr)->Object.Position[2] = z;
    SummonLife = 0;       // SummonLife = 0
}

// ---------------------------------------------------------------------------
// F3/05 — ReceiveLevelUp  (@ 0x00431180)
//
// Sin este handler el panel de personaje se quedaba clavado en el nivel que
// traía el F3/03: seguía diciendo "Nivel: 1" con la experiencia por encima de
// la requerida, y los puntos de stat no aparecían hasta salir a char-select y
// volver (que re-pide el F3/03 y repuebla CharacterAttribute).
//
// PMSG_LEVEL_UP_SEND (Protocol.h:445, `header.set` → frame C1 plano), con el
// padding de MSVC:
//    +0..3   PSBMSG_HEAD (C1, size, F3, 05)
//    +4      WORD Level
//    +6      WORD LevelUpPoint
//    +8      WORD MaxLife
//    +10     WORD MaxMana
//    +12     WORD MaxBP
//    +14     WORD FruitAddPoint
//    +16     WORD MaxFruitAddPoint
//    +18     WORD FruitSubPoint
//    +20     WORD MaxFruitSubPoint
//    +22,23  padding
//    +24     DWORD ViewPoint / +28 ViewMaxHP / +32 ViewMaxMP / +36 ViewMaxBP
//    +40     DWORD ViewExperience / +44 DWORD ViewNextExperience
// Los offsets +4..+16 coinciden con los que lee IDA
// (`*((_WORD *)ReceiveBuffer + 2..8)`).
//
// Detalle fiel a IDA: la vida y el maná ACTUALES se igualan al máximo
// (CA+28 = CA+32, CA+30 = CA+34) — al subir de nivel el pj queda full.
// Y la experiencia del próximo nivel NO viene en el paquete: la recalcula el
// cliente con CharData_CalcNextLevelExp (0x47E350) a partir del nivel nuevo.
// Ese es el "Experiencia: 6280 / 63" de la captura del bug: CA+52 quedaba con
// el valor viejo porque nadie lo recalculaba.
//
// El ruido de hash-table (STRUCT_DECRYPT/ENCRYPT sobre CharacterMachine, ~75%
// del decompile) se omite por policy del proyecto.
// ---------------------------------------------------------------------------
// CharData_CalcNextLevelExp (0x0047E350) — definida en Scene/Scene_CharSelect_Nav.cpp
// y sin entrada en functions.h.
void Recv_LevelUp(const BYTE* Msg, int Size)
{
    // El paquete sin los View* mide 22 bytes (header 4 + hasta +20 inclusive).
    if (Size < 18 || !CharacterAttribute) {
        NetLog("NET:    F3/05 LevelUp paquete corto (Size=%d) - descartado", Size);
        return;
    }

    BYTE* CA = (BYTE*)CharacterAttribute;

    const WORD level        = *(const WORD*)(Msg +  4);
    const WORD levelUpPoint = *(const WORD*)(Msg +  6);
    const WORD maxLife      = *(const WORD*)(Msg +  8);
    const WORD maxMana      = *(const WORD*)(Msg + 10);
    const WORD maxBP        = *(const WORD*)(Msg + 12);

    *(WORD*)(CA + 14) = level;          // CharacterLevel
    *(WORD*)(CA + 84) = levelUpPoint;   // puntos de stat disponibles

    *(WORD*)(CA + 32) = maxLife;        // MaxLife
    *(WORD*)(CA + 34) = maxMana;        // MaxMana
    *(WORD*)(CA + 28) = maxLife;        // Life  = MaxLife  (full al subir)
    *(WORD*)(CA + 30) = maxMana;        // Mana  = MaxMana
    *(WORD*)(CA + 38) = maxBP;          // MaxBP

    if (Size >= 22) {
        *(WORD*)(CA + 46) = *(const WORD*)(Msg + 14);   // FruitAddPoint
        *(WORD*)(CA + 48) = *(const WORD*)(Msg + 16);   // MaxFruitAddPoint
    }

    // Experiencia del próximo nivel.
    //
    // DESVIACIÓN DELIBERADA respecto de IDA: el binario la deriva del nivel con
    // CharData_CalcNextLevelExp (0x47E350, `10 * lvl^2 * (lvl+9)`), pero MuEmu
    // usa su propia curva y manda el valor ya resuelto en ViewNextExperience.
    // Para nivel 5 la fórmula del 0.97k da 3500 y el server dice 7969 — o sea la
    // fórmula dejaría el panel en desacuerdo con el server y con lo que el propio
    // F3/03 muestra al volver de char-select.  Mismo criterio que el F3/06 de
    // stats y el 0xA3 de quest prize: si vienen los View*, mandan ellos.
    //
    // CONFIRMADO contra el DLL de inyección: `CProtocol::GCLevelUpRecv`
    // (Source/Client/Main/Protocol.cpp:816-817) hace exactamente esto —
    // `ViewExperience`/`ViewNextExperience` directo del paquete, sin tocar la
    // fórmula del 0.97k.  Idem su handler del F3/03 (L871).  O sea la referencia
    // toma la misma decisión, no hay una tercera variante que contemplar.
    if (Size >= 48) {
        *(DWORD*)(CA + 16) = *(const DWORD*)(Msg + 40);              // ViewExperience
        *(DWORD*)(CA + 52) = *(const DWORD*)(Msg + 44);              // ViewNextExperience
        *(WORD*)(CA + 84) = ClampToWord(*(const DWORD*)(Msg + 24));  // ViewPoint
        *(WORD*)(CA + 32) = ClampToWord(*(const DWORD*)(Msg + 28));  // ViewMaxHP
        *(WORD*)(CA + 34) = ClampToWord(*(const DWORD*)(Msg + 32));  // ViewMaxMP
        *(WORD*)(CA + 38) = ClampToWord(*(const DWORD*)(Msg + 36));  // ViewMaxBP
        *(WORD*)(CA + 28) = *(WORD*)(CA + 32);   // Life = MaxLife (full al subir)
        *(WORD*)(CA + 30) = *(WORD*)(CA + 34);   // Mana = MaxMana
        gHeroVitals.SetMax(VITAL_LIFE, *(const DWORD*)(Msg + 28));
        gHeroVitals.SetMax(VITAL_MANA, *(const DWORD*)(Msg + 32));
        gHeroVitals.SetMax(VITAL_AG, *(const DWORD*)(Msg + 36));
        gHeroVitals.SetCurrent(VITAL_LIFE, *(const DWORD*)(Msg + 28));
        gHeroVitals.SetCurrent(VITAL_MANA, *(const DWORD*)(Msg + 32));
    } else {
        CalculateNextExperince(CharacterMachine);
    }

    NetLog("NET:  -> F3/05 LevelUp lvl=%u pts=%u HP=%u MP=%u BP=%u next=%u",
           (unsigned)level, (unsigned)levelUpPoint, (unsigned)maxLife,
           (unsigned)maxMana, (unsigned)maxBP,
           (unsigned)*(DWORD*)(CA + 52));

    // Efecto visual de subida de nivel: 15 joints 1249 + el aura 1264.
    if (Hero) {
        BYTE* hero = (BYTE*)Hero;
        for (int i = 0; i < 15; ++i) {
            Joint_Create(1249, (float*)(hero + 16), (float*)(hero + 16),
                         (float*)(hero + 28), 0, (intptr_t)hero,
                         40.0f, 2, 0);
        }
        CreateEffect(1264, (float*)(hero + 16), (float*)(hero + 28),
                     (float*)(hero + 232), nullptr, (float*)hero,
                     (float*)-1, nullptr, 0);
    }
}

// 0xF3
void NetRecv_F3(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    switch (sub) {
        case 0x00:
            NetLog("NET:  → F3/00 CharList count=%d", Msg[4]);
            Recv_CharList(Msg, Size);
            break;
        case 0x01:
            NetLog("NET:  → F3/01 CreateChar result=%d", Msg[4]);
            Recv_CreateChar(Msg);
            break;
        case 0x02:
            NetLog("NET:  → F3/02 DeleteChar result=%d", Msg[4]);
            Recv_DeleteChar(Msg);
            break;
        case 0x03:
            NetLog("NET:  → F3/03 JoinMapServer world=%d", Msg[6]);
            Recv_JoinMapServer(Msg, (int)bEncrypted);
            break;
        case 0x04:
            // Respawn tras la muerte.  Ver Recv_Revival.
            Recv_Revival(Msg, Size);
            break;
        case 0x05:
            // Subida de nivel.  Ver Recv_LevelUp.
            Recv_LevelUp(Msg, Size);
            break;
        case 0x06: {
            // ── F3/06 PMSG_LEVEL_UP_POINT_SEND ───────────────────
            // El struct real del server (Protocol.h:467, GAMESERVER_EXTRA=1 en
            // stdafx.h:8) es, con el padding de MSVC:
            //    +0..3  PSBMSG_HEAD  (C1, size, F3, 06)
            //    +4     BYTE result  (= 16 + type, 0 = rechazado)
            //    +5     padding
            //    +6     WORD MaxLifeAndMana
            //    +8     WORD MaxBP
            //    +10    padding (alineación a 4)
            //    +12    DWORD ViewPoint      (LevelUpPoint restante)
            //    +16    DWORD ViewMaxHP
            //    +20    DWORD ViewMaxMP
            //    +24    DWORD ViewMaxBP
            //    +28    DWORD ViewStrength
            //    +32    DWORD ViewDexterity
            //    +36    DWORD ViewVitality
            //    +40    DWORD ViewEnergy
            //    sizeof = 44
            // Los campos View* son autoritativos (el server manda el
            // estado COMPLETO), así que no hace falta decrementar
            // LevelUpPoint ni incrementar el stat a mano.
            // No hay nada que desencriptar: el server usa
            // `header.set` (no `setE`), o sea C1 plano.
            if (Size < 10 || !CharacterAttribute) {
                NetLog("NET:  → F3/06 AddPoint short pkt (Size=%d)", Size);
                break;
            }
            BYTE result = Msg[4];
            if (result == 0) {
                NetLog("NET:  → F3/06 AddPoint REJECTED");
                break;
            }
            BYTE* CA = (BYTE*)CharacterAttribute;
            int slot = result & 0x0F;    // 0=Str 1=Agi 2=Vit 3=Ene

            if (Size >= 44) {
                // Server con GAMESERVER_EXTRA: usamos los DWORD View*.
                DWORD ViewPoint  = *(DWORD*)(Msg + 12);
                DWORD ViewMaxHP  = *(DWORD*)(Msg + 16);
                DWORD ViewMaxMP  = *(DWORD*)(Msg + 20);
                DWORD ViewStr    = *(DWORD*)(Msg + 28);
                DWORD ViewDex    = *(DWORD*)(Msg + 32);
                DWORD ViewVit    = *(DWORD*)(Msg + 36);
                DWORD ViewEne    = *(DWORD*)(Msg + 40);
                *(WORD*)(CA + 0x54) = ClampToWord(ViewPoint);
                *(WORD*)(CA + 0x14) = ClampToWord(ViewStr);
                *(WORD*)(CA + 0x16) = ClampToWord(ViewDex);
                *(WORD*)(CA + 0x18) = ClampToWord(ViewVit);
                *(WORD*)(CA + 0x1A) = ClampToWord(ViewEne);
                *(WORD*)(CA + 0x20) = ClampToWord(ViewMaxHP);
                *(WORD*)(CA + 0x22) = ClampToWord(ViewMaxMP);
                *(WORD*)(CA + 0x26) = ClampToWord(*(DWORD*)(Msg + 24));   // MaxBP
                gHeroVitals.SetMax(VITAL_LIFE, ViewMaxHP);
                gHeroVitals.SetMax(VITAL_MANA, ViewMaxMP);
                gHeroVitals.SetMax(VITAL_AG, *(DWORD*)(Msg + 24));
                NetLog("NET:  → F3/06 AddPoint OK slot=%d pts=%u str=%u agi=%u vit=%u ene=%u",
                       slot, ViewPoint, ViewStr, ViewDex, ViewVit, ViewEne);
            } else {
                // Server sin EXTRA: sólo llegan MaxLifeAndMana/MaxBP,
                // así que el stat y los puntos se ajustan localmente.
                WORD maxLifeMana = *(WORD*)(Msg + 6);
                if (*(WORD*)(CA + 0x54) > 0) (*(WORD*)(CA + 0x54))--;
                switch (slot) {
                case 0: (*(WORD*)(CA + 0x14))++; break;
                case 1: (*(WORD*)(CA + 0x16))++; break;
                case 2: (*(WORD*)(CA + 0x18))++; *(WORD*)(CA + 0x20) = maxLifeMana; break;
                case 3: (*(WORD*)(CA + 0x1A))++; *(WORD*)(CA + 0x22) = maxLifeMana; break;
                }
                *(WORD*)(CA + 0x26) = *(WORD*)(Msg + 8);                 // IDA v4[19] = MaxBP
                NetLog("NET:  → F3/06 AddPoint OK (no-extra) slot=%d maxLifeMana=%u",
                       slot, maxLifeMana);
            }
            // IDA ReceiveAddPoint (0x431480) termina con sub_47E3C0
            // (CharData_RecalcStats).  Sin esto dano, defensa y
            // velocidad quedaban viejos hasta cambiar el equipo.
            CalculateAll(static_cast<BYTE*>(CharacterMachine), 0, 0);
            break;
        }

        case 0x07: {
            // PMSG_MONSTER_DAMAGE_SEND (Protocol.h:485) - dano que
            // nos hace un monstruo.  IDA lo resuelve inline:
            //   v51 = RB[5] + (RB[4] << 8);
            //   if (CA+28 < v51) CA+28 = 0; else CA+28 -= v51;
            // Layout con el padding de MSVC:
            //   +4,+5 BYTE damage[2]  .  +6,+7 padding
            //   +8  DWORD ViewCurHP   .  +12 DWORD ViewDamageHP
            // Con GAMESERVER_EXTRA el server manda la vida que le
            // queda al pj ya resuelta: es autoritativa y evita que
            // el cliente se desincronice restando de su propia copia.
            if (Size < 6 || !CharacterAttribute) break;
            BYTE* CA = (BYTE*)CharacterAttribute;
            if (Size >= 16) {
                *(WORD*)(CA + 28) = ClampToWord(*(const DWORD*)(Msg + 8));
                gHeroVitals.SetCurrent(VITAL_LIFE, *(const DWORD*)(Msg + 8));
            } else {
                const WORD dmg = (WORD)(Msg[5] + (Msg[4] << 8));
                WORD hp = *(WORD*)(CA + 28);
                *(WORD*)(CA + 28) = (hp < dmg) ? 0 : (WORD)(hp - dmg);
            }
            NetLog("NET:  -> F3/07 MonsterDamage hp=%u",
                   (unsigned)*(WORD*)(CA + 28));
            break;
        }

        case 0x08: {
            // ReceivePK (0x00431DC0) - PMSG_PK_LEVEL_SEND
            // (Protocol.h:495): index[2] en +4,+5 y PKLevel en +6.
            // Hasta ahora el PKLevel solo llegaba con el F3/03, o
            // sea no se actualizaba en vivo.  El campo es +746
            // (0x2EA), el mismo que gatea el tinte rojo del render
            // (Entity_UpdateRender: `>= 6`).
            if (Size < 7 || !CharactersClient) break;
            const int pkKey = Msg[5] + (Msg[4] << 8);
            const int pkIdx = FindCharacterIndex(pkKey);
            if (pkIdx < 0 || pkIdx >= 400) break;
            BYTE* pkEnt = (BYTE*)(uintptr_t)CharactersClient + (size_t)pkIdx * CHARACTER_STRIDE;
            const BYTE pkLevel = Msg[6];
            AsCharacter(pkEnt)->PK            = pkLevel;
            AsCharacter(pkEnt)->Level = (WORD)(pkLevel >= 6);
            NetLog("NET:  -> F3/08 PKLevel key=%d idx=%d lvl=%u",
                   pkKey, pkIdx, (unsigned)pkLevel);
            // Aviso en el chat.  El decompile perdio los break de
            // cada case (se leen como fall-through), pero cada uno
            // elige su texto y su color y cae en la MISMA llamada.
            int pkColor = 0;
            int pkText  = -1;
            switch (pkLevel) {
                case 2: pkColor = 1; pkText = 487; break;
                case 3: pkColor = 1; pkText = 488; break;
                case 4: pkColor = 2; pkText = 489; break;
                case 5: pkColor = 2; pkText = 490; break;
                case 6: pkColor = 2; pkText = 491; break;
                default: break;
            }
            if (pkText >= 0 && GlobalText[pkText] && GlobalText[pkText][0]) {
                UIChatLogWindow_AddText((char*)EntityName::Get(pkEnt),
                                        GlobalText[pkText], pkColor);
            }
            break;
        }

        case 0x13: {
            // PMSG_ITEM_EQUIPMENT_SEND (ItemManager.h:162) - cambio
            // de equipo de OTRO jugador del viewport.
            //   +4,+5 index[2]  .  +6..+16 CharSet[11]
            // IDA pasa `ReceiveBuffer + 7`, que es `&CharSet[1]`:
            // los otros dos callers de ChangeCharacterExt
            // (ReceiveCharacterList L68, Combat_PacketDispatch L317)
            // pasan literalmente `&CharSet[1]`, o sea la funcion
            // espera el CharSet SIN el byte de clase.  Coincide 1:1
            // con el layout del server.
            if (Size < 17) break;
            const int eqKey = Msg[5] + (Msg[4] << 8);
            const int eqIdx = FindCharacterIndex(eqKey);
            NetLog("NET:  -> F3/13 ItemEquipment key=%d idx=%d", eqKey, eqIdx);
            if (eqIdx < 0 || eqIdx >= 400) break;
            ChangeCharacterExt(eqIdx, (BYTE*)Msg + 7);
            break;
        }

        case 0x14: {
            // PMSG_ITEM_MODIFY_SEND (ItemManager.h:169) - el server
            // reescribe una celda del inventario.
            //   +4 slot  .  +5.. ItemInfo
            if (Size < 5 + ITEM_INFO_SIZE) break;
            NetLog("NET:  -> F3/14 ItemModify slot=%d", Msg[4]);
            ItemPickedFlag = 0;            // suelta el item agarrado
            InsertInventoryItem(OffsetInventoryItems, 8, 8, Msg[4],
                         (BYTE*)Msg + 5, 0);
            PlayBuffer(49, 0, 0);
            break;
        }

        case 0x20:
            // PMSG_SUMMON_LIFE_SEND (Protocol.h:502) - HP % de la
            // mascota invocada.  Es el UNICO productor del valor;
            // sin el, la barra del monstruo invocado nunca se
            // dibuja (el gate del HUD es `if (SummonLife)`).
            if (Size < 5) break;
            SummonLife = Msg[4];       // SummonLife
            NetLog("NET:  -> F3/20 SummonLife=%u", (unsigned)Msg[4]);
            break;

        case 0x22:
            // PMSG_TIME_VIEW_SEND (Protocol.h:508) - `WORD time` en
            // +4.  IDA lo llama `SoccerTime` (0x05826C08) y lo lee
            // igual: `*((WORD *)ReceiveBuffer + 2)`.
            if (Size < 6) break;
            SoccerTime = *(const WORD*)(Msg + 4);   // SoccerTime
            NetLog("NET:  -> F3/22 TimeView=%u", (unsigned)SoccerTime);
            break;

        case 0x23: {
            // Marcador de guild war / soccer.  MuEmu no manda este
            // sub-opcode (no hay ningun sender con 0xF3,0x23), asi
            // que hoy es codigo inerte; se porta por completitud.
            //   +4..+11  nombre equipo 0   .  +12 score equipo 0
            //   +13..+20 nombre equipo 1   .  +21 score equipo 1
            // (0xFF en el score = no hay partido en curso)
            if (Size < 23) break;
            NetText::FromServer(&SoccerTeamName[0][0], 9, Msg + 4, 8);
            *(WORD*)&SoccerTeamName[0][8] = *(const WORD*)(Msg + 12);
            NetText::FromServer(&SoccerTeamName[1][0], 9, Msg + 13, 8);
            *(WORD*)&SoccerTeamName[1][8] = *(const WORD*)(Msg + 21);
            SoccerTeamName[0][8] = 0;    // el WORD de arriba escribe
            SoccerTeamName[1][8] = 0;    // 2 bytes; aca se corta en NUL
            GuildWarScore[0] = Msg[12];
            GuildWarScore[1] = Msg[21];
            SoccerObserver = (char)(Msg[12] != 255);   // SoccerObserver
            NetLog("NET:  -> F3/23 GuildWarScore %d-%d obs=%d",
                   GuildWarScore[0], GuildWarScore[1], (int)SoccerObserver);
            break;
        }

        case 0x40: {
            // ReceiveServerCommand (0x00436550).  Dos senders del
            // server comparten este sub-opcode y se distinguen por
            // el byte `type` en +4: GCFireworksSend (type 0, con x/y
            // en +5/+6) y GCServerCommandSend (el resto).
            if (Size < 5) break;
            NetLog("NET:  -> F3/40 ServerCommand type=%d arg=%d",
                   Msg[4], (Size >= 6) ? Msg[5] : -1);
            switch (Msg[4]) {
                case 0: {   // fuegos artificiales sobre una celda
                    if (Size < 7) break;
                    float Position[3];
                    float Angle[3] = { 0.0f, 0.0f, 0.0f };
                    float Light[3] = { 1.0f, 1.0f, 1.0f };
                    Position[0] = ((float)Msg[5] + 0.5f) * 100.0f;
                    Position[1] = ((float)Msg[6] + 0.5f) * 100.0f;
                    Position[2] = RequestTerrainHeight(Position[0], Position[1]);
                    CreateEffect(1248, Position, Angle, Light,
                                 nullptr, nullptr, (float*)-1, nullptr, 0);
                    break;
                }
                case 1: {   // aviso de texto (dos bloques de GlobalText)
                    if (Size < 6) break;
                    const int gt = (Msg[5] < 20) ? (Msg[5] + 650)
                                                 : (Msg[5] + 810);
                    if (GlobalText[gt] && GlobalText[gt][0])
                        CreateOkMessageBox(GlobalText[gt]);
                    break;
                }
                case 2:
                    PlayBuffer(70, 0, 0);
                    break;
                case 3: {
                    if (Size < 6) break;
                    const int gt = Msg[5] + 710;
                    if (GlobalText[gt] && GlobalText[gt][0])
                        CreateOkMessageBox(GlobalText[gt]);
                    break;
                }
                case 5:
                    if (Size < 6) break;
                    ItemList_Select(Msg[5]);      // avanza el dialogo
                    break;
                case 6:
                    if (GlobalText[449] && GlobalText[449][0])
                        CreateOkMessageBox(GlobalText[449]);
                    break;
                default:
                    break;
            }
            break;
        }

        case 0x10: {
            // F3/10: server snapshot of full inventory + equipment.
            // Portado del sub_404830 de la 0.52 en src/Item_Inventory.cpp.
            NetLog("NET:  → F3/10 Inventory snapshot");
            Recv_Inventory(Msg);
            break;
        }
        case 0x11: {
            // Port FIEL desde server source
            // Mu-linux-97K/Source/MuServer/GameServer/SkillManager.cpp:2256
            // GCSkillListSend. Wire format:
            //   [C1][size][F3][11][count] [slot][skill][level]×count
            //
            // Per PMSG_SKILL_LIST (server SkillManager.h:161):
            //   slot:  position in skill array (0..MAX_SKILL_LIST-1)
            //   skill: skill ID
            //   level: (m_level << 3) | (m_index & 7)  ← packed
            //
            // CharacterAttribute.Skill[] layout (per IDA):
            //   CA[86] = count
            //   CA[87..86+count] = skill IDs (byte each)
            //
            // Hero+913 = SelectedSkill (default 0 = first skill).
            if (Size < 5) {
                NetLog("NET:  → F3/11 SkillList size=%d (too small)", Size);
                break;
            }
            BYTE count = Msg[4];
            NetLog("NET:  → F3/11 SkillList count=%d size=%d", count, Size);
            if (!CharacterAttributePtr) break;
            BYTE* CA = (BYTE*)(uintptr_t)CharacterAttributePtr;

            // The server uses the same F3:11 packet for a delta:
            // count=0xFE adds one skill and count=0xFF removes one.
            // Treating those values as an oversized full list made a
            // learned scroll visible only after the next login.
            if (count == 0xFE || count == 0xFF) {
                if (Size < 8) break;
                BYTE slot = Msg[5];
                BYTE skill = Msg[6];
                if (slot >= 20) break;
                CA[87 + slot] = (count == 0xFE) ? skill : 0;

                int total = 0;
                for (int i = 0; i < 20; ++i) {
                    if (CA[87 + i] != 0) ++total;
                }
                CA[86] = (BYTE)total;
                if (Hero) {
                    BYTE* hero = (BYTE*)(uintptr_t)Hero;
                    if (hero[EntityOffset(913)] >= 20) hero[EntityOffset(913)] = 0;
                }
                NetLog("NET:    F3/11 Skill%s slot=%d skill=%d total=%d",
                       (count == 0xFE) ? "Add" : "Del", slot, skill, total);
                break;
            }

            if (count > 20) break;

            // Primero limpia los 60 slots para evitar basura vieja que
            // crashearía el tooltip al pasar el mouse (RenderSkillIcon
            // lee el byte en 0x57+idx — basura fuera de rango = OOB
            // on GetSkillInformation).
            for (int i = 0; i < 60; ++i) CA[87 + i] = 0;

            int written = 0;
            for (int n = 0; n < count; ++n) {
                int off = 5 + n * 3;
                if (off + 2 >= Size) break;
                BYTE slot   = Msg[off];
                BYTE skill  = Msg[off + 1];
                // BYTE level  = Msg[off + 2];  // packed level — TODO: store separately
                if (slot < 20) {
                    CA[87 + slot] = skill;
                    if (skill != 0) written++;
                }
            }
            CA[86] = count;
            if (Hero) {
                BYTE* hero = (BYTE*)(uintptr_t)Hero;
                if (hero[EntityOffset(913)] >= 20) hero[EntityOffset(913)] = 0;
            }
            if ((DWORD)SelectedHero > 4) SelectedHero = 0;   // 5 slots: 0..4 (era >= 4, pisaba el quinto)
            // La lista recien ahora esta completa: re-traducir las
            // teclas de skill que llegaron en el F3/30 (MuEmu lo
            // manda antes que este paquete).
            ApplySkillKeyMap();
            NetLog("NET:    F3/11 stored %d skills: %d %d %d %d %d %d %d %d %d %d",
                   written, CA[87], CA[88], CA[89], CA[90], CA[91],
                   CA[92], CA[93], CA[94], CA[95], CA[96]);
            break;
        }
        case 0xE0: {
            // F3/E0 PMSG_NEW_CHARACTER_INFO_RECV: Level/Stats/HP/MP.
            // Port FIEL desde DLL injection (Protocol.cpp:849).
            NetLog("NET:  → F3/E0 NewCharacterInfo");
            Recv_NewCharacterInfo(Msg, Size);
            break;
        }
        case 0xE1: {
            // F3/E1 PMSG_NEW_CHARACTER_CALC_RECV: HP/MP/Defense/Attack.
            NetLog("NET:  → F3/E1 NewCharacterCalc");
            Recv_NewCharacterCalc(Msg, Size);
            break;
        }
        case 0xE3: {  // lista de apilado (DLL CItemStack)
            extern void Recv_ItemStackList(const BYTE* Msg, int Size);
            Recv_ItemStackList((const BYTE*)Msg, Size);
            break;
        }
        case 0xE4: {  // precios fijos (DLL CItemValue)
            extern void Recv_ItemValueList(const BYTE* Msg, int Size);
            Recv_ItemValueList((const BYTE*)Msg, Size);
            break;
        }
        case 0xE2: {
            gHealthBar.Receive(Msg, Size);
            break;
        }
        case 0xE5: {
            gMoveList.Receive(Msg, Size);
            break;
        }
        case 0xE6: {
            gEventTimer.Receive(Msg, Size);
            break;
        }
        // DESVIACION (Fase 5): invasiones en curso, vivos por mapa.
        case 0xF2: gEventTimer.ReceiveInvasions((const BYTE*)Msg, Size); break;
        // DESVIACION (0.97.20): catálogo de contenido del server.
        case 0xE7: gContentCatalog.ReceiveItems((const BYTE*)Msg, Size); break;
        case 0xE8: gContentCatalog.ReceiveMonsters((const BYTE*)Msg, Size); break;
        case 0xE9: gContentCatalog.ReceiveMapFog((const BYTE*)Msg, Size); break;
        case 0xEA: gContentCatalog.ReceiveEnd((const BYTE*)Msg, Size); break;
        case 0xEC: gContentCatalog.ReceiveEffects((const BYTE*)Msg, Size); break;
        case 0xEE: gContentCatalog.ReceivePets((const BYTE*)Msg, Size); break;
        case 0xEF: gContentCatalog.ReceiveTooltips((const BYTE*)Msg, Size); break;
        case 0xF0: gContentCatalog.ReceiveTexts((const BYTE*)Msg, Size); break;
        // DESVIACION (Fase 5): gates del server en lugar de Gate.bmd.
        case 0xF3: gContentCatalog.ReceiveGates((const BYTE*)Msg, Size); break;
        case 0xF4: gContentCatalog.ReceiveSkills((const BYTE*)Msg, Size); break;
        case 0xF7: gContentCatalog.ReceiveMapMusic((const BYTE*)Msg, Size); break;
        case 0xF6: gContentCatalog.ReceiveSync((const BYTE*)Msg, Size); break;
        // DESVIACION (Fase 4): detalle de los efectos propios (barra de buffs).
        case 0xF1: gBuffBar.Receive((const BYTE*)Msg, Size); break;
        case 0xED: {
            void Recv_CharacterListCustom(const BYTE* Msg, int Size);
            Recv_CharacterListCustom((const BYTE*)Msg, Size);
            break;
        }
        case 0xEB: {
            void Recv_CustomEquipment(const BYTE* Msg, int Size);
            Recv_CustomEquipment((const BYTE*)Msg, Size);
            break;
        }
        case 0x30: {
            // ── ReceiveOption (IDA 0x436FB0) — PORT FIEL ─────────────────
            // Layout autoritativo del server MuEmu (Protocol.h,
            // PMSG_OPTION_DATA_SEND, header C1:F3:30). Coincide 1:1 con los
            // offsets que lee el IDA ReceiveOption:
            //   +4..13  SkillKey[10]  → mapa de skill-keys del héroe
            //   +14     GameOption    (bit0=AutoAttack, bit2=WhisperSound)
            //   +15/16/17  QKey/WKey/EKey  (item type = byte + 448)
            //   +18     ChatWindow    (nibble alto*3 = líneas, bajo = transparencia)
            const BYTE* p = Msg + ((hdr == 0xC1) ? 4 : 5);
            NetLog("NET:  → F3/30 Option size=%d", Size);
            if (Size < 19) { NetLog("NET:    F3/30 too short — skip"); break; }

            // 1) Teclas de skill: se guardan y se traducen en
            //    ApplySkillKeyMap, que tambien corre al final del
            //    F3/11 porque MuEmu manda este paquete antes que la
            //    lista de skills (ver la nota del helper).
            memcpy(s_PendingSkillKey, p, sizeof(s_PendingSkillKey));
            s_HasPendingSkillKey = true;
            ApplySkillKeyMap();

            // 2) Opciones de juego.
            AutoAttackFlag = ((p[10] & 1) == 1);          // m_bAutoAttack
            m_bWhisperSound = (char)((p[10] & 4) == 4);    // m_bWhisperSound (0x07E11D80); antes un DAT_07e11e26 sin xrefs en IDA
            QKeyItemType = p[11] + 448;                 // QKey  (item type)
            WKeyItemType = p[12] + 448;                 // WKey
            EKeyItemType = p[13] + 448;                 // EKey

            // 3) Chat window: líneas visibles + transparencia + on/off del listbox.
            //    IDA: si ChatWindow==0xFF usa 36 (=0x24 → 6 líneas, alpha 0.4).
            BYTE cw = p[14];
            if (cw == 0xFF) cw = 36;
            int chatLines = 3 * (cw >> 4);
            int transp    = cw & 0x0F;
            if (chatLines) {
                g_bUseChatListBox = 1;
                if (ChatHistoryWidget) {          // vtable +56 = setVisibleCnt (slot 14)
                    DWORD* cobj = (DWORD*)ChatHistoryWidget;
                    void** cvt  = ChatWidget_GetVTable(cobj);
                    if (cvt) {
                        typedef int (__fastcall *FnSetCnt)(DWORD*, int, int);
                        ((FnSetCnt)cvt[14])(cobj, 0, chatLines);
                    }
                }
            } else {
                g_bUseChatListBox = 0;            // sin recuadro (modo clásico)
            }
            if (ChatHistoryWidget)
                *(float*)((BYTE*)ChatHistoryWidget + 188) = (float)transp * 0.1f;

            // 4) POSICIÓN de la ventana de chat según el modo.
            // IDA CheckFunctionButtons (0x4C04A0, handler de F4):
            //     if (g_bUseChatListBox) sub_40C690(obj, 186, 420);  // abajo
            //     else                   sub_40C690(obj, -10,  81);  // ARRIBA-IZQ
            // sub_40C690 = setPosition → obj[11]=x, obj[12]=y.
            // Nuestro ctor hardcodeaba (186,420) fijo, así que en modo clásico
            // los mensajes salían abajo en vez de arriba-izquierda.
            if (ChatHistoryWidget) {
                DWORD* cobj = (DWORD*)ChatHistoryWidget;
                if (g_bUseChatListBox) { cobj[11] = 186;          cobj[12] = 420; }
                // Pantalla ancha: pegada al borde izquierdo de la ventana.
                else              { cobj[11] = (DWORD)Ui::ClassicChatX(gWindow.GetRightShift()); cobj[12] = Ui::ClassicChatY;  }
            }

            NetLog("NET:    F3/30 opt=%02X Q=%d W=%d E=%d chatWin=%02X lines=%d transp=%d listbox=%d",
                   p[10], QKeyItemType, WKeyItemType, EKeyItemType,
                   cw, chatLines, transp, (int)g_bUseChatListBox);
            break;
        }

        default: {
            // Dump del payload de CUALQUIER F3 sub desconocido, para tener la
            // estructura cuando toque portarlo (p.ej. F3/E6 = horarios de eventos, ver
            // Protocol/GameServerProtocol.h).  El server MuEmu los manda en loop; hoy
            // se ignoran (inofensivo), pero acá queda el hex para identificarlos.
            char b[420];
            int p = Platform::TextFormat(b, "NET:  → F3/%02X UNHANDLED-DUMP size=%d: ", sub, Size);
            int dumpN = Size > 80 ? 80 : Size;
            for (int i = 0; i < dumpN && p < 400; ++i)
                p += Platform::TextFormat(b + p, "%02X ", Msg[i]);
            NetLog("%s", b);
            // También logueá los bytes imprimibles (nombres de evento, etc.)
            char t[100]; int q = 0;
            for (int i = 4; i < dumpN && q < 95; ++i) {
                char ch = (char)Msg[i];
                t[q++] = (ch >= 0x20 && ch < 0x7F) ? ch : '.';
            }
            t[q] = 0;
            NetLog("NET:    F3/%02X ascii: %s", sub, t);
            break;
        }
    }
}

// 0x2C
void NetRecv_2C(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ── ReceiveUseStateItem (IDA 0x437F10) — resultado de la fruta ──
    // El case faltaba: sin el, usar una fruta mandaba el 0x26 pero el
    // resultado se descartaba en silencio y el panel de stats (tecla C)
    // no se enteraba de nada.
    //
    // Server: CFruit::UseFruit (Fruit.cpp) -> PMSG_FRUIT_RESULT_SEND,
    // header C1:2C.  Layout con GAMESERVER_EXTRA=1 (sizeof 28):
    //   +3   BYTE  result
    //   +4   DWORD ViewValue       (puntos sumados)
    //   +8   DWORD ViewPoint       (LevelUpPoint)
    //   +12  DWORD ViewStrength
    //   +16  DWORD ViewDexterity
    //   +20  DWORD ViewVitality
    //   +24  DWORD ViewEnergy
    //
    // `result` empaqueta tres campos:
    //   bits 0-3  = cantidad de puntos
    //   bits 4-5  = stat (0 Ene, 1 Vit, 2 Agi, 3 Fue)
    //   bits 6-7  = 0 exito(+) · 1 fallo · 2 exito(-) · 3 no permitido
    const int amount  = Msg[3] & 0x0F;
    const int statIdx = (Msg[3] >> 4) & 0x03;
    const int outcome = Msg[3] >> 6;

    // Indice del nombre del stat en GlobalText, per IDA L88-100.
    static const int kStatText[4] = { 168, 169, 167, 166 };
    // CharacterAttribute: +20 Fuerza, +22 Agilidad, +24 Vitalidad,
    // +26 Energia (mismos offsets que el F3/03 y el F3/06).
    static const int kStatOff[4]  = { 26, 24, 22, 20 };

    BYTE* CA = (BYTE*)(uintptr_t)CharacterMachinePtr;
    NetLog("NET:  -> 0x2C Fruit result=%02X outcome=%d stat=%d amount=%d size=%d",
           Msg[3], outcome, statIdx, amount, Size);

    if (outcome == 1) {
        CreateOkMessageBox(GlobalText[378]);        // "fallo"
    } else if (outcome == 3) {
        CreateOkMessageBox(GlobalText[446]);        // "no se puede"
    } else if (CA) {
        // outcome 0 = suma, 2 = resta.
        const int sign = (outcome == 0) ? 1 : -1;
        *(WORD*)(CA + kStatOff[statIdx]) =
            (WORD)(*(WORD*)(CA + kStatOff[statIdx]) + sign * amount);
        *(WORD*)(CA + 46) = (WORD)(*(WORD*)(CA + 46) + sign * amount); // FruitAddPoint

        // Con GAMESERVER_EXTRA el server manda el estado completo y
        // autoritativo; mandan esos valores sobre la aritmetica de arriba
        // (misma regla que el F3/05 y el F3/06).
        if (Size >= 28) {
            *(WORD*)(CA + 20) = ClampToWord(*(const DWORD*)(Msg + 12));  // Fuerza
            *(WORD*)(CA + 22) = ClampToWord(*(const DWORD*)(Msg + 16));  // Agilidad
            *(WORD*)(CA + 24) = ClampToWord(*(const DWORD*)(Msg + 20));  // Vitalidad
            *(WORD*)(CA + 26) = ClampToWord(*(const DWORD*)(Msg + 24));  // Energia
            *(WORD*)(CA + 84) = ClampToWord(*(const DWORD*)(Msg + 8));   // LevelUpPoint
        }

        // Recalcula damage/defense/velocidades con los stats nuevos.
        CalculateAll(reinterpret_cast<BYTE*>(CA), 0, 0);

        char buf[300];
        // GlobalText[377] = texto de suma, [379] = texto de resta.
        Platform::TextFormat(buf, GlobalText[outcome == 0 ? 377 : 379],
                  GlobalText[kStatText[statIdx]], amount);
        CreateOkMessageBox(buf);
    }
    EnableUse = 0;
}

// 0x1C
void NetRecv_1C(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Teleport response compatibility: use MuEmu's active server
    // format, not an assumed original-server packet variation.
    // MuEmu GameServer/Move.h::PMSG_TELEPORT_SEND is:
    // C3:size:1C gate,map,x,y,dir (8 bytes). For Teleport skill 6
    // Move.cpp manda gate=0 después de su broadcast normal de skill 0x19.
    // IDA ReceiveTeleport supplies the visual semantics below.
    if (Size < 8 || !Hero) {
        NetLog("NET: 0x1C Teleport malformed size=%d", Size);
        return;
    }

    const BYTE gate = Msg[3], map = Msg[4], gridX = Msg[5];
    const BYTE gridY = Msg[6], direction = Msg[7];
    NetLog("NET: 0x1C Teleport gate=%u map=%u xy=(%u,%u) dir=%u",
           (unsigned)gate, (unsigned)map, (unsigned)gridX,
           (unsigned)gridY, (unsigned)direction);

    // IDA: lo primero es sub_4CD3B0 = devolver el item que se tenga
    // agarrado a su celda (en las dos ramas).
    Item_ReturnPickedItem();

    BYTE* hero = (BYTE*)(uintptr_t)Hero;
    const float worldX = ((float)gridX + 0.5f) * 100.0f;
    const float worldY = ((float)gridY + 0.5f) * 100.0f;
    AsCharacter(hero)->Object.Position[0] = worldX;
    AsCharacter(hero)->Object.Position[1] = worldY;

    // ReceiveTeleport @ 00428210 calcula la altura del piso en
    // el tile autorizado por el server. Su rama de montado/zona segura
    // preserva el offset vertical original antes de terminar el
    // teleport animation.
    float worldZ = RequestTerrainHeight(worldX, worldY);
    if (gMapManager.GetCurrentMap() != -1 && AsCharacter(hero)->Helper.Type == 819 && !AsCharacter(hero)->SafeZone)
        worldZ += (gMapManager.GetCurrentMap() == 8 || gMapManager.GetCurrentMap() == 10) ? 90.0f : 30.0f;
    AsCharacter(hero)->Object.Position[2] = worldZ;
    // IDA L141-160: solo +904/+908 (la grilla).  El camino viejo no se
    // retoma porque el final del handler hace c+748 = 0 y SetPlayerStop.
    *(DWORD *)&AsCharacter(hero)->PositionX = gridX;
    *(DWORD *)&AsCharacter(hero)->PositionY = gridY;
    AsCharacter(hero)->Object.Angle[2] = ((float)direction - 1.0f) * 45.0f;

    if (gate != 0) {
        // ReceiveTeleport's gate branch clears the old viewport
        // antes de aceptar el par mapa/posición del server. Esto
        // es deliberadamente distinto del Teleport de mago: los gates
        // no llaman a CreateTeleportEnd; recargan el mundo
        // cuando hace falta y esperan los paquetes de viewport nuevos.
        ClearItems();
        ClearCharacters((int)HeroKey);

        if (map != (BYTE)gMapManager.GetCurrentMap()) {
            gMapManager.SetCurrentMap(map);
            // OpenWorld tarda ~2 s cargando BMDs y, para que el server no cierre por
            // backpressure, AccessModel pumpea la cola de mensajes cada 8 modelos.  Ese
            // pump entrega WM_USER -> Net_Recv -> **Net_ProcessPacket**, o sea los
            // handlers correrian RE-ENTRANTES en mitad de la carga (p.ej. un
            // `0x13 ViewportMonster` creando monstruos cuyo modelo todavia no esta abierto).
            //
            // `g_WorldLoading` deja que el pump siga DRENANDO el socket (que es lo que
            // evita el backpressure) pero suspende el dispatch: los paquetes quedan en la
            // cola y se procesan al terminar la carga.
            ++g_WorldLoading;
            OpenWorld();
            --g_WorldLoading;
            gFrameLimiter.DiscardElapsed();

            // OpenWorld replaces terrain data, so IDA evaluates
            // la altura de aterrizaje una segunda vez contra el mapa nuevo.
            worldZ = RequestTerrainHeight(worldX, worldY);
            if (gMapManager.GetCurrentMap() != -1 && AsCharacter(hero)->Helper.Type == 819 && !AsCharacter(hero)->SafeZone)
                worldZ += (gMapManager.GetCurrentMap() == 8 || gMapManager.GetCurrentMap() == 10) ? 90.0f : 30.0f;
            AsCharacter(hero)->Object.Position[2] = worldZ;

            // IDA L275-277: aviso "<mapa> ..." en el chat.
            char mapNotice[256];
            Platform::TextFormatSecure(mapNotice, "%s%s", GetMapName(gMapManager.GetCurrentMap()), GlobalText[484]);
            UIChatLogWindow_AddText("", mapNotice, 1);
        }

        // ── ACK de fin de carga: C1 04 F3 12 ──────────────────
        // IDA `ReceiveTeleport` @0x428210, dentro del branch de gate
        // y DESPUÉS de OpenWorld, arma y envía un paquete
        // (`v118[2]=0xC1 v118[3]=1 v118[4]=0xF3` + chain-XOR) y
        // recién entonces setea `LoadingWorld = 30`.
        //
        // Del lado del server (MuEmu) el ciclo es:
        //   gObjMoveGate OK        → RegenOk = 1  (User.cpp:1964)
        //   cliente manda F3/12    → RegenOk = 2  (Protocol.cpp:1439
        //                            CGCharacterMoveViewportEnableRecv)
        //   tick de ObjectManager  → RegenOk = 3, State = OBJECT_CREATE,
        //                            aplica RegenMapNumber/X/Y y recién
        //                            ahí manda el viewport del mapa nuevo
        //   luego                  → RegenOk = 0
        //
        // Sin el ACK, `RegenOk` se queda en 1 y produce los DOS
        // síntomas a la vez:
        //   · `gObjMoveGate` (User.cpp:1882) hace
        //     `if (lpObj->RegenOk != 0 ...) goto ERROR_JUMP;` — todo
        //     `/move` posterior se rechaza, y el ERROR_JUMP reenvía
        //     la posición ACTUAL, que el cliente interpreta como un
        //     teleport al mismo lugar (de ahí "siempre va al primer
        //     destino").
        //   · nunca se llega a `State = OBJECT_CREATE`, así que el
        //     server no manda las entidades del mapa: sin NPCs ni
        //     mobs.
        {
            BYTE ackPkt[4] = { 0xC1, 0x04, 0xF3, 0x12 };
            gNetwork.Send(ackPkt, 4);
            NetLog("NET:    0x1C gate → F3/12 ViewportEnable ACK enviado");
        }

        // Temporizadores de "cargando mundo" (IDA LABEL_108).
        // InputCooldownTicks = LoadingWorld: Render_GameFrame saltea el
        // frame mientras sea > 30, que es la "pantalla de carga".
        NpcKeepaliveTick = Platform::GetTimer().Ticks();
        NpcDialogActiveFlag = 0;
        InputCooldownTicks = 30;

        // ReceiveTeleport @ 00428210: restore the complete UI/
        // el estado de selección recién después de abrir el mundo nuevo. Las
        // direcciones de abajo son los globals originales, no los
        // similarly named 07E119xx input-state variables.
        // (Aca habia un `LegacyTeleport = 0` sin contraparte: la rama
        //  de gate de IDA, L476-503, no toca Teleport ni 0x5826D04.)
        MoveDebounceCounter = 0;                 // MouseUpdateTime
        MouseUpdateTimeMax = 6;                 // MouseUpdateTimeMax
        InventoryOpened = 0;
        ShopOpened = 0;
        WarehouseOpened = 0;
        StoragePinOkFlag = 0;
        PinInputModeState = 0;
        EventWindowOpened = 0;
        CreateEffect(1265, (float*)(hero + 16), (float*)(hero + 28),
                     (float*)(hero + 232), nullptr, (float*)hero,
                     (float*)-1, nullptr, 0);
        *(DWORD *)&AsCharacter(hero)->Object.Alpha = 0;
        WeatherModeState = 0;                  // EnableEvent
        SelectedItem = -1;                 // SelectedItem
        SelectedNpc = -1;                 // SelectedNpc
        SelectedCharacter = -1;                 // SelectedCharacter
        SelectedOperate = -1;                 // SelectedOperate
        Attacking = -1;                 // Attacking
        UiAlphaByte = -1;
        // IDA hace un store de DWORD en 07EAA134. En este port de C++
        // sólo está representado su byte vivo RepairEnable_0; no
        // desbordar los globals host, que no son contiguos.
        RepairEnableFlag = 0;
        *(BYTE*)&RepairEnable = 0;         // RepairEnable
    } else {
        // El server usa gate=0 para el teleport de skill. IDA
        // completa ese efecto visual y limpia Teleport acá.
        CreateTeleportEnd(AsObject(hero));
        Teleport = 0;                 // IDA L508: Teleport = 0 (0x05826D14)
    }

    // Este store es común a las dos ramas en el original.
    AsCharacter(hero)->Movement = 0;
    SetPlayerStop(AsCharacter(hero));
}

// 0x26
void NetRecv_26(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveLife @ 0x00431780 (port FIEL).
    // Server pushes HP / MaxHP updates and item-durability decrements
    // por este opcode. El sub-byte en Msg[3] elige:
    //   0xFD     → EnableUse = 0 (item slot lock)
    //   0xFE     → MaxLife (CharacterAttribute+32) = WORD BE
    //   0xFF     → Life    (CharacterAttribute+28) = WORD BE
    //   else     → Inventory slot N decrement: ItemAttribute[N].Durability--
    if (Size < 6) return;
    sub = Msg[3];
    NetLog("NET:  → 0x26 Life sub=0x%02x", sub);
    if (CharacterAttributePtr == 0) return;
    BYTE* charAttr = (BYTE*)(uintptr_t)CharacterAttributePtr;
    if (sub == 0xFD) {
        EnableUse = 0;
    } else if (sub == 0xFE) {
        *(WORD*)(charAttr + 32) = (WORD)((Msg[4] << 8) | Msg[5]);
        if (Size >= 12) gHeroVitals.SetMax(VITAL_LIFE, *(const DWORD*)(Msg + 8));   // ViewHP
    } else if (sub == 0xFF) {
        *(WORD*)(charAttr + 28) = (WORD)((Msg[4] << 8) | Msg[5]);
        if (Size >= 12) gHeroVitals.SetCurrent(VITAL_LIFE, *(const DWORD*)(Msg + 8));
    } else {
        int slot = (int)sub - 12;
        if (slot >= 0 && slot < 64) {
            ITEM* inv = (ITEM*)OffsetInventoryItems;
            ITEM* it = &inv[slot];
            if (it->Durability > 0) {
                it->Durability--;
            }
            if (it->Durability == 0) {
                memset(it, 0, sizeof(ITEM));
                it->Type = -1;
            }
        }
    }
}

// 0x27
void NetRecv_27(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveMana @ 0x00431A90 (port FIEL).
    // Server pushes Mana / BP / MaxMana / MaxBP updates.
    //   0xFE → MaxMana(offset 34) + MaxBP(offset 38), cada uno WORD BE
    //   0xFF → Mana(offset 30)    + BP(offset 36),    cada uno WORD BE
    if (Size < 8) return;
    sub = Msg[3];
    NetLog("NET:  → 0x27 Mana sub=0x%02x", sub);
    if (CharacterAttributePtr == 0) return;
    BYTE* charAttr = (BYTE*)(uintptr_t)CharacterAttributePtr;
    if (sub == 0xFE) {
        *(WORD*)(charAttr + 34) = (WORD)((Msg[4] << 8) | Msg[5]);
        *(WORD*)(charAttr + 38) = (WORD)((Msg[6] << 8) | Msg[7]);
        if (Size >= 16) {                                   // ViewMP / ViewBP
            gHeroVitals.SetMax(VITAL_MANA, *(const DWORD*)(Msg + 8));
            gHeroVitals.SetMax(VITAL_AG, *(const DWORD*)(Msg + 12));
        }
    } else if (sub == 0xFF) {
        *(WORD*)(charAttr + 30) = (WORD)((Msg[4] << 8) | Msg[5]);
        *(WORD*)(charAttr + 36) = (WORD)((Msg[6] << 8) | Msg[7]);
        if (Size >= 16) {
            gHeroVitals.SetCurrent(VITAL_MANA, *(const DWORD*)(Msg + 8));
            gHeroVitals.SetCurrent(VITAL_AG, *(const DWORD*)(Msg + 12));
        }
    } else {
        *(WORD*)(charAttr + 30) = (WORD)((Msg[4] << 8) | Msg[5]);
        if (Size >= 16) gHeroVitals.SetCurrent(VITAL_MANA, *(const DWORD*)(Msg + 8));
        int slot = (int)sub - 12;
        if (slot >= 0 && slot < 64) {
            BYTE* invBase = (BYTE*)&InventoryGridBase;
            BYTE* dur = invBase + slot * 68 + 11;
            if (*dur > 0) (*dur)--;
            if (*dur == 0) {
                *(short*)(invBase + slot * 68) = -1;
                memset(invBase + slot * 68 + 4, 0, 64);
            }
        }
    }
}

// ── Character config opcodes (DLL Protocol.cpp:308-327) ─────────
// Las structs PMSG_CHARACTER_*_RECV usan PBMSG_HEAD (3 bytes)
// + member alineado al tipo. WORD se alinea a 2 → +1 PAD entre header
// y data. DWORD se alinea a 4 → +1 PAD igual. Por eso los offsets son
// 4 para WORD/DWORD (no 3) y la size on-wire es 6/4/8 (no 5/4/7).
// Confirmado en debug.log: hdr=C1 op=DD size=6, op=DE size=4, op=DF size=8.
// 0xDD
void NetRecv_DD(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // [C1][06][DD][PAD][WORD level]  → offset 4
    if (Size >= 6) {
        WORD maxDelLvl = *(const WORD*)(Msg + 4);
        NetLog("NET:  → 0xDD CharDeleteMaxLevel=%u", maxDelLvl);
        g_CharDeleteMaxLevel = maxDelLvl;
    }
}

// 0xDE
void NetRecv_DE(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // [C1][04][DE][BYTE result]  → offset 3 (no padding for BYTE)
    if (Size >= 4) {
        BYTE flag = Msg[3];
        NetLog("NET:  → 0xDE CharCreationEnable=%u", flag);
        g_CharCreationEnable = flag;
    }
}

// 0xDF
void NetRecv_DF(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // [C1][08][DF][PAD][DWORD MaxLevel]  → offset 4
    if (Size >= 8) {
        DWORD maxLvl = *(const DWORD*)(Msg + 4);
        NetLog("NET:  → 0xDF MaxCharacterLevel=%u", maxLvl);
        g_MaxCharacterLevel = maxLvl;
    }
}

// Recv_Chat.cpp — paquetes del server: chat, susurros y avisos.
//
// Ver Net/Recv/NetRecv.h.


// ── CHAT ─────────────────────────────────────────────────────────
// Layout del server MuEmu (Protocol.h). IDA ReceiveChat (0x427630) lee el
// nombre en +3 y el mensaje en +13; desde 0.97.40 el nombre mide 40 bytes y el
// mensaje 200:
//   C1:00  PMSG_CHAT_SEND         name[40]@+3  message[200]@+43
//   C1:01  PMSG_CHAT_TARGET_SEND  index[2]@+3  message[200]@+5
//   C1:02  PMSG_CHAT_WHISPER_SEND name[40]@+3  message[200]@+43
// PMSG_CHAT_TARGET_SEND: el server manda por acá el mensaje de un NPC
// "hablado" (GCChatTargetSend — NpcTalk::NpcGuard lo usa para el guardia).
// Layout: index[2]@+3 (BE), message[200]@+5. Se muestra como burbuja de chat
// sobre la entidad.
// 0x01
void NetRecv_01(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    if (Size < 6) return;
    int entIdx = Entity_FindById((Msg[3] << 8) | Msg[4]);
    char cmsg[NetText::ChatMessageSize + 1] = {0};
    int clen = Size - 5;
    if (clen > (int)NetText::ChatMessageSize) clen = (int)NetText::ChatMessageSize;
    NetText::FromServer(cmsg, sizeof(cmsg), Msg + 5, clen);
    NetLog("NET:  → 0x01 ChatTarget ent=%d msg='%s'", entIdx, cmsg);
    if (entIdx >= 0 && entIdx < 400 && cmsg[0]) {
        BYTE* ent = (BYTE*)(uintptr_t)CharactersClient + (uintptr_t)entIdx * CHARACTER_STRIDE;
        if (ent[0] != 0) {
            // CreateChat(nombre, texto, entidad, 0, -1) — igual que el
            // path de NPC hover (RenderMonsterName).
            CreateChat((char*)EntityName::Get(ent), cmsg, AsCharacter(ent), 0, -1);
        }
    }
}

// 0x02
void NetRecv_02(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Whisper — mismo layout que chat normal; canal 3 (whisper) en el log.
    NetLog("NET:  → 0x02 ChatWhisper size=%d", Size);
    // PMSG_CHAT_WHISPER_SEND es de longitud VARIABLE (`14 + strlen`): no exigir
    // el tamaño MÁXIMO (243) — los `/post` dorados de
    // CommandManager::GCPostMessageGold llegan por este opcode con Size ~30.
    // PORT FIEL de IDA `ReceiveWhisper` @ 0x4278F0 (identificada por
    // disasm: la función sin nombre entre ReceiveChat y ReceiveNotice):
    //     a0 ac 1d e1 07  mov al, WhisperBlockFlag   ; m_bBlockWhisper
    //     84 c0 / 0f 85   test+jnz → descarta el mensaje
    //     8d 4a 03        lea ecx, [edx+3]       ; name  = buf+3
    //     8d 72 0d        lea esi, [edx+0Dh]     ; msg   = buf+13 (0.97.40: +43)
    //     6a 26 ...       PlayBuffer(0x26, 0, 0) ; sonido de whisper
    //     6a 00 ...       UIChatLogWindow_AddText(name, msg, 0)
    //
    // Canal **0** (como IDA) → negro sobre fondo celeste (0x9632C8FF), el look
    // clásico de whisper.
    const int MSG = 3 + (int)NetText::CharacterNameSize;
    if (Size >= MSG + 1 && WhisperBlockFlag == 0) {   // m_bBlockWhisper (toggle F3)
        char wname[NetText::CharacterNameSize + 1] = {0};
        char wmsg[NetText::ChatMessageSize + 1] = {0};
        NetText::FromServer(wname, sizeof(wname), Msg + 3, NetText::CharacterNameSize);
        // Copiar solo los bytes que el paquete realmente trae.
        int wlen = Size - MSG;
        if (wlen > (int)NetText::ChatMessageSize) wlen = (int)NetText::ChatMessageSize;
        NetText::FromServer(wmsg, sizeof(wmsg), Msg + MSG, wlen);
        // IDA ProtocolCore case 2: RegistWhisperID(10, strID) — con el
        // heroe de nivel < 10 anota al remitente para que despues se le
        // pueda contestar (ver Chat_WhisperGate) — y el sonido SOLO con
        // m_bWhisperSound (0x07E11D80).
        RegistWhisperID(10, wname);
        if (m_bWhisperSound)
            PlayBuffer(0x26, 0, 0);
        UIChatLogWindow_AddText(wname, wmsg, 0);
    }
}

// 0x0C
void NetRecv_0C(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA ProtocolCore case 0xC: PMSG_SERVER_MSG_SEND (C1:0C, MsgNumber).
    // MsgNumber 0 = el destinatario del susurro no esta conectado
    // (MuEmu: DGGlobalWhisperRecv -> GCServerMsgSend(index, 0)).
    //     if (!ReceiveBuffer[3]) UIChatLogWindow_AddText(ChatWhisperID, GlobalText[482], 2);
    if (Size >= 4 && Msg[3] == 0)
        UIChatLogWindow_AddText(ChatWhisperID, GlobalText[482], 2);
}

// 0x0D
void NetRecv_0D(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Port FIEL desde IDA ReceiveNotice (0x00427A00).
    //
    // PMSG_NOTICE_SEND server layout (server source
    // Mu-linux-97K/Source/MuServer/GameServer/Notice.cpp):
    //   struct { PBMSG_HEAD header; BYTE type; char message[256]; }
    //   = [C1][size][0x0D][type][message null-terminated]
    //
    // type 0 → CreateNotice(msg, 0) — CENTERED blue/cyan banner con
    //          blink (UI_AddNotice). Eventos del servidor (Blood
    //          Castle, Happy Hour, server close, etc).
    // type 1 → UIChatLogWindow_AddText — BLUE chat log local
    //          (mensajes personales: login welcome, errors, etc).
    // type 2 → guild notice (sprintf "Guild: %s" + CreateNotice
    //          gold). Deferred — guild stack no portado.
    //
    // El mensaje arranca en Msg+4 (no en Msg+7, que es el formato 5.2 con
    // campos extra).
    if (Size < 5) {
        NetLog("NET:  → 0x0D Notice size=%d (too small)", Size);
        return;
    }
    BYTE type = Msg[3];
    // El mensaje arranca en el offset 4 (después de C1, size, 0x0D, type).
    // El server termina el buffer con NUL, pero copiamos con
    // length cap as a safety net.
    char text[256] = {0};
    int textLen = Size - 4;
    if (textLen <= 0) {
        NetLog("NET:  → 0x0D Notice type=%d empty", type);
        return;
    }
    if (textLen > (int)sizeof(text) - 1) textLen = sizeof(text) - 1;
    // Los avisos se guardan en slots de 256: lo que no entre en UTF-8 se corta
    // sin partir un carácter.
    NetText::FromServer(text, sizeof(text), Msg + 4, textLen);
    NetLog("NET:  → 0x0D Notice type=%d msg='%s'", type, text);

    if (type == 0) {
        // Centered banner (blink cyan). Color flag stored at
        // slot[0x104]; el renderer UI_RenderNotices lo lee para cambiar
        // between blink-cyan (flag=0) and gold (flag=1).
        extern void __cdecl UI_AddNotice(char*, unsigned char);
        UI_AddNotice(text, 0);
    } else if (type == 1) {
        // Personal blue chat log entry.
        extern void UIChatLogWindow_AddText(const char* strID,
                                           const char* msg,
                                           int color);
        // IDA pasa una cadena vacía como strID, no NULL.
        UIChatLogWindow_AddText("", text, 1);
    } else if (type == 2) {
        // Guild notice — gold centered banner. Original IDA
        // formats with GlobalText[483] ("Guild Notice: %s").
        extern void __cdecl UI_AddNotice(char*, unsigned char);
        char guildText[320] = {0};
        SetGuildNoticeText(text);
        if (GlobalText[483] && GlobalText[483][0] != 0) {
            Platform::TextFormat(guildText, GlobalText[483], text);
            UI_AddNotice(guildText, 1);
        } else {
            UI_AddNotice(text, 1);
        }
    }
}

// 0x00
void NetRecv_00(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // PMSG_CHAT_SEND server→client — [C1][size][0x00][name 10B][msg 60B]
    // Delega al port FIEL `ReceiveChat` (IDA 0x427630): nombre y mensaje van
    // SEPARADOS (el renderLine del ChatListBox compone "name: text"), canal 3,
    // dispatch de prefijos ('~'=party/4, '@'=guild/5, '#'=solo burbuja) y
    // burbuja sobre el personaje (AssignChat).
    NetLog("NET:  → 0x00 Chat size=%d", Size);
    // GUARDA: el server manda `C1 04 00 xx` (4 bytes) como
    // ping/handshake. ReceiveChat lee name@+3 y el mensaje desde +13, así que
    // con 4 bytes sobre-lee. El IDA solo ACKea esos en estado login
    // (SceneFlag==2) y cae al parseo de chat en el resto → misma
    // sobre-lectura. Procesamos como chat solo si el paquete tiene el
    // tamaño mínimo de PMSG_CHAT_SEND (ver abajo) o estamos en el login.
    extern void __cdecl ReceiveChat(BYTE* ReceiveBuffer);
    // PMSG_CHAT_SEND es de longitud VARIABLE — el server hace
    //   header.set(0x00, sizeof(pMsg) - (sizeof(pMsg.message) - (size+1)))
    //   = 14 + strlen(mensaje)
    // así que no se puede exigir el tamaño MÁXIMO de la struct (73): se
    // perderían los mensajes cortos y los `/post` azul (`~`) y verde (`@`) de
    // CommandManager::GCPostMessageBlue/Green.
    // Mínimo real = 3 (hdr) + 10 (name) + 1 (al menos un char) = 14.
    // El server null-termina el mensaje, así que la lectura de 60 bytes
    // que hace ReceiveChat (fiel a IDA) se corta sola en el NUL.
    if (Size >= 14 || SceneFlag == 2) {
        ReceiveChat(Msg);
    } else {
        NetLog("NET:    0x00 too short (%d) — ping/handshake, no chat parse", Size);
    }
}

// Recv_Combat.cpp — paquetes del server: combate: daño, acciones, skills y muertes.
//
// Ver Net/Recv/NetRecv.h.


void ApplyPersistentSkillEffect97k(BYTE* entity, WORD effect, BYTE state)
{
    if (!entity || effect == 0) return;
    DWORD& physicalEffects = *(DWORD*)(entity + 120);

    if (state == 1) {
        if ((effect & 0x10) != 0) {
            DeleteEffect(1150, (intptr_t)entity, 1);
            CreateEffect(1150, (float*)(entity + 16), (float*)(entity + 28),
                         (float*)(entity + 232), (float*)1, (float*)entity,
                         (float*)-1, nullptr, 0);
        }
        if ((effect & 0x20) != 0 && (physicalEffects & 0x20) == 0) {
            DeleteEffect(190, (intptr_t)entity, 1);
            float angle[3] = { *(float*)(entity + 28), *(float*)(entity + 32),
                               *(float*)(entity + 36) };
            CreateEffect(190, (float*)(entity + 16), angle, (float*)(entity + 232),
                         (float*)1, (float*)entity, (float*)-1, nullptr, 0);
            angle[2] += 180.0f;
            CreateEffect(190, (float*)(entity + 16), angle, (float*)(entity + 232),
                         (float*)2, (float*)entity, (float*)-1, nullptr, 0);
        }
        if ((effect & 0x40) != 0 && (physicalEffects & 0x40) == 0) {
            DeleteEffect(1274, (intptr_t)entity, 0);
            float light[3] = { 1.0f, 1.0f, 1.0f };
            CreateEffect(1274, (float*)(entity + 16), (float*)(entity + 28),
                         light, nullptr, (float*)entity, (float*)-1, nullptr, 0);
            PlayBuffer(104, AsObject(entity), 0);
        }
        if ((effect & 0x80) != 0 && (physicalEffects & 0x80) == 0) {
            DeleteEffect(1274, (intptr_t)entity, 3);
            float light[3] = { 1.0f, 1.0f, 1.0f };
            CreateEffect(1274, (float*)(entity + 16), (float*)(entity + 28),
                         light, (float*)3, (float*)entity, (float*)-1, nullptr, 0);
        }
        if ((effect & 0x100) != 0 && (physicalEffects & 0x100) == 0 &&
            *(WORD*)(entity + 2) != 325) {
            PlayBuffer(103, 0, 0);
            DeleteJoint(266, (intptr_t)entity, 0);
            for (int i = 0; i < 5; ++i) {
                Joint_Create(266, (float*)(entity + 16), (float*)(entity + 16),
                              (float*)(entity + 28), 0,
                              (intptr_t)entity, 50.0f, -1, 0);
            }
        }
        // DESVIACION: IDA crea estos joints solo al castear; se recrean para
        // que el aura siga visible al reaparecer la entidad en el viewport.
        if ((effect & 0x08) != 0 && (physicalEffects & 0x08) == 0) {
            DeleteJoint(266, (intptr_t)entity, 4);
            for (int i = 0; i < 5; ++i) {
                Joint_Create(266, (float*)(entity + 16), (float*)(entity + 16),
                              (float*)(entity + 28), 4,
                              (intptr_t)entity, 20.0f, -1, 0);
            }
        }
        physicalEffects |= effect;
        return;
    }

    switch (effect) {
    case 0x08:  DeleteJoint(266, (intptr_t)entity, 4); break;
    case 0x10:  DeleteEffect(1150, (intptr_t)entity, 1); break;
    case 0x40:  DeleteEffect(1274, (intptr_t)entity, 0); break;
    case 0x80:  DeleteEffect(1274, (intptr_t)entity, 3); break;
    case 0x100: DeleteJoint(266, (intptr_t)entity, 0); break;
    default: break;
    }
    physicalEffects &= ~((DWORD)effect);
}

// CreateMagicShiny @ 004741E0. ReceiveMagicPosition lo llama en la
// primera mano del caster antes de la animación del hechizo. El pase de render de entidades
// keeps the model and bone matrices at +276, so no synthetic screen-space
// acá no hace falta posicionarlo.
void CreateMagicShiny97k(BYTE* entity, int hand)
{
    if (!entity || hand < 0 || hand > 1 || ModelsBase == 0) return;
    const intptr_t bones = *(intptr_t*)&AsObject(entity)->BoneMatrices;
    if (bones == 0) return;

    const WORD type = *(WORD*)(entity + 2);
    const BYTE bone = entity[EntityOffset(628 + hand * 24)];
    float offset[3] = { 0.0f, 0.0f, 0.0f };
    float position[3];
    float light[3] = { 1.0f, 0.5f, 0.2f };
    void* const model = (void*)(uintptr_t)(ModelsBase + type * BMD_STRIDE);

    BMD_TransformPosition(model, (float*)(uintptr_t)(bones + bone * 0x30),
                 offset, position, 1);
    float* const angle = AsObject(entity)->Angle;
    Particle_Spawn(1231, position, angle, light, hand, 0.0f, (intptr_t)entity);
    Particle_Spawn(1231, position, angle, light, hand + 2, 0.0f, (intptr_t)entity);
}

// 0x15
// DESVIACION (DLL Protocol.cpp GCDamageRecv): con GAMESERVER_EXTRA la vida
// que le queda al héroe viaja en ViewCurHP (+8); manda sobre la resta local.
static void SyncHeroLife(const BYTE* Msg, int Size, WORD* life)
{
    if (Size < 16) return;
    const DWORD view = *(const DWORD*)(Msg + 8);
    *life = view > 0xFFFF ? 0xFFFF : (WORD)view;
    gHeroVitals.SetCurrent(VITAL_LIFE, view);
}

void NetRecv_15(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Opcode 0x15 server→cliente = GCDamageSend → PMSG_DAMAGE_SEND per
    // Mu-linux-97K/Source/MuServer/GameServer/Protocol.cpp:1595-1626.
    //
    // Layout (basic, 7 bytes; con GAMESERVER_EXTRA es 15):
    //   [C1][07][0x15]
    //   [3] = (target_idx_hi & 0x7F) | (kill_flag << 7)
    //   [4] = target_idx_lo
    //   [5] = (damage_hi & 0x0F) | (damage_type & 0xF0)
    //   [6] = damage_lo
    //
    // El kill_flag (bit 7 de Msg[3]) es CRÍTICO: cuando vale 1, este
    // hit MATÓ al target. El cliente debe entonces:
    //   - Setear dead_flag (+0x34e = 1) para que no sea targetable
    //   - Disparar animación de muerte
    //   - Mostrar "+EXP / -damage" en HUD (placeholder por ahora)
    //
    // Port FIEL desde IDA ReceiveAttackDamage (0x0042ACC0). Parses damage + color flags,
    // le baja HP al héroe si el objetivo es el héroe, y llama a CreatePoint
    // (FUN_004792c0) para spawnear los números de daño flotantes en el espacio del mundo.
    if (Size < 7) {
        NetLog("NET:  → 0x15 Damage size=%d (too small, skip)", Size);
        return;
    }
    // Wire format: index[0] bits 0-6 + index[1] = id; el BIT ALTO es el
    // flag de ATURDIMIENTO, no un "kill flag" (la etiqueta vieja mentia).
    // Server (Protocol.cpp GCDamageSend):
    //     index[0] = (SET_NUMBERHB(bIndex) & 0x7F) | ((flag & 1) << 7)
    // y `flag` sale de la tirada de stun de Attack.cpp L441:
    //     if (rand() % 100 < m_DamageStuckRate[targetClass]) flag = 1;
    // cancelada si el objetivo va montado en Uniria/Dinorant y la config
    // lo prohibe.  Es lo que hace retroceder al que recibe el Lightning.
    BYTE  stunFlag  = (Msg[3] >> 7) & 0x01;
    WORD  targetId  = ((WORD)(Msg[3] & 0x7F) << 8) | Msg[4];
    // Damage: lower 12 bits across damage[0..1]; upper 4 bits of damage[0]
    // are damage-type flags.
    DWORD damage    = ((DWORD)(Msg[5] & 0x0F) << 8) | Msg[6];
    // El campo legacy `damage[2]` sólo lleva 12 BITS: el server hace
    //     damage[0] = (SET_NUMBERHB(dmg) & 0x0F) | (type & 0xF0);
    //     damage[1] =  SET_NUMBERLB(dmg);
    // o sea el nibble ALTO de damage[0] es el tipo y sólo quedan 4
    // bits para el byte alto del daño → máximo 0x0FFF = 4095, y por
    // encima de eso se pierden los bits 12+.
    //
    // Con `GAMESERVER_EXTRA=1` (nuestro server: el paquete llega con
    // size=16) el valor REAL viaja sin truncar en `ViewDamageHP`.
    // Layout de PMSG_DAMAGE_SEND (Protocol.h:203), con el padding
    // que mete el DWORD:
    //     +0..2  header      +3,+4  index[2]
    //     +5,+6  damage[2]   +7     PADDING
    //     +8..11 ViewCurHP   +12..15 ViewDamageHP
    if (Size >= 16) {
        const DWORD viewDamage = *(const DWORD*)(Msg + 12);
        if (viewDamage != 0) damage = viewDamage;
    }
    BYTE  typeBits  = (Msg[5] >> 4) & 0x0F;
    bool  bIgnore    = (typeBits & 1) != 0;  // yellow (PvP defense ignore)
    bool  bReflect   = (typeBits & 2) != 0;  // purple (reflect dmg)
    bool  bExcellent = (typeBits & 4) != 0;  // cyan
    bool  bCritical  = (typeBits & 8) != 0;  // blue
    NetLog("NET:  → 0x15 Damage tgt=%d dmg=%d flags=I%d/R%d/E%d/C%d kill=%d",
           targetId, damage, bIgnore, bReflect, bExcellent, bCritical, stunFlag);

    // Find target entity slot by entity_id (+0x1dc)
    BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
    BYTE* tgtSlot = nullptr;
    if (targetId == g_HeroKey && Hero) {
        tgtSlot = (BYTE*)Hero;
    } else {
        for (int s = 0; s < 400; ++s) {
            BYTE* sp = basePtr + s * CHARACTER_STRIDE;
            if (sp[0] && *(WORD*)(sp + EntityOffset(0x1dc)) == targetId) {
                tgtSlot = sp; break;
            }
        }
    }
    if (!tgtSlot) {
        NetLog("NET:    0x15 SKIP - target id=%d not found", targetId);
        return;
    }

    // ── Golpe con ATURDIMIENTO (bit alto del index) ──────────────
    // IDA ReceiveAttackDamage: TODO el cuerpo de abajo vive dentro de
    // `if (!(Key >> 15))`, y cuando el bit SI esta puesto la funcion
    // toma una rama corta y propia (L263-271):
    //     SetPlayerShock(c, Damage);          // sin rand y sin filtrar
    //     CreatePoint(c+16, Damage, rojo, 15.0);
    //     if (Key == HeroKey) { CharacterAttribute+28 -= Damage;
    //                           c+760 = Damage; }
    //
    // Ese SetPlayerShock es OTRO call site (0x42AD66) que el DLL de
    // inyeccion NO hookea -- solo suprime el de 0x42B33D, el de la
    // tirada 50/50 de mas abajo.  O sea aca el heroe SI se aturde, y
    // por eso en el cliente de referencia el Lightning te frena.
    if (stunFlag) {
        extern void __cdecl SetPlayerShock(CHARACTER* c, int Hit);
        SetPlayerShock(AsCharacter(tgtSlot), (int)damage);
        float pos[3] = { *(float*)(tgtSlot + 0x10),
                         *(float*)(tgtSlot + 0x14),
                         *(float*)(tgtSlot + 0x18) };
        float color[3] = { 1.0f, 0.0f, 0.0f };
        CreatePoint(pos, (int)damage, color, 15.0f);
        if (targetId == g_HeroKey && CharacterAttributePtr) {
            WORD* pHP = (WORD*)((BYTE*)(uintptr_t)CharacterAttributePtr + 28);
            if (damage < *pHP) *pHP -= damage; else *pHP = 0;
            *(WORD*)(tgtSlot + EntityOffset(760)) = (WORD)damage;
            SyncHeroLife(Msg, Size, pHP);
        }
        return;
    }

    // ── Hero HP decrement ────────────────────────────────────────
    // CharacterAttribute del héroe en CharacterAttributePtr; HP en el offset 28 (WORD).
    if (targetId == g_HeroKey && CharacterAttributePtr) {
        WORD* pHP = (WORD*)((BYTE*)(uintptr_t)CharacterAttributePtr + 28);
        if (damage < *pHP) *pHP -= damage;
        else *pHP = 0;
        SyncHeroLife(Msg, Size, pHP);
    }

    // ── Destello de bloqueo (efecto 259) ────────────────────────
    // IDA ReceiveAttackDamage L171-182, dentro de la rama
    // `Key == HeroKey`.  Sale solo con el buff 0x100 activo
    // (`c+120`, el bitfield que llena InsertBuffPhysicalEffect) y
    // solo si el heroe esta MIRANDO al atacante: el angulo hacia el
    // agresor tiene que estar a menos de 10 grados del facing.
    if (targetId == g_HeroKey &&
        (*(DWORD*)(tgtSlot + 120) & 0x100) == 0x100 &&
        basePtr && AttackPlayer >= 0 && AttackPlayer < 400)
    {
        const float* cm = (const float*)(basePtr + CHARACTER_STRIDE * AttackPlayer);
        const float fAngle = CreateAngle(cm[4], cm[5],
                                          *(float*)(tgtSlot + 16),
                                          *(float*)(tgtSlot + 20));
        if (fabsf(fAngle - cm[9]) < 10.0f) {
            float ang[3] = { 0.0f, 0.0f, fAngle + 180.0f };
            CreateEffect(259, (float*)(tgtSlot + 16), ang,
                         (float*)(tgtSlot + 232),
                         (float*)0, (float*)tgtSlot,
                         (float*)(intptr_t)-1, (float*)0, 0);
        }
    }

    // ReceiveAttackDamage (IDA 0042ACC0) no transiciona una
    // entidad a muerta y nunca llama a SetPlayerDie. El bit alto
    // identifica el golpe terminal para presentar el daño, pero
    // la transición de estado llega en ReceiveDie (0x17). Llamar a
    // SetPlayerDie acá hacía que el héroe/objetivo local entrara en su
    // action before MoveCharacter's native death sequence.

    // ── Cachea el último daño en la entidad (+0x2F8 = 760) per IDA ──
    *(WORD*)(tgtSlot + EntityOffset(760)) = damage;

    // ── Hit reaction (anim + grunt) — SetPlayerShock ─────────────
    // Imported from companion-DLL `IgnoreRandomStuck`
    // patch (Patchs.cpp). The original 0.97k client rolls a 50/50
    // el chequeo aleatorio adentro de ReceiveAttackDamage y llama a
    // SetPlayerShock incondicionalmente cuando la tirada pasa — eso
    // produce el bug del "random stuck", donde el héroe se traba en la
    // anim de shock 130 en medio del combate. El DLL companion hookea el
    // call site para saltearlo cuando la entidad es el jugador (tipo 390).
    // Reproducimos el mismo comportamiento acá: los monstruos reciben
    // su anim de shock + el quejido; el jugador NO.
    if (damage > 0 && !stunFlag &&
        *(WORD*)(tgtSlot + 2) != 390)
    {
        // 50/50 random roll matching IDA `rand() & 0x80000001`.
        unsigned r = (unsigned)rand() & 0x80000001u;
        bool fire = (r == 0) ||
                    (((int)r < 0) &&
                     ((((char)r - 1) | (int)0xFFFFFFFE) == -1));
        if (fire) {
            extern void __cdecl SetPlayerShock(CHARACTER* c, int Hit);
            SetPlayerShock(AsCharacter(tgtSlot), (int)damage);
        }
    }

    // ── Spawn damage popup ───────────────────────────────────────
    // CreatePoint(Position[3], Value, Color[3], scale)
    // Per IDA ReceiveAttackDamage:
    //   damage==0 → MISS: scale=15, color white(hero) or gray(other)
    //   IGNORE   → yellow (1,1,0)  scale=50
    //   EXCELLENT→ cyan   (0,1,0.6)scale=50
    //   CRITICAL → blue   (0,0.6,1)scale=50
    //   REFLECT  → purple (1,0,1)  scale=15
    //   else hero target  → red    (1,0,0)
    //   else other target → orange (1,0.6,0)
    float pos[3];
    pos[0] = *(float*)(tgtSlot + 0x10);
    pos[1] = *(float*)(tgtSlot + 0x14);
    pos[2] = *(float*)(tgtSlot + 0x18);
    float color[3];
    float scale;
    int   displayValue;
    if (damage == 0) {
        displayValue = -1;  // MISS sentinel
        scale = 15.0f;
        if (targetId == g_HeroKey) {
            color[0] = color[1] = color[2] = 1.0f;     // white miss
        } else {
            color[0] = color[1] = color[2] = 0.5f;     // gray miss
        }
    } else {
        displayValue = (int)damage;
        scale = 15.0f;
        if (bIgnore) {
            scale = 50.0f;
            color[0] = 1.0f; color[1] = 1.0f; color[2] = 0.0f;  // yellow
        } else if (bExcellent) {
            scale = 50.0f;
            color[0] = 0.0f; color[1] = 1.0f; color[2] = 0.6f;  // cyan
        } else if (bCritical) {
            scale = 50.0f;
            color[0] = 0.0f; color[1] = 0.6f; color[2] = 1.0f;  // blue
        } else if (bReflect) {
            color[0] = 1.0f; color[1] = 0.0f; color[2] = 1.0f;  // purple
        } else if (targetId == g_HeroKey) {
            color[0] = 1.0f; color[1] = 0.0f; color[2] = 0.0f;  // red
        } else {
            color[0] = 1.0f; color[1] = 0.6f; color[2] = 0.0f;  // orange
        }
    }
    CreatePoint(pos, displayValue, color, scale);
}

// 0x18
void NetRecv_18(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Port FIEL desde IDA ReceiveAction (0x0042B4F0). Server PMSG_ACTION_SEND format:
    //   struct {
    //     PBMSG_HEAD header;  // [C1][size][0x18]
    //     BYTE index[2];      // [3..4] entity index BIG-endian
    //     BYTE dir;           // [5] direction (1..8) → angle = (dir-1)*45
    //     BYTE action;        // [6] action code (NOT raw anim_state)
    //   };
    //
    // Ojo: el action es Msg[6], no el dir de Msg[5], y no se escribe crudo como
    // anim_state.
    //
    // Action codes per IDA (con sufijo "(walk)" si bit 1 de c+444==2):
    //   18  → emote 92 (sound 81)
    //   100 → SetPlayerAttack (atk1) — dispatched por weapon
    //   101 → SetPlayerAttack (atk2)
    //   102/103 → SetPlayerStop (cancel)
    //   108..125 → emotes: pares walk/idle (anim 93..122)
    //   126..131 → special anims 123..127
    //   else → SetAction(c, raw action)
    if (Size < 7) return;
    // IDA ReceiveAction:14 NO maskea el bit 7 de Msg[3]: es el byte alto del Key
    // completo (16 bits).  El `& 0x7F` (kill_flag) es del 0x15, NO del 0x18:
    // aplicarlo acá hace fallar el match con +0x1dc del slot real o anima una
    // entidad equivocada.
    WORD entityKey = (WORD)((Msg[3] << 8) | Msg[4]);
    BYTE dirByte  = Msg[5];                  // [5] = dir (1..8)
    BYTE action   = Msg[6];                  // [6] = action code
    NetLog("NET:  → 0x18 Action key=0x%04x dir=%d act=%d", entityKey, dirByte, action);

    // FindCharacterIndex equivalent: walk CharactersClient[400]
    // matching +0x1dc == entityKey. NO hero-key shortcut — el
    // hero es solo otra entity en el pool. Si no hay match, bail.
    BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
    BYTE* slot = nullptr;
    int slotIdx = -1;
    for (int s = 0; s < 400; ++s) {
        BYTE* sp = basePtr + s * CHARACTER_STRIDE;
        if (sp[0] && *(WORD*)(sp + EntityOffset(0x1dc)) == entityKey) {
            slot = sp; slotIdx = s; break;
        }
    }
    if (!slot) {
        NetLog("NET:    0x18 SKIP key=0x%04x not found", entityKey);
        return;
    }
    // ReceiveAction uses FindCharacterIndex without a Hero
    // excepción: una acción válida para el jugador local tiene que seguir
    // el mismo camino de animación que cualquier otra entidad.
    const bool isHero = (slot == (BYTE*)Hero);
    NetLog("NET:    0x18 RESOLVED key=0x%04x -> slot=%d isHero=%d type=0x%04x",
           entityKey, slotIdx, isHero ? 1 : 0,
           (int)*(WORD *)&AsCharacter(slot)->Object.Type);

    // Update facing per IDA ReceiveAction:21:
    //   *(float*)(c + 36) = (dir - 1) * 45.0
    AsCharacter(slot)->Object.Angle[2] = ((float)(int)dirByte - 1.0f) * 45.0f;
    AsCharacter(slot)->Movement = 0;  // alive flag cleared (per IDA c+748=0)
    // ReceiveAction también aplica la grilla objetivo recibida antes
    // (+774/+775) a la posición de mundo, antes de la animación.
    AsCharacter(slot)->Object.Position[0] = (float)AsCharacter(slot)->TargetX * 100.0f + 50.0f;
    AsCharacter(slot)->Object.Position[1] = (float)AsCharacter(slot)->TargetY * 100.0f + 50.0f;

    // Helper: equivalente a SetAction — setea anim_state guardando el previo en cache
    auto SetAnim = [](BYTE* s, BYTE animId) {
        AsObject(s)->PriorAction = AsObject(s)->CurrentAction;
        AsObject(s)->CurrentAction = animId;
        AsObject(s)->AnimationFrame = 0.0f;
    };
    bool walking = (AsCharacter(slot)->Class & 7) == 2;

    switch (action) {
    case 18:
        SetAnim(slot, 92);
        PlayBuffer(81, 0, 0);
        break;
    case 100: case 101: {
        // Ataque despachado — llama a SetPlayerAttack para animar por
        // weapon equipped. SetPlayerAttack is SetPlayerAttack.
        extern void __cdecl SetPlayerAttack(CHARACTER*, int, int, int);
        SetPlayerAttack(AsCharacter(slot), 0, 0, 0);
        AttackPlayer = slotIdx;      // IDA: AttackPlayer = Index
        AsCharacter(slot)->SkillStage = 1;             // c+757=1 attack pending
        *(int *)&AsCharacter(slot)->Object.AnimationFrame = 0;   // reset frame
        *(WORD *)&AsCharacter(slot)->TargetCharacter = 0xFFFF;  // c+784 = -1 (no skill target)
        break;
    }
    case 102: case 103: {
        extern void __cdecl SetPlayerStop(CHARACTER*);  // SetPlayerStop
        SetPlayerStop(AsCharacter(slot));
        break;
    }
    case 108: SetAnim(slot, walking ? 135 : 133); break;
    case 109: SetAnim(slot, walking ? 140 : 139); break;
    case 110: SetAnim(slot, walking ? 138 : 137); break;
    case 111: SetAnim(slot, walking ? 94  : 93);  break;
    case 112: SetAnim(slot, walking ? 96  : 95);  break;
    case 113: SetAnim(slot, walking ? 98  : 97);  break;
    case 114: SetAnim(slot, walking ? 104 : 103); break;
    case 115: SetAnim(slot, walking ? 102 : 101); break;
    case 116: SetAnim(slot, walking ? 106 : 105); break;
    case 117: SetAnim(slot, walking ? 108 : 107); break;
    case 118: SetAnim(slot, walking ? 100 : 99);  break;
    case 119: SetAnim(slot, walking ? 110 : 109); break;
    case 120: SetAnim(slot, walking ? 112 : 111); break;
    case 121: SetAnim(slot, walking ? 114 : 113); break;
    case 122: SetAnim(slot, walking ? 116 : 115); break;
    case 123: SetAnim(slot, walking ? 118 : 117); break;
    case 124: SetAnim(slot, walking ? 120 : 119); break;
    case 125: SetAnim(slot, walking ? 122 : 121); break;
    case 126: SetAnim(slot, 123); break;
    case 127: SetAnim(slot, 124); break;
    case 128: SetAnim(slot, 128); break;
    case 129: SetAnim(slot, 125); break;
    case 130: SetAnim(slot, 126); break;
    case 131: SetAnim(slot, 127); break;
    // Gestos 5.2 en los huecos 68..73 de player.bmd (el 72, Rush largo, no tiene codigo).
    case 132: SetAnim(slot, 68); break;   // Hustle
    case 133: SetAnim(slot, 69); break;   // Provocation
    case 134: SetAnim(slot, 70); break;   // Look around
    case 135: SetAnim(slot, 71); break;   // Cheers
    case 136: SetAnim(slot, 73); break;   // Dance (COME_UP en 5.2)
    default:
        // Emotes propios (CustomAnim.bmd): 137 + n, enlazados a un canal del modelo.
        if (action >= 137 && action - 137 < CustomAnim_Count()) {
            const int channel = CustomAnim_Acquire(action - 137);
            if (channel >= 0) { SetAnim(slot, (BYTE)channel); EmoteSound_Start(slot, action - 137); }
            break;
        }
        // Desconocido — setea la acción cruda como anim_state (coincide con IDA
        // SetAction default branch).
        SetAnim(slot, action);
        break;
    }
}

// 0x07
void NetRecv_07(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // PMSG_EFFECT_STATE_SEND (C1:07): [state][effect:LE16]
    // [index:BE16].  MuEmu sends this whenever a persistent
    // effect starts or ends (including Mana Shield = 0x100).
    if (Size < 8) return;
    const BYTE state = Msg[3];
    const WORD effect = (WORD)(Msg[4] | (Msg[5] << 8));
    const WORD entityKey = (WORD)((Msg[6] << 8) | Msg[7]);
    BYTE* entityBase = (BYTE*)(uintptr_t)CharactersClient;
    if (!entityBase) return;
    bool foundEntity = false;
    for (int slotIndex = 0; slotIndex < 400; ++slotIndex) {
        BYTE* entity = entityBase + slotIndex * CHARACTER_STRIDE;
        // FindCharacterIndex (0045AC80) requires an active slot.
        if (!entity[0] || *(WORD*)(entity + EntityOffset(476)) != entityKey) continue;

        // ProtocolCore 004389A0 llama a Insert/Clear sólo cuando el
        // requested mask changes the entity's physical-effects
        // bitmap. Esto importa para los efectos con owner visual:
        // un arranque duplicado no tiene que recrear sus partículas/joints.
        const DWORD currentEffects = *(DWORD*)(entity + 120);
        if (state == 1) {
            if ((currentEffects & effect) != effect) {
                ApplyPersistentSkillEffect97k(entity, effect, 1);
            }
        } else if ((currentEffects & effect) == effect) {
            ApplyPersistentSkillEffect97k(entity, effect, 0);
        }
        foundEntity = true;
        break;
    }
    NetLog("NET:    EffectState state=%u effect=0x%03X key=%u entity=%s",
           (unsigned)state, (unsigned)effect, (unsigned)entityKey,
           foundEntity ? "found" : "missing");
}

// 0x19
void NetRecv_19(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // PacketHandler_0x19 Skill — server tells client about skill effects.
    // Format: [C1][size][0x19][skill_idx][src_id_hi][src_id_lo][tgt_id_hi][tgt_id_lo]
    // Delega en PacketHandler_0x19 (Combat/Skills.cpp), que tiene
    // the full 30+ skill type dispatch (Poison/Ice/Lightning/Combo/etc.).
    if (Size < 8) return;
    NetLog("NET:  → 0x19 Skill idx=%d size=%d", Msg[3], Size);
    extern void PacketHandler_0x19(BYTE* pkt);
    PacketHandler_0x19((BYTE*)Msg);
}

// 0x1E
void NetRecv_1E(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveMagicContinue @ 0042CD10. El broadcast del server es
    // [C3][size][1E][skill][casterHi][casterLo][x][y][dir].
    // El casteo local ya es dueño de su animación; las entidades remotas
    // eligen acá la acción específica del skill.
    if (Size < 9) return;
    const WORD casterKey = (WORD)((Msg[4] << 8) | Msg[5]);
    BYTE* caster = nullptr;
    BYTE* entityBase = (BYTE*)(uintptr_t)CharactersClient;
    for (int slotIndex = 0; slotIndex < 400; ++slotIndex) {
        BYTE* candidate = entityBase + slotIndex * CHARACTER_STRIDE;
        if (*(WORD*)(candidate + EntityOffset(476)) == casterKey) {
            caster = candidate;
            break;
        }
    }
    if (!caster) return;

    const BYTE skill = Msg[3];
    // ReceiveMagicContinue @ 0042CD10 stores the received skill
    // en c+770 antes de armar c+757. CharacterAnimation después
    // llama a AttackStage, que despacha sus efectos visuales desde
    // this exact byte (Evil Spirit included).
    AsCharacter(caster)->Skill = skill;
    caster[EntityOffset(776)] = Msg[6];
    caster[EntityOffset(777)] = Msg[7];
    if (caster == (BYTE*)Hero) {
        AsCharacter(caster)->SkillStage = 1;
        *(WORD *)&AsCharacter(caster)->TargetCharacter = 0xFFFF;
        caster[EntityOffset(756)] = 0;
        return;
    }

    // DESVIACION (DLL Protocol.cpp, GCDurationSkillAttackRecv): ReceiveMagicContinue
    // no toca la orientación, y el 0x10 sin pasos que manda el que castea no gira
    // a la entidad remota; el skill salía hacia donde miraba antes.  El paquete
    // trae `dir` = Angle[2] * 256/360 del que castea (Msg[8]; x,y es su casilla).
    AsObject(caster)->Angle[2] = (float)Msg[8] * (360.0f / 256.0f);

    if (*(WORD *)&AsCharacter(caster)->Object.Type == 390) {
        switch (skill) {
        case 10: SetAction(AsObject(caster), 90); break;
        case 12: SetAction(AsObject(caster), 88); break;
        case 14: SetAction(AsObject(caster), 89); break;
        case 24:
        case 52: SetPlayerAttack(AsCharacter(caster), 0, 0, 0); break;
        case 41:
        case 55: SetAction(AsObject(caster), 61); break;
        case 42: SetAction(AsObject(caster), 62); break;
        case 43: SetAction(AsObject(caster), 67); break;
        case 47: SetAction(AsObject(caster), 66); break;
        case 56: SetAction(AsObject(caster), 81); break;
        default: SetPlayerMagic(AsCharacter(caster)); break;
        }
    } else {
        SetPlayerAttack(AsCharacter(caster), 0, 0, 0);
    }
    *(DWORD *)&AsCharacter(caster)->Object.AnimationFrame = 0;
    AsCharacter(caster)->SkillStage = 1;
    // DESVIACION: Triple Shot de otro jugador dispara ya. El modelo 390 anima
    // con la velocidad de ataque del héroe local; si es más lenta que la del
    // que tira, el 0x1E siguiente resetea la etapa antes del frame 5 y sólo
    // sale una de cada varias tandas de flechas.
    if (skill == 24 && *(WORD *)&AsCharacter(caster)->Object.Type == 390)
        AsCharacter(caster)->SkillStage = 15;
    *(WORD *)&AsCharacter(caster)->TargetCharacter = 0xFFFF;
    caster[EntityOffset(756)] = 0;
}

// 0x1B
void NetRecv_1B(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ProtocolCore @ 004389A0: PMSG_SKILL_CANCEL_SEND
    // [C1][6][1B][skill][casterHi][casterLo]. Clear the exact
    // flag de efecto físico asociado al skill cancelado.
    if (Size < 6) return;
    DWORD effectMask = 0;
    switch (Msg[3]) {
    case 1:    effectMask = 1; break;
    case 7:    effectMask = 2; break;
    case 0x10: effectMask = 0x100; break;
    case 0x1B: effectMask = 8; break;
    case 0x1C: effectMask = 4; break;
    case 0x30: effectMask = 0x10; break;
    case 0x33: effectMask = 0x20; break;
    case 0x37: effectMask = 0x40; break;
    default: break;
    }
    if (effectMask == 0) return;

    const WORD casterKey = (WORD)((Msg[4] << 8) | Msg[5]);
    BYTE* entityBase = (BYTE*)(uintptr_t)CharactersClient;
    for (int slotIndex = 0; slotIndex < 400; ++slotIndex) {
        BYTE* caster = entityBase + slotIndex * CHARACTER_STRIDE;
        if (caster[0] && *(WORD*)(caster + EntityOffset(476)) == casterKey) {
            // La misma limpieza que ReceiveEffectState(state=0): apenas
            // clearing +120 leaves Mana Shield's joint 266 (and
            // other owner-bound visuals) alive after cancellation.
            ApplyPersistentSkillEffect97k(caster, (WORD)effectMask, 0);
            break;
        }
    }
}

// 0x16
void NetRecv_16(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveDieExp @ 0x0042DB60 — port FIEL.  Es la variante CHICA
    // del 0x9C: mismo cuerpo, pero con la experiencia en un WORD en
    // vez de los campos View* de 32 bits.
    //
    // IDA L105-207:
    //   Key    = Rb[4] + (Rb[3] << 8);
    //   Exp    = Rb[6] + (Rb[5] << 8);
    //   Damage = Rb[8] + (Rb[7] << 8);
    //   Index  = FindCharacterIndex(Key & 0x7FFF);
    //   c      = CharactersClient + 916 * Index;
    //   Color  = { 1.0, 0.6, 0.0 };
    //   if ( Key & 0xFFFF8000 ) { SetPlayerDie(c); CreatePoint(...); }
    //   else { Hero+756 = 2; Hero+758 = Damage; Hero+784 = Index;
    //          CreatePoint(...); }
    //   c+765 = 1;  c+748 = 0;
    //   CharacterAttribute+16 += Exp;
    //   if ( Exp > 0 ) { sprintf(Buffer, GlobalText[486], Exp);
    //                    UIChatLogWindow_AddText(...); }
    //
    // MuEmu NO manda este opcode (usa el 0x9C, GCMonsterDieSend →
    // PMSG_REWARD_EXPERIENCE_SEND con header.setE(0x9C)), asi que en
    // la practica no corre.  Se porta igual porque lo que habia antes
    // era una rama inventada ("teleport begin/end + kill confirm") que
    // escribia el dead_flag `target[0x2FD] = 1` sobre un indice sin
    // validar — y +765 es justo el filtro de "vivo" del barrido de
    // sub_45FEC0, o sea marcaba entidades como muertas y las volvia
    // invisibles para el reporte de blancos del 0x1D.
    if (Size < 9) { NetLog("NET:  → 0x16 DieExp size=%d (corto)", Size); return; }
    {
        const int   key   = Msg[4] + (Msg[3] << 8);
        const DWORD exp   = (DWORD)(Msg[6] + (Msg[5] << 8));
        const int   dmg   = Msg[8] + (Msg[7] << 8);
        const int   index = FindCharacterIndex(key & 0x7FFF);

        NetLog("NET:  → 0x16 DieExp key=%04X idx=%d exp=%u dmg=%d",
               key & 0x7FFF, index, exp, dmg);

        float color[3] = { 1.0f, 0.6f, 0.0f };   // naranja
        if (index >= 0 && index < 400 && CharactersClient) {
            BYTE* c = (BYTE*)(uintptr_t)CharactersClient + CHARACTER_STRIDE * index;
            if (key & 0xFFFF8000) {
                extern void __cdecl SetPlayerDie(CHARACTER* c_in);   // SetPlayerDie
                SetPlayerDie(AsCharacter(c));
            } else if (Hero) {
                BYTE* hero = (BYTE*)Hero;
                *(BYTE*) (hero + EntityOffset(756)) = 2;        // gate de las esferas de EXP
                *(WORD*) (hero + EntityOffset(758)) = (WORD)dmg;
                *(WORD*) (hero + EntityOffset(784)) = (WORD)index;
            }
            CreatePoint((float*)(c + 16), dmg, color, 15.0f);
            AsCharacter(c)->Dead = 1;   // dead_flag (+0x2FD)
            AsCharacter(c)->Movement = 0;
        }

        if (CharacterAttribute)
            *(DWORD*)((BYTE*)(uintptr_t)CharacterAttribute + 16) += exp;

        if ((int)exp > 0) {
            char Buffer[100];
            sprintf(Buffer, GlobalText[486], exp);
            UIChatLogWindow_AddText(nullptr, Buffer, 1);
        }
    }
}

// 0x17
void NetRecv_17(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveDie @ 0042F030. El paquete es exactamente la clave de la
    // entidad en los bytes 3..4; no es una actualización de HP/escudo. IDA
    // marca la entidad como muerta, detiene su movimiento y despacha
    // the model-specific death animation.
    if (Size < 5) {
        NetLog("NET:  → 0x17 Die size=%d (too small, skip)", Size);
        return;
    }
    const WORD entityId = (WORD)((Msg[3] << 8) | Msg[4]);
    BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
    BYTE* entity = nullptr;
    if (entityId == g_HeroKey && Hero) {
        entity = (BYTE*)Hero;
    } else if (basePtr) {
        for (int slot = 0; slot < 400; ++slot) {
            BYTE* candidate = basePtr + slot * CHARACTER_STRIDE;
            if (candidate[0] && *(WORD*)(candidate + EntityOffset(0x1DC)) == entityId) {
                entity = candidate;
                break;
            }
        }
    }
    if (!entity) {
        NetLog("NET:  → 0x17 Die id=%d (entity missing)", entityId);
        return;
    }

    // ReceiveDie exacta (0042F030): sólo arranca el contador de muerte
    // y detiene el movimiento. MoveCharacter incrementa +765 y
    // despacha SetPlayerDie en el frame terminal nativo.
    AsCharacter(entity)->Dead = 1;
    AsCharacter(entity)->Movement = 0;
    // DESVIACION: si moria en medio de un gesto o un emote propio, la animacion de
    // muerte lo pisa ya, sin esperar los 15 ticks del contador de MoveCharacter.
    {
        const BYTE act = AsObject(entity)->CurrentAction;
        if ((act >= 68 && act <= 73) || CustomAnim_EmoteOfAction(act) >= 0) {
            extern void __cdecl SetPlayerDie(CHARACTER* c_in);
            SetPlayerDie(AsCharacter(entity));
        }
    }

    // Blood Castle: caer del puente al morir (IDA 0x42F030 L18-56).
    //   c+405 = m_bActionStart (lo consume MoveCharacter L572 y
    //           RenderCharacter L361/L757)
    //   c+192/196 Gravity/Velocity . c+200 spin . c+204/216 caida
    //   c+408..416 m_vDownAngle   . c+420..428 m_vDeadPosition
    // El tile tiene que tener el bit 0x20 (TW_ACTION); la direccion
    // de la caida sale de si el tile de al lado (indice +1 o -1)
    // tiene 0x08 (TW_NOGROUND).
    entity[EntityOffset(405)] = 0;
    if ((int)gMapManager.GetCurrentMap() >= 11 && (int)gMapManager.GetCurrentMap() <= 16) {
        const int gx = (int)(AsCharacter(entity)->Object.Position[0] * 0.01f);
        const int gy = (int)(AsCharacter(entity)->Object.Position[1] * 0.01f);
        const int wallIndex = ((gy & 0xFF) << 8) | (gx & 0xFF);
        if ((TerrainWall[wallIndex] & 0x20) == 0x20) {
            entity[EntityOffset(772)] = 0;
            entity[EntityOffset(405)] = 1;
            *(float*)(entity + 216) = (float)(rand() % 10) + 10.0f;
            AsCharacter(entity)->Object.Velocity = (float)(rand() % 20) + 20.0f;
            const float angle = (float)(rand() % 10) + 85.0f;
            if ((TerrainWall[(wallIndex + 1) & 0xFFFF] & 8) == 8) {
                *(float*)(entity + EntityOffset(416)) = -angle;
                *(int*)(entity + EntityOffset(408)) = 0;
                *(int*)(entity + EntityOffset(412)) = 0;
            } else if ((TerrainWall[(wallIndex - 1) & 0xFFFF] & 8) == 8) {
                *(float*)(entity + EntityOffset(416)) = angle;
                *(int*)(entity + EntityOffset(408)) = 0;
                *(int*)(entity + EntityOffset(412)) = 0;
            }
            *(int *)&AsCharacter(entity)->Object.Angle[2]  = *(int*)(entity + EntityOffset(416));
            *(float*)(entity + 192) = (float)(rand() % 6) + 8.0f;
            *(float*)(entity + 196) = (float)(-(rand() % 2)) + 13.0f;
            const int spin = rand();
            *(int*)(entity + EntityOffset(424)) = *(int *)&AsCharacter(entity)->Object.Position[1];
            *(int*)(entity + EntityOffset(428)) = *(int *)&AsCharacter(entity)->Object.Position[2];
            *(int*)(entity + EntityOffset(420)) = *(int *)&AsCharacter(entity)->Object.Position[0];
            *(float*)(entity + 200) = (float)(spin % 45);
        }
        if (Hero && entity == (BYTE*)Hero) {
            clearMatchInfo();   // clearMatchInfo
        }
    }

    const int entitySlot = basePtr ? (int)((entity - basePtr) / CHARACTER_STRIDE) : -1;
    NetLog("NET:  → 0x17 Die id=%d slot=%d fall=%d",
           entityId, entitySlot, entity[EntityOffset(405)]);
}

// 0x9C
void NetRecv_9C(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveDieExpLarge @ 0x42E5C0 — el paquete que MuEmu manda de
    // verdad al morir un mob: GCMonsterDieSend (Protocol.cpp:1811)
    // usa PMSG_REWARD_EXPERIENCE_SEND con header.setE(0x9C).
    // (El 0x16 / PMSG_MONSTER_DIE_SEND del Protocol.h no se usa.)
    //
    // Layout con el padding del struct — el cliente lo lee EXACTO:
    //   +3,+4  BYTE  index[2]        (bit 0x8000 = el muerto era player)
    //   +5     padding
    //   +6..9  WORD  experience[2]   (HW en +6, LW en +8)
    //   +10,11 BYTE  damage[2]
    //   +12..  ViewDamageHP / ViewExperience / ViewNextExperience
    //
    // IDA L102-123:
    //   v28 = Rb[4] + (Rb[3] << 8);
    //   v83 = *(WORD*)(Rb+8) + (*(WORD*)(Rb+6) << 16);   // exp 32-bit
    //   v30 = Rb[11] + (Rb[10] << 8);                    // damage
    //   Index = FindCharacterIndex(v28 & 0x7FFF);
    //   if (v28 & 0x8000) { SetPlayerDie(c); CreatePoint(...); }
    //   else { Hero+756 = 2; Hero+758 = v30; Hero+784 = Index;
    //          CreatePoint(...); }
    //   c+765 = 1; c+748 = 0;
    //   CharacterAttribute+16 += v83;
    //   if (v83 > 0) { sprintf(GlobalText[486], v83); chat log }
    //
    // `Hero+756 = 2` es lo que dispara las DOS esferas de EXP que
    // van del mob al jugador: MoveCharacter (0x449900 L2450) hace
    //   if (c+756 == 2) { CreateJoint(1258, ..., subtype 0);
    //                     CreateJoint(1258, ..., subtype 1); }
    // y limpia +756/+758 al final del bloque. Ese consumidor ya
    // estaba portado (MoveCharacter, Entity/Character_Motion.cpp) — faltaba el writer.
    if (Size < 12) { NetLog("NET:  → 0x9C DieExp size=%d (corto)", Size); return; }
    {
        const int   key   = Msg[4] + (Msg[3] << 8);
        const DWORD exp   = (DWORD)(*(WORD*)(Msg + 8))
                          + ((DWORD)(*(WORD*)(Msg + 6)) << 16);
        const int   dmg   = Msg[11] + (Msg[10] << 8);
        const int   index = FindCharacterIndex(key & 0x7FFF);

        NetLog("NET:  → 0x9C DieExp key=%04X idx=%d exp=%u dmg=%d",
               key & 0x7FFF, index, exp, dmg);

        float color[3] = { 1.0f, 0.6f, 0.0f };   // naranja
        if (index >= 0 && index < 400 && CharactersClient) {
            BYTE* c = (BYTE*)(uintptr_t)CharactersClient + CHARACTER_STRIDE * index;
            if (key & 0xFFFF8000) {
                // Murio un PLAYER (PvP): anim de muerte, sin EXP.
                extern void __cdecl SetPlayerDie(CHARACTER* c_in);
                SetPlayerDie(AsCharacter(c));
            } else if (Hero) {
                BYTE* hero = (BYTE*)Hero;
                *(BYTE*) (hero + EntityOffset(756)) = 2;        // gate de las esferas
                *(WORD*) (hero + EntityOffset(758)) = (WORD)dmg;
                *(WORD*) (hero + EntityOffset(784)) = (WORD)index;
            }
            CreatePoint((float*)(c + 16), dmg, color, 15.0f);
            AsCharacter(c)->Dead = 1;   // dead_flag (+0x2FD)
            AsCharacter(c)->Movement = 0;
        }

        if (CharacterAttribute)
            *(DWORD*)((BYTE*)(uintptr_t)CharacterAttribute + 16) += exp;

        if ((int)exp > 0) {
            char Buffer[100];
            sprintf(Buffer, GlobalText[486], exp);
            UIChatLogWindow_AddText(nullptr, Buffer, 1);
        }
    }
}

// 0x1A
void NetRecv_1A(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveMagicPosition @ 0x0042D780 (port FIEL).
    // Server broadcasts a magic-area-attack:
    //   Msg[3..4] = caster entity ID (BE)
    //   Msg[5..6] = ID del skill mágico (BE) (se usa para el efecto visual)
    //   Msg[7]    = direction byte (unused in viz)
    //   Msg[8]    = target count
    //   Msg[9+i*2..10+i*2] = target IDs (BE)
    // Por cada objetivo: anim de shock + popup de daño.
    if (Size < 9) return;
    WORD casterId = ((WORD)Msg[3] << 8) | Msg[4];
    BYTE count = Msg[8];
    NetLog("NET:  → 0x1A MagicPosition caster=%d targets=%d", casterId, count);

    // Find caster, set magic-cast animation
    BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
    BYTE* caster = nullptr;
    for (int s = 0; s < 400; ++s) {
        BYTE* sp = basePtr + s * CHARACTER_STRIDE;
        if (sp[0] && *(WORD*)(sp + EntityOffset(0x1dc)) == casterId) {
            caster = sp; break;
        }
    }
    if (caster) {
        CreateMagicShiny97k(caster, 0);
        AsCharacter(caster)->Object.PriorAction = AsCharacter(caster)->Object.CurrentAction;
        AsCharacter(caster)->Object.CurrentAction = 90;            // cast anim (action 90)
        AsCharacter(caster)->Object.AnimationFrame = 0.0f;
        AsCharacter(caster)->Skill = Msg[5];           // ReceiveMagicPosition
        AsCharacter(caster)->SkillStage = 1;             // attack pending
        PlayBuffer(88, 0, 0);          // magic cast sound
    }

    // Iterate targets — apply shock + damage popup
    if (Size >= 9 + (int)count * 2) {
        for (int i = 0; i < count; ++i) {
            WORD tgtId = ((WORD)Msg[9 + i*2] << 8) | Msg[10 + i*2];
            BYTE* tgt = nullptr;
            if (tgtId == g_HeroKey && Hero) {
                tgt = (BYTE*)Hero;
            } else {
                for (int s = 0; s < 400; ++s) {
                    BYTE* sp = basePtr + s * CHARACTER_STRIDE;
                    if (sp[0] && *(WORD*)(sp + EntityOffset(0x1dc)) == tgtId) {
                        tgt = sp; break;
                    }
                }
            }
            if (!tgt) continue;
            // Daño cacheado en +760 (0x2F8) por el 0x15 — se usa como visual
            WORD dmg = *(WORD*)(tgt + EntityOffset(760));
            // ReceiveMagicPosition tira el mismo 50/50 de reacción
            // que usaba el original antes de dibujar el daño en área.
            const unsigned r = (unsigned)rand() & 0x80000001u;
            const bool shock = (r == 0) ||
                               ((int)r < 0 &&
                                ((((char)r - 1) | (int)0xFFFFFFFE) == -1));
            if (shock) SetPlayerShock(AsCharacter(tgt), dmg);
            if (dmg) {
                float pos[3];
                pos[0] = *(float*)(tgt + 0x10);
                pos[1] = *(float*)(tgt + 0x14);
                pos[2] = *(float*)(tgt + 0x18);
                float color[3] = { 1.0f, 0.6f, 0.0f };
                CreatePoint(pos, (int)dmg, color, 15.0f);
            }
            // Hero damaged: decrement HP
            if (tgtId == g_HeroKey && CharacterAttributePtr) {
                WORD* pHP = (WORD*)((BYTE*)(uintptr_t)CharacterAttributePtr + 28);
                if (dmg && dmg <= *pHP) *pHP -= dmg;
                else if (dmg) *pHP = 0;
            }
        }
    }
}

// Recv_Event.cpp — paquetes del server: eventos: Devil Square, Blood Castle y Golden Archer.
//
// Ver Net/Recv/NetRecv.h.


// ── 0x8E-0x99 — EVENTOS, no guild ─────────────────────────────
// IDA y MuEmu coinciden en que son eventos: ver la tabla
// completa en la cabecera de `src/Net_Events.cpp`.
// El guild de verdad esta en 0x50-0x56, mas arriba en este mismo
// switch.
// 0x8E
void NetRecv_8E(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Devil Square admission levels (GameServer extension)
    extern void Recv_DevilSquareRequiredLevels(BYTE* Msg, int Size);
    Recv_DevilSquareRequiredLevels((BYTE*)Msg, Size);
}

// 0x8F
void NetRecv_8F(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Blood Castle admission levels (GameServer extension)
    extern void Recv_BloodCastleRequiredLevels(BYTE* Msg, int Size);
    Recv_BloodCastleRequiredLevels((BYTE*)Msg, Size);
}

// 0x90
void NetRecv_90(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveMoveToDevilSquareResult @ 0x00436820
    NetLog("NET:  -> 0x90 MoveToDevilSquareResult");
    extern void Recv_MoveToDevilSquareResult(BYTE* Msg, int Size);
    Recv_MoveToDevilSquareResult((BYTE*)Msg, Size);
}

// 0x91
void NetRecv_91(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveEventZoneOpenTime @ 0x00436CB0
    NetLog("NET:  -> 0x91 EventZoneOpenTime type=%u remain=%u",
           (unsigned)(Size > 3 ? Msg[3] : 0),
           (unsigned)(Size > 4 ? Msg[4] : 0));
    extern void Recv_EventZoneOpenTime(BYTE* Msg, int Size);
    Recv_EventZoneOpenTime((BYTE*)Msg, Size);
}

// 0x92
void NetRecv_92(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // StartMatchCountDown @ 0x0047EC00
    NetLog("NET:  -> 0x92 StartMatchCountDown type=%d", Size >= 4 ? Msg[3] + 1 : -1);
    extern void Recv_StartMatchCountDown(BYTE* Msg, int Size);
    Recv_StartMatchCountDown((BYTE*)Msg, Size);
}

// 0x93
void NetRecv_93(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveDevilSquareRank @ 0x00436A80
    NetLog("NET:  -> 0x93 DevilSquareRank");
    extern void Recv_DevilSquareRank(BYTE* Msg, int Size);
    Recv_DevilSquareRank((BYTE*)Msg, Size);
}

// 0x94
void NetRecv_94(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveEventChipInfomation @ 0x004372C0
    NetLog("NET:  -> 0x94 EventChipInfomation");
    extern void GoldenArcher_Recv94(BYTE* Msg, int Size);
    GoldenArcher_Recv94((BYTE*)Msg, Size);
}

// 0x95
void NetRecv_95(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveEventChip @ 0x00437380
    NetLog("NET:  -> 0x95 EventChip");
    extern void GoldenArcher_Recv95(BYTE* Msg, int Size);
    GoldenArcher_Recv95((BYTE*)Msg, Size);
}

// 0x96
void NetRecv_96(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveMutoNumber @ 0x004373A0
    NetLog("NET:  -> 0x96 MutoNumber");
    extern void GoldenArcher_Recv96(BYTE* Msg, int Size);
    GoldenArcher_Recv96((BYTE*)Msg, Size);
}

// 0x97
void NetRecv_97(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Golden Archer del evento propio (C1:97:00..04)
    extern void GoldenArcher_Recv97(BYTE* Msg, int Size);
    GoldenArcher_Recv97((BYTE*)Msg, Size);
}

// 0x9D
void NetRecv_9D(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveScratchResult @ 0x00437400 / resultado del evento propio
    extern void GoldenArcher_Recv9D(BYTE* Msg, int Size);
    GoldenArcher_Recv9D((BYTE*)Msg, Size);
}

// 0x99
void NetRecv_99(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveServerImmigration @ 0x004373D0
    NetLog("NET:  -> 0x99 ServerImmigration");
    extern void Recv_ServerImmigration(BYTE* Msg, int Size);
    Recv_ServerImmigration((BYTE*)Msg, Size);
}

// 0x9A
void NetRecv_9A(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveMoveToEventMatchResult @ 0x00436AC0
    extern void Recv_MoveToBloodCastleResult(BYTE* Msg, int Size);
    Recv_MoveToBloodCastleResult((BYTE*)Msg, Size);
}

// 0x9B
void NetRecv_9B(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveMatchGameCommand @ 0x00436E40 -- estado del evento
    // (Blood Castle / Devil Square).  Es lo que alimenta el cartel
    // lateral con el tiempo restante y el contador de monstruos.
    //
    // MuEmu: CBloodCastle::GCBloodCastleStateSend,
    //        PMSG_BLOOD_CASTLE_STATE_SEND (BloodCastle.h:65)
    //   +3     BYTE state
    //   +4,+5  WORD time
    //   +6,+7  WORD MaxMonster
    //   +8,+9  WORD CurMonster
    //   +10,11 WORD EventItemOwner
    //   +12    BYTE EventItemLevel
    // El struct no lleva padding (state en +3 y el primer WORD en
    // +4, que ya esta alineado), asi que coincide exacto con los
    // indices de palabra del decompile.
    if (Size < 13) { NetLog("NET:  -> 0x9B MatchState size=%d (corto)", Size); return; }
    {
        const BYTE state     = Msg[3];
        const WORD tRemain   = *(WORD*)(Msg + 4);
        const WORD maxMon    = *(WORD*)(Msg + 6);
        const WORD curMon    = *(WORD*)(Msg + 8);
        const short itemOwner= *(short*)(Msg + 10);
        const BYTE itemLevel = Msg[12];

        NetLog("NET:  -> 0x9B MatchState state=%u t=%u mon=%u/%u owner=%d lvl=%u",
               state, tRemain, curMon, maxMon, itemOwner, itemLevel);

        switch (state) {
        case 0:
            // Arranca el evento: todos los jugadores a la anim 128
            // y BGM del castillo en loop.
            Characters_SetActionAll(128);
            PlayBuffer(110, 0, 1);
            // fallthrough  (IDA: `goto LABEL_3`)
        case 1:
        case 4: {
            SetMatchInfo((BYTE)(state + 1), 900, tRemain, maxMon, curMon);
            // Marca quien lleva el arma del evento.  sub_45ACC0 ademas
            // LIMPIA el flag +744 en todas las entidades antes de
            // devolver el indice, o sea el portador es unico.
            if (itemOwner != -1 && itemLevel != 0xFF && itemLevel != 0) {
                const int idx = Character_FindByKey_WithClear(itemOwner & 0x7FFF);
                if (CharactersClient && idx >= 0 && idx < 400) {
                    BYTE* c = (BYTE*)(uintptr_t)CharactersClient + CHARACTER_STRIDE * idx;
                    *(BYTE*)(c + EntityOffset(744)) = itemLevel;
                }
            } else if (itemOwner == -1 || itemLevel == 0) {
                // DESVIACION DEL PORT.  El gate de arriba es fiel a IDA
                // (`if (owner != -1) if (lvl != 0xFF) if (lvl)`), pero con
                // ese gate NADIE limpia +744 cuando se devuelve el arma:
                // MuEmu manda `owner=-1 lvl=0` y acto seguido
                // `owner=0 lvl=255`, y los dos caen fuera del if.  El arma
                // quedaba colgada de la espalda hasta cambiar de mapa.
                // `sub_45ACC0` limpia el flag en TODAS las entidades antes
                // de buscar, asi que llamarla con una key imposible es
                // exactamente "que no lo lleve nadie".
                Character_FindByKey_WithClear(0xFFFF);
            }
            break;
        }
        case 2:
            clearMatchInfo();          // clearMatchInfo
            StopBuffer(110, 1);
            break;
        case 3:
            // Puerta destruida: dispara la animacion de derrumbe
            // sobre el objeto tipo 36 del mapa actual
            // (la consume MoveObject_Special / sub_4FA5F0).
            SetActionObject((int)gMapManager.GetCurrentMap(), 36, 20, 1);
            break;
        default:
            break;
        }
    }
}

// 0x0B
void NetRecv_0B(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA ProtocolCore case 0xB (inline).  MuEmu: GCEventStateSend,
    // PMSG_EVENT_STATE_SEND [C1][05][0B][state][event].
    //   event 1 -> EnableEvent = (state != 0)
    //   event 3 -> EnableEvent = state ? 3 : 0
    // y en todos los casos DeleteBoids() (0x500A80): apaga los 40
    // slots de Boids (= g_WeatherSlotPool).  La cola DebugText que
    // IDA llena antes no tiene lectores en el binario; se omite.
    if (Size < 5) return;
    NetLog("NET:  → 0x0B EventState state=%d event=%d", Msg[3], Msg[4]);
    if (Msg[4] == 1)      WeatherModeState = (Msg[3] != 0) ? 1 : 0;   // EnableEvent
    else if (Msg[4] == 3) WeatherModeState = (Msg[3] != 0) ? 3 : 0;
    // event 2 = Tamachan.  No existe en el 0.97k; viene del 0.98j
    // (ProtocolCore 0x4437A0, bloque en 0x444299):
    //     if (state) { sub_46C220(); sub_46C190(); }   // limpiar + aparecer
    //     else         sub_46C250();                   // despedir
    // y despues DeleteBoids(), como los otros tipos.
    else if (Msg[4] == 2) {
        if (Msg[3]) { Tamachan_Clear(); Tamachan_Spawn(); }
        else        Tamachan_Dismiss();
    }
    for (int i = 0; i < 40; ++i)
        g_WeatherSlotPool[i * OBJECT_STRIDE] = 0;
}

// Recv_Guild.cpp — paquetes del server: guild, marcas de guild y guerra de guilds.
//
// Ver Net/Recv/NetRecv.h.


int  s_GuildRecordKey[kGuildMarkRecordCount] = { 0 };

// DESVIACION (0.97.40): el registro de 80 bytes guarda el nombre en +0..8 y la
// marca en +9, así que un nombre de 32 bytes no entra. El completo vive en esta
// tabla; el registro conserva una copia cortada en un borde de cluster.
static char s_GuildMarkName[kGuildMarkRecordCount][NetText::GuildNameSize + 1] = {};

BYTE* GuildMark_Record(int row)
{
    return (BYTE*)GuildInfoTable + row * 80;
}

int GuildMark_UpsertRecord(int key, const BYTE* serverName, const BYTE* mark32)
{
    char name[NetText::GuildNameSize + 1] = {};
    NetText::FromServer(name, sizeof(name), serverName, NetText::GuildNameSize);
    int row = -1;
    for (int i = 0; i < kGuildMarkRecordCount; ++i) {
        if (GuildMark_Record(i)[0] != 0 && strcmp(s_GuildMarkName[i], name) == 0) {
            row = i;
            break;
        }
    }
    if (row < 0) {
        for (int i = 0; i < kGuildMarkRecordCount; ++i) {
            if (GuildMark_Record(i)[0] == 0) { row = i; break; }
        }
    }
    if (row < 0) row = 0; // misma alternativa de tabla acotada que 00434DC0.

    BYTE* dst = GuildMark_Record(row);
    s_GuildRecordKey[row] = key;
    memset(dst, 0, 80);
    TextEngine::CopyTruncated((char*)dst, 9, name);
    TextEngine::CopyTruncated(s_GuildMarkName[row], sizeof(s_GuildMarkName[row]), name);
    if (mark32) {
        for (int i = 0; i < 64; ++i)
            dst[9 + i] = (i & 1) ? (mark32[i / 2] & 0x0F)
                                  : (mark32[i / 2] >> 4);
    }
    return row;
}

// IDA: FUN_00434DC0/RenderTrade — búsqueda compartida por la clave de guild.
extern "C" int GuildMark_FindRecordByKey(int key)
{
    for (int i = 0; i < kGuildMarkRecordCount; ++i)
        if (GuildMark_Record(i)[0] != 0 && s_GuildRecordKey[i] == key)
            return i;
    return -1;
}

extern "C" const char* Guild_GetMarkName(int row)
{
    return (row >= 0 && row < kGuildMarkRecordCount && GuildMark_Record(row)[0])
        ? s_GuildMarkName[row] : "";
}

// sub_434DC0 guarda las celdas 8x8 decodificadas de la marca de guild en record+9. Dejamos
// el renderer detrás de este accesor para que su índice de marca siga siendo el mismo índice
// de registro que escriben los paquetes de viewport 5B/5C en Character+474.
extern "C" const BYTE* Guild_GetMarkPixels(int row)
{
    return (row >= 0 && row < kGuildMarkRecordCount)
        ? GuildMark_Record(row) + 9 : nullptr;
}

// ── Guerra de guild (IDA: FUN_00435390 / E0 / 4F0 / AA0) ────────────────────
// Estos controladores cubren deliberadamente sólo el estado de paquetes y el ciclo
// de relaciones demostrados. Las acciones de celebración y el resto de la UI
// de guerra pertenecen a una unidad funcional posterior.
void GuildWar_CopyOpponentName(const BYTE* packet)
{
    NetText::FromServer(GuildWarName, NetText::GuildNameSize + 1, packet + 3, NetText::GuildNameSize);
}

int GuildMark_FindRecordByName(const char* name)
{
    for (int i = 0; i < kGuildMarkRecordCount; ++i)
        if (GuildMark_Record(i)[0] != 0 && strcmp(s_GuildMarkName[i], name) == 0)
            return i;
    return -1;
}

// IDA: FUN_00423CE0 — recalcula la relación local, aliada o enemiga de una entidad.
// IDA: FUN_00423CE0 (0x00423CE0)
void __cdecl GuildWar_UpdateEntityRelation(uintptr_t entityAddress, int, int, int)
{
    BYTE* entity = (BYTE*)(uintptr_t)entityAddress;
    BYTE* hero = (BYTE*)(uintptr_t)Hero;
    if (!entity || !AsCharacter(entity)->Object.Live || !hero) return;

    AsCharacter(entity)->GuildTeam = 0;
    const short heroGuild = *(short*)(hero + EntityOffset(474));
    if (heroGuild != -1 && AsCharacter(entity)->GuildMarkIndex == heroGuild)
        AsCharacter(entity)->GuildTeam = 1;

    if (!EnableGuildWar) return;
    if (GuildWarIndex == -1) {
        if (!GuildWarName[0]) return;
        GuildWarIndex = GuildMark_FindRecordByName(GuildWarName);
    }
    if (GuildWarIndex >= 0 && AsCharacter(entity)->GuildMarkIndex == GuildWarIndex)
        AsCharacter(entity)->GuildTeam = 2;
}

void GuildWar_RefreshEntityRelations()
{
    BYTE* entities = (BYTE*)(uintptr_t)CharactersClient;
    if (!entities) return;

    for (int i = 0; i < 400; ++i) {
        BYTE* entity = entities + i * CHARACTER_STRIDE;
        GuildWar_UpdateEntityRelation(reinterpret_cast<uintptr_t>(entity), 0, 0, 0);
    }
}

// IDA: FUN_00423DB0.  The client keeps the normal guild relation (1) while
// clearing the active-war relation (2) from every visible entity.  This is
// intentionally separate from the legacy function with the same old label in
// Crypto.cpp, which belongs to the already-validated Trade cleanup path.
extern "C" void GuildWar_ResetClientState()
{
    EnableGuildWar = 0;
    GuildWarIndex = -1;
    GuildWarName[0] = '\0';
    GuildWar_RefreshEntityRelations();
}

void ReceiveDeclareWar97k(const BYTE* packet, int size)
{
    if (size < (int)sizeof(Proto::PMSG_GUILD_WAR_DECLARE_SEND)) return;
    Proto::PMSG_GUILD_WAR_DECLARE_SEND message;
    memcpy(&message, packet, sizeof(message));
    NetText::FromServer(GuildWarName, sizeof(message.GuildName) + 1, message.GuildName, sizeof(message.GuildName));
    // DESVIACION DLL: GCGuildWarDeclareRecv asigna ambos tipos, sin heredar soccer.
    EnableSoccer = (message.type == 1);
    SetErrorMessage(128);
}

void ReceiveDeclareWarResult97k(const BYTE* packet, int size)
{
    if (size < 4) return;
    static const int kText[] = { 519, 520, 521, 522, 523, 524, 525 };
    const BYTE result = packet[3];
    if (result < _countof(kText))
        UIChatLogWindow_AddText(nullptr, GlobalText[kText[result]], 2);

    // IDA limpia el estado de declaración pendiente sólo cuando la guerra no está activa.
    if (result != 1 && !EnableGuildWar) {
        GuildWar_ResetClientState();
    }
}

void ReceiveGuildBeginWar97k(const BYTE* packet, int size)
{
    // PMSG_GUILD_WAR_START_SEND (0.97.40): GuildName[32]@+3, type, team.
    const int NAME = (int)NetText::GuildNameSize;
    if (size < 5 + NAME) return;
    EnableGuildWar = 1;
    GuildWar_CopyOpponentName(packet);
    const bool soccer = packet[3 + NAME] != 0;
    if (soccer) EnableSoccer = 1;   // IDA no lo apaga en la otra rama
    HeroSoccerTeam = packet[4 + NAME];
    GuildWarIndex = GuildMark_FindRecordByName(GuildWarName);

    char notice[300] = {};
    Platform::TextFormatTruncated(notice, sizeof(notice), Platform::TruncateText,
                GlobalText[soccer ? 533 : 526], GuildWarName);
    UI_AddNotice(notice, 1);
    GuildWar_RefreshEntityRelations();

    // IDA: SetActionClass(Hero, Hero, 128, 128) y además manda el 0x18 por su
    // cuenta (doble envío, igual que el binario).
    SetActionClass(AsCharacter(Hero), AsObject(Hero), 128, 128);
    SendRequestAction(128);
}

void ReceiveGuildEndWar97k(const BYTE* packet, int size)
{
    if (size < 4) return;
    static const int kText[] = { 527, 528, 529, 530, 531, 532, 480 };
    const BYTE result = packet[3];
    if (result < _countof(kText)) {
        char notice[300] = {};
        Platform::TextFormatTruncated(notice, sizeof(notice), Platform::TruncateText, "%s", GlobalText[kText[result]]);
        UI_AddNotice(notice, 1);
    }

    EnableSoccer = 0;
    GuildWar_ResetClientState();

    // IDA: resultados 1, 2 y 4 -> Win = 2 -> (113, 121); 0, 3 y 5 -> Win = 0 ->
    // (107, 117); el 6 (Win = 1) no anima ni manda nada. Cada rama llama a
    // SetActionClass y ademas manda el 0x18 por su cuenta (doble envio fiel).
    if (result == 6) return;
    const bool victoryAction = result == 1 || result == 2 || result == 4;
    SetActionClass(AsCharacter(Hero), AsObject(Hero), victoryAction ? 113 : 107, victoryAction ? 121 : 117);
    SendRequestAction(victoryAction ? 121 : 117);
}

// 0x53
void NetRecv_53(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveGuildLeave @ 00434950.
    if (Size < 4) return;
    static const int textIndex[] = { 511, 512, 513, 514, 515 };
    const BYTE result = Msg[3];
    if (result < _countof(textIndex))
        UIChatLogWindow_AddText(nullptr, GlobalText[textIndex[result]], 2);
    if (result == 1 || result == 4) {
        if (result == 4 && Hero) {
            const short row = *(short*)((BYTE*)Hero + EntityOffset(474));
            if (row >= 0 && row < kGuildMarkRecordCount) {
                s_GuildRecordKey[row] = -1;
                GuildMark_Record(row)[0] = 0;
                s_GuildMarkName[row][0] = 0;
            }
            *(short*)((BYTE*)Hero + EntityOffset(474)) = -1;
        }
        g_nGuildMemberCount = -1;
        GuildOpened = 0;
    }
    NetLog("NET: GuildLeave result=%u", (unsigned)result);
}

// 0x54
void NetRecv_54(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // El server manda `[C1][03][54]` (`GCGuildMasterQuestionSend`,
    // Protocol.cpp:1795) al hablar con el Guild Master cumpliendo los
    // requisitos.
    //
    // Si NO se cumplen, el server ni siquiera manda esto: contesta un
    // chat o un notice (NpcTalk.cpp:197-220 — ya estas en un guild,
    // nivel insuficiente, resets insuficientes).
    //
    // Mismo criterio que el 0x55 de abajo: se distingue por tamaño.
    if (Size == 3) {
        GuildCreator_OpenQuestionFromServer();
        NetLog("NET: GuildCreatorQuestion (dialogo previo)");
        return;
    }
    // 0x54 — server requests "close inventory" (port 0.52 sub_407BA0).
    NetLog("NET:  → 0x54 InventoryClose");
    Recv_InventoryClose(Msg);
}

// 0x55
void NetRecv_55(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // MuEmu CGGuildMasterOpenRecv authorizes the native guild
    // creador con el frame de tres bytes C1:03:55.
    if (Size == 3) {
        GuildCreator_OpenFromServer();
        NetLog("NET: GuildCreatorOpen");
        return;
    }
    // 0x55 — server requests "open inventory" (port 0.52 sub_407BD0).
    NetLog("NET:  → 0x55 InventoryOpen");
    Recv_InventoryOpen(Msg);
}

// 0x56
void NetRecv_56(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveCreateGuildResult @ 00435280.
    if (Size < 4) return;
    static const int textIndex[] = { 516, -1, 517, 518, 940, 941, 942 };
    const BYTE result = Msg[3];
    if (result == 1) {
        GuildCreator_CloseFromResult();
        PlayBuffer(28, 0, 0);
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
    } else if (result < _countof(textIndex) && textIndex[result] >= 0) {
        UIChatLogWindow_AddText(nullptr, GlobalText[textIndex[result]], 2);
    }
    NetLog("NET: GuildCreateResult result=%u", (unsigned)result);
}

// 0x50
void NetRecv_50(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Guild invitation. ProtocolCore stores the inviter viewport
    // clave y después abre el diálogo 119; la respuesta es C1:51, no el
    // C1:41 de party. Mantener este estado aislado de los pedidos de party.
    if (Size < 5) return;
    GuildInviteKey = (DWORD)((Msg[3] << 8) | Msg[4]);
    SetErrorMessage(119);
    NetLog("NET: -> 0x50 GuildRequest inviter=%u",
           (unsigned)GuildInviteKey);
}

// 0x51
void NetRecv_51(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveGuildResult @ 00434780: outcome text + dismiss.
    if (Size < 4) return;
    static const int textIndex[] = { 503, 504, 505, 506,
                                     507, 508, 509, 510 };
    const BYTE result = Msg[3];
    if (result < _countof(textIndex))
        UIChatLogWindow_AddText(nullptr, GlobalText[textIndex[result]], 2);
    SetErrorMessage(0);
    NetLog("NET: -> 0x51 GuildResult result=%u", (unsigned)result);
}

// 0x52
void NetRecv_52(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveGuildList @ 004348B0. MuEmu Guild.h defines the
    // native long frame as:
    // [C2][sizeHi][sizeLo][52][result][count][TotalScore:DWORD]
    // [score] followed by count * { name[10], number, connected }.
    // La rama 0x65 existente es de otro protocolo y
    // no se puede usar acá porque los offsets de sus campos difieren.
    // Ojo con el PADDING de la struct del server (MuEmu Guild.h):
    //     struct PMSG_GUILD_LIST_SEND {
    //         PWMSG_HEAD header;   // C2:52   +0..3
    //         BYTE  result;        //         +4
    //         BYTE  count;         //         +5
    //                              //         +6,+7  PADDING
    //         DWORD TotalScore;    //         +8..11   (alineado a 4)
    //         BYTE  score;         //         +12
    //     };                       // sizeof = 16
    // Los miembros (`PMSG_GUILD_LIST`, 0.97.40: name[40], number, connected =
    // 42 bytes) arrancan en +16, no en +11.
    const int kHeaderSize = 16;
    if (Size < kHeaderSize) return;
    const BYTE count = Msg[5];
    // IDA: FUN_004348B0 avanza el staging DAT_07e91790 de a 13
    // bytes. El espacio real hasta GuildInfoTable es 0x22C: admite
    // 42 registros, aunque MuEmu hoy envíe como máximo 40.
    const int NAME = (int)NetText::CharacterNameSize;
    const int memberSize = NAME + 2;
    const int maxMembers = kGuildMemberRecordCount;
    const int memberCount = (count < maxMembers) ? count : maxMembers;
    if (Size < kHeaderSize + (int)count * memberSize) return;

    g_nGuildMemberCount = memberCount;
    GuildTotalScore = *(const int*)(Msg + 8);
    if (GuildTotalScore < 0) GuildTotalScore = 0;
    // Se alimenta el WIDGET de lista (WhisperChatWidget), que es de donde
    // `RenderGuildList` saca las filas (`GuildInfoTable` el render lo usa nada más
    // que para el nombre del guild en el título).
    // Fiel a IDA ReceiveGuildList @0x4348B0: vtable[10] para limpiar
    // y vtable[28] por cada miembro, con el registro de 13 bytes
    //   name[41] · connected · party (o -1), ver kGuildMemberRecordSize.
    GuildList_Clear();
    memset(byte_7E91790, 0, kGuildMemberRecordCount * kGuildMemberRecordSize);
    for (int i = 0; i < memberCount; ++i) {
        const BYTE* src = Msg + kHeaderSize + i * memberSize;
        // El original arma cada registro EN `byte_7E91790` (stride
        // 13) y desde ahi se lo pasa a vtable[28]; el estado 126 de
        // UI_InGameMenu lo re-lee para el paquete de expulsar, asi
        // que hay que dejarlo escrito, no solo en un local.
        char* rec = &byte_7E91790[i * kGuildMemberRecordSize];
        NetText::FromServer(rec, NAME + 1, src, NAME);
        // IDA: FUN_004348B0 lee `number` en +10 y lo entrega al
        // widget como estado visual; el byte +11 determina el
        // número de party: negativo → byte & 0x7F, no negativo → -1.
        // MuEmu conserva ese orden en PMSG_GUILD_LIST.
        char connected = (char)src[NAME];
        char partyByte = (char)src[NAME + 1];
        char party     = (partyByte >= 0) ? (char)-1
                                           : (char)(partyByte & 0x7F);
        rec[NAME + 1] = connected;
        rec[NAME + 2] = party;
        GuildList_AddMember(rec, connected, party);
    }
    NetLog("NET: -> 0x52 GuildList result=%u members=%d score=%d",
           (unsigned)Msg[4], memberCount, GuildTotalScore);
}

// 0x5A
void NetRecv_5A(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: ProtocolCore → FUN_00434DC0 una vez por registro. El
    // contador es pkt[4]; cada registro (PMSG_VIEWPORT_GUILD_INFO, 0.97.40) es
    // [key:2][name:32][mark:32] = 66 bytes.
    const int NAME = (int)NetText::GuildNameSize;
    const int entrySize = 2 + NAME + 32;
    if (Size < 5) return;
    const BYTE count = Msg[4];
    if (Size < 5 + (int)count * entrySize) return;
    for (int i = 0; i < count; ++i) {
        const BYTE* entry = Msg + 5 + i * entrySize;
        GuildMark_UpsertRecord((entry[0] << 8) | entry[1],
                               entry + 2, entry + 2 + NAME);
    }
    NetLog("NET: GuildMark batch count=%u", (unsigned)count);
}

// 0x5C
void NetRecv_5C(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: clave de entidad + registro independiente de nombre/marca;
    // asocia la fila devuelta a Character+474 y luego recalcula la relación.
    // PMSG_GUILD_VIEWPORT_CREATE_SEND (0.97.40): index[2], GuildName[32], Mark[32].
    if (Size < 5 + (int)NetText::GuildNameSize + 32) return;
    const WORD entityKey = (WORD)((Msg[3] << 8) | Msg[4]);
    const int row = GuildMark_UpsertRecord(-1, Msg + 5, Msg + 5 + NetText::GuildNameSize);
    if (s_IsRebuildingHero && entityKey == g_HeroKey) {
        // Ver Recv_JoinMapServer: no asociar al slot viejo que va
        // a ser borrado; la marca queda pendiente para el héroe nuevo.
        s_PendingHeroGuildMarkRow = (short)row;
        s_HasPendingHeroGuildMark = true;
        NetLog("NET: GuildMark hero=%u row=%d diferido por F3/03",
               (unsigned)entityKey, row);
        return;
    }
    const int entitySlot = FindCharacterIndex(entityKey);
    BYTE* base = (BYTE*)(uintptr_t)CharactersClient;
    if (base && entitySlot >= 0 && entitySlot < 400) {
        BYTE* entity = base + entitySlot * CHARACTER_STRIDE;
        *(short*)(entity + EntityOffset(474)) = (short)row;
        // IDA: FUN_00423CE0 recibe la entidad después de actualizar Character+474.
        GuildWar_UpdateEntityRelation(reinterpret_cast<uintptr_t>(entity), 0, 0, 0);
        GuildWar_RefreshEntityRelations();
    }
    NetLog("NET: GuildMark entity=%u row=%d", (unsigned)entityKey, row);
}

// 0x5D
void NetRecv_5D(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: limpia la fila de guild de esta entidad y cierra/reinicia
    // el estado de la lista de miembros de Guild. No es un paquete Trade.
    if (Size < 5) return;
    const WORD entityKey = (WORD)((Msg[3] << 8) | Msg[4]);
    const int entitySlot = FindCharacterIndex(entityKey);
    BYTE* base = (BYTE*)(uintptr_t)CharactersClient;
    if (base && entitySlot >= 0 && entitySlot < 400)
        *(short*)(base + entitySlot * CHARACTER_STRIDE + EntityOffset(474)) = -1;
    GuildOpened = 0;
    g_nGuildMemberCount = -1;
    NetLog("NET: GuildMark clear entity=%u", (unsigned)entityKey);
}

// 0x60
void NetRecv_60(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: FUN_004353E0 ReceiveDeclareWarResult.
    NetLog("NET: GuildWar 0x60 DeclareResult");
    ReceiveDeclareWarResult97k(Msg, Size);
}

// 0x61
void NetRecv_61(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: FUN_00435390 ReceiveDeclareWar.
    NetLog("NET: GuildWar 0x61 Declare");
    ReceiveDeclareWar97k(Msg, Size);
}

// 0x62
void NetRecv_62(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: FUN_004354F0 ReceiveGuildBeginWar.
    NetLog("NET: GuildWar 0x62 Begin");
    ReceiveGuildBeginWar97k(Msg, Size);
}

// 0x63
void NetRecv_63(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: FUN_00435AA0 ReceiveGuildEndWar.
    NetLog("NET: GuildWar 0x63 End");
    ReceiveGuildEndWar97k(Msg, Size);
}

// 0x64
void NetRecv_64(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: ProtocolCore activa directamente el HUD de guerra y actualiza
    // sus dos puntajes de un byte.
    if (Size < 5) return;
    EnableGuildWar = 1;
    GuildWarScore[0] = Msg[3];
    GuildWarScore[1] = Msg[4];
    NetLog("NET: GuildWar 0x64 score=%d-%d",
           GuildWarScore[0], GuildWarScore[1]);
}

// 0x5B
void NetRecv_5B(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // GuildMark_AssociateEntities — el server reporta la clave de guild de cada
    // entidad del viewport. IDA: sub_435110 @ 0x00435110.
    //   [C1][size][0x5B][count][stride 4: id_hi id_lo guild_hi guild_lo]
    //
    // Por cada entidad:
    //   guildKey se busca en la tabla de GuildMark_UpsertRecord.
    //   entity+474 recibe la fila encontrada (o -1 si no existe).
    //   entity+745 queda en 0, 1 (misma guild) o 2 (guerra activa).
    if (Size < 5) return;
    BYTE count = Msg[4];
    NetLog("NET:  → 0x5B EntityGuildList count=%d", count);
    if (Size < 5 + count * 4) return;
    BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
    for (int i = 0; i < count; ++i) {
        const BYTE* e = Msg + 5 + i * 4;
        WORD entityId = (WORD)((e[0] << 8) | e[1]) & 0x7FFF;
        const int guildKey = (e[2] << 8) | e[3];
        const int entitySlot = FindCharacterIndex(entityId);
        BYTE* slot = (basePtr && entitySlot >= 0 && entitySlot < 400)
            ? basePtr + entitySlot * CHARACTER_STRIDE : nullptr;
        if (slot) {
            const int guildRow = GuildMark_FindRecordByKey(guildKey);
            // IDA sub_435110: si la clave no esta en la tabla de marcas,
            // +474 queda como estaba (el bucle sale sin escribir).
            if (guildRow >= 0)
                AsCharacter(slot)->GuildMarkIndex = (short)guildRow;
            if (!AsCharacter(slot)->Object.Live) continue;          // entidad inactiva
            AsCharacter(slot)->GuildTeam = 0;
            // Mismo guild que el heroe.  IDA no excluye al heroe: el
            // propio personaje tambien queda marcado con 1.
            if (Hero) {
                const short heroGuild = *(short*)((BYTE*)Hero + EntityOffset(474));
                if (heroGuild != -1 && AsCharacter(slot)->GuildMarkIndex == heroGuild)
                    AsCharacter(slot)->GuildTeam = 1;
            }
            if (!EnableGuildWar) continue;
            // Guerra: si la fila enemiga todavia no se resolvio, se busca
            // por nombre (el paquete de la guerra pudo llegar antes).
            if (GuildWarIndex == -1) {
                if (!GuildWarName[0]) continue;
                GuildWarIndex = GuildMark_FindRecordByName(GuildWarName);
            }
            if (GuildWarIndex >= 0 && AsCharacter(slot)->GuildMarkIndex == GuildWarIndex)
                AsCharacter(slot)->GuildTeam = 2;  // guild enemiga en la guerra activa
        }
    }
}

// 0x65
void NetRecv_65(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: ProtocolCore no deriva 0x65 a ReceiveGuildList; el
    // listado nativo es exclusivamente C2:52 → FUN_004348B0.
    // MuEmu tampoco emite 0x65 para Guild. Se conserva el caso
    // aislado para no reinterpretar un paquete ajeno, pero no puede
    // modificar ni el staging de miembros ni la tabla de marks.
    NetLog("NET:  → 0x65 sin asociación a Guild, size=%d", Size);
}

// Recv_Item.cpp — paquetes del server: items: suelo, inventario, NPC, tienda, baúl y Chaos Machine.
//
// Ver Net/Recv/NetRecv.h.


// ── ShopInsertItem (PORT FIEL de IDA sub_4CC0E0) ──────────────────────────────
// Inserta un item de tienda en el pool de la tienda (ShopItems, 120 celdas de
// 0x44 = grid 8×15), llenando su footprint Width×Height (de
// ItemAttribute[type]).  El item de tienda son 4 bytes:
// [typeLo][levelByte][durability][flags].  Key se setea solo en la celda
// primaria (el render usa Key>0 como gate); ItemConvert completa los campos
// derivados de cada celda.
// DESVIACIÓN: en el binario el pool de tienda es el overlay
// &Inventory[32].WalkSpeed; acá es un pool dedicado (ShopItems, HUD_Pass3.cpp).
void ShopInsertItem(int slot, const BYTE* Item)
{
    int type = ConvertItemType((BYTE*)Item);
    if (type == 255 || type < 0 || type >= ITEM_MAX_EX) return;
    BYTE* attrBase = (BYTE*)(uintptr_t)ItemAttribute_Base();
    if (!attrBase) return;
    BYTE* attr = attrBase + type * 0x40;
    int W = attr[32]; int H = attr[33];   // ITEM_ATTRIBUTE.Width / .Height
    if (W < 1) W = 1;
    if (H < 1) H = 1;
    for (int r = 0; r < H; ++r) {
        for (int c = 0; c < W; ++c) {
            int idx = slot + r * 8 + c;
            if (idx < 0 || idx >= 120) continue;    // bound del pool 8×15
            // El pool de tienda (ShopItems) usa el mismo convenio que el overlay del
            // original (&Inventory[idx].WalkSpeed, offset +24): el render (sub_4E38B0)
            // lee Type@+0, Level@+4, Durability@+26, Option1@+27, Key@+0x38 relativo a
            // cada celda. sub_4CC0E0 escribe con el mismo convenio.
            BYTE* cell = ShopItems + idx * 0x44;
            AsItem(cell)->Type    = (short)type;                  // Type
            AsItem(cell)->Level      = (int)Item[1];                 // Level (raw byte)
            AsItem(cell)->Durability               = Item[2];                      // Durability
            AsItem(cell)->Option1               = Item[3];                      // Option1
            AsItem(cell)->Key = (r == 0 && c == 0) ? 1u : 0u; // Key (gate render)
            // CRÍTICO: x/y = posición-origen del item en el grid (slot%8, slot/8),
            // escrito en TODAS las celdas del footprint (igual que sub_4CC0E0 ->x=a1%8
            // ->y=a1/8). El hover (Item_ClickHandler.cpp, Inventory_ClickHandler) normaliza celdas de
            // footprint al origen vía `inv_base + 34*(grid_w*y+x)`; con x/y=0 toda celda
            // normalizaría al slot 0 y el tooltip mostraría siempre el primer item.
            AsItem(cell)->x               = (BYTE)(slot % 8);             // x
            AsItem(cell)->y               = (BYTE)(slot / 8);             // y
            ItemConvert(AsItem(cell), (int)Item[1], (int)Item[3]);
        }
    }
}

BYTE* ItemMove_GetPool(BYTE* pool)
{
    return pool;
}

int ItemMove_GetGridH(BYTE* pool)
{
    if (pool == OffsetWarehouseItems) return 15;
    if (pool == OffsetTradeItems || pool == OffsetMixItems) return 4;
    return 8;
}

int ItemMove_ToGridSlot(BYTE* pool, int slot)
{
    return slot;
}

BYTE* ItemMove_GetEquipSlotPtr(int slot)
{
    static const int kEquipOffsets[12] = {
        536, 604, 672, 740, 808, 876, 944, 1012, 1080, 1148, 1216, 1284
    };

    if (slot < 0 || slot >= 12 || CharacterMachinePtr == 0) {
        return nullptr;
    }
    return (BYTE*)(uintptr_t)CharacterMachinePtr + kEquipOffsets[slot];
}

bool ItemMove_IsInventoryEquipSlot(BYTE* pool, int slot)
{
    return pool == OffsetInventoryItems && slot >= 0 && slot < 12;
}

void ItemMove_RestoreSlot(BYTE* pool, int slot, const BYTE* item68)
{
    if (!item68) return;

    if (ItemMove_IsInventoryEquipSlot(pool, slot)) {
        BYTE* dst = ItemMove_GetEquipSlotPtr(slot);
        if (dst) {
            memcpy(dst, item68, sizeof(ITEM));
        }
        return;
    }

    int slotIndex = (pool == OffsetInventoryItems) ? slot : ItemMove_ToGridSlot(pool, slot);
    int slotMax = (pool == OffsetInventoryItems) ? 76 : (8 * ItemMove_GetGridH(pool));
    if (slotIndex >= 0 && slotIndex < slotMax) {
        int first = (pool == OffsetInventoryItems) ? 0 : 1;
        // item68 es el ITEM struct de 68 bytes copiado del slot al hacer pickup,
        // NO formato wire. InsertInventoryItem espera 4-5 bytes wire
        // [typeLo][optByte][dur][hi][ext]: pasarle el struct crudo reinterpretaría
        // Type-high/Level-int/etc como opciones. Se reconstruye el wire desde los
        // offsets conocidos de la struct (Type@0, Level@4, Durability@26,
        // Unkown@60=byteHi, byColorState@61=ext).
        BYTE wire[ITEM_INFO_SIZE];
        ItemWire_FromItem(item68, wire);
        InsertInventoryItem(pool, 8, ItemMove_GetGridH(pool), slotIndex, wire, first);
    }
}

void ItemMove_ApplyServerSlot(BYTE* pool, int slot, const BYTE* itemWire12, const BYTE* item68)
{
    if (!itemWire12 || !item68) return;

    if (ItemMove_IsInventoryEquipSlot(pool, slot)) {
        BYTE* dst = ItemMove_GetEquipSlotPtr(slot);
        if (dst) {
            memcpy(dst, item68, sizeof(ITEM));
            memcpy(dst, itemWire12, 12);
        }
        return;
    }

    int slotIndex = (pool == OffsetInventoryItems) ? slot : ItemMove_ToGridSlot(pool, slot);
    int slotMax = (pool == OffsetInventoryItems) ? 76 : (8 * ItemMove_GetGridH(pool));
    if (slotIndex >= 0 && slotIndex < slotMax) {
        BYTE item12[12];
        memcpy(item12, item68, 12);
        memcpy(item12, itemWire12, 12);
        int first = (pool == OffsetInventoryItems) ? 0 : 1;
        InsertInventoryItem(pool, 8, ItemMove_GetGridH(pool), slotIndex, item12, first);
    }
}

BYTE* ItemMove_GetActiveSecondaryPool()
{
    if (TradeOpened) return OffsetTradeItems;
    if (WarehouseOpened) return OffsetWarehouseItems;
    if (ChaosMixOpened) return OffsetMixItems;
    return OffsetTradeItems;
}

void ItemMove_ClearPoolPreview(BYTE* pool, int slots)
{
    if (!pool) return;
    // IDA sub_4E6550: ocupada = gris (1), vacía = blanco (0).
    // El ack puede llegar entre pasos SIM; publicar ya el estado normal evita
    // un draw desacoplado con todas las casillas ocupadas en blanco.
    ITEM* items = AsItem(pool);
    for (int i = 0; i < slots; ++i) {
        items[i].Color = items[i].Type != -1 ? 1 : 0;
    }
}

void ItemMove_UpdateInventoryDurability(int slot, BYTE durability)
{
    if (slot < 12 || slot >= 76) {
        return;
    }

    ITEM* inv = (ITEM*)OffsetInventoryItems;
    ITEM* cell = &inv[slot - 12];
    if (cell->Type == -1) {
        return;
    }

    int originX = cell->x;
    int originY = cell->y;
    if (originX < 0 || originX >= 8 || originY < 0 || originY >= 8) {
        return;
    }

    ITEM* origin = &inv[originY * 8 + originX];
    if (origin->Type == -1) {
        return;
    }

    ITEM_ATTRIBUTE* attr = (ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase;
    int width = 1;
    int height = 1;
    if (attr && origin->Type >= 0 && origin->Type <= 0xFFF) {
        width = attr[origin->Type].Width;
        height = attr[origin->Type].Height;
        if (width <= 0 || width > 8) width = 1;
        if (height <= 0 || height > 8) height = 1;
    }

    for (int dy = 0; dy < height; ++dy) {
        for (int dx = 0; dx < width; ++dx) {
            int x = originX + dx;
            int y = originY + dy;
            if (x < 0 || x >= 8 || y < 0 || y >= 8) continue;
            ITEM* it = &inv[y * 8 + x];
            if (it->Type == -1) continue;
            it->Durability = durability;
        }
    }
}

extern int g_ItemMoveTargetDurBefore;

bool ItemMove_LooksLikeStackMerge(BYTE* targetPool, int targetSlot, const BYTE* sourceItem68)
{
    if (!targetPool || !sourceItem68) {
        return false;
    }

    if (targetPool != OffsetInventoryItems || targetSlot < 12 || targetSlot >= 76) {
        return false;
    }

    ITEM* inv = (ITEM*)OffsetInventoryItems;
    ITEM* target = &inv[targetSlot - 12];
    short sourceType = *(short*)sourceItem68;
    if (sourceType < 0 || target->Type < 0) {
        return false;
    }

    if (target->Type != sourceType) {
        return false;
    }

    ITEM_ATTRIBUTE* attr = (ITEM_ATTRIBUTE*)(uintptr_t)ItemAttributeBase;
    if (!attr || sourceType < 0 || sourceType >= ITEM_MAX_EX) {
        return false;
    }

    if (attr[sourceType].Width != 1 || attr[sourceType].Height != 1) {
        return false;
    }

    BYTE sourceOpt = sourceItem68[4];
    BYTE targetOpt = (BYTE)target->Level;
    if (sourceOpt != targetOpt) {
        return false;
    }

    if (target->Durability <= 0 || target->Durability >= 255) {
        return false;
    }

    return true;
}

void ItemMove_ClearPickedState()
{
    ItemPickedFlag = 0;
    ItemMoveInFlightFlag = 0;
    EnableUse = 0;
    SourceInvSlot = 0xFFFFFFFFu;
    TargetInvSlot = 0xFFFFFFFFu;
    ItemRenderMode = 0;
    InventoryBasePtr = 0;
    CheckInventoryPtr = 0;
    MouseLButtonPush = 0;
    AutoDropTriggerFlag = 0;
    g_ItemMoveSourcePool = 0;
    g_ItemMoveTargetPool = 0;

    memset(PickedItemData, 0, sizeof(PickedItemData));
    *(short*)PickedItemData = (short)0xFFFF;
    pPickedItem = -1;
    Level = 0;
    byte_7E9136B = 0;

    // (Aca se borraban registros enteros de LegacyInvGridKey/5b68/9880/7bc0 y
    //  TradeItemKeyBase, que eran copias sueltas sin lectores.  Ahora son alias de
    //  campo de los pools reales y ese memset los pisaria corrido 0x38.)

    ItemMove_ClearPoolPreview(OffsetInventoryItems, 64);
    ItemMove_ClearPoolPreview(OffsetTradeItems, 32);
    ItemMove_ClearPoolPreview(OffsetMixItems, 32);
    ItemMove_ClearPoolPreview(OffsetWarehouseItems, 120);
}

bool s_bPacketAfterEquipmentItem = false;   // g_bPacketAfter_EquipmentItem

BYTE s_byPacketAfterEquipmentItem[4];        // g_byPacketAfter_EquipmentItem

// 0x24
void NetRecv_24(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Server response to PMSG_ITEM_MOVE_RECV (client
    // manda 0x24 para pedir un movimiento; el server responde con el mismo
    // opcode confirming or denying).
    //
    // Per server ItemManager.h:100 PMSG_ITEM_MOVE_SEND:
    //   PBMSG_HEAD header;   // C3:24 (3 bytes)
    //   BYTE result;         // 0xFF = denied, else success (= target slot)
    //   BYTE slot;           // target slot
    //   BYTE ItemInfo[4];    // wire-format item bytes
    //
    // After our C3 unwrap, Msg layout: [hdr=C1][size][24][result]
    //   [slot][ItemInfo×4]. So:
    //   Msg[3] = result
    //   Msg[4] = slot
    //   Msg[5..8] = ItemInfo
    NetLog("NET:  → 0x24 ItemMoveSend result=%02X slot=%d size=%d",
           Msg[3], Msg[4], Size);
    BYTE* sourcePool = ItemMove_GetPool(g_ItemMoveSourcePool);
    BYTE* targetPool = ItemMove_GetPool(g_ItemMoveTargetPool);
    if (!sourcePool) sourcePool = OffsetInventoryItems;
    if (!targetPool) targetPool = OffsetInventoryItems;
    if (Msg[3] == 0xFF) {
        bool stackMergeAck = ItemMove_LooksLikeStackMerge(targetPool, (int)Msg[4], (BYTE*)PickedItemData);
        // Server denied. Restore picked item to source slot OR
        // sólo limpia el flag de "cargando" (el slot de origen todavía tiene
        // el item — lo limpiamos localmente al levantarlo, pero el server
        // no lo movió). Lo reinsertamos en el origen.
        if (!stackMergeAck) {
            ItemMove_RestoreSlot(sourcePool, (int)SourceInvSlot, (BYTE*)PickedItemData);
        } else if (g_ItemMoveTargetDurBefore >= 0) {
            // Merge parcial o destino lleno: lo que no entró vuelve al origen.
            // El server no avisa el origen si le queda algo (InventoryAddItemStack).
            const ITEM* target = (const ITEM*)OffsetInventoryItems + ((int)Msg[4] - 12);
            const int added = (int)target->Durability - g_ItemMoveTargetDurBefore;
            const int left = (int)((ITEM*)PickedItemData)->Durability - (added > 0 ? added : 0);
            if (left > 0) {
                BYTE item[sizeof(ITEM)];
                memcpy(item, PickedItemData, sizeof(ITEM));
                ((ITEM*)item)->Durability = (BYTE)left;
                ItemMove_RestoreSlot(sourcePool, (int)SourceInvSlot, item);
            }
        }
        ItemMove_ClearPickedState();
        PlayBuffer(29, 0, 0);
    } else {
        if (Size >= 5 + ITEM_INFO_SIZE) {
            // Server confirmed the move. Msg[4] = target slot,
            // Msg[5..8] = ItemInfo (4 bytes, ItemByteConvert).
            //
            // El item se construye SOLO desde los 4 bytes wire del server
            // (autoritativo), igual que el snapshot F3/10 y el buy 0x32: el ITEM struct
            // agarrado (PickedItemData) NO está en formato wire y sus bytes 4-11
            // (Durability/Option1/x/y/Key…) se reinterpretarían como opciones/serial.
            // InsertInventoryItem lee hasta Item[4]; dejamos ext=0.
            BYTE targetSlot = Msg[4];
            BYTE itembytes[ITEM_INFO_SIZE];
            memcpy(itembytes, &Msg[5], ITEM_INFO_SIZE);
            {
                int t = ConvertItemType(itembytes);
                NetLog("NET:    0x24 place slot=%d wire=[%02X %02X %02X %02X] type=%d",
                       (int)targetSlot, itembytes[0], itembytes[1],
                       itembytes[2], itembytes[3], t);
            }

            if (ItemMove_IsInventoryEquipSlot(targetPool, (int)targetSlot)) {
                // Equip slot: InsertInventoryItem rutea a WriteEquipmentSlot
                // internamente cuando slotIdx < 12 y pool = main inv.
                InsertInventoryItem(OffsetInventoryItems, 8, 8,
                             (int)targetSlot, itembytes, 1);
            } else {
                int slotIndex = (targetPool == OffsetInventoryItems) ? (int)targetSlot : ItemMove_ToGridSlot(targetPool, (int)targetSlot);
                int slotMax = (targetPool == OffsetInventoryItems) ? 76 : (8 * ItemMove_GetGridH(targetPool));
                if (slotIndex >= 0 && slotIndex < slotMax) {
                    int first = (targetPool == OffsetInventoryItems) ? 0 : 1;
                    InsertInventoryItem(targetPool, 8, ItemMove_GetGridH(targetPool), slotIndex, itembytes, first);
                }
            }
        }
        // Algunas ramas del server confirman el movimiento con un paquete más corto
        // pero igual esperan que el cliente suelte el estado de arrastre.
        ItemMove_ClearPickedState();
        PlayBuffer(29, 0, 0);
    }
    // IDA ReceiveEquipmentItem L110-114: reaplicar el 0x3D postergado.
    if (s_bPacketAfterEquipmentItem) {
        ReceiveTradeExit97k(s_byPacketAfterEquipmentItem, 4);
        s_bPacketAfterEquipmentItem = false;
    }
    SeedQuickPotionTypesFromInventory();
}

// 0x30
void NetRecv_30(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ── ReceiveTalk (IDA 0x4301B0, server→client) ────────────────
    // El server ordena abrir la ventana de un
    // NPC al hablarle. Msg[3] = tipo:
    //   2 = Warehouse (baúl)   3 = Chaos Machine (mezcla)
    //   4/6 = Event window     5 = Server division
    //   default = Shop (comprar/vender)
    // El anti-tamper hash-table que en IDA envuelve el set de
    // ShopOpened se omite per policy — el efecto neto es ShopOpened=1.
    // La rama cliente→server (bEncrypted=0) del IDA es el SEND de la
    // request de "hablar"; nosotros no la usamos (mandamos directo).
    NetLog("NET:  → 0x30 ReceiveTalk type=%d size=%d", Msg[3], Size);
    InventoryOpened = 1;
    switch (Msg[3]) {
        case 2:  // Warehouse
            // (Sin exclusion mutua de paneles: no esta en IDA y el click al NPC ya
            //  exige ShopOpened == 0 y WarehouseOpened == 0.)
            WarehouseOpened = 1;
            StoragePinOkFlag = 0;     // 0x00559F5F
            PinInputModeState = 0;     // 0x07EAA14C
            break;
        case 3:  // Chaos Machine (mix)
            gChaosMixRates.Reset();
            ChaosBoxCloseAck();   // mecanismo de cierre de MuEmu (catalogo A)
            ChaosMixOpened = 1;
            MixState = 0;     // MixState = 0
            for (int i = 0; i < 4; i++)
                ChaosMixInfo[i] = Msg[4 + i];
            SetErrorMessage(143);
            break;
        case 4:  // Event window (type 0)
            EventType = 0;
            CloseInventoryRelatedWindows();
            EventWindowOpened = 1;
            InventoryOpened = 1;
            break;
        case 5:  // Server division
            CloseInventoryRelatedWindows();
            InventoryOpened = 0;
            g_bServerDivisionEnable = 1;
            g_bServerDivisionAccept = 0;
            break;
        case 6:  // Event window (type 1)
            EventType = 1;
            CloseInventoryRelatedWindows();
            EventWindowOpened = 1;
            InventoryOpened = 1;
            break;
        default:  // Shop (buy/sell)
            ShopOpened = 1;
            *((BYTE*)&ServerContextId + 2) = 0;   // BYTE2(0x07EAA150)=0
            break;
    }
    CharacterOpened = 0;
    GuildOpened     = 0;
    PartyOpened     = 0;
    PlayBuffer(25, 0, 0);
    PlayBuffer(28, 0, 0);
    // IDA termina con SetCursorPos(260*MouseX/640 escalado, MouseY).
    // Omitido a propósito: el DLL lo anula ("Fix move cursor NPC",
    // Patchs.cpp: NOP en 0x00430B9F y 0x00430BBD).
}

// 0x31
void NetRecv_31(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Listas de inventario de NPC.  MuEmu usa PWMSG_HEAD para
    // ChaosBox::GCChaosBoxSend, por lo que el layout demostrado es:
    //   [C2][sizeHi][sizeLo][31][type=3][count]
    //   count x [slot][ItemInfo(4)]
    // No comparte el framing C1 ni el stride 13 del snapshot de
    // warehouse.  IDA ReceiveTradeInventory (0x427560) primero
    // limpia exclusivamente OffsetMixItems y luego inserta cada
    // registro en su slot 8x4.
    if (Msg[0] == 0xC2 && Size >= 6 && Msg[4] == 3) {
        const BYTE count = Msg[5];
        // MuEmu sends this authoritative empty snapshot before its
        // 0x86 result=0 after a failed mix.  IDA ReceiveTradeInventory
        // renders the failure through this Chaos refresh (text 594,
        // sounds 67/48).  The server also uses type=3 for the initial
        // open snapshot, so preserve that case by requiring a mix
        // request already in flight.
        const bool mixFailedSnapshot = (MixState == 1);

        for (int i = 0; i < 32; ++i) {
            BYTE* cell = OffsetMixItems + i * 0x44;
            *(short*)cell = (short)0xFFFF;
            *(DWORD*)(cell + 0x38) = 0;
        }

        const int recordSize = 1 + ITEM_INFO_SIZE;   // slot + item (0.97.20)
        const BYTE* record = Msg + 6;
        for (int i = 0; i < count && (6 + i * recordSize + recordSize) <= Size;
             ++i, record += recordSize) {
            const BYTE slot = record[0];
            if (slot >= 32) {
                continue;
            }

            BYTE itemInfo[ITEM_INFO_SIZE];
            memcpy(itemInfo, record + 1, ITEM_INFO_SIZE);
            InsertInventoryItem(OffsetMixItems, 8, 4, (int)slot,
                         itemInfo, 1);
        }

        if (mixFailedSnapshot) {
            MixState = 2;
            UIChatLogWindow_AddText("", GlobalText[594], 2);
            PlayBuffer(67, 0, 0);
            PlayBuffer(48, 0, 0);
        }

        return;
    }

    // El resto de las ramas se conserva tal cual: el formato C1
    // histórico usa offsets distintos de las listas C2 de shop.
    if (Size < 5) return;
    sub = Msg[3];
    BYTE count = Msg[4];
    int cursor = 5;
    NetLog("NET:  -> 0x31 InventoryList sub=%d count=%d size=%d hdr=%02X", sub, count, Size, hdr);
    // Restos del dump crudo del 0x31: el loop de abajo quedó vacío y no hace nada.
    {
        // Dump en chunks de 32 bytes: NetLog trunca a 256 y devuelve
        // -1 → salía vacío. DbgLogPublic no trunca.
        for (int off = 0; off < Size && off < 128; off += 32) {
        }
    }

    // Rama SHOP/BAÚL con los offsets C2 reales (IDA ReceiveTradeInventory
    // 0x427560): type=Msg[4], count=Msg[5], records desde Msg[6] stride 5 =
    // [slot(1)][info(4)].  El handler de abajo asume layout C1 (Msg[3]/Msg[4],
    // stride 13).
    {
        BYTE listType  = Msg[4];
        BYTE listCount = Msg[5];
        // El server manda la lista del BAÚL con el MISMO opcode 0x31, el MISMO type=0
        // y el mismo formato C2 que la tienda (Warehouse.cpp:276 vs Shop.cpp:251; sólo
        // el ChaosBox usa type=3). Son indistinguibles por formato, así que el destino
        // se decide por QUÉ VENTANA está abierta — como hacía el original.
        // El 0x30 (que setea Warehouse/ShopOpened) siempre llega ANTES
        // que el 0x31, así que el flag ya está puesto acá.
        bool isWarehouseList = (Msg[0] == 0xC2) && (listType != 3) && WarehouseOpened;
        bool isShopList      = (Msg[0] == 0xC2) && (listType != 3) && !WarehouseOpened;

        if (isWarehouseList) {
            // Baúl: grid 8×15 (120 slots) en OffsetWarehouseItems.
            for (int i = 0; i < 120; ++i) {
                BYTE* c = OffsetWarehouseItems + i * 0x44;
                *(short*)c = (short)0xFFFF;
                *(DWORD*)(c + 0x38) = 0;
            }
            const BYTE* rec = Msg + 6;
            int placed = 0;
            const int recordSize = 1 + ITEM_INFO_SIZE;   // slot + item (0.97.20)
            for (int i = 0; i < listCount && (6 + i * recordSize + recordSize) <= Size; ++i, rec += recordSize) {
                BYTE itembytes[ITEM_INFO_SIZE];
                memcpy(itembytes, rec + 1, ITEM_INFO_SIZE);
                InsertInventoryItem(OffsetWarehouseItems, 8, 15, (int)rec[0], itembytes, 1);
                placed++;
            }
            NetLog("NET:    0x31 WAREHOUSE populated %d/%d items", placed, listCount);
            return;
        }

        if (isShopList) {
            // Limpiar pool de tienda: overlay en &Inventory[i].WalkSpeed
            // (offset +24). Type@+0=0xFFFF (vacío), Key@+0x38=0.
            for (int i = 0; i < 120; ++i) {
                BYTE* c = ShopItems + i * 0x44;
                *(short*)c = (short)0xFFFF;
                *(DWORD*)(c + 0x38) = 0;
            }
            const BYTE* rec = Msg + 6;
            int placed = 0;
            const int recordSize = 1 + ITEM_INFO_SIZE;   // slot + item (0.97.20)
            for (int i = 0; i < listCount && (6 + i * recordSize + recordSize) <= Size; ++i, rec += recordSize) {
                ShopInsertItem(rec[0], rec + 1);
                placed++;
            }
            NetLog("NET:    0x31 SHOP populated %d/%d items", placed, listCount);
            return;
        }
    }

    auto ClearItemPool = [](BYTE* pool, int slots) {
        for (int i = 0; i < slots; ++i) {
            BYTE* cell = pool + i * 0x44;
            *(short*)cell = (short)0xFFFF;
            memset(cell + 4, 0, 0x40);
        }
    };

    if (sub == 3 || sub == 5) {
        ClearItemPool(OffsetMixItems, 32);
        if (sub == 3 || sub == 5) {
            MixState = 0;
        }
        for (int i = 0; i < count && cursor + 13 <= Size; ++i) {
            BYTE slot = Msg[cursor];
            if (slot < 32) {
                InsertInventoryItem(OffsetMixItems, 8, 4, (int)slot, (BYTE*)Msg + cursor + 1, 1);
            }
            cursor += 13;
        }
        return;
    }

    if (WarehouseOpened != 0) {
        ClearItemPool(OffsetWarehouseItems, 120);
        for (int i = 0; i < count && cursor + 13 <= Size; ++i) {
            BYTE slot = Msg[cursor];
            if (slot < 120) {
                InsertInventoryItem(OffsetWarehouseItems, 8, 15, (int)slot, (BYTE*)Msg + cursor + 1, 1);
            }
            cursor += 13;
        }
    }
}

// 0x32
void NetRecv_32(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Buy-response del shop
    // (PMSG_ITEM_BUY_SEND, ItemManager.cpp CGItemBuyRecv):
    //   [C1][08][32][result][i0][i1][i2][i3]  (Size=8)
    //   result = slot ABSOLUTO del inventario (>=12 = grid
    //            principal en result-12) donde cayó el item,
    //            o 0xFF si la compra falló (sin zen / sin espacio).
    //   i0..i3 = 4-byte ItemInfo (ItemByteConvert): index, level/
    //            opts, durability, hi/exc.
    // Usa InsertInventoryItem, el mismo path fiel que el snapshot F3/10
    // (stride 5 = slot + 4 bytes).
    // IDA ProtocolCore L826: InsertInventoryItem(&Inv, 8, 8, byte[3],
    // body+2, 0).
    BYTE result = Msg[3];
    NetLog("NET:  → 0x32 BuyResult slot=%d size=%d", result, Size);
    if (result == 0xFF) {
        // compra rechazada — el server ya avisó (GCNoticeSend);
        // no hay item que insertar.
        ItemMove_ClearPickedState();
    } else if (Size >= 4 + ITEM_INFO_SIZE) {
        BYTE itembytes[ITEM_INFO_SIZE];
        memcpy(itembytes, (BYTE*)Msg + 4, ITEM_INFO_SIZE);
        InsertInventoryItem(OffsetInventoryItems, 8, 8,
                     (int)result, itembytes, 1);
        ItemMove_ClearPickedState();
        PlayBuffer(29, 0, 0);
    }
    SeedQuickPotionTypesFromInventory();
    // IDA `case 0x32` (ProtocolCore L832) resetea `dword_5826D18`, el
    // cooldown de COMPRA, y lo hace INCONDICIONALMENTE — incluso con
    // result == 0xFF (compra rechazada).  Ese reset faltaba: mientras
    // los dos cooldowns compartian byte funcionaba de casualidad, y
    // al separarlos (0x05826D18 vs 0x05826D1C) el de compra quedo sin
    // quien lo bajara → sólo se podía comprar UNA vez por sesión.
    BuyCost = 0;
    // El reset de EnableUse (EnableUse) en este case es un add-on
    // del port —IDA no lo hace acá—, pero hoy es lo que evita que
    // equipar/usar se trabe.  Se conserva hasta portar sus writers
    // reales (InitGame / ReceiveLife / ReceiveDurability).
    EnableUse = 0;
}

// 0x33
void NetRecv_33(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Slot de trade aceptado por el server. Limpia el
    // item flag (server confirmed the swap completed).
    // Per IDA ProtocolCore L834-845.
    NetLog("NET:  → 0x33 TradeAck sub=%d", Msg[3]);
    BYTE flag = Msg[3];
    if (flag != 0) {
        if (flag == 0xFF || flag == 0xFE) {
            ItemMove_ClearPickedState();
            EnableUse = 0;
            UIChatLogWindow_AddText(nullptr, GlobalText[733], 2);
        } else {
            ItemMove_ClearPickedState();
            EnableUse = 0;
            if (Size >= 8 && CharacterMachinePtr != 0) {
                *(DWORD*)((BYTE*)CharacterMachinePtr + 1352) = *(DWORD*)(Msg + 4);
            }
            PlayBuffer(29, 0, 0);
        }
    } else {
        // result == 0: el server RECHAZO la venta (no esta abierta la
        // interfaz de shop, el slot no tiene item, o el item no es vendible
        // segun ItemMove.txt). Aca se llamaba `ItemMove_ClearPickedState()`,
        // que DESCARTA el item agarrado: como el pickup ya habia limpiado su
        // celda, el item desaparecia de pantalla aunque el server nunca lo
        // borro — reaparecia al reentrar (llega el F3/10) y mientras tanto su
        // celda quedaba en un estado inconsistente.
        //
        // IDA ProtocolCore L834 gatea TODO el case con `if (byte[3] != 0)`,
        // o sea con result 0 no toca nada y el item sigue agarrado.
        //
        // Desviacion consciente: en vez de dejarlo pegado al cursor lo
        // devolvemos a su slot de origen. El efecto observable es el mismo
        // (no se pierde) y ademas libera `EquipmentItem` (ItemMoveInFlightFlag,
        // el mismo global de IDA 0x07EAA165), que si queda seteado
        // bloquea los drops siguientes.
        RestorePickedItemToSource();
        EnableUse = 0;
    }
}

// 0x34
void NetRecv_34(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    NetLog("NET:  -> 0x34 Repair size=%d", Size);
    // IDA ProtocolCore case 0x34: `*((_DWORD *)ReceiveBuffer + 1)`.
    // PMSG_ITEM_REPAIR_SEND es PBMSG_HEAD (3 bytes) + DWORD money
    // alineado a 4, o sea el zen esta en +4.  Leerlo en +3 metia el
    // byte de padding y el zen quedaba en basura (ej. -835).
    if (Size >= 8 && CharacterMachinePtr != 0) {
        DWORD gold = *(DWORD*)(Msg + 4);
        if (gold != 0) {
            *(DWORD*)((BYTE*)CharacterMachinePtr + 1352) = gold;
            CalculateAll(static_cast<BYTE*>(CharacterMachinePtr), 0, 0);   // sub_47E3C0
            PlayBuffer(37, 0, 0);
        }
    }
    EnableUse = 0;
}

// 0x81
void NetRecv_81(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    NetLog("NET:  -> 0x81 StorageGold size=%d", Size);
    if (Size >= 12 && CharacterMachinePtr != 0) {
        BYTE result = Msg[3];
        if (result != 0) {
            DWORD storageGold = *(DWORD*)(Msg + 4);
            DWORD gold = *(DWORD*)(Msg + 8);
            BYTE* charMachine = (BYTE*)(uintptr_t)CharacterMachinePtr;
            *(DWORD*)(charMachine + 1356) = storageGold;
            *(DWORD*)(charMachine + 1352) = gold;
        }
    }
}

// 0x82
void NetRecv_82(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    NetLog("NET:  -> 0x82 StorageExit");
    WarehouseOpened = 0;
    StoragePinOkFlag = 0;
    PinInputModeState = 0;
}

// 0x83
void NetRecv_83(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    NetLog("NET:  -> 0x83 StorageStatus size=%d", Size);
    if (Size >= 4) {
        BYTE status = Msg[3];
        switch (status) {
        case 0:
            StoragePinOkFlag = 0;
            ShopItemSelectionC = 0;
            break;
        case 1:
            StoragePinOkFlag = 1;
            ShopItemSelectionC = 0;
            break;
        case 10: SetErrorMessage(134); break;   // PIN incorrecto
        case 11: SetErrorMessage(135); break;   // ya tenia candado
        case 13: SetErrorMessage(138); break;   // codigo personal invalido
        case 12:
            // IDA ReceiveStorageStatus (0x434450): PIN aceptado.  Si
            // habia una accion esperando el PIN (la arma el drop o el
            // retiro de zen), se completa ahora.
            if (StoragePinOkFlag && !ShopItemSelectionC) {
                if ((int)ShopContextA == -1) {
                    Send_ActionRequest((unsigned char)ShopContextB, (int)ShopContextC);
                } else {
                    ItemMoveInFlightFlag = 1;   // EquipmentItem
                    g_ItemMoveSourcePool = &OffsetWarehouseItems[0];
                    g_ItemMoveTargetPool = &OffsetInventoryItems[0];
                    SendRequestEquipmentItem((int)ShopContextA, (int)ShopContextB,
                        (ITEM*)PickedItemData, (int)ShopContextC, (int)EquipTargetSlot);
                }
            }
            StoragePinOkFlag = 1;
            ShopItemSelectionC = 1;
            break;
        default:
            break;
        }
    }
}

// 0x86
void NetRecv_86(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA 004366C0 ReceiveMix. MuEmu envía C1:08:86:<result>:ItemInfo[4].
    // La aceptación, consumo y resultado ya fueron decididos por el
    // servidor; el cliente sólo refleja su respuesta autoritativa.
    if (Size < 4) return;
    const BYTE result = Msg[3];
    switch (result) {
    case 1:
        MixState = 2;
        for (int slot = 0; slot < 32; ++slot) {
            BYTE* item = OffsetMixItems + slot * 0x44;
            *(short*)item = (short)0xFFFF;
            *(DWORD*)(item + 0x38) = 0;
        }
        if (Size >= 4 + ITEM_INFO_SIZE)
            InsertInventoryItem(OffsetMixItems, 8, 4, 0, Msg + 4, 1);
        UIChatLogWindow_AddText("", GlobalText[595], 1);
        PlayBuffer(67, 0, 0);
        PlayBuffer(49, 0, 0);
        break;
    case 2:
    case 0x0B:
        MixState = 0;
        UIChatLogWindow_AddText("", GlobalText[596], 2);
        break;
    case 4:
        CreateOkMessageBox(GlobalText[649]);
        MixState = 2;
        break;
    case 9:
        CreateOkMessageBox(GlobalText[689]);
        MixState = 2;
        break;
    default:
        MixState = 2;
        break;
    }
}

// ChaosBox.h del server: respuesta C1:88 con rate/money alineados a DWORD.
void NetRecv_88(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    if (Size < (int)sizeof(Proto::PMSG_CHAOS_MIX_RATE_SEND)) return;
    Proto::PMSG_CHAOS_MIX_RATE_SEND packet;
    memcpy(&packet, Msg, sizeof(packet));
    gChaosMixRates.Receive(packet);
}

// 0x87
void NetRecv_87(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    gChaosMixRates.Reset();
    // IDA 004367D0 ReceiveMixExit: este ACK es el punto en que el
    // cliente descarta sus vistas; MuEmu ya ejecutó ChaosBoxInit y
    // gObjInventoryCommit antes de responderlo.
    ChaosBoxCloseAck();
    InventoryOpened = 0;
    CloseInventoryRelatedWindows();
    ItemPickedFlag = 0;
    // The category selector is client-local (unlike the original
    // box lifecycle), so dismiss it if a close ACK races it.
    if (InGameUiState == 143) {
        SetErrorMessage(0);
    }
}

// 0x23
void NetRecv_23(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveDropItem @ 0x0042F690 (port FIEL).
    // Server response after hero drops/moves an item.
    //   Msg[3] == 0  → drop FAILED → reset inventory drag UI
    //   Msg[3] != 0  → drop OK
    //     If Msg[4] >= 12 → equipment slot update (UI_Main path)
    //     Else            → inventory slot drop (CharacterMachine update)
    //   En los dos casos de éxito: limpia ItemPickedFlag (arrastre activo)
    //   and reset SendDropItem = -1
    if (Size < 4) return;
    BYTE result = Msg[3];
    NetLog("NET:  → 0x23 DropItem result=%d slot=%d", result, Size >= 5 ? Msg[4] : -1);
    // El item se sacó del slot de origen al hacer pickup (UI_Main limpia el
    // footprint). Por eso:
    //  - result==0 (drop rechazado por el server): hay que RESTAURAR el item a
    //    su slot de origen o desaparece de la vista (el server no lo removió).
    //  - result!=0 (drop OK): el server removió el item; sólo hay que soltar el
    //    cursor (el slot ya está vacío desde el pickup).
    if (result == 0) {
        ItemMove_RestoreSlot(OffsetInventoryItems, (int)SourceInvSlot,
                             (BYTE*)PickedItemData);
    } else {
        PlayBuffer(29, 0, 0);
    }
    ItemMove_ClearPickedState();
    ItemPickedFlag = 0;
    LegacySelectedOperate = -1;  // SendDropItem = -1
}

// 0x22
void NetRecv_22(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveGetItem @ 0x0042F360 (port FIEL).
    // Respuesta del server cuando el héroe levanta un item del piso vía el envío 0x22.
    //   Msg[3] == 0xFF → pickup failed (no inventory space, etc.)
    //   Msg[3] == 0xFE → levanta zen; el monto es el DWORD BE en Msg[4..7]
    //                    stored at CharacterMachine + 0x548
    //   si no          → item en el slot Msg[3], datos en Msg[4..]
    if (Size < 4) return;
    BYTE slot = Msg[3];
    NetLog("NET:  → 0x22 GetItem slot=0x%02x", slot);
    // IDA arma un puntero `Item` en cada rama y DESPUÉS decide el
    // sonido una sola vez con ConvertItemType(Item) — ver el bloque
    // compartido al final del case.
    const BYTE* Item = nullptr;
    if (slot == 0xFF) {
        // Pickup failed
    } else if (slot == 0xFE) {
        if (Size >= 8 && CharacterMachinePtr != 0) {
            DWORD gold = ((DWORD)Msg[4] << 24) | ((DWORD)Msg[5] << 16)
                       | ((DWORD)Msg[6] << 8)  |  (DWORD)Msg[7];
            BYTE* charMachine = (BYTE*)(uintptr_t)CharacterMachinePtr;
            const int before = *(int*)(charMachine + 0x548);
            *(DWORD*)(charMachine + 0x548) = gold;
            // DESVIACION (DLL CProtocol::CGItemGetRecv): aviso en el chat con
            // el zen levantado ("<monto> Zen <918>").
            const int got = (before != -1) ? (int)gold - before : 0;
            if (got > 0) {
                char money[32], line[128];
                ConvertGold64(got, money);
                Platform::TextFormat(line, "%s %s %s", money, GlobalText[224], GlobalText[918]);
                UIChatLogWindow_AddText("", line, 1);
            }
        }
        // IDA ReceiveGetItem L38-40: en la rama del zen `Item` queda
        // apuntando a CharacterMachine, no a los bytes del paquete.
        // Es una rareza del binario, pero es lo que hace: el
        // ConvertItemType de abajo termina leyendo los primeros bytes
        // de la struct del personaje, casi nunca da un tipo de joya y
        // por eso el zen suena con pGetItem.wav (29).
        Item = (const BYTE*)(uintptr_t)CharacterMachinePtr;
    } else {
        // PMSG_ITEM_GET_SEND es [C3][08][22][result][i0..i3] = Size 8
        // (ItemInfo son 4 bytes, MAX_ITEM_INFO): no exigir el formato de 12
        // bytes (`Size >= 16`). InsertInventoryItem lee hasta Item[4]; dejamos ext=0.
        if (Size >= 4 + ITEM_INFO_SIZE && slot < 76) {
            BYTE itembytes[ITEM_INFO_SIZE];
            memcpy(itembytes, (BYTE*)Msg + 4, ITEM_INFO_SIZE);
            InsertInventoryItem(OffsetInventoryItems, 8, 8, (int)slot, itembytes, 1);
        }
        if (Size >= 4 + ITEM_INFO_SIZE) {
            Item = (const BYTE*)Msg + 4;
            // DESVIACION (DLL CProtocol::CGItemGetRecv): aviso en el chat con
            // el item levantado ("<nombre> <918>"), con el mismo nombre que
            // muestra el tooltip.  Vale también para 0xFD (se apiló).
            ITEM tmp;
            memset(&tmp, 0, sizeof(tmp));
            tmp.Type       = (short)ItemWire_GetType(Item);
            tmp.Level      = Item[1];
            tmp.Durability = Item[2];
            tmp.Option1    = (BYTE)(Item[3] & 0x3F);
            char name[100], line[160];
            Item_FormatName(&tmp, name);
            if (name[0]) {
                Platform::TextFormat(line, "%s %s", name, GlobalText[918]);
                UIChatLogWindow_AddText("", line, 1);
            }
        }
    }

    // Sonido de pickup — IDA L61-71, compartido por las dos ramas:
    //   ConvertItemType(Item) in {461,462,464,399,470} → 49 (eGem.wav)
    //   resto                                          → 29 (pGetItem.wav)
    if (slot != 0xFF && Item != nullptr) {
        // ConvertItemType (0x0047B110): Item[0] + (Item[3] & 0x80) * 2.  Con
        // la rama del zen Item apunta a CharacterMachine: sólo los 4 primeros
        // bytes tienen sentido, como en el binario.
        // 0.97.20: índice completo del item de 7 bytes y, para un agregado,
        // el comportamiento (una joya custom suena como joya).
        int type = ItemBehaviorType(ItemWire_GetType(Item));
        bool jewel = (type == 461 || type == 462 || type == 464 ||
                      type == 399 || type == 470);
        PlayBuffer(jewel ? 49 : 29, AsObject(Hero), 0);
    }
    SendGetItem = -1;  // SendGetItem
}

// 0x28
void NetRecv_28(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Borrado de slot del lado del server. Lo usa mucho
    // stackable moves (source slot emptied after merge).
    if (Size < 5) return;
    BYTE slot = Msg[3];
    NetLog("NET:  -> 0x28 ItemDelete slot=%d flag=%d", slot, Msg[4]);
    if (slot < 76) {
        UI_Main((int)slot, (short*)OffsetInventoryItems, 8u);
    }
    SeedQuickPotionTypesFromInventory();
    PlayBuffer(29, 0, 0);
}

// 0x29
void NetRecv_29(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: ReceiveHelperItem (0x004321F0) — efecto con tiempo de una
    // pocion especial.  MuEmu: PMSG_ITEM_SPECIAL_TIME_SEND
    // [C3][06][29][number][pad][WORD time] (GCItemUseSpecialTimeSend).
    //   CharacterAttribute + 42 + 2*number = 24 * time
    //   number 0 -> +40 |= 1 y recalcula la velocidad de ataque
    //   number 1 -> +40 |= 2 y recalcula el dano (fisico y magico)
    // La rama sin encriptar de IDA es la respuesta anti-hack; MuEmu
    // lo manda siempre encriptado.
    if (Size < 6 || !CharacterAttribute) return;
    const BYTE number = Msg[3];
    BYTE* ca = (BYTE*)(uintptr_t)CharacterAttribute;
    *(WORD*)(ca + 42 + 2 * number) = (WORD)(24 * *(const WORD*)(Msg + 4));
    if (number == 0) {
        ca[40] |= 1;
        CalculateAttackSpeed(static_cast<BYTE*>(CharacterMachine));   // CalculateAttackSpeed
    } else if (number == 1) {
        ca[40] |= 2;
        Stats_CalcBase(static_cast<BYTE*>(CharacterMachine));   // Stats_CalcBase
        Stats_CalcMagicDmgRange(static_cast<BYTE*>(CharacterMachine));   // Stats_CalcMagicDmgRange
    }
    EnableUse = 0;
}

// 0x2A
void NetRecv_2A(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Actualización de durabilidad/cantidad del lado del server. La usa
    // stackable potions/jewels after partial merge.
    if (Size < 6) return;
    BYTE slot = Msg[3];
    BYTE durability = Msg[4];
    BYTE flag = Msg[5];
    NetLog("NET:  -> 0x2A ItemDur slot=%d dur=%d flag=%d", slot, durability, flag);

    if (slot < 12) {
        BYTE* equip = ItemMove_GetEquipSlotPtr((int)slot);
        if (equip && *(short*)equip != (short)0xFFFF) {
            equip[26] = durability;
            if (durability == 0) {
                UI_Main((int)slot, (short*)OffsetInventoryItems, 8u);
            }
        }
    } else if (slot < 76) {
        if (durability == 0) {
            UI_Main((int)slot, (short*)OffsetInventoryItems, 8u);
        } else {
            ItemMove_UpdateInventoryDurability((int)slot, durability);
        }
    }

    if (flag != 0) {
        EnableUse = 0;
    }
    SeedQuickPotionTypesFromInventory();
}

// 0x2F
void NetRecv_2F(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveDurability @ 0x00431EA0 (port FIEL).
    // Per-equipment-slot durability update.
    //   Msg[3] = inventory slot index (0..11)
    //   Msg[4] = new durability value
    //   Msg[5] = if non-zero, EnableUse = 0 (item just consumed/broke)
    // El original escribe en CharacterMachine + 68*slot + 562, que es
    // CharacterMachine.EquipmentSlots[slot].Durability.
    if (Size < 6) return;
    BYTE slot = Msg[3];
    BYTE durVal = Msg[4];
    BYTE consumed = Msg[5];
    NetLog("NET:  → 0x2F Durability slot=%d dur=%d consumed=%d", slot, durVal, consumed);
    if (CharacterMachinePtr != 0 && slot < 12) {
        BYTE* charMachine = (BYTE*)(uintptr_t)CharacterMachinePtr;
        *(charMachine + 68 * slot + 562) = durVal;
    }
    if (consumed) {
        EnableUse = 0;
    }
}

// Recv_Party.cpp — paquetes del server: party.
//
// Ver Net/Recv/NetRecv.h.


// 0x44
void NetRecv_44(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Party HP bars (ProtocolCore @ 004389A0): entries start at
    // pkt[4], high nibble=party slot and low nibble=HP step.
    NetLog("NET:  → 0x44 PartyHPBars size=%d", Size);
    extern void PacketHandler_0x44(BYTE* pkt, int size);
    PacketHandler_0x44((BYTE*)Msg, Size);
}

// 0x40
void NetRecv_40(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ProtocolCore @ 004389A0: party invitation.  The inviter
    // la clave es big-endian y RenderErrorMessage(0x78) resuelve
    // esta clave al nombre del personaje para el prompt.
    if (Size < 5) return;
    PartyInviteKey = (DWORD)((Msg[3] << 8) | Msg[4]);
    SetErrorMessage(120);
}

// 0x41
void NetRecv_41(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceivePartyResult @ 004345F0: presentational result only.
    // Membership remains authoritative in the following 0x42.
    if (Size < 4) return;
    static const int textIndex[] = { 497, 498, 499, 500, 501, 535 };
    if (Msg[3] < _countof(textIndex))
        UIChatLogWindow_AddText(nullptr, GlobalText[textIndex[Msg[3]]], 2);
    SetErrorMessage(0);
}

// 0x42
void NetRecv_42(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceivePartyList @ 00434660. Esto no es estado opcional de
    // UI: Combat::Attack usa PartyNumber y la tabla Party original
    // de 36 bytes para autorizar Mana Shield y Teleport
    // Ally before emitting their MuEmu packets.
    extern void ReceivePartyList97k(BYTE* pkt, int size);
    ReceivePartyList97k((BYTE*)Msg, Size);
}

// 0x43
void NetRecv_43(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceivePartyDelete @ 00434640: only the server declares the
    // local removal/dissolution.  Do not elect a leader or mutate
    // rows here; remaining users receive a fresh authoritative 0x42.
    PartyNumber = 0;
    UIChatLogWindow_AddText(nullptr, GlobalText[502], 2);
}

// 0x71
void NetRecv_71(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Passive legacy Party reply; current MuEmu has no 0x71 route.
    extern void Party_Keepalive(void);
    Party_Keepalive();
}

// Recv_Quest.cpp — paquetes del server: quests.
//
// Ver Net/Recv/NetRecv.h.


// ── 0xA0..0xA3 — sistema de quests ──────────────────────────────
// ProtocolCore (0x4389A0 L1376-1387) los manda a ReceiveQuestHistory /
// State / Result / Prize.
// 0xA0
void NetRecv_A0(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveQuestHistory @ 0x00437450
    if (Size < 4 || g_csQuest == 0) return;
    NetLog("NET:  → 0xA0 QuestHistory num=%d", Msg[3]);
    // IDA lee `*(BYTE*)(Hero + 444)` directo, pero en nuestro
    // build este paquete llega ANTES de que exista la entidad del
    // heroe (en el mismo tick se ve "0x12 SKIP - hero not yet
    // allocated"), asi que Hero es 0.  Con Class = -1
    // setQuestLists NO escribe This+4, que queda en el 0xFF que le
    // pone el ctor — y FindQuestContext lo usa como indice de clase
    // para leer `pQuest + 44 + clase`, o sea se iba 255 bytes fuera
    // de la entrada, no encontraba contexto y caia en el LABEL_5
    // que decrementa el indice de quest (0 -> 255).  Ese era el
    // qIdx=255 del panel.
    // Fallback: CharacterAttribute+11, que el char-select ya dejo
    // seteado y es de donde Recv_JoinMapServer copia hero+444.
    int heroClass = -1;
    if (Hero != 0)
        heroClass = AsCharacter(Hero)->Class;
    else if (CharacterAttribute != nullptr)
        heroClass = *(BYTE*)((BYTE*)CharacterAttribute + 11);
    // El destino (CSQuest + 0x1C848) son 0x32 bytes: IDA hace
    // memset de 48 + el WORD de +0x1C878.  El server manda
    // QuestInfo[50] con count = MAX_QUEST_LIST/4 = 48 (cada byte
    // lleva 4 quests de 2 bits, de ahi el `index >> 2` de
    // setQuestList).
    int num = Msg[3];
    if (num > 0x32) num = 0x32;
    if (Size < 4 + num) num = Size - 4;
    if (num > 0)
        CSQuest__setQuestLists(reinterpret_cast<BYTE*>(g_csQuest), 0, (BYTE*)Msg + 4, num, heroClass);
}

// 0xA1
void NetRecv_A1(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveQuestState @ 0x00437480
    if (Size < 5 || g_csQuest == 0) return;
    NetLog("NET:  → 0xA1 QuestState index=%d result=%d", Msg[3], Msg[4]);
    CSQuest__setQuestList(reinterpret_cast<BYTE*>(g_csQuest), 0, Msg[3], Msg[4]);
    CSQuest__ShowQuestNpcWindow((void*)(uintptr_t)g_csQuest, 0, -1);
}

// 0xA2
void NetRecv_A2(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveQuestResult @ 0x004374B0
    if (Size < 6 || g_csQuest == 0) return;
    NetLog("NET:  → 0xA2 QuestResult index=%d err=%d state=%d",
           Msg[3], Msg[4], Msg[5]);
    if (Msg[4] == 0) {          // IDA: sólo si el byte 4 es 0
        CSQuest__setQuestList(reinterpret_cast<BYTE*>(g_csQuest), 0, Msg[3], Msg[5]);
        CSQuest__ShowQuestNpcWindow((void*)(uintptr_t)g_csQuest, 0, -1);
    }
}

// ReceiveQuestPrize @ 0x004374E0 — premio de quest.
// El decompile son 2579 bytes pero ~70% es ruido de hash-table
// (anti-tamper) alrededor de CharacterMachine; omitido por policy.
// Lógica real, con Msg[5] como sub-tipo:
//   0xC8  puntos de stat  (CharacterAttribute+84 += Msg[6])
//   0xC9  cambio de clase (entidad+444 y CharacterAttribute+11)
//   0xCA  clase + puntos
//   0xCB  clase, sin puntos
// 0xA3
void NetRecv_A3(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    if (Size < 7) return;
    int key = ((Msg[4] + (Msg[3] << 8)) & 0x7FFF);
    int idx = FindCharacterIndex(key);
    NetLog("NET:  → 0xA3 QuestPrize sub=0x%02X key=%d idx=%d val=%d",
           Msg[5], key, idx, Msg[6]);
    if (idx < 0 || idx >= 400) return;
    if (CharactersClient == 0) return;

    BYTE *c    = (BYTE*)(uintptr_t)CharactersClient + (size_t)idx * CHARACTER_STRIDE;
    BYTE *hero = (BYTE*)(uintptr_t)Hero;
    BYTE *attr = (BYTE*)(uintptr_t)CharacterAttributePtr;
    // Clase codificada igual que en la lista de personajes:
    //   ((b >> 4) | (b & 0x10)) >> 1
    BYTE klass = (BYTE)((((Msg[6] >> 4) | (Msg[6] & 0x10))) >> 1);

    if (Msg[5] == 0xC8) {
        if (c == hero && attr) {
            // Con GAMESERVER_EXTRA el server manda el LevelUpPoint
            // ya resuelto en ViewPoint (+8, sizeof = 12).  Igual que
            // con el F3/06 de stats y el 0x15 de damage, ese valor
            // es el autoritativo; el `+=` es el camino del 0.97k.
            if (Size >= 12) *(WORD*)(attr + 84) = (WORD)*(const DWORD*)(Msg + 8);
            else            *(WORD*)(attr + 84) += Msg[6];
        }
        // 15 chispas + destello, sin rebuild del personaje
        for (int n = 0; n < 15; ++n)
            Joint_Create(1249, (float*)(c + 16), (float*)(c + 16),
                         (float*)(c + 28), 0, (intptr_t)c,
                         40.0f, 2, 0);
        CreateEffect(1264, (float*)(c + 16), (float*)(c + 28),
                     (float*)(c + 232), nullptr, (float*)c,
                     (float*)-1, nullptr, 0);
        PlayBuffer(71, 0, 0);
        return;
    }

    if (Msg[5] == 0xC9 || Msg[5] == 0xCA || Msg[5] == 0xCB) {
        *(BYTE*)(c + EntityOffset(444)) = klass;
        if (c == hero && attr) {
            *(BYTE*)(attr + 11) = klass;
            // Sólo el sub-tipo 0xCA suma puntos, y usa EL MISMO
            // byte que la clase.  Verificado a nivel instrucción
            // (0x437B9x: `mov [eax+0Bh], cl` seguido de
            // `movzx cx, [edx+6]` / `add [eax+54h], cx`), no sólo
            // en el decompile.  Raro, pero es lo que hace el
            // binario; el server es autoritativo igual y reenvía
            // el LevelUpPoint real.
            if (Msg[5] == 0xCA) {
                if (Size >= 12) *(WORD*)(attr + 84) = (WORD)*(const DWORD*)(Msg + 8);
                else            *(WORD*)(attr + 84) += Msg[6];
            }
        }
        float up[3] = { *(float*)(c + 16), *(float*)(c + 20),
                        *(float*)(c + 24) + 200.0f };
        for (int n = 0; n < 15; ++n) {
            Joint_Create(1249, (float*)(c + 16), (float*)(c + 16),
                         (float*)(c + 28), 0, (intptr_t)c,
                         40.0f, 2, 0);
            Joint_Create(1249, up, up,
                         (float*)(c + 28), 10, (intptr_t)c,
                         40.0f, 2, 0);
        }
        CreateEffect(1264, (float*)(c + 16), (float*)(c + 28),
                     (float*)(c + 232), nullptr, (float*)c,
                     (float*)-1, nullptr, 0);
        Character_UpdateEquipSlotAnimations(AsCharacter(c));   // rebuild de body-parts
        SetAction(AsObject(c), 124);
        PlayBuffer(72, 0, 0);
    }
}

// Recv_Trade.cpp — paquetes del server: trade entre jugadores.
//
// Ver Net/Recv/NetRecv.h.


void ReceiveTradeExit97k(const BYTE* Msg, int Size)
{
    if (ItemMoveInFlightFlag) {                              // EquipmentItem
        if (!s_bPacketAfterEquipmentItem) {
            s_bPacketAfterEquipmentItem = true;
            memcpy(s_byPacketAfterEquipmentItem, Msg, 4);
        }
        return;
    }
    NetLog("NET:  -> 0x3D TradeExit state=%d size=%d", Msg[3], Size);
    BYTE state = Msg[3];

    if (state == 0) {
        UIChatLogWindow_AddText(nullptr, GlobalText[494], 2);   // IDA: 494
        TradeConfirmLatch = 0;

        // IDA L29-35: cada item del trade del otro jugador (Type y Key en +0x38)
        // pasa por sub_4CC530, que recuerda los valiosos.  El port llamaba UI_Main
        // y leia la Key en +4 (Level).
        for (int slot = 0; slot < 32; ++slot) {
            BYTE* item = Inventory + slot * 0x44;
            if (*(short*)item != (short)0xFFFF && *(DWORD*)(item + 0x38) != 0)
                Item_TradeHistoryAdd(slot, Inventory);
        }
    } else if (state == 2) {
        UIChatLogWindow_AddText(nullptr, GlobalText[495], 2);
    } else if (state == 3) {
        UIChatLogWindow_AddText(nullptr, GlobalText[496], 2);
        SetErrorMessage(0);
    }
    // ReceiveTradeExit (IDA 0x4337F0) solo maneja los estados 0, 2 y 3.  Un
    // `state == 4` con GlobalText[2108] seria de una version posterior (indice
    // FUERA del Text.bmd del 0.97k, que tiene 1000 filas).

    TradeOpened = 0;
    LegacyTradeActive = 0;
    ItemPickedFlag = 0;
    ItemMoveInFlightFlag = 0;
    TradeOtherGold = 0;
    TradeMyGold = 0; // IDA: m_nMyTradeGold
    m_bYourConfirm = 0;
    m_bMyConfirm = 0;
    TradeYourWait = 0;
    TradeMyWait = 0;
    TradeRemoteGuildKey = 0;
    TradeRemoteLevel = 0;
    TradePartnerName[0] = '\0';
    EnableUse = 0;
    g_ItemMoveSourcePool = 0;
    g_ItemMoveTargetPool = 0;
    InitGuildWar();
    InventoryOpened = 0;   // InventoryOpened (IDA ReceiveTradeExit: cierra el inventario)
    CloseInventoryRelatedWindows();

    if (InGameUiState == 116) {
        SetErrorMessage(0);
        ClearInput(0);
        _InputTextMaxArr[0] = 42;
        InputNumber = 2;
        InputEnable = 0;
    }
}

// 0x36
void NetRecv_36(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: ProtocolCore 0x43B32D — C1:36 copia el nombre (diez bytes en
    // el binario, 40 desde 0.97.40) en TradePartnerName y abre ErrorMessage 121.
    // MuEmu conserva ese nombre, aunque use C3 en la notificación al destinatario.
    if (Size < 3 + (int)NetText::CharacterNameSize) return;
    NetText::FromServer(TradePartnerName, sizeof(TradePartnerName), Msg + 3, NetText::CharacterNameSize);
    SetErrorMessage(121);
    NetLog("NET: -> 0x36 TradeRequest name=%s", TradePartnerName);
}

// 0x37
void NetRecv_37(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    NetLog("NET:  -> 0x37 TradeResult sub=%d size=%d", Msg[3], Size);
    sub = Msg[3];
    if (sub == 0) {
        UIChatLogWindow_AddText(nullptr, GlobalText[492], 2);
    } else if (sub == 2) {
        UIChatLogWindow_AddText(nullptr, GlobalText[493], 2);
    } else if (sub == 1) {
        // IDA: FUN_004332E0 ReceiveTradeResult. La apertura limpia
        // paneles incompatibles y reinicia ambos lados del intercambio.
        PartyOpened = 0;
        CharacterOpened = 0;
        ShopOpened = 0;
        WarehouseOpened = 0;
        TradeOpened = 1;
        LegacyTradeActive = 1;
        TradeConfirmLatch = 0;
        TradeOtherGold = 0;
        TradeMyGold = 0; // IDA: m_nMyTradeGold
        m_bYourConfirm = 0;
        m_bMyConfirm = 0;
        TradeYourWait = 0;
        TradeMyWait = 0;
        CachedShopSlotIndex = 0xFFFFFFFF;
        ItemMove_ClearPickedState();
        InventoryOpened = 1;
        // PMSG_TRADE_RESPONSE_SEND (0.97.40): name[40]@+4, level@+44,
        // GuildNumber@+48 (alineado a 4).
        const int NAME = (int)NetText::CharacterNameSize;
        if (Size >= 12 + NAME) {
            NetText::FromServer(TradePartnerName, sizeof(TradePartnerName), Msg + 4, NAME);
            TradeRemoteGuildKey = *(DWORD*)(Msg + 8 + NAME);
            TradeRemoteLevel = *(WORD*)(Msg + 4 + NAME);
        }
    }
}

// 0x38
void NetRecv_38(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // UI_Main slot-clear notification. Per IDA L1126-1128.
    // Server tells client to clear inventory slot pkt[3].
    NetLog("NET:  → 0x38 SlotClear slot=%d", Msg[3]);
    // IDA 004389A0: C1:38 limpia `Inventory`, la grilla superior
    // de sólo lectura que representa la oferta del otro comerciante.
    UI_Main((int)Msg[3], (short*)Inventory, 8u);
    PlayBuffer(29, 0, 0);
}

// 0x39
void NetRecv_39(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // PMSG_TRADE_ITEM_ADD_SEND (MuEmu Trade.h): slot + 4-byte
    // ItemInfo. El guard anterior de >=16 venía de otro
    // packet family and discarded every valid MuEmu trade item.
    NetLog("NET:  → 0x39 TradeWarehouseSlot slot=%d size=%d",
           Msg[3], Size);
    if (Size >= 4 + ITEM_INFO_SIZE) {
        // IDA 004389A0: C1:39 inserta en la misma grilla remota.
        InsertInventoryItem(Inventory, 8, 4,
                     (int)Msg[3], (BYTE*)Msg + 4, 1);
        PlayBuffer(29, 0, 0);
    }
}

// 0x3A
void NetRecv_3A(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: ProtocolCore 0x43B3D0 — ACK del importe propio. El
    // servidor sólo devuelve un resultado; el valor está en el
    // temporal m_nTempMyTradeGold que UI_InGameMenu guardó antes del envío.
    TradeMyGold = (Msg[3] != 0) ? m_nTempMyTradeGold : 0;
}

// 0x3B
void NetRecv_3B(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // IDA: ProtocolCore 0x43B40C lee *((DWORD*)ReceiveBuffer + 1),
    // es decir dinero en +4. El byte +3 es el relleno de alineación
    // de PMSG_TRADE_MONEY_SEND (PBMSG_HEAD + DWORD).
    if (Size >= 8) {
        TradeOtherGold = *(DWORD*)(Msg + 4);
    }
}

// 0x3C
void NetRecv_3C(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // PMSG_TRADE_OK_BUTTON_SEND. Estas son las dos lámparas de
    // confirmación, no estado de la segunda contraseña.
    sub = Msg[3];
    if (sub == 0) {
        m_bYourConfirm = 0;
    } else if (sub == 1) {
        m_bYourConfirm = 1;
        PlayBuffer(0x19, 0, 0);
    } else {
        if (sub == 2) {
            m_bMyConfirm = 0;
        }
        PlayBuffer(0x19, 0, 0);
    }
}

// 0x3D
void NetRecv_3D(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    ReceiveTradeExit97k(Msg, Size);
}

// Recv_Viewport.cpp — paquetes del server: entidades del viewport: aparición, desaparición, movimiento y cambio de equipo.
//
// Ver Net/Recv/NetRecv.h.


// ---------------------------------------------------------------------------
// 0x25 — ReceiveChangePlayer  (@ 0x00429230)
//
// Cambio de UNA pieza de equipo de un jugador del viewport (el propio incluido).
// Es el que faltaba para que se vea en vivo cuando otro se pone o se saca algo:
// el F3/13 solo lo manda el server al abrir un trade (Trade.cpp:51), asi que
// cubre el estado inicial, no los cambios.
//
// PMSG_ITEM_CHANGE_SEND (ItemManager.h:108, `header.set` -> C1 con PBMSG_HEAD de
// 3 bytes):
//    +0..2  {C1, size, 0x25}
//    +3,+4  BYTE index[2]      (key de la entidad, big-endian)
//    +5..   BYTE ItemInfo[]
// El server empaqueta el slot y el nivel juntos en ItemInfo[1] (= +6):
//    `ItemInfo[1] = slot * 16 | (LevelSmallConvert(level) & 0x0F)`
// o sea `Msg[6] >> 4` = slot de equipo (0..8) y `Msg[6] & 0xF` = nivel.
// Coincide exactamente con como lo lee IDA.
//
// Trampa del decompile: Hex-Rays reusa la variable `Type` para dos cosas —
// primero `Type = (int)(ReceiveBuffer + 5)` (un PUNTERO) y despues
// `Type = ConvertItemType(ReceiveBuffer + 5)` (el tipo).  Las comparaciones
// `*(_BYTE *)Type == 0xFF` son del PRIMER uso, o sea `Msg[5] == 0xFF`
// (= slot vacio); los `Type + 400` son del segundo.
//
// IDA: ReceiveChangePlayer (0x00429230).
// DESVIACION (fix del DLL, Patchs.cpp 0x004292BC): convertir también el nivel del arma del slot 0.
// ---------------------------------------------------------------------------

// LevelConvert (0x0045C850) — mapea el nibble de nivel del paquete al +N real.
int Net_LevelConvert(BYTE Level)
{
    switch (Level) {
        case 1: return 3;
        case 2: return 5;
        case 3: return 7;
        case 4: return 8;
        case 5: return 9;
        case 6: return 10;
        case 7: return 11;
        default: return 0;
    }
}

// 0.97.20: C1:F3:EB — equipo agregado (>= 512) de un jugador del viewport.
// Llega después del 0x12, que sólo trae vanilla en el CharSet: deja dicho con
// qué modelo propio se dibuja cada pieza.  La entidad conserva el modelo del
// vanilla que imita (pet y montura incluidos), así que el bug ya creado por el
// CharSet se dibuja con el modelo del helper custom.
static void ApplyCustomEquipment(BYTE* c, const BYTE* items)
{
    static const int kPart[9] = { 5, 6, 0, 1, 2, 3, 4, 7, 8 };
    for (int slot = 0; slot < 9; ++slot) {
        const WORD item = *(const WORD*)(items + slot * 2);
        if (item != 0xFFFF) gContentCatalog.SetEntityPart(c, kPart[slot], item);
    }
    // CustomPet: el CharSet lo trajo como "sin helper"; acá se crea su bug.
    const WORD helper = *(const WORD*)(items + 8 * 2);
    if (helper != 0xFFFF && gContentCatalog.GetPet(helper)) {
        *(WORD*)(c + EntityOffset(696)) = (WORD)ItemModel(helper);
        DeleteBug((intptr_t)c);
        CreateBug(ItemModel(helper), (void*)(c + 16), (void*)c, 0);
    }
}

void Recv_CustomEquipment(const BYTE* Msg, int Size)
{
    if (Size < 24 || !CharactersClient) return;
    const int key = ((Msg[4] & 0x7F) << 8) | Msg[5];
    const int idx = FindCharacterIndex(key);
    if (idx < 0 || idx >= 400) return;
    ApplyCustomEquipment((BYTE*)(uintptr_t)CharactersClient + (size_t)idx * CHARACTER_STRIDE, Msg + 6);
}

// 0.97.20: C1:F3:ED — lo mismo para un personaje de la lista del
// char-select.  La entidad es la del slot (ChangeCharacterExt(slot, ...)),
// y este paquete llega justo después del F3/00.
void Recv_CharacterListCustom(const BYTE* Msg, int Size)
{
    if (Size < 24 || !CharactersClient) return;
    const int slot = Msg[4];
    if (slot >= 400) return;
    ApplyCustomEquipment((BYTE*)(uintptr_t)CharactersClient + (size_t)slot * CHARACTER_STRIDE, Msg + 6);
}

void Recv_ChangePlayer(const BYTE* Msg, int Size)
{
    if (Size < 5 + ITEM_INFO_SIZE || !CharactersClient) return;

    const int key = Msg[4] + (Msg[3] << 8);
    const int idx = FindCharacterIndex(key);
    if (idx < 0 || idx >= 400) {
        NetLog("NET:  -> 0x25 ChangePlayer key=%d (entidad ausente)", key);
        return;
    }
    BYTE* c = (BYTE*)(uintptr_t)CharactersClient + (size_t)idx * CHARACTER_STRIDE;

    const bool  empty  = (Msg[5] == 0xFF);
    const int   type   = ConvertItemType((BYTE*)Msg + 5);   // 0x0047B110
    const BYTE  level  = (BYTE)(Msg[6] & 0x0F);
    const BYTE  option = (BYTE)(Msg[8] & 0x3F);
    const int   slot   = Msg[6] >> 4;
    // Modelo por defecto de la clase cuando la pieza se saca:
    //   912/919/926/933/940 + (skin & 7) + 4 * (skin >> 3)
    const BYTE  skin   = AsCharacter(c)->Class;
    const int   klass  = (skin & 7) + 4 * (skin >> 3);

    NetLog("NET:  -> 0x25 ChangePlayer key=%d idx=%d slot=%d type=%d lvl=%u%s",
           key, idx, slot, type, (unsigned)level, empty ? " (vacio)" : "");

    // 0.97.20: el modelo propio de la pieza (catálogo).  slot del paquete ->
    // pieza de la entidad.
    {
        static const int kPart[9] = { 5, 6, 0, 1, 2, 3, 4, 7, 8 };
        if (slot >= 0 && slot < 9) gContentCatalog.SetEntityPart(c, kPart[slot], empty ? -1 : type);
    }

    switch (slot) {
        case 0:   // mano izquierda
            if (empty) { *(WORD *)&AsCharacter(c)->Weapon[0].Type = (WORD)-1; AsCharacter(c)->Weapon[0].Option1 = 0; }
            else       { *(WORD *)&AsCharacter(c)->Weapon[0].Type = (WORD)ItemEntityModel(type); AsCharacter(c)->Weapon[0].Level = (BYTE)Net_LevelConvert(level); AsCharacter(c)->Weapon[0].Option1 = option; }
            break;
        case 1:   // mano derecha
            if (empty) { *(WORD *)&AsCharacter(c)->Weapon[1].Type = (WORD)-1; AsCharacter(c)->Weapon[1].Option1 = 0; }
            else       { *(WORD *)&AsCharacter(c)->Weapon[1].Type = (WORD)ItemEntityModel(type);
                         AsCharacter(c)->Weapon[1].Level = (BYTE)Net_LevelConvert(level); AsCharacter(c)->Weapon[1].Option1 = option; }
            break;
        case 2:   // casco
            if (empty) { *(WORD *)&AsCharacter(c)->BodyPart[1].Type = (WORD)(klass + 912); AsCharacter(c)->BodyPart[1].Level = 0; AsCharacter(c)->BodyPart[1].Option1 = 0; }
            else       { *(WORD *)&AsCharacter(c)->BodyPart[1].Type = (WORD)ItemEntityModel(type);
                         AsCharacter(c)->BodyPart[1].Level = (BYTE)Net_LevelConvert(level); AsCharacter(c)->BodyPart[1].Option1 = option; }
            break;
        case 3:   // armadura
            if (empty) { *(WORD *)&AsCharacter(c)->BodyPart[2].Type = (WORD)(klass + 919); AsCharacter(c)->BodyPart[2].Level = 0; AsCharacter(c)->BodyPart[2].Option1 = 0; }
            else       { *(WORD *)&AsCharacter(c)->BodyPart[2].Type = (WORD)ItemEntityModel(type);
                         AsCharacter(c)->BodyPart[2].Level = (BYTE)Net_LevelConvert(level); AsCharacter(c)->BodyPart[2].Option1 = option; }
            break;
        case 4:   // pantalones
            if (empty) { *(WORD *)&AsCharacter(c)->BodyPart[3].Type = (WORD)(klass + 926); AsCharacter(c)->BodyPart[3].Level = 0; AsCharacter(c)->BodyPart[3].Option1 = 0; }
            else       { *(WORD *)&AsCharacter(c)->BodyPart[3].Type = (WORD)ItemEntityModel(type);
                         AsCharacter(c)->BodyPart[3].Level = (BYTE)Net_LevelConvert(level); AsCharacter(c)->BodyPart[3].Option1 = option; }
            break;
        case 5:   // guantes
            if (empty) { *(WORD *)&AsCharacter(c)->BodyPart[4].Type = (WORD)(klass + 933); AsCharacter(c)->BodyPart[4].Level = 0; AsCharacter(c)->BodyPart[4].Option1 = 0; }
            else       { *(WORD *)&AsCharacter(c)->BodyPart[4].Type = (WORD)ItemEntityModel(type);
                         AsCharacter(c)->BodyPart[4].Level = (BYTE)Net_LevelConvert(level); AsCharacter(c)->BodyPart[4].Option1 = option; }
            break;
        case 6:   // botas
            if (empty) { *(WORD *)&AsCharacter(c)->BodyPart[5].Type = (WORD)(klass + 940); AsCharacter(c)->BodyPart[5].Level = 0; AsCharacter(c)->BodyPart[5].Option1 = 0; }
            else       { *(WORD *)&AsCharacter(c)->BodyPart[5].Type = (WORD)ItemEntityModel(type);
                         AsCharacter(c)->BodyPart[5].Level = (BYTE)Net_LevelConvert(level); AsCharacter(c)->BodyPart[5].Option1 = option; }
            break;
        case 7:   // alas
            if (empty) { *(WORD *)&AsCharacter(c)->Wing.Type = (WORD)-1; }
            else       { *(WORD *)&AsCharacter(c)->Wing.Type = (WORD)ItemEntityModel(type); AsCharacter(c)->Wing.Level = 0; }
            break;
        case 8: {  // helper / mascota
            if (empty) {
                *(WORD *)&AsCharacter(c)->Helper.Type = (WORD)-1;
                DeleteBug((intptr_t)c);        // DeleteBug
            } else {
                *(WORD *)&AsCharacter(c)->Helper.Type = (WORD)ItemEntityModel(type);
                AsCharacter(c)->Helper.Level = 0;
                float* pos = (float*)(c + 16);
                // 0.97.20: un agregado crea el bug del pet que imita.
                const int pet = ItemBehaviorType(type);
                DeleteBug((intptr_t)c);
                if (pet == 416)      CreateBug(816, (void*)pos, (void*)c, 0);
                else if (pet == 418) CreateBug(195, (void*)pos, (void*)c, 0);
                else if (pet == 419) CreateBug(267, (void*)pos, (void*)c, 0);
                else if (gContentCatalog.GetPet(type)) CreateBug(ItemModel(type), (void*)pos, (void*)c, 0);   // CustomPet
            }
            break;
        }
        default:
            break;
    }

    SetCharacterScale(AsCharacter(c));   // SetCharacterScale
}

// 0x10
void NetRecv_10(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // PacketHandler_0x10: move-confirmed
    // [C1][len][0x10][id_hi][id_lo][gx][gy][speed_flags]
    if (Size < 8) return;
    WORD entityId = ((Msg[3] & 0x7F) << 8) | Msg[4];
    BYTE gx = Msg[5], gy = Msg[6];
    NetLog("NET:  → 0x10 Move id=%d to (%d,%d)", entityId, gx, gy);
    // Actualizar la entidad sin importar si es hero u otra.
    BYTE* h = nullptr;
    if (entityId == g_HeroKey && Hero) {
        h = (BYTE*)Hero;
    } else {
        BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
        for (int s = 0; s < 400; ++s) {
            BYTE* slot = basePtr + s * CHARACTER_STRIDE;
            if (slot[0] && *(WORD*)(slot + EntityOffset(0x1dc)) == entityId) {
                h = slot; break;
            }
        }
    }
    if (h && AsCharacter(h)->Dead == 0) {
        // ReceiveMoveCharacter @ 00427B90: speed is always updated.
        h[EntityOffset(0x2fc)] = (BYTE)(Msg[7] >> 4);

        if (h == (BYTE*)Hero) {
            // IDA no pisa acá la ruta local del héroe ni su posición
            // en el mundo. Sólo refresca este cache de respaldo
            // while no locally interpolated path is active.
            if (AsCharacter(h)->Movement == 0) {
                AsCharacter(h)->PositionX = gx;
                AsCharacter(h)->PositionY = gy;
            }
        } else {
            // ReceiveMoveCharacter 00427B90: remote entities store
            // el destino del server en +774/+775, calcula la
            // ruta desde las coordenadas de grilla cacheadas (+904/+908), y después
            // deja que el tick normal de movimiento consuma esa ruta.
            AsCharacter(h)->TargetX = gx;
            AsCharacter(h)->TargetY = gy;
            if (h[EntityOffset(848)] == 0) {
                const int srcX = AsCharacter(h)->PositionX;
                const int srcY = AsCharacter(h)->PositionY;
                if (Path_FindRoute(srcX, srcY, gx, gy, h + EntityOffset(852), 0.0f)) {
                    AsCharacter(h)->Movement = 1;
                    // 00427B90 invokes SetPlayerWalk immediately
                    // para el tipo 322. Al resto de las entidades remotas las
                    // cambia MoveMonsterClient antes de MovePath.
                    if (*(WORD *)&AsCharacter(h)->Object.Type == 322) {
                        SetPlayerWalk(AsCharacter(h));
                        AsCharacter(h)->JumpTime = 1;
                    }
                } else {
                    AsCharacter(h)->Movement = 0;
                    SetPlayerStop(AsCharacter(h));
                }
            }
        }
    }
}

// 0x11
void NetRecv_11(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // PacketHandler_0x11: position-set / teleport
    // [C1][len][0x11][id_hi][id_lo][gx][gy]
    if (Size < 7) return;
    WORD entityId = ((Msg[3] & 0x7F) << 8) | Msg[4];
    BYTE gx = Msg[5], gy = Msg[6];
    NetLog("NET:  → 0x11 Position id=%d to (%d,%d)", entityId, gx, gy);
    BYTE* h = nullptr;
    if (entityId == g_HeroKey && Hero) {
        h = (BYTE*)Hero;
    } else {
        BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
        for (int s = 0; s < 400; ++s) {
            BYTE* slot = basePtr + s * CHARACTER_STRIDE;
            if (slot[0] && *(WORD*)(slot + EntityOffset(0x1dc)) == entityId) {
                h = slot; break;
            }
        }
    }
    if (h) {
        // ReceiveMovePosition 00427F40 sólo refresca el estado de
        // grilla y encola la actualización de posición. Las coordenadas
        // de mundo las avanza el tick normal de la entidad.
        AsCharacter(h)->PositionX = gx;
        AsCharacter(h)->PositionY = gy;
        AsCharacter(h)->TargetX = gx;
        AsCharacter(h)->TargetY = gy;
        AsCharacter(h)->JumpTime = 1;
    }
}

// 0x12
void NetRecv_12(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // El server-emu manda ViewportPlayer como C2 (largo de 2 bytes): ahí Msg[3]
    // es el byte de OPCODE, no el count.
    //
    // Layout per framing:
    //   C1: [C1][len][op=12][count][entries...]   data@Msg+3
    //   C2: [C2][len_hi][len_lo][op=12][count][entries...] data@Msg+4
    int hdrOff = (Msg[0] == 0xC1) ? 0 : 1;
    NetLog("NET:  → 0x12 ViewportPlayer count=%d size=%d hdr=%02X",
           Msg[3 + hdrOff], Size, Msg[0]);
    // No descartar el viewport si el heroe todavia no esta creado: al entrar al
    // mundo el server manda el viewport junto con el spawn del heroe.
    //
    // IDA `Combat_PacketDispatch` (0x429690) NO tiene ese guard:
    // crea las entidades con `CreateCharacter` sin mirar al heroe.
    // Lo unico que hace falta es el ARRAY de entidades. El filtro de
    // mas abajo ya tolera `Hero == 0` (`heroEnt ? ... :
    // g_HeroKey`) y el bloque del heroe tiene su propio `if (hero)`.
    if (!CharactersClient) {
        NetLog("NET:    0x12 SKIP - entity array no alocado");
        return;
    }
    int count = Msg[3 + hdrOff];
    // IDA (`ReceiveCreateMonsterViewport` 0x42A230, `Combat_PacketDispatch`
    // 0x429690) NO tiene limite: itera `if (ReceiveBuffer[4]) do {...} while`
    // por el count crudo, que es un BYTE (el viewport inicial de Lost Tower
    // trae count=41). El tope real es 255 y la cota util es la validacion por
    // `Size` que esta abajo.
    if (count <= 0 || count > 255) {
        NetLog("NET:    0x12 SKIP - count=%d out of range", count);
        return;
    }
    // PMSG_VIEWPORT_PLAYER (0.97.40): index[2], x, y, CharSet[11], padding,
    // ViewSkillState, name[40], tx, ty, DirAndPkLevel, padding = 62 bytes.
    const int NAME = (int)NetText::CharacterNameSize;
    int entryStart = 4 + hdrOff;
    const int entryStride = 22 + NAME;
    if ((entryStart + count * entryStride) > Size) {
        NetLog("NET:    0x12 SKIP - payload corto (count=%d, size=%d)", count, Size);
        return;
    }
    BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
    for (int i = 0; i < count && (entryStart + (i + 1) * entryStride) <= Size; ++i) {
        const BYTE* e = Msg + entryStart + i*entryStride;
        // Layout decompilado del binario MuEmu
        // server (CViewport::GCViewportPlayerSend, asm a1590).
        // Stride 62 bytes (0.97.40):
        //   e[0..1]=Key BE, e[2]=PosX, e[3]=PosY,
        //   e[4..14]=CharSet(11B), e[15]=padding,
        //   e[16..17]=ViewSkillState (LE), e[18..57]=Name(40B),
        //   e[58]=TargetX, e[59]=TargetY, e[60]=Path|Dir.
        WORD entityId = ((WORD)(e[0] & 0x7F) << 8) | e[1];   // strip CREATE bit
        BYTE x = e[2], y = e[3];
        char name[NetText::CharacterNameSize + 1] = {0};
        NetText::FromServer(name, sizeof(name), e + 0x12, NAME);
        BYTE tx = e[0x12 + NAME], ty = e[0x13 + NAME];
        BYTE dirpk = e[0x14 + NAME];
        BYTE dir = (dirpk >> 4) & 0x0F;
        const WORD viewSkillState = (WORD)(e[0x10] | (e[0x11] << 8));
        // Un refresco de viewport por gate de mapa de MuEmu puede devolver
        // como eco al personaje local. El original mantiene al Hero como único objeto
        // para HeroKey; pasarlo por CreateCharacter crea
        // una segunda copia del jugador, renderizada por separado.
        // Se compara contra `g_HeroKey` Y contra el Key real de la entidad del heroe:
        // si `g_HeroKey` quedara desfasado, `CreateCharacter` reusaria el slot del
        // heroe por Key y lo re-inicializaria SIN pasar por la restauracion de abajo
        // (se perderia, entre otras cosas, el byte de clase +0x1BC).
        BYTE* heroEnt = (BYTE*)(uintptr_t)Hero;
        const WORD heroKeyReal = heroEnt ? *(WORD*)(heroEnt + EntityOffset(0x1DC)) : g_HeroKey;
        if (entityId == g_HeroKey || entityId == heroKeyReal) {
            BYTE* hero = (BYTE*)(uintptr_t)Hero;
            if (hero) {
                AsCharacter(hero)->PositionX = x;
                AsCharacter(hero)->PositionY = y;
                AsCharacter(hero)->TargetX = tx;
                AsCharacter(hero)->TargetY = ty;

                // Vuelta de una transformacion (anillo).
                // El 0x45 (GCViewportSimpleChangeSend) convierte al
                // heroe en monstruo llamando CreateMonster con SU
                // key; al sacarse el anillo el server manda este 0x12
                // con el player normal.  IDA no filtra por HeroKey:
                // `Combat_PacketDispatch` L86 llama
                // `CreateCharacter(key, 390, x, y, 0.0)` para TODAS
                // las entradas, y eso reusa el slot por key y lo
                // recrea como player — ese es el camino de vuelta.
                // Nosotros salteamos la entrada propia para no
                // clonar al heroe (nuestro scan por key excluye su
                // slot), asi que replicamos solo la restauracion.
                if (AsCharacter(hero)->Object.Type != 390) {
                    const float rot = ((float)dir - 1.0f) * 45.0f;
                    CreateCharacterPointer(hero, 390, x, y, rot);
                    AsCharacter(hero)->Key = g_HeroKey;
                    if (CharacterAttribute)
                        AsCharacter(hero)->Class = *((const BYTE*)CharacterAttribute + 11);
                    AsCharacter(hero)->Skin   = 0;
                    AsCharacter(hero)->PK = (BYTE)(dirpk & 0x0F);   // PKLevel
                    AsCharacter(hero)->Object.Kind   = 1;
                    AsCharacter(hero)->TargetX = tx;
                    AsCharacter(hero)->TargetY = ty;
                    SetCharacterClass(AsCharacter(hero));   // SetCharacterClass
                    NetLog("NET:    0x12 heroe restaurado de transformacion");
                }

                // Combat_PacketDispatch (IDA 00429690) no excluye
                // la fila del jugador local: CreateCharacterPointer
                // reinicia Character+120, ChangeCharacterExt aplica
                // CharSet[1..10] y luego InsertBuffPhysicalEffect
                // consume ViewSkillState. Nuestro atajo para evitar
                // un clon conservaba la posición, pero omitía esas
                // tres consecuencias. OpenWorld borra los pools de
                // bugs/effects/joints, por lo que el resultado era
                // exactamente un Angel/Imp o Mana Shield ausente al
                // cruzar de mapa.
                //
                // No recreamos el slot completo: el héroe local
                // conserva estado que no pertenece al viewport. Sí
                // reproducimos los dos resets visuales que necesita
                // esta fila del protocolo.
                // IDA 0x00429690 repone el nombre después de recrear el slot.
                // La ruta local también lo necesita para autenticar chat y comandos.
                EntityName::Set(hero, name);
                *(DWORD*)(hero + 120) = 0;       // CreateCharacterPointer
                ChangeCharacterExt((int)HeroIndex, (BYTE*)e + 5);
                Hero_ApplyCatalogEquipment(AsCharacter(hero));
                ApplyPersistentSkillEffect97k(hero, viewSkillState, 1);
            }
            NetLog("NET:    0x12 own HeroKey=%u synchronized, no viewport clone",
                   (unsigned)entityId);
            continue;
        }
        // Se delega en `CreateCharacter` (port fiel, Monster/Monster.cpp): busca el
        // slot por Key sin excluir a nadie —IDA `Combat_PacketDispatch` L86 llama
        // `CreateCharacter(key, 390, x, y, 0.0)` para TODAS las entradas— y si no
        // lo encuentra reusa uno inactivo llamando antes a `DeleteCloth`.  No
        // reimplementar ese scan acá.
        //
        // Su centinela de pool lleno (`base + 366400` = slot 400)
        // cae dentro del buffer: WinMain aloca 0x764D4 = 529 slots
        // y el offset random inicial se come a lo sumo 127, o sea
        // quedan 402 utiles.
        float rot = ((float)dir - 1.0f) * 45.0f;
        BYTE* slot = reinterpret_cast<BYTE*>(CreateCharacter(entityId, 390, x, y, rot));
        int spawnSlot = (int)(((uintptr_t)slot - (uintptr_t)basePtr) / CHARACTER_STRIDE);
        if (slot) {
            AsCharacter(slot)->Key = entityId;
            // Combat_PacketDispatch (00429690) applies the packed
            // la clase/estado del jugador y después ChangeCharacterExt con
            // CharSet[1..10]. Sin esto la entidad existe pero
            // has no faithful class/equipment visual setup.
            const BYTE charSet0 = e[4];
            AsCharacter(slot)->Class = (BYTE)(((charSet0 >> 4) | (charSet0 & 0x10)) >> 1);
            AsCharacter(slot)->Skin = 0;
            AsCharacter(slot)->PK = dirpk & 0x0F;
            switch (charSet0 & 0x0F) {
            case 1:
                CreateTeleportEnd(AsObject(slot));
                break;
            case 2:
                SetAction(AsObject(slot),
                             (AsCharacter(slot)->Class & 7) == 2 ? 135 : 133);
                break;
            case 3:
                SetAction(AsObject(slot),
                             (AsCharacter(slot)->Class & 7) == 2 ? 140 : 139);
                break;
            case 4:
                SetAction(AsObject(slot),
                             (AsCharacter(slot)->Class & 7) == 2 ? 138 : 137);
                break;
            default:
                break;
            }
            ChangeCharacterExt(spawnSlot, (BYTE*)e + 5);
            EntityName::Set(slot, name);
            AsCharacter(slot)->Object.Kind = 1;     // type: player (1)
            AsCharacter(slot)->Object.Visible = 1;    // visible flag — sin esto Entity_RenderAll_3D skip
            AsCharacter(slot)->Object.LightEnable = 1;     // also "is rendered" sub-flag
            AsCharacter(slot)->JumpTime = 0;
            AsCharacter(slot)->TargetX = tx;
            AsCharacter(slot)->TargetY = ty;
            AsCharacter(slot)->PathNum = 0;    // path_wp_count
            AsCharacter(slot)->PositionX = x;
            AsCharacter(slot)->PositionY = y;
            AsCharacter(slot)->Object.Live = 1;        // active flag
            if ((e[0] & 0x80) != 0) {
                // CreateFlag branch in Combat_PacketDispatch:
                // la posición llegue de forma autoritativa, y recién ahí emitir el
                // standard player teleport-in effect (1265).
                CreateEffect(1265, (float*)(slot + 16), (float*)(slot + 28),
                             (float*)(slot + 232), nullptr, (float*)slot,
                             (float*)-1, nullptr, 0);
                *(DWORD *)&AsCharacter(slot)->Object.Alpha = 0;
            }
            // El viewport trae efectos que ya estaban activos
            // antes de que esta entidad se hiciera visible. Le pasamos el
            // bitfield through InsertBuffPhysicalEffect semantics
            // para que Mana Shield y el resto de los buffs persistentes
            // appear without waiting for another 0x07 transition.
            ApplyPersistentSkillEffect97k(slot, viewSkillState, 1);
            NetLog("NET:    0x12 spawn player slot=%d id=%d name=%s pos=(%d,%d)",
                   spawnSlot, entityId, name, x, y);
        }
    }
    // 0x42 can precede this viewport batch after a relog or map
    // transition. Rebuild only Party's runtime name links now
    // that entities exist; membership remains server-authoritative.
    Party_RefreshViewportLinks();
}

// 0x45
void NetRecv_45(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ViewportChange lo emite MuEmu cuando una entidad ya visible
    // player changes skin.  Unlike the old client packet, MuEmu's
    // el PMSG_VIEWPORT_CHANGE nativo (Viewport.h, 0.97.40) son 62 bytes:
    //   id(2), x, y, skin, pad, ViewSkillState(LE), name(40),
    //   tx, ty, dir|pk, charset(11).
    // ReceiveCreateTransformViewport (00429C50) creates the
    // la forma de monstruo transformada para esta clave; no es apenas
    // un flag de skin sobre la entidad de jugador existente.
    const int hdrOff = (Msg[0] == 0xC1) ? 0 : 1;
    if (Size <= 3 + hdrOff) return;

    const int count = Msg[3 + hdrOff];
    const int entryStart = 4 + hdrOff;
    constexpr int NAME = (int)NetText::CharacterNameSize;
    constexpr int entryStride = 22 + NAME;
    if (count <= 0 || count > 255 || entryStart + count * entryStride > Size) {
        NetLog("NET:    0x45 SKIP count=%d size=%d", count, Size);
        return;
    }

    int transformed = 0;
    for (int i = 0; i < count; ++i) {
        const BYTE* const e = Msg + entryStart + i * entryStride;
        const WORD entityId = (WORD)(((e[0] & 0x7F) << 8) | e[1]);
        const BYTE skin = e[4];
        const WORD viewSkillState = (WORD)(e[6] | (e[7] << 8));

        BYTE* const entity = (BYTE*)CreateMonster(skin, e[2], e[3], entityId, 0);
        if (!entity) continue;

        // Campos de estado exactos de 00429C50, adaptados sólo para el
        // MuEmu record offsets above.
        if (entity[EntityOffset(747)] == 7) *(float*)(entity + 12) = 0.8f;
        if (Hero) entity[EntityOffset(444)] = ((BYTE*)Hero)[EntityOffset(444)];
        entity[EntityOffset(746)] = e[10 + NAME] & 0x0F;
        entity[132] = 1;
        entity[EntityOffset(847)] = 1;
        entity[EntityOffset(0x160)] = 1; // required by this renderer's active pass
        entity[0xdc] = 1;
        entity[EntityOffset(0x305)] = 0;
        entity[EntityOffset(0x306)] = e[8 + NAME];
        entity[EntityOffset(0x307)] = e[9 + NAME];
        *(float*)(entity + 36) = ((float)(e[10 + NAME] >> 4) - 1.0f) * 45.0f;
        *(int*)(entity + EntityOffset(0x388)) = e[2];
        *(int*)(entity + EntityOffset(0x38c)) = e[3];
        {
            char name[NetText::CharacterNameSize + 1];
            NetText::FromServer(name, sizeof(name), e + 8, NAME);
            EntityName::Set(entity, name);
        }
        ApplyPersistentSkillEffect97k(entity, viewSkillState, 1);

        if ((e[0] & 0x80) != 0) {
            // Rama CreateFlag: efecto de transformación 233 más su
            // partícula 1191, exactamente como el handler original.
            CreateEffect(233, (float*)(entity + 16), (float*)(entity + 28),
                         (float*)(entity + 232), nullptr, (float*)entity,
                         (float*)-1, nullptr, 0);
            CreateSprite(1191, (float*)(entity + 16), 1.0f,
                         (float*)(entity + 232), (intptr_t)entity,
                         0.0f, 0);
            *(DWORD*)(entity + EntityOffset(360)) = 0;
        }
        ++transformed;
    }
    NetLog("NET: -> 0x45 ViewportChange count=%d transformed=%d", count, transformed);
}

// 0x13
void NetRecv_13(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Mismo enmarcado C1/C2 que en 0x12.
    int hdrOff = (Msg[0] == 0xC1) ? 0 : 1;
    NetLog("NET:  → 0x13 ViewportMonster count=%d size=%d hdr=%02X",
           Msg[3 + hdrOff], Size, Msg[0]);
    // No descartar el viewport si el heroe aun no esta creado (al entrar al mapa
    // el server lo manda junto con el spawn del heroe).
    //
    // IDA `ReceiveCreateMonsterViewport` (0x42A230) no tiene ese
    // guard, y este handler no usa `Hero` en ningun lado de
    // su cuerpo: lo unico que necesita es el ARRAY de entidades.
    if (!CharactersClient) {
        NetLog("NET:    0x13 SKIP - entity array no alocado");
        return;
    }
    int count = Msg[3 + hdrOff];
    if (count <= 0 || count > 255) {
        NetLog("NET:    0x13 SKIP - count=%d out of range", count);
        return;
    }
    int entryStart = 4 + hdrOff;
    // El stride es FIJO 12, no derivado del tamano.
    // IDA `ReceiveCreateMonsterViewport` (0x0042A230): `Data2 =
    // ReceiveBuffer + 7;` y al final del cuerpo del do-while
    // `Data2 += 12;`.  Derivarlo de `(Size - entryStart) / count` desalinea
    // TODAS las entradas desde la segunda ante cualquier desajuste de `Size`
    // (el `type` sale de un byte que no es el suyo → monstruos fantasma).
    const int entryStride = 12;
    BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
    for (int i = 0; i < count && (entryStart + i*entryStride + 11) <= Size; ++i) {
        const BYTE* e = Msg + entryStart + i*entryStride;
        // Layout decompilado del binario MuEmu
        // Linux server (CViewport::GCViewportMonsterSend, asm
        // a17c0). Confirmado disasm:
        //   e[0]=KeyH|CREATE, e[1]=KeyL, e[2]=Class,
        //   e[3]=padding, e[4..5]=ViewSkillState (LE),
        //   e[6]=PosX, e[7]=PosY, e[8]=TargetX, e[9]=TargetY,
        //   e[10]=Path|Dir, e[11]=padding.
        WORD entityId = ((WORD)(e[0] & 0x7F) << 8) | e[1];
        BYTE type = e[2];
        BYTE x = e[6], y = e[7];
        BYTE tx = e[8], ty = e[9];
        BYTE dirpk = e[10];
        BYTE dir = (dirpk >> 4) & 0x0F;
        const WORD viewSkillState = (WORD)(e[4] | (e[5] << 8));
        // CreateMonster (no CreateCharacterPointer): ADEMÁS carga el BMD model via
        // OpenMonsterModel/OpenNpc; sin modelo el slot no se dibuja.
        extern char* __cdecl CreateMonster(unsigned int Type, int PosX,
                                         int PosY, int Key, int);
        float rot = ((float)dir - 1.0f) * 45.0f;
        char* slotChar = CreateMonster((unsigned int)type, x, y,
                                      (int)entityId, 0);
        if (slotChar) {
            BYTE* slot = (BYTE*)slotChar;
            // El facing va por separado — CreateMonster no lo setea.
            AsCharacter(slot)->Object.Angle[2] = rot;
            AsCharacter(slot)->Key = entityId;
            // NO sobrescribir +0x84 (kind).  CreateMonster ya lo setea correcto por
            // Type: 2=monster, 4=NPC (type>200), 8=ground-item.  Forzarlo a 2 haría
            // que Target_Render muestre a los NPCs con el banner de monstruo
            // (RenderCenteredText arriba) en vez del chat flotante de NPC (CreateChat).
            AsCharacter(slot)->Object.Visible = 1;    // visible flag
            AsCharacter(slot)->Object.LightEnable = 1;     // is_rendered sub-flag
            AsCharacter(slot)->JumpTime = 0;
            AsCharacter(slot)->TargetX = tx;
            AsCharacter(slot)->TargetY = ty;
            AsCharacter(slot)->PathNum = 0;
            AsCharacter(slot)->PositionX = x;
            AsCharacter(slot)->PositionY = y;
            AsCharacter(slot)->Object.Live = 1;
            // Init +0x168 (screen distance) a 1.0f para
            // que mob sea targetable INMEDIATAMENTE (antes del primer
            // frame de render). Sin esto, FUN_004afdc0 (hover detect)
            // filtra mob por `FloatZeroB < ent[+0x168]` (= 0
            // por default) → mob no es hovered hasta que sea
            // rendered (1+ frame later).
            AsCharacter(slot)->Object.Alpha = 1.0f;
            // Init move speed (+0x2FA = +762 word).
            // CreateMonster solo setea esto para case 11. Resto de
            // los tipos quedan en 0 → CharacterMoveSpeed retorna 0 →
            // sin movimiento. O queda en basura → mobs acelerados.
            // 4 = "slow walk" baseline para mobs/NPCs (vs player ~12).
            if (AsCharacter(slot)->MoveSpeed == 0) {
                AsCharacter(slot)->MoveSpeed = 4;
            }
            ApplyPersistentSkillEffect97k(slot, viewSkillState, 1);
            int spawnSlot = (int)((slot - basePtr) / CHARACTER_STRIDE);
            NetLog("NET:    0x13 spawn monster slot=%d id=%d type=%d pos=(%d,%d) rot=%.0f",
                   spawnSlot, entityId, type, x, y, rot);
        } else {
            NetLog("NET:    0x13 SKIP - CreateMonster returned NULL (type=%d)",
                   type);
        }
    }
}

// 0x14
void NetRecv_14(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // PMSG_VIEWPORT_DESTROY_SEND (MuEmu):
    //   [C1][size][14][count][index_hi][index_lo]...
    // Fiel a ProtocolCore 004389A0:606-618: cada índice de
    // 15 bits se manda a DeleteCharacter (0045AC20), que es dueña
    // the slot/butterfly/cloth teardown.
    const int count = Msg[3];
    const int available = (Size >= 4) ? (Size - 4) / 2 : 0;
    const int entries = (count < available) ? count : available;
    for (int i = 0; i < entries; ++i) {
        const int offset = 4 + i * 2;
        const int entityId = ((Msg[offset] << 8) | Msg[offset + 1]) & 0x7FFF;
        DeleteCharacter(entityId);
    }
    NetLog("NET:  -> 0x14 ViewportDestroy count=%d processed=%d size=%d",
           count, entries, Size);
}

// 0x1F
void NetRecv_1F(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // ReceiveCreateSummonViewport @ 0042A530.  MuEmu emits this
    // como C2:1F, seguido de un contador y registros alineados de 52 bytes
    // (0.97.40):
    //   KeyH|CREATE, KeyL, Type, pad, ViewSkillState(WORD),
    //   X, Y, TargetX, TargetY, Dir|PK, OwnerName[40], pad.
    // Padding en los offsets 3 y 51; OwnerName arranca en +11.
    // IDA 0x42A530 copia desde ReceiveBuffer+16 (la entrada arranca en +5).
    const int hdrOff = (Msg[0] == 0xC1) ? 0 : 1;
    const int countOff = 3 + hdrOff;
    const int entryStart = 4 + hdrOff;
    const int NAME = (int)NetText::CharacterNameSize;
    const int entryStride = 12 + NAME;
    // Idem 0x12/0x13: no exigir el heroe (`Hero`) para procesar el
    // paquete al entrar al mapa. Este handler tampoco usa el heroe.
    if (Size <= countOff || !CharactersClient) return;

    const int count = Msg[countOff];
    if (count <= 0 || count > 255 ||
        entryStart + count * entryStride > Size) {
        NetLog("NET:    0x1F SKIP - malformed summon viewport count=%d size=%d",
               count, Size);
        return;
    }

    BYTE* entityBase = (BYTE*)(uintptr_t)CharactersClient;
    for (int i = 0; i < count; ++i) {
        const BYTE* e = Msg + entryStart + i * entryStride;
        const bool create = (e[0] & 0x80) != 0;
        const WORD key = (WORD)(((e[0] & 0x7F) << 8) | e[1]);
        const BYTE type = e[2];
        const WORD viewSkillState = (WORD)(e[4] | (e[5] << 8));
        const BYTE x = e[6], y = e[7];
        const BYTE tx = e[8], ty = e[9];
        const BYTE dirPk = e[10];
        BYTE* summon = (BYTE*)CreateMonster(type, x, y, key, 0);
        if (!summon) {
            NetLog("NET:    0x1F SKIP - CreateMonster NULL type=%d", type);
            continue;
        }

        // Mantener esto sincronizado con el setup normal del viewport de
        // monstruos 0x13, y después aplicar la etiqueta/estado propios del invocado.
        AsCharacter(summon)->Object.Angle[2] = ((float)((dirPk >> 4) & 0x0F) - 1.0f) * 45.0f;
        AsCharacter(summon)->Key = key;
        AsCharacter(summon)->Object.Visible = 1;
        AsCharacter(summon)->Object.LightEnable = 1;
        AsCharacter(summon)->JumpTime = 0;
        AsCharacter(summon)->TargetX = tx;
        AsCharacter(summon)->TargetY = ty;
        AsCharacter(summon)->PathNum = 0;
        AsCharacter(summon)->PositionX = x;
        AsCharacter(summon)->PositionY = y;
        AsCharacter(summon)->Object.Alpha = 1.0f;
        if (AsCharacter(summon)->MoveSpeed == 0) AsCharacter(summon)->MoveSpeed = 4;
        AsCharacter(summon)->Object.Kind = 1;
        AsCharacter(summon)->PK = dirPk & 0x0F;
        if ((dirPk & 0x0F) >= 6) AsCharacter(summon)->Level = 1;

        // El cliente original reemplaza la etiqueta de la criatura con
        // "<owner name>'s <old monster name>".  Preserve the
        // important owner identity without relying on localized
        // el storage de GlobalText mientras se portea el subsistema de texto.
        // El nombre compuesto entra entero en EntityName (antes se cortaba en
        // los 25 bytes de CHARACTER::ID).
        const char* oldName = EntityName::Get(summon);
        char owner[NetText::CharacterNameSize + 1] = {};
        NetText::FromServer(owner, sizeof(owner), e + 11, NAME);
        char label[128];
        snprintf(label, sizeof(label), "%s's %s", owner, oldName ? oldName : "");
        EntityName::Set(summon, label);
        AsCharacter(summon)->Object.Live = 1;
        ApplyPersistentSkillEffect97k(summon, viewSkillState, 1);

        if (create) AppearMonster((intptr_t)summon);
        NetLog("NET:    0x1F summon id=%d type=%d owner=%s pos=(%d,%d)",
               key, type, owner, x, y);
    }
}

// 0x25
void NetRecv_25(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Cambio de una pieza de equipo de un jugador del viewport.
    Recv_ChangePlayer(Msg, Size);
}

// ── 0x20 ViewportItem (ground items) ────────────────────────────
// Port FIEL del IDA ReceiveCreateItemViewport @ 0x0042F240.
// Spawnea cada item en GroundItemPool pool; el render lo hace
// Entity_Render (Entity_Render) que itera el pool por slots activos.
// 0x20
void NetRecv_20(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    int hdrOff = (Msg[0] == 0xC1) ? 0 : 1;
    int count = Msg[3 + hdrOff];
    NetLog("NET:  → 0x20 ViewportItem count=%d size=%d", count, Size);
    int cursor = 4 + hdrOff;
    // Cada entrada del pool es un ITEM_t (structs.h): Key, Item y Object.
    BYTE* itemPool = (BYTE*)&GroundItemPool[0];
    extern int  __cdecl ItemObjectAttribute(OBJECT*);   // ItemObjectAttribute
    extern void __cdecl ItemAngle(OBJECT*);   // ItemAngle
    // DESVIACION: el server manda PMSG_VIEWPORT_ITEM (Viewport.h) con
    // stride fijo index[2] + x + y + ItemInfo[MAX_ITEM_INFO + 1] = 12,
    // no el stride variable del 0.97k. Bound y avance usan el mismo valor.
    const int entrySize = 4 + ITEM_INFO_SIZE + 1;
    for (int i = 0; i < count && cursor + entrySize <= Size; ++i) {
        const BYTE* e = Msg + cursor;
        WORD raw = (e[0] << 8) | e[1];
        WORD key = raw & 0x7FFF;
        bool createFlag = (raw & 0x8000) != 0;
        BYTE gx = e[2], gy = e[3];
        const BYTE* itemInfo = e + 4;
        int itemType = ItemWire_GetType(itemInfo);

        if (key >= 1000) key = 0;  // safety clamp per IDA

        BYTE* ip = itemPool + (size_t)key * sizeof(ITEM_t);
        RenderSnapshots_NewItem(key);
        ITEM_t* gi = AsGroundItem(ip);
        OBJECT* o = &gi->Object;

        *(WORD *)&gi->Item.Type = (WORD)itemType;   // sin el +400 del modelo
        if (itemType == 463) {
            // Zen (GET_ITEM(14,15)): la CANTIDAD viaja en 24 bits
            // repartidos en info[1] (bits 16-23), info[2] (8-15) e
            // info[4] (0-7) — ver Viewport.cpp:926 del server.
            // Queda en Item.Level, que es de donde la leen Entity_Render
            // (para el tamaño del montón de monedas) y RenderItemName
            // (para el texto "Zen <cantidad>").
            int v5 = (int)itemInfo[4] + (((int)itemInfo[2] + ((int)itemInfo[1] << 8)) << 8);
            gi->Item.Level = v5;
            gi->Item.Durability = 0;
            gi->Item.Option1 = 0;
            if (createFlag) PlayBuffer(31, 0, 0);   // pDropMoney.wav
        } else {
            gi->Item.Level = (int)itemInfo[1];
            gi->Item.Durability = itemInfo[2];
            gi->Item.Option1 = itemInfo[3];
            if (createFlag) {
                // IDA CreateItem L38-46: joyas y pergaminos suenan
                // distinto que el resto.
                if (itemType == 461 || itemType == 462 || itemType == 464 ||
                    itemType == 399 || itemType == 470)
                    PlayBuffer(49, AsObject(o), 0);
                else
                    PlayBuffer(30, AsObject(o), 0);
            }
        }
        o->Live = 1;
        *(WORD *)&o->Type = (WORD)ItemModel(itemType);   // modelo (0.97.20: catálogo)
        o->SubType = 1;

        // Model overrides (CreateItem switch L58-126): arrows/fruit/etc
        // cuyo modelo NO es type+400.
        {
            int lvl = gi->Item.Level >> 3;
            if (itemType == 459) {                     // arrows
                switch (lvl) {
                    case 1: *(WORD*)(ip + 74) = 951; break;
                    case 2: *(WORD*)(ip + 74) = 952; break;
                    case 3: *(WORD*)(ip + 74) = 953; break;
                    case 5: *(WORD*)(ip + 74) = 955; break;
                    case 6: *(WORD*)(ip + 74) = 956; break;
                    case 8: case 9: case 10: case 11: case 12:
                            *(WORD*)(ip + 74) = 957; break;
                }
            } else if (itemType == 469) {
                if (lvl == 1) *(WORD*)(ip + 74) = 958;
            } else if (itemType == 435) {              // fruit
                if (lvl == 0)      { *(WORD*)(ip + 74) = 570; *(int*)(ip + 8) = 0; }
                else if (lvl == 1) { *(WORD*)(ip + 74) = 419; *(int*)(ip + 8) = 0; }
                else if (lvl == 2) { *(WORD*)(ip + 74) = 546; *(int*)(ip + 8) = 0; }
            } else if (itemType == 457 && lvl == 1) {
                *(WORD*)(ip + 74) = 954;
            }
        }

        // ItemObjectAttribute (CreateItem LABEL_33): setea atributos
        // de render del objeto. Sin esto el modelo puede
        // quedar sin scale/flags → invisible.
        ItemObjectAttribute(AsObject(o));

        // BoundingBox del objeto (IDA CreateItem L129-134):
        // min = (-30,-30,-30), max = (30,30,30).
        o->BoundingBoxMin[0] = -30.0f;
        o->BoundingBoxMin[1] = -30.0f;
        o->BoundingBoxMin[2] = -30.0f;
        o->BoundingBoxMax[0] = 30.0f;
        o->BoundingBoxMax[1] = 30.0f;
        o->BoundingBoxMax[2] = 30.0f;

        // World position: ((grid + 0.5) * 100.0)
        o->Position[0] = ((float)gx + 0.5f) * 100.0f;
        o->Position[1] = ((float)gy + 0.5f) * 100.0f;
        // Z: terrain height (RequestTerrainHeight 0x004F7500).
        extern float __cdecl RequestTerrainHeight(float, float);
        float terrainH = RequestTerrainHeight(o->Position[0], o->Position[1]);

        // Caída del item recién dropeado (IDA CreateItem L139-172):
        // nace por encima del suelo con velocidad Z en Gravity y
        // MoveItems (0x503760) lo hace caer y rebotar.  Sin esto el
        // item aparecía clavado en el suelo, sin animación de drop.
        // Omitido: los CreateEffect(250)/CreateEffect(248) de las
        // flechas/bolts (modelos 955/956), que necesitan los args
        // vec3 de CreateEffect.
        if (createFlag) {
            WORD model = *(WORD *)&o->Type;
            if (model == 955 || model == 956) {
                o->Gravity     = 50.0f;
                o->Position[2] = terrainH + 3.0f;
            } else {
                o->Gravity     = 20.0f;
                o->Position[2] = terrainH + 180.0f;
            }
        } else {
            o->Position[2] = terrainH;
        }

        // ItemAngle (CreateItem final): setea rotación del item en
        // el suelo según el terreno.
        ItemAngle(AsObject(o));

        NetLog("NET:    0x20 item[%d] key=%u type=%d mine=%d pos=(%d,%d)",
               i, key, itemType, createFlag, gx, gy);

        cursor += entrySize;
    }
}

// ── 0x21 ViewportItemDestroy (item picked up / disappeared) ─────
// 0x21
void NetRecv_21(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    int hdrOff = (Msg[0] == 0xC1) ? 0 : 1;
    int count = Msg[3 + hdrOff];
    NetLog("NET:  → 0x21 ViewportItemDestroy count=%d", count);
    // Limpiar slots en GroundItemPool pool. Per-entry
    // 2 bytes (key WORD, big-endian).
    int entryStart = 4 + hdrOff;
    BYTE* itemPool = (BYTE*)&GroundItemPool;
    for (int i = 0; i < count && entryStart + i*2 + 1 < Size; ++i) {
        WORD raw = (Msg[entryStart + i*2] << 8) | Msg[entryStart + i*2 + 1];
        WORD key = raw & 0x7FFF;
        if (key < 1000) {
            itemPool[(size_t)key * GROUND_ITEM_STRIDE + 72] = 0;  // active flag = 0
        }
    }
}

// Recv_World.cpp — paquetes del server: mundo: clima y tiles del terreno.
//
// Ver Net/Recv/NetRecv.h.


// 0x46
void NetRecv_46(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Terrain tile update (Terrain_TileUpdate en Party/Party.cpp).
    // Sub-type at pkt[3]: 0x00 = rect update, 0x01 = single tile.
    NetLog("NET:  → 0x46 TerrainTileUpdate size=%d", Size);
    extern void Terrain_TileUpdate(BYTE* pkt);
    Terrain_TileUpdate((BYTE*)Msg);
}

// 0x0F
void NetRecv_0F(BYTE* Msg, int Size, BYTE hdr, BYTE sub, bool bEncrypted)
{
    // Port FIEL desde IDA ProtocolCore:554
    //   case 0xF:
    //     Weather = ReceiveBuffer[3];
    //     if (Weather >> 4) {
    //       if (Weather >> 4 == 1) RainTarget = 6 * (Weather & 0xF);
    //     } else RainTarget = 0;
    //
    // Server controls weather state per map. High nibble = weather
    // type (0=clear, 1=rain). Low nibble = intensity (0..15).
    if (Size >= 4) {
        BYTE w = Msg[3];
        BYTE wType = (w >> 4) & 0x0F;
        BYTE wIntensity = w & 0x0F;
        NetLog("NET:  → 0x0F Weather type=%d intensity=%d", wType, wIntensity);
        if (wType == 1) {
            // Lluvia — setea el global RainTarget si está definido
            // Per IDA: RainTarget = 6 * intensity (= 0..90)
            // Nuestro build: buscar un global similar. Por ahora no
            // tenemos RainTarget específicamente, pero Weather.cpp
            // usa el área MixSocketFlag para el estado del clima.
            // Por ahora logueamos y salteamos; el clima va a andar vía MoveWeather.
        }
    }
}
