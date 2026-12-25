/*
 * This file reads the stream files of the game from the disc in the background. It divides the
 * data into chunks, decompresses them and makes resources from them. Then it sends each
 * complete resource to the module that uses it. It also sends music, speech and movie sound to
 * the audio module. It selects random speech clips and keeps a queue of the clips to play.
 */

#include "ustream.h"

#include "llfileio.h"
#include "ucirc.h"
#include "umempool.h"
#include "umisc.h"
#include "urace.h"
#include "utrkinfo.h"
#include "uaudio.h"
#include "uobject3d.h"

#define ANNOUNCER_MAX_STATE 4

#define CLIP_TRANSFERRED 0x01
#define CLIP_READY       0x04
#define CLIP_DONE        0x08
#define CLIP_PLAYING     0x10
#define CLIP_STARTING    0x20
#define CLIP_LOADING     0x40

enum {
    STREAM_OFF,
    STREAM_PLAYING,
    STREAM_SUSPENDED,
    STREAM_PRIMING,
    STREAM_RESUMING
};

enum {
    FILE_LOADING_RESOURCE,
    FILE_LOADING_LAST,
    FILE_RESOURCE_READ,
    FILE_LAST_READ,
    FILE_READY,
    FILE_MISSION,
    FILE_MISSION_READ,
    FILE_AUDIO_VIDEO
};

#ifdef VERSION_RELEASE
extern s8 gStreamReadingStopped;
extern s32 gStreamNumBlocks;
extern s32 gMusicRestarted;
extern s32 gStreamReadErrors;
#endif
extern u8 gReadyMusicChunksBeingFreed;
extern u8 gReadyMovieAudioChunksBeingFreed;
extern u8 gLoadAlternateMusic;
extern StreamAudioChunk *pReadyMovieAudioChunks[MAX_READY_CHUNKS];
extern volatile s32 gReadyMovieAudioTail;
extern s32 gReadyMovieAudioHead;
extern u8 gMovieAudioStreamState;
extern s32 gNextMusicIndexToStream;
extern u32 gMusicPrimeCnt;
extern u8 gMusicStreamState;
extern StreamAudioChunk *pReadyMusicChunks[MAX_READY_CHUNKS];
extern volatile s32 gReadyMusicTail;
extern s32 gReadyMusicHead;
extern StreamChunk *pFinishedChunks[MAX_READY_CHUNKS];
extern volatile s32 gFinishedChunkTail;
extern s32 gFinishedChunkHead;
extern StreamInfo gStreamInfo;
extern s32 gStreamStartupTimer;
extern u8 gUrgentStreamWaiting;
extern s32 gLastAVClipLoaded;
extern u8 gVideoAudioClipMask;
#ifdef VERSION_RELEASE
extern s32 gAVClipDeadline;
#endif
extern Resource *gLastUnexecData;
extern Resource *gFirstUnexecData;
extern s8 gChannelHaveBeenReset;
extern volatile s8 gCDBusy;
extern s32 gNumOpenStreamFiles;
extern s32 gCurStreamFileIndex;
extern StreamFile gStrmCB[MAX_STREAM_FILES];
extern StreamBlock *gStreamBuffer;
extern Drive3DElem *gDrive3DElemHead;
extern MemPool *gDrive3DElemPool;
extern StreamParseInfo gParseInfo;
extern StreamBlock *gReservedHead;
extern StreamBlock *gFilledBufHead;
extern StreamBlock *gFreeBufHead;
extern s8 gFreeListProducerHead;
extern s8 gFilledListConsumerHead;
extern volatile s8 gFreeListConsumerHead;
extern volatile s8 gFilledListProducerHead;
extern StreamBlock *volatile gCurrentReadBuf;
extern StreamBlock *gFreeList[MAX_READY_CHUNKS];
extern StreamBlock *gFilledList[MAX_READY_CHUNKS];
extern s32 gNumPlayers;
extern u8 gFEndVRAMLoc;
extern char (*gSpecialInfoBuffer)[80];
extern s32 gSpecialInfoBufferLineNumber;

void ExceptionAlert(void);

#ifdef VERSION_RELEASE
#define NUM_STREAM_BLOCKS gStreamNumBlocks
#else
#define NUM_STREAM_BLOCKS 8
#endif

extern VoiceOverGroup gVoiceOverGroups[NUM_VOICE_OVER_GROUPS];

extern u8 TX_sboPatch_Texture_Discarding;
extern s8 gGamePauser;
extern u8 gOrderedCarResourcesToLoad[16];
extern u8 gInFrontEnd;
extern Variables *gGlobalsBuffer;
extern u8 *gRPNstrings;
extern u8 gGameStatus;
extern s32 gNumCarsInRace;
extern s32 gSimuTick;
extern s32 gGameTick;

static const u8 gStreamProbabilities[NUM_VOICE_OVER_GROUPS][4] = {
    { 100, 100, 100, 0 },
    { 100, 100, 100, 0 },
    { 40, 70, 100, 0 },
    { 20, 50, 80, 0 },
    { 100, 100, 100, 0 },
    { 100, 100, 100, 0 },
    { 100, 100, 100, 0 },
    { 100, 100, 100, 0 },
    { 25, 50, 75, 0 },
    { 100, 100, 100, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 100, 100, 100, 0 },
    { 100, 100, 100, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 100, 100, 100, 0 },
    { 100, 100, 100, 0 },
    { 25, 50, 75, 0 },
    { 15, 40, 65, 0 },
    { 15, 40, 65, 0 },
    { 30, 60, 80, 0 },
    { 100, 100, 100, 0 },
    { 20, 50, 80, 0 },
    { 20, 50, 80, 0 },
    { 20, 50, 80, 0 },
    { 20, 50, 80, 0 },
    { 20, 50, 80, 0 },
    { 20, 50, 80, 0 },
    { 20, 50, 80, 0 },
    { 30, 60, 80, 0 },
    { 30, 60, 80, 0 },
    { 30, 60, 80, 0 },
    { 30, 60, 80, 0 },
    { 100, 100, 100, 0 },
    { 25, 50, 75, 0 },
    { 100, 100, 100, 0 },
    { 25, 50, 75, 0 },
    { 25, 50, 75, 0 },
    { 20, 50, 80, 0 },
    { 100, 100, 100, 0 },
};

static const f32 gFrequencyMultipliers[4] = { 30.0f, 20.0f, 10.0f, 0.0f };

char *strcpy(char *dst, const char *src);
s32 strlen(const char *string);
void *Mem_cpy(void *dst, const void *src, s32 size);
s32 Variables_Parse(u8 *script, s32 a, s32 b, s32 c);

void VI_vStreamDispatch(StreamChunk *chunk);

s32 UAudio_GetAnnouncerVolumeToUse(void);
s32 UAudio_GetMusicVolume(void);
s32 UAudio_GetMusicVolumeToUse(void);
void UAudio_InitStreamingSound(s32 clip);
u8 UAudio_PlayStreamingSound(void);
void UAudio_SetAmbientStream(s32 id, void *stream);
void UAudio_SetStreamPlayer(s32 id, s32 player);
s32 UAudio_StartMovieAudio(void);
s32 UAudio_StartMusic(void);
u32 UAudio_TicksOfMusicStreamDataInSRAM(void);
s32 UAudio_TransferStreamDataToSpuRAM(StreamAudioChunk *chunk);

void CtrlFct_DownLoad(Resource *res);
s32 FE_AcceptCarTexture(void);
void FE_DownloadBackgroundImage(Resource *res);
void FE_DownloadCarImage(Resource *res);
void FE_DownloadCupImage(Resource *res);
void FE_DownloadGeneralImage(Resource *res);
void FE_DownloadIconData(Resource *res);
void FE_DownloadLocaleImage(Resource *res);
void FE_DownloadMemCardIcons(Resource *res);
void FE_DownloadMotionMask(Resource *res);
void FE_DownloadRLEData(Resource *res);
void FE_DownloadTexRData(Resource *res);
void FE_DownloadTrackImage(Resource *res);
void FE_DownloadTxfData(Resource *res);
void FO_vDownloadData(Resource *res);
void Kernel_DownloadInstance(Resource *res);
void Kernel_DownloadRPNstrings(Resource *res);
void Network_DownloadData(Resource *res);
void SupAct_DownLoad(Resource *res);
void TG_vDownloadData(Resource *res);
void UAudio_DownLoad(Resource *res);

STATIC void Stream_FreeReadyMusicChunks(void);
STATIC void Stream_FreeReadyMovieAudioChunks(void);
STATIC void Stream_FreeFinishedChunks(void);

