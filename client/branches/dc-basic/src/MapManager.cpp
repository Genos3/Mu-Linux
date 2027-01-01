// MapManager.cpp — CMapManager. Ver MapManager.h.

#include "stdafx.h"
#include "Text.h"
#include "MapManager.h"
#include "SoundManager.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <vector>

CMapManager gMapManager;

namespace {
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
void MusicKey(char* out, size_t cap, const char* name)
{
    size_t n = 0;
    if (!out || cap < 1) return;
    for (const unsigned char* p = (const unsigned char*)(name ? name : ""); *p && n + 1 < cap; ++p)
        if (isalnum(*p)) out[n++] = (char)tolower(*p);
    out[n] = 0;
}

bool ValidMusicName(const char* name)
{
    const size_t length = name ? strlen(name) : 0;
    if (length == 0 || length > 27) return false;
    for (const char* p = name; *p; ++p)
        if (!isalnum((unsigned char)*p) && *p != '_' && *p != '-') return false;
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
    if (m_ServerMusic[map][0]) return m_ServerMusic[map];
    if (m_Maps[map].music) return m_Maps[map].music;
    DetectMusicFiles();
    return m_DetectedMusic[map][0] ? m_DetectedMusic[map] : nullptr;
}

// Busca una vez los mp3 de Data/Music que llevan el nombre de un mapa: el nombre
// exacto (Atlans.mp3), o con una letra o un número de variante
// (lost_tower_a.mp3).  Si hay varias variantes gana la primera en orden
// alfabético, como 5.2, que en Lost Tower sólo usa lost_tower_a.  Las que llevan
// una palabra después (devil_square_intro.mp3) no cuentan: son cortinas de un
// evento, no el tema del mapa.
#if defined(_WIN32) && !defined(__DREAMCAST__)
static int CmpMusicName(const void* a, const void* b) {
    return _stricmp((const char*)a, (const char*)b);
}
#endif

void CMapManager::DetectMusicFiles() const
{
    if (m_MusicDetected) return;
    m_MusicDetected = true;
    constexpr int kMaxMusicFiles = 256;
    char files[kMaxMusicFiles][260];
    int fileCount = 0;
#if defined(_WIN32) && !defined(__DREAMCAST__)
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA("Data/Music/*.mp3", &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fileCount >= kMaxMusicFiles) continue;
            snprintf(files[fileCount++], sizeof(files[0]), "%s", fd.cFileName);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    qsort(files, (size_t)fileCount, sizeof(files[0]), CmpMusicName);
#else
    // KOS no expone FindFirstFile: los nombres se resuelven por ruta exacta abajo.
#endif

    const int count = (int)(sizeof(kMusicFileNames) / sizeof(kMusicFileNames[0]));
    for (int map = 0; map < count && map < MaxMaps; ++map) {
        char want[128];
        MusicKey(want, sizeof(want), kMusicFileNames[map]);
        char exact[260] = {0};
        char variants[2][260] = {{0},{0}};
        int variantCount = 0;
        for (int i = 0; i < fileCount; ++i) {
            char base[260];
            snprintf(base, sizeof(base), "%s", files[i]);
            char* dot = strrchr(base, '.');
            if (dot) *dot = 0;
            char key[128];
            MusicKey(key, sizeof(key), base);
            const size_t wlen = strlen(want);
            if (strcmp(key, want) == 0 && !exact[0]) snprintf(exact, sizeof(exact), "%s", files[i]);
            else if (strlen(key) == wlen + 1 && strncmp(key, want, wlen) == 0 && variantCount < 2)
                snprintf(variants[variantCount++], sizeof(variants[0]), "%s", files[i]);
        }
        const char* found = exact[0] ? exact : (variantCount ? variants[0] : "");
        if (found[0]) snprintf(m_DetectedMusic[map], sizeof(m_DetectedMusic[map]), "%s%s", kMusicDir, found);
        if (!exact[0] && variantCount > 1)
            snprintf(m_DetectedSecond[map], sizeof(m_DetectedSecond[map]), "%s%s", kMusicDir, variants[1]);
    }
}

bool CMapManager::SetServerMusic(int map, const char* name)
{
    if (map < 0 || map >= MaxMaps || !ValidMusicName(name)) return false;
    snprintf(m_ServerMusic[map], sizeof(m_ServerMusic[map]), "%s%s.mp3", kMusicDir, name);
    return true;
}

void CMapManager::ClearServerMusic()
{
    for (int i = 0; i < MaxMaps; ++i) m_ServerMusic[i][0] = 0;
}

// Temas de una zona del mapa que reemplazan al del mapa (reglas del binario).
const char* CMapManager::SelectZoneMusic(int map) const
{
    if (map >= 0 && map < MaxMaps && m_ServerMusic[map][0]) return nullptr;
    if (map == kLorencia && HeroTile == kPubTile) return kMusicPub;
    if (map == kDevias && InDeviasCathedral())     return kMusicCathedral;
    if (map == kLostTower && InLostTowerUpperFloors()) {
        DetectMusicFiles();
        if (m_DetectedSecond[map][0]) return m_DetectedSecond[map];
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
    if (m_DetectedSecond[map][0] && Platform::TextCompareIgnoreCase(m_DetectedSecond[map], track) == 0) return true;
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
