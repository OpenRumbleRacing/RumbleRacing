# The password system

This document tells you how the passwords of Rumble Racing operate. It compares two versions:
the prototype (7 February 2001) and the US release (21 March 2001).

## Summary

- The passwords are the same in the two versions. The code that examines them has the same effect.
- The data contains 52 passwords. The game accepts 51 of them.
- One password, `APMSSWDRO`, unlocks everything. The game never shows it to the player.
- 14 passwords are for progress in the cups. 36 passwords are for one car each.
- 12 of the 51 passwords change nothing, because their items are available from the start.
- A password only unlocks items. It does not lock items, and it does not remove records.
- The game does not calculate passwords. It compares the text of the player with a list.

## The most useful passwords

| Password | Result |
| --- | --- |
| `APMSSWDRO` | Unlocks all cars, classes, tracks and cups, and the "Grand Champion" movie. |
| `ZEAGTLUKE` | Unlocks all of these items, but not the 14 secret cars. |

## How to enter a password

1. Open the game options.
2. At "Load and Save", select "Password", and then push the cross button.
3. Select each character in the grid, and push the cross button. The grid has A to Z, 0 to 9, space, delete and enter.
4. When you have nine characters, select enter.
5. The game asks: "Password will update current data. Do you want to continue?" Select "Yes". "No" is the initial selection.

The triangle button closes the screen.

| Condition | Message |
| --- | --- |
| The text has less than nine characters. | "Your password is still incomplete." |
| The text is not in the list. | "You have entered an incorrect password." |

All passwords have nine characters. They contain only letters and numbers. The space is never necessary.

**After you enter a password, save the game manually.** The password code does not tell the game to ask you to save.
A usual save to the memory card includes the unlocked items.

## The master password

`APMSSWDRO` (text 2110) unlocks these items:

- All 36 cars, in the Rookie, Pro and Elite classes
- All 13 cups
- All 15 tracks. It also sets a flag for a track named "Unknown" (`DA4.TRK`), but that track is not in the menu or in the data.
- The "Grand Champion" item in the "About EA" menu, which plays `PAYOFF.FLM`

The letters are the letters of "MPASSWORD". **Inference:** this is short for "master password".

The game has code to get this password for display (`FE_GetPassword(-2)`), but nothing calls that code.

After you use it, the password screen shows `ZEAGTLUKE`, because that is the password for the last level of progress.

## The cup passwords

Each cup password gives a level of progress. **A password also gives all the items in the rows above it.**
At the start, the player has Rookie Cup 1, 11 cars and three tracks: True Grits, Flip Out and Car Go.

| Password | Level | New cup | New track | New car | Other items |
| --- | --- | --- | --- | --- | --- |
| `DTLEFATLU` | 0 | - | - | - | Nothing. This is the start condition. |
| `KOZIEC1PU` | 1 | Rookie Cup 2 | So Refined | Dragon | - |
| `KZOIEC2PI` | 2 | EA Rookie Cup | Passing Through | Mandrake | - |
| `OORKIEPUC` | 3 | Pro Cup 1 | Sun Burn | Maelstrom | Pro class |
| `P1PROC1PU` | 4 | Pro Cup 2 | Falls Down | Cataclysm | - |
| `Q2PROC2YT` | 5 | Pro Cup 3 | The Gauntlet | Escargot | - |
| `P3PROC3LM` | 6 | EA Pro Cup | Touch and Go | El Diablo | - |
| `AEPPROPUC` | 7 | Elite Cup 1 | Surf and Turf | Road Kill | Elite class |
| `ILETEC1MB` | 8 | Elite Cup 2 | Coal Cuts | Jolly Roger | - |
| `ILCTEC2VB` | 9 | Elite Cup 3 | Wild Kingdom | Malice | - |
| `ILQTEC3PU` | 10 | Elite Cup 4 | Over Easy | Direwolf | - |
| `LEAITEPUC` | 11 | EA Elite Cup | Outer Limits | Blue Devil | - |
| `YEAMPLOWW` | 12 | EA Stunt Cup | - | - | "Grand Champion" movie |
| `ZEAGTLUKE` | 13 | - | Circus Minimus | - | - |

