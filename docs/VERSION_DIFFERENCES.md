# Differences between the prototype and the release

This document gives the differences between two versions of Rumble Racing for the PlayStation 2:

| | Prototype | Release |
| --- | --- | --- |
| Date | 7 February 2001 | 21 March 2001 |
| File | `orig/proto/SLUS_201.74` | `orig/release/SLUS_201.74` |
| File size | 1,013,992 bytes | 979,560 bytes |
| Memory for the program and its data | 1,403,520 bytes | 1,355,776 bytes |

The document is about the program only. It does not include the data files of the game, such as tracks, models and sounds.

## Summary

- The developers removed the debug tools: the console, the crash screen, the spy camera and the counters.
- Stunts have a new score calculation. The release also tells the player about a stunt that failed.
- The computer cars have new speeds, and they use closed paths in more conditions.
- Cars of the same team do not cause most types of damage to each other.
- The game decreases the quality of the picture when the processor or the graphics system has too much work.
- The user interface has its text in tables. This makes translation easier.
- Six cars have new names.

## How we found the differences

The two versions use the same source files in this repository. Code that is different is in `#ifdef VERSION_RELEASE`.
We compared the two results of that condition, and we compared the data tables of the two executables.

- In the prototype, 1,745 of 1,745 functions agree with the executable.
- In the release, 1,632 of 1,641 functions agree with the executable. These nine functions do not agree fully:
  `FE_PrepareRace`, `FE_HandleET_PlayerStats`, `FE_HandleET_ChampAwards`, `Hud_DrawHelp`, `Hud_DrawSlider`,
  `Hud_DrawPauseMenu`, `Hud_DrawPlayerSeparator`, `Hud_DrawControllerStatus` and `Tumbler_CreateFragmentedActors`.
- We compared the code of 1,605 functions that are in the two versions. 1,105 have the same instructions, if we
  ignore addresses. 500 are different. Some of these are different only because a data structure changed.

We did not run the two versions. The effects in this document come from the code.

### Limits

- The release has no link map. Its function addresses come from a comparison with the prototype.
- 137 functions of the prototype have no known address in the release. This does not always show that a function was removed.
- We selected the names of structure fields, constants and new functions. They are not always the original names.
- A line that starts with **Inference** is not proven.

### Units

- The game counts time in ticks. One second is 1,200 ticks.
- Distances are in game units, because the scale is not fully known.
- Processor load is a percentage that the game measures.

## 1. Debug tools

The release does not contain these tools:

| Tool | Source files | Function in the prototype |
| --- | --- | --- |
| Console | `LLCon.c`, `LLConCmd.c` | Accepts commands such as `DUMP`, `MEM`, `DISP`, `POLYCNT`, `CHKSUM` and `VU1`. |
| Crash screen | `exceptalert.c`, `exceptpatch.c`, `tlb.c` | Shows the processor registers and a message after a failure. |
| USB keyboard | `usbkeybd.c`, `LLSifMgr.c` | Loads `USBD.IRX` and `USBKEYBD.IRX`, and sends keys to the console. |
| Spy camera | `UCamAI.c`, `Rumble.c` | Moves the camera freely. L1, L2, R1 and R2 together set it to on or off. |
| Finish position | `UHud.c` | Sets the position of the player at the end of the race. See the procedure below. |
| Counters | Many files | Count objects, polygons, actors and memory. |

To use the finish position tool in the prototype:

1. Open the pause menu.
2. Select "Quit", and then select "YES".
3. Push up or down to select the position.
4. Accept the selection.

The game then writes false race times and goes to the results.

The error checks also changed:

- In the prototype, a failure to read a file shows the crash screen. The release continues without a message.
- In the prototype, the fence checks get the source file name and line number of the caller. The release does not have these parameters.
- The prototype examines the graphics data in VU1 after each frame. If that data is damaged, a message tells the
  reader to get "Laurent" immediately. The release does not do this check.
- The memory allocator does not count memory, and it does not stop the game when it has too many blocks.

## 2. Stunts

### Score

Each stunt has a base value. The two versions calculate the score differently:

