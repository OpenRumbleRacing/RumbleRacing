/*
 * This file declares the font code of UFont.c. It gives the structure of a text packet,
 * which contains one string and its position, scale, color, alignment and shadow. It also
 * gives the font manager, which keeps the fonts, the string queues and the current text
 * settings. Other files use its functions to set how the game draws text.
 */

#ifndef UFONT_H
#define UFONT_H
#include "types.h"
#include "llfont.h"

#pragma enumsalwaysint off
typedef enum { FO_ADD_QUEUE, FO_ADD_DRAW } BYTE_ENUM FO_AddMode;
typedef enum { FO_ENVELOPE_OFF, FO_ENVELOPE_ON } BYTE_ENUM FO_EnvelopeUsage;
typedef enum { FO_COLOR_DEFAULT = 11, FO_COLOR_CUSTOM = 18 } BYTE_ENUM FO_ColorIndex;
typedef enum { FO_ADVANCE_GLYPH, FO_ADVANCE_FIXED } BYTE_ENUM FO_AdvanceMode;
#pragma enumsalwaysint reset
ASSERT_SIZE(FO_AddMode, 1);
ASSERT_SIZE(FO_ColorIndex, 1);

typedef struct {
    f32 start;
    f32 end;
    f32 invLength;
} FO_EnvelopeInterval;

typedef struct {
    f32 start;
    u8  color[4];
    f32 invWidth;
} FO_WidthSection;

typedef struct {
    u32 rgba;
} FO_Color;

typedef struct {
    FO_EnvelopeInterval interval;
    FO_EnvelopeUsage useEnvelope;
    FO_WidthSection sections[4];
    FO_WidthSection heightSections[2];
    FO_Color        color;
    s32             viewX;
    s32             viewY;
    s32             viewW;
    s32             viewH;
    f32             x;
    f32             y;
    f32             fSpacingScale;
    f32             fScaleX;
    f32             fScaleY;
    f32             fbRatioX;
    f32             fbRatioY;
    f32             zone[4];
    s32             textMode;
    s32             font;
    FO_ColorIndex   colorIndex;
    u8              zoneEnabled;
    FO_AdvanceMode        advanceMode;
    f32             fixedAdvance;
    f32             angle;
    f32             alignX;
    f32             alignY;
    FO_ColorIndex   shadowColorIndex;
    FO_Color        shadowColor;
    f32             shadowX;
    f32             shadowY;
    char            string[0x100];
} FO_Packet;
ASSERT_SIZE(FO_Packet, 0x1C4);

typedef struct {
    FO_Packet packets[256];
    s32       count;
} FO_PacketList;
ASSERT_SIZE(FO_PacketList, 0x1C404);

#ifdef VERSION_RELEASE
#define NUM_FONTS 10
#else
#define NUM_FONTS 11
#endif

typedef struct {
    s32            cluts[3];
    FO_Font       *spFonts[NUM_FONTS];
    FO_PacketList *spPacketLists;
    s32            unk_3C;
    FO_Packet      current;
    FO_AddMode     addMode;
    u8             unk_205[3];
} FO_FontMgr;
ASSERT_SIZE(FO_FontMgr, 0x1DC + NUM_FONTS * 4);

extern FO_FontMgr *FO_sgspCurrentFontMgr;

void FO_vSetCurrentScaleFactor(f32 fScaleX, f32 fScaleY);
void FO_vSetCurrentSpacingScaleFactor(f32 fScale);
void FO_vSetCurrentTextMode(s32 mode);
void FO_vSetCurrentAddMode(FO_AddMode mode);
FO_AddMode FO_eGetCurrentAddMode(void);
void FO_vSetCurrentViewport(s32 x, s32 y, s32 w, s32 h);
void FO_vLoadDefaultFont(s32 font);
void FO_vInitModule(void);
void FO_vCloseModule(void);
void FO_vFreeFontID(s32 font);
void FO_vSetCurrentFont(s32 font);
void FO_vAddAllToMainDisplayList(void);
void FO_vSetCurrentFrameBufferRatios(f32 x, f32 y);
f32 FO_fGetStringSize(const char *string);
s32 FO_iGetStringLines(const char *string);
void FO_vEnableDisplayZone(s32 on);
void FO_vSetCurrentDisplayZone(f32 x, f32 y, f32 w, f32 h);
void FO_vSetCurrentEnvelopeUsage(s32 on);
void FO_vSetWidthEnvelopeSectionEntry(u8 index, f32 start, const f32 *color);

#endif
