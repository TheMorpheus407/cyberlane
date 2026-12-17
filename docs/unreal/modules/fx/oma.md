# OMA: effect kit

Blueprint line work drawn with her cane: thin, exact lines of constant weight in metres on the road and in the
air. Ruler ticks, compass arcs, dimension lines with arrowheads, a dotted drafting trace, a vernier caliper that
closes on what she hits, a spirit level whose bubble settles, the small rounds of a knitted row, and her emblem,
the ball of wool with two needles. The middle of every area stays dark so the targets in it read.
**Palette:** team colour (the main line of every shape, short dial rays, metre marks, the main light of
releases and contacts); sky blue `#6fc0ff` (the kit's accent: ticks, inner rings, knit rows, dimension lines, the
wash of squared paper, most anticipation lights, half of the embers); cream `#f3e6c8` (star flares, a third or
half of the sparks, embers); brass `#ffcf8a` (the ferrule's sparks); shader cream, linear (1.0, 0.93, 0.80)
drawn at × 2.5 (the "hot" parts: the compass arm, shock rings, the sight's centre, the level's bubble, the
emblem). Black appears nowhere. **Kit registration** (`omaFx/omaKit.ts:12-54`): accent `#6fc0ff`; prep socket
`cane_tip`; `replaces`: nothing; cut-in: image `art/vfx/gen/oma/cutin_oma.webp`, tag `OMA // FINAL INSPECTION`,
no accent, focus, fallback title or glyph set, so the interface's defaults apply (accent apricot `#ffb482`,
title `OVERRIDE`, the turning spinner). **Shared layer that still draws for her** (`figureFx/oma.ts`): shot bolt
style 7 (drafting needle with ruler ticks), length 1.95 m, width 0.36 m, wake 2.0 m long and 0.12 m half width,
accent `#aad8ff`; muzzle `cane_tip` with no offset; the shared basic impact (caliper, scale 1.0, life 0.22 s,
with ring); hand trails, all on `cane_tip` and style 3 (dotted drafting line), written as duration s, half width
m, sweep, radius m, height m, span degrees, side bias: ranged 0.20, 0.11, thrust, 0.98, 0.86, 65, −0.18; melee
0.24, 0.18, slam, 0.88, 0.68, 155, −0.14; line 0.24, 0.11, thrust, 1.06, 0.86, 65, −0.16; cone 0.28, 0.16, fan,
1.08, 0.56, 122, −0.06; circle 0.28, 0.16, slam, 0.94, 0.56, 165, −0.14; target 0.26, 0.16, thrust, 0.92, 0.78,
65, −0.12; move 0.32, 0.22, dash, 1.25, 0.65, 70, 0; self 0.42, 0.24, halo, 1.32, 0.82, 320, 0; passive: charge
scale 0.80, arc style 3, arc width 0.14 m, jitter 0.14 m. The respawn column is not replaced and draws together
with `oma.respawn`. Her whack uses one stroke of the shared pool `arcLines` (described under Pools).

Reference: `G/omaFx/`. Units as in the code: metres, seconds, radians; the files convert.
Ground axes: `u` = unit aim vector, `n` = (u.y, −u.x) (her right), yaw = atan2(u.x, u.y); positions are written
"ground point, height". `o` = `Origin`, `m`/`mh` = muzzle (the cane's tip, `At` of the release beats), `a` =
`Aim`, `t`/`th` = target and contact height, `W` = `Windup`. Mapping to `FCyberlaneFxMesh`: the code's mode is
`Mode`, its intensity is `Intensity`, its flag is `P1`, `ex0..ex3` are `Extra`; `Team` is the beat's team colour
unless stated, `Accent` is always `#6fc0ff`. "delay d" is `Delay`; in the browser a delayed piece stands frozen
in its start state until d has passed (see Unsettled); "stamped d later" is the same for sparks. Body pushes:
attack share 0.25 unless stated. Sparks keep the runtime's defaults (Streak: gravity 7.5, drag 2.6, stretch 3.8;
Ember: gravity −1.4, drag 1.8) unless stated. `ScaledCount(n)` = max(2, round(n × budget)); rand = uniform 0..1.

## Pools

Three pools of her own (`omaFx/draft.ts:35-39`), none with ground fade, none samples the noise texture, and the
shared `arcLines`. Her three shaders end in the same composition (`omaFx/shaders.ts:77-93`) from four masks
`line`, `accent`, `hot`, `wash`, a `halo` and a factor `window`:
- ink = clamp(max(line, accent, hot)); colour = pureTeam(Team) × 1.45, mixed toward Accent × 1.7 by accent / ink,
  then toward shader cream × 2.5 by hot / ink. pureTeam(c) = c − 0.9 × its smallest channel, rescaled to c's
  largest channel.
- fade = 1 until t = 0.7, then smoothstep to 0 at t = 1. seen = 0.25 + 0.75 × window.
- halo: every "glow line" below adds exp(−(d / (2.6 w))²) around itself (w its half width); drawn where no ink is,
  in mix(team, accent, 0.5) × 1.3 at 0.3 × fade × seen.
- Output, premultiplied: rgb = (colour × ink·fade·seen + halo colour × its weight) × `Intensity` + Accent × 0.9 ×
  wash × fade × window; alpha = min(1, ink·fade·seen + 0.35 × halo weight + 0.45 × wash·fade·window). Below a sum
  of 0.004 nothing is drawn.
- `ln(d, w)`: a line of half width w around d = 0, never thinner than about 1.5 pixels, soft over 1.25 pixels.
  `fill(d)`: inside where d < 0. `easeOut(x)` = 1 − (1 − clamp x)³.
- Squared paper `grid`: lines every 0.5 m in both directions, half width 0.35 lw.
- `rays(n)`: n evenly spaced radial lines at the angles (k + 0.5) × 2π / n, measured as arc distance.
- `knitRow(R, n)`: n small circle outlines whose centres lie on the circle of radius R at the angles
  (k + 0.5) × 2π / n, each of radius 0.36 × 2π R / n.
- The emblem `woolBall` (in its own coordinates q, half width w): a circle of radius 0.5 (1.3 w); inside it three
  threads q.y = 0.2 − 0.5 q.x², q.y = −0.1 − 0.4 q.x² + 0.12 q.x, q.x = 0.08 + 0.6 q.y²; outside it, for
  0.5 ≤ |q| ≤ 0.98, the two needles along the diagonals q.x = q.y and q.x = −q.y (1.2 w); two caps: discs of radius
  0.08 at (0.7, 0.7) and (−0.7, 0.7).

