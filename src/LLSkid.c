/*
 * This file keeps and draws the skid marks on the road. Each skid mark has a ring of packets
 * with its vertices, colors and texture state. When a packet is complete, the file connects it
 * to a section of the track. For each player view, the file adds the packets of the visible
 * sections to the display list. When the ring is full, the file releases the oldest packet.
 * The skid effect module supplies the shape of the marks.
 */

#include "types.h"
#include "lldisst.h"
#include "ps2hw.h"
#include "lllist.h"
#include "ucirc.h"
#include "uviewprt.h"
#include "uvupkt.h"
#include "vu0.h"
#include "ucamera.h"

typedef struct SK_Packet {
    DS_State           states[6];
    u8                 data[0x12C0];
    struct SK_Packet  *next;
    struct SK_Packet  *prev;
    s32                dataSize;
    struct SK_Packet **head;
} SK_Packet;

typedef struct SK_Skid {
    SK_Packet  packets[30];
    struct SK_Skid *nextSkid;
    struct SK_Skid *prevSkid;
    SK_Packet *currentPacket;
    s32        numUsed;
    s32        first;
    s32        next;
    u8         unk_23FB8[8];
} SK_Skid;
ASSERT_SIZE(SK_Skid, 0x23FC0);

typedef struct {
    SK_Packet *sectionPackets[251];
    SK_Skid   *firstSkid;
} SK_SkidMgr;
ASSERT_SIZE(SK_SkidMgr, 0x3F0);

extern SK_SkidMgr *SK_spCurrentSkidMgr_s;

void *Mem_set(void *dst, s32 value, s32 size);

static inline void SK_SetTex1(s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[1].tex1 = (s64)i << 32 | (s64)l << 19 | 0x60;
    ds->contexts[1].changed |= DS_CTX_TEX1;
}

static inline void SK_SetTexture(s64 tex0, s64 miptbp1, s64 clamp)
{
    DS_Context *context;

    context = &DS_gspCurrentDisplayState->contexts[1];
    context->tex0 = tex0;
    context->clamp = clamp;
    context->miptbp1 = miptbp1;
    context->textureRegs = DS_TEXTURE_ALL;
    context->changed |= DS_CTX_TEXTURE;
}

