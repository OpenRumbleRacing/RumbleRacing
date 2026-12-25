/*
 * This file declares the type of an object, which is one copy of a 3D model at a position in
 * the world. The type contains the matrix, the model, the lights, the shadow and the level of
 * detail of the object. The file also declares functions that start, stop and release objects.
 */

#ifndef UOBJECT_H
#define UOBJECT_H
#include "types.h"

#include "uobject3d.h"
#include "vu0.h"
#include "ulightenv.h"

typedef struct Object {
    Mat44     matrix;
    Vec4      center;
    Vec4      groundNormal;
    f32       ground;
    f32       radius;
    u8        unk_68[4];
    f32       scale;
    Object3D *model;
    LightingEnv *lightEnv;
    s32       flags;
    void     *shadowBuffer;
    f32       lodScale;
    f32       lodRatio;
    s8        lod;
    u8        unk_89;
    u16       groundFlags;
    u8        unk_8C[4];
} Object;
ASSERT_SIZE(Object, 0x90);

#define OBJECT_SHADOW        0x01
#define OBJECT_SCALED        0x02
#define OBJECT_HAS_LODS      0x04
#define OBJECT_SIMPLE_SHADOW 0x10
#define OBJECT_MOVES         0x20
#ifdef VERSION_RELEASE
#define OBJECT_NO_REFLECTION 0x100
#endif

void Object_InitModule(void);
void Object_CloseModule(void);
void Object_Close(Object *object);

#endif
