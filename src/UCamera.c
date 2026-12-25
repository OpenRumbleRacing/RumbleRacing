/*
 * This file controls the cameras of the game. It keeps the position, the field of view, the
 * viewport and the clip planes of each camera. From these values it calculates the matrices
 * that change world positions to screen positions. It also gives a camera an actor, thus the
 * camera can find collisions with other objects. The camera behavior code moves the cameras,
 * and the draw code uses their matrices.
 */

#include "types.h"

#include "lldisst.h"
#include "dsregs.h"
#include "lllist.h"
#include "llprims.h"
#include "ucirc.h"
#include "ukernel.h"
#include "umath.h"
#include "utrkinfo.h"
#include "vu0extra.h"
#include "ucamera.h"
#include "urace.h"

typedef struct {
    ActorDef base;
    Camera *camera;
    f32 radius;
} CameraActorDef;

extern Camera *gpCurrentCamera;
extern CameraTarget gCameraTarget[];
extern f32 *MA_fpLog2Table_g;
extern u32 gCpuLoadMonitoring[20];

f32 tanf(f32 x);
s32 ActBase_BasicExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);
void mat44flt_Transpose33Into(f32 (*src)[4], f32 (*dst)[4]);
void Interface_GetNearestValidTerrainInfo(TrkPoly **poly, Vec4 *position, f32 *height, Vec4 *normal);
void PR_vSetCurrentViewportFromCamera(Camera *camera);

void Camera_SetViewport(f32 x, f32 y, f32 w, f32 h, Camera *camera, s32 update);
void Camera_SetAspectRatio(Camera *camera, s32 update, f32 x, f32 y);

#ifdef __MWERKS__
static inline void Mat_InvertScaledAndLoad(void *d, const void *m, const void *invScale)
{
    asm {
        .set noreorder
        lqc2 vf15, 0(m)
        lqc2 vf16, 0x10(m)
        lqc2 vf17, 0x20(m)
        lqc2 vf18, 0x30(m)
        lqc2 vf19, 0(invScale)
        vcallms 0x358
        vnop
        sqc2 vf1, 0(d)
        sqc2 vf2, 0x10(d)
        sqc2 vf3, 0x20(d)
        sqc2 vf4, 0x30(d)
        .set reorder
    }
}

static inline void Vec_RotateSixLoaded(void *d, const void *s)
{
    register s32 n;

    asm volatile {
        .set noreorder
        addiu n, $0, 6
        lqc2 vf9, 0(s)
    loop:
        vmulax.xyz ACC, vf1, vf9x
        vmadday.xyz ACC, vf2, vf9y
        vmaddz.xyz vf10, vf3, vf9z
        vmove.w vf10, vf9
        lqc2 vf9, 0x10(s)
        addiu n, n, -1
        addiu s, s, 0x10
        addiu d, d, 0x10
        bgtz n, loop
        sqc2 vf10, -0x10(d)
        .set reorder
    }
}

static inline void Vec_MulOffset(void *d, const void *axis, const void *origin, const void *p)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(p)
        lqc2 vf10, 0(origin)
        lqc2 vf11, 0(axis)
        vsub.xyz vf10, vf9, vf10
        vmul.xyz vf10, vf11, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}

