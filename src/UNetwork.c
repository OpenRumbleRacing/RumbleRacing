/*
 * This file moves the actors that follow a network of nodes, for example traffic, animals and
 * objects in the air. It reads the networks from the track data and selects the next node for
 * each actor. It calculates the speed, the turns and the height of the actor. It also controls
 * the actor after a collision. The computer's cars also follow a network of this type.
 */

#include "types.h"
#include "uactbase.h"
#include "uactcar.h"
#include "ucirc.h"
#include "umath.h"
#include "umisc.h"
#include "uobject3d.h"
#include "ures.h"
#include "utrkinfo.h"
#include "utumbler.h"
#include "vu0extra.h"
#include "uphysics.h"

typedef struct
{
    AINetwork *network;
    u8 unk_04[0xC];
    Vec4 pull;
    f32 firstSpeed;
    f32 travelled;
    f32 distance;
    f32 nextDistance;
    f32 turnDistance;
    f32 turnInverse;
    f32 height;
    f32 turnYaw;
    f32 turnPitch;
    s32 mailArg;
    f32 spin;
    f32 topSpeed;
    f32 targetSpeed;
    f32 turnSpeed;
    f32 acceleration;
    f32 deceleration;
    f32 randomness;
    u32 flags;
    s32 hitTime;
    s16 to;
    s16 next;
    s16 from;
    s16 last;
    f32 yaw;
    f32 currentYaw;
    f32 nextYaw;
    f32 pitch;
    f32 currentPitch;
    f32 nextPitch;
    f32 turnRoll;
    f32 currentRoll;
    u8 unk_94[0xC];
    Vec4 facing;
    Vec4 nextDirection;
} NetMover;
ASSERT_SIZE(NetMover, 0xC0);

#define NET_MANY_TURN 0x00000001
#define NET_SLOW_TURN 0x00000002
#define NET_STAY_DEAD 0x00000004
#define NET_ON_GROUND 0x00000008
#define NET_ROLL 0x00000010
#define NET_STOPPED 0x00000020
#define NET_BASIC_HIT 0x00000040
#define NET_NO_PITCH 0x00000080
#define NET_TERRAIN 0x00000100
#define NET_REVERSE 0x00000200
#define NET_SHARP 0x00000400
#define NET_NO_YAW 0x00000800
#define NET_CAN_DIE 0x00001000
#define NET_KILL_AT_END 0x00004000
#define NET_SLOWED 0x00008000
#define NET_KIND_MASK 0x0F000000
#define NET_TURN_MASK 0x30000000
#define NET_TURN_AHEAD 0x10000000
#define NET_TURN_LEAVING 0x20000000
#define NET_FALLING 0x40000000

#define NET_KIND(flags) ((flags) >> 24 & 0xF)
#define NET_TURN(flags) ((flags) >> 28 & 3)
#define NET_DEATH(flags) ((flags) >> 30 & 3)

typedef struct
{
    ACTOR_FIELDS
    NetMover net;
    u8 invulnerable;
    f32 wakeTimer;
#ifdef VERSION_RELEASE
    TrkPoly *lastTerrain;
#endif
} NetActor;
ASSERT_SIZE(NetActor, 0x1C0);

typedef struct
{
    u32 flags;
    f32 speed;
    f32 turnSpeed;
    f32 acceleration;
    f32 deceleration;
    f32 randomness;
    f32 spin;
    s16 mailArg;
    u8 kind;
} NetMoverDef;

typedef struct
{
    u8 base[0x24];
    NetMoverDef net;
} NetActorDef;

extern AINetwork *gNetworkList[32];
extern s32 gNumNetworks;
extern AINetwork *gAICarNetwork;

void mat44flt_EulerAngles(Mat44 *matrix, f32 a, f32 b, f32 c);
s32 ActBase_BasicExeCmd(s32 cmd, void *actor, void *arg1, void *arg2);

s32 Network_FindNearestPoint(AINetwork *network, Vec4 *position);
STATIC void Network_PreSortNetworkAlongX(AINetwork *network);

#define WRAP_ANGLE(angle)     \
    if ((angle) > PI)         \
    {                         \
        (angle) -= 2.0f * PI; \
    }                         \
    if ((angle) < -PI)        \
    {                         \
        (angle) += 2.0f * PI; \
    }

static inline void Net_FaceYaw(NetMover *net, f32 yaw)
{
    f32 *table = MA_fpSinTable_g;
    s32 i = FloatToInt(ANGLE_UNITS * yaw);

    net->facing.x = table[i & 0x3FFF];
    net->facing.z = table[(i + 0x1000) & 0x3FFF];
}