#ifdef __MWERKS__
static inline s32 Stream_FloatToInt(f32 x)
{
    register s32 i;

    asm {
        cvt.w.s x, x
        mfc1 i, x
    }
    return i;
}
#else
#define Stream_FloatToInt(x) ((s32)(x))
#endif

STATIC void Stream_RecordDebugResourcesList(Resource *res)
{
    Circular_MemFreeFunc(res);
}

STATIC void addToFreeList(StreamBlock *block)
{
    block->usage = 0;
    if (!gFreeBufHead) {
        gFreeBufHead = block;
    } else {
        StreamBlock *last = gFreeBufHead;

        while (last->next) {
            last = last->next;
        }
        last->next = block;
    }
}

u8 Stream_ReturnEOFstate(void)
{
    return gStrmCB[gCurStreamFileIndex].eof;
}

STATIC void Stream_AssignStreamToAudioVideoFile(void)
{
    char name[0x40];
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];
    s32 len;

    strcpy(name, file->name);
    len = strlen(name);
    name[len - 5] = '.';
    name[len - 4] = 'A';
    name[len - 3] = 'V';
    if (gLoadAlternateMusic) {
        name[len - 2] = '2';
        name[len - 1] = 0;
    } else {
        name[len - 2] = 0;
    }
    File_Close(file->fd);
    file->dataSize = 0;
    file->blocksParsed = 0;
    file->started = 1;
    file->fd = File_Open(name);
    file->length = File_GetLength(file->fd);
    file->position = 0;
    file->eof = 1;
}

STATIC void Stream_AssignStreamToMissionFile(void)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];

    File_Close(file->fd);
    file->numBlocks = 0xFFFF;
    file->blocksParsed = 0;
    file->numMusicBlocks = 0;
    file->musicOffset = 0;
    file->dataSize = 0;
    file->started = 1;
    file->fd = File_Open(file->name);
    if (file->toc) {
        Resources_Del(((Resource **)file->toc)[-1]);
        file->toc = NULL;
    }
    file->length = File_GetLength(file->fd);
    file->position = 0;
    file->eof = 0;
}

#ifdef VERSION_RELEASE
STATIC void _readBufAsync(void)
{
    if (!gStreamReadingStopped) {
        StreamFile *file = &gStrmCB[gCurStreamFileIndex];
        StreamBlock *block = gFreeList[gFreeListConsumerHead];

        if (block && !file->eof && file->fd >= 0) {
            gFreeList[gFreeListConsumerHead] = 0;
            if (++gFreeListConsumerHead == NUM_STREAM_BLOCKS) {
                gFreeListConsumerHead = 0;
            }
            gCurrentReadBuf = block;
            gCurrentReadBuf->position = file->position;
            gCDBusy = 1;
            if (File_ReadAsync(file->fd, block->data, STREAM_BLOCK_SIZE, file->position) < 0) {
                gCDBusy = 0;
                gStreamReadErrors++;
                addToFreeList(gCurrentReadBuf);
            } else {
                gStreamReadErrors = 0;
            }
        }
    }
}
#else
STATIC void _readBufAsync(void)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];
    StreamBlock *block = gFreeList[gFreeListConsumerHead];

    if (block && !file->eof && file->fd >= 0) {
        gFreeList[gFreeListConsumerHead] = 0;
        if (++gFreeListConsumerHead == NUM_STREAM_BLOCKS) {
            gFreeListConsumerHead = 0;
        }
        gCurrentReadBuf = block;
        gCurrentReadBuf->position = file->position;
        gCDBusy = 1;
        if (File_ReadAsync(file->fd, block->data, STREAM_BLOCK_SIZE, file->position) < 0) {
            gCDBusy = 0;
            addToFreeList(gCurrentReadBuf);
        }
    }
}
#endif

STATIC void myAsyncReadCallback(s32 bytes, s32 error)
{
    u8 freed;
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];

    if (file->fd < 0) {
        gCDBusy = 0;
        return;
    }
#ifdef VERSION_RELEASE
    if (error) {
        error = 5;
    } else
#endif
        if (bytes != STREAM_BLOCK_SIZE) {
        error = 5;
    }
    if (file->position != gCurrentReadBuf->position) {
        error = 0xDEAD;
    } else if (file->length == bytes + file->position) {
        file->eof = 1;
        error = 0;
    }
    if (!error) {
        u8 isSwvr;

        file->position += bytes;
        if (file->blocksLeft > 0) {
            file->blocksLeft--;
            if (file->blocksLeft == 0) {
                file->blocksLeft = -1;
                file->eof = 1;
            }
        }
        isSwvr = ((StreamChunk *)gCurrentReadBuf->data)->u.tag == 'SWVR';
        freed = 0;
        if (isSwvr) {
            if (file->stream == -1) {
                file->firstMusicBlock = ((StreamSwvrChunk *)gCurrentReadBuf->data)->firstMusicBlock;
            } else if (file->started) {
                file->eof = 1;
                freed = 1;
                addToFreeList(gCurrentReadBuf);
            } else {
                file->started = 1;
            }
        }
        if (file->eof) {
            if (file->state == FILE_LOADING_RESOURCE) {
                file->state = FILE_RESOURCE_READ;
            } else if (file->state == FILE_LOADING_LAST) {
                file->state = FILE_LAST_READ;
            } else if (file->state == FILE_MISSION) {
                file->state = FILE_MISSION_READ;
            }
        }
        if (!freed) {
            gFilledList[gFilledListProducerHead] = gCurrentReadBuf;
            if (++gFilledListProducerHead == NUM_STREAM_BLOCKS) {
                gFilledListProducerHead = 0;
            }
        }
#ifdef VERSION_RELEASE
        gStreamReadErrors = 0;
#endif
    } else {
        addToFreeList(gCurrentReadBuf);
#ifdef VERSION_RELEASE
        gStreamReadErrors++;
#endif
    }
    gCurrentReadBuf = NULL;
    gCDBusy = 0;
}

STATIC s32 loadStreamChunk(void *arg, void *data)
{
    StreamShocChunk *chunk = data;
    s32 wanted;
    s32 extra;

    if (chunk->u.header.type == 'Csac') {
        wanted = 1;
        extra = ((chunk->u.header.script1Size + chunk->u.header.script2Size + 3) & ~3) + 8;
    } else {
        u8 *script2 = (u8 *)chunk->u.header.scripts + chunk->u.header.script1Size;

        extra = 0;
        wanted = Variables_Parse((u8 *)chunk->u.header.scripts, 0, -1, 0);
        if (wanted) {
            Variables_Parse(script2, 0, -1, 0);
        }
    }
    if (wanted) {
        Resource *res;
        s32 pad;

        if (chunk->u.header.type == 'txf ') {
            chunk->u.header.flags = 1;
        }
        if (chunk->u.header.type == 'Cpyr') {
            chunk->u.header.flags = 1;
        }
        if (chunk->u.header.type == 'Cact') {
            chunk->u.header.flags = 1;
        }
        pad = (extra + sizeof(Resource)) & 0x3F;
        if (pad) {
            pad = 0x40 - pad;
        } else {
            pad = 0;
        }
        ((StreamParseInfo *)arg)->res = res = Circular_MemAllocFunc(chunk->u.header.size + ((s32)(extra + 0x34) + pad),
                                                                    chunk->u.header.flags, 0x40);
#ifndef VERSION_RELEASE
        if (!((StreamParseInfo *)arg)->res) {
            u32 type = chunk->u.header.type;

            printf("%c%c%c%c-%d cannot be loaded\n", type >> 24 & 0xFF, type >> 16 & 0xFF, type >> 8 & 0xFF,
                   type & 0xFF, chunk->u.header.id);
            printf("Need to allocate %6d bytes but the biggest free block is %6d\n", chunk->u.header.size,
                   Circular_GetBiggerBlock());
        }
#endif
        res->unk_14 = 0;
        ((StreamParseInfo *)arg)->loaded = 0;
        Mem_cpy(&res->flags, &chunk->u.header, extra + 0x1C);
        res->data = (u8 *)(res + 1) + extra + pad;
        res->actorID = 0;
        res->destroy = NULL;
        res->next = NULL;
        res->prev = NULL;
    }
    return 0;
}

STATIC void moveFinishedDataToFreeList(void)
{
    StreamBlock *block = gFilledBufHead;

    gFilledBufHead = block->next;
    block->next = NULL;
    block->parsed = 0;
    if (block->usage > 0) {
        if (!gReservedHead) {
            gReservedHead = block;
        } else {
            StreamBlock *last = gReservedHead;

            while (last->next) {
                last = last->next;
            }
            last->next = block;
        }
    } else {
        addToFreeList(block);
    }
}

