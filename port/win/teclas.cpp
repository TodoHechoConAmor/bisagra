// La tabla de SDL que dice qué tecla es cada código de Windows (aparte: arrastra las cabeceras internas de SDL).
#include "../SDL3-3.4.22/src/events/scancodes_windows.h"
int tecla_sdl(int c) { return windows_scancode_table[c & 0xFF]; }
