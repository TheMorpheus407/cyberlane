# AFK: effect kit

Right angles and pixels, nothing soft: keycap blocks with a play triangle on top, dotted and solid rails, four
corner brackets that close on a target, square shock fronts on the road, pixel floors that stay dark in the
middle, and the 8 × 8 glyphs of his chest display (smile, crossed-out eyes, alert, play) standing beside the
scene. His rig does the work, so effects start at the two arms (0.34 m either side of his centre line, 1.8 m up)
and his body only gives a little. **Palette:** team colour (every line, rail body, pixel, keycap body, the main
light of each beat; drawn "electric": minus 0.92 × its smallest channel, rescaled to its largest channel, and for
a magenta the blue × 1.38); brick red `#ff5a3c` (the kit's accent: about 12 % of a floor's pixels, the keycap's rim,
one third of the key chips, the low road light, every third ember); key white `#f2ece4` (the accent of keycaps
and emotes, the spent key, one third of the chips, exhaust squares); shader key white, linear (1.0, 0.95, 0.9)
drawn at × 1.8 to × 2.3 (rail cores, the triangle, lit glyph cells, the hot flash of a line); core white
`#fff3e2` (star flares, the accent of the take-hit panel); break red `#ff3b4a` (broken Uplink in place of the
team colour, the death's floor accent and light). **Kit registration** (`afkFx/afkKit.ts:15-57`): accent
`#ff5a3c`; prep socket `socket_muzzle`; `replaces`: nothing; cut-in: image `art/vfx/gen/afk/cutin_afk.webp`, tag
`AFK // AUTORUN`, no accent, focus, fallback title or glyph set, so the interface's defaults apply (accent
apricot `#ffb482`, title `OVERRIDE`, the turning spinner). **Shared layer that still draws for him**
(`figureFx/afk.ts`): shot bolt style 6 (keycap block with a dashed wake), length 1.85 m, width 0.40 m, wake 2.0 m
long and 0.12 m half width, accent `#f08c7a`; muzzle `socket_muzzle` with no offset, secondary `socket_screen`;
the shared basic impact (reticle, scale 1.08, life 0.24 s, no ring); **no hand trails** (the profile has no trail
specs, the kit draws his strokes); passive: charge scale 0.88, arc style 3, arc width 0.16 m, jitter 0.26 m. The
respawn column is not replaced and draws together with `afk.respawn`.

Reference: `G/afkFx/`. Units as in the code: metres, seconds, radians; the files convert.
Ground axes: `u` = unit aim vector, `n` = (u.y, −u.x) (his right), yaw = atan2(u.x, u.y); positions are written
"(ground point, height)". `o` = `Origin`, `m`/`mh` = muzzle (`At` of the release beats), `a` = `Aim`, `t`/`th` =
target and contact height, `W` = `Windup`. Rotation of a piece: yaw first, then pitch about the piece's own x
axis; a positive pitch turns its forward (+z) axis downward and its face normal (+y) toward its forward
direction. So pitch π/2 points a rail straight down and stands a plate upright facing along its yaw; pitch
−π/2 points a rail straight up; pitch 0.66 with yaw 0 ("camera tilt") faces a plate toward the match camera with
its v = 0 edge on top. Mapping to `FCyberlaneFxMesh`: the code's mode is `Mode`, its brightness is `Intensity`,
its `p3` is `P1`, `ex0..ex3` are `Extra` (written E0..E3). Scale: where only one number is given it is the half
size on x and z (plates, pixels) or all three axes (keycaps); an end scale is given only where the code gives
one, other components keep their start value (5.2 of `Fx.md`). Ease 2.2 unless stated. `Team` is the beat's team
colour and `Accent` brick red unless stated. Body pushes: attack share 0.25 unless stated. `ScaledCount(n)` =
max(2, round(n × budget)); rand = uniform 0..1.

## Pools

Four pools, none with ground fade, none samples the noise texture (`afkKit.ts:18-24`). All write premultiplied
colour × `Intensity`; edges are hard steps. px = one screen pixel measured in the plate's own coordinate.

### `afkPlates`
Count 28, order 8.6. Shape: a square in the ground plane, x and z from −1 to 1 (4 vertices, 2 triangles), UV
(0..1)² with u along +x and v along +z (`shapes.ts:14-16`). Shader `shaders.ts:31-78`: p = UV × 2 − 1,
d = max(|p.x|, |p.y|) (0 in the middle, 1 on the outline). Line widths are in screen pixels, so a growing plate
keeps a thin line. Colour: electric team × 1.15, turned to key white × 2.2 by `hot` on the line. Alpha =
(line + fill) × fade × (0.3 over a figure or its ring, 1 elsewhere).
- **Mode 0, brackets** (E0 end size as a share of the plate, E1 line width in px, E2 arm length as a share of the
  half side): close = 1 − (1 − clamp(t / 0.42))³. The square outline d = r with r from 0.94 to E0 by `close`, drawn
  only near its corners (where min(|p.x|, |p.y|) ≥ r (1 − E2)): four brackets. From t = 0.42 a centre pip of
  4 × 4 px. hot rises over t 0.36–0.44 and falls over 0.44–0.64 (the white flash as they shut). fade = 1 until
  t = 0.72, then to 0 at t = 1.
- **Mode 1, square ring** (E0 line width in px, E1 dashes per side or 0, E2 dash scroll in dashes per second,
  E3 strength of a faint fill): outline of width E0 × (1 − 0.5 t) px, its outer edge at d = 0.97. With E1 > 0 the
  line is dashed: lit on 55 % of each of E1 periods per side, scrolling at E2 periods a second. Fill inside:
  0.06 × (1 − t) × E3. hot = 0.6 at t = 0, gone at t = 0.2. fade = 1 − t².
