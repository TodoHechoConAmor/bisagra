// El modo aleatorio. Mamá lo pregunta en casa, justo después de la dificultad, y regala el Carameloraro ∞ del juego. Se
// cambia en memoria, nunca en el archivo del juego: su guion (a/0/5/6, 856) y sus textos (a/0/0/3, 173) crecen, y para
// eso los dos archivos pasan al hueco libre del final del cartucho.
//
// La respuesta queda en dos variables de guion que el juego no usa, así que va dentro de la partida. Con «sí» se cambian
// los Pokémon salvajes, los equipos de los entrenadores y los tres iniciales; el reparto sale del número de entrenador:
// la misma partida da siempre el mismo, en cualquier ordenador. Si algo no es exactamente lo esperado, no se toca nada.
#include "nds.h"
#include "arm.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>
typedef std::vector<uint8_t> Bytes;
struct Span { uint32_t at = 0, len = 0; };
Span rom_file(const Bytes& r, std::string path);    // guion.cpp
Span rom_member(const Bytes& r, Span n, uint32_t i);
bool rom_text(Bytes& r, Span f, uint32_t i, const std::u16string& s);

static constexpr uint32_t kSave = 0x23A6B4;         // la partida, en la memoria del juego
static constexpr uint32_t kVars = kSave + 0x1FF00, kId = kSave + 0x19414;
static constexpr uint16_t kAnswer = 0x41A0, kMark = 0x41A1, kMagic = 0x5A42;
static constexpr int kCandy = 887;

static uint16_t r16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t r32(const uint8_t* p) { return r16(p) | (uint32_t)r16(p + 2) << 16; }
static void w16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void w32(uint8_t* p, uint32_t v) { w16(p, v); w16(p + 2, v >> 16); }
static uint32_t count(const Bytes& r, Span n) { return n.at ? r16(&r[n.at + 24]) : 0; }

