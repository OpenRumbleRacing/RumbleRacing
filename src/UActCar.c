/*
 * This file controls the cars of the players and of the computer. It reads the input of each
 * player and moves the cars. For the computer's cars, it finds a goal, steers along a network
 * of nodes, does stunts and uses power-ups. It also counts the laps, sorts the cars by their
 * place in the race and stops the race. At the start of a race, it puts the cars behind the
 * start line.
 */

#include "types.h"
#include "vu0extra.h"
#include "ures.h"
#include "ucirc.h"
#include "umisc.h"
#include "uviewprt.h"
#include "uphyobj.h"
#include "uvehicle.h"
#include "llinput.h"
#include "umath.h"
#include "uactbase.h"
#include "uactcar.h"
#include "urace.h"
#include "fe_utils.h"
#include "ucamera.h"
#include "utrkinfo.h"
#include "uphysics.h"
#include "uobject3d.h"
#include "uparticl.h"
#ifdef VERSION_RELEASE
#include "uhudmain.h"
#include "vu0cross.h"
#endif

#define INFINITY_F   (1.0e39f)
#define VEHICLE_HORN 0x20000000

#ifdef VERSION_RELEASE
#define TIME_UP_DELAY           1
#define RACE_END_DELAY          120
#define LAP_BONUS_SECONDS       30
#define START_TIME              (150 * 1200)
#define RESET_NODE_TIME         10800
#define STUNT_DELAY             120
#define AI_TOP_SPEED_0          128.0f
#define AI_TOP_SPEED_1          150.0f
#define AI_VICTORY_TIME         12000
#define AI_GIVES_WAY(ai, other) ((ai)->rank > (other)->rank)
#define HANG_TIME_STUNT         1.04f
#define HANG_TIME_ROLL          1.5f
#define HANG_TIME_FLIP          1.96f
#else
#define TIME_UP_DELAY           1200
#define RACE_END_DELAY          1200
#define START_TIME              ((u16)gFEData.timeLimit * 1200)
#define RESET_NODE_TIME         9600
#define STUNT_DELAY             600
#define AI_TOP_SPEED_0          132.0f
#define AI_TOP_SPEED_1          152.0f
#define AI_VICTORY_TIME         24000
#define AI_GIVES_WAY(ai, other) ((ai)->skill < (other)->skill)
#define HANG_TIME_STUNT         1.14f
#define HANG_TIME_ROLL          1.6f
#define HANG_TIME_FLIP          2.06f
#endif

#define STICK_AXIS(value) \
    if (value >= 0x6C && value < 0x95) { \
        value = 0x80; \
    } else if (value < 3) { \
        value = 0; \
    } else if (value > 0xFC) { \
        value = 0xFF; \
    }

extern u8 gSplitScreen;
extern s32 gNumCarsInRace;
extern Variables *gGlobalsBuffer;
extern s32 gPowerUpList[0x24];
extern Vec4 gStartLineDirection;
extern RaceStats gRaceStats[2];
extern s32 gSimuTick;
extern s8 gGamePauser;
extern u8 gGameStatus;
extern s32 gTimeBeforeEnd;
extern u8 gSpyCameraOn;
extern u8 gDrawingBackView[2];
extern u8 gDrawingMirror[2];
extern CarActor *gCarList[8];
extern CameraTarget gCameraTarget[];
extern DriverID pDriverID[36];
extern const f32 gNodeSpeedTweaks[13];
#ifdef VERSION_RELEASE
extern const f32 gTrackSpeedTweaks[][2];
#endif
extern s32 gInterestingEventCounter[2];
extern UserKeys gUserKeysArray[2];
extern AINetwork *gNetworkList[32];
extern s32 gNumNetworks;

extern s32 gStartingLine;
extern Vec4 gStartingLinePos;
extern s32 gNumPlayers;
extern CarActor *gLocalPlayers[2];
extern AINetwork *gAICarNetwork;
extern CarActor *gAICarList;

#ifdef VERSION_RELEASE
void PowerUp_AssignPowerUp(CarActor *car, s32 kind, s32 amount, s32 varied);
void UAudio_SetStuntLevel(s32 player, s32 score);
#else
void PowerUp_AssignPowerUp(CarActor *car, s32 kind, s32 amount);
#endif
void HU_vPickUpPowerUp(s32 player, s32 kind, f32 amount);
s32 ActBase_BasicExeCmd(s32 cmd, void *actor, void *arg1, void *arg2);
void CameraAI_SetVehicleTarget(s32 player, CarActor *car);
struct Vehicle *CarInit_CreateVehiclePhysics(CarActor *car, void *model, Vec4 *direction, void *memory);
f32 ActCar_GetRelativeYaw(f32 yaw, f32 from);

f32 Network_GetConnectionInfo(AINetwork *network, s32 from, s32 to);
s32 Network_FindValidConnectingPoint(AINetwork *network, s32 node);
void *Mem_move(void *dst, void *src, s32 size);
void PowerUp_MaintainPowerUps(CarActor *car, s32 dt, s32 use);
Actor *HashCol_ReturnListOfCollider(s32 index, s32 offset);
STATIC void ActCar_MoveAll(s32 dt);
STATIC void ActCar_FindGoal(CarActor *car, s32 dt);
s32 ActCar_AICarExeCmd(s32 cmd, CarActor *car, void *arg1, void *arg2);
s32 ActCar_PlayerCarExeCmd(s32 cmd, CarActor *car, void *arg1, void *arg2);

#ifdef __MWERKS__
static inline void Vec_Add3(void *d, const void *b, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vadd.xyz vf11, vf9, vf10
        sqc2 vf11, 0(d)
        .set reorder
    }
}
#else
static inline void Vec_Add3(void *d, const void *b, const void *a)
{
    f32 *p = d;
    s32 i;

    for (i = 0; i < 3; i++) {
        p[i] = ((const f32 *)a)[i] + ((const f32 *)b)[i];
    }
}
#endif

#define ABS_INT(x) ((s32)((u32)((x) >> 31) ^ ((u32)((x) >> 31) + (u32)(x))))

static inline s32 Sign(s32 x)
{
    if (x < 0) {
        return -1;
    }
    if (x > 0) {
        return 1;
    }
    return 0;
}

static inline f32 StickToFloat(s32 value)
{
    s32 sign = value >> 31;

    if ((sign ^ (sign + value)) < 0x30) {
        return 0.0f;
    }
    return (f32)(value - Sign(value) * 0x30) / 79.0f;
}

static inline f32 Clamp01(f32 x)
{
    if (x < 0.0f) {
        x = 0.0f;
    } else {
        x = x > 1.0f ? 1.0f : x;
    }
    return x;
}

static inline s32 CarActor_IsAI(CarActor *car)
{
    return car && car->type == ACTOR_AI_CAR;
}

static inline f32 Actor_GetWidth(Actor *actor)
{
    if (actor->model) {
        return actor->model->boxMax.v[0] <= actor->model->boxMax.v[2] ? actor->model->boxMax.v[2]
                                                                      : actor->model->boxMax.v[0];
    }
    return actor->radius;
}

static inline void ActCar_Honk(CarActor *car, CarAI *ai)
{
    if (ai->honkDelay < 0 && !car->finishTime) {
        ai->honkTime = (Misc_Rand2() & 0x3FF) + 600;
        ai->honkDelay = (u32)Misc_Rand2() % 72000 + 18000;
    }
}

static inline s32 Vehicle_HitsFence(Vehicle *vehicle)
{
    return vehicle->collision->fenceHit ? 1 : 0;
}

static inline s32 ActCar_IsBackingIntoFence(CarActor *car, CarAI *ai)
{
    return ai->reverseTime < 600 && car->car->collision->fenceHit ? 1 : 0;
}

s32 Stream_GetRandomStreamIndex(s32 group, s32 interval);
s32 Stream_GetFirstStreamIndexForCategory(s32 category);
void Stream_RequestPlayBack(s32 stream, CarActor *car, s32 arg);
STATIC void ActCar_RaceCompleted(CarActor *car);
STATIC void ActCar_PlayerProcessInput(CarActor *car, VehicleControl *control, s32 dt);
STATIC void ActCar_InitPlayerCar(CarActor *car, ActorInit *init);
STATIC s32 ActCar_InitAICar(CarActor *car, void *init);
STATIC s32 ActCar_FindNextTarget(CarActor *car, s32 from);
STATIC void ActCar_LapCompleted(CarActor *car);
void PowerUp_ResetPowerUps(CarActor *car);

