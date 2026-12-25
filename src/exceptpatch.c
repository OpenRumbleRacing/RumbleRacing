/*
 * This file installs the exception handlers of the game. It saves the original code of five
 * exception vectors and puts a jump to the new handler in each vector. It changes a TLB entry
 * for a short time, because it must write to the vector memory. A second function puts the
 * original code back. The program calls the install function when it starts.
 */

#include "types.h"
#include "sce.h"

extern s32 _exceptionInit;

extern u32 _exceptionHandler1[];
extern u32 _exceptionHandlerOld1[];
extern u32 _exceptionHandler2[];
extern u32 _exceptionHandlerOld2[];
extern u32 _exceptionHandler3[];
extern u32 _exceptionHandlerOld3[];
extern u32 _exceptionHandler4[];
extern u32 _exceptionHandlerOld4[];
extern u32 _exceptionHandler5[];
extern u32 _exceptionHandlerOld5[];

typedef struct {
    u32 entryHi;
    u32 entryLo0;
    u32 entryLo1;
    u32 pageMask;
} __attribute__((aligned(16))) TLBEntry;

#define TLB_INDEX 10
#define VECTORS   0x0C000000

s32  TLBSave(s32 index, TLBEntry *entry);
s32  TLBLoad(s32 index, TLBEntry *entry);

#ifdef __MWERKS__
static inline void DisableInterrupts(void)
{
    register u32 status;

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

STATIC void _TLBhijack(s32 index)
{
    TLBEntry entry = { VECTORS, 0x1F, 0x101F, 0x7E000 };

    TLBLoad(index, &entry);
}

STATIC void _patchException(u32 *vector, u32 *handler, u32 *old)
{
    s32 i;
    u32 *from = vector;

    for (i = 0; i < 32; i++) {
        *old++ = *from++;
    }
    vector[0] = 0x08000000 | ((u32)handler & 0x0FFFFFFF) >> 2;
    vector[1] = 0;
}

STATIC void _restoreException(u32 *vector, u32 *handler, u32 *old)
{
    s32 i;

    for (i = 0; i < 32; i++) {
        *vector++ = *old++;
    }
}

void ExceptionPatch(void)
{
    TLBEntry entry;

    if (!_exceptionInit) {
        DisableInterrupts();
        iFlushCache(0);
        iFlushCache(2);
        TLBSave(TLB_INDEX, &entry);
        _TLBhijack(TLB_INDEX);
        _patchException((u32 *)VECTORS, _exceptionHandler1, _exceptionHandlerOld1);
        _patchException((u32 *)(VECTORS | 0x80), _exceptionHandler2, _exceptionHandlerOld2);
        _patchException((u32 *)(VECTORS | 0x100), _exceptionHandler3, _exceptionHandlerOld3);
        _patchException((u32 *)(VECTORS | 0x180), _exceptionHandler4, _exceptionHandlerOld4);
        _patchException((u32 *)(VECTORS | 0x200), _exceptionHandler5, _exceptionHandlerOld5);
        iFlushCache(0);
        iFlushCache(2);
        TLBLoad(TLB_INDEX, &entry);
        EnableInterrupts();
        _exceptionInit = 1;
    }
}

void ExceptionRemove(void)
{
    TLBEntry entry;

    if (_exceptionInit) {
        DisableInterrupts();
        iFlushCache(0);
        iFlushCache(2);
        TLBSave(TLB_INDEX, &entry);
        _TLBhijack(TLB_INDEX);
        _restoreException((u32 *)VECTORS, _exceptionHandler1, _exceptionHandlerOld1);
        _restoreException((u32 *)(VECTORS | 0x80), _exceptionHandler2, _exceptionHandlerOld2);
        _restoreException((u32 *)(VECTORS | 0x100), _exceptionHandler3, _exceptionHandlerOld3);
        _restoreException((u32 *)(VECTORS | 0x180), _exceptionHandler4, _exceptionHandlerOld4);
        _restoreException((u32 *)(VECTORS | 0x200), _exceptionHandler5, _exceptionHandlerOld5);
        iFlushCache(0);
        iFlushCache(2);
        TLBLoad(TLB_INDEX, &entry);
        EnableInterrupts();
        _exceptionInit = 0;
    }
}

GLOBAL(s32 _exceptionInit);
