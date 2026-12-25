/*
 * This file is the main processor part of the sound system. It writes sound commands into a
 * buffer and sends the buffer to the sound driver on the I/O processor. The commands start
 * sounds, set the volumes, and give the positions of the cars and the microphones. The file
 * also sends the sound banks and the music, speech and movie sound data to the driver. It
 * reads the answers of the driver to know when a stream buffer is free. The other modules
 * call this file to make all the sounds of the game.
 */

#include "types.h"
#include "ures.h"
#include "uaudio.h"
#include "ucirc.h"
#include "ustream.h"
#include "uvehicle.h"
#include "uactcar.h"
#include "urace.h"
#include "ukernel.h"
#include "ucamera.h"
#include "utrkinfo.h"
#ifdef VERSION_RELEASE
#include "fe_core.h"
#include "fe_utils.h"
#endif

extern s32 gAudEnabled;
extern s32 gAIGasOverride;
extern s8 gCarBankIndex;
#ifdef VERSION_RELEASE
#define NUM_TRAVEL_SOUNDS 64
#define SFX_VOLUME        75
#define MUSIC_VOLUME      56
#define ENGINE_VOLUME     64

void UAudio_AddSampleSound(s32 sound, Vec4 *position, f32 a, f32 b);

extern s32 gAudSubEnabled;
extern s32 gAudCarsSent;
extern s32 gAudFrontEndCars;
extern s32 gAudFrontEndCarsShown;
extern u16 gStuntLevel[2];
extern s32 gSavedSfxVolume;
extern s32 gSavedEngineVolume;
extern s32 gSndToPlayIndex;
extern Vec4 gSndToPlayPosition;
#else
#define NUM_TRAVEL_SOUNDS 20
#define SFX_VOLUME        64
#define MUSIC_VOLUME      64
#define ENGINE_VOLUME     75
#endif

typedef struct {
    u8 unk_00;
    u8 mode;
    u8 numPlayers;
    u8 sfxVolume;
    u8 sfxVolumeToUse;
    u8 musicVolume;
    u8 musicVolumeToUse;
    u8 movieVolume;
    u8 announcerVolume;
    u8 announcerVolumeToUse;
    u8 engineVolume;
    u8 engineVolumeToUse;
    s32 time;
} AudioMainInfo;

extern AudioMainInfo gAudMainInfo;

typedef struct AudioNode {
    s32 unk_00;
    u16 unk_04;
#ifdef VERSION_RELEASE
    u8 id;
    u8 active;
#else
    u16 id;
#endif
    struct AudioNode *next;
    struct AudioNode *prev;
} AudioNode;

typedef struct {
    AudioNode *head;
    AudioNode *tail;
    s32 count;
} AudioList;

STATIC void *UAudio_GetCommandPtr(s32 command);
STATIC void UAudio_SwitchOffWork(s32 command);
STATIC void UAudio_AddCmdPlayCockpit(s32 sound, s32 player, s32 c);
STATIC void UAudio_AddCmdPlaySample(s32 sound, Vec4 *position, f32 a, f32 b);
void UAudio_SetAmbientStream(s32 id, Actor *actor);
STATIC s32 UAudio_ProcessPacket(void);
void UAudio_SendCommands(void);
void UAudio_SubCloseModule(void);
STATIC void UAudEE_CloseEngines(void);
#ifdef VERSION_RELEASE
void UAudEE_SendCommandsNow(void);
#else
STATIC void UAudEE_SendCommandsNow(void);
#endif
STATIC void UAudio_VerifyTravelSoundsCleared(void);
STATIC void UAudio_StreamingSoundDone(void);
STATIC void AmbientSoundWork(s8 kind, s16 sound, Vec4 *position, f32 a, f32 b, s32 id);

extern Actor *volatile pAmbientStreamActor;
extern s32 ambientStreamActorID;
extern s32 ambientStreamNumber;
extern s32 gMovieAudioState;

STATIC void UAudEE_SetVolume(s32 channel, s32 volume);
STATIC StreamAudioChunk *UAudio_GetNextMovieAudioChunk(s32 arg);
STATIC void UAudio_SetAmbientStreamInfo(s32 command);

extern AudioList gAmbUsedList;
extern s32 gMusicState;

void UAudio_DelTravelSound(s32 id);
void *Mem_cpy(void *dst, const void *src, s32 size);

typedef struct {
    s8 engine;
    s8 player;
    s8 sent;
    u8 unk_03;
} CarLoadEntry;

typedef struct {
    u8 count;
    s8 started;
    u8 unk_02[2];
    CarLoadEntry cars[15];
} CarLoadHeader;

extern CarLoadHeader gCarLoadHeader;
extern DriverID pDriverID[36];
extern u8 gInFrontEnd;

typedef struct {
    u8 car;
    u8 busy;
    s8 bank;
    u8 unk_03;
    u8 unk_04[0x3C];
} EngineBankInfo;
ASSERT_SIZE(EngineBankInfo, 0x40);

extern volatile EngineBankInfo gEngineBankInfo;

typedef struct {
    u16 version;
    u8 unk_02;
    u8 engine;
    u8 unk_04[4];
    s32 offset;
    s32 headerSize;
    s32 bodySize;
} EngineBank;

s32 UAudioDMA_SendData(s32 command, void *data, s32 size, s32 inInterrupt);
s8 UAudMain_GetNextCarBankIndex(void);

enum {
    AUDIO_CMD_START_MUSIC = 0x01,
    AUDIO_CMD_STOP_STREAM = 0x02,
    AUDIO_CMD_PLAY_SAMPLE = 0x03,
    AUDIO_CMD_SWITCH_ON = 0x04,
    AUDIO_CMD_SWITCH_OFF = 0x05,
    AUDIO_CMD_STOP_MUSIC = 0x09,
    AUDIO_CMD_SET_VOLUME = 0x0A,
    AUDIO_CMD_START_MOVIE = 0x0B,
    AUDIO_CMD_STOP_MOVIE = 0x0E,
    AUDIO_CMD_CLOSE_ENGINES = 0x0F,
    AUDIO_CMD_SUB_INIT = 0x10,
    AUDIO_CMD_SUB_CLOSE = 0x11,
    AUDIO_CMD_PLAY_COCKPIT = 0x13,
    AUDIO_CMD_SET_AMBIENT = 0x14,
    AUDIO_CMD_UPDATE_AMBIENT = 0x15,
    AUDIO_CMD_STREAM_PLAYER = 0x16,
    AUDIO_CMD_INIT_STREAM = 0x17,
    AUDIO_CMD_PLAY_STREAM = 0x18,
    AUDIO_CMD_SWITCH_OFF_NORMAL = 0x19,
    AUDIO_CMD_COLLISION = 0x1A,
    AUDIO_CMD_TWISTER = 0x1B,
    AUDIO_CMD_TRAVEL = 0x1C,
    AUDIO_CMD_FRONT_END_CARS = 0x1F,
    AUDIO_CMD_20 = 0x20,
    AUDIO_CMD_COCKPIT_SOUND = 0x21
};

enum {
    AUDIO_MSG_STREAM_DONE = 0x02,
    AUDIO_MSG_MUSIC_READ = 0x06,
    AUDIO_MSG_MUSIC_STOPPED = 0x07,
    AUDIO_MSG_VOICE_OVER_READ = 0x08,
    AUDIO_MSG_MOVIE_READ = 0x0C,
    AUDIO_MSG_MOVIE_STOPPED = 0x0D
};

enum {
    AUDIO_CHANNEL_SFX = 1,
    AUDIO_CHANNEL_MUSIC = 2,
    AUDIO_CHANNEL_MOVIE = 3,
    AUDIO_CHANNEL_ANNOUNCER = 4,
    AUDIO_CHANNEL_ENGINE = 5
};

enum {
    AUDIO_TRAVEL_ADD = 0,
    AUDIO_TRAVEL_CHANGE = 1,
    AUDIO_TRAVEL_DELETE = 2
};

typedef struct {
    u8 command;
    u8 unk_01[0x3F];
} AudioCommand;

typedef struct {
    u8 command;
    u8 unk_01;
    s16 sound;
    s32 unk_04;
    s32 position[3];
    s32 a;
    s32 b;
} SampleCommand;

