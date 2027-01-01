// Las actualizaciones en Android, como actualizar.mm (y en el iPad, que solo avisa: ahí la app la instala un ordenador): android.json, su firma (android.json.sig) y el .apk, junto al enlace.
// Solo vale lo firmado con la clave de quien hace la app; además, Android exige que el .apk lleve la misma firma que el
// instalado. Lo instala el sistema, que pregunta antes, y si algo falla deja la versión que había.
#include "sistema.h"
#ifdef __ANDROID__
#define CUAL "android"
#define NOMBRE "Android"
#else
#define CUAL "ipad"
#define NOMBRE "iPad"
#endif
#include "../actualizar.h"
#include "../ajustes.h"
#include "nds.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstring>
#include <thread>
bool cart_busy();

static ActEstado g_st = ActNada;
static std::string g_text, g_new, g_notes, g_apk, g_sum;
static long long g_bytes;
static bool g_ask;                                          // hay que avisar de la versión nueva
static std::string conf() { return g_dir + "/actualizaciones.json"; }
static Json objeto() { Json j; j.tipo = Json::Objeto; return j; }
static Json load() { Json j; if (!Json::parse(lee(conf()), j) || j.tipo != Json::Objeto) j = objeto(); return j; }
static void store(const char* k, const Json& v) { Json j = load(); j.o[k] = v; escribe(conf(), j.dump()); }
static std::string info(const char* k) {
    static Json j;
    if (j.tipo == Json::Nada) { size_t n = 0; void* p = SDL_LoadFile("datos.json", &n); if (p) Json::parse(std::string((const char*)p, n), j); SDL_free(p); }
    return j[k].texto(4000);
}
static void set(ActEstado s, const std::string& t) { g_st = s; g_text = t; ui_refresh(); }
static bool act_auto() { const Json j = load(); return j["auto"].tipo != Json::Bool || j["auto"].n; }
static std::string act_link() { const std::string v = load()["enlace"].texto(4000); return v.empty() ? info("enlace") : v; }
static std::string limpia(std::string s) {
    while (!s.empty() && std::strchr(" \t\r\n", s.back())) s.pop_back();
    while (!s.empty() && std::strchr(" \t\r\n", s[0])) s.erase(0, 1);
    return s;
}
static std::string clean(const std::string& x) {            // https; o este mismo equipo, para las pruebas
    const std::string s = limpia(x);
    const bool https = !s.rfind("https://", 0), here = !s.rfind("http://127.0.0.1:", 0);
    return s.size() < 2000 && s.find_first_of(" \"<>\\") == std::string::npos && ((https && s.size() > 8 && s[8] != '/') || here) ? s : "";
}
static std::string at(const std::string& name) {            // junto al enlace (se conserva lo que lleve detrás de «?»)
    std::string u = clean(act_link()), q;
    if (u.empty()) return "";
    if (const size_t i = u.find_first_of("?#"); i != std::string::npos) { q = u[i] == '?' ? u.substr(i) : ""; u.resize(i); }
    for (const char* f : {"version.json", "windows.json", "android.json", "ipad.json"}) if (u.size() > strlen(f) && u.compare(u.size() - strlen(f), strlen(f), f) == 0) u.resize(u.size() - strlen(f));
    if (u.back() != '/') u += '/';
    return u + name + q;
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
        done(r.cuerpo, r.estado <= 0 ? "No hay conexión con el sitio de las actualizaciones." : r.estado == 404 ? "Todavía no hay ninguna versión para " NOMBRE " en ese enlace."
             : !r.ok() ? "El enlace de actualizaciones no responde bien (" + std::to_string(r.estado) + ")." : "");
    });
}
static void act_check(bool asked) {
    if (g_st == ActMirando || g_st == ActBajando || g_st == ActPoniendo) return;
    const std::string a = at(CUAL ".json"), b = at(CUAL ".json.sig");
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
            if (compare(v, info("version")) <= 0) { set(ActAlDia, "Tienes la última versión (" + info("version") + ")."); return; }
#ifdef __ANDROID__
            if (j["android"].num() > std::atoi(java_dato("nivel").c_str())) { set(ActAlDia, "La versión " + v + " necesita un Android más nuevo que el de este móvil."); return; }
#endif
            g_new = v; g_apk = z; g_sum = h; g_bytes = j["bytes"].num(); g_notes = j["novedades"].texto(20000);
            g_ask = !asked;
            set(ActHay, "Hay una versión nueva: " + v + " (" + std::to_string(std::max(1ll, (g_bytes + 500000) / 1000000)) + " MB).");
        });
    });
}
#ifdef __ANDROID__
static void instala(const std::string& apk) {               // todo comprobado: que la ponga Android
    if (ui_trade_open()) { set(ActHay, "Termina o cierra antes el intercambio, y vuelve a pulsar Actualizar."); return; }
    if (cart_busy()) { set(ActHay, "El juego está guardando. Espera un momento y vuelve a pulsar Actualizar."); return; }
    if (!ui_confirm(("¿Instalar ahora la versión " + g_new + "?").c_str(),
                    "El juego se cerrará, y tendrás que volver a abrirlo tú. Se perderá lo que no hayas guardado dentro del juego; la partida guardada, los ajustes y tu archivo del juego no se tocan.", "Instalar")) {
        set(ActHay, "La versión " + g_new + " no se ha instalado.");
        return;
    }
    partida_backup();
    ajustes_save();
    set(ActPoniendo, "Android te pedirá confirmación…");
    const std::string r = pregunta("instala", apk);         // (si va bien, la app ya no sigue)
    set(ActHay, r.empty() ? "La versión " + g_new + " no se ha instalado." : r);
}
static void act_install() {
    if (g_st != ActHay || g_apk.empty()) return;
    const std::string v = g_new, want = g_sum;
    set(ActBajando, "Descargando la versión " + v + "…");
    Peticion p;
    p.url = at(g_apk); p.archivo = java_dato("temporal") + "/nueva.apk"; p.tope = 1u << 30;
    static HttpP t;
    static int reloj;
    t = http(p, [=](Respuesta r) {
        para(reloj);
        if (!r.ok()) { set(ActHay, r.estado == -1 ? "No se ha podido guardar la descarga. ¿Queda espacio en el móvil?" : "No se ha podido descargar. Comprueba la conexión y vuelve a intentarlo."); return; }
        set(ActPoniendo, "Comprobando la descarga…");
        std::thread([=] {
            Resumen h;
            if (FILE* f = std::fopen(p.archivo.c_str(), "rb")) { std::vector<char> b(1 << 20); for (size_t n; (n = std::fread(b.data(), 1, b.size(), f)) > 0;) h.mas(b.data(), n); std::fclose(f); }
            const bool ok = hex(h.fin()) == want;
            en_principal([=] { if (!ok) { set(ActHay, "La descarga ha llegado dañada. Vuelve a intentarlo."); borra(p.archivo); return; } instala(p.archivo); });
        }).detach();
    });
    reloj = cada(300, [=] { if (g_st == ActBajando && t->recibido > 0) set(ActBajando, "Descargando la versión " + v + ": " + std::to_string(std::min(100ll, t->recibido * 100 / std::max(1ll, g_bytes))) + " %"); });
}
#else
static void act_install() { if (g_st == ActHay && !g_apk.empty()) java("abre_url", at(g_apk)); }
#endif
bool ordenes_actualizar(const std::string& q, const std::string& d) {
    if (q == "act_busca") act_check(true);
    else if (q == "act_instala") act_install();
    else if (q == "act_auto") { store("auto", d == "1"); ui_refresh(); }
    else if (q == "act_enlace") {
        const std::string u = clean(d);
        if (!limpia(d).empty() && u.empty()) { aviso("Ese enlace no vale", "Tiene que empezar por https://"); return true; }
        store("enlace", u); g_apk.clear(); g_st = ActNada; act_check(true);
    } else return false;
    return true;
}
Json act_json() {
    Json j = objeto();
    j.o["version"] = info("version"); j.o["estado"] = (int)g_st; j.o["texto"] = g_text; j.o["enlace"] = act_link(); j.o["auto"] = act_auto();
    j.o["notas"] = g_st == ActHay || g_st == ActBajando ? g_notes : std::string();
    return j;
}
void act_alive() {}
void act_start() { set(ActNada, ""); borra(java_dato("temporal") + "/nueva.apk"); if (act_auto()) act_check(false); }
void act_poll() {                                           // el aviso, con el juego ya en marcha y sin otra cosa delante
    if (!g_ask || g_st != ActHay || nds_vblanks() < 120 || ui_window_open() || !ui_active()) return;
    g_ask = false;
    const std::string n = g_notes.size() > 600 ? u8(u16(g_notes).substr(0, 600)) + "…" : g_notes;
    if (ui_confirm(("Hay una versión nueva: " + g_new).c_str(), (n + (n.empty() ? "" : "\n\n") + "Tienes la " + info("version") + ". También puedes instalarla más tarde en el menú.").c_str(), "Actualizar")) { ui_open_updates(); act_install(); }
}
