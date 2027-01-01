// Lo que android/sistema.cpp y Puente.java, en el iPad: archivos, red, cifrado, y el paso de lo que pide el juego a la interfaz.
#import "interfaz.h"
#import <CommonCrypto/CommonCrypto.h>
#import <Security/Security.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "../ajustes.h"
#include "nds.h"
#include <SDL3/SDL.h>
#include <sys/stat.h>

// ---- carpetas ----
std::string casa() {
    NSString* d = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES)[0] stringByAppendingPathComponent:@"Bisagra"];
    [NSFileManager.defaultManager createDirectoryAtPath:d withIntermediateDirectories:YES attributes:nil error:nil];
    return d.fileSystemRepresentation;
}
std::string en_la_app(const char* n) {
    NSString* p = [NSBundle.mainBundle.bundlePath stringByAppendingPathComponent:@(n)];
    return [NSFileManager.defaultManager fileExistsAtPath:p] ? p.fileSystemRepresentation : "";
}

// ---- la interfaz ----
static NSDictionary* json(const std::string& s) { id o = [NSJSONSerialization JSONObjectWithData:[NSData dataWithBytes:s.data() length:s.size()] options:0 error:nil]; return [o isKindOfClass:NSDictionary.class] ? o : @{}; }
void java(const char* n) { @autoreleasepool {
    const std::string q = n;
    if (q == "juego") ver_juego();
    else if (q == "inter_abre") ver_cambio(true);
    else if (q == "inter_cierra") ver_cambio(false);
} }
void java(const char* n, const std::string& a) { @autoreleasepool {
    const std::string q = n;
    if (q == "estado") ver_estado(json(a));
    else if (q == "abre") ver_panel(ns(a));
    else if (q == "inter") ver_trato(json(a));
    else if (q == "inter_caja") ver_caja(json(a));
    else if (q == "abre_url") [UIApplication.sharedApplication openURL:[NSURL URLWithString:ns(a)] options:@{} completionHandler:nil];
    else if (q == "captura") {                              // a Fotos
        UIImage* i = [UIImage imageWithContentsOfFile:ns(a)];
        if (i) UIImageWriteToSavedPhotosAlbum(i, nil, nil, nil);
        borra(a);
    }
} }
void java(const char*, const std::string&, const std::string&) {}
std::string java_dato(const char* n) { return std::string(n) == "temporal" ? std::string(NSTemporaryDirectory().fileSystemRepresentation) : ""; }

int aviso(const std::string& titulo, const std::string& texto, const std::vector<std::string>& botones, const std::vector<uint8_t>&) {
    if (g_cerrando) return -1;
    const int id = pide();
    @autoreleasepool {
        UIAlertController* a = [UIAlertController alertControllerWithTitle:ns(titulo) message:ns(texto) preferredStyle:UIAlertControllerStyleAlert];
        for (size_t i = 0; i < botones.size(); ++i) {
            UIAlertAction* b = [UIAlertAction actionWithTitle:ns(botones[i]) style:i ? UIAlertActionStyleCancel : UIAlertActionStyleDefault handler:^(UIAlertAction*) { dicho(id, (int)i, ""); }];
            [a addAction:b];
            if (!i) a.preferredAction = b;
        }
        [encima() presentViewController:a animated:YES completion:nil];
    }
    std::pair<int, std::string> r;
    return espera(id, r) ? r.first : -1;
}