- "Pro class" and "Elite class" apply to all the cars that are unlocked, and that includes secret cars.
- Level 12 does not have a new track, because Flip Out is available from the start.
- Level 12 makes the movie available in the menu. It does not start the movie. If you win the EA Elite Cup, the movie starts.

### When the game shows a cup password

- On the "Congratulations" screen, when you unlock a cup or Circus Minimus
- On the password screen, if you have more than the start condition

To select the password, the game counts the open cups in sequence. If Circus Minimus is open, it adds one level.

## The car passwords

A car password unlocks one car in the Rookie class. If The Banger (car 0) has the Pro or Elite class,
the new car gets that class also.

### Secret cars

Cup passwords do not unlock these 14 cars. You can also unlock them in a race. When you unlock one, the
"Congratulations" screen shows its password.

**Inference:** the data of the track sets a flag when the player finds a secret car. The C code only reads the flag.
We did not examine the track data.

| Password | Car number | Car |
| --- | --- | --- |
| `TLACOBTLA` | 22 | Cobalt |
| `PTOATRTOI` | 23 | Patriot (release: Revolution) |
| `HGIROLREL` | 24 | High Roller |
| `AMHBRAAMH` | 25 | Hornet (release: Stinger) |
| `UBTCKSTOH` | 26 | Buck Shot |
| `OPSRTISUC` | 27 | Sporticus |
| `BSUIGASUM` | 28 | Gamecus |
| `VTYANIYTT` | 29 | Van Itty |
| `KCEROCTEK` | 30 | Redneck Rocket |
| `THTORHROT` | 31 | Thor |
| `ABOGOBOGA` | 32 | Bago (release: Road Trip) |
| `CDAAPTNIA` | 33 | Road Captain (release: Interceptor) |
| `NALDSHHSD` | 34 | Land Shark (release: XXS-TOMCAT) |
| `1AREXT1AR` | 35 | Vortex |

### Other cars

The game accepts these passwords, but it never shows them.

| Password | Car number | Car | Result |
| --- | --- | --- | --- |
| `EHTBANREG` | 0 | The Banger | None. The car is available from the start. |
| `REVSTRKAE` | 1 | Silver Streak | None. The car is available from the start. |
| `CSSAKKSOI` | 2 | Widow Maker | None. The car is available from the start. |
| `OMENLENOM` | 3 | Serpent | None. The car is available from the start. |
| `EETMANEET` | 4 | Mantee | None. The car is available from the start. |
| `SUMCLERAC` | 5 | Muscle Car | None. The car is available from the start. |
| `ITSBERSUI` | 6 | Tiberius | None. The car is available from the start. |
| `OMENDENOM` | 7 | Demon (release: Maniac) | None. The car is available from the start. |
| `MNAININAV` | 8 | Van Go | None. The car is available from the start. |
| `GOHENAROT` | 9 | Hog-en-ator | None. The car is available from the start. |
| `PRULEHEZA` | 10 | Purple Haze | None. The car is available from the start. |
| `NOGDRANOG` | 11 | Dragon | Unlocks the car. Cup password 1 also does this. |
| `AMENDREKA` | 12 | Mandrake | Unlocks the car. Cup password 2 also does this. |
| `EAMLSTMOR` | 13 | Maelstrom | Unlocks the car. Cup password 3 also does this. |
| `TACACLMSI` | 14 | Cataclysm | Unlocks the car. Cup password 4 also does this. |
| `SETCARTOG` | 15 | Escargot | Unlocks the car. Cup password 5 also does this. |
| `LEODIAOLB` | 16 | El Diablo | Unlocks the car. Cup password 6 also does this. |
| `ORLADKLLI` | 17 | Road Kill | Unlocks the car. Cup password 7 also does this. |
| `LLOYROREG` | 18 | Jolly Roger | Unlocks the car. Cup password 8 also does this. |
| `ECIMALECI` | 19 | Malice | Unlocks the car. Cup password 9 also does this. |
| `PUSERBDRI` | 20 | Direwolf | Unlocks the car. Cup password 10 also does this. |
| `ULBEDELIV` | 21 | Blue Devil | Unlocks the car. Cup password 11 also does this. |

