/*
 * This file measures the processor load of the game. It records the processor time between a
 * start and an end, and it calculates the average of the last 16 samples. The particle and
 * vehicle modules read the load and decrease their effects when it is too high.
 */

#include "types.h"
#include "lltime.h"

typedef struct {
    u32 start;
    s32 index;
    u32 samples[16];
    u32 sum;
    s32 load;
} Timing;

extern Timing gCpuLoadMonitoring;

void Timing_RecordStart(void)
{
    gCpuLoadMonitoring.start = ReadCount();
}

void Timing_RecordEnd(void)
{
    u32 now = ReadCount();
    u32 elapsed;
    u32 sum;
    Timing *timing = &gCpuLoadMonitoring;

    if (timing->start < now) {
        elapsed = now - timing->start;
    } else {
        elapsed = ~(timing->start - now) + 1;
    }
    sum = timing->sum;
    sum += elapsed - timing->samples[timing->index];
    timing->sum = sum;
    timing->samples[timing->index] = elapsed;
    timing->index = (timing->index + 1) & 15;
    timing->load = gCpuLoadMonitoring.sum / 787219;
}

void Timing_InitModuleFunc(void)
{
    s32 i;

    for (i = 0; i < 16; i++) {
        gCpuLoadMonitoring.samples[i] = 0x25899C;
    }
    gCpuLoadMonitoring.sum = gCpuLoadMonitoring.samples[0] * 16;
    gCpuLoadMonitoring.index = 0;
    gCpuLoadMonitoring.load = 50;
}

GLOBAL(Timing gCpuLoadMonitoring);
