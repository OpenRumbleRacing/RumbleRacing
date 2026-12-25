/*
 * This file declares the rigid body of the physics module. The body contains the forces, the
 * velocity, the rotation, the mass and the position matrix of an object that moves. The
 * declarations include the functions that make a sphere, a cylinder or a box, add forces to
 * it, and simulate its movement. The vehicle, collision and tumbler modules use this file.
 */

#ifndef UPHYSICS_H
#define UPHYSICS_H
#include "types.h"
#include "vu0.h"

struct Physics;
typedef void (*PhysicsSimulateFunc)(struct Physics *self, f32 dt);

typedef struct Physics {
    Vec4  force;
    Vec4  torque;
    Vec4  lastTorque;
    Vec4  localTorque;
    Vec4  displacement;
    Vec4  lastDisplacement;
    Vec4  velocity;
    Vec4  localVelocity;
    Vec4  spin;
    Vec4  localSpin;
    Mat44 matrix;
    Vec4  centerOffset;
    Vec4  centerShift;
    Vec4  center;
    Vec4  weightForce;
    Vec4  inverseInertia;
    Vec4  inertia;
    PhysicsSimulateFunc simulate;
    s32   flags;
    f32   inertiaLength;
    f32   unk_14C;
    f32   spinSpeed;
    f32   speed;
    f32   gravity;
    f32   maxSpeed;
    f32   weight;
    f32   mass;
    f32   distance;
    f32   forceLength;
    f32   dampening;
    f32   hitMassScale;
    u8    unk_178[8];
} Physics;
ASSERT_SIZE(Physics, 0x180);

typedef Physics BoxPhysics;

#define PHYSICS_FIXED        0x00000001
#define PHYSICS_DISPLACED    0x01000000
#define PHYSICS_MOVING_SLOW  0x04000000
#define PHYSICS_SPINNING_SLOW 0x08000000
#define PHYSICS_MOVING       0x10000000
#define PHYSICS_SPINNING     0x20000000
#define PHYSICS_ASLEEP       0x40000000
#define PHYSICS_LOCAL_TORQUE 0x80000000

typedef struct {
    f32  mass;
    f32  maxSpeed;
    f32  gravity;
    f32  dampening;
    f32  hitMassScale;
    s32  flags;
    u8   unk_18[8];
    Vec4 centerOffset;
} PhysicsInit;

typedef struct {
    PhysicsInit base;
    f32         radius;
} SphericalPhysicsInit;

typedef struct {
    PhysicsInit base;
    f32         radius;
    f32         bottom;
    f32         top;
} CylinderPhysicsInit;

typedef struct {
    u8  unk_00[0x10];
    f32 minX;
    f32 maxX;
    f32 minY;
    f32 maxY;
    f32 minZ;
    f32 maxZ;
} PhysicsBox;

typedef struct {
    PhysicsInit base;
    PhysicsBox *box;
} BoxPhysicsInit;

s32  Physics_Init(Physics *self, PhysicsInit *init);
void Physics_AddTorquingForce(Physics *self, Vec4 *force, Vec4 *arm);
void Physics_AddScaledTorquingForce(f32 scale, Physics *self, Vec4 *force, Vec4 *arm);
void Physics_AddTorquingForceOneAxis(f32 scale, Physics *self, Vec4 *force, Vec4 *arm, s32 axis);
void Physics_AddDampenedStabalizingTorque(f32 scale, Physics *self, Vec4 *axis, Vec4 *target);
void Physics_AddForce(Physics *self, Vec4 *force);
void Physics_AddDampeningForce(Physics *self, f32 amount);
void Physics_UpdatePositionAndOrientationAndDisplace(Physics *self, f32 dt);
void Physics_Simulate(Physics *self, f32 dt, f32 energy);
Physics *SphericalPhysics_Create(SphericalPhysicsInit *init);
s32  CylinderPhysics_Init(Physics *self, CylinderPhysicsInit *init);
Physics *CylinderPhysics_Create(CylinderPhysicsInit *init);
s32  BoxPhysics_Init(Physics *self, BoxPhysicsInit *init);
BoxPhysics *BoxPhysics_Create(BoxPhysicsInit *init);

#define GRAVITY 4.0230584f
#define MPH(x)  (0.0008f * (93.8666f * (x)))

#endif
