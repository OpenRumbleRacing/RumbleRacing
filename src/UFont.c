/*
 * This file draws text with the fonts of the game. It loads the fonts and keeps the current
 * text settings, for example the font, the scale, the color and the viewport. Other code
 * sets these values and then adds a string at a position on the screen. The file draws the
 * string immediately, or keeps it in a queue and draws all the queues together later. The
 * menus, the HUD and the debug console use this file.
 */

#include "ufont.h"
#include "ures.h"
#include "ucirc.h"
#include "lllist.h"
#include "clib.h"
#include "llfont.h"

FO_Font *FO_spLoadFontFromStream(void *data, s32 *cluts, u8 arg);
void FO_vFreeCLUTs(s32 *cluts);
void FO_vAddPacketToFontDMASequence(FO_Font *font, FO_Packet *packet, const char *string);
f32  FO_fComputeStringSize(FO_Font *font, FO_Packet *packet, const char *string);
s32  FO_iManageZoneDisplay(FO_Font *font, FO_Packet *packet, s32 draw, const char *string);

#define SCRATCHPAD ((void *)0x70000000)

FO_FontMgr *FO_sgspCurrentFontMgr;

typedef struct {
    u8  unk_000[0x428];
    f32 viewW;
    f32 viewH;
    u8  unk_430[8];
    f32 viewX;
    f32 viewY;
} CameraView;

void FO_vSetCurrentViewport(s32 x, s32 y, s32 w, s32 h);

extern u8 FO_guipDefaultFont[];

void  FO_vParseFontFromStream(s32 font, void *data, u8 arg);

STATIC void FO_vUpdatePacketEnvelopeIntervalData(FO_Packet *packet)
{
    packet->interval.invLength = 1.0f / (packet->interval.end - packet->interval.start);
}

STATIC void FO_vUpdateEnvelopeWidthSectionsData(FO_Packet *packet)
{
    FO_WidthSection *section = packet->sections;
    s32 i;

    for (i = 0; i < 3; i++) {
        section[i].invWidth = 1.0f / (section[i + 1].start - section[i].start);
    }
}

STATIC void FO_vClearPacketLists(void)
{
    s32 i;
    FO_PacketList *lists = FO_sgspCurrentFontMgr->spPacketLists;

    for (i = 0; i < NUM_FONTS; i++) {
        lists->count = 0;
        lists++;
    }
}

void FO_vLoadDefaultFont(s32 font)
{
    FO_sgspCurrentFontMgr->spFonts[font] =
        FO_spLoadFontFromStream(FO_guipDefaultFont, FO_sgspCurrentFontMgr->cluts, 0);
}

void FO_vInitModule(void)
{
    s32 i;
    FO_Packet *packet;

    FO_vCreateCLUTs(FO_sgspCurrentFontMgr->cluts);
    FO_vSetCurrentAddMode(FO_ADD_QUEUE);
    FO_sgspCurrentFontMgr->spPacketLists = Circular_MemAllocFunc(NUM_FONTS * sizeof(FO_PacketList), 2, 16);
    FO_vClearPacketLists();
    packet = &FO_sgspCurrentFontMgr->current;
    packet->fSpacingScale = 1.0f;
    packet->fScaleX = 1.0f;
    packet->fScaleY = 1.0f;
    packet->fbRatioX = 1.0f;
    packet->fbRatioY = 0.5f;
#ifdef VERSION_RELEASE
    packet->font = 0;
#else
    packet->font = 10;
#endif
    packet->colorIndex = FO_COLOR_DEFAULT;
    packet->zoneEnabled = 0;
    packet->textMode = 0;
    packet->viewX = 0;
    packet->viewY = 0;
    packet->viewW = 512;
    packet->viewH = 448;
    packet->advanceMode = FO_ADVANCE_GLYPH;
    packet->fixedAdvance = 1.0f;
    packet->angle = 0.0f;
    packet->alignX = 0.5f;
    packet->alignY = 0.5f;
    packet->useEnvelope = FO_ENVELOPE_OFF;
    packet->interval.start = 0.0f;
    packet->interval.end = 1.0f;
    FO_vUpdatePacketEnvelopeIntervalData(packet);
    for (i = 0; i < NUM_FONTS; i++) {
        FO_sgspCurrentFontMgr->spFonts[i] = NULL;
    }
#ifndef VERSION_RELEASE
    FO_vLoadDefaultFont(10);
#endif
}