STATIC void addToDrive3DQueue(Resource *res)
{
    Drive3DElem *elem = AllocPoolMem(gDrive3DElemPool);

    if (elem) {
        elem->next = NULL;
        elem->res = res;
        if (!gDrive3DElemHead) {
            gDrive3DElemHead = elem;
        } else {
            Drive3DElem *last = gDrive3DElemHead;

            while (last->next) {
                last = last->next;
            }
            last->next = elem;
        }
    }
}

STATIC StreamBlock *fillBuffers(s32 takeFilled)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];
    StreamBlock *block;
    StreamBlock *filled;
    StreamBlock *last;

    if (!file->eof) {
        while ((block = gFreeBufHead) != 0) {
            gFreeBufHead = block->next;
            block->next = NULL;
            gFreeList[gFreeListProducerHead] = block;
            if (++gFreeListProducerHead == NUM_STREAM_BLOCKS) {
                gFreeListProducerHead = 0;
            }
        }
        if (gFreeList[gFreeListConsumerHead] && !gCDBusy) {
            _readBufAsync();
        }
    }
    if (takeFilled) {
        while ((filled = gFilledList[gFilledListConsumerHead]) != 0) {
            gFilledList[gFilledListConsumerHead] = 0;
            if (++gFilledListConsumerHead == NUM_STREAM_BLOCKS) {
                gFilledListConsumerHead = 0;
            }
            filled->next = NULL;
            last = gFilledBufHead;
            if (!last) {
                gFilledBufHead = filled;
            } else {
                while (last->next) {
                    last = last->next;
                }
                last->next = filled;
            }
        }
    }
    return gFilledBufHead;
}

s32 Stream_GetLoadingQuotient(void)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];

    if (file->numBlocks != 0xFFFF && file->numBlocks != 0) {
        s32 segment;

        if (gInFrontEnd) {
            return (file->blocksParsed << 10) / file->numBlocks;
        }
        segment = file->segment;
        if (segment == -2) {
            return 0x400;
        }
        if (segment == -1) {
            return (file->blocksParsed << 9) / file->numBlocks + 0x200;
        }
        if (segment == 0) {
            return (file->blocksParsed << 8) / file->numBlocks;
        }
        if (segment > gCarSetup.count) {
            segment = gCarSetup.count;
        }
        return (segment << 8) / gCarSetup.count + 0x100;
    }
    return file->quotient;
}

static inline void Stream_CopyBytes(u8 *to, u8 *from, u32 n)
{
    if ((u32)to & (u32)from & 1) {
        *to++ = *from++;
        n--;
    }
    if (!(((u32)to | (u32)from) & 1)) {
        u32 odd = n & 1;

        n >>= 1;
        while (n > 7) {
            s16 a = ((s16 *)from)[0];
            s16 b = ((s16 *)from)[1];
            s16 c = ((s16 *)from)[2];
            s16 d = ((s16 *)from)[3];
            s16 e = ((s16 *)from)[4];
            s16 f = ((s16 *)from)[5];
            s16 g = ((s16 *)from)[6];
            s16 h = ((s16 *)from)[7];

            n -= 8;
            ((s16 *)to)[0] = a;
            ((s16 *)to)[1] = b;
            ((s16 *)to)[2] = c;
            ((s16 *)to)[3] = d;
            ((s16 *)to)[4] = e;
            ((s16 *)to)[5] = f;
            ((s16 *)to)[6] = g;
            ((s16 *)to)[7] = h;
            to += 16;
            from += 16;
        }
        while (n) {
            n--;
            *(s16 *)to = *(s16 *)from;
            to += 2;
            from += 2;
        }
        if (odd) {
            *to = *from;
        }
    } else {
        while (n > 7) {
            s8 a = ((s8 *)from)[0];
            s8 b = ((s8 *)from)[1];
            s8 c = ((s8 *)from)[2];
            s8 d = ((s8 *)from)[3];
            s8 e = ((s8 *)from)[4];
            s8 f = ((s8 *)from)[5];
            s8 g = ((s8 *)from)[6];
            s8 h = ((s8 *)from)[7];

            n -= 8;
            ((s8 *)to)[0] = a;
            ((s8 *)to)[1] = b;
            ((s8 *)to)[2] = c;
            ((s8 *)to)[3] = d;
            ((s8 *)to)[4] = e;
            ((s8 *)to)[5] = f;
            ((s8 *)to)[6] = g;
            ((s8 *)to)[7] = h;
            to += 8;
            from += 8;
        }
        while (n) {
            n--;
            *(s8 *)to = *(s8 *)from;
            to++;
            from++;
        }
    }
}

static inline void Stream_FillBytes(u8 *dst, u8 value, u32 n)
{
    u8 *to;

    if (n < 0x20) {
        to = dst;
        while (n) {
            *to++ = value;
            n--;
        }
    } else {
        register u128 pattern;
        register u32 align;

        to = dst;
        align = (0x10 - (u32)to) & 0xF;
        while (0 < (s32)align) {
            *to++ = value;
            n--;
            align--;
        }
#ifdef __MWERKS__
        align = value << 8;
        align |= value;
        asm {
            pcpyh align, align
            pcpyld pattern, align, align
        }
#else
        pattern.lo = pattern.hi = value * 0x0101010101010101ULL;
#endif
        while (n > 0x3F)
        {
            ((u128 *)to)[0] = pattern;
            ((u128 *)to)[1] = pattern;
            ((u128 *)to)[2] = pattern;
            ((u128 *)to)[3] = pattern;
            to += 0x40;
            n -= 0x40;
        }
        while (n > 0xF) {
            *(u128 *)to = pattern;
            to += 0x10;
            n -= 0x10;
        }
        while (n) {
            *to++ = value;
            n--;
        }
    }
}

STATIC void Stream_DecompressChunk(u8 *src, u8 *dst, s32 size)
{
    s32 count;
    s32 n;
    u32 offset;

    size = (s32)(dst + size);

    do {
        u32 code;

        code = *src++ << 8;
        code |= *src++;
        if ((code & 0x8800) != 0x8800) {
            u8 *from;

            offset = code & 0xFFF;
            count = (code >> 12) & 7;
            if (count == 7) {
                count += *src++;
            }
            count += 3;
            from = dst - offset;
            if (!(code & 0x8000)) {
                Stream_CopyBytes(dst, from, count);
                dst += count;
            } else {
                from += 2;
                if (count >= 8) {
                    for (n = count / 8; n > 0; n--) {
                        u8 a = from[-7];
                        u8 b = from[-6];
                        u8 c = from[-5];
                        u8 d = from[-4];
                        u8 e = from[-3];
                        u8 f = from[-2];
                        u8 g = from[-1];
                        u8 h = from[0];

                        dst[0] = h;
                        dst[1] = g;
                        dst[2] = f;
                        dst[3] = e;
                        dst[4] = d;
                        dst[5] = c;
                        dst[6] = b;
                        dst[7] = a;
                        from -= 8;
                        dst += 8;
                    }
                }
                for (n = count & 7; n > 0; n--) {
                    *dst++ = *from--;
                }
            }
        } else {
            offset = (code >> 12) & 7;
            if (offset == 0) {
                count = code & 0x7FF;
                for (n = count; n > 0; n--) {
                    *dst++ = *src++;
                }
            } else {
                count = code & 0xFF;
                offset |= (code >> 5) & 0x38;
                count += 3;
                Stream_FillBytes(dst, *(dst - offset), count);
                dst += count;
            }
        }
    } while (dst < (u8 *)size);
}

