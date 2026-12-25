/*
 * This file calculates the movement of rigid bodies. It adds the forces and torques on a body,
 * then calculates its new speed, spin, position and direction. It contains one type of body
 * for spheres, one for cylinders and one for boxes. The vehicles, the loose objects and some
 * cameras use these bodies.
 */

#include "types.h"

#include "ucirc.h"
#include "umath.h"
#include "uphysics.h"
#include "vu0extra.h"

#define MAX_SPIN_SPEED (2.2f * PI)

void PhysicsUtil_RotateMatrixAboutWorldVector(Mat44 *matrix, Vec4 *rotation);

#ifdef __MWERKS__
static inline void Vec_InverseRotateLast(void *d, const void *v)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(v)
        vmove.w vf10, vf9
        vmulax.xyz ACC, vf5, vf9x
        vmadday.xyz ACC, vf6, vf9y
        vmaddz.xyz vf10, vf7, vf9z
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_MulTo(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vmul.xyzw vf10, vf9, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Vec_Square(void *d, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        vmove.xyzw vf10, vf9
        vmul.xyzw vf10, vf9, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}
#else
static inline void Vec_InverseRotateLast(void *d, const void *v)
{
    Vec_InverseRotateLoaded(v, d);
}

static inline void Vec_MulTo(void *d, const void *a, const void *b)
{
    Vec_Mul(d, b, a);
}

static inline void Vec_Square(void *d, const void *a)
{
    Vec_Mul(d, a, a);
}
#endif

s32 Physics_Init(Physics *self, PhysicsInit *init)
{
    self->flags = init->flags;
    ClearQuad(&self->force);
    CopyQuad(&self->lastTorque, &self->torque);
    ClearQuad(&self->torque);
    ClearQuad(&self->displacement);
    if (self->flags & PHYSICS_LOCAL_TORQUE) {
        ClearQuad(&self->localTorque);
        self->flags &= ~PHYSICS_LOCAL_TORQUE;
    }
    ClearQuad(&self->lastDisplacement);
    ClearQuad(&self->localTorque);
    ClearQuad(&self->spin);
    ClearQuad(&self->localSpin);
    ClearQuad(&self->velocity);
    ClearQuad(&self->localVelocity);
    Vec_SetOrigin(&self->centerShift);
    self->spinSpeed = 0.0f;
    self->speed = 0.0f;
    CopyQuad(&self->centerOffset, &init->centerOffset);
    self->forceLength = 0.0f;
    Mat_SetIdentity(&self->matrix);
    self->dampening = init->dampening;
    self->distance = 0.0f;
    self->unk_14C = 4.0f;
    self->maxSpeed = init->maxSpeed;
    self->mass = init->mass;
    self->hitMassScale = init->hitMassScale;
    self->weight = init->mass * init->gravity;
    self->gravity = init->gravity;
    self->weightForce.x = 0.0f;
    self->weightForce.y = -self->weight;
    self->weightForce.z = 0.0f;
    self->weightForce.w = 0.0f;
    return 1;
}

void Physics_AddTorquingForce(Physics *self, Vec4 *force, Vec4 *arm)
{
    Vec4 torque;

    Vec_Add(&self->force, force, &self->force);
    Vec_Cross(&torque, arm, force);
    Vec_Add(&self->torque, &torque, &self->torque);
}

void Physics_AddScaledTorquingForce(f32 scale, Physics *self, Vec4 *force, Vec4 *arm)
{
    Vec4 torque;

    Vec_Add(&self->force, force, &self->force);
    Vec_Cross(&torque, arm, force);
    Vec_Scale(&torque, &torque, scale);
    Vec_Add(&self->torque, &torque, &self->torque);
}

void Physics_AddTorquingForceOneAxis(f32 scale, Physics *self, Vec4 *force, Vec4 *arm, s32 axis)
{
    Vec4 torque;

    Vec_Add(&self->force, force, &self->force);
    Vec_Cross(&torque, arm, force);
    Vec_Project(&torque, &torque, &self->matrix.row[axis]);
    Vec_Scale(&torque, &torque, scale);
    Vec_Add(&self->torque, &torque, &self->torque);
}

void Physics_AddDampenedStabalizingTorque(f32 scale, Physics *self, Vec4 *axis, Vec4 *target)
{
    Vec4 torque;
    Vec4 dampening;

    CopyQuadTo(axis, &torque);
    if (torque.x * target->x + torque.y * target->y + torque.z * target->z < 0.0f) {
        Vec_Negate3(&torque, &torque);
    }
    Vec_Cross(&torque, &torque, target);
    Vec_Scale(&torque, &torque, scale);
    Vec_Scale(&dampening, &self->spin, scale / 4.0f);
    Vec_SubTo(&torque, &torque, &dampening);
    Vec_Add(&self->torque, &torque, &self->torque);
}

void Physics_AddForce(Physics *self, Vec4 *force)
{
    Vec_AddTo(&self->force, force, &self->force);
}

void Physics_AddDampeningForce(Physics *self, f32 amount)
{
    Vec4 force;

    Vec_Scale(&force, &self->velocity, -amount);
    Vec_AddTo(&self->force, &force, &self->force);
}

#ifdef VERSION_RELEASE
static inline void Physics_Displace(Physics *self)
{
    if (self->flags & PHYSICS_DISPLACED) {
        Vec_Add(&self->matrix.row[3], &self->matrix.row[3], &self->displacement);
        ClearQuad(&self->displacement);
        self->flags &= ~PHYSICS_DISPLACED;
    }
}
#endif

void Physics_UpdatePositionAndOrientationAndDisplace(Physics *self, f32 dt)
{
    Vec4 step;
    Vec4 arm;
    Vec4 swing;
    Vec4 center;

    if (self->flags & PHYSICS_ASLEEP) {
        return;
    }
    if (!(self->flags & PHYSICS_FIXED)) {
#ifdef VERSION_RELEASE
        Physics_Displace(self);
#else
        Vec_Add(&self->matrix.row[3], &self->matrix.row[3], &self->displacement);
        ClearQuad(&self->displacement);
        CopyQuad(&self->lastDisplacement, &self->displacement);
#endif
        Vec_Scale(&step, &self->spin, dt);
        PhysicsUtil_RotateMatrixAboutWorldVector(&self->matrix, &step);
        Vec_Sub(&arm, &self->matrix.row[3], &self->center);
        Vec_Cross(&swing, &arm, &step);
        Vec_AddTo(&self->matrix.row[3], &self->matrix.row[3], &swing);
        Vec_Scale(&step, &self->velocity, dt);
        self->distance += Vec_Length(&step);
        Vec_AddTo(&self->matrix.row[3], &self->matrix.row[3], &step);
    }
#ifdef VERSION_RELEASE
    if (self->spin.w != 0.0f) {
        self->spin.w = 0.0f;
    }
    if (self->velocity.w != 0.0f) {
        self->velocity.w = 0.0f;
    }
    if (self->matrix.row[0].w != 0.0f) {
        self->matrix.row[0].w = 0.0f;
    }
    if (self->matrix.row[1].w != 0.0f) {
        self->matrix.row[1].w = 0.0f;
    }
    if (self->matrix.row[2].w != 0.0f) {
        self->matrix.row[2].w = 0.0f;
    }
    if (self->matrix.row[3].w != 1.0f) {
        self->matrix.row[3].w = 1.0f;
    }
#endif
    Vec_Add(&center, &self->centerShift, &self->centerOffset);
    center.w = 1.0f;
    Mat_Load(&self->matrix);
    Vec_TransformLoaded(&self->center, &center);
}

void Physics_Simulate(Physics *self, f32 dt, f32 energy)
{
    Vec4 change;
    f32 scale;

#ifdef VERSION_RELEASE
    CopyQuad(&self->lastDisplacement, &self->displacement);
    Physics_Displace(self);
#else
    Vec_Add(&self->matrix.row[3], &self->matrix.row[3], &self->displacement);
    CopyQuadTo(&self->displacement, &self->lastDisplacement);
    ClearQuad(&self->displacement);
#endif
    Vec_AddTo(&self->force, &self->weightForce, &self->force);
    if (self->dampening != 0.0f) {
        scale = -self->dampening;
        Vec_Scale(&change, &self->velocity, scale);
        Vec_AddTo(&self->force, &change, &self->force);
    }
    self->forceLength = Vec_Length(&self->force);
    scale = 1.0f / self->mass;
    Vec_Scale(&change, &self->force, dt);
    Vec_Scale(&change, &change, scale);
    Vec_AddTo(&self->velocity, &self->velocity, &change);
    Mat_Load(&self->matrix);
    Vec_InverseRotateLoaded(&self->velocity, &self->localVelocity);
    if (self->maxSpeed > 0.0f) {
        scale = Vec_Length(&self->velocity);
        if (scale > self->maxSpeed) {
            scale = self->maxSpeed / scale;
            Vec_Scale(&self->velocity, &self->velocity, scale);
        }
    }
    self->spinSpeed = Vec_Length(&self->spin);
    if (self->spinSpeed > MAX_SPIN_SPEED) {
        scale = MAX_SPIN_SPEED / self->spinSpeed;
        Vec_Scale(&self->spin, &self->spin, scale);
        self->spinSpeed = MAX_SPIN_SPEED;
    }
    self->speed = Vec_Length(&self->velocity);
    self->flags &= ~(PHYSICS_MOVING | PHYSICS_MOVING_SLOW);
    if (self->speed > 1.25f) {
        self->flags |= PHYSICS_MOVING;
    } else if (self->speed > 0.3125f) {
        self->flags |= PHYSICS_MOVING_SLOW;
    }
    self->flags &= ~(PHYSICS_SPINNING | PHYSICS_SPINNING_SLOW);
    if (self->spinSpeed > 2.0f * PI) {
        self->flags |= PHYSICS_SPINNING;
    } else if (self->spinSpeed > PI / 4.0f) {
        self->flags |= PHYSICS_SPINNING_SLOW;
    }
}

STATIC void SphericalPhysics_Simulate(Physics *self, f32 dt)
{
    Vec4 change;
    f32 energy;

    if (self->flags & PHYSICS_FIXED) {
        return;
    }
    if (self->flags & PHYSICS_ASLEEP) {
        if (Vec_Length(&self->force) < self->weight) {
            return;
        }
        self->flags &= ~PHYSICS_ASLEEP;
    }
    if (self->flags & PHYSICS_LOCAL_TORQUE) {
        Mat_Load(&self->matrix);
        Vec_RotateLoaded(&change, &self->localTorque);
        Vec_AddTo(&self->torque, &change, &self->torque);
    }
    Vec_Scale(&change, &self->torque, self->inverseInertia.x * dt);
    Vec_AddTo(&self->spin, &self->spin, &change);
    energy = 0.5f * (change.x * change.x + change.y * change.y + change.z * change.z + change.w * change.w);
    Physics_Simulate(self, dt, energy * self->inertia.x);
}

STATIC s32 SphericalPhysics_Init(Physics *self, SphericalPhysicsInit *init)
{
    if (!Physics_Init(self, &init->base)) {
        return 0;
    }
    self->inverseInertia.y = self->inverseInertia.z = self->inverseInertia.x =
        5.0f / (2.0f * self->mass * (init->radius * init->radius));
    self->inertia.y = self->inertia.z = self->inertia.x = 1.0f / self->inverseInertia.x;
    self->inertiaLength = sqrtf(self->inertia.x * self->inertia.x + self->inertia.y * self->inertia.y +
                                self->inertia.z * self->inertia.z);
    self->simulate = SphericalPhysics_Simulate;
    return 1;
}

static inline s32 SphericalPhysics_InitOrFree(Physics *self, SphericalPhysicsInit *init)
{
    if (!SphericalPhysics_Init(self, init)) {
        if (self != NULL) {
            Circular_MemFreeFunc(self);
        }
        return 0;
    }
    return 1;
}

Physics *SphericalPhysics_Create(SphericalPhysicsInit *init)
{
    Physics *self = Circular_MemAllocFunc(sizeof(Physics), 2, OBJECT_ALIGN);

    if (self == NULL) {
        return NULL;
    }
    if (!SphericalPhysics_InitOrFree(self, init)) {
        return NULL;
    }
    return self;
}

STATIC void CylinderPhysics_Simulate(Physics *self, f32 dt)
{
    Vec4 spin;
    Vec4 change;
    Vec4 localTorque;

    if (self->flags & PHYSICS_FIXED) {
        return;
    }
    if (self->flags & PHYSICS_ASLEEP) {
        if (Vec_Length(&self->force) < self->weight) {
            return;
        }
        self->flags &= ~PHYSICS_ASLEEP;
    }
    Mat_Load(&self->matrix);
    Vec_InverseRotateLoadedTo(&localTorque, &self->torque);
    localTorque.w = 0.0f;
    if (self->flags & PHYSICS_LOCAL_TORQUE) {
        Vec_Add(&localTorque, &localTorque, &self->localTorque);
    }
    Vec_Scale(&spin, &localTorque, dt);
    Vec_MulTo(&spin, &self->inverseInertia, &spin);
    Vec_RotateLoaded(&change, &spin);
    Vec_AddTo(&self->spin, &self->spin, &change);
    Vec_Square(&change, &change);
    Physics_Simulate(self, dt, 0.5f * (change.x * self->inertia.x + change.y * self->inertia.y + change.z * self->inertia.z));
}

s32 CylinderPhysics_Init(Physics *self, CylinderPhysicsInit *init)
{
    f32 length = AbsFloat(init->top - init->bottom);

    if (!Physics_Init(self, &init->base)) {
        return 0;
    }
    self->inertia.x = self->inertia.z =
        self->mass * (4.0f * init->radius * init->radius + length * length) / 12.0f;
    self->inertia.y = self->mass * init->radius * init->radius / 2.0f;
    self->inverseInertia.x = 1.0f / self->inertia.x;
    self->inverseInertia.y = 1.0f / self->inertia.y;
    self->inverseInertia.z = 1.0f / self->inertia.z;
    self->inertiaLength = sqrtf(self->inertia.x * self->inertia.x + self->inertia.y * self->inertia.y +
                                self->inertia.z * self->inertia.z);
    self->simulate = CylinderPhysics_Simulate;
    return 1;
}

static inline s32 CylinderPhysics_InitOrFree(Physics *self, CylinderPhysicsInit *init)
{
    if (!CylinderPhysics_Init(self, init)) {
        if (self != NULL) {
            Circular_MemFreeFunc(self);
        }
        return 0;
    }
    return 1;
}

Physics *CylinderPhysics_Create(CylinderPhysicsInit *init)
{
    Physics *self = Circular_MemAllocFunc(sizeof(Physics), 2, OBJECT_ALIGN);

    if (self == NULL) {
        return NULL;
    }
    if (!CylinderPhysics_InitOrFree(self, init)) {
        return NULL;
    }
    return self;
}

STATIC void BoxPhysics_Simulate(Physics *self, f32 dt)
{
    Vec4 spin;
    Vec4 change;
    Vec4 localTorque;

    if (self->flags & PHYSICS_FIXED) {
        return;
    }
    if (self->flags & PHYSICS_ASLEEP) {
        if (Vec_Length(&self->force) < self->weight) {
            return;
        }
        self->flags &= ~PHYSICS_ASLEEP;
    }
    Mat_Load(&self->matrix);
    Vec_InverseRotateLoadedTo(&localTorque, &self->torque);
    localTorque.w = 0.0f;
    if (self->flags & PHYSICS_LOCAL_TORQUE) {
        Vec_Add(&localTorque, &localTorque, &self->localTorque);
    }
    Vec_Scale(&spin, &localTorque, dt);
    Vec_MulTo(&spin, &self->inverseInertia, &spin);
    Vec_RotateLoaded(&change, &spin);
    Vec_AddTo(&self->spin, &self->spin, &change);
    Vec_InverseRotateLast(&self->localSpin, &self->spin);
    Vec_Square(&change, &change);
    Physics_Simulate(self, dt, 0.5f * (change.x * self->inertia.x + change.y * self->inertia.y + change.z * self->inertia.z));
}

s32 BoxPhysics_Init(Physics *self, BoxPhysicsInit *init)
{
    f32 x = AbsFloat(init->box->maxX - init->box->minX);
    f32 y = AbsFloat(init->box->maxY - init->box->minY);
    f32 z = AbsFloat(init->box->maxZ - init->box->minZ);

    if (!Physics_Init(self, &init->base)) {
        return 0;
    }
    self->inverseInertia.x = 12.0f / (self->mass * (z * z + y * y));
    self->inverseInertia.y = 12.0f / (self->mass * (z * z + x * x));
    self->inverseInertia.z = 12.0f / (self->mass * (x * x + y * y));
    self->inertia.x = 1.0f / self->inverseInertia.x;
    self->inertia.y = 1.0f / self->inverseInertia.y;
    self->inertia.z = 1.0f / self->inverseInertia.z;
    self->inertiaLength = sqrtf(self->inertia.x * self->inertia.x + self->inertia.y * self->inertia.y +
                                self->inertia.z * self->inertia.z);
    self->simulate = BoxPhysics_Simulate;
    return 1;
}

static inline s32 BoxPhysics_InitOrFree(Physics *self, BoxPhysicsInit *init)
{
    if (!BoxPhysics_Init(self, init)) {
        if (self != NULL) {
            Circular_MemFreeFunc(self);
        }
        return 0;
    }
    return 1;
}

Physics *BoxPhysics_Create(BoxPhysicsInit *init)
{
    Physics *self = Circular_MemAllocFunc(sizeof(Physics), 2, OBJECT_ALIGN);

    if (self == NULL) {
        return NULL;
    }
    if (!BoxPhysics_InitOrFree(self, init)) {
        return NULL;
    }
    return self;
}
