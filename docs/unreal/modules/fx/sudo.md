# SUDO: effect kit

Frame: `../Fx.md`. Reference: `G/sudoFx/` (`G/` = `packages/client/src/game/`). Units in this sheet
are the code's: metres, seconds, radians; the files convert (`CyberlaneCoords`, degrees for `FRotator`).
Ground axes as in `Fx.md` section 4: `u` the aim's unit vector, `n` = (u.y, −u.x) (the caster's right), heights
above the road. Map +y (south) is toward the match camera. A mesh's local axes: X to its right, Y up, Z forward;
`ψ` = atan2(u.x, u.y) is the yaw that turns local +Z onto `u`; rotation is written `rot (rx, ry, rz)` = pitch
about X, yaw about up, roll about Z, applied in the order yaw, pitch, roll; `spin` is the same in rad/s.
`dir(a)` = (sin a, cos a) and `circ(a)` = (cos a, sin a) are ground vectors (map x, map y); `dir(ψ)` = `u`.

**Identity.** SUDO fights with her cybernetic cat tail; its tip is an emitter ringed by eight light segments like
a loading spinner. Signature elements: the eight-segment spinner ring (charge at the tail tip, gate hoops, the
crown over her head, the ring above a kill), painted calligraphic strokes in flat colour bands with one narrow hot
line (crescents, wisps, dome arches, the overhead whip, the dash wake, the Uplink ribbon), thin needles (lance,
tether, rim spikes), the thin-spiked impact star, slim corner brackets, and ground seals with circuit rings and
her emblem, a key crossed with a cat's paw (cat paw alone on the re-entry seal).

**Palette.** Team colour: the body of every stroke, spinner, star, lance and seal, and the first light of most
beats; shaders pass it through `electric()` (see Pools). Apricot `#ffb482` (`SUDO_APRICOT`, the kit's accent): the
warm band inside strokes, spinner panes, the inner part of stars, the second blade of the cone, the third wisp,
every third rim spike and spark, the second light of most beats. Core white `#fff3e2` (`CORE_WHITE`): every star
flare, the accent slot of the take-hit pieces. Warm white `#ffe4c4`: accent slot of the one warm dome arch. Kill
gold `#ffcf5c`: kill seal accent, kill ring, kill star, kill sparks and light. Break red `#ff3b5c`: broken
Uplink, death. Glitch violet `#9e1eff`: every third death spike and death spark, death embers' accent. On
`takeHit` the team slot carries the attacker's colour. Shader constants (linear): hot line (1.0, 0.93, 0.88) × 2.0
in strokes, (1.0, 0.94, 0.88) × 2.4 in lances, (1.0, 0.95, 0.88) × 2.2 in stars, (1.0, 0.93, 0.9) × 1.9 in
spinners, (1.0, 0.95, 0.9) × 1.7 in seals, (1.0, 0.94, 0.92) in domes and columns; gold ring primary of the kill
spinner (1.0, 0.64, 0.08); the pink the stroke's light band leans to (1.0, 0.60, 0.80).

**Kit registration** (`SudoKit.cpp`): `Accent` `#ffb482`; `PrepSocket` `spring_tail_end`; `Replaces` nothing;
cut-in: image `art/vfx/gen/sudo/cutin_sudo.webp`, tag `SUDO // OVERRIDE`, accent not set (the interface's default,
apricot `#ffb482`), focus not set (default `50% 40%`), glyph not set (default: the turning spinner, eight spokes
in a 32-unit box from radius 7.5 to 13, width 3.2, round caps, clockwise from the top in colour and opacity
`#ffffff` 1, `#ffb482` 1, `#ff7fb5` 1, `#ff4f9a` 1, `#ff4f9a` 0.72, `#ffb482` 0.56, `#ffffff` 0.45, `#ffb482`
0.82; one turn per 0.65 s), fallback title `OVERRIDE`.

**Shared layer for this figure** (profile `G/figureFx/sudo.ts`, accent `#ffb482`, muzzle bone `spring_tail_end`
without offset). Shot bolt: style 0, length 3.15, width 0.68, wake length 2.25, wake half-width 0.22. Hand trails,
all on `spring_tail_end`, style 0 (sleek tapered whip), written as duration s / half-width / sweep / arc radius /
arc height / span / side bias: ranged 0.30 / 0.145 / overhead / 0.96 / 1.32 / 148° / −0.34; melee 0.28 / 0.165 /
horizontal / 1.12 / 1.04 / 155° / 0; line cast 0.34 / 0.28 / overhead / 1.45 / 1.55 / 170° / −0.08; cone 0.36 /
0.34 / fan / 1.85 / 1.35 / 165° / 0; circle 0.36 / 0.28 / slam / 1.45 / 1.50 / 160° / −0.18; target 0.30 / 0.24 /
overhead / 1.30 / 1.38 / 135° / −0.32; move 0.32 / 0.24 / dash / 1.35 / 0.95 / 80° / 0; self 0.40 / 0.28 / halo /
1.25 / 1.62 / 310° / 0. Passive: charge scale 0.85, arc style 2 (jagged), arc width 0.17, arc jitter 0.30. The
respawn column and the basic-impact observation (chain arcs) stay. The profile's muzzle burst (spinner, 0.58,
0.14 s), impact (spinner, 0.8, 0.2 s, ring) and cast bursts are the kit-less effects `Fx.md` 7 does not build.

**Writing conventions of the recipes.** Every piece is `pool, life, position, scale a → b, …`. Scale is (X, Y, Z)
with every component resolved (the browser fills a missing start component from X and a missing end component
from its own start; where only X changes, the sheet says so). Not stated means the default: `Ease` 2.2,
`Intensity` 1.8, `Mode` 0, `P1` 0, `Extra` 0, no velocity, no spin, no delay, team slot = `Team`, accent slot =
apricot. `sc(n)` = `ScaledCount(n)`; `rnd(a, b)` = uniform random. `now` in a phase or flow value is the beat's
time in seconds. Sparks: `kind at … velocity … colour, size, life, hdr` with gravity, drag and stretch only when
not the kind's default. A **delayed** piece in the browser stands in its `t` = 0 state from the emit until the
delay has passed (strokes that wipe are invisible at `t` = 0; spinners, lances, seals and domes are visible), and
a mesh delayed by more than 0.25 s or a light delayed by more than 0.05 s is discarded (see Unsettled).

## Pools

In the browser SUDO has no pools of her own; she draws with the sixteen pools of the manager
(`G/sudoFx/sudoFxManager.ts:98-135`). In Unreal they are her kit's: named `sudo:<pool>`, registered by
`SudoPools.cpp`, built in a match she plays in, each with one `.ush` under `Shaders/Sudo/`. This sheet is complete
for them, and its naming of `Mode` and `P1` per look is its own. (The same sixteen shapes and looks exist a second
time as `shared:<pool>` for other kits, written from `fx/shared.md`; her files never emit to those.) All
are translucent with premultiplied alpha, two-sided, no depth write. Parameters per instance: `T` age 0..1,
`Intensity` × (0.72 + 0.28 × Budget), `Mode`, `P1`, `Extra` (x, y, z, w), `Team`, `Accent`.

| Pool | Count | Order | Ground fade | Noise | Look |
|---|---:|---:|---|---|---|
| `sudo:seals` | 16 | 6.45 | yes | yes | seal |
| `sudo:slashes` | 30 | 8.7 | no | yes | stroke |
| `sudo:wisps` | 16 | 8.7 | no | yes | stroke |
| `sudo:arcLines` | 24 | 8.72 | no | yes | stroke |
| `sudo:fanBlades` | 10 | 8.75 | no | yes | stroke |
| `sudo:spirals` | 22 | 8.8 | no | yes | stroke |
| `sudo:domeArcs` | 14 | 8.8 | no | yes | stroke |
| `sudo:dashRibbons` | 8 | 8.85 | no | yes | stroke |
| `sudo:whips` | 6 | 8.88 | no | yes | stroke |
| `sudo:helices` | 10 | 8.98 | no | yes | stroke |
| `sudo:domes` | 10 | 8.3 | no | yes | volume |
| `sudo:columns` | 12 | 8.5 | no | yes | volume |
| `sudo:spinners` | 30 | 8.9 | no | no | spinner |
| `sudo:lances` | 12 | 8.96 | no | yes | beam |
| `sudo:cornerBrackets` | 6 | 9.0 | no | yes | beam |
| `sudo:starbursts` | 24 | 9.05 | no | no | star |

Pools with the same look have one shader text: it is written in the `.ush` of the look's first pool in the
"Files" row of `SudoPools.cpp`, and the `.ush` of every other pool of the look includes that file and returns
its function (`Fx.md` 5.3). Shared by all looks:

```
electric(c): mx = max(c), mn = min(c); p = max(c − 0.92·mn, 0); r = max(p) > 1e-4 ? p·mx/max(p) : c;
             if (r.r > 2·r.g and r.b > 1.5·r.g) r.b = min(1, 1.38·r.b)          → T = electric(Team)
fiery(a):    the same with 0.86 in place of 0.92 and without the blue step       → A = fiery(Accent)
smoothstep(a, b, x) with a > b means the falling form 1 − smoothstep(b, a, x).
open  = 1 away from every figure, 0 on a body or inside a team ring (Fx.md 5.4, body and ring)
openB = the same for bodies only
out   = (colour · Intensity · alpha, alpha) unless a look says otherwise
```

### Unit shapes

- **`sudo:slashes`, `sudo:wisps`, `sudo:arcLines`** (crescent, `geometries.ts:21-69`): a grid of (segs + 1) ×
  (rings + 1) vertices. For i = 0..segs, `s` = i / segs: ang = (s − 0.5) · arc; belly = sin(πs)^0.52 ·
  (0.42 + 0.68 · s^0.72); rOut = 0.84 + 0.16 · sin(0.92πs); rIn = rOut − (rOut − inner) · clamp(belly, 0.05, 1);
  lift = (s − 0.35) · 0.26. For j = 0..rings, `v` = j / rings: r = rIn + (rOut − rIn) · v; camber = sin(πv) ·
  0.18 · belly; vertex (sin ang · r, lift + camber, cos ang · r), UV (s, v). Slashes: arc 1.54π, inner 0.22, 56
  segs, 7 rings. Wisps: arc 0.62π (half span 0.31π), inner 0.86, 32 segs, 2 rings. Arc lines: arc 1.25π, inner
  0.94, 48 segs, 2 rings. The crescent is centred on +Z, its tail at the −X end, its tip at the +X end.
- **`sudo:spirals`** (`:76-132`): strip of 60 segments, `s` = i / 60: ang = 2π · 1.05 · s; r = 0.68 + 0.44 ·
  sin(0.88πs) + 0.10 · sin(2πs); y = 0.08 + 0.87 · s + 0.14 · sin(πs); centre (cos ang · r, y, sin ang · r);
  w = 0.38 · max(0.04, sin(πs)^0.52); the two vertices are centre ∓ (0.82 · cos ang · w, 0.2736 · w, 0.82 ·
  sin ang · w), UV (s, 0) and (s, 1).
- **`sudo:spinners`** (`:139-238`): eight petals of a ring in the XZ plane, inner radius 0.56, outer 1.0,
  thickness 0.085 (y from −0.0425 to +0.0425). Petal k is centred on angle k · π/4 and spans ± (π/8) · 0.78; a
  point at angle a is (cos a · r, y, sin a · r). Each petal: a top and a bottom face of 4 segments along the arc
  (5 columns of an inner and an outer vertex), an outer wall between bottom and top (no inner wall), and two
  end caps. UV.x = k + f · 0.998 + 0.001 with f 0..1 along the petal (caps k + 0.002 and k + 0.998); UV.y 0 at
  the inner edge, 1 at the outer edge (the outer wall is 1 throughout).
