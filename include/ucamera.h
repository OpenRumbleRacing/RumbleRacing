/*
 * This file declares the camera structure and the functions of UCamera.c. The structure
 * contains the matrices, the viewport, the field of view and the clip planes of a camera.
 * The file also declares the camera actor and the data that all camera behaviors have.
 */

#ifndef UCAMERA_H
#define UCAMERA_H
#include "types.h"
#include "vu0.h"
#include "ukernel.h"

typedef struct {
    f32 sin;
    f32 cos;
} CameraAngle;

typedef struct Camera {
    Mat44 toScreen;
    Mat44 toView;
    Mat44 toClip;
    Mat44 toGSClip;
    Mat44 toWClip;
    Mat44 worldToScreen;
    Mat44 worldToView;
    Mat44 worldToClip;
    Mat44 worldToGSClip;
    Mat44 worldToWClip;
    Mat44 screenProjection;
    Mat44 world;
    Mat44 clipProjection;
    Mat44 gsClipProjection;
    Mat44 wClipProjection;
    Mat44 object;
    u8    unk_400[0x20];
    f32   centerX;
    f32   centerY;
    f32   viewW;
    f32   viewH;
    f32   scaledViewW;
    f32   scaledViewH;
    f32   viewX;
    f32   viewY;
    f32   scaledViewX;
    f32   scaledViewY;
    f32   halfViewW;
    f32   halfViewH;
    f32   scaledHalfViewW;
    f32   scaledHalfViewH;
    f32   viewRatio;
    f32   scaledViewRatio;
    f32   aspect;
    f32   invAspect;
    f32   distance;
    f32   fov;
    f32   tanHalfFov;
    f32   invTanHalfFov;
    f32   aspectX;
    f32   aspectY;
    f32   invAspectX;
    f32   invAspectY;
    f32   frameW;
    f32   frameH;
    f32   pixelScaleX;
    f32   pixelScaleY;
    f32   pixelRatio;
    f32   invPixelRatio;
    f32   halfFrameW;
    f32   halfFrameH;
    f32   frameRatio;
    f32   nearZ;
    f32   farZ;
#ifdef VERSION_RELEASE
    f32   unk_4B4;
#endif
    f32   tanX;
    f32   tanY;
    CameraAngle angleX;
    CameraAngle angleY;
    CameraAngle doubleX;
    CameraAngle doubleY;
    CameraAngle gsX;
    CameraAngle gsY;
#ifndef VERSION_RELEASE
    u8    unk_4EC[4];
#endif
    Vec4  planes[6];
    Vec4  points[6];
    f32   heading;
    s32   mipL;
    f32   mipK;
    struct TrkPoly *terrain;
    Vec4  normal;
    f32   ground;
    struct CameraActor *actor;
    s32   player;
    u8    unk_5DC[4];
    Mat44 matrix;
    Vec4  unk_620;
    u8    unk_630[0x20];
    s32   unk_650;
    u8    unk_654[0xC];
} Camera;
ASSERT_SIZE(Camera, 0x660);

#ifdef VERSION_RELEASE
#define CAMERA_MATRIX world
#else
#define CAMERA_MATRIX matrix
#endif

typedef struct CameraActor {
    ACTOR_FIELDS
    Camera *camera;
    Actor  *touching;
    u8      unk_F4[0xC];
} CameraActor;
ASSERT_SIZE(CameraActor, 0x100);

struct CameraAI;
typedef void (*CameraAISimulateFunc)(struct CameraAI *ai, s32 player, f32 dt);
typedef void (*CameraAIInitFunc)(struct CameraAI *ai, s32 player);
typedef s32  (*CameraAIMatrixFunc)(struct CameraAI *ai, s32 player, Mat44 *matrix);

#ifdef VERSION_RELEASE
#define CAMERA_AI_NEW_FIELD f32 fenceTimer;
#else
#define CAMERA_AI_NEW_FIELD
#endif