static inline void Camera_MulAll(Camera *c, const Mat44 *object)
{
    asm {
        .set noreorder
        lqc2 vf1, 0(object)
        lqc2 vf2, 0x10(object)
        lqc2 vf3, 0x20(object)
        lqc2 vf4, 0x30(object)
        lqc2 vf5, 0x140(c)
        lqc2 vf6, 0x150(c)
        lqc2 vf7, 0x160(c)
        lqc2 vf8, 0x170(c)
        vcallms 0
        lqc2 vf13, 0x180(c)
        lqc2 vf14, 0x190(c)
        lqc2 vf15, 0x1A0(c)
        lqc2 vf16, 0x1B0(c)
        vcallms 0x80
        sqc2 vf9, 0(c)
        sqc2 vf10, 0x10(c)
        sqc2 vf11, 0x20(c)
        sqc2 vf12, 0x30(c)
        lqc2 vf5, 0x1C0(c)
        lqc2 vf6, 0x1D0(c)
        lqc2 vf7, 0x1E0(c)
        lqc2 vf8, 0x1F0(c)
        vcallms 0
        sqc2 vf17, 0x40(c)
        sqc2 vf18, 0x50(c)
        sqc2 vf19, 0x60(c)
        sqc2 vf20, 0x70(c)
        lqc2 vf13, 0x200(c)
        lqc2 vf14, 0x210(c)
        lqc2 vf15, 0x220(c)
        lqc2 vf16, 0x230(c)
        vcallms 0x80
        sqc2 vf9, 0x80(c)
        sqc2 vf10, 0x90(c)
        sqc2 vf11, 0xA0(c)
        sqc2 vf12, 0xB0(c)
        lqc2 vf5, 0x240(c)
        lqc2 vf6, 0x250(c)
        lqc2 vf7, 0x260(c)
        lqc2 vf8, 0x270(c)
        vcallms 0
        sqc2 vf17, 0xC0(c)
        sqc2 vf18, 0xD0(c)
        sqc2 vf19, 0xE0(c)
        sqc2 vf20, 0xF0(c)
        sqc2 vf1, 0x3C0(c)
        sqc2 vf2, 0x3D0(c)
        sqc2 vf3, 0x3E0(c)
        sqc2 vf4, 0x3F0(c)
        vnop
        sqc2 vf9, 0x100(c)
        sqc2 vf10, 0x110(c)
        sqc2 vf11, 0x120(c)
        sqc2 vf12, 0x130(c)
        .set reorder
    }
}

#define UnsignedToFloat(x) ((f32)(x))

static inline s32 FloatBits(f32 x)
{
    register s32 bits;

    asm volatile {
        mfc1 bits, x
    }
    return bits;
}
#else
static inline void Mat_InvertScaledAndLoad(void *d, const void *m, const void *invScale)
{
    const f32 *s = m, *k = invScale;
    f32 r[16];
    s32 i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            r[4 * j + i] = s[4 * i + j] * (k[i] * k[i]);
        }
        r[4 * i + 3] = s[4 * i + 3] * (k[i] * k[i]);
        r[12 + i] = r[i] * -s[12] + r[4 + i] * -s[13] + r[8 + i] * -s[14];
    }
    r[15] = 1.0f;
    Mat_Copy(d, r);
    Mat_Load(d);
}

static inline void Vec_RotateSixLoaded(void *d, const void *s)
{
    const f32 *m = &sLoadedMatrix.row[0].x, *p = s;
    f32 *o = d;
    s32 i, j;

    for (i = 0; i < 6; i++, o += 4, p += 4) {
        for (j = 0; j < 3; j++) {
            o[j] = p[0] * m[j] + p[1] * m[4 + j] + p[2] * m[8 + j];
        }
        o[3] = p[3];
    }
}

static inline void Vec_MulOffset(void *d, const void *axis, const void *origin, const void *p)
{
    Vec4 v;

    Vec_Sub(&v, origin, p);
    Vec_Mul(d, axis, &v);
}

static inline void Camera_MulAll(Camera *c, const Mat44 *object)
{
    s32 i;

    Mat_Load(object);
    for (i = 0; i < 5; i++) {
        Mat_MulLoaded(&c->toScreen + i, &c->worldToScreen + i);
    }
    Mat_Copy(&c->object, object);
}

static inline f32 UnsignedToFloat(u32 x)
{
    f32 half;

    if ((s32)x >= 0) {
        return (f32)(s32)x;
    }
    half = (f32)(s32)(x >> 1 | (x & 1));
    return half + half;
}

static inline s32 FloatBits(f32 x)
{
    union {
        f32 f;
        s32 i;
    } u;

    u.f = x;
    return u.i;
}
#endif

static inline Camera *Camera_GetSelected(void)
{
    return gpCurrentCamera;
}

static inline f32 FastLog2(f32 x)
{
    s32 bits = FloatBits(x);
    s32 exponent = ((u32)bits >> 23 & 0xFF) - 127;

    return exponent + MA_fpLog2Table_g[(u32)bits >> 13 & 0x3FF];
}

