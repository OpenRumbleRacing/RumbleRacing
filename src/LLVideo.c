/*
 * This file plays the movies of the game. It puts the chunks of a movie file into a ring
 * buffer, and the MPEG decoder reads the data from this buffer. The module decodes each
 * picture at the correct time and loads it into the video memory. It can also show a movie on
 * the full screen, with a fade to black before the movie. A callback function can stop a full
 * screen movie.
 */

#include "llvideo.h"

#include "lldisst.h"
#include "dsregs.h"
#include "lllist.h"
#include "llprims.h"
#include "ps2hw.h"
#include "sce.h"
#include "ucirc.h"
#include "ufont.h"
#include "ustream.h"
#include "lldisp.h"
#include "llinput.h"
#include "lltime.h"
#include "uaudio.h"

typedef struct {
    u64 regs[5];
} GsDispEnv;

extern s16 gOdev;

void sceGsSetDefDispEnv(GsDispEnv *env, s16 psm, s16 w, s16 h, s16 dx, s16 dy);
void sceGsPutDispEnv(GsDispEnv *env);

#define VIDEO_WORK_SIZE   0xFC800
#define SECONDS_PER_COUNT (1.0f / 294912000.0f)

typedef struct {
    u8 unk_00[0xC];
    s32 slot;
    u8 unk_10[4];
    s32 size;
    u8 isLast;
    u8 unk_19[0x27];
    u8 data[1];
} VI_Chunk;

#ifdef VERSION_RELEASE
#define VIDEO_RING_SLOTS 1024
#define VIDEO_FIRST_FEED 64
#else
#define VIDEO_RING_SLOTS 128
#define VIDEO_FIRST_FEED 32
#endif

#ifdef VERSION_RELEASE
#define CLEAR_SWAP       1
#define CLEAR_SLOW       2
#define CLEAR_FADE_AUDIO 4
#endif

typedef struct {
    VI_Chunk *slots[VIDEO_RING_SLOTS];
    s32 writeIndex;
    s32 readIndex;
    s32 count;
} VI_StreamRingBuffer;

typedef struct {
    s32 width;
    s32 height;
    s32 frameCount;
    u8 unk_0C[0x3C];
} Mpeg;

typedef struct {
    s32 numTags;
    void *tags;
    s32 numData;
    void *data;
} PI_ImageLoader;

typedef struct {
    u8 image[0xE0000];
    u8 work[VIDEO_WORK_SIZE];
#ifdef VERSION_RELEASE
    VI_StreamRingBuffer ring;
    u8 unk_1DD80C[4];
    Mpeg mpeg;
    VI_Chunk *chunk;
    PI_ImageLoader loader;
#else
    Mpeg mpeg;
    VI_Chunk *chunk;
    PI_ImageLoader loader;
    VI_StreamRingBuffer ring;
#endif
    s32 slot;
    u8 playing;
    u8 ended;
#ifdef VERSION_RELEASE
    u8 noData;
    u8 unk_1DD873;
#else
    u8 unk_1DCA6E[2];
#endif
    s32 vram;
    s32 format;
    s32 bufferWidth;
    s32 log2Width;
    s32 log2Height;
    s32 width;
    s32 height;
    f32 maxU;
    f32 maxV;
#ifndef VERSION_RELEASE
    u8 unk_1DCA94[4];
#endif
    s64 lastTime;
    f32 frameTime;
    s32 frame;
    u8 hasSize;
    u8 unk_1DCAA9[7];
} VI_Video;
#ifdef VERSION_RELEASE
ASSERT_SIZE(VI_Video, 0x1DD8B0);
#else
ASSERT_SIZE(VI_Video, 0x1DCAB0);
#endif

typedef struct {
    VI_Video *videos[8];
    FO_AddMode savedAddMode;
} VI_VideoMgr;
ASSERT_SIZE(VI_VideoMgr, 0x24);

