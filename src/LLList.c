/*
 * This file makes the display lists that the game sends to VU1. A display list is a chain of
 * DMA tags. The file adds data at the start of a list, at the end, or at a position that
 * agrees with the depth. It keeps two sets of lists: the game writes one set while the
 * hardware draws the other set. The file also copies temporary data to a buffer, starts the
 * DMA transfer, and measures the time of the transfer.
 */

#include "lllist.h"
#include "ps2hw.h"
#include "ucirc.h"
#include "lltime.h"
#include "sce.h"

typedef struct {
    u64 tag;
    u64 vif;
} __attribute__((aligned(16))) DL_Tag;

typedef struct {
    DL_Tag ref;
    DL_Tag next;
} DL_Entry;

typedef struct {
    DL_Tag *tag;
    s32 used;
} DL_Place;

#ifdef VERSION_RELEASE
#define UNCACHED_ACCELERATED 0x30000000
#endif
#define DL_NUM_LINKS 0x3FE
#define DL_NO_LINK   (-1)

typedef struct {
    DL_Entry entries[5000];
    DL_Tag links[DL_NUM_LINKS + 2];
    DL_Tag end;
    s32 ordering;
    DL_Tag **currentTag;
    s32 *currentUsed;
    DL_Place sorted;
    DL_Place first;
    DL_Place last;
    f32 nearZ;
    f32 farZ;
    s32 minLink;
    s32 maxLink;
    DL_Entry *write;
    u8 unk_2B148[8];
} DL_List;
ASSERT_SIZE(DL_List, 0x2B150);

#define DL_ADDRESS(p)  ((u64)(u32)(p) << 32)
#define DL_TAG_NEXT(p) (DL_ADDRESS(p) | 0x20000000)
#define DL_TAG_CALL(p) (DL_ADDRESS(p) | 0x50000000)
#define DL_TAG_RET     0x60000000
#define DL_TAG_END     0x70000000

#define DL_LINK1_OFFSET (5000 * sizeof(DL_Entry) + sizeof(DL_Tag))

#define DL_SET_TAG(t, value) \
    ZERO_QUAD(t); \
    (t).tag = value

static inline void EnableInterrupts(void)
{
#ifdef __MWERKS__
    asm {
        .set noreorder
        sync
        ei
        .set reorder
    }
#endif
}

typedef struct {
    DL_List *lists;
    DL_Tag *calls;
    DL_List *currentList;
    s32 current;
    s32 offset;
    s32 bufferIndex;
    u32 copyBuffers;
    u32 copyBuffer;
    s32 copyCount;
    DL_Position position;
    u8 unk_25[3];
    f32 depth;
} DL_DisplayListMgr;

#ifdef __MWERKS__
static inline void DL_StoreRef(void *tag, void *data, s32 count)
{
    asm {
        .set noreorder
        pextlw $8, data, count
        pcpyld $8, $0, $8
        lui $9, 0x3000
        or $8, $8, $9
        sq $8, 0(tag)
        .set reorder
    }
}

static inline void DL_StoreNext(void *tag, void *next)
{
    asm {
        .set noreorder
        pand $8, $0, $0
        dsll32 $8, next, 0
        lui $9, 0x2000
        or $8, $8, $9
        sq $8, 0(tag)
        .set reorder
    }
}
#else
static inline void DL_StoreRef(DL_Tag *tag, void *data, s32 count)
{
    tag->tag = DL_ADDRESS(data) | 0x30000000 | count;
    tag->vif = 0;
}

static inline void DL_StoreNext(DL_Tag *tag, void *next)
{
    tag->tag = DL_TAG_NEXT(next);
    tag->vif = 0;
}
#endif

extern DL_DisplayListMgr *DL_sgspCurrentDisplayListMgr;

void DL_vUpdateDisplayListPosition(void);
void *DL_vpAddDataToCurrentCopyBuffer(void *data, s32 count);

extern s32 gDMAVIF1_HandlerID;

void DL_vClearAllDisplayLists(void);
void DL_vClearAndSetCurrentCopyBuffer(void);
s32 DisableDmac(s32 channel);
s32 AddDmacHandler(s32 channel, s32 (*handler)(s32 channel), s32 next);
s32 EnableDmac(s32 channel);
void *Mem_cpy(void *dst, void *src, u32 size);
void DL_vClearDisplayList(DL_List *list);
s32 RemoveDmacHandler(s32 channel, s32 id);

