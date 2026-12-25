/*
 * This file keeps the current display state of the graphics hardware. The state contains the
 * matrices, the colors, the clip planes, the texture and the other registers of the Graphics
 * Synthesizer (GS). Draw code changes the state and sets a flag for each change. Then this
 * file writes only the changed values as VIF and GIF data for the display list. It also
 * contains a function that copies a rectangle in video memory.
 */

#include "lldisst.h"
#include "dsregs.h"
#include "lllist.h"
#include "ucirc.h"
#include "lldisp.h"
#include "ps2hw.h"

DS_DisplayState *DS_gspCurrentDisplayState;

void DS_vSetCurrentBuffer(s32 index);
void DS_vForceAllStatesRefresh(void);

extern s32 DS_suipVUMatrixAddresses[8];
extern s32 DS_suipVUEntryPoints[12][2][2];

typedef struct {
    u8   unk_000[0x4F0];
    Vec4 planesA[6];
    Vec4 planesB[6];
} DS_CameraPlanes;

#define DS_SetVuVector(field, a, b, c, d, bit)          \
    DS_gspCurrentDisplayState->field[0] = a;            \
    DS_gspCurrentDisplayState->field[1] = b;            \
    DS_gspCurrentDisplayState->field[2] = c;            \
    DS_gspCurrentDisplayState->field[3] = d;            \
    DS_gspCurrentDisplayState->changed |= bit

static inline void DS_SetTexa(u8 ta0, u8 ta1, u8 aem)
{
    DS_gspCurrentDisplayState->texaTa0 = ta0;
    DS_gspCurrentDisplayState->texaTa1 = ta1;
    DS_gspCurrentDisplayState->texaAem = aem;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_TEXA;
}

static inline void DS_ResetTransform(u8 index)
{
#ifdef __MWERKS__
    Mat44 *m = &DS_gspCurrentDisplayState->transforms[index].matrix;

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
#else
    Mat_SetIdentity(&DS_gspCurrentDisplayState->transforms[index].matrix);
#endif
    DS_gspCurrentDisplayState->changed |= (u32)1 << index;
}

static inline void DS_EnableTransformAt(u8 index, u8 enable)
{
    u32 offset = index * sizeof(DS_Transform);
    DS_Transform *transform = (DS_Transform *)(offset + (u32)DS_gspCurrentDisplayState->transforms);

    if (transform->enabled != enable) {
        transform->enabled = enable;
        DS_gspCurrentDisplayState->changed |= (u32)1 << index;
    }
}

static inline void DS_SetTex1Both(s32 mxl, s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_Context *context;
    DS_DisplayState *ds = DS_gspCurrentDisplayState;
    s64 tex1 = (s64)i << 32 | (s64)l << 19 | (s64)mxl << 2 | 0x160;

    context = ds->contexts;
    context->tex1 = tex1;
    context->changed |= DS_CTX_TEX1;
    context++;
    context->tex1 = tex1;
    context->changed |= DS_CTX_TEX1;
}

#define DS_WAIT()                               \
    if (!waited) {                              \
        code[3] = VIF_FLUSHA;                   \
        *out++ = *(u128 *)code;                 \
        waited = 1;                             \
    }

#define DS_UNPACK(address, count)                                           \
    code[3] = (address) | (count) << 16 | VIF_UNPACK_V4_32;                 \
    *out++ = *(u128 *)code

#define DS_ADD(field)  *out++ = *(u128 *)&(field)

STATIC void DS_vInitBatchSystem(void)
{
    DS_Batch *batch;
    s32 i;

    DS_gspCurrentDisplayState->nextBatch = 0;
    DS_gspCurrentDisplayState->numUsedBatches = 0;
    batch = DS_gspCurrentDisplayState->spBatchPool;
    for (i = 0; i < 200; i++) {
        batch->poolMark = -1;
        batch++;
    }
}