extern VI_VideoMgr *VI_spCurrentVideoMgr_g;
extern u8 VA_gsVMemoryMgr[0x410];
extern char (*gSpecialInfoBuffer)[80];
extern s32 gSpecialInfoBufferLineNumber;

void ExceptionAlert(void);
s32 VA_iMemoryMgrAlloc(void *mgr, s32 blocks);
void VA_vMemoryMgrFree(void *mgr, s32 address);

void PI_vInitImageLoader(PI_ImageLoader *loader);
void PI_vAllocateImageLoaderDmaTemporaryBuffers(PI_ImageLoader *loader);
void PI_vFreeImageLoaderDmaTemporaryBuffers(PI_ImageLoader *loader);
void PI_vStartMainLoadImageDmaList(PI_ImageLoader *loader);
void PI_vWaitForEndOfLoadImage(PI_ImageLoader *loader);
void PI_vPrepareLoadImageIntoVRAM(PI_ImageLoader *loader, void *data, s32 dbp, s32 width, s32 height, u8 order);

void sceMpegInit(void);
void sceMpegCreate(Mpeg *mpeg, void *work, s32 size);
void sceMpegDelete(Mpeg *mpeg);
void sceMpegReset(Mpeg *mpeg);
void sceMpegAddCallback(Mpeg *mpeg, s32 type, s32 (*callback)(Mpeg *mpeg, void *data, void *arg), void *arg);
void sceMpegAddBs(Mpeg *mpeg, void *data, s32 size);
s32 sceMpegIsEnd(Mpeg *mpeg);
s32 sceMpegGetPicture(Mpeg *mpeg, void *image, s32 size);

VI_Video *VI_spBindVideoSequence(s32 slot, VI_Video *video);
void VI_vSetVideoSequenceFrameRate(VI_Video *video, s32 rate);
void VI_vStopVideoSequence(VI_Video *video);

static inline void DS_SetFrame(s32 base, s32 width, u64 format)
{
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->frame = (s64)base | (s64)width << 16 | format;
    context->changed |= DS_CTX_FRAME;
    context++;
    context->frame = (s64)base | (s64)width << 16 | format;
    context->changed |= DS_CTX_FRAME;
}

static inline void DS_SetXYOffset(u32 ofx, u32 ofy)
{
    DS_Context *context;
    u32 x = ofx;
    u32 y = ofy;

    context = DS_gspCurrentDisplayState->contexts;
    context->xyoffset = (s64)x | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
    context++;
    context->xyoffset = (s64)x | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
}

static inline u8 VI_boIsRingBufferEmpty(VI_StreamRingBuffer *ring)
{
    return ring->count == 0 ? 1 : 0;
}

static inline f32 VI_fGetTimeSince(s64 *time)
{
    s64 last = *time;

    return SECONDS_PER_COUNT * (f32)(s32)(TI_sReadCounter(0) - last);
}

static inline s32 VI_boIsPictureDue(VI_Video *video)
{
    return VI_fGetTimeSince(&video->lastTime) < video->frameTime ? 0 : 1;
}

STATIC s32 VI_iManageStreamProgress(VI_Video *video)
{
    Stream_Progress();
    return video->ring.count;
}

STATIC void VI_vInitialVideoSequenceFeed(VI_Video *video)
{
    while (VI_iManageStreamProgress(video) < VIDEO_FIRST_FEED) {
        UAudio_UpdateMovie();
    }
}

STATIC void VI_vIncreaseStreamChunkUsage(void *chunk)
{
    SM_IncreaseChunkUsage((StreamChunk *)chunk);
}

STATIC void VI_vReleaseStreamChunk(void *chunk)
{
    SM_FreeChunk((StreamChunk *)chunk);
}

STATIC void VI_vInitStreamRingBuffer(VI_StreamRingBuffer *ring)
{
    s32 i;

    ring->writeIndex = 0;
    ring->readIndex = 0;
    ring->count = 0;
    for (i = 0; i < VIDEO_RING_SLOTS; i++) {
        ring->slots[i] = NULL;
    }
}

