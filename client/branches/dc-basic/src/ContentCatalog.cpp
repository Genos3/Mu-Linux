#include "stdafx.h"
#include "ModelTypes.h"
#include "NetText.h"
#include "ResourceTables.h"
#include "EquipmentVisuals.h"
#include <algorithm>
#include "Text.h"
#include "ITimer.h"
#include "ContentCatalog.h"
#include "MapManager.h"
#include "ClientText.h"
#include <array>
#include "Sha256.h"
#include "ItemDefines.h"
#include "GameServerProtocol.h"
#include <map>
#include <string>
#include <vector>
#include "Network.h"
#include "IFileSystem.h"

extern "C" void DbgLogPublic(const char* msg);

CContentCatalog gContentCatalog;

#define MU_MIN(a,b) ((a)<(b)?(a):(b))
namespace {
constexpr int MAX_CATALOG_MONSTER = 512;
constexpr int MAX_CATALOG_MAP = 64;

struct PendingSection
{
    BYTE* records = nullptr;
    size_t bytes = 0;
    size_t capacity = 0;
    int recordSize = 0;
    int received = 0;
    int total = -1;
};
static void SectionClear(PendingSection& s) { s.bytes = 0; }
static void SectionAppend(PendingSection& s, const BYTE* data, size_t n) {
    if (!n) return;
    if (s.bytes + n > s.capacity) {
        size_t cap = s.capacity ? s.capacity * 2 : 4096;
        while (cap < s.bytes + n) cap *= 2;
        BYTE* p = (BYTE*)realloc(s.records, cap);
        if (!p) return;
        s.records = p; s.capacity = cap;
    }
    memcpy(s.records + s.bytes, data, n);
    s.bytes += n;
}
static void SectionAssign(PendingSection& s, const BYTE* data, size_t n) {
    SectionClear(s); SectionAppend(s, data, n);
}

PendingSection s_PendingItems;
PendingSection s_PendingMonsters;
PendingSection s_PendingFog;
PendingSection s_PendingEffects;
PendingSection s_PendingPets;
PendingSection s_PendingTooltips;
PendingSection s_PendingTexts;
PendingSection s_PendingGates;

// Gates del server (F3/F3) sobre la tabla de Gate.bmd, que se guarda para
// volver a ella al desconectar.
constexpr int MAX_CATALOG_GATE = 100;          // GateAttribute: 100 x 9 bytes
GATE_ATTRIBUTE s_VanillaGates[MAX_CATALOG_GATE];
bool s_HasVanillaGates = false;
bool s_HasGates = false;
WORD s_GateLevel[MAX_CATALOG_GATE];

// Skills del server (F3/F4): maná (+0x22), AG (+0x24) y rango (+0x26) de cada
// registro de SkillAttribute.  Se guardan los 8 bytes de skill.bmd que van
// después del nombre para volver a ellos al desconectar (los nombres los
// maneja F3/F0).
constexpr int MAX_CATALOG_SKILL = 64;           // SkillAttribute: 64 x 0x28
constexpr int SKILL_RECORD = 0x28;
constexpr int SKILL_DATA = 0x20;                // después del nombre
BYTE s_VanillaSkillData[MAX_CATALOG_SKILL][SKILL_RECORD - SKILL_DATA];
bool s_HasVanillaSkillData = false;
bool s_HasSkills = false;
PendingSection s_PendingSkills;
PendingSection s_PendingMapMusic;

// Textos traducidos del server (F3/F0).  Los nombres de items y skills se
// escriben en sus tablas; los originales se guardan para volver a ellos.
constexpr int MAX_SKILL_NAME = 64;            // SkillAttribute: 64 entradas x 40
constexpr int SKILL_NAME_SIZE = 32;
char s_VanillaSkillNames[MAX_SKILL_NAME][SKILL_NAME_SIZE];
bool s_HasVanillaSkillNames = false;
char s_MonsterTexts[512][64];                 // índice de monstruo -> nombre
constexpr int TOOLTIP_TEXT_LINES = 8;
#if defined(__DREAMCAST__)
constexpr int kMaxCatalogEntries = 256;
#else
constexpr int kMaxCatalogEntries = 4096;
#endif
struct TooltipEntry { int item; Proto::CATALOG_TOOLTIP lines[16]; int count; };
static TooltipEntry s_Tooltips[kMaxCatalogEntries];
static int s_TooltipCount = 0;
struct TipText { int key; char text[256]; };
static TipText s_TooltipTexts[kMaxCatalogEntries];
static int s_TooltipTextCount = 0;
struct PetEntry { int item; Proto::CATALOG_PET pet; };
static PetEntry s_Pets[kMaxCatalogEntries];
static int s_PetCount = 0;
static const char* TipTextFind(int key) {
    for (int i = 0; i < s_TooltipTextCount; ++i)
        if (s_TooltipTexts[i].key == key) return s_TooltipTexts[i].text;
    return nullptr;
}
static void TipTextSet(int key, const char* value) {
    for (int i = 0; i < s_TooltipTextCount; ++i)
        if (s_TooltipTexts[i].key == key) { snprintf(s_TooltipTexts[i].text, 256, "%s", value); return; }
    if (s_TooltipTextCount >= kMaxCatalogEntries) return;
    TipText& e = s_TooltipTexts[s_TooltipTextCount++];
    e.key = key; snprintf(e.text, sizeof(e.text), "%s", value);
}
static void TipTextClear() { s_TooltipTextCount = 0; }
static TooltipEntry* TooltipsFind(int item) {
    for (int i = 0; i < s_TooltipCount; ++i)
        if (s_Tooltips[i].item == item) return &s_Tooltips[i];
    return nullptr;
}
static TooltipEntry* TooltipsAdd(int item) {
    TooltipEntry* e = TooltipsFind(item);
    if (e) return e;
    if (s_TooltipCount >= kMaxCatalogEntries) return nullptr;
    e = &s_Tooltips[s_TooltipCount++];
    memset(e, 0, sizeof(*e)); e->item = item;
    return e;
}
static const Proto::CATALOG_PET* PetsFind(int item) {
    for (int i = 0; i < s_PetCount; ++i)
        if (s_Pets[i].item == item) return &s_Pets[i].pet;
    return nullptr;
}

// Efecto ya resuelto (textura cargada) de un item.
struct ItemEffect
{
    Proto::CATALOG_EFFECT Data;
    int Bitmap;          // slot de textura a usar
};
struct EffectEntry { int item; ItemEffect list[8]; int count; };
static EffectEntry s_Effects[kMaxCatalogEntries];
static int s_EffectCount = 0;
static EffectEntry* EffectsFind(int item) {
    for (int i = 0; i < s_EffectCount; ++i)
        if (s_Effects[i].item == item) return &s_Effects[i];
    return nullptr;
}
static EffectEntry* EffectsAdd(int item) {
    EffectEntry* e = EffectsFind(item);
    if (e) return e;
    if (s_EffectCount >= kMaxCatalogEntries) return nullptr;
    e = &s_Effects[s_EffectCount++];
    memset(e, 0, sizeof(*e)); e->item = item;
    return e;
}
struct StrInt { char key[260]; int value; };
static StrInt s_LoadedTextures[kMaxCatalogEntries];
static int s_LoadedTextureCount = 0;
static int StrIntFind(const StrInt* arr, int n, const char* key) {
    for (int i = 0; i < n; ++i) if (strcmp(arr[i].key, key) == 0) return arr[i].value;
    return -1;
}
static bool StrIntHas(const StrInt* arr, int n, const char* key) {
    for (int i = 0; i < n; ++i) if (strcmp(arr[i].key, key) == 0) return true;
    return false;
}
static void StrIntSet(StrInt* arr, int& n, const char* key, int value) {
    for (int i = 0; i < n; ++i)
        if (strcmp(arr[i].key, key) == 0) { arr[i].value = value; return; }
    if (n >= kMaxCatalogEntries) return;
    snprintf(arr[n].key, sizeof(arr[n].key), "%s", key);
    arr[n].value = value; ++n;
}
static void StrIntClear(int& n) { n = 0; }

static BYTE* s_VanillaAttributes = nullptr;
static size_t s_VanillaAttributesSize = 0;

struct ItemExtraData
{
    bool  Present = false;
    WORD  Behavior = 0;
    BYTE  Skill = 0;
    bool  HasGlow = false;
    float Glow[3] = {};
    bool  HasPose = false;
    CatalogItemPose Pose = {};
    int   Model = -1;
    bool  HasWing = false;
    CatalogWing Wing = {};
    int   EntityModel = -1;
    int   Slot = -1;
};

// Piezas puestas: por entidad, modelo lógico -> modelo propio.
constexpr int MAX_ENTITY = 400;
constexpr int ENTITY_STRIDE = CHARACTER_STRIDE;
constexpr int ENTITY_PARTS = 9;
struct EntityPart { short Logic; short Own; };
EntityPart s_EntityParts[MAX_ENTITY][ENTITY_PARTS];
bool s_EntityPartsInit = false;

int EntityIndex(const void* c)
{
    const uintptr_t base = (uintptr_t)CharactersClient;
    const uintptr_t ptr = (uintptr_t)c;
    if (!base || ptr < base) return -1;
    const uintptr_t off = ptr - base;
    if (off % ENTITY_STRIDE != 0 || off / ENTITY_STRIDE >= MAX_ENTITY) return -1;
    return (int)(off / ENTITY_STRIDE);
}

void InitEntityParts()
{
    if (s_EntityPartsInit) return;
    for (EntityPart (&row)[ENTITY_PARTS] : s_EntityParts)
        for (EntityPart& part : row) part = { -1, -1 };
    s_EntityPartsInit = true;
}

static ItemExtraData s_Items[ITEM_MAX_EX];
// memset a 0 dejaría Model/EntityModel en 0 (= ranura de modelo del mapa),
// haciendo que los ítems sin modelo propio del catálogo se dibujen como
// Tree01 en Lorencia o como pared en Dungeon. El valor ausente es -1.
static void ResetItems()
{
    memset(s_Items, 0, sizeof(s_Items));
    for (int i = 0; i < ITEM_MAX_EX; ++i) {
        s_Items[i].Model = -1;
        s_Items[i].EntityModel = -1;
        s_Items[i].Slot = -1;
    }
}
CatalogMonster s_Monsters[MAX_CATALOG_MONSTER] = {};
struct FogEntry { bool Present; float Day[3]; float Night[3]; float Start, End; };
FogEntry s_Fog[MAX_CATALOG_MAP] = {};
static StrInt s_LoadedModels[kMaxCatalogEntries];
static int s_LoadedModelCount = 0;
constexpr int kMaxDynamicModelSlots = 4096;
static int s_DynamicModelItem[kMaxDynamicModelSlots];
static unsigned int s_TwoSidedMeshes[kMaxDynamicModelSlots];
static bool s_DynamicModelItemInit = false;
static void InitDynamicModelArrays() {
    if (s_DynamicModelItemInit) return;
    for (int i = 0; i < kMaxDynamicModelSlots; ++i) {
        s_DynamicModelItem[i] = -1; s_TwoSidedMeshes[i] = 0;
    }
    s_DynamicModelItemInit = true;
}

// Cuenta los triángulos cuya orientación contradice sus normales.  Un modelo
// hecho para dibujarse de los dos lados los tiene; con el descarte de caras
// del 0.97k esas caras desaparecen y la malla se ve a través.
unsigned int FindTwoSidedMeshes(const BYTE* model)
{
    unsigned int bits = 0;
    const short meshCount = *(const short*)(model + 0x24);
    const BYTE* meshes = (const BYTE*)(uintptr_t)(intptr_t)((BMD*)(uintptr_t)(model))->Meshs;
    if (!meshes) return 0;
    for (int m = 0; m < meshCount && m < 32; ++m) {
        const BYTE* mesh = meshes + m * sizeof(ClothModelMesh);
        const short vCount = *(const short*)(mesh + 4), nCount = *(const short*)(mesh + 6);
        const short fCount = *(const short*)(mesh + 10);
        const BYTE* verts = (const BYTE*)(uintptr_t)(intptr_t)((ClothModelMesh*)(uintptr_t)mesh)->Vertices;
        const BYTE* norms = (const BYTE*)(uintptr_t)(intptr_t)((ClothModelMesh*)(uintptr_t)mesh)->Normals;
        const BYTE* faces = (const BYTE*)(uintptr_t)(intptr_t)((ClothModelMesh*)(uintptr_t)mesh)->Triangles;
        if (!verts || !norms || !faces) continue;
        int inverted = 0;
        for (int f = 0; f < fCount; ++f) {
            const short* vi = (const short*)(faces + f * 0x24 + 2);
            const short* ni = (const short*)(faces + f * 0x24 + 10);
            bool valid = true;
            for (int k = 0; k < 3; ++k)
                if (vi[k] < 0 || vi[k] >= vCount || ni[k] < 0 || ni[k] >= nCount) valid = false;
            if (!valid) continue;
            const float* a = (const float*)(verts + vi[0] * 0x10 + 4);
            const float* b = (const float*)(verts + vi[1] * 0x10 + 4);
            const float* c = (const float*)(verts + vi[2] * 0x10 + 4);
            const float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
            const float v[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
            const float face[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
            float dot = 0.0f;
            for (int k = 0; k < 3; ++k) {
                const float* n = (const float*)(norms + ni[k] * 0x14 + 4);
                dot += face[0] * n[0] + face[1] * n[1] + face[2] * n[2];
            }
            if (dot < 0.0f) ++inverted;
        }
        if (inverted > 0) bits |= 1u << m;
    }
    return bits;
}

ITEM_ATTRIBUTE* Attributes()
{
    const uintptr_t base = ItemAttribute_Base();
    return base ? (ITEM_ATTRIBUTE*)base : nullptr;
}

BYTE ClampByte(int value)
{
    return (BYTE)(value < 0 ? 0 : (value > 255 ? 255 : value));
}

void Log(const char* fmt, ...)
{
    char text[256];
    va_list args;
    va_start(args, fmt);
    Platform::TextVFormatTruncated(text, sizeof(text), Platform::TruncateText, fmt, args);
    va_end(args);
    DbgLogPublic(text);
}

// Una ruta del catálogo: relativa a Data, sin "..", sin unidad ni raíz.  Se
// normalizan las barras dobles que traen los txt del Encoder.
bool NormalizeFolder(const char* in, char* out, size_t size)
{
    size_t n = 0;
    for (const char* p = in; *p && n + 2 < size; ++p) {
        const char ch = (*p == '/') ? '\\' : *p;
        if (ch == '\\' && n > 0 && out[n - 1] == '\\') continue;
        if (!isalnum((unsigned char)ch) && ch != '\\' && ch != '_' && ch != '-' && ch != '.' && ch != ' ')
            return false;
        out[n++] = ch;
    }
    if (n > 0 && out[n - 1] != '\\') out[n++] = '\\';
    out[n] = 0;
    return n > 1 && out[0] != '\\' && strstr(out, "..") == nullptr;
}

bool ValidName(const char* name)
{
    if (!name[0]) return false;
    for (const char* p = name; *p; ++p)
        if (!isalnum((unsigned char)*p) && *p != '_' && *p != '-' && *p != '.') return false;
    return strstr(name, "..") == nullptr;
}

bool ReadSection(PendingSection& section, const BYTE* msg, int size)
{
    if (size < (int)sizeof(Proto::PMSG_CATALOG_HEAD)) return false;
    Proto::PMSG_CATALOG_HEAD head;
    memcpy(&head, msg, sizeof(head));
    if (head.version != Proto::CATALOG_VERSION || head.recordSize == 0) return false;
    const int bytes = head.count * head.recordSize;
    if ((int)sizeof(head) + bytes > size) return false;
    if (head.chunk == 0) {
        SectionClear(section);
        section.received = 0;
        section.recordSize = head.recordSize;
        section.total = head.totalChunks;
    }
    if (head.recordSize != section.recordSize || head.chunk != section.received) return false;
    SectionAppend(section, msg + sizeof(head), (size_t)bytes);
    ++section.received;
    return true;
}

// Velocidades de animación de un modelo de monstruo del catálogo (DLL
// CustomMonster: OpenMonsterModel / OpenNpcModel).
void SetMonsterSpeeds(int slot, bool npc)
{
    if (slot < 0 || !ModelsBase) return;
    BYTE* model = (BYTE*)(uintptr_t)ModelsBase + slot * BMD_STRIDE;
    BYTE* actions = *(BYTE**)&((BMD*)(uintptr_t)(model))->Actions;
    const short count = *(short*)(model + 0x26);
    if (!actions || count <= 0) return;
    if (npc) {
        for (int i = 0; i < count; ++i) *(float*)(actions + sizeof(ModelAnimationAction) * i + 4) = 0.25f;
        return;
    }
    static const float speeds[7] = { 0.25f, 0.2f, 0.34f, 0.33f, 0.33f, 0.5f, 0.55f };
    for (int i = 0; i < count && i < 7; ++i) *(float*)(actions + sizeof(ModelAnimationAction) * i + 4) = speeds[i];
    if (count > 6) *(bool*)(actions + sizeof(ModelAnimationAction) * 6) = true;   // MONSTER01_DIE: Loop
}

bool SectionComplete(const PendingSection& section)
{
    return section.total >= 0 && section.received == section.total;
}

// ---- Caché en disco ----------------------------------------------------
// Un archivo por sección: cabecera + los registros tal como llegaron.
struct CacheFileHead
{
    char Magic[4];          // "MUCC"
    unsigned int Version;  // 2 (la 1 guardaba un FNV que no se verificaba)
    unsigned char Hash[8];   // CatalogSectionHash de los registros
    unsigned short RecordSize;
    unsigned short Reserved;
    unsigned int Bytes;
};
static_assert(sizeof(CacheFileHead) == 24, "cabecera de la caché");

struct SectionHash { unsigned char b[8]; };
static SectionHash HashOf(unsigned short recordSize, const PendingSection& section) {
    SectionHash hash;
    CatalogSectionHash(recordSize, section.records, section.bytes, hash.b);
    return hash;
}
static bool SameHash(const SectionHash& a, const unsigned char* b) { return memcmp(a.b, b, 8) == 0; }

const BYTE kCachedSections[] = { 0xE7, 0xE8, 0xE9, 0xEC, 0xEE, 0xEF, 0xF3, 0xF4, 0xF7 };
static char s_CacheDir[260] = {};       // "Cache/<ip>_<puerto>", vacío = sin caché
struct SyncHashEntry { int subh; SectionHash hash; };
static SyncHashEntry s_SyncHash[64];
static int s_SyncHashCount = 0;
static const SectionHash* SyncHashFind(int subh) {
    for (int i = 0; i < s_SyncHashCount; ++i) if (s_SyncHash[i].subh == subh) return &s_SyncHash[i].hash;
    return nullptr;
}
static void SyncHashSet(int subh, const SectionHash& hash) {
    for (int i = 0; i < s_SyncHashCount; ++i)
        if (s_SyncHash[i].subh == subh) { s_SyncHash[i].hash = hash; return; }
    if (s_SyncHashCount >= 64) return;
    s_SyncHash[s_SyncHashCount].subh = subh;
    s_SyncHash[s_SyncHashCount].hash = hash;
    ++s_SyncHashCount;
}
static void SyncHashClear() { s_SyncHashCount = 0; }
static void CacheFile(char* out, size_t cap, BYTE subh) {
    snprintf(out, cap, "%s/%02X.bin", s_CacheDir, subh);
}

// Lee una sección y verifica que los registros den el hash de la cabecera.  Si
// no (archivo editado, cortado o de otra versión), se borra y devuelve false.
bool CacheRead(BYTE subh, CacheFileHead& head, PendingSection& section)
{
    if (!s_CacheDir[0]) return false;
    char path[300]; CacheFile(path, sizeof(path), subh);
    FILE* f = Platform::GetFileSystem().Open(path, "rb");
    if (!f) return false;
    bool ok = fread(&head, sizeof(head), 1, f) == 1 && memcmp(head.Magic, "MUCC", 4) == 0 &&
              head.Version == 2 && head.RecordSize > 0 && head.Bytes % head.RecordSize == 0 &&
              head.Bytes <= 8u * 1024 * 1024;
    if (ok) {
        SectionClear(section);
        BYTE* data = (BYTE*)malloc(head.Bytes ? head.Bytes : 1);
        ok = data && (head.Bytes == 0 || fread(data, head.Bytes, 1, f) == 1);
        if (ok) SectionAssign(section, data, head.Bytes);
        free(data);
    }
    fclose(f);
    if (ok && !SameHash(HashOf(head.RecordSize, section), head.Hash)) {
        Log("ContentCatalog: %02X de la caché no coincide con su hash, se descarta", subh);
        ok = false;
    }
    if (!ok) remove(path);
    return ok;
}

// Guarda una sección recién recibida con el hash que anunció el F3:F6.  Si no
// hubo F3:F6 (server viejo, o una sección que el server reenvía sola al
// recargar) no se guarda: el hash no se conoce.
void CacheStore(BYTE subh, const PendingSection& section)
{
    const SectionHash* announced = SyncHashFind(subh);
    if (!s_CacheDir[0] || !announced) return;
    // Sólo se guarda lo que coincide con lo anunciado: una sección que el
    // server reenvía sola al recargar trae otro contenido que el del F3:F6.
    const SectionHash hash = HashOf((unsigned short)section.recordSize, section);
    if (!SameHash(hash, announced->b)) return;
    Platform::GetFileSystem().EnsureDirectory("Cache");
    Platform::GetFileSystem().EnsureDirectory(s_CacheDir);
    char path[300]; CacheFile(path, sizeof(path), subh);
    FILE* f = Platform::GetFileSystem().Open(path, "wb");
    if (!f) return;
    CacheFileHead head = {};
    memcpy(head.Magic, "MUCC", 4);
    head.Version = 2;
    memcpy(head.Hash, hash.b, sizeof(head.Hash));
    head.RecordSize = (unsigned short)section.recordSize;
    head.Bytes = (unsigned int)section.bytes;
    bool ok = fwrite(&head, sizeof(head), 1, f) == 1 &&
              (section.bytes == 0 || fwrite(section.records, section.bytes, 1, f) == 1);
    fclose(f);
    if (!ok) remove(path);
}

// ReadSection + guardar en la caché cuando la sección se completa.
bool ReceiveSection(PendingSection& section, BYTE subh, const BYTE* msg, int size)
{
    if (!ReadSection(section, msg, size)) {
        Log("ContentCatalog: %02X descartado (size=%d)", subh, size);
        return false;
    }
    if (SectionComplete(section)) CacheStore(subh, section);
    return true;
}

PendingSection* PendingFor(BYTE subh)
{
    switch (subh) {
        case 0xE7: return &s_PendingItems;
        case 0xE8: return &s_PendingMonsters;
        case 0xE9: return &s_PendingFog;
        case 0xEC: return &s_PendingEffects;
        case 0xEE: return &s_PendingPets;
        case 0xEF: return &s_PendingTooltips;
        case 0xF3: return &s_PendingGates;
        case 0xF4: return &s_PendingSkills;
        case 0xF7: return &s_PendingMapMusic;
        default:   return nullptr;
    }
}
} // namespace

void CContentCatalog::ReceiveItems(const BYTE* msg, int size)
{
    ReceiveSection(s_PendingItems, 0xE7, msg, size);
}

void CContentCatalog::ReceiveMonsters(const BYTE* msg, int size)
{
    ReceiveSection(s_PendingMonsters, 0xE8, msg, size);
}

void CContentCatalog::ReceiveMapFog(const BYTE* msg, int size)
{
    ReceiveSection(s_PendingFog, 0xE9, msg, size);
}

void CContentCatalog::ReceiveEffects(const BYTE* msg, int size)
{
    ReceiveSection(s_PendingEffects, 0xEC, msg, size);
}

void CContentCatalog::ReceivePets(const BYTE* msg, int size)
{
    ReceiveSection(s_PendingPets, 0xEE, msg, size);
}

void CContentCatalog::ReceiveTooltips(const BYTE* msg, int size)
{
    ReceiveSection(s_PendingTooltips, 0xEF, msg, size);
}

void CContentCatalog::ReceiveGates(const BYTE* msg, int size)
{
    if (ReceiveSection(s_PendingGates, 0xF3, msg, size)) ApplyGates();
}

void CContentCatalog::ApplyGates()
{
    if (!SectionComplete(s_PendingGates) || !GateAttribute) return;
    if (!s_HasVanillaGates) {
        memcpy(s_VanillaGates, GateAttribute, sizeof(s_VanillaGates));
        s_HasVanillaGates = true;
    }
    memset(GateAttribute, 0, sizeof(s_VanillaGates));
    memset(s_GateLevel, 0, sizeof(s_GateLevel));
    const int gateSize = s_PendingGates.recordSize;
    int count = 0;
    for (size_t off = 0; gateSize > 0 && off + gateSize <= s_PendingGates.bytes; off += gateSize) {
        Proto::CATALOG_GATE row = {};
        memcpy(&row, s_PendingGates.records + off, MU_MIN((int)sizeof(row), gateSize));
        if (row.Index >= MAX_CATALOG_GATE) {
            Log("ContentCatalog: gate %u fuera de la tabla (0..%d), se ignora", row.Index, MAX_CATALOG_GATE - 1);
            continue;
        }
        GATE_ATTRIBUTE& gate = GateAttribute[row.Index];
        gate.Flag = row.Flag;
        gate.Map = row.Map;
        gate.StartX = row.X;
        gate.StartY = row.Y;
        gate.EndX = row.TX;
        gate.EndY = row.TY;
        gate.Target = (unsigned char)((row.Target < MAX_CATALOG_GATE) ? row.Target : 0);
        gate.Direction = row.Dir;
        gate.RequireLevel = (unsigned char)((row.MinLevel > 255) ? 255 : row.MinLevel);
        s_GateLevel[row.Index] = row.MinLevel;
        ++count;
    }
    s_HasGates = true;
    s_PendingGates = PendingSection();
    Log("ContentCatalog: %d gates", count);
}

void CContentCatalog::ReceiveMapMusic(const BYTE* msg, int size)
{
    if (ReceiveSection(s_PendingMapMusic, 0xF7, msg, size)) ApplyMapMusic();
}

void CContentCatalog::ApplyMapMusic()
{
    if (!SectionComplete(s_PendingMapMusic)) return;
    gMapManager.ClearServerMusic();
    const int rowSize = s_PendingMapMusic.recordSize;
    int count = 0;
    for (size_t off = 0; rowSize > 0 && off + rowSize <= s_PendingMapMusic.bytes; off += rowSize) {
        Proto::CATALOG_MAP_MUSIC row = {};
        memcpy(&row, s_PendingMapMusic.records + off, MU_MIN((int)sizeof(row), rowSize));
        row.Music[sizeof(row.Music) - 1] = 0;
        if (gMapManager.SetServerMusic(row.Map, row.Music)) ++count;
        else Log("ContentCatalog: música '%s' del mapa %u no válida, se ignora", row.Music, row.Map);
    }
    s_PendingMapMusic = PendingSection();
    Log("ContentCatalog: música propia en %d mapas", count);
}

void CContentCatalog::ReceiveSkills(const BYTE* msg, int size)
{
    if (ReceiveSection(s_PendingSkills, 0xF4, msg, size)) ApplySkills();
}

void CContentCatalog::ApplySkills()
{
    if (!SectionComplete(s_PendingSkills)) return;
    BYTE* const table = (BYTE*)SkillAttribute.Raw;
    if (!s_HasVanillaSkillData) {
        for (int i = 0; i < MAX_CATALOG_SKILL; ++i)
            memcpy(s_VanillaSkillData[i], table + i * SKILL_RECORD + SKILL_DATA, sizeof(s_VanillaSkillData[i]));
        s_HasVanillaSkillData = true;
    }
    const int skillSize = s_PendingSkills.recordSize;
    int count = 0;
    for (size_t off = 0; skillSize > 0 && off + skillSize <= s_PendingSkills.bytes; off += skillSize) {
        Proto::CATALOG_SKILL row = {};
        memcpy(&row, s_PendingSkills.records + off, MU_MIN((int)sizeof(row), skillSize));
        if (row.Index >= MAX_CATALOG_SKILL) {
            Log("ContentCatalog: skill %u fuera de la tabla (0..%d), se ignora", row.Index, MAX_CATALOG_SKILL - 1);
            continue;
        }
        BYTE* const entry = table + row.Index * SKILL_RECORD;
        memcpy(entry + 0x22, &row.Mana, sizeof(row.Mana));
        memcpy(entry + 0x24, &row.BP, sizeof(row.BP));
        entry[0x26] = row.Range;
        ++count;
    }
    s_HasSkills = true;
    s_PendingSkills = PendingSection();
    Log("ContentCatalog: %d skills", count);
}

void CContentCatalog::SetServer(const char* ip, unsigned int port)
{
    s_CacheDir[0] = 0;
    if (!ip || !*ip) return;
    size_t n = 0;
    const char* prefix = "Cache/";
    while (*prefix && n + 1 < sizeof(s_CacheDir)) s_CacheDir[n++] = *prefix++;
    for (const char* p = ip; *p && n + 1 < sizeof(s_CacheDir); ++p)
        s_CacheDir[n++] = (isalnum((unsigned char)*p) || *p == '.' || *p == '-') ? *p : '_';
    snprintf(s_CacheDir + n, sizeof(s_CacheDir) - n, "_%u", port);
}

void CContentCatalog::SendCacheList()
{
    BYTE pkt[8 + Proto::CATALOG_CACHE_MAX * sizeof(Proto::CATALOG_CACHE_ENTRY)] = {};
    int count = 0;
    for (BYTE subh : kCachedSections) {
        CacheFileHead head;
        PendingSection section;
        if (!CacheRead(subh, head, section)) continue;
        Proto::CATALOG_CACHE_ENTRY entry = {};
        entry.subh = subh;
        memcpy(entry.hash, head.Hash, sizeof(entry.hash));
        memcpy(pkt + 8 + count * sizeof(entry), &entry, sizeof(entry));
        ++count;
    }
    if (count == 0) return;
    pkt[0] = 0xC1;
    pkt[1] = (BYTE)(8 + count * sizeof(Proto::CATALOG_CACHE_ENTRY));
    pkt[2] = 0xF1;
    pkt[3] = 0x06;
    pkt[4] = (BYTE)count;
    gNetwork.Send(pkt, pkt[1]);
    Log("ContentCatalog: F1/06 con %d secciones en caché (%s)", count, s_CacheDir);
}

void CContentCatalog::ReceiveSync(const BYTE* msg, int size)
{
    SyncHashClear();
    if (size < 8) return;
    int count = msg[4];
    if (count > Proto::CATALOG_CACHE_MAX || 8 + count * (int)sizeof(Proto::CATALOG_CACHE_ENTRY) > size) return;
    int loaded = 0;
    bool broken = false;
    for (int i = 0; i < count; ++i) {
        Proto::CATALOG_CACHE_ENTRY entry;
        memcpy(&entry, msg + 8 + i * sizeof(entry), sizeof(entry));
        SectionHash announced;
        memcpy(announced.b, entry.hash, sizeof(announced.b));
        SyncHashSet(entry.subh, announced);
        if (!entry.cached) continue;
        PendingSection* section = PendingFor(entry.subh);
        CacheFileHead head;
        if (!section || !CacheRead(entry.subh, head, *section) ||
            memcmp(head.Hash, announced.b, sizeof(announced.b)) != 0) {
            // El server no la va a mandar y no se puede leer: el catálogo queda
            // incompleto en este login.  Se borra la caché para que el próximo
            // la pida entera.
            Log("ContentCatalog: no se pudo leer %02X de la caché", entry.subh);
            broken = true;
            continue;
        }
        /* records already filled by CacheRead */
        section->recordSize = head.RecordSize;
        section->received = 1;
        section->total = 1;
        if (entry.subh == 0xF3) ApplyGates();
        if (entry.subh == 0xF4) ApplySkills();
        if (entry.subh == 0xF7) ApplyMapMusic();
        ++loaded;
    }
    if (broken) {
        for (BYTE subh : kCachedSections) {
            char path[300]; CacheFile(path, sizeof(path), subh);
            remove(path);
        }
    }
    Log("ContentCatalog: F3/F6 %d secciones, %d desde la caché", count, loaded);
}

int CContentCatalog::GetGateLevel(int index, int fallback) const
{
    if (!s_HasGates || index < 0 || index >= MAX_CATALOG_GATE) return fallback;
    return s_GateLevel[index];
}

void CContentCatalog::ReceiveTexts(const BYTE* msg, int size)
{
    if (!ReadSection(s_PendingTexts, msg, size)) Log("ContentCatalog: F0 descartado (size=%d)", size);
}

namespace {
char* SkillName(char* table, int index) { return table + index * 0x28; }

// Vuelve a los nombres de item.bmd / skill.bmd y aplica los textos recibidos.
void ApplyTexts(ITEM_ATTRIBUTE* attr)
{
    if (!s_HasVanillaSkillNames) {
        for (int i = 0; i < MAX_SKILL_NAME; ++i)
            memcpy(s_VanillaSkillNames[i], SkillName(SkillAttribute.Raw, i), SKILL_NAME_SIZE);
        s_HasVanillaSkillNames = true;
    }
    for (int i = 0; i < MAX_SKILL_NAME; ++i) {
        memcpy(SkillName(SkillAttribute.Raw, i), s_VanillaSkillNames[i], SKILL_NAME_SIZE);
        memcpy(SkillName((char*)SkillShadowTable, i), s_VanillaSkillNames[i], SKILL_NAME_SIZE);
    }
    const ITEM_ATTRIBUTE* vanilla = (const ITEM_ATTRIBUTE*)s_VanillaAttributes;
    for (int i = 0; i < ITEM_MAX_VANILLA && s_VanillaAttributes != nullptr; ++i)
        memcpy(attr[i].Name, vanilla[i].Name, sizeof(attr[i].Name));
    memset(s_MonsterTexts, 0, sizeof(s_MonsterTexts));
    TipTextClear();

    const int textSize = s_PendingTexts.recordSize;
    if (!SectionComplete(s_PendingTexts) || textSize <= 0) return;
    int applied = 0;
    for (size_t off = 0; off + textSize <= s_PendingTexts.bytes; off += textSize) {
        Proto::CATALOG_TEXT row = {};
        memcpy(&row, s_PendingTexts.records + off, MU_MIN((int)sizeof(row), textSize));
        // Los campos de las tablas del binario son más cortos que el texto:
        // FromServer corta sin partir un grapheme cluster.
        switch (row.Table) {
        case Proto::CATALOG_TEXT_ITEM:
            if (row.Index >= ITEM_MAX_EX) continue;
            NetText::FromServer(attr[row.Index].Name, sizeof(attr[row.Index].Name), row.Text, sizeof(row.Text));
            break;
        case Proto::CATALOG_TEXT_MONSTER:
            if (row.Index >= 512) continue;
            NetText::FromServer(s_MonsterTexts[row.Index], sizeof(s_MonsterTexts[row.Index]), row.Text, sizeof(row.Text));
            break;
        case Proto::CATALOG_TEXT_SKILL:
            if (row.Index >= MAX_SKILL_NAME) continue;
            NetText::FromServer(SkillName(SkillAttribute.Raw, row.Index), SKILL_NAME_SIZE, row.Text, sizeof(row.Text));
            NetText::FromServer(SkillName((char*)SkillShadowTable, row.Index), SKILL_NAME_SIZE, row.Text, sizeof(row.Text));
            break;
        case Proto::CATALOG_TEXT_CLIENT:
            if (!gClientText.SetServerText(row.Index, row.Text)) continue;
            break;
        case Proto::CATALOG_TEXT_TOOLTIP: {
            // Reemplaza el texto de esa línea del tooltip (el color y el orden son los del JSON).
            if (row.Index >= ITEM_MAX_EX || row.Reserved >= TOOLTIP_TEXT_LINES) continue;
            char line[sizeof(Proto::CATALOG_TOOLTIP::Text)];
            NetText::FromServer(line, sizeof(line), row.Text, sizeof(row.Text));
            if (line[0] == 0) continue;
            TipTextSet(row.Index * TOOLTIP_TEXT_LINES + row.Reserved, line);
            break;
        }
        default:
            continue;
        }
        ++applied;
    }
    Log("ContentCatalog: %d textos traducidos", applied);
}
} // namespace

void CContentCatalog::ReceiveEnd(const BYTE* msg, int size)
{
    if (size < (int)sizeof(Proto::PMSG_CATALOG_END_SEND)) return;
    Proto::PMSG_CATALOG_END_SEND end;
    memcpy(&end, msg, sizeof(end));
    const int items = SectionComplete(s_PendingItems) ? (int)(s_PendingItems.bytes / s_PendingItems.recordSize) : -1;
    const int monsters = SectionComplete(s_PendingMonsters) ? (int)(s_PendingMonsters.bytes / s_PendingMonsters.recordSize) : -1;
    if (items != end.itemCount || monsters != end.monsterCount || !SectionComplete(s_PendingFog)) {
        Log("ContentCatalog: catálogo incompleto (items %d/%d, monstruos %d/%d); se sigue con item.bmd",
            items, end.itemCount, monsters, end.monsterCount);
        return;
    }
    Publish();
    SyncHashClear();
    Log("ContentCatalog: %d items, %d monstruos, hash %08X", items, monsters, end.hash);
}

void CContentCatalog::Clear()
{
    ITEM_ATTRIBUTE* attr = Attributes();
    if (attr && s_VanillaAttributes) {
        memcpy(attr, s_VanillaAttributes, s_VanillaAttributesSize);
        memset(attr + ITEM_MAX_VANILLA, 0, (ITEM_MAX_EX - ITEM_MAX_VANILLA) * sizeof(ITEM_ATTRIBUTE));
    }
    ResetItems();
    memset(s_Monsters, 0, sizeof(s_Monsters));
    memset(s_Fog, 0, sizeof(s_Fog));
    s_PendingItems = PendingSection();
    s_PendingMonsters = PendingSection();
    s_PendingFog = PendingSection();
    s_PendingEffects = PendingSection();
    s_EffectCount = 0;
    s_PendingPets = PendingSection();
    s_PetCount = 0;
    s_PendingTooltips = PendingSection();
    s_TooltipCount = 0;
    s_PendingTexts = PendingSection();
    SyncHashClear();
    s_PendingGates = PendingSection();
    if (s_HasGates && s_HasVanillaGates && GateAttribute)
        memcpy(GateAttribute, s_VanillaGates, sizeof(s_VanillaGates));
    s_HasGates = false;
    s_PendingSkills = PendingSection();
    if (s_HasSkills && s_HasVanillaSkillData) {
        for (int i = 0; i < MAX_CATALOG_SKILL; ++i)
            memcpy((BYTE*)SkillAttribute.Raw + i * SKILL_RECORD + SKILL_DATA, s_VanillaSkillData[i], sizeof(s_VanillaSkillData[i]));
    }
    s_HasSkills = false;
    s_PendingMapMusic = PendingSection();
    gMapManager.ClearServerMusic();
    gClientText.ClearServerTexts();
    TipTextClear();
    memset(s_MonsterTexts, 0, sizeof(s_MonsterTexts));
    if (s_HasVanillaSkillNames) {
        for (int i = 0; i < MAX_SKILL_NAME; ++i) {
            memcpy(SkillName(SkillAttribute.Raw, i), s_VanillaSkillNames[i], SKILL_NAME_SIZE);
            memcpy(SkillName((char*)SkillShadowTable, i), s_VanillaSkillNames[i], SKILL_NAME_SIZE);
        }
    }
    // Los modelos y texturas ya cargados se conservan: si el server vuelve a
    // mandar las mismas rutas se reusan sin volver a leer el disco.
    m_Loaded = false;
    m_HasFog = false;
}

void CContentCatalog::Publish()
{
    ITEM_ATTRIBUTE* attr = Attributes();
    if (!attr) return;
    if (!s_VanillaAttributes) {
        s_VanillaAttributesSize = ITEM_MAX_VANILLA * sizeof(ITEM_ATTRIBUTE);
        s_VanillaAttributes = (BYTE*)malloc(s_VanillaAttributesSize);
        if (s_VanillaAttributes) memcpy(s_VanillaAttributes, attr, s_VanillaAttributesSize);
    }
    ResetItems();
    InitDynamicModelArrays();
    for (int i = 0; i < kMaxDynamicModelSlots; ++i) {
        s_DynamicModelItem[i] = -1; s_TwoSidedMeshes[i] = 0;
    }

    const int itemSize = s_PendingItems.recordSize;
    for (size_t off = 0; off + itemSize <= s_PendingItems.bytes; off += itemSize)
        ApplyItem(s_PendingItems.records + off, itemSize);

    memset(s_Monsters, 0, sizeof(s_Monsters));
    const int monsterSize = s_PendingMonsters.recordSize;
    for (size_t off = 0; off + monsterSize <= s_PendingMonsters.bytes; off += monsterSize) {
        Proto::CATALOG_MONSTER row = {};
        memcpy(&row, s_PendingMonsters.records + off, MU_MIN((int)sizeof(row), monsterSize));
        if (row.Index >= MAX_CATALOG_MONSTER) continue;
        CatalogMonster& monster = s_Monsters[row.Index];
        monster.Present = true;
        monster.Kind = row.Kind;
        monster.Golden = row.Golden != 0;
        monster.Scale = row.Scale;
        monster.Model = -1;
        NetText::FromServer(monster.Name, sizeof(monster.Name), row.Name, sizeof(row.Name));
        if (row.Flags & Proto::CATALOG_MONSTER_HAS_MODEL) {
            row.ModelFolder[sizeof(row.ModelFolder) - 1] = 0;
            row.ModelName[sizeof(row.ModelName) - 1] = 0;
            monster.Model = LoadModel(row.ModelFolder, row.ModelName, -1);
            SetMonsterSpeeds(monster.Model, row.Kind == 0);
        }
    }

    memset(s_Fog, 0, sizeof(s_Fog));
    const int fogSize = s_PendingFog.recordSize;
    for (size_t off = 0; fogSize > 0 && off + fogSize <= s_PendingFog.bytes; off += fogSize) {
        Proto::CATALOG_MAP_FOG row = {};
        memcpy(&row, s_PendingFog.records + off, MU_MIN((int)sizeof(row), fogSize));
        if (row.Map >= MAX_CATALOG_MAP) continue;
        FogEntry& fog = s_Fog[row.Map];
        fog.Present = true;
        for (int c = 0; c < 3; ++c) {
            fog.Day[c] = row.DayRGB[c] / 255.0f;
            fog.Night[c] = row.NightRGB[c] / 255.0f;
        }
        // Sin distancias (server viejo), las fijas del DLL.
        const bool range = row.Start > 0 && row.End > row.Start;
        fog.Start = range ? row.Start : 2000.0f;
        fog.End = range ? row.End : 2700.0f;
    }
    m_HasFog = false;
    for (const FogEntry& fog : s_Fog) m_HasFog = m_HasFog || fog.Present;

    // Textos traducidos: sección opcional.
    ApplyTexts(attr);
    s_PendingTexts = PendingSection();

    // Tooltips: sección opcional.
    s_TooltipCount = 0;
    const int tooltipSize = s_PendingTooltips.recordSize;
    if (SectionComplete(s_PendingTooltips) && tooltipSize > 0) {
        for (size_t off = 0; off + tooltipSize <= s_PendingTooltips.bytes; off += tooltipSize) {
            Proto::CATALOG_TOOLTIP line = {};
            memcpy(&line, s_PendingTooltips.records + off, MU_MIN((int)sizeof(line), tooltipSize));
            // 0.97.40: el server manda el tooltip en UTF-8; sólo se sanea.
            char text[sizeof(line.Text)];
            NetText::FromServer(text, sizeof(text), line.Text, sizeof(line.Text));
            memcpy(line.Text, text, sizeof(line.Text));
            if (line.Item < ITEM_MAX_EX && line.Color <= 8) {
                TooltipEntry* entry = TooltipsAdd(line.Item);
                if (!entry || entry->count >= 16) continue;
                // La traducción de esta línea (por su número dentro del item), si el server la mandó.
                const char* translated = TipTextFind(line.Item * TOOLTIP_TEXT_LINES + entry->count);
                if (translated) {
                    memset(line.Text, 0, sizeof(line.Text));
                    memcpy(line.Text, translated, MU_MIN(strlen(translated), sizeof(line.Text) - 1));
                }
                entry->lines[entry->count++] = line;
            }
        }
    }

    // Pets: sección opcional, igual que los efectos.
    s_PetCount = 0;
    const int petSize = s_PendingPets.recordSize;
    if (SectionComplete(s_PendingPets) && petSize > 0) {
        for (size_t off = 0; off + petSize <= s_PendingPets.bytes; off += petSize) {
            Proto::CATALOG_PET pet = {};
            memcpy(&pet, s_PendingPets.records + off, MU_MIN((int)sizeof(pet), petSize));
            if (pet.Item < ITEM_MAX_EX && s_PetCount < kMaxCatalogEntries) {
                s_Pets[s_PetCount].item = pet.Item;
                s_Pets[s_PetCount++].pet = pet;
            }
        }
    }

    // Efectos: sección opcional (un server sin Data/Custom/Items no la manda
    // completa y el resto del catálogo vale igual).
    s_EffectCount = 0;
    const int effectSize = s_PendingEffects.recordSize;
    if (SectionComplete(s_PendingEffects) && effectSize > 0) {
        for (size_t off = 0; off + effectSize <= s_PendingEffects.bytes; off += effectSize) {
            ItemEffect effect = {};
            memcpy(&effect.Data, s_PendingEffects.records + off, MU_MIN((int)sizeof(effect.Data), effectSize));
            Proto::CATALOG_EFFECT& data = effect.Data;
            if (data.Item >= ITEM_MAX_EX || data.BoneCount == 0 || data.BoneCount > Proto::CATALOG_EFFECT_MAX_BONES) continue;
            data.Texture[sizeof(data.Texture) - 1] = 0;
            effect.Bitmap = (data.Texture[0] != 0) ? LoadTexture(data.Texture) : (data.Bitmap != 0xFFFF ? (int)data.Bitmap : -1);
            if (data.Type == Proto::CATALOG_EFFECT_SPRITE && effect.Bitmap < 0) continue;
            EffectEntry* e = EffectsAdd(data.Item);
            if (e && e->count < 8) e->list[e->count++] = effect;
        }
    }
    m_FogMap = -1;
    m_Loaded = true;
}

void CContentCatalog::ApplyItem(const BYTE* record, int recordSize)
{
    // Registros más largos: se ignora lo que no se conoce.  Más cortos: el
    // resto queda en 0 (formato tolerante, ver el diseño).
    Proto::CATALOG_ITEM row = {};
    memcpy(&row, record, MU_MIN((int)sizeof(row), recordSize));
    if (row.Index >= ITEM_MAX_EX) return;

    ITEM_ATTRIBUTE* attr = Attributes() + row.Index;
    // El nombre de un vanilla sale del item.bmd del idioma del cliente; el
    // del server se usa sólo para los items que el .bmd no tiene.
    if (row.Index >= ITEM_MAX_VANILLA || attr->Name[0] == 0) {
        memset(attr->Name, 0, sizeof(attr->Name));
        NetText::FromServer(attr->Name, sizeof(attr->Name), row.Name, sizeof(row.Name));
    }
    attr->TwoHand = row.TwoHand != 0;
    attr->Level = ClampByte(row.Level);
    attr->Width = row.Width;
    attr->Height = row.Height;
    attr->DamageMin = ClampByte(row.DamageMin);
    attr->DamageMax = ClampByte(row.DamageMax);
    attr->DefenseRate = ClampByte(row.DefenseSuccessRate);
    attr->Defense = ClampByte(row.Defense);
    attr->MagicDefense = ClampByte(row.MagicDefense);
    attr->AttackSpeed = ClampByte(row.AttackSpeed);
    attr->WalkSpeed = ClampByte(row.WalkSpeed);
    attr->Durability = row.Durability;
    attr->MagicDurability = row.MagicDurability;
    attr->MagicPower = ClampByte(row.MagicDamageRate);
    attr->RequireStrength = row.RequireStrength;
    attr->RequireAgility = row.RequireDexterity;
    attr->RequireEnergy = ClampByte(row.RequireEnergy);
    attr->RequireLevel = ClampByte(row.RequireLevel);
    attr->Value = ClampByte((int)row.Value);
    attr->Money = (int)row.BuyMoney;
    memcpy(attr->RequireClass, row.RequireClass, sizeof(attr->RequireClass));
    memcpy(attr->Resistance, row.Resistance, sizeof(attr->Resistance));

    ItemExtraData& extra = s_Items[row.Index];
    extra.Present = true;
    extra.Skill = row.Skill;
    extra.Behavior = (row.Behavior < ITEM_MAX_EX) ? row.Behavior : row.Index;
    extra.Slot = (row.Slot < 12) ? row.Slot : -1;
    if (row.Flags & Proto::CATALOG_ITEM_HAS_GLOW) {
        extra.HasGlow = true;
        extra.Glow[0] = ((row.GlowColor >> 16) & 0xFF) / 255.0f;
        extra.Glow[1] = ((row.GlowColor >> 8) & 0xFF) / 255.0f;
        extra.Glow[2] = (row.GlowColor & 0xFF) / 255.0f;
    }
    if (row.Flags & Proto::CATALOG_ITEM_HAS_POSE) {
        extra.HasPose = true;
        extra.Pose = { row.PositionX, row.PositionY, row.RotationX, row.RotationY, row.RotationZ, row.Scale };
    }
    if (row.CustomWing != 0) {
        extra.HasWing = true;
        extra.Wing = { (BYTE)(row.CustomWing - 1), row.WingDefenseConstA, row.WingIncDamageConstA,
                       row.WingIncDamageConstB, row.WingDecDamageConstA, row.WingDecDamageConstB };
    }
    if (row.Flags & Proto::CATALOG_ITEM_HAS_ENTITY) {
        row.EntityFolder[sizeof(row.EntityFolder) - 1] = 0;
        row.EntityName[sizeof(row.EntityName) - 1] = 0;
        extra.EntityModel = LoadModel(row.EntityFolder, row.EntityName, -1);
        if (extra.EntityModel >= MODEL_MAX_VANILLA && extra.EntityModel < kMaxDynamicModelSlots && s_DynamicModelItem[extra.EntityModel] < 0)
            s_DynamicModelItem[extra.EntityModel] = row.Index;
    }
    if (row.Flags & Proto::CATALOG_ITEM_HAS_MODEL) {
        row.ModelFolder[sizeof(row.ModelFolder) - 1] = 0;
        row.ModelName[sizeof(row.ModelName) - 1] = 0;
        // Un vanilla (o un índice libre por debajo de 512) usa su slot de
        // siempre, type + 400: así lo dibujan todos los caminos del binario.
        const int fixedSlot = (row.Index < ITEM_MAX_VANILLA) ? row.Index + ITEM_MODEL_BASE : -1;
        extra.Model = LoadModel(row.ModelFolder, row.ModelName, fixedSlot);
        if (extra.Model >= MODEL_MAX_VANILLA && extra.Model < kMaxDynamicModelSlots && s_DynamicModelItem[extra.Model] < 0)
            s_DynamicModelItem[extra.Model] = row.Index;
    }
}

// Carga un BMD del catálogo.  `fixedSlot` >= 0 lo pone en ese slot; si no, va
// a un slot dinámico (una sola vez por ruta).  Las texturas van a la región
// del catálogo (>= BITMAP_MAX_VANILLA), que los mapas no reciclan.
int CContentCatalog::LoadModel(const char* folder, const char* name, int fixedSlot)
{
    char sub[96];
    if (!ModelsBase || !NormalizeFolder(folder, sub, sizeof(sub)) || !ValidName(name)) {
        Log("ContentCatalog: ruta de modelo inválida '%s' '%s'", folder, name);
        return -1;
    }
    char key[300];
    snprintf(key, sizeof(key), "%s%s#%d", sub, name, fixedSlot);
    const int cached = StrIntFind(s_LoadedModels, s_LoadedModelCount, key);
    if (StrIntHas(s_LoadedModels, s_LoadedModelCount, key)) return cached;

    int slot = fixedSlot;
    if (slot < 0) {
        slot = MODEL_MAX_VANILLA + m_NextDynamicModel++;
    }

    ResourceTables::EnsureModels(size_t(slot)+1);
    char dir[128];
    Platform::TextFormatTruncated(dir, sizeof(dir), Platform::TruncateText, "Data\\%s", sub);
    AccessModel(slot, dir, name, -1);
    const BYTE* model = (const BYTE*)(uintptr_t)ModelsBase + slot * BMD_STRIDE;
    if (*(const short*)(model + 0x24) <= 0) {
        Log("ContentCatalog: no se pudo cargar %s%s.bmd", dir, name);
        StrIntSet(s_LoadedModels, s_LoadedModelCount, key, -1);
        return -1;
    }

    if (m_NextTexture == 0) m_NextTexture = BITMAP_MAX_VANILLA;
    const DWORD savedBegin = TextureBegin;
    const DWORD savedCurrent = TextureCurrent;
    TextureBegin = BITMAP_MAX_VANILLA;
    TextureCurrent = m_NextTexture;
    OpenTexture(slot, sub, 0x2600, '\x01');
    m_NextTexture = (int)TextureCurrent;
    TextureBegin = savedBegin;
    TextureCurrent = savedCurrent;

    if (const unsigned int twoSided = FindTwoSidedMeshes(model)) {
        s_TwoSidedMeshes[slot] = twoSided;
        Log("ContentCatalog: %s%s.bmd tiene caras invertidas, se dibuja de los dos lados (mallas 0x%x)", dir, name, twoSided);
    }
    StrIntSet(s_LoadedModels, s_LoadedModelCount, key, slot);
    return slot;
}

// Textura suelta de un efecto, en la región del catálogo.  Una vez por ruta.
int CContentCatalog::LoadTexture(const char* path)
{
    char sub[64];
    size_t n = 0;
    for (const char* p = path; *p && n + 1 < sizeof(sub); ++p) sub[n++] = (*p == '/') ? '\\' : *p;
    sub[n] = 0;
    if (n < 5 || sub[0] == '\\' || strstr(sub, "..") || strchr(sub, ':')) {
        Log("ContentCatalog: ruta de textura inválida '%s'", path);
        return -1;
    }
    const int cached = StrIntFind(s_LoadedTextures, s_LoadedTextureCount, sub);
    if (StrIntHas(s_LoadedTextures, s_LoadedTextureCount, sub)) return cached;

    if (m_NextTexture == 0) m_NextTexture = BITMAP_MAX_VANILLA;
    const int slot = m_NextTexture++;
    ResourceTables::EnsureTextures(size_t(slot)+1);
    const char* ext = strrchr(sub, '.');
    const bool tga = ext && (Platform::TextCompareIgnoreCase(ext, ".tga") == 0 ||
                             Platform::TextCompareIgnoreCase(ext, ".png") == 0);
    if (tga) OpenPNG(sub, slot, 0x2601, 0x2900, 0, '\x01');
    else     OpenPNG(sub, slot, 0x2601, 0x2900, 0, '\x01');
    StrIntSet(s_LoadedTextures, s_LoadedTextureCount, sub, slot);
    return slot;
}

void CContentCatalog::RunEquippedEffects(const void* c, int model, void* modelPtr) const
{
    if (s_EffectCount == 0 || !modelPtr) return;
    const int itemType = GetModelItemType(model);
    if (itemType < 0) return;
    const EffectEntry* e = EffectsFind(itemType);
    if (!e) return;

    for (int ei = 0; ei < e->count; ++ei) {
        const ItemEffect& effect = e->list[ei];
        const Proto::CATALOG_EFFECT& data = effect.Data;
        if (!(data.On & Proto::CATALOG_EFFECT_ON_EQUIPPED)) continue;
        const float pulse = (data.PulseSpeed != 0.0f) ? fabsf(sinf(WorldTime * data.PulseSpeed)) : 0.0f;
        const float scale = data.Scale + pulse * data.PulseScale;
        float light[3] = { data.Color[0] + pulse * data.PulseColor,
                           data.Color[1] + pulse * data.PulseColor,
                           data.Color[2] + pulse * data.PulseColor };
        float offset[3] = { data.Offset[0], data.Offset[1], data.Offset[2] };
        for (int b = 0; b < data.BoneCount; ++b) {
            if (data.Chance > 1 && rand() % data.Chance != 0) continue;
            float position[3];
            BMD_TransformPosition(modelPtr, (float*)(g_BoneScratch + data.Bones[b] * 0x30), offset, position, '\x01');
            if (data.Type == Proto::CATALOG_EFFECT_SPRITE) {
                Equipment_AddSprite((unsigned short)effect.Bitmap, position, scale, light, (intptr_t)c, 0.0f, 0);
            } else if (data.Type == Proto::CATALOG_EFFECT_PARTICLE) {
                Particle_Spawn(data.Particle, position, (float*)((BYTE*)c + 28), light, data.SubType, scale, 0);
            }
        }
    }
}

int CContentCatalog::GetItemSkill(int type) const
{
    if (type < 0 || type >= ITEM_MAX_EX || !s_Items[type].Present) return -1;
    return s_Items[type].Skill;
}

int CContentCatalog::GetItemBehavior(int type) const
{
    if (type < 0 || type >= ITEM_MAX_EX || !s_Items[type].Present) return type;
    return s_Items[type].Behavior;
}

int CContentCatalog::GetItemModel(int type) const
{
    if (type < 0 || type >= ITEM_MAX_EX) return type + ITEM_MODEL_BASE;
    const ItemExtraData& extra = s_Items[type];
    if (extra.Model >= 0) return extra.Model;
    if (type < ITEM_MAX_VANILLA) return type + ITEM_MODEL_BASE;
    // Agregado sin modelo propio: el de su comportamiento, o el primero de
    // su sección.
    const int behavior = extra.Present ? extra.Behavior : type;
    if (behavior != type && behavior >= 0 && behavior < ITEM_MAX_EX) return GetItemModel(behavior);
    return GetItemSection(type) * ITEM_MAX_TYPE_VANILLA + ITEM_MODEL_BASE;
}

bool CContentCatalog::IsTwoSidedMesh(int model, int mesh) const
{
    if (mesh < 0 || mesh >= 32) return false;
    return model >= 0 && model < kMaxDynamicModelSlots && (s_TwoSidedMeshes[model] & (1u << mesh)) != 0;
}

int CContentCatalog::GetModelItemType(int model) const
{
    if (model >= ITEM_MODEL_BASE && model < ITEM_MODEL_BASE + ITEM_MAX_VANILLA) return model - ITEM_MODEL_BASE;
    return (model >= 0 && model < kMaxDynamicModelSlots) ? s_DynamicModelItem[model] : -1;
}

bool CContentCatalog::GetItemGlow(int type, float rgb[3]) const
{
    if (type < 0 || type >= ITEM_MAX_EX || !s_Items[type].HasGlow) return false;
    memcpy(rgb, s_Items[type].Glow, sizeof(float) * 3);
    return true;
}

const CatalogItemPose* CContentCatalog::GetItemPose(int type) const
{
    if (type < 0 || type >= ITEM_MAX_EX || !s_Items[type].HasPose) return nullptr;
    return &s_Items[type].Pose;
}

char* CContentCatalog::GetMonsterText(int index) const
{
    if (index < 0 || index >= 512 || s_MonsterTexts[index][0] == 0) return nullptr;
    return s_MonsterTexts[index];
}

const CatalogMonster* CContentCatalog::GetMonster(int index) const
{
    if (index < 0 || index >= MAX_CATALOG_MONSTER || !s_Monsters[index].Present) return nullptr;
    return &s_Monsters[index];
}

bool CContentCatalog::GetMapFog(int map, float day[3], float night[3]) const
{
    if (map < 0 || map >= MAX_CATALOG_MAP || !s_Fog[map].Present) return false;
    memcpy(day, s_Fog[map].Day, sizeof(float) * 3);
    memcpy(night, s_Fog[map].Night, sizeof(float) * 3);
    return true;
}

void CContentCatalog::GetFogRange(int map, float& start, float& end) const
{
    start = 2000.0f; end = 2700.0f;   // MapFog.h del DLL
    if (map < 0 || map >= MAX_CATALOG_MAP || !s_Fog[map].Present) return;
    start = s_Fog[map].Start; end = s_Fog[map].End;
}

void CContentCatalog::GetFogColor(int map, float rgba[4])
{
    const DWORD now = Platform::GetTimer().Ticks();
    if (map != m_FogMap || now - m_FogTick >= 10000) {
        m_FogMap = map;
        m_FogTick = now;
        float day[3] = { 127 / 255.0f, 178 / 255.0f, 1.0f };   // MapFog.h del DLL
        float night[3] = { 51 / 255.0f, 51 / 255.0f, 51 / 255.0f };
        GetMapFog(map, day, night);
        const auto time = Platform::GetTimer().LocalTime();
        const float minute = time.wMinute / 60.0f;
        float t = 0.0f;
        if (time.wHour == 7) t = minute;
        else if (time.wHour > 7 && time.wHour < 20) t = 1.0f;
        else if (time.wHour == 20) t = 1.0f - minute;
        for (int i = 0; i < 3; ++i) m_FogColor[i] = (1.0f - t) * night[i] + t * day[i];
        m_FogColor[3] = 1.0f;
    }
    memcpy(rgba, m_FogColor, sizeof(m_FogColor));
}

const CatalogWing* CContentCatalog::GetItemWing(int type) const
{
    if (type < 0 || type >= ITEM_MAX_EX || !s_Items[type].HasWing) return nullptr;
    return &s_Items[type].Wing;
}

int CContentCatalog::GetWingItem(int index) const
{
    for (int type = 0; type < ITEM_MAX_EX; ++type)
        if (s_Items[type].HasWing && s_Items[type].Wing.Index == index) return type;
    return -1;
}

bool CContentCatalog::HasOwnModel(int type) const
{
    return type >= 0 && type < ITEM_MAX_EX && s_Items[type].Model >= 0;
}

void CContentCatalog::SetEntityPart(const void* c, int part, int itemType)
{
    InitEntityParts();
    const int idx = EntityIndex(c);
    if (idx < 0 || part < 0 || part >= ENTITY_PARTS) return;
    EntityPart& entry = s_EntityParts[idx][part];
    entry = { -1, -1 };
    if (itemType < 0 || itemType >= ITEM_MAX_EX) return;
    const ItemExtraData& extra = s_Items[itemType];
    const int own = (extra.EntityModel >= 0) ? extra.EntityModel : extra.Model;
    if (own < 0) return;
    // El helper guarda el pet vanilla (816..819); el resto, el modelo lógico.
    const int logic = (part == 8) ? ItemModel(GetItemBehavior(itemType)) : ItemEntityModel(itemType);
    if (logic == own) return;
    entry = { (short)logic, (short)own };
}

void CContentCatalog::ClearEntityParts(const void* c)
{
    InitEntityParts();
    const int idx = EntityIndex(c);
    if (idx < 0) return;
    for (EntityPart& part : s_EntityParts[idx]) part = { -1, -1 };
}

int CContentCatalog::EntityDrawModel(const void* c, int model) const
{
    if (!s_EntityPartsInit || model < 0) return model;
    const int idx = EntityIndex(c);
    if (idx < 0) return model;
    for (const EntityPart& part : s_EntityParts[idx])
        if (part.Logic == model && part.Own >= 0) return part.Own;
    return model;
}

int CContentCatalog::EntityHelperModel(const void* c) const
{
    if (!s_EntityPartsInit) return -1;
    const int idx = EntityIndex(c);
    return (idx < 0) ? -1 : s_EntityParts[idx][8].Own;
}

int CContentCatalog::LogicModel(int model) const
{
    if (model < MODEL_MAX_VANILLA) return model;
    const int itemType = GetModelItemType(model);
    if (itemType < 0) return model;
    const int behavior = GetItemBehavior(itemType);
    return (behavior >= 0 && behavior < ITEM_MAX_VANILLA) ? ItemModel(behavior) : model;
}

int CContentCatalog::GetItemSlot(int type) const
{
    if (type < 0 || type >= ITEM_MAX_EX || !s_Items[type].Present) return -1;
    return s_Items[type].Slot;
}

const Proto::CATALOG_PET* CContentCatalog::GetPet(int itemType) const
{
    return PetsFind(itemType);
}

const Proto::CATALOG_PET* CContentCatalog::GetPetByModel(int model) const
{
    if (s_PetCount == 0) return nullptr;
    const int itemType = GetModelItemType(model);
    return (itemType < 0) ? nullptr : GetPet(itemType);
}

int CContentCatalog::GetTooltipCount(int itemType) const
{
    const TooltipEntry* e = TooltipsFind(itemType);
    return e ? e->count : 0;
}

const Proto::CATALOG_TOOLTIP* CContentCatalog::GetTooltipLine(int itemType, int index) const
{
    const TooltipEntry* e = TooltipsFind(itemType);
    if (!e || index < 0 || index >= e->count) return nullptr;
    return &e->lines[index];
}
