# Vector unit micro code

This document describes the micro code of the two vector units (VU0 and VU1) of Rumble Racing. It also gives the
differences between the prototype (7 February 2001) and the release (21 March 2001).

- `src/LLVU0_A.dsm` has the micro code for VU0. The game uses it for matrix and collision calculations.
- `src/LLVU1_A.dsm` has the micro code for VU1. The game uses it to draw.

The facts come from the micro code, the C code and the two executables. We also compared each formula with the micro
code in a small simulator, with random input. The simulator does not have the exact timing of the hardware. We did not
run the micro code on a console or in an emulator.

## Differences between the versions

| | Prototype | Release |
| --- | --- | --- |
| VU0 code | 2,864 bytes | The same bytes |
| VU1 code | 12,272 bytes | 11,584 bytes |
| VU1 instruction pairs | 1,526 | 1,440 |
| VU1 programs | 12 numbers, and the glow program | The same |
| Vertex counters | Yes | No |
| Loop of LambLit | 19 pairs for each vertex | 18 pairs for each vertex |
| Loop of LambLit_Clip | 24 pairs for each vertex | 23 pairs for each vertex |

No program was added or removed. Only two things changed: the vertex counters and the two LambLit programs.
All programs keep the same input and drawing method.

### The vertex counters

In the prototype, most programs add their number of vertices to a counter in VU1 memory. The function
`LLVU1_ReadAndResetCollectDataCounter` reads the counters after each frame. A command of the debug console shows them.
The same function also examines the two GIF tags for cut triangles and tells the caller if they are damaged.

The release does not have these counters, the function or the console. As a result, each program that had a counter is
4 or 5 pairs shorter. LambLit and LambLit_Clip changed more (see below), and ExploFaces had no counter. The counters were not in the vertex loops. Thus, this change saves time only once for each strip or cut.

### The LambLit programs

The developers put the instructions of LambLit and LambLit_Clip in a new order. These are the results:

| | Prototype | Release |
| --- | --- | --- |
| LambLit: last vertex of a strip | Has its own code after the loop (13 pairs) | Is in the loop. Only 2 pairs follow |
| LambLit_Clip: last vertex of a strip | Has its own code after the loop | The same |
| Ambient light | `ambient * max(0, 1 + w of the light rows)` | `ambient * 1` |
| Word with the "no draw" bit | Only bit 15 can be set | Other bits can also be set |

- The ambient light is the same if the `w` values of the light rows are 0. For an object with a matrix,
  `Object3D_vSetLightingEnvironmentDisplayStates` sets them to 0. We did not examine the light data of other objects.
- In the release, the "no draw" word is 0 or 0xFFFFFFFF. The prototype keeps only bit 15 (0x8000). Thus, bit 15 is the
  same in the two versions.

### Size of each routine

The sizes are in instruction pairs.

| Routine | Prototype | Release | Difference | Cause |
| --- | --- | --- | --- | --- |
| ExploFaces | 106 | 106 | 0 | |
| `LoadMatrixAll` | 18 | 18 | 0 | |
| LambLit | 73 | 56 | -17 | Counter, new order |
| LambLit_Clip | 83 | 76 | -7 | Counter, new order |
| SpecLit and SpecLit_Clip | 99 | 95 | -4 | Counter |
| EnvMap and EnvMap_Clip | 87 | 83 | -4 | Counter |
| Glow | 57 | 52 | -5 | Counter |
| Particle_Clip | 51 | 47 | -4 | Counter |
| Particle | 55 | 50 | -5 | Counter |
| ShadowMask | 49 | 45 | -4 | Counter |
| `LoadMatrix` | 13 | 13 | 0 | |
| PreLit | 66 | 62 | -4 | Counter |
| PreLit_Clip | 70 | 66 | -4 | Counter |
| `FullClip` | 140 | 140 | 0 | |
| `IntersectWithPlan` | 65 | 61 | -4 | Counter |
| PreLit_FastClip | 60 | 56 | -4 | Counter |
| AnimPreLit | 71 | 67 | -4 | Counter |
| AnimPreLit_Clip | 83 | 79 | -4 | Counter |
| FlatRect | 101 | 97 | -4 | Counter |
| FlatRectFix | 80 | 76 | -4 | Counter |
| FlatCyl | 99 | 95 | -4 | Counter |
| **Total** | **1,526** | **1,440** | **-86** | |

## How to examine the micro code

| Command | Function |
| --- | --- |
| `make vu` | Assembles the two files and compares them with the prototype. |
| `make vu VERSION=release` | Compares the two files with the release. |
| `python3 tools/vu.py -l LLVU1_A.dsm` | Shows the code with its micro addresses. |
| `python3 tools/vu.py -t` | Tests the instruction table of the assembler. |