- **`sudo:starbursts`** (`:245-306`): 18 spikes from the origin. Lengths 1.85, 0.92, 1.48, 0.78, 1.92, 1.05,
  1.62, 0.76, 1.78, 0.96, 1.44, 0.84, 1.88, 1.02, 1.54, 0.80, 1.72, 0.98; half widths 0.056, 0.036, 0.048,
  0.032, 0.060, 0.038, 0.050, 0.032, 0.054, 0.036, 0.046, 0.034, 0.058, 0.038, 0.048, 0.032, 0.052, 0.036. Spike
  i: a = i / 18 · 2π + (frac(i · 1.618) − 0.5) · 0.16; U = normalize(cos a, sin(2a + 0.7i) · 0.34, sin a);
  T = normalize(−U.z, 0.25, U.x); Q = U × T; mid = 0.24 · length. Two crossed blades per spike, with B = T ·
  halfWidth for the first and B = Q · halfWidth · 0.75 for the second: four vertices (0, 0, 0) UV (0, 0.5);
  U · mid − B UV (0.24, 0); U · length UV (1, 0.5); U · mid + B UV (0.24, 1); two triangles.
- **`sudo:domes`** (`:309-311`): a sphere cap of radius 1 around the origin, 40 segments around, 18 from the
  pole (+Y) down to the polar angle 0.52π (3.6° below the equator). UV.x around, UV.y 1 at the pole and 0 at
  the lower edge.
- **`sudo:columns`** (`:314-318`): an open cylinder wall, radius 1 at y = 0, radius 0.86 at y = 1, 36 segments
  around, 8 up. UV.x around, UV.y = y.
- **`sudo:domeArcs`** (`:325-356`): strip of 56 segments, `s` = i / 56: ang = (s − 0.5) · 1.15π; rise =
  sin(πs)^0.8; half = 0.2 · max(0.03, sin(πs)^0.6); out = 0.9 − 0.5 · rise; up = 0.35 + 0.6 · rise; for sgn = −1
  (UV.y 0) and +1 (UV.y 1): vertex (sin ang · (1 + sgn · half · out), 0.04 + rise + sgn · half · up, cos ang ·
  (1 + sgn · half · out)), UV.x = s. The arch stands on the unit circle, its crown over +Z at height 1.04.
- **`sudo:fanBlades`** (`:364-398`): strip of 44 segments, `s` = i / 44: r = 0.12 + 0.8 · s^0.55; q =
  clamp((s − 0.22) / 0.78, 0, 1); ang = (π/6) · (−0.84 + 1.66 · q²(3 − 2q)); w = 0.24 · max(0.04, sin(πs)^0.6) ·
  (0.3 + 0.7 · sin(min(1, 1.25s) · π/2)); centre (sin ang · r, 0.12 · sin(πs), cos ang · r); vertices centre +
  sgn · (sin ang · w, 0.25 · w, cos ang · w), sgn −1 with UV.y 0, +1 with UV.y 1; UV.x = s. Drawn for a cone
  of 60°; X scale widens it, a negative X scale mirrors it.
- **`sudo:cornerBrackets`** (`:404-429`): in the XY plane (z = 0), a square of half size 1. At each corner
  (±1, ±1) two bars of length 0.42 and width 0.07 run from the corner along the two edges; a bar is a quad
  centred on the edge line, UV.x 0.2 at the corner and 0.8 at its far end, UV.y 0 and 1 across.
- **`sudo:lances`** (`:435-462`): two crossed blades along +Z from 0 to 1, one in the XZ plane and one in the
  YZ plane, 14 segments, `s` = i / 14: half = 0.5 · (0.12 + 0.88 · s^1.4) · min(1, 9 · (1 − s)); vertices at
  ∓ half on the blade's axis, z = s; UV (s, 0) and (s, 1).
- **`sudo:helices`** (`:468-506`, built with 2.6 turns, radius 0.52, width 0.16, 48 segments): two strands, h =
  0 and 1, turning in opposite directions (d = +1, −1) with phase hπ. `s` = i / 48: env = sin(πs)^0.55; r =
  0.52 · (0.28 + 0.72 · env); a = 2π · 2.6 · s · d + hπ; centre (cos a · r, sin a · r · 0.72, s); w = 0.16 ·
  (0.35 + 0.65 · env); vertices centre ∓ (0.85 · cos a · w, 0.26 · w, 0); UV (s, 0) and (s, 1).
- **`sudo:whips`** (`:512-550`): two strands of 44 segments, (dx, dy, sw) = (0, 0, 0.42) and (0.26, 0.18, 0.26).
  `s` = i / 44: arch = sin(πs); z = s − 0.24 · sin(2πs) · (1 − s); x = 1.06 · arch^0.78 + dx · arch; y = 1.02 ·
  (1 − s) + 0.14 · s + 3.15 · arch^0.78 + dy · arch; w = sw · max(0.06, sin(πs)^0.44 · (0.48 + 0.62 · s));
  vertices (x − w, y, z) UV (s, 0) and (x + w, y + 0.22 · w, z) UV (s, 1). It leaves the caster at height 1.02,
  peaks at 3.73 at the middle and lands at z = 1, height 0.14.
- **`sudo:dashRibbons`** (`:556-608`): three strands of 38 segments along +Z, (side, archX, archY, z0, z1, y0,
  y1, rw) = (1, 1.05, 0.62, −0.12, 0.9, 0.9, 1.05, 0.44), (−1, −0.72, 0.16, −0.06, 0.9, 0.5, 0.66, 0.34), (1,
  1.42, 0.5, −0.3, 0.72, 0.86, 1.0, 0.1). `s` = i / 38: arch = sin(πs); cx = archX · arch^0.78 · (1 − 0.42s);
  cy = y0 + (y1 − y0) · s + archY · arch · (1 − 0.30s); cz = z0 + (z1 − z0) · s; w = rw · max(0.05,
  sin(πs)^0.48 · (0.42 + 0.68s)); vertices (cx ∓ 0.88 · side · w, cy ∓ 0.2016 · w, cz); UV (s, 0) and (s, 1).
- **`sudo:seals`** (`:611-615`): a flat quad on the road, x and z from −1 to 1, y = 0. UV.x = (x + 1) / 2,
  UV.y = (1 − z) / 2, so the shader's `p` = UV · 2 − 1 is (local x, −local z): `p.y` = −1 is the forward edge.

### Stroke look (`sudo:slashes`, `sudo:wisps`, `sudo:arcLines`, `sudo:fanBlades`, `sudo:spirals`, `sudo:domeArcs`, `sudo:dashRibbons`, `sudo:whips`, `sudo:helices`, `strokeShader.ts:25-99`)

`Mode`: 0 slash (opaque, wipes in from tail to tip), 1 ribbon (sheer body between its lines, present at once),
2 wake (sheer, fainter; no SUDO beat uses it), 3 sweep (sheer, wipes in). `P1`: flow speed of the bristle
texture. `Extra`: when `Extra.w` > 0.5 the stroke is cut toward the camera at map y = `Extra.y` + `Extra.z`
(centre and reach in metres). `s` = UV.x (tail 0, tip 1), `v` = UV.y (inner 0, outer 1). `strokeShader.ts:25-99`.

```
sheer = Mode ≥ 0.5;  wipes = Mode < 0.5 or Mode ≥ 2.5
nA = Noise(s·1.3 − Time·P1·0.16, v·0.62 + 0.13);  nB = Noise(s·2.9 − Time·P1·0.31 + 0.37, v·1.7 + 0.41)
bristle = sat(max(nA.r, nA.g)·0.75 + max(nB.r, nB.g)·0.55);  fine = sat(nB.b·0.6 + nA.b·0.4)
wipe = wipes ? smoothstep(0, sheer ? 0.24 : 0.14, T) : 1
lead = wipes ? smoothstep(wipe·1.06, wipe·1.06 − 0.05, s) : 1
diss = smoothstep(0.42, 1, T)                       // from 42 % of life the inner edge eats outward, tail first
inner = diss·(0.70 + 0.45·(1 − s));  body = smoothstep(inner + 0.02, inner + 0.16, v + (bristle − 0.3)·0.34)
outerEdge = smoothstep(1, 0.955, v);  tail = smoothstep(0.02, 0.34, s + (bristle − 0.35)·0.42 − diss·0.25)
tip = smoothstep(1, 0.975, s);  shape = body·outerEdge·tail·tip·lead;  gone = 1 − smoothstep(0.86, 1, T)
kept = Extra.w > 0.5 ? 1 − smoothstep(Extra.z − 0.5, Extra.z + 0.1, mapY − Extra.y) : 1
discard if shape·gone·kept < 0.02
deep = T·(0.40, 0.26, 0.58);  light = mix(T, (1, 0.60, 0.80), 0.3)·1.08;  warm = A·1.25;  hot = (1, 0.93, 0.88)·2.0
w = v + (bristle − 0.3)·0.14
col = mix(deep, T, smoothstep(0.20, 0.26, w))                                   // shadow tone, then team
col = mix(col, warm, smoothstep(0.30, 0.33, w)·smoothstep(0.54, 0.50, w)·(0.55 + 0.45·smoothstep(0.10, 0.30, bristle + fine·0.2)))
col = mix(col, light, smoothstep(0.66, 0.70, w)·smoothstep(0.92, 0.88, v)·(sheer ? 0.25 : 1))
hotFrom = sheer ? 0.80 : 0.79
hotLine = smoothstep(hotFrom, hotFrom + 0.03, w)·smoothstep(0.88, 0.85, v)·smoothstep(0.05, 0.30, s)·smoothstep(1, 0.82, s)
col = mix(col, hot, hotLine)
fillAlpha = !sheer ? 0.92 : (Mode == 2 ? 0.18 : 0.26);  lineAlpha = max(hotLine, smoothstep(0.90, 0.94, v))
alpha = shape·gone·kept·max(fillAlpha·mix(0.55, 1, smoothstep(0.2, 0.5, w)), lineAlpha·0.95)
alpha *= mix(mix(0.06, 0.24, lineAlpha), 1, open);  col *= mix(0.72, 1, open)        // over figures and rings
```

Bands from the inner edge outward: shadow tone to 0.20–0.26, team, warm band 0.30–0.54, team, light band from
0.66–0.70 to 0.88–0.92, hot line from 0.79 to 0.85–0.88, team rim line above 0.90–0.94. Over a figure or ring the
fill keeps 6 %, the lines 24 %.

### Spinner look (`sudo:spinners`, `shaders.ts:54-107`)

`Mode`: 0 burst (fades out), 1 held (no fade), 2 gold (the kill ring, fades). `P1`: phase of the chasing wave.
`Extra.x`: opacity of the panes, 0..1.

```
seg = floor(UV.x);  segU = (seg + 0.5)/8;  lu = frac(UV.x);  rv = sat(UV.y)
edge = min(min(lu, 1 − lu)·1.35, min(rv, 1 − rv));  border = 1 − smoothstep(0.05, 0.24, edge)
innerRim = 1 − smoothstep(0, 0.32, rv)
wave = frac(segU − P1);  lead = smoothstep(0, 0.82, wave);  hotHead = smoothstep(0.66, 0.98, wave)
rim = (1 − P.Facing)^1.5                    // P.Facing is |N·V| (Fx.md 5.3)
fade = Mode == 1 ? 1 : 1 − smoothstep(0.52, 1, T)
primary = Mode == 2 ? (1, 0.64, 0.08) : T
pane = mix(primary·0.55, A·0.7, clamp(innerRim·0.4 + hotHead·0.3, 0, 0.7))
line = mix(primary·1.15, (1, 0.93, 0.9)·1.9, clamp(hotHead·0.75 + rim·0.15, 0, 0.85))
energy = (0.62 + 0.38·lead)·fade;  discard if energy < 0.015
alpha = mix(0.16 + 0.6·sat(Extra.x), 0.92, border)·energy·mix(mix(0.1, 0.4, border), 1, open)
col = mix(pane, line, border)
```

A segment is an outline with a faint tinted pane; the wave brightens one segment after the other around the
ring. Over a figure or ring: panes 10 %, outlines 40 %.

### Star look (`sudo:starbursts`, `shaders.ts:114-144`)

