/*
 * This file defines the vector type and the matrix type of the game. It also contains short
 * inline functions for vector and matrix calculations. With the original compiler, these
 * functions use VU0 instructions. With other compilers, they use C code. Most modules that
 * calculate positions, directions or transformations use this file.
 */

#ifndef VU0_H
#define VU0_H
#include "types.h"

typedef struct {
    f32 x, y, z, w;
} __attribute__((aligned(16))) Vec4;

typedef struct {
    Vec4 row[4];
} Mat44;

#ifdef __MWERKS__

static inline f32 sqrtf(f32 x)
{
    register f32 r;

    asm volatile {
        sqrt.s r, x
    }
    return r;
}

static inline f32 AbsFloat(f32 x)
{
    register f32 r;

    asm volatile {
        abs.s r, x
    }
    return r;
}

static inline void Vec_SetOrigin(void *d)
{
    asm {
        .set noreorder
        sqc2 vf0, 0(d)
        .set reorder
    }
}

static inline void Vec_Add(void *d, const void *b, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vadd.xyzw vf10, vf9, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_AddTo(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vadd.xyzw vf10, vf9, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_Sub(void *d, const void *b, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vsub.xyzw vf10, vf9, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_SubTo(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vsub.xyzw vf10, vf9, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_Mul(void *d, const void *b, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vmul.xyzw vf10, vf9, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_Scale(void *d, const void *a, f32 s)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        mfc1 $8, s
        qmtc2 $8, vf11
        vmulx.xyzw vf12, vf9, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}

static inline void Vec_Scale3(void *d, const void *a, f32 s)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        mfc1 $8, s
        qmtc2 $8, vf11
        vmove.w vf12, vf9
        vmulx.xyz vf12, vf9, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}

static inline void Vec_AddScaled(void *d, const void *b, const void *a, f32 s)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, s
        qmtc2 $8, vf11
        vaddax.xyzw ACC, vf9, vf0x
        vmaddx.xyzw vf12, vf10, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}

static inline void Vec_AddScaledTo(void *d, const void *a, const void *b, f32 s)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, s
        qmtc2 $8, vf11
        vaddax.xyzw ACC, vf9, vf0x
        vmaddx.xyzw vf12, vf10, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}

static inline void Vec_Combine(void *d, const void *b, const void *a, f32 t, f32 s)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, s
        mfc1 $9, t
        qmtc2 $8, vf11
        qmtc2 $9, vf12
        vmulax.xyzw ACC, vf9, vf11x
        vmaddx.xyzw vf13, vf10, vf12x
        sqc2 vf13, 0(d)
        .set reorder
    }
}

static inline void Vec_Normalize(void *d, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        vmul.xyzw vf10, vf9, vf9
        vaddy.x vf10, vf10, vf10y
        vaddz.x vf10, vf10, vf10z
        vaddw.x vf10, vf10, vf10w
        vrsqrt Q, vf0w, vf10x
        vwaitq
        vmulq.xyzw vf11, vf9, Q
        sqc2 vf11, 0(d)
        .set reorder
    }
}

static inline void Vec_Cross(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vsub.w vf11, vf11, vf11
        vopmula.xyz ACC, vf9, vf10
        vopmsub.xyz vf11, vf10, vf9
        sqc2 vf11, 0(d)
        .set reorder
    }
}

static inline void Mat_SetIdentity(void *m)
{
    asm {
        .set noreorder
        pand $8, $0, $0
        lui $8, 0x3F80
        sq $8, 0(m)
        pextlw $8, $8, $0
        sq $8, 0x10(m)
        pextlw $9, $0, $8
        sq $9, 0x20(m)
        pextlw $9, $8, $0
        sq $9, 0x30(m)
        .set reorder
    }
}

static inline void Mat_Copy(void *d, const void *s)
{
    asm {
        .set noreorder
        lq $8, 0(s)
        lq $9, 0x10(s)
        sq $8, 0(d)
        lq $8, 0x20(s)
        sq $9, 0x10(d)
        lq $9, 0x30(s)
        sq $8, 0x20(d)
        sq $9, 0x30(d)
        .set reorder
    }
}

static inline void Mat_CopyTo(const void *s, void *d)
{
    asm {
        .set noreorder
        lq $8, 0(s)
        lq $9, 0x10(s)
        sq $8, 0(d)
        lq $8, 0x20(s)
        sq $9, 0x10(d)
        lq $9, 0x30(s)
        sq $8, 0x20(d)
        sq $9, 0x30(d)
        .set reorder
    }
}

static inline void Mat_Load(const void *m)
{
    asm {
        .set noreorder
        lqc2 vf1, 0(m)
        lqc2 vf2, 0x10(m)
        lqc2 vf3, 0x20(m)
        lqc2 vf4, 0x30(m)
        .set reorder
    }
}

static inline void Mat_MulLoaded(void *d, const void *m)
{
    asm {
        .set noreorder
        lqc2 vf5, 0(m)
        lqc2 vf6, 0x10(m)
        lqc2 vf7, 0x20(m)
        lqc2 vf8, 0x30(m)
        vcallms 0
        vnop
        sqc2 vf9, 0(d)
        sqc2 vf10, 0x10(d)
        sqc2 vf11, 0x20(d)
        sqc2 vf12, 0x30(d)
        .set reorder
    }
}

