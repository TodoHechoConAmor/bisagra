// Las actualizaciones. En un sitio de internet hay version.json, su firma (version.json.sig) y la app en un .zip.
// El sitio lo da un enlace que cada persona pega una vez (o que lleva la app en Info.plist: BBActualizaciones).
// Solo vale lo firmado con la clave de quien hace la app (BBClave, su parte pública); el .zip va atado por su SHA-256.
// La app se cambia desde un guion aparte, ya cerrada, y si la nueva no llega a arrancar vuelve la anterior.
#import <Cocoa/Cocoa.h>
#import <Security/Security.h>
#include "actualizar.h"
#include "ajustes.h"
#include "nds.h"
#include <CommonCrypto/CommonDigest.h>
#include <spawn.h>
#include <sys/stat.h>
bool cart_busy();
void cart_save();
extern char** environ;
void (^g_act_changed)(void);

static ActEstado g_st = ActNada;
static NSString *g_text = @"", *g_new, *g_notes, *g_zip, *g_sum;
static long long g_bytes;
static bool g_ask;                                          // hay que avisar de la versión nueva
static NSString* S(const std::string& s) { return @(s.c_str()); }
static NSString* conf() { return [S(g_dir) stringByAppendingPathComponent:@"actualizaciones.json"]; }
static NSMutableDictionary* load() {
    NSData* d = [NSData dataWithContentsOfFile:conf()];
    id j = d ? [NSJSONSerialization JSONObjectWithData:d options:NSJSONReadingMutableContainers error:nil] : nil;
    return [j isKindOfClass:NSMutableDictionary.class] ? j : [NSMutableDictionary new];
}
static void store(NSString* k, id v) {
    NSMutableDictionary* j = load();
    j[k] = v;
    [[NSJSONSerialization dataWithJSONObject:j options:NSJSONWritingPrettyPrinted error:nil] writeToFile:conf() options:NSDataWritingAtomic error:nil];
}
static NSString* info(NSString* k) { id v = [NSBundle.mainBundle objectForInfoDictionaryKey:k]; return [v isKindOfClass:NSString.class] ? v : @""; }
static void set(ActEstado s, NSString* t) { g_st = s; g_text = t; if (g_act_changed) g_act_changed(); }