No parameters. `a` = UV.x (centre 0, tip 1), `c` = |UV.y · 2 − 1|.

```
reach = mix(0.30, 1.0, smoothstep(0, 0.16, T));  release = smoothstep(0.22, 1, T)·1.05 − 0.04
span = smoothstep(reach, reach − 0.10, a)·smoothstep(release, release + 0.08, a)
blade = smoothstep(0.62, 0.3, c)·span;  discard if blade < 0.02
col = mix(A·1.5, T·1.15, smoothstep(0.22, 0.42, a));  col = mix(col, T·(0.5, 0.32, 0.66), smoothstep(0.72, 1, a))
col = mix(col, (1, 0.95, 0.88)·2.2, smoothstep(0.10, 0.03, a) + smoothstep(0.16, 0, c)·smoothstep(0.4, 0.15, a)·0.6)
alpha = blade·0.95·mix(0.2, 1, openB)
```

The spikes snap out over the first 16 % of life, then let go of the centre from 22 % and fly outward. Over a
body 20 %.

### Volume look (`sudo:domes`, `sudo:columns`, `shaders.ts:150-220`)

`Mode`: 0 dome, 1 column held, 2 column burst. `P1`: level 0..1 of a held column. No figure factor (the column
opens its own window). Output is nearly additive: (col · mask · Intensity, alpha as given).

```
ndv = P.Facing (|N·V|, Fx.md 5.3);  fres = max(1 − ndv, 1e-4)^1.85
Mode 0 (h = UV.y, 1 at the pole):
  flowA = Noise(UV.x·3 + Time·0.85, h·2.4 − T·1.4).r;  flowB = Noise(UV.x·5 − Time·1.15, h·3.2 − T·2.1).g
  veins = smoothstep(0.42, 0.88, flowA·0.58 + flowB·0.42)
  crownBand = smoothstep(0.20, 0, 1 − h)·0.88;  edgeFade = smoothstep(0, 0.34, h);  fade = 1 − smoothstep(0.45, 1, T)
  mask = (fres²·0.95 + veins·0.38·(0.35 + 0.65·fres) + crownBand·0.72)·edgeFade·fade;  discard if mask < 0.012
  col = mix(T·1.35, A·1.45, clamp(veins·0.45 + crownBand·0.35, 0, 0.75)) + (1, 0.94, 0.92)·fres^3.6·0.65
  alpha = clamp(mask·0.14, 0, 0.20)
Mode 1 and 2 (h = UV.y, 0 at the road):
  topFade = 1 − smoothstep(0.72, 1, h);  botFade = smoothstep(0, 0.04, h)
  n1 = Noise(UV.x·3 + Time·0.22, h·0.85 − Time·1.65).r;  n2 = Noise(UV.x·6 − Time·0.34, h·1.75 − Time·2.35).b
  rayA = max(0, sin(UV.x·2π·8 + Time·0.65)·0.5 + 0.5)^14;  rayB = max(0, sin(UV.x·2π·15 − Time·1.05 + 1.1)·0.5 + 0.5)^24
  rays = rayA·(0.58 + 0.42·n1) + rayB·(0.85 + 0.15·n2)
  hEdge = sat(1 − |Nh·Vh|)^2.2        // Nh, Vh: normal and view direction flattened to the ground plane (browser);
                                      // here hEdge = sat(1 − P.Facing)^2.2: the column's wall is near upright and the
                                      // camera looks down at a fixed pitch, so the two fall off alike (free: shading)
  front = 1 on the face toward the camera, else 0   // the material's two-sided sign (the glue's face sign); a .ush
                                      // that has none takes front = 1 (the near shell's window, no back glow)
  frontWindow = mix(0.88, 0.04 + 0.96·hEdge^1.6, front);  edgeCurtain = hEdge^1.8·(0.55 + 0.45·n1)
  backGlow = (1 − front)·(Mode == 1 ? 0.16 : 0.22·(1 − T))·(0.55 + 0.45·n1)
  shell = backGlow + edgeCurtain·(Mode == 1 ? 0.85 : 0.92) + rays·(Mode == 1 ? 1.05 : 1.15)·frontWindow
  fade = Mode == 1 ? 0.66 + 0.34·P1 : 1 − smoothstep(0.45, 1, T)
  mask = shell·topFade·botFade·fade·(Mode == 1 ? 0.52 : 0.62);  discard if mask < 0.01
  col = mix(T·1.38, A·1.48, clamp(rayB·0.68 + n2·0.22, 0, 0.72)) + (1, 0.94, 0.92)·clamp(rayB·0.48·frontWindow, 0, 0.58)
  alpha = clamp(mask·0.04, 0, 0.07)
```

The column's front face is a clear window over the body (4 % at its middle, full at its left and right edges);
its back wall and edges glow, with 8 broad and 15 fine vertical rays.

### Beam look (`sudo:lances`, `sudo:cornerBrackets`, `shaders.ts:226-261`)

`Mode`: 0 held, 1 snap (collapses onto its line from 25 % of life). `a` = UV.x, `c` = |UV.y · 2 − 1|.

```
flow = Noise(a·1.8 − Time·3.1, UV.y·0.9).r
collapse = Mode < 0.5 ? 1 : 1 − smoothstep(0.25, 1, T)
ends = smoothstep(0, 0.03, a)·smoothstep(1, 0.97, a);  width = mix(0.45, 1, a)·collapse·(0.86 + 0.28·flow)
sheath = smoothstep(width, width·0.86, c)·ends;  line = smoothstep(width·0.30, width·0.16, c)·ends
discard if sheath < 0.02
col = mix(T·(0.5, 0.32, 0.66), T·1.15, smoothstep(width·0.95, width·0.70, c))
col = mix(col, A·1.35, smoothstep(width·0.55, width·0.42, c)·step(0.35, flow))
col = mix(col, (1, 0.94, 0.88)·2.4, line)
alpha = sheath·0.92·mix(mix(0.15, 0.5, line), 1, openB)
```

A hot line in a hard-edged team sheath with broken warm strands. Over a body: sheath 15 %, line 50 %.

### Seal look (`sudo:seals`, `shaders.ts:309-572`)

`Mode` 0 ultimate seal, 1 slam crater, 2 cone sector, 3 dash chevrons, 4 Uplink seal, 5 stamp (`Extra.x` 0 kill,
1 re-entry, 2 death). `fade` = min(1, (1 − T) · 2.4) × Budget (the ground fade). `p` = UV · 2 − 1 (see the unit
shape), r = |p|, ang = atan2(p.y, p.x), `ua` = frac((ang + 2π) / 2π), nFlow = Noise(p · 0.65 + (Time · 0.18,
−Time · 0.12)).r. `fill(d)` = 1 − smoothstep(0, max(fwidth(d) · 1.4, 0.004), d). `ring(R, w)` = fill(|r − R| − w).

