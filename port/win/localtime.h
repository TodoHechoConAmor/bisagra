// Se incluye por delante de todo en Windows: lo que a MinGW le falta de POSIX.
#pragma once
#ifdef __cplusplus
#include <ctime>
#include <cstdio>
extern "C" void arc4random_buf(void* p, size_t n);       // (win.cpp)
#ifndef localtime_r
static inline struct tm* bis_localtime_r(const time_t* t, struct tm* o) { return localtime_s(o, t) ? nullptr : o; }
#define localtime_r bis_localtime_r
#endif
#endif