static inline void Vec_TransformLoaded(void *d, const void *v)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(v)
        vmulax.xyzw ACC, vf1, vf9x
        vmadday.xyzw ACC, vf2, vf9y
        vmaddaz.xyzw ACC, vf3, vf9z
        vmaddw.xyzw vf10, vf4, vf9w
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_InverseRotateLoaded(const void *v, void *d)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(v)
        vcallms 0x160
        vnop
        sqc2 vf10, 0(d)
        .set reorder
    }
}

#else

static inline f32 sqrtf(f32 x)
{
    f32 r;

    __asm__("sqrt.s %0, %1" : "=f"(r) : "f"(x));
    return r;
}

static inline f32 AbsFloat(f32 x)
{
    return __builtin_fabsf(x);
}

#define sLoadedMatrix (*(Mat44 *)0x003E0000)

static inline void Mat_Copy(void *d, const void *s)
{
    *(Mat44 *)d = *(const Mat44 *)s;
}

static inline void Mat_CopyTo(const void *s, void *d)
{
    Mat_Copy(d, s);
}

static inline void Mat_Load(const void *m)
{
    Mat_Copy(&sLoadedMatrix, m);
}

static inline void Vec_TransformLoaded(void *d, const void *v)
{
    const f32 *p = v, *m = &sLoadedMatrix.row[0].x;
    f32 r[4];
    s32 i;

    for (i = 0; i < 4; i++) {
        r[i] = p[0] * m[i] + p[1] * m[4 + i] + p[2] * m[8 + i] + p[3] * m[12 + i];
    }
    *(Vec4 *)d = *(Vec4 *)r;
}

static inline void Mat_MulLoaded(void *d, const void *m)
{
    const f32 *a = &sLoadedMatrix.row[0].x, *b = m;
    f32 r[16];
    s32 i, j;

    for (i = 0; i < 16; i += 4) {
        for (j = 0; j < 4; j++) {
            r[i + j] = a[i] * b[j] + a[i + 1] * b[4 + j] + a[i + 2] * b[8 + j] + a[i + 3] * b[12 + j];
        }
    }
    Mat_Copy(d, r);
}

static inline void Vec_SetOrigin(void *d)
{
    f32 *o = d;

    o[0] = 0.0f;
    o[1] = 0.0f;
    o[2] = 0.0f;
    o[3] = 1.0f;
}

static inline void Vec_AddScaled(void *d, const void *b, const void *a, f32 s)
{
    f32 *o = d;
    const f32 *p = a, *q = b;
    s32 i;

    for (i = 0; i < 4; i++) {
        o[i] = p[i] + q[i] * s;
    }
}

static inline void Vec_Add(void *d, const void *b, const void *a)
{
    Vec_AddScaled(d, b, a, 1.0f);
}

static inline void Vec_AddScaledTo(void *d, const void *a, const void *b, f32 s)
{
    Vec_AddScaled(d, b, a, s);
}

static inline void Vec_AddTo(void *d, const void *a, const void *b)
{
    Vec_Add(d, b, a);
}

static inline void Vec_Sub(void *d, const void *b, const void *a)
{
    Vec_AddScaled(d, b, a, -1.0f);
}

static inline void Vec_SubTo(void *d, const void *a, const void *b)
{
    Vec_Sub(d, b, a);
}

static inline void Vec_Mul(void *d, const void *b, const void *a)
{
    f32 *o = d;
    const f32 *p = a, *q = b;
    s32 i;

    for (i = 0; i < 4; i++) {
        o[i] = p[i] * q[i];
    }
}

static inline void Vec_Scale(void *d, const void *a, f32 s)
{
    f32 *o = d;
    const f32 *p = a;
    s32 i;

    for (i = 0; i < 4; i++) {
        o[i] = p[i] * s;
    }
}

static inline void Vec_Scale3(void *d, const void *a, f32 s)
{
    f32 *o = d;
    const f32 *p = a;

    o[0] = p[0] * s;
    o[1] = p[1] * s;
    o[2] = p[2] * s;
    o[3] = p[3];
}

static inline void Vec_InverseRotateLoaded(const void *v, void *d)
{
    const f32 *p = v, *m = &sLoadedMatrix.row[0].x;
    Vec4 r;

    r.x = p[0] * m[0] + p[1] * m[1] + p[2] * m[2];
    r.y = p[0] * m[4] + p[1] * m[5] + p[2] * m[6];
    r.z = p[0] * m[8] + p[1] * m[9] + p[2] * m[10];
    r.w = p[3];
    *(Vec4 *)d = r;
}

static inline void Vec_Combine(void *d, const void *b, const void *a, f32 t, f32 s)
{
    Vec4 v;

    Vec_Scale(&v, a, s);
    Vec_AddScaled(d, b, &v, t);
}

static inline void Vec_Normalize(void *d, const void *a)
{
    const f32 *p = a;

    Vec_Scale(d, a, 1.0f / sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2] + p[3] * p[3]));
}

static inline void Vec_Cross(void *d, const void *a, const void *b)
{
    const f32 *p = a, *q = b;
    Vec4 v;

    v.x = p[1] * q[2] - p[2] * q[1];
    v.y = p[2] * q[0] - p[0] * q[2];
    v.z = p[0] * q[1] - p[1] * q[0];
    v.w = 0.0f;
    *(Vec4 *)d = v;
}

static inline void Mat_SetIdentity(void *m)
{
    f32 *o = m;
    s32 i;

    for (i = 0; i < 16; i++) {
        o[i] = i % 5 == 0 ? 1.0f : 0.0f;
    }
}

#endif

static inline f32 Vec_Length(const Vec4 *v)
{
    return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z + v->w * v->w);
}

#endif