- Prototype: if the stunt is different from the one before it, add 250. Then multiply by the number of the stunt in the sequence.
- Release: if the stunt is different from the one before it, multiply by 2. Then multiply by a factor. A single
  stunt adds 3/4 to the factor, and a double stunt adds 1.

This table gives the score of one stunt alone. The names are those in the source code.

| Stunt | Prototype | Release |
| --- | --- | --- |
| Roll (the two directions) | 250 | 187 |
| Pitch | 500 | 750 |
| Pitch back | 500 | 937 |
| Tumble | 1,000 | 1,500 |
| Tumble back | 1,000 | 1,875 |
| Double roll (the two directions) | 500 | 500 |
| Double pitch | 1,000 | 2,000 |
| Double pitch back | 1,000 | 2,500 |
| Double tumble | 2,000 | 4,000 |
| Double tumble back | 2,000 | 5,000 |

A score of less than 250 gives no turbo in the two versions. Thus, one single roll gives turbo in the prototype, but not in the release.

### Failed stunts

- The prototype shows nothing when a stunt fails.
- The release shows a message, for example "Weak!" or "Denied!".
- In the release, a stunt also fails when the car is in water, or when the car lands on its roof.

### Messages

- The prototype has ten score levels with two messages each. An example is "Hella Cool!".
- The release has five levels with four messages each. The lowest level is for failed stunts.
- The message stays on the screen for 2.5 seconds in the prototype and 1.5 seconds in the release.
- In a stunt race, the prototype shows only the points. The release shows the message and the points.

### Stunt race

| | Prototype | Release |
| --- | --- | --- |
| Time at the start | From the race settings (180 seconds) | 150 seconds |
| More time for each lap | None | 30 seconds, with the message "Lap Bonus!" |
| Message for a stopwatch item | None | "Timer Bonus!" |
| Maximum on the stunt counter | 99,999 | 9,999,999 |

In the release, the stunt counter also changes color for a moment at each 25,000 points.

## 3. Computer cars

### Speed

| Item | Prototype | Release |
| --- | --- | --- |
| Top speed, car level 0 | 132 mph | 128 mph |
| Top speed, car level 1 | 152 mph | 150 mph |
| Top speed, car level 2 | 172 mph | 172 mph |
| Bonus for car strength | 0.1 × strength | 0.15 × strength |
| Bonus for the first rival | difficulty + 3 | 0.7 × (difficulty + 2) |
| Bonus for the second rival | difficulty + 1 | 0.6 × (difficulty + 1) |
| Bonus for other cars | None | 0.5 × difficulty |
| Bonus for the track | None | One value for each track |

The difficulty value is 0, 1 or 2. In the release, the first rival always has strength 62, and the second rival has 61.

### Skill setting

The game has a skill setting from 0 to 1. A larger value makes the computer cars better.

| Single race | Prototype | Release |
| --- | --- | --- |
| Difficulty 0 | 0.0 | 0.0 |
| Difficulty 1 | 0.1 | 0.3 |
| Difficulty 2 | 0.5 | 0.7 |

In a championship, the prototype has one value for each cup. The release has one value for each cup and difficulty.
For example, the first cup has 0.0 in the prototype. It has 0.1, 0.35 or 0.45 in the release.

### Behavior

- Closed paths: in the prototype, only the two rivals can use them, and only at difficulty 2. In the release, this
  is related to the difficulty, the car level, the position in the race and the rivals.
- Faster paths: the release changes the selection after 12 seconds. The prototype changes it after 15 seconds.
- Stunts: the release starts a stunt with a shorter jump (1.04 seconds, not 1.14 seconds). It does not do two or three rolls in one jump.
- Rivals: in the prototype, all computer cars try to stay away from a player car that hit them. In the release, the two rivals do not.
- Power-ups: a computer car in the air waits before it uses a grenade, ice, a mine, junk or spin.

### Cars in the race

- In a race with two players, the prototype uses the average car level of the players. The release uses the higher level.
- The release makes sure that enough unlocked cars are available before it looks for a different car. **Inference:** this
  prevents an endless loop.
- The release puts the rivals at the front of the start positions.

## 4. Power-ups and teams

These rules are new in the release:

