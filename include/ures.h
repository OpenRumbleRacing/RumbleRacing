/*
 * This file declares the resource list of URes.c. A resource is a block of game data in
 * memory, for example a model, and two keys identify it. The file declares the functions
 * that add, find and remove a resource. It also declares the functions that find a data
 * chunk in a memory buffer.
 */

#ifndef URES_H
#define URES_H
#include "types.h"

typedef struct Resource {
    void *data;
    s32  actorID;
    void (*destroy)(struct Resource *);
    struct Resource *next;
    struct Resource *prev;
    s32  unk_14;
    s32  flags;
    s32  key1;
    s32  key2;
    u32  size;
    s32  scripts[3];
} Resource;

typedef struct {
    s32 stream;
    s32 begun;
    s32 ended;
    s32 car;
} LoadingResource;

extern LoadingResource gResourceContext;

typedef struct {
    u32 tag;
    u32 size;
    s32 id;
} ResChunk;

void      Resources_InitModule(void);
s32       Resources_IsAlreadyThere(Resource *res);
void      Resources_Del(Resource *res);
void      Resources_CloseModule(void);
void     *Resources_GetDataInBuffer(void *buf, u32 size, u32 tag, s32 id);
ResChunk *Resources_GetChunkInBuffer(void *buf, u32 size, u32 tag, s32 id);
void      Resources_UpdateOldResourceTime(Resource *res);
void      Resources_Add(Resource *res);
Resource *Resources_Get(s32 key1, s32 key2);
#ifdef VERSION_RELEASE
Resource *Resources_Find(s32 key1, s32 key2);
#endif

#endif
