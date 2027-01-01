// La traducción en Android, como preparar.mm: nds-core pasa el .nds a C++, clang (el de Zig, que va en la app) lo compila
// por piezas y su enlazador hace una biblioteca, que queda en <carpeta de la app>/traduccion/RECETA.so. Los dos programas
// van en el APK con nombre de biblioteca, porque Android solo deja ejecutar lo que está ahí. Se puede cerrar a medias:
// cada pieza se guarda entera o no se guarda, y la próxima vez se sigue por donde iba.
#include "../movil/sistema.h"
#include "../actualizar.h"
#include "../ajustes.h"
#include "nds.h"
#include "arm.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
namespace fs = std::filesystem;
static const int kAbi = 1;                                  // el de core.cpp (nds_runtime_abi_1)

bool traduccion_load(const char* path) {
    void* h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) { nds_note("traducción: %s", dlerror()); return false; }
    auto m = (const ArmModule* const*)dlsym(h, "bis_modules");
    auto n = (const int*)dlsym(h, "bis_nmodules"), abi = (const int*)dlsym(h, "bis_abi");
    if (!m || !n || !abi || *abi != kAbi || *n < 1) { nds_note("traducción: no es de este programa"); dlclose(h); return false; }
    g_arm_modules = m; g_arm_nmodules = *n;
    return true;
}

namespace {
struct Obra {
    fs::path bin, tools, dir, rom, lib;                     // bin: los programas del APK; tools: lo desempaquetado; dir: el trabajo a medias
    std::atomic<bool> stop{false};
    std::atomic<double> done{0};                            // 0 a 1
    std::atomic<int> left{-1}, hilos{1};                    // segundos que quedan, o -1; cuántas piezas a la vez
    std::mutex m;
    std::set<pid_t> kids;
    std::string why;                                        // el primer fallo
    void fail(const std::string& s) { std::lock_guard l(m); if (why.empty() && !stop) why = s; stop = true; }
    void cancel() { stop = true; std::lock_guard l(m); for (pid_t p : kids) kill(-p, SIGKILL); }

    enum Fin { Bien, Mal, Matado };                         // Matado: Android lo ha cerrado (memoria); se puede repetir
    Fin run(const std::vector<std::string>& a, const fs::path& log) {
        std::vector<char*> v;
        for (auto& s : a) v.push_back((char*)s.c_str());
        v.push_back(nullptr);
        const std::string home = "HOME=" + dir.string(), c1 = "ZIG_GLOBAL_CACHE_DIR=" + (dir / "zig").string(), c2 = "ZIG_LOCAL_CACHE_DIR=" + (dir / "zig").string(),
                          tmp = "TMPDIR=" + dir.string();
        char* env[] = {(char*)"PATH=/system/bin", (char*)home.c_str(), (char*)c1.c_str(), (char*)c2.c_str(), (char*)tmp.c_str(), nullptr};
        sigset_t none; sigemptyset(&none);
        posix_spawnattr_t at; posix_spawnattr_init(&at);
        posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_CLOEXEC_DEFAULT); posix_spawnattr_setpgroup(&at, 0); posix_spawnattr_setsigmask(&at, &none);
        posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen(&fa, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        posix_spawn_file_actions_adddup2(&fa, 1, 2);
        pid_t p = 0;
        int e;
        {
            std::lock_guard l(m);                           // (así cancel() no se deja a ninguno)
            if (stop) e = ECANCELED;
            else if (!(e = posix_spawn(&p, v[0], &fa, &at, v.data(), env))) kids.insert(p);
        }
        posix_spawnattr_destroy(&at); posix_spawn_file_actions_destroy(&fa);
        if (e) { if (!stop) nds_note("traducción: %s: %s", v[0], strerror(e)); return Mal; }
        siginfo_t si;
        while (waitid(P_PID, (id_t)p, &si, WEXITED | WNOWAIT) && errno == EINTR) {}
        int st = 0;
        { std::lock_guard l(m); kids.erase(p); }            // (antes de recogerlo: su número aún es suyo)
        while (waitpid(p, &st, 0) < 0 && errno == EINTR) {}
        if (!st) return Bien;
        if (stop) return Mal;
        nds_note("traducción: %s ha fallado (%d): %s", v[1], st, lee(log).substr(0, 1500).c_str());
        return WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL ? Matado : Mal;
    }

