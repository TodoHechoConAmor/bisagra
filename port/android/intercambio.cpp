// La ventana «Intercambiar Pokémon» en Android: lo que hace está aquí, como en win/intercambio.cpp; lo que se ve, en
// java/app/bisagra/Cambio.java, que pinta lo que se le manda (inter) y la caja abierta (inter_caja).
#include "sistema.h"
#include "../trato_cpp.h"
#include "../ajustes.h"
#include <SDL3/SDL.h>
#include <algorithm>
const std::vector<uint8_t>& cart_rom();
bool cart_busy();

static std::string who(const PkInfo& i) { return i.egg ? "un huevo" : i.nicked ? i.nick + " (" + i.name + ")" : i.name; }
static Json objeto() { Json j; j.tipo = Json::Objeto; return j; }
static Json lista() { Json j; j.tipo = Json::Lista; return j; }
static std::string icono(const PkInfo& i) { const auto v = pk_icon(i.species, i.form, i.egg); return v.size() == 4096 ? b64(std::string(v.begin(), v.end())) : ""; }

namespace {
struct Inter {
    std::shared_ptr<Trato> trato;
    Save save;
    bool visto = false, saveOk = false, done = false;
    std::string why, nota, lastPair, dicho;
    int caja = 0, sel = -1, reloj = 0;
    uint64_t changedAt = 0;                                 // para no dejar aceptar justo tras un cambio de la otra oferta

