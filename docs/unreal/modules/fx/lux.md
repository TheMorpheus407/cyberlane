# LUX: effect kit

Frame: `../Fx.md`. Reference: `G/luxFx/` (`G/` = `packages/client/src/game/`). Units in this sheet
are the code's: metres, seconds, radians; the files convert (`CyberlaneCoords`, degrees for `FRotator`).
Ground axes as in `Fx.md` section 4: `u` the aim's unit vector, `n` = (u.y, −u.x) (the caster's right), heights
above the road. Map +y (south) is toward the match camera. A mesh's local axes: X to its right, Y up, Z forward;
`ψ` = atan2(u.x, u.y) is the yaw that turns local +Z onto `u`; rotation is written `rot (rx, ry, rz)` = pitch
about X, yaw about up, roll about Z, applied in the order yaw, pitch, roll; `spin` is the same in rad/s.
`dir(a)` = (sin a, cos a) is a ground vector (map x, map y); `dir(ψ)` = `u`.

**Identity.** LUX fights for the camera: everything she casts is studio light and a photograph being taken.
Signature elements: the ring light, her one perfect circle (on the Applicator's tip, as focus rings, as the crown
over her head, on the road at a Program's exact radius); the six-bladed camera shutter that closes before a
flash and opens after it; PIP, the camera pod on her left shoulder, which flashes on every release; the
four-point sparkle ("Clip that."); the S-curve as a lacquered ribbon (black edge, gold band, pearl body, one
travelling highlight); the GLOSS lip print on finishers and kills; viewfinder brackets with a record dot; the
Lux eye on the road in her ultimate; spotlight cones and key-light blades of haze; glitter instead of fire; the
fibre of her ponytail as a light trail.

**Palette.** Pearl `#fff4e4` (`LUX_PEARL`): sparkles, flashes, most lights, glitter, embers, the body of every
ribbon and of the road light. Champagne `#f2d39b` (`LUX_CHAMPAGNE`, the kit's accent): the accent slot of every
piece unless stated, the smaller star of a sparkle, glitter, embers. Gold `#d9a441` (`LUX_GOLD`): glitter, the
accent slot of the lip print on the road and of the Lux eye, kill embers. Record red `#ff2a3c` (`LUX_REC_RED`,
declared; the shaders draw the dot with the linear constant (1.0, 0.05, 0.08) × 2.4 to 2.6). Cut red `#ff3b5c`
(`LUX_CUT_RED`): her death, a broken Uplink, and her Uplink as an enemy sees it. Team colour: only where her
sheet puts a team LED: PIP's ring light, the gathering ring on the tip, the crown, the Uplink ring, the ponytail
fibre, the faint glow line of rings, 70 % under a beam's core; on `takeHit` the team slot carries the attacker's
colour. Shader constants (linear): pearl (1.0, 0.905, 0.775), white (1.0, 0.97, 0.93), ink (0.010, 0.008,
0.014); gold = accent × (1.0, 0.86, 0.62); LED = `electric(Team)`.

**Kit registration** (`LuxKit.cpp`): `Accent` `#f2d39b`; `PrepSocket` `socket_applicator_tip` (fallback
`socket_hand_r`); `Replaces` nothing; cut-in: image `art/ui/gen/portraits/lux.webp`, tag `LUX // LIVE`, accent
`#f2d39b`, focus `50% 11%`, glyph the Lux eye, not turning (in a 32-unit box: circle centre (14, 18) radius 9,
line `#fff4e4` width 2.2; circle radius 5.4, line `#f2d39b` width 1; filled dot radius 1.8 `#fff4e4`; the lash
as the filled path `M20.4 11.6 C24 9.6 27 6.6 29.4 2.6 C28.4 7.6 25.6 11.4 21.8 13.2 Z` in `#fff4e4`), fallback
title `CLIP THAT`. Her look of the banner: the plate's upper edge is pearl `#fff4e4` (3 px) instead of the team
colour, the plate runs from (10, 9, 14) to (22, 18, 16) at 97 % opacity, the lower edge is the accent; the image
fades out to the right between 52 % and 86 % of the band's width; the title has a champagne glow (14 px, 70 %);
one camera flash covers the band 200 ms after it starts: `#fffaf0` from 95 % opacity to 0 over 260 ms, ease-out.

**Sockets** (`G/luxFx/sockets.ts`): each point is looked up by its names in order, and when the figure has none
or is not drawn it is taken at a fixed height above the unit's ground position. `applicator`:
`socket_applicator_tip`, `socket_hand_r`; 1.3. `pip`: `socket_pip_lens`, `socket_shoulder_l`; 1.55. `ponytail`:
`spring_pony_end`, `spring_hair_end`, `socket_head_top`; 1.2. `headTop`: `socket_head_top`, `head`; 1.82.
(`handLeft` `socket_hand_l` 1.0 and `compact` `socket_compact`, `socket_hand_l` 1.0 are declared and unused.)
In every cast beat the muzzle M (height mh) is the `applicator` point and PIP is the `pip` point, both read at
the moment of the beat (the release reads them again); the fallback is `Origin` at the socket's height.

**Shared layer for this figure** (profile `G/figureFx/lux.ts`, accent there `#f5d996`, muzzle bone
`socket_hand_r`, second bone `socket_shoulder_l`). Shot bolt: style 2, length 1.85, width 0.40, wake length 2.0,
wake half-width 0.13. Hand trails: the profile has no trail specs, so the shared hand trails draw nothing for
her although the kit does not replace them; her strokes are the kit's socket trails. Passive: charge scale 0.85,
arc style 0, arc width 0.15, arc jitter 0.20. The respawn column and the basic-impact observation (chain arcs)
stay. The profile's muzzle burst (ring flash, 1.32, 0.22 s), impact (ring flash, 1.05, 0.24 s, ring) and cast
bursts are the kit-less effects `Fx.md` 7 does not build.

**Writing conventions of the recipes.** Every piece is `pool, life, position, scale a → b, …`. Scale is (X, Y, Z)
with every component resolved; a `lux:glyphs` instance always scales evenly, written as one number (the half
size of its quad in metres). Not stated means the default: `Ease` 2.2, `Intensity` 1.8, `Mode` 0, `P1` 0, `Extra`
0, no velocity, no spin, no delay, team slot = `Team`, accent slot = champagne. `sc(n)` = `ScaledCount(n)`;
`rnd(a, b)` = uniform random. "On socket s" = `AnchorSocket` s of the unit with the given offset (0 when not
stated); "billboard" = `bBillboard`; "aimed at P" = `Aim` P (local +Z stretched to P, so Z scale is 1). A
**delayed** piece in the browser stands in its `t` = 0 state from the emit until the delay has passed (her
ribbons, blades and cones are invisible at `t` = 0; rings and shutters are visible), and a mesh delayed by more
than 0.25 s or a light delayed by more than 0.05 s is discarded (see Unsettled).

## Pools

Seven instanced pools (`G/luxFxManager.ts:88-101`), the socket trails and her afterimage. Each instanced pool is
one `.ush` under `Shaders/Lux/` and one registration in `LuxPools.cpp`; `lux:glyphs` and `lux:flatGlyphs` carry
the same shader text, `lux:cones` and `lux:blades` likewise (the text is in the file of glyphs and of cones; the
file of flatGlyphs and of blades includes it, `Fx.md` 5.3). All are translucent with premultiplied alpha,
two-sided, no depth write. Parameters per instance: `T` age 0..1, `Intensity` × (0.72 + 0.28 × Budget), `Mode`,
`P1`, `Extra` (x, y, z, w), `Team`, `Accent`.

| Pool | Count | Order | Ground fade | Noise | Unit shape |
|---|---:|---:|---|---|---|
| `lux:ground` | 10 | 6.45 | yes | no | road quad |
| `lux:flatGlyphs` | 18 | 6.5 | no | no | road quad |
| `lux:cones` | 10 | 8.4 | no | yes | haze cone |
| `lux:blades` | 10 | 8.45 | no | yes | light blade |
| `lux:ribbons` | 10 | 8.75 | no | no | S-curve |
| `lux:beams` | 8 | 8.95 | no | no | crossed bands |
| `lux:glyphs` | 30 | 9.0 | no | no | upright quad |

Shared by all her shaders:

```
electric(c): mx = max(c), mn = min(c); p = max(c − 0.92·mn, 0); r = max(p) > 1e-4 ? p·mx/max(p) : c;
             if (r.r > 2·r.g and r.b > 1.5·r.g) r.b = min(1, 1.38·r.b)          → led = electric(Team)
gold  = Accent·(1.0, 0.86, 0.62);  PEARL = (1.0, 0.905, 0.775);  WHITE = (1.0, 0.97, 0.93);  INK = (0.010, 0.008, 0.014)
open  = 1 away from every figure, 0 on a body or inside a team ring (Fx.md 5.4, body and ring)
openB = the same for bodies only
out   = (colour · Intensity · alpha, alpha) unless a look says otherwise
```

### Unit shapes (`G/luxFx/geometries.ts`)

- **Road quad** (`:29-32`; `lux:ground`, `lux:flatGlyphs`): y = 0, x and z from −1 to 1; UV.x = (x + 1) / 2, UV.y
  = (z + 1) / 2, so the shaders' `p` = UV · 2 − 1 is (local x, local z): `p.y` = +1 is the forward edge.
- **Upright quad** (`:34-37`; `lux:glyphs`): z = 0, x and y from −1 to 1; UV = ((x + 1) / 2, (y + 1) / 2).
- **S-curve** (`:39-64`; `lux:ribbons`): strip of 48 segments along +Z, `t` = i / 48: off(t) = 0.2 · sin(2πt) ·
  max(0, sin(πt))^0.6; centre (off(t), 0.07 · sin(πt), t); tangent = normalize(off(t + 0.001) − off(t − 0.001),
  0, 0.002); across = (tangent.z, 0, −tangent.x) · 0.034 + (0, 0.02, 0); vertices centre − across (UV.y 0) and
  centre + across (UV.y 1); UV.x = t. One double bend that swings 0.2 to each side, banked.
- **Haze cone** (`:67-71`; `lux:cones`): an open cone wall, radius 1 at y = 0, radius 0.1 at y = 1, 32 segments
  around, 1 up; UV.x around, UV.y = y.
- **Light blade** (`:74-76`; `lux:blades`): one quad from the lamp to the road: (−0.5, 0, 1) UV (0, 0); (0.5, 0,
  1) UV (1, 0); (−0.06, 1, 0) UV (0, 1); (0.06, 1, 0) UV (1, 1).
- **Crossed bands** (`:79-85`; `lux:beams`): along +Z from 0 to 1, one band in the XZ plane (x from −1 to 1, y =
  0) and one in the YZ plane (y from −1 to 1, x = 0); UV.x = z, UV.y 0 at the −1 edge and 1 at the +1 edge. The
  X and Y scale is the beam's half width.

### Glyph look (`lux:glyphs`, `lux:flatGlyphs`, `glyphShader.ts:32-157`)

`Mode`: 0 ring, 1 shutter, 2 Lux eye, 3 lip print, 4 viewfinder brackets, 5 record dot. `P1` = 1: held (no fade
with age). `Extra.x`: per glyph (below). `Extra.y`: line weight (0 means 1). `Extra.z` = 1: lies on the road and
stands back inside team rings as well as under bodies. `Extra.w`: per glyph. `p` = UV · 2 − 1, r = |p|.

```
stroke(d, w) = 1 − smoothstep(w − aa, w + aa, |d|),  fill(d) = 1 − smoothstep(−aa, aa, d),  aa = fwidth(d)·1.1 + 0.002
weight = Extra.y > 0 ? Extra.y : 1;   m = (hot line, glow in the LED colour, gold, ink) = 0;   tint = WHITE·2.0

Mode 0, ring (the circle lies at 0.9 of the quad's half size):
  d = r − 0.9;  lit = 1
  if Extra.x > 0:  a = atan2(p.x, p.y)/2π, plus 1 when negative        // clockwise from +p.y
                   lit = mix(0.16, 1, 1 − smoothstep(Extra.x − 0.004, Extra.x + 0.004, a))   // Extra.x = lit share
  m.hot = stroke(d, 0.022·weight)·lit;  m.glow = exp(−|d|·16)·0.55·lit;  m.ink = stroke(d − 0.05·weight, 0.014·weight)·0.55
  tint = mix(tint, led·1.7 + WHITE·0.45, sat(Extra.w))                 // Extra.w = 1: a team LED, the line in team colour
Mode 1, shutter (six blades; Extra.w = darkness of the blades, 0 = lines only):
  aperture = Extra.x < −1.5 ? smoothstep(0, 0.6, T)                    // −2: opens over the first 60 % of life
           : Extra.x < −0.5 ? 1 − smoothstep(0, 0.55, T)               // −1: closes over the first 55 %, stays shut
           : Extra.x                                                    // 0..1: fixed aperture, 1 open
  o = sat(aperture)·0.78;  swirl = (1 − aperture)·0.9;  poly = −1;  seams = 0
  for i in 0..5:  th = i·2π/6 + swirl;  nrm = (cos th, sin th);  tan = (−nrm.y, nrm.x);  dn = dot(p, nrm) − o
                  poly = max(poly, dn);  seams = max(seams, stroke(dn, 0.012·weight)·step(o·0.577, dot(p, tan)))
  inRim = fill(r − 0.9);  m.hot = stroke(r − 0.9, 0.020·weight)
  m.gold = max(seams, stroke(poly, 0.016·weight)·step(0.03, o))·inRim;  m.ink = fill(−poly)·inRim·Extra.w
Mode 2, Lux eye:
  m.hot = max(stroke(r − 0.60, 0.034·weight), fill(r − 0.11));  m.glow = exp(−|r − 0.60|·14)·0.5;  m.gold = stroke(r − 0.40, 0.016·weight)
  lash from a = (0.43, 0.43) to b = (0.97, 0.80):  h = sat(dot(p − a, b − a)/|b − a|²)
       bend = (−(b − a).y, (b − a).x)·0.16·sin(πh);  dl = |p − a − (b − a)·h − bend| − mix(0.060, 0.004, h)·weight
  m.hot = max(m.hot, fill(dl))
Mode 3, lip print:
  x = p.x/0.86;  arch = max(0, 1 − x²)^0.8;  top = 0.40·arch·(0.58 + 0.42·smoothstep(0, 0.26, |x|))
  bottom = −0.50·arch^0.75;  mid = −0.02 + 0.05·cos(3.3x)·arch
  upper = min(fill(p.y − top), fill(mid + 0.04 − p.y));  lower = min(fill(bottom − p.y), fill(p.y − mid + 0.04))
  crease = 1 − 0.55·smoothstep(0.90, 0.99, |sin(p.x·58 + sin(p.y·11)·1.3)|)
  lips = max(upper, lower)·step(|x|, 1)·crease
  shine = max(upper·smoothstep(0.45, 0.85, p.y/max(top, 0.01)), lower·fill(|(p − (−0.20, −0.24))·(1, 2.2)| − 0.16))
  m.gold = lips;  m.hot = lips·shine
Mode 4, brackets (Extra.x = 1 once the lock is on):
  box = (0.92, 0.70);  q = |p|;  t = 0.030·weight;  inside = step(q.x, box.x)·step(q.y, box.y)
  corner = max(step(box.x − t, q.x)·step(box.y − 0.30, q.y), step(box.y − t, q.y)·step(box.x − 0.30, q.x))·inside
  cross = max(step(q.x, t/2)·step(0.05, q.y)·step(q.y, 0.13), step(q.y, t/2)·step(0.05, q.x)·step(q.x, 0.13))
  lock = sat(Extra.x);  m.hot = max(corner, cross)·(1 − lock) + stroke(r − 0.20, 0.018)·lock;  m.gold = max(corner, cross)·lock
  rec = fill(|p − (box.x − 0.16, box.y − 0.16)| − 0.055)·step(0, sin(Time·9))       // record dot, upper right corner
  tint = mix(tint, (1, 0.05, 0.08)·2.6, rec);  m.hot = max(m.hot, rec)
Mode 5, record dot:
  blink = 0.35 + 0.65·step(0, sin(Time·5));  m.hot = fill(r − 0.42)·blink;  m.glow = exp(−max(0, r − 0.42)·7)·0.6·blink
  tint = (1, 0.05, 0.08)·2.4;  led = (1, 0.05, 0.08)

fade = P1 > 0.5 ? 1 : 1 − smoothstep(0.55, 1, T)
window = Extra.z > 0.5 ? open : openB
light = max(m.hot, m.gold, m.glow·0.6);  alpha = max(light, m.ink·(1 − light))·fade·mix(0.18, 1, window);  discard if alpha < 0.008
col = led·1.3·m.glow;  col = mix(col, gold·1.35, m.gold);  col = mix(col, tint, m.hot);  col *= step(m.ink·(1 − light), light)
```

Ink is drawn as black (premultiplied: colour 0 with its alpha). Over a figure 18 %.

### Ribbon look (`lux:ribbons` and the socket trails, `ribbonShader.ts:22-81`)

`Mode`: 0 gloss (opaque lacquer), 1 fibre (three strands in the team colour, the ponytail), 2 light (a sheer
sweep between two gold hairlines). `P1`: share of the life in which the stroke wipes in from tail to tip (0 =
present at once). `s` = sat(UV.x), `c` = UV.y · 2 − 1.

```
head = P1 > 0.001 ? smoothstep(0, P1, T)·1.06 : 1.06;  erase = smoothstep(0.58, 1, T)·1.1 − 0.1
along = smoothstep(erase, erase + 0.12, s)·(1 − smoothstep(head − 0.05, head, s))
width = sin(πs)^0.55·mix(1, 0.35, smoothstep(0.62, 1, T));  q = c/max(width, 0.03);  aa = fwidth(q)·1.2 + 0.02
body = (1 − smoothstep(1 − aa, 1, |q|))·along;  discard if body < 0.01
Mode 0:  col = PEARL·1.05;  col = mix(col, gold·1.15, 1 − smoothstep(−0.46, −0.40, q))
         col = mix(col, INK, 1 − smoothstep(−0.70, −0.64, q));  col = mix(col, gold·1.3, smoothstep(0.80, 0.86, q))
         at = P1 > 0.001 ? mix(head − 0.2, 1.2, smoothstep(P1, 1, T)) : 0.72
         shine = exp(−((s − at)·7)²)·smoothstep(0.02, 0.10, q)·(1 − smoothstep(0.42, 0.52, q));  col = mix(col, WHITE·2.3, shine)
         alpha = body·0.94
Mode 1:  strand = max over i in −1, 0, 1 of (1 − smoothstep(0.10, 0.22, |q − i·0.58|))
         points = max(0, sin(s·46 − Time·11 + q·5))^10;  col = mix(led·1.5, WHITE·2.4, points);  alpha = body·strand·(0.55 + 0.45·s)
Mode 2:  rim = smoothstep(0.80, 0.90, |q|);  col = mix(PEARL·1.2, gold·1.4, rim);  alpha = body·mix(0.20, 0.85, rim)
alpha *= mix(0.14, 1, openB);  discard if alpha < 0.008
```

Gloss bands across the stroke (q from −1 to 1): ink below −0.70 to −0.64, gold to −0.46 to −0.40, pearl body, gold
edge above 0.80 to 0.86, the highlight between 0.02 and 0.52. The stroke is pointed at both ends, leaves from its
tail from 58 % of life and thins to 35 % of its width from 62 %. Over a body 14 %.

### Light look (`lux:cones`, `lux:blades`, `lightShader.ts:16-55`)

`Mode`: 0 cone, 1 blade. `P1` = 1: held at the level `Extra.x` (0..1) instead of the envelope. h = UV.y (0 at
the road, 1 at the lamp).

```
dust = Noise(UV.x·5 + 0.3, h·0.6 − Time·0.12).r
level = P1 > 0.5 ? Extra.x : smoothstep(0, 0.07, T)·(1 − smoothstep(0.5, 1, T))
shaft = Mode == 0 ? P.Facing^0.8·(0.7 + 0.5·dust) : exp(−(UV.x·2 − 1)²·5)·(0.9 + 0.5·dust)·1.5
shaft *= mix(0.42, 1, h)·smoothstep(0, 0.05, h)·(1 − smoothstep(0.86, 1, h))·level·mix(0.3, 1, openB);  discard if shaft < 0.006
col = mix(WHITE, gold, 0.06 + 0.16·(1 − h));  out = (col·shaft·Intensity·0.26, shaft·0.012)
```

Haze adds light and covers almost nothing: deepest through the cone's middle, nothing at its silhouette. Over a
body 30 %.

### Beam look (`lux:beams`, `lightShader.ts:70-115`)

`Mode`: 0 shot (wipes out from the muzzle over the first 14 % of life, collapses onto its core from 45 %), 1
lock (one hairline with travelling ticks, held), 2 growing (whole, no wipe, no collapse; re-emitted each frame),
3 fading (whole at once, collapsing from the start). `Extra.x`: length in metres. `s` = UV.x, `c` = |UV.y · 2 −
1|, metres = s · max(Extra.x, 0.5), aa = fwidth(c) · 1.2 + 0.01.

```
Mode 1:  ticks = step(0.5, frac(metres·2.2 − Time·3));  core = (1 − smoothstep(0.10 − aa, 0.10 + aa, c))·mix(0.45, 1, ticks)
         rails = 0;  sheath = 0;  alive = 1
else:    head = Mode == 0 ? smoothstep(0, 0.14, T)·1.05 : 1.05
         collapse = Mode == 2 ? 1 : 1 − smoothstep(Mode == 3 ? 0 : 0.45, 1, T)
         alive = (1 − smoothstep(head − 0.03, head, s))·smoothstep(0, 0.015, s)
         core = 1 − smoothstep(0.10·collapse, 0.10·collapse + aa, c);  at = 0.58·collapse
         rails = (1 − smoothstep(0.05, 0.05 + aa, |c − at|))·step(0.08, collapse);  sheath = (1 − smoothstep(at − aa, at, c))·collapse
         core *= 0.8 + 0.4·step(0.6, frac(metres·0.9 − Time·6))            // gloss running down the core
alpha = max(core, rails·0.9, sheath·0.16)·alive·mix(0.2, 1, openB);  discard if alpha < 0.008
col = led·0.7;  col = mix(col, gold·1.4, rails);  col = mix(col, WHITE·2.4, sat(core))
```

A hot core (10 % of the half width) between two gold rails at 58 %, a faint team sheath between them. Over a
body 20 %.

### Ground look (`lux:ground`, `groundShader.ts:18-94`)

`Mode`: 0 pool (disc), 1 sector (wedge around the forward axis), 2 runway (the whole quad as a strip). `fade` =
min(1, (1 − T) · 2.4) × Budget (the ground fade). `p` = UV · 2 − 1 = (local x, local z), r = |p|. `stroke(d, w)` =
1 − smoothstep(w − aa, w + aa, |d|) with aa = fwidth(d) · 1.1 + 0.001.

```
Mode 0 (discard r > 1.03):   lines = stroke(r − 0.985, 0.010);  goldLines = stroke(r − 0.93, 0.005)
  if Extra.x < 0.5:          // lit; Extra.x = 1 draws only the two lines (the wind-up)
     flash = 1 − smoothstep(0, 0.16, T);  lens = 0.5 + 0.5·cos(r·44)
     wash = (max(0, 1 − r²)^1.4·(0.16 + 0.05·lens) + step(r, 0.985)·0.05)·(1 + 2.2·flash)
Mode 1 (discard r > 1.03):   ang = atan2(p.x, p.y);  half = Extra.x;  inside = step(|ang|, half)·step(r, 0.99)
  lines = stroke(r − 0.985, 0.010)·step(|ang|, half);  goldLines = stroke((|ang| − half)·r, 0.006)·step(r, 0.99)·step(0.08, r)
  if Extra.y > 0:            // Extra.y = share of the life the sweep takes, Extra.z = its direction (+1 or −1)
     sweep = sat(T/Extra.y);  headAng = mix(−half − 0.2, half + 0.2, sweep)·Extra.z
     behind = Extra.z > 0 ? smoothstep(headAng + 0.02, headAng − 0.02, ang) : smoothstep(headAng − 0.02, headAng + 0.02, ang)
     band = exp(−((ang − headAng)·5.5)²);  rays = 0.55 + 0.45·(0.5 + 0.5·cos(ang·46))³
     wash = inside·(behind·0.11·rays·(1 − smoothstep(0.25, 0.9, T)) + band·0.6·(1 − step(1, sweep)))·smoothstep(0.05, 0.3, r)
  else wash = inside·0.035
Mode 2:                      q = |p|;  headV = mix(−1.1, 1.3, smoothstep(0, 0.45, T))
  goldLines = stroke(q.x − 0.78, 0.012)·step(p.y, headV)·smoothstep(−1.0, −0.8, p.y)
  lamp = 1 − smoothstep(0.07, 0.11, |(q.x − 0.90, (frac(p.y·4) − 0.5)·0.25·Extra.x)|)     // Extra.x = length/width
  lines = lamp·step(p.y, headV)·step(−0.98, p.y)·step(p.y, 0.98)
  sheen = exp(−((p.y − headV + 0.25)·2.2)²);  wash = step(q.x, 0.76)·(0.05 + 0.30·sheen)·smoothstep(1.0, 0.8, p.y)·smoothstep(−1.0, −0.8, p.y)
all:  line = max(lines, goldLines);  alpha = max(line·mix(0.3, 1, open), wash·open)·fade;  discard if alpha < 0.006
      col = PEARL·1.15;  col = mix(col, gold·1.4, goldLines·(1 − lines));  col = mix(col, WHITE·1.9, lines)
```

The pool keeps the Program's exact radius as a white hairline at 0.985 of the quad's half size with a gold
hairline at 0.93; the wedge keeps its arc and two gold side lines; the runway has a gold rail at 0.78 of its half
width and round edge lamps (eight along each side) that come on one after the other as the light runs down the
strip over the first 45 % of life. Inside a team ring and under a body the wash goes out and lines keep 30 %.

### Socket trails (`G/luxFx/socketTrail.ts`, `trailPath.ts`)

In Unreal the trails are the runtime's: `Runtime/SocketTrails.cpp` holds the 14 strips, samples and draws
them (`fx/shared.md`, "SocketTrails.cpp", which has every number below with its line). Her files start one
with `CyberlaneLuxStartTrail` of `LuxMarks.h`; the strip is drawn with the material of `lux:ribbons`. What
follows is what her recipes mean by a trail's values.

Not an instanced pool: 14 strips that follow a socket, drawn with the ribbon look at order 8.74. A trail is
started with: unit, socket, ribbon `Mode`, half width, `record` (seconds it keeps sampling), `fade` (seconds it
takes to leave afterwards), `window` (samples older than this are dropped while sampling), team and accent
colour, intensity, and optionally a tag, a minimum path length, `hidden`, and `takeUp` (tag, since).
- Slot: the running trail of the same non-zero tag (it is extended: sampling runs until now + `record`); else a
  free one; else the one whose sampling ends first. A new trail starts empty, or, with `takeUp`, with the
  samples the running trail of that tag took at or after `since`.
- Sampling, each frame while now ≤ the end of sampling: the socket's position is added (up to 40 samples, the
  oldest making room; a position nearer than 0.03 m to the newest sample replaces it when the path has more
  than one sample), then samples older than now − `window` are dropped. A socket that does not answer adds
  nothing.
- A hidden trail is never drawn and ends with its sampling. Any other trail leaves over `fade`: leaving = (now −
  end of sampling) / max(0.02, `fade`), gone at 1.
- Drawing: two vertices per sample at ∓ half width along `across` = normalize(tangent × view direction), the
  tangent from the previous to the next sample, `across` flipped where it would turn against the previous
  sample's; UV.x = i / (count − 1) (oldest 0, newest 1), UV.y 0 and 1. Drawn only with at least two samples and
  a path length of at least the minimum. Ribbon parameters: `T` = 0.3 + 0.7 · leaving, `P1` = 0, `Intensity` =
  the trail's (not scaled by the budget), `Mode` = the trail's.
- Drawn trails count as live meshes for the budget.

### Afterimage (`lux:afterimage`, `lightShader.ts:121-143`)

File `Shaders/Lux/Afterimage.ush`, function `float4 FxLuxAfterimage(FCyberlaneFxPixel P)`, material
`/Game/Fx/M_LuxAfterimage`; not an instanced pool and not registered. Her files call
`Fx.Ghost(Unit, Team, champagne, Life, 1.5f, TEXT("lux:afterimage"))`: the `Look` names this material, and
`Runtime/Ghosts.cpp` draws the frozen pose with it (`P.T` the ghost's age, `P.Intensity` its hdr, `P.Team`,
`P.Accent`).

Her own look of `Ghost`, two at once, hdr 1.5, accent champagne: rim = (1 − P.Facing)^1.6 (`P.Facing` is |N·V|, `Fx.md` 5.3); fade = 1 − smoothstep(0.3,
1, T); mask = (0.22 + 0.78 · rim) · fade; col = mix(gold · 0.8, WHITE · 1.9, smoothstep(0.35, 0.85, rim)), then
mix(col, led · 1.4, smoothstep(0.75, 1, rim) · 0.35); out = (col · mask · hdr, clamp(mask · 0.30, 0, 0.4)). A pearl
rim around a sheer champagne body, no scan lines.

## Files

| File | Beats | Reference |
|---|---|---|
| `LuxKit.cpp` | registers the kit `lux` | `G/luxFx/luxKit.ts:14-79`, `cutInLook.ts:1-65`, `sockets.ts:1-43`, `palette.ts:1-26`, `G/figureFx/lux.ts:1-72` |
| `LuxPools.cpp` | `lux:glyphs`, `lux:flatGlyphs`, `lux:ribbons`, `lux:ground`, `lux:cones`, `lux:blades`, `lux:beams` and `Shaders/Lux/{Glyphs,FlatGlyphs,Ribbons,Ground,Cones,Blades,Beams,Afterimage}.ush`; flatGlyphs has the shader text of glyphs and blades that of cones (one `LUX_GLYPH_FRAG` and one `LUX_LIGHT_FRAG` in the browser, `luxFxManager.ts:91-96`), so the files of flatGlyphs and blades include the other pool's file and return its function (`Fx.md` 5.3); the eighth file is no pool: her afterimage look `lux:afterimage` ("Afterimage" under Pools), the `Look` her files pass to `Ghost` | `luxFxManager.ts:86-111`, `geometries.ts:1-85`, `glyphShader.ts`, `ribbonShader.ts`, `groundShader.ts`, `lightShader.ts` |
| `LuxMarks.cpp` (with `LuxMarks.h`) | none: the pieces other files compose, declared by its header: `FCyberlaneLuxAim`, `CyberlaneLuxAimOf`, `CyberlaneLuxSocketPoint`, `CyberlaneLuxOnSocket`, `CyberlaneLuxSparkle`, `CyberlaneLuxRingPop`, `CyberlaneLuxPipShutter`, `CyberlaneLuxPipShutterAhead`, `CyberlaneLuxPipFlash`, `CyberlaneLuxShutterClick`, `CyberlaneLuxGlitter`, `CyberlaneLuxStartTrail` | `marks.ts:1-110`, `draw.ts:38-64` |
| `LuxBasicAttack.cpp` | `lux.basicPrep`, `lux.basicWindup`, `lux.basicRangedRelease`, `lux.basicMeleeRelease`, `lux.basicHit` | `basicAttackFx.ts:1-168`, `luxFxManager.ts:169-226` |
| `LuxLine.cpp` | `lux.castLineAnticipation`, `lux.castLineRelease`, `lux.projectile` | `lineBeamFx.ts:1-122`, `luxFxManager.ts:260-274, 367-371` |
| `LuxCone.cpp` | `lux.castConeAnticipation`, `lux.castConeRelease` | `coneKeyLightFx.ts:1-82` |
| `LuxCircle.cpp` | `lux.castCircleAnticipation`, `lux.castCircleRelease` | `spotlightFx.ts:1-79` |
| `LuxTarget.cpp` | `lux.castTargetAnticipation`, `lux.castTargetRelease` | `targetLockFx.ts:1-80` |
| `LuxCrown.cpp` | `lux.castSelfAnticipation`, `lux.castSelfRelease`, and both for every cast with `bUltimate` | `crownFx.ts:1-152`, `luxFxManager.ts:231-250` |
| `LuxDash.cpp` | `lux.castMoveAnticipation`, `lux.castMoveRelease`, `lux.dash` | `runwayDashFx.ts:1-77`, `luxFxManager.ts:276-282` |
| `LuxProgramHit.cpp` | `lux.programHit` | `programHitFx.ts:1-65` |
| `LuxUplink.cpp` | `lux.uplinkChannel`, `lux.uplinkDepart`, `lux.uplinkArrive`, `lux.uplinkBreak`, `lux.respawn` | `uplinkFx.ts:1-171`, `reactionFx.ts:119-133`, `luxFxManager.ts:333-359` |
| `LuxReactions.cpp` | `lux.takeHit`, `lux.kill`, `lux.death` | `reactionFx.ts:1-116` |
| `LuxFigure.cpp` | `lux.figure` | `luxFxManager.ts:288-327, 361-376`, `socketTrail.ts:1-175`, `trailPath.ts:1-146` |

Not answered by the kit: `basicShot` (the shared bolt flies), `uplinkStart`. A cast with `bUltimate` draws the
crown recipe whatever its shape and nothing of the shape's own (`luxFxManager.ts:233, 244`). `LuxCrown.cpp` has
no header; the cast handlers of `LuxLine.cpp`, `LuxCone.cpp`, `LuxCircle.cpp`, `LuxTarget.cpp` and `LuxDash.cpp`
reach it through the registry (`CyberlaneAbilityRegistry.h`): an anticipation handler starts with
`if (Beat.bUltimate) { CyberlaneAbilityRegistry().Find(TEXT("lux.castSelfAnticipation"))->Play(Fx, Beat); return; }`
and a release handler with the same line for `lux.castSelfRelease`; `lux.projectile` and `lux.dash` have no such
branch.

## LuxMarks.cpp

The beats that recur through her kit; no beat is registered here. `marks.ts`.

- **`sparkle(P, size, life = 0.14)`** (`:13-16`): `StarFlare` at P, pearl, size, life, hdr 2.3; and `StarFlare` at
  P, champagne, size · 0.5, life · 0.8, hdr 1.8.
- **`ringPop(P, colour, from, to, life)`** (`:19-29`): `lux:glyphs`, life, at P, billboard; team slot = colour;
  scale from → to; `Mode` 0; `Intensity` 1.5; `Extra.y` 1.3; `Ease` 3.2.
- **`pipShutter(unit, colour, closeIn)`** (`:32-43`): `lux:glyphs`, life max(0.06, closeIn / 0.55), on socket
  `pip`, billboard; scale 0.26; `Mode` 1; `Intensity` 1.6; `Extra` = (−1, 1.6, 0, 0). The iris is shut when the
  flash comes.
- **`pipShutterAhead(unit, colour, releaseIn)`** (`:46-49`): lead = min(releaseIn, 0.07); scheduled at now +
  releaseIn − lead: `pipShutter(unit, colour, lead)`.
- **`pipFlash(unit, colour, strong)`** (`:55-69`), values weak / strong, PIP = the `pip` point now: `StarFlare` at
  PIP, pearl, 0.45 / 0.7, life 0.1, hdr 2.4; `L(pearl, 1.5 / 2.0, 0.55 / 0.9, 0.14, 0.01, 3)` at PIP;
  `lux:glyphs`, life 0.18, on socket `pip`, billboard; scale 0.24 → 0.276 / 0.3 → 0.345; `Mode` 1; `Intensity`
  1.6; `Extra` = (−2, 1.6, 0, 0) (the iris opens again).
- **`shutterClick(delay, P, colour, size)`** (`:72-83`): `lux:glyphs`, delayed, life 0.22, at P, billboard; scale
  size → 0.9 · size; `Mode` 1; `Intensity` 1.5; `Extra` = (−1, 1.2, 0, 0); and, scheduled 0.07 after the delay,
  `sparkle(P, 1.5 · size)`.
- **`glitter(P, d, count, speed, spread = 0.7)`** (`:86-110`), d = (ground x, up, ground y): for i < sc(count): v
  = d + (rnd(−spread, spread), rnd(−0.42, 0.98) · spread, rnd(−spread, spread)), normalised, × speed ·
  rnd(0.45, 1.25); a flake (Diamond) unless i mod 3 = 0 (then a Streak); at P + (rnd(−0.08, 0.08),
  rnd(−0.07, 0.07), rnd(−0.08, 0.08)); pearl when i mod 4 = 0, gold when i mod 4 = 1, else champagne; flake:
  size rnd(0.045, 0.09), life rnd(0.34, 0.60), gravity 3.2, drag 3.2; streak: size rnd(0.05, 0.09), life
  rnd(0.2, 0.34), gravity 6, drag 2.4; hdr 1.7.
- **`aimOf`, `onSocket`** (`draw.ts`): `u`, `n`, `ψ` as at the top of this sheet; a piece on a socket starts from
  the socket's point at the emit and reads it every frame.
- **Trail service**: a "socket trail" of a recipe is one `CyberlaneLuxStartTrail` call with the values the recipe
  names, as described under "Socket trails"; the stepping is the runtime's.

**Declarations (`LuxMarks.h`).** Used by every beat file of the kit. Points (`At`, `Ground`, `Offset`) are Unreal
world space in centimetres like a beat's; sizes, radii and speeds are passed in the sheet's metres and metres per
second, as the recipes write them (the functions convert); times in seconds. `Unit` is the LUX the piece belongs
to; `Ground` is her ground position (a cast's `Origin`), used when a socket does not answer. The recipes' names
map as: `sparkle` `CyberlaneLuxSparkle`, `ringPop` `CyberlaneLuxRingPop`, `pipShutter` `CyberlaneLuxPipShutter`,
`pipShutterAhead` `CyberlaneLuxPipShutterAhead`, `pipFlash` `CyberlaneLuxPipFlash`, `shutterClick`
`CyberlaneLuxShutterClick`, `glitter` `CyberlaneLuxGlitter`, `aimOf` `CyberlaneLuxAimOf`, "on socket s"
`CyberlaneLuxOnSocket`, "the s point" `CyberlaneLuxSocketPoint`, "socket trail on s" `CyberlaneLuxStartTrail`.
```cpp
#pragma once
#include "CyberlaneFxRuntime.h"

/** A direction on the ground (draw.ts:57-64): U the unit vector, N = (U.Y, -U.X), Yaw = atan2(U.X, U.Y) in radians (the sheet's u, n and ψ). */
struct FCyberlaneLuxAim {
  FVector2D U = FVector2D(0, 1);
  FVector2D N = FVector2D(1, 0);
  float Yaw = 0.f;
};
/** From a beat's Dir (its ground part). A zero vector gives U = (0, 0), N = (0, 0), Yaw = 0, as the browser's does. */
FCyberlaneLuxAim CyberlaneLuxAimOf(const FVector& Dir);

/**
 * Where one of her sockets is now. Socket is one of applicator, pip, ponytail, headTop ("Sockets" at the top of
 * the sheet): its bone names are asked in order through Fx.Socket. Returns true and the point of the first that
 * answers (its name in *Bone, if given); else false and Ground raised by the socket's height (1.3, 1.55, 1.2,
 * 1.82 m), *Bone = NAME_None.
 */
bool CyberlaneLuxSocketPoint(const FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FName Socket, const FVector& Ground, FVector& Out, FName* Bone = nullptr);
/**
 * Makes Mesh ride the socket ("on socket s" with an offset): AnchorUnit = Unit, AnchorSocket = the bone that
 * answers now (the socket's first name if none does), AnchorStart = the point CyberlaneLuxSocketPoint gives,
 * At = Offset.
 */
void CyberlaneLuxOnSocket(const FCyberlaneFxRuntime& Fx, FCyberlaneFxMesh& Mesh, cl::view::EntityId Unit, FName Socket, const FVector& Ground, const FVector& Offset = FVector::ZeroVector);

void CyberlaneLuxSparkle(FCyberlaneFxRuntime& Fx, const FVector& At, float Size, float Life = 0.14f);
void CyberlaneLuxRingPop(FCyberlaneFxRuntime& Fx, const FVector& At, const FLinearColor& Colour, float From, float To, float Life);
void CyberlaneLuxPipShutter(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, const FVector& Ground, const FLinearColor& Colour, float CloseIn);
/** Schedules CyberlaneLuxPipShutter at Now + ReleaseIn - min(ReleaseIn, 0.07) with CloseIn = min(ReleaseIn, 0.07). */
void CyberlaneLuxPipShutterAhead(FCyberlaneFxRuntime& Fx, double Now, cl::view::EntityId Unit, const FVector& Ground, const FLinearColor& Colour, float ReleaseIn);
void CyberlaneLuxPipFlash(FCyberlaneFxRuntime& Fx, double Now, cl::view::EntityId Unit, const FVector& Ground, const FLinearColor& Colour, bool bStrong);
/** The iris after Delay seconds, and the sparkle scheduled at Now + Delay + 0.07. */
void CyberlaneLuxShutterClick(FCyberlaneFxRuntime& Fx, double Now, float Delay, const FVector& At, const FLinearColor& Colour, float Size);
/** Dir = (ground x, ground y, up) as the recipes write "(u, up 0.25)": X and Y the ground vector, Z the up part. */
void CyberlaneLuxGlitter(FCyberlaneFxRuntime& Fx, const FVector& At, const FVector& Dir, int32 Count, float Speed, float Spread = 0.7f);
/**
 * A socket trail of a recipe on her socket Socket (applicator, ponytail): calls Fx.TrailStart with the bone
 * that answers now (the socket's first name if none does) and Trail, whose Pool it sets to lux:ribbons when it
 * is NAME_None. Returns TrailStart's handle. The start is at Fx.Clock().
 */
int32 CyberlaneLuxStartTrail(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FName Socket, FCyberlaneFxTrail Trail);
```
A recipe's trail values fill `FCyberlaneFxTrail` (lengths in centimetres) one for one: `Mode`, half width (`HalfWidth`), `record`
(`Record`), `fade` (`Fade`), `window` (`Window`), team and accent, intensity, tag (`Tag`), minimum path length
(`MinLength`), hidden (`bHidden`), "taking up the record of tag t since s" (`TakeUpTag`, `TakeUpSince`).

## LuxBasicAttack.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

finisher = melee ? `Combo` mod 2 = 1 : `Combo` mod 3 = 2 (`basicAttackFx.ts:13-15`). The kit remembers per unit:
the last `basicWindup` (its `Until`, `bMelee`, the time it came), when a melee stroke was last started, the
ranged wind-up in progress (last frame seen, its length when first seen, whether PIP's iris was asked to
close).

`meleeStroke(unit, hitIn)` (`:116-121`): two socket trails on `applicator`, both taking up the hidden record of
the tip (tag 7600 + unit) since now + hitIn − 0.14, both with `record` hitIn + 0.08, `window` 0.5, team slot
pearl, accent champagne: `Mode` 0 (gloss), half width 0.19, `fade` 0.22, intensity 1.25; and `Mode` 2 (light),
half width 0.3, `fade` 0.3, intensity 1.0. The backhand sweep on the path the tip really takes, from 0.14 s
before the hit until 0.08 s after it.

### lux.basicWindup
`basicAttackFx.ts:105-108`, `luxFxManager.ts:178-182`. Stores `Until` and `bMelee` for the unit. Melee only, and
only when no melee wind-up of the unit came within the last 0.3 s: lead = `Until` − now; rise = max(0.02, lead).
- Push the shooter: direction u, slide 0.22, tilt 0.12, life rise + 0.24, attack share rise / (rise + 0.24).

### lux.basicPrep
`luxFxManager.ts:169-171, 185-215`, `basicAttackFx.ts:79-92`. Every frame of the own wind-up; releaseIn =
stored `Until` − now. The browser has two per-frame calls here (the wind-up frame, then the prep); both are
this beat, in this order:
- Melee: when releaseIn ≤ 0.14 and no stroke of the unit was started within the last 0.3 s:
  `meleeStroke(unit, releaseIn)`.
- Ranged: if the wind-up was not seen for more than 0.3 s, its length = releaseIn and the iris flag is cleared.
  progress = clamp(1 − releaseIn / max(0.02, length), 0, 1). Tip = the `applicator` point (fallback: the unit's
  last drawn ground position at height 1.3; team colour as last drawn, pearl if never).
  - `lux:glyphs`, life 0.08, tag 7700 + unit, on socket `applicator`, billboard; scale 0.42 − 0.28 · progress;
    `Mode` 0; `Intensity` 0.9 + 0.9 · progress; `P1` 1; `Extra` = (0, 1.2 + 0.8 · progress, 0, 1). A ring of light
    in the team colour gathers onto the tip.
  - `HL(pearl, 1.6, 0.5 · progress, 0.08)`, priority 1, tag 1000 + unit, at the tip.
  - Once per wind-up, when releaseIn ≤ 0.07: `pipShutter(unit, team, releaseIn)`.
- Then, ranged and melee: `HL(champagne, 1.8, 0.6 · clamp(Progress, 0, 1), 0.08)`, priority 1, tag 1000 + unit, at
  `At` (the same tag as the light above, so this one is what the light shows).

### lux.basicRangedRelease
`basicAttackFx.ts:21-73`. finisher = `Combo` mod 3 = 2; side = −1 when `Combo` mod 3 = 1, else 1; M = the muzzle
(`At`), height mh. Values written normal / finisher.
- Push the shooter: direction −u + n · 0.5 · side, slide 0.05 / 0.09, tilt 0.05 / 0.08, life 0.2, attack share
  0.25 (the hip pops against the shot).
- `lux:glyphs`, life 0.24 / 0.3, on socket `applicator`, billboard; scale 0.14 → 0.44 / 0.6; `Mode` 0; `Intensity`
  1.6; `Extra.y` 1.5; `Ease` 3.4.
- `lux:ribbons`, life 0.36 / 0.42, at M (in the world, not on the socket); len = 2.3 / 3.1; scale (side · len ·
  1.1, len, len · 0.85) → (side · len · 1.25, len, len); rot (0, ψ, 0); `P1` 0.3; `Intensity` 1.25; `Mode` 0;
  `Ease` 3. Each step of the combo bends the other way.
- Socket trail on `applicator`: `Mode` 0, half width 0.06, `record` 0.14, `fade` 0.2, `window` 0.3, team,
  champagne, intensity 1.2.
- `sparkle(M, 0.5 / 0.7, 0.12)`; `pipFlash(unit, team, finisher)`; `glitter(M, (u, up 0.25), 5 / 8, 5.5, 0.5)`.
- `L(pearl, 1.8, 0.65 / 0.9, 0.22, 0.015, 3)` at M + u · 0.4, height mh.

### lux.basicMeleeRelease
`basicAttackFx.ts:124-137`, `luxFxManager.ts:218-222`. second = `Combo` mod 2 = 1.
- When no stroke of the unit was started within the last 0.3 s (another player's LUX): `meleeStroke(unit, 0)`.
- If not `bStepped`: push the shooter, direction u, slide 0.1, tilt 0.08, life 0.24, attack share 0.2.
- H = the `applicator` point now (fallback `Origin` + u · 0.9 at height 1.3): `glitter(H, (u, up 0.25), 6, 4.5,
  0.7)`; `L(pearl, 2.2, 0.8, 0.3, 0.015, 3)` at H.
- Scheduled 0.08 later: `sparkle` at the `applicator` point then (same fallback), size 0.5 (second 0.7).

### lux.basicHit
`basicAttackFx.ts:144-168`. heavy = `bMelee` or `Combo` mod 3 = 2; P = target − u · 0.3 at the contact height h.
Values written light / heavy.
- `ringPop(P, team, 0.18, 0.6 / 0.85, 0.24 / 0.3)`; `sparkle(P, 0.8 / 1.1)`.
- `glitter(target at h, (u, up 0.3), 8 / 14, 7 / 8.5, 0.75)`.
- Finisher only (third ranged shot, second melee hit): `lux:glyphs`, life 0.55, at the target + u · 0.1, height
  h + 0.55, billboard, velocity up 0.3; scale 0.5 → 0.36; rot roll −0.22; `Mode` 3; `Intensity` 1.4; `Ease` 4.
- `L(pearl, 2.2 / 2.6, 0.8 / 1.1, 0.28, 0.015, 4)` at P.
- Push the target: direction u, slide 0.11 / 0.22, tilt 0.09 / 0.18, life 0.22 / 0.3, attack share 0.2.
- Hit-stop on the target 28 ms / 48 ms. The camera kick is `BeatDispatch`'s.

## LuxLine.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

Focus rings stand at d = 0.9, 1.8, 2.7 m from the muzzle M along u, at height H(d) = mh + (1.12 − mh) ·
min(1, d / 3) (the shot leaves at the tip's height and settles at 1.12 m within 3 m).

### lux.castLineAnticipation
`lineBeamFx.ts:23-54`. W = `Windup`; reach = max(4, `Length`).
- Three rings, i = 0, 1, 2: `lux:glyphs`, delayed i · W / 5, life W − i · W / 5 + 0.04, at M + u · d_i height
  H(d_i), billboard; scale (0.62 − 0.06i) → (0.3 − 0.03i); `Mode` 0; `Intensity` 1.4; `P1` 1; `Extra.y` 1.3; `Ease`
  2. They draw tight like a lens finding focus.
- `lux:beams`, life W + 0.03, on socket `applicator`, aimed at (M + u · reach, height 1.12); scale (0.05, 0.05,
  1); `Mode` 1; `Intensity` 1.2; `Extra.x` reach.
- Socket trail on `applicator`: `Mode` 0, half width 0.07, `record` W, `fade` 0.25, `window` 0.35, team,
  champagne, intensity 1.2.
- `StarFlare` at M: pearl, 0.4, life W + 0.05, hdr 2.0. `pipShutterAhead(unit, team, W)`.
- `L(pearl, 2.0, 0.6, W + 0.1, W · 0.8, 3)` at M.

### lux.castLineRelease
`lineBeamFx.ts:56-75`. M read again.
- Push the caster: direction −u, slide 0.14, tilt 0.1, life 0.26, attack share 0.25. Kick (u, 4.2 px, 110 ms).
- Three rings, i = 0, 1, 2: `lux:glyphs`, delayed i · 0.02, life 0.3, at M + u · d_i height H(d_i), billboard;
  scale (0.3 − 0.03i) → (0.95 − 0.12i); `Mode` 0; `Intensity` 1.6; `Extra.y` 1.2; `Ease` 3.2. Each flies open as
  the shot passes it.
- `sparkle(M, 0.9)`; `pipFlash(unit, team, strong)`; `glitter(M, (u, up 0.2), 10, 9, 0.45)`.
- `L(pearl, 2.6, 1.1, 0.28, 0.015, 4)` at M + u · 1.2, height mh.

### lux.projectile
`lineBeamFx.ts:78-122`, `luxFxManager.ts:260-274, 367-371`. Every frame. The kit keeps its own account of a
shot by `Id`: S = where it was first seen, with that height; its last position; when it was last seen; when it
last shed (every 0.035 s). X = `At` with its height h; len = ground distance |X − S|; k = `Id` mod 900.
- When len > 0.3: `lux:beams`, life 0.1, tag 5000 + k, at S, aimed at X; scale (0.3, 0.3, 1); `Mode` 2;
  `Intensity` 1.3; `Extra.x` len.
- `lux:glyphs`, life 0.08, tag 6000 + k, at X, billboard; scale 0.36; `Mode` 0; `Intensity` 1.7; `P1` 1; `Extra.y`
  1.5 (a ring rides the shot's head).
- `HL(pearl, 2.2, 0.8, 0.09)`, priority 3, tag 5000 + k, at X.
- When shedding: `glitter(X, (−u, up 0.1), 2, 2.5, 0.5)`.
- When a shot has not been seen for 0.06 s it is gone: if len ≥ 0.6, `lux:beams`, life 0.3, at S, aimed at its
  last position; scale (0.3, 0.3, 1); `Mode` 3; `Intensity` 1.3; `Extra.x` len; the account is dropped.

## LuxCone.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

half = clamp(`AngleDegrees`, 20, 170) · π / 360; reach = max(2, `Radius`); seven blades; the sweep takes 0.13 s;
the lamp hangs 3.2 m above the road.

### lux.castConeAnticipation
`coneKeyLightFx.ts:21-37`. W = `Windup`.
- `lux:ground`, life W + 0.06, at `Origin` height 0.09; scale (reach, 1, reach); rot (0, ψ, 0); `Mode` 1;
  `Intensity` 1.2; `Extra.x` half (the wedge in hairlines only).
- Socket trail on `applicator`: `Mode` 0, half width 0.09, `record` W + 0.16, `fade` 0.26, `window` 0.4, team,
  champagne, intensity 1.25.
- `StarFlare` at `Origin` height 3.2: pearl, 0.5, life W + 0.05, hdr 2.0. `pipShutterAhead(unit, team, W)`.
- Push the caster: direction u, slide 0.14, tilt 0.1, life W + 0.25, attack share 0.6.

### lux.castConeRelease
`coneKeyLightFx.ts:39-82`. Lamp point La = `Origin` − u · 0.2.
- Kick (u, 4.0 px, 110 ms).
- `lux:ground`, life 0.6, at `Origin` height 0.09; scale (reach, 1, reach); rot (0, ψ, 0); `Mode` 1; `Intensity`
  1.3; `Extra` = (half, 0.2167, 1, 0) (the road lights behind a sweep that takes 0.13 s of the 0.6).
- Seven blades, i = 0..6: t = i / 6; ang = (2t − 1) · half: `lux:blades`, delayed t · 0.13, life 0.34, at La
  height 0.02; scale (reach · half · 2 / 7 · 1.5, 3.2, reach · 0.98); rot (0, ψ + ang, 0); `Mode` 1; `Intensity`
  1.5. For i = 0, 2, 4, 6, scheduled at the same delay, with G = `Origin` + dir(ψ + ang) · reach · 0.97:
  `sparkle(G at height 0.25, 0.55, 0.12)` and `glitter(G at height 0.3, (0, up 1, 0), 3, 3.5, 0.8)`.
- `sparkle(La at height 3.2, 1.0, 0.16)`; `pipFlash(unit, team, strong)`.
- `L(pearl, 0.9 · reach, 1.14, 0.4, 0.03, 4)` at `Origin` + u · 0.6 · reach height 1.0; `L(pearl, 0.6 · reach,
  0.66, 0.5, 0.03, 3)` at `Origin` + u · 0.3 · reach height 0.6.

## LuxCircle.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

r = max(1.2, `Radius`).

### lux.castCircleAnticipation
`spotlightFx.ts:15-41`. W = `Windup`.
- `lux:ground`, life W + 0.06, at `Aim` height 0.09; scale (r, 1, r); `Mode` 0; `Intensity` 1.2; `Extra.x` 1 (the
  exact circle in hairlines only).
- `lux:flatGlyphs`, life W + 0.04, at `Aim` height 0.1; scale (1.08r, 1, 1.08r); spin yaw 1.2; `Mode` 1;
  `Intensity` 1.1; `P1` 1; `Extra` = (−1, 0.6, 1, 0) (an iris stops down over the circle).
- Socket trail on `applicator`: `Mode` 0, half width 0.08, `record` W + 0.12, `fade` 0.26, `window` 0.4, team,
  champagne, intensity 1.25.
- `StarFlare` at M: pearl, 0.4, life W + 0.04, hdr 2.0. `pipShutterAhead(unit, team, W)`.

### lux.castCircleRelease
`spotlightFx.ts:43-79`.
- Kick (u, 3.6 px, 100 ms).
- `lux:cones`, life 0.75, at `Aim` height 0.02; scale (0.97r, 6.5, 0.97r); `Mode` 0; `Intensity` 1.6.
- `lux:ground`, life 1.0, at `Aim` height 0.09; scale (r, 1, r); `Mode` 0; `Intensity` 1.35 (lit).
- `lux:flatGlyphs`, life 0.42, at `Aim` height 0.11; scale (0.45r, 1, 0.45r) → (1.09r, 1, 1.09r); `Mode` 0;
  `Intensity` 1.6; `Extra` = (0, 0.8, 1, 0); `Ease` 4. The one perfect circle lands on the radius (0.9 × 1.09r).
- `sparkle(Aim at height 0.4, min(1.6, 0.5r), 0.16)`; `pipFlash(unit, team, strong)`; `glitter(Aim at height
  0.2, (0, up 1, 0), 10, 4.5, 1.0)`.
- `Embers`, delayed 0.1, at `Aim`: radius 0.8r, team slot pearl, accent slot champagne, sc(12), life 1.3, base
  height 0.2.
- `L(pearl, 1.3r, 1.38, 0.6, 0.02, 4)` at `Aim` height 1.3; `L(pearl, 0.9r, 0.72, 0.9, 0.05, 3)` at `Aim` height
  0.5.

## LuxTarget.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

The frame and the lock are centred on the target's chest: T = `Aim` at height 1.15. dist = |`Aim` − `Origin`|.

### lux.castTargetAnticipation
`targetLockFx.ts:14-50`. W = `Windup`.
- `lux:glyphs`, life W + 0.03, at T, billboard; scale 1.7 → 1.0; `Mode` 4; `Intensity` 1.5; `P1` 1; `Ease` 2.4
  (viewfinder brackets with the record dot close in).
- `lux:beams`, life W + 0.03, on socket `applicator`, aimed at T; scale (0.05, 0.05, 1); `Mode` 1; `Intensity`
  1.3; `Extra.x` dist.
- `lux:glyphs`, life W + 0.03, on socket `pip`, billboard; scale 0.16 → 0.26; `Mode` 0; `Intensity` 1.7; `P1` 1;
  `Extra` = (0, 1.8, 0, 1) (PIP's ring light comes up while it frames).
- `L(team, 1.8, 0.54, W + 0.1, W · 0.8, 2)` at PIP. `pipShutterAhead(unit, team, W)`.

### lux.castTargetRelease
`targetLockFx.ts:52-80`.
- Push the caster: direction −u, slide 0.08, tilt 0.06, life 0.2, attack share 0.25. Kick (u, 3.4 px, 100 ms).
- `lux:glyphs`, life 0.42, at T, billboard; scale 1.0 → 0.9; `Mode` 4; `Intensity` 1.7; `Extra.x` 1 (locked: the
  brackets turn gold and the centre ring appears); `Ease` 4.
- `lux:beams`, life 0.3, on socket `applicator`, aimed at T; scale (0.15, 0.15, 1); `Mode` 0; `Intensity` 1.4;
  `Extra.x` dist.
- `sparkle(M, 0.6)`; `pipFlash(unit, team, strong)`; `shutterClick(0.03, T, team, 0.75)`.
- `L(pearl, 2.6, 1.02, 0.3, 0.03, 4)` at T.

## LuxCrown.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

Helper `crownRing(life, from, to, held)` (`crownFx.ts:29-44`): `lux:flatGlyphs`, life, on socket `headTop` with
offset 0.3 up (fallback `Origin` at height 1.82); scale (from, 1, from) → (to, 1, to); `Mode` 0; `Intensity` 1.8;
`P1` 1 when held, else 0; `Extra` = (0, 1.6, 0, 1); `Ease` 2. Values written self / ultimate.

### lux.castSelfAnticipation
`crownFx.ts:47-52`. W = `Windup`.
- `crownRing(W + 0.05, 0.14, 0.46 / 0.62, held)`.
- Push the caster: direction map +y, lift 0.08 / 0.16, life W + 0.1, attack share 0.9.
- `L(team, 2.6 / 3.2, 0.54 / 0.78, W + 0.2, W · 0.7, 3)` at `Origin` height 2.1.

### lux.castSelfRelease
`crownFx.ts:55-152`. r = max(2.8, `Radius`, or 3.0 when the radius is 0); hold = 0.7 / 1.15.
- Push the caster: direction map +y, lift 0.12 / 0.24, life hold · 0.7, attack share 0.12.
- `crownRing(hold, 0.46 / 0.62, 0.5 / 0.7, not held)`.
- `lux:flatGlyphs`, life 0.9 / 1.5, at `Origin` height 0.1; scale (0.5, 1, 0.5) → (1.1r, 1, 1.1r); `Mode` 0;
  `Intensity` 1.7; `Extra` = (0, 0.7, 1, 0); `Ease` 7. Her circle lands on the road and runs out to the radius
  (0.9 × 1.1r), where it stays.
- Self only, then done: `lux:ground`, life 0.7, at `Origin` height 0.09; scale (r, 1, r); `Mode` 0; `Intensity`
  1.2; `sparkle(Origin at height 2.12, 0.9)`; `L(pearl, r, 0.96, 0.5, 0.02, 4)` at `Origin` height 1.4; `Embers`
  at `Origin`: radius 0.9r, team slot pearl, accent slot champagne, sc(10), life 1.2, base height 0.22.
- Ultimate: `lux:flatGlyphs`, life 0.36, at `Origin` height 0.105; scale (1.1r, 1, 1.1r); spin yaw 2.2; `Mode` 1;
  `Intensity` 1.3; `Extra` = (−1, 0.5, 1, 0.3) (an iris closes over the area). Scheduled 0.16 later, the flash:
  - `lux:ground`, life 1.15, at `Origin` height 0.09; scale (r, 1, r); `Mode` 0; `Intensity` 1.5.
  - Scheduled 0.14 after the flash: `lux:flatGlyphs`, life 1.65, at (`Origin`.x, height 0.11, `Origin`.y +
    0.56r); accent slot gold; scale (0.42r, 1, −0.42r) → (0.5r, 1, −0.5r) (the negative depth turns the eye
    upright for the camera); `Mode` 2; `Intensity` 1.7; `Extra` = (0, 1.5, 1, 0); `Ease` 4. The Lux eye on the
    road in front of her.
  - Four stage lamps with (angle, lean) = (0.2π, −0.14), (0.4π, −0.05), (0.6π, 0.05), (0.8π, 0.14), i = 0..3:
    `lux:cones`, delayed i · 0.04, life 1.035, at (`Origin`.x + cos(angle) · 0.9r, height 0.02, `Origin`.y −
    sin(angle) · 0.9r); scale (0.75, 7, 0.75); rot (0, 0, lean); `Mode` 0; `Intensity` 1.5. They stand behind the
    fight.
  - `sparkle(Origin at height 2.3, 1.7, 0.18)`.
  - Glitter, for i < sc(26): a = π · i / 26 + rnd(−0.2, 0.2); speed = rnd(3, 7); Diamond (Streak when i mod 3 =
    0) at (`Origin`.x + cos a · r, height rnd(0.4, 1.6), `Origin`.y − sin a · 0.9r); velocity (cos a · speed, up
    rnd(1.5, 4), −sin a · speed); pearl when i mod 3 = 0, else champagne; size rnd(0.1, 0.18); life
    rnd(0.5, 0.8); hdr 1.7; gravity 2.5; drag 2.2. It leaves from the sides and the back; the near edge stays
    clear.
  - `Embers` at `Origin`: radius 1.2r, team slot pearl, accent slot champagne, sc(22), life 1.5, base height
    0.22.
  - `L(pearl, 1.6r, 1.56, 0.5, 0.01, 4)` at `Origin` height 2.0; `L(pearl, r, 0.9, 1.15, 0.02, 4)` at
    (`Origin`.x − r, height 1.4, `Origin`.y − 0.3r) and the same at (`Origin`.x + r, …).
- Zoom pulse and cut-in of an own ultimate are `BeatDispatch`'s and the interface's.

## LuxDash.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

### lux.castMoveAnticipation
`runwayDashFx.ts:16-61`. W = `Windup`; D = `DashLength`; life = W + 0.5; half = 1.04 · D / 2.
- Push the caster, starting at now + W: direction u, tilt 0.22 (no slide), life 0.36, attack share 0.2. Kick (u,
  3.2 px, 100 ms).
- `lux:ground`, life, at `Origin` + u · half height 0.09; scale (0.72, 1, half); rot (0, ψ, 0); `Mode` 2;
  `Intensity` 1.3; `Extra.x` = half / 0.72. The runway from where she stands to just past where she lands.
- `Ghost(caster, team, champagne, life, hdr 1.5)` in her afterimage look. `sparkle(Origin at height 1.5, 0.7,
  0.12)`.
- For side = −1 and +1: `lux:ribbons`, delayed W, life 0.4, at `Origin` − n · side · 0.5 height 0.75; scale (side ·
  0.4D, 0.3D, 0.96D); rot (0, ψ, 0); `P1` 0.3; `Intensity` 1.2; `Mode` 0. Two S-curves run down the strip beside
  her.
- `L(pearl, 2.4, 0.9, life, 0.015, 4)` at `Origin` height 1.1; `L(pearl, 2.2, 0.72, 0.5, 0.03, 3)` at `Origin` + u ·
  0.6D height 0.6, delayed W (drawn only when W ≤ 0.05, see Unsettled).

### lux.castMoveRelease
`runwayDashFx.ts:64-67`.
- `glitter(Origin at height 1.0, (−u, up 0.3), 10, 3.5, 0.9)`.
- `Embers` at `Origin` + u · 1.2: radius 1.3, team slot pearl, accent slot champagne, sc(6), life 0.9, base
  height 0.22.

### lux.dash
`runwayDashFx.ts:70-77`, `luxFxManager.ts:276-282`. Every frame; the time is remembered for the ponytail
(`lux.figure`).
- `HL(pearl, 2.4, 0.84, 0.09)`, priority 3, tag 3000 + unit, at `At` height 0.88.
- When `bEmit`: sc(2) Diamonds: side = rnd(−0.45, 0.45); at `At` − u · 0.6 − n · side height rnd(0.4, 1.4);
  velocity (−u · 2, up 0.4); pearl for i = 0, else champagne; size rnd(0.07, 0.12); life 0.4; hdr 1.6; gravity
  1.5; drag 3. Nothing is drawn on or ahead of her.

## LuxProgramHit.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

### lux.programHit
`programHitFx.ts:20-65`. The look is chosen by `bUltimate` first, else by `Shape`:

| Look | ring | life | glitter | speed | light |
|---|---:|---:|---:|---:|---:|
| ultimate | 0.7 | 0.3 | 6 | 6.5 | 1.1 |
| line | 1.1 | 0.34 | 18 | 11 | 2.0 |
| cone | 0.8 | 0.3 | 9 | 7.5 | 1.3 |
| circle | 0.8 | 0.3 | 9 | 7 | 1.3 |
| target | 0.9 | 0.32 | 10 | 8 | 1.5 |
| any other | 0.8 | 0.3 | 9 | 7.5 | 1.2 |

P = target − u · 0.3 at the contact height h.
- `ringPop(P, team, 0.25 · ring, ring, life)`; `sparkle(P, 1.3 · ring)`; `glitter(target at h, (u, up 0.3),
  glitter, speed, 0.8)`.
- Ultimate: `lux:glyphs`, life 0.45, at the target height h + 0.05, billboard; scale 1.3 → 0.85; `Mode` 4;
  `Intensity` 1.5; `Extra.x` 1; `Ease` 5 (every target of the ultimate is framed).
- Else, shape target: `lux:glyphs`, life 0.6, at the target + u · 0.1 height h + 0.6, billboard, velocity up 0.3;
  scale 0.6 → 0.42; rot roll −0.22; `Mode` 3; `Intensity` 1.4; `Ease` 4 (the lip print).
- `L(pearl, 2.6, light, life + 0.04, 0.015, 4)` at P.
- Push the target: direction u, slide 0.2 (ultimate 0.28), tilt 0.15 (0.2), life 0.32, attack share 0.2.
- Hit-stop on the target 44 ms (ultimate 55 ms).

## LuxUplink.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

Ring radius on the road 1.9 m, so its quad is Q = 1.9 / 0.9 = 2.111. A channel's pieces are re-emitted every
frame with life 0.1 and a tag. Mote interval (the kit's own, `uplinkFx.ts:27-29`): 0.03 s while the anticipation
is above 0, else 0.11 s below half progress, else 0.07 s.

Helper `line(down)` (`:114-126`): `lux:beams`, life 0.3, at `At` height 0.2 aimed at (`At`, height 15), or for
`down` at height 15 aimed at height 0.2 (the aim point 0.001 m further along map y); scale (0.28, 0.28, 1); `Mode`
0; `Intensity` 1.4; `Extra.x` 15.

Helper `aftermath(delay, from, to)` (`:129-143`): `lux:flatGlyphs`, delayed, life 0.9, at `At` height 0.095; scale
(Q · from, 1, Q · from) → (Q · to, 1, Q · to); `Mode` 0; `Intensity` 1.5; `Extra` = (0, 0.8, 1, 0); `Ease` 4; and
`Embers`, delayed, at `At`: radius 1.71, team slot pearl, accent slot team, sc(10), life 1.2, base height 0.2.

### lux.uplinkChannel
`uplinkFx.ts:32-111`. p = `Progress`, a = `Anticipation`; led = cut red for a viewer on the enemy side, else
team; every mesh here has team slot led.
- `lux:flatGlyphs`, life 0.1, tag 4000 + unit, at `At` height 0.095; scale (Q, 1, Q); rot (0, π, 0); `Mode` 0;
  `Intensity` 1.4 + 0.3a; `P1` 1; `Extra` = (max(0.002, p), 0.9, 1, 1). The ring fills clockwise with the channel.
- While a > 0: `lux:flatGlyphs`, life 0.1, tag 4100 + unit, at `At` height 0.1; scale (Q, 1, Q); `Mode` 1;
  `Intensity` 1.2; `P1` 1; `Extra` = (1 − a, 0.7, 1, 0.25a). The iris draws shut in the last moments.
- `lux:flatGlyphs`, life 0.1, tag 4200 + unit, on socket `headTop` with offset 0.3 up; c = 0.3 + 0.12p + 0.08a;
  scale (c, 1, c); `Mode` 0; `Intensity` 1.5 + 0.4p; `P1` 1; `Extra` = (0, 2.2, 0, 1) (her crown).
- `lux:cones`, life 0.1, tag 4300 + unit, at `At` height 0.02; z = 1.3 − 0.5a; scale (z, 7 + 2p, z); `Mode` 0;
  `Intensity` 1.4; `P1` 1; `Extra.x` = 0.3 + 0.4p + 0.5a (the haze's level).
- `lux:glyphs`, life 0.1, tag 4400 + unit, on socket `pip` with offset 0.17 up, billboard; scale 0.07; `Mode` 5;
  `Intensity` 1.6; `P1` 1 (the record dot: "We're live").
- When `bMote`: one spark, a Streak while a > 0, else an Ember: ang = rnd(0, 2π); at `At` + (cos ang, sin ang) ·
  rnd(0.7, 1.6) height rnd(0.3, 1.7); velocity up 1.6 + 2p + 5a; pearl with probability 0.5, else led; size
  rnd(0.08, 0.14); life rnd(1.0, 1.4); hdr 1.6; gravity −0.8; drag 0.5.
- `HL(pearl, 2.6, 0.48 + 0.3p + 0.36a, 0.09)`, priority 4, tag 4000 + unit, at `At` height 1.6.

### lux.uplinkDepart
`uplinkFx.ts:146-153`.
- `line(up)`.
- `lux:flatGlyphs`, life 0.5, at `At` height 0.1; scale (Q, 1, Q); `Mode` 1; `Intensity` 1.2; `Extra` = (0, 0.7, 1,
  0.3) (the closed iris fading where she stood).
- `sparkle(At at height 1.3, 1.9, 0.16)`; `aftermath(0, 1, 1.5)`; `glitter(At at height 1.2, (0, up 1, 0), 14, 7,
  0.5)`.
- `L(pearl, 3.0, 1.32, 0.4, 0.015, 4)` at `At` height 1.6.

### lux.uplinkArrive
`uplinkFx.ts:156-163`.
- `line(down)`.
- `lux:flatGlyphs`, life 0.5, at `At` height 0.1; scale (Q, 1, Q); `Mode` 1; `Intensity` 1.2; `Extra` = (−2, 0.7, 1,
  0.3) (the iris opens).
- `lux:cones`, life 0.6, at `At` height 0.02; scale (1.2, 8, 1.2); `Mode` 0; `Intensity` 1.5.
- Scheduled 0.05 later: `sparkle(At at height 1.3, 1.7, 0.16)`. `aftermath(0.05, 1.7, 1)` (the ring draws tight).
- `L(pearl, 3.0, 1.32, 0.6, 0.02, 4)` at `At` height 1.4.

### lux.respawn
`luxFxManager.ts:356-359`, `reactionFx.ts:119-133`. Everything of `lux.uplinkArrive`, and her ring light coming
back on:
- `lux:flatGlyphs`, delayed 0.1, life 0.9, at `At` height 2.15; scale (0.15, 1, 0.15) → (0.5, 1, 0.5); `Mode` 0;
  `Intensity` 1.8; `Extra` = (0, 2.2, 0, 1); `Ease` 4.
- Scheduled 0.1 later: `sparkle(At at height 2.15, 0.8)`.

### lux.uplinkBreak
`uplinkFx.ts:166-171`. Team and accent slot both cut red for the two meshes.
- `lux:flatGlyphs`, life 0.5, at `At` height 0.095; scale (Q, 1, Q) → (1.15Q, 1, 1.15Q); `Mode` 0; `Intensity` 1.5;
  `Extra` = (0.62, 1.0, 1, 1) (a broken ring: 62 % lit).
- `lux:flatGlyphs`, life 0.4, at `At` height 0.1; scale (Q, 1, Q); `Mode` 1; `Intensity` 1.2; `Extra` = (0.12, 0.7,
  1, 0.3).
- `glitter(At at height 1.2, (0, up 0.6, 0), 10, 5, 1.0)`.
- `L(cut red, 2.4, 0.72, 0.34, 0.015, 2)` at `At` height 1.0.

## LuxReactions.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

### lux.takeHit
`reactionFx.ts:16-25`. `Dir` from the attacker to her, u its unit vector; I = `At` − u · 0.55 at the height h of
`At`. Values written light / heavy.
- Push her: direction u, slide 0.1 / 0.18, tilt 0.05 / 0.1, life 0.26, attack share 0.2.
- `ringPop(I, attacker's colour, 0.16, 0.5 / 0.7, 0.24)`.
- `StarFlare` at I: pearl, 0.55 / 0.8, life 0.1, hdr 2.1.
- `glitter(At, (u, up 0.35), 7 / 12, 6.5, 0.8)` (her own glitter flies off past her).
- `L(attacker's colour, 2.0, 0.6 / 0.78, 0.26, 0.015, 3)` at I.

### lux.kill
`reactionFx.ts:28-66`. V = `At` (the victim's place).
- `lux:glyphs`, life 0.55, at V height 1.2, billboard; scale 1.9 → 1.15; `Mode` 4; `Intensity` 1.7; `Extra.x` 1;
  `Ease` 5 (the frame snaps on).
- `shutterClick(0.08, V at height 1.2, team, 0.9)`.
- `lux:flatGlyphs`, delayed 0.12, life 1.7, at (V.x, height 0.1, V.y + 0.2); accent slot gold; scale (1.5, 1, 1.5)
  → (1.25, 1, 1.25); rot (0, π − 0.22, 0); `Mode` 3; `Intensity` 1.35; `Extra.z` 1; `Ease` 6 (the lip print seals
  the road).
- `lux:flatGlyphs`, delayed 0.12, life 1.5, at (V.x, height 0.095, V.y + 0.2); scale (1.4, 1, 1.4) → (2.0, 1,
  2.0); `Mode` 0; `Intensity` 1.5; `Extra` = (0, 0.9, 1, 0); `Ease` 5.
- `lux:cones`, delayed 0.12, life 0.9, at V height 0.02; scale (1.1, 7, 1.1); `Mode` 0; `Intensity` 1.4.
- `Embers`, delayed 0.15, at V: radius 1.6, team slot gold, accent slot pearl, sc(14), life 1.5, base height
  0.22.
- `L(pearl, 2.8, 1.2, 0.8, 0.015, 4)` at V height 1.5, delayed 0.12 (not drawn as played, see Unsettled).

### lux.death
`reactionFx.ts:69-116`. S = `At`; r = 2.1.
- `lux:flatGlyphs`, life 1.5, at S height 0.1; scale (2.1, 1, 2.1); spin yaw 0.5; `Mode` 1; `Intensity` 0.9;
  `Extra` = (−1, 0.8, 1, 0.55) (the iris shuts dark around her).
- `lux:flatGlyphs`, life 1.3, at S height 0.095; team and accent slot cut red; scale (2.142, 1, 2.142) → (2.352,
  1, 2.352); `Mode` 0; `Intensity` 1.1; `Extra` = (0.7, 0.9, 1, 1) (a broken ring).
- `lux:flatGlyphs`, life 0.8, at S height 2.1, velocity (map x 0.5, up −1.9); scale (0.45, 1, 0.45) → (0.4, 1,
  0.4); spin pitch 5.5, roll 2.0; `Mode` 0; `Intensity` 1.2; `Extra` = (0, 2.2, 0, 1). Her crown leaves her head,
  tumbles and goes out before it lands.
- `StarFlare` at S height 1.4: cut red, 1.0, life 0.12, hdr 2.0.
- `glitter(S at height 1.2, (0, up 0.8, 0), 16, 5.5, 1.2)`.
- `Embers`, delayed 0.2, at S: radius 2.1, team slot pearl, accent slot cut red, sc(10), life 1.4, base height
  0.24.
- `L(cut red, 2.6, 0.72, 0.9, 0.02, 4)` at S height 1.0.

## LuxFigure.cpp

The pieces written `sparkle`, `ringPop`, `pipShutter`, `pipShutterAhead`, `pipFlash`, `shutterClick`,
`glitter`, "on socket", "the … point" and "socket trail" in this section are the functions of `LuxMarks.h`
(section "LuxMarks.cpp", Declarations).

### lux.figure
`luxFxManager.ts:288-327`. Every drawn frame of a LUX; the unit's ground position and team colour are remembered
(the wind-up of `lux.basicPrep` falls back on them).
- Hidden socket trail on `applicator`: tag 7600 + unit, `record` 0.1, `window` 0.35, hidden (all else 0). The
  standing record of where the tip has been, which `meleeStroke` takes up.
- Socket trail on `ponytail`: tag 7000 + unit, `Mode` 1 (fibre), `record` 0.1, `fade` 0.25, minimum path length
  1.0 m, team, champagne; standing: half width 0.04, `window` 0.24, intensity 1.15; dashing (a `lux.dash` frame
  within the last 0.25 s): half width 0.09, `window` 0.5, intensity 1.7. It shows nothing while she stands and a
  curved streak when the ponytail's end travels more than a metre.
- `lux:glyphs`, life 0.1, tag 7500 + unit, on socket `pip` (fallback her ground position at height 1.55),
  billboard; charge = 1 when a ranged wind-up frame came within the last 0.05 s, else 0; scale 0.105 + 0.07 ·
  charge; `Mode` 0; `Intensity` 1.25 + 0.6 · charge; `P1` 1; `Extra` = (0, 2.6, 0, 1). PIP's ring light, her team
  LED.
- The socket trails are stepped once per frame after the pools (`luxFxManager.ts:361-376`): in Unreal by the
  runtime (`Runtime/SocketTrails.cpp`), not by this file.

## Fixed and free

- `LuxKit.cpp`: fixed: accent, prep socket and its fallback, the socket table and its fallback heights, cut-in
  image, tag, focus, glyph, the flash across the band. Free: nothing.
- `LuxPools.cpp`: fixed: counts, draw order, unit shapes, the ring at 0.9 of its quad with its line weights, six
  shutter blades with the 55 % and 60 % timings, the gloss bands, the hairlines at 0.985 and 0.93, eight edge
  lamps per side, the factors over figures. Free: softness of haze and dust, bloom of the white lines, depth
  fade against the road, real shadows in the cone.
- `LuxMarks.cpp`: fixed: sizes, lives and colours of sparkle, ring pop, shutter and flash; the 0.07 s the iris
  leads the flash; glitter's colour cycle and counts before the budget. Free: extra glitter at high quality,
  twinkle of flakes.
- `LuxBasicAttack.cpp`: fixed: ring sizes on the tip, S-curve lengths 2.3 / 3.1 and its mirror on the second
  step, the sweep stroke on the tip's real path from 0.14 s before the hit to 0.08 s after it with half widths
  0.19 and 0.3, the lip print on finishers only, pushes, hit-stop. Free: highlight of the lacquer, more glitter.
- `LuxLine.cpp`: fixed: three focus rings at 0.9, 1.8, 2.7 m with their sizes, the lock hairline, the beam from
  the first-seen point to the shot with half width 0.3, the collapse over 0.3 s, kick and push. Free: gloss on
  the core, glow of the rails.
- `LuxCone.cpp`: fixed: the wedge at the exact reach and half angle, seven blades over 0.13 s, lamp height 3.2,
  glints at every second blade. Free: haze shading, dust.
- `LuxCircle.cpp`: fixed: the pool at the exact radius, the ring landing on it, cone height 6.5, iris before the
  release. Free: haze, dust rising in the light.
- `LuxTarget.cpp`: fixed: bracket sizes, chest height 1.15, lock hairline and shot from the tip to the target,
  the click 0.03 s after the release. Free: glow of the lock.
- `LuxCrown.cpp`: fixed: crown sizes and its place 0.3 m above the head, the ring on the road at the exact
  radius, iris then flash 0.16 s later, the eye 0.14 s after the flash at 0.56 r in front of her, four lamps at
  0.9 r behind the fight, glitter only to the sides and the back. Free: lamp haze, ember density.
- `LuxDash.cpp`: fixed: runway width 0.72 and length 1.04 of the dash, two S-curves, afterimage life, nothing
  on the figure. Free: lamp glow, afterimage material within its look.
- `LuxProgramHit.cpp`: fixed: the look table, brackets on ultimate targets, lip print on targeted shots,
  pushes, hit-stop. Free: glitter density above the stated counts.
- `LuxUplink.cpp`: fixed: ring radius 1.9, clockwise fill, the iris in the anticipation, crown and record dot,
  line heights (0.2 to 15 m), cut red on break and for enemy viewers, mote intervals. Free: haze, motes'
  flutter.
- `LuxReactions.cpp`: fixed: ring on the struck side in the attacker's colour, the kill's frame, click, lip
  print and ring with their delays, the death's iris, broken ring and falling crown. Free: glitter density.
- `LuxFigure.cpp`: fixed: PIP's ring size and its charge step, the ponytail's widths, windows and the 1 m
  threshold, the hidden record of the tip. Free: shimmer of the fibre's points of light.

## Unsettled

- The short beats (the iris 70 ms ahead of the flash, the 130 ms blade sweep, the sweep's stroke) are designed
  and present but unchecked in motion and with sound.
- Open for the melee stroke: its width (a quarter wider than first set) and whether it starts early enough.
- The lip print is close to an almond with a parting; a stronger cupid's bow would make it read as a mouth.
- Light on the road throws warm pools larger than the effects' own lines.
- The ultimate in a team fight: the flash frame with brackets on every target is busy for about 0.2 s, and the
  pool's faint concentric lens rings can read as a target.
- The game's own telegraphs lie under her marks during wind-ups; her hairlines of the same area are hardly
  visible there. This is intended.
- Another player's LUX has no wind-up on the client: her sweep's stroke starts on the hit (taking up the 0.14 s
  the tip travelled) and her ranged shot has no gathering ring.

Code and its own comment disagree, or two places of the code disagree (the code holds, and the sheet gives it):
- Two champagnes: the kit's accent is `#f2d39b` (`palette.ts`), the shared profile's is `#f5d996`
  (`figureFx/lux.ts`). The kit's pieces use the first, the shared bolt and passive the second.
- `glyphShader.ts` says both shutter programmes run "over the first half" of the life; the code closes over 55 %
  and opens over 60 %.
- `lux.basicPrep`: the browser's prep light (champagne, radius 1.8) and the wind-up's light (pearl, radius 1.6)
  write the same light tag in one frame; the prep light is written last and is what shows.
- `basicHit`'s comment says a finisher "holds" the lip print "for a hit-stop"; the code gives every hit a
  hit-stop (28 ms, heavy 48 ms) and every melee hit the heavy one, while the lip print comes only on finishers.
- Delayed lights: the browser's light pool discards a burst born more than 0.05 s ahead, so the pearl light of
  `lux.kill` (delay 0.12) is never drawn, and the second light of `lux.castMoveAnticipation` only when the
  wind-up is 0.05 s or shorter.
- Delayed meshes: a mesh born more than 0.25 s ahead is discarded, so the two S-curves of the dash (delayed by
  the wind-up) are drawn only for wind-ups up to 0.25 s; a shorter delay shows a piece at once in its `t` = 0
  state (the focus rings of the line stand at their start size until their delay has passed). `Fx.md` does not
  say how `Delay` behaves before birth; the runtime has to match this.
- `lux.uplinkBreak` draws the ring 62 % lit whatever the channel's progress was; the transition carries the
  progress at the break and the code does not use it.
- The projectile's glitter is paced by the kit's own 0.035 s, where the beat's `bShed` is 0.03 s; the kit also
  keeps its own first-seen point with its height.
- `lux:flatGlyphs` lies on the road at order 6.5 without the ground fade; its marks fade by the glyph look's own
  fade (from 55 % of life).
- `LUX_REC_RED`, the sockets `handLeft` and `compact` are declared and used by no effect.

The socket trails are the runtime's (`Runtime/SocketTrails.cpp`; started through `CyberlaneLuxStartTrail` of
`LuxMarks.h`), and `Ghost` takes her afterimage as its `Look` `lux:afterimage` ("Afterimage" under Pools). A cast
with `bUltimate` and a shape other than `Self` reaches `LuxCrown.cpp` from the shape's own handler, through the
registry ("Files").

Not determinable from the code or the frame:
- What tells the kit that a shot is gone (0.06 s unseen) when no `projectile` beat comes any more: the frame
  gives a kit no call outside its beats besides `Schedule`.
- `lux.uplinkChannel` needs to know whether the viewer is on the enemy side (the cut red LED); the
  `uplinkChannel` beat of `Fx.md` 4 carries no such flag.
- Whether `lux.basicPrep` is raised for melee wind-ups and over the same span as the browser's wind-up frames
  (the browser calls those only inside the attack clip's lead before the release); the recipe assumes it is.
- Whether the runtime's `OverFigure` tells body and ring apart; this sheet names the window each look uses
  (`open` body and ring: ground, glyphs with `Extra.z` 1; `openB` body only: all others).
- The dash Program's wind-up length (content), which decides whether the S-curves and the second light appear.
