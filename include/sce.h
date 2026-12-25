/*
 * This file declares the Sony library functions that the game uses for the disc drive and the
 * controllers. It also contains the data types that these functions use.
 */

#ifndef SCE_H
#define SCE_H
#include "types.h"

typedef struct {
    u32  lsn;
    u32  size;
    char name[16];
    u8   date[8];
} CdFile;
ASSERT_SIZE(CdFile, 0x20);

typedef struct {
    u8 trycount;
    u8 spindlctrl;
    u8 datapattern;
    u8 pad;
} CdReadMode;

s32  sceCdInit(s32 mode);
s32  sceCdMmode(s32 media);
s32  sceCdDiskReady(s32 mode);
s32  sceCdGetDiskType(void);
s32  sceCdGetError(void);
s32  sceCdSync(s32 mode);
s32  sceCdSearchFile(CdFile *file, const char *name);
s32  sceCdRead(u32 lsn, u32 sectors, void *buf, CdReadMode *mode);
void sceCdInitEeCB(s32 prio, void *stack, s32 stackSize);
void sceCdCallback(void (*func)(s32 reason));
void sceFsReset(void);
s32  GetThreadId(void);
s32  ChangeThreadPriority(s32 thread, s32 prio);
int  sprintf(char *dst, const char *fmt, ...);
s32  scePadInit(s32 mode);
s32  scePadEnd(void);
s32  scePadPortOpen(s32 port, s32 slot, void *dma);
s32  scePadPortClose(s32 port, s32 slot);
s32  scePadGetState(s32 port, s32 slot);
s32  scePadGetReqState(s32 port, s32 slot);
s32  scePadRead(s32 port, s32 slot, void *data);
s32  scePadInfoMode(s32 port, s32 slot, s32 term, s32 offset);
s32  scePadSetMainMode(s32 port, s32 slot, s32 offset, s32 lock);
s32  scePadInfoAct(s32 port, s32 slot, s32 act, s32 term);
s32  scePadSetActAlign(s32 port, s32 slot, u8 *align);
s32  scePadSetActDirect(s32 port, s32 slot, u8 *data);
s32  scePadInfoPressMode(s32 port, s32 slot);

typedef struct {
    u8 unk_00[0x60];
} GsLoadImage;

void sceGsSetDefLoadImage(GsLoadImage *image, s16 dbp, s16 dbw, s16 dpsm, s16 x, s16 y, s16 w, s16 h);
void sceGsExecLoadImage(GsLoadImage *image, void *src);
void FlushCache(s32 mode);
void iFlushCache(s32 mode);
s32 sceGsSyncPath(s32 mode, s32 timeout);
void sceGsResetPath(void);
void sceSifInitRpc(u32 mode);
void sceGsResetGraph(s32 a, s32 b, s32 c, s32 d);

#endif