void ActCar_GetPlayerInput(void)
{
    s32 i;
    CarDriver *driver;
    u8 *stick;
    u32 value;

    Input_Update();
    for (i = 0; i < gNumPlayers; i++) {
        driver = gLocalPlayers[i]->driver;
        driver->lastButtons = driver->buttons;
        driver->buttons = Input_ReadControlPad(i);
        stick = Input_GetStickInfo(i);
        if (stick) {
            value = stick[2];
            STICK_AXIS(value)
            driver->leftX = value;
            value = stick[3];
            STICK_AXIS(value)
#ifdef VERSION_RELEASE
            if (!gLocalPlayers[i]->car || gLocalPlayers[i]->car->suspension.wheelsOnGround) {
#else
            if ((!gLocalPlayers[i]->car || gLocalPlayers[i]->car->suspension.wheelsOnGround) && !(gSpyCameraOn & 2)) {
#endif
                value = 0x80;
            }
            driver->leftY = value >> 1;
            driver->rightX = 0x80;
            value = stick[1];
            STICK_AXIS(value)
            driver->rightY = value >> 1;
            driver->moved = 0;
            if (driver->leftX != 0x80 || driver->leftY << 1 != 0x80) {
                driver->moved |= 1;
            }
            if (driver->rightX != 0x80 || driver->rightY << 1 != 0x80) {
                driver->moved |= 2;
            }
        } else {
            driver->leftX = 0x80;
            driver->leftY = 0x40;
            driver->rightX = 0x80;
            driver->rightY = 0x40;
            driver->moved = 0;
        }
    }
}

STATIC void ActCar_PlayerProcessInput(CarActor *car, VehicleControl *control, s32 dt)
{
    CarDriver *driver;
    s32 buttons;
    s32 lastButtons;
    u8 horn;
    s32 value;
    s32 stream;
    f32 x;
    f32 y;
    f32 amount;

    control->flags = 0;
    driver = car->driver;
    buttons = driver->buttons;
    lastButtons = driver->lastButtons;
    if (car->car) {
        car->car->stuntRoll = 0;
        car->car->stuntPitch = 0;
        car->car->unk_A16 = 0;
        car->car->stuntInput = 0;
    }
    horn = 0;
    if (!car->finishTime && driver->moved & 1) {
        if (buttons & gUserKeysArray[driver->number].stunt) {
            x = StickToFloat(driver->leftX - 0x80);
            y = StickToFloat(driver->leftY * 2 - 0x80);
            if (y > 0.25f) {
                car->car->stuntPitch = -1;
            } else if (y < -0.25f) {
                car->car->stuntPitch = 1;
            }
            if (buttons & PAD_SQUARE) {
                if (x > 0.25f) {
                    car->car->unk_A16 = 1;
                } else if (x < -0.25f) {
                    car->car->unk_A16 = -1;
                }
            } else {
                if (x > 0.25f) {
                    car->car->stuntRoll = 1;
                } else if (x < -0.25f) {
                    car->car->stuntRoll = -1;
                }
            }
            car->car->stuntInput = 1;
        } else {
            u8 stick = driver->leftX;

            if (stick > 0x94) {
                amount = (1.0f / 107.0f) * (f32)(stick - 0x94);
                control->flags |= CONTROL_STEER;
                control->steering = amount * amount;
            } else if (stick < 0x6C) {
                amount = 1.0f - (1.0f / 108.0f) * (f32)stick;
                control->flags |= CONTROL_STEER;
                control->steering = -(amount * amount);
            }
        }
    }
    if (!car->finishTime && driver->moved & 2) {
        value = driver->rightY * 2;
        if (value > 0xA0) {
            amount = (1.0f / 95.0f) * (f32)(value - 0xA0);
            control->flags |= CONTROL_BRAKE;
            control->brake = amount * amount;
        } else if (value < 0x60) {
            amount = 1.0f - (1.0f / 96.0f) * (f32)value;
            control->flags |= CONTROL_THROTTLE;
            control->throttle = amount * amount;
        }
    }
    if (buttons && !car->finishTime) {
        if (buttons & gUserKeysArray[driver->number].stunt) {
            if (buttons & PAD_UP) {
                car->car->stuntPitch = 1;
            } else if (buttons & PAD_DOWN) {
                car->car->stuntPitch = -1;
            }
            if (buttons & PAD_SQUARE) {
                if (buttons & PAD_LEFT) {
                    car->car->unk_A16 = -1;
                } else if (buttons & PAD_RIGHT) {
                    car->car->unk_A16 = 1;
                }
            } else {
                if (buttons & PAD_LEFT) {
                    car->car->stuntRoll = -1;
                } else if (buttons & PAD_RIGHT) {
                    car->car->stuntRoll = 1;
                }
            }
            car->car->stuntInput = 1;
        } else if (buttons & gUserKeysArray[driver->number].right) {
            control->flags |= CONTROL_STEER;
            control->steering = 1.0f;
        } else if (buttons & gUserKeysArray[driver->number].left) {
            control->flags |= CONTROL_STEER;
            control->steering = -1.0f;
        }
        if (buttons & gUserKeysArray[driver->number].reverse) {
            control->flags |= CONTROL_BRAKE;
            control->brake = 1.0f;
        } else if (buttons & gUserKeysArray[driver->number].brake) {
            control->flags |= CONTROL_HANDBRAKE;
            control->brake = 1.0f;
        }
        if (buttons & gUserKeysArray[driver->number].accelerate) {
            control->flags |= CONTROL_THROTTLE;
            control->throttle = 1.0f;
        }
        if (gSimuTick > 3600 && buttons & gUserKeysArray[driver->number].reset &&
            !(lastButtons & gUserKeysArray[driver->number].reset)) {
            gRaceStats[driver->number].resets++;
            PowerUp_ResetPowerUps(car);
            control->flags |= CONTROL_RESET;
            if (gGamePauser < 0) {
                stream = Stream_GetRandomStreamIndex(54, 0);
                if (stream >= 0) {
                    Stream_RequestPlayBack(stream, car, 1);
                }
            }
        }
        if (gGlobalsBuffer->replay == 0 && buttons & gUserKeysArray[driver->number].horn &&
            !(buttons & gUserKeysArray[driver->number].stunt)) {
            horn = 1;
        }
    }
    if (car->car && car->car->stuntInput) {
        if (car->car->suspension.wheelsOnGround) {
            car->car->stuntHoldTime += dt;
        } else if (!car->car->stuntRoll && !car->car->stuntPitch) {
            car->car->stuntHoldTime += dt;
        }
    } else if (car->car->stuntHoldTime) {
        car->car->stuntHoldTime = 0;
    }
    if (horn) {
        if (!(car->car->powerups & VEHICLE_HORN)) {
            car->car->powerups |= VEHICLE_HORN;
        }
    } else if (car->car->powerups & VEHICLE_HORN) {
        car->car->powerups &= ~VEHICLE_HORN;
    }
}

STATIC f32 getRelativeInfo(Vec4 *to, Vec4 *from, f32 *distance, f32 yaw)
{
    Vec4 way;
    f32 angle;

    Vec_Sub3(&way, from, to);
    if (distance) {
        *distance = sqrtf(way.x * way.x + way.y * way.y + way.z * way.z);
        if (*distance > 0.000001f) {
            Vec_Scale3(&way, &way, 1.0f / *distance);
        }
    } else {
        Vec_Normalize3(&way, &way);
    }
    angle = -Vec_GetYaw(&way);
    if (yaw) {
        angle = ActCar_GetRelativeYaw(angle, yaw);
    }
    return angle;
}

STATIC void ActCar_DoDrafting(CarActor *car, CarActor *lead, f32 distance, s32 dt)
{
    f32 gain;
    f32 draft = car->car->draft;

    if (lead && (car->type != ACTOR_AI_CAR || lead->type != ACTOR_AI_CAR || car->ai->rank > lead->ai->rank) &&
        distance <= 9.375f && distance > 0.0625f && car->speed >= 0.75f * car->topSpeed &&
        /*
         * BUG (release and prototype): This subtraction does not correct the change from PI to -PI. If the two cars
         * drive on opposite sides of that direction, the difference is almost 2 * PI. The car then gets no draft,
         * although it is behind the other car. This also applies to the player car.
         */
        AbsFloat(car->heading - lead->heading) <= PI / 8.0f &&
        AbsFloat(getRelativeInfo(&lead->position, &car->position, NULL, car->heading)) <= PI / 8.0f &&
        (car->type != ACTOR_AI_CAR || lead->type != ACTOR_AI_CAR || car->topSpeed >= lead->topSpeed)) {
        gain = 0.5f;
        gain = gain * (0.625f + (9.375f - distance)) / 9.375f;
        draft += dt * gain / 1200.0f;
        if (draft > 1.0f) {
            draft = 1.0f;
        }
    } else if (draft > 0.0f) {
        draft -= 0.7f * (f32)dt / 1200.0f;
        if (draft < 0.0f) {
            draft = 0.0f;
        }
    }
    if (draft != car->car->draft) {
        car->car->draft = draft;
        if (car->type == ACTOR_AI_CAR && draft > 0.0f) {
            car->ai->flags |= AI_DRAFTING;
        }
    }
}

STATIC void ActCar_CheckPlayerMail(CarActor *car)
{
    s32 i = 0;

    while (i < ACTOR_MAIL_COUNT) {
        s32 type = car->mail[i].type;
        s32 arg;

        if (type == 0) {
            return;
        }
        arg = car->mail[i].arg;
        switch (type) {
        case MSG_NODE_OPEN:
        case MSG_NODE_CLOSE:
            if (type == MSG_NODE_CLOSE) {
                gAICarNetwork->nodes[arg].flags |= AI_NODE_CLOSED;
            } else {
                gAICarNetwork->nodes[arg].flags &= ~AI_NODE_CLOSED;
            }
            break;
        default:
            i++;
            continue;
        }
        UActBase_DeleteMail((Actor *)car, i);
    }
}

STATIC void ActCar_PlayerSimulateMisc(CarActor *car, s32 dt)
{
    CarDriver *driver;
    CarActor *lead;
    f32 distance;

    if (car->mail[0].type) {
        ActCar_CheckPlayerMail(car);
    }
    driver = car->driver;
    if (driver->stuntTime >= 0) {
        driver->stuntTime -= dt;
    }
#ifdef VERSION_RELEASE
    if (driver->bonusTime >= 0) {
        driver->bonusTime -= dt;
    }
#endif
    driver->unk_28 = 0;
    if (car->place > 0) {
        lead = gCarList[car->place - 1];
        if (lead) {
            distance = sqrtf((car->position.x - lead->position.x) * (car->position.x - lead->position.x) +
                             (car->position.z - lead->position.z) * (car->position.z - lead->position.z));
        }
    } else {
        lead = NULL;
    }
    ActCar_DoDrafting(car, lead, distance, dt);
    ActCar_PlayerProcessInput(car, &car->car->control, dt);
    if (car->finishTime) {
        car->car->control.flags |= CONTROL_HANDBRAKE;
        car->car->control.brake = 1.0f;
        car->car->control.flags |= CONTROL_THROTTLE;
        car->car->control.throttle = 0.0f;
        car->car->control.flags |= CONTROL_STEER;
        car->car->control.steering = car->number & 1 ? 1.0f : -1.0f;
    } else if (gSimuTick < 3600) {
        car->car->control.flags |= CONTROL_HANDBRAKE;
        car->car->control.brake = 1.0f;
    } else if (gGlobalsBuffer->raceType == 1 && driver->timeLeft > 0) {
        driver->timeLeft -= dt;
        if (driver->timeLeft <= 0) {
            driver->timeLeft = 0;
            car->finishTime = gSimuTick - 3600 + dt;
            if (gGlobalsBuffer->replay == 0) {
                gRaceStats[driver->number].time = car->finishTime;
            }
            if (gNumPlayers == 1) {
                gTimeBeforeEnd = TIME_UP_DELAY;
            } else if ((car == gLocalPlayers[0] ? gLocalPlayers[1] : gLocalPlayers[0])->driver->timeLeft <= 0) {
                gTimeBeforeEnd = TIME_UP_DELAY;
            }
        }
    }
    if (driver->rumble > 0) {
        driver->rumble -= dt * 2;
        if (gGameStatus == 4) {
            Input_VibrateBuzz(driver->number, driver->rumble);
        }
    } else {
        Input_VibrateBuzz(driver->number, 0);
    }
    if (driver->rumbleTime > 0 && gGameStatus == 4) {
        Input_VibrateWave(driver->number, driver->rumbleTime);
        driver->rumbleTime -= dt;
    } else {
        Input_VibrateWave(driver->number, 0);
    }
}

s32 ActCar_FindNearestPoint(Vec4 *position, s32 skip)
{
    s32 high;
    s32 best;
    s32 step;
    f32 nearest;
    s32 done;
    f32 x;
    f32 dy;
    f32 dz;
    s32 low;
    f32 y;
    s32 index;
    AINode *nodes;
    AINode *node;
    f32 dx;
    s32 middle;
    s32 count;
    f32 z;

    if (gAICarNetwork == NULL) {
        return 0;
    }
    count = gAICarNetwork->count;
    nodes = gAICarNetwork->nodes;
    x = position->x;
    y = position->y;
    z = position->z;
    low = 0;
    high = count - 1;
    while (low < high - 1) {
        middle = (low + high) / 2;
        if (nodes[nodes[middle].byX].x > x) {
            high = middle;
        } else {
            low = middle;
        }
    }
    best = nodes[low].byX;
    if (!skip || !(nodes[best].flags & AI_NODE_SKIP)) {
        dx = nodes[best].x - x;
        dz = nodes[best].z - z;
        dy = 2.0f * (nodes[best].y - y);
        nearest = dx * dx + dy * dy + dz * dz;
    } else {
        nearest = INFINITY_F;
        best = -1;
    }
    step = 1;
    done = 0;
    do {
        low += step;
        if ((u32)low < count) {
            index = nodes[low].byX;
            if (!skip || !(nodes[index].flags & AI_NODE_SKIP)) {
                dx = nodes[index].x - x;
                dy = 2.0f * (nodes[index].y - y);
                dz = nodes[index].z - z;
                dx = dx * dx;
                if (dx < nearest) {
                    dx += dy * dy + dz * dz;
                    if (dx < nearest) {
                        nearest = dx;
                        best = index;
                    }
                } else {
                    goto end;
                }
            }
        } else {
end:
            done |= 1 << ((u32)step >> 31);
            goto flip;
        }
        if (done) {
            step = (step >> 31) * 2 + 1;
        } else {
flip:
            step = -(step + ((step >> 31) * 2 + 1));
        }
    } while (done != 3);
    return best;
}

void ActCar_UpdateCarList(s32 dt)
{
    CarActor *sorted[8];
    s32 i;
    s32 j;
    s32 finish;
    s32 otherFinish;
    s32 place;
    s32 otherPlace;
    s32 score;
    CarActor *car;
    CarActor *other;
    s32 otherScore;
    s32 k;
    s32 stream;

    for (i = 0; i < gNumCarsInRace; i++) {
        car = gCarList[i];
        place = car->place;
        finish = car->finishTime;
        score = 0;
        if (car->type == ACTOR_PLAYER_CAR) {
            score = gRaceStats[car->driver->number].score;
        }
        if (finish) {
            if (gFEData.standings[car->selection].time) {
                finish = gFEData.standings[car->selection].time * 12;
                if (gFEData.standings[car->selection].place) {
                    place = gFEData.standings[car->selection].place - 1;
                }
            }
        }
        for (j = 0; j < i; j++) {
            other = sorted[j];
            otherPlace = other->place;
            otherFinish = other->finishTime;
            otherScore = 0;
            if (other->type == ACTOR_PLAYER_CAR) {
                otherScore = gRaceStats[other->driver->number].score;
            }
            if (gGlobalsBuffer->raceType == 1) {
                if (otherScore < score) {
                    break;
                }
                if (otherScore == score && otherFinish > finish) {
                    break;
                }
                continue;
            } else if (otherFinish) {
                if (otherFinish) {
                    if (gFEData.standings[other->selection].time) {
                        otherFinish = gFEData.standings[other->selection].time * 12;
                        if (gFEData.standings[other->selection].place) {
                            otherPlace = gFEData.standings[other->selection].place - 1;
                        }
                    }
                }
                if (finish == 0 || otherFinish < finish || (otherFinish == finish && otherPlace < place)) {
                    continue;
                }
                break;
            } else {
                if (finish || other->lap < car->lap) {
                    break;
                }
                if (other->lap <= car->lap) {
                    if (other->progress < car->progress ||
                        (car->progress == other->progress && place < otherPlace)) {
                        break;
                    }
                }
            }
        }
        for (k = i; k > j; k--) {
            sorted[k] = sorted[k - 1];
        }
        sorted[j] = car;
    }
    for (i = 0; i < gNumCarsInRace; i++) {
        if (i != sorted[i]->place) {
            sorted[i]->lastPlace = sorted[i]->place;
            sorted[i]->lastPlaceTime = sorted[i]->placeTime;
            sorted[i]->place = i;
            sorted[i]->placeTime = 0;
        } else {
            sorted[i]->placeTime += dt;
        }
        gCarList[i] = sorted[i];
    }
    if (gGamePauser < 0 && gNumCarsInRace > 1 && gSimuTick > 36000 && gGlobalsBuffer->raceType == 0) {
        for (i = 0; i < gNumPlayers; i++) {
            if (gLocalPlayers[i]->finishTime == 0) {
                stream = -1;
                if (gLocalPlayers[i]->place < gLocalPlayers[i]->lastPlace && gLocalPlayers[i]->placeTime > 1200 &&
                    gLocalPlayers[i]->placeTime < 3600 && gLocalPlayers[i]->lastPlaceTime > 3600) {
                    stream = Stream_GetRandomStreamIndex(74, 8);
                } else if (gLocalPlayers[i]->place > gLocalPlayers[i]->lastPlace && gLocalPlayers[i]->placeTime > 1200 &&
                           gLocalPlayers[i]->placeTime < 3600 && gLocalPlayers[i]->lastPlaceTime > 3600) {
                    stream = Stream_GetRandomStreamIndex(73, 30);
                }
                if (stream >= 0) {
                    Stream_RequestPlayBack(stream, gLocalPlayers[i], 0);
                }
            }
        }
        if (gCarList[0]->type == ACTOR_PLAYER_CAR && gCarList[0]->placeTime > 6000) {
            stream = Stream_GetRandomStreamIndex(55, 18);
            if (stream >= 0) {
                Stream_RequestPlayBack(stream, gCarList[0], 1);
            }
        } else if (gCarList[gNumCarsInRace - 1]->type == ACTOR_PLAYER_CAR &&
                   gCarList[gNumCarsInRace - 1]->placeTime > 6000) {
            stream = Stream_GetRandomStreamIndex(56, 45);
            if (stream >= 0) {
                Stream_RequestPlayBack(stream, gCarList[gNumCarsInRace - 1], 1);
            }
        }
    }
}

f32 ActCar_GetRelativeYaw(f32 yaw, f32 from)
{
    f32 turn = yaw - from;

    if (turn < -PI) {
        turn += 2.0f * PI;
    } else if (turn > PI) {
        turn -= 2.0f * PI;
    }
    return turn;
}

STATIC void ActCar_InitBasicCar(CarActor *car, void *init)
{
    Resource *res;
    void *model;
    s32 i;

    ActBase_BasicExeCmd(ACTOR_CMD_INIT, car, init, NULL);
    model = *(void **)Resources_Get(TAG_O3D, car->number);
    car->selection = (s8)car->number - 10000;
    car->place = car->lastPlace = car->selection;
    car->lap = 0;
    car->lastPlaceTime = 0;
    car->placeTime = 0;
    car->progress = 0;
    car->segment = -1;
    car->lastLapStart = 0;
    car->lapStart = 3600;
    car->finishTime = 0;
    car->bestLap = 0;
    car->effectFlags = 0;
    for (i = 0; i < 2; i++) {
        car->powerUps[i] = -1;
        car->powerUpTimes[i] = 0;
        car->powerUpHeld[i] = 0;
    }
    car->numEffects = 0;
    car->speed = 0.0f;
    car->car = CarInit_CreateVehiclePhysics(car, model, &gStartLineDirection, Circular_MemAllocFunc(0xA0, 2, 16));
    car->objectFlags |= 1;
    if (car->type == ACTOR_PLAYER_CAR) {
        CameraAI_SetVehicleTarget(car->driver->number, car);
    } else if (gNumPlayers == 0) {
        if (gCarSetup.cars[car->selection].flags & CAR_RIVAL) {
            CameraAI_SetVehicleTarget(0, car);
        } else if (gSplitScreen && gCarSetup.cars[car->selection].flags & CAR_SECOND_RIVAL) {
            CameraAI_SetVehicleTarget(1, car);
        }
    }
    TrkInfo_InitLightingEnv(car->lighting);
    TrkInfo_ComputeLightingEnvironment(ACTOR_OBJECT(car), car->terrain, NULL);
}

s32 ActCar_GetDeltaPosition(CarActor *car, CarActor *other)
{
    s32 delta;
    s32 half;
    s32 moved;
    s32 points = TrkInfo_FindNbPointsOnCurve();

    delta = 0;

    if (car->lap != other->lap) {
        delta = points * (car->lap - other->lap);
    }
    half = points >> 1;
    delta += car->progress - other->progress;
    moved = CAR_SEGMENT(car) - car->segment;
    if (AbsInt(moved) > half) {
        if (moved > 0) {
            moved -= points;
        } else {
            moved += points;
        }
    }
    delta += moved;
    moved = CAR_SEGMENT(other) - other->segment;
    if (AbsInt(moved) > half) {
        if (moved > 0) {
            moved -= points;
        } else {
            moved += points;
        }
    }
    delta -= moved;
    return delta;
}

STATIC s32 ActCar_FindClosestPlayer(CarActor *car)
{
    s32 i;
    s32 delta;
    s32 best;
    CarActor *closest = NULL;

    best = 0;
    for (i = 0; i < 2; i++) {
        if (gLocalPlayers[i]) {
            delta = ActCar_GetDeltaPosition(car, gLocalPlayers[i]);
            if (!closest || AbsInt(delta) < ABS_INT(best)) {
                closest = gLocalPlayers[i];
                best = delta;
            }
        }
    }
    return best;
}

STATIC void ActCar_TryAIStunts(CarActor *car, s32 dt)
{
    CarAI *ai = car->ai;
    f32 hangTime;
    s32 random;
    s32 chance;
    s32 extra;

    if (car->car->flags & OBJECT_TIPPED && ai->difficulty < 2 && (ai->difficulty < 2 || (!ai->rival && !ai->secondRival)) &&
        ai->stuntDelay < 2400) {
        ai->stuntDelay = 2400;
    }
    if (ai->stuntDelay >= 0) {
        ai->stuntDelay -= dt;
    }
    car->car->stuntRoll = 0;
    car->car->stuntPitch = 0;
    car->car->unk_A16 = 0;
    if (ai->stuntFlags) {
        if (car->car->suspension.wheelsOnGround) {
            ai->rollTime = ai->flipTime = -1;
            ai->stuntFlags = 0;
            ai->stuntDelay = 1200;
            return;
        }
        if (ai->stuntFlags & AI_STUNT_ROLL) {
            if (ai->rollTime <= 0) {
                ai->stuntFlags &= ~AI_STUNT_ROLL;
            } else {
                if (ai->stuntFlags & AI_STUNT_ROLL_NEGATIVE) {
                    car->car->stuntRoll = -1;
                } else {
                    car->car->stuntRoll = 1;
                }
                ai->rollTime -= dt;
            }
        }
        if (ai->stuntFlags & AI_STUNT_FLIP) {
            if (ai->flipTime <= 0) {
                ai->stuntFlags &= ~AI_STUNT_FLIP;
            } else {
                if (ai->stuntFlags & AI_STUNT_FLIP_POSITIVE) {
                    car->car->stuntPitch = 1;
                } else {
                    car->car->stuntPitch = -1;
                }
                ai->flipTime -= dt;
            }
        }
        if (car->car->stuntPitch || car->car->stuntRoll) {
            car->car->stuntInput = 1;
        } else {
            car->car->stuntInput = 0;
        }
        if (!ai->stuntFlags) {
            ai->stuntDelay = STUNT_DELAY;
        }
    } else if (ai->stuntDelay <= 0 && !(AINetwork_Node(ai->network, ai->next)->flags & AI_NODE_NO_STUNTS)) {
        if (car->car->suspension.wheelsOnGround) {
            ai->stuntDelay = 120;
        } else if (car->car->altitude > 0.25f) {
            hangTime = Vehicle_PredictHangTime(car->car);
            if (hangTime > HANG_TIME_STUNT) {
                random = Misc_RandFunc();
                chance = random & 0xFF;
                if ((u32)(ai->skill - 0x20) < (u32)chance) {
                    /*
                     * PROBABLE BUG (release and prototype): A return is probably missing after this line. The random
                     * test of the driver skill sets a delay, but the stunt starts immediately, and its end writes a
                     * new delay. Thus, the skill does not decide if a computer car does a stunt.
                     */
                    ai->stuntDelay = 600;
                }
                if (ai->rival || ai->secondRival) {
                    extra = 0;
                } else {
                    extra = (0xFF - ai->skill) * chance >> 8;
                    if (extra & 1) {
                        extra = -(extra >> 1);
                    } else {
                        extra = extra >> 1;
                    }
                    extra = extra * 300 / 128;
                }
                if (hangTime < HANG_TIME_ROLL) {
oneRoll:
                    ai->stuntFlags = random & 1 ? AI_STUNT_ROLL_NEGATIVE : AI_STUNT_ROLL_POSITIVE;
                    ai->rollTime = 1128;
                    ai->rollTime += extra;
                    ai->flipTime = 0;
                } else if (hangTime < HANG_TIME_FLIP) {
                    if (car->car->altitude < 0.625f) {
                        goto oneRoll;
                    }
                    ai->stuntFlags = random & 1 ? AI_STUNT_FLIP_POSITIVE : AI_STUNT_FLIP_NEGATIVE;
                    ai->flipTime = 1680;
                    ai->flipTime += extra;
                    ai->rollTime = 0;
#ifdef VERSION_RELEASE
                } else if (hangTime < 2.1999998f) {
                    goto oneRoll;
                } else {
                    ai->stuntFlags = random & 1 ? AI_STUNT_FLIP_POSITIVE : AI_STUNT_FLIP_NEGATIVE;
                    ai->stuntFlags |= random & 2 ? AI_STUNT_ROLL_NEGATIVE : AI_STUNT_ROLL_POSITIVE;
                    ai->flipTime = 2520;
                    ai->flipTime += extra;
                    ai->rollTime = 2520;
                    ai->rollTime += extra;
                }
#else
                } else if (hangTime < 2.3f) {
twoRolls:
                    ai->stuntFlags = random & 1 ? AI_STUNT_ROLL_NEGATIVE : AI_STUNT_ROLL_POSITIVE;
                    ai->rollTime = 2232;
                    ai->rollTime += extra;
                    ai->flipTime = 0;
                } else if (hangTime < 3.0f) {
                    ai->stuntFlags = random & 1 ? AI_STUNT_FLIP_POSITIVE : AI_STUNT_FLIP_NEGATIVE;
                    ai->stuntFlags |= random & 2 ? AI_STUNT_ROLL_NEGATIVE : AI_STUNT_ROLL_POSITIVE;
                    ai->flipTime = 2520;
                    ai->flipTime += extra;
                    ai->rollTime = 2520;
                    ai->rollTime += extra;
                } else if (hangTime < 2.95f) {
                    if (car->car->altitude < 0.75f) {
                        goto twoRolls;
                    }
                    ai->stuntFlags = random & 1 ? AI_STUNT_FLIP_POSITIVE : AI_STUNT_FLIP_NEGATIVE;
                    ai->flipTime = 3360;
                    ai->flipTime += extra;
                    ai->rollTime = 0;
                } else {
                    ai->stuntFlags = random & 1 ? AI_STUNT_ROLL_NEGATIVE : AI_STUNT_ROLL_POSITIVE;
                    ai->rollTime = 3300;
                    ai->rollTime += extra;
                    ai->flipTime = 0;
                }
#endif
            }
        }
    }
}

