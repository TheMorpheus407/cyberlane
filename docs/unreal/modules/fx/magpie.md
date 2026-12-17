# MAGPIE: effect kit

Frame: `../Fx.md`. Reference: `G/magpieFx/` (`G/` = `packages/client/src/game/`); line numbers below
are of those files.

**Identity.** Scrap thrown with the whole weight of DOLORES: saw teeth and triangles, everything a little crooked,
painted in flat cel bands with hard edges and nothing soft. Signature elements: the saw-toothed arc of a swing that
wipes in with a hard front and leaves by crumbling into square chips, toothed gears that flash up at every clank,
crooked scrap plates driven up out of the road, the jaws of a trap, cracked pavement with a saw-toothed rim on the
area's radius, welding sparks that fall fast, tumbling paint chips.
**Palette** (`palette.ts:5-13`): RUST `#f0692a` (the `Accent` of every mesh: the plate colour; most lights, sparks),
VERDIGRIS `#4fb891` (every third chip; in the mesh shader the patch colour is fixed at (0.070, 0.470, 0.290)),
WELD_WHITE `#fff1cf` (star flares, every fourth welding spark), SPARK_YELLOW `#ffc23a` (welding sparks, embers, the
kill's light), STEEL `#cfd6dc` (the kill's glints and embers). In the shaders: ink (0.012, 0.010, 0.016), hot edge
(1.0, 0.90, 0.72), hot seam (1.0, 0.66, 0.26) × 1.5, spark white (1.0, 0.92, 0.74). The team colour paints the teeth
of every arc, gear and jaw, the tip of every plate, every edge on the road that marks an area, one chip in three,
and the lights of hits and of the trap.
**Kit registration** (`magpieKit.ts:16-22`, `figureFx/magpie.ts:7`): accent `#f2873d` (the profile's), prep socket
`socket_hand_r` (DOLORES's knuckles), `replaces` empty. Cut-in: image `art/ui/gen/portraits/magpie.webp`, tag
`MAGPIE // SAY HELLO, DOLORES`, focus `50% 14%`, no accent given (the cut-in's default, `#ffb482`), no glyph of her
own (the default turning spinner).
**Shared layer that still draws for her** (`figureFx/magpie.ts`): shot bolt style 3 (a jagged sawtooth bolt),
length 1.65, width 0.40, wake length 1.6, wake half-width 0.14; muzzle offset (0, 0, 0) on `socket_hand_r`. Hand
trails, all style 5 (saw blade, teeth on one edge) on `socket_hand_r`, as duration / half-width / sweep / radius /
height / span° / side bias: ranged 0.30 / 0.34 / horizontal / 1.32 / 1.18 / 135 / −0.28; melee 0.34 / 0.40 /
horizontal / 1.55 / 1.12 / 160 / −0.15; line 0.28 / 0.22 / thrust / 1.40 / 1.18 / 100 / −0.20; cone 0.30 / 0.25 / fan /
1.72 / 1.15 / 155 / 0; circle 0.30 / 0.24 / slam / 1.42 / 1.30 / 145 / −0.16; target 0.24 / 0.20 / horizontal / 1.28 /
1.18 / 120 / −0.24; move 0.26 / 0.23 / dash / 1.32 / 1.05 / 80 / −0.14; self 0.34 / 0.22 / halo / 1.28 / 1.24 / 280 / 0.
Passive: charge scale 0.95, arc style 2, arc width 0.19, jitter 0.34. The profile's impact (`sawtooth`, scale 0.95,
life 0.22, with ring) and the respawn column also still draw. Her attack timing (`attackSync.ts`: fire marker 0.2 s,
melee hit marker 0.25 s, wind-up leads 0.2 and 0.25 s, trail lead 0.1 s) belongs to Figures and the shared trails.

## Notation
- Units: metres, seconds, radians, as in the code; the files convert (`CyberlaneCoords`).
- `O` = caster or shooter on the ground (`Origin`), `M` = muzzle (`At` of prep, releases and casts) with its height,
  `A` = aim point (`Aim`), `T` = contact point (`At` of hits) with its height `th`, `u` = aim unit vector,
  `n` = (u.y, −u.x) (her right, the side DOLORES is on), `yaw(u)` = atan2(u.x, u.y). `W` = `Windup`.
- Shape axes: X side (after `yaw(u)` it lies on `n`), Y up, Z forward (after `yaw(u)` it lies on `u`). Rotations:
  yaw about up, then pitch about the shape's X, then roll about the shape's Z (three.js order YXZ); spins in rad/s.
  With yaw 0 the shape's +Z is ground +y, the side the match camera stands on. `UP` = π/2.
- Scale is written (x, y, z), start → end, in shape axes, with the code's defaults already applied. Ease is the
  exponent of Fx.md 5.2; 2.2 unless stated.
- Mesh fields: `Mode` = the code's `p1`, `I` = `Intensity` = `p2`, `P1` = `p3`, `Extra` = (ex0, ex1, ex2, ex3).
  `Team` = the beat's team colour unless stated; `Accent` = RUST always.
- Directions of sparks and chips are written (ground x, up, ground y). `rand` = a new uniform number in [0, 1) at
  each mention. `seed()` = floor(97 rand), new for every mesh.
- `ScaledCount(n)` = max(2, round(n × budget)): never fewer than 2, also for a count of 1.
- "delay d": started with a birth time d after the beat (`FCyberlaneFxMesh.Delay`; sparks and lights through
  `Schedule`).
- `ss(a, b, x)` = GLSL smoothstep, also with a > b. `fill(d)` = 1 − ss(0, max(1.4 fwidth(d), 0.004), d).
- `open_figure` = 1 away from figures, 0 on a body or inside a team ring (Fx.md 5.4).

## Pools
Five pools, 78 instances (`magpieKit.ts:23-29`). Premultiplied alpha, two-sided, no depth write; all five sample
the shared noise; none is a ground-fade pool (the ground shader fades itself). Saw, gear, jaw and shard share one
shader text.

**Saw arc builder** (`geometries.ts:7-13, 34-80`), used by three pools. `crook(i, salt)` = fract(sin((i + 1) ×
12.9898 + salt × 78.233) × 43758.5453), salt 0 unless given. Options: span, teeth, inner, outer, taper, inward,
reach. closed = span ≥ 2π. bandNear = the band's radius the teeth stand on (outer; inner when inward); bandFar =
the other one; the teeth reach radius 1 (or `reach` when inward). A vertex at (u, r, v, lift) has angle a =
(u − 0.5) × span, position (r sin a, lift, r cos a), UV (u, v). No vertex is shared. For each tooth k of `teeth`,
with u0 = k/teeth, u1 = (k + 1)/teeth:
- The band in three steps, s = 0, 1, 2: ua = u0 + (u1 − u0) × s/3, ub = u0 + (u1 − u0) × (s + 1)/3; width shares wa =
  min(1, 4 ua + 0.08), wb = min(1, 4 ub + 0.08) when tapered and not closed, else 1. Quad: (ua, bandNear +
  (bandFar − bandNear) × wa, v 0), (ub, bandNear + (bandFar − bandNear) × wb, v 0), (ub, bandNear, v 0.72),
  (ua, bandNear, v 0.72); two triangles (first, second, third) and (first, third, fourth).
- The tooth, one triangle: depth = 0.62 + 0.38 crook(k); lean = 0.62 + 0.3 crook(k, 1); grow = min(1, 3 u0 + 0.25)
  when tapered and not closed, else 1; tip radius = bandNear + (reach − bandNear) × depth × grow. Corners:
  (u0 + 0.06 (u1 − u0), bandNear, v 0.72), (u1 − 0.06 (u1 − u0), bandNear, v 0.72), and the tip (u0 + lean × (u1 − u0),
  tip radius, v 1) lifted by 0.05 × (crook(k, 2) − 0.5).
UV.x runs along the sweep (tail 0, tip 1); UV.y is 0 at the edge opposite the teeth, 0.72 where the teeth begin,
1 at their tips.

### MagpieSaw: 14, order 8.7
Saw arc with span 1.15π, 13 teeth, inner 0.6, outer 0.84, tapered (the band narrows to a point at the tail).
### MagpieGear: 16, order 8.9
Saw arc with span 2π, 16 teeth, inner 0.72, outer 0.86 (a closed toothed ring).
### MagpieJaw: 6, order 8.6
Saw arc with span 0.94π, 7 teeth, inner 0.84, outer 1, inward, reach 0.5 (half a ring with long teeth inside).
### MagpieShard: 28, order 8.8
Shape (`geometries.ts:86-118`): a scrap plate standing along +Z from 0 to 1, as two crossed blades. Outline of one
blade as (across, along): (−0.5, 0), (0.42, 0), (0.5, 0.34), (0.3, 0.42), (0.36, 0.7), (0.12, 1), (−0.26, 0.52), a fan
from the first point (five triangles). First blade in the XZ plane: position (across, 0, along). Second blade in
the YZ plane with a skew: w = across + 0.18 × (along − 0.4), position (0, w, along). UV = (along, across + 0.5) on
both.

**Scrap shader** of these four (`scrapShader.ts:14-86`): u = UV.x, v = UV.y; `Mode` = seed; `P1` = variant: 0 swing,
1 ring, 2 plate. `chip(c)` = fract(sin(dot(c, (127.1, 311.7))) × 43758.5453).
- Chips: cell = floor((46 u, 6 v)) + seed (plate: floor((9 u, 5 v)) + seed); own = chip(cell).
- Presence, all hard steps: lead = step(u, 3.6 t + 0.04) for a swing (it wipes in from tail to tip in the first
  27 % of the life), else 1. leave = ss(0.42, 1, t). A chip stays while leave × (1.25 − 0.35 u for a swing, else
  1.25) ≤ own + 0.02; the tail goes first. Discard everything else.
- Body = RUST (`Accent`), or verdigris where Noise((1.7 u + 0.37 seed, 0.8 v + 0.11 seed)).r ≥ 0.60; then × (0.86 +
  0.28 × step(0.5, chip(cell + 7))).
- Plate: ink where v ≤ 0.10, v ≥ 0.90 or u ≤ 0.06, except on the tip; tip (u ≥ 0.74) = Team × 1.5, and hot edge ×
  1.6 from u ≥ 0.92. light = tip.
- Swing and ring: ink on the back rim (v ≤ 0.14) and on the seam (0.62 ≤ v < 0.72); teeth (v ≥ 0.72) = Team ×
  1.45, and hot edge × 1.7 from v ≥ 0.9. A swing's leading edge runs hot: where u ≥ 3.6 t − 0.05 and t ≤ 0.3, the
  body off the ink is hot edge × 1.8. light = max(tooth, front).
- Alpha = mix(mix(0.08, 0.3, light), 0.96, open_figure). Output colour × mix(1, I, light) × alpha. Over a body or
  a team ring the plate falls to 0.08 and the teeth to 0.3.

### MagpieGround: 14, order 6.45
Shape: a quad of 2 × 2 in the XZ plane, corners (±1, 0, ±1), UV.x = (x + 1)/2, UV.y = (1 − z)/2.
Shader (`groundShader.ts:11-186`): p = UV × 2 − 1 (so p.x = shape X, p.y = −shape Z), r = |p|, ang = atan2(p.y, p.x),
uAng = fract((ang + 2π)/2π). `Mode` = the mark's kind, `P1` = seed, Extra.xyz per kind, Extra.w = the mark's half
size in metres. Helpers: `hash(x)` = fract(sin(91.3458 x) × 47453.5453); `tri(x)` = 2|fract(x) − 0.5|; `saw(x)`: with
f = fract(x), f/0.78 below 0.78, else (1 − f)/0.22; `hexagon(q, R)` = max(0.8660254 |q.x| + 0.5 |q.y|, |q.y|) − R;
`glint(q, s)`: with g = |q|/s, fill(9 g.x g.y + max(g.x, g.y) − 1); `cracks(uAng, r, N, seed, w)`: k = uAng × N,
id = floor(k), bend = 0.5 × (hash(id + seed) − 0.5) + 0.2 × (tri(r × (3 + 3 hash(id + seed + 3)) + hash(id + seed + 7))
− 0.5), d = |fract(k) − 0.5 + 0.5 bend| × r × 2π/N, reach = 0.55 + 0.42 hash(id + seed + 11), result fill(d − w ×
(1.15 − r)) × step(r, reach).
Common: fade = min(1, 2.6 × (1 − t)); rise = 1 − (1 − min(1, 5 t))³; cool = ss(0.03, 0.4, t); thin = 1 / max(1,
0.6 × Extra.w) (lines keep their width however large the mark); grit = Noise(0.9 p + seed).r. Each kind fills four
layers: ink, seam, edge (team colour), spark.
- **0 crater**, discard r > 1.06: teeth = saw(22 uAng + 0.2 hash(floor(22 uAng) + seed)); depth = 0.07 thin; rimR =
  1 − depth × (1 − teeth); edge = fill(|r − rimR × rise| − 0.016 thin) + 0.6 fill(|r − (1 − 2 depth) × rise| − 0.006
  thin); mid = ss(0.26, 0.4, r); big = cracks(uAng, r / max(rise, 0.05), 9, seed, 0.03 thin); fine = cracks(…, 17,
  seed + 31, 0.016 thin) × step(0.45, r); seam = max(big, 0.8 fine) × mid; slab = step(0.62, hash(floor(9 uAng) +
  13 floor(3 r) + seed)); ink = max(seam, 0.34 slab × mid × step(r, 0.9)) × (0.55 + 0.45 grit); spark = exp(−(16 ×
  (r − 0.96 rise))²) × (1 − ss(0, 0.35, t)).
- **1 fissure**, along = UV.y, discard |p.x| > 1.02: front = min(1, 4.5 t); shown = step(1 − along, front + 0.02) (it
  runs out from the caster's end in the first 22 % of the life); zig = 0.55 × (tri(6 along + seed) − 0.5) + 0.18 ×
  (tri(15 along + 3 seed) − 0.5); core = fill(|p.x − zig| − 0.10 × (0.5 + grit)); branch = fill(|p.x − zig −
  sign(p.x − zig) × 0.5 tri(9 along + seed)| − 0.04) × step(0.5, hash(floor(9 along) + seed)); seam = ink =
  max(core, 0.7 branch) × shown; edge = fill(||p.x| − (0.94 + 0.05 saw(14 along))| − 0.03) × shown × ss(0, 0.06,
  along) × ss(1.0, 0.94, along) (two saw-toothed side edges on the line's width); spark = shown × exp(−(9 ×
  ((1 − along) − front))²) × core × (1 − t).
- **2 gouge**, halfA = max(0.2, Extra.x), c = atan2(p.x, −p.y), discard r > 1.06 or |c| > halfA + 0.05: inside =
  fill(|c| − halfA); sweep = min(1, 4 t); across = (c + halfA)/(2 halfA); shown = step(1 − across, sweep + 0.03)
  (from her right to her left in the first 25 %); rimR = 1 − 0.07 thin × (1 − saw(15 across)); edge = (fill(|r −
  rimR| − 0.016 thin) + fill(||c| − halfA| × max(r, 0.12) − 0.012 thin) × step(0.1, r) × step(r, 0.96)) × inside ×
  shown; lane = 6 r + 0.8 × (hash(floor(5 across) + seed) − 0.5); seam = ink = fill(|fract(lane) − 0.5| − 0.09 thin) ×
  step(0.5, hash(floor(lane) + 7 floor(5 across) + seed)) × step(0.22, r) × step(r, 0.9) × inside × shown; spark =
  0.7 × shown × exp(−(10 × (1 − across − sweep))²) × inside × step(0.2, r) × (1 − t).
- **3 gear clock**, discard r > 1.04: progress = Extra.x, lock = Extra.y, enemy = Extra.z > 0.5; turn = Time ×
  (0.10 + 0.5 lock); cw = fract((atan2(p.x, −p.y) + 2π)/2π); 16 teeth: id = floor(16 cw), tooth = 1 where 0.2 ≤
  fract(16 cw) ≤ 0.8; body = fill(|r − 0.74| − 0.05); cog = fill(|r − 0.86| − 0.07) × tooth; lit = step(id/16,
  progress − 0.001); edge = max(cog, 0.55 body) × lit; ink = 0.6 × max(cog, body) × (1 − lit); seam = fill(|r − 0.74|
  − 0.012) × (1 − lit), then max with the nut fill(|hexagon(rot(p, 4 turn), 0.42 − 0.1 lock)| − 0.02), rot(p, a) =
  (p.x cos a − p.y sin a, p.x sin a + p.y cos a); spark = 0.6 cog × lit × lock + fill(|r − mix(0.7, 0.3, lock²)| −
  0.03) × lock; for an enemy, edge = max(edge, fill(|r − mix(1.0, 0.9, fract(2 Time))| − 0.03) × step(0.5,
  tri(8 cw))).
- **4 nut**, discard r > 1.04: stamp = 1 − (1 − min(1, 7 t))³; q = p / max(stamp, 0.05); nut = fill(|hexagon(q,
  0.5)| − 0.05) + fill(||q| − 0.26| − 0.03); tooth = 1 where 0.25 ≤ fract(12 uAng) ≤ 0.75; ring = fill(||q| − 0.88| −
  0.05) × tooth + fill(||q| − 0.8| − 0.02); seam = max(nut, 0.9 ring); ink = 0.5 seam; spark = (glint(p − (0.42,
  0.5), 0.22) + glint(p − (−0.55, 0.2), 0.16) × (0.6 + 0.4 sin(9 Time)) + glint(p − (0.1, −0.62), 0.18)) × step(0.15,
  t) × (1 − t) + nut × (1 − ss(0, 0.25, t)).
- **5 wreck**, discard r > 1.06: apart = 1 − (1 − min(1, 2.2 t))²; id = floor(10 uAng); drift = 0.62 + apart ×
  (0.1 + 0.28 hash(id + seed)); piece = 1 where 0.12 ≤ fract(10 uAng) ≤ 0.78 − 0.3 hash(id + seed + 5); body =
  fill(|r − drift| − 0.07) × piece; lying = ss(0.34, 0.5, r); seam = 0.8 × cracks(uAng, r, 11, seed, 0.022 thin) ×
  lying; ink = max(body, seam) × lying; edge = 0.7 × fill(|r − drift − 0.07| − 0.012) × piece × lying; spark = 0.5 ×
  body × lying × (1 − ss(0, 0.2, t)).
- **6 warn**, discard r > 1.14: close = mix(1.22, 1.0, min(1, 1.25 t)); tooth = saw(14 uAng − 1.2 Time); inner =
  close − 0.13 tooth; edge = step(inner, r) × step(r, close) × (0.5 + 0.5 step(0.35, tooth)) + fill(|r − close| −
  0.012); fade = min(1, 6 t) × min(1, 8 × (1 − t)) in place of the common fade.
Compose: hot = mix((1.0, 0.66, 0.26) × 1.5, 0.6 × Accent, cool). Alpha = max(0.78 ink, 0.7 × clamp(seam)); colour =
mix(black, hot × I, clamp(seam × (1 − 0.85 cool))) (a seam runs hot while young and cools to ink); colour =
mix(colour, Team × 1.4 × I, clamp(edge)); alpha = max(alpha, 0.9 clamp(edge)); colour += spark white × 1.6 spark × I;
alpha = max(alpha, 0.6 clamp(spark)); alpha × fade; discard below 0.01. k = mix(0.12, 1, open_figure). Output
colour × alpha × k, alpha × k. Factor over figures and rings: 0.12. The middle of every kind stays open.

## Files
| File | Beats or functions | Reference |
|---|---|---|
| `MagpieKit.cpp` | registers the kit; the mote interval of the Uplink | `magpieKit.ts:1-66`, `reactionFx.ts:77-79` |
| `MagpiePools.cpp` | `magpie:saw`, `magpie:gear`, `magpie:jaw`, `magpie:shard`, `magpie:ground` (written MagpieSaw, MagpieGear, MagpieJaw, MagpieShard, MagpieGround in this sheet) and `Shaders/Magpie/{Saw,Gear,Jaw,Shard,Ground}.ush`; gear, jaw and shard have the shader text of saw (one `SCRAP_FRAG` for the four in the browser, `magpieKit.ts:24-27`), so their three files include the file of saw and return its function (`Fx.md` 5.3) | `magpieKit.ts:23-29`, `geometries.ts:1-130`, `scrapShader.ts:1-86`, `groundShader.ts:1-186`, `palette.ts:16-55` |
| `MagpieScrap.cpp` (+ `MagpieScrap.h`) | helpers `Swing`, `GearFlash`, `Mark`, `Plate`, `WeldSparks`, `Chips`, `WeldGlare`, colours | `scrap.ts:1-143`, `castFx.ts:10-24`, `palette.ts:5-13` |
| `MagpieBasicAttack.cpp` | `magpie.basicPrep`, `magpie.basicWindup`, `magpie.basicRangedRelease`, `magpie.basicMeleeRelease`, `magpie.basicHit` | `basicAttackFx.ts:1-100` |
| `MagpieCast.cpp` | `magpie.castLineAnticipation`, `magpie.castLineRelease`, `magpie.projectile`, `magpie.castConeAnticipation`, `magpie.castConeRelease`, `magpie.castCircleAnticipation`, `magpie.castCircleRelease` (slam), `magpie.castTargetAnticipation`, `magpie.castTargetRelease` (trap) | `castFx.ts:26-163` |
| `MagpieMove.cpp` (+ `MagpieMove.h`) | `magpie.castMoveAnticipation`, `magpie.castMoveRelease`, `magpie.dash`, `magpie.castSelfAnticipation`, `magpie.castSelfRelease` (roar); the header declares the two roar recipes `CyberlaneMagpieRoarAnticipation`, `CyberlaneMagpieRoarRelease` | `moveFx.ts:1-75` |
| `MagpieReactions.cpp` | `magpie.programHit`, `magpie.takeHit`, `magpie.kill`, `magpie.death`, `magpie.respawn`, `magpie.uplinkChannel`, `magpie.uplinkStart`, `magpie.uplinkBreak`, `magpie.uplinkDepart`, `magpie.uplinkArrive` | `reactionFx.ts:1-123` |

Not answered: `basicShot`, `figure`.
**Ultimate** (`magpieKit.ts:35-53`): a cast with `bUltimate` plays the roar (ultimate = true) **and then the beat of
its own shape**: the two branches are separate `if`s. A self cast plays the roar alone. `MagpieMove.h` declares the
two roar functions; every other cast beat of the kit starts with `if (Beat.bUltimate) play the roar with
ultimate = true;` and goes on with its own recipe.

## MagpieKit.cpp
Registers accent `#f2873d`, prep socket `socket_hand_r`, an empty `Replaces`, the cut-in of the first paragraph.
Uplink mote interval (`reactionFx.ts:77-79`): 0.34 − 0.2 × progress − 0.08 × anticipation seconds.

## MagpieScrap.cpp
Road height `ROAD` = 0.095 (`scrap.ts:29`).
### Swing(life, at, h, team, {yaw, pitch, roll, dir, radius r, carry, hdr = 1.3}): `scrap.ts:50-68`
MagpieSaw: scale (0.94 r × dir, r, 0.94 r) → (1.04 r × dir, r, 1.04 r), yaw, pitch, roll as given. An arc lying
nearly flat (|roll| < 0.6) keeps turning about the vertical: yaw spin = dir × carry / life. A standing arc turns
within its plane: pitch spin = −dir × carry / life. `Mode` = seed(), I = hdr, `P1` 0, ease 3. dir −1 mirrors the
sweep. With roll π/2 and pitch −π/2 the arc stands over her; with roll 0 it lies flat.
### GearFlash(life, at, h, team, r0, r1, yaw = 0, pitch = 0, spin = 3): `scrap.ts:71-88`
MagpieGear: scale r0 on all axes → r1 on all axes, yaw, pitch; yaw spin = spin only when pitch = 0 (a gear lying
flat); a standing gear only grows and its spin value is not used. `Mode` = seed(), I 1.35, `P1` 1, ease 3.2.
### Mark(life, at, team, kind, halfX, halfZ, yaw = 0, e0 = 0, e1 = 0, e2 = 0, tag = 0): `scrap.ts:91-106`
MagpieGround at h 0.095: scale (halfX, 1, halfZ), yaw, `Mode` = kind, I 1.15, `P1` = seed(), Extra (e0, e1, e2,
max(halfX, halfZ)). Kinds: crater 0, fissure 1, gouge 2, gear clock 3, nut 4, wreck 5, warn 6.
### Plate(life, at, team, yaw, height, width, lean): `castFx.ts:11-24`
MagpieShard at h 0.02: scale (width, width, 0.25 height) → (width, width, height), pitch −π/2 + lean (it stands up
and leans `lean` toward the yaw), yaw, `Mode` = seed(), I 1.3, `P1` 2, ease 5 (driven up out of the road).
### WeldSparks(at, h, direction (dx, dh, dy), count, speed, spread = 0.7): `scrap.ts:109-122`
For i in 0 … ScaledCount(count) − 1: direction = (dx + 2 spread × (rand − 0.5), dh + 1.4 spread × (rand − 0.2), dy +
2 spread × (rand − 0.5)) normalised, speed × (0.45 + 0.8 rand); Streak, colour WELD_WHITE if i mod 4 = 0, else RUST if
i mod 3 = 0, else SPARK_YELLOW, size 0.05 + 0.05 rand, life 0.3 + 0.35 rand, hdr 2.3; gravity 15, drag 1.4, stretch
4 + 3 rand.
### Chips(at, h, direction, count, speed, team, spread = 0.9): `scrap.ts:125-137`
For i in 0 … ScaledCount(count) − 1: direction = (dx + 2 spread × (rand − 0.5), dh + spread × rand, dy + 2 spread ×
(rand − 0.5)) normalised, speed × (0.4 + 0.8 rand); Diamond, colour Team if i mod 3 = 0, RUST if 1, VERDIGRIS if 2,
size 0.1 + 0.09 rand, life 0.4 + 0.3 rand, hdr 1.5; gravity 11, drag 1.6.
### WeldGlare(at, h, size, life = 0.12): `scrap.ts:140-143`
StarFlare WELD_WHITE, size, life, hdr 2.4, and L(RUST, 2.2 + size, 1.2 + 0.6 size, life + 0.2, 0.012, 3) at the
same point.

## MagpieBasicAttack.cpp
Helpers of `MagpieScrap.h` in this section's recipes (written there by name, the arguments after it): `Swing(…)`, `GearFlash(…)`, `Mark(…)`, `WeldSparks(…)`, `Chips(…)`, `WeldGlare(…)`.
### basicPrep: `basicAttackFx.ts:13-19`
p = clamp(Progress, 0, 1). Every frame:
- With a chance of 0.55: StarFlare at M, SPARK_YELLOW, size 0.22 + 0.2 p × rand, life 0.05, hdr 2.0.
- With a chance of 0.3: WeldSparks at M, direction (0, −0.2, 0), count 1, speed 2.5, spread 0.5.
- HL(RUST, 2.0, 0.5 + 0.5 p, 0.08) at M, tag 2000 + unit, priority 1.

### basicWindup: `basicAttackFx.ts:50-53`
Melee only (ranged: nothing). lead = `Until` − `Now`. Push the shooter, written out from `pushPeakingIn(lead, 0.3)`:
rise = max(0.02, lead); life = rise + 0.3; attack = rise / (rise + 0.3); direction u, slide 0.34, tilt 0.2.

### basicRangedRelease: `basicAttackFx.ts:26-47`
step = Combo mod 3; finisher = step 2; S = O + 0.42n.
- Push the shooter: direction u (the throw pulls her after it), slide 0.08 (finisher 0.14), tilt 0.08 (finisher
  0.14), life 0.3, attack 0.3.
- Step 0, the overhand heave: Swing life 0.42 at S, h 1.0: yaw(u), pitch −UP + 0.25, roll UP − 0.14, dir −1, radius
  1.28, carry 0.5, hdr 1.4.
- Step 1, the underhand sling: Swing life 0.4 at O + 0.2n, h 0.8: yaw(u) + 0.5, pitch 0, roll 0.22, dir −1, radius
  1.35, carry 0.6.
- Step 2, the crooked hook: Swing life 0.48 at O, h 1.2: yaw(u) + 0.25, pitch 0, roll −0.36, dir −1, radius 1.6,
  carry 0.7, hdr 1.45; and Swing delay 0.04, life 0.36 at O, h 1.05: yaw(u) − 0.4, pitch 0, roll 0.3, dir +1, radius
  1.0, carry 0.5.
- GearFlash life 0.22 at M: 0.22 → 0.52 (finisher 0.7), yaw(u), pitch UP (across the line of fire).
- WeldGlare at M, size 0.55 (finisher 0.75).
- WeldSparks at M, direction (u.x, 0.35, u.y), count 9 (finisher 14), speed 7.5 (finisher 9), spread 0.55.
- Chips at S, h 1.5, direction (−0.4 u.x, 0.6, −0.4 u.y), count 3 (finisher 5), speed 3.5, Team.

### basicMeleeRelease: `basicAttackFx.ts:59-74`
hook = Combo mod 2 = 1; C = O + 0.5u + 0.22n.
- If not `bStepped`: push the shooter, direction u, slide 0.14, tilt 0.12, life 0.28, attack 0.2.
- First hit, the uppercut: Swing life 0.42 at C, h 0.95: yaw(u), pitch −0.95, roll UP + 0.2, dir +1, radius 1.2,
  carry 0.7, hdr 1.4; and WeldSparks at O + 0.15n, h 0.1, direction (−u.x, 0.5, −u.y), count 5, speed 4, spread 0.6.
- Second hit, the hook: Swing life 0.4 at O + 0.2u, h 1.2: yaw(u) − 0.15, pitch 0, roll 0.2, dir −1, radius 1.6,
  carry 0.8, hdr 1.4.
- L(RUST, 2.6, 1.3, 0.34, 0.015, 3) at C, h 1.2.

### basicHit: `basicAttackFx.ts:80-100`
heavy = bMelee or Combo mod 3 = 2 (computed here); k = 1 (heavy 1.2); P = T − 0.34u.
- GearFlash life 0.24 (heavy 0.3) at P, th: 0.3 k → 0.8 k (melee 0.95 k), yaw(u), pitch 0.36π.
- WeldGlare at P, th, size 0.75 k (melee 0.95 k), life 0.1 (heavy 0.13).
- WeldSparks at P, th, direction (u.x, 0.4 (melee 0.9), u.y), count 10 (heavy 16), speed 8 (heavy 10), spread 0.6.
- Chips at T, th, direction (u.x, 0.5, u.y), count 4 (heavy 7), speed 4.5 (heavy 6), Team.
- Heavy: Mark life 1.1 at T: crater, half 0.95 × 0.95, yaw 2π rand. Embers at T, radius 0.7, with RUST as team
  colour and SPARK_YELLOW as accent, ScaledCount(4), life 0.7, base height 0.2.
- L(Team, 2.6 (heavy 3.0), 1.4 (heavy 1.8), 0.3, 0.012, 4) at P, th.
- Push the target: direction u, slide 0.12 (heavy 0.24), lift 0.16 for melee else 0, tilt 0.1 (heavy 0.2), life
  0.22 (heavy 0.32), attack 0.2. Hit-stop 28 ms (heavy 50 ms).

## MagpieCast.cpp
Helpers of `MagpieScrap.h` in this section's recipes (written there by name, the arguments after it): `Swing(…)`, `GearFlash(…)`, `Mark(…)`, `Plate(…)`, `WeldSparks(…)`, `Chips(…)`, `WeldGlare(…)`.
**The roar first** (`MagpieMove.h`). Each of the four anticipation handlers starts with
`if (Beat.bUltimate) CyberlaneMagpieRoarAnticipation(Fx, Beat);` and each of the four release handlers with
`if (Beat.bUltimate) CyberlaneMagpieRoarRelease(Fx, Beat);`, and then goes on with its own recipe (no return:
her ultimate draws both). `magpie.projectile` has no such line.
### castLineAnticipation: `castFx.ts:27-33`
- GearFlash life W + 0.1 at O, h 0.115: 1.25 → 0.9, yaw(u), flat, spin −7.
- WeldGlare at M, size 0.5, life W. WeldSparks at M, direction (−0.3 u.x, 0.2, −0.3 u.y), count 5, speed 3, spread
  0.8.
- Push the caster (the squat): direction −u, slide 0.1, tilt −0.08, life W + 0.05, attack 0.7.

### castLineRelease: `castFx.ts:36-54`
len = max(2, Length); half = max(0.35, Width / 2).
- Push the caster: direction u, slide 0.16, tilt 0.14, life 0.3, attack 0.2. Kick (u, 4.5 px, 110 ms).
- Mark life 1.2 at O + 0.5 len × u: fissure, halfX = half, halfZ = len / 2, yaw(u).
- Plates: N = max(4, round(len / 1.3)); for i in 0 … N − 1: k = (i + 0.6)/N; side = +1 for even i, −1 for odd;
  Plate delay 0.2 k, life 0.55 at O + len × k × u + 0.75 half × side × n: yaw(u) + 0.5 side, height 0.9 + 0.7 rand,
  width 0.5, lean 0.22 side.
- GearFlash life 0.26 at M: 0.3 → 0.9, yaw(u), pitch UP. WeldGlare at M, size 0.9. WeldSparks at M, direction
  (u.x, 0.3, u.y), count 16, speed 11, spread 0.45.
- Chips delay 0.06 at O + 0.4 len × u, h 0.3, direction (0.4 u.x, 1, 0.4 u.y), count 8, speed 5, Team.

### projectile: `castFx.ts:57-73`
Head = `At`, h its height.
- MagpieGear tag 3000 + id, life 0.09 at the head (held each frame): scale 0.62 on all axes, yaw(u), roll π/2,
  pitch = −22 × Now (set each frame: the blade stands in its line of flight and rolls forward), `Mode` 3 (a fixed
  seed), I 1.4, `P1` 1.
- HL(RUST, 2.4, 1.1, 0.09) at the head, tag 3000 + id, priority 2.
- On `bShed`: WeldSparks at the head, h − 0.2, direction (−0.6 u.x, −0.1, −0.6 u.y), count 2, speed 3.5, spread 0.5.

### castConeAnticipation: `castFx.ts:76-79`
- WeldGlare at M, size 0.45, life W.
- Push the caster: direction n, slide 0.08, tilt 0.1, life W + 0.05, attack 0.7.
Nothing is drawn on the road (see Unsettled).

### castConeRelease: `castFx.ts:82-100`
R = max(1.5, Radius); halfA = max(20, AngleDegrees) × π / 360.
- Push the caster: direction u − 0.5n, slide 0.18, tilt 0.16, life 0.34, attack 0.25. Kick (−n, 4.5 px, 120 ms).
- Mark life 1.1 at O: gouge, half R × R, yaw(u), e0 = halfA.
- Swing life 0.42 at O, h 0.8: yaw(u), pitch 0, roll 0.14, dir −1, radius 1.7, carry 0.5, hdr 1.45 (DOLORES's own
  reach; the gouges carry the sweep out to the cone's edge).
- Six throws from her right to her left, i = 0 … 5: a = yaw(u) + halfA − 2 halfA × (i + 0.5)/6, d = (sin a, cos a),
  delay 0.018 i: Chips at O + 0.55 R × d, h 0.5, direction (d.x, 0.5, d.y), count 3, speed 7, Team, spread 0.4;
  WeldSparks at O + 0.8 R × d, h 0.15, direction (d.x, 0.7, d.y), count 3, speed 5, spread 0.5.
- L(RUST, 0.9 R, 1.6, 0.4, 0.015, 4) at O + 0.5 R × u, h 0.8.

### castCircleAnticipation (slam): `castFx.ts:103-108`
R = max(0.8, Radius).
- Mark life W + 0.08 at A: warn, half 1.22 R × 1.22 R.
- WeldGlare at M raised by 0.5, size 0.6, life W.
- Push the caster: direction −u, lift 0.12, tilt 0.08, life W + 0.04, attack 0.8.

### castCircleRelease (slam): `castFx.ts:111-131`
R as above.
- Push the caster: direction u, slide 0.2, tilt 0.24, life 0.36, attack 0.15. Kick ((0, 1), 7 px, 140 ms).
- Mark life 1.5 at A: crater, half R × R, yaw 2π rand.
- GearFlash life 0.34 at A, h 0.125: 0.3 R → 1.12 R, flat, spin 2.5.
- Nine plates, i = 0 … 8: a = i/9 × 2π + 0.3; back = 0.5 − 0.5 cos a; height = (0.5 + 1.5 back) × (0.8 + 0.4 rand);
  Plate delay 0.006 i, life 0.6 at A + 0.98 R × (sin a, cos a): yaw a, height, width 0.55, lean 0.35. Plates on the
  far side from the camera stand tall, those in front stay low.
- WeldGlare at A, h 0.4, size 1.2, life 0.14. WeldSparks at A, h 0.2, direction (0, 1.6, 0), count 20, speed 8.5,
  spread 1.2. Chips at A, h 0.3, direction (0, 1.4, 0), count 10, speed 6.5, Team, spread 1.3.
- Embers delay 0.15 at A, radius 0.9 R, RUST and SPARK_YELLOW, ScaledCount(8), life 1.0, base height 0.2.
- L(RUST, 1.3 R + 1.5, 2.2, 0.5, 0.012, 5) at A, h 1.0. L(Team, R + 1, 1.2, 0.7, 0.03, 3) at A, h 0.6.

### Jaw (helper of this file; life, at, team, yaw, r0, r1, ease): `castFx.ts:133-146`
MagpieJaw at h 0.135: scale (r0, 1, r0) → (r1, 1, r1), yaw, `Mode` = seed(), I 1.4, `P1` 1, ease as given.

### castTargetAnticipation (trap): `castFx.ts:149-152`
- Two jaws, life W + 0.03 at A, yaw(u) + π/2 and yaw(u) + 3π/2: 1.75 → 1.5, ease 1.5 (the trap lies open, one jaw
  before the aim point and one behind).
- WeldGlare at M, size 0.4, life W.

### castTargetRelease (trap): `castFx.ts:155-163`
- Push the caster: direction n, slide 0.06, tilt 0.14, life 0.3, attack 0.2. No kick.
- Two jaws, life 0.5 at A, the same two yaws: 1.5 → 0.82, ease 9 (they snap shut).
- All with delay 0.05: GearFlash life 0.26 at A, h 1.1: 0.3 → 0.95, yaw(u), pitch 0.36π. WeldGlare at A, h 0.9,
  size 0.9, life 0.12. WeldSparks at A, h 0.3, direction (0, 1.4, 0), count 12, speed 7, spread 1.1. Chips at A,
  h 0.4, direction (0, 1.2, 0), count 6, speed 5, Team, spread 1.2. L(Team, 2.8, 1.7, 0.36, 0.012, 4) at A, h 0.8.

## MagpieMove.cpp
Helpers of `MagpieScrap.h` in this section's recipes (written there by name, the arguments after it): `Swing(…)`, `GearFlash(…)`, `Mark(…)`, `WeldSparks(…)`, `Chips(…)`, `WeldGlare(…)`.
**Declarations (`MagpieMove.h`).** The two roar recipes of this section ("castSelfAnticipation",
"castSelfRelease") as functions, for `MagpieCast.cpp` and this file's own handlers; "ultimate" in a recipe is
`Beat.bUltimate` (`magpieKit.ts:37, 48` pass the cast's flag). They read `Origin` (O), `Windup` (W), `Radius`,
`Team` and `Source` of the beat.
```cpp
#pragma once
#include "CyberlaneFxRuntime.h"

/** The recipe "castSelfAnticipation" (roar) of fx/magpie.md for this cast: the self values, or the ultimate's if Beat.bUltimate. */
void CyberlaneMagpieRoarAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
/** The recipe "castSelfRelease" (roar) of fx/magpie.md for this cast, likewise. */
void CyberlaneMagpieRoarRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
```
`magpie.castSelfAnticipation` and `magpie.castSelfRelease` are these two functions, registered as they are.
`magpie.castMoveAnticipation` and `magpie.castMoveRelease` start with the same line as the handlers of
`MagpieCast.cpp` (the roar, if `Beat.bUltimate`) and then play their own recipes below; `magpie.dash` has no
such line.

### castMoveAnticipation: `moveFx.ts:12-21`
D = `DashLength`.
- Push the caster, starting at Now + W: direction u, tilt 0.34, life 0.4, attack 0.2. Kick (u, 4 px, 110 ms).
- GearFlash life W + 0.3 at O − 0.5u, h 0.9: 0.5 → 1.15, yaw(u), pitch UP.
- Ghost of the caster, colours Team and RUST, life W + 0.34, hdr 1.4.
- Mark delay W, life 0.9 at O + 0.5 D × u: fissure, halfX 0.34, halfZ D / 2, yaw(u).
- WeldSparks at O, h 0.1, direction (−u.x, 0.6, −u.y), count 8, speed 6, spread 0.6.
- L(RUST, 2.4, 1.4, W + 0.3, 0.015, 3) at O, h 0.9.

### castMoveRelease: `moveFx.ts:24-27`
WeldGlare at O, h 0.5, size 0.6. Chips at O, h 0.4, direction (−u.x, 0.6, −u.y), count 6, speed 5, Team.

### dash: `moveFx.ts:30-35`
- HL(RUST, 2.6, 1.2, 0.1) at `At`, h 0.5, tag 4000 + unit, priority 2, every frame.
- On `bEmit`: WeldSparks at At − 0.3u, h 0.08, direction (−u.x, 0.5, −u.y), count 3, speed 6, spread 0.5. Swing life
  0.2 at At, h 1.15: yaw(u), pitch −0.2, roll UP − 0.5, dir −1, radius 0.95, carry 0.2.

### castSelfAnticipation (roar; self cast, and first part of every ultimate): `moveFx.ts:38-43`
k = 1 (ultimate 1.25).
- GearFlash life W + 0.06 at O, h 0.115: 1.7 k → 0.95 k, flat, spin 7 (ultimate 10) (a gear tightens under her).
- Push the caster: direction (0, 1), tilt 0.1, life W + 0.04, attack 0.8.
- L(RUST, 2.4 k, 1.0, W + 0.1, 0.8 W, 2) at O, h 0.6.

### castSelfRelease (roar; self cast, and first part of every ultimate): `moveFx.ts:49-75`
k = 1 (ultimate 1.2).
- Push the caster: direction (0, 1), lift 0.2 (ultimate 0.3), life 0.4, attack 0.3. Kick ((0, 1), 4.5 px, 120 ms;
  ultimate 8 px, 170 ms).
- The V, facing the camera, for side = +1 and −1: Swing life 0.46 (ultimate 0.6) at (O.x + 0.25 side, O.y), h 0.9:
  yaw = side × π/2, pitch −0.95, roll UP, dir +1, radius 1.15 k, carry 0.5, hdr 1.4 (ultimate 1.6).
- GearFlash life 0.4 at O, h 0.3: 0.6 k → 1.7 k, flat, spin 4.
- WeldGlare at O, h 1.9, size 0.9 k, life 0.14. WeldSparks at O, h 1.2, direction (0, 1.8, 0), count 14 (ultimate
  26), speed 7.5 (ultimate 10), spread 1.1. Chips at O, h 0.6, direction (0, 1.5, 0), count 6 (ultimate 12), speed 6,
  Team, spread 1.3.
- L(RUST, 3.2 k, 1.6 (ultimate 2.4), 0.5, 0.012, 5) at O, h 1.2.
- Ultimate only, R = max(2.4, Radius): Mark life 1.8 at O: crater, half R × R, yaw 2π rand. Embers delay 0.2 at O,
  radius 0.8 R, RUST and SPARK_YELLOW, ScaledCount(12), life 1.2, base height 0.2. L(Team, R + 2, 1.6, 0.9, 0.04, 4)
  at O, h 0.8.

## MagpieReactions.cpp
Helpers of `MagpieScrap.h` in this section's recipes (written there by name, the arguments after it): `GearFlash(…)`, `Mark(…)`, `Plate(…)`, `WeldSparks(…)`, `Chips(…)`, `WeldGlare(…)`.
### programHit: `reactionFx.ts:13-24`
heavy = ultimate or `Shape` is circle; k = 1 (heavy 1.25); P = T − 0.3u. No light of its own beyond the glare.
- GearFlash life 0.28 at P, th: 0.3 k → 0.9 k, yaw(u), pitch 0.36π. WeldGlare at P, th, size 0.8 k.
- WeldSparks at T, th, direction (u.x, 0.7, u.y), count 9 (heavy 14), speed 8.5, spread 0.7. Chips at T, th,
  direction (u.x, 0.6, u.y), count 4 (heavy 6), speed 5, Team.
- Ultimate: Mark life 1.0 at T: crater, half 0.9 × 0.9, yaw 2π rand.
- Push the target: direction u, slide 0.14 (heavy 0.24), lift 0 (heavy 0.12), tilt 0.12 (heavy 0.2), life 0.3,
  attack 0.2. Hit-stop 40 ms (heavy 55 ms).

### takeHit: `reactionFx.ts:27-36`
u = the hit's direction; Q = At − 0.75u; sh = the contact height. Colours of the gear's teeth and of the light are
the attacker's (`Team`).
- Push her: direction u, slide 0.09 (heavy 0.16), life 0.26, attack 0.2.
- GearFlash life 0.22 at Q, sh: 0.25 → 0.6 (heavy 0.8), yaw(u), pitch UP.
- StarFlare at Q, sh, WELD_WHITE, size 0.5 (heavy 0.7), life 0.09, hdr 2.2.
- For side = +1 and −1: WeldSparks at Q, sh, direction (side × n.x − 0.3 u.x, 0.5, side × n.y − 0.3 u.y), count 3
  (heavy 5), speed 7, spread 0.35 (the sparks glance off to both sides).
- L(Team, 2.0, 1.0 (heavy 1.3), 0.26, 0.012, 3) at Q, sh.

### kill: `reactionFx.ts:39-48`
V = `At`.
- Mark life 1.9 at V: nut, half 1.6 × 1.6, yaw 0.3. GearFlash life 0.4 at V, h 0.3: 0.5 → 1.9, flat, spin 3.
- Five glints, i = 0 … 4, a = i/5 × 2π + 0.4: StarFlare delay 0.12 + 0.09 i at (V.x + 0.7 cos a, V.y + 0.5 sin a),
  h 0.7 + 0.28 i, STEEL for even i and SPARK_YELLOW for odd, size 0.5, life 0.22, hdr 2.4.
- Embers delay 0.1 at V, radius 1.0, with SPARK_YELLOW as team colour and STEEL as accent, ScaledCount(8), life 1.1,
  base height 0.3. L(SPARK_YELLOW, 3.0, 1.6, 0.6, 0.02, 4) at V, h 0.8.

### death: `reactionFx.ts:51-65`
S = `At`.
- Mark life 2.4 at S: wreck, half 2.1 × 2.1, yaw 2π rand.
- Four fits, i = 0 … 3, each with delay 0.16 i + 0.05 rand and a = 2π rand: WeldGlare at (S.x + 0.4 cos a, S.y +
  0.4 sin a), h 0.5 + 0.5 rand, size 0.5, life 0.07; WeldSparks at S, h 0.6, direction (cos a, 1.2, sin a), count 6,
  speed 6, spread 0.9.
- Five plates, i = 0 … 4, a = i/5 × 2π + 0.7: Plate delay 0.05 + 0.03 i, life 0.9 at S + 1.35 × (sin a, cos a): yaw a,
  height 0.45 + 0.35 rand, width 0.4, lean 0.7.
- Chips at S, h 0.7, direction (0, 1.2, 0), count 12, speed 5.5, Team, spread 1.4. L(RUST, 3.2, 1.8, 0.7, 0.015, 4)
  at S, h 0.8.

### uplinkArrive and respawn (the same recipe): `reactionFx.ts:68-75, 106-108`, `magpieKit.ts:65`
X = `At`. Mark life 1.3 at X: crater, half 1.5 × 1.5, yaw 2π rand. GearFlash life 0.36 at X, h 0.25: 0.5 → 1.8,
flat, spin 4. WeldGlare at X, h 0.4, size 1.0, life 0.13. WeldSparks at X, h 0.2, direction (0, 1.5, 0), count 16,
speed 8, spread 1.2. Chips at X, h 0.3, direction (0, 1.3, 0), count 7, speed 5.5, Team, spread 1.3.
L(RUST, 3.0, 1.7, 0.45, 0.012, 4) at X, h 0.7.

### uplinkChannel: `reactionFx.ts:85-104`
p = `Progress`, ant = `Anticipation`, e = 1 for an enemy's channel, else 0. X = `At`.
- MagpieGround tag 5000 + unit, life 0.12 at X, h 0.095 (held each frame, so its age stays near 0): scale
  (1.7, 1, 1.7), `Mode` 3 (gear clock), I 1.1 + 0.3 ant, `P1` 0, Extra (p, ant, e, 0). Sixteen teeth light up
  clockwise with the progress: the count a player reads.
- The mast = the socket `socket_hand_r` of the channelling unit (DOLORES's fist); while the socket does not
  answer, the point X at h 1.9. HL(RUST, 2.4, 0.6 + 0.8 p + 0.6 ant, 0.1) at the mast, tag 5000 + unit, priority 2.
- On `bMote`: StarFlare at the mast raised by 0.1, SPARK_YELLOW, size 0.3 + 0.4 ant, life 0.07, hdr 2.2.
  WeldSparks at the mast, direction (0, 0.6 + ant, 0), count 2 + round(3 ant), speed 4 + 3 ant, spread 0.9.

### uplinkDepart: `reactionFx.ts:109-116`
- Six plates, i = 0 … 5, a = i/6 × 2π: Plate delay 0.01 i, life 0.5 at X + 1.2 × (sin a, cos a): yaw a, height 0.9,
  width 0.45, lean 0.25.
- GearFlash life 0.5 at X, h 0.2: 1.6 → 0.4, flat, spin 12 (a gear left spinning down). WeldGlare at X, h 1.4, size
  1.2, life 0.14. WeldSparks at X, h 1.0, direction (0, 3, 0), count 22, speed 12, spread 0.5 (one long column).

### uplinkBreak and uplinkStart (the same recipe, see Unsettled): `reactionFx.ts:117-122`
Mark life 0.9 at X: wreck, half 1.7 × 1.7, yaw 2π rand. Chips at X, h 0.4, direction (0, 1, 0), count 6, speed 4,
Team, spread 1.3.

## Fixed and free
- `MagpiePools.cpp`: the five shapes with their fixed unevenness (`crook`), counts and orders, the flat bands with
  hard steps (no soft edge inside a piece), the wipe from tail to tip and the crumbling into square chips, every
  radius and width of the road marks, team colour on teeth, tips and area edges, the open middle, and the factors
  over figures must match. Free: light on the plates from the runtime's lights, a hotter glow on the leading edge
  and the young seams, depth fade of the marks against the road.
- `MagpieScrap.cpp`: the parameter mapping, spark and chip colours in turn, sizes, lives, gravity 15 and 11 must
  match. Free: more sparks and chips at high quality, their tumble and bounce.
- `MagpieBasicAttack.cpp`: the three throws and two punches by combo step with their places, tilts and radii, the
  forward pull of the body, the crater under heavy hits only, lift on melee hits, hit-stop must match. Free: the
  flicker of the knuckle arc, spark density.
- `MagpieCast.cpp`: the fissure on the line's exact width and length with plates alternating left and right, the
  gouges in the cone's exact sector from her right to her left, the warning ring and the crater of the slam with
  nine plates (tall behind, low in front), the jaws' radii and snap, kicks must match. Free: dust, the plates'
  shading, the hot seams' light.
- `MagpieMove.cpp`: the fissure along the dash, the arc off the shoulder per emit, the V of two standing arcs, the
  gear under her, ultimate against self sizes, kicks must match. Free: the ghost's material, the fountain's light.
- `MagpieReactions.cpp`: heavy against light contact, the nut stamped at a kill with five rising glints, the wreck
  and five plates at her death, sixteen teeth counting the Uplink, DOLORES as the mast must match. Free: the
  glints' shape, the wreck's shading.

## Unsettled
- **An ultimate draws two beats** (the known case, verified): in `magpieKit.ts:37-38` and `47-48` the branch for
  "self or ultimate" is not joined to the shape branches by `else`. An ultimate of shape line, cone, circle, target
  or move plays the roar and its shape's anticipation, then the roar's release and its shape's release. The comment
  at line 46 states the intent for the release. The code holds, for both halves.
- **The cone's warning teeth are not drawn** (the known case, verified): the comment of `coneAnticipation`
  (`castFx.ts:75`) says "a warning of teeth stands on the cone's far edge"; the function draws a glare at the
  muzzle and pushes her body, nothing on the road. The code holds.
- **The slam's warning ring does not close onto the radius.** Comments say the teeth close "onto the exact radius"
  (`castFx.ts:102`, `palette.ts:53-54`). The mark is drawn with a half size of 1.22 R and the shader closes its ring
  from 1.22 to 1.0 of that half size (`groundShader.ts:160-161`), so the ring ends with its outer edge at 1.22 R and
  its tooth tips at 1.06 R, outside the area; while it is wider than 1.14 of the half size it is clipped. The code
  holds.
- **A channel's start draws the break.** `uplinkTransition` (`reactionFx.ts:106-123`) treats every kind that is
  neither arrive nor depart as broken off, and the manager also passes the kind "start" (`uplinkState.ts:68, 239`).
  The wrecked gear and chips therefore play when a channel begins. The code holds.
- **The roar against its comments** (`moveFx.ts:2-3, 46-47`): "the same V at twice the size" is 1.2 times; "a gear
  stamped under her" and "leaves its gear turning" are the two gear flashes of 0.4 s and less; nothing stays. The
  code holds.
- **What the beats of Fx.md section 4 do not list and this kit reads**: for `uplinkChannel` whether the channel is
  an enemy's (the gear clock draws a marching outer ring for it). The beat carries it as `bEnemy`.
- `GearFlash` ignores its spin for a standing gear (its own comment says so); callers still pass 9, 7 and 5.
- `basicPrep` rolls its two chances once per drawn frame, so the flicker's rate follows the frame rate.
- `WeldSparks` with a count of 1 (prep) emits 2 sparks (the floor of `ScaledCount`).
- **Pieces born in the future are already visible in the browser** (held at age 0 until their birth time,
  `sudoFx/meshEngine.ts:243-250`): plates with a delay stand at a quarter of their height until they rise, the
  dash's fissure waits unseen (its wipe starts at nothing). Whether `Delay` hides a piece until then is the
  runtime's choice.
- **Light tags** 2000 + unit (prep), 3000 + id (shot), 4000 + unit (dash), 5000 + unit (Uplink) share one space
  with other kits (OPAL 2000 + id, 3000 + unit, 4000 + unit).
- Limits of the browser kit: the saw arcs stand at fixed places beside her while the shared saw-blade trail
  follows the fist; the V of the self cast is hard to find among the sparks; the cut-in shows a crop of her
  portrait and SUDO's spinner glyph, with no cut-in images and no voice line of her own; the effects are unchecked
  in motion.
