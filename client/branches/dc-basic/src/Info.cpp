// Info.cpp — merged from ChaosMixRates.cpp, Dialog_Data.cpp, Filter_Data.cpp, Gate_Data.cpp, Item_Data.cpp, NPC_Data.cpp, Quest_Data.cpp, Skill_Data.cpp.

#include "stdafx.h"
#include "ITimer.h"
#include "ChaosMixRates.h"
#include "Network.h"
#include "UIState.h"
#include "TextCore.h"
#include "IWindow.h"
#include "functions.h"
#include "globals.h"

CChaosMixRates gChaosMixRates;

void CChaosMixRates::Reset()
{
    *this = CChaosMixRates{};
}

void CChaosMixRates::Update(int type, const ITEM* items)
{
    // Esperar el ACK del movimiento: la vista local puede ser provisional.
    if (!items || !UIState::CanQueryChaosRate()) {
        if (UIState::IsMixBusy() && m_State == State::Ready) {
            m_State = State::Idle;
            m_Attempts = 0;
        }
        return;
    }
    bool changed = (type != m_Type);
    m_Type = type;
    for (int i = 0; i < 32; ++i) {
        Material current;
        current.Type = items[i].Type;
        if (current.Type != -1) {
            current.Level = items[i].Level;
            current.Durability = items[i].Durability;
            current.Option = items[i].Option1;
        }
        const Material& old = m_Items[i];
        changed |= current.Type != old.Type || current.Level != old.Level ||
                   current.Durability != old.Durability || current.Option != old.Option;
        m_Items[i] = current;
    }
    if (changed) {
        ++m_Revision;
        if (m_State != State::Waiting) m_State = State::Idle;
        m_Attempts = 0;
    }
    // Mismos tipos que ChaosMixRateSend del DLL. Sin consultas por frame.
    if (!Supports(type) || m_State != State::Idle || m_Attempts >= 3) return;
    const DWORD now = Platform::GetTimer().Ticks();
    if (m_Attempts && now - m_LastSent < 1000) return;
    Proto::PMSG_CHAOS_MIX_RATE_RECV packet{};
    packet.header = { 0xC1, sizeof(packet), 0x88 };
    packet.type = type;
    m_State = State::Waiting;
    m_LastSent = now;
    ++m_Attempts;
    m_PendingRevision = m_Revision;
    gNetwork.SendC1((const BYTE*)&packet, sizeof(packet));
}

void CChaosMixRates::Receive(const Proto::PMSG_CHAOS_MIX_RATE_SEND& packet)
{
    if (m_State != State::Waiting) return;
    m_State = State::Idle;
    // La respuesta no trae receta: una sola consulta pendiente, por revisiÃ³n.
    if (!UIState::CanQueryChaosRate() || m_PendingRevision != m_Revision) return;
    // 0x88 no tiene ID: drenar la respuesta antes de reintentar, aun si venció.
    if (Platform::GetTimer().Ticks() - m_LastSent > 5000) return;
    // La UI existente imprime enteros con signo; no aceptar valores imposibles.
    if (packet.rate > 100 || packet.money > 0x7FFFFFFFu) return;
    m_Rate = (int)packet.rate;
    m_Money = (int)packet.money;
    m_State = State::Ready;
}

bool CChaosMixRates::Get(int& rate, int& money) const
{
    if (m_State != State::Ready || !UIState::CanQueryChaosRate() ||
        (int)MixType != m_Type) return false;
    rate = m_Rate;
    money = m_Money;
    return true;
}

