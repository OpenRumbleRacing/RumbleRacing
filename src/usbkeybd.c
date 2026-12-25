/*
 * This file is the library that reads a USB keyboard. It sends requests to the keyboard
 * driver on the I/O processor (IOP) and receives the keyboard data. The debug console uses
 * this file to get the keys that the user types.
 */

#include "types.h"
#include "sce.h"

typedef struct {
    u8    unk_00[0x24];
    void *serve;
} sceSifClientData;

static s32              sdata[8];
static sceSifClientData cdUsbKeybd;

s32  sceSifBindRpc(sceSifClientData *client, u32 number, u32 mode);
s32  sceSifCallRpc(sceSifClientData *client, u32 function, u32 mode, void *send, s32 sendSize,
                   void *receive, s32 receiveSize, void (*end)(void *), void *arg);
s32  sceSifCheckStatRpc(sceSifClientData *client);
s32  printf(const char *format, ...);

s32 sceUsbKeybdInit(void)
{
    s32 i;

    sceSifInitRpc(0);
    while (1) {
        if (sceSifBindRpc(&cdUsbKeybd, 0x80000211, 0) < 0) {
            printf("bind errr\n");
            while (1) {
            }
        }
        if (cdUsbKeybd.serve) {
            break;
        }
        i = 0x10000;
        while (i--) {
        }
    }
    return 0;
}

s32 sceUsbKeybdGetInfo(void *info)
{
    s32 result = sceSifCallRpc(&cdUsbKeybd, 1, 1, sdata, sizeof(sdata), info, sizeof(sdata), NULL, NULL);

    if (result) {
        return result;
    }
    return 0;
}

s32 sceUsbKeybdRead(s32 index, void *data)
{
    s32 result;

    sdata[0] = index;
    result = sceSifCallRpc(&cdUsbKeybd, 2, 1, sdata, sizeof(sdata), data, sizeof(sdata), NULL, NULL);
    if (result) {
        return result;
    }
    return 0;
}

s32 sceUsbKeybdSync(s32 mode)
{
    switch (mode) {
    case 0:
        if (sceSifCheckStatRpc(&cdUsbKeybd)) {
            while (sceSifCheckStatRpc(&cdUsbKeybd)) {
            }
        }
        return 0;
    case 1:
        return sceSifCheckStatRpc(&cdUsbKeybd);
    }
    return -1;
}
