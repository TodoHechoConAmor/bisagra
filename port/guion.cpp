// La recepcionista del Club Wi-Fi abre el intercambio de la aplicación. Se cambia en memoria, nunca en el archivo del
// juego: su guion (a/0/5/6, 1245) atiende desde el principio y no pide amigos registrados; y donde iba a conectarse a
// Nintendo, con la partida recién guardada, enseña un texto de un archivo que el juego no usa (a/0/0/3, 405). Que el
// juego lea ese texto del cartucho es el aviso. Si algo no es exactamente lo que se espera, no se toca nada.
#include "nds.h"
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
typedef std::vector<uint8_t> Bytes;
bool cart_busy();
extern void (*g_cart_read)(uint32_t addr, uint32_t len);

static uint32_t g_from, g_to;                       // las páginas del cartucho que solo tienen el texto del aviso
static uint64_t g_asked;                            // cuándo lo ha leído (0: no)

static uint16_t r16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t r32(const uint8_t* p) { return r16(p) | (uint32_t)r16(p + 2) << 16; }
struct Span { uint32_t at = 0, len = 0; };
Span rom_file(const Bytes& r, std::string path) {
    const uint32_t fnt = r32(&r[0x40]), fat = r32(&r[0x48]);
    uint32_t dir = 0;
    path += '/';
    for (size_t a = 0, b; (b = path.find('/', a)) != std::string::npos; a = b + 1) {
        const std::string want = path.substr(a, b - a);
        uint32_t q = fnt + r32(&r[fnt + dir * 8]), id = r16(&r[fnt + dir * 8 + 4]);
        bool down = false;
        while (q < r.size() && r[q]) {
            const uint32_t n = r[q] & 127;
            const bool d = r[q] & 128, hit = n == want.size() && !std::memcmp(&r[q + 1], want.data(), n);
            q += 1 + n;
            if (hit && d) { dir = r16(&r[q]) & 0xFFF; down = true; break; }
            if (hit) return {r32(&r[fat + id * 8]), r32(&r[fat + id * 8 + 4]) - r32(&r[fat + id * 8])};
            if (d) q += 2; else ++id;
        }
        if (!down) break;
    }
    return {};
}
Span rom_member(const Bytes& r, Span n, uint32_t i) {
    if (!n.at || n.at + n.len > r.size() || std::memcmp(&r[n.at], "NARC", 4)) return {};
    const uint32_t tab = n.at + 16;
    if (i >= r16(&r[tab + 8])) return {};
    const uint32_t names = tab + r32(&r[tab + 4]), data = names + r32(&r[names + 4]) + 8;
    const uint32_t a = r32(&r[tab + 12 + i * 8]), b = r32(&r[tab + 16 + i * 8]);
    return b > a && data + b <= r.size() ? Span{data + a, b - a} : Span{};
}
// Un texto en su sitio: ha de caber en el que había.
bool rom_text(Bytes& r, Span f, uint32_t i, const std::u16string& s) {
    if (i >= r16(&r[f.at + 2])) return false;
    const uint32_t sec = f.at + r32(&r[f.at + 12]), e = sec + 4 + i * 8, at = sec + r32(&r[e]);
    if (s.size() + 1 > r16(&r[e + 4]) || at + 2 * s.size() + 2 > f.at + f.len) return false;
    uint16_t k = (uint16_t)(0x7C89 + i * 0x2983);
    for (size_t j = 0; j <= s.size(); ++j) {
        const uint16_t v = (uint16_t)((j < s.size() ? s[j] : 0xFFFF) ^ k);
        r[at + 2 * j] = (uint8_t)v; r[at + 2 * j + 1] = (uint8_t)(v >> 8);
        k = (uint16_t)(k << 3 | k >> 13);
    }
    r[e + 4] = (uint8_t)(s.size() + 1); r[e + 5] = (uint8_t)((s.size() + 1) >> 8);
    return true;
}
struct Change { std::vector<uint8_t> was; size_t off; std::vector<uint8_t> now; };
static bool change(Bytes& r, Span f, const Change& c) {
    uint32_t hit = 0; int n = 0;
    for (uint32_t i = 0; i + c.was.size() <= f.len; ++i) if (!std::memcmp(&r[f.at + i], c.was.data(), c.was.size())) { hit = i; ++n; }
    if (n != 1 || c.off + c.now.size() > c.was.size()) return false;
    std::memcpy(&r[f.at + hit + c.off], c.now.data(), c.now.size());
    return true;
}
#define NL u"\uFFFE"
static const std::u16string kPage(u"\uF000\uBE01\0\uFFFE", 4);      // espera un botón y limpia el cuadro
static constexpr uint32_t kText = 405;