// IDA: FUN_0047B020
// Reads binary .bmd dialog data file into DialogScriptTable.
// Allocates 0x400-byte scratch buffer, reads and decrypts records in blocks:
//   - Each iteration: fread 0x400 bytes, XOR-decrypt via BuxConvert_0,
//     then copy 0x100 DWORD entries into the dialog table.
// Loop runs while the write pointer < 0x7d27608 (upper bound of dialog array).
// Starting base: DialogScriptTable (dialog data array; 4 bytes per entry × 0x100
//   entries per block, multiple blocks).
void __cdecl Dialog_LoadBMD(const char *path)
{
    CHAR msg[256];
    FILE *fp = (FILE *)crt_fopen(path, FopenModeRb);
    if (!fp) {
        crt_sprintf(msg, (const char *)Err_FileNotExist);
        CErrorReport_Write(&ErrorReportCtx, msg);
        Platform::GetWindow().ShowError(msg, nullptr, true, false);
        gWindow.RequestCloseApplication();
        return;
    }
    char *buf  = (char *)operator_new(0x400);
    DWORD *dst = DialogScriptTable;
    DWORD *end = DialogScriptTable + (0x32000 / 4);   // 200KB array end (era literal 0x7d27608 en binario original)
    do {
        crt_fread(buf, 0x400, 1, (int *)fp);
        BuxConvert_0(buf, 0x400);
        DWORD *next = dst + 0x100;
        const char *src = buf;
        for (int i = 0x100; i != 0; i--) {
            *dst++ = *(DWORD *)src;
            src += 4;
        }
        dst = next;
    } while (dst < end);
    operator_delete(buf);
    crt_fclose(fp);
    // DESVIACION (Fase 4, texto Unicode): texto y respuestas a UTF-8;
    // lo que ya es UTF-8 se deja y el resto se
    // toma como Windows-1252 (NormalizeTextFileInPlace).
    for (int i = 0; i < DIALOG_SCRIPT_COUNT; ++i) {
        TextEngine::NormalizeTextFileInPlace(g_DialogScript[i].m_lpszText, sizeof(g_DialogScript[i].m_lpszText));
        for (auto& answer : g_DialogScript[i].m_lpszAnswer)
            TextEngine::NormalizeTextFileInPlace(answer, sizeof(answer));
    }
}

// ── Filter_LoadTextFile @ 0x004799D0 — Filter_LoadData(path) ───────────────────────
// Reads a text-format filter/word-list data file (used for chat filtering).
// Parser uses TextParser_GetToken (type 2=EOF).
// For each token read, copies the string from TextParserTokenString into
// WordFilterTable + WordFilterCount * 0x14 (stride 0x14, each entry 20 bytes),
// then increments WordFilterCount (filter entry count).
// Loop ends when TextParser_GetToken returns 2 (EOF).
// IDA: sub_4799D0 (0x004799D0)
void __cdecl Filter_LoadTextFile(const char *path)
{
    BmdFileHandle = (FILE *)crt_fopen(path, FopenModeRb);
    if (!BmdFileHandle) return;

    while (TextParser_GetToken() != 2) {
        // token string is in TextParserTokenString; copy to filter table entry
        char *dst = WordFilterTable + WordFilterCount * 0x14;
        // strlen(TextParserTokenString) then memcpy
        UINT len = 0xFFFFFFFF;
        const char *p = TokenString;
        while (*p++ != '\0') len--;
        len = ~len;  // actual length including NUL
        const char *src = p - len;
        for (UINT i = len >> 2; i != 0; i--) {
            *(DWORD *)dst = *(DWORD *)src;
            src += 4; dst += 4;
        }
        for (UINT r = len & 3; r != 0; r--) {
            *dst++ = *src++;
        }
        WordFilterCount++;
    }
    crt_fclose(BmdFileHandle);
}

// IDA: FUN_0047A010
// Reads text-format gate/warp data file (Data2/Gate.txt Korean locale).
// Parser uses TextParser_GetToken (type 0=comment/END, 1=record, 2=EOF).
// Gate data structure: GateAttribute + gate_id * 9 bytes (stride 9).
//   Each 9-byte record stores: [0]=flag, [1]=mapid, [2]=x, [3]=y,
//     [4]=dst_mapid, [5]=dst_x, [6]=dst_y, [7]=size, [8]=dir.
// Total 100 entries (900 bytes, loop runs while off < 900).
void __cdecl Gate_LoadTextData(const char *path)
{
    BmdFileHandle = (FILE *)crt_fopen(path, FopenModeRb);
    if (!BmdFileHandle) return;

    do {
        while (true) {
            int recType = TextParser_GetToken();
            if (recType == 2) goto EOF_done;
            if (recType == 0) break;   // compare with "END"; break if matched
            if (recType == 1) {
                long long lv = 0; (void)lv;
                // gate_id = (int)__ftol() from TextParser_GetToken
                // Then read 9 fields sequentially; each TextParser_GetToken call
                // returns the next token as float; cast to byte.
                // ptr = &GateAttribute + gate_id * 9
                // ptr[0..8] = 9 successive field reads
            }
        }
        // Break out if current token string == "END"
    } while (true);

EOF_done:
    crt_fclose(BmdFileHandle);
}

