#include "../movil/sistema.h"
#include "sha256.h"
#include "nds.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <mutex>
#include <new>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <unwind.h>

// La traducción necesita _Unwind_Resume, que el NDK pone oculto en cada biblioteca: la suya (apoyo.o) salta a este.
extern "C" __attribute__((visibility("default"), naked)) void bis_unwind_resume() { asm("b _Unwind_Resume"); }

// ---- Java ----
static jclass g_puente;
JNIEnv* jni() { return (JNIEnv*)SDL_GetAndroidJNIEnv(); }   // (enlaza el hilo que haga falta)
static jmethodID metodo(JNIEnv* e, const char* n, const char* f) {
    jmethodID m = e->GetStaticMethodID(g_puente, n, f);
    if (!m) { nds_note("java: falta %s%s", n, f); std::abort(); }
    return m;
}
static void limpia(JNIEnv* e, const char* n) { if (e->ExceptionCheck()) { nds_note("java: %s ha fallado", n); e->ExceptionDescribe(); e->ExceptionClear(); } }
static jstring js(JNIEnv* e, const std::string& s) { const std::u16string w = u16(s); return e->NewString((const jchar*)w.data(), (jsize)w.size()); }
static std::string cs(JNIEnv* e, jstring s) {
    if (!s) return "";
    std::u16string w((size_t)e->GetStringLength(s), 0);
    e->GetStringRegion(s, 0, (jsize)w.size(), (jchar*)w.data());
    return u8(w);
}
static jbyteArray jb(JNIEnv* e, const std::string& s) { jbyteArray a = e->NewByteArray((jsize)s.size()); e->SetByteArrayRegion(a, 0, (jsize)s.size(), (const jbyte*)s.data()); return a; }
static std::string cb(JNIEnv* e, jbyteArray a) {
    if (!a) return "";
    std::string s((size_t)e->GetArrayLength(a), 0);
    e->GetByteArrayRegion(a, 0, (jsize)s.size(), (jbyte*)s.data());
    return s;
}
struct Marco { JNIEnv* e; Marco(JNIEnv* x) : e(x) { e->PushLocalFrame(32); } ~Marco() { e->PopLocalFrame(nullptr); } };
void java(const char* n) { JNIEnv* e = jni(); e->CallStaticVoidMethod(g_puente, metodo(e, n, "()V")); limpia(e, n); }
void java(const char* n, const std::string& a) { JNIEnv* e = jni(); Marco m(e); e->CallStaticVoidMethod(g_puente, metodo(e, n, "(Ljava/lang/String;)V"), js(e, a)); limpia(e, n); }
void java(const char* n, const std::string& a, const std::string& b) {
    JNIEnv* e = jni(); Marco m(e);
    e->CallStaticVoidMethod(g_puente, metodo(e, n, "(Ljava/lang/String;Ljava/lang/String;)V"), js(e, a), js(e, b)); limpia(e, n);
}
std::string java_dato(const char* n) {
    JNIEnv* e = jni(); Marco m(e);
    jstring s = (jstring)e->CallStaticObjectMethod(g_puente, metodo(e, n, "()Ljava/lang/String;"));
    limpia(e, n);
    return cs(e, s);
}

int aviso(const std::string& titulo, const std::string& texto, const std::vector<std::string>& botones, const std::vector<uint8_t>& icono) {
    if (g_cerrando) return -1;
    const int id = pide();
    {
        JNIEnv* e = jni(); Marco m(e);
        jobjectArray b = e->NewObjectArray((jsize)botones.size(), e->FindClass("java/lang/String"), nullptr);
        for (size_t i = 0; i < botones.size(); ++i) e->SetObjectArrayElement(b, (jsize)i, js(e, botones[i]));
        e->CallStaticVoidMethod(g_puente, metodo(e, "aviso", "(ILjava/lang/String;Ljava/lang/String;[Ljava/lang/String;[B)V"), id, js(e, titulo), js(e, texto), b,
                                icono.empty() ? nullptr : jb(e, std::string(icono.begin(), icono.end())));
        limpia(e, "aviso");
    }
    std::pair<int, std::string> r;
    return espera(id, r) ? r.first : -1;
}
std::string pregunta(const char* n, const std::string& a) {
    if (g_cerrando) return "";
    const int id = pide();
    { JNIEnv* e = jni(); Marco m(e); e->CallStaticVoidMethod(g_puente, metodo(e, n, "(ILjava/lang/String;)V"), id, js(e, a)); limpia(e, n); }
    std::pair<int, std::string> r;
    return espera(id, r) ? r.second : "";
}