static inline void Net_FacePitch(NetMover *net, f32 pitch)
{
    f32 *table = MA_fpSinTable_g;

    net->facing.y = table[(FloatToInt(ANGLE_UNITS * pitch) + 0x1000) & 0x3FFF];
}

static inline void Net_SetYaw(NetMover *net, f32 yaw)
{
    net->yaw = yaw;
    net->currentYaw = yaw;
    Net_FaceYaw(net, yaw);
}

static inline void Net_SetPitch(NetMover *net, f32 pitch)
{
    net->pitch = pitch;
    net->currentPitch = pitch;
    Net_FacePitch(net, pitch);
}

void Network_SendMsgToNetwork(s32 network, s32 type, s32 arg)
{
    AINetwork *n;

    if (type >= 0 && type < 256 && network >= 0 && network < gNumNetworks)
    {
        n = gNetworkList[network];
        switch (type)
        {
        case 0:
            n->nodes[arg].flags &= ~AI_NODE_CLOSED;
            return;
        case 1:
            n->nodes[arg].flags |= AI_NODE_CLOSED;
            return;
        }
    }
}

void checkNetworkMail(NetActor *actor)
{
    NetMover *net = &actor->net;
    s32 i;

    for (i = 0; i < ACTOR_MAIL_COUNT;)
    {
        s32 type = actor->mail[i].type;
        s32 arg;

        if (type == 0)
        {
            return;
        }
        arg = actor->mail[i].arg;
        switch (type)
        {
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
        case 7:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        case 15:
            net->flags &= ~NET_KIND_MASK;
            net->flags |= (type - 1) << 24;
            net->mailArg = (s16)arg;
            break;
        case MSG_NETWORK_GO:
            if (arg == 0)
            {
                net->flags |= NET_STOPPED;
                actor->speed = 0.0f;
            }
            else
            {
                net->flags &= ~NET_STOPPED;
                net->targetSpeed = net->topSpeed;
            }
            break;
        case MSG_NODE_OPEN:
        case MSG_NODE_CLOSE:
            if (type == MSG_NODE_CLOSE)
            {
                net->network->nodes[arg].flags |= AI_NODE_CLOSED;
            }
            else
            {
                net->network->nodes[arg].flags &= ~AI_NODE_CLOSED;
            }
            break;
        case 0x16:
            break;
        default:
            i++;
            continue;
        }
        UActBase_DeleteMail((Actor *)actor, i);
    }
}

s32 Network_FindNextTarget(NetActor *actor, s32 index)
{
    NetMover *net = &actor->net;
    s32 values[2];
    s32 i;
    s32 bestLink;
    s32 best;
    AINode *nodes;
    AINode *node;

    if (NET_KIND(net->flags) && net->randomness > 0.0f)
    {
        Misc_RandFunc();
    }
    nodes = net->network->nodes;
    node = &net->network->nodes[index];
    for (i = 0; i < 2; i++)
    {
        if (node->links[i] == -1)
        {
            values[i] = -4;
        }
        else if (node->links[i] == net->from && !(net->flags & NET_MANY_TURN))
        {
            values[i] = -2;
        }
        else if (node->links[i] == net->last && !(net->flags & NET_MANY_TURN))
        {
            values[i] = -1;
        }
        else if (nodes[node->links[i]].flags & AI_NODE_CLOSED)
        {
            values[i] = -3;
        }
        else
        {
            values[i] = Misc_RandFunc() & 0xFFFF;
        }
    }
    best = -4;
    bestLink = -1;
    for (i = 1; i >= 0; i--)
    {
        if (values[i] >= -1 && values[i] >= best && (values[i] != best || !(Misc_RandFunc() & 1)))
        {
            best = values[i];
            bestLink = i;
        }
    }
    if (bestLink < 0)
    {
        return best == -4 ? -2 : -1;
    }
    return node->links[bestLink];
}

STATIC f32 Util_GetTerrainAltitude(TrkPoly **poly, Vec4 *position)
{
    f32 altitude = TrkInfo_GetTerrainInfoFunc(poly, position, NULL, "UNetwork.c", 375);
    s32 node;

    if (altitude == NO_GROUND)
    {
        altitude = 0.0f;
        if (gAICarNetwork)
        {
            node = Network_FindNearestPoint(gAICarNetwork, position);
            if (node >= 0)
            {
                altitude = gAICarNetwork->nodes[node].y;
            }
        }
    }
    return altitude;
}

