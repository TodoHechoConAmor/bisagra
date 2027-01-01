// La interfaz en Android y en el iPad, vista desde el juego: menús, ajustes y mandos táctiles están en Java
// (android/java/app/bisagra) o en UIKit (ios/) y mandan órdenes; aquí se cumplen, en el hilo principal, y se les cuenta cómo está todo con estado().
#include "sistema.h"
#include "../actualizar.h"
#include "../ajustes.h"
#include "../cajas.h"
#include "nds.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <unistd.h>
namespace fs = std::filesystem;
bool cart_busy();
void app_guarda();
void preparar_salir();
bool audio_open(bool device, const std::string& wav);
void audio_close();
extern bool g_fondo;

// ---- los mandos táctiles: Java dice qué se toca y dónde ha puesto las pantallas ----
static std::mutex g_mt;
static float g_vista[8];
static int g_vista_w, g_vista_h;
static uint32_t g_teclas;                                   // bits 0-11, los de la DS; 12, avance rápido
static uint64_t g_hasta[12], g_lapiz_hasta;                 // un toque muy corto dura al menos tres fotogramas: si no, el juego no lo ve
static bool g_lapiz;
static int g_lx, g_ly;
void tactil_pon_vista(const float* r, int w, int h) { std::lock_guard l(g_mt); std::memcpy(g_vista, r, sizeof g_vista); g_vista_w = w; g_vista_h = h; }
void tactil_mando(uint32_t k, bool lapiz, int x, int y) {
    std::lock_guard l(g_mt);
    const uint64_t t = nds_vblanks() + 3;
    for (int i = 0; i < 12; ++i) if (k & ~g_teclas & 1u << i) g_hasta[i] = t;
    g_teclas = k;
    if (lapiz && !g_lapiz) g_lapiz_hasta = t;
    g_lapiz = lapiz;
    if (lapiz) { g_lx = std::clamp(x, 0, 255); g_ly = std::clamp(y, 0, 191); }
}
#ifdef __ANDROID__
extern "C" JNIEXPORT void JNICALL Java_app_bisagra_Puente_vista(JNIEnv* e, jclass, jfloatArray r, jint w, jint h) { float v[8]; e->GetFloatArrayRegion(r, 0, 8, v); tactil_pon_vista(v, w, h); }
extern "C" JNIEXPORT void JNICALL Java_app_bisagra_Puente_mando(JNIEnv*, jclass, jint k, jboolean lapiz, jint x, jint y) { tactil_mando((uint32_t)k, lapiz, x, y); }
#endif
bool tactil_vista(int w, int h, float r[2][4]) {
    std::lock_guard l(g_mt);
    if (g_vista_w != w || g_vista_h != h) return false;     // (aún no ha llegado la de este tamaño)
    std::memcpy(r, g_vista, sizeof g_vista);
    return true;
}
void tactil(uint32_t& keys, bool& fast, bool& pen, int& x, int& y) {
    std::lock_guard l(g_mt);
    const uint64_t t = nds_vblanks();
    for (int i = 0; i < 12; ++i) if (g_teclas & 1u << i || t < g_hasta[i]) keys |= 1u << i;
    fast = g_teclas >> 12 & 1;
    pen = g_lapiz || t < g_lapiz_hasta;
    x = pen ? g_lx : 0; y = pen ? g_ly : 0;
}

