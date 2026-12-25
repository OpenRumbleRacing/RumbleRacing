/*
 * This file contains the basic memory functions of the game. It gets and releases memory
 * blocks with a given alignment, and it counts the bytes in use. It also copies, moves and
 * fills memory. These functions use the largest data unit that is possible for the addresses
 * and the size.
 */

#include "types.h"

extern u32 gCurrentMem;
extern u32 gHighWaterMarkMem;

void *malloc(u32 size);
void  free(void *p);

#define COPY_UP(T, count)            \
    {                                \
        T *d = (T *)dst;             \
        const T *s = (const T *)src; \
        size = count;                \
        if (size > 7) do {          \
            T t1 = s[1], t2 = s[2], t3 = s[3], t4 = s[4], t5 = s[5], t6 = s[6], t7 = s[7]; \
            d[0] = s[0]; d[1] = t1; d[2] = t2; d[3] = t3; \
            d[4] = t4; d[5] = t5; d[6] = t6; d[7] = t7; \
            d += 8;                  \
            s += 8;                  \
            size -= 8;               \
        } while (size > 7);         \
        for (; size; size--) {       \
            *d = *s;                 \
            d++;                     \
            s++;                     \
        }                            \
    }

#define COPY_DOWN(T, count)          \
    {                                \
        T *d = (T *)to;              \
        const T *s = (const T *)src; \
        size = count;                \
        if (size > 7) do {          \
            T t1 = s[-7], t2 = s[-6], t3 = s[-5], t4 = s[-4], t5 = s[-3], t6 = s[-2], t7 = s[-1]; \
            d[-8] = s[-8]; d[-7] = t1; d[-6] = t2; d[-5] = t3; \
            d[-4] = t4; d[-3] = t5; d[-2] = t6; d[-1] = t7; \
            d -= 8;                  \
            s -= 8;                  \
            size -= 8;               \
        } while (size > 7);         \
        for (; size; size--) {       \
            d[-1] = s[-1];           \
            d--;                     \
            s--;                     \
        }                            \
    }

void *Mem_AllocFunc(s32 size, u8 align)
{
    u32 total;
    u8 *raw;
    u8 *p;
    s32 rest;

    if (size == 0) {
        return NULL;
    }
    if (!align) {
        align = 16;
    }
    total = (u32)(align - 1) + 9 + size;
    raw = p = malloc(total);
    if (!p) {
        return NULL;
    }
    rest = ((u32)raw + 8) % align;
    if (rest) {
        rest = align - rest;
    }
    p += rest;
    ((void **)p)[0] = raw;
    ((s32 *)p)[1] = size;
    *(u8 *)(size + (s32)(p + 8)) = align - 1;
    gCurrentMem += total;
    gHighWaterMarkMem = gHighWaterMarkMem < gCurrentMem ? gCurrentMem : gHighWaterMarkMem;
    return p + 8;
}

void Mem_FreeFunc(void *p)
{
    s32 size;
    u8 pad;

    if (p) {
        size = ((s32 *)p)[-1];
        pad = ((u8 *)p)[size];
        free(((void **)p)[-2]);
        gCurrentMem = gCurrentMem - size - 9 - pad;
    }
}

s32 Mem_Size(void *p)
{
    if (p) {
        return ((s32 *)p)[-1];
    }
    return 0;
}

void *Mem_cpy(void *dst, const void *src, u32 size)
{
    u32 bits = size | ((u32)dst | (u32)src);

    if (!(bits & 15)) {
        u128 *d = (u128 *)dst;
        const u128 *s = (const u128 *)src;

        size >>= 4;
        if (size > 7) do {
            u128 t1 = s[1], t2 = s[2], t3 = s[3];

            d[0] = s[0];
            d[1] = t1;
            d[2] = t2;
            d[3] = t3;
            t1 = s[5];
            t2 = s[6];
            t3 = s[7];
            d[4] = s[4];
            d[5] = t1;
            d[6] = t2;
            d[7] = t3;
            d += 8;
            s += 8;
            size -= 8;
        } while (size > 7);
        for (; size; size--) {
            *d = *s;
            d++;
            s++;
        }
    } else if (!(bits & 7)) {
        COPY_UP(u64, size >> 3);
    } else if (!(bits & 3)) {
        COPY_UP(u32, size >> 2);
    } else if (!(bits & 1)) {
        COPY_UP(s16, size >> 1);
    } else {
        COPY_UP(s8, size);
    }
    return dst;
}

void *Mem_move(void *dst, void *src, u32 size)
{
    u8 *to;
    u32 bits;

    if ((s32)src >= (s32)dst || (u32)src + size <= (u32)dst) {
        return Mem_cpy(dst, src, size);
    }
    to = (u8 *)dst + size;
    src = (u8 *)src + size;
    bits = size | ((u32)to | (u32)src);
    if (!(bits & 15)) {
        COPY_DOWN(u128, size >> 4);
    } else if (!(bits & 7)) {
        COPY_DOWN(u64, size >> 3);
    } else if (!(bits & 3)) {
        COPY_DOWN(u32, size >> 2);
    } else if (!(bits & 1)) {
        COPY_DOWN(s16, size >> 1);
    } else {
        COPY_DOWN(s8, size);
    }
    return dst;
}

void *Mem_set(void *dst, s32 value, u32 size)
{
    u8 c = value;
    u8 *to;

    if (size < 0x20) {
        to = dst;
        while (size) {
            *to++ = c;
            size--;
        }
        return dst;
    } else {
        register u32 align;
        register u32 pair;
        register u128 pattern;

        to = dst;
        align = (0x10 - (u32)to) & 0xF;
        while (0 < (s32)align) {
            *to++ = c;
            size--;
            align--;
        }
#ifdef __MWERKS__
        {
            register u32 b = c;
            asm {
                sll $8, b, 8
                or $8, $8, b
                pcpyh $8, $8
                pcpyld pattern, $8, $8
            }
        }
#else
        pattern.lo = pattern.hi = c * 0x0101010101010101ULL;
#endif
        while (size > 0x3F) {
            ((u128 *)to)[0] = pattern;
            ((u128 *)to)[1] = pattern;
            ((u128 *)to)[2] = pattern;
            ((u128 *)to)[3] = pattern;
            to += 0x40;
            size -= 0x40;
        }
        while (size > 0xF) {
            *(u128 *)to = pattern;
            to += 0x10;
            size -= 0x10;
        }
        while (size) {
            *to++ = c;
            size--;
        }
        return dst;
    }
}

GLOBAL(u32 gCurrentMem);
GLOBAL(u32 gHighWaterMarkMem);
