# HALO: effect kit

Frame: `../Fx.md`. Reference: `G/haloFx/` (`G/` = `packages/client/src/game/`). Units in this sheet
are the code's: metres, seconds, radians; the files convert (`CyberlaneCoords`, degrees for `FRotator`).
Ground axes as in `Fx.md` section 4: `u` the aim's unit vector, `n` = (u.y, −u.x), heights above the road.
A mesh's local axes: X to its right, Y up, Z forward; yaw `ry` = atan2(u.x, u.y) turns local +Z onto `u`; rotation
order yaw `ry`, pitch `rx`, roll `rz`. Map +y (south) is toward the match camera.

**Identity.** HALO is a pop idol on a stage: everything is a thin clean line with a cobalt sheath and a silver-white
core over a sheer body in the team colour. Signature elements: the sound-wave line (a sine with one overtone),
concentric sound rings of which the second is always broken (off centre, with a gap), equaliser bars, cobalt
follow-spots, the coiled microphone cable from wrist to mic drawn every frame, the harmonic ribbon the mic's head
leaves in every gesture, his autograph as kill seal, a barcode and a flatline at his death. His sparks are stage
glitter (small silver streaks, team-coloured diamonds), never fire.

**Palette.** Cobalt `#2f5bff` (`HALO_COBALT`): the `Accent` of every instance, the sheath of every line, every
second ring, the spot's body, most lights. Silver `#e4ecff` (`HALO_SILVER`): sparks, star flares, ember accent. The
shaders' silver core is the linear constant `SILVER` = (0.86, 0.92, 1.0), multiplied by 1.7 to 3.0 so only the core
blooms. Team colour (`Team`, passed through `electricTeam`, see Pools): the sheer body under a wave, every other
ring, the overtone line, bar bodies, the ground pool inside rings, the second light of most beats; on `takeHit` the
team slot carries the **attacker's** colour. Break red `#ff3b5c`: the broken Uplink only. White core of the shared
spark burst `#fff3e2` (every ninth spark). Spot core white (1, 1, 1) × 1.5.

