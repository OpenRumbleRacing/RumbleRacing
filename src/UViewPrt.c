/*
 * This file controls the viewports, one for each player on the screen. It attaches a camera
 * to each viewport and finds the track sections that the camera can see. It makes the lists
 * of the actors and the objects that are visible in each viewport. Then it selects a level
 * of detail for each object, and adds the objects and their shadows to the display list. It
 * also puts the actors in the collision lists and updates the sounds that move with them.
 */

#include "uviewprt.h"

VM_ViewportMgr *VM_gspCurrentViewportMgr;

#include "ukernel.h"
#include "uobject.h"
#include "ucamera.h"
#include "utrkinfo.h"
#include "vu0extra.h"
#include "usimpleshad.h"
#include "utrkvis.h"
#ifdef VERSION_RELEASE
#include "lllist.h"
#endif

#define VM_MAX_OBJECTS 300

extern u8 gSkipSecondViewPort;
extern u8 gDrawingMirror[2];
#ifdef VERSION_RELEASE
extern u32 gCpuLoadMonitoring[20];
#endif
extern char gMissionName[0x40];
extern char (*gSpecialInfoBuffer)[80];
extern s32 gSpecialInfoBufferLineNumber;

void TK_vSetTrackVisibilityClipping(TK_TrackVisibility *vis, Camera *camera, void *trackObject,
                                    f32 maxDistance2);
void **HashCol_CleanCollisionList(void);
s32 UAudio_AddTravelSound(u16 sound, Vec4 *position, f32 a, f32 b);
void UAudio_ChangeTravelSound(Vec4 *position, s32 handle, f32 a, f32 b);
void ActStat_RenderActorOnSegment(s32 segment);
void ActStat_RenderActorInZone(Vec4 *position);
void Object_vAddObjectAloneToDisplayList(Object *object, Camera *camera);
int sprintf(char *out, const char *fmt, ...);
void ExceptionAlert(void);

STATIC void VM_vInitViewports(void)
{
    s32 i;

    for (i = 0; i < VM_gspCurrentViewportMgr->numUsed; i++) {
        VM_Viewport *vp = &VM_gspCurrentViewportMgr->viewports[i];

        vp->index = i;
        vp->camera = NULL;
        vp->maxDistance2 = 0.0f;
        TK_vInitTrackVisibility(&vp->visibility);
    }
}

STATIC void VM_vShutViewportTrackVisibilities(void)
{
    s32 i;

    for (i = 0; i < VM_gspCurrentViewportMgr->numUsed; i++) {
        TK_vShutTrackVisibility(&VM_gspCurrentViewportMgr->viewports[i].visibility);
    }
}

void VM_vInitModule(s32 count, s32 numDisplayLists, s32 firstDisplayList)
{
    s32 i;

    VM_vSetNumberOfUsedViewports(count);
    VM_gspCurrentViewportMgr->numDisplayLists = numDisplayLists;
    VM_gspCurrentViewportMgr->firstDisplayList = firstDisplayList;
    for (i = 0; i < VM_gspCurrentViewportMgr->numUsed; i++) {
        VM_gspCurrentViewportMgr->viewports[i].displayListOffset = firstDisplayList;
        firstDisplayList += numDisplayLists;
    }
    VM_vInitViewports();
    VM_vSetCurrentViewport(0);
}

void VM_vCloseModule(void)
{
    VM_vShutViewportTrackVisibilities();
}

void VM_vSetCurrentBuffer(s32 index)
{
    s32 i;

    for (i = 0; i < VM_gspCurrentViewportMgr->numUsed; i++) {
        TK_vSetCurrentBuffer(&VM_gspCurrentViewportMgr->viewports[i].visibility, index);
    }
}

void VM_vSetCurrentViewport(s32 index)
{
    VM_gspCurrentViewportMgr->spCurrent = &VM_gspCurrentViewportMgr->viewports[index];
}

void VM_vSetNumberOfUsedViewports(s32 count)
{
    VM_gspCurrentViewportMgr->numUsed = count;
}

void VM_vPrepareViewportMgr(void)
{
    s32 i;

    for (i = 0; i < VM_gspCurrentViewportMgr->numUsed; i++) {
        VM_Viewport *vp = &VM_gspCurrentViewportMgr->viewports[i];

        vp->numActors = 0;
        vp->numObjects = 0;
    }
}

