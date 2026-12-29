#include "trato_cpp.h"
#include <algorithm>
#include <cstring>
#include <ctime>
#ifndef PLAZO
#define PLAZO 600
#endif
static const long long kPlazo = PLAZO, kMargen = PLAZO / 20;  // segundos; el margen: lo que tarda el buzón en guardar un mensaje
static const char kAlfabeto[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
static std::string server() { const char* s = std::getenv("BISAGRA_BUZON"); return s && *s ? s : "https://ntfy.sh"; }
static long long ahora() { return (long long)std::time(nullptr); }
static std::string b64k(const Pk& k) { return b64(std::string((const char*)k.data(), k.size())); }
static bool unb64k(const Json& j, Pk& k) {
    std::string d;
    if (j.tipo != Json::Texto || !unb64(j.s, d) || d.size() != k.size()) return false;
    std::memcpy(k.data(), d.data(), k.size());
    return true;
}
static Json obj(std::initializer_list<std::pair<const std::string, Json>> l) { Json j; j.tipo = Json::Objeto; j.o = l; return j; }
static std::string archivo(const std::string& dir) { return dir + "/intercambio.json"; }

std::string Trato::newCode() {
    std::string s;
    const int n = (int)sizeof kAlfabeto - 1;
    while (s.size() < 11) {
        if (s.size() == 5) s += '-';
        const uint8_t c = (uint8_t)al_azar(1)[0];
        if (c < 256 / n * n) s += kAlfabeto[c % n];         // (sin preferir ninguna letra)
    }
    return s;
}
std::string Trato::cleanCode(const std::string& in) {
    std::string s;
    for (char c : in) {
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c == '-' || c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        if (!c || !std::strchr(kAlfabeto, c)) return "";
        s += c;
    }
    return s.size() == 10 ? s.insert(5, "-") : "";
}
std::shared_ptr<Trato> Trato::pendingIn(const std::string& dir) {
    Json j;
    if (!Json::parse(lee(archivo(dir)), j) || j.tipo != Json::Objeto) return nullptr;
    const std::string code = cleanCode(j["codigo"].texto(20)), me = j["yo"].texto(40), peer = j["otro"].texto(40), pair = j["pareja"].texto(80);
    if (code.empty() || me.empty() || peer.empty() || pair.empty()) return nullptr;
    auto t = std::make_shared<Trato>(code, j["nombre"].texto(40), j["juego"].texto(40), dir);
    if (!unb64k(j["doy"], t->mineP) || !unb64k(j["recibo"], t->theirsP)) return nullptr;
    t->me = me; t->peer = peer; t->pairMine = pair;
    t->mineN = j["nDoy"].num(); t->theirsN = j["nRecibo"].num();
    t->peerName = j["nombreOtro"].texto(40);
    t->fase = TratoAceptado; t->resumed = true;
    if (t->mineN < 1 || t->theirsN < 1 || t->pair() != pair) return nullptr;
    return t;
}
Trato::Trato(const std::string& c, const std::string& n, const std::string& g, const std::string& d) : code(c), name(n), game(g), dir(d) {
    const std::string k = pbkdf2(c, "boundless-black-2/intercambio/1", 200000, 80);
    enc = k.substr(0, 32); mac = k.substr(32, 32);
    topic = "bb2-" + hex(k.substr(64, 16));
    me = hex(al_azar(8));
}
std::string Trato::pair() const {
    if (!mineN || !theirsN || peer.empty()) return "";
    std::string a = me + "|" + std::to_string(mineN) + "|" + b64k(mineP), b = peer + "|" + std::to_string(theirsN) + "|" + b64k(theirsP);
    if (me > peer) a.swap(b);
    return hex(sha256(a + "|" + b));
}

// ---- el cifrado: iv | AES-256-CTR | HMAC-SHA256 ----
std::string Trato::seal(Json j) const {
    j.o["v"] = 1; j.o["de"] = me;
    const std::string iv = al_azar(16), b = iv + aes256ctr(enc, iv, j.dump());
    return b64(b + hmac256(mac, b));
}
bool Trato::unseal(const std::string& s, Json& j) const {
    std::string d;
    if (!unb64(s, d) || d.size() < 49) return false;
    const std::string b = d.substr(0, d.size() - 32), h = hmac256(mac, b);
    uint8_t bad = 0;
    for (size_t i = 0; i < 32; ++i) bad |= (uint8_t)(h[i] ^ d[b.size() + i]);
    return !bad && Json::parse(aes256ctr(enc, b.substr(0, 16), b.substr(16)), j) && j.tipo == Json::Objeto;
}

// ---- el buzón ----
std::string Trato::url(const char* tail) const { return server() + "/" + topic + tail; }
Peticion Trato::carta(const Json& j) const {
    Peticion p;
    p.metodo = "POST"; p.url = url(""); p.cuerpo = seal(j); p.segundos = 15;
    p.cabeceras = {{"Firebase", "no"}, {"User-Agent", "intercambio/1"}};
    return p;
}
void Trato::start() {
    P s = shared_from_this();
    listen();
    if (fase == TratoAceptado) sendYes(); else hello();
    std::weak_ptr<Trato> w = s;
    reloj = cada(1000, [w] { if (P q = w.lock()) q->tick(); });
}
void Trato::listen() {
    if (stream) stream->stop = true;
    buf.clear();
    lastTry = ahora();
    Peticion p;
    p.url = url("/json?since=all"); p.segundos = 100;       // el servidor da señales cada 45 s
    p.cabeceras = {{"User-Agent", "intercambio/1"}};
    std::weak_ptr<Trato> w = shared_from_this();
    stream = http(p, [w](Respuesta) {
        P s = w.lock();
        if (!s || s->stopped) return;
        s->stream = nullptr;
        if (s->online) { s->online = false; s->tell(); }
    }, [w](int st) {
        P s = w.lock();
        if (s && !s->stopped && (st == 200) != s->online) { s->online = st == 200; s->tell(); }
    }, [w](std::string d) {
        P s = w.lock();
        if (!s || s->stopped) return;
        s->wait = 0;
        s->buf += d;
        if (s->buf.size() > 1 << 20) { s->listen(); return; }
        for (size_t e; !s->stopped && (e = s->buf.find('\n')) != std::string::npos;) {
            const std::string l = s->buf.substr(0, e);
            s->buf.erase(0, e + 1);
            s->line(l);
        }
    });
}
void Trato::post(const Json& j, std::function<void(long long)> done) {     // 0: no ha llegado, o no se sabe
    if (stopped) return;
    http(carta(j), [done](Respuesta r) {
        Json a;
        long long t = 0;
        if (r.ok() && Json::parse(r.cuerpo, a)) t = std::max(0ll, a["time"].num());
        if (done) done(t);
    });
}
// Lo último que se dice: se insiste unas veces aunque el trato ya esté cerrado, o el otro esperaría en vano.
static void insist(const Peticion& p, int left, int secs) {
    http(p, [=](Respuesta r) { if (!r.ok() && left > 1) despues(secs * 1000, [=] { insist(p, left - 1, secs * 2); }); });
}
void Trato::last(const Json& j) { insist(carta(j), 6, 2); }
void Trato::retry(const Json& j, int secs, std::function<bool()> still) {  // hasta que llegue o deje de hacer falta
    std::weak_ptr<Trato> w = shared_from_this();
    post(j, [=](long long t) {
        P s = w.lock();
        if (t || !s || s->stopped || !still()) return;
        // cada vez más despacio: el buzón limita las peticiones de cada conexión
        despues(secs * 1000, [=] { P q = w.lock(); if (q && !q->stopped && still()) q->retry(j, std::min(30, secs * 2), still); });
    });
}
Json Trato::hola() const { return obj({{"t", "hola"}, {"nombre", name}, {"juego", game}}); }
void Trato::hello() { retry(hola(), 3, [] { return true; }); }
void Trato::sendOffer() {
    const long long n = mineN;
    std::weak_ptr<Trato> w = shared_from_this();
    if (n) retry(obj({{"t", "oferta"}, {"n", n}, {"pk", b64k(mineP)}}), 3, [=] { P s = w.lock(); return s && s->mineN == n; });
}
void Trato::line(const std::string& d) {
    Json m, j;
    if (d.empty() || !Json::parse(d, m) || m["event"].texto(20) != "message") return;
    const std::string id = m["id"].texto(64);
    const long long t = m["time"].num();
    if (id.empty() || t <= 0 || seen[id]) return;
    seen[id] = true;
    if (unseal(m["message"].texto(8192), j)) got(j, t);
}

// ---- lo que dice el otro ----
void Trato::got(const Json& j, long long t) {
    P yo = shared_from_this();                              // (lo que se avisa puede soltarlo)
    const std::string from = j["de"].texto(40), kind = j["t"].texto(20);
    if (from.empty() || kind.empty() || fase == TratoHecho || fase == TratoFin) return;
    if (from == me) {
        if (kind == "acepto" && !pairMine.empty() && j["pareja"].texto(80) == pairMine && (!yesTime || t < yesTime)) { yesTime = t; judge(); }
        return;
    }
    if (j["v"].num() != 1) { if (fase != TratoAceptado) last(hola()); end("La otra persona tiene otra versión de la aplicación. Actualizad las dos."); return; }
    if (kind == "hola") {
        if (!peer.empty()) return;
        if (j["juego"].texto(40) != game) { last(hola()); end("La otra persona juega con otra versión del juego, y los Pokémon no serían compatibles."); return; }
        peer = from;
        peerName = j["nombre"].texto(40);
        fase = TratoJuntos;
        hello();                                            // (por si se conectó antes de que el buzón guardara el mío)
        sendOffer();
        tell();
        poll({});
        return;
    }
    if (peer.empty() || from != peer) return;
    if (kind == "oferta") {
        const long long n = j["n"].num();
        Pk k;
        std::string why;
        if (n <= theirsN || n > 1000000 || !unb64k(j["pk"], k)) return;
        if (!pk_tradable(k, why)) { if (fase != TratoAceptado) last(obj({{"t", "adios"}})); end("La otra persona ha ofrecido un Pokémon con datos no válidos."); return; }
        if (!pairMine.empty()) unlock();                    // con una oferta nueva, nunca aceptará la anterior
        theirsP = k; theirsN = n;
        tell();
    } else if (kind == "acepto") {
        const std::string p = j["pareja"].texto(80);
        if (p.empty()) return;
        auto i = theirYes.find(p);
        if (i == theirYes.end() || t < i->second) theirYes[p] = t;
        judge();
        tell();
    } else if (kind == "adios") {
        peerLeft = true;
        if (!pairMine.empty()) unlock();
        end("La otra persona ha cerrado el intercambio. No ha cambiado nada.");
    }
}
void Trato::judge() {
    auto y = theirYes.find(pairMine);
    if (pairMine.empty() || y == theirYes.end() || !yesTime || fase != TratoAceptado) return;
    if (std::llabs(y->second - yesTime) <= kPlazo) { fase = TratoHecho; tell(); }
    else expire();
}
void Trato::unlock() {                                      // la pareja aceptada ya no puede cumplirse
    settled();
    pairMine.clear(); yesTime = 0;
    fase = TratoJuntos;
}
void Trato::expire() { unlock(); end("Han pasado 10 minutos sin que la otra persona aceptara. No ha cambiado nada."); }
void Trato::end(const std::string& why) {
    if (fase == TratoAceptado) return;                      // (lo aceptado solo se resuelve por las reglas de arriba)
    error = why;
    fase = TratoFin;
    drop();
    tell();
}

// ---- lo que hago yo ----
void Trato::offer(const Pk& k) {
    if (fase != TratoBusca && fase != TratoJuntos) return;
    mineP = k;
    ++mineN;
    sendOffer();
    tell();
}
bool Trato::accept(const std::string& p) {
    if (fase != TratoJuntos || p.empty() || p != pair()) return false;
    const Json j = obj({{"codigo", code}, {"yo", me}, {"otro", peer}, {"nombre", name}, {"nombreOtro", peerName}, {"juego", game}, {"pareja", p},
                        {"doy", b64k(mineP)}, {"recibo", b64k(theirsP)}, {"nDoy", mineN}, {"nRecibo", theirsN}});
    if (!escribe(archivo(dir), j.dump())) return false;
    pairMine = p;
    yesTime = yesWait = 0;
    nextYes = ahora() + 3;
    fase = TratoAceptado;
    sendYes();
    tell();
    return true;
}
void Trato::sendYes() {                                     // (repetirlo no hace daño: cuenta la hora del primero)
    if (sendingYes || pairMine.empty()) return;
    sendingYes = true;
    const std::string p = pairMine;
    P s = shared_from_this();
    auto send = [s, p] {
        s->post(obj({{"t", "acepto"}, {"pareja", p}}), [s, p](long long t) {
            s->sendingYes = false;
            if (t && p == s->pairMine && (!s->yesTime || t < s->yesTime)) { s->yesTime = t; s->judge(); s->tell(); }
        });
    };
    if (!resumed) { send(); return; }
    // retomado: antes, lo que ya haya en el buzón (quizá esté mi «acepto», o el trato ya hecho o roto)
    poll([s, p, send](bool ok, long long) {
        if (ok && !s->yesTime && p == s->pairMine && s->fase == TratoAceptado) { send(); return; }
        s->sendingYes = false;
    });
}
void Trato::poll(std::function<void(bool, long long)> done) {      // todo lo guardado en el buzón, y la hora del servidor
    Peticion q;
    q.url = url("/json?since=all&poll=1"); q.segundos = 15; q.tope = 8 << 20;
    q.cabeceras = {{"User-Agent", "intercambio/1"}};
    lastPoll = ahora();
    std::weak_ptr<Trato> w = shared_from_this();
    http(q, [w, done](Respuesta r) {
        P s = w.lock();
        if (!s || s->stopped) return;
        long long now = 0;
        if (r.ok()) {
            now = std::atoll(r.fecha.c_str());
            for (size_t b = 0; b < r.cuerpo.size() && !s->stopped;) {
                size_t e = r.cuerpo.find('\n', b);
                if (e == std::string::npos) e = r.cuerpo.size();
                s->line(r.cuerpo.substr(b, e - b));
                b = e + 1;
            }
        }
        if (done) done(r.ok(), now);
    });
}
void Trato::tick() {
    const long long now = ahora();
    if (stopped) return;
    if (!stream && now - lastTry >= wait) { wait = std::min(30ll, wait * 2 + 2); listen(); }
    if (fase == TratoHecho || fase == TratoFin) return;
    if (fase == TratoAceptado && !yesTime && now >= nextYes) { nextYes = now + (yesWait = std::min(30ll, yesWait * 2 + 3)); sendYes(); }
    // de vez en cuando, repaso: un mensaje puede llegar al buzón justo entre la conexión y su guardado
    if (now - lastPoll < (fase == TratoAceptado ? 20 : 45)) return;
    P s = shared_from_this();
    poll([s](bool ok, long long t) { if (ok && t && s->fase == TratoAceptado && s->yesTime && t > s->yesTime + kPlazo + kMargen) s->expire(); });
}
void Trato::settled() { borra(archivo(dir)); }
void Trato::close() {
    if (fase != TratoAceptado && fase != TratoHecho && fase != TratoFin && reloj) last(obj({{"t", "adios"}}));
    drop();
}
void Trato::drop() {
    stopped = true;
    if (reloj) para(reloj);
    reloj = 0;
    if (stream) stream->stop = true;
    stream = nullptr;
}
