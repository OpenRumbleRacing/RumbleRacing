/*
 * This file controls the memory cards. It examines each card slot, and it reads, writes, makes
 * and deletes files and directories. A function puts a command in a queue. The update function
 * starts the command and gets its result later, so the game does not stop. The file also
 * calculates the necessary card space and changes ASCII text to Shift-JIS.
 */

#include "llmemcrd.h"
#include "clib.h"

static s32 gMemCrd_inited;
static MemCrdManager gMemCrdManager;

s32 sceMcSync(s32 mode, s32 *command, s32 *result);
s32 sceMcInit(void);
s32 sceMcGetInfo(s32 port, s32 slot, s32 *type, s32 *free, s32 *format);
s32 sceMcOpen(s32 port, s32 slot, const char *name, s32 mode);
s32 sceMcMkdir(s32 port, s32 slot, const char *name);
s32 sceMcClose(s32 file);
s32 sceMcSeek(s32 file, s32 offset, s32 origin);
s32 sceMcRead(s32 file, void *buffer, s32 size);
s32 sceMcWrite(s32 file, void *buffer, s32 size);
s32 sceMcGetDir(s32 port, s32 slot, const char *name, u32 mode, s32 max, void *table);
s32 sceMcChdir(s32 port, s32 slot, const char *name, char *directory);
s32 sceMcFormat(s32 port, s32 slot);
s32 sceMcDelete(s32 port, s32 slot, const char *name);
s32 sceMcFlush(s32 file);
s32 sceMcSetFileInfo(s32 port, s32 slot, const char *name, char *info, u32 valid);
s32 sceMcRename(s32 port, s32 slot, const char *oldName, const char *newName);
s32 sceMcUnformat(s32 port, s32 slot);
s32 sceMcGetEntSpace(s32 port, s32 slot, const char *path);

void MemCrd_CloseModule(void);
void MemCrd_Update(void);
MemCrdError MemCrd_FlushFile(s32 file);
STATIC s32 MemCrd_GetInfo(s32 port, s32 slot);
STATIC MemCrdError MemCrd_CheckStatusErrors(void);
STATIC void MemCrd_CheckCmd(void);

typedef struct {
    s32 numFiles;
    s32 size[18];
} MemCrd_DirSize;

typedef struct {
    u16 sjis;
    u16 ascii;
} SjisRange;

static SjisRange ascii_table[3] = { { 0x824F, '0' }, { 0x8260, 'A' }, { 0x8281, 'a' } };

static u16 ascii_k_table[33] = {
    0x8140, 0x8149, 0x8168, 0x8194, 0x8190, 0x8193, 0x8195, 0x8166, 0x8169, 0x816A, 0x8196,
    0x817B, 0x8143, 0x817C, 0x8144, 0x815E, 0x8146, 0x8147, 0x8171, 0x8181, 0x8172, 0x8148,
    0x8197, 0x816D, 0x818F, 0x816E, 0x814F, 0x8151, 0x8165, 0x816F, 0x8162, 0x8170, 0x8150
};

s32 MemCrd_InitModule(void)
{
    s32 result;
    s32 port;
    s32 slot;
    MemCrdSlot *info;

    MemCrd_CloseModule();
    result = sceMcInit();
    if (result == 0) {
        gMemCrdManager.busy = 0;
        gMemCrdManager.scanned = 0;
        gMemCrdManager.lastStatus = MEMCRD_STATUS_NONE;
        MemCrd_ScanAllSlots();
        info = gMemCrdManager.slots[0];
        for (port = 0; port < MEMCRD_PORTS; port++) {
            for (slot = 0; slot < MEMCRD_SLOTS; slot++) {
                info->state = MEMCRD_SLOT_EMPTY;
                info->type = MEMCRD_TYPE_NONE;
                info->formatted = 0;
                info->free = 0;
                info->port = port;
                info->slot = slot;
                info++;
            }
        }
        gMemCrd_inited = 1;
    }
    return result;
}

void MemCrd_CloseModule(void)
{
    s32 result;

    if (gMemCrd_inited == 1) {
        if (gMemCrdManager.busy) {
            sceMcSync(0, NULL, &result);
        }
        gMemCrd_inited = 0;
    }
}

