# MVP: effect kit

Frame: `../Fx.md`. Reference: `G/mvpFx/` (`G/` = `packages/client/src/game/`); line numbers below are
of those files.

**Identity.** A clockwork ballerina's music box: everything is enamelled metal drawn flat, with a navy keyline, brass
in three flat tones, an ivory edge and the mainspring's team-coloured glow around it. Signature elements: toothed
gears (ring, spoked wheel, circle of pins) that turn smoothly or in ratchet steps, the tutu's scalloped
feather-plates, a dotted escapement trail, a toothed rack on a needle, a clock face whose hand runs round, the
wind-up key (MAINSPRING's emblem), the coiled mainspring, a music box's pinned disc, cracks mended with gold.
**Palette** (`palette.ts:5-9, 12-36`): BRASS `#ebc76a` (the `Accent` of every mesh: the metal itself; also most
lights, most chips and embers), IVORY `#fff1d6` (every star flare, some chips and motes), KINTSUGI `#ffd27a` (chips
and light of a hit taken, the death's light, the broken Uplink). In the shaders: navy keyline (0.016, 0.034, 0.135),
navy enamel (0.035, 0.085, 0.36), ivory edge (1.0, 0.92, 0.76). The team colour is the glow around the metal (added
light, no opacity), the lit sweep of the clock face, and outside the shaders: one chip in five, some pins and
sparks, the floor light of a hit, the light of the self cast, the dash's ghost.
**Kit registration** (`mvpKit.ts:14-22`, `figureFx/mvp.ts:7`): accent `#ebc76a`, prep socket `socket_hand_r`,
`replaces` empty. Cut-in: image `art/vfx/gen/mvp/cutin_mvp.webp`, tag `MVP // LIVE DEMO`, accent `#ebc76a`, focus
`42% 30%`, no glyph of her own (the default turning spinner).
**Shared layer that still draws for her** (`figureFx/mvp.ts`; "the build's gear bolt and hand ribbons stay; her
kit draws around them"): shot bolt style 9 (a toothed gear head with a hub and a dotted trail), length 1.85, width
0.44, wake length 1.95, wake half-width 0.15; muzzle offset (0, 0, 0) on `socket_hand_r`. Hand trails on
`socket_hand_r` unless stated, as duration / half-width / style / sweep / radius / height / span° / side bias: ranged
0.26 / 0.14 / 0 / overhead / 0.96 / 1.32 / 135 / −0.22; melee 0.24 / 0.155 / 0 / horizontal / 1.02 / 1.04 / 215 / 0;
line 0.28 / 0.15 / 4 / thrust / 1.25 / 1.32 / 110 / −0.14; cone 0.30 / 0.18 / 0 / fan / 1.38 / 1.22 / 165 / 0; circle
0.30 / 0.16 / 0 / slam / 1.15 / 1.34 / 145 / −0.14; target 0.24 / 0.13 / 0 / thrust / 0.96 / 1.18 / 105 / −0.14; move
(on `windup_key`) 0.22 / 0.125 / 4 / dash / 0.62 / 0.98 / 75 / 0; self 0.34 / 0.15 / 0 / halo / 1.06 / 1.48 / 320 / 0.
Passive: charge scale 0.88, arc style 4, arc width 0.17, jitter 0.22. The profile's impact (`gear`, scale 1.15, life
0.28, with ring) and the respawn column also still draw.

## Notation
- Units: metres, seconds, radians, as in the code; the files convert (`CyberlaneCoords`).
- `O` = caster or shooter on the ground (`Origin`), `M` = muzzle (`At` of prep, releases and casts), `A` = aim point
  (`Aim`), `T` = contact point (`At` of hits) with its height `th`, `u` = aim unit vector, `n` = (u.y, −u.x),
  `yaw(u)` = atan2(u.x, u.y). "`O + 0.7u`, h 1.08" is that ground point at 1.08 m height. `W` = `Windup`.
- Shape axes: X side (after `yaw(u)` it lies on `n`), Y up, Z forward (after `yaw(u)` it lies on `u`). Rotations:
  yaw about up, then tilt (pitch about the shape's X); spins in rad/s. With yaw 0 the shape's +Z is ground +y, the
  side the match camera stands on. `FACE` = tilt 0.66: a flat plate turned to face the match camera. A plate "held
  up" has tilt 1.56 (= 0.66 + 0.9).
- `Team` = the beat's team colour unless stated; `Accent` = BRASS always. `I` = `Intensity`.
- `Spark(kind, at, velocity (ground x, up, ground y), colour, size, life, hdr; gravity, drag)`. Defaults: gravity
  7.5 (Ember −1.4), drag 2.6 (Ember 1.8). `rand` = a new uniform number in [0, 1) at each mention.
- `ScaledCount(n)` = max(2, round(n × budget)).
- "delay d": started with a birth time d after the beat. "scheduled +d": the code schedules the follow-up itself
  (`Schedule`); nothing of it exists before.
- `ss(a, b, x)` = GLSL smoothstep, also with a > b (falling ramp). `box(q, b)` = max(|q.x| − b.x, |q.y| − b.y).
  `rot(p, a)` = (p.x cos a − p.y sin a, p.x sin a + p.y cos a). `hash1(x)` = fract(sin(127.1 x) × 43758.5453).
- `open_body` = 1 away from figures, 0 on a body; `open_figure` = the same and also 0 inside team rings (Fx.md 5.4).

## Pools
Four pools, 98 instances (`mvpKit.ts:23-28`). Premultiplied alpha, two-sided, no depth write, no noise texture,
no ground fade (each shader fades itself). All four share the enamel function.

**Enamel** (`shaders.ts:7-30`, `palette.ts:12-36`): each shader computes `d`, a signed distance to the metal in the
shape's own units (negative inside), and a `tone` in 0..1.
- `aa(d)` = 1 − ss(0, max(1.4 fwidth(d), 0.003), d). metal = aa(d); keyline = aa(d − 0.022) − metal (a navy line
  0.022 wide round every piece of metal); inside = aa(d + 0.02).
- Brass by tone: tone < 0.08 → navy enamel (0.035, 0.085, 0.36); deep = Accent × (0.34, 0.24, 0.16); pale =
  mix(Accent, ivory, 0.45) × 1.12; tone < 0.5 → mix(deep, Accent, ss(0.18, 0.26, tone)); else mix(Accent, pale,
  ss(0.70, 0.76, tone)). Three flat tones with hard steps.
- Colour = mix(brass × 0.8, ivory × 1.7, 0.8 × (metal − inside)): the outermost 0.02 of the metal is the ivory edge.
- Glow = exp(−max(d, 0) / glow width) × (1 − metal), in the team colour at full saturation: with mn and mx the
  smallest and largest channel of Team, pure = max(Team − 0.9 mn, 0), glow colour = pure × mx / max(pure) (Team
  itself if max(pure) < 0.0001).
- k = fade × mix(0.16, 1, open). Alpha = (0.94 metal + 0.7 keyline) × k. Colour out = (colour × metal × I + navy
  keyline colour × keyline) × k + glow colour × glow × 0.34 × I × fade × open. Discard when alpha and all three
  channels are below 0.012.
- Factor over figures: 0.16 for the metal; the glow goes to 0.

### MvpSeals: 14, order 6.5
Shape: a quad of 2 × 2 in the XZ plane, corners (±1, 0, ±1), UV.x = (x + 1)/2, UV.y = (1 − z)/2 (the shader's
"up" is the shape's −Z: away from the camera when it lies flat with yaw 0).
Shader (`shaders.ts:109-188`): p = UV × 2 − 1, r = |p|, discard r > 1, a = atan2(p.x, p.y). `Mode` = phase,
Extra = (count, style, speed, ground). fade = (1 − ss(0.6, 1, t)) × ss(0, 0.08, t + 0.04). open = `open_figure` if
Extra.w > 0.5 (a decal on the road), else `open_body`; glow width 0.02 on the road, else 0.03.
- Style 0, dial: rim = min(|r − 0.94| − 0.016, |r − 0.86| − 0.006). Twelve ticks: cell = 2π/12, idx = floor(a/cell +
  0.5), local = a − idx × cell, long = 1 when idx mod 3 = 0; tick = box((r sin local, r cos local − mix(0.78, 0.74,
  long)), (mix(0.012, 0.022, long), mix(0.05, 0.09, long))). Hand: run = clamp(t / max(Extra.x, 0.02), 0, 1), angle =
  Mode + Extra.z × run, h = rot(p, angle), needle = box(h − (0, 0.33), (0.03 × (1 − 0.8 h.y), 0.36)). d = min(rim,
  tick, needle, r − 0.07). tone = 0.6, on the needle 0.9. Lit sweep, added as glow colour × lit × fade × open: lit =
  step(mod(a − Mode + 2π, 2π), Extra.z × run) × ss(0.84, 0.3, r) × 0.22.
- Style 1, spring: coils = max(2, Extra.x); w = fract(r × coils − (a + Mode + Time × Extra.z) / 2π); d =
  max((|w − 0.5| − 0.085) / coils, r − 0.95, 0.12 − r), then min(d, |r − 0.07| − 0.035). tone = 0.35 + 0.5 w.
- Style 2, key: clicks = Time × Extra.z; turn = Mode + (floor(clicks) + ss(0, 0.3, fract(clicks))) × 2π/8 (an
  eighth of a turn per click); q = rot(p, turn). Bows = min over the centres (−0.36, 0.22) and (0.36, 0.22) of
  ||q − centre| − 0.25| − 0.085; stem = box(q − (0, −0.22), (0.075, 0.46)); collar = box(q − (0, −0.42),
  (0.16, 0.05)). d = min of the three. tone = 0.45 + 0.4 × ss(−0.6, 0.5, q.y).
- Style 3, disc: a' = a + Mode + Time × Extra.z; track = floor(7 r); cells = 6 + 5 track; on = step(0.52,
  hash1(floor(a'/2π × cells) + 17 track)); q = ((fract(a'/2π × cells) − 0.5) × 2π r / cells × 7, fract(7 r) − 0.5);
  pin = |q| − 0.14 × on. d = min(pin / 7, |r − 0.96| − 0.014, |r − 0.14| − 0.012), then max(d, r − 0.98). tone 0.8.
- Style 4, cracks: grow = ss(0, 0.25, t). Five cracks i = 0 … 4: angle = 1.2566 i + 0.7 hash1(i + Mode); length =
  (0.5 + 0.45 hash1(3.1 i + Mode)) × grow; q = rot(p, angle); zig = 0.09 × (|fract(5 q.y + hash1(i)) − 0.5| − 0.25);
  line = max(|q.x − zig| − 0.014 × (1.2 − q.y), q.y − length, 0.06 − q.y). d = the smallest. tone 0.9.

### MvpRings: 16, order 8.7
Shape (`geometries.ts:15-36`): a flat annulus in the XZ plane, inner radius 0.55, outer 1, 97 column pairs at
UV.x = i/96, angle = (UV.x − 0.5) × 2π, position (r sin angle, 0, r cos angle); UV.y = 0 inner, 1 outer. UV.x 0.5
lies on +Z.
Shader (`shaders.ts:271-312`): u = UV.x, v = UV.y. `Mode` = phase in turns, Extra = (share, style, count, wipe).
count = max(2, Extra.z); share = clamp(Extra.x, 0.02, 1); side = 2|u − 0.5|; reveal = ss(0, 0.3, t). window = side −
share × (reveal if wipe = 2, else 1); if wipe = 1: window = max(window, 2(u − 0.5) + share − 2 share × reveal).
Wipe 2 opens from the middle to both sides, wipe 1 wipes round from one end, both in the first 30 % of the life.
cellU = fract((u + Mode) × count), idx = floor((u + Mode) × count).
- Style 0, plates: scallop = 1 − 0.34 × (2|cellU − 0.5|)^2.4; d = 0.4 × max(v − 0.96 scallop, 0.16 − v), then
  max(d, 0.3 × (0.04 − min(cellU, 1 − cellU))) (a gap between plates). Even plates brass: tone = 0.3 + 0.55 v. Odd
  plates navy with a brass rim: tone = 0.8 where v > 0.8 scallop, else 0.05.
- Style 1, chime: tick = max(|cellU − 0.5| − 0.06, |v − 0.7| − 0.2); d = 0.4 × min(|v − 0.93| − 0.035,
  |v − 0.5| − 0.02, tick). tone 0.85. Two thin lines with ticks between them.
- Style 2, rim: tooth = ss(−0.15, 0.15, cos(2π cellU)); d = 0.4 × max(v − mix(0.68, 0.97, tooth), 0.4 − v).
  tone = 0.25 + 0.5 v + 0.15 tooth.
Then d = max(d, 0.5 window). fade = 1 − ss(0.55, 1, t). Glow width 0.02. open = `open_figure`.

### MvpRacks: 40, order 8.85
Shape (`geometries.ts:5-12`): a flat strip from the origin along +Z, corners (−0.5, 0, 0), (0.5, 0, 0), (0.5, 0, 1),
(−0.5, 0, 1); UV.x = z (tail to tip), UV.y = x + 0.5.
Shader (`shaders.ts:206-254`): u = UV.x, across = 2 UV.y − 1. Extra = (count, style, navy); count = max(1, Extra.x).
fade = 1 − ss(0.7, 1, t) unless stated. Glow width 0.06. open = `open_figure` for style 2, else `open_body`.
- Style 0, ticks: cell = fract(u × count); d = 0.5 × max(|cell − 0.5| − 0.2, |across| − 0.42). fade = (1 −
  ss(0.6 u + 0.25, 0.6 u + 0.5, t)) × step(u, 6 t + 0.05): laid down from the tail forward in the first 16 % of the
  life, the oldest tick fading first. tone 0.8.
- Style 1, rack: front = 1.02 × ss(0, 0.16, t); tail = 0.98 × ss(0.35, 1, t); tooth = step(0.5, fract(u × count));
  taper = ss(1.0, 0.86, u / front); needle = |across| − 0.10 taper; teeth = |across + 0.34| − mix(0.10, 0.30, tooth)
  × taper; d = 0.5 × min(needle, teeth), then max(d, 0.5 × max(u − front, tail − u)). tone = 0.9 where across > −0.1,
  else 0.35 + 0.3 tooth. It shoots out in the first 16 % and lets go from the tail from 35 % on.
- Style 2, plate: grow = ss(0, 0.2, t); uu = u / grow; width = max(sin(π × clamp(uu, 0, 1)), 0)^0.7 ×
  (0.35 + 0.65 uu); d = 0.5 × (|across| − 0.92 width), then max(d, 0.5 × (uu − 1)). Navy plate (Extra.z > 0.5):
  tone = 0.62 where |across| > 0.72 width, else 0.05. Brass plate: tone = 0.12 on the mid rib (|across| < 0.05), else
  0.3 + 0.3 |across| / width.
- Style 3, thread: bead = |(2 × (fract(u × count − 1.5 Time) − 0.5), across)| − 0.5; d = 0.5 × min(|across| − 0.12,
  bead), then max(d, 0.5 × (u − 1.02 × ss(0, 0.25, t))). tone 0.8. Beads run toward the tip at 1.5 cells a second.
The phase (`Mode`) is not read by this shader.

### MvpGears: 28, order 9.0
Shape: the same 2 × 2 quad as MvpSeals.
Shader (`shaders.ts:46-88`): p = UV × 2 − 1, r = |p|, discard r > 1. `Mode` = phase in radians, Extra = (teeth,
style, speed in teeth per second (signed), ratchet). teeth = max(3, Extra.x); s = Time × Extra.z; stepped = floor(s)
+ ss(0, 0.22, fract(s)); a = atan2(p.y, p.x) + Mode + (stepped if ratchet, else s) × 2π / teeth.
- Style 0 ring and style 1 wheel: tooth = ss(−0.18, 0.18, cos(a × teeth)); outer = mix(0.70, 0.86, tooth); inner =
  0.56 (wheel 0.50); d = max(r − outer, inner − r); tone = 0.2 + 0.6 × ss(inner, outer, r) + 0.15 tooth. The wheel
  adds five spokes and a hub: spoke = |sin(2.5 a)| × r − 0.055; hub = min(|r − 0.15| − 0.06, max(spoke, r − 0.52));
  d = min(d, hub); tone = 0.45 inside r 0.5.
- Style 2 pins: cell = 2π / teeth; local = (fract(a / cell) − 0.5) × cell; q = (r cos local − 0.76, r sin local);
  d = min(|q| − 0.06, |r − 0.76| − 0.008). tone 0.85.
fade = (1 − ss(0.62, 1, t)) × ss(0, 0.06, t + 0.03). Glow width 0.035 (pins 0.012). open = `open_body`.
A size s is the quad's half-width: tooth tips reach 0.86 s.

## Files
| File | Beats or functions | Reference |
|---|---|---|
| `MvpKit.cpp` | registers the kit; the mote interval of the Uplink | `mvpKit.ts:1-67`, `uplinkFx.ts:24-26` |
| `MvpPools.cpp` | `mvp:seals`, `mvp:rings`, `mvp:racks`, `mvp:gears` (written MvpSeals, MvpRings, MvpRacks, MvpGears in this sheet) and `Shaders/Mvp/{Seals,Rings,Racks,Gears}.ush`; four shader texts (four fragment shaders in the browser, `mvpKit.ts:24-27`), each carrying the enamel function of "Pools" in its own text | `mvpKit.ts:23-28`, `geometries.ts:1-36`, `shaders.ts:1-312`, `palette.ts:1-36` |
| `MvpDraw.cpp` (+ `MvpDraw.h`) | helpers `Gear`, `Seal`, `Rack`, `Ring`, `CogChips`, colours, tag base | `draw.ts:1-177`, `basicAttackFx.ts:11-34` |
| `MvpBasicAttack.cpp` | `mvp.basicPrep`, `mvp.basicWindup`, `mvp.basicRangedRelease`, `mvp.basicMeleeRelease`, `mvp.basicHit` | `basicAttackFx.ts:36-157` |
| `MvpCast.cpp` | `mvp.castLineAnticipation`, `mvp.castLineRelease`, `mvp.castConeAnticipation`, `mvp.castConeRelease`, `mvp.castCircleAnticipation`, `mvp.castCircleRelease`, `mvp.castTargetAnticipation`, `mvp.castTargetRelease`, `mvp.projectile`, `mvp.programHit` | `castFx.ts:1-152` |
| `MvpStage.cpp` (+ `MvpStage.h`) | `mvp.castSelfAnticipation`, `mvp.castSelfRelease`, `mvp.castMoveAnticipation`, `mvp.castMoveRelease`, `mvp.dash`; the header declares the two self recipes `CyberlaneMvpSelfAnticipation`, `CyberlaneMvpSelfRelease` | `stageFx.ts:1-105` |
| `MvpReactions.cpp` | `mvp.takeHit`, `mvp.kill`, `mvp.death` | `reactionFx.ts:1-56` |
| `MvpUplink.cpp` | `mvp.uplinkChannel`, `mvp.uplinkBreak`, `mvp.uplinkDepart`, `mvp.uplinkArrive`, `mvp.respawn` | `uplinkFx.ts:1-85`, `mvpKit.ts:56-66` |

Not answered: `uplinkStart` (`mvpKit.ts:57-61` draws nothing for it), `basicShot`, `figure`.
**Ultimate** (`mvpKit.ts:34-51`): a cast with `bUltimate`, whatever its shape, plays the self cast's recipe with
ultimate = true and nothing of its shape. `MvpStage.h` declares the two self functions; every other cast beat of the
kit starts with `if (Beat.bUltimate) { play the self recipe; return; }`.

## MvpKit.cpp
Registers accent `#ebc76a`, prep socket `socket_hand_r`, an empty `Replaces`, the cut-in of the first paragraph.
Uplink mote interval (`uplinkFx.ts:24-26`): anticipation > 0 → 0.05 s; else progress < 0.5 → 0.22 s; else 0.13 s.

## MvpDraw.cpp
Tag base `MVP_TAG` = 20000 (`basicAttackFx.ts:12`). In all four helpers: tilt → pitch, yaw → yaw (both 0 unless
given), `Mode` = phase (0 unless given), ease 2.6 unless given, tag as given.
### Gear(life, at, h, team, {style, size, size1, teeth, speed, ratchet, tilt, yaw, velocity, hdr, ease, phase, tag}): `draw.ts:37-57`
MvpGears: scale (size, size, size) → (size1, size, size1) (size1 = size when left out), velocity as given, I = hdr
(1.1 unless given), Extra (teeth, style, speed or 0, 1 if ratchet else 0). Styles: ring 0, wheel 1, pins 2.
### Seal(life, at, h, team, {style, size, size1, count, speed, ground, …}): `draw.ts:71-91`
MvpSeals: the same scale rule, I = hdr (1.0 unless given), Extra (count or 0, style, speed or 0, 1 if ground else 0).
Styles: dial 0, spring 1, key 2, disc 3, cracks 4.
### Rack(life, at, h, team, {style, length, length1, width, count, navy, swing, …}): `draw.ts:106-127`
MvpRacks, starting at the point and running along the yaw: scale (width, 1, length) → (width, 1, length1), yaw spin
= swing, I = hdr (1.1 unless given), Extra (count or 1, style, 1 if navy else 0, 0). Styles: ticks 0, rack 1, plate
2, thread 3.
### Ring(life, at, h, team, {style, radius, radius1, count, share, wipe, spin, rise, …}): `draw.ts:141-161`
MvpRings: scale (radius, 1, radius) → (radius1, 1, radius1), yaw spin = spin, vertical velocity = rise (no ground
velocity), I = hdr (1.1 unless given), Extra (share or 1, style, count, wipe: 0 none, 1 around, 2 open). Styles:
plates 0, chime 1, rim 2.
### CogChips(at, h, direction u, count, speed, colour c): `basicAttackFx.ts:15-34`
For i in 0 … ScaledCount(count) − 1: a = yaw(u) + (rand − 0.5) × 1.9; v = speed × (0.45 + 0.75 rand); Spark(Streak if
i mod 3 = 0 else Diamond, at with h + (rand − 0.5) × 0.2, velocity (v sin a, 1.2 + 2.4 rand, v cos a), colour c if
i mod 5 = 0, else IVORY if i mod 4 = 0, else BRASS, size 0.09 + 0.08 rand, life 0.3 + 0.25 rand, hdr 1.6).

## MvpBasicAttack.cpp
Helpers of `MvpDraw.h` in this section's recipes (written there by name, the arguments after it): `Gear(…)`, `Rack(…)`, `Ring(…)`, `CogChips(…)`.
### basicPrep: `basicAttackFx.ts:37-50`
p = clamp(Progress, 0, 1).
- Gear at M, life 0.09, tag 20000 + unit (held each frame): ring, size 0.3 − 0.06 p, teeth 10, speed 10 + 16 p,
  ratchet, tilt FACE, I 1.0 + 0.4 p.
- HL(BRASS, 1.8, 0.6 p, 0.08) at M, tag 20000 + unit, priority 1.

### basicWindup: `basicAttackFx.ts:85-88`
Melee only (ranged: nothing). lead = `Until` − `Now`. Push the shooter, written out from `pushPeakingIn(lead, 0.22)`:
rise = max(0.02, lead); life = rise + 0.22; attack = rise / (rise + 0.22); direction u, slide 0.24, tilt 0.08, lift
0.05. She is furthest forward on the hit.

### basicRangedRelease: `basicAttackFx.ts:56-82`
finisher = Combo mod 3 = 2; turn = +1 for an even Combo, −1 for an odd one.
- Push the shooter: direction −u, slide 0.05 (finisher 0.09), tilt 0.04 (finisher 0.07), life 0.2, attack 0.25.
- Gear life 0.24 at M: pins, size 0.26 → 0.7 (finisher 0.95), teeth 12, tilt FACE, I 1.3, ease 3.2.
- Gear life 0.2 (finisher 0.26) at M + 0.2u, muzzle height: wheel, size 0.38 (finisher 0.5), teeth 10 (finisher 14),
  speed 46 × turn, tilt 0.3, yaw(u), velocity 14 u, I 1.35.
- Rack life 0.3 at M: ticks, length 2.6 (finisher 3.4), width 0.16, count 7 (finisher 9), yaw(u), I 1.2.
- Finisher: Ring life 0.42 at O, h 0.12: chime, radius 0.7 → 1.9, count 24, I 1.1, ease 3.0.
- StarFlare at M, IVORY, size 0.44 (finisher 0.62), life 0.1, hdr 1.9.
- CogChips at M, direction u, count 5 (finisher 9), speed 4.2, Team.
- L(BRASS, 2.2, 1.1 (finisher 1.5), 0.26, 0.015, 3) at M.

### basicMeleeRelease: `basicAttackFx.ts:94-121`
turn = −1 for an odd Combo, else +1. C = O + 0.25u.
- If not `bStepped`: push the shooter, direction u, slide 0.1, tilt 0.06, life 0.24, attack 0.2.
- Ring life 0.36 at C, h 1.02: plates, radius 1.35 → 1.95, count 16, share 0.86, wipe around, yaw = yaw(u) + π
  (+ 0.3π when turn < 0), spin 7.5 × turn, tilt 0.1 × turn, I 1.25, ease 3.0.
- Ring life 0.28 at C, h 0.98: chime, radius 1.7 → 2.3, count 32, share 0.6, wipe around, yaw(u) + π, spin 9 × turn,
  I 1.0.
- For i in 0 … ScaledCount(8) − 1: a = yaw(u) + turn × (i/8) × 1.6π − 0.8π × turn; Spark(Streak, C + 1.7 × (sin a,
  cos a) at h 1.0, velocity (5 turn × cos a, 0.6, −5 turn × sin a), Team if i mod 3 = 0 else BRASS, size 0.1, life
  0.28, hdr 1.6).
- L(BRASS, 2.5, 1.4, 0.36, 0.015, 3) at O + 0.7u, h 1.05.

### basicHit: `basicAttackFx.ts:127-157`
heavy = bMelee or Combo mod 3 = 2 (computed here); k = 1.0 (heavy 1.2); P = T − 0.3u; S = the shooter (`Origin`).
- Ranged only, when dist = |P − S| > 1.6, with l = (P − S)/dist: Rack life 0.34 at S + 0.8 l, th: ticks, length
  dist − 0.9, width 0.15, count round(2.6 × (dist − 0.9)), yaw = atan2(l.x, l.y), I 1.15.
- Gear life 0.32 (heavy 0.4) at P, th: wheel, size 0.26 k → 0.56 k, teeth 10 (heavy 14), speed 9, ratchet, tilt
  FACE, I 1.3, ease 3.4.
- Gear life 0.28 (heavy 0.34) at P, th: pins, size 0.4 k → 0.95 k, teeth 12 (heavy 16), tilt FACE, I 1.1, ease 3.0.
- Heavy: Ring life 0.4 at T, h 0.1: rim, radius 0.6 → 1.25, count 18, spin 2.2, I 1.0, ease 3.0.
- StarFlare at P, th, IVORY, size 1.1 k (melee 0.9 k), life 0.11 (heavy 0.13), hdr 2.2.
- CogChips at T, th, direction u, count 10 (heavy 16), speed 7 (heavy 8.5), Team.
- Embers at T, radius 1.0, with BRASS as team colour and Team as accent, ScaledCount(3) (heavy ScaledCount(5)),
  life 0.7, base height 0.4.
- L(BRASS, 2.6 (heavy 3.0), 1.6 (heavy 1.9), 0.34, 0.015, 4) at P, th. L(Team, 1.7, 0.9, 0.26, 0.015, 3) at
  T + 0.5u, h 0.4.
- Push the target: direction u, slide 0.12 (heavy 0.24), tilt 0.09 (heavy 0.18), life 0.22 (heavy 0.3), attack 0.2.
  Hit-stop 28 ms (heavy 50 ms).

## MvpCast.cpp
Helpers of `MvpDraw.h` in this section's recipes (written there by name, the arguments after it): `Gear(…)`, `Seal(…)`, `Rack(…)`, `Ring(…)`, `CogChips(…)`.
**Ultimate first** (`MvpStage.h`). Each of the four anticipation handlers starts with
`if (Beat.bUltimate) { CyberlaneMvpSelfAnticipation(Fx, Beat); return; }` and each of the four release handlers
with `if (Beat.bUltimate) { CyberlaneMvpSelfRelease(Fx, Beat); return; }`. `mvp.projectile` and `mvp.programHit`
have no such branch.
### castLineAnticipation: `castFx.ts:16-22`
- Push the caster: direction u, slide 0.34, tilt 0.2, life W + 0.3, attack W / (W + 0.3) (deepest on the release).
- Rack life W + 0.1 at O + 0.6u, h 0.1: thread, length max(2, Length − 0.6), width 0.07, count 14, yaw(u), I 0.9.
- Gear life W + 0.06 at M: ring, size 0.36 → 0.26, teeth 12, speed 30, ratchet, tilt FACE, I 1.3.
- L(BRASS, 2.0, 1.0, W + 0.1, 0.03, 2) at M.

### castLineRelease: `castFx.ts:24-42`
len = max(3, Length).
- Rack life 0.46 at O + 0.7u, h 1.08: rack, length len − 0.7, width max(0.5, 0.95 × Width), count round(2.4 len),
  yaw(u), I 1.4.
- Two pinions, scheduled: at +0.042 s a Gear life 0.34 at O + 0.3 len × u, h 1.3: wheel, size 0.46, teeth 10, speed
  +60, tilt FACE, I 1.3; at +0.0868 s the same at O + 0.62 len × u with size 0.36 and speed −60.
- Gear life 0.26 at M: pins, size 0.3 → 1.0, teeth 14, tilt FACE, I 1.3, ease 3.2.
- StarFlare at M, IVORY, size 0.8, life 0.12, hdr 2.1. CogChips at M, direction u, count 12, speed 9, Team.
- L(BRASS, 3.2, 1.8, 0.4, 0.015, 4) at O + 0.35 len × u, h 1.1. Kick (u, 3.6 px, 100 ms).

### projectile: `castFx.ts:45-51`
Head = `At`, h its height, tag = 25000 + (id mod 4000).
- Gear tag, life 0.07 at the head: wheel, size 0.42, teeth 10, speed 50, tilt 0.34, yaw(u), I 1.35.
- On `bShed`: Rack life 0.3 at head − 0.55u, h: ticks, length 0.34, width 0.15, count 1, yaw(u), I 1.1.
- HL(BRASS, 1.9, 0.8, 0.08) at the head, the same tag, priority 2.

### Fan angles (helper of this file): `castFx.ts:53-57`
half = (AngleDegrees, or 60 when it is 0) × π / 360; count = max(5, round(13 half) made odd by setting its lowest
bit); angle i = −half + 2 half × i / (count − 1).

### castConeAnticipation: `castFx.ts:59-63`
R = max(2.5, Radius).
- Ring life W + 0.12 at O, h 0.1: chime, radius R, count 60, share (AngleDegrees or 60) / 360, wipe open, yaw(u),
  I 0.95.
- Push the caster: direction u, lift 0.06, tilt −0.06, life W + 0.25, attack W / (W + 0.25).

### castConeRelease: `castFx.ts:65-91`
R as above; mid = (count − 1)/2; for each fan angle i: order = |i − mid|.
- Scheduled +0.022 × order: Rack life 0.44 − 0.015 order at O + 0.35u, h 1.0 − 0.03 order: plate, length R ×
  (0.96 − 0.025 order), width 0.13 R, yaw(u) + angle i, navy for odd i, tilt −0.05, I 1.1. The middle plate is first.
- Ring life 0.44 at O, h 0.95: plates, radius 0.9 R → 1.04 R, count 28, share (AngleDegrees or 60) / 360, wipe
  open, yaw(u), I 1.2.
- For i in 0 … ScaledCount(12) − 1: a = yaw(u) + angle (i mod count) + (rand − 0.5) × 0.1; Spark(Diamond, O +
  0.9 R × (sin a, cos a) at h 1.0, velocity (3.5 sin a, 1.0 + rand, 3.5 cos a), Team if i mod 4 = 0 else BRASS, size
  0.11, life 0.34, hdr 1.6).
- L(BRASS, 0.9 R, 1.7, 0.4, 0.02, 4) at O + 0.55 R × u, h 1.0. Kick (u, 3.0 px, 90 ms).

### castCircleAnticipation: `castFx.ts:93-98`
R = max(1.2, Radius).
- Push the caster: direction u, tilt 0.24, lift −0.02, life W + 0.34, attack W / (W + 0.34).
- Seal life W + 0.5 at A, h 0.09: dial, size R, count W / (W + 0.5) (the hand finishes its round on the release),
  speed 2π (one whole round), phase yaw(u), ground, I 1.1.

### castCircleRelease: `castFx.ts:100-117`
- Ring life 0.46 at A, h 0.11: rim, radius 0.55 R → 1.06 R, count 24, spin 1.6, I 1.05, ease 3.2.
- Two chimes, scheduled at +0 with rise 2.4 and at +0.09 with rise 1.7: Ring life 0.5 at A, h 0.2: chime, radius
  0.8 R → 0.95 R, count 12, rise as given, I 1.15.
- Twelve sparks (not scaled), i = 0 … 11, a = i/12 × 2π: Spark(Diamond if i mod 3 = 0 else Streak, A + 0.8 R ×
  (sin a, cos a) at h 0.15, velocity (0.8 sin a, 4.5 + 2.5 rand, 0.8 cos a), Team if i mod 4 = 0 else BRASS, size
  0.11, life 0.42, hdr 1.7).
- StarFlare at A, h 0.5, IVORY, size 1.2, life 0.14, hdr 2.2. Embers at A, radius 0.8 R, BRASS and Team,
  ScaledCount(8), life 0.9, base height 0.2.
- L(BRASS, 1.9 R, 2.0, 0.45, 0.015, 4) at A, h 0.7. Kick ((0, 1), 3.4 px, 110 ms).

### castTargetAnticipation: `castFx.ts:119-126`
dist = ground distance from M to A.
- Push the caster: direction u, lift −0.08, tilt 0.1, life W + 0.3, attack W / (W + 0.3) (a dip, no step).
- Rack life W + 0.2 at M: thread, length max(0.5, dist), width 0.08, count max(4, round(2 dist)), yaw = atan2(A.x −
  M.x, A.y − M.y), I 1.1.
- Ring life W + 0.2 at A, h 0.1: rim, radius 1.5 → 1.0, count 16, spin −3.0, I 1.1.
- Seal life W + 0.2 at A + 1.0u, h 1.45: key, size 0.5, speed 14 clicks a second, tilt 1.56, I 1.2.

### castTargetRelease: `castFx.ts:128-134`
- Seal life 0.42 at A + 1.0u, h 1.45: key, size 0.62 → 0.5, phase π/4, tilt 1.56, I 1.4, ease 3.0.
- Ring life 0.36 at A, h 0.1: rim, radius 1.0 → 0.82, count 16, I 1.5, ease 4.0.
- StarFlare at A, h 1.2, IVORY, size 1.0, life 0.12, hdr 2.2. L(BRASS, 2.8, 1.8, 0.36, 0.015, 4) at A, h 1.2.
  Kick (u, 3.2 px, 100 ms).

### programHit: `castFx.ts:140-152`
k = 1.05 (ultimate 1.3). The shape is not read.
- Gear life 0.38 at T − 0.25u, th: wheel, size 0.28 k → 0.58 k, teeth 12 (ultimate 16), speed 10, ratchet, tilt
  FACE, I 1.3, ease 3.4.
- Not for an ultimate: Gear life 0.32 at T, th: pins, size 0.42 → 0.95, teeth 14, tilt FACE, I 1.05, ease 3.0.
- StarFlare at T − 0.25u, th, IVORY, size 1.2 (ultimate 0.7), life 0.13, hdr 2.1.
- CogChips at T, th, direction u, count 12 (ultimate 5), speed 8.5, Team.
- L(BRASS, 3.0, 1.8, 0.3, 0.015, 4) at T, th; for an ultimate L(BRASS, 1.8, 0.9, 0.3, 0.015, 2).
- Push the target: direction u, slide 0.2 (ultimate 0.3), tilt 0.16, life 0.3, attack 0.2. Hit-stop 44 ms
  (ultimate 55 ms).

## MvpStage.cpp
Helpers of `MvpDraw.h` in this section's recipes (written there by name, the arguments after it): `Seal(…)`, `Rack(…)`, `Ring(…)`.
The key's place K = (O.x − 1.05, O.y) at h 1.7: beside her in world ground x, whatever she faces.

**Declarations (`MvpStage.h`).** The two self recipes of this section as functions, for `MvpCast.cpp` and this
file's own handlers; "ultimate" in a recipe is `Beat.bUltimate` (`mvpKit.ts:36, 45` pass the cast's flag). They
read `Origin` (O), `Windup` (W), `Radius`, `Team` and `Source` of the beat.
```cpp
#pragma once
#include "CyberlaneFxRuntime.h"

/** The recipe "castSelfAnticipation" of fx/mvp.md for this cast: the self values, or the ultimate's if Beat.bUltimate. */
void CyberlaneMvpSelfAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
/** The recipe "castSelfRelease" of fx/mvp.md for this cast (R from Beat.Radius), likewise. */
void CyberlaneMvpSelfRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
```
`mvp.castSelfAnticipation` and `mvp.castSelfRelease` are these two functions, registered as they are.
`mvp.castMoveAnticipation` and `mvp.castMoveRelease` start with the same ultimate branch as the handlers of
`MvpCast.cpp` and then play their own recipes below; `mvp.dash` has no such branch.

### castSelfAnticipation (self cast, and every ultimate): `stageFx.ts:18-25`
hold = W + 0.1.
- Push the caster: direction (0, 1), lift 0.12 (ultimate 0.2), life W + 0.45 (ultimate W + 0.75), attack
  W / (W + 0.6).
- Seal life hold at O, h 0.09: spring, size 1.6 → 0.8 (ultimate 2.2 → 1.0), count 5, speed −14, ground, I 1.2,
  ease 2.0 (the mainspring winds tight).
- Seal life hold at K: key, size 0.45 (ultimate 0.6), speed 22, tilt 1.56, I 1.25.
- L(Team, 2.6, 1.3, hold, 0.05, 3) at O, h 1.2.

### castSelfRelease (self cast, and every ultimate): `stageFx.ts:27-56`
R = max(2.6, Radius, or 3 when Radius is 0); hold = 0.6 (ultimate 0.95).
- Seal life hold at O, h 0.09: spring, size 1.0 → 1.02 R, count 4 (ultimate 5), speed 9, ground, I 1.0, ease 3.4.
- Ring life 0.8 hold at O, h 0.12: rim, radius 0.4 R → 1.04 R, count 30, spin 2.4, I 1.1, ease 3.4.
- Ring life 0.4 at O, h 1.0: plates, radius 1.0 → 1.7, count 16, spin 8, I 1.05, ease 3.0.
- Seal life hold at K: key, size 0.5 → 0.58 (ultimate 0.66 → 0.8), speed 30, tilt 1.56, I 1.35, ease 3.0.
- Chimes, one (ultimate three), i-th scheduled +0.1 i: Ring life 0.55 at O, h 0.25: chime, radius R × (0.5 + 0.16 i)
  → R × (0.62 + 0.16 i), count 12, rise 2.6 − 0.5 i, I 1.15.
- Ultimate, scheduled +0.16: Ring life 0.6 at O, h 0.12: rim, radius 0.5 R → 1.08 R, count 42, spin −1.8, I 1.0,
  ease 3.0.
- Pins: N = ScaledCount(12); for i in 0 … N − 1, a = i/N × 2π: Spark(Diamond for even i, Streak for odd, O + 0.92 R ×
  (sin a, cos a) at h 0.15, velocity (1.2 sin a, 4 + 3 rand, 1.2 cos a), Team if i mod 4 = 0, else IVORY if i mod 3 =
  0, else BRASS, size 0.12, life 0.5, hdr 1.8).
- StarFlare at K, IVORY, size 0.8 (ultimate 1.2), life 0.16, hdr 2.2. Embers at O, radius 0.9 R, BRASS and Team,
  ScaledCount(8), life 1.1, base height 0.2.
- L(BRASS, 1.3 R, 1.2 (ultimate 1.5), 0.7 hold, 0.02, 5) at O, h 1.2. L(Team, 1.1 R, 0.9, 0.6 hold, 0.02, 4) at O,
  h 0.3. Kick ((0, 1), 3.6 px, 110 ms; ultimate 5.5 px, 150 ms).

### castMoveAnticipation: `stageFx.ts:59-87`
D = `DashLength`. Leap height at share k of the way: 0.25 + 3.8 k (1 − k).
- Push the caster, starting at Now + W: direction u, lift 0.42, tilt 0.16, life 0.34, attack 0.4. Kick (u, 3.2 px,
  100 ms). Ghost of the caster, colours Team and BRASS, life W + 0.36, hdr 1.3.
- Ring life W + 0.3 at O, h 0.1: chime, radius 0.8 → 1.3, count 12, I 1.1.
- Five plates, i = 0 … 4, k = (i + 0.5)/5, scheduled +W + 0.1 k: Rack life 0.4 − 0.1 k at O + D × (k − 0.11) × u, at
  the leap height of k (0.592, 1.048, 1.2, 1.048, 0.592): plate, length 0.22 D, width 0.5, yaw(u), tilt −0.7 ×
  (1 − 2k) (−0.56, −0.28, 0, 0.28, 0.56), navy for odd i, I 1.25.
- Rack delay W, life 0.5 at O, h 0.09: ticks, length D, width 0.16, count round(2.4 D), yaw(u), I 1.0.
- L(BRASS, 2.2, 1.3, W + 0.3, 0.02, 3) at O, h 1.0.

### castMoveRelease: `stageFx.ts:90-98`
Scheduled +0.12, at the landing Q = O + D × u: Ring life 0.42 at Q, h 0.1: rim, radius 0.5 → 1.2, count 16, spin
2.6, I 1.0, ease 3.2. Embers at Q, radius 0.8, BRASS and Team, ScaledCount(5), life 0.7, base height 0.15.
L(BRASS, 2.4, 1.5, 0.34, 0.015, 3) at Q, h 0.6.

### dash: `stageFx.ts:101-105`
- HL(BRASS, 2.2, 1.0, 0.1) at `At`, h 1.0, tag 29000 + unit, priority 2, every frame.
- On `bEmit`: Spark(Diamond, At − 0.3u at h 0.9 + 0.5 rand, velocity (−2 u.x + 2 × (rand − 0.5), 0.6, −2 u.y + 2 ×
  (rand − 0.5)), Team with a chance of 0.3 else BRASS, size 0.1, life 0.32, hdr 1.5).

## MvpReactions.cpp
Helpers of `MvpDraw.h` in this section's recipes (written there by name, the arguments after it): `Gear(…)`, `Seal(…)`, `Ring(…)`, `CogChips(…)`.
### takeHit: `reactionFx.ts:13-23`
u = the hit's direction; P = At − 0.55u; sh = the contact height. No push.
- Seal life 0.32 (heavy 0.42) at P, h sh + 0.1, mesh team colour = the attacker's (`Team`): cracks, size 0.46
  (heavy 0.62), phase (1.7 × unit + 3 × Now) mod 9, tilt 1.56, I 1.35 (heavy 1.6).
- CogChips at P, sh, direction u, count 4 (heavy 7), speed 4.5, colour KINTSUGI.
- Heavy: L(KINTSUGI, 2.0, 1.1, 0.26, 0.015, 2) at P, sh.

### kill: `reactionFx.ts:25-32`
V = `At`.
- Seal life 1.5 at V, h 0.095: key, size 1.0 → 1.1, speed 3, ground, I 1.2, ease 3.0.
- Ring life 1.3 at V, h 0.09: rim, radius 1.45 → 1.6, count 24, spin 0.7, I 1.0.
- Ring life 0.5 at V, h 0.3: chime, radius 1.2 → 1.6, count 12, rise 2.2, I 1.2.
- StarFlare at V, h 1.0, IVORY, size 1.3, life 0.15, hdr 2.2. Embers at V, radius 1.5, BRASS and Team,
  ScaledCount(10), life 1.2, base height 0.2. L(BRASS, 3.4, 1.8, 0.7, 0.03, 4) at V, h 0.8.

### death: `reactionFx.ts:34-56`
S = `At`.
- Seal life 2.0 at S, h 0.09: spring, size 1.2 → 2.3, count 3, speed 1.4, ground, I 0.8, ease 1.6.
- Seal life 1.4 at S, h 0.095: cracks, size 2.0, phase (5 × Now) mod 7, ground, I 1.2.
- Five cogs, i = 0 … 4, a = i/5 × 2π + 0.4, v = 1.3 + 0.45 × (i mod 3): Gear life 1.1 + 0.3 × (i mod 2) at S + 0.5 ×
  (sin a, cos a), h 0.2: wheel for even i, ring for odd, size 0.2 + 0.06 × (i mod 3), teeth 8 + 2 × (i mod 3), speed
  14 − 2 i, tilt FACE, velocity v × (sin a, cos a) on the ground, I 0.95, ease 1.4.
- CogChips at S, h 1.0, direction (0, 1), count 12, speed 3.2, Team. Embers at S, radius 1.4, BRASS and Team,
  ScaledCount(9), life 1.5, base height 0.2. L(KINTSUGI, 3.0, 1.2, 0.8, 0.04, 3) at S, h 0.8.

## MvpUplink.cpp
Helpers of `MvpDraw.h` in this section's recipes (written there by name, the arguments after it): `Gear(…)`, `Seal(…)`, `Ring(…)`, `CogChips(…)`.
Disc radius 1.9; hold 0.1; X = `At`; the key's place K = (X.x − 1.05, X.y) at h 1.7.
### uplinkChannel: `uplinkFx.ts:28-51`
p = `Progress`, ant = `Anticipation`, tag = 32000 + 4 × unit, e = seconds since the channel began (its whole length
minus what remains). Every piece is held each frame.
- Seal tag, life 0.1 at X, h 0.09: disc, size 1.9, phase e × (0.9 + 0.8 p) + 2.5 ant², ground, I 0.8 + 0.25 p +
  0.25 ant.
- While ant > 0: Seal tag + 1, life 0.1 at X, h 0.1: spring, size 1.9 × (0.95 − 0.4 ant), count 5, speed −16,
  ground, I 1.0 + 0.5 ant.
- clicks = 2.5 e + 3.5 p² e; stepped = floor(clicks) + min(1, fract(clicks) / 0.3). Seal tag + 2, life 0.1 at K:
  key, size 0.42 + 0.12 p, phase stepped × 2π / 8, tilt 1.56, I 1.2 + 0.4 ant.
- Gear tag + 3, life 0.1 at K lowered to h 1.68: pins, size 0.66 + 0.1 p, teeth 12, phase 2π × p × 11/12, tilt FACE,
  I 0.9 + 0.4 p.
- HL(BRASS, 2.6, 0.5 + 0.7 p + 0.6 ant, 0.1) at X, h 1.3, tag 32000 + 4 × unit, priority 2.
- On `bMote`: a = 2π rand, r = 1.9 × (0.45 + 0.5 rand); Spark(Ember, X + r × (sin a, cos a) at h 0.15, velocity
  (0, 1.6 + 1.2 rand, 0), Team with a chance of 0.3 else IVORY, size 0.1, life 0.9, hdr 1.7; gravity −0.4, drag 0.6).

### Rim column (helper of this file; from height h0, speed v): `uplinkFx.ts:54-58`
Three rims, i = 0, 1, 2, scheduled +0.05 i: Ring life 0.42 at X, h0: rim, radius 1.05 − 0.22 i → 0.55 − 0.1 i, count
16, rise v × (1 + 0.3 i), spin 5, I 1.3, ease 2.0.

### uplinkDepart: `uplinkFx.ts:60-67`
- Rim column from h 0.3 with v = +9.
- Seal life 0.5 at X, h 0.09: spring, size 0.9 → 2.185, count 4, speed 12, ground, I 1.3, ease 3.4.
- StarFlare at X, h 1.25, IVORY, size 1.5, life 0.14, hdr 2.4. CogChips at X, h 1.0, direction (0, 1), count 10,
  speed 4, Team. Embers at X, radius 1.33, BRASS and Team, ScaledCount(8), life 1.0, base height 0.2.
  L(BRASS, 3.6, 2.2, 0.4, 0.015, 4) at X, h 1.4.

### uplinkArrive and respawn (the same recipe): `uplinkFx.ts:69-79`, `mvpKit.ts:65-66`
- Rim column from h 4.2 with v = −8.5.
- Scheduled +0.16: Seal life 0.7 at X, h 0.09: spring, size 0.7 → 1.9, count 4, speed 8, ground, I 1.25, ease 3.2.
  Seal life 0.6 at K: key, size 0.6 → 0.48, speed 10, tilt 1.56, I 1.3. Ring life 0.5 at X, h 0.11: chime, radius
  0.8 → 2.09, count 12, I 1.15, ease 3.0. StarFlare at X, h 1.2, IVORY, size 1.2, life 0.13, hdr 2.2. Embers at X,
  radius 1.52, BRASS and Team, ScaledCount(8), life 1.0, base height 0.2. L(BRASS, 3.4, 2.0, 0.45, 0.015, 4) at X,
  h 1.2.

### uplinkBreak: `uplinkFx.ts:81-85`
- Seal life 0.6 at X, h 0.095: cracks, size 1.9, phase (7 × Now) mod 5, ground, I 1.4.
- CogChips at X, h 1.6, direction (0, 1), count 12, speed 3.5, colour KINTSUGI. L(KINTSUGI, 2.4, 1.2, 0.34, 0.015, 2)
  at X, h 1.0.

## Fixed and free
- `MvpPools.cpp`: the four shapes, counts and orders, every radius, width and count of the patterns, the three
  flat brass tones with hard steps, navy keyline and ivory edge, wipes and fades, and the factors over figures must
  match. Free: the metal's response to the runtime's lights (the browser's brass has no highlight), the
  glow's softness and bloom.
- `MvpDraw.cpp`: the parameter mapping and the chips' colours in turn, sizes and lives must match. Free: more chips
  at high quality, their tumble.
- `MvpBasicAttack.cpp`: ratchet speed rising with the wind-up, combo variants, the direction of the pirouette by
  combo step, plate counts and radii, the standing trail of a shot, hit-stop and pushes must match. Free: glints on
  the gears, spark density.
- `MvpCast.cpp`: the rack's length and width from the cast, pinion places, the fan opening from the middle with
  0.022 s per plate, the clock hand finishing its round on the release, the key's place beyond the target, the
  ultimate's reduced hit must match. Free: the plates' shading, the chimes' glow.
- `MvpStage.cpp`: the spring winding in and letting go to the area's radius, the key beside her at 1.7 m, chime
  counts, the leap's arc heights and plate tilts, the landing's delay of 0.12 s, kicks must match. Free: the
  spring's light on the road, the ghost's material.
- `MvpReactions.cpp`: the cracked plate beside her toward the attacker, the key stamped on the road, five cogs
  rolling away, the dim spring must match. Free: the gold's glow in the cracks.
- `MvpUplink.cpp`: disc radius 1.9, the key's clicks coming faster with progress, the pin circle's phase by
  progress, three rims up and down with their speeds must match. Free: the disc's light, mote density.

## Unsettled
- **Code against its comments** (the code holds in each): the palette's header says the team colour enters "only as
  the glow of the mainspring" (`palette.ts:1-2`), while chips, pins, the hit's floor light, the self cast's light and
  the dash's ghost also carry it. `stageFx.ts:2-3` and `uplinkFx.ts:2` say "the key over her head"; the constants put
  it beside her at shoulder height, 1.05 m to world −x at 1.7 m (`stageFx.ts:14-16`, `uplinkFx.ts:17-19`). The basic
  hit's comment says the gear "ratchets two teeth on" (`basicAttackFx.ts:124`); at 9 teeth a second over 0.32 or
  0.4 s it steps about three times.
- The key's side offset is in world ground x and does not follow her facing or the camera.
- The dial's hand starts at phase yaw(u); in the shader's own axes that is not the aim's direction on the road
  (the quad's "up" is the shape's −Z). It is kept as written.
- The rack shader does not read the phase; `Rack` passes it all the same.
- **What the beats of Fx.md section 4 do not list and this kit reads**: for `uplinkChannel` the seconds since the
  channel began (the disc's turn and the key's clicks are computed from them; `Progress` alone does not give them
  without the channel's whole length). The beat carries them as `Since`.
- **Pieces born in the future are already visible in the browser** (held at age 0 until their birth time,
  `sudoFx/meshEngine.ts:243-250`): this concerns the escapement trail of the dash (delay W). Whether `Delay` hides a
  piece until then is the runtime's choice.
- Limits of the browser kit: effects sit at her muzzle socket and around her, not on clip markers; the emitter
  is part of the forearm's mesh and does not unfold, so nothing can hang on an unfolding arm; motion is unchecked
  in a film. Her kit uses the final form of the shared effects hook (`FxKit.schedule` serves her staggered
  parts).
