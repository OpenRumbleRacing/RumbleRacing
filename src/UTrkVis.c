/*
 * This file finds and draws the visible sections of the track. It compares the bounding sphere
 * of each selected section with the view frustum of the camera. When the graphics hardware has
 * too much work, the module removes the farthest sections. Then it adds the visible sections,
 * with their reflection layers, to the display list. The game and the front end use this
 * module for each viewport.
 */

#include "utrkvis.h"
#include "lllist.h"
#include "dsregs.h"

#ifdef VERSION_RELEASE
extern u32 gCpuLoadMonitoring[20];
#endif

s32 OL_eTestElementBoundingSphereWithViewingFrustumRatio(OL_Element *element, Camera *camera, f32 *depth,
                                                         u8 frustum, f32 ratio);

#ifdef __MWERKS__
static inline f32 Vec_SquaredDistance(const void *a, const void *b)
{
    register f32 r;

    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vsub.xyz vf10, vf10, vf9
        vmul.xyz vf10, vf10, vf10
        vaddy.x vf10, vf10, vf10y
        vaddz.x vf10, vf10, vf10z
        qmfc2 $8, vf10
        mtc1 $8, r
        .set reorder
    }
    return r;
}
#else
static inline f32 Vec_SquaredDistance(const void *a, const void *b)
{
    const f32 *p = a, *q = b;

    return (q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) + (q[2] - p[2]) * (q[2] - p[2]);
}
#endif

STATIC void TK_vBuildStateBatches(DS_Batch **batches, Camera *camera)
{
    DS_Batch *batch;
    f32 z;
    Mat44 a;
    Mat44 b;

    DS_ClearChanges();
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    TK_SetTex1(camera, TEX1_TRILINEAR);
    batches[TK_BATCH_DRAW]->poolMark = 0;
    batch = batches[TK_BATCH_DRAW];
    DS_RecordBatch(batch);

    DS_SetZMask(1);
    TK_SetNearerTransform(camera);
    TK_SetTex1(camera, 0);
    batches[TK_BATCH_DRAW_LAYER]->poolMark = 0;
    batch = batches[TK_BATCH_DRAW_LAYER];
    DS_RecordBatch(batch);

    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
    DS_EnableTransform(DS_TO_WCLIP, 1);
    Camera_UpdateClippingPlanesWithScaleFactor(camera, NULL);
    DS_vSetCameraClippingPlanes(camera);
#ifdef VERSION_RELEASE
    TK_SetTex1(camera, 0x160);
#else
    /*
     * PROBABLE FIXED BUG (prototype only): The prototype uses 0x1E0 here, which sets the texture filter MMIN to 7.
     * The GS defines only the values 0 to 5. This applies to the track sections that the game clips. The release uses
     * 0x160, the same filter as for the other sections.
     */
    TK_SetTex1(camera, 0x1E0);
#endif
    batches[TK_BATCH_DRAW_CLIP]->poolMark = 0;
    batch = batches[TK_BATCH_DRAW_CLIP];
    DS_RecordBatch(batch);

    DS_SetZMask(1);
    TK_SetNearerTransform(camera);
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
    DS_EnableTransform(DS_TO_WCLIP, 1);
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_CLIP_PLANES;
    TK_SetTex1(camera, 0);
    batches[TK_BATCH_DRAW_LAYER_CLIP]->poolMark = 0;
    batch = batches[TK_BATCH_DRAW_LAYER_CLIP];
    DS_RecordBatch(batch);

    OL_vBuildElementEnvironmentMappingMatrices(NULL, camera, NULL, 0, &a, &b);
    DS_SetTransform(DS_ENV_MAP_FIRST, &a);
    DS_EnableTransform(DS_ENV_MAP_FIRST, 1);
    DS_SetTransform(DS_ENV_MAP_SECOND, &b);
    DS_EnableTransform(DS_ENV_MAP_SECOND, 1);
    TK_SetTex1(camera, TEX1_BILINEAR);
    batches[TK_BATCH_ENV_MAP]->poolMark = 0;
    batch = batches[TK_BATCH_ENV_MAP];
    DS_RecordBatch(batch);

    DS_SetTransform(DS_TO_GS_CLIP, &camera->toGSClip);
    DS_EnableTransform(DS_TO_GS_CLIP, 1);
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_TRANSFORM(DS_ENV_MAP_FIRST);
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_TRANSFORM(DS_ENV_MAP_SECOND);
    TK_SetTex1(camera, TEX1_BILINEAR);
    batches[TK_BATCH_ENV_MAP_CLIP]->poolMark = 0;
    batch = batches[TK_BATCH_ENV_MAP_CLIP];
    DS_RecordBatch(batch);
}

