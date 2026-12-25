# Bugs in the original game

This document lists the known bugs in two versions of Rumble Racing for the PlayStation 2:

- the prototype of February 7, 2001
- the US release of March 21, 2001.

There are 99 bugs. The release has 69 of them: 52 are also in the prototype, and 17 are only in the release.
The release corrects the other 30.

## How to read the list

- Each entry gives the name of the bug, its effect, and the function that contains it.
- **(release only)**: The prototype does not have this bug.
- **(probable)**: The behavior is in the code. The effect or the intention of the programmers is not fully known.

We found these bugs in the code and in the game data. Different reviewers checked each one. We did not do a test in
the game.

The source keeps all the bugs, because its machine code must be the same as the original. A comment that contains
`BUG (` shows the position of each bug and gives more data. To see the comments, run `grep -rn -A5 "BUG (" src`.

## Bugs in the release

The prototype also has these bugs, unless the entry says "release only".

### Cars and physics

- **Side slip at high speed**. Between 120 and 200 mph, a side slip changes the turn rate in the opposite direction. The code uses a divisor for the wrong speed range. `VehicleSuspension_Simulate` in [UVehicle.c](../src/UVehicle.c)
- **Particles of the rear wheels**. After a car tumbles and lands on its front wheels, the rear wheels make no particles for 2 seconds. The code writes before the start of a table. `VehicleSuspension_GetFrictionForces` in [UVehicle.c](../src/UVehicle.c)
- **Push backward of a car that is stuck**. The game uses the throttle value, not the brake value. If the last throttle value was near 0, the car gets almost no push. `Vehicle_ManageCollisions` in [UVehicle.c](../src/UVehicle.c)
- **Slow hit on the side** (probable). A slow hit on the side gives the slower car no extra push. The test for slow speeds is inside a test for higher speeds. `Vehicle_ManageObjectCollisions` in [UVehicle.c](../src/UVehicle.c)
- **Color of the stunt trail**. All cars use one variable for the last number of tricks. If two cars do stunts at the same time, a trail can keep the color of the previous trick. `Vehicle_Simulate` in [UVehicle.c](../src/UVehicle.c)
- **Water timer**. The timer can keep a lower value after a car leaves the water. At the next contact with water, the game can put the car back on the track too early. `Vehicle_Simulate` in [UVehicle.c](../src/UVehicle.c)
- **First angle of a spinner** (probable). The game does not set the first angle of the spinner on some level 2 cars. The angle starts with an unknown value. `Vehicle_InitCarLevel2Assembly` in [UVehicle.c](../src/UVehicle.c)
- **Light on the second part of a rocket car** (probable). The second moving part of the car gets the default light, not the light at the position of the car. `Vehicle_InitRocketCarAssembly` in [UVehicle.c](../src/UVehicle.c)
- **Predicted jump time** (release only). The calculated height does not include gravity, thus the predicted time is too long. A computer car can start a stunt that it has no time to complete. `Vehicle_PredictHangTime` in [UVehicle.c](../src/UVehicle.c)
- **Speed boost above the limit**. If the car is already faster than the limit, the boost is negative. The power-up then slows the car down to the limit. `Vehicle_AddSpeedBoost` in [UVehicle.c](../src/UVehicle.c)
- **Two power-ups that make a car heavy**. If two such power-ups are active, the end of one removes the heavy mass for the other. `Powerup_Deactivate` in [UVehicle.c](../src/UVehicle.c)
- **Aim of the junk** (probable). The game predicts the position of the target 1 second later, but the junk flies for only 0.5 seconds. The junk lands too far in front of a target that moves. `Powerup_Grenade_CalcInitialConditions` in [UVehicle.c](../src/UVehicle.c)
- **Slow spin of objects** (release only). The sign of the ground friction is wrong for a small negative spin. The ground then makes a slow spin faster. `Tumbler_Simulate` in [UTumbler.c](../src/UTumbler.c)

### Computer cars

- **Target point near an object**. The code writes the height of the point to the Z coordinate. A computer car then steers to a wrong point when it avoids an object. `ActCar_FindGoal` in [UActCar.c](../src/UActCar.c)
- **Pass of a player car**. On diagonal directions, the target point is along the player car, not at its side. The computer car does not steer around the player car. `ActCar_FindGoal` in [UActCar.c](../src/UActCar.c)
- **Limit for fast cars**. The code for more than 35 mph never runs, because the test for more than 20 mph is first. The game can put a fast car back on the track one call too early. `ActCar_Reset` in [UActCar.c](../src/UActCar.c)
- **Skill of a driver in stunts** (probable). A random test of the skill sets a delay, but the stunt starts immediately. The skill thus does not decide if the car does a stunt. `ActCar_TryAIStunts` in [UActCar.c](../src/UActCar.c)
- **Nearest car behind**. The search keeps the farthest car behind, not the nearest one. A computer car can ignore a player car that is immediately behind it. `ActCar_FindClosestCars` in [UActCar.c](../src/UActCar.c)
- **Draft in one direction**. If two cars drive on opposite sides of one direction of the compass, the angle between them is wrong. The car behind gets no draft. This also applies to the player car. `ActCar_DoDrafting` in [UActCar.c](../src/UActCar.c)

