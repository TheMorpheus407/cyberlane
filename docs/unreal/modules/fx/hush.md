# HUSH: effect kit

Frame: `../Fx.md`. Reference: `G/hushFx/` (`G/` = `packages/client/src/game/`). Units in this sheet
are the code's: metres, seconds, radians; the files convert (`CyberlaneCoords`, degrees for `FRotator`).
Ground axes as in `Fx.md` section 4: `u` the aim's unit vector, `n` = (u.y, −u.x) his right, heights above the road.
A mesh's local axes: X to its right, Y up, Z forward; yaw `ry` = atan2(u.x, u.y) turns local +Z onto `u`; rotation
order yaw `ry`, pitch `rx`, roll `rz`. Map +y (south) is toward the match camera, map −y is "behind" as the
camera sees it.

**Identity.** HUSH stands like a wall and never hurries: heavy rectangles and verticals, nothing pointed, nothing
quick. Signature elements: oxblood stone slabs with bone-white edges and cap stones, seal frames (always two
crossed quads, so a frame reads from every side), the confessional grille (a lattice of lit square openings),
bronze door leaves, stepped ribbons, the row of five candle flames (his emblem), marks stamped on the road at the
exact size of his casts, cracks that run along a square lattice. All his debris is square: chips of stone, pale
dust, candle embers. He uses none of the shared sparks (no `SparkBurst`, `Embers`, `StarFlare`).

**Palette.** Instance colours: bone `#ede6d8` (`HUSH_BONE`, the `Accent` of slabs, panels, leaves, chips and
plates; also both colours of dust), candle `#ffb85c` (`HUSH_CANDLE`, the `Accent` of flames and embers, both
colours of the impact flash, every light except two team lights per beat). Oxblood `#a3202f` (`HUSH_OXBLOOD`) is
declared and not used. The three shaders do not read `Accent`; they draw with linear constants: INK (0.016, 0.010,
0.014) grille bars, OXBLOOD (0.30, 0.016, 0.034) stone, BRONZE (0.46, 0.20, 0.05) door leaves, BONE (0.85, 0.79,
0.68) edges, cap stones, road lines, CANDLE (1.0, 0.50, 0.11) lit openings, flames, flashes, warm road lines. Team
colour (through `electricTeam`): the inlay line of a monolith, the inner line of a frame, the outer grille
openings, the exact outlines of areas on the road (rim, cone edges, lane edges), the flames' halo. On `takeHit`
the team slot carries the **attacker's** colour.

**Kit registration** (`HushKit.cpp`): `Accent` bone `#ede6d8`; `PrepSocket` `socket_emitter` (the muzzle at the
front of his right forearm; a figure without it answers with its right hand); `Replaces` = `shotBolt`,
`handTrails`, `respawnColumn`, `basicImpact`, `telegraphFill` (all five). Cut-in: image
`art/ui/gen/portraits/hush.webp`, tag `HUSH // EVERREST MUTUAL`, accent `#ede6d8`, focus `50% 17%`, glyph five
candle flames, not spinning: view box 32 × 32; for i = 0 … 4 a group at (1 + 6.2·i, 9) holding the flame path
`M3 1 C4.6 3.6 5.6 5 5.6 6.8 A2.6 2.6 0 0 1 0.4 6.8 C0.4 5 1.4 3.6 3 1 Z` filled `#ffb85c` and a candle rectangle
x 1.6, y 10.4, 2.8 × 4.4 filled `#ede6d8`.

**Shared layer for this figure** (profile `G/figureFx/hush.ts`, accent `#ede6d8`): everything of it is replaced
except the passive, which still draws (charge scale 0.95, arc style 1, arc width 0.20, arc jitter 0.16). Not
drawn: shot bolt (style 1, length 1.65, width 0.42, wake 1.5 × 0.15), hand trails (style 1; ranged 0.22 s, width
0.18, thrust, radius 1.08, height 1.42, span 80°, bias −0.26; melee 0.28 s, width 0.17, slam, radius 1.05, height
1.42, span 110°, bias −0.10), basic impact (slab, scale 1.05, 0.24 s), respawn column. `telegraphFill`: the
patterned fill of his own cast telegraphs, aim preview and confirmation flash is left out, their outline stays
under his own road marks. The muzzle of the profile is `socket_emitter` with local offset (0, 0, 0.04).

## Pools

Six pools, three shader texts. None samples the noise. Per-instance parameters: `T` age 0..1, `P1` = the picture
(the `SLAB`, `PLATE` or `FLAME` number below), `Intensity`, `Mode` = 1 when held (no stamp-in, no dissolve), `Extra`
= (x, y, z, w). Each pool is one `.ush` under `Shaders/Hush/` and one registration in `HushPools.cpp`
(`G/hushFx/pools.ts:11-26`, `shaderCommon.ts`, `slabShader.ts`, `groundShader.ts`, `flameShader.ts`,
`palette.ts`).

**Everything is measured in metres on the face.** For every pixel the shaders use `M`, the face's own coordinate
from the face's middle in metres, and `Half`, half the face's size in metres; both come from the unit shape's face
UV (0..1) and the instance's scale (length of each axis of its transform), so an edge keeps its real width at any
scale. Faces by the unit shape's normal: normal along Y ("lying", `Face` = 1): size = (scale.x, scale.z), M =
(local x, local z) in metres; normal along X: size = (scale.z, scale.y), `Shade` = 0.55; normal along Z: size =
(scale.x, scale.y), `Shade` = 1; on upright faces M.x runs across and M.y up.
Helpers: `boxD(p, h)` = max(|p.x| − h.x, |p.y| − h.y) (negative inside). `px` = one pixel in metres =
max(length(ddx M), length(ddy M)). `fillD(d)` = 1 − smoothstep(−w, w, d) with w = max(0.7·px, 1e-4). `lineD(d, w)` =
fillD(|d| − max(w, 1.1·px)): a line of half width w metres, never thinner than about two pixels. `hash21(p)` =
fract(sin(p · (127.1, 311.7)) × 43758.5453). `electricTeam(c)`: mx, mn = largest and smallest channel; pure = max(c −
0.92·mn, 0); result = pure × (mx / largest channel of pure) (c if that is below 1e-4); if r > 2g and b > 1.5g then
b = min(1, 1.38·b). "team" below means this.
`flameD(q)` (a round body drawn up into a small round tip; fits |x| < 0.3, −0.6 < y < 0.57): r1 = 0.30, r2 = 0.05,
h = 0.82; p = (|q.x|, q.y + 0.30); b = (r1 − r2)/h; a = sqrt(1 − b²); k = p · (−b, a); if k < 0: |p| − r1; if k >
a·h: |p − (0, h)| − r2; else p · (a, b) − r1.

