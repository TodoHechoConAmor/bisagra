#import "trato.h"
#import <CommonCrypto/CommonCrypto.h>
#import <Security/Security.h>
#include <cstdlib>

#ifndef PLAZO
#define PLAZO 600
#endif
static const long kPlazo = PLAZO, kMargen = PLAZO / 20;       // segundos; el margen: lo que tarda el buzón en guardar un mensaje
static NSString* const kAlfabeto = @"ABCDEFGHJKMNPQRSTUVWXYZ23456789";
static NSString* server() {
    const char* s = std::getenv("BISAGRA_BUZON");
    return s && *s ? @(s) : @"https://ntfy.sh";
}
static NSString* hex(const uint8_t* p, size_t n) {
    NSMutableString* s = [NSMutableString new];
    for (size_t i = 0; i < n; ++i) [s appendFormat:@"%02x", p[i]];
    return s;
}
static NSString* b64(const Pk& k) { return [[NSData dataWithBytes:k.data() length:k.size()] base64EncodedStringWithOptions:0]; }
static bool unb64(id s, Pk& k) {
    NSData* d = [s isKindOfClass:NSString.class] ? [[NSData alloc] initWithBase64EncodedString:s options:0] : nil;
    if (d.length != k.size()) return false;
    memcpy(k.data(), d.bytes, k.size());
    return true;
}
static NSString* str(id x, NSUInteger max) { return [x isKindOfClass:NSString.class] && [x length] <= max ? x : nil; }
static long num(id x) { return [x isKindOfClass:NSNumber.class] ? [x longValue] : -1; }

