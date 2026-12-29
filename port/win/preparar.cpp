// La traducción en Windows, como preparar.mm: nds-core pasa el .nds a C++, clang (el de Zig, que va en la app) lo compila
// por piezas y su enlazador hace una DLL, que queda en <carpeta de la partida>/traduccion/RECETA.dll. Se puede cerrar a
// medias: cada pieza se guarda entera o no se guarda, y la próxima vez se sigue por donde iba.
#include "win.h"
#include "../actualizar.h"
#include "../ajustes.h"
#include "nds.h"
#include "arm.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <mutex>
#include <thread>
namespace fs = std::filesystem;

namespace {
std::wstring cita(const std::wstring& a) {                  // como la espera cada programa de Windows
    if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
    std::wstring r = L"\"";
    size_t b = 0;
    for (wchar_t c : a) {
        if (c == L'\\') { ++b; continue; }
        r.append(c == L'"' ? 2 * b + 1 : b, L'\\'); b = 0;
        r += c;
    }
    r.append(2 * b, L'\\');
    return r + L"\"";
}
struct Obra {
    fs::path tools, dir, rom, lib;                          // tools: traductor/, junto al programa; dir: el trabajo a medias
    std::atomic<bool> stop{false}, end{false};
    std::atomic<double> done{0};                            // 0 a 1
    std::atomic<int> left{-1};                              // segundos que quedan, o -1
    std::mutex m;
    std::string why;                                        // el primer fallo
    HANDLE job;                                             // lo lanzado muere con la aplicación, pase lo que pase
    Obra() {
        job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION i{};
        i.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &i, sizeof i);
    }
    ~Obra() { CloseHandle(job); }
    void fail(const std::string& s) { std::lock_guard l(m); if (why.empty() && !stop) why = s; stop = true; }
    void cancel() { stop = true; TerminateJobObject(job, 1); }