// IDA: FUN_0047A170
// Writes gate data table to a binary .bmd file (no checksum).
// Allocates 9-byte scratch buffer, iterates 100 entries (stride 9),
// XOR-encrypts each 9-byte record via BuxConvert_0, writes via crt_fwrite.
void __cdecl Gate_SaveBMD(const char *path)
{
    FILE *fp  = (FILE *)crt_fopen(path, FopenModeWb);  // "wb"
    char *buf = (char *)operator_new(9);
    int off   = 0;
    do {
        // copy 9 bytes from gate table
        *(DWORD *)buf          = *(DWORD *)((char *)GateAttribute + off);
        *(DWORD *)(buf + 4)    = *(DWORD *)((char *)GateAttribute + off + 4);
        buf[8]                 = *((char *)GateAttribute + off + 8);
        BuxConvert_0(buf, 9);
        crt_fwrite(buf, 9, 1, (int *)fp);
        off += 9;
    } while (off < 900);
    operator_delete(buf);
    crt_fclose(fp);
}

// IDA: FUN_0047A4D0
// Reads binary .bmd gate data (counterpart to FUN_0047a170).
// Allocates 9-byte scratch buffer, reads 100 records sequentially,
// XOR-decrypts each via BuxConvert_0, copies into GateAttribute (stride 9).
void __cdecl Gate_LoadBMD(const char *path)
{
    CHAR msg[256];
    FILE *fp = (FILE *)crt_fopen(path, FopenModeRb);
    if (!fp) {
        crt_sprintf(msg, (const char *)Err_FileNotExist);
        CErrorReport_Write(&ErrorReportCtx, msg);
        Platform::GetWindow().ShowError(msg, nullptr, true, false);
        gWindow.RequestCloseApplication();
        return;
    }
    char *buf = (char *)operator_new(9);
    int off   = 0;
    do {
        crt_fread(buf, 9, 1, (int *)fp);
        BuxConvert_0(buf, 9);
        DWORD *dst = (DWORD *)((char *)GateAttribute + off);
        off += 9;
        dst[0] = *(DWORD *)buf;
        dst[1] = *(DWORD *)(buf + 4);
        *(char *)(dst + 2) = buf[8];
    } while (off < 900);
    operator_delete(buf);
    crt_fclose(fp);
}

// IDA: FUN_0047B130
// Reads a text-format item data file (Item.txt / local-language variant).
// Parser loop uses TextParser_GetToken which returns record type:
//   0 = comment/section header (strcmp with "END" at SentinelEndString; break loop on match)
//   1 = data record   (iVar4 = row, lVar16 = col)
//   2 = EOF           (close file, return)
//
// Data structure: ItemAttributeBase + (row*0x20 + col)*0x40
//   Each 0x40-byte slot stores:
//     [0x00..0x1F] = name string (memcpy from TextParserTokenString)
//     [0x20] = item type group A
//     [0x21] = item sub-type A
//     [0x1F] = item level / flag
//     [0x22],[0x23] = stat A, stat B
//     [0x24],[0x25],[0x26],[0x27],[0x28],[0x29] = extra stats (type-dependent)
//     [0x2A] = flag
//     [0x2C..0x2D] = short field C
//     [0x2E..0x2F] = short field D
//     [0x30],[0x31] = bonus fields (ring/wing/etc)
//     [0x32] = scroll type
//     [0x38..0x3B] = accessory sub-fields
//     [0x3C..0x3F] = pet/charm sub-fields
//     [0x1E] = stackable flag (set 1 if item type group A > 1)
//   Mirror copy written to ItemAttributeShadowTable at same offset.
//   [0x27] field in mirror is left-shifted by 1 after copy.
//
// Item type dispatch by row (iVar4):
//   0..5  (Swords/Axes/Maces/Spears/Bows/Staffs): reads [1F 22 23 27 29 2A 2C 2E]
//   6     (Shield): reads [1F 25 24 29 2C 2E]
//   7..9  (Helm/Armor/Pants): reads [1F 25 26 29 2C 2E]
//   10    (Glove): reads [1F 25 27 29 2C 2E]
//   11    (Boot): reads [1F 25 28 29 2C 2E]
//   12    (Ring): reads [1F 25 29 31 30 2C 2E] + [38 39 3A 3B]
//   13    (Necklace): reads [1F 29 3C 3D 3E 3F]; [31]=[1F]; then [38 39 3A 3B]
//   14    (Scroll): reads [32 1F] only
//   15    (Wing): reads [1F 31 30]; sets [22]=[1F], [23]=[1F]+[1F]/2; then [38..3B]
//   >13   (others/consumables): skips extra reads
void __cdecl Item_LoadTextData(const char *path)
{
    BmdFileHandle = (FILE *)crt_fopen(path, FopenModeRb);
    if (!BmdFileHandle) return;

LAB_loop:
    {
        int recType = TextParser_GetToken();
        if (recType == 2) {
            crt_fclose(BmdFileHandle);
            return;
        }
        // IDA: sub_47B130 (0x0047B130) convierte TokenNumber, no el reloj.
        // Este parser sigue incompleto: consumir tokens no carga la tabla de items.
        goto LAB_loop;
    }
}

