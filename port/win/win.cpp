#include "win.h"
#include "sha256.h"
#include <bcrypt.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>
#include <cmath>
#include <cstdio>
#include <deque>
#include <mutex>
#include <thread>
namespace fs = std::filesystem;

std::wstring W(const std::string& s) {
    std::wstring r((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), (int)r.size());
    return r;
}
std::string U(const std::wstring& s) {
    std::string r((size_t)WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), (int)r.size(), nullptr, nullptr);
    return r;
}

// El «rename» de Windows no sustituye al que haya, y falla si el antivirus está mirando el archivo: este sí, e insiste.
extern "C" int rename(const char* a, const char* b) {
    const std::wstring x = W(a), y = W(b);
    for (int i = 0;; ++i) {
        if (MoveFileExW(x.c_str(), y.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 0;
        const DWORD e = GetLastError();
        if ((e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION) || i == 20) return -1;
        Sleep(50);
    }
}

// ---- el hilo principal ----
static HWND g_buzon;
static std::mutex g_m;
static std::deque<std::function<void()>> g_cola;
static std::map<int, std::pair<bool, std::function<void()>>> g_relojes;
static LRESULT CALLBACK buzon_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_APP) {
        std::function<void()> f;
        { std::lock_guard g(g_m); if (!g_cola.empty()) { f = std::move(g_cola.front()); g_cola.pop_front(); } }
        if (f) f();
        return 0;
    }
    if (m == WM_TIMER) {
        auto i = g_relojes.find((int)w);
        if (i == g_relojes.end()) { KillTimer(h, w); return 0; }
        auto f = i->second.second;                          // (una copia: puede pararse a sí mismo)
        if (!i->second.first) { KillTimer(h, w); g_relojes.erase(i); }
        f();
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void win_init() {
    if (g_buzon) return;
    WNDCLASSW c{};
    c.lpfnWndProc = buzon_proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"BisagraBuzon";
    RegisterClassW(&c);
    g_buzon = CreateWindowExW(0, c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, c.hInstance, nullptr);
    INITCOMMONCONTROLSEX i{sizeof i, ICC_STANDARD_CLASSES | ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&i);
}
void en_principal(std::function<void()> f) {
    { std::lock_guard g(g_m); g_cola.push_back(std::move(f)); }
    PostMessageW(g_buzon, WM_APP, 0, 0);
}
static int reloj(int ms, bool rep, std::function<void()> f) {
    static int n = 0;
    g_relojes[++n] = {rep, std::move(f)};
    SetTimer(g_buzon, (UINT_PTR)n, (UINT)ms, nullptr);
    return n;
}
int cada(int ms, std::function<void()> f) { return reloj(ms, true, std::move(f)); }
void despues(int ms, std::function<void()> f) { reloj(ms, false, std::move(f)); }
void para(int id) { if (g_relojes.erase(id)) KillTimer(g_buzon, (UINT_PTR)id); }

// ---- archivos ----
std::string casa() {
    static std::string s;
    if (!s.empty()) return s;
    if (const wchar_t* t = _wgetenv(L"BISAGRA_CASA"); t && *t) s = U(t);
    else {
        PWSTR p = nullptr;
        if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p) == S_OK) s = U(p) + "\\Bisagra";
        CoTaskMemFree(p);
    }
    for (char& c : s) if (c == '\\') c = '/';
    return s;
}
std::string app_dir() {
    std::wstring p(32768, 0);
    p.resize(GetModuleFileNameW(nullptr, p.data(), (DWORD)p.size()));
    return U(p.substr(0, p.find_last_of(L"\\/")));
}
std::string lee(const std::string& p) {
    std::string d;
    if (FILE* f = _wfopen(W(p).c_str(), L"rb")) {
        char b[65536];
        for (size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) d.append(b, n);
        std::fclose(f);
    }
    return d;
}
bool escribe(const std::string& p, const std::string& d) {
    const std::string t = p + ".tmp";
    FILE* f = _wfopen(W(t).c_str(), L"wb");
    if (!f) return false;
    bool ok = std::fwrite(d.data(), 1, d.size(), f) == d.size();
    if (std::fclose(f)) ok = false;
    return ok && !rename(t.c_str(), p.c_str());
}