STATIC s32 VI_iAddDataToStreamRingBuffer(VI_StreamRingBuffer *ring, VI_Chunk *chunk)
{
    s32 index = ring->writeIndex;

#ifndef VERSION_RELEASE
    ring->slots[index] = chunk;
#endif
    ring->writeIndex++;
    if (ring->writeIndex == VIDEO_RING_SLOTS) {
        ring->writeIndex = 0;
    }
    ring->count++;
#ifdef VERSION_RELEASE
    ring->slots[index] = chunk;
#endif
    VI_vIncreaseStreamChunkUsage(chunk);
    return index;
}

#ifdef VERSION_RELEASE
STATIC VI_Chunk *VI_spGetDataFromRingBuffer(VI_StreamRingBuffer *ring)
{
    VI_Chunk *chunk;

    if (!ring->count) {
        return NULL;
    }
    chunk = ring->slots[ring->readIndex];
    ring->readIndex++;
    if (ring->readIndex == VIDEO_RING_SLOTS) {
        ring->readIndex = 0;
    }
    ring->count--;
    return chunk;
}
#else
STATIC VI_Chunk *VI_spGetDataFromRingBuffer(VI_StreamRingBuffer *ring)
{
    char lines[25][80];
    VI_Chunk *chunk;
    s32 n;

    if (!ring->count) {
        n = 0;
        sprintf(lines[n++], "VI_xpGetDataFromRingBuffer: Stream ring buffer is empty (nothing streamed for now)\n");
        sprintf(lines[n++], "Called from VI_iMpegNoData\n");
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = n;
        ExceptionAlert();
    }
    chunk = ring->slots[ring->readIndex];
    ring->readIndex++;
    if (ring->readIndex == VIDEO_RING_SLOTS) {
        ring->readIndex = 0;
    }
    ring->count--;
    return chunk;
}
#endif

STATIC s32 VI_iMpegNoData(Mpeg *mpeg, void *data, void *arg)
{
    VI_Video *video = arg;
    VI_Chunk *chunk;

    if (video->chunk) {
        VI_vReleaseStreamChunk(video->chunk);
        video->chunk = NULL;
    }
    chunk = VI_spGetDataFromRingBuffer(&video->ring);
    video->chunk = chunk;
#ifdef VERSION_RELEASE
    if (!chunk) {
        sceMpegInit();
        video->noData = 1;
        return 0;
    }
#endif
    if (!chunk->isLast) {
        sceMpegAddBs(mpeg, chunk->data, chunk->size - 16);
    } else {
        sceMpegAddBs(mpeg, chunk->data, chunk->size);
    }
    return 1;
}

STATIC void VI_vSetVideoSequenceWidthAndHeight(VI_Video *video, s32 width, s32 height)
{
    s32 blocks;

    video->hasSize = 1;
    video->width = width;
    video->height = height;
    video->log2Width = Log2(video->width);
    video->log2Height = Log2(video->height);
    video->bufferWidth = ((1 << video->log2Width) + 63) / 64;
    video->maxU = (f32)video->width / (f32)(1 << video->log2Width);
    video->maxV = (f32)video->height / (f32)(1 << video->log2Height);
    blocks = (1 << video->log2Width) * (1 << video->log2Height) * 4 / 256;
    video->vram = VA_iMemoryMgrAlloc(VA_gsVMemoryMgr, blocks);
    PI_vPrepareLoadImageIntoVRAM(&video->loader, video->image, video->vram, video->width, video->height, 0);
}

