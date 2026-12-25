/*
 * This file declares the function that reads the cycle counter of the main processor.
 */

#ifndef LLTIME_H
#define LLTIME_H

#include "types.h"

static inline u32 ReadCount(void)
{
    register u32 count = 0;
#ifdef __MWERKS__
    asm {
        mfc0 count, $9
    }
#endif
    return count;
}

void TI_vInitModule(void);
void TI_vCloseModule(void);
void TI_vStartCounter(s32 counter);
s64 TI_sReadCounter(s32 counter);
void TI_vStartCountingFPS(void);
s32 TI_iGetCurrentFPS(void);
void TI_vUpdateFPSCounter(void);

#endif
