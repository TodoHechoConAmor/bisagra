// La traducción. La aplicación no lleva nada del juego: aquí, en cada Mac y a partir del .nds de cada persona, nds-core
// lo pasa a C++ y clang (el de Zig, que va en la app) a una biblioteca de código ARM64, que queda en
// <carpeta de la partida>/traduccion/RECETA.dylib. RECETA es el resumen de todo lo que decide cómo sale (el traductor,
// arm.h, los datos y el compilador): una versión nueva que no lo cambie usa la que ya hay.
// El trabajo va por piezas y cada una se guarda entera o no se guarda: al cerrar a medias, se sigue por donde iba.
#import <Cocoa/Cocoa.h>
#include "actualizar.h"
#include "ajustes.h"
#include "nds.h"
#include "arm.h"
#include <SDL3/SDL.h>
#include <atomic>
#include <algorithm>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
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
    fs::path tools, dir, rom, lib;                          // tools: Resources/traductor; dir: el trabajo a medias
    std::atomic<bool> stop{false};
    std::atomic<double> done{0};                            // 0 a 1
    std::atomic<int> left{-1};                              // segundos que quedan, o -1
    std::mutex m;
    std::set<pid_t> kids;
    std::string why;                                        // el primer fallo
    void fail(const std::string& s) { std::lock_guard l(m); if (why.empty() && !stop) why = s; stop = true; }
    void cancel() { stop = true; std::lock_guard l(m); for (pid_t p : kids) kill(p, SIGKILL); }

    bool run(const std::vector<std::string>& a, const fs::path& log) {
        std::vector<char*> v;
        for (auto& s : a) v.push_back((char*)s.c_str());
        v.push_back(nullptr);
        const std::string home = "HOME=" + dir.string(), c1 = "ZIG_GLOBAL_CACHE_DIR=" + (dir / "zig").string(), c2 = "ZIG_LOCAL_CACHE_DIR=" + (dir / "zig").string(),
                          tmp = "TMPDIR=" + dir.string();
        char* env[] = {(char*)"PATH=/usr/bin:/bin", (char*)home.c_str(), (char*)c1.c_str(), (char*)c2.c_str(), (char*)tmp.c_str(), nullptr};
        posix_spawnattr_t at; posix_spawnattr_init(&at); posix_spawnattr_setflags(&at, POSIX_SPAWN_CLOEXEC_DEFAULT);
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
        if (e) { nds_note("traducción: %s: %s", v[0], strerror(e)); return false; }
        siginfo_t si;
        while (waitid(P_PID, p, &si, WEXITED | WNOWAIT) && errno == EINTR) {}
        int st = 0;
        { std::lock_guard l(m); kids.erase(p); }            // (antes de recogerlo: su número aún es suyo)
        while (waitpid(p, &st, 0) < 0 && errno == EINTR) {}
        if (st && !stop) {
            std::ifstream f(log); std::string t((std::istreambuf_iterator<char>(f)), {});
            nds_note("traducción: %s ha fallado (%d): %s", v[1], st, t.substr(0, 1500).c_str());
        }
        return st == 0;
    }

    void work() {
        const fs::path cpp = dir / "cpp", obj = dir / "obj";
        const int n = std::clamp((int)std::thread::hardware_concurrency(), 2, 8);
        fs::create_directories(obj);
        if (!fs::exists(dir / "cpp.ok")) {                  // 1: del .nds a C++. No dice cuánto lleva: se calcula por el tiempo
            fs::remove_all(cpp); fs::create_directories(cpp);
            std::atomic<bool> end{false};
            std::thread clock([&] { for (double t = 0; !end && !stop; t += 0.1) { done = 0.12 * (1 - std::exp(-t / 25)); usleep(100000); } });
            const bool ok = run({(tools / "nds-core").string(), "recompile", rom.string(), "--out", cpp.string(), "--jobs", std::to_string(n),
                                 "--entries", (tools / "places.txt").string(), "--profile", (tools / "perfil.txt").string()}, dir / "nds-core.log");
            end = true; clock.join();
            if (!ok) return fail("No se ha podido traducir el juego.");
            std::ofstream(dir / "cpp.ok") << "1";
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
        std::atomic<size_t> next{0};
        const uint64_t t0 = SDL_GetTicks();
        std::vector<std::thread> pool;
        for (int k = 0; k < n; ++k) pool.emplace_back([&, k] {   // 2: cada pieza, de la mayor a la menor
            for (size_t i; !stop && (i = next++) < all.size();) {
                const fs::path o = out(all[i]), part = o.string() + ".part";
                if (fs::exists(o)) continue;
                if (!run({(tools / "zig").string(), "clang", "--target=arm64-apple-macos14.0", "-nostdinc", "-nostdinc++", "-isystem", (tools / "cxx").string(),
                          "-isystem", (tools / "lib/include").string(), "-I" + tools.string(), "-std=c++20", "-O1", "-w", "-fexceptions", "-fcxx-exceptions",
                          "-DNDS_NO_DEBUG", "-c", all[i].src.string(), "-o", part.string()}, dir / ("clang" + std::to_string(k) + ".log")))
                    return fail("No se ha podido compilar el juego.");
                std::error_code e;
                fs::rename(part, o, e);
                if (e) return fail("No se ha podido guardar el trabajo. ¿Queda espacio en el disco?");
                const uintmax_t r = ready += all[i].size;
                done = 0.12 + 0.84 * r / total;
                const double s = (SDL_GetTicks() - t0) / 1000.0;
                if (s > 6) left = (int)(s * (total - r) / std::max<uintmax_t>(1, r - had)) + 6;
            }
        });
        for (auto& t : pool) t.join();
        if (stop) return;
        done = 0.96;                                        // 3: todas juntas, en una biblioteca
        const fs::path made = dir / "traduccion.dylib";
        std::vector<std::string> a = {(tools / "zig").string(), "build-lib", "-dynamic", "-target", "aarch64-macos.14.0", "-lc", "-fstrip", "-fallow-shlib-undefined",
                                      "--name", "traduccion", "-femit-bin=" + made.string()};
        for (auto& p : all) a.push_back(out(p).string());
        if (!run(a, dir / "enlace.log")) return fail("No se ha podido terminar la preparación.");
        if (!traduccion_load(made.c_str())) return fail("La preparación no ha salido bien.");
        std::error_code e;
        fs::rename(made, lib, e);
        if (e) return fail("No se ha podido guardar la preparación.");
        done = 1;
    }
};
}

