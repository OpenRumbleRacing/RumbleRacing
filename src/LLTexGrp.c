/*
 * This file keeps the table of the loaded texture groups. Each group has a number, and other
 * modules use this number to get the group. The stream module gives new texture data to this
 * file, and the file loads the group into the table. The file also keeps a number offset for
 * each group and releases the groups when the module stops.
 */

#include "lltexgrp.h"
#include "ucirc.h"
#include "ures.h"

static TG_TextureGroupManager *TG_sgspCurrentTextureGroupManager;

TX_TextureGroup *TX_spDownloadData(Resource *res);

void TX_vFreeTextureGroup(TX_TextureGroup *group);
void TG_vEnableAutomaticTextureGroupIDRelease(s32 on);

void TG_vSetCurrentTextureGroupManager(TG_TextureGroupManager *mgr)
{
    TG_sgspCurrentTextureGroupManager = mgr;
}

TG_TextureGroupManager *TG_spGetCurrentTextureGroupManager(void)
{
    return TG_sgspCurrentTextureGroupManager;
}

void TG_vInitModule(s32 count)
{
    s32 i;

    TG_sgspCurrentTextureGroupManager->entries = Circular_MemAllocFunc(count * sizeof(TG_Entry), 2, 16);
    TG_sgspCurrentTextureGroupManager->count = count;
    for (i = 0; i < count; i++) {
        TG_sgspCurrentTextureGroupManager->entries[i].spGroup = NULL;
        TG_sgspCurrentTextureGroupManager->entries[i].idOffset = 0;
    }
    TG_vEnableAutomaticTextureGroupIDRelease(0);
}

void TG_vCloseModule(void)
{
    s32 i;

    for (i = 0; i < TG_sgspCurrentTextureGroupManager->count; i++) {
        if (TG_sgspCurrentTextureGroupManager->entries[i].spGroup) {
            TX_vFreeTextureGroup(TG_sgspCurrentTextureGroupManager->entries[i].spGroup);
            TG_sgspCurrentTextureGroupManager->entries[i].spGroup = NULL;
        }
    }
    Circular_MemFreeFunc(TG_sgspCurrentTextureGroupManager->entries);
    TG_sgspCurrentTextureGroupManager->entries = NULL;
}

void TG_vEnableAutomaticTextureGroupIDRelease(s32 on)
{
    TG_sgspCurrentTextureGroupManager->autoRelease = on;
}

void TG_vFreeTextureGroupID(s32 id)
{
    TX_vFreeTextureGroup(TG_sgspCurrentTextureGroupManager->entries[id].spGroup);
    TG_sgspCurrentTextureGroupManager->entries[id].spGroup = NULL;
}

void TG_vDownloadData(Resource *res)
{
    s32 id = res->key2;

    TG_sgspCurrentTextureGroupManager->entries[id].spGroup = TX_spDownloadData(res);
}

TX_TextureGroup *TG_spGetTextureGroup(s32 id)
{
    return TG_sgspCurrentTextureGroupManager->entries[id].spGroup;
}

s32 TG_iGetTextureGroupIDOffset(s32 id)
{
    return TG_sgspCurrentTextureGroupManager->entries[id].idOffset;
}

void TG_vSetTextureGroupIDOffset(s32 id, s32 offset)
{
    TG_sgspCurrentTextureGroupManager->entries[id].idOffset = offset;
}

GLOBAL(u8 TG_gsTextureGroupManager[0xC]);