DS_Batch *DS_spGetUnusedBatchFromPool(void)
{
    DS_Batch *batch =
        &DS_gspCurrentDisplayState->spBatchPool[DS_gspCurrentDisplayState->nextBatch];

    for (;;) {
        if (batch->poolMark == -1) {
            break;
        }
        batch++;
        DS_gspCurrentDisplayState->nextBatch++;
    }
    batch->poolMark = 0;
    DS_gspCurrentDisplayState->numUsedBatches++;
    return batch;
}

STATIC void DS_vInitRegisterStates(void)
{
    s32 i;
    DS_Context *context;

    DS_gspCurrentDisplayState->prmodeReg = GS_PRMODE;
    DS_gspCurrentDisplayState->prmodecontReg = GS_PRMODECONT;
    DS_gspCurrentDisplayState->texaReg = GS_TEXA;
    DS_gspCurrentDisplayState->bitbltbufReg = GS_BITBLTBUF;
    DS_gspCurrentDisplayState->trxdirReg = GS_TRXDIR;
    DS_gspCurrentDisplayState->trxposReg = GS_TRXPOS;
    DS_gspCurrentDisplayState->trxregReg = GS_TRXREG;
    for (i = 0; i < 2; i++) {
        context = &DS_gspCurrentDisplayState->contexts[i];
        context->alphaReg = i + GS_ALPHA_1;
        context->scissorReg = i + GS_SCISSOR_1;
        context->zbufReg = i + GS_ZBUF_1;
        context->zbuf = DS_gspCurrentDisplayState->zbuf;
        context->fbaReg = i + GS_FBA_1;
        context->testReg = i + GS_TEST_1;
        context->frameReg = i + GS_FRAME_1;
        context->xyoffsetReg = i + GS_XYOFFSET_1;
        context->clampReg = i + GS_CLAMP_1;
        context->miptbp1Reg = i + GS_MIPTBP1_1;
        context->tex0Reg = i + GS_TEX0_1;
        context->tex1Reg = i + GS_TEX1_1;
    }
}

void DS_vInitModule(void)
{
    s32 i;

    DS_gspCurrentDisplayState->spBuffers = Circular_MemAllocFunc(2 * sizeof(DS_StateBuffer), 2, 16);
    DS_gspCurrentDisplayState->spBatchPool = Circular_MemAllocFunc(200 * sizeof(DS_Batch), 2, 16);
    DS_gspCurrentDisplayState->vifCode[0] = 0;
    DS_gspCurrentDisplayState->vifCode[1] = 0;
    DS_gspCurrentDisplayState->vifCode[2] = 0;
    DS_gspCurrentDisplayState->vifCode[3] = 0;
    DS_vInitBatchSystem();
    DS_gspCurrentDisplayState->nextBatch = 0;
    DS_gspCurrentDisplayState->numUsedBatches = 0;
    DS_gspCurrentDisplayState->maxStates = 10000;
    DS_vSetCurrentBuffer(0);
    DS_gspCurrentDisplayState->numPending = 0;
    DS_gspCurrentDisplayState->zbuf = Displ_GetZBuffInfo();
    DS_vInitRegisterStates();
    DS_gspCurrentDisplayState->changed = 0;
    for (i = 0; i < 2; i++) {
        DS_gspCurrentDisplayState->contexts[i].changed = 0;
        DS_gspCurrentDisplayState->contexts[i].textureRegs = 0;
    }
    for (i = 0; i < 8; i++) {
        DS_ResetTransform(i);
        DS_EnableTransformAt(i, 1);
        DS_EnableTransformAt(i, 0);
    }
    DS_SetVuProgram(VU_PRELIT);
    DS_SetNoClip(0);
    DS_SetTexa(0x80, 0x40, 1);
    DS_SetPrimMode(0);
    DS_SetFba(0);
    DS_SetScissor(0.0f, 0.0f, 511.0f, 223.0f);
    DS_SetClamp(5);
    DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_SetAlpha(ALPHA_BLEND);
    DS_SetTex1Both(3, 0, -4.0f);
    DS_SetZMask(0);
    DS_SetTex1(0, -4.0f);
    DS_SetVuVector(lightScale, 128.0f, 128.0f, 128.0f, 128.0f, DS_CHANGED_LIGHT_SCALE);
    DS_gspCurrentDisplayState->color.x = 128.0f;
    DS_gspCurrentDisplayState->color.y = 128.0f;
    DS_gspCurrentDisplayState->color.z = 128.0f;
    DS_gspCurrentDisplayState->color.w = 128.0f;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_COLOR;
    DS_gspCurrentDisplayState->color.x = 128.0f;
    DS_gspCurrentDisplayState->color.y = 128.0f;
    DS_gspCurrentDisplayState->color.z = 128.0f;
    DS_gspCurrentDisplayState->color.w = 128.0f;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_COLOR;
    DS_vForceAllStatesRefresh();
    DL_vClearCurrentBuffer();
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vDisplayAllDisplayLists();
    DL_vWaitForEndOfDrawing();
}

