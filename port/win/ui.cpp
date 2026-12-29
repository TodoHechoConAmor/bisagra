// Los menús, la ventana de Ajustes y lo demás de la interfaz en Windows, como ui_mac.mm. SDL reparte los mensajes de todas
// las ventanas; los que son para las nuestras (tabulador, órdenes con Control) se atienden antes, en gancho().
#include "win.h"
#include "instalado.h"
#include "../actualizar.h"
#include "../ajustes.h"
#include <SDL3/SDL.h>
#include <shlobj.h>
namespace fs = std::filesystem;
bool cart_busy();
int tecla_sdl(int c);                                       // teclas.cpp
static SDL_Window* g_win;
static HWND g_juego;
static HMENU g_menu, g_copias;
static std::vector<std::string> g_cop;                      // las del menú, en su orden
static const char* const kLayout[NLAY] = {"Una sobre otra", "Una al lado de otra", "Superior grande", "Inferior grande"};
HWND ventana_juego() { return g_juego; }

static std::string key_name(int sc) {
    switch (sc) {
    case 0: return "—";
    case SDL_SCANCODE_RETURN: return "Intro";
    case SDL_SCANCODE_BACKSPACE: return "Retroceso";
    case SDL_SCANCODE_DELETE: return "Suprimir";
    case SDL_SCANCODE_TAB: return "Tabulador";
    case SDL_SCANCODE_SPACE: return "Espacio";
    case SDL_SCANCODE_UP: return "↑";
    case SDL_SCANCODE_DOWN: return "↓";
    case SDL_SCANCODE_LEFT: return "←";
    case SDL_SCANCODE_RIGHT: return "→";
    case SDL_SCANCODE_LSHIFT: return "Mayús izq.";
    case SDL_SCANCODE_RSHIFT: return "Mayús der.";
    case SDL_SCANCODE_LCTRL: return "Control izq.";
    case SDL_SCANCODE_RCTRL: return "Control der.";
    case SDL_SCANCODE_LALT: return "Alt";
    case SDL_SCANCODE_RALT: return "Alt Gr";
    case SDL_SCANCODE_CAPSLOCK: return "Bloq Mayús";
    }
    const char* n = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)sc, SDL_KMOD_NONE, false));
    if (!n || !*n) n = SDL_GetScancodeName((SDL_Scancode)sc);
    return n && *n ? n : "Tecla " + std::to_string(sc);
}
static std::string pad_name(int c) {
    if (c < 0) return "—";
    if (c >= 100) {
        static const char* const ax[] = {"Stick izq.", "Stick izq.", "Stick der.", "Stick der.", "Gatillo izq.", "Gatillo der."};
        const int a = (c - 100) / 2;
        if (a > 5) return "Eje " + std::to_string(a + 1);
        return std::string(ax[a]) + (a > 3 ? "" : a & 1 ? (c & 1 ? " ↑" : " ↓") : c & 1 ? " ←" : " →");
    }
    static const char* const b[] = {"Botón abajo", "Botón derecho", "Botón izquierdo", "Botón arriba", "Select / Atrás", "Guía", "Start / Menú",
        "Pulsar stick izq.", "Pulsar stick der.", "L1 / LB", "R1 / RB", "Cruceta ↑", "Cruceta ↓", "Cruceta ←", "Cruceta →"};
    return c < 15 ? b[c] : "Botón " + std::to_string(c + 1);
}
static void marca(HWND h, bool v) { SendMessageW(h, BM_SETCHECK, v ? BST_CHECKED : BST_UNCHECKED, 0); }
static bool marcada(HWND h) { return SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED; }

