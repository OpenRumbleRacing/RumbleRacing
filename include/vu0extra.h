/*
 * This file contains inline functions for vector and matrix calculations on the VU0 processor.
 * It adds more functions to those in vu0.h, for example to normalize, scale, project and
 * rotate vectors. Some functions do the same calculation with a different sequence of
 * arguments. For other compilers, the file contains the same functions in standard C.
 */

#ifndef VU0EXTRA_H
#define VU0EXTRA_H
#include "vu0.h"

#ifdef __MWERKS__

static inline void Vec_Normalize3(void *d, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        vmul.xyz vf10, vf9, vf9
        vmove.w vf11, vf9
        vaddy.x vf10, vf10, vf10y
        vaddz.x vf10, vf10, vf10z
        vrsqrt Q, vf0w, vf10x
        vwaitq
        vmulq.xyz vf11, vf9, Q
        sqc2 vf11, 0(d)
        .set reorder
    }
}

static inline void Vec_Sub3(void *d, const void *b, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        lqc2 vf11, 0(d)
        vsub.xyz vf11, vf9, vf10
        sqc2 vf11, 0(d)
        .set reorder
    }
}

static inline void Vec_SubTo3(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        lqc2 vf11, 0(d)
        vsub.xyz vf11, vf9, vf10
        sqc2 vf11, 0(d)
        .set reorder
    }
}

static inline void Vec_AddScaled3(void *d, const void *b, const void *a, f32 s)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, s
        qmtc2 $8, vf11
        vmove.w vf12, vf9
        vaddax.xyz ACC, vf9, vf0x
        vmaddx.xyz vf12, vf10, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}

static inline void Vec_AddScaled3To(void *d, const void *a, const void *b, f32 s)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, s
        qmtc2 $8, vf11
        vmove.w vf12, vf9
        vaddax.xyz ACC, vf9, vf0x
        vmaddx.xyz vf12, vf10, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}

static inline void Vec_AddInto(const void *a, const void *b, void *d)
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

static inline void Vec_ScaleTo(const void *a, void *d, f32 s)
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

static inline void Vec_ScaleBy(void *d, f32 s, const void *a)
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

static inline void Vec_Scale3To(const void *a, void *d, f32 s)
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

static inline void Vec_SquareDifference(void *d, const void *b, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vsub.xyz vf10, vf9, vf10
        vmul.xyz vf10, vf10, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_Project(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vmul.xyz vf11, vf9, vf10
        vaddy.x vf11, vf11, vf11y
        vaddz.x vf11, vf11, vf11z
        vmulx.xyzw vf10, vf10, vf11x
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_RotateLoaded(void *d, const void *v)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(v)
        vmove.w vf10, vf9
        vmulax.xyz ACC, vf1, vf9x
        vmadday.xyz ACC, vf2, vf9y
        vmaddz.xyz vf10, vf3, vf9z
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_RotateLoadedArray(s32 n, void *d, const void *v)
{
    asm volatile {
        .set noreorder
        lqc2 vf9, 0(v)
    loop:
        vmulax.xyz ACC, vf1, vf9x
        vmadday.xyz ACC, vf2, vf9y
        vmaddz.xyz vf10, vf3, vf9z
        vmove.w vf10, vf9
        lqc2 vf9, 0x10(v)
        addiu n, n, -1
        addiu v, v, 0x10
        addiu d, d, 0x10
        bgtz n, loop
        sqc2 vf10, -0x10(d)
        .set reorder
    }
}

static inline void Vec_InverseRotateLoadedTo(void *d, const void *v)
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

static inline void Mat_ScaleRows(void *d, const void *m, const void *scale)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(scale)
        lqc2 vf10, 0(m)
        vmulx.xyzw vf12, vf10, vf9x
        lqc2 vf11, 0x10(m)
        sqc2 vf12, 0(d)
        vmuly.xyzw vf13, vf11, vf9y
        lqc2 vf10, 0x20(m)
        sqc2 vf13, 0x10(d)
        vmulz.xyzw vf12, vf10, vf9z
        sqc2 vf12, 0x20(d)
        .set reorder
    }
}

static inline void Mat_InvertAndLoad(void *d, const void *m)
{
    asm {
        .set noreorder
        lqc2 vf15, 0(m)
        lqc2 vf16, 0x10(m)
        lqc2 vf17, 0x20(m)
        lqc2 vf18, 0x30(m)
        vcallms 0x318
        vnop
        sqc2 vf1, 0(d)
        sqc2 vf2, 0x10(d)
        sqc2 vf3, 0x20(d)
        sqc2 vf4, 0x30(d)
        .set reorder
    }
}

static inline void Mat_Load2(const void *m)
{
    asm {
        .set noreorder
        lqc2 vf5, 0(m)
        lqc2 vf6, 0x10(m)
        lqc2 vf7, 0x20(m)
        lqc2 vf8, 0x30(m)
        .set reorder
    }
}

static inline void Vec_TransformLoaded2(void *d, const void *v)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(v)
        vmulax.xyzw ACC, vf5, vf9x
        vmadday.xyzw ACC, vf6, vf9y
        vmaddaz.xyzw ACC, vf7, vf9z
        vmaddw.xyzw vf10, vf8, vf9w
        sqc2 vf10, 0(d)
        .set reorder
    }
}

#else

static inline void Vec_Normalize3(void *d, const void *a)
{
    const f32 *p = a;

    Vec_Scale3(d, a, 1.0f / sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]));
}

