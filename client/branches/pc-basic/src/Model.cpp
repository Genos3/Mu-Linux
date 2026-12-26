// Model.cpp — merged from Model_CustomAnim.cpp, Model_Effects.cpp, Model_Gates.cpp, Model_Items.cpp, Model_Misc.cpp, Model_Monsters.cpp, Model_Players.cpp, Model_SkillEffects.cpp.

#include "stdafx.h"
#include "ModelTypes.h"
#include "BMDFileTypes.h"
#include "Model_CustomAnim.h"
#include "Texture.h"
#include "globals.h"
#include "functions.h"
#include <cstdio>
#include <cstring>
#include "ResourceTables.h"
#include "Skinning.h"
#include "RenderDerivedState.h"
#include "ItemDefines.h"

// Model_CustomAnim.cpp — emotes propios (Data/Player/CustomAnim.bmd) para el jugador.
//
// Formato del archivo: tools/gen_customanim.py y tools/fortnite/build_customanim.py
// (BMD v10, 0 mallas, mismos huesos que player.bmd, N animaciones). Los huesos se
// validan por nombre y padre; si no coinciden el archivo se ignora entero.
//
// DESVIACION: la accion actual de una entidad es un byte (0x105), asi que el modelo
// no puede tener mas de 255 acciones. Para no limitar la cantidad de emotes, estos
// NO se agregan uno por uno a la tabla del modelo: se agregan solo kChannels
// "canales" al final, y cada vez que un jugador arranca un emote se enlaza uno de
// esos canales a sus datos (punteros). Un canal se reutiliza solo cuando ninguna
// entidad lo esta reproduciendo. La cantidad de emotes distintos que se pueden
// definir es ilimitada; solo hay un tope de kChannels reproduciendose a la vez.

extern "C" void DbgLogPublic(const char* msg);

namespace pc_m0_1 {
constexpr int   kChannels = 32;
constexpr int   kMaxEmotes = 256;
constexpr int   kMaxBones = 256;
constexpr float kDefaultPlaySpeed = 0.32f;

struct Emote {
    char name[64];
    char sound[256];                        // candidatos separados por '|'
    bool        loop;
    int         loopOverride;               // -1 = el del sidecar; 0/1 = forzado en esta sesion
    float       speed;
    int         frames;
    ModelAnimationKeys* keys;               // uno por hueso (vacio en los dummy)
};

static Emote s_emotes[kMaxEmotes];
static int s_emoteCount = 0;
int  s_first = -1;                  // primer canal (indice de accion del modelo)
int  s_channelEmote[kChannels];     // emote enlazado a cada canal (-1 = ninguno)
unsigned s_channelStamp[kChannels]; // ultimo uso, para elegir a quien desalojar
unsigned s_clock = 0;

BMD* PlayerModel()
{
    return AsModel(reinterpret_cast<BYTE*>(ModelsBase) + BMD_STRIDE * 390);
}

void Bind(int channel, int emote)
{
    BMD* model = PlayerModel();
    const Emote& e = s_emotes[emote];
    auto* actions = reinterpret_cast<ModelAnimationAction*>(model->Actions);
    ModelAnimationAction& a = actions[s_first + channel];
    memset(&a, 0, sizeof(a));
    a.FrameCount = (short)e.frames;
    a.LockPositions = 0;
    memcpy(&a.Unknown0[4], &e.speed, sizeof(e.speed));
    auto* bones = reinterpret_cast<ModelAnimationBone*>(model->Bones);
    for (int b = 0; b < model->NumBones; ++b)
        if (!bones[b].Dummy) bones[b].Keys[s_first + channel] = e.keys[b];
    s_channelEmote[channel] = emote;
}

bool ChannelInUse(int channel)
{
    const int action = s_first + channel;
    BYTE* base = (BYTE*)(uintptr_t)CharactersClient;
    if (!base) return false;
    for (int s = 0; s < 400; ++s) {
        BYTE* sp = base + s * CHARACTER_STRIDE;
        if (!sp[0]) continue;
        if (AsObject(sp)->CurrentAction == action || AsObject(sp)->PriorAction == action) return true;
    }
    return false;
}
}
using namespace pc_m0_1;

int CustomAnim_FirstAction() { return s_first; }
int CustomAnim_Count()       { return s_emoteCount; }
const char* CustomAnim_Name(int n) { return (n >= 0 && n < s_emoteCount) ? s_emotes[n].name : ""; }

int CustomAnim_Acquire(int emote)
{
    if (s_first < 0 || emote < 0 || emote >= s_emoteCount) return -1;
    ++s_clock;
    int victim = -1;
    for (int c = 0; c < kChannels; ++c)
        if (s_channelEmote[c] == emote) { s_channelStamp[c] = s_clock; return s_first + c; }
    // Primero un canal sin usar; si no hay, el que hace mas tiempo que no se pide.
    for (int c = 0; c < kChannels && victim < 0; ++c)
        if (s_channelEmote[c] < 0 || !ChannelInUse(c)) victim = c;
    if (victim < 0) {
        victim = 0;
        for (int c = 1; c < kChannels; ++c)
            if (s_channelStamp[c] < s_channelStamp[victim]) victim = c;
    }
    Bind(victim, emote);
    s_channelStamp[victim] = s_clock;
    return s_first + victim;
}

int CustomAnim_EmoteOfAction(int action)
{
    const int c = action - s_first;
    return (s_first >= 0 && c >= 0 && c < kChannels) ? s_channelEmote[c] : -1;
}
const char* CustomAnim_Sound(int emote) { return (emote >= 0 && emote < s_emoteCount) ? s_emotes[emote].sound : ""; }
float CustomAnim_Duration(int emote)
{
    if (emote < 0 || emote >= s_emoteCount) return 0.0f;
    const Emote& e = s_emotes[emote];
    return e.speed > 0.0f ? (e.frames - 1) / (e.speed * 25.0f) : 0.0f;
}
bool CustomAnim_IsLoop(int emote)
{
    if (emote < 0 || emote >= s_emoteCount) return false;
    const Emote& e = s_emotes[emote];
    return e.loopOverride >= 0 ? e.loopOverride != 0 : e.loop;
}
void CustomAnim_SetLoopOverride(int emote, int value)
{
    if (emote >= 0 && emote < s_emoteCount) s_emotes[emote].loopOverride = value;
}

bool CustomAnim_EndsOnFinish(int action)
{
    const int c = action - s_first;
    if (s_first < 0 || c < 0 || c >= kChannels) return false;
    const int e = s_channelEmote[c];
    return e >= 0 && !CustomAnim_IsLoop(e);
}

int CustomAnim_AppendToPlayer()
{
    if (s_emoteCount > 0) return s_emoteCount;  // ya cargados
    BMD* model = PlayerModel();
    if (!model || !model->Actions || !model->Bones || model->NumBones <= 0) {
        DbgLogPublic("CustomAnim: el modelo del jugador no esta cargado");
        return 0;
    }

    char hdPath[300];
    FILE* f = crt_fopen("Data\\Player\\CustomAnim.bmd", "rb");
    if (!f) { DbgLogPublic("CustomAnim: no se pudo abrir Data/Player/CustomAnim.bmd"); return 0; }
    fseek(f, 0, SEEK_END); const long size = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char* buf = (unsigned char*)operator_new(size > 0 ? size : 0);
    if (!buf || size < (long)sizeof(BmdFile::Header) ||
        fread(buf, 1, (size_t)size, f) != (size_t)size) { operator_delete(buf); fclose(f); return 0; }
    fclose(f);

    BmdFile::Header h;
    memcpy(&h, buf, sizeof(h));
    if (memcmp(h.Signature, "BMD", 3) != 0 || h.Version != 0x0A ||
        h.MeshCount != 0 || h.BoneCount != model->NumBones || h.ActionCount <= 0) {
        DbgLogPublic("CustomAnim: cabecera incompatible, se ignora");
        operator_delete(buf); return 0;
    }
    const int oldN = model->NumActions, addN = h.ActionCount, newN = oldN + kChannels;
    if (newN > 255 || addN > kMaxEmotes || model->NumBones > kMaxBones) { DbgLogPublic("CustomAnim: fuera de rango, se ignora"); operator_delete(buf); return 0; }

    // Cabeceras de cada animacion (sin LockPositions: los emotes no lo usan).
    size_t cur = sizeof(h);
    static Emote emotes[kMaxEmotes];
    memset(emotes, 0, sizeof(emotes));
    for (int a = 0; a < addN; ++a) {
        if (cur + sizeof(BmdFile::ActionHeader) > (size_t)size) { operator_delete(buf); return 0; }
        BmdFile::ActionHeader ah; memcpy(&ah, &buf[cur], sizeof(ah)); cur += sizeof(ah);
        if (ah.FrameCount <= 0 || ah.FrameCount > 1000 || ah.LockPositions) { operator_delete(buf); return 0; }
        emotes[a].frames = ah.FrameCount;
        emotes[a].speed = kDefaultPlaySpeed;
        emotes[a].loopOverride = -1;
        emotes[a].keys = (ModelAnimationKeys*)operator_new((size_t)model->NumBones * sizeof(ModelAnimationKeys));
        memset(emotes[a].keys, 0, (size_t)model->NumBones * sizeof(ModelAnimationKeys));
    }

    // Claves por hueso, en el orden del archivo.
    auto* bones = reinterpret_cast<ModelAnimationBone*>(model->Bones);
    for (int b = 0; b < model->NumBones; ++b) {
        if (cur >= (size_t)size) { operator_delete(buf); return 0; }
        const unsigned char dummy = buf[cur++];
        if (dummy != bones[b].Dummy) { DbgLogPublic("CustomAnim: huesos dummy distintos"); return 0; }
        if (dummy) continue;
        BmdFile::BoneHeader bh;
        if (cur + sizeof(bh) > (size_t)size) { operator_delete(buf); return 0; }
        memcpy(&bh, &buf[cur], sizeof(bh)); cur += sizeof(bh);
        if (strncmp(bh.Name, bones[b].Name, sizeof(bh.Name)) != 0 || bh.Parent != bones[b].Parent) {
            DbgLogPublic("CustomAnim: huesos distintos a player.bmd, se ignora"); return 0;
        }
        for (int a = 0; a < addN; ++a) {
            const int frames = emotes[a].frames;
            const size_t bytes = (size_t)frames * BmdFile::VectorBytes;
            if (cur + 2 * bytes > (size_t)size) { operator_delete(buf); return 0; }
            ModelAnimationKeys& e = emotes[a].keys[b];
            e.Positions   = static_cast<float*>(operator_new(bytes));
            e.EulerAngles = static_cast<float*>(operator_new(bytes));
            e.Quaternions = static_cast<float*>(operator_new((size_t)frames * 4 * sizeof(float)));
            memcpy(e.Positions,   &buf[cur], bytes); cur += bytes;
            memcpy(e.EulerAngles, &buf[cur], bytes); cur += bytes;
            for (int fr = 0; fr < frames; ++fr)
                EulerToQuat(e.EulerAngles + fr * 3, e.Quaternions + fr * 4, 0, 0);
        }
    }

    // Sidecar CustomAnim.txt: "nombre loop velocidad" por animacion.
    {
        char hdTxt[300];
        FILE* tf = crt_fopen("Data\\Player\\CustomAnim.txt", "rb");
        if (tf) {
            char line[512]; int a = 0;
            while (a < addN && fgets(line, sizeof(line), tf)) {
                char name[64], snd[256]; int loop = 0; float spd = kDefaultPlaySpeed;
                int fields = sscanf(line, "%63s %d %f %255s", name, &loop, &spd, snd);
                if (fields < 3) continue;
                snprintf(emotes[a].name, sizeof(emotes[a].name), "%s", name);
                emotes[a].sound[0] = 0;
                if (fields >= 4 && strcmp(snd, "-") != 0)
                    snprintf(emotes[a].sound, sizeof(emotes[a].sound), "%s", snd);
                emotes[a].loop = loop != 0;
                if (spd > 0.0f && spd < 10.0f) emotes[a].speed = spd;
                ++a;
            }
            fclose(tf);
        }
    }

    // Se agregan solo los canales: tabla de acciones y de claves ampliadas.
    auto* newActions = static_cast<BYTE*>(operator_new(newN * sizeof(ModelAnimationAction)));
    memset(newActions, 0, newN * sizeof(ModelAnimationAction));
    memcpy(newActions, model->Actions, oldN * sizeof(ModelAnimationAction));
    for (int b = 0; b < model->NumBones; ++b) {
        if (bones[b].Dummy) continue;
        auto* keys = static_cast<ModelAnimationKeys*>(operator_new(newN * sizeof(ModelAnimationKeys)));
        memset(keys, 0, newN * sizeof(ModelAnimationKeys));
        memcpy(keys, bones[b].Keys, oldN * sizeof(ModelAnimationKeys));
        bones[b].Keys = keys;
    }
    model->Actions = newActions;
    model->NumActions = (short)newN;

    memcpy(s_emotes, emotes, sizeof(emotes));
    s_emoteCount = addN;
    operator_delete(buf);
    s_first = oldN;
    for (int c = 0; c < kChannels; ++c) { s_channelEmote[c] = -1; s_channelStamp[c] = 0; }
    for (int c = 0; c < kChannels; ++c) Bind(c, 0);   // datos validos desde el arranque
    for (int c = 0; c < kChannels; ++c) s_channelEmote[c] = -1;

    char line[120];
    snprintf(line, sizeof(line), "CustomAnim: %d emotes, %d canales (acciones %d..%d)",
             addN, kChannels, oldN, newN - 1);
    DbgLogPublic(line);
    return addN;
}