### `oma:sheets`
Count 14, order 6.5. Shape: a flat quad in the ground plane, x and z from −1 to 1 (4 vertices, 2 triangles), UV
(0..1)² with u along +x and v along +z; p = UV × 2 − 1 is (right, forward). Emitted 0.094 m above the road,
scaled (half width or radius, 1, radius), turned by yaw. `Extra` = (ex0, radius m, ex2, 0).
`shaders.ts:115-252`. r = |p|, ang = atan2(p.x, p.y) (0 forward, positive to the right), lw = 0.042 m as a share
of the radius (0.042 / max(radius, 0.2)). A "pen" wipe is the test fract(ang / 2π + 0.5) ≤ x: it starts behind
and runs through the left, the front and the right. window = the figure window (bodies and team rings): lines
fall to 0.25 and the wash to 0 over a figure.
- **Mode 0, stamp** (circle area; nothing beyond r = 1.03): pen x = 1.02 × smoothstep(0, 0.2, t). Line: glow
  ring at r = 0.975 (1.3 lw), penned. Accent, penned: ring at r = 0.9 (0.6 lw); 72 ticks (0.5 lw) from r = 0.93 to
  0.975 and 24 ticks (0.7 lw) from 0.86 to 0.975. Accent, at once: a centre cross (two strokes of half length
  0.16, 0.6 lw) and a ring at r = 0.07 (0.6 lw). Wash: (0.1 + 0.55 grid) for r ≤ 0.9, penned, × (1 − 0.5 t).
  **Flag 1** adds, as hot: a shock ring of gaussian profile exp(−((r − R(t)) × 15)²) with R from 0.12 to 0.97 by
  easeOut(4 t), × (1 − smoothstep(0, 0.4, t)) × 0.8; and the ring r = 0.975 (1.6 lw) × (1 − smoothstep(0, 0.22, t)).
- **Mode 1, compass** (cone; ex0 half angle, at least 0.2; nothing beyond r = 1.03 or 0.1 rad outside the
  sector): inside = |ang| ≤ half and r ≤ 0.985. The arm's angle sweep = from −half − 0.02 to half + 0.02 by
  smoothstep(0, 0.26, t) (left edge to right edge; a negative flag mirrors it); "drawn" = the part the arm has
  passed. Line: glow arc at r = 0.97 (1.3 lw), inside and drawn; the two edges (distance (|ang| − half) × r, lw)
  from r = 0.05 to 0.985, present at once. Accent, inside and drawn: 72 ticks (0.5 lw) from 0.925 to 0.97, 24
  ticks (0.7 lw) from 0.86 to 0.97, a dashed arc at r = 0.52 (0.5 lw; dashes of 1/18 rad every 1/9 rad). Accent,
  inside, at once: arc at r = 0.17 (0.6 lw). Hot: the arm, a radial line at the sweep angle (0.8 lw) from
  r = 0.03 to 0.985, × (1 − smoothstep(0.26, 0.42, t)); a pivot disc of radius 0.035. Wash: (0.1 + 0.55 grid)
  inside and drawn, × (1 − 0.5 t).
- **Mode 2, plan** (self cast): grow = 0.25 + 0.75 easeOut(2.6 t); q = p / grow, rq = |q| (nothing beyond 1.03).
  Line: glow ring at rq = 0.975 (1.4 lw). Accent: rings at 0.80 (0.6 lw) and 0.42 (0.8 lw); 12 rays (0.6 lw)
  between them at 0.7; a knit row of 60 stitches on radius 0.885 turning at 0.25 rad/s (0.5 lw). Hot: a pulse on
  the outer ring, exp(−((rq − 0.975) × 14)²) × (1 − smoothstep(0, 0.5, t)) × 0.7. Wash for rq ≤ 0.975:
  (0.05 + 0.32 grid outside rq 0.42) × (1 − 0.6 t). **Flag 1 (ultimate)** adds: a second knit row of 30 stitches on
  radius 0.35 turning the other way, at 0.8; three emblems (woolBall at scale 0.2, half width 3.2 lw, hot) on
  radius 0.61, 120° apart, circling at 0.12 rad/s; 24 team rays (0.9 lw) at the angles k × 2π / 24 between 0.80
  and 0.975.
- **Mode 3, tape** (dash track along +z; ex1 half length, ex2 half width in metres): along = (p.y + 1) / 2; shown
  = along ≤ 3.2 t (rolled out at t = 0.31), faded over the last 6 % of the length. s = metres from the start.
  Line: glow rails at |p.x| = 0.82 (half width 0.045 m). Accent: half-metre ticks at s = 0.25 + 0.5 k (0.03 m)
  across 0.58 ≤ |p.x| ≤ 0.82; metre ticks at s = 0.5 + k (0.04 m) across 0.34 ≤ |p.x| ≤ 0.82; a dashed centre
  line (0.035 m; 0.2 m on, 0.2 m off). Hot: the head, a cross line at along = 3.2 t between the rails, until it
  reaches the end. Wash 0.1 between the rails where shown.
- **Mode 4, countdown** (Uplink; ex0 progress, ex2 anticipation; nothing beyond r = 1.03): lit = pen with
  x = progress. Line: glow ring at r = 0.95, lw × (1 + 0.6 lit). Accent: 60 ticks (0.5 lw) from 0.86 to 0.95 at
  0.35 (1 where lit); ring at r = 0.62 (0.6 lw). Hot: a knit row of 36 stitches on radius 0.74 (0.55 lw) turning
  at 0.4 + 1.6 × anticipation rad/s, at 0.45 (1 where lit); the ring r = 0.95 (2 lw) × lit × anticipation. Wash for
  r ≤ 0.95: (0.05 + 0.25 grid) × (0.4 + 0.6 progress).
- **Mode 5, seal** (ex0 kind: 0 approved, 1 struck out, 2 issued): q = p × pop with pop from 1.5 to 1 by
  easeOut(5 t) (it lands at two thirds of its size and is full at t = 0.2); nothing beyond |q| = 1.05. Line: glow
  ring at |q| = 0.96 (1.4 lw) and ring at 0.86 (0.7 lw). Accent: a knit row of 40 stitches on radius 0.91 turning
  at 0.2 rad/s (0.5 lw). Wash 0.08 for |q| ≤ 0.86.
  - Kind 0: a tick (check mark) as two filled bars, outside |q| = 0.5 only, in the diagonal coordinates
    A = (q.x + q.y) / √2, B = (q.x − q.y) / √2: bar 1 is |A + 0.02| ≤ 0.02 and |B + 0.55| ≤ 0.12; bar 2 is
    |B + 0.43| ≤ 0.02 and |A − 0.2| ≤ 0.24.
  - Kind 1: rings and knit row are broken into nine pieces (a gap of 18 % each, drifting by 0.4 of a piece over
    the life); a diagonal stroke q.x + q.y = 0 (2 lw) for 0.5 ≤ |q| ≤ 1.0; wash 0.03.
  - Kind 2: the rings are penned in with x = smoothstep(0, 0.3, t); hot: the emblem in the middle (woolBall of
    (q.x, −q.y) at scale 0.62, half width 1.1 lw). Only this kind has the emblem: a fallen body gets nothing
    bright under it.