// ---- archivos ----
std::string casa() { const char* p = SDL_GetAndroidInternalStoragePath(); return p ? p : ""; }
// ---- red (HttpsURLConnection, en Puente.java) ----
struct Viaje { HttpP t; std::function<void(Respuesta)> fin; std::function<void(int)> cabeza; std::function<void(std::string)> llega; };
static std::mutex g_red;
static std::map<int, Viaje> g_viajes;
static int g_viaje;
HttpP http(Peticion p, std::function<void(Respuesta)> fin, std::function<void(int)> cabeza, std::function<void(std::string)> llega) {
    auto t = std::make_shared<Http>();
    int id;
    { std::lock_guard l(g_red); id = ++g_viaje; g_viajes[id] = {t, fin, cabeza, llega}; }
    JNIEnv* e = jni(); Marco m(e);
    jobjectArray h = e->NewObjectArray((jsize)p.cabeceras.size() * 2, e->FindClass("java/lang/String"), nullptr);
    for (size_t i = 0; i < p.cabeceras.size(); ++i) { e->SetObjectArrayElement(h, (jsize)i * 2, js(e, p.cabeceras[i].first)); e->SetObjectArrayElement(h, (jsize)i * 2 + 1, js(e, p.cabeceras[i].second)); }
    e->CallStaticVoidMethod(g_puente, metodo(e, "http", "(ILjava/lang/String;Ljava/lang/String;[B[Ljava/lang/String;IJLjava/lang/String;Z)V"), id, js(e, p.metodo), js(e, p.url),
                            p.cuerpo.empty() ? nullptr : jb(e, p.cuerpo), h, p.segundos, (jlong)p.tope, js(e, p.archivo), (jboolean)!!llega);
    limpia(e, "http");
    return t;
}
static Viaje viaje(int id, bool fuera) {
    std::lock_guard l(g_red);
    auto i = g_viajes.find(id);
    if (i == g_viajes.end()) return {};
    Viaje v = i->second;
    if (fuera) g_viajes.erase(i);
    return v;
}

// ---- lo que llama Java ----
#define NATIVO(r, n) extern "C" JNIEXPORT r JNICALL Java_app_bisagra_Puente_##n
NATIVO(void, inicia)(JNIEnv* e, jclass c) { if (!g_puente) g_puente = (jclass)e->NewGlobalRef(c); }
NATIVO(void, orden)(JNIEnv* e, jclass, jstring q, jstring d) { en_principal([a = cs(e, q), b = cs(e, d)] { orden(a, b); }); }
NATIVO(void, dicho)(JNIEnv* e, jclass, jint id, jint v, jstring s) { dicho(id, v, cs(e, s)); }
NATIVO(void, cabeza)(JNIEnv*, jclass, jint id, jint st) { Viaje v = viaje(id, false); if (v.cabeza) en_principal([v, st] { if (!v.t->stop) v.cabeza(st); }); }
NATIVO(jboolean, llega)(JNIEnv* e, jclass, jint id, jbyteArray b, jlong total) {      // false: ya no interesa
    Viaje v = viaje(id, false);
    if (!v.t || v.t->stop) return false;
    v.t->recibido = total;
    if (v.llega && b) en_principal([v, d = cb(e, b)] { if (!v.t->stop) v.llega(d); });
    return true;
}
NATIVO(void, fin)(JNIEnv* e, jclass, jint id, jint st, jbyteArray b, jstring fecha) {
    Viaje v = viaje(id, true);
    if (!v.t) return;
    Respuesta r;
    r.estado = st; r.cuerpo = cb(e, b); r.fecha = cs(e, fecha);
    en_principal([v, r] { if (!v.t->stop && v.fin) v.fin(r); });
}

