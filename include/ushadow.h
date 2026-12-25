/*
 * This file contains the shared code for the shadows on the road. The two shadow modules use
 * it to find the track polygons below an object. The functions calculate the texture
 * coordinates of the shadow from the position on the ground. They reject the polygons that
 * are fully outside the shadow, and they keep the limits of the other polygons.
 */

#ifndef USHADOW_H
#define USHADOW_H
#include "types.h"

#include "lldisst.h"
#include "llobj.h"
#include "ucamera.h"
#include "utrkinfo.h"
#include "vu0extra.h"

typedef struct {
    f32 u;
    f32 unk_04;
    f32 v;
    s32 extra;
} ShadowTexCoord;

typedef struct ShadowPolygon {
    Vec4           vertices[4];
    ShadowTexCoord texCoords[4];
} ShadowPolygon;
ASSERT_SIZE(ShadowPolygon, 0x80);

u8 SH_boComputeShadowAlphaRatio(Camera *camera, Vec4 *position, Vec4 *center, f32 *alpha, u8 *clipping, f32 radius);
s32 VP_iBuildAndAddVUData_TriQuads(void *buffer, s32 size, ShadowPolygon *polygons, s32 count, s32 *color);

static inline void Shadow_SetTex1(s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[1].tex1 = (s64)i << 32 | (s64)l << 19 | 0x60;
    ds->contexts[1].changed |= DS_CTX_TEX1;
}

#ifdef __MWERKS__
static inline void Shadow_Begin(const Vec4 *position, const Vec4 *scale, const Vec4 *max, const Vec4 *min)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(min)
        lqc2 vf10, 0(max)
        lqc2 vf11, 0(scale)
        lqc2 vf12, 0(position)
        .set reorder
    }
}

static inline void Shadow_End(Vec4 *max, Vec4 *min)
{
    asm {
        .set noreorder
        sqc2 vf9, 0(min)
        sqc2 vf10, 0(max)
        .set reorder
    }
}

static inline s32 Shadow_AddPolygon(ShadowPolygon *out, const TrkPoly *polygon, const Vec4 *vertices)
{
    register s32 visible;

    asm {
        .set noreorder
        addi visible, $0, 0
        lhu $8, 0(polygon)
        lhu $9, 2(polygon)
        lhu $10, 4(polygon)
        lhu $11, 6(polygon)
        sll $8, $8, 4
        add $8, $8, vertices
        lq $8, 0($8)
        sll $9, $9, 4
        add $9, $9, vertices
        lq $9, 0($9)
        sub $12, $11, $10
        sll $10, $10, 4
        add $10, $10, vertices
        lq $10, 0($10)
        sll $11, $11, 4
        add $11, $11, vertices
        lq $11, 0($11)
        qmtc2 $8, vf20
        qmtc2 $9, vf21
        qmtc2 $10, vf22
        qmtc2 $11, vf23
        vsub.xz vf24, vf12, vf20
        vsub.xz vf25, vf12, vf21
        vsub.xz vf26, vf12, vf22
        vsub.xz vf27, vf12, vf23
        vadda.xz ACC, vf11, vf0
        vmaddy.xz vf24, vf24, vf11y
        vmaddy.xz vf25, vf25, vf11y
        vmaddy.xz vf26, vf26, vf11y
        vmaddy.xz vf27, vf27, vf11y
        vsubw.xz vf28, vf24, vf11w
        vsubw.xz vf29, vf25, vf11w
        vsubw.xz vf30, vf26, vf11w
        vsubw.xz vf31, vf27, vf11w
        vclipw.xyz vf28, vf11w
        vclipw.xyz vf29, vf11w
        vclipw.xyz vf30, vf11w
        vclipw.xyz vf31, vf11w
        vnop
        vnop
        vnop
        vnop
        lui $14, 0x82
        ori $14, $14, 0x820
        cfc2.i $13, $18
        and $15, $14, $13
        beq $15, $14, outside
        nop
        srl $14, $14, 1
        and $15, $14, $13
        beq $15, $14, outside
        nop
        srl $14, $14, 3
        and $15, $14, $13
        beq $15, $14, outside
        nop
        srl $14, $14, 1
        and $15, $14, $13
        beq $15, $14, outside
        nop
        nop
        vmini.xyzw vf9, vf9, vf20
        vmax.xyzw vf10, vf10, vf20
        sq $8, 0(out)
        sqc2 vf24, 0x40(out)
        vmini.xyzw vf9, vf9, vf21
        vmax.xyzw vf10, vf10, vf21
        sq $9, 0x10(out)
        sqc2 vf25, 0x50(out)
        vmini.xyzw vf9, vf9, vf22
        vmax.xyzw vf10, vf10, vf22
        sq $10, 0x20(out)
        sqc2 vf26, 0x60(out)
        vmini.xyzw vf9, vf9, vf23
        vmax.xyzw vf10, vf10, vf23
        sq $11, 0x30(out)
        sqc2 vf27, 0x70(out)
        sw $12, 0x4C(out)
        sw $13, 0x5C(out)
        addi visible, $0, 1
    outside:
        .set reorder
    }
    return visible;
}
#else
#define sShadow ((Vec4 *)0x003E0040)

static inline void Shadow_Begin(const Vec4 *position, const Vec4 *scale, const Vec4 *max, const Vec4 *min)
{
    sShadow[0] = *min;
    sShadow[1] = *max;
    sShadow[2] = *scale;
    sShadow[3] = *position;
}

static inline void Shadow_End(Vec4 *max, Vec4 *min)
{
    *min = sShadow[0];
    *max = sShadow[1];
}

static inline s32 Shadow_AddPolygon(ShadowPolygon *out, const TrkPoly *polygon, const Vec4 *vertices)
{
    f32 *min = &sShadow[0].x, *max = &sShadow[1].x;
    const Vec4 *scale = &sShadow[2], *position = &sShadow[3];
    f32 u[4], v[4];
    s32 flags = 0;
    s32 i, j;

    for (i = 0; i < 4; i++) {
        const Vec4 *p = &vertices[polygon->vertices[i]];
        f32 x, z;

        u[i] = scale->x + (position->x - p->x) * scale->y;
        v[i] = scale->z + (position->z - p->z) * scale->y;
        x = u[i] - scale->w;
        z = v[i] - scale->w;
        flags = flags << 6 | (x > scale->w) | (x < -scale->w) << 1 | (z > scale->w) << 4 | (z < -scale->w) << 5;
    }
    if ((flags & 0x820820) == 0x820820 || (flags & 0x410410) == 0x410410 || (flags & 0x82082) == 0x82082 ||
        (flags & 0x41041) == 0x41041) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        const f32 *p = &vertices[polygon->vertices[i]].x;

        for (j = 0; j < 4; j++) {
            min[j] = p[j] < min[j] ? p[j] : min[j];
            max[j] = p[j] > max[j] ? p[j] : max[j];
        }
        out->vertices[i] = *(const Vec4 *)p;
        out->texCoords[i].u = u[i];
        out->texCoords[i].v = v[i];
    }
    out->texCoords[0].extra = polygon->vertices[3] - polygon->vertices[2];
    out->texCoords[1].extra = flags;
    return 1;
}
#endif

void SH_vBuildAndAddElementShadowToDisplayList(OL_Element *element, Camera *camera, Mat44 *matrix, f32 height);
void SH_vCloseModule(void);

#endif
