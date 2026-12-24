#pragma once
#include "ProtocolBase.h"
#include "TextCore.h"
#include <cstring>
#include <string>

// Borde de texto de la red (0.97.40).
//
// El cliente y el server manejan UTF-8. Los campos de texto de los paquetes
// tienen largo fijo y pueden ir llenos sin terminador; estas funciones copian
// entre esos campos y los buffers C del cliente sin dejar UTF-8 roto: lo que
// llega del server se sanea y lo que sale se corta en un borde de grapheme
// cluster.
namespace NetText {

// Largos de los campos, en bytes (Common/TextLimits.h del server).
constexpr size_t CharacterNameSize = Proto::kCharacterNameSize;
constexpr size_t GuildNameSize     = Proto::kGuildNameSize;
constexpr size_t ChatMessageSize   = Proto::kChatMessageSize;
constexpr size_t CharacterNameClusters = 10;
constexpr size_t GuildNameClusters     = 8;

// `length` bytes del paquete (corta en el primer NUL) a un buffer C de
// `capacity` bytes, sin partir un carácter si no entra.
inline size_t FromServer(char* out, size_t capacity, const void* source, size_t length)
{
    if (!out || !capacity) return 0;
    const char* text = static_cast<const char*>(source);
    size_t used = 0;
    while (text && used < length && text[used]) ++used;
    char* raw = (char*)malloc(used + 1);
    if (!raw) return 0;
    memcpy(raw, text ? text : "", used);
    raw[used] = 0;
    size_t res;
    if (TextEngine::IsValid(raw)) res = TextEngine::CopyTruncated(out, capacity, raw);
    else {
        char* clean = (char*)malloc(used * 4 + 8);
        if (!clean) { free(raw); return 0; }
        TextEngine::Sanitize(raw, clean, used * 4 + 8);
        res = TextEngine::CopyTruncated(out, capacity, clean);
        free(clean);
    }
    free(raw);
    return res;
}

// Texto del cliente al campo del paquete: exactamente `length` bytes,
// cortado en un borde de cluster y rellenado con ceros.
inline void ToServer(void* destination, size_t length, const char* text)
{
    if (!destination || !length) return;
    const char* value = text ? text : "";
    const size_t used = TextEngine::FitBytes(value, length);
    memset(destination, 0, length);
    memcpy(destination, value, used);
}

} // namespace NetText
