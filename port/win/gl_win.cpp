#include "gl_win.h"
#include "nds.h"
#include <SDL3/SDL.h>
bool gl_carga() {
#define X(t, n) if (!(p_gl##n = (PFNGL##t##PROC)SDL_GL_GetProcAddress("gl" #n))) { nds_note("display: falta gl" #n); return false; }
    BIS_GL(X)
#undef X
    return true;
}