### Power-ups

- **Speech for the wrong player**. The code uses the number of the power-up slot as the number of the player. In a race with two players, the speech can go to the other player. `PowerUp_MaintainPowerUps` in [UPowerUp.c](../src/UPowerUp.c)
- **Power-up probabilities**. With 3 to 7 cars, the order of the places is wrong. The second car gets the probabilities of the last place, and the last car gets those of a better place. `powerUp_Collision` in [UPowerUp.c](../src/UPowerUp.c)
- **Turbo after a small stunt** (release only) (probable). A single roll must not give a turbo effect. The car still gets the immediate push forward. `ActCar_HandleStuntCompletion` in [UActCar.c](../src/UActCar.c)
- **Sound of a twister** (probable). The game does not set the travel sound of a twister power-up. The twister can start an incorrect sound. `PowerUp_CreateTwister` in [UPowerUp.c](../src/UPowerUp.c)
- **Fall of an object** (probable). The fall of a pickup object does not use the time of the frame. The object falls more slowly when the frame rate is low. `PowerUp_PickupActorExeCmd` in [UPowerUp.c](../src/UPowerUp.c)
- **Speed of a twister**. The twister does not decrease its speed smoothly before a slow point on its path. It changes the speed in one step. `Twister_GetSpeed` in [UPowerUp.c](../src/UPowerUp.c)
- **Twister with no memory** (probable). If there is no memory for the second set of models, the code uses an unknown pointer. `Twister_Create` in [UTwister.c](../src/UTwister.c)
- **Dust of a twister** (probable). If a high load stops the dust too early, the twister can write to memory that is free. `Twister_Update` in [UTwister.c](../src/UTwister.c)
- **Pull of a twister** (probable). The code uses a value that it changed one line before. The pull is thus not the same in all directions. `Twister_Update` in [UTwister.c](../src/UTwister.c)

### Explosions, particles and objects

- **Angle of the particles**. All sprites of an explosion or a water splash start with the same angle, not with a random angle. `ParticleSystem_AddBurst` in [UParticl.c](../src/UParticl.c)
- **Memory of explosions**. If the load is too high, a new explosion or splash gets no particles. It then stays in memory until the race ends. `ParticleSystem_Simulate` in [UParticl.c](../src/UParticl.c)
- **Memory of ice explosions**. The dust of an ice explosion that no camera sees stays in memory until the race ends. `Shockwave_Create` in [UShkWave.c](../src/UShkWave.c)
- **Explosions without an owner** (release only). The explosion of an old mine or of an explosive object does not push or damage the scenery. `Shockwave_Simulate` in [UShkWave.c](../src/UShkWave.c)
- **Size of the shock wave** (probable). The game draws the ring a small distance outside the area that pushes objects. `Shockwave_Simulate` in [UShkWave.c](../src/UShkWave.c)
- **Alpha channel**. A function must clear the alpha channel of the picture, but it clears nothing. The game does not draw a detailed shadow on some pixels of a light trail. `BL_vClearFrameBufferAlphaChannel` in [LLBlur.c](../src/LLBlur.c)
- **Eagles on Passing Through**. A timer keeps only 16 of its 32 bits. The second eagle appears immediately after the first, not 50 seconds later. `SupAct_Simulate` in [USupAct.c](../src/USupAct.c)
- **Actors on a path**. An actor does not move for one update at each point of its path. The code uses a fixed-point shift on a float value. `moveNetworkObject` in [UNetwork.c](../src/UNetwork.c)
- **Rotation of vertical objects**. If an object is exactly vertical when it breaks, its fragments start with an incorrect rotation. This is very rare. `mat44flt_ExtractEulerAngles` in [UMatFlt.c](../src/UMatFlt.c)

### Collision

