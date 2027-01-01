// Runtime.cpp — merged from Runtime_Externs.cpp, Runtime_Linker.cpp, Runtime_Medium.cpp, Runtime_Small.cpp, System_Legacy.cpp.

#include "stdafx.h"
#include "globals.h"
#include "functions.h"
#include "Net.h"
#include "ChatListBox.h"
#include "structs.h"
#include "Text.h"
#include "BuffBar.h"
#include "ClothTypes.h"
#include "TextCore.h"
#include "ClothPresentation.h"
#include "ITimer.h"
#include "IInput.h"
#include "IFileSystem.h"
#include "Reconnect.h"
#include "MiniMap.h"
#include "MoveList.h"
#include "MapManager.h"
#include "ContentCatalog.h"
#include "Gfx.h"
#include "IAudio.h"
#include "ItemDefines.h"
#if defined(_WIN32) && !defined(__DREAMCAST__)
#include <intrin.h>
#endif

// Runtime_Externs.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones definidas en otros modulos -------------------
// Cloth_Integrate vive en Scene/Scene_CharSelect_Nav.cpp y Cloth_Solve en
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


// ChatListBox_ScrollByN @ 0x0040E330 — NO es "Timer_Advance": es el ciclador del TAMAÑO
// del historial del ChatListBox (tecla F4 y botón 2 del popup del chat).
// Cicla this[35] (visible row count, +0x8C): 3 → 6 → 30 → 6 …, alternando
// g_bUseChatListBox, y después re-scrollea.
//
// Las 4 ramas llaman a vtable+0x30 (entrada 12, sub_40CC50 / scrollByN) como
// __thiscall(this, 0) (disasm 0x40E35D, 0x40E375, 0x40E39C, 0x40E3BE). Hex-Rays
// tipa una de ellas como __stdcall sin this: NO invocarla como __cdecl, porque
// el this no viaja en ECX y la llamada salta a una dirección arbitraria.
static void ChatLB_ScrollBy0(int* self)
{
    // vtable+48 = entrada 12 = scrollByN(this, n).  __fastcall en nuestro build.
    // En x64 el puntero a la vtable vive en una cabecera ANTES del objeto, no en su
    // primer DWORD: se pide con ChatWidget_GetVTable.
    typedef int (__fastcall *FnScrollByN)(int* /*ecx=this*/, int /*edx*/, int /*n*/);
    void** vt = ChatWidget_GetVTable(self);
    if (!vt) return;
    ((FnScrollByN)vt[12])(self, 0, 0);
}

void __cdecl ChatListBox_ScrollByN(void* val) {
    int *param_1 = static_cast<int*>(val);
    if (!param_1 || !ChatWidget_GetVTable(param_1)) return;   // objeto sin construir / vtable nula
    switch (param_1[0x23]) {
    case 3:
        param_1[0x23] = 6;
        ChatLB_ScrollBy0(param_1);
        return;
    default:
        if (param_1[0x23] >= 0x1f) {
            g_bUseChatListBox = 1;
            param_1[0x23] = 6;
        }
        ChatLB_ScrollBy0(param_1);
        return;
    case 6: case 9: case 0xc: case 0xf: case 0x12: case 0x15: case 0x18: case 0x1b:
        if (g_bUseChatListBox == 1) {
            param_1[0x23] = 0x1e;
        } else {
            g_bUseChatListBox = 1;
            param_1[0x23] = 3;
        }
        ChatLB_ScrollBy0(param_1);
        return;
    case 0x1e:
        param_1[0x23] = 6;
        g_bUseChatListBox = 0;
        ChatLB_ScrollBy0(param_1);
        return;
    }
}

// Scene / map helpers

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
// SetPlayerStop @ 0x004430C0: el port real está en Entity/Character_Motion.cpp.
// No agregar un stub acá: entity+0x1BC es el byte de CLASE/skin, no move flags.
// CErrorReport__Write @ 0x00405540 (12 lines) — Variadic error log writer
// Conserva el formato heredado; el destino de este logger sigue sin conectar.
void __cdecl CErrorReport__Write(intptr_t ctx, char *fmt, ...) {
    char buf[1025];
    va_list args;
    va_start(args, fmt);
    Platform::TextVFormat(buf, fmt, args);
    va_end(args);
    // In original: CErrorReport__WriteDebugInfoStr(ctx, buf);
    // For now, just format — actual file write not critical for stub
    (void)ctx;
}

// crt_atexit @ 0x005414CE (11 lines) — CRT atexit wrapper
// Registers a function pointer for cleanup at program exit.
void __cdecl crt_atexit(void *addr) {
    // Original calls crt_onexit (_onexit internal registration)
    // In our build, use standard atexit
    if (addr) atexit((void (__cdecl *)(void))addr);
}

// Crt_Free @ 0x00543C98 (58 lines) — CRT free wrapper
// Dispatches to SBH/OSBH/HeapFree depending on CRT heap type.
void __cdecl Crt_Free(void *ptr) {
    // In our build, delegate to standard free
    free(ptr);
}


// StopBuffer @ 0x00404C60 — implementado en Render/Render_WorldHelpers.cpp (delega a Sound_StopBuffer).

// StopMp3 @ 0x004127F0 — delega al port fiel (Music_StopTrack, src/Music.cpp).
// No reimplementarlo acá: es el mismo símbolo del binario.
void __cdecl StopMp3(char *cmd, int param) {
    Music_StopTrack(cmd, param);
}


// crt_exit @ 0x00543839 (4 lines) — CRT _cinit wrapper
// Forwards to internal CRT initializer with default params.
void __cdecl crt_exit(int param) {
    // Original: crt_doexit(param, 0, 0) — CRT initialization dispatch
    // In our build, no-op (CRT initializes through normal startup)
    (void)param;
}

// crt_tmpfile @ 0x00543D81 (~45 lines) — MSVC CRT _tmpfile()
// Creates a temporary file using CRT file table. Returns stream pointer.
void *__cdecl crt_tmpfile(void) {
    // Original: acquires CRT lock, attempts tmpnam + open with O_CREAT|O_RDWR|O_BINARY,
    // retries on EEXIST, returns FILE* stream.
    // In our build, delegate to standard tmpfile
    return (void *)tmpfile();
}

// _strncpy — CRT strncpy wrapper (already functional)
void __cdecl _strncpy(char *dst, char *src, int n) {
    if (dst && src && n > 0) strncpy(dst, src, n);
}

// crt_fflush @ 0x005436A6 (17 lines) — CRT fflush
// NULL → flushall; non-NULL → lock, flush, unlock.
void __cdecl crt_fflush(int *fp) {
    fflush((FILE *)fp);
}

// Runtime_Medium.cpp
//
// BATCH 2-4: Functions 56-200+ bytes, sorted by size.
//   BATCH 2 — generic 56-200 byte functions
//   BATCH 3 — Game functions + BST/STL + Codec
//   BATCH 4 — JPEG/libjpeg codec (statically linked) + IAT thunks
//
// Mostly:
//   - Game state setters/getters
//   - BST/STL container ops
//   - libjpeg trampolines (no-op codec hooks)
//   - IAT thunk landing pads


extern void __cdecl Xor_ConvertBlock(BYTE *lpBuffer, int iSize, int iKey);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif

// ═══════════════════════════════════════════════════════════════════════════════

// ═══════════════════════════════════════════════════════════════════════════════
// BATCH 2: Functions 56-200 bytes, sorted by size
// ═══════════════════════════════════════════════════════════════════════════════

// SaveIME_Status @ 0x0047ED45 (56 bytes) — save IME conversion status
void __cdecl SaveIME_Status(void) {
    Platform::GetInput().ReadImeState();
}

// UI_ColorFromZen @ 0x004C3DD0 (56 bytes) — color value from gold amount
int __cdecl UI_ColorFromZen(int param_1) {
    if (9999999 < param_1) return (int)0xFF0000FF;
    if (999999 < param_1) return (int)0xFF0096FF;
    return ((param_1 < 100000) - 1 & (int)0xFF81EC01) - (int)0x692301;
}

// IDA: RenderInformation (0x0051E200), 58 bytes — render all HUD info layers
void __cdecl RenderInformation(void) {
    RenderErrorMessage(); // RenderErrorMessage / stats panel
    gReconnect.Render();  // DESVIACION (DLL Reconnect.cpp, 0x00525CC1)
    Scene_MapTick(); // Scene_MapTick
    UI_RenderNotices(); // RenderNotices
    // DESVIACION (Fase 4): la zona de avisos del sistema se dibuja siempre; en
    // modo clásico el original la apagaba y los mostraba mezclados en el chat.
    UI_RenderChatLogOverlay(); // SystemText / chat list
    UI_UpdateFpsCounter(); // RenderDebugWindow / FPS reset
    RenderHelpWindow(); // RenderHelpWindow / item info
    // DESVIACION (Fase 4): barra de buffs. Va antes del mapa y del menú M
    // para que esas ventanas la tapen.
    gBuffBar.Render();
    // DESVIACION (DLL Interface.cpp, hook 0x00525CEC): mapa (Tab) y menú M.
    gMiniMap.Render();
    gMoveList.Render();
    Cursor_Render(); // RenderCursor
    RenderInfomation3D(); // RenderInfomation3D
}

// IDA: GetMapName (0x004EF120) — nombre del mapa; ver CMapManager.
char *__cdecl GetMapName(int iMap) {
    return (char*)gMapManager.GetName(iMap);
}

// LevelConvert @ 0x0045C850 (66 bytes) — wing level to display level
int __cdecl LevelConvert(BYTE Level) {
    switch (Level) {
        case 1: return 3; case 2: return 5; case 3: return 7;
        case 4: return 8; case 5: return 9; case 6: return 10; case 7: return 11;
        default: return 0;
    }
}



// OpenMacro @ 0x0050F750 (72 bytes) -- carga Data\Macro.txt en MacroText[10][0x100].
// Abre con "rt", como IDA (aRt).
//
// DESVIACION DOCUMENTADA (tomada del DLL, CPatchs::MyOpenMacro): el original
// lee con `fscanf(fp, "%s", slot)`, que corta en el primer espacio; se usa
// `fgets` + recorte del salto de linea y se limpia el array antes de leer,
// como el DLL.
void __cdecl OpenMacro(char *FileName) {
    FILE *fp = Platform::GetFileSystem().Open(FileName, "rt");
    if (!fp) return;
    memset(MacroText, 0, 10 * 0x100);
    for (int i = 0; i < 10; ++i) {
        char* slot = MacroText + i * 0x100;
        if (fgets(slot, 0x100, fp) == NULL) break;
        slot[strcspn(slot, "\r\n")] = '\0';
        // DESVIACION (Fase 4, texto Unicode): el archivo puede venir en UTF-8 o en 1252.
        TextEngine::NormalizeTextFileInPlace(slot, 0x100);
    }
    fclose(fp);
}

