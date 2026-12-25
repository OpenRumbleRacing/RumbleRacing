/*
 * This file declares the effect that breaks an object into triangles. A caller gives the
 * object, the speeds, the gravity and the drag of the fragments, and then adds the effect.
 */

#ifndef UFRAG_H
#define UFRAG_H
#include "types.h"

#include "uobject.h"
#include "vu0.h"

#define FRAG_STILL_2   0x00000002
#define FRAG_STILL_4   0x00000004
#define FRAG_DESTROY   0x80000000

typedef struct {
    Object *object;
    s32     flags;
    Vec4    velocity;
    f32     speedMin;
    f32     speedRange;
    f32     riseMin;
    f32     riseRange;
    f32     spinMin;
    f32     spinRange;
    f32     gravity;
    f32     drag;
} FragInit;

struct FragSystem *Frag_Add(FragInit *init);
void Frag_SimulateAll(f32 dt);
void Frag_RenderAll(void);
void Frag_InitModule(void);
void Frag_CloseModule(void);

#endif