STATIC void DL_vManageDisplayListFirstAndLastEntry(DL_List *list)
{
    DL_Tag *sorted;

    if (list->minLink == DL_NO_LINK) {
        DL_SET_TAG(list->links[1], DL_TAG_NEXT(&list->links[DL_NUM_LINKS + 1]));
    } else {
        if (list->minLink != 1) {
            DL_SET_TAG(list->links[1], DL_TAG_NEXT(&list->links[list->minLink]));
        }
        if (list->maxLink + 1 != DL_NUM_LINKS + 1) {
            sorted = (DL_Tag *)((u32)list + DL_LINK1_OFFSET);
            ZERO_QUAD(sorted[list->maxLink]);
            list->links[list->maxLink + 1].tag = DL_TAG_NEXT(&list->links[DL_NUM_LINKS + 1]);
        }
    }
}

STATIC void DL_vManageFirstAndLastEntryInAllLists(void)
{
    s32 i;
    DL_List *list = &DL_sgspCurrentDisplayListMgr->lists[DL_sgspCurrentDisplayListMgr->bufferIndex * 4];

    for (i = 0; i < 4; i++) {
        DL_vManageDisplayListFirstAndLastEntry(list++);
    }
}

STATIC void DL_vUpdateDisplayListPosition(void)
{
    DL_DisplayListMgr *mgr = DL_sgspCurrentDisplayListMgr;
    DL_List *list = mgr->currentList;
    s32 link;
    f32 b, a, one, bias, range, middle, nearZ, farZ, c;

    switch (mgr->position) {
    case DL_SORTED:
        switch (list->ordering) {
        case 0:
            link = DL_NUM_LINKS - 1;
            break;
        case 1:
            link = FloatToInt(1022.0f * ((mgr->depth - list->nearZ) / (list->farZ - list->nearZ)));
            break;
        case 2:
            link = FloatToInt(1022.0f * ((list->farZ - mgr->depth) / (list->farZ - list->nearZ)));
            break;
        case 3:
            break;
        case 4:
            farZ = list->farZ;
            nearZ = list->nearZ;
            middle = (farZ + nearZ) / 2.0f;
            range = farZ - nearZ;
            bias = 0.51f;
            one = 1.0f;
            a = one / (bias + (mgr->depth - middle) / range);
            b = one / (bias + (nearZ - middle) / range);
            c = one / (bias + (farZ - middle) / range);
            link = DL_NUM_LINKS - 1 - FloatToInt(1021.0f * ((a - b) / (c - b)));
            break;
        }
        if (link < 0) {
            link = 0;
        }
        if (link >= DL_NUM_LINKS) {
            link = DL_NUM_LINKS - 1;
        }
        link++;
        if (list->minLink == DL_NO_LINK || list->minLink > link) {
            list->minLink = link;
        }
        if (list->maxLink == DL_NO_LINK || list->maxLink < link) {
            list->maxLink = link;
        }
        list->sorted.tag = &list->links[link];
        list->sorted.used = 0;
        list->currentTag = &list->sorted.tag;
        list->currentUsed = &list->sorted.used;
        break;
    case DL_FIRST:
        list->currentTag = &list->first.tag;
        list->currentUsed = &list->first.used;
        break;
    case DL_LAST:
        list->currentTag = &list->last.tag;
        list->currentUsed = &list->last.used;
        break;
    }
}

STATIC s32 DL_HandlerEndDma(s32 channel)
{
    u32 now;

    if (gTimingOfDMAtoVIF1.running) {
        now = ReadCount();
        gTimingOfDMAtoVIF1.dmaTime = gTimingOfDMAtoVIF1.start < now ? now - gTimingOfDMAtoVIF1.start
                                                                    : ~(gTimingOfDMAtoVIF1.start - now) + 1;
        gTimingOfDMAtoVIF1.end = now;
        gTimingOfDMAtoVIF1.running = 0;
    }
    EnableInterrupts();
    return 0;
}

void DL_vInitModule(void)
{
    s32 j;
    s32 i;
    DL_List *list;

    DL_sgspCurrentDisplayListMgr->lists =
        Circular_MemAllocFunc(8 * sizeof(DL_List) + 10 * sizeof(DL_Tag) + 2 * 1280000, 2, 16);
    DL_sgspCurrentDisplayListMgr->calls = (DL_Tag *)&DL_sgspCurrentDisplayListMgr->lists[8];
    DL_sgspCurrentDisplayListMgr->copyBuffers = (u32)&DL_sgspCurrentDisplayListMgr->calls[10];
    list = DL_sgspCurrentDisplayListMgr->lists;
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 4; j++) {
            DL_SET_TAG(DL_sgspCurrentDisplayListMgr->calls[i * 5 + j], DL_TAG_CALL(&list->links[0]));
            DL_SET_TAG(list->end, DL_TAG_RET);
            list->minLink = 1;
            list->maxLink = DL_NUM_LINKS;
            list->ordering = 0;
            list->nearZ = -10.0f;
            list->farZ = 2048.0f;
            list++;
        }
        DL_SET_TAG((&DL_sgspCurrentDisplayListMgr->calls[i * 5])[4], DL_TAG_END);
    }
    DL_sgspCurrentDisplayListMgr->current = 0;
    DL_sgspCurrentDisplayListMgr->offset = 0;
    DL_vSetCurrentBuffer(0);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    gDMAVIF1_HandlerID = AddDmacHandler(1, DL_HandlerEndDma, 0);
    if (gDMAVIF1_HandlerID != -1) {
        EnableDmac(1);
    }
    gTimingOfDMAtoVIF1.start = 0;
    gTimingOfDMAtoVIF1.end = 0;
    gTimingOfDMAtoVIF1.dmaTime = 0;
    gTimingOfDMAtoVIF1.running = 0;
    gTimingOfDMAtoVIF1.load = 0.0f;
}