s8 MemCrd_GetLastCommandStatus(void)
{
    return (s8)gMemCrdManager.lastStatus;
}

void MemCrd_Update(void)
{
    s32 result;
    s32 done;
    MemCrdSlot *info;

    if (gMemCrd_inited == 1) {
        if (gMemCrdManager.busy && (done = sceMcSync(1, NULL, &result))) {
            gMemCrdManager.busy = 0;
            info = &gMemCrdManager.slots[gMemCrdManager.port][gMemCrdManager.slot];
            if (done == 1) {
                switch (gMemCrdManager.running) {
                case MEMCRD_CMD_NONE:
                    break;
                case MEMCRD_CMD_GET_INFO:
                    if (gMemCrdManager.command) {
                        gMemCrdManager.command--;
                    }
                    switch (result) {
                    case 0:
                        info->state = MEMCRD_SLOT_READY;
                        info->type = gMemCrdManager.infoType;
                        info->formatted = gMemCrdManager.infoFormatted;
                        if (info->formatted) {
                            info->free = gMemCrdManager.infoFree;
                        } else {
                            info->free = 0;
                        }
                        break;
                    case -1:
                        info->type = gMemCrdManager.infoType;
                        info->formatted = gMemCrdManager.infoFormatted;
                        info->state = MEMCRD_SLOT_READY;
                        info->free = gMemCrdManager.infoFree;
                        break;
                    case -2:
                        info->type = gMemCrdManager.infoType;
                        info->formatted = 0;
                        info->state = MEMCRD_SLOT_READY;
                        info->free = 0;
                        break;
                    default:
                        if (info->type) {
                            info->type = MEMCRD_TYPE_NONE;
                            info->formatted = 0;
                            info->state = MEMCRD_SLOT_EMPTY;
                            info->free = 0;
                        }
                        break;
                    }
                    break;
                case MEMCRD_CMD_OPEN:
                    info->state = MEMCRD_SLOT_READY;
                    if (result >= 0) {
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        if (gMemCrdManager.fileOut) {
                            *gMemCrdManager.fileOut = result;
                        }
                    } else {
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        switch (result) {
                        case -2:
                            gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                            break;
                        case -3:
                            gMemCrdManager.lastError = MEMCRD_CARD_FULL;
                            break;
                        case -4:
                            if (gMemCrdManager.mode & 0x200) {
                                gMemCrdManager.lastError = MEMCRD_CANNOT_CREATE;
                            } else {
                                gMemCrdManager.lastError = MEMCRD_NO_FILE;
                            }
                            break;
                        case -5:
                            gMemCrdManager.lastError = MEMCRD_ACCESS_DENIED;
                            break;
                        case -7:
                            gMemCrdManager.lastError = MEMCRD_TOO_MANY_OPEN;
                            break;
                        default:
                            gMemCrdManager.lastError = MEMCRD_NO_CARD;
                            info->state = MEMCRD_SLOT_EMPTY;
                            break;
                        }
                    }
                    break;
                case MEMCRD_CMD_CLOSE:
                    info->state = MEMCRD_SLOT_READY;
                    switch (result) {
                    case 0:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    case -2:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                        break;
                    case -5:
                    case -4:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_BAD_FILE;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_CARD;
                        info->state = MEMCRD_SLOT_EMPTY;
                        break;
                    }
                    break;
                case MEMCRD_CMD_SEEK:
                    info->state = MEMCRD_SLOT_READY;
                    if (result >= 0) {
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        if (gMemCrdManager.offsetOut) {
                            *gMemCrdManager.offsetOut = result;
                        }
                    } else {
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        switch (result) {
                        case -2:
                            gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                            break;
                        case -5:
                        case -4:
                            gMemCrdManager.lastError = MEMCRD_BAD_FILE;
                            break;
                        default:
                            gMemCrdManager.lastError = MEMCRD_NO_CARD;
                            info->state = MEMCRD_SLOT_EMPTY;
                            break;
                        }
                    }
                    break;
                case MEMCRD_CMD_READ:
                    info->state = MEMCRD_SLOT_READY;
                    if (result >= 0) {
                        if (result != gMemCrdManager.size) {
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                            gMemCrdManager.lastError = MEMCRD_WRONG_SIZE;
                        } else {
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        }
                        if (gMemCrdManager.sizeDone) {
                            *gMemCrdManager.sizeDone = result;
                        }
                    } else {
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        switch (result) {
                        case -2:
                            gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                            break;
                        case -4:
                            gMemCrdManager.lastError = MEMCRD_BAD_FILE;
                            break;
                        case -5:
                            gMemCrdManager.lastError = MEMCRD_CANNOT_READ;
                            break;
                        default:
                            gMemCrdManager.lastError = MEMCRD_NO_CARD;
                            info->state = MEMCRD_SLOT_EMPTY;
                            break;
                        }
                    }
                    break;
                case MEMCRD_CMD_WRITE:
                    info->state = MEMCRD_SLOT_READY;
                    if (result >= 0) {
                        if (gMemCrdManager.sizeDone) {
                            *gMemCrdManager.sizeDone = result;
                        }
                        if (result != gMemCrdManager.size) {
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                            gMemCrdManager.lastError = MEMCRD_WRONG_SIZE;
                        } else {
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                            if (gMemCrdManager.flush) {
                                MemCrdError error = MemCrd_FlushFile(gMemCrdManager.file);

                                if (error != MEMCRD_OK) {
                                    gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                                    gMemCrdManager.lastError = error;
                                }
                            }
                        }
                    } else {
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        switch (result) {
                        case -2:
                            gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                            break;
                        case -3:
                            gMemCrdManager.lastError = MEMCRD_CARD_FULL_WRITING;
                            break;
                        case -4:
                            gMemCrdManager.lastError = MEMCRD_BAD_FILE;
                            break;
                        case -5:
                            gMemCrdManager.lastError = MEMCRD_CANNOT_WRITE;
                            break;
                        default:
                            gMemCrdManager.lastError = MEMCRD_NO_CARD;
                            info->state = MEMCRD_SLOT_EMPTY;
                            break;
                        }
                    }
                    break;
                case MEMCRD_CMD_FLUSH:
                    info->state = MEMCRD_SLOT_READY;
                    switch (result) {
                    case 0:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    case -2:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                        break;
                    case -3:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_CARD_FULL_WRITING;
                        break;
                    case -5:
                    case -4:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_BAD_FILE;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_CARD;
                        info->state = MEMCRD_SLOT_EMPTY;
                        break;
                    }
                    break;
                case MEMCRD_CMD_MAKE_DIR:
                    info->state = MEMCRD_SLOT_READY;
                    switch (result) {
                    case 0:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    case -2:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                        break;
                    case -4:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_CANNOT_MAKE_DIR;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_CARD;
                        info->state = MEMCRD_SLOT_EMPTY;
                        break;
                    }
                    break;
                case MEMCRD_CMD_CHANGE_DIR:
                    info->state = MEMCRD_SLOT_READY;
                    switch (result) {
                    case 0:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    case -2:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                        break;
                    case -4:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_DIR;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_CARD;
                        info->state = MEMCRD_SLOT_EMPTY;
                        break;
                    }
                    break;
                case MEMCRD_CMD_GET_DIR:
                    info->state = MEMCRD_SLOT_READY;
                    if (result > 0) {
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        if (gMemCrdManager.numEntries) {
                            *gMemCrdManager.numEntries = result;
                        }
                    } else {
                        switch (result) {
                        case -2:
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                            gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                            break;
                        case 0:
                        case -4:
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                            gMemCrdManager.lastError = MEMCRD_NO_DIR;
                            break;
                        default:
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                            gMemCrdManager.lastError = MEMCRD_NO_CARD;
                            info->state = MEMCRD_SLOT_EMPTY;
                            break;
                        }
                    }
                    break;
                case MEMCRD_CMD_GET_FILE_INFO:
                    info->state = MEMCRD_SLOT_READY;
                    switch (result) {
                    case 1:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    case -2:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                        break;
                    case 0:
                    case -4:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_FILE;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_CARD;
                        info->state = MEMCRD_SLOT_EMPTY;
                        break;
                    }
                    break;
                case MEMCRD_CMD_SET_FILE_INFO:
                    info->state = MEMCRD_SLOT_READY;
                    switch (result) {
                    case 0:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    case -2:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                        break;
                    case -4:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_FILE;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_CARD;
                        info->state = MEMCRD_SLOT_EMPTY;
                        break;
                    }
                    break;
                case MEMCRD_CMD_DELETE:
                    info->state = MEMCRD_SLOT_READY;
                    switch (result) {
                    case 0:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    case -2:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                        break;
                    case -4:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_FILE;
                        break;
                    case -5:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_CANNOT_DELETE;
                        break;
                    case -6:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NOT_EMPTY;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_CARD;
                        info->state = MEMCRD_SLOT_EMPTY;
                        break;
                    }
                    break;
                case MEMCRD_CMD_FORMAT:
                    switch (result) {
                    case 0:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_FORMAT_FAILED;
                        break;
                    }
                    break;
                case MEMCRD_CMD_UNFORMAT:
                    switch (result) {
                    case 0:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_UNFORMAT_FAILED;
                        break;
                    }
                    break;
                case MEMCRD_CMD_GET_SPACE:
                    info->state = MEMCRD_SLOT_READY;
                    if (result >= 0) {
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        if (gMemCrdManager.space) {
                            *gMemCrdManager.space = result;
                        }
                    } else {
                        switch (result) {
                        case -2:
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                            gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                            break;
                        case 0:
                        case -4:
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                            gMemCrdManager.lastError = MEMCRD_NO_DIR;
                            break;
                        default:
                            gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                            gMemCrdManager.lastError = MEMCRD_NO_CARD;
                            info->state = MEMCRD_SLOT_EMPTY;
                            break;
                        }
                    }
                    break;
                case MEMCRD_CMD_RENAME:
                    info->state = MEMCRD_SLOT_READY;
                    switch (result) {
                    case 0:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_DONE;
                        break;
                    case -2:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NOT_FORMATTED;
                        break;
                    case 1:
                    case -4:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_FILE;
                        break;
                    default:
                        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                        gMemCrdManager.lastError = MEMCRD_NO_CARD;
                        info->state = MEMCRD_SLOT_EMPTY;
                        break;
                    }
                    break;
                }
            } else if (done == -1) {
                info->state = MEMCRD_SLOT_EMPTY;
                info->type = MEMCRD_TYPE_NONE;
                info->free = 0;
                info->formatted = 0;
                if (gMemCrdManager.lastStatus == MEMCRD_STATUS_RUNNING) {
                    gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
                    gMemCrdManager.lastError = MEMCRD_SYNC_FAILED;
                }
            }
        }
        MemCrd_CheckCmd();
        if (gMemCrdManager.busy == 0) {
            MemCrdSlot *slot;
            MemCrdSlot *slots;

            slot = &(slots = gMemCrdManager.slots[0])[gMemCrdManager.scanned];
            MemCrd_GetInfo(slot->port, slot->slot);
            gMemCrdManager.scanned++;
            if (gMemCrdManager.scanned >= MEMCRD_PORTS * MEMCRD_SLOTS) {
                gMemCrdManager.scanned = 0;
            }
        }
    }
}

