// Bisagra: the app's start. With arguments, ndskit's own runner (tests); without, the game in its window.
#include "display.h"
#include "ajustes.h"
#include "actualizar.h"
#include "nds.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cstdio>
#include <filesystem>
#include <string>
int ndsrun_main(int, char**);
bool display_fast();
void spi_set_pen(bool down, int x, int y);
#ifdef _WIN32
#include "win/instalado.h"
std::string equipo_mal();                           // win/gl_win.cpp
extern "C" const char nds_build_info[] = "Bisagra, Windows x64";
#elif defined(__ANDROID__)
#include "movil/sistema.h"
extern bool g_fondo;
void display_vigila();
extern "C" const char nds_build_info[] = "Bisagra, Android arm64";
#elif defined(MOVIL)
#include "movil/sistema.h"
bool traduccion_lista();                             // ios/programa.cpp
extern bool g_fondo;
void display_vigila();
extern "C" const char nds_build_info[] = "Bisagra, iPad";
#else
extern "C" const char nds_build_info[] = "Bisagra, macOS arm64";
#endif
bool display_idle();
bool cart_busy();
void display_hide();
bool guion_init();                             // guion.cpp: la recepcionista del Club Wi-Fi
bool guion_asked();
bool azar_init();                              // azar.cpp: el modo aleatorio
bool azar_frame();
#ifdef MOVIL
bool app_waiting() { return g_fondo || g_app.paused || ui_restarting() || ui_window_open(); }
#else
bool app_waiting() { return g_app.paused || ui_restarting() || ui_window_open() || (g_aj.pause_bg && !ui_active()); }
#endif
#ifdef MOVIL
// La app pasa a segundo plano, y el sistema puede cerrarla ahí sin avisar: como al salir (abajo), se deja que el juego
// termine de guardar si estaba en ello. Es un segundo; al volver sigue seis segundos más allá, sin que nadie toque nada.
void app_guarda() {
    if (!nds_vblanks()) return;
    mmio_set_keys(0x3FF, 0x7F);
    spi_set_pen(false, 0, 0);
    bool wrote = false;
    for (int i = 0; i < (wrote ? 2400 : 360) && nds_run_frame(); ++i) {
        sound_samples().clear(); cart_autosave();
        if (cart_busy()) wrote = true; else if (wrote) break;
    }
}
#endif
static void crashed() {
    cart_save();                                    // what the game had written goes to the disk first
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Bisagra",
                             ("El juego se ha detenido por un error. La partida guardada se conserva.\nDetalles: " + g_dir + "/log.txt").c_str(), nullptr);
}
// --drive ROM SAVE OUT: a test's run, by lines from the standard input:
//   BUTTONS N (held N frames, then 8 free) | wait N | mash N | tap X Y | shot NAME | quit
#ifdef NDS_CHECKED
extern int g_arm_checking;
extern std::string g_arm_cases;
int arm_check_report();
#endif
static int drive(char** a) {
#ifdef NDS_CHECKED
    g_arm_checking = 1;
    if (const char* p = std::getenv("NDS_CASES")) g_arm_cases = p;
#endif
    NdsConfig cfg;
    cfg.rom = a[2]; cfg.save = a[3]; cfg.out = a[4]; cfg.dump = false;
    cfg.save_size = 0x100000;                       // the hack writes past 512 KiB: its save is of 1 MiB
    std::filesystem::create_directories(cfg.out);
    if (!nds_boot(cfg) || !display_open(false)) return 1;
    std::printf("azar %d\n", azar_init());
    std::printf("guion %d\n", guion_init());
    g_2d_on = true;
    auto run = [&](uint32_t keys, int n) {
        mmio_set_keys((uint16_t)(~keys & 0x3FF), (uint16_t)(0x7F & ~((keys >> 10) & 3)));
        for (int i = 0; i < n; ++i) if (!nds_run_frame()) nds_finish(); else { sound_samples().clear(); cart_autosave(); azar_frame(); if (guion_asked()) { std::printf("intercambio\n"); std::fflush(stdout); } }
    };
    static const char* names[] = {"A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y"};
    char line[512], w[64], t[64];
    while (std::fgets(line, sizeof line, stdin)) {
        int x = 0, y = 0;
        if (std::sscanf(line, "%63s", w) != 1) continue;
        std::string c = w;
        std::sscanf(line, "%*s %d %d", &x, &y);
#ifdef NDS_CHECKED
        if (c == "quit") arm_check_report();
#endif
        if (c == "quit") { if (const char* p = std::getenv("NDS_PROFILE")) nds_profile_write(p); break; }
        else if (c == "trace") g_cfg.trace = x != 0;
        else if (c == "wait") run(0, x);
        else if (c == "rom") {                       // rom POSICION OCTETOS (hexadecimal): cambia el cartucho en memoria
            unsigned at = 0; char h[200] = "";
            std::sscanf(line, "%*s %x %199s", &at, h);
            for (int i = 0; h[i] && h[i + 1]; i += 2) { unsigned v; std::sscanf(h + i, "%2x", &v); const_cast<std::vector<uint8_t>&>(cart_rom()).at(at++) = (uint8_t)v; }
        }
        else if (c == "lee") {                       // lee POSICION TAMAÑO NOMBRE (hexadecimal): un trozo del cartucho, como está ahora
            unsigned at = 0, n = 0;
            std::sscanf(line, "%*s %x %x %63s", &at, &n, t);
            if (FILE* f = std::fopen((cfg.out + "/" + t).c_str(), "wb")) { std::fwrite(&cart_rom().at(at), 1, n, f); std::fclose(f); }
        }
        else if (c == "mem") { if (FILE* f = std::fopen((cfg.out + "/mem.bin").c_str(), "wb")) { std::fwrite(g_main, 1, 0x400000, f); std::fclose(f); } }
        else if (c == "real") for (; x > 0; --x) {   // a la velocidad de la consola: para la red
            static uint64_t next = 0;
            const uint64_t now = SDL_GetTicksNS();
            if (next < now) next = now;
            SDL_DelayNS(next - now);
            next += 16715000;
            run(0, 1);
        }
        else if (c == "mashb") for (int i = 0; i < x; i += 24) { run(2, 6); run(0, 18); }
        else if (c == "mash") for (int i = 0; i < x; i += 24) { run(1, 6); run(0, 18); }
        else if (c == "tap") { mmio_set_keys(0x3FF, 0x3F); spi_set_pen(true, x, y); for (int i = 0; i < 10; ++i) nds_run_frame(); spi_set_pen(false, 0, 0); run(0, 10); }
        else if (c == "shot") { std::sscanf(line, "%*s %63s", t); display_shot(cfg.out + "/" + t + ".png"); std::printf("shot %s vbl %llu\n", t, (unsigned long long)nds_vblanks()); std::fflush(stdout); }
        else for (int i = 0; i < 12; ++i) if (c == names[i]) { run(1u << i, x ? x : 6); run(0, 8); }
    }
    nds_finish();
}
int main(int argc, char** argv) {
#ifdef _WIN32
    if (argc > 1 && std::string(argv[1]) == "--cambia") return act_cambia(argc, argv);     // (win/actualizar.cpp)
    if (argc > 1 && std::string(argv[1]) == "--desinstala") { win_init(); return desinstala(argc, argv); }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
#endif
#ifdef __ANDROID__
    if (argc > 1) {                                 // pruebas (solo en las compilaciones de depuración): las órdenes, en entra.txt
        g_dir = casa();
        std::freopen((std::string(argv[4]) + "/entra.txt").c_str(), "r", stdin);
        std::freopen((std::string(argv[4]) + "/sale.txt").c_str(), "w", stdout);
        std::freopen((std::string(argv[4]) + "/log.txt").c_str(), "w", stderr);
        std::setvbuf(stderr, nullptr, _IOLBF, 0); std::setvbuf(stdout, nullptr, _IOLBF, 0);
        return traduccion_load(argv[5]) ? drive(argv) : 3;
    }
#endif
#if defined(MOVIL) && defined(__APPLE__)
    if (argc > 1) {                                 // pruebas: las órdenes, en SALIDA/entra.txt
        g_dir = casa();
        for (auto [f, n] : {std::pair{stdin, "/entra.txt"}, std::pair{stdout, "/sale.txt"}, std::pair{stderr, "/log.txt"}}) std::freopen((std::string(argv[4]) + n).c_str(), f == stdin ? "r" : "w", f);
        std::setvbuf(stderr, nullptr, _IOLBF, 0); std::setvbuf(stdout, nullptr, _IOLBF, 0);
        return traduccion_lista() ? drive(argv) : 3;
    }
#endif
    if (argc > 1) {                                 // pruebas: con la traducción de BISAGRA_LIB
        const char* l = std::getenv("BISAGRA_LIB");
        if (!l || !traduccion_load(l)) { std::fprintf(stderr, "falta BISAGRA_LIB\n"); return 3; }
        return argc == 5 && std::string(argv[1]) == "--drive" ? drive(argv) : ndsrun_main(argc, argv);
    }
    NdsConfig cfg;
#ifdef _WIN32
    win_init();
    if (!ui_unica()) return 0;
    SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MENU_MNEMONICS, "1");
    g_dir = casa();