STATIC s32 cameraActor_Init(CameraActor *actor, ActorInit *init, void *arg2)
{
    CameraActorDef *def;

    ActBase_BasicExeCmd(ACTOR_CMD_INIT, (Actor *)actor, init, arg2);
    def = (CameraActorDef *)init->def;
    actor->camera = def->camera;
    actor->radius = def->radius;
    actor->touching = NULL;
    return 0;
}

s32 ActCamera_CameraExeCmd(s32 cmd, CameraActor *actor, void *arg1, void *arg2)
{
    Actor *other;

    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return sizeof(CameraActor);
    case ACTOR_CMD_INIT:
        return cameraActor_Init(actor, arg1, arg2);
    case ACTOR_CMD_COLLISION:
        other = arg1;
        if (other && actor->camera->player >= 0 && gCameraTarget[actor->camera->player].vehicle &&
            gCameraTarget[actor->camera->player].vehicle == (struct Vehicle *)other->vehicle) {
        } else if (other->type != ACTOR_POWERUP) {
            actor->touching = other;
        }
        return 0;
    case ACTOR_CMD_RENDER:
    case ACTOR_CMD_EXPLODE:
    case ACTOR_CMD_DESTROY:
    case ACTOR_CMD_SIMULATE:
    case ACTOR_CMD_READDATA:
        return 0;
    default:
        return ActBase_BasicExeCmd(cmd, (Actor *)actor, arg1, arg2);
    }
}

STATIC void Camera_CreateActor(Camera *camera)
{
    ActorInit init;
    CameraActorDef def;

    init.cmd = (ActorCmdFunc)ActCamera_CameraExeCmd;
    init.resList = NULL;
    init.res = NULL;
    init.def = &def.base;
    def.base.type = ACTOR_CAMERA;
    def.base.id = 0x4000;
    def.base.group = 0;
    def.base.team = 0;
    def.base.unk_1E[0] = 0;
    def.base.unk_21 = 0;
    def.base.unk_1E[1] = 0;
    def.base.unk_20 = 0;
    def.base.travelSound = 0;
    def.base.flags = ACTOR_FLAG_NOT_TOLD | ACTOR_FLAG_COLLIDES | ACTOR_FLAG_INDESTRUCTIBLE;
    def.base.life = 100;
    def.base.damage = 0;
    def.camera = camera;
#ifdef VERSION_RELEASE
    def.radius = 0.25f;
#else
    def.radius = 0.3125f;
#endif
    def.base.position[0] = 0.0f;
    def.base.position[1] = 0.0f;
    def.base.position[2] = 0.0f;
    camera->actor = (CameraActor *)Kernel_NewActorPtr(&init);
}

STATIC void Camera_UpdateScaledFieldOfViewValues(Camera *camera)
{
    Vec4 v;
    Vec4 n;

    v.x = 1.0f;
    v.z = 0.0f;
    v.y = camera->tanX;
    Vec_Normalize3(&n, &v);
    camera->angleX.sin = n.y;
    camera->angleX.cos = n.x;
    v.y = camera->tanY;
    Vec_Normalize3(&n, &v);
    camera->angleY.sin = n.y;
    camera->angleY.cos = n.x;
    v.y = 2.0f * camera->tanX;
    Vec_Normalize3(&n, &v);
    camera->doubleX.sin = n.y;
    camera->doubleX.cos = n.x;
    v.y = 2.0f * camera->tanY;
    Vec_Normalize3(&n, &v);
    camera->doubleY.sin = n.y;
    camera->doubleY.cos = n.x;
    v.y = 4096.0f / camera->viewW * camera->tanX;
    Vec_Normalize3(&n, &v);
    camera->gsX.sin = n.y;
    camera->gsX.cos = n.x;
    v.y = 4096.0f / camera->viewW * camera->tanY;
    Vec_Normalize3(&n, &v);
    camera->gsY.sin = n.y;
    camera->gsY.cos = n.x;
}