// CSQuest::setQuestLists @ 0x00401160 (73 bytes) — set quest list from packet
void __fastcall CSQuest__setQuestLists(BYTE* ecx, int /*edx*/, BYTE *byList, int num, int Class) {
    if (Class != -1) {
        *(BYTE *)(ecx + 4) = (BYTE)Class & 7;
        *(char *)(ecx + 5) = (char)(Class >> 3);
    }
    memset((void *)(ecx + 0x1c848), 0, 0x32);
    memcpy((void *)(ecx + 0x1c848), byList, num);
}


// GameGuard_SeedRng @ 0x005404C0 (71 bytes) — GameGuard: seed RNG from system time
int __fastcall GameGuard_SeedRng(int param_1) {
    const auto st = Platform::GetTimer().LocalTime();
    // RandomTimeSeed = (st.wSecond | ((int)st.wMinute << 16)) * st.wMonth * st.wYear ^ 0xdad53a;
    return param_1;
}



// CheckMouseIn @ 0x0040C490 (110 bytes) — check if mouse is within rectangle
int __cdecl CheckMouseIn(int x, int y, int width, int height, int direction) {
    if (direction == 2) {
        if (x <= MouseX && MouseX < x + width && y - height <= MouseY && MouseY < y)
            return 1;
    } else {
        if (x <= MouseX && MouseX < x + width && y <= MouseY && MouseY < y + height)
            return 1;
    }
    return 0;
}

// CreateClassAttribute @ 0x0047D240 (97 bytes) — set class base stats
void __cdecl CreateClassAttribute(int Class, int Str, int Dex, int Vit, int Eng,
    int Life, int Mana, int LvLife, int LvMana, int VitToLife, int EngToMana) {
    intptr_t off = Class * 0x50;
    *(short *)(off + 0x7d77f28) = (short)Str;
    *(short *)(off + 0x7d77f2a) = (short)Dex;
    *(short *)(off + 0x7d77f2c) = (short)Vit;
    *(short *)(off + 0x7d77f2e) = (short)Eng;
    *(short *)(off + 0x7d77f30) = (short)Life;
    *(short *)(off + 0x7d77f32) = (short)Mana;
    *(BYTE *)(off + 0x7d77f34) = (BYTE)LvLife;
    *(BYTE *)(off + 0x7d77f35) = (BYTE)LvMana;
    *(BYTE *)(off + 0x7d77f36) = (BYTE)VitToLife;
    *(BYTE *)(off + 0x7d77f37) = (BYTE)EngToMana;
}

// SetPlayerColor @ 0x00480D80 (98 bytes) — set name color by PK level
void __cdecl SetPlayerColor(BYTE PK) {
    static DWORD m_dwTextColor_local;
    switch (PK) {
        case 0: m_dwTextColor_local = 0xfff0ff96; break;
        case 1: m_dwTextColor_local = 0xffff7864; break;
        case 2: m_dwTextColor_local = 0xffffb48c; break;
        case 3: m_dwTextColor_local = 0xffffdcc8; break;
        case 4: m_dwTextColor_local = 0xff3c96ff; break;
        case 5: m_dwTextColor_local = 0xff1e50ff; break;
        default: m_dwTextColor_local = 0xff0000ff; break;
    }
}

// CreateClassAttributes @ 0x0047D2B0 (115 bytes) — init all 4 class stat tables
void __cdecl CreateClassAttributes(void) {
    CreateClassAttribute(0, 0x12,0x12,0xf,0x1e,0x50,0x3c, 1,2,1,2);
    CreateClassAttribute(1, 0x1c,0x14,0x19,0x0a,0x6e,0x14, 2,1,2,1);
    CreateClassAttribute(2, 0x32,0x32,0x32,0x1e,0x6e,0x1e, 0x6e,0x1e,6,3);
    CreateClassAttribute(3, 0x1e,0x1e,0x1e,0x1e,0x78,0x50, 1,1,2,2);
}

// DecryptCheckSumKey @ 0x00412D30 (32 bytes) — already implemented above in batch 1

// HashWidget_Deinit @ 0x00406CD0 (79 bytes) — HashWidget deinit (SEH + cleanup)
void __fastcall HashWidget_Deinit(void *param_1_raw) {
    int *param_1 = (int *)param_1_raw;
    *param_1 = (intptr_t)&Vtbl_HashTable; // intermediate vtable
    HashTable_FreeBuckets((intptr_t)param_1);
    param_1[3] = 0; param_1[1] = 0; param_1[2] = 0;
    *param_1 = (intptr_t)&Vtbl_HashTable; // final vtable
}

// HashTable_FreeBuckets @ 0x00406D40 (102 bytes) — free all hash table buckets
void __cdecl HashTable_FreeBuckets(intptr_t param_1) {
    unsigned int uVar1 = 0;
    do {
        void *lpMem = *(void **)(*(int *)(param_1 + 4) + uVar1);
        if (lpMem != NULL) {
            operator_delete(lpMem);
            *(int *)(*(int *)(param_1 + 4) + uVar1) = 0;
        }
        uVar1 += 4;
    } while (uVar1 < 0x1000);
    if (*(void **)(param_1 + 0x18) != NULL)
        operator_delete(*(void **)(param_1 + 0x18));
    *(int *)(param_1 + 4) = *(int *)(param_1 + 0x20);
    *(int *)(param_1 + 8) = *(int *)(param_1 + 0x24);
    operator_delete(*(void **)(param_1 + 0x24));
    operator_delete(*(void **)(param_1 + 4));
    *(int *)(param_1 + 0xc) = 0;
}

// LinkedList_InitSentinels @ 0x0040A600 (82 bytes) — LinkedList: alloc head+tail sentinel nodes
void __fastcall LinkedList_InitSentinels(void *param_1_raw) {
    int *param_1 = (int *)param_1_raw;
    void *n1 = operator_new(0xc);
    if (n1 != NULL) { *(int *)((intptr_t)n1 + 8) = 0; *(int *)((intptr_t)n1 + 4) = 0; }
    else n1 = NULL;
    param_1[1] = (intptr_t)n1;
    void *n2 = operator_new(0xc);
    if (n2 != NULL) { *(int *)((intptr_t)n2 + 8) = 0; *(int *)((intptr_t)n2 + 4) = 0; }
    else n2 = NULL;
    param_1[2] = (intptr_t)n2;
    *(int *)(param_1[1] + 8) = (intptr_t)n2;
    *(int *)(param_1[2] + 4) = param_1[1];
    *param_1 = 0;
}


// SoundWidget_Deinit @ 0x00408070 (117 bytes) — SoundWidget: destroy linked list
void __fastcall SoundWidget_Deinit(void *param_1_raw) {
    ClothPresentation_Forget(param_1_raw);
    ClothWidget& w = ClothSystem(param_1_raw);
    w.VTable = reinterpret_cast<void**>(static_cast<uintptr_t>(0x00552520));
    w.Tail->Previous->Next = nullptr;
    ClothLink* entry = w.Head->Next;
    while (entry) {
        ClothLink* next = entry->Next;
        operator_delete(entry);
        entry = next;
    }
    w.Head->Next = w.Tail;
    w.Tail->Previous = w.Head;
    w.AnchorCount = 0;
    if (w.Tail) operator_delete(w.Tail);
    if (w.Head) operator_delete(w.Head);
}

// Xor_ConvertBlock @ 0x00405130 (131 bytes) — XOR buffer with 16-byte key
void __cdecl Xor_ConvertBlock(BYTE *lpBuffer, int iSize, int iKey) {
    BYTE byXorKey[16] = {0x7c,0xbd,0x81,0x9f,0x3d,0x93,0xe2,0x56,
                          0x2a,0x73,0xd2,0x3e,0xf2,0x83,0x95,0xbf};
    for (int i = 0; i < iSize; i++)
        lpBuffer[i] ^= byXorKey[i + iKey];
}

// Xor_ConvertBuffer @ 0x004051C0 (126 bytes) — XOR full buffer in 16-byte blocks
// Signature matches functions.h: `int __cdecl(void*, DWORD, int)`.
int __cdecl Xor_ConvertBuffer(void *lpBuffer, DWORD nBytes, int iKey) {
    int iSize = (int)nBytes;
    unsigned int uVar1 = (0x10 - iKey) & 0x0f;
    if (iSize <= (int)uVar1) uVar1 = iSize;
    Xor_ConvertBlock((BYTE *)lpBuffer, uVar1, iKey);
    int rem = iSize - uVar1;
    BYTE *p = (BYTE *)lpBuffer + uVar1;
    if (rem < 1) return uVar1 + iKey;
    if (rem > 0xf) {
        unsigned int blocks = rem >> 4;
        rem += blocks * -0x10;
        do { Xor_ConvertBlock(p, 0x10, 0); p += 0x10; blocks--; } while (blocks != 0);
    }
    Xor_ConvertBlock(p, rem, 0);
    return rem;
}

// FindTextureByName @ 0x00505BF0 (141 bytes) — search texture table by name
// Escanea slots [TextureBegin .. TextureCurrent) comparando el filename en
// [+0x00..+0x1F] de cada slot de Bitmaps. En hit, escribe el puntero del slot
// en *dwTexture y devuelve el índice; en miss, devuelve -1 y deja *dwTexture=0.
int __cdecl FindTextureByName(char *Name, char **dwTexture) {
    *dwTexture = nullptr;
    int lo = (int)TextureBegin;   // TextureBegin
    int hi = (int)TextureCurrent;   // TextureCurrent
    for (int i = lo; i < hi; i++) {
        char* slot = &g_BitmapsRaw[i * TEXTURE_STRIDE];
        if (strncmp(slot, Name, 32) == 0) {
            *dwTexture = slot;
            return i;
        }
    }
    return -1;
}

// ═══════════════════════════════════════════════════════════════════════════════
// END BATCH 2
// ═══════════════════════════════════════════════════════════════════════════════

// ═══════════════════════════════════════════════════════════════════════════════
// BATCH 3: Game functions + BST/STL + Codec (56-200+ bytes)
// ═══════════════════════════════════════════════════════════════════════════════

// CSQuest::ShowQuestNpcWindow @ 0x00401910 (75 bytes) — open quest NPC dialog
void __fastcall CSQuest__ShowQuestNpcWindow(void *This, int /*edx*/, int index) {
    BYTE* quest = static_cast<BYTE*>(This);
    if (index != -1) {
        *(char *)(quest + 0x1c87a) = (char)index;
    }
    CloseInventoryRelatedWindows();
    _g_bEventChipDialogEnable = 0;
    InventoryOpened = 0;
    CharacterOpened = 0;
    *(quest + 0x1c87f) = 1;
    CSQuest__CheckQuestState(This, 0xff);
    CSQuest__ShowDialogText((int)*(short *)(quest + 0x1c880), 0);
}