@interface Trato () <NSURLSessionDataDelegate>
@end
@implementation Trato {
    uint8_t _enc[32], _mac[32];
    NSString *_topic, *_me, *_name, *_game, *_dir, *_peer;
    NSURLSession* _net;
    NSURLSessionDataTask* _stream;
    NSMutableData* _buf;
    NSMutableSet<NSString*>* _seen;
    NSTimer* _tick;
    Pk _mineP, _theirsP;
    long _mineN, _theirsN;                          // números de oferta; 0: ninguna
    NSString* _pairMine;                            // la pareja que he aceptado
    NSMutableDictionary<NSString*, NSNumber*>* _theirYes;   // las que ha aceptado el otro -> hora del servidor
    long _yesTime, _nextYes, _yesWait, _lastRx, _lastTry, _lastPoll, _wait;
    bool _sendingYes, _checking, _stopped;
}
+ (NSString*)newCode {
    NSMutableString* s = [NSMutableString new];
    for (int i = 0; i < 10; ++i) { if (i == 5) [s appendString:@"-"]; [s appendFormat:@"%C", [kAlfabeto characterAtIndex:arc4random_uniform((uint32_t)kAlfabeto.length)]]; }
    return s;
}
+ (NSString*)cleanCode:(NSString*)in {
    NSMutableString* s = [NSMutableString new];
    NSString* u = in.uppercaseString;
    for (NSUInteger i = 0; i < u.length; ++i) {
        const unichar c = [u characterAtIndex:i];
        if (c == '-' || c == ' ' || c == '\n' || c == '\t') continue;
        if ([kAlfabeto rangeOfString:[NSString stringWithCharacters:&c length:1]].location == NSNotFound) return nil;
        [s appendFormat:@"%C", c];
    }
    if (s.length != 10) return nil;
    [s insertString:@"-" atIndex:5];
    return s;
}
+ (NSString*)file:(NSString*)dir { return [dir stringByAppendingPathComponent:@"intercambio.json"]; }
+ (Trato*)pendingIn:(NSString*)dir {
    NSData* d = [NSData dataWithContentsOfFile:[self file:dir]];
    NSDictionary* j = d ? [NSJSONSerialization JSONObjectWithData:d options:0 error:nil] : nil;
    if (![j isKindOfClass:NSDictionary.class]) return nil;
    NSString *code = [self cleanCode:str(j[@"codigo"], 20) ?: @""], *me = str(j[@"yo"], 40), *peer = str(j[@"otro"], 40), *pair = str(j[@"pareja"], 80);
    Trato* t = code && me && peer && pair ? [[Trato alloc] initWithCode:code name:str(j[@"nombre"], 40) ?: @"" game:str(j[@"juego"], 40) ?: @"" dir:dir] : nil;
    if (!t || !unb64(j[@"doy"], t->_mineP) || !unb64(j[@"recibo"], t->_theirsP)) return nil;
    t->_me = me; t->_peer = peer; t->_pairMine = pair;
    t->_mineN = num(j[@"nDoy"]); t->_theirsN = num(j[@"nRecibo"]);
    t->_peerName = str(j[@"nombreOtro"], 40) ?: @"";
    t->_fase = TratoAceptado; t->_resumed = true;
    if (t->_mineN < 1 || t->_theirsN < 1 || ![t.pair isEqual:pair]) return nil;
    return t;
}
- (instancetype)initWithCode:(NSString*)code name:(NSString*)name game:(NSString*)game dir:(NSString*)dir {
    self = [super init];
    _code = code; _name = name; _game = game; _dir = dir;
    uint8_t k[80], id[8];
    const char* c = code.UTF8String;
    static const char salt[] = "boundless-black-2/intercambio/1";
    CCKeyDerivationPBKDF(kCCPBKDF2, c, strlen(c), (const uint8_t*)salt, sizeof salt - 1, kCCPRFHmacAlgSHA256, 200000, k, sizeof k);
    memcpy(_enc, k, 32); memcpy(_mac, k + 32, 32);
    _topic = [@"bb2-" stringByAppendingString:hex(k + 64, 16)];
    arc4random_buf(id, sizeof id);
    _me = hex(id, sizeof id);
    _seen = [NSMutableSet new];
    _theirYes = [NSMutableDictionary new];
    return self;
}
- (const Pk*)mine { return _mineN ? &_mineP : nullptr; }
- (const Pk*)theirs { return _theirsN ? &_theirsP : nullptr; }
- (NSString*)pair {
    if (!_mineN || !_theirsN || !_peer) return nil;
    NSString *a = [NSString stringWithFormat:@"%@|%ld|%@", _me, _mineN, b64(_mineP)], *b = [NSString stringWithFormat:@"%@|%ld|%@", _peer, _theirsN, b64(_theirsP)];
    if ([_me compare:_peer] == NSOrderedDescending) { NSString* t = a; a = b; b = t; }
    NSData* d = [[NSString stringWithFormat:@"%@|%@", a, b] dataUsingEncoding:NSUTF8StringEncoding];
    uint8_t h[32];
    CC_SHA256(d.bytes, (CC_LONG)d.length, h);
    return hex(h, 32);
}
- (void)tell { if (self.changed) self.changed(); }

// ---- el cifrado: iv | AES-256-CTR | HMAC-SHA256 ----
- (NSString*)seal:(NSDictionary*)j {
    NSData* p = [NSJSONSerialization dataWithJSONObject:j options:0 error:nil];
    NSMutableData* o = [NSMutableData dataWithLength:16 + p.length + 32];
    uint8_t* b = (uint8_t*)o.mutableBytes;
    arc4random_buf(b, 16);
    CCCryptorRef c;
    size_t n = 0;
    CCCryptorCreateWithMode(kCCEncrypt, kCCModeCTR, kCCAlgorithmAES, ccNoPadding, b, _enc, 32, nullptr, 0, 0, 0, &c);
    CCCryptorUpdate(c, p.bytes, p.length, b + 16, p.length, &n);
    CCCryptorRelease(c);
    CCHmac(kCCHmacAlgSHA256, _mac, 32, b, 16 + p.length, b + 16 + p.length);
    return [o base64EncodedStringWithOptions:0];
}
- (NSDictionary*)unseal:(NSString*)s {
    NSData* d = s ? [[NSData alloc] initWithBase64EncodedString:s options:0] : nil;
    if (d.length < 49) return nil;
    const uint8_t* b = (const uint8_t*)d.bytes;
    const size_t n = d.length - 48;
    uint8_t h[32], bad = 0;
    CCHmac(kCCHmacAlgSHA256, _mac, 32, b, 16 + n, h);
    for (int i = 0; i < 32; ++i) bad |= h[i] ^ b[16 + n + i];
    if (bad) return nil;
    NSMutableData* p = [NSMutableData dataWithLength:n];
    CCCryptorRef c;
    size_t m = 0;
    CCCryptorCreateWithMode(kCCDecrypt, kCCModeCTR, kCCAlgorithmAES, ccNoPadding, b, _enc, 32, nullptr, 0, 0, 0, &c);
    CCCryptorUpdate(c, b + 16, n, p.mutableBytes, n, &m);
    CCCryptorRelease(c);
    id j = [NSJSONSerialization JSONObjectWithData:p options:0 error:nil];
    return [j isKindOfClass:NSDictionary.class] ? j : nil;
}