STATIC void NetActor_BuildNetActorMatrix(NetActor *actor)
{
    Vec4 normal;

    if (actor->net.flags & NET_TERRAIN)
    {
        if (actor->net.flags & NET_NO_PITCH)
        {
            actor->position.y = Util_GetTerrainAltitude(&actor->terrain, &actor->position);
        }
        else
        {
            TrkInfo_GetTerrainInfoFunc(&actor->terrain, &actor->position, &normal, "UNetwork.c", 402);
#ifdef VERSION_RELEASE
            if (!actor->terrain)
            {
                actor->terrain = actor->lastTerrain;
                normal.x = 0.0f;
                normal.y = 1.0f;
                normal.z = 0.0f;
                normal.w = 0.0f;
            }
#endif
            normal.x += 3.0f * actor->axes[1].x;
            normal.x *= 0.25f;
            normal.y += 3.0f * actor->axes[1].y;
            normal.y *= 0.25f;
            normal.z += 3.0f * actor->axes[1].z;
            normal.z *= 0.25f;
        }
    }
    mat44flt_EulerAngles((Mat44 *)actor->axes, actor->net.currentYaw, actor->net.currentPitch, actor->net.currentRoll);
}

void Network_ComputeDataForNextTarget(NetActor *actor, s32 turn)
{
    NetMover *net = &actor->net;
    AINode *next;
    AINode *to;
    AINetwork *network;
    AINode *from;
    f32 yaw;
    f32 pitch;
    f32 distance;
    f32 roll;
    f32 tilt;
    f32 a;
    f32 b;

    net->next = Network_FindNextTarget(actor, net->to);
    if (net->next < 0)
    {
        return;
    }
    network = net->network;
    next = &network->nodes[net->next];
    to = &network->nodes[net->to];
    net->nextDirection.x = next->x - to->x;
    net->nextDirection.y = next->y - to->y;
    net->nextDirection.z = next->z - to->z;
    net->nextDistance = sqrtf(net->nextDirection.x * net->nextDirection.x + net->nextDirection.y * net->nextDirection.y +
                              net->nextDirection.z * net->nextDirection.z);
    if (net->nextDistance > 0.000001f)
    {
        Vec_Scale3(&net->nextDirection, &net->nextDirection, 1.0f / net->nextDistance);
    }
    if (net->next != net->from || !(net->flags & NET_REVERSE))
    {
        if (net->currentYaw != net->nextYaw && !(net->flags & NET_NO_YAW))
        {
            net->currentYaw = net->nextYaw;
        }
        net->nextYaw = Atan2(net->nextDirection.x, net->nextDirection.z);
    }
    net->nextPitch = -Atan2(net->nextDirection.y, sqrtf(net->nextDirection.x * net->nextDirection.x +
                                                        net->nextDirection.z * net->nextDirection.z));
    net->flags &= ~NET_TURN_MASK;
    if (net->flags & NET_ROLL)
    {
        net->turnRoll = net->currentRoll = 0.0f;
    }
    if (!turn)
    {
        if (!(net->flags & NET_NO_PITCH))
        {
            Net_SetPitch(net, net->nextPitch);
        }
        if (!(net->flags & NET_NO_YAW))
        {
            Net_SetYaw(net, net->nextYaw);
        }
        return;
    }
    if (net->flags & NET_SHARP)
    {
        return;
    }
    if (net->from == net->next && net->flags & NET_REVERSE)
    {
        net->turnYaw = 0.0f;
        net->turnPitch = 0.0f;
        return;
    }
    yaw = net->nextYaw - net->yaw;
    WRAP_ANGLE(yaw)
    if (!yaw)
    {
        net->turnYaw = 0.0f;
    }
    if (net->flags & NET_NO_PITCH)
    {
        pitch = 0.0f;
    }
    else
    {
        pitch = net->nextPitch - net->pitch;
        WRAP_ANGLE(pitch)
    }
    net->turnPitch = pitch;
    if (!yaw && !pitch)
    {
        return;
    }
    distance = 0.5f * net->distance;
    if (net->distance - net->travelled < distance)
    {
        distance = net->distance - net->travelled;
    }
    if (0.5f * net->nextDistance < distance)
    {
        distance = 0.5f * net->nextDistance;
    }
    if (distance < 0.0f)
    {
        distance = 0.0f;
    }
    net->turnDistance = distance;
    net->turnInverse = distance <= 0.0f ? 1.0f : 1.0f / distance;
    if (yaw)
    {
        net->turnYaw = yaw;
        if (net->flags & NET_ROLL)
        {
            roll = net->yaw - net->nextYaw;
            if (roll > PI)
            {
                roll -= 2.0f * PI;
            }
            else if (roll < -PI)
            {
                roll += 2.0f * PI;
            }
            roll = roll < -PI ? -PI : roll > PI ? PI
                                                : roll;
            tilt = 0.25f * roll;
            a = actor->speed / net->topSpeed;
            if (a > 1.0f)
            {
                a = 1.0f;
            }
            tilt *= a;
            net->turnRoll = tilt;
        }
    }
    b = 0.25f * (net->turnDistance / net->distance);
    a = 0.25f * (net->turnDistance / net->nextDistance);
    from = &network->nodes[net->from];
    net->pull.x = a * (next->x - to->x) - b * (to->x - from->x);
    net->pull.z = a * (next->z - to->z) - b * (to->z - from->z);
    net->pull.y = -net->turnPitch * (0.25f * net->turnDistance);
    net->flags &= ~NET_TURN_MASK;
    net->flags |= NET_TURN_AHEAD;
}

