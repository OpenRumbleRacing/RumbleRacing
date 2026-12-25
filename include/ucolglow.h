/*
 * This file declares the list of glows that the game draws in the current frame. A glow has a
 * position, two colors, two radii, an angle and a shape. An inline function adds a glow to the
 * list, and a macro makes the packed color. The effect modules and the front end use this file
 * to show glows.
 */

#ifndef UCOLGLOW_H
#define UCOLGLOW_H
#include "types.h"

#include "vu0.h"

typedef struct {
    s32 x, y, z;
    u32 flags;
} GlowVertex;

typedef struct {
    Vec4 position;
    u32  innerColor;
    u32  outerColor;
    f32  innerRadius;
    f32  outerRadius;
    f32  angle;
    u8   onTop;
    u8   shape;
    u8   sorted;
    u8   unk_27[9];
} GlowDef;
ASSERT_SIZE(GlowDef, 0x30);

#define MAX_GLOWS 160

typedef struct {
    GlowDef defs[MAX_GLOWS];
    s32     count;
} GlowDefList;
ASSERT_SIZE(GlowDefList, 0x1E10);

extern GlowDefList *gCurrentGlowDefsThisFrame;

#define COLGLOW_CLAMP(x) ((x) > 1.0f ? 1.0f : (x))
#define ColGlow_PackColor(color)                                   \
    ((FloatToInt(255.0f * COLGLOW_CLAMP((color)->x)) & 0xFF) |       \
     (FloatToInt(255.0f * COLGLOW_CLAMP((color)->y)) & 0xFF) << 8 |  \
     (FloatToInt(255.0f * COLGLOW_CLAMP((color)->z)) & 0xFF) << 16 | \
     (FloatToInt(255.0f * COLGLOW_CLAMP((color)->w)) & 0xFF) << 25)

#ifdef VERSION_RELEASE
static inline void ColGlow_Add(Vec4 *position, u32 innerColor, u32 outerColor, f32 innerRadius, f32 outerRadius,
                               s32 shape, f32 angle, u8 onTop, u8 sorted)
#else
static inline void ColGlow_AddPacked(Vec4 *position, u32 innerColor, u32 outerColor, f32 innerRadius, f32 outerRadius,
                                     s32 shape, f32 angle, u8 onTop)
#endif
{
    if (gCurrentGlowDefsThisFrame->count < MAX_GLOWS) {
        GlowDef *def = &gCurrentGlowDefsThisFrame->defs[gCurrentGlowDefsThisFrame->count++];

        def->innerColor = innerColor;
        def->outerColor = outerColor;
        CopyQuad(&def->position, position);
        def->innerRadius = innerRadius;
        def->outerRadius = outerRadius;
        def->angle = angle;
        def->onTop = onTop;
#ifdef VERSION_RELEASE
        def->sorted = sorted;
#endif
        def->shape = shape;
    }
}

#ifdef VERSION_RELEASE
#define ColGlow_AddPacked(position, innerColor, outerColor, innerRadius, outerRadius, shape, angle, onTop) \
    ColGlow_Add(position, innerColor, outerColor, innerRadius, outerRadius, shape, angle, onTop, 0)
#define ColGlow_AddSorted(position, innerColor, outerColor, innerRadius, outerRadius, shape, angle, onTop) \
    ColGlow_Add(position, innerColor, outerColor, innerRadius, outerRadius, shape, angle, onTop, 1)
#else
#define ColGlow_AddSorted ColGlow_AddPacked
#endif

#endif
