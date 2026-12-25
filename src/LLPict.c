/*
 * This file loads pictures into the video memory. It decodes a compressed picture file with
 * the image processor (IPU) of the PlayStation 2. Then it uses a DMA list to copy the picture,
 * block by block, to the video memory. The menus and the race program show these pictures.
 */

#include "types.h"
#include "ucirc.h"
#include "llpict.h"
#include "llvmem.h"
#include "ps2hw.h"

typedef struct {
    u64 lo, hi;
} PI_Quad;

typedef struct {
    s32 numTags;
    PI_Quad *tags;
    s32 numData;
    PI_Quad *data;
} PI_ImageLoader;

#define IPU_CMD  (*(volatile u32 *)0x10002000)
#define IPU_CTRL (*(volatile u32 *)0x10002010)

typedef struct {
    void *buffer;
    PI_ImageLoader loader;
} PI_PictureManager;

ASSERT_SIZE(PI_Picture, 0x24);

typedef struct {
    u8 unk_00[8];
    u16 width;
    u16 height;
    u8 unk_0C[4];
    u8 data[1];
} PI_PictureFile;

extern PI_PictureManager *PR_gspCurrentPictureMgr;
extern u8 VA_gsVMemoryMgr[0x410];

void PI_vAllocateImageLoaderDmaTemporaryBuffers(PI_ImageLoader *loader);
void VA_vMemoryMgrFree(void *mgr, s32 data);
s32 VA_iMemoryMgrAlloc(void *mgr, s32 blocks);
s32 FlushCache(s32 mode);
s32 sceIpuSync(s32 mode, s32 timeout);
void sceIpuInit(void);

void PI_vInitImageLoader(PI_ImageLoader *loader)
{
    loader->tags = NULL;
    loader->data = NULL;
}

void PI_vAllocateImageLoaderDmaTemporaryBuffers(PI_ImageLoader *loader)
{
    loader->tags = Circular_MemAllocFunc(0xA820, 1, 16);
    loader->data = Circular_MemAllocFunc(0x1C000, 1, 16);
}

void PI_vFreeImageLoaderDmaTemporaryBuffers(PI_ImageLoader *loader)
{
    Circular_MemFreeFunc(loader->tags);
    loader->tags = NULL;
    Circular_MemFreeFunc(loader->data);
    loader->data = NULL;
}

STATIC void PI_vClearAllDmaInfoForLoadImage(PI_ImageLoader *loader)
{
    loader->numTags = 0;
    loader->numData = 0;
}

STATIC void PI_vAddEntryToMainLoadImageDmaList(PI_ImageLoader *loader, void *data, s32 size)
{
    u64 tag;
    PI_Quad *tags;
    s32 n;

    n = loader->numTags;
    tags = loader->tags;
    tag = (s64)size | 0x30000000 | (u64)(u32)data << 32;

    ClearQuad(&tags[n]);
    *(u64 *)&loader->tags[loader->numTags] = tag;
    loader->numTags++;
}

STATIC void PI_vAddMainListHeaderToLoadImageDmaData(PI_ImageLoader *loader)
{
    PI_Quad *data;
    s32 n;

    n = loader->numData;
    data = loader->data;
    data[n].lo = 0x1000000000008001;
    data[n].hi = 0xE;
    n++;
    data[n].lo = 0;
    data[n].hi = GS_TEXFLUSH;
    n++;
    PI_vAddEntryToMainLoadImageDmaList(loader, &loader->data[loader->numData], n - loader->numData);
    loader->numData = n;
}

STATIC void PI_vAddTransmissionHeaderToLoadImageDmaData(PI_ImageLoader *loader, s32 dbp, s32 width, s32 x, s32 y)
{
    PI_Quad *data;
    s32 n;

    n = loader->numData;
    data = loader->data;
    data[n].lo = 0x1000000000008004;
    data[n].hi = 0xE;
    n++;
    data[n].lo = (s64)dbp << 32 | (s64)((width + 63) / 64) << 48;
    data[n].hi = GS_BITBLTBUF;
    n++;
    data[n].lo = (s64)x << 32 | (s64)y << 48;
    data[n].hi = GS_TRXPOS;
    n++;
    data[n].lo = 0x1000000010;
    data[n].hi = GS_TRXREG;
    n++;
    data[n].lo = 0;
    data[n].hi = GS_TRXDIR;
    n++;
    data[n].lo = 0x0800000000008040;
    data[n].hi = 0;
    n++;
    PI_vAddEntryToMainLoadImageDmaList(loader, &loader->data[loader->numData], n - loader->numData);
    loader->numData = n;
}

