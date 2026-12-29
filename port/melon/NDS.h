// La consola que ve el wifi de melonDS: sus eventos, su interrupción y su firmware, sobre los de ndskit (wifi.cpp).
#pragma once
#include <array>
#include "types.h"
#include "Platform.h"
#include "SPI.h"
namespace melonDS {
enum { Event_Wifi };
enum { IRQ_Wifi = 24 };
class Wifi;
#define MakeEventThunk(cls, fn) [](void* that, u32 param) { static_cast<cls*>(that)->fn(param); }
class NDS {
public:
    int ConsoleType = 0;
    void* UserData = nullptr;
    struct { Firmware* fw; const Firmware& GetFirmware() const { return *fw; } } SPI;
    typedef void (*Fn)(void*, u32);
    Fn fn = nullptr;
    void* that = nullptr;
    void RegisterEventFuncs(u32, void* t, std::array<Fn, 1> f) { that = t; fn = f[0]; }
    void UnregisterEventFuncs(u32) { fn = nullptr; }
    void ScheduleEvent(u32 id, bool periodic, s32 delay, u32 funcid, u32 param);
    void CancelEvent(u32 id);
    void SetIRQ(u32 cpu, u32 irq);
};
}