void DS_vCloseModule(void)
{
    Circular_MemFreeFunc(DS_gspCurrentDisplayState->spBatchPool);
    DS_gspCurrentDisplayState->spBatchPool = NULL;
    Circular_MemFreeFunc(DS_gspCurrentDisplayState->spBuffers);
    DS_gspCurrentDisplayState->spBuffers = NULL;
}

void DS_vSetCameraClippingPlanes(void *camera)
{
    DS_CameraPlanes *planes = camera;

    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[0][0], &planes->planesA[0]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[0][1], &planes->planesB[0]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[1][0], &planes->planesA[1]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[1][1], &planes->planesB[1]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[2][0], &planes->planesA[2]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[2][1], &planes->planesB[2]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[3][0], &planes->planesA[3]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[3][1], &planes->planesB[3]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[4][0], &planes->planesA[4]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[4][1], &planes->planesB[4]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[5][0], &planes->planesA[5]);
    CopyQuad(&DS_gspCurrentDisplayState->clipPlanes[5][1], &planes->planesB[5]);
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_CLIP_PLANES;
}

void DS_vForceAllStatesRefresh(void)
{
    DS_gspCurrentDisplayState->changed |= 0x07DFFFFF;
    DS_gspCurrentDisplayState->contexts[0].changed |= 0xFFBFFFFF;
    DS_gspCurrentDisplayState->contexts[1].changed |= 0xFFBFFFFF;
}

void DS_vSetCurrentBuffer(s32 index)
{
    DS_gspCurrentDisplayState->bufferIndex = index;
    DS_vClearCurrentBuffer();
}

void DS_vClearCurrentBuffer(void)
{
    DS_gspCurrentDisplayState->numStates = 0;
    DS_gspCurrentDisplayState->spCurrentState =
        &DS_gspCurrentDisplayState->spBuffers[DS_gspCurrentDisplayState->bufferIndex]
             .states[DS_gspCurrentDisplayState->numStates];
}

