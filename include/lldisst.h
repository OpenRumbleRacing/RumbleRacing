/*
 * This file declares the display state that LLDisSt.c controls. It gives the structures for
 * the matrices, the registers of the Graphics Synthesizer (GS) and the flags that show which
 * values changed. It also contains short inline functions that set one part of the state,
 * for example the texture, the alpha mode or the depth mask. All code that draws objects
 * uses this file.
 */

#ifndef LLDISST_H
#define LLDISST_H
#include "types.h"

#include "lllist.h"
#include "lltexgrp.h"
#include "vu0.h"

typedef struct {
    u8 unk_00[0x10];
} DS_State;

typedef struct {
    DS_State states[10000];
} DS_StateBuffer;

typedef struct DS_Batch {
    u8  unk_000[0x7F0];
    s32 poolMark;
    u8  unk_7F4[0xC];
} DS_Batch;
ASSERT_SIZE(DS_Batch, 0x800);

typedef struct {
    u64 alpha;
    u64 alphaReg;
    s64 scissor;
    u64 scissorReg;
    s32 zbuf;
    u8  zmask : 1;
    u8  unk_24_1 : 7;
    u8  unk_25[3];
    u64 zbufReg;
    u64 fba;
    u64 fbaReg;
    u64 test;
    u64 testReg;
    u64 frame;
    u64 frameReg;
    s64 xyoffset;
    u64 xyoffsetReg;
    s64 clamp;
    u64 clampReg;
    s64 miptbp1;
    u64 miptbp1Reg;
    s64 tex0;
    u64 tex0Reg;
    s64 tex1;
    u64 tex1Reg;
    u64 changed;
    s32 textureRegs;
    u8  unk_BC[4];
} DS_Context;
ASSERT_SIZE(DS_Context, 0xC0);

#define DS_TEXTURE_ALL        1
#define DS_TEXTURE_NO_MIPS    2
#define DS_TEXTURE_NO_MIPS_B  3
#define DS_TEXTURE_TEX0       4

#define DS_CTX_SCISSOR  0x400
#define DS_CTX_ZBUF     0x1000
#define DS_CTX_TEX1     0x4000
#define DS_CTX_TEXTURE  0x10000
#define DS_CTX_ALPHA    0x40000
#define DS_CTX_FRAME    0x400000
#define DS_CTX_XYOFFSET 0x800000
#define DS_CTX_CLAMP    0x1000000
#define DS_CTX_TEST     0x2000000
#define DS_CTX_FBA      ((u64)1 << 32)

enum {
    DS_TO_SCREEN,
    DS_TO_CLIP,
    DS_TO_GS_CLIP,
    DS_TO_WCLIP,
    DS_LIGHT_DIRECTIONS,
    DS_LIGHT_COLORS,
    DS_ENV_MAP_FIRST,
    DS_ENV_MAP_SECOND
};

enum {
    VU_PRELIT,
    VU_LAMBERT_LIT,
    VU_SPECULAR_LIT,
    VU_ENV_MAP,
    VU_PRELIT_FAST_CLIP,
    VU_ANIMATED_PRELIT,
    VU_PARTICLE,
    VU_FLAT_RECT,
    VU_FLAT_RECT_FIX,
    VU_FLAT_CYLINDER,
    VU_SHADOW_MASK,
    VU_EXPLOSION_FACES
};

#define DS_CHANGED_TRANSFORM(index) (1 << (index))
#define DS_CHANGED_VU_PROGRAM  0x100
#define DS_CHANGED_NO_CLIP     0x200
#define DS_CHANGED_CLIP_PLANES 0x800
#define DS_CHANGED_PRMODE      0x20000
#define DS_CHANGED_TEXA        0x80000
#define DS_CHANGED_LIGHT_SCALE     0x8000000
#define DS_CHANGED_BLIT        0x10000000
#define DS_CHANGED_COLOR       0x20000000
#define DS_CHANGED_UNK_4F0     0x40000000
#define DS_RESTART_PROGRAM     0x80000000
#define DS_CHANGED_ANIMATION   0x200000000
#define DS_CHANGED_UNK_510     0x400000000
#define DS_CHANGED_RECT_CLIP_BOX     0x800000000
#define DS_CHANGED_PROJECTION  0x1000000000
#define DS_CHANGED_CYLINDER_CLIP_BOX     0x2000000000
#define DS_CHANGED_CYLINDER    0x4000000000
#define DS_CHANGED_PRMODECONT  0x8000000000