// ---- elegir archivos ----
@interface Elector : NSObject <UIDocumentPickerDelegate>
@property(copy) void (^fin)(NSURL*);
@end
@implementation Elector
- (void)documentPicker:(UIDocumentPickerViewController*)c didPickDocumentsAtURLs:(NSArray<NSURL*>*)u { auto f = self.fin; self.fin = nil; if (f) f(u.firstObject); }
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)c { auto f = self.fin; self.fin = nil; if (f) f(nil); }
@end
static void elige(UIDocumentPickerViewController* c, void (^fin)(NSURL*)) {
    static Elector* e;
    e = [Elector new]; e.fin = fin;
    c.delegate = e;
    [encima() presentViewController:c animated:YES completion:nil];
}
static const long long kOctetos = 536870912;
static const char kSha1[] = "26648dbdbb3cb40d551d75674ac6f9f60ab852c2";     // de esta ROM sale la tabla de programa.cpp, y la traducción: solo vale ella
static std::string guarda(NSURL* u) {                       // en otro hilo: la copia, comprobada a la vez; vacío: bien
    const std::string mine = g_dir + "/juego.nds", part = mine + ".part";
    FILE* f = std::fopen(u.fileSystemRepresentation, "rb");
    if (!f) return "No se ha podido leer el archivo.";
    std::vector<uint8_t> b(4 << 20);
    std::string why;
    FILE* o = nullptr;
    CC_SHA1_CTX c;
    CC_SHA1_Init(&c);
    long long total = 0;
    struct stat st{};
    fstat(fileno(f), &st);
    for (size_t n; why.empty() && (n = std::fread(b.data(), 1, b.size(), f)) > 0;) {
        if (!total) {
            if (n < 0x200 || b[0x15C] != 0x56 || b[0x15D] != 0xCF) why = b[0] == 'P' && b[1] == 'K' ? "Ese archivo está comprimido. Tócalo en la app Archivos para descomprimirlo, y elige aquí el .nds que salga." : "Ese archivo no es un juego de Nintendo DS (.nds).";
            else if (std::memcmp(&b[12], "IMWE", 4)) why = "Es un juego de Nintendo DS, pero no es Boundless Black 2.";
            else if (st.st_size != kOctetos) why = "Es Boundless Black 2, pero de otra versión o está incompleto.";
            else if (!(o = std::fopen(part.c_str(), "wb"))) why = "No se ha podido guardar el juego.";
            if (!why.empty()) break;
        }
        CC_SHA1_Update(&c, b.data(), (CC_LONG)n);
        if (std::fwrite(b.data(), 1, n, o) != n) why = "No se ha podido copiar el juego. Hacen falta unos 540 MB libres.";
        total += (long long)n;
        const double v = (double)total / kOctetos;
        dispatch_async(dispatch_get_main_queue(), ^{ ver_copiando(v); });
    }
    std::fclose(f);
    if (o && std::fclose(o) && why.empty()) why = "No se ha podido copiar el juego. Hacen falta unos 540 MB libres.";
    if (why.empty()) {
        unsigned char d[20];
        CC_SHA1_Final(d, &c);
        if (total != kOctetos || hex(std::string((char*)d, 20)) != kSha1) why = "Es Boundless Black 2, pero de otra versión o está dañado. Hace falta la misma versión con la que se hizo esta aplicación.";
        else if (std::rename(part.c_str(), mine.c_str())) why = "No se ha podido guardar el juego.";
        else [[NSURL fileURLWithPath:ns(mine)] setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];     // (no a iCloud)
    }
    if (!why.empty()) std::remove(part.c_str());
    return why;
}
static void copia(int id, NSURL* u) {
    ver_copiando(0);
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        const bool s = [u startAccessingSecurityScopedResource];
        __block std::string why = "No se ha podido leer el archivo.";
        NSError* e = nil;                                   // (si está en iCloud, esto lo descarga)
        [[NSFileCoordinator new] coordinateReadingItemAtURL:u options:0 error:&e byAccessor:^(NSURL* v) { why = guarda(v); }];
        if (s) [u stopAccessingSecurityScopedResource];
        dicho(id, 0, why.empty() ? "ok" : why);
    });
}
std::string pregunta(const char* n, const std::string& a) {
    if (g_cerrando) return "";
    const int id = pide();
    const std::string q = n;
    @autoreleasepool {
        if (q == "elige_juego") {
            ver_bienvenida(ns(a), ^{
#if TARGET_OS_SIMULATOR
                if (const char* p = std::getenv("BISAGRA_JUEGO")) { copia(id, [NSURL fileURLWithPath:@(p)]); return; }
#endif
                elige([[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeItem]], ^(NSURL* u) { if (u) copia(id, u); });
            });
        } else if (q == "elige_partida") elige([[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeItem] asCopy:YES], ^(NSURL* u) { dicho(id, 0, u ? u.fileSystemRepresentation : ""); });
        else if (q == "exporta") {
            NSURL* t = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:@"Boundless Black 2.sav"]];
            if (!escribe(t.fileSystemRepresentation, lee(a))) return "mal";
            elige([[UIDocumentPickerViewController alloc] initForExportingURLs:@[t] asCopy:YES], ^(NSURL* u) { dicho(id, 0, u ? "ok" : ""); });
        } else return "";
    }
    std::pair<int, std::string> r;
    const bool ok = espera(id, r);
    if (q == "elige_juego") ver_espera();
    return ok ? r.second : "";
}