// Chat_CheckWordBlocklist @ 0x0040E730 (105 bytes) — text filter: check word against blocklist
int __fastcall Chat_CheckWordBlocklist(void *This, int /*edx*/, char *param_1) {
    char *Token = static_cast<char*>(This) + 200;
    if (*Token == '\0') return 1;
    int i = 0;
    while (true) {
        if (*Token == '\0') return 0;
        if (FindTextA(param_1, Token, false)) break;
        i++;
        Token += 0x100;
        if (i > 4) return 0;
    }
    return 1;
}

// Bone_TransformToWorld @ 0x00451EA0 (78 bytes) — transform bone position to world coords
void __cdecl Bone_TransformToWorld(intptr_t param_1, void *param_2, int param_3) {
    float Position[3] = {0.0f, 0.0f, 0.0f};
    float WorldPosition[3] = {0.0f, 0.0f, 0.0f};
    Position[2] = 1.4013e-45f;
    BMD__TransformPosition(param_2,
        (float (*)[4])(param_3 * 0x30 + (intptr_t)((OBJECT*)(uintptr_t)(param_1))->BoneMatrices),
        Position, WorldPosition, false);
}

// RenderTerrainAlphaBitmaps @ 0x00479540 (120 bytes) — render terrain alpha bitmaps
// RenderTerrainAlphaBitmaps (IDA-activated)
void RenderTerrainAlphaBitmaps()
{
  float *v0; // esi
  float Rotation; // [esp+0h] [ebp-10h]

  EnableAlphaBlend();
  // IDA: anclaje +0x24 dentro de cada Pointer, no una tabla independiente.
  v0 = (float *)(g_PointerPool+0x24);
  for (int slot=0;slot<100;++slot)
  {
    if ( *((BYTE *)v0 - 36) )
    {
      if ( Bitmaps[*((DWORD *)v0 - 8)].Components == 3 )
      {
        EnableAlphaBlend();
      }
      else
      {
        EnableAlphaTest(1);
      }
      Rotation = -*v0;
      RenderTerrainAlphaBitmap(*((DWORD *)v0 - 8), *(v0 - 5), *(v0 - 4), *(v0 - 6), *(v0 - 6), v0 + 1, Rotation, v0[4]);
    }
    v0 += 28;
  }

}


// MoveCharacterCamera @ 0x0051E450 (195 bytes) — update camera from character origin
void __cdecl MoveCharacterCamera(float *Origin, float *Position, float *Angle) {
    float angles[3];
    float matrix[3][4];
    float result[3];

    CameraAngle[0] = 0.0f;
    CameraAngle[1] = 0.0f;
    CameraAngle[2] = *(float *)(*(int *)&Origin[2] + 8);
    angles[0] = CameraAngle[0];
    angles[1] = CameraAngle[1];
    angles[2] = CameraAngle[2];
    AngleMatrix(angles, matrix);

    float in1[3];
    in1[0] = Origin[1];
    in1[1] = Origin[1]; // placeholder — Ghidra stack layout unclear
    in1[2] = Origin[1];
    VectorIRotate(in1, matrix, result);

    CameraAngle[0] = *(float *)&Origin[2];
    CameraPosition[0] = result[0] + *(float *)&Origin[0];
    CameraPosition[1] = result[1] + *((float *)&Origin[0] + 1);
    CameraPosition[2] = result[2] + *((float *)&Origin[0] + 2);
}

// OpenSMDFile @ 0x0040B200 (106 bytes) — open and parse SMD model file
// Parser con estado propio; el archivo se cierra sin alterar el lector de tablas.
bool __cdecl OpenSMDFile(char*, int, bool) { return false; }




// BST_IterNext @ 0x004112B0 (73 bytes) — BST iterator: advance to next (in-order successor)
void __fastcall FUN_004112b0_impl(int *param_1) {
    int *puVar1 = *(int **)(*param_1 + 8);
    if ((void *)puVar1 == RbTreeSentinel) {
        intptr_t iVar3 = *(int *)(*param_1 + 4);
        if (*param_1 == *(int *)(iVar3 + 8)) {
            do {
                *param_1 = iVar3;
                iVar3 = *(int *)(iVar3 + 4);
            } while (*param_1 == *(int *)(iVar3 + 8));
        }
        if (*(int *)(*param_1 + 8) != iVar3) {
            *param_1 = iVar3;
        }
        return;
    }
    int *puVar2;
    for (puVar2 = (int *)*puVar1; (void *)puVar2 != RbTreeSentinel; puVar2 = (int *)*puVar2) {
        puVar1 = puVar2;
    }
    *param_1 = (intptr_t)puVar1;
}

// BST_DeleteRecursive @ 0x00411420 (37 bytes) — BST recursive post-order delete
void __cdecl FUN_00411420_impl(int *param_1) {
    if ((void *)param_1 != RbTreeSentinel) {
        int *piVar1;
        do {
            FUN_00411420_impl((int *)param_1[2]);
            piVar1 = (int *)*param_1;
            operator_delete(param_1);
            param_1 = piVar1;
        } while ((void *)piVar1 != RbTreeSentinel);
    }
}



// BSTIterator_PostIncrement @ 0x004117C0 (95 bytes) — BST iterator: post-increment (return old, advance)
// BSTIterator_PostIncrement (IDA-activated)
DWORD *__cdecl BSTIterator_PostIncrement(int *_this, DWORD *a2, int a3)
{
  intptr_t v3; // edi
  DWORD **v4; // edx
  DWORD *j; // eax
  DWORD *result; // eax
  intptr_t i; // eax

  v3 = *_this;
  v4 = *(DWORD ***)(*_this + 8);
  if ( v4 == (DWORD **)RbTreeSentinel )
  {
    for ( i = *(DWORD *)(v3 + 4); *_this == *(DWORD *)(i + 8); i = *(DWORD *)(i + 4) )
    {
      *_this = i;
    }
    if ( *(DWORD *)(*_this + 8) != i )
    {
      *_this = i;
    }
    result = a2;
    *a2 = v3;
  }
  else
  {
    for ( j = *v4; j != (DWORD *)RbTreeSentinel; j = (DWORD *)*j )
    {
      v4 = (DWORD **)j;
    }
    result = a2;
    *_this = (intptr_t)v4;
    *a2 = v3;
  }
  return result;
}


// BST_IterPrev @ 0x00411870 (95 bytes) — BST iterator: pre-decrement
void __fastcall FUN_00411870_impl(int *param_1) {
    int *piVar3 = (int *)*param_1;
    if ((piVar3[0x4d] == 0) && (*(int *)(piVar3[1] + 4) == (intptr_t)piVar3)) {
        *param_1 = piVar3[2];
        return;
    }
    intptr_t iVar1 = *piVar3;
    if ((void *)iVar1 == RbTreeSentinel) {
        piVar3 = (int *)piVar3[1];
        if (*param_1 == *piVar3) {
            do {
                *param_1 = (intptr_t)piVar3;
                piVar3 = (int *)piVar3[1];
            } while (*param_1 == *piVar3);
        }
        *param_1 = (intptr_t)piVar3;
        return;
    }
    intptr_t iVar2;
    for (iVar2 = *(int *)(iVar1 + 8); iVar2 != (intptr_t)RbTreeSentinel; iVar2 = *(int *)(iVar2 + 8)) {
        iVar1 = iVar2;
    }
    *param_1 = iVar1;
}

// List_ClearAll @ 0x004118D0 (82 bytes) — doubly-linked list: clear all nodes
void __fastcall FUN_004118d0_impl(intptr_t param_1) {
    int *piVar1 = *(int **)(param_1 + 0x5c);
    int *lpMem = (int *)*piVar1;
    while (lpMem != piVar1) {
        int *piVar2 = (int *)*lpMem;
        *(int *)lpMem[1] = *lpMem;
        *(int *)(*lpMem + 4) = lpMem[1];
        operator_delete(lpMem);
        *(int *)(param_1 + 0x60) = *(int *)(param_1 + 0x60) - 1;
        lpMem = piVar2;
    }
    *(int *)(param_1 + 0x88) = 0;
}

// List_TrimExcess @ 0x004122C0 (85 bytes) — list: trim excess entries from tail
void __fastcall FUN_004122c0_impl(intptr_t param_1) {
    int iVar1 = *(int *)(param_1 + 0x60);
    int iVar2 = *(int *)(param_1 + 0x84);
    if (iVar2 <= iVar1 && iVar1 != iVar2 && iVar1 - iVar2 > 0) {
        int iVar3 = 0;
        do {
            int *lpMem = *(int **)(*(int *)(param_1 + 0x5c) + 4);
            *(int *)lpMem[1] = *lpMem;
            *(int *)(*lpMem + 4) = lpMem[1];
            operator_delete(lpMem);
            *(int *)(param_1 + 0x60) = *(int *)(param_1 + 0x60) - 1;
            iVar3++;
        } while (iVar3 < iVar1 - *(int *)(param_1 + 0x84));
    }
}

// List_InsertAfter @ 0x00411300 (95 bytes) — doubly-linked list: insert node after position
int *__fastcall List_InsertAfter(void *This, int /*edx*/, int *param_1, void *param_2, int *param_3) {
    int *puVar3 = *(int **)((intptr_t)param_2 + 4);
    int *puVar1 = (int *)operator_new(0xc);
    int *puVar2 = (int *)param_2;
    if (param_2 == NULL) puVar2 = puVar1;
    *puVar1 = (intptr_t)puVar2;
    if (puVar3 == NULL) puVar3 = puVar1;
    puVar1[1] = (intptr_t)puVar3;
    *(int **)((intptr_t)param_2 + 4) = puVar1;
    *(int *)puVar1[1] = (intptr_t)puVar1;
    if (puVar1 + 2 != NULL) {
        puVar1[2] = *param_3;
    }
    *(int *)((intptr_t)This + 8) = *(int *)((intptr_t)This + 8) + 1;
    *param_1 = (intptr_t)puVar1;
    return param_1;
}


// List_DestroyFreeSentinel @ 0x00410D90 (78 bytes) — list: destroy all + free sentinel
void __fastcall FUN_00410d90_impl(intptr_t param_1) {
    int *piVar1 = *(int **)(param_1 + 4);
    int *lpMem = (int *)*piVar1;
    while (lpMem != piVar1) {
        int *piVar2 = (int *)*lpMem;
        *(int *)lpMem[1] = *lpMem;
        *(int *)(*lpMem + 4) = lpMem[1];
        operator_delete(lpMem);
        *(int *)(param_1 + 8) = *(int *)(param_1 + 8) - 1;
        lpMem = piVar2;
    }
    operator_delete(*(void **)(param_1 + 4));
    *(int *)(param_1 + 4) = 0;
    *(int *)(param_1 + 8) = 0;
}

