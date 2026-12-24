#ifndef X64ORDER_H
#define X64ORDER_H
/* Guest memory accesses with x86's order (switch2/tools/x86_order.py writes the calls; Switch 2 only).
 *
 * LDAPR and STLR fault on an address that is not a multiple of the size (this core has no LSE2 guarantee we can lean on,
 * and kaiHEN ends the program on a fault), and x86 code does make such accesses: those go as a plain access with a
 * barrier. For an address known at compile time the test costs nothing. */
#include <stdint.h>
#include <string.h>

#ifndef GOW3_X86_ORDER
#define GOW3_X86_ORDER 1
#endif

#if defined(__aarch64__)
#define X64_ORDER_LOAD_BARRIER() __asm__ volatile("dmb ishld" ::: "memory")
#define X64_ORDER_STORE_BARRIER() __asm__ volatile("dmb ish" ::: "memory")
#else /* the PC tests: x86 has the order already */
#define X64_ORDER_LOAD_BARRIER() __asm__ volatile("" ::: "memory")
#define X64_ORDER_STORE_BARRIER() __asm__ volatile("" ::: "memory")
#endif

#if GOW3_X86_ORDER && defined(__aarch64__)
/* The unaligned case after the function's end (.subsection 1): in line it was a tenth of the game's code, between the
 * instructions that run. */
#define X64_ORDER_ACCESS_ASM(N, BYTES, W, SFX)                                                      \
    __attribute__((always_inline)) static inline uint##N##_t x64_ld##N(uint64_t a) {                \
        if (__builtin_constant_p((a & ((BYTES) - 1)) == 0) && (a & ((BYTES) - 1)) == 0)             \
            return __atomic_load_n((const uint##N##_t *)(uintptr_t)a, __ATOMIC_ACQUIRE);            \
        uint##N##_t v;                                                                              \
        __asm__ volatile("tst %1, #" #BYTES "-1\n\tb.ne 771f\n\tldapr" SFX " %" W "0, [%1]\n772:\n\t"  \
                         ".subsection 1\n771:\tldr" SFX " %" W "0, [%1]\n\tdmb ishld\n\tb 772b\n\t.previous" \
                         : "=r"(v) : "r"(a) : "cc", "memory");                                      \
        return v;                                                                                   \
    }                                                                                               \
    __attribute__((always_inline)) static inline void x64_st##N(uint64_t a, uint##N##_t v) {        \
        __asm__ volatile("tst %1, #" #BYTES "-1\n\tb.ne 771f\n\tstlr" SFX " %" W "0, [%1]\n772:\n\t"   \
                         ".subsection 1\n771:\tdmb ish\n\tstr" SFX " %" W "0, [%1]\n\tb 772b\n\t.previous" \
                         : : "r"(v), "r"(a) : "cc", "memory");                                      \
    }
#define X64_ORDER_ACCESS(N, BYTES) X64_ORDER_##N(BYTES)
#define X64_ORDER_8(BYTES)                                                                          \
    __attribute__((always_inline)) static inline uint8_t x64_ld8(uint64_t a) {                      \
        return __atomic_load_n((const uint8_t *)(uintptr_t)a, __ATOMIC_ACQUIRE);                    \
    }                                                                                               \
    __attribute__((always_inline)) static inline void x64_st8(uint64_t a, uint8_t v) {              \
        __atomic_store_n((uint8_t *)(uintptr_t)a, v, __ATOMIC_RELEASE);                             \
    }