void DL_vCloseModule(void)
{
    if (gDMAVIF1_HandlerID >= 0) {
        DisableDmac(1);
        RemoveDmacHandler(1, gDMAVIF1_HandlerID);
    }
    Circular_MemFreeFunc(DL_sgspCurrentDisplayListMgr->lists);
}

void DL_vClearCurrentBuffer(void)
{
    DL_vClearAllDisplayLists();
    DL_vSetCurrentDisplayList(DL_sgspCurrentDisplayListMgr->current);
    DL_vClearAndSetCurrentCopyBuffer();
    DL_vUpdateDisplayListPosition();
}

void DL_vSetCurrentBuffer(s32 index)
{
    DL_sgspCurrentDisplayListMgr->bufferIndex = index;
    DL_vClearCurrentBuffer();
}

void DL_vSetCurrentDisplayList(s32 list)
{
    DL_sgspCurrentDisplayListMgr->current = list;
    DL_sgspCurrentDisplayListMgr->currentList =
        &DL_sgspCurrentDisplayListMgr->lists[DL_sgspCurrentDisplayListMgr->offset + (list + DL_sgspCurrentDisplayListMgr->bufferIndex * 4)];
}

void DL_vSetCurrentDisplayListOffset(s32 offset)
{
    DL_sgspCurrentDisplayListMgr->offset = offset;
    DL_vSetCurrentDisplayList(DL_sgspCurrentDisplayListMgr->current);
}

void DL_vSetDisplayListOrdering(s32 ordering)
{
    s32 i;

    for (i = 0; i < 2; i++) {
#ifdef VERSION_RELEASE
        DL_sgspCurrentDisplayListMgr->lists[DL_sgspCurrentDisplayListMgr->offset + (DL_sgspCurrentDisplayListMgr->current + i * 4)].ordering = ordering;
#else
        /*
         * FIXED BUG (prototype only): The prototype does not add the list offset of the current viewport. The lists
         * of the second viewport thus keep ordering 0, and the game does not sort their polygons by depth. In a race
         * with two players, transparent polygons of the second player can be drawn in the wrong order. The release
         * adds the offset.
         */
        DL_sgspCurrentDisplayListMgr->lists[DL_sgspCurrentDisplayListMgr->current + i * 4].ordering = ordering;
#endif
    }
}

void DL_vSetDisplayListPosition(s32 position, f32 depth)
{
    DL_sgspCurrentDisplayListMgr->position = position;
    DL_sgspCurrentDisplayListMgr->depth = depth;
    DL_vUpdateDisplayListPosition();
}

void DL_vAddDataToDisplayList(void *data, s32 count)
{
    DL_List *list = DL_sgspCurrentDisplayListMgr->currentList;
    DL_Entry *entry = list->write++;
    DL_Tag *previous;

    DL_StoreRef(&entry->ref, data, count);
    previous = *list->currentTag;
    if (*list->currentUsed == 1) {
        previous++;
    }
    *(u128 *)&entry->next = *(u128 *)previous;
    DL_StoreNext(previous, entry);
    *list->currentTag = &entry->ref;
    *list->currentUsed = 1;
}

void DL_vCopyAndAddDataToDisplayList(void *data, s32 count)
{
    DL_vAddDataToDisplayList(DL_vpAddDataToCurrentCopyBuffer(data, count), count);
}

void DL_vDisplayAllDisplayLists(void)
{
    DL_vManageFirstAndLastEntryInAllLists();
    FlushCache(0);
    gTimingOfDMAtoVIF1.running = 1;
    gTimingOfDMAtoVIF1.start = ReadCount();
    D1_QWC = 0;
    D1_TADR = (u32)&DL_sgspCurrentDisplayListMgr->calls[DL_sgspCurrentDisplayListMgr->bufferIndex * 5];
    D_STAT = D_STAT_VIF1;
    D1_CHCR = CHCR_STR | CHCR_CHAIN | CHCR_DIR;
}