// ---- segundo plano: lo que da tiempo a terminar ----
static UIBackgroundTaskIdentifier g_rato = UIBackgroundTaskInvalid;
void rato(bool on) {                                        // pide unos segundos más (unos 30), o los devuelve
    if (on && g_rato == UIBackgroundTaskInvalid) g_rato = [UIApplication.sharedApplication beginBackgroundTaskWithExpirationHandler:^{ rato(false); }];
    else if (!on && g_rato != UIBackgroundTaskInvalid) { const auto t = g_rato; g_rato = UIBackgroundTaskInvalid; [UIApplication.sharedApplication endBackgroundTask:t]; }
}

// ---- red ----
@interface Red : NSObject <NSURLSessionDataDelegate> {
@public
    HttpP t; std::function<void(Respuesta)> fin; std::function<void(int)> cabeza; std::function<void(std::string)> llega;
    Respuesta r; size_t tope; bool mal;
}
@end
@implementation Red
- (void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)d didReceiveResponse:(NSURLResponse*)p completionHandler:(void (^)(NSURLSessionResponseDisposition))ok {
    NSHTTPURLResponse* h = (NSHTTPURLResponse*)p;
    r.estado = (int)h.statusCode;
    static NSDateFormatter* f;
    static dispatch_once_t una;
    dispatch_once(&una, ^{ f = [NSDateFormatter new]; f.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]; f.timeZone = [NSTimeZone timeZoneWithName:@"GMT"]; f.dateFormat = @"EEE, dd MMM yyyy HH:mm:ss zzz"; });
    NSString* x = [h valueForHTTPHeaderField:@"Date"];
    NSDate* q = x ? [f dateFromString:x] : nil;
    r.fecha = std::to_string(q ? (long long)q.timeIntervalSince1970 : 0);
    if (cabeza) { auto c = cabeza; auto v = t; const int st = r.estado; en_principal([=] { if (!v->stop) c(st); }); }
    ok(t->stop ? NSURLSessionResponseCancel : NSURLSessionResponseAllow);
}
- (void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)d didReceiveData:(NSData*)b {
    if (t->stop) { [d cancel]; return; }
    t->recibido += (long long)b.length;
    std::string x;
    x.reserve(b.length);
    std::string* px = &x;
    [b enumerateByteRangesUsingBlock:^(const void* p, NSRange n, BOOL*) { px->append((const char*)p, n.length); }];
    if (llega) { if (r.estado == 200) { auto c = llega; auto v = t; en_principal([=] { if (!v->stop) c(x); }); } return; }
    if (r.estado != 200) return;
    if (r.cuerpo.size() + x.size() > tope) { mal = true; [d cancel]; return; }
    r.cuerpo += x;
}
- (void)URLSession:(NSURLSession*)s task:(NSURLSessionTask*)d didCompleteWithError:(NSError*)e {
    if (e || mal) r.estado = 0;
    if (fin) { auto c = fin; auto v = t; auto x = r; en_principal([=] { if (!v->stop) c(x); }); }
    [s finishTasksAndInvalidate];
}
@end
HttpP http(Peticion p, std::function<void(Respuesta)> fin, std::function<void(int)> cabeza, std::function<void(std::string)> llega) { @autoreleasepool {
    Red* x = [Red new];
    x->t = std::make_shared<Http>(); x->fin = fin; x->cabeza = cabeza; x->llega = llega; x->tope = p.tope; x->mal = false;
    NSURL* u = [NSURL URLWithString:ns(p.url)];
    if (!u) { en_principal([fin] { if (fin) fin(Respuesta()); }); return x->t; }
    NSURLSessionConfiguration* c = NSURLSessionConfiguration.ephemeralSessionConfiguration;
    c.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
    c.timeoutIntervalForRequest = p.segundos;               // (sin recibir nada)
    NSMutableURLRequest* q = [NSMutableURLRequest requestWithURL:u];
    q.HTTPMethod = ns(p.metodo);
    [q setValue:@"Bisagra/1" forHTTPHeaderField:@"User-Agent"];
    for (auto& h : p.cabeceras) [q setValue:ns(h.second) forHTTPHeaderField:ns(h.first)];
    if (!p.cuerpo.empty()) q.HTTPBody = [NSData dataWithBytes:p.cuerpo.data() length:p.cuerpo.size()];
    [[[NSURLSession sessionWithConfiguration:c delegate:x delegateQueue:nil] dataTaskWithRequest:q] resume];
    return x->t;
} }