STATIC s32 MemCrd_GetInfo(s32 port, s32 slot)
{
    MemCrdSlot *info = &gMemCrdManager.slots[port][slot];

    if (sceMcGetInfo(port, slot, &gMemCrdManager.infoType, &gMemCrdManager.infoFree, &gMemCrdManager.infoFormatted) == 0) {
        gMemCrdManager.busy = 1;
        gMemCrdManager.port = port;
        gMemCrdManager.slot = slot;
        gMemCrdManager.running = MEMCRD_CMD_GET_INFO;
        info->state = MEMCRD_SLOT_BUSY;
        return 1;
    }
    return 0;
}

STATIC MemCrdError MemCrd_CheckCommonErrors(s32 port, s32 slot)
{
    MemCrdError error = MemCrd_CheckStatusErrors();

    if (error == MEMCRD_OK) {
        if (port < 0 || port >= MEMCRD_PORTS) {
            return MEMCRD_BAD_PORT;
        }
        if (slot < 0 || slot >= MEMCRD_SLOTS) {
            return MEMCRD_BAD_SLOT;
        }
        if (gMemCrdManager.slots[port][slot].type == MEMCRD_TYPE_NONE) {
            return MEMCRD_NO_CARD;
        }
        error = MEMCRD_OK;
    }
    return error;
}

