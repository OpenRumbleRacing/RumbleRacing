/*
 * This file is a physics test for the developers. It updates and draws one test object emitter
 * and one test storm cloud. The function that makes these test objects is empty, so the test
 * does nothing in this version of the game.
 */

#include "types.h"
#include "uactcar.h"

typedef struct PhysicsTestObject {
    u8   unk_00[4];
    void (*draw)(struct PhysicsTestObject *);
    void (*simulate)(struct PhysicsTestObject *, f32);
    void (*destroy)(struct PhysicsTestObject *);
    u8   unk_10[0x5C];
    void *pool;
} PhysicsTestObject;

extern s32                giNumTumblerRes;
extern PhysicsTestObject *gpTestEmitter;
extern void              *gpTestCloud;
extern CarActor          *gLocalPlayers[2];
extern CarActor          *gCarList[8];
extern s32                gNumCarsInRace;

void SFX_SimulateStormCloud(void *cloud, void *vehicle, f32 dt);
void TumblerPool_CollideWithObject(void *pool, void *vehicle);

void PhysicsTest_Simulate(f32 dt)
{
    s32 i;

    if (gpTestCloud) {
        SFX_SimulateStormCloud(gpTestCloud, gLocalPlayers[0]->vehicle, dt);
    }
    if (gpTestEmitter) {
        for (i = 0; i < gNumCarsInRace; i++) {
            TumblerPool_CollideWithObject(gpTestEmitter->pool, gCarList[i]->vehicle);
        }
        if (gpTestEmitter->simulate) {
            gpTestEmitter->simulate(gpTestEmitter, dt);
        }
    }
}

void PhysicsTest_Draw(void)
{
    if (gpTestEmitter && gpTestEmitter->draw) {
        gpTestEmitter->draw(gpTestEmitter);
    }
}

void PhysicsTest_MakeTestObjects(void)
{
}

void PhysicsTest_InitModule(void)
{
    giNumTumblerRes = 0;
}

void PhysicsTest_CleanupModule(void)
{
    if (gpTestEmitter) {
        gpTestEmitter->destroy(gpTestEmitter);
        gpTestEmitter = NULL;
    }
}

GLOBAL(s32 giNumTumblerRes);
GLOBAL(PhysicsTestObject *gpTestEmitter);
GLOBAL(void *gpTestCloud);
