// Las actualizaciones en Windows, como actualizar.mm: windows.json, su firma (windows.json.sig) y la app en un .zip, junto
// al enlace. Solo vale lo firmado con la clave de quien hace la app. Los datos de esta versión están en datos.json, junto
// al programa. La carpeta se cambia desde una copia aparte del programa (--cambia), con la app ya cerrada; si la nueva no
// llega a arrancar, vuelve la anterior.
#include "win.h"
#include "zip.h"
#include "instalado.h"
#include "../actualizar.h"
#include "../ajustes.h"
#include "nds.h"
#include <algorithm>
#include <thread>
namespace fs = std::filesystem;
bool cart_busy();
void (*g_act_changed)();

static ActEstado g_st = ActNada;
static std::string g_text, g_new, g_notes, g_zip, g_sum;
static long long g_bytes;
static bool g_ask;                                          // hay que avisar de la versión nueva
static std::string conf() { return g_dir + "/actualizaciones.json"; }
static std::string work() { return g_dir + "/actualizar"; }
static Json load() { Json j; if (!Json::parse(lee(conf()), j) || j.tipo != Json::Objeto) { j = Json(); j.tipo = Json::Objeto; } return j; }
static void store(const char* k, const Json& v) { Json j = load(); j.o[k] = v; escribe(conf(), j.dump()); }
static std::string info(const char* k) { static Json j; if (j.tipo == Json::Nada) Json::parse(lee(app_dir() + "/datos.json"), j); return j[k].texto(4000); }
static void set(ActEstado s, const std::string& t) { g_st = s; g_text = t; if (g_act_changed) g_act_changed(); }