#elif defined(__ANDROID__)
    g_dir = casa();
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");      // (un intercambio sigue aunque se cambie de app para pasar el código)
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    display_vigila();
#elif defined(MOVIL)
    g_dir = casa();
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    display_vigila();
#else
    g_dir = std::string(SDL_getenv("HOME")) + "/Library/Application Support/Bisagra";
#endif
    std::filesystem::create_directories(g_dir);
#ifdef _WIN32
    SetCurrentDirectoryW(W(g_dir).c_str());         // (no la de la app: así se puede cambiar de nombre al actualizar)
#endif
    ajustes_load(g_dir);
    partida_backup();
    cfg.out = g_dir;
    cfg.save = g_dir + "/partida.sav";
    cfg.dump = false;
    cfg.save_size = 0x100000;                       // the hack writes past 512 KiB: its save is of 1 MiB
    cfg.window = true;
    std::freopen((g_dir + "/log.txt").c_str(), "w", stderr);
#ifdef _WIN32
    std::setvbuf(stderr, nullptr, _IONBF, 0);       // (Windows no sabe hacerlo por líneas)
#else
    std::setvbuf(stderr, nullptr, _IOLBF, 0);
#endif
#ifdef _WIN32
    if (const std::string why = equipo_mal(); !why.empty()) { act_alive(); aviso("Bisagra no puede funcionar en este PC", why); return 1; }