@interface Preparar : NSObject <NSWindowDelegate> {
@public
    Obra* o;
    NSTextField *title, *text;
    NSProgressIndicator* bar;
    NSWindow* win;
}
@end
@implementation Preparar
- (void)quit:(id)s { o->cancel(); }
- (BOOL)windowShouldClose:(NSWindow*)w { o->cancel(); return NO; }
- (void)tick:(NSTimer*)t {
    if (SDL_HasEvent(SDL_EVENT_QUIT)) o->cancel();          // (⌘Q o el Dock: lo recoge SDL)
    bar.doubleValue = o->done;
    const int s = o->left;
    text.stringValue = s < 0 ? @"Solo se hace la primera vez. Suele tardar unos minutos." : s < 50 ? @"Queda menos de un minuto."
                       : [NSString stringWithFormat:@"Quedan unos %d min. Puedes seguir usando el Mac.", (s + 40) / 60];
}
- (void)end { [NSApp stopModal]; }
@end

static bool make(Obra& o) {                                 // con su ventana; el trabajo, en otro hilo
    Preparar* p = [Preparar new];
    p->o = &o;
    NSWindow* w = p->win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 440, 150) styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
                                                         backing:NSBackingStoreBuffered defer:NO];
    w.title = @"Bisagra"; w.delegate = p; w.releasedWhenClosed = NO;
    p->title = [NSTextField labelWithString:@"Preparando el juego…"];
    p->title.font = [NSFont boldSystemFontOfSize:15];
    p->title.frame = NSMakeRect(24, 106, 392, 22);
    p->bar = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(24, 78, 392, 16)];
    p->bar.indeterminate = NO; p->bar.minValue = 0; p->bar.maxValue = 1;
    p->text = [NSTextField labelWithString:@""];
    p->text.textColor = NSColor.secondaryLabelColor;
    p->text.frame = NSMakeRect(24, 52, 392, 18);
    NSButton* b = [NSButton buttonWithTitle:@"Salir y seguir luego" target:p action:@selector(quit:)];
    b.frame = NSMakeRect(262, 12, 160, 30);
    for (NSView* v in @[p->title, p->bar, p->text, b]) [w.contentView addSubview:v];
    [w center]; [w makeKeyAndOrderFront:nil]; [NSApp activateIgnoringOtherApps:YES];
    id awake = [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiated reason:@"Preparar el juego"];
    NSTimer* t = [NSTimer timerWithTimeInterval:0.25 target:p selector:@selector(tick:) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes];
    [p tick:nil];
    std::thread th([&o, p] {
        try { o.work(); } catch (const std::exception& e) { nds_note("traducción: %s", e.what()); o.fail("No se ha podido guardar el trabajo. ¿Queda espacio en el disco?"); }
        dispatch_async(dispatch_get_main_queue(), ^{ [p end]; });
    });
    [NSApp runModalForWindow:w];
    th.join();
    [t invalidate]; [w orderOut:nil];
    [NSProcessInfo.processInfo endActivity:awake];
    return o.done == 1;
}