typedef struct {
    u8 command;
    s8 player;
    s16 sound;
    s32 unk_04;
} CockpitCommand;

typedef struct {
    u8 command;
    u8 channel;
    u8 volume;
} VolumeCommand;

typedef struct {
    u8 command;
    s32 stream;
} InitStreamCommand;

typedef struct {
    u8 command;
    u8 unk_01;
    s16 sound;
    s32 position[3];
    s32 speed;
} CollisionCommand;

typedef struct {
    u8 command;
    u8 on;
    s32 position[3];
} TwisterCommand;

typedef struct {
    u8 command;
    s32 stream;
    s32 actorID;
    s32 position[3];
} AmbientStreamCommand;

typedef struct {
    u8 command;
    s32 stream;
    s32 player;
} StreamPlayerCommand;

typedef struct {
    u8 command;
    s8 kind;
    s16 sound;
    s32 id;
    s32 position[3];
    s32 a;
    s32 b;
} TravelCommand;

#ifdef VERSION_RELEASE
typedef struct {
    u8 command;
    u8 numPlayers;
} FrontEndCarsCommand;

typedef struct {
    u8 command;
    u8 on;
    s16 sound;
    s8 player;
} CockpitSoundCommand;

typedef struct {
    u8 engine;
    s8 player;
    s8 sent;
    u8 unk_03;
} SubInitCar;

typedef struct {
    u8 command;
    u8 locale;
    u8 track;
    u8 numCars;
    u8 numPlayers;
    u8 unk_05;
    SubInitCar cars[14];
} SubInitCommand;

typedef struct {
    u8 active;
    u8 cockpit;
    s8 gear;
    u8 throttle;
    s32 position[3];
    s16 speed;
    u16 stuntLevel;
    s32 engineSpeed;
    s32 altitude;
    s32 spinSpeed;
    u8 slipAlong;
    s8 surface;
    u8 first;
    u8 rocket;
    s32 distance;
    u16 number;
    u8 slipAcross;
    u8 slip;
    s32 id;
    s32 maxEngineSpeed;
    s32 idleEngineSpeed;
    s32 powerups;
    u8 engineSound;
    s8 fenceKind;
    u8 unk_3E[2];
} AudioCar;
#else
typedef struct {
    u8 active;
    u8 cockpit;
    s8 gear;
    u8 throttle;
    s32 position[3];
    s32 speed;
    s32 engineSpeed;
    u8 slip;
    s8 surface;
    u8 first;
    u8 rocket;
    s32 distance;
    u16 number;
    s32 id;
    s32 maxEngineSpeed;
    s32 idleEngineSpeed;
    s32 powerups;
    u8 unk_34[0xC];
} AudioCar;
#endif
#define AUDIO_CAR_ON_FENCE 0x80000
ASSERT_SIZE(AudioCar, 0x40);

typedef struct {
    s32 position[3];
    s32 velocity[3];
    s32 axes[3][3];
    s8 terrain;
    u8 active;
    u8 unk_3E[2];
} AudioMicrophone;
ASSERT_SIZE(AudioMicrophone, 0x40);

typedef struct {
    volatile s32 count;
    AudioMainInfo mainInfo;
    u8 hasCars;
    u8 unk_15[0x2B];
    AudioCommand commands[40];
    AudioCar cars[8];
    AudioMicrophone microphones[2];
} AudioCommandBuffer;
ASSERT_SIZE(AudioCommandBuffer, 0xCC0);

typedef struct {
    s32 count;
    AudioMainInfo info;
    u8 unk_14[0x2C];
    AudioCommand messages[1];
} AudioResponse;

extern AudioCommandBuffer gAudCmds[2];
extern volatile s32 gCurAudCmd;
extern volatile s32 gCommandsSent;
extern volatile s32 gResponseHere;
extern volatile s32 gAudCmdReadyToSend;
extern AudioPacket gRemoteDMAHeader;
extern AudioPacket gAudDMA[8];
extern AudioList gAmbFreeList;
extern AudioNode gAmbientSounds[NUM_TRAVEL_SOUNDS];
extern s32 gSimuTick;
extern s32 gNumCarsInRace;
extern CarActor *gCarList[8];

void *Mem_set(void *dst, s32 value, s32 size);
s32 SifMgr_LoadIRXModule(const char *name);
s32 AICamera_CockpitCamera(s32 player, void *vehicle);
STATIC void UAudEE_InitEngineInfo(void);
void UAudio_SetMode(u32 mode);
void UAudio_SetSfxVolume(s32 volume);
void UAudio_SetMusicVolume(s32 volume);
void UAudio_SetMovieVolume(s32 volume);
void UAudio_SetAnnouncerVolume(s32 volume);
void UAudio_SetEngineVolume(s32 volume);
void UAudio_StopStreamingMovieAudio(s32 unused);
void UAudio_StopActiveStream(void);
STATIC StreamAudioChunk *UAudio_GetNextMusicChunk(s32 unused);
STATIC void UAudEE_UpdateCars(void);
#ifdef VERSION_RELEASE
STATIC void UAudEE_UpdateFrontEndCars(void);
#endif
STATIC void UAudio_InitTravelSnds(void);
STATIC void UAudio_DMAHandler(AudioPacket *packet);
STATIC void List_Reset(AudioList *list);
STATIC void List_AddTail(AudioList *list, AudioNode *node);
STATIC void List_DelItem(AudioList *list, AudioNode *node);

#define AUDIO_POSITION(x) FloatToInt(4096.0f * (x))
#define AUDIO_FACTOR(x)   FloatToInt(65536.0f * (x))

STATIC void UAudio_InitCmdBuf(s32 index)
{
    AudioCommandBuffer *buffer = &gAudCmds[index];
    s32 i;

    buffer->count = 0;
    buffer->hasCars = 0;
    for (i = 0; i < 2; i++) {
        buffer->microphones[i].active = 0;
    }
    for (i = 0; i < 8; i++) {
        buffer->cars[i].active = 0;
    }
}

void UAudio_InitModule(void)
{
    if (gAudEnabled) {
        return;
    }
    UAudEE_InitEngineInfo();
    gRemoteDMAHeader.kind = AUDIO_PACKET_FREE;
    Mem_set(&gAudMainInfo, 0, sizeof(gAudMainInfo));
    gMusicState = 0;
    gMovieAudioState = 0;
    ambientStreamNumber = -1;
    UAudio_InitCmdBuf(gCurAudCmd);
    gAudCmdReadyToSend = 1;
    UAudio_SetMode(1);
#ifndef VERSION_RELEASE
    UAudio_SetNumberOfPlayers(0);
#endif
    UAudio_SetSfxVolume(SFX_VOLUME);
    UAudio_SetMusicVolume(MUSIC_VOLUME);
    UAudio_SetMovieVolume(64);
    UAudio_SetAnnouncerVolume(75);
    UAudio_SetEngineVolume(ENGINE_VOLUME);
    gAudMainInfo.sfxVolumeToUse = 0;
    gAudMainInfo.musicVolumeToUse = 0;
    gAudMainInfo.announcerVolumeToUse = 0;
    gAudMainInfo.engineVolumeToUse = 0;
    gAudMainInfo.unk_00 = 0;
#ifdef VERSION_RELEASE
    gAudSubEnabled = 0;
#endif
    UAudio_InitTravelSnds();
    if (SifMgr_LoadIRXModule("AUDIO.IRX") >= 0 && UAudioDMA_InitModule(0x2800, UAudio_DMAHandler) >= 0) {
        UAudio_SendCommands();
        while (!UAudio_ProcessPacket()) {
        }
        gAudEnabled = 1;
    }
    if (!gAudEnabled) {
        UAudio_CloseModule();
    }
}

void UAudio_CloseModule(void)
{
    UAudioDMA_CloseModule();
    UAudio_GetCommandPtr(AUDIO_CMD_SWITCH_OFF);
    gAudEnabled = 0;
}