STATIC void Camera_UpdateScreenMatrices(Camera *camera)
{
#ifdef VERSION_RELEASE
    f32 value;
    f32 limit;

    camera->distance = 0.5f * camera->viewW * camera->invTanHalfFov;
    value = gTimingOfDMAtoVIF1.load;
    if (gCpuLoadMonitoring[0x13] > 80) {
        limit = 0.05f * UnsignedToFloat(gCpuLoadMonitoring[0x13] - 80);
        if (limit > value) {
            value = limit;
        }
    }
    if (value > 0.0f) {
        camera->unk_4B4 = 4.0f * value / camera->distance;
    } else {
        camera->unk_4B4 = 0.0f;
    }
#else
    camera->distance = 0.5f * camera->viewW * camera->invTanHalfFov;
#endif
    camera->mipL = 0;
    camera->mipK = -4.0f - FastLog2(0.001618123f * camera->distance);
    camera->aspect = camera->viewRatio * camera->aspectY;
    camera->invAspect = 1.0f / camera->aspect;
    camera->tanX = camera->tanHalfFov * camera->invAspectX;
    camera->tanY = camera->tanHalfFov * camera->invAspect;
    camera->nearZ = 1.618123e-05f * camera->distance;
    camera->farZ = 2048.0f;
    mat44flt_BuildScreenMatrix(&camera->screenProjection, camera->distance, -camera->aspectX,
                               -camera->aspectY * camera->invPixelRatio, camera->centerX, camera->centerY,
                               1.0f, 16773215.0f, camera->nearZ, 2048.0f);
    Mat_InvertAndLoad(&camera->worldToView, &camera->world);
    Mat_MulLoaded(&camera->worldToScreen, &camera->screenProjection);
}

STATIC void Camera_UpdateClipMatrix(Camera *camera)
{
    mat44flt_BuildClipMatrix(&camera->clipProjection, camera->distance, camera->nearZ, camera->farZ,
                             camera->scaledHalfViewW * camera->invAspectX,
                             camera->pixelRatio * (camera->scaledHalfViewH * camera->invAspectY));
    Mat_Load(&camera->worldToView);
    Mat_MulLoaded(&camera->worldToClip, &camera->clipProjection);
}

STATIC void Camera_UpdateGSClipMatrix(Camera *camera)
{
    f32 farZ = 2048.0f;
    f32 halfW = 2047.0f;

    mat44flt_BuildClipMatrix(&camera->gsClipProjection, camera->distance, camera->nearZ, farZ, halfW, 2047.0f);
    Mat_Load(&camera->worldToView);
    Mat_MulLoaded(&camera->worldToGSClip, &camera->gsClipProjection);
}

STATIC void Camera_UpdateWClipMatrix(Camera *camera)
{
    f32 halfW = 2.0f * (camera->scaledHalfViewW * camera->invAspectX);
    f32 halfH = camera->pixelRatio * (camera->scaledHalfViewH * camera->invAspectY);

    mat44flt_BuildClipMatrix(&camera->wClipProjection, camera->distance, camera->nearZ, 2048.0f, halfW, 2.0f * halfH);
    Mat_Load(&camera->worldToView);
    Mat_MulLoaded(&camera->worldToWClip, &camera->wClipProjection);
}

void Camera_UpdateTransformInfo(Camera *camera)
{
    f32 angle;
    f32 heading;

    Camera_UpdateScreenMatrices(camera);
    Camera_UpdateClipMatrix(camera);
    Camera_UpdateGSClipMatrix(camera);
    Camera_UpdateWClipMatrix(camera);
    Camera_UpdateScaledFieldOfViewValues(camera);
    Camera_SetupTransformation(camera, NULL);
    angle = Atan2(camera->world.row[0].x, camera->world.row[0].z);
    camera->heading = angle;
    heading = angle - PI / 2.0f;
    camera->heading = heading;
    if (heading < 0.0f) {
        camera->heading = 2.0f * PI + heading;
    }
}