#ifdef VERSION_RELEASE
void VI_vClearCurrentFrameBuffer(u8 flags)
{
    Vec4 v[2];
    Vec4 color;
    s32 i;
    s32 n;
    s32 volume;

    if (flags & CLEAR_FADE_AUDIO) {
        volume = UAudio_GetMovieVolume();
    }
    DL_vSetCurrentDisplayList(0);
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    Vec4_Assign(&color, 0.0f, 0.0f, 0.0f, (flags & CLEAR_SLOW) ? 0.39f : 0.0f);
    PR_SetColor(&color);
    Rect_Set(v, 0.0f, 0.0f, 1.0f, 1.0f);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    DL_vWaitForEndOfDrawing();
    n = (flags & CLEAR_SLOW) ? 30 : (flags & CLEAR_SWAP) ? 2
                                                         : 1;
    for (i = 0; i < n; i++) {
        DL_vClearCurrentBuffer();
        DS_vClearCurrentBuffer();
        PR_vClearCurrentBuffer();
        if (flags & CLEAR_SWAP) {
            DS_SetScissor(0.0f, 511.0f, 0.0f, 223.0f);
        } else {
            DS_SetScissor(0.0f, 511.0f, 0.0f, 447.0f);
        }
        DS_SetAlpha(ALPHA_ABCD(1, 2, 0, 2));
        DS_SetPrimMode(PRMODE_ABE);
        DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
        DS_vAddChangingStates();
        DS_FlushStates();
        PR_vAddPrimsToDisplayList(6, v, NULL, NULL, 2);
        Input_Update();
        if (!(flags & CLEAR_SWAP)) {
            Displ_WaitVBL();
        }
        DL_vDisplayAllDisplayLists();
        DL_vWaitForEndOfDrawing();
        if (flags & CLEAR_SWAP) {
            Displ_SwapScreens();
        }
        if (flags & CLEAR_FADE_AUDIO) {
            UAudio_SetMovieVolume(volume * (n - 1 - i) / (n - 1));
            UAudio_Cycle();
        }
    }
    if (flags & CLEAR_SLOW) {
        VI_vClearCurrentFrameBuffer(flags & CLEAR_SWAP);
    }
    if (flags & CLEAR_FADE_AUDIO) {
        UAudio_SetMovieVolume(volume);
    }
}
#else
void VI_vClearCurrentFrameBuffer(s32 swap, s32 slow)
{
    Vec4 v[2];
    Vec4 color;
    s32 i;
    s32 n;

    DL_vSetCurrentDisplayList(0);
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    Vec4_Assign(&color, 0.0f, 0.0f, 0.0f, slow ? 0.39f : 0.0f);
    PR_SetColor(&color);
    Rect_Set(v, 0.0f, 0.0f, 1.0f, 1.0f);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    DL_vWaitForEndOfDrawing();
    n = slow ? 30 : swap ? 2
                         : 1;
    for (i = 0; i < n; i++) {
        DL_vClearCurrentBuffer();
        DS_vClearCurrentBuffer();
        PR_vClearCurrentBuffer();
        if (swap) {
            DS_SetScissor(0.0f, 511.0f, 0.0f, 223.0f);
        } else {
            DS_SetScissor(0.0f, 511.0f, 0.0f, 447.0f);
        }
        DS_SetAlpha(ALPHA_ABCD(1, 2, 0, 2));
        DS_SetPrimMode(PRMODE_ABE);
        DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
        DS_vAddChangingStates();
        DS_FlushStates();
        PR_vAddPrimsToDisplayList(6, v, NULL, NULL, 2);
        Input_Update();
        if (!swap) {
            Displ_WaitVBL();
        }
        DL_vDisplayAllDisplayLists();
        DL_vWaitForEndOfDrawing();
        if (swap) {
            Displ_SwapScreens();
        }
    }
}
#endif

void VI_vInitModule(void)
{
    s32 i;

    sceMpegInit();
    for (i = 0; i < 8; i++) {
        VI_spCurrentVideoMgr_g->videos[i] = NULL;
    }
}

void VI_vCloseModule(void)
{
}

VI_Video *VI_spCreateVideoSequence(void)
{
    VI_Video *video = Circular_MemAllocFunc(sizeof(VI_Video), 2, 64);

    sceMpegCreate(&video->mpeg, video->work, VIDEO_WORK_SIZE);
    sceMpegAddCallback(&video->mpeg, 1, VI_iMpegNoData, video);
    PI_vInitImageLoader(&video->loader);
    PI_vAllocateImageLoaderDmaTemporaryBuffers(&video->loader);
    video->slot = -1;
    video->vram = -1;
    video->format = 0;
    video->playing = 0;
    video->hasSize = 0;
    VI_vSetVideoSequenceFrameRate(video, 33);
    return video;
}

