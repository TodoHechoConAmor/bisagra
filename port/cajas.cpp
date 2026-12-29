// El formato: el de Blanco 2 / Negro 2 (90 bloques con CRC16 y un índice, con espejo en 0xC5000) más lo del hack: dos
// bloques B2DEXEXT (0x80000 y 0xA0000) con la Pokédex ampliada y dos SHA-256, uno de la partida y otro del propio bloque.
#include "cajas.h"
#ifdef _WIN32
#include "win/sha256.h"
#elif defined(__ANDROID__)
#include "android/sha256.h"
#else
#include <CommonCrypto/CommonDigest.h>
#endif
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

static const struct { uint32_t off, len; } kBlk[90] = {{0x0, 0x3E0}, {0x400, 0xFF0}, {0x1400, 0xFF0}, {0x2400, 0xFF0}, {0x3400, 0xFF0}, {0x4400, 0xFF0}, {0x5400, 0xFF0}, {0x6400, 0xFF0}, {0x7400, 0xFF0}, {0x8400, 0xFF0}, {0x9400, 0xFF0}, {0xA400, 0xFF0}, {0xB400, 0xFF0}, {0xC400, 0xFF0}, {0xD400, 0xFF0}, {0xE400, 0xFF0}, {0xF400, 0xFF0}, {0x10400, 0xFF0}, {0x11400, 0xFF0}, {0x12400, 0xFF0}, {0x13400, 0xFF0}, {0x14400, 0xFF0}, {0x15400, 0xFF0}, {0x16400, 0xFF0}, {0x17400, 0xFF0}, {0x18400, 0x9EC}, {0x18E00, 0x534}, {0x19400, 0xB0}, {0x19500, 0xA8}, {0x19600, 0x1338}, {0x1AA00, 0x7C4}, {0x1B200, 0xD54}, {0x1C000, 0x94}, {0x1C100, 0x658}, {0x1C800, 0xA94}, {0x1D300, 0x1AC}, {0x1D500, 0x3EC}, {0x1D900, 0x5C}, {0x1DA00, 0x1E0}, {0x1DC00, 0xA8}, {0x1DD00, 0x460}, {0x1E200, 0x1400}, {0x1F700, 0x2A4}, {0x1FA00, 0xE0}, {0x1FB00, 0x34C}, {0x1FF00, 0x4E0}, {0x20400, 0xF8}, {0x20500, 0x2FC}, {0x20800, 0x94}, {0x20900, 0x35C}, {0x20D00, 0x1D4}, {0x20F00, 0x1E0}, {0x21100, 0xF0}, {0x21200, 0x1B4}, {0x21400, 0x4DC}, {0x21900, 0x34}, {0x21A00, 0x3C}, {0x21B00, 0x1AC}, {0x21D00, 0xB90}, {0x22900, 0xAC}, {0x22A00, 0x850}, {0x23300, 0x284}, {0x23600, 0x10}, {0x23700, 0xA8}, {0x23800, 0x16C}, {0x23A00, 0x80}, {0x23B00, 0xFC}, {0x23C00, 0x16A8}, {0x25300, 0x498}, {0x25800, 0x60}, {0x25900, 0xFC}, {0x25A00, 0x3E4}, {0x25E00, 0xF0}, {0x25F00, 0xFF0}, {0x26F00, 0xFF0}, {0x27F00, 0xFF0}, {0x28F00, 0xFF0}, {0x29F00, 0xFF0}, {0x2AF00, 0xFF0}, {0x2BF00, 0xFF0}, {0x2CF00, 0xFF0}, {0x2DF00, 0xFF0}, {0x2EF00, 0xFF0}, {0x2FF00, 0xFF0}, {0x30F00, 0xFF0}, {0x31F00, 0xFF0}, {0x32F00, 0xFF0}, {0x33F00, 0xFF0}, {0x34F00, 0xFF0}, {0x35F00, 0x290}};
enum { INDEX = 0x36200, INDEX_END = 0x362C4, INDEX_CRC = 0x362C2, MIRROR = 0xC5000, MAIN = 0x36300,
       EXT_LEN = 0x46E8, EXT = 0x80, DEX_BLK = 54, TRAINER_BLK = 27 };