void UAudio_Cycle(void)
{
#ifdef VERSION_RELEASE
    if (gAudSubEnabled) {
        if (gSndToPlayIndex > 0) {
            if (gSndToPlayPosition.w != 0.0f) {
                UAudio_AddSampleSound((u16)gSndToPlayIndex, &gSndToPlayPosition, 4.0f, 1.0f);
            } else {
                UAudio_AddMessageSound((u16)gSndToPlayIndex, -1);
            }
        }
        gSndToPlayIndex = 0;
#else
    if (gAudEnabled) {
#endif
        UAudio_ProcessPacket();
        Stream_UpdateMusic();
        if (gMusicState && UAudioDMA_MusicBufsAvail()) {
            UAudio_GetNextMusicChunk(0);
        }
        UAudio_UpdateMovie();
#ifdef VERSION_RELEASE
        if (gInFrontEnd) {
            UAudEE_UpdateFrontEndCars();
        } else {
            UAudEE_UpdateCars();
        }
#else
        UAudEE_UpdateCars();
#endif
        if (ambientStreamNumber != -1) {
            if (pAmbientStreamActor->id != ambientStreamActorID) {
                UAudio_StopStreamingSound();
            } else {
                UAudio_SetAmbientStreamInfo(AUDIO_CMD_UPDATE_AMBIENT);
            }
        }
        UAudio_SendCommands();
    }
}

void UAudio_UpdateMovie(void)
{
    Stream_UpdateMovieAudio();
    if (gMovieAudioState && UAudioDMA_MovieAudioBufsAvail()) {
        UAudio_GetNextMovieAudioChunk(0);
    }
}

#ifdef VERSION_RELEASE
void UAudio_StartFrontEndCars(s32 count)
{
    FrontEndCarsCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_FRONT_END_CARS);

    if (command) {
        command->numPlayers = count;
        gAudFrontEndCars = 1;
        gAudCarsSent = 1;
        gAudMainInfo.numPlayers = count;
        UAudio_SetMicrophones();
    }
}

void UAudio_ResendCarData(void)
{
    gAudCarsSent = 0;
}

void UAudio_StopFrontEndCars(void)
{
    gAudFrontEndCars = 0;
}

void UAudio_AddCockpitSound(s32 sound, s32 player)
{
    CockpitSoundCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_COCKPIT_SOUND);

    if (command) {
        command->on = 1;
        command->sound = sound;
        command->player = player;
    }
}

void UAudio_StopCockpitSound(void)
{
    CockpitSoundCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_COCKPIT_SOUND);

    if (command) {
        command->on = 0;
        command->sound = 0;
        command->player = -1;
    }
}
#endif

STATIC s32 UAudio_ProcessPacket(void)
{
    AudioResponse *response;
    AudioCommand *message;
    s32 i;

    if (gCommandsSent) {
        while (!gResponseHere) {
        }
    }
    gCommandsSent = 0;
    gResponseHere = 0;
    if (gRemoteDMAHeader.kind == AUDIO_PACKET_ACK) {
        if (gRemoteDMAHeader.command != AUDIO_SEND_COMMANDS) {
            gRemoteDMAHeader.kind = AUDIO_PACKET_FREE;
        } else {
            response = (AudioResponse *)gRemoteDMAHeader.remoteAddr;
            message = response->messages;
            gAudMainInfo.sfxVolumeToUse = response->info.sfxVolumeToUse;
            gAudMainInfo.musicVolumeToUse = response->info.musicVolumeToUse;
            gAudMainInfo.announcerVolumeToUse = response->info.announcerVolumeToUse;
            gAudMainInfo.engineVolumeToUse = response->info.engineVolumeToUse;
            gAudMainInfo.unk_00 = response->info.unk_00;
            for (i = 0; i < response->count; i++, message++) {
                switch (message->command) {
                case AUDIO_MSG_STREAM_DONE:
                    UAudio_StreamingSoundDone();
                    break;
                case AUDIO_MSG_MUSIC_READ:
                    UAudioDMA_FreeMusicBuf();
                    break;
                case AUDIO_MSG_MUSIC_STOPPED:
                    UAudioDMA_FreeAllMusicBufs();
                    break;
                case AUDIO_MSG_MOVIE_READ:
                    UAudioDMA_FreeMovieAudioBuf();
                    break;
                case AUDIO_MSG_MOVIE_STOPPED:
                    UAudioDMA_FreeAllMovieAudioBufs();
                    break;
                case AUDIO_MSG_VOICE_OVER_READ:
                    UAudioDMA_FreeVoiceOverBuf();
                    break;
                }
            }
            gRemoteDMAHeader.kind = AUDIO_PACKET_FREE;
        }
        UAudioDMA_SendAck(gRemoteDMAHeader.index, 0);
        return 1;
    }
    return 0;
}

void UAudio_SendCommands(void)
{
    AudioCommandBuffer *buffer = &gAudCmds[gCurAudCmd];
    s32 waited = 0;

    while (!gAudCmdReadyToSend) {
        if (!waited) {
            waited = 1;
        }
    }
    gAudCmdReadyToSend = 0;
    gAudMainInfo.time = FloatToInt(0.25f * gSimuTick);
    Mem_cpy(&buffer->mainInfo, &gAudMainInfo, sizeof(gAudMainInfo));
    gResponseHere = 0;
    gCommandsSent = 1;
    UAudioDMA_SendData(AUDIO_SEND_COMMANDS, buffer, sizeof(AudioCommandBuffer), 0);
    gCurAudCmd ^= 1;
    UAudio_InitCmdBuf(gCurAudCmd);
}

STATIC Resource *UAudio_FakeStreamData(void *data, s32 size, s32 key1, s32 key2, s32 flags)
{
    Resource *res;
    s32 total = size + 0x40;

    if (total & 0x3F) {
        total += 0x40 - (total & 0x3F);
    }
    res = Circular_MemAllocFunc(total, flags, 0x40);
    if (res) {
        u8 *dst = (u8 *)res + 0x40;

        res->data = dst;
        res->key1 = key1;
        res->key2 = key2;
        res->size = size;
        Mem_cpy(dst, data, size);
    }
    return res;
}