void VI_vSetVideoSequenceFrameRate(VI_Video *video, s32 rate)
{
    video->frameTime = 1.0f / rate;
}

void VI_vFreeVideoSequence(VI_Video *video)
{
    if (video->slot != -1) {
        VI_spBindVideoSequence(video->slot, NULL);
    }
    if (video->vram != -1) {
        VA_vMemoryMgrFree(VA_gsVMemoryMgr, video->vram);
    }
    PI_vFreeImageLoaderDmaTemporaryBuffers(&video->loader);
    sceMpegDelete(&video->mpeg);
    Circular_MemFreeFunc(video);
}

VI_Video *VI_spBindVideoSequence(s32 slot, VI_Video *video)
{
    VI_Video *old = VI_spCurrentVideoMgr_g->videos[slot];

    if (old) {
        old->slot = -1;
    }
    VI_spCurrentVideoMgr_g->videos[slot] = video;
    if (video) {
        video->slot = slot;
    }
    return old;
}

void VI_vStreamDispatch(StreamChunk *data)
{
    VI_Chunk *chunk = (VI_Chunk *)data;
    VI_Video *video = VI_spCurrentVideoMgr_g->videos[chunk->slot];

    if (video) {
        VI_iAddDataToStreamRingBuffer(&video->ring, chunk);
    }
    VI_vReleaseStreamChunk(chunk);
}

void VI_vStopVideoSequence(VI_Video *video)
{
    if (video->playing) {
        video->playing = 0;
        D4_CHCR = 0;
        if (video->chunk) {
            VI_vReleaseStreamChunk(video->chunk);
            video->chunk = NULL;
        }
        while (!VI_boIsRingBufferEmpty(&video->ring)) {
            VI_vReleaseStreamChunk(VI_spGetDataFromRingBuffer(&video->ring));
        }
    }
}

void VI_vPlayVideoSequence(VI_Video *video)
{
    VI_vInitStreamRingBuffer(&video->ring);
    video->chunk = NULL;
    video->playing = 1;
    video->frame = -1;
    video->ended = 0;
#ifdef VERSION_RELEASE
    video->noData = 0;
#endif
    sceMpegReset(&video->mpeg);
    video->lastTime = TI_sReadCounter(0);
    VI_vInitialVideoSequenceFeed(video);
}