STATIC void SM_ParseBufs(void)
{
    s32 size;
    StreamParseInfo *info;
    StreamFile *file;
    s32 n;
    StreamBlock *block;
    StreamChunk *chunk;

    if (!fillBuffers(1)) {
        return;
    }
    file = &gStrmCB[gCurStreamFileIndex];
    while (gFilledBufHead) {
        block = gFilledBufHead;
        file->blocksParsed++;
        while (block->parsed < STREAM_BLOCK_SIZE) {
            chunk = (StreamChunk *)((u8 *)block->data + block->parsed);
            size = chunk->size;
            switch (chunk->u.tag) {
            case 'SWVR':
                break;
            case 'SHOC': {
                StreamShocChunk *shoc = (StreamShocChunk *)chunk;

                if (shoc->kind == 'SHDR') {
                    if (loadStreamChunk(&gParseInfo, shoc)) {
                        return;
                    }
                } else if (shoc->kind == 'SDAT') {
                    block->parsed += 0x14;
                    size -= 0x14;
                    info = &gParseInfo;
                    if (info->res) {
                        if (info->res->size < info->loaded + size) {
                            n = info->res->size - info->loaded;
                        } else {
                            n = size;
                        }
                        Mem_cpy((u8 *)info->res->data + info->loaded, shoc->u.data, n);
                        info->loaded += n;
                        if (info->loaded == info->res->size) {
                            addToDrive3DQueue(info->res);
                            info->res = NULL;
                        }
                    }
                } else if (shoc->kind == 'Rdat') {
                    block->parsed += 0x14;
                    size -= 0x14;
                    info = &gParseInfo;
                    if (info->res) {
                        u8 *data = shoc->u.data;
                        s32 full;

                        full = *(s32 *)data;
                        data += 4;
                        Stream_DecompressChunk(data, (u8 *)info->res->data + info->loaded, full);
                        info->loaded += full;
                        if (info->loaded == info->res->size) {
                            addToDrive3DQueue(info->res);
                            info->res = NULL;
                        }
                    }
                }
                break;
            }
            case 'CTRL':
                if (file->numBlocks == 0xFFFF) {
                    StreamCtrlChunk *ctrl = (StreamCtrlChunk *)chunk;

                    file->numBlocks = ctrl->dataSize / STREAM_BLOCK_SIZE;
                    file->numMusicBlocks = ctrl->numMusicBlocks;
                    file->musicOffset = ctrl->musicOffset;
                    file->dataSize = ctrl->dataSize;
                }
                break;
            case 'VAGM': {
                StreamAudioChunk *audio = (StreamAudioChunk *)chunk;

                if (gMovieAudioStreamState) {
                    if (!pReadyMovieAudioChunks[gReadyMovieAudioTail]) {
                        pReadyMovieAudioChunks[gReadyMovieAudioTail] = audio;
                        if (++gReadyMovieAudioTail >= MAX_READY_CHUNKS) {
                            gReadyMovieAudioTail = 0;
                        }
                        block->usage++;
                        chunk->u.block = block;
                        if (gMovieAudioStreamState == STREAM_PRIMING) {
                            UAudio_StartMovieAudio();
                            gMovieAudioStreamState = STREAM_PLAYING;
                        }
                    }
                } else if (gMusicStreamState != STREAM_OFF && gMusicStreamState != STREAM_SUSPENDED) {
                    if (!pReadyMusicChunks[gReadyMusicTail]) {
                        pReadyMusicChunks[gReadyMusicTail] = audio;
                        if (++gReadyMusicTail >= MAX_READY_CHUNKS) {
                            gReadyMusicTail = 0;
                        }
                        block->usage++;
                        chunk->u.block = block;
                        if (gMusicStreamState == STREAM_PRIMING) {
                            gMusicPrimeCnt++;
                            if (gMusicPrimeCnt >= 2) {
                                if (!UAudio_StartMusic()) {
                                    Stream_StopMusicStreaming();
                                } else {
                                    gMusicStreamState = STREAM_PLAYING;
                                }
                            }
                        } else {
                            gMusicStreamState = STREAM_PLAYING;
                        }
                        if (gMusicStreamState) {
                            if (audio->index + 1 == audio->count && file->eof == 1) {
                                file->position = file->dataSize + file->musicOffset + file->firstMusicBlock * STREAM_BLOCK_SIZE;
                                file->eof = 0;
                            }
                        }
                    }
                }
                break;
            }
            case 'MPG2':
                block->usage++;
                chunk->u.block = block;
                VI_vStreamDispatch(chunk);
                break;
            case 'VAGB': {
                StreamAudioChunk *audio = (StreamAudioChunk *)chunk;

                gVideoAudioClipMask |= CLIP_TRANSFERRED;
                if (UAudio_TransferStreamDataToSpuRAM(audio)) {
                    block->usage++;
                    chunk->u.block = block;
                    if (audio->index == audio->count) {
                        gStreamStartupTimer = 0;
                        gVideoAudioClipMask |= CLIP_READY;
                        gVideoAudioClipMask &= ~CLIP_LOADING;
                        if (gUrgentStreamWaiting) {
                            gUrgentStreamWaiting = 0;
                            gVideoAudioClipMask |= CLIP_DONE;
                        }
#ifdef VERSION_RELEASE
                        if (gGamePauser == -1 || gMusicRestarted) {
#else
                        if (gGamePauser == -1) {
#endif
                            file->eof = 1;
                            Stream_StartMusic(1);
                        }
                    }
                }
                break;
            }
            case 'PADD':
                break;
            case 'FILL':
                block->parsed = STREAM_BLOCK_SIZE;
                continue;
            }
            block->parsed += size;
        }
        moveFinishedDataToFreeList();
        fillBuffers(0);
    }
}

STATIC void SM_FreeChunks(void)
{
    u32 i;

    for (i = 0; i < gStreamInfo.count1; i++) {
        SM_FreeChunk(gStreamInfo.chunks1[i]);
    }
    gStreamInfo.count1 = 0;
    for (i = 0; i < gStreamInfo.count2; i++) {
        SM_FreeChunk(gStreamInfo.chunks2[i]);
    }
    gStreamInfo.count2 = 0;
    gStreamInfo.unk_12 = 0;
    gStreamInfo.unk_13 = 0xFF;
}

STATIC Resource *Stream_GetDataElement(s32 parse)
{
    StreamFile *file;
    Drive3DElem *elem;
    Resource *res;

    if (parse) {
        SM_ParseBufs();
    }
    file = &gStrmCB[gCurStreamFileIndex];
    if (!gFilledBufHead) {
        if (file->state == FILE_RESOURCE_READ) {
            gStreamStartupTimer = 0;
            file->state = FILE_READY;
            if (gVideoAudioClipMask & CLIP_LOADING) {
                gVideoAudioClipMask &= ~CLIP_LOADING;
                if (gInFrontEnd) {
                    Stream_StartMusic(1);
                }
            }
        } else if (file->state == FILE_LAST_READ) {
            gStreamStartupTimer = 0;
            gVideoAudioClipMask &= ~CLIP_LOADING;
            Stream_AssignStreamToMissionFile();
            file->state = FILE_MISSION;
            file->quotient = 0x200;
            file->segment = -1;
        } else if (file->state == FILE_MISSION_READ) {
            file->segment = -2;
            gStreamStartupTimer = 0;
            gVideoAudioClipMask &= ~CLIP_LOADING;
            Stream_AssignStreamToAudioVideoFile();
            file->state = FILE_AUDIO_VIDEO;
        }
    }
    elem = gDrive3DElemHead;
    if (!elem) {
        return 0;
    }
    res = elem->res;
    gDrive3DElemHead = elem->next;
    ReturnPoolMem(gDrive3DElemPool, elem);
    return res;
}

void Stream_Progress(void)
{
    Resource *res;
    Resource *next;

    res = Stream_GetDataElement(1);
    while (res) {
        res->next = NULL;
        res->prev = NULL;
        if (gLastUnexecData) {
            gLastUnexecData->next = res;
            res->prev = gLastUnexecData;
            gLastUnexecData = res;
        } else {
            gFirstUnexecData = res;
            gLastUnexecData = res;
        }
        res = Stream_GetDataElement(0);
    }

    res = gFirstUnexecData;
    if (!res) {
        return;
    }
    do {
        next = res->next;
        if (gGameStatus != 4 || gInFrontEnd) {
            if (res->prev) {
                res->prev->next = next;
            } else {
                gFirstUnexecData = next;
                if (next) {
                    next->prev = NULL;
                }
            }
            if (res->next) {
                res->next->prev = res->prev;
            } else {
                gLastUnexecData = res->prev;
                if (gLastUnexecData) {
                    gLastUnexecData->next = NULL;
                }
            }
            res->scripts[0] += (s32)gRPNstrings;
            res->scripts[1] += (s32)gRPNstrings;
            res->scripts[2] += (s32)gRPNstrings;

            switch (res->key1) {
            case 'rscB':
                gResourceContext.begun = res->key2;
                Circular_MemFreeFunc(res);
                break;
            case 'rscE':
                gResourceContext.ended = res->key2;
                gResourceContext.stream = -1;
                gResourceContext.car++;
                Circular_MemFreeFunc(res);
                break;
            case 'RLst':
                Stream_RecordDebugResourcesList(res);
                break;
            case 'Cctr':
                switch (res->key2) {
                case 0:
                    gGameStatus = 2;
                    break;
                case 1:
                    gGameStatus = 4;
                    break;
                }
                Circular_MemFreeFunc(res);
                break;
            case 'o3d ':
                Object3D_DownloadData(res);
                break;
            case 'o3da':
                Object3D_DownloadDataArray(res);
                break;
            case 'Cact':
                Kernel_DownloadInstance(res);
                break;
            case 'RPNS':
                Kernel_DownloadRPNstrings(res);
                break;
            case 'Csac':
                SupAct_DownLoad(res);
                break;
            case 'Cfun':
                CtrlFct_DownLoad(res);
                break;
            case 'Ctos':
                Stream_DownLoadData(res);
                break;
            case 'txf ':
                if ((u32)res->key2 <= 9999) {
                    TG_vDownloadData(res);
                } else {
                    if (gInFrontEnd) {
#ifdef VERSION_RELEASE
                        s32 slot;

                        TX_sboPatch_Texture_Discarding = 0;
                        slot = FE_AcceptCarTexture();
                        if (slot >= 0) {
                            res->key2 = slot + 2;
#else
                        TX_sboPatch_Texture_Discarding = 0;
                        res->key2 = gFEndVRAMLoc + 2;
                        if (FE_AcceptCarTexture()) {
#endif
                            TG_vDownloadData(res);
                        } else {
                            Circular_MemFreeFunc(res);
                        }
                    } else {
                        res->key2 = gOrderedCarResourcesToLoad[gResourceContext.car] + 2;
                        if (gCarSetup.cars[gOrderedCarResourcesToLoad[gResourceContext.car]].flags & CAR_DISCARD_TEXTURES) {
                            TX_sboPatch_Texture_Discarding = 1;
                        }
                        TG_vDownloadData(res);
                        TX_sboPatch_Texture_Discarding = 0;
                    }
                }
                break;
            case 'obf ':
                TrkInfo_DownloadTrackMesh(res);
                break;
            case 'gmd ':
                TrkInfo_DownloadTrack(res);
                break;
            case 'sfn ':
                FO_vDownloadData(res);
                break;
            case 'Cnet':
                Network_DownloadData(res);
                break;
#ifdef VERSION_RELEASE
            case 'Ceng':
            case 'Cshd':
#else
            case 'Cshd':
            case 'Ceng':
#endif
            case 'Cvkh':
            case 'Cvkb':
                UAudio_DownLoad(res);
                break;
            case 'txf2':
                FE_DownloadTxfData(res);
                break;
            case 'Bimg':
                FE_DownloadBackgroundImage(res);
                break;
            case 'Mask':
                FE_DownloadMotionMask(res);
                break;
            case 'Limg':
                FE_DownloadLocaleImage(res);
                break;
            case 'Timg':
                FE_DownloadTrackImage(res);
                break;
            case 'Cimg':
                FE_DownloadCupImage(res);
                break;
            case 'CarI':
                FE_DownloadCarImage(res);
                break;
            case 'Gimg':
                FE_DownloadGeneralImage(res);
                break;
            case 'McIc':
                FE_DownloadMemCardIcons(res);
                break;
            case 'RleD':
                FE_DownloadRLEData(res);
                break;
            case 'TxtR':
                FE_DownloadTexRData(res);
                break;
            case 'ico ':
                FE_DownloadIconData(res);
                break;
            default:
                Circular_MemFreeFunc(res);
                break;
            }
        }
        res = next;
    } while (res);
}

void SM_IncreaseChunkUsage(StreamChunk *chunk)
{
    chunk->u.block->usage++;
}

void SM_FreeChunk(StreamChunk *chunk)
{
    StreamBlock *block = chunk->u.block;
    StreamBlock *prev;

    block->usage--;
    prev = gReservedHead;
    if (!prev) {
        return;
    }
    while ((block = prev->next) != 0) {
        if (block->usage == 0) {
            prev->next = block->next;
            block->next = NULL;
            addToFreeList(block);
        } else {
            prev = block;
        }
    }
    block = gReservedHead;
    if (block->usage == 0) {
        gReservedHead = block->next;
        block->next = NULL;
        addToFreeList(block);
    }
}

void Stream_AudioStreamDone(void)
{
    gVideoAudioClipMask &= ~CLIP_PLAYING;
    if (!(gVideoAudioClipMask & (CLIP_PLAYING | CLIP_STARTING))) {
        gVideoAudioClipMask |= CLIP_DONE;
    }
#ifdef VERSION_RELEASE
    gAVClipDeadline = 0;
#endif
}

s32 Stream_GetAVClip(s32 *clip)
{
    Stream_FreeFinishedChunks();
    if (clip) {
        *clip = gLastAVClipLoaded;
    }
    if (!(gVideoAudioClipMask & CLIP_READY)) {
        return 0;
    }
    if (gVideoAudioClipMask & CLIP_DONE) {
        return 0;
    }
    if (!(gVideoAudioClipMask & (CLIP_PLAYING | CLIP_STARTING))) {
        u8 playing;

        gVideoAudioClipMask |= CLIP_PLAYING | CLIP_STARTING;
        UAudio_InitStreamingSound(gLastAVClipLoaded);
        playing = UAudio_PlayStreamingSound();
#ifdef VERSION_RELEASE
        gAVClipDeadline = gSimuTick + 13200;
#endif
        gVideoAudioClipMask &= ~CLIP_STARTING;
        if (!playing) {
            Stream_AudioStreamDone();
        }
    }
    return 0;
}

s32 Stream_RequestPlayBack(s32 stream, s32 player, s32 onlyIfIdle)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];
    s32 i;

    if (onlyIfIdle) {
        if (file->numRequests > 0) {
            return 0;
        }
        if (gVideoAudioClipMask & (CLIP_PLAYING | CLIP_STARTING | CLIP_LOADING)) {
            return 0;
        }
    }
    if (gGameStatus > ANNOUNCER_MAX_STATE || !UAudio_GetAnnouncerVolumeToUse()) {
        return 0;
    }
    if (file->numRequests >= PLAYBACK_QUEUE_SIZE) {
        return 0;
    }
    i = (file->firstRequest + file->numRequests) & (PLAYBACK_QUEUE_SIZE - 1);
    file->requests[i].stream = stream;
    file->requests[i].ambient = 0;
    file->requests[i].player = player;
    file->numRequests++;
    return 1;
}