#ifdef VERSION_RELEASE
void UAudio_DownLoad(Resource *res)
{
    s32 done = 1;
    Resource *header;
    s32 headerSize;
    s32 bodySize;
    u8 *data;
    EngineBank *bank;
    s8 index;
    Resource *body;
    s32 size;

    if (gAudEnabled) {
        bank = res->data;
        size = (s32)res->size + ((u8 *)bank - (u8 *)res);

        if (size & 0x3F) {
            size += 0x40 - (size & 0x3F);
        }
        switch (res->key1) {
        case 'Cvkh':
            done = UAudioDMA_SendData(AUDIO_SEND_BANK_HEADER, res, size, 0);
            break;
        case 'Cvkb':
            done = UAudioDMA_SendData(AUDIO_SEND_BANK_BODY, res, size, 0);
            break;
        case 'Cshd':
            if (bank->version == 7) {
                done = UAudioDMA_SendData(AUDIO_SEND_SHD, res, size, 0);
            }
            break;
        case 'Ceng':
            if (bank->version == 2 && bank->unk_02 == 1) {
                while (gEngineBankInfo.busy == 1) {
                }
                data = (u8 *)bank + bank->offset;
                index = UAudMain_GetNextCarBankIndex();
                headerSize = bank->headerSize;
                bodySize = bank->bodySize;
                header = UAudio_FakeStreamData(data, headerSize, 'Cvkh', index, 1);
                data += headerSize;
                if (header) {
                    body = UAudio_FakeStreamData(data, bodySize, 'Cvkb', index, 1);
                    if (!body) {
                        Circular_MemFreeFunc(header);
                    } else {
                        UAudio_DownLoad(header);
                        UAudio_DownLoad(body);
                    }
                }
            }
            break;
        }
    }
    if (done) {
        Circular_MemFreeFunc(res);
    }
}
#else
void UAudio_DownLoad(Resource *res)
{
    s32 done = 1;
    Resource *header;
    s32 headerSize;
    s32 bodySize;
    u8 *data;
    EngineBank *bank;
    s8 index;
    Resource *body;
    s32 size;
    EngineBank *engine;

    if (gAudEnabled) {
        bank = res->data;
        size = (s32)res->size + ((u8 *)bank - (u8 *)res);

        if (size & 0x3F) {
            size += 0x40 - (size & 0x3F);
        }
        switch (res->key1) {
        case 'Cvkh':
            done = UAudioDMA_SendData(AUDIO_SEND_BANK_HEADER, res, size, 0);
            break;
        case 'Cvkb':
            done = UAudioDMA_SendData(AUDIO_SEND_BANK_BODY, res, size, 0);
            break;
        case 'Cshd':
            if (bank->version == 7) {
                done = UAudioDMA_SendData(AUDIO_SEND_SHD, res, size, 0);
            }
            break;
        case 'Ceng':
            if (gInFrontEnd) {
                break;
            }
            if (gCarLoadHeader.count == 0) {
                s32 n;
                CarLoadEntry *entry;
                CarSelection *setup;

                gCarLoadHeader.count = gCarSetup.count;
                gCarLoadHeader.started = 0;
                entry = gCarLoadHeader.cars;
                setup = gCarSetup.cars;
                for (n = 0; n < gCarLoadHeader.count; n++) {
                    entry->engine = pDriverID[setup->carType].engineSound;
                    entry->player = setup->player;
                    entry->sent = 0;
                    entry++;
                    setup++;
                }
                gEngineBankInfo.busy = 0;
                UAudioDMA_SendData(AUDIO_SEND_CARS, &gCarLoadHeader, sizeof(gCarLoadHeader), 0);
            }
            engine = res->data;
            if (engine->version == 2 && engine->unk_02 == 1) {
                CarLoadEntry *entry;
                s32 n;

                while (gEngineBankInfo.busy == 1) {
                }
                entry = gCarLoadHeader.cars;
                for (n = 0; n < gCarLoadHeader.count; n++, entry++) {
                    if (entry->engine == engine->engine && entry->sent == 0) {
                        gEngineBankInfo.car = n;
                        gEngineBankInfo.bank = UAudMain_GetNextCarBankIndex();
                        gEngineBankInfo.unk_03 = 0;
                        gEngineBankInfo.busy = 1;
                        entry->sent = 1;
                        UAudioDMA_SendData(AUDIO_SEND_ENGINE_BANK, (void *)&gEngineBankInfo, sizeof(gEngineBankInfo), 0);
                        break;
                    }
                }
                if (n == gCarLoadHeader.count || gEngineBankInfo.bank == -1) {
                    break;
                }
                data = (u8 *)engine + engine->offset;
                index = gEngineBankInfo.bank;
                headerSize = engine->headerSize;
                bodySize = engine->bodySize;
                header = UAudio_FakeStreamData((u8 *)engine + engine->offset, headerSize, 'Cvkh', index, 1);
                data += headerSize;
                if (header) {
                    body = UAudio_FakeStreamData(data, bodySize, 'Cvkb', index, 1);
                    if (!body) {
                        Circular_MemFreeFunc(header);
                    } else {
                        UAudio_DownLoad(header);
                        UAudio_DownLoad(body);
                    }
                }
            }
            break;
        }
    }
    if (done) {
        Circular_MemFreeFunc(res);
    }
}
#endif

STATIC void UAudio_DMAHandler(AudioPacket *packet)
{
    if (packet->kind == AUDIO_PACKET_ACK) {
        packet = &gAudDMA[packet->index];
        if (packet->kind == AUDIO_PACKET_SENT) {
            switch (packet->command) {
            case AUDIO_SEND_BANK_HEADER:
            case AUDIO_SEND_BANK_BODY:
            case AUDIO_SEND_SHD:
                Circular_MemFreeFunc((void *)packet->data);
                break;
            case AUDIO_SEND_MUSIC:
                Stream_FreeFinishedChunk((StreamChunk *)packet->data);
                break;
            case AUDIO_SEND_MOVIE:
                Stream_FreeFinishedChunk((StreamChunk *)packet->data);
                break;
            case AUDIO_SEND_VOICE_OVER:
                Stream_FreeFinishedChunk((StreamChunk *)packet->data);
                break;
            case AUDIO_SEND_COMMANDS:
                gAudCmdReadyToSend = 1;
                break;
            case AUDIO_SEND_ENGINE_BANK:
                gEngineBankInfo.busy = 0;
                break;
            }
            UAudioDMA_AckReceived(packet->index);
            UAudioDMA_SendQueue(1);
        }
    } else if (packet->kind == AUDIO_PACKET_SENT) {
        if (packet->command == AUDIO_SEND_NOW) {
            switch (packet->arg) {
            case 1:
                Stream_StopMusicStreaming();
                break;
            case 3:
                Stream_StopMovieAudioStreaming();
                break;
            }
            UAudioDMA_SendAck(packet->index, 1);
        } else if (gRemoteDMAHeader.kind == AUDIO_PACKET_FREE) {
            Mem_cpy(&gRemoteDMAHeader, packet, sizeof(AudioPacket));
            gRemoteDMAHeader.kind = AUDIO_PACKET_ACK;
            gResponseHere = 1;
        }
    }
}

STATIC void UAudio_SwitchOffWork(s32 command)
{
    Stream_ClearPlaybackQueue();
    UAudio_StopStreamingMusic(0);
    /*
     * FIXED BUG (prototype only): The prototype does not complete and remove a disc block that the game reads at this
     * time. A movie from the menu can thus start with a block of the menu music. When the player stops a movie, the
     * menu music can start with a block of the movie sound. The release completes the read and discards the sound in
     * the block first.
     */
#ifdef VERSION_RELEASE
    Stream_FinishReading();
#endif
    Stream_UpdateMusic();
    UAudio_StopStreamingMovieAudio(0);
    Stream_UpdateMovieAudio();
    UAudio_GetCommandPtr(command);
    UAudEE_SendCommandsNow();
}

void UAudio_SwitchAudio(s32 on)
{
    if (on) {
        UAudio_GetCommandPtr(AUDIO_CMD_SWITCH_ON);
        UAudEE_SendCommandsNow();
        Stream_StartMusic(1);
    } else {
        UAudio_SwitchOffWork(AUDIO_CMD_SWITCH_OFF);
    }
}

void UAudio_SwitchOffNormalAudio(void)
{
    UAudio_SwitchOffWork(AUDIO_CMD_SWITCH_OFF_NORMAL);
}

STATIC void *UAudio_GetCommandPtr(s32 command)
{
    AudioCommandBuffer *buffer = &gAudCmds[gCurAudCmd];
    AudioCommand *result;
    s32 count;

    buffer->count = buffer->count + 1;
    count = buffer->count;
    if (count > 40) {
        buffer->count = count - 1;
        return NULL;
    }
    result = &buffer->commands[count - 1];
    Mem_set(result, 0, sizeof(AudioCommand));
    result->command = command;
    return result;
}

STATIC void UAudio_AddCmdPlaySample(s32 sound, Vec4 *position, f32 a, f32 b)
{
    SampleCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_PLAY_SAMPLE);

    if (command) {
        command->sound = sound;
        command->position[0] = AUDIO_POSITION(position->x);
        command->position[1] = AUDIO_POSITION(position->y);
        command->position[2] = AUDIO_POSITION(position->z);
        command->a = AUDIO_FACTOR(a);
        command->b = AUDIO_FACTOR(b);
        command->unk_04 = 1;
    }
}

STATIC void UAudio_AddCmdPlayCockpit(s32 sound, s32 player, s32 c)
{
    CockpitCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_PLAY_COCKPIT);

    if (command) {
        command->sound = sound;
        command->player = player;
        command->unk_04 = c;
    }
}

#ifdef VERSION_RELEASE
void UAudio_AddMessageSound(s32 sound, s32 player)
#else
void UAudio_AddCockpitSound(s32 sound, s32 player)
#endif
{
    if (gAudEnabled) {
        UAudio_AddCmdPlayCockpit(sound, player, -1);
    }
}

void UAudio_AddSampleSound(s32 sound, Vec4 *position, f32 a, f32 b)
{
    if (gAudEnabled) {
        UAudio_AddCmdPlaySample(sound, position, a, b);
    }
}

void UAudio_CollisionSound(s32 sound, Vec4 *position, f32 speed)
{
    if (gAudEnabled) {
        CollisionCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_COLLISION);

        if (command) {
            command->sound = sound;
            command->position[0] = AUDIO_POSITION(position->x);
            command->position[1] = AUDIO_POSITION(position->y);
            command->position[2] = AUDIO_POSITION(position->z);
            command->speed = AUDIO_POSITION(speed) >> 8;
        }
    }
}