STATIC void Camera_Init(Camera *camera)
{
    Mat_SetIdentity(&camera->world);
    Mat_SetIdentity(&camera->matrix);
    ClearQuad(&camera->unk_620);
    camera->unk_650 = 4;
    Camera_SetFieldOfView(camera, 0, 1.3962635f);
    Camera_SetFrameBuffer(camera, 0, 512.0f, 224.0f, 1.0f, 0.5f);
    Camera_SetViewport(0.0f, 0.0f, 512.0f, 448.0f, camera, 0);
#ifdef VERSION_RELEASE
    {
        f32 aspectY = 1.1666666f;

        Camera_SetAspectRatio(camera, 1, 1.0f, aspectY);
    }
#else
    Camera_SetAspectRatio(camera, 1, 1.0f, 1.1666666f);
#endif
    camera->heading = 0.0f;
    camera->terrain = NULL;
}

Camera *Camera_Create(s32 player)
{
    Camera *camera = Circular_MemAllocFunc(sizeof(Camera), 1, 1);

    Camera_Init(camera);
    camera->player = player;
    if (player >= 0) {
        Camera_CreateActor(camera);
    }
    return camera;
}

void Camera_Free(void *camera)
{
    Circular_MemFreeFunc(camera);
}

void *Camera_SelectCamera(void *camera)
{
    void *old = gpCurrentCamera;

    gpCurrentCamera = camera;
    return old;
}

void Camera_SetYawPitchRoll(Camera *camera, s32 update, f32 yaw, f32 pitch, f32 roll)
{
    Camera *c;

    if (!camera) {
        c = gpCurrentCamera;
    } else {
        c = camera;
    }
    mat44flt_EulerAngles(yaw, pitch, roll, &c->world);
    if (update) {
        Camera_UpdateTransformInfo(c);
    }
}

static inline Camera *Camera_OrCurrent(Camera *camera)
{
    if (!camera) {
        return gpCurrentCamera;
    }
    return camera;
}

void Camera_SetYawPitchRollF(Camera *camera, s32 update, f32 yaw, f32 pitch, f32 roll)
{
    camera = Camera_OrCurrent(camera);
    mat44flt_EulerAngles(yaw, pitch, roll, &camera->matrix);
}

void Camera_SetPosition(Camera *camera, Vec4 *position, s32 update)
{
    Camera *c;

    if (!camera) {
        c = gpCurrentCamera;
    } else {
        c = camera;
    }
    CopyQuad(&c->world.row[3], position);
    camera->ground = TrkInfo_GetTerrainInfoFunc(&camera->terrain, &camera->CAMERA_MATRIX.row[3], &camera->normal, "UCamera.c", 647);
    if (!camera->terrain) {
        Interface_GetNearestValidTerrainInfo(&camera->terrain, &camera->CAMERA_MATRIX.row[3], &camera->ground, &camera->normal);
    }
    if (update) {
        Camera_UpdateTransformInfo(c);
    }
}

void Camera_SetPositionF(Camera *camera, Vec4 *position, s32 update)
{
    Camera *c;

    if (!camera) {
        c = gpCurrentCamera;
    } else {
        c = camera;
    }
#ifdef VERSION_RELEASE
    CopyQuad(&camera->world.row[3], position);
#else
    CopyQuad(&c->matrix.row[3], position);
#endif
    camera->ground = TrkInfo_GetTerrainInfoFunc(&camera->terrain, &camera->CAMERA_MATRIX.row[3], &camera->normal, "UCamera.c", 658);
    if (!camera->terrain) {
        Interface_GetNearestValidTerrainInfo(&camera->terrain, &camera->CAMERA_MATRIX.row[3], &camera->ground, &camera->normal);
    }
}

s32 Camera_ProjectPointToScreenList(Camera *camera, Vec4 *points, ScreenPoint *out, s32 count, f32 bias)
{
    Vec4 v;
    s32 i;
    s32 clipped;
    f32 q;

    if (!camera) {
        camera = gpCurrentCamera;
    }
    clipped = 1;
    for (i = 0; i < count; i++) {
        Mat_Load(&camera->toScreen);
        Vec_TransformLoaded(&v, &points[i]);
        q = 1.0f / v.w;
        out[i].q = q;
        out[i].x = FloatToInt(q * v.x);
        out[i].y = FloatToInt(q * v.y);
        if (bias != 0.0f) {
            q = 1.0f / (v.w + bias);
        }
        out[i].z = FloatToInt(q * v.z);
        if (v.w + bias < camera->nearZ || out[i].x < 0x400 || out[i].x > 0xC00 || out[i].y < 0x400 ||
            out[i].y > 0xC00) {
            out[i].clipped = 1;
        } else {
            out[i].clipped = 0;
            clipped = 0;
        }
    }
    return clipped;
}

