/*
 * This file shows an error screen when the game cannot continue. It resets the graphics
 * hardware and draws text with its own font, without the usual draw code. If the caller
 * gives lines of text, the screen shows these lines. If not, the screen shows the processor
 * registers and the cause of the exception. Then the program stops in an endless loop.
 */

#include "ps2hw.h"
#include "sce.h"

#define TEXT_ROWS    25
#define TEXT_COLUMNS 80

#define GIF_STAT     (*(volatile u32 *)0x10003020)
#define GIF_FIFO     (*(volatile u128 *)0x10006000)
#define GS_PMODE     (*(volatile u64 *)0x12000000)
#define GS_SMODE2    (*(volatile u64 *)0x12000020)
#define GS_DISPFB2   (*(volatile u64 *)0x12000090)
#define GS_DISPLAY2  (*(volatile u64 *)0x120000A0)
#define GS_BGCOLOR   (*(volatile u64 *)0x120000E0)

extern u32 _textColorTable[TEXT_ROWS * TEXT_COLUMNS];
extern u8  _tex4data[0x2000];
extern u8  _tex4clut[0x40];
extern u32 _textBackgroundColor;
extern u8  _textCharTable[TEXT_ROWS * TEXT_COLUMNS];
extern u8  _textTransTable[256];
extern u8  _hexdigit[16];
extern u8 *_causeDescription[32];
extern u128 ExceptionBuffer[48];
#define EXCEPTION_WORD(i) (*(u64 *)&ExceptionBuffer[i])

extern u8 (*gSpecialInfoBuffer)[TEXT_COLUMNS];
extern s32 gSpecialInfoBufferLineNumber;

void sceDmaReset(s32 mode);
void sceDevVif0Reset(void);
void sceDevVu0Reset(void);
void sceDevVif1Reset(void);
void sceDevVu1Reset(void);

STATIC void setDefDrawEnv(u64 *packet)
{
    packet[0] = 0x1000000000008009;
    packet[1] = 0xFFFFFFFFFFFFFFFE;
    packet[2] = 0xA0000;
    packet[3] = GS_FRAME_1;
    packet[4] = 0;
    packet[5] = GS_SCANMSK;
    packet[6] = 0x00E0000002800000;
    packet[7] = GS_SCISSOR_1;
    packet[8] = 0;
    packet[9] = GS_TEST_1;
    packet[10] = 0;
    packet[11] = GS_XYOFFSET_1;
    packet[12] = 1;
    packet[13] = GS_COLCLAMP;
    packet[14] = 0;
    packet[15] = GS_DTHE;
    packet[16] = 0;
    packet[17] = GS_FBA_1;
    packet[18] = 1;
    packet[19] = GS_PRMODECONT;
}

STATIC void setDefTexEnv(u64 *packet)
{
    packet[0] = 0x1000000000008005;
    packet[1] = 0xFFFFFFFFFFFFFFFE;
    packet[2] = 0x20011805DD4088C1;
    packet[3] = GS_TEX0_1;
    packet[4] = 0x200;
    packet[5] = GS_TEX1_1;
    packet[6] = 0x44;
    packet[7] = GS_ALPHA_1;
    packet[8] = 0x000002000020000A;
    packet[9] = GS_CLAMP_1;
    packet[10] = 0;
    packet[11] = GS_PABE;
}

STATIC void DrawSync(s32 mode)
{
    while (GIF_STAT >> 24 & 0x1F) {
    }
}

STATIC void DrawPrim(void *packet)
{
    s32 n = *(u16 *)packet & 0x7FFF;
    s32 i;
    u128 *from = packet;

    DrawSync(0);
    for (i = 0; i < n + 1; i++) {
        GIF_FIFO = *from;
        DrawSync(0);
        from++;
    }
}

typedef struct {
    u64 tag[2];
    s64 data;
    u64 reg;
} EndPacket;

