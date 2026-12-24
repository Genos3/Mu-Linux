// Plain C UTF-8 text core (utf8proc + libunibreak C libraries).
#include "TextCore.h"
#define UTF8PROC_STATIC
#include "../lib/utf8proc/utf8proc.h"
extern "C" {
#include "../lib/libunibreak/linebreak.h"
}
#include <cstdlib>
#include <cstring>

namespace TextEngine {
namespace {
const char16_t kWindows1252High[32] = {
    0x20AC,0x0081,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,
    0x02C6,0x2030,0x0160,0x2039,0x0152,0x008D,0x017D,0x008F,
    0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
    0x02DC,0x2122,0x0161,0x203A,0x0153,0x009D,0x017E,0x0178
};

bool EncodeWindows1252(char32_t codepoint, unsigned char& byte)
{
    if (codepoint < 0x80 || (codepoint >= 0xA0 && codepoint <= 0xFF)) {
        byte = (unsigned char)codepoint;
        return true;
    }
    for (int i = 0; i < 32; ++i)
        if (kWindows1252High[i] == codepoint) { byte = (unsigned char)(0x80 + i); return true; }
    return false;
}

typedef bool (*VisitFn)(size_t begin, size_t end, void* ctx);

void ForEachCluster(const char* text, VisitFn visit, void* ctx)
{
    const size_t len = text ? strlen(text) : 0;
    size_t begin = 0, offset = 0;
    utf8proc_int32_t state = 0;
    char32_t previous = 0;
    bool first = true;
    while (offset < len) {
        char32_t codepoint;
        const size_t length = Decode(text, offset, codepoint);
        if (!first && utf8proc_grapheme_break_stateful(
                (utf8proc_int32_t)previous, (utf8proc_int32_t)codepoint, &state)) {
            if (!visit(begin, offset, ctx)) return;
            begin = offset;
        }
        first = false;
        previous = codepoint;
        offset += length;
    }
    if (!first) visit(begin, offset, ctx);
}

size_t Map(const char* text, int options, char* out, size_t cap)
{
    const size_t len = text ? strlen(text) : 0;
    char* valid = (char*)malloc(len + 1);
    if (!valid) return 0;
    const size_t vlen = Sanitize(text, valid, len + 1);
    if (!vlen) { free(valid); if (cap) out[0] = 0; return 0; }
    utf8proc_uint8_t* mapped = nullptr;
    const utf8proc_ssize_t ml = utf8proc_map((const utf8proc_uint8_t*)valid,
        (utf8proc_ssize_t)vlen, &mapped, (utf8proc_option_t)options);
    free(valid);
    if (ml < 0 || !mapped) { if (cap) out[0] = 0; return 0; }
    const size_t n = (size_t)ml;
    size_t written = n;
    if (cap) {
        written = n < cap - 1 ? n : cap - 1;
        memcpy(out, mapped, written);
        out[written] = 0;
    }
    std::free(mapped);
    return written;
}
} // namespace

char32_t DecodeWindows1252(unsigned char byte)
{
    return byte >= 0x80 && byte < 0xA0 ? kWindows1252High[byte - 0x80] : byte;
}

size_t FromWindows1252(const char* text, char* out, size_t cap)
{
    if (!text || !out || !cap) return 0;
    size_t pos = 0;
    for (const unsigned char* p = (const unsigned char*)text; *p && pos + 5 < cap; ++p)
        pos = Append(out, cap, pos, DecodeWindows1252(*p));
    out[pos] = 0;
    return pos;
}

size_t ToWindows1252(const char* text, char* out, size_t cap, char replacement)
{
    if (!out || !cap) return 0;
    const size_t len = text ? strlen(text) : 0;
    char* normalized = (char*)malloc(len * 4 + 8);
    if (!normalized) { out[0] = 0; return 0; }
    const size_t nlen = NormalizeNFC(text, normalized, len * 4 + 8);
    (void)nlen;
    struct Ctx { const char* src; char* out; size_t cap; size_t pos; char repl; } ctx = { normalized, out, cap, 0, replacement };
    ForEachCluster(normalized, [](size_t begin, size_t end, void* p) {
        Ctx& c = *(Ctx*)p;
        char32_t cp = 0;
        const size_t l = Decode(c.src, begin, cp);
        unsigned char byte = 0;
        if (begin + l == end && EncodeWindows1252(cp, byte)) {
            if (c.pos + 1 < c.cap) c.out[c.pos++] = (char)byte;
        } else {
            if (c.pos + 1 < c.cap) c.out[c.pos++] = c.repl;
        }
        return true;
    }, &ctx);
    out[ctx.pos] = 0;
    free(normalized);
    return ctx.pos;
}

size_t Decode(const char* text, size_t offset, char32_t& codepoint)
{
    const size_t len = text ? strlen(text) : 0;
    if (offset >= len) { codepoint = 0; return 0; }
    const unsigned char* s = (const unsigned char*)text + offset;
    const size_t available = len - offset;
    const unsigned char lead = s[0];
    size_t length;
    char32_t value, minimum;
    if (lead < 0x80) { codepoint = lead; return 1; }
    else if ((lead & 0xE0) == 0xC0) { length = 2; value = lead & 0x1F; minimum = 0x80; }
    else if ((lead & 0xF0) == 0xE0) { length = 3; value = lead & 0x0F; minimum = 0x800; }
    else if ((lead & 0xF8) == 0xF0) { length = 4; value = lead & 0x07; minimum = 0x10000; }
    else { codepoint = ReplacementCharacter; return 1; }
    if (available < length) { codepoint = ReplacementCharacter; return 1; }
    for (size_t i = 1; i < length; ++i) {
        if ((s[i] & 0xC0) != 0x80) { codepoint = ReplacementCharacter; return 1; }
        value = (value << 6) | (s[i] & 0x3F);
    }
    if (value < minimum || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) {
        codepoint = ReplacementCharacter;
        return 1;
    }
    codepoint = value;
    return length;
}

size_t Append(char* out, size_t cap, size_t pos, char32_t codepoint)
{
    if (codepoint > 0x10FFFF || (codepoint >= 0xD800 && codepoint <= 0xDFFF))
        codepoint = ReplacementCharacter;
    char tmp[4];
    size_t n = 0;
    if (codepoint < 0x80) tmp[n++] = (char)codepoint;
    else if (codepoint < 0x800) {
        tmp[n++] = (char)(0xC0 | (codepoint >> 6));
        tmp[n++] = (char)(0x80 | (codepoint & 0x3F));
    } else if (codepoint < 0x10000) {
        tmp[n++] = (char)(0xE0 | (codepoint >> 12));
        tmp[n++] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
        tmp[n++] = (char)(0x80 | (codepoint & 0x3F));
    } else {
        tmp[n++] = (char)(0xF0 | (codepoint >> 18));
        tmp[n++] = (char)(0x80 | ((codepoint >> 12) & 0x3F));
        tmp[n++] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
        tmp[n++] = (char)(0x80 | (codepoint & 0x3F));
    }
    if (out) {
        for (size_t i = 0; i < n && pos + 1 < cap; ++i) out[pos++] = tmp[i];
        out[pos] = 0;
    }
    return pos;
}

bool IsValid(const char* text)
{
    const size_t len = text ? strlen(text) : 0;
    for (size_t offset = 0; offset < len;) {
        char32_t codepoint;
        const size_t length = Decode(text, offset, codepoint);
        if (codepoint == ReplacementCharacter && length == 1) return false;
        offset += length;
    }
    return true;
}

size_t Sanitize(const char* text, char* out, size_t cap)
{
    if (!out || !cap) return 0;
    if (!text) { out[0] = 0; return 0; }
    if (IsValid(text)) return CopyTruncated(out, cap, text);
    size_t pos = 0;
    for (size_t offset = 0; text[offset];) {
        char32_t codepoint;
        offset += Decode(text, offset, codepoint);
        pos = Append(out, cap, pos, codepoint);
    }
    return pos;
}

size_t CodepointCount(const char* text)
{
    size_t count = 0;
    const size_t len = text ? strlen(text) : 0;
    for (size_t offset = 0; offset < len; ++count) {
        char32_t codepoint;
        offset += Decode(text, offset, codepoint);
    }
    return count;
}

struct CountCtx { size_t count; };
static bool CountVisit(size_t, size_t, void* p) { ++((CountCtx*)p)->count; return true; }
size_t ClusterCount(const char* text)
{
    CountCtx c = {0};
    ForEachCluster(text, CountVisit, &c);
    return c.count;
}

struct OffsetCtx { size_t offset; size_t found; bool next; };
static bool FindNext(size_t, size_t end, void* p) {
    OffsetCtx& c = *(OffsetCtx*)p;
    if (end > c.offset) { c.found = end; return false; }
    return true;
}
static bool FindPrev(size_t begin, size_t, void* p) {
    OffsetCtx& c = *(OffsetCtx*)p;
    if (begin >= c.offset) return false;
    c.found = begin;
    return true;
}
size_t NextCluster(const char* text, size_t offset)
{
    const size_t len = text ? strlen(text) : 0;
    if (offset >= len) return len;
    OffsetCtx c = { offset, len, true };
    ForEachCluster(text, FindNext, &c);
    return c.found;
}
size_t PreviousCluster(const char* text, size_t offset)
{
    const size_t len = text ? strlen(text) : 0;
    if (offset > len) offset = len;
    OffsetCtx c = { offset, 0, false };
    ForEachCluster(text, FindPrev, &c);
    return c.found;
}
struct FitBytesCtx { size_t max; size_t fit; };
static bool FitBytesVisit(size_t, size_t end, void* p) {
    FitBytesCtx& c = *(FitBytesCtx*)p;
    if (end > c.max) return false;
    c.fit = end;
    return true;
}
size_t FitBytes(const char* text, size_t maxBytes)
{
    const size_t len = text ? strlen(text) : 0;
    if (len <= maxBytes) return len;
    FitBytesCtx c = { maxBytes, 0 };
    ForEachCluster(text, FitBytesVisit, &c);
    return c.fit;
}
struct FitClustersCtx { size_t max, count, fit; };
static bool FitClustersVisit(size_t, size_t end, void* p) {
    FitClustersCtx& c = *(FitClustersCtx*)p;
    if (c.count == c.max) return false;
    ++c.count; c.fit = end;
    return true;
}
size_t FitClusters(const char* text, size_t maxClusters)
{
    FitClustersCtx c = { maxClusters, 0, 0 };
    ForEachCluster(text, FitClustersVisit, &c);
    return c.fit;
}

size_t CopyTruncated(char* out, size_t capacity, const char* text)
{
    if (!out || !capacity) return 0;
    if (!text) { out[0] = 0; return 0; }
    const size_t length = FitBytes(text, capacity - 1);
    if (length) memcpy(out, text, length);
    out[length] = '\0';
    return length;
}

size_t ConvertWindows1252InPlace(char* field, size_t capacity)
{
    if (!field || !capacity) return 0;
    size_t length = 0;
    while (length < capacity && field[length]) ++length;
    bool ascii = true;
    for (size_t i = 0; i < length; ++i)
        if ((unsigned char)field[i] >= 0x80) { ascii = false; break; }
    if (ascii) {
        if (length == capacity) { field[capacity - 1] = 0; return capacity - 1; }
        return length;
    }
    char* converted = (char*)malloc(length * 3 + 8);
    if (!converted) return 0;
    const size_t n = FromWindows1252(field, converted, length * 3 + 8);
    const size_t res = CopyTruncated(field, capacity, converted);
    free(converted);
    return res;
}

size_t NormalizeTextFileInPlace(char* field, size_t capacity)
{
    if (!field || !capacity) return 0;
    size_t length = 0;
    while (length < capacity && field[length]) ++length;
    if (IsValid(field)) {
        if (length < capacity) return length;
        char* tmp = (char*)malloc(length + 1);
        if (!tmp) return 0;
        memcpy(tmp, field, length); tmp[length] = 0;
        const size_t res = CopyTruncated(field, capacity, tmp);
        free(tmp);
        return res;
    }
    return ConvertWindows1252InPlace(field, capacity);
}

size_t NormalizeNFC(const char* text, char* out, size_t cap)
{
    return Map(text, UTF8PROC_STABLE | UTF8PROC_COMPOSE, out, cap);
}
size_t CaseFoldKey(const char* text, char* out, size_t cap)
{
    return Map(text, UTF8PROC_STABLE | UTF8PROC_COMPOSE | UTF8PROC_CASEFOLD, out, cap);
}
int CompareIgnoreCase(const char* left, const char* right)
{
    const size_t a = left ? strlen(left) : 0, b = right ? strlen(right) : 0;
    char* ka = (char*)malloc(a * 3 + 8);
    char* kb = (char*)malloc(b * 3 + 8);
    if (!ka || !kb) { free(ka); free(kb); return 0; }
    CaseFoldKey(left, ka, a * 3 + 8);
    CaseFoldKey(right, kb, b * 3 + 8);
    const int res = strcmp(ka, kb);
    free(ka); free(kb);
    return res;
}

void LineBreaks(const char* text, unsigned char* result)
{
    const size_t size = text ? strlen(text) : 0;
    if (!result) return;
    memset(result, 0, size + 1);
    if (!size) return;
    static const bool initialized = [] { init_linebreak(); return true; }();
    (void)initialized;
    char* after = (char*)malloc(size);
    if (!after) return;
    set_linebreaks_utf8((const utf8_t*)text, size, nullptr, after);
    for (size_t i = 0; i < size; ++i) {
        if (after[i] == LINEBREAK_MUSTBREAK) result[i + 1] = 2;
        else if (after[i] == LINEBREAK_ALLOWBREAK) result[i + 1] = 1;
    }
    result[size] = 0;
    free(after);
}

size_t FitLineBreak(const char* text, size_t maxBytes)
{
    const size_t size = text ? strlen(text) : 0;
    unsigned char* breaks = (unsigned char*)malloc(size + 1);
    if (!breaks) return 0;
    LineBreaks(text, breaks);
    const size_t limit = maxBytes < size ? maxBytes : size;
    for (size_t i = 1; i <= limit; ++i)
        if (breaks[i] == 2) { free(breaks); return i; }
    size_t res = 0;
    if (maxBytes >= size) res = size;
    else for (size_t i = maxBytes; i > 0; --i)
        if (breaks[i]) { res = i; break; }
    free(breaks);
    return res;
}

namespace {
struct Emoticon { const char* code; const char* emoji; };
const Emoticon kEmoticons[] = {
    { ":)", u8"\U0001F642" }, { ":-)", u8"\U0001F642" }, { "=)", u8"\U0001F642" },
    { ":D", u8"\U0001F600" }, { ":-D", u8"\U0001F600" }, { "=D", u8"\U0001F600" },
    { "xD", u8"\U0001F606" }, { "XD", u8"\U0001F606" },
    { ";)", u8"\U0001F609" }, { ";-)", u8"\U0001F609" },
    { ":(", u8"\U0001F641" }, { ":-(", u8"\U0001F641" },
    { ":'(", u8"\U0001F622" }, { ":'-(", u8"\U0001F622" }, { "T_T", u8"\U0001F62D" },
    { ":P", u8"\U0001F61B" }, { ":p", u8"\U0001F61B" }, { ":-P", u8"\U0001F61B" }, { ":-p", u8"\U0001F61B" },
    { ";P", u8"\U0001F61C" }, { ";p", u8"\U0001F61C" },
    { ":O", u8"\U0001F62E" }, { ":o", u8"\U0001F62E" }, { ":-O", u8"\U0001F62E" },
    { ":*", u8"\U0001F618" }, { ":-*", u8"\U0001F618" },
    { ":|", u8"\U0001F610" }, { ":-|", u8"\U0001F610" }, { "-_-", u8"\U0001F611" },
    { ":/", u8"\U0001F615" }, { ":-/", u8"\U0001F615" }, { ":$", u8"\U0001F633" },
    { "B)", u8"\U0001F60E" }, { "B-)", u8"\U0001F60E" }, { "8)", u8"\U0001F60E" },
    { ">:(", u8"\U0001F620" }, { "^^", u8"\U0001F60A" }, { "^_^", u8"\U0001F60A" },
    { "<3", u8"\u2764\uFE0F" }, { "</3", u8"\U0001F494" },
};
const Emoticon kShortcodes[] = {
    { "smile", u8"\U0001F604" }, { "grin", u8"\U0001F601" }, { "joy", u8"\U0001F602" },
    { "wink", u8"\U0001F609" }, { "cool", u8"\U0001F60E" }, { "love", u8"\U0001F60D" },
    { "cry", u8"\U0001F622" }, { "sob", u8"\U0001F62D" }, { "angry", u8"\U0001F620" },
    { "think", u8"\U0001F914" }, { "sleep", u8"\U0001F634" }, { "eyes", u8"\U0001F440" },
    { "heart", u8"\u2764\uFE0F" }, { "fire", u8"\U0001F525" }, { "star", u8"\u2B50" },
    { "100", u8"\U0001F4AF" }, { "skull", u8"\U0001F480" }, { "party", u8"\U0001F389" },
    { "thumbsup", u8"\U0001F44D" }, { "thumbsdown", u8"\U0001F44E" }, { "clap", u8"\U0001F44F" },
    { "ok", u8"\U0001F44C" }, { "wave", u8"\U0001F44B" }, { "pray", u8"\U0001F64F" },
    { "muscle", u8"\U0001F4AA" }, { "sword", u8"\u2694\uFE0F" }, { "shield", u8"\U0001F6E1\uFE0F" },
    { "gem", u8"\U0001F48E" }, { "gift", u8"\U0001F381" }, { "trophy", u8"\U0001F3C6" },
    { "zen", u8"\U0001F4B0" }, { "dragon", u8"\U0001F409" }, { "beer", u8"\U0001F37A" },
};
static const char kSpecFlags[] = "-+ #0123456789.*hlLzjt";
static bool SameSpecs(const char* a, const char* b)
{
    if (!a) a = ""; if (!b) b = "";
    for (;;) {
        while (*a && *a != '%') ++a;
        while (*b && *b != '%') ++b;
        if (!*a || !*b) return !*a && !*b;
        ++a; ++b;
        if (*a == '%' && *b == '%') { ++a; ++b; continue; }
        const char* sa = a; while (*sa && strchr(kSpecFlags, *sa)) ++sa;
        const char* sb = b; while (*sb && strchr(kSpecFlags, *sb)) ++sb;
        if (*sa) ++sa;
        if (*sb) ++sb;
        if ((size_t)(sa - a) != (size_t)(sb - b) || strncmp(a, b, (size_t)(sa - a)) != 0) return false;
        a = sa; b = sb;
    }
}
} // namespace

bool SameFormatSpecifiers(const char* a, const char* b) { return SameSpecs(a, b); }

size_t ExpandEmoticons(const char* text, char* out, size_t cap)
{
    if (!out || !cap) return 0;
    if (!text) { out[0] = 0; return 0; }
    size_t pos = 0;
    size_t i = 0;
    const size_t len = strlen(text);
    while (i < len) {
        if (text[i] == ' ' || text[i] == '\t') {
            if (pos + 1 < cap) out[pos++] = text[i];
            ++i;
            continue;
        }
        size_t end = i;
        while (end < len && text[end] != ' ' && text[end] != '\t') ++end;
        const size_t wordLen = end - i;
        const char* word = text + i;
        bool whole = false;
        for (const Emoticon& e : kEmoticons) {
            if (strlen(e.code) == wordLen && memcmp(word, e.code, wordLen) == 0) {
                pos = CopyTruncated(out + pos, cap - pos, e.emoji);
                whole = true;
                break;
            }
        }
        if (!whole) {
            for (size_t k = 0; k < wordLen;) {
                bool replaced = false;
                if (word[k] == ':') {
                    const char* close = (const char*)memchr(word + k + 1, ':', wordLen - k - 1);
                    if (close) {
                        const size_t nameLen = (size_t)(close - (word + k + 1));
                        for (const Emoticon& e : kShortcodes) {
                            if (strlen(e.code) == nameLen && memcmp(word + k + 1, e.code, nameLen) == 0) {
                                pos = CopyTruncated(out + pos, cap - pos, e.emoji);
                                k = (size_t)(close - word) + 1;
                                replaced = true;
                                break;
                            }
                        }
                    }
                }
                if (!replaced) {
                    if (pos + 1 < cap) out[pos++] = word[k];
                    ++k;
                }
            }
        }
        i = end;
    }
    out[pos] = 0;
    return pos;
}

bool IsNameText(const char* text, size_t maxClusters)
{
    if (!text || !text[0] || !IsValid(text)) return false;
    size_t len = strlen(text);
    char* nfc = (char*)malloc(len * 2 + 8);
    if (!nfc) return false;
    const size_t nlen = NormalizeNFC(text, nfc, len * 2 + 8);
    bool ok = nlen == len && memcmp(nfc, text, len) == 0;
    const size_t clusters = ClusterCount(text);
    if (ok && (clusters < 1 || clusters > maxClusters)) ok = false;
    bool first = true;
    for (size_t at = 0; ok && text[at];) {
        char32_t cp = 0;
        at += Decode(text, at, cp);
        const utf8proc_category_t cat = utf8proc_category((utf8proc_int32_t)cp);
        const bool letter = cat >= UTF8PROC_CATEGORY_LU && cat <= UTF8PROC_CATEGORY_LO;
        const bool mark = cat >= UTF8PROC_CATEGORY_MN && cat <= UTF8PROC_CATEGORY_ME;
        const bool digit = cat >= UTF8PROC_CATEGORY_ND && cat <= UTF8PROC_CATEGORY_NO;
        if (!(letter || digit || (mark && !first))) ok = false;
        first = false;
    }
    free(nfc);
    return ok;
}

} // namespace TextEngine