- **Mode 2, progress** (E0 progress 0..1, E1 line width in px): outline of width E1 px, outer edge at d = 0.97.
  Lit at full strength over the first E0 of a turn that starts at the +z edge's middle and runs through −x, −z and
  +x (clockwise from the match camera); the rest at 0.2. The four corners (min(|p.x|, |p.y|) ≥ 0.62) always full.
  hot = 0.3 on the lit part. No fade.

### `afkPixels`
Count 14, order 6.5. Shape: the same square as `afkPlates`. Shader `shaders.ts:88-151`.
hash(c) = fract(sin(c · (127.1, 311.7)) × 43758.5453).
- **Mode 0, grid** (E0 cells per side, at least 2; E1 pattern; E2 = 1 clips to the inscribed disc; E3 > 0 clips
  to a wedge of that half angle about +z; `P1` reseeds). Each cell is a square filling the middle 72 % of its cell
  (0.14–0.86). Per cell: h = hash(cell + 17 × `P1`); out = distance of the cell's centre from the middle (round
  if E2 = 1, else square), cells with out > 1 are off.
  - E1 = 0: on while h ≥ 1.2 t (cells drop out at random); bright = 1 − t.
  - E1 = 1: on where out + 0.2 h ≥ max(0.62, 1 − 0.6 t) (fills from the rim inward and stops at 0.62 of the radius,
    reached at t = 0.63), × (1 − smoothstep(0.85, 1, t)); bright = 0.3.
  - E1 = 2: on where out + 0.12 h ≥ 0.62 and h ≥ 1.2 t (a band at the rim, dropping out); bright = 1 − t.
  Alpha = cell × on × (0.12 + 0.45 bright) × (0.15 over a figure or its ring, 1 elsewhere). Colour: electric
  team; cells with h ≥ 0.82 take the accent; cells with h ≥ 0.94 turn to key white × 1.8 by `bright`.
- **Mode 1, emote** (E0 glyph): a dark display. Ten cells per side: one cell of margin round an 8 × 8 glyph;
  each cell fills the middle 80 %. Row 0 is at v = 0 (the top with camera tilt), column 0 at u = 0; rows as
  bit patterns, leftmost column first:
  - 0 smile: `00000000 00100100 00100100 00000000 01000010 00111100 00000000 00000000`
  - 1 dead: `00000000 10100101 01000010 10100101 00000000 00111100 00000000 00000000`
  - 2 alert: `00011000 00011000 00011000 00011000 00000000 00011000 00000000 00000000`
  - 3 play: `00100000 00110000 00111000 00111100 00111000 00110000 00100000 00000000`
  Lit cells: mix(electric team, key white, 0.6) × `Intensity`. During t < 0.1 the glyph flickers at 28 Hz (on half
  the time). Border: d ≥ 0.92 in team × 0.9. The panel behind is black at alpha 0.78 (border 1). fade = 1 until
  t = 0.78, then to 0. Does not thin out over figures.

### `afkRails`
Count 30, order 8.9. Shape: a line along +z from 0 to 1 as two crossed quads of width 1: one in the xz plane
(x −0.5..0.5), one in the yz plane (y −0.5..0.5); 8 vertices, 4 triangles; u = z (along), v across (0..1)
(`shapes.ts:22-36`). Scaled (width, height, length). `Extra` = (length m, dash length m, scroll m/s, growth).
Shader `shaders.ts:158-184`: across = |2 v − 1|; cell = fract((u × E0 − time × E2) / E1); with E3 > 0 only
u ≤ t × E3 is drawn (the rail grows from its start and is complete at t = 1 / E3); width = 1 until t = 0.4, then
smoothstep to 0 at t = 1.
- **Mode 0, dotted:** dashes on 55 % of each E1 metres. Body where across ≤ 0.62 width, core where across ≤ 0.22
  width.
- **Mode 1, solid:** body where across ≤ 0.5 width; core across ≤ 0.14 width, widened to 0.36 width inside a
  pulse (the first 30 % of each E1 metres, running at E2 m/s).
