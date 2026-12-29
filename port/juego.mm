// El archivo del juego. La aplicación que se reparte no lo lleva: cada persona elige el suyo una vez y queda, comprobado,
// en la carpeta de la partida, fuera de la app: las actualizaciones no lo tocan.
#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "actualizar.h"
#include "ajustes.h"
#include "nds.h"
#include <CommonCrypto/CommonDigest.h>
#include <SDL3/SDL.h>
#include <copyfile.h>
#include <sys/stat.h>
static const long long kSize = 536870912;
static const char kSha1[] = "26648dbdbb3cb40d551d75674ac6f9f60ab852c2";    // de esta ROM sale el código compilado: solo vale ella

static long long size_of(NSString* p) { struct stat s; return stat(p.fileSystemRepresentation, &s) ? -1 : (long long)s.st_size; }
static NSString* check(NSString* p) {                       // nil: es el bueno
    FILE* f = fopen(p.fileSystemRepresentation, "rb");
    if (!f) return @"No se ha podido leer el archivo.";
    char h[0x200] = {};
    const size_t got = fread(h, 1, sizeof h, f);
    NSString* why = nil;
    if (got < sizeof h || (uint8_t)h[0x15C] != 0x56 || (uint8_t)h[0x15D] != 0xCF) why = @"Ese archivo no es un juego de Nintendo DS (.nds). Si está comprimido (.zip, .7z), descomprímelo antes.";
    else if (memcmp(h + 12, "IMWE", 4)) why = @"Es un juego de Nintendo DS, pero no es Boundless Black 2.";
    else if (size_of(p) != kSize) why = @"Es Boundless Black 2, pero de otra versión o está incompleto.";
    if (!why) {
        CC_SHA1_CTX c;
        CC_SHA1_Init(&c);
        rewind(f);
        std::vector<uint8_t> b(8 << 20);
        for (size_t n; (n = fread(b.data(), 1, b.size(), f)) > 0;) CC_SHA1_Update(&c, b.data(), (CC_LONG)n);
        uint8_t d[20]; char t[41];
        CC_SHA1_Final(d, &c);
        for (int i = 0; i < 20; ++i) snprintf(t + 2 * i, 3, "%02x", d[i]);
        if (strcmp(t, kSha1)) why = @"Es Boundless Black 2, pero de otra versión o está dañado. Hace falta la misma versión con la que se hizo esta aplicación.";
    }
    fclose(f);
    return why;
}
static NSString* keep(NSString* from, NSString* to) {       // copia (en APFS, sin ocupar más); nunca queda a medias con el nombre bueno
    NSString* part = [to stringByAppendingString:@".part"];
    unlink(part.fileSystemRepresentation);
    if (copyfile(from.fileSystemRepresentation, part.fileSystemRepresentation, nullptr, COPYFILE_DATA | COPYFILE_CLONE)) {
        NSString* why = @(strerror(errno));
        unlink(part.fileSystemRepresentation);
        return [NSString stringWithFormat:@"No se ha podido copiar el juego (%@). Hacen falta unos 540 MB libres.", why];
    }
    chmod(part.fileSystemRepresentation, 0644);
    if (size_of(part) != kSize || rename(part.fileSystemRepresentation, to.fileSystemRepresentation)) { unlink(part.fileSystemRepresentation); return @"No se ha podido guardar el juego."; }
    return nil;
}
std::string juego_find() { @autoreleasepool {
    NSString* mine = [@(g_dir.c_str()) stringByAppendingPathComponent:@"juego.nds"];
    if (size_of(mine) == kSize) return mine.fileSystemRepresentation;
    NSString* in = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"game.nds"];
    if (size_of(in) == kSize) {                             // copia personal: queda fuera para la próxima actualización
        NSString* why = keep(in, mine);
        if (why) nds_note("juego: %s", why.UTF8String);
        return (why ? in : mine).fileSystemRepresentation;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) return "";               // (crea la aplicación con su clase, antes que cualquier ventana)
    [NSApp activateIgnoringOtherApps:YES];
    act_alive();                                            // la app funciona: lo que falta es el juego
    NSString* why = nil;
    for (;;) {
        NSAlert* a = [NSAlert new];
        a.messageText = why ? @"Ese archivo no sirve" : @"Elige tu archivo de Boundless Black 2";
        a.informativeText = why ?: @"La aplicación no incluye el juego. Elige tu archivo .nds de Pokémon Boundless Black 2: se guardará una copia y no habrá que volver a elegirlo, tampoco al actualizar.";
        [a addButtonWithTitle:@"Elegir archivo…"];
        [a addButtonWithTitle:@"Salir"];
        if ([a runModal] != NSAlertFirstButtonReturn) return "";
        NSOpenPanel* p = [NSOpenPanel openPanel];
        p.message = @"Elige el archivo .nds de Boundless Black 2";
        p.prompt = @"Elegir";
        if ([p runModal] != NSModalResponseOK) { why = nil; continue; }
        why = check(p.URL.path);
        if (!why) why = keep(p.URL.path, mine);
        if (!why) return mine.fileSystemRepresentation;
    }
} }
