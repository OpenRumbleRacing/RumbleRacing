/*
 * This file calculates the collisions of the objects that have a physical body. An object
 * has one of three collider shapes: a sphere, a cylinder or a box. For each shape, the file
 * finds the contacts with the ground and with the fences. It also finds the contacts between
 * two objects from a list of object pairs. For each contact, it moves the objects apart and
 * applies the collision forces to the bodies. The cars, the loose objects and the flyer
 * camera use these colliders.
 */

#include "types.h"
#include "ucirc.h"

#define Physics_AddDampenedStabalizingTorque Physics_AddDampenedStabalizingTorque4
#include "umath.h"
#include "uphysics.h"
#undef Physics_AddDampenedStabalizingTorque
void Physics_AddDampenedStabalizingTorque(f32 scale, Physics *self, Vec4 *axis, Vec4 *target, s32 unused);

#include "uphyobj.h"
#include "ucollide.h"
#include "utrkinfo.h"
#include "vu0extra.h"

typedef struct {
    Vec4 point;
    Vec4 normal;
    s16 hits;
    u8 unk_22;
    s8 kind;
    f32 depth;
    f32 speed;
    s32 flags;
    u8 unk_30[0x10];
    Vec4 slide;
} ColliderContact;
ASSERT_SIZE(ColliderContact, 0x50);

#define CONTACT_EDGE  1
#define CONTACT_SOLID 2
#define CONTACT_SLIDE 4

struct Collider;
typedef void (*ColliderSimulateFunc)(PhysicalObject *object, struct Collider *self, Physics *body, f32 dt);
typedef void (*ColliderTerrainFunc)(struct Collider *self, Vec4 *position);
typedef void (*ColliderPreProcessFunc)(struct Collider *self, Mat44 *matrix);

#ifdef VERSION_RELEASE
#define COLLIDER_NEW_FIELD_1 f32 contactTime;
#define COLLIDER_PADDING     u8 unk_07C[4];
#define COLLIDER_NEW_FIELD_2 f32 slipperyTime;
#else
#define COLLIDER_NEW_FIELD_1
#define COLLIDER_PADDING u8 unk_078[8];
#define COLLIDER_NEW_FIELD_2
#endif

#define COLLIDER_FIELDS \
    ColliderSimulateFunc simulate; \
    ColliderTerrainFunc terrain; \
    ColliderPreProcessFunc preProcess; \
    TrkPoly **poly; \
    ColliderBox box; \
    COLLIDER_NEW_FIELD_1 \
    f32 airTime; \
    f32 ground; \
    COLLIDER_PADDING \
    ColliderContact fence; \
    ColliderContact floor; \
    Vec4 groundNormal; \
    Vec4 position; \
    u8 unk_140[0x10]; \
    Vec4 localPoint; \
    Vec4 hitPoint; \
    Vec4 hitDirection; \
    Vec4 hitForce; \
    Vec4 hitNormal; \
    s32 flags; \
    f32 hitSpeed; \
    f32 radius; \
    f32 radiusSquared; \
    f32 objectBounce; \
    f32 objectFriction; \
    f32 fenceBounce; \
    f32 fenceLimit; \
    f32 fenceFriction; \
    f32 fenceTorque; \
    f32 groundBounce; \
    f32 groundLimit; \
    f32 groundFriction; \
    f32 groundTorque; \
    f32 relativeSpeed; \
    f32 hitForward; \
    COLLIDER_NEW_FIELD_2 \
    u8 shape; \
    u8 surface;

typedef struct {
    COLLIDER_FIELDS
} SphericalCollider;
ASSERT_SIZE(SphericalCollider, 0x1F0);

typedef struct Collider {
    COLLIDER_FIELDS
    f32 cylinderRadius;
    f32 bottom;
    f32 top;
} Collider;
#ifdef VERSION_RELEASE
ASSERT_SIZE(Collider, 0x200);
#else
ASSERT_SIZE(Collider, 0x1F0);
#endif

typedef struct {
    COLLIDER_FIELDS
    s32 unk_1E4;
#ifdef VERSION_RELEASE
    u8 unk_1EC[4];
#else
    u8 unk_1E8[8];
#endif
    f32 grounds[2][4];
    Mat44 localCorners[2];
    Mat44 corners[2];
    Vec4 normals[2][4];
    f32 heights[2][4];
    TrkPoly *polys[2][4];
    u64 unk_3D0;
    u8 unk_3D8[8];
} VectorClusterCollider;
ASSERT_SIZE(VectorClusterCollider, 0x3E0);

#define COLLIDER_GROUND      0x00000001
#define COLLIDER_FENCES      0x00000002
#define COLLIDER_FLAT_FENCES 0x00000008
#define COLLIDER_ONE_AXIS    0x00000010
#define COLLIDER_LEVEL       0x00000020
#define COLLIDER_UNK_26      0x04000000
#define COLLIDER_NO_GROUND   0x08000000
#define COLLIDER_HIT         0x00800000
#define COLLIDER_OWNS_POLY   0x80000000

typedef struct {
    PhysicalObject *a, *b;
} CollisionPair;

#define CORNERS_ABOVE 1
#define CORNERS_BELOW 2

#ifdef VERSION_RELEASE
#define MAX_COLLISION_PAIRS           256
#define MAX_SMALL_COLLISIONS          20
#define CONTACT_TIME                  contactTime
#define COLLIDER_GRIP(self, friction) ((self)->slipperyTime == 0.0f ? (friction) : 0.0f)
#define FENCE_FRICTION(self)          friction
#define GROUND_FRICTION(self)         friction
#else
#define MAX_COLLISION_PAIRS           20
#define CONTACT_TIME                  airTime
#define COLLIDER_GRIP(self, friction) (friction)
#define FENCE_FRICTION(self)          ((self)->fenceFriction)
#define GROUND_FRICTION(self)         ((self)->groundFriction)
#endif

#define NEARLY_ZERO 0.000244f

extern s32 gsNumCollisionPairs;
extern CollisionPair gsCollisionPair[MAX_COLLISION_PAIRS];
extern Vec4 gvec4flt_zero;

#define OBJECT_COLLIDER(object) ((Collider *)(object)->collision)

void *memcpy(void *dst, const void *src, u32 size);
void Interface_GetNearestValidTerrainInfo(TrkPoly **poly, Vec4 *position, f32 *height, Vec4 *normal);
#ifdef VERSION_RELEASE
void PhysicsInterface_FenceTestFunc(Vec4 *from, Vec4 *to, Vec4 *normal, Vec4 *a, Vec4 *b, s32 *kind);
#define PhysicsInterface_FenceTestFunc(from, to, normal, a, b, kind, file, line) \
    (PhysicsInterface_FenceTestFunc)(from, to, normal, a, b, kind)
#else
void PhysicsInterface_FenceTestFunc(Vec4 *from, Vec4 *to, Vec4 *normal, Vec4 *a, Vec4 *b, s32 *kind,
                                    const char *file, s32 line);
#endif
void Collider_ComputeTerrainInfo(Collider *self, Vec4 *position);

STATIC void SphericalCollider_TestForGroundCollisions(Collider *self, Vec4 *center);
STATIC void SphericalCollider_TestForWallCollisions(Collider *self, Vec4 *center);
STATIC void SphericalCollider_SimulateTerrainCollision(PhysicalObject *object, Collider *self, Physics *body, f32 dt);
STATIC s32 SphericalCollider_Init(Collider *self, SphericalColliderInit *init);
STATIC f32 CylinderCollider_CollideDiskWithPlane(Vec4 *normal, Vec4 *axis, Vec4 *point, f32 radius, f32 height, f32 dot);
STATIC s32 DoSimpleGroundCollisionTest(ColliderContact *contact, Vec4 *normal, f32 height, f32 size);
STATIC void CylinderCollider_CollideCylinderWithGround(Collider *self, Physics *body, f32 dt);
STATIC void CylinderCollider_SimulateTerrainCollision(PhysicalObject *object, Collider *self, Physics *body, f32 dt);
STATIC s32 CylinderCollider_Init(Collider *self, CylinderColliderInit *init);
STATIC void VectorClusterCollider_PreProcess(VectorClusterCollider *self, Mat44 *matrix);
STATIC void VectorClusterCollider_ComputeTerrainInfo(VectorClusterCollider *self, Vec4 *position);
STATIC void VectorClusterCollider_TestForGroundCollisions(VectorClusterCollider *self, Physics *body);
STATIC void VectorClusterCollider_TestForWallCollisionsNew(Collider *self, Physics *body);
STATIC void VectorClusterCollider_SimulateTerrainCollision(PhysicalObject *object, VectorClusterCollider *self,
                                                           Physics *body, f32 dt);
STATIC s32 VectorClusterCollider_Init(VectorClusterCollider *self, VectorClusterColliderInit *init);
STATIC void Collider_CollideObjects(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, PhysicalObject *b,
                                    Vec4 *pointB, Vec4 *normalB, f32 dt);
STATIC void Collider_CollideSpheres(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, PhysicalObject *b,
                                    Vec4 *pointB, Vec4 *normalB, f32 dt);
STATIC u8 Collider_GetIntersectionWithBox2(ColliderBox *box, Vec4 *direction, Vec4 *from, Vec4 *point, Vec4 *normal);
STATIC u8 Collider_GetCollisionPointsAndDisplacement_BoxToBox(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, Vec4 *moveA,
                                                              PhysicalObject *b, Vec4 *pointB, Vec4 *normalB, Vec4 *moveB);
STATIC u8 Collider_GetCollisionPointsAndDisplacement_BoxToSphere(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, Vec4 *moveA,
                                                                 PhysicalObject *b, Vec4 *pointB, Vec4 *normalB, Vec4 *moveB);
STATIC u8 Collider_GetCollisionPointsAndDisplacement_SphereToSphere(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, Vec4 *moveA,
                                                                    PhysicalObject *b, Vec4 *pointB, Vec4 *normalB, Vec4 *moveB);
STATIC void Collider_FineObjectToObjectCollision(PhysicalObject *a, PhysicalObject *b, f32 dt);

static inline void Contact_Clear(ColliderContact *contact)
{
    contact->hits = 0;
    contact->depth = 0.0f;
    contact->unk_22 = 0;
    contact->flags = 0;
    ClearQuad(&contact->point);
    ClearQuad(&contact->normal);
}

#define Vec_Flip3(d, a) \
    { \
        (d)->x = -(a)->x; \
        (d)->y = -(a)->y; \
        (d)->z = -(a)->z; \
        (d)->w = (a)->w; \
    }

static inline void Vec_Negate(Vec4 *d, const Vec4 *a)
{
    d->x = -a->x;
    d->y = -a->y;
    d->z = -a->z;
    d->w = -a->w;
}

#define Vec_NegateTo(d, a) \
    { \
        (d)->x = -(a)->x; \
        (d)->y = -(a)->y; \
        (d)->z = -(a)->z; \
        (d)->w = -(a)->w; \
    }

static inline f32 Vec_Unit(Vec4 *d, const Vec4 *a)
{
    f32 length = Vec_Length(a);

    if (length > 0.000001f) {
        Vec_Scale(d, a, 1.0f / length);
    }
    return length;
}

static inline f32 Vec_Unit3(Vec4 *d, const Vec4 *a)
{
    f32 length = Vec_Length3(a);

    if (length > 0.000001f) {
        Vec_Scale3(d, a, 1.0f / length);
    }
    return length;
}

#ifdef VERSION_RELEASE
static inline void Physics_AddDisplacement(Physics *self, Vec4 *move)
{
    Vec_Add(&self->displacement, &self->displacement, move);
    self->flags |= PHYSICS_DISPLACED;
}
#endif

static inline f32 MaxFloat(f32 a, f32 b)
{
    return a > b ? a : b;
}

#ifdef __MWERKS__
static inline void Mat_StoreCorners(Vec4 *d)
{
    asm {
        .set noreorder
        sqc2 vf20, 0(d)
        sqc2 vf21, 0x10(d)
        sqc2 vf22, 0x20(d)
        sqc2 vf23, 0x30(d)
        sqc2 vf24, 0x40(d)
        sqc2 vf25, 0x50(d)
        sqc2 vf26, 0x60(d)
        sqc2 vf27, 0x70(d)
        .set reorder
    }
}

static inline s32 Quad_IsSet(u128 x)
{
    register s32 r;

    asm volatile {
        pcpyud r, x, x
        or r, r, x
    }
    return r;
}
#else
#define sLoadedCorners ((Vec4 *)0x003E0100)

