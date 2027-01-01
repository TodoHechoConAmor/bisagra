// Lo que comparten las partes de Windows, de Android y del iPad: tareas del hilo principal, archivos, red, cifrado y JSON. Lo que
// depende del sistema está en win/win.cpp, android/sistema.cpp e ios/sistema.mm; lo demás, en util.cpp.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

// ---- el hilo principal ----
void en_principal(std::function<void()> f);                 // desde cualquier hilo; también corre con un aviso abierto
int  cada(int ms, std::function<void()> f);                 // repetido; devuelve su número
void despues(int ms, std::function<void()> f);              // una vez
void para(int id);

// ---- archivos ----
std::string lee(const std::string& p);                      // vacío si no se puede
bool escribe(const std::string& p, const std::string& d);   // entero o nada
void borra(const std::string& p);

// ---- red: todo lo que se avisa, en el hilo principal ----
struct Peticion {
    std::string metodo = "GET", url, cuerpo;
    std::vector<std::pair<std::string, std::string>> cabeceras;
    int segundos = 30;                                      // sin recibir nada
    size_t tope = 1 << 20;                                  // más: error
    std::string archivo;                                    // si no está vacío, lo recibido va aquí y no a Respuesta
};
struct Respuesta { int estado = 0; std::string cuerpo, fecha; bool ok() const { return estado == 200; } };
struct Http { std::atomic<bool> stop{false}; std::atomic<long long> recibido{0}; };
using HttpP = std::shared_ptr<Http>;
// llega: si se da, recibe los trozos según vienen (y cabeza, el estado antes que ellos). stop: ya no se avisa de nada.
HttpP http(Peticion p, std::function<void(Respuesta)> fin, std::function<void(int)> cabeza = {}, std::function<void(std::string)> llega = {});

// ---- cifrado ----
struct Resumen {                                            // SHA-1 o SHA-256, por partes
    explicit Resumen(bool sha1 = false);
    ~Resumen();
    void mas(const void* p, size_t n);
    std::string fin();                                      // los octetos
private:
    void* h;
    unsigned len;
};
std::string sha256(const std::string& d);
std::string hmac256(const std::string& clave, const std::string& d);
std::string pbkdf2(const std::string& clave, const std::string& sal, int vueltas, size_t n);
std::string aes256ctr(const std::string& clave, const std::string& iv, const std::string& d);
std::string al_azar(size_t n);
std::string hex(const std::string& d);
std::string b64(const std::string& d);
bool unb64(const std::string& s, std::string& d);
bool firma_ok(const std::string& clave65, const std::string& d, const std::string& der);    // ECDSA P-256 con SHA-256

std::u16string u16(const std::string& s);
std::string u8(const std::u16string& s);

// ---- JSON ----
struct Json {
    enum Tipo { Nada, Bool, Num, Texto, Lista, Objeto } tipo = Nada;
    double n = 0;
    std::string s;
    std::vector<Json> l;
    std::map<std::string, Json> o;
    Json() {}
    Json(const char* x) : tipo(Texto), s(x) {}
    Json(const std::string& x) : tipo(Texto), s(x) {}
    Json(long long x) : tipo(Num), n((double)x) {}
    Json(int x) : tipo(Num), n(x) {}
    Json(bool x) : tipo(Bool), n(x) {}
    const Json& operator[](const char* k) const;            // el que no está: Nada
    std::string texto(size_t max) const;                    // vacío si no es un texto o es más largo
    long long num() const { return tipo == Num ? (long long)n : -1; }
    std::string dump() const;
    static bool parse(const std::string& s, Json& j);
};
