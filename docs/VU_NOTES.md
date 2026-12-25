# VU micro code: notes on LLVU0_A.dsm and LLVU1_A.dsm

Facts below come from the micro code itself, from the C code, or from the image. Lines that start with
**Inference** are not proven. Every formula was also compared with a run of the micro code in a small
simulator written for this work (random inputs). The simulator has no exact pipeline timing, and nothing
was run on a console or in an emulator.

Micro addresses are those of the prototype, unless the text says release. The last section tells what is
different in the release.

## Check

    python3 tools/vu.py                  assemble both files, compare every byte and label
    python3 tools/vu.py -l LLVU0_A.dsm   listing with micro addresses
    python3 tools/vu.py -t               self-test of the instruction table
    make vu VERSION=release              the same check for the release

One source serves both versions: `.ifdef VERSION_RELEASE`, `.ifndef`, `.else`, `.endif`. The release has no map, so
only the bytes and the 48 values of `DS_suipVUEntryPoints` are compared there. Other labels are carried over.

## Conventions

- One source line is one pair: upper half, then lower half. Both halves read the old register values.
- VU memory addresses count quadwords. Micro addresses below count instruction pairs for VU1, and bytes
  for VU0, because `vcallms` takes bytes.
- Matrices are four row vectors: `out = x*row0 + y*row1 + z*row2 + w*row3`.
- Clip flags, 6 bits per vertex, newest vertex lowest: +x 1, -x 2, +y 4, -y 8, +z 0x10, -z 0x20.
- "No draw" for a vertex means that the ADC bit (bit 15 of the last word of XYZ) is set. The GS then does
  not draw the triangle that ends at that vertex.

---------------------------------------------------------------------------------------------------

# VU0

All data goes through registers. The C helpers load them, do `vcallms offset`, and store the result.
All `vcallms` offsets in the C agree with the labels.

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

**VU0_Mat1MulMat2, VU0_Mat1MulMat4.** `out[i] = sum over k of A[i][k] * B[k]`: first transform A, then B.
The second routine is the same with other registers, so that two products can be started in turn
(`Camera_SetupTransformation` does this). `Mat_MulLoaded` and `Camera_MulAll` call the first one. They are
expanded in the camera, particle, car assembly, collision, twister, lightning and front end code.

**VU0_TransposeMat1InMat2AndMulVec.** `out[i] = dot(v, M[i])`, with 4 components. Called by
`Vec_DotLoaded` in `VehicleSuspension_Simulate`.
*Defect in the original:* the instruction that adds `M[3].w * v.w` is paired with the move that sets
vf08.w, so it uses the old vf08.w. `out.w` is wrong by `(old vf08.w - M[3].w) * v.w`. The caller uses `out.w`
(fourth wheel). There is no error if v.w is 0; whether it always is there was not checked.

**VU0_TransposeXYZMat1InMat2AndMulVec.** The same for 3x3: rotates v by the inverse of a rotation;
`out.w = v.w`. There is no [e] bit, so it runs on through VU0_GetElevNormal. vf10 stays correct, but
vf11-17, vi01, vi02, ACC and Q change. Called by `Vec_InverseRotateLoaded` in the car, physics and collider code.

**VU0_GetElevNormal.** `n = (b-a) x (c-a)`, not normalized. `height` = y of the plane at the point's
x and z. If `n.y == 0` (label `verticalWall`), height = a.y. Called by `TrkInfo_GetElevNormal`.

**vu0_IsPointOverTrackPoly.** For the edges 1-3, 1-2, 2-3, 0-1, 3-0 (p to q), in vf15 to vf19:
`side = (q.x-o.x)*(p.z-o.z) - (p.x-o.x)*(q.z-o.z)`. The CPU tests the signs. The edge 1-3 divides the
quadrangle into two triangles. Called by `TrkInfo_IsPointOverTrackPoly`.

**VU0_MatYPR.** Input: vf05 = (sin a, 0, cos a, 0), vf06 = (0, cos b, sin b, 0), vf07 = (cos c, sin c, 0, 0).
Output rows: `Rz(c) * Rx(b) * Ry(a)` with
`Rz = [c s 0; -s c 0; 0 0 1]`, `Rx = [1 0 0; 0 c s; 0 -s c]`, `Ry = [c 0 -s; 0 1 0; s 0 c]`; w = 0.
Called by `mat44flt_EulerAngles`.