#define X64_ORDER_16(BYTES) X64_ORDER_ACCESS_ASM(16, 2, "w", "h")
#define X64_ORDER_32(BYTES) X64_ORDER_ACCESS_ASM(32, 4, "w", "")
#define X64_ORDER_64(BYTES) X64_ORDER_ACCESS_ASM(64, 8, "x", "")
#elif GOW3_X86_ORDER
#define X64_ORDER_ACCESS(N, BYTES)                                                                  \
    __attribute__((always_inline)) static inline uint##N##_t x64_ld##N(uint64_t a) {                \
        if (__builtin_expect((a & ((BYTES) - 1)) == 0, 1))                                          \
            return __atomic_load_n((const uint##N##_t *)(uintptr_t)a, __ATOMIC_ACQUIRE);            \
        uint##N##_t v;                                                                              \
        memcpy(&v, (const void *)(uintptr_t)a, BYTES);                                              \
        X64_ORDER_LOAD_BARRIER();                                                                   \
        return v;                                                                                   \
    }                                                                                               \
    __attribute__((always_inline)) static inline void x64_st##N(uint64_t a, uint##N##_t v) {        \
        if (__builtin_expect((a & ((BYTES) - 1)) == 0, 1)) {                                        \
            __atomic_store_n((uint##N##_t *)(uintptr_t)a, v, __ATOMIC_RELEASE);                     \
            return;                                                                                 \
        }                                                                                           \
        X64_ORDER_STORE_BARRIER();                                                                  \
        memcpy((void *)(uintptr_t)a, &v, BYTES);                                                    \
    }
#else
#define X64_ORDER_ACCESS(N, BYTES)                                                                  \
    __attribute__((always_inline)) static inline uint##N##_t x64_ld##N(uint64_t a) {                \
        return *(const uint##N##_t *)(uintptr_t)a;                                                  \
    }                                                                                               \
    __attribute__((always_inline)) static inline void x64_st##N(uint64_t a, uint##N##_t v) {        \
        *(uint##N##_t *)(uintptr_t)a = v;                                                           \
    }
#endif
X64_ORDER_ACCESS(8, 1)
X64_ORDER_ACCESS(16, 2)
X64_ORDER_ACCESS(32, 4)
X64_ORDER_ACCESS(64, 8)
#undef X64_ORDER_ACCESS

/* Loads that no decision and no other thread depends on (switch2/tools/x86_relax.py): plain, any alignment */
#define X64_PL8(a) (*(const uint8_t *)(uintptr_t)(a))
#define X64_PL16(a) (*(const uint16_t *)(uintptr_t)(a))
#define X64_PL32(a) (*(const uint32_t *)(uintptr_t)(a))
#define X64_PL64(a) (*(const uint64_t *)(uintptr_t)(a))

/* a spill slot of the game's code kept as a local (switch2/tools/x86_slots.py) */
#define X64_SLOT(s) ((uint64_t)(uintptr_t)&(s))
#define X64_PS8(a, v) (*(uint8_t *)(uintptr_t)(a) = (uint8_t)(v))
#define X64_PS16(a, v) (*(uint16_t *)(uintptr_t)(a) = (uint16_t)(v))
#define X64_PS32(a, v) (*(uint32_t *)(uintptr_t)(a) = (uint32_t)(v))
#define X64_PS64(a, v) (*(uint64_t *)(uintptr_t)(a) = (uint64_t)(v))

/* at a place of the image known to be a multiple of the size (the image starts on a page): nothing to test */
#define X64_LA16(a) __atomic_load_n((const uint16_t *)(uintptr_t)(a), __ATOMIC_ACQUIRE)
#define X64_LA32(a) __atomic_load_n((const uint32_t *)(uintptr_t)(a), __ATOMIC_ACQUIRE)
#define X64_LA64(a) __atomic_load_n((const uint64_t *)(uintptr_t)(a), __ATOMIC_ACQUIRE)
#define X64_SA16(a, v) __atomic_store_n((uint16_t *)(uintptr_t)(a), (uint16_t)(v), __ATOMIC_RELEASE)
#define X64_SA32(a, v) __atomic_store_n((uint32_t *)(uintptr_t)(a), (uint32_t)(v), __ATOMIC_RELEASE)
#define X64_SA64(a, v) __atomic_store_n((uint64_t *)(uintptr_t)(a), (uint64_t)(v), __ATOMIC_RELEASE)

#define X64_LD8(a) x64_ld8((uint64_t)(a))
#define X64_LD16(a) x64_ld16((uint64_t)(a))
#define X64_LD32(a) x64_ld32((uint64_t)(a))
#define X64_LD64(a) x64_ld64((uint64_t)(a))
#define X64_ST8(a, v) x64_st8((uint64_t)(a), (uint8_t)(v))
#define X64_ST16(a, v) x64_st16((uint64_t)(a), (uint16_t)(v))
#define X64_ST32(a, v) x64_st32((uint64_t)(a), (uint32_t)(v))
#define X64_ST64(a, v) x64_st64((uint64_t)(a), (uint64_t)(v))
#endif