// IDA: OpenItemTextures @ 0x00508d10 — Model_AssignItemTexturePrefixes
// Binds texture paths to item/skill model slots using OpenTexture
// (Model_LoadTextures).  Covers all equipment slots (0x1a1-0x3bd range)
// and skill slots (0x333).  Slot 500 is initialised as the texture-slot base.
// Note: the function name is misleading — it assigns texture prefix paths
// to already-loaded mesh slots, not particle/effect geometry.

// IDA: OpenItemTextures
void __cdecl Model_AssignItemTexturePrefixes(void)
{
    // Initialise texture base slot 500
    SetMaxTextures(500);

    // Equipment slots mapped to "Item\\" texture prefix (various class/tier ranges)
    // Slots 0x340-0x342 and 0x3be (indices 0-3)
    for (int i = 0; i < 4; i++) {
        int slot = (i < 3) ? (i + 0x340) : (i + 0x3bb);
        OpenTexture(slot, "Item\\", 0x2600, '\x01');
    }

    // Slots 0x313-0x316 (item 0x313+i)
    for (int i = 0; i < 4; i++)
        OpenTexture(i + 0x313, "Item\\", 0x2600, '\x01');

    // Slots 0x334-0x335
    for (int i = 0; i < 2; i++)
        OpenTexture(i + 0x334, "Item\\", 0x2600, '\x01');

    OpenTexture(0x366, "Item\\", 0x2600, '\x01');

    // Slots 0x33e-0x33f
    for (int i = 0; i < 2; i++)
        OpenTexture(i + 0x33e, "Item\\", 0x2600, '\x01');

    g_tex_ext_mode = 1;

    // Individual item texture slot bindings
    OpenTexture(0x1a1, "Item\\", 0x2600, '\x01');
    OpenTexture(0x1a2, "Item\\", 0x2600, '\x01');
    OpenTexture(0x239, "Item\\", 0x2600, '\x01');
    OpenTexture(0x221, "Item\\", 0x2600, '\x01');
    OpenTexture(0x333, "Skill\\", 0x2600, '\x01');  // Skill helper texture

    // 0x367-0x36a (quest items)
    for (int i = 0; i < 4; i++)
        OpenTexture(i + 0x367, "Item\\", 0x2600, '\x01');

    OpenTexture(0x1a3, "Item\\", 0x2600, '\x01');
    OpenTexture(0x23a, "Item\\", 0x2600, '\x01');
    OpenTexture(0x222, "Item\\", 0x2600, '\x01');

    g_tex_ext_mode = 1;

    // More individual bindings
    OpenTexture(0x1af, "Item\\", 0x2600, '\x01');
    OpenTexture(0x25f, "Item\\", 0x2600, '\x01');
    OpenTexture(0x260, "Item\\", 0x2600, '\x01');
    OpenTexture(0x1fa, "Item\\", 0x2600, '\x01');
    OpenTexture(0x1d7, "Item\\", 0x2600, '\x01');

    // Large block: 0x190-0x310 range (17 types x 11 offsets).
    // The original client includes the final index (0x1c0), which binds
    // model 0x320 (Gem10 / Orb of Fire Slash) among the affected models.
    for (int i = 0x1b0; i - 0x1b0 < 0x11; i++) {
        OpenTexture(i - 0x20, "Item\\", 0x2600, '\x01');
        OpenTexture(i,        "Item\\", 0x2600, '\x01');
        OpenTexture(i + 0x20, "Item\\", 0x2600, '\x01');
        OpenTexture(i + 0x40, "Item\\", 0x2600, '\x01');
        OpenTexture(i + 0x80, "Item\\", 0x2600, '\x01');
        OpenTexture(i + 0xa0, "Item\\", 0x2600, '\x01');
        OpenTexture(i + 0x60, "Item\\", 0x2600, '\x01');
        OpenTexture(i + 0x180,"Item\\", 0x2600, '\x01');
        OpenTexture(i + 0x160,"Item\\", 0x2600, '\x01');
        OpenTexture(i + 0x1a0,"Item\\", 0x2600, '\x01');
        OpenTexture(i + 0x1c0,"Item\\", 0x2600, '\x01');
    }

    // 0x321-0x323
    for (int i = 0x11; i < 0x14; i++)
        OpenTexture(i + 0x310, "Item\\", 0x2600, '\x01');

    OpenTexture(0xd8, "Item\\Bow\\", 0x2600, '\x01');

    // 0x3b7-0x3bd
    OpenTexture(0x3b7, "Item\\", 0x2600, '\x01');
    OpenTexture(0x3b8, "Item\\", 0x2600, '\x01');
    OpenTexture(0x3b9, "Item\\", 0x2600, '\x01');
    OpenTexture(0x3ba, "Item\\", 0x2600, '\x01');
    OpenTexture(0x3bb, "Item\\", 0x2600, '\x01');
    OpenTexture(0x3bc, "Item\\", 0x2600, '\x01');
    OpenTexture(0x3bd, "Item\\", 0x2600, '\x01');

    // 0x361-0x363
    for (int i = 0; i < 3; i++)
        OpenTexture(i + 0x361, "Item\\", 0x2600, '\x01');

    // 0x364-0x365
    for (int i = 0; i < 2; i++)
        OpenTexture(i + 0x364, "Item\\", 0x2600, '\x01');

    // 0x3b3-0x3b4
    for (int i = 0; i < 2; i++)
        OpenTexture(i + 0x3b3, "Item\\", 0x2600, '\x01');
}

// IDA: OpenSounds @ 0x0050F030 — Sound_LoadGameSamples
//
// Precarga los sonidos globales del juego (ids 0..109) via LoadWaveFile
// (LoadWaveFile).  El nombre del archivo viene del port anterior; a pesar de
// llamarse "Gates", esta funcion carga audio, no geometria de puertas.
//
// Firma: LoadWaveFile(id, path, nChannels, b3D)
//
// DESVIACION DELIBERADA — nombres de archivo.
// En el binario la mayoria de estos paths estan en coreano (cp949):
// "Data\\Sound\\p걷기(땅).wav", "Data\\Sound\\e타격1.wav", etc.  Nuestro pack de
// assets viene renombrado al ingles (pWalk(Soil).wav, eBlow1.wav, ...), igual
// que los .mp3 — asi que se apunta a los archivos reales.  El comentario al
// final de cada linea conserva el nombre coreano original del binario para
// poder re-cruzarlo.
//
// El mapeo se reconstruyo parseando OpenSounds directamente del `.text` del
// binario original (MD5 eb95ac0785e40a7ad60c9ddb5d8bef34).
//
// NOTA: el orden 82..85 -> sKnightSkill1..4 es la correspondencia secuencial
// entre los 4 ataques de guerrero del binario (내려찍기 / 찌르기 / 올려치기 /
// 돌려치기) y los 4 archivos renombrados.  Lo respalda que el Power Slash
// (case 0x38 de Skills_PacketHandler) usa el id 85 = 돌려치기 = golpe giratorio.

