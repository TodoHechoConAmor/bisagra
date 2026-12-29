#include "ajustes.h"
#include "nds.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
namespace fs = std::filesystem;
#ifdef __ANDROID__
enum { LAY_INICIAL = 2 };                       // (de pie no cuenta; con el móvil tumbado, la superior grande)
#else
enum { LAY_INICIAL = LAY_VERT };
#endif

Ajustes g_aj;
AppState g_app;
std::string g_dir;
const char* const kActionName[NACT] = {"A", "B", "SELECT", "START", "Derecha", "Izquierda", "Arriba", "Abajo", "R", "L", "X", "Y",
    "Avance rápido (mantener)", "Avance rápido (fijar)", "Pausa", "Pantalla completa", "Captura de pantalla", "Silenciar"};
static const char* const kId[NACT] = {"a", "b", "select", "start", "derecha", "izquierda", "arriba", "abajo", "r", "l", "x", "y",
    "rapido", "rapido_fijo", "pausa", "completa", "captura", "silencio"};
static struct { const char* id; int* v; int lo, hi, def; } kNum[] = {
    {"disposicion", &g_aj.layout, 0, NLAY - 1, LAY_INICIAL}, {"escala_entera", &g_aj.integer, 0, 1, 0}, {"resolucion3d", &g_aj.scale3d, 0, 8, 0},
    {"volumen", &g_aj.volume, 0, 100, 100}, {"mudo", &g_aj.mute, 0, 1, 0}, {"pausa_fondo", &g_aj.pause_bg, 0, 1, 1}, {"velocidad", &g_aj.fast, 0, 8, 4},
    {"ancho", &g_aj.win_w, 0, 16384, 0}, {"alto", &g_aj.win_h, 0, 16384, 0}, {"completa", &g_aj.full, 0, 1, 0}};

void ajustes_default_keys() {
    static const int k[NACT] = {SDL_SCANCODE_X, SDL_SCANCODE_Z, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_RETURN, SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT,
        SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_W, SDL_SCANCODE_Q, SDL_SCANCODE_S, SDL_SCANCODE_A,
        SDL_SCANCODE_TAB, 0, SDL_SCANCODE_P, SDL_SCANCODE_F, SDL_SCANCODE_F12, SDL_SCANCODE_M};
    // por posición, como en la DS: el botón derecho es A y el de abajo B
    static const int p[NACT] = {SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START,
        SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
        SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST,
        100 + SDL_GAMEPAD_AXIS_RIGHT_TRIGGER * 2, -1, -1, -1, -1, -1};
    for (int i = 0; i < NACT; ++i) { g_aj.key[i][0] = k[i]; g_aj.key[i][1] = 0; g_aj.pad[i] = p[i]; }
}

void ajustes_load(const std::string& dir) {
    g_dir = dir;
    ajustes_default_keys();
    for (auto& n : kNum) *n.v = n.def;
    std::ifstream f(dir + "/ajustes.txt");
    for (std::string l; std::getline(f, l);) {
        char id[64]; int a = 0, b = 0, c = -1;
        if (std::sscanf(l.c_str(), "tecla.%63[a-z_]=%d,%d,%d", id, &a, &b, &c) == 4) {
            for (int i = 0; i < NACT; ++i)
                if (!std::strcmp(id, kId[i])) {
                    g_aj.key[i][0] = a > 0 && a < SDL_SCANCODE_COUNT ? a : 0;
                    g_aj.key[i][1] = b > 0 && b < SDL_SCANCODE_COUNT ? b : 0;
                    g_aj.pad[i] = c >= 0 && c < 100 + 2 * SDL_GAMEPAD_AXIS_COUNT && (c < SDL_GAMEPAD_BUTTON_COUNT || c >= 100) ? c : -1;
                }
        } else if (std::sscanf(l.c_str(), "%63[a-z0-9_]=%d", id, &a) == 2) {
            for (auto& n : kNum) if (!std::strcmp(id, n.id)) *n.v = std::clamp(a, n.lo, n.hi);
        }
    }
}

void ajustes_save() {
    if (g_dir.empty()) return;
    const std::string p = g_dir + "/ajustes.txt";
    FILE* f = std::fopen((p + ".new").c_str(), "w");
    if (!f) return;
    for (int i = 0; i < NACT; ++i) std::fprintf(f, "tecla.%s=%d,%d,%d\n", kId[i], g_aj.key[i][0], g_aj.key[i][1], g_aj.pad[i]);
    for (auto& n : kNum) std::fprintf(f, "%s=%d\n", n.id, *n.v);
    if (std::fclose(f) == 0) std::rename((p + ".new").c_str(), p.c_str());
}

void ajustes_bind_key(int act, int slot, int sc) {
    if (sc) for (auto& k : g_aj.key) for (int& s : k) if (s == sc) s = 0;
    g_aj.key[act][slot] = sc;
    ajustes_save();
}
void ajustes_bind_pad(int act, int code) {
    if (code >= 0) for (int& p : g_aj.pad) if (p == code) p = -1;
    g_aj.pad[act] = code;
    ajustes_save();
}

// ---- la partida ----
static std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
std::vector<std::string> partida_backups() {
    std::vector<std::string> v;
    std::error_code e;
    for (auto& d : fs::directory_iterator(g_dir + "/copias", e)) if (d.path().extension() == ".sav") v.push_back(d.path().string());
    std::sort(v.rbegin(), v.rend());            // el nombre es la fecha
    return v;
}
void partida_backup() {
    const std::string now = slurp(g_dir + "/partida.sav");
    if (now.empty()) return;
    auto v = partida_backups();
    if (!v.empty() && slurp(v[0]) == now) return;
    std::error_code e;
    fs::create_directories(g_dir + "/copias", e);
    char name[64];
    const time_t t = std::time(nullptr);
    std::strftime(name, sizeof name, "/copias/%Y-%m-%d %H.%M.%S.sav", std::localtime(&t));
    fs::copy_file(g_dir + "/partida.sav", g_dir + name, fs::copy_options::overwrite_existing, e);
    if (e) { nds_note("copia de la partida: %s", e.message().c_str()); return; }
    v = partida_backups();
    for (size_t i = 20; i < v.size(); ++i) fs::remove(v[i], e);
}
bool partida_import(const std::string& file, std::string& why) {
    std::string d = slurp(file);
    // (los .sav de DeSmuME llevan detrás un pie; los de 512 KiB se completan: el hack usa 1 MiB)
    if (d.size() != 0x80000 && d.size() != 0x100000) { why = "El archivo no es una partida de DS de 512 KB o 1 MB."; return false; }
    if (std::all_of(d.begin(), d.end(), [&](char c) { return c == d[0]; })) { why = "La partida está vacía."; return false; }
    d.resize(0x100000, (char)0xFF);
    partida_backup();
    const std::string p = g_dir + "/partida.sav";
    std::ofstream o(p + ".imp", std::ios::binary);
    o.write(d.data(), (std::streamsize)d.size());
    o.close();
    if (!o || std::rename((p + ".imp").c_str(), p.c_str())) { why = "No se ha podido escribir la partida."; return false; }
    return true;
}
