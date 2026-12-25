/*
 * This file declares the data that all physical objects that move have, for example vehicles and
 * tumblers. It defines the flags for the condition of an object, for example on the ground, in
 * water or in a twister. The declarations include the functions that start, simulate and
 * destroy an object.
 */

#ifndef UPHYOBJ_H
#define UPHYOBJ_H
#include "types.h"

#include "uvehicle.h"

typedef struct PhysicalObject {
    u8                unk_00[0xC];
    Physics          *body;
    VehicleCollision *collision;
    VehicleAssembly  *assembly;
    void             *other;
    s32               flags;
    f32               removeTimer;
    f32               tipTimer;
    f32               unk_28;
    f32               ceiling;
    void             *unk_30;
} PhysicalObject;

#define OBJECT_MADE_TWISTER 0x00000001
#define OBJECT_RAMMED     0x00008000
#ifdef VERSION_RELEASE
#define OBJECT_TIPPED_FLAGS (OBJECT_TIPPED | OBJECT_RAMMED)
#else
#define OBJECT_TIPPED_FLAGS OBJECT_TIPPED
#endif
#define OBJECT_HEAVY      0x00010000
#define OBJECT_SPINS_CARS 0x00020000
#define OBJECT_REPLACED   0x00040000
#define OBJECT_RESTING    0x00080000
#define OBJECT_FLOATS     0x00100000
#define OBJECT_CEILING    0x00200000
#define OBJECT_SHOCKED    0x00400000
#define OBJECT_REMOVE     0x00800000
#define OBJECT_VEHICLE    0x01000000
#define OBJECT_TIPPED     0x02000000
#define OBJECT_TUMBLING   0x04000000
#define OBJECT_SETTLED    0x08000000
#define OBJECT_ON_GROUND  0x10000000
#define OBJECT_LOOSE      0x20000000
#define OBJECT_IN_TWISTER 0x40000000

void PhysicalObject_Destroy(PhysicalObject *self);
u8   PhysicalObject_Simulate(PhysicalObject *self, f32 dt);
void PhysicalObject_Init(PhysicalObject *self, s32 ceiling);
void PhysicalObject_UpdateCeiling(f32 offset, f32 dt, Physics *body, VehicleCollision *collision, f32 *ceiling, s32 slowly);

#endif