- **Contact point at a fence** (release only). When a body crosses a fence in one frame, the code turns the contact point two times in the wrong direction. The point and the depth are wrong. `VectorClusterCollider_TestForWallCollisionsNew` in [UCollide.c](../src/UCollide.c)
- **Depth of a contact** (release only). When the code turns the normal of a fence, it does not change the sign of the depth. The collision does not move the body back through the fence. `VectorClusterCollider_TestForWallCollisionsNew` in [UCollide.c](../src/UCollide.c)
- **Type of a contact** (release only). One part of the code does not store the type of the fence. The sound can be wrong, and the hit particles do not show. `VectorClusterCollider_TestForWallCollisionsNew` in [UCollide.c](../src/UCollide.c)
- **Cylinder at a fence**. The code uses a world position as a relative position. A cylinder object that touches a fence gets a torque that is much too large. `CylinderCollider_SimulateTerrainCollision` in [UCollide.c](../src/UCollide.c)
- **Cylinder that is upside down**. The code does not divide the torque by the time of the frame. The torque that makes the object stable is thus 60 times too small. `CylinderCollider_CollideCylinderWithGround` in [UCollide.c](../src/UCollide.c)
- **Fences that the game ignores**. If a box touches 8 fences, the search stops and does not clear a flag. Later box tests ignore some fences until the track loads again. `TrkInfo_CollideBBoxWithFencesFunc` in [UTrkInfo.c](../src/UTrkInfo.c)

### Cameras

- **Zoom of the replay cameras**. The code uses 0.5 times the arctangent, not 2 times. The field of view is one quarter of the correct value, thus the picture is zoomed in much too far. `Camera_ComputeFieldOfViewByObjectReference` in [UCamera.c](../src/UCamera.c)
- **Random replay camera**. If a zone permits only the camera that is active, the game usually selects a camera that the zone does not permit. `ReplayCamera_SelectRandomCamera` in [UCamAI.c](../src/UCamAI.c)
- **Turn of a zone camera**. The code tests the wrong variable for a full turn. The player does not see this, because no track uses the value. `CameraAI_SetZoneCamera` in [UCamAI.c](../src/UCamAI.c)
- **Camera behind a car that tumbles** (release only). When the car is almost stopped, the camera must use the direction of the track. The condition is inverted, thus the camera is not stable. `CameraAI_SimulateFollower` in [UCamAI.c](../src/UCamAI.c)
- **Fence test of the flyer camera** (release only). The test for fences always goes the full distance to the car. A fence near the car can start to move the camera. `CameraAI_SimulateFlyerCamera` in [UCamAI.c](../src/UCamAI.c)

### Head-up display (HUD)

- **Fifth power-up effect**. When a car has 4 effects and gets one more, the HUD writes a fifth entry after the end of its table. This damages other HUD data. `HU_iStoreInUse` in [UHudMain.c](../src/UHudMain.c)
- **Time in the results menu** (probable). If the time is just below a full minute, the menu shows one minute too little. `Hud_DrawReplayMenu` in [UHud.c](../src/UHud.c)
- **Test sound in the audio menu** (release only) (probable). If the player pushes Start in the audio menu, the game does not send the stop command for the test sound. `Hud_DisplayPauseMenu` in [UHud.c](../src/UHud.c)
- **HUD detail in a replay** (release only). If the player increases the detail of the replay HUD by one step, the game can find no change. The next replay then uses the old value. `ActCar_SaveHudDetail` in [UActCar.c](../src/UActCar.c)

### Menus and championship

- **Message in the main options**. While a message is open, the menu behind it continues to operate. The player can change options behind the message. `FE_HandleET_MainOptions` in [FE_Menus.c](../src/FE_Menus.c)
- **Unsupported controller in the car selection**. The game shows "No controller" when an unsupported controller is connected. `FE_HandleET_CarSelect` in [FE_Menus.c](../src/FE_Menus.c)
- **Unsupported controller in other screens**. The front end shows the same wrong message at two other tests. `FE_Cycle` in [FE_Core.c](../src/FE_Core.c)
- **Track selection for player 2**. When player 2 holds the button, the scroll stops for a moment at each picture. The code reads only controller 1 there. `FE_HandleET_TrackSelect` in [FE_Menus.c](../src/FE_Menus.c)
- **Message about a track record**. This can occur when the two players get places in the table in the same race. The game tells player 1 about a record that is not in the table. `FE_CheckEventStatus` in [FE_Core.c](../src/FE_Core.c)
- **Intro film** (probable). A test is always true, thus the menu never plays the intro film when nobody uses it. `FE_Cycle` in [FE_Core.c](../src/FE_Core.c)
- **Team of an opponent** (release only). In a single race with 2 players, one button gives an opponent the wrong team. Attacks between that opponent and the other car of the team have no effect. `FE_HandleET_CarSelect` in [FE_Menus.c](../src/FE_Menus.c)
- **Ending movie** (release only). The video code reads a value that has no initial value. A button that the player holds can stop the ending movie immediately. `FE_HandleET_AboutEA` in [FE_Menus.c](../src/FE_Menus.c)

