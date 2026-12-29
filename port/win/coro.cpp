// Las corrutinas de ndskit (coro.h) en Windows: fibras, que además llevan bien la pila para las excepciones.
#include "coro.h"
#include "arm.h"
#include <cstdio>
#include <cstdlib>
#include <new>
#include <windows.h>
ArmWait* g_arm_wait;                                // la de la corrutina en marcha

struct Coro { void* fiber; CoroFunc f; void* arg; ArmWait* wait; };
static Coro* g_self;
static void WINAPI start(void* p) {
    Coro* c = (Coro*)p;
    c->f(c->arg);
    std::fprintf(stderr, "ndskit: a coroutine returned\n");
    std::exit(1);
}
Coro* coro_main() {
    static Coro m;
    if (!m.fiber) {
        m.fiber = ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
        if (!m.fiber) m.fiber = GetCurrentFiber();
        g_self = &m;
    }
    return &m;
}
Coro* coro_new(CoroFunc f, void* arg, size_t stack) {
    Coro* c = new (std::nothrow) Coro{nullptr, f, arg, nullptr};
    if (!c) return nullptr;
    c->fiber = CreateFiberEx(64 * 1024, stack, FIBER_FLAG_FLOAT_SWITCH, start, c);
    if (!c->fiber) { delete c; return nullptr; }
    return c;
}
void coro_switch(Coro* to) {
    g_self->wait = g_arm_wait;
    g_self = to;
    g_arm_wait = to->wait;
    SwitchToFiber(to->fiber);
}
void coro_jump(Coro* to) { g_self = to; g_arm_wait = to->wait; SwitchToFiber(to->fiber); std::abort(); }
bool coro_stack_ok(const Coro*) { return true; }    // (la pila de una fibra la vigila el sistema)
Coro* coro_self() { return g_self; }
