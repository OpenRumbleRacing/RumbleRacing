/*
 * This file finds the collisions between actors. It keeps a table of actor lists, one for each
 * part of the track. It compares only the actors in the same list or in adjacent lists. First
 * it compares the bounding spheres, then the bounding boxes. When two actors touch, it sends a
 * collision command to each of them.
 */

#include "types.h"

#include "ucirc.h"
#include "ukernel.h"
#include "uobject.h"
#include "uobject3d.h"
#include "vu0extra.h"

extern u32    gCollisionListSize;
extern void **gCollisionList;

void **HashCol_CleanCollisionList(void);

typedef s32 (*CollisionCmdFunc)(s32 cmd, Actor *actor, void *other, s32 second);

typedef struct {
    Object3D model;
    Vec4     boxes[1];
} BoxedModel;

#define Model_ExtraBox(self) (&((BoxedModel *)(self))->boxes[(self)->boxIndex])

STATIC void HashCol_Process1CollisionList(Actor *list);
STATIC void HashCol_Process2CollisionList(Actor *actor, Actor *list);
STATIC void HashCol_Test2Objects(Actor *a, Actor *b, u32 flags);
STATIC s32  HashCol_TestFineCollision(Object *a, Object *b);
STATIC s32  HashCol_IsBoxCollideWithBBox(Mat44 *matrix, Object3D *model, Object3D *other);
STATIC s32  HashCol_IsSphereCollideWithBBox(Object3D *model, Vec4 *point, f32 radius);

void HashCol_InitModule(void)
{
    gCollisionList = NULL;
}

void HashCol_CloseModule(void)
{
    if (gCollisionList) {
        Circular_MemFreeFunc(gCollisionList);
        gCollisionList = NULL;
    }
}

void HashCol_CreateCollisionList(u32 count)
{
    gCollisionListSize = count / 4 + 1;
    gCollisionList = Circular_MemAllocFunc(gCollisionListSize * sizeof(void *), 2, 16);
    HashCol_CleanCollisionList();
}

void **HashCol_CleanCollisionList(void)
{
    void **p = gCollisionList;
    u32 n;

    for (n = gCollisionListSize; n != 0; n--) {
        *p++ = NULL;
    }
    return gCollisionList;
}

void HashCol_TestAllCollisions(void)
{
    Actor *current;
    Actor *next;
    Actor **list;
    s32 n;

    list = (Actor **)gCollisionList;
    current = *list;
    for (n = gCollisionListSize - 1; n > 0; n--) {
        next = list[1];
        if (current) {
            HashCol_Process1CollisionList(current);
            if (next) {
                HashCol_Process2CollisionList(current, next);
            }
        }
        list++;
        current = next;
    }
    if (current) {
        next = gCollisionList[0];
        HashCol_Process1CollisionList(current);
        if (next) {
            HashCol_Process2CollisionList(current, next);
        }
    }
}

STATIC void HashCol_Process1CollisionList(Actor *list)
{
    Actor *other;
    u32 flags;
    u32 both;
    u32 ask;
    Actor *actor;
    Actor *next = list;

    do {
        actor = next;
        next = next->nextCollider;
        flags = actor->flags;
        other = next;
        if (other) {
            ask = flags & ACTOR_FLAG_ASK_COLLIDE;
            do {
                both = flags | other->flags;
                if (both & ACTOR_FLAG_COLLIDES
                    && (!ask || actor->cmd(ACTOR_CMD_COLLIDES, actor, other, NULL))
                    && (!(other->flags & ACTOR_FLAG_ASK_COLLIDE)
                        || other->cmd(ACTOR_CMD_COLLIDES, other, actor, NULL))) {
                    HashCol_Test2Objects(actor, other, both);
                }
                other = other->nextCollider;
            } while (other);
        }
        actor = next;
    } while (next);
}

STATIC void HashCol_Process2CollisionList(Actor *first, Actor *list)
{
    Actor *other;
    u32 flags;
    u32 both;
    u32 ask;
    Actor *actor = first;

    do {
        flags = actor->flags;
        other = list;
        ask = flags & ACTOR_FLAG_ASK_COLLIDE;
        do {
            both = flags | other->flags;
            if (both & ACTOR_FLAG_COLLIDES
                && (!ask || actor->cmd(ACTOR_CMD_COLLIDES, actor, other, NULL))
                && (!(other->flags & ACTOR_FLAG_ASK_COLLIDE)
                    || other->cmd(ACTOR_CMD_COLLIDES, other, actor, NULL))) {
                HashCol_Test2Objects(actor, other, both);
            }
            other = other->nextCollider;
        } while (other);
        actor = actor->nextCollider;
    } while (actor);
}

STATIC void HashCol_Test2Objects(Actor *a, Actor *b, u32 flags)
{
    Object *objectA = ACTOR_OBJECT(a);
    Object *objectB = ACTOR_OBJECT(b);
    f32 reach;
    f32 distance;
    f32 dy;
    f32 dx, dz;
    f32 square;

    dz = a->center.z - b->center.z;
    dx = a->center.x - b->center.x;
    square = dx * dx + dz * dz;
    distance = square;
    distance = sqrtf(distance);
    reach = a->radius + b->radius;
    if (distance < reach) {
        dy = objectA->center.y - objectB->center.y;
        dx = square + dy * dy;
        dx = sqrtf(dx);
        if (dx < reach) {
            if (HashCol_TestFineCollision(objectA, objectB)) {
                if (!(b->flags & ACTOR_FLAG_NOT_TOLD)) {
                    ((CollisionCmdFunc)a->cmd)(ACTOR_CMD_COLLISION, a, b, 0);
                }
                if (!(a->flags & ACTOR_FLAG_NOT_TOLD)) {
                    ((CollisionCmdFunc)b->cmd)(ACTOR_CMD_COLLISION, b, a, 1);
                }
            }
        }
    }
}