To use the release with `tools/vu.py`, put `VERSION=release` before the command.

The two versions use the same source files. The directives `.ifdef VERSION_RELEASE`, `.ifndef`, `.else` and `.endif`
select the code. The micro code agrees with the two executables, byte for byte.

The release has no link map. Thus, for the release, the tool compares only the bytes and the 48 values of
`DS_suipVUEntryPoints`. The other label names come from the prototype.

The release has the VU0 code at `0x1D7C00` and the VU1 code from `0x1D8730` to `0x1DB470`. The DMA tag of the VU1 code
has 0x2D3 quadwords after it.

## Conventions

- One source line is one instruction pair: the upper instruction, then the lower instruction. The two instructions
  read the register values from before the pair.
- A VU memory address is a number of quadwords. One quadword is 16 bytes.
- A VU1 micro address is a number of instruction pairs. A VU0 micro address is a number of bytes, because `vcallms` uses bytes.
- A matrix has four row vectors: `out = x*row0 + y*row1 + z*row2 + w*row3`.
- Each vertex has 6 clip flags: +x 1, -x 2, +y 4, -y 8, +z 0x10, -z 0x20. The newest vertex has the lowest bits.
- "No draw" is bit 15 of the last word of XYZ (the ADC bit). If it is set, the GS does not draw the triangle that ends
  at that vertex.

---

# VU0

This part applies to the two versions.

The C code puts the input in registers, starts a routine with `vcallms`, and stores the result from registers.
All `vcallms` offsets in the C code agree with the labels.

| Offset | Routine | Input | Output |
| --- | --- | --- | --- |
| 0x000 | VU0_Mat1MulMat2 | A = vf01-04, B = vf05-08 | vf09-12 |
| 0x080 | VU0_Mat1MulMat4 | A = vf01-04, C = vf13-16 | vf17-20 |
| 0x100 | VU0_TransposeMat1InMat2AndMulVec | M = vf01-04, v = vf09 | vf10, vf05-08 |
| 0x160 | VU0_TransposeXYZMat1InMat2AndMulVec | M = vf01-03, v = vf09 | vf10, vf05-07 |
| 0x1A8 | VU0_GetElevNormal | a, b, c = vf10-12, point = vf13 | vf14, vf17.x |
| 0x228 | vu0_IsPointOverTrackPoly | corners vf10-13, point vf14 | vf15-19.x |
| 0x2C0 | VU0_MatYPR | sines and cosines vf05-07 | vf25-27 |
| 0x318 | VU0_InvertNormalized | M = vf15-18 | vf01-04 |
| 0x358 | VU0_InvertScaled | M = vf15-18, vf19 | vf01-04 |
| 0x3B8 | VU0_BoxFenceCollision | see below | vi01 |
| 0x848 | VU0_Build8Corners | vf05-08, vf28, vf29 | vf20-27, vf18, vf19 |
| 0xA00 | VU0_ComputeFencePenetration | vf20-27, vf04, vf14 | vf15, vf17 |
| 0xAD0 | VU0_ScaleB2WandTranspose | vf05-07, vf18 | vf01-03, vf05-07 |

## Matrix routines

**VU0_Mat1MulMat2** multiplies two matrices: `out[i] = sum over k of A[i][k] * B[k]`. The result applies A first, then B.
**VU0_Mat1MulMat4** does the same with other registers. Thus, `Camera_SetupTransformation` can start two
multiplications one after the other. `Mat_MulLoaded` and `Camera_MulAll` use the first routine.
These helpers are in the camera, particle, car assembly, collision, twister, lightning and front end code.

**VU0_TransposeMat1InMat2AndMulVec** calculates `out[i] = dot(v, M[i])` with 4 components.
`Vec_DotLoaded` uses it in `VehicleSuspension_Simulate`.

> **Defect in the original:** one instruction uses vf08.w in the same pair that sets it. Thus, it gets the old value. The error in `out.w` is
> `(old vf08.w - M[3].w) * v.w`. The caller uses `out.w` for the fourth wheel. There is no error if `v.w` is 0. We did
> not examine if it is always 0.

**VU0_TransposeXYZMat1InMat2AndMulVec** does the same for a 3x3 matrix. It turns v by the inverse of a rotation, and
`out.w = v.w`. The car, physics and collision code uses it through `Vec_InverseRotateLoaded`.
This routine has no [e] bit. Thus, it continues into VU0_GetElevNormal. The result in vf10 stays correct, but vf11-17,
vi01, vi02, ACC and Q change.

