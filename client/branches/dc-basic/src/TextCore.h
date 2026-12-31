#pragma once
#include <cstddef>
#include <cstdint>

// Plain C UTF-8 text core. All offsets/lengths are UTF-8 bytes.
// Unicode normalization/grapheme/line-break use the bundled C libraries
// utf8proc and libunibreak; no STL containers or std::string.
namespace TextEngine {

constexpr char32_t ReplacementCharacter = 0xFFFD;

char32_t DecodeWindows1252(unsigned char byte);
size_t FromWindows1252(const char* text, char* out, size_t cap);
size_t ToWindows1252(const char* text, char* out, size_t cap, char replacement = '?');

size_t Decode(const char* text, size_t offset, char32_t& codepoint);
size_t Append(char* out, size_t cap, size_t pos, char32_t codepoint);
bool IsValid(const char* text);
size_t Sanitize(const char* text, char* out, size_t cap);

size_t CodepointCount(const char* text);
size_t ClusterCount(const char* text);
size_t NextCluster(const char* text, size_t offset);
size_t PreviousCluster(const char* text, size_t offset);
size_t FitBytes(const char* text, size_t maxBytes);
size_t FitClusters(const char* text, size_t maxClusters);
size_t CopyTruncated(char* out, size_t capacity, const char* text);
size_t ConvertWindows1252InPlace(char* field, size_t capacity);
size_t NormalizeTextFileInPlace(char* field, size_t capacity);

size_t NormalizeNFC(const char* text, char* out, size_t cap);
size_t CaseFoldKey(const char* text, char* out, size_t cap);
int CompareIgnoreCase(const char* left, const char* right);

// Writes strlen(text)+1 bytes into caller-provided `result` (0/1/2 per byte).
void LineBreaks(const char* text, unsigned char* result);
size_t FitLineBreak(const char* text, size_t maxBytes);
bool SameFormatSpecifiers(const char* a, const char* b);
size_t ExpandEmoticons(const char* text, char* out, size_t cap);
bool IsNameText(const char* text, size_t maxClusters);

}