static inline void Mat_StoreCorners(Vec4 *d)
{
    s32 i;

    for (i = 0; i < 8; i++) {
        d[i] = sLoadedCorners[i];
    }
}

static inline s32 Quad_IsSet(u128 x)
{
    return (x.lo | x.hi) != 0;
}
#endif

static inline f32 Collider_SquareRadius(Collider *self)
{
    f32 radius = self->radius;

    return radius * self->radius;
}

s32 Collider_Init(Collider *self, ColliderInit *init)
{
    f32 x, y, z;
    f32 radius;
    f32 extent;
    TrkPoly **poly;

    memcpy(&self->box, &init->box, sizeof(ColliderBox));
    extent = AbsFloat(self->box.maxX - self->box.middle.x);
    extent = MaxFloat(extent, AbsFloat(self->box.minX - self->box.middle.x));
    x = extent;
    extent = AbsFloat(self->box.maxY - self->box.middle.y);
    extent = MaxFloat(extent, AbsFloat(self->box.minY - self->box.middle.y));
    y = extent;
    extent = AbsFloat(self->box.maxZ - self->box.middle.z);
    extent = MaxFloat(extent, AbsFloat(self->box.minZ - self->box.middle.z));
    z = extent;
    self->radius = sqrtf(x * x + y * y + z * z);
    self->radiusSquared = Collider_SquareRadius(self);
    if (self->box.half[0] > self->box.half[1]) {
        if (self->box.half[0] > self->box.half[2]) {
            self->box.longAxis = 0;
        } else {
            self->box.longAxis = 2;
        }
    } else {
        if (self->box.half[1] > self->box.half[2]) {
            self->box.longAxis = 1;
        } else {
            self->box.longAxis = 2;
        }
    }
    switch (self->box.longAxis) {
    case 0:
        self->box.halfLength.x = self->box.half[0] / 2.0f;
        self->box.halfLength.y = 0.0f;
        self->box.halfLength.z = 0.0f;
        self->box.halfLength.w = 0.0f;
        break;
    case 1:
        self->box.halfLength.x = 0.0f;
        self->box.halfLength.y = self->box.half[1] / 2.0f;
        self->box.halfLength.z = 0.0f;
        self->box.halfLength.w = 0.0f;
        break;
    case 2:
    default:
        self->box.halfLength.x = 0.0f;
        self->box.halfLength.y = 0.0f;
        self->box.halfLength.z = self->box.half[2] / 2.0f;
        self->box.halfLength.w = 0.0f;
        break;
    }
    Contact_Clear(&self->fence);
    Contact_Clear(&self->floor);
    self->flags = init->flags;
    poly = init->poly;
    if (poly == NULL) {
        poly = Circular_MemAllocFunc(sizeof(TrkPoly *), 2, OBJECT_ALIGN);
        if (poly == NULL) {
            return 0;
        }
        self->flags |= COLLIDER_OWNS_POLY;
    }
    self->poly = poly;
    *self->poly = NULL;
    self->objectBounce = init->objectBounce;
    self->objectFriction = init->objectFriction;
    self->fenceBounce = init->fenceBounce;
    self->fenceLimit = init->fenceLimit;
    self->fenceFriction = init->fenceFriction;
    self->fenceTorque = init->fenceTorque;
    self->groundBounce = init->groundBounce;
    self->groundLimit = init->groundLimit;
    self->groundFriction = init->groundFriction;
    self->groundTorque = init->groundTorque;
    self->surface = 0;
#ifdef VERSION_RELEASE
    self->slipperyTime = 0.0f;
    self->airTime = 0.0f;
    self->contactTime = 0.0f;
#endif
    return 1;
}

void Collider_Destroy(Collider *collider)
{
    if (collider) {
        if (collider->flags & COLLIDER_OWNS_POLY) {
            Circular_MemFreeFunc(collider->poly);
        }
        Circular_MemFreeFunc(collider);
    }
}

void Collider_ComputeCollisionForceAndDisplace(ColliderContact *contact, Physics *body, f32 dt, s32 relative,
                                               Vec4 *arm, Vec4 *localArm, Vec4 *force, f32 bounce, f32 limit,
                                               f32 friction)
{
    Vec4 v;
    Vec4 velocity;
    f32 speed;
    f32 amount;
    f32 dot;

    Vec_Scale(&v, &contact->normal, contact->depth);
    v.w = 0.0f;
#ifdef VERSION_RELEASE
    Physics_AddDisplacement(body, &v);
#else
    Vec_AddTo(&body->displacement, &v, &body->displacement);
#endif
    if (relative) {
        CopyQuadTo(&contact->point, arm);
    } else {
        Vec_SubTo(arm, &contact->point, &body->center);
    }
    localArm->x = Vec_Dot(arm, &body->matrix.row[0]);
    localArm->y = Vec_Dot(arm, &body->matrix.row[1]);
    localArm->z = Vec_Dot(arm, &body->matrix.row[2]);
    localArm->w = 1.0f;
    Vec_Cross(&v, &body->spin, arm);
    Vec_AddTo(&velocity, &body->velocity, &v);
    speed = Vec_Dot3(&velocity, &contact->normal);
    if (speed < 0.0f) {
        contact->speed = -speed;
        Vec_Normalize(&v, arm);
        amount = AbsFloat(Vec_Dot3(&contact->normal, &v));
        amount *= amount;
        amount *= 0.75f * body->mass;
        amount += 0.25f * body->mass;
        dt = 1.0f / 60.0f;
        amount = -(speed * (amount * bounce)) / dt;
        if (amount > limit) {
            amount = limit;
        }
        Vec_Scale(force, &contact->normal, amount);
        if (friction > 0.0f) {
            f32 most;
#ifdef VERSION_RELEASE
            f32 slide;
#endif

            Vec_Scale(&v, &contact->normal, speed);
            contact->flags |= CONTACT_SLIDE;
            Vec_SubTo(&contact->slide, &velocity, &v);
#ifdef VERSION_RELEASE
            slide = Vec_Unit(&v, &contact->slide);
            if (slide < 0.125f) {
                friction = friction * slide / 0.125f;
            }
#else
            Vec_Normalize(&v, &contact->slide);
#endif
            speed = -(friction * amount);
            most = -(15.0f * body->mass);
            if (speed < most) {
                speed = most;
            }
            Vec_Scale(&v, &v, speed);
            Vec_AddTo(force, &v, force);
        }
        force->w = 0.0f;
    } else {
        force->x = 0.0f;
        force->y = 0.0f;
        force->z = 0.0f;
        force->w = 0.0f;
    }
}

void Collider_RegainWorldPosition(PhysicalObject *object, Collider *self, Physics *body)
{
    Vec4 a;
    Vec4 b;
    Vec4 normal;
#ifdef VERSION_RELEASE
    Vec4 into;
    Vec4 along;
    Vec4 v;
    Vec4 back;
    s32 kind;
    f32 distance;
#else
    Vec4 v;
    Vec4 back;
    s32 kind;
#endif

    if (object) {
        object->flags |= OBJECT_REPLACED;
    }
    if (TrkInfo_IsPointOutOfWorld(&body->matrix.row[3])) {
        CopyQuad(&body->matrix.row[3], &self->position);
        ClearQuad(&body->force);
        CopyQuad(&body->lastTorque, &body->torque);
        ClearQuad(&body->torque);
        ClearQuad(&body->displacement);
        if (body->flags & PHYSICS_LOCAL_TORQUE) {
            ClearQuad(&body->localTorque);
            body->flags &= ~PHYSICS_LOCAL_TORQUE;
        }
        ClearQuad(&body->lastDisplacement);
        ClearQuad(&body->localTorque);
        ClearQuad(&body->spin);
        ClearQuad(&body->localSpin);
        ClearQuad(&body->velocity);
        ClearQuad(&body->localVelocity);
        body->spinSpeed = 0.0f;
        body->speed = 0.0f;
        body->forceLength = 0.0f;
        return;
    }
    PhysicsInterface_FenceTestFunc(&body->matrix.row[3], &self->position, &normal, &a, &b, &kind, "UCollide.c", 541);
    if (kind >= 0) {
#ifdef VERSION_RELEASE
        Vec_Sub(&v, &body->matrix.row[3], &a);
        distance = Vec_Dot3(&v, &normal);
        if (distance < 0.0f) {
            distance -= self->radius;
        } else {
            distance += self->radius;
        }
        Vec_Scale3(&back, &normal, distance);
        Vec_AddTo(&body->matrix.row[3], &back, &body->matrix.row[3]);
        if (self->terrain) {
            self->terrain(self, &body->matrix.row[3]);
        }
        {
            Vec4 *velocity = &body->velocity;

            Vec_Project(&into, velocity, &normal);
        }
        Vec_SubTo(&along, &body->velocity, &into);
        Vec_Scale3(&into, &into, -self->fenceBounce);
        Vec_Scale3(&along, &along, self->fenceFriction);
        Vec_AddTo(&body->velocity, &into, &along);
        Mat_Load(&body->matrix);
        Vec_InverseRotateLoaded(&body->velocity, &body->localVelocity);
        body->speed = Vec_Length3(&body->velocity);
#else
        Vec_Sub(&v, &body->matrix.row[3], &a);
        Vec_Project(&back, &v, &normal);
        Vec_AddTo(&body->matrix.row[3], &back, &body->matrix.row[3]);
        if (self->terrain) {
            self->terrain(self, &body->matrix.row[3]);
        }
#endif
    }
    self->simulate(object, self, body, 0.0f);
    body->simulate(body, 0.01666f);
    Physics_UpdatePositionAndOrientationAndDisplace(body, 0.01666f);
    Collider_ComputeTerrainInfo(self, &body->matrix.row[3]);
    if (self->flags & COLLIDER_NO_GROUND) {
        body->velocity.x *= -0.5f;
        body->velocity.z *= -0.5f;
        body->velocity.y *= 0.5f;
        CopyQuadTo(&self->position, &body->matrix.row[3]);
        Collider_ComputeTerrainInfo(self, &body->matrix.row[3]);
    }
}

void Collider_ComputeTerrainInfo(Collider *self, Vec4 *position)
{
    f32 ground;

    ground = TrkInfo_GetTerrainInfoFunc(self->poly, position, &self->groundNormal, "UCollide.c", 617);
    self->groundNormal.w = 0.0f;
    if (*self->poly) {
        self->surface = Poly_GetSurface(*self->poly);
        self->ground = ground;
        self->flags &= ~COLLIDER_NO_GROUND;
#ifndef VERSION_RELEASE
        CopyQuadTo(position, &self->position);
#endif
    } else {
        self->flags |= COLLIDER_NO_GROUND;
        Interface_GetNearestValidTerrainInfo(self->poly, position, &ground, &self->groundNormal);
    }
}

STATIC void SphericalCollider_TestForGroundCollisions(Collider *self, Vec4 *center)
{
    ColliderContact *contact = &self->floor;
    f32 height;
    f32 above = center->y - self->ground;

    contact->hits = 0;
    contact->depth = 0.0f;
    contact->unk_22 = 0;
    contact->flags = 0;
    ClearQuad(&contact->point);
    ClearQuad(&contact->normal);
    height = above * self->groundNormal.y;
    if (height < self->radius) {
        contact->depth = self->radius - height;
        CopyQuadTo(&self->groundNormal, &contact->normal);
        Vec_Scale(&contact->point, &self->groundNormal, -self->radius);
        contact->hits++;
    }
}

STATIC void SphericalCollider_TestForWallCollisions(Collider *self, Vec4 *center)
{
    Vec4 offsets[2][2];
    Vec4 points[2][2];
    Vec4 normal;
    Vec4 a;
    Vec4 b;
    Vec4 along;
    Vec4 to;
    Vec4 cross;
    s32 kind;
    ColliderContact *contact = &self->fence;
    s32 i, j;
    f32 distance;

    Contact_Clear(contact);
    offsets[0][0].y = offsets[0][1].y = offsets[1][0].y = offsets[1][1].y = 0.0f;
    offsets[0][0].x = self->radius;
    offsets[0][0].z = self->radius;
    offsets[0][1].x = -self->radius;
    offsets[0][1].z = -self->radius;
    offsets[1][0].x = -self->radius;
    offsets[1][0].z = self->radius;
    offsets[1][1].x = self->radius;
    offsets[1][1].z = -self->radius;
    Vec_AddTo(&points[0][0], &offsets[0][0], center);
    Vec_AddTo(&points[0][1], &offsets[0][1], center);
    Vec_AddTo(&points[1][0], &offsets[1][0], center);
    Vec_AddTo(&points[1][1], &offsets[1][1], center);
    for (i = 0; i < 2; i++) {
        PhysicsInterface_FenceTestFunc(&points[i][0], &points[i][1], &normal, &a, &b, &kind, "UCollide.c", 757);
        if (kind >= 0) {
            contact->kind = kind;
            for (j = 0; j < 2; j++) {
                if (Vec_Dot3(&offsets[i][j], &normal) < 0.0f) {
                    a.y = b.y = center->y;
                    Vec_Sub(&along, &b, &a);
                    Vec_SubTo(&to, &a, center);
                    Vec_Normalize(&along, &along);
                    Vec_Cross(&cross, &along, &to);
                    distance = Vec_Length(&cross);
                    if (distance < self->radius) {
                        contact->depth = self->radius - distance;
                        CopyQuad(&contact->normal, &normal);
                        Vec_Scale(&contact->point, &normal, -self->radius);
                        contact->hits++;
                    }
                }
            }
        }
    }
}