STATIC void PI_vAddTransmissionEnderToLoadImageDmaData(PI_ImageLoader *loader)
{
    PI_Quad *data;
    s32 n;

    n = loader->numData;
    data = loader->data;
    data[n].lo = 0x1000000000008001;
    data[n].hi = 0xE;
    n++;
    data[n].lo = 3;
    data[n].hi = GS_TRXDIR;
    n++;
    PI_vAddEntryToMainLoadImageDmaList(loader, &loader->data[loader->numData], n - loader->numData);
    loader->numData = n;
}

void PI_vStartMainLoadImageDmaList(PI_ImageLoader *loader)
{
    volatile u32 *stat;

    loader->tags[loader->numTags - 1].lo &= 0xFFFFFFFF8FFFFFFF;
    while (!(D_STAT & D_STAT_GIF)) {
    }
    FlushCache(0);
    D2_QWC = 0;
    D2_TADR = (u32)loader->tags;
    D_STAT = D_STAT_GIF;
    D2_CHCR = CHCR_STR | CHCR_CHAIN | CHCR_DIR;
}

void PI_vWaitForEndOfLoadImage(PI_ImageLoader *loader)
{
    while (!(D_STAT & D_STAT_GIF)) {
    }
}

void PI_vPrepareLoadImageIntoVRAM(PI_ImageLoader *loader, void *data, s32 dbp, s32 width, s32 height, u8 order)
{
    s32 columns = width / 16;
    s32 rows = height / 16;
    s32 tw = Log2(width);
    u8 *p;
    s32 x, y;

    PI_vClearAllDmaInfoForLoadImage(loader);
    p = data;
    PI_vAddMainListHeaderToLoadImageDmaData(loader);
    switch (order) {
    case 1:
        for (y = 0; y < rows; y++) {
            for (x = 0; x < columns; x++) {
                PI_vAddTransmissionHeaderToLoadImageDmaData(loader, dbp, 1 << tw, x * 16, y * 16);
                PI_vAddEntryToMainLoadImageDmaList(loader, p, 0x40);
                p += 0x400;
            }
        }
        break;
    case 0:
        for (x = 0; x < columns; x++) {
            for (y = 0; y < rows; y++) {
                PI_vAddTransmissionHeaderToLoadImageDmaData(loader, dbp, 1 << tw, x * 16, y * 16);
                PI_vAddEntryToMainLoadImageDmaList(loader, p, 0x40);
                p += 0x400;
            }
        }
        break;
    }
    PI_vAddTransmissionEnderToLoadImageDmaData(loader);
}

STATIC void PI_vAllocatePictureManagerDmaTemporaryBuffers(void)
{
    PI_vAllocateImageLoaderDmaTemporaryBuffers(&PR_gspCurrentPictureMgr->loader);
    PR_gspCurrentPictureMgr->buffer = Circular_MemAllocFunc(0x810, 1, 64);
}

STATIC void PI_vFreePictureManagerDmaTemporaryBuffers(void)
{
    PI_vFreeImageLoaderDmaTemporaryBuffers(&PR_gspCurrentPictureMgr->loader);
    Circular_MemFreeFunc(PR_gspCurrentPictureMgr->buffer);
    PR_gspCurrentPictureMgr->buffer = NULL;
}

STATIC void PI_vSetToIPUTags(u32 tags, u32 data, s32 size)
{
    u64 *tag;
    u32 addr;
    s32 n;
    s32 max;
    u32 mask = 0x0FFFFFFF;

    tag = (u64 *)((tags & mask) | 0x20000000);
    addr = data & 0x0FFFFFFF;
    if (size <= 0) {
        return;
    }
    do {
        if (size <= (max = 0xFFFF0)) {
            n = size;
        } else {
            n = max;
        }
        size -= n;
        ZERO_QUAD(*tag);
        *tag = (s64)((n + 15) / 16 * 16 / 16) | (s64)(size ? 3 : 0) | (u64)addr << 32;
        addr += n;
        tag += 2;
    } while (size > 0);
}

STATIC u32 PI_uiGetFlags(void)
{
    u32 flags;

    IPU_CMD = 0x40000000;
    sceIpuSync(0, 0);
    flags = IPU_CMD >> 24 & 0xFF;
    sceIpuSync(0, 0);
    IPU_CMD = 0x40000008;
    sceIpuSync(0, 0);
    return flags;
}

STATIC void PI_vSetDMAToIPU(u32 tag)
{
    D4_TADR = tag & 0x0FFFFFFF;
    D4_QWC = 0;
#ifdef VERSION_RELEASE
    D_STAT = D_STAT_TO_IPU;
#endif
    D4_CHCR = CHCR_STR | CHCR_CHAIN | CHCR_DIR;
}