// Pool_AllocNextSlot @ 0x00410270 (88 bytes) — allocate next free slot in pool
// Pool_AllocNextSlot (IDA-activated)
int __cdecl Pool_AllocNextSlot(DWORD *_this)
{
  int v1; // edx
  int v2; // eax

  v1 = _this[51];
  v2 = 0;
  _this[50] = -1;
  if ( v1 >= 0 )
  {
    while ( *((BYTE *)_this + v2 + 208) )
    {
      if ( ++v2 > v1 )
      {
        goto LABEL_6;
      }
    }
    _this[50] = v2;
  }
LABEL_6:
  if ( _this[50] == -1 )
  {
    _this[51] = v1 + 1;
    _this[50] = v1 + 1;
  }
  *((BYTE *)_this + _this[50] + 208) = 1;
  return _this[50] + 10000;
}


// ═══════════════════════════════════════════════════════════════════════════════
// END BATCH 3
// ═══════════════════════════════════════════════════════════════════════════════

// CSQuest_FindQuestItemsInInven @ 0x00482dd0 — CSQuest::FindQuestItemsInInven
// Counts items in inventory matching nType (param_1), optional level filter (param_3).
// Returns shortage = nCount - found (0 means at least nCount items present).
// Inventory grid: 8 rows × 8 cols at InventoryGridBase..InventoryGridEnd (stride 0x44 per cell row,
// 0x11 ints = 68 bytes per outer step). Iterates 8 outer × 8 inner = 64 cells.
// Se itera por cantidad y no contra el bound de IDA (0x7ea9328) porque en este
// build &InventoryGridEnd no está en la VA original.
int __cdecl CSQuest_FindQuestItemsInInven(int param_1, int param_2, uint param_3)
{
    int iVar3 = 0;
    int *piVar4 = &InventoryGridEnd;
    // El bound de IDA es `while (v5 >= &unk_7EA9328)` arrancando en
    // &unk_7EA9504 con paso de -17 ints (-68 bytes):
    // (0x7EA9504 - 0x7EA9328) / 68 + 1 = 8 columnas.
    for (int outer = 0; outer < 8; ++outer) {
        int *piVar1 = piVar4;
        for (int iVar2 = 7; iVar2 >= 0; --iVar2) {
            if ((((short)piVar1[-0xe] == param_1) && (0 < *piVar1)) &&
                ((param_3 == 0xffffffff || ((uint)(piVar1[-0xd] >> 3) & 0xfU) == param_3))) {
                iVar3++;
                if (param_2 <= iVar3) return 0;
            }
            piVar1 -= 0x88;
        }
        piVar4 -= 0x11;
    }
    return param_2 - iVar3;
}

// ═══════════════════════════════════════════════════════════════════════════════
// BATCH 4: JPEG/libjpeg codec (statically linked) + IAT thunks
// ═══════════════════════════════════════════════════════════════════════════════

// --- IAT thunks (0x0052a0d0-0x0052a100) ---
// These are 6-byte jmp [IAT] stubs. The linker resolves them when linking
// imm32.lib and dsound.lib. No source code needed — they are:
//   0x0052a0d0 = ImmReleaseContext        0x0052a0d6 = ImmGetIMEFileNameA
//   0x0052a0dc = ImmGetDescriptionA       0x0052a0e2 = ImmGetContext
//   0x0052a0e8 = ImmGetConversionStatus   0x0052a0ee = ImmGetDefaultIMEWnd
//   0x0052a0f4 = ImmSetConversionStatus   0x0052a100 = DirectSoundEnumerateA
// Total: 8 thunks × 6 bytes = 48 bytes (linker-generated, skip)

// Forward declarations for codec internal helpers used below
static void __cdecl FUN_00403a30_impl(void);
static int  __cdecl FUN_00543a8c_impl(char *p1, BYTE *p2);
static char*__cdecl FUN_00543ac0_impl(BYTE *p);

static void __cdecl FUN_00403a30_impl(void) { /* nop - error reset */ }

static int __cdecl FUN_00543a8c_impl(char *p1, BYTE *p2) {
    int val = 0;
    sscanf(p1, (const char*)p2, &val);
    return (val > 0) ? 1 : 0;
}

static char *__cdecl FUN_00543ac0_impl(BYTE *name) {
    return getenv((const char*)name);
}

// ═══════════════════════════════════════════════════════════════════════════════
// END BATCH 9
// ═══════════════════════════════════════════════════════════════════════════════

// ── Fn_0052f4d0 (IDA-activated, absent in Ghidra) ──
// Getter muerto en el binario original (0 refs, no aparece en ninguna vtable).
int __cdecl Unused_GetField2CMinusArg(intptr_t a1, int a2, int a3, int a4)   // IDA: Fn_0052f4d0 (0x0052F4D0)
{
  return *(DWORD *)(*(DWORD *)(a1 + 4) + 44) - a4;
}

// Runtime_Small.cpp
//
// BATCH: Small unmapped functions (1-60 bytes), sorted by size.
//
// These are mostly:
//   - CRT/STL/runtime stubs (constructors, destructors, accessors)
//   - GameGuard / anti-tamper trampolines
//   - Tiny hash table / refcount helpers
//   - One-line getters/setters


extern void __cdecl Xor_ConvertBlock(BYTE *lpBuffer, int iSize, int iKey);

// IDA `qmemcpy` is just memcpy with size_t hint.
#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif

// ═══════════════════════════════════════════════════════════════════════════════
// BATCH: Small unmapped functions (1-60 bytes), sorted by size
// ═══════════════════════════════════════════════════════════════════════════════

// Forward declarations for functions defined later in this batch

// ── 1-byte: nop ──────────────────────────────────────────────────────────────

// Codec_NoopStartPass — definida al final de este archivo (codec noop start_pass)

// ── 3-byte: stub returning 0 ────────────────────────────────────────────────

// FillBuffer @ 0x00404A00 (3 bytes) — always returns S_OK (unused sound fill)
HRESULT __cdecl FillBuffer(int Buffer, int MaxChannel, BOOL Enable) { return 0; }



// ── 7-byte: vtable setters ──────────────────────────────────────────────────

// Obj_SetVtable00552460 @ 0x00403310 (7 bytes)
void __fastcall Obj_SetVtable00552460(int *param_1) { *param_1 = (intptr_t)&Vtbl_ObjectBase; }

// ClothNode_Dtor @ 0x00407970 (7 bytes)
// ClothNode_Dtor (IDA-activated)
void __cdecl ClothNode_Dtor(void *_this)
{
  extern void *g_ClothNodeVTable[1];
  ClothPoint(_this).VTable = g_ClothNodeVTable;
}


// CWaveFile_SetVtable @ 0x00407DE0 (7 bytes)
// CWaveFile_SetVtable (IDA-activated)
void __cdecl CWaveFile_SetVtable(DWORD *_this)
{
  ClothBody(_this).VTable = reinterpret_cast<void**>(&ClothBodyVTable);
}


// StreamBase_SetVtableB @ 0x0040F690 (7 bytes)
void __fastcall StreamBase_SetVtableB(void *This) { *(int *)This = (intptr_t)&Vtbl_StreamBase; }

// StreamBase_SetVtableA @ 0x0040F680 (9 bytes) — same vtable as 0040f690 (duplicate entry)
void __fastcall StreamBase_SetVtableA(void *This) { *(int *)This = (intptr_t)&Vtbl_StreamBase; }














// CWaveFile_SetVtableChain @ 0x00407EC0 (11 bytes)
// CWaveFile_SetVtableChain (IDA-activated)
void __cdecl CWaveFile_SetVtableChain(DWORD *_this)
{
  extern void *g_ClothAnchorVTable[3];
  ClothBody(_this).VTable = g_ClothAnchorVTable;
  CWaveFile_SetVtable(_this);
}



// WidgetC_SetVtable @ 0x0040A6E0 (11 bytes)
void __fastcall WidgetC_SetVtable(void *This) {
    *(int *)This = (intptr_t)&ClothNodeVtable;
    WidgetB_SetVtable(This);
}









// ── 13-byte: named game functions ───────────────────────────────────────────

// InitPartyList @ 0x004E54F0 (13 bytes) — reinicia el estado de party
void __cdecl InitPartyList(void) {
    // IDA: FUN_004E54F0. Los globales de scripts NPC en 07E11E50/54 no están
    // relacionados; se reinicia el estado activo de party usado por paquetes/UI/combate.
    PartyNumber = 0;
    PartyKey = 0;
}

// CenterMouseX @ 0x005110D0 (13 bytes)
void __cdecl CenterMouseX(void) { MouseX = (unsigned int)gWindow.GetWidth() >> 1; }

// CenterMouseY @ 0x005110F0 (13 bytes)
void __cdecl CenterMouseY(void) { MouseY = (unsigned int)gWindow.GetHeight() >> 1; }


// ── 15-byte ─────────────────────────────────────────────────────────────────

// CErrorReport::AddSeparator @ 0x00405580 (15 bytes)
void __fastcall CErrorReport__AddSeparator(intptr_t This) {
    CErrorReport__Write(This, (char *)"---------------------------------------");
}





// ClearNotice @ 0x0047FAC0 (17 bytes) — zero-fill notice text array
// Notice vive en 0x07DB80D8 (= SystemChatBuffer, 6 x 0x108).  OperateEntryPool + 0x10
// es otra cosa (la lista de objetos interactuables, Operates).
void __cdecl ClearNotice(void) { memset(SystemChatBuffer, 0, 0x630); }

// ── 18-byte ─────────────────────────────────────────────────────────────────

// FUN_00406de0 @ 0x00406DE0 (18 bytes) — HashTable init (set vtable + zero fields)
void __fastcall FUN_00406de0_impl(int *param_1) {
    *param_1 = (intptr_t)&Vtbl_HashTable;
    param_1[3] = 0;
    param_1[1] = 0;
    param_1[2] = 0;
}


// GameGuard_Query @ 0x0053D580 (18 bytes) — GameGuard query wrapper
int __stdcall GameGuard_Query(void) {
    if (lpParameter == NULL) return 0;
    return GameGuard_HealthCheck(lpParameter);
}



// ── 19-byte ─────────────────────────────────────────────────────────────────

// CErrorReport_InitFields @ 0x00405290 (19 bytes) — CErrorReport field init
static void __cdecl FUN_00405290_impl(void* param_1) {
    BYTE* fields = static_cast<BYTE*>(param_1);
    *(int *)(fields + 4) = -1;  // 0xffffffff
    *(BYTE *)(fields + 8) = 0;
    *(int *)(fields + 0x10c) = 0;
}

// Item_GetField14 @ 0x0047CFE0 (19 bytes) — item field accessor (word at +0x14)
short __cdecl Item_GetField14(short *param_1) {
    if (*param_1 == -1) return 0;
    return param_1[10];  // offset +0x14
}

// Item_GetField18 @ 0x0047D000 (19 bytes) — item field accessor (word at +0x18)
short __cdecl Item_GetField18(short *param_1) {
    if (*param_1 == -1) return 0;
    return param_1[0xc];  // offset +0x18
}