void FO_vCloseModule(void)
{
    s32 i;

    for (i = 0; i < NUM_FONTS; i++) {
        if (FO_sgspCurrentFontMgr->spFonts[i]) {
            FO_vFreeFont(FO_sgspCurrentFontMgr->spFonts[i]);
        }
    }
    FO_vFreeCLUTs(FO_sgspCurrentFontMgr->cluts);
    Circular_MemFreeFunc(FO_sgspCurrentFontMgr->spPacketLists);
}

void FO_vParseFontFromStream(s32 font, void *data, u8 arg)
{
    FO_sgspCurrentFontMgr->spFonts[font] =
        FO_spLoadFontFromStream(data, FO_sgspCurrentFontMgr->cluts, arg);
}

void FO_vFreeFontID(s32 font)
{
    FO_vFreeFont(FO_sgspCurrentFontMgr->spFonts[font]);
    FO_sgspCurrentFontMgr->spFonts[font] = NULL;
}

void FO_vSetCurrentFont(s32 font)
{
#ifndef VERSION_RELEASE
    if (font == -1) {
        font = 10;
    }
#endif
    FO_sgspCurrentFontMgr->current.font = font;
}

void FO_vSetCurrentAddMode(FO_AddMode mode)
{
    FO_sgspCurrentFontMgr->addMode = mode;
}

FO_AddMode FO_eGetCurrentAddMode(void)
{
    return FO_sgspCurrentFontMgr->addMode;
}

void FO_vAddStringToDisplayList(const char *string, f32 x, f32 y)
{
    FO_FontMgr *mgr = FO_sgspCurrentFontMgr;
    FO_Packet *current;
    FO_Packet *packet;
    FO_PacketList *list;
    FO_Font *font;
    void *data;
    s32 size;
    s32 i;
    FO_DrawMode drawMode;

    switch (mgr->addMode) {
    case FO_ADD_DRAW:
        font = mgr->spFonts[mgr->current.font];
        mgr->current.x = x;
        mgr->current.y = y;
        current = &mgr->current;
        drawMode = font->drawMode;
        if (mgr->current.useEnvelope || current->angle != 0.0f) {
            font->drawMode = FO_DRAW_STRIPS;
        }
        FO_vStartFontDMASequence(font, SCRATCHPAD);
        FO_vAddPacketToFontDMASequence(font, current, string);
        size = FO_iEndFontDMASequence(font, &data);
        font->drawMode = drawMode;
        if (size) {
            DL_vCopyAndAddDataToDisplayList(data, size);
        }
        break;
    case FO_ADD_QUEUE:
        current = &mgr->current;
        list = &mgr->spPacketLists[mgr->current.font];
        packet = &list->packets[list->count++];
        strcpy(packet->string, string);
        packet->x = x;
        packet->y = y;
        packet->font = current->font;
        packet->colorIndex = current->colorIndex;
        packet->color = current->color;
        packet->fSpacingScale = current->fSpacingScale;
        packet->fScaleX = current->fScaleX;
        packet->fScaleY = current->fScaleY;
        packet->fbRatioX = current->fbRatioX;
        packet->fbRatioY = current->fbRatioY;
        packet->viewX = current->viewX;
        packet->viewY = current->viewY;
        packet->viewW = current->viewW;
        packet->viewH = current->viewH;
        packet->zoneEnabled = current->zoneEnabled;
        if (packet->zoneEnabled) {
            packet->zone[0] = current->zone[0];
            packet->zone[1] = current->zone[1];
            packet->zone[2] = current->zone[2];
            packet->zone[3] = current->zone[3];
        }
        packet->textMode = current->textMode;
        packet->advanceMode = current->advanceMode;
        packet->fixedAdvance = current->fixedAdvance;
        packet->angle = current->angle;
        packet->alignX = current->alignX;
        packet->alignY = current->alignY;
        packet->useEnvelope = current->useEnvelope;
        packet->interval.start = current->interval.start;
        packet->interval.end = current->interval.end;
        FO_vUpdatePacketEnvelopeIntervalData(packet);
        if (packet->useEnvelope) {
            for (i = 0; i < 4; i++) {
                packet->sections[i] = current->sections[i];
            }
            for (i = 0; i < 2; i++) {
                packet->heightSections[i] = current->heightSections[i];
            }
        }
        font = FO_sgspCurrentFontMgr->spFonts[current->font];
        if (current->useEnvelope || current->angle != 0.0f) {
            font->drawMode = FO_DRAW_STRIPS;
        }
        packet->shadowColorIndex = current->shadowColorIndex;
        packet->shadowColor = current->shadowColor;
        packet->shadowX = current->shadowX;
        packet->shadowY = current->shadowY;
        break;
    }
}