#ifdef VERSION_RELEASE
void ActCar_HandleStuntCompletion(CarActor *car, s32 score)
{
    f32 amount;

    if (score > 0) {
        if (score >= 250) {
            amount = 0.5f * (f32)((score + 1000) / 1000);
        } else {
            /*
             * PROBABLE BUG (release only): The amount of 0 does not stop the turbo fully. PowerUp_AssignPowerUp gives
             * the immediate speed increase before it uses the amount. Thus, a single roll, with a score of 187, still
             * pushes the car forward, but the turbo effect has no duration.
             */
            amount = 0.0f;
        }
        if (gGlobalsBuffer->raceType == 0 && gNumCarsInRace > 1 && car->place == 0) {
            amount *= 0.75f;
        }
        PowerUp_AssignPowerUp(car, 6, FloatToInt(amount * (f32)gPowerUpList[18]), 1);
        if (car->type == ACTOR_PLAYER_CAR) {
            HU_vPickUpPowerUp(car->driver->number, 12, amount);
        }
    }
    if (car->type == ACTOR_PLAYER_CAR) {
        CarDriver *driver = car->driver;

        if (gGlobalsBuffer->replay == 0) {
            driver->stuntTime = 1800;
            driver->stuntScore = score;
            if (score < 0) {
                driver->stuntLevel = -1;
            } else {
                driver->stuntLevel = (driver->stuntScore - 500) / 1000;
            }
            driver->stuntPhrase = Misc_Rand2() & 3;
        }
        UAudio_SetStuntLevel(driver->number, score);
    }
}
#else
void ActCar_HandleStuntCompletion(CarActor *car, s32 score)
{
    f32 amount;

    if (score >= 250) {
        amount = 0.5f * (f32)((score + 1000) / 1000);
    } else {
        amount = 0.0f;
    }
    if (gGlobalsBuffer->raceType == 0 && gNumCarsInRace > 1 && car->place == 0) {
        amount *= 0.75f;
    }
    PowerUp_AssignPowerUp(car, 6, FloatToInt(amount * (f32)gPowerUpList[18]));
    if (car->type == ACTOR_PLAYER_CAR) {
        HU_vPickUpPowerUp(car->driver->number, 12, amount);
    }
    if (car->type == ACTOR_PLAYER_CAR && gGlobalsBuffer->replay == 0) {
        CarDriver *driver = car->driver;

        driver->stuntTime = 3000;
        driver->stuntScore = score + (Misc_Rand2() & 1);
    }
}
#endif