ActEstado act_state() { return g_st; }
NSString* act_version() { return info(@"CFBundleShortVersionString"); }
NSString* act_text() { return g_text; }
NSString* act_notes() { return g_st == ActHay || g_st == ActBajando ? g_notes : @""; }
NSString* act_link() { id v = load()[@"enlace"]; return [v isKindOfClass:NSString.class] && [v length] ? v : info(@"BBActualizaciones"); }
bool act_auto() { id v = load()[@"auto"]; return ![v isKindOfClass:NSNumber.class] || [v boolValue]; }
void act_set_auto(bool on) { store(@"auto", @(on)); }
static NSURL* clean(NSString* s) {                          // https; o este mismo Mac, para las pruebas
    s = [s stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    NSURL* u = s.length && s.length < 2000 ? [NSURL URLWithString:s] : nil;
    const bool here = [u.scheme isEqual:@"http"] && [u.host isEqual:@"127.0.0.1"];
    return u.host.length && ([u.scheme isEqual:@"https"] || here) ? u : nil;
}
static NSURL* at(NSString* name) {                          // junto al enlace (se conserva lo que lleve detrás de «?»)
    NSURL* u = clean(act_link());
    if (!u) return nil;
    NSURLComponents* c = [NSURLComponents componentsWithURL:u resolvingAgainstBaseURL:NO];
    NSString* p = c.path ?: @"";
    if ([p hasSuffix:@"version.json"]) p = p.stringByDeletingLastPathComponent;
    c.path = [p.length ? p : @"/" stringByAppendingPathComponent:name];
    return c.URL;
}
bool act_set_link(NSString* s) {
    if (![s stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet].length) { store(@"enlace", @""); g_zip = nil; act_check(false); return true; }
    NSURL* u = clean(s);
    if (!u) return false;
    if (![u.absoluteString isEqual:act_link()]) { store(@"enlace", u.absoluteString); g_zip = nil; }
    act_check(true);
    return true;
}
// -1, 0, 1. Solo números y puntos; lo demás no es una versión.
static bool parse(NSString* v, long out[3]) {
    out[0] = out[1] = out[2] = 0;
    NSArray* p = [v componentsSeparatedByString:@"."];
    if (p.count < 1 || p.count > 3) return false;
    for (NSUInteger i = 0; i < p.count; ++i) {
        NSString* n = p[i];
        if (!n.length || n.length > 6 || [n rangeOfCharacterFromSet:[NSCharacterSet characterSetWithCharactersInString:@"0123456789"].invertedSet].location != NSNotFound) return false;
        out[i] = n.integerValue;
    }
    return true;
}
static int compare(NSString* a, NSString* b) {
    long x[3], y[3];
    if (!parse(a, x) || !parse(b, y)) return 0;
    for (int i = 0; i < 3; ++i) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
static bool signed_ok(NSData* d, NSData* sig) {
    NSData* k = [[NSData alloc] initWithBase64EncodedString:info(@"BBClave") options:0];     // 65 octetos: punto de P-256 sin comprimir
    if (k.length != 65 || !d.length || !sig.length) return false;
    SecKeyRef key = SecKeyCreateWithData((__bridge CFDataRef)k, (__bridge CFDictionaryRef)@{(id)kSecAttrKeyType: (id)kSecAttrKeyTypeECSECPrimeRandom,
        (id)kSecAttrKeyClass: (id)kSecAttrKeyClassPublic}, nullptr);
    if (!key) return false;
    const bool ok = SecKeyVerifySignature(key, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, (__bridge CFDataRef)d, (__bridge CFDataRef)sig, nullptr);
    CFRelease(key);
    return ok;
}
static NSURLSession* net() {
    static NSURLSession* s;
    if (!s) {
        NSURLSessionConfiguration* c = NSURLSessionConfiguration.ephemeralSessionConfiguration;
        c.timeoutIntervalForRequest = 30;
        c.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
        c.HTTPAdditionalHeaders = @{@"User-Agent": @"actualizador/1"};
        s = [NSURLSession sessionWithConfiguration:c];
    }
    return s;
}
static void get(NSURL* u, void (^done)(NSData* d, NSString* why)) {
    [[net() dataTaskWithURL:u completionHandler:^(NSData* d, NSURLResponse* r, NSError* e) {
        const long code = [r isKindOfClass:NSHTTPURLResponse.class] ? ((NSHTTPURLResponse*)r).statusCode : 0;
        NSString* why = e ? @"No hay conexión con el sitio de las actualizaciones." : code != 200 ? [NSString stringWithFormat:@"El enlace de actualizaciones no responde bien (%ld).", code]
                          : d.length > 1 << 20 ? @"El enlace no lleva a las actualizaciones de Bisagra." : nil;
        dispatch_async(dispatch_get_main_queue(), ^{ done(why ? nil : d, why); });
    }] resume];
}
void act_check(bool asked) {
    if (g_st == ActMirando || g_st == ActBajando || g_st == ActPoniendo) return;
    NSURL *a = at(@"version.json"), *b = at(@"version.json.sig");
    if (!a) { set(ActSinEnlace, @"Pega el enlace de actualizaciones que te hayan pasado."); return; }
    set(ActMirando, @"Buscando…");
    get(a, ^(NSData* d, NSString* why) {
        if (!d) { set(ActError, why); return; }
        get(b, ^(NSData* sig, NSString* why2) {
            if (!sig) { set(ActError, why2); return; }
            if (!signed_ok(d, sig)) { set(ActError, @"La actualización no lleva la firma correcta, así que no se va a usar."); return; }
            NSDictionary* j = [NSJSONSerialization JSONObjectWithData:d options:0 error:nil];
            long x[3];
            NSString *v = nil, *z = nil, *h = nil, *n = nil, *min = nil;
            if ([j isKindOfClass:NSDictionary.class]) { v = j[@"version"]; z = j[@"archivo"]; h = j[@"sha256"]; n = j[@"novedades"]; min = j[@"macos"]; }
            for (id t in @[v ?: NSNull.null, z ?: NSNull.null, h ?: NSNull.null]) if (![t isKindOfClass:NSString.class]) { set(ActError, @"La información de la actualización no se entiende."); return; }
            if (!parse(v, x) || h.length != 64 || !z.length || [z containsString:@"/"] || ![j[@"bytes"] isKindOfClass:NSNumber.class]) { set(ActError, @"La información de la actualización no se entiende."); return; }
            if (compare(v, act_version()) <= 0) { set(ActAlDia, [NSString stringWithFormat:@"Tienes la última versión (%@).", act_version()]); return; }
            if ([min isKindOfClass:NSString.class] && parse(min, x) && ![NSProcessInfo.processInfo isOperatingSystemAtLeastVersion:{x[0], x[1], x[2]}]) {
                set(ActError, [NSString stringWithFormat:@"Hay una versión nueva (%@), pero necesita macOS %@ o posterior.", v, min]); return;
            }
            g_new = v; g_zip = z; g_sum = h.lowercaseString; g_bytes = [j[@"bytes"] longLongValue];
            g_notes = [n isKindOfClass:NSString.class] ? n : @"";
            NSString* skip = load()[@"fallida"];
            const bool bad = [skip isKindOfClass:NSString.class] && [skip isEqual:v];
            g_ask = !asked && !bad;
            set(ActHay, bad ? [NSString stringWithFormat:@"La versión %@ no llegó a arrancar en este Mac y se volvió a la anterior. Puedes intentarlo otra vez.", v]
                            : [NSString stringWithFormat:@"Hay una versión nueva: %@ (%.0f MB).", v, MAX(1.0, g_bytes / 1e6)]);
        });
    });
}
static NSString* sum(NSString* p) {
    FILE* f = fopen(p.fileSystemRepresentation, "rb");
    if (!f) return @"";
    CC_SHA256_CTX c; CC_SHA256_Init(&c);
    std::vector<uint8_t> b(1 << 20);
    for (size_t n; (n = fread(b.data(), 1, b.size(), f)) > 0;) CC_SHA256_Update(&c, b.data(), (CC_LONG)n);
    fclose(f);
    uint8_t h[32]; CC_SHA256_Final(h, &c);
    NSMutableString* s = [NSMutableString new];
    for (uint8_t x : h) [s appendFormat:@"%02x", x];
    return s;
}
static int run(NSString* tool, NSArray<NSString*>* args) {
    NSTask* t = [NSTask new];
    t.executableURL = [NSURL fileURLWithPath:tool];
    t.arguments = args;
    t.standardOutput = t.standardError = NSFileHandle.fileHandleWithNullDevice;
    if (![t launchAndReturnError:nil]) return -1;
    [t waitUntilExit];
    return t.terminationStatus;
}
// Espera a que la app se cierre, pone la nueva, la abre y aguarda su señal; sin ella, vuelve la anterior.
static const char kGuion[] = R"SH(#!/bin/sh
# $1 pid  $2 app  $3 nueva  $4 carpeta de trabajo  $5 versión  $6 segundos
i=0; while kill -0 "$1" 2>/dev/null; do sleep 0.1; i=$((i+1)); [ $i -gt 300 ] && exit 1; done
V="$4/anterior.app"; rm -rf "$V"; rm -f "$4/viva"
abre() { open -n --env "HOME=$HOME" "$2" || { sleep 1; open -n --env "HOME=$HOME" "$2"; }; }
if ! mv "$2" "$V"; then echo "no se puede quitar la anterior"; echo permiso > "$4/fallo"; abre "$@"; exit 1; fi
if ! mv "$3" "$2"; then echo "no se puede poner la nueva"; rm -rf "$2"; mv "$V" "$2"; echo permiso > "$4/fallo"; abre "$@"; exit 1; fi
touch "$2"; abre "$@"
i=0; while [ $i -lt $(($6*10)) ]; do [ "$(cat "$4/viva" 2>/dev/null)" = "$5" ] && { echo "$5 en marcha"; rm -rf "$V" "$4/nueva"; exit 0; }; sleep 0.1; i=$((i+1)); done
echo "$5 no arranca: vuelve la anterior"
pkill -9 -f "$2/Contents/MacOS/" ; sleep 0.5
rm -rf "$2" "$4/nueva"; mv "$V" "$2"; echo "$5" > "$4/fallo"; abre "$@"
)SH";
static NSString* work() { return [S(g_dir) stringByAppendingPathComponent:@"actualizar"]; }
static void apply(NSString* fresh) {                        // todo comprobado: a cambiarla
    NSString* app = NSBundle.mainBundle.bundlePath;
    if (ui_trade_open()) { set(ActHay, @"Termina o cierra antes el intercambio, y vuelve a pulsar Actualizar."); return; }
    if (cart_busy()) { set(ActHay, @"El juego está guardando. Espera un momento y vuelve a pulsar Actualizar."); return; }
    if (!ui_confirm([NSString stringWithFormat:@"¿Instalar ahora la versión %@?", g_new].UTF8String,
                    "El juego se cerrará y se volverá a abrir. Se perderá lo que no hayas guardado dentro del juego; la partida guardada, los ajustes y tu archivo del juego no se tocan.", "Instalar y reabrir")) {
        set(ActHay, [NSString stringWithFormat:@"La versión %@ no se ha instalado.", g_new]);
        return;
    }
    partida_backup();
    ajustes_save();
    NSString *sh = [work() stringByAppendingPathComponent:@"cambia.sh"], *lg = [work() stringByAppendingPathComponent:@"cambia.log"];
    [[NSFileManager defaultManager] removeItemAtPath:[work() stringByAppendingPathComponent:@"fallo"] error:nil];
    if (![@(kGuion) writeToFile:sh atomically:YES encoding:NSUTF8StringEncoding error:nil]) { set(ActError, @"No se ha podido preparar la instalación."); return; }
    const char* secs = getenv("BISAGRA_ESPERA");
    NSString* args[] = {@"/bin/sh", sh, [NSString stringWithFormat:@"%d", getpid()], app, fresh, work(), g_new, @(secs && atoi(secs) > 0 ? secs : "60")};
    std::vector<char*> v;
    for (NSString* s : args) v.push_back((char*)s.fileSystemRepresentation);
    v.push_back(nullptr);
    posix_spawnattr_t at; posix_spawnattr_init(&at); posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSID | POSIX_SPAWN_CLOEXEC_DEFAULT);
    posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 1, lg.fileSystemRepresentation, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t p;
    const int e = posix_spawn(&p, "/bin/sh", &fa, &at, v.data(), environ);
    if (e) { set(ActError, [NSString stringWithFormat:@"No se ha podido empezar la instalación: %s.", strerror(e)]); return; }
    _Exit(0);                                               // (la partida ya está en el disco, como en ui_restart)
}
void act_install() {
    if (g_st != ActHay || !g_zip) return;
    NSString* app = NSBundle.mainBundle.bundlePath;
    if ([app containsString:@"/AppTranslocation/"] || [app hasPrefix:@"/Volumes/"] || access(app.stringByDeletingLastPathComponent.fileSystemRepresentation, W_OK) || access(app.fileSystemRepresentation, W_OK)) {
        set(ActError, @"Para poder actualizar, mueve antes la aplicación a la carpeta Aplicaciones y ábrela desde allí.");
        return;
    }
    set(ActBajando, [NSString stringWithFormat:@"Descargando la versión %@…", g_new]);
    NSString *v = g_new, *want = g_sum, *w = work();
    [NSFileManager.defaultManager removeItemAtPath:w error:nil];
    [NSFileManager.defaultManager createDirectoryAtPath:w withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions: @0700} error:nil];
    __block NSTimer* tm = nil;
    NSURLSessionDownloadTask* t = [net() downloadTaskWithURL:at(g_zip) completionHandler:^(NSURL* f, NSURLResponse* r, NSError* e) {
        NSString *zip = [w stringByAppendingPathComponent:@"nueva.zip"], *dir = [w stringByAppendingPathComponent:@"nueva"], *why = nil, *fresh = nil;
        const long code = [r isKindOfClass:NSHTTPURLResponse.class] ? ((NSHTTPURLResponse*)r).statusCode : 0;
        if (e || code != 200) why = @"No se ha podido descargar. Comprueba la conexión y vuelve a intentarlo.";
        else if (![NSFileManager.defaultManager moveItemAtPath:f.path toPath:zip error:nil]) why = @"No se ha podido guardar la descarga. ¿Queda espacio en el disco?";
        else if (![sum(zip) isEqual:want]) why = @"La descarga ha llegado dañada. Vuelve a intentarlo.";
        else if (run(@"/usr/bin/ditto", @[@"-x", @"-k", zip, dir])) why = @"No se ha podido descomprimir. ¿Queda espacio en el disco?";
        if (!why) {
            for (NSString* n in [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil]) if ([n hasSuffix:@".app"]) fresh = [dir stringByAppendingPathComponent:n];
            NSDictionary* i = fresh ? [NSDictionary dictionaryWithContentsOfFile:[fresh stringByAppendingPathComponent:@"Contents/Info.plist"]] : nil;
            if (![i[@"CFBundleIdentifier"] isEqual:NSBundle.mainBundle.bundleIdentifier] || ![i[@"CFBundleShortVersionString"] isEqual:v]) why = @"La descarga no es la aplicación que se esperaba.";
            else if (run(@"/usr/bin/codesign", @[@"--verify", @"--deep", @"--strict", fresh])) why = @"La aplicación descargada está dañada.";
        }
        unlink(zip.fileSystemRepresentation);
        dispatch_async(dispatch_get_main_queue(), ^{
            [tm invalidate];
            if (why) { set(ActHay, why); return; }
            set(ActPoniendo, @"Lista para instalar.");
            apply(fresh);
        });
    }];
    tm = [NSTimer timerWithTimeInterval:0.25 repeats:YES block:^(NSTimer*) {
        if (g_st == ActBajando && t.countOfBytesReceived > 0) set(ActBajando, [NSString stringWithFormat:@"Descargando la versión %@: %d %%", v, (int)MIN(100, t.countOfBytesReceived * 100 / MAX(1, g_bytes))]);
    }];
    [NSRunLoop.mainRunLoop addTimer:tm forMode:NSRunLoopCommonModes];
    [t resume];
}
void act_alive() {
    static bool done;
    if (done) return;
    done = true;
    if (access(work().fileSystemRepresentation, F_OK)) return;
    [act_version() writeToFile:[work() stringByAppendingPathComponent:@"viva"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
}
void act_start() {
    NSString *f = [work() stringByAppendingPathComponent:@"fallo"], *bad = [[NSString stringWithContentsOfFile:f encoding:NSUTF8StringEncoding error:nil] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (bad.length) {
        unlink(f.fileSystemRepresentation);
        const bool perm = [bad isEqual:@"permiso"];
        if (!perm) store(@"fallida", bad);
        NSAlert* a = [NSAlert new];
        a.messageText = @"No se ha podido actualizar";
        a.informativeText = perm ? @"macOS no ha dejado cambiar la aplicación. Sigues con la versión de antes y la partida está intacta. Puedes instalar la nueva a mano, arrastrándola a Aplicaciones."
                                 : [NSString stringWithFormat:@"La versión %@ no ha llegado a arrancar, así que ha vuelto la de antes. La partida está intacta.", bad];
        [a runModal];
    }
    set(ActNada, @"");
    if (act_auto() || !at(@"version.json")) act_check(false);
}
void act_poll() {                                           // el aviso, con el juego ya en marcha y sin otra ventana delante
    if (!g_ask || g_st != ActHay || nds_vblanks() < 120 || ui_window_open() || !ui_active()) return;
    g_ask = false;
    NSString* x = [NSString stringWithFormat:@"%@%@Tienes la %@. También puedes instalarla más tarde en Ajustes > Actualizaciones.", g_notes.length > 600 ? [g_notes substringToIndex:600] : g_notes, g_notes.length ? @"\n\n" : @"", act_version()];
    if (ui_confirm([NSString stringWithFormat:@"Hay una versión nueva: %@", g_new].UTF8String, x.UTF8String, "Actualizar")) { ui_open_updates(); act_install(); }
}