// ---- el buzón ----
- (void)start {
    NSURLSessionConfiguration* c = NSURLSessionConfiguration.ephemeralSessionConfiguration;
    c.timeoutIntervalForRequest = 100;              // el servidor da señales cada 45 s
    c.timeoutIntervalForResource = 86400;
    c.HTTPAdditionalHeaders = @{@"User-Agent": @"intercambio/1"};
    _net = [NSURLSession sessionWithConfiguration:c delegate:self delegateQueue:NSOperationQueue.mainQueue];
    [self listen];
    if (_fase == TratoAceptado) [self sendYes]; else [self hello];
    __weak Trato* w = self;
    _tick = [NSTimer timerWithTimeInterval:1 repeats:YES block:^(NSTimer* t) { [w tick]; }];
    [NSRunLoop.mainRunLoop addTimer:_tick forMode:NSRunLoopCommonModes];
}
- (NSURL*)url:(NSString*)tail { return [NSURL URLWithString:[NSString stringWithFormat:@"%@/%@%@", server(), _topic, tail]]; }
- (void)listen {
    [_stream cancel];
    _buf = [NSMutableData new];
    _lastTry = time(nullptr);
    _stream = [_net dataTaskWithURL:[self url:@"/json?since=all"]];
    [_stream resume];
}
- (void)post:(NSDictionary*)body then:(void (^)(long time))done {      // time 0: no ha llegado, o no se sabe
    if (_stopped) return;
    NSMutableDictionary* j = [body mutableCopy];
    j[@"v"] = @1; j[@"de"] = _me;
    NSMutableURLRequest* r = [NSMutableURLRequest requestWithURL:[self url:@""]];
    r.HTTPMethod = @"POST";
    r.timeoutInterval = 15;
    [r setValue:@"no" forHTTPHeaderField:@"Firebase"];
    r.HTTPBody = [[self seal:j] dataUsingEncoding:NSUTF8StringEncoding];
    [[_net dataTaskWithRequest:r completionHandler:^(NSData* d, NSURLResponse* resp, NSError* e) {
        long t = 0;
        if (!e && ((NSHTTPURLResponse*)resp).statusCode == 200) {
            id a = [NSJSONSerialization JSONObjectWithData:d options:0 error:nil];
            if ([a isKindOfClass:NSDictionary.class]) t = MAX(0, num(a[@"time"]));
        }
        if (done) done(t);
    }] resume];
}
// Lo último que se dice: se insiste unas veces aunque el trato ya esté cerrado, o el otro esperaría en vano.
static void insist(NSURLRequest*, int, int);
- (void)last:(NSDictionary*)body {
    NSMutableDictionary* j = [body mutableCopy];
    j[@"v"] = @1; j[@"de"] = _me;
    NSMutableURLRequest* r = [NSMutableURLRequest requestWithURL:[self url:@""]];
    r.HTTPMethod = @"POST";
    r.timeoutInterval = 15;
    [r setValue:@"no" forHTTPHeaderField:@"Firebase"];
    [r setValue:@"intercambio/1" forHTTPHeaderField:@"User-Agent"];
    r.HTTPBody = [[self seal:j] dataUsingEncoding:NSUTF8StringEncoding];
    insist(r, 6, 2);
}
static void insist(NSURLRequest* r, int left, int secs) {
    [[NSURLSession.sharedSession dataTaskWithRequest:r completionHandler:^(NSData* d, NSURLResponse* resp, NSError* e) {
        if ((!e && ((NSHTTPURLResponse*)resp).statusCode == 200) || left <= 1) return;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)secs * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ insist(r, left - 1, secs * 2); });
    }] resume];
}
- (void)retry:(NSDictionary*)j after:(int)secs while:(bool (^)(void))still {    // hasta que llegue o deje de hacer falta
    __weak Trato* w = self;
    [self post:j then:^(long t) {
        Trato* s = w;
        if (t || !s || s->_stopped || !still()) return;
        // cada vez más despacio: el buzón limita las peticiones de cada conexión
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)secs * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ Trato* q = w; if (q && !q->_stopped && still()) [q retry:j after:MIN(30, secs * 2) while:still]; });
    }];
}
- (NSDictionary*)hola { return @{@"t": @"hola", @"nombre": _name, @"juego": _game}; }
- (void)hello { [self retry:self.hola after:3 while:^{ return true; }]; }
- (void)sendOffer {
    const long n = _mineN;
    __weak Trato* w = self;
    if (n) [self retry:@{@"t": @"oferta", @"n": @(n), @"pk": b64(_mineP)} after:3 while:^{ Trato* s = w; return s && s->_mineN == n; }];
}
- (void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)t didReceiveResponse:(NSURLResponse*)r completionHandler:(void (^)(NSURLSessionResponseDisposition))h {
    const bool ok = ((NSHTTPURLResponse*)r).statusCode == 200;
    if (t == _stream && ok != _online) { _online = ok; [self tell]; }
    h(ok ? NSURLSessionResponseAllow : NSURLSessionResponseCancel);
}
- (void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)t didReceiveData:(NSData*)d {
    if (t != _stream || _stopped) return;
    _lastRx = time(nullptr);
    _wait = 0;
    [_buf appendData:d];
    if (_buf.length > 1 << 20) { [self listen]; return; }
    for (;;) {
        const char* b = (const char*)_buf.bytes;
        const char* e = _buf.length ? (const char*)memchr(b, '\n', _buf.length) : nullptr;
        if (!e) break;
        NSData* line = [NSData dataWithBytes:b length:(NSUInteger)(e - b)];
        [_buf replaceBytesInRange:NSMakeRange(0, (NSUInteger)(e - b) + 1) withBytes:nullptr length:0];
        [self line:line];
        if (_stopped) return;
    }
}
- (void)URLSession:(NSURLSession*)s task:(NSURLSessionTask*)t didCompleteWithError:(NSError*)e {
    if (t != _stream || _stopped) return;
    _stream = nil;
    if (_online) { _online = false; [self tell]; }
}
- (void)line:(NSData*)d {
    NSDictionary* m = d.length ? [NSJSONSerialization JSONObjectWithData:d options:0 error:nil] : nil;
    if (![m isKindOfClass:NSDictionary.class] || ![m[@"event"] isEqual:@"message"]) return;
    NSString* id = str(m[@"id"], 64);
    const long t = num(m[@"time"]);
    if (!id || t <= 0 || [_seen containsObject:id]) return;
    [_seen addObject:id];
    NSDictionary* j = [self unseal:str(m[@"message"], 8192)];
    if (j) [self got:j at:t];
}

