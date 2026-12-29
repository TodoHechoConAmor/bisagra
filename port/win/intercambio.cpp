// La ventana «Intercambiar Pokémon» en Windows, como intercambio.mm.
#include "win.h"
#include "../trato_cpp.h"
#include "../ajustes.h"
#include <algorithm>
#include <commctrl.h>
const std::vector<uint8_t>& cart_rom();
bool cart_busy();

static HICON icono(const PkInfo& i, int k) {                // 32 x 32, cada punto k veces
    const std::vector<uint8_t> px = pk_icon(i.species, i.form, i.egg);
    const int n = 32 * k;
    BITMAPV5HEADER b{};
    b.bV5Size = sizeof b; b.bV5Width = n; b.bV5Height = -n; b.bV5Planes = 1; b.bV5BitCount = 32; b.bV5Compression = BI_BITFIELDS;
    b.bV5RedMask = 0xFF0000; b.bV5GreenMask = 0xFF00; b.bV5BlueMask = 0xFF; b.bV5AlphaMask = 0xFF000000;
    uint32_t* o = nullptr;
    HDC dc = GetDC(nullptr);
    HBITMAP c = CreateDIBSection(dc, (BITMAPINFO*)&b, DIB_RGB_COLORS, (void**)&o, nullptr, 0);
    ReleaseDC(nullptr, dc);
    std::vector<uint8_t> mask((size_t)((n + 15) / 16 * 2 * n));
    if (o && px.size() >= 32 * 32 * 4)
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
            const uint8_t* q = &px[(size_t)(y / k * 32 + x / k) * 4];
            o[y * n + x] = (uint32_t)q[3] << 24 | (uint32_t)q[0] << 16 | (uint32_t)q[1] << 8 | q[2];
            if (!q[3]) mask[(size_t)(y * ((n + 15) / 16 * 2) + x / 8)] |= (uint8_t)(0x80 >> (x & 7));
        }
    HBITMAP m = CreateBitmap(n, n, 1, 1, mask.data());
    ICONINFO f{TRUE, 0, 0, m, c};
    HICON h = CreateIconIndirect(&f);
    DeleteObject(m); DeleteObject(c);
    return h;
}
static std::string who(const PkInfo& i) { return i.egg ? "un huevo" : i.nicked ? i.nick + " (" + i.name + ")" : i.name; }

