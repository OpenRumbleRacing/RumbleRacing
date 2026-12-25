/*
 * This file declares the format of the 3D object files and the structures that the game makes
 * from them. An object is a tree of elements, and each element contains a prepared graphics
 * packet and a bounding sphere. The declarations include the functions that load an object,
 * release it, change its flags and test if it is visible. The track, shadow and object modules
 * use this file.
 */

#ifndef LLOBJ_H
#define LLOBJ_H
#include "types.h"

#include "lltexgrp.h"
#include "ures.h"
#include "vu0.h"

typedef struct {
    s16 numElements;
    s16 unk_02;
    s32 unk_04;
} OL_FileHeader;

typedef struct {
    s16 numSons;
    s16 numTextures;
    s32 dataWords;
    s32 primitives[7];
    s8  skyRotation;
    s8  skyLayer;
    u8  unk_26[2];
    s32 sequences[7];
    u8  color[4];
    f32 sphere[4];
    f32 radius;
    s16 vuProgram;
    s8  displayList;
    u8  flags;
} OL_ElementHeader;

#define OL_SPECULAR         0x08
#define OL_USE_CURRENT_LIST 0x10
#define OL_SKY_ROTATES      0x20
#define OL_SKY_LAYER        0x40

ASSERT_SIZE(OL_ElementHeader, 0x60);

typedef struct {
    u32 tex0[4];
    u32 miptbp1[4];
    u32 prmode[4];
    u32 clamp[4];
} OL_TexPacket;

#define OL_NO_TEXTURE 0xFFFFFFFF

typedef struct OL_Element {
    f32 sphere[4];
    OL_ElementHeader *header;
    s32 *texOffsets;
    struct OL_Element **sons;
    struct OL_Element *parent;
    struct OL_Element *lastSon;
    struct OL_Element *next;
    u32 *data;
    u8  unk_2C[0x14];
} OL_Element;
ASSERT_SIZE(OL_Element, 0x40);

typedef struct {
    void          *stream;
    OL_FileHeader *header;
    void          *extra;
    OL_Element    *elements;
} OL_Object;
ASSERT_SIZE(OL_Object, 0x10);

typedef u8 (*OL_TexLookup)(OL_Element *element, s32 groupID, s32 textureID, s32 *context,
                           u64 *tex0, u64 *miptbp1, u64 *clamp);

typedef struct {
    OL_TexLookup lookup;
} OL_ObjMgr;

extern OL_ObjMgr *OL_gspCurrentObjMgr;

enum {
    OL_SPHERE_INSIDE  = 0,
    OL_SPHERE_OUTSIDE = 1,
    OL_SPHERE_CLIPPED = 2,
    OL_SPHERE_NEAR    = 3
};

typedef struct {
    f32 xz, x, yz, y;
} OL_Frustum;

typedef struct {
    u8  unk_000[0x40];
    Mat44 toView;
    u8  unk_080[0x270];
    Vec4 position;
    u8  unk_300[0x1AC];
    f32 nearZ;
#ifdef VERSION_RELEASE
    u8  unk_4B0[0x10];
#else
    u8  unk_4B0[0xC];
#endif
    OL_Frustum frustums[3];
} OL_View;

OL_Object *OL_spDownloadData(Resource *res);
OL_Object *OL_spParseObjectFromStream(u8 *stream, TG_TextureGroupManager *mgr);
void OL_vFreeObject(OL_Object *object);
s32  OL_iReadElementsAndSonAndBuildTree(OL_Element *element, TG_TextureGroupManager *mgr,
                                        u8 **stream, u8 **mem);
void OL_vForceElementAndSonsTexturing(OL_Element *element, s32 on);
void OL_vSetElementAndSonsFlags(OL_Element *element, u32 flags, s32 set);
s32  OL_eTestBoundingSphere(f32 *centre, f32 radius, OL_View *view, u8 frustum);
void OL_vInitModule(void);
void OL_vCloseModule(void);

#endif
