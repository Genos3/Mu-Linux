// Sound.cpp — merged from Sound.cpp, SoundManager.cpp, Sound_DS3D.cpp, Sound_Queue.cpp, Music.cpp, EmoteSound.cpp.

#include "stdafx.h"
#include "IAudio.h"
#include "SoundManager.h"
#include "Text.h"
#include "IFileSystem.h"
#include "miniaudio.h"
#include <math.h>
#include <chrono>
#include "Gfx.h"
#include "ITimer.h"
#include "RenderInterpolation.h"
#include "UserSettings.h"
#include "EmoteSound.h"
#include "Model_CustomAnim.h"
#include "globals.h"
#include "functions.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// IDA: InitDirectSound (0x004044A0)
HRESULT __cdecl InitDirectSound(HWND window) {
    if (g_EnableSound) return S_OK;
    const HRESULT result = Platform::GetAudio().Initialize(window);
    if (FAILED(result)) return result;
    for (int slot = 0; slot < 420; ++slot) {
        MaxBufferChannel[slot] = 0;
        BufferChannel[slot] = 0;
        Enable3DSound[slot] = false;
        for (int channel = 0; channel < 4; ++channel) Object3DSound[slot][channel] = 0;
    }
    g_EnableSound = TRUE;
    return result;
}
// IDA: CreateStaticBuffer (0x00404650)
HRESULT __cdecl CreateStaticBuffer(int slot, const char* path, int channels, bool spatial) {
    return Platform::GetAudio().CreateBuffer(slot, path, channels, spatial);
}

// ============================================================================
// LoadWaveFile  @ 0x00404A10
// ============================================================================
// Top-level loader — guards, calls CreateStaticBuffer + FillBuffer, then
// records metadata. FillBuffer is a no-op in the shipped binary.
// ============================================================================
void __cdecl LoadWaveFile(int Buffer, const char* strFileName,
                          int MaxChannel, bool Enable)
{
    if (!g_EnableSound)               return;
    if (Buffer < 0)                   return;
    if (Buffer >= 420)                return;   // bounds check
    if (MaxBufferChannel[Buffer] > 0) return;   // already loaded

    if (!g_Enable3DSound) Enable = false;       // global 3D disable

    if (FAILED(CreateStaticBuffer(Buffer, strFileName, MaxChannel, Enable))) {
        return;
    }
    // FillBuffer (0x00404A00) would duplicate the buffer into channels [1..3]
    // for polyphony. The shipped binary has it as an empty stub returning 0,
    // so MaxChannel is effectively always 1 in practice.

    BufferChannel[Buffer]    = 0;
    MaxBufferChannel[Buffer] = MaxChannel;
    Enable3DSound[Buffer]    = Enable;
    strncpy(BufferName[Buffer], strFileName, 0x3F);
    BufferName[Buffer][0x3F] = 0;
    ++SoundLoadCount;

    // DESVIACION (DLL): volumen de efectos de Config.ini [Sound] SoundLevel.
    gSound.ApplySoundVolume(Buffer);
}


// ============================================================================
// LoadWaveFile @ 0x00404A10 (IDA: FUN_00404A10; name from 5.2).
// (Monster_Data, Model_Gates, stubs) which pass the 4th arg as char.
// Forwards to LoadWaveFile with bool cast.
// ============================================================================
void __cdecl LoadWaveFile(int Buffer, const char* strFileName,
                          int MaxChannel, char Enable)
{
    LoadWaveFile(Buffer, strFileName, MaxChannel, Enable != 0);
}

// SoundManager.cpp — CSound. Ver SoundManager.h.


#ifndef MU_MINIAUDIO_LINKED
#define MINIAUDIO_IMPLEMENTATION
#endif


extern "C" void DbgLogPublic(const char* msg);

CSound gSound;

namespace pc_m1_1 {
constexpr int kMaxLevel = 9;

// La música se decodifica desde un FILE* abierto con IFileSystem. Pasarle el
// nombre directo a miniaudio no servía en Linux: los nombres del binario traen
// barras invertidas y no respetan mayúsculas (Data\Music\Tarkan.mp3 vs tarkan.mp3), y
// sólo IFileSystem::Open resuelve las dos cosas.
struct MusicStream {
    FILE* file = nullptr;
    ma_decoder decoder;
};
ma_result ReadMusic(ma_decoder* decoder, void* out, size_t bytes, size_t* read)
{
    auto* stream = static_cast<MusicStream*>(decoder->pUserData);
    const size_t count = fread(out, 1, bytes, stream->file);
    if (read) *read = count;
    return count == 0 && bytes > 0 ? MA_AT_END : MA_SUCCESS;
}
ma_result SeekMusic(ma_decoder* decoder, ma_int64 offset, ma_seek_origin origin)
{
    auto* stream = static_cast<MusicStream*>(decoder->pUserData);
    const int whence = origin == ma_seek_origin_current ? SEEK_CUR : origin == ma_seek_origin_end ? SEEK_END : SEEK_SET;
    return fseek(stream->file, long(offset), whence) == 0 ? MA_SUCCESS : MA_ERROR;
}
}
using namespace pc_m1_1;