### Memory card

- **Free space below 0** (release only). If the card has 0 or 1 free cluster, the message shows -2KB or -1KB free. `boNoLoadingLoopFunc` in [Rumble.c](../src/Rumble.c)
- **Save data that is not complete** (release only) (probable). The message says that the card has no save data. The prototype says that the data is corrupt. `boNoLoadingLoopFunc` in [Rumble.c](../src/Rumble.c)

### Sound and music

- **Skid sound** (release only). Two values for the skid sound do not fit in 8 bits. When a car brakes hard above approximately 83 mph, the sound can become quiet or stop. `UAudEE_UpdateCars` in [UAudEE.c](../src/UAudEE.c)
- **Level of a large stunt** (release only) (probable). If the score of one landing is 65,536 or more, the stored level is 0. The sound driver gets the same level as for no stunt. `UAudio_SetStuntLevel` in [UAudEE.c](../src/UAudEE.c)
- **Music and speech stop** (probable). If a speech clip does not load in time, music and new speech can stop until the player pauses and continues the game. `Stream_UpdateMusic` in [UStream.c](../src/UStream.c)
- **Sound queue** (probable). An interrupt can change a counter at the wrong time. The game then waits without end. This is very rare. `UAudioDMA_SendDataWork` in [UAudDMA.c](../src/UAudDMA.c)

### Graphics

- **Old jump in a display list** (probable). The game does not clear one entry of the display list. The hardware can then ignore some data for one frame. `DL_vClearDisplayList` in [LLList.c](../src/LLList.c)

### Game loop and messages

- **Actors that stay in memory**. When the game removes two adjacent actors from the list, the first one can stay in memory until the race ends. `Kernel_PurgeList` in [UKernel.c](../src/UKernel.c)
- **Shortcuts for computer cars**. A message has only 8 bits for a number, but the tracks use larger numbers. The game opens the wrong point, thus some computer cars do not use an open shortcut. `Kernel_SendMessageToActor` in [UKernel.c](../src/UKernel.c)

## Bugs that the release corrects

Only the prototype has these bugs.

### Cars and physics

- **Fragments at low speed**. Below 10 mph, the fragments of an object get part of the speed in the opposite direction. The release adds the "else" that was missing. `Tumbler_Explode` in [UTumbler.c](../src/UTumbler.c)
- **Stunt points after a reset**. The player can complete a trick in the air and push the reset button. The game gives the points when the car is on the track again. The release clears the stunt data. `Vehicle_Reset` in [UVehicle.c](../src/UVehicle.c)
- **Predicted jump time when the car falls**. The code can examine the ground behind the car, and the predicted time is then too short. The release uses only a positive time. `Vehicle_PredictHangTime` in [UVehicle.c](../src/UVehicle.c)
- **Push on the side of a car**. The push moves the wrong car, and it occurs only in some directions of the track. The release corrects the two errors. `Vehicle_ManageObjectCollisions` in [UVehicle.c](../src/UVehicle.c)

### Power-ups

- **Explosions and invincible cars**. The explosion of a grenade, ice or a spin item has an effect on an invincible car. The release ignores invincible cars. `PowerUp_AreaEffect` in [UPowerUp.c](../src/UPowerUp.c)

### Explosions, particles and objects

- **Transparent fragments** (probable). The fragments use the blend mode of the object before them, thus their transparency can be wrong. The release sets the mode. `Object3D_vSetFragmentsDisplayStatesAndDisplayListPosition` in [UObject3D.c](../src/UObject3D.c)

### Collision

- **Fences that are lower than a car**. Two conditions contradict each other. A car that hits a low fence gets a push up, not back, and can go over the fence. The release corrects the condition. `Collide_CollideBBoxWithFences` in [UCollide.c](../src/UCollide.c)
- **Sound of a fence**. The game does not store the type of the fence for a car, thus the collision sound does not agree with the fence. The release stores the type. `VectorClusterCollider_TestForWallCollisionsNew` in [UCollide.c](../src/UCollide.c)

### Cameras