STATIC void doFancyTurn(NetActor *actor, f32 distance)
{
    NetMover *net = &actor->net;
    f32 turnDistance;
    f32 s;
    f32 t;

    if (!NET_TURN(net->flags))
    {
        return;
    }
    turnDistance = net->turnDistance;
    if (net->turnRoll)
    {
        s = net->turnInverse * (turnDistance - AbsFloat(distance));
        net->currentRoll = 2.0f * (net->turnRoll * s);
    }
    if (net->turnYaw && !(net->flags & NET_NO_YAW))
    {
        net->currentYaw = net->yaw + 0.5f * net->turnYaw * net->turnInverse * (turnDistance + distance);
        WRAP_ANGLE(net->currentYaw)
    }
    if (net->turnPitch)
    {
        t = turnDistance + distance;
        s = 0.5f * t;
        s *= net->turnInverse;
        s = net->turnPitch * s;
        net->currentPitch = net->pitch + s;
        WRAP_ANGLE(net->currentPitch)
    }
    s = net->turnInverse * (turnDistance - AbsFloat(distance));
    s = s * s;
    Vec_AddScaled3To(&actor->position, &actor->position, &net->pull, s);
}

#pragma fast_fptosi on
STATIC s64 moveNetworkObject(NetActor *actor, s32 dt)
{
    s32 result;
    NetMover *net = &actor->net;
    f32 target;
    f32 speed;
    f32 step;
    f32 ratio;
    f32 left;
    f32 y;
    f32 angle;
    s32 time;
    AINode *from;
    AINode *to;

    if (net->hitTime)
    {
        time = AbsInt(net->hitTime);
        time -= dt;
        if (time < 0)
        {
            if (net->flags & NET_SLOWED)
            {
                net->targetSpeed = net->topSpeed * net->turnSpeed;
            }
            else
            {
                net->targetSpeed = net->topSpeed;
            }
            time = 0;
        }
        if (net->hitTime < 0)
        {
            net->hitTime = -time;
        }
        else
        {
            net->hitTime = time;
        }
    }
    target = net->targetSpeed;
    speed = actor->speed;
    if (speed < target && !net->hitTime)
    {
        speed += net->acceleration * dt;
        if (speed > target)
        {
            speed = target;
        }
    }
    if (speed > target)
    {
        speed -= net->deceleration * dt;
        if (speed < target)
        {
            speed = target;
        }
        if (speed < 0.0f)
        {
            speed = 0.0f;
        }
    }
    actor->speed = speed;
    step = speed * dt;
    if (step <= 0.0f)
    {
        return 0;
    }
    result = 0;
    do
    {
        net->travelled += step;
        if (!(net->travelled < net->distance))
        {
            if (net->next < 0)
            {
                Network_ComputeDataForNextTarget(actor, 0);
                if (net->next < 0)
                {
                    if (net->next == -2 && net->flags & NET_KILL_AT_END)
                    {
                        Kernel_Killinstance((Actor *)actor);
                    }
                    else
                    {
                        net->flags |= NET_STOPPED;
                        actor->speed = 0.0f;
                        net->travelled = net->distance;
                    }
                    return 0;
                }
                result |= 2;
            }
            else
            {
                if (net->flags & NET_SHARP)
                {
                    if (net->currentPitch != net->nextPitch && !(net->flags & NET_NO_PITCH))
                    {
                        Net_SetPitch(net, net->nextPitch);
                        result |= 2;
                    }
                    if (net->currentYaw != net->nextYaw && !(net->flags & NET_NO_YAW))
                    {
                        Net_SetYaw(net, net->nextYaw);
                        result |= 2;
                    }
                }
                if (NET_TURN(net->flags) == 1)
                {
                    net->flags &= ~NET_TURN_MASK;
                    net->flags |= NET_TURN_LEAVING;
                }
            }
            actor->direction.x = net->nextDirection.x;
            actor->direction.y = net->nextDirection.y;
            actor->direction.z = net->nextDirection.z;
            if (net->from == net->next && net->flags & NET_REVERSE)
            {
                NetActor_BuildNetActorMatrix(actor);
                if (!(net->flags & NET_NO_YAW))
                {
                    net->currentYaw = net->yaw = net->nextYaw = Atan2(actor->direction.x, actor->direction.z);
                }
                result |= 3;
            }
            net->last = net->from;
            net->from = net->to;
            net->to = net->next;
            net->next = -1;
            step = net->travelled - (f32)((s32)net->distance << 8);
            net->distance = net->nextDistance;
            net->travelled = 0.0f;
        }
        else
        {
            result |= 1;
            if (net->distance > 0.0f)
            {
                ratio = net->travelled / net->distance;
            }
            else
            {
                ratio = 1.0f;
            }
            from = &net->network->nodes[net->from];
            to = &net->network->nodes[net->to];
            actor->position.x = from->x + ratio * (to->x - from->x);
            y = from->y + ratio * (to->y - from->y);
            if (!(net->flags & NET_ON_GROUND))
            {
                y += net->height;
            }
            actor->position.y = y;
            actor->position.z = from->z + ratio * (to->z - from->z);
            if (NET_TURN(net->flags) == 2)
            {
                if (!(net->travelled < net->turnDistance))
                {
                    if (!(net->flags & NET_SHARP))
                    {
                        if (!(net->flags & NET_NO_YAW))
                        {
                            net->currentYaw = net->yaw = net->nextYaw;
                        }
                        if (!(net->flags & NET_NO_PITCH))
                        {
                            net->currentPitch = net->pitch = net->nextPitch;
                        }
                    }
                    net->flags &= ~NET_TURN_MASK;
                    if (net->flags & NET_ROLL)
                    {
                        net->turnRoll = net->currentRoll = 0.0f;
                    }
                }
                else
                {
                    result |= 3;
                    if (!(net->flags & NET_SHARP))
                    {
                        doFancyTurn(actor, net->travelled);
                    }
                }
                if (!(net->flags & NET_SHARP))
                {
                    if (!(net->flags & NET_NO_PITCH))
                    {
                        Net_FacePitch(net, net->currentPitch);
                    }
                    if (!(net->flags & NET_NO_YAW))
                    {
                        Net_FaceYaw(net, net->currentYaw);
                    }
                }
            }
            else
            {
                left = net->distance - net->travelled;
                if (NET_TURN(net->flags) == 1 && left < net->turnDistance)
                {
                    if (!(net->flags & NET_SHARP))
                    {
                        result |= 3;
                        doFancyTurn(actor, -left);
                        if (!(net->flags & NET_NO_PITCH))
                        {
                            Net_FacePitch(net, net->currentPitch);
                        }
                        if (!(net->flags & NET_NO_YAW))
                        {
                            Net_FaceYaw(net, net->currentYaw);
                        }
                    }
                }
                else if (net->next < 0)
                {
                    Network_ComputeDataForNextTarget(actor, 1);
                }
            }
            break;
        }
    } while (step > 0.0f && !(net->flags & NET_STOPPED));
    if (!(net->flags & NET_SLOWED) && NET_TURN(net->flags))
    {
        angle = net->nextYaw - net->yaw;
        if (angle < PI)
        {
            angle += 2.0f * PI;
        }
        if (angle > PI)
        {
            angle -= 2.0f * PI;
        }
        if (angle)
        {
            if (net->flags & NET_SLOW_TURN)
            {
                net->targetSpeed = 0.25f * net->topSpeed;
            }
            else
            {
                angle = AbsFloat(angle);
                if (angle > PI / 2.0f)
                {
                    angle = PI / 2.0f;
                }
            }
            net->flags |= NET_SLOWED;
        }
    }
    else if (net->flags & NET_SLOWED && !NET_TURN(net->flags))
    {
        net->flags &= ~NET_SLOWED;
        net->targetSpeed = net->topSpeed;
    }
    if (net->targetSpeed < 0.125f * net->topSpeed && !net->hitTime)
    {
        net->targetSpeed = net->topSpeed;
    }
    return result;
}
#pragma fast_fptosi reset