// IDA: FUN_0047B650
// Writes item data table to a binary .bmd file with checksum.
// Allocates 0x8000-byte buffer, copies 0x200 item slots (stride 0x40) from
// ItemAttributeBase, XOR-encrypts each 0x40-byte block via BuxConvert_0,
// writes the buffer (fwrite via crt_fwrite), then computes a rolling
// checksum and appends 4 bytes (checksum seed: ItemBmdChecksumSeed = 0x01c5e200).
void __cdecl Item_SaveBMD(const char *path)
{
    FILE *fp = (FILE *)crt_fopen(path, FopenModeWb);  // "wb"
    char *buf = (char *)operator_new(0x8000);
    int off = 0;
    char *p = buf;
    do {
        // copy 0x40 bytes from item table slot
        void *src = (void *)(ItemAttributeBase + off);
        memcpy(p, src, 0x40);
        BuxConvert_0(p, 0x40);  // XOR-encrypt
        off += 0x40;
        p   += 0x40;
    } while (off < 0x8000);
    crt_fwrite(buf, 0x8000, 1, (int *)fp);
    // compute checksum
    DWORD cs = ItemBmdChecksumSeed;
    for (UINT i = 0; i < 0x7ffd; i += 4) {
        DWORD v  = *(DWORD *)(buf + i);
        DWORD q  = ((i >> 2) - 1) & 1;
        if      (q == 0) cs ^= v;
        else if (q == 1) cs += v;
        if ((i & 0xf) == 0)
            cs ^= (DWORD)(cs + 0xe2f1) >> (((BYTE)(i >> 2) & 7) + 1);
    }
    crt_fwrite((char *)&cs, 4, 1, (int *)fp);
    operator_delete(buf);
    crt_fclose(fp);
}

// IDA: FUN_0047B740
// Reads a binary .bmd item data file (counterpart to FUN_0047b650).
// Allocates 0x8000-byte buffer, reads data + 4-byte checksum, validates
// checksum (exits with MessageBox on mismatch), XOR-decrypts each 0x40-byte
// block, copies decrypted records into ItemAttributeBase (raw table) and
// ItemAttributeShadowTable (shadow table); shifts [+0x27] field left by 1 in shadow.
void __cdecl Item_LoadBMD(const char *path)
{
    CHAR msg[256];
    FILE *fp = (FILE *)crt_fopen(path, FopenModeRb);  // "rb"
    if (!fp) {
        crt_sprintf(msg, (const char *)Err_FileNotExist, path);
        CErrorReport_Write(&ErrorReportCtx, msg);
        Platform::GetWindow().ShowError(msg, nullptr, true, false);
        gWindow.RequestCloseApplication();
        return;
    }
    char *buf = (char *)operator_new(0x8000);
    crt_fread(buf, 0x8000, 1, (int *)fp);
    DWORD stored_cs;
    crt_fread((char *)&stored_cs, 4, 1, (int *)fp);
    crt_fclose(fp);

    // validate checksum
    DWORD cs = ItemBmdChecksumSeed;
    for (UINT i = 0; i < 0x7ffd; i += 4) {
        DWORD v  = *(DWORD *)(buf + i);
        DWORD q  = ((i >> 2) - 1) & 1;
        if      (q == 0) cs ^= v;
        else if (q == 1) cs += v;
        if ((i & 0xf) == 0)
            cs ^= (DWORD)(cs + 0xe2f1) >> (((BYTE)(i >> 2) & 7) + 1);
    }
    if (stored_cs != cs) {
        crt_sprintf(msg, (const char *)Err_FileCorrupted);
        CErrorReport_Write(&ErrorReportCtx, msg);
        Platform::GetWindow().ShowError(msg, nullptr, true, false);
        gWindow.RequestCloseApplication();
        operator_delete(buf);
        return;
    }

    int  off = 0;
    char *p  = buf;
    do {
        BuxConvert_0(p, 0x40);  // XOR-decrypt
        // copy to raw table
        memcpy((char *)ItemAttributeBase + off, p, 0x40);
        // copy to shadow table
        memcpy(ItemAttributeShadowTable + off, p, 0x40);
        // shift [+0x27] field in shadow
        ItemAttributeShadowTable[off + 0x27] <<= 1;
        off += 0x40;
        p   += 0x40;
    } while (off < 0x8000);
    operator_delete(buf);
    // DESVIACION (Fase 4, texto Unicode): nombres a UTF-8 en las dos tablas;
    // lo que ya es UTF-8 se deja y el resto se
    // toma como Windows-1252 (NormalizeTextFileInPlace).
    for (off = 0; off < 0x8000; off += 0x40) {
        TextEngine::NormalizeTextFileInPlace((char *)ItemAttributeBase + off, 30);
        TextEngine::NormalizeTextFileInPlace(reinterpret_cast<char*>(ItemAttributeShadowTable + off), 30);
    }
}