typedef struct {
    Mat44 matrix;
    u8    enabled;
    u8    unk_41[0xF];
} DS_Transform;
ASSERT_SIZE(DS_Transform, 0x50);

typedef struct {
    DS_Transform    transforms[8];
    DS_Context      contexts[2];
    Vec4            clipPlanes[6][2];
    u32             vifCode[4];
    f32             lightScale[4];
    Vec4            color;
    f32             unk_4F0[3];
    f32             depthOffset;
    f32             animationPhase;
    f32             unk_504[3];
    f32             unk_510[3];
    f32             fadeDistance;
    f32             rectClipBox[4];
    f32             projection[6];
    u8              unk_548[8];
    f32             cylinderClipBox[4];
    u8              unk_560[4];
    f32             cylinderAspect;
    f32             cylinderDistance;
    u8              unk_56C[4];
    DS_StateBuffer *spBuffers;
    DS_State       *spCurrentState;
    DS_Batch       *spBatchPool;
    s32             nextBatch;
    s32             numUsedBatches;
    s32             zbuf;
    s32             vuProgram;
    s32             noClip;
    u64             prmode;
    u64             prmodeReg;
    struct {
        u8 ac : 1;
    } prmodecont;
    u8              unk_5A1[7];
    u64             prmodecontReg;
    u8              texaTa0;
    u8              unk_5B1_0 : 7;
    u8              texaAem : 1;
    u8              unk_5B2[2];
    u8              texaTa1;
    u8              unk_5B5[3];
    u64             texaReg;
    struct {
        u32 sbp : 14, : 2, sbw : 6, : 2, spsm : 6, : 2;
        u32 dbp : 14, : 2, dbw : 6, : 2, dpsm : 6, : 2;
    } bitbltbuf;
    u64             bitbltbufReg;
    struct {
        u8 xdir : 2;
    } trxdir;
    u8              unk_5D1[7];
    u64             trxdirReg;
    struct {
        u32 ssax : 11, : 5, ssay : 11, : 5;
        u32 dsax : 11, : 5, dsay : 11, dir : 2, : 3;
    } trxpos;
    u64             trxposReg;
    struct {
        u32 rrw : 12, : 20;
        u32 rrh : 12, : 20;
    } trxreg;
    u64             trxregReg;
    u64             changed;
    s32             numPending;
    s32             maxStates;
    s32             numStates;
    s32             bufferIndex;
    u8              unk_618[8];
} DS_DisplayState;
ASSERT_SIZE(DS_DisplayState, 0x620);

extern DS_DisplayState *DS_gspCurrentDisplayState;

DS_Batch *DS_spGetUnusedBatchFromPool(void);
void      DS_vClearCurrentBuffer(void);
void      DS_vSetCameraClippingPlanes(void *camera);
void      DS_vExecuteVRAMBlit(s32 src, s32 dst, s32 format, s32 w, s32 h, s32 srcWidth, s32 srcX, s32 srcY,
                              s32 dstWidth, s32 dstX, s32 dstY);
void      DS_vAddChangingStates(void);

static inline DS_DisplayState *DS_GetCurrentDisplayState(void)
{
    return DS_gspCurrentDisplayState;
}

static inline void DS_SetPrimMode(u64 mode)
{
    DS_gspCurrentDisplayState->prmode = mode;
    DS_gspCurrentDisplayState->prmodecont.ac = 0;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_PRMODE;
}