// ---- lo que dice el otro ----
- (void)got:(NSDictionary*)j at:(long)t {
    NSString *from = str(j[@"de"], 40), *kind = str(j[@"t"], 20);
    if (!from || !kind || _fase == TratoHecho || _fase == TratoFin) return;
    if ([from isEqual:_me]) {
        if ([kind isEqual:@"acepto"] && [j[@"pareja"] isEqual:_pairMine] && (!_yesTime || t < _yesTime)) { _yesTime = t; [self judge]; }
        return;
    }
    if (num(j[@"v"]) != 1) { if (_fase != TratoAceptado) [self last:self.hola]; [self end:@"La otra persona tiene otra versión de la aplicación. Actualizad las dos."]; return; }
    if ([kind isEqual:@"hola"]) {
        if (_peer) {
            if (![from isEqual:_peer] && !_resumed) NSLog(@"intercambio: hay alguien más con el mismo código");
            return;
        }
        if (![str(j[@"juego"], 40) isEqual:_game]) { [self last:self.hola]; [self end:@"La otra persona juega con otra versión del juego, y los Pokémon no serían compatibles."]; return; }
        _peer = from;
        _peerName = str(j[@"nombre"], 40) ?: @"";
        _fase = TratoJuntos;
        [self hello];                               // (por si se conectó antes de que el buzón guardara el mío)
        [self sendOffer];
        [self tell];
        [self poll:nil];
        return;
    }
    if (!_peer || ![from isEqual:_peer]) return;
    if ([kind isEqual:@"oferta"]) {
        const long n = num(j[@"n"]);
        Pk k;
        std::string why;
        if (n <= _theirsN || n > 1000000 || !unb64(j[@"pk"], k)) return;
        if (!pk_tradable(k, why)) { if (_fase != TratoAceptado) [self last:@{@"t": @"adios"}]; [self end:@"La otra persona ha ofrecido un Pokémon con datos no válidos."]; return; }
        if (_pairMine) [self unlock];               // con una oferta nueva, nunca aceptará la anterior
        _theirsP = k; _theirsN = n;
        [self tell];
    } else if ([kind isEqual:@"acepto"]) {
        NSString* p = str(j[@"pareja"], 80);
        if (!p) return;
        if (!_theirYes[p] || t < _theirYes[p].longValue) _theirYes[p] = @(t);
        [self judge];
        [self tell];
    } else if ([kind isEqual:@"adios"]) {
        _peerLeft = true;
        if (_pairMine) [self unlock];
        [self end:@"La otra persona ha cerrado el intercambio. No ha cambiado nada."];
    }
}
- (void)judge {
    NSNumber* y = _pairMine ? _theirYes[_pairMine] : nil;
    if (!y || !_yesTime || _fase != TratoAceptado) return;
    if (labs(y.longValue - _yesTime) <= kPlazo) { _fase = TratoHecho; [self tell]; }
    else [self expire];
}
- (void)unlock {                                    // la pareja aceptada ya no puede cumplirse
    [NSFileManager.defaultManager removeItemAtPath:[Trato file:_dir] error:nil];
    _pairMine = nil; _yesTime = 0;
    _fase = TratoJuntos;
}
- (void)expire {
    [self unlock];
    [self end:@"Han pasado 10 minutos sin que la otra persona aceptara. No ha cambiado nada."];
}
- (void)end:(NSString*)why {
    if (_fase == TratoAceptado) return;             // (lo aceptado solo se resuelve por las reglas de arriba)
    _error = why;
    _fase = TratoFin;
    [self drop];
    [self tell];
}

