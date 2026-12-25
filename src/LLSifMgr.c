/*
 * This file controls the connection between the main processor and the I/O processor (IOP) of
 * the console. At the start, it restarts the IOP and loads the driver modules for the memory
 * card, control pad, sound and USB keyboard. It also adds and removes command functions, and
 * it sends commands and data to the IOP.
 */

#include "types.h"

#include "sce.h"
#include "clib.h"

typedef struct {
    u8  header[16];
    s32 reg;
    s32 value;
} SRData;
ASSERT_SIZE(SRData, 0x18);

extern u8     cmdbuffer[0x80];
extern SRData cmdSRData;

void sceSifExitCmd(void);
s32  sceSifRebootIop(const char *image);
s32  sceSifSyncIop(void);
s32  sceSifLoadModule(const char *path, s32 argSize, const char *args);
void sceSifSetCmdBuffer(void *buffer, s32 count);
void sceSifAddCmdHandler(u32 id, void (*handler)(void *packet, void *data), void *data);
void sceSifRemoveCmdHandler(u32 id);
s32  sceSifSendCmd(u32 id, void *packet, s32 packetSize, void *src, void *dst, s32 size);
s32  isceSifSendCmd(u32 id, void *packet, s32 packetSize, void *src, void *dst, s32 size);
s32  sceSifDmaStat(s32 id);
s32  isceSifDmaStat(s32 id);

s32  SifMgr_LoadIRXModule(const char *name);

#ifdef __MWERKS__
static inline void DisableInterrupts(void)
{
    register u32 status = 0;

    do {
        asm {
            .p2align 3
            di
            sync.p
            mfc0 status, $12
        }
    } while (status & 0x10000);
}

static inline void EnableInterrupts(void)
{
    asm {
        ei
    }
}
#else
#define DisableInterrupts()
#define EnableInterrupts()
#endif

s32 SifMgr_InitModule(void)
{
    sceSifInitRpc(0);
    sceCdInit(0);
    sceCdMmode(1);
    while (!sceSifRebootIop("cdrom0:\\MODULES\\IOPRP213.IMG")) {
    }
    while (!sceSifSyncIop()) {
    }
    sceSifInitRpc(0);
    sceCdInit(0);
    sceCdMmode(1);
    sceFsReset();
    if (SifMgr_LoadIRXModule("SIO2MAN.IRX") < 0) {
        return -1;
    }
    if (SifMgr_LoadIRXModule("MCMAN.IRX") < 0) {
        return -2;
    }
    if (SifMgr_LoadIRXModule("MCSERV.IRX") < 0) {
        return -3;
    }
    if (SifMgr_LoadIRXModule("PADMAN.IRX") < 0) {
        return -4;
    }
    if (SifMgr_LoadIRXModule("LIBSD.IRX") < 0) {
        return -5;
    }
#ifndef VERSION_RELEASE
    if (SifMgr_LoadIRXModule("USBD.IRX") < 0) {
        return -6;
    }
    if (SifMgr_LoadIRXModule("USBKEYBD.IRX") < 0) {
        return -7;
    }
#endif
    DisableInterrupts();
    sceSifSetCmdBuffer(cmdbuffer, 16);
    EnableInterrupts();
    return 0;
}

void SifMgr_CloseModule(void)
{
    sceSifExitCmd();
}

#pragma inline_intrinsics on
s32 SifMgr_LoadIRXModule(const char *name)
{
    char path[100];

    strcpy(path, "cdrom0:\\MODULES\\");
    strcat(path, name);
    if (sceSifLoadModule(path, 0, NULL) < 0) {
        return -1;
    }
    return 0;
}
#pragma inline_intrinsics reset

void SifMgr_AddCmdHandler(s32 id, void (*handler)(void *packet, void *data), void *data)
{
    DisableInterrupts();
    sceSifAddCmdHandler(id, handler, data);
    EnableInterrupts();
}

void SifMgr_RemoveCmdHandler(s32 id)
{
    DisableInterrupts();
    sceSifRemoveCmdHandler(id);
    EnableInterrupts();
}

void SifMgr_SetRemoteRegister(s32 reg, s32 value, s32 inInterrupt)
{
    cmdSRData.reg = reg;
    cmdSRData.value = value;
    if (inInterrupt) {
        isceSifSendCmd(0x80000001, &cmdSRData, sizeof(cmdSRData), NULL, NULL, 0);
    } else {
        sceSifSendCmd(0x80000001, &cmdSRData, sizeof(cmdSRData), NULL, NULL, 0);
    }
}

s32 SifMgr_SendData(s32 id, void *packet, s32 packetSize, void *src, void *dst, s32 size, s32 wait, s32 inInterrupt)
{
    s32 dma;

    if (inInterrupt) {
        iFlushCache(0);
    } else {
        FlushCache(0);
    }
    if (inInterrupt) {
        dma = isceSifSendCmd(id, packet, packetSize, src, dst, size);
    } else {
        dma = sceSifSendCmd(id, packet, packetSize, src, dst, size);
    }
    if (wait) {
        if (inInterrupt) {
            while (isceSifDmaStat(dma) >= 0) {
            }
        } else {
            while (sceSifDmaStat(dma) >= 0) {
            }
        }
    }
    return dma;
}

GLOBAL(u8 cmdbuffer[0x80]);
GLOBAL(SRData cmdSRData);
