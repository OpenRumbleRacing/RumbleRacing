/*
 * This file reads files from the game disc. It opens and closes files, gives their length
 * and keeps a small table of the open files. The stream code reads parts of a file while the
 * game continues. When such a read operation is complete, this file calls the callback
 * function of the caller. Another function reads a full file into a new memory buffer and
 * shows an error screen if the operation fails.
 */

#include "llfileio.h"
#include "llmem.h"
#include "ucirc.h"

extern char (*gSpecialInfoBuffer)[80];
extern s32 gSpecialInfoBufferLineNumber;

void ExceptionAlert(void);

#define SECTOR_SIZE   0x800
#define CB_STACK_SIZE 0x2000

static s32 gNumFileOpenRetries = 5;
static CdReadMode gCDReadMode = { 4, 1, 0, 0 };

s32 gCDstatus;
static void *cb_stack;
OpenFileInfo gOpenFileInfo[MAX_OPEN_FILES];

static s32 gByteToRead;
static FileCallback gCurUserCallbackFunc;

STATIC void myCDCallbackFunc(s32 reason)
{
    s32 error;

    if (!gCDstatus) {
        return;
    }
    switch ((u8)reason) {
    default:
        return;
    case 1:
        break;
    }
    gCDstatus = 0;
    if (!gCurUserCallbackFunc) {
        return;
    }
    error = sceCdGetError();
    if (error) {
        gByteToRead = -1;
    }
    gCurUserCallbackFunc(gByteToRead, error);
}

void File_SetAsyncCallbackFunction(FileCallback func)
{
    gCurUserCallbackFunc = func;
}

STATIC s32 getAvailableFileDescriptor(void)
{
    s32 fd;

    for (fd = 0; fd < MAX_OPEN_FILES; fd++) {
        if (!gOpenFileInfo[fd].inUse) {
            return fd;
        }
    }
    return -1;
}

s32 File_Open(const char *name)
{
    char path[0x40];
    s32 i;
    s32 fd = getAvailableFileDescriptor();

    if (fd < 0) {
        return -2;
    }
    sprintf(path, "\\%s;1", name);
    for (i = 0; i <= gNumFileOpenRetries; i++) {
        sceCdDiskReady(0);
        if (sceCdSearchFile(&gOpenFileInfo[fd].file, path)) {
            gOpenFileInfo[fd].inUse = 1;
            break;
        }
    }
    if (i > gNumFileOpenRetries) {
        return -1;
    }
    return fd;
}

s32 File_Close(s32 fd)
{
    gOpenFileInfo[fd].inUse = 0;
    return 0;
}

s32 File_GetLength(s32 fd)
{
    return gOpenFileInfo[fd].file.size;
}

s32 File_ReadAsync(s32 fd, void *buf, u32 size, u32 offset)
{
    u32 lsn;
    s32 i;

    if (gCDstatus) {
        return -1;
    }
    gCDstatus = 1;
    lsn = gOpenFileInfo[fd].file.lsn;
    lsn += offset / SECTOR_SIZE;
    for (i = 0; i <= gNumFileOpenRetries; i++) {
        if (sceCdRead(lsn, size / SECTOR_SIZE, buf, &gCDReadMode) == 1) {
            break;
        }
#ifndef VERSION_RELEASE
        sceCdGetError();
#endif
    }
    if (i > gNumFileOpenRetries) {
#ifdef VERSION_RELEASE
        sceCdGetError();
#endif
        gCDstatus = 0;
        return -1;
    }
    gByteToRead = size;
    return 0;
}