// ---- la pregunta ----------------------------------------------------------------------------
static void a16(Bytes& b, std::initializer_list<int> v) { for (int x : v) { b.push_back((uint8_t)x); b.push_back((uint8_t)(x >> 8)); } }
// Un archivo NARC con uno de sus miembros cambiado por otro más largo, que va detrás de los demás.
static Bytes regrow(const Bytes& r, Span n, uint32_t i, const Bytes& m) {
    Bytes o(r.begin() + n.at, r.begin() + n.at + n.len);
    const uint32_t names = 16 + r32(&o[20]), img = names + r32(&o[names + 4]), data = img + 8;
    if (img + r32(&o[img + 4]) != o.size()) return {};
    while ((o.size() - data) & 3) o.push_back(0xFF);
    const uint32_t a = (uint32_t)o.size() - data;
    o.insert(o.end(), m.begin(), m.end());
    while (o.size() & 3) o.push_back(0xFF);
    w32(&o[28 + 8 * i], a); w32(&o[32 + 8 * i], a + (uint32_t)m.size());
    w32(&o[8], (uint32_t)o.size()); w32(&o[img + 4], (uint32_t)o.size() - img);
    return o;
}
static Bytes add_texts(Bytes d, const std::vector<std::u16string>& t) {
    const uint32_t sec = r32(&d[12]), n = r16(&d[2]), k = (uint32_t)t.size();
    if (r16(&d[0]) != 1 || sec + r32(&d[sec]) > d.size()) return {};
    d.resize(sec + r32(&d[sec]));
    d.insert(d.begin() + sec + 4 + 8 * n, 8 * k, 0);
    for (uint32_t i = 0; i < n; ++i) w32(&d[sec + 4 + 8 * i], r32(&d[sec + 4 + 8 * i]) + 8 * k);
    for (uint32_t j = 0; j < k; ++j) {
        const uint32_t i = n + j, e = sec + 4 + 8 * i;
        w32(&d[e], (uint32_t)d.size() - sec); w16(&d[e + 4], (uint32_t)t[j].size() + 1);
        uint16_t key = (uint16_t)(0x7C89 + i * 0x2983);
        for (size_t c = 0; c <= t[j].size(); ++c) {
            a16(d, {(c < t[j].size() ? t[j][c] : 0xFFFF) ^ key});
            key = (uint16_t)(key << 3 | key >> 13);
        }
        while (d.size() & 3) d.push_back(0);
    }
    w16(&d[2], n + k); w32(&d[sec], (uint32_t)d.size() - sec); w32(&d[4], (uint32_t)d.size() - sec);
    return d;
}
static uint32_t find1(const Bytes& d, const Bytes& w) {
    uint32_t hit = ~0u;
    for (auto i = d.begin(); (i = std::search(i, d.end(), w.begin(), w.end())) != d.end(); ++i) { if (hit != ~0u) return ~0u; hit = (uint32_t)(i - d.begin()); }
    return hit;
}
static bool ask(Bytes& rom) {
    const Span scr = rom_file(rom, "a/0/5/6"), txt = rom_file(rom, "a/0/0/3"), s = rom_member(rom, scr, 856), t = rom_member(rom, txt, 173);
    if (!s.at || !t.at || s.len != 3809 || r16(&rom[t.at + 2]) != 82) return false;
    #define NL u"\uFFFE"
    static const std::u16string page(u"\uF000\uBE01\0\uFFFE", 4);
    const Bytes text = add_texts(Bytes(rom.begin() + t.at, rom.begin() + t.at + t.len), {
        u"Una cosa más..." + page + u"¿Quieres una aventura aleatoria," NL "con otros Pokémon en cada lugar?",
        u"¡Qué emoción! Ni yo sé qué Pokémon" NL "te vas a encontrar por ahí.",
        u"Muy bien, entonces todo estará" NL "donde tiene que estar.",
        u"Y llévate estos caramelos." NL "¡No se acaban nunca!"});
    // detrás de «Puedes cambiarla en Nexo Teselia»: su sitio lo toma un salto, y lo quitado se hace antes de volver
    Bytes b(rom.begin() + s.at, rom.begin() + s.at + s.len);
    Bytes was; a16(was, {0x184, 0x8020, 0x3C, 0x400, 60, 0, 1, 0, 0x4B, 0x3F, 0x24F, 0, 8, 7, 1, 8, 0, 0x65});
    const uint32_t hit = find1(b, was);
    if (text.empty() || hit == ~0u) return false;
    const uint32_t at = hit + 20, back = hit + 34;
    if (b.size() & 1) b.push_back(0);
    const uint32_t extra = (uint32_t)b.size();
    auto say = [&](int i) { a16(b, {0x3C, 0x400, 82 + i, 0, 1, 0}); };
    auto close = [&] { a16(b, {0x4B, 0x3F}); };
    say(0);
    a16(b, {0x47, 0x8010, 0x3F, 0x2A, kAnswer, 0x8010, 0x28, kMark, kMagic});               // sí (0) o no (1)
    a16(b, {0x19, 0x8010, 0}); b.insert(b.end(), {0x1F, 0, 1, 22, 0, 0, 0});                // con «sí», al otro texto
    say(2); close(); a16(b, {0x1E, 16, 0});
    say(1); close();
    say(3); close();
    a16(b, {0x09, 0x8000, 0x09, 0x8001, 0x2A, 0x8000, kCandy, 0x2A, 0x8001, 1, 0x1C, 0x0AF5, 0x0A, 0x8001, 0x0A, 0x8000, 0x3F});
    b.insert(b.end(), b.begin() + at, b.begin() + back);
    a16(b, {0x1E, 0, 0});
    w32(&b[b.size() - 4], back - (uint32_t)b.size());
    w16(&b[at], 0x1E); w32(&b[at + 2], extra - (at + 6));

    const Bytes n1 = regrow(rom, scr, 856, b), n2 = regrow(rom, txt, 173, text);
    uint32_t end = (uint32_t)rom.size();
    while (end && rom[end - 1] == 0xFF) --end;
    const uint32_t p1 = (end + 0xFFF) & ~0xFFFu, p2 = (p1 + (uint32_t)n1.size() + 0xFFF) & ~0xFFFu;
    if (n1.empty() || n2.empty() || (uint64_t)p2 + n2.size() + 0x1000 > rom.size()) return false;
    const uint32_t fat = r32(&rom[0x48]), fatn = r32(&rom[0x4C]) / 8;
    int moved = 0;
    for (uint32_t i = 0; i < fatn; ++i) for (int k = 0; k < 2; ++k) {
        const Span& f = k ? txt : scr; const Bytes& n = k ? n2 : n1; const uint32_t p = k ? p2 : p1;
        if (r32(&rom[fat + 8 * i]) != f.at || r32(&rom[fat + 8 * i + 4]) != f.at + f.len) continue;
        std::copy(n.begin(), n.end(), rom.begin() + p);
        w32(&rom[fat + 8 * i], p); w32(&rom[fat + 8 * i + 4], p + (uint32_t)n.size());
        ++moved;
        break;
    }
    if (moved != 2) return false;
    // la cabecera dice hasta dónde llega el cartucho, y el juego no lee más allá (en 0x90, de 512 en 512 KiB)
    const uint32_t used = (p2 + (uint32_t)n2.size() + 0x1FF) & ~0x1FFu, zone = (used + 0x7FFFF) >> 19;
    w32(&rom[0x80], used); w16(&rom[0x90], zone); w16(&rom[0x92], zone);
    w32(g_main + 0x3FFE80, used); w16(g_main + 0x3FFE90, zone); w16(g_main + 0x3FFE92, zone);
    return true;
}