#pragma fast_fptosi on
STATIC void ActCar_MoveAll(s32 dt)
{
    CarActor *car;
    CarAI *ai;
    AINode *node;
    f32 distance;
    f32 yaw;
    f32 turn;
    f32 absTurn;
    f32 speed;
    f32 maxTurn;
    f32 factor;
    f32 ratio;
    f32 top;
    f32 engineTop;
    f32 excess;
    f32 apart;
    f32 slowdown;
    f32 pedal;
    s32 i;
    s32 range;
    s32 delta;
    s32 half;
    s32 width;
    s32 start;
    u8 found;

    for (car = gAICarList; car; car = car->nextAI) {
        ai = car->ai;
        if (ai->honkDelay >= 0) {
            ai->honkDelay -= dt;
        }
        if (ai->honkTime >= 0) {
            ai->honkTime -= dt;
            if (!(car->car->powerups & VEHICLE_HORN)) {
                car->car->powerups |= VEHICLE_HORN;
            }
        } else if (car->car->powerups & VEHICLE_HORN) {
            car->car->powerups &= ~VEHICLE_HORN;
        }
        if (ai->fenceCheckDelay >= 0) {
            ai->fenceCheckDelay -= dt;
        }
        if (ai->hitTime >= 0) {
            ai->hitTime -= dt;
        }
        if (gSimuTick < 3600) {
            ai->steering = 0.0f;
            ai->pedal = 1.0f;
            ai->pedalType = AI_PEDAL_HANDBRAKE;
            continue;
        }
        if (car->finishTime) {
            ai->honkTime = -1;
            maxTurn = car->car->control.maxSteerSlow;
            ai->steering = car->number & 1 ? maxTurn : -maxTurn;
            ai->pedal = 1.0f;
            if (car->place == 0 && gSimuTick < car->finishTime + AI_VICTORY_TIME) {
                ai->pedalType = AI_PEDAL_THROTTLE;
            } else {
                ai->pedalType = AI_PEDAL_HANDBRAKE;
            }
            continue;
        }
        if (car->powerUps[0] == POWERUP_INVINCIBLE || car->powerUps[1] == POWERUP_INVINCIBLE) {
            found = 0;
            for (i = 0; i < car->numEffects; i++) {
                switch (car->effects[i].type) {
                case POWERUP_GRENADE:
                case POWERUP_ICE:
                case POWERUP_SPIN:
                case POWERUP_TWISTER:
                    found = 1;
                    break;
                }
            }
            if (found) {
                if (car->powerUps[0] == POWERUP_INVINCIBLE) {
                    car->ai->powerUpDelay[0] = 0;
                } else {
                    car->ai->powerUpDelay[1] = 0;
                }
            }
        }
        yaw = getRelativeInfo((Vec4 *)ai->goal, &car->position, &distance, 0.0f);
        if (distance < 0.125f) {
            yaw = 0.0f;
        }
        ai->goalYaw = yaw;
        turn = ActCar_GetRelativeYaw(yaw, car->heading);
        if (car->speed > 0.7f * car->topSpeed) {
            ratio = car->speed / car->topSpeed;
            if (ratio > 1.0f) {
                ratio = 1.0f;
            }
            ratio = 1.0f - 0.3f * ratio;
            turn *= ratio;
        }
        ratio = 0.5f * (car->car->suspension.slipAcross[0] + car->car->suspension.slipAcross[1]);
        if (ratio > 0.02f) {
            turn *= 1.0f + ratio;
        }
        maxTurn = car->car->control.maxSteerSlow;
        if (turn > maxTurn) {
            turn = maxTurn;
        }
        if (turn < -maxTurn) {
            turn = -maxTurn;
        }
        absTurn = AbsFloat(turn);
        node = &ai->network->nodes[ai->next];
        speed = ai->topSpeed;
        if (node->slowdown) {
            slowdown = 1.0f - 0.01f * node->slowdown;
            if (car->effectFlags & (1 << POWERUP_SPIN)) {
                slowdown -= 0.25f;
            }
            if (car->effectFlags & (1 << POWERUP_TIRES)) {
                slowdown += 0.1f;
            }
            slowdown += gNodeSpeedTweaks[pDriverID[gCarSetup.cars[car->selection].carType].physics];
            if (slowdown < 1.0f) {
                slowdown = 175.0f * slowdown;
                slowdown = MPH(slowdown);
                if (speed > slowdown) {
                    speed = slowdown;
                }
                if (car->powerUps[0] == POWERUP_TIRES) {
                    ai->powerUpDelay[0] = 0;
                } else if (car->powerUps[0] == POWERUP_TURBO) {
                    ai->powerUpDelay[0] = 2400;
                }
                if (car->powerUps[1] == POWERUP_TIRES) {
                    ai->powerUpDelay[1] = 0;
                } else if (car->powerUps[1] == POWERUP_TURBO) {
                    ai->powerUpDelay[1] = 2400;
                }
            }
        } else {
            if (car->effectFlags & (1 << POWERUP_TURBO)) {
                speed += MPH(15.0f);
            }
            if (absTurn < PI / 16.0f && (car->powerUps[0] == POWERUP_TURBO || car->powerUps[1] == POWERUP_TURBO) &&
                ai->ahead[0] >= 0 && !ai->network->nodes[ai->ahead[0]].slowdown) {
                if (car->powerUps[0] == POWERUP_TURBO) {
                    ai->powerUpDelay[0] = 0;
                }
                if (car->powerUps[1] == POWERUP_TURBO) {
                    ai->powerUpDelay[1] = 0;
                }
            }
        }
        if (car->effectFlags & (1 << POWERUP_TIRES | 1 << POWERUP_SPIN)) {
            if (car->effectFlags & (1 << POWERUP_SPIN)) {
                absTurn = 1.5f * absTurn;
            } else {
                absTurn = 0.8f * absTurn;
            }
        }
        if (!(absTurn < PI / 2.0f)) {
            speed = 0.3f * speed;
        } else if (!(absTurn < PI / 3.0f)) {
            speed = 0.5f * speed;
        } else if (!(absTurn < PI / 4.0f)) {
            speed = 0.65f * speed;
        } else if (!(absTurn < PI / 5.0f)) {
            speed = 0.75f * speed;
        } else if (!(absTurn < PI / 7.0f)) {
            speed = 0.85f * speed;
        } else if (!(absTurn < PI / 10.0f)) {
            speed = 0.95f * speed;
        }
#ifdef VERSION_RELEASE
        if (ai->hitTime > 0 &&
            ((((CarActor *)ai->hitCar)->type == ACTOR_PLAYER_CAR && !ai->rival && !ai->secondRival) ||
             AI_GIVES_WAY(ai, ((CarActor *)ai->hitCar)->ai))) {
#else
        if (ai->hitTime > 0 && (((CarActor *)ai->hitCar)->type == ACTOR_PLAYER_CAR ||
                                AI_GIVES_WAY(ai, ((CarActor *)ai->hitCar)->ai))) {
#endif
            apart = sqrtf((car->position.x - ((CarActor *)ai->hitCar)->position.x) *
                              (car->position.x - ((CarActor *)ai->hitCar)->position.x) +
                          (car->position.z - ((CarActor *)ai->hitCar)->position.z) *
                              (car->position.z - ((CarActor *)ai->hitCar)->position.z));
            if (apart < 0.75f) {
                speed = 0.7f * speed;
            } else if (apart < 1.25f) {
                speed = 0.85f * speed;
            }
        }
        ai->topSpeed = speed;
        if (ai->slowTime > 6000) {
            ai->slowTime = -1;
            ActCar_Reset(car);
        }
        if (ai->reverseTime < 0) {
            if (ai->reverseTime >= -899 || !Vehicle_HitsFence(car->car)) {
                goto steer;
            }
            ratio = AbsFloat(yaw - car->heading);
            if (!(car->speed < MPH(10.0f)) && !(ratio > PI / 6.0f && car->speed < MPH(35.0f))) {
                goto steer;
            }
            ai->reverseTime = 1500;
            ActCar_Reset(car);
        }
        if (ActCar_IsBackingIntoFence(car, ai)) {
            ai->reverseTime = 0;
            if (ai->resets == 0) {
                ActCar_Reset(car);
            }
        } else {
            turn = -turn;
        }
steer:
        if (ai->flags & AI_STOPPED) {
            ai->steering = 0.0f;
        } else {
            if (gSimuTick < 6000) {
                start = (64 - ai->strength) * 2400 / 64;
                start += 3600;
                if (gSimuTick < start) {
                    turn = 0.0f;
                }
            }
            if (ai->stuntFlags) {
                ai->steering = 0.0f;
            } else {
                ai->steering = turn;
            }
        }
        if (ai->flags & AI_STOPPED) {
            ai->pedal = 1.0f;
            ai->pedalType = AI_PEDAL_HANDBRAKE;
        } else if (ai->reverseTime >= 0) {
            ai->pedal = 1.0f;
            ai->pedalType = AI_PEDAL_BRAKE;
        } else {
            top = car->topSpeedMPH;
            if (gNumPlayers > 0 && (ai->difficulty == 0 || (ai->level < 2 && ai->difficulty == 1))) {
                delta = ActCar_FindClosestPlayer(car);
                if (ai->difficulty == 0) {
                    range = TrkInfo_FindNbPointsOnCurve() >> 6;
                } else {
                    range = TrkInfo_FindNbPointsOnCurve() >> 5;
                }
                range = (s32)((f32)range - 1.2f * (1.0f - gFEData.knob) * (f32)range);
                half = TrkInfo_FindNbPointsOnCurve() >> 3;
                width = half - range;
                if (delta > range) {
                    factor = 0.2f;
                    factor += 0.2f * ai->difficulty;
                    factor += 0.002f * ai->strength;
                    if (delta < half) {
                        factor += (1.0f - factor) * (1.0f - (f32)(delta - range) / (f32)width);
                    }
                    if (factor > 1.0f) {
                        factor = 1.0f;
                    }
                    if (car->place == gNumCarsInRace - 2) {
                        factor -= 0.25f;
                        if (factor < 0.25f) {
                            factor = 0.25f;
                        }
                    }
                    top *= factor;
                }
            }
            ai->topSpeedMPH = top;
            engineTop = VEHICLE_ENGINE_TOP(car->car);
            if (engineTop > MPH(210.0f)) {
                engineTop = MPH(210.0f);
            } else if (engineTop < MPH(50.0f)) {
                engineTop = MPH(50.0f);
            }
            car->car->topSpeed = MPH(0.75f) + MPH(top);
            if (car->car->topSpeed > engineTop) {
                car->car->enginePower = 1.0f + (car->car->topSpeed - engineTop) / (MPH(210.0f) - engineTop);
            } else {
                car->car->enginePower = (car->car->topSpeed - MPH(50.0f)) / (engineTop - MPH(50.0f));
            }
            speed = ai->topSpeed;
            if (ai->flags & AI_AVOIDING && speed > 0.75f * car->topSpeed) {
                speed = 0.75f * car->topSpeed;
            }
            excess = car->speed - speed;
            if (excess <= 0.0f) {
                ai->pedalType = AI_PEDAL_THROTTLE;
                if (speed > MPH(80.0f)) {
                    ai->pedal = 1.0f;
                } else {
                    ai->pedal = Clamp01(-excess / MPH(8.0f));
                }
            } else if (excess > MPH(5.0f) || speed < MPH(10.0f)) {
                if (excess > MPH(30.0f) || speed < MPH(10.0f)) {
                    ai->pedalType = AI_PEDAL_HANDBRAKE;
                    pedal = 1.0f;
                } else {
                    ai->pedalType = AI_PEDAL_BRAKE;
                    pedal = Clamp01(excess / MPH(15.0f));
                }
                ai->pedal = pedal;
            } else {
                ai->pedalType = AI_PEDAL_THROTTLE;
                ai->pedal = 0.0f;
            }
        }
#ifdef VERSION_RELEASE
        if (!car->car->suspension.wheelsOnGround && car->car->altitude > 0.625f) {
            ai->pedal = 0.0f;
        }
#endif
        if (ai->reverseTime > -3600) {
            ai->reverseTime -= dt;
        }
        if (ai->slowTime < 0) {
            if (car->speed < 0.25f * car->topSpeed) {
                ai->slowTime = dt;
            }
        } else if (car->speed < 0.25f * car->topSpeed) {
            ai->slowTime += dt;
        } else {
            ai->slowTime = -1;
        }
        ActCar_TryAIStunts(car, dt);
        ai->nodeTime += dt;
    }
}
#pragma fast_fptosi reset

STATIC void ActCar_RaceCompleted(CarActor *car)
{
    CarActor *other;
    s32 stream;
    s32 group;
    s32 place;

    if (gTimeBeforeEnd < 0 && gGameStatus == 4) {
        ParticleFountain_StartFinishLineFountains(car->place);
        if (car->type == ACTOR_PLAYER_CAR) {
            if (gGlobalsBuffer->replay == 0) {
                gRaceStats[car->driver->number].time = gSimuTick - 3600;
            }
            if (gGamePauser < 0 && gNumCarsInRace > 1) {
                place = car->place;
                stream = -1;
                if (place == 0) {
                    group = 5;
                } else if (place == gNumCarsInRace - 1) {
                    group = 7;
                } else {
                    group = 6;
                    if (gGlobalsBuffer->voiceFrequency >= 0 && Misc_Rand2() & 1) {
                        stream = Stream_GetFirstStreamIndexForCategory(70);
                        if (stream >= 0) {
                            stream += place * 2 + 13;
                            stream += Misc_Rand2() & 1;
                        }
                    }
                }
                if (stream < 0) {
                    stream = Stream_GetRandomStreamIndex(group, 0);
                }
                if (stream >= 0) {
                    Stream_RequestPlayBack(stream, car, 0);
                }
            }
            if (gNumPlayers == 2) {
                other = car == gLocalPlayers[0] ? gLocalPlayers[1] : gLocalPlayers[0];
                if (gGlobalsBuffer->raceType == 1) {
                    if (other->driver->timeLeft <= 0) {
                        gTimeBeforeEnd = RACE_END_DELAY;
                    }
                } else if (other->finishTime) {
                    gTimeBeforeEnd = RACE_END_DELAY;
                }
            } else {
                gTimeBeforeEnd = RACE_END_DELAY;
            }
        } else if (gNumPlayers == 0 && (Actor *)car == gCameraTarget[0].actor) {
            gTimeBeforeEnd = 14400;
        }
    }
    car->finishTime = gSimuTick - 3600;
    if (car->type == ACTOR_PLAYER_CAR) {
        car->driver->timeLeft = 0;
    }
    if (gCameraTarget[AICamera_GetAICamera(0)->target].vehicle == (Vehicle *)car->vehicle) {
        CameraAI_SelectFinishLineCamera(0);
    } else if (gNumPlayers > 1 && gCameraTarget[AICamera_GetAICamera(1)->target].vehicle == (Vehicle *)car->vehicle) {
        CameraAI_SelectFinishLineCamera(1);
    }
}

STATIC void ActCar_LapCompleted(CarActor *car)
{
    s32 time;
    s32 player;
    s32 hundredths;
    s32 stream;
    FE_Standing *result;

    car->lap++;
    if (gGlobalsBuffer->raceType == 1) {
#ifdef VERSION_RELEASE
        if (car->type == ACTOR_PLAYER_CAR && !car->finishTime) {
            CarDriver *driver = car->driver;

            player = driver->number;
            driver->timeLeft += LAP_BONUS_SECONDS * 1200;
            driver->bonusTime = 2400;
            driver->bonusSeconds = LAP_BONUS_SECONDS;
            driver->bonusShown = 1;
            HU_vPlayStopWatchSequence(player, (f32)LAP_BONUS_SECONDS);
        }
#endif
        return;
    }
    time = gSimuTick - car->lapStart;
    if (car->type == ACTOR_PLAYER_CAR) {
        player = car->driver->number;
        if (gGlobalsBuffer->replay == 0) {
            gRaceStats[player].lapTimes[car->lap - 1] = time;
            gRaceStats[player].places[car->lap - 1] = car->place + 1;
            if (gRaceStats[player].bestLap == 0 || time < gRaceStats[player].bestLap) {
                gRaceStats[player].bestLap = time;
            }
        }
    }
    result = &gFEData.standings[car->selection];
    hundredths = (time + 1) / 12;
    if (hundredths < result->bestLap || result->bestLap == 0) {
        result->bestLap = hundredths;
    }
    if (car->bestLap == 0 || time < car->bestLap) {
        car->bestLap = time;
    }
    if (gGamePauser < 0 && gGlobalsBuffer->laps > 1 && car->type == ACTOR_PLAYER_CAR && car->driver->number == 0) {
        stream = -1;
        if (car->lap == gGlobalsBuffer->laps - 1) {
            stream = Stream_GetRandomStreamIndex(58, 0);
        } else if (car->lap > 0 && car->lap <= 8 && car->lap < gGlobalsBuffer->laps && gGlobalsBuffer->voiceFrequency >= 0) {
            stream = Stream_GetFirstStreamIndexForCategory(70);
            if (stream >= 0) {
                stream += car->lap + 3;
            }
        }
        if (stream >= 0) {
            Stream_RequestPlayBack(stream, car, 1);
        }
    }
#ifndef VERSION_RELEASE
    if (car->lap >= gGlobalsBuffer->laps) {
        ActCar_RaceCompleted(car);
    }
#endif
    car->lastLapStart = car->lapStart;
    car->lapStart = gSimuTick;
}

void ActCar_CheckPosition(CarActor *car)
{
    s32 points = TrkInfo_FindNbPointsOnCurve();
    s32 near;
    s32 moved;

    if (car->segment < 0) {
        moved = CAR_SEGMENT(car) - gStartingLine;
        if (AbsInt(moved) > points >> 1) {
            if (moved < 0) {
                moved += points;
            } else {
                moved -= points;
            }
        }
        car->progress = moved;
        car->segment = CAR_SEGMENT(car);
    } else {
        near = points / 6;
        near = near < 10 ? 10 : (near > 140 ? 140 : near);
        if (CAR_SEGMENT(car) != car->segment) {
            moved = CAR_SEGMENT(car) - car->segment;
            if (moved < 0) {
                if (car->segment < points - near || CAR_SEGMENT(car) >= near) {
                    return;
                }
                moved = CAR_SEGMENT(car) + (points - car->segment);
            }
            if (moved > 0 && moved <= near) {
                moved += car->progress;
                if (moved >= points) {
                    moved -= points;
                    ActCar_LapCompleted(car);
                }
                car->progress = moved;
                car->segment = CAR_SEGMENT(car);
            }
        }
    }
}

STATIC f32 ActCar_SlicesToFeet(s32 slices)
{
    if (slices == 0) {
        return 1.0f;
    }
    return 3.2808f * (slices * 5);
}

static inline s32 ActCar_VehicleScore(CarActor *car)
{
    switch (pDriverID[gCarSetup.cars[car->selection].carType].physics) {
    case 10:
    case 1:
        return 0xFFFF;
    default:
        return 0;
    }
}

#ifdef VERSION_RELEASE
STATIC s32 ActCar_FindNextTarget(CarActor *car, s32 from)
{
    CarAI *ai = car->ai;
    AINetwork *network = ai->network;
    AINode *node = &network->nodes[from];
    AINode *next;
    s32 scores[2];
    s32 flags;
    s32 score;
    s32 choice;
    s32 best;
    s32 link;
    s32 i;
    f32 feet;

    if (node->links[1] == -1) {
        return node->links[0];
    }
    feet = ActCar_SlicesToFeet(ActCar_FindClosestPlayer(car));
    for (i = 0; i < 2; i++) {
        link = node->links[i];
        if (link == -1) {
            scores[i] = -4;
            continue;
        }
        next = &network->nodes[link];
        if (link == from) {
            scores[i] = -2;
        } else if (link == ai->node) {
            scores[i] = -2;
        } else if (link == ai->last) {
            scores[i] = -1;
        } else {
            u32 random;

            if (next->flags & AI_NODE_CLOSED) {
                switch (ai->difficulty) {
                case 0:
                    switch (ai->level) {
                    case 0:
                        goto closed;
                    case 1:
rivals:
                        if (ai->rival || ai->secondRival) {
                            goto behind;
                        }
                        goto closed;
                    case 2:
leaders:
                        if (ai->rival || ai->secondRival) {
                            break;
                        }
                        if (car->place < gNumCarsInRace / 2) {
                            goto behind;
                        }
                        goto closed;
                    default:
                        goto closed;
                    }
                    break;
behind:
                    if (gNumPlayers > 0 && gLocalPlayers[0]->place < car->place &&
                        (gNumPlayers < 2 || gLocalPlayers[1]->place < car->place)) {
                        break;
                    }
                    goto closed;
                case 1:
                    switch (ai->level) {
                    case 0:
                        goto rivals;
                    case 1:
                        goto leaders;
                    case 2:
front:
                        if (car->place < gNumCarsInRace / 2) {
                            break;
                        }
                        goto behind;
                    default:
                        goto rivals;
                    }
                    break;
                case 2:
                default:
                    switch (ai->level) {
                    case 0:
                        goto rivals;
                    case 1:
                        goto front;
                    case 2:
                        break;
                    default:
                        goto rivals;
                    }
                    break;
closed:
                    scores[i] = -3;
                    continue;
                }
            }
            random = Misc_RandFunc();
            flags = next->flags;
            score = random & 0xFFFF;
            if (flags & AI_NODE_NEEDS_SPEED) {
                if (car->speed > 0.7f * MPH(car->topSpeedMPH)) {
                    score = 0xFFF0;
                    if (car->effectFlags & (1 << POWERUP_TURBO)) {
                        s32 j;

                        for (j = 0; j < car->numEffects; j++) {
                            if (car->effects[j].type == POWERUP_TURBO) {
                                if (car->effects[j].time > 36000) {
                                    score = 1;
                                }
                                break;
                            }
                        }
                    }
                } else {
                    score = 1;
                }
            }
            if (flags & AI_NODE_BY_VEHICLE) {
                score = ActCar_VehicleScore(car);
            } else {
                if (flags & AI_NODE_FOR_SLOWER) {
                    if (ai->rival || ai->secondRival || ai->rank < gNumCarsInRace / 2) {
                        score = 1;
                        if (ai->difficulty == 0 && gSimuTick > 14400 && gNumPlayers > 0 && feet > 500.0f) {
                            score = 0xFFFE;
                        }
                    } else {
                        score = 0xFFFE;
                        if (ai->difficulty > 0 && gSimuTick > 14400) {
                            if (gNumPlayers >= 0 && feet < -150.0f) {
                                score = 1;
                            } else if (ai->difficulty == 2) {
                                switch (ai->level) {
                                case 0:
                                    if (car->lap >= 2) {
                                        score = 1;
                                    }
                                    break;
                                case 1:
                                    if (car->lap > 0) {
                                        score = 1;
                                    }
                                    break;
                                case 2:
                                    score = 1;
                                    break;
                                }
                            }
                        }
                    }
                    goto done;
                }
                if (flags & AI_NODE_FOR_FASTER) {
                    if (ai->rival || ai->secondRival || ai->rank < gNumCarsInRace / 2) {
                        score = 0xFFFE;
                        if (ai->difficulty == 0 && gSimuTick > 14400 && gNumPlayers >= 0 && feet > 500.0f) {
                            score = 1;
                        }
                    } else {
                        score = 1;
                        if (ai->difficulty > 0 && gSimuTick > 14400) {
                            if (gNumPlayers >= 0 && feet < -150.0f) {
                                score = 0xFFFE;
                            } else if (ai->difficulty == 2) {
                                switch (ai->level) {
                                case 0:
                                    if (car->lap >= 2) {
                                        score = 0xFFFE;
                                    }
                                    break;
                                case 1:
                                    if (car->lap > 0) {
                                        score = 0xFFFE;
                                    }
                                    break;
                                case 2:
                                    score = 0xFFFE;
                                    break;
                                }
                            }
                        }
                    }
                    if (score == 1) {
                        goto done;
                    }
                }
                if (flags & AI_NODE_SHORTCUT_POWERUPS) {
                    if (gGlobalsBuffer->powerUps) {
                        goto shortcut;
                    }
                    score = 0;
                }
                if (flags & AI_NODE_SHORTCUT) {
shortcut:
                    switch (ai->difficulty) {
                    case 0:
                        if (ai->level == 0) {
                            score = 0;
                            goto done;
                        }
                        score -= ai->rank * 0xF00 + 0x7FFF + 1;
                        break;
                    case 1:
                        score += (gNumCarsInRace - ai->rank) * 0x1000 + 0x7FFF + 1;
                        break;
                    case 2:
                        score += (gNumCarsInRace - ai->rank) * 0x800 + 0x7FFF + 0x4001;
                        break;
                    }
                    if (flags & AI_NODE_FOR_FASTER) {
                        if (ai->rank < 3) {
                            score = 0xFFFF;
                        } else {
                            score = 2;
                        }
                    } else if (ai->rival || ai->secondRival) {
                        score = 0xFFFF;
                    }
                }
                if (score > 0xFFFF) {
                    score = 0xFFFF;
                }
                if (score < 0) {
                    score = 0;
                }
            }
done:
            scores[i] = score;
        }
    }
    best = -4;
    choice = -1;
    for (i = 0; i < 2; i++) {
        if (scores[i] >= -1 && scores[i] >= best && (best != scores[i] || !(Misc_RandFunc() & 1))) {
            best = scores[i];
            choice = i;
        }
    }
    if (choice < 0) {
        return best == -4 ? -2 : -1;
    }
    return node->links[choice];
}
#else
STATIC s32 ActCar_FindNextTarget(CarActor *car, s32 from)
{
    CarAI *ai = car->ai;
    AINetwork *network = ai->network;
    AINode *node = &network->nodes[from];
    AINode *next;
    s32 scores[2];
    s32 flags;
    s32 score;
    s32 choice;
    s32 best;
    s32 link;
    s32 i;
    f32 feet;

    if (node->links[1] == -1) {
        return node->links[0];
    }
    feet = ActCar_SlicesToFeet(ActCar_FindClosestPlayer(car));
    for (i = 0; i < 2; i++) {
        link = node->links[i];
        if (link == -1) {
            scores[i] = -4;
            continue;
        }
        next = &network->nodes[link];
        if (link == from) {
            scores[i] = -2;
        } else if (link == ai->node) {
            scores[i] = -2;
        } else if (link == ai->last) {
            scores[i] = -1;
        } else if (next->flags & AI_NODE_CLOSED && ((!ai->rival && !ai->secondRival) || ai->difficulty < 2)) {
            scores[i] = -3;
        } else {
            u32 random = Misc_RandFunc();

            flags = next->flags;
            score = random & 0xFFFF;
            if (flags & AI_NODE_NEEDS_SPEED) {
                if (car->speed > 0.7f * MPH(car->topSpeedMPH)) {
                    score = 0xFFF0;
                } else {
                    score = 1;
                }
            }
            if (flags & AI_NODE_BY_VEHICLE) {
                score = ActCar_VehicleScore(car);
            } else {
                if (flags & AI_NODE_FOR_SLOWER) {
                    if (ai->rival || ai->secondRival || ai->rank < gNumCarsInRace / 2) {
                        score = 1;
                        if (ai->difficulty == 0 && gSimuTick > 18000 && gNumPlayers > 0 && feet > 500.0f) {
                            score = 0xFFFE;
                        }
                    } else {
                        score = 0xFFFE;
                        if (ai->difficulty > 0 && gSimuTick > 18000 && gNumPlayers >= 0 && feet < -150.0f) {
                            score = 1;
                        }
                    }
                }
                if (flags & AI_NODE_FOR_FASTER) {
                    if (ai->rival || ai->secondRival || ai->rank < gNumCarsInRace / 2) {
                        score = 0xFFFE;
                        if (ai->difficulty == 0 && gSimuTick > 18000 && gNumPlayers >= 0 && feet > 500.0f) {
                            score = 1;
                        }
                    } else {
                        score = 1;
                        if (ai->difficulty > 0 && gSimuTick > 18000 && gNumPlayers >= 0 && feet < -150.0f) {
                            score = 0xFFFE;
                        }
                    }
                }
                if (flags & AI_NODE_SHORTCUT_POWERUPS) {
                    if (gGlobalsBuffer->powerUps) {
                        goto shortcut;
                    }
                    score = 0;
                }
                if (flags & AI_NODE_SHORTCUT) {
shortcut:
                    switch (ai->difficulty) {
                    case 0:
                        score -= ai->rank * 0xF00 + 0x7FFF + 1;
                        break;
                    case 1:
                        score += (gNumCarsInRace - ai->rank) * 0x1200 + 0x4000;
                        break;
                    case 2:
                        score += (gNumCarsInRace - ai->rank) * 0xF00 + 0x7FFF + 1;
                        break;
                    }
                    if (flags & AI_NODE_FOR_FASTER) {
                        if (ai->rank < 3) {
                            score = 0xFFFF;
                        } else {
                            score = 0;
                        }
                    } else if (ai->rival || ai->secondRival) {
                        score = 0xFFFF;
                    }
                }
                if (score > 0xFFFF) {
                    score = 0xFFFF;
                }
                if (score < 0) {
                    score = 0;
                }
            }
            scores[i] = score;
        }
    }
    best = -4;
    choice = -1;
    for (i = 0; i < 2; i++) {
        if (scores[i] >= -1 && scores[i] >= best && (best != scores[i] || !(Misc_RandFunc() & 1))) {
            best = scores[i];
            choice = i;
        }
    }
    if (choice < 0) {
        return best == -4 ? -2 : -1;
    }
    return node->links[choice];
}
#endif

STATIC void ActCar_ComputeDataForNextTarget(CarActor *car, s32 from, s16 *next, f32 *distance)
{
    AINode *a;
    AINode *b;

    *next = ActCar_FindNextTarget(car, from);
    a = &car->ai->network->nodes[*next];
    b = &car->ai->network->nodes[from];
    *distance = sqrtf((a->z - b->z) * (a->z - b->z) + (a->x - b->x) * (a->x - b->x));
}

static inline s32 CarAI_FacesAway(CarActor *car, CarAI *ai, AINetwork *network)
{
    f32 yaw = ActCar_GetRelativeYaw(Network_GetConnectionInfo(network, ai->node, ai->next), car->heading);
    yaw = AbsFloat(yaw);
    return yaw > PI / 4.0f;
}

STATIC void ActCar_NetworkProgress(CarActor *car, s32 dt)
{
    CarAI *ai = car->ai;
    AINetwork *network = ai->network;
    AINode *node = &network->nodes[ai->node];
    AINode *next = &network->nodes[ai->next];

    ai->remaining = sqrtf((node->z - car->position.z) * (node->z - car->position.z) +
                          (node->x - car->position.x) * (node->x - car->position.x));
    if (gSimuTick > 3600 && !(ai->remaining < ai->distance) &&
        sqrtf((next->z - car->position.z) * (next->z - car->position.z) +
              (next->x - car->position.x) * (next->x - car->position.x)) <= ai->remaining) {
        if (!(ai->remaining < 2.0f * ai->distance) && CarAI_FacesAway(car, ai, network)) {
            ActCar_Reset(car);
            ai->resets = 0;
        } else {
            if (ai->ahead[0] < 0) {
                ActCar_ComputeDataForNextTarget(car, ai->next, &ai->ahead[0], &ai->distances[0]);
                if (ai->ahead[0] < 0) {
                    if (ai->ahead[0] == -2) {
                        ai->flags |= AI_STOPPED;
                    } else {
                        ai->flags |= AI_STOPPED;
                        car->speed = 0.0f;
                        ai->remaining = ai->distance;
                    }
                    return;
                }
            }
            Mem_move(&ai->last, &ai->node, 5 * sizeof(s16));
            ai->ahead[2] = -1;
            ai->distance = ai->distances[0];
            ai->distances[0] = ai->distances[1];
            ai->distances[1] = ai->distances[2];
            ai->remaining = 0.0f;
            ai->nodeTime = 0;
            ai->resets = 0;
        }
    }
    if (ai->nodeTime > 4800) {
        ActCar_Reset(car);
    }
    if (ai->ahead[0] < 0) {
        ActCar_ComputeDataForNextTarget(car, ai->next, &ai->ahead[0], &ai->distances[0]);
    }
    if (ai->ahead[0] >= 0 && ai->ahead[1] < 0) {
        ActCar_ComputeDataForNextTarget(car, ai->ahead[0], &ai->ahead[1], &ai->distances[1]);
    }
    if (ai->ahead[1] >= 0 && ai->ahead[2] < 0) {
        ActCar_ComputeDataForNextTarget(car, ai->ahead[1], &ai->ahead[2], &ai->distances[2]);
    }
}

STATIC void ActCar_FindClosestInterestingObjects(CarActor *car, Actor **powerUp, f32 *powerUpDistance, Actor **object,
                                                 f32 *objectDistance, s32 except)
{
    Actor *actor;
    Actor *bestPowerUp = NULL;
    Actor *bestObject = NULL;
    f32 nearestPowerUp;
    f32 nearestObject;
    f32 distance;
    f32 yaw;
    s32 i;

    bestObject = NULL;
    bestPowerUp = NULL;
    if (car->terrain && gSimuTick >= 3600) {
        for (i = 0; i <= 2; i++) {
            for (actor = HashCol_ReturnListOfCollider(CAR_SEGMENT(car) / 4, i); actor;
                 actor = actor->nextCollider) {
                if (actor->id > 0 && (actor->type == ACTOR_POWERUP || actor->type == ACTOR_PICKUP ||
                                      actor->type == ACTOR_SIMPLE_GROUND)) {
                    yaw = getRelativeInfo(&actor->position, &car->position, &distance, car->heading);
                    if (distance <= 25.0f && (distance <= 0.5f || AbsFloat(yaw) <= PI / 16.0f)) {
                        switch (actor->type) {
                        case ACTOR_POWERUP:
                            if (actor->number != except && ((PowerUpActor *)actor)->delay < 0 &&
                                (car->powerUps[0] < 0 || car->powerUps[1] < 0) && !(((PowerUpActor *)actor)->pickupFlags & PICKUP_RETURNS)) {
                                if (!bestPowerUp || distance < nearestPowerUp) {
                                    nearestPowerUp = distance;
                                    bestPowerUp = actor;
                                }
                            }
                            break;
                        case ACTOR_PICKUP:
                        case ACTOR_SIMPLE_GROUND:
                        case 101:
                            if (actor->type == ACTOR_PICKUP) {
                                Actor *owner;

                                if (car->effectFlags & (1 << POWERUP_INVINCIBLE)) {
                                    break;
                                }
                                owner = (Actor *)((PickupActor *)actor)->owner;
                                if (owner && owner->id == car->id && ((PickupActor *)actor)->ownerDelay > 0) {
                                    break;
                                }
                            } else if (!(actor->flags & ACTOR_FLAG_OBSTACLE)) {
                                break;
                            }
                            if (!bestObject || distance < nearestObject) {
                                nearestObject = distance;
                                bestObject = actor;
                            }
                            break;
                        }
                    }
                }
            }
        }
    }
    *powerUp = bestPowerUp;
    *object = bestObject;
    if (*powerUp) {
        *powerUpDistance = nearestPowerUp;
    }
    if (*object) {
        *objectDistance = nearestObject;
    }
}

STATIC CarActor *ActCar_FindClosestCars(CarActor *car, CarActor **ahead, CarActor **behind, f32 *aheadDistance,
                                        f32 *behindDistance)
{
    CarAI *ai = car->ai;
    CarAI *otherAI;
    CarActor *other;
    f32 distance;
    f32 delta;
    f32 yaw;
    s32 i;

    *behind = NULL;
    *ahead = NULL;
    for (other = gAICarList; other; other = other->nextAI) {
        if (other != car) {
            otherAI = other->ai;
            if (otherAI->next == ai->next) {
                delta = otherAI->remaining - ai->remaining;
            } else if (otherAI->next == ai->node) {
                delta = -(otherAI->distance - otherAI->remaining) - ai->remaining;
            } else if (otherAI->next == ai->last) {
                if (otherAI->ahead[0] < 0) {
                    continue;
                }
                delta = -ai->remaining - (otherAI->distance - otherAI->remaining) - otherAI->distances[0];
            } else if (otherAI->node == ai->next) {
                delta = otherAI->remaining + (ai->distance - ai->remaining);
            } else if (otherAI->last == ai->next) {
                if (ai->ahead[0] < 0) {
                    continue;
                }
                delta = otherAI->remaining + (ai->distance - ai->remaining);
                delta += ai->distances[0];
            } else {
                continue;
            }
            if (delta < -1.6f) {
                /*
                 * BUG (release and prototype): This comparison selects the car that is farthest behind, not the
                 * nearest one. The test for player cars below has the same error. When a farther car is found, a
                 * computer car can ignore a player car that is immediately behind it and does not block it.
                 */
                if (!*behind || AbsFloat(delta) > AbsFloat(*behindDistance)) {
                    *behind = other;
                    *behindDistance = delta;
                }
            } else if (!*ahead || delta < *aheadDistance) {
                *ahead = other;
                *aheadDistance = delta;
            }
        }
    }
    for (i = 0; i < 2; i++) {
        if (gLocalPlayers[i]) {
            yaw = getRelativeInfo(&gLocalPlayers[i]->position, &car->position, &distance, car->heading);
            if (distance <= 32.0f) {
                if (distance < 0.01f) {
                    yaw = 0.0f;
                }
                if (AbsFloat(yaw) > PI / 2.0f) {
                    if (!*behind || distance > AbsFloat(*behindDistance)) {
                        *behind = gLocalPlayers[i];
                        *behindDistance = -distance;
                    }
                } else if (!*ahead || distance < AbsFloat(*aheadDistance)) {
                    *ahead = gLocalPlayers[i];
                    *aheadDistance = distance;
                }
            }
        }
    }
    if (*ahead && *behind) {
        return AbsFloat(*behindDistance) < AbsFloat(*aheadDistance) ? *behind : *ahead;
    }
    if (*ahead) {
        return *ahead;
    }
    return *behind;
}

STATIC void ActCar_ComputeStandardGoal(CarActor *car)
{
    CarAI *ai = car->ai;
    f32 speed = car->speed / car->topSpeed;
    AINode *from = &ai->network->nodes[ai->next];
    AINode *to;
    f32 t;
    f32 delta;

    if (ai->ahead[0] < 0 || speed < 0.125f) {
        ai->goal[0] = from->x;
        ai->goal[1] = from->y;
        ai->goal[2] = from->z;
        return;
    }
    if (ai->distance > 0.001f) {
        t = ai->remaining / ai->distance;
        if (t < 0.0f) {
            t = 0.0f;
        }
        if (speed < 0.25f) {
            if (t > 0.5f) {
                t = 0.5f;
            }
        } else if (speed > 0.5f) {
            t += 0.2f + 0.002f * ai->skill;
        }
    } else {
        t = 0.0f;
    }
    to = &ai->network->nodes[ai->ahead[0]];
    if (t > 1.0f) {
        if (ai->ahead[1] >= 0) {
            t -= 1.0f;
            from = to;
            to = &ai->network->nodes[ai->ahead[1]];
            if (t > 1.0f) {
                t = 1.0f;
            }
        } else {
            t = 1.0f;
        }
    }
    delta = to->x - from->x;
    ai->goal[0] = from->x + t * delta;
    delta = to->y - from->y;
    ai->goal[1] = from->y + t * delta;
    delta = to->z - from->z;
    ai->goal[2] = from->z + t * delta;
}

STATIC void ActCar_FindGoal(CarActor *car, s32 dt)
{
    s32 i;
    CarAI *ai;
    CarActor *closest;
    AINode *node;
    CarActor *behind;
    CarActor *ahead;
    Actor *powerUp;
    Actor *object;
    Actor *target;
    f32 behindDistance;
    f32 aheadDistance;
    f32 powerUpDistance;
    f32 objectDistance;
    Vec4 way;
    f32 halfWidth;
    f32 yaw;
    f32 limit;
    f32 sideX;
    f32 sideZ;
    f32 lead;
    f32 x;

    ai = car->ai;
    ai->topSpeed = MPH(8.0f + ai->topSpeedMPH);
    ai->flags &= ~0xF400;
    closest = ActCar_FindClosestCars(car, &ahead, &behind, &aheadDistance, &behindDistance);
    ActCar_DoDrafting(car, ahead, aheadDistance, dt);
    ActCar_FindClosestInterestingObjects(car, &powerUp, &powerUpDistance, &object, &objectDistance,
                                         CarActor_IsAI(ahead) ? ahead->ai->targetPowerUp : -1);
    node = &ai->network->nodes[ai->next];
    halfWidth = 0.5f * node->width;
    if (!(node->flags & AI_NODE_NARROW) && powerUp && powerUpDistance > 2.5f * car->speed / MPH(car->topSpeedMPH) &&
        powerUpDistance < 5.3125f + 0.025f * ai->skill) {
        yaw = getRelativeInfo(&powerUp->position, &car->position, NULL, car->heading);
        switch (gGlobalsBuffer->difficulty) {
        case 0:
            limit = 20.0f * PI / 180.0f;
            break;
        case 1:
            limit = 25.0f * PI / 180.0f;
            break;
        default:
            limit = 20.0f * PI / 180.0f;
            break;
        }
        if (car->place == 0) {
            limit *= 0.75f;
        }
        if (AbsFloat(yaw) < limit &&
            (car->ai->fenceCheckDelay > 0 ||
             !TrkInfo_CollideWithFenceFunc(&car->position, &powerUp->position, NULL, "UActCar.c", 3298))) {
            car->ai->fenceCheckDelay = 120;
            if (car->powerUps[0] >= 0 && car->powerUps[1] >= 0 && ai->powerUpDelay[0] > 240) {
                ai->powerUpDelay[0] = (u32)Misc_RandFunc() % 240;
            }
            target = powerUp;
            ai->goal[0] = target->position.x;
            ai->goal[1] = target->position.y;
            ai->goal[2] = target->position.z;
            ai->flags |= AI_TO_POWERUP;
            ai->targetPowerUp = powerUp->number;
            return;
        }
    }
    ai->targetPowerUp = -1;
    if (ahead && !(car->effectFlags & (1 << POWERUP_1)) && car->speed - ahead->speed > MPH(25.0f) &&
        (!object || aheadDistance < objectDistance)) {
        object = (Actor *)ahead;
        objectDistance = aheadDistance;
        if (ahead->type == ACTOR_PLAYER_CAR) {
            ActCar_Honk(car, ai);
        }
    }
    if (object && objectDistance > 0.3125f && ai->resets <= 0 && objectDistance < 4.6875f + 0.0125f * ai->skill &&
        (!(node->flags & AI_NODE_NARROW) || (!ai->rival && !ai->secondRival)) &&
        (car->ai->fenceCheckDelay > 0 ||
         !TrkInfo_CollideWithFenceFunc(&car->position, &object->position, NULL, "UActCar.c", 3339))) {
        car->ai->fenceCheckDelay = 120;
        yaw = getRelativeInfo(&object->position, &car->position, NULL, car->heading);
        if (AbsFloat(yaw) < PI / 8.0f) {
            if (object->type == 101) {
                sideX = 0.75f * halfWidth;
            } else {
                sideX = 0.4375f + Actor_GetWidth(object);
            }
            Vec_Sub3(&way, &car->position, &object->position);
            Vec_Normalize3(&way, &way);
            x = way.x;
            way.x = -way.z;
            way.z = x;
            if (yaw < 0.0f) {
                way.x = -way.x;
                way.z = -way.z;
            }
            Vec_Scale3(&way, &way, sideX);
            Vec_Add3(&way, &way, &object->position);
            if (AbsFloat(getRelativeInfo(&object->position, &car->position, NULL,
                                         getRelativeInfo(&way, &car->position, NULL, 0.0f))) > AbsFloat(yaw)) {
                ai->goal[0] = way.x;
                ai->goal[1] = node->y;
                /*
                 * BUG (release and prototype): This line writes the height of the point to the Z coordinate of the
                 * goal. It must use way.z. The computer car then steers to an incorrect point when it avoids an
                 * object.
                 */
                ai->goal[2] = way.y;
            }
            ai->flags |= AI_AVOIDING;
            return;
        }
    }
    if (closest) {
        for (i = 0; i < 2; i++) {
            switch (car->powerUps[i]) {
            case POWERUP_TWISTER:
                goto use;
            case POWERUP_GRENADE:
            case POWERUP_SPIN:
            case POWERUP_MINE:
            case POWERUP_JUNK:
                if (!behind) {
                    goto wait;
                }
                if (behind->team == car->team) {
                    goto wait;
                }
                goto use;
            case POWERUP_SHOCKWAVE:
            case POWERUP_1:
                if (closest->team == car->team) {
wait:
                    if (ai->powerUpDelay[i] < 1200) {
                        ai->powerUpDelay[i] += 6000;
                    }
                    if (ai->powerUpDelay[i] > car->powerUpTimes[i]) {
                        ai->powerUpDelay[i] = car->powerUpTimes[i] - 120;
                    }
                } else if (AbsFloat(closest == ahead ? aheadDistance : behindDistance) < 0.9375f) {
use:
                    if (ai->powerUpDelay[i] > 600) {
                        ai->powerUpDelay[i] = (u32)Misc_RandFunc() % 600;
                    }
                    if (ai->powerUpDelay[i] > car->powerUpTimes[i]) {
                        ai->powerUpDelay[i] = car->powerUpTimes[i] - 120;
                    }
                }
                break;
            }
        }
        if (ahead) {
            if (car->effectFlags & (1 << POWERUP_1) || !(AbsFloat(ai->goalYaw - car->heading) <= PI / 6.0f)) {
                goto standard;
            }
            if (aheadDistance <= 1.25f && !(car->speed - ahead->speed < MPH(0.5f))) {
                if (car->speed < 0.25f * MPH(ai->topSpeedMPH)) {
                    goto standard;
                }
                yaw = getRelativeInfo(&ahead->position, &car->position, NULL, car->heading);
                if (!(AbsFloat(yaw) <= PI / 8.0f)) {
                    goto standard;
                }
                if (ahead->effectFlags & (1 << POWERUP_1)) {
                    ai->topSpeed = ahead->speed - MPH(2.0f);
                    goto standard;
                }
                if (ahead->type == ACTOR_AI_CAR && !ai->rival && ahead->ai->rank < ai->rank &&
                    car->speed - ahead->speed < MPH(10.0f)) {
                    ai->topSpeed *= 0.9f;
                }
                if (node->flags & AI_NODE_NARROW || (gNumPlayers > 0 && halfWidth < 0.375f)) {
                    if (!ai->rival && !ai->secondRival) {
                        ai->topSpeed = ahead->speed;
                    }
                } else {
                    sideX = 0.75f;
                    sideZ = sideX;
                    if (ahead->type == ACTOR_PLAYER_CAR) {
                        ActCar_Honk(car, ai);
                        /*
                         * BUG (release and prototype): The signs here do not always give a point at the side of the
                         * player car. On diagonal directions, the offset is along the player car, not across it, so
                         * the computer car does not steer around it. The test of axes[2].z must be the opposite, as
                         * in the branch for computer cars. The block code below has the same error.
                         */
                        if (ahead->axes[2].x > 0.0f) {
                            sideZ = -sideZ;
                        }
                        if (ahead->axes[2].z > 0.0f) {
                            sideX = -sideX;
                        }
                    } else {
                        if (ahead->ai->goal[0] - ahead->position.x > 0.0f) {
                            sideZ = -sideX;
                        }
                        if (ahead->ai->goal[2] - ahead->position.z < 0.0f) {
                            sideX = -sideX;
                        }
                    }
                    ai->flags |= AI_PASSING;
                    lead = -(aheadDistance - 3.125f);
                    if (lead < -3.125f) {
                        lead = -3.125f;
                    }
                    if (lead > 3.125f) {
                        lead = 3.125f;
                    }
                    if (ahead->type == ACTOR_AI_CAR) {
                        lead += 0.5f * lead;
                    }
                    sideX += ahead->position.x + ahead->axes[2].x * lead;
                    sideZ += ahead->position.z + ahead->axes[2].z * lead;
                    ai->goal[0] = sideX;
                    ai->goal[1] = node->y;
                    ai->goal[2] = sideZ;
                    return;
                }
            }
        }
        if (behind && behind->type != ACTOR_AI_CAR && !(behind->speed < car->speed) && behind->team != car->team &&
            !(behindDistance < -(3.125f + 0.00625f * ai->blockRange))) {
            sideX = 0.4375f;
            if (!(sideX < halfWidth)) {
                sideZ = sideX;
                if (behind->type == ACTOR_PLAYER_CAR) {
                    if (behind->axes[2].x > 0.0f) {
                        sideZ = -sideX;
                    }
                    if (behind->axes[2].z > 0.0f) {
                        sideX = -sideX;
                    }
                } else {
                    if (behind->ai->goal[0] - behind->position.x > 0.0f) {
                        sideZ = -sideX;
                    }
                    if (behind->ai->goal[2] - behind->position.z < 0.0f) {
                        sideX = -sideX;
                    }
                }
                ai->flags |= AI_BLOCKING;
                ActCar_ComputeStandardGoal(car);
                ai->goal[0] += sideX;
                ai->goal[2] += sideZ;
                return;
            }
        }
    }
standard:
    ActCar_ComputeStandardGoal(car);
    if (car->ai->fenceCheckDelay < 0) {
        if ((car->position.z - car->ai->goal[2]) * (car->position.z - car->ai->goal[2]) +
                    (car->position.x - car->ai->goal[0]) * (car->position.x - car->ai->goal[0]) <
                5.3125f * 5.3125f &&
            TrkInfo_CollideWithFenceFunc(&car->position, (Vec4 *)car->ai->goal, NULL, "UActCar.c", 3591)) {
            ActCar_Reset(car);
            ActCar_ComputeStandardGoal(car);
            car->ai->fenceCheckDelay = 6000;
        } else {
            car->ai->fenceCheckDelay = 855 - ai->skill + car->place * 20;
        }
    }
    if (ai->hitTime > 0 && ((CarActor *)ai->hitCar)->type == ACTOR_AI_CAR &&
        AI_GIVES_WAY(ai, ((CarActor *)ai->hitCar)->ai)) {
        sideZ = 0.625f;
        sideX = sideZ;
        if (ai->goal[0] - ((CarActor *)ai->hitCar)->ai->goal[0] > 0.0f) {
            sideZ = -sideZ;
        }
        if (ai->goal[2] - ((CarActor *)ai->hitCar)->ai->goal[2] > 0.0f) {
            sideX = -sideZ;
        }
        ai->goal[0] += sideX;
        ai->goal[2] += sideZ;
    }
}

void ActCar_Reset(CarActor *car)
{
    CarAI *ai;
    f32 ground;
    s32 limit;
    s32 node;
    s32 next;

    if (car->finishTime) {
        return;
    }
    ground = TrkInfo_GetTerrainInfoFunc(NULL, &car->position, NULL, "UActCar.c", 3628);
    ai = car->ai;
    limit = 1;
    if (car->speed > MPH(20.0f)) {
        limit++;
        /*
     * BUG (release and prototype): The game never does this branch. A speed of more than 35 mph is also more than 20
     * mph, so the first test is always true. Thus, a fast computer car gets a limit of 2, not 3, and the game can put
     * it back on the track one call earlier.
     */
    } else if (car->speed > MPH(35.0f)) {
        limit += 2;
    }
    if (ai->nodeTime > RESET_NODE_TIME && car->speed < MPH(20.0f)) {
        limit = 0;
    }
    node = ActCar_FindNearestPoint(&car->position, 1);
    if (ground == -65536.0f || ai->resets > limit) {
        if (!(car->effectFlags & (1 << POWERUP_TWISTER | 1 << POWERUP_ICE))) {
            Vehicle_Reset(car->car);
            ai->reverseTime = -1;
            ai->resets = -1;
            node = ActCar_FindNearestPoint(&car->position, 1);
            ai->nodeTime = 0;
        }
    }
    if (node != ai->node) {
        ai->nodeTime = 0;
        ai->last = node;
        ai->node = node;
    }
    next = ActCar_FindNextTarget(car, node);
    if (next != ai->next) {
        ai->next = next;
        ai->ahead[0] = ai->ahead[1] = ai->ahead[2] = -1;
    }
    ai->resets++;
    {
        AINode *a = &ai->network->nodes[ai->node];
        AINode *b = &ai->network->nodes[ai->next];

        ai->distance = sqrtf((b->z - a->z) * (b->z - a->z) + (b->x - a->x) * (b->x - a->x));
    }
}

#pragma fast_fptosi on
STATIC s32 ActCar_InitAICar(CarActor *car, void *init)
{
    CarAI *ai;
    AINetwork *network;
    f32 bonus;
    f32 top;
    s32 value;
    s32 selection;
    s32 blockRange;

    car->nextAI = gAICarList;
    gAICarList = car;
    ActCar_InitBasicCar(car, init);
    ai = car->ai = Circular_MemAllocFunc(sizeof(CarAI), 2, 16);
    ai->reverseTime = -4800;
    ai->nodeTime = -3600;
    ai->slowTime = -3600;
    ai->fenceCheckDelay = 6000;
    ai->stuntFlags = 0;
    ai->flipTime = 0;
    ai->rollTime = 0;
    ai->stuntDelay = 0;
    ai->hitTime = 0;
    ai->resets = 0;
    ai->hitCar = NULL;
    ai->unk_94 = 0;
    ai->targetPowerUp = -1;
    ai->honkDelay = Misc_Rand2() % 72000 + 18000;
    ai->honkTime = -1;
    selection = car->selection;
    ai->rival = gCarSetup.cars[selection].flags & CAR_RIVAL ? 1 : 0;
    ai->secondRival = gCarSetup.cars[selection].flags & CAR_SECOND_RIVAL ? 1 : 0;
    ai->difficulty = gCarSetup.cars[selection].difficulty;
    ai->level = gCarSetup.cars[selection].level;
    ai->strength = pDriverID[gCarSetup.cars[selection].carType].strength;
#ifdef VERSION_RELEASE
    if (ai->rival) {
        ai->strength = 62;
    } else if (ai->secondRival) {
        ai->strength = 61;
    }
#else
    if (gFEData.demo && ai->rival) {
        ai->strength = 63;
    }
#endif
    value = ai->strength;
    switch (ai->level) {
    case 0:
        value += 0x40;
        break;
    case 1:
        value += 0x80;
        break;
    case 2:
        value += 0xC0;
        break;
    }
    value -= (s32)(32.0f * (1.0f - gFEData.knob));
    ai->skill = value;
    blockRange = pDriverID[gCarSetup.cars[selection].carType].blockRange;
    if (!ai->rival && !ai->secondRival) {
        blockRange >>= 1;
    }
    ai->blockRange = blockRange;
    network = gAICarNetwork;
    ai->network = network;
    ai->remaining = 0.0f;
    ai->pedalType = AI_PEDAL_HANDBRAKE;
    ai->flags = 0;
    ai->ahead[0] = ai->ahead[1] = ai->ahead[2] = -1;
    ai->node = ai->last = ActCar_FindNearestPoint(&gStartingLinePos, 1);
    ai->next = ActCar_FindNextTarget(car, ai->node);
    if (ai->next < 0) {
        ai->flags |= AI_STOPPED;
    }
    Vec_Sub3(&car->direction, &network->nodes[ai->node], &network->nodes[ai->next]);
    Vec_Normalize3(&car->direction, &car->direction);
    car->heading = -Atan2(car->direction.x, car->direction.z);
    ai->goal[0] = car->position.x;
    ai->goal[1] = car->position.y;
    ai->goal[2] = car->position.z;
    switch (ai->level) {
    case 0:
        car->topSpeedMPH = AI_TOP_SPEED_0;
        break;
    case 1:
        car->topSpeedMPH = AI_TOP_SPEED_1;
        break;
    case 2:
        car->topSpeedMPH = 172.0f;
        break;
    }
#ifdef VERSION_RELEASE
    bonus = 0.15f * ai->strength;
    if (ai->rival) {
        bonus += 0.7f * (ai->difficulty + 2);
    } else if (ai->secondRival) {
        bonus += 0.6f * (ai->difficulty + 1);
    } else {
        bonus += 0.5f * (s32)ai->difficulty;
    }
    bonus += gTrackSpeedTweaks[gFEData.locale][gFEData.track];
#else
    bonus = 0.1f * ai->strength;
    if (ai->rival) {
        bonus += ai->difficulty;
        bonus += 3.0f;
    } else if (ai->secondRival) {
        bonus += ai->difficulty;
        bonus += 1.0f;
    }
#endif
    car->topSpeedMPH += bonus;
    top = VEHICLE_ENGINE_TOP(car->car);
    if (top > MPH(210.0f)) {
        top = MPH(210.0f);
    } else if (top < MPH(50.0f)) {
        top = MPH(50.0f);
    }
    car->car->topSpeed = MPH(0.75f) + MPH(car->topSpeedMPH);
    if (car->car->topSpeed > top) {
        car->car->enginePower = 1.0f + (car->car->topSpeed - top) / (MPH(210.0f) - top);
    } else {
        car->car->enginePower = (car->car->topSpeed - MPH(50.0f)) / (top - MPH(50.0f));
    }
    ai->topSpeedMPH = car->topSpeedMPH;
    car->topSpeed = ai->topSpeed = MPH(car->topSpeedMPH);
    return 0;
}
#pragma fast_fptosi reset

s32 ActCar_AICarExeCmd(s32 cmd, CarActor *car, void *arg1, void *arg2)
{
    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return sizeof(CarActor);
    case ACTOR_CMD_INIT:
        ActCar_InitAICar(car, arg1);
        return 0;
    case ACTOR_CMD_RENDER: {
        s32 camera = VM_GetCurrentIndex();

        if (gDrawingMirror[camera] && gNumPlayers == 1) {
            camera = 0;
        }
        if (AICamera_DrawCar(camera, car->vehicle)) {
            TrkInfo_ComputeLightingEnvironment(ACTOR_OBJECT(car), car->terrain, car->car->suspension.contactPolys);
            Vehicle_Draw(car->car);
        }
        return 0;
    }
    case ACTOR_CMD_SIMULATE:
        return 0;
    case ACTOR_CMD_COLLISION: {
        CarActor *other = arg1;
        CarAI *ai = car->ai;

        if (other) {
            if (other->type == ACTOR_AI_CAR) {
                ai->hitCar = other;
                ai->hitTime = 3600;
            } else if (other->type == ACTOR_PLAYER_CAR && ai->difficulty != 2 && !ai->rival && !ai->secondRival) {
                ai->hitCar = other;
                ai->hitTime = 3600;
            }
        }
        break;
    }
    case ACTOR_CMD_DESTROY:
        Circular_MemFreeFunc(car->lighting);
        if (car->driver) {
            Circular_MemFreeFunc(car->driver);
            car->driver = NULL;
        }
        break;
    }
    return ActBase_BasicExeCmd(cmd, car, arg1, arg2);
}