void UAudio_Twister(Vec4 *position, s32 on)
{
    if (gAudEnabled) {
        TwisterCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_TWISTER);

        if (command) {
            command->position[0] = AUDIO_POSITION(position->x);
            command->position[1] = AUDIO_POSITION(position->y);
            command->position[2] = AUDIO_POSITION(position->z);
            command->on = on;
        }
    }
}

#ifdef VERSION_RELEASE
void UAudio_SetStuntLevel(s32 player, s32 level)
{
    /*
     * PROBABLE BUG (release only): The limit 0x10000 does not fit in the 16-bit value. If the score of one landing is
     * 65,536 or more, the stored level is 0. The sound driver then gets the same level as for no stunt. The correct
     * limit is 0xFFFF.
     */
    gStuntLevel[player] = level < 0 ? 0 : (level > 0x10000 ? 0x10000 : level);
}

void UAudio_SendCommand20(void)
{
    if (gAudEnabled) {
        UAudio_GetCommandPtr(AUDIO_CMD_20);
        UAudEE_SendCommandsNow();
    }
}
#endif

void UAudio_SetMode(u32 mode)
{
    if (mode < 3) {
        gAudMainInfo.mode = mode;
    } else {
        gAudMainInfo.mode = 0;
    }
}

u8 UAudio_GetMode(void)
{
    return gAudMainInfo.mode;
}

void UAudio_SetNumberOfPlayers(s32 count)
{
    gAudMainInfo.numPlayers = count;
}

STATIC void UAudEE_SetVolume(s32 channel, s32 volume)
{
    VolumeCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_SET_VOLUME);

    if (command) {
        command->channel = channel;
        command->volume = volume;
    }
}

#ifdef VERSION_RELEASE
void UAudio_MuteSfxAndEngines(void)
{
    gSavedSfxVolume = UAudio_GetSfxVolume();
    gSavedEngineVolume = UAudio_GetEngineVolume();
    UAudio_SetSfxVolume(0);
    UAudio_SetEngineVolume(0);
}

void UAudio_RestoreSfxAndEngines(void)
{
    if (gSavedSfxVolume >= 0) {
        UAudio_SetSfxVolume(gSavedSfxVolume);
        UAudio_SetEngineVolume(gSavedEngineVolume);
        gSavedSfxVolume = -1;
        gSavedEngineVolume = -1;
    }
}
#endif

void UAudio_SetSfxVolume(s32 volume)
{
    gAudMainInfo.sfxVolume = volume < 0 ? 0 : (volume > 127 ? 127 : volume);
    UAudEE_SetVolume(AUDIO_CHANNEL_SFX, gAudMainInfo.sfxVolume);
}

s32 UAudio_GetSfxVolume(void)
{
    return gAudMainInfo.sfxVolume;
}

void UAudio_SetMusicVolume(s32 volume)
{
    gAudMainInfo.musicVolume = volume < 0 ? 0 : (volume > 127 ? 127 : volume);
    UAudEE_SetVolume(AUDIO_CHANNEL_MUSIC, gAudMainInfo.musicVolume);
}

s32 UAudio_GetMusicVolume(void)
{
    return gAudMainInfo.musicVolume;
}

s32 UAudio_GetMusicVolumeToUse(void)
{
    return gAudMainInfo.musicVolumeToUse;
}

void UAudio_SetMovieVolume(s32 volume)
{
    gAudMainInfo.movieVolume = volume < 0 ? 0 : (volume > 127 ? 127 : volume);
    UAudEE_SetVolume(AUDIO_CHANNEL_MOVIE, gAudMainInfo.movieVolume);
}

#ifdef VERSION_RELEASE
s32 UAudio_GetMovieVolume(void)
{
    return gAudMainInfo.movieVolume;
}
#endif

void UAudio_SetAnnouncerVolume(s32 volume)
{
    gAudMainInfo.announcerVolume = volume < 0 ? 0 : (volume > 127 ? 127 : volume);
    UAudEE_SetVolume(AUDIO_CHANNEL_ANNOUNCER, gAudMainInfo.announcerVolume);
}

s32 UAudio_GetAnnouncerVolume(void)
{
    return gAudMainInfo.announcerVolume;
}

s32 UAudio_GetAnnouncerVolumeToUse(void)
{
    return gAudMainInfo.announcerVolumeToUse;
}

void UAudio_SetEngineVolume(s32 volume)
{
    gAudMainInfo.engineVolume = volume < 0 ? 0 : (volume > 127 ? 127 : volume);
    UAudEE_SetVolume(AUDIO_CHANNEL_ENGINE, gAudMainInfo.engineVolume);
}

s32 UAudio_GetEngineVolume(void)
{
    return gAudMainInfo.engineVolume;
}

void UAudio_UnloadBanks(void)
{
    UAudio_SwitchAudio(0);
    UAudioDMA_ClearSlowMem();
    UAudEE_CloseEngines();
    UAudio_SubCloseModule();
    UAudEE_SendCommandsNow();
}

void UAudio_StopStreamingMusic(s32 unused)
{
    if (gAudEnabled) {
        gMusicState = 0;
        UAudio_GetCommandPtr(AUDIO_CMD_STOP_MUSIC);
        UAudio_ProcessPacket();
        UAudio_SendCommands();
        Stream_StopMusicStreaming();
    }
}

void UAudio_StopActiveStream(void)
{
    UAudioDMA_SendNow(0, 0);
}

StreamAudioChunk *UAudio_StartMusic(void)
{
    StreamAudioChunk *chunk = NULL;

    if (gAudEnabled) {
        UAudio_StopActiveStream();
        UAudioDMA_SendNow(2, 0);
        gMusicState = 1;
        chunk = UAudio_GetNextMusicChunk(1);
        UAudio_GetNextMusicChunk(0);
        UAudio_GetCommandPtr(AUDIO_CMD_START_MUSIC);
    }
    return chunk;
}

STATIC StreamAudioChunk *UAudio_GetNextMusicChunk(s32 unused)
{
    void *data = NULL;
    StreamAudioChunk *chunk = Stream_GetNextMusicChunk();

    if (chunk) {
        data = (u8 *)chunk + 0x40;
    }
    if (data) {
        UAudioDMA_SendData(AUDIO_SEND_MUSIC, chunk, chunk->head.size, 0);
    }
    return chunk;
}

s32 UAudio_TransferStreamDataToSpuRAM(StreamAudioChunk *chunk)
{
    s32 size = chunk->head.size;

    if (size % 64) {
        return 0;
    }
    UAudioDMA_SendData(AUDIO_SEND_VOICE_OVER, chunk, size, 0);
    return 1;
}

u8 UAudio_InitStreamingSound(s32 stream)
{
    u8 ok = 0;

    if (gAudEnabled) {
        InitStreamCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_INIT_STREAM);

        if (command) {
            command->stream = stream;
            ok = 1;
        }
    }
    return ok;
}

s32 UAudio_PlayStreamingSound(void)
{
#ifdef VERSION_RELEASE
    return UAudio_GetCommandPtr(AUDIO_CMD_PLAY_STREAM) ? 1 : 0;
#else
    /*
     * PROBABLE FIXED BUG (prototype only): The prototype reports success although the command buffer can be full. The
     * sound driver then does not get the command, and the game continues to wait for the end of the clip. Normal
     * speech stops until an urgent speech request resets the state. The release returns 0, and the game marks the
     * clip as done.
     */
    UAudio_GetCommandPtr(AUDIO_CMD_PLAY_STREAM);
    return 1;
#endif
}

s32 UAudio_TicksOfMusicStreamDataInSRAM(void)
{
    return UAudioDMA_MusicBufsUsed() * 0x48C;
}

void UAudio_SetAmbientStream(s32 id, Actor *actor)
{
    ambientStreamNumber = id;
    if (id == -1) {
        ambientStreamActorID = -1;
        pAmbientStreamActor = NULL;
    } else if (actor) {
        pAmbientStreamActor = actor;
        ambientStreamActorID = pAmbientStreamActor->id;
    }
    UAudio_SetAmbientStreamInfo(AUDIO_CMD_SET_AMBIENT);
}

