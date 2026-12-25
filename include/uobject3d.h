/*
 * This file declares the data format of the 3D models. It describes the chunks of a model
 * file, the levels of detail, the breakable parts and the explosion fragments. The modules
 * that load, draw or break a model use these declarations.
 */

#ifndef UOBJECT3D_H
#define UOBJECT3D_H
#include "types.h"

#include "llobj.h"
#include "vu0.h"

#define TAG_PART 0x50617274
#define TAG_GMD  0x476D6420
#define TAG_EXPF 0x45787046
#define TAG_OBF  0x4F626620
#define TAG_O3D  0x6F336420
#define TAG_O3DA 0x6F336461

#define OBJECT3D_LODS 4
#define OBJECT3D_MAX_OBF 32

typedef struct {
    u32 tag;
    u32 size;
    s32 id;
    void *object;
} Object3D_Chunk;

typedef struct {
    f32 v[4];
} Object3D_Vec4;

typedef struct {
    Object3D_Vec4 boxMin;
    Object3D_Vec4 boxMax;
} Object3D_PartBox;

typedef struct {
    s32 count;
    s32 unk_04[3];
    Object3D_PartBox boxes[1];
} Object3D_Parts;

typedef struct {
    u64 gifTag[2];
    u64 tex0;
    s32 tex0Reg[2];
    u64 miptbp1;
    s32 miptbp1Reg[2];
    u64 prmode;
    s32 prmodeReg[2];
    u64 clamp;
    s32 clampReg[2];
    u64 vertexTag[2];
    u8  vertices[0x790];
} Object3D_Fragment;
ASSERT_SIZE(Object3D_Fragment, 0x7F0);

typedef struct {
    u32 tag;
    u32 size;
    s32 count;
    u32 alphaMask;
    Object3D_Fragment fragments[1];
} Object3D_Fragments;

typedef struct Object3D {
    u32 tag;
    u32 size;
    struct Object3D *next;
    Object3D_Parts *parts;
    OL_Element *lods[OBJECT3D_LODS];
    OL_Element *altLods[OBJECT3D_LODS];
    Object3D_Vec4 boxMin;
    Object3D_Vec4 boxMax;
    Object3D_Vec4 sphere;
    f32 radius;
    s32 flags;
    Object3D_Fragments *fragments;
    u8  unk_6C[2];
    s8  partID;
    u8  boxIndex;
} Object3D;
ASSERT_SIZE(Object3D, 0x70);

#define MODEL_BOXES 1

#define Object3D_HotSpot(model, index) ((Vec4 *)((u8 *)((Vec4 *)(model) + (index)) + sizeof(Object3D)))

typedef struct {
    Object3D object;
    u8       pad_70[0x10];
} Object3D_Slot;

typedef struct {
    u32 size;
    Object3D *object;
} Object3D_ArrayEntry;

typedef struct {
    u32 unk_00;
    u32 dataOffset;
    u32 count;
    u32 unk_0C;
    Object3D_ArrayEntry entries[1];
} Object3D_Array;

void Object3D_CloseModule(void);
void Object3D_DownloadData(Resource *res);
void Object3D_DownloadDataArray(Resource *res);
void Object3D_GetBreakableParts(Object3D *object, s32 part, Object3D_Slot *out);

void PN_vEnableTextureLookupCallback(s32 on);
void AR_vSetArrowObject3D(Object3D *object);
s32  FE_AcceptCarObject(void);
void FE_DownloadCarObject(Resource *res, u32 key);
void Object3D_InitModule(void);

#endif
