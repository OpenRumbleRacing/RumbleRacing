/*
 * This file declares the viewports of UViewPrt.c. The structure of a viewport contains its
 * camera, its visible track sections, its actors and its objects. The viewport manager keeps
 * two viewports and a pointer to the current one. Short inline functions give the index and
 * the camera of the current viewport.
 */

#ifndef UVIEWPRT_H
#define UVIEWPRT_H
#include "types.h"

struct Camera;

typedef struct {
    f32 depth;
    u8  flags;
} TK_VisEntry;

#define TK_SELECTED 1
#define TK_IN_VIEW  2
#define TK_CLIPPED  4
#ifdef VERSION_RELEASE
#define TK_TOO_FAR  8
#endif

enum {
    TK_BATCH_DRAW,
    TK_BATCH_DRAW_CLIP,
    TK_BATCH_DRAW_LAYER,
    TK_BATCH_DRAW_LAYER_CLIP,
    TK_BATCH_ENV_MAP,
    TK_BATCH_ENV_MAP_CLIP,
    TK_BATCHES
};

typedef struct TK_TrackVisibility {
    TK_VisEntry entries[251];
    struct DS_Batch   *batches[2][TK_BATCHES];
    struct DS_Batch   *restoreBatch;
    s32         count;
    s32         bufferIndex;
} TK_TrackVisibility;

typedef struct {
    struct Camera *camera;
    TK_TrackVisibility visibility;
    s32 numActors;
    struct Actor *actors[300];
    s32 numObjects;
    s32 displayListOffset;
    void *objects[300];
    f32 lodDistances[3];
    f32 invLodDistance;
    s32 index;
    f32 maxDistance2;
} VM_Viewport;

typedef struct {
    void        *trackObject;
    VM_Viewport *spCurrent;
    VM_Viewport  viewports[2];
    s32          numUsed;
    s32          numDisplayLists;
    s32          firstDisplayList;
} VM_ViewportMgr;
ASSERT_SIZE(VM_ViewportMgr, 0x234C);

extern VM_ViewportMgr *VM_gspCurrentViewportMgr;

void VM_vSetCurrentViewport(s32 index);
void VM_vSetNumberOfUsedViewports(s32 count);

static inline s32 VM_GetCurrentIndex(void)
{
    return VM_gspCurrentViewportMgr->spCurrent->index;
}

static inline void *VM_GetCurrentCamera(void)
{
    return VM_gspCurrentViewportMgr->spCurrent->camera;
}

#endif