```
keyPaw(q):  bow = |length(q − (−0.26, 0)) − 0.16| − 0.045;  shaft = max(|q.y| − 0.042, |q.x − 0.08| − 0.23)
            t1 = max(|q.x − 0.18| − 0.036, |q.y + 0.095| − 0.075);  t2 = max(|q.x − 0.27| − 0.036, |q.y + 0.085| − 0.065)
            pad = length((q − (0.05, 0.22))·(0.84, 1.15)) − 0.115
            toes = min(length(q − (−0.075, 0.35)) − 0.048, length(q − (0.05, 0.38)) − 0.052, length(q − (0.175, 0.35)) − 0.048)
            return min(bow, shaft, t1, t2, pad, toes)
catPaw(q):  pad = length((q − (0, −0.08))·(0.80, 1.12)) − 0.22
            toes = min(length(q − (−0.24, 0.14)) − 0.085, length(q − (−0.08, 0.26)) − 0.092,
                       length(q − (0.09, 0.26)) − 0.092, length(q − (0.24, 0.14)) − 0.085);  return min(pad, toes)
mini(q, t): a = frac((atan2(q.y, q.x) + 2π)/2π);  sp = frac(a·8 − t)
            return fill(|length(q) − 0.68| − 0.28)·smoothstep(0.10, 0.17, sp)·(1 − smoothstep(0.83, 0.90, sp))
segs(x, lo0, lo1, hi0, hi1) = smoothstep(lo0, lo1, x)·(1 − smoothstep(hi0, hi1, x))

Mode 0 (discard r > 1.02):  e = 1 − (1 − min(1, T·2.4))³
  outerEdge = max(ring(0.965, 0.022), ring(0.915, 0.011)·0.85);  outerGlow = exp(−((r − 0.95)·11)²)·0.88
  innerSpinner = ring(0.34, 0.052)·segs(frac(ua·8 − Time·0.72), 0.11, 0.17, 0.83, 0.89)
  ringA = ring(0.54, 0.012);  ringB = ring(0.78, 0.015)
  ticks = step(0.55, frac(ua·32 + Time·0.15))·ring(0.86, 0.028)·0.78
  traces = fill(|frac(ua·24 + 0.03) − 0.5|·r·1.45 − 0.009)·step(0.38, r)·step(r, 0.92)·(0.48 + 0.52·nFlow)
  triA = mod(ang + 2π + 1.0472, 2.0944) − 1.0472;  med = mini(((cos triA, sin triA)·r − (0.64, 0))/0.145, Time·0.95)
  triB = mod(ang + 2π + 2.0944, 2.0944) − 1.0472;  glyph = fill(keyPaw(((cos triB, sin triB)·r − (0.66, 0))/0.16))
  wave = exp(−((r − mix(0.20, 0.98, e))·14)²)·(1 − T)
  wash = (1 − smoothstep(0.84, 0.98, r))·(0.02 + 0.05·nFlow)·(1 − T·0.48)
  lineW = max(outerEdge, innerSpinner, med, ringA·0.8, ringB·0.9, ticks, traces·0.72, glyph·0.95)
  mask = max(lineW, outerGlow, wave, wash)·fade
  accentMix = sat(innerSpinner·0.72 + med·0.65 + glyph·0.90 + wave·0.55 + ringB·0.35)
  hot = sat(outerEdge·0.55 + innerSpinner·0.62 + med·0.75 + wave·0.72)

Mode 1 (discard r > 1.02):  e = 1 − (1 − min(1, T·2.8))³
  outerRing = max(ring(0.96, mix(0.026, 0.015, T)), ring(0.87, 0.011)·0.85);  outerGlow = exp(−((r − 0.95)·16)²)·0.72
  c1 = fill(|frac(ua·12 + 0.09·sin(r·19 + nFlow·5.6)) − 0.5|·r·1.15 − mix(0.022, 0.009, r))·step(0.24, r)·step(r, 0.95)
  c2 = fill(|frac(ua·18 + 0.07·cos(r·28 − nFlow·4.8) + 0.33) − 0.5|·r·1.25 − mix(0.014, 0.007, r))·step(0.36, r)·step(r, 0.92)·0.80
  cracks = max(c1, c2);  coreSpin = mini(p/0.36, Time·0.55);  coreRim = ring(0.38, 0.016)
  centerGlow = exp(−r²·11)·0.42·(1 − T·0.62);  shock = exp(−((r − mix(0.18, 0.96, e))·18)²)·(1 − T)·0.65
  scorch = (1 − smoothstep(0.66, 0.98, r))·0.06·(1 − T·0.55)·(0.45 + 0.55·nFlow)
  lineW = max(outerRing, cracks, coreSpin, coreRim);  mask = max(lineW, outerGlow, centerGlow, shock, scorch)·fade
  accentMix = clamp(coreSpin·0.94 + coreRim·0.80 + centerGlow·0.75 + cracks·0.28, 0, 0.96)
  hot = clamp(coreSpin·0.52 + centerGlow·0.48 + shock·0.52 + cracks·0.35, 0, 0.72)

Mode 2:  halfA = max(0.25, Extra.x);  cA = |atan2(p.x, −p.y)|        // angle from the forward axis
  discard if r > 1.02 or cA > halfA + 0.06
  inSector = fill(cA − halfA)·fill(r − 0.985)
  edgeArc = max(ring(0.965, 0.018), ring(0.915, 0.009)·0.85)·fill(cA − halfA);  arcGlow = exp(−((r − 0.95)·18)²)·inSector·0.72
  ticks = step(0.56, frac(cA/halfA·18))·ring(0.938, 0.018)·inSector·0.78
  sideEdge = fill(|cA − halfA|·max(r, 0.14) − 0.016)·fill(r − 0.985)·step(0.08, r)
  sweepWave = exp(−((r − mix(0.28, 0.96, min(1, T·2.2)))·16)²)·inSector·0.55
  wash = inSector·(0.015 + 0.03·nFlow)·(1 − T·0.55)
  lineW = max(edgeArc, sideEdge, ticks);  mask = max(lineW, arcGlow, sweepWave, wash)·fade
  accentMix = clamp(sweepWave·0.65 + edgeArc·0.42, 0, 0.82);  hot = clamp(edgeArc·0.42 + sideEdge·0.35 + sweepWave·0.45, 0, 0.65)

Mode 3:  lane = |p.x|;  discard if lane > 0.86;  along = (1 − p.y)·0.5     // 0 at the back edge, 1 at the forward edge
  ph = frac((along + lane·0.42)·3.8 − Time·3.4)
  chev = fill(|ph − 0.5| − 0.115)·smoothstep(0.74, 0.54, lane)·smoothstep(0.05, 0.16, along)·smoothstep(0.98, 0.86, along)
  glow = exp(−((ph − 0.5)·6.2)²)·smoothstep(0.78, 0.36, lane)·smoothstep(0.04, 0.16, along)·smoothstep(0.98, 0.84, along)·0.72
  boost = exp(−lane²·12)·chev;  wash = exp(−lane²·6.5)·(0.10 + 0.20·nFlow)·smoothstep(0.05, 0.18, along)·(1 − T·0.45)
  lineW = chev;  mask = max(chev, glow, wash)·fade
  accentMix = clamp(boost·0.48 + chev·0.18, 0, 0.65);  hot = clamp(boost·0.52 + chev·0.24, 0, 0.65)

Mode 4 (discard r > 1.02):  prog = sat(Extra.x);  ant = sat(Extra.y);  enemy = Extra.z ≥ 0.5
  cw = frac((atan2(p.x, −p.y) + 2π)/2π)
  track = ring(0.76, 0.028)·0.42;  progArc = ring(0.76, mix(0.048, 0.068, ant))·step(cw, max(0.02, prog))
  innerSpin = ring(0.46, 0.105)·segs(frac(ua·8 − Time·(0.58 + prog·0.95)), 0.09, 0.15, 0.85, 0.91);  innerRing = ring(0.31, 0.016)
  outerRing = max(ring(0.91, 0.018), ring(0.96, 0.010)·0.8);  ticks = step(0.58, frac(ua·24 + Time·0.22))·ring(0.85, 0.028)·0.8
  symA = mod(ang + 2π + 0.7854, 1.5708) − 0.7854;  glyph = fill(keyPaw(((cos symA, sin symA)·r − (0.84, 0))/0.165))·0.95
  warn = enemy ? ring(mix(0.98, 0.82, frac(Time·2)), 0.038)·step(0.52, |frac(ua·4 + 0.125) − 0.5|·2) : 0
  squeeze = ant > 0.01 ? ring(mix(0.72, 0.24, ant²), 0.048)·ant : 0
  coreGlow = smoothstep(0.18, 0.38, r)·exp(−((r − 0.48)·5.2)²)·(0.18 + 0.18·prog + 0.18·ant)
  lineW = max(track, progArc, innerSpin, innerRing, outerRing, ticks, glyph, warn, squeeze);  mask = max(lineW, coreGlow)·fade
  accentMix = clamp(innerSpin·0.78 + glyph·0.96 + squeeze·0.82 + coreGlow·0.35, 0, 0.92)
  hot = clamp(innerSpin·0.36 + progArc·(0.30 + 0.35·ant) + squeeze·0.68, 0, 0.58)

Mode 5 (discard r > 1.02):  e = 1 − (1 − min(1, T·2.3))³
 Extra.x < 0.5, kill:
  ringS = ring(0.64, 0.105)·segs(frac(ua·8 − Time·0.65), 0.11, 0.17, 0.83, 0.89);  innerRim = ring(0.49, 0.018)
  outerRim = max(ring(0.84, 0.020), ring(0.94, 0.014)·0.85);  stamp = fill(keyPaw(p/0.62))
  rays = fill(|frac(ua·12) − 0.5|·r·1.4 − 0.011)·step(0.72, r)·step(r, 0.96)·0.78;  glow = exp(−r²·4.5)·(1 − T·0.45)·0.34
  lineW = max(ringS, stamp, innerRim, outerRim, rays);  mask = max(lineW, glow)·fade
  accentMix = sat(ringS·0.94 + stamp·0.98 + innerRim·0.65 + glow·0.55);  hot = clamp(stamp·0.72 + ringS·0.48 + glow·0.28, 0, 0.76)
 Extra.x < 1.5, re-entry:
  innerSpin = ring(0.44, 0.082)·segs(frac(ua·8 − Time·0.75), 0.10, 0.16, 0.84, 0.90);  midRing = ring(0.68, 0.022)
  outerRing = max(ring(0.88, 0.020), ring(0.96, 0.012)·0.78);  ticks = step(0.55, frac(ua·24 + Time·0.25))·ring(0.78, 0.032)·0.84
  paw = fill(catPaw((p − (0, −0.68))/0.26));  pawRing = fill(|length(p − (0, −0.68)) − 0.16| − 0.016)
  glow = smoothstep(0.20, 0.42, r)·exp(−((r − 0.48)·4.5)²)·(0.28 + 0.24·(1 − T))
  lineW = max(innerSpin, paw, pawRing, midRing, outerRing, ticks);  mask = max(lineW, glow)·fade
  accentMix = clamp(innerSpin·0.82 + paw·0.96 + pawRing·0.75 + midRing·0.45, 0, 0.96);  hot = clamp(innerSpin·0.48 + paw·0.78 + outerRing·0.36, 0, 0.72)
 else, death:
  jitter = 0.07·sin(ua·24 + T·10);  seg = segs(frac(ua·8 − T·0.30), 0.13, 0.20, 0.76, 0.83)
  rR = mix(0.48, 0.72, e) + jitter·step(0.5, frac(ua·8));  ringD = fill(||r − rR| − mix(0.09, 0.045, T)| − 0.012)·seg
  cracks = fill(|frac(ua·14 + 0.09·sin(r·18 + nFlow·4.5)) − 0.5|·r·1.15 − 0.016)·step(0.26, r)·step(r, 0.96)
  glitch = ring(mix(0.58, 0.94, e), 0.018)·step(0.32, frac(ua·12 + nFlow·3))
  glow = smoothstep(0.22, 0.46, r)·exp(−((r − 0.54)·3.8)²)·(1 − T·0.55)·0.16;  lying = smoothstep(0.32, 0.5, r)
  lineW = max(ringD, cracks·0.7, glitch)·lying;  mask = max(lineW, glow·lying)·fade
  accentMix = clamp(ringD·0.35 + cracks·0.65, 0, 0.85);  hot = clamp(ringD·0.52 + cracks·0.34, 0, 0.68)

all modes:  discard if mask < 0.01
  col = mix(T·1.12, A·1.3, accentMix);  col = mix(col, (1, 0.95, 0.9)·1.7, hot²·0.38)
  k = mix(0.1, 1, open);  out = (col·mask·Intensity·k, clamp(lineW·0.42 + mask·0.10, 0, 0.52)·k)
```

The outer line of modes 0, 1 and 2 lies at 0.96 to 0.985 of the quad's half size, so a seal scaled to a radius
shows that radius. Inside a team ring and under a body a seal keeps 10 %.

## Files