STATIC void UAudio_SetAmbientStreamInfo(s32 kind)
{
    AmbientStreamCommand *command = UAudio_GetCommandPtr((u8)kind);
    Actor *actor;

    if (command) {
        command->stream = ambientStreamNumber;
        command->actorID = ambientStreamActorID;
        actor = pAmbientStreamActor;
        if (actor) {
            command->position[0] = AUDIO_POSITION(actor->position.x);
            command->position[1] = AUDIO_POSITION(pAmbientStreamActor->position.y);
            command->position[2] = AUDIO_POSITION(pAmbientStreamActor->position.z);
        } else {
            command->position[0] = 0;
            command->position[1] = 0;
            command->position[2] = 0;
        }
    }
}

void UAudio_SetStreamPlayer(s32 id, CarActor *car)
{
    StreamPlayerCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_STREAM_PLAYER);

    if (command) {
        command->stream = id;
        if (car) {
            command->player = car->driver->number;
        } else {
            command->player = -1;
        }
    }
}

void UAudio_StopStreamingSound(void)
{
    UAudio_GetCommandPtr(AUDIO_CMD_STOP_STREAM);
    UAudio_StreamingSoundDone();
}

STATIC void UAudio_StreamingSoundDone(void)
{
    UAudio_SetAmbientStream(-1, NULL);
    Stream_AudioStreamDone();
}

void UAudio_StopStreamingMovieAudio(s32 unused)
{
    if (gAudEnabled) {
        gMovieAudioState = 0;
        UAudio_GetCommandPtr(AUDIO_CMD_STOP_MOVIE);
        UAudio_ProcessPacket();
        UAudio_SendCommands();
        Stream_StopMovieAudioStreaming();
    }
}

StreamAudioChunk *UAudio_StartMovieAudio(void)
{
    StreamAudioChunk *chunk = NULL;

    if (gAudEnabled) {
        UAudio_StopActiveStream();
        UAudioDMA_SendNow(4, 0);
        gMovieAudioState = 1;
        chunk = UAudio_GetNextMovieAudioChunk(1);
        UAudio_GetCommandPtr(AUDIO_CMD_START_MOVIE);
    }
    return chunk;
}

STATIC StreamAudioChunk *UAudio_GetNextMovieAudioChunk(s32 unused)
{
    void *data = NULL;
    StreamAudioChunk *chunk = Stream_GetNextMovieAudioChunk();

    if (chunk) {
        data = (u8 *)chunk + 0x40;
    }
    if (data) {
        UAudioDMA_SendData(AUDIO_SEND_MOVIE, chunk, chunk->head.size, 0);
    }
    return chunk;
}

STATIC void UAudEE_InitEngineInfo(void)
{
    gCarBankIndex = 2;
#ifndef VERSION_RELEASE
    gCarLoadHeader.count = 0;
#endif
}

STATIC void UAudEE_CloseEngines(void)
{
#ifdef VERSION_RELEASE
    UAudio_GetCommandPtr(AUDIO_CMD_CLOSE_ENGINES);
    UAudEE_InitEngineInfo();
#else
    if (gCarLoadHeader.count) {
        UAudio_GetCommandPtr(AUDIO_CMD_CLOSE_ENGINES);
        UAudEE_InitEngineInfo();
    }
#endif
}

STATIC s8 UAudMain_GetNextCarBankIndex(void)
{
    s8 index = -1;

    if (gCarBankIndex < 10) {
        index = gCarBankIndex++;
    }
    return index;
}

#ifdef VERSION_RELEASE
void UAudEE_SendCommandsNow(void)
#else
STATIC void UAudEE_SendCommandsNow(void)
#endif
{
    UAudio_ProcessPacket();
    UAudio_SendCommands();
}

#ifdef VERSION_RELEASE
STATIC void UAudEE_UpdateCars(void)
{
    CarActor *car;
    AudioCar *out;
    s32 i;
    Vehicle *vehicle;
    s32 player;

    if (gCarSetup.count == 0) {
        return;
    }
    gAudCmds[gCurAudCmd].hasCars = 1;
    for (i = 0; i < gNumCarsInRace; i++) {
        car = gCarList[i];
        vehicle = (Vehicle *)car->vehicle;
        out = &gAudCmds[gCurAudCmd].cars[car->selection];
        out->active = 1;
        out->position[0] = AUDIO_POSITION(vehicle->body->matrix.row[3].x);
        out->position[1] = AUDIO_POSITION(vehicle->body->matrix.row[3].y);
        out->position[2] = AUDIO_POSITION(vehicle->body->matrix.row[3].z);
        out->speed = AUDIO_POSITION(car->speed) >> 8;
        out->gear = vehicle->control.engine.gear;
        out->engineSpeed = FloatToInt(256.0f * (vehicle->control.engine.smoothSpeed / 60.0f));
        out->throttle = vehicle->control.engine.throttle == 0.0f ? 0 : 1;
        player = gCarSetup.cars[car->selection].player;
        if (player == -1) {
            out->cockpit = 0;
        } else {
            out->cockpit = AICamera_CockpitCamera(player, vehicle);
        }
        /*
         * BUG (release only): slipAlong and slipAcross are bytes, but the code does not limit the values. When the
         * car brakes with all four wheels above approximately 83 mph, slipAlong is 256 and the byte becomes 0.
         * slipAcross also starts again from 0 when the sum of the four wheels is 2 or more. The European sound driver
         * uses these bytes for the skid sound, thus the sound can become quiet or stop when the slip is largest.
         */
        out->slipAlong = FloatToInt(64.0f * (vehicle->suspension.slipAlong.x + vehicle->suspension.slipAlong.y + vehicle->suspension.slipAlong.z + vehicle->suspension.slipAlong.w));
        out->slipAcross = FloatToInt(128.0f * (vehicle->suspension.slipAcross[0] + vehicle->suspension.slipAcross[1] + vehicle->suspension.slipAcross[2] + vehicle->suspension.slipAcross[3]));
        out->slip = FloatToInt(255.0f * vehicle->suspension.meanSlip);
        if (vehicle->suspension.wheelsOnGround == 0) {
            out->surface = -1;
        } else {
            out->surface = *vehicle->collision->poly ? (*vehicle->collision->poly)->surface : 0;
        }
        out->distance = AUDIO_POSITION(vehicle->body->distance);
        if (player >= 0) {
            out->stuntLevel = gStuntLevel[player];
            out->altitude = AUDIO_POSITION(vehicle->altitude);
            out->spinSpeed = AUDIO_POSITION(vehicle->body->spinSpeed);
        } else {
            out->stuntLevel = 0;
        }
        if (gAudCarsSent) {
            out->first = 0;
        } else {
            out->first = 1;
            out->number = car->number;
            out->id = car->id;
            out->maxEngineSpeed = FloatToInt(256.0f * (vehicle->control.engine.data->maxSpeed / 60.0f));
            out->idleEngineSpeed = FloatToInt(256.0f * (vehicle->control.engine.data->idleSpeed / 60.0f));
            out->rocket = gCarSetup.cars[vehicle->car->selection].carType == CAR_TYPE_THOR || gCarSetup.cars[vehicle->car->selection].carType == CAR_TYPE_LAND_SHARK;
        }
        out->engineSound = 0;
        out->powerups = vehicle->powerups;
        if (vehicle->fenceTimer != 0.0f) {
            out->powerups |= AUDIO_CAR_ON_FENCE;
            out->fenceKind = vehicle->collision->fenceKind;
        } else {
            out->powerups &= ~AUDIO_CAR_ON_FENCE;
            out->fenceKind = -1;
        }
    }
    gStuntLevel[1] = 0;
    gStuntLevel[0] = 0;
    gAudCarsSent = 1;
}

