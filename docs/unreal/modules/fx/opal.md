# OPAL: effect kit

Frame: `../Fx.md`. Reference: `G/opalFx/` (`G/` = `packages/client/src/game/`); line numbers below are
of those files.

**Identity.** Thin clean lines, sheer glass, one travelling highlight, pale iridescence; nothing dense. Signature
elements: the upright oval mirror frame with one glint that runs round it (her emblem's single highlight), the
six-sided prism spear, one level sector of glass, a silk ribbon, hairline seams, a display case of pearl light, a
ground rim that keeps an area's radius, mist dots. She does not recoil or step with her own basic attacks.
**Palette.** PEARL `#f3eeff` (every light, mist dots, ghosts, shards), LILAC `#c7b2ff` (the `Accent` of every mesh
of the kit; no shader of the kit reads it), ICE `#bfe4ff` (mist dots, shards, second ghost), BLUSH `#ffd0e8` (mist
dots), WHITE `#ffffff` (every star flare), BREAK_RED `#ff3b5c` (broken Uplink only). The surface colour of every
pool is computed: `sheen(phase) = (0.84, 0.82, 0.95) + 0.13 × cos(2π × (phase + (0, 0.36, 0.64)))`. The team colour
enters as a share of the line colour (`Extra.x` of the line pools, 0.2 to 0.8), on the ground rim (85 %), on the
bright edge of the sector, in the spear's facets and the case's foot, and in one floor light of the basic hit.
**Kit registration** (`opalKit.ts:18-22`, `cutInLook.ts:19-25`, `figureFx/opal.ts:7`): accent `#dccdff` (the
profile's; the shared layer uses it), prep socket `socket_hand_r`, `replaces` empty. Cut-in: image
`art/characters/splash/opal.png`, tag `OPAL // PERFECTION DOESN'T AGE`, accent `#d9ccff`, focus `50% 8%`, glyph: a
still upright oval 24 px wide with a 2 px border in the cut-in accent, a white highlight (radial gradient, ellipse
30 % × 22 % at 36 % / 30 %) over a 160° gradient from white 50 % to white 8 %; it does not turn.
**Shared layer that still draws for her** (`figureFx/opal.ts`): shot bolt style 8 (an oval ring with a spear
through it and two dots behind), length 1.85, width 0.42, wake length 1.95, wake half-width 0.14; muzzle offset
(0, 0, 0.16) on `socket_hand_r`. Hand trails, all style 0 (sleek ribbon) on `socket_hand_r` unless stated, as
duration / half-width / sweep / radius / height / span° / side bias: ranged 0.24 / 0.05 / thrust / 1.25 / 1.38 / 95 /
−0.20; melee 0.26 / 0.05 / horizontal / 1.42 / 1.18 / 155 / 0; line 0.30 / 0.11 / thrust / 1.40 / 1.36 / 95 / −0.16;
cone 0.32 / 0.11 / fan / 1.75 / 1.22 / 155 / 0; circle 0.32 / 0.11 / slam / 1.35 / 1.46 / 140 / −0.16; target 0.26 /
0.11 / thrust / 1.30 / 1.40 / 100 / −0.22; move (on `socket_head_top`) 0.28 / 0.11 / dash / 1.35 / 1.35 / 75 / 0; self
0.36 / 0.11 / halo / 1.30 / 1.50 / 320 / 0. Passive: charge scale 0.85, arc style 0, arc width 0.16, jitter 0.15.
The profile's impact (`ovalPrism`, scale 1.12, life 0.26, with ring) and the respawn column also still draw
(`basicImpact` and `respawnColumn` are not replaced).

## Notation
- Units: metres, seconds, radians, as in the code; the files convert (`CyberlaneCoords`).
- `O` = caster or shooter on the ground (`Origin`), `M` = muzzle (`At` of prep, releases and casts), `A` = aim point
  (`Aim`), `T` = contact point (`At` of hits) with its height `th`, `u` = aim unit vector, `n` = (u.y, −u.x),
  `yaw(u)` = atan2(u.x, u.y). "`O + 1.2u`, h 1.3" is that ground point at 1.3 m height. `W` = `Windup`.
- Shape axes: X side (after `yaw(u)` it lies on `n`), Y up, Z forward (after `yaw(u)` it lies on `u`). Rotations:
  yaw about up, then pitch about the shape's X, then roll about the shape's Z (three.js order YXZ); spins in rad/s.
  With yaw 0 the shape's +Z is ground +y, the side the match camera stands on. `LEAN` = pitch −0.6: an upright
  shape's top leans away from the camera, so that it reads as a tall oval from above.
- Scale is written (x, y, z), start → end, in shape axes, with the code's defaults already applied. Ease is the
  exponent of Fx.md 5.2; 2.2 unless stated.
- Mesh fields: `Mode` = the code's `p1`, `I` = `Intensity` = `p2` (1.8 unless stated), `P1` = `p3`, `Extra` =
  (ex0, ex1, ex2, ex3); all 0 unless stated. `Team` = the beat's team colour unless stated; `Accent` = LILAC always.
- `Spark(kind, at, velocity (ground x, up, ground y), colour, size, life, hdr; gravity, drag)`. Defaults: gravity
  7.5 (Ember −1.4), drag 2.6 (Ember 1.8). `rand` = a new uniform number in [0, 1) at each mention.
- `ScaledCount(n)` = max(2, round(n × budget)): never fewer than 2, also for a count of 1.
- "delay d": the piece is started with a birth time d after the beat (`FCyberlaneFxMesh.Delay`; sparks and lights
  through `Schedule`). "scheduled +d": the code itself schedules a follow-up.
- `ss(a, b, x)` = GLSL smoothstep, also with a > b (falling ramp). `fadeOut(t, from)` = 1 − ss(from, 1, t).
- `open_body` = 1 away from figures, 0 on a body; `open_figure` = the same and also 0 inside team rings (Fx.md 5.4).

## Pools
Nine pools, 106 instances (`pools.ts:42-52`, shapes `geometries.ts`, shaders `shaders.ts`). Premultiplied alpha,
two-sided, no depth write. Frame, ribbon and seam share one shader text; plane and blade share one.

### OpalGround: 10, order 6.4, ground fade
Shape (`geometries.ts:68-79`): a disc of radius 1 in the XZ plane, triangle fan, centre plus 57 rim points at angle
i/56 × 2π, position (cos a, 0, sin a), UV (0.5 + 0.5 cos a, 0.5 + 0.5 sin a).
Shader (`shaders.ts:188-226`), `p` = UV × 2 − 1, `r` = |p|, discard r > 1:
- `w` = max(fwidth(r) × 1.5, 0.006). Rim = 1 − ss(0, 2w, |r − 0.965|). Hairline = 1 − ss(0, w, |r − 0.885|).
- `ang` = fract(atan2(p.x, −p.y) / 2π + 0.5). `Mode` 2 (Uplink): rim × (0.25 + 0.75 × step(ang, Extra.x)): the rim
  fills with progress.
- Mist = Extra.y × ss(1.0, 0.45, r) × (0.10 + 0.68 × n × n2) × ss(0, 0.25, t), with n = Noise(p × 0.32 +
  (0.02 Time, −0.013 Time)).r and n2 = Noise(p × 0.71 − (0.016 Time, 0.3)).g.
- `Mode` 1 (seal): q = p / (0.34, 0.52), e = |q|; emblem = 1 − ss(0, 0.05, |e − 1|); shine = (1 − ss(0, 0.5,
  |(q − (−0.3, 0.42)) × (1, 2.2)|)) × step(e, 1); a second hairline at r 0.78 (same width) is added.
- Colour = mix(sheen(ang + 0.4 r + 0.03 Time), Team, 0.85 × rim), then mix(…, white, 0.7 × shine).
- Alpha = 0.9 rim + 0.5 hairline + mist + 0.75 emblem + 0.5 shine, × the ground fade (min(1, (1 − t) × 2.4) × budget),
  × mix(0.08, 1, open_figure); discard below 0.008. Output colour × I × alpha.
- `Mode` 0 = mist pool (rim, hairline, mist by Extra.y). Factor over figures and rings: 0.08.

### OpalCase: 6, order 8.4
Shape (`geometries.ts:123-132`): an open tube, radius 1, from y 0 to y 1, 41 column pairs at angle i/40 × 2π,
position (cos a, 0 or 1, sin a), UV.x = i/40 around, UV.y = 0 foot, 1 top.
Shader (`shaders.ts:162-180`), v = UV.y, charge = Extra.x: seam = 1 − ss(0, 0.035, |fract(8 UV.x) − 0.5|) (eight
vertical seams); climb = ss(charge + 0.05, charge − 0.25, v) (1 below the charge, 0 above); top rim = ss(0.97,
0.985, v); foot = ss(0.06, 0, v); veil = 0.10 × (1 − v)². Colour = mix(sheen(0.6 v + UV.x + 0.04 Time), Team,
0.25 + 0.4 foot), then mix(…, white, 0.5 × seam × climb). Alpha = veil + 0.4 seam × climb + 0.7 top rim × charge +
0.5 foot, × mix(0.1, 1, open_body); discard below 0.008. No fade over its life (it is held each frame). Factor over
bodies: 0.1.

### OpalMirror: 8, order 8.6
Shape (`geometries.ts:54-65`): a filled upright ellipse in the XY plane facing +Z, half-width 0.64, half-height 1,
fan of centre plus 49 rim points at i/48 × 2π, position (0.64 cos a, sin a, 0), UV (0.5 + 0.5 cos a, 0.5 + 0.5 sin a).
Shader (`shaders.ts:70-94`), p = UV × 2 − 1, r = |p|, discard r > 1: edge = ss(1.0, 0.86, r); sweep = mix(−1.5, 1.5,
ss(0, 0.7, t)) (one highlight crosses the glass in the first 70 % of the life); band = 1 − ss(0, 0.16, |0.7 p.x +
p.y − sweep|); second = 1 − ss(0, 0.05, |0.7 p.x + p.y − sweep + 0.3|). If Extra.y > 0.5 (death): cracks = (1 −
ss(0, 0.02, |fract(1.1 a + 0.35 r) − 0.5| × r)) × ss(0.1, 0.5, r) with a = atan2(p.y, p.x). Colour =
mix(sheen(0.35 p.y + 0.2 p.x + 0.05 Time), white, 0.7 band + 0.5 second). Alpha = edge × (Extra.x × (0.5 + 0.5 r²) +
0.42 band + 0.3 second + 0.55 cracks) × fadeOut(t, 0.6) × mix(0.12, 1, open_body); discard below 0.008.
Extra.x = tint strength of the glass. Factor over bodies: 0.12.

### OpalPlane: 8, order 8.7 and OpalBlade: 8, order 8.7
Shape (`geometries.ts:85-94`): a level sector about +Z, outer radius 1; rows at angle a = −half + i/segs × 2 half,
inner point (sin a × inner, 0, cos a × inner), outer point (sin a, 0, cos a); UV.x = i/segs (left edge 0, right edge
1), UV.y = 0 inner, 1 outer. Plane: half 1.15, inner 0.22, segs 40. Blade: half 0.16, inner 0.12, segs 12.
Shader (`shaders.ts:102-135`), u = UV.x, v = UV.y: rim = ss(1.0, 0.985, v) × ss(0.93, 0.965, v); inner = ss(0, 0.3,
v); pearl = sheen(0.8 u + 0.3 v + 0.06 Time).
- Extra.x > 0.5, the cut: lead = 1.7 t; behind = lead − u; edge = (1 − ss(0, 0.035, |behind|)) × step(u, 1);
  body = step(0, behind) × (1 − ss(0, 0.55, behind)) × 0.2; alpha = (0.95 edge + body + 0.8 rim × step(0, behind) ×
  (1 − ss(0.1, 0.8, behind))) × inner; bright = edge. The edge crosses the whole sector at constant speed in the
  first 1/1.7 = 58.8 % of the life.
- Otherwise, the mist blade: n = Noise(1.1 v − 0.05 Time, 0.6 u + 0.2).r; soft = 1 − 2|u − 0.5|; spine = 1 − ss(0,
  0.12, |u − 0.62|); alpha = (soft² × (0.16 + 0.3 n) + 0.55 spine + 0.6 rim × soft) × inner × sin(π × min(1, 1.1 t +
  0.05)); bright = spine.
- Colour = mix(pearl, Team, 0.7 × Extra.y × max(bright, rim)), then mix(…, white, 0.45 bright). Alpha ×
  fadeOut(t, 0.7) × mix(0.16, 1, open_body); discard below 0.008. Factor over bodies: 0.16.

### OpalRibbon: 16, order 8.8; OpalSeam: 14, order 8.85; OpalFrame: 22, order 8.9
Shapes, all strips of point pairs with UV.x along (i / (count − 1)) and UV.y 0 on the first row, 1 on the second:
- Ribbon (`geometries.ts:97-107`): level, along +Z, length 1, width 1, 33 pairs at t = i/32; centre line c(t) =
  sin(2π t) × t × (1 − t); left (c − 0.5, 0, t), right (c + 0.5, 0, t).
- Seam (`geometries.ts:110-120`): upright in the XY plane along +Y, length 1, 8 pairs at t = i/7 with kinks k =
  0, 0.9, −0.6, 0.7, −1.0, 0.4, −0.3, 0; left (2.5 k − 0.5, t, 0), right (2.5 k + 0.5, t, 0).
- Frame (`geometries.ts:39-51`): an upright elliptical band in the XY plane facing +Z, 2 high, 73 pairs at a = −π/2 +
  i/72 × 2π (the UV seam is at the bottom); inner (0.52 cos a, 0.88 sin a, 0), outer (0.64 cos a, sin a, 0). A scale s
  gives a half-height of s metres and a half-width of 0.64 s.
Shader (`shaders.ts:34-63`), u = UV.x, across = 2|UV.y − 0.5|:
- Presence by `P1`: 0 whole at once; 1 drawn out from its start: ss(0, 0.04, 1.04 × min(1, 3.2 t) − u) (complete at
  31 % of the life); 2 closing from both ends to the middle: ss(0, 0.05, 0.5 × (1 − ss(0.25, 0.95, t)) − |u − 0.5|).
- Taper = mix(1, max(sin(π u), 0)^0.55, Extra.y) (1 = both ends pointed).
- Core = 1 − ss(0.30, 0.55, across); sheath = (1 − ss(0.3, 1.0, across)) × mix(0.18, 0.5, Extra.z).
- Glint: none if `Mode` < 0; else at glintAt = Mode + 0.55 t along the line (it travels 55 % of the length over the
  life), d = |fract(u − glintAt + 0.5) − 0.5|, glint = (1 − ss(0, 0.07, d)) × fadeOut(t, 0.5).
- Colour = mix(sheen(1.4 u + 0.11 × world ground x + 0.07 Time), Team, Extra.x × (1 − 0.55 core)), then mix(…, white,
  0.5 core + 0.5 glint). Alpha = (0.92 core + sheath) × presence × taper × fadeOut(t, 0.55), then min(1, alpha +
  glint × core), × mix(0.3, 1, open_body); discard below 0.01. Output colour × I × (1 + 1.2 glint) × alpha.
- Extra.x = share of team colour, Extra.z = sheath width. Factor over bodies: 0.3.

### OpalSpear: 14, order 8.95
Shape (`geometries.ts:138-155`): a six-sided crystal along +Z from 0 to 1, widest (radius 0.5) at z 0.34, flat-shaded
(36 unshared vertices, face normals). For side i of 6 with a0 = i/6 × 2π, a1 = (i + 1)/6 × 2π, corners c0 = (0.5 cos
a0, 0.5 sin a0, 0.34), c1 likewise: tail triangle (0, 0, 0), c1, c0 with UV.x 0, 0.34, 0.34; tip triangle c0, c1,
(0, 0, 1) with UV.x 0.34, 0.34, 1; UV.y = i/6 on all six.
Shader (`shaders.ts:141-156`): lit = 0.55 + 0.45 × |dot(world normal, normalize(ground x 0.35, up 0.9, ground y
0.25))|; colour = sheen(0.9 UV.y + 0.25 UV.x + 0.1 Time) × lit, mix(…, Team, 0.55 × Extra.x); tip = ss(0.55, 1.0,
UV.x); mix(…, white, 0.6 tip + 0.35 × step(0.92, lit)). Alpha = (0.5 + 0.4 lit) × ss(0, 0.08, t + Mode) ×
fadeOut(t, 0.6) × mix(0.3, 1, open_body); discard below 0.01. `Mode` is a head start of the fade-in (1 = fully
present from the first frame). Factor over bodies: 0.3.

## Files
| File | Beats or functions | Reference |
|---|---|---|
| `OpalKit.cpp` | registers the kit; the mote interval of the Uplink | `opalKit.ts:1-84`, `cutInLook.ts:1-25`, `uplinkFx.ts:19-21` |
| `OpalPools.cpp` | `opal:ground`, `opal:case`, `opal:mirror`, `opal:plane`, `opal:blade`, `opal:ribbon`, `opal:seam`, `opal:frame`, `opal:spear` (written OpalGround, OpalCase, … in this sheet) and `Shaders/Opal/{Ground,Case,Mirror,Plane,Blade,Ribbon,Seam,Frame,Spear}.ush`; blade has the shader text of plane (`OPAL_SECTOR_FRAG`) and seam and frame that of ribbon (`OPAL_LINE_FRAG`, `pools.ts:46-50`), so the files of blade, seam and frame include the other pool's file and return its function (`Fx.md` 5.3) | `pools.ts:42-52`, `geometries.ts:1-155`, `shaders.ts:1-226` |
| `OpalParts.cpp` (+ `OpalParts.h`) | helpers `Mist`, `OvalFrame`, colours, `LEAN` | `pools.ts:10-34, 63-109` |
| `OpalBasicAttack.cpp` | `opal.basicPrep`, `opal.basicRangedRelease`, `opal.basicMeleeRelease`, `opal.basicHit` | `basicAttackFx.ts:1-152` |
| `OpalLine.cpp` | `opal.castLineAnticipation`, `opal.castLineRelease`, `opal.projectile` | `lineFx.ts:1-90`, `opalKit.ts:14-15, 53-63` |
| `OpalArea.cpp` | `opal.castConeAnticipation`, `opal.castConeRelease`, `opal.castCircleAnticipation`, `opal.castCircleRelease` | `areaFx.ts:1-129` |
| `OpalPresent.cpp` (+ `OpalPresent.h`) | `opal.castTargetAnticipation`, `opal.castTargetRelease`, `opal.castMoveAnticipation`, `opal.castMoveRelease`, `opal.dash`, `opal.castSelfAnticipation`, `opal.castSelfRelease`; the header declares the two self recipes `CyberlaneOpalSelfAnticipation`, `CyberlaneOpalSelfRelease` | `presentFx.ts:1-116`, `opalKit.ts:16, 64-68` |
| `OpalReactions.cpp` | `opal.programHit`, `opal.takeHit`, `opal.kill`, `opal.death` | `reactionFx.ts:1-76` |
| `OpalUplink.cpp` | `opal.uplinkChannel`, `opal.uplinkStart`, `opal.uplinkBreak`, `opal.uplinkDepart`, `opal.uplinkArrive`, `opal.respawn` | `uplinkFx.ts:1-116`, `opalKit.ts:71-83` |

Not answered: `basicWindup` (nothing is drawn and nothing moves in her wind-up, `opalKit.ts:27-28`), `basicShot`,
`figure`.
**Ultimate** (`opalKit.ts:35-52`): a cast with `bUltimate`, whatever its shape, plays the self cast's recipe with
ultimate = true and nothing of its shape. `OpalPresent.h` declares the two self functions; every other cast beat of
the kit starts with `if (Beat.bUltimate) { play the self recipe; return; }`.

## OpalKit.cpp
Registers accent `#dccdff`, prep socket `socket_hand_r`, an empty `Replaces`, the cut-in of the first paragraph.
Uplink mote interval (`uplinkFx.ts:19-21`): anticipation > 0 → 0.03 s; else progress < 0.5 → 0.12 s; else 0.07 s.

## OpalParts.cpp
### Mist(at, h, velocity (vx, vy on the ground), count, spread, life = 0.7): `pools.ts:71-90`
For i in 0 … ScaledCount(count) − 1: Spark(Ember, at + ((rand − 0.5) × spread, (rand − 0.5) × 0.6 spread up,
(rand − 0.5) × spread), velocity (vx × (0.5 + 0.7 rand) + (rand − 0.5) × 0.5, 0.1 + 0.35 rand, vy × (0.5 + 0.7 rand) +
(rand − 0.5) × 0.5), colour ICE if i mod 3 = 0, BLUSH if 1, PEARL if 2, size 0.08 + 0.06 rand, life × (0.7 + 0.6 rand),
hdr 1.5; gravity −0.25, drag 2.6).
### OvalFrame(life, at, h, yaw, from, to, overrides): `pools.ts:96-109`
OpalFrame at the point: scale (from, from, from) → (to, from, from), yaw as given, `Mode` 0.3, I 1.6, `P1` 0,
Extra (0.3, 0, 0.8, 0), ease 3.2. Overrides replace single values. Only the width changes: the half-height stays
`from` metres for the whole life and the half-width goes from 0.64 from to 0.64 to (see Unsettled).

## OpalBasicAttack.cpp
Helpers of `OpalParts.h` in this section's recipes (written there by name, the arguments after it): `Mist(…)`, `OvalFrame(…)`.
### basicPrep: `basicAttackFx.ts:30-42`
p = clamp(Progress, 0, 1).
- OpalFrame at M, life 0.09, tag 1000 + unit (held each frame): scale 0.26 − 0.1 p on all axes, no rotation,
  `Mode` −1, I 0.9 + 0.4 p, `P1` 0, Extra (0.2, 0, 0.4, 0).
- HL(PEARL, 1.6, 0.5 p, 0.08) at M, tag 1000 + unit, priority 1.

### basicRangedRelease: `basicAttackFx.ts:11-27, 48-86`
step = Combo mod 3; side = −1 for step 1, else +1; finisher = step 2. No body push, no kick.
- Ribbon: OpalRibbon at M, h + 0.02, life 0.52 (finisher 0.62): scale (0.13 side, 1, 0.9) → (0.2 side, 1, 1.4;
  finisher 1.8), yaw = yaw(u) + (π/2 + 0.5) × side, yaw spin 1.1 × side, roll 0.22 × side, `Mode` −1, I 1.1, `P1` 1,
  Extra (0.2, 1, 1, 0), ease 2.4.
- Muzzle spear (length L, girth g, life l): OpalSpear at M − 0.1u, muzzle height: scale (g, g, 0.35 L) →
  (0.7 g, 0.7 g, L), velocity 2.2 u, yaw(u), `Mode` 0.06, I 1.25, Extra.x 0.3, ease 3. Steps 0 and 1: L 1.3, g 0.24,
  l 0.24. Finisher: L 1.7, g 0.3, l 0.3.
- Finisher only: two flank spears, delay 0.03, for s = −1 and +1: the same spear from M + 0.22 s × n (then − 0.1u),
  yaw(u) + 0.1 s, L 1.1, g 0.12, l 0.26.
- OvalFrame life 0.3 at M + 0.15u, muzzle height, yaw(u), 0.14 → 0.36 (finisher 0.5).
- Steps 1 and 2: OvalFrame delay 0.04, life 0.3 at M + 0.4u, yaw(u), 0.1 → 0.24 (finisher 0.34), `Mode` 0.8.
- Mist at M + 0.3u, muzzle height, velocity 2.6 u, count 5 (finisher 7), spread 0.16, life 0.6.
- StarFlare at M, WHITE, size 0.26 (finisher 0.36), life 0.1, hdr 1.6.
- L(PEARL, 2.0, 1.0 (finisher 1.3), 0.3, 0.02, 2) at M.

### basicMeleeRelease: `basicAttackFx.ts:92-121`
second = Combo mod 2 = 1; side = −1 if second, else +1; h = 1.2 (second 0.98); reach = 2.35 (second 2.5). No push.
- OpalPlane at O, h, life 0.34: scale (reach × side, 1, reach) constant, yaw(u), I 1.6, Extra (1, 0.5, 0, 0). The
  negative width mirrors the wipe: the second cut crosses back.
- OpalRibbon delay 0.14, life 0.3 at O + 0.86 reach × u, h: scale (0.05, 1, 1.5), yaw(u) + π/2 × side, `Mode` 0.1,
  I 1.2, `P1` 1, Extra (0, 1, 0, 0).
- Mist delay 0.08 at O + 1.5u, h, velocity 1.2 u, count 4, spread 0.9, life 0.5.
- L(PEARL, 2.4, 1.2, 0.34, 0.02, 3) at O + 1.2u, h.

### basicHit: `basicAttackFx.ts:127-152`
heavy = bMelee or Combo mod 3 = 2 (computed here); size = 1.0 (heavy 1.25); side = −1 if u.x ≥ 0, else +1;
P = T − 0.3u.
- OvalFrame life 0.34 (heavy 0.4) at T, th, yaw 0, 0.4 size → size, pitch LEAN.
- OpalMirror life 0.22 at T, th: scale 0.45 size on all axes → (0.9 size, 0.45 size, 0.45 size), pitch LEAN, I 1.3,
  Extra.x 0.3, ease 3.2.
- Heavy: OvalFrame delay 0.05, life 0.36 at T, yaw 0, 0.7 size → 1.35 size, pitch LEAN, `Mode` 0.75, I 1.1,
  Extra.x 0.6.
- Melee: OpalRibbon life 0.22 at T − 0.9n, th: scale (0.06, 1, 1.8), yaw(u) + π/2 (it runs along n through the
  target), `Mode` 0.2, I 1.3, `P1` 1, Extra (0, 1, 0, 0).
- StarFlare at (T.x + 0.3 size × side, th + 0.5 size, T.y), WHITE, size 0.3 (heavy 0.42), life 0.1, hdr 1.8.
- Mist at T, th, velocity 1.6 u, count 4 (heavy 7), spread 0.4, life 0.65.
- Heavy: SparkBurst at T, th with PEARL as its team colour and ICE as its accent, ScaledCount(6), speed 6.5,
  direction (u.x, 0.3 up, u.y), cone 0.7, size scale 0.8, hdr 1.5.
- L(PEARL, 2.4 (heavy 2.8), 1.3 (heavy 1.6), 0.34, 0.015, 4) at P, th. L(Team, 1.7, 0.8, 0.26, 0.015, 3) at
  T + 0.5u, h 0.4.
- Push the target: direction u, slide 0.1 (heavy 0.2), tilt 0.08 (heavy 0.16), life 0.22 (heavy 0.3), attack 0.2.
- Hit-stop on the target: 28 ms (heavy 50 ms).

## OpalLine.cpp
Helpers of `OpalParts.h` in this section's recipes (written there by name, the arguments after it): `Mist(…)`, `OvalFrame(…)`.
**Ultimate first** (`OpalPresent.h`). Each anticipation handler of this file starts with
`if (Beat.bUltimate) { CyberlaneOpalSelfAnticipation(Fx, Beat); return; }` and each release handler with
`if (Beat.bUltimate) { CyberlaneOpalSelfRelease(Fx, Beat); return; }`; `opal.projectile` has no such branch.

Chest height 1.3.
### castLineAnticipation: `lineFx.ts:11-31`
- Two hairlines, life W + 0.2, for sign +1 (I 1.1) and −1 (I 0.8): OpalRibbon at O + 0.35 sign × u, h 1.3: scale
  (0.08, 1, 2.6), yaw(u) (+ π for sign −1), `Mode` −1, `P1` 1, Extra (0.3, 1, 0, 0).
- OvalFrame life W + 0.06 at M, yaw(u), 0.5 → 0.2, `Mode` −1, ease 1.4.
- L(PEARL, 2.0, 0.9, W + 0.1, 0.8 W, 2) at M.

### castLineRelease: `lineFx.ts:33-58`
- StarFlare at M, WHITE, size 0.8, life 0.12, hdr 2.0. Kick (−u, 4 px, 100 ms).
- The twin behind her: OpalSpear life 0.3 at O − 0.5u, h 1.3: scale (0.26, 0.26, 0.8) → (0.16, 0.16, 2.4),
  yaw(u) + π, `Mode` 0.1, I 0.75, Extra.x 0.2, ease 3.
- Two OvalFrames, life 0.36, h 1.3, yaw(u): at O + 0.8u, 0.31 → 0.62, no delay; at O + 1.7u, 0.22 → 0.44, delay 0.04.
- Mist at M + 0.4u, muzzle height, velocity 3 u, count 6, spread 0.2, life 0.7.
- L(PEARL, 2.6, 1.5, 0.3, 0.015, 3) at O + 1.2u, h 1.1.
The lance that leaves along the aim is the projectile beat.

### projectile: `lineFx.ts:61-90`, `opalKit.ts:53-63`
Kit state per projectile id: where it was first seen, when last seen, when it last shed. A projectile that is new
or was not seen for more than 0.3 s gets a new first-seen point (its present head) and a shed time of 0. Shedding
is paced by the kit: every 0.05 s (not the beat's `bShed`); the first frame sheds. Head = `At`, h its height.
- OpalSpear tag 2000 + id, life 0.1 at head − 1.45u, h: scale (0.34, 0.34, 1.9), yaw(u), roll = 2.2 × Now (set
  each frame), `Mode` 1, I 1.3, Extra.x 0.3.
- trail = clamp(distance(head, first seen) − 1.14, 0.3, 7). OpalRibbon tag 2200 + id, life 0.1 at head −
  (trail + 1.14)u, h: scale (0.07, 1, trail), yaw(u), `Mode` −1, I 0.9, `P1` 0, Extra (0.3, 1, 0, 0).
- HL(PEARL, 2.2, 1.2, 0.09) at head, tag 2000 + id, priority 2.
- On a shed: Mist at head − 0.8u, h, velocity −0.6 u, count 1, spread 0.25, life 0.6.

## OpalArea.cpp
Helpers of `OpalParts.h` in this section's recipes (written there by name, the arguments after it): `Mist(…)`.
**Ultimate first** (`OpalPresent.h`). Each anticipation handler of this file starts with
`if (Beat.bUltimate) { CyberlaneOpalSelfAnticipation(Fx, Beat); return; }` and each release handler with
`if (Beat.bUltimate) { CyberlaneOpalSelfRelease(Fx, Beat); return; }`; `opal.projectile` has no such branch.

half = max(0.2, AngleDegrees × π / 360); R = `Radius`; blade half-angle 0.16; cone height 1.05; sweep 0.36 s.
### castConeAnticipation: `areaFx.ts:17-31`
- OpalBlade life W + 0.05 at O, h 1.05: scale (0.6 R, 1, 0.6 R) → (R, 1, R), yaw = yaw(u) − half + 0.16 (the cone's
  left edge), I 0.7, Extra (0, 0.6, 0, 0), ease 2.
- L(PEARL, 2.0, 0.8, W + 0.1, 0.8 W, 2) at M.

### castConeRelease: `areaFx.ts:33-67`
span = max(0.1, 2 half − 0.32).
- OpalBlade life 0.36 at O, h 1.05: scale (R, 1, R), yaw from yaw(u) − half + 0.16 with yaw spin span / 0.36
  (linear in time, no ease: it reaches the right edge at the end), I 1.9, Extra (0, 0.6, 0, 0).
- OpalBlade delay 0.05, life 0.36 at O, h 0.8: scale (0.92 R, 1, 0.92 R), same yaw and spin, I 1.0,
  Extra (0, 0.3, 0, 0).
- Four scheduled steps, i = 0 … 3, k = (i + 0.5)/4, at +0.36 k (0.045, 0.135, 0.225, 0.315 s): a = yaw(u) − half +
  0.16 + span × k, Q = O + 0.7 R × (sin a, cos a): Mist at Q, h 1.05, velocity 1.5 × (sin a, cos a), count 7, spread
  0.5 R, life 0.9; L(PEARL, 2.2, 0.9, 0.25, 0.02, 2) at Q, h 0.8.
- Kick (u, 3 px, 110 ms).

### castCircleAnticipation: `areaFx.ts:69-95`
from = max(2.2, muzzle height + 0.9).
- The plumb line: OpalRibbon life W + 0.1 at A, h from: scale (0.035, 1, from), pitch π/2 (its length points
  down; it is drawn from the top), `Mode` −1, I 1.0, `P1` 1, Extra (0.3, 1, 0, 0).
- One drop: w = max(0.05, W); Spark(Diamond, A at h from, velocity 0, PEARL, size 0.16, life w, hdr 2.0; gravity
  2 from / w², drag 0, spin 3 rad/s). It reaches the road when the wind-up ends.
- OpalGround life W + 0.12 at A, h 0.09: scale (R, 1, R), `Mode` 0, I 0.7, Extra.y 0.
- L(PEARL, 2.2, 0.8, W, 0.9 W, 2) at A, h 1.6.

### castCircleRelease: `areaFx.ts:97-129`
- OpalGround life 1.0 at A, h 0.092: scale (0.5 R, 1, 0.5 R) → (R, 1, R), `Mode` 0, I 1.25, Extra.y 1, ease 4.
- Five seams, i = 0 … 4, a = i/5 × 2π + 0.3: OpalSeam life 0.4 at A + 0.35 × (sin a, cos a), h 0.06: scale
  (0.03, 0.5, 1) → (0.03, 1.1, 1), yaw a, pitch 0.5, `Mode` −1, I 1.2, `P1` 2, Extra (0, 1, 0, 0).
- StarFlare at A, h 0.3, WHITE, size 0.8, life 0.12, hdr 2.0.
- Mist at A, h 0.5, velocity 0, count 12, spread 1.4 R, life 1.1.
- L(PEARL, max(2.6, 1.2 R), 1.8, 0.5, 0.015, 4) at A, h 0.6. Kick ((0, 1), 3.5 px, 110 ms).

## OpalPresent.cpp
Helpers of `OpalParts.h` in this section's recipes (written there by name, the arguments after it): `Mist(…)`, `OvalFrame(…)`.
Body height 1.15; glide hold 0.5; mirror centre 1.3.

**Declarations (`OpalPresent.h`).** The two self recipes of this section as functions, for `OpalLine.cpp`,
`OpalArea.cpp` and this file's own handlers; "ultimate" in a recipe is `Beat.bUltimate` (`opalKit.ts:37, 46` pass
the cast's flag). They read `Origin` (O), `Windup` (W), `Radius`, `Team` and `Source` of the beat.
```cpp
#pragma once
#include "CyberlaneFxRuntime.h"

/** The recipe "castSelfAnticipation" of fx/opal.md for this cast: the self values, or the ultimate's if Beat.bUltimate. */
void CyberlaneOpalSelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
/** The recipe "castSelfRelease" of fx/opal.md for this cast, likewise. */
void CyberlaneOpalSelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
```
`opal.castSelfAnticipation` and `opal.castSelfRelease` are these two functions, registered as they are. The
Target and Move handlers of this file start with the same ultimate branch as the handlers of `OpalLine.cpp` and
then play their own recipes below; `opal.dash` has no such branch.

### castTargetAnticipation: `presentFx.ts:19-34`
dist = ground distance from M to A.
- OpalRibbon life W + 0.12 at M, muzzle height: scale (0.07, 1, max(0.5, dist − 0.4)), yaw = atan2(A.x − M.x,
  A.y − M.y), `Mode` 0, I 1.3, `P1` 1, Extra (0.4, 1, 0, 0).
- OvalFrame life W + 0.04 at A, h 1.05, yaw 0, 1.6 → 0.98, pitch LEAN, `Mode` 0.1, ease 1.2, Extra.x 0.55.
- L(PEARL, 2.2, 0.8, W + 0.1, 0.8 W, 2) at A, h 1.15.

### castTargetRelease: `presentFx.ts:36-43`
- OvalFrame life 0.34 at A, h 1.05, yaw 0, 0.98 → 0.88, pitch LEAN, I 1.9, Extra.x 0.6.
- OpalMirror life 0.3 at A, h 1.15: scale 1.04 on all axes → (0.9, 1.04, 1.04), pitch LEAN, I 1.3, Extra.x 0.34.
- StarFlare at A, h 1.65, WHITE, size 0.5, life 0.12, hdr 1.8.
- Mist at A, h 1.15, velocity 0, count 6, spread 0.9, life 0.7.
- L(PEARL, 2.8, 1.6, 0.34, 0.015, 4) at A, h 1.15. Kick (u, 3 px, 100 ms).

### castMoveAnticipation: `presentFx.ts:45-54`
life = W + 0.5; D = `DashLength`.
- Push the caster: direction u, lift 0.14, no slide, no tilt, life W + 0.4, attack 0.3. Kick (u, 2.5 px, 100 ms).
- Ghost of the caster, colours PEARL and LILAC, life W + 0.5, hdr 1.2.
- OvalFrame life W + 0.5 at (O.x, O.y − 0.3), h 1.2, yaw 0, 0.9 → 1.3, pitch LEAN, `Mode` 0.2, I 1.3.
- OpalGround life W + 0.5 at O + D × u, h 0.09: scale (0.5, 1, 0.5) → (0.75, 1, 0.75), `Mode` 0, I 1.0, Extra.y 0.4.
- L(PEARL, 2.2, 1.2, W + 0.5, 0.02, 3) at O, h 1.15.

### castMoveRelease: `presentFx.ts:56-77`
- Ghost of the caster, colours PEARL and ICE, life 0.4, hdr 1.0.
- Two OpalRibbons, life 0.5, at O, yaw(u), `Mode` 0, I 1.1, `P1` 1, Extra (0.25, 1, 1, 0): h 1.2, scale
  (0.16, 1, 0.95 D), no delay; h 0.9, scale (−0.1, 1, 0.95 D), delay 0.03.
- L(PEARL, 2.2, 1.1, 0.5, 0.03, 3) at O + 0.6 D × u, h 0.9.

### dash: `presentFx.ts:80-83`, `opalKit.ts:64-68`
- HL(PEARL, 2.2, 1.0, 0.1) at `At`, h 1.15, tag 3000 + unit, priority 2, every frame.
- Paced by the kit every 0.04 s per unit (not the beat's `bEmit`): Mist at At − 0.4u, h 0.9, velocity −0.8 u,
  count 2, spread 0.5, life 0.6.

### castSelfAnticipation (self cast, and every ultimate): `presentFx.ts:86-97`
size = 1.5 (ultimate 1.9); glass = 0.36 (ultimate 0.6).
- Tall mirror, life W + 0.55: OvalFrame at (O.x, O.y − 0.55), h 1.3, yaw 0, 0.6 size → size, pitch LEAN, `Mode`
  0.05, I 1.9, Extra (0.3, 0, 1, 0), ease 2.6; OpalMirror at (O.x, O.y − 0.56), h 1.3: scale 0.564 size on all axes →
  (0.94 size, 0.564 size, 0.564 size), pitch LEAN, I 1.6, Extra.x glass, ease 2.6.
- Push the caster: direction (0, 1), lift 0.08 (ultimate 0.16), life W + 0.45, attack 0.5.
- OpalGround life W + 0.4 at O, h 0.09: scale (0.6, 1, 0.6) → (1.5, 1, 1.5), `Mode` 1, I 1.0, ease 2.
- L(PEARL, 2.8, 1.1 (ultimate 1.6), W + 0.3, W, 3) at O, h 1.6.

### castSelfRelease (self cast, and every ultimate): `presentFx.ts:99-116`
- StarFlare at O, h 2.05, WHITE, size 0.9 (ultimate 1.6), life 0.16, hdr 2.2.
- OvalFrame life 0.5 at (O.x, O.y − 0.5), h 1.3, yaw 0, 1.5 → 1.9 (ultimate 2.5), pitch LEAN, `Mode` 0.6, I 1.1,
  Extra.x 0.6.
- Mist at O, h 1.6, velocity 0, count 7 (ultimate 14), spread 1.6, life 1.0.
- Ultimate only, with radius = max(3, `Radius`):
  - OpalGround life 1.3 at O, h 0.092: scale (radius, 1, radius), `Mode` 1, I 1.3, Extra.y 0.6.
  - OpalGround life 0.6 at O, h 0.094: scale (1.2, 1, 1.2) → (radius, 1, radius), `Mode` 0, I 1.2, ease 2.4.
  - Six facets, i = 0 … 5, a = i/6 × 2π + π/6: Spark(Diamond, O + 0.7 radius × (sin a, cos a) at h 0.4, velocity
    (0, 2.6, 0), PEARL for even i and ICE for odd, size 0.3, life 0.9, hdr 1.8; gravity 1.5, drag 0.8, spin 1.2).
  - L(PEARL, max(4, radius), 2.4, 0.7, 0.02, 5) at O, h 1.4. Kick ((0, 1), 5 px, 150 ms). Hit-stop on the caster
    50 ms.

## OpalReactions.cpp
Helpers of `OpalParts.h` in this section's recipes (written there by name, the arguments after it): `Mist(…)`, `OvalFrame(…)`.
### programHit: `reactionFx.ts:12-26`
size = 0.95 for an ultimate; else by `Shape`: line 1.3, cone 1.05, circle 1.05, target 1.2, any other 0.85.
- OvalFrame life 0.38 at T, th, yaw 0, 0.4 size → size, pitch LEAN.
- OvalFrame delay 0.05, life 0.34 at T, yaw 0, 0.7 size → 1.4 size, pitch LEAN, `Mode` 0.7, I 1.1, Extra.x 0.6.
- OpalMirror life 0.24 at T, th: scale 0.45 size on all axes → (0.92 size, 0.45 size, 0.45 size), pitch LEAN,
  I 1.3, Extra.x 0.32, ease 3.2.
- StarFlare at (T.x + 0.3 size × (−1 if u.x ≥ 0, else +1), th + 0.5 size, T.y), WHITE, size 0.45 (ultimate 0.32),
  life 0.11, hdr 1.8.
- Mist at T, th, velocity 1.8 u, count 7 (ultimate 4), spread 0.5, life 0.7.
- Shape line (also when ultimate): SparkBurst at T with PEARL and ICE, ScaledCount(8), speed 8, direction
  (u.x, 0.25 up, u.y), cone 0.6, size scale 0.9, hdr 1.5.
- L(PEARL, 2.8, 1.6 (ultimate 1.1), 0.34, 0.015, 4) at T − 0.3u, th.
- Push the target: direction u, slide 0.22 (ultimate 0.12), tilt 0.16 (ultimate 0.08), life 0.3, attack 0.2.
  Hit-stop 45 ms (ultimate 30 ms).

### takeHit: `reactionFx.ts:28-53`
u = the hit's direction; B = At − 0.42u; sh = the contact height; count = 2 (heavy 3). The mesh team colour is the
attacker's (`Team`).
- Seams, i = 0 … count − 1, off = (i − (count − 1)/2) × 0.34: OpalSeam delay 0.02 i, life 0.34 (heavy 0.42) at
  (B.x + off, B.y + 0.1), h sh − 0.45 + 0.12 i: scale (0.06, 0.9 (heavy 1.15), 1), pitch LEAN, roll 0.9 off,
  `Mode` −1, I 1.7, `P1` 2, Extra (0.25, 1, 0, 0).
- Push her: direction u, slide 0.05 (heavy 0.1), tilt 0.03 (heavy 0.07), life 0.26, attack 0.2.
- L(PEARL, 1.8, 0.6 (heavy 1.0), 0.24, 0.015, 2) at B, sh.
- Heavy: Mist at B, sh, velocity −u, count 3, spread 0.3, life 0.5.

### kill: `reactionFx.ts:55-62`
V = `At`.
- OpalGround life 1.5 at V, h 0.092: scale (0.7, 1, 0.7) → (1.35, 1, 1.35), `Mode` 1, I 1.8, Extra.y 0.3, ease 3.4.
- OvalFrame delay 0.05, life 0.7 at V, h 3.0, yaw 0, 0.3 → 0.5, pitch LEAN, `Mode` 0.1, I 1.6.
- StarFlare delay 0.05 at (V.x − 0.1, V.y), h 3.2, WHITE, size 0.6, life 0.16, hdr 2.0.
- Mist at V, h 0.5, velocity 0, count 8, spread 1.6, life 1.1. L(PEARL, 2.8, 1.4, 0.6, 0.02, 3) at V, h 0.8.

### death: `reactionFx.ts:64-76`
S = `At`.
- OpalMirror life 1.7 at (S.x, S.y − 0.6), h 1.25: scale 1.2 on all axes → (1.15, 1.2, 1.2), pitch LEAN, I 0.8,
  Extra (0.06, 1, 0, 0) (dim, cracked).
- OvalFrame life 1.7 at the same point, yaw 0, 1.25 → 1.2, pitch LEAN, `Mode` −1, I 0.7, Extra (0.2, 0, 0.2, 0).
- Seven shards, i = 0 … 6, a = i/7 × 2π + 0.4, speed = 2.2 + 0.9 × (i mod 3): Spark(Diamond, (S.x + 0.3 cos a,
  S.y − 0.55) at h 1.25 + 0.5 sin a, velocity (speed × cos a, 1.5 + 1.5 sin a, 0.8 + 0.8 × (i mod 2)), PEARL for even
  i and ICE for odd, size 0.2 + 0.05 × (i mod 3), life 0.8, hdr 1.6; gravity 6, drag 1.2).
- OpalGround life 2.0 at S, h 0.09: scale (1.3, 1, 1.3), `Mode` 0, I 0.6, Extra.y 0.5.
- StarFlare at (S.x, S.y − 0.5), h 1.4, WHITE, size 1.0, life 0.14, hdr 2.0. L(PEARL, 3.0, 1.5, 0.5, 0.015, 4) at S,
  h 1.2.

## OpalUplink.cpp
Helpers of `OpalParts.h` in this section's recipes (written there by name, the arguments after it): `Mist(…)`, `OvalFrame(…)`.
Case radius 1.05; rim radius 1.7; hold 0.1. X = `At`.
### uplinkChannel: `uplinkFx.ts:24-67`
p = `Progress`, ant = `Anticipation`, e = 1 for an enemy's channel, else 0. Every piece is held each frame (its
age stays near 0, so the frame's glint sits at `Mode` and moves with the progress).
- OpalGround tag 4000 + unit, life 0.1 at X, h 0.092: scale (1.7, 1, 1.7), `Mode` 2, I 0.95 + 0.3 ant,
  Extra (p, 0.25 + 0.4 p, e, 0).
- OpalCase tag 4100 + unit, life 0.1 at X, h 0.05: scale (1.05 − 0.2 ant, 2.2, 1.05 − 0.2 ant), I 0.7 + 0.4 p +
  0.5 ant, Extra (max(p, ant), e, 0, 0).
- OpalFrame tag 4200 + unit, life 0.1 at X, h 1.32: scale (1.5 × (1 − 0.35 ant), 1.5, 1.5), yaw = start + 0.9 ×
  (Now − start) + 5 ant² (start = the time the channel began: a turn of 0.9 rad/s that races at the end), `Mode`
  0.15 + p, I 0.9 + 0.3 p + 0.5 ant, `P1` 0, Extra (0.3, 0, 0.5 + 0.5 ant, 0).
- HL(PEARL, 2.6, 0.5 + 0.6 p + 0.8 ant, 0.1) at X, h 1.3, tag 4000 + unit, priority 2.
- On `bMote`: a = 2π rand; Spark(Ember, X + 0.945 × (cos a, sin a) at h 0.15, velocity (0, 1.1 + 1.4 ant, 0), PEARL
  or ICE with equal chance, size 0.06, life 1.1, hdr 1.5; gravity −0.5, drag 0.6).

### Vertical lance (helper of this file): `uplinkFx.ts:70-85`
OpalSpear life 0.34 at X: scale (0.5, 0.5, 2.2) → (0.2, 0.2, 6.4), `Mode` 0.1, I 1.4, Extra.x 0.3, ease 3. Upward:
from h 0.6, vertical velocity +9, pitch −π/2 (its length points up). Downward: from h 7, vertical velocity −4,
pitch +π/2.

### uplinkDepart: `uplinkFx.ts:87-95`
- OpalFrame life 0.26 at X, h 1.32: scale (1.0, 1.5, 1.5) → (0.03, 1.9, 1.5), yaw 0, pitch LEAN, `Mode` 0.3, I 1.8,
  Extra (0.3, 0, 0.8, 0), ease 2 (the oval shuts to a hairline and grows taller).
- Vertical lance upward, delay 0.05. StarFlare at X, h 1.3, WHITE, size 1.3, life 0.14, hdr 2.2.
- OpalGround life 1.1 at X, h 0.092: scale (1.7, 1, 1.7), `Mode` 1, I 1.0, Extra.y 0.5.
- Mist at X, h 1.0, velocity 0, count 10, spread 1.4, life 1.2. L(PEARL, 3.4, 2.2, 0.4, 0.015, 4) at X, h 1.4.

### uplinkArrive and respawn (the same recipe): `uplinkFx.ts:97-106`, `opalKit.ts:82-83`
- Vertical lance downward, no delay.
- All with delay 0.1: OpalFrame life 0.5 at X, h 1.32: scale (0.03, 1.9, 1.5) → (1.5, 1.5, 1.5), yaw 0, pitch LEAN,
  `Mode` 0.3, I 1.8, Extra (0.3, 0, 0.8, 0), ease 3. OpalMirror life 0.5 at (X.x, X.y − 0.02), h 1.32: scale
  (0.2, 1.4, 1) → (1.4, 1.4, 1), pitch LEAN, I 1.3, Extra.x 0.3, ease 3. OpalGround life 1.0 at X, h 0.092: scale
  (0.6, 1, 0.6) → (1.7, 1, 1.7), `Mode` 1, I 1.2, Extra.y 0.6, ease 3. StarFlare at X, h 1.3, WHITE, size 1.1, life
  0.14, hdr 2.2. Mist at X, h 0.8, velocity 0, count 10, spread 1.6, life 1.1.
- L(PEARL, 3.4, 2.0, 0.5, 0.02, 4) at X, h 1.2, delay 0.08.

### uplinkBreak and uplinkStart (the same recipe, see Unsettled): `uplinkFx.ts:109-116`, `opalKit.ts:74-78`
- OvalFrame life 0.4 at X, h 1.32, yaw 0, 1.5 → 1.7, upright (no lean), mesh team colour BREAK_RED, `Mode` −1,
  I 1.1, Extra.x 0.8.
- Three seams, i = 0, 1, 2: OpalSeam delay 0.03 i, life 0.4 at (X.x + 0.5 × (i − 1), X.y), h 0.5 + 0.25 i: scale
  (0.045, 1.3, 1), roll 0.5 × (i − 1), `Mode` −1, I 1.3, `P1` 2, Extra (0, 1, 0, 0), team colour of the channel.
- SparkBurst at X, h 1.3 with PEARL and BREAK_RED, ScaledCount(10), speed 6, all round (no direction), size scale
  0.9, hdr 1.6. L(BREAK_RED, 2.6, 1.3, 0.3, 0.015, 3) at X, h 1.2.

## Fixed and free
- `OpalPools.cpp`: the nine shapes, counts and orders, every band position and width, wipe timing and fade of the
  shaders, and the factors over figures must match. Free: how glass and pearl are shaded (refraction, soft depth
  fade against the road, real light in place of the painted highlight), as long as lines stay hairlines and
  surfaces stay sheer.
- `OpalParts.cpp`: mist colours in turn (ICE, BLUSH, PEARL), sizes, lives, drift and the oval's numbers must match.
  Free: more mist dots at high quality, their flutter.
- `OpalBasicAttack.cpp`: combo variants, the plane's height, reach and constant speed, oval sizes, hit-stop and
  push, and that she herself does not move must match. Free: glow of the spear, secondary sparks on a heavy hit.
- `OpalLine.cpp`: both hairlines at once, the twin behind her, lance length 1.9 and girth 0.34, trail limits, shed
  pace 0.05 s must match. Free: the lance's inner light, the ribbon's softness.
- `OpalArea.cpp`: the blade waits on the left edge and crosses at one speed in 0.36 s, the four mist steps, the
  drop that lands at the wind-up's end, the rim on the area's radius must match. Free: the mist's volume and light.
- `OpalPresent.cpp`: mirror places and sizes, lift without lean, two ghosts, ribbon heights, the ultimate's two
  rims, six facets, kick and hit-stop must match. Free: the glass, the ghosts' material.
- `OpalReactions.cpp`: sizes by shape, seam counts and places beside the body, the seal and the high oval of the
  kill, seven shards and the dim cracked mirror must match. Free: the crack pattern's shading, the shards' glint.
- `OpalUplink.cpp`: rim fill by progress, eight seams climbing with the charge, the turn of 0.9 rad/s, lance speeds,
  the four states told apart (ramp-up, peak, warp, aftermath) must match. Free: the case's light, mote density.

## Unsettled
- **Ovals and mirrors only widen**: `ovalFrame` passes `sx0` and `sx1` only
  (`pools.ts:97-99`), and the mesh engine fills a missing `sy1` from `sy0` (`sudoFx/meshEngine.ts:194-195`). Its
  comment says the oval is "`half` metres half as tall at the end of its life". The code keeps the half-height at
  `from` and changes the half-width from 0.64 from to 0.64 to; a frame of 0.4 → 1.0 ends 0.64 wide and 0.4 high,
  wider than tall. The same holds for every mirror given two widths only. The target cast's oval (1.6 → 0.98) is
  3.2 m tall for its whole life at a centre of 1.05 m. Uplink depart and arrive pass all three axes and do change
  the height. The code holds.
- **A channel's start draws the break.** `opalKit.ts:74-78` sends every transition that is neither depart nor
  arrive to `uplinkBreak`, and the manager also passes the kind "start" (`uplinkState.ts:68, 239`). The red cracked
  oval therefore plays when a channel begins. No comment claims it. The code holds.
- **Enemy tint is passed and not drawn.** The comments of the case and ground shaders name `uExtra.y` and `uExtra.z`
  as "1 = enemy" (`shaders.ts:160, 186`); neither shader reads them. An enemy's channel looks like an own one apart
  from the team colour.
- **Pieces born in the future are already visible in the browser**: the mesh engine draws an instance from the
  moment it is emitted and holds it at age 0 until its birth time (`meshEngine.ts:243-250`). Every "delay" above
  behaves that way (a delayed oval stands still at its start size for 0.03 to 0.1 s). Whether `Delay` hides it until
  then is the runtime's choice.
- **Light tags** 1000 + unit (prep), 2000 + id (shot), 3000 + unit (dash), 4000 + unit (Uplink) share one space
  with other kits (SUDO 1000 + unit, MAGPIE 2000 + unit, 3000 + id, 4000 + unit).
- `Mist` with a count of 1 emits 2 dots (the floor of `ScaledCount`).
- **What the beats of Fx.md section 4 do not list and this kit reads**: for `uplinkChannel` the time the channel
  began (the oval's turn; without it, a turn of 0.9 × Now + 5 ant² differs only by a constant angle per channel) and
  whether the channel is an enemy's (passed to two shaders that do not read it); for `projectile` and `dash` the
  kit keeps its own pacing (0.05 s and 0.04 s) instead of `bShed` and `bEmit`, and its own first-seen point.
- Limits of the browser kit: effects use the build's muzzle and fixed heights, nothing
  reads clip markers (the crest glint sits at a fixed 2.05 m, `socket_head_top` is unused); the build's layers
  still draw under hers (hand trails, the oval bolt, the respawn burst under her arrival, the white halo ring of
  the self-cast trail, the white flash on a struck body); the ultimate's mirror is modest during the wind-up; the
  hit taken is small; the target oval crosses the target's name plate at 19 m; the melee plane is the quietest
  melee of the cast and its far hairline is barely visible at 28 m; team B and the low tier are unchecked, as are
  the second mist blade and the glass in the ultimate's mirror in motion.