**VU0_InvertNormalized.** Rotation and translation only: transposes the rotation and transforms the
negative translation with it. **VU0_InvertScaled** does the same for a matrix whose rows have a scale;
vf19 holds the reciprocal scale of each row, which the routine squares and multiplies into vf15-17.
Callers: the camera, `HashCol_TestFineCollision`, `OL_vBuildElementEnvironmentMappingMatrices`.

**VU0_BoxFenceCollision.** A separating axis test between a box and a flat rectangle (the fence).
Input: vf05-07 = box axes times half size, vf01-03 = their transpose, vf12 = up times half height, vf13 = along
times half length, vf14 = normal, vf09-11 = up, along and delta transposed, vf19 = (1.0, -, 0.001, -).
For the 10 axes (normal, 3 box axes, up x box axes, along x box axes) the shapes are apart if

    sum |axis . box_i| + |axis . up| + |axis . along| + 0.001 - |axis . delta| < 0

vi01 = 0 as soon as one axis separates them, otherwise vi01 = 1. Called from
`TrkInfo_CollideBBoxWithFencesFunc`, as are the three routines that follow.

**VU0_Build8Corners.** vf05-08 = matrix, vf28 = half size, vf29 = offset. Corners in vf20 to vf27, signs of
x y z: +++ ++- +-+ +-- -++ -+- --+ ---. vf18 and vf19 = smallest and largest x, y, z. The corners stay
in the registers, and `Mat_StoreCorners` in UCollide.c stores them later.

**VU0_ComputeFencePenetration.** `d = (corner - center) . normal` with x and z only. vf15 = corners 0-3,
vf17 = corners 4-7.

**VU0_ScaleB2WandTranspose.** vf05-07 times vf18.x, .y, .z; vf01-03 = the transpose of the result. There is
no [e] bit and this is the last routine, so execution continues after the end of the code. What stops it
is not known.

---------------------------------------------------------------------------------------------------

# VU1

## Data memory (quadwords)

| Address | Contents |
| --- | --- |
| 0x00-0x03 | transform 0: object to screen |
| 0x04-0x07 | transform 1 (toClip) or 2 (toGSClip): for the clip flags |
| 0x08-0x0B | transform 3 (toWClip), 4 (light directions, eye in row 3) or 6 (environment axes) |
| 0x0C-0x0F | transform 5 (light colors, ambient in row 3) or 7 (environment parameters) |
| 0x0C-0x17 | for the \_Clip programs: 6 planes, each {normal, point}: 0 near, 1 not used, 2 -y, 3 +y, 4 -x, 5 +x |
| 0x18.., 0x2D.. | FullClip: two polygon buffers, {color, ST, position} per vertex |
| 0x45.., 0x5E.. | FullClip: two GIF packets, used in turn; LLVU1_InitModule writes their tags |
| 0x77 | clip box of the flat programs: center x, center y, center of w, half extent |
| 0x78 | projection of the flat programs |
| 0x79 | x, y: view center less 2048 |
| 0x7A | color scale, 128 in all components |
| 0x7B-0x7D | vertex counters (floats) |
| 0x7E | x: animation phase; w: fade distance of point particles |
| 0x80-0x23F, 0x240-0x3FF | the two buffers (BASE 0x80, OFFSET 0x1C0); each output packet starts at +0xE0 |

FullClip also saves registers in 0x77 to 0x79, so it destroys the values of the flat programs there.

Counters: 0x7B = PreLit, ShadowMask and AnimPreLit / PreLit_Clip, FastClip and AnimPreLit_Clip / LambLit /
LambLit_Clip. 0x7C = EnvMap / glow / vertices given to each plane clip / SpecLit. 0x7D = particles / flat
rectangles / flat cylinder points / not written.

## Entry points

`DS_suipVUEntryPoints[program][noClip][continue]`. Entry `X_LdMat` loads the matrices and stops. The next MSCNT
starts at `ProcessBuffer...`, which reads the buffer at TOP. After the XGKICK the code runs into `X:`, which goes
back to the start of the buffer code, where the [e] bit stops it until the next MSCNT. Entry `X` alone
changes the program and keeps the matrices.

