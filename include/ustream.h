/*
 * This file declares the stream code of UStream.c, which reads the data files of the game. A
 * data file contains blocks, and each block contains data chunks with a tag and a size. The
 * file gives the structures for the blocks, the chunks and the open stream files. It also
 * declares the functions that load resources and play music, speech and movie audio from the
 * disc.
 */

#ifndef USTREAM_H
#define USTREAM_H
#include "types.h"
#include "ures.h"

#define STREAM_BLOCK_SIZE    0x6000
#define MAX_STREAM_FILES     2
#ifdef VERSION_RELEASE
#define MAX_READY_CHUNKS     64
#else
#define MAX_READY_CHUNKS     8
#endif
#define PLAYBACK_QUEUE_SIZE  8
#define NUM_VOICE_OVER_GROUPS 77

typedef struct StreamBlock {
    struct StreamBlock *next;
    s32 position;
    s32 parsed;
    s32 usage;
    u8  unk_10[0x30];
    u32 data[STREAM_BLOCK_SIZE / 4];
} StreamBlock;
ASSERT_SIZE(StreamBlock, 0x6040);

typedef struct {
    union {
        u32          tag;
        StreamBlock *block;
    } u;
    s32 size;
} StreamChunk;

typedef struct {
    StreamChunk head;
    u8  unk_08[0xC];
    u16 count;
    u16 index;
} StreamAudioChunk;

typedef struct {
    StreamChunk head;
    s32 unk_08;
    s32 numMusicBlocks;
    s32 musicOffset;
    u32 dataSize;
} StreamCtrlChunk;

typedef struct {
    StreamChunk head;
    u32 unk_08;
    s32 firstMusicBlock;
} StreamSwvrChunk;

typedef struct {
    StreamChunk head;
    u32 unk_08[2];
    u32 kind;
    union {
        struct {
            s32 flags;
            u32 type;
            s32 id;
            s32 size;
            s32 scriptOffsets[3];
            s32 script1Size;
            s32 script2Size;
            u32 scripts[1];
        } header;
        u8 data[4];
    } u;
} StreamShocChunk;

typedef struct {
    s32 offset;
    s32 size;
    s32 group;
} StreamTocEntry;

typedef struct {
    s32 count;
    StreamTocEntry entries[1];
} StreamToc;

typedef struct {
    s16 stream;
    s8  ambient;
    void *ambientStream;
    s32 player;
} StreamRequest;
ASSERT_SIZE(StreamRequest, 0xC);

typedef struct {
    s32 fd;
    s32 length;
    s32 position;
    s32 stream;
    u8  eof;
    u8  started;
    s16 blocksLeft;
    u16 blocksParsed;
    u16 numBlocks;
    u16 quotient;
    s16 segment;
    s32 numMusicBlocks;
    s32 musicOffset;
    s32 dataSize;
    s32 firstMusicBlock;
    StreamToc *toc;
    s16 numRequests;
    s16 firstRequest;
    StreamRequest requests[PLAYBACK_QUEUE_SIZE];
    char name[0x40];
    u8  state;
} StreamFile;
ASSERT_SIZE(StreamFile, 0xD8);

typedef struct {
    s16 first;
    s16 count;
    s16 last;
    s32 lastTime;
} VoiceOverGroup;

typedef struct {
    Resource *res;
    s32       loaded;
} StreamParseInfo;

typedef struct Drive3DElem {
    struct Drive3DElem *next;
    Resource *res;
} Drive3DElem;

typedef struct {
    StreamChunk *chunks1[2];
    StreamChunk *chunks2[2];
    u8 count1;
    u8 count2;
    u8 unk_12;
    u8 unk_13;
} StreamInfo;

u8    Stream_ReturnEOFstate(void);
s32   Stream_GetLoadingQuotient(void);
void  Stream_Progress(void);
void  SM_IncreaseChunkUsage(StreamChunk *chunk);
void  SM_FreeChunk(StreamChunk *chunk);
void  Stream_AudioStreamDone(void);
s32   Stream_GetAVClip(s32 *clip);
s32   Stream_RequestPlayBack(s32 stream, s32 player, s32 onlyIfIdle);
void  Stream_RequestUrgentPlayBack(s32 stream, s32 player);
s32   Stream_RequestAmbientPlayBack(s32 stream, void *ambientStream, s32 force);
void  Stream_ClearPlaybackQueue(void);
void  Stream_StartPossiblePlayBack(void);
s32   Stream_StartLoadingResource(s32 stream, s32 last);
void  Stream_FlushChannel(void);
void  Stream_DownLoadData(Resource *res);
s32   Stream_GetRandomStreamIndex(u8 group, s32 interval);
s32   Stream_GetFirstStreamIndexForCategory(u8 category);
#ifdef VERSION_RELEASE
void  Stream_FinishReading(void);
#endif
void  Stream_CloseModule(void);
s32   Stream_CloseStreamFile(s32 index);
s32   Stream_OpenStreamFile(const char *name, u8 global);
#ifdef VERSION_RELEASE
void  Stream_InitModule(const char *name, s32 numBlocks);
#else
void  Stream_InitModule(const char *name);
#endif
void  Stream_StartMusic(s32 checkVolume);
void  Stream_UpdateMusic(void);
#ifdef VERSION_RELEASE
void  Stream_RestartMusic(void);
#endif
StreamAudioChunk *Stream_GetNextMusicChunk(void);
void  Stream_StopMusicStreaming(void);
u8    Stream_IsMusicActive(void);
void  Stream_StartMovieAudio(void);
void  Stream_UpdateMovieAudio(void);
void  Stream_StopMovieAudioStreaming(void);
StreamAudioChunk *Stream_GetNextMovieAudioChunk(void);
void  Stream_FreeFinishedChunk(StreamChunk *chunk);

#endif