void VM_vAddAllActorsToAllViewportsRenderList(Actor *actor)
{
    s32 count;
    s32 section;
    VM_Viewport *viewports;
    void **lists;
    u32 index;
    f32 nearest;
    f32 distance;
    s32 n;
    VM_Viewport *vp;
    Vec4 squares;

    count = VM_gspCurrentViewportMgr->numUsed;
    if (gSkipSecondViewPort) {
        count = 1;
    }
    viewports = VM_gspCurrentViewportMgr->viewports;
    lists = HashCol_CleanCollisionList();
    nearest = 1600.0f;
    for (; actor; actor = actor->next) {
        if (actor->id > 0) {
            /*
             * FIXED BUG (prototype only): The prototype reads the section only for actors without
             * ACTOR_FLAG_NOT_LISTED. An actor with the flag uses the section of an earlier actor in the list. The
             * game can then hide a visible actor, draw a hidden one, or start its sound incorrectly. The release
             * reads the section for each actor.
             */
            if (!(actor->flags & ACTOR_FLAG_NOT_LISTED)) {
                Actor *first;

                index = (u32)actor->terrain->segment >> 2;
                first = lists[index];
                lists[index] = actor;
                actor->nextCollider = first;
#ifndef VERSION_RELEASE
                section = actor->terrain->section;
#endif
            }
#ifdef VERSION_RELEASE
            section = actor->terrain->section;
#endif
            for (vp = viewports, n = count; n > 0; n--, vp++) {
                u8 flags = vp->visibility.entries[section].flags;

                if (flags & TK_SELECTED) {
                    if (actor->travelSound) {
                        Vec_SquareDifference(&squares, &actor->position, &vp->camera->world.row[3]);
                        distance = squares.x + squares.y + squares.z;
                        if (distance < nearest) {
                            nearest = distance;
                        }
                    }
                }
#ifdef VERSION_RELEASE
                if (((flags & TK_IN_VIEW) && !(flags & TK_TOO_FAR)) || (actor->flags & ACTOR_FLAG_ALWAYS_DRAWN)) {
#else
                if ((flags & TK_IN_VIEW) || (actor->flags & ACTOR_FLAG_ALWAYS_DRAWN)) {
#endif
                    vp->actors[vp->numActors] = actor;
                    vp->numActors++;
                }
            }
            if (nearest < 1600.0f) {
                if (!(actor->flags & ACTOR_FLAG_SOUND)) {
                    actor->soundID = (s8)UAudio_AddTravelSound((u16)actor->travelSound, &actor->position, 1.0f, 1.0f);
                    if (actor->soundID >= 0) {
                        actor->flags |= ACTOR_FLAG_SOUND;
                    }
                } else {
                    UAudio_ChangeTravelSound(&actor->position, actor->soundID, 1.0f, 1.0f);
                }
                nearest = 1600.0f;
            } else if (actor->travelSound && (actor->flags & ACTOR_FLAG_SOUND)) {
                UAudio_DelTravelSound(actor->soundID);
                actor->flags &= ~ACTOR_FLAG_SOUND;
                actor->soundID = -1;
            }
        }
    }
}

void VM_vAddCurrentViewportObjectsToViewportObjectsList(void)
{
    s32 i;
    VM_Viewport *vp;
    TK_VisEntry *entry;
    s32 count;

    vp = VM_gspCurrentViewportMgr->spCurrent;
    for (i = 0; i < vp->numActors; i++) {
        vp->actors[i]->cmd(ACTOR_CMD_RENDER, vp->actors[i], NULL, NULL);
    }
    count = vp->visibility.count;
    entry = vp->visibility.entries;
    for (i = 0; i < count; i++) {
        if (entry->flags & TK_SELECTED) {
            ActStat_RenderActorOnSegment(i);
        }
        entry++;
    }
    ActStat_RenderActorInZone(&vp->camera->world.row[3]);
}

void VM_vAddCurrentViewportObjectsToDisplayList(void)
{
    Camera *camera;
    Object **p;
    Object **end;
    s32 n;
    Object **out;
    s32 shadows;
    VM_Viewport *vp;
    Object *object;
    Vec4 center;

    vp = VM_gspCurrentViewportMgr->spCurrent;
    camera = vp->camera;
    n = vp->numObjects;
    end = (Object **)vp->objects;
    p = end;
    shadows = !gDrawingMirror[vp->index];
    for (; n > 0; n--, p++) {
        object = *p;
        if (shadows && (object->flags & OBJECT_SHADOW)) {
            *end++ = object;
        }
        Object_vAddObjectAloneToDisplayList(object, camera);
    }
    if (shadows) {
        out = (Object **)vp->objects;
        for (p = out; p < end; p++) {
            object = *p;
            if (object->flags & OBJECT_SIMPLE_SHADOW) {
                if (object->shadowBuffer) {
                    Mat_Load(&object->matrix);
                    Vec_TransformLoaded(&center, object->model->lods[0]->lastSon->sphere);
                    Object_AddSimpleShadow(object, camera, &center,
                                           object->flags & OBJECT_MOVES ? SHADOW_MOVING : SHADOW_STILL);
                }
            } else {
                *out++ = object;
            }
        }
        for (p = (Object **)vp->objects; p < out; p++) {
            object = *p;
            if (object->model->altLods[0]) {
                SH_vBuildAndAddElementShadowToDisplayList(object->model->altLods[0]->sons[0], camera, &object->matrix,
                                                          object->ground);
            }
        }
    }
}

void VM_vSetCurrentViewportAssociatedCamera(Camera *camera)
{
    s32 i;
    VM_Viewport *vp;
#ifdef VERSION_RELEASE
    u32 load;
    f32 scale;
#endif
    f32 distance;
#ifdef VERSION_RELEASE
    f32 dmaLoad;
    f32 limit;
#endif

    VM_gspCurrentViewportMgr->spCurrent->camera = camera;
    vp = VM_gspCurrentViewportMgr->spCurrent;
    distance = 0.015f * vp->camera->distance;
#ifdef VERSION_RELEASE
    load = gCpuLoadMonitoring[0x13];
    if (load > 75) {
        if (load > 100) {
            load = 100;
        }
        scale = 1.0f - 0.024f * (f32)(load - 75);
    } else {
        scale = 1.0f;
    }
    dmaLoad = gTimingOfDMAtoVIF1.load;
    if (dmaLoad > 0.0f) {
        if (dmaLoad > 1.0f) {
            dmaLoad = 1.0f;
        }
        limit = 1.0f - 0.6f * dmaLoad;
        if (limit < scale) {
            scale = limit;
        }
    }
    distance *= scale;
#endif
    vp->lodDistances[0] = distance;
    vp->invLodDistance = 1.0f / distance;
    for (i = 1; i < 3; i++) {
        vp->lodDistances[i] = 2.0f * vp->lodDistances[i - 1];
    }
}

void VM_vSetViewportMgrAssociatedTrackObject(OL_Object *object)
{
    s32 i;

    VM_gspCurrentViewportMgr->trackObject = object;
    for (i = 0; i < VM_gspCurrentViewportMgr->numUsed; i++) {
        VM_gspCurrentViewportMgr->viewports[i].visibility.count = object->elements->header->numSons;
    }
}

void VM_vComputeAllViewportsTrackVisibility(void)
{
    s32 i;
    VM_Viewport *vp;
    TK_VisEntry *entry;
    s32 j;
    u8 *visible;
#ifndef VERSION_RELEASE
    s32 n;
    char lines[5][80];
#endif

    for (i = 0; i < VM_gspCurrentViewportMgr->numUsed; i++) {
        vp = &VM_gspCurrentViewportMgr->viewports[i];
        Camera_SetupTransformation(vp->camera, NULL);
#ifndef VERSION_RELEASE
        if (!vp->camera->terrain) {
            n = 0;
            sprintf(lines[n++], "No polyinfo in the camera\n");
            sprintf(lines[n++], "camera pos: %f %f %f\n", &vp->camera->world.row[0],
                    &vp->camera->world.row[1], &vp->camera->world.row[2]);
            sprintf(lines[n++], "Current track is %s\n", gMissionName);
            gSpecialInfoBuffer = lines;
            gSpecialInfoBufferLineNumber = n;
            ExceptionAlert();
        }
#endif
        TK_vClearTrackVisibility(&vp->visibility);
        visible = TrkInfo_GetVisibilityTable(vp->camera->terrain->section);
        entry = vp->visibility.entries;
        for (j = 0; j < vp->visibility.count; j++) {
            entry->flags = *visible;
            entry++;
            visible++;
        }
        TK_vSetTrackVisibilityClipping(&vp->visibility, vp->camera, VM_gspCurrentViewportMgr->trackObject,
                                       vp->maxDistance2);
    }
}

static inline s32 Viewport_ChooseLod(VM_Viewport *vp, Object *object)
{
    f32 *distances;
    f32 distance;
    f32 scale;

    scale = object->lodScale;
    distance = scale * Camera_GetVectorDistanceAlongZAxis(vp->camera, &object->matrix.row[3]);
    distances = vp->lodDistances;
    if (distance < distances[1]) {
        if (distance < distances[0]) {
            if (distance < 0.0f) {
                object->lodRatio = 0.0f;
            } else {
                object->lodRatio = distance * distances[3];
            }
            return 0;
        }
        return 1;
    }
    if (distance < distances[2]) {
        return 2;
    }
    return 3;
}

void VM_vAddObjectToCurrentViewportObjectsList(void *self, s32 lod)
{
    VM_Viewport *vp;
    Object *object;

    object = self;
    vp = VM_gspCurrentViewportMgr->spCurrent;
    if (vp->numObjects == VM_MAX_OBJECTS) {
        return;
    }
    if (!(object->flags & OBJECT_HAS_LODS)) {
        lod = 0;
    } else if (lod < 0) {
        lod = Viewport_ChooseLod(vp, object);
    }
    object->lod = lod;
    if (object->model->lods[lod]) {
        vp->objects[vp->numObjects] = object;
        vp->numObjects++;
    }
}

GLOBAL(u8 VM_gsViewportMgr[0x234C]);