void Stream_RequestUrgentPlayBack(s32 stream, s32 player)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];
    s32 i;

    if (gGameStatus > ANNOUNCER_MAX_STATE || !UAudio_GetAnnouncerVolumeToUse()) {
        return;
    }
    if (file->numRequests <= 0 && !(gVideoAudioClipMask & (CLIP_PLAYING | CLIP_STARTING | CLIP_LOADING))) {
        Stream_RequestPlayBack(stream, player, 0);
        return;
    }
    if (gVideoAudioClipMask & CLIP_LOADING) {
        gUrgentStreamWaiting = 1;
    } else {
        Stream_FlushChannel();
    }
    i = file->firstRequest - 1;
    if (i < 0) {
        i = PLAYBACK_QUEUE_SIZE - 1;
    }
    file->requests[i].stream = stream;
    file->requests[i].ambient = 0;
    file->requests[i].player = player;
    file->firstRequest = i;
    if (file->numRequests <= PLAYBACK_QUEUE_SIZE - 1) {
        file->numRequests++;
    }
}

s32 Stream_RequestAmbientPlayBack(s32 stream, void *ambientStream, s32 force)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];
    s32 i;

    if (!force) {
        if (file->numRequests > 0) {
            return 0;
        }
        if (gVideoAudioClipMask & (CLIP_PLAYING | CLIP_STARTING | CLIP_LOADING)) {
            return 0;
        }
    }
    if (gGameStatus > ANNOUNCER_MAX_STATE) {
        return 0;
    }
    if (!force || file->numRequests <= 0) {
        i = (file->firstRequest + file->numRequests) & (PLAYBACK_QUEUE_SIZE - 1);
        file->requests[i].stream = stream;
        file->requests[i].ambient = 1;
        file->requests[i].player = 0;
        file->requests[i].ambientStream = ambientStream;
        file->numRequests++;
    } else {
        Stream_FlushChannel();
        i = file->firstRequest - 1;
        if (i < 0) {
            i = PLAYBACK_QUEUE_SIZE - 1;
        }
        file->requests[i].stream = stream;
        file->requests[i].ambient = 1;
        file->requests[i].player = 0;
        file->requests[i].ambientStream = ambientStream;
        file->firstRequest = i;
        if (file->numRequests <= PLAYBACK_QUEUE_SIZE - 1) {
            file->numRequests++;
        }
    }
    return 1;
}