bool preparar(const std::string& rom) { @autoreleasepool {
    const fs::path tools = fs::path(NSBundle.mainBundle.resourcePath.fileSystemRepresentation) / "traductor", home = fs::path(g_dir) / "traduccion";
    std::string id;
    std::ifstream(tools / "receta.txt") >> id;
    std::error_code e;
    fs::create_directories(home, e);
    const fs::path lib = home / (id + ".dylib"), dir = home / ("a-medias-" + id);
    auto clean = [&] { for (auto& x : fs::directory_iterator(home, e)) if (x.path() != lib) { std::error_code f; fs::remove_all(x.path(), f); } };
    if (fs::exists(lib)) {
        if (traduccion_load(lib.c_str())) { clean(); return true; }
        fs::remove(lib, e);
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) return false;
    act_alive();                                            // la app funciona: tras actualizar, nadie espera a que esto acabe
    for (auto& x : fs::directory_iterator(home, e)) if (x.path() != dir && x.path().filename().string().rfind("a-medias-", 0) == 0) { std::error_code f; fs::remove_all(x.path(), f); }
    for (;;) {
        std::string why;
        const auto sp = fs::space(home, e);
        if (!e && sp.available < 1200000000ull && !fs::exists(dir)) why = "Hacen falta 1,2 GB libres mientras se prepara; después ocupa unos 150 MB.";
        else {
            fs::create_directories(dir, e);
            Obra o;
            o.tools = tools; o.dir = dir; o.rom = rom; o.lib = lib;
            const uint64_t t0 = SDL_GetTicks();
            if (make(o)) { nds_note("traducción: hecha en %.0f s", (SDL_GetTicks() - t0) / 1000.0); clean(); SDL_FlushEvent(SDL_EVENT_QUIT); return true; }
            if (o.why.empty()) return false;
            why = o.why;
        }
        nds_note("traducción: %s", why.c_str());
        NSAlert* a = [NSAlert new];
        a.messageText = @"No se ha podido preparar el juego";
        a.informativeText = [NSString stringWithFormat:@"%s\n\nLos detalles están en log.txt, en la carpeta de la partida.", why.c_str()];
        [a addButtonWithTitle:@"Reintentar"]; [a addButtonWithTitle:@"Salir"];
        if ([a runModal] != NSAlertFirstButtonReturn) return false;
        fs::remove_all(dir, e);
    }
} }
