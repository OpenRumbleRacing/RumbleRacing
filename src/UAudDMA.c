/*
 * This file sends audio data from the main processor to the sound driver on the IOP. It keeps
 * a queue of transfers and sends them one after the other. For each transfer, it finds a
 * location in the IOP memory. Music, speech and movie sound have their own groups of buffers,
 * and the file counts the buffers in use. The audio module adds transfers to the queue and
 * tells this file when the IOP receives the data.
 */

#include "types.h"
#include "uaudio.h"
#include "llmem.h"

extern volatile s32 gAudDMACnt;
extern volatile s32 gAudDMA_MusicBufUsedCnt;
extern volatile s32 gAudDMA_MusicBufAvailPos;
extern s32 gpAudDMA_FirstMusicBuf;
extern volatile s32 gAudDMA_VoiceOverBufUsedCnt;
extern s32 gpAudDMA_FirstVoiceOverBuf;
extern volatile s32 gAudDMA_MovieAudioBufUsedCnt;
extern volatile s32 gAudDMA_MovieAudioBufAvailPos;
extern s32 gpAudDMA_FirstMovieAudioBuf;
extern s32 gDMASlowMemUsed;

extern AudioPacket gAudDMAAck[8];
enum {
    AUDIO_MEM_FAST = 0,
    AUDIO_MEM_SLOW = 1,
    AUDIO_MEM_MUSIC = 2,
    AUDIO_MEM_VOICE_OVER = 3,
    AUDIO_MEM_MOVIE = 4
};
u8 gAudDMAMemType[10] = {
    AUDIO_MEM_SLOW, AUDIO_MEM_FAST, AUDIO_MEM_SLOW, AUDIO_MEM_MUSIC, AUDIO_MEM_VOICE_OVER,
    AUDIO_MEM_FAST, AUDIO_MEM_FAST, AUDIO_MEM_MOVIE, AUDIO_MEM_FAST, AUDIO_MEM_FAST
};

#define AUDIO_PACKETS     8
#define AUDIO_BUFFER_SIZE 0x6000
#define AUDIO_MUSIC_BUFS  10
#define AUDIO_VOICE_BUFS  4
#define AUDIO_MOVIE_BUFS  3

extern volatile s32 gAudDMAPos;
extern volatile s32 gAudDMAHndPos;
extern volatile s32 gAudDMA_VoiceOverBufAvailPos;
extern s32 gDMARemoteBufferSize;
extern volatile s32 gpDMABuffer;

s32 UAudioDMA_SendDataWork(s32 command, s32 data, s32 size, s32 inInterrupt, s32 arg);
s32 SifMgr_SendData(s32 id, void *packet, s32 packetSize, s32 src, s32 dst, s32 size, s32 wait, s32 inInterrupt);

extern AudioPacket gAudDMA[8];
extern s32 gAudDMAHandlerAdded;
extern void *gpDMABufferInitial;
extern s32 gAudDMAEnabled;
extern volatile s32 gDMAFastMemInUse;
extern s32 gpDMARemoteBufferAddr;

void SifMgr_RemoveCmdHandler(s32 id);
void SifMgr_AddCmdHandler(s32 id, void *handler, void *arg);
void SifMgr_SetRemoteRegister(s32 reg, s32 value, s32 inInterrupt);
s32 sceSifGetSreg(s32 reg);
void *Mem_AllocFunc(s32 size, s32 align);
void UAudioDMA_Clear(void);
void UAudioDMA_InitStreamMem(void);

s32 UAudioDMA_InitModule(s32 size, void *handler)
{
    s32 result = -1;
    s32 start;

    UAudioDMA_Clear();
    SifMgr_AddCmdHandler(0, handler, NULL);
    gAudDMAHandlerAdded = 1;
    gpDMABufferInitial = Mem_AllocFunc(size + 0x40, 0x40);
    start = (s32)gpDMABufferInitial;
    if (start) {
        gpDMABuffer = start;
        if (start & 0x3F) {
            gpDMABuffer += (u32)(0x40 - (start & 0x3F));
            size -= gpDMABuffer - start;
        }
        SifMgr_SetRemoteRegister(0x1E, gpDMABuffer, 0);
        SifMgr_SetRemoteRegister(0x1F, size, 0);
    } else {
        SifMgr_SetRemoteRegister(0x1F, 1, 0);
    }
    while (!sceSifGetSreg(0x1F)) {
    }
    gDMARemoteBufferSize = sceSifGetSreg(0x1F);
    if (gDMARemoteBufferSize != 1) {
        gpDMARemoteBufferAddr = sceSifGetSreg(0x1E);
        gAudDMAEnabled = 1;
        result = 0;
    }
    if (result) {
        UAudioDMA_CloseModule();
    }
    return result;
}

