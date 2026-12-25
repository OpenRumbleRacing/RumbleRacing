/*
 * This file declares the data and functions of some special effects. The effects are the
 * glow, the shock wave, the particle trail and the balls of light around an invincible car.
 * Other modules fill the start data of an effect and then call the function that adds it.
 */

#ifndef USFX_H
#define USFX_H
#include "types.h"
#include "vu0.h"

typedef struct {
    Vec4   position;
    s32    flags;
    f32    radius;
    f32    endRadius;
    f32    innerOffset;
    f32    red;
    f32    green;
    f32    blue;
    f32    alpha;
    f32    duration;
    Mat44 *matrix;
} SFXGlowInit;

typedef struct {
    s32  flags;
    void *vehicle;
    u16  number;
    u8   team;
    Vec4 position;
    f32  force;
    s32  unk_24;
    f32  width;
    f32  radius;
    f32  speed;
    f32  height;
    f32  heightSpeed;
    f32  maxRadius;
    f32  red;
    f32  green;
    f32  blue;
    f32  alpha;
} ShockwaveInit;

#define SHOCKWAVE_FLAG_0       0x00000001
#define SHOCKWAVE_ON_GROUND    0x00000002
#define SHOCKWAVE_DUST         0x00000004
#define SHOCKWAVE_ABOVE_GROUND 0x00000008
#define SHOCKWAVE_SUBTRACT     0x00000010
#define SHOCKWAVE_STARTED      0x40000000
#define SHOCKWAVE_DESTROY      0x80000000

typedef struct TrailPoint {
    struct TrailPoint *next;
    u8   unk_04[0xC];
    Vec4 position;
    f32  size;
    f32  framesLeft;
    u8   phase;
    u8   unk_29[3];
    f32  r;
    f32  g;
    f32  b;
    s32  flags;
    u8   unk_3C[4];
    Vec4 velocity;
} TrailPoint;
ASSERT_SIZE(TrailPoint, 0x50);

typedef struct {
    void       *buffer;
    TrailPoint *active;
    TrailPoint *free;
} ObjectPool;

typedef struct PyroTrail {
    struct PyroTrail *next;
    ObjectPool pool;
    f32    startSize;
    f32    endSize;
    f32    sizeRate;
    f32    r[3];
    f32    g[3];
    f32    b[3];
    f32    rateR[3];
    f32    rateG[3];
    f32    rateB[3];
    f32    alpha;
    u32    flags;
    f32    spacing;
    f32    spread;
    f32    gravity;
    f32    drag;
    u8     unk_7C[4];
    Vec4   velocity;
    Vec4   position;
    Mat44 *matrix;
    u8     unk_A4[0xC];
} PyroTrail;
ASSERT_SIZE(PyroTrail, 0xB0);

#define TRAIL_ENDS_EMPTY  0x1
#define TRAIL_LOCAL       0x10
#define TRAIL_DRAW_LOCAL  0x20
#define TRAIL_STOPPED     0x40
#define TRAIL_ENDED       0x10000000
#define TRAIL_ONE_POINT   0x20000000
#define TRAIL_LONG        0x40000000
#define TRAIL_MOVES       0x80000000

typedef struct {
    Vec4   position;
    f32    startSize;
    f32    endSize;
    f32    colors[3][3];
    f32    times[3];
    f32    spacing;
    f32    yaw;
    f32    pitch;
    f32    speed;
    f32    spread;
    f32    gravity;
    f32    drag;
    u32    flags;
    Mat44 *matrix;
} PyroTrailInit;

typedef struct {
    PyroTrail *trail;
    f32        yaw;
    f32        pitch;
    f32        yawSpeed;
    f32        pitchSpeed;
    f32        height;
    f32        heightSpeed;
    u32        color;
} InvincibleOrb;

#define INVINCIBLE_MAX_ORBS 3

typedef struct InvincibleSFX {
    struct InvincibleSFX *next;
    s32           flags;
    Mat44        *matrix;
    f32           radiusX;
    f32           radiusY;
    f32           radiusZ;
    f32           minZ;
    f32           maxZ;
    InvincibleOrb orbs[INVINCIBLE_MAX_ORBS];
    s32           count;
    f32           width;
    f32           endWidth;
    f32           glowSize;
    f32           starSize;
} InvincibleSFX;
ASSERT_SIZE(InvincibleSFX, 0x94);

#define INVINCIBLE_DEAD 0x80000000

typedef struct {
    Vec4 middle;
    f32  minX;
    f32  maxX;
    f32  minY;
    f32  maxY;
    f32  minZ;
    f32  maxZ;
    f32  halfSize[3];
} InvincibleBox;

typedef struct {
    s32            flags;
    Mat44         *matrix;
    Vec4          *box;
    s32            count;
    f32            red;
    f32            green;
    f32            blue;
    f32            width;
} InvincibleSFXInit;

struct SFXGlow *SFXGlow_Add(SFXGlowInit *init);
void *Shockwave_Add(ShockwaveInit *init);
PyroTrail *PyroTrail_Create(PyroTrailInit *init);
PyroTrail *PyroTrail_Add(PyroTrailInit *init);
void PyroTrail_InitColorShifting(PyroTrail *trail, f32 *times);
void PyroTrail_Simulate(PyroTrail *trail, f32 dt);
void PyroTrail_Render(PyroTrail *trail);
void PyroTrail_Destroy(PyroTrail *trail);
InvincibleSFX *InvincibleSFX_Create(InvincibleSFXInit *init);
InvincibleSFX *InvincibleSFX_Add(InvincibleSFXInit *init);
void InvincibleSFX_Simulate(InvincibleSFX *system, f32 dt);
void InvincibleSFX_Render(InvincibleSFX *system);
void InvincibleSFX_Destroy(InvincibleSFX *system);

typedef struct {
    s32 particleKind;
    u8  slipType;
    u8  rollType;
    f32 softness;
    f32 dirt;
    f32 particlePeriod;
} TerrainEffect;
ASSERT_SIZE(TerrainEffect, 0x14);

#define TERRAIN_EFFECTS 20

void Sfx_InitTextures(void);
void Sfx_SimulateAllEffects(f32 dt);
void Sfx_InitModule(void);
void Sfx_CloseModule(void);

#endif