#endif
    cfg.rom = juego_find();
    if (cfg.rom.empty() || !preparar(cfg.rom)) return 0;
    if (!nds_boot(cfg) || !display_open(true)) {
#ifdef MOVIL
        if (SDL_HasEvent(SDL_EVENT_QUIT)) return 0;     // (la han cerrado antes de volver a ella)
#endif
        crashed(); return 1;
    }
    audio_open(true, "");
    g_exit_hook = crashed;
    gpu2d_threads(2);
    if (!azar_init()) nds_note("el modo aleatorio no se ha podido preparar");
    if (!guion_init()) nds_note("la recepcionista no se ha podido cambiar: el intercambio, solo desde el menú");
#ifdef MOVIL
    memoria_rom(cfg.rom);
#endif
    act_start();
    ui_resume_trade();
    const bool fps = std::getenv("BISAGRA_FPS") != nullptr;
    for (;;) {
        if (app_waiting()) { if (!display_idle()) break; continue; }
        g_2d_on = true;
        if (!nds_run_frame()) break;
        if (display_fast()) sound_samples().clear();
        const int vol = g_aj.mute ? 0 : g_aj.volume;
        if (vol < 100) for (int16_t& v : sound_samples()) v = (int16_t)(v * vol * vol / 10000);   // (cuadrático: como lo oye el oído)
        audio_frame();
        cart_autosave();
        azar_frame();
        if (!display_frame()) break;
        if (guion_asked()) ui_open_trade();
        if (nds_vblanks() == 60) act_alive();
        act_poll();
        if (fps) {                                  // BISAGRA_FPS=1: the speed, in the log every 5 s
            static uint64_t n0 = 0, t0 = SDL_GetTicksNS();
            const uint64_t t1 = SDL_GetTicksNS();
            if (t1 - t0 > 5000000000ull) {
                nds_note("%.2f frames/s", (nds_vblanks() - n0) * 1e9 / (t1 - t0));
                n0 = nds_vblanks(); t0 = t1;
            }
        }
    }
    // Cerrada a mitad de guardar: que el juego termine, sin ventana ni sonido. Desde que dice «Guardando…» pasa casi
    // 5 s (289 fotogramas) preparándolo sin escribir nada, así que se le da siempre ese margen (en un momento).
    display_hide();
    mmio_set_keys(0x3FF, 0x7F);
    const uint64_t c0 = SDL_GetTicks();
    bool wrote = false;
    for (int i = 0; i < (wrote ? 2400 : 360) && nds_run_frame(); ++i) {
        sound_samples().clear(); cart_autosave();
        if (cart_busy()) wrote = true; else if (wrote) break;
    }
    nds_note("cierre: %s, %llu ms", wrote ? "guardado terminado" : "nada que guardar", (unsigned long long)(SDL_GetTicks() - c0));
    audio_close();
    g_exit_hook = nullptr;
    nds_finish();
}