- A shockwave, a twister and the junk do not have an effect on cars of the same team.
- A car that hits a car of the same team does not make it roll or spin.
- A grenade does not aim at a car of the same team.
- An explosion does not have an effect on a car that is invincible.

These power-ups changed:

| Power-up | Prototype | Release |
| --- | --- | --- |
| Shockwave | Speed 7.5, maximum radius 4.69 | Speed 11.25, maximum radius 7.19 |
| Grenade | Aims at a car near a point in front of the player | Aims at the nearest car in front, to a distance of 25 units |
| Junk | Makes a car spin on the ground | Throws the car into the air |
| Junk, duration | Until the junk touches the ground | Until it hits a car, moves slowly, or is 4 seconds old |
| Tires | No protection from a spin | Protection from a spin |
| Turbo | Changes only the speed of the car | Also selects the correct gear and engine speed |

Each power-up item on the track can show a second model, an icon that turns.

The prototype shows the hint "Press Key" and "To Use" if the player does not use a power-up. The release does not have this hint.

## 5. Cars

### New names

| Number | Prototype | Release |
| --- | --- | --- |
| 7 | Demon | Maniac |
| 23 | Patriot | Revolution |
| 25 | Hornet | Stinger |
| 32 | Bago | Road Trip |
| 33 | Road Captain | Interceptor |
| 34 | Land Shark | XXS-TOMCAT |

The classes and strengths of all 36 cars are the same.

### Properties

- Muscle Car, Mandrake, Direwolf and Stinger have a new set of physics values. It is a changed copy of the set that they used before.
- Two other sets changed: set 6, which Road Trip uses, and set 12, which Hog-en-ator and Sporticus use.
- Nine cars have a different engine sound: The Banger, Van Go, Maelstrom, Escargot, Direwolf, Blue Devil, Cobalt, Van Itty and Interceptor.
- The values for the ability bars on the car selection screen changed.

## 6. Collisions and physics

- The release examines the full path of a car between two frames when it looks for fences. **Inference:** this
  prevents a fast car from going through a fence.
- The limit for collision pairs in one frame is 256, not 20. The game calculates the pairs with vehicles first.
- After contact with a heavy object, a car has no friction for 0.1 seconds.
- The strength of a car-to-car collision has a maximum. A car goes up only if the front or the rear of the other car hits it.
- When an object breaks, the release ignores collisions for the small pieces. It also puts a limit on the number of pieces in the list.
- The calculation of the jump time follows the track for a maximum of ten steps. The prototype does one step.
- At the start of a race, the release turns each car to agree with the slope of the road.

## 7. Cameras

- The camera behind the car stays at a minimum distance from the car.
- The camera height is different for more types of car. Some heights are also different in a race with two players.
- When the car rolls, the camera follows the direction of the track if the car is almost stopped.
- The camera can wait 0.1 seconds before it moves away from a fence. In the prototype, it moves immediately.
- In a replay, if the target of the camera is removed, the camera looks for a car near that position.
- In a replay, the release selects a track camera about 2 times in 3. The prototype selects it 1 time in 2.

## 8. Picture quality and performance

The prototype decreases the detail only in some functions. The release uses the processor load and the graphics load in more places:

| Item | Start of the decrease in the release |
| --- | --- |
| Distance for models with full detail | Processor load of more than 75%, or graphics load |
| Small objects that are far away | Processor load of more than 80%, or graphics load |
| Particles | Processor load of more than 70%. New particle bursts stop at more than 90%, or with graphics load |
| Distance of the track that you see | Processor load of more than 90%, or graphics load |

Other changes:

- The effects of a car stop when the car is not on the screen.
- In a race with two players, objects have no bright reflections of the light, and computer cars do not reflect the environment.
- The VU1 programs do not count vertices, and the two lighting programs are faster. Refer to `VU_NOTES.md`.
- Particles, models and actors are aligned to 64 bytes. The code also loads data into the cache early.
- The release can put glow effects in the correct depth order with other transparent objects.

## 9. Menus