STATIC s32 HashCol_TestFineCollision(Object *a, Object *b)
{
    Mat44 inverse;
    Mat44 matrix;
    Mat44 back;
    Vec4 center;
    Object3D *modelA;
    Object3D *modelB;
    u8 models = 0;

    modelA = a->model;
    if (modelA) {
        models |= 1;
    }
    modelB = b->model;
    if (modelB) {
        models |= 2;
    }
    switch (models) {
    case 0:
        return 0x10001;
    case 1:
        Mat_InvertAndLoad(&inverse, &a->matrix);
        Mat_Load(&inverse);
        Vec_TransformLoaded(&center, &b->center);
        if (HashCol_IsSphereCollideWithBBox(modelA, &center, b->radius)) {
            return 0x40000001;
        }
        return 0;
    case 2:
        Mat_InvertAndLoad(&inverse, &b->matrix);
        Mat_Load(&inverse);
        Vec_TransformLoaded(&center, &a->center);
        if (HashCol_IsSphereCollideWithBBox(modelB, &center, a->radius)) {
            return 0x18000;
        }
        return 0;
    case 3:
        Mat_InvertAndLoad(&inverse, &b->matrix);
        Mat_Load(&a->matrix);
        Mat_MulLoaded(&matrix, &inverse);
        if (!HashCol_IsBoxCollideWithBBox(&matrix, modelA, modelB)) {
            return 0;
        }
        Mat_InvertAndLoad(&back, &matrix);
        if (!HashCol_IsBoxCollideWithBBox(&back, modelB, modelA)) {
            return 0;
        }
        return 1;
    }
    return 0;
}

STATIC s32 HashCol_IsBoxCollideWithBBox(Mat44 *matrix, Object3D *model, Object3D *other)
{
    Vec4 axes[4];
    Mat44 world;
    Vec4 *center;
    Vec4 *half;
    Vec4 *otherCenter;
    Vec4 *otherHalf;
    f32 middle;
    f32 low;
    f32 high;

    if (model->flags & MODEL_BOXES) {
        center = Model_ExtraBox(model);
        half = center + 1;
    } else {
        center = (Vec4 *)&model->boxMin;
        half = (Vec4 *)&model->boxMax;
    }
    if (other->flags & MODEL_BOXES) {
        otherCenter = Model_ExtraBox(other);
        otherHalf = otherCenter + 1;
    } else {
        otherCenter = (Vec4 *)&other->boxMin;
        otherHalf = (Vec4 *)&other->boxMax;
    }
    axes[0].x = half->x;
    axes[0].y = 0.0f;
    axes[0].z = 0.0f;
    axes[1].x = 0.0f;
    axes[1].y = half->y;
    axes[1].z = 0.0f;
    axes[2].x = 0.0f;
    axes[2].y = 0.0f;
    axes[2].z = half->z;
    Mat_Load(matrix);
    Vec_RotateLoadedArray(3, &world, axes);
    Vec_TransformLoaded(&world.row[3], center);

    high = AbsFloat(world.row[2].x) + (AbsFloat(world.row[0].x) + AbsFloat(world.row[1].x));
    middle = world.row[3].x;
    low = middle - high;
    high += middle;
    if (high <= otherCenter->x - otherHalf->x || !(low < otherCenter->x + otherHalf->x)) {
        return 0;
    }
    high = AbsFloat(world.row[2].y) + (AbsFloat(world.row[0].y) + AbsFloat(world.row[1].y));
    middle = world.row[3].y;
    low = middle - high;
    high += middle;
    if (high <= otherCenter->y - otherHalf->y || !(low < otherCenter->y + otherHalf->y)) {
        return 0;
    }
    high = AbsFloat(world.row[2].z) + (AbsFloat(world.row[0].z) + AbsFloat(world.row[1].z));
    middle = world.row[3].z;
    low = middle - high;
    high += middle;
    if (high <= otherCenter->z - otherHalf->z || !(low < otherCenter->z + otherHalf->z)) {
        return 0;
    }
    return 1;
}

STATIC s32 HashCol_IsSphereCollideWithBBox(Object3D *model, Vec4 *point, f32 radius)
{
    Vec4 min;
    Vec4 max;
    f32 square = 0.0f;
    f32 limit = radius * radius;
    f32 d;

    if (model->flags & MODEL_BOXES) {
        Vec4 *center = Model_ExtraBox(model);
        Vec4 *half = center + 1;

        Vec_SubTo(&min, center, center + 1);
        Vec_AddTo(&max, center, center + 1);
    } else {
        Vec_Sub(&min, &model->boxMax, &model->boxMin);
        Vec_Add(&max, &model->boxMax, &model->boxMin);
    }
    if (point->x < min.x) {
        d = point->x - min.x;
        square += d * d;
    } else if (point->x > max.x) {
        d = point->x - max.x;
        square += d * d;
    }
    if (point->y < min.y) {
        d = point->y - min.y;
        square += d * d;
    } else if (point->y > max.y) {
        d = point->y - max.y;
        square += d * d;
    }
    if (point->z < min.z) {
        d = point->z - min.z;
        square += d * d;
    } else if (point->z > max.z) {
        d = point->z - max.z;
        square += d * d;
    }
    if (square <= limit) {
        return 1;
    }
    return 0;
}

void *HashCol_ReturnListOfCollider(s32 index, s32 offset)
{
    index += offset;
    if (index < 0) {
        index += gCollisionListSize;
    } else if (index >= gCollisionListSize) {
        index -= gCollisionListSize;
    }
    return gCollisionList[index];
}

GLOBAL(u32 gCollisionListSize);
GLOBAL(void **gCollisionList);