// ---- Ajustes ----
enum { ID_TABS = 100, ID_LAY, ID_RES, ID_FAST, ID_INT, ID_BG, ID_MUTE, ID_VOL, ID_DEF, ID_LINK, ID_CHECK, ID_GO, ID_AUTO, ID_CAP = 1000 };
static const int kRes[] = {0, 1, 2, 3, 4, 6}, kFast[] = {2, 3, 4, 8, 0};
struct Ctl : Ventana {
    HWND tabs, cap[NACT * 3], hint, padl, lay, res, fast, integer, bg, mute, vol, volText, upText, upNotes, upLink, upCheck, upGo, upAuto;
    std::vector<HWND> pag[5];
    int waiting = -1, cual = 0;                             // la casilla que espera tecla o botón; -1 ninguna
    HWND mete(int p, HWND c) { pag[p].push_back(c); return c; }
    HWND combo(int p, const char* t, const std::vector<std::string>& v, int y, int id) {
        mete(p, pon(L"STATIC", t, SS_RIGHT, 24, y + 4, 110, 20));
        HWND c = mete(p, pon(L"COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 144, y, 200, 240, id));
        for (auto& s : v) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)W(s).c_str());
        return c;
    }
    HWND check(int p, const char* t, int x, int y, int id) { return mete(p, pon(L"BUTTON", t, BS_AUTOCHECKBOX | WS_TABSTOP, x, y, 380, 22, id)); }
    HWND gris(HWND c) { SetPropW(c, L"color", (HANDLE)(uintptr_t)(0x1000000 | GetSysColor(COLOR_GRAYTEXT))); return c; }
    void coloca() {
        for (auto& p : pag) p.clear();
        static const char* const names[] = {"Controles", "Pantalla", "Sonido", "Juego", "Actualizaciones"};
        tabs = pon(WC_TABCONTROLW, "", WS_TABSTOP | WS_CLIPSIBLINGS, 8, 8, 584, 26, ID_TABS);
        for (int i = 0; i < 5; ++i) {
            std::wstring s = W(names[i]);
            TCITEMW t{};
            t.mask = TCIF_TEXT; t.pszText = s.data();
            SendMessageW(tabs, TCM_INSERTITEMW, (WPARAM)i, (LPARAM)&t);
        }
        // Controles
        static const int order[NACT] = {6, 7, 5, 4, 0, 1, 10, 11, 9, 8, 3, 2, 12, 13, 14, 15, 16, 17};
        static const char* const head[] = {"Acción", "Tecla", "Tecla alternativa", "Mando"};
        for (int c = 0; c < 4; ++c) mete(0, pon(L"STATIC", head[c], 0, c ? 192 + (c - 1) * 132 : 24, 46, 128, 18, 0, negrita));
        int y = 66;
        for (int k = 0; k < NACT; ++k) {
            const int i = order[k];
            if (k == 12) y += 8;
            mete(0, pon(L"STATIC", kActionName[i], 0, 24, y + 3, 166, 18));
            for (int c = 0; c < 3; ++c) cap[i * 3 + c] = mete(0, pon(L"BUTTON", "", WS_TABSTOP, 192 + c * 132, y, 128, 22, ID_CAP + i * 3 + c));
            y += 24;
        }
        hint = gris(mete(0, pon(L"STATIC", "", 0, 24, y + 8, 560, 18)));
        padl = gris(mete(0, pon(L"STATIC", "", 0, 24, y + 28, 560, 18)));
        mete(0, pon(L"BUTTON", "Restaurar controles originales", WS_TABSTOP, 24, y + 52, 210, 28, ID_DEF));
        // Pantalla, Sonido, Juego
        lay = combo(1, "Pantallas:", {kLayout[0], kLayout[1], kLayout[2], kLayout[3]}, 56, ID_LAY);
        res = combo(1, "Resolución 3D:", {"Según la ventana", "Original de la DS", "2×", "3×", "4×", "6×"}, 92, ID_RES);
        integer = check(1, "Ampliar solo a múltiplos exactos (píxeles iguales)", 144, 128, ID_INT);
        mete(2, pon(L"STATIC", "Volumen:", SS_RIGHT, 24, 60, 110, 20));
        vol = mete(2, pon(TRACKBAR_CLASSW, "Volumen", TBS_NOTICKS | WS_TABSTOP, 140, 56, 260, 28, ID_VOL));
        SendMessageW(vol, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
        SendMessageW(vol, TBM_SETPAGESIZE, 0, 10);
        volText = mete(2, pon(L"STATIC", "", 0, 408, 60, 60, 20));
        mute = check(2, "Silenciar", 144, 92, ID_MUTE);
        fast = combo(3, "Avance rápido:", {"2×", "3×", "4×", "8×", "Sin límite"}, 56, ID_FAST);
        bg = check(3, "Pausar al cambiar a otro programa", 144, 92, ID_BG);
        // Actualizaciones
        mete(4, pon(L"STATIC", "Tienes la versión " + act_version() + ".", 0, 24, 52, 540, 20, 0, negrita));
        upText = mete(4, pon(L"STATIC", "", 0, 24, 76, 540, 36));
        upCheck = mete(4, pon(L"BUTTON", "Buscar ahora", WS_TABSTOP, 24, 118, 120, 28, ID_CHECK));
        upGo = mete(4, pon(L"BUTTON", "Actualizar", WS_TABSTOP, 152, 118, 120, 28, ID_GO));
        upNotes = gris(mete(4, pon(L"STATIC", "", SS_NOPREFIX, 24, 158, 540, 180)));
        mete(4, pon(L"STATIC", "Enlace de actualizaciones:", 0, 24, 350, 540, 18));
        upLink = mete(4, pon(L"EDIT", act_link(), ES_AUTOHSCROLL | WS_TABSTOP, 24, 370, 540, 24, ID_LINK));
        upAuto = check(4, "Buscar al abrir el juego", 24, 404, ID_AUTO);
        marca(upAuto, act_auto());
        SendMessageW(tabs, TCM_SETCURSEL, (WPARAM)cual, 0);
        ve(cual);
        refresca();
        refrescaUp();
    }
    void ve(int p) {
        cual = p;
        waiting = -1;
        for (int i = 0; i < 5; ++i) for (HWND c : pag[i]) ShowWindow(c, i == p ? SW_SHOW : SW_HIDE);
        static const int alto[] = {592, 170, 130, 130, 442};
        medida(600, alto[p]);
    }
    void refresca() {
        for (int k = 0; k < NACT * 3; ++k) {
            const int i = k / 3, c = k % 3;
            texto(cap[k], waiting == k ? (c == 2 ? "Pulsa un botón…" : "Pulsa una tecla…") : c == 2 ? pad_name(g_aj.pad[i]) : key_name(g_aj.key[i][c]));
        }
        texto(hint, waiting >= 0 ? "Esc cancela. Otro clic en la casilla la deja vacía." : "Haz clic en una casilla para cambiarla. Si ya se usaba en otra acción, se quita de allí.");
        int n = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&n);
        const char* pn = n > 0 ? SDL_GetGamepadNameForID(ids[0]) : nullptr;
        texto(padl, n > 0 ? std::string("Mando: ") + (pn ? pn : "conectado") + ". El stick izquierdo siempre mueve." : "Mando: ninguno conectado (USB o Bluetooth).");
        SDL_free(ids);
        SendMessageW(lay, CB_SETCURSEL, (WPARAM)g_aj.layout, 0);
        for (int i = 0; i < 6; ++i) if (kRes[i] == g_aj.scale3d) SendMessageW(res, CB_SETCURSEL, (WPARAM)i, 0);
        for (int i = 0; i < 5; ++i) if (kFast[i] == g_aj.fast) SendMessageW(fast, CB_SETCURSEL, (WPARAM)i, 0);
        marca(integer, g_aj.integer); marca(bg, g_aj.pause_bg); marca(mute, g_aj.mute);
        SendMessageW(vol, TBM_SETPOS, TRUE, g_aj.volume);
        texto(volText, std::to_string(g_aj.volume) + " %");
    }
    void refrescaUp() {
        const ActEstado s = act_state();
        const bool busy = s == ActMirando || s == ActBajando || s == ActPoniendo;
        texto(upText, act_text());
        texto(upNotes, act_notes().size() > 900 ? U(W(act_notes()).substr(0, 900)) : act_notes());
        EnableWindow(upGo, s == ActHay); EnableWindow(upCheck, !busy); EnableWindow(upLink, !busy);
    }
    void cambia() {
        const int was = g_aj.layout;
        g_aj.layout = (int)SendMessageW(lay, CB_GETCURSEL, 0, 0);
        if (const int i = (int)SendMessageW(res, CB_GETCURSEL, 0, 0); i >= 0) g_aj.scale3d = kRes[i];
        if (const int i = (int)SendMessageW(fast, CB_GETCURSEL, 0, 0); i >= 0) g_aj.fast = kFast[i];
        g_aj.integer = marcada(integer); g_aj.pause_bg = marcada(bg); g_aj.mute = marcada(mute);
        g_aj.volume = (int)SendMessageW(vol, TBM_GETPOS, 0, 0);
        if (was != g_aj.layout) display_layout_changed();
        ajustes_save();
        refresca();
    }
    void busca() {
        const std::string l = texto(upLink);
        if (l == act_link()) { act_check(true); return; }
        if (!act_set_link(l)) { texto(upText, "Ese enlace no es válido: tiene que empezar por https://"); return; }
        texto(upLink, act_link());
    }
    void orden(int id, int que) override {
        if (id >= ID_CAP && id < ID_CAP + NACT * 3 && que == BN_CLICKED) {
            const int k = id - ID_CAP;
            if (waiting == k) {                             // otro clic: vacía
                if (k % 3 == 2) ajustes_bind_pad(k / 3, -1); else ajustes_bind_key(k / 3, k % 3, 0);
                waiting = -1;
            } else waiting = k;
            refresca();
        } else if (id == ID_LAY || id == ID_RES || id == ID_FAST) { if (que == CBN_SELCHANGE) cambia(); }
        else if (id == ID_INT || id == ID_BG || id == ID_MUTE) cambia();
        else if (id == ID_DEF) { ajustes_default_keys(); ajustes_save(); waiting = -1; refresca(); }
        else if (id == ID_CHECK || (id == IDOK && cual == 4)) busca();
        else if (id == ID_GO) act_install();
        else if (id == ID_AUTO) act_set_auto(marcada(upAuto));
    }
    LRESULT otro(UINT m, WPARAM w, LPARAM l, bool&) override {
        if (m == WM_HSCROLL && (HWND)l == vol) cambia();
        if (m == WM_NOTIFY && ((NMHDR*)l)->idFrom == ID_TABS && ((NMHDR*)l)->code == TCN_SELCHANGE) { ve((int)SendMessageW(tabs, TCM_GETCURSEL, 0, 0)); refresca(); }
        return 0;
    }
    void cerrada() override { waiting = -1; ajustes_save(); ui_focus_game(); }
    void escala() override { while (HWND c = GetWindow(h, GW_CHILD)) { RemovePropW(c, L"color"); DestroyWindow(c); } coloca(); }
    bool tecla(MSG* m) {                                    // la que se está esperando
        if (waiting < 0 || !visible() || !(m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN) || !(m->hwnd == h || IsChild(h, m->hwnd))) return false;
        if (m->wParam == VK_ESCAPE) { waiting = -1; refresca(); return true; }
        if (waiting % 3 == 2) return true;                  // espera un botón del mando
        int c = HIWORD(m->lParam) & 0x7F;
        if (!c) c = MapVirtualKeyW((UINT)m->wParam, MAPVK_VK_TO_VSC) & 0x7F;
        const bool ext = HIWORD(m->lParam) & KF_EXTENDED;
        const int sc = !ext && c == 0x45 ? SDL_SCANCODE_PAUSE : tecla_sdl(c | (ext ? 0x80 : 0));     // (como SDL)
        if (sc) { ajustes_bind_key(waiting / 3, waiting % 3, sc); waiting = -1; refresca(); }
        return true;
    }
};
static Ctl g_ctl;

