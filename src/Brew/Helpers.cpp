// AEEHelperFuncs: the standard-library table every BREW module is handed.
#include "Brew/Runtime.hpp"
#include "Brew/Bar.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <random>

namespace durendal {

namespace {
const char* kHelperNames[] = {
#include "Brew/HelperNames.inc"
};

// BREW's GETTIMESECONDS epoch is 1980-01-06 00:00:00 UTC.
constexpr int64_t kBrewEpoch = 315964800;

// Minimal printf engine. `next` pulls the next integer-class vararg, `nextWide`/`nextStr` string varargs.
struct Fmt {
    std::function<uint32_t()> next;
    std::function<std::string()> str;
};
std::string FormatC(const std::string& f, Fmt& a) {
    std::string out;
    for (size_t i = 0; i < f.size(); i++) {
        if (f[i] != '%') { out.push_back(f[i]); continue; }
        i++;
        if (i >= f.size()) break;
        if (f[i] == '%') { out.push_back('%'); continue; }
        std::string flags; while (i < f.size() && strchr("-+ #0", f[i])) flags.push_back(f[i++]);
        int width = 0; bool star = false;
        if (i < f.size() && f[i] == '*') { width = (int)a.next(); i++; star = true; }
        while (!star && i < f.size() && isdigit((unsigned char)f[i])) width = width * 10 + (f[i++] - '0');
        int prec = -1;
        if (i < f.size() && f[i] == '.') { i++; prec = 0; while (i < f.size() && isdigit((unsigned char)f[i])) prec = prec * 10 + (f[i++] - '0'); }
        while (i < f.size() && (f[i] == 'l' || f[i] == 'h' || f[i] == 'L')) i++;
        if (i >= f.size()) break;
        char c = f[i], buf[64];
        std::string piece;
        switch (c) {
            case 'd': case 'i': { snprintf(buf, sizeof buf, "%d", (int32_t)a.next()); piece = buf; if (flags.find('+') != std::string::npos && piece[0] != '-') piece = "+" + piece; break; }
            case 'u': snprintf(buf, sizeof buf, "%u", a.next()); piece = buf; break;
            case 'x': snprintf(buf, sizeof buf, "%x", a.next()); piece = buf; break;
            case 'X': snprintf(buf, sizeof buf, "%X", a.next()); piece = buf; break;
            case 'o': snprintf(buf, sizeof buf, "%o", a.next()); piece = buf; break;
            case 'p': snprintf(buf, sizeof buf, "%08x", a.next()); piece = buf; break;
            case 'c': piece = std::string(1, (char)a.next()); break;
            case 's': case 'S': piece = a.str(); if (prec >= 0 && (int)piece.size() > prec) piece.resize(prec); break;
            default: piece = std::string("%") + c;
        }
        if ((int)piece.size() < width) {
            size_t pad = width - piece.size();
            if (flags.find('-') != std::string::npos) piece += std::string(pad, ' ');
            else if (flags.find('0') != std::string::npos && c != 's' && c != 'c') {
                size_t sign = (!piece.empty() && (piece[0] == '-' || piece[0] == '+')) ? 1 : 0;
                piece.insert(sign, std::string(pad, '0'));
            } else piece = std::string(pad, ' ') + piece;
        }
        out += piece;
    }
    return out;
}

double D(uint32_t lo, uint32_t hi) { uint64_t b = ((uint64_t)hi << 32) | lo; double d; memcpy(&d, &b, 8); return d; }
void SetD(Args& a, double d) { uint64_t b; memcpy(&b, &d, 8); a.hi = (uint32_t)(b >> 32); (void)a; }

} // namespace

void Runtime::SetupHelpers() {
    Runtime& rt = *this;
    std::unordered_map<std::string, Fn> h;
    auto cstr = [](Args& a, int i) { return a.rt.ReadCStr(a.u(i)); };
    auto put = [](Args& a, uint32_t dst, const std::string& s) { a.rt.WriteBytes(dst, s.c_str(), s.size() + 1); };

    h["memmove"] = [](Args& a) { auto b = a.rt.ReadBytes(a.u(1), a.u(2)); a.rt.WriteBytes(a.u(0), b.data(), b.size()); return a.u(0); };
    h["memset"] = [](Args& a) { std::vector<uint8_t> b(a.u(2), (uint8_t)a.u(1)); a.rt.WriteBytes(a.u(0), b.data(), b.size()); return a.u(0); };
    h["memcmp"] = [](Args& a) { auto x = a.rt.ReadBytes(a.u(0), a.u(2)), y = a.rt.ReadBytes(a.u(1), a.u(2)); int c = memcmp(x.data(), y.data(), x.size()); return (uint32_t)(c < 0 ? -1 : c > 0); };
    h["memchr"] = [](Args& a) { auto x = a.rt.ReadBytes(a.u(0), a.u(2)); for (size_t i = 0; i < x.size(); i++) if (x[i] == (uint8_t)a.u(1)) return a.u(0) + (uint32_t)i; return 0u; };
    h["memrchr"] = [](Args& a) { for (int i = a.s(2) - 1; i >= 0; i--) if (a.rt.ReadU8(a.u(0) + i) == (uint8_t)a.u(1)) return a.u(0) + i; return 0u; };
    h["memchrend"] = [](Args& a) { for (int i = 0; i < a.s(2); i++) if (a.rt.ReadU8(a.u(0) + i) == (uint8_t)a.u(1)) return a.u(0) + i; return a.u(0) + a.u(2); };
    h["memrchrbegin"] = [](Args& a) { for (int i = a.s(2) - 1; i >= 0; i--) if (a.rt.ReadU8(a.u(0) + i) == (uint8_t)a.u(1)) return a.u(0) + i; return a.u(0); };
    h["memstr"] = [](Args& a) { std::string hay((char*)a.rt.ReadBytes(a.u(0), a.u(2)).data(), a.u(2)); auto p = hay.find(a.str(1)); return p == std::string::npos ? 0u : a.u(0) + (uint32_t)p; };

    h["strcpy"] = [put](Args& a) { put(a, a.u(0), a.str(1)); return a.u(0); };
    h["strcat"] = [put](Args& a) { std::string d = a.str(0); put(a, a.u(0), d + a.str(1)); return a.u(0); };
    h["strcmp"] = [](Args& a) { int c = strcmp(a.str(0).c_str(), a.str(1).c_str()); return (uint32_t)(c < 0 ? -1 : c > 0); };
    h["strlen"] = [](Args& a) { return (uint32_t)a.str(0).size(); };
    h["strchr"] = [](Args& a) { auto s = a.str(0); char c = (char)a.u(1); if (c == 0) return a.u(0) + (uint32_t)s.size(); auto p = s.find(c); return p == std::string::npos ? 0u : a.u(0) + (uint32_t)p; };
    h["strrchr"] = [](Args& a) { auto s = a.str(0); auto p = s.rfind((char)a.u(1)); return p == std::string::npos ? 0u : a.u(0) + (uint32_t)p; };
    h["strchrend"] = [](Args& a) { auto s = a.str(0); auto p = s.find((char)a.u(1)); return a.u(0) + (uint32_t)(p == std::string::npos ? s.size() : p); };
    h["strchrsend"] = [](Args& a) { auto s = a.str(0); auto p = s.find_first_of(a.str(1)); return a.u(0) + (uint32_t)(p == std::string::npos ? s.size() : p); };
    h["strncpy"] = [](Args& a) { std::string s = a.str(1); s.resize(a.u(2), '\0'); a.rt.WriteBytes(a.u(0), s.data(), s.size()); return a.u(0); };
    h["strncmp"] = [](Args& a) { int c = strncmp(a.str(0).c_str(), a.str(1).c_str(), a.u(2)); return (uint32_t)(c < 0 ? -1 : c > 0); };
    h["stricmp"] = [](Args& a) { int c = strcasecmp(a.str(0).c_str(), a.str(1).c_str()); return (uint32_t)(c < 0 ? -1 : c > 0); };
    h["strnicmp"] = [](Args& a) { int c = strncasecmp(a.str(0).c_str(), a.str(1).c_str(), a.u(2)); return (uint32_t)(c < 0 ? -1 : c > 0); };
    h["strstr"] = [](Args& a) { auto s = a.str(0); auto p = s.find(a.str(1)); return p == std::string::npos ? 0u : a.u(0) + (uint32_t)p; };
    h["stristr"] = [](Args& a) { auto s = a.str(0), n = a.str(1); for (auto& c : s) c = (char)tolower(c); for (auto& c : n) c = (char)tolower(c); auto p = s.find(n); return p == std::string::npos ? 0u : a.u(0) + (uint32_t)p; };
    h["strdup"] = [](Args& a) { return a.rt.AllocCString(a.str(0)); };
    h["strbegins"] = [](Args& a) { auto p = a.str(0), s = a.str(1); return (uint32_t)(s.compare(0, p.size(), p) == 0); };
    h["strends"] = [](Args& a) { auto p = a.str(0), s = a.str(1); return (uint32_t)(s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0); };
    h["strlower"] = [put](Args& a) { auto s = a.str(0); for (auto& c : s) c = (char)tolower(c); put(a, a.u(0), s); return a.u(0); };
    h["strupper"] = [put](Args& a) { auto s = a.str(0); for (auto& c : s) c = (char)toupper(c); put(a, a.u(0), s); return a.u(0); };
    h["strexpand"] = [](Args& a) { for (int i = 0; i < a.s(1) && i < a.s(3); i++) a.rt.WriteU16(a.u(2) + 2 * i, a.rt.ReadU8(a.u(0) + i)); return 0u; };
    h["atoi"] = [](Args& a) { return (uint32_t)atoi(a.str(0).c_str()); };
    h["strtoul"] = [](Args& a) { std::string s = a.str(0); char* e; unsigned long v = strtoul(s.c_str(), &e, (int)a.u(2)); if (a.u(1)) a.rt.WriteU32(a.u(1), a.u(0) + (uint32_t)(e - s.c_str())); return (uint32_t)v; };
    h["sprintf"] = [](Args& a) {
        int ai = 2; Fmt f{[&] { return a.u(ai++); }, [&] { return a.rt.ReadCStr(a.u(ai++)); }};
        std::string s = FormatC(a.str(1), f); a.rt.WriteBytes(a.u(0), s.c_str(), s.size() + 1); return (uint32_t)s.size(); };
    h["dbgprintf"] = [](Args& a) {
        int ai = 1; Fmt f{[&] { return a.u(ai++); }, [&] { return a.rt.ReadCStr(a.u(ai++)); }};
        a.rt.Log("[guest] %s", FormatC(a.str(0), f).c_str()); return 0u; };

    // ---- wide strings (AECHAR = uint16) ----
    auto wput = [](Args& a, uint32_t dst, const std::u16string& s) { a.rt.WriteBytes(dst, s.c_str(), (s.size() + 1) * 2); };
    h["wstrcpy"] = [wput](Args& a) { wput(a, a.u(0), a.rt.ReadWStr(a.u(1))); return a.u(0); };
    h["wstrcat"] = [wput](Args& a) { wput(a, a.u(0), a.rt.ReadWStr(a.u(0)) + a.rt.ReadWStr(a.u(1))); return a.u(0); };
    h["wstrcmp"] = [](Args& a) { auto x = a.rt.ReadWStr(a.u(0)), y = a.rt.ReadWStr(a.u(1)); return (uint32_t)(x < y ? -1 : x > y); };
    h["wstrncmp"] = [](Args& a) { auto x = a.rt.ReadWStr(a.u(0)).substr(0, a.u(2)), y = a.rt.ReadWStr(a.u(1)).substr(0, a.u(2)); return (uint32_t)(x < y ? -1 : x > y); };
    h["wstricmp"] = [](Args& a) { auto x = Utf16ToUtf8(a.rt.ReadWStr(a.u(0))), y = Utf16ToUtf8(a.rt.ReadWStr(a.u(1))); int c = strcasecmp(x.c_str(), y.c_str()); return (uint32_t)(c < 0 ? -1 : c > 0); };
    h["wstrnicmp"] = [](Args& a) { auto x = Utf16ToUtf8(a.rt.ReadWStr(a.u(0))), y = Utf16ToUtf8(a.rt.ReadWStr(a.u(1))); int c = strncasecmp(x.c_str(), y.c_str(), a.u(2)); return (uint32_t)(c < 0 ? -1 : c > 0); };
    h["wstrlen"] = [](Args& a) { return (uint32_t)a.rt.ReadWStr(a.u(0)).size(); };
    h["wstrsize"] = [](Args& a) { return (uint32_t)(a.rt.ReadWStr(a.u(0)).size() + 1) * 2; };
    h["wstrchr"] = [](Args& a) { auto s = a.rt.ReadWStr(a.u(0)); auto p = s.find((char16_t)a.u(1)); return p == std::u16string::npos ? 0u : a.u(0) + 2 * (uint32_t)p; };
    h["wstrrchr"] = [](Args& a) { auto s = a.rt.ReadWStr(a.u(0)); auto p = s.rfind((char16_t)a.u(1)); return p == std::u16string::npos ? 0u : a.u(0) + 2 * (uint32_t)p; };
    h["wstrdup"] = [](Args& a) { auto s = a.rt.ReadWStr(a.u(0)); uint32_t p = a.rt.Malloc((uint32_t)(s.size() + 1) * 2); if (p) a.rt.WriteBytes(p, s.c_str(), (s.size() + 1) * 2); return p; };
    h["wstrlower"] = [wput](Args& a) { auto s = a.rt.ReadWStr(a.u(0)); for (auto& c : s) if (c < 128) c = (char16_t)tolower(c); wput(a, a.u(0), s); return 0u; };
    h["wstrupper"] = [wput](Args& a) { auto s = a.rt.ReadWStr(a.u(0)); for (auto& c : s) if (c < 128) c = (char16_t)toupper(c); wput(a, a.u(0), s); return 0u; };
    h["wstrncopyn"] = [](Args& a) {
        // (pDest, cbDest, pSrc, lenSrc): copies up to lenSrc chars (or all if <0) bounded by cbDest bytes.
        auto s = a.rt.ReadWStr(a.u(2)); if (a.s(3) >= 0 && (size_t)a.s(3) < s.size()) s.resize(a.u(3));
        size_t maxc = a.u(1) / 2 ? a.u(1) / 2 - 1 : 0; if (s.size() > maxc) s.resize(maxc);
        a.rt.WriteBytes(a.u(0), s.c_str(), (s.size() + 1) * 2); return (uint32_t)s.size(); };
    h["wstrcompress"] = [](Args& a) { for (int i = 0; i < a.s(1) && i < a.s(3); i++) a.rt.WriteU8(a.u(2) + i, (uint8_t)a.rt.ReadU16(a.u(0) + 2 * i)); return 0u; };
    h["wsprintf"] = [wput](Args& a) {
        // (pDest, nSizeBytes, pFormat, ...) -- %s consumes an AECHAR*.
        int ai = 3; Fmt f{[&] { return a.u(ai++); }, [&] { return Utf16ToUtf8(a.rt.ReadWStr(a.u(ai++))); }};
        auto s = Utf8ToUtf16(FormatC(Utf16ToUtf8(a.rt.ReadWStr(a.u(2))), f));
        size_t maxc = a.u(1) / 2 ? a.u(1) / 2 - 1 : 0; if (s.size() > maxc) s.resize(maxc);
        wput(a, a.u(0), s); return 0u; };
    h["wwritelongex"] = [wput](Args& a) {
        // (pszBuf, n, nPad, pnRemaining): write number, left-padded with zeros to nPad digits.
        char b[32]; snprintf(b, sizeof b, "%0*ld", a.s(2), (long)a.s(1));
        auto s = Utf8ToUtf16(b); a.rt.WriteBytes(a.u(0), s.data(), s.size() * 2);
        if (a.u(3)) a.rt.WriteU32(a.u(3), a.rt.ReadU32(a.u(3)) - (uint32_t)s.size());
        return a.u(0) + 2 * (uint32_t)s.size(); };
    h["strtowstr"] = [wput](Args& a) { auto s = Utf8ToUtf16(a.str(0)); size_t maxc = a.u(2) / 2 ? a.u(2) / 2 - 1 : 0; if (s.size() > maxc) s.resize(maxc); wput(a, a.u(1), s); return a.u(1); };
    h["wstrtostr"] = [put](Args& a) { auto s = Utf16ToUtf8(a.rt.ReadWStr(a.u(0))); if (s.size() + 1 > a.u(2)) s.resize(a.u(2) ? a.u(2) - 1 : 0); put(a, a.u(1), s); return a.u(1); };
    h["utf8towstr"] = [wput](Args& a) {
        // (pszIn, nLen, pszDest, nSizeDestBytes)
        std::string in = a.s(1) < 0 ? a.str(0) : std::string((char*)a.rt.ReadBytes(a.u(0), a.u(1)).data(), a.u(1));
        auto s = Utf8ToUtf16(in); size_t maxc = a.u(3) / 2 ? a.u(3) / 2 - 1 : 0; if (s.size() > maxc) s.resize(maxc);
        wput(a, a.u(2), s); return 1u; };
    h["wstrtoutf8"] = [](Args& a) {
        auto w = a.rt.ReadWStr(a.u(0)); if (a.s(1) >= 0 && (size_t)a.s(1) < w.size()) w.resize(a.u(1));
        auto s = Utf16ToUtf8(w); if (s.size() + 1 > a.u(3)) s.resize(a.u(3) ? a.u(3) - 1 : 0);
        a.rt.WriteBytes(a.u(2), s.c_str(), s.size() + 1); return 1u; };
    h["wstrtofloat"] = [](Args& a) { SetD(a, atof(Utf16ToUtf8(a.rt.ReadWStr(a.u(0))).c_str())); double d = atof(Utf16ToUtf8(a.rt.ReadWStr(a.u(0))).c_str()); uint64_t b; memcpy(&b, &d, 8); return (uint32_t)b; };
    h["floattowstr"] = [](Args& a) { double d = D(a.u(0), a.u(1)); char b[48]; snprintf(b, sizeof b, "%g", d); auto s = Utf8ToUtf16(b); size_t maxc = a.u(3) / 2 ? a.u(3) / 2 - 1 : 0; if (s.size() > maxc) s.resize(maxc); a.rt.WriteBytes(a.u(2), s.c_str(), (s.size() + 1) * 2); return 1u; };
    h["chartype"] = [](Args& a) { uint32_t c = a.u(0) & 0xFFFF; return c < 128 ? (isalpha((int)c) ? 1u : isdigit((int)c) ? 2u : isspace((int)c) ? 3u : 0u) : 0u; };
    h["OEMStrLen"] = [](Args& a) { return (uint32_t)a.str(0).size(); };
    h["OEMStrSize"] = [](Args& a) { return (uint32_t)a.str(0).size() + 1; };

    // ---- memory ----
    h["malloc"] = [](Args& a) { uint32_t p = a.rt.Malloc(a.u(0)); if (p) { std::vector<uint8_t> z(a.rt.heap().SizeOf(p), 0); a.rt.WriteBytes(p, z.data(), z.size()); } return p; };
    h["free"] = [](Args& a) { a.rt.Free(a.u(0)); return 0u; };
    h["sysfree"] = h["free"];
    h["realloc"] = [](Args& a) { return a.rt.heap().Realloc(a.u(0), a.u(1), a.rt.cpu()); };
    h["GetRAMFree"] = [](Args& a) { if (a.u(0)) a.rt.WriteU32(a.u(0), a.rt.heap().total()); if (a.u(1)) a.rt.WriteU32(a.u(1), a.rt.heap().largest_free()); return a.rt.heap().free_bytes(); };
    h["GetFSFree"] = [](Args& a) { if (a.u(0)) a.rt.WriteU32(a.u(0), 0x800000); return 0x600000u; };

    // ---- system ----
    h["GetAEEVersion"] = [](Args& a) {
        if (a.u(0) && a.s(1) > 0) { std::string v = "1.1.0"; if ((int)v.size() + 1 > a.s(1)) v.resize(a.s(1) - 1); a.rt.WriteBytes(a.u(0), v.c_str(), v.size() + 1); }
        return 0x01010000u; };
    h["GetAppInstance"] = [](Args& a) { return a.rt.applet_ptr(); };
    h["SetupNativeImage"] = [](Args& a) { return a.u(1); };
    h["f_op"] = [](Args& a) {
        double x = D(a.u(0), a.u(1)), y = D(a.u(2), a.u(3)), r = 0; int t = (int)a.u(4);
        switch (t) { case 0: r = x + y; break; case 1: r = x - y; break; case 2: r = x * y; break; case 3: r = y != 0 ? x / y : 0; break; }
        uint64_t b; memcpy(&b, &r, 8); a.hi = (uint32_t)(b >> 32); return (uint32_t)b; };
    h["f_cmp"] = [](Args& a) {
        double x = D(a.u(0), a.u(1)), y = D(a.u(2), a.u(3)); int t = (int)a.u(4);
        switch (t) { case 4: return (uint32_t)(x < y); case 5: return (uint32_t)(x <= y); case 6: return (uint32_t)(x == y); case 7: return (uint32_t)(x > y); case 8: return (uint32_t)(x >= y); }
        return 0u; };
    h["LocalTimeOffset"] = [](Args& a) { if (a.u(0)) a.rt.WriteU8(a.u(0), 0); time_t t = time(nullptr); struct tm lt; localtime_r(&t, &lt); return (uint32_t)lt.tm_gmtoff; };
    h["GetRand"] = [](Args& a) { static std::mt19937 g{std::random_device{}()}; for (int i = 0; i < a.s(1); i++) a.rt.WriteU8(a.u(0) + i, (uint8_t)g()); return 0u; };
    h["GetTimeMS"] = [](Args& a) { return (uint32_t)a.rt.NowMs(); };
    h["GetUpTimeMS"] = h["GetTimeMS"];
    h["GetTimeSeconds"] = [](Args&) { return (uint32_t)((int64_t)time(nullptr) - kBrewEpoch); };
    h["GetJulianDate"] = [](Args& a) {
        time_t t = (time_t)(a.u(0) + kBrewEpoch); struct tm lt; localtime_r(&t, &lt);
        uint32_t p = a.u(1);
        a.rt.WriteU16(p, lt.tm_year + 1900); a.rt.WriteU16(p + 2, lt.tm_mon + 1); a.rt.WriteU16(p + 4, lt.tm_mday);
        a.rt.WriteU16(p + 6, lt.tm_hour); a.rt.WriteU16(p + 8, lt.tm_min); a.rt.WriteU16(p + 10, lt.tm_sec);
        a.rt.WriteU16(p + 12, (lt.tm_wday + 6) % 7);   // BREW: 0 = Monday
        return 0u; };
    h["inet_aton"] = [](Args& a) { unsigned b[4]; if (sscanf(a.str(0).c_str(), "%u.%u.%u.%u", &b[0], &b[1], &b[2], &b[3]) != 4) return 0u; a.rt.WriteU32(a.u(1), (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]); return 1u; };
    h["inet_ntoa"] = [](Args& a) { char b[32]; uint32_t v = a.u(0); snprintf(b, sizeof b, "%u.%u.%u.%u", v >> 24, (v >> 16) & 255, (v >> 8) & 255, v & 255); std::string s = b; if ((int)s.size() + 1 > a.s(2)) s.resize(std::max(0, a.s(2) - 1)); a.rt.WriteBytes(a.u(1), s.c_str(), s.size() + 1); return 0u; };
    h["swapl"] = [](Args& a) { return __builtin_bswap32(a.u(0)); };
    h["swaps"] = [](Args& a) { return (uint32_t)__builtin_bswap16((uint16_t)a.u(0)); };

    // Lay the table out in the vtable arena so it survives applet resets.
    constexpr size_t N = sizeof(kHelperNames) / sizeof(kHelperNames[0]);
    helper_table_ = vt_ptr_;
    for (size_t i = 0; i < N; i++) {
        auto it = h.find(kHelperNames[i]);
        std::string nm = std::string("AEE.") + kHelperNames[i];
        Fn fn = it != h.end() ? it->second : Fn([nm, this](Args&) {
            if (std::find(unimplemented.begin(), unimplemented.end(), nm) == unimplemented.end()) { unimplemented.push_back(nm); Log("[hle] unimplemented helper %s", nm.c_str()); }
            return 0u; });
        WriteU32(vt_ptr_, RegisterFunction(nm, std::move(fn)));
        vt_ptr_ += 4;
    }
    (void)rt;
}

} // namespace durendal