STATIC void downloadImage(u128 *image, s32 dbp, s32 dbw, s32 dpsm, s32 width, s32 height, s32 size)
{
    u64 tag[4];
    u64 start[10];
    EndPacket end;
    s32 n = size / 2;
    s32 i;

    start[0] = 0x1000000000008004;
    start[1] = 0xFFFFFFFFFFFFFFFE;
    start[2] = (s64)dbp << 32 | (s64)dbw << 48 | (s64)dpsm << 56;
    start[3] = GS_BITBLTBUF;
    start[4] = 0;
    start[5] = GS_TRXPOS;
    start[6] = (s64)width | (s64)height << 32;
    start[7] = GS_TRXREG;
    start[8] = 0;
    start[9] = GS_TRXDIR;
    DrawPrim(start);
    tag[0] = (s64)n | 0x0800000000008000;
    tag[1] = 0xFFFFFFFFFFFFFFFF;
    DrawSync(0);
    GIF_FIFO = *(u128 *)tag;
    for (i = 0; i < n; i++) {
        GIF_FIFO = *image;
        DrawSync(0);
        image++;
    }
    end.tag[0] = 0x1000000000008001;
    end.tag[1] = 0xFFFFFFFFFFFFFFFE;
    end.data = -1;
    end.reg = GS_TEXFLUSH;
    DrawPrim(&end);
}

STATIC void TextPrintCharAt(u8 c, s32 x, s32 y)
{
    _textCharTable[x + y * TEXT_COLUMNS] = _textTransTable[c];
}

STATIC void TextPrintStringAt(u8 *string, s32 x, s32 y)
{
    while (*string) {
        TextPrintCharAt(*string, x, y);
        string++;
        x++;
    }
}

STATIC void TextClear(void)
{
    s32 i;
    u32 *color = _textColorTable;
    u8 *text = _textCharTable;

    for (i = 0; i < TEXT_ROWS * TEXT_COLUMNS; i++) {
        *text++ = ' ';
        *color++ = 0x80808080;
    }
}

STATIC void TextRedraw(void)
{
    u64 letter[12];
    u64 background[8];
    u64 texEnv[12];
    u8 *text = _textCharTable;
    u32 *color = _textColorTable;
    s32 y;
    s32 x;
    u32 rgba;
    s32 u;
    s32 v;
    s32 c;

    background[0] = 0x1003400000008003;
    background[1] = 0xFFFFFFFFFFFFFFFE;
    background[2] = _textBackgroundColor;
    background[3] = GS_RGBAQ;
    background[4] = 0;
    background[5] = GS_XYZ2;
    background[6] = 0x0E002800;
    background[7] = GS_XYZ2;
    DrawPrim(background);
    setDefTexEnv(texEnv);
    DrawPrim(texEnv);
    for (y = 0; y < TEXT_ROWS; y++) {
        for (x = 0; x < TEXT_COLUMNS; x++) {
            c = *text++;
            rgba = *color++;
            u = (c & 0xF) * 8;
            v = (c & 0xF0) >> 1;
            letter[0] = 0x108B400000008005;
            letter[1] = 0xFFFFFFFFFFFFFFFE;
            letter[2] = rgba;
            letter[3] = GS_RGBAQ;
            letter[4] = (s64)(u << 4) | (s64)(v << 4) << 16;
            letter[5] = GS_UV;
            letter[6] = (s64)(x * 8 << 4) | (s64)(y * 8 + 12 << 4) << 16;
            letter[7] = GS_XYZ2;
            letter[8] = (s64)(u + 8 << 4) | (s64)(v + 8 << 4) << 16;
            letter[9] = GS_UV;
            letter[10] = (s64)((x + 1) * 8 << 4) | (s64)((y + 1) * 8 + 12 << 4) << 16;
            letter[11] = GS_XYZ2;
            DrawPrim(letter);
        }
    }
}

STATIC void TextAlert64(s32 x, s32 y, u64 value)
{
    s32 shift;

    for (shift = 60; shift >= 0; shift -= 4) {
        TextPrintCharAt(_hexdigit[(s32)(value >> shift & 0xF)], x, y);
        x++;
    }
}