// PlusSpecial @ 0x0047CEF0 (68 bytes) — port FIEL desde IDA (2026-05-02).
// Iterates an ITEM's special properties array. For each special with ID
// matching `Special`, adds its value (at Item[+45+i]) to *Value (only if
// Item[+26] = Option1 byte is set).
//
// ITEM layout used:
//   Item[+0]  WORD  Type (0xFFFF = empty)
//   Item[+26] BYTE  Option1 (0 = no special active)
//   Item[+36] BYTE  numSpecials (count of properties)
//   Item[+37+i] BYTE specialID[i]
//   Item[+45+i] BYTE specialValue[i]
extern "C" void __cdecl PlusSpecial(unsigned short *Value, int Special, const ITEM* Item)
{
    if (Item->Type == -1) return;
    const BYTE* data = reinterpret_cast<const BYTE*>(Item);
    int count = Item->SpecialNum;
    for (int i = 0; i < count; ++i) {
        if (data[i + 37] == (unsigned int)Special) {
            if (Item->Durability) {
                *Value += data[i + 45];
            }
        }
    }
}



// CalcDurabilityPercent @ 0x0047D330 (159 bytes) — port FIEL desde IDA.
// Returns durability degradation factor for stat reduction:
//   1.0 - (dur / adjusted_max_dur)
//   Where adjusted_max_dur = maxDur + level_bonus + option_bonus.
// Returns:
//   > 80% damaged: 0.50
//   > 70% damaged: 0.30
//   > 50% damaged: 0.20
//   else: 0.00
extern "C" float __cdecl CalcDurabilityPercent(BYTE dur, BYTE maxDur, int Level, int option) {
    int maxDurability = maxDur;
    int levelBonus = (Level >> 3) & 0xF;
    for (int i = 0; i < levelBonus; ++i) {
        if (i < 4) ++maxDurability;
        else        maxDurability += 2;
    }
    if ((option & 0x3F) != 0) maxDurability += 15;
    double durP = 1.0 - (double)dur / (double)maxDurability;
    if (durP > 0.8)  return 0.5f;
    if (durP > 0.7)  return 0.3f;
    if (durP <= 0.5) return 0.0f;
    return 0.2f;
}

// sub_47CF40 @ 0x0047CF40 (104 bytes) — Stats_ApplyBonus2 (percentage).
// Like PlusSpecial but multiplies: *a1 += a4 * (*a1) / 100 if any special
// matches `a2`. Used for percentage-based stat bonuses (defense %, etc).
const ITEM* __cdecl PlusSpecialPercent(short *a1, int a2, const ITEM* a3, unsigned short a4) {
    const ITEM* result = a3;
    const BYTE* data = reinterpret_cast<const BYTE*>(a3);
    if (a3->Type == -1) return result;
    int count = a3->SpecialNum;
    for (int i = 0; i < count; ++i) {
        if (data[i + 37] == (unsigned int)a2) {
            *(unsigned short*)a1 += (unsigned short)(a4 * (unsigned short)*a1 / 100);
        }
    }
    return result;
}

// sub_47D410 @ 0x0047D410 (1739 bytes) — Stats_CalcBase: attack damage min/max.
// Computes two-hand attack ranges at this[+60..+66]:
//   [+60] AttackMin (left/main)
//   [+62] AttackMax (left/main)
//   [+64] AttackMin (right/off)
//   [+66] AttackMax (right/off)
// Class-based base formula from Str/Vit/Energy at this[+20..+26]:
//   class 2 (Wiz): base = (Str+Dex)/7, max = (Str+Dex)/4
//   class 1 (DK):  base = Str/6,        max = Str/4
//   class 3 (MG):  base = Str/6 + Vit/12, max = Vit/8 + Str/4
//   default:       base = Str>>3,       max = Str>>2
// Weapon-type override (bow/staff/wand types 128..134, 136..142, 145, 144..159):
//   base = Vit/7, max = Vit/4
// Then per-slot bonuses (Wings/WeaponL/WeaponR/Ring1) with durability scaling.
// Bow+arrows + crossbow+bolts synergy: special level boost based on arrow type.
// ItemPickedFlag/pPickedItem preview path skipped (hover-time UI).
int __fastcall Stats_CalcBase(BYTE* a1) {
    // Guarda de a1: abajo se lee `*(short*)(a1 + 536)` /
    // `(a1 + 604)` (slots de arma) sin chequear.
    if (a1 == 0 || (uintptr_t)a1 < 0x100000) return 0;

    const BYTE* charAttr = static_cast<const BYTE*>(CharacterAttributePtr);
    if (!charAttr || reinterpret_cast<uintptr_t>(charAttr) < 0x100000) return 0;

    // Usar ItemAttribute_Base() (globals.h) y no ItemAttributeBase crudo: ese
    // puntero se pisa a 0x1 en runtime.
    ITEM_ATTRIBUTE* ITEM_ATTR = (ITEM_ATTRIBUTE*)(uintptr_t)ItemAttribute_Base();
    if (ITEM_ATTR == nullptr) return 0;

    BYTE* wp_L = a1 + 536;
    BYTE* wp_R = a1 + 604;
    BYTE* ring1 = a1 + 1148;

    // Skip hover-preview override (ItemPickedFlag path)

    unsigned short *atkMinL = (unsigned short*)(a1 + 60);
    unsigned short *atkMaxL = (unsigned short*)(a1 + 62);
    unsigned short *atkMinR = (unsigned short*)(a1 + 64);
    unsigned short *atkMaxR = (unsigned short*)(a1 + 66);

    short tL = *(short*)wp_L;
    short tR = *(short*)wp_R;
    bool useBowFormula = false;
    if ((tL >= 136 && tL < 143 && AsItem(wp_L)->Durability)
        || (((tR >= 128 && tR < 135) || tR == 145) && AsItem(wp_R)->Durability)
        || (tL >= 144 && tL < 160 && AsItem(wp_L)->Durability)) {
        useBowFormula = true;
    }
    if (useBowFormula) {
        unsigned short vit = *(unsigned short*)(a1 + 22);
        *atkMinL = vit / 7;
        *atkMaxL = vit >> 2;
        *atkMinR = vit / 7;
        *atkMaxR = vit >> 2;
    } else {
        int charClass = *(unsigned char*)(charAttr + 11) & 7;
        unsigned short str = *(unsigned short*)(a1 + 20);
        unsigned short vit = *(unsigned short*)(a1 + 22);
        unsigned short eng = *(unsigned short*)(a1 + 26);
        unsigned short baseMin, baseMax;
        if (charClass == 2) {
            unsigned short total = str + vit;
            baseMin = total / 7;
            baseMax = total / 4;
        } else if (charClass == 1) {
            baseMin = str / 6;
            baseMax = str / 4;
        } else if (charClass == 3) {
            baseMin = (unsigned short)(str / 6 + eng / 12);
            baseMax = (unsigned short)(eng / 8 + str / 4);
        } else {
            baseMin = (unsigned short)(str >> 3);
            baseMax = (unsigned short)(str >> 2);
        }
        *atkMinL = baseMin;  *atkMaxL = baseMax;
        *atkMinR = baseMin;  *atkMaxR = baseMax;
    }

    // Wings (this+1012) attack bonus, special 60, durability scaled
    BYTE* wings = a1 + 1012;
    {
        // OJO: el binario original NO chequea 0xFFFF en el slot de alas (si lo
        // hace en los 3 slots de abajo).  Alla es inofensivo porque
        // ItemAttribute[-1] cae dentro de su propio segmento de datos; aca no.
        short wType = *(short*)(a1 + 1012);
        if (wType < 0 || wType >= ITEM_MAX_EX) goto skip_wings;
        {
        ITEM_ATTRIBUTE* attr = &ITEM_ATTR[wType];
        float durP = CalcDurabilityPercent(*(unsigned char*)(a1 + 1038),
                                           attr->Durability,
                                           *(int*)(a1 + 1016), 0);
        unsigned short minB = 0, maxB = 0;
        PlusSpecial(&minB, 60, AsItem(wings));
        PlusSpecial(&maxB, 60, AsItem(wings));
        unsigned short minDed = (unsigned short)((double)minB * (double)durP);
        unsigned short maxDed = (unsigned short)((double)maxB * (double)durP);
        unsigned short minNet = minB - minDed;
        unsigned short maxNet = maxB - maxDed;
        *atkMaxL += maxNet;  *atkMaxR += maxNet;
        *atkMinL += minNet;  *atkMinR += minNet;
        }
skip_wings: ;
    }

    // WeaponL (slot 0)
    if (*(unsigned short*)wp_L != 0xFFFF) {
        unsigned char dur = AsItem(wp_L)->Durability;
        if (dur != 0) {
            short sType = *(short*)wp_L;
            if (sType < 0 || sType >= ITEM_MAX_EX) sType = 0;
            ITEM_ATTRIBUTE* attr = &ITEM_ATTR[sType];
            float durP = CalcDurabilityPercent(dur, attr->Durability,
                                               AsItem(wp_L)->Level,
                                               AsItem(wp_L)->Option1);
            unsigned short minB = AsItem(wp_L)->DamageMin;
            unsigned short maxB = AsItem(wp_L)->DamageMax;
            PlusSpecial(&minB, 60, AsItem(wp_L));
            PlusSpecial(&maxB, 60, AsItem(wp_L));
            unsigned short minNet = minB - (unsigned short)((double)minB * (double)durP);
            unsigned short maxNet = maxB - (unsigned short)((double)maxB * (double)durP);
            short t = *(short*)wp_L;
            // Two-hand weapons (160..192): half the bonus to L hand
            if (t >= 160 && t <= 192) {
                *atkMinL += minNet >> 1;
                *atkMaxL += maxNet >> 1;
            } else {
                *atkMinL += minNet;
                *atkMaxL += maxNet;
            }
            PlusSpecial(atkMinL, 73, AsItem(wp_L));
            PlusSpecial(atkMaxL, 73, AsItem(wp_L));
            PlusSpecialPercent((short*)atkMinL, 74, AsItem(wp_L), 2);
            PlusSpecialPercent((short*)atkMaxL, 74, AsItem(wp_L), 2);
        }
    }

    // WeaponR (slot 1)
    if (*(unsigned short*)wp_R != 0xFFFF) {
        unsigned char dur = AsItem(wp_R)->Durability;
        if (dur != 0) {
            short sType = *(short*)wp_R;
            if (sType < 0 || sType >= ITEM_MAX_EX) sType = 0;
            ITEM_ATTRIBUTE* attr = &ITEM_ATTR[sType];
            float durP = CalcDurabilityPercent(dur, attr->Durability,
                                               AsItem(wp_R)->Level,
                                               AsItem(wp_R)->Option1);
            unsigned short minB = AsItem(wp_R)->DamageMin;
            unsigned short maxB = AsItem(wp_R)->DamageMax;
            PlusSpecial(&minB, 60, AsItem(wp_R));
            PlusSpecial(&maxB, 60, AsItem(wp_R));
            unsigned short minNet = minB - (unsigned short)((double)minB * (double)durP);
            unsigned short maxNet = maxB - (unsigned short)((double)maxB * (double)durP);
            short t = *(short*)wp_R;
            if (t >= 160 && t <= 192) {
                *atkMinR += minNet >> 1;
                *atkMaxR += maxNet >> 1;
            } else {
                *atkMinR += minNet;
                *atkMaxR += maxNet;
            }
            PlusSpecial(atkMinR, 73, AsItem(wp_R));
            PlusSpecial(atkMaxR, 73, AsItem(wp_R));
            PlusSpecialPercent((short*)atkMinR, 74, AsItem(wp_R), 2);
            PlusSpecialPercent((short*)atkMaxR, 74, AsItem(wp_R), 2);
        }
    }

    // Ring1 (this+1148) — applies to both hands
    if (*(unsigned short*)ring1 != 0xFFFF && *(unsigned char*)(ring1 + 26)) {
        PlusSpecial(atkMinL, 73, AsItem(ring1));
        PlusSpecial(atkMaxL, 73, AsItem(ring1));
        PlusSpecialPercent((short*)atkMinL, 74, AsItem(ring1), 2);
        PlusSpecialPercent((short*)atkMaxL, 74, AsItem(ring1), 2);
        PlusSpecial(atkMinR, 73, AsItem(ring1));
        PlusSpecial(atkMaxR, 73, AsItem(ring1));
        PlusSpecialPercent((short*)atkMinR, 74, AsItem(ring1), 2);
        PlusSpecialPercent((short*)atkMaxR, 74, AsItem(ring1), 2);
    }

    // Bow + arrows synergy (Type 135 with arrows option) / Crossbow + bolts (Type 143)
    short tWL = *(short*)wp_L;
    short tWR = *(short*)wp_R;
    if (tWL >= 128 && tWL < 160 && tWR >= 128 && tWR < 160) {
        int levelL = (AsItem(wp_L)->Level >> 3) & 0xF;
        int levelR = (AsItem(wp_R)->Level >> 3) & 0xF;
        if (tWL == 135 && levelR != 0) {
            // Bow + Arrows: boost L damage by (2*levelR + 1)% + 1
            float boost = (2.0f * levelR + 1.0f) * 0.01f;
            *atkMinL += (unsigned short)((double)*atkMinL * (double)boost + 1.0);
            *atkMaxL += (unsigned short)((double)*atkMaxL * (double)boost + 1.0);
        } else if (tWR == 143 && levelL >= 1) {
            // Crossbow + Bolts: boost R damage similarly
            float boost = (2.0f * levelL + 1.0f) * 0.01f;
            *atkMinR += (unsigned short)((double)*atkMinR * (double)boost + 1.0);
            *atkMaxR += (unsigned short)((double)*atkMaxR * (double)boost + 1.0);
        }
    }
    return *atkMinL;
}