STATIC u8 handleFlyingNetObj(NetActor *actor, s32 dt)
{
    NetMover *net = &actor->net;
    AINode *from;
    AINode *to;
    f32 ratio;
    f32 y;
    f32 ground;

    if (!(net->flags & NET_STOPPED) && net->flags & NET_ON_GROUND)
    {
        y = actor->position.y;
        if (net->distance > 0.0f)
        {
            ratio = net->travelled / net->distance;
        }
        else
        {
            ratio = 1.0f;
        }
        from = &net->network->nodes[net->from];
        to = &net->network->nodes[net->to];
        ground = net->height + from->y + ratio * (to->y - from->y);
        if (y < ground)
        {
            y += 2.0f * (net->topSpeed * dt / 1200.0f);
        }
        if (!(y < ground))
        {
            net->flags &= ~NET_ON_GROUND;
            net->targetSpeed = net->topSpeed;
            net->hitTime = 0;
            actor->speed = MPH(1.0f) / 1200.0f;
        }
        else
        {
            actor->position.y = y;
        }
        return 1;
    }
    if (net->flags & NET_STOPPED && !(net->flags & NET_ON_GROUND))
    {
        y = actor->position.y;
        ground = Util_GetTerrainAltitude(&actor->terrain, &actor->position);
        if (y > ground)
        {
            y -= 2.0f * (net->topSpeed * dt / 1200.0f);
        }
        if (y <= ground)
        {
            net->flags |= NET_ON_GROUND;
            y = ground;
        }
        actor->position.y = y;
        return 1;
    }
    return 0;
}