// ---- el reparto -----------------------------------------------------------------------------
struct Rng {
    uint64_t s;
    uint32_t next() { uint64_t z = s += 0x9E3779B97F4A7C15ull; z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull; z = (z ^ z >> 27) * 0x94D049BB133111EBull; return (uint32_t)((z ^ z >> 31) >> 16); }
    uint32_t below(uint32_t n) { return next() % n; }
};
struct Mon { int bst = 0, t1 = 0, t2 = 0, min = 1, pre = 0; bool ok = false, legend = false; std::vector<int> evo; };
struct Move { int type, cat, power, acc; };
static std::vector<Mon> g_mon;                      // por especie
static std::vector<Move> g_move;
static std::vector<std::vector<std::pair<int, int>>> g_learn;      // (nivel, movimiento)
static constexpr int kNames = 1086;

static bool load(const Bytes& rom) {
    const Span per = rom_file(rom, "a/0/1/6"), lrn = rom_file(rom, "a/0/1/8"), evo = rom_file(rom, "a/0/1/9"), mov = rom_file(rom, "a/0/2/1");
    if (count(rom, per) != 1547 || count(rom, evo) != 1547 || count(rom, lrn) != 1547 || count(rom, mov) != 920) return false;
    g_mon.assign(kNames, {}); g_learn.assign(kNames, {}); g_move.assign(920, {});
    for (int i = 1; i < 920; ++i) {
        const Span m = rom_member(rom, mov, i);
        if (m.len != 36) return false;
        const uint8_t* p = &rom[m.at];
        g_move[i] = {p[0], p[2], p[3], p[4]};
    }
    std::vector<uint8_t> egg(kNames), rate(kNames);
    for (int s = 1; s < kNames; ++s) {
        if (s > 649 && s < 710) continue;           // (huecos: no son especies)
        const Span p = rom_member(rom, per, s), e = rom_member(rom, evo, s), l = rom_member(rom, lrn, s);
        if (p.len != 76 || e.len != 42) return false;
        Mon& m = g_mon[s];
        const uint8_t* q = &rom[p.at];
        for (int i = 0; i < 6; ++i) m.bst += q[i];
        m.t1 = q[6]; m.t2 = q[7]; m.ok = true; rate[s] = q[8]; egg[s] = q[0x16];
        for (uint32_t i = 0; i + 4 <= l.len && r16(&rom[l.at + i]) != 0xFFFF; i += 4) {
            const int mv = r16(&rom[l.at + i]);
            if (mv > 0 && mv < 920) g_learn[s].push_back({r16(&rom[l.at + i + 2]), mv});
        }
    }
    std::vector<int> how(kNames);
    for (int s = 1; s < kNames; ++s) if (g_mon[s].ok) {
        const Span e = rom_member(rom, evo, s);
        for (int i = 0; i < 7; ++i) {
            const int m = r16(&rom[e.at + 6 * i]), v = r16(&rom[e.at + 6 * i + 2]), t = r16(&rom[e.at + 6 * i + 4]);
            if (!m || t <= 0 || t >= kNames || !g_mon[t].ok) continue;
            g_mon[s].evo.push_back(t); g_mon[t].pre = s;
            how[t] = (m == 4 || (m >= 9 && m <= 15) || m == 23 || m == 24) && v > 1 && v <= 70 ? v : 28;
        }
    }
    // el nivel desde el que tiene sentido encontrarlo: los que evolucionan por otros medios, desde el 28
    for (int k = 0; k < 3; ++k) for (int s = 1; s < kNames; ++s) if (const int p = g_mon[s].pre) g_mon[s].min = std::max(how[s], g_mon[p].min + (g_mon[p].pre ? 6 : 0));
    // legendarios y similares: no crían, y ninguno de su familia tampoco
    for (int s = 1; s < kNames; ++s) {
        Mon& m = g_mon[s];
        if (!m.ok) continue;
        if (!m.pre && m.evo.empty()) m.legend = (egg[s] == 15 && (m.bst >= 540 || s == 1084)) ||      // (1084: Terapagos)
             (rate[s] <= 3 && m.bst >= 580);
        else {
            int root = s;
            while (g_mon[root].pre) root = g_mon[root].pre;
            std::vector<int> f{root};
            bool all = true;
            for (size_t i = 0; i < f.size() && i < 20; ++i) { all = all && egg[f[i]] == 15; f.insert(f.end(), g_mon[f[i]].evo.begin(), g_mon[f[i]].evo.end()); }
            m.legend = all;
        }
    }
    return true;
}
// Otra especie de fuerza parecida, creíble a ese nivel; con type, de ese tipo.
static int pick(int was, int level, int type, Rng& g, const std::vector<int>& used) {
    if (was <= 0 || was >= kNames || !g_mon[was].ok) return was;
    const Mon& o = g_mon[was];
    std::vector<int> c;
    for (int tol = 8; tol <= 64; tol += 8) {
        c.clear();
        for (int s = 1; s < kNames; ++s) {
            const Mon& m = g_mon[s];
            if (!m.ok || s == was || m.legend != o.legend || (m.min > level && !(m.legend && level >= 20))) continue;
            if (std::abs(m.bst - o.bst) * 100 > o.bst * tol) continue;
            if (type >= 0 && m.t1 != type && m.t2 != type) continue;
            if (std::find(used.begin(), used.end(), s) != used.end()) continue;
            c.push_back(s);
        }
        if (c.size() >= (type >= 0 ? 5u : 20u)) break;
    }
    return c.empty() ? was : c[g.below((uint32_t)c.size())];
}
// Cuatro movimientos de los que aprende por nivel: sus dos mejores ataques propios, otro de otro tipo y lo último aprendido.
static void moves(int s, int level, const uint8_t* stats, int out[4]) {
    std::vector<int> k;
    for (auto& l : g_learn[s]) if (l.first <= level && std::find(k.begin(), k.end(), l.second) == k.end()) k.push_back(l.second);
    int n = 0;
    auto has = [&](int m) { return std::find(out, out + n, m) != out + n; };
    auto best = [&](bool own) {
        int b = 0; double top = 0;
        for (int m : k) {
            const Move& v = g_move[m];
            const bool mine = v.type == g_mon[s].t1 || v.type == g_mon[s].t2;
            if (v.power < 20 || v.power > 130 || mine != own || has(m)) continue;
            bool rep = false;
            for (int i = 0; i < n; ++i) rep = rep || g_move[out[i]].type == v.type;
            const double w = v.power * (v.acc && v.acc <= 100 ? v.acc : 100) * (double)(v.cat == 1 ? stats[1] : stats[4]) * (rep ? 0.5 : 1);
            if (w > top) { top = w; b = m; }
        }
        if (b) out[n++] = b;
    };
    best(true); best(true); best(false);
    for (size_t i = k.size(); i-- && n < 4;) if (!has(k[i])) out[n++] = k[i];
    if (!n) out[n++] = 33;                          // Placaje
    while (n < 4) out[n++] = 0;
}
static bool mega(int i) { return (i >= 639 && i <= 730) || (i >= 850 && i <= 886); }