static inline void Vec_Sub3(void *d, const void *b, const void *a)
{
    f32 *o = d;
    const f32 *p = a, *q = b;

    o[0] = p[0] - q[0];
    o[1] = p[1] - q[1];
    o[2] = p[2] - q[2];
}

static inline void Vec_SubTo3(void *d, const void *a, const void *b)
{
    Vec_Sub3(d, b, a);
}

static inline void Vec_AddScaled3(void *d, const void *b, const void *a, f32 s)
{
    f32 *o = d;
    const f32 *p = a, *q = b;

    o[0] = p[0] + q[0] * s;
    o[1] = p[1] + q[1] * s;
    o[2] = p[2] + q[2] * s;
    o[3] = p[3];
}

static inline void Vec_AddScaled3To(void *d, const void *a, const void *b, f32 s)
{
    Vec_AddScaled3(d, b, a, s);
}

static inline void Vec_AddInto(const void *a, const void *b, void *d)
{
    Vec_AddTo(d, a, b);
}

static inline void Vec_ScaleTo(const void *a, void *d, f32 s)
{
    Vec_Scale(d, a, s);
}

static inline void Vec_ScaleBy(void *d, f32 s, const void *a)
{
    Vec_Scale(d, a, s);
}

static inline void Vec_Scale3To(const void *a, void *d, f32 s)
{
    Vec_Scale3(d, a, s);
}

static inline void Vec_SquareDifference(void *d, const void *b, const void *a)
{
    f32 *o = d;
    const f32 *p = a, *q = b;
    s32 i;

    for (i = 0; i < 3; i++) {
        o[i] = (p[i] - q[i]) * (p[i] - q[i]);
    }
    o[3] = q[3];
}

static inline void Vec_Project(void *d, const void *a, const void *b)
{
    const f32 *p = a, *q = b;

    Vec_Scale(d, b, p[0] * q[0] + p[1] * q[1] + p[2] * q[2]);
}

static inline void Vec_RotateLoaded(void *d, const void *v)
{
    const Vec4 *p = v;
    Vec4 r = *p;
    f32 w = r.w;

    r.w = 0.0f;
    Vec_TransformLoaded(&r, &r);
    r.w = w;
    *(Vec4 *)d = r;
}

static inline void Vec_RotateLoadedArray(s32 n, void *d, const void *v)
{
    Vec4 *out = d;
    const Vec4 *in = v;

    for (; n > 0; n--) {
        Vec_RotateLoaded(out++, in++);
    }
}

static inline void Vec_InverseRotateLoadedTo(void *d, const void *v)
{
    Vec_InverseRotateLoaded(v, d);
}

static inline void Mat_ScaleRows(void *d, const void *m, const void *scale)
{
    Vec4 s = *(const Vec4 *)scale;

    Vec_Scale(&((Mat44 *)d)->row[0], &((const Mat44 *)m)->row[0], s.x);
    Vec_Scale(&((Mat44 *)d)->row[1], &((const Mat44 *)m)->row[1], s.y);
    Vec_Scale(&((Mat44 *)d)->row[2], &((const Mat44 *)m)->row[2], s.z);
}

static inline void Mat_InvertAndLoad(void *d, const void *m)
{
    const Mat44 *s = m;
    Mat44 r;

    r.row[0].x = s->row[0].x;
    r.row[0].y = s->row[1].x;
    r.row[0].z = s->row[2].x;
    r.row[0].w = 0.0f;
    r.row[1].x = s->row[0].y;
    r.row[1].y = s->row[1].y;
    r.row[1].z = s->row[2].y;
    r.row[1].w = 0.0f;
    r.row[2].x = s->row[0].z;
    r.row[2].y = s->row[1].z;
    r.row[2].z = s->row[2].z;
    r.row[2].w = 0.0f;
    r.row[3].x = -(s->row[3].x * r.row[0].x + s->row[3].y * r.row[1].x + s->row[3].z * r.row[2].x);
    r.row[3].y = -(s->row[3].x * r.row[0].y + s->row[3].y * r.row[1].y + s->row[3].z * r.row[2].y);
    r.row[3].z = -(s->row[3].x * r.row[0].z + s->row[3].y * r.row[1].z + s->row[3].z * r.row[2].z);
    r.row[3].w = 1.0f;
    Mat_Copy(d, &r);
    Mat_Load(&r);
}

#define sLoadedMatrix2 (*(Mat44 *)0x003E0200)

static inline void Mat_Load2(const void *m)
{
    Mat_Copy(&sLoadedMatrix2, m);
}

static inline void Vec_TransformLoaded2(void *d, const void *v)
{
    f32 *o = d;
    const f32 *m = &sLoadedMatrix2.row[0].x;
    Vec4 t = *(const Vec4 *)v;
    s32 i;

    for (i = 0; i < 4; i++) {
        o[i] = t.x * m[i] + t.y * m[4 + i] + t.z * m[8 + i] + t.w * m[12 + i];
    }
}

#endif

static inline f32 Vec_Dot(const Vec4 *a, const Vec4 *b)
{
    return a->x * b->x + a->y * b->y + a->z * b->z + a->w * b->w;
}

static inline f32 Vec_Dot3(const Vec4 *a, const Vec4 *b)
{
    return a->x * b->x + a->y * b->y + a->z * b->z;
}

static inline f32 Vec_Length3(const Vec4 *v)
{
    return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
}

static inline void Vec_Negate3(Vec4 *d, const Vec4 *a)
{
    d->x = -a->x;
    d->y = -a->y;
    d->z = -a->z;
    d->w = a->w;
}

#endif
