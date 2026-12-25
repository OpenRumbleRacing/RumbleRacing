/*
 * This file measures time with the cycle counter of the main processor. It makes a 64-bit time
 * from the 32-bit counter. It contains five counters that other modules start, read and set to
 * zero. It also calculates the number of frames for each second as an average of the last 16
 * frames.
 */

#include "types.h"
#include "lltime.h"

typedef struct {
    s64 last;
    s64 first;
    u8  running;
    u8  unk_11[7];
} TI_Counter;

typedef struct {
    s64 start;
    union {
        s64 value;
        struct {
            u32 lo;
            u32 hi;
        } half;
    } now;
    TI_Counter counters[5];
    s64 frameTimes[16];
    s32 frame;
    s32 fps;
} TI_TimeMgr;
ASSERT_SIZE(TI_TimeMgr, 0x110);

extern TI_TimeMgr *TI_sgspCurrentTimeManager;

void TI_vResetCounter(s32 counter);

void TI_vInitModule(void)
{
    s32 i;

    TI_sgspCurrentTimeManager->start = 0;
    *(u32 *)&TI_sgspCurrentTimeManager->start = ReadCount();
    TI_sgspCurrentTimeManager->now.value = TI_sgspCurrentTimeManager->start;
    for (i = 0; i < 5; i++) {
        TI_sgspCurrentTimeManager->counters[i].running = 0;
        TI_vResetCounter(i);
    }
}

void TI_vCloseModule(void)
{
}

s64 TI_sRead(void)
{
    u32 count = ReadCount();

    if (count < TI_sgspCurrentTimeManager->now.half.lo) {
        TI_sgspCurrentTimeManager->now.half.hi++;
    }
    TI_sgspCurrentTimeManager->now.half.lo = count;
    return TI_sgspCurrentTimeManager->now.value - TI_sgspCurrentTimeManager->start;
}

void TI_vStartCounter(s32 counter)
{
    TI_Counter *c = &TI_sgspCurrentTimeManager->counters[counter];

    c->last = c->last - c->first;
    TI_sRead();
    c->running = 1;
}

s64 TI_sReadCounter(s32 counter)
{
    TI_Counter *c = &TI_sgspCurrentTimeManager->counters[counter];

    return (c->running ? TI_sRead() : c->first) - c->last;
}

void TI_vResetCounter(s32 counter)
{
    s64 *c = &TI_sgspCurrentTimeManager->counters[counter].last;

    c[0] = c[1] = TI_sRead();
}

void TI_vStartCountingFPS(void)
{
    s32 i;

    TI_sgspCurrentTimeManager->frame = 0;
    for (i = 0; i < 16; i++) {
        TI_sgspCurrentTimeManager->frameTimes[i] = 0;
    }
}

s32 TI_iGetCurrentFPS(void)
{
    return TI_sgspCurrentTimeManager->fps;
}

void TI_vUpdateFPSCounter(void)
{
    s64 now;
    s32 delta;
    s32 ticks;
    s32 i;

    TI_sgspCurrentTimeManager->frame++;
    now = TI_sRead();
    i = TI_sgspCurrentTimeManager->frame & 15;
    delta = now - TI_sgspCurrentTimeManager->frameTimes[i];
    TI_sgspCurrentTimeManager->frameTimes[i] = now;
    ticks = FloatToInt(0.5f + (1.0f / 245760.0f) * (f32)(u64)delta);
    if (ticks) {
        TI_sgspCurrentTimeManager->fps = 19200 / ticks;
    } else {
        TI_sgspCurrentTimeManager->fps = 0;
    }
}

GLOBAL(TI_TimeMgr *TI_sgspCurrentTimeManager);
GLOBAL(u8 TI_gsTimeManager[0x110]);