s64 Network_Progress(NetActor *actor, s32 dt)
{
    NetMover *net = &actor->net;

    if (actor->mail[0].type)
    {
        checkNetworkMail(actor);
    }
    if (net->flags & NET_STOPPED || net->flags & NET_ON_GROUND)
    {
        if (net->height > 0.0f)
        {
            return handleFlyingNetObj(actor, dt);
        }
        return 0;
    }
    return moveNetworkObject(actor, dt);
}

s32 Network_FindValidConnectingPoint(AINetwork *network, s32 index)
{
    AINode *node;
    s32 i;

    if (index < 0 || index >= network->count)
    {
        return -1;
    }
    node = &network->nodes[index];
    for (i = 0; i < 2; i++)
    {
        if (node->links[i] >= 0)
        {
            return node->links[i];
        }
    }
    return -1;
}

f32 Network_GetConnectionInfo(AINetwork *network, s32 from, s32 to)
{
    Vec4 way;

    Vec_SubTo3(&way, AINetwork_Node(network, to), AINetwork_Node(network, from));
    Vec_Normalize3(&way, &way);
    return Vec_GetYaw(&way);
}

s32 Network_FindNearestPoint(AINetwork *network, Vec4 *position)
{
    s32 best = -1;
    s32 i;
    AINode *node = network->nodes;
    f32 nearest;
    f32 distance;

    for (i = 0; i < network->count; i++)
    {
        distance = sqrtf((position->z - node->z) * (position->z - node->z) +
                         (position->x - node->x) * (position->x - node->x));
        if (best < 0 || distance < nearest)
        {
            nearest = distance;
            best = i;
        }
        node++;
    }
    return best;
}

void Network_InitNetActor(NetActor *actor, ActorInit *init, Vec4 *position)
{
    NetMoverDef *def;
    NetMover *net = &actor->net;
    AINetwork *network;
    Resource *res;
    AINode *from;
    AINode *to;
    f32 height;

    res = (Resource *)init->resList->refs[1].value;
    if (!res)
    {
        net->network = NULL;
        return;
    }
    actor->flags |= 0x80000000;
    def = &((NetActorDef *)init->def)->net;
    network = (AINetwork *)((ResChunk *)res->data + 1);
    net->network = network;
    net->from = net->last = Network_FindNearestPoint(network, position);
    from = &network->nodes[net->from];
    net->travelled = 0.0f;
    net->mailArg = def->mailArg;
    net->flags = def->flags;
    net->flags |= def->kind << 24;
    height = position->y;
    net->height = height;
    if (height > 0.0f && net->flags & NET_ON_GROUND)
    {
        height = 0.0f;
    }
    actor->position.y = height + from->y;
    actor->speed = 0.0f;
    net->firstSpeed = net->topSpeed = net->targetSpeed = MPH(def->speed) / 1200.0f;
    net->acceleration = MPH(def->acceleration) / 1200.0f;
    net->deceleration = MPH(def->deceleration) / 1200.0f;
    net->turnSpeed = def->turnSpeed;
    net->randomness = def->randomness;
    net->spin = def->spin / 1200.0f;
    net->hitTime = 0;
    net->turnRoll = net->currentRoll = 0.0f;
    net->to = Network_FindNextTarget(actor, net->from);
    net->next = -1;
    if (net->to < 0)
    {
        net->flags |= NET_STOPPED;
    }
    to = &network->nodes[net->to];
    actor->direction.x = to->x - from->x;
    actor->direction.y = to->y - from->y;
    actor->direction.z = to->z - from->z;
    net->distance = sqrtf(actor->direction.x * actor->direction.x + actor->direction.y * actor->direction.y +
                          actor->direction.z * actor->direction.z);
    if (net->distance > 0.000001f)
    {
        Vec_Scale3(&actor->direction, &actor->direction, 1.0f / net->distance);
    }
    net->yaw = net->currentYaw = net->nextYaw = Atan2(actor->direction.x, actor->direction.z);
    Net_FaceYaw(net, net->nextYaw);
    net->pitch = net->currentPitch = net->nextPitch =
        -Atan2(actor->direction.y, sqrtf(actor->direction.z * actor->direction.z + actor->direction.x * actor->direction.x));
    net->facing.y = actor->direction.y;
    actor->wakeTimer = 0.0f;
}