- **Mode 6, mark** (ring under a marked target): q = p × pop with pop from 1.45 to 1 by easeOut(4 t), and turned
  by 1.2 × (1 − easeOut(4 t)) rad (it turns into place by t = 0.25). Line: glow ring at |q| = 0.9 (1.3 lw) with
  four gaps of 12 % of a quarter each. Accent: 4 rays (0.9 lw) from 0.66 to 1.0; 36 ticks (0.5 lw) from 0.82 to
  0.9. Hot: the ring (1.4 lw) × (1 − smoothstep(0, 0.3, t)). No wash.

### `oma:lines`
Count 24, order 8.9. Shape: a quad lying flat, x from −0.5 to 0.5, z from 0 to 1 (4 vertices, 2 triangles),
u = x + 0.5 across, v = z along. Scaled (width, 1, length); a flat line is turned by the yaw of its span, a
standing line is pitched so +z points straight up (its width lies east-west). `Extra` = (width m, length m, 0, 0).
`shaders.ts:267-317`. q = (u − 0.5) × width, s = v × length (metres). Every mask × ends = smoothstep(0, 0.02, v) ×
smoothstep(1, 0.98, v). No wash. window = the body window only: lines fall to 0.25 over a figure's body.
- **Mode 0, dotted:** shown = v ≤ 4 t (wipes in from the cane over the first quarter of the life). Accent: discs
  of radius 0.1 m every 0.42 m. Line: a glow centre line (0.02 m) at 0.8. Hot: the dots within 0.14 of the
  length behind the wipe's head.
- **Mode 1, dimension:** grows from its middle: half length = 0.5 length × easeOut(4 t); c = distance from the
  middle. Accent: glow centre line (0.022 m) inside; end ticks at c = half length (0.035 m) across 0.96 of the
  width; filled arrowheads over the last 0.36 m of each end, half as wide as 0.3 × the distance to the end. Line
  (team): metre marks at s = 0.5 + k (0.03 m) across 0.6 of the width.
- **Mode 2, sight:** collapse = 1 − smoothstep(0.35, 1, t); rail = 0.36 width × collapse; shown = v ≤ 6 t. Line:
  two rails at |q| = rail (0.028 m). Accent: ticks every 0.33 m between 0.4 rail and rail, running outward at
  1.32 m/s. Hot: a glow centre line of half width 0.018 + 0.024 collapse; the head, a cross line at v = 6 t
  between the rails until it reaches the end. The rails close onto the centre as the line ages.
- **Mode 3, rule** (does not change with age; refreshed every frame): Accent: glow centre line (0.03 m). Line:
  marks every 0.5 m (0.025 m) across 0.8 of the width. Hot: the centre line (0.05 m) over the last quarter,
  rising toward the head.

### `oma:marks`
Count 20, order 9.05. Shape: the same quad as `oma:sheets`. Not a billboard: every mark is pitched by 0.3 π about
its x axis, so its normal is (0, cos 54°, sin 54°) in (east, up, south) and it faces the match camera; the edge
v = 0 is the upper one. The shader reads p = (2u − 1, 1 − 2v), so p.y points up on screen. Scaled (size, 1, size)
with size the half extent in metres, no growth. `Extra` = (level, size m, 0, 0). `shaders.ts:338-398`. lw = 0.034
m as a share of the size (0.034 / max(size, 0.2)), so every sign has the same line weight. No wash. window = the
body window: falls to 0.25 over a figure's body.
- **Mode 0, caliper:** gap = from 0.86 to 0.46 by easeOut(3.4 t). Accent: two glow jaws, vertical at |p.x| = gap
  from p.y = −0.55 to 0.5 (1.3 lw); their tips, horizontal at p.y = −0.55 over the 0.14 inside each jaw (1.3 lw);
  the beam, horizontal at p.y = 0.5 for |p.x| ≤ 0.9 (1.5 lw). Line (team): the scale on the beam, six ticks per
  unit (0.5 lw) rising from p.y = 0.5 to 0.6, every second one to 0.66. snap = 1 at t = 0.3, 0 beyond
  0.16 either side: hot = the jaws × snap and a centre disc of radius 0.07 snap.
- **Mode 1, crosshair:** e = easeOut(3.6 t); the picture starts at 1 / 1.7 of its size, turned by 0.9 rad, and
  settles. Line: glow circle of radius 0.52 (1.3 lw); a cross of four strokes from 0.2 to 0.86 on both axes (lw).
  Accent: four corner brackets at 0.8 with arms of 0.22 (lw). Hot: a centre disc of radius 0.06, and the whole
  line × (1 − smoothstep(0, 0.3, t)).
- **Mode 2, emblem:** e = 1 if held (flag 1), else easeOut(4 t); q = p × (1.5 − 0.5 e) / 0.92. Hot: woolBall(q)
  (1.1 lw). Accent: a glow ring at |q| = 1.02 (lw) with three gaps of 10 % of a third each.
- **Mode 3, dial:** e = easeOut(2.2 t); r0 = from 0.12 to 0.72; len = from 0.3 to 0.12. 16 rays (0.9 lw) from r0
  to r0 + 0.6 len, every second one to r0 + 1.2 len; the short ones team, the long ones accent. Hot: a centre
  disc of radius 0.16 (1 − e) and the ring r = r0 (lw) at 0.6 (1 − e).
- **Mode 4, level:** e = `Extra`.x clamped if held (flag 1), else easeOut(2 t). Accent: the vial, a glow capsule
  outline of half length 0.62 and radius 0.17 (1.2 lw). Line: two marks at |p.x| = 0.17 across the vial (0.8 lw);
  two stubs along p.y = 0 from |p.x| = 0.85 to 1.0 (0.4 lw). Hot: the bubble, a circle of radius 0.11 (1.2 lw) at
  p.x = 0.3 sin(11 time) × (1 − e) (it swings and comes to rest in the middle as e reaches 1); the vial's fill at
  0.12 e.

### `arcLines` (shared pool, registered by the shared layer; OMA emits one piece)
Count 24, order 8.72, samples the noise texture, no ground fade (`sudoFx/sudoFxManager.ts:113, 129`). Shape
(`sudoFx/geometries.ts:21-66` with arc 1.25 π, inner radius 0.94, outer radius 1.0, 48 segments, 2 rings): a
thin crescent strip around +z. For i = 0..48: U = i / 48, angle = (U − 0.5) × 1.25 π,
belly = sin(π U)^0.52 × (0.42 + 0.68 U^0.72), rOut = 0.84 + 0.16 sin(0.92 π U),
rIn = rOut − (rOut − 0.94) × clamp(belly, 0.05, 1), lift = (U − 0.35) × 0.26. For j = 0..2: V = j / 2,
r = rIn + (rOut − rIn) V, camber = sin(π V) × 0.18 × belly; vertex (sin(angle) r, lift + camber, cos(angle) r), UV
(U, V). 147 vertices; per cell (i, j) the triangles (i,j), (i+1,j), (i+1,j+1) and (i,j), (i+1,j+1), (i,j+1); 192
triangles. U runs from tail to tip, V from the inner to the outer edge.
Shader (`sudoFx/strokeShader.ts:25-99`), a painted stroke, written from `fx/shared.md` (look STROKE) as
`Shaders/Shared/ArcLines.ush`; what follows describes it for orientation. For this pool the naming of
`fx/shared.md` holds, which is the other way round from this sheet's own three pools: `P1` carries the flow speed
(the browser's `p1`) and `Mode` the variant (its `p3`). OMA uses variant 0 "slash" (opaque, wipes in from tail to
tip, thins out to its outer line):
- Bristle: nA = Noise(1.3 U − 0.16 time × speed, 0.62 V + 0.13), nB = Noise(2.9 U − 0.31 time × speed + 0.37,
  1.7 V + 0.41); bristle = clamp(0.75 max(nA.r, nA.g) + 0.55 max(nB.r, nB.g)); fine = clamp(0.6 nB.b + 0.4 nA.b).