| No. | Program, micro address of X_LdMat | Clip version |
| --- | --- | --- |
| 0 | Txt_PreLit 0x2B3 | Txt_PreLit_Clip 0x2F5 |
| 1 | Txt_LambLit 0x07C | Txt_LambLit_Clip 0x0C5 |
| 2 | Txt_SpecLit 0x118 | Txt_SpecLit_Clip 0x11C |
| 3 | Txt_EnvMap 0x17B | Txt_EnvMap_Clip 0x17F |
| 4 | Txt_PreLit 0x2B3 | Txt_PreLit_FastClip 0x408 |
| 5 | Txt_AnimPreLit 0x444 | Txt_AnimPreLit_Clip 0x48B |
| 6 | Sld_Particle 0x23E | Sld_Particle_Clip 0x20B |
| 7 | Sld_FlatRect 0x4DE | the same |
| 8 | Sld_FlatRectFix 0x543 | the same |
| 9 | Sld_FlatCyl 0x593 | the same |
| 10 | Txt_ShadowMask 0x275 | the same |
| 11 | Sld_ExploFaces 0x000 | the same |
| - | GlowStartLdMat 0x1D2, started by UColGlow.c | |

## Common input and output

Input at TOP: one quadword {x = number of strips, y = number of header quadwords}, the header (copied to the
output, for GS registers), then each strip: a GIF tag (vertex count n in the low 15 bits) and its arrays.

| Program | Arrays, n quadwords each unless stated |
| --- | --- |
| LambLit, SpecLit | normals, positions, ST |
| EnvMap | positions, normals |
| PreLit | positions, ST, RGBA as integers |
| AnimPreLit | as PreLit, with one quadword {rate s, rate t, frames, step} before each tag |
| ShadowMask | positions |

Bit 0 of the normal's z (of the blue integer for PreLit) = 1: draw the triangle that ends here.
Output per vertex: ST and Q times 1/w, RGBA, XYZ in GS 12.4 format. The \_Clip versions also do not draw a
triangle if one of its three vertices is outside transform 1 or 2, except where FullClip is described.

## Programs

**LambLit.** `rgb = min(255, scale * (ambient + sum over 3 lights of max(0, N.L) * C))`, scale from 0x7A.

**SpecLit.** Adds `eye.w * max(0, R.L)^4` to each light's factor; `R = 2(N.V)N - V`, V = direction to the eye
(row 3 of 0x08). eye.w is thus the specular strength.

**EnvMap.** Makes ST from the reflected eye vector R (eye = 0x0F in object space), put through the axes at
0x08, with y and z exchanged: `r = R.xy / 2`, and if R.z < 0 `r = r/|r| - r`; `ST = offset (0x0E) + r`. The color
is 0x0D, four integers. 0x0C.w is added to the screen z after the perspective division.

**PreLit.** Transform only. **AnimPreLit** adds `trunc(frac(rate * phase) * frames) * step` to ST.

**ShadowMask.** Positions with one constant color word 0x3F8000FF in each component.

**PreLit_FastClip.** Triangles with a vertex outside are not drawn.

**PreLit_Clip, AnimPreLit_Clip.** For each triangle:
1. all three vertices outside one plane of -z, -y, +y, -x, +x: not drawn;
2. it crosses the near plane: cut at near, then at all four sides;
3. all vertices inside toWClip (twice the view size): drawn as it is, the GS scissor does the rest;
4. otherwise: cut at the side planes that it crosses.

A cut triangle goes out as its own packet from 0x45 or 0x5E, at most 8 vertices, and the strip's own triangle is
not drawn. The header is sent first, one time. AnimPreLit_Clip does not cut a triangle with a vertex behind the
far plane. `IntersectWithPlan` is one Sutherland-Hodgman step: polygon and plane (normal, point) in, polygon out,
with color and ST interpolated.

**Particle.** Input: {position, color} pairs. GS points. `alpha = alpha * min(w, fade) / w`, fade = 0x7E.w.

**FlatRect.** Input: position, {cos, sin, -, half size}, color. A rectangle that faces the camera:
half axes = `size * distance / w` in pixels, y times the aspect. Corners a+b, -a+b, a-b, -a-b with ST
(1,1), (1,0), (0,1), (0,0). Not drawn if a corner is more than 2000 from 2048, if w < 0.01, or if all four corners are
beyond one side of the view. 0x78 = {aspect, view ratio, distance, half view width}.
**FlatRectFix.** The same with the size in pixels at any distance, and only the first test (2000 box and w).

