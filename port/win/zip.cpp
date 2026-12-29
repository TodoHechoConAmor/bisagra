#include "zip.h"
#include "win.h"
#include <cstring>
#include <set>
// Deflate (RFC 1951). Todo está en memoria y se sabe cuánto ha de medir: si no sale justo eso, está mal.
namespace {
struct Codigo {                                             // de Huffman: 10 bits de una vez, y los más largos bit a bit
    uint16_t rapida[1024], cuenta[16], orden[288];
    void haz(const uint8_t* largo, int n) {
        std::memset(rapida, 0, sizeof rapida); std::memset(cuenta, 0, sizeof cuenta);
        for (int i = 0; i < n; ++i) ++cuenta[largo[i]];
        cuenta[0] = 0;
        uint16_t at[16] = {};
        uint32_t cod[16] = {}, c = 0;
        for (int i = 1; i < 16; ++i) { at[i] = (uint16_t)(at[i - 1] + cuenta[i - 1]); c = (c + cuenta[i - 1]) << 1; cod[i] = c; }
        for (int i = 0; i < n; ++i) if (const int l = largo[i]) {
            orden[at[l]++] = (uint16_t)i;
            uint32_t v = cod[l]++, r = 0;
            if (l > 10) continue;
            for (int k = 0; k < l; ++k) { r = r << 1 | (v & 1); v >>= 1; }
            for (; r < 1024; r += 1u << l) rapida[r] = (uint16_t)(i << 4 | l);
        }
    }
};
struct Infla {
    const uint8_t *p, *e;
    uint64_t bits = 0;
    int hay = 0;
    bool mal = false;
    void llena() { while (hay <= 56) { if (p < e) bits |= (uint64_t)*p++ << hay; else if (hay <= 0) mal = true; hay += 8; if (p >= e && hay > 48) break; } }
    uint32_t toma(int n) { if (hay < n) llena(); const uint32_t v = (uint32_t)(bits & ((1ull << n) - 1)); bits >>= n; hay -= n; return v; }
    int lee(const Codigo& c) {
        if (hay < 15) llena();
        if (const uint16_t r = c.rapida[bits & 1023]) { bits >>= r & 15; hay -= r & 15; return r >> 4; }
        int v = 0, primero = 0, i = 0;
        for (int l = 1; l < 16; ++l) {
            v |= (int)(bits & 1); bits >>= 1; --hay;
            if (v - primero < c.cuenta[l]) return c.orden[i + v - primero];
            i += c.cuenta[l]; primero = (primero + c.cuenta[l]) << 1; v <<= 1;
        }
        mal = true;
        return 0;
    }
};
}
static bool infla(const uint8_t* de, size_t n, std::string& a) {
    static const uint16_t lb[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}, db[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t lx[] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0}, dx[] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13}, ord[] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    Infla z{de, de + n};
    size_t o = 0;
    for (bool fin = false; !fin;) {
        fin = z.toma(1);
        const uint32_t tipo = z.toma(2);
        if (tipo == 0) {
            z.toma(z.hay & 7);
            const uint32_t l = z.toma(16), c = z.toma(16);
            if ((l ^ c) != 0xFFFF || a.size() - o < l) return false;
            for (uint32_t i = 0; i < l && !z.mal; ++i) a[o++] = (char)z.toma(8);
        } else if (tipo == 3) return false;
        else {
            Codigo cl, cd;
            uint8_t t[320] = {};
            if (tipo == 1) {
                for (int i = 0; i < 288; ++i) t[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
                cl.haz(t, 288);
                std::memset(t, 5, 30);
                cd.haz(t, 30);
            } else {
                const int nl = (int)z.toma(5) + 257, nd = (int)z.toma(5) + 1, nc = (int)z.toma(4) + 4;
                if (nl > 286 || nd > 30) return false;
                for (int i = 0; i < nc; ++i) t[ord[i]] = (uint8_t)z.toma(3);
                Codigo c;
                c.haz(t, 19);
                std::memset(t, 0, sizeof t);
                for (int i = 0; i < nl + nd;) {
                    const int s = z.lee(c);
                    if (z.mal) return false;
                    if (s < 16) { t[i++] = (uint8_t)s; continue; }
                    if (s == 16 && !i) return false;
                    const uint8_t v = s == 16 ? t[i - 1] : 0;
                    int r = s == 16 ? 3 + (int)z.toma(2) : s == 17 ? 3 + (int)z.toma(3) : 11 + (int)z.toma(7);
                    if (i + r > nl + nd) return false;
                    while (r--) t[i++] = v;
                }
                cl.haz(t, nl); cd.haz(t + nl, nd);
            }
            for (;;) {
                const int s = z.lee(cl);
                if (z.mal) return false;
                if (s < 256) { if (o >= a.size()) return false; a[o++] = (char)s; continue; }
                if (s == 256) break;
                if (s > 285) return false;
                size_t l = lb[s - 257] + z.toma(lx[s - 257]);
                const int d = z.lee(cd);
                if (d > 29) return false;
                const size_t lejos = db[d] + z.toma(dx[d]);
                if (z.mal || lejos > o || a.size() - o < l) return false;
                for (; l; --l, ++o) a[o] = a[o - lejos];
            }
        }
        if (z.mal) return false;
    }
    return o == a.size();
}
static uint32_t n4(const std::string& z, size_t a) { uint32_t v; std::memcpy(&v, z.data() + a, 4); return v; }
static uint32_t n2(const std::string& z, size_t a) { uint16_t v; std::memcpy(&v, z.data() + a, 2); return v; }
static uint32_t crc(const std::string& d) {
    static uint32_t t[256];
    if (!t[1]) for (uint32_t i = 0; i < 256; ++i) { uint32_t k = i; for (int j = 0; j < 8; ++j) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1; t[i] = k; }
    uint32_t c = ~0u;
    for (unsigned char x : d) c = t[(c ^ x) & 255] ^ (c >> 8);
    return ~c;
}
bool zip_saca(const std::string& z, const std::string& carpeta, const std::function<void(double)>& va) {
    namespace fs = std::filesystem;
    const size_t fin = z.rfind(std::string("PK\5\6", 4));
    if (fin == std::string::npos || fin + 22 > z.size()) return false;
    const uint32_t cuantos = n2(z, fin + 10), largo = n4(z, fin + 12);
    const size_t dir = fin - largo, base = dir - n4(z, fin + 16);          // (el .zip puede ir detrás de otra cosa)
    if (largo > fin || n4(z, fin + 16) > dir) return false;
    size_t p = dir;
    std::set<std::string> hechas;
    for (uint32_t i = 0; i < cuantos; ++i) {
        if (p + 46 > fin || n4(z, p) != 0x02014b50) return false;
        const uint32_t met = n2(z, p + 10), suma = n4(z, p + 16), com = n4(z, p + 20), sin = n4(z, p + 24), nl = n2(z, p + 28);
        const size_t cab = base + n4(z, p + 42);
        if (p + 46 + nl > fin) return false;
        const std::string nombre = z.substr(p + 46, nl);
        p += 46 + nl + n2(z, p + 30) + n2(z, p + 32);
        if (nombre.empty() || nombre[0] == '/' || nombre.find_first_of(":\\") != std::string::npos || ("/" + nombre + "/").find("/../") != std::string::npos) return false;
        const fs::path a = fs::path(W(carpeta)) / fs::path(W(nombre));
        std::error_code e;
        if (nombre.back() == '/') { fs::create_directories(a, e); if (e) return false; continue; }
        const std::string madre = U(a.parent_path().wstring());
        if (hechas.insert(madre).second) { fs::create_directories(a.parent_path(), e); if (e) return false; }
        if (cab + 30 > z.size() || n4(z, cab) != 0x04034b50) return false;
        const size_t at = cab + 30 + n2(z, cab + 26) + n2(z, cab + 28);
        if (at + com > z.size()) return false;
        std::string d(sin, 0);
        if (met == 0 && com == sin) d.assign(z, at, sin);
        else if (met != 8 || !infla((const uint8_t*)z.data() + at, com, d)) return false;
        if (crc(d) != suma) return false;
        FILE* f = _wfopen(a.c_str(), L"wb");
        const bool ok = f && std::fwrite(d.data(), 1, d.size(), f) == d.size();
        if (f && std::fclose(f)) return false;
        if (!ok) return false;
        if (va) va((double)(i + 1) / cuantos);
    }
    return true;
}
