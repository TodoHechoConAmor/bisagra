// Lo que comparten las partes de Windows: lo de util.h (red con WinHTTP, cifrado con CNG), textos y ventanas.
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
#include <filesystem>
#include "../util.h"

std::wstring W(const std::string& s);                       // UTF-8 -> UTF-16
std::string U(const std::wstring& s);

void win_init();                                            // lo primero, en el hilo principal
std::string casa();                                         // %LOCALAPPDATA%\Bisagra (o BISAGRA_CASA, en pruebas)
std::string app_dir();                                      // donde está bisagra.exe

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
