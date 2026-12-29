// nds-nx — ndskit's coroutines (coro.h) for the Switch, here for macOS and Android: newlib
// has no ucontext, so the switch is a few lines of AArch64 assembly. It
// saves what the AAPCS64 says a callee keeps (x19-x30, d8-d15) on the
// running stack, stores the stack pointer and loads the other's.
#include "coro.h"
#include "arm.h"
ArmWait* g_arm_wait;                                // the running coroutine's
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

struct Coro { void* sp; CoroFunc f; void* arg; void* stack; ArmWait* wait; };

extern "C" void nss_coro_swap(void** save_sp, void* new_sp);
extern "C" [[noreturn]] void nss_coro_load(void* new_sp);
extern "C" void nss_coro_trampoline();
extern "C" [[noreturn]] void nss_coro_entry(Coro* c) {
    c->f(c->arg);
    std::fprintf(stderr, "ndskit: a coroutine returned\n");
    std::exit(1);
}

#ifdef __APPLE__
#define S(n) "_" n
#else
#define S(n) n
#endif
asm(R"(
    .text
    .p2align 2
    .global )" S("nss_coro_swap") R"(
)" S("nss_coro_swap") R"(:
    sub sp, sp, #176
    stp x19, x20, [sp, #0]
    stp x21, x22, [sp, #16]
    stp x23, x24, [sp, #32]
    stp x25, x26, [sp, #48]
    stp x27, x28, [sp, #64]
    stp x29, x30, [sp, #80]
    stp d8,  d9,  [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]
    mov x2, sp
    str x2, [x0]
    mov sp, x1
)" S("nss_coro_resume") R"(:
    ldp x19, x20, [sp, #0]
    ldp x21, x22, [sp, #16]
    ldp x23, x24, [sp, #32]
    ldp x25, x26, [sp, #48]
    ldp x27, x28, [sp, #64]
    ldp x29, x30, [sp, #80]
    ldp d8,  d9,  [sp, #96]
    ldp d10, d11, [sp, #112]
    ldp d12, d13, [sp, #128]
    ldp d14, d15, [sp, #144]
    add sp, sp, #176
    ret

    // to a coroutine with nothing saved of this one (coro_jump: its stack may have no room)
    .global )" S("nss_coro_load") R"(
)" S("nss_coro_load") R"(:
    mov sp, x0
    b )" S("nss_coro_resume") R"(

    .global )" S("nss_coro_trampoline") R"(
)" S("nss_coro_trampoline") R"(:
    .cfi_startproc
    .cfi_undefined x30
    mov x29, #0
    mov x0, x19
    bl )" S("nss_coro_entry") R"(
    brk #0
    .cfi_endproc
)");

static Coro* g_self;

// The stack's lowest 64 bytes, a known pattern from its start: gone, the stack ran over its end (coro_stack_ok).
static void canary_set(void* base) { std::memset(base, 0xA5, 64); }
// (its top 16 bytes, the first a stack growing down runs into: a switch looks at no more than that)
static bool canary_ok(const void* base) {
    uint64_t w[2];
    std::memcpy(w, (const uint8_t*)base + 48, sizeof w);
    return (w[0] & w[1]) == 0xA5A5A5A5A5A5A5A5ull && (w[0] | w[1]) == 0xA5A5A5A5A5A5A5A5ull;
}

Coro* coro_main() {
    static Coro m;
    if (!g_self) g_self = &m;
    return &m;
}

Coro* coro_new(CoroFunc f, void* arg, size_t stack) {
    stack = (stack + 15) & ~(size_t)15;
    void* mem = std::aligned_alloc(16, stack);
    Coro* c = mem ? new (std::nothrow) Coro{nullptr, f, arg, mem} : nullptr;
    if (!c) { std::free(mem); return nullptr; }     // (the caller says so: nds_fatal, OUT_OF_MEMORY)
    canary_set(mem);
    // the first swap into it "returns" to the trampoline with x19 = the coroutine
    uint64_t* frame = (uint64_t*)((uint8_t*)c->stack + stack - 176);
    for (int i = 0; i < 22; ++i) frame[i] = 0;
    frame[0] = (uint64_t)c;                              // x19
    frame[11] = (uint64_t)&nss_coro_trampoline;          // x30
    c->sp = frame;
    return c;
}

void coro_switch(Coro* to) {
    Coro* from = g_self;
    g_self = to;
    from->wait = g_arm_wait;
    g_arm_wait = to->wait;
    nss_coro_swap(&from->sp, to->sp);
}

Coro* coro_self() { return g_self; }
void coro_jump(Coro* to) { g_self = to; g_arm_wait = to->wait; nss_coro_load(to->sp); }
bool coro_stack_ok(const Coro* c) { return !c->stack || canary_ok(c->stack); }