STATIC void SphericalCollider_SimulateTerrainCollision(PhysicalObject *object, Collider *self, Physics *body, f32 dt)
{
    ColliderContact *contact;

    if (self->flags & COLLIDER_FENCES) {
        Vec4 force;
        Vec4 arm;
        Vec4 localArm;

        contact = &self->fence;
        SphericalCollider_TestForWallCollisions(self, &body->center);
        if (contact->hits) {
            self->CONTACT_TIME = 0.0f;
            Collider_ComputeCollisionForceAndDisplace(contact, body, dt, 1, &arm, &localArm, &force,
                                                      self->fenceBounce, 2.0115292f * body->mass * self->fenceLimit,
                                                      COLLIDER_GRIP(self, self->fenceFriction));
            Physics_AddScaledTorquingForce(self->fenceTorque, body, &force, &arm);
        }
    }
    if (self->flags & COLLIDER_GROUND) {
        Vec4 force;
        Vec4 arm;
        Vec4 localArm;

        contact = &self->floor;
        SphericalCollider_TestForGroundCollisions(self, &body->center);
        if (contact->hits) {
#ifdef VERSION_RELEASE
            self->contactTime = 0.0f;
#endif
            self->airTime = 0.0f;
            Collider_ComputeCollisionForceAndDisplace(contact, body, dt, 1, &arm, &localArm, &force,
                                                      self->groundBounce, 2.0115292f * body->mass * self->groundLimit,
                                                      COLLIDER_GRIP(self, self->groundFriction));
            Physics_AddScaledTorquingForce(
                self->flags & COLLIDER_UNK_26 ? 0.5f * self->groundTorque : self->groundTorque, body, &force, &arm);
        }
    }
}

STATIC s32 SphericalCollider_Init(Collider *self, SphericalColliderInit *init)
{
    if (!Collider_Init(self, (ColliderInit *)init)) {
        return 0;
    }
    self->radius = init->radius;
    self->simulate = SphericalCollider_SimulateTerrainCollision;
    self->terrain = Collider_ComputeTerrainInfo;
    self->preProcess = NULL;
    self->shape = COLLISION_SPHERE;
    return 1;
}

static inline s32 SphericalCollider_InitOrFree(Collider *self, SphericalColliderInit *init)
{
    if (!SphericalCollider_Init(self, init)) {
        if (self != NULL) {
            Circular_MemFreeFunc(self);
        }
        return 0;
    }
    return 1;
}

Collider *SphericalCollider_Create(SphericalColliderInit *init)
{
    Collider *self = Circular_MemAllocFunc(sizeof(SphericalCollider), 2, OBJECT_ALIGN);

    if (self == NULL) {
        return NULL;
    }
    if (!SphericalCollider_InitOrFree(self, init)) {
        return NULL;
    }
    return self;
}

STATIC f32 CylinderCollider_CollideDiskWithPlane(Vec4 *normal, Vec4 *axis, Vec4 *point, f32 radius, f32 height, f32 dot)
{
    Vec4 across;
    Vec4 v;
    Vec4 below;
    f32 root;

    Vec_Scale(&v, normal, dot);
    Vec_SubTo(&across, axis, &v);
    Vec_Normalize(&across, &across);
    root = -sqrtf(1.0f - dot * dot);
    Vec_Scale(&across, &across, dot);
    Vec_Scale(&v, normal, root);
    Vec_AddTo(point, &across, &v);
    Vec_Scale(point, point, radius);
    Vec_Scale(&below, normal, -height);
    Vec_SubTo(&v, &below, point);
    return Vec_Dot3(&v, normal);
}

STATIC s32 DoSimpleGroundCollisionTest(ColliderContact *contact, Vec4 *normal, f32 height, f32 size)
{
    if (height < size) {
        Vec_Scale(&contact->point, normal, -size);
        CopyQuadTo(normal, &contact->normal);
        contact->depth = size - height;
        contact->hits = 1;
        return 1;
    }
    return 0;
}

STATIC void CylinderCollider_CollideCylinderWithGround(Collider *self, Physics *body, f32 dt)
{
    Vec4 normal;
    Vec4 position;
    ColliderContact *contact = &self->floor;
    f32 height;
    f32 dot;
    f32 ground;

    Contact_Clear(contact);
    ground = body->matrix.row[3].y - self->ground;
    height = ground * self->groundNormal.y;
    if (height > self->radius) {
        return;
    }
    dot = Vec_Dot3(&self->groundNormal, &body->matrix.row[1]);
    if (dot > 0.06975647f) {
        if (dot < 0.99756408f) {
            Vec4 end;

            Vec_Scale(&end, &body->matrix.row[1], self->bottom);
            Vec_AddTo(&position, &body->matrix.row[3], &end);
            ground = TrkInfo_GetTerrainInfoFunc(self->poly, &position, &normal, "UCollide.c", 945);
            normal.w = 0.0f;
            if (ground < 0.0f) {
                ground = self->ground;
            }
            ground = position.y - ground;
            height = ground * normal.y;
            contact->depth = CylinderCollider_CollideDiskWithPlane(&normal, &body->matrix.row[1], &contact->point,
                                                                   self->cylinderRadius, height, dot);
            if (contact->depth > 0.0f) {
                Vec_AddTo(&contact->point, &end, &contact->point);
                CopyQuad(&contact->normal, &normal);
                contact->hits = 1;
            }
        } else if (DoSimpleGroundCollisionTest(contact, &self->groundNormal, height, -self->bottom)) {
            Physics_AddDampenedStabalizingTorque(body->inertia.y / dt, body, &body->matrix.row[1], &self->groundNormal, 1);
        }
    } else if (dot < -0.06975647f) {
        if (dot > -0.99756408f) {
            Vec4 end;

            Vec_Scale(&end, &body->matrix.row[1], self->top);
            Vec_AddTo(&position, &body->matrix.row[3], &end);
            ground = TrkInfo_GetTerrainInfoFunc(self->poly, &position, &normal, "UCollide.c", 970);
            normal.w = 0.0f;
            if (ground < 0.0f) {
                ground = self->ground;
            }
            ground = position.y - ground;
            height = ground * normal.y;
            contact->depth = CylinderCollider_CollideDiskWithPlane(&normal, &body->matrix.row[1], &contact->point,
                                                                   self->cylinderRadius, height, dot);
            if (contact->depth > 0.0f) {
                Vec_AddTo(&contact->point, &end, &contact->point);
                CopyQuad(&contact->normal, &normal);
                contact->hits = 1;
            }
        } else if (DoSimpleGroundCollisionTest(contact, &self->groundNormal, height, self->top)) {
            /*
             * BUG (release and prototype): This does not divide the torque by dt, but the same call for an upright
             * cylinder does. At 60 frames a second, the torque that makes an upside down cylinder stable is thus 60
             * times smaller.
             */
            Physics_AddDampenedStabalizingTorque(body->inertia.y, body, &body->matrix.row[1], &self->groundNormal, 1);
        }
    } else {
        DoSimpleGroundCollisionTest(contact, &self->groundNormal, height, self->cylinderRadius);
    }
}

STATIC void CylinderCollider_SimulateTerrainCollision(PhysicalObject *object, Collider *self, Physics *body, f32 dt)
{
    ColliderContact *contact;

    if (self->flags & COLLIDER_FENCES) {
        Vec4 force;
        Vec4 arm;
        Vec4 localArm;

        contact = &self->fence;
        VectorClusterCollider_TestForWallCollisionsNew(self, body);
        if (contact->hits) {
#ifdef VERSION_RELEASE
            f32 friction;

            self->contactTime = 0.0f;
            friction = 0.0f;
            if (self->slipperyTime == 0.0f) {
                friction = self->fenceFriction;
            }
#else
            self->airTime = 0.0f;
#endif
            /*
             * BUG (release and prototype): The fence test gives the contact point in world coordinates. The argument
             * 1 says that the point is relative to the center of the body. The arm of the force is thus the full
             * world position. A cylinder object that touches a fence gets a torque that is much too large.
             */
            Collider_ComputeCollisionForceAndDisplace(contact, body, dt, 1, &arm, &localArm, &force,
                                                      self->fenceBounce, 2.0115292f * body->mass * self->fenceLimit,
                                                      FENCE_FRICTION(self));
            Physics_AddScaledTorquingForce(self->fenceTorque, body, &force, &arm);
        }
    }
    if (self->flags & COLLIDER_GROUND) {
        Vec4 force;
        Vec4 arm;
        Vec4 localArm;

        contact = &self->floor;
        CylinderCollider_CollideCylinderWithGround(self, body, dt);
        if (contact->hits) {
#ifdef VERSION_RELEASE
            self->contactTime = 0.0f;
#endif
            self->airTime = 0.0f;
            Collider_ComputeCollisionForceAndDisplace(contact, body, dt, 1, &arm, &localArm, &force,
                                                      self->groundBounce, 2.0115292f * body->mass * self->groundLimit,
                                                      COLLIDER_GRIP(self, self->groundFriction));
            Physics_AddScaledTorquingForce(
                self->flags & COLLIDER_UNK_26 ? 0.5f * self->groundTorque : self->groundTorque, body, &force, &arm);
        }
    }
}

STATIC s32 CylinderCollider_Init(Collider *self, CylinderColliderInit *init)
{
    if (!Collider_Init(self, (ColliderInit *)init)) {
        return 0;
    }
    self->cylinderRadius = init->radius;
    self->bottom = init->bottom;
    self->top = init->top;
    self->simulate = CylinderCollider_SimulateTerrainCollision;
    self->terrain = Collider_ComputeTerrainInfo;
    self->preProcess = NULL;
    self->shape = COLLISION_CYLINDER;
    return 1;
}

static inline s32 CylinderCollider_InitOrFree(Collider *self, CylinderColliderInit *init)
{
    if (!CylinderCollider_Init(self, init)) {
        if (self != NULL) {
            Circular_MemFreeFunc(self);
        }
        return 0;
    }
    return 1;
}

Collider *CylinderCollider_Create(CylinderColliderInit *init)
{
    Collider *self = Circular_MemAllocFunc(sizeof(Collider), 2, OBJECT_ALIGN);

    if (self == NULL) {
        return NULL;
    }
    if (!CylinderCollider_InitOrFree(self, init)) {
        return NULL;
    }
    return self;
}

STATIC void VectorClusterCollider_PreProcess(VectorClusterCollider *self, Mat44 *matrix)
{
    Mat_Load(&self->localCorners[0]);
    Mat_MulLoaded(&self->corners[0], matrix);
    Mat_Load(&self->localCorners[1]);
    Mat_MulLoaded(&self->corners[1], matrix);
}

STATIC void VectorClusterCollider_ComputeTerrainInfo(VectorClusterCollider *self, Vec4 *position)
{
    s32 j, i;
    f32 ground;
    f32 height;

    Collider_ComputeTerrainInfo((Collider *)self, position);
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 4; j++) {
            ground = TrkInfo_GetTerrainInfoFunc(&self->polys[i][j], &self->corners[i].row[j], &self->normals[i][j],
                                                "UCollide.c", 1245);
            self->normals[i][j].w = 0.0f;
            height = self->corners[i].row[j].y - ground;
            if (self->polys[i][j] && height > -0.125f) {
                self->grounds[i][j] = ground;
            } else {
                ground = self->ground;
                self->grounds[i][j] = ground;
                height = self->corners[i].row[j].y - ground;
                CopyQuad(&self->normals[i][j], &self->groundNormal);
                self->polys[i][j] = *self->poly;
            }
            self->heights[i][j] = height;
        }
    }
}