// ---- el estado ----
static SDL_Window* g_win;
static bool g_panel;                                        // hay un menú de Java abierto
static int g_espera = -1;                                   // la acción que espera un botón del mando
static std::vector<std::string> g_cop;
static std::string pad_name(int c) {
    if (c < 0) return "—";
    if (c >= 100) {
        static const char* const ax[] = {"Stick izq.", "Stick izq.", "Stick der.", "Stick der.", "Gatillo izq.", "Gatillo der."};
        const int a = (c - 100) / 2;
        if (a > 5) return "Eje " + std::to_string(a + 1);
        return std::string(ax[a]) + (a > 3 ? "" : a & 1 ? (c & 1 ? " ↑" : " ↓") : c & 1 ? " ←" : " →");
    }
    static const char* const b[] = {"Botón abajo", "Botón derecho", "Botón izquierdo", "Botón arriba", "Select / Atrás", "Guía", "Start / Menú",
        "Pulsar stick izq.", "Pulsar stick der.", "L1 / LB", "R1 / RB", "Cruceta ↑", "Cruceta ↓", "Cruceta ←", "Cruceta →"};
    return c < 15 ? b[c] : "Botón " + std::to_string(c + 1);
}
static void estado() {
    Json j; j.tipo = Json::Objeto;
    j.o["pausa"] = g_app.paused; j.o["rapido"] = g_app.fastlock; j.o["mudo"] = (bool)g_aj.mute; j.o["volumen"] = g_aj.volume;
    j.o["disposicion"] = g_aj.layout; j.o["entera"] = (bool)g_aj.integer; j.o["res3d"] = g_aj.scale3d; j.o["velocidad"] = g_aj.fast;
    int n = 0;
    SDL_free(SDL_GetGamepads(&n));
    j.o["mando"] = n > 0; j.o["espera"] = g_espera;
    Json l; l.tipo = Json::Lista;
    for (int i = 0; i < NACT; ++i) {
        if (i == ACT_FULL) continue;
        Json a; a.tipo = Json::Objeto;
        a.o["i"] = i; a.o["nombre"] = std::string(kActionName[i]); a.o["boton"] = pad_name(g_aj.pad[i]);
        l.l.push_back(a);
    }
    j.o["botones"] = l;
    g_cop = partida_backups();
    Json c; c.tipo = Json::Lista;
    for (auto& p : g_cop) c.l.push_back(fs::path(p).stem().string());
    j.o["copias"] = c;
    j.o["act"] = act_json();
    java("estado", j.dump());
}
void ui_init(SDL_Window* w) { g_win = w; java("juego"); estado(); }
void ui_refresh() { if (g_win) estado(); }

// ---- las órdenes ----
static bool idle() {
    if (!cart_busy()) return true;
    aviso("El juego está guardando", "Espera a que termine y vuelve a intentarlo.");
    return false;
}
static void toma(const std::string& file) {
    if (!idle() || !ui_confirm("¿Sustituir la partida actual?", "El juego se reiniciará con la partida elegida. La actual queda en las copias de seguridad.", "Sustituir")) return;
    std::string why;
    if (partida_import(file, why)) ui_restart();
    else aviso("No se ha podido usar esa partida", why);
}
void orden(const std::string& q, const std::string& d) {
    const int n = std::atoi(d.c_str());
    if (q == "salir_preparar") { preparar_salir(); return; }
    if (!g_win) return;
    if (!q.rfind("inter_", 0)) { inter_orden(q.substr(6), d); return; }
    // con un intercambio abierto, la partida no se toca por otro lado
    if (ui_trade_open() && (q == "reinicia" || q == "importa" || q == "restaura" || q == "act_instala")) return;
    if (ordenes_actualizar(q, d)) return;
    if (q == "panel") { g_panel = n; if (!n) g_espera = -1; else estado(); }
    else if (q == "pausa") g_app.paused = n;
    else if (q == "rapido") g_app.fastlock = n;
    else if (q == "mudo") g_aj.mute = n != 0;
    else if (q == "volumen") g_aj.volume = std::clamp(n, 0, 100);
    else if (q == "disposicion") g_aj.layout = std::clamp(n, 0, NLAY - 1);
    else if (q == "entera") g_aj.integer = n != 0;
    else if (q == "res3d") g_aj.scale3d = std::clamp(n, 0, 8);
    else if (q == "velocidad") g_aj.fast = std::clamp(n, 0, 8);
    else if (q == "boton") g_espera = n >= 0 && n < NACT ? n : -1;
    else if (q == "boton_quita") { if (n >= 0 && n < NACT) ajustes_bind_pad(n, -1); g_espera = -1; }
    else if (q == "botones_defecto") { int k[NACT][2]; std::memcpy(k, g_aj.key, sizeof k); ajustes_default_keys(); std::memcpy(g_aj.key, k, sizeof k); g_espera = -1; }
    else if (q == "foto") { g_app.shot = true; return; }
    else if (q == "intercambio") { ui_open_trade(); return; }
    else if (q == "reinicia") { if (idle() && ui_confirm("¿Reiniciar el juego?", "Se perderá lo que no hayas guardado en el juego.", "Reiniciar")) ui_restart(); return; }
    else if (q == "importa") { const std::string f = pregunta("elige_partida"); if (!f.empty()) { toma(f); borra(f); } return; }
    else if (q == "exporta") {
        if (!idle()) return;
        if (lee(g_dir + "/partida.sav").empty()) { aviso("Aún no hay partida", "Guarda primero desde el menú del juego."); return; }
        const std::string r = pregunta("exporta", g_dir + "/partida.sav");
        if (r == "mal") aviso("No se ha podido exportar", "Prueba en otra carpeta.");
        return;
    }
    else if (q == "restaura") { if (n >= 0 && n < (int)g_cop.size()) toma(std::string(g_cop[(size_t)n])); return; }
    else if (q == "cierra") { SDL_Event e{}; e.type = SDL_EVENT_QUIT; SDL_PushEvent(&e); return; }
    else return;
    if (q != "panel" && q != "pausa" && q != "rapido" && q != "boton") ajustes_save();
    estado();
}
void ui_fondo(bool on) {                                    // la app deja de estar delante, o vuelve
    static bool audio = true;
    if (on) {
        if (!ui_trade_open()) app_guarda();
        ajustes_save();
        if (audio) { audio_close(); audio = false; }
    } else if (!audio) { audio_open(true, ""); audio = true; }
}
void ui_captura(const std::string& p) { java("captura", p); }