- Wipe: front = 1.06 × smoothstep(0, 0.14, t); visible where U is below the front (soft over 0.05).
- Dissolve: diss = smoothstep(0.42, 1, t); the inner edge eats outward: inner = diss × (0.70 + 0.45 (1 − U));
  body = smoothstep(inner + 0.02, inner + 0.16, V + 0.34 (bristle − 0.3)). Outer edge soft from V = 0.955 to 1;
  tail = smoothstep(0.02, 0.34, U + 0.42 (bristle − 0.35) − 0.25 diss); tip soft from U = 0.975 to 1. All of it
  × (1 − smoothstep(0.86, 1, t)). Below 0.02 nothing is drawn.
- Colour in flat bands by w = V + 0.14 (bristle − 0.3), with team = electric team (minus 0.92 × its smallest
  channel, rescaled; a magenta's blue × 1.38) and warm = Accent minus 0.86 × its smallest channel, rescaled,
  × 1.25: shadow team × (0.40, 0.26, 0.58) below w = 0.20–0.26; team above; the warm band between w = 0.30–0.33
  and 0.50–0.54 at 0.55 + 0.45 smoothstep(0.10, 0.30, bristle + 0.2 fine); light = mix(team, (1, 0.6, 0.8), 0.3)
  × 1.08 from w = 0.66–0.70 while V < 0.88–0.92; the hot line (1, 0.93, 0.88) × 2 from w = 0.79–0.82 while
  V < 0.85–0.88, rising over U 0.05–0.30 and falling over U 0.82–1.
- Alpha = shape × max(0.92 × (0.55 to 1 over w 0.2–0.5), 0.95 × max(hot line, smoothstep(0.90, 0.94, V))).
- Over a figure or its ring: the fill falls to 0.06 and the lines to 0.24 of their alpha, the colour to 0.72.
- Output colour × `Intensity` × alpha, premultiplied.

## Files

| File | Registers | Answers to |
|---|---|---|
| `OmaKit.cpp` | the kit entry; the Uplink mote interval | `omaFx/omaKit.ts:9-54`, `stateFx.ts:14-16` |
| `OmaPools.cpp` | `oma:sheets`, `oma:lines`, `oma:marks` and `Shaders/Oma/{Sheets,Lines,Marks}.ush` (not `arcLines`, which is `shared:arcLines` of `Runtime/SharedPools.cpp`) | `omaFx/draft.ts:17-39`, `shaders.ts:8-398` |
| `OmaDraft.{h,cpp}` (helper) | nothing; colours, `Sheet`, `Line`, `StandingLine`, `Mark`, `HeldMark` | `omaFx/draft.ts:7-15, 41-117` |
| `OmaBasicAttack.cpp` | `oma.basicPrep`, `oma.basicWindup`, `oma.basicRangedRelease`, `oma.basicMeleeRelease`, `oma.basicHit` | `omaFx/basicAttackFx.ts:1-101` |
| `OmaCast.cpp` | `oma.castLineAnticipation`, `castLineRelease`, `castConeAnticipation`, `castConeRelease`, `castCircleAnticipation`, `castCircleRelease`, `castTargetAnticipation`, `castTargetRelease`, `oma.projectile` | `omaFx/castFx.ts:1-132` |
| `OmaSelf.{h,cpp}` | `oma.castMoveAnticipation`, `oma.castMoveRelease`, `oma.dash`, `oma.castSelfAnticipation`, `oma.castSelfRelease`; the plant recipes as the functions `CyberlaneOmaPlantAnticipation` and `CyberlaneOmaPlantRelease` for the ultimate | `omaFx/selfFx.ts:1-72` |
| `OmaState.cpp` | `oma.programHit`, `oma.takeHit`, `oma.kill`, `oma.death`, `oma.respawn`, `oma.uplinkChannel`, `oma.uplinkStart`, `oma.uplinkBreak`, `oma.uplinkDepart`, `oma.uplinkArrive` | `omaFx/stateFx.ts:1-92` |

No file for `basicShot` (the shared needle flies) or `figure`. **Ultimate:** every cast with `bUltimate`,
whatever its shape, plays the plant recipes with ultimate = true and nothing of its shape's recipe
(`omaKit.ts:23, 31`); the cast handlers of `OmaCast.cpp` and the glide start by handing an ultimate to
`OmaSelf.h`.

## OmaKit.cpp

Registers the entry of the first paragraph. Mote interval: 0.03 s while anticipation > 0, else 0.11 s while
progress < 0.5, else 0.06 s. The Uplink's spirit level hangs at 1.4 m (her shoulder).

## OmaPools.cpp

The three registrations of "Pools"; nothing else.

## OmaDraft.cpp

Colours: sky `#6fc0ff`, cream `#f3e6c8`, brass `#ffcf8a`. Tags: 7000 + unit (prep level and light), 7200 + unit
(glide light), 7300 + (projectile id mod 100) (shot rule and light), 7400 + unit (Uplink sheet, level and
light).

### Sheet(life, centre, radius, mode, {yaw 0, flag 0, ex0 0, ex2, intensity 1.1, halfWidth, tag 0}) `draft.ts:54-68`
One `oma:sheets` instance at centre, height 0.094; scale (halfWidth if given, else radius; 1; radius); yaw;
`P1` flag; `Extra` (ex0, radius, ex2 if given else halfWidth if given else 0, 0); tag.

### Line(life, from, to, height, width, mode, intensity 1.15) `draft.ts:71-86`
Nothing if the span is under 0.05 m. One `oma:lines` instance at `from`, height; scale (width, 1, length); yaw of
the span; `Extra` (width, length, 0, 0).

### StandingLine(life, at, base height, height, width, mode, intensity 1.2) `draft.ts:99-101`
One `oma:lines` instance at (at, base height); scale (width, 1, height); pitched so its length points up;
`Extra` (width, height, 0, 0).

### Mark(life, at, height, size, mode, intensity 1.2) `draft.ts:89-91`
One `oma:marks` instance; scale (size, 1, size); pitch 0.3 π; `P1` 0; `Extra` (0, size, 0, 0).

### HeldMark(at, height, size, mode, tag, level 0, intensity 1.1) `draft.ts:94-96`
One `oma:marks` instance with life 0.09, tag, `P1` 1, pitch 0.3 π, scale (size, 1, size), `Extra`
(level, size, 0, 0). Re-emitted every frame.

## OmaBasicAttack.cpp

### FerruleClick(at, height, dir, count) `basicAttackFx.ts:12-18` (file-local)
`ScaledCount(count)` Streak sparks at (at, height): side = (rand − 0.5) × 2.4, speed = 2.2 + 2.6 rand; ground
velocity (0.5 dir + side × right-of-dir) × speed, upward 0.6 + 1.6 rand; cream for every third (i mod 3 = 0),
else brass; size 0.07–0.12; life 0.2–0.34; hdr 1.9.

### basicPrep `basicAttackFx.ts:20-25`
p = clamp(`Progress`); every frame of the wind-up:
- HeldMark(m, mh + 0.55, size 0.48, level, tag 7000 + unit, level p, intensity 0.9 + 0.3 p): the bubble swings and
  settles as she draws back.
- HL(`#6fc0ff`, 1.8, 0.5 p, 0.08) at (m, mh), tag 7000 + unit, priority 1.

### basicWindup `basicAttackFx.ts:45-49`
Melee only (`bMelee`). lead = max(0.02, `Until` − `Now`).
- Push on herself along u: slide 0.2, tilt 0.14, life lead + 0.26, attack share lead / (lead + 0.26)
  (`pushPeakingIn(lead, 0.26)`: furthest forward on the hit).

### basicRangedRelease `basicAttackFx.ts:27-43`
finisher = `Combo` mod 3 = 2. reach = 4.2 finisher / 3.2.
- Push on herself along u: slide 0.12 finisher / 0.07, tilt 0.08 / 0.05, life 0.24, attack 0.2 (the thrust
  carries her forward; nothing kicks her back).
- Line(0.34, m → m + reach u, height mh, width 0.5, dotted).
- Finisher only, for side = −1, +1: Line(0.3, m + 0.32 side n → m + 0.32 side n + 0.7 reach u, mh, width 0.4,
  dotted, intensity 0.9), delay 0.03.
- Mark(0.3 finisher / 0.24, m, mh, size 0.85 finisher / 0.65, dial).
- FerruleClick(m, mh, −u, 9 finisher / 5).
- L(`#6fc0ff`, 2.0, 1.4 finisher / 1.0, 0.24, 0.015, 2) at (m + 0.4 u, mh).

### basicMeleeRelease `basicAttackFx.ts:51-75`
back = `Combo` mod 2 = 1 (the second of a pair comes back up); side = −1 back / +1.
c = o + 0.5 u + 0.12 side n.
- Only if not `bStepped`: push on herself along u: slide 0.1, tilt 0.08, life 0.24, attack 0.2.
- One `shared:arcLines` instance (accent `#6fc0ff`), life 0.3, at (c, 1.15): scale from (−1.7 side, 1.0, 1.6) to
  (−1.95 side, 1.0, 1.85) (the negative x mirrors the crescent), ease 3.0; rotation in the code's order yaw,
  pitch, roll: yaw + 0.42 π side, pitch 0.5 side, roll −0.7 side; yaw spin −2.4 side rad/s; `P1` 5.4 (flow
  speed), `Intensity` 1.0, `Mode` 0 (slash), in the naming of `fx/shared.md` (`basicAttackFx.ts:69-71`: p1 5.4,
  p3 slash).
- L(`#6fc0ff`, 2.2, 1.2, 0.3, 0.015, 2) at (o + 0.8 u, 1.0).

### basicHit `basicAttackFx.ts:77-101`
heavy = `bMelee` or `Combo` mod 3 = 2; size = 1.0 heavy / 0.82. p = t − 0.3 u.
- Ranged with a known shooter `Origin` s, and |p − s| > 1.6: Line(0.32, s + 0.8 u → p, height th − 0.02, width 0.5,
  dimension, intensity 1.1): the shot is measured.
- Mark(0.36 heavy / 0.3, p, th, size, caliper, intensity 1.3).
- Mark(0.26, t, th, 1.25 size, dial, intensity 1.0).
- FerruleClick(p, th, u, 12 heavy / 7).
- StarFlare at (p, th): `#f3e6c8`, size 0.7 heavy / 0.5, life 0.1, hdr 2.2.
- Embers at t: radius 0.8, colours sky (team slot) and cream (accent slot), `ScaledCount(5 heavy / 3)`, life 0.7,
  base height 0.5.
- L(team, 2.8 heavy / 2.4, 1.7 heavy / 1.3, 0.3, 0.015, 4) at (p, th); L(`#6fc0ff`, 1.8, 0.9, 0.26, 0.015, 3) at
  (t, 0.4).
- Push on the target along u: slide 0.22 heavy / 0.11, tilt 0.18 / 0.09, life 0.3 / 0.22, attack 0.2.
- Hit-stop 50 ms heavy / 28 ms.

## OmaCast.cpp

**Ultimate first** (`OmaSelf.h`). Each of the four anticipation handlers starts with
`if (Beat.bUltimate) { CyberlaneOmaPlantAnticipation(Fx, Beat); return; }` and each of the four release handlers
with `if (Beat.bUltimate) { CyberlaneOmaPlantRelease(Fx, Beat); return; }`. `oma.projectile` has no such branch.

length of a line = max(3, `Length` if non-zero, else |a − o|). half angle of a cone = max(0.2, (`AngleDegrees` or
60) × π / 360). reach of a cone = max(2.5, first non-zero of `Radius`, `Length`, 5). R of a circle =
max(0.8, `Radius`). h = max(0.9, mh).

### castLineAnticipation `castFx.ts:18-25`
- Mark(W + 0.12, o + 1.15 n, height 1.4, size 0.6, level) (beside her, off the line she sights along; not held,
  so its bubble settles over the first half of its life).
- Line(W + 0.1, m → o + length u, height h, width max(0.8, `Width`), sight, intensity 0.9).
- L(`#6fc0ff`, 2.0, 0.8, W + 0.1, 0.8 W, 2) at (m, mh).

### castLineRelease `castFx.ts:27-40`
e = o + length u.
- Kick (u, 4 px, 100 ms). Push on herself along −u: slide 0.06, tilt 0.04, life 0.22.
- Line(0.4, m → e, height h, width max(1.0, 1.3 `Width`), sight, intensity 1.15).
- Line(0.5, o + 0.9 u → e, height 0.12, width 0.6, dimension, intensity 1.0), delay 0.04.
- Mark(0.26, m, mh, size 0.85, dial).
- StarFlare at (m, mh): `#f3e6c8`, size 0.6, life 0.12, hdr 2.2.
- L(team, 2.6, 1.5, 0.34, 0.015, 3) at (o + 0.35 length u, 1.0); L(`#6fc0ff`, 2.2, 1.0, 0.3, 0.02, 2) at
  (o + 0.8 length u, 0.8), delay 0.05.

### projectile `castFx.ts:42-55`
Every frame; x, h = `At`; s = `Origin` (first seen).
- If |x − s| > 0.4: one `oma:lines` instance, life 0.09, tag 7300 + (id mod 100), at (s, h): scale
  (0.5, 1, |x − s|), yaw of x − s, rule, `Intensity` 1.2, `Extra` (0.5, |x − s|, 0, 0): a rule from where it left to
  where it is.
- HL(team, 2.2, 1.0, 0.09) at (x, h), tag 7300 + (id mod 100), priority 2.
- With `bShed`: one Streak spark at (x, h), side = ±1 at even chance, ground velocity 2.4 side n − u, 0.5 up,
  cream, size 0.07, life 0.18, hdr 1.8.

### castConeAnticipation `castFx.ts:61-68`
The compass sheet lives 1.1 s and its arm crosses the cone in the first 0.26 of that (0.286 s).
- Sheet(1.1, o, radius reach, compass, yaw, ex0 half angle, flag 1, intensity 1.2), delay max(0, W − 0.286): the
  arm arrives at the far edge on the release, or 0.286 s after the key press when the wind-up is shorter.
- StarFlare at (m, mh): `#f3e6c8`, size 0.5, life W + 0.05, hdr 2.0.
- L(`#6fc0ff`, 2.2, 0.8, W + 0.1, 0.8 W, 2) at (o + 1.2 u, 1.0).

### castConeRelease `castFx.ts:70-89`
- Kick (u, 4.5 px, 110 ms). Push on herself along u: slide 0.1, tilt 0.1, life 0.34, attack 0.25.
- For side = −1, +1: A = yaw + half angle × side, d = (sin A, cos A): Line(0.42, o + 0.5 d → o + reach d, height
  0.5, width 0.55, dimension, intensity 1.0).
- `ScaledCount(9)` sparks, stamped 0.05 later, index i: A = yaw + (rand − 0.5) × 2 × 0.92 half angle,
  d = (sin A, cos A); at (o + 0.97 reach d, 0.5 + 0.7 rand); velocity d × (2.5 + 3 rand) and 0.8 + rand up; Streak
  for i mod 3 = 0, else Ember; sky for even i, cream for odd; size 0.09–0.14; life 0.36–0.56; hdr 1.7.
- L(team, 2.6, 1.6, 0.4, 0.02, 3) at (o + 0.55 reach u, 1.0); L(`#6fc0ff`, 2.0, 1.0, 0.34, 0.04, 2) at
  (o + 0.9 reach u, 0.6).

### castCircleAnticipation `castFx.ts:91-97`
- Sheet((W + 0.08) / 0.7, a, radius R, stamp, yaw, intensity 0.9) (flag 0; its fade begins 0.08 s after the
  release).
- StarFlare at (m, mh): `#f3e6c8`, size 0.5, life W + 0.05, hdr 2.0.
- L(`#6fc0ff`, 2.2, 0.8, W + 0.12, 0.8 W, 2) at (a, 0.8).

### castCircleRelease `castFx.ts:99-114`
- Kick ((0, 1), 5.5 px, 120 ms). Push on herself along u: slide 0.05, tilt 0.12, life 0.3, attack 0.2.
- Sheet(1.3, a, radius R, stamp, yaw, flag 1, intensity 1.3).
- Mark(0.34, a, height 0.5, size min(1.8, 0.7 R), dial, intensity 1.3).
- `ScaledCount(10)` Streak sparks, stamped 0.03 later, index i: A = 2π i / 10 + 0.3; at (a + R (cos A, sin A), 0.15);
  velocity 0.8 (cos A, sin A) on the ground and 3.5 + 2.5 rand up; brass for even i, cream for odd; size 0.09;
  life 0.3–0.45; hdr 1.8; gravity 9: ticks jump off the rim.
- Embers at a, stamped 0.08 later: radius R, sky, cream, `ScaledCount(7)`, life 0.9, base height 0.3.
- L(team, 2.6, 1.8, 0.45, 0.015, 4) at (a, 1.0); L(`#6fc0ff`, 1.8, 0.8, 0.3, 0.015, 2) at (o, 1.2).

### castTargetAnticipation `castFx.ts:116-123`
hold = W + 0.14.
- Mark(hold, a, height 1.2, size 1.15, crosshair).
- Sheet(hold, a, radius 1.15, mark, intensity 1.0).
- Line(hold, m → a, height h, width 0.5, dotted, intensity 1.0).
- L(`#6fc0ff`, 2.0, 0.8, hold, 0.8 W, 2) at (a, 1.0).

### castTargetRelease `castFx.ts:125-132`
- Kick (u, 4 px, 100 ms).
- Mark(0.4, a, height 1.2, size 1.25, caliper, intensity 1.4).
- Line(0.44, o + 0.9 u → a − 0.5 u, height 0.9, width 0.55, dimension, intensity 1.1).
- StarFlare at (a, 1.2): `#f3e6c8`, size 0.7, life 0.12, hdr 2.2.
- L(team, 2.6, 1.6, 0.36, 0.015, 4) at (a, 1.1).

## OmaSelf.cpp

The plant answers `castSelfAnticipation` / `castSelfRelease` with ultimate = `bUltimate`, and every ultimate of
another shape with ultimate = true. Plant values are written "self / ultimate".

**Declarations (`OmaSelf.h`).** The two plant recipes of this section ("castSelfAnticipation",
"castSelfRelease") as functions, for `OmaCast.cpp` and this file's own handlers; "ultimate" in a recipe is
`Beat.bUltimate` (`omaKit.ts:23, 31` pass the cast's flag).
```cpp
#pragma once
#include "CyberlaneFxRuntime.h"

/** The recipe "castSelfAnticipation" of fx/oma.md for this cast: the self values, or the ultimate's if Beat.bUltimate. */
void CyberlaneOmaPlantAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
/** The recipe "castSelfRelease" of fx/oma.md for this cast, likewise. */
void CyberlaneOmaPlantRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
```
`oma.castSelfAnticipation` and `oma.castSelfRelease` are these two functions, registered as they are.
`oma.castMoveAnticipation` and `oma.castMoveRelease` start with the same ultimate branch as the handlers of
`OmaCast.cpp` and then play their own recipes below; `oma.dash` has no such branch.

### castMoveAnticipation `selfFx.ts:14-22`
D = `DashLength`; life = W + 0.5 (the tape lies 0.5 s after the wind-up; the glide itself takes about 0.1 s).
- Push on herself, starting at now + W, along u: tilt 0.16 (no slide), life 0.34, attack 0.2.
- Kick (u, 3.5 px, 100 ms).
- Sheet(life / 0.7, o + 0.5 D u, radius 0.5 D, tape, yaw, halfWidth 0.55, intensity 1.1).
- Ghost of herself: team, accent `#6fc0ff`, life = W + 0.5, hdr 1.4.
- L(`#6fc0ff`, 2.2, 1.0, life, 0.02, 2) at (o, 0.6).

### castMoveRelease `selfFx.ts:24-31`
- Mark(0.28, o, height 0.35, size 0.95, dial, intensity 1.2).
- `ScaledCount(8)` Streak sparks at (o, 0.12), index i: side = (rand − 0.5) × 1.6, speed = 3 + 3 rand; ground
  velocity (−u + side n) × speed, 0.6 + 1.2 rand up; brass for even i, cream for odd; size 0.08; life 0.24–0.36;
  hdr 1.8.

### dash `selfFx.ts:33-37`
x = `At`, u = `Dir`.
- Every frame: HL(team, 2.4, 1.2, 0.09) at (x, 0.4), tag 7200 + unit, priority 2 (light under the boots).
- With `bEmit`: one Streak spark at (x − 0.3 u, 0.1), velocity −2.5 u and 0.8 + rand up, brass, size 0.07, life
  0.2, hdr 1.7.

### castSelfAnticipation `selfFx.ts:39-44`
- Mark(W + 0.1, o + (1.2, 0) (1.2 m east), height 1.4, size 0.6 / 0.8, level).
- StandingLine(W + 0.12, m, base 0.05, height 2.2 / 3.2, width 0.5, sight, intensity 1.0).
- L(`#6fc0ff`, 2.4 / 3.2, 0.9 / 1.3, W + 0.12, 0.85 W, 3) at (o, 1.2).

### castSelfRelease `selfFx.ts:46-72`
R = max(2.8, `Radius` or 3). rays = 4 / 8.
- Kick ((0, 1), 5 px / 7 px, 110 ms / 150 ms).
- Sheet(1.2 / 2.0, o, radius R, plan, flag 0 / 1, intensity 1.15 / 1.35).
- Mark(0.3, m, height 0.3, size 1.0, dial, intensity 1.3).
- For i = 0..rays − 1: A = 2π i / rays + π / rays, d = (sin A, cos A): Line(0.5 / 0.8, o + 0.45 R d → o + 0.96 R d,
  height 0.11, width 0.55, dimension, intensity 1.05), delay 0.05 + 0.012 i.
- Ultimate only: Mark(1.15, o, height 4.0, size 1.1, emblem, intensity 1.4); StandingLine(0.5, m, base 0.05,
  height 5.5, width 0.8, sight, intensity 1.4); Embers at o, stamped 0.1 later: radius R, sky, cream,
  `ScaledCount(16)`, life 1.4, base height 0.3.
- `ScaledCount(8 / 14)` Streak sparks, stamped 0.04 later, index i: A = 2π rand; at (o + R (cos A, sin A), 0.15);
  velocity 1.2 (cos A, sin A) on the ground and 3 + 3 rand up; brass for even i, cream for odd; size 0.09; life
  0.32–0.52; hdr 1.8; gravity 9.
- StarFlare at (m, 0.25): `#f3e6c8`, size 0.6 / 1.0, life 0.14, hdr 2.4.
- L(team, 3.0 / 4.2, 1.6 / 2.2, 0.45 / 0.7, 0.015, 4) at (o, 1.2); L(`#6fc0ff`, R, 0.9 / 1.3, 0.5 / 0.9, 0.05, 3) at
  (o, 0.5), delay 0.08.

## OmaState.cpp

Constants: Uplink radius 1.45 m; the Uplink's level hangs 1.25 m east of her (clear of her bar) at 1.4 m.

### uplinkChannel `stateFx.ts:18-27`
Every frame; c = `At`, P = `Progress`, An = `Anticipation`.
- Sheet(0.09, c, radius 1.45, countdown, ex0 P, ex2 An, intensity 0.95 + 0.35 An, tag 7400 + unit).
- HeldMark(c + (1.25, 0), height 1.4, size 0.6, level, tag 7400 + unit, level P, intensity 1.0 + 0.4 An): the
  bubble comes to rest as the channel completes.
- HL(`#6fc0ff`, 2.6, 0.5 + 0.7 P + 0.6 An, 0.09) at (c, 0.8), tag 7400 + unit, priority 2.
- With `bMote`: one Ember spark at a random angle, 1.45 × (0.55 + 0.4 rand) from c, height 0.15; velocity
  1.2 + 1.6 P straight up; sky or cream at even chance; size 0.08; life 0.7; hdr 1.6.

### uplinkDepart `stateFx.ts:29-35`
- StandingLine(0.5, c, base 0.05, height 7.5, width 0.7, sight, intensity 1.5).
- Sheet(0.7, c, radius 1.45, stamp, flag 1, intensity 1.3).
- StarFlare at (c, 1.4): `#f3e6c8`, size 1.0, life 0.14, hdr 2.4.
- Embers at c, stamped 0.05 later: radius 1.45, sky, cream, `ScaledCount(8)`, life 0.9, base height 0.3.
- L(team, 3.4, 2.0, 0.45, 0.015, 4) at (c, 1.4).

### uplinkArrive, respawn `stateFx.ts:37-43`
The same recipe for both (`omaKit.ts:53`).
- Sheet(1.1, c, radius 1.45, seal, ex0 2 (issued, with the emblem), intensity 1.25).
- StandingLine(0.42, c, base 0.05, height 6, width 0.6, sight, intensity 1.3).
- Mark(0.3, c, height 0.4, size 1.0, dial, intensity 1.2), delay 0.08.
- Embers at c, stamped 0.1 later: radius 1.45, sky, cream, `ScaledCount(8)`, life 1.0, base height 0.3.
- L(team, 3.2, 1.8, 0.5, 0.02, 4) at (c, 1.2).

### uplinkBreak, uplinkStart `stateFx.ts:45-48`
In the team colour (no red). `oma.uplinkStart` plays this same recipe (`omaKit.ts:45-49`, see Unsettled).
- Sheet(0.5, c, radius 1.45, seal, ex0 1 (struck out), intensity 1.0).
- L(team, 2.4, 1.0, 0.3, 0.015, 2) at (c, 1.0).

### programHit `stateFx.ts:50-65`
size = 0.75 / 0.85 ultimate. `Shape` is not read.
- Mark(0.28 / 0.32 ultimate, t − 0.3 u, th, size, caliper, intensity 1.35).
- Mark(0.26, t, th, 1.2 size, dial, intensity 1.0).
- `ScaledCount(8 / 12 ultimate)` Streak sparks at (t, th), index i: side = (rand − 0.5) × 1.8, speed = 3 + 4 rand;
  ground velocity (u + side n) × speed, 0.8 + 1.8 rand up; cream for i mod 3 = 0, else brass; size 0.08; life
  0.24–0.38; hdr 1.9.
- StarFlare at (t − 0.3 u, th): `#f3e6c8`, size 0.6 / 0.9 ultimate, life 0.11, hdr 2.3.
- L(team, 2.6 / 3.2 ultimate, 1.5 / 2.0 ultimate, 0.34, 0.015, 4) at (t, th).
- Push on the target along u: slide 0.16 / 0.26 ultimate, tilt 0.12 / 0.2, life 0.28, attack 0.2.
- Hit-stop 44 ms / 55 ms ultimate.

### takeHit `stateFx.ts:67-73`
s, sh = `At`; u = the hit's direction; colour = the attacker's (`Team`).
- Push on herself along u: slide 0.07 / 0.14 heavy, life 0.24, attack 0.2 (she barely gives).
- Mark(0.24 / 0.3 heavy, s − 0.55 u, sh, size 0.65 / 0.85 heavy, dial, intensity 1.2) in the attacker's colour.
- L(attacker's colour, 2.0, 0.9 / 1.3 heavy, 0.24, 0.015, 2) at (s − 0.5 u, sh).

### kill `stateFx.ts:75-82`
v = `At` (the fallen).
- Sheet(1.5, v, radius 1.7, seal, ex0 0 (approved, with the tick), intensity 1.3).
- Mark(0.9, v, height 3.5, size 0.8, emblem, intensity 1.4), delay 0.1.
- Line(0.7, v + (−1.6, 2.0) → v + (1.6, 2.0) (3.2 m east-west, 2.0 m south of the fallen), height 0.11, width
  0.55, dimension, intensity 1.0), delay 0.1.
- Embers at v, stamped 0.1 later: radius 1.5, colours cream (team slot) and sky (accent slot),
  `ScaledCount(10)`, life 1.2, base height 0.3.
- L(`#6fc0ff`, 3.2, 1.6, 0.6, 0.03, 3) at (v, 1.0).

### death `stateFx.ts:84-92`
- Sheet(1.7, s, radius 1.6, seal, ex0 1 (struck out), intensity 0.95).
- `ScaledCount(8)` Ember sparks, stamped 0.05 later, index i: A = 2π rand; at (s + 1.3 (cos A, sin A), 0.2);
  velocity 0.6 (cos A, sin A) on the ground and 0.8 + rand up; sky for even i, cream for odd; size 0.09; life
  1.2; hdr 1.5.
- L(team, 2.8, 1.2, 0.5, 0.02, 3) at (s, 0.8).

## Fixed and free

- `OmaKit.cpp`: fixed: accent, socket, empty `replaces`, cut-in image and tag, mote intervals, level height 1.4 m.
  Free: nothing.
- `OmaPools.cpp` and the three `.ush`: fixed: counts, orders, shapes, the constant line weight in metres
  (0.042 on sheets, 0.034 on marks, the stated widths on lines), every ring radius, tick count (72, 24, 60, 36,
  12), stitch count (60, 30, 36, 40), wipe and sweep timing (pen 20 % of life, compass arm 26 %, tape 31 %,
  dotted 25 %, sight 1/6), the dark middle of every area, the colour roles (team main line, sky detail, cream
  hot), the factor 0.25 over figures. Free: the glow round the main lines, softness of the squared-paper wash,
  depth fade against the road.
- `OmaDraft.cpp`: fixed: defaults (intensities 1.1, 1.15, 1.2, 1.2, 1.1; pitch 0.3 π; sheet height 0.094), tags.
  Free: nothing.
- `OmaBasicAttack.cpp`: fixed: reach 3.2 / 4.2 m, three traces on the finisher, the whack's one arc with its
  mirrored return on the second step, sizes, lives, her step forward, the hit's push and hit-stop. Free: the
  painted look of the whack's stroke, light strength, extra brass sparks.
- `OmaCast.cpp`: fixed: each shape at the rules' exact size, the compass arm arriving on the release, the pen
  drawing the circle during the wind-up, the level 1.15 m to her right, dimension lines and their heights,
  kicks and pushes, spark counts on the rim. Free: where the random sparks of the cone leave the arc, shading,
  light response.
- `OmaSelf.cpp`: fixed: the tape's width 0.55 m and its length of the dash, its hold of 0.5 s, one ghost, the
  plan at the exact radius (at least 2.8 m), 4 / 8 dimension lines from 0.45 to 0.96 of the radius, the emblem at
  4.0 m and the 5.5 m sight line for the ultimate only, kicks. Free: shading, extra embers, the ghost's look.
- `OmaState.cpp`: fixed: Uplink radius 1.45 m, the level 1.25 m east, the three seals (approved for a kill,
  struck out for death and break, issued with emblem for re-entry), nothing bright under her fallen body,
  pushes and hit-stops. Free: shading, extra embers, light response.

## Unsettled

- Limits of the browser kit: the ultimate in a crowd is the busiest picture of the kit; the effects sit on
  fixed points around her or on `cane_tip`, not on clip markers; contact calipers that scale with the target and
  a protractor arc of her own for the whack do not exist, so the whack still borrows the shared painted stroke;
  other players' OMA draws from the cast event with the nominal wind-up, only the own figure uses the tick-synced
  release; sync with the clips and the kit's frame rate are unmeasured. The kit is unchecked in motion.
- Readability risks: the line sight can read as a white laser, calipers can cover the targets, the ultimate is
  busy and the compass arm can read as a white bar. Eleven beats have no sound.
- **`uplinkStart` plays the break** (`omaKit.ts:45-49`): everything that is not depart or arrive goes to the
  break recipe, and the tracker also raises "start". So the struck-out seal flashes for 0.5 s when a channel
  begins. The code holds.
- **Comments against code:** `basicAttackFx.ts:27` says the third thrust "is drawn twice"; the code draws three
  traces (the main one and two beside it). `shaders.ts:100` gives the compass flag as a
  sweep direction (+1 / −1); the kit only ever passes +1 (left to right). `castFx.ts:61` says the arm arrives "on
  the release, or soon after": with a wind-up under 0.286 s it arrives 0.286 s after the key press.
  `stateFx.ts:75` says a kill is ruled off by "the distance walked"; the code draws a fixed 3.2 m dimension line
  2.0 m south of the fallen. The character sheet names a 150-degree compass sweep; the code uses the cast's own
  angle (60 degrees when none is given). In each case the code holds.
- The self cast's level stands at a fixed 1.2 m east and the Uplink's at 1.25 m east, the line cast's 1.15 m to
  her right; the code does not relate them.
- **Delays in the browser**: a piece emitted with a delay is drawn at once, frozen at t = 0, and starts to age
  when the delay has passed; a piece more than 0.25 s ahead is dropped (`meshEngine.ts:244`), a light more than
  0.05 s ahead likewise (`fxLights.ts`, age < −0.05). All of her mesh delays are at most 0.164 s, so every piece
  shows; the frozen compass sheet shows its two edges, inner arc and pivot before the arm starts. Her sky light
  with delay 0.08 (self release) never shows in the reference, the one with delay 0.05 (line release) only when
  the frame clock is not behind. Not determinable from the code: how `FCyberlaneFxMesh::Delay` treats a piece
  before its start; the recipes list the delays as written.
- The shot's tag is 7300 + (id mod 100): two of her shots whose ids differ by a multiple of 100 share one rule
  and one light. Ranges of two uses can also meet in one pool when unit ids lie 400 apart (7000 + unit against
  7400 + unit in `oma:marks`). The code does not guard against either.
- Not determinable from the code: the cut-in's accent, focus and glyph (none set; the interface's defaults
  apply); whether the ghost of the glide is drawn when the caster's figure is not on screen (the code passes a
  missing figure on to the ghost pool).
