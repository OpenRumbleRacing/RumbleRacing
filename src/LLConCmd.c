/*
 * This file contains the commands of the debug console. The commands show the frame rate,
 * the polygon and object counts, the free memory, and the time of the CPU and the DMA. Other
 * commands write memory to the log, calculate a checksum, or hide parts of the picture. The
 * file registers each command with the console and connects some commands to buttons and
 * keys. Other modules add their packet and object counts to the data in this file.
 */

#include "types.h"
#include "llcon.h"
#include "lllist.h"
#include "ucirc.h"
#include "utrkinfo.h"
#include "uviewprt.h"
#include "ucamera.h"
#include "vu0.h"
#include "ulighttrail.h"
#include "clib.h"
#include "lltime.h"
#include "ukernel.h"

typedef struct {
    u8  on;
    s32 counts[6];
} CO_PacketCounts;

typedef struct {
    u8  on;
    s32 counts[3][3];
} CO_ObjectCounts;

typedef struct {
    u8  mode;
    s32 dropCount;
    u32 dropCpu;
    u32 dropDma;
} CO_VU1Data;

typedef struct {
    u8              fps;
    u8              polyInfo;
    u8              polyCount;
    CO_PacketCounts packets;
    CO_ObjectCounts objects;
    CO_VU1Data      vu1;
} CO_GenericData;
ASSERT_SIZE(CO_GenericData, 0x58);

#define CONSOLE_DATA ((CO_GenericData *)CO_spCurrentConsoleMgr)
#define CONSOLE_LEFT (1.0f - 0.95f)

#define COUNTS_PER_MICROSECOND 294.912f

extern f32               gCollectData[12];
extern s32               gPrimitiveCounters[8];
extern s32               gSequenceCounters[8];
extern u8                VA_gsVMemoryMgr[0x414];
extern u8                VA_gspZMemoryMgr[2][0x414];

s32 gDisplayMask = -1;

int   sprintf(char *out, const char *fmt, ...);
u64   strtoul(const char *string, char **rest, s32 base);
s32   ActStat_GetActorNumber(void);
u8    Circular_GetFragmentationState(void);
void *Fill(s32 *total);
void  Release(void *blocks);
s32   VA_iMemoryMgrGetAvailableMemory(void *mgr, s32 *biggest);

STATIC void CO_vPOLYINFOCommandManage(void *data)
{
    char text[0x80];
    Camera *camera;
    TrkPoly *poly;

    if (*(u8 *)data) {
        sprintf(text, "SEG:--- CRV:---- FLG:----");
        camera = VM_gspCurrentViewportMgr->viewports[0].camera;
        if (camera) {
            poly = camera->terrain;
            if (poly) {
                sprintf(text, "SEG:%03d CRV:%04d FLG:%04x X:%.2f Z:%.2f",
                    poly->section, poly->segment, poly->flags, camera->world.row[3].x, camera->world.row[3].z);
            }
        }
        {
            f32 x = CONSOLE_LEFT;

            CO_vAddStringAndFrameToDisplayList(text, x, 0.23f, 1);
        }
    }
}

STATIC u8 CO_boPOLYINFOCommandCall(s32 count, char **params, void *data)
{
    *(u8 *)data = *(u8 *)data ? 0 : 1;
    return 1;
}

STATIC void CO_vFPSCommandManage(void *data)
{
    char text[0x80];

    TI_vUpdateFPSCounter();
    if (*(u8 *)data) {
        sprintf(text, "FPS:%02d", TI_iGetCurrentFPS());
        CO_vAddStringAndFrameToDisplayList(text, CONSOLE_LEFT, 0.05f, 1);
    }
}

STATIC u8 CO_boFPSCommandCall(s32 count, char **params, void *data)
{
    *(u8 *)data = *(u8 *)data ? 0 : 1;
    return 1;
}

STATIC void CO_vPOLYCNTCommandManage(void *data)
{
    char text[0x80];
    s32 i;
    s32 primitives;
    s32 sequences;

    if (*(u8 *)data) {
        sequences = 0;
        primitives = 0;
        for (i = 0; i < 8; i++) {
            primitives += gPrimitiveCounters[i];
            sequences += gSequenceCounters[i];
        }
        sprintf(text, "POLY:%06d SEQ:%06d AVR:%02d", primitives, sequences, sequences ? primitives / sequences : 0);
        CO_vAddStringAndFrameToDisplayList(text, 0.18f, 0.05f, 1);
    }
}

STATIC u8 CO_boPOLYCNTCommandCall(s32 count, char **params, void *data)
{
    *(u8 *)data = *(u8 *)data ? 0 : 1;
    return 1;
}

