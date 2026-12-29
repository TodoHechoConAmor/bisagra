// (los estados guardados de melonDS no se usan aquí)
#pragma once
#include <cstring>
#include "types.h"
namespace melonDS {
class Savestate {
public:
    void Section(const char*) {}
    template <class T> void VarArray(T*, u32) {}
    template <class T> void Var8(T*) {}
    template <class T> void Var16(T*) {}
    template <class T> void Var32(T*) {}
    template <class T> void Var64(T*) {}
    template <class T> void Bool32(T*) {}
};
}