s32 Camera_ProjectPointToScreenFloat(Camera *camera, Vec4 *point, ScreenPointF *out)
{
    Vec4 v;
    Camera *c;
    f32 q;

    if (!camera) {
        c = gpCurrentCamera;
    } else {
        c = camera;
    }
    Mat_Load(&c->toScreen);
    Vec_TransformLoaded(&v, point);
    if (v.w < c->nearZ) {
        out->clipped = 1;
        return out->clipped;
    }
    q = 1.0f / v.w;
    out->q = q;
    out->x = q * v.x;
    out->y = q * v.y;
    out->z = q * v.z;
    if (out->x < 1024.0f || out->x > 3072.0f || out->y < 1024.0f || out->y > 3072.0f) {
        out->clipped = 1;
    } else {
        out->clipped = 0;
    }
    return out->clipped;
}

void Camera_SetupTransformation(Camera *camera, Mat44 *object)
{
    Camera *c;

    if (!camera) {
        c = gpCurrentCamera;
    } else {
        c = camera;
    }
    if (object) {
        Camera_MulAll(c, object);
    } else {
        Mat_Copy(&c->toScreen, &c->worldToScreen);
        Mat_Copy(&c->toView, &c->worldToView);
        Mat_Copy(&c->toClip, &c->worldToClip);
        Mat_Copy(&c->toGSClip, &c->worldToGSClip);
        Mat_Copy(&c->toWClip, &c->worldToWClip);
        Mat_SetIdentity(&c->object);
    }
}

void Camera_SetTransformationMatrix(Camera *camera, Mat44 *object)
{
    if (!camera) {
        camera = gpCurrentCamera;
    }
    if (object) {
        Mat_Copy(&camera->object, object);
    } else {
        Mat_SetIdentity(&camera->object);
    }
}

void Camera_SetupTransformation_ToView(Camera *camera)
{
    Camera *c;
    Mat44 *object;

    if (!camera) {
        c = Camera_GetSelected();
    } else {
        c = camera;
    }
    object = &c->object;
    if (object) {
        Mat_Load(object);
        Mat_MulLoaded(&c->toView, &c->worldToView);
    } else {
        Mat_Copy(&c->toView, &c->worldToView);
    }
}

void Camera_SetupTransformation_ToScreen(Camera *camera)
{
    Camera *c;
    Mat44 *object;

    if (!camera) {
        c = gpCurrentCamera;
    } else {
        c = camera;
    }
    object = &c->object;
    if (object) {
        Mat_Load(object);
        Mat_MulLoaded(&c->toScreen, &c->worldToScreen);
    } else {
        Mat_Copy(&c->toScreen, &c->worldToScreen);
    }
}

void Camera_SetupTransformation_ToScreenToClip(Camera *camera)
{
    Camera *c;
    Mat44 *object;

    if (!camera) {
        c = Camera_GetSelected();
    } else {
        c = camera;
    }
    object = &c->object;
    if (object) {
        Mat_Load(object);
        Mat_MulLoaded(&c->toScreen, &c->worldToScreen);
        Mat_MulLoaded(&c->toClip, &c->worldToClip);
        Mat_MulLoaded(&c->toGSClip, &c->worldToGSClip);
        Mat_MulLoaded(&c->toWClip, &c->worldToWClip);
    } else {
        Mat_Copy(&c->toScreen, &c->worldToScreen);
        Mat_Copy(&c->toClip, &c->worldToClip);
        Mat_Copy(&c->toGSClip, &c->worldToGSClip);
        Mat_Copy(&c->toWClip, &c->worldToWClip);
    }
}