**VU0_MatYPR** makes a rotation matrix from three angles. `mat44flt_EulerAngles` uses it.

- Input: vf05 = (sin a, 0, cos a, 0), vf06 = (0, cos b, sin b, 0), vf07 = (cos c, sin c, 0, 0).
- Output: the rows of `Rz(c) * Rx(b) * Ry(a)`, with w = 0.
- `Rz = [c s 0; -s c 0; 0 0 1]`, `Rx = [1 0 0; 0 c s; 0 -s c]`, `Ry = [c 0 -s; 0 1 0; s 0 c]`.

**VU0_InvertNormalized** makes the inverse of a matrix that has only rotation and translation. It transposes
the rotation, then uses the result to transform the negative translation.
**VU0_InvertScaled** does the same for a matrix with a scale in its rows. vf19 has the reciprocal of each scale.
The routine squares these values and multiplies vf15-17 by them. The camera, `HashCol_TestFineCollision` and
`OL_vBuildElementEnvironmentMappingMatrices` use these routines.

**VU0_ScaleB2WandTranspose** multiplies vf05, vf06 and vf07 by vf18.x, vf18.y and vf18.z. It puts the transpose of the
result in vf01-03. It is the last routine and has no [e] bit. Thus, the VU continues after the end of the code. We do
not know what stops it.

## Track routines

**VU0_GetElevNormal** calculates the normal of a triangle and the height of its plane at a point. `TrkInfo_GetElevNormal` uses it.

- `n = (b-a) x (c-a)`. The length of n is not 1.
- The height is the y value of the plane at the x and z of the point.
- If `n.y` is 0 (label `verticalWall`), the height is `a.y`.

**vu0_IsPointOverTrackPoly** finds on which side of five edges a point is. `TrkInfo_IsPointOverTrackPoly` uses it.

- The edges are 1-3, 1-2, 2-3, 0-1 and 3-0. The results are in vf15 to vf19, in that order.
- For an edge from p to q, `side = (q.x-o.x)*(p.z-o.z) - (p.x-o.x)*(q.z-o.z)`.
- The CPU examines the signs. Edge 1-3 divides the four-sided polygon into two triangles.

## Fence routines

`TrkInfo_CollideBBoxWithFencesFunc` uses these three routines and VU0_ScaleB2WandTranspose.

**VU0_BoxFenceCollision** finds if a box touches a flat rectangle (the fence). It uses the separating axis method.

| Register | Input |
| --- | --- |
| vf05-07 | Box axes, multiplied by half the size |
| vf01-03 | Transpose of vf05-07 |
| vf12 | Up direction, multiplied by half the height |
| vf13 | Direction along the fence, multiplied by half the length |
| vf14 | Normal |
| vf09-11 | Transpose of up, along and delta |
| vf19 | (1.0, -, 0.001, -) |

The routine examines 10 axes: the normal, 3 box axes, up x box axes, and along x box axes. An axis separates the shapes if:

    sum |axis . box_i| + |axis . up| + |axis . along| + 0.001 - |axis . delta| < 0

vi01 is 0 if an axis separates the shapes. If no axis separates them, vi01 is 1.

**VU0_Build8Corners** calculates the 8 corners of a box. vf05-08 = matrix, vf28 = half size, vf29 = offset.

- vf20 to vf27 have the corners. The signs of x, y and z are: +++ ++- +-+ +-- -++ -+- --+ ---.
- vf18 has the smallest x, y and z. vf19 has the largest.
- The corners stay in the registers. `Mat_StoreCorners` in `UCollide.c` stores them later.

**VU0_ComputeFencePenetration** calculates `d = (corner - center) . normal` with x and z only. vf15 has the results for
corners 0-3, and vf17 has the results for corners 4-7.

---

# VU1

This part applies to the two versions, unless the text names one version.

## Data memory

