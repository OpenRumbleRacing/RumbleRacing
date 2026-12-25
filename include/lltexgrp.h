/*
 * This file declares the texture group manager and its functions. The manager keeps a table of
 * texture groups, and other modules use a group number to get a group. Each group also has an
 * offset for its number.
 */

#ifndef LLTEXGRP_H
#define LLTEXGRP_H
#include "types.h"
#include "lltex.h"

typedef struct {
    TX_TextureGroup *spGroup;
    s32   idOffset;
} TG_Entry;

typedef struct {
    TG_Entry *entries;
    s32 count;
    u8 autoRelease;
    u8 unk_09[3];
} TG_TextureGroupManager;
ASSERT_SIZE(TG_TextureGroupManager, 0xC);

void  TG_vSetCurrentTextureGroupManager(TG_TextureGroupManager *mgr);
s32   TG_iGetTextureGroupIDOffset(s32 id);
TG_TextureGroupManager *TG_spGetCurrentTextureGroupManager(void);
TX_TextureGroup *TG_spGetTextureGroup(s32 id);
void  TG_vSetTextureGroupIDOffset(s32 id, s32 offset);

#endif