namespace pc_m1_2 {
constexpr int kEmoteVoices = 16;
struct EmoteVoice {
    MusicStream* stream = nullptr;
    ma_sound*    sound = nullptr;
    unsigned long long releaseAtMs = 0;
    bool fading = false;
};
EmoteVoice g_emoteVoices[kEmoteVoices];

void ReleaseVoice(EmoteVoice& v)
{
    v.fading = false;
    if (v.sound) { ma_sound_stop(v.sound); ma_sound_uninit(v.sound); delete v.sound; v.sound = nullptr; }
    if (v.stream) { ma_decoder_uninit(&v.stream->decoder); fclose(v.stream->file); delete v.stream; v.stream = nullptr; }
}
}
using namespace pc_m1_2;

int CSound::PlayEmoteSound(const char* fileName, float gain, bool loop)
{
    if (!fileName || !EnsureEngine()) return -1;
    int voice = -1;
    for (int i = 0; i < kEmoteVoices && voice < 0; ++i) {
        EmoteVoice& v = g_emoteVoices[i];
        if (v.sound && ma_sound_at_end(v.sound)) ReleaseVoice(v);   // termino sola
        if (!v.sound) voice = i;
    }
    if (voice < 0) return -1;

    auto* stream = new MusicStream;
    stream->file = Platform::GetFileSystem().Open(fileName, "rb");
    const ma_decoder_config config = ma_decoder_config_init_default();
    if (!stream->file || ma_decoder_init(ReadMusic, SeekMusic, stream, &config, &stream->decoder) != MA_SUCCESS) {
        if (stream->file) fclose(stream->file);
        delete stream;
        return -1;
    }
    ma_sound* sound = new ma_sound;
    if (ma_sound_init_from_data_source(static_cast<ma_engine*>(m_Engine), &stream->decoder,
                                       MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, sound) != MA_SUCCESS) {
        delete sound;
        ma_decoder_uninit(&stream->decoder);
        fclose(stream->file);
        delete stream;
        return -1;
    }
    g_emoteVoices[voice].stream = stream;
    g_emoteVoices[voice].sound = sound;
    ma_sound_set_looping(sound, loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_volume(sound, gain * LevelToGain(m_SoundLevel));
    ma_sound_start(sound);
    return voice;
}

void CSound::SetEmoteSoundGain(int voice, float gain)
{
    if (voice < 0 || voice >= kEmoteVoices || !g_emoteVoices[voice].sound) return;
    ma_sound_set_volume(g_emoteVoices[voice].sound, gain * LevelToGain(m_SoundLevel));
}

void CSound::FadeOutEmoteSound(int voice, int ms)
{
    if (voice < 0 || voice >= kEmoteVoices || !g_emoteVoices[voice].sound) return;
    EmoteVoice& v = g_emoteVoices[voice];
    if (v.fading) return;
    ma_sound_set_fade_in_milliseconds(v.sound, -1.0f, 0.0f, (ma_uint64)ms);
    v.fading = true;
    v.releaseAtMs = GetTickCount64() + (unsigned long long)(ms + 50);
}

void CSound::UpdateEmoteSounds()
{
    const unsigned long long now = GetTickCount64();
    for (int i = 0; i < kEmoteVoices; ++i) {
        EmoteVoice& v = g_emoteVoices[i];
        if (v.sound && ((v.fading && now >= v.releaseAtMs) || ma_sound_at_end(v.sound))) ReleaseVoice(v);
    }
}

void CSound::StopEmoteSound(int voice)
{
    if (voice < 0 || voice >= kEmoteVoices) return;
    ReleaseVoice(g_emoteVoices[voice]);
}

float CSound::EmoteSoundLength(int voice)
{
    if (voice < 0 || voice >= kEmoteVoices || !g_emoteVoices[voice].sound) return 0.0f;
    float length = 0.0f;
    if (ma_sound_get_length_in_seconds(g_emoteVoices[voice].sound, &length) != MA_SUCCESS) return 0.0f;
    return length;
}

bool CSound::IsEmoteSoundPlaying(int voice)
{
    return voice >= 0 && voice < kEmoteVoices && g_emoteVoices[voice].sound &&
           !ma_sound_at_end(g_emoteVoices[voice].sound);
}

long CSound::LevelToDirectSound(int level)
{
    // Fórmula del DLL (CSound::UpdateSoundVolumeLevel): 0 es mudo y cada nivel
    // suma 6,25 dB hasta llegar a 0 dB (sin atenuación) en el 9.
    if (level <= 0) return -10000;
    long vol = 625 * (level - 1) - 5000;
    return vol > 0 ? 0 : vol;
}

float CSound::LevelToGain(int level)
{
    // La misma curva que LevelToDirectSound, en ganancia lineal.
    if (level <= 0) return 0.0f;
    const double db = (625.0 * (level - 1) - 5000.0) / 100.0;
    return (float)pow(10.0, db / 20.0);
}

void CSound::SetLevels(int soundLevel, int musicLevel)
{
    auto clamp = [](int level) {
        if (level < 0) return kMaxLevel;
        return level > kMaxLevel ? kMaxLevel : level;
    };
    m_SoundLevel = clamp(soundLevel);
    m_MusicLevel = clamp(musicLevel);

    for (int buffer = 0; buffer < 420; ++buffer)
        ApplySoundVolume(buffer);
    if (m_Music)
        ma_sound_set_volume(static_cast<ma_sound*>(m_Music), LevelToGain(m_MusicLevel));
}

void CSound::ApplySoundVolume(int buffer)
{
    if (!g_EnableSound || buffer < 0 || buffer >= 420) return;
    for (int channel = 0; channel < 4; ++channel) {
        Platform::GetAudio().SetVolume(buffer, channel, LevelToDirectSound(m_SoundLevel));
    }
}

bool CSound::EnsureEngine()
{
    if (m_Engine) return true;

    ma_engine* engine = new ma_engine;
    if (ma_engine_init(nullptr, engine) != MA_SUCCESS) {
        delete engine;
        DbgLogPublic("Music: no se pudo iniciar miniaudio");
        return false;
    }
    m_Engine = engine;
    return true;
}

bool CSound::PlayMusic(const char* fileName)
{
    StopMusic();
    if (!fileName || !EnsureEngine()) return false;

    // Streaming: el archivo se decodifica de a poco, sin cargarlo entero.
    auto* stream = new MusicStream;
    stream->file = Platform::GetFileSystem().Open(fileName, "rb");
    const ma_decoder_config config = ma_decoder_config_init_default();
    if (!stream->file || ma_decoder_init(ReadMusic, SeekMusic, stream, &config, &stream->decoder) != MA_SUCCESS) {
        if (stream->file) fclose(stream->file);
        delete stream;
        return false;
    }
    ma_sound* sound = new ma_sound;
    if (ma_sound_init_from_data_source(static_cast<ma_engine*>(m_Engine), &stream->decoder,
                                       MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, sound) != MA_SUCCESS) {
        delete sound;
        ma_decoder_uninit(&stream->decoder);
        fclose(stream->file);
        delete stream;
        return false;
    }
    m_MusicStream = stream;
    ma_sound_set_volume(sound, LevelToGain(m_MusicLevel));
    ma_sound_start(sound);
    m_Music = sound;

    char line[300];
    Platform::TextFormat(line, "Music: %s", fileName);
    DbgLogPublic(line);
    return true;
}

void CSound::StopMusic()
{
    if (!m_Music) return;
    ma_sound* sound = static_cast<ma_sound*>(m_Music);
    ma_sound_stop(sound);
    ma_sound_uninit(sound);
    delete sound;
    m_Music = nullptr;
    if (auto* stream = static_cast<MusicStream*>(m_MusicStream)) {
        ma_decoder_uninit(&stream->decoder);
        fclose(stream->file);
        delete stream;
        m_MusicStream = nullptr;
    }
}

void CSound::SetMusicStoppedByUser(bool stopped)
{
    m_UserStopped = stopped;
    if (stopped) StopMusic();
}

void CSound::Shutdown()
{
    StopMusic();
    for (auto& v : g_emoteVoices) ReleaseVoice(v);
    if (m_Engine) {
        ma_engine* engine = static_cast<ma_engine*>(m_Engine);
        ma_engine_uninit(engine);
        delete engine;
        m_Engine = nullptr;
    }
}

// Sound_DS3D.cpp
// DirectSound8 playback + per-frame 3D positional update.
//
// PlayBuffer        @ 0x00404BC0 — start playback on a loaded slot (also PlayBuffer)
// Sound_UpdatePos   @ 0x00404CD0 — per-frame 3D listener-relative SetPosition
// SetHall           @ 0x00404BB0 — stub in original (returns 1)
//
// State lives in globals.cpp. See src/Sound.cpp for the loader side.





// ============================================================================
// SetHall @ 0x00404BB0 — empty stub in the shipped binary (returns 1).
// Originally intended to apply a reverb/environment preset via IKsPropertySet
// (EAX), but the final release left this as a no-op.
// ============================================================================



// ============================================================================
// PlayBuffer / PlayBuffer  @ 0x00404BC0
// ============================================================================
// Plays the secondary buffer for slot [Buffer][BufferChannel[Buffer]].
//   Buffer  — sound ID (the same index passed to LoadWaveFile).
//   Object  — entity pointer (3D positional anchor), stored for per-frame update.
//   bLooped — non-zero → DSBPLAY_LOOPING.
//
// Returns S_OK (0) on success, or the HRESULT from Play on failure. Matches
// IDA 00404BC0_PlayBuffer.c semantics (including the channel-wrap reset).
// ============================================================================
// IDA: PlayBuffer (0x00404BC0)
HRESULT __cdecl PlayBuffer(int Buffer, const OBJECT* Object, BOOL bLooped)
{
    if (!g_EnableSound || Buffer < 0 || Buffer >= 420) return S_OK;
    if (BufferChannel[Buffer] < 0 || BufferChannel[Buffer] >= 4) BufferChannel[Buffer] = 0;
    const HRESULT result = Platform::GetAudio().Play(Buffer, BufferChannel[Buffer], bLooped != 0);
    if (FAILED(result)) return result;
    if (Enable3DSound[Buffer]) Object3DSound[Buffer][BufferChannel[Buffer]] = Object;
    // IDA: PlayBuffer (0x00404BC0), sólo wrap: FillBuffer no crea canales adicionales.
    if (BufferChannel[Buffer] >= MaxBufferChannel[Buffer]) BufferChannel[Buffer] = 0;
    return S_OK;
}



// ============================================================================
// Sound_UpdatePositions @ 0x00404CD0
// ============================================================================
// Builds a rotation matrix from the player's yaw, then for each active 3D
// sound slot, computes the listener-space XZ offset from the bound entity,
// scales by the DS3D unit conversion, and calls SetPosition on each active
// 3D buffer.
//
// Requires: g_EnableSound AND g_Enable3DSound both true, plus at least one
// slot with Enable3DSound[i] && MaxBufferChannel[i] > 0 (i.e. a 3D sound is
// loaded and playing).
// ============================================================================
// Matrix_BuildFromEuler (EulerToMatrix3x4) and Vector_Rotate (Vec3_TransformByMatrix)
// are declared in functions.h with the canonical signatures.

// IDA: FUN_00404CD0
void Sound_Update3DPositions(void)
{
    if (!g_EnableSound || !g_Enable3DSound) return;

    float eulerAngles[3];
    float rotMatrix[12];
    eulerAngles[0] = 0.0f;
    eulerAngles[1] = 0.0f;
    eulerAngles[2] = Ff(LegacyCameraAngle2);      // player yaw (CameraAngle[2] bits)
    Matrix_BuildFromEuler(eulerAngles, rotMatrix);

    const float unitScale = 0.004f;  // world→DS3D unit conversion

    for (int slot = 0; slot < 420; ++slot) {
        if (!Enable3DSound[slot])          continue;
        if (MaxBufferChannel[slot] <= 0)   continue;

        for (int ch = 0; ch < MaxBufferChannel[slot]; ++ch) {
            const OBJECT* entityPtr = Object3DSound[slot][ch];
            if (entityPtr == 0) continue;

            // Player world pos (Hero) minus entity world pos.
            float offset[3];
            offset[0] = *(float*)(Hero + 0x10) - entityPtr->Position[0];
            offset[1] = *(float*)(Hero + 0x14) - entityPtr->Position[1];
            offset[2] = *(float*)(Hero + 0x18) - entityPtr->Position[2];

            // Rotate into listener space.
            Vector_Rotate(offset, rotMatrix, offset);
            offset[0] *= unitScale;
            offset[1] *= unitScale;
            offset[2] *= unitScale;

            // IDA: Set3DSoundPosition (0x00404CD0): XY rotado pasa a XZ del audio, altura cero.
            Platform::GetAudio().SetPosition(slot, ch, -offset[0], 0.0f, -offset[1]);
        }
    }
}



// Sound_StopBuffer @ 0x00404C60 — stop a slot's currently-playing channel.
// For non-zero Buffer, also rewind to position 0. Uses g_lpDSBuffer[Buffer][0]
// (only channel 0 is populated in this binary's pipeline — FillBuffer is a no-op).
// IDA: FUN_00404C60
void __cdecl Sound_StopBuffer(int Buffer) { if (g_EnableSound && Buffer >= 0) Platform::GetAudio().Stop(Buffer); }

// waveIO__dtor @ 0x00404E40 — CWaveFile ~dtor (calls waveIO__CloseWaveFile)


// IDA signature is __thiscall(this); function.h decl is __stdcall(void).
// No live callers in our build (vtable dispatch via CErrorReport disabled),
// El logger activo del cliente es debug.log.
void __stdcall CErrorReport_RotateLog(void) {
    // No-op — CErrorReport vtable not yet active.
}

// CErrorReport::WriteDebugInfoStr @ 0x00405500 (IDA: CErrorReport__WriteDebugInfoStr).
// (declared in Ghidra as CErrorReport::WriteDebugInfoStr — writes debug string)
// This is a thin wrapper that calls CErrorReport__Write; implementation is in the
// vtable dispatch. We stub it as a pass-through.
void __cdecl CErrorReport_WriteDebugInfoStr(DWORD This, char *fmt) {
    CErrorReport__Write(This, fmt);
}

// IDA: CErrorReport::Write (0x00405540)
void __cdecl CErrorReport_Write(void*,const char*,...)            {} // debug log — kept as stub

// CErrorReport::WriteLogBegin @ 0x00405590 (IDA: CErrorReport__WriteLogBegin).
void __fastcall CErrorReport_WriteLogBegin(DWORD This) {
    CErrorReport__Write(This, (char *)"========Log Begin========");
}

// CErrorReport::WriteCurrentTime @ 0x004055A0 (IDA: FUN_004055A0).
// Logs current local date/time via CErrorReport_Write (debug log sink at ErrorReportCtx).
// If param_1 != 0, logs an additional data block from DebugLogDataBlock.
void CErrorReport_WriteCurrentTime(int param_1) {
    const auto local_10 = Platform::GetTimer().LocalTime();
    CErrorReport_Write(&ErrorReportCtx, "%4d %02d %02d %02d %02d"); // date+time format
    if (param_1 != 0) {
        CErrorReport_Write(&ErrorReportCtx, DebugLogDataBlock);
    }
}

// CErrorReport::WriteSystemInfo @ 0x00405620 (IDA: CErrorReport__WriteSystemInfo).
// Logs OS name, CPU name, RAM (MB), DirectX version to error report.
// si points to 264-byte SystemInfo struct: si[0..127]=CPU, si[128..255]=OS, si[256..259]=RAMbytes, si[260..]=DirectX.
void __fastcall CErrorReport_WriteSystemInfo(void* This_v, void* /*edx*/, void* si_v) {
    intptr_t This = (intptr_t)This_v;
    intptr_t si   = (intptr_t)si_v;
    CErrorReport__Write(This, (char*)"<System information>\r\n");
    CErrorReport__Write(This, (char*)"OS \t\t\t: %s\r\n", (const char*)(si + 128));
    CErrorReport__Write(This, (char*)"CPU \t\t\t: %s\r\n", (const char*)si);
    CErrorReport__Write(This, (char*)"RAM \t\t\t: %dMB\r\n", *(DWORD*)(si + 256) / 1024 / 1024 + 1);
    CErrorReport__Write(This, (char*)"\r\n");  // Separator
    CErrorReport__Write(This, (char*)"Direct-X \t\t: %s\r\n", (const char*)(si + 260));
}

// CErrorReport::WriteOpenGLInfo @ 0x004056B0 (IDA: FUN_004056B0).
// Logs GL vendor/renderer/version + max texture size + max viewport.
void __fastcall CErrorReport_WriteOpenGLInfo(void* This_v) {
    intptr_t This = (intptr_t)This_v;
    int maxTex = 0;
    int maxView[2] = {0, 0};
    CErrorReport__Write(This, (char*)"<OpenGL information>\r\n");
    const char* s;
    s = Gfx::GetDeviceInfo(Gfx::DeviceInfo::Vendor);
    CErrorReport__Write(This, (char*)"Vendor \t\t\t: %s\r\n", s ? s : "(null)");
    s = Gfx::GetDeviceInfo(Gfx::DeviceInfo::Renderer);
    CErrorReport__Write(This, (char*)"Render \t\t\t: %s\r\n", s ? s : "(null)");
    s = Gfx::GetDeviceInfo(Gfx::DeviceInfo::Version);
    CErrorReport__Write(This, (char*)"Version \t\t: %s\r\n", s ? s : "(null)");
    maxTex = Gfx::MaxTextureSize();
    CErrorReport__Write(This, (char*)"Max texture size \t: %d\r\n", maxTex);
    Gfx::MaxViewportDims(maxView);
    CErrorReport__Write(This, (char*)"Max viewport \t\t: %d x %d\r\n", maxView[0], maxView[1]);
}

// Sound_Queue.cpp
// Render_DrawSpritePool @ 0x00479730
//
// Pese al nombre del archivo, acá no hay sonido: son RenderSprites
// (Render_DrawSpritePool) y RenderSprite (Render_DrawSprite), que recorren y
// dibujan el pool de sprites en EffectPoolArray (kSpritePoolSize slots, IDA: 1002;
// +0 flag activo, +4 modo de blend), más los timers de avisos y de chat.


// Sprites stay in EffectPoolArray across render-only frames: the renderer no
// longer consumes them (the original client drew once per simulation tick, so
// it could afford to clear on draw). Clear stale slots once at the start of
// each simulation step instead. This removes the 435 KB simulationSprites
// snapshot that existed only to bridge 25 fps SIM to 60 fps render.
void Sprite_ClearStep() {
    for (int i = 0; i < kSpritePoolSize; ++i) EffectPoolArray[i * OBJECT_STRIDE] = 0;
}

// Render_DrawSpritePool = RenderSprites. Recorre el effect pool
// y por cada slot activo:
//   - dispatch GL state según blend mode en +4 (GL_SetBlendAdditive/90/80)
//   - llama Render_DrawSprite (RenderSprite) para dibujar el quad
//   - clear active flag
// Es la función que dibuja todos los sprites/glows/sparkles del pool (glow +9
// set, wing FX, weapon FX, particles, etc.). Itera los kSpritePoolSize slots por índice.
// IDA: RenderSprites
extern "C" void DbgLogPublic(const char* msg);
void __cdecl Render_DrawSpritePool(void)
{
    char *pcVar2 = EffectPoolArray;
    for (int i = 0; i < kSpritePoolSize; ++i, pcVar2 += OBJECT_STRIDE) {
        if (*pcVar2 != '\0') {
            int blend = *(int*)(pcVar2 + 4);
            if      (blend == 0) GL_SetBlendAdditive();
            else if (blend == 1) GL_SetBlendSrcAlpha();
            else if (blend == 2) GL_SetBlendSrcOver('\x01');
            Render_DrawSprite(AsObject(pcVar2));
        }
    }
}


// Render_DrawSprite @ 0x00479670
//
// RenderSprite: dibuja un slot del pool de sprites como billboard cuadrado vía
// RenderSprite_0 (Sprite_DrawTexturedQuad).
//
// Primero ajusta el factor +0x108 según el flag +0x160:
//   0 — resta 0.1f por frame; piso 0.2 (0x3e4ccccd)
//   1 — suma  0.1f por frame; tope 1.0 (0x3f800000)
//
// Argumentos de RenderSprite_0:
//   textura  = *(short*)(param_1 + 2)
//   posición = (float*)(param_1 + 0x10)
//   ancho/alto = *(float*)(param_1 + 0xc) * factor * Bitmaps[tipo] (+0/+4)
//   luz      = (float*)(param_1 + 0xe8)
//   rotación = *(float*)(param_1 + 0x24)
//
// Globals:
//   0.1f  — paso del fade
//   0.2f  — piso del fade (0.2)
//   1.0f  — float 1.0
//   BitmapsWidth/cc4 — Bitmaps[tipo]: ancho/alto de la textura (stride 0x38)

/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

// IDA: RenderSprite
void __cdecl Render_DrawSprite(const OBJECT* object)

{
  const BYTE* param_1 = reinterpret_cast<const BYTE*>(object);
    // DESVIACION (DLL Antilag, ret en 0x00479670): sin efectos estáticos.
    if (gUserSettings.GetAntilag(ANTILAG_STATIC_EFFECTS)) return;
  float fVar1;
  int iVar2;

  // El slot es efímero: CreateSprite fija el factor en 1 y el pool se
  // consume en esta pasada. Calcular el ajuste sin alterar la muestra base.
  fVar1 = *(float *)(param_1 + EntityOffset(0x108));
  if (*(char *)(param_1 + EntityOffset(0x160)) == 0) {
    fVar1 -= 0.1f;
    if (fVar1 < 0.2f) fVar1 = 0.2f;
  } else {
    fVar1 += 0.1f;
    if (fVar1 > 1.0f) fVar1 = 1.0f;
  }
  fVar1 *= *(float *)(param_1 + 0xc);
  iVar2 = *(short *)(param_1 + 2) * TEXTURE_STRIDE;
  RenderSprite_0((int)*(short *)(param_1 + 2),(float *)(param_1 + 0x10),
               fVar1 * *(float *)((char*)&BitmapsWidth + iVar2),fVar1 * *(float *)((char*)&BitmapsHeight + iVar2),
               (float *)(param_1 + 0xe8),*(float *)(param_1 + 0x24),0.0,0.0,1.0,1.0);
  return;
}


// Chat_TickNoticeTimer @ 0x0047fcb0 — Sound_Countdown1
// Decrements counter NoticeTime each frame.
// When it underflows below 1, resets to 300 and calls UI_AddNotice (queue advance).
// IDA: MoveNotices
void Chat_TickNoticeTimer(void)
{
  bool bVar1;

  bVar1 = NoticeTime < 1;
  NoticeTime = NoticeTime + -1;
  if (bVar1) {
    NoticeTime = 300;
    UI_AddNotice((char*)PeriodicNoticeText, (unsigned char)0);   // ahora es char[256]
  }
  return;
}


// Chat_TickMessageTimer @ 0x00480950 — Sound_Countdown2
// Decrements counter ChatScrollTimer each frame.
// When it underflows below 1, resets to 0x96 (150) and calls UIChatLogWindow_AddText.
// IDA: FUN_00480950
void Chat_TickMessageTimer(void)
{
  bool bVar1;

  bVar1 = ChatScrollTimer < 1;
  ChatScrollTimer = ChatScrollTimer + -1;

  // El tick dispara cada 150 frames y agrega la línea vacía que hace
  // scrollear el historial superior izquierdo.
  if (bVar1) {
    ChatScrollTimer = 0x96;
      // Este es el ENVEJECEDOR del historial de chat, no un "mensaje periodico".
      //
      // IDA 0x480950 llama incondicionalmente con strText (0x07E11DD8) y
      // NoticeTitleArg (0x07E11DDC), y a esos dos globals NO LOS ESCRIBE NADIE en
      // todo el binario: tienen un unico xref cada uno, que es esta misma
      // lectura.  O sea son cadenas VACIAS siempre, y ese es el punto.
      //
      // El primer branch de ChatLB_AddText (sub_40C940) es justamente
      // `if (!*src && !*msg)`: recorre la lista y hace ++nodo[+0x114] en cada
      // entrada.  El render de la linea (slot 23) lee ese contador y empuja la
      // fila hacia arriba, dejando de dibujarla cuando pasa el tope de filas
      // visibles.  O sea la caducidad del historial la produce esta llamada,
      // cada 150 frames.  MoveNotices (0x47FCB0) es el mismo patron para los
      // avisos: CreateNotice(PeriodicNoticeText, 0) cada 300, con otro buffer que
      // tampoco escribe nadie.
      //
      // No condicionar la llamada al contenido de los buffers: con buffers vacíos
      // (el caso normal) el historial dejaría de avanzar.
    UIChatLogWindow_AddText(NoticeTitleArg, NoticeTextArg, 0);
  }
  return;
}

// Music.cpp — elección del tema de fondo.
//
// IDA: PlayMp3 (0x00412890) y StopMp3 (0x004127F0). Comparan el nombre recibido con
// el tema en curso (m_CurrentTrack) y respetan m_MusicEnabled (Config.ini
// [Sound] EnableMusic, o el registro) y Destroy (AppQuitFlag, el cliente se
// está cerrando).
//
// DESVIACION: el binario reproducía con un proceso externo, MuPlayer.exe
// (WinExec para empezar, WM_CLOSE para cortar). Acá lo hace CSound dentro del
// cliente (Sound/SoundManager.h). El tema suena una vez y no se repite mientras
// siga siendo el mismo, igual que antes.


// IDA: StopMp3 (0x004127F0) — corta el tema si `Name` es el que está sonando.
void CSound::StopTrack(const char* Name, int bEnforce)
{
    if (Name == NULL) return;   // guard del port: la tabla de nombres puede venir vacía

    if ((m_MusicEnabled || bEnforce) && m_CurrentTrack[0] && strcmp(Name, m_CurrentTrack) == 0)
    {
        StopMusic();
        m_CurrentTrack[0] = 0;
    }
}

// IDA: PlayMp3 — empieza `Name`.
//   - mismo tema ya sonando  -> no hace nada
//   - otro tema sonando      -> lo corta y sale (el próximo frame arranca el nuevo)
//   - nada sonando           -> si el archivo existe, lo reproduce
void CSound::PlayTrack(const char* Name, int bEnforce)
{
    if (Name == NULL) return;   // guard del port: la tabla de nombres puede venir vacía

    if (AppQuitFlag != 0 || (!m_MusicEnabled && !bEnforce))
        return;
    // DESVIACION: música parada desde el menú de opciones (CSound).
    if (IsMusicStoppedByUser()) {
        m_CurrentTrack[0] = 0;
        return;
    }

    if (m_CurrentTrack[0])
    {
        if (strcmp(Name, m_CurrentTrack) == 0)
            return;

        StopMusic();
        m_CurrentTrack[0] = 0;
        return;
    }

    FILE* fp = crt_fopen(Name, FopenModeRb);
    if (fp == NULL) return;
    crt_fclose(fp);

    if (PlayMusic(Name))
        Platform::TextCopySecure(m_CurrentTrack, sizeof(m_CurrentTrack), Name);
}


// IDA: PlayMp3 (0x00412890) / StopMp3 (0x004127F0). Puentes para callers heredados.
void __cdecl Music_PlayTrack(const char* name, int enforce)
{
    gSound.PlayTrack(name, enforce);
}

void __cdecl Music_StopTrack(const char* name, int enforce)
{
    gSound.StopTrack(name, enforce);
}

// ListBox_HandleInput2 @ 0x00412180 (~66 lines) — ListBox_HandleInput2: identical structure to
// ListBox_HandleInput (key 7/0xC/0xD/0xE dispatch, scroll adjust, selection tracking).
// Separate vtable variant for a different list widget class.
int __fastcall ListBox_HandleInput2(int* param_1) {
    (void)param_1;
    return 0;
}

// Mem_Copy296 @ 0x004124D0 (24 bytes) — memcpy 0x4a dwords (296 bytes)
// Mem_Copy296 (IDA-activated)
void __cdecl Mem_Copy296(void *a1, const void *a2)
{
  if ( a1 )
  {
    qmemcpy(a1, a2, 0x128u);
  }
}

// GameGuard_ModuleDtor @ 0x004124F0 — GG module ~dtor
void __fastcall GameGuard_ModuleDtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    ListBox_Destructor_A((DWORD *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// ListBox_Destructor_A @ 0x00412510 (~45 lines) — ListBox_Destructor_A: clears item linked list
// via BST_UnlinkNode loop, frees list sentinel nodes, resets counts, then delegates to
// base class destructor (FUN_00410de0 + List_DestroyFreeSentinel). Sets vtable to PTR_FUN_00552668.
void __fastcall ListBox_Destructor_A(DWORD* param_1) {
    (void)param_1;
}

// GameGuard_Module2Dtor @ 0x004125F0 — GG module2 ~dtor
void __fastcall GameGuard_Module2Dtor(intptr_t ecx, int /*edx*/, BYTE param_1) {
    ListBox_Destructor_B((DWORD *)ecx);
    if (param_1 & 1) operator_delete((void *)ecx);
}

// ListBox_Destructor_B @ 0x00412610 (~45 lines) — ListBox_Destructor_B: same structure as
// ListBox_Destructor_A but sets vtable to PTR_FUN_00552760. Second list-box class variant.
void __fastcall ListBox_Destructor_B(DWORD* param_1) {
    (void)param_1;
}

// GameGuard_PreInitWrapper @ 0x00412700 (12 bytes) — NO es "string cleanup": es el wrapper que
// arranca GameGuard, `return PreInitNPGameMon("Mu")`.
//
// En el binario NO lo llama nadie desde codigo: su unico xref es de DATOS, desde la
// tabla de inicializadores dinamicos del CRT en 0x00558010. O sea corre ANTES de
// WinMain, via el thunk FUN_004126F0, que ademas registra el release con atexit.
//
// Nuestro build no replica esa tabla, asi que esta funcion queda sin callers y
// GameGuard nunca arranca, que es lo buscado.
void GameGuard_PreInitWrapper(void) { GameGuard_PreInitNPGameMon((BYTE *)&g_GameGuardGameName); }

// GameGuard_RegisterReleaseAtexit @ 0x00412710 (12 bytes) - IDA: Fn_00412710
// `crt_atexit(&GameGuard release @0x412720)`; neutralizado en este build.
void GameGuard_RegisterReleaseAtexit(void) {}

// PacketCipher_InitGlobal @ 0x00412780 (10 bytes) — cleanup hash class
void PacketCipher_InitGlobal(void) { PacketCipher_Initialize((void *)0x055ca0a0); }

// PacketCipher_RegisterStaticDtor @ 0x00412790 (12 bytes) - IDA: Fn_00412790
// `crt_atexit(&dtor de PacketCipher @0x55C9BC8)`; neutralizado en este build.
void PacketCipher_RegisterStaticDtor(void) {}

// CErrorReport_InitGlobal @ 0x004127C0 (10 bytes) — init error report
void CErrorReport_InitGlobal(void) { FUN_00405240_init((void *)0x055c9bf0); }

// CErrorReport_RegisterStaticDtor @ 0x004127D0 (12 bytes) - IDA: Fn_004127d0
// `crt_atexit(&dtor de CErrorReport @0x55C9BF0)`; neutralizado en este build.
void CErrorReport_RegisterStaticDtor(void) {}

// EmoteSound.cpp — sonido de los emotes propios. Ver EmoteSound.h.

namespace pc_m5_1 {
constexpr float kBaseGain = 0.30f;       // "no tan fuerte": un tercio del volumen del juego
constexpr float kNearDistance = 800.0f;  // 8 casillas: volumen completo
constexpr float kFarDistance  = 2500.0f; // desde aca, silencio

constexpr int kMaxActiveEmotes = 64;
struct Active {
    unsigned char* character;
    int emote;
    int voice;
    unsigned long long startMs;
    float duration;   // segundos de una pasada del emote
    bool extended;    // el audio dura mucho mas que el emote: se repite hasta que termina el audio
};
static Active s_active[kMaxActiveEmotes];
static int s_activeCount = 0;
static int s_forcedLoop[kMaxActiveEmotes];
static int s_forcedLoopCount = 0;   // emotes a los que se les forzo el loop mientras suena su audio

// Un emote sin loop cuyo audio dura mas de kExtendRatio veces su animacion (p. ej. Gangnam
// Style: 7 s de baile y 29 s de cancion) se repite mientras suene la cancion; si no, la
// animacion terminaria y el audio seguiria solo. Al terminar el audio el personaje se frena.
constexpr float kExtendRatio = 1.5f;

void ForceLoop(int emote)
{
    for (int i = 0; i < s_forcedLoopCount; ++i) if (s_forcedLoop[i] == emote) return;
    if (s_forcedLoopCount >= kMaxActiveEmotes) return;
    s_forcedLoop[s_forcedLoopCount++] = emote;
    CustomAnim_SetLoopOverride(emote, 1);
}

void ReleaseForcedLoops()
{
    for (int k = 0; k < s_forcedLoopCount;) {
        bool used = false;
        for (int i = 0; i < s_activeCount; ++i)
            if (s_active[i].extended && s_active[i].emote == s_forcedLoop[k]) { used = true; break; }
        if (used) { ++k; continue; }
        CustomAnim_SetLoopOverride(s_forcedLoop[k], -1);
        for (int j = k + 1; j < s_forcedLoopCount; ++j) s_forcedLoop[j - 1] = s_forcedLoop[j];
        --s_forcedLoopCount;
    }
}

float DistanceGain(unsigned char* character)
{
    unsigned char* hero = (unsigned char*)(uintptr_t)Hero;
    if (!hero || hero == character) return 1.0f;
    const float dx = AsObject(character)->Position[0] - AsObject(hero)->Position[0];
    const float dy = AsObject(character)->Position[1] - AsObject(hero)->Position[1];
    const float d = sqrtf(dx * dx + dy * dy);
    if (d <= kNearDistance) return 1.0f;
    if (d >= kFarDistance) return 0.0f;
    return 1.0f - (d - kNearDistance) / (kFarDistance - kNearDistance);
}

constexpr int kFadeMs = 500;   // al cortarse el emote el audio se apaga en medio segundo

void Remove(int i)
{
    gSound.FadeOutEmoteSound(s_active[i].voice, kFadeMs);
    for (int j = i + 1; j < s_activeCount; ++j) s_active[j - 1] = s_active[j];
    --s_activeCount;
}
}
using namespace pc_m5_1;

void EmoteSound_Start(unsigned char* character, int emote)
{
    if (!character) return;
    for (int i = 0; i < s_activeCount; ++i)
        if (s_active[i].character == character) { Remove(i); break; }

    const char* candidates = CustomAnim_Sound(emote);
    const float gain = kBaseGain * DistanceGain(character);
    if (!candidates || !candidates[0]) return;
    if (gain <= 0.0f) return;
    if (s_activeCount >= kMaxActiveEmotes) return;

    // Candidatos separados por '|': se prueba uno al azar y, si no esta, los demas.
    char names[32][128];
    int nameCount = 0;
    const char* p = candidates;
    while (*p && nameCount < 32) {
        const char* q = strchr(p, '|');
        size_t len = q ? (size_t)(q - p) : strlen(p);
        if (len > 0 && len < sizeof(names[0])) {
            memcpy(names[nameCount], p, len);
            names[nameCount][len] = 0;
            ++nameCount;
        }
        if (!q) break;
        p = q + 1;
    }
    if (!nameCount) return;
    const int first = rand() % nameCount;
    for (int k = 0; k < nameCount; ++k) {
        char path[300];
        snprintf(path, sizeof(path), "Data\\Sound\\Dances\\%s.mp3", names[(first + k) % nameCount]);
        const int voice = gSound.PlayEmoteSound(path, gain, CustomAnim_IsLoop(emote));
        if (voice >= 0) {
            const float duration = CustomAnim_Duration(emote);
            const float length = gSound.EmoteSoundLength(voice);
            const bool extended = !CustomAnim_IsLoop(emote) && length > duration * kExtendRatio;
            if (extended) ForceLoop(emote);
            Active& a = s_active[s_activeCount++];
            a.character = character; a.emote = emote; a.voice = voice;
            a.startMs = GetTickCount64(); a.duration = duration; a.extended = extended;
            return;
        }
    }
}

void EmoteSound_Update()
{
    gSound.UpdateEmoteSounds();
    for (int i = 0; i < s_activeCount;) {
        Active& a = s_active[i];
        unsigned char* c = a.character;
        const bool alive = c && c[0] &&
            CustomAnim_EmoteOfAction(AsObject(c)->CurrentAction) == a.emote;
        if (!alive || !gSound.IsEmoteSoundPlaying(a.voice)) {
            // Audio parecido al emote: si el emote termino solo, el audio sigue hasta el final.
            // Si se cancelo antes (caminando, otro emote, muerte) el audio se apaga.
            const float elapsed = (float)(GetTickCount64() - a.startMs) / 1000.0f;
            if (alive && a.extended) {
                // Termino la cancion mientras el baile se repetia: el personaje se frena.
                extern void __cdecl SetPlayerStop(CHARACTER* c);
                SetPlayerStop(AsCharacter(c));
                Remove(i);
            } else if (!alive && !a.extended && !CustomAnim_IsLoop(a.emote) && elapsed >= a.duration * 0.9f) {
                for (int j = i + 1; j < s_activeCount; ++j) s_active[j - 1] = s_active[j];
                --s_activeCount;
            } else {
                Remove(i);
            }
            continue;
        }
        gSound.SetEmoteSoundGain(a.voice, kBaseGain * DistanceGain(c));
        ++i;
    }
    ReleaseForcedLoops();
}