void UAudioDMA_CloseModule(void)
{
    if (gpDMABufferInitial) {
        Mem_FreeFunc(gpDMABufferInitial);
        gpDMABufferInitial = NULL;
    }
    if (gAudDMAHandlerAdded) {
        SifMgr_RemoveCmdHandler(0);
        gAudDMAHandlerAdded = 0;
    }
    gAudDMAEnabled = 0;
}

s32 UAudioDMA_SendData(s32 command, s32 data, s32 size, s32 inInterrupt)
{
    return UAudioDMA_SendDataWork(command, data, size, inInterrupt, 0);
}

void UAudioDMA_SendNow(s32 arg, s32 inInterrupt)
{
    UAudioDMA_SendDataWork(AUDIO_SEND_NOW, 0, 0, inInterrupt, arg);
}

STATIC s32 UAudioDMA_SendDataWork(s32 command, s32 data, s32 size, s32 inInterrupt, s32 arg)
{
    s32 i;
    AudioPacket *packet;

    if (!gAudDMAEnabled) {
        return 1;
    }
#ifdef VERSION_RELEASE
    while (gAudDMACnt == AUDIO_PACKETS) {
    }
#endif
    if (gAudDMACnt == AUDIO_PACKETS) {
        return 1;
    }
    packet = &gAudDMA[gAudDMAPos];
    for (i = 0; i < AUDIO_PACKETS; i++) {
        ++gAudDMAPos;
        if (gAudDMAPos == AUDIO_PACKETS) {
            gAudDMAPos = 0;
        }
        if (packet->kind == AUDIO_PACKET_FREE) {
            break;
        }
        if (gAudDMAPos == 0) {
            packet = &gAudDMA[0];
        } else {
            packet++;
        }
    }
    if (i == AUDIO_PACKETS) {
        return 1;
    }
    packet->data = data;
    packet->size = size;
    packet->unk_18 = 0;
    packet->command = command;
    packet->arg = arg;
    packet->kind = AUDIO_PACKET_QUEUED;
    /*
     * PROBABLE BUG (release and prototype): An interrupt also changes this counter, but interrupts stay on here. If
     * the answer of the IOP arrives between the load and the store, the decrement is lost. The counter is then too
     * high, and no more packets are sent. The game then waits for an answer without end. This is very rare.
     */
    gAudDMACnt++;
    if (gAudDMACnt == 1) {
        UAudioDMA_SendQueue(inInterrupt);
    }
    return 0;
}