**FlatCyl.** A ribbon for lightning and trails. Input: pairs {point, half width in w; color}. Each point gives two
vertices at +/- `width * distance / w`, perpendicular to the normalized sum of the screen directions before and after it.
S is 0 and 1 in turn, T is 0 and 1 over the width. 0x78 = {-, aspect, distance, -}.
*Defect in the original:* after \_LdMat the first near test uses vf15.z before the clip box is loaded into vf15.

**ExploFaces.** The fragments of a broken object, 0x91 quadwords at TOP: +0 six header quadwords, +6 one normal,
+7 24 faces of 4 quadwords (corners a, b, c, where a.w and b.w hold the ST of c; then the ST of a and b), +0x67 24
positions (w = alpha as an integer), +0x7F 6 rotations of 3 rows, one for each 4 faces. Lit as LambLit.
*Defect in the original:* `madday` comes before `mulaz`, so the light calculation loses the y part of the normal.

**Glow.** Input: center, axis x, axis y, radii (x inner, y outer), inner color, outer color, GIF tag, vertices
{x, y, z, flags}. Position = `center + radius * (x * axis x + y * axis y)`. Flag bit 0: inner radius and color, else
outer. Flag bit 1: no draw. Ends with [e], and the next MSCNT starts at GlowStart.

---------------------------------------------------------------------------------------------------

# Release (2001-03-21)

The VU0 code is the same, byte for byte, at `0x1D7C00`. The VU1 code is at `0x1D8730` to `0x1DB470` (its DMA tag has 0x2D3
quadwords after it): 1,440 pairs, 86 fewer than the prototype. No program was added or removed. Two things changed.

**The vertex counters are gone.** Each program lost the 4 or 5 pairs that added its vertex count to 0x7B-0x7D; those
quadwords are not used now. `LLVU1_ReadAndResetCollectDataCounter` is gone from the C also. LambLit, LambLit_Clip,
SpecLit, EnvMap, Glow, Particle_Clip, Particle, ShadowMask, PreLit, PreLit_Clip, `IntersectWithPlan`, FastClip,
AnimPreLit, AnimPreLit_Clip, FlatRect, FlatRectFix and FlatCyl had one each. ExploFaces had none and did not change.

**LambLit and LambLit_Clip were scheduled again**, with the same input, output and formula.

- The light sum starts with `ambient * 1`, not `ambient * max(0, 1 + w part of the light rows)`. The result is the same
  if the w components of the light rows are 0, which was not checked.
- LambLit: the loop has 18 pairs for each vertex, not 19, and it also does the last vertex of a strip. The
  prototype did that vertex after the loop: 13 pairs there, now 2.
- LambLit_Clip: 23 pairs for each vertex, not 25. The last vertex still has its own code.
- The word with the ADC bit is not masked with 0x8000. It is 0 or 0xFFFFFFFF, so the bit is the same, and the other
  bits of that word are set also.

| No. | Program, micro address of X_LdMat | Clip version |
| --- | --- | --- |
| 0 | Txt_PreLit 0x281 | Txt_PreLit_Clip 0x2BF |
| 1 | Txt_LambLit 0x07C | Txt_LambLit_Clip 0x0B4 |
| 2 | Txt_SpecLit 0x100 | Txt_SpecLit_Clip 0x104 |
| 3 | Txt_EnvMap 0x15F | Txt_EnvMap_Clip 0x163 |
| 4 | Txt_PreLit 0x281 | Txt_PreLit_FastClip 0x3CA |
| 5 | Txt_AnimPreLit 0x402 | Txt_AnimPreLit_Clip 0x445 |
| 6 | Sld_Particle 0x215 | Sld_Particle_Clip 0x1E6 |
| 7 | Sld_FlatRect 0x494 | the same |
| 8 | Sld_FlatRectFix 0x4F5 | the same |
| 9 | Sld_FlatCyl 0x541 | the same |
| 10 | Txt_ShadowMask 0x247 | the same |
| 11 | Sld_ExploFaces 0x000 | the same |
| - | GlowStartLdMat 0x1B2 (`ColGlow_MakeShapes` has 0xD90, the same in bytes) | |
