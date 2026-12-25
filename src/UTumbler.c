/*
 * This file controls the loose objects that move when a car hits them, for example signs,
 * cones and grenades. It makes an actor and a physical body for an object, and it calculates
 * the motion of the object. When a car hits a stationary object, the file gives the object a
 * body and throws it away from the car. The file can also break a model into its parts and
 * make one actor for each part. When an object explodes, the file starts the sound and the
 * fragments.
 */

#include "types.h"

#include "ucirc.h"
#include "ukernel.h"
#include "umisc.h"
#include "uobject.h"
#include "uphyobj.h"
#include "uphysics.h"
#include "ufrag.h"
#include "upowerup.h"
#include "utumbler.h"
#include "uactcar.h"
#include "ucollide.h"
#include "uvehicle.h"
#include "vu0extra.h"
#include "vu0cross.h"
#include "umath.h"
#include "utrkinfo.h"

typedef struct {
    u8 unk_00[0x10];
    Tumbler *tumblers;
} TumblerPool;

#define GROUND_KIND_WATER 7
#define GROUND_KIND_18    18

#ifdef VERSION_RELEASE
#define NUM_BOUNCERS   13
#define TUMBLER_INIT_W 1.0f
#define VOLUMES        volume, 1.0f
#define NO_OWNER       , NULL
#define MAX_PIECES     32
#define TUMBLER_ALIGN  64
#define BOUNCER_DEBRIS 11
#else
#define NUM_BOUNCERS   11
#define TUMBLER_INIT_W 0.0f
#define VOLUMES        1.0f, volume
#define NO_OWNER
#define TUMBLER_ALIGN 16
#endif

extern s32 gSimuTick;
extern BouncerInfo gsBouncerBehavior[NUM_BOUNCERS];

void VM_vAddObjectToCurrentViewportObjectsList(void *object, s32 arg);
void Object_Init(Object *self, Object3D *model, s32 flags);
void UAudio_AddSampleSound(s32 sound, Vec4 *position, f32 a, f32 b);
void UAudio_CollisionSound(s32 sound, Vec4 *position, f32 speed);
void SFX_WaterSplash(PhysicalObject *object);
void Collider_AddCollisionPair(Tumbler *a, PhysicalObject *b);
void Collider_RegainWorldPosition(Tumbler *object, VehicleCollision *collision, Physics *body);
void Collider_ComputeTerrainInfo(VehicleCollision *collision, Vec4 *position);
VehicleCollision *SphericalCollider_Create(SphericalColliderInit *init);
VehicleCollision *CylinderCollider_Create(CylinderColliderInit *init);
VehicleCollision *VectorClusterCollider_Create(VectorClusterColliderInit *init);
s32 ActFixe_SimpleGroundExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
void PowerUp_AreaEffect(Vec4 *position, s32 kind, Tumbler *source);
STATIC void Tumbler_AddBouncerMotion(Tumbler *self);

#ifdef __MWERKS__
static inline void CopyMatrix3(void *d, const void *s)
{
    asm {
        .set noreorder
        lq $8, 0(s)
        lq $9, 0x10(s)
        sq $8, 0(d)
        lq $8, 0x20(s)
        sq $9, 0x10(d)
        sq $8, 0x20(d)
        .set reorder
    }
}
#else
static inline void CopyMatrix3(void *d, const void *s)
{
    CopyQuad(d, s);
    CopyQuad((Vec4 *)d + 1, (const Vec4 *)s + 1);
    CopyQuad((Vec4 *)d + 2, (const Vec4 *)s + 2);
}
#endif

static inline s32 Tumbler_CheckOrFree1(void *p, void *a)
{
    if (!p) {
        if (a) {
            Circular_MemFreeFunc(a);
        }
        return 0;
    }
    return 1;
}

static inline s32 Tumbler_CheckOrFree2(void *p, void *a, void *b)
{
    if (!p) {
        if (a) {
            Circular_MemFreeFunc(a);
        }
        if (b) {
            Circular_MemFreeFunc(b);
        }
        return 0;
    }
    return 1;
}

static inline s32 Tumbler_CheckOrFree3(void *p, void *a, void *b, void *c)
{
    if (!p) {
        if (a) {
            Circular_MemFreeFunc(a);
        }
        if (b) {
            Circular_MemFreeFunc(b);
        }
        if (c) {
            Circular_MemFreeFunc(c);
        }
        return 0;
    }
    return 1;
}

static inline s32 Tumbler_CheckOrFree4(void *p, void *a, void *b, void *c, void *d)
{
    if (!p) {
        if (a) {
            Circular_MemFreeFunc(a);
        }
        if (b) {
            Circular_MemFreeFunc(b);
        }
        if (c) {
            Circular_MemFreeFunc(c);
        }
        if (d) {
            Circular_MemFreeFunc(d);
        }
        return 0;
    }
    return 1;
}

static inline void Tumbler_AddTorque(Physics *body, Vec4 *torque)
{
    Vec_Add(&body->torque, torque, &body->torque);
}