void Camera_LookAtTarget(Vec4 *from, Vec4 *target, Mat44 *matrix)
{
    Vec4 d;

    Vec_Sub(&d, from, target);
    if (Vec_Length(&d) > 0.1f) {
        Vec_Normalize(&matrix->row[2], &d);
        if (AbsFloat(matrix->row[2].y) < 0.98f) {
            matrix->row[0].x = matrix->row[2].z;
            matrix->row[0].y = 0.0f;
            matrix->row[0].z = -matrix->row[2].x;
            /*
             * FIXED BUG (prototype only): The prototype does not set this value, but the next line uses all four
             * values to normalize the row. The flyer camera at the start of a race gives a matrix without initial
             * values, thus the row can be too short. The release sets the value to 0.
             */
#ifdef VERSION_RELEASE
            matrix->row[0].w = 0.0f;
#endif
            Vec_Normalize(&matrix->row[0], &matrix->row[0]);
        }
        Vec_Cross(&matrix->row[1], &matrix->row[2], &matrix->row[0]);
    }
}

void Camera_SetFieldOfView(Camera *camera, s32 update, f32 fov)
{
    Camera *c;

    if (!camera) {
        c = gpCurrentCamera;
    } else {
        c = camera;
    }
    c->fov = fov;
    c->tanHalfFov = tanf(0.5f * fov);
    c->invTanHalfFov = 1.0f / c->tanHalfFov;
    if (update) {
        Camera_UpdateTransformInfo(c);
    }
}

f32 Camera_ComputeFieldOfViewByObjectReference(f32 fov, f32 size, f32 distance)
{
    /*
     * BUG (release and prototype): The result must be 2 times the arctangent, not 0.5 times. When a camera zone with
     * zoom starts, the field of view is thus one quarter of the value in the track data. The replay picture is zoomed
     * in much too far.
     */
    return 0.5f * float_Atan(size * tanf(0.5f * fov) / distance);
}

void Camera_SetViewport(f32 x, f32 y, f32 w, f32 h, Camera *camera, s32 update)
{
    Camera *c;

    if (!camera) {
        c = gpCurrentCamera;
    } else {
        c = camera;
    }
    c->viewW = w;
    c->viewH = h;
    c->halfViewW = 0.5f * w;
    c->halfViewH = 0.5f * h;
    c->scaledViewW = c->viewW * c->pixelScaleX;
    c->scaledViewH = c->viewH * c->pixelScaleY;
    c->scaledHalfViewW = c->halfViewW * c->pixelScaleX;
    c->scaledHalfViewH = c->halfViewH * c->pixelScaleY;
    c->viewX = x;
    c->viewY = y;
    c->scaledViewX = x * c->pixelScaleX;
    c->scaledViewY = y * c->pixelScaleY;
    camera->viewRatio = c->viewW / c->viewH;
    camera->scaledViewRatio = camera->viewRatio * camera->pixelRatio;
    c->centerX = c->scaledViewX + (2048.0f - c->halfFrameW + c->scaledHalfViewW);
    c->centerY = c->scaledViewY + (2048.0f - c->halfFrameH + c->scaledHalfViewH);
    if (update) {
        Camera_UpdateTransformInfo(c);
    }
}

void Camera_SetAspectRatio(Camera *camera, s32 update, f32 x, f32 y)
{
    if (!camera) {
        camera = gpCurrentCamera;
    }
    camera->aspectX = x;
    camera->aspectY = y;
    camera->invAspectX = 1.0f / x;
    camera->invAspectY = 1.0f / y;
    if (update) {
        Camera_UpdateTransformInfo(camera);
    }
}

void Camera_SetFrameBuffer(Camera *camera, s32 update, f32 w, f32 h, f32 scaleX, f32 scaleY)
{
    if (!camera) {
        camera = gpCurrentCamera;
    }
    camera->frameW = w;
    camera->halfFrameW = 0.5f * w;
    camera->frameH = h;
    camera->halfFrameH = 0.5f * h;
    camera->pixelScaleX = scaleX;
    camera->pixelScaleY = scaleY;
    camera->pixelRatio = scaleX / scaleY;
    camera->invPixelRatio = scaleY / scaleX;
    camera->frameRatio = w / h;
    if (update) {
        Camera_UpdateTransformInfo(camera);
    }
}