    bool run(const std::vector<std::wstring>& a, const fs::path& log) {
        std::wstring line;
        for (auto& s : a) line += (line.empty() ? L"" : L" ") + cita(s);
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
        HANDLE in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
        // solo estos dos los hereda: con varios hilos lanzando a la vez, si no, cada uno se llevaría los de los demás
        SIZE_T n = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
        std::vector<char> buf(n);
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof si;
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = in; si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = out;
        si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)buf.data();
        HANDLE both[] = {in, out};
        InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n);
        UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, both, sizeof both, nullptr, nullptr);
        PROCESS_INFORMATION pi{};
        bool ok = false;
        if (!stop) {
            ok = CreateProcessW(a[0].c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS | EXTENDED_STARTUPINFO_PRESENT,
                                nullptr, dir.c_str(), &si.StartupInfo, &pi);
            if (!ok) nds_note("traducción: no se puede ejecutar %s (error %lu)", U(a[0]).c_str(), GetLastError());
        }
        DeleteProcThreadAttributeList(si.lpAttributeList);
        CloseHandle(in); CloseHandle(out);
        if (!ok) return false;
        AssignProcessToJobObject(job, pi.hProcess);
        if (stop) TerminateProcess(pi.hProcess, 1);         // (cancelado justo antes de entrar en el grupo)
        ResumeThread(pi.hThread);
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD st = 1;
        GetExitCodeProcess(pi.hProcess, &st);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        if (st && !stop) nds_note("traducción: %s ha fallado (%lu): %s", U(a[1]).c_str(), st, lee(U(log.wstring())).substr(0, 1500).c_str());
        return st == 0;
    }

    void work() {
        const fs::path cpp = dir / "cpp", obj = dir / "obj";
        const int n = std::clamp((int)std::thread::hardware_concurrency(), 2, 8);
        fs::create_directories(obj);
        if (!fs::exists(dir / "cpp.ok")) {                  // 1: del .nds a C++. No dice cuánto lleva: se calcula por el tiempo
            fs::remove_all(cpp); fs::create_directories(cpp);
            std::atomic<bool> fin{false};
            std::thread clock([&] { for (double t = 0; !fin && !stop; t += 0.1) { done = 0.12 * (1 - std::exp(-t / 25)); Sleep(100); } });
            const bool ok = run({(tools / "nds-core.exe").wstring(), L"recompile", rom.wstring(), L"--out", cpp.wstring(), L"--jobs", std::to_wstring(n),
                                 L"--entries", (tools / "places.txt").wstring(), L"--profile", (tools / "perfil.txt").wstring()}, dir / "nds-core.log");
            fin = true; clock.join();
            if (!ok) return fail("No se ha podido traducir el juego.");
            std::ofstream(dir / "cpp.ok") << "1";
        }
        done = 0.12;
        struct Pieza { fs::path src; uintmax_t size; };
        std::vector<Pieza> all;
        uintmax_t total = 0, had = 0;
        for (auto& e : fs::directory_iterator(cpp)) if (e.path().extension() == ".cpp") { all.push_back({e.path(), e.file_size()}); total += e.file_size(); }
        std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.size != b.size ? a.size > b.size : a.src < b.src; });
        auto out = [&](const Pieza& p) { return obj / (p.src.stem().wstring() + L".o"); };
        for (auto& p : all) if (fs::exists(out(p))) had += p.size;
        std::atomic<uintmax_t> ready{had};
        std::atomic<size_t> next{0};
        const uint64_t t0 = SDL_GetTicks();
        std::vector<std::thread> pool;
        for (int k = 0; k < n; ++k) pool.emplace_back([&, k] {   // 2: cada pieza, de la mayor a la menor
            for (size_t i; !stop && (i = next++) < all.size();) {
                const fs::path o = out(all[i]), part = o.wstring() + L".part";
                if (fs::exists(o)) continue;
                if (!run({(tools / "zig.exe").wstring(), L"clang", L"--target=x86_64-pc-windows-gnu", L"-march=x86-64-v2", L"-nostdinc", L"-nostdinc++", L"-isystem", (tools / "cxx").wstring(),
                          L"-isystem", (tools / "lib/include").wstring(), L"-I" + tools.wstring(), L"-std=c++20", L"-O1", L"-w", L"-fexceptions", L"-fcxx-exceptions",
                          L"-DNDS_NO_DEBUG", L"-c", all[i].src.wstring(), L"-o", part.wstring()}, dir / ("clang" + std::to_string(k) + ".log")))
                    return fail("No se ha podido compilar el juego.");
                if (rename(U(part.wstring()).c_str(), U(o.wstring()).c_str())) return fail("No se ha podido guardar el trabajo. ¿Queda espacio en el disco?");
                const uintmax_t r = ready += all[i].size;
                done = 0.12 + 0.84 * r / total;
                const double s = (SDL_GetTicks() - t0) / 1000.0;
                if (s > 6) left = (int)(s * (total - r) / std::max<uintmax_t>(1, r - had)) + 6;
            }
        });
        for (auto& t : pool) t.join();
        if (stop) return;
        done = 0.96;                                        // 3: todas juntas, en una DLL
        {
            std::ofstream f(dir / "piezas.rsp");
            for (auto& p : all) f << "obj/" << U(p.src.stem().wstring()) << ".o\n";
        }
        const fs::path made = dir / "traduccion.dll";
        if (!run({(tools / "zig.exe").wstring(), L"lld-link", L"-lldmingw", L"-dll", L"-machine:x64", L"-entry:DllMainCRTStartup", L"-out:" + made.wstring(), L"-implib:" + (dir / "sobra.lib").wstring(),
                  L"@piezas.rsp", (tools / "apoyo.o").wstring(), (tools / "libbisagra.a").wstring()}, dir / "enlace.log")) return fail("No se ha podido terminar la preparación.");
        std::error_code e;
        fs::remove(lib, e);
        if (rename(U(made.wstring()).c_str(), U(lib.wstring()).c_str())) return fail("No se ha podido guardar la preparación.");
        if (!traduccion_load(U(lib.wstring()).c_str())) { fs::remove(lib, e); return fail("La preparación no ha salido bien."); }
        done = 1;
    }
};