static inline s64 TX_GetTex0(TX_Texture *texture, TX_TextureGroup *group)
{
    return TX_TEX0(texture, &group->spCluts[texture->clut]);
}

static inline s64 TX_GetClamp(TX_Texture *texture)
{
    return TX_CLAMP(texture);
}

static inline s64 TX_GetMiptbp1(TX_Texture *texture)
{
    return TX_MIPTBP1(texture);
}

static inline void DS_SetTexture(s64 tex0, s64 miptbp1, s64 clamp)
{
    DS_Context *context;

    context = DS_gspCurrentDisplayState->contexts;
    context->tex0 = tex0;
    context->clamp = clamp;
    context->miptbp1 = miptbp1;
    context->textureRegs = DS_TEXTURE_ALL;
    context->changed |= DS_CTX_TEXTURE;
    context++;
    context->tex0 = tex0;
    context->clamp = clamp;
    context->miptbp1 = miptbp1;
    context->textureRegs = DS_TEXTURE_ALL;
    context->changed |= DS_CTX_TEXTURE;
}

static inline void DS_SetAlpha(u64 alpha)
{
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->alpha = alpha;
    context->changed |= DS_CTX_ALPHA;
    context++;
    context->alpha = alpha;
    context->changed |= DS_CTX_ALPHA;
}

static inline void DS_SetTex1(s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[1].tex1 = (s64)i << 32 | (s64)l << 19 | 0x160;
    ds->contexts[1].changed |= DS_CTX_TEX1;
}

static inline void DS_SetZMask(u8 mask)
{
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->zmask = mask;
    context->changed |= DS_CTX_ZBUF;
    context++;
    context->zmask = mask;
    context->changed |= DS_CTX_ZBUF;
}

static inline void DS_SetTest(u64 test)
{
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->test = test;
    context->changed |= DS_CTX_TEST;
    context++;
    context->test = test;
    context->changed |= DS_CTX_TEST;
}

static inline void DS_SetVuProgram(s32 program)
{
    DS_gspCurrentDisplayState->vuProgram = program;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_VU_PROGRAM;
}

static inline void DS_SetNoClip(s32 noClip)
{
    DS_gspCurrentDisplayState->noClip = noClip;
    DS_GetCurrentDisplayState()->changed |= DS_CHANGED_NO_CLIP;
}

static inline void DS_SetColor(const void *color)
{
    if (color) {
        CopyQuad(&DS_gspCurrentDisplayState->color, color);
    } else {
        DS_gspCurrentDisplayState->color.x = 128.0f;
        DS_gspCurrentDisplayState->color.y = 128.0f;
        DS_gspCurrentDisplayState->color.z = 128.0f;
        DS_gspCurrentDisplayState->color.w = 128.0f;
    }
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_COLOR;
}

static inline void DS_SetRectClipBox(f32 a, f32 b, f32 c, f32 d)
{
    DS_gspCurrentDisplayState->rectClipBox[0] = a;
    DS_gspCurrentDisplayState->rectClipBox[1] = b;
    DS_gspCurrentDisplayState->rectClipBox[2] = c;
    DS_gspCurrentDisplayState->rectClipBox[3] = d;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_RECT_CLIP_BOX;
}

static inline void DS_SetCylinderClipBox(f32 a, f32 b, f32 c, f32 d)
{
    DS_gspCurrentDisplayState->cylinderClipBox[0] = a;
    DS_gspCurrentDisplayState->cylinderClipBox[1] = b;
    DS_gspCurrentDisplayState->cylinderClipBox[2] = c;
    DS_gspCurrentDisplayState->cylinderClipBox[3] = d;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_CYLINDER_CLIP_BOX;
}

static inline void DS_SetCylinderProjection(f32 distance, f32 aspect)
{
    DS_gspCurrentDisplayState->cylinderDistance = distance;
    DS_gspCurrentDisplayState->cylinderAspect = aspect;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_CYLINDER;
}