static void on_read(uint32_t a, uint32_t) { if (!g_asked && a >= g_from && a < g_to) g_asked = nds_vblanks(); }

bool guion_init() {
    Bytes& rom = const_cast<Bytes&>(cart_rom());
    const Span txt = rom_file(rom, "a/0/0/3"), club = rom_member(rom, txt, 674), sig = rom_member(rom, txt, kText), scr = rom_member(rom, rom_file(rom, "a/0/5/6"), 1245);
    if (!club.at || !sig.at || !scr.at || scr.len != 1124) return false;
    // el texto del aviso: uno que quede entero en páginas del cartucho sin nada de otro archivo
    const uint32_t from = (sig.at + 0x1FF) & ~0x1FFu, to = (sig.at + sig.len) & ~0x1FFu, sec = sig.at + r32(&rom[sig.at + 12]);
    const std::u16string bye = std::u16string(u"¡Entonces, vamos allá!" NL "Se abrirá la ventana de intercambio.") + kPage.substr(0, 3);
    uint32_t pick = ~0u;
    for (uint32_t i = 0; i < r16(&rom[sig.at + 2]) && pick == ~0u; ++i) {
        const uint32_t a = sec + r32(&rom[sec + 4 + i * 8]), n = r16(&rom[sec + 8 + i * 8]);
        if (a >= from && a + 2 * n <= to && n > bye.size()) pick = i;
    }
    if (pick == ~0u) return false;
    const uint8_t p = (uint8_t)pick, x0 = (uint8_t)kText, x1 = (uint8_t)(kText >> 8);
    const Change ch[] = {
        {{0x10,0,0x6A,0, 8,0,0,0, 0x11,0,1,0}, 6, {2}},                                             // la marca 106: nunca «todavía no»
        {{3,1,0x22,0x80,4,0, 9,0,0x22,0x80, 8,0,0,0, 0x11,0,5,0}, 12, {99,0, 0x11,0,1,0}},          // el equipo da igual: se cambia desde las cajas
        {{0x5B,1,0x28,0x80,0x5C,1,0x27,0x80, 9,0,0x27,0x80}, 0, {0x28,0,0x20,0x80,3,0, 5,0}},       // el Bloc de amigos también
        {{0x3C,0,0,4,3,0,0x11,0x80,4,0,0,0, 0x3E,0, 4,1, 0x1C,0,0x39,8}, 2, {x0,x1,p,0,0x11,0x80,4,0,0,0, 0x3E,0, 0x28,0,0x20,0x80,0x0A,0}},
        {{0xDB,0,0x23,0,0x65,9,0x5D,1,0x1C,0,0x3A,8}, 0, {5,0}},                                    // ... y no se entra en el club
    };
    Bytes copy(rom.begin() + scr.at, rom.begin() + scr.at + scr.len), t1(rom.begin() + club.at, rom.begin() + club.at + club.len), t2(rom.begin() + sig.at, rom.begin() + sig.at + sig.len);
    bool ok = true;
    for (const Change& c : ch) ok = ok && change(rom, scr, c);
    ok = ok && rom_text(rom, sig, pick, bye)
        && rom_text(rom, club, 0, u"¡Este es el Club Wi-Fi del Centro Pokémon!" NL "¿Quieres intercambiar Pokémon?")
        && rom_text(rom, club, 2, u"¿Quieres empezar el intercambio?")
        && rom_text(rom, club, 6, u"Aquí puedes intercambiar Pokémon con" NL "otra persona por internet." + kPage
            + u"Uno de los dos crea un código y el otro" NL "lo escribe en su ordenador." + kPage
            + u"Solo se pueden ofrecer los Pokémon" NL "guardados en las cajas del PC." + kPage + u"¿Quieres intercambiar Pokémon?")
        && rom_text(rom, club, 10, u"INTERCAMBIAR");
    if (!ok) {
        std::copy(copy.begin(), copy.end(), rom.begin() + scr.at);
        std::copy(t1.begin(), t1.end(), rom.begin() + club.at);
        std::copy(t2.begin(), t2.end(), rom.begin() + sig.at);
        return false;
    }
    g_from = from; g_to = to;
    g_cart_read = on_read;
    return true;
}
// ¿La ha pedido? Una vez, con el texto ya a la vista y la partida escrita en el disco.
bool guion_asked() {
    if (!g_asked || nds_vblanks() - g_asked < 90 || cart_busy()) return false;
    g_asked = 0;
    return true;
}