STATIC void Network_PreSortNetworkAlongX(AINetwork *network)
{
    u16 *order = Circular_MemAllocFunc(network->count * sizeof(u16), 1, 16);
    s32 i;
    s32 j;
    u16 a;
    u16 b;

    for (i = 0; i < network->count; i++)
    {
        order[i] = i;
    }
    for (i = 0; i < network->count - 1; i++)
    {
        for (j = i + 1; j < network->count; j++)
        {
            a = order[i];
            b = order[j];
            if (network->nodes[a].x > network->nodes[b].x)
            {
                order[i] = b;
                order[j] = a;
            }
        }
    }
    for (i = 0; i < network->count; i++)
    {
        network->nodes[i].byX = order[i];
    }
}

void Network_DownloadData(Resource *res)
{
    AINetwork *network;
    s32 i;
    AINode *node;

    if (Resources_IsAlreadyThere(res))
    {
        Resources_UpdateOldResourceTime(res);
        return;
    }
    res->destroy = NULL;
    Resources_Add(res);
    network = (AINetwork *)((ResChunk *)res->data + 1);
    gNetworkList[gNumNetworks] = network;
    gNumNetworks++;
    node = network->nodes;
    for (i = 0; i < network->count; i++)
    {
        if (!node->y)
        {
            node->y = TrkInfo_GetFloorElevationFunc(NULL, (Vec4 *)node, 0, -(i + res->key2 * 10000), "UNetwork.c", 1135);
        }
        node++;
    }
    Network_PreSortNetworkAlongX(network);
}

void Network_InitModule(void)
{
    gNumNetworks = 0;
}

STATIC void NetActor_Init(s32 cmd, NetActor *actor, ActorInit *init, void *arg2)
{
    ActBase_BasicExeCmd(cmd, actor, init, arg2);
    actor->position.y = init->def->position[1];
    if (actor->model)
    {
        actor->position.y += actor->model->boxMax.v[1] - actor->model->boxMin.v[1];
    }
    Network_InitNetActor(actor, init, &actor->position);
    actor->invulnerable = 0;
    actor->objectFlags |= 0x20;
#ifdef VERSION_RELEASE
    actor->lastTerrain = actor->terrain;
#endif
}

STATIC void Physics_WakeUp(NetActor *actor)
{
    TumblerInit init;
    BouncerInfo *info;
    Tumbler *tumbler;

    info = BouncerBehavior_GetInfo(8);
    if (!info)
    {
        return;
    }
    init.object = ACTOR_OBJECT(actor);
    init.model = actor->model;
    init.poly = &actor->terrain;
    CopyQuad(&init.position, &actor->position);
    init.shape = info->shape;
    init.unk_30.x = 1.0f;
    init.unk_30.y = 1.0f;
    init.unk_30.z = 1.0f;
    init.unk_30.w = 0.0f;
    init.gravity = info->gravity;
    init.bounce = info->bounce;
    init.friction = info->friction;
    init.lifetime = actor->wakeTimer;
    init.mass = POUNDS_TO_MASS(info->weight);
    init.tumblerFlags = 0;
    init.objectFlags = 0;
    tumbler = Tumbler_Create(&init);
    if (tumbler)
    {
        actor->vehicle = (ActorBody *)tumbler;
        tumbler->actor = (GroundActor *)actor;
        if (info->flags & BOUNCER_FIXED)
        {
            tumbler->body->flags |= PHYSICS_FIXED;
        }
    }
}