STATIC void ActCar_InitPlayerCar(CarActor *car, ActorInit *init)
{
    CarDriver *driver;
    f32 top;
    s32 player;

    s32 index = init->def->id - 10000;
    player = gCarSetup.cars[index].player;
    gLocalPlayers[player] = car;
    driver = Circular_MemAllocFunc(sizeof(CarDriver), 2, 16);
    car->driver = driver;
#ifdef VERSION_RELEASE
    driver->bonusTime = -1;
#else
    driver->powerUpHintTime = -1;
#endif
    driver->stuntTime = -1;
    driver->wrongWayTime = -1;
    driver->unk_28 = 0;
#ifdef VERSION_RELEASE
    if (gFEData.numPlayers > 1) {
        if (!gGlobalsBuffer->replay || !(gFEData.hudDetail[1 + player] & 0xF0)) {
            driver->hudDetail = gFEData.hudDetail[1 + player] & 0xF;
        } else {
            driver->hudDetail = (gFEData.hudDetail[1 + player] >> 4) - 1;
        }
    } else if (!gGlobalsBuffer->replay || !(gFEData.hudDetail[0] & 0xF0)) {
        driver->hudDetail = gFEData.hudDetail[0] & 0xF;
    } else {
        driver->hudDetail = (gFEData.hudDetail[0] >> 4) - 1;
    }
    if (driver->hudDetail > 2) {
        driver->hudDetail = 2;
    }
#else
    if (gFEData.numPlayers > 1) {
        driver->hudDetail = gFEData.hudDetail[1 + player];
    } else {
        driver->hudDetail = gFEData.hudDetail[0];
    }
#endif
    driver->number = player;
    driver->savedButtons = 0;
    driver->lastButtons = 0;
    driver->buttons = 0;
    driver->moved = 0;
    driver->rightY = 0;
    driver->rightX = 0;
    driver->leftY = 0;
    driver->leftX = 0;
    driver->rumble = 0;
    driver->rumbleTime = 0;
    if (gGlobalsBuffer->replay == 0) {
        gInterestingEventCounter[player] = 0;
    }
    driver->timeLeft = gGlobalsBuffer->raceType == 1 ? START_TIME : 0;
    ActCar_InitBasicCar(car, init);
    switch (gCarSetup.cars[car->selection].level) {
    case 0:
        car->topSpeedMPH = 140.0f;
        break;
    case 1:
        car->topSpeedMPH = 160.0f;
        break;
    case 2:
        car->topSpeedMPH = 180.0f;
        break;
    }
    top = VEHICLE_ENGINE_TOP(car->car);
    if (top > MPH(210.0f)) {
        top = MPH(210.0f);
    } else if (top < MPH(50.0f)) {
        top = MPH(50.0f);
    }
    car->car->topSpeed = MPH(0.75f) + MPH(car->topSpeedMPH);
    if (car->car->topSpeed > top) {
        car->car->enginePower = 1.0f + (car->car->topSpeed - top) / (MPH(210.0f) - top);
    } else {
        car->car->enginePower = (car->car->topSpeed - MPH(50.0f)) / (top - MPH(50.0f));
    }
    car->topSpeed = MPH(car->topSpeedMPH);
    gNumPlayers++;
    if (gGlobalsBuffer->replay == 0) {
        RaceStats *stats = &gRaceStats[player];

        stats->places[0] = 0;
        stats->bestLap = 0;
        gRaceStats[player].bestLap = 0;
        gRaceStats[player].time = 0;
        gRaceStats[player].stunts = 0;
        gRaceStats[player].score = 0;
        gRaceStats[player].powerUpsTaken = 0;
        gRaceStats[player].powerUpsUsed = 0;
        gRaceStats[player].resets = 0;
    }
}