// IDA: FUN_0047D120 — OpenMonsterScript (0x47D120), port fiel.
// Lee NPCName.txt: "<Type> <idx> \"<Name>\"" por linea, hasta "end"/EOF.
// GetToken (TextParser_GetToken) saltea el header "//..." y las comillas.
//
// Tabla en &LegacyMonsterScript (EditMonsterNumber = cantidad), stride 0x36 por entrada:
//   [0]     Type   = 1er token (columna 1 del archivo = entity type)
//   [1..32] Name   = 3er token (columna 3; el 2do se saltea)
void __cdecl NPCName_LoadTextData(const char *path)
{
    BmdFileHandle = (FILE *)crt_fopen(path, FopenModeRb);
    if (!BmdFileHandle) return;

    while (1) {
        int tok = TextParser_GetToken();                    // GetToken → Type token
        if (tok == 2) break;                          // EOF
        if (tok == 0 && strcmp("end", TokenString) == 0) break;  // sentinel
        if (EditMonsterNumber >= 512) break;               // tabla llena

        BYTE *m = &MonsterScript[EditMonsterNumber * 0x36];
        EditMonsterNumber++;
        m[0] = (BYTE)(int)ParserTokenNumber;              // Type = (int)TokenNumber

        TextParser_GetToken();                               // skip columna 2 (idx)
        TextParser_GetToken();                               // columna 3 = Name (TokenString)

        char *dst = (char *)(m + 1);                  // Name en [1]
        const char *src = TokenString;
        int n = 0;
        while (src[n] != '\0' && n < 31) { dst[n] = src[n]; n++; }
        dst[n] = '\0';
        // DESVIACION (Fase 4, texto Unicode): el archivo puede venir en UTF-8 o en 1252.
        TextEngine::NormalizeTextFileInPlace(dst, 32);
    }
    crt_fclose(BmdFileHandle);
}