u8 Tumbler_Simulate(Tumbler *self, f32 dt)
{
    Vec4 oldPosition;
    Vec4 v;
    f32 friction;
    f32 length;
    f32 turn;
    u8 finished;

    finished = 0;
    CopyQuad(&oldPosition, &self->body->matrix.row[3]);
#ifdef VERSION_RELEASE
    CopyQuadTo(&self->body->matrix.row[3], &self->collision->position);
#endif
    Physics_UpdatePositionAndOrientationAndDisplace(self->body, dt);
    if (self->collision->update) {
        self->collision->update(self->collision, &self->body->matrix);
    }
    if (self->collision->terrain) {
        self->collision->terrain(self->collision, &self->body->matrix.row[3]);
    }
    if (self->collision->flags & COLLISION_NO_GROUND) {
        Collider_RegainWorldPosition(self, self->collision, self->body);
    }
    self->flags &= ~OBJECT_ON_GROUND;
    self->collision->collide(self, self->collision, self->body, dt);
    if (self->collision->groundHit) {
        self->flags |= OBJECT_ON_GROUND;
#ifndef VERSION_RELEASE
        self->flags &= ~OBJECT_SPINS_CARS;
#endif
        if (self->actor && self->actor->type != ACTOR_PICKUP && !(self->actor->flags & ACTOR_FLAG_INDESTRUCTIBLE) &&
            self->body->speed > 0.625f) {
            self->actor->life--;
        }
        friction = 0.15f * self->body->weight;
        if (self->collision->shape == COLLISION_SPHERE || self->collision->shape == COLLISION_CYLINDER) {
            Vec_Project(&v, &self->body->velocity, &self->collision->groundNormal);
            Vec_Sub(&v, &v, &self->body->velocity);
            length = Vec_Length(&v);
            if (length > 0.000001f) {
                Vec_Scale(&v, &v, 1.0f / length);
            }
#ifdef VERSION_RELEASE
            if (length < 0.15625f) {
                friction = friction * length / 0.15625f;
            }
            Vec_Scale(&v, &v, -friction);
            Physics_AddForce(self->body, &v);
#else
            if (length > 0.15625f) {
                Vec_Scale(&v, &v, -friction);
                Physics_AddForce(self->body, &v);
            }
#endif
        }
        turn = Vec_Dot(&self->body->spin, &self->collision->groundNormal);
#ifdef VERSION_RELEASE
        friction = self->body->inertia.y;
        if (turn > PI / 16.0f) {
            friction = -friction;
        } else if (turn > -PI / 16.0f) {
            if (turn > 0.0f) {
                friction = -friction * turn / (PI / 16.0f);
            } else {
                /*
                 * BUG (release only): The sign is wrong for a small negative spin. The torque must be positive here,
                 * but the result is negative. Thus the ground makes the slow spin of an object faster, up to PI / 16
                 * radians per second.
                 */
                friction = friction * turn / (PI / 16.0f);
            }
        }
        Vec_Scale(&v, &self->collision->groundNormal, friction);
        Tumbler_AddTorque(self->body, &v);
#else
        if (turn > PI / 16.0f) {
            friction = self->body->inertia.y;
            Vec_Scale(&v, &self->collision->groundNormal, -friction);
            Tumbler_AddTorque(self->body, &v);
        } else if (turn < -PI / 16.0f) {
            friction = self->body->inertia.y;
            Vec_Scale(&v, &self->collision->groundNormal, friction);
            Tumbler_AddTorque(self->body, &v);
        }
#endif
    }
    if (self->collision->fenceHit) {
        if (self->actor && self->actor->type != ACTOR_PICKUP && !(self->actor->flags & ACTOR_FLAG_INDESTRUCTIBLE) &&
            self->body->speed > 0.625f) {
            self->actor->life--;
        }
    }
    if (self->collision->flags & COLLISION_OBJECT && self->tumblerFlags & TUMBLER_BREAKS && self->actor &&
        self->actor->type == ACTOR_SIMPLE_GROUND && self->other && self->other->flags & OBJECT_VEHICLE &&
        (!self->owner || ((Vehicle *)self->other)->car->number != self->owner->number)) {
        goto kill;
    }
    self->body->simulate(self->body, dt);
#ifdef VERSION_RELEASE
    if (self->flags & OBJECT_SPINS_CARS) {
        if (gSimuTick - self->time > 4800 || self->body->speed < 1.0f) {
            self->flags &= ~OBJECT_SPINS_CARS;
        }
    }
#endif
    if (self->body->forceLength > 3.0f * self->body->weight && self->actor->type == ACTOR_SIMPLE_GROUND &&
        self->soundTimer == 0.0f && self->actor->hitSound > 0) {
        f32 volume = 1.0f;

        UAudio_AddSampleSound((u16)self->actor->hitSound, &self->body->matrix.row[3], volume, 1.0f);
#ifdef VERSION_RELEASE
        UAudio_CollisionSound(14, &self->body->matrix.row[3], self->collision->speed);
#endif
        self->soundTimer = 0.5f;
    }
    if (self->soundTimer > 0.0f) {
        self->soundTimer -= dt;
        if (self->soundTimer < 0.0f) {
            self->soundTimer = 0.0f;
        }
    }
    Collider_ComputeTerrainInfo(self->collision, &self->body->matrix.row[3]);
    if (self->collision->flags & COLLISION_NO_GROUND) {
        Collider_RegainWorldPosition(self, self->collision, self->body);
    }
    self->assembly->update(self, dt, self->assembly);
    ClearQuad(&self->body->force);
    CopyQuadTo(&self->body->torque, &self->body->lastTorque);
    ClearQuad(&self->body->torque);
    ClearQuad(&self->body->displacement);
    if (self->body->flags & PHYSICS_LOCAL_TORQUE) {
        ClearQuad(&self->body->localTorque);
        self->body->flags &= ~PHYSICS_LOCAL_TORQUE;
    }
    PhysicalObject_Simulate((PhysicalObject *)self, dt);
    if (self->lifetime > 0.0f) {
        self->lifetime -= dt;
        if (self->lifetime <= 0.0f) {
            self->lifetime = 0.0f;
            ClearQuad(&self->body->spin);
            ClearQuad(&self->body->velocity);
            ClearQuad(&self->body->localVelocity);
            if (self->actor) {
                self->actor->life = -1;
                self->actor->flags &= ~ACTOR_FLAGS_UNBREAKABLE;
            }
            finished = 1;
        }
    }
#ifdef VERSION_RELEASE
    if (self->collision->groundHit && (!self->actor || !(self->actor->flags & ACTOR_FLAG_INDESTRUCTIBLE))) {
#else
    if (self->collision->groundHit) {
#endif
        if (self->collision->groundKind == GROUND_KIND_WATER) {
            SFX_WaterSplash((PhysicalObject *)self);
            goto finish;
        }
        if (self->collision->groundKind == GROUND_KIND_18) {
            goto finish;
        }
    }
    if (self->collision->groundHit) {
        if (self->hitTimer < 0.000833f) {
            if (self->tumblerFlags & TUMBLER_BREAKS && self->actor) {
kill:
                self->actor->flags &= ~ACTOR_FLAGS_UNBREAKABLE;
                self->actor->life = -1;
            }
            self->hitTimer = 0.125f;
        }
    } else if (self->hitTimer != 0.0f) {
        self->hitTimer -= dt;
        if (self->hitTimer < 0.0f) {
            self->hitTimer = 0.0f;
        }
    }
    if (self->flags & OBJECT_SETTLED && self->body->forceLength < 456.02859f) {
        self->body->matrix.row[3].x = oldPosition.x;
        self->body->matrix.row[3].z = oldPosition.z;
    }
    if ((self->actor && !self->actor->terrain) || self->collision->flags & COLLISION_NO_GROUND) {
finish:
        finished = 1;
        if (self->actor) {
            self->actor->life = -1;
            self->actor->flags &= ~ACTOR_FLAGS_UNBREAKABLE;
            self->actor->id = -1;
        }
    }
    if (finished) {
        self->flags |= 0x80000000;
    }
    return finished;
}

STATIC void TumblerAssembly_Destroy(TumblerAssembly *tumbler)
{
    if (tumbler->flags & 1) {
        Circular_MemFreeFunc(tumbler->object);
    }
}

void TumblerAssembly_Render(TumblerAssembly *tumbler)
{
    VM_vAddObjectToCurrentViewportObjectsList(tumbler->object, -1);
}

STATIC void TumblerAssembly_Update(Tumbler *tumbler, f32 dt, TumblerAssembly *unused)
{
    TumblerAssembly *assembly = tumbler->assembly;

    Mat_Copy(&assembly->object->matrix, &tumbler->body->matrix);
    Mat_Load(&assembly->object->matrix);
    Vec_TransformLoaded(&assembly->object->center, &assembly->object->model->sphere);
    CopyQuadTo(&tumbler->collision->groundNormal, &assembly->object->groundNormal);
    assembly->object->ground = tumbler->collision->ground;
}

Tumbler *Tumbler_Create(TumblerInit *init)
{
    SphericalColliderInit sphere;
    VectorClusterColliderInit cluster;
    CylinderColliderInit cylinder;
    BoxPhysicsInit boxPhysics;
    CylinderPhysicsInit cylinderPhysics;
    SphericalPhysicsInit spherePhysics;
    Vec4 offset;
    ColliderInit *collider;
    Tumbler *self;
    Object *ownObject;
    Object *object;
    TumblerAssembly *assembly;
    Object3D *model;
    Vec4 *middle;
    Vec4 *half;
    f32 sizeX;
    f32 sizeY;
    f32 sizeZ;

    switch (init->shape) {
    case TUMBLER_BOX:
        collider = (ColliderInit *)&cluster;
        break;
    case TUMBLER_CYLINDER:
        collider = (ColliderInit *)&cylinder;
        break;
    case TUMBLER_SPHERE:
        collider = (ColliderInit *)&sphere;
        break;
    default:
        return NULL;
    }
    self = Circular_MemAllocFunc(sizeof(Tumbler), 2, TUMBLER_ALIGN);
    if (!self) {
        return NULL;
    }
    self->soundTimer = 0.0f;
    self->lifetime = init->lifetime;
    self->hitTimer = 0.0f;
    self->tumblerFlags = init->tumblerFlags;
    self->actor = NULL;
    self->owner = NULL;
    assembly = Circular_MemAllocFunc(sizeof(TumblerAssembly), 2, TUMBLER_ALIGN);
    if (!Tumbler_CheckOrFree1(assembly, self)) {
        return NULL;
    }
    assembly->flags = 0;
    object = init->object;
    if (!object) {
        ownObject = object = Circular_MemAllocFunc(sizeof(Object), 2, TUMBLER_ALIGN);
        if (!Tumbler_CheckOrFree2(object, self, assembly)) {
            return NULL;
        }
        assembly->flags |= 1;
        Object_Init(object, init->model, init->objectFlags);
    } else {
        ownObject = NULL;
    }
    assembly->object = object;
    assembly->update = TumblerAssembly_Update;
    assembly->render = TumblerAssembly_Render;
    assembly->destroy = TumblerAssembly_Destroy;
    self->assembly = assembly;
    collider->poly = init->poly;
    collider->flags = 7;
    model = self->assembly->object->model;
    if (model->flags & MODEL_BOXES) {
        middle = Object3D_HotSpot(model, model->boxIndex);
        half = middle + 1;
    } else {
        middle = (Vec4 *)&model->boxMin;
        half = (Vec4 *)&model->boxMax;
    }
#ifdef VERSION_RELEASE
    collider->box.half[0] = half->x;
    collider->box.half[1] = half->y;
    collider->box.half[2] = half->z;
    CopyQuad(&collider->box.middle, middle);
    if (collider->box.half[0] < 0.00625f) {
        collider->box.half[0] = 0.00625f;
    }
    if (collider->box.half[1] < 0.00625f) {
        collider->box.half[1] = 0.00625f;
    }
    if (collider->box.half[2] < 0.00625f) {
        collider->box.half[2] = 0.00625f;
    }
    collider->box.minX = middle->x - collider->box.half[0];
    collider->box.maxX = middle->x + collider->box.half[0];
    collider->box.minY = middle->y - collider->box.half[1];
    collider->box.maxY = middle->y + collider->box.half[1];
    collider->box.minZ = middle->z - collider->box.half[2];
    collider->box.maxZ = middle->z + collider->box.half[2];
#else
    collider->box.minX = middle->x - half->x;
    collider->box.maxX = middle->x + half->x;
    collider->box.minY = middle->y - half->y;
    collider->box.maxY = middle->y + half->y;
    collider->box.minZ = middle->z - half->z;
    collider->box.maxZ = middle->z + half->z;
    CopyQuad(&collider->box.middle, middle);
    collider->box.half[0] = half->x;
    collider->box.half[1] = half->y;
    collider->box.half[2] = half->z;
#endif
    collider->objectBounce = 2.0f * init->bounce;
    collider->objectFriction = init->friction;
    collider->fenceBounce = collider->objectBounce;
    collider->fenceLimit = 75.0f;
    collider->fenceFriction = collider->objectFriction / 4.0f;
    collider->fenceTorque = 0.25f;
    collider->groundBounce = collider->objectBounce;
    collider->groundLimit = 75.0f;
    collider->groundFriction = collider->objectFriction;
    collider->groundTorque = 0.25f;
    switch (init->shape) {
    case TUMBLER_BOX:
        cluster.corners[0].x = collider->box.maxX;
        cluster.corners[0].y = collider->box.maxY;
        cluster.corners[0].z = collider->box.maxZ;
        cluster.corners[0].w = 1.0f;
        cluster.corners[1].x = collider->box.minX;
        cluster.corners[1].y = collider->box.maxY;
        cluster.corners[1].z = collider->box.maxZ;
        cluster.corners[1].w = 1.0f;
        cluster.corners[2].x = collider->box.minX;
        cluster.corners[2].y = collider->box.minY;
        cluster.corners[2].z = collider->box.maxZ;
        cluster.corners[2].w = 1.0f;
        cluster.corners[3].x = collider->box.maxX;
        cluster.corners[3].y = collider->box.minY;
        cluster.corners[3].z = collider->box.maxZ;
        cluster.corners[3].w = 1.0f;
        cluster.corners[4].x = collider->box.minX;
        cluster.corners[4].y = collider->box.minY;
        cluster.corners[4].z = collider->box.minZ;
        cluster.corners[4].w = 1.0f;
        cluster.corners[5].x = collider->box.maxX;
        cluster.corners[5].y = collider->box.minY;
        cluster.corners[5].z = collider->box.minZ;
        cluster.corners[5].w = 1.0f;
        cluster.corners[6].x = collider->box.maxX;
        cluster.corners[6].y = collider->box.maxY;
        cluster.corners[6].z = collider->box.minZ;
        cluster.corners[6].w = 1.0f;
        cluster.corners[7].x = collider->box.minX;
        cluster.corners[7].y = collider->box.maxY;
        cluster.corners[7].z = collider->box.minZ;
        cluster.corners[7].w = 1.0f;
        self->collision = VectorClusterCollider_Create(&cluster);
        break;
    case TUMBLER_CYLINDER:
        cylinder.radius = collider->box.maxX;
        cylinder.bottom = collider->box.minY;
        cylinder.top = collider->box.maxY;
        self->collision = CylinderCollider_Create(&cylinder);
        break;
    case TUMBLER_SPHERE:
        sizeX = AbsFloat(collider->box.maxX - collider->box.minX) / 2.0f;
        sizeY = AbsFloat(collider->box.maxY - collider->box.minY) / 2.0f;
        sizeZ = AbsFloat(collider->box.maxZ - collider->box.minZ) / 2.0f;
        sphere.radius = sizeX > sizeY ? sizeY : sizeX;
        sphere.radius = sphere.radius > sizeZ ? sizeZ : sphere.radius;
        self->collision = SphericalCollider_Create(&sphere);
        break;
    }
    if (!Tumbler_CheckOrFree3(self->collision, self, assembly, ownObject)) {
        return NULL;
    }
    switch (init->shape) {
    case TUMBLER_BOX:
        boxPhysics.base.flags = 0;
        boxPhysics.base.dampening = 0.0f;
        boxPhysics.base.mass = init->mass;
        boxPhysics.base.maxSpeed = MPH(310.0f);
        boxPhysics.base.gravity = init->gravity;
        CopyQuad(&boxPhysics.base.centerOffset, &collider->box.middle);
        boxPhysics.box = (PhysicsBox *)&collider->box.middle;
        boxPhysics.base.hitMassScale = 1.0f;
        self->body = BoxPhysics_Create(&boxPhysics);
        break;
    case TUMBLER_CYLINDER:
        cylinderPhysics.base.flags = 0;
        cylinderPhysics.base.dampening = 0.0f;
        cylinderPhysics.base.mass = init->mass;
        cylinderPhysics.base.maxSpeed = MPH(310.0f);
        cylinderPhysics.base.gravity = init->gravity;
        CopyQuad(&cylinderPhysics.base.centerOffset, &collider->box.middle);
        cylinderPhysics.radius = cylinder.radius;
        cylinderPhysics.bottom = cylinder.bottom;
        cylinderPhysics.top = cylinder.top;
        cylinderPhysics.base.hitMassScale = 1.0f;
        self->body = CylinderPhysics_Create(&cylinderPhysics);
        break;
    case TUMBLER_SPHERE:
        spherePhysics.base.flags = 0;
        spherePhysics.base.dampening = 0.0f;
        spherePhysics.base.mass = init->mass;
        spherePhysics.base.maxSpeed = MPH(310.0f);
        spherePhysics.base.gravity = init->gravity;
        CopyQuad(&spherePhysics.base.centerOffset, &collider->box.middle);
        spherePhysics.radius = sphere.radius;
        spherePhysics.base.hitMassScale = 1.0f;
        self->body = SphericalPhysics_Create(&spherePhysics);
        break;
    }
    if (!Tumbler_CheckOrFree4(self->body, self, assembly, ownObject, self->collision)) {
        return NULL;
    }
    if (init->object) {
        CopyMatrix3(&self->body->matrix, &init->object->matrix);
    }
    Collider_ComputeTerrainInfo(self->collision, &init->position);
    CopyQuad(&self->body->matrix.row[3], &init->position);
    self->destroy = PhysicalObject_Destroy;
    self->simulate = Tumbler_Simulate;
    self->next = NULL;
    self->assembly->update(self, 0.0f, self->assembly);
    Vec_AddTo(&offset, &self->body->centerOffset, &self->body->centerShift);
    offset.w = 1.0f;
    Mat_Load(&self->body->matrix);
    Vec_TransformLoaded(&self->body->center, &offset);
    PhysicalObject_Init((PhysicalObject *)self, 0);
    self->flags |= OBJECT_TIPPED | OBJECT_LOOSE;
    return self;
}

void TumblerPool_CollideWithObject(TumblerPool *pool, PhysicalObject *object)
{
    Vec4 distance;
    Tumbler *tumbler;

    tumbler = pool->tumblers;
    if (tumbler) {
        for (; tumbler; tumbler = tumbler->next) {
            Vec_SubTo(&distance, &tumbler->body->matrix.row[3], &object->body->matrix.row[3]);
            if (Vec_Length(&distance) < tumbler->collision->radius + object->collision->radius) {
                Collider_AddCollisionPair(tumbler, object);
            }
        }
    }
}

BouncerInfo *BouncerBehavior_GetInfoFromActor(GroundActor *actor)
{
    s32 kind = actor->bouncerKind;

    if (kind < 0 || kind >= NUM_BOUNCERS) {
        return NULL;
    }
    return &gsBouncerBehavior[kind];
}

BouncerInfo *BouncerBehavior_GetInfo(s32 kind)
{
    if (kind < 0 || kind >= NUM_BOUNCERS) {
        return NULL;
    }
    return &gsBouncerBehavior[kind];
}

GroundActor *Tumbler_CreateActor(Object *object, Object3D *model, Vec4 *position, Vec4 *velocity, s32 kind,
                                 TumblerInit *init, s32 fixed)
{
    ActorInit actorInit;
    GroundDef def;
    Vec4 offset;
    TumblerInit ownInit;
    TrkPoly *poly = NULL;
    GroundActor *actor;
    Tumbler *tumbler;
    BouncerInfo *info;
#ifdef VERSION_RELEASE
    s32 objectFlags;
#endif

    TrkInfo_GetTerrainInfoFunc(&poly, position, NULL, "UTumbler.c", 1261);
    if (!poly) {
        return NULL;
    }
    if (kind >= 0) {
        info = &gsBouncerBehavior[kind];
    } else if (!init && !fixed) {
        info = &gsBouncerBehavior[0];
    } else {
        info = NULL;
    }
    actorInit.cmd = ActFixe_SimpleGroundExeCmd;
    actorInit.resList = NULL;
    actorInit.res = NULL;
    actorInit.def = &def.base;
    def.base.type = ACTOR_SIMPLE_GROUND;
    def.base.id = 1000;
    def.base.group = 0;
    def.base.team = 0;
    def.base.unk_1E[0] = 0;
    def.base.unk_21 = 0;
    def.base.unk_1E[1] = 0;
    def.base.unk_20 = 0;
    def.base.flags = 0;
    def.base.flags |= 8;
    if (!info || info->flags & BOUNCER_LASTS) {
        def.base.flags |= 4;
    }
    def.base.life = info ? info->life : 1;
    def.base.damage = 0;
    def.base.travelSound = 0;
    def.base.position[0] = position->x;
    def.base.position[1] = position->y;
    def.base.position[2] = position->z;
    def.bouncerKind = kind;
    def.shape = -1;
    def.hitSound = 0;
    def.explodeSound = 0;
    def.unk_2E = 0;
    def.yaw = 0;
    def.groundFlags = 0;
    actor = (GroundActor *)Kernel_NewActorPtr(&actorInit);
    if (!actor) {
        return NULL;
    }
    actor->nextCollider = NULL;
#ifdef VERSION_RELEASE
    if (object && object->flags & 0x40) {
        objectFlags = 0x31;
    } else {
        objectFlags = 0;
    }
    Object_Init(ACTOR_OBJECT(actor), model, objectFlags);
    if (object) {
        Mat_Copy(&actor->axes[0], &object->matrix);
    }
#else
    Object_Init(ACTOR_OBJECT(actor), model, object->flags & 0x40 ? 0x31 : 0);
    Mat_Copy(&actor->axes[0], &object->matrix);
#endif
    if (fixed) {
        actor->vehicle = NULL;
        if (actor->model) {
            f32 ground = TrkInfo_GetTerrainInfoFunc(&actor->terrain, &actor->position, &actor->axes[1], "UTumbler.c", 1338);

            if (actor->terrain) {
                Vec_CrossTo(&actor->axes[2], &actor->axes[1], &actor->axes[0]);
                Vec_Normalize(&actor->axes[2], &actor->axes[2]);
                Vec_CrossTo(&actor->axes[0], &actor->axes[2], &actor->axes[1]);
                actor->position.y = ground;
                Vec_AddScaled3(&actor->position, &actor->axes[1], &actor->position, actor->model->boxMax.v[1]);
                offset.x = -actor->model->boxMin.v[0];
                offset.y = -actor->model->boxMin.v[1];
                offset.z = -actor->model->boxMin.v[2];
                offset.w = actor->model->boxMin.v[3];
                Mat_Load(&actor->axes[0]);
                Vec_TransformLoaded(&actor->position, &offset);
            }
        }
        actor->wakeTimer = info ? info->lifetime : 0.0f;
        if (info && info->flags & BOUNCER_EXPLODES) {
            actor->groundFlags |= GROUND_EXPLODES;
        }
    } else {
        if (!init) {
            ownInit.shape = info->shape;
            ownInit.unk_30.x = 1.0f;
            ownInit.unk_30.y = 1.0f;
            ownInit.unk_30.z = 1.0f;
            ownInit.unk_30.w = TUMBLER_INIT_W;
            ownInit.gravity = info->gravity;
            ownInit.bounce = info->bounce;
            ownInit.friction = info->friction;
            ownInit.lifetime = info->lifetime;
            ownInit.mass = POUNDS_TO_MASS(info->weight);
            ownInit.tumblerFlags = 0;
            init = &ownInit;
            if (info->flags & BOUNCER_BREAKS) {
                ownInit.tumblerFlags |= TUMBLER_BREAKS;
            }
            if (info->flags & BOUNCER_EXPLODES) {
                actor->groundFlags |= GROUND_EXPLODES;
            }
        } else {
            info = NULL;
        }
        actor->wakeTimer = 2.0f;
        init->object = ACTOR_OBJECT(actor);
        init->model = model;
        init->poly = &actor->terrain;
        CopyQuad(&init->position, position);
        tumbler = Tumbler_Create(init);
        if (!tumbler) {
            actor->flags &= ~ACTOR_FLAG_INDESTRUCTIBLE;
            actor->life = -1;
            actor->vehicle = NULL;
            actor->model = NULL;
            actor->id = -1;
            return NULL;
        }
        actor->vehicle = (ActorBody *)tumbler;
        if (velocity) {
            CopyQuad(&TUMBLER(actor)->body->velocity, velocity);
        }
        tumbler->actor = actor;
    }
    Mat_Load(&actor->axes[0]);
    Vec_TransformLoaded(&actor->center, &actor->model->sphere);
    return actor;
}

#ifdef VERSION_RELEASE
void Tumbler_CreateFragmentedActors(Object *object, Object3D *model, Vec4 *position __attribute__((aligned(16))),
                                    Vec4 *velocity, s32 kind, Actor *owner)
{
    TumblerInit init;
    GroundActor *pieces[MAX_PIECES];
#else
void Tumbler_CreateFragmentedActors(Object *object, Object3D *model, Vec4 *position __attribute__((aligned(16))),
                                    Vec4 *velocity, s32 kind)
{
    TumblerInit init;
#endif
    Vec4 speed;
    TrkPoly *poly = NULL;
    s32 piece;
    BouncerInfo *info;
#ifdef VERSION_RELEASE
    s32 numPieces = 0;
#endif
    GroundActor *actor;
    s32 i;
    Object3D_Slot *part;
    s32 count;
#ifdef VERSION_RELEASE
    f32 average;
    f32 smallest;
    f32 largest;
    f32 high;
    f32 low;
#endif

    TrkInfo_GetTerrainInfoFunc(&poly, position, NULL, "UTumbler.c", 1415);
    if (poly) {
        info = &gsBouncerBehavior[kind];
        piece = info->pieceKind;
        piece = piece >= 0 ? piece : kind;
        info = &gsBouncerBehavior[piece];
        init.shape = info->shape;
        init.unk_30.x = 1.0f;
        init.unk_30.y = 1.0f;
        init.unk_30.z = 1.0f;
        init.unk_30.w = 0.0f;
        init.gravity = info->gravity;
        init.bounce = info->bounce;
        init.friction = info->friction;
        init.lifetime = info->lifetime;
        init.mass = POUNDS_TO_MASS(info->weight);
        init.tumblerFlags = 0;
        init.objectFlags = 0;
        if (info->flags & BOUNCER_BREAKS) {
            init.tumblerFlags |= TUMBLER_BREAKS;
        }
        if (model->parts) {
            count = model->parts->count;
            for (i = 0; i < count; i++) {
                part = Circular_MemAllocFunc(sizeof(Object3D_Slot), 2, TUMBLER_ALIGN);
                if (part) {
                    Object3D_GetBreakableParts(model, i, part);
                    Vec_Normalize3(&speed, &part->object.boxMin);
                    Vec_Scale3(&speed, &speed, info->speedMin + info->speedRange * Misc_RandFloat());
                    speed.w = 0.0f;
                    Mat_Load(&object->matrix);
                    Vec_RotateLoaded(&speed, &speed);
#ifdef VERSION_RELEASE
                    if (part->object.boxMax.v[0] < 0.003125f || part->object.boxMax.v[1] < 0.003125f ||
                        part->object.boxMax.v[2] < 0.003125f) {
                        init.lifetime = 2.0f;
                    } else {
                        init.lifetime = info->lifetime;
                    }
#endif
                    speed.y += info->riseMin + info->riseRange * Misc_RandFloat();
                    if (velocity) {
                        Vec_Add(&speed, velocity, &speed);
                    }
                    actor = Tumbler_CreateActor(object, &part->object, position, &speed, piece, &init, 0);
                    if (actor) {
                        actor->groundFlags |= GROUND_PIECE;
                        if (info->flags & BOUNCER_EXPLODES) {
                            actor->groundFlags |= GROUND_EXPLODES;
                        }
                        TUMBLER(actor)->body->spin.x = info->spinMin + info->spinRange * Misc_RandFloat();
                        TUMBLER(actor)->body->spin.y = info->spinMin + info->spinRange * Misc_RandFloat();
                        TUMBLER(actor)->body->spin.z = info->spinMin + info->spinRange * Misc_RandFloat();
                        TUMBLER(actor)->body->spin.w = 0.0f;
#ifdef VERSION_RELEASE
                        if (kind == BOUNCER_DEBRIS) {
                            TUMBLER(actor)->flags |= OBJECT_SPINS_CARS;
                            TUMBLER(actor)->time = gSimuTick;
                            TUMBLER(actor)->owner = owner;
                            TUMBLER(actor)->body->maxSpeed = MPH(600.0f);
                        }
#else
                        if (kind == 3) {
                            actor->vehicle->flags |= OBJECT_SPINS_CARS;
                        }
#endif
                    } else {
                        Circular_MemFreeFunc(part);
                        return;
                    }
#ifdef VERSION_RELEASE
                    if (count > 5) {
                        if (numPieces <= MAX_PIECES - 1) {
                            pieces[numPieces++] = actor;
                        } else {
                            actor->flags |= ACTOR_FLAG_NOT_LISTED;
                        }
                    }
#endif
                } else {
#ifdef VERSION_RELEASE
                    return;
#else
                    break;
#endif
                }
            }
#ifdef VERSION_RELEASE
            if (count > 5) {
                smallest = 1.0f;
                largest = 0.0f;
                average = 0.0f;
                for (i = 0; i < numPieces; i++) {
                    f32 radius = pieces[i]->radius;

                    if (radius < smallest) {
                        smallest = radius;
                    }
                    if (radius > largest) {
                        largest = radius;
                    }
                    average += radius;
                }
                average *= 1.0f / numPieces;
                if (numPieces <= 10) {
                    low = smallest;
                    high = average;
                } else {
                    high = average + 0.5f * (largest - average);
                    low = smallest + 0.5f * (average - smallest);
                }
                for (i = 0; i < numPieces; i++) {
                    f32 radius = pieces[i]->radius;

                    if (radius < low) {
                        pieces[i]->flags |= ACTOR_FLAG_NOT_LISTED;
                    } else if (radius < high) {
                        pieces[i]->flags &= ~ACTOR_FLAG_COLLIDES;
                    }
                }
            }
        } else {
            Tumbler_CreateActor(object, model, position, velocity, piece, &init, 0);
        }
#else
            return;
        }
        Tumbler_CreateActor(object, model, position, velocity, piece, &init, 0);
#endif
    }
}

void Tumbler_WakeUp(GroundActor *actor)
{
    TumblerInit init;
    BouncerInfo *info;
    Tumbler *tumbler;

    info = BouncerBehavior_GetInfoFromActor(actor);
    if (!info) {
        return;
    }
    init.object = ACTOR_OBJECT(actor);
    init.model = actor->model;
    init.poly = &actor->terrain;
    CopyQuad(&init.position, &actor->position);
    if (actor->shape >= 0) {
        init.shape = actor->shape;
    } else {
        init.shape = info->shape;
    }
    init.unk_30.x = 1.0f;
    init.unk_30.y = 1.0f;
    init.unk_30.z = 1.0f;
#ifdef VERSION_RELEASE
    init.unk_30.w = 1.0f;
#else
    init.unk_30.w = 0.0f;
#endif
    init.gravity = info->gravity;
    init.bounce = info->bounce;
    init.friction = info->friction;
    init.lifetime = actor->wakeTimer;
    init.mass = POUNDS_TO_MASS(info->weight);
    init.tumblerFlags = 0;
    init.objectFlags = 0;
    if (info->flags & BOUNCER_BREAKS) {
        init.tumblerFlags |= TUMBLER_BREAKS;
    }
    tumbler = Tumbler_Create(&init);
    if (!tumbler) {
        return;
    }
    actor->vehicle = (ActorBody *)tumbler;
    tumbler->actor = actor;
    if (tumbler->actor->flags & ACTOR_FLAG_COLLIDES) {
        tumbler->tumblerFlags |= 0x80000000;
    } else {
        tumbler->actor->flags |= ACTOR_FLAG_COLLIDES;
    }
    if (info->flags & BOUNCER_FIXED) {
        tumbler->body->flags |= PHYSICS_FIXED;
    } else {
        Tumbler_AddBouncerMotion(tumbler);
    }
    if (actor->groundFlags & GROUND_LEVEL) {
        tumbler->collision->flags |= 0x20;
    }
    tumbler->actor->objectFlags |= 0x20;
}

static inline f32 Bouncer_Dot(const Vec4 *a, const Vec4 *b)
{
    f32 y;
    f32 x;

    y = a->y * b->y;
    x = a->x * b->x;
    x += y;
    return x + a->z * b->z;
}

STATIC void Tumbler_AddBouncerMotion(Tumbler *self)
{
    Vec4 spin;
    f32 scale;
    f32 speed;
    GroundActor *actor;
    BouncerInfo *info;
    Physics *body;

    actor = self->actor;
    if (!actor || actor->type != ACTOR_SIMPLE_GROUND) {
        return;
    }
    if (actor && !(self->body->flags & PHYSICS_FIXED) && actor->bouncerKind >= 0 && actor->touching &&
        (actor->touching->type == ACTOR_PLAYER_CAR || actor->touching->type == ACTOR_AI_CAR)) {
        body = actor->touching->vehicle->body;
        speed = body->speed;
        if (speed <= MPH(10.0f)) {
            return;
        }
        if (self->body->speed >= 0.3125f &&
            !Bouncer_Dot(&body->velocity, &self->body->velocity)) {
            return;
        }
        info = &gsBouncerBehavior[actor->bouncerKind];
        if (speed > MPH(50.0f)) {
            scale = 1.0f;
        } else {
            scale = (speed - MPH(10.0f)) / (MPH(50.0f) - MPH(10.0f));
        }
        scale *= info->scale;
        self->body->velocity.y += scale * (1.25f * info->riseMin + info->riseRange * Misc_RandFloat());
        Vec_AddScaled(&self->body->velocity, &((Physics *)actor->touching->vehicle->body)->velocity,
                      &self->body->velocity, 1.3f * scale);
        spin.x = info->spinMin + info->spinRange * Misc_RandFloat();
        spin.y = info->spinMin + info->spinRange * Misc_RandFloat();
        spin.z = info->spinMin + info->spinRange * Misc_RandFloat();
        spin.w = 0.0f;
        Vec_AddScaled(&self->body->spin, &spin, &self->body->spin, scale);
        self->flags |= OBJECT_TIPPED;
        UAudio_AddSampleSound((u16)actor->hitSound, &self->body->matrix.row[3], 1.0f, 1.0f);
    }
}

void Tumbler_Explode(GroundActor *actor)
{
    Vec4 partsVelocity;
    Vec4 fragmentsVelocity;
    FragInit frag;
    BouncerInfo *info;
    Physics *body;
    Tumbler *tumbler;
    Actor *owner;
    Vec4 *velocity;
    f32 scale;
    f32 speed;
    f32 a;
    f32 b;

    velocity = NULL;
    if (actor->explodeSound > 0) {
        f32 volume = 1.0f;

        UAudio_AddSampleSound((u16)actor->explodeSound, &actor->position, VOLUMES);
#ifdef VERSION_RELEASE
    } else if (actor->bouncerKind >= 0 && !(actor->groundFlags & GROUND_PIECE)) {
#else
    } else if (actor->bouncerKind >= 0) {
#endif
        info = BouncerBehavior_GetInfoFromActor(actor);
        if (info->sound > 0) {
            f32 volume = 1.0f;

            UAudio_AddSampleSound((u16)info->sound, &actor->position, VOLUMES);
        }
    }
    if (actor->touching && actor->touching->vehicle) {
        body = actor->touching->vehicle->body;
        speed = body->speed;
        velocity = &body->velocity;
moving:
#ifdef VERSION_RELEASE
        if (speed < MPH(10.0f)) {
            scale = 0.25f;
        } else
#else
        /*
         * FIXED BUG (prototype only): The next test has no "else", so it replaces this value. Below 10 mph the scale
         * becomes negative, and the fragments get part of the speed in the opposite direction. The release adds the
         * "else" and uses a scale of 0.25.
         */
        if (speed < MPH(10.0f)) {
            scale = 0.0f;
        }
#endif
            if (speed > MPH(50.0f)) {
            scale = 1.0f;
        } else {
            scale = (speed - MPH(10.0f)) / (MPH(50.0f) - MPH(10.0f));
        }
    } else if (actor->vehicle) {
        body = actor->vehicle->body;
        speed = body->speed;
        velocity = &body->velocity;
        goto moving;
    } else {
        scale = 1.0f;
    }
    if (actor->model && actor->model->parts) {
        if (velocity) {
            CopyQuad(&partsVelocity, velocity);
        } else {
            ClearQuad(&partsVelocity);
        }
        Tumbler_CreateFragmentedActors(ACTOR_OBJECT(actor), actor->model, &actor->position, &partsVelocity,
                                       actor->bouncerKind NO_OWNER);
    }
    if (actor->fragments) {
        if (velocity) {
            CopyQuad(&fragmentsVelocity, velocity);
        } else {
            ClearQuad(&fragmentsVelocity);
        }
        Tumbler_CreateFragmentedActors(ACTOR_OBJECT(actor), actor->fragments, &actor->position, &fragmentsVelocity,
                                       actor->bouncerKind NO_OWNER);
    }
    if (actor->model && actor->model->fragments) {
        if (actor->bouncerKind < 0) {
            frag.speedMin = 0.625f;
            frag.speedRange = 0.625f;
            frag.riseMin = 0.0f;
            frag.riseRange = 0.0f;
            frag.spinMin = -PI;
            frag.spinRange = 2.0f * PI;
            frag.drag = 0.0f;
            frag.gravity = -GRAVITY / 2.0f;
            frag.flags = 1;
        } else {
            info = BouncerBehavior_GetInfoFromActor(actor);
            scale *= info->scale;
            frag.speedMin = info->speedMin * scale;
            frag.speedRange = info->speedRange * scale;
            frag.riseMin = info->riseMin * scale;
            frag.riseRange = info->riseRange * scale;
            frag.spinMin = info->spinMin * scale;
            frag.spinRange = info->spinRange * scale;
            frag.drag = info->fragmentDrag;
            frag.gravity = -info->gravity;
            frag.flags = 0;
            if (info->flags & BOUNCER_FRAGMENTS_4) {
                frag.flags |= 4;
            } else if (info->flags & BOUNCER_FRAGMENTS_2) {
                frag.flags |= 2;
            } else {
                frag.flags |= 1;
            }
        }
        if (velocity) {
            CopyQuad(&frag.velocity, velocity);
            Vec_Scale(&frag.velocity, &frag.velocity, scale);
        } else {
            ClearQuad(&frag.velocity);
        }
        frag.object = ACTOR_OBJECT(actor);
        Frag_Add(&frag);
    }
    if (actor->groundFlags & GROUND_EXPLODES) {
        tumbler = TUMBLER(actor);
        if (tumbler) {
            if (tumbler->tumblerFlags & TUMBLER_BOMB) {
                PowerUp_AreaEffect(&actor->position, POWERUP_GRENADE, tumbler);
                return;
            } else if (tumbler->tumblerFlags & TUMBLER_SPIN) {
                PowerUp_AreaEffect(&actor->position, POWERUP_SPIN, tumbler);
                return;
            } else if (tumbler->tumblerFlags & TUMBLER_ICE) {
                PowerUp_AreaEffect(&actor->position, POWERUP_ICE, tumbler);
                return;
            }
        }
        if (actor->vehicle) {
            owner = TUMBLER(actor)->owner;
            if (owner) {
                a = 4.0f;
                b = 7.5f;
                goto explode;
            }
        } else {
            owner = NULL;
        }
        a = 4.0f;
        b = 7.5f;
        if (actor->groundFlags & GROUND_EXPLODES_MEDIUM) {
            a *= 0.5f;
            b *= 0.5f;
        } else if (actor->groundFlags & GROUND_EXPLODES_SMALL) {
            a *= 0.25f;
            b *= 0.25f;
        }
explode:
        Powerup_Explosion(&actor->position, owner, a, b);
    }
}

GLOBAL(BouncerInfo gsBouncerBehavior[NUM_BOUNCERS]);
