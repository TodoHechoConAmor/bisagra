// Lo que comparten Windows y Android (util.h): hexadecimal, base64 y JSON.
#include "util.h"
#include <cmath>
#include <cstdio>
#include <cstring>

std::string hex(const std::string& d) { std::string r; char t[3]; for (unsigned char c : d) { std::snprintf(t, 3, "%02x", c); r += t; } return r; }
static const char k64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string b64(const std::string& d) {
    std::string r;
    for (size_t i = 0; i < d.size(); i += 3) {
        uint32_t v = 0;
        for (size_t j = 0; j < 3; ++j) v = v << 8 | (i + j < d.size() ? (uint8_t)d[i + j] : 0);
        for (size_t j = 0; j < 4; ++j) r += j <= d.size() - i ? k64[v >> (18 - 6 * j) & 63] : '=';
    }
    return r;
}
bool unb64(const std::string& s, std::string& d) {
    d.clear();
    if (s.empty() || s.size() % 4) return false;
    for (size_t i = 0; i < s.size(); i += 4) {
        uint32_t v = 0;
        int pad = 0;
        for (size_t j = 0; j < 4; ++j) {
            const char c = s[i + j];
            const char* p = c ? std::strchr(k64, c) : nullptr;
            if (c == '=' && i + 4 == s.size() && j >= 2) ++pad; else if (!p || pad) return false;
            v = v << 6 | (uint32_t)(p ? p - k64 : 0);
        }
        for (int j = 0; j < 3 - pad; ++j) d += (char)(v >> (16 - 8 * j));
    }
    return true;
}

// UTF-8 <-> UTF-16; lo que no es válido queda en U+FFFD
std::u16string u16(const std::string& s) {
    std::u16string r;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = (uint8_t)s[i];
        int n = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
        uint32_t v = n <= 0 ? c : c & (0x3F >> n);
        size_t k = 1;
        for (; n > 0 && k <= (size_t)n && i + k < s.size() && ((uint8_t)s[i + k] & 0xC0) == 0x80; ++k) v = v << 6 | ((uint8_t)s[i + k] & 0x3F);
        if (n < 0 || k != (size_t)n + 1 || (n == 2 && (v < 0x800 || (v >= 0xD800 && v < 0xE000))) || (n == 3 && (v < 0x10000 || v > 0x10FFFF))) v = 0xFFFD;
        i += k;
        if (v < 0x10000) r += (char16_t)v; else { v -= 0x10000; r += (char16_t)(0xD800 + (v >> 10)); r += (char16_t)(0xDC00 + (v & 0x3FF)); }
    }
    return r;
}
std::string u8(const std::u16string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); ++i) {
        uint32_t v = s[i];
        if (v >= 0xD800 && v < 0xDC00 && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) v = 0x10000 + ((v - 0xD800) << 10) + (s[++i] - 0xDC00);
        else if (v >= 0xD800 && v < 0xE000) v = 0xFFFD;
        if (v < 0x80) r += (char)v;
        else if (v < 0x800) { r += (char)(0xC0 | v >> 6); r += (char)(0x80 | (v & 63)); }
        else if (v < 0x10000) { r += (char)(0xE0 | v >> 12); r += (char)(0x80 | (v >> 6 & 63)); r += (char)(0x80 | (v & 63)); }
        else { r += (char)(0xF0 | v >> 18); r += (char)(0x80 | (v >> 12 & 63)); r += (char)(0x80 | (v >> 6 & 63)); r += (char)(0x80 | (v & 63)); }
    }
    return r;
}

// ---- JSON ----
const Json& Json::operator[](const char* k) const { static const Json nada; auto i = o.find(k); return i == o.end() ? nada : i->second; }
std::string Json::texto(size_t max) const { return tipo == Texto && u16(s).size() <= max ? s : ""; }
static std::string cita(const std::string& x) {
    const std::string s = u8(u16(x));                         // (siempre UTF-8 válido: un Mac no lee otra cosa)
    std::string r = "\"";
    char t[8];
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { r += '\\'; r += (char)c; }
        else if (c < 32) { std::snprintf(t, sizeof t, "\\u%04x", c); r += t; }
        else r += (char)c;
    }
    return r + "\"";
}
std::string Json::dump() const {
    std::string r;
    switch (tipo) {
    case Nada: return "null";
    case Bool: return n ? "true" : "false";
    case Num: { char t[40]; std::snprintf(t, sizeof t, n == std::floor(n) && std::fabs(n) < 9e15 ? "%.0f" : "%.17g", n); return t; }
    case Texto: return cita(s);
    case Lista: for (auto& x : l) r += (r.empty() ? "" : ",") + x.dump(); return "[" + r + "]";
    case Objeto: for (auto& x : o) r += (r.empty() ? "" : ",") + cita(x.first) + ":" + x.second.dump(); return "{" + r + "}";
    }
    return r;
}
namespace {
struct Lector {
    const char *p, *e;
    void sp() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p; }
    bool lit(const char* t) { const size_t n = std::strlen(t); if ((size_t)(e - p) < n || std::memcmp(p, t, n)) return false; p += n; return true; }
    bool u4(unsigned& v) {
        if (e - p < 4) return false;
        v = 0;
        for (int i = 0; i < 4; ++i) { const char c = *p++; const int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (d < 0) return false; v = v << 4 | (unsigned)d; }
        return true;
    }
    bool str(std::string& s) {
        if (p >= e || *p != '"') return false;
        for (++p; p < e && *p != '"';) {
            if (*p != '\\') { s += *p++; continue; }
            if (++p >= e) return false;
            const char c = *p++;
            if (c == 'u') {
                unsigned a, b;
                if (!u4(a)) return false;
                std::u16string w(1, (char16_t)a);
                if (a >> 10 == 0x36 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; if (!u4(b)) return false; w += (char16_t)b; }
                s += u8(w);
            } else { const char* k = std::strchr("n\nt\tr\rb\bf\f", c); s += k && c != '/' && c != '"' && c != '\\' ? k[1] : c; }
        }
        return p < e && *p++ == '"';
    }
    bool val(Json& j, int hondo) {
        sp();
        if (p >= e || hondo > 30) return false;
        if (*p == '"') { j.tipo = Json::Texto; return str(j.s); }
        if (*p == '{' || *p == '[') {
            const bool ob = *p++ == '{';
            j.tipo = ob ? Json::Objeto : Json::Lista;
            const char fin = ob ? '}' : ']';
            sp();
            if (p < e && *p == fin) { ++p; return true; }
            for (;;) {
                Json v;
                std::string k;
                sp();
                if (ob) { if (!str(k)) return false; sp(); if (p >= e || *p++ != ':') return false; }
                if (!val(v, hondo + 1)) return false;
                if (ob) j.o[k] = std::move(v); else j.l.push_back(std::move(v));
                sp();
                if (p >= e) return false;
                const char c = *p++;
                if (c == fin) return true;
                if (c != ',') return false;
            }
        }
        if (lit("true")) { j = Json(true); return true; }
        if (lit("false")) { j = Json(false); return true; }
        if (lit("null")) return true;
        std::string t;
        while (p < e && (std::strchr("+-.eE", *p) || (*p >= '0' && *p <= '9')) && *p) t += *p++;
        char* f = nullptr;
        j.tipo = Json::Num;
        j.n = std::strtod(t.c_str(), &f);
        return !t.empty() && !*f;
    }
};
}
bool Json::parse(const std::string& s, Json& j) { j = Json(); Lector l{s.data(), s.data() + s.size()}; if (!l.val(j, 0)) return false; l.sp(); return l.p == l.e; }