ActEstado act_state() { return g_st; }
std::string act_version() { return info("version"); }
std::string act_text() { return g_text; }
std::string act_notes() { return g_st == ActHay || g_st == ActBajando ? g_notes : ""; }
std::string act_link() { const std::string v = load()["enlace"].texto(4000); return v.empty() ? info("enlace") : v; }
bool act_auto() { const Json j = load(); return j["auto"].tipo != Json::Bool || j["auto"].n; }
void act_set_auto(bool on) { store("auto", on); }
static std::string limpia(std::string s) {
    while (!s.empty() && std::strchr(" \t\r\n", s.back())) s.pop_back();
    while (!s.empty() && std::strchr(" \t\r\n", s[0])) s.erase(0, 1);
    return s;
}
static std::string clean(const std::string& x) {            // https; o este mismo equipo, para las pruebas
    const std::string s = limpia(x);
    const bool https = !s.rfind("https://", 0), here = !s.rfind("http://127.0.0.1:", 0) || !s.rfind("http://127.0.0.1/", 0);
    return s.size() < 2000 && s.find_first_of(" \"<>\\") == std::string::npos && ((https && s.size() > 8 && s[8] != '/') || here) ? s : "";
}
static std::string at(const std::string& name) {            // junto al enlace (se conserva lo que lleve detrás de «?»)
    std::string u = clean(act_link()), q;
    if (u.empty()) return "";
    if (const size_t i = u.find_first_of("?#"); i != std::string::npos) { q = u[i] == '?' ? u.substr(i) : ""; u.resize(i); }
    for (const char* f : {"version.json", "windows.json"}) if (u.size() > strlen(f) && u.compare(u.size() - strlen(f), strlen(f), f) == 0) u.resize(u.size() - strlen(f));
    if (u.back() != '/') u += '/';
    return u + name + q;
}
bool act_set_link(const std::string& s) {
    if (limpia(s).empty()) { store("enlace", ""); g_zip.clear(); act_check(false); return true; }
    const std::string u = clean(s);
    if (u.empty()) return false;
    if (u != act_link()) { store("enlace", u); g_zip.clear(); }
    act_check(true);
    return true;
}
static bool parse(const std::string& v, long out[3]) {      // solo números y puntos; lo demás no es una versión
    out[0] = out[1] = out[2] = 0;
    int k = 0, n = 0;
    for (char c : v) {
        if (c == '.') { if (!n || ++k > 2) return false; n = 0; }
        else if (c >= '0' && c <= '9' && ++n <= 6) out[k] = out[k] * 10 + (c - '0');
        else return false;
    }
    return n > 0;
}
static int compare(const std::string& a, const std::string& b) {
    long x[3], y[3];
    if (!parse(a, x) || !parse(b, y)) return 0;
    for (int i = 0; i < 3; ++i) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
static void get(const std::string& u, std::function<void(const std::string& d, const std::string& why)> done) {
    Peticion p;
    p.url = u;
    http(p, [done](Respuesta r) {
        done(r.cuerpo, r.estado == 0 ? "No hay conexión con el sitio de las actualizaciones." : !r.ok() ? "El enlace de actualizaciones no responde bien (" + std::to_string(r.estado) + ")." : "");
    });
}
void act_check(bool asked) {
    if (g_st == ActMirando || g_st == ActBajando || g_st == ActPoniendo) return;
    const std::string a = at("windows.json"), b = at("windows.json.sig");
    if (a.empty()) { set(ActSinEnlace, "Pega el enlace de actualizaciones que te hayan pasado."); return; }
    set(ActMirando, "Buscando…");
    get(a, [=](const std::string& d, const std::string& why) {
        if (!why.empty()) { set(ActError, why); return; }
        get(b, [=](const std::string& sig, const std::string& why2) {
            if (!why2.empty()) { set(ActError, why2); return; }
            std::string key;
            if (!unb64(info("clave"), key) || !firma_ok(key, d, sig)) { set(ActError, "La actualización no lleva la firma correcta, así que no se va a usar."); return; }
            Json j;
            long x[3];
            Json::parse(d, j);
            const std::string v = j["version"].texto(20), z = j["archivo"].texto(200), h = j["sha256"].texto(64);
            if (!parse(v, x) || h.size() != 64 || z.empty() || z.find('/') != std::string::npos || j["bytes"].num() <= 0) { set(ActError, "La información de la actualización no se entiende."); return; }
            if (compare(v, act_version()) <= 0) { set(ActAlDia, "Tienes la última versión (" + act_version() + ")."); return; }
            g_new = v; g_zip = z; g_sum = h; g_bytes = j["bytes"].num(); g_notes = j["novedades"].texto(20000);
            const bool bad = load()["fallida"].texto(20) == v;
            g_ask = !asked && !bad;
            set(ActHay, bad ? "La versión " + v + " no llegó a arrancar en este equipo y se volvió a la anterior. Puedes intentarlo otra vez."
                            : "Hay una versión nueva: " + v + " (" + std::to_string(std::max(1ll, (g_bytes + 500000) / 1000000)) + " MB).");
        });
    });
}
static std::string vecina(const char* x) { return app_dir() + x; }     // al lado de la app: cambiar una por otra es solo un cambio de nombre
static bool quita(const std::string& p) { std::error_code e; fs::remove_all(fs::path(W(p)), e); return !e; }

static void apply(const std::string& fresh) {               // todo comprobado: a cambiarla
    if (ui_trade_open()) { set(ActHay, "Termina o cierra antes el intercambio, y vuelve a pulsar Actualizar."); return; }
    if (cart_busy()) { set(ActHay, "El juego está guardando. Espera un momento y vuelve a pulsar Actualizar."); return; }
    if (!ui_confirm(("¿Instalar ahora la versión " + g_new + "?").c_str(),
                    "El juego se cerrará y se volverá a abrir. Se perderá lo que no hayas guardado dentro del juego; la partida guardada, los ajustes y tu archivo del juego no se tocan.", "Instalar y reabrir")) {
        set(ActHay, "La versión " + g_new + " no se ha instalado.");
        quita(fresh);
        return;
    }
    partida_backup();
    ajustes_save();
    const std::string exe = work() + "/cambia.exe";
    DeleteFileW(W(work() + "/fallo").c_str()); DeleteFileW(W(work() + "/viva").c_str());
    const char* secs = std::getenv("BISAGRA_ESPERA");
    if (!CopyFileW(W(app_dir() + "/Bisagra.exe").c_str(), W(exe).c_str(), FALSE) ||
        !lanza(exe, {"--cambia", std::to_string(GetCurrentProcessId()), app_dir(), fresh, work(), g_new, secs && atoi(secs) > 0 ? secs : "60"}, work())) {
        set(ActError, "No se ha podido empezar la instalación.");
        return;
    }
    TerminateProcess(GetCurrentProcess(), 0);               // (la partida ya está en el disco, como en ui_restart)
}
void act_install() {
    if (g_st != ActHay || g_zip.empty()) return;
    const std::string fresh = vecina(".nueva"), w = work(), v = g_new, want = g_sum;
    quita(fresh); quita(w);
    std::error_code e;
    fs::create_directories(fs::path(W(w)), e);
    if (!CreateDirectoryW(W(fresh).c_str(), nullptr)) { set(ActError, "Aquí no se puede actualizar: Windows no deja escribir junto a la aplicación. Instálala con el instalador."); return; }
    set(ActBajando, "Descargando la versión " + v + "…");
    Peticion p;
    p.url = at(g_zip); p.archivo = w + "/nueva.zip"; p.tope = 1u << 30;
    static HttpP t;
    static int reloj;
    t = http(p, [=](Respuesta r) {
        para(reloj);
        if (!r.ok()) { set(ActHay, r.estado == -1 ? "No se ha podido guardar la descarga. ¿Queda espacio en el disco?" : "No se ha podido descargar. Comprueba la conexión y vuelve a intentarlo."); quita(fresh); return; }
        set(ActPoniendo, "Comprobando la descarga…");
        std::thread([=] {
            std::string why, z = lee(p.archivo);
            Json j;
            if (hex(sha256(z)) != want) why = "La descarga ha llegado dañada. Vuelve a intentarlo.";
            else if (!zip_saca(z, fresh)) why = "No se ha podido descomprimir. ¿Queda espacio en el disco?";
            else if (!Json::parse(lee(fresh + "/Bisagra/datos.json"), j) || j["version"].texto(20) != v || GetFileAttributesW(W(fresh + "/Bisagra/Bisagra.exe").c_str()) == INVALID_FILE_ATTRIBUTES)
                why = "La descarga no es la aplicación que se esperaba.";
            DeleteFileW(W(p.archivo).c_str());
            en_principal([=] { if (!why.empty()) { set(ActHay, why); quita(fresh); return; } apply(fresh); });
        }).detach();
    });
    reloj = cada(250, [=] { if (g_st == ActBajando && t->recibido > 0) set(ActBajando, "Descargando la versión " + v + ": " + std::to_string(std::min(100ll, t->recibido * 100 / std::max(1ll, g_bytes))) + " %"); });
}

// --cambia PID APP NUEVA TRABAJO VERSIÓN SEGUNDOS: espera a que la app se cierre, pone la nueva, la abre y aguarda su señal.
int act_cambia(int c, char** a) {
    if (c != 8) return 2;
    const std::string app = a[3], fresh = a[4], wk = a[5], v = a[6], old = app + ".anterior";
    std::freopen((wk + "/cambia.log").c_str(), "w", stdout);
    if (HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)std::atoll(a[2]))) { const DWORD r = WaitForSingleObject(p, 30000); CloseHandle(p); if (r) return 1; }
    auto mueve = [](const std::string& x, const std::string& y) {      // (el antivirus o el Explorador pueden tardar en soltarla)
        for (int i = 0; i < 100; ++i) { if (MoveFileExW(W(x).c_str(), W(y).c_str(), 0)) return true; Sleep(100); }
        return false;
    };
    auto abre = [&] { return lanza(app + "/Bisagra.exe", {}, wk); };
    quita(old);
    if (!mueve(app, old)) { std::puts("no se puede quitar la anterior"); escribe(wk + "/fallo", "permiso"); quita(fresh); abre(); return 1; }
    if (!mueve(fresh + "/Bisagra", app)) { std::puts("no se puede poner la nueva"); mueve(old, app); escribe(wk + "/fallo", "permiso"); quita(fresh); abre(); return 1; }
    HANDLE h = abre();
    for (int i = 0, muerta = 0; h && i < std::atoi(a[7]) * 10 && muerta < 20; ++i) {     // (si se cierra sin dar señal, no se espera más)
        if (WaitForSingleObject(h, 0) == WAIT_OBJECT_0) ++muerta;
        if (lee(wk + "/viva") == v) { std::printf("%s en marcha\n", v.c_str()); quita(old); quita(fresh); return 0; }
        Sleep(100);
    }
    std::printf("%s no arranca: vuelve la anterior\n", v.c_str());
    if (h) { TerminateProcess(h, 1); WaitForSingleObject(h, 5000); }
    if (mueve(app, fresh + "/mala")) mueve(old, app);
    quita(fresh);
    escribe(wk + "/fallo", v);
    abre();
    return 1;
}
void act_alive() {
    static bool done;
    if (done) return;
    done = true;
    instalado_refresca(act_version());
    if (GetFileAttributesW(W(work()).c_str()) != INVALID_FILE_ATTRIBUTES) escribe(work() + "/viva", act_version());
}
void act_start() {
    const std::string f = work() + "/fallo", bad = limpia(lee(f));
    if (!bad.empty()) {
        DeleteFileW(W(f).c_str());
        const bool perm = bad == "permiso";
        if (!perm) store("fallida", bad);
        aviso("No se ha podido actualizar", perm ? "Windows no ha dejado cambiar la aplicación. Sigues con la versión de antes y la partida está intacta. Puedes instalar la nueva con el instalador."
                                                 : "La versión " + bad + " no ha llegado a arrancar, así que ha vuelto la de antes. La partida está intacta.");
    }
    despues(30000, [] { DeleteFileW(W(work() + "/cambia.exe").c_str()); });
    set(ActNada, "");
    if (act_auto() || at("x").empty()) act_check(false);
}
void act_poll() {                                           // el aviso, con el juego ya en marcha y sin otra ventana delante
    if (!g_ask || g_st != ActHay || nds_vblanks() < 120 || ui_window_open() || !ui_active()) return;
    g_ask = false;
    const std::string n = g_notes.size() > 600 ? U(W(g_notes).substr(0, 600)) : g_notes;
    if (ui_confirm(("Hay una versión nueva: " + g_new).c_str(), (n + (n.empty() ? "" : "\n\n") + "Tienes la " + act_version() + ". También puedes instalarla más tarde en Ajustes > Actualizaciones.").c_str(), "Actualizar")) { ui_open_updates(); act_install(); }
}