// ClearWhisperID @ 0x004804D0 (19 bytes) — rep stosd 0x1B + stosw = 0x6E bytes del anillo
void __cdecl ClearWhisperID(void) { memset(WhisperRegistID, 0, sizeof(WhisperRegistID)); }

// CUIRenderText_SetFont @ 0x0040F650 (20 bytes) — thiscall: call vtable method on sub-object
void __fastcall CUIRenderText_SetFont(intptr_t ecx, int /*edx*/, int param_1) {
    if (param_1 != 0) {
        // Call release method: (*(this+4))->vtable[2](param_1)
        typedef void (__cdecl *ReleaseFunc)(int);
        void ***pObj = *(void ****)(ecx + 0x10);
        ReleaseFunc fn = (ReleaseFunc)(*pObj)[2];
        fn(param_1);
    }
}

// ── 22-byte ─────────────────────────────────────────────────────────────────



// HashTable_InitFields @ 0x00406D20 (22 bytes) — initialize hash table fields
void __fastcall HashTable_InitFields(intptr_t param_1) {
    *(int *)(param_1 + 0x1c) = 0x83;
    *(int *)(param_1 + 0xc) = 0;
    *(int *)(param_1 + 4) = 0;
    *(int *)(param_1 + 8) = 0;
    *(int *)(param_1 + 0x18) = 0;
}







// Item_ClearSlotTable @ 0x004CBDD0 (29 bytes) — clear one of the item-slot tables.
//
// In the source binary, the IDA decompile reads as:
//   result = TradeItemKeyBase;
//   *(WORD*)((char*)result - 56) = -1;   // type field at -56 from result
//   *result = 0;                          // active flag at +0
//   result += 17 (=68 bytes);
// The "-56" offset reaches into a SEPARATE global `TradeItemList` (Net_Packet
// Session.cpp:228-235 confirms this is a paired layout: type-field array at
// _07e11f78, active-flag array at _07e11fb0, both 0x880 bytes / 32 slots ×
// 68-byte stride). We use the symbol bases here so the linker's placement
// is irrelevant.
void __cdecl Item_ClearSlotTable(void) {
    BYTE* typeBase   = (BYTE*)&TradeItemList;
    BYTE* activeBase = (BYTE*)&TradeItemKeyBase;
    for (int i = 0; i < 32; ++i) {
        int off = i * 0x44;
        *(short*)(typeBase   + off) = (short)0xffff;
        *(int*  )(activeBase + off) = 0;
    }
}

// ReleaseMainData @ 0x005110A0 (29 bytes) — release all game data
void __cdecl ReleaseMainData(void) {
    DeleteObjects();
    DeleteNpcs();
    DeleteMonsters();
    ClearItems();
    ClearCharacters(-1);
}



// waveIO__CloseWaveFile @ 0x00404E60 — CWaveFile deinit (set vtable, close MMIO)


