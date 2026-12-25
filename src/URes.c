/*
 * This file keeps the list of all resources that the game loads. It adds a resource, finds a
 * resource by its two keys, and removes a resource and its memory. It also finds a data
 * chunk in a buffer by its tag and its number.
 */

#include "ures.h"
#include "ucirc.h"

static Resource *gLastResource;
static Resource *gFirstResource;

void Resources_InitModule(void)
{
    gFirstResource = NULL;
    gLastResource = NULL;
}

void Resources_Add(Resource *res)
{
    res->next = NULL;
    res->prev = NULL;

    if (gLastResource) {
        res->prev = gLastResource;
        gLastResource->next = res;
        gLastResource = res;
    } else {
        gLastResource = res;
        gFirstResource = res;
    }
}

s32 Resources_IsAlreadyThere(Resource *res)
{
    Resource *cur;

    for (cur = gFirstResource; cur; cur = cur->next) {
        if (cur->key1 == res->key1 && cur->key2 == res->key2) {
            break;
        }
    }
    return cur != NULL;
}

void Resources_Del(Resource *res)
{
    if (res->destroy) {
        res->destroy(res);
    }

    if (res->prev) {
        res->prev->next = res->next;
    } else {
        gFirstResource = res->next;
        if (gFirstResource) {
            gFirstResource->prev = NULL;
        }
    }

    if (res->next) {
        res->next->prev = res->prev;
    } else {
        gLastResource = res->prev;
        if (gLastResource) {
            gLastResource->next = NULL;
        }
    }

    Circular_MemFreeFunc(res);
}

void Resources_CloseModule(void)
{
    Resource *next = gFirstResource;

    while (next) {
        Resource *res = next;

        next = next->next;
        Resources_Del(res);
    }
    gFirstResource = NULL;
    gLastResource = NULL;
}

Resource *Resources_Get(s32 key1, s32 key2)
{
    Resource *res;

    for (res = gFirstResource; res; res = res->next) {
        if (res->key1 == key1 && res->key2 == key2) {
            return res;
        }
    }
    return NULL;
}

#ifdef VERSION_RELEASE
Resource *Resources_Find(s32 key1, s32 key2)
{
    Resource *res;

    for (res = gFirstResource; res; res = res->next) {
        if (res->key1 == key1 && res->key2 == key2) {
            return res;
        }
    }
    return NULL;
}
#endif

void *Resources_GetDataInBuffer(void *buf, u32 size, u32 tag, s32 id)
{
    u8 *cur = (u8 *)buf;
    u8 found;

    if (id == 0) {
        return NULL;
    }
    cur = (u8 *)buf;
    found = 0;
    while (!found && (u32)(cur - (u8 *)buf) < size) {
        found = ((ResChunk *)cur)->id == id && ((ResChunk *)cur)->tag == tag;
        if (!found) {
            cur += ((ResChunk *)cur)->size;
        }
    }
    return cur + sizeof(ResChunk);
}

ResChunk *Resources_GetChunkInBuffer(void *buf, u32 size, u32 tag, s32 id)
{
    u8 *cur;
    ResChunk *chunk = NULL;
    u8 found = 0;

    cur = (u8 *)buf;
    while (!found && (u32)(cur - (u8 *)buf) < size) {
        chunk = (ResChunk *)cur;
        found = chunk->id == id && chunk->tag == tag;
        if (!found) {
            cur += chunk->size;
        }
    }
    return chunk;
}

void Resources_UpdateOldResourceTime(Resource *res)
{
    Resource *cur;

    for (cur = gFirstResource; cur; cur = cur->next) {
        if (cur->key1 == res->key1 && cur->key2 == res->key2) {
            break;
        }
    }
    Circular_MemFreeFunc(res);
}
