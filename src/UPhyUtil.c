/*
 * This file rotates a matrix about a vector in world space. The length of the vector is the
 * angle of the rotation. The file also makes the axes of the matrix perpendicular again. The
 * physics module uses it to turn the physical bodies.
 */

#include "types.h"
#include "umath.h"
#include "vu0cross.h"

void PhysicsUtil_RotateMatrixAboutWorldVector(Mat44 *matrix, Vec4 *rotation)
{
    Vec4 dots;
    Vec4 across;
    Vec4 cross;
    Vec4 along;
    Vec4 a;
    Vec4 b;
    s32 order[3];
    f32 angle;
    f32 inv;
    f32 *table;
    f32 s;
    f32 c;
    s32 index;
    s32 i;
    s32 axis;

    angle = Vec_Length(rotation);
    if (AbsFloat(angle) < 0.00031415925f) {
        return;
    }
    inv = 1.0f / angle;
    dots.x = inv * (matrix->row[0].x * rotation->x + matrix->row[0].y * rotation->y + matrix->row[0].z * rotation->z);
    dots.y = inv * (matrix->row[1].x * rotation->x + matrix->row[1].y * rotation->y + matrix->row[1].z * rotation->z);
    dots.z = inv * (matrix->row[2].x * rotation->x + matrix->row[2].y * rotation->y + matrix->row[2].z * rotation->z);
    dots.w = 0.0f;
    table = MA_fpSinTable_g;
    index = FloatToInt(ANGLE_UNITS * angle);
    s = table[index & 0x3FFF];
    c = table[(index + 0x1000) & 0x3FFF];
    if (AbsFloat(dots.x) < AbsFloat(dots.y)) {
        if (AbsFloat(dots.y) < AbsFloat(dots.z)) {
            order[0] = 0;
            order[1] = 1;
            order[2] = 2;
        } else {
            order[0] = 2;
            order[1] = 0;
            order[2] = 1;
        }
    } else if (AbsFloat(dots.x) < AbsFloat(dots.z)) {
        order[0] = 0;
        order[1] = 1;
        order[2] = 2;
    } else {
        order[0] = 1;
        order[1] = 2;
        order[2] = 0;
    }
    for (i = 0; i < 2; i++) {
        axis = order[i];
        Vec_Scale(&along, rotation, (&dots.x)[axis]);
        Vec_Scale(&along, &along, inv);
        Vec_Sub(&across, &along, &matrix->row[axis]);
        Vec_Cross(&cross, &across, rotation);
        Vec_Scale(&cross, &cross, -inv);
        Vec_Scale(&a, &across, c);
        Vec_Scale(&b, &cross, s);
        Vec_Add(&a, &b, &a);
        Vec_Add(&matrix->row[axis], &along, &a);
        Vec_Normalize(&matrix->row[axis], &matrix->row[axis]);
    }
    Vec_CrossInto(&matrix->row[order[0]], &matrix->row[order[1]], &matrix->row[order[2]]);
    Vec_Normalize(&matrix->row[order[2]], &matrix->row[order[2]]);
}
