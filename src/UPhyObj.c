/*
 * This file simulates the general behavior of physical objects, which are the vehicles and the
 * loose scenery. It makes objects float in water, finds the objects that do not move, and puts
 * loose objects flat on the ground. It also keeps each object below a maximum height, which
 * the track polygon sets. The vehicle and tumbler modules call it for each simulation step.
 */

#include "types.h"

#include "ucirc.h"
#include "uphyobj.h"
#include "utrkinfo.h"
#include "vu0cross.h"
#include "vu0extra.h"

#define NEARLY_FLAT 0.985f

#ifdef VERSION_RELEASE
#define LAY_HEIGHT(ground) (0.005f + (ground))
#else
#define LAY_HEIGHT(ground) (ground)
#endif

void Collider_Destroy(void *collider);
void SFX_WaterSplash(PhysicalObject *object);

f32 gCeilingMax[16] = {
    4.375f, 3.75f, 3.125f, 2.5f, 1.875f, 1.5625f, 1.25f, 1.09375f,
    0.9375f, 0.859375f, 0.78125f, 0.703125f, 0.625f, 0.5625f, 0.5f, 0.4375f
};

static inline s32 PhysicalObject_GetCeilingKind(VehicleCollision *collision)
{
    TrkPoly *poly = *collision->poly;

    return poly != NULL ? (poly->flags >> 7) & 0xF : 1;
}

#ifdef VERSION_RELEASE
static inline f32 PhysicalObject_GetTop(VehicleCollision *collision, s32 *kind)
{
    s32 index = PhysicalObject_GetCeilingKind(collision);

    if (kind) {
        *kind = index;
    }
    return collision->ground + gCeilingMax[index];
}
#endif

void PhysicalObject_Destroy(PhysicalObject *self)
{
    Collider_Destroy(self->collision);
    if (self->body != NULL) {
        Circular_MemFreeFunc(self->body);
    }
    if (self->assembly != NULL) {
        if (self->assembly->destroy != NULL) {
            self->assembly->destroy(self->assembly);
        }
        Circular_MemFreeFunc(self->assembly);
    }
    if (self->unk_30 != NULL) {
        Circular_MemFreeFunc(self->unk_30);
    }
    Circular_MemFreeFunc(self);
}

STATIC void PhysicalObject_LayFlat(PhysicalObject *self, s32 axis)
{
    s32 second;
    s32 third;
    f32 size;

    if (self->flags & OBJECT_VEHICLE) {
        return;
    }
    switch (axis) {
    case 0:
        size = self->collision->halfSize[0];
        second = 1;
        third = 2;
        break;
    case 1:
        size = self->collision->halfSize[1];
        second = 2;
        third = 0;
        break;
    case 2:
        size = self->collision->halfSize[2];
        second = 0;
        third = 1;
        break;
    }
    ClearQuad(&self->body->force);
    CopyQuadTo(&self->body->torque, &self->body->lastTorque);
    ClearQuad(&self->body->torque);
    ClearQuad(&self->body->displacement);
    if (self->body->flags & PHYSICS_LOCAL_TORQUE) {
        ClearQuad(&self->body->localTorque);
        self->body->flags &= ~PHYSICS_LOCAL_TORQUE;
    }
    ClearQuad(&self->body->spin);
    ClearQuad(&self->body->velocity);
    if (self->body->matrix.row[axis].y > 0.0f) {
        CopyQuad(&self->body->matrix.row[axis], &self->collision->groundNormal);
        self->body->matrix.row[3].y = LAY_HEIGHT(self->collision->ground) + (size - (&self->collision->middle.x)[axis]);
    } else {
        self->body->matrix.row[axis].x = -self->collision->groundNormal.x;
        self->body->matrix.row[axis].y = -self->collision->groundNormal.y;
        self->body->matrix.row[axis].z = -self->collision->groundNormal.z;
        self->body->matrix.row[axis].w = -self->collision->groundNormal.w;
        self->body->matrix.row[3].y = LAY_HEIGHT(self->collision->ground) + (size + (&self->collision->middle.x)[axis]);
    }
    Vec_CrossInto(&self->body->matrix.row[axis], &self->body->matrix.row[second], &self->body->matrix.row[third]);
    Vec_Normalize(&self->body->matrix.row[third], &self->body->matrix.row[third]);
    Vec_CrossInto(&self->body->matrix.row[third], &self->body->matrix.row[axis], &self->body->matrix.row[second]);
    Vec_Normalize(&self->body->matrix.row[second], &self->body->matrix.row[second]);
    if (self->assembly != NULL) {
        self->assembly->update((Vehicle *)self, 0.0f, self->assembly);
    }
    self->flags &= ~OBJECT_TIPPED_FLAGS;
    self->tipTimer = 1.0f;
}