    void work() {
        const fs::path cpp = dir / "cpp", obj = dir / "obj", zig = bin / "libzig.so";
        fs::create_directories(obj);
        for (int i = 0; !fs::exists(dir / "cpp.ok"); ++i) { // 1: del .nds a C++. No dice cuánto lleva: se calcula por el tiempo
            fs::remove_all(cpp); fs::create_directories(cpp);
            std::atomic<bool> end{false};
            std::thread clock([&] { for (double t = 0; !end && !stop; t += 0.1) { done = 0.12 * (1 - std::exp(-t / 60)); usleep(100000); } });
            const Fin f = run({(bin / "libnds-core.so").string(), "recompile", rom.string(), "--out", cpp.string(), "--jobs", std::to_string(hilos),
                               "--entries", (tools / "places.txt").string(), "--profile", (tools / "perfil.txt").string()}, dir / "nds-core.log");
            end = true; clock.join();
            if (f == Bien) std::ofstream(dir / "cpp.ok") << "1";
            else if (f == Mal || i == 3) return fail(f == Mal ? "No se ha podido traducir el juego." : "Al móvil le falta memoria. Cierra otras aplicaciones y vuelve a intentarlo.");
            else hilos = std::max(1, hilos - 1);
        }
        done = 0.12;
        struct Pieza { fs::path src; uintmax_t size; };
        std::vector<Pieza> all;
        uintmax_t total = 0, had = 0;
        for (auto& e : fs::directory_iterator(cpp)) if (e.path().extension() == ".cpp") { all.push_back({e.path(), e.file_size()}); total += e.file_size(); }
        std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.size != b.size ? a.size > b.size : a.src < b.src; });
        auto out = [&](const Pieza& p) { return obj / (p.src.stem().string() + ".o"); };
        for (auto& p : all) if (fs::exists(out(p))) had += p.size;
        std::atomic<uintmax_t> ready{had};
        const uint64_t t0 = SDL_GetTicks();
        std::atomic<bool> falta{true};
        for (int ronda = 0; falta; ++ronda) {               // 2: cada pieza, de la mayor a la menor; otra vuelta para las que Android haya matado
            if (ronda == 6) return fail("Al móvil le falta memoria. Cierra otras aplicaciones y vuelve a intentarlo.");
            falta = false;
            std::atomic<size_t> next{0};
            std::vector<std::thread> pool;
            for (int k = 0; k < hilos; ++k) pool.emplace_back([&, k] {
                for (size_t i; !stop && k < hilos && (i = next++) < all.size();) {
                    const fs::path o = out(all[i]), part = o.string() + ".part";
                    if (fs::exists(o)) continue;
                    const Fin f = run({zig.string(), "clang", "--target=aarch64-linux-android29", "-fPIC", "-nostdinc", "-nostdinc++", "-isystem", (tools / "cxx").string(),
                                       "-isystem", (tools / "include").string(), "-I" + tools.string(), "-std=c++20", "-O1", "-w", "-fexceptions", "-fcxx-exceptions",
                                       "-DNDS_NO_DEBUG", "-c", all[i].src.string(), "-o", part.string()}, dir / ("clang" + std::to_string(k) + ".log"));
                    if (f == Matado) { falta = true; int h = hilos; if (h > 1) hilos.compare_exchange_strong(h, h - 1); continue; }
                    if (f == Mal) return fail("No se ha podido compilar el juego.");
                    std::error_code e;
                    fs::rename(part, o, e);
                    if (e) return fail("No se ha podido guardar el trabajo. ¿Queda espacio en el móvil?");
                    const uintmax_t r = ready += all[i].size;
                    done = 0.12 + 0.84 * r / total;
                    const double s = (SDL_GetTicks() - t0) / 1000.0;
                    if (s > 6) left = (int)(s * (total - r) / std::max<uintmax_t>(1, r - had)) + 12;
                }
            });
            for (auto& t : pool) t.join();
            if (stop) return;
            for (auto& p : all) if (!fs::exists(out(p))) falta = true;     // (las de un hilo que se ha retirado)
        }
        done = 0.96;                                        // 3: todas juntas, en una biblioteca
        {
            std::ofstream f(dir / "piezas.rsp");
            for (auto& p : all) f << out(p).string() << "\n";
        }
        const fs::path made = dir / "traduccion.so";
        if (run({zig.string(), "ld.lld", "-shared", "-soname", "traduccion.so", "-z", "max-page-size=16384", "-z", "defs", "--eh-frame-hdr", "-s",
                 "--version-script=" + (tools / "exporta.txt").string(), "-o", made.string(), "@" + (dir / "piezas.rsp").string(), (tools / "apoyo.o").string(),
                 (bin / "libmain.so").string(), (bin / "libc++_shared.so").string(), (tools / "libc.so").string()}, dir / "enlace.log") != Bien) return fail("No se ha podido terminar la preparación.");
        chmod(made.c_str(), 0444);                          // (Android quiere de solo lectura lo que se carga)
        if (!traduccion_load(made.c_str())) return fail("La preparación no ha salido bien.");
        std::error_code e;
        fs::rename(made, lib, e);
        if (e) return fail("No se ha podido guardar la preparación.");
        done = 1;
    }
};