void DS_vAddChangingStates(void)
{
    u32 *code;
    s32 n;
    u8 waited;
    u64 changed;
    u128 *out;
    s32 i;
    s32 count;
    DS_DisplayState *ds = DS_gspCurrentDisplayState;
    s32 j;
    u128 *tag;
    u128 *gifTag;
    DS_Context *context;
    union {
        u128 quad;
        u64  dword[2];
    } gif;

    waited = 0;
    out = (u128 *)&ds->spCurrentState[ds->numPending];
    changed = ds->changed;
    code = ds->vifCode;
    if (changed & 0xFF) {
        for (n = 0; n < 8; n++) {
            if (changed & (u64)1 << n) {
                DS_WAIT();
                if (ds->transforms[n].enabled) {
                    DS_UNPACK(DS_suipVUMatrixAddresses[n] * 4, 4);
                    DS_ADD(ds->transforms[n].matrix.row[0]);
                    DS_ADD(ds->transforms[n].matrix.row[1]);
                    DS_ADD(ds->transforms[n].matrix.row[2]);
                    DS_ADD(ds->transforms[n].matrix.row[3]);
                }
            }
        }
    }
    if (changed & 0x7E60000000) {
        if (changed & DS_CHANGED_COLOR) {
            DS_WAIT();
            DS_UNPACK(DS_suipVUMatrixAddresses[7] * 4 + 1, 1);
            DS_ADD(ds->color);
        }
        if (changed & DS_CHANGED_UNK_4F0) {
            DS_WAIT();
            DS_UNPACK(DS_suipVUMatrixAddresses[7] * 4, 1);
            DS_ADD(ds->unk_4F0);
        }
        if (changed & DS_CHANGED_ANIMATION) {
            DS_WAIT();
            DS_UNPACK(0x7E, 1);
            DS_ADD(ds->animationPhase);
        }
        if (changed & DS_CHANGED_UNK_510) {
            DS_WAIT();
            DS_UNPACK(0x7E, 1);
            DS_ADD(ds->unk_510);
        }
        if (changed & DS_CHANGED_RECT_CLIP_BOX) {
            DS_WAIT();
            DS_UNPACK(0x77, 1);
            DS_ADD(ds->rectClipBox);
        }
        if (changed & DS_CHANGED_PROJECTION) {
            DS_WAIT();
            DS_UNPACK(0x78, 2);
            DS_ADD(ds->projection[0]);
            DS_ADD(ds->projection[4]);
        }
        if (changed & DS_CHANGED_CYLINDER_CLIP_BOX) {
            DS_WAIT();
            DS_UNPACK(0x77, 1);
            DS_ADD(ds->cylinderClipBox);
        }
        if (changed & DS_CHANGED_CYLINDER) {
            DS_WAIT();
            DS_UNPACK(0x78, 1);
            DS_ADD(ds->unk_560);
        }
    }
    if (changed & DS_CHANGED_VU_PROGRAM || changed & DS_CHANGED_NO_CLIP || changed & DS_RESTART_PROGRAM) {
        u8 variant = changed & DS_RESTART_PROGRAM ? 0 : 1;

        code[3] = (u32)DS_suipVUEntryPoints[ds->vuProgram][ds->noClip][variant] >> 3 | VIF_MSCAL;
        *out++ = *(u128 *)code;
        waited = 1;
    }
    if (changed & DS_CHANGED_CLIP_PLANES) {
        DS_WAIT();
        DS_UNPACK(0xC, 12);
        for (j = 0; j < 6; j++) {
            DS_ADD(ds->clipPlanes[j][0]);
            DS_ADD(ds->clipPlanes[j][1]);
        }
    }
    if (changed & DS_CHANGED_LIGHT_SCALE) {
        DS_WAIT();
        DS_UNPACK(0x7A, 1);
        DS_ADD(ds->lightScale);
    }
    if (changed & ~(u64)0x200000 || ds->contexts[0].changed || ds->contexts[1].changed) {
        DS_WAIT();
        count = 0;
        tag = out;
        gifTag = out + 1;
        out += 2;
        if (changed & DS_CHANGED_PRMODE) {
            DS_ADD(ds->prmodecont);
            DS_ADD(ds->prmode);
            count += 2;
        }
        if (changed & DS_CHANGED_PRMODECONT) {
            DS_ADD(ds->prmodecont);
            count++;
        }
        if (changed & DS_CHANGED_TEXA) {
            DS_ADD(ds->texaTa0);
            count++;
        }
        if (changed & DS_CHANGED_BLIT) {
            DS_ADD(ds->bitbltbuf);
            DS_ADD(ds->trxpos);
            DS_ADD(ds->trxreg);
            DS_ADD(ds->trxdir);
            count += 4;
        }
        for (i = 0; i < 2; i++) {
            context = &ds->contexts[i];
            if (context->changed) {
                if (context->changed & DS_CTX_ALPHA) {
                    DS_ADD(context->alpha);
                    count++;
                }
                if (context->changed & DS_CTX_SCISSOR) {
                    DS_ADD(context->scissor);
                    count++;
                }
                if (context->changed & DS_CTX_ZBUF) {
                    DS_ADD(context->zbuf);
                    count++;
                }
                if (context->changed & DS_CTX_FBA) {
                    DS_ADD(context->fba);
                    count++;
                }
                if (context->changed & DS_CTX_TEST) {
                    DS_ADD(context->test);
                    count++;
                }
                if (context->changed & DS_CTX_FRAME) {
                    DS_ADD(context->frame);
                    count++;
                }
                if (context->changed & DS_CTX_XYOFFSET) {
                    DS_ADD(context->xyoffset);
                    count++;
                }
                if (context->changed & DS_CTX_CLAMP) {
                    DS_ADD(context->clamp);
                    count++;
                }
                if (context->changed & DS_CTX_TEX1) {
                    DS_ADD(context->tex1);
                    count++;
                }
                if (context->changed & DS_CTX_TEXTURE) {
                    switch (context->textureRegs) {
                    case DS_TEXTURE_TEX0:
                        DS_ADD(context->tex0);
                        count++;
                        break;
                    case DS_TEXTURE_NO_MIPS:
                        DS_ADD(context->tex0);
                        DS_ADD(context->clamp);
                        count += 2;
                        break;
                    case DS_TEXTURE_NO_MIPS_B:
                        DS_ADD(context->tex0);
                        DS_ADD(context->clamp);
                        count += 2;
                        break;
                    case DS_TEXTURE_ALL:
                        DS_ADD(context->tex0);
                        DS_ADD(context->clamp);
                        DS_ADD(context->miptbp1);
                        count += 3;
                        break;
                    }
                }
                context->changed = 0;
            }
        }
        code[3] = (count + 1) | VIF_DIRECT;
        *tag = *(u128 *)code;
        gif.dword[0] = (s64)count | ((u64)0x10000000 << 32 | 0x8000);
        gif.dword[1] = 0xE;
        *gifTag = gif.quad;
    }
    ds->numPending = (u32)((u8 *)out - (u8 *)ds->spCurrentState) >> 4;
    ds->changed = 0;
}

