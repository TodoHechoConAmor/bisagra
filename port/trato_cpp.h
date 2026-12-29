// El trato entre dos jugadores en Windows y Android, igual que trato.h y trato.mm (y compatible: se entienden entre todos).
// El acuerdo está explicado allí. Todo pasa en el hilo principal.
#pragma once
#include "util.h"
#include "cajas.h"
enum TratoFase { TratoBusca, TratoJuntos, TratoAceptado, TratoHecho, TratoFin };

struct Trato : std::enable_shared_from_this<Trato> {
    std::string code, peerName, error;
    TratoFase fase = TratoBusca;
    bool online = false, resumed = false, peerLeft = false;
    std::function<void()> changed;
    static std::string newCode();
    static std::string cleanCode(const std::string& s);     // vacío: no tiene la forma de un código
    static std::shared_ptr<Trato> pendingIn(const std::string& dir);
    Trato(const std::string& code, const std::string& name, const std::string& game, const std::string& dir);
    void start();
    void offer(const Pk& k);
    bool accept(const std::string& pair);
    std::string pair() const;                               // vacío si falta una oferta
    const Pk* mine() const { return mineN ? &mineP : nullptr; }
    const Pk* theirs() const { return theirsN ? &theirsP : nullptr; }
    void settled();
    void close();
    void drop();
private:
    std::string enc, mac, topic, me, name, game, dir, peer, buf, pairMine;
    Pk mineP{}, theirsP{};
    long long mineN = 0, theirsN = 0, yesTime = 0, nextYes = 0, yesWait = 0, lastTry = 0, lastPoll = 0, wait = 0;
    std::map<std::string, long long> theirYes;
    std::map<std::string, bool> seen;
    HttpP stream;
    int reloj = 0;
    bool sendingYes = false, stopped = false;
    using P = std::shared_ptr<Trato>;
    void tell() { if (changed) changed(); }
    std::string seal(Json j) const;
    bool unseal(const std::string& s, Json& j) const;
    std::string url(const char* tail) const;
    Peticion carta(const Json& j) const;
    void listen();
    void post(const Json& j, std::function<void(long long)> done);
    void last(const Json& j);
    void retry(const Json& j, int secs, std::function<bool()> still);
    Json hola() const;
    void hello();
    void sendOffer();
    void line(const std::string& d);
    void got(const Json& j, long long t);
    void judge();
    void unlock();
    void expire();
    void end(const std::string& why);
    void sendYes();
    void poll(std::function<void(bool, long long)> done);
    void tick();
};