STATIC void CO_vVURCNTCommandManage(void *data)
{
    char text[0x80];
    CO_PacketCounts *packets = data;

    if (packets->on) {
        sprintf(text, "TRI:%04d PART:%04d RECT:%04d CYL:%04d", packets->counts[1] + packets->counts[2],
            packets->counts[3], packets->counts[4], packets->counts[5]);
        CO_vAddStringAndFrameToDisplayList(text, CONSOLE_LEFT, 0.25f, 1);
    }
}

STATIC u8 CO_boVURCNTCommandCall(s32 count, char **params, void *data)
{
    *(u8 *)data = *(u8 *)data ? 0 : 1;
    return 1;
}

STATIC void CO_vOBJCNTCommandManage(void *data)
{
    char text[0x80];
    s32 actors;
    s32 staticActors;
    CO_ObjectCounts *objects = data;

    if (objects->on) {
        actors = Kernel_GetActorNumber();
        staticActors = ActStat_GetActorNumber();

        sprintf(text, "SNCT:%02d,%02d,%02d  PNCT:%02d,%02d,%02d  ONCT:%02d,%02d,%02d  A:%03d  SA:%03d",
            objects->counts[0][0], objects->counts[0][1], objects->counts[0][2],
            objects->counts[1][0], objects->counts[1][1], objects->counts[1][2],
            objects->counts[2][0], objects->counts[2][1], objects->counts[2][2],
            actors, staticActors);
        {
            f32 x = CONSOLE_LEFT;

            CO_vAddStringAndFrameToDisplayList(text, x, 1.0f - 0.65f, 1);
        }
    }
}

STATIC u8 CO_boOBJCNTCommandCall(s32 count, char **params, void *data)
{
    *(u8 *)data = *(u8 *)data ? 0 : 1;
    return 1;
}

STATIC void CO_boVU1CommandManage(void *data)
{
    char text[0x80];
    char drop[0x80];
    CO_VU1Data *vu1 = data;
    s32 total;
    s32 a, b, c, d;
    u32 dmaTime;
    u32 dma;
    u32 cpu;

    if (vu1->mode) {
        a = FloatToInt(gCollectData[0]);
        b = FloatToInt(gCollectData[1]);
        c = FloatToInt(gCollectData[2]);
        d = FloatToInt(gCollectData[3]);
        sprintf(text, "PL:%06d PLC:%06d LL:%06d LLC:%06d", a, b, c, d);
        total = a + b + c + d;
        if (vu1->mode == 2) {
            CO_vAddStringAndFrameToDisplayList(text, CONSOLE_LEFT, 0.11f, 1);
        }
        a = FloatToInt(gCollectData[4]);
        b = FloatToInt(gCollectData[5]);
        c = FloatToInt(gCollectData[6]);
        d = FloatToInt(gCollectData[7]);
        sprintf(text, "EM:%06d FG:%06d PT:%06d SL:%06d", a, b, c, d);
        total += a + b + c + d;
        if (vu1->mode == 2) {
            {
                f32 x = CONSOLE_LEFT;
                f32 y = 0.17f;

                CO_vAddStringAndFrameToDisplayList(text, x, y, 1);
            }
        }
        a = FloatToInt(gCollectData[8]);
        b = FloatToInt(gCollectData[9]);
        c = FloatToInt(gCollectData[10]);
        d = FloatToInt(gCollectData[11]);
        sprintf(text, "PA:%06d FR:%06d ?\?:%06d ?\?:%06d TOT:%06d", a, b, c, d, total + (a + b + c + d));
        if (vu1->mode == 2) {
            CO_vAddStringAndFrameToDisplayList(text, CONSOLE_LEFT, 0.22999999f, 1);
        }
        dmaTime = gTimingOfDMAtoVIF1.dmaTime;
        dma = FloatToInt(0.5f + dmaTime / COUNTS_PER_MICROSECOND);
        cpu = FloatToInt(0.5f + (gTimingOfDMAtoVIF1.frameTime > gTimingOfDMAtoVIF1.waitTime
            ? gTimingOfDMAtoVIF1.frameTime - gTimingOfDMAtoVIF1.waitTime
            : ~(gTimingOfDMAtoVIF1.waitTime - gTimingOfDMAtoVIF1.frameTime) + 1) / COUNTS_PER_MICROSECOND);
        if (cpu > 16600 || dma > 16600) {
            vu1->dropCount = 180;
            vu1->dropCpu = cpu;
            vu1->dropDma = dma;
        }
        if (vu1->dropCount) {
            vu1->dropCount--;
            sprintf(drop, "Drop %05d/%05d", vu1->dropCpu, vu1->dropDma);
        } else {
            drop[0] = '\0';
        }
        sprintf(text, "Cpu:%05d, Dma:%05d, Vert:%03d %s", cpu, dma,
            total ? (dmaTime + (total >> 1)) / total : 0, drop);
        CO_vAddStringAndFrameToDisplayList(text, CONSOLE_LEFT, 0.29f, 1);
    }
}