#ifdef __MWERKS__
static inline void DS_SetTransform(s32 index, const Mat44 *s)
{
    Mat44 *m;

    if (s == NULL) {
        m = &DS_gspCurrentDisplayState->transforms[index].matrix;
        asm {
            .set noreorder
            pand $8, $0, $0
            lui $8, 0x3F80
            sq $8, 0(m)
            pextlw $8, $8, $0
            sq $8, 0x10(m)
            pextlw $9, $0, $8
            sq $9, 0x20(m)
            pextlw $9, $8, $0
            sq $9, 0x30(m)
            .set reorder
        }
    } else {
        const Mat44 *from = s;
        m = &DS_gspCurrentDisplayState->transforms[index].matrix;
        asm {
            .set noreorder
            lq $8, 0(from)
            lq $9, 0x10(from)
            sq $8, 0(m)
            lq $8, 0x20(from)
            sq $9, 0x10(m)
            lq $9, 0x30(from)
            sq $8, 0x20(m)
            sq $9, 0x30(m)
            .set reorder
        }
    }
    DS_gspCurrentDisplayState->changed |= 1 << index;
}
#else
static inline void DS_SetTransform(s32 index, const Mat44 *s)
{
    if (!s) {
        Mat_SetIdentity(&DS_gspCurrentDisplayState->transforms[index].matrix);
    } else {
        Mat_Copy(&DS_gspCurrentDisplayState->transforms[index].matrix, s);
    }
    DS_gspCurrentDisplayState->changed |= 1 << index;
}
#endif

static inline void DS_EnableTransform(s32 index, u8 enable)
{
    if (DS_gspCurrentDisplayState->transforms[index].enabled != enable) {
        DS_gspCurrentDisplayState->transforms[index].enabled = enable;
        DS_gspCurrentDisplayState->changed |= 1 << index;
    }
}

static inline void DS_ClearChanges(void)
{
    DS_Context *context;

    DS_gspCurrentDisplayState->changed = 0;
    context = DS_gspCurrentDisplayState->contexts;
    context->changed = 0;
    context++;
    context->changed = 0;
}

static inline s32 DS_GetNumPending(void)
{
    return DS_gspCurrentDisplayState->numPending;
}

static inline void DS_RecordBatch(DS_Batch *batch)
{
    DS_State *spCurrentState;
    s32 numPending;
    s32 maxStates;
    s32 numStates;
    s32 count;
    s32 written;

    count = batch->poolMark;
    numStates = DS_gspCurrentDisplayState->numStates;
    spCurrentState = DS_gspCurrentDisplayState->spCurrentState;
    numPending = DS_gspCurrentDisplayState->numPending;
    maxStates = DS_gspCurrentDisplayState->maxStates;
    DS_gspCurrentDisplayState->numStates = 0;
    DS_gspCurrentDisplayState->spCurrentState = (DS_State *)batch;
    DS_gspCurrentDisplayState->numPending = count;
    DS_gspCurrentDisplayState->maxStates = 0x7F;
    DS_vAddChangingStates();
    written = DS_GetNumPending();
    DS_gspCurrentDisplayState->numStates = numStates;
    DS_gspCurrentDisplayState->spCurrentState = spCurrentState;
    DS_gspCurrentDisplayState->numPending = numPending;
    DS_gspCurrentDisplayState->maxStates = maxStates;
    batch->poolMark = written;
}

static inline void DS_FlushStates(void)
{
    if (DS_gspCurrentDisplayState->numPending) {
        DL_vCopyAndAddDataToDisplayList(DS_gspCurrentDisplayState->spCurrentState,
                                        DS_gspCurrentDisplayState->numPending);
        DS_gspCurrentDisplayState->numStates += DS_gspCurrentDisplayState->numPending;
        DS_gspCurrentDisplayState->spCurrentState =
            &DS_gspCurrentDisplayState->spBuffers[DS_gspCurrentDisplayState->bufferIndex]
                 .states[DS_gspCurrentDisplayState->numStates];
        DS_gspCurrentDisplayState->numPending = 0;
    }
}

void DS_vInitModule(void);

#endif