STATIC u8 Stream_CheckIfThereIsEnoughMusicInSRAM(void)
{
    u8 enough;

    if (gMusicStreamState == STREAM_PRIMING || gMusicStreamState == STREAM_RESUMING) {
        return 0;
    }
    if (gMusicStreamState) {
        if (UAudio_TicksOfMusicStreamDataInSRAM() > 0x918) {
            enough = 1;
        } else {
            enough = 0;
        }
    } else {
        enough = 1;
    }
    return enough;
}

void Stream_ClearPlaybackQueue(void)
{
    s32 index = gCurStreamFileIndex;

    if (index >= 0) {
        gStrmCB[index].numRequests = 0;
        gStrmCB[index].firstRequest = 0;
    }
}

void Stream_StartPossiblePlayBack(void)
{
    s32 stream;
    StreamFile *file;

#ifdef VERSION_RELEASE
    if (gGameStatus != 4 || (gInFrontEnd && gSimuTick <= 299)) {
        return;
    }
    if (gAVClipDeadline && gSimuTick > gAVClipDeadline) {
        Stream_FlushChannel();
        return;
    }
#endif
    file = &gStrmCB[gCurStreamFileIndex];
    if (file->numRequests <= 0) {
        return;
    }
    if (gVideoAudioClipMask & (CLIP_PLAYING | CLIP_STARTING | CLIP_LOADING)) {
        return;
    }
    stream = file->requests[file->firstRequest].stream;
    if (file->requests[file->firstRequest].ambient) {
        UAudio_SetAmbientStream(stream, file->requests[file->firstRequest].ambientStream);
        UAudio_SetStreamPlayer(stream, file->requests[file->firstRequest].player);
    } else {
        UAudio_SetAmbientStream(-1, 0);
        UAudio_SetStreamPlayer(stream, file->requests[file->firstRequest].player);
    }
    if (stream == gLastAVClipLoaded) {
        gVideoAudioClipMask &= ~CLIP_DONE;
    } else {
        if (gMusicStreamState == STREAM_PRIMING) {
            return;
        }
        if (Stream_CheckIfThereIsEnoughMusicInSRAM() != 1) {
            return;
        }
        if (gMusicStreamState != STREAM_SUSPENDED && gMusicStreamState != STREAM_OFF) {
            file->eof = 1;
            Stream_FreeReadyMusicChunks();
            Stream_FreeFinishedChunks();
            gMusicStreamState = STREAM_SUSPENDED;
        }
#ifdef VERSION_RELEASE
        gStreamStartupTimer = gGameTick + 0x20D0;
#else
        gStreamStartupTimer = gGameTick + 0x41A0;
#endif
        gVideoAudioClipMask = CLIP_LOADING;
        gLastAVClipLoaded = stream;
        gUrgentStreamWaiting = 0;
        SM_FreeChunks();
    }
    file->firstRequest = (file->firstRequest + 1) & (PLAYBACK_QUEUE_SIZE - 1);
    file->numRequests--;
    gChannelHaveBeenReset = 0;
#ifdef VERSION_RELEASE
    if (gVideoAudioClipMask != CLIP_LOADING) {
        Stream_GetAVClip(0);
    } else {
#else
    if (gVideoAudioClipMask == CLIP_LOADING) {
#endif
        StreamTocEntry *entry;

        entry = &file->toc->entries[stream];
        file->started = 0;
        file->eof = 0;
        file->stream = stream;
        file->position = file->dataSize + entry->offset;
        file->blocksLeft = *(u16 *)&entry->size;
    }
}

s32 Stream_StartLoadingResource(s32 stream, s32 last)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];

    if (file->state == FILE_READY || file->state == FILE_MISSION) {
        StreamTocEntry *entry;

        if (gMusicStreamState == STREAM_PRIMING) {
            return 0;
        }
        if (!Stream_CheckIfThereIsEnoughMusicInSRAM()) {
            return 0;
        }
        if (gMusicStreamState != STREAM_SUSPENDED && gMusicStreamState != STREAM_OFF) {
            file->eof = 1;
            Stream_FreeReadyMusicChunks();
            Stream_FreeFinishedChunks();
            gMusicStreamState = STREAM_SUSPENDED;
        }
        gStreamStartupTimer = 0x7FFFFFFF;
        gVideoAudioClipMask = CLIP_LOADING;
        gUrgentStreamWaiting = 0;
        SM_FreeChunks();
        gChannelHaveBeenReset = 0;
        file->state = last ? FILE_LOADING_LAST : FILE_LOADING_RESOURCE;
        file->segment++;
        entry = &file->toc->entries[stream];
        file->started = 0;
        file->eof = 0;
        file->stream = stream;
        file->position = file->dataSize + entry->offset;
        file->blocksLeft = *(u16 *)&entry->size;
        return 1;
    }
    return 0;
}

void Stream_FlushChannel(void)
{
    if (!gChannelHaveBeenReset) {
        gChannelHaveBeenReset = 1;
        UAudio_StopStreamingSound();
        gStreamStartupTimer = 0;
        gUrgentStreamWaiting = 0;
        gVideoAudioClipMask &= ~CLIP_STARTING;
        gVideoAudioClipMask |= CLIP_DONE;
    }
}

void Stream_DownLoadData(Resource *res)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];
    StreamTocEntry *entry;
    s32 i;

    Resources_Add(res);
    file->toc = Resources_GetDataInBuffer(res->data, res->size, 'tTOS', res->key2);
    ((Resource **)file->toc)[-1] = res;
    for (i = 0; i < NUM_VOICE_OVER_GROUPS; i++) {
        gVoiceOverGroups[i].first = 0;
        gVoiceOverGroups[i].count = 0;
        gVoiceOverGroups[i].last = -1;
        gVoiceOverGroups[i].lastTime = -10000;
    }
    for (i = 0, entry = file->toc->entries; i < file->toc->count; entry++, i++) {
        entry->size /= STREAM_BLOCK_SIZE;
        if (entry->group >= 0 && entry->group <= NUM_VOICE_OVER_GROUPS - 1) {
            VoiceOverGroup *group = &gVoiceOverGroups[entry->group];

            s32 count = group->count;

            if (count == 0) {
                group->first = i;
            }
            group->count = count + 1;
        }
    }
}

#ifdef VERSION_RELEASE
s32 Stream_GetRandomStreamIndex(u8 group, s32 interval)
{
    VoiceOverGroup *g;
    s32 count;
    s32 category;
    s32 wait;
    s32 frequency;
    s32 now;
    s32 i;

    if (gGlobalsBuffer->voiceFrequency < 0) {
        return -1;
    }
    if (gNumCarsInRace == 1) {
        return -1;
    }
    category = group;
    g = &gVoiceOverGroups[category];
    count = g->count;
    if (count <= 0) {
        return -1;
    }
    if ((u32)Misc_Rand2() % 100 > gStreamProbabilities[category][frequency = gGlobalsBuffer->voiceFrequency]) {
        return -1;
    }
    wait = interval * 1200;
    now = gSimuTick;
    wait += Stream_FloatToInt(1200.0f * gFrequencyMultipliers[frequency]);
    if (wait > now - g->lastTime) {
        return -1;
    }
    g->lastTime = now;
    if (count == 1) {
        i = 0;
    } else {
        i = (s32)((u32)Misc_Rand2() >> 1) % count;
        if (i == g->last) {
            i++;
            if (i == count) {
                i = 0;
            }
        }
    }
    g->last = i;
    return g->first + i;
}
#else
s32 Stream_GetRandomStreamIndex(u8 group, s32 interval)
{
    VoiceOverGroup *g;
    s32 count;
    s32 category;
    s32 wait;
    s32 frequency;
    s32 now;
    s32 i;

    frequency = gGlobalsBuffer->voiceFrequency;
    if (frequency < 0) {
        return -1;
    }
    if (gNumCarsInRace == gNumPlayers) {
        return -1;
    }
    category = group;
    g = &gVoiceOverGroups[category];
    count = g->count;
    if (count <= 0) {
        return -1;
    }
    wait = interval * 1200;
    now = gSimuTick;
    wait += Stream_FloatToInt(1200.0f * gFrequencyMultipliers[frequency]);
    if (wait > now - g->lastTime) {
        return -1;
    }
    g->lastTime = now;
    if ((u32)Misc_Rand2() % 100 > gStreamProbabilities[category][gGlobalsBuffer->voiceFrequency]) {
        return -1;
    }
    if (count == 1) {
        i = 0;
    } else {
        i = (s32)((u32)Misc_Rand2() >> 1) % count;
        if (i == g->last) {
            i++;
            if (i == count) {
                i = 0;
            }
        }
    }
    g->last = i;
    return g->first + i;
}
#endif

