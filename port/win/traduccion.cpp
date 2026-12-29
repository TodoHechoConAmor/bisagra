// Carga la DLL de la traducción y termina de enlazarla con el programa.
#include "win.h"
#include "../actualizar.h"
#include "nds.h"
#include "arm.h"
static const int kAbi = 1;                                  // el de core.cpp (nds_runtime_abi_1)

// La lista que deja el enlazador (formato 2 de MinGW): en cada sitio hay una dirección calculada con la casilla de la
// tabla de importación, y ha de llevar la de lo importado.
static bool corrige(HMODULE m) {
    auto f = (const void* (*)(int))GetProcAddress(m, "bis_corrige");
    if (!f) return false;
    const uint32_t *p = (const uint32_t*)f(0), *end = (const uint32_t*)f(1);
    if (p == end) return true;
    if (end - p < 3 || p[0] || p[1] || p[2] != 1) return false;
    uint8_t* base = (uint8_t*)m;
    for (p += 3; end - p >= 3; p += 3) {
        const uint8_t* cell = base + p[0];
        uint8_t* at = base + p[1];
        if ((p[2] & 0xFF) != 64) return false;
        DWORD was;
        if (!VirtualProtect(at, 8, PAGE_READWRITE, &was)) return false;
        *(uint64_t*)at += *(const uint64_t*)cell - (uint64_t)cell;
        VirtualProtect(at, 8, was, &was);
    }
    return true;
}
bool traduccion_load(const char* path) {
    HMODULE m = LoadLibraryExW(std::filesystem::path(W(path)).make_preferred().c_str(), nullptr, 0);
    if (!m) { nds_note("traducción: no se puede cargar %s (error %lu)", path, GetLastError()); return false; }
    auto l = (const ArmModule* const*)GetProcAddress(m, "bis_modules");
    auto n = (const int*)GetProcAddress(m, "bis_nmodules"), abi = (const int*)GetProcAddress(m, "bis_abi");
    if (!l || !n || !abi || *abi != kAbi || *n < 1 || !corrige(m)) { nds_note("traducción: no es de este programa"); FreeLibrary(m); return false; }
    g_arm_modules = l; g_arm_nmodules = *n;
    return true;
}