static inline void Contact_Average(ColliderContact *contact)
{
    if (contact->hits > 1) {
        f32 scale = 1.0f / contact->hits;
        Vec_Scale(&contact->normal, &contact->normal, scale);
        Vec_Scale(&contact->point, &contact->point, scale);
    }
}

STATIC void VectorClusterCollider_TestForGroundCollisions(VectorClusterCollider *self, Physics *body)
{
    s32 j, i;
    s32 rows = 2;
    ColliderContact *contact = &self->floor;
    f32 depth;

    Contact_Clear(contact);
    for (i = 0; i < rows; i++) {
        Vec4 *corners = self->corners[i].row;
        Vec4 *normals = self->normals[i];
        f32 *heights = self->heights[i];

        for (j = 0; j < 4; j++) {
            if (heights[j] < 0.0f) {
                depth = -heights[j];
                if (depth > contact->depth) {
                    contact->depth = depth;
                }
                Vec_AddTo(&contact->point, &contact->point, &corners[j]);
                Vec_AddTo(&contact->normal, &contact->normal, &normals[j]);
                contact->hits++;
                if (self->polys[i][j]) {
                    contact->kind = Poly_GetSurface(self->polys[i][j]);
                }
            }
        }
    }
    Contact_Average(contact);
}

#ifdef VERSION_RELEASE
static inline void Vec_Add3(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        lqc2 vf11, 0(d)
        vadd.xyz vf11, vf9, vf10
        sqc2 vf11, 0(d)
        .set reorder
    }
}
void Collide_CollideBBoxWithFences(ColliderContact *contact, TrkFenceHit *hits, s32 count, Vec4 *position,
                                   Vec4 *last, Vec4 *velocity, Vec4 *spin, f32 ground)
#else
void Collide_CollideBBoxWithFences(ColliderContact *contact, TrkFenceHit *hits, s32 count, Vec4 *position,
                                   Vec4 *velocity, Vec4 *spin, f32 ground)