s32 Stream_GetFirstStreamIndexForCategory(u8 category)
{
    VoiceOverGroup *group = &gVoiceOverGroups[category];

    return group->count <= 0 ? -1 : group->first;
}

void Stream_CloseModule(void)
{
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];
    s32 fd = file->fd;

    file->fd = -1;
    Stream_FlushChannel();
    SM_FreeChunks();
    file->length = 0;
    file->position = 0;
    file->numMusicBlocks = 0;
    file->musicOffset = 0;
    file->dataSize = 0;
    file->firstMusicBlock = 0;
    if (gDrive3DElemPool) {
        DeleteMemPool(gDrive3DElemPool);
        gDrive3DElemPool = NULL;
    }
    while (gCDBusy) {
    }
    file->fd = fd;
    Stream_CloseStreamFile(gCurStreamFileIndex);
    file->fd = -1;
}

s32 Stream_CloseStreamFile(s32 index)
{
    if (index > gNumOpenStreamFiles || index < 0) {
        return -1;
    }
    if (gCurStreamFileIndex > index) {
        return -1;
    }
    if (gCDBusy) {
        return -1;
    }
    if (gFilledBufHead && index > 0) {
        return -1;
    }
    if (gReservedHead && index > 0) {
        return -1;
    }
    if (File_Close(gStrmCB[index].fd)) {
        return -1;
    }
    gCurStreamFileIndex--;
    gNumOpenStreamFiles--;
    return index;
}

#ifdef VERSION_RELEASE
void Stream_FinishReading(void)
{
    gStreamReadingStopped = 1;
    do {
        Stream_Progress();
    } while (gCDBusy);
    gStreamReadingStopped = 0;
}
#endif

s32 Stream_OpenStreamFile(const char *name, u8 global)
{
    s32 index;
    StreamFile *file;
    const char *fileName;

#ifdef VERSION_RELEASE
    if (gFilledList[gFilledListConsumerHead]) {
        return -0x69;
    }
#endif
    if (gCDBusy) {
        return -0x68;
    }
    if (gFilledBufHead) {
        return -0x67;
    }
    if (gReservedHead) {
        return -0x66;
    }
    if (gNumOpenStreamFiles > 0) {
        if (gNumOpenStreamFiles >= MAX_STREAM_FILES) {
            return -0x65;
        }
        index = gNumOpenStreamFiles;
    } else {
        index = 0;
    }
    file = &gStrmCB[index];
    file->blocksLeft = -1;
    file->toc = NULL;
    file->position = 0;
    file->eof = 0;
    file->started = 1;
    file->blocksParsed = 0;
    file->numBlocks = 0xFFFF;
    file->quotient = 0;
    file->segment = 0;
    file->numMusicBlocks = 0;
    file->musicOffset = 0;
    file->dataSize = 0;
    file->firstMusicBlock = 0;
    file->stream = -2;
    file->numRequests = 0;
    file->firstRequest = 0;
    file->state = FILE_LOADING_RESOURCE;
    strcpy(file->name, name);
    if (global) {
        fileName = "GLBLDATA.PS2";
    } else {
        fileName = name;
    }
    file->fd = File_Open(fileName);
    if (file->fd < 0) {
        return file->fd;
    }
    file->length = File_GetLength(file->fd);
    gCurStreamFileIndex = index;
    gNumOpenStreamFiles++;
    return index;
}

#ifdef VERSION_RELEASE
void Stream_InitModule(const char *name, s32 numBlocks)
#else
void Stream_InitModule(const char *name)
#endif
{
    StreamBlock *block;
    StreamBlock *prev;
    s32 i;
#ifndef VERSION_RELEASE
    s32 error;
    char lines[25][80];
#endif

#ifdef VERSION_RELEASE
    gStreamNumBlocks = numBlocks;
    gMusicRestarted = 0;
    gAVClipDeadline = 0;
#endif
    gFirstUnexecData = NULL;
    gLastUnexecData = NULL;
    File_SetAsyncCallbackFunction(myAsyncReadCallback);
    gStreamInfo.count1 = 0;
    gStreamInfo.count2 = 0;
    gStreamInfo.unk_12 = 0;
    gStreamInfo.unk_13 = 0xFF;
    gCDBusy = 0;
    gCurrentReadBuf = NULL;
    gFilledListProducerHead = 0;
    gVideoAudioClipMask = 0;
    gUrgentStreamWaiting = 0;
    gStreamStartupTimer = 0;
    gLastAVClipLoaded = -1;
    gChannelHaveBeenReset = 0;
    gFilledListConsumerHead = 0;
    gFreeListConsumerHead = 0;
    gFreeListProducerHead = 0;
    for (i = 0; i < NUM_STREAM_BLOCKS; i++) {
        gFilledList[i] = NULL;
        gFreeList[i] = NULL;
    }
    gDrive3DElemPool = NULL;
    gStreamBuffer = Circular_MemAllocFunc(NUM_STREAM_BLOCKS * sizeof(StreamBlock), 2, 0x40);
    block = gStreamBuffer;
    prev = NULL;
    i = NUM_STREAM_BLOCKS;
    do {
        block->next = prev;
        block->parsed = 0;
        block->usage = 0;
        prev = block;
        block++;
    } while (--i);
    gFreeBufHead = prev;
    gFilledBufHead = NULL;
    gReservedHead = NULL;
    gParseInfo.res = NULL;
    gDrive3DElemHead = NULL;
    gDrive3DElemPool = CreateMemPoolFunc(0x200, sizeof(Drive3DElem), 1);
    for (i = 0; i < MAX_READY_CHUNKS; i++) {
        pFinishedChunks[i] = NULL;
    }
    gFinishedChunkHead = 0;
    gFinishedChunkTail = 0;
    for (i = 0; i < MAX_READY_CHUNKS; i++) {
        pReadyMusicChunks[i] = NULL;
    }
    gReadyMusicHead = 0;
    gReadyMusicTail = 0;
    gMusicStreamState = STREAM_OFF;
    gNextMusicIndexToStream = 0;
    for (i = 0; i < MAX_READY_CHUNKS; i++) {
        pReadyMovieAudioChunks[i] = NULL;
    }
    gReadyMovieAudioHead = 0;
    gReadyMovieAudioTail = 0;
    gMovieAudioStreamState = STREAM_OFF;
    gNumOpenStreamFiles = 0;
    for (i = 0; i < 4; i++) {
#ifdef VERSION_RELEASE
        if (Stream_OpenStreamFile(name, !gInFrontEnd) >= 0) {
            break;
        }
    }
#else
        error = Stream_OpenStreamFile(name, !gInFrontEnd);
        if (error >= 0) {
            return;
        }
    }
    i = 0;
    sprintf(lines[i++], "Stream_InitModule");
    sprintf(lines[i++], "cannot open %s, error is %ld", name, error);
    gSpecialInfoBuffer = lines;
    gSpecialInfoBufferLineNumber = i;
    ExceptionAlert();
#endif
}

void Stream_StartMusic(s32 checkVolume)
{
#ifdef VERSION_RELEASE
    s32 volume = checkVolume ? UAudio_GetMusicVolume() : 1;
#else
    s32 volume = checkVolume ? UAudio_GetMusicVolumeToUse() : 1;
#endif
    StreamFile *file = &gStrmCB[gCurStreamFileIndex];

    if (file->numMusicBlocks && volume > 0 && file->eof) {
        if (!(gVideoAudioClipMask & CLIP_LOADING)) {
            if (!gMusicStreamState) {
                gMusicPrimeCnt = 0;
                gMusicStreamState = STREAM_PRIMING;
            } else {
                gMusicStreamState = STREAM_RESUMING;
            }
            file->position = file->dataSize + file->musicOffset + gNextMusicIndexToStream * STREAM_BLOCK_SIZE;
            file->stream = -1;
            file->eof = 0;
        }
    } else if (!UAudio_GetMusicVolumeToUse() && Stream_IsMusicActive() == 1) {
        UAudio_StopStreamingMusic(0);
    }
}