void UAudioDMA_SendQueue(s32 inInterrupt)
{
    volatile AudioPacket *packet;
    s32 i;
    s32 size;
    s32 total;
    s32 remoteAddr;
    s32 bufferSize;
    s32 slowUsed;

    if (gAudDMACnt == 0) {
        return;
    }
    packet = &gAudDMA[gAudDMAHndPos];
    for (i = 0; i < AUDIO_PACKETS; i++) {
        gAudDMAHndPos++;
        if (gAudDMAHndPos == AUDIO_PACKETS) {
            gAudDMAHndPos = 0;
        }
        if (packet->kind == AUDIO_PACKET_QUEUED) {
            break;
        }
        if (gAudDMAHndPos == 0) {
            packet = &gAudDMA[0];
        } else {
            packet++;
        }
    }
    if (i == AUDIO_PACKETS) {
        return;
    }
    if (gAudDMAMemType[packet->command] == AUDIO_MEM_FAST && gDMAFastMemInUse) {
    }
    size = packet->size;
    if (size) {
        if (size & 0xF) {
            size += 0x10 - (size & 0xF);
        }
        total = size;
        if (size & 0x3F) {
            total = size + (0x40 - (size & 0x3F));
        }
        gDMAFastMemInUse;
        bufferSize = gDMARemoteBufferSize;
        slowUsed = gDMASlowMemUsed;
        switch (gAudDMAMemType[packet->command]) {
        case AUDIO_MEM_SLOW:
            remoteAddr = gpDMARemoteBufferAddr + bufferSize - slowUsed - total;
            gDMASlowMemUsed = slowUsed + total;
            break;
        case AUDIO_MEM_FAST:
            remoteAddr = gpDMARemoteBufferAddr;
            gDMAFastMemInUse = total;
            break;
        case AUDIO_MEM_MUSIC:
            if (!gpAudDMA_FirstMusicBuf) {
                UAudioDMA_InitStreamMem();
            }
            gAudDMA_MusicBufUsedCnt;
            remoteAddr = gpAudDMA_FirstMusicBuf + gAudDMA_MusicBufAvailPos * AUDIO_BUFFER_SIZE;
            gAudDMA_MusicBufAvailPos++;
            if (gAudDMA_MusicBufAvailPos == AUDIO_MUSIC_BUFS) {
                gAudDMA_MusicBufAvailPos = 0;
            }
            gAudDMA_MusicBufUsedCnt++;
            break;
        case AUDIO_MEM_VOICE_OVER:
            if (!gpAudDMA_FirstVoiceOverBuf) {
                UAudioDMA_InitStreamMem();
            }
            gAudDMA_VoiceOverBufUsedCnt;
            remoteAddr = gpAudDMA_FirstVoiceOverBuf + gAudDMA_VoiceOverBufAvailPos * AUDIO_BUFFER_SIZE;
            gAudDMA_VoiceOverBufAvailPos++;
            if (gAudDMA_VoiceOverBufAvailPos == AUDIO_VOICE_BUFS) {
                gAudDMA_VoiceOverBufAvailPos = 0;
            }
            gAudDMA_VoiceOverBufUsedCnt++;
            break;
        case AUDIO_MEM_MOVIE:
            if (!gpAudDMA_FirstMovieAudioBuf) {
                UAudioDMA_InitStreamMem();
            }
            gAudDMA_MovieAudioBufUsedCnt;
            remoteAddr = gpAudDMA_FirstMovieAudioBuf + gAudDMA_MovieAudioBufAvailPos * AUDIO_BUFFER_SIZE;
            gAudDMA_MovieAudioBufAvailPos++;
            if (gAudDMA_MovieAudioBufAvailPos == AUDIO_MOVIE_BUFS) {
                gAudDMA_MovieAudioBufAvailPos = 0;
            }
            gAudDMA_MovieAudioBufUsedCnt++;
            break;
        default:
            return;
        }
    } else {
        remoteAddr = 0;
    }
    packet->kind = AUDIO_PACKET_SENT;
    packet->remoteAddr = remoteAddr;
    SifMgr_SendData(0, (void *)packet, sizeof(AudioPacket), packet->data, remoteAddr, size, 0, inInterrupt);
}

s32 UAudioDMA_SendAck(u8 index, s32 inInterrupt)
{
    AudioPacket *packet = &gAudDMAAck[index];

    packet->kind = AUDIO_PACKET_ACK;
    return SifMgr_SendData(0, packet, sizeof(AudioPacket), 0, 0, 0, 0, inInterrupt);
}

void UAudioDMA_AckReceived(u8 index)
{
    AudioPacket *packet = &gAudDMA[index];

    if (packet->kind == AUDIO_PACKET_SENT) {
        if (packet->remoteAddr == gpDMARemoteBufferAddr) {
            gDMAFastMemInUse = 0;
        }
        packet->kind = AUDIO_PACKET_FREE;
        gAudDMACnt--;
    }
}

void UAudioDMA_Clear(void)
{
    u8 i;
    AudioPacket *packet = gAudDMA;
    AudioPacket *ack = gAudDMAAck;

    for (i = 0; i < AUDIO_PACKETS; i++) {
        packet->kind = AUDIO_PACKET_FREE;
        packet->index = i;
        ack->index = i;
        packet++;
        ack++;
    }
    gAudDMACnt = 0;
    gAudDMAHndPos = 0;
    gAudDMAPos = 0;
    gDMASlowMemUsed = 0;
    gDMAFastMemInUse = 0;
}

void UAudioDMA_ClearSlowMem(void)
{
    gDMASlowMemUsed = 0;
    gpAudDMA_FirstMusicBuf = 0;
    gpAudDMA_FirstVoiceOverBuf = 0;
    gpAudDMA_FirstMovieAudioBuf = 0;
}

s32 UAudioDMA_IsDownloadDone(void)
{
    return gAudDMACnt == 0;
}