**Kit registration** (`HaloKit.cpp`): `Accent` `#2f5bff`; `PrepSocket` `socket_hand_r`; `Replaces` = `shotBolt`,
`handTrails`, `respawnColumn`; cut-in: image `art/vfx/gen/halo/cutin_halo.webp`, tag `HALO // ENCORE`, accent
`#6f8dff`, focus `42% 50%`, glyph none (the interface's default spinner is shown, see Unsettled).

**Shared layer for this figure** (profile `G/figureFx/halo.ts`, accent there `#9ec4ff`): the shot bolt is replaced
(would be style 5, length 1.85, width 0.44, wake 1.95 × 0.14; not drawn, the projectile's ball is hidden). Hand
trails are replaced (would be style 4: ranged 0.28 s, width 0.24, horizontal, radius 1.25, height 1.38, span 140°,
side bias −0.26; melee 0.20 s, width 0.15, radius 0.88, height 0.78, span 92°, bias −0.55; not drawn). The respawn
column is replaced by `halo.respawn`. Still drawn by the shared layer: the basic impact (kind wave, scale 1.10,
life 0.26 s, with ring) and the passive (charge scale 0.85, arc style 4, arc width 0.17, arc jitter 0.22).

## Pools

Nine pools of the kit and one shared pool. None uses the ground fade; none samples the noise except
`CornerBrackets`. All premultiplied alpha as in `Fx.md` 5.1. Per-instance parameters as `Fx.md` 5.2: `T` age 0..1,
`P1`, `Intensity` (the helpers' `hdr`), `Mode`, `Extra` = (x, y, z, w). Each pool is one `.ush` under
`Shaders/Halo/` and one registration in `HaloPools.cpp` (`G/haloFx/draw.ts:29-39`, shapes
`G/haloFx/geometries.ts`, shaders `G/haloFx/shaders.ts`, `stageShaders.ts`).

Common to all shaders:
- `electricTeam(c)`: mx = max channel, mn = min channel; pure = max(c − 0.92·mn, 0); result = pure × (mx / max
  channel of pure) (or c if that is below 1e-4); if result.r > 2·result.g and result.b > 1.5·result.g then
  result.b = min(1, result.b × 1.38). "team" below always means this.
- `line(f, px)`: coverage of a line of half-width `px` screen pixels around f = 0: w = max(length(ddx f, ddy f),
  1e-5); 1 − smoothstep(px − 0.75, px + 0.75, |f| / w).
- `hash1(n)` = fract(sin(n × 127.1) × 43758.5453).
- Output: colour × `Intensity` × alpha, alpha; pixels below alpha 0.012 are discarded unless stated.
- "figure factor f": alpha × lerp(f, 1, open), open = 1 away from figures, 0 on a body or inside a team ring
  (`Fx.md` 5.4). "body factor f": the same with bodies only, team rings do not count.

### HaloWave (`halo:wave`): count 64, order 8.9
Shape: flat strip in the ground plane, 4 vertices (−0.5, 0, 0), (0.5, 0, 0), (0.5, 0, 1), (−0.5, 0, 1); UV.x = z
(along), UV.y = x + 0.5 (across). Scale = (width, 1, length).
Parameters: `P1` wave cycles along the strip, `Mode` 0 pulse, 1 pluck, 2 held, 3 flatline; `Extra.x` amplitude (share
of the half width), `.y` overtone strength, `.z` packet length (pulse, share of the strip).
Shader: u = UV.x, v = 2·UV.y − 1. ends = sin(πu)^0.55; env = ends; flow = Time × 5.5.
- pulse: head = T × (1 + packet); back = head − packet; present = smoothstep(back − 0.02, back + 0.6·packet, u) ×
  smoothstep(head + 0.015, head − 0.03, u); env ×= 0.35 + 0.65·smoothstep(back, head, u).
- pluck: env ×= exp(−3.2·T); present = 1 − smoothstep(0.7, 1, T); flow = T × 34.
- held: present = 1 (lives as long as it is refreshed).
- flatline: env ×= 1 − smoothstep(0.08, 0.62, T); present = 1 − smoothstep(0.78, 1, T).
phase = 2π·P1·u − flow; y1 = amp·env·sin(phase); y2 = 0.42·amp·env·overtone·sin(2·phase + 1.3).
Layers, in this order (each `col = lerp(col, c, k)`, `a = max(a, …)`): body between axis and line (v between 0 and
y1): team × 0.9, alpha 0.22; overtone line `line(v − y1 − y2, 1.1)` (only if overtone ≥ 0.01): team × 1.2, alpha
0.85; sheath `line(v − y1, 3.6)`: Accent × 1.5, alpha 0.8; core `line(v − y1, 1.3)`: SILVER × 2.1, alpha 1; axis
`line(v, 0.8)` × 0.35: team, mixed by axis × (1 − a), alpha axis × 0.5. Alpha × present. Figure factor 0.08, on the
core line 0.5 (lerp(0.08, 0.5, core)).

### HaloRings (`halo:rings`): count 30, order 8.6
Shape: flat square in the ground plane, corners (±1, 0, ±1), UV = ((x + 1)/2, (z + 1)/2); forward is +Z. Scale =
(radius, 1, radius).
Parameters: `P1` ring count (1 to 6), `Mode` 0 burst, 1 held, 2 fronts, 3 progress, 4 closing; `Extra.x` span of the
fronts in radians (mode 2) or progress 0..1 (mode 3), `.y` angle of the gap, `.z` line weight (at least 0.4), `.w`
strength of the light pool inside.
Shader, modes 0, 1, 2, 4: p = 2·UV − 1. For ring i = 0 … count − 1:
- local = clamp(T·(1 + 0.16·count) − 0.16·i, 0, 1); held: local = fract(Time × 0.9 − i / count).
- grow = 1 − (1 − local)^2.6; closing: grow = 1 − grow. radius = lerp(0.1, 0.96, grow) × (1 − 0.035·i).
- Ring 1 (the second) is the broken one: its centre is offset by (0.045, −0.03) and it is open around the angle
  `Extra.y`: cut = smoothstep(0.26, 0.4, |wrap(ang − gap)|), ang = atan2(q.x, q.y) (0 = forward, positive to the
  right), wrap to ±π. Fronts: every ring × smoothstep(span/2, span/2 − 0.12, |ang|).
- life of a ring = (local > 0.001) × (1 − smoothstep(0.7, 1, local)); held: sin(π·local).
- thick = weight × lerp(2.6, 1.2, local) pixels; sheath = `line(r − radius, thick + 1.8)`, core = `line(r − radius,
  0.55·thick)`, both × cut × life.
- Sheath colour: even i Accent × 1.45, odd i team × 1.15, alpha 0.82. Core: SILVER × 2.1, mixed fully on even
  rings and by 0.45 on odd ones; alpha core.
Light pool: pool = `Extra.w` × (1 − smoothstep(0, 0.95, |p|)) × (1 − T); colour += team × 0.6 × pool × (1 − a);
a = max(a, 0.3·pool). Fade: 1 − smoothstep(0.55, 1, T); none in held.
Mode 3, progress: r = |p|, ang = fract(atan2(p.x, p.y) / 2π) (clockwise from forward). track = `line(r − 0.9, 1.0)`;
fill = `line(r − 0.9, 2.4·weight)` where ang ≤ progress; tip = fill × smoothstep(progress − 0.05, progress, ang);
ticks = `line(r − 0.9, 5.0)` × (fract(16·ang + 0.05) ≥ 0.9) × 0.6. Colour team × 0.8 × (track + ticks), alpha
0.5·(track + ticks); fill Accent × 1.5, alpha 0.9; tip SILVER × 2.2, alpha 1. No fade.
All modes: figure factor 0.14.

### HaloBars (`halo:bars`): count 8, order 8.8
Shape: 28 upright flat bars on the unit circle. Bar i: a = 2π·i/28, half = π/28; a quad from (sin(a − half), 0,
cos(a − half)) to (sin(a + half), 0, cos(a + half)), height 0 to 1. UV.x = i … i + 0.999 across the bar, UV.y =
height. Scale = (radius, height, radius).
Parameters: `P1` bar count (28), `Mode` 0 beat, 1 level, 2 flatline; `Extra.x` level (share of the row that is
live), `.y` 1 = mound envelope instead of smile.
Shader: idx = floor(UV.x), across = fract(UV.x), h = UV.y, s = (idx + 0.5)/count. smile = 0.34 + 0.66·|2s − 1|^1.4;
mound = 0.25 + 0.75·(1 − |2s − 1|)^1.2; envelope = mound if `Extra.y` ≥ 0.5 else smile. dance = 0.55 + 0.45·sin(Time
× (7 + 5·hash1(idx)) + 2.4·idx). level = envelope × dance.
- beat: level ×= smoothstep(0, 0.16, T − 0.06·hash1(idx + 3)) × (1 − smoothstep(0.62, 0.96, T + 0.08·hash1(idx + 7))).
- level: live = (s ≤ `Extra.x`); level = lerp(0.07, level, live).
- flatline: level = lerp(level, 0.035, smoothstep(0.05, 0.55, T)); fade = 1 − smoothstep(0.75, 1, T).
level = max(level, 0.03). bar = smoothstep(0.14, 0.2, across) × smoothstep(0.86, 0.8, across); body = bar × (h ≤
level); cap = bar × smoothstep(0.045, 0, |h − level|). Discard if (body + cap) × fade < 0.02.
Colour: lerp(team × 0.45, lerp(team, Accent × 1.3, 0.5), smoothstep(0, max(level, 0.05), h)); dead bars (level
mode) team × 0.35; cap SILVER × 2.0 on live bars. Alpha = max(body × lerp(0.3, 0.74, live), cap × lerp(0.4, 1,
live)) × fade. Body factor 0.12.

### HaloBarRow (`halo:barRow`): count 6, order 8.8
Shape: 17 upright bars in a row along X from −1 to 1 at z = 0, each 2/17 wide, height 0 to 1; UVs as HaloBars.
Scale = (half width, height, 1). Shader: the same text as HaloBars (`P1` = 17); the kit always sets `Extra.y` = 1
(mound).

### HaloSpot (`halo:spot`): count 12, order 8.4
Shape: open cone (no caps), radius 1 at height 0, radius 0.12 at height 1, 28 segments around, 1 along. UV.x
around, UV.y = height. Scale = (radius, height, radius).
Parameters: `P1` 1 = held (no fade over the life), `Mode` strength of the light shafts, `Extra.x` 0..1 dims the cone.
Shader: h = UV.y; facing = |normal · view direction|. depth = facing^1.6; core = facing^5; edge = smoothstep(0.1,
0.24, facing) × smoothstep(0.46, 0.3, facing). shafts = 0.75 + 0.25·sin(2π·9·UV.x + 0.7·Time) × `Mode`. along =
smoothstep(0, 0.06, h) × lerp(0.45, 1, h) × (1 − smoothstep(0.5, 1, h)) (it fades out toward the lamp). wisp = 0.6 +
0.4·sin(2π·3·UV.x − 0.9·Time)·sin(2π·7·UV.x + 0.5·Time + 20h); haze = smoothstep(0.2, 0, h) × smoothstep(0, 0.02, h)
× wisp. fade = smoothstep(0, 0.12, T) × (1 − smoothstep(0.6, 1, T)), or 1 when held. lit = (1 − `Extra.x`) × fade.
a = (0.22·depth·shafts·along + 0.3·edge·along + 0.3·haze) × lit. Body factor 0.35. Discard below 0.008.
Colour: cobalt = Accent × 1.5; lerp(cobalt, white × 1.5, 0.85·core); then lerp(…, cobalt × 1.3, edge × (1 − core));
then lerp(…, lerp(cobalt, team, 0.35) × 1.2, 0.6·haze). Output colour × Intensity × a with alpha **0.3·a** (mostly
added light: the figure inside stays the picture).

### HaloSign (`halo:sign`): count 4, order 6.5
Shape: the autograph as a ribbon in the ground plane inside a box 2 wide. Centre line: Catmull-Rom through the 13
points (x, z): (−0.94, 0.76), (−0.74, 0.52), (−0.76, 0.10), (−0.60, −0.38), (−0.24, −0.76), (−0.12, −0.58), (−0.26,
−0.14), (−0.52, 0.30), (−0.88, 0.36), (−0.98, 0.29), (−0.48, 0.10), (0.32, −0.18), (1.00, −0.42); +z is toward the
camera, so it reads upright. Point at t in 0..1: f = clamp(t)·12, i = min(11, floor f), s = f − i, p0 = P[max(0,
i − 1)], p1 = P[i], p2 = P[i + 1], p3 = P[min(12, i + 2)], value = 0.5·(2·p1 + (p2 − p0)·s + (2·p0 − 5·p1 + 4·p2 −
p3)·s² + (3·p1 − p0 − 3·p2 + p3)·s³). 150 segments (151 vertex pairs); at u = i/150 the normal is perpendicular
to point(u + 1/150) − point(u − 1/150); half width = 0.5 × 0.07 × (0.45 + 0.55·sin(π·min(1, 1.15u))^0.6). UV.x = u,
UV.y 0 and 1 across.
Parameters: `P1` share of the life the writing takes (at least 0.05).
Shader: pen = T / P1; written = smoothstep(pen + 0.004, pen − 0.01, UV.x); nib = written × smoothstep(pen − 0.07,
pen, UV.x) × (pen ≤ 1.05); across = |2·UV.y − 1|; core = smoothstep(0.55, 0.3, across); edge = smoothstep(1, 0.8,
across); fade = 1 − smoothstep(0.72, 1, T). Alpha = written × edge × fade; figure factor 0.2. Colour: lerp(Accent ×
1.4, SILVER × 1.9, core), then lerp(…, SILVER × 3.0, nib).

### HaloArc (`halo:arc`): count 12, order 8.85
Shape: flat band in the ground plane around the origin, 162° (0.9π) wide, centred on +Z, inner radius 0.8, outer
1, 56 segments: at j/56, a = (j/56 − 0.5)·0.9π, vertices (0.8·sin a, 0, 0.8·cos a) and (sin a, 0, cos a). UV.x
from the −X end (tail) to the +X end (tip), UV.y 0 inner, 1 outer.
Parameters: `P1` coils (cable) or cycles (ribbon) along the band, `Mode` 0 cable, 1 ribbon; `Extra.x` ≥ 0.5 = held,
`Extra.y` width of a held cord.
Shader: u = UV.x, v = 2·UV.y − 1. reach = 1.04·smoothstep(0, 0.3, T), or 1.04 when held; lead = smoothstep(reach,
reach − 0.04, u).
- Mode 1, ribbon: fade = 1 − smoothstep(0.5, 1, T); ends = sin(πu)^0.5; y = 0.55·ends·sin(2π·P1·u − 22·T). Body
  between 0 and y: team × 0.9, alpha 0.24; edge lines `line(|v| − 0.92, 0.9)` × 0.6: team × 1.15 mixed by edge ×
  (1 − a), alpha 0.7·edge; sheath `line(v − y, 3.4)`: Accent × 1.5, alpha 0.8; core `line(v − y, 1.3)`: SILVER × 2.1,
  alpha 1. Alpha × lead × fade.
- Mode 0, cable: let = 1.05·smoothstep(0.45, 1, T), or −1 when held; span = lead × smoothstep(let − 0.02, let +
  0.05, u); taper = lerp(0.72, 0.36, u), or `Extra.y` when held; cord = smoothstep(taper, taper − 0.12, |v|); wind =
  fract(u·P1 + 0.35·v); groove = smoothstep(0, 0.18, wind) × smoothstep(1, 0.82, wind); shine = smoothstep(0.25, 0,
  |v + 0.12|) × groove; tip = smoothstep(reach − 0.07, reach, u) × lead (0 when held). Colour: lerp(Accent × 0.35,
  Accent × 1.25, groove), then SILVER × 1.7 by 0.8·shine, then SILVER × 2.6 by tip. Alpha = cord × span ×
  lerp(0.92, 1, groove). Team rim (not when held): smoothstep(0.1, 0, ||v| − 0.7|) × span × (1 − smoothstep(0.5,
  0.9, T)): team × 1.2 mixed by rim × (1 − a), alpha 0.8·rim.
Figure factor 0.2; 0.7 when held. No beat emits mode 0 on this pool (see Unsettled).

### HaloCable (`halo:cable`): count 24, order 8.87
Shape: the strip of HaloWave. Scale = (0.15, 1, length). Shader: the same text as HaloArc; always emitted with
`Mode` 0, `Extra.x` = 1 (held), so: full length, no tip, no team rim, cord width `Extra.y`, figure factor 0.7.

### HaloCode (`halo:code`): count 4, order 6.4
Shape: the strip of HaloWave. Shader: cell = floor(46·UV.x); bar = (hash1(cell) ≥ 0.46) × (0.08 ≤ UV.x ≤ 0.92);
frame = (0.1 ≤ UV.y ≤ 0.9); scan = smoothstep(0.06, 0, |UV.x − 1.5·T|); fade = smoothstep(0, 0.08, T) × (1 −
smoothstep(0.6, 1, T)). Alpha = max(0.85·bar·frame·fade, scan·frame·fade); figure factor 0.15. Colour: lerp(SILVER ×
1.1, SILVER × 2.6, scan), then lerp(…, Accent × 1.3, 0.25·(1 − scan)).

### CornerBrackets (shared pool `cornerBrackets`): count 6, order 9.0, samples the noise
Registered once by the shared layer, not by `HaloPools.cpp`; described here because `HaloLock.cpp` draws with it
(`G/sudoFx/sudoFxManager.ts:112, 133`, `G/sudoFx/geometries.ts:404-429`, shader `BEAM_FRAG`
`G/sudoFx/shaders.ts:226-261`).
Shape: four corner brackets of a square in the local XY plane (z = 0; upright, facing ±Z), corners at (±1, ±1).
Each corner (sx, sy) has two bars, 0.07 thick (0.035 to each side of its axis): from (sx, sy) to (sx − 0.42·sx,
sy) and from (sx, sy) to (sx, sy − 0.42·sy). 8 bars, 4 vertices each. UV.x 0.2 at the corner end, 0.8 at the free
end; UV.y 0 and 1 across.
Parameters: `P1` 0 = held, 1 = snap that collapses to its line. HALO uses 0.
Shader: along = UV.x, across = |2·UV.y − 1|; flow = Noise(1.8·along − 3.1·Time, 0.9·UV.y).r. collapse = 1 (P1 < 0.5)
or 1 − smoothstep(0.25, 1, T). ends = smoothstep(0, 0.03, along) × smoothstep(1, 0.97, along). width = lerp(0.45,
1, along) × collapse × (0.86 + 0.28·flow). sheath = smoothstep(width, 0.86·width, across) × ends; hot line =
smoothstep(0.30·width, 0.16·width, across) × ends. Discard sheath < 0.02. acc = `fieryAccent(Accent)`: pure =
max(c − 0.86·min channel, 0) rescaled to the original max channel. Colour: lerp(team × (0.5, 0.32, 0.66), team ×
1.15, smoothstep(0.95·width, 0.70·width, across)); then acc × 1.35 by smoothstep(0.55·width, 0.42·width, across) ×
(flow ≥ 0.35); then (1.0, 0.94, 0.88) × 2.4 by the hot line. Alpha = 0.92·sheath × body factor lerp(0.15, 0.5,
line).

## Files

| File | Registers | Answers to |
|---|---|---|
| `HaloKit.cpp` | the kit (`CYBERLANE_REGISTER(Kit, Halo)`) | `G/haloFx/haloKit.ts:21-76` |
| `HaloPools.cpp` | `halo:wave`, `halo:rings`, `halo:bars`, `halo:barRow`, `halo:spot`, `halo:sign`, `halo:arc`, `halo:cable`, `halo:code` and `Shaders/Halo/{Wave,Rings,Bars,BarRow,Spot,Sign,Arc,Cable,Code}.ush`; `halo:barRow` has the shader text of `halo:bars` and `halo:cable` that of `halo:arc` (one fragment shader each in the browser, `draw.ts:32-33, 36, 38`), so the files of barRow and cable include the other pool's file and return its function (`Fx.md` 5.3); not `cornerBrackets`, which is `shared:cornerBrackets` of `Runtime/SharedPools.cpp` | `G/haloFx/draw.ts:29-39`, `geometries.ts:1-143`, `shaders.ts`, `stageShaders.ts` |
| `HaloDraw.{h,cpp}` | helper, no beat | `G/haloFx/draw.ts:9-27, 41-299` |
| `HaloMic.{h,cpp}` | `halo.figure`; the mic memory other files read | `G/haloFx/micFx.ts:1-135` |
| `HaloCountIn.{h,cpp}` | helper, no beat (called by every cast file) | `G/haloFx/countInFx.ts:17-40` |
| `HaloBasicAttack.cpp` | `halo.basicPrep`, `halo.basicWindup`, `halo.basicRangedRelease`, `halo.basicMeleeRelease`, `halo.basicShot`, `halo.basicHit` | `G/haloFx/basicAttackFx.ts:12-127` |
| `HaloLine.cpp` | `halo.castLineAnticipation`, `halo.castLineRelease`, `halo.projectile` | `G/haloFx/lineFx.ts:9-47` |
| `HaloCone.cpp` | `halo.castConeAnticipation`, `halo.castConeRelease` | `G/haloFx/coneFx.ts:8-35` |
| `HaloDrop.cpp` | `halo.castCircleAnticipation`, `halo.castCircleRelease` | `G/haloFx/dropFx.ts:10-39` |
| `HaloLock.cpp` | `halo.castTargetAnticipation`, `halo.castTargetRelease` | `G/haloFx/lockFx.ts:10-43` |
| `HaloEncore.{h,cpp}` | `halo.castSelfAnticipation`, `halo.castSelfRelease`; the ultimate of every shape through its header: `CyberlaneHaloEncoreAnticipation`, `CyberlaneHaloEncorePeak` | `G/haloFx/encoreFx.ts:11-50` |
| `HaloSlide.cpp` | `halo.castMoveAnticipation`, `halo.castMoveRelease`, `halo.dash` | `G/haloFx/slideFx.ts:10-37` |
| `HaloProgramHit.cpp` | `halo.programHit` | `G/haloFx/programHitFx.ts:18-43` |
| `HaloUplink.cpp` | `halo.uplinkChannel`, `halo.uplinkBreak`, `halo.uplinkDepart`, `halo.uplinkArrive`, `halo.respawn` | `G/haloFx/uplinkFx.ts:14-87`, `haloKit.ts:75` |
| `HaloReactions.cpp` | `halo.takeHit`, `halo.kill`, `halo.death` | `G/haloFx/reactionFx.ts:10-53` |

**Order inside every cast beat** (`haloKit.ts:40-58`). Anticipation: first `HaloCountIn(kind, bUltimate)`; then, if
`bUltimate` (whatever the shape) or the shape is Self, `CyberlaneHaloEncoreAnticipation`; else the shape's own recipe.
Release: first move the muzzle with `HaloAtMic`; then, if `bUltimate` or Self, `CyberlaneHaloEncorePeak` with the cast's
`Radius`; else the shape's own recipe. So `HaloLine.cpp`, `HaloCone.cpp`, `HaloDrop.cpp`, `HaloLock.cpp` and
`HaloSlide.cpp` each start with this branch. `halo.uplinkStart` is not registered (nothing is drawn).

Notation in the recipes: `O` the caster's ground point, `M` the muzzle (ground point and height `M.h`), `A` the aim
point, `T` the target or contact point with height `th`; "X + 0.8u, h 0.5" is a ground point and a height. Helper
calls are those of `HaloDraw`; parameters not written have the defaults given there. `Glints(at, count, speed, dir
(ground vector; up component), spread, size)`.

## HaloDraw.cpp

Constants: `RING_BARS` 28, `ROW_BARS` 17, `RING_FACE_CAMERA` 0.6632 rad (38°: 90° minus the camera's pitch of 52°),
`RING_TURN` 0.5 rad, `GLINT_SIZE` 0.6, `CABLE_WIDTH` 0.15 m, `CABLE_HOLD` 0.08 s. Every helper emits with `Team` =
the given team colour and `Accent` = cobalt.

### AimOf(dx, dy) `draw.ts:51-56`
l = length or 1; u = (dx, dy)/l; n = (u.y, −u.x); yaw = atan2(u.x, u.y).

### Wave(life, at, h, yaw, length, width, team, opts) `draw.ts:75-91`
HaloWave at (at, h): scale (width, 1, max(0.05, length)), no scale change; `ry` = yaw, `rx` = −pitch (default 0),
`rz` = roll (default 0); `P1` = max(1, length × perMetre) (perMetre default 0.75); `Intensity` hdr (default 1.15);
`Mode` (default pluck); `Extra` = (amp default 0.8, overtone default 1, packet default 0.45, 0); tag optional. The
strip starts at `at` and runs `length` along the yaw.

### GroundRings(life, at, radius, team, opts) `draw.ts:112-137`
HaloRings at (at, h default 0.09): scale from (from·radius, 1, from·radius) to (radius, 1, radius) (`from` default
1), ease default 2.2 or `easePower`; `ry` = opts.yaw (default 0); `P1` count (default 3); `Intensity` (default 1.1);
`Mode` (default burst); `Extra` = (span default 0, gapAt default 0.9, weight default 1, pool default 0); tag optional.

### StandingRings(life, at, h, yaw, radius, team, opts) `draw.ts:144-146`
As GroundRings at height h, with `ry` = sin(yaw) × 0.5 and `rx` = 0.6632: the quad faces the match camera (its
normal 38° off vertical toward map +y) and turns at most 0.5 rad toward a shot along the lane. Rings that faced
the shot squarely were edge-on.

### Spot(life, at, radius, height, team, opts) `draw.ts:163-179`
HaloSpot at (at, h 0.02): scale from (radius, height, radius) to (radiusEnd default radius, height, radiusEnd),
ease 2.0; `rx` = leanX, `rz` = leanZ (defaults 0); `P1` = 1 if held else 0; `Intensity` (default 1.0); `Mode` =
shafts (default 1); `Extra.x` = dim (default 0); tag optional.

### BarRing(life, at, radius, height, team, opts) `draw.ts:190-202`
HaloBars at (at, h 0.03): scale (radius, height, radius); `ry` = yaw (default 0); `P1` = 28; `Intensity` (default
1.1); `Mode` (default beat); `Extra.x` = level (default 1); tag optional.

### BarRow(life, at, halfWidth, height, team, opts) `draw.ts:205-218`
HaloBarRow at (at, h 0.03): scale (halfWidth, height, 1); `ry` = yaw (default 0); `P1` = 17; `Intensity` (default
1.1); `Mode` (default flatline); `Extra` = (level default 1, 1, 0, 0); tag optional.

### Arc(life, at, h, yaw, radius, team, opts) `draw.ts:233-249`
HaloArc at (at, h): side = +1 (default, sweeps from his left to his right) or −1; scale from (side·0.9·radius, 1,
0.9·radius) to (side·radius, 1, radius), ease 3.0 (a negative X scale mirrors the band); `ry` = yaw; `rz` = bank ×
side (default 0); yaw spin = swing × side / max(0.05, life) rad/s (default 0); `P1` turns (default 18);
`Intensity` (default 1.15); `Mode` (default cable).

### Glints(at, h, team, count, speed, dir, size = 1) `draw.ts:252-254`
`SparkBurst` at (at, h) with streak colour silver `#e4ecff` and diamond colour team (so: every third spark a team
Diamond, every ninth white `#fff3e2`, the rest silver Streaks), count `ScaledCount(count)`, speed, direction and
cone spread as given, size scale = size × 0.6, HDR 1.9.

### SpanOf(a, b), WaveBetween(life, a, b, width, team, opts) `draw.ts:264-276`
SpanOf: d = b − a; flat = length(d.x, d.z); yaw = atan2(d.x, d.z); pitch = atan2(d.y, flat); length = |d|.
WaveBetween = Wave from a (its height a.y) with that yaw, length and pitch.

### CablePiece(a, b, team, tag, thick, hdr) `draw.ts:282-299`
Nothing if the span is shorter than 0.02. HaloCable at a, life 0.08, scale (0.15, 1, length), `ry` = yaw, `rx` =
−pitch; `P1` = length × 26 (26 windings per metre); `Intensity` hdr; `Mode` 0; `Extra` = (1, 0.3 + 0.6·clamp(thick,
0, 1), 0, 0); held under `tag`.

## HaloMic.cpp

Sockets: head `socket_hand_r` (the grille), grip `mic` (the mic's own bone), wrist `rightHand`. Constants: cable
length 1.7 m, in the fist below 0.25 m, ribbon step 0.05 m, ribbon life 0.24 s, fresh 0.25 s. Per unit it keeps:
`seenAt`, where he stands, `head`, `laid` (where the ribbon's last piece ended), `laidAt`, `ribbonUntil`,
`ribbonWidth` (start 0.3), `prepAt`. The header declares the five functions below for the other files.

### SwingRibbon(unit, now, seconds, width = 0.3) `micFx.ts:67-71`
`ribbonUntil` = max(`ribbonUntil`, now + seconds); `ribbonWidth` = width.

### NotePrep, SawPrep `micFx.ts:74-80`
NotePrep sets `prepAt` = now. SawPrep is true while now − `prepAt` < 0.4.

### MicHeadOf(unit, now), MicHeadNear(x, y, now, within = 1.2) `micFx.ts:83-101`
MicHeadOf: the remembered head if seen within the last 0.25 s, else none. MicHeadNear: the head of the HALO whose
standing point is nearest to the ground point and nearer than `within`, among those seen within 0.25 s.

### CableSag(apart, length = 1.7) `micFx.ts:60-64`
0 if apart ≥ length; else min(0.32, 0.2 × sqrt(length² − apart²)).

### halo.figure `micFx.ts:104-135`
Every drawn frame. If the head socket is missing: nothing.
- fresh = (now − `seenAt` < 0.25); then `seenAt` = now and the standing point is stored.
- Ribbon, only if now < `ribbonUntil` and fresh: if now − `laidAt` > 0.25, `laid` = the previous frame's head (no
  piece); else if the head moved ≥ 0.05 m from `laid`: `WaveBetween(0.24, laid, head, ribbonWidth)` with mode
  pluck, perMetre 2.2, amp 0.75, hdr 1.2 (overtone 1), and `laid` = head. In both cases `laidAt` = now.
- `head` is stored.
- Cable, only if grip and wrist sockets exist: apart = distance grip to wrist; nothing below 0.06. thrown =
  clamp((apart − 0.25)/0.5, 0, 1); sag = CableSag(apart) × (0.35 + 0.65·thrown); mid = midpoint with its height
  lowered by sag, at least 0.05; taut = apart/1.7; hdr = 0.8 + 0.5·thrown; thick = 0.15 + 0.85·max(thrown, taut).
  `CablePiece(wrist, mid, tag 7000 + 2·unit)` and `CablePiece(mid, grip, tag 7001 + 2·unit)`.

## HaloCountIn.cpp

### HaloCountIn(cast, kind, bUltimate) `countInFx.ts:17-34`
Gesture table (seconds the ribbon runs past the release, ribbon width): line 0.10, 0.30; cone 0.20, 0.42; circle
0.06, 0.30; target 0.10, 0.26; self 0.40, 0.36; move: none. An ultimate uses the self row. Without a row: nothing.
With `w` = `Windup`:
- `SwingRibbon(unit, now, w + after, width)`.
- StarFlare at M, silver, size 0.75, life w + 0.04, HDR 2.4.
- StandingRings(life w + 0.04, M, yaw, radius 0.85): mode closing, count 3, weight 1.3, hdr 1.5.
- GroundRings(life w + 0.06, O, radius 1.45): mode closing, count 2, weight 1.2, hdr 1.35, gapAt = yaw.
- At M: L(cobalt, 2.6, 1.5, w + 0.1, 0.6·w, 3).

### HaloAtMic(cast, now) `countInFx.ts:37-40`
If `MicHeadOf(unit, now)` exists, the cast's muzzle (ground point and height) becomes that head; else unchanged.

## HaloBasicAttack.cpp

Constants: collar height 1.5, arm height 1.28, whip before 0.12 s, whip after 0.12 s, mic out 0.8 m, pulse length
1.7 m. step = `Combo` mod 3; finisher = step 2.

### basicPrep `basicAttackFx.ts:24-30`
p = clamp(`Progress`, 0, 1). `NotePrep`; `SwingRibbon(0.1, width 0.26)`.
- StandingRings(life 0.09, M, yaw 0, radius 0.34 − 0.1p): mode held, count 2, hdr 0.9 + 0.5p, weight 0.8, tag
  1000 + unit.
- At M: HL(cobalt, 2.0, 0.6p, 0.08; priority 1), tag 1000 + unit.

### basicWindup `basicAttackFx.ts:67-71`
Melee only (`bMelee`); ranged draws nothing. releaseIn = `Until` − now.
- Push the attacker along u: slide 0.24, tilt 0.12, as `pushPeakingIn(releaseIn, 0.22)`: rise = max(0.02,
  releaseIn); life = rise + 0.22; attack share = rise / (rise + 0.22).
- `SwingRibbon` with width 0.34 until now + max(0, releaseIn − 0.12) + 0.24 (the ribbon is allowed from this
  moment on; it is laid only while the mic's head moves, so in effect from 0.12 s before the hit to 0.12 s after).

### basicRangedRelease `basicAttackFx.ts:33-51`
side = −1 on step 1, else +1.
- Push the shooter along −u: slide 0.06 (finisher 0.10), tilt 0.05 (0.08), life 0.2, attack 0.25.
- `SwingRibbon(0.08, width 0.26)`.
- Only if not `SawPrep` (another player's HALO): Arc(life 0.3, O, h 1.39, yaw − 0.95·side, radius 0.95): side,
  mode ribbon, turns 3.5, bank −0.22, swing 0.5.
- StandingRings(life 0.24 (finisher 0.3), M + 0.12u, M.h, yaw, radius 0.6 (0.85)): count 2 (3), from 0.3, gapAt
  1.2·side.
- StarFlare at M, silver, size 0.5 (0.7), life 0.1, HDR 2.0.
- Glints at M: 6 (10), speed 5.5, dir (u; 0.25), spread 0.6, size 0.8.
- Finisher only: GroundRings(life 0.42, O, radius 1.5): count 2, from 0.35, weight 0.8.
- At M: L(cobalt, 2.4, 1.1 (1.5), 0.26, 0.015, 3). At O + 0.8u, h 0.5: L(team, 1.9, 0.8, 0.3, 0.02, 2).

### basicShot `basicAttackFx.ts:57-64`
Every frame at the shot's head H (height h). length = 1.7 (finisher 2.295); tag = 20000 + 2·(`Id` mod 4000).
- Wave(life 0.07, H − length·u, h, yaw, length, width 0.46 (finisher 0.62)): mode held, perMetre 1.3, amp 0.85, hdr
  1.2 (1.4), tag.
- StandingRings(life 0.07, H, h, yaw, radius 0.26 (0.34)): mode held, count 1, weight 0.9, hdr 1.2, tag + 1.
- At H: HL(cobalt, 2.0, 0.9 (1.2), 0.08; priority 2), tag.

### basicMeleeRelease `basicAttackFx.ts:74-94`
backhand = `Combo` odd; side = +1 on a backhand, else −1.
- If not `bStepped`: push along u, slide 0.1, tilt 0.08, life 0.24, attack 0.2.
- `SwingRibbon(0.12, width 0.34)`.
- head = `MicHeadOf`. If it exists and its distance in front of him ((head − O) · u) is below 0.8: the mic is still
  coiling; only at O + 1.2u, h 1.1: L(cobalt, 2.5, 1.2, 0.34, 0.06, 3), and stop (the crack is drawn on the hit).
- Tip = head, or without one O + 1.4u at h 1.28.
- StandingRings(life 0.22, tip, yaw, radius 0.5): count 2, from 0.25, weight 0.8, gapAt = side.
- StarFlare at tip, silver, size 0.55, life 0.1, HDR 2.1.
- Glints at tip: 7, speed 6.5, dir (0.5u + side·n; 0.3), spread 0.6, size 0.8.
- At tip: L(cobalt, 2.5, 1.4, 0.34, 0.015, 3).

### basicHit `basicAttackFx.ts:100-127`
heavy = melee or finisher (the code's rule; it holds over the beat's `bHeavy`); scale = 1.2 heavy, else 1.0.
Contact P = T − 0.34u at height th. Melee with a known shooter place: if `MicHeadNear(shooter)` exists and lies
within 1.1 m (on the ground) of T, P = that head with height max(0.5, head height).
- StandingRings(life 0.3 (heavy 0.36), P, yaw, radius 0.95·scale (melee 0.8·scale)): count 3 (heavy 4), from 0.22,
  gapAt 0.9 on even `Combo`, −0.9 on odd.
- StarFlare at P, silver, size 1.1·scale (melee 0.9·scale), life 0.11 (heavy 0.13), HDR 2.3.
- Glints at T, th: 13 (heavy 20), speed 8.0 (9.5), dir (u; 0.28), spread 0.8, size 1.2·scale.
- Heavy only: GroundRings(life 0.4, T, radius 1.25): count 2, from 0.4, weight 0.8.
- Embers at T, radius 1.0, colour team, accent silver, `ScaledCount`(3 (heavy 5)), life 0.7, base height 0.4.
- At P: L(cobalt, 2.6 (heavy 3.0), 1.6 (1.9), 0.34, 0.015, 4). At T + 0.6u, h 0.42: L(team, 1.8, 1.0, 0.28, 0.015, 3).
- Push the target along u: slide 0.12 (heavy 0.24), tilt 0.09 (0.18), life 0.22 (0.3), attack 0.2.
- Hit-stop on the target: 28 ms (heavy 50 ms).

## HaloLine.cpp

**First in every handler of this file** ("Files", order inside every cast beat; `HaloCountIn.h`, `HaloEncore.h`):
an anticipation handler calls `HaloCountIn` and then, `if (Beat.bUltimate)`,
`CyberlaneHaloEncoreAnticipation(Fx, Beat)` and returns; a release handler moves the muzzle with `HaloAtMic`
and then, `if (Beat.bUltimate)`, calls `CyberlaneHaloEncorePeak(Fx, Beat)` with that beat and returns. A
per-frame handler (`projectile`, `dash`) has no such branch.

Shot height 1.12. laneLength = max(3, `Length` if > 0.2 else distance O to A).

### castLineAnticipation `lineFx.ts:16-21`
life = w + 0.14.
- Push the caster along −u: slide 0.05, tilt 0.08, life w + 0.08, attack 0.85.
- Spot(life + 0.2, O, radius 1.25, height 5.2): radiusEnd 0.85, hdr 1.4.
- Wave(life, M, h 1.12, yaw, laneLength − 0.6, width max(0.5, 0.9·`Width`)): mode held, perMetre 0.9, amp 0.3,
  overtone 0, hdr 0.75 (no tag: it stands for its life).

### castLineRelease `lineFx.ts:24-37`
- Push along u: slide 0.26, tilt 0.2, life 0.38, attack 0.2. Kick (u, 5 px, 110 ms).
- Wave(0.42, M, h 1.12, yaw, laneLength − 0.5, width max(1.0, 1.5·`Width`)): mode pluck, perMetre 0.55, hdr 1.35.
- Three StandingRings, i = 0, 1, 2 at shares 0.22, 0.50, 0.78 of laneLength: delay 0.05·i, life 0.34, at O +
  share·laneLength·u, h 1.12, yaw, radius 1.05 − 0.14·i (1.05, 0.91, 0.77): count 2, from 0.3, gapAt 1.4 for i = 1,
  else −0.8.
- StarFlare at M, silver, size 1.1, life 0.12, HDR 2.4.
- Glints at M: 14, speed 9, dir (u; 0.2), spread 0.45, size 1.
- At O + 1.4u, h 1.1: L(cobalt, 2.8, 1.7, 0.32, 0.015, 3). After 0.06 s at O + 0.6·laneLength·u, h 0.9: L(team,
  2.4, 1.2, 0.3, 0.02, 2).

### projectile `lineFx.ts:40-47`
Every frame at the shot's place H (height h), first seen at S. length = clamp(distance S to H + 0.3, 0.4, 4.5).
- Wave(0.1, H − length·u, h, yaw, length, width 0.7): mode held, perMetre 1.0, amp 0.7, hdr 1.2, tag 2000 + `Id`.
- StandingRings(0.1, H, h, yaw, radius 0.5): mode held, count 2, weight 0.9, tag 2200 + `Id`.
- At H: HL(cobalt, 2.4, 1.4, 0.09; priority 2), tag 2000 + `Id`.
- On `bShed`: Glints at H − 0.4u, h: 1, speed 2.5, dir (−u; 0.3), spread 0.9, size 0.7.

## HaloCone.cpp

**First in every handler of this file** ("Files", order inside every cast beat; `HaloCountIn.h`, `HaloEncore.h`):
an anticipation handler calls `HaloCountIn` and then, `if (Beat.bUltimate)`,
`CyberlaneHaloEncoreAnticipation(Fx, Beat)` and returns; a release handler moves the muzzle with `HaloAtMic`
and then, `if (Beat.bUltimate)`, calls `CyberlaneHaloEncorePeak(Fx, Beat)` with that beat and returns. A
per-frame handler (`projectile`, `dash`) has no such branch.

R = max(1.5, `Radius`); span = clamp(`AngleDegrees`, 20, 170) in radians.

### castConeAnticipation `coneFx.ts:13-18`
- Push along −u: slide 0.05, tilt 0.06, life w + 0.08, attack 0.85.
- GroundRings(w + 0.12, O, R): mode fronts, count 1, from 0.96, span, yaw, weight 0.7, hdr 0.8.
- At M: L(cobalt, 2.2, 0.9, w + 0.1, 0.8·w, 2).

### castConeRelease `coneFx.ts:21-35`
- Push along u: slide 0.12, tilt 0.12, life 0.34, attack 0.25. Kick (u, 4.5 px, 110 ms).
- GroundRings(0.62, O, R): mode fronts, count 4, from 0.5, span, yaw, gapAt 0.3, pool 0.5, hdr 1.25, h 0.12.
- After 0.03 s, at chest height: GroundRings(0.5, O, 0.94·R): mode fronts, count 2, from 0.5, span 0.9·span, yaw,
  weight 0.7, hdr 0.9, h 1.1.
- StarFlare at M, silver, size 0.9, life 0.12, HDR 2.2.
- Five glint bursts, i = 0 … 4: a = yaw + (i/4 − 0.5) × 0.9·span; at O + 1.2·(sin a, cos a), h 1.1: 4, speed 8, dir
  ((sin a, cos a); 0.2), spread 0.4, size 0.9.
- At O + 0.45·R·u, h 1.0: L(cobalt, max(2.6, 0.7·R), 1.6, 0.4, 0.02, 3).

## HaloDrop.cpp

**First in every handler of this file** ("Files", order inside every cast beat; `HaloCountIn.h`, `HaloEncore.h`):
an anticipation handler calls `HaloCountIn` and then, `if (Beat.bUltimate)`,
`CyberlaneHaloEncoreAnticipation(Fx, Beat)` and returns; a release handler moves the muzzle with `HaloAtMic`
and then, `if (Beat.bUltimate)`, calls `CyberlaneHaloEncorePeak(Fx, Beat)` with that beat and returns. A
per-frame handler (`projectile`, `dash`) has no such branch.

R = max(0.8, `Radius`). Landing reach 1.3 m.

### castCircleAnticipation `dropFx.ts:13-18`
- Spot(w + 0.3, A, radius 1.15·R, height 6): radiusEnd 0.5·R, hdr 1.4.
- GroundRings(w + 0.1, A, R): mode closing, count 2, weight 0.7, hdr 0.85.
- At A, h 0.8: L(cobalt, 2.4, 0.9, w + 0.12, 0.8·w, 2).

### castCircleRelease `dropFx.ts:20-39`
- Push along u: lift 0.22, tilt 0.12, slide 0.06, life 0.38, attack 0.3. Kick ((0, 1), 5.5 px, 120 ms).
- GroundRings(0.6, A, R): count 4, from 0.3, gapAt yaw + 0.8, pool 1, hdr 1.3, h 0.1.
- After 0.04 s: BarRing(0.95, A, radius 0.97·R, height min(2.2, 0.9 + 0.35·R)): mode beat, hdr 1.2, yaw.
- Strike point I: the muzzle's ground point (after `HaloAtMic`: where the mic lies) if its height is below 0.6
  and it is within 1.3 m of A; else A.
- GroundRings(0.3, I, 0.9): count 2, from 0.15, weight 1.2, hdr 1.4, h 0.11.
- StarFlare at I, h 0.3, silver, size 1.5, life 0.14, HDR 2.6.
- Glints at I, h 0.2: 22, speed 8.5, dir (0; 1), spread 1.3, size 1.2.
- Embers at A, radius 0.8·R, team, accent silver, `ScaledCount`(8), life 0.9, base height 0.3.
- At A, h 0.7: L(cobalt, max(3, 1.3·R), 2.2, 0.5, 0.015, 4). After 0.1 s at A, h 0.4: L(team, max(2.4, R), 1.0,
  0.7, 0.05, 2).

## HaloLock.cpp

**First in every handler of this file** ("Files", order inside every cast beat; `HaloCountIn.h`, `HaloEncore.h`):
an anticipation handler calls `HaloCountIn` and then, `if (Beat.bUltimate)`,
`CyberlaneHaloEncoreAnticipation(Fx, Beat)` and returns; a release handler moves the muzzle with `HaloAtMic`
and then, `if (Beat.bUltimate)`, calls `CyberlaneHaloEncorePeak(Fx, Beat)` with that beat and returns. A
per-frame handler (`projectile`, `dash`) has no such branch.

Lock tilt 0.21 rad. Target height 1.15.

### castTargetAnticipation `lockFx.ts:13-30`
life = w + 0.25.
- Spot(life, A, radius 1.5, height 5.6): radiusEnd 0.8, hdr 1.4.
- GroundRings(w + 0.08, A, 1.5): mode closing, count 3, weight 0.8, gapAt yaw.
- CornerBrackets at A, h 1.15, life: scale from (1.25, 1.25, 1) to (0.82, 0.82, 1), ease 3; `rx` −0.5, `rz` 0.21;
  `P1` 0; `Intensity` 1.05; team, accent cobalt.
- At A, h 1.0: L(cobalt, 2.2, 1.0, life, 0.8·w, 2).

### castTargetRelease `lockFx.ts:32-43`
dist = ground distance M to A; v = unit vector M to A with its own yaw `yawL`.
- Push the caster along −u: slide 0.08, tilt 0.06, life 0.26, attack 0.25. Kick (u, 4.2 px, 100 ms).
- If dist > 1.2: Wave(0.34, M, M.h, yawL, dist − 0.4, width 0.6): mode pluck, perMetre 0.8, hdr 1.3.
- StandingRings(0.34, A − 0.3v, h 1.15, yawL, radius 1.1): count 3, from 0.2, gapAt 1.1.
- GroundRings(0.4, A, 1.3): count 2, from 0.5, pool 0.8.
- StarFlare at A, h 1.15, silver, size 1.2, life 0.12, HDR 2.4.
- Glints at A, h 1.15: 14, speed 8, dir (v; 0.3), spread 0.9, size 1.
- At A, h 1.15: L(cobalt, 2.8, 1.8, 0.34, 0.015, 4).

## HaloEncore.cpp

Lamps as (x, z, leanX, leanZ) per metre of stand-off, in map axes (x east, z = map y; none toward +y, the camera's
side): (−1, −0.75, −0.2, −0.3), (1, −0.75, −0.2, 0.3), (−0.55, −1.15, −0.32, −0.16), (0.55, −1.15, −0.32, 0.16).
Values below: self cast, ultimate in brackets.

**Declarations (`HaloEncore.h`).** The two recipes of this section as functions, for `HaloLine.cpp`,
`HaloCone.cpp`, `HaloDrop.cpp`, `HaloLock.cpp`, `HaloSlide.cpp` and this file's own handlers; "ultimate" in a
recipe is `Beat.bUltimate` (`haloKit.ts:43, 52` pass the cast's flag). They read `Origin` (O), `Windup` (w),
`Radius`, `Team` and `Source` of the beat and neither its muzzle nor its aim.
```cpp
#pragma once
#include "CyberlaneFxRuntime.h"

/** The recipe "castSelfAnticipation" of fx/halo.md for this cast: the self values, or the ultimate's if Beat.bUltimate. */
void CyberlaneHaloEncoreAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
/** The recipe "castSelfRelease" of fx/halo.md for this cast (R from Beat.Radius), likewise. */
void CyberlaneHaloEncorePeak(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
```
`halo.castSelfAnticipation` is `HaloCountIn` followed by `CyberlaneHaloEncoreAnticipation`;
`halo.castSelfRelease` is `HaloAtMic` followed by `CyberlaneHaloEncorePeak`.

### castSelfAnticipation (also the anticipation of every ultimate) `encoreFx.ts:19-30`
Lamps: the first two (ultimate: all four); stand-off 1.6 (2.3).
- Per lamp: Spot(w + 0.5, O + stand·(x, z), radius 0.7 (0.95), height 4.4 (5.2)): leanX = −leanX, leanZ = −leanZ
  of the table, radiusEnd 0.5 (0.7), hdr 0.75 (0.85), shafts 1.4.
- GroundRings(w + 0.1, O, 1.8 (2.6)): mode closing, count 2 (4), weight 0.8.
- Push the caster, direction (0, 1): lift 0.08 (0.16), life w + 0.1, attack 0.9.
- At O, h 1.6: L(cobalt, 2.6 (3.4), 0.9 (1.3), w + 0.2, 0.7·w, 3).
- StarFlare at O, h 2.3, silver, size 0.6 (0.9), life w + 0.06, HDR 2.2.

### castSelfRelease (also the release of every ultimate) `encoreFx.ts:33-50`
R = max(1.6 (3), `Radius`).
- Kick ((0, 1), 4 (7) px, 110 (150) ms).
- GroundRings(0.55 (0.8), O, R): count 3 (5), from 0.25, gapAt 2.2, pool 0.6 (1), hdr 1.3, h 0.1.
- After 0.03 s: BarRing(0.8 (1.3), O, radius 0.98·R, height 1.4 (2.4)): mode beat, hdr 1.25.
- Ultimate only: after 0.1 s BarRing(1.0, O, radius 0.55·R, height 1.1): mode beat, hdr 0.95, yaw 0.11; and per
  lamp of all four: Spot(0.9, O + 2.3·(x, z), radius 0.7, height 5.6): leanX = 0.6·leanX, leanZ = 0.6·leanZ of the
  table, radiusEnd 1.1, hdr 0.8, shafts 1.6.
- StarFlare at O, h 2.4, silver, size 1.1 (1.8), life 0.16, HDR 2.8.
- Glints at O, h 1.6: 18 (46), speed 7 (10), dir (0; 1), spread 1.5, size 1.2.
- Embers at O, radius 0.8·R, team, accent silver, `ScaledCount`(8 (22)), life 1.2, base height 0.4.
- At O, h 1.4: L(cobalt, max(4, 1.1·R), 1.9 (2.8), 0.5 (0.8), 0.015, 5). After 0.12 s at O, h 0.5: L(team, max(3,
  R), 1.2, 0.9, 0.06, 3).

## HaloSlide.cpp

**First in every handler of this file** ("Files", order inside every cast beat; `HaloCountIn.h`, `HaloEncore.h`):
an anticipation handler calls `HaloCountIn` and then, `if (Beat.bUltimate)`,
`CyberlaneHaloEncoreAnticipation(Fx, Beat)` and returns; a release handler moves the muzzle with `HaloAtMic`
and then, `if (Beat.bUltimate)`, calls `CyberlaneHaloEncorePeak(Fx, Beat)` with that beat and returns. A
per-frame handler (`projectile`, `dash`) has no such branch.

Launch hold 0.5 s. Floor height 0.1.

### castMoveAnticipation `slideFx.ts:13-21`
life = w + 0.5. (`HaloCountIn` draws nothing for a move that is not an ultimate.)
- Push the caster along −u, starting at now + w: tilt 0.24, life 0.36, attack 0.2.
- Kick (u, 3.5 px, 100 ms).
- Ghost of the caster: team, accent cobalt, life, HDR 1.4.
- GroundRings(0.7·life, O, 1.3): count 2, from 0.4, weight 0.8.
- At O, h 0.8: L(cobalt, 2.4, 1.5, life, 0.015, 4).

### castMoveRelease `slideFx.ts:24-31`
E = O + `DashLength`·u.
- Ghost of the caster with the colours swapped: team slot cobalt, accent slot team; life 0.34, HDR 1.2.
- Wave(0.5, O, h 0.1, yaw, `DashLength`, width 1.1): mode pulse, perMetre 0.7, amp 0.7, packet 0.9, hdr 1.2.
- After 0.08 s: GroundRings(0.46, E, 1.5): count 3, from 0.3, gapAt yaw + π.
- After 0.08 s at E, h 0.7: L(team, 2.2, 1.2, 0.4, 0.03, 3).

### dash `slideFx.ts:34-37`
Every frame at the figure's place X.
- At X, h 0.4: HL(cobalt, 2.2, 1.3, 0.09; priority 2), tag 3000 + unit.
- On `bEmit`: Glints at X − 0.3u, h 0.12: 2, speed 3.5, dir (−u; 0.5), spread 0.7, size 0.7.

## HaloProgramHit.cpp

### programHit `programHitFx.ts:18-43`
Look by shape (ultimate first, whatever the shape):

| | reach m | rings | life s | glints | speed | light peak | floor ring |
|---|---|---|---|---|---|---|---|
| ultimate | 1.0 | 3 | 0.32 | 8 | 8.5 | 1.1 | yes |
| line | 1.35 | 4 | 0.36 | 22 | 12 | 1.9 | no |
| cone | 1.05 | 3 | 0.32 | 10 | 9.5 | 1.3 | no |
| circle | 0.95 | 3 | 0.30 | 10 | 9 | 1.3 | yes |
| target | 1.1 | 3 | 0.32 | 12 | 9.5 | 1.4 | no |
| any other | 1.0 | 3 | 0.30 | 10 | 9.5 | 1.2 | no |

P = T − 0.34u at th.
- StandingRings(life, P, yaw, reach): count rings, from 0.22, gapAt 0.9.
- With a floor ring: GroundRings(life + 0.1, T, 1.25·reach): count 2, from 0.4, weight 0.8.
- StarFlare at P, silver, size 0.9·reach, life 0.12, HDR 2.3.
- Glints at T, th: count, speed, dir (u; 0.28), spread 0.85, size 1.2.
- At P: L(cobalt, 2.8, light peak, 0.34, 0.015, 4).
- Push the target along u: slide 0.22 (ultimate 0.16), tilt 0.16 (0.12), life 0.28, attack 0.2.
- Hit-stop on the target: 50 ms (ultimate 44 ms).

## HaloUplink.cpp

Stage radius 1.9. Break red `#ff3b5c`. Hold 0.1 s. Mote interval: 0.03 s while `Anticipation` > 0, else 0.11 s
below a `Progress` of 0.5 and 0.06 s from there on.

### uplinkChannel `uplinkFx.ts:30-57`
p = `Progress`, ant = `Anticipation`, X the figure's place. All held, redrawn every frame.
- Spot(0.1, X, radius 1.25 − 0.55·ant, height 6.5): held, hdr 0.85 + 0.35p + 0.6·ant, shafts 1.2, tag 4000 + unit.
- GroundRings(0.1, X, 1.9): mode progress, span p, weight 1 + ant, hdr 1.05 + 0.4·ant, tag 4100 + unit.
- BarRing(0.1, X, radius 1.596, height 0.9 + 0.5·ant): mode level, level = min(1, 1.08·max(0, p) + 0.04), hdr 1.0 +
  0.3·ant, tag 4200 + unit.
- At X, h 1.5: HL(cobalt, 2.6, 0.9 + 0.5p + 0.6·ant, 0.09; priority 4), tag 4000 + unit.
- On `bMote`: one Diamond spark; a = random angle. From the mic if socket `socket_hand_r` exists: at the socket
  + 0.1 up; else at X + 1.52·(sin a, cos a), h 0.2. Velocity (0.5·sin a, 1.6 + random 0..1.4 + 2·ant up, 0.5·cos a);
  colour silver or team (even chance); size 0.07, life 0.7, HDR 1.7, gravity −0.4, drag 0.6.

### uplinkDepart `uplinkFx.ts:60-68`
- Spot(0.3, X, radius 0.7, height 9): radiusEnd 0.05, hdr 2.0, shafts 0.
- GroundRings(0.5, X, 2.85): count 3, from 0.5, gapAt 2.4, hdr 1.2.
- BarRing(0.5, X, 1.596, height 1.4): mode flatline, hdr 1.1.
- After 0.1 s: HaloCode at X + (−1.0, +0.5) (map x, y), h 0.07, life 1.0: scale (0.5, 1, 2.0), `ry` π/2,
  `Intensity` 1.0.
- StarFlare at X, h 1.3, silver, size 1.5, life 0.12, HDR 2.5.
- Glints at X, h 1.2: 16, speed 7, dir (0; 1), spread 0.9, size 1.
- At X, h 1.4: L(cobalt, 3.0, 2.2, 0.3, 0.01, 4).

### uplinkArrive and respawn `uplinkFx.ts:71-79`
The same recipe for both beats (`respawn` at the base pad).
- Spot(0.7, X, radius 0.2, height 7): radiusEnd 1.3, hdr 1.5, shafts 1.4.
- GroundRings(0.55, X, 1.9): count 3, from 0.2, gapAt 0.7, pool 0.8, hdr 1.2.
- After 0.05 s: BarRing(0.75, X, 1.596, height 1.3): mode beat, hdr 1.1.
- After 0.05 s: StarFlare at X, h 1.3, silver, size 1.4, life 0.14, HDR 2.5.
- Glints at X, h 0.3: 14, speed 6, dir (0; 1), spread 1.2, size 1.
- Embers at X, radius 1.52, team, accent silver, `ScaledCount`(8), life 1.1, base height 0.2.
- At X, h 1.4: L(cobalt, 2.8, 2.0, 0.6, 0.02, 4).

### uplinkBreak `uplinkFx.ts:82-87`
Team slot = break red for the meshes.
- BarRing(0.5, X, 1.596, height 1.1, red): mode flatline, hdr 1.0.
- BarRow(0.55, X + (0, +0.9), half width 1.3, height 0.8, red): mode flatline, hdr 1.0.
- `SparkBurst` at X, h 1.1: streaks red, diamonds team, `ScaledCount`(10), speed 7, no direction (radial), size
  scale 1.0, HDR 1.6.
- At X, h 1.0: L(red, 2.4, 1.2, 0.34, 0.015, 2).

## HaloReactions.cpp

Sign: writing 0.55 s, life 1.7 s, half width 1.5 m.

### takeHit `reactionFx.ts:15-25`
u = direction attacker to him; `Team` = the attacker's colour; S his struck point at height sh.
- Push him along u: slide 0.12 (heavy 0.2), tilt 0.08 (0.14), life 0.26, attack 0.2.
- I = S − guard·u, guard 0.8 (heavy 0.95), at sh.
- StandingRings(0.26 (0.32), I, yaw, radius 0.7 (0.9), attacker's colour): count 2 (3), from 0.3, gapAt −1.2,
  weight 0.9.
- StarFlare at I, silver, size 0.55 (0.8), life 0.1, HDR 2.0.
- `SparkBurst` at I: streaks attacker's colour, diamonds silver, `ScaledCount`(6 (10)), speed 6, dir (−u; 0.4),
  spread 1.0, size scale 0.9, HDR 1.6 (not the Glints helper: sizes are not × 0.6).
- At I: L(attacker's colour, 2.0, 1.1 (1.4), 0.28, 0.015, 3).

### kill `reactionFx.ts:28-43`
V the victim's place.
- HaloSign at V, h 0.1, life 1.7: scale (1.5, 1, 1.5), `P1` = 0.55/1.7 = 0.3235, `Intensity` 1.25.
- GroundRings(0.7, V, 2.3): count 2, from 0.5, gapAt 2.6, weight 0.8, hdr 1.0.
- Spot(1.2, V, radius 1.6, height 6): hdr 0.9, radiusEnd 1.2.
- StarFlare where the pen sets down, V + 1.5·(−0.94, 0.76) = V + (−1.41, +1.14), h 0.16, silver, size 0.5, life
  0.14, HDR 2.2.
- Embers at V, radius 1.6, colour **silver**, accent **team** (swapped), `ScaledCount`(10), life 1.4, base 0.22.
- At V, h 1.2: L(cobalt, 2.8, 1.8, 0.9, 0.015, 4).

### death `reactionFx.ts:46-53`
S where he fell.
- Spot(0.9, S, radius 1.5, height 6.5): radiusEnd 0.08, hdr 1.1, shafts 0.6.
- BarRow(1.5, S + (0, +1.25), half width 1.7, height 1.25): mode flatline, hdr 1.1.
- GroundRings(0.8, S, 2.2): count 2, from 0.6, gapAt 1.0, weight 0.7, hdr 0.85.
- After 0.2 s: HaloCode at S + (−1.1, −1.0), h 0.07, life 1.3: scale (0.5, 1, 2.2), `ry` π/2, `Intensity` 0.9.
- Glints at S, h 1.0: 12, speed 5, dir (0; 1), spread 1.2, size 0.9.
- At S, h 1.2: L(cobalt, 2.6, 1.4, 0.9, 0.02, 3).

## Fixed and free

- `HaloKit.cpp`: fixed: accent, socket, the three replaced effects, cut-in image, tag, accent, focus. Free: nothing.
- `HaloPools.cpp` and shaders: fixed: shapes and their dimensions, counts, draw order relative to each other, the
  bands and their colours, line widths in pixels, the broken second ring, wipes and fades as fractions of life,
  the factors over figures. Free: glow around the core lines, soft edges, real volumetric light and dust in the
  follow-spot, depth fade against the road, how the cable's windings are lit.
- `HaloDraw.cpp`: fixed: every default, the 38° facing and the 0.5 rad turn of standing rings, glint size 0.6,
  cable width and windings per metre. Free: nothing.
- `HaloMic.cpp`: fixed: sockets, cable length, sag rule, thickness and brightness rule, ribbon step, life, width,
  wave numbers, tags. Free: more than two cable pieces (a smoother curve through the same sag), smoother ribbon
  joints.
- `HaloCountIn.cpp`: fixed: the gesture table, sizes, lives tied to the wind-up, counts. Free: glow of the point.
- `HaloBasicAttack.cpp`: fixed: all sizes, lives, counts per combo step, heavy rule, pushes, hit-stop, lights'
  colours and timing. Free: extra glints and embers at high quality, light strength in candela.
- `HaloLine.cpp`, `HaloCone.cpp`, `HaloDrop.cpp`, `HaloLock.cpp`: fixed: areas drawn at the rules' exact size
  (lane length, cone span and radius, circle radius), ring positions and delays, bar heights, kicks, pushes. Free:
  secondary glints, haze in the spots, shading of the brackets.
- `HaloEncore.cpp`: fixed: lamp places and leans, none on the camera's side, the bar ring at 0.98 R, counts, kick.
  Free: beam shading, extra glitter at high quality.
- `HaloSlide.cpp`: fixed: ghosts and their colours, wave under the slide, rings at start and stop, delays. Free:
  the ghost's material.
- `HaloProgramHit.cpp`: fixed: the look table, push, hit-stop. Free: extra glints.
- `HaloUplink.cpp`: fixed: stage radius, progress ring, live-bar rule, mote intervals, break red, barcode place
  and size. Free: mote density above the interval at high quality, beam shading.
- `HaloReactions.cpp`: fixed: autograph shape, size and writing time, attacker's colour on a hit taken, flatline
  row and barcode places. Free: glow of the nib, extra embers.

## Unsettled

- The cable is two straight pieces with one bend; how it reads as a whip in motion, and its sag, are open.
- A melee release can arrive while the mic is still coiling; the crack then moves to the hit. Whether clip and hit
  coincide at 60 frames a second is unmeasured.
- The cut-in has no glyph of his own and shows SUDO's eight-spoke spinner.
- Other players' HALO shots (pulse drawn, projectile ball hidden) are untested with two clients.
- The ribbon is laid in straight pieces of at least 5 cm; fast swings show their corners.
- The game's telegraphs dominate every wind-up; the kit's anticipation is quiet beside them by design.
- Frame rate with his kit is unmeasured. The kit has no sound of its own.

Code against its own comments (the code holds):
- `countInFx.ts:14` says the cone's sweep runs on for 0.17 s; the table has 0.20.
- `lockFx.ts:1` says the follow-spot swings onto the target; the spot stands on the target and narrows (1.5 to 0.8).
- `encoreFx.ts:1-3` says the spots swing in, cross above him and swing back out; the cones have a fixed lean and
  no spin, only their radius changes; the release draws new cones leaning the other way at 0.6 of the angle. A
  plain self cast has two lamps, not four.
- `reactionFx.ts:27` says a glint runs with the pen; the star flare stands at the pen's start for 0.14 s, the
  running glint is only the shader's nib.
- `draw.ts:16, 36` and `stageShaders.ts:139` keep a cable mode for the arc band; no beat emits it (the cable is
  HaloCable). The band is only drawn as the ribbon that stands in for an unseen draw.
- The kit has 9 pools with 164 instances.
- Three accents exist: kit cobalt `#2f5bff` (all effects), cut-in `#6f8dff`, shared profile `#9ec4ff`; each is
  used where stated above.
- `basicHit` computes heavy itself (melee or third step); `Fx.md`'s beat also carries `bHeavy`.