#ifdef VERSION_RELEASE
void *File_ReadFile(const char *name, s32 *sizeOut)
{
    CdFile file;
    char path[0x40];
    s32 i;
    void *buf;
    s32 size;
    s32 aligned;

    sprintf(path, "\\%s;1", name);
    for (i = 0; i <= gNumFileOpenRetries; i++) {
        sceCdDiskReady(0);
        if (sceCdSearchFile(&file, path)) {
            break;
        }
    }
    if (i > gNumFileOpenRetries) {
        return NULL;
    }
    size = file.size;
    aligned = (size + SECTOR_SIZE - 1) & ~(SECTOR_SIZE - 1);
    buf = Circular_MemAllocFunc(aligned, 1, 0x40);
    if (!buf) {
        return NULL;
    }
    if (!sceCdRead(file.lsn, aligned / SECTOR_SIZE, buf, &gCDReadMode)) {
        sceCdGetError();
        return buf;
    }
    sceCdSync(0);
    sceCdGetError();
    if (sizeOut) {
        *sizeOut = size;
    }
    return buf;
}
#else
void *File_ReadFile(const char *name, s32 *sizeOut)
{
    CdFile file;
    char path[0x40];
    s32 i;
    void *buf;
    s32 size;
    s32 aligned;

    sprintf(path, "\\%s;1", name);
    for (i = 0; i <= gNumFileOpenRetries; i++) {
        sceCdDiskReady(0);
        if (sceCdSearchFile(&file, path)) {
            break;
        }
    }
    if (i > gNumFileOpenRetries) {
        char lines[25][80];
        s32 line = 0;

        sprintf(lines[line++], "File_ReadFile: Can not read file\n");
        sprintf(lines[line++], "Reason: %s\n", "Unable to find file\n");
        sprintf(lines[line++], "File name: %s\n", path);
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = line;
        ExceptionAlert();
        return NULL;
    }

    size = file.size;
    if (size <= 0) {
        char lines[25][80];
        s32 line = 0;

        sprintf(lines[line++], "File_ReadFile: Can not read file\n");
        sprintf(lines[line++], "Length must be > 0 (Len is %d)\n", size);
        sprintf(lines[line++], "File name: %s\n", path);
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = line;
        ExceptionAlert();
    }
    aligned = (size + SECTOR_SIZE - 1) & ~(SECTOR_SIZE - 1);
    buf = Circular_MemAllocFunc(aligned, 1, 0x40);
    if (!buf) {
        char lines[25][80];
        s32 line = 0;

        sprintf(lines[line++], "File_ReadFile: Can not read file\n");
        sprintf(lines[line++], "Can't allocate memory (%d requested)\n", aligned);
        sprintf(lines[line++], "File name: %s\n", path);
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = line;
        ExceptionAlert();
        return NULL;
    }
    if (!sceCdRead(file.lsn, aligned / SECTOR_SIZE, buf, &gCDReadMode)) {
        s32 error = sceCdGetError();
        char lines[25][80];
        s32 line = 0;

        sprintf(lines[line++], "File_ReadFile: Can not read file\n");
        sprintf(lines[line++], "Bad read, function returned code %d\n", error);
        sprintf(lines[line++], "File name: %s\n", path);
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = line;
        ExceptionAlert();
        return buf;
    }
    sceCdSync(0);
    aligned = sceCdGetError();
    if (aligned) {
        char lines[25][80];
        s32 line = 0;

        sprintf(lines[line++], "File_ReadFile: Can not read file\n");
        sprintf(lines[line++], "Bad read, function returned code %d\n", aligned);
        sprintf(lines[line++], "File name: %s\n", path);
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = line;
        ExceptionAlert();
    }
    if (sizeOut) {
        *sizeOut = size;
    }
    return buf;
}
#endif

s32 File_InitOnce(void)
{
    s32 i;

    gCDstatus = 0;
    gCurUserCallbackFunc = NULL;
    for (i = 0; i < MAX_OPEN_FILES; i++) {
        gOpenFileInfo[i].inUse = 0;
    }
    if (!sceCdInit(0)) {
        return -1;
    }
    sceCdMmode(1);
    sceFsReset();
    cb_stack = Mem_AllocFunc(CB_STACK_SIZE, 0x10);
    sceCdInitEeCB(0, cb_stack, CB_STACK_SIZE);
    ChangeThreadPriority(GetThreadId(), 1);
    sceCdCallback(myCDCallbackFunc);
    sceCdDiskReady(0);
    sceCdGetDiskType();
    return 0;
}
