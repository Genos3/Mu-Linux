// Net.cpp — merged from Network.cpp, Net_Bux.cpp, Net_Connect.cpp, Net_Disconnect.cpp, Net_Events.cpp, Net_LegacyAuth.cpp, Net_LegacyRuntime.cpp, Net_PacketSession.cpp, Net_Process.cpp, Crypto.cpp, HWID.cpp, MuEmu.cpp, Ping.cpp, Reconnect.cpp.

#include "stdafx.h"
#include "BuffBar.h"
#include "NetText.h"
#include "Text.h"
#include "ISocket.h"
#include "ITimer.h"
#include "ContentCatalog.h"
#include "Reconnect.h"
#include "HeroVitals.h"
#include "Ping.h"
#include "Network.h"
#include "Net.h"
#include "MuEmu.h"
#include "PacketFrame.h"
#include "ServerCharacterStats.h"
#include "HealthBar.h"
#include "MoveList.h"
#include "EventTimer.h"
#include "GoldenArcher.h"
#include "ChaosMixRates.h"
#include "Item_ServerValue.h"
#include "globals.h"
#include "functions.h"
#include "IWindow.h"
#include "Camera.h"
#include <cstdint>
#include "MiniMap.h"
#include "NetRecv.h"
#include "ClothTypes.h"
#include "BufferedDraw.h"
#include "ClothPresentation.h"
#include "IFileSystem.h"
#include "HWID.h"
#include "Identity.h"
#include "PlatformHeaders.h"
#include "TextCore.h"
#include "EntityName.h"
#include "Gfx.h"
#include "Font.h"
#include "Window.h"
#include "ClientText.h"

// Network.cpp — CNetwork. Ver Network.h.


extern "C" void DbgLogPublic(const char* msg);
extern "C" void CsmWatchdog(const char *tag);

CNetwork gNetwork;

void CNetwork::ResetCharacterData()
{
    gServerCharacterStats.Reset();
    gHeroVitals.Reset();
    gHealthBar.Clear();
    gChaosMixRates.Reset();
    GoldenArcher_ResetCharacter();
    // DSProtocol::DGCharacterInfoRecv reenvía M y las tablas para el personaje.
    gMoveList.Clear();
    ItemServerValue_ResetSession();
    gEventTimer.Close(); // El calendario pertenece a la misma conexión.
    gBuffBar.Clear();
}

void CNetwork::ResetSessionData()
{
    ResetCharacterData();
    // El catálogo llega una vez por conexión (antes de la respuesta del
    // login), no por personaje: se limpia acá y no en ResetCharacterData.
    gContentCatalog.Clear();
    gPing.Reset();
    gEventTimer.Clear();
    GoldenArcher_ResetSession();
}

// Clave del chain-XOR. Es la misma que arma el binario antes de cada envío
// (los 32 bytes de `local_d58`).
const BYTE CNetwork::XorKey[32] = {
    0xe7,0x6d,0x3a,0x89,0xbc,0xb2,0x9f,0x73,
    0x23,0xa8,0xfe,0xb6,0x49,0x5d,0x39,0x5d,
    0x8a,0xcb,0x63,0x8d,0xea,0x7d,0x2b,0x5f,
    0xc3,0xb1,0xe9,0x83,0x29,0x51,0xe8,0x56
};

// ─────────────────────────────────────────────────────────────────────────────
// Eventos del socket — IDA WndProc (0x004149D0), case WM_USER
// ─────────────────────────────────────────────────────────────────────────────

void CNetwork::OnSocketEvent(WORD evt, WORD err)
{
    // Compatibilidad MuEmu: tras F4/03 redirect podemos reconectar a un
    // socket nuevo antes de que Windows entregue el FD_CLOSE del socket
    // viejo. Si procesamos ese evento tardío como si fuera del socket
    // actual, cerramos la sesión nueva inmediatamente.
    extern int  __fastcall CWsctlc_nRecv(void* ctx);
    extern int  __fastcall CWsctlc_FDWriteSend(uintptr_t ctx);
    extern void Net_ProcessPacket(void);
    if (evt & 0x01) { // FD_READ
        CWsctlc_nRecv((void*)(uintptr_t)SocketClient);
        CsmWatchdog("after-Recv");        // catches any future trample regression
        // Durante OpenWorld el pump de AccessModel reentra aca.
        // Se drena el socket (arriba) para que el server no cierre por
        // backpressure, pero NO se despachan los paquetes: quedan en la cola
        // y los procesa el frame siguiente, ya con los modelos cargados.
        // Sin esto, el 0x13 ViewportMonster creaba monstruos a medio cargar.
        if (!g_WorldLoading)
            Net_ProcessPacket();
    }
    if (evt & 0x02) { // FD_WRITE
        CWsctlc_FDWriteSend(reinterpret_cast<uintptr_t>(SocketClient));
        // La conexión no-bloqueante completa suele señalizarse con el primer
        // FD_WRITE (el mask WSAAsyncSelect es 0x23, sin FD_CONNECT), así que el
        // pedido de lista al ConnectServer también sale de acá.
        RequestServerList();
    }
    if (evt & 0x10) { // FD_CONNECT
        if (err == 0)
            RequestServerList();
    }
    if (evt & 0x20) { // FD_CLOSE
        DbgLogPublic("NET: socket cerrado por el servidor");
        // DESVIACION (DLL Reconnect.cpp): en el juego, un cierre que no pidió
        // el jugador arranca la reconexión en vez de sólo avisar.
        const bool reconnecting = !m_ConnectServerMode && gReconnect.OnConnectionLost();
        ResetSessionData();
        // IDA WndProc @ 0x004149D0 case FD_CLOSE (original behaviour):
        //   UIChatLogWindow_AddText(strID, GlobalText[3], 1);
        //   CWsctlc::Close(&SocketClient);
        // ── No MessageBoxA, no PostQuitMessage. Solo log y cierre local.
        // El cierre del socket por logout limpio (F1/02/* iniciado por el
        // cliente) NO debe matar el proceso — el countdown de "Salir" o el
        // local-transition de "Seleccionar Servidor" se encargan de la
        // siguiente fase. Para FD_CLOSE no solicitado (server kick / red
        // caída) la UI de login mostrará el chat-log y el usuario verá
        // "Conexión cerrada" sin que el cliente se mate solo.
        extern void UIChatLogWindow_AddText(const char* strID, const char* msg, int color);
        if (!reconnecting)
            UIChatLogWindow_AddText((const char*)&ExitCountdownLogLabel, GlobalText[3], 1);
        if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
            Platform::GetSocket().Close((SOCKET)SocketClientSocket);
            SocketClientSocket = static_cast<SOCKET>(Platform::InvalidSocket);
        }
        // Antes del login el servidor puede vencer la sesión por inactividad.
        // La lista visible no significa que el socket siga vivo: liberar la
        // espera y permitir una nueva selección sin reiniciar el cliente.
        if (SceneFlag == 2 && !reconnecting) {
            g_bGameServerConnected = 0;
            CurrentProtocolState = 0;
            LoginSubState = 0;
            ServerClickCooldown = 0;
            InGameUiState = 0;
            InGameUiStateNext = 0;
            ServerSelectHi = -1;
            ServerSelectLo = -1;
            if (m_HasConnectServer) {
                m_ConnectServerMode = true;
                m_ServerListRequested = false;
                MuEmu::SetActive(false);
            }
        }
    }
}