| Address | Contents |
| --- | --- |
| 0x00-0x03 | Transform 0: object to screen |
| 0x04-0x07 | Transform 1 (toClip) or 2 (toGSClip), for the clip flags |
| 0x08-0x0B | Transform 3 (toWClip), 4 (light directions, eye in row 3) or 6 (environment axes) |
| 0x0C-0x0F | Transform 5 (light colors, ambient in row 3) or 7 (environment parameters) |
| 0x0C-0x17 | For the \_Clip programs: 6 planes, each {normal, point}. 0 near, 1 not used, 2 -y, 3 +y, 4 -x, 5 +x |
| 0x18.., 0x2D.. | `FullClip`: two polygon buffers, {color, ST, position} for each vertex |
| 0x45.., 0x5E.. | `FullClip`: two GIF packets, used one after the other. `LLVU1_InitModule` writes their tags |
| 0x77 | Clip box of the flat programs: center x, center y, center of w, half size |
| 0x78 | Projection of the flat programs |
| 0x79 | x, y: view center, less 2048 |
| 0x7A | Color scale, 128 in all components |
| 0x7B-0x7D | Prototype: vertex counters (floats). Release: not used |
| 0x7E | x: animation phase. w: fade distance of point particles |
| 0x80-0x23F, 0x240-0x3FF | The two input buffers (BASE 0x80, OFFSET 0x1C0). Each output packet starts at +0xE0 |

`FullClip` also saves registers in 0x77 to 0x79. This destroys the values of the flat programs.

### Counters of the prototype

| Address | x | y | z | w |
| --- | --- | --- | --- | --- |
| 0x7B | PreLit, ShadowMask, AnimPreLit | PreLit_Clip, PreLit_FastClip, AnimPreLit_Clip | LambLit | LambLit_Clip |
| 0x7C | EnvMap | Glow | Vertices that each plane cut receives | SpecLit |
| 0x7D | Particles | Flat rectangles | FlatCyl points | Not used |

ExploFaces has no counter.

## Entry points

The game selects an address from `DS_suipVUEntryPoints[program][noClip][continue]`.

1. Entry `X_LdMat` loads the matrices and stops.
2. The next MSCNT starts the code at `ProcessBuffer...`. This code reads the buffer at TOP.
3. After the XGKICK, the code continues into `X`, which goes back to the start of the buffer code. The [e] bit stops it there until the next MSCNT.

Entry `X` changes the program but keeps the matrices.

These are the micro addresses of `X_LdMat`:

| No. | Program | Prototype | Release | Clip version | Prototype | Release |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | Txt_PreLit | 0x2B3 | 0x281 | Txt_PreLit_Clip | 0x2F5 | 0x2BF |
| 1 | Txt_LambLit | 0x07C | 0x07C | Txt_LambLit_Clip | 0x0C5 | 0x0B4 |
| 2 | Txt_SpecLit | 0x118 | 0x100 | Txt_SpecLit_Clip | 0x11C | 0x104 |
| 3 | Txt_EnvMap | 0x17B | 0x15F | Txt_EnvMap_Clip | 0x17F | 0x163 |
| 4 | Txt_PreLit | 0x2B3 | 0x281 | Txt_PreLit_FastClip | 0x408 | 0x3CA |
| 5 | Txt_AnimPreLit | 0x444 | 0x402 | Txt_AnimPreLit_Clip | 0x48B | 0x445 |
| 6 | Sld_Particle | 0x23E | 0x215 | Sld_Particle_Clip | 0x20B | 0x1E6 |
| 7 | Sld_FlatRect | 0x4DE | 0x494 | The same program | | |
| 8 | Sld_FlatRectFix | 0x543 | 0x4F5 | The same program | | |
| 9 | Sld_FlatCyl | 0x593 | 0x541 | The same program | | |
| 10 | Txt_ShadowMask | 0x275 | 0x247 | The same program | | |
| 11 | Sld_ExploFaces | 0x000 | 0x000 | The same program | | |
| - | GlowStartLdMat | 0x1D2 | 0x1B2 | None | | |

The glow program is not in the table. `UColGlow.c` starts it.

## Input and output

The input at TOP has these parts, in this sequence:

1. One quadword: x = number of strips, y = number of header quadwords.
2. The header. The program copies it to the output. It contains values for GS registers.
3. The strips. Each strip has a GIF tag and its arrays. The low 15 bits of the tag are the vertex count n.

Each array has n quadwords:

| Program | Arrays |
| --- | --- |
| LambLit, SpecLit | Normals, positions, ST |
| EnvMap | Positions, normals |
| PreLit | Positions, ST, RGBA as integers |
| AnimPreLit | The same as PreLit. One quadword {rate s, rate t, frames, step} comes before each tag |
| ShadowMask | Positions |

Bit 0 of the z of the normal tells the program to draw the triangle that ends at this vertex. PreLit uses bit 0 of the blue value.

The output for each vertex is ST and Q (multiplied by 1/w), RGBA, and XYZ in the GS 12.4 format.
The \_Clip programs also do not draw a triangle if a vertex is outside transform 1 or 2. The programs that use `FullClip` are different. See below.

## Programs for models and the track

