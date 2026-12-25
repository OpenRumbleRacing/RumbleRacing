/*
 * This file declares the permanent data of the front end. The data includes the options, the
 * names of the players, the car and track selections, the records and the championship
 * results. It also declares the format of the data that the game writes to the memory card.
 * The front end and the race modules use this data.
 */

#ifndef FE_UTILS_H
#define FE_UTILS_H
#include "types.h"

typedef struct {
    u8   unk_00[0x10];
    s32  size;
    u8   unk_14[0xC];
    char name[0x20];
} MemCrd_DirEntry;
typedef struct {
    char name[9];
    u8   set;
    s8   record;
} FE_Name;
ASSERT_SIZE(FE_Name, 11);
typedef struct {
    u8  open;
    u8  pad;
    s16 group[3];
    s16 track[3];
} FE_CupLock;
ASSERT_SIZE(FE_CupLock, 14);
typedef union {
    u16 v[0x99];
    u8 b[0x132];
    struct {
        u8         cars[36][3];
        u8         tracks[8][2];
        FE_CupLock cups[13];
    } s;
} FE_Locks;

enum { FE_OPTION1_VEHICLES, FE_OPTION1_LAPS, FE_OPTION1_SELECT_OPPONENTS };
enum { FE_OPTION2_VEHICLES, FE_OPTION2_TEAMS, FE_OPTION2_LAPS, FE_OPTION2_SELECT_OPPONENTS };

#define FE_CARD_OP_ASK_LOAD        4
#define FE_CARD_OP_ASK_SAVE        3
#define FE_CARD_OP_SAVING          2
#define FE_CARD_OP_LOADING         1
#define FE_CARD_OP_IDLE            0
#define FE_CARD_OP_CHECKING        (-1)
#define FE_CARD_OP_NO_SPACE        (-2)
#define FE_CARD_OP_SAVE_FAILED     (-3)
#define FE_CARD_OP_LOAD_FAILED     (-4)
#define FE_CARD_OP_SAVED           (-5)
#define FE_CARD_OP_LOADED          (-6)
#define FE_CARD_OP_SAVE_FOUND      (-7)
#define FE_CARD_OP_SAVE_NOT_FOUND  (-8)
#define FE_CARD_OP_SAVE_ABORTED    (-9)
#define FE_CARD_OP_LOAD_ABORTED    (-10)

#define FE_CARD_NONE         (-1)
#define FE_CARD_READY        0
#define FE_CARD_UNFORMATTED  1
#define FE_CARD_CHECKING     2
#define FE_CARD_LOADING      3
#define FE_CARD_SAVING       4

#define FE_DIR_FORMATTING  (-2)
#define FE_DIR_ASK_FORMAT  (-1)
#define FE_DIR_NOT_READ    0
#define FE_DIR_READ        1

#define FE_SAVE_FILE_CORRUPT (-2)
#define FE_SAVE_FILE_NONE    (-1)
#define FE_SAVE_FILE_GOOD    1

typedef struct {
    char name[10];
    u16  lap;
    s32  time;
} FE_RaceRecord;
typedef struct {
    char name[12];
    s32  score;
    s32  time;
} FE_StuntRecord;

typedef struct {
    u8   place;
    u32  time;
    u32  bestLap;
    u8   unk_0C;
    u8   points;
    u32  totalTime;
    s32  unk_14;
} FE_Standing;
ASSERT_SIZE(FE_Standing, 0x18);

typedef struct {
    s8   award;
    s32  time;
    char name[12];
} FE_ChampScore1;
typedef struct {
    s8   award;
    s32  time;
    char name1[9];
    char name2[9];
} FE_ChampScore2;
ASSERT_SIZE(FE_ChampScore1, 0x14);
ASSERT_SIZE(FE_ChampScore2, 0x1C);

