/*
 * This file declares the actors and the kernel that controls them. An actor is an object in
 * the race, for example a car, a power-up or a trigger. The file gives the fields that all
 * actors have, the actor types, the flags and the commands that the kernel sends to an
 * actor. It also declares the functions that make actors, remove actors and send messages
 * between them.
 */

#ifndef UKERNEL_H
#define UKERNEL_H
#include "types.h"

#include "ures.h"
#include "vu0.h"
#include "ulightenv.h"

typedef struct {
    u8 type;
    u8 arg;
} ActorMail;

#define ACTOR_MAIL_COUNT 4

enum {
    MSG_NETWORK_GO          = 0x13,
    MSG_NODE_OPEN           = 0x14,
    MSG_NODE_CLOSE          = 0x15,
    MSG_SET_TRAVEL_SOUND    = 0x39,
    MSG_SET_DAMAGE          = 0x3A,
    MSG_SET_LIFE            = 0x3C,
    MSG_KILL                = 0x3D,
    MSG_SET_UNBREAKABLE     = 0x3F,
    MSG_SUPACT_ENABLE       = 0x46,
    MSG_SUPACT_SPAWN        = 0x47,
    MSG_FOUNTAIN_UNPAUSE    = 0x66,
    MSG_TRIGGER_VALUE       = 0x78,
    MSG_TRIGGER_WHO         = 0x79,
    MSG_TRIGGER_ENABLE      = 0x7A,
    MSG_CTRLFCT_RUNS        = 0x7E,
    MSG_GROUND_WAKE_UP      = 0x7F
};

struct Actor;
typedef s32 (*ActorCmdFunc)(s32 cmd, struct Actor *actor, void *arg1, void *arg2);

enum {
    ACTOR_CMD_GETSIZE  = 1,
    ACTOR_CMD_INIT     = 2,
    ACTOR_CMD_RENDER   = 3,
    ACTOR_CMD_EXPLODE  = 4,
    ACTOR_CMD_DESTROY  = 5,
    ACTOR_CMD_SIMULATE = 6,
    ACTOR_CMD_COLLIDES = 7,
    ACTOR_CMD_COLLISION = 8,
    ACTOR_CMD_READDATA = 9,
    ACTOR_CMD_SETLIFE  = 10,
    ACTOR_CMD_GETYAW   = 11
};

#define ACTOR_FLAG_NOT_LISTED     0x00000002
#define ACTOR_FLAG_INDESTRUCTIBLE 0x00000004
#define ACTOR_FLAG_COLLIDES       0x00000008
#define ACTOR_FLAG_OBSTACLE       0x00000010
#define ACTOR_FLAG_ALWAYS_DRAWN   0x00000020
#define ACTOR_FLAG_SHADOW         0x00000080
#define ACTOR_FLAG_ONE_PLAYER     0x00000100
#define ACTOR_FLAG_HITS_PLAYERS   0x00000400
#define ACTOR_FLAG_NOT_TOLD       0x00800000
#define ACTOR_FLAG_SOUND          0x01000000
#define ACTOR_FLAG_ASK_COLLIDE    0x02000000
#define ACTOR_FLAG_EXPLODED       0x04000000
#define ACTOR_FLAG_DAMAGED        0x08000000
#define ACTOR_FLAGS_UNBREAKABLE   (ACTOR_FLAG_EXPLODED | ACTOR_FLAG_INDESTRUCTIBLE)
#define ACTOR_FLAG_KILLED       0x10000000
#define ACTOR_FLAG_SILENTDEATH  0x20000000
#define ACTOR_FLAG_SUPERACTOR   0x40000000

#define ACTOR_FIELDS \
    Vec4 direction;           \
    Vec4 axes[3];             \
    Vec4 position;            \
    Vec4 center;              \
    Vec4 groundNormal;        \
    f32  ground;              \
    f32  radius;              \
    u8   unk_78[8]; \
    struct Object3D *model;   \
    LightingEnv *lighting;    \
    s32  objectFlags;         \
    void *shadowBuffer;       \
    u8   unk_90[0x10]; \
    struct Actor *next;       \
    struct Actor *nextCollider;       \
    struct ActorBody *vehicle;    \
    ActorCmdFunc cmd;         \
    s32  id;                  \
    struct TrkPoly *terrain;            \
    ActorMail mail[ACTOR_MAIL_COUNT];     \
    u16  number;              \
    s16  damage;              \
    s16  life;                \
    u8   type;                \
    u8   group;               \
    u8   team;                \
    u8   unk_C9[3]; \
    s16  travelSound;         \
    s16  soundID;             \
    s32  unk_D0;              \
    u32  flags;               \
    f32  speed;               \
    s8  *hitScript;           \
    void *rpn;                \
    s8  *mailScript;          \
    s32  unk_E8;