static inline void PhysicalObject_Settle(PhysicalObject *self)
{
    self->flags &= ~OBJECT_TIPPED_FLAGS;
    self->tipTimer = 1.0f;
    self->flags |= OBJECT_SETTLED;
    ClearQuad(&self->body->spin);
}

u8 PhysicalObject_Simulate(PhysicalObject *self, f32 dt)
{
    Vec4 force;
    Physics *body = self->body;
    f32 depth;
    f32 dot;

#ifdef VERSION_RELEASE
    self->collision->contactTime += dt;
#endif
    self->collision->airTime += dt;
#ifdef VERSION_RELEASE
    if (self->collision->slipperyTime > 0.0f) {
        self->collision->slipperyTime -= dt;
        if (self->collision->slipperyTime < 0.0f) {
            self->collision->slipperyTime = 0.0f;
        }
    }
#endif
    if (self->flags & OBJECT_FLOATS) {
        depth = self->collision->ground - self->body->matrix.row[3].y;
        if (depth > 0.0f) {
            Vec_Scale(&force, &body->velocity, 2.5f * -body->weight);
            Physics_AddForce(body, &force);
            Vec_Scale(&force, &body->spin, 1.5f * -body->inertiaLength);
            Vec_AddTo(&body->torque, &body->torque, &force);
            force.x = 0.0f;
            force.y = 5.0f * (body->weight * depth);
            force.z = 0.0f;
            force.w = 0.0f;
            Physics_AddForce(body, &force);
            if (body->speed > 1.5625f) {
                SFX_WaterSplash(self);
            }
        }
    }
    if (self->flags & OBJECT_CEILING) {
        PhysicalObject_UpdateCeiling(self->flags & OBJECT_IN_TWISTER ? 6.25f : 0.0f, dt, self->body, self->collision,
                                     &self->ceiling, 1);
    }
    if (self->flags & OBJECT_IN_TWISTER) {
        if (self->removeTimer == 0.0f) {
            self->removeTimer = self->flags & OBJECT_VEHICLE ? 3.0f : 6.0f;
        } else {
            self->removeTimer -= dt;
            if (self->removeTimer <= 0.0f) {
                self->removeTimer = 0.0f;
                self->flags |= OBJECT_REMOVE;
            }
        }
    }
    self->flags &= ~(OBJECT_IN_TWISTER | OBJECT_SETTLED | OBJECT_SHOCKED | OBJECT_RESTING);
    if (self->flags & OBJECT_TIPPED) {
        self->tipTimer -= dt;
        if (!(self->flags & OBJECT_LOOSE) && self->tipTimer < 0.0f) {
            self->flags &= ~OBJECT_TIPPED_FLAGS;
            self->tipTimer = 1.0f;
        }
    }
    if (self->flags & OBJECT_LOOSE && body->flags & PHYSICS_SPINNING) {
        self->flags |= OBJECT_TUMBLING;
    }
    if (self->collision->airTime < 0.09f && self->flags & OBJECT_LOOSE) {
        self->flags |= OBJECT_RESTING;
        if (body->forceLength < body->weight && body->speed < 0.625f) {
            switch (self->collision->shape) {
            case COLLISION_BOX:
                dot = AbsFloat(Vec_Dot(&self->collision->groundNormal, &self->body->matrix.row[0]));
                if (dot > NEARLY_FLAT) {
                    self->flags |= OBJECT_SETTLED;
                    if (!(self->flags & OBJECT_VEHICLE)) {
                        PhysicalObject_LayFlat(self, 0);
                    }
                } else {
                    dot = Vec_Dot(&self->collision->groundNormal, &self->body->matrix.row[1]);
                    if (AbsFloat(dot) > NEARLY_FLAT) {
                        if (!(self->flags & OBJECT_VEHICLE)) {
                            self->flags |= OBJECT_SETTLED;
                            PhysicalObject_LayFlat(self, 1);
                        } else if (dot < 0.0f) {
                            self->flags |= OBJECT_SETTLED;
                        }
                    } else {
                        dot = AbsFloat(Vec_Dot(&self->collision->groundNormal, &self->body->matrix.row[2]));
                        if (dot > NEARLY_FLAT) {
                            self->flags |= OBJECT_SETTLED;
                            if (!(self->flags & OBJECT_VEHICLE)) {
                                PhysicalObject_LayFlat(self, 2);
                            }
                        }
                    }
                }
                break;
            case COLLISION_CYLINDER:
                dot = AbsFloat(Vec_Dot(&self->collision->groundNormal, &self->body->matrix.row[1]));
                if (dot > NEARLY_FLAT) {
                    PhysicalObject_Settle(self);
                } else if (dot < 0.015f) {
                    PhysicalObject_Settle(self);
                }
                break;
            default:
                PhysicalObject_Settle(self);
                break;
            }
        }
    }
    self->collision->flags &= ~COLLISION_OBJECT;
    return self->body->flags & PHYSICS_ASLEEP ? 1 : 0;
}