void DS_vExecuteVRAMBlit(s32 src, s32 dst, s32 format, s32 w, s32 h, s32 srcWidth, s32 srcX, s32 srcY,
                         s32 dstWidth, s32 dstX, s32 dstY)
{
    DS_gspCurrentDisplayState->bitbltbuf.sbp = src;
    DS_gspCurrentDisplayState->bitbltbuf.dbp = dst;
    DS_gspCurrentDisplayState->bitbltbuf.spsm = DS_gspCurrentDisplayState->bitbltbuf.dpsm = format;
    DS_gspCurrentDisplayState->bitbltbuf.dbw = (dstWidth + 63) / 64;
    DS_gspCurrentDisplayState->bitbltbuf.sbw = (srcWidth + 63) / 64;
    DS_gspCurrentDisplayState->trxreg.rrw = w;
    DS_gspCurrentDisplayState->trxreg.rrh = h;
    DS_gspCurrentDisplayState->trxpos.ssax = srcX;
    DS_gspCurrentDisplayState->trxpos.ssay = srcY;
    DS_gspCurrentDisplayState->trxpos.dsax = dstX;
    DS_gspCurrentDisplayState->trxpos.dsay = dstY;
    DS_gspCurrentDisplayState->trxpos.dir = 0;
    DS_gspCurrentDisplayState->trxdir.xdir = 2;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_BLIT;
}

GLOBAL(s32 DS_suipVUMatrixAddresses[8]);
GLOBAL(s32 DS_suipVUEntryPoints[12][2][2]);
GLOBAL(u8 DS_gsDisplayState[0x620]);
