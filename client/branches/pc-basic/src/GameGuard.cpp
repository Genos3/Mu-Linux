// GameGuard.cpp — merged from GameGuard_InitTrampoline.cpp, GameGuard_LegacyHealth.cpp, GameGuard_Packet.cpp.

#include "stdafx.h"
#include "globals.h"
#include "functions.h"
#include "structs.h"
#include "Text.h"

// GameGuard_InitTrampoline.cpp


// GameGuard_InitTrampoline @ 0x0053DE60 — jump stub → FUN_0053d890 __thiscall (GameGuard init2, 773 lines).
// NOP — GameGuard is intentionally disabled in development builds.
void __cdecl GameGuard_InitTrampoline(void) {}

// GameGuard_LegacyHealth.cpp — arranque de nProtect (desactivado) y GameGuard_HealthCheck.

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
// GameGuard_PreInitNPGameMon @ 0x0053D430 (325 bytes) — PreInitNPGameMon(gameName)
//
// Arranca nProtect GameGuard. Singleton: sale si lpParameter ya esta seteado.
// Aloca el contexto de 0x34C bytes, instala su propio TopLevelExceptionFilter,
// llama FUN_0053d890 (el init grande, 4130 bytes) y restaura el filtro anterior.
//
// FUN_0053d890 lanza DOS procesos de nProtect y es donde se veia el splash:
//   1. GameGuard.des  — CreateProcess + WaitForSingleObject(INFINITE), espera exit 1877
//   2. GameMon.des    — CreateProcess(CREATE_SUSPENDED) + ResumeThread
// El banner lo dibujan ESOS procesos; el cliente no tiene codigo de splash.
//
// Desactivada a proposito: los .des son binarios propietarios de nProtect que no
// estan (ni pueden estar) en el repo, y sin ellos la cadena real aborta el arranque.
void __cdecl GameGuard_PreInitNPGameMon(unsigned char *gameName) {
    (void)gameName;
}

// GameGuard_HealthCheck @ 0x0053EA90 (44 lines) — GameGuard per-tick health check
// Checks GG process status, heartbeat event, returns error codes.
// In our build, GameGuard is disabled — return 0x755 (OK/running).
int __cdecl GameGuard_HealthCheck(void *param) {
    (void)param;
    return 0x755; // GG status OK
}

// GameGuard_Packet.cpp


// CSimpleModulus key-load wrappers, extracted with the GameGuard helpers.
BOOL __cdecl CSimpleModulus_LoadEncryptionKey(DWORD *self, const char *fn) {
    return CSimpleModulus_LoadKey(self, fn, 0x1112, 1, 1, 0, 1);
}

BOOL __cdecl CSimpleModulus_LoadDecryptionKey(DWORD *self, const char *fn) {
    return CSimpleModulus_LoadKey(self, fn, 0x1112, 1, 0, 1, 1);
}

// GameGuard_PacketHandler @ 0x004070D0 (~379 lines) — GameGuard packet handler (anti-tamper dispatch)
// Handles GameGuard message IDs 0x3E9..0x3F8. Key behaviors:
//   0x3E9/0x3EA: format param_2 into error string, show MessageBox
//   0x3F3: show error MessageBox, call CloseHack
//   0x3F4/0x3F5: format error with param_1, MessageBox, CloseHack
//   0x3F6: format error with param_2, MessageBox, CloseHack
//   0x3F8: XOR-encrypt packet with 32-byte hardcoded key {0xe7,0x6d,0x3a,...},
//           build C1 packet, lookup serial in MAIN_HASH_CLASS, send via socket
//   default: return 1
// Contains anti-tamper patterns: repeated key init forward+reverse, dead code.
int __stdcall GameGuard_PacketHandler(int param_1, int param_2) {
    (void)param_1; (void)param_2;
    // switch(param_1):
    //   case 0x3E9/0x3EA: Platform::TextFormat(buf, param_2_template, param_2); MessageBoxA; CloseHack
    //   case 0x3F3: MessageBoxA(error); CloseHack(g_hWnd, true)
    //   case 0x3F4: Platform::TextFormat(buf, template, param_1); MessageBoxA; CloseHack
    //   case 0x3F5: Platform::TextFormat(buf, template, param_2)
    //   case 0x3F6: Platform::TextFormat(buf, param_2_template, param_2); MessageBoxA; CloseHack
    //   case 0x3F8: build XOR-encrypted C1 packet:
    //     32-byte key = {0xe7,0x6d,0x3a,0x89,0xbc,0xb2,0x9f,0x73,...}
    //     XOR payload with key[i%32] ^ prev_byte
    //     Lookup serial in MAIN_HASH_CLASS, send packet via socket
    //   default: return 1
    return 1;
}