STATIC void PI_vSetDMAFromIPU(u32 addr, s32 size)
{
    D3_MADR = addr & 0x0FFFFFFF;
    D3_QWC = (u32)(size << 10) >> 4;
#ifdef VERSION_RELEASE
    D_STAT = D_STAT_FROM_IPU;
#endif
    D3_CHCR = CHCR_STR;
}

void PI_vInitModule(void)
{
    sceIpuInit();
    PI_vInitImageLoader(&PR_gspCurrentPictureMgr->loader);
    PR_gspCurrentPictureMgr->buffer = NULL;
    PI_vClearAllDmaInfoForLoadImage(&PR_gspCurrentPictureMgr->loader);
}

void PI_vCloseModule(void)
{
}

PI_Picture *PI_spDecodePictureAndLoadIntoVRAM(PI_PictureFile *file, s32 size)
{
#ifndef VERSION_RELEASE
    s32 columns;
    s32 rows;
    u32 dst;
    s32 part;
#endif
    s32 blocks;
    PI_Picture *picture;
    void *buffer;
    s32 width, height;
    s32 n;
    u32 flags;

    if (file == NULL) {
        return NULL;
    }
    PI_vAllocatePictureManagerDmaTemporaryBuffers();
    picture = Circular_MemAllocFunc(sizeof(PI_Picture), 2, 16);
    width = file->width;
    height = file->height;
#ifdef VERSION_RELEASE
    blocks = (width / 16) * (height / 16);
#else
    columns = width / 16;
    rows = height / 16;
    blocks = columns * rows;
#endif
    buffer = Circular_MemAllocFunc(blocks << 10, 1, 64);
    PI_vSetToIPUTags((u32)PR_gspCurrentPictureMgr->buffer, (u32)file->data, size);
    IPU_CTRL = 0x40000000;
    sceIpuSync(0, 0);
    IPU_CMD = 0;
    sceIpuSync(0, 0);
    FlushCache(0);
    PI_vSetDMAToIPU((u32)PR_gspCurrentPictureMgr->buffer);
    PI_vSetDMAFromIPU((u32)buffer, blocks);
    flags = PI_uiGetFlags();
    IPU_CTRL = (flags & ~4) << 16;
    IPU_CMD = (flags >> 2 & 1) << 24 | 0x10010000;
#ifdef VERSION_RELEASE
    while (!(D_STAT & D_STAT_FROM_IPU)) {
    }
#else
    dst = (u32)buffer;
    blocks = columns * rows;
    /*
     * PROBABLE FIXED BUG (prototype only): The prototype does not clear the DMA status bit of the from-IPU channel
     * before it starts the channel. The bit stays set after a picture, so the wait below ends immediately for the
     * next picture. The prototype also starts this channel two times for each picture. The release clears the bit
     * first and starts the channel one time.
     */
    while (blocks) {
        part = blocks < 0x400 ? blocks : 0x3FF;
        PI_vSetDMAFromIPU(dst, part);
        while (!(D_STAT & D_STAT_FROM_IPU)) {
        }
        dst += part << 10;
        blocks -= part;
    }
#endif
    sceIpuSync(0, 0);
    IPU_CMD = 0x40000020;
    sceIpuSync(0, 0);

    picture->width = width;
    picture->height = height;
    picture->psm = PSMCT32;
    picture->tw = Log2(width);
    picture->th = Log2(height);
    picture->bufferWidth = ((1 << picture->tw) + 63) / 64;
    n = (1 << picture->tw) * (1 << picture->th) * 4 / 256;
    picture->vram = VA_iMemoryMgrAlloc(VA_gsVMemoryMgr, n);
    picture->maxU = (f32)width / (f32)(1 << picture->tw);
    picture->maxV = (f32)height / (f32)(1 << picture->th);
    PI_vPrepareLoadImageIntoVRAM(&PR_gspCurrentPictureMgr->loader, buffer, picture->vram, width, height, 1);
    PI_vStartMainLoadImageDmaList(&PR_gspCurrentPictureMgr->loader);
    PI_vWaitForEndOfLoadImage(&PR_gspCurrentPictureMgr->loader);
    PI_vFreePictureManagerDmaTemporaryBuffers();
    Circular_MemFreeFunc(buffer);
    return picture;
}

void PI_vFreePicture(PI_Picture *picture)
{
    if (picture) {
        VA_vMemoryMgrFree(VA_gsVMemoryMgr, picture->vram);
        Circular_MemFreeFunc(picture);
    }
}

GLOBAL(PI_PictureManager *PR_gspCurrentPictureMgr);
GLOBAL(u8 PR_gsPictureMgr[0x14]);
