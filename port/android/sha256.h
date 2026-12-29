// SHA-256 con los nombres de CommonCrypto, sobre el de sistema.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
typedef unsigned CC_LONG;
struct CC_SHA256_CTX { uint32_t h[8]; uint64_t n; uint8_t b[64]; };
void CC_SHA256_Init(CC_SHA256_CTX* c);
void CC_SHA256_Update(CC_SHA256_CTX* c, const void* p, size_t n);
void CC_SHA256_Final(unsigned char* h, CC_SHA256_CTX* c);
inline void CC_SHA256(const void* p, CC_LONG n, unsigned char* h) { CC_SHA256_CTX c; CC_SHA256_Init(&c); CC_SHA256_Update(&c, p, n); CC_SHA256_Final(h, &c); }
