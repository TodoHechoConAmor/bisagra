// Lo que comparten las partes de Windows: textos, tareas del hilo principal, red (WinHTTP), cifrado (CNG), JSON, archivos y ventanas.
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#include <commctrl.h>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

std::wstring W(const std::string& s);                       // UTF-8 -> UTF-16
std::string U(const std::wstring& s);

// ---- el hilo principal ----
void win_init();                                            // lo primero, en el hilo principal
void en_principal(std::function<void()> f);                 // desde cualquier hilo; también corre con un aviso abierto
int  cada(int ms, std::function<void()> f);                 // repetido; devuelve su número
void despues(int ms, std::function<void()> f);              // una vez
void para(int id);

// ---- archivos ----
std::string casa();                                         // %LOCALAPPDATA%\Bisagra (o BISAGRA_CASA, en pruebas)
std::string app_dir();                                      // donde está bisagra.exe
std::string lee(const std::string& p);                      // vacío si no se puede
bool escribe(const std::string& p, const std::string& d);   // entero o nada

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

// ---- ventanas ----
int  aviso(const std::string& titulo, const std::string& texto, const std::vector<std::string>& botones = {"Aceptar"}, HICON icono = nullptr);  // cuál (desde 0); -1: cerrado
std::string elige_archivo(const std::string& titulo, const wchar_t* tipo, const wchar_t* filtro);
std::string guarda_archivo(const std::string& titulo, const wchar_t* tipo, const wchar_t* filtro, const std::string& nombre);
void abre_carpeta(const std::string& p);
bool ui_unica();                                            // false: ya hay otra abierta
HWND ventana_juego();                                       // null hasta que la hay

// Una ventana de controles corrientes, medida en puntos (96 por pulgada) y ajustada a la pantalla en la que está.
struct Ventana {
    HWND h = nullptr;
    float esc = 1;
    HFONT normal = nullptr, negrita = nullptr, grande = nullptr, codigo = nullptr;
    
    virtual ~Ventana() {}
    bool crea(const wchar_t* titulo, int w, int hh);        // sin muestrarla
    void medida(int w, int hh);                             // del interior
    HWND pon(const wchar_t* clase, const std::string& texto, DWORD estilo, int x, int y, int w, int hh, int id = 0, HFONT f = nullptr);
    int px(double v) const { return (int)(v * esc + 0.5); }
    void muestra();
    void destruye();
    void esconde() { ShowWindow(h, SW_HIDE); }
    bool visible() const { return h && IsWindowVisible(h); }
    virtual void orden(int id, int que) {}                  // WM_COMMAND
    virtual bool cerrar() { return true; }                  // false: no se cierra
    virtual void cerrada() {}
    virtual LRESULT otro(UINT m, WPARAM w, LPARAM l, bool& hecho) { return 0; }
    virtual void escala() {}                                // ha cambiado de pantalla: hay que volver a colocarlo todo
};
void texto(HWND h, const std::string& s);                   // solo si cambia (sin parpadeo)
std::string texto(HWND h);
bool ventanas_mensaje(MSG* m);                              // tabulador e Intro en las nuestras; true: ya está atendido
