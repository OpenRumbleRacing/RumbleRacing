/*
 * This file declares the data of the memory card module. It contains the error codes, the
 * command numbers, the status values and the structure of the memory card manager. The
 * memory card module and the front end use these declarations.
 */

#ifndef LLMEMCRD_H
#define LLMEMCRD_H
#include "types.h"

#pragma enumsalwaysint off
typedef enum {
    MEMCRD_OK                = 0x00,
    MEMCRD_NOT_INITIALIZED   = 0x01,
    MEMCRD_BAD_PORT          = 0x02,
    MEMCRD_BAD_SLOT          = 0x03,
    MEMCRD_NO_CARD           = 0x04,
    MEMCRD_PENDING           = 0x05,
    MEMCRD_BUSY              = 0x06,
    MEMCRD_PATH_TOO_LONG     = 0x07,
    MEMCRD_FORMAT_FAILED     = 0x08,
    MEMCRD_UNFORMAT_FAILED   = 0x09,
    MEMCRD_SYNC_FAILED       = 0x0A,
    MEMCRD_NOT_STARTED       = 0x0B,
    MEMCRD_NO_FILE           = 0x0C,
    MEMCRD_NOT_FORMATTED     = 0x0D,
    MEMCRD_CARD_FULL         = 0x0E,
    MEMCRD_TOO_MANY_OPEN     = 0x0F,
    MEMCRD_CANNOT_CREATE     = 0x10,
    MEMCRD_ACCESS_DENIED     = 0x11,
    MEMCRD_BAD_FILE          = 0x12,
    MEMCRD_CANNOT_DELETE     = 0x13,
    MEMCRD_NOT_EMPTY         = 0x14,
    MEMCRD_BAD_ALIGNMENT     = 0x15,
    MEMCRD_WRONG_SIZE        = 0x16,
    MEMCRD_CARD_FULL_WRITING = 0x17,
    MEMCRD_CANNOT_READ       = 0x18,
    MEMCRD_CANNOT_WRITE      = 0x19,
    MEMCRD_CANNOT_MAKE_DIR   = 0x1A,
    MEMCRD_NO_DIR            = 0x1B
} BYTE_ENUM MemCrdError;

typedef enum {
    MEMCRD_STATUS_NONE, MEMCRD_STATUS_PENDING, MEMCRD_STATUS_RUNNING, MEMCRD_STATUS_FAILED, MEMCRD_STATUS_DONE
} BYTE_ENUM MemCrdStatus;

typedef enum { MEMCRD_TYPE_NONE, MEMCRD_TYPE_PS1, MEMCRD_TYPE_PS2, MEMCRD_TYPE_PDA } BYTE_ENUM MemCrdType;

typedef enum { MEMCRD_SLOT_EMPTY, MEMCRD_SLOT_BUSY, MEMCRD_SLOT_READY } BYTE_ENUM MemCrdSlotState;

typedef enum {
    MEMCRD_CMD_NONE, MEMCRD_CMD_GET_INFO, MEMCRD_CMD_OPEN, MEMCRD_CMD_CLOSE, MEMCRD_CMD_SEEK,
    MEMCRD_CMD_READ, MEMCRD_CMD_WRITE, MEMCRD_CMD_FLUSH, MEMCRD_CMD_MAKE_DIR, MEMCRD_CMD_CHANGE_DIR,
    MEMCRD_CMD_GET_DIR, MEMCRD_CMD_GET_FILE_INFO, MEMCRD_CMD_SET_FILE_INFO, MEMCRD_CMD_DELETE,
    MEMCRD_CMD_FORMAT, MEMCRD_CMD_UNFORMAT, MEMCRD_CMD_GET_SPACE, MEMCRD_CMD_RENAME
} BYTE_ENUM MemCrdCommand;
#pragma enumsalwaysint reset

typedef struct {
    MemCrdSlotState state;
    MemCrdType type;
    s32 port;
    s32 slot;
    s32 free;
    s32 formatted;
} MemCrdSlot;
ASSERT_SIZE(MemCrdSlot, 0x14);

#define MEMCRD_PORTS 2
#define MEMCRD_SLOTS 1

typedef struct {
    s32 busy;
    s32 port;
    s32 slot;
    s32 command;
    s32 infoType;
    s32 infoFree;
    s32 infoFormatted;
    MemCrdCommand running;
    s32 scanned;
    MemCrdStatus lastStatus;
    MemCrdError lastError;
    u8  unk_26[2];
    MemCrdCommand next;
    s32 nextPort;
    s32 nextSlot;
    s32 file;
    void *buffer;
    s32 size;
    s32 *sizeDone;
    char path[0x400];
    char oldPath[0x400];
    s32 maxEntries;
    void *entries;
    s32 mode;
    s32 *fileOut;
    s32 validInfo;
    s32 offset;
    s32 origin;
    s32 *offsetOut;
    s32 flush;
    void *directory;
    s32 unk_86C;
    s32 *numEntries;
    s32 *space;
    MemCrdSlot slots[MEMCRD_PORTS][MEMCRD_SLOTS];
} MemCrdManager;
ASSERT_SIZE(MemCrdManager, 0x8A0);

s8   MemCrd_GetLastCommandStatus(void);
void MemCrd_ScanAllSlots(void);

#endif
