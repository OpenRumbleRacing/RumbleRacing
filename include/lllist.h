/*
 * This file declares the display list module. A display list keeps the graphics data of a
 * frame. Other modules use these functions to select a list, set a position in it and add data
 * to it. The file also contains the type for the time measurements of the data transfer.
 */

#ifndef LLLIST_H
#define LLLIST_H
#include "types.h"

typedef struct {
    u32 start;
    u32 end;
    u32 dmaTime;
    f32 load;
    s32 running;
    u32 waitTime;
    u32 lastSwap;
    u32 frameTime;
} DL_Timing;
ASSERT_SIZE(DL_Timing, 0x20);

extern DL_Timing gTimingOfDMAtoVIF1;

#pragma enumsalwaysint off
typedef enum {
    DL_SORTED,
    DL_FIRST,
    DL_LAST
} BYTE_ENUM DL_Position;
#pragma enumsalwaysint reset

void DL_vSetCurrentDisplayList(s32 list);
void DL_vSetDisplayListPosition(s32 position, f32 depth);
void DL_vAddDataToDisplayList(void *data, s32 count);
void DL_vCopyAndAddDataToDisplayList(void *data, s32 count);
void *DL_xpLockDisplayListBuffer(s32 size);
void DL_vUnlockAndAddDataToDisplayList(s32 size);
void DL_vInitModule(void);
void DL_vCloseModule(void);
void DL_vClearCurrentBuffer(void);
void DL_vSetCurrentBuffer(s32 index);
void DL_vSetCurrentDisplayListOffset(s32 offset);
void DL_vSetDisplayListOrdering(s32 ordering);
void DL_vDisplayAllDisplayLists(void);
void DL_vWaitForEndOfDrawing(void);

#endif