// cuántos clang a la vez: cada uno usa unos 200 MB, y a ratos 400, y hay que dejar sitio al sistema
int cuantos() {
    const double gb = (double)sysconf(_SC_PHYS_PAGES) * (double)sysconf(_SC_PAGESIZE) / (1 << 30);
    return std::clamp(std::min((int)std::thread::hardware_concurrency(), (int)((gb - 1.9) / 0.45)), 1, 8);
}
std::atomic<bool> g_salir;
bool make(Obra& o) {
    // si la vez anterior se cortó sin despedirse (quizá por memoria), con uno menos
    const std::string marca = (o.dir / "hilos").string(), antes = lee(marca);
    o.hilos = antes.empty() ? cuantos() : std::clamp(std::atoi(antes.c_str()) - 1, 1, 8);
    escribe(marca, std::to_string(o.hilos));
    nds_note("traducción: %d a la vez", (int)o.hilos);
    g_salir = false;
    java("trabajo", "1");
    std::atomic<bool> end{false};
    std::thread th([&] {
        try { o.work(); } catch (const std::exception& e) { nds_note("traducción: %s", e.what()); o.fail("No se ha podido guardar el trabajo. ¿Queda espacio en el móvil?"); }
        end = true;
    });
    uint64_t t = 0;
    while (!end) {
        SDL_PumpEvents();
        if (SDL_HasEvent(SDL_EVENT_QUIT)) { g_cerrando = true; o.cancel(); }
        if (g_salir) o.cancel();
        tareas();
        if (SDL_GetTicks() - t > 250) {
            t = SDL_GetTicks();
            Json j; j.tipo = Json::Objeto;
            j.o["hecho"] = (int)(o.done * 1000); j.o["quedan"] = (int)o.left;
            java("progreso", j.dump());
        }
        SDL_Delay(20);
    }
    th.join();
    java("trabajo", "0");
    borra(marca);
    return o.done == 1;
}
std::string asset(const char* n) { size_t k = 0; void* p = SDL_LoadFile(n, &k); std::string s(p ? (const char*)p : "", p ? k : 0); SDL_free(p); return s; }
}
void preparar_salir() { g_salir = true; }

bool preparar(const std::string& rom) {
    std::string id = asset("receta.txt");
    while (!id.empty() && id.back() <= ' ') id.pop_back();
    const fs::path home = fs::path(g_dir) / "traduccion", lib = home / (id + ".so"), dir = home / ("a-medias-" + id);
    std::error_code e;
    fs::create_directories(home, e);
    auto clean = [&] { for (auto& x : fs::directory_iterator(home, e)) if (x.path() != lib) { std::error_code f; fs::remove_all(x.path(), f); } };
    if (fs::exists(lib)) {
        if (traduccion_load(lib.c_str())) { clean(); return true; }
        fs::remove(lib, e);
    }
    for (auto& x : fs::directory_iterator(home, e)) if (x.path() != dir) { std::error_code f; fs::remove_all(x.path(), f); }
    for (;;) {
        std::string why;
        const auto sp = fs::space(home, e);
        if (!e && sp.available < 1000000000ull && !fs::exists(dir)) why = "Hace falta 1 GB libre mientras se prepara; después ocupa unos 150 MB.";
        else {
            fs::create_directories(dir, e);
            Obra o;
            o.bin = java_dato("biblios"); o.tools = dir / "traductor"; o.dir = dir; o.rom = rom; o.lib = lib;
            const uint64_t t0 = SDL_GetTicks();
            if (!fs::exists(o.tools / "listo") && pregunta("desempaqueta", o.tools.string()) != "ok") { if (g_cerrando) return false; why = "No se ha podido empezar. ¿Queda espacio en el móvil?"; }
            else if (make(o)) { nds_note("traducción: hecha en %.0f s", (SDL_GetTicks() - t0) / 1000.0); clean(); return true; }
            else if (o.why.empty()) return false;
            else why = o.why;
        }
        nds_note("traducción: %s", why.c_str());
        if (aviso("No se ha podido preparar el juego", why, {"Reintentar", "Salir"}) != 0) return false;
        // (si ha faltado memoria o sitio, lo hecho vale; si lo que falla es una pieza, mejor de cero)
        if (why.find("memoria") == std::string::npos && why.find("espacio") == std::string::npos && why.find("libre") == std::string::npos) fs::remove_all(dir, e);
    }
}