#ifdef VERSION_RELEASE
void ActCar_SaveHudDetail(void)
{
    s32 i;

    for (i = 0; i < gNumPlayers; i++) {
        CarActor *car = gLocalPlayers[i];

        if (car) {
            if (gFEData.numPlayers > 1) {
                s32 index = car->driver->number + 1;

                if (gGlobalsBuffer->replay == 0) {
                    gFEData.hudDetail[index] &= 0xF0;
                    gFEData.hudDetail[index] |= car->driver->hudDetail;
                } else if (!(gFEData.hudDetail[index] >> 4)) {
                    if (car->driver->hudDetail != gFEData.hudDetail[index]) {
                        gFEData.hudDetail[index] |= (u8)((car->driver->hudDetail + 1) << 4);
                    }
                    /*
                 * BUG (release only): The parentheses are incorrect. The stored value for the replay is (hudDetail >>
                 * 4) - 1. If the value for the race is not 0 and the player increases the detail by one step, this
                 * test finds no change. The game then does not save the new value, and the next start of the replay
                 * uses the old one.
                 */
                } else if (car->driver->hudDetail != (gFEData.hudDetail[index] - 1) >> 4) {
                    gFEData.hudDetail[index] &= 0xF;
                    gFEData.hudDetail[index] |= (u8)(((s8)car->driver->hudDetail + 1) << 4);
                }
            } else {
                if (gGlobalsBuffer->replay == 0) {
                    gFEData.hudDetail[0] &= 0xF0;
                    gFEData.hudDetail[0] |= car->driver->hudDetail;
                } else if (!(gFEData.hudDetail[0] >> 4)) {
                    if (car->driver->hudDetail != gFEData.hudDetail[0]) {
                        gFEData.hudDetail[0] |= (u8)((car->driver->hudDetail + 1) << 4);
                    }
                } else if (car->driver->hudDetail != (gFEData.hudDetail[0] - 1) >> 4) {
                    gFEData.hudDetail[0] &= 0xF;
                    gFEData.hudDetail[0] |= (u8)(((s8)car->driver->hudDetail + 1) << 4);
                }
            }
        }
    }
}
#endif

