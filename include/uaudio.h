/*
 * This file declares the packet that carries audio data to the sound driver on the IOP. It
 * defines the types of data and the conditions of a transfer. The two audio modules on the
 * main processor use this file.
 */

#ifndef UAUDIO_H
#define UAUDIO_H
#include "types.h"

enum {
    AUDIO_PACKET_FREE   = 0,
    AUDIO_PACKET_QUEUED = 1,
    AUDIO_PACKET_SENT   = 2,
    AUDIO_PACKET_ACK    = 3
};

enum {
    AUDIO_SEND_BANK_HEADER = 0,
    AUDIO_SEND_BANK_BODY   = 1,
    AUDIO_SEND_SHD         = 2,
    AUDIO_SEND_MUSIC       = 3,
    AUDIO_SEND_VOICE_OVER  = 4,
    AUDIO_SEND_COMMANDS    = 5,
    AUDIO_SEND_NOW         = 6,
    AUDIO_SEND_MOVIE       = 7,
    AUDIO_SEND_CARS        = 8,
    AUDIO_SEND_ENGINE_BANK = 9
};

typedef struct {
    u8  unk_00[0x10];
    s32 data;
    s32 size;
    s32 unk_18;
    u8  kind;
    u8  command;
    u8  index;
    u8  arg;
    s32 remoteAddr;
    u8  unk_24[0x1C];
} AudioPacket;
ASSERT_SIZE(AudioPacket, 0x40);

s32 UAudioDMA_InitModule(s32 size, void *handler);
void UAudioDMA_CloseModule(void);
void UAudioDMA_SendNow(s32 arg, s32 inInterrupt);
void UAudioDMA_SendQueue(s32 inInterrupt);
s32 UAudioDMA_SendAck(u8 index, s32 inInterrupt);
void UAudioDMA_AckReceived(u8 index);
void UAudioDMA_ClearSlowMem(void);
s32 UAudioDMA_IsDownloadDone(void);
void UAudioDMA_FreeAllMusicBufs(void);
s32 UAudioDMA_MusicBufsAvail(void);
s32 UAudioDMA_MusicBufsUsed(void);
void UAudioDMA_FreeMusicBuf(void);
void UAudioDMA_FreeVoiceOverBuf(void);
void UAudioDMA_FreeAllMovieAudioBufs(void);
s32 UAudioDMA_MovieAudioBufsAvail(void);
void UAudioDMA_FreeMovieAudioBuf(void);
void UAudio_InitModule(void);
void UAudio_CloseModule(void);
void UAudio_Cycle(void);
void UAudio_UpdateMovie(void);
void UAudio_SwitchAudio(s32 on);
void UAudio_SwitchOffNormalAudio(void);
void UAudio_AddCockpitSound(s32 sound, s32 player);
u8 UAudio_GetMode(void);
void UAudio_SetNumberOfPlayers(s32 count);
s32 UAudio_GetSfxVolume(void);
s32 UAudio_GetAnnouncerVolume(void);
s32 UAudio_GetEngineVolume(void);
void UAudio_UnloadBanks(void);
void UAudio_StopStreamingMusic(s32 unused);
void UAudio_StopStreamingSound(void);
#ifdef VERSION_RELEASE
void UAudio_SetMicrophones(void);
void UAudio_SubInitModule(s32 frontEnd);
void UAudio_StartFrontEndCars(s32 count);
void UAudio_ResendCarData(void);
void UAudio_StopFrontEndCars(void);
void UAudio_StopCockpitSound(void);
void UAudio_AddMessageSound(s32 sound, s32 player);
void UAudio_SetStuntLevel(s32 player, s32 level);
void UAudio_SendCommand20(void);
void UAudio_MuteSfxAndEngines(void);
void UAudio_RestoreSfxAndEngines(void);
s32 UAudio_GetMovieVolume(void);
#else
void UAudio_SetMicrophones(u32 count);
void UAudio_SubInitModule(void);
#endif

#endif