#endif
{
    Vec4 corners[8];
    s32 sides[8];
    f32 tops[8];
    f32 bottoms[8];
#ifdef VERSION_RELEASE
    s32 leaving[8];
    f32 low;
    f32 startY;
    f32 endY;
#endif
    Vec4 v;
    f32 aZ;
    f32 startX;
    f32 cornerX;
    f32 endX;
    f32 otherX;
    f32 startZ;
    f32 cornerZ;
    f32 endZ;
    f32 otherZ;
    f32 nearestSquare;
    f32 best;
    f32 centerX;
    f32 centerZ;
    s32 edge;
    s32 j;
    s32 i;
    Vec4 *qEnd;
    f32 pZ;
    f32 pX;
    s32 inside;
    f32 sideA;
    f32 aNormalZ;
    f32 cornerSquare;
    f32 sumX;
    f32 square;
    f32 aNormalX;
    f32 bNormalX;
    f32 positionZ;
    f32 speed;
    f32 cornerDx;
    f32 z;
    f32 middle;
    f32 sideB;
    s32 k;
    s32 over;
    s32 a;
    s32 b;
    f32 bNormalZ;
    f32 scale;
    s32 m;
    TrkFenceHit *hit;
    Vec4 *p;
    f32 dz;
    f32 x;
    Vec4 *q;
    Vec4 *pEnd;
    f32 cornerDz;
    f32 positionX;
    s32 n;
    f32 towards;
    s32 nearest;
    f32 dx;
    f32 bZ;
    f32 sumZ;

    speed = Vec_Length3(velocity);
    Mat_StoreCorners(corners);
#ifdef VERSION_RELEASE
    for (i = 0; i < count; i++) {
        hit = &hits[i];
#else
    for (k = 0; k < count; k++) {
        hit = &hits[k];
#endif
        Vec_SubTo3(&v, &gpDrivableVertices[hit->fence->vertices[0]], position);
        if (Vec_Dot3(&v, &hit->normal) > 0.0f) {
            Vec_Flip3(&hit->normal, &hit->normal);
            for (j = 0; j < 8; j++) {
                hit->distances[j] = -hit->distances[j];
            }
        }
    }
    edge = 0;
    for (i = 0; i < count; i++) {
#ifdef VERSION_RELEASE
        startY = gpDrivableVertices[hits[i].fence->vertices[0]].y;
        endY = gpDrivableVertices[hits[i].fence->vertices[1]].y;
        middle = 0.5f * (startY + endY);
        low = startY <= endY ? startY : endY;
        tops[i] = middle + hits[i].above;
        bottoms[i] = middle - hits[i].below;
        towards = Vec_Dot3(velocity, &hits[i].normal);
        if (speed > 0.3125f && towards < 0.5f * -speed) {
            leaving[i] = 0;
            if (ground < tops[i] - 0.0625f && towards < 0.0f) {
                TrkPoly *poly = NULL;
                Vec4 beside;

                Vec_Add3(&beside, &gpDrivableVertices[hits[i].fence->vertices[0]],
                         &gpDrivableVertices[hits[i].fence->vertices[1]]);
                Vec_Scale3(&beside, &beside, 0.5f);
                beside.w = 1.0f;
                Vec_AddScaled(&beside, &hits[i].normal, &beside, 0.03125f);
                if (TrkInfo_GetTerrainInfoFunc(&poly, &beside, NULL, "UCollide.c", 1300) < beside.y - 0.125f) {
                    inside = 1;
                } else {
                    inside = 0;
                }
            } else {
                inside = 0;
            }
        } else {
            leaving[i] = 1;
            inside = 0;
            if (position->y < low + hits[i].above - 0.0625f) {
                TrkPoly *poly = NULL;
                Vec4 beside;

                Vec_Add3(&beside, &gpDrivableVertices[hits[i].fence->vertices[0]],
                         &gpDrivableVertices[hits[i].fence->vertices[1]]);
                Vec_Scale3(&beside, &beside, 0.5f);
                beside.w = 1.0f;
                Vec_AddScaled(&beside, &hits[i].normal, &beside, 0.03125f);
                if (TrkInfo_GetTerrainInfoFunc(&poly, &beside, NULL, "UCollide.c", 1320) < beside.y - 0.0625f) {
                    inside = 1;
                }
            }
        }
#else
        middle = 0.5f * (gpDrivableVertices[hits[i].fence->vertices[0]].y + gpDrivableVertices[hits[i].fence->vertices[1]].y);
        tops[i] = middle + hits[i].above;
        bottoms[i] = middle - hits[i].below;
        towards = Vec_Dot3(velocity, &hits[i].normal);
        /*
         * FIXED BUG (prototype only): The first condition needs a movement away from the fence, but the next one
         * needs a movement toward it. Thus "inside" is always 0. A body that hits a fence lower than its top gets a
         * push up, not back, and can go over the fence. The release tests for a movement toward the fence.
         */
        if (speed > 1.25f && towards > 0.5f * speed) {
            if (ground < tops[i] - 0.125f && towards < 0.0f) {
                inside = 1;
            } else {
                inside = 0;
            }
        } else {
            inside = 0;
        }
#endif
        if (ground > bottoms[i] - 0.125f) {
            over = 1;
        } else {
            over = 0;
        }
        sides[i] = 0;
        for (j = 0; j < 8; j++) {
            if (!inside && corners[j].y > tops[i]) {
                sides[i] |= CORNERS_ABOVE;
            } else if (!over && corners[j].y < bottoms[i]) {
                sides[i] |= CORNERS_BELOW;
            }
        }
        if (sides[i] == CORNERS_ABOVE || sides[i] == CORNERS_BELOW) {
            edge = 1;
        }
    }
    if (!edge && count == 2) {
        if (AbsFloat(Vec_Dot3(&hits[0].normal, &hits[1].normal)) > 0.8f) {
            centerX = position->x;
            centerZ = position->z;
            nearestSquare = 100000.0f;
            for (i = 0; i < count; i++) {
                startX = gpDrivableVertices[hits[i].fence->vertices[0]].x;
                startZ = gpDrivableVertices[hits[i].fence->vertices[0]].z;
                endX = gpDrivableVertices[hits[i].fence->vertices[1]].x;
                endZ = gpDrivableVertices[hits[i].fence->vertices[1]].z;
                dx = centerX - 0.5f * (startX + endX);
                dz = centerZ - 0.5f * (startZ + endZ);
                square = dx * dx + dz * dz;
                if (square < nearestSquare) {
                    nearestSquare = square;
                    nearest = i;
                }
            }
            hit = hits + nearest;

            for (j = 0; j < 8; j++) {
                if (hit->distances[j] < 0.0f) {
                    if (-hit->distances[j] > contact->depth) {
                        contact->depth = -hit->distances[j];
                    }
                    Vec_AddTo(&contact->point, &contact->point, &corners[j]);
                    Vec_Add(&contact->normal, &hit->normal, &contact->normal);
                    contact->hits++;
                }
            }
            goto done;
        } else {
            best = 1073741824.0f;
            for (m = 0; m < 2; m++) {
                cornerX = gpDrivableVertices[hits[0].fence->vertices[m]].x;
                cornerZ = gpDrivableVertices[hits[0].fence->vertices[m]].z;
                for (n = 0; n < 2; n++) {
                    otherX = gpDrivableVertices[hits[1].fence->vertices[n]].x;
                    otherZ = gpDrivableVertices[hits[1].fence->vertices[n]].z;
                    cornerDx = cornerX - otherX;
                    cornerDz = cornerZ - otherZ;
                    cornerSquare = cornerDx * cornerDx + cornerDz * cornerDz;
                    if (cornerSquare < best) {
                        best = cornerSquare;
                        a = m;
                        b = n;
                    }
                }
            }
            if (best < 0.00625f * 0.00625f) {
                Vec4 arm;
                Vec4 move;
                Vec4 normal;

                p = &gpDrivableVertices[hits[0].fence->vertices[a]];
                pZ = p->z;
                pX = p->x;
                pEnd = &gpDrivableVertices[hits[0].fence->vertices[a ^ 1]];
                qEnd = &gpDrivableVertices[hits[1].fence->vertices[b ^ 1]];
                q = &gpDrivableVertices[hits[1].fence->vertices[b]];
                positionZ = position->z;
                positionX = position->x;
                aNormalZ = pX - pEnd->x;
                aZ = pZ - pEnd->z;
                bNormalZ = qEnd->x - q->x;
                x = positionX - pX;
                bZ = qEnd->z - q->z;
                z = positionZ - pZ;
                aNormalX = -aZ;
                bNormalX = -bZ;
                sideA = x * aNormalX + z * aNormalZ;
                sideB = x * bNormalX + z * bNormalZ;
                if (aZ * bNormalZ > aNormalZ * bZ) {
                    if (sideA < 0.0f && sideB < 0.0f) {
                        goto general;
                    }
                } else {
                    if (!(sideA < 0.0f) && !(sideB < 0.0f)) {
                        goto general;
                    }
                    aNormalX = -aNormalX;
                    aNormalZ = -aNormalZ;
                    bNormalX = -bNormalX;
                    bNormalZ = -bNormalZ;
                }
                scale = 1.0f / sqrtf(aNormalX * aNormalX + aNormalZ * aNormalZ);
                aNormalX *= scale;
                aNormalZ *= scale;
                scale = 1.0f / sqrtf(bNormalX * bNormalX + bNormalZ * bNormalZ);
                bNormalX *= scale;
                bNormalZ *= scale;
                sumX = aNormalX + bNormalX;
                sumZ = aNormalZ + bNormalZ;
                scale = 1.0f / sqrtf(sumX * sumX + sumZ * sumZ);
                sumX *= scale;
                sumZ *= scale;
                v.x = gpDrivableVertices[hits[0].fence->vertices[a]].x;
                v.y = position->y;
                v.z = gpDrivableVertices[hits[0].fence->vertices[a]].z;
                v.w = 1.0f;
                normal.x = sumX;
                normal.y = 0.0f;
                normal.z = sumZ;
                normal.w = 0.0f;
                Vec_SubTo(&arm, &v, position);
                Vec_Cross(&move, spin, &arm);
                Vec_AddTo(&move, velocity, &move);
                Vec_Scale(&move, &move, 0.01666f);
                scale = -Vec_Dot(&move, &normal);
                if (scale > 0.0f) {
                    if (scale > contact->depth) {
                        contact->depth = scale;
                    }
                    Vec_AddTo(&contact->point, &contact->point, &v);
                    Vec_Add(&contact->normal, &normal, &contact->normal);
                    contact->hits++;
                }
                goto done;
            }
        }
    }
general:
    for (i = 0; i < count; i++) {
        if (sides[i] == CORNERS_ABOVE) {
            Vec4 up;
            Vec4 fromMiddle;
            Vec4 fromCorner;
            Vec_SubTo(&fromMiddle, &gpDrivableVertices[hits[i].fence->vertices[0]], position);
            contact->flags |= CONTACT_EDGE;
            up.x = 0.0f;
            up.y = 1.0f;
            up.z = 0.0f;
            up.w = 0.0f;
#ifdef VERSION_RELEASE
            for (j = 0; j < 8; j++) {
                f32 depth;

                Vec_Sub(&fromCorner, &corners[j], &gpDrivableVertices[hits[i].fence->vertices[0]]);
                Vec_SubTo(&v, &gpDrivableVertices[hits[i].fence->vertices[1]],
                          &gpDrivableVertices[hits[i].fence->vertices[0]]);
                Vec_Normalize3(&v, &v);
                Vec_AddScaledTo(&v, &gpDrivableVertices[hits[i].fence->vertices[0]], &v, -Vec_Dot3(&fromCorner, &v));
                depth = v.y - corners[j].y;
                if (depth > 0.0f) {
                    Vec_SubTo(&fromCorner, &gpDrivableVertices[hits[i].fence->vertices[0]], &corners[j]);
                    if (speed > 3.125f || Vec_Dot3(&fromMiddle, &fromCorner) < 0.0f) {
                        if (leaving[i] && speed > 6.25f) {
                            if (depth > contact->depth) {
                                contact->depth = depth;
                            }
                            Vec_AddTo(&contact->point, &contact->point, &corners[j]);
                            Vec_Add(&contact->normal, &up, &contact->normal);
                            contact->hits++;
                        } else {
                            if (0.015625f > contact->depth) {
                                contact->depth = 0.015625f;
                            }
                            Vec_AddTo(&contact->point, &contact->point, &corners[j]);
                            Vec_Add(&contact->normal, &up, &contact->normal);
                            contact->hits++;
                        }
                    }
                }
            }
#else
            for (j = 0; j < 8; j++) {
                if (tops[i] - corners[j].y > 0.0f) {
                    Vec_SubTo(&fromCorner, &gpDrivableVertices[hits[i].fence->vertices[0]], &corners[j]);
                    if (speed > 1.25f || Vec_Dot3(&fromMiddle, &fromCorner) < 0.0f) {
                        if (0.015625f > contact->depth) {
                            contact->depth = 0.015625f;
                        }
                        Vec_AddTo(&contact->point, &contact->point, &corners[j]);
                        Vec_Add(&contact->normal, &up, &contact->normal);
                        contact->hits++;
                    }
                }
            }
#endif
        } else if (sides[i] == CORNERS_BELOW) {
            Vec4 down;
            Vec4 fromMiddle;
            Vec4 fromCorner;
            Vec_SubTo(&fromMiddle, &gpDrivableVertices[hits[i].fence->vertices[0]], position);
            contact->flags |= CONTACT_EDGE;
            down.x = 0.0f;
            down.y = -1.0f;
            down.z = 0.0f;
            down.w = 0.0f;
            for (j = 0; j < 8; j++) {
                if (corners[j].y - bottoms[i] > 0.0f) {
                    Vec_SubTo(&fromCorner, &gpDrivableVertices[hits[i].fence->vertices[0]], &corners[j]);
                    if (Vec_Dot3(&fromMiddle, &fromCorner) < 0.0f) {
                        if (0.015625f > contact->depth) {
                            contact->depth = 0.015625f;
                        }
                        Vec_AddTo(&contact->point, &contact->point, &corners[j]);
                        Vec_Add(&contact->normal, &down, &contact->normal);
                        contact->hits++;
                    }
                }
            }
        } else {
            hit = hits + i;

            for (j = 0; j < 8; j++) {
                if (hit->distances[j] < 0.0f) {
                    if (-hit->distances[j] > contact->depth) {
                        contact->depth = -hit->distances[j];
                    }
                    Vec_AddTo(&contact->point, &contact->point, &corners[j]);
                    Vec_Add(&contact->normal, &hit->normal, &contact->normal);
                    contact->hits++;
                }
            }
        }
    }
done:
    if (Vec_Length3(&contact->normal) < 0.01f) {
        Vec_Normalize3(&v, velocity);
        Vec_Negate3(&contact->normal, &v);
    }
    Contact_Average(contact);
}

#ifdef VERSION_RELEASE
STATIC void VectorClusterCollider_TestForWallCollisionsNew(Collider *self, Physics *body)
{
    ColliderContact *contact = &self->fence;
    TrkFence *fence;
    s32 count;
    s32 i;
    Vec4 half;
    TrkFenceHit hits[MAX_FENCE_HITS];
    Vec4 normal;
    Vec4 v;
    Vec4 local;
    Vec4 from;
    Vec4 side;
    Vec4 point;
    f32 depth;

    Contact_Clear(contact);
    fence = TrkInfo_CollideWithFenceFunc(&body->matrix.row[3], &self->position, &normal, "UCollide.c", 1660);
    if (fence) {
        ClearQuad(&from);
        Vec_Sub3(&v, &self->position, &body->matrix.row[3]);
        Mat_Load(&body->matrix);
        Vec_InverseRotateLoaded(&v, &local);
        Collider_GetIntersectionWithBox2(&self->box, &local, &from, &v, &side);
        Mat_Load(&body->matrix);
        /*
         * BUG (release only): This must turn the point from the axes of the body to the axes of the world, but it
         * does the inverse rotation again. The code runs when the center of a body crosses a fence in one frame.
         * Unless the axes of the body agree with the world axes, the contact point and the depth are wrong.
         */
        Vec_InverseRotateLoadedTo(&local, &v);
        Vec_Add(&point, &body->matrix.row[3], &local);
        Vec_SubTo3(&v, &gpDrivableVertices[fence->vertices[0]], &point);
        depth = Vec_Dot3(&v, &normal);
        /*
         * BUG (release only): When the normal points away from the side that the body came from, the code turns the
         * normal, but not the sign of the depth. The depth of the contact thus stays 0. The collision applies a
         * force, but it does not move the body back through the fence.
         */
        if (depth < 0.0f) {
            Vec_Flip3(&normal, &normal);
        }
        if (depth > contact->depth) {
            contact->depth = depth;
        }
        Vec_AddTo(&contact->point, &contact->point, &point);
        Vec_Add(&contact->normal, &normal, &contact->normal);
        /*
         * BUG (release only): This branch does not store the type of the fence and does not set CONTACT_SOLID. The
         * vehicle code then uses the type from an earlier contact to select the collision sound. It also does not
         * show the hit particles.
         */
        contact->hits++;
    } else {
        half.x = self->box.half[0];
        half.y = self->box.half[1];
        half.z = self->box.half[2];
        count = TrkInfo_CollideBBoxWithFencesFunc(&body->matrix, &self->box.middle, &half, hits, "UCollide.c", 1680);
        if (count) {
            contact->kind = hits[0].fence->kind;
            Collide_CollideBBoxWithFences(contact, hits, count, &body->matrix.row[3], &self->position,
                                          &body->velocity, &body->spin, self->ground);
            for (i = 0; i < count; i++) {
                switch (hits[i].fence->kind) {
                case 0:
                case 3:
                case 4:
                case 5:
                case 6:
                case 7:
                case 14:
                case 15:
                case 18:
                    contact->flags |= CONTACT_SOLID;
                    break;
                }
            }
        }
    }
}
#else
STATIC void VectorClusterCollider_TestForWallCollisionsNew(Collider *self, Physics *body)
{
    Vec4 half;
    TrkFenceHit hits[MAX_FENCE_HITS];
    ColliderContact *contact = &self->fence;
    s32 count;
    s32 i;

    Contact_Clear(contact);
    half.x = self->box.half[0];
    half.y = self->box.half[1];
    half.z = self->box.half[2];
    count = TrkInfo_CollideBBoxWithFencesFunc(&body->matrix, &self->box.middle, &half, hits, "UCollide.c", 1680);
    if (count) {
        /*
         * FIXED BUG (prototype only): Nothing stores the type of the fence in the contact of a car. The vehicle code
         * uses this type to select the sound of a hard collision, thus the sound does not agree with the fence. The
         * release stores the type before this call.
         */
        Collide_CollideBBoxWithFences(contact, hits, count, &body->matrix.row[3], &body->velocity, &body->spin,
                                      self->ground);
        for (i = 0; i < count; i++) {
            switch (hits[i].fence->kind) {
            case 0:
            case 3:
            case 4:
            case 5:
            case 6:
            case 7:
            case 14:
            case 15:
            case 18:
                contact->flags |= CONTACT_SOLID;
                break;
            }
        }
    }
}
#endif

static inline s32 VectorClusterCollider_IsSettling(Physics *body, f32 *dampening)
{
    s32 settling;

    if (body->speed < 1.5018656f) {
        if (body->spinSpeed < PI / 4.0f) {
            *dampening = 17.748535f;
        } else if (body->spinSpeed < PI / 2.0f) {
            *dampening = 8.874268f;
        } else if (body->spinSpeed < PI) {
            *dampening = 4.437134f;
        } else if (body->spinSpeed < 2.0f * PI) {
            *dampening = 2.218567f;
        }
        if (body->spinSpeed < PI) {
            *dampening = 1.1092834f;
        }
    }
    settling = 0;
    return settling;
}

static inline void VectorClusterCollider_Settle(VectorClusterCollider *self, Physics *body, f32 dampening, s32 *axis)
{
    Vec4 up;
    Vec4 slow;

    up.x = Vec_Dot(&self->groundNormal, &body->matrix.row[0]);
    up.y = Vec_Dot(&self->groundNormal, &body->matrix.row[1]);
    up.z = Vec_Dot(&self->groundNormal, &body->matrix.row[2]);
    if (up.x > 0.85f) {
        *axis = 0;
    } else if (up.x < -0.85f) {
        *axis = 1;
    } else if (up.z > 0.85f) {
        *axis = 2;
    } else if (up.z < -0.85f) {
        *axis = 3;
    } else if (up.y > 0.85f) {
        *axis = 4;
    } else if (up.y < -0.85f) {
        *axis = 5;
    } else {
        return;
    }
    Vec_Scale(&slow, &body->spin, -dampening);
    Vec_AddTo(&body->torque, &body->torque, &slow);
    if (Vec_Length(&body->velocity) < 0.625f && body->spinSpeed < PI / 8.0f) {
        body->flags |= PHYSICS_ASLEEP;
    }
}

STATIC void VectorClusterCollider_SimulateTerrainCollision(PhysicalObject *object, VectorClusterCollider *self,
                                                           Physics *body, f32 dt)
{
    ColliderContact *contact;

    self->unk_3D0 = 0;
    if (self->flags & COLLIDER_FENCES) {
        Vec4 force;
        Vec4 arm;
        Vec4 localArm;
        Vec4 flat;
        f32 dot;

        VectorClusterCollider_TestForWallCollisionsNew((Collider *)self, body);
        if (self->fence.hits) {
#ifdef VERSION_RELEASE
            f32 friction;

            self->contactTime = 0.0f;
            friction = 0.0f;
            if (self->slipperyTime == 0.0f) {
                friction = self->fenceFriction;
            }
#else
            self->airTime = 0.0f;
#endif
            Collider_ComputeCollisionForceAndDisplace(&self->fence, body, dt, 0, &arm, &localArm, &force,
                                                      self->fenceBounce, 2.0115292f * body->mass * self->fenceLimit,
                                                      FENCE_FRICTION(self));
            if (!(self->fence.flags & CONTACT_EDGE)) {
                if (self->flags & COLLIDER_FLAT_FENCES) {
                    dot = Vec_Dot3(&self->groundNormal, &self->fence.normal);
                    if (dot > 0.001953f) {
                        Vec_Scale(&flat, &self->groundNormal, dot);
                        Vec_SubTo(&flat, &self->fence.normal, &flat);
                        Vec_Normalize(&flat, &flat);
                        Vec_Project(&force, &force, &flat);
                    }
                }
                if (self->flags & COLLIDER_ONE_AXIS) {
                    Physics_AddTorquingForceOneAxis(self->fenceTorque, body, &force, &arm, 1);
                } else {
                    Physics_AddScaledTorquingForce(self->fenceTorque, body, &force, &arm);
                }
            } else {
                Physics_AddScaledTorquingForce(self->fenceTorque, body, &force, &arm);
            }
        }
    }
    if (self->flags & COLLIDER_GROUND) {
        Vec4 force;
        Vec4 arm;
        Vec4 localArm;
        f32 dampening;
        s32 axis;

        contact = &self->floor;
        VectorClusterCollider_TestForGroundCollisions(self, body);
        if (contact->hits && (!object || !(object->flags & OBJECT_FLOATS))) {
#ifdef VERSION_RELEASE
            f32 friction;

            friction = 0.0f;
            if (self->slipperyTime == 0.0f) {
                friction = self->groundFriction;
            }
#endif
            Collider_ComputeCollisionForceAndDisplace(contact, body, dt, 0, &arm, &localArm, &force,
                                                      self->groundBounce, body->weight * self->groundLimit,
                                                      GROUND_FRICTION(self));
            if (VectorClusterCollider_IsSettling(body, &dampening)) {
                VectorClusterCollider_Settle(self, body, dampening, &axis);
            }
#ifdef VERSION_RELEASE
            self->contactTime = 0.0f;
#endif
            self->airTime = 0.0f;
            Physics_AddScaledTorquingForce(1.0f, body, &force, &arm);
        }
    }
}

STATIC s32 VectorClusterCollider_Init(VectorClusterCollider *self, VectorClusterColliderInit *init)
{
    s32 j, i;

    if (!Collider_Init((Collider *)self, (ColliderInit *)init)) {
        return 0;
    }
    Mat_Copy(&self->localCorners[0], &init->corners[0]);
    Mat_Copy(&self->localCorners[1], &init->corners[4]);
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 4; j++) {
            self->polys[i][j] = NULL;
        }
    }
    self->simulate = (ColliderSimulateFunc)VectorClusterCollider_SimulateTerrainCollision;
    self->terrain = (ColliderTerrainFunc)VectorClusterCollider_ComputeTerrainInfo;
    self->preProcess = (ColliderPreProcessFunc)VectorClusterCollider_PreProcess;
    self->unk_1E4 = 0;
    self->shape = COLLISION_BOX;
    return 1;
}