void PhysicalObject_Init(PhysicalObject *self, s32 ceiling)
{
    self->flags = ceiling ? OBJECT_CEILING : 0;
    self->unk_28 = 4.0f;
    self->removeTimer = 0.0f;
    self->tipTimer = 1.0f;
    self->unk_30 = NULL;
    if (ceiling) {
#ifdef VERSION_RELEASE
        self->ceiling = PhysicalObject_GetTop(self->collision, NULL);
#else
        self->ceiling = self->collision->ground + gCeilingMax[PhysicalObject_GetCeilingKind(self->collision)];
#endif
    }
#ifdef VERSION_RELEASE
    CopyQuadTo(&self->body->matrix.row[3], &self->collision->position);
#endif
}

static inline void PhysicalObject_FindCeiling(f32 offset, f32 dt, Physics *body, VehicleCollision *collision,
                                              f32 *ceiling, s32 slowly, volatile s32 *kind)
{
    s32 index;
    f32 top;
    f32 rate;

    if (offset > 0.0f) {
        *ceiling = collision->ground + offset;
        *kind = 0;
        return;
    }
    index = PhysicalObject_GetCeilingKind(collision);
    *kind = index;
    top = collision->ground + gCeilingMax[index];
    if (top > *ceiling) {
        *ceiling = top;
    } else if (top < *ceiling) {
        if (slowly) {
            if (*kind < 8) {
                rate = 2.1875f;
            } else {
                rate = 4.375f;
                if (body->velocity.y > 0.625f) {
                    rate *= 5.0f;
                }
            }
            *ceiling -= rate * dt;
            if (*ceiling < top) {
                *ceiling = top;
            }
        } else {
            *ceiling = top;
        }
    }
}

void PhysicalObject_UpdateCeiling(f32 offset, f32 dt, Physics *body, VehicleCollision *collision, f32 *ceiling, s32 slowly)
{
    volatile s32 kind;
    s32 i, j;
    f32 y;
    f32 limit;
    f32 over;

    PhysicalObject_FindCeiling(offset, dt, body, collision, ceiling, slowly, &kind);
    if (!slowly) {
        return;
    }
    if (kind < 2 || collision->flags & COLLISION_UNK_6 || collision->shape != COLLISION_BOX) {
        limit = *ceiling;
        y = body->matrix.row[3].y + collision->radius;
        if (y > 0.75f * limit && body->velocity.y > 0.0f) {
            if (y > limit) {
                body->velocity.y = 0.0f;
                body->matrix.row[3].y = *ceiling - collision->radius;
            } else {
                body->velocity.y *= 0.96f;
            }
            if (body->velocity.y < 0.03125f) {
                body->velocity.y = 0.0f;
            }
        }
    } else {
        limit = *ceiling;
        y = limit - collision->radius;
        if (body->matrix.row[3].y > y) {
            over = 0.0f;
            for (i = 0; i < 2; i++) {
                for (j = 0; j < 4; j++) {
                    y = collision->corners[i][j].y - limit;
                    if (y > over) {
                        over = y;
                    }
                }
            }
            if (over > 0.0f) {
                body->matrix.row[3].y -= over;
                if (body->velocity.y > 0.0f) {
                    body->velocity.y = -0.1f * body->velocity.y;
                }
            }
        }
    }
}