void TK_vInitTrackVisibility(TK_TrackVisibility *vis)
{
    s32 i;
    DS_Batch *batch;
    DS_Batch **batches;

    for (i = 0; i < 2; i++) {
        batches = vis->batches[i];
        batches[0] = DS_spGetUnusedBatchFromPool();
        batches[1] = DS_spGetUnusedBatchFromPool();
        batches[2] = DS_spGetUnusedBatchFromPool();
        batches[3] = DS_spGetUnusedBatchFromPool();
        batches[4] = DS_spGetUnusedBatchFromPool();
        batches[5] = DS_spGetUnusedBatchFromPool();
    }
    vis->restoreBatch = DS_spGetUnusedBatchFromPool();
    DS_ClearChanges();
    DS_SetZMask(0);
    vis->restoreBatch->poolMark = 0;
    batch = vis->restoreBatch;
    DS_RecordBatch(batch);
    TK_vSetCurrentBuffer(vis, 0);
}

void TK_vShutTrackVisibility(TK_TrackVisibility *vis)
{
    s32 i;

    for (i = 0; i < 2; i++) {
        DS_ReleaseBatch(vis->batches[i][0]);
        DS_ReleaseBatch(vis->batches[i][1]);
        DS_ReleaseBatch(vis->batches[i][2]);
        DS_ReleaseBatch(vis->batches[i][3]);
        DS_ReleaseBatch(vis->batches[i][4]);
        DS_ReleaseBatch(vis->batches[i][5]);
    }
    DS_ReleaseBatch(vis->restoreBatch);
}

void TK_vSetCurrentBuffer(TK_TrackVisibility *vis, s32 index)
{
    vis->bufferIndex = index;
}

void TK_vClearTrackVisibility(TK_TrackVisibility *vis)
{
    s32 i;

    for (i = 0; i < vis->count; i++) {
        vis->entries[i].flags = 0;
    }
}

void TK_vSetTrackVisibilityClipping(TK_TrackVisibility *vis, Camera *camera, OL_Object *track, f32 maxDistance2)
{
    s32 i;
    s32 numVisible;
    OL_Element *root;
    OL_Element *son;
    f32 maxDepth;
    f32 sumDepth;
    f32 limit;
    f32 depth;
    s32 clip;
    s32 flags;
#ifdef VERSION_RELEASE
    f32 load;
    u32 cpuLoad;
    f32 overload;
    f32 farLimit;
#endif

    root = track->elements;
    maxDepth = 0.0f;
    numVisible = 0;
    sumDepth = maxDepth;
    for (i = 0; i < vis->count; i++) {
        if (vis->entries[i].flags == TK_SELECTED) {
            son = root->sons[i];
            if (maxDistance2 == 0.0f || Vec_SquaredDistance(son, &camera->world.row[3]) <= maxDistance2) {
                clip = OL_eTestElementBoundingSphereWithViewingFrustumRatio(son, camera, &depth, 0, 1.0f);
                depth += son->header->radius;
                vis->entries[i].depth = depth;
                if ((u8)clip != OL_SPHERE_OUTSIDE) {
                    if (depth < 0.0f) {
                        depth = 0.0f;
                    }
                    if (depth > maxDepth) {
                        maxDepth = depth;
                    }
                    numVisible++;
                    sumDepth += depth;
                    switch ((u8)clip) {
                    case OL_SPHERE_INSIDE:
                        vis->entries[i].flags |= TK_IN_VIEW;
                        break;
                    case OL_SPHERE_NEAR:
                        vis->entries[i].flags |= TK_IN_VIEW | TK_CLIPPED;
                        break;
                    case OL_SPHERE_CLIPPED:
                        vis->entries[i].flags |= TK_IN_VIEW;
                        if ((u8)OL_eTestElementBoundingSphereWithViewingFrustumRatio(son, camera, NULL, 2, 1.0f) ==
                            OL_SPHERE_CLIPPED) {
                            vis->entries[i].flags |= TK_CLIPPED;
                        }
                        break;
                    }
                }
            }
        }
    }
#ifdef VERSION_RELEASE
    load = gTimingOfDMAtoVIF1.load;
    cpuLoad = gCpuLoadMonitoring[0x13];
    if (cpuLoad > 90) {
        if (cpuLoad > 100) {
            cpuLoad = 100;
        }
        overload = 0.05f * (f32)(cpuLoad - 90);
        if (overload > load) {
            load = overload;
        }
    }
    if (load > 0.0f) {
        limit = maxDepth - load * (maxDepth - sumDepth / numVisible);
        if (load < 0.25f) {
            farLimit = maxDepth;
        } else {
            load -= 0.25f;
            if (load > 0.75f) {
                load = 0.75f;
            }
            load *= 1.3333334f;
            farLimit = maxDepth * (1.0f - load) + limit * load;
        }
        if (farLimit < 50.0f) {
            farLimit = 50.0f;
        }
        if (limit < 40.0f) {
            limit = 40.0f;
        }
        for (i = 0; i < vis->count; i++) {
            flags = vis->entries[i].flags;
            if (flags & TK_IN_VIEW) {
                if (vis->entries[i].depth > farLimit) {
                    vis->entries[i].flags = flags & ~(TK_IN_VIEW | TK_CLIPPED);
                } else if (vis->entries[i].depth > limit) {
                    vis->entries[i].flags = flags | TK_TOO_FAR;
                }
            }
        }
    }
#else
    if (gTimingOfDMAtoVIF1.load > 0.0f) {
        limit = maxDepth - gTimingOfDMAtoVIF1.load * (maxDepth - sumDepth / numVisible);
        if (limit < 40.0f) {
            limit = 40.0f;
        }
        for (i = 0; i < vis->count; i++) {
            flags = vis->entries[i].flags;
            if (flags & TK_IN_VIEW) {
                if (vis->entries[i].depth > limit) {
                    vis->entries[i].flags = flags & ~(TK_IN_VIEW | TK_CLIPPED);
                }
            }
        }
    }
#endif
}