STATIC MemCrdError MemCrd_CheckStatusErrors(void)
{
    if (gMemCrd_inited == 1) {
        if (gMemCrdManager.lastStatus == MEMCRD_STATUS_PENDING) {
            return MEMCRD_PENDING;
        }
        if (gMemCrdManager.lastStatus == MEMCRD_STATUS_RUNNING) {
            return MEMCRD_BUSY;
        }
        return MEMCRD_OK;
    }
    return MEMCRD_NOT_INITIALIZED;
}

MemCrdError MemCrd_Format(s32 port, s32 slot)
{
    MemCrdError error = MemCrd_CheckCommonErrors(port, slot);

    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_FORMAT;
        gMemCrdManager.nextPort = port;
        gMemCrdManager.nextSlot = slot;
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

MemCrdError MemCrd_OpenFile(s32 port, s32 slot, const char *path, s32 mode, s32 *file)
{
    MemCrdError error = MemCrd_CheckCommonErrors(port, slot);

    if (error == MEMCRD_OK && strlen(path) > sizeof(gMemCrdManager.path) - 1) {
        error = MEMCRD_PATH_TOO_LONG;
    }
    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_OPEN;
        gMemCrdManager.nextPort = port;
        gMemCrdManager.nextSlot = slot;
        strcpy(gMemCrdManager.path, path);
        gMemCrdManager.mode = mode;
        gMemCrdManager.fileOut = file;
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

MemCrdError MemCrd_CloseFile(s32 file)
{
    MemCrdError error = MemCrd_CheckStatusErrors();

    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_CLOSE;
        gMemCrdManager.file = file;
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

MemCrdError MemCrd_ReadFile(s32 file, void *dst, s32 size, s32 *result)
{
    MemCrdError error = MemCrd_CheckStatusErrors();

    if (error == MEMCRD_OK && (s32)dst % 64) {
        error = MEMCRD_BAD_ALIGNMENT;
    }
    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_READ;
        gMemCrdManager.file = file;
        gMemCrdManager.buffer = dst;
        gMemCrdManager.size = size;
        gMemCrdManager.sizeDone = result;
        if (result) {
            *result = 0;
        }
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

MemCrdError MemCrd_WriteFile(s32 file, void *src, s32 size, s32 *result, s32 flush)
{
    MemCrdError error = MemCrd_CheckStatusErrors();

    if (error == MEMCRD_OK && (s32)src % 64) {
        error = MEMCRD_BAD_ALIGNMENT;
    }
    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_WRITE;
        gMemCrdManager.file = file;
        gMemCrdManager.buffer = src;
        gMemCrdManager.size = size;
        gMemCrdManager.flush = flush;
        gMemCrdManager.sizeDone = result;
        if (result) {
            *result = 0;
        }
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

MemCrdError MemCrd_FlushFile(s32 file)
{
    MemCrdError error = MemCrd_CheckStatusErrors();

    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_FLUSH;
        gMemCrdManager.file = file;
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

MemCrdError MemCrd_DeleteFile(s32 port, s32 slot, const char *path)
{
    MemCrdError error = MemCrd_CheckCommonErrors(port, slot);

    if (error == MEMCRD_OK && strlen(path) > sizeof(gMemCrdManager.path) - 1) {
        error = MEMCRD_PATH_TOO_LONG;
    }
    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_DELETE;
        gMemCrdManager.nextPort = port;
        gMemCrdManager.nextSlot = slot;
        strcpy(gMemCrdManager.path, path);
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

MemCrdError MemCrd_MakeDir(s32 port, s32 slot, const char *path)
{
    MemCrdError error = MemCrd_CheckCommonErrors(port, slot);

    if (error == MEMCRD_OK && strlen(path) > sizeof(gMemCrdManager.path) - 1) {
        error = MEMCRD_PATH_TOO_LONG;
    }
    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_MAKE_DIR;
        gMemCrdManager.nextPort = port;
        gMemCrdManager.nextSlot = slot;
        strcpy(gMemCrdManager.path, path);
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

MemCrdError MemCrd_ChangeDir(s32 port, s32 slot, const char *path, void *directory)
{
    MemCrdError error = MemCrd_CheckCommonErrors(port, slot);

    if (error == MEMCRD_OK && strlen(path) > sizeof(gMemCrdManager.path) - 1) {
        error = MEMCRD_PATH_TOO_LONG;
    }
    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_CHANGE_DIR;
        gMemCrdManager.nextPort = port;
        gMemCrdManager.nextSlot = slot;
        strcpy(gMemCrdManager.path, path);
        gMemCrdManager.directory = directory;
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

MemCrdError MemCrd_GetDir(s32 port, s32 slot, const char *path, s32 mode, s32 max, void *entries, s32 *count)
{
    MemCrdError error = MemCrd_CheckCommonErrors(port, slot);

    if (error == MEMCRD_OK && strlen(path) > sizeof(gMemCrdManager.path) - 1) {
        error = MEMCRD_PATH_TOO_LONG;
    }
    if (error == MEMCRD_OK) {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_PENDING;
        gMemCrdManager.next = MEMCRD_CMD_GET_DIR;
        gMemCrdManager.nextPort = port;
        gMemCrdManager.nextSlot = slot;
        strcpy(gMemCrdManager.path, path);
        gMemCrdManager.entries = entries;
        gMemCrdManager.maxEntries = max;
        gMemCrdManager.mode = (u8)mode;
        gMemCrdManager.numEntries = count;
        if (count) {
            *count = 0;
        }
        MemCrd_Update();
    } else {
        gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
        gMemCrdManager.lastError = error;
    }
    return error;
}

STATIC void MemCrd_CheckCmd(void)
{
    s32 result;

    if (gMemCrdManager.lastStatus == MEMCRD_STATUS_PENDING && gMemCrdManager.busy == 0) {
        switch (gMemCrdManager.next) {
        case MEMCRD_CMD_UNFORMAT:
            result = sceMcUnformat(gMemCrdManager.nextPort, gMemCrdManager.nextSlot);
            break;
        case MEMCRD_CMD_FORMAT:
            gMemCrdManager.slots[gMemCrdManager.nextPort][gMemCrdManager.nextSlot].formatted = 0;
            result = sceMcFormat(gMemCrdManager.nextPort, gMemCrdManager.nextSlot);
            break;
        case MEMCRD_CMD_GET_FILE_INFO:
            result = sceMcGetDir(gMemCrdManager.nextPort, gMemCrdManager.nextSlot, gMemCrdManager.path, 0,
                                 gMemCrdManager.maxEntries, gMemCrdManager.entries);
            break;
        case MEMCRD_CMD_SET_FILE_INFO:
            result = sceMcSetFileInfo(gMemCrdManager.nextPort, gMemCrdManager.nextSlot, gMemCrdManager.path,
                                      gMemCrdManager.entries, gMemCrdManager.validInfo);
            break;
        case MEMCRD_CMD_OPEN:
            result = sceMcOpen(gMemCrdManager.nextPort, gMemCrdManager.nextSlot, gMemCrdManager.path, gMemCrdManager.mode);
            break;
        case MEMCRD_CMD_CLOSE:
            result = sceMcClose(gMemCrdManager.file);
            break;
        case MEMCRD_CMD_SEEK:
            result = sceMcSeek(gMemCrdManager.file, gMemCrdManager.offset, gMemCrdManager.origin);
            break;
        case MEMCRD_CMD_READ:
            result = sceMcRead(gMemCrdManager.file, gMemCrdManager.buffer, gMemCrdManager.size);
            break;
        case MEMCRD_CMD_WRITE:
            result = sceMcWrite(gMemCrdManager.file, gMemCrdManager.buffer, gMemCrdManager.size);
            break;
        case MEMCRD_CMD_DELETE:
            result = sceMcDelete(gMemCrdManager.nextPort, gMemCrdManager.nextSlot, gMemCrdManager.path);
            break;
        case MEMCRD_CMD_FLUSH:
            result = sceMcFlush(gMemCrdManager.file);
            break;
        case MEMCRD_CMD_MAKE_DIR:
            result = sceMcMkdir(gMemCrdManager.nextPort, gMemCrdManager.nextSlot, gMemCrdManager.path);
            break;
        case MEMCRD_CMD_CHANGE_DIR:
            result = sceMcChdir(gMemCrdManager.nextPort, gMemCrdManager.nextSlot, gMemCrdManager.path, gMemCrdManager.directory);
            break;
        case MEMCRD_CMD_GET_DIR:
            result = sceMcGetDir(gMemCrdManager.nextPort, gMemCrdManager.nextSlot, gMemCrdManager.path, gMemCrdManager.mode,
                                 gMemCrdManager.maxEntries, gMemCrdManager.entries);
            break;
        case MEMCRD_CMD_RENAME:
            result = sceMcRename(gMemCrdManager.nextPort, gMemCrdManager.nextSlot, gMemCrdManager.oldPath, gMemCrdManager.path);
            break;
        case MEMCRD_CMD_GET_SPACE:
            result = sceMcGetEntSpace(gMemCrdManager.nextPort, gMemCrdManager.nextSlot, gMemCrdManager.path);
            break;
        default:
            result = -1;
            break;
        }
        if (result == 0) {
            gMemCrdManager.busy = 1;
            gMemCrdManager.port = gMemCrdManager.nextPort;
            gMemCrdManager.slot = gMemCrdManager.nextSlot;
            gMemCrdManager.running = gMemCrdManager.next;
            gMemCrdManager.slots[gMemCrdManager.nextPort][gMemCrdManager.nextSlot].state = MEMCRD_SLOT_BUSY;
            gMemCrdManager.lastStatus = MEMCRD_STATUS_RUNNING;
        } else {
            gMemCrdManager.lastStatus = MEMCRD_STATUS_FAILED;
            gMemCrdManager.lastError = MEMCRD_NOT_STARTED;
        }
    }
}

s32 MemCrd_GetNewDirClusterSize(MemCrd_DirSize *used)
{
    s32 clusters;
    s32 i;

    if (used->numFiles < 0 || used->numFiles > 18) {
        clusters = -1;
    } else {
        clusters = 2;
        if (used->numFiles) {
            clusters += (used->numFiles + 1) / 2;
        }
        for (i = 0; i < used->numFiles; i++) {
            clusters += (used->size[i] + 1023) / 1024;
        }
    }
    return clusters;
}

void MemCrd_ScanAllSlots(void)
{
    gMemCrdManager.command = 2;
}

s32 MemCrd_SlotsLeftToScan(void)
{
    return gMemCrdManager.command;
}

MemCrdSlot *MemCrd_GetSlotInfo(s32 port, s32 slot)
{
    if (gMemCrd_inited == 1) {
        if (port >= 0 && port < MEMCRD_PORTS && slot >= 0 && slot < MEMCRD_SLOTS) {
            return &gMemCrdManager.slots[port][slot];
        }
    }
    return NULL;
}

u16 MemCrd_AsciiToSjis(u8 c)
{
    union {
        u16 code;
        s8 bytes[2];
    } sjis;
    u8 range = 0;
    u8 other = 0;
    s32 code;
    s8 first;

    if (c >= 0x20 && c < 0x30) {
        other = 1;
    } else if (c >= 0x30 && c < 0x3A) {
        range = 0;
    } else if (c >= 0x3A && c < 0x41) {
        other = 11;
    } else if (c >= 0x41 && c < 0x5B) {
        range = 1;
    } else if (c >= 0x5B && c < 0x61) {
        other = 37;
    } else if (c >= 0x61 && c < 0x7B) {
        range = 2;
    } else if (c >= 0x7B && c < 0x7F) {
        other = 63;
    } else {
        return 0;
    }
    if (other) {
        code = ascii_k_table[c - 0x20 - (other - 1)];
    } else {
        code = c + ascii_table[range].sjis - ascii_table[range].ascii;
    }
    sjis.code = code;
    first = sjis.bytes[0];
    sjis.bytes[0] = sjis.bytes[1];
    sjis.bytes[1] = first;
    return sjis.code;
}