// ---- cifrado ----
static const uint32_t K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static uint32_t rr(uint32_t x, int n) { return x >> n | x << (32 - n); }
static void bloque(uint32_t* h, const uint8_t* p) {
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; ++i) { uint32_t v; std::memcpy(&v, p + 4 * i, 4); w[i] = __builtin_bswap32(v); }
    for (int i = 16; i < 64; ++i) w[i] = w[i - 16] + w[i - 7] + (rr(w[i - 15], 7) ^ rr(w[i - 15], 18) ^ w[i - 15] >> 3) + (rr(w[i - 2], 17) ^ rr(w[i - 2], 19) ^ w[i - 2] >> 10);
    std::memcpy(s, h, 32);
    for (int i = 0; i < 64; ++i) {
        const uint32_t a = s[7] + (rr(s[4], 6) ^ rr(s[4], 11) ^ rr(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
        const uint32_t b = (rr(s[0], 2) ^ rr(s[0], 13) ^ rr(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + a; s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = a + b;
    }
    for (int i = 0; i < 8; ++i) h[i] += s[i];
}
void CC_SHA256_Init(CC_SHA256_CTX* c) { static const uint32_t i[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}; std::memcpy(c->h, i, 32); c->n = 0; }
void CC_SHA256_Update(CC_SHA256_CTX* c, const void* v, size_t n) {
    const uint8_t* p = (const uint8_t*)v;
    while (n) {
        const size_t at = c->n % 64, k = std::min(n, 64 - at);
        if (!at && n >= 64) { bloque(c->h, p); c->n += 64; p += 64; n -= 64; continue; }
        std::memcpy(c->b + at, p, k);
        c->n += k; p += k; n -= k;
        if (c->n % 64 == 0) bloque(c->h, c->b);
    }
}
void CC_SHA256_Final(unsigned char* o, CC_SHA256_CTX* c) {
    const uint64_t bits = __builtin_bswap64(c->n * 8);
    static const uint8_t pad[64] = {0x80};
    CC_SHA256_Update(c, pad, 1 + (119 - c->n % 64) % 64);
    CC_SHA256_Update(c, &bits, 8);
    for (int i = 0; i < 8; ++i) { const uint32_t v = __builtin_bswap32(c->h[i]); std::memcpy(o + 4 * i, &v, 4); }
}
Resumen::Resumen(bool sha1) : h(new CC_SHA256_CTX), len(32) { if (sha1) std::abort(); CC_SHA256_Init((CC_SHA256_CTX*)h); }    // (el SHA-1 del juego lo hace Java)
Resumen::~Resumen() { delete (CC_SHA256_CTX*)h; }
void Resumen::mas(const void* p, size_t n) { CC_SHA256_Update((CC_SHA256_CTX*)h, p, n); }
std::string Resumen::fin() { std::string r(len, 0); CC_SHA256_Final((unsigned char*)r.data(), (CC_SHA256_CTX*)h); return r; }
std::string sha256(const std::string& d) { Resumen r; r.mas(d.data(), d.size()); return r.fin(); }
struct Hmac {                                               // con la clave ya preparada: pbkdf2 lo repite 200 000 veces
    CC_SHA256_CTX a, b;
    explicit Hmac(std::string k) {
        if (k.size() > 64) k = sha256(k);
        k.resize(64, 0);
        std::string i = k, o = k;
        for (char& c : i) c ^= 0x36;
        for (char& c : o) c ^= 0x5C;
        CC_SHA256_Init(&a); CC_SHA256_Update(&a, i.data(), 64);
        CC_SHA256_Init(&b); CC_SHA256_Update(&b, o.data(), 64);
    }
    void de(const void* p, size_t n, unsigned char* r) const { CC_SHA256_CTX x = a, y = b; CC_SHA256_Update(&x, p, n); CC_SHA256_Final(r, &x); CC_SHA256_Update(&y, r, 32); CC_SHA256_Final(r, &y); }
};
std::string hmac256(const std::string& k, const std::string& d) { std::string r(32, 0); Hmac(k).de(d.data(), d.size(), (unsigned char*)r.data()); return r; }
std::string pbkdf2(const std::string& k, const std::string& sal, int vueltas, size_t n) {
    const Hmac h(k);
    std::string r;
    for (uint32_t i = 1; r.size() < n; ++i) {
        const uint32_t be = __builtin_bswap32(i);
        const std::string s = sal + std::string((const char*)&be, 4);
        unsigned char u[32], t[32];
        h.de(s.data(), s.size(), u);
        std::memcpy(t, u, 32);
        for (int v = 1; v < vueltas; ++v) { h.de(u, 32, u); for (int j = 0; j < 32; ++j) t[j] ^= u[j]; }
        r.append((const char*)t, 32);
    }
    r.resize(n);
    return r;
}
std::string aes256ctr(const std::string& k, const std::string& iv, const std::string& d) {
    JNIEnv* e = jni(); Marco m(e);
    jbyteArray r = (jbyteArray)e->CallStaticObjectMethod(g_puente, metodo(e, "aes", "([B[B[B)[B"), jb(e, k), jb(e, iv), jb(e, d));
    limpia(e, "aes");
    return cb(e, r);
}
bool firma_ok(const std::string& k, const std::string& d, const std::string& der) {
    if (k.size() != 65 || k[0] != 4) return false;
    JNIEnv* e = jni(); Marco m(e);
    const bool ok = e->CallStaticBooleanMethod(g_puente, metodo(e, "firma", "([B[B[B)Z"), jb(e, k), jb(e, d), jb(e, der));
    if (e->ExceptionCheck()) { limpia(e, "firma"); return false; }
    return ok;
}
std::string al_azar(size_t n) { std::string r(n, 0); arc4random_buf(r.data(), n); return r; }
