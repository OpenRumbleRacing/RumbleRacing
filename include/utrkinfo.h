/*
 * This file declares the functions that give data about the track. Other modules use them to
 * find the ground, the fences, the nearest point on the track curve and the light at a position.
 * The file also declares the functions that control and draw the sky.
 */

#ifndef UTRKINFO_H
#define UTRKINFO_H
#include "types.h"

#include "ures.h"
#include "utrkpoly.h"
#include "uviewprt.h"
#include "vu0.h"
#include "ulightenv.h"

struct Camera;
struct Object;

typedef struct {
    f32       distances[8];
    Vec4      normal;
    TrkFence *fence;
    f32       above;
    f32       below;
    s32       unk_3C;
} TrkFenceHit;
ASSERT_SIZE(TrkFenceHit, 0x40);

#define MAX_FENCE_HITS 8

#define NO_GROUND -65536.0f

void      TrkInfo_InitModule(void);
void      TrkInfo_CloseModule(void);
void      TrkInfo_DownloadTrack(Resource *res);
void      TrkInfo_DownloadTrackMesh(Resource *res);
void     *TrkInfo_ReturnTrackMesh(void);
u8       *TrkInfo_GetVisibilityTable(s32 zone);

void      TrkInfo_ComputeTrackSkyCenter(void);
void      TrkInfo_UpdateAnimationCounter(s32 ticks);
void      TrkInfo_SetLowerSkyLayerTranslucencyLevel(f32 level);
void      TrkInfo_ManageSetSkyLayersAdditionalRotation(void);
void      TrkInfo_SetSkyLayersAdditionalRotationSpeed(f32 speed);
void      TrkInfo_DisplayPanorama(VM_Viewport *viewport, struct Camera *camera);
void      TrkInfo_DrawLightGlows(TK_TrackVisibility *visibility);

void      TrkInfo_InitLightingEnv(LightingEnv *env);
void      TrkInfo_ComputeLightingEnvironment(struct Object *object, TrkPoly *poly, TrkPoly **others);
void      TrkInfo_FreezeLightingEnvironment(struct Object *object);

s32       TrkInfo_GetGridInfo(TrkCell **cells, s32 unused, Vec4 *position, f32 radius);
#ifdef VERSION_RELEASE
f32       TrkInfo_GetTerrainInfoFunc(TrkPoly **poly, Vec4 *position, Vec4 *normal);
f32       TrkInfo_GetFloorElevationFunc(TrkPoly **poly, Vec4 *position, s32 mode);
TrkFence *TrkInfo_CollideWithFenceFunc(Vec4 *from, Vec4 *to, Vec4 *normal);
s32       TrkInfo_CollideWithMultipleFencesFunc(Vec4 *from, Vec4 *to, TrkFence **hits, Vec4 *normals);
s32       TrkInfo_CollideBBoxWithFencesFunc(Mat44 *matrix, Vec4 *offset, Vec4 *size, TrkFenceHit *hits);
#define TrkInfo_GetTerrainInfoFunc(poly, position, normal, file, line) (TrkInfo_GetTerrainInfoFunc)(poly, position, normal)
#define TrkInfo_GetFloorElevationFunc(poly, position, mode, id, file, line) \
    (TrkInfo_GetFloorElevationFunc)(poly, position, mode)
#define TrkInfo_CollideWithFenceFunc(from, to, normal, file, line) (TrkInfo_CollideWithFenceFunc)(from, to, normal)
#define TrkInfo_CollideBBoxWithFencesFunc(matrix, offset, size, hits, file, line) \
    (TrkInfo_CollideBBoxWithFencesFunc)(matrix, offset, size, hits)
#else
f32       TrkInfo_GetTerrainInfoFunc(TrkPoly **poly, Vec4 *position, Vec4 *normal, const char *file, s32 line);
f32       TrkInfo_GetFloorElevationFunc(TrkPoly **poly, Vec4 *position, s32 mode, s32 id, const char *file, s32 line);
TrkFence *TrkInfo_CollideWithFenceFunc(Vec4 *from, Vec4 *to, Vec4 *normal, const char *file, s32 line);
s32       TrkInfo_CollideBBoxWithFencesFunc(Mat44 *matrix, Vec4 *offset, Vec4 *size, TrkFenceHit *hits,
                                            const char *file, s32 line);
#endif
s32       TrkInfo_IsPointOutOfWorld(Vec4 *position);

s32       TrkInfo_FindIndexClosestPoint(Vec4 *position);
s32       TrkInfo_FindIndexClosestPointAndSegment(Vec4 *position, s32 *segment);
s32       TrkInfo_FindClosestSegmentIndex(Vec4 *position);
s32       TrkInfo_FindNbPointsOnCurve(void);
s32       TrkInfo_CurvePos(s32 index, Vec4 *position);

#endif
