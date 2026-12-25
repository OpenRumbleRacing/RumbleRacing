/*
 * This file contains two inline functions that calculate the cross product of two vectors on
 * the VU0 processor. They do the same calculation as the function in vu0.h, but the sequence
 * of their arguments is different.
 */

#ifndef VU0CROSS_H
#define VU0CROSS_H
#include "vu0.h"

#ifdef __MWERKS__
static inline void Vec_CrossTo(void *d, const void *b, const void *a)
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

static inline void Vec_CrossInto(const void *a, const void *b, void *d)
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
#else
static inline void Vec_CrossTo(void *d, const void *b, const void *a)
{
    Vec_Cross(d, a, b);
}

static inline void Vec_CrossInto(const void *a, const void *b, void *d)
{
    Vec_Cross(d, a, b);
}
#endif

#endif
