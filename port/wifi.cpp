// El wifi de la DS: el chip y el punto de acceso de melonDS (GPL-3.0, port/melon) y una red virtual (libslirp) que sale
// a internet como cualquier programa. El juego ve un router «melonAP» ya configurado en la conexión 1.
#include "nds.h"
#include "melon/NDS.h"
#include "melon/Wifi.h"
#include "melon/Net_Slirp.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>
using namespace melonDS;

static NDS g_nds;
static Wifi* g_chip;
static Net_Slirp* g_net;
static std::deque<std::vector<uint8_t>> g_in;
// El chip va siempre (sin él, la Sala Unión y la GTS dejan el juego parado en «apaga la consola»), pero sin punto de acceso
// ni red: el juego ve que no hay conexión y sigue. BISAGRA_WIFI=1, en pruebas: con router y salida a internet.
static const bool g_red = std::getenv("BISAGRA_WIFI") != nullptr;
extern bool g_wifi_ap;                              // melon/Wifi.cpp
static uint64_t g_last;                             // la hora del último evento
static bool g_log;
static FILE* g_cap;                                 // BISAGRA_PCAP: lo que pasa por la red virtual

static void capture(const void* d, int n) {
    if (!g_cap) return;
    const uint64_t us = nds_now() / 67;
    const uint32_t h[4] = {(uint32_t)(us / 1000000), (uint32_t)(us % 1000000), (uint32_t)n, (uint32_t)n};
    std::fwrite(h, 1, 16, g_cap); std::fwrite(d, 1, (size_t)n, g_cap); std::fflush(g_cap);
}
void NDS::ScheduleEvent(u32, bool periodic, s32 delay, u32, u32) { nds_schedule(EV_WIFI, (periodic ? g_last : nds_now()) + 2ull * (uint32_t)delay); }
void NDS::CancelEvent(u32) { nds_cancel(EV_WIFI); }
void NDS::SetIRQ(u32, u32 irq) { nds_irq_raise(7, (int)irq); }
namespace melonDS {
u16 CRC16(const u8* p, u32 n, u32 c) {
    while (n--) { c ^= *p++; for (int i = 0; i < 8; ++i) c = c & 1 ? c >> 1 ^ 0xA001 : c >> 1; }
    return (u16)c;
}
namespace Platform {
void Log(LogLevel l, const char* fmt, ...) {
    if (!g_log && l < Error) return;
    char s[512];
    va_list a;
    va_start(a, fmt);
    std::vsnprintf(s, sizeof s, fmt, a);
    va_end(a);
    if (size_t n = std::strlen(s); n && s[n - 1] == '\n') s[n - 1] = 0;
    nds_note("wifi: %s", s);
}
u64 FileLength(FileHandle*) { return 0; }
void FileRewind(FileHandle*) {}
u64 FileRead(void*, u64, u64, FileHandle*) { return 0; }
bool FileWrite(const void*, u64, u64, FileHandle*) { return false; }
int Net_SendPacket(u8* d, int n, void*) { if (!g_net) return n; capture(d, n); return g_net->SendPacket(d, n); }
int Net_RecvPacket(u8* d, void*) {
    if (!g_net) return 0;
    if (g_in.empty()) g_net->RecvCheck();
    if (g_in.empty()) return 0;
    const std::vector<uint8_t> p = std::move(g_in.front());
    g_in.pop_front();
    std::memcpy(d, p.data(), p.size());
    capture(d, (int)p.size());
    return (int)p.size();
}
}
}