static inline s32 VectorClusterCollider_InitOrFree(VectorClusterCollider *self, VectorClusterColliderInit *init)
{
    if (!VectorClusterCollider_Init(self, init)) {
        if (self != NULL) {
            Circular_MemFreeFunc(self);
        }
        return 0;
    }
    return 1;
}

VectorClusterCollider *VectorClusterCollider_Create(VectorClusterColliderInit *init)
{
    VectorClusterCollider *self = Circular_MemAllocFunc(sizeof(VectorClusterCollider), 2, OBJECT_ALIGN);

    if (self == NULL) {
        return NULL;
    }
    if (!VectorClusterCollider_InitOrFree(self, init)) {
        return NULL;
    }
    return self;
}

STATIC void Collider_CollideObjects(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, PhysicalObject *b,
                                    Vec4 *pointB, Vec4 *normalB, f32 dt)
{
    Vec4 relativeA;
    Vec4 relativeB;
    Vec4 velocityA;
    Vec4 velocityB;
    Vec4 forceA;
    Vec4 forceB;
    Vec4 along;
    Vec4 across;
    f32 massB;
    f32 sum;
    f32 product;
    f32 bounce;
    f32 massA;
    f32 dot;
    f32 amount;
    f32 limit;

    bounce = OBJECT_COLLIDER(a)->objectBounce + OBJECT_COLLIDER(b)->objectBounce;
    Vec_Cross(&velocityA, &a->body->spin, pointA);
    Vec_AddTo(&velocityA, &a->body->velocity, &velocityA);
    Vec_Cross(&velocityB, &b->body->spin, pointB);
    Vec_AddTo(&velocityB, &b->body->velocity, &velocityB);
    Vec_SubTo(&relativeA, &velocityA, &velocityB);
    Vec_Negate3(&relativeB, &relativeA);
    if (a->flags & OBJECT_VEHICLE && b->flags & OBJECT_VEHICLE) {
        massA = a->body->mass * a->body->hitMassScale;
        massB = b->body->mass * b->body->hitMassScale;
    } else {
        massA = a->body->mass;
        massB = b->body->mass;
        if (a->body->flags & PHYSICS_FIXED) {
            massB = 3.0f * massA;
        } else if (b->body->flags & PHYSICS_FIXED) {
            massA = 3.0f * massB;
        }
#ifdef VERSION_RELEASE
        if (a->flags & OBJECT_HEAVY) {
            OBJECT_COLLIDER(b)->slipperyTime = 0.1f;
        } else if (b->flags & OBJECT_HEAVY) {
            OBJECT_COLLIDER(a)->slipperyTime = 0.1f;
        }
#endif
    }
    if ((a->flags | b->flags) & OBJECT_HEAVY) {
        if (a->flags & OBJECT_HEAVY && !(b->flags & OBJECT_HEAVY)) {
            amount = 0.1f * massA;
            if (massB > amount) {
                massB = amount;
            }
        } else if (b->flags & OBJECT_HEAVY && !(a->flags & OBJECT_HEAVY)) {
            amount = 0.1f * massB;
            if (massA > amount) {
                massA = amount;
            }
        }
    }
    product = massB * massA;
    sum = massA + massB;
    dot = Vec_Dot3(&relativeA, normalB);
    if (dot < 0.0f) {
        OBJECT_COLLIDER(a)->hitSpeed = -dot;
        Vec_Normalize3(&along, pointA);
        OBJECT_COLLIDER(a)->relativeSpeed = Vec_Length3(&relativeB);
        if (OBJECT_COLLIDER(a)->relativeSpeed > 0.000001f) {
            Vec_Scale3(&OBJECT_COLLIDER(a)->hitDirection, &relativeB, 1.0f / OBJECT_COLLIDER(a)->relativeSpeed);
        }
        amount = AbsFloat(Vec_Dot3(&OBJECT_COLLIDER(a)->hitDirection, &along));
        amount *= amount;
        amount = -bounce * (0.25f + 0.75f * amount);
        Vec_Scale(&along, normalB, dot);
        Vec_Scale(&forceA, &along, amount * product / (dt * sum));
        Vec_SubTo(&across, &relativeA, &along);
        amount = Vec_Unit3(&across, &across);
        if (amount > 0.0001f) {
            amount = -OBJECT_COLLIDER(a)->objectFriction * Vec_Length3(&forceA);
            massA = -(5.0f * massA);
            if (amount < massA) {
                amount = massA;
            }
            Vec_AddScaled(&forceA, &across, &forceA, amount);
        }
        OBJECT_COLLIDER(a)->hitForward = Vec_Dot(&a->body->matrix.row[0], &OBJECT_COLLIDER(a)->hitDirection);
        amount = 0.5f + 0.5f * AbsFloat(OBJECT_COLLIDER(a)->hitForward);
        if (!(a->body->flags & PHYSICS_FIXED)) {
            if (OBJECT_COLLIDER(a)->flags & COLLIDER_LEVEL) {
                forceA.y = 0.0f;
            }
            Physics_AddScaledTorquingForce(amount, a->body, &forceA, pointA);
        }
        CopyQuadTo(&forceA, &OBJECT_COLLIDER(a)->hitForce);
        OBJECT_COLLIDER(a)->flags |= COLLIDER_HIT;
    }
    dot = Vec_Dot(&relativeB, normalA);
    if (dot < 0.0f) {
        OBJECT_COLLIDER(b)->hitSpeed = -dot;
        Vec_Normalize3(&along, pointB);
        OBJECT_COLLIDER(b)->relativeSpeed = Vec_Length3(&relativeA);
        if (OBJECT_COLLIDER(b)->relativeSpeed > 0.000001f) {
            Vec_Scale3(&OBJECT_COLLIDER(b)->hitDirection, &relativeA, 1.0f / OBJECT_COLLIDER(b)->relativeSpeed);
        }
        amount = AbsFloat(Vec_Dot3(&OBJECT_COLLIDER(b)->hitDirection, &along));
        amount *= amount;
        amount = -bounce * (0.25f + 0.75f * amount);
        Vec_Scale(&along, normalA, dot);
        Vec_Scale(&forceB, &along, amount * product / (dt * sum));
        Vec_SubTo(&across, &relativeB, &along);
        amount = Vec_Unit3(&across, &across);
        if (amount > 0.0001f) {
            amount = -OBJECT_COLLIDER(b)->objectFriction * Vec_Length3(&forceB);
            limit = 5.0f * massB;
            limit = -limit;
            if (amount < limit) {
                amount = limit;
            }
            Vec_AddScaled(&forceB, &across, &forceB, amount);
        }
        OBJECT_COLLIDER(b)->hitForward = Vec_Dot(&b->body->matrix.row[0], &OBJECT_COLLIDER(b)->hitDirection);
        amount = 0.5f + 0.5f * AbsFloat(OBJECT_COLLIDER(b)->hitForward);
        if (!(b->body->flags & PHYSICS_FIXED)) {
            if (OBJECT_COLLIDER(b)->flags & COLLIDER_LEVEL) {
                forceB.y = 0.0f;
            }
            Physics_AddScaledTorquingForce(amount, b->body, &forceB, pointB);
        }
        CopyQuadTo(&forceB, &OBJECT_COLLIDER(b)->hitForce);
        OBJECT_COLLIDER(b)->flags |= COLLIDER_HIT;
    }
}

STATIC void Collider_CollideSpheres(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, PhysicalObject *b,
                                    Vec4 *pointB, Vec4 *normalB, f32 dt)
{
    Vec4 relativeA;
    Vec4 relativeB;
    Vec4 velocityA;
    Vec4 velocityB;
    Vec4 forceA;
    Vec4 forceB;
    Vec4 along;
    Vec4 across;
    f32 massB;
    f32 sum;
    f32 product;
    f32 bounce;
    f32 massA;
    f32 dot;
    f32 amount;
    f32 limit;

    bounce = (OBJECT_COLLIDER(a)->objectBounce + OBJECT_COLLIDER(b)->objectBounce) / 2.0f;
    Vec_Cross(&velocityA, &a->body->spin, pointA);
    Vec_AddTo(&velocityA, &a->body->velocity, &velocityA);
    Vec_Cross(&velocityB, &b->body->spin, pointB);
    Vec_AddTo(&velocityB, &b->body->velocity, &velocityB);
    Vec_SubTo(&relativeA, &velocityA, &velocityB);
    Vec_Negate3(&relativeB, &relativeA);
    massA = a->body->mass;
    massB = b->body->mass;
    product = massB * massA;
    sum = massA + massB;
    dot = relativeA.x * normalB->x + relativeA.y * normalB->y + relativeA.z * normalB->z + relativeA.w * normalB->w;
    if (dot < 0.0f) {
        OBJECT_COLLIDER(a)->hitSpeed = -dot;
        Vec_Normalize(&along, pointA);
        Vec_Normalize(&across, &relativeB);
        amount = AbsFloat(Vec_Dot3(&across, &along));
        amount *= amount;
        amount = -bounce * (0.25f + 0.75f * amount);
        Vec_Scale(&along, normalB, dot);
        Vec_Scale(&forceA, &along, amount * product / (dt * sum));
        Vec_SubTo(&across, &relativeA, &along);
        amount = Vec_Unit(&across, &across);
        if (amount > 0.0001f) {
            amount = -OBJECT_COLLIDER(a)->objectFriction * Vec_Length(&forceA);
            limit = -(5.0f * massA);
            if (amount < limit) {
                amount = limit;
            }
            Vec_Scale(&across, &across, amount);
            Vec_AddTo(&forceA, &across, &forceA);
        }
        if (!(a->body->flags & PHYSICS_FIXED)) {
            Physics_AddTorquingForce(a->body, &forceA, pointA);
            OBJECT_COLLIDER(a)->flags |= COLLIDER_HIT;
        }
    }
    dot = Vec_Dot(&relativeB, normalA);
    if (dot < 0.0f) {
        OBJECT_COLLIDER(b)->hitSpeed = -dot;
        Vec_Normalize(&along, pointB);
        Vec_Normalize(&across, &relativeA);
        amount = AbsFloat(Vec_Dot3(&across, &along));
        amount *= amount;
        amount = -bounce * (0.25f + 0.75f * amount);
        Vec_Scale(&along, normalA, dot);
        Vec_Scale(&forceB, &along, amount * product / (dt * sum));
        Vec_SubTo(&across, &relativeB, &along);
        amount = Vec_Unit(&across, &across);
        if (amount > 0.0001f) {
            amount = -OBJECT_COLLIDER(b)->objectFriction * Vec_Length(&forceB);
            limit = -(5.0f * massB);
            if (amount < limit) {
                amount = limit;
            }
            Vec_Scale(&across, &across, amount);
            Vec_AddTo(&forceB, &across, &forceB);
        }
        if (!(b->body->flags & PHYSICS_FIXED)) {
            Physics_AddTorquingForce(b->body, &forceB, pointB);
            OBJECT_COLLIDER(b)->flags |= COLLIDER_HIT;
        }
    }
}