void UAudioDMA_InitStreamMem(void)
{
    s32 bufferSize;
    s32 slowUsed;

    if ((u32)((bufferSize = gDMARemoteBufferSize) - (slowUsed = gDMASlowMemUsed) - gDMAFastMemInUse) >= 0x6D800) {
        u8 *end = (u8 *)gpDMARemoteBufferAddr + bufferSize;

        gDMASlowMemUsed = slowUsed + (AUDIO_MUSIC_BUFS + AUDIO_VOICE_BUFS + AUDIO_MOVIE_BUFS) * AUDIO_BUFFER_SIZE;
        gpAudDMA_FirstMusicBuf = (s32)(end - slowUsed - AUDIO_MUSIC_BUFS * AUDIO_BUFFER_SIZE);
        gAudDMA_MusicBufUsedCnt = 0;
        gAudDMA_MusicBufAvailPos = 0;
        slowUsed += AUDIO_MUSIC_BUFS * AUDIO_BUFFER_SIZE;
        gpAudDMA_FirstVoiceOverBuf = (s32)(end - slowUsed - AUDIO_VOICE_BUFS * AUDIO_BUFFER_SIZE);
        gAudDMA_VoiceOverBufUsedCnt = 0;
        gAudDMA_VoiceOverBufAvailPos = 0;
        slowUsed += AUDIO_VOICE_BUFS * AUDIO_BUFFER_SIZE;
        gpAudDMA_FirstMovieAudioBuf = (s32)(end - slowUsed - AUDIO_MOVIE_BUFS * AUDIO_BUFFER_SIZE);
        gAudDMA_MovieAudioBufUsedCnt = 0;
        gAudDMA_MovieAudioBufAvailPos = 0;
    }
}

void UAudioDMA_FreeAllMusicBufs(void)
{
    gAudDMA_MusicBufUsedCnt = 0;
    gAudDMA_MusicBufAvailPos = 0;
}

s32 UAudioDMA_MusicBufsAvail(void)
{
    return AUDIO_MUSIC_BUFS - gAudDMA_MusicBufUsedCnt;
}

s32 UAudioDMA_MusicBufsUsed(void)
{
    return gAudDMA_MusicBufUsedCnt;
}

void UAudioDMA_FreeMusicBuf(void)
{
    if (gAudDMA_MusicBufUsedCnt > 0) {
        gAudDMA_MusicBufUsedCnt--;
    }
}

void UAudioDMA_FreeVoiceOverBuf(void)
{
    if (gAudDMA_VoiceOverBufUsedCnt > 0) {
        gAudDMA_VoiceOverBufUsedCnt--;
    }
}

void UAudioDMA_FreeAllMovieAudioBufs(void)
{
    gAudDMA_MovieAudioBufUsedCnt = 0;
    gAudDMA_MovieAudioBufAvailPos = 0;
}

s32 UAudioDMA_MovieAudioBufsAvail(void)
{
    return AUDIO_MOVIE_BUFS - gAudDMA_MovieAudioBufUsedCnt;
}

void UAudioDMA_FreeMovieAudioBuf(void)
{
    if (gAudDMA_MovieAudioBufUsedCnt > 0) {
        gAudDMA_MovieAudioBufUsedCnt--;
    }
}

GLOBAL(volatile s32 gAudDMACnt);
GLOBAL(volatile s32 gAudDMAPos);
GLOBAL(volatile s32 gAudDMAHndPos);
GLOBAL(s32 gAudDMAHandlerAdded);
GLOBAL(void *gpDMABufferInitial);
GLOBAL(s32 gAudDMAEnabled);
GLOBAL(volatile s32 gAudDMA_MusicBufUsedCnt);
GLOBAL(volatile s32 gAudDMA_MusicBufAvailPos);
GLOBAL(s32 gpAudDMA_FirstMusicBuf);
GLOBAL(volatile s32 gAudDMA_VoiceOverBufUsedCnt);
GLOBAL(volatile s32 gAudDMA_VoiceOverBufAvailPos);
GLOBAL(s32 gpAudDMA_FirstVoiceOverBuf);
GLOBAL(volatile s32 gAudDMA_MovieAudioBufUsedCnt);
GLOBAL(volatile s32 gAudDMA_MovieAudioBufAvailPos);
GLOBAL(s32 gpAudDMA_FirstMovieAudioBuf);
GLOBAL(volatile s32 gDMAFastMemInUse);
GLOBAL(s32 gDMASlowMemUsed);
GLOBAL(s32 gpDMARemoteBufferAddr);
GLOBAL(s32 gDMARemoteBufferSize);
GLOBAL(volatile s32 gpDMABuffer);
GLOBAL(AudioPacket gAudDMAAck[8]);
GLOBAL(AudioPacket gAudDMA[8]);