- **Fence between a car and a replay camera**. The game does not know that a fence moved the camera, thus it does not change to the flyer camera. The release returns the correct value. `Camera_KeepOnTrack` in [UCamAI.c](../src/UCamAI.c)
- **Saved replay camera**. Race cameras and replay cameras use the same variable. A replay can start with a wrong camera. The release has a second variable. `ReplayAICameraList_Update` in [UCamAI.c](../src/UCamAI.c)
- **Camera that the player selected**. After a completed race, the game forgets the camera that the player selected. The release keeps the selection. `AICamera_CloseModule` in [UCamAI.c](../src/UCamAI.c)
- **Start camera**. One value of the camera matrix has no initial value. This changes only how fast the start camera becomes level. The release sets the value. `Camera_LookAtTarget` in [UCamera.c](../src/UCamera.c)

### Head-up display (HUD)

- **"OUT OF TIME" and "RACE COMPLETED"**. In a stunt race for two players, "OUT OF TIME" flashes from the start. In other replays for two players, "RACE COMPLETED" flashes. The release makes sure that the car is finished. `Hud_DrawPlayerSpecificStuff` in [UHud.c](../src/UHud.c)
- **"WRONG WAY" in the air** (probable). A stunt that keeps the car turned backward for more than 1 second shows "WRONG WAY". The release measures the direction only when a wheel is on the ground. `Hud_DrawPlayerSpecificStuff` in [UHud.c](../src/UHud.c)
- **Stunt counter at 0**. The counter shows nothing until the player gets points. The release shows the 0. `HU_vBuild6DigitsString` in [UHudMain.c](../src/UHudMain.c)
- **Stunt counter above 99,999**. The counter stops at 99,999. The release has a limit of 9,999,999. `HU_vBuildStuntCounterString` in [UHudMain.c](../src/UHudMain.c)
- **Stunt points of the previous race** (probable). If the player restarts before the counter is done, the remaining points go into the new race. The release clears them. `HU_vInitStuntInfos` in [UHudMain.c](../src/UHudMain.c)
- **Too many puffs**. When many timers stop together, the game has no free puffs and can use a NULL pointer. The release has more puffs and ignores a puff that does not fit. `HU_vAddPuff` in [UHudUtils.c](../src/UHudUtils.c)

### Menus and championship

- **Three equal cars**. In each of the last two cups, three opponents have The Banger. The release has no special cars in these cups. `pCupCars` in [FE_Core.c](../src/FE_Core.c)
- **Award for the fourth team**. A team in fourth and last place also gets the award screen. The code reads after the end of a table. The release gives awards only to the first three teams. `FE_CheckEventStatus` in [FE_Core.c](../src/FE_Core.c)
- **Opponent with the car of a player** (probable). An opponent can have the same car as a player. The release compares the car with all cars before it. `FE_PrepareRace` in [FE_Core.c](../src/FE_Core.c)

### Memory card

- **Empty save directory** (probable). The game tries to delete ".." and never deletes the empty directory. The release deletes the directory. `FE_MemCardStartSave` in [FE_Menus.c](../src/FE_Menus.c)
- **Music after a load**. If the music was off before the load, the menu stays silent. The release starts or stops the music to agree with the loaded volume. `FE_MemCardRestoreData` in [FE_Menus.c](../src/FE_Menus.c)

### Sound and music

- **Speech that stops** (probable). If the command buffer is full, the game waits for a clip that does not play. The release marks the clip as done. `UAudio_PlayStreamingSound` in [UAudEE.c](../src/UAudEE.c)
- **Sound between the menu and a movie**. A movie can start with a part of the menu music, and the menu music with a part of the movie sound. The release completes the disc read first. `UAudio_SwitchOffWork` in [UAudEE.c](../src/UAudEE.c)

### Graphics

- **Transparent polygons of player 2**. In a race with two players, the game does not sort the polygons of the second player by depth. The release sorts them. `DL_vSetDisplayListOrdering` in [LLList.c](../src/LLList.c)
- **Texture filter** (probable). The clipped sections of the track use a filter value that the hardware does not define. The release uses a correct value. `TK_vBuildStateBatches` in [UTrkVis.c](../src/UTrkVis.c)
- **Section of an actor**. An actor can use the track section of an earlier actor. The game can hide a visible actor or draw a hidden one. The release reads the section of each actor. `VM_vAddAllActorsToAllViewportsRenderList` in [UViewPrt.c](../src/UViewPrt.c)
- **Decoder for movie pictures** (probable). The game starts a data channel two times for each picture, and one wait has no effect. The release starts the channel one time. `PI_spDecodePictureAndLoadIntoVRAM` in [LLPict.c](../src/LLPict.c)

### Game loop and messages

- **Controller that disconnects in the replay menu**. The race behind the menu pauses, and the player cannot end this pause. The release does not pause there. `RB_vGameLoopHandlePause` in [Rumble.c](../src/Rumble.c)