STATIC u8 Collider_GetIntersectionWithBox2(ColliderBox *box, Vec4 *direction, Vec4 *from, Vec4 *point, Vec4 *normal)
{
    Vec4 plane;
    Vec4 half;
    Vec4 size;
    f32 t;
    f32 z, x, y;

    Vec_Normalize(direction, direction);
    plane.x = direction->x > 0.0f ? box->half[0] : -box->half[0];
    plane.y = direction->y > 0.0f ? box->half[1] : -box->half[1];
    plane.z = direction->z > 0.0f ? box->half[2] : -box->half[2];
    half.x = box->half[0];
    half.y = box->half[1];
    half.z = box->half[2];
    size.x = AbsFloat(direction->x);
    size.y = AbsFloat(direction->y);
    size.z = AbsFloat(direction->z);
    if (size.y < NEARLY_ZERO && size.z < NEARLY_ZERO) {
side_x:
        if (size.x < NEARLY_ZERO) {
            return 0;
        }
        t = (plane.x - from->x) / direction->x;
        point->x = plane.x;
        point->y = from->y + t * direction->y;
        point->z = from->z + t * direction->z;
        normal->x = direction->x > 0.0f ? 1.0f : -1.0f;
        normal->w = 0.0f;
        normal->z = 0.0f;
        normal->y = 0.0f;
    } else if (size.x < NEARLY_ZERO && size.z < NEARLY_ZERO) {
side_y:
        if (size.y < NEARLY_ZERO) {
            return 0;
        }
        t = (plane.y - from->y) / direction->y;
        point->y = plane.y;
        point->z = from->z + t * direction->z;
        point->x = from->x + t * direction->x;
        normal->y = direction->y > 0.0f ? 1.0f : -1.0f;
        normal->w = 0.0f;
        normal->z = 0.0f;
        normal->x = 0.0f;
    } else if (size.x < NEARLY_ZERO && size.y < NEARLY_ZERO) {
side_z:
        if (size.z < NEARLY_ZERO) {
            return 0;
        }
        t = (plane.z - from->z) / direction->z;
        point->z = plane.z;
        point->y = from->y + t * direction->y;
        point->x = from->x + t * direction->x;
        normal->z = direction->z > 0.0f ? 1.0f : -1.0f;
        normal->w = 0.0f;
        normal->y = 0.0f;
        normal->x = 0.0f;
    } else {
        if (direction->x > 0.0f) {
            x = box->half[0] - from->x;
        } else {
            x = from->x + box->half[0];
        }
        if (direction->y > 0.0f) {
            y = box->half[1] - from->y;
        } else {
            y = from->y + box->half[1];
        }
        if (direction->z > 0.0f) {
            z = box->half[2] - from->z;
        } else {
            z = from->z + box->half[2];
        }
        t = z * size.x - x * size.z;
        if (t < 0.0f) {
            t = y * size.z - z * size.y;
            if (!(t > 0.0f)) {
                goto side_y;
            }
            goto side_z;
        }
        if (!(x * size.y < y * size.x)) {
            goto side_y;
        }
        goto side_x;
    }
    point->x += box->middle.x;
    point->y += box->middle.y;
    point->z += box->middle.z;
    point->w = 1.0f;
    return 1;
}

#define Collider_AvoidLastMove(object, move, moveA, moveB, direction, back) \
    { \
        f32 amount = Vec_Length(move); \
\
        if (amount > 0.000001f) { \
            Vec_Scale(direction, move, 1.0f / amount); \
        } \
        if (amount > 0.001f) { \
            amount = Vec_Dot(&(object)->body->lastDisplacement, direction); \
            if (amount < 0.0f) { \
                Vec_Scale(back, direction, amount); \
                Vec_AddTo(moveA, back, moveA); \
                Vec_AddTo(moveB, back, moveB); \
            } \
        } \
    }

STATIC u8 Collider_GetCollisionPointsAndDisplacement_BoxToBox(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, Vec4 *moveA,
                                                              PhysicalObject *b, Vec4 *pointB, Vec4 *normalB, Vec4 *moveB)
{
    Vec4 local;
    Vec4 endsA[3];
    s32 i, j;
    s32 bestB;
    f32 best;
    Vec4 endsB[3];
    u8 hit;
    Vec4 worldA[3];
    Vec4 worldB[3];
    s32 bestA;
    ColliderBox *boxA;
    Vec4 between[3][3];
    Mat44 *matrixB;
    f32 squares[3][3];
    Vec4 localNormalA;
    Mat44 *matrixA;
    Vec4 localNormalB;
    Vec4 centerA;
    Vec4 centerB;
    Vec4 direction;
    ColliderBox *boxB;

    bestA = 0;
    best = 1e21f;
    matrixA = &a->body->matrix;
    boxA = &OBJECT_COLLIDER(a)->box;
    matrixB = &b->body->matrix;
    bestB = 0;
    boxB = &OBJECT_COLLIDER(b)->box;
    if (OBJECT_COLLIDER(a)->shape == COLLISION_CYLINDER && OBJECT_COLLIDER(b)->shape == COLLISION_CYLINDER) {
        hit = 1;
    } else {
        hit = 0;
    }
    Mat_Load(matrixA);
    Vec_TransformLoaded(&centerA, &OBJECT_COLLIDER(a)->box.middle);
    Mat_Load(matrixB);
    Vec_TransformLoaded(&centerB, &OBJECT_COLLIDER(b)->box.middle);
    CopyQuadTo(&boxA->halfLength, &endsA[0]);
    ClearQuad(&endsA[1]);
    Vec_Negate(&endsA[2], &boxA->halfLength);
    Vec_AddScaledTo(&worldA[0], &centerA, &matrixA->row[boxA->longAxis], (&endsA[0].x)[boxA->longAxis]);
    CopyQuadTo(&centerA, &worldA[1]);
    Vec_AddScaledTo(&worldA[2], &centerA, &matrixA->row[boxA->longAxis], (&endsA[2].x)[boxA->longAxis]);
    CopyQuad(&endsB[0], &boxB->halfLength);
    ClearQuad(&endsB[1]);
    Vec_Negate(&endsB[2], &boxB->halfLength);
    Vec_AddScaledTo(&worldB[0], &centerB, &matrixB->row[boxB->longAxis], (&endsB[0].x)[boxB->longAxis]);
    CopyQuadTo(&centerB, &worldB[1]);
    Vec_AddScaledTo(&worldB[2], &centerB, &matrixB->row[boxB->longAxis], (&endsB[2].x)[boxB->longAxis]);
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            Vec_Sub(&between[i][j], &worldA[i], &worldB[j]);
            squares[i][j] = Vec_Dot(&between[i][j], &between[i][j]);
            if (squares[i][j] < best) {
                best = squares[i][j];
                bestA = i;
                bestB = j;
            }
        }
    }
    Mat_Load(matrixA);
    Vec_InverseRotateLoadedTo(&local, &between[bestA][bestB]);
    hit = Collider_GetIntersectionWithBox2(boxA, &local, &endsA[bestA], &OBJECT_COLLIDER(a)->localPoint,
                                           &localNormalA);
    if (!hit) {
        return 0;
    }
    Vec_Negate(&between[bestA][bestB], &between[bestA][bestB]);
    Mat_Load(matrixB);
    Vec_InverseRotateLoadedTo(&local, &between[bestA][bestB]);
    hit = Collider_GetIntersectionWithBox2(boxB, &local, &endsB[bestB], &OBJECT_COLLIDER(b)->localPoint,
                                           &localNormalB);
    if (!hit) {
        return 0;
    }
    Mat_Load(matrixA);
    Vec_RotateLoaded(pointA, &OBJECT_COLLIDER(a)->localPoint);
    Vec_RotateLoaded(normalA, &localNormalA);
    Mat_Load(matrixB);
    Vec_RotateLoaded(pointB, &OBJECT_COLLIDER(b)->localPoint);
    Vec_RotateLoaded(normalB, &localNormalB);
    Vec_AddInto(pointA, &matrixA->row[3], &OBJECT_COLLIDER(a)->hitPoint);
    OBJECT_COLLIDER(a)->hitPoint.w = 1.0f;
    Vec_AddInto(pointB, &matrixB->row[3], &OBJECT_COLLIDER(b)->hitPoint);
    OBJECT_COLLIDER(b)->hitPoint.w = 1.0f;
    Vec_SubTo(moveA, &OBJECT_COLLIDER(b)->hitPoint, &OBJECT_COLLIDER(a)->hitPoint);
    if (Vec_Dot3(&between[bestA][bestB], moveA) > 0.0f) {
        if (a->body->flags & PHYSICS_FIXED && !(b->body->flags & PHYSICS_FIXED)) {
            Vec_Flip3(moveB, moveA);
            ClearQuad(moveA);
        } else if (b->body->flags & PHYSICS_FIXED && !(a->body->flags & PHYSICS_FIXED)) {
            ClearQuad(moveB);
        } else {
            u128 lastA = *(u128 *)&a->body->lastDisplacement;
            u128 lastB = *(u128 *)&b->body->lastDisplacement;
            s32 movedA = Quad_IsSet(lastA);
            s32 movedB = Quad_IsSet(lastB);

            moveA->x *= 0.5f;
            moveA->y *= 0.5f;
            moveA->z *= 0.5f;
            moveA->w = 0.0f;
            Vec_Negate3(moveB, moveA);
            if (movedA && !movedB) {
                Collider_AvoidLastMove(a, moveA, moveA, moveB, &direction, &local);
            } else if (!movedA && movedB) {
                Collider_AvoidLastMove(b, moveB, moveA, moveB, &direction, &local);
            }
        }
        Vec_Project(moveA, moveA, normalB);
        Vec_Project(moveB, moveB, normalA);
        return 1;
    }
    return 0;
}

static inline void Box_PlaceEnd(Vec4 *world, Vec4 *center, Mat44 *matrix, ColliderBox *box, Vec4 *end)
{
    Vec_AddScaledTo(world, center, &matrix->row[box->longAxis], (&end->x)[box->longAxis]);
}