s32 ActCar_PlayerCarExeCmd(s32 cmd, CarActor *car, void *arg1, void *arg2)
{
    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return sizeof(CarActor);
    case ACTOR_CMD_INIT:
        ActCar_InitPlayerCar(car, arg1);
        return 0;
    case ACTOR_CMD_RENDER:
        if (!(gNumPlayers == 2 && car->driver->number == VM_GetCurrentIndex() &&
              (gDrawingBackView[car->driver->number] || gDrawingMirror[car->driver->number])) &&
            !(gNumPlayers == 1 && (gDrawingBackView[car->driver->number] || gDrawingMirror[VM_GetCurrentIndex()])) &&
            (AICamera_DrawCar(car->driver->number, car->vehicle) || car->driver->number != VM_GetCurrentIndex())) {
            TrkInfo_ComputeLightingEnvironment(ACTOR_OBJECT(car), car->terrain, car->car->suspension.contactPolys);
            Vehicle_Draw(car->car);
        }
        return 0;
    case ACTOR_CMD_SIMULATE:
        return 0;
    case ACTOR_CMD_DESTROY:
#ifndef VERSION_RELEASE
        if (gFEData.numPlayers > 1) {
            gFEData.hudDetail[1 + car->driver->number] = car->driver->hudDetail;
        } else {
            gFEData.hudDetail[0] = car->driver->hudDetail;
        }
#endif
        Circular_MemFreeFunc(car->lighting);
        if (car->driver) {
            Circular_MemFreeFunc(car->driver);
            car->driver = NULL;
        }
        break;
    }
    return ActBase_BasicExeCmd(cmd, car, arg1, arg2);
}