### Slab shader (HushSlabs, HushPanels, HushLeaves, HushChips)
`P1`: 0 monolith, 1 frame, 2 grille, 3 door, 4 steps, 5 light. `Extra.x`, `.y` per picture; `Extra.z` fill
opacity (0 keeps the picture's own); `Extra.w` share of the life for which it flashes in candle light at birth.
p = M, h = Half. edge = −boxD(p, h). up = clamp((p.y + h.y)/(2·h.y), 0, 1). held = `Mode` ≥ 0.5.
- Leaving: outT = smoothstep(0.6, 1, T), 0 when held. cell = floor((p + h)/0.17) (blocks of 17 cm); keep = 1 where
  0.6·hash21(cell) + 0.5·(1 − up) ≥ 1.25·outT − 0.1, else 0: the shape is taken down in square blocks, the top
  ones first.
- flash = (1 − smoothstep(0, `Extra.w`, T)) if `Extra.w` > 0 and not held, else 0.
- bw = max(min(0.05, 0.2·min(h.x, h.y)), 2.2·px); border = 1 − smoothstep(bw, bw + px, edge). Start: colour INK,
  fill 0, lines = border, line colour BONE × 1.15.
- **0 monolith**: colour = lerp(OXBLOOD × 1.9, OXBLOOD × 0.6, smoothstep(0, 0.85, up)) × `Shade`; on lying faces
  lerp to BONE × 0.5 (the cap stone). inlay = lineD(edge − 0.15, 0.02) on upright faces only and only where min(h.x,
  h.y) ≥ 0.26: colour team × 1.35. fill 0.93; lines = max(border, 0.9·inlay).
- **1 frame**: inner = lineD(edge − `Extra.x` − 0.03, 0.016) if `Extra.x` > 0. Colour lerp(OXBLOOD, team, 0.35);
  line colour lerp(BONE × 1.15, team × 1.4, inner × (1 − border)); fill 0.07; lines = max(border, inner).
- **2 grille**: g = max(`Extra.x`, 0.08) pitch in metres; q = p/g; f = |fract(q) − 0.5|; bar = smoothstep(0.30,
  0.30 + px/g, max(f.x, f.y)); id = floor(q) + 0.5; order = max(|id.x|·g/h.x, |id.y|·g/h.y) (0 middle, 1 edge);
  lit = (order ≤ k·max(`Extra.y`, 0.05) + 0.1) × (hash21(id) ≤ 0.92), k = 4·T, or 1.5 when held: the openings
  light from the middle outward. Opening colour lerp(CANDLE × 1.5, team × 1.2, smoothstep(0.35, 1, order)) × lit;
  bars INK. fill = lerp(0.85·lit, 0.88, bar); lines = border.
- **3 door**: two panels, half size (h.x − 0.15, 0.5·h.y − 0.12), centred at y = ±(0.5·h.y − 0.035); opening =
  fillD(min of their boxD). Colour lerp(OXBLOOD × 1.2, BRONZE × 1.25, 0.5 + 0.5·up), lerp to CANDLE × 0.5 in the
  openings; bevel = lineD(min boxD, 0.012); line colour lerp(BRONZE × 2.4, CANDLE × 1.6, bevel × (1 − border)); fill
  = lerp(0.94, 0.05, opening); lines = max(border, bevel).
- **4 steps**: n = max(`Extra.x`, 2); s = clamp((p.x + h.x)/(2·h.x), 0, 0.9999); k = floor(s·n); top = (k + 1)/n
  (blocks rise toward +X, the head). laid = (k/n ≤ 3.2·T, or always when held) × ((k + 0.5)/n ≥ 1.1·outT). riser =
  min(fract(s·n), 1 − fract(s·n)) × 2·h.x/n; tread = (top − up) × 2·h.y; inside = (tread ≥ 0) × laid; step edge =
  (1 − smoothstep(bw, bw + px, min(riser, tread))) × inside. Colour lerp(OXBLOOD × 1.3, INK, 0.35 + 0.4·up); line
  colour BONE × 1.15, on the last step (k ≥ n − 1.5) CANDLE × 1.9; fill 0.8·inside; lines = step edge; keep = 1.
- **5 light**: foot = (1 − up)^1.6; side fade = smoothstep(0, 0.7·h.x, h.x − |p.x|). Colour lerp(CANDLE × 1.4,
  team, 0.1 + 0.3·up) × (0.35 + max(`Extra.x`, 0.2)·foot). fill = 0.2 × (0.2 + 0.8·foot) × lerp(0.55, 1, side fade),
  0 on lying faces (the lid stays open). lines = (1 − smoothstep(bw, bw + px, h.x − |p.x|)) × (0.35 + 0.65·foot), 0
  on lying faces. keep = 1 − outT.
- End: if `Extra.z` > 0, fill ×= `Extra.z`. Colour = lerp(colour, line colour, lines); then lerp to lerp(CANDLE,
  (1, 0.93, 0.82), 0.5) × 2.2 by flash × max(lines, 0.55). Alpha = max(fill, lines) × keep; discard below 0.02.
  Body factor (bodies only, team rings do not count): lerp(0.16, 0.5, lines). Output colour × Intensity × alpha,
  alpha.

### HushSlabs: count 44, order 8.8
Shape: a box 1 × 1 × 1 standing on its base: x −0.5..0.5, y 0..1, z −0.5..0.5; six faces, each with its own UV 0..1
and normal. Scale = (width, height, depth along the yaw). Slab shader.

### HushPanels: count 44, order 8.9
Shape: an upright quad, x −0.5..0.5, y 0..1, z = 0, normal Z. Scale = (width, height, 1). Slab shader.

### HushLeaves: count 8, order 8.85
Shape: an upright quad hinged at one edge: x 0..1, y 0..1, z = 0. Scale = (length, height, 1). With yaw `ry` its
free edge points along the ground direction (cos ry, −sin ry) in (map x, map y). Slab shader.

### HushChips: count 140, order 9.0
Shape: a quad centred on its origin, x −0.5..0.5, y −0.5..0.5, z = 0. Not a billboard: it stands upright facing
map ±y and turns in its own plane by `rz`. Slab shader.

### HushPlates: count 20, order 6.45, ground fade
Shape: a quad lying on the road, x −0.5..0.5, z −0.5..0.5, y = 0; M = (local x, local z) metres, local +Z along
the cast. Scale = (width, 1, length). `P1`: 0 stamp, 1 crack, 2 circle, 3 sector, 4 lane, 5 plaque. `Extra`: stamp:
x lattice pitch, w heat; crack: x pitch, y density 0..1; circle: x 1 once released; sector: x half angle in
radians; lane: x speed of the slabs in m/s; plaque: x candles lit at birth, y at the end. fade = the ground fade
min(1, 2.4·(1 − T)) × budget (`Fx.md` 5.2); `Mode` is not read.
`lattice(p, g, w)`: q = p/g; f = |fract(q) − 0.5|; onX = lineD((0.5 − f.x)·g, w); onY = lineD((0.5 − f.y)·g, w);
segX = hash21((3.1·floor(q.x + 0.5), floor(q.y) + 17)); segY = hash21((floor(q.x) + 41, 5.3·floor(q.y + 0.5)));
returns (coverage, segment number) of the stronger of the two.
p = M, h = Half, edge = −boxD(p, h). Each picture sets mask, warm, teamMix, glow (start 0):
- **0 stamp**: press = lerp(1.12, 1.0, smoothstep(0, 0.12, T)) (pressed in a little too large, exact a moment
  later); hp = 0.94·h/press; d = −boxD(p, hp); outer = lineD(d, 0.030); inner = lineD(d − 0.13, 0.014); corner blocks:
  c = |p| − (hp − 0.13); corner = fillD(max(|c.x|, |c.y|) − 0.05); lat = lattice(p, max(`Extra.x`, 0.2), 0.008);
  inside = (d ≥ 0.2) × (1 − smoothstep(0.1, 0.5, T)). mask = max(outer, inner, corner, 0.5·lat·inside); teamMix =
  inner; warm = max(corner, `Extra.w` × (1 − smoothstep(0, 0.25, T))); glow = (d ≥ 0) × (1 − smoothstep(0, 0.3, T)) ×
  0.10 × `Extra.w`.
- **1 crack**: g = max(`Extra.x`, 0.15); reach = max(|p.x|/h.x, |p.y|/h.y); lat = lattice(p, g, 0.012); grown =
  (reach ≤ 1.05·smoothstep(0, 0.16, T)); broke = (lat segment ≤ max(`Extra.y`, 0.2) × (1.15 − reach)); middle =
  lineD(boxD(p, (g/2, g/2)), 0.022). mask = max(lat × broke × grown × (0.85 − 0.45·reach), middle); warm = (1 −
  smoothstep(0, 0.55, reach)) × (1 − smoothstep(0.1, 0.7, T)); glow = (1 − smoothstep(0, 0.6, reach)) × (1 −
  smoothstep(0, 0.35, T)) × 0.08.
- **2 circle**: r = |p|/h.x; released = `Extra.x` ≥ 0.5; closing = lerp(1.25, 1.0, smoothstep(0, 0.7, T)), or 1
  when released; rim = lineD((r − closing)·h.x, 0.034); rim2 = lineD((r − 0.93)·h.x, 0.010) when released; sq =
  lineD(boxD(p, 0.66·h.x), 0.018) (the square let into the round); lat = lattice(p, 0.22·h.x, 0.009); field = (r ≤
  0.9) × smoothstep(0.30, 0.75, r) (the middle stays open); wave (released only) = lineD(boxD(p, h.x × lerp(0.1,
  0.92, smoothstep(0, 0.3, T))), 0.03) × (1 − smoothstep(0.2, 0.4, T)) × (r ≤ 0.95): a square wave running out.
  mask = max(rim, rim2, sq × (r ≤ 0.98), wave, lat × field × (0.25, released 0.6)); teamMix = max(rim, rim2); warm
  = max(wave, 0.5·sq); glow = (r ≤ 1) × released × (1 − smoothstep(0, 0.3, T)) × 0.10.
- **3 sector**: half = max(`Extra.x`, 0.1); r = |p|/h.y; ang = atan2(p.x, p.y); inside = (|ang| ≤ half) × (r ≤ 1);
  side = lineD((|ang| − half)·|p|, 0.028) × (0.08 ≤ r ≤ 1); arc = lineD((r − 1)·h.y, 0.030) × (|ang| ≤ half); k =
  floor(5r); laid = (k/5 ≤ 3.5·T); tread = lineD((fract(5r) − 0.5)·h.y/5, 0.012) × inside × laid × (r ≥ 0.15); rib =
  0.5 × lineD(sin(2.5·ang/half × π/2) × |p| × 0.4, 0.008) × inside × (r ≥ 0.4). mask = max(side, arc, tread, rib);
  teamMix = max(side, arc); warm = tread × (k ≥ 3.5); glow = inside × (1 − smoothstep(0, 0.35, T)) × 0.07.
- **4 lane**: sideL = lineD(h.x − |p.x|, 0.026); cap = lineD(h.y − p.y, 0.026) × (|p.x| ≤ h.x) (the far end only);
  v = p.y + h.y; wipe = (v ≤ smoothstep(0, 0.25, T) × 2·h.y + 0.01); s = fract(v/0.9 − Time × `Extra.x`/0.9) (slabs
  0.9 m apart walking away from him); slab = (s ≤ 0.55) × (|p.x| ≤ h.x − 0.10); slab edge = lineD(0.9·min(s, 0.55 −
  s), 0.010) × (s ≤ 0.56) × (|p.x| ≤ h.x − 0.10). mask = max(sideL, cap, 0.7·slab edge, 0.10·slab) × wipe × (edge ≥
  −0.03); teamMix = max(sideL, cap); warm = 0.4·slab edge.
- **5 plaque**: outer = lineD(edge, 0.028); inner = lineD(edge − 0.10, 0.010); lit = lerp(`Extra.x`, `Extra.y`,
  smoothstep(0.15, 0.8, T)); cellW = (2·h.x − 0.4)/5; slot = clamp(floor((p.x + h.x − 0.2)/cellW), 0, 4); cell
  centre c = (−h.x + 0.2 + (slot + 0.5)·cellW, 0); size = min(0.42·cellW, h.y − 0.2); q = (p.x − c.x, c.y − p.y)/size
  (the flames' tips point toward local −Z, away from the camera for an unturned plate); box line = lineD(boxD(q,
  0.92)·size, 0.012); fd = flameD(1.25·q)·size/1.25; on = clamp(lit − slot, 0, 1); flame = max(fillD(fd)·on,
  0.7·lineD(fd, 0.010)). mask = max(outer, inner, 0.8·box line, flame); teamMix = inner; warm = fillD(fd)·on; glow =
  fillD(fd − 0.25·size) × on × 0.12.