**LambLit** calculates the light from 3 lights. The scale is from 0x7A.

    rgb = min(255, scale * (ambient + sum over 3 lights of max(0, N.L) * C))

**SpecLit** adds `eye.w * max(0, R.L)^4` to the factor of each light. `R = 2(N.V)N - V`, and V is the direction to the
eye (row 3 of 0x08). Thus, `eye.w` is the strength of the bright reflection.

**EnvMap** calculates ST from the reflected eye direction R. The eye is at 0x0F, in object space.

- The program puts R through the axes at 0x08 and exchanges y and z.
- `r = R.xy / 2`. If `R.z < 0`, then `r = r/|r| - r`.
- `ST = offset (0x0E) + r`.
- 0x0D has the color as four integers.
- The program adds 0x0C.w to the screen z after the division by w.

**PreLit** only transforms the vertices.

**AnimPreLit** also adds `trunc(frac(rate * phase) * frames) * step` to ST.

**ShadowMask** writes positions with one constant color word, 0x3F8000FF, in each component.

**PreLit_FastClip** does not draw a triangle if one of its vertices is outside.

**PreLit_Clip** and **AnimPreLit_Clip** use `FullClip` to cut triangles. For each triangle:

1. If all three vertices are outside one plane of -z, -y, +y, -x or +x, the program does not draw the triangle.
2. If the triangle crosses the near plane, the program cuts it at the near plane and then at the four sides.
3. If all vertices are inside toWClip (two times the view size), the program does not cut the triangle. The GS removes the parts outside the view.
4. In all other conditions, the program cuts the triangle at the side planes that it crosses.

A cut triangle goes out in its own packet from 0x45 or 0x5E, with a maximum of 8 vertices. The strip then does not draw that triangle.
The program sends the header first, one time only. AnimPreLit_Clip does not cut a triangle that has a vertex behind the far plane.

`IntersectWithPlan` cuts a polygon at one plane (one Sutherland-Hodgman step). The plane is a normal and a point. The routine also calculates the color and ST of the new vertices.

## Programs for effects

**Particle** draws GS points. Its input is pairs of {position, color}. `alpha = alpha * min(w, fade) / w`, and the fade value is 0x7E.w.

**FlatRect** draws a rectangle that faces the camera. Its input is a position, {cos, sin, -, half size} and a color.

- Half of each axis is `size * distance / w` in pixels. The program multiplies y by the aspect.
- The corners are a+b, -a+b, a-b and -a-b. Their ST values are (1,1), (1,0), (0,1) and (0,0).
- 0x78 has {aspect, view ratio, distance, half view width}.
- The program does not draw the rectangle in one of these conditions:
  - A corner is more than 2000 from 2048.
  - w is less than 0.01.
  - All four corners are outside one side of the view.

**FlatRectFix** does the same, but the size is in pixels at all distances. It does not examine the sides of the view.

**FlatCyl** draws a ribbon for lightning and trails. Its input is pairs of {point, half width in w} and {color}.

- Each point gives two vertices, at +/- `width * distance / w`.
- The width is perpendicular to the normalized sum of the screen directions before and after the point.
- S is 0 and 1 for alternate points. T is 0 and 1 across the width.
- 0x78 has {-, aspect, distance, -}.

> **Defect in the original:** after `_LdMat`, the first near test uses vf15.z before the program loads the clip box into vf15.

**ExploFaces** draws the fragments of a broken object. It uses the same light calculation as LambLit. Its input has 0x91 quadwords at TOP:

| Offset | Contents |
| --- | --- |
| +0x00 | 6 header quadwords |
| +0x06 | One normal |
| +0x07 | 24 faces of 4 quadwords: corners a, b and c, then the ST of a and b. The w values of a and b have the ST of c |
| +0x67 | 24 positions. w is alpha as an integer |
| +0x7F | 6 rotations of 3 rows. Each rotation is for 4 faces |

> **Defect in the original:** `madday` comes before `mulaz`. Thus, the light calculation does not use the y part of the normal.

**Glow** draws a glow shape. Its input is the center, axis x, axis y, the radii (x inner, y outer), the inner color, the
outer color, a GIF tag, and vertices {x, y, z, flags}.

- `position = center + radius * (x * axis x + y * axis y)`.
- Flag bit 0 selects the inner radius and color. If it is not set, the program uses the outer radius and color.
- Flag bit 1 is "no draw".
- The program ends with the [e] bit. The next MSCNT starts at `GlowStart`.
- `ColGlow_MakeShapes` uses the address of the program in bytes: 0xE90 in the prototype and 0xD90 in the release.

The two defects in VU1 and the defect in VU0 are in the two versions.