STATIC void SK_vPrepareRendering(Camera *camera)
{
    f32 z;

    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
    DS_SetTest(TEST_Z(ZTST_GEQUAL));
    DS_SetAlpha(ALPHA_BLEND);
    SK_SetTex1(camera->mipL, camera->mipK);
    DS_SetVuProgram(VU_PRELIT);
    DS_SetNoClip(0);
    Camera_SetupTransformation(camera, NULL);
    z = camera->toScreen.row[3].z;
    camera->toScreen.row[3].z = z + 40.0f * (1.0f / 305.0f * camera->distance);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    camera->toScreen.row[3].z = z;
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
    DS_EnableTransform(DS_TO_WCLIP, 1);
    Camera_UpdateClippingPlanesWithScaleFactor(camera, NULL);
    DS_vSetCameraClippingPlanes(camera);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_SetZMask(1);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void SK_vRestoreRendering(Camera *camera)
{
    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void SK_vFreeFirstUsedSkidPacketInRingPool(SK_Skid *skid)
{
    SK_Packet *packet = &skid->packets[skid->first];

    if (packet == packet->next) {
        *packet->head = NULL;
    } else {
        if (packet == *packet->head) {
            *packet->head = packet->next;
        }
        packet->prev->next = packet->next;
        packet->next->prev = packet->prev;
        packet->prev = packet;
        packet->next = packet;
    }
    skid->first++;
    if (skid->first == 30) {
        skid->first = 0;
    }
    skid->numUsed--;
}

STATIC SK_Packet *SK_spGetSkidPacketFromRingPool(SK_Skid *skid)
{
    SK_Packet *packet;

    if (skid->numUsed == 29) {
        SK_vFreeFirstUsedSkidPacketInRingPool(skid);
    }
    packet = &skid->packets[skid->next];
    skid->next++;
    if (skid->next == 30) {
        skid->next = 0;
    }
    skid->numUsed++;
    packet->prev = packet;
    packet->next = packet;
    packet->dataSize = 0;
    return packet;
}

STATIC void SK_vGetNewCurrentSkidPacket(SK_Skid *skid)
{
    skid->currentPacket = SK_spGetSkidPacketFromRingPool(skid);
}

void SK_vAddAllSkidPacketsToDisplayList(TK_TrackVisibility *visibility, Camera *camera)
{
    s32 i;
    SK_Packet **head;
    SK_Packet *packet;
    SK_Skid *skid;

    SK_vPrepareRendering(camera);
    for (i = 0; i < visibility->count; i++) {
        if (visibility->entries[i].flags & TK_SELECTED) {
            head = &SK_spCurrentSkidMgr_s->sectionPackets[i];
            packet = *head;
            if (packet) {
                do {
                    if (packet->dataSize) {
                        DL_vAddDataToDisplayList(packet, packet->dataSize + 6);
                    }
                    packet = packet->next;
                } while (packet != *head);
            }
        }
    }
    skid = SK_spCurrentSkidMgr_s->firstSkid;
    if (skid) {
        do {
            if (skid->currentPacket->dataSize) {
                DL_vCopyAndAddDataToDisplayList(skid->currentPacket, skid->currentPacket->dataSize + 6);
            }
            skid = skid->nextSkid;
        } while (skid != SK_spCurrentSkidMgr_s->firstSkid);
    }
    SK_vRestoreRendering(camera);
}

void SK_vRegisterCurrentSkidPacket(SK_Skid *skid, s32 section)
{
    SK_Packet **head = &SK_spCurrentSkidMgr_s->sectionPackets[section];
    SK_Packet *packet = skid->currentPacket;

    packet->head = head;
    if (*head) {
        packet->next = *head;
        packet->prev = (*head)->prev;
        if ((*head)->prev) {
            (*head)->prev->next = packet;
        }
        (*head)->prev = packet;
    }
    *head = packet;
    SK_vGetNewCurrentSkidPacket(skid);
}

void SK_vSetCurrentSkidPacketDataSequence(SK_Skid *skid, s32 count, Vec4 *vertices, VP_TexCoord *texCoords,
                                          VP_Color *colors)
{
    VP_DataSequence sequence;
    s32 room;
    u8 *buffer;
    SK_Packet *packet;
    VP_VUPacketMgr *mgr;

    mgr = VP_spCurrentVUPacketMgr_g;
    packet = skid->currentPacket;
    if (count < 4) {
        packet->dataSize = 0;
        return;
    }
    buffer = VP_GetBuffer(mgr, &room);
    VP_SetBuffer(mgr, packet->data, sizeof(packet->data) / 16);
    VP_SetFormat(mgr, 1, &spVUPacketFormats_g[1]);
    mgr->format->initDataSequence(&sequence);
    sequence.count = count;
    sequence.texCoords = texCoords;
    sequence.vertices = vertices;
    sequence.colors = colors;
    mgr->format->addDataSequence(&sequence);
    VP_vFlushCurrentVUData();
    packet->dataSize = (VP_GetBuffer(mgr, NULL) - packet->data) / 16;
    VP_SetBuffer(mgr, buffer, room);
}

void SK_vSetCurrentSkidPacketTexture(SK_Skid *skid, TX_TextureGroup *group, TX_Texture *texture)
{
    SK_Packet *packet = skid->currentPacket;
    s64 tex0 = TX_GetTex0(texture, group);
    s64 clamp = TX_CLAMP(texture);
    s64 miptbp1 = TX_GetMiptbp1(texture);

    s32 numStates;
    s32 maxStates;
    s32 numPending;
    DS_State *spCurrentState;

    SK_SetTexture(tex0, miptbp1, clamp);
    numStates = DS_gspCurrentDisplayState->numStates;
    spCurrentState = DS_gspCurrentDisplayState->spCurrentState;
    numPending = DS_gspCurrentDisplayState->numPending;
    maxStates = DS_gspCurrentDisplayState->maxStates;
    DS_gspCurrentDisplayState->numStates = 0;
    DS_gspCurrentDisplayState->spCurrentState = packet->states;
    DS_gspCurrentDisplayState->numPending = 0;
    DS_gspCurrentDisplayState->maxStates = 6;
    DS_vAddChangingStates();
    DS_gspCurrentDisplayState->numStates = numStates;
    DS_gspCurrentDisplayState->spCurrentState = spCurrentState;
    DS_gspCurrentDisplayState->numPending = numPending;
    DS_gspCurrentDisplayState->maxStates = maxStates;
}

void SK_vReleaseSkid(SK_Skid *skid)
{
    if (skid == skid->nextSkid) {
        SK_spCurrentSkidMgr_s->firstSkid = NULL;
    } else {
        if (skid == SK_spCurrentSkidMgr_s->firstSkid) {
            SK_spCurrentSkidMgr_s->firstSkid = skid->nextSkid;
        }
        skid->prevSkid->nextSkid = skid->nextSkid;
        skid->nextSkid->prevSkid = skid->prevSkid;
        skid->prevSkid = skid;
        skid->nextSkid = skid;
    }
    Circular_MemFreeFunc(skid);
}

SK_Skid *SK_spCreateSkid(void)
{
    SK_Skid *skid = Circular_MemAllocFunc(sizeof(SK_Skid), 2, 16);
    SK_Packet *packet;
    s32 i;

    skid->nextSkid = skid;
    skid->prevSkid = skid;
    if (SK_spCurrentSkidMgr_s->firstSkid) {
        skid->nextSkid = SK_spCurrentSkidMgr_s->firstSkid;
        skid->prevSkid = SK_spCurrentSkidMgr_s->firstSkid->prevSkid;
        if (SK_spCurrentSkidMgr_s->firstSkid->prevSkid) {
            SK_spCurrentSkidMgr_s->firstSkid->prevSkid->nextSkid = skid;
        }
        SK_spCurrentSkidMgr_s->firstSkid->prevSkid = skid;
    }
    SK_spCurrentSkidMgr_s->firstSkid = skid;
    skid->numUsed = 0;
    skid->next = 0;
    skid->first = 0;
    packet = skid->packets;
    for (i = 0; i < 30; i++) {
        Mem_set(packet, 0, sizeof(packet->states));
        packet++;
    }
    SK_vGetNewCurrentSkidPacket(skid);
    return skid;
}

void SK_vInitModule(void)
{
    s32 i;
    SK_Packet **head = SK_spCurrentSkidMgr_s->sectionPackets;

    for (i = 0; i < 251; i++) {
        *head++ = NULL;
    }
    SK_spCurrentSkidMgr_s->firstSkid = NULL;
}

void SK_vCloseModule(void)
{
}

GLOBAL(SK_SkidMgr *SK_spCurrentSkidMgr_s);
GLOBAL(u8 SK_sSkidMgr_s[0x3F0]);