void Camera_ClearViewport(Camera *camera)
{
    Vec4 corners[2];
    Vec4 color;
    Camera *c;

    if (!camera) {
        camera = gpCurrentCamera;
    }
    c = camera;
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    DS_SetScissor(c->viewX, c->viewX + c->viewW - 1.0f, c->viewY / 2.0f,
                  c->viewY / 2.0f + c->halfViewH - 1.0f);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    PR_vSetCurrentViewportFromCamera(c);
    DS_SetPrimMode(0);
    DS_SetTest(0x3180A);
    DS_vAddChangingStates();
    DS_FlushStates();
    color.x = 0.0f;
    color.y = 0.0f;
    color.z = 0.0f;
    color.w = 1.0f;
    corners[0].x = 0.0f;
    corners[0].y = 0.0f;
    corners[0].z = 0.0f;
    corners[0].w = 1.0f;
    corners[1].x = 1.0f;
    corners[1].y = 1.0f;
    corners[1].z = 0.0f;
    corners[1].w = 1.0f;
    PR_SetColor(&color);
    PR_vAddPrimsToDisplayList(6, corners, NULL, NULL, 2);
    DS_SetTest(0x5180A);
    DS_vAddChangingStates();
    DS_FlushStates();
}

f32 Camera_GetVectorDistanceAlongZAxis(Camera *camera, Vec4 *point)
{
    Vec4 v;

    if (!camera) {
        camera = gpCurrentCamera;
    }
    Vec_MulOffset(&v, &camera->world.row[2], &camera->world.row[3], point);
    return v.x + v.y + v.z;
}

void Camera_UpdateClippingPlanesWithScaleFactor(Camera *camera, Vec4 *invScale)
{
    Vec4 planes[6];
    Vec4 nearPoint;
    Mat44 inverse;
    Mat44 toObject;
    Mat44 rotation;

    if (!invScale) {
        Mat_InvertAndLoad(&inverse, &camera->object);
    } else {
        Mat_InvertScaledAndLoad(&inverse, &camera->object, invScale);
    }
    Mat_Load(&camera->world);
    Mat_MulLoaded(&toObject, &inverse);
    nearPoint.x = 0.0f;
    nearPoint.y = 0.0f;
    nearPoint.z = camera->nearZ;
    nearPoint.w = 1.0f;
    Mat_Load(&toObject);
    Vec_TransformLoaded(&camera->points[0], &nearPoint);
    ClearQuad(&camera->points[1]);
    CopyQuad(&camera->points[5], &toObject.row[3]);
    CopyQuad(&camera->points[4], &toObject.row[3]);
    CopyQuad(&camera->points[3], &toObject.row[3]);
    CopyQuad(&camera->points[2], &toObject.row[3]);
    planes[0].x = 0.0f;
    planes[0].y = 0.0f;
    planes[0].z = 1.0f;
    planes[0].w = 1.0f;
    ClearQuad(&planes[1]);
    planes[3].x = 0.0f;
    planes[3].y = -camera->doubleY.cos;
    planes[3].z = camera->doubleY.sin;
    planes[3].w = 1.0f;
    planes[2].x = 0.0f;
    planes[2].y = camera->doubleY.cos;
    planes[2].z = camera->doubleY.sin;
    planes[2].w = 1.0f;
    planes[5].x = -camera->doubleX.cos;
    planes[5].y = 0.0f;
    planes[5].z = camera->doubleX.sin;
    planes[5].w = 1.0f;
    planes[4].x = camera->doubleX.cos;
    planes[4].y = 0.0f;
    planes[4].z = camera->doubleX.sin;
    planes[4].w = 1.0f;
    if (!invScale) {
        Mat_Load(&toObject);
        Vec_RotateSixLoaded(camera->planes, planes);
    } else {
        mat44flt_Transpose33Into((f32(*)[4]) & camera->object, (f32(*)[4]) & rotation);
        Mat_Load(&camera->world);
        Mat_MulLoaded(&rotation, &rotation);
        Mat_Load(&rotation);
        Vec_RotateSixLoaded(camera->planes, planes);
    }
}

void Camera_UpdateFilter(Camera *camera, f32 dt)
{
    Mat_Copy(&camera->world, &camera->matrix);
}

GLOBAL(Camera *gpCurrentCamera);
