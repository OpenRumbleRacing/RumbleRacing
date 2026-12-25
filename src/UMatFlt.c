/*
 * This file contains matrix functions. It makes a rotation matrix from three angles, and it
 * gets the three angles from a matrix. It also transposes a rotation and makes the clip and
 * screen matrices of a camera. The cameras, the scenery and the effects use these functions.
 */

#include "types.h"
#include "umath.h"
#include "vu0.h"

f32 asinf(f32 x);

#ifdef __MWERKS__
#define MAT_FROM_SINES(d, a, b, c) \
    asm { \
        .set noreorder; \
        lqc2 vf5, 0(a); \
        lqc2 vf6, 0(b); \
        lqc2 vf7, 0(c); \
        vcallms 0x2C0; \
        vnop; \
        sqc2 vf25, 0(d); \
        sqc2 vf26, 0x10(d); \
        sqc2 vf27, 0x20(d); \
        .set reorder; \
    }
#endif

static inline f32 TableCos(f32 angle)
{
    return MA_fpSinTable_g[FloatToInt(4096.0f + ANGLE_UNITS * angle) & 0x3FFF];
}

void mat44flt_EulerAngles(Mat44 *matrix, f32 a, f32 b, f32 c)
{
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vec4 *sinesX;
    Vec4 *sinesY;
    Vec4 *sinesZ;
    Mat44 *out;

    sinesX = &x;
    ClearQuad(sinesX);
    sinesY = &y;
    ClearQuad(sinesY);
    sinesZ = &z;
    ClearQuad(sinesZ);
    SinCos(a, &x.x, &x.z);
    SinCos(b, &y.z, &y.y);
    SinCos(c, &z.y, &z.x);
    out = matrix;
    MAT_FROM_SINES(out, sinesX, sinesY, sinesZ);
}

void mat44flt_ExtractEulerAngles(Mat44 *matrix, f32 *a, f32 *b, f32 *c)
{
    f32 yaw;
    f32 pitch;
    f32 roll;

    if (matrix->row[2].z != 0.0f) {
        yaw = Atan2(matrix->row[2].x, matrix->row[2].z);
        pitch = -asinf(matrix->row[2].y);
        if (matrix->row[1].y != 0.0f) {
            roll = Atan2(matrix->row[0].y, matrix->row[1].y);
        } else if (matrix->row[0].y != 0.0f) {
            if (matrix->row[0].y * TableCos(pitch) > 0.0f) {
                roll = PI / 2.0f;
            } else {
                roll = -PI / 2.0f;
            }
        }
    } else if (matrix->row[2].x == 0.0f) {
        if (matrix->row[2].y > 0.0f) {
            pitch = -PI / 2.0f;
        } else {
            pitch = PI / 2.0f;
        }
        roll = 0.0f;
        if (matrix->row[0].x == 0.0f) {
            if (matrix->row[0].z > 0.0f) {
                yaw = -PI / 2.0f;
            } else {
                yaw = PI / 2.0f;
            }
        } else {
            /*
             * BUG (release and prototype): The two arguments are the same value, thus the size of the yaw is always
             * 45 or 135 degrees. One argument must be row[0].z. This occurs only when the Z axis of the object is
             * exactly vertical. The fragments of such an object start with an incorrect rotation.
             */
            yaw = -Atan2(matrix->row[0].x, matrix->row[0].x);
        }
    } else {
        pitch = -asinf(matrix->row[2].y);
        if (matrix->row[2].x * TableCos(pitch) > 0.0f) {
            yaw = PI / 2.0f;
        } else {
            yaw = -PI / 2.0f;
        }
        if (matrix->row[1].y != 0.0f) {
            roll = Atan2(matrix->row[0].y, matrix->row[1].y);
        } else {
            if (matrix->row[0].y * TableCos(pitch) > 0.0f) {
                roll = PI / 2.0f;
            } else {
                roll = -PI / 2.0f;
            }
        }
    }
    *a = yaw;
    *c = roll;
    *b = pitch;
}

void mat44flt_Transpose33Into(f32 (*src)[4], f32 (*dst)[4])
{
    dst[0][0] = src[0][0];
    dst[0][1] = src[1][0];
    dst[0][2] = src[2][0];
    dst[1][0] = src[0][1];
    dst[1][1] = src[1][1];
    dst[1][2] = src[2][1];
    dst[2][0] = src[0][2];
    dst[2][1] = src[1][2];
    dst[2][2] = src[2][2];
}

void mat44flt_BuildClipMatrix(Mat44 *m, f32 distance, f32 nearZ, f32 farZ, f32 halfW, f32 halfH)
{
    f32 w = nearZ * halfW / distance;
    f32 h = nearZ * halfH / distance;

    Mat_SetIdentity(m);
    m->row[0].x = 2.0f * nearZ / (w + w);
    m->row[1].y = 2.0f * nearZ / (h + h);
    m->row[2].z = (farZ + nearZ) / (farZ - nearZ);
    m->row[3].z = -2.0f * (farZ * nearZ) / (farZ - nearZ);
    m->row[2].w = 1.0f;
    m->row[3].w = 0.0f;
}

void mat44flt_BuildScreenMatrix(Mat44 *m, f32 distance, f32 scaleX, f32 scaleY, f32 centerX, f32 centerY,
                                f32 zMin, f32 zMax, f32 nearZ, f32 farZ)
{
    Mat44 screen;
    f32 offset;

    Mat_SetIdentity(m);
    Mat_SetIdentity(&screen);
    offset = (-zMax * nearZ + zMin * farZ) / (-nearZ + farZ);
    m->row[0].x = distance;
    m->row[1].y = distance;
    m->row[2].z = 0.0f;
    m->row[3].w = 0.0f;
    m->row[3].z = 1.0f;
    m->row[2].w = 1.0f;
    screen.row[0].x = scaleX;
    screen.row[1].y = scaleY;
    screen.row[2].z = farZ * nearZ * (-zMin + zMax) / (-nearZ + farZ);
    screen.row[3].x = centerX;
    screen.row[3].y = centerY;
    screen.row[3].z = offset;
    Mat_Load(m);
    Mat_MulLoaded(m, &screen);
}

GLOBAL(u8 gmat44fltIdentity[0x40]);