STATIC u8 CO_boVU1CommandCall(s32 count, char **params, void *data)
{
    *(u8 *)data = *(u8 *)data == 2 ? 0 : *(u8 *)data + 1;
    return 1;
}

#pragma inline_intrinsics on
STATIC u8 CO_boMEMCommandCall(s32 count, char **params, void *data)
{
    char text[0x80];
    char fragmentation[0x80];
    s32 biggest;
    s32 total;
    s32 freeMem = Circular_ComputeTotalFreeMem();
    s32 available;

    switch (Circular_GetFragmentationState()) {
    case 0:
        strcpy(fragmentation, "OK");
        break;
    case 1:
        strcpy(fragmentation, "75%");
        break;
    }
    sprintf(text, "MEM  :%06d Kb (Frag:%s)", freeMem / 1024, fragmentation);
    CO_vSendStringToConsole(text, CO_LINE_MESSAGE);
    Release(Fill(&total));
    sprintf(text, "DRAM  :%06d Kb", total / 1024);
    CO_vSendStringToConsole(text, CO_LINE_MESSAGE);
    available = VA_iMemoryMgrGetAvailableMemory(VA_gsVMemoryMgr, &biggest);
    sprintf(text, "VRAM :%05d(Biggest:%05d)", available, biggest);
    CO_vSendStringToConsole(text, CO_LINE_MESSAGE);
    available = VA_iMemoryMgrGetAvailableMemory(VA_gspZMemoryMgr[0], &biggest);
    sprintf(text, "LOWZ :%05d(Biggest:%05d)", available, biggest);
    CO_vSendStringToConsole(text, CO_LINE_MESSAGE);
    available = VA_iMemoryMgrGetAvailableMemory(VA_gspZMemoryMgr[1], &biggest);
    sprintf(text, "HIGHZ:%05d(Biggest:%05d)", available, biggest);
    CO_vSendStringToConsole(text, CO_LINE_MESSAGE);
    return 1;
}
#pragma inline_intrinsics reset

STATIC u8 CO_boTRAILSCommandCall(s32 count, char **params, void *data)
{
    char text[0x80];

    sprintf(text, "TRAILS USED: %d of %d", LT_spCurrentLightTrailMgr_g->numTrails, LT_MAX_TRAILS);
    CO_vSendStringToConsole(text, CO_LINE_MESSAGE);
    return 1;
}

STATIC u8 CO_boDUMPCommandCall(s32 count, char **params, void *data)
{
    char *rest;
    u32 size;
    u32 address;
    u32 start;
    u32 end;

    if (count != 2) {
        CO_vSendStringToConsole("Syntax Error. DUMP 0xAddress 0xSize", CO_LINE_MESSAGE);
        return 0;
    }
    start = strtoul(params[0], &rest, 0);
    size = strtoul(params[1], &rest, 0);
    CO_vSendStringToConsole("DUMP in progress", CO_LINE_MESSAGE);
    DL_vWaitForEndOfDrawing();
    printf("Dumping memory to log file\n");
    end = start + size;
    printf("From %08X to %08X, size is %08X\n", start, end, size);
    for (address = start & ~0xF; address < end; address++) {
        if ((address & 0xF) == 0) {
            printf("\n%08X: ", address);
        }
        if (address >= start) {
            printf("%02X", *(u8 *)address);
        } else {
            printf("  ");
        }
        if ((address & 3) == 3) {
            printf(" ");
        }
        if ((address & 7) == 7) {
            printf(" ");
        }
    }
    printf("\n");
    return 1;
}

STATIC u8 CO_boDISPCommandCall(s32 count, char **params, void *data)
{
    s32 bit;
    s32 hide;

    if (count != 2) {
error:
        CO_vSendStringToConsole("Syntax Error. DISP PAN/SEG/OBJ/SFX/SUN/GLO/ALL] 0/1", CO_LINE_MESSAGE);
        return 0;
    }
    hide = strcasecmp(params[1], "0") == 0;
    if (strcasecmp(params[0], "PAN") == 0) {
        bit = 0;
    } else if (strcasecmp(params[0], "SEG") == 0) {
        bit = 1;
    } else if (strcasecmp(params[0], "OBJ") == 0) {
        bit = 2;
    } else if (strcasecmp(params[0], "SFX") == 0) {
        bit = 3;
    } else if (strcasecmp(params[0], "SUN") == 0) {
        bit = 4;
    } else if (strcasecmp(params[0], "GLO") == 0) {
        bit = 5;
    } else if (strcasecmp(params[0], "ALL") == 0) {
        if (hide) {
            gDisplayMask = 0;
        } else {
            gDisplayMask = -1;
        }
        return 1;
    } else {
        goto error;
    }
    if (hide) {
        gDisplayMask &= ~(1 << bit);
    } else {
        gDisplayMask |= 1 << bit;
    }
    return 1;
}

