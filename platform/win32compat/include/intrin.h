#pragma once
#include <cstdint>

// clang supplies _rotl and _rotr as builtins under -fms-extensions.
#if defined(__APPLE__) && defined(__x86_64__)
#include <x86intrin.h>

// Clang provides these Microsoft intrinsics as builtins on x86.
void __cpuid(int regs[4], int leaf);
void __cpuidex(int regs[4], int leaf, int subleaf);
#else
// Stub the x86 probes on hosts that lack the corresponding instructions.
static inline unsigned long long __rdtsc() { return 0ULL; }
static inline void __cpuid(int regs[4], int) { regs[0] = regs[1] = regs[2] = regs[3] = 0; }
static inline void __cpuidex(int regs[4], int, int) { regs[0] = regs[1] = regs[2] = regs[3] = 0; }
#endif