// ---- cifrado ----
Resumen::Resumen(bool sha1) : len(sha1 ? 20 : 32) { if (sha1) { h = new CC_SHA1_CTX; CC_SHA1_Init((CC_SHA1_CTX*)h); } else { h = new CC_SHA256_CTX; CC_SHA256_Init((CC_SHA256_CTX*)h); } }
Resumen::~Resumen() { if (len == 20) delete (CC_SHA1_CTX*)h; else delete (CC_SHA256_CTX*)h; }
void Resumen::mas(const void* p, size_t n) { if (len == 20) CC_SHA1_Update((CC_SHA1_CTX*)h, p, (CC_LONG)n); else CC_SHA256_Update((CC_SHA256_CTX*)h, p, (CC_LONG)n); }
std::string Resumen::fin() { std::string r(len, 0); if (len == 20) CC_SHA1_Final((unsigned char*)r.data(), (CC_SHA1_CTX*)h); else CC_SHA256_Final((unsigned char*)r.data(), (CC_SHA256_CTX*)h); return r; }
std::string sha256(const std::string& d) { Resumen r; r.mas(d.data(), d.size()); return r.fin(); }
std::string hmac256(const std::string& k, const std::string& d) { std::string r(32, 0); CCHmac(kCCHmacAlgSHA256, k.data(), k.size(), d.data(), d.size(), r.data()); return r; }
std::string pbkdf2(const std::string& k, const std::string& sal, int vueltas, size_t n) {
    std::string r(n, 0);
    CCKeyDerivationPBKDF(kCCPBKDF2, k.data(), k.size(), (const uint8_t*)sal.data(), sal.size(), kCCPRFHmacAlgSHA256, (unsigned)vueltas, (uint8_t*)r.data(), n);
    return r;
}
std::string aes256ctr(const std::string& k, const std::string& iv, const std::string& d) {
    CCCryptorRef c = nullptr;
    std::string r(d.size(), 0);
    size_t n = 0;
    if (k.size() != 32 || iv.size() != 16 || CCCryptorCreateWithMode(kCCEncrypt, kCCModeCTR, kCCAlgorithmAES, ccNoPadding, iv.data(), k.data(), 32, nullptr, 0, 0, kCCModeOptionCTR_BE, &c)) return "";
    CCCryptorUpdate(c, d.data(), d.size(), r.data(), r.size(), &n);
    CCCryptorRelease(c);
    return r;
}
bool firma_ok(const std::string& k, const std::string& d, const std::string& der) { @autoreleasepool {
    if (k.size() != 65 || k[0] != 4) return false;
    NSData *dk = [NSData dataWithBytes:k.data() length:65], *dd = [NSData dataWithBytes:d.data() length:d.size()], *ds = [NSData dataWithBytes:der.data() length:der.size()];
    SecKeyRef q = SecKeyCreateWithData((__bridge CFDataRef)dk, (__bridge CFDictionaryRef)@{(id)kSecAttrKeyType: (id)kSecAttrKeyTypeECSECPrimeRandom, (id)kSecAttrKeyClass: (id)kSecAttrKeyClassPublic}, nullptr);
    if (!q) return false;
    const bool ok = SecKeyVerifySignature(q, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, (__bridge CFDataRef)dd, (__bridge CFDataRef)ds, nullptr);
    CFRelease(q);
    return ok;
} }
std::string al_azar(size_t n) { std::string r(n, 0); arc4random_buf(r.data(), n); return r; }