static Firmware& firmware() { static Firmware f(0); return f; }
// El firmware: la calibración de la radio, la dirección de esta consola y sus conexiones, con la 1 ya puesta. La dirección
// y las conexiones (que llevan la identidad en la CWF, de la que sale el código de amigo) se guardan en g_wifi_file.
std::string g_wifi_file;
static constexpr int kAp = 0x1FA00, kApLen = 0x300;
static bool g_saved;
void wifi_firmware_written(const uint8_t* fw) {
    if (g_wifi_file.empty()) return;
    const std::string t = g_wifi_file + ".tmp";
    FILE* f = std::fopen(t.c_str(), "wb");
    bool ok = f && std::fwrite(fw + 0x36, 1, 6, f) == 6 && std::fwrite(fw + kAp, 1, kApLen, f) == kApLen;
    if (f) ok = std::fclose(f) == 0 && ok;
    if (!ok || std::rename(t.c_str(), g_wifi_file.c_str())) nds_note("wifi: no se ha podido guardar %s", g_wifi_file.c_str());
}
void wifi_firmware(uint8_t* fw) {
    const uint8_t* m = firmware().GetHeader().Bytes;
    fw[0x1D] = m[0x1D];
    std::memcpy(fw + 0x2A, m + 0x2A, 0x200 - 0x2A);
    if (!g_red) { const uint16_t c = CRC16(fw + 0x2C, 0x138, 0); std::memcpy(fw + 0x2A, &c, 2); return; }
    if (const char* p = std::getenv("BISAGRA_FW")) g_wifi_file = p;
    uint8_t d[6 + kApLen];
    FILE* f = g_wifi_file.empty() ? nullptr : std::fopen(g_wifi_file.c_str(), "rb");
    g_saved = f && std::fread(d, 1, sizeof d, f) == sizeof d;
    if (f) std::fclose(f);
    if (g_saved) { std::memcpy(fw + 0x36, d, 6); std::memcpy(fw + kAp, d + 6, kApLen); }
    else arc4random_buf(fw + 0x39, 3);                       // 00:09:BF, de Nintendo, y tres bytes de esta copia
    const uint16_t crc = CRC16(fw + 0x2C, 0x138, 0);
    std::memcpy(fw + 0x2A, &crc, 2);
    if (g_saved) return;
    uint8_t* ap = fw + kAp;
    std::memset(ap, 0, 0x100);
    std::strcpy((char*)ap + 0x40, "melonAP");
    unsigned a[4] = {178, 62, 43, 212};             // Kaeru WFC: el que recomienda pkmnclassic.net
    if (const char* s = std::getenv("BISAGRA_DNS")) std::sscanf(s, "%u.%u.%u.%u", &a[0], &a[1], &a[2], &a[3]);
    for (int i = 0; i < 4; ++i) ap[0xC8 + i] = ap[0xCC + i] = (uint8_t)a[i];
    ap[0xEF] = 1;
    const uint16_t c2 = CRC16(ap, 0xFE, 0);
    std::memcpy(ap + 0xFE, &c2, 2);
    wifi_firmware_written(fw);
}
void wifi_reset() {
    g_wifi_ap = g_red;
    if (!g_chip) {
        g_log = std::getenv("BISAGRA_WIFI_LOG");
        if (const char* p = std::getenv("BISAGRA_PCAP")) if ((g_cap = std::fopen(p, "wb"))) {
            const uint32_t h[6] = {0xA1B2C3D4, 0x00040002, 0, 0, 2048, 1};
            std::fwrite(h, 1, 24, g_cap);
        }
        g_nds.SPI.fw = &firmware();
        if (g_red) g_net = new Net_Slirp([](const void* d, int n) { g_in.emplace_back((const uint8_t*)d, (const uint8_t*)d + n); });
        g_chip = new Wifi(g_nds);
        nds_event_set(EV_WIFI, [](uint64_t when) { g_last = when; g_nds.fn(g_nds.that, 0); });
    }
    g_chip->Reset();
}
void wifi_power(uint16_t powcnt2) { if (g_chip) g_chip->SetPowerCnt(powcnt2); }
uint32_t wifi_read(uint32_t a, int size) {
    if (size == 4) return g_chip->Read(a) | (uint32_t)g_chip->Read(a + 2) << 16;
    const uint16_t v = g_chip->Read(a & ~1u);
    return size == 2 ? v : v >> (a & 1) * 8 & 0xFF;
}
void wifi_write(uint32_t a, uint32_t v, int size) {
    if (size == 4) { g_chip->Write(a, (uint16_t)v); g_chip->Write(a + 2, (uint16_t)(v >> 16)); }
    else if (size == 2) g_chip->Write(a, (uint16_t)v);
}
