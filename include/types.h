/*
 * This file defines the basic types that all other files use, for example the integer and
 * float types. It also contains short inline functions that copy 16 bytes, change a float to
 * an integer and find the highest bit of a value. Its macros control static functions,
 * one-byte enums, structure size checks and the marks for code that is not in C yet.
 */

#ifndef TYPES_H
#define TYPES_H

typedef signed char        s8;
typedef unsigned char      u8;
typedef signed short       s16;
typedef unsigned short     u16;
typedef signed int         s32;
typedef unsigned int       u32;
typedef signed long long   s64;
typedef unsigned long long u64;
typedef float              f32;
typedef double             f64;

#define NULL 0

#ifdef __MWERKS__
static inline void CopyQuad(void *dst, const void *src)
{
    asm {
        .set noreorder
        lq $8, 0(src)
        sq $8, 0(dst)
        .set reorder
    }
}

static inline void CopyQuadTo(const void *src, void *dst)
{
    asm {
        .set noreorder
        lq $8, 0(src)
        sq $8, 0(dst)
        .set reorder
    }
}

static inline void ClearQuad(void *dst)
{
    asm {
        .set noreorder
        sq $0, 0(dst)
        .set reorder
    }
}

typedef unsigned __int128 u128;

#define ZERO_QUAD(x) (*(u128 *)&(x) = 0)
#define QUAD_ZERO    0

static inline s32 FloatToInt(f32 x)
{
    register s32 i;

    asm {
        cvt.w.s $f8, x
        mfc1 i, $f8
    }
    return i;
}

static inline s32 HighestBit(s32 x)
{
    register s32 n;

    asm {
        .set noreorder
        plzcw n, x
        .set reorder
    }
    return 30 - n;
}
#else
typedef struct { u64 lo, hi; } __attribute__((aligned(16))) u128;

static inline void CopyQuad(void *dst, const void *src)
{
    ((u64 *)dst)[0] = ((const u64 *)src)[0];
    ((u64 *)dst)[1] = ((const u64 *)src)[1];
}

static inline void CopyQuadTo(const void *src, void *dst)
{
    CopyQuad(dst, src);
}

static inline void ClearQuad(void *dst)
{
    ((u64 *)dst)[0] = 0;
    ((u64 *)dst)[1] = 0;
}

#define ZERO_QUAD(x) (((u64 *)&(x))[0] = 0, ((u64 *)&(x))[1] = 0)
#define QUAD_ZERO    ((u128){ 0, 0 })

static inline s32 FloatToInt(f32 x)
{
    return (s32)x;
}
static inline s32 HighestBit(s32 x) { return 31 - __builtin_clz(x); }
#endif

static inline s32 Log2(s32 x)
{
    s32 n = HighestBit(x);

    if (x == 1 << n) {
        return n;
    }
    return n + 1;
}

#ifdef __MWERKS__
#pragma force_active on
#define STATIC static
#else
#define STATIC static __attribute__((used))
#endif

#ifdef __MWERKS__
#define BYTE_ENUM
#else
#define BYTE_ENUM __attribute__((packed))
#endif

#define ASSERT_SIZE(T, n) typedef char T##_size_check[(sizeof(T) == (n)) ? 1 : -1]

#ifdef BUILD_STUBS
#define STUB(function) function {} struct Stub_
#define GLOBAL(variable) variable
#else
#define STUB(function) struct Stub_
#define GLOBAL(variable) struct Stub_
#endif

#endif