| File | Beats | Reference |
|---|---|---|
| `SudoKit.cpp` | registers the kit `sudo` | `G/sudoFx/sudoKit.ts:19-67`, `G/figureFx/sudo.ts:1-98`, `G/sudoFx/cutIn.ts:181-208` |
| `SudoPools.cpp` | `sudo:slashes`, `sudo:wisps`, `sudo:arcLines`, `sudo:fanBlades`, `sudo:spirals`, `sudo:domeArcs`, `sudo:dashRibbons`, `sudo:whips`, `sudo:helices`, `sudo:domes`, `sudo:columns`, `sudo:spinners`, `sudo:lances`, `sudo:cornerBrackets`, `sudo:starbursts`, `sudo:seals` and `Shaders/Sudo/{Slashes,Wisps,ArcLines,FanBlades,Spirals,DomeArcs,DashRibbons,Whips,Helices,Domes,Columns,Spinners,Lances,CornerBrackets,Starbursts,Seals}.ush`; six shader texts for the sixteen (the browser's six fragment shaders, `sudoFxManager.ts:119-134`): the stroke look is written in the file of slashes and included by those of wisps, arcLines, fanBlades, spirals, domeArcs, dashRibbons, whips and helices; the volume look in the file of domes, included by that of columns; the beam look in the file of lances, included by that of cornerBrackets; spinners, starbursts and seals have a text of their own (`Fx.md` 5.3) | `G/sudoFx/sudoFxManager.ts:98-135`, `geometries.ts:1-615`, `shaders.ts:23-572`, `strokeShader.ts:1-99` |
| `SudoBasicAttack.cpp` | `sudo.basicPrep`, `sudo.basicWindup`, `sudo.basicRangedRelease`, `sudo.basicMeleeRelease`, `sudo.basicHit` | `basicAttackFx.ts:1-283` |
| `SudoLine.cpp` | `sudo.castLineAnticipation`, `sudo.castLineRelease`, `sudo.projectile` | `qLanceFx.ts:1-120` |
| `SudoCone.cpp` | `sudo.castConeAnticipation`, `sudo.castConeRelease` | `wConeFx.ts:1-96` |
| `SudoCircle.cpp` | `sudo.castCircleAnticipation`, `sudo.castCircleRelease` | `eSlamFx.ts:1-111` |
| `SudoTarget.cpp` | `sudo.castTargetAnticipation`, `sudo.castTargetRelease` | `fLockFx.ts:1-89` |
| `SudoDash.cpp` | `sudo.castMoveAnticipation`, `sudo.castMoveRelease`, `sudo.dash` | `dashFx.ts:1-114` |
| `SudoUltimate.cpp` | `sudo.castSelfAnticipation`, `sudo.castSelfRelease`, and both for every cast with `bUltimate` | `ultimateFx.ts:1-142`, `sudoKit.ts:28-45` |
| `SudoProgramHit.cpp` | `sudo.programHit` | `programHitFx.ts:1-78` |
| `SudoUplink.cpp` | `sudo.uplinkChannel`, `sudo.uplinkDepart`, `sudo.uplinkArrive`, `sudo.uplinkBreak`, `sudo.respawn` | `uplinkFx.ts:1-206`, `sudoKit.ts:49-62, 66` |
| `SudoReactions.cpp` | `sudo.takeHit`, `sudo.kill`, `sudo.death` | `reactionFx.ts:1-224` |

Not answered by the kit: `basicShot` (the shared bolt flies), `uplinkStart`, `figure`. A cast with `bUltimate`
draws the ultimate recipe whatever its shape and nothing of the shape's own (`sudoKit.ts:30, 39`).
`SudoUltimate.cpp` has no header; the cast handlers of `SudoLine.cpp`, `SudoCone.cpp`, `SudoCircle.cpp`,
`SudoTarget.cpp` and `SudoDash.cpp` reach it through the registry (`CyberlaneAbilityRegistry.h`): an anticipation
handler starts with
`if (Beat.bUltimate) { CyberlaneAbilityRegistry().Find(TEXT("sudo.castSelfAnticipation"))->Play(Fx, Beat); return; }`
and a release handler with the same line for `sudo.castSelfRelease`; `sudo.projectile` and `sudo.dash` have no
such branch.
`SudoBasicHit.cpp` (the trial) is folded into `SudoBasicAttack.cpp`.

## SudoBasicAttack.cpp

Shared helper `chips(C, yaw, radius, count)` (`basicAttackFx.ts:25-45`): for i < sc(count): a = yaw + π +
rnd(−0.65π, 0.65π); Diamond (Streak when i mod 4 = 0) at C + dir(a) · radius · rnd(0.92, 1.14), height
rnd(1.0, 1.7); velocity dir(a) · rnd(1.6, 4.2), up rnd(0.3, 1.4); apricot when i mod 3 = 0, else team; size
rnd(0.10, 0.20); life rnd(0.36, 0.58); hdr 1.5.

### sudo.basicPrep
`basicAttackFx.ts:48-61`. Every frame; p = clamp(`Progress`, 0, 1); size = 0.46 − 0.12 · p.
- `sudo:spinners`, life 0.09, at the muzzle (`At`); scale (size, size, size) → (0.72 · size, size, size) (only X
  changes); rot (0.36π, 0, 0); `Mode` 1; `P1` = now · 3.0; `Intensity` 1.2 + 0.4 · p; tag 1000 + unit (held).
- `HL(team, 2.2, 0.7 · p, 0.08)`, priority 1, tag 1000 + unit, at the muzzle.

### sudo.basicWindup
`basicAttackFx.ts:149-152`. Melee only (`bMelee`); ranged draws nothing. lead = `Until` − now; rise =
max(0.02, lead).
- Push the shooter: direction `u`, slide 0.3, tilt 0.18, life rise + 0.24, attack share rise / (rise + 0.24)
  (`pushPeakingIn(lead, 0.24)`: she is furthest forward on the hit).

### sudo.basicRangedRelease
`basicAttackFx.ts:64-146`. step = `Combo` mod 3; finisher = step 2; flip = −1 on step 1, else 1; radius = 3.35
(step 0), 3.2 (step 1), 3.6 (finisher); C = `Origin` − u · 0.38 + n · 0.28 · flip; life = 0.54 (finisher 0.62).
- Push the shooter: direction −u, slide 0.07 (finisher 0.12), tilt 0.06 (0.1), life 0.22, attack share 0.25.
- `sudo:slashes`, life, at C height 1.3; scale (−flip · radius · 0.86, 1.18, radius · 0.8) → (−flip · radius ·
  1.06, 1.3, radius); rot (−0.18 · flip, ψ + π + 0.3 · flip, 0.08 · flip); spin yaw −0.9 · flip; `P1` 4.4;
  `Intensity` 1.18; `Ease` 3.2; `Mode` 0.
- `sudo:arcLines` × 2 with (k, lead, lifeScale) = (1.14, 0.5, 0.8) and (0.7, −0.35, 0.65): life · lifeScale, at C
  height 1.26; scale (−flip · radius · k · 0.84, 1.0, radius · k · 0.8) → (−flip · radius · k · 1.08, 1.0,
  radius · k · 1.02); rot (−0.2 · flip, ψ + π + (0.3 + lead) · flip, 0.1 · flip); spin yaw −1.3 · flip; `P1` 5.0;
  `Intensity` 1.0; `Ease` 3.0.
- Finisher only: `sudo:slashes`, life 0.5, at `Origin` − u · 0.22 height 1.16; team slot apricot, accent slot
  team; scale (radius · 0.74, 1.05, radius · 0.74) → (radius · 0.96, 1.18, radius · 0.96); rot (0.22, ψ + π −
  0.2, −0.14); spin yaw 0.9; `P1` 5.0; `Intensity` 0.95; `Ease` 3.0.
- `StarFlare` at the muzzle: core white, size 0.6 (finisher 0.8), life 0.12, hdr 2.0.
- `chips(C, ψ, radius, 15)` (finisher 20).
- `L(team, 2.6, 1.5, life, 0.02, 3)` at C − u · radius · 0.6 height 1.25; `L(apricot, 1.8, 0.9, 0.36, 0.02, 2)`
  at `Origin` height 0.6.

### sudo.basicMeleeRelease
`basicAttackFx.ts:155-203`. second = `Combo` mod 2 = 1; side = −1 when second, else 1; radius = 3.25 (second
3.4); C = `Origin` + u · 0.45 + n · 0.2 · side; y0 = ψ + 0.5π · side + (0.35, second −0.5).
- If not `bStepped`: push the shooter, direction u, slide 0.12, tilt 0.1, life 0.26, attack share 0.2.
- `sudo:slashes`, life 0.46, at C height 1.22; scale (−side · radius · 0.86, 1.18, radius · 0.8) → (−side ·
  radius · 1.06, 1.32, radius); rot (0.14 · side, y0, −0.16 · side); spin yaw −1.5 · side; `P1` 4.8; `Intensity`
  1.18; `Ease` 3.2.
- `sudo:arcLines` × 2 with (k, lead) = (1.13, 0.4) and (0.66, −0.3): life 0.34, at C height 1.2; scale (−side ·
  radius · k · 0.84, 1.0, radius · k · 0.8) → (−side · radius · k · 1.08, 1.0, radius · k · 1.02); rot (0.16 ·
  side, y0 + lead · side, −0.18 · side); spin yaw −2.0 · side; `P1` 5.2; `Intensity` 1.0; `Ease` 3.0.
- `chips(C, ψ + π, radius, 9)` (so the chips leave forward).
- `L(team, 2.6, 1.5, 0.42, 0.015, 3)` at `Origin` + u · 0.6 height 1.15.

### sudo.basicHit
`basicAttackFx.ts:209-283`. heavy = `bMelee` or `Combo` mod 3 = 2; k = 1.2 heavy, 1.0 light; P = `Target`
position − u · 0.32 at the contact height h (`At`). Values written light / heavy.
- Ranged only, when the shooter's ground position S (`Origin`) is known and d = |P − S| > 1.4: with l = (P − S) /
  d: `sudo:lances`, life 0.26 / 0.3, at S + l · 0.7 height h + 0.02; scale (1.2 / 1.4, 0.65 / 0.8, d − 0.7); rot
  (0, atan2(l.x, l.y), 0); `Mode` 1; `Intensity` 1.15.
- `sudo:starbursts`, life 0.32 / 0.38, at P height h; scale (0.7k, 0.6k, 0.7k) → (2.1k, 1.35k, 2.1k) ranged or
  (1.7k, 1.2k, 1.7k) melee; rot (0.28π, ψ, 0.22); spin roll 0.5; `Intensity` 1.0; `Ease` 3.4.
- Ranged only: `sudo:spinners`, life 0.3 / 0.36, at the target + u · 0.25 height h; scale (0.5k, 0.5k, 0.5k) →
  (1.15k, 0.5k, 0.5k) (only X grows); rot (0.34π, −0.18 when u.x ≥ 0 else 0.18, 0); spin yaw 1.3; `P1` = now ·
  2.5; `Intensity` 1.05; `Ease` 3.0; `Mode` 0.
- `StarFlare` at P height h: core white, size 1.5k ranged or 1.1k melee, life 0.12 / 0.14, hdr 2.4.
- `SparkBurst` at the target height h: team, apricot, sc(18) / sc(26), speed 9.0 / 10.5, direction (u, up 0.26)
  with spread 0.85, size scale 1.5k, hdr 1.7.
- `Embers` at the target: radius 1.2, team, apricot, sc(4) / sc(7), life 0.8, base height 0.42.
- `L(team, 2.8 / 3.2, 1.7 / 2.0, 0.36, 0.015, 4)` at P height h; `L(apricot, 1.8, 1.1, 0.28, 0.015, 3)` at the
  target + u · 0.6 height 0.42.
- Push the target: direction u, slide 0.13 / 0.26, tilt 0.1 / 0.2, life 0.22 / 0.3, attack share 0.2.
- Hit-stop on the target 28 ms / 50 ms. The camera kick is `BeatDispatch`'s (`Fx.md` 4).

## SudoLine.cpp

Helper `wisp(delay, life, side, radius, lift, tilt, colour)` (`qLanceFx.ts:14-31`): m = n · side; `sudo:wisps`,
life, delayed, at `Origin` + m · radius − u · 0.15 height lift; team slot = colour; scale (side · radius, 1,
radius) → (side · radius · 1.08, 1, radius · 1.08); rot (tilt, atan2(−m.x, −m.y) − side · 0.31π, 0); `P1` 5;
`Intensity` 1.1; `Mode` 0; `Ease` 2.4. An arc beside her that ends at her.

### sudo.castLineAnticipation
`qLanceFx.ts:34-54`. W = `Windup`.
- Push the caster: direction −u, slide 0.06, tilt 0.1, life W + 0.08, attack share 0.85.
- `sudo:spinners`, life W + 0.05, at the muzzle; scale (0.7, 0.7, 0.7) → (0.3, 0.7, 0.7) (only X shrinks); rot
  (0.5π, ψ, 0); spin roll 9; `P1` = now · 3; `Intensity` 1.3; `Extra.x` 0.4.
- Five wisps, all life W + 0.16: (0, +1, 2.3, 1.25, 0.2, team); (0, −1, 2.1, 0.8, −0.16, team); (0.03, +1, 1.5,
  1.0, 0.34, apricot); (0.05, −1, 1.35, 1.1, −0.3, team); (0.07, +1, 3.0, 1.5, 0.1, team).
- `L(team, 2.4, 1.1, W + 0.1, W · 0.8, 2)` at the muzzle.

### sudo.castLineRelease
`qLanceFx.ts:57-77`.
- `StarFlare` at the muzzle: core white, 1.2, life 0.12, hdr 2.4.
- Push the caster: direction −u, slide 0.2, tilt 0.13, life 0.34, attack share 0.18. Kick (−u, 5 px, 110 ms).
- Two gate hoops with (along, size, delay) = (0.9, 0.85, 0) and (1.9, 0.62, 0.04): `sudo:spinners`, life 0.36, at
  `Origin` + u · along height 1.12; scale (0.5 · size, 0.5 · size, 0.5 · size) → (1.25 · size, 0.5 · size, 0.5 ·
  size) (only X grows); rot (0.5π, ψ, 0); spin roll 7; `P1` = now · 3 (the release time for both); `Intensity`
  1.3; `Ease` 3.
- `L(team, 2.6, 1.6, 0.3, 0.015, 3)` at `Origin` + u · 1.2 height 1.1.

### sudo.projectile
`qLanceFx.ts:80-120`. Every frame; S = `Origin` (first seen), X = `At` at its height h; len = max(0.4, ground
distance |X − S| + 0.35). `BeatDispatch` takes a shot not seen for more than 0.3 s as first seen anew.
- `sudo:lances`, life 0.1, tag 2000 + `Id` (held), at X + u · 0.35 − u · len height h; scale (1.0, 0.8, len); rot
  (0, ψ, 0); `Mode` 0; `Intensity` 1.15.
- coil = min(len, 3.4): `sudo:helices`, life 0.1, tag 2200 + `Id`, at X − u · coil height h; scale (0.95, 0.95,
  coil); rot (0, ψ, now · 9); `P1` 6.2; `Intensity` 1.1; `Mode` 1.
- `HL(team, 2.4, 1.5, 0.09)`, priority 2, tag 2000 + `Id`, at X.
- When `bShed`: one Streak at X − u · 0.5 + rnd(−0.15, 0.15) on each of the three axes; velocity −u · 3 +
  rnd(−1, 1) on each ground axis, up rnd(0.4, 1.2); apricot with probability 0.4, else team; size 0.08; life
  0.26; hdr 1.6.

## SudoCone.cpp

half = max(0.2, (`AngleDegrees`, or 60 when 0) · π / 360); reach = max(2.5, `Radius`, or `Length` when the
radius is 0, or 5 when both are 0); spread = tan(half) / tan(π/6).

### sudo.castConeAnticipation
`wConeFx.ts:18-21`.
- `StarFlare` at the muzzle: core white, 0.8, life `Windup` + 0.05, hdr 2.2.
- `L(team, 2.4, 0.9, Windup + 0.1, Windup · 0.8, 2)` at `Origin` + u · 1.2 height 1.0.

### sudo.castConeRelease
`wConeFx.ts:23-96`.
- Push the caster: direction u, slide 0.24, tilt 0.18, life 0.38, attack share 0.25. Kick (u, 5 px, 110 ms).
- `sudo:seals`, life 0.62, at `Origin` height 0.09; scale (reach, 1, reach); rot (0, ψ, 0); `Mode` 2; `Intensity`
  0.95; `Extra.x` = half.
- `sudo:fanBlades` × 2 with (side, team slot, accent slot, k, delay, life) = (+1, team, apricot, 1.0, 0, 0.44)
  and (−1, apricot, team, 0.9, 0.05, 0.4): at `Origin` + u · 0.3 height 1.0; scale (side · reach · spread · k,
  reach · 0.5, reach · k · 0.94); rot (0, ψ, 0); `P1` 5; `Intensity` 1.15; `Mode` 0.
- `sudo:lances` × 3 with (turn, len) = (−0.62, 0.8), (0, 0.9), (0.62, 0.8): life 0.2, at `Origin` + u · 0.4
  height 1.05; scale (0.45, 0.3, reach · len); rot (0, ψ + turn · half, 0); `Mode` 1; `Intensity` 1.1.
- Sparks, sc(10), delayed 0.08: a = ψ + rnd(−0.9 · half, 0.9 · half); Diamond (Streak when i mod 3 = 0) at
  `Origin` + dir(a) · reach · 0.98 height rnd(0.7, 1.5); velocity dir(a) · rnd(5, 10), up rnd(0.6, 2.0); apricot
  when i mod 3 = 1, else team; size rnd(0.1, 0.17); life rnd(0.34, 0.52); hdr 1.6.
- `L(team, 2.6, 1.7, 0.4, 0.02, 3)` at `Origin` + u · reach · 0.55 height 1.0; `L(apricot, 2.0, 1.1, 0.36, 0.04,
  2)` at `Origin` + u · reach · 0.9 height 0.6.

## SudoCircle.cpp

R = max(0.8, `Radius`).

### sudo.castCircleAnticipation
`eSlamFx.ts:11-26`.
- `StarFlare` at the muzzle: core white, 0.8, life `Windup` + 0.05, hdr 2.2.
- `sudo:spinners`, life `Windup` + 0.06, at `Aim` height 0.14 (lying flat); scale (1.25R, 0.5, 1.25R) → (0.98R,
  0.5, 0.98R); spin yaw 5; `P1` = now · 2.5; `Intensity` 1.1; `Ease` 2; `Mode` 0.
- `L(team, 2.4, 0.9, Windup + 0.12, Windup · 0.8, 2)` at `Aim` height 0.8.

### sudo.castCircleRelease
`eSlamFx.ts:28-111`. dist = max(0.6, |`Aim` − `Origin`|).
- Push the caster: direction u, slide 0.08, lift 0.34, tilt 0.14, life 0.4, attack share 0.35. Kick (direction
  map +y, 5.5 px, 120 ms).
- `sudo:whips`, life 0.5, at `Origin` height 0; scale (1.3, 1.05, dist) → (1.45, 1.15, dist); rot (0, ψ, 0);
  `P1` 5; `Intensity` 1.15; `Mode` 0; `Ease` 3.
- `sudo:seals`, delayed 0.06, life 1.3, at `Aim` height 0.095; scale (0.98R, 1, 0.98R) → (1.02R, 1, 1.02R);
  `Mode` 1; `Intensity` 1.05.
- `sudo:domes`, delayed 0.06, life 0.6, at `Aim` height 0.04; scale (R, 1.2R, R) → (1.5R, 2.4R, 1.5R); spin yaw
  −1.6; `Mode` 0; `Intensity` 1.35; `Ease` 3.
- Nine rim spikes, i = 0..8: a = i / 9 · 2π + 0.3; back = 0.5 − 0.5 · sin a; H = (1.4 + 2.6 · back) ·
  rnd(0.8, 1.2): `sudo:lances`, delayed 0.06 + i · 0.008, life 0.42, at `Aim` + circ(a) · R · 1.02 height 0.05;
  team slot apricot when i mod 3 = 0, else team; scale (0.42, 0.42, 0.5H) → (0.42, 0.42, H); rot (−π/2, a, 0)
  (standing up); `Mode` 1; `Intensity` 1.1; `Ease` 4. The tall ones stand at the back (map −y).
- Sparks, sc(10), delayed 0.08: a = rnd(0, 2π); Diamond at `Aim` + circ(a) · R height rnd(0.4, 1.0); velocity
  circ(a) · 1.5, up rnd(3, 7); apricot when i mod 3 = 0, else team; size rnd(0.1, 0.18); life rnd(0.5, 0.75);
  hdr 1.6; gravity 2.5.
- `Embers`, delayed 0.1, at `Aim`: radius R, team, apricot, sc(8), life 1.0, base height 0.3.
- `L(team, 2.6, 1.8, 0.5, 0.015, 4)` at `Aim` height 1.1, delayed 0.06 (not drawn as played, see Unsettled);
  `L(apricot, 2.0, 1.0, 0.4, 0.015, 2)` at `Origin` height 1.3.

## SudoTarget.cpp

The brackets stand upright at height 1.05 and lean back toward the camera by −0.5 rad of pitch.

### sudo.castTargetAnticipation
`fLockFx.ts:14-27`.
- `sudo:cornerBrackets`, life `Windup` + 0.04, at `Aim` height 1.05; team slot apricot, accent slot team; scale
  (1.7, 1.7, 1) → (1.0, 1.0, 1); rot (−0.5, 0, 0); `Mode` 0; `Intensity` 1.1; `Ease` 2.4.
- `L(team, 2.2, 0.9, Windup + 0.1, Windup · 0.8, 2)` at `Aim` height 1.0.

### sudo.castTargetRelease
`fLockFx.ts:29-89`. M = the muzzle (`At`) with its height mh; d = `Aim` − M on the ground; dist = max(0.6, |d|);
yt = atan2(d.x, d.y).
- Push the caster: direction u, slide 0.1, tilt 0.12, life 0.3, attack share 0.25. Kick (u, 3.5 px, 100 ms).
- `sudo:cornerBrackets`, life 0.5, at `Aim` height 1.05; team slot apricot, accent slot team; scale (1, 1, 1) →
  (1.12, 1.12, 1); rot (−0.5, 0, 0); `Mode` 1; `Intensity` 1.15.
- `sudo:helices` × 2 with (twist, team slot, life) = (0, team, 0.34) and (0.5π, apricot, 0.3): at M height mh;
  scale (0.7, 0.7, dist); rot (0, yt, twist); spin roll 6; `P1` 6; `Intensity` 1.1; `Mode` 3.
- `sudo:lances`, life 0.26, at M height mh; scale (0.5, 0.4, dist); rot (0, yt, 0); `Mode` 1; `Intensity` 1.15.
  Tether and lance run level at the muzzle's height.
- The cross-cut, for side = +1 and −1: `sudo:lances`, delayed 0.05, life 0.3, at (`Aim`.x − side · 0.884, height
  0.166, `Aim`.y); scale (0.5, 0.5, 2.5); rot (−π/4, side · π/2, 0); `Mode` 1; `Intensity` 1.15. Two strokes of
  2.5 m along map x, rising at 45° through the point at height 1.05.
- `StarFlare` at M: core white, 0.8, life 0.12, hdr 2.2.
- `L(team, 2.4, 1.6, 0.36, 0.015, 4)` at `Aim` height 1.0.

## SudoDash.cpp

### sudo.castMoveAnticipation
`dashFx.ts:13-67`. W = `Windup`; D = `DashLength`; life = W + 0.5.
- Push the caster, starting at now + W: direction u, tilt 0.3 (no slide), life 0.36, attack share 0.2. Kick (u,
  3.5 px, 100 ms).
- `sudo:seals`, life, at `Origin` + u · D · 1.06 height 0.092; scale (0.8, 1, 0.6D) → (0.84, 1, 0.66D); rot (0,
  ψ, 0); `Mode` 3; `Intensity` 1.3. Chevrons on the road ahead of the landing point.
- `sudo:spinners`, life, at `Origin` height 1.04; scale (0.8, 0.8, 0.8) → (1.2, 0.8, 0.8) (only X grows); rot
  (0.36π, −0.22 when u.x ≥ 0 else 0.22, 0); `P1` = now · 2.4; `Intensity` 1.2; `Mode` 0.
- `Ghost(caster, team, apricot, life, hdr 1.5)`.
- `sudo:dashRibbons`, delayed W, life 0.5, at `Origin` height 0.06; scale (1.0, 1.0, 0.92D) → (1.15, 1.1, 0.92D);
  rot (0, ψ, 0); `P1` 5.2; `Intensity` 1.15; `Ease` 3.0; `Mode` 0.
- `L(team, 2.4, 1.6, life, 0.015, 4)` at `Origin` height 1.1; `L(apricot, 2.0, 1.2, 0.5, 0.03, 3)` at `Origin` +
  u · 0.6D height 0.9, delayed W (drawn only when W ≤ 0.05, see Unsettled).

### sudo.castMoveRelease
`dashFx.ts:70-91`.
- Speed lines, sc(10) Streaks: side = rnd(−1.1, 1.1); back = rnd(−1.4, 0.2); at `Origin` + u · back − n · side
  height rnd(0.4, 1.5); velocity −u · rnd(2.5, 5.5), no vertical part; apricot when i mod 4 = 0, else team; size
  rnd(0.07, 0.12); life rnd(0.32, 0.52); hdr 1.5; gravity 0; stretch 7.
- `Embers` at `Origin` + u · 1.2: radius 1.4, team, apricot, sc(6), life 0.9, base height 0.22.

### sudo.dash
`dashFx.ts:94-114`. Every frame.
- `HL(team, 2.4, 1.5, 0.09)`, priority 3, tag 3000 + unit, at `At` height 0.88.
- When `bEmit`: sc(3) sparks, i = 0 a Diamond, the others Streaks: side = rnd(−0.55, 0.55); at `At` − u · 0.7 −
  n · side height rnd(0.5, 1.4); velocity −u · rnd(5, 9), up rnd(0.2, 1.0); apricot for i = 1, else team; size
  rnd(0.09, 0.15); life rnd(0.26, 0.40); hdr 1.6. Nothing is drawn on or ahead of her.

## SudoUltimate.cpp

The crown sits at C = (`Origin`.x, height 2.45, `Origin`.y − 0.35). Values written self / ultimate.

### sudo.castSelfAnticipation
`ultimateFx.ts:42-60`. W = `Windup`.
- `sudo:spinners`, life W + 0.12, at C; scale (0.3, 1.0, 0.3) → (0.9 / 1.25, 1.0, 0.9 / 1.25); rot (0.16, 0, 0);
  spin yaw 6.0; `P1` = now · 2.5; `Intensity` 1.25; `Extra.x` 0.5; `Ease` 2.0; `Mode` 0.
- Push the caster: direction map +y, lift 0.12 / 0.22 (no slide, no tilt), life W + 0.1, attack share 0.9.
- `L(team, 2.8 / 3.4, 0.9 / 1.2, W + 0.2, W · 0.7, 3)` at `Origin` height 1.5.
- `StarFlare` at C: core white, 0.7 / 1.0, life W + 0.06, hdr 2.2.

### sudo.castSelfRelease
`ultimateFx.ts:63-142`. R = max(2.8, `Radius`, or 3.0 when the radius is 0); hold = 0.7 / 1.15.
- Push the caster: direction map +y, lift 0.18 / 0.34, life hold · 0.7, attack share 0.12.
- `sudo:seals`, life 0.95 / 1.6, at `Origin` height 0.095; scale (0.98R, 1, 0.98R) → (1.02R, 1, 1.02R); spin yaw
  0.36; `Mode` 0; `Intensity` 1.15.
- Dome arches, one `sudo:domeArcs` each: delayed by its delay, life hold, at `Origin` height 0.02; a warm arch
  has team slot apricot and accent slot `#ffe4c4`, the others team and apricot; scale (R · wide · 0.8, R · tall ·
  0.7, R · deep · 0.8) → (R · wide, R · tall, R · deep); rot (0, yaw, lean); spin yaw turn; `P1` 4.4; `Intensity`
  1.15; `Mode` 3; `Extra` = (0, `Origin`.y, R · 1.18, 1) (cut at the lane's near side); `Ease` 4.0. A yaw of 0
  points the arch's crown at the camera, π away from it.

  | Set | yaw | wide | deep | tall | lean | turn | delay | warm |
  |---|---:|---:|---:|---:|---:|---:|---:|---|
  | ultimate | π | 1.9 | 1.25 | 1.15 | 0.1 | 0.25 | 0 | no |
  | ultimate | π + 1.05 | 1.6 | 1.4 | 0.8 | −0.3 | −0.35 | 0.03 | no |
  | ultimate | π − 1.05 | 1.6 | 1.4 | 0.9 | 0.32 | 0.3 | 0.05 | yes |
  | ultimate | π + 0.25 | 1.25 | 0.95 | 1.55 | −0.22 | −0.2 | 0.08 | no |
  | ultimate | 0 | 1.8 | 1.1 | 0.1 | 0 | 0.15 | 0.02 | no |
  | self | π | 1.5 | 1.1 | 0.95 | 0.15 | 0.3 | 0 | no |
  | self | π − 0.9 | 1.3 | 1.2 | 0.75 | −0.25 | −0.3 | 0.04 | yes |

- `sudo:spinners`, life hold, at C; scale (0.9 / 1.25, 1.0, 0.9 / 1.25) → (1.1 / 1.45, 1.0, 1.1 / 1.45); rot
  (0.16, 0, 0); spin yaw 4.6; `P1` = now · 2.8; `Intensity` 1.35; `Extra.x` 0.85; `Mode` 0.
- `StarFlare` at C: core white, 1.1 / 1.6, life 0.16, hdr 2.4.
- Shards, N = 16 / 30, for i < sc(N): a = π · (1 + i / N) + rnd(−0.25, 0.25); rr = R · rnd(1.0, 1.5); Diamond
  (Streak when i mod 3 = 0) at (`Origin`.x + cos a · rr · 1.15, height rnd(0.55, 2.05), `Origin`.y + sin a · rr ·
  0.9); velocity circ(a) · rnd(6, 12), up rnd(1.2, 3.7); apricot when i mod 3 = 0, else team; size
  rnd(0.2, 0.36); life rnd(0.5, 0.76); hdr 1.6. They leave from the sides and the back; the near edge stays
  clear.
- `Embers` at `Origin`: radius 1.4R, team, apricot, sc(12) / sc(26), life 1.5, base height 0.22.
- `L(team, 1.1R, 1.4 / 2.0, hold, 0.02, 4)` at (`Origin`.x − 1.3R, height 1.5, `Origin`.y − 0.2R) and the same at
  (`Origin`.x + 1.3R, …); `L(apricot, 0.9R, 0.9 / 1.4, hold · 0.8, 0.02, 3)` at (`Origin`.x, height 1.2,
  `Origin`.y − 0.9R).
- Zoom pulse and cut-in of an own ultimate are `BeatDispatch`'s and the interface's (`Fx.md` 4).

## SudoProgramHit.cpp

### sudo.programHit
`programHitFx.ts:16-78`. The look is chosen by `bUltimate` first, else by `Shape`:

| Look | reach | life | shards | speed | light |
|---|---:|---:|---:|---:|---:|
| ultimate | 1.25 | 0.3 | 8 | 9.0 | 1.1 |
| line | 2.1 | 0.36 | 26 | 13.5 | 2.0 |
| cone | 1.55 | 0.34 | 12 | 10.0 | 1.3 |
| circle | 1.4 | 0.32 | 12 | 9.5 | 1.3 |
| target | 1.5 | 0.32 | 14 | 10.0 | 1.4 |
| any other | 1.4 | 0.3 | 12 | 10.0 | 1.2 |

P = target − u · 0.32 at the contact height h.
- `sudo:starbursts`, life, at P; scale (0.45 · reach, 0.38 · reach, 0.45 · reach) → (reach, 0.68 · reach, reach);
  rot (0.26π, ψ, 0.2); spin roll 0.55; `Intensity` 1.0; `Ease` 3.4.
- `StarFlare` at P: core white, size 1.1 · reach, life 0.14, hdr 2.5.
- Shape line and not ultimate: `sudo:lances`, life 0.34, at the target + u · 0.2 height h; scale (0.7, 0.55,
  5.4); rot (0, ψ, 0); `Mode` 1; `Intensity` 1.15 (the lance runs on 5.4 m past the target); and `L(apricot, 2.4,
  1.4, 0.4, 0.015, 3)` at the target + u · 1.6 height 0.5.
- `SparkBurst` at the target height h: team, apricot, sc(shards), speed, direction (u, up 0.24) with spread 0.82,
  size scale 1.3, hdr 1.7.
- `L(team, or apricot for the ultimate, 2.6, light, life + 0.04, 0.015, 4)` at P.
- Push the target: direction u, slide 0.24 (ultimate 0.32), tilt 0.17 (0.22), life 0.32, attack share 0.2.
- Hit-stop on the target 44 ms (ultimate 55 ms).

## SudoUplink.cpp

Seal radius 2.0; break red `#ff3b5c`; a channel's pieces are re-emitted every frame with life 0.1 and a tag.
Mote interval (the kit's own, `uplinkFx.ts:20-22`): 0.022 s while the anticipation is above 0, else 0.075 s
below half progress, else 0.045 s.

Helper `aftermath(delay, mode, kind)` (`uplinkFx.ts:193-206`): `sudo:seals`, life 1.1, at `At` height 0.092;
scale (2.0, 1, 2.0) → (2.12, 1, 2.12); `Mode` mode; `Intensity` 0.9; `Extra.x` kind; and `Embers` at `At`: radius
1.8, team, apricot, sc(12), life 1.3, base height 0.2.

### sudo.uplinkChannel
`uplinkFx.ts:25-99`, `sudoKit.ts:50-57`. p = `Progress`, a = `Anticipation`. The crown point K: (`At`.x, height
2.48, `At`.y); when the socket `spring_tail_end` answers with B: (0.72 · `At`.x + 0.28 · B.x, max(2.38, B height
+ 0.35), 0.72 · `At`.y + 0.28 · B.y).
- `sudo:seals`, life 0.1, tag 4000 + unit, at `At` height 0.092; scale (2.0, 1, 2.0); `Mode` 4; `Intensity` 0.95
  + 0.3a; `Extra` = (p, a, 1 for a viewer on the enemy side else 0, 0).
- `sudo:columns`, life 0.1, tag 4100 + unit, at `At` height 0.06; cr = 1.25 − 0.4a; scale (cr, 8 + 3p + 2a, cr);
  rot (0, now · 0.34, 0); `Mode` 1; `Intensity` 0.45 + 0.4p + 0.6a; `P1` = max(p, a).
- `sudo:spirals`, life 0.1, tag 4200 + unit, at `At` height 0.1; rr = 1.15 − 0.25a; scale (rr, 0.7 + 3.4p + 1.2a,
  rr); rot (0, now · (1.2 + 1.6p + 5a), 0); `P1` 3; `Intensity` 1.1 + 0.2a; `Mode` 1.
- `sudo:spinners`, life 0.1, tag 4300 + unit, at K; cs = 0.42 + 0.1p + 0.1a; scale (cs, 0.85, cs); rot (0, now ·
  (2.6 + 3.8p + 5a), 0); `P1` = now · (1.2 + 1.8p); `Intensity` 1.2 + 0.3a; `Mode` 1; `Extra.x` 0.5.
- When `bMote`: one spark, a Streak while a > 0, else a Diamond: ang = rnd(0, 2π); at `At` + circ(ang) ·
  rnd(0.9, 1.7) height rnd(0.3, 1.9); velocity up 2.2 + 2p + 5a + rnd(0, 1.5); apricot with probability 0.4,
  else team; size rnd(0.1, 0.18); life rnd(1.0, 1.4); hdr 1.6; gravity −0.9; drag 0.45.
- `HL(team, 2.6, 1.0 + 0.5p + 0.6a, 0.09)`, priority 4, tag 4000 + unit, at `At` height 1.45.

### sudo.uplinkDepart
`uplinkFx.ts:102-135`.
- `sudo:lances`, life 0.32, at `At` height 0.2; scale (1.3, 1.3, 4) → (1.3, 1.3, 15); rot (−π/2, 0, 0) (pointing
  up); `Mode` 1; `Intensity` 1.2; `Ease` 4.
- `sudo:columns`, life 0.4, at `At` height 0.05; scale (0.9, 10, 0.9) → (0.3, 13, 0.3); `Mode` 2; `Intensity` 1.1.
- `StarFlare` at `At` height 1.3: core white, 1.8, life 0.14, hdr 2.5.
- `aftermath(0, 4, 1)`: the Uplink seal with a full arc.
- sc(14) Streaks: at `At` + circ(rnd(0, 2π)) · rnd(0, 0.8) height rnd(0.4, 2.0); velocity up rnd(9, 15); apricot
  when i mod 3 = 0, else team; size 0.08; life rnd(0.3, 0.45); hdr 1.6; gravity 0; stretch 6.
- `L(team, 2.8, 2.0, 0.4, 0.015, 4)` at `At` height 1.6.

### sudo.uplinkArrive and sudo.respawn
`uplinkFx.ts:138-173`, `sudoKit.ts:66`. The same recipe for both beats.
- `sudo:lances`, life 0.3, at `At` height 14; scale (1.3, 1.3, 14); rot (π/2, 0, 0) (pointing down); `Mode` 1;
  `Intensity` 1.2.
- `sudo:columns`, life 0.5, at `At` height 0.05; scale (0.5, 12, 0.5) → (1.2, 9, 1.2); `Mode` 2; `Intensity` 1.0.
- `sudo:spirals`, delayed 0.06, life 0.8, at `At` height 0.1; scale (0.9, 3.6, 0.9) → (1.5, 2.2, 1.5); spin yaw
  −3; `P1` 4; `Intensity` 1.1; `Mode` 3.
- `StarFlare`, delayed 0.05, at `At` height 1.3: core white, 1.6, life 0.14, hdr 2.5.
- `aftermath(0.05, 5, 1)`: the re-entry seal with the cat paw.
- `L(team, 2.8, 2.0, 0.6, 0.02, 4)` at `At` height 1.4.

### sudo.uplinkBreak
`uplinkFx.ts:176-190`.
- `sudo:seals`, life 0.52, at `At` height 0.095; team slot break red, accent slot team; scale (2.0, 1, 2.0) →
  (2.3, 1, 2.3); `Mode` 5; `Intensity` 1.0; `Extra.x` 2 (the broken seal).
- `SparkBurst` at `At` height 1.1: team slot break red, accent slot team, sc(12), speed 7.5, no direction
  (radial), size scale 1.0, hdr 1.6.
- `L(break red, 2.4, 1.2, 0.34, 0.015, 2)` at `At` height 1.0.

## SudoReactions.cpp

### sudo.takeHit
`reactionFx.ts:18-92`. `Dir` runs from the attacker to her; L = its length before normalising (the attacker's
distance), u its unit vector; ta = atan2(−u.x, −u.y) (toward the attacker); size = 1.0 (heavy 1.15); guard = 1.05
· size; I = `At` − u · guard at the height h of `At` (the browser passes 1.12). Team slot = the attacker's colour
(`Team`), accent slot = core white for every mesh here.
- Push her: direction u, slide 0.12 (heavy 0.2), no tilt, life 0.26, attack share 0.2.
- `sudo:wisps` × 2 with (radius, lift, life) = (guard, 0, 0.32) and (1.22 · guard, 0.12, 0.24): at `At` height h
  + lift; scale (0.9 · radius, 1, 0.9 · radius) → (1.12 · radius, 1, 1.12 · radius); rot (0, ta, 0); `P1` 6;
  `Intensity` 1.2; `Mode` 1; `Ease` 3. The guard arc beside her on the struck side.
- When 1.6 < L < 11: `sudo:lances`, life 0.22, at `At` − u · (L − 0.4) height h; scale (0.4 · size, 0.32 · size,
  L − 0.4 − guard); rot (0, ψ, 0); `Mode` 1; `Intensity` 1.1 (the tracer that ran into the arc).
- `sudo:starbursts`, life 0.26, at I; scale (0.4, 0.36, 0.4) · size → (0.95, 0.8, 0.95) · size; rot (0.34π, ta,
  0.22); spin roll 0.5; `Intensity` 1.0; `Ease` 3.4.
- `StarFlare` at I: core white, 0.9 · size, life 0.11, hdr 2.3.
- sc(7) (heavy sc(10)) Streaks at I height h + rnd(−0.15, 0.15): side = +1 for even i, −1 for odd; velocity
  (n · side − u · 0.35) · rnd(6, 12), up rnd(0.4, 2.2); the attacker's colour; size rnd(0.07, 0.11); life
  rnd(0.26, 0.40); hdr 1.6.
- `L(attacker's colour, 2.0, 1.1 (heavy 1.4), 0.28, 0.015, 3)` at I.

### sudo.kill
`reactionFx.ts:95-170`. V = `At` (the victim's place); gold = `#ffcf5c`.
- `sudo:seals`, life 1.6, at V height 0.095; accent slot gold; scale (1.7, 1, 1.7) → (2.5, 1, 2.5); spin yaw 0.3;
  `Mode` 5; `Intensity` 1.15; `Extra.x` 0; `Ease` 4.
- `sudo:columns`, life 0.8, at V height 0.05; accent slot gold; scale (0.95, 9, 0.95) → (0.45, 12, 0.45); spin
  yaw 3; `Mode` 2; `Intensity` 1.0.
- `sudo:spinners`, life 0.9, at (V.x, height 6.2, V.y − 0.6), velocity up 0.9; team slot gold, accent slot
  apricot; scale (0.5, 1, 0.5) → (0.95, 1, 0.95); spin yaw 5; `P1` = now · 2.8; `Intensity` 1.25; `Mode` 2;
  `Extra.x` 0.6; `Ease` 3. It hangs far above the credit text over the victim.
- `sudo:starbursts`, life 0.36, at (V.x, height 2.6, V.y − 0.3); team slot gold, accent slot core white; scale
  (0.6, 0.6, 0.6) → (1.5, 1.2, 1.5); rot (0.26π, 0.4, 0); spin roll 0.5; `Intensity` 1.0; `Ease` 3.2.
- Sparks, for i < sc(16): a = i / 16 · 2π + rnd(−0.15, 0.15); Diamond (Streak when i mod 3 = 0) at V + circ(a) ·
  rnd(1.5, 2.3) height rnd(0.5, 1.9); velocity (cos a · rnd(2, 5), up rnd(3, 7), sin a · rnd(2, 5)) with the two
  ground factors drawn separately; gold for even i, team for odd; size rnd(0.12, 0.20); life rnd(0.7, 1.0); hdr
  1.6; gravity −1.2; drag 0.6.
- `Embers` at V: radius 2.0, team slot gold, accent slot team, sc(14), life 1.5, base height 0.22.
- `L(gold, 2.8, 1.9, 0.9, 0.015, 4)` at V height 1.5.

### sudo.death
`reactionFx.ts:173-224`. S = `At`; R = 2.1; red = `#ff3b5c`, violet = `#9e1eff`.
- `sudo:seals`, life 1.7, at S height 0.095; team slot red, accent slot team; scale (1.68, 1, 1.68) → (2.1, 1,
  2.1); `Mode` 5; `Intensity` 0.8; `Extra.x` 2; `Ease` 3. The seal starts outside the lying figure.
- Seven spikes, i = 0..6: a = i / 7 · 2π + 0.5; back = 0.5 − 0.5 · sin a: `sudo:lances`, delayed i · 0.02, life
  0.5, at S + circ(a) · 1.932 height 0.05; team slot violet when i mod 3 = 0, else red; accent slot red; scale
  (0.3, 0.3, 0.4) → (0.3, 0.3, 1.0 + 1.6 · back); rot (−π/2, a, 0); `Mode` 1; `Intensity` 0.95; `Ease` 4.
- Sparks, for i < sc(14): a = rnd(0, 2π); Diamond (Streak when i mod 4 = 0) at S + circ(a) · R · rnd(0.85, 1.25)
  height rnd(0.3, 1.3); velocity (cos a · rnd(1.5, 4), up rnd(1.5, 4.5), sin a · rnd(1.5, 4)); violet when i mod
  3 = 0, else red; size rnd(0.09, 0.16); life rnd(0.7, 1.1); hdr 1.3; gravity −0.6; drag 1.2.
- `Embers` at S: radius 2.1, team slot red, accent slot violet, sc(12), life 1.5, base height 0.26.
- `L(red, 2.6, 1.3, 1.0, 0.02, 4)` at S height 1.0.

## Fixed and free

- `SudoKit.cpp`: fixed: accent, prep socket, the empty replaces list, cut-in image and tag. Free: nothing.
- `SudoPools.cpp`: fixed: counts, draw order, every unit shape's formula and segment counts, the band positions,
  wipe and dissolve fractions, ring radii and line widths of the seals, segment and tick counts, the factors over
  figures, the cut of dome strokes toward the camera. Free: how a band is shaded inside its borders (soft edges,
  glow of the hot line, depth fade against the road, refraction in dome and column), the noise's fine motion.
- `SudoBasicAttack.cpp`: fixed: crescent radii, centres, mirror per combo step, lives, the lance's start 0.7 m
  from her, star sizes, spark counts before the budget, pushes, hit-stop. Free: extra chips and embers at high
  quality, the glow of the star's core, real light from the bursts.
- `SudoLine.cpp`: fixed: five wisps with their radii, heights and delays, two hoops at 0.9 and 1.9 m, the lance
  from the first-seen point to the shot's head, coil length capped at 3.4 m, kick and pushes. Free: shading of
  lance and coil, extra shed sparks.
- `SudoCone.cpp`: fixed: the seal at the exact reach and half angle, two blades (team first, apricot 0.05 s
  later at 0.9 of the size), three rays, ten shards past the arc. Free: inner shading of the blades, more shards.
- `SudoCircle.cpp`: fixed: the seal at the exact radius with a dark middle, dome sizes and growth, nine spikes
  with the tall ones at the back, whip length to the aim point, the hop. Free: dome shading, crater detail.
- `SudoTarget.cpp`: fixed: bracket sizes, height and lean, tether and lance from muzzle to aim, the cross-cut's
  size and angle, timings. Free: tether shading and thickness of its glow.
- `SudoDash.cpp`: fixed: chevron strip position and size, boost ring, afterimage life, wake length 0.92 of the
  dash, nothing drawn on the figure. Free: more speed lines, the afterimage's material.
- `SudoUltimate.cpp`: fixed: the seal at the exact radius, the seven arches' numbers, the cut at the lane's near
  side, crown place and sizes, shard directions (sides and back only), lights. Free: arch shading, more embers.
- `SudoProgramHit.cpp`: fixed: the look table, the 5.4 m lance of a line hit, pushes, hit-stop. Free: spark
  density above the stated counts.
- `SudoUplink.cpp`: fixed: seal radius 2.0, the four states and their formulas over progress and anticipation,
  mote intervals, column and line heights, the cat-paw seal on arrival, break red. Free: column shading, motes'
  flutter.
- `SudoReactions.cpp`: fixed: the guard arc beside her (never on her), tracer limits 1.6 to 11 m, the kill
  ring's height 6.2 m, seal sizes, colours, the death seal's dark middle. Free: more rising fragments.

## Unsettled

- Differences from the key image: the basic star has no warm panels; the crescent has no hairlines; the melee
  cleave arcs over the pair and combo step 2 is only mirrored; Q has no Mach rings and thin trails; the dash
  wake is short and slim with no field of speed lines; W's blades lack flame-like inner bands; E's dome is faint
  and its crater coarse; the ultimate's dome is about two thirds of the painted width with arches of similar
  weight; F's tether is thin and its brackets small; the Uplink ribbon is slim (ascending rings left out on
  purpose); the arrival is short; the take-hit arc is thin; the kill seal is flat; death has few rising
  fragments.
- No key image exists for the teleport departure; it was built from the Uplink key image.
- Real casting poses need clips; body pushes stand in for them.
- Missing in the browser kit: crescent hairlines, a melee combo-2 shape of its own, a longer dash wake.
- Road reflections and effect light on figures stay well below the paintings (free here).
- Unmeasured: the kit's frame rate and the spread of the melee hit timing.

Code and its own comment disagree (the code holds, and the sheet gives the code):
- Rings that are given only an X end scale become ellipses: `basicPrep`, the hit spinner of `basicHit`, the
  charge of `castLineAnticipation`, the two gate hoops, the dash's boost ring. Y and Z keep their start value.
- Delayed lights: the browser's light pool discards a burst born more than 0.05 s ahead, so the team light of
  `castCircleRelease` (delay 0.06) is never drawn, and the apricot light of `castMoveAnticipation` only when the
  wind-up is 0.05 s or shorter.
- Delayed meshes: a mesh born more than 0.25 s ahead is discarded, so the dash wake (`sudo:dashRibbons`, delayed
  by the wind-up) is drawn only for wind-ups up to 0.25 s; a shorter delay shows the piece at once in its `t` = 0
  state. `Fx.md` does not say how `Delay` behaves before birth; the runtime has to match this.
- `shaders.ts` dome branch: the term named `baseRim` lights the band at the pole (UV.y above 0.8) and the term
  named `topFade` fades the lower edge; the sheet calls them `crownBand` and `edgeFade`.
- Seal mode 2: the comment promises fan ribs; `fanRibs` is 0, none are drawn. Seal mode 4: the comment says 32
  ticks, the code draws 24. Seals are emitted with a third parameter of 1 that the ground fade overwrites.
- `geometries.ts`: the star's comment says spikes tilt about 52° from horizontal; the code tilts them by at most
  about 19° (elevation ± 0.34). The whip's comment gives a peak height of 3.3; the code peaks at 3.73. The helix
  comment's defaults (2.4 turns, radius 0.50, width 0.26) are not used; the pool is built with 2.6, 0.52, 0.16.
- `dashFx.ts` speaks of two wake ribbons; the shape has three strands (two and a thin outer streak).
- `qLanceFx.ts` says the lance grows from the muzzle; it grows from where the shot was first seen, at the shot's
  height.
- The manager's comment gives hit-stops of 35 to 55 ms; light basic hits use 28 ms.
- Stroke variant 2 (wake) is described by the shader and used by no beat of SUDO.

Not determinable from the code or the frame:
- `sudo.uplinkChannel` needs to know whether the viewer is on the enemy side (`Extra.z` of the seal, the warning
  arcs); the `uplinkChannel` beat of `Fx.md` 4 carries no such flag.
- `sudo.takeHit` needs the attacker's distance (the length of `Dir` before normalising); `Fx.md` 4 does not say
  whether the beat's `Dir` keeps it.
- How a cast with `bUltimate` and a shape other than `Self` reaches `SudoUltimate.cpp` (in `BeatDispatch`, or
  forwarded by the shape's file).
- Whether the runtime's `OverFigure` tells body and ring apart; this sheet names the window each look uses
  (`open` body and ring: stroke, spinner, seal; `openB` body only: star, beam).
- The dash Program's wind-up length (content), which decides whether wake and apricot light appear at all.