struct Patch { uint32_t at; Bytes was, now; };
static void starters(uint64_t seed, int m[9]) {     // 495..503 -> tres familias de tres fases y tipos distintos
    Rng g{seed ^ 0x1717};
    std::vector<int> c, types;
    for (int s = 1; s < kNames; ++s) {
        const Mon& a = g_mon[s];
        if (!a.ok || a.pre || a.legend || a.bst > 340 || a.evo.empty() || (s >= 495 && s <= 503)) continue;
        bool three = false, hits = false;
        for (int e : a.evo) for (int f : g_mon[e].evo) three = three || g_mon[f].bst >= 470;     // (Caterpie, no)
        for (auto& l : g_learn[s]) hits = hits || (l.first <= 5 && g_move[l.second].power > 0);
        if (three && hits) c.push_back(s);
    }
    for (int k = 0; k < 3; ++k) {
        int s = 0;
        for (int tries = 0; tries < 500; ++tries) {
            s = c[g.below((uint32_t)c.size())];
            if (std::find(types.begin(), types.end(), g_mon[s].t1) == types.end()) break;
        }
        types.push_back(g_mon[s].t1);
        std::vector<int> mid;
        for (int e : g_mon[s].evo) if (!g_mon[e].evo.empty()) mid.push_back(e);
        const int b = mid[g.below((uint32_t)mid.size())];
        m[3 * k] = s; m[3 * k + 1] = b; m[3 * k + 2] = g_mon[b].evo[g.below((uint32_t)g_mon[b].evo.size())];
    }
}
static std::vector<Patch> deal(const Bytes& rom, uint64_t seed) {
    std::vector<Patch> r;
    auto keep = [&](Span f, const Bytes& now) { r.push_back({f.at, Bytes(rom.begin() + f.at, rom.begin() + f.at + f.len), now}); };
    auto copy = [&](Span f) { return Bytes(rom.begin() + f.at, rom.begin() + f.at + f.len); };
    const Span wild = rom_file(rom, "a/1/2/7"), trd = rom_file(rom, "a/0/9/1"), trp = rom_file(rom, "a/0/9/2"), per = rom_file(rom, "a/0/1/6"), scr = rom_file(rom, "a/0/5/6");
    // los salvajes: en cada lugar, cada especie por otra
    for (uint32_t z = 0; z < count(rom, wild); ++z) {
        const Span f = rom_member(rom, wild, z);
        if (!f.at || f.len % 232) continue;
        Bytes d = copy(f);
        std::vector<int> from, low, used;
        auto each = [&](auto fn) { for (uint32_t b = 0; b < f.len; b += 232) for (int i = 0; i < 56; ++i) if (uint8_t* p = &d[b + 8 + 4 * i]; r16(p) & 0x7FF) fn(p); };
        each([&](uint8_t* p) {
            const int s = r16(p) & 0x7FF;
            const size_t k = std::find(from.begin(), from.end(), s) - from.begin();
            if (k == from.size()) { from.push_back(s); low.push_back(p[2]); } else low[k] = std::min(low[k], (int)p[2]);
        });
        Rng g{seed * 31 + z};
        for (size_t k = 0; k < from.size(); ++k) used.push_back(pick(from[k], low[k], -1, g, used));
        each([&](uint8_t* p) { w16(p, (uint32_t)used[std::find(from.begin(), from.end(), r16(p) & 0x7FF) - from.begin()]); });
        keep(f, d);
    }
    // los iniciales, en los guiones que los dan o los nombran
    int st[9];
    starters(seed, st);
    for (int i : {794, 808, 854, 878}) {
        const Span f = rom_member(rom, scr, (uint32_t)i);
        if (!f.at) continue;
        Bytes d = copy(f);
        for (size_t o = 0; o + 6 <= d.size(); ++o) {
            const int op = r16(&d[o]), a = r16(&d[o + 2]), v = r16(&d[o + 4]);
            if (op == 0x08 && a >= 495 && a <= 503 && v == 0x11) { w16(&d[o + 2], (uint32_t)st[a - 495]); o += 5; }
            else if (op == 0x28 && a == 0x8025 && v >= 495 && v <= 503) { w16(&d[o + 4], (uint32_t)st[v - 495]); o += 5; }
            else if (op == 0x57 && (a & 0xFF) < 8 && o + 5 <= d.size()) {
                const int s = r16(&d[o + 3]);
                if (s >= 495 && s <= 503) { w16(&d[o + 3], (uint32_t)st[s - 495]); o += 4; }
            }
        }
        keep(f, d);
    }
    // ... y al elegirlos el juego enseña los suyos: que se sepa que dentro hay otro
    if (const Span f = rom_member(rom, rom_file(rom, "a/0/0/3"), 169); f.at) {
        static const std::u16string mid(u"\uF000\uBD02\0", 3);
        Bytes d = copy(f);
        bool ok = true;
        for (uint32_t i = 35; i < 38; ++i) ok = ok && rom_text(d, {0, f.len}, i, mid + u"¿Qué Pokémon será?" NL + mid + u"¡Sorpresa!");
        if (ok) keep(f, d);
    }
    // los entrenadores: si todo el equipo comparte tipo, lo conserva; los iniciales de los rivales, los del reparto
    for (uint32_t t = 1; t < count(rom, trd); ++t) {
        const Span h = rom_member(rom, trd, t), f = rom_member(rom, trp, t);
        if (h.len < 4 || !f.at) continue;
        const int fl = rom[h.at], n = rom[h.at + 3], z = 8 + (fl & 2 ? 2 : 0) + (fl & 1 ? 8 : 0);
        if (!n || (uint32_t)(n * z) > f.len) continue;
        Bytes d = copy(f);
        int type = -1;
        if (n > 1) {
            const int s0 = r16(&d[4]) & 0x7FF;
            if (s0 < kNames) for (int c : {g_mon[s0].t1, g_mon[s0].t2}) {
                bool all = true;
                for (int i = 0; i < n; ++i) { const int s = r16(&d[z * i + 4]) & 0x7FF; all = all && s < kNames && (g_mon[s].t1 == c || g_mon[s].t2 == c); }
                if (all && type < 0) type = c;
            }
        }
        Rng g{seed * 37 + 0x100000 + t};
        std::vector<int> used;
        for (int i = 0; i < n; ++i) {
            uint8_t* p = &d[z * i];
            const int was = r16(p + 4) & 0x7FF, level = p[2];
            const int s = was >= 495 && was <= 503 ? st[was - 495] : pick(was, level, type, g, used);
            used.push_back(s);
            p[1] = 0; w16(p + 4, (uint32_t)s); w16(p + 6, 0);
            if (fl & 2 && mega(r16(p + 8))) w16(p + 8, 158);          // la megapiedra de otro: una Baya Zidra
            if (fl & 1) {
                int m[4] = {};
                moves(s, level, &rom[rom_member(rom, per, (uint32_t)s).at], m);
                for (int j = 0; j < 4; ++j) w16(p + z - 8 + 2 * j, (uint32_t)m[j]);
            }
        }
        keep(f, d);
    }
    return r;
}