static uint16_t r16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t r32(const uint8_t* p) { return r16(p) | (uint32_t)r16(p + 2) << 16; }
static void w16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void w32(uint8_t* p, uint32_t v) { w16(p, v); w16(p + 2, v >> 16); }
static uint16_t crc16(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFF;
    while (n--) { c ^= (uint32_t)*p++ << 8; for (int i = 0; i < 8; ++i) c = c & 0x8000 ? c << 1 ^ 0x1021 : c << 1; }
    return (uint16_t)c;
}

// ---- la ROM ----
using Bytes = std::vector<uint8_t>;
static std::vector<Bytes> g_personal, g_evo, g_icons, g_exp;
static std::vector<std::u16string> g_species, g_items, g_moves, g_abil;
static Bytes g_pal, g_iconpal, g_forms, g_newpal;

static std::vector<Bytes> narc(const uint8_t* d, size_t size) {
    std::vector<Bytes> v;
    if (size < 0x1C || std::memcmp(d, "NARC", 4)) return v;
    const uint32_t n = r16(d + 0x18), btaf = r32(d + 0x14);
    if (0x10 + (size_t)btaf + 8 > size) return v;
    size_t o = 0x10 + btaf;
    o += r32(d + o + 4) + 8;
    for (uint32_t i = 0; i < n; ++i) {
        const size_t a = o + r32(d + 0x1C + 8 * i), b = o + r32(d + 0x20 + 8 * i);
        if (a > b || b > size) return {};
        v.emplace_back(d + a, d + b);
    }
    return v;
}
static std::vector<std::u16string> text(const Bytes& d) {
    std::vector<std::u16string> r;
    if (d.size() < 20) return r;
    const uint32_t nl = r16(&d[2]), so = r32(&d[12]);
    for (uint32_t i = 0; i < nl && so + 12 + 8 * i <= d.size(); ++i) {
        const size_t off = so + r32(&d[so + 4 + 8 * i]), n = r16(&d[so + 8 + 8 * i]);
        uint16_t k = (uint16_t)(0x7C89 + i * 0x2983);
        std::u16string w;
        for (size_t j = 0; j < n && off + 2 * j + 2 <= d.size(); ++j) {
            const uint16_t c = r16(&d[off + 2 * j]) ^ k;
            k = (uint16_t)(k << 3 | k >> 13);
            if (c == 0xFFFF) break;
            w += (char16_t)c;
        }
        if (!w.empty() && w[0] == 0xF100) {         // letras de 9 bits
            uint32_t b = 0; int nb = 0; bool end = false;
            std::u16string z;
            for (size_t j = 1; j < w.size() && !end; ++j) {
                b |= (uint32_t)(w[j] & 0x7FFF) << nb; nb += 15;
                while (nb >= 9 && !end) { const uint32_t c = b & 511; b >>= 9; nb -= 9; if (c == 511) end = true; else z += (char16_t)c; }
            }
            w = z;
        }
        r.push_back(w);
    }
    return r;
}
// El ARM9 va comprimido hacia atrás (BLZ); sus parámetros dicen dónde acaba.
static Bytes arm9(const Bytes& rom) {
    const uint32_t off = r32(&rom[0x20]), ram = r32(&rom[0x28]), size = r32(&rom[0x2C]);
    if ((size_t)off + size > rom.size() || size < 0x4000) return {};
    const uint8_t* a = &rom[off];
    for (uint32_t i = 28; i < 0x4000; i += 4) {
        if (r32(a + i) != 0xDEC00621u || r32(a + i + 4) != 0x2106C0DEu) continue;
        const uint32_t end = r32(a + i - 8) - ram;
        if (end < 8 || end > size) return {};
        Bytes o(a, a + end);
        const uint32_t hl = r32(&o[end - 8]), inc = r32(&o[end - 4]), len = hl & 0xFFFFFF;
        if (len > end || inc > 0x1000000) return {};
        o.resize((size_t)end + inc);
        size_t s = end - (hl >> 24), e = o.size();
        const size_t st = end - len;
        while (s > st) {
            const uint8_t f = o[--s];
            for (int k = 0; k < 8 && s > st; ++k) {
                if (f & 0x80 >> k) {
                    s -= 2;
                    const uint32_t w = r16(&o[s]), dd = (w & 0xFFF) + 3;
                    for (uint32_t n = (w >> 12) + 3; n--;) { if (!e || e - 1 + dd >= o.size()) return {}; --e; o[e] = o[e + dd]; }
                } else o[--e] = o[--s];
            }
        }
        return o;
    }
    return {};
}
bool cajas_init(const Bytes& rom) {
    static bool done, ok;
    if (done) return ok;
    done = true;
    if (rom.size() < 0x8000) return false;
    const uint32_t fnt = r32(&rom[0x40]), fat = r32(&rom[0x48]);
    if (fnt >= rom.size() || fat >= rom.size()) return false;
    // a/X/Y/Z: la carpeta raíz tiene «a», y las demás son de una cifra
    auto entry = [&](uint32_t dir, const std::string& name) -> int {
        const uint8_t* t = &rom[fnt + 8 * (dir & 0xFFF)];
        size_t o = fnt + r32(t);
        int id = r16(t + 4);
        while (o + 1 < rom.size() && rom[o]) {
            const uint32_t n = rom[o] & 127, sub = rom[o] & 128;
            const std::string s((const char*)&rom[o + 1], n);
            o += 1 + n;
            if (s == name) return sub ? r16(&rom[o]) : id;
            if (sub) o += 2; else ++id;
        }
        return -1;
    };
    auto file = [&](const char* xyz) -> std::vector<Bytes> {
        int d = entry(0xF000, "a");
        for (int i = 0; i < 3 && d >= 0; ++i) d = entry((uint32_t)d, std::string(1, xyz[i]));
        if (d < 0) return {};
        const uint32_t a = r32(&rom[fat + 8 * d]), b = r32(&rom[fat + 8 * d + 4]);
        return a < b && b <= rom.size() ? narc(&rom[a], b - a) : std::vector<Bytes>{};
    };
    const auto t = file("002");
    if (t.size() < 404) return false;
    g_items = text(t[64]); g_species = text(t[90]); g_abil = text(t[374]); g_moves = text(t[403]);
    g_icons = file("007"); g_personal = file("016"); g_exp = file("017"); g_evo = file("019");
    const Bytes a = arm9(rom);
    if (a.size() < 0xA6000 || std::memcmp(&a[0xA58DF], "B2DEX-native-v2", 16)) return false;
    g_iconpal.assign(&a[0x8C54C], &a[0x8C54C + 760]);
    g_forms.assign(&a[0xA2FD8], &a[0xA2FD8 + 0x133 * 14]);          // especie, forma, ?, icono, paleta, ...
    g_newpal.assign(&a[0xA4462], &a[0xA4462 + 0x178 * 2]);
    if (g_icons.size() > 8 && g_icons[0].size() >= 0x28 + 96) g_pal.assign(&g_icons[0][0x28], &g_icons[0][0x28] + 96);
    return ok = !g_pal.empty() && g_species.size() == 1086 && g_personal.size() == 1547 && g_evo.size() == 1547 && g_exp.size() == 8 && g_abil.size() == 414;
}
static std::string utf8(const char16_t* p, size_t max) {
    std::string s;
    for (size_t i = 0; i < max && p[i] != 0xFFFF && p[i]; ++i) {
        uint32_t c = p[i];
        if (c == 0x246D) c = 0x2642;                // los signos de macho y hembra del juego
        if (c == 0x246E) c = 0x2640;
        if (c >= 0xD800 && c < 0xE000) c = '?';
        if (c < 0x20) c = ' ';
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
        else { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    }
    return s;
}
static std::string raw(const uint8_t* p, size_t max) {
    char16_t w[32] = {};
    for (size_t i = 0; i < max && i < 32; ++i) w[i] = (char16_t)r16(p + 2 * i);
    return utf8(w, max);
}
static std::string at(const std::vector<std::u16string>& v, int i) { return i >= 0 && i < (int)v.size() ? utf8(v[i].c_str(), v[i].size()) : "?"; }
std::string item_name(int i) { return i ? at(g_items, i) : "ninguno"; }
std::string ability_name(int i) { return at(g_abil, i); }
std::string move_name(int i) { return at(g_moves, i); }
std::string nature_name(int i) {
    static const char* const n[] = {"Fuerte", "Huraña", "Audaz", "Firme", "Pícara", "Osada", "Dócil", "Plácida", "Agitada", "Floja", "Miedosa", "Activa",
        "Seria", "Alegre", "Ingenua", "Modesta", "Afable", "Mansa", "Tímida", "Alocada", "Serena", "Amable", "Grosera", "Cauta", "Rara"};
    return i >= 0 && i < 25 ? n[i] : "?";
}

// ---- un Pokémon ----
struct Plain { uint32_t pid; uint8_t b[128]; };     // los bloques A B C D en orden; b[x - 8] es el campo x del formato
static const uint8_t* order(uint32_t pid) {
    static uint8_t o[24][4];
    static bool made;
    if (!made) {
        int n = 0;
        uint8_t p[4] = {0, 1, 2, 3};
        do std::memcpy(o[n++], p, 4); while (std::next_permutation(p, p + 4));
        made = true;
    }
    return o[(pid >> 13 & 31) % 24];
}
static void crypt(const uint8_t* in, uint8_t* out, uint32_t seed) {
    for (int i = 0; i < 128; i += 2) { seed = seed * 0x41C64E6Du + 0x6073u; w16(out + i, r16(in + i) ^ seed >> 16); }
}
static uint16_t sum(const uint8_t* b) { uint32_t s = 0; for (int i = 0; i < 128; i += 2) s += r16(b + i); return (uint16_t)s; }
static bool open_pk(const Pk& k, Plain& p) {
    uint8_t t[128];
    p.pid = r32(&k[0]);
    crypt(&k[8], t, r16(&k[6]));
    if (sum(t) != r16(&k[6]) || r16(&k[4])) return false;
    const uint8_t* o = order(p.pid);
    for (int i = 0; i < 4; ++i) std::memcpy(p.b + 32 * o[i], t + 32 * i, 32);
    return r16(p.b) != 0;                           // especie 0: hueco
}
static Pk close_pk(const Plain& p) {
    Pk k{};
    uint8_t t[128];
    const uint8_t* o = order(p.pid);
    for (int i = 0; i < 4; ++i) std::memcpy(t + 32 * i, p.b + 32 * o[i], 32);
    w32(&k[0], p.pid);
    w16(&k[6], sum(p.b));
    crypt(t, &k[8], sum(p.b));
    return k;
}
static bool real_species(int s) { return (s >= 1 && s <= 649) || (s >= 710 && s < (int)g_species.size()); }
static const uint8_t* form_row(int species, int form) {
    for (size_t i = 0; i + 14 <= g_forms.size(); i += 14) if (r16(&g_forms[i]) == species && r16(&g_forms[i + 2]) == form) return &g_forms[i];
    return nullptr;
}
static int personal_of(int species, int form) {     // las formas con datos propios van detrás
    const Bytes& p = g_personal[species];
    const int first = r16(&p[0x1C]);
    return form > 0 && first && form < p[0x20] && first + form - 1 < (int)g_personal.size() ? first + form - 1 : species;
}
bool pk_info(const Pk& k, PkInfo& i) {
    Plain p;
    if (!open_pk(k, p)) return false;
    auto f = [&](int o) { return p.b + o - 8; };
    i.species = r16(f(0x08)); i.item = r16(f(0x0A));
    if (!real_species(i.species)) return false;
    const uint32_t iv = r32(f(0x38)), exp = r32(f(0x10));
    const int fl = *f(0x40);
    i.form = fl >> 3; i.gender = fl & 4 ? 2 : fl >> 1 & 1;
    i.egg = iv >> 30 & 1; i.nicked = iv >> 31;
    i.nature = *f(0x41); i.ability = *f(0x15);
    for (int m = 0; m < 4; ++m) i.moves[m] = r16(f(0x28 + 2 * m));
    i.shiny = ((p.pid >> 16 ^ p.pid ^ r16(f(0x0C)) ^ r16(f(0x0E))) & 0xFFFF) < 8;
    i.name = at(g_species, i.species);
    i.nick = raw(f(0x48), 11); i.ot = raw(f(0x68), 8);
    const Bytes& ex = g_exp[g_personal[i.species][0x15] & 7];
    i.level = 1;
    while (i.level < 100 && r32(&ex[4 * (i.level + 1)]) <= exp) ++i.level;
    return true;
}
bool pk_tradable(const Pk& k, std::string& why) {
    PkInfo i;
    Plain p;
    why = "Sus datos no son válidos para este juego.";
    if (!open_pk(k, p) || !pk_info(k, i)) return false;
    if (i.item >= (int)g_items.size() || !i.ability || i.ability >= (int)g_abil.size() || i.nature > 24 || !i.moves[0]) return false;
    for (int m : i.moves) if (m >= (int)g_moves.size()) return false;
    if (i.form && i.form >= g_personal[i.species][0x20] && !form_row(i.species, i.form)) return false;
    auto ends = [&](int o, int n) { for (int j = 0; j < n; ++j) if (r16(p.b + o - 8 + 2 * j) == 0xFFFF) return true; return false; };
    if (!ends(0x48, 11) || !ends(0x68, 8)) return false;
    if (i.form && (i.name == "Kyurem" || i.name == "Necrozma" || i.name == "Calyrex")) { why = "Está fusionado: sepáralo antes en el juego."; return false; }
    why.clear();
    return true;
}
Pk pk_received(const Pk& got, const Pk& given, std::string& evolved) {
    Plain p;
    PkInfo i, g;
    evolved.clear();
    if (!open_pk(got, p) || !pk_info(got, i)) return got;
    auto f = [&](int o) { return p.b + o - 8; };
    if (i.egg) return got;
    *f(0x14) = g_personal[personal_of(i.species, i.form)][0x14];    // la amistad vuelve a la inicial
    const int from = personal_of(i.species, i.form);
    const int other = pk_info(given, g) && !g.egg ? g.species : 0;
    for (int e = 0; e < 7 && i.item != 229 && e * 6 + 6 <= (int)g_evo[from].size(); ++e) {      // 229: Piedra Eterna
        const uint8_t* r = &g_evo[from][6 * e];
        const int how = r16(r), arg = r16(r + 2), to = r16(r + 4);
        const bool yes = how == 5 || (how == 6 && i.item && i.item == arg) || (how == 7 && ((i.species == 588 && other == 616) || (i.species == 616 && other == 588)));
        if (!yes || !real_species(to)) continue;
        const Bytes &a = g_personal[from], &b = g_personal[personal_of(to, i.form)];
        int slot = *f(0x42) & 1 ? 2 : (int)(p.pid >> 16 & 1);       // qué habilidad de las tres tenía
        if (a[0x18 + slot] != i.ability) for (int s = 0; s < 3; ++s) if (a[0x18 + s] == i.ability) { slot = s; break; }
        *f(0x15) = b[0x18 + slot] ? b[0x18 + slot] : b[0x18];
        w16(f(0x08), (uint32_t)to);
        if (how == 6) w16(f(0x0A), 0);
        if (!i.nicked) {
            const std::u16string& n = g_species[to];
            std::memset(f(0x48), 0, 22);
            size_t j = 0;
            for (; j < n.size() && j < 10; ++j) w16(f(0x48) + 2 * j, n[j]);
            w16(f(0x48) + 2 * j, 0xFFFF);
        }
        evolved = at(g_species, to);
        break;
    }
    return close_pk(p);
}
Bytes pk_icon(int sp, int form, bool egg) {
    int file, pal;
    const uint8_t* row = egg ? nullptr : form_row(sp, form);
    if (row) { file = r16(row + 6); pal = r16(row + 8); }
    else if (!egg && sp >= 710) { file = (sp - 710 + 0x2F3) * 2; pal = sp - 710 < 0x178 ? r16(&g_newpal[2 * (sp - 710)]) >> 14 : 0; }
    else {
        const int n = egg ? 0x2AB : sp;
        file = 8 + 2 * n;
        pal = g_iconpal[egg ? 0x2AD : n] & 15;
    }
    Bytes out(32 * 32 * 4);
    if (file < 0 || file >= (int)g_icons.size() || g_icons[file].size() < 0x30 + 512 || pal > 2) return out;
    const uint8_t* d = &g_icons[file][0x30];
    for (int t = 0; t < 16; ++t) for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
        const int v = d[t * 32 + y * 4 + x / 2] >> 4 * (x & 1) & 15;
        if (!v) continue;
        const uint32_t c = r16(&g_pal[2 * (16 * pal + v)]);
        uint8_t* q = &out[4 * ((t / 4 * 8 + y) * 32 + t % 4 * 8 + x)];
        for (int k = 0; k < 3; ++k) q[k] = (uint8_t)((c >> 5 * k & 31) * 255 / 31);
        q[3] = 255;
    }
    return out;
}

