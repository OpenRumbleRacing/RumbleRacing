/*
 * This file declares the sine table and the arc tangent function. It also contains the value
 * of pi and the factor that changes radians to an index of the sine table.
 */

#ifndef UMATH_H
#define UMATH_H
#include "types.h"
#include "vu0.h"

#define PI 3.1415927f

#define ANGLE_UNITS 2607.5945f

extern f32 *MA_fpSinTable_g;

void MF_vInitModule(void);
void MF_vCloseModule(void);
f32  float_Atan(f32 x);

static inline s32 AbsInt(s32 x)
{
    s32 sign = x >> 31;

    return sign ^ (sign + x);
}

static inline void SinCos(f32 angle, f32 *s, f32 *c)
{
    f32 *table = MA_fpSinTable_g;
    s32 index = FloatToInt(ANGLE_UNITS * angle);

    *s = table[index & 0x3FFF];
    *c = table[(index + 0x1000) & 0x3FFF];
}

static inline f32 Atan2(f32 x, f32 z)
{
    f32 ratio;

    if (z == 0.0f) {
        if (x < 0.0f) {
            return -PI / 2.0f;
        }
        return PI / 2.0f;
    }
    ratio = x / z;
    if (z < 0.0f) {
        if (x < 0.0f) {
            return float_Atan(ratio) - PI;
        }
        return PI + float_Atan(ratio);
    }
    return float_Atan(ratio);
}

static inline f32 Vec_GetYaw(const Vec4 *v)
{
    f32 z = v->z;
    f32 ratio;

    if (z == 0.0f)
    {
        if (v->x < 0.0f)
        {
            return -PI / 2.0f;
        }
        return PI / 2.0f;
    }
    ratio = v->x / z;
    if (z < 0.0f)
    {
        if (v->x < 0.0f)
        {
            return float_Atan(ratio) - PI;
        }
        return PI + float_Atan(ratio);
    }
    return float_Atan(ratio);
}

void mat44flt_ExtractEulerAngles(Mat44 *matrix, f32 *a, f32 *b, f32 *c);
void mat44flt_BuildClipMatrix(Mat44 *m, f32 distance, f32 nearZ, f32 farZ, f32 halfW, f32 halfH);
void mat44flt_BuildScreenMatrix(Mat44 *m, f32 distance, f32 scaleX, f32 scaleY, f32 centerX, f32 centerY, f32 zMin, f32 zMax, f32 nearZ, f32 farZ);
void MF_vInitOnce(void);
void MF_vCloseOnce(void);

#endif
