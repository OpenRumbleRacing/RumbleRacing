/*
 * This file declares the data that the front end files share. It gives the numbers of the
 * screens, the race types and the control pad buttons. It also gives the structures for the
 * menu items, the racers, the images and the car models. The largest structure is the front
 * end manager, which keeps the state of all the menu screens.
 */

#ifndef FE_CORE_H
#define FE_CORE_H
#include "llinput.h"
#include "types.h"
#include "ures.h"
#include "llmemcrd.h"
#include "lltex.h"
#include "urace.h"

#define FE_CAR_OWN       0
#define FE_CAR_TEAMMATE  (-1)
#define FE_CAR_CHOSEN    100
#define FE_SLIDE_END     15000

#define FE_SCREEN_MAIN                  100
#define FE_SCREEN_RACE_SELECT           200
#define FE_SCREEN_RACE_OPTIONS          300
#define FE_SCREEN_GAME_OPTIONS          400
#define FE_SCREEN_AUDIO_OPTIONS         500
#define FE_SCREEN_ABOUT_EA              600
#define FE_SCREEN_PASSWORD              700
#define FE_SCREEN_MEMORY_CARD           800
#define FE_SCREEN_HALL_OF_CHAMPS        900
#define FE_SCREEN_CONTROLLER            1000
#define FE_SCREEN_SET_NAME              1100
#define FE_SCREEN_CAR_SELECT            1200
#define FE_SCREEN_TRACK_SELECT          1300
#define FE_SCREEN_TRACK_SCORES          1400
#define FE_SCREEN_CHAMP_SCORES          1500
#define FE_SCREEN_HALL_SCORES           1600
#define FE_SCREEN_CHAMP_AWARDS          1700
#define FE_SCREEN_FEATURES_UNLOCKED     1800
#define FE_SCREEN_PLAYER_STATS          1900
#define FE_SCREEN_START_RACE            1974
#define FE_SCREEN_TRACK_LOADING         2000

#define FE_RACE_SINGLE                  0
#define FE_RACE_SINGLE_CYBER            1
#define FE_RACE_CHAMP                   2
#define FE_RACE_CHAMP_CYBER             3
#define FE_RACE_STUNT                   5
#define FE_RACE_SHOWDOWN                6
#define FE_RACE_2P_SINGLE               7
#define FE_RACE_2P_COOP                 8
#define FE_RACE_2P_CHAMP                10
#define FE_RACE_2P_CHAMP_COOP           11
#define FE_RACE_2P_STUNT                13
#define FE_RACE_2P_SHOWDOWN             14

typedef struct {
    char *text;
    s16   w;
    s16   h;
} FE_MenuInfo;
ASSERT_SIZE(FE_MenuInfo, 8);

typedef struct {
    char        *text;
    s16          x;
    s16          y;
    char        *help;
    FE_MenuInfo *info;
    u8           unk_10[4];
    s16          next;
    s16          prev;
    u8           type;
    u8           tagWidth;
    s16          fade;
    s8           tagX;
    s8           selected;
    u8           unk_1E[2];
} FE_MenuItem;
ASSERT_SIZE(FE_MenuItem, 0x20);

typedef struct {
    u8  unk_00;
    u8  type;
    u8  unk_02[0xA];
    s32 freeClusters;
    s32 formatted;
} MemCrd_SlotInfo;

typedef struct {
    s32  group;
    s32  track;
} FE_TrackId;

typedef struct {
    char *name;
    char *location;
    s16   group;
    s16   unk_0A;
    s16   unk_0C;
    s16   unk_0E;
} FE_TrackName;
ASSERT_SIZE(FE_TrackName, 0x10);

typedef struct {
    u8   twoPlayers;
    char name1[9];
    u8   car1;
    u8   skin1;
    char name2[9];
    u8   car2;
    u8   skin2;
    u32  time;
    u8   award;
    s8   racer;
} FE_ChampAward;
ASSERT_SIZE(FE_ChampAward, 0x20);

typedef struct {
    u8        used[2];
    u8        loaded;
    u8        wanted;
    u8        state;
    u8        car;
    u8        skin;
    u32       time;
    Resource *res;
    struct Vehicle *vehicle;
} FE_ModelSlot;
ASSERT_SIZE(FE_ModelSlot, 0x14);

typedef struct {
    u8 skin;
    u8 car;
    u8 image;
} FE_CarSlot;

typedef struct {
    s16 unk_00;
    s16 file;
    s16 id;
} FE_CarPicture;

typedef struct {
    s32   id;
    char *text;
} FE_TexR;

typedef struct {
    u8 id;
    u8 sub;
    u8 image;
} FE_ScrollItem;