void DL_vClearAllDisplayLists(void)
{
    s32 i;
    DL_List *list = &DL_sgspCurrentDisplayListMgr->lists[DL_sgspCurrentDisplayListMgr->bufferIndex * 4];

    for (i = 0; i < 4; i++) {
        DL_vClearDisplayList(list++);
    }
}

void DL_vWaitForEndOfDrawing(void)
{
    sceGsSyncPath(0, 0);
}

void DL_vClearDisplayList(DL_List *list)
{
    s32 last;
    DL_Tag *tag;
    s32 i;

    list->write = list->entries;
    i = list->minLink;
    if (i == DL_NO_LINK) {
        i = 0;
        last = -1;
    } else {
        last = list->maxLink;
        if (last != DL_NUM_LINKS) {
            last++;
        }
    }
    DL_SET_TAG(list->links[0], DL_TAG_NEXT(&list->links[1]));
    /*
     * PROBABLE BUG (release and prototype): This does not reset link 1 when the first used link was larger than 1.
     * Link 1 then still has the jump that DL_vManageDisplayListFirstAndLastEntry wrote. If the next frame in this
     * buffer puts data in link 1, the old jump stays in the chain. The hardware then does not draw the data in the
     * links that the jump skips, for one frame.
     */
    for (tag = &list->links[i]; i <= last; i++) {
        DL_SET_TAG(*tag, DL_TAG_NEXT(tag + 1));
        tag++;
    }
    DL_SET_TAG(list->links[DL_NUM_LINKS + 1], DL_TAG_NEXT(&list->end));
    list->minLink = DL_NO_LINK;
    list->maxLink = DL_NO_LINK;
    list->first.tag = &list->links[0];
    list->first.used = 0;
    list->last.tag = &list->links[DL_NUM_LINKS + 1];
    list->last.used = 0;
}

s32 DL_iGetNumberOfDisplayLists(void)
{
    return 4;
}

void DL_vClearAndSetCurrentCopyBuffer(void)
{
    DL_sgspCurrentDisplayListMgr->copyCount = 0;
    DL_sgspCurrentDisplayListMgr->copyBuffer = DL_sgspCurrentDisplayListMgr->copyBuffers + DL_sgspCurrentDisplayListMgr->bufferIndex * 1280000;
}

void *DL_vpAddDataToCurrentCopyBuffer(void *data, s32 count)
{
    u8 *copy = (u8 *)(DL_sgspCurrentDisplayListMgr->copyBuffer + DL_sgspCurrentDisplayListMgr->copyCount * 16);

    if ((u32)data >= 0x70000000 && count > 0x40) {
        FlushCache(0);
        D8_QWC = count;
        D8_MADR = (u32)copy;
        D8_SADR = (u32)data;
        D_CTRL.release = 0;
        D_STAT = D_STAT_FROM_SPR;
        D8_CHCR = CHCR_STR;
        while (!(D_STAT & D_STAT_FROM_SPR)) {
        }
    } else {
#ifdef VERSION_RELEASE
        Mem_cpy((void *)((u32)copy | UNCACHED_ACCELERATED), data, count * 16);
#else
        Mem_cpy(copy, data, count * 16);
#endif
    }
    DL_sgspCurrentDisplayListMgr->copyCount += count;
    return copy;
}

void *DL_xpLockDisplayListBuffer(s32 size)
{
#ifdef VERSION_RELEASE
    return (void *)((DL_sgspCurrentDisplayListMgr->copyBuffer + DL_sgspCurrentDisplayListMgr->copyCount * 16) | UNCACHED_ACCELERATED);
#else
    return (void *)(DL_sgspCurrentDisplayListMgr->copyBuffer + DL_sgspCurrentDisplayListMgr->copyCount * 16);
#endif
}

void DL_vUnlockAndAddDataToDisplayList(s32 size)
{
    if (size) {
        DL_vAddDataToDisplayList(
            (void *)(DL_sgspCurrentDisplayListMgr->copyBuffer + DL_sgspCurrentDisplayListMgr->copyCount * 16), size);
        DL_sgspCurrentDisplayListMgr->copyCount += size;
    }
}

GLOBAL(DL_DisplayListMgr *DL_sgspCurrentDisplayListMgr);
GLOBAL(u8 DL_gsDisplayListMgr[0x2C]);
GLOBAL(s32 gDMAVIF1_HandlerID);
GLOBAL(DL_Timing gTimingOfDMAtoVIF1);