void TK_vAddVisibleTrackToDisplayList(TK_TrackVisibility *vis, Camera *camera, OL_Object *track)
{
    DS_Batch *envMapBatch;
    s32 j;
    s32 flags;
    s32 k;
    s32 numSons;
    OL_Element *son;
    OL_Element *group;
    DS_Batch *drawBatch;
    DS_Batch *layerBatch;
    DS_Batch **batches;
    s32 i;
    OL_Element *root;
    s32 numGroups;
    s32 sonFlags;
    OL_Element *section;
    Vec4 color;

    root = track->elements;
    batches = vis->batches[vis->bufferIndex];
    Camera_SetupTransformation(camera, NULL);
    TK_vBuildStateBatches(batches, camera);
    for (i = 0; i < vis->count; i++) {
#ifndef VERSION_RELEASE
        if (vis->entries[i].flags & TK_SELECTED) {
            CO_vIncrementCommandDataOBJCNT(0, 2);
        }
#endif
        if (vis->entries[i].flags & TK_IN_VIEW) {
            if (vis->entries[i].flags & TK_CLIPPED) {
                drawBatch = batches[TK_BATCH_DRAW_CLIP];
                layerBatch = batches[TK_BATCH_DRAW_LAYER_CLIP];
                envMapBatch = batches[TK_BATCH_ENV_MAP_CLIP];
                DS_SetNoClip(0);
#ifndef VERSION_RELEASE
                CO_vIncrementCommandDataOBJCNT(0, 1);
#endif
            } else {
                drawBatch = batches[TK_BATCH_DRAW];
                layerBatch = batches[TK_BATCH_DRAW_LAYER];
                envMapBatch = batches[TK_BATCH_ENV_MAP];
                DS_SetNoClip(1);
#ifndef VERSION_RELEASE
                CO_vIncrementCommandDataOBJCNT(0, 0);
#endif
            }
            DS_ClearChanges();
            section = root->sons[i];
            numGroups = section->header->numSons;
            group = section->sons[0];
            for (j = 0; j < numGroups; j++) {
                flags = group->header->flags;
                if (!(flags & OL_USE_CURRENT_LIST)) {
                    DL_vSetCurrentDisplayList(group->header->displayList);
                    DL_vSetDisplayListPosition(DL_SORTED, vis->entries[i].depth);
                }
                if (flags & 2) {
                    DL_AddBatch(layerBatch);
                } else {
                    DL_AddBatch(drawBatch);
                }
                DS_SetVuProgram(group->header->vuProgram);
                DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
                DS_vAddChangingStates();
                DS_FlushStates();
                if (group->header->dataWords) {
                    DL_vAddDataToDisplayList(group->data, group->header->dataWords >> 2);
                }
#ifndef VERSION_RELEASE
                OL_vUpdateCounters(group);
#endif
                numSons = group->header->numSons;
                if (numSons) {
                    son = group->sons[0];
                    for (k = 0; k < numSons; k++) {
                        DL_AddBatch(envMapBatch);
                        DS_SetVuProgram(VU_ENV_MAP);
                        TK_GetColor(son, &color, 1.0f);
                        DS_SetColor(&color);
                        sonFlags = son->header->flags;
                        if (sonFlags & 2) {
                            DS_SetUnk4FC(2.0f);
                        }
                        if (sonFlags & 4) {
                            DS_SetUnk4FC(-2.0f);
                        }
                        DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
                        DS_vAddChangingStates();
                        DS_FlushStates();
                        if (son->header->dataWords) {
                            DL_vAddDataToDisplayList(son->data, son->header->dataWords >> 2);
                        }
#ifndef VERSION_RELEASE
                        OL_vUpdateCounters(son);
#endif
                        son = son->next;
                    }
                }
                DL_AddBatch(vis->restoreBatch);
                group = group->next;
            }
        }
    }
}
