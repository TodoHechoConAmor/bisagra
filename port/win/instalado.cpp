#include "instalado.h"
#include <objbase.h>
#include <shlobj.h>
namespace fs = std::filesystem;
static const wchar_t kClave[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Bisagra";

static std::string conocida(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::string s;
    if (SHGetKnownFolderPath(id, 0, nullptr, &p) == S_OK) s = U(p);
    CoTaskMemFree(p);
    return s;
}
std::string programas() { return conocida(FOLDERID_LocalAppData) + "\\Programs\\Bisagra"; }
HANDLE lanza(const std::string& exe, const std::vector<std::string>& args, const std::string& en) {
    std::wstring l = L"\"" + fs::path(W(exe)).make_preferred().wstring() + L"\"";
    for (auto& a : args) l += L" \"" + W(a) + L"\"";        // (ninguno acaba en «\» ni lleva comillas)
    STARTUPINFOW s{};
    s.cb = sizeof s;
    PROCESS_INFORMATION p;
    AllowSetForegroundWindow(ASFW_ANY);
    if (!CreateProcessW(nullptr, l.data(), nullptr, nullptr, FALSE, 0, nullptr, fs::path(W(en)).make_preferred().c_str(), &s, &p)) return nullptr;
    CloseHandle(p.hThread);
    return p.hProcess;
}
static bool acceso(const std::string& lnk, const std::string& exe) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IShellLinkW* s = nullptr;
    IPersistFile* f = nullptr;
    bool ok = SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&s));
    if (ok) {
        s->SetPath(W(exe).c_str());
        s->SetWorkingDirectory(W(exe.substr(0, exe.find_last_of('\\'))).c_str());
        ok = SUCCEEDED(s->QueryInterface(IID_IPersistFile, (void**)&f)) && SUCCEEDED(f->Save(W(lnk).c_str(), TRUE));
        if (f) f->Release();
        s->Release();
    }
    CoUninitialize();
    return ok;
}
static std::string inicio() { return conocida(FOLDERID_Programs) + "\\Bisagra.lnk"; }
static std::string escritorio() { return conocida(FOLDERID_Desktop) + "\\Bisagra.lnk"; }
static void pon(const wchar_t* k, const std::string& v) { const std::wstring w = W(v); RegSetKeyValueW(HKEY_CURRENT_USER, kClave, k, REG_SZ, w.c_str(), (DWORD)(w.size() + 1) * 2); }
bool instalado_apunta(const std::string& version, bool mesa) {
    const std::string dir = programas(), exe = dir + "\\Bisagra.exe";
    const DWORD uno = 1, kb = 240000;
    pon(L"DisplayName", "Bisagra"); pon(L"DisplayVersion", version); pon(L"DisplayIcon", exe); pon(L"Publisher", "Bisagra");
    pon(L"InstallLocation", dir); pon(L"UninstallString", "\"" + exe + "\" --desinstala");
    for (auto k : {L"NoModify", L"NoRepair"}) RegSetKeyValueW(HKEY_CURRENT_USER, kClave, k, REG_DWORD, &uno, 4);
    RegSetKeyValueW(HKEY_CURRENT_USER, kClave, L"EstimatedSize", REG_DWORD, &kb, 4);
    if (mesa) acceso(escritorio(), exe);
    return acceso(inicio(), exe);
}
void instalado_refresca(const std::string& version) {
    wchar_t d[1024], v[64];
    DWORD n = sizeof d, m = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, kClave, L"InstallLocation", RRF_RT_REG_SZ, nullptr, d, &n) || lstrcmpiW(d, W(app_dir()).c_str())) return;
    if (RegGetValueW(HKEY_CURRENT_USER, kClave, L"DisplayVersion", RRF_RT_REG_SZ, nullptr, v, &m) || U(v) != version) pon(L"DisplayVersion", version);
}
// Una copia en la carpeta temporal hace el trabajo (un programa no puede borrarse a sí mismo): --desinstala PID
int desinstala(int argc, char** argv) {
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    if (argc < 3) {
        if (aviso("¿Desinstalar Bisagra?", "Se quitará la aplicación. Tu partida, tus ajustes y tu archivo del juego se quedan en su carpeta; si no los quieres, bórrala después:\n\n" + fs::path(W(casa())).make_preferred().string(), {"Desinstalar", "Cancelar"}) != 0) return 1;
        const std::string x = U(t) + "bisagra-desinstala.exe";
        if (!CopyFileW(W(app_dir() + "/Bisagra.exe").c_str(), W(x).c_str(), FALSE)) return 1;
        return lanza(x, {"--desinstala", std::to_string(GetCurrentProcessId())}, U(t).substr(0, U(t).size() - 1)) ? 0 : 1;
    }
    if (HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)std::atoll(argv[2]))) { WaitForSingleObject(p, 20000); CloseHandle(p); }
    const std::string dir = programas();
    std::error_code e;
    // primero el programa: si está abierto no se deja borrar, y así no se queda a medias
    bool ok = false;
    for (int i = 0; i < 30 && !ok; ++i) { ok = DeleteFileW(W(dir + "\\Bisagra.exe").c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND; if (!ok) Sleep(100); }
    if (!ok) { aviso("No se ha podido desinstalar", "Cierra Bisagra y vuelve a intentarlo."); return 1; }
    fs::remove_all(fs::path(W(dir)), e);
    DeleteFileW(W(inicio()).c_str()); DeleteFileW(W(escritorio()).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, kClave);
    aviso("Bisagra se ha desinstalado", "Tu partida sigue en su carpeta, por si vuelves.");
    MoveFileExW(W(app_dir() + "/bisagra-desinstala.exe").c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    return 0;
}
