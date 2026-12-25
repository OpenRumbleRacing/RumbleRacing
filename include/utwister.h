/*
 * This file declares the data and the functions of the twister. A twister is a power-up effect
 * that moves on the track. Its data includes the position, the speed, the shape and
 * the particle systems for dust and debris.
 */

#ifndef UTWISTER_H
#define UTWISTER_H
#include "types.h"

#include "uobject.h"
#include "uparticl.h"
#include "utrkpoly.h"
#include "vu0.h"

struct Vehicle;

#define TWISTER_PARTS    4

#define TWISTER_TURN     0x00000001
#define TWISTER_AT_EDGE  0x00000002
#define TWISTER_DYING    0x40000000

typedef struct Twister {
    u32             flags;
    Mat44           matrix;
    struct Vehicle *owner;
    ParticleSystem *dust;
    ParticleSystem *debris1;
    ParticleSystem *debris2;
    ParticleSystem *particles;
#ifdef VERSION_RELEASE
    u8              team;
#endif
    u8              surface;
    f32             fadeTime;
    s32             unk_06C;
    TrkPoly        *poly;
    f32             unk_074;
    f32             leash;
    f32             turnTimer;
    Vec4            top;
    Vec4            home;
    Vec4            offset;
    Vec4            accel;
    Vec4            velocity;
    f32             bob;
    f32             bobVelocity;
    f32             bobAccel;
    f32             height;
    f32             rise;
    f32             lowerTangent;
    f32             upperTangent;
    f32             bottomRadius;
    f32             topRadius;
    u8              alpha;
    Object          objects[TWISTER_PARTS];
    f32             spin[TWISTER_PARTS];
    f32             angle[TWISTER_PARTS];
} Twister;
ASSERT_SIZE(Twister, 0x360);

extern Twister *gpTwister;

void     Twister_InitModule(void);
void     Twister_CloseModule(void);
#ifdef VERSION_RELEASE
Twister *Twister_Create(struct Vehicle *owner, u8 team, Vec4 *position, void *model1, void *model2);
#else
Twister *Twister_Create(struct Vehicle *owner, Vec4 *position, void *model1, void *model2);
#endif
void     Twister_Destroy(Twister *twister);
void     Twister_Update(void *self, f32 dt);
void     Twister_Render(Twister *twister);

#endif