void VI_vManageVideo(void)
{
    VI_Video *video;
    s32 i;

    for (i = 0; i < 8; i++) {
        video = VI_spCurrentVideoMgr_g->videos[i];
        if (video && video->playing && VI_boIsPictureDue(video)) {
            video->lastTime = TI_sReadCounter(0);
#ifdef VERSION_RELEASE
            if (video->noData || sceMpegIsEnd(&video->mpeg)) {
#else
            if (sceMpegIsEnd(&video->mpeg)) {
#endif
                video->ended = 1;
                VI_vStopVideoSequence(video);
            } else if (sceMpegGetPicture(&video->mpeg, video->image, 0x38000) >= 0) {
                UAudio_Cycle();
                video->frame++;
                if (video->mpeg.frameCount == 0 && video->vram == -1) {
                    VI_vSetVideoSequenceWidthAndHeight(video, video->mpeg.width, video->mpeg.height);
                }
                PI_vStartMainLoadImageDmaList(&video->loader);
                PI_vWaitForEndOfLoadImage(&video->loader);
            }
        }
    }
}

void VI_vInitDisplayForFullScreenVideo(void)
{
    GsDispEnv env;

    Displ_WaitVBL();
    sceGsResetGraph(0, 1, 2, 0);
    sceGsSetDefDispEnv(&env, PSMCT24, 512, 448, 0, 0);
    sceGsPutDispEnv(&env);
}

void VI_vRestoreDisplayAfterFullScreenVideo(void)
{
    Displ_WaitVBL();
    sceGsResetGraph(0, 1, 2, 1);
    Displ_WaitVBL();
}

void VI_vInitDisplayStatesForFullScreenVideo(void)
{
    DL_vWaitForEndOfDrawing();
    DS_vClearCurrentBuffer();
    DL_vClearCurrentBuffer();
    DL_vSetCurrentDisplayList(0);
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    {
        s32 base;
        s32 width;

        DS_SetFrame(base = 0, width = 8, 0xFF00000001000000);
    }
    DS_SetPrimMode(PRMODE_TME);
    DS_SetMipBias(-4.0f);
    DS_SetZMask(1);
    DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
    DS_SetXYOffset(0x7000, 0x7200);
    DS_SetScissor(0.0f, 511.0f, 0.0f, 447.0f);
    {
        f32 ratio = 1.0f;

        PR_vSetCurrentFrameBuffer(512, 448, ratio, ratio);
    }
    PR_vSetCurrentViewport(0, 0, 512, 448);
    PR_gspCurrentPrimitiveMgr->color.x = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.y = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.z = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.w = 1.0f;
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    VI_spCurrentVideoMgr_g->savedAddMode = FO_eGetCurrentAddMode();
    FO_vSetCurrentAddMode(FO_ADD_DRAW);
    FO_vSetCurrentFrameBufferRatios(1.0f, 1.0f);
    {
        FO_FontMgr *mgr = FO_sgspCurrentFontMgr;
        mgr->current.colorIndex = 10;
    }
}

void VI_vRestoreDisplayStatesAfterFullScreenVideo(void)
{
    DL_vWaitForEndOfDrawing();
    DS_vClearCurrentBuffer();
    DL_vClearCurrentBuffer();
    DL_vSetCurrentDisplayList(0);
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    {
        f32 ratio = 1.0f;

        FO_vSetCurrentFrameBufferRatios(ratio, 0.5f);
    }
    FO_vSetCurrentAddMode(VI_spCurrentVideoMgr_g->savedAddMode);
    DS_SetZMaskBoth(0);
    DS_SetTestBoth(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_SetXYOffsetBoth(0x7000, 0x7900);
    PR_vSetCurrentFrameBuffer(512, 224, 1.0f, 0.5f);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vDisplayAllDisplayLists();
    DL_vWaitForEndOfDrawing();
}

static inline void DS_SetTex0Both(s64 tex0)
{
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->tex0 = tex0;
    context->clamp = 5;
    context->textureRegs = DS_TEXTURE_NO_MIPS_B;
    context->changed |= DS_CTX_TEXTURE;
    context++;
    context->tex0 = tex0;
    context->clamp = 5;
    context->textureRegs = DS_TEXTURE_NO_MIPS_B;
    context->changed |= DS_CTX_TEXTURE;
}

void VI_vPlayFullScreenVideoSequence(VI_Video *video, s32 (*callback)(VI_Video *video, void *arg), void *arg)
{
    Vec4 v[2];
    Vec4 uv[2];
    s64 time;
    s32 frame;
    u8 first = 1;

    VI_vInitDisplayForFullScreenVideo();
    VI_vInitDisplayStatesForFullScreenVideo();
    VI_vPlayVideoSequence(video);
    time = TI_sReadCounter(0);
    frame = -1;
    for (;;) {
        VI_iManageStreamProgress(video);
        VI_vManageVideo();
        if (callback && callback(video, arg)) {
            break;
        }
        if (video->ended) {
            break;
        }
        if (frame == video->frame) {
            continue;
        }
        frame = video->frame;
        DS_vClearCurrentBuffer();
        DL_vClearCurrentBuffer();
        PR_vClearCurrentBuffer();
        if (first) {
            f32 w;
            f32 h;
            f32 x;
            f32 y;
            f32 o;
            f32 k;

            w = video->width / 512.0f;
            h = video->height / 448.0f;
            x = (k = 0.5f) * ((o = 1.0f) - w);
            y = k * (o - h);
            DS_SetTex0Both((s64)video->vram | (s64)video->bufferWidth << 14 | (s64)video->format << 20 | (s64)video->log2Width << 26 | (s64)video->log2Height << 30 | 0x8000000400000000);
            Rect_Set(v, x, y, x + w, y + h);
            uv[0].x = 0.0f;
            uv[0].y = 0.0f;
            uv[0].z = 0.0f;
            uv[0].w = 1.0f;
            uv[1].x = video->maxU;
            uv[1].y = video->maxV;
            uv[1].z = 0.0f;
            uv[1].w = 1.0f;
            first = 0;
        }
        DS_vAddChangingStates();
        DS_FlushStates();
        PR_vAddPrimsToDisplayList(6, v, NULL, uv, 2);
        while (SECONDS_PER_COUNT * (f32)(s32)(TI_sReadCounter(0) - time) < 1.0f / 33.0f) {
        }
        Displ_WaitVBL();
        time = TI_sReadCounter(0);
        DL_vDisplayAllDisplayLists();
        DL_vWaitForEndOfDrawing();
    }
    VI_vStopVideoSequence(video);
#ifdef VERSION_RELEASE
    VI_vClearCurrentFrameBuffer(CLEAR_SLOW | CLEAR_FADE_AUDIO);
#else
    VI_vClearCurrentFrameBuffer(0, 1);
#endif
    VI_vRestoreDisplayStatesAfterFullScreenVideo();
    VI_vRestoreDisplayAfterFullScreenVideo();
}

#ifdef VERSION_RELEASE
void VI_vFadeToBlackAndStreamFullScreenVideoSequence(char *name, s32 (*callback)(VI_Video *video, void *arg),
                                                     void *arg, u8 flags)
{
    s32 stream;
    VI_Video *video;

    VI_vClearCurrentFrameBuffer(flags | CLEAR_SWAP);
    UAudio_SwitchAudio(0);
    Stream_StartMovieAudio();
    stream = Stream_OpenStreamFile(name, 0);
    if (stream != -1) {
        video = VI_spCreateVideoSequence();
        VI_spBindVideoSequence(0, video);
        VI_vPlayFullScreenVideoSequence(video, callback, arg);
        VI_vFreeVideoSequence(video);
        UAudio_SwitchAudio(0);
        Stream_CloseStreamFile(stream);
    }
    UAudio_SwitchAudio(1);
}
#else
void VI_vFadeToBlackAndStreamFullScreenVideoSequence(char *name, s32 (*callback)(VI_Video *video, void *arg),
                                                     void *arg, s32 slow)
{
    char lines[25][80];
    VI_Video *video;
    s32 stream;
    s32 n;

    VI_vClearCurrentFrameBuffer(1, slow);
    UAudio_SwitchAudio(0);
    Stream_StartMovieAudio();
    stream = Stream_OpenStreamFile(name, 0);
    if (stream < 0) {
        n = 0;
        sprintf(lines[n++], "VI_vFadeToBlackAndStreamFullScreenVideoSequence: Stream file not open properly");
        sprintf(lines[n++], "error code is %ld", stream);
        sprintf(lines[n++], "File name: %s", name);
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = n;
        ExceptionAlert();
    }
    if (stream != -1) {
        video = VI_spCreateVideoSequence();
        VI_spBindVideoSequence(0, video);
        VI_vPlayFullScreenVideoSequence(video, callback, arg);
        VI_vFreeVideoSequence(video);
        UAudio_SwitchAudio(0);
        Stream_CloseStreamFile(stream);
    }
    UAudio_SwitchAudio(1);
}
#endif

GLOBAL(VI_VideoMgr *VI_spCurrentVideoMgr_g);
GLOBAL(u8 VI_sVideoMgr_g[0x24]);
