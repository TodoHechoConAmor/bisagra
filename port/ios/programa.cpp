// El programa del juego en el iPad. iOS no deja que una app compile ni cargue código que no venga firmado con ella, así que
// la traducción tiene que llegar hecha: ipad.sh la hace en un Mac y la mete en la app. Sin ella, el mismo procesador de
// reserva que en los demás sistemas ejecuta lo que se queda sin traducir (interp.cpp) lo ejecuta todo.
#include "../movil/sistema.h"
#include "../actualizar.h"
#include "arm.h"
#include "nds.h"
#include <dlfcn.h>
#include <unistd.h>
std::string en_la_app(const char* nombre);                  // sistema.mm
extern int g_arm_interp_only;
static const int kAbi = 1;                                  // el de core.cpp (nds_runtime_abi_1)

bool traduccion_load(const char* path) {
    void* h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) { nds_note("traducción: %s", dlerror()); return false; }
    auto m = (const ArmModule* const*)dlsym(h, "bis_modules");
    auto n = (const int*)dlsym(h, "bis_nmodules"), abi = (const int*)dlsym(h, "bis_abi");
    if (!m || !n || !abi || *abi != kAbi || *n < 1) { nds_note("traducción: no es de este programa"); dlclose(h); return false; }
    g_arm_modules = m; g_arm_nmodules = *n;
    return true;
}
// Sin traducción: solo dónde está cada parte del programa (dirección, tamaño, CRC-32), para reconocerlo; ninguna función.
static const ArmSegment kSeg9[] = {{0x02004000, 0x99740, 0x4D1E88E8, ARM_SEG_PROGRAM}, {0x01FF8000, 0x13A0, 0xE60E6DED, ARM_SEG_PROGRAM}, {0x02FE0000, 0xA0, 0x27B81D5D, ARM_SEG_PROGRAM},
    {0x02400000, 0x20, 0x190A55AD, ARM_SEG_PROGRAM}, {0x06898000, 0x20, 0x190A55AD, ARM_SEG_PROGRAM}, {0x021FD080, 0x24A74, 0x70CF14B5, ARM_SEG_PROGRAM},
    {0x01FF93A0, 0x6C28, 0xC6C962F9, ARM_SEG_PROGRAM}, {0x02004000, 0x920A4, 0x33D61749, ARM_SEG_LOADED}};
static const ArmSegment kSeg7[] = {{0x02380000, 0x644, 0xFE6B4702, ARM_SEG_PROGRAM}, {0x037F8000, 0x11414, 0xA44DC9AE, ARM_SEG_PROGRAM}, {0x02FE0000, 0x1750C, 0xD87B2FDA, ARM_SEG_PROGRAM}};
static const ArmFuncEntry kNada[1] = {};
static const uint32_t kCero[2] = {};
static uint8_t g_nada[1];
static const ArmModule kArm9 = {"ARM9", 9, kSeg9, 8, kNada, 0, kCero, 0, -1, nullptr, kCero, kCero, g_nada}, kArm7 = {"ARM7", 7, kSeg7, 3, kNada, 0, kCero, 0, -1, nullptr, kCero, kCero, g_nada};
static const ArmModule* const kTabla[] = {&kArm9, &kArm7};
void traduccion_ninguna() { g_arm_modules = kTabla; g_arm_nmodules = 2; g_arm_interp_only = 1; }

bool traduccion_lista() {
    const std::string lib = en_la_app("Frameworks/traduccion.dylib");
    if (!lib.empty() && traduccion_load(lib.c_str())) { nds_note("traducción: la de la app"); return true; }
    traduccion_ninguna();
    nds_note("traducción: no hay; se interpreta");
    return true;
}
bool preparar(const std::string&) { return traduccion_lista(); }
void preparar_salir() {}