typedef struct {
    u16      version;
    FE_Name  names[2];
    u8       grandChampion;
    u8       unk_0019;
    FE_Locks locks;
    u8       difficulty;
    u8       powerUps;
    u8       camera[3];
    u8       hudDetail[3];
    u8       setName;
    u8       loadSave;
    u8       clear;
    u8       lookBack;
    u8       singleRace[2];
    u8       champRace[2];
    s8       raceOptions1[3];
    s8       raceOptions2[4];
    u8       playerCar[2];
    u8       playerSkin[2];
    u8       teammateCar[2];
    u8       teammateSkin[2];
    u8       rivalCar[7];
    u8       rivalSkin[7];
    u8       locale;
    u8       track;
    u8       cup;
    u8       raceLocale;
    u8       raceTrack;
    u8       stuntLocale;
    u8       stuntTrack;
    FE_RaceRecord raceRecords[8][2][11];
    FE_StuntRecord stuntRecords[8][2][10];
    u8       volume[4];
    s8       voiceFrequency;
    u8       soundMode;
    s8       controllerType[2];
    u8       controllerConfig[2];
    u8       vibration[2];
    u8       hallCup;
    u8       hallTable;
    FE_ChampScore1 champs1[13][5];
    FE_ChampScore2 champs2[13][5];
    u16      checksum;
    u16      sum;
} FE_SaveData;
ASSERT_SIZE(FE_SaveData, 0x2544);

typedef struct {
    u8   state;
    u8   unk_001[3];
    FE_Standing standings[8];
    FE_Name names[2];
    u8   numPlayers;
    u8   raceType;
    u8   laps;
    u8   controlsPending;
    u16  askToSave;
    u8   saveAccepted;
    u8   demoTurn;
    u8   demo;
    u8   grandChampion;
    char trackName[0x18];
    f32  knob;
    s16  timeLimit;
    FE_Locks locks;
#ifdef VERSION_RELEASE
    u8   unk_234;
#endif
    u8   difficulty;
    u8   powerUps;
    u8   setName;
    u8   loadSave;
    u8   clear;
    u8   hudDetail[3];
    u8   camera[3];
    u8   lookBack;
    u8   singleRace[2];
    u8   champRace[2];
    u8   raceMenuSel;
    u8   teamRace;
    s8   championship;
    u8   stuntChallenge;
    s8   numRaces;
    s8   race;
    s8   cupGroups[3];
    s8   cupTracks[3];
    s8   raceOptions1[4];
    s8   raceOptions2[4];
    u8   unk_258;
    u8   playerCar[2];
    u8   playerSkin[2];
    u8   teammateCar[2];
    u8   teammateSkin[2];
    u8   rivalCar[7];
    u8   rivalSkin[7];
    u8   locale;
    u8   track;
    u8   cup;
    u8   shownTrack[2];
    u8   raceLocale;
    u8   raceTrack;
    u8   stuntLocale;
    u8   stuntTrack;
    FE_RaceRecord raceRecords[8][2][11];
    FE_StuntRecord stuntRecords[8][2][10];
    u8   volume[4];
    s8   voiceFrequency;
    u8   soundMode;
    s8   controllerType[2];
    u8   controllerConfig[2];
    u8   vibration[2];
    u8   hallCup;
    u8   hallTable;
    FE_ChampScore1 champs1[13][5];
    FE_ChampScore2 champs2[13][5];
    u8   unk_2638;
    s8   answer;
    u8   scansToWait;
    s32  slot;
#ifdef VERSION_RELEASE
    u8   unk_2644[0x3C];
#endif
    MemCrd_DirEntry dir[20];
    s32  numDirEntries;
    s32  cardState;
    s32  prevCardState;
    s8   dirState;
    s8   step;
    s32  file;
    s32  fileSize;
    s8   cardFiles;
    s8   operation;
    s8   lastOperation;
    s8   prevOperation;
    u8   unk_2B5C[0x24];
    FE_SaveData save;
    u16 *title;
    u8   unk_50C8[0x38];
} FE_Data;
#ifdef VERSION_RELEASE
ASSERT_SIZE(FE_Data, 0x5140);
#else
ASSERT_SIZE(FE_Data, 0x5100);
#endif
extern FE_Data gFEData;

void FE_SetAlphaModifier(f32 tl, f32 tr, f32 br, f32 bl);

#endif
