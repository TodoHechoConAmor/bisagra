// El archivo del juego, como juego.mm: cada persona elige el suyo una vez y queda, comprobado, en la carpeta de la partida.
#include "win.h"
#include "../actualizar.h"
#include "../ajustes.h"
#include "nds.h"
#include <SDL3/SDL.h>
static const long long kSize = 536870912;
static const char kSha1[] = "26648dbdbb3cb40d551d75674ac6f9f60ab852c2";    // de esta ROM sale el código traducido: solo vale ella

static long long size_of(const std::string& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    return GetFileAttributesExW(W(p).c_str(), GetFileExInfoStandard, &d) ? (long long)d.nFileSizeHigh << 32 | d.nFileSizeLow : -1;
}
static std::string check(const std::string& p) {            // vacío: es el bueno
    FILE* f = _wfopen(W(p).c_str(), L"rb");
    if (!f) return "No se ha podido leer el archivo.";
    char h[0x200] = {};
    const size_t got = fread(h, 1, sizeof h, f);
    std::string why;
    if (got < sizeof h || (uint8_t)h[0x15C] != 0x56 || (uint8_t)h[0x15D] != 0xCF) why = "Ese archivo no es un juego de Nintendo DS (.nds). Si está comprimido (.zip, .7z), descomprímelo antes.";
    else if (memcmp(h + 12, "IMWE", 4)) why = "Es un juego de Nintendo DS, pero no es Boundless Black 2.";
    else if (size_of(p) != kSize) why = "Es Boundless Black 2, pero de otra versión o está incompleto.";
    if (why.empty()) {
        SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        Resumen r(true);
        rewind(f);
        std::vector<uint8_t> b(8 << 20);
        for (size_t n; (n = fread(b.data(), 1, b.size(), f)) > 0;) r.mas(b.data(), n);
        if (hex(r.fin()) != kSha1) why = "Es Boundless Black 2, pero de otra versión o está dañado. Hace falta la misma versión con la que se hizo esta aplicación.";
    }
    fclose(f);
    return why;
}
static std::string keep(const std::string& from, const std::string& to) {      // nunca queda a medias con el nombre bueno
    const std::string part = to + ".part";
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    if (!CopyFileW(W(from).c_str(), W(part).c_str(), FALSE)) {
        DeleteFileW(W(part).c_str());
        return "No se ha podido copiar el juego. Hacen falta unos 540 MB libres.";
    }
    SetFileAttributesW(W(part).c_str(), FILE_ATTRIBUTE_NORMAL);
    if (size_of(part) != kSize || rename(part.c_str(), to.c_str())) { DeleteFileW(W(part).c_str()); return "No se ha podido guardar el juego."; }
    return "";
}
std::string juego_find() {
    const std::string mine = g_dir + "/juego.nds";
    if (size_of(mine) == kSize) return mine;
    act_alive();                                            // la app funciona: lo que falta es el juego
    std::string why;
    for (;;) {
        if (aviso(why.empty() ? "Elige tu archivo de Boundless Black 2" : "Ese archivo no sirve",
                  why.empty() ? "La aplicación no incluye el juego. Elige tu archivo .nds de Pokémon Boundless Black 2: se guardará una copia y no habrá que volver a elegirlo, tampoco al actualizar." : why,
                  {"Elegir archivo…", "Salir"}) != 0) return "";
        const std::string p = elige_archivo("Elige el archivo .nds de Boundless Black 2", L"nds", L"Juegos de Nintendo DS (*.nds)\0*.nds\0Todos los archivos\0*.*\0");
        why.clear();
        if (p.empty()) continue;
        why = check(p);
        if (why.empty()) why = keep(p, mine);
        if (why.empty()) return mine;
    }
}