void FO_vAddAllToMainDisplayList(void)
{
    s32 i;
    FO_PacketList *list;
    FO_Packet *packet;
    FO_Font *font;
    s32 n;
    s32 size;
    void *data;

    for (i = 0; i < NUM_FONTS; i++) {
        font = FO_sgspCurrentFontMgr->spFonts[i];
        if (font) {
            list = &FO_sgspCurrentFontMgr->spPacketLists[i];
            packet = list->packets;
            n = list->count;
            FO_vStartFontDMASequence(font, NULL);
            while (n) {
                FO_vAddPacketToFontDMASequence(font, packet, NULL);
                packet++;
                n--;
            }
            size = FO_iEndFontDMASequence(font, &data);
            if (size) {
                DL_vCopyAndAddDataToDisplayList(data, size);
            }
            font->drawMode = FO_DRAW_SPRITES;
        }
    }
    FO_vClearPacketLists();
}

void FO_vSetCurrentFrameBufferRatios(f32 x, f32 y)
{
    FO_FontMgr *mgr = FO_sgspCurrentFontMgr;

    mgr->current.fbRatioX = x;
    mgr->current.fbRatioY = y;
}

void FO_vSetCurrentViewport(s32 x, s32 y, s32 w, s32 h)
{
    FO_FontMgr *mgr = FO_sgspCurrentFontMgr;

    mgr->current.viewX = x;
    mgr->current.viewY = y;
    mgr->current.viewW = w;
    mgr->current.viewH = h;
}

void FO_vSetCurrentViewportFromCamera(CameraView *camera)
{
    FO_vSetCurrentViewport(FloatToInt(camera->viewX), FloatToInt(camera->viewY),
                            FloatToInt(camera->viewW), FloatToInt(camera->viewH));
}

void FO_vSetCurrentSpacingScaleFactor(f32 fScale)
{
    FO_sgspCurrentFontMgr->current.fSpacingScale = fScale;
}

void FO_vSetCurrentScaleFactor(f32 fScaleX, f32 fScaleY)
{
    FO_FontMgr *mgr = FO_sgspCurrentFontMgr;

    mgr->current.fScaleX = fScaleX;
    mgr->current.fScaleY = fScaleY;
}

f32 FO_fGetStringSize(const char *string)
{
    FO_FontMgr *mgr = FO_sgspCurrentFontMgr;

    return FO_fComputeStringSize(mgr->spFonts[mgr->current.font], &mgr->current, string);
}

s32 FO_iGetStringLines(const char *string)
{
    FO_FontMgr *mgr = FO_sgspCurrentFontMgr;

    return FO_iManageZoneDisplay(mgr->spFonts[mgr->current.font], &mgr->current, 0, string);
}

void FO_vEnableDisplayZone(s32 on)
{
    FO_sgspCurrentFontMgr->current.zoneEnabled = on;
}

void FO_vSetCurrentTextMode(s32 mode)
{
    FO_sgspCurrentFontMgr->current.textMode = mode;
}

void FO_vSetCurrentDisplayZone(f32 x, f32 y, f32 w, f32 h)
{
    FO_FontMgr *mgr = FO_sgspCurrentFontMgr;

    mgr->current.zone[0] = x;
    mgr->current.zone[1] = y;
    mgr->current.zone[2] = w;
    mgr->current.zone[3] = h;
}

void FO_vDownloadData(Resource *res)
{
    s32 font = res->key2;
    u8 flag = 0;

    if (font & 0x80) {
        flag = 1;
    }
    FO_vParseFontFromStream(font & ~0x80, res->data, flag);
    Circular_MemFreeFunc(res);
}

void FO_vSetCurrentEnvelopeUsage(s32 on)
{
    FO_sgspCurrentFontMgr->current.useEnvelope = on;
}

void FO_vSetWidthEnvelopeSectionEntry(u8 index, f32 start, const f32 *color)
{
    FO_WidthSection *section;
    FO_Packet *packet;

    packet = &FO_sgspCurrentFontMgr->current;
    section = &packet->sections[index];
    section->start = start;
    section->color[0] = 255.0f * color[0];
    section->color[1] = 255.0f * color[1];
    section->color[2] = 255.0f * color[2];
    section->color[3] = 255.0f * color[3];
    FO_vUpdateEnvelopeWidthSectionsData(packet);
}

GLOBAL(u8 FO_gsFontMgr[0x208]);