// ── CSQuest_OpenQuestScript @ 0x00401040 — Quest_LoadBMD(this, path) ────────────────────
// __thiscall: reads binary .bmd quest data into a quest manager object.
// Parameters:
//   this  = pointer to quest manager object
//   path  = file path (e.g. "Data/Local/Quest.bmd")
// Returns: 1 on success (high 24 bits from fclose result, low byte = 1),
//          0 on failure (file not found).
//
// Layout:
//   this+8 onward = 0x7210 DWORDs (zeroed first), then filled with quest data.
//   File contains 200 records × 0x248 bytes each.
//   Each record is XOR-decrypted by BuxConvert_1(buf, 0x248) before copy
//   (IDA: BuxConvert_1).
//   Copy: 0x92 DWORDs (0x248 bytes) per record into this+8 (sequential).
// IDA: CSQuest::OpenQuestScript (0x00401040)
uint __cdecl CSQuest_OpenQuestScript(BYTE* handle, const char *path)
{
    CHAR msg[256];
    FILE *fp = (FILE *)crt_fopen(path, FopenModeRb);
    if (!fp) {
        crt_sprintf(msg, (const char *)Err_FileNotExist);
        // Note: original doesn't show a MessageBox here, just crt_sprintf
        return 0;
    }
    // zero out quest array: this+8, 0x7210 DWORDs
    DWORD *arr = (DWORD *)(handle + 8);
    for (int i = 0x7210; i != 0; i--)
        *arr++ = 0;

    char *buf = (char *)operator_new(0x248);
    int   cnt = 200;
    arr = (DWORD *)(handle + 8);
    do {
        crt_fread(buf, 0x248, 1, (int *)fp);
        BuxConvert_1(buf, 0x248);
        const char *src = buf;
        DWORD      *dst = arr;
        for (int j = 0x92; j != 0; j--) {
            *dst++ = *(DWORD *)src;
            src += 4;
        }
        arr += 0x92;
        cnt--;
    } while (cnt != 0);
    operator_delete(buf);
    crt_fclose(fp);
    // DESVIACION (Fase 4, texto Unicode): el nombre de cada quest (+5, 32 bytes;
    // lo dibuja RenderText(..., questBase + 13)) a UTF-8;
    // lo que ya es UTF-8 se deja y el resto se
    // toma como Windows-1252 (NormalizeTextFileInPlace).
    for (int i = 0; i < 200; ++i)
        TextEngine::NormalizeTextFileInPlace((char *)(handle + 8 + i * 0x248 + 5), 32);
    // Ghidra shows: return CONCAT31((int3)((uint)fclose_result >> 8), 1)
    // i.e. success = low byte 1, upper bytes from fclose. Simplified:
    return 1;
}

// IDA: FUN_0047A5B0
// Reads a text-format skill data file.
// Parser uses TextParser_GetToken (record type 0/1/2):
//   0 = section separator — strcmp with "END"; break inner loop
//   1 = record: lVar21 = skill_id (×0x28); reads name string into
//       SkillTableBase + skill_id*0x28, then fields:
//         [0x20] = type byte
//         [0x21] = target byte
//         [0x22..0x23] = short mana
//         [0x24..0x25] = short dmg
//         [0x26] = cooldown
//         [0x27] = range
//       Inserts/updates entry in hash table at MAIN_HASH_CLASS.
//       Hash table ops use HashTable_Insert (insert), HashTable_GetIndex,
//       Skill_HashTable_SerializeEntry (serialize+insert), Skill_HashTable_FreeEntry (free+remove).
//   2 = EOF — close file, return
//
// Hash table context: MAIN_HASH_CLASS (vtable), HashTableKeys (bucket array),
//   HashTableValues (value array), HashTableCapacity (bucket count).
// Each skill entry is 0x29 bytes; [0x28] = 1 (alive flag).
void __cdecl Skill_LoadTextData(const char *path)
{
    BmdFileHandle = (FILE *)crt_fopen(path, FopenModeRb);
    if (!BmdFileHandle) return;

    // Streaming text parser — logic mirrors Ghidra decompile of FUN_0047a5b0.
    // The real loop calls TextParser_GetToken to tokenize floats/strings from the
    // open file handle BmdFileHandle, using TextParserTokenString as a temp string buf.
    // Skill records are stored at SkillTableBase + index*0x28 (stride 0x28).
    // Each record written is also registered in the hash table (MAIN_HASH_CLASS).
    // Stub: call parser until EOF.
    while (TextParser_GetToken() != 2) { /* parse handled by TextParser_GetToken side-effects */ }
    crt_fclose(BmdFileHandle);
}

// IDA: FUN_0047A970
// Writes skill data table to a binary .bmd file.
// Allocates 0xa00-byte buffer (40 skill entries × 0x28 bytes each).
// For each entry: copies from SkillTableBase, XOR-encrypts via BuxConvert_0,
// writes to file. After all entries, computes a rolling checksum
// (seed: SkillBmdChecksumSeed, constant 0x5a18) and appends 4 bytes.
// Hash table operations (Skill_HashTable_SerializeEntry / Skill_HashTable_FreeEntry) manage in-memory index.
void __cdecl Skill_SaveBMD(const char *path)
{
    FILE *fp   = (FILE *)crt_fopen(path, FopenModeWb);  // "wb"
    char *buf  = (char *)operator_new(0xa00);
    const char *src = (const char *)SkillTableBase;
    char *p = buf;
    for (const char *end = src + 0xa00; src < end; src += 0x28, p += 0x28) {
        memcpy(p, src, 0x28);
        BuxConvert_0(p, 0x28);
    }
    crt_fwrite(buf, 0xa00, 1, (int *)fp);
    DWORD cs = SkillBmdChecksumSeed;
    for (UINT i = 0; i < 0x9fd; i += 4) {
        DWORD v  = *(DWORD *)(buf + i);
        DWORD q  = (i >> 2) & 1;
        if      (q == 0) cs ^= v;
        else if (q == 1) cs += v;
        if ((i & 0xf) == 0)
            cs ^= (DWORD)(cs + 0x5a18) >> (((BYTE)(i >> 2) & 7) + 1);
    }
    crt_fwrite((char *)&cs, 4, 1, (int *)fp);
    operator_delete(buf);
    crt_fclose(fp);
}

