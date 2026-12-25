/*
 * This file contains a helper function for the compiler. It changes an unsigned 64-bit integer
 * to a floating-point number.
 */

#include "types.h"

f32 __floatdisf(s64 x);

f32 _f_ulltof(u64 x)
{
    f32 half;

    if ((s64)x > 0) {
        return __floatdisf(x);
    }
    half = __floatdisf(x >> 1 | (x & 1));
    return half + half;
}