// IDA: OpenSounds
void __cdecl Sound_LoadGameSamples(void)
{
    LoadWaveFile(0,    "Data\\Sound\\aWind.wav", 1, '\0');   // a바람.wav
    LoadWaveFile(1,    "Data\\Sound\\aRain.wav", 1, '\0');   // a비.wav
    LoadWaveFile(3,    "Data\\Sound\\aDungeon.wav", 1, '\0');   // a던젼.wav
    LoadWaveFile(2,    "Data\\Sound\\aForest.wav", 1, '\0');   // a숲.wav
    LoadWaveFile(5,    "Data\\Sound\\aTower.wav", 1, '\0');   // a탑.wav
    LoadWaveFile(6,    "Data\\Sound\\aWater.wav", 1, '\0');   // a물.wav
    LoadWaveFile(7,    "Data\\Sound\\desert.wav", 1, '\0');   // desert.wav
    LoadWaveFile(8,    "Data\\Sound\\pWalk(Soil).wav", 2, '\0');   // p걷기(땅).wav
    LoadWaveFile(9,    "Data\\Sound\\pWalk(Grass).wav", 2, '\0');   // p걷기(풀).wav
    LoadWaveFile(0xa,  "Data\\Sound\\pWalk(Snow).wav", 2, '\0');   // p걷기(눈).wav
    LoadWaveFile(0xb,  "Data\\Sound\\pSwim.wav", 2, '\0');   // p수영.wav
    LoadWaveFile(0xc,  "Data\\Sound\\aBird1.WAV", 1, '\x01');   // a새1.wav
    LoadWaveFile(0xd,  "Data\\Sound\\aBird2.WAV", 1, '\x01');   // a새2.wav
    LoadWaveFile(0xe,  "Data\\Sound\\aBat.wav", 1, '\x01');   // a박쥐.wav
    LoadWaveFile(0xf,  "Data\\Sound\\aMouse.WAV", 1, '\x01');   // a쥐.wav
    LoadWaveFile(0x10, "Data\\Sound\\aGrate.wav", 1, '\x01');   // a쇠창살.wav
    LoadWaveFile(0x11, "Data\\Sound\\aDoor.wav", 1, '\0');   // a문.wav
    LoadWaveFile(0x12, "Data\\Sound\\aCastleDoor.wav", 1, '\0');   // a성문.wav
    LoadWaveFile(0x14, "Data\\Sound\\aHeaven.wav", 1, '\0');   // aHeaven.wav
    LoadWaveFile(0x15, "Data\\Sound\\aThunder01.wav", 1, '\0');   // aThunder01.wav
    LoadWaveFile(0x16, "Data\\Sound\\aThunder02.wav", 1, '\0');   // aThunder02.wav
    LoadWaveFile(0x17, "Data\\Sound\\aThunder03.wav", 1, '\0');   // aThunder03.wav
    LoadWaveFile(0x32, "Data\\Sound\\eShortBlow1.wav", 2, '\0');   // e짧은타격1.wav
    LoadWaveFile(0x33, "Data\\Sound\\eShortBlow2.wav", 2, '\0');   // e짧은타격2.wav
    LoadWaveFile(0x34, "Data\\Sound\\eShortBlow3.wav", 2, '\0');   // e짧은타격3.wav
    LoadWaveFile(0x35, "Data\\Sound\\eBlow1.wav", 2, '\0');   // e타격1.wav
    LoadWaveFile(0x36, "Data\\Sound\\eBlow2.wav", 2, '\0');   // e타격2.wav
    LoadWaveFile(0x37, "Data\\Sound\\eBlow3.wav", 2, '\0');   // e타격3.wav
    LoadWaveFile(0x38, "Data\\Sound\\eBlow4.wav", 2, '\0');   // e타격4.wav
    LoadWaveFile(0x28, "Data\\Sound\\eSwingWeapon1.wav", 2, '\0');   // e무기휘두르기1.wav
    LoadWaveFile(0x29, "Data\\Sound\\eSwingWeapon2.wav", 2, '\0');   // e무기휘두르기2.wav
    LoadWaveFile(0x2a, "Data\\Sound\\eSwingLightSword.wav", 2, '\0');   // e광선검휘두르기.wav
    LoadWaveFile(0x41, "Data\\Sound\\eBow.wav", 2, '\0');   // e활.wav
    LoadWaveFile(0x42, "Data\\Sound\\eCrossbow.wav", 2, '\0');   // e석궁.wav
    LoadWaveFile(0x43, "Data\\Sound\\eMix.wav", 2, '\0');   // e믹스.wav
    LoadWaveFile(0x20, "Data\\Sound\\pDrink.wav", 1, '\0');   // p마시기.wav
    LoadWaveFile(0x21, "Data\\Sound\\pEatApple.wav", 1, '\0');   // p사과먹기.wav
    LoadWaveFile(0x22, "Data\\Sound\\pHeartBeat.wav", 1, '\0');   // p심장소리.wav
    LoadWaveFile(0x23, "Data\\Sound\\pEnergy.wav", 1, '\0');   // p에너지.wav
    LoadWaveFile(0x4b, "Data\\Sound\\pMaleScream1.wav", 2, '\0');   // p남자비명1.wav
    LoadWaveFile(0x4c, "Data\\Sound\\pMaleScream2.wav", 2, '\0');   // p남자비명2.wav
    LoadWaveFile(0x4d, "Data\\Sound\\pMaleScream3.wav", 2, '\0');   // p남자비명3.wav
    LoadWaveFile(0x4e, "Data\\Sound\\pMaleDie.wav", 2, '\0');   // p남자죽기.wav
    LoadWaveFile(0x4f, "Data\\Sound\\pFemaleScream1.wav", 2, '\0');   // p여자비명1.wav
    LoadWaveFile(0x50, "Data\\Sound\\pFemaleScream2.wav", 2, '\0');   // p여자비명2.wav
    LoadWaveFile(0x1e, "Data\\Sound\\pDropItem.wav", 1, '\0');   // p아이템떨어트리기.wav
    LoadWaveFile(0x1f, "Data\\Sound\\pDropMoney.wav", 1, '\0');   // p금화떨어트리기.wav
    LoadWaveFile(0x31, "Data\\Sound\\eGem.wav", 1, '\0');   // e보석.wav
    LoadWaveFile(0x1d, "Data\\Sound\\pGetItem.wav", 1, '\0');   // p아이템가지기.wav
    LoadWaveFile(0x51, "Data\\Sound\\sKnightDefense.wav", 1, '\0');   // s전사방어.wav
    LoadWaveFile(0x52, "Data\\Sound\\sKnightSkill1.wav", 1, '\0');   // s전사내려찍기.wav
    LoadWaveFile(0x53, "Data\\Sound\\sKnightSkill2.wav", 1, '\0');   // s전사찌르기.wav
    LoadWaveFile(0x54, "Data\\Sound\\sKnightSkill3.wav", 1, '\0');   // s전사올려치기.wav
    LoadWaveFile(0x55, "Data\\Sound\\sKnightSkill4.wav", 1, '\0');   // s전사돌려치기.wav
    LoadWaveFile(0x11e, "Data\\Sound\\mShadowAttack1.wav", 1, '\0');   // m쉐도우공격1.wav
    LoadWaveFile(0x56, "Data\\Sound\\sTornado.wav", 2, '\x01');   // s토네이도.wav
    LoadWaveFile(0x57, "Data\\Sound\\sEvil.wav", 2, '\x01');   // s영혼.wav
    LoadWaveFile(0x58, "Data\\Sound\\sMagic.wav", 2, '\x01');   // s마법.wav
    LoadWaveFile(0x59, "Data\\Sound\\sHellFire.wav", 2, '\x01');   // s헬파이어.wav
    LoadWaveFile(0x5a, "Data\\Sound\\sIce.wav", 2, '\x01');   // s얼음.wav
    LoadWaveFile(0x5b, "Data\\Sound\\sFlame.wav", 2, '\x01');   // s불기둥.wav
    LoadWaveFile(0x5c, "Data\\Sound\\sAquaFlash.wav", 2, '\x01');   // s아쿠아플래쉬.wav
    LoadWaveFile(0x30, "Data\\Sound\\eBreak.wav", 1, '\x01');   // e부서짐.wav
    LoadWaveFile(0x2c, "Data\\Sound\\eExplosion.wav", 1, '\x01');   // e폭파.wav
    LoadWaveFile(0x2e, "Data\\Sound\\eMeteorite.wav", 2, '\x01');   // e운석떨어지기.wav
    LoadWaveFile(0x3c, "Data\\Sound\\eThunder.wav", 1, '\x01');   // e번개.wav
    LoadWaveFile(0x5d, "Data\\Sound\\mBone1.WAV", 2, '\x01');   // m해골1.wav
    LoadWaveFile(0x5e, "Data\\Sound\\mBone2.wav", 2, '\x01');   // m해골2.wav
    LoadWaveFile(0x13, "Data\\Sound\\mAssassin1.wav", 1, '\x01');   // m암살자1.wav
    LoadWaveFile(0x44, "Data\\Sound\\eFirecracker1.wav", 1, '\x01');   // eFirecracker1.wav
    LoadWaveFile(0x45, "Data\\Sound\\eFirecracker2.wav", 1, '\x01');   // eFirecracker2.wav
    LoadWaveFile(0x46, "Data\\Sound\\eMedal.wav", 1, '\x01');   // eMedal.wav
    LoadWaveFile(0x49, "Data\\Sound\\ePhoenixExp.wav", 1, '\x01');   // ePhoenixExp.wav
    LoadWaveFile(0x5f, "Data\\Sound\\eRidingSpear.wav", 1, '\0');   // eRidingSpear.wav
    LoadWaveFile(0x60, "Data\\Sound\\eRaidShoot.wav", 1, '\0');   // eRaidShoot.wav
    LoadWaveFile(0x61, "Data\\Sound\\eSwellLife.wav", 1, '\0');   // eSwellLife.wav
    LoadWaveFile(0x62, "Data\\Sound\\eBlow.wav", 1, '\0');   // eBlow.wav
    LoadWaveFile(0x64, "Data\\Sound\\ePiercing.wav", 1, '\0');   // ePiercing.wav
    LoadWaveFile(0x65, "Data\\Sound\\eIceArrow.wav", 1, '\0');   // eIceArrow.wav
    LoadWaveFile(0x66, "Data\\Sound\\eTelekinesis.wav", 1, '\0');   // eTelekinesis.wav
    LoadWaveFile(0x67, "Data\\Sound\\eSoulBarrier.wav", 1, '\0');   // eSoulBarrier.wav
    LoadWaveFile(0x68, "Data\\Sound\\eBloodAttack.wav", 1, '\0');   // eBloodAttack.wav
    LoadWaveFile(0x69, "Data\\Sound\\eHitGate.wav", 1, '\0');   // eHitGate.wav
    LoadWaveFile(0x6a, "Data\\Sound\\eHitGate2.wav", 1, '\0');   // eHitGate2.wav
    LoadWaveFile(0x6b, "Data\\Sound\\eHitCristal.wav", 1, '\0');   // eHitCristal.wav
    // IDA 0.98j (sub_5276F0): Tamachan en los slots 101/102, con (1, 1).
    // Desviacion: en el 0.97k esos slots son eIceArrow/eTelekinesis.  Van a
    // 118/119: libres en el arbol y en IDA, y por debajo de 120, porque
    // OpenWorldModels libera 120..419 en cada carga de mapa (los sonidos de
    // monstruos); cargados en 365/366 se perdian al entrar al mundo.
    LoadWaveFile(118, "Data\\Sound\\aTamajjang1.wav", 1, '\x01');
    LoadWaveFile(119, "Data\\Sound\\aTamajjang2.wav", 1, '\x01');
    LoadWaveFile(0x6c, "Data\\Sound\\eDownGate.wav", 1, '\0');   // eDownGate.wav
    LoadWaveFile(0x6d, "Data\\Sound\\eCrow.wav", 1, '\0');   // eCrow.wav
}

// IDA: OpenPlayers @ 0x00506170 — Model_LoadPlayerAndItemMeshes
// Allocates the model data pool, zeroes it, then loads the player body mesh
// (model slot 0x186) with all its animations (Korean-locale paths when
// g_tex_ext_mode == 0), plus all equipment piece slots (Helm/Armor/Pant/Glove/Boot
// for every class/tier), item slots, and shadow model.  Ends by calling
// SetAttackSpeed (Entity_LockAnim) and setting scale tables in the model block.

