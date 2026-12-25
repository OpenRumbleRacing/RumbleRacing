/*
 * This file reads and writes the entries of the address translation table (TLB) of the main
 * processor. One function saves an entry to memory, and one function loads an entry from
 * memory. The exception module uses these functions.
 */

#include "types.h"
#include "sce.h"

typedef struct {
    u32 hi;
    u32 lo0;
    u32 lo1;
    u32 pageMask;
} TLBEntry;

STATIC void _TLBsetIndex(register s32 index)
{
#ifdef __MWERKS__
    asm {
        .set noreorder
        mtc0 index, $0
        tlbr
        nop
        nop
        nop
        nop
        .set reorder
    }
#endif
}

STATIC u32 _TLBreadEntryHI(void)
{
    register u32 value = 0;
#ifdef __MWERKS__
    asm {
        mfc0 value, $10
    }
#endif
    return value;
}

STATIC u32 _TLBreadEntryLO0(void)
{
    register u32 value = 0;
#ifdef __MWERKS__
    asm {
        mfc0 value, $2
    }
#endif
    return value;
}

STATIC u32 _TLBreadEntryLO1(void)
{
    register u32 value = 0;
#ifdef __MWERKS__
    asm {
        mfc0 value, $3
    }
#endif
    return value;
}

STATIC u32 _TLBreadPageMask(void)
{
    register u32 value = 0;
#ifdef __MWERKS__
    asm {
        mfc0 value, $5
    }
#endif
    return value;
}

STATIC void _TLBwriteEntryHi(register u32 value)
{
#ifdef __MWERKS__
    asm {
        mtc0 value, $10
    }
#endif
}

STATIC void _TLBwriteEntryLO0(register u32 value)
{
#ifdef __MWERKS__
    asm {
        mtc0 value, $2
    }
#endif
}

STATIC void _TLBwriteEntryLO1(register u32 value)
{
#ifdef __MWERKS__
    asm {
        mtc0 value, $3
    }
#endif
}

STATIC void _TLBwritePageMask(register u32 value)
{
#ifdef __MWERKS__
    asm {
        mtc0 value, $5
    }
#endif
}

STATIC void _TLBwrite(void)
{
#ifdef __MWERKS__
    asm {
        .set noreorder
        tlbwi
        nop
        nop
        nop
        nop
        .set reorder
    }
#endif
}

void TLBSave(s32 index, TLBEntry *entry)
{
    _TLBsetIndex(index);
    entry->hi = _TLBreadEntryHI();
    entry->lo0 = _TLBreadEntryLO0();
    entry->lo1 = _TLBreadEntryLO1();
    entry->pageMask = _TLBreadPageMask();
}

void TLBLoad(s32 index, TLBEntry *entry)
{
    _TLBsetIndex(index);
    _TLBwritePageMask(entry->pageMask);
    _TLBwrite();
    _TLBwriteEntryLO0(entry->lo0);
    _TLBwrite();
    _TLBwriteEntryLO1(entry->lo1);
    _TLBwrite();
    _TLBwriteEntryHi(entry->hi);
    _TLBwrite();
    iFlushCache(0);
    iFlushCache(2);
}
