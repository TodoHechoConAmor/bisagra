// Los ajustes de la app, sus acciones (botones de la DS y órdenes) y lo que comparten ventana, menús y arranque.
#pragma once
#include <string>
#include <vector>
struct SDL_Window;

enum { ACT_DS = 12, ACT_FAST = 12, ACT_FASTLOCK, ACT_PAUSE, ACT_FULL, ACT_SHOT, ACT_MUTE, NACT };   // 0-11: los bits de la DS
extern const char* const kActionName[NACT];     // para la ventana de ajustes
enum { LAY_VERT, LAY_HORIZ, LAY_TOP, LAY_BOTTOM, NLAY };

struct Ajustes {
    int key[NACT][2];                           // SDL_Scancode; 0: nada
    int pad[NACT];                              // -1 nada; 0-63 botón de SDL; 100 + eje * 2 (+ 1: hacia el negativo)
    int layout, integer, scale3d;               // scale3d 0: según la ventana
    int volume, mute, pause_bg, fast;           // fast: veces la velocidad normal, 0 sin límite
    int win_w, win_h, full;                     // win_w 0: tamaño inicial
};
extern Ajustes g_aj;
void ajustes_default_keys();
void ajustes_load(const std::string& dir);
void ajustes_save();
void ajustes_bind_key(int act, int slot, int scancode);  // la quita de donde estuviera
void ajustes_bind_pad(int act, int code);

// el estado de la app
struct AppState { bool paused, fastlock, shot, quit; };
extern AppState g_app;
extern std::string g_dir;                       // la carpeta de la partida
bool app_waiting();                             // en pausa, por lo que sea

// la partida (partida.cpp)
void partida_backup();                          // al arrancar: una copia si cambió desde la última
std::vector<std::string> partida_backups();     // rutas, la más nueva primero
bool partida_import(const std::string& file, std::string& why);     // la actual queda copiada; hay que reiniciar

// display.cpp
void display_layout_changed();                  // la ventana toma la forma de la nueva disposición
void display_zoom(int times);                   // ventana a N veces el tamaño de la DS
void display_toggle_full();

// ui_mac.mm, win/ui.cpp
void ui_init(SDL_Window* w);
void ui_open_settings();
void ui_open_updates();                         // Ajustes, por la página de actualizaciones
bool ui_settings_open();
bool ui_active();
bool ui_window_open();                          // Ajustes o el intercambio: el juego espera y no recibe teclas
void ui_focus_game();
bool ui_capturing_pad();
void ui_pad_event(int code);
void ui_refresh();
bool ui_command_key();                          // está pulsada la de las órdenes del menú: esas teclas no son del juego
std::string ui_shots_dir();                     // donde van las capturas
void ui_fullscreen(bool on);                    // va a cambiar
bool ui_confirm(const char* title, const char* text, const char* yes);      // «yes» o Cancelar
bool ui_restarting();
void ui_restart();                              // cierra y vuelve a abrir la app

// intercambio.mm, win/intercambio.cpp
void ui_open_trade();
void ui_resume_trade();                         // al arrancar: el que quedó a medias, si lo hay
bool ui_trade_open();
