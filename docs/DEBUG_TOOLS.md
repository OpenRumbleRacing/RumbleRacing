# Debug tools in the prototype

This document tells you which debug tools are in the prototype of Rumble Racing of February 7, 2001, and how to use them.
The US release of March 21, 2001 does not contain these tools.

| Tool | Use | How to start it | Equipment |
| --- | --- | --- | --- |
| [Console](#console) | Type commands, show counters, hide parts of the picture | Push Esc | USB keyboard |
| [Spy camera](#spy-camera) | Stop the race and move the camera freely | Push L1 + L2 + R1 + R2 | Analog controller |
| [Finish position](#finish-position) | End the race in a position that you select | Use "Quit" in the pause menu | Controller |
| [Crash screen](#crash-screen) | Show the cause of a failure | It starts automatically | None |
| [Log messages](#log-messages) | Show data about the actors and the memory | They start automatically | A development system or an emulator with a log |

We found these tools in the code, and we compared the important parts with the machine code. We did not do a test in the
game.

## Console

The console is a window with a command line at the bottom of the screen. It operates in the menus and in a race. The
race does not stop while you type.

### How to use the console

1. Connect a USB keyboard to the PlayStation 2.
2. Push Esc, or any key that types a character. The console shows.
3. Type a command, and then push Enter. You can use small or capital letters.
4. To hide the console, push Esc when the command line is empty.

The console also hides after 600 frames with no input. This is 10 seconds at 60 frames each second.

| Key | Function |
| --- | --- |
| Enter | Starts the command. |
| Tab | Completes the name of a command. |
| Up, Down | Selects an earlier line. The console keeps 20 lines. |
| Backspace | Removes the last character. |
| Esc | Shows the console, clears the command line, or hides the console. |

A red frame shows that there is an error.

### Function keys

A function key types a command and starts it. Make sure that the command line is empty first.

| Key | Command | Key | Command |
| --- | --- | --- | --- |
| F1 | `HELP` | F7 | `OBJCNT` |
| F2 | `SHOW ALWAYS` | F8 | `POLYINFO` |
| F3 | `SHOW AUTO` | F9 | `VU1` |
| F4 | `LINES 1` | F10 | `MEM` |
| F5 | `LINES 15` | F11 | `POLYCNT` |
| F6 | `SET` | F12 | `FPS` |

### Commands for the console window

| Command | Function |
| --- | --- |
| `HELP` | Shows the names of all the commands. |
| `SHOW ALWAYS` | Keeps the console on the screen. |
| `SHOW AUTO` | Lets the console hide automatically. This is the initial setting. |
| `SHOW` | Shows the current setting. |
| `LINES n` | Sets the number of lines, from 1 to 15. The initial number is 7. |

### Commands that show data on the screen

Type the command again to stop it. The data stays on the screen when the console is hidden.

| Command | Data |
| --- | --- |
| `FPS` | The number of frames each second. |
| `POLYCNT` | The number of polygons, the number of strips, and the average number of polygons in a strip. |
| `POLYINFO` | The track below the camera of player 1: section (`SEG`), curve point (`CRV`) and flags (`FLG`). It also shows the X and Z position of the camera. |
| `VURCNT` | The number of triangles (`TRI`), particles (`PART`), rectangles (`RECT`) and cylinders (`CYL`). |
| `OBJCNT` | The number of track sections (`SNCT`), panorama objects (`PNCT`) and objects (`ONCT`). Each has three numbers: drawn without clipping, drawn with clipping, and all. It also shows the number of actors (`A`) and static actors (`SA`). |
| `VU1` | The time of the CPU and the DMA in microseconds. See below. |

`VU1` has three steps. The first use shows only the times. The second use also shows the number of vertices for each type
of micro program. The third use stops the command. If one of the times is more than 16,600 microseconds, the word `Drop`
shows for 180 frames. This time is approximately one frame.

The game does not set the numbers of `VURCNT` to 0 in the menus. Use this command only in a race.

### Commands that show data in the console

| Command | Data |
| --- | --- |
| `MEM` | The free main memory, the free video memory, and the largest free block of video memory. |
| `TRAILS` | The number of light trails in use, and the maximum number. |
| `CHKSUM address size` | A checksum of a part of the memory. |
| `DUMP address size` | Writes a part of the memory to the log, not to the screen. |

For an address or a size in hexadecimal, put `0x` before the number. For example, `DUMP 0x100000 0x40` writes 64 bytes.

### Command that hides parts of the picture

`DISP part 0` hides a part of the picture, and `DISP part 1` shows it again. For example, `DISP PAN 0` hides the
panorama.

| Part | Contents |
| --- | --- |
| `PAN` | The panorama behind the track |
| `SEG` | The track sections |
| `OBJ` | The objects and the cars |
| `SFX` | The skid marks and the special effects |
| `SUN` | The sun flare |
| `GLO` | The glow of the lights |
| `ALL` | All of these parts |

### Parts of the console that do not operate

- **Buttons of a controller:** The code gives commands to the buttons of controller 2. But the console reads only the
  keyboard, and no code changes this setting.
- **`SET`:** This command must show and change variables. The game does not register a variable, thus the list is always
  empty. The linker removed the function that registers variables.
- **Backslash key:** This key types `AUDIOP`, but this command does not exist. The console shows "Command not found".

Source files: [LLCon.c](../src/LLCon.c), [LLConCmd.c](../src/LLConCmd.c) and [usbkeybd.c](../src/usbkeybd.c).

## Spy camera

The spy camera stops the simulation of the race and lets you move the camera. It uses controller 1 and the camera of
player 1.

1. Start a race with an analog controller.
2. Push L1, L2, R1 and R2 at the same time, and then release them.
3. Hold one of the buttons in the table, and move the sticks.
4. To continue the race, push the four buttons again.

| Hold | Left stick | Right stick |
| --- | --- | --- |
| L1 | Turns the camera around the target | Left and right: tilts the camera. Up and down: changes the distance to the target |
| L2 | Moves the target left, right, up and down | Up and down: moves the target forward and backward |
| R1 | Turns the camera in the opposite direction to L1 | Moves the target along the ground |

- To move the target 8 times faster, hold R2 together with L2 or R1.
- To set the angles and the distance to their initial values, push Select while you hold L1.

Source files: `RB_vGameLoopHandlePause` in [Rumble.c](../src/Rumble.c) and `AICamera_UpdateSpyCamera` in
[UCamAI.c](../src/UCamAI.c).

## Finish position

This tool ends the race immediately and puts you in the position that you select.

1. Pause the race.
2. Select "Quit", and push right until "YES" is selected.
3. Push up or down to select a position. The number shows after "YES".
4. Push the X button.

The game then writes these false results and continues to the results of the race:

- The race time of the first car is 61 seconds. Each subsequent car has 1 second more.
- The best lap of the first car is 20 seconds. Each subsequent car has 0.64 seconds more.
- In a race with two players, the other player gets the next position. If you select the last position, the other player
  gets the first position.

If you do not select a number, "Quit" operates as usual.

Source file: `Hud_DisplayPauseMenu` in [UHud.c](../src/UHud.c).

## Crash screen

When the game cannot continue, it shows a screen with text and stops. You must reset the PlayStation 2.

### Failure of the processor

The game installs its own exception handlers when it starts. If an exception occurs, the screen shows
"Screen Of Death!" and this data:

- the 32 registers
- the address of the instruction (`EPC`)
- the incorrect address (`VBADADDR`)
- the cause in words.

### Failure that the game finds

For these failures, the screen shows a message and not the registers:

| Failure | Data on the screen |
| --- | --- |
| The game cannot find or read a file, or has no memory for it. | The cause and the file name |
| The game cannot open the audio file or a movie. | The file name and the error code |
| A movie has no more data. | The name of the function |
| A position in a fence test is not on the track. | The positions, and the source file and line of the caller |
| A camera has no track below it. | The name of the track |
| Data in the memory of VU1 is damaged. | "GIF TAG TRASHING BUG IN", the track name, "Please, Get Laurent RIGHT AWAY", and the matrices of the camera |

The code for a camera with no track also prints the position of the camera. But it gives the addresses of the values to
`sprintf`, not the values. Thus these numbers are not correct.

Source files: [exceptalert.c](../src/exceptalert.c), [exceptpatch.c](../src/exceptpatch.c) and [tlb.c](../src/tlb.c).

## Log messages

The game writes these messages to the log of the development system. You cannot see them on the screen.

- **Actors:** At the start of each race, the game writes a table with the number of actors and particle sources. The table
  has columns for one player and for two players.
- **Memory:** If there is no memory for a resource, the game writes its type, its number, its size and the largest free
  block.
- **`DUMP` and `CHKSUM`:** These console commands also write to the log.

Source files: `RB_vRunMainLoop` in [Rumble.c](../src/Rumble.c) and [UStream.c](../src/UStream.c).