void Stream_UpdateMusic(void)
{
    Stream_FreeFinishedChunks();
    if (gStreamStartupTimer && gGameTick > gStreamStartupTimer) {
        gStreamStartupTimer = 0;
        Stream_FlushChannel();
        if (gVideoAudioClipMask & CLIP_LOADING) {
            gVideoAudioClipMask = 0;
            gLastAVClipLoaded = -1;
        }
        /*
         * PROBABLE BUG (release and prototype): After a speech clip fails to load in time, this sets the file state
         * to 'mission data' although the audio file is open. The number of blocks that remain of the clip also stays
         * in blocksLeft. When this number of music blocks is read, or at the end of the music, the game opens the
         * audio file again and stops the read. Music and new speech clips then stop until the player pauses and
         * continues the game.
         */
        gStrmCB[gCurStreamFileIndex].state = FILE_MISSION;
#ifdef VERSION_RELEASE
        if (gGamePauser == -1 || gMusicRestarted) {
#else
        if (gGamePauser == -1) {
#endif
            if (gMusicStreamState == STREAM_SUSPENDED || gMusicStreamState == STREAM_OFF) {
                gStrmCB[gCurStreamFileIndex].eof = 1;
                Stream_StartMusic(1);
            }
        }
    }
}

#ifdef VERSION_RELEASE
void Stream_RestartMusic(void)
{
    gMusicRestarted = 1;
}
#endif

StreamAudioChunk *Stream_GetNextMusicChunk(void)
{
    StreamAudioChunk **slot;
    StreamAudioChunk *chunk;

    if (gReadyMusicChunksBeingFreed == 1) {
        return 0;
    }
    slot = &pReadyMusicChunks[gReadyMusicHead];
    chunk = *slot;
    if (chunk) {
        gNextMusicIndexToStream = chunk->index + 1;
        if (gNextMusicIndexToStream >= chunk->count) {
            gNextMusicIndexToStream = gStrmCB[gCurStreamFileIndex].firstMusicBlock;
        }
        *slot = NULL;
        if (++gReadyMusicHead >= MAX_READY_CHUNKS) {
            gReadyMusicHead = 0;
        }
    }
    return chunk;
}

STATIC void Stream_FreeReadyMusicChunks(void)
{
    StreamAudioChunk *chunk;

    if (gMusicStreamState) {
        gReadyMusicChunksBeingFreed = 1;
        while ((chunk = pReadyMusicChunks[gReadyMusicHead]) != NULL) {
            Stream_FreeFinishedChunk(&chunk->head);
            pReadyMusicChunks[gReadyMusicHead] = NULL;
            if (++gReadyMusicHead >= MAX_READY_CHUNKS) {
                gReadyMusicHead = 0;
            }
        }
        gReadyMusicChunksBeingFreed = 0;
    }
}

void Stream_StopMusicStreaming(void)
{
    if (gMusicStreamState) {
        if (!(gVideoAudioClipMask & CLIP_LOADING)) {
            gStrmCB[gCurStreamFileIndex].eof = 1;
        }
        Stream_FreeReadyMusicChunks();
        gMusicStreamState = STREAM_OFF;
    }
}

u8 Stream_IsMusicActive(void)
{
    return gMusicStreamState == STREAM_OFF ? 0 : 1;
}

void Stream_StartMovieAudio(void)
{
    gMovieAudioStreamState = STREAM_PRIMING;
}

void Stream_UpdateMovieAudio(void)
{
    Stream_FreeFinishedChunks();
}

void Stream_StopMovieAudioStreaming(void)
{
    if (gMovieAudioStreamState) {
        Stream_FreeReadyMovieAudioChunks();
        gMovieAudioStreamState = STREAM_OFF;
    }
}

StreamAudioChunk *Stream_GetNextMovieAudioChunk(void)
{
    StreamAudioChunk **slot;
    StreamAudioChunk *chunk;

    if (gReadyMovieAudioChunksBeingFreed == 1) {
        return 0;
    }
    slot = &pReadyMovieAudioChunks[gReadyMovieAudioHead];
    chunk = *slot;
    if (chunk) {
        *slot = NULL;
        if (++gReadyMovieAudioHead >= MAX_READY_CHUNKS) {
            gReadyMovieAudioHead = 0;
        }
    }
    return chunk;
}

STATIC void Stream_FreeReadyMovieAudioChunks(void)
{
    StreamAudioChunk *chunk;

    if (gMovieAudioStreamState) {
        gReadyMovieAudioChunksBeingFreed = 1;
        while ((chunk = pReadyMovieAudioChunks[gReadyMovieAudioHead]) != NULL) {
            Stream_FreeFinishedChunk(&chunk->head);
            pReadyMovieAudioChunks[gReadyMovieAudioHead] = NULL;
            if (++gReadyMovieAudioHead >= MAX_READY_CHUNKS) {
                gReadyMovieAudioHead = 0;
            }
        }
        gReadyMovieAudioChunksBeingFreed = 0;
    }
}

void Stream_FreeFinishedChunk(StreamChunk *chunk)
{
    if (pFinishedChunks[gFinishedChunkTail]) {
        SM_FreeChunk(chunk);
    } else {
        pFinishedChunks[gFinishedChunkTail] = chunk;
        if (++gFinishedChunkTail >= MAX_READY_CHUNKS) {
            gFinishedChunkTail = 0;
        }
    }
}

STATIC void Stream_FreeFinishedChunks(void)
{
    StreamChunk *chunk;

    while ((chunk = pFinishedChunks[gFinishedChunkHead]) != 0) {
        SM_FreeChunk(chunk);
        pFinishedChunks[gFinishedChunkHead] = 0;
        if (++gFinishedChunkHead >= MAX_READY_CHUNKS) {
            gFinishedChunkHead = 0;
        }
    }
}

GLOBAL(u8 gReadyMusicChunksBeingFreed);
GLOBAL(u8 gReadyMovieAudioChunksBeingFreed);
GLOBAL(u8 gLoadAlternateMusic);
GLOBAL(StreamAudioChunk *pReadyMovieAudioChunks[MAX_READY_CHUNKS]);
GLOBAL(volatile s32 gReadyMovieAudioTail);
GLOBAL(s32 gReadyMovieAudioHead);
GLOBAL(u8 gMovieAudioStreamState);
GLOBAL(s32 gNextMusicIndexToStream);
GLOBAL(u32 gMusicPrimeCnt);
GLOBAL(u8 gMusicStreamState);
GLOBAL(StreamAudioChunk *pReadyMusicChunks[MAX_READY_CHUNKS]);
GLOBAL(volatile s32 gReadyMusicTail);
GLOBAL(s32 gReadyMusicHead);
GLOBAL(StreamChunk *pFinishedChunks[MAX_READY_CHUNKS]);
GLOBAL(volatile s32 gFinishedChunkTail);
GLOBAL(s32 gFinishedChunkHead);
GLOBAL(StreamInfo gStreamInfo);
GLOBAL(s32 gStreamStartupTimer);
GLOBAL(u8 gUrgentStreamWaiting);
GLOBAL(s32 gLastAVClipLoaded);
GLOBAL(u8 gVideoAudioClipMask);
GLOBAL(Resource *gLastUnexecData);
GLOBAL(Resource *gFirstUnexecData);
GLOBAL(s8 gChannelHaveBeenReset);
GLOBAL(volatile s8 gCDBusy);
GLOBAL(s32 gNumOpenStreamFiles);
GLOBAL(s32 gCurStreamFileIndex);
GLOBAL(StreamFile gStrmCB[MAX_STREAM_FILES]);
GLOBAL(StreamBlock *gStreamBuffer);
GLOBAL(Drive3DElem *gDrive3DElemHead);
GLOBAL(MemPool *gDrive3DElemPool);
GLOBAL(StreamParseInfo gParseInfo);
GLOBAL(StreamBlock *gReservedHead);
GLOBAL(StreamBlock *gFilledBufHead);
GLOBAL(StreamBlock *gFreeBufHead);
GLOBAL(s8 gFreeListProducerHead);
GLOBAL(s8 gFilledListConsumerHead);
GLOBAL(volatile s8 gFreeListConsumerHead);
GLOBAL(volatile s8 gFilledListProducerHead);
GLOBAL(StreamBlock *volatile gCurrentReadBuf);
GLOBAL(StreamBlock *gFreeList[MAX_READY_CHUNKS]);
GLOBAL(StreamBlock *gFilledList[MAX_READY_CHUNKS]);
GLOBAL(VoiceOverGroup gVoiceOverGroups[NUM_VOICE_OVER_GROUPS]);