STATIC void TextReset(void)
{
    u64 drawEnv[20];

    sceDmaReset(1);
    sceDevVif0Reset();
    sceDevVu0Reset();
    sceDevVif1Reset();
    sceDevVu1Reset();
    sceGsResetPath();
    GS_PMODE = 0x66;
    GS_SMODE2 = 3;
    GS_DISPFB2 = 0x1400;
    GS_DISPLAY2 = 0x001BF9FF0183227C;
    GS_BGCOLOR = 0xFFFFFF;
    setDefDrawEnv(drawEnv);
    DrawPrim(drawEnv);
    GS_BGCOLOR = 0xFF;
    downloadImage((u128 *)_tex4clut, 0x8C0, 1, 0, 8, 2, 8);
    GS_BGCOLOR = 0xFF00;
    downloadImage((u128 *)_tex4data, 0x8C1, 2, 0x14, 128, 128, 0x400);
    GS_BGCOLOR = 0xFF0000;
    TextClear();
    GS_BGCOLOR = 0xFFFF00;
}

void ExceptionAlert(void)
{
    s32 i;
    s32 j;

    TextReset();
    if (gSpecialInfoBuffer) {
        for (i = 0; i < gSpecialInfoBufferLineNumber; i++) {
            TextPrintStringAt(*gSpecialInfoBuffer, 4, i);
            gSpecialInfoBuffer++;
        }
    } else {
        TextPrintStringAt((u8 *)"Screen Of Death!", 0x20, 0);
        for (i = 0; i < 4; i++) {
            for (j = 0; j < 8; j++) {
                TextAlert64(5 + i * 18, 2 + j, EXCEPTION_WORD(i * 8 + j + 16));
            }
        }
        TextPrintStringAt((u8 *)"code    :", 5, 11);
        TextAlert64(0x17, 11, EXCEPTION_WORD(0));
        TextPrintStringAt((u8 *)"id      :", 0x29, 11);
        TextAlert64(0x3B, 11, EXCEPTION_WORD(8));
        TextPrintStringAt((u8 *)"EPC     :", 5, 13);
        TextAlert64(0x17, 13, EXCEPTION_WORD(1));
        TextPrintStringAt((u8 *)"VBADADDR:", 0x29, 13);
        TextAlert64(0x3B, 13, EXCEPTION_WORD(2));
        TextPrintStringAt((u8 *)"CAUSE   :", 5, 15);
        TextAlert64(0x17, 15, EXCEPTION_WORD(3));
        TextPrintStringAt((u8 *)"STATUS  :", 0x29, 15);
        TextAlert64(0x3B, 15, EXCEPTION_WORD(4));
        TextPrintStringAt((u8 *)"REV     :", 5, 17);
        TextAlert64(0x17, 17, EXCEPTION_WORD(5));
        TextPrintStringAt((u8 *)"ENTRYHI :", 0x29, 17);
        TextAlert64(0x3B, 17, EXCEPTION_WORD(7));
        TextPrintStringAt(_causeDescription[*(s32 *)&ExceptionBuffer[0]], 5, 19);
    }
    TextRedraw();
    for (;;) {
    }
}

GLOBAL(u32 _textColorTable[TEXT_ROWS * TEXT_COLUMNS]);
GLOBAL(u8 _tex4data[0x2000]);
GLOBAL(u128 ExceptionBuffer[48]);
GLOBAL(u32 _textBackgroundColor);
GLOBAL(u8 _textCharTable[TEXT_ROWS * TEXT_COLUMNS]);
GLOBAL(u8 _hexdigit[16]);
GLOBAL(u8 *_causeDescription[32]);
GLOBAL(u8 _textTransTable[256]);
GLOBAL(u8 _tex4clut[0x40]);
GLOBAL(u8 gSpecialInfoBuffer[0x4]);
GLOBAL(s32 gSpecialInfoBufferLineNumber);