STATIC void NetActor_Collision(s32 cmd, NetActor *actor, void *arg1, void *arg2)
{
    NetActor *behind;
    u32 flags;
    NetActor *swap;

    if (!actor->vehicle && (actor->life >= 0 || actor->flags & ACTOR_FLAG_INDESTRUCTIBLE))
    {
        Physics_WakeUp(actor);
    }
    actor->wakeTimer = 2.0f;
    flags = actor->net.flags;
    if (NET_DEATH(flags) == 1)
    {
        actor->life = -1;
    }
    behind = arg1;
    if (!(flags & NET_STAY_DEAD) && ((NetActor *)arg1)->flags & 0x80000000)
    {
        if (!(flags & NET_STOPPED) && ((NetActor *)arg1)->net.hitTime >= 0)
        {
            if ((behind->net.to == actor->net.to &&
                 behind->net.distance - behind->net.travelled < actor->net.distance - actor->net.travelled) ||
                (behind->net.to != actor->net.to && behind->net.from == actor->net.to))
            {
                swap = behind;
                behind = actor;
                actor = swap;
            }
            if ((behind->net.to != actor->net.to && actor->net.from == behind->net.to) ||
                behind->net.to == actor->net.to)
            {
                actor->speed += 0.5f * behind->speed;
                if (actor->speed > 2.0f * actor->net.topSpeed)
                {
                    actor->speed = 2.0f * actor->net.topSpeed;
                }
                actor->net.hitTime = -1200;
                behind->speed *= 0.5f;
                behind->net.hitTime = 1200;
            }
        }
        if (!(flags & NET_BASIC_HIT))
        {
            return;
        }
    }
    ActBase_BasicExeCmd(cmd, actor, arg1, arg2);
}

STATIC void NetActor_Simulate(s32 cmd, NetActor *actor, s32 dt)
{
    Network_Progress(actor, dt);
    if (NET_DEATH(actor->net.flags) == 1)
    {
        actor->net.height -= 4096.0f;
    }
    if (actor->net.flags & NET_NO_YAW && actor->net.spin)
    {
        actor->net.currentYaw += 2.0f * PI * (dt * actor->net.spin);
        WRAP_ANGLE(actor->net.currentYaw)
    }
    NetActor_BuildNetActorMatrix(actor);
    if (actor->vehicle)
    {
        f32 seconds = dt / 1200.0f;

        Mat_CopyTo(actor->axes, &((Physics *)actor->vehicle->body)->matrix);
        actor->wakeTimer -= seconds;
        if (actor->wakeTimer < 0.0f)
        {
            actor->wakeTimer = 0.0f;
            actor->vehicle->destroy(actor->vehicle);
            actor->vehicle = NULL;
        }
    }
    else
    {
        if ((actor->flags & (ACTOR_FLAG_NOT_LISTED | ACTOR_FLAG_ALWAYS_DRAWN)) != (ACTOR_FLAG_NOT_LISTED | ACTOR_FLAG_ALWAYS_DRAWN))
        {
            TrkInfo_GetTerrainInfoFunc(&actor->terrain, &actor->position, NULL, "UNetwork.c", 1434);
#ifdef VERSION_RELEASE
            if (!actor->terrain)
            {
                actor->terrain = actor->lastTerrain;
            }
#endif
        }
        Mat_Load(actor->axes);
        Vec_TransformLoaded(&actor->center, &actor->model->sphere);
    }
#ifdef VERSION_RELEASE
    if (actor->terrain)
    {
        actor->lastTerrain = actor->terrain;
    }
#endif
}

STATIC void handleFlyingDeath(NetActor *actor)
{
    switch (NET_DEATH(actor->net.flags))
    {
    case 0:
        if ((u32)(Misc_RandFunc() & 0xF) >= 12)
        {
            break;
        }
        actor->net.flags |= NET_FALLING;
        Misc_RandFunc();
        actor->net.flags &= ~NET_STAY_DEAD;
    case 1:
        actor->life = 0;
        break;
    }
}

s32 Network_NetActorExeCmd(s32 cmd, NetActor *actor, void *arg1, void *arg2)
{
    switch (cmd & 0xFF)
    {
    case ACTOR_CMD_GETSIZE:
        return sizeof(NetActor);
    case ACTOR_CMD_INIT:
        NetActor_Init(cmd, actor, arg1, arg2);
        return 0;
    case ACTOR_CMD_SETLIFE:
        if (actor->type == ACTOR_NETWORK && actor->invulnerable == 1)
        {
            return 0;
        }
        ActBase_BasicExeCmd(cmd, actor, arg1, arg2);
        goto died;
    case ACTOR_CMD_COLLISION:
        if (actor->type == ACTOR_NETWORK && actor->invulnerable == 1)
        {
            return 0;
        }
        NetActor_Collision(cmd, actor, arg1, arg2);
    died:
        if (actor->net.flags & NET_CAN_DIE && actor->life < 0 && actor->net.height > 0.0f)
        {
            handleFlyingDeath(actor);
        }
        return 0;
    case ACTOR_CMD_SIMULATE:
        NetActor_Simulate(cmd, actor, (s32)arg1);
        break;
    }
    return ActBase_BasicExeCmd(cmd, actor, arg1, arg2);
}

GLOBAL(AINetwork *gNetworkList[32]);
GLOBAL(s32 gNumNetworks);