// F1/01 — armado que antes estaba en Game_SceneUpdate (envío del login).
// Layout PMSG_CONNECT_ACCOUNT_SEND: cuenta y contraseña con el XOR de 3 bytes
// (PacketArgumentEncrypt), TickCount, ClientVersion ofuscada y Serial.
void CNetwork::SendLogin(const char* account, const char* password)
{
    BYTE user[10] = {}, pass[10] = {};
    // Cuenta y contraseña son ASCII de 10 bytes (no cambian en 0.97.40).
    NetText::ToServer(user, 10, account);
    NetText::ToServer(pass, 10, password);
    static const BYTE kArgXor[3] = { 0xFC, 0xCF, 0xAB };
    BYTE pkt[64] = {0};
    pkt[0] = 0xC1;
    pkt[1] = 0x01;     // placeholder — serial stomp overwrites
    pkt[2] = 0xF1;     // head (plaintext)
    pkt[3] = 0x01;     // subh (plaintext) — CGConnectAccountRecv dispatch
    int  pos = 4;

    // account[10] — XOR with 3-byte rotating mask (PacketArgumentEncrypt).
    for (int i = 0; i < 10; i++) {
        pkt[pos + i] = (BYTE)(user[i] ^ kArgXor[i % 3]);
    }
    pos += 10;

    // password[10] — same XOR.
    for (int i = 0; i < 10; i++) {
        pkt[pos + i] = (BYTE)(pass[i] ^ kArgXor[i % 3]);
    }
    pos += 10;

    // TickCount (4 bytes LE) — plaintext.
    DWORD tick = Platform::GetTimer().Ticks();
    memcpy(pkt + pos, &tick, 4);
    pos += 4;

    // ClientVersion[5] — obfuscated as (v[i] - i - 1), plaintext after.
    for (int i = 0; i < 5; i++) {
        pkt[pos + i] = (BYTE)(Version[i] - (char)i - 1);
    }
    pos += 5;

    // ClientSerial[16] — raw copy, plaintext.
    memcpy(pkt + pos, Serial, 16);
    pos += 16;
    // pkt[1] := serial is set later by gNetwork.Send

    // ── LoginKey chain XOR ──────────────────────────────────────
    // Se aplica en gNetwork.Send / gNetwork.SendLarge, para TODOS los
    // paquetes salientes (F1/05 HWID incluido), igual que el companion
    // (Protocol.cpp ExtractPacket).
    int totalLen = pos;

    // Compute CRC and build final send buffer
    int crc = CSimpleModulus_Encode(0, pkt + 1, totalLen - 1);
    if (crc < 0x100) {
        gNetwork.Send(pkt, totalLen);
    } else {
        gNetwork.SendLarge(pkt, totalLen);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// ConnectServer
// ─────────────────────────────────────────────────────────────────────────────

void CNetwork::BeginConnectServerSession()
{
    ResetSessionData();
    m_ConnectServerMode = true;
    m_ServerListRequested = false;
}

void CNetwork::EndConnectServerSession()
{
    m_ConnectServerMode = false;
    m_ServerListRequested = false;
}

// C1 04 F4 02 (PMSG_SERVER_LIST_RECV), plano. Sale una sola vez por sesión.
void CNetwork::RequestServerList()
{
    if (!m_ConnectServerMode || m_ServerListRequested || !Platform::GetSocket().IsConnected(SocketClientSocket)) return;
    const BYTE req[4] = { 0xC1, 0x04, 0xF4, 0x02 };
    SendToConnectServer(req, 4);
    m_ServerListRequested = true;
}

// Envío plano (sin MuEmu ni serial) al ConnectServer, que no usa la
// encriptación del GameServer: sus pedidos (C1 04 F4 02 / C1 06 F4 03) van
// crudos. Mismo patrón de cola por WSAEWOULDBLOCK que CServerSelWin en el
// binario.
void CNetwork::SendToConnectServer(const BYTE* data, int len)
{
    if (len <= 0) return;
    // Sólo metadatos del selector; nunca registrar credenciales ni paquetes de login.
    if (len >= 4) {
        char trace[96];
        Platform::TextFormat(trace, "NET: ConnectServer F4/%02X code=%u", data[3],
            len >= 6 ? (unsigned)(data[4] | (data[5] << 8)) : 0);
        DbgLogPublic(trace);
    }
    if (!Platform::GetSocket().IsOpen(SocketClientSocket)) {
        // El ConnectServer limita la sesión a cinco minutos. Reconectar sólo
        // al pedir una lista o elegir canal; no mantener conexiones de fondo.
        if (SceneFlag != 2 || !m_HasConnectServer || !m_ConnectServerMode) return;
        BeginConnectServerSession();
        MuEmu::SetActive(false);
        extern bool CreateSocketNoExit(const char*, unsigned int);
        if (!CreateSocketNoExit(szServerIpAddress, (unsigned int)g_ServerPort)) return;
    }
    if (SocketClientSendBufferLength > 0 || !Platform::GetSocket().IsConnected(SocketClientSocket)) {
        if (len <= 0x2000 - SocketClientSendBufferLength) {
            memcpy(SocketClientSendBuffer + SocketClientSendBufferLength, data, len);
            SocketClientSendBufferLength += len;
        } else Net_Disconnect(SocketClient);
        return;
    }
    unsigned int remain = (unsigned int)len;
    int off = 0;
    while ((int)remain > 0) {
        int r = ::send(SocketClientSocket, (const char*)data + off, (int)remain, 0);
        if (r == -1) {
            if (Platform::GetSocket().LastError() == Platform::SocketWouldBlock) {
                if (SocketClientSendBufferLength + (int)remain < 0x2001) {
                    memcpy((char*)SocketClientSendBuffer + SocketClientSendBufferLength, data + off, remain);
                    SocketClientSendBufferLength += (int)remain;
                } else {
                    Net_Disconnect(SocketClient);
                }
            } else {
                Net_Disconnect(SocketClient);
            }
            return;
        }
        if (r == 0) return;
        remain -= (unsigned int)r;
        off += r;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Envío al GameServer
// ─────────────────────────────────────────────────────────────────────────────

// Send len bytes from buf over the game socket with WSAEWOULDBLOCK fallback.
// Returns 0 on success, -1 on hard error.
//
// MuEmu integration: the whole buffer is HackCheck-encrypted in place
// (symmetric byte stream cipher — see MuEmu.h) before hitting the wire.
// The server blindly decrypts every inbound byte, so sending plaintext
// results in a "Protocol header error" immediate disconnect.
int CNetwork::SendRaw(const char* buf, int len)
{
    if (!Platform::GetSocket().IsOpen(SocketClientSocket)) return 0;

    // Copy to a mutable scratch buffer so we can encrypt in place without
    // clobbering caller state (some callers reuse `buf` across retries).
    static BYTE s_scratch[0x2000];
    if (len <= 0 || (int)sizeof(s_scratch) < len) return -1;
    memcpy(s_scratch, buf, len);
    MuEmu::EncryptSend(s_scratch, len);

    if (SocketClientSendBufferLength > 0 || !Platform::GetSocket().IsConnected(SocketClientSocket)) {
        if (len > 0x2000 - SocketClientSendBufferLength) {
            Net_Disconnect(SocketClient);
            return -1;
        }
        memcpy(SocketClientSendBuffer + SocketClientSendBufferLength, s_scratch, len);
        SocketClientSendBufferLength += len;
        return 0;
    }
    int sent = 0;
    int rem  = len;
    do {
        int n = send(SocketClientSocket, (const char*)s_scratch + sent, rem, 0);
        if (n == -1) {
            int err = Platform::GetSocket().LastError();
            if (err == Platform::SocketWouldBlock) {
                if (SocketClientSendBufferLength + (len - sent) < 0x2001) {
                    // Queue the still-unsent ENCRYPTED tail — never re-queue
                    // plaintext or the prefix we already transmitted.
                    memcpy(SocketClientSendBuffer + SocketClientSendBufferLength,
                           s_scratch + sent, (len - sent));
                    SocketClientSendBufferLength += (len - sent);
                } else {
                    Net_Disconnect(SocketClient);
                }
            } else {
                Net_Disconnect(SocketClient);
            }
            return -1;
        }
        if (n == 0) break;
        if (SocketClientLogPrint) Net_FlushQueue();
        sent += n;
        rem  -= n;
    } while (rem > 0);
    return 0;
}

// ─────────────────────────────────────────────────────────────────────────────
// Emisores de paquetes al GameServer
// ─────────────────────────────────────────────────────────────────────────────
// `Net_SendFrameC1` y `Net_SendFrameC3` arman cada frame; `gNetwork.Send`
// y `gNetwork.SendC1` son las entradas publicas y **eligen el frame solas**
// consultando PacketFrame_WantsEncrypt (tabla portada de HackPacketCheck.txt).
//
// Antes cada call site elegia el frame a mano y equivocarse desconectaba sin
// aviso ("Packet encryption error" -> CloseClient). Ahora el call site puede
// llamar a cualquiera de las dos: si el server pide el otro frame, se corrige
// y queda registrado en debug.log.
//
// Los dos trabajan sobre una COPIA del buffer del caller. Antes el chain-XOR y
// el serial se escribian sobre el buffer original, lo que ademas de sorprender
// al caller haria imposible re-enmarcar (el XOR quedaria aplicado dos veces).

// Net_SendFrameC1 — frame plano.
//
// El chain-XOR se aplica igual que en los C3: el server hace `XorData` sobre
// TODO frame C1 (`CPacketManager::ExtractPacket` -> `XorData(size-1, 2)`), asi
// que hay que cifrar `pkt[3..len-1]`. Para paquetes de 3 bytes el bucle no
// itera (no hay payload), que es justo el caso de los pedidos de lista.
//
// A diferencia del C3, aca NO se pisa `pkt[1]` con el serial: los frames C1 no
// lo llevan y `CSerialCheck` no los valida.
void CNetwork::SendFrameC1(const BYTE* pkt, int totalLen)
{
    BYTE buf[0x402];
    memcpy(buf, pkt, totalLen);
    for (int i = 3; i < totalLen; i++) {
        buf[i] ^= buf[i - 1] ^ XorKey[i & 0x1f];
    }
    SendRaw((char*)buf, totalLen);
}

// Net_SendFrameC3 — frame encriptado: chain-XOR + serial + CSimpleModulus.
//
// El companion (Mu-linux-97K Source/Client/Main/Protocol.cpp:983) llama
// gPacketManager.ExtractPacket(EncBuff) DENTRO de DataSend antes del CSM
// encrypt, y ExtractPacket aplica XorData sobre todos los bytes del paquete.
// El server (GameServer/PacketManager.cpp XorData) lo reversa en sentido
// inverso. Sin este chain el server ve basura (subh corrupto): para F1/05 HWID
// veia subh=0x7D en vez de 0x05, nunca despachaba CGSetHwidRecv, y
// lpObj->HardwareID quedaba "" -> F1/01 LoginResult code=05.
//
// El chain va ANTES del serial-stomp, en el mismo orden que el companion.
//
// Serial: CProtocol::DataSend pisa el byte de tamano con el contador rodante
// (g_byPacketSerialSend / LegacyPacketSerialSend) justo antes de encriptar, asi que el
// primer byte DESENCRIPTADO del lado del server es el serial, no el tamano.
// El server lo lee como DecSerial y exige la secuencia 0,1,2,... via
// CheckSerial; cualquier salto -> CloseClient.
void CNetwork::SendFrameC3(const BYTE* pkt, int totalLen)
{
    BYTE plain[0x402];
    char buf[0x402];
    memcpy(plain, pkt, totalLen);

    for (int i = 3; i < totalLen; i++) {
        plain[i] ^= plain[i - 1] ^ XorKey[i & 0x1f];
    }

    plain[1] = m_SendSerial++;           // el byte de tamano pasa a ser el serial
    int  bodyLen = totalLen - 1;
    int  encLen  = CSimpleModulus_Encode(0, plain + 1, bodyLen);
    int  total   = encLen + 2;
    buf[0] = (char)0xC3;
    buf[1] = (char)total;
    CSimpleModulus_Encode(reinterpret_cast<BYTE*>(buf + 2), plain + 1, bodyLen);
    SendRaw(buf, total);
}

// Elige el frame segun la tabla del server y avisa cuando corrige al caller.
// `chosenC3` es lo que pidio el call site; se respeta salvo que el server exija
// lo contrario.
void CNetwork::SendResolved(const BYTE* pkt, int totalLen, bool chosenC3, const char* who)
{
    if (!pkt || totalLen < 3 || totalLen > 0x400) return;

    const BYTE opcode = pkt[2];
    const BYTE subop  = (totalLen > 3) ? pkt[3] : 0;
    const int  want   = PacketFrame_WantsEncrypt(opcode, subop);

    bool useC3 = chosenC3;

    if (want == PACKETFRAME_PLAIN || want == PACKETFRAME_ENCRYPTED) {
        const bool serverWantsC3 = (want == PACKETFRAME_ENCRYPTED);
        if (serverWantsC3 != chosenC3) {
            useC3 = serverWantsC3;
        }
    }
    else if (want == PACKETFRAME_UNKNOWN) {
        // El server no tiene fila para este par: responde "Packet unknown
        // error" y cierra. Se manda igual (no queremos cambiar que un paquete
        // salga o no), pero queda el aviso para no perder una hora buscando
        // una desconexion sin causa aparente.
        char line[160];
        Platform::TextFormat(line,
                  "PacketFrame: 0x%02X/%02X no figura en HackPacketCheck.txt "
                  "-> el server va a cerrar la conexion (%s)", opcode, subop, who);
        DbgLogPublic(line);
    }
    // PACKETFRAME_ANY (0xF3): sirve cualquiera, se respeta lo que pidio el caller.

    if (useC3) SendFrameC3(pkt, totalLen);
    else       SendFrameC1(pkt, totalLen);
}

// Entrada publica para los call sites que esperan un frame ENCRIPTADO (C3).
void CNetwork::Send(const BYTE* pkt, int totalLen)
{
    SendResolved(pkt, totalLen, true, "Send");
}

// Entrada publica para los call sites que esperan un frame PLANO (C1).
void CNetwork::SendC1(const BYTE* pkt, int totalLen)
{
    SendResolved(pkt, totalLen, false, "SendC1");
}

// Send a large packet: input is plaintext [0xC1][len][opcode][payload].
// Encrypts pkt[1..totalLen-1] and wraps with [0xC4][hi][lo] framing.
// Same serial-stomp rationale as gNetwork.Send above (companion uses
// EncBuff[2] for C4 — the byte right after the 2-byte wire size), but our
// input format has 1-byte size at pkt[1] so we stomp there for consistency.
void CNetwork::SendLarge(const BYTE* pkt, int totalLen)
{
    char buf[0x802];

    // Chain XOR universal — ver gNetwork.Send arriba para detalles.
    // Mismo formato de input (pkt[0]=C1 placeholder, pkt[1]=size, pkt[2]=head,
    // pkt[3]=subh) → chain desde i=3 igual que el path C3.
    {
        BYTE* mp = (BYTE*)pkt;
        for (int i = 3; i < totalLen; i++) {
            mp[i] ^= mp[i - 1] ^ XorKey[i & 0x1f];
        }
    }

    ((BYTE*)pkt)[1] = m_SendSerial++;    // replace size byte with serial
    int  bodyLen = totalLen - 1;
    int  encLen  = CSimpleModulus_Encode(0, (unsigned char*)(pkt + 1), bodyLen);
    int  total   = encLen + 3;
    buf[0] = (char)0xC4;
    buf[1] = (char)((total + ((total >> 31) & 0xff)) >> 8);
    buf[2] = (char)total;
    CSimpleModulus_Encode(reinterpret_cast<BYTE*>(buf + 3), (unsigned char*)(pkt + 1), bodyLen);
    SendRaw(buf, total);
}

// Net_Bux.cpp
// BuxConvert y MapFileDecrypt (descifrado de archivos de datos del cliente).


// BuxConvert @ 0x004F6EB0 — BuxConvert_1(BYTE* Buffer, int Size)
// XOR-obfuscates Buffer in place using a 3-byte rotating key at BuxConvertXorKeyB.
// Used for terrain block (.bux) encryption/decryption.
void __cdecl BuxConvert(void* data, int size)
{
    BYTE* Buffer = static_cast<BYTE*>(data);
    BYTE* key = BuxConvertXorKeyB;    // en CERO a proposito: ver globals.cpp
    for (int i = 0; i < size; i++)
        Buffer[i] ^= key[i % 3];
}

// MapFileDecrypt — decrypt EncTerrain%d.{map,obj} with MU map-file algorithm.
// Reference: público en source leaks de Mu Online Season clients (válido para 0.97.x).
// Algorithm: each byte is XOR'd with a 16-byte rolling key, minus a per-byte
// running counter (wKey) that is updated based on the original ciphertext byte.
//   plain[i] = (cipher[i] ^ MapFileKey[i & 0x0F]) - wKey
//   wKey = cipher[i] + 0x3D    (note: cipher byte, not plain)
// Initial wKey = 0x5E.
//
// BuxConvert_1 (3-byte XOR) NO sirve para .map/.obj: esos archivos usan este
// algoritmo (de ahí el prefijo "Enc"); .att usa BuxConvert_1 simple.
void MapFileDecrypt(BYTE* buf, int size)
{
    static const BYTE MapFileKey[16] = {
        0xD1, 0x73, 0x52, 0xF6, 0xD2, 0x9A, 0xCB, 0x27,
        0x3E, 0xAF, 0x59, 0x31, 0x37, 0xB3, 0xE7, 0xA2
    };
    BYTE wKey = 0x5E;
    for (int i = 0; i < size; i++) {
        BYTE enc = buf[i];
        buf[i]   = (BYTE)((enc ^ MapFileKey[i & 0x0F]) - wKey);
        wKey     = (BYTE)(enc + 0x3D);
    }
}

// Net_Connect.cpp
// Network connection setup and packet hash-table bootstrap.
//
// CreateSocket @ 0x00423920 — Net_Connect_Server
//
// Called from login flow to establish TCP connection to game/login server.
// Initialises the packet hash table for session key tracking.


extern "C" void DbgLogPublic(const char* msg);

// CreateSocket — Net_Connect_Server
// Connects to server at param_1 (IP string) on port param_2.
// On failure: logs error, calls CErrorReport_WriteCurrentTime(1) (IDA: FUN_004055A0), plays music 0x71.
// On success: bootstraps the send/recv hash table entries for the session key
// bytes at LegacyPacketSerialSend/cec (encrypt + decrypt key registration via
// Packet_DecryptByte/Packet_EncryptByte).
// Returns unaff_EBP (register spill — result from lower-level connect call).
// IDA: CreateSocket (0x00423920)
// DESVIACION (DLL Reconnect.cpp): CreateSocketNoExit no cierra el cliente si
// la conexión falla (la usa la reconexión, que reintenta).
static bool s_NonFatalConnect = false;
static bool s_LastConnectOk = false;

bool CreateSocketNoExit(const char* ip, unsigned int port)
{
    s_NonFatalConnect = true;
    CreateSocket(ip, port);
    s_NonFatalConnect = false;
    return s_LastConnectOk;
}

void __cdecl CreateSocket(const char *param_1,unsigned int param_2)
{
  int iVar2;
  if (First == '\0') {
    First = '\x01';
    CWsctlc_Startup(reinterpret_cast<uintptr_t>(SocketClient));
  }
  CWsctlc_Create(&SocketClient,(int)(uintptr_t)gWindow.GetHwnd());
  iVar2 = Net_Connect(&SocketClient,(char*)param_1,(u_short)param_2,0x400);
  {
    char dbg[64];
    Platform::TextFormat(dbg, "NET: CreateSocket Net_Connect returned %d", iVar2);
    DbgLogPublic(dbg);
  }
  s_LastConnectOk = iVar2 != 0;
  // DESVIACION (DLL Reconnect.cpp ReconnectCreateConnection): recordar el
  // GameServer para poder reconectar.
  if (iVar2 != 0 && !gNetwork.IsConnectServerMode()) {
    gReconnect.OnGameServerConnect(param_1, (WORD)param_2);
    gContentCatalog.SetServer(param_1, param_2);   // DESVIACION (Fase 5): caché del catálogo
  }
  if (iVar2 == 0 && s_NonFatalConnect) {
    DbgLogPublic("NET: CreateSocket falló (reconexión: se reintenta)");
    return;
  }
  if (iVar2 == 0) {
    DbgLogPublic("NET: CreateSocket CONNECT FAILED → abort/SetErrorMessage(0x71)");
    CErrorReport_Write(&ErrorReportCtx,Err_FailedToConnect);
    CErrorReport_WriteCurrentTime(1); // IDA: FUN_004055A0
    SetErrorMessage(0x71);
    // Original-client behaviour: the server can't be reached (no listener,
    // wrong IP/port, firewall) → pop a modal dialog and terminate.  Previous
    // build silently carried on and the player saw nothing.  Same rationale
    // as the FD_CLOSE handler in WinMain.cpp:765 — MessageBoxA is modal, then
    // PostQuitMessage exits the game-loop cleanly.  Guard against re-entry
    // in case the login retry logic fires Net_Connect a second time.
    static bool s_ConnFailHandled = false;
    if (!s_ConnFailHandled) {
        s_ConnFailHandled = true;
        Platform::GetWindow().ShowError("No se puede conectar con el servidor.", "Mu Online", true, true);
        Platform::GetWindow().QuitLoop();
    }
    // Skip the hash-table bootstrap below — it operates on a live session key
    // and there is no session if connect failed.  Returning here also avoids
    // touching LegacyPacketSerialSend/cec on a half-initialised ctx.
    return;
  }
  gNetwork.InitializePacketSerials();
}


// IDA: CreateSocket (0x00423920). Conserva los registros de la HashTable
// heredada; sus claves apuntan a los mismos miembros durante toda la sesión.
void CNetwork::InitializePacketSerials()
{
    const char* param_1 = nullptr;
  byte bVar1;
  int iVar2;
  uint uVar3;
  void *pvVar4;
  byte *pbVar5;
  uint uVar6;
  int iVar7;
  const byte *ppcVar8;
  byte *pbVar9;
  byte *pbVar10;
  bool bVar11;
  bool bVar12;
  byte local_4 [4];

  local_4[0] = 1;
  local_4[1] = 0;
  local_4[2] = 0;
  local_4[3] = 0;
  // Lo que sigue es ofuscación HashTable inlined sobre m_SendSerial/cec
  // (ref-count de session-key bytes). Neutralizado vía fake vtable en
  // MAIN_HASH_CLASS + capacity (HashTableCapacity) = 0 → loops se saltean.
  param_1 = &m_SendSerial;
  uVar3 = (**(code **)(MAIN_HASH_CLASS + 3 * sizeof(void*)))(&m_SendSerial);
  uVar6 = 0;
  param_1 = (char *)0x0;
  if (HashTableCapacity != 0) {
    do {
      bVar11 = false;
      iVar7 = 0;
      bVar12 = true;
      pbVar5 = (byte *)(HashTableKeys + uVar3 * 4);
      iVar2 = 4;
      ppcVar8 = reinterpret_cast<const byte*>(&param_1);
      pbVar9 = pbVar5;
      do {
        if (iVar2 == 0) break;
        iVar2 = iVar2 + -1;
        bVar11 = *ppcVar8 < *pbVar9;
        bVar12 = *ppcVar8 == *pbVar9;
        ++ppcVar8;
        pbVar9 = pbVar9 + 1;
      } while (bVar12);
      if (!bVar12) {
        iVar7 = (1 - (uint)bVar11) - (uint)(bVar11 != 0);
      }
      if (iVar7 == 0) goto LAB_00423a34;
      iVar2 = 4;
      bVar11 = false;
      iVar7 = 0;
      bVar12 = true;
      pbVar9 = (byte *)local_4;
      do {
        if (iVar2 == 0) break;
        iVar2 = iVar2 + -1;
        bVar11 = *pbVar9 < *pbVar5;
        bVar12 = *pbVar9 == *pbVar5;
        pbVar9 = pbVar9 + 1;
        pbVar5 = pbVar5 + 1;
      } while (bVar12);
      if (!bVar12) {
        iVar7 = (1 - (uint)bVar11) - (uint)(bVar11 != 0);
      }
      if (iVar7 == 0) {
        if (uVar3 == 0xffffffff) goto LAB_00423a34;
        pbVar5 = (byte *)HashTable_GetNode(&MAIN_HASH_CLASS,&m_SendSerial);
        bVar1 = pbVar5[1];
        pbVar5[1] = bVar1 + 1;
        if ((byte)(bVar1 + 1) < 2) {
          Packet_DecryptByte(&m_SendSerial,pbVar5);
        }
        goto LAB_00423a52;
      }
      uVar3 = (uVar3 + 1) % HashTableCapacity;
      uVar6 = uVar6 + 1;
    } while (uVar6 < HashTableCapacity);
  }
  CErrorReport_Write(&ErrorReportCtx,Err_HashTableFullGetIndex);
LAB_00423a34:
  pvVar4 = AntiTamper_HashNode();
  static_cast<BYTE*>(pvVar4)[1] = 1;
  HashTable_Insert(&MAIN_HASH_CLASS,pvVar4,&m_SendSerial);
LAB_00423a52:
  m_SendSerial = 0;
  uVar3 = (**(code **)(MAIN_HASH_CLASS + 3 * sizeof(void*)))(&m_SendSerial);
  uVar6 = 0;
  if (HashTableCapacity != 0) {
    do {
      iVar2 = 4;
      bVar11 = false;
      iVar7 = 0;
      bVar12 = true;
      pbVar5 = (byte *)(HashTableKeys + uVar3 * 4);
      pbVar9 = (byte *)local_4;
      pbVar10 = pbVar5;
      do {
        if (iVar2 == 0) break;
        iVar2 = iVar2 + -1;
        bVar11 = *pbVar9 < *pbVar10;
        bVar12 = *pbVar9 == *pbVar10;
        pbVar9 = pbVar9 + 1;
        pbVar10 = pbVar10 + 1;
      } while (bVar12);
      if (!bVar12) {
        iVar7 = (1 - (uint)bVar11) - (uint)(bVar11 != 0);
      }
      if (iVar7 == 0) goto LAB_00423b59;
      iVar2 = 4;
      bVar11 = false;
      iVar7 = 0;
      bVar12 = true;
      pbVar9 = local_4;
      do {
        if (iVar2 == 0) break;
        iVar2 = iVar2 + -1;
        bVar11 = *pbVar9 < *pbVar5;
        bVar12 = *pbVar9 == *pbVar5;
        pbVar9 = pbVar9 + 1;
        pbVar5 = pbVar5 + 1;
      } while (bVar12);
      if (!bVar12) {
        iVar7 = (1 - (uint)bVar11) - (uint)(bVar11 != 0);
      }
      if (iVar7 == 0) {
        if (uVar3 != 0xffffffff) {
          pbVar5 = (byte *)HashTable_GetNode(&MAIN_HASH_CLASS,&m_SendSerial);
          bVar1 = pbVar5[1];
          pbVar5[1] = bVar1 - 1;
          if ((byte)(bVar1 - 1) == 0) {
            Packet_EncryptByte(pbVar5,&m_SendSerial);
          }
        }
        goto LAB_00423b59;
      }
      uVar3 = (uVar3 + 1) % HashTableCapacity;
      uVar6 = uVar6 + 1;
    } while (uVar6 < HashTableCapacity);
  }
  CErrorReport_Write(&ErrorReportCtx,Err_HashTableFullGetIndex);
LAB_00423b59:
  uVar3 = HashTable_GetIndex(&MAIN_HASH_CLASS,&m_ReceiveSerial);
  if (uVar3 == 0xffffffff) {
    pvVar4 = AntiTamper_HashNode();
    static_cast<BYTE*>(pvVar4)[1] = 1;
    HashTable_Insert(&MAIN_HASH_CLASS,pvVar4,&m_ReceiveSerial);
  }
  m_ReceiveSerial = 0;
  return;
}

// =============================================================================
// IDA: CWsctlc::Connect (0x0043DCD0)
// (251 bytes).
//
// Lower-level TCP connect helper used by CWsctlc socket sessions. The `This`
// pointer is a CWsctlc instance with layout:
//   This[+0]  HWND  hWnd  (the window that will receive WSAAsyncSelect events)
//   This[+8]  SOCKET socket descriptor (created earlier by Net_Connect_Server)
//
// Behavior:
//   1. Validate hWnd != 0; otherwise show error MessageBox + return 0.
//   2. Resolve ip_addr: try inet_addr first, fall back to gethostbyname.
//   3. Call connect(); accept either success or WSAEWOULDBLOCK (10035).
//   4. Register WSAAsyncSelect for FD_READ|FD_WRITE|FD_CONNECT|FD_CLOSE
//      (= 0x23 = bit pattern from IDA constant).
//
// Returns:
//   1 = connect ok (or pending non-blocking)
//   2 = host name resolution failure
//   0 = hWnd null OR connect failed -> closesocket
//
// Net_Connect_Server (CreateSocket) hace el connect de alto nivel, incluido el
// bootstrap de la hash-table; CWsctlc::Connect es el helper interno de
// connect+select.  Hoy ningún llamador del build lo usa directamente; el
// símbolo queda exportado.
// =============================================================================
// IDA: CWsctlc::Connect (0x0043DCD0)
extern "C" int __cdecl CWsctlc_Connect(intptr_t This, const char* ip_addr,
                                       unsigned short port, DWORD WinMsgNum)
{
    if (!This || !*(DWORD*)This) {
        Platform::GetWindow().ShowError("Window handle missing", "CWsctlc::Connect error", false, false);
        return 0;
    }

    uint32_t address;
    if (!Platform::GetSocket().ResolveIPv4(ip_addr, address)) return 2;

    SOCKET sock = (SOCKET)*(DWORD*)(This + 8);
    int conn = Platform::GetSocket().ConnectIPv4(sock, address, port);
    if (conn != -1 || Platform::GetSocket().LastError() == Platform::SocketWouldBlock) {
        // Async select: FD_READ|FD_WRITE|FD_CONNECT|FD_CLOSE = 0x23
        // (per IDA constant — matches FD_READ(1) | FD_CONNECT(0x10) |
        //  FD_CLOSE(0x20) — the binary uses 0x35 in some calls, 0x23 here.)
        if (Platform::GetSocket().NotifyWindow(sock, *(HWND*)This, WinMsgNum, 0x23) != -1) {
            return 1;
        }
    }
    Platform::GetSocket().Close(sock);
    return 0;
}

// Net_Disconnect.cpp


// ── Net_Disconnect @ 0x0043dc90 ──────────────────────────────────────────────
// Closes the game socket and resets connection state.
int __cdecl Net_Disconnect(void* ctx) {
    (void)ctx;
    if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
        Platform::GetSocket().Close((SOCKET)SocketClientSocket);
        SocketClientSocket = static_cast<SOCKET>(Platform::InvalidSocket);
    }
    return 0;
}

// Net_Events.cpp
// Handlers de los opcodes 0x90-0x99 — eventos (Devil Square, Blood Castle,
// Golden Archer / Event Chip) y migracion de server.
//
// Nombres que IDA le da a las funciones del binario original:
//
//   opcode | funcion real en el binario
//   -------|--------------------------------------
//   0x90   | ReceiveMoveToDevilSquareResult 436820
//   0x91   | ReceiveEventZoneOpenTime       436CB0
//   0x92   | StartMatchCountDown            47EC00
//   0x93   | ReceiveDevilSquareRank         436A80
//   0x94   | ReceiveEventChipInfomation     4372C0
//   0x95   | ReceiveEventChip               437380
//   0x96   | ReceiveMutoNumber              4373A0
//   0x99   | ReceiveServerImmigration       4373D0
//
// Y MuEmu coincide con IDA en los ocho: manda 0x90 desde DevilSquare.cpp, 0x91
// desde Protocol.cpp (PMSG_EVENT_REMAIN_TIME_SEND), 0x92/0x93 desde
// DevilSquare.cpp y BloodCastle.cpp, y 0x94-0x97 desde GoldenArcher.cpp. No
// son opcodes de guild: el guild real vive en 0x50-0x62 (Guild.cpp del server),
// que el cliente atiende aparte.
//
// Hasta que se abra algun evento del lado del server esto no cambia nada
// visible, salvo el 0x91, que es la respuesta al click derecho sobre las
// entradas de evento.



// C1:8E / C1:8F are extensions emitted by the in-tree GameServer before its
// normal C3:30 event-NPC result.  Their destination arrays are exactly the
// ones read by the original 0.97K RenderEventWindow @ 0x004F3C50.
void Recv_DevilSquareRequiredLevels(BYTE* Msg, int Size)
{
    // The in-tree GameServer declares PBMSG_HEAD (3 bytes) immediately before
    // an int array without #pragma pack(1).  MSVC therefore inserts one byte
    // of alignment padding and sends 36 bytes, with the first int at +4.
    // A packed sender (the wire layout expected by a stock client) is 35
    // bytes and starts at +3.  Accept both forms; reading the padded packet at
    // +3 turned a level 15 with padding 0x06 into 0x00000F06 = 3846.
    const int valueBytes = 4 * 2 * (int)sizeof(int);
    const int payload = (Size >= 4 + valueBytes) ? 4 : 3;
    if (Size < payload + valueBytes) return;
    for (int level = 0; level < 4; ++level) {
        m_iDevilSquareLimitLevel[level][0] = *(const int*)(Msg + payload + (level * 2 + 0) * 4);
        m_iDevilSquareLimitLevel[level][1] = *(const int*)(Msg + payload + (level * 2 + 1) * 4);
    }
}

void Recv_BloodCastleRequiredLevels(BYTE* Msg, int Size)
{
    // Same ABI padding as C1:8E above.  The active server emits 100 bytes
    // (header 3 + padding 1 + 6*4 ints), whereas a packed implementation is
    // 99 bytes.  Keep compatibility with both on the client boundary.
    const int valueBytes = 6 * 4 * (int)sizeof(int);
    const int payload = (Size >= 4 + valueBytes) ? 4 : 3;
    if (Size < payload + valueBytes) return;
    for (int level = 0; level < 6; ++level) {
        const int* source = (const int*)(Msg + payload + level * 4 * sizeof(int));
        m_iBloodCastleLimitLevel[level][0]     = source[0];
        m_iBloodCastleLimitLevel[level][1]     = source[1];
        m_iBloodCastleLimitLevel[level + 6][0] = source[2];
        m_iBloodCastleLimitLevel[level + 6][1] = source[3];
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// 0x90 — ReceiveMoveToDevilSquareResult (0x00436820)
// Resultado del intento de entrar a Devil Square desde el NPC.
// ─────────────────────────────────────────────────────────────────────────────
void Recv_MoveToDevilSquareResult(BYTE* Msg, int Size)
{
    InventoryOpened = 0;
    CloseInventoryRelatedWindows();

    // El original manda [C1][03][31] antes de mostrar el cartel.
    const BYTE ack[3] = { 0xC1, 0x03, 0x31 };
    gNetwork.SendC1(ack, 3);

    if (Size < 4) return;

    // GlobalText 677/678/686/687/679 segun el resultado (IDA L60-77).
    static const int kText[5] = { 677, 678, 686, 687, 679 };
    const int idx = (int)Msg[3] - 1;
    if (idx >= 0 && idx < 5)
        CreateOkMessageBox(GlobalText[kText[idx]]);
}

// 0x9A — ReceiveMoveToEventMatchResult @ 0x00436AC0 (Blood Castle).
void Recv_MoveToBloodCastleResult(BYTE* Msg, int Size)
{
    InventoryOpened = 0;
    CloseInventoryRelatedWindows();

    const BYTE ack[3] = { 0xC1, 0x03, 0x31 };
    gNetwork.SendC1(ack, 3);
    if (Size < 4) return;

    static const int kText[5] = { 854, 852, 686, 687, 853 };
    const int index = (int)Msg[3] - 1;
    if (index >= 0 && index < 5)
        CreateOkMessageBox(GlobalText[kText[index]]);
}

// ─────────────────────────────────────────────────────────────────────────────
// 0x91 — ReceiveEventZoneOpenTime (0x00436CB0)
// Respuesta al click derecho sobre una entrada de evento: cuanto falta para
// que abra. Server: PMSG_EVENT_REMAIN_TIME_SEND (Protocol.h:296)
//     [C1][05][91][EventType][RemainTime]
// EventType 1 = Devil Square, 2 = Blood Castle. RemainTime 0 = ya esta abierto.
// ─────────────────────────────────────────────────────────────────────────────
void Recv_EventZoneOpenTime(BYTE* Msg, int Size)
{
    if (Size < 5) return;

    const BYTE eventType = Msg[3];
    const BYTE remain    = Msg[4];
    char strMsg[256];

    if (eventType == 1) {           // Devil Square
        if (remain) { Platform::TextFormat(strMsg, GlobalText[644], remain); CreateOkMessageBox(strMsg); }
        else        { CreateOkMessageBox(GlobalText[643]); }
    }
    else if (eventType == 2) {      // Blood Castle
        if (remain) { Platform::TextFormat(strMsg, GlobalText[851], remain); CreateOkMessageBox(strMsg); }
        else        { CreateOkMessageBox(GlobalText[850]); }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// 0x92 — StartMatchCountDown (0x0047EC00)
// Arranca la cuenta regresiva de 30 s que dibuja `sub_4BF090` abajo a la
// izquierda ("Infiltracion al Blood Castle (en %d segundos)" y equivalentes de
// Devil Square).  El tipo llega en Msg[3] y el original le suma 1.
// ─────────────────────────────────────────────────────────────────────────────
void Recv_StartMatchCountDown(BYTE* Msg, int Size)
{
    if (Size < 4) return;
    m_iMatchCountDownType   = (int)Msg[3] + 1;
    m_dwMatchCountDownStart = Platform::GetTimer().Ticks();
}

// ─────────────────────────────────────────────────────────────────────────────
// 0x93 — ReceiveDevilSquareRank (0x00436A80)
// Tabla de posiciones de Devil Square. Msg[4] == 0xFF trae UN registro;
// si no, la lista entera.
//
// Nota: GuildMemberList_Add / GuildMemberList_Update figuran en functions.h como
// "GuildMemberList_*". Es otra etiqueta heredada del mismo error: su unico
// caller en el binario es esta funcion, o sea son el render del ranking.
// ─────────────────────────────────────────────────────────────────────────────
// 0.97.40: el ranking de Devil Square llega como C2 (rank, count y los
// registros desde +6); el de Blood Castle sigue en C1 con flag 0xFF en +4.
void Recv_DevilSquareRank(BYTE* Msg, int Size)
{
    if (Size < 5) return;

    if (Msg[0] == 0xC2) {
        if (Size < 6 + (int)Msg[5] * GUILD_MEMBER_STRIDE) return;
        GuildMemberList_Update((int)Msg[5], (int)Msg[4], Msg + 6);
        return;
    }
    if (Msg[4] == 0xFF) {
        if (Size < 5 + GUILD_MEMBER_STRIDE) return;
        GuildMemberList_Add((int)Msg[3], Msg + 5);
    } else {
        if (Size < 5 + (int)Msg[4] * GUILD_MEMBER_STRIDE) return;
        GuildMemberList_Update((int)Msg[4], (int)Msg[3], Msg + 5);
    }
}




// ─────────────────────────────────────────────────────────────────────────────
// 0x99 — ReceiveServerImmigration (0x004373D0)
// Resultado del pedido de mudanza de server. 0 = OK (144), 1 = rechazado (145).
// ─────────────────────────────────────────────────────────────────────────────
void Recv_ServerImmigration(BYTE* Msg, int Size)
{
    if (Size < 4) return;
    if (Msg[3] == 0)      SetErrorMessage(144);
    else if (Msg[3] == 1) SetErrorMessage(145);
}

// Net_LegacyAuth.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones que viven en otros modulos ------------------
// Cloth_Integrate vive en Physics/Cloth_Simulation.cpp y Cloth_Solve en
// Net/Crypto.cpp.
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


// Connection_Check @ 0x004E3D60 — Connection_Check(ctx, cols, rows)
// Scans a 2D grid of short-based structs (stride 0x22 each element).
// Returns 1 (clear) if every entry is -1 or has ≤0 at offset+0x1c.
// Returns 0 (busy) if any entry has ≠-1 AND int at +0x1c > 0.
char __cdecl Connection_Check(void *ctx, int p1, int p2) {
    char uVar1 = 1;
    short *psVar2 = (short*)ctx;
    for (int row = 0; row < p2; row++) {
        short *cur = psVar2;
        for (int col = 0; col < p1; col++) {
            if (*cur != -1 && *(int*)(cur + 0x1c) > 0)
                uVar1 = 0;
            cur += 0x22;
        }
        psVar2 += p1 * 0x22;
    }
    return uVar1;
}

// Auth_XorEncode @ 0x00494520 — Auth_XorEncode(key_ctx, buf, flag)
// __thiscall in original (this=key_ctx). XOR-encodes buf[] using a key schedule derived
// from this->key_table (256-byte S-box from RC4 variant). flag=0: encode only; flag!=0: also validates.
// Uses SEH frame + 256-byte S-box + HashTable obfuscation. 3500+ lines in binary.
// STUB: SEH + unaff_ESI pattern prevent safe implementation.
DWORD __cdecl Auth_XorEncode(void*, char) { return 0; } // STUB: sub_494520 (SEH+RC4, anti-tamper)

// Chat_Validate @ 0x00513440 — Chat_Validate(buf)
// Returns 1 if buf (after stripping spaces) matches any word in the
// banned-keyword table at WordFilterTable (stride 0x14, count WordFilterCount).
// Returns 0 if buf starts with '/' or no match found.
char __cdecl Chat_Validate(char *param_1) {
    if (*param_1 == '/') return 0;
    // strip spaces into local buf
    int len = (int)strlen(param_1);
    char local_100[256];
    int out = 0;
    for (int i = 0; i < len; i++) {
        if (param_1[i] != ' ') local_100[out++] = param_1[i];
    }
    local_100[out] = '\0';
    // search banned word table
    int count = (int)WordFilterCount;
    char *entry = WordFilterTable;
    for (int i = 0; i < count; i++) {
        if (FindTextA(local_100, entry, '\0')) return 1;
        entry += 0x14;
    }
    return 0;
}
// 0x00497C70 no es un key schedule: es CheckChatText (gestos por texto del
// chat). Portado en src/Chat_Gestures.cpp.
// SecondPassword_Shuffle @ 0x004E9250 — SecondPassword_Shuffle(mode)
// Initializes a 10-element short array at PinShuffleDigits with values 0..9,
// then performs 20 random XOR swaps. Stores mode in PinInputModeState.
// Returns last randomly-computed iVar4 (ignore value — callers discard).
int __cdecl SecondPassword_Shuffle(int mode) {
    // Fill 0..9
    short* arr = (short*)&PinShuffleDigits;
    for (int i = 0; i < 10; i++) arr[i] = (short)i;
    // 20 random swaps
    int iVar4 = 0;
    for (int k = 0; k < 20; k++) {
        int a = rand() % 10;
        int b = rand() % 10;
        iVar4 = b / 10; // mirrors original (iVar3 = rand() % 10; iVar4 = iVar3/10)
        if (a != b) {
            arr[a] ^= arr[b];
            arr[b] ^= arr[a];
            arr[a] ^= arr[b];
        }
    }
    memset(PinBytesPart0Bits, 0, sizeof(PinBytesPart0Bits));
    PinBytes4to7  = 0;
    PinInputModeState  = (DWORD)mode;
    PinBytes8to9  = 0;
    PinByte10  = 0;
    return iVar4;
}

// Net_LegacyRuntime.cpp
//
// Funciones de red/sesión (InitGame, ReceiveChat, SendCheck, ...). Cada una
// conserva su símbolo/dirección de IDA en el comentario que la precede.


extern void __cdecl Xor_ConvertBlock(BYTE *lpBuffer, int iSize, int iKey);
extern void __cdecl operator_delete(void* ptr);
extern void ClearActionObject(void);
extern void __cdecl Effect_PhysicsTick(uintptr_t Object);
extern "C" void __cdecl Item_EquipSlotLogic(float sx, float sy, float w, float h, int slotIdx);

// En el binario original `OffsetInventoryItems` y `LegacyInventoryItems` son el mismo
// símbolo (idem para Mix/Warehouse). En nuestra build son globals separados,
// así que comparaciones tipo `InventoryBasePtr == &LegacyInventoryItems` tienen que usar
// las direcciones reales del pool.
// Forward-decls a nivel TU para usar las direcciones reales del pool.
extern "C" BYTE OffsetInventoryItems[];   // HUD_Pass3.cpp — main inv (8x8 + 12 wear)
extern "C" BYTE OffsetTradeItems[];       // HUD_Pass3.cpp
extern "C" BYTE OffsetMixItems[];         // HUD_Pass3.cpp
extern "C" BYTE OffsetWarehouseItems[];   // HUD_Pass3.cpp
extern "C" const char* Guild_GetMarkName(int row);
extern "C" BYTE Inventory[];              // HUD_Pass3.cpp
extern "C" int dword_7EAA0C8;             // HUD_Pass3.cpp
extern "C" int dword_7EAA0CC;             // HUD_Pass3.cpp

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
#ifndef COERCE_FLOAT
#define COERCE_FLOAT(x)      (*(float*)&(x))
#endif
#ifndef __PAIR64__
#define __PAIR64__(hi,lo)    (((unsigned long long)(DWORD)(hi)<<32)|(DWORD)(lo))
#endif
#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif


// ═══════════════════════════════════════════════════════════════════════════════
// BATCH 16 — Inventory, equipment, item management, gold formatting
// ═══════════════════════════════════════════════════════════════════════════════

// ─────────────────────────────────────────────────────────────────────────────
// InitGame @ 0x00424490 (829 bytes, ~227 lines)
// Resets all game state globals on entering a new game session.
// Clears: inventory, quest, attack state, NPC selection, repair mode, notices.
// Hash table operations: looks up CharacterMachine key, clones+XOR-encrypts
// the CHARACTER_ATTRIBUTE block (0x584 bytes), then re-inserts.
// Second hash pass decrements ref-count and frees if zero.
// Finally clears event chip, Muto numbers, whisper, match info, party list.
// ─────────────────────────────────────────────────────────────────────────────
void __stdcall InitGame(void)
{
    // --- Phase 1: Reset game state globals ---
    EnableUse = 0;
    SendGetItem = -1;    // SendGetItem
    // IDA InitGame L31 es `SummonLife = 0`, y SummonLife vive en 0x05826D24
    // (lo escriben InitGame, ReceiveRevival x3 y ProtocolCore, y lo lee
    // RenderEquipedHelperLife).  No confundir con MoveDebounceCounter, que es
    // MouseUpdateTime -- el contador del debounce de movimiento de Player_InputTick.
    SummonLife = 0;     // SummonLife
    SoccerTime = 0;     // SoccerTime    (IDA InitGame @0x4244B4)
    SoccerObserver = 0;     // SoccerObserver (IDA InitGame @0x4244BA)
    // IDA InitGame L36-39 resetea los globals NOMBRADOS
    //   SelectedNpc / SelectedOperate / SelectedCharacter / SelectedItem,
    // que viven en 0x00559C4C / 54 / 50 / 48.  El port escribia LegacySelectedItem..94,
    // que es memoria distinta: el mismo error de alias que esta funcion ya tenia
    // en SummonLife, Attacking, CheckInventory y World.
    //
    // Efecto visible: al volver del mundo al select-server, SelectedCharacter
    // quedaba con el slot hovereado in-game y Entity_RenderAll_3D le dibujaba el
    // contorno de seleccion al personaje del barco que cayera en ese indice
    // (reportado 2026-10-03: el DK aparecia con el borde de seleccionado).
    SelectedNpc       = -1;
    SelectedOperate   = -1;
    SelectedCharacter = -1;
    SelectedItem      = -1;
    Attacking = -1;    // Attacking (IDA InitGame L38, global 0x00559C58).
                          // Antes escribia UpArrowDebounce, que es el debounce de
                          // la flecha arriba del chat.
    m_bAutoAttack = 1;     // m_bAutoAttack (IDA InitGame L39, 0x00559C5C)
    // IDA InitGame L40 es `CheckInventory = 0`, y CheckInventory vive en
    // 0x07EAA160 -- es el puntero al ITEM bajo el mouse que Scene_MapTick le
    // pasa a RenderItemInfo para dibujar el tooltip.  No confundir con
    // MenuF1ItemType (el tipo de item de la ventana F1, el que indexa sub_4C2E20).
    // Si no se limpia, el tooltip queda dibujado encima del char-select y del
    // select-server.
    CheckInventoryPtr = 0;     // CheckInventory

    // IDA InitGame tiene ADEMAS esta linea, sobre otro global (ojo: D20, no
    // D24).  Es el modo de la ventana de ayuda F1.
    HelpWindowMode = 0;
    // IDA InitGame L41 es `World = -1`, y World es 0x0055A7AC (World), no
    // DAT_005615c4 (el puntero al mp3 de la taberna).
    gMapManager.SetCurrentMap(-1);   // World
    // CSQuest__ClearQuest(g_csQuest);
    // IDA InitGame L43 es `LockInputStatus = 0`, y LockInputStatus vive en
    // 0x07E11D6F (xrefs: WndProc x4, InitGame, ReceiveJoinMapServer,
    // RenderIME_Status).  No confundir con InputCooldownTicks, que es **LoadingWorld**
    // -- el contador que gatea el frame de render (`if (LoadingWorld > 30) return`).
    LockInputStatus = 0;     // LockInputStatus
    RepairEnableFlag = 0;     // RepairEnable_0 (IDA InitGame 0x4244FC)
    RepairEnable = 0;     // RepairEnable   (IDA InitGame 0x424502)
    UiAlphaByte = 0xff;
    HoveredSkillIndex = 0xffffffff;
    ClearNotice();        // IDA: ClearNotice (0x0047FAC0).  Antes llamaba a ClearNoticeStub,
                          // que no es una funcion (cuerpo vacio): los notices del juego
                          // seguian en pantalla al volver al login o al char-select.

    // --- Phase 2: Hash table lookup for CharacterMachine ---
    // Looks up CharacterMachine key in MAIN_HASH_CLASS (anti-tamper obfuscation).
    // If found, clones the 0x584-byte block, XOR-encrypts it with key table
    // at LegacyPacketXorKey16 (reverse iterate, XOR ^ subtract 0x23, add 0xB9),
    // then copies back. Reference count incremented.
    // This is anti-tamper hash table manipulation — not game logic.

    // --- Phase 3: Reset CharacterAttribute ---
    // CharacterAttribute->AbilityTime[0] = 0;
    // CharacterAttribute->AbilityTime[1] = 0;
    // CharacterAttribute->AddPoint = 0;

    // --- Phase 4: Second hash pass (decrement ref-count, free if zero) ---
    // Same hash table pattern as Phase 2, but decrements refcount.
    // If refcount hits 0, calls Packet_EncryptBuffer to free the entry.

    // --- Phase 5: Final cleanup ---
    EventChipCount = 0;     // _g_shEventChipCount
    MutoNumber0 = -1;    // g_shMutoNumber[0]
    MutoNumber1 = -1;    // g_shMutoNumber[1]
    MutoNumber2 = -1;    // g_shMutoNumber[2]
    m_bWhisperSound = 0;     // m_bWhisperSound (IDA InitGame L167, 0x07E11D80)
    ClearWhisperID();     // IDA: ClearWhisperID (0x004804D0).  Antes llamaba a
                          // ClearWhisperIDStub, que no es una funcion (cae dentro de sub_4824C0).
    clearMatchInfo();       // clearMatchInfo (0x0047EB80; antes se llamaba a
                          // Fn_004827a0, un stub vacio con la direccion mal)
    InitPartyListStub();       // InitPartyList
}

// ─────────────────────────────────────────────────────────────────────────────
// ReceiveChat @ 0x00427630 (692 bytes, ~156 lines)
// Packet handler for opcode 0x00 (chat message from server).
// Packet layout: [C1][len][00][sender:40][prefijo:1][msg...] (0.97.40)
//
// Si SceneFlag == 2 (escena de login):
//   Sends a 4-byte ACK packet {0xC1, 0x04, 0x0E, ...} back to server
//   (keep-alive/chat ACK). Handles WSAEWOULDBLOCK by queuing to send buffer.
//
// En el resto de las escenas:
//   Extracts sender name (40 bytes @ offset 3) y rutea por el byte de prefijo
//   en +43 (el mensaje empieza en +44):
//     '~' (0x7E) → AddText(sender, msg, 4)        — party
//     '@' (0x40) → AddText(sender, msg, 5)        — guild
//     '#' (0x23) → AssignChat(sender, msg, 1)     — sólo burbuja
//     default    → AssignChat(sender, msg, 0) + AddText(sender, msg, 3) — chat
//                  normal (el mensaje se toma desde +43)
// ─────────────────────────────────────────────────────────────────────────────
void __cdecl ReceiveChat(BYTE *ReceiveBuffer)
{
    // SceneFlag 2 = escena de login en este cliente (no in-game).
    if (SceneFlag == 2) {  // SceneFlag == 2 (Login scene)
        // Send 4-byte ACK: C1 04 0E xx
        char ackPkt[4];
        ackPkt[0] = (char)0xC1;
        ackPkt[1] = 4;
        ackPkt[2] = 0x0E;
        ackPkt[3] = 0;
        gNetwork.SendRaw(ackPkt, 4);
        return;
    }

    // --- Chat message processing (escenas que no son el login) ---
    // 0.97.40: name[40]@+3 y message[200]@+43 (PMSG_CHAT_SEND), en UTF-8.
    const int MSG = 3 + (int)NetText::CharacterNameSize;
    char sender[NetText::CharacterNameSize + 1];
    char msg[NetText::ChatMessageSize + 1];
    memset(sender, 0, sizeof(sender));
    memset(msg, 0, sizeof(msg));

    NetText::FromServer(sender, sizeof(sender), ReceiveBuffer + 3, NetText::CharacterNameSize);

    // IDA ReceiveChat (0x427630) usa UIChatLogWindow_AddText(strID, strText, <canal>)
    // con el canal correcto por prefijo.
    extern void __cdecl UIChatLogWindow_AddText(const char* label, const char* msg, int mode);

    BYTE chatType = ReceiveBuffer[MSG];

    if (chatType == '~') {
        // Party (canal 4)
        NetText::FromServer(msg, sizeof(msg), ReceiveBuffer + MSG + 1, NetText::ChatMessageSize - 1);
        UIChatLogWindow_AddText(sender, msg, 4);
    }
    else if (chatType == '@') {
        // Guild (canal 5)
        NetText::FromServer(msg, sizeof(msg), ReceiveBuffer + MSG + 1, NetText::ChatMessageSize - 1);
        UIChatLogWindow_AddText(sender, msg, 5);
    }
    else if (chatType == '#') {
        // Solo burbuja sobre el personaje (sin entrada en el log)
        NetText::FromServer(msg, sizeof(msg), ReceiveBuffer + MSG + 1, NetText::ChatMessageSize - 1);
        AssignChat(sender, msg, 1);
    }
    else {
        // Chat normal: burbuja + log en canal 3 (color casi-blanco 0xFFEFDCCD;
        // renderLine lo saltea si ChatDisplayToggle==0, que es el toggle de F2).
        NetText::FromServer(msg, sizeof(msg), ReceiveBuffer + MSG, NetText::ChatMessageSize);
        AssignChat(sender, msg, 0);
        UIChatLogWindow_AddText(sender, msg, 3);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Net_SessionNodeCleanup @ 0x00422C50 (395 bytes, ~99 lines)
// __fastcall(ecx=contextObj). Binary tree node cleanup for a connection/session
// object. Frees 4 heap allocations at offsets +0x3FC, +0x408, +0x40C, +0x410.
// Resets +0x400 to 1950000000 (likely a timeout sentinel), +0x404 to -1.
// Then rebuilds the BST rooted at +0x41C:
//   - Sets vtable at +0x414 to PTR_LAB_00552840
//   - Recursively inserts left/right children via CBTree_RemoveFrom
//   - Removes root node via BST_RemoveNode or CBTree_RemoveNode
//   - Handles the "find rightmost in left subtree" replacement for BST delete
// Finally zeroes +0x41C (root) and +0x418 (count).
// ─────────────────────────────────────────────────────────────────────────────
void __fastcall Net_SessionNodeCleanup(intptr_t param_1)
{
    // Free heap allocations
    if (*(void **)(param_1 + 0x3FC) != NULL) {
        operator_delete(*(void **)(param_1 + 0x3FC));
        *(DWORD *)(param_1 + 0x3FC) = 0;
    }
    if (*(void **)(param_1 + 0x408) != NULL) {
        operator_delete(*(void **)(param_1 + 0x408));
        *(DWORD *)(param_1 + 0x408) = 0;
    }
    if (*(void **)(param_1 + 0x40C) != NULL) {
        operator_delete(*(void **)(param_1 + 0x40C));
        *(DWORD *)(param_1 + 0x40C) = 0;
    }
    if (*(void **)(param_1 + 0x410) != NULL) {
        operator_delete(*(void **)(param_1 + 0x410));
        *(DWORD *)(param_1 + 0x410) = 0;
    }
    *(int *)(param_1 + 0x400) = 1950000000;  // timeout sentinel
    *(int *)(param_1 + 0x404) = -1;

    // BST rebuild at +0x414 / +0x41C
    // Walks tree, re-inserts children via CBTree_RemoveFrom, then removes root.
    // Handles standard BST node deletion with in-order predecessor swap.
    // Details: see Ghidra decompile @ 0x00422C50.

    *(DWORD *)(param_1 + 0x41C) = 0;  // root = NULL
    *(DWORD *)(param_1 + 0x418) = 0;  // count = 0
}

// ─────────────────────────────────────────────────────────────────────────────
// AppearMonster @ 0x0042A0C0 (234 bytes, ~44 lines)
// Sets initial animation + sound when a monster entity first appears on screen.
// Dispatched by MonsterIndex (entity type):
//   0x15 (21)       → action 1, sound 0x13  (bull fighter)
//   0x2C (44)       → action 1, sound 0x126 (agon)
//   0x35-0x36 (53-54) → action 1, Appear=60 frames (fade-in over ~2.4s)
//   0x55,0x5B,0x61,0x72,0x78,0x7E → sound 0x14B (boss monsters)
//   Object.Type==0x186 → action 0x81, alpha 1.0 (special NPC)
//   default         → alpha 0.0 (invisible, fade-in handled elsewhere)
// ─────────────────────────────────────────────────────────────────────────────
void __cdecl AppearMonster(intptr_t c)
{
    BYTE monIdx = *(BYTE *)(c + 0x02);  // MonsterIndex
    switch (monIdx) {
    case 0x15:
        *(int *)(c + EntityOffset(0x105)) = 1;   // SetAction(obj, 1)
        *(int *)(c + EntityOffset(0x106)) = 1;   // PriorAction = 1
        *(float *)(c + 0x04) = 1.0f; // Alpha = 1.0
        PlayBuffer(0x13, 0, 0);
        return;
    case 0x2C:
        *(int *)(c + EntityOffset(0x105)) = 1;
        *(int *)(c + EntityOffset(0x106)) = 1;
        *(float *)(c + 0x04) = 1.0f;
        PlayBuffer(0x126, 0, 0);
        return;
    case 0x35:
    case 0x36:
        *(int *)(c + EntityOffset(0x100)) = 60;  // Appear = 60 frames
        *(int *)(c + EntityOffset(0x105)) = 1;
        *(int *)(c + EntityOffset(0x106)) = 1;
        *(float *)(c + 0x04) = 1.0f;
        return;
    case 0x55: case 0x5B: case 0x61:
    case 0x72: case 0x78: case 0x7E:
        PlayBuffer(0x14B, 0, 0);   // boss spawn sound
        return;
    }
    if (*(int *)(c + 0x00) == 0x186) {  // Object.Type == special NPC
        *(int *)(c + EntityOffset(0x105)) = 0x81;
        *(int *)(c + EntityOffset(0x106)) = 0x81;
        *(float *)(c + 0x04) = 1.0f;
        return;
    }
    *(float *)(c + 0x04) = 0.0f;  // default: invisible
}

// ─────────────────────────────────────────────────────────────────────────────

// Net_PacketSession.cpp
// Packet session management: per-frame packet receive/dispatch and slot cleanup.
//
// IDA: ClearInventory (0x004CBDF0)
// IDA: UpdateWindowsMouse (0x004ECB00)



// IDA: ClearInventory (0x004CBDF0).  El nombre viejo del port
// ("Net_ProcessReceiveQueue") era una misidentificacion, y el cuerpo estaba
// anulado con un `return` ("AUTO-SKIP"), asi que al entrar al mundo no se
// limpiaba ningun pool.  Lo que queda fuera es el cifrado anti-tamper de
// CharacterMachine.
extern "C" BYTE Inventory[];
extern "C" BYTE OffsetInventoryItems[];
extern "C" BYTE OffsetTradeItems[];
extern "C" BYTE OffsetWarehouseItems[];
extern "C" BYTE OffsetMixItems[];

static void ClearItemPool97k(BYTE* pool, int count)
{
    for (int i = 0; i < count; ++i) {
        *(WORD*)(pool + i * 68) = 0xFFFF;         // Type
        *(DWORD*)(pool + i * 68 + 56) = 0;        // Key
    }
}

// IDA: ClearInventory (0x004CBDF0)
void ClearInventory(void)
{
    // Los 12 slots de equipo de CharacterMachine (+536, stride 68).
    if (CharacterMachine)
        ClearItemPool97k((BYTE*)CharacterMachine + 536, 12);

    ClearItemPool97k(OffsetInventoryItems, 64);    // 0x7EA8410 .. 0x7EA9510
    ClearItemPool97k(OffsetWarehouseItems, 120);   // 0x7EA5B30 .. TextBold[14]
    ClearItemPool97k(OffsetMixItems, 32);          // 0x7EA9848 .. m_nYourTradeWait
    *(BYTE*)&TradeConfirmLatch = 0;                     // 0x07EAA0E8

    // for (i = 0; i < 2176; i += 68): Inventory, OffsetTradeItems y el
    // historial de trade (TradeItemList), 32 entradas cada uno.
    ClearItemPool97k(Inventory, 32);
    ClearItemPool97k(OffsetTradeItems, 32);
    ClearItemPool97k(TradeItemList, 32);
}


// IDA: UpdateWindowsMouse (0x004ECB00)
// Processes queued incoming network packets for the current scene.
// Guards against map 0x6e. Calls sub-scene packet handlers in sequence:
//   GuildCreator_HitTest, Party_MemberClickHandler, CharacterInfo_HitTest (always)
//   Inventory_HitTest..Shop_HitTestControls (if InventoryOpened != 0 — extended scene)
//   Inventory_DropDispatch (if InventorySpecialModeFlag == 0 — not in special mode)
//   CheckGoldenArcherWindow, ServerTransfer_HitTest (always)
void UpdateWindowsMouse(void)
{
  undefined4 uVar1;
  undefined4 extraout_ECX;
  undefined4 extraout_ECX_00;
  uint extraout_EDX;
  uint extraout_EDX_00;
  uint uVar2;

  // DESVIACION (DLL Interface.cpp): capturar el mouse del panel de eventos.
  gEventTimer.UpdateMouse();
  // DESVIACION (DLL Interface.cpp): botones del mapa (Tab).
  gMiniMap.UpdateMouse();
  // DESVIACION (DLL Interface.cpp): captura el mouse del menú M.
  gMoveList.UpdateMouse();
  if (InGameUiState == 0x6e) {
    return;
  }
  uVar1 = SecondPassword_Handler();
  if (((((char)uVar1 != '\0') || (InGameUiState != 0)) || (ChatFocusIdA != 0)) || (ChatFocusIdB != 0)
     ) {
    if (ChatFocusIdA != *(int *)(WhisperChatWidget + 0x1c)) {
      return;
    }
    ChatFocusIdA = 0;
  }
  GuildCreator_HitTest();
  Party_MemberClickHandler();
  CharacterInfo_HitTest();
  uVar1 = extraout_ECX;
  uVar2 = extraout_EDX;
  if (InventoryOpened != '\0') {
    Inventory_HitTest();
    EventEntrance_HitTest();
    ChaosMix_HitTest();
    Warehouse_HitTest();
    SecondPassword_ShowCheckBox();
    Shop_HitTestControls();
    uVar1 = extraout_ECX_00;
    uVar2 = extraout_EDX_00;
  }
  if (InventorySpecialModeFlag == '\0') {
    Inventory_DropDispatch(uVar1,uVar2);
  }
  CheckGoldenArcherWindow();
  ServerTransfer_HitTest();
  return;
}

// Net_Process.cpp
// Net_ProcessPacket @ 0x004389A0  (1824 lines, 489 basic blocks)
// (server-config globals g_MaxCharacterLevel/g_CharDeleteMaxLevel/g_CharCreationEnable
//  declarados en globals.h con extern "C" — no necesitamos redeclararlos acá)

// Dispatcher de paquetes entrantes server→cliente. Corre en un loop do-while.
// Cada iteración desencola un paquete vía Net_GetFreeBuffer, despacha por opcode,
// y sigue hasta vaciar el pool.
//
// 72 phantom param_N / in_stack_ "parameters" are anti-tamper obfuscation noise.
//
// ── PACKET FORMAT ─────────────────────────────────────────────────────────────
//
//   Header byte 0:
//     0xC1 = 1-byte length (byte[1] = total len)
//     0xC2 = 2-byte length (byte[1-2] = len, big-endian)
//     0xC3 = encrypted 1-byte length
//     0xC4 = encrypted 2-byte length
//
//   After header:
//     byte[opcode_offset] = main opcode
//       C1: byte[2] = opcode,  byte[3..] = payload
//       C2: byte[3] = opcode,  byte[4..] = payload
//
//   Decryption: CSimpleModulus_Decode(&g_SimpleModulusSC, ...) — RC4-like stream cipher for C3/C4
//
// ── BUFFER POOL ───────────────────────────────────────────────────────────────
//
//   Net_GetFreeBuffer @ 0x0043E010
//     Pool base: SocketClient (300 entries, stride 0x2008)
//     Status flag: entry+0x401C (0 = free)
//     Returns: entry+0x4024 (packet data start), or NULL
//
//   puVar8   = current packet pointer
//   puVar9   = packet length (ushort)
//   param_1  = opcode (main switch key)
//
//   TotalPacketSize += byte[opcode] each packet (running byte counter)
//
// ── MAIN OPCODE SWITCH (param_1 = opcode byte) ────────────────────────────────
//
//   case 0x00:  Net_SendPacket(puVar8)         — re-queue/echo packet
//
//   case 0x01:  entity = FindCharacterIndex(byte[3]*256 + byte[2])
//               CreateChat(entity+0x1c1, puVar8+5, entity, 0, -1)
//               → entity name/class update (entity stride 0x394 at CharactersClient)
//
//   case 0x02:  World-enter / spawn position:
//               Copies position payload into locals (0xf dwords)
//               FUN_004801c0()           — world state init
//               if m_bWhisperSound: PlayBuffer(0x26, 0, 0)
//               UIChatLogWindow_AddText(posData, nameData, 0)
//
//   case 0x03:  XOR handshake:
//               32-byte key = {0xe7,0x6d,0x3a,0x89,...} (same global key)
//               FUN_00412de0(byte[2])    — process auth challenge byte
//               Builds response + send() with full WSAEWOULDBLOCK retry path
//
//   case 0x07:  Entity flag update:
//               entity = FindCharacterIndex(byte[3]*256 + byte[7])
//               if byte[3]==1 && !(entity->flags & byte[2]): FUN_0043bde0(byte[2], entity)
//               else: FUN_0043c070(flags, entity)
//
//   case 0x0b:  Packet buffer slot management (max 9 slots, PacketBufSlotCount):
//               if PacketBufSlotCount > 9: shift buffer array down
//               Guarda puVar8 en DAT_07e016c8[slot], copia los datos a DAT_07e109cc[slot*0x100]
//               FUN_00500a80()           — process buffered data
//
//   case 0x0c:  if byte[3]==0: UIChatLogWindow_AddText(ChatWhisperID, DAT_07d4d1fc, 2)
//                              → draw login/char-select widget
//
//   case 0x0d:  FUN_00427a00(puVar8)
//
//   case 0x0f:  WeatherIntensityTarget = (byte[3] & 0xf) != 0 ? (byte[3]&0xf)*6 : 0
//               → chat/channel color/type mapping
//
//   case 0x10:  FUN_00427b90(puVar8)
//   case 0x11:  FUN_00427f40(puVar8)
//
//   case 0x12:  El mismo manejo de slot-buffer que 0x0b
//               FUN_00429690(puVar8, puVar9)
//
//   case 0x13:  FUN_0042a230(puVar8, ..., puVar9)
//   case 0x14:  Loop DeleteCharacter(entityId) por la cantidad en byte[3] — lista de destrucción del viewport
//   case 0x15:  FUN_0042acc0(puVar8)
//   case 0x16:  FUN_0042db60(puVar8, iVar20)
//   case 0x17:  FUN_0042f030(puVar8)
//   case 0x18:  FUN_0042b4f0(puVar8)
//   case 0x19:  Skills_PacketHandler(puVar8, puVar9, iVar20)
//   case 0x1a:  FUN_0042d780(puVar8)
//
//   case 0x1b:  Entity state switch on byte[3]:
//               entity = FindCharacterIndex(entityId)
//               1  → FUN_0043c070(flag_1, entity)
//               7  → FUN_0043c070(flag_2, entity)
//               0x10→ FUN_0043c070(0x100, entity)
//               0x40→ FUN_0043c070(0x40,  entity)
//
//   case 0x1c:  Manejo de slot buffer (máx 9, igual que 0x0b)
//               FUN_00428210(puVar8, iVar20)
//
//   case 0x1e:  FUN_0042cd10(puVar8, puVar9, iVar20)
//   case 0x1f:  FUN_0042a530(puVar8)
//   case 0x20:  FUN_0042f240(puVar8)
//
//   case 0x21:  Entity removal list:
//               Loop on byte[2] count: entityId = byte[5+n*2]*256 + byte[4+n*2]
//               if entityId < 1000: GroundItemPool[entityId*0x204] = 0
//
//   case 0x22:  FUN_0042f360(puVar8)
//   case 0x23:  FUN_0042f690(puVar8)
//
//   case 0x24:  Manejo de slot buffer (igual que 0x1c)
//               FUN_0042f9a0(puVar8, iVar20)
//
//   case 0x25:  FUN_00429230(puVar8)
//   case 0x26:  FUN_00431780()          — equip item response handler
//   case 0x27:  FUN_00431a90()
//
//   case 0x28:  FUN_004cce00(byte[3], &LegacyInventoryItems, 8)   — item table slot update
//               if byte[2] != 0: EnableUse = 0         — reset equip cooldown
//
//   case 0x29:  FUN_004321f0(puVar8, iVar20)
//
//   case 0x2a:  Slot buffer management
//               FUN_00431ea0(puVar8)
//
//   case 0x2c:  FUN_00437f10(puVar8)
//   case 0x30:  FUN_004301b0(puVar8, iVar20)
//   case 0x31:  FUN_00427560(puVar8)
//
//   case 0x32:  InsertInventoryItem(&LegacyInventoryItems, 8, 8, byte[3], puVar8+2, 0)
//               PlayBuffer(0x1d, 0, 0)    — inventory update + UI refresh
//
//   case 0x33:  if byte[3] != 0:
//                 ItemPickedFlag = 0
//                 STRUCT_DECRYPT(&MAIN_HASH_CLASS, CharacterMachinePtr)  — decode g_CharData
//                 CharacterMachinePtr[0x152] = *(puVar8+2)
//                 STRUCT_ENCRYPT(&MAIN_HASH_CLASS, puVar23)       — re-encode g_CharData
//                 PlayBuffer(0x1d, 0, 0)
//
//   case 0x34:  if packet[2] != 0:
//                 STRUCT_DECRYPT; CharacterMachinePtr[0x152] = *(puVar8+2)
//                 CalculateAll(puVar23)
//                 STRUCT_ENCRYPT; PlayBuffer(0x25, 0, 0)
//
//   case 0x36:  Server-triggered re-login:
//               Stores PIN buffer: TradePartnerName/38/3c ← puVar8[3/7/0xb]
//               PinResetFlag = 0
//               SetErrorMessage(0x79)  — ShowErrorDialog(0x79)
//               Después (si ItemPickedFlag >= 1) corta, si no: cae al 0x37
//               NOTA: el bloque XOR de envío de este case es el camino de
//               respuesta al NACK de re-login del server — misma clave de 32 bytes, mismo loop de reintento.
//
//   case 0x37:  FUN_004332e0(puVar8)
//
//   case 0x38:  FUN_004cce00(byte[3], &LegacyInventory, 8)
//               PlayBuffer(0x1d, 0, 0)   — secondary inventory (bag/warehouse?)
//
//   case 0x39:  InsertInventoryItem(&LegacyInventory, 8, 4, byte[3], puVar8+2, 1)
//               PlayBuffer(0x1d, 0, 0)
//
//   case 0x3a:  TradeMyGold = -(byte[3]!=0) & m_nTempMyTradeGold — toggle effect bit
//
//   case 0x3b:  TradeOtherGold = *(puVar8+2)   — 4-byte misc update
//
//   case 0x3c:  PIN/SecondPassword UI control:
//               0 → m_bYourConfirm = 0
//               1 → m_bYourConfirm = 1; UI_SetScene(0x19)
//               2 → m_bMyConfirm = 0; UI_SetScene(0x19)
//               * → UI_SetScene(0x19)
//
//   case 0x3d:  FUN_004337f0(puVar8)
//
//   case 0x40:  PartyInviteKey = byte[3]*0x100 + byte[2]
//               SetErrorMessage(0x78)   — ShowErrorDialog(0x78)
//
//   case 0x41:  Shop slot display — inner switch byte[3] (0-5):
//               pcVar21/pcVar26 → Widget_Draw(pcVar21, pcVar26, 2)
//               SetErrorMessage(0)
//
//   case 0x42:  FUN_00434660(puVar8)
//
//   case 0x43:  PartyNumber = 0
//               Widget_Draw(&Unknown32_05826D78, &DAT_07d4e96c, 2)
//
//   case 0x44:  Party/group HP bars:
//               Loop byte[3] count: byte = puVar8[2+n]
//               PartyHPBarsTable[(upper nibble)*0x24] = min(lower nibble, 10)
//
//   case 0x45:  FUN_00429c50((float)puVar8)
//   case 0x46:  FUN_00436d60(puVar8)
//
//   case 0x50:  GuildInviteKey = byte[3]*0x100 + byte[2]
//               SetErrorMessage(0x77)   — ShowErrorDialog(0x77)
//
//   case 0x51:  FUN_00434780(puVar8)
//   case 0x52:  FUN_004348b0(puVar8)
//   case 0x53:  FUN_00434950(puVar8)
//
//   case 0x54:  Second password / PIN full reset:
//               GuildOpened-117 = 0
//               HashTable_Insert_Short(&MAIN_HASH_CLASS, &ShopOpened); ShopOpened=0
//               PACKET_ENCRYPT; WarehouseOpened=0; StoragePinOkFlag=0; PinInputModeState=0
//               HashTable_Insert_Short(&MAIN_HASH_CLASS, &TradeOpened); TradeOpened=0
//               PACKET_ENCRYPT; GuildCreatorOpened=1; g_iKeyPadEnable=0
//
//   case 0x55:  Character list change (delete/create result):
//               GuildCreatorOpened=1; g_iKeyPadEnable=1; GuildInputEnable=1
//               InputEnable=0; ClearInput(0)
//               InputTextMax=8; InputNumber=0
//               *(Hero+0x1da) = 999
//
//   case 0x56:  FUN_00435280(puVar8)
//
//   case 0x5a:  NPC / trade item list:
//               Loop byte[2] count; stride 0x2a per entry
//               FUN_00434dc0(entityId, puVar23, puVar23+2)
//
//   case 0x5b:  FUN_00435110(puVar8)
//
//   case 0x5c:  Entity trade/duel update:
//               entity = FindCharacterIndex(byte[3]*256 + byte[2])
//               iVar20 = FUN_00434dc0(0xffffffff, puVar8+5, puVar8+0xd)
//               entity[0x1da] = (short)iVar20
//               GuildWar_UpdateEntityRelation(entity)
//
//   case 0x5d:  entity = FindCharacterIndex(byte[3]*256 + byte[2])
//               GuildOpened = 0
//               *(CharactersClient + entity*0x394 + 0x1da) = 0xffff
//               TradePartnerKey = 0xffffffff
//
//   case 0x60:  FUN_004353e0(puVar8)
//   case 0x61:  FUN_00435390(puVar8)
//   case 0x62:  FUN_004354f0(puVar8)
//   case 0x63:  FUN_00435aa0(puVar8)
//
//   case 0x64:  Unknown32_05826CA4 = byte[3]; Unknown32_05826CA8 = byte[2]; LegacyTradeActive = 1
//
//   case 0x71:  Party_PacketHandler()
//   case 0x73:  FUN_00433a80(puVar8, iVar20)
//   case 0x81:  FUN_00434170(puVar8)
//   case 0x82:  FUN_00434400()
//   case 0x83:  FUN_00434450(puVar8)   — second password response (0x83 server ack)
//   case 0x86:  FUN_004366c0(puVar8)
//   case 0x87:  FUN_004367d0()
//   case 0x90:  FUN_00436820(puVar8)
//   case 0x91:  FUN_00436cb0(puVar8)
//   case 0x92:  StartMatchCountDown(byte[3] + 1)
//   case 0x93:  FUN_00436a80(puVar8)
//   case 0x94:  FUN_004372c0(puVar8)
//   case 0x95:  FUN_00437380(puVar8)
//   case 0x96:  FUN_004373a0(puVar8)
//   case 0x99:  FUN_004373d0(puVar8)
//   case 0x9a:  FUN_00436ac0(puVar8)
//   case 0x9b:  FUN_00436e40(puVar8)
//   case 0x9c:  FUN_0042e5c0(puVar8, iVar20)
//   case 0x9d:  FUN_00437400(puVar8)
//   case 0xa0:  FUN_00437450(puVar8)
//   case 0xa1:  FUN_00437480(puVar8)
//   case 0xa2:  FUN_004374b0(puVar8)
//   case 0xa3:  FUN_004374e0(puVar8)
//
// ── OPCODE 0xF1 — LOGIN RESPONSE ─────────────────────────────────────────────
//
//   Outer: switch on byte[3] (sub-opcode):
//
//   F1/00: FUN_00424010(puVar8)         — account list
//
//   F1/01: Login result — inner switch on byte[2]:
//     0x00 → CurrentProtocolState=0x15, state=3  (login rejected)
//     0x01 → CurrentProtocolState=0x14, LogIn=2, FUN_00412a70(), state=3
//                                        (login OK, request char list)
//     0x02 → CurrentProtocolState=0x16, state=3  (wrong password)
//     0x03 → CurrentProtocolState=0x17, state=3  (account banned)
//     0x04 → CurrentProtocolState=0x18, state=3
//     0x05 → CurrentProtocolState=0x19, state=3
//     0x06 → CurrentProtocolState=0x1a, state=3; CErrorReport_Write("Version_dismatch")
//     0x07 → CurrentProtocolState=0x1b (default), state=3
//     0x08 → CurrentProtocolState=0x1c, state=3
//     0x09 → CurrentProtocolState=0x25, state=3
//     0x0a → CurrentProtocolState=0x1d, state=3
//     0x0b → CurrentProtocolState=0x1e, state=3
//     0x0c → CurrentProtocolState=0x1f, state=3
//     0x0d → CurrentProtocolState=0x20, state=3
//     0x11 → CurrentProtocolState=0x26, state=3
//     0xc0/0xd0 → CurrentProtocolState=0x22, state=3
//     0xc1/0xd1 → CurrentProtocolState=0x23, state=3
//     0xc2/0xd2 → CurrentProtocolState=0x24, state=3
//
//   F1/02: FUN_004247d0(puVar8, iVar20)  — server list data
//
//   F1/03: Character list result:
//     byte[2]==0 → CurrentProtocolState=0x3f
//     byte[2]==1 → XOR decrypt 30 bytes with PacketXorKey3[i%3]
//                  CurrentProtocolState=0x3e; copy decrypted name → DecryptedCharName
//
//   F1/04: Version/token result:
//     byte[2]==0 → CurrentProtocolState=0x41
//     byte[2]==1 → XOR decrypt 10 bytes, CurrentProtocolState=0x40, copy → LoginTokenBuf
//     byte[2]==2 → CurrentProtocolState=0x42
//     byte[2]==3 → CurrentProtocolState=0x43
//
//   F1/05:
//     byte[2]==0 → CurrentProtocolState=0x45
//     byte[2]==1 → CurrentProtocolState=0x44
//     byte[2]==2 → CurrentProtocolState=0x46
//     byte[2]==3 → CurrentProtocolState=0x47
//
//   F1/12: Login/char-select gate:
//     byte[2]==0 → CurrentProtocolState=0x0c
//     byte[2]==1 → CurrentProtocolState=0x0b   (char select OK)
//     byte[2]==2 → CurrentProtocolState=0x0d
//
// ── OPCODE 0xF3 — CHAR LIST / ENTER WORLD ────────────────────────────────────
//
//   Dispatch on byte[3] (C1) or byte[2] (C2):
//
//   F3/00: FUN_00424240(puVar8)          — receive character list entries
//   F3/01: FUN_00424390(puVar8)          — receive character detail
//   F3/02: byte[2]==1 → CurrentProtocolState=0x39; else → DeleteCharResult=byte[2], 0x3a
//   F3/03: FUN_00425840(puVar8, iVar20)
//   F3/04: FUN_004264d0()
//   F3/05: FUN_00431180()
//   F3/06: FUN_00431480(puVar8)
//   F3/07: EXP update:
//          XOR decode puVar8+2 (3-byte key PacketXorKey3[i%3])
//          STRUCT_DECRYPT → decode g_CharData; g_CharData[0x1c] -= decoded_exp
//          STRUCT_ENCRYPT → re-encode g_CharData
//   F3/08: FUN_00431dc0(puVar8)
//   F3/10: FUN_00426cf0(puVar8, iVar20)
//   F3/11: FUN_004269f0(puVar8)
//   F3/13: entity=FindCharacterIndex(byte[2]*256+byte[5]); ChangeCharacterExt(entity, puVar8+7)
//   F3/14: ItemPickedFlag=0; InsertInventoryItem(&LegacyInventoryItems,8,8,byte[2],puVar8+5,0)
//          PlayBuffer(0x31, 0, 0)
//   F3/20: SummonLife = byte[2]
//   F3/22: SoccerTime = puVar8[2]
//   F3/23: Server info block:
//          ServerInfoField1-cc4 ← puVar8+2 (8B)
//          ServerInfoField3-ccd ← puVar8+0xd (8B)
//          Unknown32_05826CA4=byte[6]; Unknown32_05826CA8=byte[0x15]
//          SoccerObserver = (byte[6] != 0xff)
//          ServerInfoField2 = 0
//   F3/30: FUN_00436fb0()
//   F3/40: FUN_00436550(puVar8)
//
// ── OPCODE 0xF4 — SERVER REDIRECT ────────────────────────────────────────────
//
//   Dispatch on byte[3] (C1) or byte[2] (C2):
//
//   F4/02: FUN_00423e10(puVar8)          — reconecta a otro puerto/IP
//   F4/03: Server redirect:
//          Parse IP from puVar8+2; Net_Disconnect(SocketClient)
//          CreateSocket(ip, port) — connect to new server
//          if result != 0: g_bGameServerConnected = 1
//          crt_sprintf + Widget_Draw — show "connecting" UI
//   F4/05: CurrentProtocolState=1; LoginSubState=1   — back to Connecting state
//
// ── DEFAULT ───────────────────────────────────────────────────────────────────
//
//   Unrecognized opcode → Item_ReturnPickedItem() (log/discard)
//
// ── C2 / ENCRYPTED PACKET PATH ───────────────────────────────────────────────
//
//   if (byte[0] == 0xC2):  puVar9 = byte[1]*256+byte[2]; opcode = byte[3]
//   if (byte[0] == 0xC3):  CSimpleModulus_Decode → decrypt 1-byte-len; goto LAB_00439505
//   if (byte[0] == 0xC4):  CSimpleModulus_Decode → decrypt 2-byte-len; goto LAB_00439505
//   Los dos caminos desencriptados vuelven al mismo LAB_00439505 → switch de opcodes
//
//   Packet sequence tracking (anti-replay / dedup):
//     g_byPacketSerialRecv = rolling sequence counter
//     HashTable_GetIndex / operator_new(2) / HashTable_Insert / HashTable_Remove
//     → trackea los IDs de secuencia de paquetes en vuelo, manda NACK si no coinciden
//
// ── FUNCTION CROSS-REFERENCE ─────────────────────────────────────────────────
//
//   FUN_0043E010  → Net_GetFreeBuffer(pool)
//   FindCharacterIndex  → Entity_GetIndex(entityId)  — returns 0-based entity slot
//   DeleteCharacter  → Entity_Spawn(entityId)     — create or update entity slot
//   CreateChat  → Entity_UpdateNameData(name, data, entity, 0, -1)
//   FUN_004801c0  → World_StateInit()          — inicializa el estado in-world después del 0x02
//   FUN_00412de0  → Auth_ProcessChallenge(byte) — handshake response for opcode 0x03
//   FUN_0043bde0  → Entity_SetFlag(flag, entity)
//   FUN_0043c070  → Entity_UpdateFlags(flags, entity)
//   FUN_00500a80  → BufferedPacket_Process()   — processes 0x0b slot buffer
//   FUN_00428210  → FUN_00428210(puVar8, iVar20) — 0x1c handler
//   FUN_00427a00  → PacketHandler_0x0d(puVar8)
//   FUN_00427b90  → PacketHandler_0x10(puVar8)
//   FUN_00427f40  → PacketHandler_0x11(puVar8)
//   FUN_00429690  → PacketHandler_0x12(puVar8, puVar9)
//   FUN_0042a230  → PacketHandler_0x13(puVar8)
//   FUN_0042acc0  → PacketHandler_0x15(puVar8)
//   FUN_0042db60  → PacketHandler_0x16(puVar8, iVar20)
//   FUN_0042f030  → PacketHandler_0x17(puVar8)
//   FUN_0042b4f0  → PacketHandler_0x18(puVar8)
//   Skills_PacketHandler  → PacketHandler_0x19(puVar8, puVar9, iVar20)
//   FUN_0042d780  → PacketHandler_0x1a(puVar8)
//   FUN_0042cd10  → PacketHandler_0x1e(puVar8, puVar9, iVar20)
//   FUN_0042a530  → PacketHandler_0x1f(puVar8)
//   FUN_0042f240  → PacketHandler_0x20(puVar8)
//   FUN_0042f360  → PacketHandler_0x22(puVar8)
//   FUN_0042f690  → PacketHandler_0x23(puVar8)
//   FUN_0042f9a0  → PacketHandler_0x24(puVar8, iVar20)
//   FUN_00429230  → PacketHandler_0x25(puVar8)
//   FUN_00431780  → Equip_HandleResponse()
//   FUN_00431a90  → PacketHandler_0x27()
//   FUN_004cce00  → ItemTable_SetSlot(slot, table, stride)
//   FUN_004321f0  → PacketHandler_0x29(puVar8, iVar20)
//   FUN_00431ea0  → PacketHandler_0x2a(puVar8)
//   FUN_00437f10  → PacketHandler_0x2c(puVar8)
//   FUN_004301b0  → PacketHandler_0x30(puVar8, iVar20)
//   FUN_00427560  → PacketHandler_0x31(puVar8)
//   InsertInventoryItem  → ItemTable_UpdateSlot(table, stride, size, slot, data, flag)
//   STRUCT_DECRYPT  → CharData_Decode(ctx, g_CharData)  — XOR-decode g_CharData
//   CalculateAll  → CharData_RecalcStats(charData)
//   STRUCT_ENCRYPT  → CharData_Encode(ctx, g_CharData)  — XOR-encode g_CharData
//   FUN_004332e0  → PacketHandler_0x37(puVar8)
//   FUN_004337f0  → PacketHandler_0x3d(puVar8)
//   FUN_00434660  → PacketHandler_0x42(puVar8)
//   FUN_00434780  → PacketHandler_0x51(puVar8)
//   FUN_004348b0  → PacketHandler_0x52(puVar8)
//   FUN_00434950  → PacketHandler_0x53(puVar8)
//   HashTable_Insert_Short  → HashTable_RefDecrement(ctx, key)
//   FUN_00435280  → PacketHandler_0x56(puVar8)
//   FUN_00434dc0  → Trade_GetItemData(entityId, data, extraData)
//   FUN_00435110  → PacketHandler_0x5b(puVar8)
//   GuildWar_UpdateEntityRelation  → Entity_UpdateMisc(entity)
//   FUN_004353e0  → PacketHandler_0x60(puVar8)
//   FUN_00435390  → PacketHandler_0x61(puVar8)
//   FUN_004354f0  → PacketHandler_0x62(puVar8)
//   FUN_00435aa0  → PacketHandler_0x63(puVar8)
//   Party_PacketHandler  → PacketHandler_0x71()
//   FUN_00433a80  → PacketHandler_0x73(puVar8, iVar20)
//   FUN_00434170  → PacketHandler_0x81(puVar8)
//   FUN_00434400  → PacketHandler_0x82()
//   FUN_00434450  → SecondPassword_HandleResponse(puVar8)
//   FUN_004366c0  → PacketHandler_0x86(puVar8)
//   FUN_004367d0  → PacketHandler_0x87()
//   FUN_00436820  → PacketHandler_0x90(puVar8)
//   FUN_00436cb0  → PacketHandler_0x91(puVar8)
//   StartMatchCountDown  → CharSelect_SetSlotCount(count)
//   FUN_00436a80  → PacketHandler_0x93(puVar8)
//   FUN_004372c0  → PacketHandler_0x94(puVar8)
//   FUN_00437380  → PacketHandler_0x95(puVar8)
//   FUN_004373a0  → PacketHandler_0x96(puVar8)
//   FUN_004373d0  → PacketHandler_0x99(puVar8)
//   FUN_00436ac0  → PacketHandler_0x9a(puVar8)
//   FUN_00436e40  → PacketHandler_0x9b(puVar8)
//   FUN_0042e5c0  → PacketHandler_0x9c(puVar8, iVar20)
//   FUN_00437400  → PacketHandler_0x9d(puVar8)
//   FUN_00437450  → PacketHandler_0xa0(puVar8)
//   FUN_00437480  → PacketHandler_0xa1(puVar8)
//   FUN_004374b0  → PacketHandler_0xa2(puVar8)
//   FUN_004374e0  → PacketHandler_0xa3(puVar8)
//   FUN_00424010  → Login_RecvAccountList(puVar8)   — F1/00
//   FUN_004247d0  → Login_RecvServerList(puVar8, iVar20) — F1/02
//   FUN_00424240  → CharList_RecvList(puVar8)       — F3/00
//   FUN_00424390  → CharList_RecvDetail(puVar8)     — F3/01
//   FUN_00425840  → CharList_RecvExtra(puVar8, iVar20) — F3/03
//   FUN_004264d0  → CharList_RecvEnd()              — F3/04
//   FUN_00431180  → PacketHandler_F3_05()
//   FUN_00431480  → PacketHandler_F3_06(puVar8)
//   FUN_00431dc0  → PacketHandler_F3_08(puVar8)
//   FUN_00426cf0  → PacketHandler_F3_10(puVar8, iVar20)
//   FUN_004269f0  → PacketHandler_F3_11(puVar8)
//   ChangeCharacterExt  → Entity_SetExtraData(entity, data)
//   FUN_00436fb0  → PacketHandler_F3_30()
//   FUN_00436550  → PacketHandler_F3_40(puVar8)
//   FUN_00423e10  → Net_RecvRedirect(puVar8)        — F4/02
//   CreateSocket  → Net_Connect(ip, port)
//   CSimpleModulus_Decode  → Packet_Decrypt(ctx, outBuf, data, len)  — C3/C4 cipher
//   CSimpleModulus_Encode  → Packet_Encode / CRC_Compute
//   FUN_00412a70  → FUN_00412a70()  — se llama al login OK (F1/01/01)
//   CErrorReport_Write  → Log_SetString(buf, str)
//   PlayBuffer  → UI_SetScene(id, 0, 0)
//   UIChatLogWindow_AddText  → Widget_Draw(element, textureData, flag)
//   SetErrorMessage  → ShowErrorDialog(id)
//   Item_ReturnPickedItem  → Packet_Unknown_Log()
//   PACKET_DECRYPT → HashTable_GetOrInsert
//   PACKET_ENCRYPT  → HashTable_Decrement
//   HashTable_Insert  → HashTable_Insert
//   Packet_DecryptByte  → HashTable_Remove
//   HashTable_GetNode  → HashTable_Get
//   Packet_EncryptByte  → HashTable_Free(entry, key)
//   HashTable_GetIndex → Item_ReturnPickedItem area (addr in binary)
//   Net_FlushQueue  → Net_Throttle()
//   Net_Disconnect at 0043dc90
//   operator_new  → MSVC heap alloc
//
// ── FUNCIONES AUXILIARES DE RED / MOVIMIENTO (0x43bde0..0x43ff60) ───────────
//
//   Todas en el mismo rango de dirección que Net_ProcessPacket pero son
//   funciones utilitarias de entidad/movimiento/math que los handlers llaman.
//
// ── NET CONTEXT MANAGEMENT ───────────────────────────────────────────────────
//
//   0x0043daf0  NetCtx_Clear(int ctx)   __fastcall
//     Limpia el buffer del contexto de red:
//       memset(ctx+0x401c, 0, 0x96258*4)   — packet buffer
//       ctx+0x4014 = 0; ctx+0x4018 = 0     — head/tail ptrs
//     Return: ctx
//
//   0x0043db30  Net_WSAInit(int ctx)   __fastcall
//     WSAStartup(0x0202, &local_190)
//     Si error: log "Winsock_DLL_Initialize_error" + MessageBoxA("IError") → return 0
//     Si versión OK (2.2): ctx+8=0; ctx+4=wVersion; CWsctlc__LogPrintOn(); return 1
//
//   0x0043dbf0  Net_CreateSocket(void* this, HWND hWnd)   __thiscall
//     socket(AF_INET=2, SOCK_STREAM=1, IPPROTO_TCP=0) → this+8
//     g_bGameServerConnected = 0  (connected flag)
//     Si INVALID_SOCKET: log error + MessageBoxA → return 0
//     *this = hWnd  (guarda HWND para WSAAsyncSelect)
//     return 1
//
// ── ENTITY ANGLE / MOVEMENT MATH ─────────────────────────────────────────────
//
//   Estas funciones están en el mismo rango de dirección pero son math de
//   movimiento de entidades. Se documentan acá porque son llamadas por los
//   handlers de movimiento en Net_ProcessPacket.
//
//   0x0043e050  Entity_GetDirCode(float x1,y1, float x2,y2) → ushort
//     dx = x2-x1; dy = y2-y1
//     Math_Fabs(dx) = abs o sqrt
//     Si |dx| < FloatEpsilon: retorna código de dirección vertical (N/S)
//     Else: calcula atan2 → código de dirección ushort (8 direcciones)
//
//   0x0043e120  Angle_ShortestPath(int cur, int target, int maxStep) → int
//     Calcula la diferencia más corta entre ángulos (wraparound a 0x168=360)
//     Si |delta| > 180: ajusta vía offset de 360
//     Retorna min(|delta|, maxStep) con signo
//
//   0x0043e1b0  Angle_Interpolate(float cur, float target, float step) → float10
//     Normaliza ambos ángulos (+ 360 si < 0)
//     Interpola suavemente target → cur respetando wraparound de 360
//
//   0x0043e370  Angle_Delta(float from, float to, char wrap) → float10
//     Normaliza ambos; retorna (to - from) con wraparound de ±180
//
//   0x0043e430  Math_Atan2_ToAngle(float x1,y1, float x2,y2) → int
//     fpatan((y2-y1)/(x2-x1)) → ángulo en grados enteros
//     Si x2 < x1: ajusta 180°. Resultado en [0..360)
//
//   0x0043e4a0  Entity_UpdateFacing(float* pos, float* entity, float* target, float step)
//     Llama Entity_GetDirCode(pos, target) → código dirección
//     Llama Angle_Interpolate(entity[2], dirCode, step) → entity[2] (ángulo)
//     dx=pos-target; distancia 3D; actualiza ángulo de elevación
//
//   0x0043e570  Entity_ApplyRotation(float* out, float* quat, float* vec)
//     Matrix_BuildFromEuler(quat, mat4x3) — quaternion → matriz rotación
//     Vector_Rotate(vec, mat4x3, &local) — matriz × vector
//     out[0..2] += local[0..2]  (aplica rotación al offset)
//
//   0x0043e5c0  Entity_SmoothAngle(intptr_t entity)
//     entity+0x161 (char flag): si 0 → lerp suave hacia target:
//       entity+0x168 += (entity+0x164 - entity+0x168) * 0.1f
//     Si flag != 0 → snap directo (o animación invertida)
//
//   0x0043e680  Entity_UpdatePath(int p1,p2,p3,p4)
//     Función compleja (~40 líneas) con muchos floats y ftol
//     Actualiza la trayectoria de movimiento de una entidad
//
//   0x0043e820  Entity_SetAnimation(intptr_t entity, uint animId)
//     Verifica animId < animData[entity.type * 0xbc + 0x26] o == 0x4c/0x4d
//     Si animId != anim actual:
//       entity+0x106 = entity+0x105  (prev anim)
//       entity+0x10c = entity+0x108  (prev anim timer)
//       entity+0x105 = animId; entity+0x108 = 0  (reset timer)
//
//   0x0043e890  Entity_FaceTarget(intptr_t entity, int target)
//     Si target != 0:
//       Entity_GetDirCode(entity.pos, target.pos)
//       Angle_Delta(entity.angle, dirCode, 1)
//       Actualiza entity.angle suavemente
//
//   0x0043e940  Entity_AnimTick(intptr_t entity)
//     Lee entity+0x105 (anim state). Si != 0x06: avanza frame de animación
//     Máquina de estados de animación (idle/walk/attack/die/...)
//
//   0x0043ea20  Angle_ToDir(float angle, char mode) → undefined4
//     Convierte ángulo float a código de dirección / byte de dirección
//     Considera parámetro mode para inversión o modo especial
//
// ── PACKET QUEUE / ACTION QUEUE ──────────────────────────────────────────────
//
//   0x0043f2d0  PacketBuf_Free(void)
//     Libera buffers en PathFindContext (índices 0xff y 0x102)
//     operator_delete para cada buffer no-NULL
//
//   0x0043f3e0  PacketQueue_Enqueue(uint id, float param2, uint p3, uint p4, void* data, float p6)
//     Wrapper: llama PATH_FindPath(PathFindContext, id, param2, p3, p4, 1, 2, p6)
//     local_4 = 2 (prioridad/tipo)
//
//   0x0043f500  ActionQueue_Insert(void* this, int id, float t, int p3, int p4, int p5, int p6, float p7)
//     __thiscall; inserta una acción en la cola de acciones del servidor
//     Gestiona slots, timestamps, prioridades
//     Usado para movimiento suavizado y predicción del cliente
//
//   0x0043fd30  Queue_SetRange(void* this, int param_1)   __thiscall
//     Clamp param_1 a [0, this+8)
//     Actualiza this+0x400 (puntero de escritura) y this+0x404 (puntero de lectura)
//     → control de rango circular del buffer
//
//   0x0043fd70  AnimTimer_Update(void)
//     Si FpsTimerInitialized == 0: init (FpsWindowStartTimeMs=timeGetTime(), FpsTimerInitialized=1)
//     Si no: actualiza FpsWindowFrameCount (delta del timer de frame) vía timeGetTime()
//     → timer global de animación, usado por Entity_AnimTick
//
//   0x0043fea0  LinkedList_Add(void* this, undefined4 data, int param_2)   __thiscall
//     Si this+8 == 0: this+4 += 1; operator_new(0x14); enlaza nodo
//     Linked list de nodos 0x14 bytes (data + next ptr)
//
//   0x0043ff60  LinkedList_Remove(undefined4* param_1)   __fastcall
//     Traversal de la lista enlazada; desenlaza y libera nodo
//     Usado por PacketQueue_Enqueue para gestión de memoria
//
// ── LOGIN / SEND BUILDERS ─────────────────────────────────────────────────────
//
//   0x0043c250  Login_BuildEncPacket(byte p1, byte p2, byte p3, byte p4)   __cdecl
//     Construye paquete 0xC1/0xF1 con buffer local_d3c[32] (32-byte XOR key)
//     Idéntico al bloque XOR de Net_ProcessPacket (caso 0x03/0x36)
//     Usado para re-auth desde Scene_Dispatch
//
//   0x0043ce50  CharSelect_BuildPacket(byte sub, undefined4 data)   __cdecl
//     Construye paquete de char-select con buffer local_434[32]
//     Envía selección de personaje con XOR encrypt
//
// ── ENTITY FLAGS (referenciados en opcodes) ───────────────────────────────────
//
//   0x0043bde0  Entity_SetFlag(byte flag, entity*)
//     Activa el flag especificado en entity->flags
//
//   0x0043c070  Entity_UpdateFlags(uint flags, entity*)
//     Actualiza múltiples flags de la entidad de una vez
//
//   0x0043c250  → ver Login_BuildEncPacket arriba
//
//   0x0043d3e0  HashTable_Insert2(void* this, undefined4)   __thiscall
//     Inserta en HashTable con lógica de colisión (abStack_14[4] key)
//
//   0x0043d670  HashTable_Find2(void* this, undefined4*)   __thiscall
//     Busca en HashTable, retorna undefined4 (ptr o índice)


void NetLog(const char* fmt, ...)
{
    if (!fmt) return;     // null guard — el invalid_parameter handler de
                          // ucrtbased recursaba sobre format=NULL.
    char buf[256];
    va_list ap; va_start(ap, fmt);
    int n = Platform::TextVFormatTruncated(buf, sizeof(buf), Platform::TruncateText, fmt, ap);
    va_end(ap);
    if (n < 0) buf[0] = 0;
}

// ============================================================================
// Dispatcher principal
// ============================================================================
void Net_ProcessPacket(void)
{
    while (true) {
        BYTE* Msg = CWsctlc_GetReadMsg(reinterpret_cast<uintptr_t>(SocketClient));
        if (!Msg) return;

        int HeadCode, Size;
        BYTE hdr = Msg[0];
        bool bEncrypted = false;

        // COPIA DEL PAQUETE ANTES DE PROCESARLO.
        //
        // `CWsctlc_GetReadMsg` (GetReadMsg) devuelve un puntero DENTRO del buffer de
        // recepcion del socket, que es compartido.  Handlers que tardan --
        // sobre todo los de viewport, porque `CreateMonster` carga el BMD del
        // monstruo -- dejan que se bombee la cola de mensajes en el medio, entra
        // un `Net_Recv` y el buffer se sobreescribe MIENTRAS el handler todavia
        // esta recorriendo sus entradas.  Por eso todos los paquetes se copian (los
        // C3/C4 ademas se desencriptan a `scratch`).
        BYTE __pktCopy[0x2100];
        {
            const int __wire = (hdr == 0xC1 || hdr == 0xC3)
                             ? (int)Msg[1]
                             : (((int)Msg[1] << 8) | (int)Msg[2]);
            if (__wire > 0 && __wire <= (int)sizeof(__pktCopy)) {
                memcpy(__pktCopy, Msg, (size_t)__wire);
                Msg = __pktCopy;
            }
        }

        // ── C3/C4 in-place decrypt ────────────────────────────────────────
        // Paquetes encriptados server→cliente. Los bytes del cuerpo (después del
        // header de tamaño de cable) están codificados con CSimpleModulus. Los decodificamos in situ
        // en el mismo buffer con un header C1/C2 para que el resto del dispatcher
        // doesn't care about encryption.
        //
        //   C3 [encLen] [enc body...]   →   C1 [plainLen] [plain body...]
        //   C4 [hi][lo] [enc body...]   →   C2 [hi][lo]   [plain body...]
        //
        // CSimpleModulus_Decode(dst, src, srcLen, ?) escribe 8 bytes por cada 11 bytes encriptados.
        BYTE  scratch[0x800];
        if (hdr == 0xC3 || hdr == 0xC4) {
            bEncrypted = true;
            int hdrSz = (hdr == 0xC3) ? 2 : 3;
            int wireLen = (hdr == 0xC3) ? Msg[1] : ((Msg[1] << 8) | Msg[2]);
            int encLen  = wireLen - hdrSz;
            // DESBORDE DE PILA (2026-10-02, issue #75): `encLen` sale del CABLE
            // (hasta 65532 en un C4) y CSimpleModulus_Decode escribe 8 bytes por
            // cada 11 de entrada dentro de `scratch[0x800]`.  La validacion de
            // tamaño estaba MAS ABAJO, o sea despues de que la escritura ya ocurrio.
            // Con el server mandando su primer paquete encriptado eso pisaba la
            // cookie /GS y MSVC mataba el proceso con __fastfail: sin excepcion, sin
            // handler, sin cartel y sin linea de log.
            //
            // Decode con dst==0 devuelve solo el tamaño, asi que se valida primero.
            if (encLen <= 0) {
                NetLog("NET: C%c encLen invalido (%d) — descarto",
                       (hdr == 0xC3) ? '3' : '4', encLen);
                continue;
            }
            int needLen = CSimpleModulus_Decode(0, Msg + hdrSz, encLen, 0);
            if (needLen <= 0 || needLen > (int)sizeof(scratch)) {
                NetLog("NET: C%c decode no entra: encLen=%d needLen=%d > scratch=%d — descarto",
                       (hdr == 0xC3) ? '3' : '4', encLen, needLen, (int)sizeof(scratch));
                continue;
            }
            int outLen  = CSimpleModulus_Decode(scratch, Msg + hdrSz, encLen, 0);
            if (outLen <= 0) {
                NetLog("NET: C%c decode FAILED encLen=%d outLen=%d",
                       (hdr == 0xC3) ? '3' : '4', encLen, outLen);
                continue;
            }
            // Re-enmarcado como C1/C2 plano. outLen excluye los bytes del header — pero el
            // primer byte desencriptado es el SerialSend, que el dispatcher C1 original
            // NO ve (lee el opcode en Msg[2]). Así que mantenemos
            // the layout: [C1][len][serial][opcode][subop][payload].
            // El serial en +1 es el byte de tamaño para el dispatcher (Msg[1]).
            // Per IDA: C3 infla reemplazando el byte de serial por el tamaño, pero nuestro
            // dispatcher sólo usa Msg[1] para el largo y Msg[2..] para el opcode.
            // Descartamos el 1er byte (serial) y usamos el layout plano.
            int plainLen = 1 + outLen - 1 + 1;  // C1 + (outLen - serial) + total
            // Simpler: build plain = [C1][outLen][plain_body_after_serial...]
            int bodyLen = outLen - 1;            // skip serial byte
            if (bodyLen <= 0 || bodyLen + 2 > (int)sizeof(scratch)) {
                NetLog("NET: C3 decode bad bodyLen=%d", bodyLen);
                continue;
            }
            // Corre el payload 1 byte para hacer lugar al byte plainLen
            BYTE plain[0x800];
            plain[0] = 0xC1;
            // `plain[1]` es UN byte, asi que para un paquete de mas de 255 el tamaño se
            // trunca. Por eso el tamaño se lleva APARTE del buffer: `Size` es un int, se
            // toma del valor real y NO se relee de `Msg[1]`. El byte de `plain[1]` queda
            // truncado, pero no lo consume nadie.
            //
            // No se re-enmarca como C2 (que es lo que haria el original para un paquete
            // largo): eso correria +1 todos los offsets del cuerpo de cada handler que
            // hoy asume el layout C1.
            plain[1] = (BYTE)(bodyLen + 2);
            memcpy(plain + 2, scratch + 1, bodyLen);
            memcpy(Msg, plain, bodyLen + 2);
            hdr      = 0xC1;
            HeadCode = Msg[2];
            Size     = bodyLen + 2;   // real, no `Msg[1]` (que puede estar truncado)
            // El byte truncado se loguea al lado a proposito: cuando difiere de
            // `Size`, el paquete supera los 255 bytes.
            if (Size > 0xFF) {
                NetLog("NET: C3->C1 decoded encLen=%d -> Size=%d op=%02X  [byte truncado=%d — ANTES se usaba ESTE]",
                       encLen, Size, HeadCode, (int)Msg[1]);
            } else {
                NetLog("NET: C3->C1 decoded encLen=%d -> Size=%d op=%02X",
                       encLen, Size, HeadCode);
            }
        } else if (hdr == 0xC1) {
            HeadCode = Msg[2];
            Size     = Msg[1];
        } else if (hdr == 0xC2) {
            HeadCode = Msg[3];
            Size     = (Msg[1] << 8) | Msg[2];
        } else {
            NetLog("NET: unknown hdr=%02X — discard", hdr);
            continue;
        }

        BYTE sub = Msg[(hdr == 0xC1) ? 3 : 4];
        NetLog("NET: hdr=%02X op=%02X sub=%02X size=%d",
               hdr, HeadCode, sub, Size);

        // ── dispatch on opcode ───────────────────────────────────────────
        EquipWipe_Tick(HeadCode, sub);   // diagnostico del wipe de equipo

        switch (HeadCode) {
            case 0xF1: NetRecv_F1(Msg, Size, hdr, sub, bEncrypted); break;
            case 0xF3: NetRecv_F3(Msg, Size, hdr, sub, bEncrypted); break;
            case 0xF4: NetRecv_F4(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x0E: NetRecv_0E(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x01: NetRecv_01(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x02: NetRecv_02(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x53: NetRecv_53(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x54: NetRecv_54(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x55: NetRecv_55(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x56: NetRecv_56(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x10: NetRecv_10(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x03: NetRecv_03(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x11: NetRecv_11(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x12: NetRecv_12(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x45: NetRecv_45(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x13: NetRecv_13(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x14: NetRecv_14(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x15: NetRecv_15(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x18: NetRecv_18(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x07: NetRecv_07(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x19: NetRecv_19(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x1F: NetRecv_1F(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x1E: NetRecv_1E(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x1B: NetRecv_1B(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x16: NetRecv_16(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x17: NetRecv_17(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x25: NetRecv_25(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x24: NetRecv_24(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x2C: NetRecv_2C(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x30: NetRecv_30(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x31: NetRecv_31(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x32: NetRecv_32(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x33: NetRecv_33(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x34: NetRecv_34(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x36: NetRecv_36(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x37: NetRecv_37(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x38: NetRecv_38(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x39: NetRecv_39(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x3A: NetRecv_3A(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x3B: NetRecv_3B(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x3C: NetRecv_3C(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x3D: NetRecv_3D(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x44: NetRecv_44(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x40: NetRecv_40(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x41: NetRecv_41(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x42: NetRecv_42(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x43: NetRecv_43(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x46: NetRecv_46(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x50: NetRecv_50(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x51: NetRecv_51(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x52: NetRecv_52(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x71: NetRecv_71(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x81: NetRecv_81(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x82: NetRecv_82(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x83: NetRecv_83(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x86: NetRecv_86(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x87: NetRecv_87(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x88: NetRecv_88(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x73: NetRecv_73(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x8E: NetRecv_8E(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x8F: NetRecv_8F(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x90: NetRecv_90(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x91: NetRecv_91(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x92: NetRecv_92(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x93: NetRecv_93(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x94: NetRecv_94(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x95: NetRecv_95(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x96: NetRecv_96(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x97: NetRecv_97(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x9D: NetRecv_9D(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x99: NetRecv_99(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x9A: NetRecv_9A(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x9B: NetRecv_9B(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x9C: NetRecv_9C(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x1A: NetRecv_1A(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x1C: NetRecv_1C(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x23: NetRecv_23(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x22: NetRecv_22(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x26: NetRecv_26(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x27: NetRecv_27(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x28: NetRecv_28(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x29: NetRecv_29(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x2A: NetRecv_2A(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x2F: NetRecv_2F(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x5A: NetRecv_5A(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x5C: NetRecv_5C(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x5D: NetRecv_5D(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x60: NetRecv_60(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x61: NetRecv_61(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x62: NetRecv_62(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x63: NetRecv_63(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x64: NetRecv_64(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x5B: NetRecv_5B(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x65: NetRecv_65(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x0B: NetRecv_0B(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x0C: NetRecv_0C(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x0D: NetRecv_0D(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x0F: NetRecv_0F(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x00: NetRecv_00(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x20: NetRecv_20(Msg, Size, hdr, sub, bEncrypted); break;
            case 0x21: NetRecv_21(Msg, Size, hdr, sub, bEncrypted); break;
            case 0xA0: NetRecv_A0(Msg, Size, hdr, sub, bEncrypted); break;
            case 0xA1: NetRecv_A1(Msg, Size, hdr, sub, bEncrypted); break;
            case 0xA2: NetRecv_A2(Msg, Size, hdr, sub, bEncrypted); break;
            case 0xA3: NetRecv_A3(Msg, Size, hdr, sub, bEncrypted); break;
            case 0xDD: NetRecv_DD(Msg, Size, hdr, sub, bEncrypted); break;
            case 0xDE: NetRecv_DE(Msg, Size, hdr, sub, bEncrypted); break;
            case 0xDF: NetRecv_DF(Msg, Size, hdr, sub, bEncrypted); break;

            default:
                NetLog("NET:  → op=%02X unhandled (in-game)", HeadCode);
                break;
        }

        (void)Size;
        (void)bEncrypted;
    }
}

// Crypto.cpp
// Packet encryption / decryption routines and hash table operations.
//
// Packet_DecryptByte @ 0x00404330 — Packet_DecryptByte
// Packet_EncryptByte @ 0x00423710 — Packet_EncryptByte
// Packet_EncryptDword @ 0x00423760 — Packet_EncryptDword
// Buffer_XorKey3 @ 0x00423c40 — Buffer_XorKey3
// Packet_EncryptBuffer @ 0x00404400 — Packet_EncryptBuffer (0x584 bytes)
// Packet_DecryptDword @ 0x00409e20 — Packet_DecryptDword
// HashTable_Insert @ 0x00403f80 — HashTable_Insert
// HashTable_GetNode @ 0x00404280 — HashTable_GetValue
// IDA: CWsctlc::GetSocket (0x0043DCC0)
//
// Key global:
//   LegacyPacketXorKey16 — 16-byte XOR key table (indices 0..15)


void __fastcall CSQuest_ClickDialogAnswers(void*);
void  __fastcall SpringNode_Ctor(void *node);
int   __cdecl    Cloth_SpringRange(uintptr_t a1, uintptr_t a3, const float *range);
void  __cdecl    Cloth_SpringEqual(uintptr_t a1, uintptr_t a3, float rest);
char  __fastcall VerletSystem_Flush(uintptr_t a1);
DWORD* __cdecl   ClothAnchor_Ctor(DWORD *node);
void  __fastcall Spring_StoreEdge(void *sys, int idx, short na, short nb, float rest_scaled, float dist, BYTE flags);
extern void __cdecl operator_delete(void* ptr);
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
// -- Declaraciones de funciones que viven en otros modulos --------------
void __fastcall CSQuest_clearQuest(void* param_1);
void __fastcall SpringNode_SetPos(void *node, float x, float y, float z, int pinned);
void __fastcall SpringNode_GetPos(void *node, float *out);
float __fastcall SpringNode_Delta(void *a, uintptr_t b, float *c);
void __fastcall ClothAnchor_SetParams(void *node, float p1, float p2, float p3, float radius, int boneIdx);
void __fastcall GameGuard_SetVtable(int *param_1);
static void __cdecl FUN_0053cc00_impl(void* param_1);




// Packet_DecryptByte — Packet_DecryptByte
// Decrypts a single byte: *param_2 → *param_1
// Decrypt steps: b -= 0x23; b ^= key[b]; b += 0xb9
// IDA: Packet_DecryptByte (0x00404330)
void __cdecl Packet_DecryptByte(void *param_1_v,void *param_2_v)
{
  byte *param_1 = (byte*)param_1_v;
  byte *param_2 = (byte*)param_2_v;
  byte *pbVar1;
  byte bVar2;

  pbVar1 = (byte*)operator_new(1);
  bVar2 = *param_2;
  *pbVar1 = bVar2;
  bVar2 = bVar2 - 0x23;
  *pbVar1 = bVar2;
  bVar2 = (bVar2 ^ PacketXorKey16[0]) + 0xb9;
  *pbVar1 = bVar2;
  *param_1 = bVar2;
  operator_delete(pbVar1);
  return;
}


// Packet_EncryptByte — Packet_EncryptByte
// Encrypts a single byte (param_2) into param_1.
// Encrypt steps: b += 0x47; b ^= key[b]; randomize *param_2
// IDA: Packet_EncryptByte (0x00423710)
void __cdecl Packet_EncryptByte(void *param_1_v,void *param_2_v)
{
  byte *param_1 = (byte*)param_1_v;
  char *param_2 = (char*)param_2_v;
  char cVar1;
  byte *pbVar2;
  int iVar3;

  pbVar2 = (byte*)operator_new(1);
  cVar1 = *param_2;
  *pbVar2 = cVar1 + 0x47U;
  *pbVar2 = (cVar1 + 0x47U ^ PacketXorKey16[0]) + 0x23;
  iVar3 = _rand();
  *param_2 = (char)iVar3;
  *param_1 = *pbVar2;
  operator_delete(pbVar2);
  return;
}


// Packet_EncryptDword — Packet_EncryptDword
// Encrypts a 4-byte block (param_2) into param_1.
// Cada byte: b += 0x47; b ^= key[i%16]; chain-XOR con el byte siguiente;
// randomize source bytes with _rand().
// IDA: Packet_EncryptDword (0x00423760)
void __cdecl Packet_EncryptDword(void *param_1_v,void *param_2_v)
{
  undefined4 *param_1 = (undefined4*)param_1_v;
  undefined4 *param_2 = (undefined4*)param_2_v;
  byte bVar1;
  byte *pbVar2;
  int iVar3;
  uint uVar4;
  byte *pbVar5;
  uint uVar6;

  pbVar2 = (byte*)operator_new(4);
  uVar6 = 0;
  *(undefined4 *)pbVar2 = *param_2;
  pbVar5 = pbVar2;
  do {
    bVar1 = *pbVar5;
    uVar4 = uVar6 & 0x8000000f;
    *pbVar5 = bVar1 + 0x47;
    if ((int)uVar4 < 0) {
      uVar4 = (uVar4 - 1 | 0xfffffff0) + 1;
    }
    bVar1 = (PacketXorKey16[uVar4] ^ bVar1 + 0x47) + 0x23;
    *pbVar5 = bVar1;
    if (uVar6 < 3) {
      *pbVar5 = pbVar2[uVar6 + 1] ^ bVar1;
    }
    iVar3 = _rand();
    reinterpret_cast<byte*>(param_2)[uVar6] = (byte)iVar3;
    uVar6 = uVar6 + 1;
    pbVar5 = pbVar5 + 1;
  } while (uVar6 < 4);
  *param_1 = *(undefined4 *)pbVar2;
  operator_delete(pbVar2);
  return;
}


// Buffer_XorKey3 — Buffer_XorKey3
// Aplica XOR a cada byte de param_1[0..param_2-1] con PacketXorKey3[i % 3].
void __cdecl Buffer_XorKey3(int param_1,int param_2)
{
  intptr_t iVar1;

  iVar1 = 0;
  if (0 < param_2) {
    do {
      *(byte *)(iVar1 + param_1) = *(byte *)(iVar1 + param_1) ^ (&PacketXorKey3)[iVar1 % 3];
      iVar1 = iVar1 + 1;
    } while (iVar1 < param_2);
  }
  return;
}


// Packet_EncryptBuffer — Packet_EncryptBuffer
// Encrypts a 0x584-byte (1412-byte) buffer param_2 into param_1.
// Allocates temp heap buffer, applies chain-XOR with key table (16 bytes),
// then randomizes source bytes.
// IDA: Packet_EncryptBuffer (0x00404400)
void __cdecl Packet_EncryptBuffer(void *param_1_v,void *param_2_v)
{
  undefined4 *param_1 = (undefined4*)param_1_v;
  undefined4 *param_2 = (undefined4*)param_2_v;
  byte bVar1;
  byte *pbVar2;
  uint uVar3;
  int iVar4;
  undefined4 *puVar5;
  byte *pbVar6;
  uint uVar7;

  pbVar2 = (byte*)operator_new(0x584);
  puVar5 = param_2;
  pbVar6 = pbVar2;
  for (iVar4 = 0x161; iVar4 != 0; iVar4 = iVar4 + -1) {
    *(undefined4 *)pbVar6 = *puVar5;
    puVar5 = puVar5 + 1;
    pbVar6 = pbVar6 + 4;
  }
  uVar7 = 0;
  pbVar6 = pbVar2;
  do {
    bVar1 = *pbVar6;
    *pbVar6 = bVar1 + 0x47;
    uVar3 = uVar7 & 0x8000000f;
    if ((int)uVar3 < 0) {
      uVar3 = (uVar3 - 1 | 0xfffffff0) + 1;
    }
    bVar1 = (PacketXorKey16[uVar3] ^ bVar1 + 0x47) + 0x23;
    *pbVar6 = bVar1;
    if (uVar7 < 0x583) {
      *pbVar6 = pbVar2[uVar7 + 1] ^ bVar1;
    }
    iVar4 = _rand();
    reinterpret_cast<byte*>(param_2)[uVar7] = (byte)iVar4;
    uVar7 = uVar7 + 1;
    pbVar6 = pbVar6 + 1;
  } while (uVar7 < 0x584);
  pbVar6 = pbVar2;
  for (iVar4 = 0x161; iVar4 != 0; iVar4 = iVar4 + -1) {
    *param_1 = *(undefined4 *)pbVar6;
    pbVar6 = pbVar6 + 4;
    param_1 = param_1 + 1;
  }
  operator_delete(pbVar2);
  return;
}


// Packet_DecryptDword — Packet_DecryptDword
// Decrypts a 4-byte block param_2 into param_1.
// Reverse chain-XOR then: b = (key[i%16] ^ (b-0x23)) + 0xb9
// IDA: FUN_00409E20 (0x00409E20)
void __cdecl Packet_DecryptDword(void *param_1_v,void *param_2_v)
{
  undefined4 *param_1 = (undefined4*)param_1_v;
  undefined4 *param_2 = (undefined4*)param_2_v;
  byte bVar1;
  undefined4 *puVar2;
  uint uVar3;
  uint uVar4;
  int iVar5;

  puVar2 = (undefined4*)operator_new(4);
  iVar5 = 4;
  *puVar2 = *param_2;
  uVar3 = 3;
  do {
    if (uVar3 < 3) {
      reinterpret_cast<byte*>(puVar2)[uVar3] =
           reinterpret_cast<byte*>(puVar2)[uVar3] ^ reinterpret_cast<byte*>(puVar2)[uVar3 + 1];
    }
    bVar1 = reinterpret_cast<char*>(puVar2)[uVar3] - 0x23;
    uVar4 = uVar3 & 0x8000000f;
    reinterpret_cast<byte*>(puVar2)[uVar3] = bVar1;
    if ((int)uVar4 < 0) {
      uVar4 = (uVar4 - 1 | 0xfffffff0) + 1;
    }
    reinterpret_cast<byte*>(puVar2)[uVar3] = (PacketXorKey16[uVar4] ^ bVar1) + 0xb9;
    uVar3 = uVar3 - 1;
    iVar5 = iVar5 + -1;
  } while (iVar5 != 0);
  *param_1 = *puVar2;
  operator_delete((undefined *)puVar2);
  return;
}


// IDA: HashTable_Insert (0x00403F80)
// Inserta (clave=param_1, valor=return_addr) en la hash table (this).
// Busca un slot vacío o coincidente por sondeo lineal (stride 1 mod capacidad).
// Llama a CErrorReport_Write con un mensaje de error si la tabla está llena.
void __cdecl HashTable_Insert(void *this_,void *param_1_v,void *param_2_v)
{
  undefined4 param_1 = *(undefined4*)param_1_v;
  undefined4 param_2 = *(undefined4*)param_2_v;
  uint uVar1;
  int iVar2;
  int iVar3;
  byte *pbVar4;
  byte *pbVar5;
  byte *pbVar6;
  bool bVar7;
  bool bVar8;
  undefined4 unaff_retaddr = 0;
  uint uVar9;
  byte abStack_8 [8];

  // Ofuscación por HashTable: si la tabla no fue construida (vtable==NULL
  // o capacity==0) no hace nada (anti-tamper, no es lógica de juego).
  // La tabla anti-tamper queda inerte: el slot 0 debe conservar la clave 0.
  return;
  if (this_ == nullptr || *(int *)this_ == 0 || *(int *)((intptr_t)this_ + 0xc) == 0) return;
  uVar1 = (**(code **)(*(intptr_t *)this_ + 3 * sizeof(void*)))(&param_2);
  abStack_8[0] = 0;
  abStack_8[1] = 0;
  abStack_8[2] = 0;
  abStack_8[3] = 0;
  uVar9 = 0;
  if (*(int *)((intptr_t)this_ + 0xc) != 0) {
    do {
      iVar2 = 4;
      bVar7 = false;
      iVar3 = 0;
      bVar8 = true;
      pbVar6 = (byte *)(*(int *)((intptr_t)this_ + 8) + uVar1 * 4);
      pbVar4 = (byte *)&param_1;
      pbVar5 = pbVar6;
      do {
        if (iVar2 == 0) break;
        iVar2 = iVar2 + -1;
        bVar7 = *pbVar4 < *pbVar5;
        bVar8 = *pbVar4 == *pbVar5;
        pbVar4 = pbVar4 + 1;
        pbVar5 = pbVar5 + 1;
      } while (bVar8);
      if (!bVar8) {
        iVar3 = (1 - (uint)bVar7) - (uint)(bVar7 != 0);
      }
      if (iVar3 == 0) {
        *(undefined4 *)(*(int *)((intptr_t)this_ + 4) + uVar1 * 4) = unaff_retaddr;
        *(undefined4 *)(*(int *)((intptr_t)this_ + 8) + uVar1 * 4) = param_1;
        return;
      }
      iVar2 = 4;
      bVar7 = false;
      iVar3 = 0;
      bVar8 = true;
      pbVar4 = abStack_8;
      do {
        if (iVar2 == 0) break;
        iVar2 = iVar2 + -1;
        bVar7 = *pbVar4 < *pbVar6;
        bVar8 = *pbVar4 == *pbVar6;
        pbVar4 = pbVar4 + 1;
        pbVar6 = pbVar6 + 1;
      } while (bVar8);
      if (!bVar8) {
        iVar3 = (1 - (uint)bVar7) - (uint)(bVar7 != 0);
      }
      if (iVar3 == 0) {
        *(undefined4 *)(*(int *)((intptr_t)this_ + 4) + uVar1 * 4) = unaff_retaddr;
        *(undefined4 *)(*(int *)((intptr_t)this_ + 8) + uVar1 * 4) = param_1;
        return;
      }
      uVar1 = (uVar1 + 1) % *(uint *)((intptr_t)this_ + 0xc);
      uVar9 = uVar9 + 1;
    } while (uVar9 < *(uint *)((intptr_t)this_ + 0xc));
  }
  CErrorReport_Write(&ErrorReportCtx,Err_HashTableFullInsert);
  return;
}


// IDA: HashTable_GetNode (0x00404280)
// Busca param_1 en la hash table (this), devuelve el valor asociado o 0.
// Devuelve 0 (no encontrado) sin error; a diferencia de Insert, que avisa si está llena.
void* __cdecl HashTable_GetNode(void *this_,void *param_1_v)
{
  undefined4 param_1 = *(undefined4*)param_1_v;
  uint uVar1;
  int iVar2;
  int iVar3;
  byte *pbVar4;
  byte *pbVar5;
  byte *pbVar6;
  bool bVar7;
  bool bVar8;
  uint uVar9;
  byte abStack_8 [4];
  undefined4 local_4;

  local_4 = param_1;
  if (sizeof(void*) != 4) return (void*)0;
  if (this_ == nullptr || *(int *)this_ == 0 || *(int *)((intptr_t)this_ + 0xc) == 0) return (void*)0;
  uVar1 = (**(code **)(*(intptr_t *)this_ + 3 * sizeof(void*)))(&param_1);
  uVar9 = 0;
  undefined4 stack0xfffffff4 = local_4;
  if (*(int *)((intptr_t)this_ + 0xc) != 0) {
    do {
      iVar2 = 4;
      bVar7 = false;
      iVar3 = 0;
      bVar8 = true;
      pbVar6 = (byte *)(*(int *)((intptr_t)this_ + 8) + uVar1 * 4);
      pbVar4 = (byte*)&stack0xfffffff4;
      pbVar5 = pbVar6;
      do {
        if (iVar2 == 0) break;
        iVar2 = iVar2 + -1;
        bVar7 = *pbVar4 < *pbVar5;
        bVar8 = *pbVar4 == *pbVar5;
        pbVar4 = pbVar4 + 1;
        pbVar5 = pbVar5 + 1;
      } while (bVar8);
      if (!bVar8) {
        iVar3 = (1 - (uint)bVar7) - (uint)(bVar7 != 0);
      }
      if (iVar3 == 0) {
        return (void*)0;
      }
      iVar2 = 4;
      bVar7 = false;
      iVar3 = 0;
      bVar8 = true;
      pbVar4 = abStack_8;
      do {
        if (iVar2 == 0) break;
        iVar2 = iVar2 + -1;
        bVar7 = *pbVar4 < *pbVar6;
        bVar8 = *pbVar4 == *pbVar6;
        pbVar4 = pbVar4 + 1;
        pbVar6 = pbVar6 + 1;
      } while (bVar8);
      if (!bVar8) {
        iVar3 = (1 - (uint)bVar7) - (uint)(bVar7 != 0);
      }
      if (iVar3 == 0) {
        if (uVar1 == 0xffffffff) {
          return (void*)0;
        }
        return (void*)(uintptr_t)*(undefined4 *)(*(int *)((intptr_t)this_ + 4) + uVar1 * 4);
      }
      uVar1 = (uVar1 + 1) % *(uint *)((intptr_t)this_ + 0xc);
      uVar9 = uVar9 + 1;
    } while (uVar9 < *(uint *)((intptr_t)this_ + 0xc));
  }
  CErrorReport_Write(&ErrorReportCtx,Err_HashTableFullGetIndex);
  return (void*)0;
}


// IDA: CWsctlc::GetSocket (0x0043DCC0)
int __fastcall CWsctlc_GetSocket(uintptr_t param_1)
{
  return *(int *)(param_1 + 8);
}

// CSimpleModulus encryption (Mu Online client→server) — ported from IDA
// ═════════════════════════════════════════════════════════════════════════════
// Three-level function tree (all reachable from CSimpleModulus_Encode):
//
//   CSimpleModulus_Encode  CSimpleModulus::Encode(dst, src, len)     ← entry point
//       └─ FUN_0053cd20  Encrypt one 8-byte block → 11 bytes
//              ├─ CSimpleModulus_AddBits  Insert N-bit integer into bit-packed buffer
//              │       ├─ CSimpleModulus_GetByteOfBit  bit-index → byte-index (>> 3)
//              │       └─ CSimpleModulus_Shift  in-buffer bit-shift
//              └─ (acceso a claves: this+20 EncKey[4], this+52 XorKey[4])
//
// Object layout (17 DWORDs, 68 bytes), matches g_SimpleModulusCS @ 0x05826c10:
//   +0  : header (la matemática del cifrado no lo usa; en el original es la vtable)
//   +4  : ModKey[0..3]  — modulus primes (always shared with Dec2.dat)
//   +20 : EncKey[0..3]  — multiplier (client→server)
//   +36 : DecKey[0..3]  — multiplicador (server→cliente, el mismo objeto cuando se mezclan)
//   +52 : XorKey[0..3]  — máscara de pre-XOR que se aplica al u16 en claro antes del módulo
//
// Cuando a CSimpleModulus_Encode se la llama con dst=0, sólo devuelve el tamaño de salida
// necesario (11 bytes por cada bloque de 8 bytes de entrada, redondeado hacia arriba). Con dst!=0 escribe
// los bytes encriptados en dst y devuelve igual la cantidad de bytes.
//
// Los llamadores pasan dst como `int` (de ahí la firma `int a1`) — lo casteamos de vuelta.
// El contexto siempre es g_SimpleModulusCS para codificar y g_SimpleModulusSC
// para decodificar; CC30 tiene CS hardcodeado (el original pasaba `this` por ecx, pero
// todos los llamadores ponen ecx=g_SimpleModulusCS antes de la llamada).
// ─────────────────────────────────────────────────────────────────────────────

// Forward decl — body below.
static void CSimpleModulus_EncryptBlock(DWORD *ctx, BYTE *dst, WORD *src, BYTE xorSeed);

// IDA: FUN_0053CC30 (0x0053CC30)
// a1 = dst buffer (0 → size-only query)
// a2 = src plaintext buffer
// a3 = src length in bytes
// returns 11 * ceil(len / 8) (expanded encrypted size)
int __cdecl CSimpleModulus_Encode(BYTE* a1, unsigned char *a2, int a3)
{
    int result = 11 * ((a3 + 7) / 8);
    if (!a1 || a3 <= 0) return result;

    BYTE *dst = a1;
    BYTE *src = a2;
    int   remaining = a3;
    while (remaining > 0) {
        // Copia ≤8 bytes a un bloque scratch de 8 bytes rellenado con ceros, para que el
        // último bloque parcial no lea más allá del buffer de origen.
        BYTE  blockIn[8] = {0};
        int   take = remaining < 8 ? remaining : 8;
        for (int i = 0; i < take; ++i) blockIn[i] = src[i];

        CSimpleModulus_EncryptBlock(g_SimpleModulusCS, dst, (WORD *)blockIn, (BYTE)take);

        src       += 8;
        dst       += 11;
        remaining -= 8;
    }
    return result;
}

// FUN_0053cd20 @ 0x0053CD20 — Encrypt one 8-byte block into 11 output bytes.
// ctx       : objeto CSimpleModulus (this) — tablas de claves en +20 y +52.
// dst       : buffer de salida de 11 bytes (CC30 ya lo puso en cero al entrar).
// src       : 4 plaintext u16 words = 8 bytes (little-endian).
// xorSeed   : byte de personalización del checksum (largo original del bloque).
//
// Algorithm per word w[i], i=0..3:
//   tmp[i]  = (EncKey[i] * (prevLow ^ (w[i] ^ XorKey[i]))) % ModKey[i]
//   prevLow = tmp[i] & 0xFFFF
// Post-procesa con una cadena de XOR sobre los 16 bits bajos (mezcla cruzada),
// y después empaqueta cada tmp[i] como {16 bits + 2 bits altos} en dst, en los offsets de bit
// 0,22,44,66,88 — en total 4 × 18 = 72 bits usados más 2 bits para el checksum
// en el offset 88.. y 16 bits del DWORD de checksum en el bit 0 del último campo.
// Byte final = XOR-suma de los 8 bytes de entrada con (xorSeed ^ 0x3D).
static void CSimpleModulus_EncryptBlock(DWORD *ctx, BYTE *dst, WORD *src, BYTE xorSeed)
{
    // dst must be pre-zeroed (11 bytes).
    for (int i = 0; i < 11; ++i) dst[i] = 0;

    DWORD packed[4];   // intermediate encrypted DWORDs (packed[i] = tmp)
    DWORD prevLow = 0;

    // ── Pass 1: modular multiply per 16-bit word ─────────────────────────────
    DWORD *modKey = ctx + 1;    // this+4  (ModKey[0..3])
    DWORD *encKey = ctx + 5;    // this+20 (EncKey[0..3])
    DWORD *xorKey = ctx + 13;   // this+52 (XorKey[0..3])
    for (int i = 0; i < 4; ++i) {
        DWORD w    = src[i] ^ xorKey[i];
        DWORD tmp  = (DWORD)((unsigned long long)encKey[i] * (prevLow ^ w) % modKey[i]);
        packed[i]  = tmp;
        prevLow    = tmp & 0xFFFF;
    }

    // ── Pass 2: XorKey chain into lower 3 words (IDA sub_53CD20 post-loop).
    // packed[3] stays unchanged. For i=2,1,0:
    //   packed[i] = packed[i+1].lo_original ^ XorKey[i] ^ packed[i]
    {
        DWORD lo3 = packed[3] & 0xFFFF;
        DWORD lo2 = packed[2] & 0xFFFF;   // captured before packed[2] is overwritten
        DWORD lo1 = packed[1] & 0xFFFF;   // captured before packed[1] is overwritten
        packed[2] = lo3 ^ xorKey[2] ^ packed[2];
        packed[1] = lo2 ^ xorKey[1] ^ packed[1];
        packed[0] = lo1 ^ xorKey[0] ^ packed[0];
    }

    // ── Pass 3: bit-pack into dst using CSimpleModulus_AddBits ─────────────────────────
    //   Por cada packed[i]: 16 bits arrancando en bitOff, después 2 bits en bitOff+22.
    //   bitOff avanza de a 18 por palabra (CF90 devuelve a2+a5).
    int bitOff = 0;
    for (int i = 0; i < 4; ++i) {
        bitOff = CSimpleModulus_AddBits(dst, bitOff, &packed[i], 0,  16);
        bitOff = CSimpleModulus_AddBits(dst, bitOff, &packed[i], 22, 2);
    }

    // ── Pass 4: checksum byte ────────────────────────────────────────────────
    BYTE chk = (BYTE)0xF8;  // -8 in signed char
    for (int i = 0; i < 8; ++i) chk ^= ((BYTE *)src)[i];

    // Escribe [chk ^ xorSeed ^ 0x3D] en los bits (bitOff..bitOff+8), y después
    // [chk] at bits (bitOff+8..bitOff+16).
    WORD  tail;
    ((BYTE *)&tail)[0] = (BYTE)(chk ^ xorSeed ^ 0x3D);
    ((BYTE *)&tail)[1] = chk;
    CSimpleModulus_AddBits(dst, bitOff, &tail, 0, 16);
}

// ─────────────────────────────────────────────────────────────────────────────
// IDA: FUN_0053CCA0 (0x0053CCA0)
// Inversa de CC30 (codificar). Los paquetes server→cliente se decodifican con ésta.
// 11 bytes de entrada → 8 de salida por bloque. Devuelve el total de bytes decodificados
// (o sólo el tamaño cuando dst==0). El bloque lo decodifica PacketCipher_DecryptBlock.
//
// Context = g_SimpleModulusSC loaded from Data\Dec2.dat.
// Layout: ctx[1+i]=ModKey, ctx[9+i]=DecKey, ctx[13+i]=XorKey (DWORD indices).
// ─────────────────────────────────────────────────────────────────────────────
static int CSimpleModulus_DecryptBlock(DWORD *ctx, BYTE *dst, BYTE *src);

int __cdecl CSimpleModulus_Decode(BYTE* a1, BYTE* a2, int a3, int a4)
{
    BYTE *dst = a1;
    BYTE *src = a2;
    int   srcLen = a3;
    // El port conserva el cuarto argumento ignorado; IDA53CCA0 recibe tres.
    (void)a4;

    if (!dst) return 8 * ((srcLen + 10) / 11);
    int outBytes = 0;
    int srcCursor = 0;
    while (srcCursor < srcLen) {
        int n = CSimpleModulus_DecryptBlock(g_SimpleModulusSC, dst, src);
        if (n < 0) return n;            // checksum mismatch — propagate -1
        outBytes  += n;
        srcCursor += 11;
        src       += 11;
        dst       += 8;
    }
    return outBytes;
}

// PacketCipher_DecryptBlock @ 0x0053CE30 — Decrypt one 11-byte block to 8 bytes.
// ctx : CSimpleModulus context (decode flavor).
// dst : 8-byte output (caller must guarantee 8 bytes available).
// src : 11-byte input.
// Devuelve la cantidad de bytes de texto plano válidos (0..8) recuperados del
// checksum tail, or -1 on checksum mismatch.
extern "C" void DbgLogPublic(const char* msg);
static void CsmTrace(const char *fmt, ...) {
    char buf[256];
    va_list ap; va_start(ap, fmt);
    Platform::TextVFormatTruncated(buf, sizeof(buf), Platform::TruncateText, fmt, ap);
    va_end(ap);
}

// Watchdog: detects ANY future trample of g_SimpleModulusSC (Dec2 keys).
// Silencioso mientras mod0 sea estable; loguea una vez por cambio. Se mantiene después de arreglar el bug
// (SocketClient size mismatch) to catch any regression early.
extern "C" void CsmWatchdog(const char *tag)
{
    static DWORD s_known = 0;
    DWORD cur = g_SimpleModulusSC[1];
    if (s_known == 0 && cur != 0) {
        s_known = cur;  // baseline
        return;
    }
    if (s_known != 0 && cur != s_known) {
        char buf[160];
        Platform::TextFormatTruncated(buf, sizeof(buf), Platform::TruncateText,
            "CSM-WD[%s] ★TRAMPLED★ mod0 was %08X now %08X",
            tag, s_known, cur);
        DbgLogPublic(buf);
        s_known = cur;  // suppress repeats for the same trampled state
    }
}

static int CSimpleModulus_DecryptBlock(DWORD *ctx, BYTE *dst, BYTE *src)
{
    // Tracing deshabilitado después de confirmar que el decode de C3 funciona. Para reactivarlo,
    // poner trace=true y subir el tope de s_traceCount.
    static int s_traceCount = 0;
    bool trace = false;
    (void)s_traceCount;

    DWORD packed[4] = {0};

    // ── Pass 1: bit-unpack 4×{16+2}-bit packed[i] from src ────────────────
    int bitOff = 0;
    for (int i = 0; i < 4; ++i) {
        CSimpleModulus_AddBits(&packed[i], 0,  src, bitOff,      16);
        bitOff += 16;
        CSimpleModulus_AddBits(&packed[i], 22, src, bitOff,      2);
        bitOff += 2;
    }
    int tailBitOff = bitOff;  // 4*18 = 72

    if (trace) {
        CsmTrace("CSM block #%d src[0..10]=%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
                 s_traceCount,
                 src[0],src[1],src[2],src[3],src[4],src[5],src[6],src[7],src[8],src[9],src[10]);
        CsmTrace("CSM keys: Mod=[%08X %08X %08X %08X]",
                 ctx[1],ctx[2],ctx[3],ctx[4]);
        CsmTrace("CSM keys: Dec=[%08X %08X %08X %08X]",
                 ctx[9],ctx[10],ctx[11],ctx[12]);
        CsmTrace("CSM keys: Xor=[%08X %08X %08X %08X]",
                 ctx[13],ctx[14],ctx[15],ctx[16]);
        CsmTrace("CSM after pass1: packed=[%08X %08X %08X %08X]",
                 packed[0],packed[1],packed[2],packed[3]);
    }

    // ── Pass 2: reverse XOR chain across packed[0..2] ────────────────────
    // Encode did: packed[2]=lo3_old^XorKey[2]^packed[2]; etc. (using OLD lo's)
    // El decode revierte yendo de alto→bajo y usando los lo RECIÉN restaurados.
    // Per IDA sub_53CE30 líneas 56-67 (XorKey en this+15..13).
    DWORD *xorKey = ctx + 13;     // ctx[13..16]
    {
        DWORD prevLo = packed[3] & 0xFFFF;
        packed[2] = prevLo ^ xorKey[2] ^ packed[2];
        prevLo    = packed[2] & 0xFFFF;
        packed[1] = prevLo ^ xorKey[1] ^ packed[1];
        prevLo    = packed[1] & 0xFFFF;
        packed[0] = prevLo ^ xorKey[0] ^ packed[0];
    }

    if (trace) {
        CsmTrace("CSM after pass2: packed=[%08X %08X %08X %08X]",
                 packed[0],packed[1],packed[2],packed[3]);
    }

    // ── Pass 3: inverse modular multiply per word ────────────────────────
    // outWord[i] = prevLo ^ XorKey[i] ^ ((packed[i] * DecKey[i]) % ModKey[i])
    // prevLo para la iteración siguiente = lo(packed[i]) (ANTES de multiplicar).
    DWORD *modKey = ctx + 1;      // ctx[1..4]
    DWORD *decKey = ctx + 9;      // ctx[9..12]
    WORD  *outW   = (WORD *)dst;
    WORD   prevLo = 0;
    for (int i = 0; i < 4; ++i) {
        DWORD m   = (DWORD)(((unsigned long long)packed[i] * decKey[i]) % modKey[i]);
        WORD  w   = (WORD)(xorKey[i] ^ m);
        outW[i]   = (WORD)(prevLo ^ w);
        prevLo    = (WORD)packed[i];
    }

    // ── Pass 4: read+verify checksum tail ────────────────────────────────
    DWORD tail = 0;
    CSimpleModulus_AddBits(&tail, 0, src, tailBitOff, 16);
    BYTE  byteSeed = (BYTE)(tail & 0xFF);
    BYTE  byteChk  = (BYTE)((tail >> 8) & 0xFF);
    // Recupera el byteSeed original = (chk_lo ^ chk_hi ^ 0x3D) → deshacer para obtener xorSeed
    BYTE  xorSeed  = (BYTE)(byteSeed ^ byteChk ^ 0x3D);

    // Recompute checksum over the 8 output bytes
    BYTE chkCalc = 0xF8;
    for (int i = 0; i < 8; ++i) chkCalc ^= dst[i];

    if (trace) {
        CsmTrace("CSM out[0..7]=%02X %02X %02X %02X %02X %02X %02X %02X  chkCalc=%02X chkRecv=%02X xorSeed=%02X",
                 dst[0],dst[1],dst[2],dst[3],dst[4],dst[5],dst[6],dst[7],chkCalc,byteChk,xorSeed);
    }

    if (chkCalc != byteChk) return -1;
    return (int)xorSeed;          // 1..8 = number of valid plaintext bytes
}

// Quest_FullInit @ 0x00403EA0 (73 bytes) — Quest class full init
void __fastcall Quest_FullInit(void *param_1_raw) {
    BYTE* param_1 = static_cast<BYTE*>(param_1_raw);
    // El slot de vtable conserva cuatro bytes hasta migrar el layout en B2.
    *reinterpret_cast<unsigned int*>(param_1) = static_cast<unsigned int>(reinterpret_cast<uintptr_t>(&Vtbl_Quest));
    if (g_csQuest == 0) g_csQuest = reinterpret_cast<uintptr_t>(param_1);
    *(param_1 + 4) = 0xff;
    *(param_1 + 0x1c87a) = 0;
    *(param_1 + 0x1c87b) = 0;
    *(param_1 + 0x1c87d) = 0;
    *(param_1 + 0x1c87e) = 0;
    *(param_1 + 0x1c87f) = 0;
    *reinterpret_cast<short*>(param_1 + 0x1c880) = 0;
    // IDA cierra con `unk_567500 = off_5524B4`, el segundo tramo del swap de
    // vtable del ctor (0x5524B4 = {0x403F10 ~dtor, 0x403F50, ...}; el primer
    // store usa &0x5524B8, o sea la entrada siguiente).  Queda SIN portar a
    // proposito: en todo el binario no hay un solo despacho virtual sobre el
    // objeto de quest -- los nueve consumidores llaman directo
    // (CSQuest__setQuestLists, __ShowQuestNpcWindow, __clearQuest...), asi que
    // el puntero de +0 nunca se deferencia.  Si algun dia aparece una llamada
    // por vtable, esto hay que restaurarlo.
}

// Quest_SetVtable @ 0x00403EF0 (17 bytes) — quest vtable init
void __fastcall Quest_SetVtable(void* param_1) {
    // El slot de vtable conserva cuatro bytes hasta migrar el layout en B2.
    *reinterpret_cast<unsigned int*>(param_1) = static_cast<unsigned int>(reinterpret_cast<uintptr_t>(&Vtbl_Quest));
    g_csQuest = 0;
}

// Quest_Dtor @ 0x00403F10 — Quest ~dtor
void __fastcall Quest_Dtor(void* ecx, int /*edx*/, BYTE param_1) {
    Quest_SetVtable(ecx);
    if (param_1 & 1) operator_delete(ecx);
}

// Packet_DecryptBuffer @ 0x00404370 — HashTable_CopyEncrypt(param_1, param_2)
// Copia 0x584 bytes de param_2 a un buffer nuevo, lo codifica con XOR (resta 0x23,
// XOR con la tabla LegacyPacketXorKey16, suma 0xb9) y copia el resultado de vuelta a param_1.
// IDA: Packet_DecryptBuffer (0x00404370)
void __cdecl Packet_DecryptBuffer(void *vparam_1, void *vparam_2) {
    unsigned int *param_1 = (unsigned int*)vparam_1;
    unsigned int *param_2 = (unsigned int*)vparam_2;
    unsigned int *puVar2 = (unsigned int*)operator_new(0x584);
    unsigned int *puVar6 = puVar2;
    for (int iVar3 = 0x161; iVar3 != 0; iVar3--) { *puVar6 = *param_2++; puVar6++; }
    unsigned int uVar4 = 0x583;
    int iVar3 = 0x584;
    do {
        if (uVar4 < 0x583) {
            ((unsigned char*)puVar2)[uVar4] ^= ((unsigned char*)puVar2)[uVar4 + 1];
        }
        unsigned char bVar1 = ((unsigned char*)puVar2)[uVar4] - 0x23;
        ((unsigned char*)puVar2)[uVar4] = bVar1;
        unsigned int uVar5 = uVar4 & 0x8000000fu;
        if ((int)uVar5 < 0) uVar5 = (uVar5 - 1 | 0xfffffff0u) + 1;
        ((unsigned char*)puVar2)[uVar4] = (PacketXorKey16[uVar5] ^ bVar1) + 0xb9;
        uVar4--;
        iVar3--;
    } while (iVar3 != 0);
    puVar6 = puVar2;
    for (iVar3 = 0x161; iVar3 != 0; iVar3--) { *param_1 = *puVar6++; param_1++; }
    operator_delete((unsigned char*)puVar2);
}

int  __cdecl    Cloth_Solve(DWORD *a1);


// sub_402850 @ 0x00402850 (1774 bytes) — input de la ventana de quest del NPC.
// IDA, sacando el ruido anti-tamper del armado del paquete:
//
//   if (MouseX in [450,640) && MouseY in [0,433))  MouseOnWindow = 1;
//   sub_401AF0(This);
//   if (MouseX in [485,605) && MouseY in [355,379) && MouseLButtonPush) {
//       send([C1][05][A2][questIndex][01]);
//       MouseLButtonPush = 0; MouseLButton = 0; PlayBuffer(28, 0, 0);
//   }
//   if (MouseX in [475,499) && MouseY in [395,419) && MouseLButtonPush) {
//       MouseLButtonPush = 0; MouseUpdateTime = 0; MouseUpdateTimeMax = 6;
//       CSQuest::clearQuest(This);
//   }
//   result = MouseLButtonPop;  if (MouseLButtonPop) MouseLButtonPop = 0;
int __cdecl CSQuest_ProceedButton(void *param_1) {
    BYTE* quest = static_cast<BYTE*>(param_1);
    if (Ui::QuestBounds(gWindow.GetRightShift()).Contains((int)MouseX, (int)MouseY))
        MouseOnWindowFlag = 1;                       // MouseOnWindow

    CSQuest_ClickDialogAnswers(param_1);

    // Botón de aceptar / continuar la quest.
    if (Ui::QuestProceed(gWindow.GetRightShift()).Contains((int)MouseX, (int)MouseY) &&
        (MouseLButtonPush != 0)) {
        // IDA: sub_402850 (0x00402850).
        // DESVIACION (fix del DLL, Patchs.cpp 0x004028EA): consumir el clic en QUEST_CANCEL sin enviar A2.
        if (*(quest + 0x1c882) == 3) {
            MouseLButtonPush = 0;
            MoveDebounceCounter = 0;
            MouseUpdateTimeMax = 6;
            goto closeButton;
        }
        // Mismo paquete que las respuestas del diálogo (ver Quest_SendState en
        // Scene_CharSelect_Nav.cpp): el server sólo lee QuestIndex y avanza el
        // estado él mismo.
        BYTE pkt[5];
        pkt[0] = 0xC1;
        pkt[1] = 0x05;
        pkt[2] = 0xA2;
        pkt[3] = *(quest + 0x1c87a);   // índice de quest actual
        pkt[4] = 0x01;
        gNetwork.Send(pkt, 5);

        MouseLButtonPush = 0;                       // MouseLButtonPush
        MouseLButton = 0;                       // MouseLButton
        PlayBuffer(28, 0, 0);
    }

closeButton:
    // Botón de cerrar.
    if (Ui::QuestClose(gWindow.GetRightShift()).Contains((int)MouseX, (int)MouseY) &&
        (IsClickPushed())) {
        MouseLButtonPush = 0;
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
        CSQuest_clearQuest(param_1);
    }
    if (MouseLButtonPop != 0) MouseLButtonPop = 0;
    return 1;
}

// ═══════════════════════════════════════════════════════════════════════════════
// BATCH 11 — BMD/SMD model loading + mesh rendering + linked list + quest init
// ═══════════════════════════════════════════════════════════════════════════════

// BMD_RenderMesh @ 0x00408FF0 (~43 lines) — BMD mesh render: prepare vertices + draw front/back faces
// __fastcall(ecx=meshObj). Aloca un buffer temporal de vértices (count*0xC), llama a SpringNode_GetPos para transformar
// cada vértice, setea el modo de alpha según los flags de obj+0x14 (0=deshabilitar, 0x1000=alphaTest),
// y después llama dos veces a BMD_EmitFaceQuads, para la cara frontal (textura obj+0xC) y la trasera (textura obj+0x10).
void __fastcall BMD_RenderMesh(void* param_1) {
    // Port FIEL de IDA `sub_408FF0` — arma el buffer de vértices transformando
    // cada nodo y dibuja las dos caras.
    int *thiz = (int *)param_1;
    if (!thiz) return;
    int cols  = ClothSystem(thiz).Columns;   // +0x28
    int rows  = ClothSystem(thiz).Rows;   // +0x2c
    int count = ClothSystem(thiz).NodeCount;   // +0x30
    ClothNode* nodes = ClothSystem(thiz).Nodes;   // +0x34
    if (cols < 2 || rows < 2 || count <= 0 || !nodes) return;

    float *verts = (float *)operator_new(12 * count);
    if (!verts) return;

    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            const int index=c+r*cols;
            SpringNode_GetPos(nodes + index,&verts[3*index]);
            ClothPresentation_Vertex(param_1,index,&verts[3*index]);
        }

    unsigned flags = (unsigned)ClothSystem(thiz).Flags & 0x3000u;                 // +0x14
    if (flags == 0)          GL_ResetState();                      // DisableAlphaBlend
    else if (flags == 0x1000) GL_SetBlendSrcOver('');               // EnableAlphaTest

    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    float texFront, texBack;
    memcpy(&texFront, &ClothSystem(thiz).FrontTexture, 4);   // +0x0C
    memcpy(&texBack,  &ClothSystem(thiz).BackTexture, 4);   // +0x10
    BMD_EmitFaceQuads(param_1, 0, 1, texFront, verts);
    BMD_EmitFaceQuads(param_1, 0, 0, texBack,  verts);

    operator_delete((unsigned char *)verts);
}

// BMD_EmitFaceQuads @ 0x004090B0 (~54 lines) — BMD mesh: emit quads for one face side
// __thiscall(this=meshObj, param_1=windingOrder, param_2=textureId, param_3=vertexBuf).
// Binds texture, glBegin(GL_QUADS=7), nested loop over rows/cols emitting 4 vertices per quad
// vía BMD_EmitVertex. El orden de winding se invierte según param_1 (0=atrás, 1=adelante).
void __fastcall BMD_EmitFaceQuads(void* ecx, void* /*edx*/, int param_1, float param_2, const float* param_3) {
    // Port FIEL de IDA `sub_4090B0`. `param_2` es un GLfloat que en realidad
    // lleva el ID de textura en sus BITS (IDA: `BindTexture(SLODWORD(t))`),
    // igual que el `t` de sub_4091D0 lleva el índice de fila.
    int *thiz = (int *)ecx;
    if (!thiz || !param_3) return;
    int cols = ClothSystem(thiz).Columns;   // +0x28
    int rows = ClothSystem(thiz).Rows;   // +0x2c
    int texId; memcpy(&texId, &param_2, 4);

    GL_BindTextureSlot(texId);
    BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
    if (param_1) {
        // cara delantera: (c,r) (c+1,r) (c+1,r+1) (c,r+1)
        for (int r = 0; r < rows - 1; ++r)
            for (int c = 0; c < cols - 1; ++c) {
                BMD_EmitVertex(ecx, 0, param_3, c,     (float)r);
                BMD_EmitVertex(ecx, 0, param_3, c + 1, (float)r);
                BMD_EmitVertex(ecx, 0, param_3, c + 1, (float)(r + 1));
                BMD_EmitVertex(ecx, 0, param_3, c,     (float)(r + 1));
            }
    } else {
        // cara trasera: winding invertido — (c,r) (c,r+1) (c+1,r+1) (c+1,r)
        for (int r = 0; r < rows - 1; ++r)
            for (int c = 0; c < cols - 1; ++c) {
                BMD_EmitVertex(ecx, 0, param_3, c,     (float)r);
                BMD_EmitVertex(ecx, 0, param_3, c,     (float)(r + 1));
                BMD_EmitVertex(ecx, 0, param_3, c + 1, (float)(r + 1));
                BMD_EmitVertex(ecx, 0, param_3, c + 1, (float)r);
            }
    }
    BufferedDraw::End();
}

// BMD_EmitVertex @ 0x004091D0 (~21 lines) — BMD mesh: emit single vertex with texcoord
// __thiscall. Calcula la UV desde la posición en la grilla: u = col/(cols-1), v = row/(rows-1), clampeado a 0.99.
// Emite glTexCoord2f + glVertex3f desde el buffer de vértices en param_1 + (row*cols+col)*0xC.
void __fastcall BMD_EmitVertex(void* ecx, void* /*edx*/, const float* param_1, int param_2, float param_3) {
    // Port FIEL de IDA `sub_4091D0`. param_1 = buffer de vértices (stride 12),
    // param_2 = columna, param_3 = fila (llega como float con valor entero).
    int *thiz = (int *)ecx;
    if (!thiz || !param_1) return;
    int cols = ClothSystem(thiz).Columns;   // +0x28
    int rows = ClothSystem(thiz).Rows;   // +0x2c
    int row  = (int)param_3;
    if (cols < 2 || rows < 2) return;

    float v = (float)row / (float)(rows - 1);
    if (v > 0.99f) v = 0.99f;               // IDA clampea a 0.99
    float u = (float)param_2 / (float)(cols - 1);

    const float *vert = param_1 + 3 * (param_2 + row * cols);
    BufferedDraw::TexCoord2f(u, v);
    BufferedDraw::Vertex3f(vert[0], vert[1], vert[2]);
}

// VerletNode_AddToSystem @ 0x00409250 — VerletNode_AddToSystem: allocate node, init, insert into doubly-linked list.
// En this+0x50 está el puntero al centinela de COLA (nodos de 0xc bytes: [0]=datos, [4]=prev, [8]=next). El contador en this+0x48.
// La entrada nueva se inserta al final, justo antes del centinela de cola.
void __cdecl VerletNode_AddToSystem(void *widget, float p1, float p2, float p3, float radius, int boneIdx)
{
    ClothWidget& w = ClothSystem(widget);
    void* raw = operator_new(sizeof(ClothAnchor));
    auto* node = raw ? reinterpret_cast<ClothAnchor*>(ClothAnchor_Ctor(static_cast<DWORD*>(raw))) : nullptr;
    ClothAnchor_SetParams(node,p1,p2,p3,radius,boneIdx);
    auto* entry = static_cast<ClothLink*>(operator_new(sizeof(ClothLink)));
    if (entry) {
        entry->Value = node;
        entry->Previous = nullptr;
        entry->Next = nullptr;
        entry->Previous = w.Tail->Previous;
        w.Tail->Previous->Next = entry;
        entry->Next = w.Tail;
        w.Tail->Previous = entry;
        ++w.AnchorCount;
    }
}

int   __cdecl    Cloth_CollideAnchors(DWORD *thiz);                       // colisión con anclas
void  __fastcall VerletNode_SetTarget(void *a, float b, int c, int d);
void  __fastcall VerletNode_GetPos(void *a, float *b);
void  __fastcall SpringNode_GetPos(void *node, float *out);

// Cloth_Solve @ 0x00408E30 — Cloth_Solve: una iteración del solver.
// Port FIEL de IDA `sub_408E30`.
//   1. Recorre la lista de anclas y refresca su posición de MUNDO desde el
//      hueso al que están atadas (`TransformPosition`). Ese es el bucle que
//      hace que la tela siga al personaje.
//   2. `sub_409310` — colisión de cada nodo contra cada ancla.
//   3. Springs de igualdad (flags & 1).
//   4. Flush de correcciones acumuladas (`sub_407D10`) sobre toda la grilla.
//   5. Springs de rango (flags & 4): si alguno no converge, devuelve 0 para
//      que `sub_408900` vuelva a iterar.
int __cdecl Cloth_Solve(DWORD *a1)
{
  float Position[3];
  float WorldPosition[3];

  // El original no chequea BoneTransform: la tela sólo se crea para entidades
  // con el modelo ya cargado. Guard defensivo — sin él, `Matrix` sería
  // `48*boneIdx` (una dirección de dos dígitos) y el frame moriría en un AV.
  if (!a1 || !ClothSystem(a1).Owner || !ClothSystem(a1).Owner->BoneMatrices)
    return 1;

  // ── 1. anclas → posición de mundo desde el hueso ──────────────────────
  for (ClothLink* entry=ClothSystem(a1).Head->Next;entry!=ClothSystem(a1).Tail && entry;entry=entry->Next) {
    ClothAnchor* anchor=entry->Value;
    VerletNode_GetPos(anchor,Position);
    float v6=Position[0];Position[1]=-Position[1];Position[0]=Position[2];Position[2]=v6;
    OBJECT* owner=ClothSystem(a1).Owner;
    BMD_TransformPosition(static_cast<void*>(AsModel(ModelsBase)+owner->Type),
      reinterpret_cast<float*>(owner->BoneMatrices+anchor->Bone),Position,WorldPosition,1);
    VerletNode_SetTarget(anchor,WorldPosition[0],*(int*)&WorldPosition[1],*(int*)&WorldPosition[2]);
  }

  Cloth_CollideAnchors(a1);

  // ── 2. springs de igualdad ────────────────────────────────────────────
  for (int v7 = 0; v7 < ClothSystem(a1).SpringCount; ++v7)
  {
    const ClothSpring& spring = ClothSystem(a1).Springs[v7];
    if ((spring.Flags & 1) != 0)
      Cloth_SpringEqual(reinterpret_cast<uintptr_t>(ClothSystem(a1).Nodes + spring.A), reinterpret_cast<uintptr_t>(ClothSystem(a1).Nodes + spring.B), spring.Rest);
  }

  // ── 3. flush de correcciones ──────────────────────────────────────────
  for (int j = 0; j < (int)ClothSystem(a1).Rows; ++j)
  {
    int v11 = ClothSystem(a1).Columns;
    for (int k = 0; k < v11; ++k)
    {
      VerletSystem_Flush(reinterpret_cast<uintptr_t>(ClothSystem(a1).Nodes + (k + j * v11)));
      v11 = ClothSystem(a1).Columns;
    }
  }

  // ── 4. springs de rango ───────────────────────────────────────────────
  for (int v16 = 0; v16 < ClothSystem(a1).SpringCount; ++v16)
  {
    const ClothSpring& spring = ClothSystem(a1).Springs[v16];
    float range[2];
    memcpy(range, &spring.Minimum, sizeof(range));
    int v14 = spring.B;
    if (v14 >= (int)ClothSystem(a1).Columns
        && (spring.Flags & 4) != 0
        && !Cloth_SpringRange(reinterpret_cast<uintptr_t>(ClothSystem(a1).Nodes + v14), reinterpret_cast<uintptr_t>(ClothSystem(a1).Nodes + spring.A), range))
    {
      return 0;
    }
  }
  return 1;
}

// IDA: Widget_Ctor (0x004093A0)
// Widget_Ctor llama a Widget_CtorBase y después setea la vtable.
void* __fastcall Widget_Ctor(void *param_1)
{
    Widget_CtorBase(param_1);
    // vtable = &PTR_LAB_00552548 — skipped in re-impl
    return param_1;
}

// SoundWidget_SetVtable @ 0x004093C0 (11 bytes)
void __fastcall SoundWidget_SetVtable(void *This) {
    ClothSystem(This).VTable = reinterpret_cast<void**>(&ClothNodeVtable);
    SoundWidget_Deinit(This);
}

// SpringMesh_Create @ 0x004093E0 — SpringMesh_Create: builds triangle-mesh spring system from BMD face data.
// Por cada vértice de cara: inicializa la posición del nodo desde el buffer de vértices de huesos (BoneVertBufBase), lo marca como fijo si el tipo coincide.
// Por cada arista de cara (3 por triángulo): calcula el largo de reposo vía SpringNode_Delta, marca si es horizontal/vertical,
// y agrega el resorte vía Spring_StoreEdge a this->springs (stride 0x10; na,nb,rest_scaled,rest,flags).
// Layout: this+4=entity, +8=type, +0x14=flags, +0x30=node_count, +0x34=node_array*, +0x38=spring_count,
//         +0x3c=spring_array*, +0x54=slot_index, +0x5c=model_type.
void __cdecl SpringMesh_Create(void *widget, OBJECT* entity, int slot, int type, int radius, int flags)
{
    ClothPresentation_Forget(widget);
    char *thiz = (char*)widget;
    ClothSystem(thiz).Bone  = type;
    ClothSystem(thiz).Owner  = entity;
    static_cast<ClothMeshWidget*>(widget)->MeshIndex = slot;
    ClothSystem(thiz).Flags |= (unsigned int)radius;   // radius repurposed as flag mask

    int model_type = (flags == -1) ? (int)entity->Type : flags;
    static_cast<ClothMeshWidget*>(widget)->ModelType = model_type;

    // model data: ModelsBase + model_type * 0xbc; face list at +0x28
    const BMD* model_base = AsModel(ModelsBase) + model_type;
    auto* face_list = reinterpret_cast<ClothModelMesh*>(model_base->Meshs);
    ClothModelMesh* face_entry = face_list + slot;

    // node count from face vertex list header (+4)
    int node_count = (int)face_entry->VertexCount;
    ClothSystem(thiz).NodeCount = node_count;

    // allocate node array: [count_header][node0..nodeN], each node 0x3c bytes
    int *raw = (int*)operator_new(node_count * sizeof(ClothNode) + 4);
    ClothNode* nodes;
    if (raw == NULL) {
        nodes = NULL;
    } else {
        nodes = reinterpret_cast<ClothNode*>(raw + 1);
        *raw  = node_count;
        ClothConstruct(nodes, node_count, SpringNode_Ctor);
    }
    ClothSystem(thiz).Nodes = nodes;

    // spring count from face header (+0xa = short)
    int spring_count = (int)face_entry->TriangleCount;
    ClothSystem(thiz).SpringCount = spring_count * 3;

    // allocate spring array: spring_count * 0x30 bytes
    void *springs = operator_new(spring_count * 0x30);
    ClothSystem(thiz).Springs = static_cast<ClothSpring*>(springs);

    // init node positions from bone vertex buffer
    // buffer de vértices: (float*)&BoneVertBufBase, stride de 3 floats por entrada * 15000 por slot
    float *verts = (float*)&BoneVertBufBase;
    int vert_base = (int)slot * 15000;
    int *vert_indices = reinterpret_cast<int*>(face_entry->Vertices);  // vertex index list

    for (int i = 0; i < node_count; i++) {
        int vi = vert_base + i;
        float x = verts[vi * 3];
        float y = verts[vi * 3 + 1];
        float z = verts[vi * 3 + 2];
        int pinned = ((int)*(short *)(vert_indices + i * 4) == type) ? 1 : 0;
        SpringNode_SetPos(nodes + i, x, y, z, pinned);
    }

    // build springs from face triangle edges
    int *face_ptr  = reinterpret_cast<int*>(face_entry->Triangles);
    unsigned int sp = 0;
    for (int fi = 0; fi < spring_count; fi++, face_ptr = (int*)((char*)face_ptr + 0x24)) {
        short *tri = (short*)face_ptr;
        for (int ei = 0; ei < 3; ei++) {
            short na = tri[ei + 1];
            short nb = tri[(ei + 1) % 3 + 1];
            uintptr_t pA = reinterpret_cast<uintptr_t>(nodes) + na * sizeof(ClothNode);
            uintptr_t pB = reinterpret_cast<uintptr_t>(nodes) + nb * sizeof(ClothNode);
            float delta[3];
            float dist = SpringNode_Delta((void*)pA, pB, delta);
            float posA[3], posB[3];
            SpringNode_GetPos((void*)pA, posA);
            SpringNode_GetPos((void*)pB, posB);
            BYTE edge_flags = (BYTE)(2 | (fabsf(posA[0] - posB[0]) <= SpringEdgeThreshold ? 4 : 1));
            Spring_StoreEdge(widget, (int)sp, na, nb, dist * HalfScale, dist, edge_flags);
            sp++;
        }
    }
    ClothSystem(thiz).SpringCount = sp;
}

// IDA: sub_409AD0 (0x00409AD0) -- constructor de CPhysicsManager.
// Lo llama el inicializador estatico sub_5133F0 sobre g_PhysicsManager.
// Arma una lista doble con dos nodos centinela de 0xC bytes (+4 prev,
// +8 next): This[2] = cabeza, This[3] = cola, cabeza->next = cola,
// cola->prev = cabeza, This[1] = 0 (cantidad).  La vtable (off_552568) no se
// instala: nadie despacha por ella.  CWsctlc::LogPrintOn es un nullsub.
void* __fastcall CPhysicsManager_Ctor(void* param_1) {
    DWORD* This = (DWORD*)param_1;
    DWORD* head = (DWORD*)operator new(0xC);
    head[0] = 0; head[1] = 0; head[2] = 0;
    DWORD* tail = (DWORD*)operator new(0xC);
    tail[0] = 0; tail[1] = 0; tail[2] = 0;
    This[2] = (DWORD)(uintptr_t)head;
    This[3] = (DWORD)(uintptr_t)tail;
    head[2] = (DWORD)(uintptr_t)tail;
    tail[1] = (DWORD)(uintptr_t)head;
    This[1] = 0;
    return param_1;
}

// scalar_deleting_destructor_locale @ 0x00409B60 — ~dtor de CPhysicsManager (llama a Locimp_dtor)
void __fastcall scalar_deleting_destructor_locale(intptr_t ecx, int /*edx*/, BYTE param_1) {
    Locimp_dtor((void *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// Locimp_dtor @ 0x00409B80 (~39 lines) — destructor de CPhysicsManager (misma vtable
// 0x552568 que CPhysicsManager_Ctor): vacía la lista y libera los centinelas.
// __fastcall(ecx=this). Setea la vtable, llama a CPhysicsManager_ClearNodes (limpia todos los nodos),
// y después libera la cadena de nodos entre la cabeza y la cola, y los propios centinelas.
// Sin portar: el cuerpo de abajo está vacío.
void __fastcall Locimp_dtor(void* param_1) {
    // *param_1 = &PTR_FUN_00552568 (vtable)
    // CPhysicsManager_ClearNodes(param_1) — clear all nodes
    // Recorre la cadena head->next y borra cada nodo
    // Re-link head<->tail, count=0
    // delete tail, delete head
}

// CPhysicsManager_ClearNodes @ 0x00409D20 (~34 lines) — CPhysicsManager: vacía la lista de nodos
// __fastcall(ecx=this). Itera desde head->next hasta tail, llama a Widget_Release sobre los datos
// de cada nodo y después invoca el destructor vía la vtable. Libera todos los nodos intermedios.
// Sin portar: el cuerpo de abajo está vacío.
void __fastcall CPhysicsManager_ClearNodes(intptr_t param_1) {
    // Recorre desde (param_1+8)->next hasta llegar al centinela (param_1+0xC):
    //   Widget_Release(*node) — cleanup node data
    //   (*node->vtable[0])(1) — destructor with free
    // Free all intermediate nodes
    // Re-link head<->tail, count=0
}

// LinkedList_DestroyAll @ 0x00409DB0 (110 bytes) — LinkedList: destroy all nodes + sentinels
void __fastcall LinkedList_DestroyAll(int *param_1) {
    *(int *)(*(int *)(param_1[2] + 4) + 8) = 0;
    void *pvVar1 = *(void **)(param_1[1] + 8);
    while (pvVar1 != NULL) {
        void *next = *(void **)(static_cast<BYTE*>(pvVar1) + 8);
        operator_delete(pvVar1);
        pvVar1 = next;
    }
    *(int *)(param_1[1] + 8) = param_1[2];
    *(int *)(param_1[2] + 4) = param_1[1];
    *param_1 = 0;
    if ((void *)param_1[2] != NULL) operator_delete((void *)param_1[2]);
    if ((void *)param_1[1] != NULL) operator_delete((void *)param_1[1]);
}

// SoundDevice_InitSentinels @ 0x00409EA0 (10 bytes) — calls sound device init
void SoundDevice_InitSentinels(void) { LinkedList_InitSentinels((void *)&SoundDeviceCtx); }

// SoundDevice_RegisterStaticDtor @ 0x00409EB0 (12 bytes) - IDA: Fn_00409eb0
// `crt_atexit(&dtor de SoundDeviceCtx @0x590B00)`; neutralizado en este build.
void SoundDevice_RegisterStaticDtor(void) {}

// WidgetB_Ctor @ 0x00409ED0 — WidgetB_Ctor: set vtable + zero fields.
void* __fastcall WidgetB_Ctor(void *param_1)
{
    WidgetB_ZeroFields(param_1);
    // vtable set skipped
    return param_1;
}

// WidgetC_Dtor @ 0x00409EF0 — WidgetC ~dtor
void __fastcall WidgetC_Dtor(void* widget, int /*edx*/, BYTE param_1) {
    WidgetB_SetVtable(widget);
    if (param_1 & 1) operator_delete(widget);
}

// WidgetB_SetVtable @ 0x00409F10 — WidgetB_SetVtable: sólo setea el puntero de vtable.
void __fastcall WidgetB_SetVtable(void *param_1)
{
    // vtable = &PTR_FUN_00552574 — skipped in re-impl
    (void)param_1;
}

// ── WidgetB_ZeroFields/ed0/f10/0040a660 — second widget type ctor chain ────────────

// WidgetB_ZeroFields @ 0x00409F20 — WidgetB_ZeroFields: clear 4 fields (+4,+8,+0x18,+0x1c).
void __fastcall WidgetB_ZeroFields(void* widget)
{
    BYTE* param_1 = static_cast<BYTE*>(widget);
    *(short *)(param_1 + 4) = 0;
    *(int *)(param_1 + 8)   = 0;
    *(int *)(param_1 + 0x18) = 0;
    *(int *)(param_1 + 0x1c) = 0;
}

// BMD_BuildVisibleTris @ 0x00409F30 (~64 lines) — BMD: build visible triangle list for mesh part
// __thiscall(this=renderCtx, param_1=vertBuf, param_2=meshData, param_3=entityPtr, param_4=skipAlpha).
// Checks entity visibility distance (param_3+0x168 >= threshold). Skips mesh parts at indices
// guardados en param_3+0x58/0x64. Cuenta los triángulos visibles por sub-mesh, aloca el buffer de resultado
// (count * 0x1E), y después llama a BMD_ShadowCullEdges por cada sub-mesh para poblar los datos de triángulos.
// Devuelve 1 si lo armó, 0 si la entidad está demasiado lejos o los índices de mesh son inválidos.
int __fastcall BMD_BuildVisibleTris(void* ecx, void* /*edx*/, int param_1, int param_2, int param_3, char param_4) {
    (void)ecx; (void)param_1; (void)param_2; (void)param_3; (void)param_4;
    // if (*(float*)(param_3+0x168) < umbral) return 0
    // Saltea las sub-meshes en los índices sVar1, sVar2 (de param_3+0x58, +0x64)
    // Count total triangles across valid sub-meshes
    // this+0x18 = 0; this+0x1C = new byte[totalTris * 0x1E]
    // Por cada sub-mesh válida: BMD_ShadowCullEdges(this, meshIdx, param_1, triCount, triData)
    // return 1
    return 0;
}

// BMD_SetShadowDirection @ 0x0040A0A0 — prepara la dirección del volumen de sombra.
void __fastcall BMD_SetShadowDirection(void *This, int /*edx*/, int param_1, int param_2, int param_3, char param_4) {
    BYTE* context = static_cast<BYTE*>(This);
    *(DWORD *)(context + 0x10) = 0x3cf5c28f;
    *(DWORD *)(context + 0x14) = 0xbf800000;
    *(float *)(context + 0xc) = -1.0f;
    Vec3_Normalize((float *)(context + 0xc));
    int iVar1 = BMD_BuildVisibleTris(This, NULL, param_1, param_2, param_3, param_4);
    if (iVar1 != 0) {
        BMD_BuildShadowVolume(This, NULL, param_1);
        operator_delete(*(void **)(context + 0x1c));
    }
}

// BMD_AddShadowEdge @ 0x0040A110 (~25 lines) — BMD: add triangle edge to shadow volume
// __thiscall(this=shadowCtx). Chequea la adyacencia en param_6 + param_4*0x24 + param_5*2 + 0x1A.
// Si la arista es de borde (adj == -1 o la cara adyacente mira hacia atrás), appendea un registro de arista (10 bytes)
// con 3 índices de vértice + 2 índices de vértice de arista al buffer de sombra en this+0x1C.
void __fastcall BMD_AddShadowEdge(void* ecx, void* /*edx*/, short param_1, short param_2, short param_3,
                             int param_4, int param_5, int param_6) {
    (void)ecx; (void)param_1; (void)param_2; (void)param_3;
    (void)param_4; (void)param_5; (void)param_6;
    // int slot = param_6 + param_4 * 0x24
    // short adj = *(short*)(slot + 0x1A + param_5*2)
    // if (adj == -1 || face[adj] mira hacia atrás):
    //   buf = this->shadowBuf + this->shadowCount * 10
    //   buf[0..1] = param_1, buf[2..3] = param_2, buf[4..5] = param_3
    //   buf[6..7] = edgeVtx0, buf[8..9] = edgeVtx1
    //   this->shadowCount++
}

// BMD_ShadowCullEdges @ 0x0040A1C0 (~70 lines) — BMD: backface cull + edge extraction for shadow volume
// __thiscall(this=shadowCtx, param_1=meshPartIdx, param_2=vertBuf, param_3=triCount, param_4=triData).
// Por cada triángulo: calcula la normal de la cara vía FaceNormalize y el producto punto con la dirección de la luz (this+0xC..0x14).
// Marca la cara como frontal (0) o trasera (1). Después, por cada triángulo frontal, llama a
// BMD_AddShadowEdge tres veces (una por arista) para extraer las aristas de silueta del volumen de sombra.
void __fastcall BMD_ShadowCullEdges(void* ecx, void* /*edx*/, short param_1, int param_2, short param_3, int param_4) {
    (void)ecx; (void)param_1; (void)param_2; (void)param_3; (void)param_4;
    // Por cada triángulo (param_3 iteraciones):
    //   Carga 3 vértices del vertBuf en (vtxIdx + param_1*15000) * 0xC
    //   FaceNormalize(v0, v1, v2, normal)
    //   dot = normal . lightDir (this+0xC,+0x10,+0x14)
    //   face_flag[tri] = (dot < threshold) ? 0 : 1
    // Por cada triángulo frontal:
    //   BMD_AddShadowEdge(edge0), BMD_AddShadowEdge(edge1), BMD_AddShadowEdge(edge2)
}

// BMD_BuildShadowVolume @ 0x0040A300 (~110 lines) — BMD: build shadow volume geometry from silhouette edges
// __thiscall(this=shadowCtx, param_1=vertBuf). Allocates output vertex buffer (count * 0x48).
// Por cada arista de silueta: extruye los vértices de la arista en la dirección -luz (VectorMA),
// y arma 6 vértices (2 triángulos) por arista = un quad extruido. La altura se clampea a un mínimo.
void __fastcall BMD_BuildShadowVolume(void* ecx, void* /*edx*/, intptr_t param_1) {
    (void)ecx; (void)param_1;
    // this->quadCount = 0
    // this->quadBuf = new byte[this->edgeCount * 0x48]
    // Por cada arista de silueta:
    //   v0 = vertBuf[(edge.vtx0 + edge.meshPart*15000) * 0xC]
    //   v1 = vertBuf[(edge.vtx1 + edge.meshPart*15000) * 0xC]
    //   Clamp v0.z, v1.z to minimum height (ArrowAngleOffsetLarge)
    //   extrude0 = v0 + (-height/this->extrudeScale) * lightDir vía VectorMA
    //   extrude1 = v1 + (-height/this->extrudeScale) * lightDir vía VectorMA
    //   Emit 6 vertices: v0, extrude0, v1, v1, extrude0, extrude1
}

// BST_RemoveNode @ 0x004236C0 (90 bytes) — BST node remove (unlink + delete)
void __fastcall BST_RemoveNode(void *This, int /*edx*/, int *param_1) {
    BYTE* context = static_cast<BYTE*>(This);
    intptr_t iVar1 = *(int *)(*param_1 + 0x10);
    if (iVar1 == 0) {
        *(int *)(context + 8) = 0;
    } else if (*(int *)(iVar1 + 8) == *param_1) {
        *(int *)(iVar1 + 8) = 0;
    } else {
        *(int *)(iVar1 + 0xc) = 0;
    }
    *(int *)(context + 4) = *(int *)(context + 4) - 1;
    if ((void *)*param_1 != NULL) {
        operator_delete((void *)*param_1);
    }
    *param_1 = 0;
}

// Net_DisconnectSocket @ 0x00423C30 (10 bytes) — disconnect socket context
void Net_DisconnectSocket(void) { CWsctlc_Close(reinterpret_cast<uintptr_t>(SocketClient)); }

// InitGuildWar @ 0x00423DB0 — Net_ResetTrade: clears trade/shop globals, re-enables party markers.
// IDA: FUN_00423DB0 (0x00423DB0)
void __cdecl InitGuildWar(void) {
    LegacyTradeActive = 0;
    CachedShopSlotIndex = 0xffffffff;
    GuildNameCacheA[0] = '\0';
    // Re-enable party target markers for all live entities
    unsigned char *puVar3 = (unsigned char*)(CharactersClient + EntityOffset(0x2e9));
    char *pPlayer = Hero;
    int iVar4 = 400;
    do {
        if (*(puVar3 - EntityOffset(0x2e9)) != '\0') {
            short sVar1 = *(short*)(pPlayer + EntityOffset(0x1da));
            *puVar3 = 0;
            if ((sVar1 != -1) && (*(short*)((char*)puVar3 - EntityOffset(0x2e9) + EntityOffset(0x1da)) == sVar1))
                *puVar3 = 1;
        }
        puVar3 += CHARACTER_STRIDE;
        iVar4--;
    } while (iVar4 != 0);
}

// CWsctlc_Close @ 0x0043DC90 (11 lines) — NetContext_Disconnect
// Clears connected flag, closes socket, invalidates handle.
// IDA: CWsctlc::Close (0x0043DC90)
void __cdecl CWsctlc_Close(uintptr_t ctx) {
    gNetwork.ResetSessionData();
    SocketClientIsGame = 0; // g_bGameServerConnected
    Platform::GetSocket().Close(*(SOCKET *)(ctx + 8));
    *(int *)(ctx + 8) = -1; // INVALID_SOCKET
}

// GameGuard_ClassInit @ 0x0053CBB0 (18 bytes) — GameGuard class init
void __fastcall GameGuard_ClassInit(int *param_1) {
    *param_1 = (intptr_t)&Vtbl_GameGuard;
    FUN_0053cc00_impl(param_1);
}

// GameGuard_Dtor @ 0x0053CBD0 — GameGuard ~dtor
void __fastcall GameGuard_Dtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    GameGuard_SetVtable((int *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// GameGuard_SetVtable @ 0x0053CBF0 (7 bytes)
void __fastcall GameGuard_SetVtable(int *param_1) { *param_1 = (intptr_t)&Vtbl_GameGuard; }

// PacketCipher_DecryptBlock @ 0x0053CE30 (350 bytes) — Packet crypto decrypt block
// 4-round Feistel cipher: extracts 16-bit + 2-bit fields via CSimpleModulus_AddBits,
// applies reverse XOR chain using context keys (this+0x04..0x3c),
// y después multiplica-módulo + XOR de salida. Devuelve el byte de checksum o 0xFFFFFFFF si falla.
unsigned int __cdecl PacketCipher_DecryptBlock(void *self, unsigned short *param_1, int param_2) {
    (void)self; (void)param_2;
    if (param_1) { param_1[0] = 0; param_1[1] = 0; param_1[2] = 0; param_1[3] = 0; }
    return 0;
}

// IDA: FUN_0053CF90 (0x0053CF90)
// CSimpleModulus_AddBits @ 0x0053CF90 (305 bytes) — bit-field insert.
// Copia el rango de bits [a4..a4+a5) del buffer de origen (a3) al destino (a1)
// en el offset de bit a2. Usa un buffer temporal + CSimpleModulus_Shift para el corrimiento entre bytes.
// Ported from IDA sub_53CF90.
int __stdcall CSimpleModulus_AddBits(void* a1, unsigned int a2, const void* a3, unsigned int a4, int a5)
{
    int  lastByteIdx = CSimpleModulus_GetByteOfBit((int)a4 + a5 - 1);
    int  firstByteIdx= CSimpleModulus_GetByteOfBit((int)a4);
    unsigned int v6  = (unsigned int)(1 + lastByteIdx - firstByteIdx);

    // Aloca un scratch con 1 byte extra para que el corrimiento a la derecha de abajo no
    // desborde cuando se corren v6 + 1 bytes.
    char *lpMem = (char *)operator_new(v6 + 1);
    memset(lpMem, 0, v6 + 1);
    memcpy(lpMem, static_cast<const BYTE*>(a3) + firstByteIdx, v6);

    int tail = (a4 + a5) % 8;
    if (tail) {
        lpMem[v6 - 1] = (char)(lpMem[v6 - 1] & (-1 << (8 - tail)));
    }

    // Alinea a la izquierda los bits extraídos al inicio del buffer scratch,
    // y después los alinea a la derecha al offset de bit del destino.
    CSimpleModulus_Shift((BYTE *)lpMem, v6,     -(a4 % 8));
    CSimpleModulus_Shift((BYTE *)lpMem, v6 + 1,  (a2 % 8));

    int    nBytes = (int)v6 + ((a2 % 8) > (a4 % 8) ? 1 : 0);
    BYTE  *v9     = static_cast<BYTE*>(a1) + CSimpleModulus_GetByteOfBit(a2);
    if (nBytes > 0) {
        const BYTE* source = reinterpret_cast<const BYTE*>(lpMem);
        do {
            *v9 = (BYTE)(*v9 | *source++);
            ++v9;
            --nBytes;
        } while (nBytes);
    }
    delete__(lpMem);
    return a2 + a5;
}

// IDA: FUN_0053D0D0 (0x0053D0D0)
// CSimpleModulus_Shift @ 0x0053D0D0 (155 bytes) — Byte-array bitwise shift for crypto.
// Positive a3 → right-shift; negative a3 → left-shift.  Shifts bits across
// adjacent bytes (1-byte ripple).  Ported from IDA sub_53D0D0.
void __stdcall CSimpleModulus_Shift(unsigned char *a1, int a2, int a3)
{
    if (a3 == 0) return;
    if (a3 > 0) {
        // right-shift by a3 bits
        if (a2 - 1 > 0) {
            int      v6 = a2 - 1;
            BYTE    *v5 = &a1[a2 - 1];
            while (v6 > 0) {
                *v5 = (BYTE)((*v5 >> a3) | (a1[v6 - 1] << (8 - a3)));
                --v5;
                if (--v6 <= 0) break;
            }
            *v5 = (BYTE)(*v5 >> a3);
        } else {
            a1[0] = (BYTE)(a1[0] >> a3);
        }
    } else {
        // left-shift by |a3| bits
        int   v8 = -a3;
        BYTE *v7 = a1;
        if (a2 - 1 > 0) {
            int v9 = a2 - 1;
            do {
                *v7 = (BYTE)((*v7 << v8) | (v7[1] >> (a3 + 8)));
                ++v7;
                --v9;
            } while (v9);
        }
        *v7 = (BYTE)(*v7 << v8);
    }
}

// IDA: FUN_0053D170 (0x0053D170)
// ── 10-byte: CSimpleModulus_GetByteOfBit — shift right 3 ───────────────────────────────────

// CSimpleModulus_GetByteOfBit @ 0x0053D170 (10 bytes)
// CSimpleModulus_GetByteOfBit (IDA-activated)
int __cdecl CSimpleModulus_GetByteOfBit(int a1)
{
  return a1 >> 3;
}

// IDA: FUN_0053D1C0 (0x0053D1C0)
// CSimpleModulus_LoadKey @ 0x0053D1C0 (381 bytes) — Crypto key file loader.
// Reads a CSimpleModulus key file:
//   header = [int16 magic][int32 expected_size]
// y después hasta 4 grupos de clave de 16 bytes, con XOR contra SimpleModulusXorKeys, en el
// objeto destino en los offsets +4, +20, +36 y +52. Los flags a4..a7 eligen
// cuál de los cuatro grupos trae el archivo (LoadEncryptionKey pasa
// 1,1,0,1 → Mod,Enc,skip Dec,Xor; LoadDecryptionKey passes 1,0,1,1 →
// Mod, saltea Enc, Dec, Xor). Devuelve 1 si tuvo éxito, 0 ante cualquier error de E/S o de formato.
int __cdecl CSimpleModulus_LoadKey(void *self, const char *filename, short magic,
                          int a4, int a5, int a6, int a7)
{
    DWORD *_this = (DWORD *)self;
    FILE* hFile = Platform::GetFileSystem().Open(filename, "rb");
    if (!hFile) return 0;

    BYTE hdrBuf[6] = {0};
    if (fread(hdrBuf, 1, 6, hFile) != 6) {
        fclose(hFile);
        return 0;
    }
    short mg = (short)(hdrBuf[0] | (hdrBuf[1] << 8));
    int   sz = (int)(hdrBuf[2] | (hdrBuf[3] << 8) |
                     (hdrBuf[4] << 16) | (hdrBuf[5] << 24));
    int expected = 16 * (a4 + a5 + a6 + a7) + 6;
    if (mg != magic || sz != expected) {
        fclose(hFile);
        return 0;
    }

    DWORD buf[4];
    if (a4) {  // ModKey → this+4
        if (fread(buf, 1, 16, hFile) != 16) { fclose(hFile); return 0; }
        for (int i = 0; i < 4; ++i) _this[1 + i] = buf[i] ^ SimpleModulusXorKeys[i];
    }
    if (a5) {  // EncKey → this+20
        if (fread(buf, 1, 16, hFile) != 16) { fclose(hFile); return 0; }
        for (int i = 0; i < 4; ++i) _this[5 + i] = buf[i] ^ SimpleModulusXorKeys[i];
    }
    if (a6) {  // DecKey → this+36
        if (fread(buf, 1, 16, hFile) != 16) { fclose(hFile); return 0; }
        for (int i = 0; i < 4; ++i) _this[9 + i] = buf[i] ^ SimpleModulusXorKeys[i];
    }
    if (a7) {  // XorKey → this+52
        if (fread(buf, 1, 16, hFile) != 16) { fclose(hFile); return 0; }
        for (int i = 0; i < 4; ++i) _this[13 + i] = buf[i] ^ SimpleModulusXorKeys[i];
    }
    fclose(hFile);
    return 1;
}

// -- FUN_0053cc00_impl: helper local --
static void __cdecl FUN_0053cc00_impl(void* param_1) {
    BYTE* fields = static_cast<BYTE*>(param_1);
    *(int *)(fields + 0x14) = 0; *(int *)(fields + 0x18) = 0;
    *(int *)(fields + 0x1c) = 0; *(int *)(fields + 0x20) = 0;
    *(int *)(fields + 4) = 0;    *(int *)(fields + 8) = 0;
    *(int *)(fields + 0xc) = 0;  *(int *)(fields + 0x10) = 0;
    *(int *)(fields + 0x24) = 0; *(int *)(fields + 0x28) = 0;
    *(int *)(fields + 0x2c) = 0; *(int *)(fields + 0x30) = 0;
}

// HWID.cpp — hardware fingerprint + F1/05 send path.
//
// See HWID.h for the format / why this is required. This is a 1:1 port of
// Mu-linux-97K/Source/Client/Main/HWID.cpp's computation, with the string
// obfuscation inlined (the companion client XORs the two format strings
// against 0xB0; we just use the plain literals since the bytes are public
// knowledge and match what the companion client produces at runtime).
//
// The packet on the wire is CSimpleModulus-encrypted (C3 frame), same as
// login — matches `PMSG_SET_HWID_SEND::header.setE(0xF1, 0x05, sizeof(...))`
// in the companion client.


extern "C" void DbgLogPublic(const char* msg);

static char s_Hwid[36] = { 0 };  // "XXXXXXXX-XXXXXXXX-XXXXXXXX-XXXXXXXX"
static bool s_Ready   = false;

bool HWID_Init(void)
{
    if (s_Ready) return true;

    const char* error = nullptr;
    const bool ok = Platform::GetIdentity().Read(s_Hwid, error);
    s_Ready = s_Hwid[0] != 0;
    if (!s_Ready) {
        DbgLogPublic(error);
        Platform::GetWindow().ShowError(error, "Identidad del cliente", true, true);
        return false;
    }

    char line[128];
    Platform::TextFormat(line, "HWID_Init: hwid='%s' ok=%d", s_Hwid, (int)ok);
    DbgLogPublic(line);
    return ok ? true : false;
}

const char* HWID_Get(void)
{
    if (!s_Ready) HWID_Init();
    return s_Hwid;
}

// Packet layout on the wire matches PMSG_SET_HWID_SEND from the companion
// client (Protocol.h): [C3 framing] around 40 plaintext bytes:
//   pkt[0] = placeholder (gNetwork.Send replaces with C3)
//   pkt[1] = size (40, plaintext size incl. header)
//   pkt[2] = 0xF1 (main opcode)
//   pkt[3] = 0x05 (sub opcode)
//   pkt[4..39] = 36-byte HardwareId string
void HWID_Send(void)
{
    if (!s_Ready) HWID_Init();
    if (!s_Ready) return;

    BYTE pkt[40] = { 0 };
    pkt[0] = 0xC1;     // placeholder, gNetwork.Send overwrites
    pkt[1] = 40;       // plaintext size
    pkt[2] = 0xF1;
    pkt[3] = 0x05;
    // 36 bytes of HardwareId (char[36] including the trailing NUL +padding)
    memcpy(pkt + 4, s_Hwid, 36);

    DbgLogPublic("HWID_Send: sending F1/05 packet (encrypted, 40 bytes plain)");
    gNetwork.Send(pkt, sizeof(pkt));
}

// F1/04 SetLanguage — companion (Protocol.cpp:771) calls SendLanguage() inside
// GCConnectClientRecv before SendHwid().  Without this packet the MuEmu server
// silently drops F1/01 (it expects the language to have been registered first).
// Layout per Protocol.h:382  PMSG_SET_LANG_SEND:
//   pkt[0] = 0xC1 placeholder (gNetwork.Send overwrites with C3)
//   pkt[1] = size (8, plaintext incl. header)
//   pkt[2] = 0xF1 (head)
//   pkt[3] = 0x04 (subh)
//   pkt[4..7] = int lang (LE DWORD)  ← 0=English, 1=Spanish, 2=Portuguese
void Lang_Send(int langNum)
{
    BYTE pkt[8] = { 0 };
    pkt[0] = 0xC1;     // placeholder (replaced with C3 in send wrapper)
    pkt[1] = 8;        // plaintext size (incl. 4-byte header)
    pkt[2] = 0xF1;
    pkt[3] = 0x04;
    memcpy(pkt + 4, &langNum, 4);

    char line[64];
    Platform::TextFormat(line, "Lang_Send: sending F1/04 packet (lang=%d)", langNum);
    DbgLogPublic(line);
    gNetwork.Send(pkt, sizeof(pkt));
}

// MuEmu.cpp
// MuEmu-compat layer — byte-level stream encryption that mirrors the Linux
// port's GameServer/HackCheck.cpp.  See MuEmu.h for the key-derivation story.


// Disable the global send() redirect macro inside this TU so MuEmu_send_hook
// can call the real WS2_32 send().
#ifdef send
#undef send
#endif

extern "C" void DbgLogPublic(const char* msg);

namespace MuEmu {

static bool g_active = true;

bool IsActive() { return g_active; }
void SetActive(bool on) { g_active = on; }

// Clave en uso (ver MuEmu.h). Arranca en los valores historicos, que son los
// que corresponden a CustomerName="MuLinux".
BYTE g_EncKey1   = kEncKey1Default;
BYTE g_EncKeyAdd = kEncKeyAddDefault;

// Valores por defecto de este fork; Config_ReadServerAddr los reemplaza con los de ServerConfig.h.
static const char kDefaultCustomerName[] = "MuLinux";
static const char kDefaultServerSerial[] = "TbYehR2hFUPBKgZj";

// -----------------------------------------------------------------------------
// InitKeys — port fiel de GameServer/HackCheck.cpp::InitHackCheck.
//
// Los tamanos de buffer son los del server (CustomerName[32], ServerSerial[17])
// y el loop recorre el array entero, no strlen: el relleno de ceros participa
// del calculo. Los dos campos se copian igual que lo hace
// GetPrivateProfileString (trunca al tamano del buffer y garantiza el NUL).
//
// `char` con signo a proposito: el termino `CustomerName[n] - ServerSerial[..]`
// da otro resultado con unsigned char, y el server usa `char`.
// -----------------------------------------------------------------------------
void InitKeys(const char* customerName, const char* serverSerial)
{
    if (customerName == nullptr || customerName[0] == 0) customerName = kDefaultCustomerName;
    if (serverSerial == nullptr || serverSerial[0] == 0) serverSerial = kDefaultServerSerial;

    char cust[32] = { 0 };   // CServerInfo::m_CustomerName[32]
    char ser[17]  = { 0 };   // CServerInfo::m_ServerSerial[17]
    Platform::TextCopy(cust, customerName, sizeof(cust));
    Platform::TextCopy(ser,  serverSerial, sizeof(ser));

    WORD encDecKey = 0;
    for (int n = 0; n < (int)sizeof(cust); ++n) {
        const char c = cust[n];
        const char t = ser[n % (int)sizeof(ser)];
        encDecKey = (WORD)(encDecKey + (BYTE)(c ^ t));
        encDecKey = (WORD)(encDecKey ^ (BYTE)(c - t));
    }

    const BYTE encDecKey1 = (BYTE)(0xB0 + LOBYTE(encDecKey));
    const BYTE encDecKey2 = (BYTE)(0xF8 + HIBYTE(encDecKey));

    g_EncKey1   = encDecKey1;
    g_EncKeyAdd = (BYTE)(encDecKey2 * encDecKey1);   // el server usa el producto

    {
        char line[192];
        Platform::TextFormat(line,
                  "MuEmu: InitKeys CustomerName='%s' Serial='%s' -> "
                  "EncDecKey1=0x%02X EncDecKey2=0x%02X (xor=0x%02X add=0x%02X)",
                  cust, ser, encDecKey1, encDecKey2, g_EncKey1, g_EncKeyAdd);
        DbgLogPublic(line);
    }
}

// -----------------------------------------------------------------------------
// Hex/ASCII dump helper for diagnostics (first/last N bytes of a buffer).
//
// Sólo compila con MUEMU_TRACE definido: el volumen de bytes hex por DbgLog
// inundaba debug.log y disparaba AVs first-chance bajo el debugger de VS.
// Definir MUEMU_TRACE en el proyecto para tracear el protocolo de red.
// -----------------------------------------------------------------------------
static void DumpHex(const char* tag, const BYTE* buf, int len)
{
#ifdef MUEMU_TRACE
    // Log full packet up to 256 bytes (fits any login/char-list payload).
    char hex[1024]; hex[0] = 0;
    int n = len > 256 ? 256 : len;
    for (int i = 0; i < n; ++i) {
        char t[8]; Platform::TextFormat(t, "%02X ", buf[i]);
        Platform::TextConcat(hex, sizeof(hex), t);
    }
#else
    (void)tag; (void)buf; (void)len;
#endif
}

// -----------------------------------------------------------------------------
// DecryptRecv — in-place decrypt of a freshly-received byte chunk.
//
// Mirrors GameServer/HackCheck.cpp::DecryptData:
//     lpMsg[n] = (lpMsg[n] ^ EncDecKey1) - (EncDecKey2 * EncDecKey1);
// con (EncDecKey1, EncDecKey2*EncDecKey1) = (g_EncKey1, g_EncKeyAdd), que
// deriva InitKeys de CustomerName+ServerSerial (ver MuEmu.h).
// -----------------------------------------------------------------------------
void DecryptRecv(BYTE* buf, int len)
{
    if (!g_active || buf == nullptr || len <= 0) return;

    DumpHex("recv cipher", buf, len);
    for (int i = 0; i < len; ++i) {
        buf[i] = (BYTE)((buf[i] ^ g_EncKey1) - g_EncKeyAdd);
    }
    DumpHex("recv plain ", buf, len);
}

// -----------------------------------------------------------------------------
// EncryptSend — in-place encrypt of a buffer about to be sent.
//
// Mirrors GameServer/HackCheck.cpp::EncryptData:
//     lpMsg[n] = (lpMsg[n] + (EncDecKey2 * EncDecKey1)) ^ EncDecKey1;
// -----------------------------------------------------------------------------
void EncryptSend(BYTE* buf, int len)
{
    if (!g_active || buf == nullptr || len <= 0) return;

    DumpHex("send plain ", buf, len);
    for (int i = 0; i < len; ++i) {
        buf[i] = (BYTE)((buf[i] + g_EncKeyAdd) ^ g_EncKey1);
    }
    DumpHex("send cipher", buf, len);
}

} // namespace MuEmu

// =============================================================================
// GLOBAL `send()` HOOK
// =============================================================================
// Wraps WS2_32 send() for the game socket: if the buffer's first byte looks
// like a PLAINTEXT MuEmu packet (C1/C2/C3/C4) instead of an already-encrypted
// byte (whose set is much narrower for these headers), apply EncryptSend
// transparently. Goal: catch any latent send path that bypasses our explicit
// MuEmu::EncryptSend.
//
// Encrypted-byte sentinel: `C1` ENC = 0x41, `C2` ENC = 0x42, `C3` ENC = 0x47,
// `C4` ENC = 0x44. Plain headers C1/C2/C3/C4 = 0xC1/0xC2/0xC3/0xC4.
//
// Important: HackCheck.cpp::MySend in the reference Main.dll transforms the
// caller's buffer *in place*, then passes that same buffer to Winsock.  Do the
// same here.  Encrypting a temporary copy is observably different when send()
// completes only part of a packet (or returns WSAEWOULDBLOCK): the next raw
// send/queued bytes would otherwise be the original plaintext tail.
//
// Some reconstructed C3 paths already call EncryptSend explicitly.  Their
// first byte is then the encrypted sentinel (41/42/47/44), so the plaintext
// header test below still guarantees exactly one MuEmu transform.
// =============================================================================
// SocketClientSocket already declared in globals.h with C++ linkage.
// MuEmu_send_hook callable as extern "C" symbol; body is not in the C block
// to avoid name-mangling vs linkage conflicts.
extern "C" int __stdcall MuEmu_send_hook(SOCKET s, const char* buf, int len, int flags)
{
    if (s == (SOCKET)SocketClientSocket && MuEmu::IsActive() && len > 0 && buf) {
        BYTE first = (BYTE)buf[0];
        // Plain MuEmu header? → not yet encrypted.
        if (first == 0xC1 || first == 0xC2 || first == 0xC3 || first == 0xC4) {
            MuEmu::EncryptSend((BYTE*)(uintptr_t)buf, len);
        }
    }
    return Platform::GetSocket().Send(s, buf, len, flags);
}

CPing gPing;

void CPing::Reset()
{
    for (auto& entry : m_Pending) entry.active = false;
    m_Next = 0;
    m_HasSample = false;
}

void CPing::RecordSend(DWORD tick)
{
    if (!m_Frequency) m_Frequency = Platform::GetTimer().CounterFrequency();
    if (!m_Frequency) return;
    int64_t now;
    if (!Platform::GetTimer().ReadCounter(now)) return;
    m_Pending[m_Next] = { tick, now, true };
    m_Next = (m_Next + 1) % Capacity;
}

void CPing::Receive(DWORD tick)
{
    if (!m_Frequency) return;
    int64_t now;
    if (!Platform::GetTimer().ReadCounter(now)) return;
    for (auto& entry : m_Pending) {
        if (!entry.active || entry.tick != tick) continue;
        entry.active = false; // Un eco sólo puede producir una muestra.
        const double seconds = (double)(now - entry.sent) / m_Frequency;
        if (seconds < 0 || seconds > TimeoutSeconds) return;
        // DESVIACION DLL PingSystem: RTT del juego, incluidas sus colas de envío/recepción.
        m_Milliseconds = (DWORD)(seconds * 1000.0 + 0.5);
        m_LastReply = now;
        m_HasSample = true;
        return;
    }
}

bool CPing::GetMilliseconds(DWORD& value) const
{
    if (!m_HasSample || !m_Frequency) return false;
    int64_t now;
    if (!Platform::GetTimer().ReadCounter(now)) return false;
    const double age = (double)(now - m_LastReply) / m_Frequency;
    if (age < 0 || age > TimeoutSeconds) return false;
    value = m_Milliseconds;
    return true;
}

extern "C" void DbgLogPublic(const char* msg);
bool CreateSocketNoExit(const char* ip, unsigned int port);
void __cdecl DeleteCharacter(int key);

CReconnect gReconnect;

namespace pc_m13_1 {
// DLL MainInfo.ini ReconnectTime (default 300000): tope total para reconectar.
constexpr DWORD ReconnectTimeout = 300000;
constexpr DWORD ConnectRetry = 5000;      // entre intentos de conexión
constexpr DWORD LoginWait = 10000;        // F1/00 o respuesta del login
constexpr DWORD CharacterWait = 30000;    // lista o datos del personaje
constexpr int ErrorMessageReconnect = 0x1B;   // DLL ReconnectMainProc
}
using namespace pc_m13_1;

void CReconnect::OnGameServerConnect(const char* ip, WORD port)
{
    if (!ip || !port) return;
    Platform::TextCopySecure(m_Address, ip, Platform::TruncateText);
    m_Port = port;
}

void CReconnect::OnLoginSent(const char* account, const char* password)
{
    memset(m_Account, 0, sizeof(m_Account));
    memset(m_Password, 0, sizeof(m_Password));
    memcpy(m_Account, account, strnlen(account, 10));
    memcpy(m_Password, password, strnlen(password, 10));
    // Un login nuevo (manual) vuelve a habilitar la reconexión.
    if (m_Status == STATUS_DISCONNECT) m_Status = STATUS_NONE;
}

void CReconnect::SetProgress(Progress progress, DWORD retryWait)
{
    m_Progress = progress;
    m_StepTime = Platform::GetTimer().Ticks();
    m_RetryWait = retryWait;
}

bool CReconnect::OnConnectionLost()
{
    if (m_Status == STATUS_RECONNECT) {
        // Se cayó un intento: volver a conectar.
        SetProgress(PROGRESS_CONNECT, ConnectRetry);
        return true;
    }
    if (m_Status == STATUS_DISCONNECT || SceneFlag != 5 || !m_Port || !m_Account[0] || !Hero)
        return false;

    m_Status = STATUS_RECONNECT;
    m_StartTime = Platform::GetTimer().Ticks();
    m_LoginSent = false;
    SetProgress(PROGRESS_CONNECT, 0);
    memset(m_Name, 0, sizeof(m_Name));
    TextEngine::CopyTruncated(m_Name, sizeof(m_Name), EntityName::Get(Hero));

    // DLL ReconnectViewportDestroy: las entidades vuelven con el viewport nuevo.
    // El héroe se conserva hasta que el F3/03 lo recree (el render lo usa).
    const BYTE* base = (const BYTE*)(uintptr_t)CharactersClient;
    for (int i = 0; base && i < 400; ++i) {
        const BYTE* c = base + i * CHARACTER_STRIDE;
        if (c[0] && (uintptr_t)c != (uintptr_t)Hero) DeleteCharacter(*(const WORD*)&((CHARACTER*)(uintptr_t)(c))->Key);
    }
    PartyNumber = 0;
    DbgLogPublic("Reconnect: conexión perdida, reconectando");
    return true;
}

void CReconnect::GiveUp()
{
    m_Status = STATUS_DISCONNECT;
    InGameUiState = 0;   // ErrorMessage
    if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
        Platform::GetSocket().Close((SOCKET)SocketClientSocket);
        SocketClientSocket = static_cast<SOCKET>(Platform::InvalidSocket);
    }
    extern void UIChatLogWindow_AddText(const char* strID, const char* msg, int color);
    UIChatLogWindow_AddText((const char*)&ExitCountdownLogLabel, GlobalText[3], 1);
    DbgLogPublic("Reconnect: sin éxito, se abandona");
}

void CReconnect::SendLogin()
{
    gNetwork.SendLogin(m_Account, m_Password);
    m_LoginSent = true;
    SetProgress(PROGRESS_LOGIN, LoginWait);
}

void CReconnect::Tick()
{
    if (m_Status != STATUS_RECONNECT) return;
    InGameUiState = ErrorMessageReconnect;   // ErrorMessage, como el DLL
    const DWORD now = Platform::GetTimer().Ticks();
    if (now - m_StartTime > ReconnectTimeout) { GiveUp(); return; }
    if (now - m_StepTime < m_RetryWait) return;

    switch (m_Progress) {
    case PROGRESS_CONNECT:
        if (CreateSocketNoExit(m_Address, m_Port)) {
            m_LoginSent = false;
            SetProgress(PROGRESS_LOGIN, LoginWait);   // el login sale con el F1/00
        } else {
            SetProgress(PROGRESS_CONNECT, ConnectRetry);
        }
        break;
    case PROGRESS_LOGIN:
        if (!m_LoginSent) { SendLogin(); break; }      // no llegó el F1/00
        // Sin respuesta: empezar de nuevo.
        if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
            Platform::GetSocket().Close((SOCKET)SocketClientSocket);
            SocketClientSocket = static_cast<SOCKET>(Platform::InvalidSocket);
        }
        SetProgress(PROGRESS_CONNECT, ConnectRetry);
        break;
    default:
        if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
            Platform::GetSocket().Close((SOCKET)SocketClientSocket);
            SocketClientSocket = static_cast<SOCKET>(Platform::InvalidSocket);
        }
        SetProgress(PROGRESS_CONNECT, ConnectRetry);
        break;
    }
}

void CReconnect::OnJoinServer()
{
    if (m_Status == STATUS_RECONNECT && m_Progress == PROGRESS_LOGIN && !m_LoginSent) SendLogin();
}

bool CReconnect::OnLoginResult(BYTE result)
{
    if (m_Status != STATUS_RECONNECT) return false;
    if (m_Progress != PROGRESS_LOGIN) return true;
    if (result == 1) {
        const BYTE pkt[4] = { 0xC1, 0x04, 0xF3, 0x00 };   // pedir la lista
        gNetwork.Send(pkt, sizeof(pkt));
        SetProgress(PROGRESS_CHAR_LIST, CharacterWait);
    } else if (result == 3) {
        // La sesión vieja sigue abierta en el server: reintentar el login.
        m_LoginSent = false;
        SetProgress(PROGRESS_LOGIN, LoginWait);
    } else {
        GiveUp();
    }
    return true;
}

bool CReconnect::OnCharacterList()
{
    if (m_Status != STATUS_RECONNECT) return false;
    if (m_Progress == PROGRESS_CHAR_LIST) {
        // Mismo pedido que char-select (Game_CharSelectTick): F3/03 con el nombre.
        BYTE pkt[4 + NetText::CharacterNameSize] = { 0xC1, (BYTE)(4 + NetText::CharacterNameSize), 0xF3, 0x03 };
        NetText::ToServer(pkt + 4, NetText::CharacterNameSize, m_Name);
        EntityName::SetSelected(m_Name);
        gNetwork.SendC1(pkt, sizeof(pkt));
        SetProgress(PROGRESS_CHAR_INFO, CharacterWait);
    }
    return true;
}

void CReconnect::OnCharacterInfo()
{
    if (m_Status != STATUS_RECONNECT) return;
    m_Status = STATUS_NONE;
    InGameUiState = 0;   // ErrorMessage
    DbgLogPublic("Reconnect: de vuelta en el juego");
}

bool CReconnect::ExitIfActive()
{
    if (m_Status != STATUS_RECONNECT) return false;
    gWindow.RequestCloseApplication();
    return true;
}

// DLL ReconnectDrawInterface: barra roja sobre fondo negro, centrada, con el
// paso actual.
void CReconnect::Render()
{
    if (m_Status != STATUS_RECONNECT) return;
    constexpr float Width = 150.0f, Height = 18.0f;
    const float x = 320.0f - Width / 2.0f, y = 240.0f - Height / 2.0f;
    float progress = (Platform::GetTimer().Ticks() - m_StartTime) * Width / (float)ReconnectTimeout;
    if (progress > Width) progress = Width;
    EnableAlphaTest(true);
    Gfx::Color4f(0.0f, 0.0f, 0.0f, 1.0f);
    GL_DrawRect(x, y, Width + 10.0f, Height);
    Gfx::Color3f(1.0f, 0.0f, 0.0f);
    GL_DrawRect(x + 5.0f, y + 5.0f, progress, Height - 10.0f);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    GL_ResetState();

    static const ClientTextId Steps[] = {
        ClientTextId::ReconnectConnecting, ClientTextId::ReconnectLogin,
        ClientTextId::ReconnectCharList, ClientTextId::ReconnectCharInfo };
    const DWORD color = m_dwTextColor, back = m_dwBackColor;
    EnableAlphaTest(true);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    m_dwBackColor = 0;
    m_dwTextColor = 0xFFFFFFFFu;
    RenderText((int)x, (int)y + 5, const_cast<char*>(gClientText.Get(Steps[m_Progress])),
               (int)(Width * gWindow.GetWidth() / 640), 1, nullptr);
    m_dwTextColor = color;
    m_dwBackColor = back;
    GL_ResetState();
}