STATIC u8 Collider_GetCollisionPointsAndDisplacement_BoxToSphere(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, Vec4 *moveA,
                                                                 PhysicalObject *b, Vec4 *pointB, Vec4 *normalB, Vec4 *moveB)
{
    Vec4 ends[2];
    Vec4 local;
    Vec4 world[2];
    Vec4 between[2];
    Vec4 localNormal;
    Vec4 centerA;
    Vec4 centerB;
    Vec4 direction;
    f32 squares[2];
    f32 best = 4096.0f;
    Mat44 *matrix = &a->body->matrix;
    ColliderBox *box = &OBJECT_COLLIDER(a)->box;
    Mat44 *matrixB = &b->body->matrix;
    f32 radius = OBJECT_COLLIDER(b)->radius;
    s32 nearest = 0;
    s32 i;
    s32 which = 0;
    u8 hit;

    Mat_Load(matrix);
    Vec_TransformLoaded(&centerA, &box->middle);
    Mat_Load(matrixB);
    Vec_TransformLoaded(&centerB, &OBJECT_COLLIDER(b)->box.middle);
    CopyQuad(&ends[0], &box->halfLength);
    Vec_NegateTo(&ends[1], &box->halfLength);
    Box_PlaceEnd(&world[0], &centerA, matrix, box, &ends[0]);
    Box_PlaceEnd(&world[1], &centerA, matrix, box, &ends[1]);
    for (i = 0; i < 2; i++) {
        Vec_SubTo(&between[which], &centerB, &world[i]);
        squares[i] = Vec_Dot(&between[which], &between[which]);
        if (squares[i] < best) {
            best = squares[i];
            nearest = i;
            which ^= 1;
        }
    }
    which ^= 1;
    if (AbsFloat(squares[nearest ^ 1] - squares[nearest]) < 0.0039f) {
        Vec_Sub(&between[which], &centerA, &centerB);
        Mat_Load(matrix);
        Vec_InverseRotateLoaded(&between[which], &local);
        hit = Collider_GetIntersectionWithBox2(box, &local, &gvec4flt_zero, &OBJECT_COLLIDER(a)->localPoint,
                                               &localNormal);
        if (!hit) {
            return 0;
        }
    } else {
        Mat_Load(matrix);
        Vec_InverseRotateLoadedTo(&local, &between[which]);
        hit = Collider_GetIntersectionWithBox2(box, &local, &ends[nearest], &OBJECT_COLLIDER(a)->localPoint,
                                               &localNormal);
        if (!hit) {
            return 0;
        }
    }
    Vec_RotateLoaded(pointA, &OBJECT_COLLIDER(a)->localPoint);
    Vec_RotateLoaded(normalA, &localNormal);
    pointA->w = 0.0f;
    Vec_Normalize(normalB, &between[which]);
    Vec_Flip3(normalB, normalB);
    Vec_Scale(pointB, normalB, radius);
    Vec_AddInto(pointA, &matrix->row[3], &OBJECT_COLLIDER(a)->hitPoint);
    OBJECT_COLLIDER(a)->hitPoint.w = 1.0f;
    Vec_AddInto(pointB, &centerB, &OBJECT_COLLIDER(b)->hitPoint);
    OBJECT_COLLIDER(b)->hitPoint.w = 1.0f;
    Vec_SubTo(moveA, &OBJECT_COLLIDER(b)->hitPoint, &OBJECT_COLLIDER(a)->hitPoint);
    if (Vec_Dot3(&between[which], moveA) < 0.0f) {
        if (a->body->flags & PHYSICS_FIXED && !(b->body->flags & PHYSICS_FIXED)) {
            Vec_Flip3(moveB, moveA);
            ClearQuad(moveA);
        } else if (b->body->flags & PHYSICS_FIXED && !(a->body->flags & PHYSICS_FIXED)) {
            ClearQuad(moveB);
        } else {
            u128 lastA = *(u128 *)&a->body->lastDisplacement;
            u128 lastB = *(u128 *)&b->body->lastDisplacement;
            s32 movedA = Quad_IsSet(lastA);
            s32 movedB = Quad_IsSet(lastB);

            moveA->x *= 0.5f;
            moveA->y *= 0.5f;
            moveA->z *= 0.5f;
            moveA->w = 0.0f;
            Vec_Negate3(moveB, moveA);
            if (movedA && !movedB) {
                Collider_AvoidLastMove(a, moveA, moveA, moveB, &direction, &local);
            } else if (!movedA && movedB) {
                Collider_AvoidLastMove(b, moveB, moveA, moveB, &direction, &local);
            }
        }
        return 1;
    }
    return 0;
}

STATIC u8 Collider_GetCollisionPointsAndDisplacement_SphereToSphere(PhysicalObject *a, Vec4 *pointA, Vec4 *normalA, Vec4 *moveA,
                                                                    PhysicalObject *b, Vec4 *pointB, Vec4 *normalB, Vec4 *moveB)
{
    Vec4 between;
    Vec4 centerA;
    Vec4 centerB;
    Vec4 back;
    Vec4 direction;
    f32 radiusA = OBJECT_COLLIDER(a)->radius;
    f32 radiusB = OBJECT_COLLIDER(b)->radius;

    Mat_Load(&a->body->matrix);
    Vec_TransformLoaded(&centerA, &OBJECT_COLLIDER(a)->box.middle);
    Mat_Load(&b->body->matrix);
    Vec_TransformLoaded(&centerB, &OBJECT_COLLIDER(b)->box.middle);
    Vec_SubTo(&between, &centerB, &centerA);
    if (Vec_Length(&between) < radiusA + radiusB) {
        Vec_Normalize(normalA, &between);
        Vec_Scale(pointA, normalA, radiusA);
        Vec_Negate3(normalB, normalA);
        Vec_Scale(pointB, normalB, radiusB);
        Vec_AddTo(&OBJECT_COLLIDER(a)->hitPoint, &centerA, pointA);
        OBJECT_COLLIDER(a)->hitPoint.w = 1.0f;
        Vec_AddTo(&OBJECT_COLLIDER(b)->hitPoint, &centerB, pointB);
        OBJECT_COLLIDER(b)->hitPoint.w = 1.0f;
        Vec_SubTo(moveA, &OBJECT_COLLIDER(b)->hitPoint, &OBJECT_COLLIDER(a)->hitPoint);
        if (a->body->flags & PHYSICS_FIXED && !(b->body->flags & PHYSICS_FIXED)) {
            Vec_Negate3(moveB, moveA);
            ClearQuad(moveA);
        } else if (b->body->flags & PHYSICS_FIXED && !(a->body->flags & PHYSICS_FIXED)) {
            ClearQuad(moveB);
        } else {
            u128 lastA = *(u128 *)&a->body->lastDisplacement;
            u128 lastB = *(u128 *)&b->body->lastDisplacement;
            s32 movedA = Quad_IsSet(lastA);
            s32 movedB = Quad_IsSet(lastB);

            moveA->x *= 0.5f;
            moveA->y *= 0.5f;
            moveA->z *= 0.5f;
            moveA->w = 0.0f;
            Vec_Negate3(moveB, moveA);
            if (movedA && !movedB) {
                Collider_AvoidLastMove(a, moveA, moveA, moveB, &direction, &back);
            } else if (!movedA && movedB) {
                Collider_AvoidLastMove(b, moveB, moveA, moveB, &direction, &back);
            } else {
                moveA->x /= 2.0f;
                moveA->y /= 2.0f;
                moveA->z /= 2.0f;
                moveA->w = 0.0f;
                Vec_Negate3(moveB, moveA);
            }
        }
        return 1;
    }
    return 0;
}

void Collider_AddCollisionPair(PhysicalObject *a, PhysicalObject *b)
{
#ifdef VERSION_RELEASE
    if (a == NULL || b == NULL) {
        return;
    }
    if (gsNumCollisionPairs > MAX_COLLISION_PAIRS - 1) {
        return;
    }
#else
    if (a == NULL || b == NULL || gsNumCollisionPairs >= MAX_COLLISION_PAIRS) {
        return;
    }
#endif
    gsCollisionPair[gsNumCollisionPairs].a = a;
    gsCollisionPair[gsNumCollisionPairs].b = b;
    gsNumCollisionPairs++;
}

STATIC void Collider_FineObjectToObjectCollision(PhysicalObject *a, PhysicalObject *b, f32 dt)
{
    Vec4 pointA;
    Vec4 pointB;
    Vec4 moveA;
    Vec4 moveB;
    u8 hit;
    u8 spheres = 0;

    switch (OBJECT_COLLIDER(a)->shape) {
    case COLLISION_BOX:
        switch (OBJECT_COLLIDER(b)->shape) {
        case COLLISION_BOX:
            hit = Collider_GetCollisionPointsAndDisplacement_BoxToBox(
                a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, &moveA, b, &pointB, &OBJECT_COLLIDER(b)->hitNormal, &moveB);
            break;
        case COLLISION_SPHERE:
            hit = Collider_GetCollisionPointsAndDisplacement_BoxToSphere(
                a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, &moveA, b, &pointB, &OBJECT_COLLIDER(b)->hitNormal, &moveB);
            break;
        case COLLISION_CYLINDER:
            hit = Collider_GetCollisionPointsAndDisplacement_BoxToBox(
                a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, &moveA, b, &pointB, &OBJECT_COLLIDER(b)->hitNormal, &moveB);
            break;
        default:
            hit = 0;
            break;
        }
        break;
    case COLLISION_SPHERE:
        switch (OBJECT_COLLIDER(b)->shape) {
        case COLLISION_BOX:
            hit = Collider_GetCollisionPointsAndDisplacement_BoxToSphere(
                b, &pointB, &OBJECT_COLLIDER(b)->hitNormal, &moveB, a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, &moveA);
            break;
        case COLLISION_SPHERE:
            hit = Collider_GetCollisionPointsAndDisplacement_SphereToSphere(
                a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, &moveA, b, &pointB, &OBJECT_COLLIDER(b)->hitNormal, &moveB);
            spheres = 1;
            break;
        case COLLISION_CYLINDER:
            hit = Collider_GetCollisionPointsAndDisplacement_BoxToSphere(
                b, &pointB, &OBJECT_COLLIDER(b)->hitNormal, &moveB, a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, &moveA);
            break;
        default:
            hit = 0;
            break;
        }
        break;
    case COLLISION_CYLINDER:
        switch (OBJECT_COLLIDER(b)->shape) {
        case COLLISION_BOX:
            hit = Collider_GetCollisionPointsAndDisplacement_BoxToBox(
                a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, &moveA, b, &pointB, &OBJECT_COLLIDER(b)->hitNormal, &moveB);
            break;
        case COLLISION_SPHERE:
            hit = Collider_GetCollisionPointsAndDisplacement_BoxToSphere(
                a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, &moveA, b, &pointB, &OBJECT_COLLIDER(b)->hitNormal, &moveB);
            break;
        case COLLISION_CYLINDER:
            hit = Collider_GetCollisionPointsAndDisplacement_BoxToBox(
                a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, &moveA, b, &pointB, &OBJECT_COLLIDER(b)->hitNormal, &moveB);
            break;
        default:
            hit = 0;
            break;
        }
        break;
    default:
        hit = 0;
        break;
    }
    if (hit == 1) {
        OBJECT_COLLIDER(a)->CONTACT_TIME = 0.0f;
        OBJECT_COLLIDER(b)->CONTACT_TIME = 0.0f;
        if (OBJECT_COLLIDER(a)->shape == COLLISION_CYLINDER && OBJECT_COLLIDER(b)->shape == COLLISION_CYLINDER) {
            if (a) {
                hit = 0;
            }
        }
        if (OBJECT_COLLIDER(a)->flags & COLLIDER_LEVEL) {
            moveA.y = 0.0f;
        }
        if (OBJECT_COLLIDER(b)->flags & COLLIDER_LEVEL) {
            moveB.y = 0.0f;
        }
#ifdef VERSION_RELEASE
        Physics_AddDisplacement(a->body, &moveA);
        Physics_AddDisplacement(b->body, &moveB);
#else
        Vec_AddTo(&a->body->displacement, &moveA, &a->body->displacement);
        Vec_AddTo(&b->body->displacement, &moveB, &b->body->displacement);
#endif
        if (spheres) {
            Collider_CollideSpheres(a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, b, &pointB,
                                    &OBJECT_COLLIDER(b)->hitNormal, dt);
        } else {
            Collider_CollideObjects(a, &pointA, &OBJECT_COLLIDER(a)->hitNormal, b, &pointB,
                                    &OBJECT_COLLIDER(b)->hitNormal, dt);
        }
        a->other = b;
        b->other = a;
    }
}

#ifdef VERSION_RELEASE
void Collider_ProcessAllCollisionPairs(f32 dt)
{
    CollisionPair *second;
    s32 left;
    s32 i;
    CollisionPair *pair;
    s32 j;

    left = MAX_SMALL_COLLISIONS;
    pair = gsCollisionPair;
    for (i = 0; i < gsNumCollisionPairs; i++) {
        if (pair->a->flags & OBJECT_VEHICLE || pair->b->flags & OBJECT_VEHICLE) {
            Collider_FineObjectToObjectCollision(pair->a, pair->b, dt);
            left--;
        }
        pair++;
    }
    second = gsCollisionPair;
    for (j = 0; j < gsNumCollisionPairs; j++) {
        if (!(second->a->flags & OBJECT_VEHICLE) && !(second->b->flags & OBJECT_VEHICLE)) {
            if (!(second->a->body->flags & PHYSICS_FIXED) || !(second->b->body->flags & PHYSICS_FIXED)) {
                Collider_FineObjectToObjectCollision(second->a, second->b, dt);
                if (--left <= 0) {
                    break;
                }
            }
        }
        second++;
    }
    gsNumCollisionPairs = 0;
}
#else
void Collider_ProcessAllCollisionPairs(f32 dt)
{
    s32 i;
    CollisionPair *pair = gsCollisionPair;

    for (i = 0; i < gsNumCollisionPairs; i++) {
        if (!(pair->a->body->flags & PHYSICS_FIXED) || !(pair->b->body->flags & PHYSICS_FIXED)) {
            Collider_FineObjectToObjectCollision(pair->a, pair->b, dt);
        }
        pair++;
    }
    gsNumCollisionPairs = 0;
}
#endif

void Collider_InitModule(void)
{
    gsNumCollisionPairs = 0;
}

void Collider_CloseModule(void)
{
}

GLOBAL(s32 gsNumCollisionPairs);
GLOBAL(CollisionPair gsCollisionPair[MAX_COLLISION_PAIRS]);