// ---- las órdenes de los menús ----
enum { M_ABOUT = 2000, M_SET, M_UPD, M_QUIT, M_PAUSE, M_FAST, M_MUTE, M_SHOT, M_SHOTS, M_RESTART, M_TRADE, M_IMPORT, M_EXPORT, M_FOLDER, M_LAY, M_ZOOM = M_LAY + NLAY, M_FULL = M_ZOOM + 4, M_COPIA = 3000 };
static bool full() { return SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN; }
static void ajustes(int pagina) {
    if (full()) display_toggle_full();
    if (!g_ctl.h) { if (!g_ctl.crea(L"Ajustes", 600, 592)) return; g_ctl.coloca(); }
    if (pagina >= 0) { SendMessageW(g_ctl.tabs, TCM_SETCURSEL, (WPARAM)pagina, 0); g_ctl.ve(pagina); }
    g_ctl.refresca();
    g_ctl.muestra();
}
static bool idle() {
    if (!cart_busy()) return true;
    aviso("El juego está guardando", "Espera a que termine y vuelve a intentarlo.");
    return false;
}
static void toma(const std::string& file) {
    if (!idle() || !ui_confirm("¿Sustituir la partida actual?", "El juego se reiniciará con la partida elegida. La actual queda en las copias de seguridad.", "Sustituir")) return;
    std::string why;
    if (partida_import(file, why)) ui_restart();
    else aviso("No se ha podido usar esa partida", why);
}
static void manda(int id) {
    // con un intercambio abierto, la partida no se toca por otro lado
    if (ui_trade_open() && (id == M_RESTART || id == M_IMPORT || id == M_UPD || id >= M_COPIA)) return;
    switch (id) {
    case M_ABOUT:
        aviso("Bisagra " + act_version(), "Programa libre (GPL-3.0). No incluye ningún juego.\nNo tiene relación con Nintendo ni con The Pokémon Company, ni su aprobación.\n\nUsa nds-nx y melonDS (GPL-3.0), ndskit (MIT), libslirp (BSD), SDL (zlib) y Zig (MIT).");
        break;
    case M_SET: ajustes(-1); break;
    case M_UPD: ajustes(4); act_check(true); break;
    case M_QUIT: { SDL_Event e{}; e.type = SDL_EVENT_QUIT; SDL_PushEvent(&e); break; }
    case M_PAUSE: g_app.paused = !g_app.paused; break;
    case M_FAST: g_app.fastlock = !g_app.fastlock; break;
    case M_MUTE: g_aj.mute = !g_aj.mute; ajustes_save(); ui_refresh(); break;
    case M_SHOT: g_app.shot = true; break;
    case M_SHOTS: { std::error_code e; fs::create_directories(fs::path(W(ui_shots_dir())), e); abre_carpeta(ui_shots_dir()); break; }
    case M_RESTART: if (idle() && ui_confirm("¿Reiniciar el juego?", "Se perderá lo que no hayas guardado en el juego.", "Reiniciar")) ui_restart(); break;
    case M_TRADE: if (full()) display_toggle_full(); ui_open_trade(); break;
    case M_IMPORT: {
        const std::string f = elige_archivo("Elige una partida (.sav) de Bisagra", L"sav", L"Partidas (*.sav)\0*.sav\0");
        if (!f.empty()) toma(f);
        break;
    }
    case M_EXPORT: {
        if (!idle()) break;
        const std::string d = lee(g_dir + "/partida.sav");
        if (d.empty()) { aviso("Aún no hay partida", "Guarda primero desde el menú del juego."); break; }
        const std::string f = guarda_archivo("Exportar partida", L"sav", L"Partidas (*.sav)\0*.sav\0", "Bisagra.sav");
        if (!f.empty() && !escribe(f, d)) aviso("No se ha podido exportar", "Prueba en otra carpeta.");
        break;
    }
    case M_FOLDER: abre_carpeta(g_dir); break;
    case M_FULL: display_toggle_full(); break;
    default:
        if (id >= M_LAY && id < M_LAY + NLAY) { g_aj.layout = id - M_LAY; display_layout_changed(); ajustes_save(); ui_refresh(); }
        else if (id > M_ZOOM && id <= M_ZOOM + 3) display_zoom(id - M_ZOOM);
        else if (id >= M_COPIA && id < M_COPIA + (int)g_cop.size()) toma(std::string(g_cop[(size_t)(id - M_COPIA)]));
    }
}
static void menus() {
    g_menu = CreateMenu();
    auto sub = [](const char* t) { HMENU m = CreatePopupMenu(); AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)m, W(t).c_str()); return m; };
    auto add = [](HMENU m, const std::string& t, int id) { AppendMenuW(m, MF_STRING, (UINT_PTR)id, W(t).c_str()); };
    auto sep = [](HMENU m) { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
    HMENU m = sub("&Juego");
    add(m, "&Pausa\tCtrl+P", M_PAUSE); add(m, "&Avance rápido\tCtrl+R", M_FAST); add(m, "&Silenciar", M_MUTE); sep(m);
    add(m, "&Capturar pantalla\tCtrl+S", M_SHOT); add(m, "&Ver capturas", M_SHOTS); sep(m);
    add(m, "&Reiniciar juego…", M_RESTART); sep(m); add(m, "A&justes…\tCtrl+,", M_SET); sep(m); add(m, "Sa&lir\tAlt+F4", M_QUIT);
    m = sub("&Partida");
    add(m, "Inter&cambiar Pokémon…\tCtrl+I", M_TRADE); sep(m); add(m, "&Importar partida…\tCtrl+O", M_IMPORT); add(m, "&Exportar partida…\tCtrl+E", M_EXPORT);
    g_copias = CreatePopupMenu();
    AppendMenuW(m, MF_POPUP, (UINT_PTR)g_copias, L"&Restaurar copia de seguridad");
    AppendMenuW(g_copias, MF_STRING | MF_GRAYED, 0, L"Todavía no hay copias");
    sep(m); add(m, "&Abrir la carpeta de la partida", M_FOLDER);
    m = sub("&Ver");
    for (int i = 0; i < NLAY; ++i) add(m, kLayout[i], M_LAY + i);
    sep(m);
    for (int i = 1; i <= 3; ++i) add(m, "Tamaño " + std::to_string(i) + "×\tCtrl+" + std::to_string(i), M_ZOOM + i);
    sep(m); add(m, "&Pantalla completa\tCtrl+F", M_FULL);
    m = sub("A&yuda");
    add(m, "&Buscar actualizaciones…", M_UPD); sep(m); add(m, "&Acerca de Bisagra", M_ABOUT);
}
static void prepara(HMENU m) {                              // a punto de abrirse: marcas y copias
    if (m == g_copias) {
        while (DeleteMenu(m, 0, MF_BYPOSITION)) {}
        g_cop = partida_backups();
        for (size_t i = 0; i < g_cop.size(); ++i) AppendMenuW(m, MF_STRING, M_COPIA + i, fs::path(W(g_cop[i])).stem().c_str());
        if (g_cop.empty()) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"Todavía no hay copias");
    }
    auto ch = [](int id, bool v) { CheckMenuItem(g_menu, (UINT)id, v ? MF_CHECKED : MF_UNCHECKED); };
    ch(M_PAUSE, g_app.paused); ch(M_FAST, g_app.fastlock); ch(M_MUTE, g_aj.mute);
    for (int i = 0; i < NLAY; ++i) ch(M_LAY + i, g_aj.layout == i);
    const UINT libre = ui_trade_open() ? MF_GRAYED : MF_ENABLED;
    for (int id : {M_RESTART, M_IMPORT, M_UPD}) EnableMenuItem(g_menu, (UINT)id, libre);
    for (size_t i = 0; i < g_cop.size(); ++i) EnableMenuItem(g_copias, (UINT)(M_COPIA + i), libre);
}
static LRESULT CALLBACK juego_proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_COMMAND && !l && LOWORD(w) >= M_ABOUT) { const int id = LOWORD(w); en_principal([id] { manda(id); }); return 0; }
    if (m == WM_INITMENUPOPUP) prepara((HMENU)w);
    return DefSubclassProc(h, m, w, l);
}
static bool control_usado() {
    for (auto& k : g_aj.key) for (int s : k) if (s == SDL_SCANCODE_LCTRL || s == SDL_SCANCODE_RCTRL) return true;
    return false;
}
static bool SDLCALL gancho(void*, MSG* m) {                 // false: SDL no lo ve
    if (g_ctl.h && g_ctl.tecla(m)) return false;
    if (m->message == WM_KEYDOWN && m->hwnd == g_juego && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 && !control_usado()) {
        static const struct { int vk, id; } k[] = {{'P', M_PAUSE}, {'R', M_FAST}, {'S', M_SHOT}, {VK_OEM_COMMA, M_SET}, {'I', M_TRADE}, {'O', M_IMPORT}, {'E', M_EXPORT},
            {'1', M_ZOOM + 1}, {'2', M_ZOOM + 2}, {'3', M_ZOOM + 3}, {'F', M_FULL}};
        for (auto& x : k) if ((int)m->wParam == x.vk) {
            const int id = x.id;
            if (!(HIWORD(m->lParam) & KF_REPEAT)) en_principal([id] { manda(id); });
            return false;
        }
    }
    return !ventanas_mensaje(m);
}