// ---- lo que hago yo ----
- (void)offer:(const Pk&)k {
    if (_fase != TratoBusca && _fase != TratoJuntos) return;
    _mineP = k;
    ++_mineN;
    [self sendOffer];
    [self tell];
}
- (bool)accept:(NSString*)pair {
    if (_fase != TratoJuntos || !pair || ![pair isEqual:self.pair]) return false;
    NSDictionary* j = @{@"codigo": _code, @"yo": _me, @"otro": _peer, @"nombre": _name, @"nombreOtro": _peerName, @"juego": _game, @"pareja": pair,
                        @"doy": b64(_mineP), @"recibo": b64(_theirsP), @"nDoy": @(_mineN), @"nRecibo": @(_theirsN)};
    if (![[NSJSONSerialization dataWithJSONObject:j options:0 error:nil] writeToFile:[Trato file:_dir] options:NSDataWritingAtomic error:nil]) return false;
    _pairMine = pair;
    _yesTime = _yesWait = 0;
    _nextYes = time(nullptr) + 3;
    _fase = TratoAceptado;
    [self sendYes];
    [self tell];
    return true;
}
- (void)sendYes {                                   // (repetirlo no hace daño: cuenta la hora del primero)
    if (_sendingYes || !_pairMine) return;
    _sendingYes = true;
    NSString* p = _pairMine;
    auto send = ^{
        [self post:@{@"t": @"acepto", @"pareja": p} then:^(long t) {
            self->_sendingYes = false;
            if (t && [p isEqual:self->_pairMine] && (!self->_yesTime || t < self->_yesTime)) { self->_yesTime = t; [self judge]; [self tell]; }
        }];
    };
    if (!_resumed) { send(); return; }
    // retomado: antes, lo que ya haya en el buzón (quizá esté mi «acepto», o el trato ya hecho o roto)
    [self poll:^(bool ok, long now) {
        if (ok && !self->_yesTime && [p isEqual:self->_pairMine] && self->_fase == TratoAceptado) { send(); return; }
        self->_sendingYes = false;
    }];
}
// Todo lo guardado en el buzón, y la hora del servidor.
- (void)poll:(void (^)(bool ok, long now))done {
    NSMutableURLRequest* r = [NSMutableURLRequest requestWithURL:[self url:@"/json?since=all&poll=1"]];
    r.timeoutInterval = 15;
    _lastPoll = time(nullptr);
    __weak Trato* w = self;
    [[_net dataTaskWithRequest:r completionHandler:^(NSData* d, NSURLResponse* resp, NSError* e) {
        Trato* s = w;
        if (!s || s->_stopped) return;
        NSHTTPURLResponse* h = (NSHTTPURLResponse*)resp;
        const bool ok = !e && h.statusCode == 200;
        long now = 0;
        if (ok) {
            NSDateFormatter* f = [NSDateFormatter new];
            f.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
            f.dateFormat = @"EEE, dd MMM yyyy HH:mm:ss zzz";
            now = (long)[f dateFromString:[h valueForHTTPHeaderField:@"Date"] ?: @""].timeIntervalSince1970;
            const char *b = (const char*)d.bytes, *end = b + d.length;
            while (b < end) {
                const char* n = (const char*)memchr(b, '\n', (size_t)(end - b));
                if (!n) n = end;
                [s line:[NSData dataWithBytes:b length:(NSUInteger)(n - b)]];
                b = n + 1;
            }
        }
        if (done) done(ok, now);
    }] resume];
}
- (void)tick {
    const long now = time(nullptr);
    if (_stopped) return;
    if (!_stream && now - _lastTry >= _wait) { _wait = MIN(30, _wait * 2 + 2); [self listen]; }
    if (_fase == TratoHecho || _fase == TratoFin) return;
    if (_fase == TratoAceptado && !_yesTime && now >= _nextYes) { _nextYes = now + (_yesWait = MIN(30, _yesWait * 2 + 3)); [self sendYes]; }
    // de vez en cuando, repaso: un mensaje puede llegar al buzón justo entre la conexión y su guardado
    if (now - _lastPoll < (_fase == TratoAceptado ? 20 : 45)) return;
    [self poll:^(bool ok, long t) {
        if (ok && t && self->_fase == TratoAceptado && self->_yesTime && t > self->_yesTime + kPlazo + kMargen) [self expire];
    }];
}
- (void)settled { [NSFileManager.defaultManager removeItemAtPath:[Trato file:_dir] error:nil]; }
- (void)close {
    if (_fase != TratoAceptado && _fase != TratoHecho && _fase != TratoFin && _net) [self last:@{@"t": @"adios"}];
    [self drop];
}
- (void)drop {
    _stopped = true;
    [_tick invalidate];
    [_stream cancel];
    _stream = nil;
    [_net finishTasksAndInvalidate];
}
@end
