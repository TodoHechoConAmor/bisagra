// Lo que Android y el iPad hacen igual: la memoria del cartucho, las tareas del hilo principal, las preguntas y los archivos.
#include "sistema.h"
#include "nds.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <mutex>
#include <new>
#include <sys/mman.h>
#include <unistd.h>
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif

// ---- la memoria del cartucho ----
// Son 512 MB. Reservados aquí, alineados a página, se pueden cambiar por el propio archivo: así el sistema los suelta y los
// vuelve a leer cuando quiere, y no cuentan como memoria de la app. Lo que el juego aleatorio cambia queda aparte.
static void* g_grande;
static size_t g_grande_n;
void* operator new(size_t n) {
    if (n >= (size_t)256 << 20 && !g_grande) {
        void* p = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (p == MAP_FAILED) throw std::bad_alloc();
        g_grande = p; g_grande_n = n;
        return p;
    }
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept {
    if (p && p == g_grande) { munmap(p, g_grande_n); g_grande = nullptr; return; }
    std::free(p);
}
void operator delete(void* p, size_t) noexcept { operator delete(p); }
void memoria_rom(const std::string& rom) {
    const auto& r = cart_rom();
    const size_t trozo = 1 << 20;                           // lo que el arranque haya cambiado se queda como está
    if (r.data() != g_grande) return;
    const int f = open(rom.c_str(), O_RDONLY | O_CLOEXEC);
    if (f < 0) return;
    std::vector<uint8_t> b(trozo);
    size_t puesto = 0;
    for (size_t at = 0; at + trozo <= r.size(); at += trozo) {
        if (pread(f, b.data(), trozo, (off_t)at) != (ssize_t)trozo || std::memcmp(b.data(), &r[at], trozo)) continue;
        if (mmap((uint8_t*)g_grande + at, trozo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_FIXED, f, (off_t)at) == MAP_FAILED) { nds_note("memoria: %s", strerror(errno)); break; }
        puesto += trozo;
    }
    close(f);
    nds_note("memoria: %zu MB del cartucho, desde el archivo", puesto >> 20);
}

// ---- el hilo principal ----
static std::mutex g_m;
static std::deque<std::function<void()>> g_cola;
struct Reloj { uint64_t cuando; int cada; std::function<void()> f; };
static std::map<int, Reloj> g_relojes;
void en_principal(std::function<void()> f) { std::lock_guard l(g_m); g_cola.push_back(std::move(f)); }
static int reloj(int ms, bool rep, std::function<void()> f) { static int n; g_relojes[++n] = {SDL_GetTicks() + (uint64_t)ms, rep ? ms : 0, std::move(f)}; return n; }
int cada(int ms, std::function<void()> f) { return reloj(ms, true, std::move(f)); }
void despues(int ms, std::function<void()> f) { reloj(ms, false, std::move(f)); }
void para(int id) { g_relojes.erase(id); }
void tareas() {
    for (int i = 0; i < 64; ++i) {
        std::function<void()> f;
        { std::lock_guard l(g_m); if (g_cola.empty()) break; f = std::move(g_cola.front()); g_cola.pop_front(); }
        f();
    }
    const uint64_t t = SDL_GetTicks();
    std::vector<int> ya;
    for (auto& r : g_relojes) if (r.second.cuando <= t) ya.push_back(r.first);
    for (int id : ya) {
        auto i = g_relojes.find(id);
        if (i == g_relojes.end()) continue;                 // (lo ha parado otro)
        auto f = i->second.f;
        if (i->second.cada) i->second.cuando = t + (uint64_t)i->second.cada; else g_relojes.erase(i);
        f();
    }
}

// ---- preguntas ----
bool g_cerrando;
static int g_pide;
static std::map<int, std::pair<int, std::string>> g_dicho;
int pide() { return ++g_pide; }
void dicho(int id, int v, const std::string& s) { en_principal([=] { g_dicho[id] = {v, s}; }); }
bool espera(int id, std::pair<int, std::string>& r) {
    for (;;) {
        SDL_PumpEvents();
        if (SDL_HasEvent(SDL_EVENT_QUIT)) { g_cerrando = true; return false; }
        tareas();
        if (auto i = g_dicho.find(id); i != g_dicho.end()) { r = i->second; g_dicho.erase(i); return true; }
        SDL_Delay(15);
    }
}

// ---- archivos ----
std::string lee(const std::string& p) {
    std::string d;
    if (FILE* f = std::fopen(p.c_str(), "rb")) {
        char b[65536];
        for (size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) d.append(b, n);
        std::fclose(f);
    }
    return d;
}
bool escribe(const std::string& p, const std::string& d) {
    const std::string t = p + ".tmp";
    FILE* f = std::fopen(t.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(d.data(), 1, d.size(), f) == d.size() && !std::fflush(f) && !fsync(fileno(f));
    if (std::fclose(f)) ok = false;
    return ok && !std::rename(t.c_str(), p.c_str());
}
void borra(const std::string& p) { std::remove(p.c_str()); }
