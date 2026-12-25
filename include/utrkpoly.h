/*
 * This file declares the parts of the track that vehicles can touch. These parts are the ground
 * polygons, the fences and the cells of the track grid. The file also gives the surface type of
 * a polygon.
 */

#ifndef UTRKPOLY_H
#define UTRKPOLY_H
#include "types.h"

#include "vu0.h"

typedef struct TrkPoly {
    u16 vertices[4];
    u16 segment;
    u8  section;
    u8  surface;
    u8  ambient;
    u8  sun;
    u16 flags;
} TrkPoly;
ASSERT_SIZE(TrkPoly, 0x10);

#define TRK_POLY_STACKED 0x0001
#define TRK_POLY_LISTED  0x8000

#define TRK_SURFACE_WATER 7
#define TRK_SURFACE_RESET 18

#define FENCE_ABOVE        0x3
#define FENCE_ABOVE_NONE   0x1
#define FENCE_ABOVE_HEIGHT 0x2
#define FENCE_BELOW        0xC
#define FENCE_BELOW_NONE   0x4
#define FENCE_BELOW_HEIGHT 0x8

#define FENCE_LISTED 0x80

typedef struct TrkFence {
    u16 vertices[2];
    u8  height;
    u8  kind;
    u8  flags;
    u8  mark;
} TrkFence;
ASSERT_SIZE(TrkFence, 8);

typedef struct TrkCell {
    u8  numPolygons;
    u8  numFences;
    u16 indices[1];
} TrkCell;

extern TrkPoly *gpDrivablePolygons;
extern Vec4    *gpDrivableVertices;

static inline u8 Poly_GetSurface(TrkPoly *poly)
{
    return poly != NULL ? poly->surface : 0;
}

#endif