static HANDLE g_unica;
bool ui_unica() {                                           // dos a la vez se pisarían la partida: la segunda enseña la primera y se va
    g_unica = CreateMutexW(nullptr, FALSE, (L"Local\\Bisagra-" + W(hex(sha256(casa())).substr(0, 16))).c_str());
    const DWORD r = WaitForSingleObject(g_unica, 1500);
    if (r == WAIT_OBJECT_0 || r == WAIT_ABANDONED) return true;
    HWND h = nullptr;
    while ((h = FindWindowExW(nullptr, h, nullptr, nullptr))) {
        wchar_t c[40] = L"";
        GetClassNameW(h, c, 40);
        if (IsWindowVisible(h) && ((!wcscmp(c, L"SDL_app") && !texto(h).rfind("Bisagra", 0)) || !wcscmp(c, L"BisagraVentana"))) { ShowWindow(h, IsIconic(h) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(h); break; }
    }
    return false;
}
void ui_init(SDL_Window* w) {
    g_win = w;
    g_juego = (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(w), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
    int ww, wh;
    SDL_GetWindowSize(w, &ww, &wh);
    SDL_SetWindowsMessageHook(gancho, nullptr);
    menus();
    SetMenu(g_juego, g_menu);
    SetWindowSubclass(g_juego, juego_proc, 1, 0);
    SDL_SetWindowSize(w, ww, wh);                           // (lo que han quitado los menús)
    g_act_changed = [] { if (g_ctl.h) g_ctl.refrescaUp(); };
    SetForegroundWindow(g_juego);
}
void ui_fullscreen(bool on) { SetMenu(g_juego, on ? nullptr : g_menu); }
void ui_open_settings() { ajustes(-1); }
void ui_open_updates() { ajustes(4); }
bool ui_settings_open() { return g_ctl.visible() && !IsIconic(g_ctl.h); }
bool ui_active() { DWORD p = 0; GetWindowThreadProcessId(GetForegroundWindow(), &p); return p == GetCurrentProcessId(); }
bool ui_window_open() { return ui_settings_open() || ui_trade_open(); }
void ui_focus_game() { en_principal([] { SetForegroundWindow(g_juego); SetFocus(g_juego); }); }
bool ui_capturing_pad() { return ui_settings_open() && g_ctl.waiting >= 0 && g_ctl.waiting % 3 == 2; }
void ui_pad_event(int code) {
    if (!ui_capturing_pad()) return;
    ajustes_bind_pad(g_ctl.waiting / 3, code);
    g_ctl.waiting = -1;
    g_ctl.refresca();
}
void ui_refresh() { if (g_ctl.h) g_ctl.refresca(); }
bool ui_command_key() { return (SDL_GetModState() & SDL_KMOD_CTRL) && !(SDL_GetModState() & SDL_KMOD_ALT) && !control_usado(); }
std::string ui_shots_dir() {
    static std::string s;
    if (s.empty()) {
        PWSTR p = nullptr;
        if (SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &p) == S_OK) s = U(p) + "/Bisagra";
        CoTaskMemFree(p);
        if (s.empty() || _wgetenv(L"BISAGRA_CASA")) s = g_dir + "/capturas";
    }
    return s;
}
bool ui_confirm(const char* t, const char* x, const char* yes) { return aviso(t, x, {yes, "Cancelar"}) == 0; }
static bool g_restarting;
bool ui_restarting() { return g_restarting; }
void ui_restart() {
    g_restarting = true;                                    // el juego no avanza más: no toca la partida
    ajustes_save();
    ReleaseMutex(g_unica);
    if (lanza(app_dir() + "/Bisagra.exe", {}, g_dir)) TerminateProcess(GetCurrentProcess(), 0);     // (la partida ya está en el disco)
    WaitForSingleObject(g_unica, 0);
    g_restarting = false;
    aviso("No se ha podido reiniciar", "Cierra Bisagra y vuelve a abrirla.");
}