void ActCar_SimulateAllCars(s32 dt)
{
    CarActor *car;
    s32 i;
    CarActor *other;
    s32 j;
    s32 use;

    ActCar_UpdateCarList(dt);
    for (i = 0; i < gNumCarsInRace; i++) {
        ActCar_CheckPosition(gCarList[i]);
    }
#ifdef VERSION_RELEASE
    if (gGlobalsBuffer->raceType != 1) {
        ActCar_UpdateCarList(0);
        for (i = 0; i < gNumCarsInRace; i++) {
            if (gCarList[i]->finishTime == 0 && gCarList[i]->lap >= gGlobalsBuffer->laps) {
                ActCar_RaceCompleted(gCarList[i]);
            }
        }
    }
#endif
    for (i = 0; i < gNumPlayers; i++) {
        ActCar_PlayerSimulateMisc(gLocalPlayers[i], dt);
    }
    for (car = gAICarList; car; car = car->nextAI) {
        use = 0;
        if (car->powerUps[0] >= 0) {
            use |= 1;
        }
        if (car->powerUps[1] >= 0) {
            use |= 2;
        }
        PowerUp_MaintainPowerUps(car, dt, use);
    }
    for (i = 0; i < gNumPlayers; i++) {
        if (gLocalPlayers[i]) {
            s32 buttons = gLocalPlayers[i]->driver->buttons;
            s32 lastButtons = gLocalPlayers[i]->driver->lastButtons;

            use = 0;
            for (j = 0; j < 2; j++) {
                if (gLocalPlayers[i]->powerUps[j] >= 0) {
                    if (buttons & gUserKeysArray[i].powerUps[j] && !(lastButtons & gUserKeysArray[i].powerUps[j])) {
                        use |= 1 << j;
                    }
                }
            }
            PowerUp_MaintainPowerUps(gLocalPlayers[i], dt, use);
        }
    }
    for (car = gAICarList; car; car = car->nextAI) {
        if (car->finishTime == 0) {
            ActCar_NetworkProgress(car, dt);
        }
    }
    for (car = gAICarList; car; car = car->nextAI) {
        if (car->finishTime == 0) {
            ActCar_FindGoal(car, dt);
        }
    }
    ActCar_MoveAll(dt);
    for (car = gAICarList; car; car = car->nextAI) {
        car->car->control.flags = 0;
        switch (car->ai->pedalType) {
        case AI_PEDAL_THROTTLE:
            car->car->control.flags |= CONTROL_THROTTLE;
            car->car->control.throttle = car->ai->pedal;
            break;
        case AI_PEDAL_BRAKE:
            car->car->control.flags |= CONTROL_BRAKE;
            car->car->control.brake = car->ai->pedal;
            break;
        case AI_PEDAL_HANDBRAKE:
            car->car->control.flags |= CONTROL_HANDBRAKE;
            car->car->control.brake = car->ai->pedal;
            break;
        }
        car->car->control.flags |= CONTROL_STEER;
        car->car->control.steering = car->ai->steering / car->car->control.maxSteerSlow;
    }
    for (i = 0; i < gNumCarsInRace; i++) {
        ((ActorBody *)gCarList[i]->car)->simulate((ActorBody *)gCarList[i]->car, (f32)dt / 1200.0f);
        other = gCarList[i];
        other->speed = other->car->body->speed;
        Vec_Scale(&other->direction, &other->car->body->velocity, 1.0f / other->speed);
        other->heading = -Atan2(other->car->body->matrix.row[2].x, other->car->body->matrix.row[2].z);
    }
}

void ActCar_GetDistanceInfo(CarActor *car, CarActor *lead, f32 *distance, f32 *time)
{
    f32 feet;
    f32 a;
    f32 b;
    f32 speed;

    feet = ActCar_SlicesToFeet(AbsInt(ActCar_GetDeltaPosition(lead, car)));
    if (distance) {
        *distance = feet;
    }
    if (time) {
        a = car->speed / MPH(1.0f);
        a = a < 45.0f ? 45.0f : (a > 200.0f ? 200.0f : a);
        b = lead->speed / MPH(1.0f);
        b = b < 45.0f ? 45.0f : (b > 200.0f ? 200.0f : b);
        speed = 1.4666667f * (0.5f * (a + b));
        if (feet > 0.0f) {
            *time = feet / speed;
        } else {
            *time = 0.0f;
        }
    }
}

void ActCar_InitModule(void)
{
    gLocalPlayers[0] = NULL;
    gNumPlayers = 0;
    gLocalPlayers[1] = NULL;
    gAICarList = NULL;
    gAICarNetwork = NULL;
}

void ActCar_PlaceCars(void)
{
    CarActor *car;
    Vec4 position;
    ActorDef def;
    ActorInit init;
    AINetwork *network;
    f32 back;
    s32 i;
    s32 j;
    CarAI *ai;
    CarAI *otherAI;
    s32 node;
    s32 rank;
#ifdef VERSION_RELEASE
    Vehicle *vehicle;
#endif

    gNumCarsInRace = gCarSetup.count;
    for (i = 0; i < gNumNetworks; i++) {
        if (gNetworkList[i]->type == 0) {
            gAICarNetwork = gNetworkList[i];
            break;
        }
    }
    network = gAICarNetwork;
    i = ActCar_FindNearestPoint(&gStartingLinePos, 1);
    Vec_Sub3(&gStartLineDirection, &network->nodes[i],
             &network->nodes[Network_FindValidConnectingPoint(network, i)]);
    Vec_Normalize3(&gStartLineDirection, &gStartLineDirection);
    gNumCarsInRace = gCarSetup.count;
    for (i = 0; i < gNumCarsInRace; i++) {
        def.id = 10000 + i;
        back = 1.5625f * (f32)i;
        if (gCarSetup.count == 2) {
            back = 0.0f;
        } else if (gCarSetup.count == 8 && gFEData.raceType == 7 && i == 6) {
            back = 10.9375f;
        }
        position.x = gStartingLinePos.x - gStartLineDirection.x * back;
        position.z = gStartingLinePos.z - gStartLineDirection.z * back;
        if (i & 1) {
            position.x += 0.625f * gStartLineDirection.z;
            position.z -= 0.625f * gStartLineDirection.x;
        } else {
            position.x -= 0.625f * gStartLineDirection.z;
            position.z += 0.625f * gStartLineDirection.x;
        }
        def.position[0] = position.x;
        def.position[2] = position.z;
        def.position[1] = TrkInfo_GetTerrainInfoFunc(NULL, &position, NULL, "UActCar.c", 4308);
        def.flags = 0;
        def.flags |= 0xC;
        def.life = 8000;
        def.damage = 1;
        def.team = gCarSetup.cars[i].team;
        def.unk_1E[0] = 0;
        def.unk_1E[1] = 0;
        def.unk_20 = 0;
        def.travelSound = 0;
        init.resList = NULL;
        init.res = NULL;
        init.def = &def;
        if (gCarSetup.cars[i].player < 0) {
            def.type = ACTOR_AI_CAR;
            def.group = 0;
            init.cmd = (ActorCmdFunc)ActCar_AICarExeCmd;
            car = (CarActor *)Kernel_NewActorPtr(&init);
        } else {
            def.type = ACTOR_PLAYER_CAR;
            def.group = 0xFF;
            init.cmd = (ActorCmdFunc)ActCar_PlayerCarExeCmd;
            car = (CarActor *)Kernel_NewActorPtr(&init);
        }
        gCarList[i] = car;
#ifdef VERSION_RELEASE
        vehicle = car->car;
        TrkInfo_GetTerrainInfoFunc(vehicle->collision->poly, &vehicle->body->matrix.row[3], &vehicle->body->matrix.row[1], "UActCar.c", 4308);
        Vec_CrossInto(&vehicle->body->matrix.row[1], &vehicle->body->matrix.row[2], &vehicle->body->matrix.row[0]);
        Vec_Normalize(&vehicle->body->matrix.row[0], &vehicle->body->matrix.row[0]);
        Vec_CrossInto(&vehicle->body->matrix.row[0], &vehicle->body->matrix.row[1], &vehicle->body->matrix.row[2]);
        Vec_Normalize(&vehicle->body->matrix.row[2], &vehicle->body->matrix.row[2]);
#endif
    }
    rank = 0;
    for (i = 0; i < gNumCarsInRace; i++) {
        if (gCarList[i]->type == ACTOR_AI_CAR) {
            gCarList[i]->ai->rank = rank++;
        }
    }
    for (i = 0; i < gNumCarsInRace; i++) {
        if (gCarList[i]->type == ACTOR_AI_CAR) {
            ai = gCarList[i]->ai;
            for (j = 0; j < gNumCarsInRace; j++) {
                if (i != j && gCarList[j]->type == ACTOR_AI_CAR) {
                    otherAI = gCarList[j]->ai;
                    if ((ai->skill > otherAI->skill && ai->rank > otherAI->rank) ||
                        (ai->skill < otherAI->skill && ai->rank < otherAI->rank)) {
                        u8 swap = otherAI->rank;

                        otherAI->rank = ai->rank;
                        ai->rank = swap;
                    }
                }
            }
        }
    }
}

void StartLine_DownloadInstance(Resource *res)
{
    f32 *position = Resources_GetDataInBuffer(res->data, res->size, 'tACT', res->key2);

    gStartingLinePos.x = position[1];
    gStartingLinePos.y = 0.0f;
    gStartingLinePos.z = position[3];
    gStartingLinePos.y = TrkInfo_GetTerrainInfoFunc(NULL, &gStartingLinePos, NULL, "UActCar.c", 4380);
    gStartingLine = TrkInfo_FindIndexClosestPointAndSegment(&gStartingLinePos, NULL);
    Circular_MemFreeFunc(res);
}

void StartLine_InitModule(void)
{
    gStartingLine = -1;
}

#ifdef VERSION_RELEASE
void ActCar_RestoreFinishTimes(void)
{
    s32 i;

    for (i = 0; i < gNumCarsInRace; i++) {
        FE_Standing *result = &gFEData.standings[gCarList[i]->selection];

        gCarList[i]->finishTime = result->time * 12;
        gCarList[i]->bestLap = result->bestLap * 12;
    }
    ActCar_UpdateCarList(0);
}
#endif

void ActCar_FinishRace(void)
{
    f32 distance;
    f32 time;
    FE_Standing *result;
    s32 i;
    s32 now;

    if (gGlobalsBuffer->replay) {
        return;
    }
    gGameStatus = 11;
    for (i = 0; i < gNumCarsInRace; i++) {
        if (gCarList[i]->finishTime == 0 && gCarList[i]->type != ACTOR_PLAYER_CAR) {
            if (i > 0) {
                ActCar_GetDistanceInfo(gCarList[i], gCarList[0], &distance, &time);
            } else {
                time = 0.0f;
            }
            now = gSimuTick - 3600;
#ifdef VERSION_RELEASE
            now += FloatToInt(1200.0f * time);
            gCarList[i]->finishTime = now;
#else
            gCarList[i]->finishTime = now + FloatToInt(1200.0f * time);
#endif
        }
        result = &gFEData.standings[gCarList[i]->selection];
        if (result->place == 0) {
            now = (gCarList[i]->finishTime + 1) / 12;
            result->time = now;
#ifdef VERSION_RELEASE
            if (result->bestLap == 0) {
                result->bestLap = result->time;
            }
#endif
            result->place = i + 1;
        }
    }
    ActCar_UpdateCarList(0);
    for (i = 0; i < gNumCarsInRace; i++) {
        result = &gFEData.standings[gCarList[i]->selection];
        result->place = i + 1;
    }
}

GLOBAL(const f32 gNodeSpeedTweaks[13]);
#ifdef VERSION_RELEASE
GLOBAL(const f32 gTrackSpeedTweaks[8][2]);
#endif
GLOBAL(u8 gTeamColors[0x80]);
GLOBAL(AINetwork *gAICarNetwork);
GLOBAL(u8 gInterestingEvent[0x80]);
GLOBAL(s32 gInterestingEventCounter[2]);
GLOBAL(s32 gStartingLine);
GLOBAL(Vec4 gStartingLinePos);
GLOBAL(Vec4 gStartLineDirection);
GLOBAL(UserKeys gUserKeysArray[2]);
GLOBAL(CarActor *gAICarList);