enum { I_CREATE = 200, I_FIELD, I_COPY, I_BOXES, I_BOX, I_OFFER, I_ACCEPT, I_LATER };
struct Inter : Ventana {
    struct Card { HWND pic = nullptr, name = nullptr, text = nullptr; HICON ic = nullptr; Pk was{}; bool has = false; };
    std::shared_ptr<Trato> trato;
    Save save;
    bool saveOk = false, done = false;
    std::string why, nota, lastPair;
    std::vector<HWND> entry, room;
    HWND field, create, join, code, copy, boxes, box, offer, status, accept, later, note;
    Card give, get;
    HIMAGELIST il = nullptr;
    std::vector<int> slots;                                 // el hueco de cada uno de los que se ven
    int sel = -1, primera = 0;                              // hueco elegido
    bool llenando = false;
    ULONGLONG changedAt = 0;                                // para no dejar aceptar justo tras un cambio de la otra oferta
    int reloj = 0;
    int k() const { return std::max(1, (int)(esc + 0.5f)); }
    HWND e(HWND c) { entry.push_back(c); return c; }
    HWND r(HWND c) { room.push_back(c); return c; }
    HWND gris(HWND c) { SetPropW(c, L"color", (HANDLE)(uintptr_t)(0x1000000 | GetSysColor(COLOR_GRAYTEXT))); return c; }
    void ficha(Card& c, const char* t, int x) {
        gris(r(pon(L"STATIC", t, 0, x, 62, 190, 18, 0, negrita)));
        c.pic = r(pon(L"STATIC", "", SS_ICON | SS_REALSIZEIMAGE, x, 84, 64, 64));
        c.name = r(pon(L"STATIC", "", SS_NOPREFIX, x, 154, 190, 20, 0, negrita));
        c.text = gris(r(pon(L"STATIC", "", SS_NOPREFIX, x, 178, 190, 200)));
        c.has = false;
    }
    void coloca() {
        entry.clear(); room.clear();
        e(pon(L"STATIC", "Empieza tú", 0, 20, 18, 460, 24, 0, grande));
        e(pon(L"STATIC", "Crea un código y pásaselo a la otra persona.", 0, 20, 46, 460, 18));
        create = e(pon(L"BUTTON", "Crear un código", WS_TABSTOP, 20, 70, 140, 28, I_CREATE));
        e(pon(L"STATIC", "", SS_ETCHEDHORZ, 20, 112, 460, 2));
        e(pon(L"STATIC", "O únete a alguien", 0, 20, 124, 460, 24, 0, grande));
        e(pon(L"STATIC", "Escribe el código que te haya pasado.", 0, 20, 152, 460, 18));
        field = e(pon(L"EDIT", "", WS_TABSTOP | ES_UPPERCASE | ES_AUTOHSCROLL, 20, 176, 150, 30, I_FIELD, codigo));
        SendMessageW(field, EM_SETCUEBANNER, TRUE, (LPARAM)L"XXXXX-XXXXX");
        join = e(pon(L"BUTTON", "Unirse", WS_TABSTOP | BS_DEFPUSHBUTTON, 180, 176, 100, 30, IDOK));
        gris(e(pon(L"STATIC", "Usa la partida guardada en disco: guarda antes en el juego, porque al terminar se reinicia y se pierde lo que no hayas guardado. Los Pokémon tienen que estar en las cajas del PC. Todos necesitáis la misma versión del juego.", 0, 20, 220, 460, 54)));

        r(pon(L"STATIC", "Código:", 0, 20, 23, 54, 18));
        code = r(pon(L"EDIT", "", ES_READONLY, 76, 16, 150, 30, 0, codigo));
        copy = r(pon(L"BUTTON", "Copiar", WS_TABSTOP, 236, 17, 80, 28, I_COPY));
        boxes = r(pon(L"COMBOBOX", "Caja", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 20, 60, 330, 300, I_BOXES));
        box = r(pon(WC_LISTVIEWW, "Caja", LVS_ICON | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_AUTOARRANGE | WS_BORDER | WS_TABSTOP, 20, 90, 330, 260, I_BOX));
        SendMessageW(box, LVM_SETEXTENDEDLISTVIEWSTYLE, LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP, LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP);
        il = ImageList_Create(32 * k(), 32 * k(), ILC_COLOR32 | ILC_MASK, 30, 0);
        SendMessageW(box, LVM_SETIMAGELIST, LVSIL_NORMAL, (LPARAM)il);     // (la vieja se borra con su lista)
        SendMessageW(box, LVM_SETICONSPACING, 0, MAKELPARAM(px(76), px(62)));
        offer = r(pon(L"BUTTON", "Ofrecer este Pokémon", WS_TABSTOP, 20, 360, 180, 28, I_OFFER));
        ficha(give, "TÚ DAS", 370); ficha(get, "RECIBES", 574);
        status = r(pon(L"STATIC", "", SS_NOPREFIX, 20, 402, 744, 36));
        accept = r(pon(L"BUTTON", "Aceptar el intercambio", WS_TABSTOP, 20, 442, 180, 30, I_ACCEPT));
        later = r(pon(L"BUTTON", "Olvidar este intercambio…", WS_TABSTOP, 210, 442, 200, 30, I_LATER));
        note = pon(L"STATIC", "", SS_NOPREFIX, 20, 280, 460, 36);
        SetPropW(note, L"color", (HANDLE)(uintptr_t)(0x1000000 | RGB(196, 43, 28)));
        if (saveOk) {
            for (int b = 0; b < NBOX; ++b) SendMessageW(boxes, CB_ADDSTRING, 0, (LPARAM)W(save.box_name(b) + " (" + std::to_string(cuenta(b)) + ")").c_str());
            SendMessageW(boxes, CB_SETCURSEL, (WPARAM)primera, 0);
            llena(primera);
        }
    }
    int cuenta(int b) { int n = 0; PkInfo p; for (int i = 0; i < BOXSIZE; ++i) n += pk_info(save.get(b, i), p); return n; }
    void llena(int b) {
        llenando = true;
        const int was = b == primera ? sel : -1;
        primera = b; sel = -1;
        SendMessageW(box, LVM_DELETEALLITEMS, 0, 0);
        ImageList_RemoveAll(il);
        slots.clear();
        for (int i = 0; i < BOXSIZE; ++i) {
            PkInfo p;
            if (!pk_info(save.get(b, i), p)) continue;
            HICON c = icono(p, k());
            std::wstring n = W(p.egg ? "Huevo" : (p.nicked ? p.nick : p.name) + " " + std::to_string(p.level));
            LVITEMW t{};
            t.mask = LVIF_TEXT | LVIF_IMAGE; t.iItem = (int)slots.size(); t.pszText = n.data(); t.iImage = ImageList_AddIcon(il, c);
            DestroyIcon(c);
            slots.push_back(i);
            SendMessageW(box, LVM_INSERTITEMW, 0, (LPARAM)&t);
            if (i == was) { LVITEMW s{}; s.stateMask = s.state = LVIS_SELECTED | LVIS_FOCUSED; SendMessageW(box, LVM_SETITEMSTATE, slots.size() - 1, (LPARAM)&s); sel = i; }
        }
        llenando = false;
    }
    void muestraFicha(Card& c, const Pk* p, const std::string& vacio) {
        PkInfo i;
        if (!p || !pk_info(*p, i)) {
            SendMessageW(c.pic, STM_SETICON, 0, 0);
            texto(c.name, ""); texto(c.text, vacio);
            c.has = false;
            return;
        }
        if (c.has && c.was == *p) return;
        c.has = true; c.was = *p;
        HICON n = icono(i, 2 * k());
        SendMessageW(c.pic, STM_SETICON, (WPARAM)n, 0);
        if (c.ic) DestroyIcon(c.ic);
        c.ic = n;
        if (i.egg) { texto(c.name, "Huevo"); texto(c.text, "No se sabe qué saldrá de él."); return; }
        texto(c.name, i.name + (i.gender == 0 ? " ♂" : i.gender == 1 ? " ♀" : "") + (i.shiny ? " ★" : ""));
        std::string t;
        if (i.nicked) t += "«" + i.nick + "»\n";
        t += "Nivel " + std::to_string(i.level) + " · " + nature_name(i.nature) + "\nHabilidad: " + ability_name(i.ability) + "\nObjeto: " + item_name(i.item) + "\nEO: " + i.ot + "\n";
        for (int m : i.moves) if (m) t += "\n· " + move_name(m);
        texto(c.text, t);
    }
    std::string game() {                                    // la versión del juego: los números de especie, objeto... han de ser los mismos
        const auto& r = cart_rom();
        Resumen h;
        h.mas(r.data(), std::min<size_t>(r.size(), 4 << 20));
        return hex(h.fin().substr(0, 8));
    }
    std::string path() { return g_dir + "/partida.sav"; }
    void abre(std::shared_ptr<Trato> pending) {
        if (visible()) { muestra(); return; }
        done = false; nota.clear(); why.clear(); sel = -1; primera = 0;
        saveOk = cajas_init(cart_rom());
        if (!saveOk) why = "Esta versión del juego no permite intercambios desde la aplicación.";
        else saveOk = save.load(path(), why);
        if (saveOk) {
            int first = -1;
            for (int b = 0; b < NBOX && first < 0; ++b) if (cuenta(b)) first = b;
            if (first < 0) { saveOk = false; why = "No tienes ningún Pokémon en las cajas. Deja en el PC el que quieras cambiar, guarda en el juego y vuelve."; }
            else primera = first;
        }
        if (!h) { if (!crea(L"Intercambiar Pokémon", 500, 330)) return; reloj = cada(1000, [this] { if (visible() && changedAt) refresca(); }); }
        else limpia();
        coloca();
        trato = nullptr;
        if (pending) toma(pending);
        refresca();
        muestra();
        if (!pending) SetFocus(field);
    }
    void limpia() { while (HWND c = GetWindow(h, GW_CHILD)) { RemovePropW(c, L"color"); DestroyWindow(c); } }
    void escala() override { limpia(); coloca(); refresca(); }
    void toma(std::shared_ptr<Trato> t) {
        trato = t;
        lastPair.clear();
        t->changed = [this] { movido(); };
        t->start();
        refresca();
    }
    void empieza(const std::string& c) { nota.clear(); toma(std::make_shared<Trato>(c, save.trainer(), game(), g_dir)); }
    void copia() {
        if (!trato || !OpenClipboard(h)) return;
        EmptyClipboard();
        const std::wstring s = W(trato->code);
        HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * 2);
        std::memcpy(GlobalLock(g), s.c_str(), (s.size() + 1) * 2);
        GlobalUnlock(g);
        SetClipboardData(CF_UNICODETEXT, g);
        CloseClipboard();
    }
    void orden(int id, int que) override {
        if (id == I_CREATE && saveOk && !trato) { empieza(Trato::newCode()); copia(); }
        else if (id == IDOK && saveOk && !trato) {
            const std::string c = Trato::cleanCode(texto(field));
            if (!c.empty()) { empieza(c); return; }
            nota = texto(field).empty() ? "" : "Ese código no es válido: son 10 letras y números.";
            refresca();
        } else if (id == I_COPY) copia();
        else if (id == I_BOXES && que == CBN_SELCHANGE) { llena((int)SendMessageW(boxes, CB_GETCURSEL, 0, 0)); refresca(); }
        else if (id == I_OFFER && trato && sel >= 0) {
            const Pk p = save.get(primera, sel);
            std::string w;
            if (!pk_tradable(p, w)) { nota = "No se puede ofrecer. " + w; refresca(); return; }
            nota.clear();
            trato->offer(p);
        } else if (id == I_ACCEPT && trato) acepta();
        else if (id == I_LATER && trato) {
            if (!ui_confirm("¿Olvidar este intercambio?", "Ya habías aceptado. Si la otra persona también aceptó, ella tendrá tu Pokémon y tú no recibirás el suyo. Es mejor esperar a tener conexión.", "Olvidarlo") || !trato) return;
            trato->drop(); trato->settled(); trato = nullptr;
            SendMessageW(h, WM_CLOSE, 0, 0);
        }
    }
    LRESULT otro(UINT m, WPARAM, LPARAM l, bool&) override {
        if (m == WM_NOTIFY && ((NMHDR*)l)->idFrom == I_BOX && ((NMHDR*)l)->code == LVN_ITEMCHANGED && !llenando) {
            const NMLISTVIEW* n = (const NMLISTVIEW*)l;
            if ((n->uNewState ^ n->uOldState) & LVIS_SELECTED) {
                const int i = (int)SendMessageW(box, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
                sel = i >= 0 && i < (int)slots.size() ? slots[(size_t)i] : -1;
                refresca();
            }
        }
        return 0;
    }
    void acepta() {
        const std::string pair = trato->pair();
        if (pair.empty()) return;
        PkInfo a, b;
        pk_info(*trato->mine(), a); pk_info(*trato->theirs(), b);
        if (!ui_confirm("¿Aceptar el intercambio?", ("Das " + who(a) + ", nivel " + std::to_string(a.level) + ", y recibes " + who(b) + ", nivel " + std::to_string(b.level) +
            ".\n\nCuando los dos aceptéis, el juego se reiniciará con el Pokémon nuevo en la caja. Una vez que aceptes, no podrás echarte atrás salvo que la otra persona cambie su oferta, se vaya o tarde más de 10 minutos.").c_str(), "Aceptar")) return;
        if (!trato || !trato->accept(pair)) nota = "La oferta ha cambiado mientras decidías. Revísala y vuelve a aceptar.";
        refresca();
    }
    void movido() {                                         // algo ha cambiado en el trato
        if (!trato) return;
        if (trato->pair() != lastPair) { lastPair = trato->pair(); changedAt = GetTickCount64(); }
        refresca();
        if (trato->fase == TratoHecho && !done) { done = true; en_principal([this] { remata(); }); }
    }
    void remata() {                                         // los dos han aceptado: a la partida
        std::string w, evolved, bad;
        Save s;
        int b = 0, i = 0;
        const Pk mine = *trato->mine(), got = pk_received(*trato->theirs(), mine, evolved);
        if (!s.load(path(), w)) bad = w;
        else if (s.find(mine, b, i)) {
            partida_backup();
            s.put(b, i, got);
            if (!s.write(path())) bad = "No se ha podido escribir la partida.";
        } else if (!s.find(got, b, i)) bad = "El Pokémon que ofreciste ya no está en la caja.";      // (si está el nuevo, ya se hizo)
        if (!bad.empty()) {
            aviso("El intercambio se ha acordado, pero no se ha podido guardar", bad + "\n\nSe volverá a intentar la próxima vez que abras la aplicación.");
            trato->drop(); trato = nullptr;
            SendMessageW(h, WM_CLOSE, 0, 0);
            return;
        }
        trato->settled(); trato->drop();
        PkInfo p;
        pk_info(got, p);
        aviso("¡Has recibido " + who(p) + "!", (evolved.empty() ? "" : "Ha evolucionado a " + evolved + " con el intercambio. ") + "Está en «" + s.box_name(b) + "», en el hueco del que has dado. El juego se reiniciará ahora.", {"Volver al juego"}, icono(p, 2 * k()));
        ui_restart();
    }
    void refresca() {
        if (!h) return;
        Trato* t = trato.get();
        const TratoFase f = t ? t->fase : TratoFin;
        for (HWND c : entry) ShowWindow(c, t ? SW_HIDE : SW_SHOW);
        for (HWND c : room) ShowWindow(c, t ? SW_SHOW : SW_HIDE);
        if (!t) {
            for (HWND c : {create, join, field}) EnableWindow(c, saveOk);
            texto(note, saveOk ? nota : why);
            SetWindowPos(note, nullptr, px(20), px(280), px(460), px(36), SWP_NOZORDER);
            medida(500, saveOk && nota.empty() ? 290 : 330);
            return;
        }
        texto(code, t->code);
        ShowWindow(copy, f == TratoBusca ? SW_SHOW : SW_HIDE);
        const bool choosing = f == TratoBusca || f == TratoJuntos;
        EnableWindow(boxes, choosing); EnableWindow(box, choosing);
        Pk k;
        const bool has = saveOk && sel >= 0;
        if (has) k = save.get(primera, sel);
        const bool same = has && t->mine() && *t->mine() == k;
        EnableWindow(offer, choosing && has && !same);
        muestraFicha(give, choosing && has ? &k : t->mine(), "Elige un Pokémon de tus cajas.");
        muestraFicha(get, t->theirs(), t->peerName.empty() ? "" : "Todavía no ha ofrecido nada.");
        if (changedAt && GetTickCount64() - changedAt >= 2000) changedAt = 0;
        EnableWindow(accept, f == TratoJuntos && !t->pair().empty() && (same || !has) && !changedAt);
        ShowWindow(later, f == TratoAceptado && t->resumed && !t->online ? SW_SHOW : SW_HIDE);
        const std::string peer = t->peerName.empty() ? "la otra persona" : t->peerName;
        texto(status, f == TratoFin ? t->error : f == TratoHecho ? "¡Hecho! Guardando…" : !t->online ? "Conectando… Si tarda, comprueba tu conexión a internet."
            : f == TratoBusca ? "Esperando a la otra persona. Pásale el código; mientras, puedes ir eligiendo."
            : f == TratoAceptado ? (t->resumed ? "Quedó un intercambio a medias" : "Has aceptado") + std::string(". Esperando a que ") + peer + " acepte (10 minutos como mucho)."
            : !t->mine() ? "Conectado con " + peer + ". Elige un Pokémon y ofrécelo." : !t->theirs() ? "Has hecho tu oferta. Esperando la de " + peer + "."
            : has && !same ? "Has elegido otro Pokémon: ofrécelo, o vuelve a marcar el de antes para aceptar." : "Revisa los dos Pokémon. Si te parece bien, acepta.");
        texto(note, nota);
        SetWindowPos(note, nullptr, px(20), px(480), px(744), px(20), SWP_NOZORDER);
        medida(784, nota.empty() ? 488 : 508);
    }
    bool cerrar() override {
        const TratoFase f = trato ? trato->fase : TratoFin;
        if (f == TratoHecho) return false;
        if (f != TratoAceptado) return true;
        aviso("Ya has aceptado el intercambio", "Hay que esperar a que la otra persona acepte, cambie su oferta o se vaya; como mucho, 10 minutos. Si sales de la aplicación, se resolverá al volver a abrirla.");
        return false;
    }
    void cerrada() override { if (trato) trato->close(); trato = nullptr; ui_focus_game(); }
};
static Inter g_inter;
void ui_open_trade() {
    if (cart_busy()) { aviso("El juego está guardando", "Espera a que termine y vuelve a intentarlo."); return; }
    g_inter.abre(Trato::pendingIn(g_dir));
}
void ui_resume_trade() { if (Trato::pendingIn(g_dir)) ui_open_trade(); }
bool ui_trade_open() { return g_inter.visible(); }
