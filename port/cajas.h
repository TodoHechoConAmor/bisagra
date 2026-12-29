// Las cajas de la partida y los datos de los Pokémon (nombres, iconos, evoluciones), leídos de la ROM del juego.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

using Pk = std::array<uint8_t, 136>;            // un Pokémon tal como se guarda en una caja (cifrado)
struct PkInfo {
    int species, form, item, level, gender, nature, ability, moves[4];      // gender 0 macho, 1 hembra, 2 sin género
    bool egg, nicked, shiny;
    std::string name, nick, ot;
};
enum { NBOX = 24, BOXSIZE = 30 };

bool cajas_init(const std::vector<uint8_t>& rom);                   // false: no es la ROM que conocemos
bool pk_info(const Pk&, PkInfo&);                                   // false: hueco vacío o datos rotos
bool pk_tradable(const Pk&, std::string& why);                      // datos válidos para este juego
Pk pk_received(const Pk& got, const Pk& given, std::string& evolved);   // como lo deja el intercambio (amistad, evolución)
std::vector<uint8_t> pk_icon(int species, int form, bool egg);      // 32 x 32 RGBA
std::string item_name(int), ability_name(int), move_name(int), nature_name(int);

struct Save {
    std::vector<uint8_t> d;
    bool load(const std::string& path, std::string& why);           // comprueba sumas y firmas
    Pk get(int box, int i) const;
    std::string box_name(int) const, trainer() const;
    bool find(const Pk&, int& box, int& i) const;
    void put(int box, int i, const Pk&);                            // y lo apunta en la Pokédex
    bool write(const std::string& path);                            // sumas y firmas nuevas
private:
    std::vector<size_t> slots() const;                              // los bloques B2DEXEXT que firman esta partida
    std::vector<size_t> live;
};
