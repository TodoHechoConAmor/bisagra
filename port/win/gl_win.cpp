#include <string>
#include "gl_win.h"
#include "nds.h"
#include <SDL3/SDL.h>
bool gl_carga() {
#define X(t, n) if (!(p_gl##n = (PFNGL##t##PROC)SDL_GL_GetProcAddress("gl" #n))) { nds_note("display: falta gl" #n); return false; }
    BIS_GL(X)
#undef X
    return true;
}

// Antes de elegir juego y prepararlo, que lleva minutos: ¿podrá dibujarlo este equipo? Vacío: sí.
#ifndef BIS_GL_MAYOR
#define BIS_GL_MAYOR 4
#endif
std::string equipo_mal() {
    if (!SDL_HasSSE42()) return "El procesador de este PC es demasiado antiguo: hace falta uno con SSE4.2, de 2009 o posterior.";
    std::string why;
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return std::string("No se ha podido abrir la pantalla: ") + SDL_GetError();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, BIS_GL_MAYOR);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_Window* w = SDL_CreateWindow("Bisagra", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext c = w ? SDL_GL_CreateContext(w) : nullptr;
    if (!c || !gl_carga()) {
        nds_note("display: %s", SDL_GetError());
        why = "La tarjeta gráfica de este PC, o su controlador, no llega a OpenGL 4.1. Instala el controlador más reciente desde la web de Intel, AMD o NVIDIA y vuelve a probar.";
    }
    if (c) SDL_GL_DestroyContext(c);
    if (w) SDL_DestroyWindow(w);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return why;
}
