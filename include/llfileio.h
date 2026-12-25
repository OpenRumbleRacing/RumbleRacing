/*
 * This file declares the functions that open, read and close files on the disc. A read can
 * load a full file, or it can continue in the background and call a function at the end. The
 * stream module and the front end use this file.
 */

#ifndef LLFILEIO_H
#define LLFILEIO_H
#include "types.h"
#include "sce.h"

#define MAX_OPEN_FILES 4

typedef struct {
    CdFile file;
    u8     inUse;
    u8     unk_21[3];
} OpenFileInfo;
ASSERT_SIZE(OpenFileInfo, 0x24);

typedef void (*FileCallback)(s32 bytes, s32 error);

s32 File_Close(s32 fd);
s32 File_GetLength(s32 fd);
void File_SetAsyncCallbackFunction(FileCallback func);
s32 File_Open(const char *name);
s32 File_ReadAsync(s32 fd, void *buf, u32 size, u32 offset);
void *File_ReadFile(const char *name, s32 *sizeOut);
s32 File_InitOnce(void);

#endif
