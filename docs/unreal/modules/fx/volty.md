# VOLTY: effect kit

Sticker art thrown from a foam can: fat white shapes with a black ink edge, one jagged lightning line, round fizz
bubbles, a can's lid seen from above as the ground picture, a snapped pull-tab, and his bolt on a rounded tile as
the emblem that fills like a battery. **Palette:** team colour (lines, rims, outlines, one third of the fizz, the
low road light of each beat); pale lime `#ecffa8` "spark" (the kit's accent: inner rings, cracks, forks, bubble
bursts, outer fizz jets, one third of the fizz, nearly every light); white `#f6fbff` (star flares, one third of
the fizz); sticker white, linear (1.0, 0.99, 0.96) drawn at × 1.85 (fills, lightning core); ink, linear
(0.012, 0.016, 0.03) (the black edge beside every lit line); break red `#ff3b5c` (the broken Uplink, used in
place of the team colour); `#fff3e2` (every ninth spark of a `SparkBurst`). The cut-in uses Higgsfield's lime
`#D1FE17`. In the match, full lime is a team colour and appears on VOLTY's suit.
**Kit registration** (`VoltyKit.cpp`): accent `#ecffa8`; prep socket `socket_hand_r` (the can's mouth);
`replaces`: nothing. The cut-in pairs `art/vfx/gen/volty/cutin_volty.webp` with the tag
`VOLTY // POWERED BY HIGGSFIELD` and accent `#D1FE17`. The [HUD](../ui/hud.md) draws a stationary lime
tile without loading a logo file.
**Shared layer that still draws for him** (`figureFx/volty.ts`): shot bolt style 4
(zigzag with two bubbles), length 1.80 m, width 0.46 m, wake 1.85 m long and 0.16 m half width; muzzle
`socket_hand_r` with local offset (0, 0, 0.30); the shared basic impact (zigzag, scale 1.15, life 0.26 s, with
ring); hand trails, all style 2 (jagged), written as socket, duration s, half width m, sweep, radius m, height m,
span degrees, side bias: ranged `socket_hand_r` 0.28, 0.28, horizontal, 1.25, 1.10, 135, −0.34; melee
`socket_hand_r` 0.30, 0.36, horizontal, 1.45, 1.05, 165, 0; line `socket_hand_r` 0.34, 0.30, thrust, 1.35, 1.12,
105, −0.18; cone `socket_hand_r` 0.36, 0.36, fan, 1.75, 1.15, 165, 0; circle `socket_hand_r` 0.36, 0.30, slam,
1.35, 1.45, 155, −0.16; target `socket_hand_r` 0.30, 0.26, thrust, 1.25, 1.15, 115, −0.26; move
`socket_head_top` 0.34, 0.34, dash, 1.35, 1.20, 85, 0; self `socket_hand_r` 0.42, 0.32, halo, 1.30, 1.25, 320, 0;
passive: charge scale 0.95, arc style 2, arc width 0.20 m, jitter 0.36 m. The respawn column is not replaced, so
it draws together with `volty.respawn`.

Reference: `G/voltyFx/`. Units as in the code: metres, seconds, radians; the files
convert. Ground axes: `u` = unit aim vector, `n` = (u.y, −u.x), yaw = atan2(u.x, u.y); positions are written
"ground point, height". `o` = `Origin` (caster on the ground), `m`/`mh` = muzzle ground point and height (`At`
of the release beats), `a` = `Aim`, `t`/`th` = target ground point and contact height, `W` = `Windup`.
Mapping to `FCyberlaneFxMesh`: the code's mode is `Mode`, its intensity is `Intensity`, its flag is `P1`,
`ex0..ex3` are `Extra`; `Team` is the beat's team colour unless a recipe says otherwise, `Accent` is always
`#ecffa8`. "delay d" is `Delay`; in the browser a delayed piece stands frozen in its start state from the moment
it is emitted until d has passed (see Unsettled). `ScaledCount(n)` = max(2, round(n × budget)). rand = uniform
0..1, new per use.

## Pools

Three pools, none with ground fade, none samples the noise texture. Registered in `VoltyPools.cpp`
(`voltyFx/fizz.ts:39-43`), one `.ush` each. All three shaders end in the same composition
(`voltyFx/shaders.ts:101-115`): five masks, `white`, `team`, `accent`, `ink`, `wash`, and a factor `window`.
- `lit` = clamp(max(white, team, accent)); colour = pureTeam(Team) × 1.25, mixed toward Accent × 1.3 by
  accent / lit, then toward sticker white × 1.85 by white / lit. pureTeam(c) = (c − 0.9 × min channel), rescaled
  so its largest channel equals c's largest.
- `fade` = 1 until t = 0.72, then smoothstep down to 0 at t = 1. `seen` = 0.24 + 0.76 × window.
- Output, premultiplied: rgb = colour × Intensity × lit × fade × seen + ink colour × ink × (1 − lit) × fade × seen
  + pureTeam(Team) × 0.6 × wash × fade × window; alpha = min(1, lit·fade·seen + 0.9 × the ink term's weight
  + 0.55 × the wash term's weight). Below a sum of 0.004 nothing is drawn.
- `ln(d, w)`: a line of half width w around d = 0, never thinner than about 1.5 pixels, soft over 1.25 pixels.
  `fill(d)`: inside where d < 0, the same soft edge. `easeOut(x)` = 1 − (1 − clamp x)³.
  `popIn(x)` = 1 + 0.28 sin(3.9x)(1 − x) − (1 − x)³ on clamped x (overshoots, settles at 1).
  `zig(x)` = |fract(x) − 0.5| × 4 − 1 (triangle wave, period 1, range −1..1).
  `hash(n)` = fract(sin(127.1 n) × 43758.5453); `hash2(p)` = fract(sin(p · (127.1, 311.7)) × 43758.5453).
- The bolt polygon ("his crest", about 2 tall and 1.3 wide round the origin), vertices in order:
  (0.30, 1.00), (−0.62, −0.08), (−0.06, −0.08), (−0.34, −1.00), (0.64, 0.14), (0.08, 0.14).

### `volty:sheets`
Count 14, order 6.5, no ground fade. Shape: a flat quad in the ground plane, x from −1 to 1 and z from −1 to 1
(4 vertices, 2 triangles), UV (0..1)² with u along +x and v along +z, so the shader's p = UV × 2 − 1 is
(right, forward). Emitted 0.096 m above the road, scaled (half width or radius, 1, radius), turned by yaw so +z
lies along `u`. `Extra` = (ex0 mode parameter, radius in metres, ex2 mode parameter, 0).
`shaders.ts:133-246`. With r = |p|, ang = atan2(p.x, p.y) (0 forward, positive to the right), lw = 0.035 m as a
share of the radius (0.035 / max(radius, 0.2)); a "wipe" is the test fract(ang / 2π + 0.5) ≤ x: it starts
behind and runs through the left, the front and the right.
- **Mode 0, lid, flag 0 (telegraph):** wipe x = easeOut(1.6 t) (closed at t = 0.625). Team ring at r = 0.94,
  half width 1.4 lw, wiped. Accent ring at r = 0.80, half width 0.7 lw, × 0.8, wiped. White pull-tab turning at
  1.6 rad/s: an ellipse outline |(q.x, (q.y − 0.36) × 0.7)| = 0.17 (half width lw) and a stem from (0, 0) to
  (0, 0.22) (half width 1.2 lw), fading in over t 0.15–0.5. Wash (1 − smoothstep(0, 0.94, r)) × 0.10 × t.
- **Mode 0, lid, flag 1 (pop):** out = easeOut(1.8 t). Rim at r = 0.55 + 0.42 out + 0.05 zig(14 ang / 2π)(1 − t)
  (14 teeth that flatten): team line of half width lw (2.2 − 1.4 t), ink line 4 lw × (1 − t). White disc of
  radius 0.42 (1 − 2.2 t) while t ≤ 0.45. Seven accent cracks along the angles (k + 0.5) × 2π / 7, each wobbling
  sideways by 0.03 m × zig(5 r + 3 hash(k)), half width 0.7 lw, between r = 0.18 and r = 0.9 out, × (1 − t).
  Wash (1 − smoothstep(0, 1, r)) × 0.35 × (1 − t).
- **Mode 1, fan, flag 0 (outline):** half = ex0 (half angle). grown = easeOut(1.5 t). Team: the two side edges
  (distance (|ang| − half) × r, half width lw) out to r = grown, and the arc r = grown (1.2 lw) inside the angle.
  Accent arc at r = 0.5 grown (0.6 lw) × 0.7. Wash 0.07 inside the angle for r ≤ grown.
- **Mode 1, fan, flag 1 (spray):** front = easeOut(2.2 t). Nine angular lanes; a lane is lit while
  hash(lane + 0.37 floor(14 time)) ≥ 0.35 (re-rolled 14 times a second), modulated by
  0.5 + 0.5 sin(26 r − 30 time + lane). White = that × the band behind the front (smoothstep(front − 0.7, front, r),
  r ≤ front, inside the angle) × (1 − t) × 0.9. Front edge at r = front + 0.04 zig(6 ang / (2 half)): team line
  2 lw, ink line 4 lw × (1 − t); side edges team lw for r ≤ front × (1 − t). Accent bubbles: a grid of 7 cells per
  unit, in cells with hash2(cell + 3.1) ≥ 0.55 a ring of radius 0.22 + 0.12 hash2(cell) of a cell, half width 4 lw,
  inside the angle and behind the front, × (1 − t). Wash 0.22 (1 − t) inside and behind the front.
- **Mode 2, emblem:** kind = ex0 (0 full, 1 draining, 2 as 0, 3 charging with level = ex2). s = 1 for kind 3,
  else popIn(4 t). q = p / (0.62 s). Tile: rounded square of half extent 0.8 and corner radius 0.3 in q. Bolt
  polygon × 0.52, centred at q = (0, −0.06). level = ex2 (kind 3), 1 − easeOut(1.4 t) (kind 1), else 1. Team: tile
  outline (half width 1.8 lw) and a ring at r = 0.95 (half width lw; for kind 3 wiped with x = ex2). Ink: tile
  outline 4.6 lw and bolt outline 3 lw. Accent: the tile's inside (inset 0.07) below the line q.y = −0.8 + 1.6 level,
  at 0.35 + 0.1 sin(30 q.y − 6 time). White: the bolt's fill (× level for kind 1). Wash
  (1 − smoothstep(0.2, 1, r)) × 0.14.
- **Mode 3, lane:** half length = ex1, half width = ex2 (metres); x = p.x × half width, z = (p.y + 1) × half length
  (distance from the lane's start). **Flag 0 (guide):** grown = easeOut(1.4 t) × full length. Team rails at
  |x| = half width − 0.03 (half width 0.018 m) for z ≤ grown. Accent chevrons: lines where
  |fract(0.9 (z − 1.2 |x|) − 2.6 time) − 0.5| = 0.44, half width 0.05, × 0.8, within |x| ≤ 0.8 half width and
  z ≤ grown (pointing forward, 1.11 m apart, running at 2.89 m/s). Wash 0.06 inside. **Flag 1 (scorch):** an
  accent zigzag x = 0.12 zig(1.1 z + 0.3), half width 0.042 m, × (1 − t); team rails half width 0.015 m,
  × 0.6 (1 − t); wash 0.22 (1 − t)² inside.
- **Mode 4, shock:** out = easeOut(1.5 t). Ring at r = 0.2 + 0.78 out + 0.045 zig(18 ang / 2π) (18 teeth): team line
  lw (2.4 − 1.6 t), ink 4.4 lw × (1 − t). Accent ring at r = 0.1 + 0.6 out, 0.8 lw, × (1 − t). Wash
  (1 − smoothstep(0, 0.2 + 0.78 out, r)) × 0.16 (1 − t).
- **Over figures:** window = (1 − 0.85 × body) × (1 − ring), where body and ring are the two figure-window values
  (1 away from figures, 0 on a body or inside a team ring). As coded this makes `seen` 0.24 and the wash 0 in the
  open road, 0.354 inside a team ring beside the body, and 1 only on a body inside its ring (see Unsettled).

### `volty:bolts`
Count 22, order 8.9, no ground fade. Shape: a quad lying flat, x from −0.5 to 0.5, z from 0 to 1 (4 vertices,
2 triangles), u = x + 0.5 across, v = z along. Scaled (width, 1, length); a flat bolt is turned by
yaw = atan2(dx, dz) of its span; a standing bolt is pitched so +z points straight up (its plane then faces map
north-south, its width lies east-west). `Extra` = (width m, length m, 0, 0). `shaders.ts:259-318`. x = (u − 0.5)
× width, z = v × length (metres), ends = smoothstep(0, 0.12, v) × smoothstep(1, 0.9, v).
- **Mode 0, lightning:** re-drawn 22 times a second (seed = floor(22 time)). Knots every 1 / 2.4 m along z, each
  with an offset (hash(k + 1.7 seed) − 0.5) × 2, linearly joined; path = offset × 0.30 width × ends. Core half
  width c = 0.085 width (1 − 0.6 t). White ln(x − path, c), team 2.6 c, ink 4.2 c × (1 − t). Fork: in segments with
  hash(k + seed) > 0.6 an accent line (0.7 c, × (1 − t)) that leaves the path sideways by fract × 0.34 width toward
  the sign of the segment's first offset. Wash exp(−|x − path| / (0.35 width)) × 0.35 (1 − t). **Flag 1
  (travels):** all of it only where v ≤ easeOut(3 t) (the head reaches the end at t = 1/3) and × smoothstep(1.3 t
  − 0.5, 1.3 t, v) (the tail lets go from the start).
- **Mode 1, fizz:** grown = v ≤ easeOut(2.4 t). Three jets i = 0, 1, 2 at x = (i − 1) × 0.22 width × v +
  sin(z (5 + 1.7 i) − time (16 + 3 i) + 2.1 i) × 0.16 width × v; the middle one white (half width 0.03 width), the
  outer two accent (0.035 width). Team bubbles: cells 5 across the width and 3 per metre along, scrolling forward
  at 3 m/s; in cells with hash2 ≥ 0.62 a circle outline of radius 0.2 cell, half width 0.09 cell, × v. Everything
  × grown × (1 − t). Wash exp(−|x| / (0.4 width)) × 0.16 × grown × (1 − t).
- **Mode 2, lock:** a zigzag x = 0.22 width × zig(2 z − 3 time) marching at 1.5 m/s; on the 65 % of each half
  metre where fract(2 z − 3 time) ≥ 0.35 a team line (half width 0.06 width), on the rest an accent line
  (0.14 width, × 0.5); both × ends.
- **Over figures:** window = 1 − 0.55 × body: as coded `seen` is 0.582 and the wash × 0.45 away from bodies, both
  1 on a body (see Unsettled).

### `volty:marks`
Count 26, order 9.05, no ground fade. Shape: the same quad as `volty:sheets` (x and z from −1 to 1, p = (x, z)).
Not a billboard: every mark is pitched by 0.3 π about its x axis, so its normal is (0, cos 54°, sin 54°) in
(east, up, south) and faces the match camera; the edge p.y = +1 is the lower one, nearer the camera. Scaled
(size, 1, size) with size the half extent in metres. `Extra` = (seed, 0, 0, 0). `shaders.ts:335-402`. window = 1
(marks do not thin out over figures).
- **Mode 0, pop:** out = easeOut(2.2 t); spikes = 0.16 zig(9 ang / 2π + 0.25) (nine points); size = 0.34 + 0.50 out.
  Outer edge r = size (1 + spikes); hole r = size (0.60 + 0.32 smoothstep(0, 0.5, t)) (1 + 0.6 spikes). White: the
  band between hole and edge. Team: the edge, half width 0.035. Ink: edge 0.085 and hole 0.05. Accent: a line
  0.07 inside the hole, half width 0.02. Wash (1 − smoothstep(0, 0.9, r)) × 0.22 (1 − t).
- **Mode 1, bubbles:** nine bubbles, f = i + 7.3 seed. Born at hash(f) × 0.45 of the life; own age
  b = (t − born) / (1 − born). Centre (1.5 (hash(f + 1.3) − 0.5) + 0.08 sin(9 b + f), −0.85 + 1.6 b (0.6 + 0.4
  hash(f + 2.9))); radius (0.07 + 0.11 hash(f + 4.1)) (0.6 + 0.6 b). For 0 < b ≤ 0.92: team outline (half width
  0.022) and a white dot of 0.22 radius at centre + (−0.35, 0.35) × radius. For b ≥ 0.92: the burst, an accent
  ring at 1.5 radius (half width 0.02) cut into six ticks (each 40 % of its sixth).
- **Mode 2, bolt:** s = 1 if flag 1 (held), else popIn(3.2 t). Bolt polygon × 0.82 s: white fill, team line 0.05
  outside it (half width 0.035), ink line 0.02 outside it (half width 0.1). Wash (1 − smoothstep(0, 1, r)) × 0.18.
- **Mode 3, tab:** the picture turns by 9 t radians over its life. Ring: ellipse |(q.x, (q.y − 0.3) × 0.75)| =
  0.34, white line half width 0.06, ink 0.13. Stem: a capsule from (0, −0.12) to (0, −0.62) of radius 0.12, white
  fill, ink line 0.07, team line 0.03.
- **Mode 4, can:** a can × 0.56: body a rounded box of half extent (0.5, 0.72) with corner radius 0.14, neck a
  box at (0, 0.80) of half extent (0.34, 0.10) with corner radius 0.03. Bolt polygon × 0.3 at (0, −0.04). Accent:
  the can's fill outside the bolt. White: the bolt's fill and two bands at p.y = −0.02 ± 0.34 (half width 0.025)
  inside the can. Team outline 0.03, ink 0.08.

## Files

| File | Registers | Answers to |
|---|---|---|
| `VoltyKit.cpp` | the kit entry; the Uplink mote interval | `voltyFx/voltyKit.ts:24-71`, `cutInLook.ts:1-51`, `stateFx.ts:72-74` |
| `VoltyPools.cpp` | `volty:sheets`, `volty:bolts`, `volty:marks` and `Shaders/Volty/{Sheets,Bolts,Marks}.ush` | `voltyFx/fizz.ts:21-43`, `shaders.ts:8-402` |
| `VoltyFizz.{h,cpp}` (helper) | nothing; `Sheet`, `Bolt`, `StandingBolt`, `Mark`, `HeldMark`, `Fizz`, `Zap` | `voltyFx/fizz.ts:9-18, 45-175` |
| `VoltyBasicAttack.cpp` | `volty.basicPrep`, `volty.basicRangedRelease`, `volty.basicMeleeRelease`, `volty.basicHit` | `voltyFx/basicAttackFx.ts:1-90` |
| `VoltyCast.cpp` | `volty.castLineAnticipation`, `castLineRelease`, `castConeAnticipation`, `castConeRelease`, `castCircleAnticipation`, `castCircleRelease`, `castTargetAnticipation`, `castTargetRelease`, `castMoveAnticipation`, `castMoveRelease`, `volty.dash` | `voltyFx/castFx.ts:1-140` |
| `VoltySelf.{h,cpp}` | `volty.castSelfAnticipation`, `volty.castSelfRelease`; the two recipes as the functions `CyberlaneVoltySelfAnticipation` and `CyberlaneVoltySelfRelease` for the ultimate | `voltyFx/selfFx.ts:1-47` |
| `VoltyState.cpp` | `volty.projectile`, `volty.programHit`, `volty.takeHit`, `volty.kill`, `volty.death`, `volty.respawn`, `volty.uplinkChannel`, `volty.uplinkStart`, `volty.uplinkBreak`, `volty.uplinkDepart`, `volty.uplinkArrive` | `voltyFx/stateFx.ts:1-122` |

No file for `basicWindup` (his clips carry the body; `basicAttackFx.ts:40` draws nothing), `basicShot` (the
shared bolt flies) or `figure`. **Ultimate:** every cast with `bUltimate`, whatever its shape, plays the Self
recipes with ultimate = true and nothing of its shape's recipe (`voltyKit.ts:38, 46`): each cast handler of
`VoltyCast.cpp` starts by handing an ultimate to `VoltySelf.h`.

## VoltyKit.cpp

Registers the entry of the first paragraph. The Uplink mote interval (`stateFx.ts:72-74`): 0.03 s while
anticipation > 0, else 0.11 s while progress < 0.5, else 0.06 s. Clip markers that belong to Figures, for the
record (`voltyFx/attackSync.ts`): ranged fire 0.24 s, melee hit 0.26 s, wind-up lead 0.22 s for both, release
tolerance 0.008 s.

## VoltyPools.cpp

The three registrations of "Pools" with their shapes and shader files; nothing else.

## VoltyFizz.cpp

### Sheet(life, centre, radius, mode, {yaw 0, flag 0, ex0 0, ex2, intensity 1.15, halfWidth, tag 0}) `fizz.ts:58-72`
One `volty:sheets` instance at centre, height 0.096; scale (halfWidth if given, else radius; 1; radius), no end
scale; rotation yaw; `Mode` mode, `Intensity` intensity, `P1` flag, `Extra` (ex0, radius, ex2 if given else
halfWidth if given else 0, 0); tag.

### Bolt(life, from, to, height, width, mode, {travels false, intensity 1.25}) `fizz.ts:75-91`
Nothing if the span is under 0.05 m. One `volty:bolts` instance at `from`, height; scale (width, 1, length); yaw
atan2 of the span; `P1` 1 if travels; `Extra` (width, length, 0, 0).

### StandingBolt(life, at, base height, height, width, mode, {travels false}) `fizz.ts:94-96`
One `volty:bolts` instance at `at`, base height; scale (width, 1, height); pitched so its length points up;
`Intensity` 1.3; `P1` 1 if travels; `Extra` (width, height, 0, 0).

### Mark(life, at, height, size, mode, {velocity 0, grow 1, seed 0, intensity 1.2}) `fizz.ts:110-126`
One `volty:marks` instance; scale from (size, 1, size) to (size × grow, 1, size × grow) with the default ease
2.2; pitch 0.3 π; velocity (east, up, south) in m/s; `Extra` (seed, 0, 0, 0); `P1` 0.

### HeldMark(at, height, size, mode, tag, intensity 1.1) `fizz.ts:129-131`
One `volty:marks` instance with life 0.09, tag, `P1` 1, pitch 0.3 π, scale (size, 1, size). Re-emitted every
frame, so its age stays near 0.

### Fizz(at, height, spread, count, colour, rise 1.6) `fizz.ts:134-154`
`ScaledCount(count)` Ember sparks. Each: angle A = 2π rand, distance spread × √rand from `at` along A; height +
(rand − 0.3) × 0.3; velocity (0.5 cos A, rise × (0.5 + rand), 0.5 sin A); colour by index i: i mod 3 = 0 the
given colour (the team's, or the attacker's), 1 `#ecffa8`, 2 `#f6fbff`; size 0.07–0.15; life 0.45–0.90; hdr 1.9;
gravity −1.1; drag 1.4. A count of 1 gives 2 sparks (the floor of `ScaledCount`).

### Zap(at, height, u, count, colour, speed 8.5) `fizz.ts:157-159`
`SparkBurst` at (at, height): team = colour, accent `#ecffa8`, `ScaledCount(count)` sparks, speed, direction
(u.x, 0.3, u.y) with cone spread 0.9, size scale 1.3, hdr 1.8.

## VoltyBasicAttack.cpp

### basicPrep `basicAttackFx.ts:12-17`
p = clamp(`Progress`, 0, 1); every frame of the wind-up:
- HeldMark(m, mh + 0.06, size 0.16 + 0.14 p, bolt, tag 7000 + unit, intensity 0.9 + 0.5 p).
- With chance 0.35 + 0.4 p per frame: Fizz(m, mh, spread 0.12, count 1, team, rise 1.2).
- HL(`#ecffa8`, 2.0, 0.6 p, 0.08) at (m, mh), tag 7000 + unit, priority 1.

### basicRangedRelease `basicAttackFx.ts:20-37`
finisher = `Combo` mod 3 = 2. reach = 2.6 (finisher) or 1.9.
- Mark(0.2, m + 0.12 u, mh, size 0.62 finisher / 0.46, pop, grow 1.5).
- Mark(0.42, m, mh + 0.1, size 0.17, tab, velocity −1.6 u + 1.2 n on the ground and 2.6 up).
- Bolt(0.16, m → m + reach u, height mh, width 0.9 finisher / 0.66, lightning, travels).
- Finisher only, for side = −1 and +1: Bolt(0.14, m → m + 1.6 u + 0.7 side n, mh, width 0.5, lightning, travels,
  intensity 1.0).
- Mark(0.5, m + 0.2 u, mh + 0.15, size 0.42, bubbles, 0.7 up, seed `Combo` + 1).
- Fizz(m, mh, 0.2, count 9 finisher / 6, team).
- StarFlare at (m, mh): `#f6fbff`, size 0.7 finisher / 0.5, life 0.1, hdr 2.0.
- L(`#ecffa8`, 2.6, 1.8 finisher / 1.4, 0.26, 0.015, 3) at (m + 0.5 u, mh); L(team, 1.8, 0.8, 0.3, 0.02, 2) at
  (m, 0.4).
- No push, hit-stop or kick.

### basicMeleeRelease `basicAttackFx.ts:43-58`
bonk = `Combo` mod 2 = 1 (the second step); otherwise the belly-bump. c = o + 0.95 u. `bStepped` is ignored.
- Belly-bump: Sheet(0.36, c − 0.25 u, radius 1.25, shock, yaw); Mark(0.2, c − 0.2 u, height 0.75, size 0.55, pop,
  grow 1.5).
- Bonk: Bolt(0.2, o − 0.35 n → c, height 1.55, width 0.6, lightning, travels); Mark(0.22, c, height 1.75,
  size 0.5, pop, grow 1.35).
- Both: Fizz(c, height 1.5 bonk / 0.7, 0.3, 5, team); L(team, 2.6, 1.5, 0.34, 0.015, 3) at (c, 1.5 bonk / 0.7).

### basicHit `basicAttackFx.ts:64-90`
heavy = `bMelee` or `Combo` mod 3 = 2; scale = 1.25 heavy / 1.0. p = t − 0.32 u (the near side of the target).
- Ranged with a known shooter `Origin` s only: if |p − s| > 1.4: Bolt(0.2 heavy / 0.16, from s + 0.8 × the unit
  vector toward p → p, height th, width 0.8 heavy / 0.6, lightning, not travelling).
- Mark(0.3 heavy / 0.24, p, th + 0.05, size 0.5 × scale, pop, grow 1.7).
- Mark(0.55, t, th + 0.35, size 0.4 × scale, bubbles, 0.9 up, seed target id + `Combo`).
- Heavy only: Sheet(0.34, t, radius 1.15 × scale, shock).
- StarFlare at (p, th): `#f6fbff`, size (1.0 melee / 1.3 ranged) × scale, life 0.14 heavy / 0.11, hdr 2.3.
- Zap(t, th, u, count 22 heavy / 14, team, speed 10 heavy / 8.5).
- L(`#ecffa8`, 3.2 heavy / 2.7, 2.0 heavy / 1.6, 0.34, 0.015, 4) at (p, th); L(team, 1.8, 1.0, 0.28, 0.015, 3) at
  (t + 0.6 u, 0.42).
- Push on the target along u: slide 0.28 heavy / 0.13, lift 0.08 melee / 0, tilt 0.2 heavy / 0.1, life 0.32
  heavy / 0.22, attack 0.2.
- Hit-stop on the target: 50 ms heavy / 28 ms.

## VoltyCast.cpp

**Ultimate first** (`VoltySelf.h`). Each of the five anticipation handlers (Line, Cone, Circle, Target, Move)
starts with `if (Beat.bUltimate) { CyberlaneVoltySelfAnticipation(Fx, Beat); return; }` and each of the five
release handlers with `if (Beat.bUltimate) { CyberlaneVoltySelfRelease(Fx, Beat); return; }`. `volty.dash` has no
such branch.

`castFx.ts`. reach of a line = max(3, first non-zero of `Length`, `Radius`, 8). half of a line =
max(0.3, 0.5 × (`Width` or 0.6) + 0.12). half angle of a cone = max(0.2, (`AngleDegrees` or 60) × π / 360). reach
of a cone = max(2.5, first non-zero of `Radius`, `Length`, 5). radius of a circle = max(1, `Radius` or 1.5).

### castLineAnticipation `castFx.ts:22-28`
- Sheet(W + 0.06, o + 0.5 reach u, radius 0.5 reach, lane, yaw, halfWidth half, ex2 half).
- Mark(W + 0.05, m, mh + 0.2, size 0.36, bubbles, 0.5 up, seed 3).
- L(`#ecffa8`, 2.2, 1.0, W + 0.08, 0.9 W, 2) at (m, mh).

### castLineRelease `castFx.ts:31-49`
e = o + reach u. h = max(0.9, mh).
- Kick (u, 5.5 px, 120 ms).
- Mark(0.24, m + 0.2 u, mh, size 0.85, pop, grow 1.5).
- Mark(0.5, m, mh + 0.1, size 0.2, tab, velocity −2.2 u on the ground and 3.2 up).
- Bolt(0.3, m → e, height h, width 1.5, lightning, travels, intensity 1.4).
- Bolt(0.26, m → e, height h − 0.1, width 0.8, lightning, travels, intensity 1.0), delay 0.05.
- Sheet(0.6, o + 0.5 reach u, radius 0.5 reach, lane, yaw, halfWidth half, ex2 half, flag 1).
- For i = 1, 2, 3: Mark(0.55, o + reach (i / 3.4) u, height 1.0, size 0.4, bubbles, 0.8 up, seed 5 i), delay
  0.04 i.
- Fizz(m, mh, 0.3, 10, team).
- L(`#ecffa8`, 3.2, 2.2, 0.32, 0.015, 4) at (m + 0.8 u, 1.0); L(team, 3.0, 1.6, 0.36, 0.02, 3) at
  (o + 0.6 reach u, 0.9), delay 0.05.

### castConeAnticipation `castFx.ts:52-56`
- Sheet(W + 0.06, o, radius reach, fan, yaw, ex0 half angle).
- L(`#ecffa8`, 2.2, 0.9, W + 0.1, 0.8 W, 2) at (o + 1.0 u, 1.0).

### castConeRelease `castFx.ts:59-76`
- Kick (u, 5 px, 110 ms).
- Sheet(0.55, o, radius reach, fan, yaw, ex0 half angle, flag 1, intensity 1.25).
- For turn = −0.7, −0.25, 0.25, 0.7: A = yaw + turn × half angle, d = (sin A, cos A): Bolt(0.34, o + 0.5 d →
  o + 0.96 reach d, height 1.0, width 0.9, fizz).
- Four times, i = 0..3: A = yaw + (rand − 0.5) × 2 × 0.8 half angle, distance reach × (0.45 + 0.5 rand):
  Mark(0.6, there, height 0.9, size 0.42, bubbles, 0.9 up, seed 3 i + 1), delay 0.05 + 0.03 i.
- Fizz(o + 0.5 reach u, height 0.8, spread 0.45 reach, 14, team).
- L(`#ecffa8`, 3.0, 1.8, 0.4, 0.02, 3) at (o + 0.5 reach u, 1.0); L(team, 2.2, 1.1, 0.36, 0.04, 2) at
  (o + 0.9 reach u, 0.6).

### castCircleAnticipation `castFx.ts:79-84`
- Sheet(W + 0.05, a, radius, lid) (flag 0).
- Mark(W, a, height 5.5, size 0.42, can, velocity −(5.5 − 0.5) / W up): the lobbed can falls from 5.5 m to 0.5 m
  over the wind-up.
- L(`#ecffa8`, radius + 1, 0.8, W + 0.1, 0.9 W, 2) at (a, 0.6).

### castCircleRelease `castFx.ts:87-101`
- Kick (u, 5.5 px, 120 ms).
- Sheet(0.6, a, 1.08 radius, lid, flag 1, intensity 1.3).
- StandingBolt(0.26, a, base 0.1, height 3.4, width 1.3, lightning, not travelling).
- Mark(0.28, a, height 0.9, size 0.75 radius, pop, grow 1.5).
- For i = 0, 1, 2: A = 2π i / 3 + 0.5: Mark(0.7, a + 0.5 radius (cos A, sin A), height 0.7, size 0.45, bubbles,
  1.1 up, seed 2 i + 4), delay 0.06.
- Fizz(a, height 0.4, spread 0.8 radius, 16, team, rise 2.2).
- StarFlare at (a, 0.9): `#f6fbff`, size 1.4, life 0.12, hdr 2.4.
- L(`#ecffa8`, radius + 2.2, 2.4, 0.42, 0.015, 4) at (a, 0.9); L(team, radius + 1.4, 1.3, 0.5, 0.03, 3) at (a, 0.3).

### castTargetAnticipation `castFx.ts:104-107`
- Bolt(W + 0.04, m → a, height 1.05, width 0.5, lock).
- Sheet(W + 0.05, a, radius 0.95, lid) (flag 0).

### castTargetRelease `castFx.ts:110-118`
- Kick (u, 3.5 px, 100 ms).
- Bolt(0.22, m → a, height 1.1, width 1.0, lightning, travels, intensity 1.35).
- Mark(0.26, a, height 1.15, size 0.7, pop, grow 1.5).
- Mark(0.7, a, height 2.35, size 0.34, bolt, 0.35 up), delay 0.1.
- Sheet(0.4, a, radius 1.2, shock).
- Zap(a, 1.1, u, 16, team) (speed 8.5).
- L(`#ecffa8`, 3.0, 2.0, 0.34, 0.015, 4) at (a, 1.1).

### castMoveAnticipation `castFx.ts:121-127`
D = `DashLength`. The kick is immediate; everything else is emitted now with delay W (the launch moment).
- Kick (u, 3.5 px, 100 ms).
- Sheet(0.4, o, radius 1.2, shock), delay W.
- Mark(0.22, o − 0.3 u, height 0.8, size 0.55, pop, grow 1.4), delay W.
- Bolt(0.5, o − 0.4 u → o + 0.9 D u, height 0.5, width 1.3, fizz), delay W.
- L(`#ecffa8`, 2.6, 1.5, 0.3, 0.015, 3) at (o, 0.7), delay W.

### castMoveRelease `castFx.ts:130-133`
- Fizz(o, height 0.7, spread 0.5, 8, team).
- Mark(0.6, o, height 0.9, size 0.45, bubbles, 0.8 up, seed 9).

### dash `castFx.ts:136-140`
Only on frames with `bEmit` (every 0.03 s); x = `At`, u = `Dir`:
- Fizz(x − 0.5 u, height 0.7, spread 0.25, 3, team, rise 1.0).
- Mark(0.4, x − 0.7 u, height 0.8, size 0.3, bubbles, no velocity, seed floor(30 × now) mod 17).
Nothing is drawn ahead of him.

## VoltySelf.cpp

Answers `castSelfAnticipation` / `castSelfRelease` with ultimate = `bUltimate`, and every ultimate of another
shape with ultimate = true. Values are written "self / ultimate".

**Declarations (`VoltySelf.h`).** The two recipes of this section as functions, for `VoltyCast.cpp` and this
file's own registrations; "ultimate" in a recipe is `Beat.bUltimate` (`voltyKit.ts:38, 46` pass the cast's flag).
```cpp
#pragma once
#include "CyberlaneFxRuntime.h"

/** The recipe "castSelfAnticipation" of fx/volty.md for this cast: the self values, or the ultimate's if Beat.bUltimate. */
void CyberlaneVoltySelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
/** The recipe "castSelfRelease" of fx/volty.md for this cast, likewise. */
void CyberlaneVoltySelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
```
`volty.castSelfAnticipation` and `volty.castSelfRelease` are these two functions, registered as they are.

### castSelfAnticipation `selfFx.ts:12-20`
life = W + 0.1.
- Sheet(life, o, radius 1.5 / 1.9, emblem, ex0 0, intensity 1.0).
- For i = 0..1 / i = 0..3: A = 2π i / 4 + 0.6: Mark(life, o + 0.8 (cos A, sin A), height 0.6, size 0.4, bubbles,
  1.4 up, seed i + 11), delay 0.03 i.
- L(`#ecffa8`, 2.8 / 3.4, 0.9 / 1.2, life + 0.1, 0.8 W, 3) at (o, 1.2).

### castSelfRelease `selfFx.ts:22-47`
radius = max(2.8, `Radius` or 3.0). bolts = 5 / 8.
- Kick ((0, 1), 4.5 px / 6.5 px, 120 ms / 160 ms).
- Sheet(0.7 / 1.1, o, radius, lid, flag 1, intensity 1.25 / 1.45).
- Sheet(0.5, o, 0.7 radius, shock), delay 0.08.
- For i = 0..bolts − 1: A = 2π i / bolts + 0.3, d = (sin A, cos A):
  - Bolt(0.3, o + 0.6 d → o + 0.98 radius d, height 0.5, width 0.8, lightning, travels), delay 0.012 i.
  - Ultimate: for every i; self: for even i only (0, 2, 4): StandingBolt(0.26, o + 0.96 radius d, base 0.1, height
    1.6 / 2.1, width 0.5, lightning, travels), delay 0.1 + 0.012 i.
- Mark(0.3, o, height 1.3, size 0.9 / 1.2, pop, grow 1.6).
- Mark(0.6 / 1.0, o, height 2.75, size 0.42 / 0.62, bolt, 0.25 up, intensity 1.4), delay 0.05.
- Three / six times, i from 0: A = 2π rand, distance radius × (0.3 + 0.55 rand): Mark(0.8, there, height 0.7,
  size 0.5, bubbles, 1.3 up, seed i + 20), delay 0.05 + 0.04 i.
- Fizz(o, height 0.6, spread 0.6 radius, 18 / 30, team, rise 2.6).
- StarFlare at (o, 1.3): `#f6fbff`, size 1.4 / 2.0, life 0.14, hdr 2.6.
- L(`#ecffa8`, radius + 2.5, 2.2 / 3.0, 0.45 / 0.7, 0.015, 5) at (o, 1.3); L(team, radius + 1.5, 1.5, 0.6, 0.03, 3)
  at (o, 0.4), delay 0.06.

## VoltyState.cpp

Constants: emblem radius 2.5 m (wide enough to stand outside his team ring); hold 0.1 s; tags Uplink 7400 +
unit (sheet and light), 7600 + unit (the held bolt mark), shots 7600 + projectile id.

### projectile `stateFx.ts:18-33`
Every frame; x, h = `At`; s = `Origin` (first seen). length = clamp(|x − s|, 0.5, 3.2).
- One `volty:bolts` instance, life 0.1, tag 7600 + id, at (x − length u, h); scale (0.8, 1, length + 0.3); yaw of
  u; lightning, `Intensity` 1.3, `P1` 0, `Extra` (0.8, length + 0.3, 0, 0): a jagged tail behind the head.
- HL(`#ecffa8`, 2.4, 1.1, 0.1) at (x, h), tag 7600 + id, priority 2.
- With `bShed`: Fizz(x − 0.4 u, h, spread 0.15, 2, team, rise 0.8).

### programHit `stateFx.ts:36-46`
scale = 1.4 ultimate / 1.1. `Shape` is not read.
- Mark(0.28, t − 0.3 u, th + 0.05, size 0.6 × scale, pop, grow 1.6).
- Mark(0.6, t, th + 0.4, size 0.42, bubbles, 1.0 up, seed target id).
- StarFlare at (t − 0.3 u, th): `#f6fbff`, size 1.2 × scale, life 0.12, hdr 2.3.
- Zap(t, th, u, 22 ultimate / 14, team, speed 10).
- L(`#ecffa8`, 3.0, 2.2 ultimate / 1.6, 0.34, 0.015, 4) at (t, th).
- Push on the target along u: slide 0.3 ultimate / 0.2, tilt 0.16, life 0.3, attack 0.2.
- Hit-stop 55 ms ultimate / 44 ms.

### takeHit `stateFx.ts:49-53`
s, sh = `At`; colour = the attacker's (`Team`).
- Mark(0.26 heavy / 0.2, s − 0.45 u, sh + 0.2, size 0.5 heavy / 0.36, pop, grow 1.4, intensity 1.0) in the
  attacker's colour.
- Heavy only: Fizz(s, sh, 0.3, 5, the attacker's colour, rise 1.4).

### kill `stateFx.ts:56-62`
v = `At` (where the victim fell).
- Sheet(1.5, v, radius 2.5, emblem, ex0 0, intensity 1.3).
- Mark(0.7, v − (0.35, 0) (0.35 m west), height 2.3, size 0.36, bolt, 0.5 up).
- Mark(0.7, v + (0.35, 0), height 2.5, size 0.36, bolt, 0.5 up), delay 0.16.
- Fizz(v, height 0.5, spread 0.9, 14, team, rise 2.0).
- L(`#ecffa8`, 3.4, 1.8, 0.7, 0.03, 3) at (v, 0.8).

### death `stateFx.ts:65-69`
- Sheet(1.9, s, radius 2.5, emblem, ex0 1 (drains), intensity 0.85).
- Mark(1.1, s, height 0.8, size 0.5, bubbles, 0.7 up, seed 31), delay 0.3.
- L(team, 3.0, 1.2, 0.9, 0.05, 3) at (s, 0.8).

### uplinkChannel `stateFx.ts:77-92`
Every frame; c = `At`, P = `Progress`, An = `Anticipation`. The can = socket `socket_hand_r` of the unit; if the
socket is missing, (c, 0.9).
- One `volty:sheets` instance, life 0.1, tag 7400 + unit, at (c, 0.096), scale (2.5, 1, 2.5), emblem,
  `Intensity` 1.0 + 0.35 An, `P1` 0, `Extra` (3, 2.5, P, 0).
- HeldMark(c, height 2.7 + 0.25 P, size 0.2 + 0.2 P + 0.1 An, bolt, tag 7600 + unit, intensity 0.9 + 0.5 P).
- With `bMote`: Fizz(the can, spread 0.2 + 0.2 P, count 1 + round(2 P + 2 An), team, rise 1.6 + 1.6 P).
- HL(`#ecffa8`, 2.8, 0.35 + 0.75 P + 0.5 An, 0.1) at (c, 1.1), tag 7400 + unit, priority 2.

### uplinkDepart `stateFx.ts:95-104`
- StandingBolt(0.5, c, base 0.1, height 7.5, width 1.5, fizz).
- StandingBolt(0.3, c, base 0.1, height 7.5, width 1.1, lightning, travels).
- Sheet(0.6, c, radius 3.0 (2.5 × 1.2), lid, flag 1, intensity 1.3).
- Mark(0.3, c, height 0.8, size 1.0, pop, grow 1.5).
- Mark(0.6, c, height 1.4, size 0.2, tab, velocity (1.4 east, 3.4 up, 0.6 south)).
- Fizz(c, height 0.4, spread 0.7, 22, team, rise 3.2).
- StarFlare at (c, 1.1): `#f6fbff`, size 1.6, life 0.14, hdr 2.6.
- L(`#ecffa8`, 4.2, 2.6, 0.5, 0.015, 5) at (c, 1.4).

### uplinkArrive, respawn `stateFx.ts:107-115`
The same recipe for `volty.uplinkArrive` and `volty.respawn` (`voltyKit.ts:70`).
- StandingBolt(0.3, c, base 0.1, height 7.0, width 1.2, lightning, not travelling).
- Sheet(0.5, c, radius 2.875 (2.5 × 1.15), shock), delay 0.08.
- Sheet(1.3, c, radius 2.5, emblem, ex0 2, intensity 1.15), delay 0.1.
- Mark(0.3, c, height 0.7, size 0.9, pop, grow 1.5), delay 0.08.
- Mark(0.8, c, height 1.0, size 0.5, bubbles, 1.2 up, seed 41), delay 0.12.
- Fizz(c, height 0.3, spread 0.8, 16, team, rise 2.4), stamped 0.08 later.
- L(`#ecffa8`, 3.8, 2.2, 0.5, 0.02, 4) at (c, 1.2).

### uplinkBreak, uplinkStart `stateFx.ts:118-122`
The team colour is not used; every piece takes `#ff3b5c` as its team colour. `volty.uplinkStart` plays this
same recipe (`voltyKit.ts:62-66`, see Unsettled).
- Sheet(0.9, c, radius 2.5, emblem, ex0 1 (drains), intensity 1.0).
- Mark(0.3, c, height 1.2, size 0.6, pop, grow 1.3, intensity 0.9).
- Bolt(0.2, c − (0.6, 0) → c + (0.6, 0) (a 1.2 m line east-west), height 1.2, width 0.5, lock).

## Fixed and free

- `VoltyKit.cpp`: fixed: accent, socket, empty `replaces`, the cut-in's art, tag, colours and the mark from the
  published file; the mote intervals. Free: nothing.
- `VoltyPools.cpp` and the three `.ush`: fixed: counts, orders, the unit shapes, every band, radius, tooth
  count, line width, wipe and fade of "Pools", the colour roles (white fill, team line, pale-lime detail, ink
  edge), the redraw rates (22 and 14 per second). Free: how the white and the lines glow, the softness of the
  wash, depth fade against the road, an ink edge that is real darkening instead of a premultiplied band.
- `VoltyFizz.cpp`: fixed: the helper defaults (intensities 1.15, 1.25, 1.3, 1.2, 1.1; pitch 0.3 π; sheet height
  0.096), the fizz's colours, sizes, lives and the zap's cone. Free: more fizz than the stated count at high
  quality, flutter of single bubbles.
- `VoltyBasicAttack.cpp`: fixed: sizes, lives, reach 1.9 / 2.6, the finisher's two forks, bump on step 1 and
  bonk on step 2, the hit's push and hit-stop, light radii and lives. Free: light strength in candela, extra
  secondary sparks, shading.
- `VoltyCast.cpp`: fixed: every radius, reach, width, life and delay, four fizz jets at ±0.25 and ±0.7 of the half
  angle, the can's fall from 5.5 m to 0.5 m over the wind-up, kicks, the area's middle left dark (the build's
  telegraph shows the exact area). Free: where the random bubbles of the cone land, shading, light response.
- `VoltySelf.cpp`: fixed: 5 / 8 road bolts to 0.98 of the radius, standing bolts at 0.96 of it (3 / 8), the lid at
  the exact radius, sizes, lives, delays, kicks. Free: placement of the random bubbles, shading, extra fizz.
- `VoltyState.cpp`: fixed: emblem radius 2.5 m, the tags and hold time, the tail's length 0.5–3.2 m, pushes and
  hit-stops, the red of the break, kill's two bolt stickers 0.16 s apart. Free: shading, extra fizz, light
  response on the wet road.

## Unsettled

- **The sponsored figure**: the frozen browser reference (`voltyFx/cutInLook.ts`) expects a separate
  Higgsfield SVG. That file is private. Unreal draws the tile without the black mark. VOLTY's effects
  use pale lime `#ecffa8` so they stay distinct from team colours.
- Limits of the browser kit: effects leave from his centre line in places (the bonk's arc starts at
  o − 0.35 n, the fizz fan at o) instead of the can's socket; the timing against the current model is
  unmeasured; twelve sound beats are open. The pop is hollow (a filled star would hide the bodies it lands on)
  and the ultimate's standing bolts are slim; the kit is unchecked in motion.
- **Figure windows are used the other way round** (`shaders.ts:242-244, 315`): every other kit multiplies by
  mix(low, 1, window) with window = 1 in the open. VOLTY's sheets compute (1 − 0.85 body)(1 − ring) and his bolts
  1 − 0.55 body from the raw values, which are 1 in the open. The code therefore draws sheets at 24 % (no wash)
  and bolts at 58 % in the open road, and at full strength on a body. The code holds.
  Not determinable from the code: whether thinning over figures (sheets to 0.24, wash to 0; bolts to 0.58) was
  intended.
- **`uplinkStart` plays the break** (`voltyKit.ts:62-66`): the transition handler sends everything that is not
  depart or arrive to `uplinkBreak`, and the tracker also raises "start". So the red draining emblem flashes when
  a channel begins. The code holds.
- **Emblem kind 2** (`shaders.ts:124` says "refilled (re-entry)"): the shader has no branch for it; it draws
  exactly like kind 0 (full, with pop-in). The code holds.
- **Comments that still say "can"**: `stateFx.ts:9` ("the can's outline") and the shader's variable name; the
  code draws the rounded tile. `selfFx.ts:3` says the ultimate's bolt is "held over the crest"; the code emits an
  ordinary mark (pop-in, life 1.0 s, rising 0.25 m/s), not a held one. `basicAttackFx.ts:49` says "two short bolts
  that cross"; the code emits one bolt.
- **Marks are flipped top to bottom on screen**: with the pitch of +0.3 π the shader's +y edge is the lower one.
  As coded the lobbed can shows its neck downward, bubbles drift toward the lower edge inside a rising mark, and
  the bolt sticker is mirrored. The code holds.
- **Delays in the browser**: a piece emitted with a delay is drawn at once, frozen at t = 0, and starts to age
  when the delay has passed; a piece more than 0.25 s ahead is dropped on the next frame (`meshEngine.ts:244`),
  a light more than 0.05 s ahead likewise (`fxLights.ts`, age < −0.05). So in the reference: the dash launch's
  sheet, pop and jet show only when W ≤ 0.25 and its light only when W ≤ 0.05; death's bubbles (delay 0.3) never
  show; the lights with delay 0.06 (self release) never show and those with delay 0.05 (line release) only when
  the frame clock is not behind. Not determinable from the code: how `FCyberlaneFxMesh::Delay` treats a piece
  before its start; the recipes above list the delays as written.
- `ScaledCount` has a floor of 2, so "count 1" fizz (prep, early Uplink) is always two sparks.
- Not determinable from the code: the cut-in's focus (none is set; the interface's default applies).