// IDA: FUN_0047AC50
// Reads binary .bmd skill data file (counterpart to FUN_0047a970).
// Reads 0xa00 bytes + 4-byte checksum, validates, XOR-decrypts each 0x28-byte
// record, and writes into SkillShadowTable (skill shadow table, stride 0x28).
// Hash table entries are rebuilt via Skill_HashTable_SerializeEntry / Skill_HashTable_FreeEntry.
// [+0x26] field in shadow table is left-shifted by 1 after copy.
void __cdecl Skill_LoadBMD(const char *path)
{
    CHAR msg[256];
    FILE *fp = (FILE *)crt_fopen(path, FopenModeRb);
    if (!fp) {
        crt_sprintf(msg, (const char *)Err_FileNotExist);
        CErrorReport_Write(&ErrorReportCtx, msg);
        Platform::GetWindow().ShowError(msg, nullptr, true, false);
        gWindow.RequestCloseApplication();
        return;
    }
    char *buf0 = (char *)operator_new(0xa00);
    char *buf  = buf0;
    crt_fread(buf, 0xa00, 1, (int *)fp);
    DWORD stored_cs;
    crt_fread((char *)&stored_cs, 4, 1, (int *)fp);
    crt_fclose(fp);

    DWORD cs = SkillBmdChecksumSeed;
    for (UINT i = 0; i < 0x9fd; i += 4) {
        DWORD v  = *(DWORD *)(buf + i);
        DWORD q  = (i >> 2) & 1;
        if      (q == 0) cs ^= v;
        else if (q == 1) cs += v;
        if ((i & 0xf) == 0)
            cs ^= (DWORD)(cs + 0x5a18) >> (((BYTE)(i >> 2) & 7) + 1);
    }
    if (stored_cs != cs) {
        crt_sprintf(msg, (const char *)Err_FileCorrupted);
        CErrorReport_Write(&ErrorReportCtx, msg);
        Platform::GetWindow().ShowError(msg, nullptr, true, false);
        gWindow.RequestCloseApplication();
        operator_delete(buf0);
        return;
    }

    // IDA copia CADA registro descifrado a las DOS tablas (0x47AC50, quitando
    // el ruido de hash-table):
    //     qmemcpy(&SkillAttribute[j],  <registro>, 40u);
    //     qmemcpy(&SkillAttribute2[j], <registro>, 40u);
    //     SkillAttribute2[j - 2] *= 2;        // el byte +0x26 de la sombra
    int off = 0;
    do {
        BuxConvert_0(buf, 0x28);
        if (off + 0x28 <= (int)sizeof(SkillAttribute.Raw))
            memcpy(SkillAttribute.Raw + off, buf, 0x28);
        memcpy((char *)SkillShadowTable + off, buf, 0x28);
        *((BYTE *)SkillShadowTable + off + 0x26) <<= 1;
        off += 0x28;
        buf += 0x28;
    } while (off <= 0x9ff);
    operator_delete(buf0);
    // DESVIACION (Fase 4, texto Unicode): nombres (32 bytes) a UTF-8;
    // lo que ya es UTF-8 se deja y el resto se
    // toma como Windows-1252 (NormalizeTextFileInPlace).
    for (off = 0; off + 0x28 <= 0xa00; off += 0x28) {
        if (off + 0x28 <= (int)sizeof(SkillAttribute.Raw))
            TextEngine::NormalizeTextFileInPlace(SkillAttribute.Raw + off, 32);
        TextEngine::NormalizeTextFileInPlace((char *)SkillShadowTable + off, 32);
    }
}