void ui_open_settings() { java("abre", "ajustes"); }
void ui_open_updates() { java("abre", "actualizar"); }
bool ui_settings_open() { return g_panel; }
bool ui_active() { return !g_fondo; }
bool ui_window_open() { return g_panel || ui_trade_open(); }
void ui_focus_game() {}
bool ui_capturing_pad() { return g_espera >= 0; }
void ui_pad_event(int code) { if (g_espera < 0) return; ajustes_bind_pad(g_espera, code); g_espera = -1; estado(); }
bool ui_command_key() { return false; }
std::string ui_shots_dir() { return java_dato("temporal") + "/capturas"; }
void ui_fullscreen(bool) {}
bool ui_confirm(const char* t, const char* x, const char* yes) { return aviso(t, x, {yes, "Cancelar"}) == 0; }
static bool g_restarting;
bool ui_restarting() { return g_restarting; }
void ui_restart() {
    g_restarting = true;                                    // el juego no avanza más: no toca la partida
    ajustes_save();
#ifndef __ANDROID__
    aviso("Hay que volver a abrir Bisagra", "En el iPad una aplicación no puede reiniciarse sola. Se cerrará ahora; ábrela otra vez y el juego seguirá con esta partida.", {"Cerrar Bisagra"});
    _exit(0);
#endif
    java("renace");                                         // (otro proceso cierra este y abre la app; la partida ya está en el disco)
    for (int i = 0; i < 200; ++i) { SDL_PumpEvents(); SDL_Delay(50); }
    _exit(0);
}

#ifndef __ANDROID__
std::string en_la_app(const char* nombre);
#endif
std::string juego_find() {
#ifndef __ANDROID__
    if (const std::string in = en_la_app("juego.nds"); !in.empty()) return in;      // la copia personal de empaquetar-ipad.sh
#endif
    const std::string mine = g_dir + "/juego.nds";
    std::error_code e;
    if (fs::file_size(mine, e) == 536870912 && !e) return mine;
    std::string why;
    for (;;) {                                              // Java enseña la bienvenida, y copia el archivo elegido a la vez que lo comprueba
        const std::string r = pregunta("elige_juego", why);
        if (r == "ok") return mine;
        if (r.empty() || r == "salir") return "";
        why = r;
    }
}