// Model_LoadItems — loads player body + all equipment model slots.
// Called once from OpenWorld (Map_LoadResources) during startup.
// IDA: OpenPlayers
void __cdecl Model_LoadPlayerAndItemMeshes(void)
{
    // DESVIACION: base estable y páginas bajo demanda. Conservar la muestra
    // RNG del offset original para no alterar la secuencia de simulación.
    (void)rand();
    // La base ya no cambia: invalidar explícitamente snapshots de la carga anterior.
    RenderDerivedState_Cancel();Skinning::Invalidate();
    ResourceTables::ResetModels();
    ModelMemoryPool=ResourceTables::ModelBase();
    ModelsBase = reinterpret_cast<uintptr_t>(ModelMemoryPool);

    // ── Korean-locale SMD animations (skipped in compressed-asset mode) ──────
    if (g_tex_ext_mode == '\0') {
        // Player body (female base mesh, slot 0x186, 0x8d = 141 animation slots)
        OpenSMDModel((int)0x186, "Data2\\Player\\BodyFemale.smd", 0x8d, '\0');

        // Idle / stand animations
        OpenSMDAnimation(0x186, "Data2\\Player\\set_01.smd",            1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB3\xB2\xC0\xDA\xB8\xDE\xBC\xCB\xB5\xBF\xC0\xDB.smd", 0); // ³²ÀڸžÛ·Á
        OpenSMDAnimation(0x186, "Data2\\Player\\stop_female_01.smd",    0);
        OpenSMDAnimation(0x186, "Data2\\Player\\stop_sword_01.smd",     0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBB\xC7\xB0\xED\xB5\xBF\xC0\xDB.smd", 0); // »ÇGoµ¿ÀÛ (shield idle)
        OpenSMDAnimation(0x186, "Data2\\Player\\\xC1\xA4\xB8\xED\xB5\xBF\xC0\xDB.smd", 0); // Á¤¸éµ¿ÀÛ
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xC7\xAE\xBD\xC3\xBD\xBA.smd", 0); // ½ºÅÀÀ§½º
        OpenSMDAnimation(0x186, "Data2\\Player\\stop_bow_01.smd",       0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBF\xC0\xBD\xBA\xC5\xC0\xC7\xAE.smd", 0); // ¿À½ºÅÀÀ®
        OpenSMDAnimation(0x186, "Data2\\Player\\stop_fly_01.smd",       0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBF\xC0\xC7\xAE\xC0\xDA\xBB\xF3.smd", 0); // ¿ÀÀ®ÀÚ»ó
        OpenSMDAnimation(0x186, "Data2\\Player\\uniconp_stop.smd",      0);
        OpenSMDAnimation(0x186, "Data2\\Player\\uniconp_stop_weapon.smd", 0);

        // Run animations
        OpenSMDAnimation(0x186, "Data2\\Player\\run_male_01.smd",       1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB5\xB5.smd", 1); // ½ºÅÀ·Î (run to stop?)
        OpenSMDAnimation(0x186, "Data2\\Player\\run_sword_01.smd",      1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xC7\xAE\xC0\xDA\xBB\xF3.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xC1\xA4\xB8\xED.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB8\xDE\xC0\xCC\xBD\xBA.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\run_bow_01.smd",        1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xBD\xBA.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xC0\xDA.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB5\xAF\xAE\xEC.smd", 1);  // µ¿Àۯ
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA.smd", 1);
        OpenSMDAnimation(0x186, "Data2\\Player\\run_fly_01.smd",        0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\uniconp_run.smd",       1);
        OpenSMDAnimation(0x186, "Data2\\Player\\uniconp_run_weapon.smd", 1);

        // Attack animations
        OpenSMDAnimation(0x186, "Data2\\Player\\attack_fist.smd",       0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xC1\xF6\xC8\xF4\xB0\xF8\xB0\xDD_01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xC1\xF6\xC8\xF4\xB0\xF8\xB0\xDD_02.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xC7\xD8\xB0\xF8\xB0\xDD_01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xC7\xD8\xB0\xF8\xB0\xDD_02.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xBD\xCD\xB0\xEE\xB0\xF8\xB0" "\xDD" "01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xBD\xCD\xB0\xEE\xB0\xF8\xB0" "\xDD" "02.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xBD\xCD\xB0\xEE\xB0\xF8\xB0" "\xDD" "03.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xC7\xD8\xC1\xD6\xB0\xEE_\xC7\xEC" "01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xC7\xD8\xC1\xD6\xB0\xEE_\xB3\xB2" "01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0); // 6F4=Hwaro
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xBD\xBA\xBD\xBA\xB0\xF8\xB0" "\xDD" "01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xB0\xF8\xB0\xDD_\xBD\xBA\xBD\xBA\xB0\xF8\xB0" "\xDD" "02.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0); // 7F8=Hwalro
        OpenSMDAnimation(0x186, "Data2\\Player\\attack_bow_fly_01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\attack_crossbow_fly_01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\uniconp_attack_sword.smd",   0);
        OpenSMDAnimation(0x186, "Data2\\Player\\uniconp_attack_twohands.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\uniconp_attack_spear.smd",   0);
        OpenSMDAnimation(0x186, "Data2\\Player\\uniconp_attack_sickle.smd",  0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);

        // (8 padding idle anims follow from Ghidra loop: iVar4=8 times &DAT_0055bd4c)
        for (int i = 0; i < 8; i++)
            OpenSMDAnimation(0x186, "Data2\\Player\\\xB3\xB2\xC0\xDA\xB8\xDE\xBC\xCB\xB5\xBF\xC0\xDB.smd", 0);

        // Pegasus / TwoHand Two / Skill animations
        OpenSMDAnimation(0x186, "Data2\\Player\\Pegasus_fly.smd",              0);
        OpenSMDAnimation(0x186, "Data2\\Player\\Pegasus_fly_weapon.smd",       0);
        OpenSMDAnimation(0x186, "Data2\\Player\\stop_TwoHandTwo.smd",          0);
        OpenSMDAnimation(0x186, "Data2\\Player\\walk_TwoHandTwo.smd",          0);
        OpenSMDAnimation(0x186, "Data2\\Player\\run_TwoHandTwo.smd",           0);
        OpenSMDAnimation(0x186, "Data2\\Player\\attack_TwoHandTwo.smd",        0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBF\xEC\xC1\xF6\xB0\xF8\xB0" "\xDD" "01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBF\xEC\xC1\xF6\xB0\xF8\xB0" "\xDD" "02.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xBD" "\xBA" "01.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xBD" "\xBA" "02.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xBD\xBA\xBD" "\xBA" "03.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\Skill_02.smd",                 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\defense_01.smd",               0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\shock_01.smd",                 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\die_01.smd",                   0);
        OpenSMDAnimation(0x186, "Data2\\Player\\die_02.smd",                   0);
        OpenSMDAnimation(0x186, "Data2\\Player\\action_sit1.smd",              0);
        OpenSMDAnimation(0x186, "Data2\\Player\\action_sit2.smd",              0);
        OpenSMDAnimation(0x186, "Data2\\Player\\action_sit_f_01.smd",          0);
        OpenSMDAnimation(0x186, "Data2\\Player\\action_sit_f_02.smd",          0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);
        OpenSMDAnimation(0x186, "Data2\\Player\\action_pose_01.smd",           0);
        OpenSMDAnimation(0x186, "Data2\\Player\\\xBD\xBA\xC5\xC0\xB0\xFC\xC3\xA3.smd", 0);

        // Equipment piece loaders (class 1-4): each loads class_N suffix
        for (int i = 1; i <= 4; i++) {
            OpenModels((int)(i + 0x38f), "Data2\\Player\\Helm\\class_",  i);
            OpenModels((int)(i + 0x396), "Data2\\Player\\Armor\\class_", i);
            OpenModels((int)(i + 0x39d), "Data2\\Player\\Pant\\class_",  i);
            OpenModels((int)(i + 0x3a4), "Data2\\Player\\Glove\\class_", i);
            OpenModels((int)(i + 0x3ab), "Data2\\Player\\Boot\\class_",  i);
        }

        // Male armour tiers (1-10)
        for (int i = 1; i <= 10; i++) {
            OpenModels((int)(i + 0x26f), "Data2\\Player\\Helm\\helm_",        i);
            OpenModels((int)(i + 0x28f), "Data2\\Player\\Armor\\male_upper_", i);
            OpenModels((int)(i + 0x2af), "Data2\\Player\\Pant\\male_lower_",  i);
            OpenModels((int)(i + 0x2cf), "Data2\\Player\\Glove\\male_gloves_",i);
            OpenModels((int)(i + 0x2ef), "Data2\\Player\\Boot\\male_boots_",  i);
        }

        // Elf armour tiers (1-5, index offset +1 for Pant/Boot)
        for (int i = 1; i <= 5; i++) {
            OpenModels((int)(i + 0x279), "Data2\\Player\\Helm\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0", i);
            OpenModels((int)(i + 0x299), "Data2\\Player\\Armor\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0", i);
            OpenModels((int)(i + 0x2b9), "Data2\\Player\\Pant\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0", i+1);
            OpenModels((int)(i + 0x2d9), "Data2\\Player\\Glove\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0", i);
            OpenModels((int)(i + 0x2f9), "Data2\\Player\\Boot\\\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0", i+1);
        }

        // High-tier (slot 0x29f/0x2bf/0x2df/0x2ff/0x280 etc.) — single-slot SMD loads
        OpenModel((int)0x29f, "Data2\\Player\\Armor\\", "\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x2bf, "Data2\\Player\\Pant\\",  "\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x2df, "Data2\\Player\\Glove\\", "\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x2ff, "Data2\\Player\\Boot\\",  "\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x280, "Data2\\Player\\Helm\\",  "\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x2a0, "Data2\\Player\\Armor\\", "\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x2c0, "Data2\\Player\\Pant\\",  "\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x2e0, "Data2\\Player\\Glove\\", "\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x300, "Data2\\Player\\Boot\\",  "\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0\xBD\xBA\xC5\xC0.smd");

        // Shadow model
        OpenModels((int)0x187, "Data2\\Player\\Shadow\\Shadow", 1);
    } // end if g_tex_ext_mode == '\0' (Korean SMD branch)

    // ── Compressed-asset branch (always runs: BMD-based loads) ───────────────
    AccessModel(0x186, "Data\\Player\\", "Player", -1);
    g_tex_ext_mode = '\x01';

    // Check that BMD loaded successfully — DESHABILITADO
    // 0x47a3*4 = 0x11E8C → dirección absoluta 0x05828d58+0x11E8C = 0x0583ABE4
    // (otro DAT_ en el binario original). Ghidra malrenderizó como base+index.
    // if (*(short*)((BYTE*)ModelsBase + 0x47a3*4) > 0) {
    //     CErrorReport_Write(nullptr, "Player.bmd file error.\r\n");
    //     MessageBoxA((HWND)(DWORD)DAT_055c9ffc, "Player.bmd file error!!!", nullptr, 0);
    //     SendMessageA((HWND)(DWORD)DAT_055c9ffc, WM_CLOSE, 0, 0);
    // }

    // Class armour BMD (class 1-4)
    for (int i = 1; i <= 4; i++) {
        AccessModel(i + 0x38f, "Data\\Player\\", "HelmClass",  i);
        AccessModel(i + 0x396, "Data\\Player\\", "ArmorClass", i);
        AccessModel(i + 0x39d, "Data\\Player\\", "PantClass",  i);
        AccessModel(i + 0x3a4, "Data\\Player\\", "GloveClass", i);
        AccessModel(i + 0x3ab, "Data\\Player\\", "BootClass",  i);
    }

    // Class2 SMD (only in Korean locale)
    // IDA 0x00506170 L57: `while (v6 + 3 < 7)` = 3 iteraciones (v6=1,2,3).
    if (g_tex_ext_mode == '\0') {
        for (int i = 1; i+3 < 7; i++) {
            OpenModels((int)(i + 0x393), "Data2\\Player\\Helm\\class2_",  i);
            OpenModels((int)(i + 0x39a), "Data2\\Player\\Armor\\class2_", i);
            OpenModels((int)(i + 0x3a1), "Data2\\Player\\Pant\\class2_",  i);
            OpenModels((int)(i + 0x3a8), "Data2\\Player\\Glove\\class2_", i);
            OpenModels((int)(i + 0x3af), "Data2\\Player\\Boot\\class2_",  i);
        }
    }

    // Class2 BMD (classes 1-3) — 3 iteraciones, igual que el SMD
    for (int i = 1; i+3 < 7; i++) {
        AccessModel(i + 0x393, "Data\\Player\\", "HelmClass2",  i);
        AccessModel(i + 0x39a, "Data\\Player\\", "ArmorClass2", i);
        AccessModel(i + 0x3a1, "Data\\Player\\", "PantClass2",  i);
        AccessModel(i + 0x3a8, "Data\\Player\\", "GloveClass2", i);
        AccessModel(i + 0x3af, "Data\\Player\\", "BootClass2",  i);
    }

    g_tex_ext_mode = '\x01';

    // Male armour BMD tiers (1-10)
    for (int i = 1; i <= 10; i++) {
        AccessModel(i + 0x26f, "Data\\Player\\", "HelmMale",  i);
        AccessModel(i + 0x28f, "Data\\Player\\", "ArmorMale", i);
        AccessModel(i + 0x2af, "Data\\Player\\", "PantMale",  i);
        AccessModel(i + 0x2cf, "Data\\Player\\", "GloveMale", i);
        AccessModel(i + 0x2ef, "Data\\Player\\", "BootMale",  i);
    }

    // Elf armour BMD (1-5)
    for (int i = 1; i <= 5; i++) {
        AccessModel(i + 0x279, "Data\\Player\\", "HelmElf",  i);
        AccessModel(i + 0x299, "Data\\Player\\", "ArmorElf", i);
        AccessModel(i + 0x2b9, "Data\\Player\\", "PantElf",  i);
        AccessModel(i + 0x2d9, "Data\\Player\\", "GloveElf", i);
        AccessModel(i + 0x2f9, "Data\\Player\\", "BootElf",  i);
    }

    // Extra slots (0x10/0x11 index range)
    AccessModel(0x29f, "Data\\Player\\", "ArmorMale", 0x10);
    AccessModel(0x2bf, "Data\\Player\\", "PantMale",  0x10);
    AccessModel(0x2df, "Data\\Player\\", "GloveMale", 0x10);
    AccessModel(0x2ff, "Data\\Player\\", "BootMale",  0x10);
    AccessModel(0x280, "Data\\Player\\", "HelmMale",  0x11);
    AccessModel(0x2a0, "Data\\Player\\", "ArmorMale", 0x11);
    AccessModel(0x2c0, "Data\\Player\\", "PantMale",  0x11);
    AccessModel(0x2e0, "Data\\Player\\", "GloveMale", 0x11);
    AccessModel(0x300, "Data\\Player\\", "BootMale",  0x11);

    // Dark/Soul/Muz/Ma unique armour (Korean SMD only)
    if (g_tex_ext_mode == '\0') {
        OpenModel((int)0x281, "Data2\\Player\\Helm\\",  "DarkP_Head.smd");
        OpenModel((int)0x2a1, "Data2\\Player\\Armor\\", "DarkP_Armor.smd");
        OpenModel((int)0x2c1, "Data2\\Player\\Pant\\",  "DarkP_Pant.smd");
        OpenModel((int)0x2e1, "Data2\\Player\\Glove\\", "DarkP_Glove.smd");
        OpenModel((int)0x301, "Data2\\Player\\Boot\\",  "DarkP_Boot.smd");
        OpenModel((int)0x282, "Data2\\Player\\Helm\\",  "Soul_Helm.smd");
        OpenModel((int)0x2a2, "Data2\\Player\\Armor\\", "Soul_Armor.smd");
        OpenModel((int)0x2c2, "Data2\\Player\\Pant\\",  "Soul_Pants.smd");
        OpenModel((int)0x2e2, "Data2\\Player\\Glove\\", "Soul_Gloves.smd");
        OpenModel((int)0x302, "Data2\\Player\\Boot\\",  "Soul_Boots.smd");
        OpenModel((int)0x283, "Data2\\Player\\Helm\\",  "Muz_Helm.smd");
        OpenModel((int)0x2a3, "Data2\\Player\\Armor\\", "Muz_Armor.smd");
        OpenModel((int)0x2c3, "Data2\\Player\\Pant\\",  "Muz_Pants.smd");
        OpenModel((int)0x2e3, "Data2\\Player\\Glove\\", "Muz_Gloves.smd");
        OpenModel((int)0x303, "Data2\\Player\\Boot\\",  "Muz_Boots.smd");
        OpenModel((int)0x2a4, "Data2\\Player\\Armor\\", "Ma_Armor.smd");
        OpenModel((int)0x2c4, "Data2\\Player\\Pant\\",  "Ma_Pant.smd");
        OpenModel((int)0x2e4, "Data2\\Player\\Glove\\", "Ma_Gloves.smd");
        OpenModel((int)0x304, "Data2\\Player\\Boot\\",  "Ma_Boots.smd");
    }

    // Final slot range (0x12-0x15 suffix) — includes helm only for first 3
    // IDA 0x00506170 L104: `while (v9 - 18 < 4)` = 4 iteraciones (v9=18..21).
    for (int i = 0x12; i-0x12 < 4; i++) {
        if (i - 0x12 < 3)
            AccessModel(i + 0x26f, "Data\\Player\\", "HelmMale",  i);
        AccessModel(i + 0x28f, "Data\\Player\\", "ArmorMale", i);
        AccessModel(i + 0x2af, "Data\\Player\\", "PantMale",  i);
        AccessModel(i + 0x2cf, "Data\\Player\\", "GloveMale", i);
        AccessModel(i + 0x2ef, "Data\\Player\\", "BootMale",  i);
    }

    g_tex_ext_mode = 1;

    // Shadow BMD
    AccessModel(0x187, "Data\\Player\\", "Shadow", 1);

    // Velocidades de animación del jugador: IDA OpenPlayers, 0x5073AB..0x507622.
    // BMD::Open no inicializa PlaySpeed. Los bucles originales incrementan el
    // offset ANTES de escribir (offset - 12), incluida la última entrada. Se usan
    // índices de acción para respetar esos límites, sobre todo la pose de apoyo
    // de la elfa (140).
    // Modelo del jugador = Models + 188 * 390; Actions en +48, stride 16, speed en +4.
    {
        BYTE* playerModelBase = (BYTE*)(uintptr_t)ModelsBase;
        // Aux fields del struct player (no son acciones; offsets internos del modelo)
        *(DWORD*)(playerModelBase + BMD_STRIDE * 390 + 0x54 + BMD_FIELD_SHIFT) = 20;
        *(DWORD*)(playerModelBase + BMD_STRIDE * 390 + 0x58 + BMD_FIELD_SHIFT) = 6;
        *(DWORD*)(playerModelBase + BMD_STRIDE * 390 + 0x5c + BMD_FIELD_SHIFT) = 13;

        BYTE* actions = AsModel(playerModelBase + BMD_STRIDE * 390)->Actions;
        if (actions) {
            BYTE* A = actions;

            // action[1..12].speed = 0.28f  (idle/stop / walk variants)
            for (int action = 1; action <= 12; ++action) {
                *(DWORD*)(A + ModelActionByte(16 * action + 4)) = 0x3E8F5C29;  // 0.28f
            }
            // Spot speeds for stop/walk hands variants
            *(DWORD*)(A + ModelActionByte(52)) = 0x3E851EB8;  // 0.26f  action[3]
            *(DWORD*)(A + ModelActionByte(68)) = 0x3E75C28F;  // 0.24f  action[4]
            *(DWORD*)(A + ModelActionByte(84)) = 0x3E75C28F;  // 0.24f  action[5]
            *(DWORD*)(A + ModelActionByte(116)) = 0x3E6147AE;  // 0.22f  action[7]
            *(DWORD*)(A + ModelActionByte(132)) = 0x3E6147AE;  // 0.22f  action[8]

            // action[13..33].speed = 0.30f
            for (int action = 13; action <= 33; ++action) {
                *(DWORD*)(A + ModelActionByte(16 * action + 4)) = 0x3E99999A;
            }
            *(DWORD*)(A + ModelActionByte(340)) = 0x3EB33333;  // 0.35f action[21]
            *(DWORD*)(A + ModelActionByte(468)) = 0x3EB33333;  // 0.35f action[29]

            // action[92..130].speed = 0.32f
            for (int action = 92; action <= 130; ++action) {
                *(DWORD*)(A + ModelActionByte(16 * action + 4)) = 0x3EA3D70A;
            }
            // action[68..73]: gestos originales de 5.2 (HUSTLE, PROVOCATION, LOOK_AROUND,
            // CHEERS, RUSH1 largo, COME_UP) en los huecos de player.bmd. 5.2 les da 0.32f
            // (rango DEFENSE1..SHOCK de ZzzOpenData.cpp). Sin bandera de no-loop: terminan solos.
            for (int action = 68; action <= 73; ++action) {
                *(DWORD*)(A + ModelActionByte(16 * action + 4)) = 0x3EA3D70A;  // 0.32f
            }
            // action[131..132].speed = 0.45f
            for (int action = 131; action <= 132; ++action) {
                *(DWORD*)(A + ModelActionByte(16 * action + 4)) = 0x3EE66666;
            }
            // action[133..140].speed = 0.40f, incluidas las dos poses de apoyo.
            for (int action = 133; action <= 140; ++action) {
                *(DWORD*)(A + ModelActionByte(16 * action + 4)) = 0x3ECCCCCD;
            }

            // Per-action overrides
            *(DWORD*)(A + ModelActionByte(2084)) = 0x3ECCCCCD;  // 0.40f
            *(DWORD*)(A + ModelActionByte(1780)) = 0x3E8F5C29;  // 0.28f
            *(DWORD*)(A + ModelActionByte(1796)) = 0x3E8F5C29;  // 0.28f
            *(DWORD*)(A + ModelActionByte(2196)) = 0x3E4CCCCD;  // 0.20f
            *(DWORD*)(A + ModelActionByte(2212)) = 0x3E4CCCCD;  // 0.20f
            *(DWORD*)(A + ModelActionByte(1028)) = 0x3E4CCCCD;  // 0.20f
            *(DWORD*)(A + ModelActionByte(1044)) = 0x3E4CCCCD;  // 0.20f
            *(DWORD*)(A + ModelActionByte(1252)) = 0x3E75C28F;  // 0.24f  PLAYER_STOP_TWO_HAND_SWORD_TWO
            *(DWORD*)(A + ModelActionByte(1268)) = 0x3E99999A;  // 0.30f  PLAYER_WALK_TWO_HAND_SWORD_TWO
            *(DWORD*)(A + ModelActionByte(1284)) = 0x3E99999A;  // 0.30f  PLAYER_RUN_TWO_HAND_SWORD_TWO
            *(DWORD*)(A + ModelActionByte(1300)) = 0x3E75C28F;  // 0.24f  PLAYER_ATTACK_TWO_HAND_SWORD_TWO
            *(DWORD*)(A + ModelActionByte(1076)) = 0x3EE66666;  // 0.45f

            // Flag de no-loop (action+0): 1 = se detiene en el último frame.
            *(BYTE*)(A + ModelActionByte(2096)) = 1;
            *(BYTE*)(A + ModelActionByte(2112)) = 1;
            *(BYTE*)(A + ModelActionByte(2064)) = 1;
        }
    }

    // Acciones propias (Data/Player/CustomAnim.bmd), anexadas al final del jugador.
    CustomAnim_AppendToPlayer();

    // Lock animation state machine
    SetAttackSpeed();
}

// IDA: OpenSkills @ 0x0050b710 — Model_LoadSkillEffectAssets
// Loads skill effect geometry (SMD meshes for ice, fire, arrows, bone warriors,
// dragon magic, etc.) and their BMD equivalents.  Also loads skill textures
// and flower particle textures.  Covers model slots 0xbe-0x10d.

// IDA: OpenSkills
void __cdecl Model_LoadSkillEffectAssets(void)
{
    // ── Korean-locale SMD skill meshes ────────────────────────────────────────
    if (g_tex_ext_mode == '\0') {
        OpenModel((int)0xbe, "Data2\\Skill\\", "ice.smd");
        OpenModel((int)0xbf, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");       // freeze aura
        OpenModel((int)0xc0, "Data2\\Skill\\", "wall.smd");
        OpenModel((int)0xc5, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xc6, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xc7, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xc8, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xc9, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xca, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xcb, "Data2\\Skill\\", "magic_c.smd");
        OpenModel((int)0xcc, "Data2\\Skill\\", "typhoon.smd");
        OpenModel((int)0xcd, "Data2\\Skill\\", "dargon_magic.smd");
        OpenModel((int)0xce, "Data2\\Skill\\", "bones_warrior.smd");
        OpenModel((int)0xcf, "Data2\\Skill\\", "bone_a.smd");
        OpenModel((int)0xd0, "Data2\\Skill\\", "bone_c.smd");
        OpenModel((int)0xd1, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");       // saw
        OpenModel((int)0xd2, "Data2\\Skill\\", "bons_p01.smd");
        OpenModel((int)0xd3, "Data2\\Skill\\", "bons_p02.smd");
        OpenModel((int)0xd4, "Data2\\Skill\\", "snow_p01.smd");
        OpenModel((int)0xd5, "Data2\\Skill\\", "snow_p02.smd");
        OpenModel((int)0xd6, "Data2\\Skill\\", "snow_p03.smd");
        OpenModel((int)0xc3, "Data2\\Skill\\", "unicon.smd");
        OpenModel((int)0x10c, "Data2\\Skill\\", "wall.smd");   // PhoenixShield reuse
        OpenModel((int)0xd8, "Data2\\Skill\\", "arrow.smd");
        OpenModel((int)0xd9, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xda, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xdb, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xdc, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xdd, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xde, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x103, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xe1, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xe2, "Data2\\Skill\\", "mston_a.smd");
        OpenModel((int)0xe3, "Data2\\Skill\\", "mston_b.smd");
        OpenModel((int)0xe9, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xdf, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xe0, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xec, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf0, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf1, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf2, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x10a, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf5, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf6, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf7, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf8, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf9, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xfa, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xfb, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xfc, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xfd, "Data2\\Skill\\", "magic2.smd");
        OpenModel((int)0xfe, "Data2\\Skill\\", "magic3.smd");
        if (g_tex_ext_mode == '\0')
            OpenModel((int)0xff, "Data2\\Skill\\", "piercing.smd");
    }

    // ── Compressed-asset (BMD) skill loads ────────────────────────────────────
    g_tex_ext_mode = '\x01';
    AccessModel(0xbe,  "Data\\Skill\\", "Ice",   1);
    AccessModel(199,   "Data\\Skill\\", "Ice",   2);
    AccessModel(0xbf,  "Data\\Skill\\", "Fire",  1);
    AccessModel(0xc0,  "Data\\Skill\\", "Poison",1);
    // IDA usa en la condicion el valor INICIAL y en el argumento otra base
    // (OpenSkills 0x0050B710 L91-97):
    //     v1 = 206;
    //     do { AccessModelWithTextures(v1, ..., v1 - 205); ++v1; } while ( v1 - 206 < 3 );
    // Ojo al copiar estos bucles: la condicion va con el inicio, no con la base
    // del argumento (si no, se cargan menos modelos de los que corresponde).
    for (int i = 0xc5; i-0xc5 < 2; i++)
        AccessModel(i, "Data\\Skill\\", "Stone", i - 0xc4);
    AccessModel(200,   "Data\\Skill\\", "Circle",1);
    AccessModel(0xc9,  "Data\\Skill\\", "Circle",2);
    AccessModel(0xca,  "Data\\Skill\\", "Magic", 1);
    AccessModel(0xcb,  "Data\\Skill\\", "Magic", 2);
    AccessModel(0xcc,  "Data\\Skill\\", "Storm", 1);
    AccessModel(0xcd,  "Data\\Skill\\", "Laser", 1);
    for (int i = 0xce; i-0xce < 3; i++)
        AccessModel(i, "Data\\Skill\\", "Skeleton", i - 0xcd);
    AccessModel(0xd1,  "Data\\Skill\\", "Saw",   1);
    for (int i = 0xd2; i-0xd2 < 2; i++)
        AccessModel(i, "Data\\Skill\\", "Bone",  i - 0xd1);
    for (int i = 0xd4; i-0xd4 < 3; i++)
        AccessModel(i, "Data\\Skill\\", "Snow",  i - 0xd3);
    AccessModel(0xc3,  "Data\\Skill\\", "Rider", 1);

    if (g_tex_ext_mode == '\0')
        OpenModel((int)0x10b, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
    AccessModel(0x10b, "Data\\Skill\\", "Rider", 2);
    g_tex_ext_mode = '\x01';

    AccessModel(0x10c, "Data\\Skill\\", "PhoenixShield", 1);
    AccessModel(0xd8,  "Data\\Skill\\", "Arrow",         1);
    AccessModel(0xd9,  "Data\\Skill\\", "ArrowSteel",    1);
    AccessModel(0xda,  "Data\\Skill\\", "ArrowThunder",  1);
    AccessModel(0xdb,  "Data\\Skill\\", "ArrowLaser",    1);
    AccessModel(0xdc,  "Data\\Skill\\", "ArrowV",        1);
    AccessModel(0xdd,  "Data\\Skill\\", "ArrowSaw",      1);
    AccessModel(0xde,  "Data\\Skill\\", "ArrowNature",   1);

    OpenTexture(0x103, "Skill\\", 0x2600, '\x01');
    AccessModel(0x103, "Data\\Skill\\", "Protect",     2);
    OpenTexture(0x10a, "Skill\\", 0x2600, '\x01');
    AccessModel(0x10a, "Data\\Skill\\", "RidingSpear", 1);
    AccessModel(0xe1,  "Data\\Skill\\", "Protect",     1);
    for (int i = 0xe2; i-0xe2 < 2; i++)
        AccessModel(i, "Data\\Skill\\", "BigStone", i - 0xe1);
    AccessModel(0xe9,  "Data\\Skill\\", "MagicCircle", 1);
    AccessModel(0xe0,  "Data\\Skill\\", "ArrowWing",   1);
    AccessModel(0xdf,  "Data\\Skill\\", "ArrowBomb",   1);
    AccessModel(0xec,  "Data\\Skill\\", "Ball",        1);

    // Scale adjustment for slot 0xec — DESHABILITADO
    // 0xad80*4 = 0x2B600 → no es índice, sino absoluto 0x05828d58+0x2B600 = 0x05854358
    // (otro DAT_ en el binario original). Ghidra lo renderizó como base+index por error.
    // *(DWORD*)(*(DWORD*)((BYTE*)ModelsBase + 0xad80*4) + 4) = 0x3f000000; // 0.5f

    AccessModel(0xf0,  "Data\\Skill\\", "Blast",       1);
    AccessModel(0xf1,  "Data\\Skill\\", "Inferno",     1);
    AccessModel(0xf2,  "Data\\Skill\\", "ArrowDouble", 1);

    // EarthQuake variants (Korean SMD re-load before BMD)
    if (g_tex_ext_mode == '\0') {
        OpenModel((int)0xf5, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf6, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf7, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xf9, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xfb, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xfc, "Data2\\Skill\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0xfd, "Data2\\Skill\\", "magic2.smd");
        OpenModel((int)0xfe, "Data2\\Skill\\", "magic3.smd");
    }
    AccessModel(0xf5, "Data\\Skill\\", "EarthQuake", 1);
    AccessModel(0xf6, "Data\\Skill\\", "EarthQuake", 2);
    AccessModel(0xf7, "Data\\Skill\\", "EarthQuake", 3);
    AccessModel(0xf9, "Data\\Skill\\", "EarthQuake", 5);
    AccessModel(0xfb, "Data\\Skill\\", "EarthQuake", 7);
    AccessModel(0xfc, "Data\\Skill\\", "EarthQuake", 8);
    AccessModel(0xfd, "Data\\Skill\\", "flashing",  -1);
    AccessModel(0xfe, "Data\\Skill\\", "tail",      -1);
    g_tex_ext_mode = 1;
    AccessModel(0xf8, "Data\\Skill\\", "EarthQuake", 4);
    AccessModel(0xfa, "Data\\Skill\\", "EarthQuake", 6);
    AccessModel(0xff, "Data\\Skill\\", "Piercing",  -1);

    // ── Skill texture bindings ────────────────────────────────────────────────
    SetMaxTextures(700);
    OpenTexture(0x10b, "Skill\\", 0x2600, '\x01');
    OpenTexture(0x10c, "Skill\\", 0x2600, '\x01');
    OpenTexture(0xf5,  "Skill\\", 0x2600, '\x01');
    OpenTexture(0xf6,  "Skill\\", 0x2600, '\x01');
    OpenTexture(0xf7,  "Skill\\", 0x2600, '\x01');
    OpenTexture(0xf9,  "Skill\\", 0x2600, '\x01');
    OpenTexture(0xfb,  "Skill\\", 0x2600, '\x01');
    OpenTexture(0xfc,  "Skill\\", 0x2600, '\x01');
    OpenTexture(0xfd,  "Skill\\", 0x2600, '\x01');
    OpenTexture(0xfe,  "Skill\\", 0x2600, '\x01');
    g_tex_ext_mode = 1;

    // IDA 0.98j: OpenSkills (0x523DC0) carga el Tamachan en el slot 183:
    //     AccessModelWithTextures(183, "Data\\Skill\\", "Tama", 1);
    // Desviacion: en el 0.97k el 183 lo pisan los peces de Atlans
    // (OpenWorldModels case 7), asi que va al 193 (0xC1), libre y dentro de los
    // rangos que dibuja RenderEffects (190..268) y anima MoveEffect (174..268).
    // Sus texturas las cubre el bucle de abajo.
    AccessModel(0xc1,  "Data\\Skill\\", "Tama", 1);

    // Full skill texture range (0xbe-0x10c)
    for (int i = 0xbe; i < 0x10d; i++) {
        int slot = (i == 0xff) ? 0xff : i;
        OpenTexture(slot, "Skill\\", 0x2600, '\x01');
    }

    // Flower particle textures
    OpenPNG("Skill\\flower1.tga", 0x4da, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Skill\\flower2.tga", 0x4db, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Skill\\flower3.tga", 0x4dc, 0x2600, 0x2900, 0, '\x01');
    g_tex_ext_mode = 1;
}

// IDA: OpenPlayerTextures @ 0x00507610 — Model_LoadPlayerEquipmentTextures
// Loads player skin textures (slots 0x12d-0x133) and binds texture paths to
// all class/tier equipment model slots using OpenTexture (Model_LoadTextures).
// Also loads robe textures at the end.
// Note: despite the name, this loads textures for player gear, not monster models.
// Monster models are handled by Monster_Data.cpp (Monster_LoadStartupData, IDA: Monster_Data_Load).

// IDA: OpenPlayerTextures
void __cdecl Model_LoadPlayerEquipmentTextures(void)
{
    // Initialise texture slot 0x12d (Barbarian skin)
    SetMaxTextures(0x12d);
    OpenPNG("Player\\skin_barbarian_01.jpg", 0x12d, 0x2600, 0x2900, 0, '\x01');
    TextureCurrent++;
    OpenPNG("Player\\level_man022.jpg",      0x12e, 0x2600, 0x2900, 0, '\x01');
    TextureCurrent++;
    OpenPNG("Player\\skin_wizard_01.jpg",    0x12f, 0x2600, 0x2900, 0, '\x01');
    TextureCurrent++;
    OpenPNG("Player\\level_man01.jpg",       0x130, 0x2600, 0x2900, 0, '\x01');
    TextureCurrent++;
    OpenPNG("Player\\skin_archer_01.jpg",    0x131, 0x2600, 0x2900, 0, '\x01');
    TextureCurrent++;
    OpenPNG("Player\\level_man033.jpg",      0x132, 0x2600, 0x2900, 0, '\x01');
    TextureCurrent++;
    OpenPNG("Player\\skin_special_01.jpg",   0x133, 0x2600, 0x2900, 0, '\x01');
    TextureCurrent++;

    // Slot 0x136: Load textures for all class equipment slots (class 1-4, 5 piece types)
    SetMaxTextures(0x136);

    // Class equipment texture binding (slots 0x390-0x3af range, class 1-4)
    // IDA 0x00507610 L38: `while (v0 - 919 < 4)` con v0=919 → 4 iteraciones (919..922).
    for (int i = 0x397; i-0x397 < 4; i++) {
        OpenTexture(i - 7,  "Player\\", 0x2600, '\x01');
        OpenTexture(i,      "Player\\", 0x2600, '\x01');
        OpenTexture(i + 7,  "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0xe, "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0x15,"Player\\", 0x2600, '\x01');
    }

    // Male equipment texture binding (slots 0x270-0x30f range, tiers 1-10 × 5 types)
    // IDA: `v1-656 < 17` → 17 iteraciones (656..672).
    for (int i = 0x290; i-0x290 < 0x11; i++) {
        OpenTexture(i - 0x20, "Player\\", 0x2600, '\x01');
        OpenTexture(i,        "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0x20, "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0x40, "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0x60, "Player\\", 0x2600, '\x01');
    }

    // Class2 equipment texture binding (slots 0x394-0x3b3, class2 tiers 1-3 × 5 types)
    // IDA: `v2-919 < 7` con v2=923 → 3 iteraciones (923..925).
    for (int i = 0x39b; i-0x39b < 3; i++) {
        OpenTexture(i - 7,  "Player\\", 0x2600, '\x01');
        OpenTexture(i,      "Player\\", 0x2600, '\x01');
        OpenTexture(i + 7,  "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0xe, "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0x15,"Player\\", 0x2600, '\x01');
    }

    // Elf equipment texture binding (slots 0x280-0x30f, tiers × 5)
    // IDA: `v3-673 < 4` con v3=673 → 4 iteraciones (673..676).
    for (int i = 0x2a1; i-0x2a1 < 4; i++) {
        OpenTexture(i - 0x20, "Player\\", 0x2600, '\x01');
        OpenTexture(i,        "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0x20, "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0x40, "Player\\", 0x2600, '\x01');
        OpenTexture(i + 0x60, "Player\\", 0x2600, '\x01');
    }

    g_tex_ext_mode = 1;

    // Shadow texture
    OpenTexture(0x187, "Player\\", 0x2600, '\x01');

    // Robe textures (worn-item rendering)
    OpenPNG("Player\\Robe01.jpg",  0x1ea, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Player\\Robe02.jpg",  0x1eb, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Player\\Robe03.tga", 0x1ec, 0x2600, 0x2900, 0, '\x01');
}

// IDA: OpenItems @ 0x005079d0 — Model_LoadItemMeshes
// Loads all weapon, shield, item, wing, helper and miscellaneous item models
// into slots 0x190-0x3bd.  Uses OpenModels (numbered prefix loader) and
// OpenModel (named SMD loader) for Korean-locale files, then
// AccessModel (BMD index loader) for compressed-asset paths.
// Note: "Players" here is a misnomer — this function loads item/weapon geometry.

// IDA: OpenItems
void __cdecl Model_LoadItemMeshes(void)
{
    // ── Korean SMD item models ────────────────────────────────────────────────
    if (g_tex_ext_mode == '\0') {
        // Swords (slots 0x190-0x1a0, numbered prefix)
        for (int i = MODEL_SWORD; i-MODEL_SWORD < 3; i++)
            OpenModels((int)i, "Data2\\Item\\Sword\\Sword", i - 0x18e);
        OpenModel((int)0x193, "Data2\\Item\\Sword\\", "sword05.smd");
        for (int i = 0x194; i-0x194 < 0x10; i++)
            OpenModels((int)i, "Data2\\Item\\Sword\\Sword", i - 0x18e);
        OpenModel((int)0x1a0, "Data2\\Item\\", "\xB5\xE6\xB0\xFC.smd"); // µæ°ü.smd

        // Axes (0x1b0-0x1b9)
        for (int i = MODEL_AXE; i-MODEL_AXE < 9; i++)
            OpenModels((int)i, "Data2\\Item\\Axe\\axe", i - 0x1ae);

        // Maces (0x1d0-0x1d6)
        for (int i = MODEL_MACE; (int)i < 0x1d2; i++)
            OpenModels((int)i, "Data2\\Item\\Mace\\Mace", i - 0x1ce);
        OpenModel((int)0x1d2, "Data2\\Item\\Mace\\", "flail02.smd");
        OpenModels((int)0x1d3, "Data2\\Item\\Mace\\Maul", 3);
        OpenModel((int)0x1d4, "Data2\\Item\\Axe\\", "\xBF\xB9\xBD\xBA\xC5\xC0.smd");  // ¿¹½ºÅÀ
        OpenModel((int)0x1d5, "Data2\\Item\\Axe\\", "\xC7\xD9.smd");                   // Çù
        OpenModel((int)0x1d6, "Data2\\Item\\",      "\xB5\xE6\xB0\xFC\xB5\xBF.smd");  // µæ°üµ¿

        // Spears (0x1f0-0x1f9)
        for (int i = MODEL_SPEAR; i-MODEL_SPEAR < 5; i++)
            OpenModels((int)i, "Data2\\Item\\Spear\\Spear", i - 0x1ef);
        for (int i = 0x1f5; i-0x1f5 < 4; i++)
            OpenModels((int)i, "Data2\\Item\\Spear\\Polearms", i - 499);
        OpenModel((int)0x1f9, "Data2\\Item\\Spear\\", "\xC3\xA3\xC0\xDC.smd"); // ÃãÀÜ

        // Shields (0x250-0x25e)
        for (int i = MODEL_SHIELD; i-MODEL_SHIELD < 0xe; i++)
            OpenModels((int)i, "Data2\\Item\\Shield\\Shield", i - 0x24f);
        OpenModel((int)0x25e, "Data2\\Item\\Shield\\", "\xBD\xBA\xC5\xC0\xBD\xBA.smd"); // ½ºÅÀ½º

        // Staffs/Wands (0x230-0x238)
        for (int i = MODEL_STAFF; i-MODEL_STAFF < 5; i++)
            OpenModels((int)i, "Data2\\Item\\Staff\\wand", i - 0x22e);
        OpenModel((int)0x235, "Data2\\Item\\staff\\", "\xBD\xBA\xC5\xC0\xBD\xBA.smd");
        OpenModel((int)0x236, "Data2\\Item\\staff\\", "\xBD\xBA\xC5\xC0\xBD\xBA.smd");
        OpenModel((int)0x237, "Data2\\Item\\",        "\xBD\xBA\xC5\xC0\xBD\xBA.smd");
        OpenModel((int)0x238, "Data2\\Item\\",        "\xBD\xBA\xC5\xC0\xBD\xBA.smd");

        // Bows (0x210-0x220)
        OpenModel((int)MODEL_BOW, "Data2\\Item\\Bow\\", "bow01.smd");
        OpenModel((int)0x211, "Data2\\Item\\Bow\\", "bow02.smd");
        OpenModel((int)0x212, "Data2\\Item\\Bow\\", "bow03.smd");
        OpenModel((int)0x213, "Data2\\Item\\Bow\\", "bow04.smd");
        OpenModel((int)0x214, "Data2\\Item\\Bow\\", "bow05.smd");
        OpenModel((int)0x215, "Data2\\Item\\Bow\\", "bow06.smd");
        OpenModel((int)0x216, "Data2\\Item\\",      "\xBD\xBA\xC5\xC0\xBD\xBA.smd"); // arrows(?)
        OpenModel((int)0x218, "Data2\\Item\\Bow\\", "crossbow01.smd");
        OpenModel((int)0x219, "Data2\\Item\\Bow\\", "crossbow02.smd");
        OpenModel((int)0x21a, "Data2\\Item\\Bow\\", "crossbow03.smd");
        OpenModel((int)0x21b, "Data2\\Item\\Bow\\", "crossbow04.smd");
        OpenModel((int)0x21c, "Data2\\Item\\Bow\\", "crossbow05.smd");
        OpenModel((int)0x21d, "Data2\\Item\\Bow\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x21e, "Data2\\Item\\Bow\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x217, "Data2\\Item\\Bow\\", "\xBD\xBA\xC5\xC0.smd"); // arrows
        OpenModel((int)0x21f, "Data2\\Item\\Bow\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x220, "Data2\\Item\\",      "\xBD\xBA\xC5\xC0.smd");

        // Helper items (familiars: fairy, satan, etc.)
        OpenModel((int)MODEL_HELPER_ANGEL, "Data2\\Item\\Helper\\", "fairy.smd");
        OpenModel((int)MODEL_HELPER_IMP, "Data2\\Item\\Helper\\", "satan.smd");
        OpenModel((int)MODEL_HELPER_UNIRIA, "Data2\\Item\\Helper\\", "\xBD\xBA\xC5\xC0.smd");

        // Rings (0x338-0x339)
        for (int i = 0x338; i-0x338 < 2; i++)
            OpenModels((int)i, "Data2\\Item\\Helper\\Ring", i - 0x337);

        // Necklaces (0x33c-0x33d)
        for (int i = 0x33c; i-0x33c < 2; i++)
            OpenModels((int)i, "Data2\\Item\\Helper\\Necklace", i - 0x33b);

        // Potions / consumables (0x350-0x360+)
        OpenModel((int)MODEL_POTION, "Data2\\Item\\Etc\\", "Apple.smd");
        for (int i = 0x351; (int)(i-0xd4) < 3; i++)
            OpenModels((int)i, "Data2\\Item\\Etc\\Red_", (int)(i-0xd4));
        for (int i = 0x354; i-0x354 < 3; i++)
            OpenModels((int)i, "Data2\\Item\\Etc\\Blue_", i-0x353);
        OpenModel((int)0x358, "Data2\\Item\\Etc\\", "Green_01.smd");
        OpenModel((int)0x359, "Data2\\Item\\Etc\\", "Bottle.smd");
        OpenModel((int)0x35a, "Data2\\Item\\Etc\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x35b, "Data2\\Item\\Etc\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x35c, "Data2\\Item\\Etc\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x3b7, "Data2\\Item\\Etc\\", "star.smd");
        OpenModel((int)0x3bb, "Data2\\Item\\Etc\\", "medal.smd");
        OpenModel((int)0x3bc, "Data2\\Item\\Etc\\", "goldmedal.smd");
        OpenModel((int)0x3bd, "Data2\\Item\\Etc\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x3b8, "Data2\\Item\\Etc\\", "poket.smd");
        OpenModel((int)0x3b9, "Data2\\Item\\Etc\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x3ba, "Data2\\Item\\Helper\\", "olive.smd");
        OpenModel((int)0x3b3, "Data2\\Item\\Etc\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x3b4, "Data2\\Item\\",      "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x35d, "Data2\\Item\\Etc\\", "blue.smd");
        OpenModel((int)0x35e, "Data2\\Item\\Etc\\", "red.smd");
        OpenModel((int)0x35f, "Data2\\Item\\Etc\\", "Gold.smd");
        OpenModel((int)0x360, "Data2\\Item\\",      "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x361, "Data2\\Item\\Etc\\", "devileye.smd");
        OpenModel((int)0x362, "Data2\\Item\\Etc\\", "devilkey.smd");
        OpenModel((int)0x363, "Data2\\Item\\Etc\\", "devilinvitation.smd");
        OpenModel((int)0x364, "Data2\\Item\\Etc\\", "loveb.smd");

        // Wings (0x310-0x313)
        OpenModel((int)MODEL_WING_ELF, "Data2\\Item\\Wing\\", "elfin_wing.smd");
        OpenModel((int)MODEL_WING_HEAVEN, "Data2\\Item\\Wing\\", "angel.smd");
        OpenModel((int)MODEL_WING_SATAN, "Data2\\Item\\Wing\\", "devil.smd");
        OpenModel((int)MODEL_WING_SPIRITS, "Data2\\Item\\Wing\\", "elfin_wing2.smd");

        // Gem / pearls (0x317-0x323, excluding 0x31f)
        for (int i = 0x317; i-0x317 < 0xd; i++) {
            if (i != 0x31f)
                OpenModels((int)i, "Data2\\Item\\Etc\\pearl", 1);
        }
        OpenModel((int)0x31f, "Data2\\Item\\", "\xBD\xBA\xC5\xC0.smd");

    }

    // ── BMD compressed asset loads (always run) ───────────────────────────────
    // Bounds de IDA (0x005079D0 OpenItems): `i-start<N`.  Ojo: el decompile de
    // Ghidra los mostraba como `i-(start-1)<N`, que pierde el ultimo indice.
    //
    // Swords (0x190-0x1a0) — 17 iter (400-416)
    for (int i = MODEL_SWORD; i-MODEL_SWORD < 17; i++)
        AccessModel(i, "Data\\Item\\", "Sword", i - 399);

    if (g_tex_ext_mode == '\0') {
        OpenModel((int)0x1a1, "Data2\\Item\\Sword\\", "DarkBreaker.smd");
        OpenModel((int)0x1a2, "Data2\\Item\\Sword\\", "ThunderBlade.smd");
    }
    AccessModel(0x1a1, "Data\\Item\\", "Sword", 0x12);
    AccessModel(0x1a2, "Data\\Item\\", "Sword", 0x13);

    if (g_tex_ext_mode == '\0')
        OpenModel((int)0x1a3, "Data2\\Item\\Sword\\", "UniqueSword.smd");
    AccessModel(0x1a3, "Data\\Item\\", "Sword", 0x14);
    g_tex_ext_mode = '\x01';

    AccessModel(0x1af, "Data\\Item\\", "Sword", 0x20);

    // Axes BMD (0x1b0-0x1b8) — 9 iter (432-440)
    for (int i = MODEL_AXE; i-MODEL_AXE < 9; i++)
        AccessModel(i, "Data\\Item\\", "Axe", i - 0x1af);

    // Maces BMD (0x1d0-0x1d6) — 7 iter (464-470)
    for (int i = MODEL_MACE; i-MODEL_MACE < 7; i++)
        AccessModel(i, "Data\\Item\\", "Mace", i - 0x1cf);
    AccessModel(0x1d7, "Data\\Item\\", "Mace", 8);

    // Spears BMD (0x1f0-0x1f9) — 10 iter (496-505)  ← DK weapon=505 vivía aquí
    for (int i = MODEL_SPEAR; i-MODEL_SPEAR < 10; i++)
        AccessModel(i, "Data\\Item\\", "Spear", i - 0x1ef);
    AccessModel(0x1fa, "Data\\Item\\", "Spear", 0xb);

    // Shields BMD (0x250-0x260) — 15 iter (592-606)
    for (int i = MODEL_SHIELD; i-MODEL_SHIELD < 15; i++)
        AccessModel(i, "Data\\Item\\", "Shield", i - 0x24f);
    AccessModel(0x25f, "Data\\Item\\", "Shield", 0x10);
    AccessModel(0x260, "Data\\Item\\", "Shield", 0x11);

    // Staffs BMD (0x230-0x238) — 9 iter (560-568)  ← SM weapon=568 vivía aquí
    for (int i = MODEL_STAFF; i-MODEL_STAFF < 9; i++)
        AccessModel(i, "Data\\Item\\", "Staff", i - 0x22f);

    if (g_tex_ext_mode == '\0')
        OpenModel((int)0x239, "Data2\\Item\\Staff\\", "SpiritStaff.smd");
    AccessModel(0x239, "Data\\Item\\", "Staff", 10);

    if (g_tex_ext_mode == '\0')
        OpenModel((int)0x23a, "Data2\\Item\\Staff\\", "UniqueStaff.smd");
    AccessModel(0x23a, "Data\\Item\\", "Staff", 0xb);
    g_tex_ext_mode = '\x01';

    // Bows BMD (0x210-0x216) — 7 iter (528-534)
    for (int i = MODEL_BOW; i-MODEL_BOW < 7; i++)
        AccessModel(i, "Data\\Item\\", "Bow", i - 0x20f);

    // Crossbows BMD (0x218-0x21e) — 7 iter (536-542)
    for (int i = 0x218; i-0x218 < 7; i++)
        AccessModel(i, "Data\\Item\\", "CrossBow", i - 0x217);

    AccessModel(0x217, "Data\\Item\\", "Arrows",   1);
    AccessModel(0x21f, "Data\\Item\\", "Arrows",   2);
    AccessModel(0x220, "Data\\Item\\", "CrossBow", 0x11);

    if (g_tex_ext_mode == '\0')
        OpenModel((int)0x221, "Data2\\Item\\Bow\\", "\xBD\xBA\xC5\xC0.smd");
    AccessModel(0x221, "Data\\Item\\", "Bow", 0x12);

    if (g_tex_ext_mode == '\0')
        OpenModel((int)0x222, "Data2\\Item\\Bow\\", "UniqueBow.smd");
    AccessModel(0x222, "Data\\Item\\", "Bow", 0x13);
    g_tex_ext_mode = '\x01';

    // Helpers BMD (familiars 0x330-0x332) — 3 iter (816-818)
    for (int i = MODEL_HELPER_ANGEL; i-MODEL_HELPER_ANGEL < 3; i++)
        AccessModel(i, "Data\\Player\\", "Helper", i - 0x32f);

    // Rings BMD — 2 iter (824-825)
    for (int i = 0x338; i-0x338 < 2; i++)
        AccessModel(i, "Data\\Item\\", "Ring", i - 0x337);
    AccessModel(0x33a, "Data\\Item\\", "Ring", 1);

    // Necklaces BMD — 2 iter (828-829)
    for (int i = 0x33c; i-0x33c < 2; i++)
        AccessModel(i, "Data\\Item\\", "Necklace", i - 0x33b);

    if (g_tex_ext_mode == '\0')
        OpenModel((int)MODEL_HELPER_DINORANT, "Data2\\Item\\Helper\\", "\xBD\xBA\xC5\xC0.smd");
    AccessModel(MODEL_HELPER_DINORANT, "Data\\Player\\", "Helper", 4);

    // Potions / consumables BMD (0x350-0x356)
    for (int i = MODEL_POTION; i-0x34f <= 7; i++)
        AccessModel(i, "Data\\Item\\", "Potion", i - 0x34f);

    AccessModel(0x358, "Data\\Item\\", "Antidote", 1);
    AccessModel(0x359, "Data\\Item\\", "Beer",     1);
    AccessModel(0x35a, "Data\\Item\\", "Scroll",   1);
    AccessModel(0x35b, "Data\\Item\\", "MagicBox", 1);
    AccessModel(0x35c, "Data\\Item\\", "Event",    1);

    // Jewels (0x35d-0x35e)
    for (int i = 0x35d; i-0x35d < 2; i++)
        AccessModel(i, "Data\\Item\\", "Jewel", i - 0x35c);

    AccessModelWithTextures(MODEL_POTION + 13, (char*)"Data\\Item\\", (char*)"Jewel", 1);
    AccessModelWithTextures(MODEL_POTION + 14, (char*)"Data\\Item\\", (char*)"Jewel", 2);
    OpenTexture(MODEL_POTION + 13, (void*)"Item\\", 0x2600, true);
    OpenTexture(MODEL_POTION + 14, (void*)"Item\\", 0x2600, true);

    AccessModel(0x35f, "Data\\Item\\", "Gold",  1);
    AccessModel(0x360, "Data\\Item\\", "Jewel", 3);

    // Devil items (0x361-0x363)
    for (int i = 0; i < 3; i++)
        AccessModel(i + 0x361, "Data\\Item\\", "Devil", i);

    AccessModel(0x364, "Data\\Item\\", "Drink",   0);
    AccessModel(0x365, "Data\\Item\\", "ConChip", 0);
    AccessModel(0x3b7, "Data\\Item\\", "MagicBox", 2);
    AccessModel(0x3b9, "Data\\Item\\", "MagicBox", 5);
    AccessModel(0x3ba, "Data\\Item\\", "Beer",     2);
    AccessModel(0x3bb, "Data\\Item\\", "MagicBox", 6);
    AccessModel(0x3bc, "Data\\Item\\", "MagicBox", 7);
    AccessModel(0x3bd, "Data\\Item\\", "MagicBox", 8);
    AccessModel(0x3b8, "Data\\Item\\", "MagicBox", 4);
    AccessModel(0x3b3, "Data\\Item\\", "Event",    2);
    AccessModel(0x3b4, "Data\\Item\\", "Event",    3);

    // Blood Castle event items (Korean SMD)
    if (g_tex_ext_mode == '\0') {
        OpenModel((int)0x340, "Data2\\Item\\Etc\\", "AngelScroll.smd");
        OpenModel((int)0x341, "Data2\\Item\\Etc\\", "BloodBone.smd");
        OpenModel((int)0x342, "Data2\\Item\\Etc\\", "InvisibleCloak.smd");
        OpenModel((int)0x3be, "Data2\\Item\\Etc\\", "BloodStone.smd");
    }
    // BloodCastle items BMD (0x340-0x342 + 0x3be mapped to 0-3)
    for (int i = 0; i < 4; i++) {
        int slot = (i < 3) ? (i + 0x340) : (i + 0x3bb);
        AccessModel(slot, "Data\\Item\\", "EventBloodCastle", i);
    }

    g_tex_ext_mode = '\x01';

    // Quest items (0x367-0x36a)
    for (int i = 0; i < 4; i++)
        AccessModel(i + 0x367, "Data\\Item\\", "Quest", i);

    // Extra ETC items (Korean SMD)
    if (g_tex_ext_mode == '\0') {
        OpenModel((int)0x366, "Data2\\Item\\ETC\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x33e, "Data2\\Item\\ETC\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)0x33f, "Data2\\Item\\ETC\\", "\xBD\xBA\xC5\xC0.smd");
    }
    AccessModel(0x366, "Data\\Item\\", "jewel", 0x16);
    // IDA 0x5079D0 L203-209:
    //   v30 = 830; do { AccessModelWithTextures(v30, ..., "Quest", v30 - 826); ++v30; }
    //   while (v30 - 830 < 2);      // -> 830 (Quest04) y 831 (Quest05)
    for (int i = 0x33e; i-0x33e < 2; i++)
        AccessModel(i, "Data\\Item\\", "Quest", i - 0x33a);

    // Wings BMD (0x310-0x312)
    // IDA 0x005079D0 L216: `while (v31 - 784 < 3)` con v31=784 → 3 iteraciones.
    for (int i = MODEL_WING_ELF; i-MODEL_WING_ELF < 3; i++)
        AccessModel(i, "Data\\Item\\", "Wing", i - 0x30f);

    // Wings SMD (Korean)
    if (g_tex_ext_mode == '\0') {
        OpenModel((int)MODEL_WING_SPIRITS, "Data2\\Item\\Wing\\", "elfin_wing2.smd");
        OpenModel((int)MODEL_WING_SOUL, "Data2\\Item\\Wing\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)MODEL_WING_DRAGON, "Data2\\Item\\Wing\\", "\xBD\xBA\xC5\xC0.smd");
        OpenModel((int)MODEL_WING_DARKNESS, "Data2\\Item\\Wing\\", "\xBD\xBA\xC5\xC0.smd");
    }

    // Wings BMD extended (0x313-0x316) — Wing04..Wing07
    // IDA L224: `while (v32 - 787 < 4)` con v32=787 → 4 iteraciones.
    for (int i = MODEL_WING_SPIRITS; i-MODEL_WING_SPIRITS < 4; i++)
        AccessModel(i, "Data\\Item\\", "Wing", i - 0x30f);

    g_tex_ext_mode = 1;

    // Gem slots (0x317-0x322, skip 0x31f=9)
    for (int i = 1; i <= 0xd; i++) {
        if (i != 9)
            AccessModel(i + 0x316, "Data\\Item\\", "Gem", i);
    }

    g_tex_ext_mode = 1;

    AccessModel(799, "Data\\Item\\", "Jewel", 0xf);

    // Magic books BMD (Book01..Book16 / models 0x370..0x37f).
    // IDA OpenItems loads the inclusive range; stopping before 0x37f leaves
    // Book16 unloaded, which is Soul Barrier (type 495/model 895).
    for (int i = MODEL_ETC; i <= 0x37f; i++)
        AccessModel(i, "Data\\Item\\", "Book", i - 0x36f);

    // NoneBlendMesh flags.
    // Marca el mesh del FILO (emisivo) de estas armas como NoneBlendMesh=1 (mesh+0),
    // que BMD_DrawMesh saltea en el path chrome/oil/blur (línea "if (*pcVar1) return").
    // Efecto: el glow +N chrome NO se pinta sobre el filo (que conserva su luz propia);
    // va al hilt/mango. Sin esto, el chrome cubría el filo → "barra dorada".
    //
    // Fiel a IDA OpenItems (0x005079D0 L245-249). Los offsets son BYTES dentro del
    // array de modelos (Models = ModelsBase, stride 0xBC, campo Meshs en +0x28), NO
    // direcciones absolutas ni índices ×4.
    // `Models + 0x16c68` = Model[496].Meshs; `+0x28` = mesh[1].
    //   0x16c68 = 496*0xBC+0x28 → Light Spear (MODEL_SPEAR)    mesh[1]
    //   0x12d40 = 410*0xBC+0x28 → Light Saber (MODEL_SWORD+10) mesh[1]
    //   0x19fd0 = 566*0xBC+0x28 → Staff+6                      mesh[2] (+0x50)
    //   0x15950 = 470*0xBC+0x28 → Mace+6                       mesh[1]
    //   0x2be38 = 956*0xBC+0x28 → Event+9                      mesh[1]
    {
        BYTE* m;
        m = AsModel(ModelsBase + BMD_STRIDE * 496)->Meshs; if (m) m[sizeof(ClothModelMesh) * 1] = 1;
        m = AsModel(ModelsBase + BMD_STRIDE * 410)->Meshs; if (m) m[sizeof(ClothModelMesh) * 1] = 1;
        m = AsModel(ModelsBase + BMD_STRIDE * 566)->Meshs; if (m) m[sizeof(ClothModelMesh) * 2] = 1;
        m = AsModel(ModelsBase + BMD_STRIDE * 470)->Meshs; if (m) m[sizeof(ClothModelMesh) * 1] = 1;
        m = AsModel(ModelsBase + BMD_STRIDE * 956)->Meshs; if (m) m[sizeof(ClothModelMesh) * 1] = 1;
    }
}

// IDA: OpenImages @ 0x0050eb80 — UI_LoadInterfaceTextures
// Loads UI interface textures (inventory slots, buttons, skill icons, money
// icons, trading UI, guild badge, etc.) into texture slots 0x22 and 0x104-0x12a.
// Despite the name, this loads inventory/UI interface textures, not skill
// particle effects (those are in Model_Misc.cpp).

// IDA: OpenImages
void __cdecl UI_LoadInterfaceTextures(void)
{
    OpenPNG("Interface\\Skill.jpg",          0x12a, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Back01.jpg",    0x104, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Back02.jpg",    0x105, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Cap.jpg",       0x107, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Upper.jpg",     0x108, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Lower.jpg",     0x109, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Weapon01.jpg",  0x10a, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Gloves.jpg",    0x10b, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Boots.jpg",     0x10c, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_NeckLace.jpg",  0x10d, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Ring.jpg",      0x10e, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Money.jpg",     0x10f, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Money_01.jpg",       0x110, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Money_02.jpg",       0x111, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Wing.jpg",      0x112, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Fairy.jpg",     0x113, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_Weapon02.jpg",  0x114, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Item_box.jpg",       0x115, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\InventoryBox2.jpg",  0x116, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\Trading_line.jpg",   0x117, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\exit_01.jpg",        0x118, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\exit_02.jpg",        0x119, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\buy_01.jpg",         0x11a, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\buy_02.jpg",         0x11b, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\sell_01.jpg",        0x11c, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\sell_02.jpg",        0x11d, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\repair_01.jpg",      0x11e, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\repair_02.jpg",      0x11f, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\level_01.jpg",       0x120, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\level_02.jpg",       0x121, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\level_02.jpg",       0x121, 0x2600, 0x2900, 0, '\x01'); // original has duplicate
    OpenPNG("Interface\\accept_box01.jpg",   0x122, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\accept_box02.jpg",   0x123, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\mix_button1.jpg",    0x124, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\mix_button2.jpg",    0x125, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\lock_01.jpg",        0x126, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\lock_02.jpg",        0x127, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\lock_03.jpg",        0x128, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\lock_04.jpg",        0x129, 0x2600, 0x2900, 0, '\x01');
    OpenPNG("Interface\\guild.tga",          0x22,  0x2600, 0x2900, 0, '\x01');
}