Alpha = body × 0.9 × (0.4 over a figure's body, 1 elsewhere; rings are not spared). Colour: electric team, core
key white × 2.3.

### `afkKeycaps`
Count 20, order 9.0. Shape: a block 1 wide and 0.56 high, centred, narrowing upward: bottom square of half size
0.5 at y = −0.28, top square of half size 0.37 at y = +0.28; four side quads with UV u from 2 to 3 and v from 0
(bottom) to 1 (top); one top quad with UV (0..1)², u along +x, v along +z; no bottom; 20 vertices, 10 triangles;
the top is the last quad (the block writes no depth) (`shapes.ts:42-98`). Shader `shaders.ts:190-212`:
- Top (u < 1.5): q = UV × 2 − 1. Body electric team × 0.95. Play triangle in key white × 2.0: −0.34 ≤ q.x ≤ 0.5
  and |q.y| ≤ 0.62 (0.5 − q.x) (it points along +x). Rim (max(|q.x|, |q.y|) ≥ 0.8, outside the triangle) accent
  × 1.3.
- Sides: electric team × (0.26 at the bottom to 0.5 at the top); the top 14 % accent × 0.9.
- flash = 1 + 1.6 × (1 − smoothstep(0, 0.14, t)) (2.6 × brighter as it appears). fade = 1 until t = 0.68, then to
  0; with E0 = 1 no fade (a block that is replaced on landing or refreshed). Alpha = 0.96 × fade × (0.55 over a
  figure's body, 1 elsewhere).

## Files

| File | Registers | Answers to |
|---|---|---|
| `AfkKit.cpp` | the kit entry; the Uplink mote interval | `afkFx/afkKit.ts:11-57`, `reactions.ts:97-99` |
| `AfkPools.cpp` | `afkPlates`, `afkPixels`, `afkRails`, `afkKeycaps` and `Shaders/Afk/{Plates,Pixels,Rails,Keycaps}.ush` | `afkFx/afkKit.ts:18-24`, `shapes.ts:1-98`, `shaders.ts:1-212` |
| `AfkPalette.{h,cpp}` (helper) | nothing; colours, modes, tags, `LineBetween`, `KeyChips` | `afkFx/palette.ts:1-50`, `basicAttack.ts:15-36` |
| `AfkBasicAttack.cpp` | `afk.basicPrep`, `afk.basicWindup`, `afk.basicRangedRelease`, `afk.basicMeleeRelease`, `afk.basicHit` | `afkFx/basicAttack.ts:1-156` |
| `AfkCasts.cpp` | `afk.castLineAnticipation`, `castLineRelease`, `castConeAnticipation`, `castConeRelease`, `castCircleAnticipation`, `castCircleRelease`, `castTargetAnticipation`, `castTargetRelease`, `afk.projectile` | `afkFx/casts.ts:1-163` |
| `AfkSelfDash.{h,cpp}` | `afk.castSelfAnticipation`, `afk.castSelfRelease`, `afk.castMoveAnticipation`, `afk.castMoveRelease`, `afk.dash`; the self recipes as the functions `CyberlaneAfkSelfAnticipation` and `CyberlaneAfkSelfRelease` for the ultimate | `afkFx/selfDash.ts:1-79` |
| `AfkReactions.cpp` | `afk.programHit`, `afk.takeHit`, `afk.kill`, `afk.death`, `afk.respawn`, `afk.uplinkChannel`, `afk.uplinkStart`, `afk.uplinkBreak`, `afk.uplinkDepart`, `afk.uplinkArrive` | `afkFx/reactions.ts:1-128` |

No file for `basicShot` (the shared bolt flies) or `figure`. `afk.castMoveRelease` draws nothing for a dash
(`afkKit.ts:39-46`) and exists only to hand an ultimate of the shape Move to the self release. **Ultimate:** every
cast with `bUltimate`, whatever its shape, plays the self recipes with ultimate = true and nothing of its shape's
recipe (`afkKit.ts:32, 41`); the cast handlers of `AfkCasts.cpp` and the two Move handlers start by handing an
ultimate to the functions of `AfkSelfDash.h` (declared in the section "AfkSelfDash.cpp"). `afkFx/heroRender.ts` is the
figure's shading and belongs to Figures. Clip markers, for the record (`afkFx/attackSync.ts`): ranged fire 0.20 s,
melee hit 0.25 s, wind-up lead 0.17 s ranged and 0.21 s melee.

## AfkKit.cpp

Registers the entry of the first paragraph. Mote interval: max(0.05, 0.2 − 0.11 × progress − 0.05 ×
anticipation) seconds.

## AfkPools.cpp

The four registrations of "Pools"; nothing else.

## AfkPalette.cpp

Constants: brick `#ff5a3c`, key white `#f2ece4`, camera tilt 0.66 rad, plate modes 0 brackets / 1 square ring /
2 progress, pixel modes 0 grid / 1 emote, glyphs 0 smile / 1 dead / 2 alert / 3 play, rail modes 0 dotted /
1 solid. Tags: 1000 + unit (prep plate and light), 2000 + unit (Uplink frame and light), 2100 + 2 × unit + k
(Uplink antenna rails), 3000 + unit (cast hold light), 5000 + unit (dash light), 40000 + projectile id (shot
keycap and light), 50000 + projectile id (shot rail).

### LineBetween(a, b) `palette.ts:44-50`
For two points with heights: yaw = atan2(Δx, Δz), pitch = −atan2(Δheight, flat distance), length = the 3D
distance. A rail "from A to B" below is emitted at A with this yaw and pitch, its z scale and E0 the length.

### KeyChips(at, height, dir, count, speed, colour) `basicAttack.ts:15-36`
`ScaledCount(count)` Diamond sparks at (at, height + (rand − 0.3) × 0.3). Each: side = (rand − 0.5) × 1.5,
v = speed × (0.45 + 0.75 rand); ground velocity (dir + side × right-of-dir) × v, upward 1.2 + 2.6 rand; colour by
index i mod 3: 0 key white, 1 brick, 2 the given colour; size 0.07–0.14; life 0.34–0.60; hdr 1.6; gravity 9.5;
drag 1.2; spin (rand − 0.5) × 14 rad/s.

## AfkBasicAttack.cpp

Constants: swat reach 1.05 m; muzzle height for the hit's line 1.86 m.

### basicPrep `basicAttack.ts:38-44`
p = clamp(`Progress`); every frame of the wind-up:
- `afkPlates` square ring, life 0.09, tag 1000 + unit, at (m, mh), half size 0.34 − 0.16 p, camera tilt,
  intensity 1.2 + 0.6 p, E0 3.
- HL(team, 2.0, 0.6 p, 0.08) at (m, mh), tag 1000 + unit, priority 1.

### basicWindup `basicAttack.ts:91-95`
Melee only (`bMelee`); a ranged wind-up draws nothing here. lead = max(0.02, `Until` − `Now`).
- Push on himself along −u: slide 0.07, tilt 0.1, life lead + 0.3, attack share lead / (lead + 0.3)
  (`pushPeakingIn(lead, 0.3)`: furthest back on the hit, 0.3 s to return).

### basicRangedRelease `basicAttack.ts:46-89`
finisher = `Combo` mod 3 = 2; size = 1.35 finisher / 1.
- Push on himself along −u: slide 0.08 finisher / 0.04, tilt 0.07 / 0.035, life 0.2.
- Kick (−u, 5 px finisher / 3 px, 90 ms).
- Two `afkPlates` square rings at (m + 0.08 u, mh), upright across the barrel (yaw, pitch π/2), intensity 2.0,
  E0 3, E3 1, ease 3: half size 0.1 → 0.4 over life 0.13; half size 0.06 → 0.24 over life 0.18; both × size.
- `afkRails` dotted, life 0.12, at (m, mh): scale (0.11, 0.11, 1.9) × size, yaw, pitch 0.1, intensity 1.7,
  `Extra` (1.9 × size, 0.3, 30, 0).
- StarFlare at (m + 0.1 u, mh): `#fff3e2`, size 0.6 finisher / 0.42, life 0.1, hdr 2.0.
- The spent key: one Diamond spark at (m − 0.2 u, mh), velocity 2.2 n − 0.6 u on the ground and 2.6 up, key white,
  size 0.11, life 0.55, hdr 1.5, gravity 10, drag 0.6, spin 16 rad/s.
- L(team, 2.4, 1.7 finisher / 1.3, 0.16, 0.01, 3) at (m + 0.3 u, mh); L(`#ff5a3c`, 1.8, 0.8, 0.22, 0.01, 2) at
  (o + 0.9 u, 0.5).

### basicMeleeRelease `basicAttack.ts:97-116`
tablet = `Combo` mod 2 = 1 (second step, the screen arm on his left); side = −1 tablet / +1.
i = o + 1.05 u + 0.16 side n.
- Only if not `bStepped`: push on himself along −u: slide 0.05, tilt 0.07, life 0.26, attack 0.2.
- Kick (u, 4 px, 100 ms).
- Tablet: `afkPixels` grid, life 0.24, at (i, 0.95), half size 0.5 → 0.62, yaw, pitch π/2 − 0.5, intensity 1.8,
  `P1` = `Combo`, E0 6.
- Swat (first step): `afkRails` solid, life 0.18, at (i, 2.5) pointing straight down (yaw, pitch π/2): scale
  (0.34, 0.34, 2.4), intensity 1.9, `Extra` (2.4, 0.4, 24, 5).
- Both: `afkPlates` square ring, life 0.3, at (i, 0.07), half size 0.3 → 1.2, yaw, intensity 1.7, `Extra`
  (3, 8, 0, 1), ease 3.
- Both: `afkPixels` grid, life 0.3, at (i, 0.06), half size 0.95, yaw, intensity 1.3, `P1` = `Combo` + 3, E0 7.
- KeyChips(i, 0.5, u, 8, 4.5, team).
- L(team, 2.6, 1.5, 0.3, 0.012, 3) at (i, 0.7).

### basicHit `basicAttack.ts:118-156`
heavy = `bMelee` or `Combo` mod 3 = 2; size = 1.2 heavy / 1. p = t − 0.34 u.
- Ranged with a known shooter `Origin` s, and |p − s| > 1.6: `afkRails` from (s + 0.7 u, 1.86) to (p, th), life
  0.26 heavy / 0.2, width and height 0.13 × size, solid if heavy else dotted, intensity 1.7, `Extra`
  (length, 0.34, 34, 0).
- `afkPlates` brackets, life 0.4 heavy / 0.34, at (t, th), half size 0.76 × size, camera tilt, intensity 1.9,
  `Extra` (0.56, 3.5, 0.5, 0).
- `afkKeycaps` (accent key white), life 0.24, at (p, th): scale 0.4 × size, its height ending at 0.14 × size
  (width and depth stay), velocity 0.8 u, yaw, pitch −0.5, intensity 1.5, ease 4: the key goes down.
- StarFlare at (p, th): `#fff3e2`, size (0.8 melee / 1.0 ranged) × size, life 0.1, hdr 2.2.
- KeyChips(t, th, u, 12 heavy / 7, 6.5 heavy / 5, team).
- Melee only: `afkPlates` square ring, life 0.3, at (t, 0.07), half size 0.5 → 1.3, yaw, intensity 1.5, E0 4,
  ease 3.
- L(team, 3.0 heavy / 2.6, 1.9 heavy / 1.5, 0.3, 0.012, 4) at (p, th); L(`#ff5a3c`, 1.7, 0.9, 0.24, 0.012, 2) at
  (t + 0.5 u, 0.4).
- Push on the target along u: slide 0.24 heavy / 0.12, tilt 0.18 / 0.09, life 0.3 / 0.22, attack 0.2.
- Hit-stop 50 ms heavy / 28 ms.

## AfkCasts.cpp

**Ultimate first** (`AfkSelfDash.h`). Each of the four anticipation handlers starts with
`if (Beat.bUltimate) { CyberlaneAfkSelfAnticipation(Fx, Beat); return; }` and each of the four release handlers
with `if (Beat.bUltimate) { CyberlaneAfkSelfRelease(Fx, Beat); return; }`. `afk.projectile` has no such branch.

Constants: arm spread 0.34 m, arm height 1.8 m, mortar fall 26 m/s. reach = `Length` if > 0.2, else
max(3, |a − o|).

### castLineAnticipation `casts.ts:22-44`
- For side = −1, +1: `afkRails` dotted, life W + 0.04, at (o + 0.34 side n + 0.6 u, 1.0): scale
  (0.09, 0.09, reach − 0.6), yaw, intensity 1.0, `Extra` (reach − 0.6, 0.42, 9, 1.6).
- `afkPlates` brackets, life W + 0.12, at (o + reach u, 0.07), half size max(0.5, 0.5 `Width` + 0.2), yaw,
  intensity 1.3, `Extra` (0.8, 3.5, 0.45, 0).
- HL(team, 2.2, 0.7, ttl W) at (m, mh), tag 3000 + unit, priority 2 (set once; it lapses over the wind-up).

### castLineRelease `casts.ts:46-64`
- Push on himself along −u: slide 0.14, tilt 0.1, life 0.3. Kick (−u, 7 px, 130 ms).
- For side = −1, +1, with s = (o + 0.34 side n + 0.7 u, 1.8):
  - `afkRails` solid from s to (o + reach u, 1.0), life 0.3, width and height 0.3, intensity 2.0, `Extra`
    (length, 0.7, 46, 9).
  - `afkPlates` square ring, life 0.16, at s, half size 0.14 → 0.56, upright (yaw, pitch π/2), intensity 2.1,
    E0 3, E3 1, ease 3.
  - StarFlare at s: `#fff3e2`, size 0.6, life 0.1, hdr 2.1.
- For along = 0.25, 0.6, 0.95: L(team, 3.0, 1.5, 0.3, 0.012, 3) at (o + along × reach u, 0.9).

### projectile `casts.ts:66-76`
Every frame; x, h = `At`; s = `Origin` (first seen).
- `afkKeycaps` (accent key white), life 0.09, tag 40000 + id, at (x, h): scale 0.62, yaw of u +
  floor(9 × now) × π/2 (it turns in quarter steps nine times a second), pitch −0.6, intensity 1.5, E0 1.
- back = min(4.5, |x − s|); if back > 0.5: `afkRails` dotted, life 0.09, tag 50000 + id, at (x − back u, h): scale
  (0.14, 0.14, back − 0.4), yaw of u, intensity 1.5, `Extra` (back − 0.4, 0.36, −22, 0).
- HL(team, 2.6, 1.1, 0.09) at (x, h), tag 40000 + id, priority 2.
- With `bShed`: one Diamond spark at (x − 0.3 u, h), velocity −1.5 u and 0.6 up, key white with chance 0.5 else
  team, size 0.07, life 0.3, hdr 1.5, gravity 5, spin 10 rad/s.

### castConeAnticipation `casts.ts:78-91`
half = (`AngleDegrees` if > 1 else 70) × π / 360. range = `Radius` if > 0.2 else reach.
- For side = −1, +1: `afkRails` dotted, life W + 0.04, at (o, 0.3): scale (0.08, 0.08, range), yaw + half × side,
  intensity 1.0, `Extra` (range, 0.4, 8, 1.8).
- `afkPixels` grid, life W + 0.05, at (o, 0.05), half size range, yaw, intensity 0.8, `P1` 1, `Extra`
  (14, 1, 1, half): the wedge fills from its rim inward.

### castConeRelease `casts.ts:93-105`
- Push on himself along −u: slide 0.07, tilt 0.05, life 0.24. Kick (u, 5 px, 110 ms).
- For side = −1, +1: `afkRails` solid, life 0.22, at (o, 1.0): scale (0.24, 0.24, range), yaw + half × side,
  yaw spin −2 × half × side / 0.22 rad/s (each rail crosses to the other edge over its life), intensity 1.9,
  `Extra` (range, 0.6, 30, 0).
- `afkPixels` grid, life 0.34, at (o, 0.06), half size range, yaw, intensity 1.5, `P1` 2, `Extra` (14, 0, 1, half).
- L(team, 0.8 range, 1.7, 0.3, 0.012, 3) at (o + 0.55 range u, 0.9).

### castCircleAnticipation `casts.ts:107-116`
radius = max(1.2, `Radius`); size = 0.8 radius.
- `afkRails` dotted, life min(0.2, W), at (m, mh) pointing straight up: scale (0.16, 0.16, 7), intensity 1.6,
  `Extra` (7, 0.4, 40, 2.5).
- `afkPlates` brackets, life W + 0.1, at (a, 0.07), half size 1.05 radius, yaw, intensity 1.4, `Extra`
  (0.9, 3.5, 0.4, 0).
- `afkPlates` square ring, life W, at (a, 0.06), half size radius, yaw, intensity 0.8, `Extra` (2, 14, 1.2, 0).
- `afkKeycaps` (accent key white), life W, at (a, 26 W + 0.3 size): scale size, velocity 26 m/s downward, yaw + π/4,
  intensity 1.5, E0 1: the block is already falling and reaches 0.3 size at the release.

### castCircleRelease `casts.ts:118-138`
- Kick ((0, 1), 6 px, 140 ms).
- `afkKeycaps` (accent key white), life 0.34, at (a, 0.28 size): scale size → (1.12 size, 0.3 size, 1.12 size),
  velocity 0.5 size downward, yaw + π/4, intensity 1.8, ease 4: pressed flat.
- Two `afkPlates` square rings at (a, 0.07), half size 0.4 radius → radius × grow, intensity 1.8, E0 4, E3 1,
  ease 3: grow 1.25, life 0.42, yaw; grow 1.0, life 0.3, yaw + π/4.
- `afkPixels` grid, life 0.4, at (a, 0.06), half size radius, yaw, intensity 1.3, `P1` 4, `Extra` (12, 2, 1, 0).
- StarFlare at (a, 0.5): `#fff3e2`, size 1.3, life 0.12, hdr 2.3.
- For i = 0..3: A = yaw + i π/2, d = (sin A, cos A): KeyChips(a + 0.5 size d, 0.3, d, 5, 5.5, team).
- Embers at a: radius 0.8 radius, team, brick, `ScaledCount(8)`, life 0.9, base height 0.2.
- L(team, 1.6 radius, 2.2, 0.4, 0.012, 4) at (a, 0.8).

### castTargetAnticipation `casts.ts:140-150`
s = (o − 0.34 n + 0.6 u, 1.8) (his left, the screen arm).
- `afkRails` dotted from s to (a, 1.15), life W + 0.06, width and height 0.09, intensity 1.3, `Extra`
  (length, 0.3, 14, 2.2).
- `afkPlates` brackets, life W / 0.42 (so they are shut exactly when the wind-up ends), at (a, 1.15), half size
  1.5, camera tilt, intensity 1.6, `Extra` (0.5, 3.5, 0.5, 0).
- HL(team, 2.4, 0.6, ttl W) at (a, 1.2), tag 3000 + unit, priority 2.

### castTargetRelease `casts.ts:152-163`
s = (o + 0.34 n + 0.7 u, 1.8) (his right, the emitter arm).
- Push on himself along −u: slide 0.08, tilt 0.06, life 0.24. Kick (−u, 5 px, 110 ms).
- `afkRails` solid from s to (a, 1.15), life 0.28, width and height 0.26, intensity 2.0, `Extra`
  (length, 0.6, 44, 10).
- `afkPlates` square ring, life 0.3, at (a, 1.15), half size 0.8 → 1.05, camera tilt, intensity 2.0, E0 4, E3 1,
  ease 3.
- StarFlare at s: `#fff3e2`, size 0.55, life 0.1, hdr 2.1.
- L(team, 3.0, 1.9, 0.32, 0.012, 4) at (a, 1.1).

## AfkSelfDash.cpp

Values are written "self / ultimate". radius = max(2.2 / 3.2, `Radius`). Display height 3.75 m.

**Declarations (`AfkSelfDash.h`).** The two self recipes as functions, for `AfkCasts.cpp` and this file's own
handlers; "ultimate" in a recipe is `Beat.bUltimate` (`afkKit.ts:32, 41` pass the cast's flag).
```cpp
#pragma once
#include "CyberlaneFxRuntime.h"

/** The recipe "castSelfAnticipation" of fx/afk.md for this cast: the self values, or the ultimate's if Beat.bUltimate. */
void CyberlaneAfkSelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
/** The recipe "castSelfRelease" of fx/afk.md for this cast, likewise. */
void CyberlaneAfkSelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
```
`afk.castSelfAnticipation` and `afk.castSelfRelease` are these two functions, registered as they are.
`afk.castMoveAnticipation` starts with `if (Beat.bUltimate) { CyberlaneAfkSelfAnticipation(Fx, Beat); return; }`
and then plays the launch below; `afk.castMoveRelease` is `if (Beat.bUltimate) CyberlaneAfkSelfRelease(Fx, Beat);`
and nothing else.

### castSelfAnticipation `selfDash.ts:15-24`
- `afkPixels` grid, life W + 0.05, at (o, 0.05), half size radius, no yaw, intensity 0.9, `P1` 5, `Extra`
  (12 / 18, 1, 1, 0).
- `afkPlates` brackets, life W / 0.42, at (o, 0.07), half size radius, no yaw, intensity 1.5, `Extra`
  (0.42, 3.5, 0.4, 0).
- Ultimate only: `afkPixels` emote play (accent key white), life W + 0.7, at (o, 3.75), half size 0.3 → 0.62,
  camera tilt, intensity 2.0, E0 3, ease 5.
- HL(team, radius, 0.8, ttl W) at (o, 1.2), tag 3000 + unit, priority 3.

### castSelfRelease `selfDash.ts:26-55`
- Kick ((0, 1), 6 px / 10 px, 140 ms / 200 ms).
- Square fronts: `afkPlates` square ring at (o, 0.07), half size 0.5 → radius × grow, yaw = turn (in map axes,
  not relative to the aim), intensity 2.0, `Extra` (4, 10 if turn > 0 else 0, 1.5, 1), ease 2.6. Self: (grow 1.0,
  life 0.4, turn 0), (1.15, 0.52, π/4). Ultimate: (1.0, 0.46, 0), (1.18, 0.6, π/4), (1.34, 0.76, 0).
- `afkPixels` grid, life 0.5, at (o, 0.06), half size radius, intensity 1.3, `P1` 6, `Extra` (12 / 18, 2, 1, 0).
- keys = 4 / 8. For i = 0..keys − 1: A = 2π i / keys + π / keys, d = (sin A, cos A), k = o + 0.62 radius d:
  - `afkKeycaps` (accent key white), life 0.75, at (k, 0.1): scale 0.2 → 0.5 on all axes, velocity 2.0 up, yaw A
    with yaw spin π rad/s, intensity 1.5, ease 4.
  - KeyChips(k, 0.2, d, 3 / 4, 4.5, team).
- StarFlare at (o, 2.4): `#fff3e2`, size 1.0 / 1.6, life 0.14, hdr 2.4.
- Embers at o: radius 0.9 radius, team, brick, `ScaledCount(8 / 16)`, life 1.1, base height 0.2.
- L(team, 1.8 radius, 2.0 / 2.8, 0.5, 0.012, 5) at (o, 1.4); L(`#ff5a3c`, radius, 1.2, 0.7, 0.02, 3) at (o, 0.4).

### castMoveAnticipation `selfDash.ts:58-69`
- Push on himself along u: tilt 0.16 (no slide), life 0.3, attack 0.3.
- For side = −1, +1: `afkRails` solid, life 0.24, at (o + 0.34 side n − 0.35 u, 1.75): scale (0.26, 0.26, 1.9),
  yaw + π (backward), pitch 0.3 (downward), intensity 1.9, `Extra` (1.9, 0.3, 26, 6): the two thrusters.
- `afkPlates` square ring, life 0.3, at (o, 0.07), half size 0.4 → 1.1, yaw, intensity 1.6, `Extra` (4, 8, 0, 1),
  ease 3.
- Ghost of himself: team, accent key white, life 0.42, hdr 1.3 (the frame he leaves).
- L(team, 2.6, 1.6, 0.26, 0.012, 3) at (o − 0.8 u, 1.2).

### dash `selfDash.ts:71-79`
x = `At`, u = `Dir`.
- Every frame: HL(team, 2.4, 1.0, 0.1) at (x − 0.6 u, 1.3), tag 5000 + unit, priority 2.
- Only with `bEmit` (every 0.03 s):
  - `afkRails` dotted, life 0.34, at (x − 1.0 u, 0.1): scale (0.2, 0.05, 1.0), yaw of u, intensity 1.3, `Extra`
    (1.0, 0.4, 0, 0): a dashed track on the road.
  - For side = −1, +1: one Diamond spark at (x + 0.34 side n − 0.5 u, 1.7), velocity −3.5 u and 0.4 downward, key
    white for side +1 and team for side −1, size 0.09, life 0.3, hdr 1.7, gravity 2, drag 2, spin 8 rad/s.

## AfkReactions.cpp

Constants: break red `#ff3b4a`; emotes stand 1.0 m east of the figure (clear of its bar and name), normally
2.15 m up.

### Emote(at, height, glyph, half, life, colour) `reactions.ts:19-21` (file-local)
`afkPixels` emote with `Team` = colour and accent key white: half size 0.4 half → half, velocity 0.25 up, camera
tilt, intensity 1.9, E0 glyph, ease 6.

### programHit `reactions.ts:23-35`
heavy = `bUltimate` or `Shape` is line or circle; size = 1.2 heavy / 1.
- `afkPlates` brackets, life 0.36, at (t, th), half size 0.8 × size, camera tilt, intensity 1.9, `Extra`
  (0.56, 3.5, 0.5, 0).
- `afkKeycaps` (accent key white), life 0.26, at (t − 0.34 u, th): scale 0.44 × size, its height ending at
  0.15 × size, velocity 0.8 u, yaw, pitch −0.5, intensity 1.5, ease 4.
- StarFlare at (t − 0.34 u, th): `#fff3e2`, size 0.9 × size, life 0.1, hdr 2.2.
- KeyChips(t, th, u, 12 heavy / 8, 6.5 heavy / 5, team).
- L(team, 2.8, 1.9 heavy / 1.4, 0.3, 0.012, 3) at (t, th).
- Push on the target along u: slide 0.22 heavy / 0.12, tilt 0.16 / 0.08, life 0.26, attack 0.2.
- Hit-stop 50 ms heavy / 30 ms.

### takeHit `reactions.ts:37-47`
s, sh = `At`; u = the hit's direction; colour = the attacker's (`Team`).
- Push on himself along u: slide 0.18 heavy / 0.1, life 0.26, attack 0.2 (his clip throws the arms up).
- `afkPixels` grid with `Team` = attacker's colour and accent `#fff3e2`, life 0.26, at (s − 0.7 u, sh + 0.1), half
  size 0.52 heavy / 0.42, yaw toward the attacker (atan2(−u.x, −u.y)), pitch π/2 − 0.35, intensity 1.6, `P1` = now
  (a new pattern every hit), E0 5.
- KeyChips(s − 0.5 u, sh, u, 7 heavy / 4, 4, attacker's colour).
- Heavy only: Emote(s + 1.0 east, 2.15, alert, half 0.3, life 0.5, attacker's colour).
- L(attacker's colour, 2.0, 1.1, 0.22, 0.012, 2) at (s − 0.6 u, sh).

### kill `reactions.ts:49-58`
v = `At` (the fallen).
- Emote(v + 1.0 east, 1.9, dead, half 0.4, life 1.0, team).
- `afkPlates` square ring, life 0.6, at (v, 0.07), half size 0.5 → 2.0, yaw π/4, intensity 1.7, `Extra`
  (4, 10, 1, 1), ease 3.
- For i = 0..3: A = i π/2 + 0.4: KeyChips(v, 0.6, (sin A, cos A), 4, 4.5, team).
- L(team, 3.0, 1.6, 0.5, 0.02, 3) at (v, 1.0).

### death `reactions.ts:60-70`
- Emote(s + 1.0 east, 1.7, dead, half 0.4, life 1.3, team).
- `afkPixels` grid with accent `#ff3b4a`, life 1.1, at (s, 0.05), half size 1.6, intensity 1.0, `P1` 8, `Extra`
  (10, 2, 1, 0).
- `afkPlates` square ring with `Team` = `#ff3b4a`, life 0.7, at (s, 0.07), half size 1.5 → 0.7 (it closes),
  intensity 1.2, `Extra` (2, 12, −1.5, 0).
- For i = 0..3: A = i π/2: KeyChips(s, 1.3, (sin A, cos A), 5, 3, team).
- L(`#ff3b4a`, 2.6, 1.2, 0.6, 0.02, 2) at (s, 0.9).

### uplinkArrive, respawn `reactions.ts:72-79`
The same recipe for both (`afkKit.ts:56`); c = `At`.
- `afkRails` solid, life 0.4, at (c, 9) pointing straight down: scale (0.7, 0.7, 9), intensity 1.9, `Extra`
  (9, 0.8, 40, 5): a column comes down.
- `afkPlates` brackets, life 0.7, at (c, 0.07), half size 1.8, intensity 1.7, `Extra` (0.55, 3.5, 0.45, 0).
- `afkPixels` grid, life 0.5, at (c, 0.06), half size 1.5, intensity 1.3, `P1` 9, `Extra` (10, 0, 1, 0).
- Emote(c + 1.0 east, 2.15, smile, half 0.3, life 0.8, team).
- L(team, 3.4, 2.0, 0.5, 0.012, 4) at (c, 1.2).

### uplinkDepart `reactions.ts:81-89`
- `afkRails` solid, life 0.42, at (c, 0.1) pointing straight up: scale (0.8, 0.8, 10), intensity 2.0, `Extra`
  (10, 0.8, 46, 6).
- `afkPlates` square ring, life 0.5, at (c, 0.07), half size 1.3 → 2.2, intensity 1.8, E0 4, E3 1, ease 3.
- Four `afkKeycaps` (accent key white), life 0.5, at (c + (±0.9, ±0.9), 0.3) (the four corners): scale 0.34,
  velocity 6 up, yaw spin 2π rad/s, intensity 1.5.
- StarFlare at (c, 1.6): `#fff3e2`, size 1.4, life 0.14, hdr 2.4.
- L(team, 3.6, 2.3, 0.45, 0.012, 4) at (c, 1.4).

### uplinkBreak, uplinkStart `reactions.ts:91-95, 124-128`
`afk.uplinkStart` plays this same recipe (see Unsettled).
- `afkPlates` square ring with `Team` = `#ff3b4a`, life 0.4, at (c, 0.07), half size 1.3 → 1.7, intensity 1.6,
  `Extra` (4, 12, 3, 0).
- Emote(c + 1.0 east, 2.15, alert, half 0.3, life 0.5, `#ff3b4a`).
- KeyChips(c, 1.6, direction (0, 1) (south), 6, 3, team).

### uplinkChannel `reactions.ts:101-122`
Every frame; c = `At`, P = `Progress`, An = `Anticipation`; lit = 1.1 + 0.6 P + 0.5 An.
- `afkPlates` progress, life 0.1, tag 2000 + unit, at (c, 0.07), half size 1.3, intensity lit, `Extra`
  (P, 3, 0, 0).
- For each of the sockets `socket_muzzle`, `socket_screen` that exists (k = 0, 1 counting the found ones):
  `afkRails` dotted, life 0.1, tag 2100 + 2 × unit + k, at the socket's position, pointing straight up: scale
  (0.1, 0.1, reach) with reach = 1.2 + 2.2 P + 3 An, intensity lit, `Extra` (reach, 0.3, 4 + 10 P, 0): the antenna
  pair.
- HL(team, 2.8, 0.5 + 0.8 P, 0.1) at (c, 1.4), tag 2000 + unit, priority 2.
- With `bMote`: one Diamond spark from a random point of the frame's outline (one of the four sides at 1.25 m
  from c, a random place within ±1.25 m along it), height 0.1, velocity 1.6 + 2.2 P straight up, key white with
  chance 0.3 else team, size 0.08, life 0.7, hdr 1.6, gravity −0.5, drag 0.4, spin 5 rad/s.

## Fixed and free

- `AfkKit.cpp`: fixed: accent, socket, empty `replaces`, cut-in image and tag, the mote interval. Free: nothing.
- `AfkPools.cpp` and the four `.ush`: fixed: counts, orders, shapes, the three plate pictures with their
  timings (closed at 42 % of life, flash 36–64 %), line widths in screen pixels, the pixel patterns with their
  dark middle (nothing inside 0.62 of the radius for patterns 1 and 2), the four glyphs bit for bit, dash and
  pulse shares (55 %, 30 %), the keycap's triangle and rim, hard edges, the factors over figures (plates 0.3,
  pixels 0.15, rails 0.4, keycaps 0.55; the emote none). Free: glow of the key-white cores, real light on the
  keycap's faces, depth fade against the road.
- `AfkPalette.cpp`: fixed: colours, tags, the chips' count, colours, sizes and gravity. Free: more chips at
  high quality, their tumbling.
- `AfkBasicAttack.cpp`: fixed: sizes, lives, reach 1.05 m, swat on step 1 and tablet on step 2, the recoil and
  lean of his body, kicks, the hit's push and hit-stop, the line from 1.86 m. Free: light strength, shading,
  extra chips.
- `AfkCasts.cpp`: fixed: the arms' start points (0.34 m aside, 1.8 m up, left arm paints, right arm fires),
  every length, width, life, scroll and growth, the mortar block landing exactly at the release, the brackets
  shut at the wind-up's end, the sweep crossing the whole cone in 0.22 s, pushes and kicks. Free: shading,
  light response, extra embers.
- `AfkSelfDash.cpp`: fixed: radii (at least 2.2 / 3.2), 2 / 3 fronts, 4 / 8 keys at 0.62 of the radius, the
  display at 3.75 m, the thrusters, one ghost, kicks. Free: shading, extra embers and chips.
- `AfkReactions.cpp`: fixed: which glyph answers which event, the emote 1.0 m east, the red of break and death,
  pushes, hit-stops, the progress frame of 1.3 m half size and its clockwise fill, the antenna pair on the two
  sockets. Free: shading, light response, extra chips.

## Unsettled

- Limits of the browser kit: the manipulator arms are rigid pieces, so an arm cannot aim its head apart from its
  boom and the chop lands close to his chest; the effect carries the reach (the swat line and shock at 1.05 m).
  The effect start points here are fixed offsets from `Origin`, not the arms' sockets. No team light on the
  figure. Sync with the clips and the kit's frame rate are unmeasured. Some beats have no sound.
- Line widths are in screen pixels, with pixel floors kept to the rim; the glyphs stand beside the figure; his
  striped hand trails are off.
- **`uplinkStart` plays the break** (`reactions.ts:124-128`): everything that is not depart or arrive goes to
  the break recipe, and the tracker also raises "start". So the red frame and the alert glyph show when a
  channel begins. The code holds.
- **Comments against code:** `casts.ts:3` names `ultimate.ts` and `dash.ts`; both are in `selfDash.ts`.
  `afkKit.ts:19` says ground plates lie under the figures' rings
  in draw order and "the rest is drawn with the shared strokes"; the code gives plates order 8.6 and pixels 6.5
  and uses no shared pool. `shaders.ts:187` says the keycap fades over its last third; the code fades from
  t = 0.68. In each case the code holds.
- The cast hold lights (line, target, self) are set once with a time-to-live of the wind-up and fall linearly
  from the first frame; they are not refreshed.
- Tags are a base number plus the unit or projectile id (1000, 2000, 2100, 3000, 5000, 40000, 50000). Ranges of
  two different uses can meet in one pool when ids lie 1000 or more apart (prep plate 1000 + unit against Uplink
  frame 2000 + unit in `afkPlates`); the code does not guard against it.
- Not determinable from the code: which draw order the team rings have against orders 6.5 and 8.6; the cut-in's
  accent, focus and glyph (none set; the interface's defaults apply).