- End: mask clamped to 0..1; body = max(mask, glow) × fade; discard below 0.01. Colour = lerp(BONE × 1.1, team ×
  1.3, teamMix); lerp to lerp(CANDLE × 1.9, (1, 0.9, 0.75) × 2.0, 0.4·warm) by warm; where there is no mask the
  colour is CANDLE × 0.9 (colour = lerp(CANDLE × 0.9, colour, mask/max(mask, glow)) where mask > 0.001, else CANDLE
  × 0.9). Figure factor open = lerp(0.1, 1, away from bodies and team rings). Output rgb = colour × body ×
  Intensity × open, alpha = clamp(0.42·mask, 0, 0.5) × fade × open (lines add light and darken the road a little).

### HushFlames: count 44, order 9.02
Shape: the upright quad of HushPanels. Scale = (0.72 × height, height, 1). `P1`: 0 bare, 1 boxed (the sponsor's
pictogram). `Extra.x` seed of the flicker, `.y` share of the life at which it lights (0 = from birth, above 1 =
never), `.z` share at which it goes out (0 = burns to the end).
litTo = `Extra.z` if > 0 else 2. lit = smoothstep(`Extra.y`, `Extra.y` + 0.06, T) × (1 − smoothstep(litTo, litTo +
0.08, T)); when held: 1 if `Extra.y` < 1 else 0. present = smoothstep(0, 0.05, T) × (1 − smoothstep(0.88, 1, T)), 1
when held. scale = Half.y, × 0.72 when boxed; q = M/scale; tip = smoothstep(−0.5, 0.7, q.y); q.x += 0.07·tip·sin(7·
Time + 6.3·seed); q.y −= 0.035·tip·sin(11·Time + 4.1·seed). grow = lerp(0.55, 1, lit). d = flameD((q.x, 0.72·q.y −
0.02)/grow) × grow × scale. body = fillD(d) × lit; heart = fillD(flameD((q.x, 0.72·q.y + 0.14)/(0.52·grow)) ×
0.52·grow·scale) × lit; outline = lineD(d, 0.012) × lerp(0.55, 0, lit) (an unlit flame is its outline); halo =
exp(−max(d, 0)/(0.10·scale + 0.01)) × (1 − fillD(d)) × lit × 0.4 × smoothstep(0, 0.3·Half.x, −boxD(M, Half)) (it
ends inside the quad); frame = lineD(boxD(M, 0.94·Half), 0.016) when boxed.
Colour: lerp(team × 1.2, CANDLE × 1.7, body) (the halo is the team's); lerp to (1, 0.93, 0.80) × 2.3 by heart; lerp
to BONE × 1.1 by max(outline, frame) × (1 − body). a = max(body, halo, outline, 0.9·frame) × present; discard below
0.02; body factor 0.3. Output colour × Intensity × a, alpha a × lerp(0.25, 1, max(body, outline, frame)).

## Files

| File | Registers | Answers to |
|---|---|---|
| `HushKit.cpp` | the kit (`CYBERLANE_REGISTER(Kit, Hush)`) | `G/hushFx/hushKit.ts:20-77`, `cutInLook.ts:6-40` |
| `HushPools.cpp` | `hush:slabs`, `hush:panels`, `hush:leaves`, `hush:chips`, `hush:plates`, `hush:flames` (written HushSlabs, HushPanels, HushLeaves, HushChips, HushPlates, HushFlames in this sheet) and `Shaders/Hush/{Slabs,Panels,Leaves,Chips,Plates,Flames}.ush`; panels, leaves and chips have the shader text of slabs (one `SLAB_FRAG` for the four in the browser, `pools.ts:20-23`), so their three files include the file of slabs and return its function (`Fx.md` 5.3) | `G/hushFx/pools.ts:11-26`, `shaderCommon.ts:11-91`, `slabShader.ts`, `groundShader.ts`, `flameShader.ts`, `palette.ts` |
| `HushLayout.{h,cpp}` | helper, no beat | `G/hushFx/layout.ts:5-115` |
| `HushShapes.{h,cpp}` | helper, no beat | `G/hushFx/shapes.ts:9-168` |
| `HushBasicAttack.cpp` | `hush.basicPrep`, `hush.basicWindup`, `hush.basicRangedRelease`, `hush.basicMeleeRelease`, `hush.basicShot`, `hush.basicHit` | `G/hushFx/basicAttackFx.ts:11-137` |
| `HushLine.cpp` | `hush.castLineAnticipation`, `hush.castLineRelease`, `hush.projectile` | `G/hushFx/lineFx.ts:10-69` |
| `HushCone.cpp` | `hush.castConeAnticipation`, `hush.castConeRelease` | `G/hushFx/coneFx.ts:11-69` |
| `HushArea.cpp` | `hush.castCircleAnticipation`, `hush.castCircleRelease` | `G/hushFx/areaFx.ts:10-49` |
| `HushTarget.cpp` | `hush.castTargetAnticipation`, `hush.castTargetRelease` | `G/hushFx/targetFx.ts:9-39` |
| `HushDash.cpp` | `hush.castMoveAnticipation`, `hush.castMoveRelease`, `hush.dash` | `G/hushFx/dashFx.ts:10-52` |
| `HushSelfCast.{h,cpp}` | `hush.castSelfAnticipation`, `hush.castSelfRelease`; the ultimate of every shape through its header: `CyberlaneHushSelfCastAnticipation`, `CyberlaneHushSelfCastRelease` | `G/hushFx/selfCastFx.ts:10-59` |
| `HushReactions.cpp` | `hush.programHit`, `hush.takeHit`, `hush.kill`, `hush.death` | `G/hushFx/reactionFx.ts:9-72` |
| `HushUplink.cpp` | `hush.uplinkChannel`, `hush.uplinkStart`, `hush.uplinkBreak`, `hush.uplinkDepart`, `hush.uplinkArrive`, `hush.respawn` | `G/hushFx/uplinkFx.ts:13-72`, `hushKit.ts:63-76` |

**Ultimate.** Every cast beat first checks `bUltimate`: an ultimate of any shape, like a Self cast, draws
`CyberlaneHushSelfCastAnticipation` and `CyberlaneHushSelfCastRelease` (ultimate variant) and nothing of the shape's own recipe
(`hushKit.ts:40-57`).

Notation in the recipes: `O` the caster's ground point, `M` the muzzle (ground point and height `M.h`), `A` the aim
point, `T` the target with contact height `th`, `w` = `Windup`; "X + 0.8u, base 0.5" is a ground point and the
height of the shape's foot. "After d s" on a helper means the pieces are born d seconds later (`Delay`).
Helper calls are those of `HushShapes`; what is not written has the defaults given there. `yawAlong(d)` and the
other layout functions are those of `HushLayout`.

## HushLayout.cpp

### AimOf(dx, dy) `layout.ts:18-23`
u = (dx, dy)/length, or (1, 0) for a length below 1e-6; n = (u.y, −u.x); yaw = atan2(u.x, u.y).

### YawAlong(dirX, dirY) `layout.ts:26-28`
atan2(−dirY, dirX): the yaw of an upright quad whose local +X (its long side, or a leaf's free edge) points along
the ground direction.

### FlameRow(centre, axis, spacing) `layout.ts:36-40`
Five ground points on a line through the centre along the normalised axis: centre + axis × (i − 2) × spacing, i =
0 … 4. Every row in the kit uses the axis (1, 0): map x, across the screen.

### FlameTurn(i, order) `layout.ts:48-53`
`together`: 0. `inOrder`: i/4. `outsideIn`: 1 − |i − 2|/2 (the two outer flames 0, the middle one 1).

### LitCount(progress) `layout.ts:56-59`
min(5, 1 + floor(5 × clamp(progress, 0, 1))).

### StrikeWeight(combo, melee) `layout.ts:74-79`
| | step | heavy | scale | steps | recoil m | hit-stop |
|---|---|---|---|---|---|---|
| ranged | combo mod 3 = 0 | no | 1.00 | 3 | 0.045 | 30 ms |
| ranged | 1 | no | 1.08 | 4 | 0.045 | 30 ms |
| ranged | 2 | yes | 1.35 | 5 | 0.08 | 55 ms |
| melee | combo mod 2 = 0 | no | 1.0 | 4 | 0 | 45 ms |
| melee | 1 | yes | 1.3 | 5 | 0 | 60 ms |

### Procession(length, pitch = 0.95) `layout.ts:82-86`
Distances 1.1 + 0.95·i for i = 0 … n − 1, n = max(1, floor((max(length, 1.1) − 1.1)/0.95) + 1).

### WakeSlabHeight(i) `layout.ts:89-91`
max(0.9, 2.1 − 0.3 × (i mod 5)): 2.1, 1.8, 1.5, 1.2, 0.9, then again from 2.1.

### LeafSwing(aimYaw, half, side) `layout.ts:103-107`
along = aimYaw − π/2 (a leaf with this yaw lies along the aim; raising the yaw opens it to his right). from =
along − 0.14·side (crossed a little past the aim), to = along + side × half (the cone's edge on that side); side +1
his right, −1 his left.

### RimPoints(centre, r, count) `layout.ts:110-115`
Point i at angle a = −π/2 + 2π·i/count: centre + r × (cos a, sin a) in (map x, map y); the first lies straight
behind the centre as the camera sees it.

## HushShapes.cpp

All emit with `Team` = the given colour; `Accent` bone unless stated. Random values are uniform in the stated range
per piece.

### FlashShare(life, strength = 1) `shapes.ts:13-15`
min(0.6, 0.07 × strength / max(life, 0.04)): a shape flashes for 0.07 s whatever its life. In every helper below,
"flash" means `Extra.w` = FlashShare(life) (or with the given strength); without it `Extra.w` = 0.

### Slab(life, at, base, w, hgt, depth, yaw, team, overrides) `shapes.ts:21-23`
HushSlabs at (at, base): scale (w, hgt, depth), `ry` yaw, `P1` monolith, `Intensity` 1.1; the recipe may override
any of these (end scale, ease, velocity, picture, intensity, `Extra`).

### Standing(life, at, base, w, hgt, yaw, team, grow, overrides) `shapes.ts:30-34`
Two HushPanels on one axis, one with `ry` = yaw and one with yaw + π/2: scale from (w, hgt, 1) to (w·grow, hgt·grow,
1) (it grows or closes from its foot and its middle axis), `Intensity` 1.15, ease 2.2 unless overridden.

### Flames(points, team, look) `shapes.ts:53-69`
For each of the five points i: HushFlames at (point, base), `Accent` candle, life: scale (0.72·height, height, 1),
`rx` −0.38 (the top leans away from the camera so the flame is seen whole), `P1` 1 if boxed else 0, `Intensity`
(default 1.25), `Extra.x` = 0.37·i + 0.13 × (the point's map x), `Extra.y` = lightOver × FlameTurn(i, lightOrder)
(defaults 0, inOrder), `Extra.z` = outFrom + outOver × FlameTurn(i, outOrder) (default order inOrder, outOver 0), or
0 when no outFrom is given.

### HeldFlame(tag, at, base, height, lit, team, boxed) `shapes.ts:72-85`
One HushFlames, life 0.09, held (`Mode` 1) under `tag`: scale (0.72·height, height, 1), `rx` −0.38, `Intensity`
1.25, `Extra.x` = 0.37·tag, `Extra.y` = 0 if lit else 2 (an outline).

### Chips(at, h, dir, count, team, speed = 4.2, spread = 0.9) `shapes.ts:88-110`
`ScaledCount(count)` HushChips. Each: s = speed × (0.4 … 1.2); size 0.09 … 0.21; life 0.34 … 0.64; at the point ±
0.15 in x and y of the map and ± 0.2 in height; velocity ((dir.x + (±0.5)·spread)·s, 0.4 … 2.6 up, (dir.y +
(±0.5)·spread)·s), constant (no gravity); scale (size, size, 1) to (0.25·size, 0.25·size, 1), ease 1.4; `rz` 0 … π,
spin ±4 rad/s; `P1` frame for every third piece (index mod 3 = 0), monolith for the rest; `Intensity` 1.2; flash.

### Dust(at, radius, count) `shapes.ts:113-132`
`ScaledCount(count)` HushChips, `Team` and `Accent` both bone. Each: angle a 0 … 2π; r = radius × (0.3 … 1.0); size
0.10 … 0.22; life 0.45 … 0.80; at centre + 0.5·r·(cos a, sin a), height 0.1 … 0.3; velocity (1.6·cos a, 0.15 … 0.45
up, 1.6·sin a); scale (size, size, 1) to (1.6·size, 0.3·size, 1), ease 1.6; `P1` frame; `Intensity` 0.7; no flash.

### Embers(at, radius, count, team, life = 1.2, baseY = 0.3) `shapes.ts:135-157`
`ScaledCount(count)` HushChips, `Accent` candle. Each: angle 0 … 2π; r = sqrt(0 … 1) × radius; size 0.05 … 0.10;
life × (0.7 … 1.2); height baseY + 0 … 0.5; velocity (±0.15, 0.45 … 1.15 up, ±0.15); scale size to 0.4·size, ease
1.2; `rz` 0 … π, spin ±1 rad/s; `P1` monolith; `Intensity` 1.5; `Extra.w` = 0.9 (set directly: it glows candle
white for most of its life).

### ImpactFlash(at, h, size) `shapes.ts:160-163`
One HushChips, `Team` and `Accent` candle, life 0.07: scale 0.6·size to 1.5·size, ease 2, monolith, `Intensity`
2.2, `Extra.w` 0.6. And at the same point L(candle, 2.2 + size, 2.4, 0.12, 0.008, 5).

### CandleLight(at, h, radius, peak, life, attack = 0.02, priority = 3) `shapes.ts:166-168`
L(candle, radius, peak, life, attack, priority).

## HushBasicAttack.cpp

`W` = StrikeWeight(`Combo`, melee) with its `scale`, `steps`, `recoil`, `heavy`.

### basicPrep `basicAttackFx.ts:12-17`
p = clamp(`Progress`, 0, 1); size = 0.62 − 0.26p.
- One HushPanels at M, base M.h − size/2, life 0.09, held, tag 1000 + unit: scale (size, size, 1), no yaw, `P1`
  frame, `Intensity` 1.0 + 0.4p, `Extra.x` 0.07.
- At M: HL(candle, 2.0, 0.6p, 0.08; priority 1), tag 1000 + unit.

### basicWindup `basicAttackFx.ts:20-24, 71-77`
releaseIn = `Until` − now.
- Ranged: push along −u, slide 0.035 (heavy 0.06), tilt 0.02 (0.035), as `pushPeakingIn(0.7·releaseIn,
  0.3·releaseIn + 0.05)`: rise = max(0.02, 0.7·releaseIn); life = rise + 0.3·releaseIn + 0.05; attack share =
  rise/life.
- Melee: push along u, slide 0.1, tilt 0.06 (heavy 0.09), as `pushPeakingIn(releaseIn, 0.3)`: rise = max(0.02,
  releaseIn); life = rise + 0.3; attack share = rise/life. And the slab that will fall hangs over the place of the
  blow: Standing(releaseIn + 0.03, O + 1.2u, base 3.3, 0.9·scale, 0.6·scale, yaw, grow 1.0): frame, `Extra.x` 0.08,
  `Intensity` 0.95.

### basicRangedRelease `basicAttackFx.ts:26-53`
- Push the shooter along −u: slide `recoil`, tilt 0.6·`recoil`, life 0.36, attack 0.14. Kick (−u, 1.8 px (heavy
  3.2), 90 ms).
- The stroke: len = 1.5·scale. One HushPanels at M − 0.5·len·u, base M.h − 0.3, life 0.32 (heavy 0.4): scale (len,
  0.72·scale, 1), `ry` = YawAlong(u) (the steps rise toward the muzzle), `P1` steps, `Intensity` 1.2, `Extra.x` =
  `steps`.
- The seal: sealH = 1.8·scale. Standing(0.26 (heavy 0.34), M + 0.28u, base M.h − 0.5·sealH, 0.85·scale, sealH, yaw,
  grow 1.14): frame, `Extra.x` 0.09, flash, ease 3.5.
- Heavy only, after 0.03 s: Standing(0.3, M + 0.8u, base M.h − 0.36·sealH, 0.44, 0.72·sealH, yaw, grow 1.2): grille,
  pitch 0.15, lit share 1, flash, ease 3.5.
- Chips(M, M.h, dir u, 4 (heavy 7), speed 3.4, spread 1.1).
- CandleLight(M + 0.3u, M.h, 2.5 (heavy 3.0), 1.4 (1.8), 0.3, 0.012, 3).

### basicShot `basicAttackFx.ts:59-64`
Every frame at the shot's head H (height h); tag = 6000 + 2·`Id`. Both pieces held, life 0.09.
- HushSlabs at H − 0.45u, base h − 0.3: scale (0.5, 0.6, 0.95), `ry` yaw, monolith, `Intensity` 1.3, tag.
- HushPanels at H − 1.75u, base h − 0.3: scale (1.7, 0.6, 1), `ry` YawAlong(u), steps, `Intensity` 1.2, `Extra.x` 5,
  tag + 1.
- At H: HL(candle, 2.4, 1.2, 0.09; priority 3), tag.

### basicMeleeRelease `basicAttackFx.ts:66-107`
Hammer stop 2.0 m, fall 0.11 s, drop 1.5 m. P = O + 1.2u. Nothing is drawn on the two bodies.
- If not `bStepped`: push along u, slide 0.05, tilt 0.05, life 0.3, attack 0.2.
- Kick ((0, 1), 3.0 px (heavy 4.4), 110 ms).
- The falling slab: Slab(0.11, P, base 3.5, 0.95·scale, 0.8·scale, 0.55·scale, yaw): velocity 13.64 m/s downward
  (1.5/0.11), flash, `Intensity` 1.3.
- Its trail: Standing(0.34, P, base 2.0, 0.8·scale, 2.2, yaw, grow 1.0): light, `Extra.x` 1.2, `Intensity` 1.3.
- After 0.11 s (scheduled):
  - Slab(0.2, P, base 2.0, 0.95·scale, 0.8·scale, 0.55·scale, yaw): height to 0.45·scale, ease 3, `Intensity` 1.2.
  - HushPlates at P, h 0.09, life 1.0 (heavy 1.3): scale (4.6·scale, 1, 4.6·scale), `ry` yaw, crack, `Intensity`
    1.25, pitch 0.34, density 0.6 (heavy 0.8).
  - Two slabs thrown up, side = +1 and −1: Slab(0.5, P + 1.7·side·n, base 0.02, 0.75, hgt, 0.34, yaw): height from
    0.08 to hgt, ease 5, flash, `Intensity` 1.2; hgt = 0.75 (side +1) and 0.60 (side −1), heavy 1.2 and 0.96.
  - Dust(P, 2.2·scale, 9 (heavy 14)).
  - CandleLight(P, h 0.8, 3.4, 1.6 (heavy 2.0), 0.42, 0.012, 3).

### basicHit `basicAttackFx.ts:114-137`
sealW = 0.95·scale (melee 1.15·scale); sealH = 1.3·scale (melee 0.95·scale); P = T − 0.3u.
- Standing(0.28 (heavy 0.36), P, base th − 0.5·sealH (melee th + 0.75: over the head), 1.28·sealW, 1.28·sealH, yaw,
  grow 1/1.28): frame, `Extra.x` 0.1, flash, ease 4 (stamped from a little too large to exact).
- Heavy only: Standing(0.3, P, base th − 0.34·sealH (melee th + 0.9), 0.7·sealW, 0.68·sealH, yaw, grow 1.1): grille,
  pitch 0.16, lit share 1, flash.
- Ranged only: HushPlates at T, h 0.09, life 0.7 (heavy 0.9): scale (1.25·scale, 1, 1.7·scale), `ry` yaw, stamp,
  `Intensity` 1.15, pitch 0.24, heat (`Extra.w`) 1.
- ImpactFlash(P, th (melee th + 0.9), 0.75 (heavy 1.0)).
- Chips(T, th, dir u, 7 (heavy 11), speed 4.2 (5.2)).
- Embers(T, 0.9, 6 (heavy 9), life 1.3, base 0.5).
- CandleLight(P, th, 2.6 (heavy 3.2), 1.6 (2.0), 0.34, 0.012, 4). At T + 0.5u, h 0.4: L(team, 1.8, 0.9, 0.26,
  0.015, 2).
- Push the target along u: slide 0.12 (heavy 0.24), tilt 0.08 (0.16), life 0.22 (0.3), attack 0.2.
- Hit-stop on the target: `W`'s value (30, 55, 45 or 60 ms).

## HushLine.cpp

**Ultimate first** (`HushSelfCast.h`). Each anticipation handler of this file starts with
`if (Beat.bUltimate) { CyberlaneHushSelfCastAnticipation(Fx, Beat); return; }` and each release handler with
`if (Beat.bUltimate) { CyberlaneHushSelfCastRelease(Fx, Beat); return; }`; a per-frame handler (`projectile`,
`dash`) has no such branch.

Rise step 0.022 s; a gate every 0.15 s. len = max(1.5, `Length`); width = max(0.5, `Width`).
Lane(life, intensity): HushPlates at O + 0.5·len·u, h 0.088: scale (width, 1, len), `ry` yaw, lane, `Intensity`,
`Extra.x` 5.

### castLineAnticipation `lineFx.ts:28-33`
- Lane(w + 0.1, 0.9).
- A brace closes on the emitter: Standing(w + 0.04, M, base M.h − 0.45, 1.1, 0.9, yaw, grow 0.62): frame, `Extra.x`
  0.08, ease 2.
- At M: L(candle, 2.2, 0.9, w + 0.1, 0.8·w, 2).
- Push along −u: slide 0.04, tilt 0.025, life w + 0.08, attack 0.85.

### castLineRelease `lineFx.ts:35-57`
- Push along −u: slide 0.07, tilt 0.04, life 0.4, attack 0.14. Kick (−u, 3.6 px, 110 ms).
- Lane(0.7, 1.25).
- Standing(0.34, M + 0.3u, base M.h − 0.95, 0.8, 1.9, yaw, grow 1.12): frame, `Extra.x` 0.1, flash, ease 3.5.
- One HushPanels at M − 0.7u, base M.h − 0.25, life 0.36: scale (1.7, 0.8, 1), `ry` YawAlong(u), steps, `Intensity`
  1.2, `Extra.x` 5.
- The procession: for each distance d = Procession(len)[i], scheduled after 0.022·i s: Slab(0.42, O + d·u, base
  0.02, 0.92·width, tall, 0.5, yaw): height from 0.06 to tall, ease 4, flash, `Intensity` 1.2; tall = 1.15 for even
  i, 0.8 for odd i.
- CandleLight(M, M.h, 3.0, 1.8, 0.36, 0.012, 4). After 0.08 s: CandleLight(O + 0.6·len·u, h 0.7, 3.2, 1.2, 0.4,
  0.05, 2).
- Chips(M, M.h, dir u, 8, speed 5, spread 0.8).
- After 0.1 s: Embers(O + 0.5·len·u, 0.4·len, 6, life 1.0, base 0.2).

### projectile `lineFx.ts:60-69`
Every frame at the shot's place H (height h).
- HushSlabs at H − 0.55u, base h − 0.32, life 0.09, held, tag 5000 + `Id`: scale (0.5, 0.64, 1.1), `ry` yaw,
  monolith, `Intensity` 1.3.
- At H: HL(candle, 2.4, 1.3, 0.09; priority 3), tag 5000 + `Id`.
- A gate, on `bShed` and only when floor(now/0.15) differs from floor((now − 0.03)/0.15): Standing(0.36, H − 0.5u,
  base h − 0.75, 0.9, 1.5, yaw, grow 0.85): frame, `Extra.x` 0.08, `Intensity` 0.95.

## HushCone.cpp

**Ultimate first** (`HushSelfCast.h`). Each anticipation handler of this file starts with
`if (Beat.bUltimate) { CyberlaneHushSelfCastAnticipation(Fx, Beat); return; }` and each release handler with
`if (Beat.bUltimate) { CyberlaneHushSelfCastRelease(Fx, Beat); return; }`; a per-frame handler (`projectile`,
`dash`) has no such branch.

Swing 0.15 s, overshoot 0.1 rad, settle 0.09 s, stand open 0.36 s, leaf height 1.9. reach = max(1.5, `Radius`);
half = `AngleDegrees` × π/360.
Sector(life, intensity): HushPlates at O, h 0.088: scale (2·reach, 1, 2·reach), `ry` yaw, sector, `Intensity`,
`Extra.x` half.
Leaf(life, length, yaw0, turn): HushLeaves at O + 0.35u, base 0.02: scale (length, 1.9, 1), `ry` yaw0, yaw spin
turn/life rad/s, door, `Intensity` 1.2.

### castConeAnticipation `coneFx.ts:33-48`
- Sector(w + 0.1, 0.85).
- Leaves of length 0.94·reach. swingFor = min(0.15, w); crossedFor = w − swingFor. For side = +1 and −1: (from,
  to) = LeafSwing(yaw, half, side); past = to + 0.1·side.
  - now, only if crossedFor > 0.02: Leaf(crossedFor, from, turn 0) (crossed in front of him).
  - scheduled at now + crossedFor: Leaf(swingFor, from, turn past − from) (it swings and is open on the release).
  - scheduled at now + w: Leaf(0.09, past, turn to − past) (it settles back).
  - scheduled at now + w + 0.09: Leaf(0.36, to, turn 0) (it stands, then is taken down in blocks).
- At O + 0.6u, h 1.2: L(candle, 2.2, 0.8, w + 0.1, 0.8·w, 2).

### castConeRelease `coneFx.ts:51-69`
- Push along u: slide 0.08, tilt 0.05, life 0.42, attack 0.2. Kick (u, 4.0 px, 110 ms).
- Sector(0.75, 1.25).
- For side = +1 and −1, e = (sin(yaw + side·half), cos(yaw + side·half)) (the cone's edge): CandleLight(O +
  0.6·reach·e, h 1.0, 2.6, 1.4, 0.45, 0.02, 2); Chips(O + 0.8·reach·e, h 1.2, dir e, 4, speed 3.5, spread 0.8).
- Chips(O + 0.5·reach·u, h 1.0, dir u, 8, speed 5.5, spread 1.6).
- Dust(O + 0.6·reach·u, 0.5·reach, 8).
- Embers(O + 0.6·reach·u, 0.45·reach, 10, life 1.4, base 0.3).
- CandleLight(O + 0.8u, h 1.2, 3.2, 1.8, 0.36, 0.012, 4).

## HushArea.cpp

**Ultimate first** (`HushSelfCast.h`). Each anticipation handler of this file starts with
`if (Beat.bUltimate) { CyberlaneHushSelfCastAnticipation(Fx, Beat); return; }` and each release handler with
`if (Beat.bUltimate) { CyberlaneHushSelfCastRelease(Fx, Beat); return; }`; a per-frame handler (`projectile`,
`dash`) has no such branch.

Hang 2.7 m, fall 0.09 s. R = max(0.8, `Radius`).
Grille(life, size, y, vy, lit, held): one HushPanels laid flat: at (A.x, A.y + size/2) with its foot at height y
(the quad then lies centred on A), scale (size, size, 1), `rx` −π/2, vertical velocity vy, grille, `Intensity`
1.1, `Mode` 1 if held, `Extra` = (size/7, lit, 0.8, held ? 0 : FlashShare(life)).

### castCircleAnticipation `areaFx.ts:20-27`
- HushPlates at A, h 0.088, life w + 0.08: scale (2R, 1, 2R), circle, `Intensity` 0.95, `Extra.x` 0 (the ring
  closes from 1.25 R to R).
- Grille(w + 0.01, 1.25·R, 2.7, 0, lit 0.25, held): it hangs dark above the aim point (held here only switches
  off stamp-in and dissolve; it is emitted once, without a tag).
- At A, h 1.6: L(candle, R + 1.2, 0.8, w + 0.12, 0.8·w, 2).
- Push along u: lift 0.05, life w + 0.06, attack 0.85.

### castCircleRelease `areaFx.ts:29-49`
- Push along u: tilt 0.07, slide 0.04, life 0.45, attack 0.18. Kick ((0, 1), 5.2 px, 130 ms).
- Grille(0.09, 1.25·R, 2.7, 28.67 m/s downward ((2.7 − 0.12)/0.09), lit 1, not held) (flash share 0.6).
- After 0.09 s (scheduled):
  - HushPlates at A, h 0.09, life 1.4: scale (2R, 1, 2R), circle, `Intensity` 1.3, `Extra.x` 1.
  - HushPlates at A, h 0.092, life 1.1: scale (1.7R, 1, 1.7R), crack, `Intensity` 1.0, pitch 0.22·R, density 0.35.
  - Four posts at A + 0.66·R × (sx, sy), (sx, sy) = (−1, −1), (1, −1), (−1, 1), (1, 1) in map axes: Slab(0.6, base
    0.02, 0.3, hgt, 0.3, yaw 0): height from 0.08 to hgt, ease 4, flash, `Intensity` 1.2; hgt = 1.5 for the two
    behind (sy = −1), 0.5 for the two toward the camera.
  - Flames(RimPoints(A, R, 5)): height 0.95, base 0.05, life 1.25, lightOver 0.16 inOrder, outFrom 0.62, outOver
    0.22 inOrder.
  - Dust(A, 1.1·R, 14). After a further 0.1 s: Embers(A, R, 9, life 1.3, base 0.25).
  - CandleLight(A, h 1.0, R + 1.8, 2.1, 0.55, 0.012, 4). At A, h 0.5: L(team, R + 0.8, 1.0, 0.4, 0.02, 2).

## HushTarget.cpp

**Ultimate first** (`HushSelfCast.h`). Each anticipation handler of this file starts with
`if (Beat.bUltimate) { CyberlaneHushSelfCastAnticipation(Fx, Beat); return; }` and each release handler with
`if (Beat.bUltimate) { CyberlaneHushSelfCastRelease(Fx, Beat); return; }`; a per-frame handler (`projectile`,
`dash`) has no such branch.

Lock 1.25 wide, 2.0 high.

### castTargetAnticipation `targetFx.ts:13-20`
- Standing(w + 0.03, A, base 0.05, 2.0, 2.5, yaw, grow 0.625): frame, `Extra.x` 0.1, ease 2.4 (it closes to 1.25 ×
  1.5625).
- Flames(FlameRow(A, (1, 0), 0.3)): height 0.36, base 2.42, life w + 0.3, lightOver 0.95·w/(w + 0.3) inOrder,
  outFrom 0.9.
- Push the caster along u (the bow): tilt 0.1, life w + 0.16, attack 0.6.
- At A, h 1.4: L(candle, 2.4, 0.9, w + 0.1, 0.9·w, 2).
- One HushPanels at M, base M.h − 0.25, life w + 0.03: scale (0.5, 0.5, 1) to (0.32, 0.32, 1), no yaw, frame,
  `Extra.x` 0.06, `Intensity` 1.1.

### castTargetRelease `targetFx.ts:22-39`
dist = distance O to A.
- Kick (u, 3.6 px, 100 ms). Push along −u: slide 0.05, tilt 0.03, life 0.34, attack 0.15.
- Standing(0.4, A, base 0.05, 1.25, 2.0, yaw, grow 1.05): frame, `Extra.x` 0.1, flash, `Intensity` 1.3, ease 3.
- Standing(0.32, A, base 0.3, 1.0, 1.44, yaw, grow 1.0): grille, pitch 0.2, lit share 1, flash.
- HushPlates at A, h 0.09, life 0.9: scale (1.9, 1, 1.9), `ry` yaw, stamp, `Intensity` 1.25, pitch 0.27, heat 1.
- If dist > 1.6: HushPlates at the midpoint of O and A, h 0.088, life 0.4: scale (0.34, 1, dist − 1.4), `ry` yaw,
  lane, `Intensity` 1.1, `Extra.x` 9.
- Chips(A, h 1.1, dir u, 9, speed 4.5).
- After 0.08 s: Embers(A, 0.9, 6, life 1.0, base 0.5).
- CandleLight(A, h 1.2, 3.0, 2.0, 0.4, 0.012, 4). CandleLight(M, M.h, 2.2, 1.2, 0.26, 0.012, 2).

## HushDash.cpp

**Ultimate first** (`HushSelfCast.h`). Each anticipation handler of this file starts with
`if (Beat.bUltimate) { CyberlaneHushSelfCastAnticipation(Fx, Beat); return; }` and each release handler with
`if (Beat.bUltimate) { CyberlaneHushSelfCastRelease(Fx, Beat); return; }`; a per-frame handler (`projectile`,
`dash`) has no such branch.

Keeps per unit: the number of wake slabs dropped in the running dash and when the last one was dropped.

### castMoveAnticipation `dashFx.ts:14-22`
len = `DashLength`.
- HushPlates at O + 0.5·len·u, h 0.088, life w + 0.45: scale (1.3, 1, len), `ry` yaw, lane, `Intensity` 1.05,
  `Extra.x` 7.
- The gate: Standing(w + 0.4, O + 0.7u, base 0.02, 1.5, 2.4, yaw, grow 1.06): frame, `Extra.x` 0.12, flash.
- Push along u, starting at now + w: tilt 0.1, life 0.42, attack 0.25.
- Kick (u, 3.2 px, 110 ms).
- CandleLight(O, h 1.1, 2.6, 1.4, w + 0.3, 0.02, 3).

### castMoveRelease `dashFx.ts:25-37`
E = O + `DashLength`·u.
- Chips(O + 0.7u, h 1.1, dir u, 10, speed 5.5, spread 1.2). Dust(O, 1.2, 8).
- After 0.1 s (scheduled): HushPlates at E, h 0.09, life 0.9: scale (2.0, 1, 2.0), `ry` yaw, crack, `Intensity`
  1.2, pitch 0.3, density 0.6; Dust(E, 1.3, 10); Embers(E, 1.0, 5, life 1.0, base 0.3); CandleLight(E, h 0.9, 2.8,
  1.5, 0.4, 0.015, 3).

### dash `dashFx.ts:40-52`
Every frame at the figure's place X.
- At X, h 1.1: HL(candle, 2.6, 1.2, 0.1; priority 3), tag 2000 + unit.
- On `bEmit`: if the unit has no run or its last slab is older than 0.25 s, the count starts at 0. hgt =
  WakeSlabHeight(count). Slab(0.62, X − 0.9u, base 0.02, 1.5, hgt, 0.5, yaw of u): height from 0.5·hgt to hgt, ease
  4, flash, `Intensity` 1.2. Then count + 1 and the time is stored. No speed lines.

## HushSelfCast.cpp

Crown height 2.62 (he stands 2.3 m). Values: self cast, ultimate in brackets. Everything tall stands behind him
(map −y); the area itself stays open.

**Declarations (`HushSelfCast.h`).** The two recipes of this section as functions, for `HushLine.cpp`,
`HushCone.cpp`, `HushArea.cpp`, `HushTarget.cpp`, `HushDash.cpp` and this file's own handlers; "ultimate" in a
recipe is `Beat.bUltimate` (`hushKit.ts:42, 51` pass the cast's flag). They read `Origin` (O), `Windup` (w),
`Radius`, `Team` and `Source` of the beat.
```cpp
#pragma once
#include "CyberlaneFxRuntime.h"

/** The recipe "castSelfAnticipation" of fx/hush.md for this cast: the self values, or the ultimate's if Beat.bUltimate. */
void CyberlaneHushSelfCastAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
/** The recipe "castSelfRelease" of fx/hush.md for this cast (R from Beat.Radius), likewise. */
void CyberlaneHushSelfCastRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat);
```
`hush.castSelfAnticipation` and `hush.castSelfRelease` are these two functions, registered as they are.

### castSelfAnticipation (also the anticipation of every ultimate) `selfCastFx.ts:14-20`
- Standing(w + 0.05, O, base 0.02, 2.1 (2.6), 2.9, yaw 0, grow 0.6 (0.5)): frame, `Extra.x` 0.12, ease 2.2.
- Flames(FlameRow(O, (1, 0), 0.34)): height 0.4, base 2.62, life w + 0.14, lightOver 0.95·w/(w + 0.14) inOrder.
- Push, direction (0, −1): tilt 0.03, life w + 0.1, attack 0.9.
- At O, h 1.6: L(candle, 2.8 (3.4), 0.9 (1.2), w + 0.2, 0.8·w, 3).

### castSelfRelease (also the release of every ultimate) `selfCastFx.ts:23-59`
R = max(2.6, `Radius`), with a `Radius` of 0 taken as 2.8. hold = 0.8 (1.25).
- Push, direction (0, 1): tilt 0.04, lift 0.03, life 0.5, attack 0.2. Kick ((0, 1), 4.2 (6.5) px, 120 (160) ms).
- The frame he stood in opens: Standing(0.3, O, base 0.02, 1.3, 2.9, yaw 0, grow 1.9): frame, `Extra.x` 0.12, flash,
  ease 3.5.
- HushPlates at O, h 0.09, life hold + 0.5: scale (2R, 1, 2R), circle, `Intensity` 1.3, `Extra.x` 1.
- Five monoliths behind him: spacing = min(1.5, 1.7·R/4); row = FlameRow(O + (0, −min(0.72·R, 2.6)), (1, 0),
  spacing). For i = 0 … 4: mid = 1 − |i − 2|/2; hgt = 1.3 + 0.6·mid (ultimate 2.3 + 1.2·mid), so 1.3, 1.6, 1.9,
  1.6, 1.3 (2.3, 2.9, 3.5, 2.9, 2.3); scheduled after 0.045·|i − 2| s (the middle first):
  - Slab(hold, point, base 0.02, 0.6 (0.9), hgt, 0.5, yaw 0): height from 0.1 to hgt, ease 5, flash, `Intensity`
    1.2.
  - A further 0.06 s later one HushFlames at the point, base hgt + 0.02, life hold − 0.06, `Accent` candle: scale
    (0.504, 0.7, 1) (ultimate (0.792, 1.1, 1)), `rx` −0.38, bare, `Intensity` 1.35, `Extra` = (0.37·i, 0.08, 0.8 +
    0.03·i, 0).
  - CandleLight(point + (0, 0.5), h 0.6·hgt, 3.0, 1.0 (1.5), hold, 0.03, 2).
- The lights over his own head flare and go out from the outside in: Flames(FlameRow(O, (1, 0), 0.38)): height
  0.56, base 2.62, life 0.7, lit from birth, outFrom 0.45, outOver 0.3 outsideIn, intensity 1.5.
- Ultimate only: after 0.05 s HushPlates at O, h 0.092, life 1.2: scale (1.8R, 1, 1.8R), crack, `Intensity` 1.0,
  pitch 0.25·R, density 0.3; Chips(O, h 1.2, dir (0, 0), 16, speed 6.5, spread 2.0).
- Dust(O, R, 10 (18)). After 0.15 s: Embers(O, 0.9·R, 10 (22), life 1.2 (1.8), base 0.3).
- CandleLight(O, h 1.4, R + 2.2, 1.8 (2.6), 0.56 (0.875), 0.012, 5). At O, h 0.5: L(team, R + 0.8, 1.1, 0.5, 0.02,
  3).

## HushReactions.cpp

### programHit `reactionFx.ts:10-26`
down = the Program's shape is `circle` or `nova` (area casts press down). w = 1.0 (down 1.3); h = 1.25 (down 0.8).
P = T − 0.25u.
- Standing(0.3, P, base th − 0.5·h, 1.25·w, 1.25·h, yaw, grow 0.8): frame, `Extra.x` 0.09, flash, ease 4.
- Ultimate only: one HushFlames at T, base th + 0.95, life 0.6, `Accent` candle: scale (0.4, 0.55, 1), `rx` −0.38,
  bare, `Intensity` 1.3, `Extra` = (0.61 × target id, 0, 0.7, 0).
- ImpactFlash(P, th, 0.7 (ultimate 0.95)).
- Chips(T, th, dir u (down: (0, 0)), 6 (ultimate 9), speed 4.2, spread 0.9 (down 2)).
- Embers(T, 0.8, 5 (ultimate 8), life 1.3, base 0.5).
- CandleLight(P, th, 2.6, 1.5 (ultimate 1.9), 0.32, 0.012, 4).
- Push the target along u: slide 0.16 (down 0.06), tilt 0.1, life 0.26, attack 0.2.
- Hit-stop on the target: 40 ms (ultimate 55 ms).

### takeHit `reactionFx.ts:32-47`
u = direction attacker to him; every `Team` here is the attacker's colour; S his struck point at height sh. G = S
− 0.72u (between him and the blow). hgt = 1.45 (heavy 1.9).
- The guard slab: Slab(0.32 (heavy 0.42), G, base 0.12, 1.0 (1.25), hgt, 0.16, yaw): height from 0.85·hgt to hgt,
  ease 4, `Extra.z` 0.75, flash, `Intensity` 1.15.
- Heavy only: HushPlates at G, h 0.09, life 0.7: scale (1.5, 1, 0.9), `ry` yaw, crack, `Intensity` 1.0, pitch 0.22,
  density 0.5; Dust(G, 0.8, 5).
- ImpactFlash(G, sh, 0.55 (heavy 0.8)).
- Chips(G, sh, dir −u, 4 (heavy 7), speed 3.2, spread 1.3). Embers(G, 0.6, 3 (heavy 5), life 1.1, base 0.6).
- CandleLight(G, sh, 2.2, 1.0 (heavy 1.4), 0.28, 0.012, 2).
- Push him along u: slide 0.025 (heavy 0.05), tilt 0.015 (0.03), life 0.3, attack 0.18.

### kill `reactionFx.ts:53-59`
V where the opponent fell; life 1.9. Quiet and low on purpose: no burst.
- HushPlates at V + (0, +0.2), h 0.09, life 1.9: scale (3.2, 1, 1.15), no yaw, plaque, `Intensity` 1.2, `Extra` =
  (5, 0): five candles lit that go out.
- Flames(FlameRow(V + (0, −0.75), (1, 0), 0.56)): height 0.62, base 0.08, life 1.9, lit from birth, outFrom 0.2,
  outOver 0.55 inOrder.
- After 0.4 s: Embers(V + (0, −0.6), 1.3, 8, life 1.8, base 0.5).
- CandleLight(V + (0, −0.3), h 0.9, 3.2, 1.3, 1.52, 0.08, 3).

### death `reactionFx.ts:65-72`
S where he fell; life 2.2.
- A headstone behind him: Slab(2.2, S + (0, −1.35), base 0.02, 1.5, 1.7, 0.3, yaw 0): height from 0.1 to 1.7, ease
  3, `Intensity` 1.0, no flash.
- Flames(FlameRow(S + (0, −1.3), (1, 0), 0.3)): height 0.42, base 1.76, life 2.2, lit from birth, outFrom 0.3,
  outOver 0.4 outsideIn.
- HushPlates at S + (0, +1.25), h 0.09, life 2.2: scale (3.0, 1, 1.0), plaque, `Intensity` 1.0, `Extra` = (5, 0).
- After 0.3 s: Embers(S + (0, −1.2), 1.0, 9, life 2.0, base 1.2).
- CandleLight(S + (0, −0.8), h 1.2, 3.4, 1.2, 1.54, 0.1, 3).

## HushUplink.cpp

Box 1.7 m. Tags from 3000 + 8·unit. Mote interval: 0.2 − 0.11·`Progress` − 0.05·`Anticipation` seconds. Height of
the row of lights (`focus`): with socket `socket_head_top`, max(1.5, the socket's height) + 0.45 (the lights
follow his head down into the vigil on one knee); without it 2.62.

### uplinkChannel `uplinkFx.ts:27-43`
p = `Progress`, ant = `Anticipation`, X his place, tag = 3000 + 8·unit. side = 1.7 × (1 − 0.3·ant); hgt = 1.2 +
2.1p + 0.6·ant. All held, life 0.09, redrawn every frame.
- HushSlabs at X, base 0.02: scale (side, hgt, side), light, `Intensity` 0.85 + 0.5p + 0.5·ant, `Extra.x` 0.6 +
  0.8p, tag.
- HushSlabs, same place and scale: frame, `Intensity` 0.9 + 0.4·ant, tag + 1.
- HushPlates at X, h 0.088: scale (side + 0.9, 1, side + 0.9), stamp, `Intensity` 0.9 + 0.5p, pitch 0.3, tag + 2.
- Five lights, i = 0 … 4: HeldFlame(tag + 3 + i, X + ((i − 2) × 0.32, 0), base focus, height 0.4 + 0.1·ant, lit
  if i < LitCount(p), boxed).
- At X, h 1.3: HL(candle, 3.0, 0.7 + 0.9p + 0.6·ant, 0.1; priority 3), tag.
- On `bMote`: Embers(X, 0.45·side, 2, life 1.1, base 0.15).

### uplinkDepart `uplinkFx.ts:46-53`
- Slab(0.34, X, base 0.02, 1.19, 3.9, 1.19, yaw 0): scale to (0.12, 9, 0.12), ease 3.4, light, `Intensity` 1.9,
  `Extra.x` 1.6 (the box draws in to a line of light that goes up).
- Slab(0.3, X, base 0.02, 1.19, 3.9, 1.19, yaw 0): scale to (0.2, 7, 0.2), ease 3.4, frame, flash.
- HushPlates at X, h 0.09, life 1.1: scale (2.6, 1, 2.6), stamp, `Intensity` 1.3, pitch 0.3, heat 1.
- Flames(FlameRow(X, (1, 0), 0.32)): height 0.5, base 2.9, life 0.5, lit from birth, outFrom 0.3 (together),
  boxed, intensity 1.5.
- After 0.1 s: Embers(X, 0.9, 12, life 1.5, base 0.4).
- CandleLight(X, h 1.6, 4.0, 2.4, 0.5, 0.012, 5).

### uplinkArrive and respawn `uplinkFx.ts:56-64`
The same recipe for both beats (`respawn` on the base pad).
- Slab(0.95, X, base 0.02, 0.14, 8, 0.14, yaw 0): scale to (1.7, 3.2, 1.7), ease 4, light, `Intensity` 1.7,
  `Extra.x` 1.5.
- Slab(0.95, X, base 0.02, 0.3, 6, 0.3, yaw 0): scale to (1.7, 3.2, 1.7), ease 4, frame, flash.
- HushPlates at X, h 0.09, life 1.2: scale (2.6, 1, 2.6), stamp, `Intensity` 1.3, pitch 0.3, heat 1.
- After 0.12 s: Flames(FlameRow(X, (1, 0), 0.36)): height 0.5, base 2.9, life 1.5, lightOver 0.25 inOrder, outFrom
  0.8, boxed.
- After 0.1 s: Dust(X, 1.3, 10). After 0.15 s: Embers(X, 1.0, 8, life 1.3, base 0.3).
- CandleLight(X, h 1.6, 4.0, 2.2, 0.6, 0.02, 5).

### uplinkBreak and uplinkStart `uplinkFx.ts:67-72`, `hushKit.ts:67-71`
The same recipe for both beats (see Unsettled: the kit draws the break for every transition that is neither a
departure nor an arrival, so also at the start of a channel).
- Slab(0.36, X, base 0.02, 1.7, 2.2, 1.7, yaw 0): frame, flash with strength 0.6 (`Extra.w` = 0.1167) (the box
  comes down in blocks).
- Flames(FlameRow(X, (1, 0), 0.32)): height 0.4, base 2.9, life 0.4, lit from birth, outFrom 0.05, boxed.
- Chips(X, h 1.4, dir (0, 0), 10, speed 3.2, spread 2).
- CandleLight(X, h 1.3, 2.8, 1.0, 0.3, 0.012, 2).

## Fixed and free

- `HushKit.cpp`: fixed: accent, socket, the five replaced effects, cut-in image, tag, accent, focus, the glyph's
  shapes. Free: nothing.
- `HushPools.cpp` and shaders: fixed: the six shapes, counts, draw order, every width given in metres (edges 5 cm,
  inlay, lattice pitches, 17 cm blocks), the two-pixel floor of lines, the colours of stone, bone, bronze and
  candle and where the team colour goes, flash 0.07 s, how shapes arrive and are taken down, the factors over
  figures, the open middle of the round mark. Free: real lighting and material response of the stone and bronze
  (it may be a lit surface instead of flat tones), soft shadow of slabs on the road, glow of lit openings and
  flames, flicker of flames, depth fade of road marks.
- `HushLayout.cpp`: fixed: all of it (pure numbers). Free: nothing.
- `HushShapes.cpp`: fixed: sizes, speeds, lives and counts of chips, dust and embers; that all debris is square
  and nothing pointed flies; crossed pairs for standing frames; the flame lean. Free: more chips, dust and embers
  than the stated count at high quality, tumbling in three axes, gravity on chips.
- `HushBasicAttack.cpp`: fixed: the weight table, sizes, heights (hammer stop 2.0 m, nothing on the two bodies in
  melee), timings (fall 0.11 s), pushes, kicks, hit-stop. Free: secondary dust, light strength in candela.
- `HushLine.cpp`: fixed: lane at the rules' exact length and width, procession distances and rise step, gate
  rhythm, slab heights. Free: extra debris.
- `HushCone.cpp`: fixed: sector at the exact angle and reach, the four phases of the leaves and their times, leaf
  height, open panels. Free: shading of the bronze.
- `HushArea.cpp`: fixed: exact radius, grille height and fall time, nothing solid inside the area, post places and
  heights, the five rim flames and their order. Free: dust density.
- `HushTarget.cpp`: fixed: lock size, the count-in of the five lights tied to the wind-up, the bow. Free: glow.
- `HushDash.cpp`: fixed: gate, wake slab sizes, heights and the 30 ms pace (the beat's `bEmit`), no speed lines.
  Free: dust behind him.
- `HushSelfCast.cpp`: fixed: monolith places behind him, heights, delays, hold times, exact radius on the road,
  kick. Free: how the flames light the monoliths.
- `HushReactions.cpp`: fixed: sizes, the attacker's colour on the guard slab, the quiet kill and death (no burst),
  plaque and headstone places, orders in which lights go out. Free: glow, extra embers.
- `HushUplink.cpp`: fixed: box size and growth, lights lit per fifth, tags, the three transition pictures. Free:
  ember density above the interval at high quality, the light inside the box.

## Unsettled

Limits of the browser kit:
- Timing against his clips (fire at 0.20 s, hit at 0.25 s, cast markers) is unmeasured; the effects hang on the
  game's events.
- Flat frames (seals, lock frames, gates) are thin at 28 m; every line has a floor of about two pixels, unchecked
  at that distance.
- The candle light on the road is strong: a hit turns the wet road orange for a third of a second; it may be too
  much in a fight of several of his hits.
- Ultimate: the lattice cracks over the area are busy at 19 m; the two outer monoliths can cover a unit standing
  2 to 3 m behind him.
- Cone: while the leaves swing they pass over the targets (now as frame and rails with open panels, no flash).
- Death: slab and plaque assume he lies where he fell; his clip ends prone about 1 m ahead, so the plaque (1.25 m
  toward the camera) can lie under his legs. The beat is not given his facing.
- Frame time is unmeasured; two single stalls (Uplink, teleport) are unexplained.
- The wake counter per unit is never cleared between matches.
- Whether the older layer's trail timings fit his new clips is open.
- The shot in flight is his slab and the ranged wind-up fires; the build's respawn column, basic impact and
  telegraph fill are off for him.

Code against its own comments (the code holds):
- `hushKit.ts:67-71`: any Uplink transition that is not a departure or an arrival draws the break, so the start
  of a channel draws the break picture (box frame taken down, lights out, chips) under the channel's first frame.
  The sheet registers `hush.uplinkStart` with it, as the browser game does.
- The leaves swing in 0.15 s (`coneFx.ts:12`).
- `lineFx.ts:64-65` says a gate is left at every third 30 ms tick; with 0.15 s it is every fifth.
- `lineFx.ts:1-2` says the procession sinks again; the slabs are taken down in blocks from the top (the shader's
  leaving), they do not sink.
- `selfCastFx.ts:51` says the ultimate lays the grille over the whole area and then the cracks; only the crack
  plate is drawn.
- `reactionFx.ts:62` says his five lights go out together; they go out from the outside in over 0.4 of the life.
  `reactionFx.ts:50-51` says the five flames stand above the plaque; they stand on the road 0.75 m behind the
  victim's place (base 0.08), the plaque lies 0.2 m in front of it.
- `uplinkFx.ts:3-4` says the five lights are lit at once on arrival; they light one after the other over the
  first quarter of 1.5 s, 0.12 s after the box.
- `slabShader.ts:7-8` says a held shape is refreshed every frame; the hanging grille of the area cast is held and
  emitted once.
- Lift: 5 cm on the area cast, and 3 cm on the self cast's release.
- The profile of the older layer's trails still has widths 0.18 and 0.17; the trails are not drawn because the kit
  replaces them.
- `palette.ts:9` declares oxblood `#a3202f`; nothing uses it. The `Accent` colours passed to the pools are not
  read by the three shaders.