STATIC void UAudEE_UpdateFrontEndCars(void)
{
    Vehicle **vehicles = (Vehicle **)pFEndData->vehicles;
    s32 position[3] = { 0, 0, 0 };
    AudioCar *out;
    s32 i;
    s32 *hidden;
    u8 carType;

    position[0] = AUDIO_POSITION(1000.0f);
    position[1] = AUDIO_POSITION(1000.0f);
    position[2] = AUDIO_POSITION(1000.0f);
    hidden = NULL;
    if (!gAudFrontEndCars) {
        if (!gAudFrontEndCarsShown) {
            return;
        }
        gAudFrontEndCarsShown = 0;
        hidden = position;
    } else {
        if (gAudMainInfo.numPlayers == 1 && !vehicles[0]) {
            return;
        }
        if (gAudMainInfo.numPlayers == 2 && (!vehicles[0] || !vehicles[1])) {
            return;
        }
        gAudFrontEndCarsShown = 1;
    }
    gAudCmds[gCurAudCmd].hasCars = 1;
    for (i = 0; i < gAudMainInfo.numPlayers; i++) {
        out = &gAudCmds[gCurAudCmd].cars[i];
        out->active = 1;
        if (hidden) {
            out->position[0] = hidden[0];
            out->position[1] = hidden[1];
            out->position[2] = hidden[2];
            out->speed = 0;
            out->gear = 0;
            out->engineSpeed = 0;
            out->throttle = 0;
            out->cockpit = 0;
            out->stuntLevel = 0;
            out->altitude = 0;
            out->spinSpeed = 0;
            out->slipAlong = 0;
            out->slipAcross = 0;
            out->slip = 0;
            out->surface = -1;
            out->distance = 0;
            out->powerups = 0;
        } else {
            out->position[0] = AUDIO_POSITION(vehicles[i]->body->matrix.row[3].x);
            out->position[1] = AUDIO_POSITION(vehicles[i]->body->matrix.row[3].y);
            out->position[2] = AUDIO_POSITION(vehicles[i]->body->matrix.row[3].z);
            out->speed = 0;
            out->gear = vehicles[i]->control.engine.gear;
            out->engineSpeed = FloatToInt(256.0f * (vehicles[i]->control.engine.smoothSpeed / 60.0f));
            out->throttle = vehicles[i]->control.engine.throttle == 0.0f ? 0 : 1;
            out->cockpit = 0;
            out->stuntLevel = 0;
            out->altitude = 0;
            out->spinSpeed = 0;
            out->slipAlong = FloatToInt(64.0f * (vehicles[i]->suspension.slipAlong.x + vehicles[i]->suspension.slipAlong.y + vehicles[i]->suspension.slipAlong.z + vehicles[i]->suspension.slipAlong.w));
            out->slipAcross = FloatToInt(128.0f * (vehicles[i]->suspension.slipAcross[0] + vehicles[i]->suspension.slipAcross[1] + vehicles[i]->suspension.slipAcross[2] + vehicles[i]->suspension.slipAcross[3]));
            out->slip = FloatToInt(255.0f * vehicles[i]->suspension.meanSlip);
            if (vehicles[i]->suspension.wheelsOnGround == 0) {
                out->surface = -1;
            } else {
                out->surface = *vehicles[i]->collision->poly ? (*vehicles[i]->collision->poly)->surface : 0;
            }
            out->distance = 0;
            out->powerups = vehicles[i]->powerups;
        }
        if (gAudCarsSent) {
            out->first = 0;
            out->engineSound = 0;
        } else {
            carType = gCarSetup.cars[(u16)((s16)vehicles[i]->car->number - 10000)].carType;
            out->first = 1;
            out->engineSound = pDriverID[carType].engineSound;
            out->maxEngineSpeed = FloatToInt(256.0f * (vehicles[i]->control.engine.data->maxSpeed / 60.0f));
            out->idleEngineSpeed = FloatToInt(256.0f * (vehicles[i]->control.engine.data->idleSpeed / 60.0f));
            out->rocket = gCarSetup.cars[vehicles[i]->car->selection].carType == CAR_TYPE_THOR || gCarSetup.cars[vehicles[i]->car->selection].carType == CAR_TYPE_LAND_SHARK;
        }
    }
    gAudCarsSent = 1;
}

void UAudio_SetMicrophones(void)
{
    s32 i;
    AudioMicrophone *microphone;
    CameraAI *cameraAI;
    Camera *camera;
    Vec4 *axis;
    s32 row;
    s32 column;
    u8 terrain;
    u16 flags;

    for (i = 0; i < gAudMainInfo.numPlayers; i++) {
        microphone = &gAudCmds[gCurAudCmd].microphones[i];
        terrain = 0;
        if (gAudFrontEndCars) {
            camera = pFEndData->camera[i];
        } else {
            cameraAI = AICamera_GetAICamera(i);
            if (cameraAI) {
                camera = cameraAI->camera;
            } else {
                camera = NULL;
            }
        }
        if (!camera) {
            continue;
        }
        axis = (Vec4 *)&camera->worldToView;
        for (row = 0; row < 3; row++) {
            for (column = 0; column < 3; column++) {
                microphone->axes[row][column] = AUDIO_FACTOR(((f32 *)axis)[column]);
            }
            axis++;
        }
        microphone->position[0] = AUDIO_POSITION(camera->world.row[3].x);
        microphone->position[1] = AUDIO_POSITION(camera->world.row[3].y);
        microphone->position[2] = AUDIO_POSITION(camera->world.row[3].z);
        flags = camera->terrain->flags;
        if (flags & 0x800) {
            terrain++;
        }
        if (flags & 2) {
            terrain += 2;
        }
        microphone->terrain = terrain;
        microphone->active = 1;
    }
}
#else
STATIC void UAudEE_UpdateCars(void)
{
    CarActor *car;
    AudioCar *out;
    s32 i;
    Vehicle *vehicle;

    if (gCarLoadHeader.count == 0) {
        return;
    }
    gAudCmds[gCurAudCmd].hasCars = 1;
    for (i = 0; i < gNumCarsInRace; i++) {
        car = gCarList[i];
        vehicle = (Vehicle *)car->vehicle;
        out = &gAudCmds[gCurAudCmd].cars[car->selection];
        out->active = 1;
        out->position[0] = AUDIO_POSITION(vehicle->body->matrix.row[3].x);
        out->position[1] = AUDIO_POSITION(vehicle->body->matrix.row[3].y);
        out->position[2] = AUDIO_POSITION(vehicle->body->matrix.row[3].z);
        out->speed = AUDIO_POSITION(car->speed) >> 8;
        out->gear = vehicle->control.engine.gear;
        out->engineSpeed = FloatToInt(256.0f * (vehicle->control.engine.speed / 60.0f));
        out->throttle = vehicle->control.engine.throttle == 0.0f ? 0 : 1;
        if (gCarSetup.cars[car->selection].player == -1) {
            out->cockpit = 0;
        } else {
            out->cockpit = AICamera_CockpitCamera(gCarSetup.cars[car->selection].player, vehicle);
        }
        out->slip = FloatToInt(255.0f * vehicle->suspension.meanSlip);
        if (vehicle->suspension.wheelsOnGround == 0) {
            out->surface = -1;
        } else {
            out->surface = *vehicle->collision->poly ? (*vehicle->collision->poly)->surface : 0;
        }
        out->distance = AUDIO_POSITION(vehicle->body->distance);
        if (gCarLoadHeader.started) {
            out->first = 0;
        } else {
            out->first = 1;
            out->number = car->number;
            out->id = car->id;
            out->maxEngineSpeed = FloatToInt(256.0f * (vehicle->control.engine.data->maxSpeed / 60.0f));
            out->idleEngineSpeed = FloatToInt(256.0f * (vehicle->control.engine.data->idleSpeed / 60.0f));
            out->rocket = gCarSetup.cars[vehicle->car->selection].carType == CAR_TYPE_THOR || gCarSetup.cars[vehicle->car->selection].carType == CAR_TYPE_LAND_SHARK;
        }
        out->powerups = vehicle->powerups;
    }
    gCarLoadHeader.started = 1;
}

void UAudio_SetMicrophones(u32 count)
{
    u32 i;
    AudioMicrophone *microphone;
    CameraAI *camera;
    Vec4 *axis;
    s32 row;
    s32 column;

    if (count >= 3) {
        return;
    }
    {
        for (i = 0; i < count; i++) {
            microphone = &gAudCmds[gCurAudCmd].microphones[i];
            camera = AICamera_GetAICamera(i);
            axis = (Vec4 *)&camera->camera->worldToView;
            for (row = 0; row < 3; row++) {
                for (column = 0; column < 3; column++) {
                    microphone->axes[row][column] = AUDIO_FACTOR(((f32 *)axis)[column]);
                }
                axis++;
            }
            microphone->position[0] = AUDIO_POSITION(camera->camera->world.row[3].x);
            microphone->position[1] = AUDIO_POSITION(camera->camera->world.row[3].y);
            microphone->position[2] = AUDIO_POSITION(camera->camera->world.row[3].z);
            microphone->velocity[0] = AUDIO_POSITION(camera->velocity.x);
            microphone->velocity[1] = AUDIO_POSITION(camera->velocity.y);
            microphone->velocity[2] = AUDIO_POSITION(camera->velocity.z);
            microphone->terrain = camera->camera->terrain->flags & 2;
            microphone->active = 1;
        }
    }
}

