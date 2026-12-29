// El instalador: lleva detrás, pegado, el .zip de la aplicación. La pone en %LOCALAPPDATA%\Programs\Bisagra, sin pedir
// permisos de administrador, con sus accesos directos, y la abre. Si ya estaba, la cambia; la partida no está ahí.
// --callado: sin ventanas (devuelve 0 si ha ido bien).
#include "instalado.h"
#include "zip.h"
#include <thread>
namespace fs = std::filesystem;
HWND ventana_juego() { return nullptr; }

struct Inst : Ventana {
    HWND ir, bar, text, mesa;
    std::string zip, version, mal;
    std::atomic<double> va{0};
    bool haciendo = false, hecho = false;
    int reloj = 0;
    void coloca() {
        pon(L"STATIC", "Instalar Bisagra " + version, 0, 24, 20, 400, 26, 0, grande);
        text = pon(L"STATIC", "Se instala solo para ti, sin permisos de administrador. Ocupa unos 250 MB. Si ya la tenías, se actualiza: tu partida y tu archivo del juego no se tocan.", SS_NOPREFIX, 24, 54, 400, 54);
        mesa = pon(L"BUTTON", "Crear un acceso directo en el escritorio", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 112, 400, 22, 11);
        SendMessageW(mesa, BM_SETCHECK, BST_CHECKED, 0);
        bar = pon(PROGRESS_CLASSW, "", 0, 24, 148, 270, 14);
        ShowWindow(bar, SW_HIDE);
        ir = pon(L"BUTTON", "Instalar", WS_TABSTOP | BS_DEFPUSHBUTTON, 314, 140, 110, 30, IDOK);
        SetFocus(ir);
    }
    std::string instala(bool acceso) {                      // vacío: bien
        const std::string dir = programas(), nueva = dir + ".nueva", vieja = dir + ".anterior";
        std::error_code e;
        auto P = [](const std::string& s) { return fs::path(W(s)); };
        fs::remove_all(P(nueva), e); fs::create_directories(P(nueva), e);
        if (!zip_saca(zip, nueva, [&](double v) { va = v; })) { fs::remove_all(P(nueva), e); return "No se ha podido copiar la aplicación. Hacen falta unos 250 MB libres; si los hay, puede que la descarga esté dañada o que el antivirus la haya parado."; }
        if (fs::exists(P(dir))) {
            // si está abierta, la carpeta no se deja mover
            fs::remove_all(P(vieja), e);
            bool ok = false;
            for (int i = 0; i < 20 && !ok; ++i) { ok = MoveFileExW(W(dir).c_str(), W(vieja).c_str(), 0); if (!ok) Sleep(100); }
            if (!ok) { fs::remove_all(P(nueva), e); return "Bisagra está abierta. Ciérrala y vuelve a pulsar Instalar."; }
        }
        bool ok = false;
        for (int i = 0; i < 50 && !ok; ++i) { ok = MoveFileExW(W(nueva + "\\Bisagra").c_str(), W(dir).c_str(), 0); if (!ok) Sleep(100); }
        if (!ok) { MoveFileExW(W(vieja).c_str(), W(dir).c_str(), 0); fs::remove_all(P(nueva), e); return "Windows no ha dejado escribir en la carpeta de programas."; }
        fs::remove_all(P(nueva), e); fs::remove_all(P(vieja), e);
        instalado_apunta(version, acceso);
        return "";
    }
    void orden(int id, int) override {
        if (id != IDOK || haciendo) return;
        if (hecho) { lanza(programas() + "\\Bisagra.exe", {}, programas()); PostQuitMessage(0); return; }
        haciendo = true;
        const bool acceso = SendMessageW(mesa, BM_GETCHECK, 0, 0) == BST_CHECKED;
        EnableWindow(ir, FALSE); EnableWindow(mesa, FALSE); ShowWindow(bar, SW_SHOW);
        texto(text, "Instalando…");
        SendMessageW(bar, PBM_SETRANGE32, 0, 1000);
        reloj = cada(100, [this] { SendMessageW(bar, PBM_SETPOS, (WPARAM)(va * 1000), 0); });
        std::thread([=, this] {
            const std::string m = instala(acceso);
            en_principal([=, this] {
                para(reloj);
                haciendo = false; hecho = m.empty();
                ShowWindow(bar, SW_HIDE); EnableWindow(ir, TRUE);
                if (hecho) ShowWindow(mesa, SW_HIDE); else EnableWindow(mesa, TRUE);
                texto(text, hecho ? "Instalada. La encontrarás en el menú Inicio como «Bisagra»." : m);
                texto(ir, hecho ? "Abrir" : "Instalar");
                SetFocus(ir);
            });
        }).detach();
    }
    bool cerrar() override { return !haciendo; }
    void cerrada() override { PostQuitMessage(0); }
    void escala() override { if (haciendo || hecho) return; while (HWND c = GetWindow(h, GW_CHILD)) DestroyWindow(c); medida(448, 188); coloca(); }
};

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR line, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    win_init();
    wchar_t me[32768];
    GetModuleFileNameW(nullptr, me, 32768);
    static Inst i;
    const std::string todo = lee(U(me));                    // al final: el .zip, la versión (16 octetos), lo que mide (8) y «BISAGRA1»
    if (todo.size() < 32 || todo.compare(todo.size() - 8, 8, "BISAGRA1")) { aviso("El instalador está incompleto", "Vuelve a descargarlo."); return 1; }
    uint64_t n;
    memcpy(&n, &todo[todo.size() - 16], 8);
    if (n + 32 > todo.size()) { aviso("El instalador está incompleto", "Vuelve a descargarlo."); return 1; }
    i.version = todo.substr(todo.size() - 32, 16).c_str();
    i.zip = todo.substr(todo.size() - 32 - n, n);
    if (strstr(line, "--callado")) return i.instala(false).empty() ? 0 : 1;
    if (!i.crea(L"Instalar Bisagra", 448, 188)) return 1;
    i.coloca();
    i.muestra();
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) if (!ventanas_mensaje(&m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