STATIC u8 CO_boChkSumCommandCall(s32 count, char **params, void *data)
{
    char *rest;
    char text[0x40];
    u32 address;
    u32 size;
    u32 end;
    u32 sum;

    if (count != 2) {
        CO_vSendStringToConsole("Syntax Error. CHKSUM 0xAddress 0xSize", CO_LINE_MESSAGE);
        return 0;
    }
    address = strtoul(params[0], &rest, 0);
    size = strtoul(params[1], &rest, 0);
    DL_vWaitForEndOfDrawing();
    printf("Computing memory checksum\n");
    end = address + size;
    printf("From %08X to %08X, size is %08X\n", address, end, size);
    sum = 0;
    while (address < end) {
        sum ^= *(u8 *)address;
        address++;
        sum = (sum << 9) | (sum >> 23);
    }
    sprintf(text, "Check sum is %08X", sum);
    CO_vSendStringToConsole(text, CO_LINE_MESSAGE);
    printf("%s\n", text);
    return 1;
}

void CO_vRegisterGenericButtons(void)
{
    CO_vRegisterButton(CO_DEVICE_PAD, 0x20, "FPS\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x5C, "AUDIOP\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x19, "FPS\n");
    CO_vRegisterButton(CO_DEVICE_PAD, 0x10, "POLYCNT\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x18, "POLYCNT\n");
    CO_vRegisterButton(CO_DEVICE_PAD, 0x80, "MEM\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x17, "MEM\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x16, "VU1\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x15, "POLYINFO\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x14, "OBJCNT\n");
}

void CO_vRegisterGenericCommands(CO_GenericData *data)
{
    data->fps = 0;
    TI_vStartCountingFPS();
    CO_vRegisterCommand("FPS", CO_boFPSCommandCall, CO_vFPSCommandManage, &data->fps);
    data->polyInfo = 0;
    CO_vRegisterCommand("POLYINFO", CO_boPOLYINFOCommandCall, CO_vPOLYINFOCommandManage, &data->polyInfo);
    data->polyCount = 0;
    CO_vRegisterCommand("POLYCNT", CO_boPOLYCNTCommandCall, CO_vPOLYCNTCommandManage, &data->polyCount);
    data->packets.on = 0;
    CO_vRegisterCommand("VURCNT", CO_boVURCNTCommandCall, CO_vVURCNTCommandManage, &data->packets);
    data->objects.on = 0;
    CO_vRegisterCommand("OBJCNT", CO_boOBJCNTCommandCall, CO_vOBJCNTCommandManage, &data->objects);
    CO_vRegisterCommand("MEM", CO_boMEMCommandCall, NULL, NULL);
    CO_vRegisterCommand("TRAILS", CO_boTRAILSCommandCall, NULL, NULL);
    CO_vRegisterCommand("DUMP", CO_boDUMPCommandCall, NULL, NULL);
    CO_vRegisterCommand("CHKSUM", CO_boChkSumCommandCall, NULL, NULL);
    CO_vRegisterCommand("DISP", CO_boDISPCommandCall, NULL, NULL);
    data->vu1.mode = 0;
    data->vu1.dropCount = 0;
    CO_vRegisterCommand("VU1", CO_boVU1CommandCall, CO_boVU1CommandManage, &data->vu1);
}

void CO_vClearCommandDataVURCNT(void)
{
    s32 i;

    for (i = 0; i < 6; i++) {
        CONSOLE_DATA->packets.counts[i] = 0;
    }
}

void CO_vAddCommandDataVURCNT(u8 kind, s32 count)
{
    CO_PacketCounts *packets = &CONSOLE_DATA->packets;

    packets->counts[kind] += count;
}

void CO_vClearCommandDataOBJCNT(void)
{
    s32 i;
    s32 j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            CONSOLE_DATA->objects.counts[i][j] = 0;
        }
    }
}

void CO_vIncrementCommandDataOBJCNT(u8 row, u8 column)
{
    CO_ObjectCounts *objects = &CONSOLE_DATA->objects;

    objects->counts[row][column]++;
}