    int cuenta(int b) { int n = 0; PkInfo p; for (int i = 0; i < BOXSIZE; ++i) n += pk_info(save.get(b, i), p); return n; }
    std::string path() { return g_dir + "/partida.sav"; }
    std::string game() {                                    // la versión del juego: los números de especie, objeto... han de ser los mismos
        const auto& r = cart_rom();
        Resumen h;
        h.mas(r.data(), std::min<size_t>(r.size(), 4 << 20));
        return hex(h.fin().substr(0, 8));
    }
    void abre(std::shared_ptr<Trato> pending) {
        if (visto) return;
        done = false; nota.clear(); why.clear(); dicho.clear(); sel = -1; caja = 0; trato = nullptr;
        saveOk = cajas_init(cart_rom());
        if (!saveOk) why = "Esta versión del juego no permite intercambios desde la aplicación.";
        else saveOk = save.load(path(), why);
        if (saveOk) {
            int first = -1;
            for (int b = 0; b < NBOX && first < 0; ++b) if (cuenta(b)) first = b;
            if (first < 0) { saveOk = false; why = "No tienes ningún Pokémon en las cajas. Deja en el PC el que quieras cambiar, guarda en el juego y vuelve."; }
            else caja = first;
        }
        visto = true;
        reloj = cada(1000, [this] { if (changedAt) refresca(); });
        java("inter_abre");
        manda_caja();
        if (pending) toma(pending);
        refresca();
    }
    void cierra() {
        if (!visto) return;
        visto = false;
        para(reloj);
        if (trato) trato->close();
        trato = nullptr;
        java("inter_cierra");
    }
    void toma(std::shared_ptr<Trato> t) {
        trato = t;
        lastPair.clear();
        t->changed = [this] { movido(); };
        t->start();
        refresca();
    }
    void empieza(const std::string& c) { nota.clear(); toma(std::make_shared<Trato>(c, save.trainer(), game(), g_dir)); }
    void manda_caja() {
        Json j = objeto(), n = lista(), h = lista();
        if (saveOk) {
            for (int b = 0; b < NBOX; ++b) n.l.push_back(save.box_name(b) + " (" + std::to_string(cuenta(b)) + ")");
            for (int i = 0; i < BOXSIZE; ++i) {
                PkInfo p;
                if (!pk_info(save.get(caja, i), p)) continue;
                Json q = objeto();
                q.o["i"] = i; q.o["nombre"] = p.egg ? std::string("Huevo") : p.nicked ? p.nick : p.name; q.o["nivel"] = p.egg ? 0 : p.level; q.o["icono"] = icono(p);
                h.l.push_back(q);
            }
        }
        j.o["cajas"] = n; j.o["caja"] = caja; j.o["huecos"] = h;
        java("inter_caja", j.dump());
    }
    Json ficha(const Pk* p, const std::string& vacio) {
        Json j = objeto();
        PkInfo i;
        if (!p || !pk_info(*p, i)) { j.o["texto"] = vacio; return j; }
        j.o["icono"] = icono(i);
        if (i.egg) { j.o["nombre"] = "Huevo"; j.o["texto"] = "No se sabe qué saldrá de él."; return j; }
        j.o["nombre"] = i.name + (i.gender == 0 ? " ♂" : i.gender == 1 ? " ♀" : "") + (i.shiny ? " ★" : "");
        std::string t;
        if (i.nicked) t += "«" + i.nick + "»\n";
        t += "Nivel " + std::to_string(i.level) + " · " + nature_name(i.nature) + "\nHabilidad: " + ability_name(i.ability) + "\nObjeto: " + item_name(i.item) + "\nEO: " + i.ot + "\n";
        for (int m : i.moves) if (m) t += "\n· " + move_name(m);
        j.o["texto"] = t;
        return j;
    }
    void movido() {                                         // algo ha cambiado en el trato
        if (!trato) return;
        if (trato->pair() != lastPair) { lastPair = trato->pair(); changedAt = SDL_GetTicks(); }
        refresca();
        if (trato->fase == TratoHecho && !done) { done = true; en_principal([this] { remata(); }); }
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
            cierra();
            return;
        }
        trato->settled(); trato->drop();
        PkInfo p;
        pk_info(got, p);
        aviso("¡Has recibido " + who(p) + "!", (evolved.empty() ? "" : "Ha evolucionado a " + evolved + " con el intercambio. ") + "Está en «" + s.box_name(b) + "», en el hueco del que has dado. El juego se reiniciará ahora.", {"Volver al juego"}, pk_icon(p.species, p.form, p.egg));
        ui_restart();
    }
    void refresca() {
        if (!visto) return;
        Trato* t = trato.get();
        Json j = objeto();
        j.o["sala"] = t != nullptr;
        j.o["puede"] = saveOk;
        j.o["nota"] = t || saveOk ? nota : why;
        if (t) {
            const TratoFase f = t->fase;
            const bool choosing = f == TratoBusca || f == TratoJuntos, has = saveOk && sel >= 0;
            Pk k;
            if (has) k = save.get(caja, sel);
            const bool same = has && t->mine() && *t->mine() == k;
            if (changedAt && SDL_GetTicks() - changedAt >= 2000) changedAt = 0;
            const std::string peer = t->peerName.empty() ? "la otra persona" : t->peerName;
            j.o["codigo"] = t->code; j.o["copiar"] = f == TratoBusca; j.o["elige"] = choosing; j.o["sel"] = sel;
            j.o["ofrecer"] = choosing && has && !same;
            j.o["doy"] = ficha(choosing && has ? &k : t->mine(), "Elige un Pokémon de tus cajas.");
            j.o["recibo"] = ficha(t->theirs(), t->peerName.empty() ? "" : "Todavía no ha ofrecido nada.");
            j.o["aceptar"] = f == TratoJuntos && !t->pair().empty() && (same || !has) && !changedAt;
            j.o["olvidar"] = f == TratoAceptado && t->resumed && !t->online;
            j.o["estado"] = f == TratoFin ? t->error : f == TratoHecho ? "¡Hecho! Guardando…" : !t->online ? "Conectando… Si tarda, comprueba tu conexión a internet."
                : f == TratoBusca ? "Esperando a la otra persona. Pásale el código; mientras, puedes ir eligiendo."
                : f == TratoAceptado ? (t->resumed ? "Quedó un intercambio a medias" : "Has aceptado") + std::string(". Esperando a que ") + peer + " acepte (10 minutos como mucho)."
                : !t->mine() ? "Conectado con " + peer + ". Elige un Pokémon y ofrécelo." : !t->theirs() ? "Has hecho tu oferta. Esperando la de " + peer + "."
                : has && !same ? "Has elegido otro Pokémon: ofrécelo, o vuelve a marcar el de antes para aceptar." : "Revisa los dos Pokémon. Si te parece bien, acepta.";
        }
        const std::string s = j.dump();
        if (s != dicho) { dicho = s; java("inter", s); }
    }
    void orden(const std::string& q, const std::string& d) {
        if (!visto) return;
        const int n = std::atoi(d.c_str());
        if (q == "crea" && saveOk && !trato) empieza(Trato::newCode());
        else if (q == "une" && saveOk && !trato) {
            const std::string c = Trato::cleanCode(d);
            if (!c.empty()) { empieza(c); return; }
            nota = d.empty() ? "" : "Ese código no es válido: son 10 letras y números.";
        } else if (q == "caja" && saveOk && n >= 0 && n < NBOX && n != caja) { caja = n; sel = -1; manda_caja(); }
        else if (q == "elige" && trato && (trato->fase == TratoBusca || trato->fase == TratoJuntos)) sel = n == sel || n < 0 || n >= BOXSIZE ? -1 : n;
        else if (q == "ofrece" && trato && sel >= 0) {
            const Pk p = save.get(caja, sel);
            std::string w;
            if (!pk_tradable(p, w)) nota = "No se puede ofrecer. " + w;
            else { nota.clear(); trato->offer(p); }
        } else if (q == "acepta" && trato) { acepta(); return; }
        else if (q == "olvida" && trato) {
            if (!ui_confirm("¿Olvidar este intercambio?", "Ya habías aceptado. Si la otra persona también aceptó, ella tendrá tu Pokémon y tú no recibirás el suyo. Es mejor esperar a tener conexión.", "Olvidarlo") || !trato) return;
            trato->drop(); trato->settled(); trato = nullptr;
            cierra();
            return;
        } else if (q == "cierra") {
            const TratoFase f = trato ? trato->fase : TratoFin;
            if (f == TratoHecho) return;
            if (f == TratoAceptado) { aviso("Ya has aceptado el intercambio", "Hay que esperar a que la otra persona acepte, cambie su oferta o se vaya; como mucho, 10 minutos. Si sales de la aplicación, se resolverá al volver a abrirla."); return; }
            cierra();
            return;
        }
        refresca();
    }
};
Inter g_inter;
}
void inter_orden(const std::string& q, const std::string& d) { g_inter.orden(q, d); }
void ui_open_trade() {
    if (cart_busy()) { aviso("El juego está guardando", "Espera a que termine y vuelve a intentarlo."); return; }
    g_inter.abre(Trato::pendingIn(g_dir));
}
void ui_resume_trade() { if (Trato::pendingIn(g_dir)) ui_open_trade(); }
bool ui_trade_open() { return g_inter.visto; }