#define CAMERA_AI_FIELDS \
    Camera *camera;           \
    f32     ground;           \
    u8      unk_08[4]; \
    f32     fov;              \
    f32     blurX;            \
    f32     currentBlurX;     \
    f32     blurZ;            \
    f32     currentBlurZ;     \
    CameraAISimulateFunc simulate;    \
    CameraAIInitFunc     init;        \
    u8      unk_28[8]; \
    Vec4    velocity;         \
    s32     target;           \
    s32     flags;            \
    CameraAIMatrixFunc getMatrix;     \
    f32     ceiling;          \
    s32     unk_50; \
    u8      unk_54[0x2C]; \
    CAMERA_AI_NEW_FIELD

typedef struct CameraAI {
    CAMERA_AI_FIELDS
} CameraAI;
#ifdef VERSION_RELEASE
ASSERT_SIZE(CameraAI, 0x90);
#else
ASSERT_SIZE(CameraAI, 0x80);
#endif

CameraAI *AICamera_GetAICamera(s32 player);
void Camera_SetFieldOfView(Camera *camera, s32 update, f32 fov);
void Camera_SetupTransformation(Camera *camera, Mat44 *object);
void Camera_SetTransformationMatrix(Camera *camera, Mat44 *object);
void Camera_SetupTransformation_ToView(Camera *camera);
void Camera_SetupTransformation_ToScreen(Camera *camera);
void Camera_SetupTransformation_ToScreenToClip(Camera *camera);
void Camera_UpdateClippingPlanesWithScaleFactor(Camera *camera, Vec4 *invScale);
void Camera_UpdateFilter(Camera *camera, f32 dt);
void Camera_UpdateTransformInfo(Camera *camera);
typedef struct {
    u32 x;
    u32 y;
    s32 z;
    f32 q;
    s32 clipped;
} ScreenPoint;

typedef struct {
    f32 x;
    f32 y;
    f32 z;
    f32 q;
    s32 clipped;
} ScreenPointF;

s32 Camera_ProjectPointToScreenList(Camera *camera, Vec4 *points, ScreenPoint *out, s32 count, f32 bias);
s32 Camera_ProjectPointToScreenFloat(Camera *camera, Vec4 *point, ScreenPointF *out);
void Camera_SetupTransformation(Camera *camera, Mat44 *object);
void Camera_UpdateClippingPlanesWithScaleFactor(Camera *camera, Vec4 *invScale);
void Camera_SetPositionF(Camera *camera, Vec4 *position, s32 update);
void Camera_SetYawPitchRollF(Camera *camera, s32 update, f32 yaw, f32 pitch, f32 roll);
void CameraDummyTarget_Set(s32 player, void *actor, f32 time);
void PlayerAICameraList_SetupPlayerLists(void);
void ReplayAICameraList_SetupLists(void);
void AICamera_AddBlur(s32 player);
void AICamera_Update(f32 dt);
void AICamera_InitModule(void);
void AICamera_CloseModule(void);
u8 AICamera_DrawCar(s32 camera, void *vehicle);
void Replay_SetReplayMode(s32 player, s32 on);
void CameraAI_SelectFinishLineCamera(s32 camera);
void AICamera_PostLoad(void);
Camera *Camera_Create(s32 player);
void Camera_Free(void *camera);
void Camera_SetPosition(Camera *camera, Vec4 *position, s32 update);
void Camera_LookAtTarget(Vec4 *from, Vec4 *target, Mat44 *matrix);
f32 Camera_ComputeFieldOfViewByObjectReference(f32 fov, f32 size, f32 distance);
void Camera_SetFrameBuffer(Camera *camera, s32 update, f32 w, f32 h, f32 scaleX, f32 scaleY);
void Camera_ClearViewport(Camera *camera);
f32 Camera_GetVectorDistanceAlongZAxis(Camera *camera, Vec4 *point);

#endif