typedef struct {
    s16         screen;
    s16         prevScreen;
    s16         next;
    u8          entering;
    u8          leaving;
    u8          sel;
    u8          prevSel;
    s16         slideX;
    s8          changed;
    s32         background;
    s32         mainBackground;
    s32         demoTimer;
    s32         idleTime;
#ifdef VERSION_RELEASE
    s16         musicFadeTime;
    s8          musicFade;
#endif
    char        text[0xA0];
    s16         question;
    s32         screenVar;
    s32         numSteps;
    s16         infoTime;
    u8          unk_0CE;
    u8          questionOpen;
    s32         unk_0D0;
    struct Camera *camera[2];
    u32         angle;
    s32         inputs[2];
    s32         inputTime[2];
    u8          inputHeld[2];
    u8          buttonDown[2];
    s8          lastPlayer;
    s8          padMissing;
    u8          numBackgrounds;
    u8          numLocales;
    u8          numTracks;
    u8          numCups;
    u8          numCars;
    u8          numGenerals;
    Resource   *backgrounds[25];
    void       *motionMasks[25];
    Resource   *locales[8];
    Resource   *tracks[16];
    Resource   *cups[13];
    Resource   *cars[108];
    Resource   *generals[13];
    void       *memCardIcons;
    u16         texRSize;
    char       *texRData;
    s32         texRCount;
    FE_TexR    *texR;
    void       *txfData[1];
    TX_TextureGroup *txfGroups[1];
    struct Object *model;
    u8          pickingRivals;
    u8          savedNumPlayers;
    CarSelection  savedRacers[8];
    FE_CarPicture carPictures[36][3];
    u8          unk_726[2];
    FE_ModelSlot slots[3];
    u8          unk_764[2];
    u8          loadWaiting;
    u8          unk_767;
    u8          waitingPlayer;
    u8          waitingCar;
    u8          waitingSkin;
    u8          unk_76B[0x11];
    s32         vehicles[2];
    void       *trackMesh;
    u8          car[2];
    u8          carSkin[2];
    s8          slideDir[2];
    u8          unk_78E[2];
    s32         slide[2];
    u8          lockShown[2];
    s8          lockDir[2];
    s32         lockTime[2];
    FE_CarSlot  carSlots[2][4];
    s8          carSpeed[2];
    s16         carX[2];
    u8          carOn[2];
    s8          carMode[2];
    u8          unk_7C6[2];
    FE_TrackName trackNames[8][2];
#ifdef VERSION_RELEASE
    u8          unk_8C8[0x14];
#else
    u8          unk_8C8[0x18];
#endif
    struct Object *splineMap;
    s8          unk_8E4;
    u8          unk_8E5[3];
    s32         mapDistance;
    s32         unk_8EC;
    s32         spin;
    FE_ScrollItem scroll[8];
    s8          scrollSpeed;
    u8          unk_90D;
    s16         scrollX;
    u8          scrollOn;
    u8          unk_911[3];
    s32         loopSound;
    u8          numNames;
    s8          namePrompt[2];
    u8          player[2];
    char        names[2][10];
    s16         column[2];
    s16         row[2];
    u8          unk_93A[0x2E];
    s16         asking;
    s16         fade[2];
    u8          unk_96E[2];
    s32         unk_970;
    s32         unk_974;
    s8          saveNow;
    u8          unk_979[3];
    u8         *iconData[3];
    s32         iconSize[3];
    MemCrd_SlotInfo *slotInfo;
    u8         *iconSys;
    char        fileName[0x40];
    s32         clusters;
    s32         clustersNeeded;
    u8          unk_9E4[0xA];
    s8          unk_9EE;
    char        currentPassword[0xD];
    char       *message;
    u8          unk_A00[4];
    void       *rleData;
    s8          padType[2];
    s8          newPadType[2];
    s8          rank[2];
    s8          lapRecord;
    s8          teams[4][3];
    u8          pickTeammate;
    u8          pickRivals;
    u8          numRivals;
    u8          unk_A1E[0x18];
    u8          numAwards;
    u8          unk_A37;
    FE_ChampAward awards[3];
    u8          unk_A98[0x10];
    u8          locksChecked;
    u8          unk_AA9[3];
    s32         newCup;
    FE_TrackId  newTrack;
    s32         unk_AB8;
    s32         newSkin;
    s32         numNewCars;
    s32         newCars[10];
    char       *unlockText;
    s16         unlockType;
    FE_TrackId  unlocked;
    s8          movie;
    FE_MenuItem mainMenu[7];
    FE_MenuItem raceMenu1[5];
    FE_MenuItem raceMenu2[5];
    FE_MenuItem raceOptions1[3];
    FE_MenuItem raceOptions2[4];
    FE_MenuItem gameMenu[6];
    FE_MenuItem audioMenu[6];
    FE_MenuItem memCardMenu[3];
    FE_MenuItem aboutMenu[3];
} FE_Manager;
ASSERT_SIZE(FE_Manager, 0x1040);

extern FE_Manager *pFEndData;

#endif