typedef struct Actor {
    ACTOR_FIELDS
    void *unk_EC;
    u32  unk_F0;
    u8   unk_F4[8];
    s32  unk_FC;
} Actor;

#define ACTOR_OBJECT(actor) ((void *)(actor)->axes)

struct ActorAssembly;
typedef struct ActorBody {
    s32  unk_00;
    void (*destroy)(struct ActorBody *body);
    s32  (*simulate)(struct ActorBody *body, f32 dt);
    void *body;
    void *collision;
    struct ActorAssembly *assembly;
    u8   unk_18[4];
    s32  flags;
    u8   unk_20[0x10];
    s32  renderArg;
    f32  lifetime;
    s32  tumblerFlags;
} ActorBody;

typedef struct ActorAssembly {
    void *object;
    void *update;
    void (*render)(struct ActorAssembly *assembly, s32 arg);
} ActorAssembly;

enum {
    ACTOR_BASIC         = 0,
    ACTOR_PLAYER_CAR    = 1,
    ACTOR_SIMPLE_GROUND = 2,
    ACTOR_NETWORK       = 3,
    ACTOR_PICKUP        = 5,
    ACTOR_TRIGGER       = 6,
    ACTOR_AI_CAR        = 7,
    ACTOR_POWERUP       = 8,
    ACTOR_TWISTER       = 9,
    ACTOR_CAMERA        = 10,
    ACTOR_STOPWATCH     = 11
};

typedef struct {
    s32 number;
    s16 life;
    u8  unk_06;
    s32 unk_08;
} ActorLifeMsg;

typedef struct {
    s32 key1;
    s32 value;
} ActorResRef;

typedef struct {
    u32         count;
    ActorResRef refs[1];
} ActorResList;

typedef struct {
    s32 id;
    u8  type;
    u8  unk_05[3];
    f32 position[3];
    u32 flags;
    s16 life;
    s16 damage;
    u8  team;
    u8  group;
    u8  unk_1E[2];
    u8  unk_20;
    u8  unk_21;
    s16 travelSound;
} ActorDef;

typedef struct {
    ActorCmdFunc  cmd;
    ActorResList *resList;
    ActorDef     *def;
    Resource     *res;
} ActorInit;

void   Kernel_InitModule(void);
Actor *Kernel_ReturnActorList(void);
void   Kernel_CloseModule(void);
void   Kernel_AllActorsCallCmd(s32 cmd, void *arg1, void *arg2);
void   Kernel_ExplodeDeadActors(void);
void   Kernel_DeleteMail(Actor *actor, s32 slot);
void   Kernel_AllObjectProcessGenericMail(void);
Actor *Kernel_NewActorPtr(ActorInit *init);
s32    Kernel_NewActor(ActorInit *init);
#ifdef VERSION_RELEASE
Actor *Kernel_NewActorFromSupAct(ActorInit *init);
#else
s32 Kernel_NewActorFromSupAct(ActorInit *init);
#endif
void   Kernel_PurgeList(void);
void   Kernel_DownloadInstance(Resource *res);
void   Kernel_DownloadRPNstrings(Resource *res);
void   Kernel_Killinstance(Actor *actor);
s32    Kernel_SendMessageToActor(Actor *actor, s32 type, s32 arg, s32 retry);
void   Kernel_SendMsgToActor(s32 number, s32 type, s32 arg);
void   Kernel_SendMsgToGroup(s32 group, s32 type, s32 arg);
void   Kernel_SendMsgToTeam(s32 team, s32 type, s32 arg);
s32    Kernel_ReadDataFromActor(s32 number, void *out);

ActorCmdFunc ActBase_WhichCmd(s32 type);
void SupAct_DelActorFromSupActor(Actor *actor);
void CtrlFct_SendMail(s32 number, s32 type, s32 arg);
void ParticleFountain_SendMail(s32 number, s32 type, s32 arg);
void ActFixe_SimpleGroundSendMail(s32 number, s32 type, s32 arg);
void CameraZone_DownloadInstance(Resource *res);
void ParticleInfo_DownloadInstance(Resource *res);
void ParticleFountain_DownloadInstance(Resource *res);
void StartLine_DownloadInstance(Resource *res);
void ActStat_DownloadInstance(Resource *res);
s32  Variables_Parse(s8 *script, s32 a1, s32 a2, Actor *actor);
void UAudio_DelTravelSound(s32 handle);
s32 Kernel_GetActorNumber(void);

#endif