static std::vector<Patch> g_patch;                  // el reparto puesto en el cartucho (vacío: el del juego)
static uint32_t g_seed;
static bool g_ready;
static void put(Bytes& rom, bool now) { for (const Patch& p : g_patch) std::copy((now ? p.now : p.was).begin(), (now ? p.now : p.was).end(), rom.begin() + p.at); }

bool azar_init() {                                  // antes que guion_init, que busca los archivos donde estén
    Bytes& rom = const_cast<Bytes&>(cart_rom());
    return g_ready = load(rom) && ask(rom);
}
// En cada fotograma: ¿es aleatoria la partida que hay en la memoria? El juego lee estos datos al entrar en cada lugar.
bool azar_frame() {
    if (!g_ready) return false;
    const uint8_t* v = g_main + kVars;
    const bool on = r16(v + 2 * (kMark - 0x4000)) == kMagic && r16(v + 2 * (kAnswer - 0x4000)) == 0;
    const uint32_t seed = r32(g_main + kId);
    if (on == !g_patch.empty() && (!on || seed == g_seed)) return on;
    Bytes& rom = const_cast<Bytes&>(cart_rom());
    put(rom, false);
    g_patch.clear();
    if (on) { g_patch = deal(rom, seed * 0x9E3779B97F4A7C15ull); g_seed = seed; put(rom, true); }
    nds_note("modo aleatorio: %s", on ? "sí" : "no");
    return on;
}
