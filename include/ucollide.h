/*
 * This file declares the data for collisions between objects. It describes the box around an
 * object. It also describes the data that a module gives to make a collider: a sphere,
 * a cylinder or a group of eight corners. This data includes the bounce and the friction
 * against other objects, fences and the ground.
 */

#ifndef UCOLLIDE_H
#define UCOLLIDE_H
#include "types.h"

#include "vu0.h"

typedef struct {
    Vec4 middle;
    f32  minX;
    f32  maxX;
    f32  minY;
    f32  maxY;
    f32  minZ;
    f32  maxZ;
    f32  half[3];
    u8   unk_34[0xC];
    Vec4 halfLength;
    s32  longAxis;
    u8   unk_54[0xC];
} ColliderBox;
ASSERT_SIZE(ColliderBox, 0x60);

#define COLLIDER_INIT_FIELDS \
    struct TrkPoly **poly;        \
    ColliderBox   box;            \
    s32           flags;          \
    f32           objectBounce;   \
    f32           objectFriction; \
    f32           fenceBounce; \
    f32           fenceLimit; \
    f32           fenceFriction; \
    f32           fenceTorque; \
    f32           groundBounce; \
    f32           groundLimit; \
    f32           groundFriction; \
    f32           groundTorque;

typedef struct {
    COLLIDER_INIT_FIELDS
} ColliderInit;

typedef struct {
    COLLIDER_INIT_FIELDS
    f32 radius;
} SphericalColliderInit;

typedef struct {
    COLLIDER_INIT_FIELDS
    f32 radius;
    f32 bottom;
    f32 top;
} CylinderColliderInit;

typedef struct {
    COLLIDER_INIT_FIELDS
    Vec4 corners[8];
} VectorClusterColliderInit;
ASSERT_SIZE(VectorClusterColliderInit, 0x120);

void Collider_ProcessAllCollisionPairs(f32 dt);
void Collider_InitModule(void);
void Collider_CloseModule(void);

#endif