struct Preparar : Ventana {
    Obra* o;
    HWND bar, text;
    void orden(int id, int) override { if (id == 10) o->cancel(); }
    bool cerrar() override { o->cancel(); return false; }
    void coloca() {
        medida(440, 142);
        pon(L"STATIC", "Preparando el juego…", 0, 24, 18, 392, 24, 0, grande);
        bar = pon(PROGRESS_CLASSW, "", 0, 24, 50, 392, 14);
        SendMessageW(bar, PBM_SETRANGE32, 0, 1000);
        text = pon(L"STATIC", "", 0, 24, 74, 392, 20);
        pon(L"BUTTON", "Salir y seguir luego", WS_TABSTOP, 262, 102, 154, 28, 10);
    }
    void escala() override { while (HWND c = GetWindow(h, GW_CHILD)) DestroyWindow(c); coloca(); }
    void tick() {
        SendMessageW(bar, PBM_SETPOS, (WPARAM)(o->done * 1000), 0);
        const int s = o->left;
        texto(text, s < 0 ? "Solo se hace la primera vez. Suele tardar unos minutos." : s < 50 ? "Queda menos de un minuto."
                          : "Quedan unos " + std::to_string((s + 40) / 60) + " min. Puedes seguir usando el PC.");
    }
};
}

static bool make(Obra& o) {                                 // con su ventana; el trabajo, en otros hilos
    Preparar p;
    p.o = &o;
    if (!p.crea(L"Bisagra", 440, 142)) return false;
    p.coloca(); p.tick(); p.muestra();
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);     // (que no se duerma a mitad)
    std::thread th([&] {
        try { o.work(); } catch (const std::exception& e) { nds_note("traducción: %s", e.what()); o.fail("No se ha podido guardar el trabajo. ¿Queda espacio en el disco?"); }
        en_principal([&] { o.end = true; });
    });
    const int t = cada(250, [&] { p.tick(); });
    MSG m;
    while (!o.end && GetMessageW(&m, nullptr, 0, 0) > 0) if (!ventanas_mensaje(&m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    if (!o.end) o.cancel();
    th.join();
    para(t);
    SetThreadExecutionState(ES_CONTINUOUS);
    p.destruye();
    return o.done == 1;
}

bool preparar(const std::string& rom) {
    const fs::path tools = fs::path(W(app_dir())) / "traductor", home = fs::path(W(g_dir)).make_preferred() / "traduccion";
    std::string id;
    std::ifstream(tools / "receta.txt") >> id;
    std::error_code e;
    fs::create_directories(home, e);
    const fs::path lib = home / (id + ".dll"), dir = home / ("a-medias-" + id);
    auto clean = [&] { for (auto& x : fs::directory_iterator(home, e)) if (x.path() != lib) { std::error_code f; fs::remove_all(x.path(), f); } };
    if (fs::exists(lib)) {
        if (traduccion_load(U(lib.wstring()).c_str())) { clean(); return true; }
        fs::remove(lib, e);
    }
    act_alive();                                            // la app funciona: tras actualizar, nadie espera a que esto acabe
    for (auto& x : fs::directory_iterator(home, e)) if (x.path() != dir && x.path().filename().string().rfind("a-medias-", 0) == 0) { std::error_code f; fs::remove_all(x.path(), f); }
    for (;;) {
        std::string why;
        const auto sp = fs::space(home, e);
        if (!e && sp.available < 1200000000ull && !fs::exists(dir)) why = "Hacen falta 1,2 GB libres mientras se prepara; después ocupa unos 150 MB.";
        else {
            fs::create_directories(dir, e);
            Obra o;
            o.tools = tools; o.dir = dir; o.rom = fs::path(W(rom)).make_preferred(); o.lib = lib;
            const uint64_t t0 = SDL_GetTicks();
            if (make(o)) { nds_note("traducción: hecha en %.0f s", (SDL_GetTicks() - t0) / 1000.0); clean(); return true; }
            if (o.why.empty()) return false;
            why = o.why;
        }
        nds_note("traducción: %s", why.c_str());
        if (aviso("No se ha podido preparar el juego", why + "\n\nLos detalles están en log.txt, en la carpeta de la partida.", {"Reintentar", "Salir"}) != 0) return false;
        fs::remove_all(dir, e);
    }
}