// ---- red ----
static void pide(const Peticion& p, Http& t, Respuesta& r, const std::function<void(int)>& cabeza, const std::function<void(std::string)>& trozo) {
    static HINTERNET ses = [] {
        HINTERNET s = WinHttpOpen(L"Bisagra/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
        return s ? s : WinHttpOpen(L"Bisagra/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    }();
    struct Cierra { HINTERNET h; ~Cierra() { if (h) WinHttpCloseHandle(h); } };
    const std::wstring u = W(p.url);
    URL_COMPONENTS c{};
    c.dwStructSize = sizeof c; c.dwHostNameLength = c.dwUrlPathLength = c.dwExtraInfoLength = c.dwSchemeLength = (DWORD)-1;
    if (!ses || !WinHttpCrackUrl(u.c_str(), 0, 0, &c)) return;
    const std::wstring host(c.lpszHostName, c.dwHostNameLength);
    std::wstring path = std::wstring(c.lpszUrlPath, c.dwUrlPathLength) + std::wstring(c.lpszExtraInfo, c.dwExtraInfoLength);
    if (path.empty()) path = L"/";
    Cierra con{WinHttpConnect(ses, host.c_str(), c.nPort, 0)};
    if (!con.h) return;
    Cierra q{WinHttpOpenRequest(con.h, W(p.metodo).c_str(), path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                WINHTTP_FLAG_REFRESH | (c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0))};
    if (!q.h) return;
    const int ms = p.segundos * 1000;
    WinHttpSetTimeouts(q.h, 15000, 15000, ms, ms);
    std::wstring h;
    for (auto& x : p.cabeceras) h += W(x.first + ": " + x.second + "\r\n");
    if (!WinHttpSendRequest(q.h, h.empty() ? nullptr : h.c_str(), (DWORD)-1, p.cuerpo.empty() ? nullptr : (void*)p.cuerpo.data(), (DWORD)p.cuerpo.size(), (DWORD)p.cuerpo.size(), 0) ||
        !WinHttpReceiveResponse(q.h, nullptr)) return;
    DWORD st = 0, n = sizeof st;
    WinHttpQueryHeaders(q.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &st, &n, nullptr);
    SYSTEMTIME d; n = sizeof d;
    if (WinHttpQueryHeaders(q.h, WINHTTP_QUERY_DATE | WINHTTP_QUERY_FLAG_SYSTEMTIME, nullptr, &d, &n, nullptr)) {
        FILETIME f;
        SystemTimeToFileTime(&d, &f);
        r.fecha = std::to_string((((unsigned long long)f.dwHighDateTime << 32 | f.dwLowDateTime) - 116444736000000000ull) / 10000000);
    }
    if (cabeza) cabeza((int)st);
    FILE* f = p.archivo.empty() ? nullptr : _wfopen(W(p.archivo).c_str(), L"wb");
    if (!p.archivo.empty() && !f) { r.estado = -1; return; }
    std::string b(65536, 0);
    bool bien = true;
    size_t total = 0;
    while (!t.stop) {
        DWORD got = 0, hay = (DWORD)b.size();
        if (trozo && !WinHttpQueryDataAvailable(q.h, &hay)) { bien = false; break; }       // (espera a que llegue algo)
        if (!hay) break;
        if (!WinHttpReadData(q.h, b.data(), std::min<DWORD>(hay, (DWORD)b.size()), &got)) { bien = false; break; }
        if (!got) break;
        if (trozo) {
            if (st == 200) trozo(b.substr(0, got));
        } else if (f) {
            if (std::fwrite(b.data(), 1, got, f) != got) { bien = false; r.estado = -1; break; }
        } else r.cuerpo.append(b, 0, got);
        total += got;
        t.recibido = (long long)total;
        if (!trozo && total > p.tope) { bien = false; break; }
    }
    if (f && std::fclose(f)) { bien = false; r.estado = -1; }
    if (bien) r.estado = (int)st;
}
HttpP http(Peticion p, std::function<void(Respuesta)> fin, std::function<void(int)> cabeza, std::function<void(std::string)> llega) {
    auto t = std::make_shared<Http>();
    std::thread([=] {
        Respuesta r;
        std::function<void(int)> c;
        std::function<void(std::string)> l;
        if (cabeza) c = [=](int s) { en_principal([=] { if (!t->stop) cabeza(s); }); };
        if (llega) l = [=](std::string s) { en_principal([=] { if (!t->stop) llega(s); }); };
        pide(p, *t, r, c, l);
        en_principal([=] { if (!t->stop && fin) fin(r); });
    }).detach();
    return t;
}

// ---- cifrado ----
Resumen::Resumen(bool sha1) : h(nullptr), len(sha1 ? 20 : 32) { BCryptCreateHash(sha1 ? BCRYPT_SHA1_ALG_HANDLE : BCRYPT_SHA256_ALG_HANDLE, (BCRYPT_HASH_HANDLE*)&h, nullptr, 0, nullptr, 0, 0); }
Resumen::~Resumen() { BCryptDestroyHash(h); }
void Resumen::mas(const void* p, size_t n) { BCryptHashData(h, (PUCHAR)p, (ULONG)n, 0); }
std::string Resumen::fin() { std::string r(len, 0); BCryptFinishHash(h, (PUCHAR)r.data(), len, 0); return r; }
void CC_SHA256_Init(CC_SHA256_CTX* c) { c->r = new Resumen; }
void CC_SHA256_Update(CC_SHA256_CTX* c, const void* p, size_t n) { ((Resumen*)c->r)->mas(p, n); }
void CC_SHA256_Final(unsigned char* h, CC_SHA256_CTX* c) { Resumen* r = (Resumen*)c->r; std::memcpy(h, r->fin().data(), 32); delete r; c->r = nullptr; }
extern "C" void arc4random_buf(void* p, size_t n) { std::memcpy(p, al_azar(n).data(), n); }
std::string sha256(const std::string& d) { Resumen r; r.mas(d.data(), d.size()); return r.fin(); }
std::string hmac256(const std::string& k, const std::string& d) {
    std::string r(32, 0);
    BCryptHash(BCRYPT_HMAC_SHA256_ALG_HANDLE, (PUCHAR)k.data(), (ULONG)k.size(), (PUCHAR)d.data(), (ULONG)d.size(), (PUCHAR)r.data(), 32);
    return r;
}
std::string pbkdf2(const std::string& k, const std::string& sal, int vueltas, size_t n) {
    std::string r(n, 0);
    BCryptDeriveKeyPBKDF2(BCRYPT_HMAC_SHA256_ALG_HANDLE, (PUCHAR)k.data(), (ULONG)k.size(), (PUCHAR)sal.data(), (ULONG)sal.size(), (ULONGLONG)vueltas, (PUCHAR)r.data(), (ULONG)n, 0);
    return r;
}
std::string aes256ctr(const std::string& k, const std::string& iv, const std::string& d) {
    BCRYPT_ALG_HANDLE a = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    std::string r, ks;
    BCryptOpenAlgorithmProvider(&a, BCRYPT_AES_ALGORITHM, nullptr, 0);
    BCryptSetProperty(a, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_ECB, sizeof BCRYPT_CHAIN_MODE_ECB, 0);
    if (!BCryptGenerateSymmetricKey(a, &key, nullptr, 0, (PUCHAR)k.data(), (ULONG)k.size(), 0)) {
        std::string c = iv;
        for (size_t i = 0; i < d.size(); i += 16) {         // los contadores, cifrados, son la clave que se suma
            ks += c;
            for (int j = 15; j >= 0 && !++reinterpret_cast<unsigned char&>(c[(size_t)j]); --j) {}
        }
        ULONG n = 0;
        if (!BCryptEncrypt(key, (PUCHAR)ks.data(), (ULONG)ks.size(), nullptr, nullptr, 0, (PUCHAR)ks.data(), (ULONG)ks.size(), &n, 0)) {
            r = d;
            for (size_t i = 0; i < d.size(); ++i) r[i] ^= ks[i];
        }
        BCryptDestroyKey(key);
    }
    BCryptCloseAlgorithmProvider(a, 0);
    return r;
}
std::string al_azar(size_t n) { std::string r(n, 0); if (BCryptGenRandom(nullptr, (PUCHAR)r.data(), (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) std::abort(); return r; }
std::string hex(const std::string& d) { std::string r; char t[3]; for (unsigned char c : d) { std::snprintf(t, 3, "%02x", c); r += t; } return r; }
static const char k64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string b64(const std::string& d) {
    std::string r;
    for (size_t i = 0; i < d.size(); i += 3) {
        uint32_t v = 0;
        for (size_t j = 0; j < 3; ++j) v = v << 8 | (i + j < d.size() ? (uint8_t)d[i + j] : 0);
        for (size_t j = 0; j < 4; ++j) r += j <= d.size() - i ? k64[v >> (18 - 6 * j) & 63] : '=';
    }
    return r;
}
bool unb64(const std::string& s, std::string& d) {
    d.clear();
    if (s.empty() || s.size() % 4) return false;
    for (size_t i = 0; i < s.size(); i += 4) {
        uint32_t v = 0;
        int pad = 0;
        for (size_t j = 0; j < 4; ++j) {
            const char c = s[i + j];
            const char* p = c ? std::strchr(k64, c) : nullptr;
            if (c == '=' && i + 4 == s.size() && j >= 2) ++pad; else if (!p || pad) return false;
            v = v << 6 | (uint32_t)(p ? p - k64 : 0);
        }
        for (int j = 0; j < 3 - pad; ++j) d += (char)(v >> (16 - 8 * j));
    }
    return true;
}
bool firma_ok(const std::string& k, const std::string& d, const std::string& der) {
    if (k.size() != 65 || k[0] != 4 || d.empty() || der.size() < 8 || der[0] != 0x30 || (size_t)(uint8_t)der[1] + 2 != der.size()) return false;
    std::string rs;
    size_t at = 2;
    for (int i = 0; i < 2; ++i) {                           // dos enteros, r y s, cada uno a 32 octetos
        if (at + 2 > der.size() || der[at] != 2) return false;
        size_t n = (uint8_t)der[at + 1];
        at += 2;
        if (!n || at + n > der.size()) return false;
        std::string v = der.substr(at, n);
        at += n;
        while (v.size() > 32 && !v[0]) v.erase(0, 1);
        if (v.size() > 32) return false;
        rs += std::string(32 - v.size(), 0) + v;
    }
    if (at != der.size()) return false;
    BCRYPT_ECCKEY_BLOB b{BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32};
    std::string blob((const char*)&b, sizeof b);
    blob += k.substr(1);
    BCRYPT_ALG_HANDLE a = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = false;
    if (!BCryptOpenAlgorithmProvider(&a, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0)) {
        if (!BCryptImportKeyPair(a, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, (PUCHAR)blob.data(), (ULONG)blob.size(), 0)) {
            const std::string h = sha256(d);
            ok = BCryptVerifySignature(key, nullptr, (PUCHAR)h.data(), 32, (PUCHAR)rs.data(), 64, 0) == 0;
            BCryptDestroyKey(key);
        }
        BCryptCloseAlgorithmProvider(a, 0);
    }
    return ok;
}

// ---- JSON ----
const Json& Json::operator[](const char* k) const { static const Json nada; auto i = o.find(k); return i == o.end() ? nada : i->second; }
std::string Json::texto(size_t max) const { return tipo == Texto && W(s).size() <= max ? s : ""; }
static std::string cita(const std::string& x) {
    const std::string s = U(W(x));                          // (siempre UTF-8 válido: un Mac no lee otra cosa)
    std::string r = "\"";
    char t[8];
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { r += '\\'; r += (char)c; }
        else if (c < 32) { std::snprintf(t, sizeof t, "\\u%04x", c); r += t; }
        else r += (char)c;
    }
    return r + "\"";
}
std::string Json::dump() const {
    std::string r;
    switch (tipo) {
    case Nada: return "null";
    case Bool: return n ? "true" : "false";
    case Num: { char t[40]; std::snprintf(t, sizeof t, n == std::floor(n) && std::fabs(n) < 9e15 ? "%.0f" : "%.17g", n); return t; }
    case Texto: return cita(s);
    case Lista: for (auto& x : l) r += (r.empty() ? "" : ",") + x.dump(); return "[" + r + "]";
    case Objeto: for (auto& x : o) r += (r.empty() ? "" : ",") + cita(x.first) + ":" + x.second.dump(); return "{" + r + "}";
    }
    return r;
}
namespace {
struct Lector {
    const char *p, *e;
    void sp() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p; }
    bool lit(const char* t) { const size_t n = std::strlen(t); if ((size_t)(e - p) < n || std::memcmp(p, t, n)) return false; p += n; return true; }
    bool u4(unsigned& v) {
        if (e - p < 4) return false;
        v = 0;
        for (int i = 0; i < 4; ++i) { const char c = *p++; const int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (d < 0) return false; v = v << 4 | (unsigned)d; }
        return true;
    }
    bool str(std::string& s) {
        if (p >= e || *p != '"') return false;
        for (++p; p < e && *p != '"';) {
            if (*p != '\\') { s += *p++; continue; }
            if (++p >= e) return false;
            const char c = *p++;
            if (c == 'u') {
                unsigned a, b;
                if (!u4(a)) return false;
                std::wstring w(1, (wchar_t)a);
                if (a >> 10 == 0x36 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; if (!u4(b)) return false; w += (wchar_t)b; }
                s += U(w);
            } else { const char* k = std::strchr("n\nt\tr\rb\bf\f", c); s += k && c != '/' && c != '"' && c != '\\' ? k[1] : c; }
        }
        return p < e && *p++ == '"';
    }
    bool val(Json& j, int hondo) {
        sp();
        if (p >= e || hondo > 30) return false;
        if (*p == '"') { j.tipo = Json::Texto; return str(j.s); }
        if (*p == '{' || *p == '[') {
            const bool ob = *p++ == '{';
            j.tipo = ob ? Json::Objeto : Json::Lista;
            const char fin = ob ? '}' : ']';
            sp();
            if (p < e && *p == fin) { ++p; return true; }
            for (;;) {
                Json v;
                std::string k;
                sp();
                if (ob) { if (!str(k)) return false; sp(); if (p >= e || *p++ != ':') return false; }
                if (!val(v, hondo + 1)) return false;
                if (ob) j.o[k] = std::move(v); else j.l.push_back(std::move(v));
                sp();
                if (p >= e) return false;
                const char c = *p++;
                if (c == fin) return true;
                if (c != ',') return false;
            }
        }
        if (lit("true")) { j = Json(true); return true; }
        if (lit("false")) { j = Json(false); return true; }
        if (lit("null")) return true;
        std::string t;
        while (p < e && (std::strchr("+-.eE", *p) || (*p >= '0' && *p <= '9')) && *p) t += *p++;
        char* f = nullptr;
        j.tipo = Json::Num;
        j.n = std::strtod(t.c_str(), &f);
        return !t.empty() && !*f;
    }
};
}
bool Json::parse(const std::string& s, Json& j) { j = Json(); Lector l{s.data(), s.data() + s.size()}; if (!l.val(j, 0)) return false; l.sp(); return l.p == l.e; }

// ---- avisos y archivos ----
static HWND duenno() {
    HWND h = GetActiveWindow();
    return h ? h : ventana_juego();
}
int aviso(const std::string& t, const std::string& x, const std::vector<std::string>& bot, HICON icono) {
    static auto TD = (decltype(&TaskDialogIndirect))GetProcAddress(LoadLibraryW(L"comctl32.dll"), "TaskDialogIndirect");
    const std::wstring wt = W(t), wx = W(x);
    std::vector<std::wstring> wb;
    std::vector<TASKDIALOG_BUTTON> b;
    for (auto& s : bot) wb.push_back(W(s));
    for (size_t i = 0; i < wb.size(); ++i) b.push_back({(int)(100 + i), wb[i].c_str()});
    if (TD) {
        TASKDIALOGCONFIG c{};
        c.cbSize = sizeof c; c.hwndParent = duenno(); c.hInstance = GetModuleHandleW(nullptr);
        c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SIZE_TO_CONTENT;
        if (icono) { c.dwFlags |= TDF_USE_HICON_MAIN; c.hMainIcon = icono; }
        c.pszWindowTitle = L"Bisagra"; c.pszMainInstruction = wt.c_str(); c.pszContent = wx.c_str();
        c.pButtons = b.data(); c.cButtons = (UINT)b.size(); c.nDefaultButton = 100;
        int r = 0;
        if (SUCCEEDED(TD(&c, &r, nullptr, nullptr))) return r >= 100 ? r - 100 : -1;
    }
    const int r = MessageBoxW(duenno(), (wt + L"\n\n" + wx).c_str(), L"Bisagra", bot.size() > 1 ? MB_OKCANCEL : MB_OK);
    return r == IDOK ? 0 : 1;
}
static std::string archivo(bool guarda, const std::string& t, const wchar_t* tipo, const wchar_t* filtro, const std::string& nombre) {
    std::wstring b = W(nombre), wt = W(t);
    b.resize(32768);
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o; o.hwndOwner = duenno(); o.lpstrFilter = filtro; o.lpstrFile = b.data(); o.nMaxFile = (DWORD)b.size();
    o.lpstrTitle = wt.c_str(); o.lpstrDefExt = tipo;
    o.Flags = OFN_NOCHANGEDIR | OFN_EXPLORER | OFN_HIDEREADONLY | (guarda ? OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST : OFN_FILEMUSTEXIST);
    if (!(guarda ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o))) return "";
    return U(b.c_str());
}
std::string elige_archivo(const std::string& t, const wchar_t* tipo, const wchar_t* filtro) { return archivo(false, t, tipo, filtro, ""); }
std::string guarda_archivo(const std::string& t, const wchar_t* tipo, const wchar_t* filtro, const std::string& n) { return archivo(true, t, tipo, filtro, n); }
void abre_carpeta(const std::string& p) { ShellExecuteW(nullptr, L"open", fs::path(W(p)).make_preferred().c_str(), nullptr, nullptr, SW_SHOWNORMAL); }

// ---- ventanas ----
static std::vector<Ventana*> g_ventanas;
void texto(HWND h, const std::string& s) { if (h && texto(h) != s) SetWindowTextW(h, W(s).c_str()); }
std::string texto(HWND h) { std::wstring b((size_t)GetWindowTextLengthW(h) + 1, 0); b.resize((size_t)GetWindowTextW(h, b.data(), (int)b.size())); return U(b); }
static void letras(Ventana* v) {
    v->esc = GetDpiForWindow(v->h) / 96.0f;
    for (HFONT f : {v->normal, v->negrita, v->grande, v->codigo}) if (f) DeleteObject(f);
    NONCLIENTMETRICSW m{};
    m.cbSize = sizeof m;
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0, GetDpiForWindow(v->h));
    LOGFONTW l = m.lfMessageFont;
    v->normal = CreateFontIndirectW(&l);
    l.lfWeight = FW_BOLD; v->negrita = CreateFontIndirectW(&l);
    l.lfHeight = -v->px(16); v->grande = CreateFontIndirectW(&l);
    wcscpy(l.lfFaceName, L"Consolas"); l.lfHeight = -v->px(18); v->codigo = CreateFontIndirectW(&l);
}
static LRESULT CALLBACK ventana_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Ventana* v = (Ventana*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) { v = (Ventana*)((CREATESTRUCTW*)l)->lpCreateParams; v->h = h; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)v); }
    if (!v) return DefWindowProcW(h, m, w, l);
    bool hecho = false;
    const LRESULT r = v->otro(m, w, l, hecho);
    if (hecho) return r;
    switch (m) {
    case WM_COMMAND: if (LOWORD(w) == IDCANCEL) PostMessageW(h, WM_CLOSE, 0, 0); else v->orden(LOWORD(w), HIWORD(w)); return 0;   // (Esc)
    case WM_CLOSE: if (v->cerrar()) { v->esconde(); v->cerrada(); } return 0;
    case WM_CTLCOLORSTATIC: {
        const COLORREF c = (COLORREF)(uintptr_t)GetPropW((HWND)l, L"color");
        SetTextColor((HDC)w, !IsWindowEnabled((HWND)l) ? GetSysColor(COLOR_GRAYTEXT) : c ? c & 0xFFFFFF : GetSysColor(COLOR_WINDOWTEXT));
        SetBkColor((HDC)w, GetSysColor(COLOR_WINDOW));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    }
    case WM_DPICHANGED: {
        const RECT* c = (const RECT*)l;
        letras(v);
        v->escala();
        SetWindowPos(h, nullptr, c->left, c->top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
bool Ventana::crea(const wchar_t* titulo, int w, int hh) {
    static bool hay;
    if (!hay) {
        WNDCLASSW c{};
        c.lpfnWndProc = ventana_proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"BisagraVentana";
        c.hCursor = LoadCursorW(nullptr, IDC_ARROW); c.hIcon = LoadIconW(c.hInstance, L"APP"); c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        hay = RegisterClassW(&c);
    }
    CreateWindowExW(WS_EX_CONTROLPARENT, L"BisagraVentana", titulo, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                    CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, ventana_juego(), nullptr, GetModuleHandleW(nullptr), this);
    if (!h) return false;
    g_ventanas.push_back(this);
    letras(this);
    medida(w, hh);
    return true;
}
void Ventana::medida(int w, int hh) {
    RECT r{0, 0, px(w), px(hh)};
    AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongW(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongW(h, GWL_EXSTYLE), GetDpiForWindow(h));
    SetWindowPos(h, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}
HWND Ventana::pon(const wchar_t* clase, const std::string& t, DWORD estilo, int x, int y, int w, int hh, int id, HFONT f) {
    HWND c = CreateWindowExW(!wcscmp(clase, L"EDIT") ? WS_EX_CLIENTEDGE : 0, clase, W(t).c_str(), WS_CHILD | WS_VISIBLE | estilo, px(x), px(y), px(w), px(hh), h, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)(f ? f : normal), TRUE);
    return c;
}
void Ventana::muestra() {
    if (!visible()) {                                       // en medio de su pantalla
        MONITORINFO m{sizeof m};
        RECT r;
        GetWindowRect(h, &r);
        HWND j = ventana_juego();
        GetMonitorInfoW(MonitorFromWindow(j ? j : h, MONITOR_DEFAULTTOPRIMARY), &m);
        SetWindowPos(h, nullptr, (m.rcWork.left + m.rcWork.right - (r.right - r.left)) / 2, (m.rcWork.top + m.rcWork.bottom - (r.bottom - r.top)) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }
    ShowWindow(h, IsIconic(h) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(h);
}
void Ventana::destruye() { std::erase(g_ventanas, this); DestroyWindow(h); h = nullptr; }
bool ventanas_mensaje(MSG* m) {
    for (Ventana* v : g_ventanas) if (v->visible() && (m->hwnd == v->h || IsChild(v->h, m->hwnd))) return IsDialogMessageW(v->h, m);
    return false;
}