// ---- la partida ----
using Hash = std::array<uint8_t, 32>;
static Hash main_hash(const Bytes& d) {
    CC_SHA256_CTX c;
    Hash h;
    CC_SHA256_Init(&c);
    CC_SHA256_Update(&c, "B2DEX-native-v2", 16);
    for (uint32_t i = 0; i < 90; ++i) {
        uint8_t n[8];
        w32(n, i); w32(n + 4, kBlk[i].len);
        CC_SHA256_Update(&c, n, 8);
        CC_SHA256_Update(&c, &d[kBlk[i].off], kBlk[i].len);
    }
    CC_SHA256_Update(&c, &d[INDEX], INDEX_END - INDEX);
    CC_SHA256_Final(h.data(), &c);
    return h;
}
static Hash ext_hash(const Bytes& d, size_t b) {
    Bytes t(&d[b], &d[b] + EXT_LEN);
    std::memset(&t[0x54], 0, 32);
    Hash h;
    CC_SHA256(t.data(), (CC_LONG)t.size(), h.data());
    return h;
}
std::vector<size_t> Save::slots() const {
    std::vector<size_t> v;
    const Hash h = main_hash(d);
    for (size_t b : {(size_t)0x80000, (size_t)0xA0000})
        if (!std::memcmp(&d[b], "B2DEXEXT", 8) && !std::memcmp(&d[b + 0x34], h.data(), 32) && !std::memcmp(&d[b + 0x54], ext_hash(d, b).data(), 32)) v.push_back(b);
    return v;
}
bool Save::load(const std::string& path, std::string& why) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { why = "Aún no hay partida: guarda primero desde el menú del juego."; return false; }
    d.assign(std::istreambuf_iterator<char>(f), {});
    why = "La partida guardada no tiene el formato esperado. Guarda otra vez en el juego y vuelve a intentarlo.";
    if (d.size() != 0x100000) return false;
    for (int i = 0; i < 90; ++i) {
        const uint16_t c = crc16(&d[kBlk[i].off], kBlk[i].len);
        if (c != r16(&d[INDEX + 2 * i]) || c != r16(&d[kBlk[i].off + kBlk[i].len + 2])) return false;
    }
    if (crc16(&d[INDEX], 0xB4) != r16(&d[INDEX_CRC])) return false;
    live = slots();
    if (live.empty()) return false;
    why.clear();
    return true;
}
Pk Save::get(int box, int i) const { Pk k; std::memcpy(k.data(), &d[kBlk[1 + box].off + 136 * i], 136); return k; }
std::string Save::box_name(int b) const { return raw(&d[4 + 0x28 * b], 11); }
std::string Save::trainer() const { return raw(&d[kBlk[TRAINER_BLK].off + 4], 8); }
bool Save::find(const Pk& k, int& box, int& i) const {
    for (box = 0; box < NBOX; ++box) for (i = 0; i < BOXSIZE; ++i) if (get(box, i) == k) return true;
    return false;
}
void Save::put(int box, int i, const Pk& k) {
    std::memcpy(&d[kBlk[1 + box].off + 136 * i], k.data(), 136);
    PkInfo p;
    if (!pk_info(k, p) || p.egg) return;
    const int g = (p.gender == 1) + 2 * p.shiny;    // macho, hembra, y los dos variocolor
    auto bit = [](uint8_t* t, int n) -> bool { return t[n >> 3] >> (n & 7) & 1; };
    auto set = [](uint8_t* t, int n) { t[n >> 3] |= (uint8_t)(1 << (n & 7)); };
    if (p.species <= 649) {                         // la de siempre: capturado, visto (4) y mostrado (4)
        uint8_t* t = &d[kBlk[DEX_BLK].off];
        const int n = p.species - 1;
        set(t + 8, n);
        set(t + 0x5C + 0x54 * g, n);
        bool shown = false;
        for (int j = 0; j < 4; ++j) shown |= bit(t + 0x1AC + 0x54 * j, n);
        if (!shown) set(t + 0x1AC + 0x54 * g, n);
    }
    for (size_t b : live) {                         // la ampliada, y la copia que lleva de la otra
        uint8_t* t = &d[b + EXT];
        const int n = p.species;
        set(t, n);
        set(t + 0x200 * (1 + g), n);
        bool shown = false;
        for (int j = 0; j < 4; ++j) shown |= bit(t + 0xA00 + 0x200 * j, n);
        if (!shown) { set(t + 0xA00 + 0x200 * g, n); w16(t + 0x2000 + 2 * n, (uint32_t)p.form); }
        std::memcpy(t + 0x4000, &d[kBlk[DEX_BLK].off], kBlk[DEX_BLK].len);
    }
}
bool Save::write(const std::string& path) {
    for (int i = 0; i < 90; ++i) {
        const uint16_t c = crc16(&d[kBlk[i].off], kBlk[i].len);
        w16(&d[kBlk[i].off + kBlk[i].len + 2], c);
        w16(&d[INDEX + 2 * i], c);
    }
    w16(&d[INDEX_CRC], crc16(&d[INDEX], 0xB4));
    std::memcpy(&d[MIRROR], &d[0], MAIN);
    const Hash h = main_hash(d);
    for (size_t b : live) {
        std::memcpy(&d[b + 0x34], h.data(), 32);
        std::memcpy(&d[b + 0x54], ext_hash(d, b).data(), 32);
    }
    const std::string t = path + ".imp";
    FILE* f = std::fopen(t.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(d.data(), 1, d.size(), f) == d.size() && !std::fflush(f);
    return (std::fclose(f) == 0) && ok && !std::rename(t.c_str(), path.c_str());
}