### Old names in the passwords

Most car passwords are the name of the car with its letters in a different sequence. Often, letters are also missing or repeated.
For example, `PTOATRTOI` has the letters of "PATRIOT". Some passwords do not agree with the car name:

| Password | Letters | Name in the prototype | Name in the release |
| --- | --- | --- | --- |
| `PUSERBDRI` | SUPERBIRD | Direwolf | Direwolf |
| `OMENDENOM` | DEMON | Demon | Maniac |
| `PTOATRTOI` | PATRIOT | Patriot | Revolution |
| `ABOGOBOGA` | BAGO | Bago | Road Trip |

The release changed the names of six cars, but it did not change their passwords.
**Inference:** the passwords show earlier names, and "Superbird" is an earlier name of Direwolf.

## The password that does not operate

`2ATEXT2AR` (text 2176) is in the data of the two versions, but the game does not accept it.
It has the letters of "EXTRA2", and it comes after `1AREXT1AR` ("EXTRA1", the Vortex). It is in the position of car 36.
The game has only cars 0 to 35, and the code stops at 35.

**Inference:** the developers planned one more car.

## Where the passwords are

The passwords are not in the executable. They are in `DATA/FEND/FE2.TRK`, in the text resource `TxtR`
(`CES-STRINGS-TEXTBOX.TXR`). The resource is compressed, so a search of the disc for a full password can fail.
Each text has a number:

| Text number | Contents |
| --- | --- |
| 2100 to 2106 | Messages and labels |
| 2110 | Master password |
| 2120 to 2133 | Cup passwords, levels 0 to 13 |
| 2140 to 2175 | Car passwords, cars 0 to 35 |
| 2176 | The password that does not operate |

The mixed letters are not a code that the game solves. The player must enter the letters exactly as they are in the data.

We found no code that uses texts 2104 ("Enter Password") and 2106 ("Grand Champion Password:") directly.

## Differences between the prototype and the release

| Subject | Prototype | Release |
| --- | --- | --- |
| Passwords | 52 in the data | The same 52 |
| Password screen, and the code that gets, examines and applies a password | - | The same C code |
| Search for a text number (`FE_FindTextRes`) | Looks at each text in sequence | Binary search. It finds all 52 passwords. |
| Car names | Demon, Patriot, Hornet, Bago, Road Captain, Land Shark | Maniac, Revolution, Stinger, Road Trip, Interceptor, XXS-TOMCAT |
| Screen for a new class | Does not change the class that the players have selected | Moves the selection of each player up to the new class |

The data of the European version (27 March 2001) has the same passwords in English, French and German.

## An older password system

The link map of the prototype gives the names of parts that the linker removed: the file `UPasswrd.c`, and the
tables `pPasswordChart1` and `pPasswordChart2` of `FE_Utils.c`. Their contents are not in the executable.

**Inference:** an earlier system used tables to make or read passwords, and the list of fixed passwords replaced it.

## The functions

| Function | File | Task |
| --- | --- | --- |
| `FE_HandleET_Password` | `src/FE_Menus.c` | Operates the password screen. |
| `FE_VerifyPassword` | `src/FE_Utils.c` | Tells if a password is in the list. |
| `FE_SetPassword` | `src/FE_Utils.c` | Finds the type of the password and unlocks its items. |
| `FE_GetPassword` | `src/FE_Utils.c` | Gets the password that the game shows. |
| `FE_UnlockFeatures` | `src/FE_Core.c` | Unlocks everything. |
| `FE_UnlockFeaturesForTopCup` | `src/FE_Core.c` | Unlocks the items up to a given level. |
| `FE_CheckLockingStatus` | `src/FE_Core.c` | Unlocks items after a race, without a password. |

## How we found this

- We read the C code in this repository. The password functions agree byte for byte with the two executables.
- We extracted the text resource from `FE2.TRK` of each version, and compared all the passwords.
- We read the car names, the character grid and the track lists from the two executables.
- The release data came from the folder `../rumble-racing-re/DATA`. Its dates agree with the US release.
- We did not run the game. The results in this document come from the code and the data.