#endif

#ifdef VERSION_RELEASE
void UAudio_SubInitModule(s32 frontEnd)
{
    SubInitCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_SUB_INIT);
    SubInitCar *entry;
    CarSelection *setup;
    s32 i;

    gStuntLevel[1] = 0;
    gAudFrontEndCars = 0;
    gAudFrontEndCarsShown = 0;
    gStuntLevel[0] = 0;
    gAIGasOverride = 0;
    gSndToPlayIndex = 0;
    UAudEE_InitEngineInfo();
    if (command) {
        if (frontEnd) {
            command->locale = 7;
            command->track = 1;
            command->numCars = 2;
            command->numPlayers = 0;
            command->unk_05 = 0;
            gAudMainInfo.numPlayers = 0;
        } else {
            command->locale = gFEData.locale;
            command->track = gFEData.track;
            command->numCars = gCarSetup.count;
            command->numPlayers = gFEData.demo ? 1 : gFEData.numPlayers;
            command->unk_05 = 0;
            gAudMainInfo.numPlayers = command->numPlayers;
        }
        entry = command->cars;
        setup = gCarSetup.cars;
        gAudCarsSent = 0;
        for (i = 0; i < command->numCars; i++) {
            entry->engine = frontEnd ? 0 : pDriverID[setup->carType].engineSound;
            entry->player = frontEnd ? i : setup->player;
            entry->sent = 0;
            entry++;
            setup++;
        }
        gEngineBankInfo.busy = 0;
    }
    UAudio_InitTravelSnds();
    UAudEE_SendCommandsNow();
    gAudSubEnabled = 1;
}
#else
void UAudio_SubInitModule(void)
{
    UAudio_GetCommandPtr(AUDIO_CMD_SUB_INIT);
    gAIGasOverride = 0;
    UAudEE_SendCommandsNow();
}
#endif

void UAudio_SubCloseModule(void)
{
    UAudio_VerifyTravelSoundsCleared();
    UAudio_GetCommandPtr(AUDIO_CMD_SUB_CLOSE);
#ifdef VERSION_RELEASE
    gAudSubEnabled = 0;
#endif
}

STATIC void UAudio_InitTravelSnds(void)
{
    u32 i;
    AudioNode *node;

    Mem_set(gAmbientSounds, 0, sizeof(gAmbientSounds));
    List_Reset(&gAmbFreeList);
    List_Reset(&gAmbUsedList);
    node = gAmbientSounds;
    for (i = 0; i < NUM_TRAVEL_SOUNDS; i++) {
        node->unk_04 = 0;
        node->unk_00 = -1;
        node->id = i;
#ifdef VERSION_RELEASE
        node->active = 0;
#endif
        List_AddTail(&gAmbFreeList, node);
        node++;
    }
}

s32 UAudio_AddTravelSound(s16 sound, Vec4 *position, f32 a, f32 b)
{
    AudioNode *node = gAmbFreeList.head;

    if (sound < -1) {
        return -1;
    }
    if (gAmbFreeList.count) {
        List_DelItem(&gAmbFreeList, node);
    } else {
        return -1;
    }
    List_AddTail(&gAmbUsedList, node);
    AmbientSoundWork(AUDIO_TRAVEL_ADD, sound, position, a, b, node->id);
#ifdef VERSION_RELEASE
    node->active = 1;
#endif
    return node->id;
}

void UAudio_ChangeTravelSound(Vec4 *position, s32 id, f32 a, f32 b)
{
    AmbientSoundWork(AUDIO_TRAVEL_CHANGE, 0, position, a, b, id);
}

STATIC void AmbientSoundWork(s8 kind, s16 sound, Vec4 *position, f32 a, f32 b, s32 id)
{
    TravelCommand *command = UAudio_GetCommandPtr(AUDIO_CMD_TRAVEL);

    if (command) {
        command->kind = kind;
        command->sound = sound;
        command->id = id;
        if (kind < AUDIO_TRAVEL_DELETE) {
            command->position[0] = AUDIO_POSITION(position->x);
            command->position[1] = AUDIO_POSITION(position->y);
            command->position[2] = AUDIO_POSITION(position->z);
            command->a = AUDIO_FACTOR(a);
            command->b = AUDIO_FACTOR(b);
        }
    }
}

void UAudio_DelTravelSound(s32 id)
{
    Vec4 position;
    AudioNode *node = &gAmbientSounds[id];

#ifdef VERSION_RELEASE
    if (!node->active) {
        return;
    }
    node->active = 0;
#endif
    List_DelItem(&gAmbUsedList, node);
    List_AddTail(&gAmbFreeList, node);
    AmbientSoundWork(AUDIO_TRAVEL_DELETE, 0, &position, 0.0f, 0.0f, id);
}

STATIC void UAudio_VerifyTravelSoundsCleared(void)
{
    if (gAmbUsedList.count) {
        AudioNode *node = gAmbUsedList.head;

        while (node) {
            AudioNode *next = node->next;

            UAudio_DelTravelSound(node->id);
            node = next;
        }
    }
}

STATIC void List_Reset(AudioList *list)
{
    list->head = NULL;
    list->tail = NULL;
    list->count = 0;
}

STATIC void List_AddTail(AudioList *list, AudioNode *node)
{
    if (list->count) {
        list->tail->next = node;
    } else {
        list->head = node;
    }
    node->prev = list->tail;
    node->next = NULL;
    list->tail = node;
    list->count++;
}

STATIC void List_DelItem(AudioList *list, AudioNode *node)
{
    if (list->count && node) {
        if (node == list->tail) {
            if (node->prev) {
                list->tail = node->prev;
                node->prev->next = NULL;
            } else {
                list->tail = NULL;
                list->head = NULL;
            }
        } else if (node == list->head) {
            if (node->next) {
                list->head = node->next;
                node->next->prev = NULL;
            } else {
                list->tail = NULL;
                list->head = NULL;
            }
        } else {
            node->prev->next = node->next;
            node->next->prev = node->prev;
        }
        list->count--;
    }
}

GLOBAL(s32 gAudEnabled);
GLOBAL(s32 gAIGasOverride);
#ifdef VERSION_RELEASE
GLOBAL(s32 gAudSubEnabled);
GLOBAL(s32 gAudCarsSent);
GLOBAL(s32 gAudFrontEndCars);
GLOBAL(s32 gAudFrontEndCarsShown);
GLOBAL(u16 gStuntLevel[2]);
GLOBAL(s32 gSavedSfxVolume);
GLOBAL(s32 gSavedEngineVolume);
#endif
GLOBAL(volatile s32 gCurAudCmd);
GLOBAL(volatile s32 gCommandsSent);
GLOBAL(volatile s32 gResponseHere);
GLOBAL(AudioList gAmbUsedList);
GLOBAL(AudioList gAmbFreeList);
GLOBAL(AudioNode gAmbientSounds[NUM_TRAVEL_SOUNDS]);
GLOBAL(Actor *volatile pAmbientStreamActor);
GLOBAL(s32 ambientStreamActorID);
GLOBAL(s32 ambientStreamNumber);
GLOBAL(s8 gCarBankIndex);
GLOBAL(volatile EngineBankInfo gEngineBankInfo);
GLOBAL(CarLoadHeader gCarLoadHeader);
GLOBAL(AudioPacket gRemoteDMAHeader);
GLOBAL(AudioMainInfo gAudMainInfo);
GLOBAL(s32 gMovieAudioState);
GLOBAL(s32 gMusicState);
GLOBAL(volatile s32 gAudCmdReadyToSend);
GLOBAL(AudioCommandBuffer gAudCmds[2]);