// HashWidget_Dtor @ 0x00406CB0 — HashWidget ~dtor
void __fastcall HashWidget_Dtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    HashWidget_Deinit((void *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// CWaveFile_DtorBase @ 0x00407DC0 — destructor base con liberación opcional.
void __fastcall CWaveFile_DtorBase(void* ecx, int /*edx*/, BYTE param_1) {
    CWaveFile_SetVtable(static_cast<DWORD*>(ecx));
    if (param_1 & 1) operator_delete(ecx);
}

// ClothAnchor_DtorSlot0 @ 0x00407EA0 — destructor usado por el slot 0 del ancla de tela.
void __fastcall ClothAnchor_DtorSlot0(void* ecx, int /*edx*/, BYTE param_1) {
    CWaveFile_SetVtableChain(static_cast<DWORD*>(ecx));
    if (param_1 & 1) operator_delete(ecx);
}



// WidgetC_DtorDerived @ 0x0040A6C0 — WidgetC derived ~dtor
void __fastcall WidgetC_DtorDerived(intptr_t ecx, int /*edx*/, BYTE param_1) {
    WidgetC_SetVtable((void *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// DSDevice_Dtor @ 0x0040DB60 — DSDevice ~dtor
void __fastcall DSDevice_Dtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    DSDevice_Deinit((void *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// DSBuffer_Dtor @ 0x0040DB80 — DSBuffer ~dtor
void __fastcall DSBuffer_Dtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    DSBuffer_Deinit((void *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// DSBufferB_Dtor @ 0x0040EAC0 — DSBufferB ~dtor
void __fastcall DSBufferB_Dtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    DSBufferB_Deinit((void *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// Stream_Dtor @ 0x0040F520 — Stream deinit ~dtor
void __fastcall Stream_Dtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    Stream_Deinit((void *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// StreamB_Dtor @ 0x0040F840 — StreamB ~dtor
void __fastcall StreamB_Dtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    UI_ListWidgetDtor((void *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}





// ── 30-byte: other ──────────────────────────────────────────────────────────

// CErrorReport_Init @ 0x00405240 (30 bytes) — ErrorReport init (vtable + open log)
// NOTE: CErrorReport_OpenLog opens the log file — stub it as nop for now
void __fastcall FUN_00405240_init(void *This) {
    *(int *)This = (intptr_t)&Vtbl_CErrorReport;
    FUN_00405290_impl(This);
    // CErrorReport_OpenLog(This, "MuError.log"); — opens MuError.log for writing
}

// ── 32-byte ─────────────────────────────────────────────────────────────────

// CSQuest::setQuestList @ 0x004011B0 (32 bytes)
void __fastcall CSQuest__setQuestList(BYTE* ecx, int /*edx*/, int index, int result) {
    *(char *)(ecx + 0x1c87a) = (char)index;
    *(BYTE *)(((index & 0xff) >> 2) + 0x1c848 + ecx) = (BYTE)result;
}

// DecryptCheckSumKey @ 0x00412D30 (32 bytes)
WORD __cdecl DecryptCheckSumKey(WORD wSource) {
    WORD uVar1 = wSource ^ 0xb479;
    return (uVar1 >> 6 ^ uVar1) & 0xf ^ uVar1 >> 6;
}

// IDA: StopMusic (0x00513420) — corta la música del mapa; ver CMapManager.
void __cdecl StopMusic(void) {
    gMapManager.StopMusic();
}

// ── 33-byte ─────────────────────────────────────────────────────────────────

// HashTable_FreeTwoAllocs @ 0x00406E60 (33 bytes) — free two allocations + zero count
void __fastcall HashTable_FreeTwoAllocs(intptr_t param_1) {
    operator_delete(*(void **)(param_1 + 8));
    operator_delete(*(void **)(param_1 + 4));
    *(int *)(param_1 + 0xc) = 0;
}


// ── 34-byte ─────────────────────────────────────────────────────────────────

// AllStopSound @ 0x00404CA0 (34 bytes) — stop all 420 sound buffers
void __cdecl AllStopSound(void) {
    if (g_EnableSound) {
        for (int i = 0; i < 420; i++) StopBuffer(i, 1);
    }
}

// ── 35-byte ─────────────────────────────────────────────────────────────────

// EndOpengl @ 0x00511BC0 (35 bytes) — pop GL matrices
void __cdecl EndOpengl(void) {
    Gfx::PopMatrix();
    Gfx::MatrixMode(Gfx::Matrix::Projection);  // GL_PROJECTION
    Gfx::PopMatrix();
    Gfx::MatrixMode(Gfx::Matrix::ModelView);  // GL_MODELVIEW
}

// ── 36-byte ─────────────────────────────────────────────────────────────────

// GetHandOfWeapon @ 0x00448900 (36 bytes) — returns 1 if entity type 390 and action 37/38
int __cdecl GetHandOfWeapon(intptr_t obj) {
    int hand = 0;
    if (*(short *)(obj + 2) == 390) {
        BYTE act = *(BYTE *)&((OBJECT*)(uintptr_t)(obj))->CurrentAction;
        if (act == 37 || act == 38) hand = 1;
    }
    return hand;
}

// ── 37-byte ─────────────────────────────────────────────────────────────────

// Obj_FreeTwoOptional @ 0x0040A830 (37 bytes) — free two optional allocations
void __fastcall Obj_FreeTwoOptional(intptr_t param_1) {
    if (*(void **)(param_1 + 0x1c) != NULL) operator_delete(*(void **)(param_1 + 0x1c));
    if (*(void **)(param_1 + 8) != NULL) operator_delete(*(void **)(param_1 + 8));
}

// getEqualMonster @ 0x0047EBD1 (38 bytes) — DevilSquare kill check
bool __cdecl getEqualMonster(int addV) {
    return m_iKillMonster <= m_iMaxKillMonster + addV;
}


// ── 42-byte ─────────────────────────────────────────────────────────────────

// FreeDirectSound @ 0x00404B80 (42 bytes) — release DirectSound device.
// Also releases per-slot buffer arrays and the 3D listener added by our
// DirectSound8 rewrite, so a clean shutdown doesn't leak COM refs.
void __cdecl FreeDirectSound(void) {
    if (!g_EnableSound) return;
    Platform::GetAudio().Shutdown();
    for (int slot = 0; slot < 420; ++slot) {
        MaxBufferChannel[slot] = 0;
        BufferChannel[slot] = 0;
        Enable3DSound[slot] = false;
    }
    g_EnableSound = FALSE;
}

// ── 43-byte ─────────────────────────────────────────────────────────────────

// HashTable_Dtor @ 0x00406EC0 (43 bytes) — hash table destructor (zero fields + set vtable + conditional delete)
void __fastcall HashTable_Dtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    *(int *)(ecx + 0xc) = 0;
    *(int *)(ecx + 4) = 0;
    *(int *)(ecx + 8) = 0;
    *(int *)ecx = (intptr_t)&Vtbl_HashTable;
    if (param_1 & 1) operator_delete((void *)ecx);
}

// ── 45-byte ─────────────────────────────────────────────────────────────────

// Stream_Deinit @ 0x0040F540 (45 bytes) — Stream deinit: set vtable + release sub-object
void __fastcall Stream_Deinit(void *This) {
    int *piVar1 = (int *)((int *)This)[1];
    *(int *)This = (intptr_t)&Vtbl_StreamDeinit;
    if (piVar1 != NULL) {
        typedef void (__cdecl *RelFunc)(int);
        RelFunc fn = (RelFunc)(*(int *)(*piVar1 + 0x14));
        fn(1);
    }
}

// GameGuard_ZeroFields @ 0x0053CC00 (45 bytes) — GameGuard class: zero 12 fields

// ── 48-byte ─────────────────────────────────────────────────────────────────

// HashTable_SetFieldsAndPrime @ 0x00406DB0 (48 bytes) — thiscall: set fields + random hash prime
void __fastcall HashTable_SetFieldsAndPrime(intptr_t ecx, int /*edx*/, int param_1, int param_2) {
    *(int *)(ecx + 0x10) = param_1;
    *(int *)(ecx + 0x14) = param_2;
    int r = rand();
    *(int *)(ecx + 0x1c) = ((r % 0xf0) / 2) * 2 + 0x6f;
}

// MoveBlurs @ 0x0046C3B0 (48 bytes) — tick blur pool, decrement counters.
//
// The blur/joint/trail shared pool is allocated as
// `g_RenderPool[100 * 0x2f0]` in globals.cpp.
// LegacyRenderPoolOff16 is the +16 anchor (= +4 from JointRenderPool). The walker reads
// fields at piVar2[-4..-2..0] which map to slot offsets 0..4..8..16 — all
// inside the 100-slot pool. Iteration count is 100 (matches IDA bound
// `< 0x7c72e78` = base + 100*0x2f0).
void __cdecl MoveBlurs(void) {
    int *piVar2 = &LegacyRenderPoolOff16;
    for (int slotIdx = 0; slotIdx < 100; ++slotIdx, piVar2 = (int*)((char*)piVar2 + 0x2f0)) {
        if (*(char *)(piVar2 - 4) != '\0') {
            int iVar1 = piVar2[-2];
            piVar2[-2] = iVar1 - 1;
            if (iVar1 - 1 < 1) {
                iVar1 = *piVar2;
                *piVar2 = iVar1 - 1;
                if (iVar1 - 1 < 1) {
                    *(BYTE *)(piVar2 - 4) = 0;
                }
            }
        }
    }
}

// ── 49-byte ─────────────────────────────────────────────────────────────────

// SetMatchInfo @ 0x0047EBA0 (49 bytes) - parametros del panel de evento
// (Devil Square / Blood Castle).  Los lee `sub_4BF2D0` (Render_MapLoadText).
// `m_iMatchTime` es un global aparte de `m_iMatchTimeMax` (0x00559CCC); no es
// una doble asignacion.
void __cdecl SetMatchInfo(BYTE byType, int iMaxTime, int iTime, int iMaxMonster, int iKillMonster_p) {
    m_byMatchType = byType;
    m_iMatchTimeMax = iMaxTime;
    m_iMatchTime = iTime;
    m_iMaxKillMonster = iMaxMonster;
    m_iKillMonster = iKillMonster_p;
}

// clearMatchInfo @ 0x0047EB80 (31 bytes).
// OJO: no es Fn_004827a0, que cae en medio de sub_4824C0 (el scan de flechas
// del inventario).
// IDA: clearMatchInfo (0x0047EB80)
void __cdecl clearMatchInfo(void) {
    m_byMatchType     = 0;
    m_iMatchTimeMax   = -1;
    m_iMatchTime      = -1;
    m_iMaxKillMonster = -1;
    m_iKillMonster    = -1;
}

// ── 50-byte ─────────────────────────────────────────────────────────────────

// getMonsterName @ 0x0047D200 — lookup name by type en la tabla MonsterScript.
// La tabla es de 512 × 0x36 y la carga NPCName_Load con Type[0]/Name[1].
// IDA: `mov dl,[eax]` (Type es un
// BYTE en [0]), stride 0x36, hasta GateAttribute.  Aca acotamos por el contador
// real (EditMonsterNumber = EditMonsterNumber) en vez del literal 0x7cf5600.
char *__cdecl getMonsterName(int type) {
    // DESVIACION (0.97.40): el nombre traducido que mandó el server va primero.
    if (char *text = gContentCatalog.GetMonsterText(type)) return text;
    int n = EditMonsterNumber;
    if (n > 512) n = 512;
    for (int i = 0; i < n; ++i) {
        BYTE *m = &MonsterScript[i * 0x36];
        if (m[0] == (BYTE)type)
            return (char *)(m + 1);   // Name en [1]
    }
    return NULL;
}


// ═══════════════════════════════════════════════════════════════════════════════
// END BATCH: ~80 functions implemented (1-52 bytes range)

// ── CErrorReport_Init (IDA-activated, absent in Ghidra) ──
int __cdecl CErrorReport_Init(void *lpBuffer, int iSize, int iKey)
{
  int iConvertSize; // esi
  int v4; // edi
  BYTE *v5; // ebx
  unsigned int v7; // esi

  iConvertSize = (16 - iKey) % 16;
  if ( iConvertSize >= iSize )
  {
    iConvertSize = iSize;
  }
  Xor_ConvertBlock((BYTE *)lpBuffer, iConvertSize, iKey);
  v4 = iSize - iConvertSize;
  v5 = (BYTE *)lpBuffer + iConvertSize;
  if ( iSize - iConvertSize <= 0 )
  {
    return iConvertSize + iKey;
  }
  if ( v4 >= 16 )
  {
    v7 = (unsigned int)v4 >> 4;
    v4 += -16 * ((unsigned int)v4 >> 4);
    do
    {
      Xor_ConvertBlock(v5, 16, 0);
      v5 += 16;
      --v7;
    }
    while ( v7 );
  }
  Xor_ConvertBlock(v5, v4, 0);
  return v4;
}

// ── CErrorReport_InitFields (IDA-activated, absent in Ghidra) ──
int __cdecl CErrorReport_InitFields(void* _this)
{
  FUN_00405290_impl(_this);
  return 0;
}

// ── Codec_NoopStartPass (IDA-activated, absent in Ghidra) ──
void Codec_NoopStartPass()
{
  ;
}

// ── GameGuard_ZeroFields (IDA-activated, absent in Ghidra) ──
int __cdecl GameGuard_ZeroFields(DWORD *_this)
{
  int result; // eax
  DWORD *v2; // edx
  DWORD *v3; // ecx

  result = 0;
  _this[5] = 0;
  _this[6] = 0;
  _this[7] = 0;
  _this[8] = 0;
  v2 = _this + 1;
  v3 = _this + 9;
  *v2 = 0;
  v2[1] = 0;
  v2[2] = 0;
  v2[3] = 0;
  *v3 = 0;
  v3[1] = 0;
  v3[2] = 0;
  v3[3] = 0;
  return result;
}

// System_Legacy.cpp


// IDA: FUN_004041e0 @ 0x004041E0 — HashTable::GetIndex — find slot for 4-byte key
// __thiscall(this=hashTableObj, param_1=key). Linear probe hash table lookup.
// Returns slot index or 0xFFFFFFFF if not found / table full.
// Vtable call at this+0xc for hash function, entries at this+8.
UINT __fastcall HashTable_GetIndex(void* ecx, void* /*edx*/, DWORD param_1) {
    (void)ecx; (void)param_1;
    // hash = vtable[3](param_1) — compute initial slot
    // Linear probe: compare 4-byte key at (this+8)[slot*4]
    //   if slot == {0,0,0,0}: return -1 (empty)
    //   if slot matches param_1: return slot
    //   advance slot = (slot+1) % capacity
    // If full: CErrorReport__Write("Hash table full — GetIndex"), return -1
    return 0xFFFFFFFF;
}

// ── Nodo de la hash-table anti-tamper: buffer UNICO compartido ────────────
//
// El binario hace, en 17 sitios, el mismo patron:
//
//     if ( HashTable_GetIndex(ctx, key) == -1 ) {
//         node = operator_new(0x585);
//         *(BYTE *)(node + 0x584) = 1;
//         HashTable_Insert(ctx, node, key);
//     }
//
// Por politica del proyecto la hash-table es anti-tamper y esta neutralizada:
// GetIndex (aca arriba) devuelve -1 siempre, asi que la rama de allocacion corre
// en CADA pasada (la capacidad es 1 con un slot centinela, no 0: el Insert corre
// su sondeo pero no guarda el nodo).  Alocar por nodo seria un leak de ~17 KB por
// frame (Inventory_HitTest aloca 12 nodos por frame), asi que se devuelve
// siempre el mismo buffer: nadie LEE los nodos.
//
// Los sitios escriben su flag en offsets distintos segun el tipo de nodo (+1, +4,
// +0x161, +0x584) y al compartir el buffer se pisan entre si.  Es inocuo: las
// unicas salidas de HashTable_Insert son un array muerto de 1 slot o
// CErrorReport_Write, que en este build es un stub vacio.
//
// Si algun dia se activa la hash-table de verdad, hay que volver a alocar por
// nodo (y entonces tambien habria que liberarlos), y ademas separar los tipos de
// nodo en vez de compartir un buffer.
void* AntiTamper_HashNode(void)
{
    static unsigned char s_node[0x585];
    return s_node;
}

// InitDirectSound @ 0x004044A0 — real implementation in src/Sound.cpp.

// IDA: FUN_00405420 @ 0x00405420 — CErrorReport_FindLogMarker (143 bytes IDA, port FIEL).
// Scans buffer for "###Log Begin###" markers, returns pointer to 4th-from-last marker
// (so newer log can keep the last 4 entries), or original buffer if < 5 markers found.
// Note: IDA shows __stdcall(char*, int) but a2 is a phantom param; only the buffer is used.
char* __stdcall CErrorReport_FindLogMarker(char* param_1) {
    static const char kLogMarker[] = "###Log Begin###";
    if (!param_1) return param_1;
    char* markers[128];
    int count = 0;
    char* p = param_1;
    while ((p = strchr(p, '#')) != nullptr) {
        if (strncmp(p, kLogMarker, sizeof(kLogMarker) - 1) == 0) {
            if (count < 128) markers[count++] = p;
            p += sizeof(kLogMarker) - 1;
        } else {
            ++p;
        }
    }
    if (count > 4) return markers[count - 4];
    return param_1;
}




// GetOSVersion @ 0x00405A20 (~461 lines) — Detect Windows version string
// Calls GetVersionExA, then giant switch on major/minor version to build OS name string.
// Detects Win95/98/ME/NT3.51/NT4/2000/XP/Server2003 + service pack info via registry.
// Writes result to si+0x80 (128-byte OS name buffer).
void __cdecl GetOSVersion(DWORD si) {
    // OSVERSIONINFOA ovi; ovi.dwOSVersionInfoSize = 0x94; GetVersionExA(&ovi);
    // Switch on ovi.dwMajorVersion (3,4,5):
    //   3.51 -> "Windows NT 3.51"
    //   4.0+platformId1 -> "Windows 95" (+ "OSR2" if CSD='C'|'B')
    //   4.10 -> "Windows 98" (+ "SE" if CSD='A')
    //   4.90 -> "Windows Me"
    //   4.0+platformId2 -> "Windows NT 4.0"
    //   5.0 -> "Windows 2000" + registry ProductType (Server/Professional)
    //   5.1 -> "Windows XP" + registry ProductType
    //   5.2 -> "Windows Server 2003"
    // Appends service pack string from ovi.szCSDVersion
    // stub: 461 lines of string copy + version detection
}

// IDA: FUN_00405e20 @ 0x00405E20 — Measure CPU speed via RDTSC + QueryPerformanceCounter
// Returns the number of TSC ticks per second of QPC time (= CPU MHz × 1e6 if TSC = clock).
// Used by GetCPUInfo to format the "%d MHz" suffix on the CPU name string.
//
// Port faithful from IDA sub_405E20: cpuid(1) check TSC bit, QPF, boost priority to
// realtime, pin to CPU 0, measure RDTSC across Sleep(ms), restore state, compute ratio.
#if defined(_WIN32) && !defined(__DREAMCAST__)
long long __cdecl Cpu_MeasureClockRate(DWORD param_1) {
    int regs[4] = {0,0,0,0};
    __cpuid(regs, 1);
    if ((regs[3] & 0x10) == 0) return 0;  /* no TSC */

    LARGE_INTEGER freq;
    if (!QueryPerformanceFrequency(&freq)) return 0;

    HANDLE hProc = GetCurrentProcess();
    HANDLE hThread = GetCurrentThread();
    DWORD priClass = GetPriorityClass(hProc);
    int threadPri = GetThreadPriority(hThread);
    DWORD_PTR procAff = 0, sysAff = 0;
    GetProcessAffinityMask(hProc, &procAff, &sysAff);

    SetPriorityClass(hProc, REALTIME_PRIORITY_CLASS);
#if defined(_WIN32) && !defined(__DREAMCAST__)
    SetThreadPriority(hThread, THREAD_PRIORITY_TIME_CRITICAL);
    SetProcessAffinityMask(hProc, 1);

    __cpuid(regs, 0);
    LARGE_INTEGER qpcStart, qpcEnd;
    QueryPerformanceCounter(&qpcStart);
    unsigned long long tscStart = __rdtsc();
    Platform::GetTimer().SleepMilliseconds(param_1);
    QueryPerformanceCounter(&qpcEnd);
    unsigned long long tscEnd = __rdtsc();

    SetProcessAffinityMask(hProc, procAff);
    SetThreadPriority(hThread, threadPri);
    SetPriorityClass(hProc, priClass);

    double tscDelta = (double)(long long)(tscEnd - tscStart);
    double qpcDelta = (double)(qpcEnd.QuadPart - qpcStart.QuadPart);
    double seconds = qpcDelta / (double)freq.QuadPart;
    if (seconds <= 0.0) return 0;
    return (long long)(tscDelta / seconds);
#else
    Platform::GetTimer().SleepMilliseconds(param_1);
#endif
}
#else
long long __cdecl Cpu_MeasureClockRate(DWORD param_1) { (void)param_1; return 0; }
#endif

// GetCPUInfo @ 0x00405F40 (~336 lines) — Detect CPU vendor + model string
// cpuid(0) -> vendor string (GenuineIntel / AuthenticAMD / etc)
// cpuid(1) -> family/model, then giant switch to map to human-readable name
// (Pentium Pro/2/3/4, AMD K5/K6/K7/Athlon/Duron, Cyrix, etc)
// Writes result to si (128-byte CPU name buffer) + appends " %dMHz" via FUN_00405e20.
void __cdecl GetCPUInfo(DWORD si) {
    (void)si;
    // cpuid(0) -> vendor ID at si[0..11]
    // cpuid(1) -> family = bits 8-11, model = bits 4-7
    // Switch on vendor:
    //   "AuthenticAMD": family 4->486, family 5->K5/K6, family 6->K7/Athlon/Duron
    //   "GenuineIntel": family 3/4/5->486/Pentium, family 6->PentiumPro/2/3, family 15->Pentium4
    //   "CyrixInstead": Cyrix models
    // Append " %dMHz" from FUN_00405e20(500)
    // stub: 336 lines of CPU identification
}

// GetDXVersion @ 0x00406270 (~154 lines) — Detect DirectX version installed
// Probes DDRAW.DLL, DINPUT.DLL, D3D8.DLL, D3D9.DLL via LoadLibrary/GetProcAddress.
// Tests DirectDrawCreate, DirectDrawCreateEx, CoCreateInstance for DirectMusic.
// Returns version code: 0=none, 0x100=DDraw1, 0x200=DInput, 0x300=DDraw2, 0x500=DDraw4,
// 0x600=DMusic, 0x601=DDraw7, 0x700=D3D8, 0x800=D3D8only, 0x900=D3D9.
DWORD __stdcall GetDXVersion_stub(void) {
    // LoadLibrary("DDRAW.DLL") -> GetProcAddress("DirectDrawCreate")
    // Create DDraw1, QI DDraw2 -> 0x100
    // LoadLibrary("DINPUT.DLL") -> GetProcAddress("DirectInputCreateA") -> 0x200
    // DDraw2->SetCooperativeLevel + CreateSurface -> 0x300
    // QI DDraw4 -> 0x500, QI DDraw7 -> 0x601
    // CoCreateInstance(CLSID_DirectMusicPerformance) -> 0x600
    // GetProcAddress("DirectDrawCreateEx") -> 0x601
    // LoadLibrary("D3D8.DLL") -> 0x700
    // LoadLibrary("D3D9.DLL") -> 0x900
    return 0x900;
}

// IDA: FUN_00406660 @ 0x00406660 — CErrorReport_DumpCallStack (port FIEL).
// __thiscall(this). Dumps CPU registers (CONTEXT_FULL) and walks EBP chain to
// log return addresses (up to 1024 frames) on crash. The function.h decl is
// __stdcall(void); IDA shows it's __thiscall(this) — we accept the void
// declaration since the call sites (vtable dispatch via CErrorReport) are not
// active in our build.
void __stdcall CErrorReport_DumpCallStack(void) {
    // Vtable historica no conectada. El diagnostico activo se instala mediante
    // Platform::IDiagnostics; se conserva esta entrada ABI sin callers activos.
}

// IDA: FUN_00406bd0 @ 0x00406BD0 — Packet cipher init (constructor)
// __fastcall(ecx=cipherObj). Sets vtable, calls HashTable_InitFields (key schedule),
// allocates random-sized obfuscation buffer at obj+6, allocates encode/decode buffers
// (0x400 entries * 4 bytes each), zeroes them, sets obj+8/+9 as read/write cursors.
void __fastcall PacketCipher_Initialize(void* param_1) {
    // *(int*)param_1 = &PTR_FUN_005524c8 (vtable)
    // HashTable_InitFields(param_1) — key schedule init
    // delete old buffer at param_1[6], alloc rand()%0xCC7+0x159 obfuscation bytes
    // param_1[3] = 0x400 (capacity)
    // param_1[1] = new byte[0x1000] (encode buffer)
    // param_1[2] = new byte[0x1000] (decode buffer)
    // Zero both buffers, set param_1[8]=param_1[1], param_1[9]=param_1[2]
    (void)param_1;
}

// IDA: FUN_00406e90 @ 0x00406E90 — Hash function A: hash 4-byte key with multiplier 0x83
// __fastcall(ecx=hashObj). Hashes 4 stack bytes: h = h*0x83 + byte[i], returns h % capacity.
UINT __fastcall PacketCipher_HashKey83(int param_1) {
    (void)param_1;
    // uint h = 0;
    // for (i = 0; i < 4; i++) h = h * 0x83 + key_bytes[i];
    // return h % *(uint*)(param_1 + 0xc);
    return 0;
}

// IDA: FUN_00406ef0 @ 0x00406EF0 — Hash function B: hash 4-byte key with configurable multiplier
// __fastcall(ecx=hashObj). Like FUN_00406e90 but uses multiplier from obj+0x1c.
UINT __fastcall PacketCipher_HashKeyConfigured(int param_1) {
    (void)param_1;
    // uint h = 0;
    // int mult = *(int*)(param_1 + 0x1c);
    // for (i = 0; i < 4; i++) h = key_bytes[i] + mult * h;
    // return h % *(uint*)(param_1 + 0xc);
    return 0;
}

// SMD importer removed (Data2/*.smd not shipped); no-op C stubs.
extern "C" void __cdecl FixupSMD(void) {}
extern "C" void __cdecl SMD2BMDModel(int, int) {}
extern "C" void __cdecl SMD2BMDAnimation(int, char) {}