- Option values continue from the last value to the first value. In the prototype, they stop at the end.
- The list of opponents has a new control. The circle button gives the same car to all the opponents that remain.
- The music becomes quiet on the car selection screen, and the engines of the cars make sounds.
- The car selection screen loads one car at a time. **Inference:** this repairs errors with incorrect textures.
- A new game has default records with the names "Rumble1", "Rumble2" and "Rumble3".
- When a player looks at the tracks of a cup, the name of the current track is bright.
- If the race times of two results are equal, the best lap decides the record.
- If two teams have equal points, the total time decides the order.
- In a stunt race, the loading screen can show help about stunts.
- The difficulty names in the race results changed from "Normal" and "Hard" to "Forgiving" and "Intense". "No Mercy" stayed the same.

### Memory card

- The text says "Memory Card (PS2)". In the prototype, it says "Memory card (8MB)(PS2)".
- The menu shows a progress bar while it saves the data.
- The game keeps two clusters free on the card.
- At the start of the game, the release examines the card two times. The two controllers can answer the question.
- After the game loads the data, it starts or stops the music to agree with the saved volume.

### Text

- The text of the race display and of the first memory card screen is in tables. In the prototype, it is in the code.
- The function that selects the memory card text has a language parameter. The US release uses only the value 0.
- The menu code compares one text with French and German words.
- **Inference:** the developers prepared the code for the European versions.

## 10. Race display and replay

- The text for the selected line in a menu becomes brighter and darker.
- The engine speed needle moves smoothly.
- The "WRONG WAY" message shows only when the wheels are on the ground.
- Messages do not show while the game is paused.
- The timer of a power-up flashes when less than 3 seconds remain.
- The display detail for a replay is separate from the display detail for a race.
- If the replay data ends while the results show, the release pauses the game and shows the recorded times again.
- When a race ends, the results come after 0.1 seconds. In the prototype, they come after 1 second.

## 11. Sound, speech and video

- The release sends more data about each car to the sound processor: altitude, spin, tire slip, stunt level and fence contact.
- The release can play 64 sounds with a position at the same time. The prototype can play 20.
- A particle fountain can have a sound.
- Speech occurs more frequently. In the prototype, a phrase that the game does not play also starts the wait time. In
  the release, only a phrase that the game selects starts it.
- Speech also occurs in a race that has only the two players. The prototype has no speech there.
- There is new speech when a twister, the junk or a car with the "heavy" power-up hits the player.
- If a speech clip does not end after 11 seconds, the release stops it.
- The volume of a video decreases slowly when the video ends.
- To stop a video, the player must first release the button that started it.
- If the video data stops, the release ends the video. The prototype shows the crash screen.

| Default volume | Prototype | Release |
| --- | --- | --- |
| Sound effects | 64 | 75 |
| Music | 64 | 56 |
| Engines | 75 | 64 |

## 12. Changes in the data structures

This table is for work on the source code. The layouts are in the header files.

| Structure or value | Prototype | Release |
| --- | --- | --- |
| `FE_Data` | 0x5100 | 0x5140 |
| `CarDriver` | 0x3C | 0x40 |
| `CameraAI` | 0x80 | 0x90 |
| `Collider` | 0x1F0 | 0x200 |
| `ParticleFountain` | 0x50 | 0x58 |
| `RotatingParticle` | 0xD0 | 0x110 |
| `O3DParticle` | 0x90 | 0xC0 |
| `ST_Star` | 0x70 | 0x80 |
| `SFXGlow` | 0x40 | 0x50 |
| `HU_Config` | 0xFC | 0x100 |
| `VI_Video` | 0x1DCAB0 | 0x1DD8B0 |
| Slots for video data | 128 | 1,024 |
| Slots for music data | 8 | 64 |
| Font buffer | 80,000 bytes | 100,000 bytes |
| Number of fonts | 11 | 10 |

The release does not use the font that is in the executable. It always loads fonts from the disc.

## Where to look

To see all the differences in one source file, use these commands. They write only to `/tmp`.

```sh
unifdef -UVERSION_RELEASE src/UVehicle.c > /tmp/proto.c
unifdef -DVERSION_RELEASE src/UVehicle.c > /tmp/release.c
diff -u /tmp/proto.c /tmp/release.c
```

These files have the largest number of changed functions: `UCamAI.c`, `FE_Utils.c`, `UVehicle.c`, `UHudMain.c`,
`FE_Menus.c` and `UCollide.c`.
