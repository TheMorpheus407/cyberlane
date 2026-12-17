# Shared effects and the runtime's numbers

Sheet for `Private/Runtime/` and `Private/Shared/` of `CyberlaneFx` (frame: `../Fx.md`, sections 4, 5 and 7).
Reference: the browser client, `G/` = `packages/client/src/game/`. Every `file:line` points there unless
it names another root.

**Units and axes.** Metres, seconds, radians, as in the code; colours as hex sRGB. The files convert to Unreal
(`CyberlaneCoords`: centimetres, degrees). Map axes: x east, y south, height up. The browser's scene axes are
(x, height, z) with z = map y; a shape's own axes are written the same way: local +X to the side, +Y up, +Z
forward. A yaw `ry` turns +Z towards map (sin ry, cos ry); the kits' yaw of an aim is atan2(u.x, u.y). Ground axes
of a recipe: `u` the aim's unit vector, `n` = (u.y, −u.x). Team colours: A `#ff4f9a`, B `#d8f53a`, neutral
`#e9edf4` (`G/colors.ts:3`). `CORE_WHITE` = `#fff3e2`, SUDO's apricot `#ffb482` (`G/sudoFx/fxKit.ts:89-91`).

Where this sheet and `Fx.md` disagree on a number, this sheet says which holds (see "Unsettled").

## Runtime numbers

### MeshPools.{h,cpp}
`G/sudoFx/meshEngine.ts:83-92, 183-337`; `G/sudoFx/instancedShader.ts`; `G/sudoFx/fxKit.ts:27-68, 98`

**Slot choice** (`meshEngine.ts:83-92`), in this order:
1. `Tag` ≠ 0 and a live instance of the pool has the same tag: that instance (it is refreshed: every number below
   is overwritten, its birth becomes now, so a held instance expires `Life` after its last refresh).
2. the first slot that is not live, in slot order;
3. the live slot with the earliest birth (the oldest is overwritten).

**Start of an instance** (`meshEngine.ts:183-213`): birth = `Now + Delay`; life = max(0.04, `Life`). Defaults:
velocity 0; `Scale0` = 1 on x, and y and z default to `Scale0.x`; each component of `Scale1` defaults to the same
component of `Scale0`; rotation and spin 0; `P1` 0; `Intensity` 1.8; `Mode` 0; `Extra` (0, 0, 0, 0); `Ease` 2.2;
no tag, no anchor, no aim, no billboard. Colours are converted from sRGB hex to linear.

**Per frame** (`meshEngine.ts:216-337`), with `now` the effect clock:
- raw age = (now − birth) / life. The instance ends when raw age ≥ 1. It is also dropped when
  now − birth < −0.25 (`CLOCK_SLACK`): an instance born up to 0.25 s in the future is kept and drawn at t = 0
  (events are stamped a frame or two ahead of the frame clock); one born further ahead is stale.
- t = max(0, raw age); e = 1 − (1 − t)^`Ease`; elapsed = max(0, now − birth).
- position = `At` + `Velocity` × elapsed (linear, no easing). With an anchor: the socket's world position is
  added; if the socket does not answer this frame, the last answer is kept (before the first answer: `AnchorStart` of the mesh, the anchor
  position given at the start, default (0, 0, 0)).
- scale = `Scale0` + (`Scale1` − `Scale0`) × e, per component.
- rotation, three cases:
  - plain: Euler angles `rx + vrx·elapsed`, `ry + vry·elapsed`, `rz + vrz·elapsed`, linear in time, applied in
    the order "YXZ": the matrix is R_y(yaw) · R_x(pitch) · R_z(roll), so roll about the shape's own +Z first,
    then pitch about X, then yaw about the vertical.
  - aim (`Aim` set): d = `Aim` − position, flat = hypot(d.x, d.z); pitch = −atan2(d.height, flat), yaw =
    atan2(d.x, d.z), roll = `rz + vrz·elapsed`; the z scale is multiplied by |d| (so a shape that runs from z = 0
    to z = 1 ends at the aim point when its z scale is 1).
  - billboard: the camera's orientation, then a roll of `rz + vrz·elapsed` in the screen plane.
- per-instance data for the material: `T` = t; `P1`; `Intensity` × (0.72 + 0.28 × budget); `Mode`; `Extra`;
  `Team`; `Accent`. For a ground-fade pool the fourth value is not `Mode` but
  min(1, (1 − t) × 2.4) × budget (so it is 1 until t = 0.583 and then falls linearly to 0). `Fx.md` 5.2 leaves the
  "× budget" out; the code holds.
- shader time = now mod 600 s.
- Within a pool the live instances are drawn back to front (by squared distance of the instance position to the
  camera). Between pools the draw order of the table below holds (lower first).
- Material state of every pool: premultiplied alpha (source factor one, destination one minus source alpha), no
  depth write, depth test on, two-sided, translucent.
- The browser culled instances against the view frustum with a sphere (radius 2.5 × largest scale + 4 m; for an
  aimed instance half its length + 2 × max(sx, sy) + 4 m around the midpoint). Free; culled instances still count
  as live for the budget.
- The return value "live instances" (all pools) feeds the budget.

**Naming of the two free shader numbers.** The browser's instance carries `p1` (second value) and `p3` (fourth
value). In this sheet and in the `.ush` files `P1` is the browser's `p1` and `Mode` is the browser's `p3`. The
shared shaders do not use them alike; the table says which is which:

| Shader | `P1` (browser p1) | `Mode` (browser p3) | `Extra` |
|---|---|---|---|
| STROKE | flow speed | variant 0 slash, 1 ribbon, 2 wake, 3 sweep | w > 0.5: cut towards the camera at map y = Extra.y + Extra.z |
| SPINNER | spin phase 0..1 | 0 burst, 1 continuous, 2 gold | x: pane opacity 0..1 |
| STARBURST | unused | unused | unused |
| VOLUME | look: 0 dome, 1 column continuous, 2 column burst | strength 0..1 of look 1 | unused |
| BEAM | look: 0 held lance, 1 snap that collapses | unused | unused |
| GROUND_SEAL | look 0..5 | replaced by the ground fade | per look, below |

**Declarations (`Runtime/MeshPools.h`).** Used by `CyberlaneFxRuntime.cpp` (`FCyberlaneFxRuntime::Emit` forwards
to `Emit` with `Clock()`), `CyberlaneFxSubsystem.cpp` (`Step` and `Live`, `Fx.md` 5, "A frame"), `SocketTrails.cpp` (`Material`) and `BeatDispatch.cpp`
(`Build`). Lengths are Unreal centimetres and rotations degrees, as `FCyberlaneFxMesh` carries them.
```cpp
#pragma once
#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"

class UMaterialInterface;
class UWorld;

/** The instanced pools of one runtime: one instanced component per built pool of CyberlaneFxPoolRegistry(). */
class FCyberlaneFxMeshPools {
public:
  /**
   * Builds the components: every pool whose id starts with "shared:" and every pool "<figure>:<pool>" of a
   * figure in Figures (the figure ids of the match's players). A pool's mesh is made from its entry's Shape, its
   * material is /Game/Fx/M_<Figure><Pool> (Fx.md 5.3), its instance count the entry's Count. BeatDispatch.cpp
   * calls it once when a match's players are known; a second call drops what was built and builds again.
   */
  void Build(UWorld* World, TConstArrayView<FName> Figures);
  /**
   * Starts one instance, or refreshes the live instance of the same non-zero Tag ("Slot choice"). Its birth is
   * Now + Mesh.Delay; Now is the effect clock (FCyberlaneFxRuntime::Clock()). A pool that is not built draws
   * nothing and is logged once per pool (LogCyberlaneFx).
   */
  void Emit(double Now, const FCyberlaneFxMesh& Mesh);
  /**
   * Steps every pool to Now ("Per frame"): ends, moves and writes the per-instance data, with Budget for the
   * intensity and the ground fade, anchors read through Runtime.Socket. Returns the live instances of all pools.
   */
  int32 Step(double Now, float Budget, const FCyberlaneFxRuntime& Runtime);
  /** The live instances of all pools as of the last Step. */
  int32 Live() const;
  /** The material of a built pool; nullptr if no pool of that id is built. */
  UMaterialInterface* Material(FName Pool) const;
};

/** The pools of a runtime: made on the first call for its world, dropped when that world is gone. */
FCyberlaneFxMeshPools& CyberlaneFxMeshPools(FCyberlaneFxRuntime& Runtime);
```
`FCyberlaneFxRuntime` is frozen and has members for the sparks and the lights only. The pools therefore live in
`MeshPools.cpp`: one `FCyberlaneFxMeshPools` per world in a file-static map keyed by
`TWeakObjectPtr<UWorld>(Runtime.Sparks().GetWorld())`; each call of the accessor first removes the entries whose
world is no longer valid. Private members of the class are the file's own. `Holograms.cpp` and `SocketTrails.cpp`
keep their objects by the same rule.

### Shapes.{h,cpp} and the manager's sixteen pools (`SharedPools.cpp` registers two of them)
`G/sudoFx/sudoFxManager.ts:98-135`; `G/sudoFx/geometries.ts:21-615`

| Pool | Shape (builder and arguments) | Count | Order | Shader | Noise | Ground fade |
|---|---|---|---|---|---|---|
| `seals` | ground plane 2 × 2 | 16 | 6.45 | GROUND_SEAL | yes | yes |
| `domes` | dome 40 × 18 | 10 | 8.3 | VOLUME | yes | no |
| `columns` | column, top 0.86, 36 × 8 | 12 | 8.5 | VOLUME | yes | no |
| `slashes` | crescent, arc 1.54π, inner 0.22, outer 1.0, 56 × 7 | 30 | 8.7 | STROKE | yes | no |
| `wisps` | crescent, arc 0.62π, inner 0.86, outer 1.0, 32 × 2 | 16 | 8.7 | STROKE | yes | no |
| `arcLines` | crescent, arc 1.25π, inner 0.94, outer 1.0, 48 × 2 | 24 | 8.72 | STROKE | yes | no |
| `fanBlades` | fan blade, 44 segments | 10 | 8.75 | STROKE | yes | no |
| `spirals` | spiral ribbon, turns 1.05, height 0.08 → 0.95, radius 0.68 / 1.14, width 0.38, 60 segments | 22 | 8.8 | STROKE | yes | no |
| `domeArcs` | dome arch, span 1.15π, width 0.2, 56 segments | 14 | 8.8 | STROKE | yes | no |
| `dashRibbons` | dash wake, 38 segments | 8 | 8.85 | STROKE | yes | no |
| `whips` | overhead whip, 44 segments | 6 | 8.88 | STROKE | yes | no |
| `spinners` | spinner ring, inner 0.56, outer 1.0, thickness 0.085, gap 0.22 | 30 | 8.9 | SPINNER | no | no |
| `lances` | lance, 14 segments | 12 | 8.96 | BEAM | yes | no |
| `helices` | helix, turns 2.6, radius 0.52, width 0.16, 48 segments | 10 | 8.98 | STROKE | yes | no |
| `cornerBrackets` | corner brackets, arm 0.42, thickness 0.07 | 6 | 9.0 | BEAM | yes | no |
| `starbursts` | starburst, 18 spikes | 24 | 9.05 | STARBURST | no | no |

For comparison of order: the shared particles of the `Shared/` files are at 7, ghosts at 8.4, sparks at 9.2. A
kit pool whose name equals a shared pool's is ignored (the shared one wins, `sudoFxManager.ts:141`); in Unreal
the ids cannot meet (`shared:<pool>` against `<figure>:<pool>`, `Fx.md` 5.1).

**Of the sixteen, `Runtime/SharedPools.cpp` registers two**: `shared:cornerBrackets` (HALO draws with it) and
`shared:arcLines` (OMA). SUDO's own sixteen are in her sheet (`fx/sudo.md`, `sudo:<pool>`, registered by
`SudoPools.cpp`) and the manager's copies of the other fourteen are not built; their rows above and the looks
SPINNER, STARBURST, VOLUME and GROUND_SEAL below stay as the record of the browser's manager. Names, function and
material by `Fx.md` 5.1 and 5.3 (pool `shared:arcLines`, entry `Shader` `"Shared/ArcLines"`, function
`float4 FxSharedArcLines(FCyberlaneFxPixel P)`, material `/Game/Fx/M_SharedArcLines`):

| File | Registers | Answers to |
|---|---|---|
| `Runtime/SharedPools.cpp` | `shared:arcLines`, `shared:cornerBrackets` (count, order, shape, noise and ground fade of their rows above) and `Shaders/Shared/{ArcLines,CornerBrackets}.ush`: the look STROKE in the first file, the look BEAM in the second, each with its own text | `G/sudoFx/sudoFxManager.ts:98-135`, `G/sudoFx/strokeShader.ts:8-99`, `G/sudoFx/shaders.ts:226-261` |

All shapes are unit shapes; an instance's scale gives the metres. UV.x and UV.y are what the shaders call "along"
and "across". Normals are the smooth vertex normals of the triangles.

**Crescent** (`geometries.ts:21-69`; arguments arc, innerR, outerR, segs, rings). A ribbon bent around the
vertical, centred on +Z. For i = 0..segs, u = i / segs; for j = 0..rings, v = j / rings:
ang = (u − 0.5) × arc; belly = sin(πu)^0.52 × (0.42 + 0.68 × u^0.72); rOut = outerR × (0.84 + 0.16 × sin(0.92πu));
rIn = rOut − (rOut − innerR) × clamp(belly, 0.05, 1); r = rIn + (rOut − rIn) × v;
position = (sin(ang) × r, (u − 0.35) × 0.26 + sin(πv) × 0.18 × belly, cos(ang) × r); UV = (u, v). So u = 0 is the
needle tail at −arc/2 (local −X side), u = 1 the tip, v = 1 the outer edge; the ribbon climbs 0.26 over its length.

**Spiral ribbon** (`geometries.ts:76-132`; turns, yStart, yEnd, radiusStart, radiusEnd, width, segs). For
u = i / segs: ang = 2π × turns × u; r = radiusStart + (radiusEnd − radiusStart) × sin(0.88πu) + 0.10 × sin(2πu);
y = yStart + (yEnd − yStart) × u + 0.14 × sin(πu); centre = (cos(ang) × r, y, sin(ang) × r);
w = width × max(0.04, sin(πu)^0.52); side vector s = (0.82 cos(ang), 0.57 × 0.48, 0.82 sin(ang));
two vertices centre − s·w (UV.y 0) and centre + s·w (UV.y 1), where the y part is ± 0.57 × 0.48 × w; UV.x = u.

**Spinner ring** (`geometries.ts:139-238`; innerR, outerR, thickness, gapFrac). Eight petals, flat in the XZ
plane, petal k centred at angle k × π/4 (angle 0 on +X, towards +Z), each spanning ± (π/8) × (1 − gapFrac), each
cut into 4 pieces along its arc. Per petal: a top face at y = +thickness/2 and a bottom face at −thickness/2
(each from innerR to outerR, UV.y 0 inner and 1 outer), an outer wall at outerR between the two (UV.y 1), and a
closed cap at each end. UV.x = k + 0.001 + 0.998 × f along the petal (f = 0..1), end caps k + 0.002 and k + 0.998:
the whole part of UV.x is the petal's number, the fraction the place along it. No inner wall.

**Starburst** (`geometries.ts:245-306`; 18 spikes are built). Spike i = 0..17: a = (i / 18) × 2π +
((i × 1.618 mod 1) − 0.5) × 0.16; length and half-width from the lists
lengths = 1.85, 0.92, 1.48, 0.78, 1.92, 1.05, 1.62, 0.76, 1.78, 0.96, 1.44, 0.84, 1.88, 1.02, 1.54, 0.80, 1.72,
0.98 and half-widths = 0.056, 0.036, 0.048, 0.032, 0.060, 0.038, 0.050, 0.032, 0.054, 0.036, 0.046, 0.034, 0.058,
0.038, 0.048, 0.032, 0.052, 0.036. Direction d = normalize(cos a, sin(2a + 0.7i) × 0.34, sin a); tangent
t = normalize(−d.z, 0.25, d.x); second tangent q = d × t. Each spike is two crossed four-corner blades: centre
(0, 0, 0) UV (0, 0.5); d × 0.24·len − b UV (0.24, 0); tip d × len UV (1, 0.5); d × 0.24·len + b UV (0.24, 1);
with b = t × halfW for the first blade and q × halfW × 0.75 for the second. So the longest spike reaches 1.92
units and the shape's nominal radius 1 is exceeded on purpose.

**Dome** (`geometries.ts:309-311`): a sphere of radius 1, 40 segments around and 18 from the pole down, from the
pole (+Y) to a polar angle of 0.52π (93.6°, so slightly below the equator: lowest ring at y = −0.063, radius
0.998). UV.x around, UV.y = 1 at the pole and 0 at the lowest ring.

**Column** (`geometries.ts:314-318`): an open cylinder shell without caps, radius 1 at y = 0 and `top` (0.86) at
y = 1, 36 segments around, 8 up. UV.x around, UV.y = 0 at the base and 1 at the top.

**Dome arch** (`geometries.ts:325-356`; span 1.15π, width 0.2, 56 segments). u = i / segs: ang = (u − 0.5) × span;
rise = sin(πu)^0.8; half = width × max(0.03, sin(πu)^0.6); outward = 0.9 − 0.5 × rise; upward = 0.35 + 0.6 ×
rise; two vertices with sgn = −1 (UV.y 0) and +1 (UV.y 1):
(sin(ang) × (1 + sgn·half·outward), 0.04 + rise + sgn·half·upward, cos(ang) × (1 + sgn·half·outward)); UV.x = u.

**Fan blade** (`geometries.ts:364-398`; 44 segments), built for a 60° cone around +Z from the origin. u = i / 44:
r = 0.12 + 0.8 × u^0.55; swing = clamp((u − 0.22) / 0.78, 0, 1); ang = (π/6) × (−0.84 + 1.66 × swing² × (3 − 2
swing)); w = 0.24 × max(0.04, sin(πu)^0.6) × (0.3 + 0.7 × sin(min(1, 1.25u) × π/2)); centre = (sin(ang) × r,
0.12 × sin(πu), cos(ang) × r); two vertices centre ± (sin(ang) × w, 0.25 × w, cos(ang) × w), UV.y 0 for minus and
1 for plus; UV.x = u. Scale x for another cone angle; a negative x scale mirrors the swing.

**Corner brackets** (`geometries.ts:404-429`; arm 0.42, thickness 0.07): in the local XY plane (z = 0), a square
of half size 1; at each corner (±1, ±1) two bars of length 0.42 running from the corner towards the neighbouring
corners, each 0.07 wide and centred on the square's edge. UV.x = 0.2 at the corner end and 0.8 at the far end,
UV.y across.

**Lance** (`geometries.ts:435-462`; 14 segments): along +Z from z = 0 to z = 1, two crossed blades (one in the XZ
plane, one in the YZ plane). At u = i / 14: half-width = 0.5 × (0.12 + 0.88 × u^1.4) × min(1, (1 − u) × 9): 0.06
at the hand, widest (about 0.45) near u = 0.89, closed at the tip. UV.x = u, UV.y across.

**Helix** (`geometries.ts:468-506`; turns 2.6, radius 0.52, width 0.16, 48 segments): two ribbons along +Z
(z = u = 0..1), the second starting half a turn on and winding the other way. env = sin(πu)^0.55;
r = radius × (0.28 + 0.72 env); a = ± 2π × turns × u + phase (phase 0 and π); centre = (cos a × r, sin a × r ×
0.72, u); w = width × (0.35 + 0.65 env); two vertices centre ∓ (0.85 cos a × w, 0.52 × 0.5 × w, 0); UV = (u, 0/1).

**Overhead whip** (`geometries.ts:512-550`; 44 segments): two strands with (dx, dy, w) = (0, 0, 0.42) and
(0.26, 0.18, 0.26). u = i / 44, arch = sin(πu): z = u − 0.24 × sin(2πu) × (1 − u); x = 1.06 × arch^0.78 + dx ×
arch; y = 1.02 × (1 − u) + 0.14 × u + 3.15 × arch^0.78 + dy × arch; half-width = w × max(0.06, sin(πu)^0.44 ×
(0.48 + 0.62u)); two vertices (x − hw, y, z) UV.y 0 and (x + hw, y + 0.22 hw, z) UV.y 1. It leaves the caster at
height 1.02, arches to about 3.7 and ends at the target (z = 1) at height 0.14, bowing 1.06 to local +X.

**Dash wake** (`geometries.ts:556-608`; 38 segments): three ribbons along +Z from the launch point (z near 0) to
the figure (z near 1):

| Ribbon | side | archX | archY | z0 → z1 | y0 → y1 | w |
|---|---|---|---|---|---|---|
| over the path | +1 | 1.05 | 0.62 | −0.12 → 0.90 | 0.90 → 1.05 | 0.44 |
| skimming the road | −1 | −0.72 | 0.16 | −0.06 → 0.90 | 0.50 → 0.66 | 0.34 |
| thin outer streak | +1 | 1.42 | 0.50 | −0.30 → 0.72 | 0.86 → 1.00 | 0.10 |

u = i / 38, arch = sin(πu): cx = archX × arch^0.78 × (1 − 0.42u); cy = y0 + (y1 − y0) × u + archY × arch × (1 −
0.30u); cz = z0 + (z1 − z0) × u; hw = w × max(0.05, sin(πu)^0.48 × (0.42 + 0.68u)); two vertices
(cx ∓ 0.88 × side × hw, cy ∓ 0.48 × 0.42 × hw, cz); UV = (u, 0/1).

**Ground plane** (`geometries.ts:611-615`): a square from −1 to 1 on local X and Z at y = 0, facing up. With
p = UV × 2 − 1: p.x = local x and p.y = −local z (so p.y = −1 is the shape's front, +Z).

Builders the kits share beside these (plane, quad, strip, annulus, cylinder) have no numbers in the shared code;
their dimensions are in the kits' sheets.

### The shared shaders (`SharedPools.cpp` names their files: `Shaders/Shared/<Pool>.ush`)
`G/sudoFx/strokeShader.ts:8-99`; `G/sudoFx/shaders.ts:23-572`

Common to all: `age` = `T`; `hdr` = the instance's intensity (already budget-scaled); output is premultiplied
(colour × alpha, alpha). `noise(uv)` is the flow texture, repeating, channels r (main streaks), g (second
octave), b (fine detail). `figure` = `OverFigure` of 5.4 as 1 away from every figure and 0 on a body or inside a
team ring; `body` = the same without the rings. Colours go through two functions:
- `electricTeam(c)`: mx, mn = largest and smallest channel; pure = max(c − 0.92·mn, 0); result = pure × (mx /
  max channel of pure) (c itself if pure is black); if result.r > 2 × result.g and result.b > 1.5 × result.g then
  result.b = min(1, 1.38 × result.b).
- `fieryAccent(a)`: the same with 0.86 in place of 0.92 and without the blue step.
`team` and `acc` below are these results.

**STROKE** (`strokeShader.ts:25-99`). u = UV.x (tail 0, tip 1), v = UV.y (inner 0, outer 1). `sheer` = 1 for
variants 1, 2, 3 and 0 for variant 0; `wipes` = 1 for variants 0 and 3.
- nA = noise(1.3u − time × speed × 0.16, 0.62v + 0.13); nB = noise(2.9u − time × speed × 0.31 + 0.37, 1.7v +
  0.41); bristle = clamp(0.75 × max(nA.r, nA.g) + 0.55 × max(nB.r, nB.g), 0, 1); fine = clamp(0.6 nB.b + 0.4
  nA.b, 0, 1).
- wipe-in (only when `wipes`): wipe = smoothstep(0, 0.14 (variant 0) or 0.24 (variant 3), age); the stroke exists
  where u < 1.06 × wipe, with a soft front of 0.05. Other variants are present at once.
- dissolve: diss = smoothstep(0.42, 1, age); inner = diss × (0.70 + 0.45 × (1 − u)); body =
  smoothstep(inner + 0.02, inner + 0.16, v + (bristle − 0.3) × 0.34): the inner edge eats outward, the tail first,
  until only the outer line is left. Outer edge smoothstep(1.0, 0.955, v); tail = smoothstep(0.02, 0.34,
  u + (bristle − 0.35) × 0.42 − 0.25 diss); tip = smoothstep(1.0, 0.975, u); gone = 1 − smoothstep(0.86, 1, age).
  shape = body × outer edge × tail × tip × wipe front. Pixels with shape × gone × kept < 0.02 are dropped.
- `kept` (only when Extra.w > 0.5): 1 − smoothstep(Extra.z − 0.5, Extra.z + 0.1, map y of the pixel − Extra.y).
- colour bands from the inner edge outward, w = v + (bristle − 0.3) × 0.14: deep = team × (0.40, 0.26, 0.58) up to
  w 0.20–0.26, then team; a warm band acc × 1.25 for w 0.30–0.33 up to 0.50–0.54, at strength 0.55 + 0.45 ×
  smoothstep(0.10, 0.30, bristle + 0.2 fine); light = mix(team, (1.0, 0.60, 0.80), 0.3) × 1.08 from w 0.66–0.70,
  ending at v 0.88–0.92, at strength 1 (variant 0) or 0.25 (sheer); the hot line (1.0, 0.93, 0.88) × 2.0 from
  w 0.79 (sheer 0.80) over 0.03, ending at v 0.85–0.88, present for u 0.05–0.30 up to 0.82–1.0.
- alpha = shape × gone × kept × max(fill × mix(0.55, 1, smoothstep(0.2, 0.5, w)), line × 0.95) with fill = 0.92
  (variant 0), 0.26 (variants 1 and 3), 0.18 (variant 2) and line = max(hot line, smoothstep(0.90, 0.94, v)).
- over figures: alpha × mix(mix(0.06, 0.24, line), 1, figure); colour × mix(0.72, 1, figure).
- final = colour × hdr × alpha.

**SPINNER** (`shaders.ts:54-107`). k = floor(UV.x) (petal 0..7), l = fract(UV.x), v = UV.y.
- edge distance = min(1.35 × min(l, 1 − l), min(v, 1 − v)); border = 1 − smoothstep(0.05, 0.24, edge distance);
  innerRim = 1 − smoothstep(0, 0.32, v).
- the chasing wave: wave = fract((k + 0.5) / 8 − phase); lead = smoothstep(0, 0.82, wave); hotHead =
  smoothstep(0.66, 0.98, wave). A kit turns the wave by animating `P1`.
- rim = (1 − |N·V|)^1.5 (|N·V| is `P.Facing`); fade = 1 for mode 1, else 1 − smoothstep(0.52, 1, age).
- primary = team, or gold (1.0, 0.64, 0.08) for mode 2. pane = mix(0.55 primary, 0.7 acc, clamp(0.4 innerRim +
  0.3 hotHead, 0, 0.7)); line = mix(1.15 primary, (1.0, 0.93, 0.9) × 1.9, clamp(0.75 hotHead + 0.15 rim, 0, 0.85)).
- energy = (0.62 + 0.38 lead) × fade; dropped below 0.015.
- alpha = mix(0.16 + 0.6 × clamp(Extra.x, 0, 1), 0.92, border) × energy × mix(mix(0.1, 0.4, border), 1, figure);
  final = mix(pane, line, border) × hdr × alpha.

**STARBURST** (`shaders.ts:114-144`). along = UV.x (0 centre, 1 tip), across = |2 UV.y − 1|.
- reach = mix(0.30, 1.0, smoothstep(0, 0.16, age)); release = 1.05 × smoothstep(0.22, 1, age) − 0.04;
  span = smoothstep(reach, reach − 0.10, along) × smoothstep(release, release + 0.08, along): the spikes snap out
  to full length within 16 % of the life, then let go of the centre and are gone at the tips by the end.
- blade = smoothstep(0.62, 0.3, across) × span; dropped below 0.02.
- colour: acc × 1.5 near the centre to team × 1.15 over along 0.22–0.42; to team × (0.5, 0.32, 0.66) over along
  0.72–1.0; to white (1.0, 0.95, 0.88) × 2.2 by smoothstep(0.10, 0.03, along) + 0.6 × smoothstep(0.16, 0, across)
  × smoothstep(0.4, 0.15, along).
- alpha = blade × 0.95 × mix(0.2, 1, body); final = colour × hdr × alpha.

**BEAM** (`shaders.ts:226-261`). along = UV.x, across = |2 UV.y − 1|; flow = noise(1.8 along − 3.1 time,
0.9 UV.y).r.
- collapse = 1 for look 0; for look 1: 1 − smoothstep(0.25, 1, age). ends = smoothstep(0, 0.03, along) ×
  smoothstep(1, 0.97, along). width = mix(0.45, 1, along) × collapse × (0.86 + 0.28 flow).
- sheath = smoothstep(width, 0.86 width, across) × ends; line = smoothstep(0.30 width, 0.16 width, across) × ends;
  dropped where sheath < 0.02.
- colour: team × (0.5, 0.32, 0.66) at the edge to team × 1.15 over across 0.95–0.70 width; acc × 1.35 inside
  0.55–0.42 width where flow ≥ 0.35; (1.0, 0.94, 0.88) × 2.4 on the line.
- alpha = sheath × 0.92 × mix(mix(0.15, 0.5, line), 1, body); final = colour × hdr × alpha.

**VOLUME** (`shaders.ts:150-220`). fresnel = (1 − |N·V|)^1.85 (|N·V| is `P.Facing`). No thinning over figures.
- look 0, dome: flowA = noise(3 UV.x + 0.85 time, 2.4 UV.y − 1.4 age).r; flowB = noise(5 UV.x − 1.15 time, 3.2
  UV.y − 2.1 age).g; veins = smoothstep(0.42, 0.88, 0.58 flowA + 0.42 flowB); cap = smoothstep(0.20, 0, 1 − UV.y) ×
  0.88; lowFade = smoothstep(0, 0.34, UV.y); fade = 1 − smoothstep(0.45, 1, age); mask = (0.95 fresnel² + 0.38
  veins × (0.35 + 0.65 fresnel) + 0.72 cap) × lowFade × fade; dropped below 0.012. Colour = mix(1.35 team, 1.45
  acc, clamp(0.45 veins + 0.35 cap, 0, 0.75)) + (1.0, 0.94, 0.92) × fresnel^3.6 × 0.65. Output colour × mask × hdr,
  alpha = clamp(0.14 mask, 0, 0.20). With the dome's UV (1 at the pole) the "cap" glows over the top fifth and the
  shell fades to nothing at its lowest ring: this is what was played (see "Unsettled").
- looks 1 and 2, column: h = UV.y; topFade = 1 − smoothstep(0.72, 1, h); botFade = smoothstep(0, 0.04, h);
  n1 = noise(3 UV.x + 0.22 time, 0.85 h − 1.65 time).r; n2 = noise(6 UV.x − 0.34 time, 1.75 h − 2.35 time).b;
  rayA = (0.5 + 0.5 sin(2π × 8 UV.x + 0.65 time))^14; rayB = (0.5 + 0.5 sin(2π × 15 UV.x − 1.05 time + 1.1))^24;
  rays = rayA × (0.58 + 0.42 n1) + rayB × (0.85 + 0.15 n2). hEdge = (1 − |N·V taken in the ground plane|)^2.2.
  Front faces: window = 0.04 + 0.96 × hEdge^1.6 (clear over the figure in the middle, full at the sides); back
  faces: window 0.88. edgeCurtain = hEdge^1.8 × (0.55 + 0.45 n1); backGlow (back faces only) = (look 1: 0.16;
  look 2: 0.22 × (1 − age)) × (0.55 + 0.45 n1). shell = backGlow + edgeCurtain × (0.85 | 0.92) + rays × (1.05 |
  1.15) × window (look 1 | look 2). fade = look 1: 0.66 + 0.34 × `Mode`; look 2: 1 − smoothstep(0.45, 1, age).
  mask = shell × topFade × botFade × fade × (0.52 | 0.62); dropped below 0.01. Colour = mix(1.38 team, 1.48 acc,
  clamp(0.68 rayB + 0.22 n2, 0, 0.72)) + (1.0, 0.94, 0.92) × clamp(0.48 rayB × window, 0, 0.58). Output colour ×
  mask × hdr, alpha = clamp(0.04 mask, 0, 0.07).

**GROUND_SEAL** (`shaders.ts:309-572`). p = UV × 2 − 1, r = |p|, ang = atan2(p.y, p.x), a = fract((ang + 2π) /
2π). `fill(d)` = 1 inside d < 0 with a one-pixel soft edge (at least 0.004). flowN = noise(0.65 p + (0.18 time,
−0.12 time)).r. `fade` = the ground fade. Every look computes `mask` (all light), `lines` (the crisp parts),
`accentMix` and `hot`, then: dropped where mask < 0.01; colour = mix(1.12 team, 1.3 acc, accentMix), then mixed
to (1.0, 0.95, 0.9) × 1.7 by 0.38 × hot²; open = mix(0.1, 1, figure); output colour × mask × hdr × open, alpha =
clamp(0.42 lines + 0.10 mask, 0, 0.52) × open. `ring(R, h)` below means fill(|r − R| − h): a circle line of
radius R and half-thickness h, in units of the plane's half size. Looks 0, 1, 4, 5 drop r > 1.02.

Two glyphs and one spinner are drawn by distance:
- key and paw, `keyPaw(q)`: key bow ring of radius 0.16, half-thickness 0.045 at (−0.26, 0); shaft |q.y| ≤ 0.042
  for |q.x − 0.08| ≤ 0.23; teeth boxes at x 0.18 (half 0.036 × 0.075, centre y −0.095) and x 0.27 (half 0.036 ×
  0.065, centre y −0.085); paw pad ellipse at (0.05, 0.22) with |((q − c) × (0.84, 1.15))| ≤ 0.115; toes circles
  at (−0.075, 0.35) r 0.048, (0.05, 0.38) r 0.052, (0.175, 0.35) r 0.048.
- cat paw, `catPaw(q)`: pad at (0, −0.08), |((q − c) × (0.80, 1.12))| ≤ 0.22; toes at (−0.24, 0.14) r 0.085,
  (−0.08, 0.26) r 0.092, (0.09, 0.26) r 0.092, (0.24, 0.14) r 0.085.
- `mini(q, s)`: a ring at radius 0.68, half-thickness 0.28, cut into 8 segments: with sp = fract(8 × angle/2π −
  s) the segment is on for sp 0.10–0.17 up to 0.83–0.90.
- "8 segments(R, h, speed, lo0, lo1, hi0, hi1)" below: ring(R, h) × smoothstep(lo0, lo1, sp) × (1 −
  smoothstep(hi0, hi1, sp)) with sp = fract(8a − time × speed).

| Look | Draws |
|---|---|
| 0 circuit seal (ultimate) | e = 1 − (1 − min(1, 2.4 age))³. Outer edge max(ring(0.965, 0.022), 0.85 ring(0.915, 0.011)); outer glow exp(−((r − 0.95) × 11)²) × 0.88; inner 8 segments(0.34, 0.052, 0.72, 0.11, 0.17, 0.83, 0.89); rings ring(0.54, 0.012) × 0.8 and ring(0.78, 0.015) × 0.9; ticks: ring(0.86, 0.028) × 0.78 where fract(32a + 0.15 time) ≥ 0.55; 24 radial traces: fill(|fract(24a + 0.03) − 0.5| × r × 1.45 − 0.009) for r 0.38–0.92, × (0.48 + 0.52 flowN) × 0.72; three medallions `mini` of radius 0.145 at r 0.64, at angles 0°, ±120° of `ang`, turning at 0.95; three key-and-paw glyphs of scale 0.16 at r 0.66 between them (60° on), × 0.95; a wave exp(−((r − mix(0.20, 0.98, e)) × 14)²) × (1 − age); wash (1 − smoothstep(0.84, 0.98, r)) × (0.02 + 0.05 flowN) × (1 − 0.48 age). lines = max of the crisp parts; mask = max(lines, outer glow, wave, wash) × fade. accentMix = clamp(0.72 inner + 0.65 medallions + 0.90 glyphs + 0.55 wave + 0.35 ring 0.78, 0, 1); hot = clamp(0.55 outer edge + 0.62 inner + 0.75 medallions + 0.72 wave, 0, 1) |
| 1 fracture crater | e = 1 − (1 − min(1, 2.8 age))³. Outer ring max(ring(0.96, mix(0.026, 0.015, age)), 0.85 ring(0.87, 0.011)); glow exp(−((r − 0.95) × 16)²) × 0.72; cracks: c1 = fill(|fract(12a + 0.09 sin(19r + 5.6 flowN)) − 0.5| × r × 1.15 − mix(0.022, 0.009, r)) for r 0.24–0.95; c2 = 0.80 × fill(|fract(18a + 0.07 cos(28r − 4.8 flowN) + 0.33) − 0.5| × r × 1.25 − mix(0.014, 0.007, r)) for r 0.36–0.92; core `mini(p / 0.36, 0.55 time)`; core rim ring(0.38, 0.016); centre glow exp(−11 r²) × 0.42 × (1 − 0.62 age); shock exp(−((r − mix(0.18, 0.96, e)) × 18)²) × (1 − age) × 0.65; scorch (1 − smoothstep(0.66, 0.98, r)) × 0.06 × (1 − 0.55 age) × (0.45 + 0.55 flowN). accentMix = clamp(0.94 core + 0.80 core rim + 0.75 centre glow + 0.28 cracks, 0, 0.96); hot = clamp(0.52 core + 0.48 centre glow + 0.52 shock + 0.35 cracks, 0, 0.72) |
| 2 cone sector | Extra.x = half angle in radians (at least 0.25). c = angle from the shape's front (+Z), 0..π. Dropped for r > 1.02 or c > half + 0.06. Arc max(ring(0.965, 0.018), 0.85 ring(0.915, 0.009)) inside the angle; arc glow exp(−((r − 0.95) × 18)²) × 0.72; ticks ring(0.938, 0.018) × 0.78 where fract(18 c / half) ≥ 0.56; side rails fill(|c − half| × max(r, 0.14) − 0.016) for r 0.08–0.985; sweep wave exp(−((r − mix(0.28, 0.96, min(1, 2.2 age))) × 16)²) × 0.55; wash (0.015 + 0.03 flowN) × (1 − 0.55 age) inside the sector (r < 0.985). No ribs. accentMix = clamp(0.65 wave + 0.42 arc, 0, 0.82); hot = clamp(0.42 arc + 0.35 rails + 0.45 wave, 0, 0.65) |
| 3 dash chevrons | lane = \|p.x\|, dropped above 0.86; along = (1 − p.y) / 2 (0 at the shape's back, 1 at its front). phase = fract((along + 0.42 lane) × 3.8 − 3.4 time): chevrons pointing forward, running forward. Body fill(\|phase − 0.5\| − 0.115) × smoothstep(0.74, 0.54, lane) × smoothstep(0.05, 0.16, along) × smoothstep(0.98, 0.86, along); glow exp(−((phase − 0.5) × 6.2)²) × smoothstep(0.78, 0.36, lane) × smoothstep(0.04, 0.16, along) × smoothstep(0.98, 0.84, along) × 0.72; centre boost exp(−12 lane²) × body; wash exp(−6.5 lane²) × (0.10 + 0.20 flowN) × smoothstep(0.05, 0.18, along) × (1 − 0.45 age). lines = body. accentMix = clamp(0.48 boost + 0.18 body, 0, 0.65); hot = clamp(0.52 boost + 0.24 body, 0, 0.65) |
| 4 Uplink countdown | Extra.x progress 0..1, Extra.y anticipation 0..1, Extra.z ≥ 0.5 enemy. cw = clockwise share of the turn from the front. Track ring(0.76, 0.028) × 0.42; progress arc ring(0.76, mix(0.048, 0.068, ant)) where cw ≤ max(0.02, progress); inner 8 segments(0.46, 0.105, 0.58 + 0.95 progress, 0.09, 0.15, 0.85, 0.91); inner ring ring(0.31, 0.016); outer max(ring(0.91, 0.018), 0.8 ring(0.96, 0.010)); ticks ring(0.85, 0.028) × 0.8 where fract(24a + 0.22 time) ≥ 0.58; four key-and-paw glyphs of scale 0.165 at r 0.84 on the four axes, × 0.95; enemy warning: ring(mix(0.98, 0.82, fract(2 time)), 0.038) in four arcs (where \|fract(4a + 0.125) − 0.5\| × 2 ≥ 0.52); squeeze (ant > 0.01): ring(mix(0.72, 0.24, ant²), 0.048) × ant; core glow smoothstep(0.18, 0.38, r) × exp(−((r − 0.48) × 5.2)²) × (0.18 + 0.18 progress + 0.18 ant). accentMix = clamp(0.78 inner + 0.96 glyphs + 0.82 squeeze + 0.35 core glow, 0, 0.92); hot = clamp(0.36 inner + progress arc × (0.30 + 0.35 ant) + 0.68 squeeze, 0, 0.58) |
| 5 stamp, Extra.x < 0.5: kill | e = 1 − (1 − min(1, 2.3 age))³ (all three stamps). 8 segments(0.64, 0.105, 0.65, 0.11, 0.17, 0.83, 0.89); inner rim ring(0.49, 0.018); outer max(ring(0.84, 0.020), 0.85 ring(0.94, 0.014)); a key-and-paw stamp of scale 0.62 in the centre; 12 rays fill(\|fract(12a) − 0.5\| × r × 1.4 − 0.011) × 0.78 for r 0.72–0.96; glow exp(−4.5 r²) × (1 − 0.45 age) × 0.34. accentMix = clamp(0.94 ring + 0.98 stamp + 0.65 inner rim + 0.55 glow, 0, 1); hot = clamp(0.72 stamp + 0.48 ring + 0.28 glow, 0, 0.76) |
| 5 stamp, Extra.x 0.5–1.5: respawn | 8 segments(0.44, 0.082, 0.75, 0.10, 0.16, 0.84, 0.90); mid ring(0.68, 0.022); outer max(ring(0.88, 0.020), 0.78 ring(0.96, 0.012)); ticks ring(0.78, 0.032) × 0.84 where fract(24a + 0.25 time) ≥ 0.55; a cat paw of scale 0.26 at the front (p = (0, −0.68)) inside a circle line of radius 0.16, half-thickness 0.016; glow smoothstep(0.20, 0.42, r) × exp(−((r − 0.48) × 4.5)²) × (0.28 + 0.24 × (1 − age)). accentMix = clamp(0.82 inner + 0.96 paw + 0.75 paw circle + 0.45 mid ring, 0, 0.96); hot = clamp(0.48 inner + 0.78 paw + 0.36 outer, 0, 0.72) |
| 5 stamp, Extra.x ≥ 1.5: death | jitter = 0.07 sin(24a + 10 age) on every second eighth (a is the share of the turn 0..1, so the jitter makes about 3.8 waves around the ring: keep the code's expression); segments by sp = fract(8a − 0.30 age), on for 0.13–0.20 up to 0.76–0.83; a double ring fill(\|\|r − R\| − mix(0.09, 0.045, age)\| − 0.012) with R = mix(0.48, 0.72, e) + jitter; cracks fill(\|fract(14a + 0.09 sin(18r + 4.5 flowN)) − 0.5\| × r × 1.15 − 0.016) × 0.7 for r 0.26–0.96; a broken arc ring(mix(0.58, 0.94, e), 0.018) where fract(12a + 3 flowN) ≥ 0.32; glow smoothstep(0.22, 0.46, r) × exp(−((r − 0.54) × 3.8)²) × (1 − 0.55 age) × 0.16. Everything × smoothstep(0.32, 0.5, r): the middle, where the fallen figure lies, stays empty. accentMix = clamp(0.35 ring + 0.65 cracks, 0, 0.85); hot = clamp(0.52 ring + 0.34 cracks, 0, 0.68) |

### Scheduler.cpp
`G/sudoFx/sudoFxManager.ts:168-171, 383-390`

`Schedule(DueAt, Then)` stores the call; each frame, before the pools are stepped, every stored call with
now ≥ `DueAt` runs once, with the frame's `now` (so what it emits is born on that frame, not at `DueAt`), and is
removed. Calls due in the same frame run in reverse order of their storing (the list is walked from its end).
Nothing is dropped for being late: a call scheduled in the past runs on the next frame. The 0.25 s of `Fx.md`
belongs to instances (meshes, sparks, ghosts) born more than 0.25 s in the future, which are dropped; see
"Unsettled". No limit on the number of stored calls. Order of a frame in the browser (in Unreal the list of `Fx.md` 5, "A frame", holds): figure windows, scheduled calls, expired
hit-stops removed, mesh pools (and kit stages) stepped, budget, ghosts, sparks, lights
(`sudoFxManager.ts:376-410`).

### Budget.cpp
`G/sudoFx/sudoFxManager.ts:87-88, 186-188, 397-405`

- live meshes = live instances of all pools after this frame's step, plus what the kits' own stages report.
- load = max(live meshes / 26, live sparks / 320).
- target = load > 0.7 ? max(0.45, 1 − (load − 0.7) × 0.65) : 1. So it starts to fall above 18.2 live meshes or 224
  live sparks and reaches the floor 0.45 at a load of 1.546 (40.2 meshes or 495 sparks).
- budget += (target − budget) × min(1, dt × 8), every frame; start value 1.
- `ScaledCount(n)` = max(2, round(n × budget)).
- Used by: instance intensity × (0.72 + 0.28 × budget); the ground fade × budget; every light's strength ×
  budget; counts through `ScaledCount`.
- The spark divisor 320 was set for the browser's spark pool of 512; the Unreal pool has 2,048 (`Fx.md` 5). The
  divisor stays 320.

### Ghosts.cpp
`G/sudoFx/ghostSnapshot.ts:7-198`; `G/sudoFx/shaders.ts:267-297`

- Three slots, used in turn (a ring: the fourth ghost overwrites the first, whether it is still live or not).
- `Ghost(Unit, Team, Accent, Life = 0.42, Hdr = 1.85)` freezes the figure's pose of this frame in world space: its
  skinned body meshes as they are posed, without the outline hulls, without anything translucent (contact
  shadow), only what is visible. The ghost does not move or animate afterwards. A unit without a drawn figure
  gives no ghost.
- The browser copied up to 141,000 vertices and skipped triangles evenly above that; free.
- Age = (now − birth) / life; ends at 1; dropped when born more than 0.25 s ahead.
- Drawn front faces only, premultiplied alpha, no depth write, order 8.4 (under all pools but the seals).
- Look: fresnel = (1 − |N·V|)^1.45 (|N·V| is `P.Facing` of `Fx.md` 5.3); scan = 0.65 + 0.35 × sin(58 × height in metres − 22 × time) (horizontal lines
  0.108 m apart running upward at 0.38 m/s); fade = 1 − smoothstep(0.45, 1, age); mask = (0.34 + 0.66 fresnel) ×
  scan × fade, dropped below 0.015. body = team × (0.85 + 0.75 fresnel); rim = mix(1.55 acc, (1.0, 0.92, 0.98) ×
  1.95, fresnel^1.7); colour = mix(body, rim, smoothstep(0.32, 0.82, fresnel)). Output colour × mask × hdr, alpha
  = clamp(0.28 mask, 0, 0.38). `team` and `acc` through `electricTeam` and `fieryAccent`.
- The budget does not touch ghosts. Lives and strengths the kits pass (for orientation; the kits' sheets hold):
  SUDO dash 1.5, AFK 0.42 s / 1.3, OMA 1.4, OPAL 1.2 and 1.0, HALO 1.4 and 0.34 s / 1.2, MVP wind-up + 0.36 s /
  1.3, MAGPIE wind-up + 0.34 s / 1.4. LUX keeps her own pool of 2 with her own look (`fx/lux.md`).

### FigureWindows.cpp
`G/sudoFx/figureWindow.ts:6-93`; `G/game.ts:4210-4222`

- Figures: every Operative that is drawn this frame (`view::Entity` of kind Operative, visible), in the order of
  the frame, the first 12 that are on screen. Position: the drawn body's ground position; ring radius =
  `Entity::radius` + 0.25 m.
- Per figure four points are projected to the screen (normalised −1..1): foot (x, 0.1 m, y), head (x, 1.75 m, y),
  side (x + ring, 0.1, y), front (x, 0.1, y + ring). A figure is skipped when its foot is behind the far plane or
  beyond ±1.3 of the screen in x or y.
- Body: the segment foot–head; ring: an axis-aligned ellipse on the screen around the foot with half-axes
  max(0.0001, |side.x − foot.x|) and max(0.0001, |front.y − foot.y|).
- In the pixel (x scaled by the aspect ratio for the body test): d = distance to the segment, rad = 0.34 ×
  segment length; `body` = smoothstep(0.8 rad, 1.7 rad, d). e = |(pixel − foot) / half-axes| (not aspect-scaled);
  `ring` = smoothstep(1.2, 1.55, e). Over all figures the minimum is taken. `figure` = min(body, ring).
- Factors of the shared shaders: STROKE alpha × mix(0.06 (fill) … 0.24 (lines), 1, figure) and colour × mix(0.72,
  1, figure); SPINNER alpha × mix(0.1 (pane) … 0.4 (border), 1, figure); STARBURST alpha × mix(0.2, 1, body);
  BEAM alpha × mix(0.15 … 0.5 (line), 1, body); GROUND_SEAL × mix(0.1, 1, figure); VOLUME, ghosts and sparks do
  not thin out.
- `Fx.md` 5.4 writes "radius 0.34 × its length" and "smoothstep 1.2–1.55": both as above; the capsule's soft edge
  is 0.8–1.7 of that radius.

### SocketTrails.cpp
`G/luxFx/socketTrail.ts:11-166`; `G/luxFx/trailPath.ts:17-146`; `G/luxFx/luxFxManager.ts:144-146, 373-375`

Strips that follow a socket of a drawn figure. In the browser they are LUX's (`luxFx/`); here they are the
runtime's, so that any kit may start one. Not instanced: each trail is one strip mesh of its own, rebuilt every
frame from the path its socket travelled.

**Numbers.**
- 14 trails (`socketTrail.ts:11`), each a path of at most 40 samples (`:12`); a strip is 2 vertices per sample
  and 6 indices per pair of neighbouring samples (`:65`).
- Draw order 8.74 (`:96`), between a kit's ribbons and the pools above them. Material: that of the trail's
  pool (`FCyberlaneFxMeshPools::Material`), premultiplied alpha, no depth write, two-sided (`:85-91`).
- Slot of a new trail (`:116-131`): the running trail of the same non-zero tag (it is extended: its sampling
  now ends at now + `Record`, and it takes the new trail's every other value); else the first trail that is not
  running; else the running trail whose sampling ends first. A trail that is not an extension starts with an
  empty path, or, with a take-up tag, with the samples the running trail of that tag took at or after the
  take-up time (`:122-124`, `trailPath.ts:64-70`).
- Each frame, for a running trail (`:134-166`): while now ≤ the end of its sampling, the socket's world position
  (`FCyberlaneFxRuntime::Socket`) is added to the path, then samples older than now − `Window` are dropped
  (`trailPath.ts:73-78`); a socket that does not answer adds nothing. Adding (`trailPath.ts:40-62`): a position
  nearer than 0.03 m to the newest sample replaces that sample (position and time) when the path has more than
  one sample; else it is appended, the oldest sample making room when all 40 are in use.
- A hidden trail is never drawn and stops running the first frame after its sampling ended (`:144-148`). Any
  other trail leaves over its fade: leaving = 0 while it samples, then (now − end of sampling) / max(0.02 s,
  `Fade`); at leaving ≥ 1 it stops running (`:149-154`).
- Drawn only with at least two samples and a path length (the sum of the distances between neighbouring
  samples, `trailPath.ts:81-89`) of at least `MinLength` (`:156`).
- The strip (`trailPath.ts:96-145`): for sample i of n, tangent = sample i + 1 − sample i − 1 (the ends use
  themselves), across = normalize(tangent × view), view = the camera's forward direction; if across has no
  length the previous sample's is used; if it points against the previous sample's (dot < 0) it is flipped. Two
  vertices at the sample ∓ across × `HalfWidth`, UV (i / (n − 1), 0) and (i / (n − 1), 1): UV.x is 0 at the
  oldest sample and 1 at the newest.
- The material's numbers per trail (`:158-164`): `T` = 0.3 + 0.7 × leaving, `P1` = 0, `Intensity` = the trail's
  (not scaled by the budget), `Mode` = the trail's, `Team`, `Accent`, `Extra` 0, `Time` = now mod 600 s.
- Trails that run and are not hidden count as live meshes for the budget (`:109-113`,
  `luxFxManager.ts:375`).
- Trails are stepped once per frame after the mesh pools (`luxFxManager.ts:373`).

**Declarations.** The file has no header: it defines four members of `FCyberlaneFxRuntime`
(`Public/CyberlaneFxRuntime.h`) and keeps its 14 trails per world as "MeshPools" says. A trail is described by
`FCyberlaneFxTrail`, the same struct in the header and here:
```cpp
/** A strip that follows a socket of a drawn figure (luxFx/socketTrail.ts:14-40). */
struct FCyberlaneFxTrail {
  FName Pool;                // the strip is drawn with this pool's material ("lux:ribbons")
  float HalfWidth = 5.f;     // centimetres
  float Window = 0.24f;      // seconds of path kept: older samples are dropped while it samples
  float Intensity = 1.2f;
  FLinearColor Team = FLinearColor::White;
  FLinearColor Accent = FLinearColor::White;
  float Mode = 0.f;          // the Mode the strip's material reads (a kit's ribbon variant)
  float Record = -1.f;       // seconds it keeps sampling from its start; negative: until TrailStop
  float Fade = 0.2f;         // seconds it takes to leave once a Record has run out (TrailStop gives its own)
  int32 Tag = 0;             // non-zero: a running trail of this tag is extended and takes these values instead of a new one starting
  float MinLength = 0.f;     // centimetres; a path shorter than this is not drawn
  bool bHidden = false;      // samples without being drawn: a record for another trail to take up
  int32 TakeUpTag = 0;       // non-zero: starts with the samples the running trail of this tag took at or after TakeUpSince
  double TakeUpSince = 0.0;  // effect clock, seconds
};

int32 FCyberlaneFxRuntime::TrailStart(cl::view::EntityId Unit, FName Socket, const FCyberlaneFxTrail& Trail);
void FCyberlaneFxRuntime::TrailStop(int32 Trail, float Fade);
int32 FCyberlaneFxRuntime::StepTrails();
int32 FCyberlaneFxRuntime::LiveTrails() const;
```
- `TrailStart` starts a trail at `Clock()` or, with a `Tag` that a running trail has, extends that one ("Slot
  of a new trail"). Its sampling ends at `Clock()` + `Record`, or never by itself when `Record` is negative.
  Returns a handle: a number that counts up from 1 with every call that starts or extends a trail and is never
  used twice in a match (an extended trail answers to its newest handle); 0 if the pool is not built and the
  trail is not hidden. A hidden trail needs no pool.
- `TrailStop(Trail, Fade)`: the trail of that handle, if it still runs, ends its sampling at `Clock()` and
  leaves over `Fade` (which replaces the trail's own); any other handle does nothing.
- `StepTrails()` does "Each frame" above at `Clock()` and returns the trails that run and are not hidden;
  `LiveTrails()` returns that number again until the next step.

### CyberlaneFxSubsystem.cpp
`G/sudoFx/sudoFxManager.ts:376-410`

`UCyberlaneFxSubsystem::ApplyFrame` is the ten steps of `Fx.md` section 5, "A frame", in that order and nothing
else; each step is one call of a function declared in `Public/CyberlaneFxRuntime.h`, `Runtime/BeatDispatch.h`,
`Runtime/MeshPools.h` or `Runtime/Holograms.h`. The effect clock is the frame's display clock (`Frame.now`,
seconds); `Frame.delta` is the real time the budget eases over. `Tick(DeltaSeconds)`: while no frame has ever
been applied (a world without a client: the trial), it sets the clock to the world's seconds and runs steps 4 to
10 with `DeltaSeconds`; after the first `ApplyFrame` it does nothing. `Play` and `Runtime` stay as they are. The
browser stepped in another order (figure windows, scheduled calls, pools, budget, ghosts, sparks, lights); the
list of `Fx.md` holds: the budget of a frame is computed from the previous frame's live counts.

### Sparks (`CyberlaneFxSparks.cpp`, exists)
`G/sudoFx/sparks.ts:6-438`

- Capacity in the browser 512, used in turn (a ring: the oldest slot is overwritten whether live or not). The
  Unreal pool has 2,048. Additive blend, no depth write, two-sided, order 9.2 (over everything of the pools).
- A spark: kind, position, velocity, gravity, drag, size (half-extent in metres), stretch, rotation, spin, colour,
  strength `hdr` (default 2.1), life = max(0.04, life). Dropped when born more than 0.25 s ahead.
- Defaults by kind: gravity Streak and Diamond 7.5, StarFlare 0, Ember −1.4 (rises); drag 2.6, Ember 1.8;
  stretch Streak 3.8, others 1; start rotation random 0..2π; spin Diamond random ±4.5 rad/s, others 0.
- Step per frame with h = min(dt, 0.05): damp = exp(−drag × h); v.x and v.y(map) × damp; v.height = (v.height −
  gravity × h) × damp; position += v × h; below a height of 0.06 m (not StarFlare): height = 0.06, v.height =
  |v.height| × 0.28, horizontal velocity × 0.65; rotation += spin × h.
- Size over life t: StarFlare size × (0.45 + 0.95 × sin(min(1, 2.2t) × π/2)) × (1 − 0.35t); others size × (1 −
  0.45t).
- Orientation: a Streak lies along its velocity (if slower than 0.05 m/s: the camera's right), its width turned
  to the camera; half-length = max(1.4 × scale, scale × stretch × min(1.6, 0.4 + 0.11 × speed)), half-width =
  scale. All others face the camera, turned by their rotation, half-extent = scale.
- Looks, p in [−1, 1]² (x along a Streak's velocity), colour c = colour × hdr:
  - Streak: taper = mix(0.14, 0.78, smoothstep(−1, 0.55, p.x)) × smoothstep(1, 0.62, p.x); d = |p.y| / max(taper,
    0.02); mask = (1 − smoothstep(0.32, 1, d)) × smoothstep(−1, −0.45, p.x) × smoothstep(1, 0.68, p.x); core = (1 −
    smoothstep(0, 0.36, d)) × smoothstep(−0.15, 0.72, p.x).
  - Diamond: d = 1.62 |p.x| + 0.74 |p.y|; body d < 0.92 (soft edge); halo exp(−5.8 × max(0, d − 0.74)) × 0.55;
    border = smoothstep(0.46, 0.84, d) × body; mask = max(body, halo); core = (1 − smoothstep(0.08, 0.36, d)) ×
    0.52; rim glow = 1.25 × border.
  - StarFlare: q = |p|; horizontal needle exp(−22 q.y) × max(0, 1 − 0.96 q.x), vertical the same with x and y
    swapped; diagonals at 45°: (exp(−26 d.y) × max(0, 1 − 1.55 d.x) + the swapped term) × 0.5; orb exp(−34 |p|²);
    mask = max of the four; core = clamp(1.1 orb + 0.55 × max(needles), 0, 1).
  - Ember: d = 1.25 |p.x| + 0.88 |p.y|; halo exp(−5.5 |p|²) × 0.55; body 1 − smoothstep(0.45, 0.68, d); mask =
    max(body, halo) × sin(π t); core = 1 − smoothstep(0.12, 0.38, d).
  - fade = 1 − smoothstep(0.42, 1, t) (Ember: 1); alpha = mask × fade, dropped below 0.012. Colour: `boostNeon(c)`
    (as `electricTeam` with 0.84 and blue × 1.32 capped at the largest channel; a colour whose channels differ by
    less than 8 % of the largest stays as it is), mixed to (1.0, 0.96, 0.92) × max(1.35, largest channel) by 0.72
    × core, plus colour × 0.55 × rim glow.
- `SparkBurst(now, at, team, accent, count, speed, dir?, sizeScale = 1, hdr = 2.3)`: for i = 0..count − 1:
  direction: with `dir`: dir + ((rand − 0.5) × 2 × s, (rand − 0.3) × 1.4 × s, (rand − 0.5) × 2 × s) in (x, height,
  y), s = cone spread (default 0.65); without: a random compass angle with height part 0.15–1.0 (before
  normalising). Normalised, × speed × (0.48 + 0.78 rand). i % 3 == 0: a Diamond, size (0.13 + 0.10 rand) ×
  sizeScale, life 0.34 + 0.24 rand, stretch 1; else a Streak, size (0.08 + 0.06 rand) × sizeScale, life 0.20 +
  0.18 rand, stretch 3.2 + 2.4 rand. Colour: i % 9 == 0 `#fff3e2`, else i % 3 == 0 accent, else team. Start
  position at ± 0.09 m (x, y) and ± 0.07 m (height) at random.
- `Embers(now, x, y, radius, team, accent, count, life = 1.05, baseHeight = 0.18)`: each at a random point of the
  disc (radius × sqrt(rand)), height baseHeight + 0.55 rand; velocity (± 0.325, 0.55 + 0.95 rand, ± 0.325); size
  0.08 + 0.09 rand; life × (0.7 + 0.55 rand); hdr 2.0; gravity −0.65, drag 1.5. Colour: i % 3 == 0 accent, else
  i % 5 == 0 `#fff2dd`, else team.
- `StarFlare(now, at, colour, size, life = 0.16, hdr = 3.2)`: one StarFlare, no velocity, gravity 0, drag 0, start
  rotation random ± 0.225 rad, spin 1.4 rad/s.

### Lights, hit-stop and body push (`CyberlaneFxRuntime.cpp`, exists, grows)
`G/fxLights.ts:6-265`; `G/sudoFx/sudoFxManager.ts:173-184, 392-395`; `G/sudoFx/bodyMotion.ts:43-121`

**Lights.** 12 slots; the 6 strongest are drawn.
- `LightBurst(now, at, colour, radius, peak, life, attack = 0.025, priority = 1)`: attack = max(0.008, attack);
  life = max(0.04, life).
- `LightHold(tag, at, colour, radius, intensity, ttl = 0.08, priority = 2)`: the live slot with this tag is
  moved and refreshed, else a slot is taken; its envelope is 1 − age / ttl (so a hold refreshed every frame stays
  near full strength and one left alone goes out linearly within its ttl).
- Slot choice: the first free slot; if none: score = priority, minus 10 for a slot whose priority is below the
  new light's; the lowest score is taken, and of equal scores the oldest.
- Envelope of a burst at age a: a < attack: a / attack; after: (1 − (a − attack) / max(0.01, life − attack))^1.45.
  A light ends at a ≥ life; one born more than 0.05 s ahead is dropped (not 0.25 s).
- strength = peak × envelope × budget; below 0.006 it is not drawn. Rank = priority × 4 + strength, highest
  first; the first six are drawn.
- What a light did in the browser (free in Unreal, `Fx.md` 5.5: one unit of strength = 260 cd): on figures and
  units attenuation 1 / (1 + d² / (0.9 r²)), cut off between d² = 1.5 r² and 3.8 r² (so reach about 1.2 to 1.95
  radii), a cel step and a rim highlight, capped at 2.0; on the wet road a narrow streak towards the camera
  (width 0.30 × clamp(r, 0.6, 2.6), reach 1.25 r towards the camera and 0.30 r away), broken by the ripples.

**Hit-stop.** `HitStop(unit, now, seconds)`: the unit's pose is held until now + seconds; a call that would end
earlier than the running one changes nothing. Visual only; the kits use 0.035 to 0.055 s.

**Body push.** 32 pushes at once, slots used in turn. life = max(0.03, life); attack = clamp(attack, 0.05, 0.9),
default 0.25; the direction is normalised (a zero direction gives no slide and no tilt). Envelope k at
t = age / life (0 outside 0 < age < life): t < attack: 1 − (1 − t / attack)²; after: (1 − (t − attack) / (1 −
attack))³. Offset of a body = sum over its pushes of dir × slide × k (ground), lift × k (up, never below 0), dir ×
tilt × k (the body's top leans towards dir); the summed slide is capped at 0.6 m and the summed tilt at 0.5 rad
(by length). A push may start in the future (`At` = the release); it does nothing until then. "Peaking in":
a push that should be furthest out `lead` seconds from now and take `back` seconds to return has rise = max(0.02,
lead), life = rise + back, attack = rise / life.

**Flow noise.** `art/vfx/gen/sudo/fx_noise_flow.webp`, repeating in both directions, trilinear, not colour-managed
(`G/sudoFx/textures.ts`). Until it loaded the browser used a 64 × 64 formula texture; not built.

### BeatDispatch.{h,cpp}
`G/game.ts:2054-2246` (events), `2455-2670` (own wind-up), `2870-2927` (own release, own shots), `3055-3090` (per-frame beats), `4100-4113` (Uplink), `4170-4180` (death), `4233-4263` (others' release), `4311-4386` (casts); `G/sudoFx/sudoFxManager.ts:199-370`; `G/camera.ts:118-166`; `G/heroFx/registry.ts`.

All ten figures have a kit (`heroFx/registry.ts:15-26`: sudo, afk, halo, hush, magpie, mvp, oma, opal, lux, volty), so every `heroFxKitOf(...)` test below is true for an Operative and false for Drones, neutrals, summons and structures. `Team` is the acting side's colour: A `#ff4f9a`, B `#d8f53a`, neutral `#e9edf4` (`colors.ts:3`). Times are seconds on the effect clock; `reduced` means the system's reduced-motion preference or the setting `reducedMotion` (`combatFeedback.ts:33`).

**When each beat is raised**

| Beat | Line | Condition in the browser | What it carries there |
|---|---|---|---|
| `basicPrep` | 3083-3090 | every frame while the own Operative has an active wind-up trail (started by `basicWindup`, below), its kit names a prep bone and that bone resolves | `At` = the prep bone; `Progress` = clamp((now − trail start) / max(0.05, 0.4 × trail life), 0, 1) |
| `basicWindup` | 2493-2494, raised from 2599 and 2640 | own Operative only, once per attack: the figure's attack timing has a wind-up trail for this kind of attack (melee or ranged), none is active yet, the time to the release is at or below that trail's lead, and the attack clip has been prepared. A melee wind-up also stamps "step-in begun" for the unit (`sudoFxManager.ts:208-213`) | `Origin` = the predicted own position; `Dir` = target − own position (zero vector without a target); `bMelee`; `Combo`; `Until` = now + time to release. The per-figure leads are attack timing (`G/basicAttackSync.ts`), Figures' numbers; the view gives the result as `view::AttackWindup::releaseAt` |
| wind-up frame (part of `basicWindup`) | 2596, 2638 | own Operative, every frame while the time to release is > 0 and at or below the figure's wind-up lead for melee or ranged | melee flag, seconds to release (= `Until − Now`) |
| `basicRangedRelease`, `basicMeleeRelease` | own 2906-2912; others 4250-4253 | own: the frame the prediction fires. Others: the `attack` event, drawn at its render time (2175, 2745), not for an own attack already predicted (2171), never for a Wrecker (4236). Melee: own = the wind-up's own decision if it made one, else target known and centre distance − own radius − target radius ≤ 1.2 m (2874); others = target known and the same distance ≤ 1.2 m (4242) | `Origin` attacker position; `At` muzzle (below); `Dir` = target − attacker, not normalised (others without target (0, 1); own without target the predicted facing); `Combo`; `bStepped` = a melee wind-up of this unit was stamped less than 0.3 s ago, and the stamp is cleared (`sudoFxManager.ts:49, 218-219`) |
| `basicShot` | own 2921-2927; others 3062-3069 | own: every frame per predicted shot that has left the muzzle, is not a hidden melee bolt and is not withdrawn; `Id` = 1,000,000,000 + the tick it was fired. Others: every frame per visible projectile of subtype `basic` whose shooter is an Operative; `Id` = entity id | `At` = the drawn head; `Dir` = own: the shot's direction; others (sin yaw, cos yaw); the runtime normalises it (`sudoFxManager.ts:352-355`). `Combo` = the shooter's current attack variant. If the kit replaces the shot bolt, the default bolt of that projectile is hidden (3068) |
| `basicHit` | 2087-2100 | `damage` event with source `basicAttack`, attacker known and still has a last position, attacker is an Operative | `At` = (target x, `th`, target y); `Dir` = the predicted flight's direction if the own predicted shot at this target lands on this tick, else target − attacker; `Origin` = attacker position; `Combo` = attacker's attack variant; `bMelee` = that flight hid its bolt, or centre distance − both radii ≤ 1.35 m (2094) |
| `cast<Shape>Anticipation` | 4358-4378 | own cast: in the frame of the command, before the server confirms (1742; never for the recall Program); others: the `cast` event not already predicted (2133-2134, 4199-4204) | see "Casts" |
| `cast<Shape>Release` | `sudoFxManager.ts:273, 281-286` | scheduled or held, see "Casts" | the same cast record |
| `projectile` | server 3058-3061; own predicted 2955-2957 | server: every frame per visible projectile of subtype `program` or `homing` whose source is an Operative. Own predicted: every frame per predicted bolt shape, `Id` = 900 + its index in this frame | server: `At` = (x, max(0.85, drawn height), y), `Dir` = (sin yaw, cos yaw). Predicted: height = the bolt's own, else 1.12 m; `Dir` = the bolt's |
| `dash` | 3075-3077 | every drawn frame of a visible Operative whose chosen clip is `dash` and whose drawn speed is above 8.5 and below 42 m/s (both exclusive). View: `Action::kind == Dash` and `Entity::speed` | `At` = feet; `Dir` = the frame's step, normalised; `bEmit` |
| `programHit` | 2102-2114 | `damage` event with source `program`, attacker known and an Operative | `At` = (target x, `th`, target y); `Dir` = target − attacker (not normalised); `Shape` = the Program's shape kind (`line`, `cone`, `circle`, `nova`, `target`, `move`, ...); `bUltimate` (below) |
| `takeHit` | 2115-2123 | every `damage` event whose target is an Operative, after the two above | `At` = (target x, 1.12, target y); `Dir` = target − attacker, or (1, 0) without attacker; `Team` = attacker's colour, neutral colour without attacker; `bHeavy` = `amount` ≥ 8 % of the target's maximum integrity (the absorbed part does not count) |
| `kill` | 2206-2213 | `kill` event with a killer seat ≥ 0 whose roster figure has a kit, and the victim's last position is known | `At` = the victim's last position; `Team` = the killer's |
| `death` | 4170-4180 | own Operative: the frame the view turns it from alive to dead (933-936). Others: the `death` event of an Operative (2184-2186) | `At` = where it stood; `Team` = its colour. The shared gear flakes (`Deaths.cpp`) always play as well |
| `respawn` | 937-942; 2054-2066 | own: the frame the view turns it from dead to alive. Others: the `respawn` event (skipped for the own id) | `At` = its position; the shared column plays unless the kit replaces `respawnColumn` |
| `uplinkChannel` | `sudoFxManager.ts:324-331`, called 4113 | every frame per active Uplink channel | `Progress`, `Anticipation`; `bMote` when now − the unit's last mote ≥ the kit's own interval for this progress and anticipation |
| `uplinkStart`, `uplinkBreak`, `uplinkDepart`, `uplinkArrive` | 4105-4113 | the tracker's transitions of this frame | `At` |
| `figure` | 3071-3072 | every frame a visible Operative is drawn | unit id, feet position, team colour |

**Heights `th`** (2096, 2109): structure 2.4 m, Operative 1.15 m, anything else max(0.55, 0.9 × radius). `takeHit` uses 1.12 m.

**Muzzle `At`** (4278-4309): the figure's muzzle bone with its local offset (the figure's profile, see `ShotBolt.cpp`; without a profile `socket_hand_r`); if the bone does not resolve: attacker position + 0.20 m along the aim at 1.15 m. SUDO only: if the bone lies less than 0.15 m ahead of the body along the aim or below 0.55 m, the point is position + 0.95 m along the aim at 1.28 m; then SUDO's point is always moved a further 0.48 m along the aim.

**Combo** (`figureAnim.ts:284, 357-369`): the index of the attack variant the figure's clip director last picked for this kind of attack; it advances by one per attack, wraps at the number of variants and returns to 0 after 1.85 s without an attack; 0 for a figure with one variant. View: `Action::combo`, `AttackWindup::combo`, `AttackRelease::combo`.

**Casts** (`sudoFxManager.ts:232-290`, `game.ts:4311-4386`)
- Shape of the beat name (`figureFx/catalog.ts:48-66`): `line`, `cone`, `circle`, `target`, `move` map to themselves; `nova` and `self` to `Self`; any other shape: aim `enemy` or `ally` to `Target`, aim `point` to `Circle`, else `Self`.
- Numbers put into the beat (4330-4346): line: `Length`, `Width`; cone: `Radius` = range, `AngleDegrees` = angle; circle and nova: `Radius`; move: `Length` = distance. Defaults when the shape has none: `Radius` 0, `AngleDegrees` 60, `Length` 0, `Width` 0.6.
- `Dir` = unit vector origin to aim, (1, 0) when they are closer than 0.0001 m; the kits' yaw is atan2(u.x, u.y). `At` = the muzzle as above.
- `Windup` = clamp(wind-up, 0.02, 0.45) s, where the wind-up passed in is max(0.05, the Program's cast time) (4372). The anticipation plays at once; the release is scheduled at now + `Windup` and runs on the first frame at or after that time.
- `DashLength` = clamp(`Length` > 0.2 ? `Length` : max(3.2, distance origin to aim), 2.8, 8).
- Held release: only the own OMA. Her render-synced casts (1701) pass a wind-up of (hit tick − clock start) / tick rate and her dash (1731) max(0.04, (launch tick − now) / tick rate); the release is then not scheduled but drawn when the game calls `releaseCast`: for the dash when her drawn body has moved more than 0.14 m from the start or the estimate is 12 ticks past the launch tick (2680-2686), for the other casts when the time left is at or below 0.008 s (2697, 2725). A held cast that is cancelled is never released; the unit's next cast replaces it. In Unreal the release of every cast is `view::CastStart::releaseAt`.
- Casts of others arrive with slot −1 and stage 0, own casts with their slot and stage.

**Ultimate** (4347-4353, 2106-2108): a cast is an ultimate if its slot is the fourth (index 3), or its Program id is `pulse`, `timestop` or `refresh`, or its shape is `nova`. Every Program id cast as an ultimate is remembered for the match; a Program hit is ultimate if its Program id is remembered, or is one of the three ids, or its shape is `nova`. View: `CastStart::ultimate`.

**Re-keying and pacing** (`sudoFxManager.ts:293-316`): a projectile id not seen for more than 0.3 s is a new shot: `Origin` becomes where it is seen now. `bShed` is true when at least 0.03 s passed since this shot last shed (true on its first frame). `bEmit` of `dash` is true when at least 0.03 s passed since this unit's last emit. Both directions are normalised by the runtime (length 0 counts as 1).

**Hit-stop** (`sudoFxManager.ts:173-184`, `units.ts:723`): `HitStop(unit, now, seconds)` holds the unit's pose until now + seconds; a later call only extends it. The body does not advance its clip while held; nothing of the rules waits. Separately from the kits, a heavy hit of priority personal or danger holds the struck body's pose for 0.05 s (`hitFeedbackModel.ts:32`, see `Contact.cpp`).

**Camera kicks (game side)**. All need `screenShake` on and `reduced` off. `kick(dir, pixels, ms, cooldown)` (`camera.ts:123-131`): a kick arriving within the cooldown of the previous one is dropped unless it is stronger; pixels are clamped to 1.5–8.5, the duration is at least 60 ms; the direction is normalised ((1, 0) if zero). Over t = age / duration the camera is displaced along the ground direction by pixels × (metres per pixel at the focus) × (1 − t)² × (0.65 + 0.35 cos(1.5π t)); the part along map y is divided by max(0.5, sin(pitch)) (`camera.ts:141-153`).

| Event | Who | Direction | Pixels | ms | Cooldown ms | Line |
|---|---|---|---|---|---|---|
| basic hit dealt | own attacker | hit `Dir` | melee 4.6; else variant index % 3 == 2: 4.2; else 2.4 | 95 | 60 | 2098-2100 |
| Program hit dealt | own attacker | hit `Dir` | 4.2; ultimate 6.0 | 110; ultimate 145 | 90 | 2111-2113 |
| heavy hit taken (≥ 8 %) | own target | hit `Dir` | 3.0 | 95 | 160 | 2120-2122 |
| kill | own killer | (0.25, 0.96) | 5.4 | 150 | 0 | 2211-2213 |
| death | own Operative | (0, 1) | 5.8 | 180 | 0 | 4175-4177 |
| Uplink depart, arrive | own Operative | (0, 1) | 3.8 | 120 | 0 | 4109-4111 |
| ultimate cast begins | own caster | (0.35, 0.94) | 6.2 | 175 | 0 | 4383, `camera.ts:134-138` |
| a kit's own `Kick` | own Operative | the kit's | the kit's | the kit's | 0 | 699-701 |
| heavy damage contact (`rig.impact`) | target or attacker is the own Operative (priority danger or personal), hit heavy (critical or ≥ 15 %), target on screen (projected within ±1.2 of the view) | contact direction | 5.5 | 115 | 300 | `combatFeedback.ts:57`, `camera.ts:118-120` |

**Ultimate zoom pulse** (4380-4385, `camera.ts:134-166`): when the own Operative begins an ultimate cast: the cut-in (shown if the setting `ultimateCutIn` is on and `reduced` is off), and, with `screenShake` on and `reduced` off, the camera moves 1.8 m towards its focus along its view axis (the allowed range of the dip is 0.4–2.0 m): in over 115 ms as 1 − (1 − t/115)², back over the next 385 ms as (1 − (t − 115)/385)^2.6, gone after 500 ms; together with the kick of the table.

**Declarations (`Runtime/BeatDispatch.h`).** Used by the files of `Private/Shared/` that read the frame or their
event (`Fx.md` 7.1) and by `CyberlaneFxSubsystem.cpp`, whose `ApplyFrame` calls the dispatch.
```cpp
#pragma once
#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"
#include "client/view/frame.h"

class UCyberlaneFxSubsystem;

/**
 * Plays the frame: the kits' beats of Fx.md section 4, the shared ids of Fx.md 7.1, the game-side reactions.
 * UCyberlaneFxSubsystem::ApplyFrame calls it once per frame and does nothing else.
 */
void CyberlaneFxDispatchFrame(UCyberlaneFxSubsystem& Subsystem, const cl::view::Frame& Frame);
/** The frame being dispatched. Valid only inside a Play call made by CyberlaneFxDispatchFrame; never kept. */
const cl::view::Frame& CyberlaneFxFrame();
/**
 * The event a shared id of kind "event" was raised for: &CyberlaneFxFrame().events[Beat.Id]. nullptr when Beat.Id
 * is no index of the frame's events (ids of the kinds beat, state and frame, and a frame-derived death).
 */
const cl::view::Event* CyberlaneFxEvent(const FCyberlaneFxBeat& Beat);
```
`CyberlaneFxFrame` returns a file-static pointer that `CyberlaneFxDispatchFrame` sets on entry and clears on
return (`check` that it is set). For a beat that is no event's (`shared.basicShot`, `shared.chargePulse`, the
kits' per-frame beats) `Beat.Id` is what `Fx.md` section 4 says or 0, and `CyberlaneFxEvent` is not called.

**Shared effects raised from the same events** (what `BeatDispatch` plays of `Private/Shared/`, by the ids of
`Fx.md` 7.1: `Contact.cpp` is `shared.contact` and, for the strike streak, `shared.strike`; `Muzzle` is
`shared.muzzle`; `ChargePulse` is `shared.chargePulse`; `Deaths` is `shared.unitDeath` and
`shared.operativeDeath`; `RespawnColumn` is `shared.respawnColumn`; `StructureFx` is `shared.structureOnline`,
`shared.structureFracture`, `shared.objectiveBurst` (its kind in `Shape`) and `shared.wreckerLanding`; `Pickups`
is `shared.pickup`, `shared.purchase`, `shared.credits`; the default bolt and its tracer are `shared.basicShot`;
`CombatLights.cpp` and `OccludedFigures.cpp` are `shared.combatLights` and `shared.occludedFigures`. The weapon
charge of `Passives.cpp` is played by that file itself, inside `shared.passives`.)

| Event or state | Line | Call |
|---|---|---|
| every `damage` event with amount + absorbed > 0 | 2086 | `Contact.cpp` (all of its section), with the Program's shape and, for an own predicted shot, its flight direction |
| a direct-strike Program's damage waiting in the queue | 1017-1022, 2005-2027 | the strike streak of `Contact.cpp` |
| `attack` event of a structure | 4244 | `Muzzle` at the structure's muzzle, direction (target − muzzle) with the vertical part 0.9 − muzzle height, team colour, scale 1.7 |
| `attack` event of a unit that is no Operative, not melee, not a Wrecker | 4259-4262 | `Muzzle` at the model's muzzle (if it has none: position + half its radius along the aim, at a height of its radius), team colour, scale 0.72 if it aims at the own Operative, else 0.40 |
| own basic-attack wind-up, the hit would be heavy | 2496-2508, 2601, 2643, 2655, 2668 | `ChargePulse` |
| active Uplink channel | 2747, 4118-4146 | `ChargePulse` on the figure's device bone |
| a figure's weapon charge (`Passives.cpp`) above 0.05 | `figureFx/renderer.ts:216-222`, `game.ts:704` | `ChargePulse` at the charge bone with the passive's scale and level |
| `death` of a unit that is no Operative and no structure | 2188-2189 | Wrecker: `StructureFx` objective burst `wrecker`; else `Deaths` unit death |
| Operative down (see `death`) | 4171-4172 | `Deaths` gear flakes from the bone `rightShoulder` |
| respawn (see `respawn`) | 939, 2060 | `RespawnColumn` unless replaced |
| `structure` event, the structure visible to the team or the fog at it above 0.5 | 2217-2227 | destroyed: objective burst `core` (kind core) or `node`; down: `gate`; otherwise (restored): structure online |
| an outer or middle structure's drawn state turns from intact to damaged while visible | `units.ts:1096`, `game.ts:667-669` | `StructureFx` fracture |
| `objective` event `captured` with a team | 2238-2241 | objective burst `relay` at the Relay, the capturing team's colour |
| a Wrecker's landing | 2741, `units.ts:802` | `StructureFx` ground impact at Wrecker position + 1.45 m along its facing |
| `pickup` event with an implemented buff | 2232 | `Pickups` pickup at the unit |
| `purchase` event while the own Operative lives | 1002 | `Pickups` purchase at the own drawn position |
| `lastHit` event not denied | 2143-2161 | `Pickups` credits diamond at the target (if the target's position is unknown: at the own Operative) |
| every frame per default bolt in flight | 3079-3081 | the tracer of `ShotBolt.cpp`, width 0.16 m for a biting unit's shot, else 0.11 m |
| every frame | 3032-3052 | `CombatLights.cpp` |
| every frame | 3096, 3719-3824, 3110 | `OccludedFigures.cpp` |

Not raised for a figure with a kit (so never): `vfx.figureMuzzle` (2906, 4249) and `vfx.figureCastBurst` (4393).

### Holograms.{h,cpp}
`G/holograms.ts:1-417`, `G/holoPatterns.ts:1-369`, `G/vfxWarningCircle.ts:1-30`, `G/colors.ts:3`

Flat shapes on the road. Immediate mode: every frame the callers hand in what they want shown (`Draw(shape, style)`), plus flashes that outlive the frame (`Flash(shape, style)`). Each item is one quad on the ground; shape, outline, ticks and pattern are a distance field in the pixel shader. Patterns are measured in map metres (they keep their size whatever the shape), outlines and ticks in screen pixels (`px` = metres per pixel at the pixel, at least 0.0001).

**Declarations (`Runtime/Holograms.h`).** Used by `ProgramFx.cpp`, `AimIndicator.cpp` and `WallMarks.cpp` (which
draw) and by `CyberlaneFxSubsystem.cpp` (`Step`, the last step of `Fx.md` 5, "A frame"). Positions and lengths are Unreal
centimetres like everything a file hands the runtime; the numbers of this section are metres.
```cpp
#pragma once
#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"

enum class ECyberlaneHoloKind : uint8 { Line, Cone, Circle, Ring, Target, Range, Bolt, Shield };
enum class ECyberlaneHoloLook : uint8 { None, Kinetic, Tech, Override };

/** One flat shape ("Shapes"); the limits of that table are applied by Draw and Flash, not by the caller. */
struct FCyberlaneHoloShape {
  ECyberlaneHoloKind Kind = ECyberlaneHoloKind::Circle;
  FVector At = FVector::ZeroVector;        // the shape's point on the ground (Z is not read): a line's start, a cone's apex, a centre, a bolt's head
  FVector2D Dir = FVector2D(1, 0);         // +u, a unit vector in the ground plane; (1, 0) for a shape without a direction
  float Length = 0.f;                      // Line: length. Bolt: travel so far, negative = no limit
  float Width = 0.f;                       // Line, Bolt: full width
  float Radius = 0.f;                      // Cone: range. Circle, Target, Range, Shield: radius. Ring: outer radius
  float Inner = 0.f;                       // Ring: inner radius
  float AngleDegrees = 0.f;                // Cone: full angle
  float Height = 10.f;                     // Bolt: flight height
};

/** How it is drawn ("Style"). */
struct FCyberlaneHoloStyle {
  FLinearColor Colour = FLinearColor::White;
  ECyberlaneHoloLook Look = ECyberlaneHoloLook::None;
  float Opacity = -1.f;                    // negative: the default (0.7 for Draw, 1 for Flash); else clamped to 0..1
  bool bWarn = false;
  float Progress = -1.f;                   // negative: none; else 0..1
  bool bInvalid = false;
};

/** The four layers of one runtime. */
class FCyberlaneFxHolograms {
public:
  /** Shows the shape in the frame of this call only (immediate mode: asked again every frame it is to stay). */
  void Draw(const FCyberlaneHoloShape& Shape, const FCyberlaneHoloStyle& Style);
  /** Shows it for 250 ms from Now ("Flash"), without further calls. */
  void Flash(double Now, const FCyberlaneHoloShape& Shape, const FCyberlaneHoloStyle& Style);
  /** Writes the layers from the Draw calls since the last Step and the live flashes, then forgets the Draw calls. */
  void Step(double Now);
};

/** The holograms of a runtime: one object per world, kept as "MeshPools" says. */
FCyberlaneFxHolograms& CyberlaneFxHolograms(FCyberlaneFxRuntime& Runtime);
```
The layer of an item follows from its kind and `bWarn` ("Layers"); the caller does not choose it.

**Layers** (`holograms.ts:296-299, 383`). Four instanced layers, each a quad set at a fixed height:

| Layer | Holds | Height m | Draw order | Start capacity |
|---|---|---|---|---|
| range | kind `range` | 0.07 | 4 | 16 |
| zone | `line`, `cone`, `circle`, `ring` | 0.05 | 4.5 | 64 |
| mark | `target`, `bolt`, `shield` | 0.10 | 5.5 | 64 |
| warn | anything with the warn style, whatever its kind | 0.09 | 8 | 16 |

A full layer doubles its capacity. Draw orders sit below the mesh pools (6.45 to 9.05). Material: translucent, plain alpha blending (the shader returns colour divided by alpha, and alpha), no depth write, depth test on, two-sided. Time for all animation wraps at 600 s. A `bolt` is lifted in the vertex stage by `height − 0.1` above its layer, so it flies at `height` (default 0.1 m).

The warn layer is drawn a second time as the "fallen rim" (order 8.1, no depth test, only where the stencil marks a fallen Operative's body, only while one exists): for warn items of kind line, cone, circle, ring it draws only the outline (half width 1.9 px × lineK, hot colour; for the warning circle below, its rim colour) so that an enemy announcement stays readable across a body lying on the road.

**Style** (`holograms.ts:26-39`): `color`, `look` (kinetic, tech, override, none), `opacity` (default 0.7 for `Draw`, 1 for `Flash`, clamped 0..1), `warn`, `progress` (0..1, absent = none), `invalid`.
Team colours: A `#ff4f9a`, B `#d8f53a`, neutral `#e9edf4` (given as sRGB, used linear).

**Shapes** (local frame: origin at the shape's point, `+u` along its direction, `v` to the side; a shape without a direction uses u = map +x). Limits applied on entry (`holograms.ts:113-203`):

| Kind | Parameters after limits | Area and outline | Ticks (lines from → to, in metres) | Progress runs |
|---|---|---|---|---|
| `line` | L = max(0.1, length), w = max(0.03, width/2), head h = min(1.6 w, 0.35 L) | rectangle u 0..L, \|v\| ≤ w, whose last h metres taper to a point at (L, 0) | at the caster, both sides: (0, w+0.10) → (0, w+0.42); halfway along the body at u = (L−h)/2, both sides: (·, w+0.12) → (·, w+0.40); beyond the tip a crossbar at u = L+0.18 from v = −0.3 to +0.3 | along u, 0..L |
| `cone` | R = max(0.1, range), half angle = max(1°, angle)/2; an angle ≥ 359.5° is drawn as `circle` of R | sector around +u | on the axis outside the arc: R+0.12 → R+0.42; at the middle of each straight edge (R/2 from the apex), outward along the edge's normal: 0.12 → 0.40; behind the apex on the axis (only if the half angle is below 90°): −0.14 → −0.44 | distance from the apex, 0..R |
| `circle` | r = max(0.05, radius) | disc | four, on ±u and ±v: r+0.12 → r+0.42 | distance from the centre, 0..r |
| `ring` | inner = max(0, min(inner, outer)), outer = max(inner+0.05, outer) | band between the radii (outline on both edges) | four outside: outer+0.12 → outer+0.42; if inner > 0.8, four inside: inner−0.12 → inner−0.36 | from inner to outer |
| `target` | r = max(0.1, radius) | four corner brackets on a square of half side s = (r+0.32) × (1 + 0.8 × (1 − progress)) + 0.035 sin(5 t) (no progress = closed, factor 1); each bracket two legs of length max(0.18, 0.4 s); a faint pattern disc of radius r+0.14 with fill × 0.55, no inner edge glow; bracket line 1.45 × the normal width | none | no fill; the progress only closes the brackets from 1.8 × to 1 × |
| `range` | r = max(0.2, radius) | thin circle, no fill; a glow inside the edge of strength 0.12 at the edge falling to 0 at 0.9 m inside (smoothstep) | twelve, every 30°, pointing inwards from r−0.10 to r−0.30; every third one (every 90°) to r−0.55 | none |
| `bolt` | w = max(0.04, width/2), length len = min(0.55 + 2.5 w, 0.12 + travel) (travel absent = no limit), `height` | see below | none | none |
| `shield` | r = max(0.1, radius) (apothem) | hexagon turning at 0.35 rad/s; fill × 0.45, inner edge glow × 2.0 | six at the corners, radially: 1.1547 r + 0.08 → 1.1547 r + 0.30 | none |

Quad margins around a shape: 0.75 m for line, cone, circle, ring; target (r+0.32) × 1.8 + 0.35; range r + 0.35; bolt 0.4 m behind the tail and ahead of the head (head reach 2.2 w), 0.45 m to the sides; shield 1.1547 r + 0.4.

**Bolt** (`holoPatterns.ts:257-265, 303-307`): the head is at the origin, the tail reaches `len` behind it. k = clamp(1 + u/len, 0, 1) (0 at the tail's end, 1 from the head on). Width at k: max(0.045, w × lerp(0.12, 0.55, k)). q = (max(0, u), v) / width, ρ = |q|². Three layers, composited in this order: halo 0.22 e^(−ρ) k in the team colour; plume e^(−2.2ρ) k² in the team colour; core e^(−7ρ) k⁴ in the hot colour. All × lineK. A bolt shows no pattern.

**Colours and common factors** (`holoPatterns.ts:287-292`): col = the style's colour, or grey (0.30, 0.32, 0.36) when invalid. pulse = 0.5 + 0.5 sin(15.7 t) under warn (2.5 per second), else 0. hot = col mixed towards white by 0.22 (warn: 0.30 + 0.35 pulse), plus 0.45 × flash. lineK = min(1, 1.5 × opacity): lines keep full strength down to an opacity of 0.67, fills follow the opacity directly.
`stroke(d, hw)` below is a line of half width `hw` pixels (coverage clamp(hw + 0.5 − |d|/px, 0, 1)); `inside(d)` is clamp(0.5 − d/px, 0, 1).

**Composition of every kind but bolt**, bottom to top (`holoPatterns.ts:308-362`):
1. Warn only: a dark halo outside the outline, black at alpha 0.5 at the edge falling to 0 at 0.45 m outside (smoothstep).
2. Fill, inside the area, colour col, alpha = (base + pattern + 0.14 × lit + 0.2 × edge × edgeGlow + 0.25 × flash) × fill factor × opacity. base = 0.10 (0.07 for look none). edge = 1 at the outline falling to 0 at 0.55 m inside (smoothstep). Under warn the fill is × (0.8 + 0.45 pulse). With a progress, the pattern in the part not yet reached is × 0.45. Invalid halves the pattern.
3. With a progress: the reached part gets an extra col layer of alpha 0.22 (warn: 0.30 + 0.12 pulse) × opacity; the front (the line where reached meets unreached, at progress × full length) is a hot stroke of half width 1.2 px, alpha 0.95 × lineK.
4. Warn only: edges marching inwards: hot strokes of half width 0.9 px, 0.55 m apart, moving inwards at 1.3 m/s, alpha 0.55 × lineK, fading out between 0.15 and 1.5 m inside the outline.
5. Outline: a glow e^(−d/0.14 m) × 0.22 (warn 0.40) in col (none when invalid); the line in hot, half width 1.1 px (warn 1.9 px), × the kind's width factor, alpha lineK; inside it a white core of half width 0.36 × that, alpha 0.8 × lineK (none when invalid); ticks in hot, half width 0.85 px (warn 1.2), alpha 0.8 × lineK.
6. Flash > 0: a ripple leaves the outline: a hot stroke of half width 1.4 px at (1 − flash) × 0.7 m outside the outline, alpha = flash.
7. Invalid: the outline is dashed (full for 55 % and 0.3 for 45 % of every 0.5 m, measured along map x + y), and the whole item is × 0.75.
Pixels below alpha 0.004 are dropped.

**Patterns: the damage type** (`holoPatterns.ts:91-138`; strength in the fill: kinetic × 0.5, tech × 0.45, override × 0.5, none × 0.55):

| Look | Draws |
|---|---|
| kinetic | diagonal hatching: lines along map (1, −1), one every 0.36 m, half width 0.75 px, drifting 0.35 spacings per second (0.126 m/s) |
| tech | honeycomb, 0.5 m across the flats, edges of half width 0.6 px; 7 % of the cells are lit (fill + 0.14), chosen anew twice a second |
| override | horizontal interference blocks: rows 0.13 m high (map y), each row cut into segments of one width per row between 0.22 and 0.85 m; 44 % of the segments are on, at a strength of 0.55 to 1; on a clock of 7 steps per second 7 % of the segments flip and 14 % of the rows shift sideways by up to ±0.45 m; blocks show only inside clumps of 1.3 m × 0.62 m, half of which are on; on top, 3 % of the segments spark at 0.8 per step, clumps or not |
| none | dots 0.6 m apart, every second row offset by half, each of radius 1.5 px |

**The warning circle** (`vfxWarningCircle.ts`): a `circle` with warn and a progress, not flashing (an enemy telegraph; an enemy wind-up of a circle, of a cone ≥ 359.5° or of a nova) is drawn by its own, quieter rule and gets none of steps 1 to 7: fill inside the circle in the team colour at alpha (0.065 + 0.025 inside the reached part + 0.03 × pattern) × opacity; the front at radius × progress as a team-colour stroke of half width 0.65 px, alpha 0.48 × opacity; a dark edge (0.018, 0.022, 0.029) of half width 2.15 px, alpha 0.75, under the rim; the rim in the team colour mixed 39 % towards white, half width 1.0 px. Everything × min(1, 1.5 × opacity). No pulse, no marching edges, no halo, no ticks.

**Flash** (`holograms.ts:47, 329-358`): 250 ms. k = 1 − age/250 ms; the item is drawn each frame with opacity × k^0.7 and flash = k (hotter colour, fill + 0.25 k, the ripple of step 6). The flash list grows as needed.

### The shared particles (`SharedPools.cpp` registers their pools; drawn by the `Shared/` files Contact, Muzzle, ChargePulse, Deaths, RespawnColumn, StructureFx, Pickups)
`G/vfx.ts:12-79, 261-326`, `G/vfxParticle.ts:1-52`, `G/vfxShaders.ts:1-161`

The browser draws all of these files' pieces as instances of one quad. The recipes below name a shape, an orientation and numbers; this block says what they mean. In Unreal each shape is one shared pool with its own `.ush`.

- A piece has local coordinates p in [−1, 1]²; `size` is the half-extent in metres (a piece of size 1 is 2 m across). r = |p|, a = atan2(p.y, p.x).
- Orientation. *Ground*: flat on the road at height 0.07 m unless a height is given, not rotated. *Billboard*: faces the camera; half-width `size`, half-height `tall` (if `tall` is 0, `size`). *Along*: a ribbon along a ground direction; half-length `size`, half-width `tall` (if 0, 0.4 × size); its width turns to the camera (seen end-on it takes the camera's right).
- Life. t = (age − delay) / life, 0 to 1; the piece does not exist before its delay. e = 1 − (1 − t)³. Size at t = size × (1 + (grow − 1) × t), `grow` 1 unless given. Height = start height + `vh` × (age − delay), `vh` 0 unless given.
- Defaults: alpha 1, colour as given, `seed` a random number 0–1 per piece.
- Blend: ordinary alpha (not premultiplied, not additive), no depth write, two-sided, drawn after the world (order 7, below the mesh pools' 8.3–9.05). A pixel below alpha 0.004 is dropped. Every shape's alpha is multiplied by the piece's alpha. Edges are antialiased over 1.5 pixels.
- Capacity 640 instances; when 560 are alive the oldest is dropped for a new one.

Shapes that are used (number = `vfxParticle.ts` id):

| Shape | Draws |
|---|---|
| Ring (0) | a circle line: radius grows from `extra` to 0.95 (of size) with e; half-thickness from 0.11 to 0.012 with t; alpha × (1 − t²) |
| Shards (2) | n = max(`extra`, 4) radial slivers, one per equal sector, the sectors turned by `seed`. Each sliver: inner end at radius (0.16 → 0.78 with e) × (0.75–1.25 by hash), length (0.34 → 0.06 with t) × (0.6–1.4 by hash), half-width 0.035; alpha × (1 − t²) |
| Streak (6) | with `along` 0 at the tail and 1 at the head: half-width 0.08 + 0.92 × along² of the ribbon's half-width, alpha along²; for along ≥ 0.45 the inner 38 % of the width is white |
| Column (7) | with `up` 0 at the bottom and 1 at the top: half-width (0.75 → 0.22 with t) × (1 → 0.55 with up); cut into 7 horizontal bands of which the upper 66 % of each is lit, the bands scrolling upward by 5 × `extra` band lengths over the life (phase offset `seed`); fades out between up 0.55 and 1; alpha × (1 − t²); the inner 30 % of the width is mixed half-way to white |
| Diamond (8) | a square on its corner (\|x\| + \|y\|): outline at 0.78 with half-thickness 0.09, and a filled centre up to 0.36 at alpha `extra`; alpha × (1 − t²) |
| Splinters (11) | five kite-shaped flakes thrown forward from the entry point (−0.74, 0): flake k = −2…2 flies along normalize(1, 0.64 k) and sits at (0.12 → 0.91 with e) × (1.28 − 0.10 \|k\|) from the entry point; along its axis it reaches from −0.26 to +0.33 with half-width min(0.52 × (u + 0.26), 0.31 × (0.33 − u)) × (1 − 0.45 t). Plus a crease on the entry side: a "<" of two lines \|x + 0.70 − 0.54 \|y\|\| ≤ (0.115 → 0.015 with e), no taller than \|y\| ≤ 0.58 × (1 − t). Colour: within 0.013 of an edge 30 % of the piece's colour, further in the colour, deeper than 0.051 white. Alpha full to t = 0.63, then to 0 at t = 1. The gaps between flakes stay open |
| GearFlakes (12) | three bevelled chips leaving the centre along (0.77, 0.64), (−0.94, 0.34) and (0.95, −0.31): distance from the centre 0.22 + 0.57 e (third chip 0.22 + 0.29 e); each drops by 0.62 t² (third chip a further 0.18 from the start); all shrink by × (1 − 0.68 t). A chip is 0.24 (first) or 0.16 (others) half-long along its direction, 0.085 half-wide across a sheared axis (v − 0.39 u), with one corner cut (0.18 − u − 1.4 v ≥ 0). Colour: within 0.016 of the edge 10 % of the colour; the face is the colour, its upper side (v > 0.012) mixed 42 % towards near-white (0.95). Alpha full to t = 0.61, then to 0 at t = 1. The middle stays clear |
| ChargeGlow (14) | heat = exp(−6 r²); alpha heat × (0.45 + 0.55 × `extra`); colour mixed to white by heat × `extra` (`extra` = charge level 0–1) |
| Smoke (16) | a lobed puff: alpha 1 at r + lobes ≤ 0.35 falling to 0 at 0.92, lobes = 0.07 sin(5a + 2π seed) + 0.04 sin(9a); alpha × sin(π t) |
| Glow (17) | exp(−5 r²) × (1 − smoothstep(0.6, 1, r)) × (1 − t)² |
| Pressure (18) | a dust front: a soft ring at radius 0.18 + 0.65 t, wobbling by 0.028 sin(7a + seed); alpha exp(−48 d²) with d the distance to the front, × (1 − smoothstep(0.64, 1, r)) × (1 − t)² |

**Pools and files of the eleven shapes** (registered by `Runtime/SharedPools.cpp`; names by `Fx.md` 5.1 and 5.3,
so pool `shared:particleRing` has the function `float4 FxSharedParticleRing(FCyberlaneFxPixel P)` and the material
`/Game/Fx/M_SharedParticleRing`). Every one: unit shape a quad from −1 to 1 on local X and Y (UV 0..1, p = UV × 2
− 1), order 7, no noise, no ground fade, one shader text of its own.

| File | Registers | Answers to |
|---|---|---|
| `Runtime/SharedPools.cpp` | `shared:particleRing`, `shared:particleShards`, `shared:particleStreak`, `shared:particleColumn`, `shared:particleDiamond`, `shared:particleSplinters`, `shared:particleGearFlakes`, `shared:particleChargeGlow`, `shared:particleSmoke`, `shared:particleGlow`, `shared:particlePressure` and `Shaders/Shared/{ParticleRing,ParticleShards,ParticleStreak,ParticleColumn,ParticleDiamond,ParticleSplinters,ParticleGearFlakes,ParticleChargeGlow,ParticleSmoke,ParticleGlow,ParticlePressure}.ush` | `G/vfx.ts:12-79, 261-326`, `G/vfxParticle.ts:1-52`, `G/vfxShaders.ts:1-161` |

How a piece of the recipes becomes an `FCyberlaneFxMesh` on these pools: `Pool` the shape's pool; `Life`, `Delay`
as given; `At` the piece's point; `Velocity` (0, 0, `vh`); `Scale0` = (size, tall or its default, 1) and `Scale1`
= `Scale0` × `grow` with `Ease` 1 (so the size runs linearly in t, as the browser's did); *Ground*: no rotation,
the quad lying on the road; *Billboard*: `bBillboard`; *Along*: yaw of the ground direction, the quad's X along
it; `Team` = the piece's colour; `Extra` = (`extra`, `seed`, the piece's alpha, 0). The shaders read `P.T`,
`P.UV`, `P.Team` and `P.Extra` and neither `P.Intensity` (a particle's colour is not scaled by the budget) nor
`Mode`, `P1`, `Accent`; they return colour × alpha and alpha. Not copied from the browser: its one capacity of
640 pieces for all shapes together (the oldest dropped from 560 alive on). Each of the eleven pools has `Count`
128 and takes its oldest slot when full ("MeshPools", slot choice); the number is free, since the browser's
capacity cannot be split by shape from the code.

## ShotBolt.cpp
`G/figureFx/boltShader.ts:10-196`, `G/vfxBolt.ts:5-46`, `G/attackPredict.ts:9-82`, `G/vfxAttackFlight.ts:155-203` (look only), `G/units.ts:101, 265-267, 281-282, 369-376, 392-418, 777-789`, `G/game.ts:2402-2406, 2425-2428, 3062-3068, 3079-3081`

**Purpose.** The basic shot in flight: one flat bolt per projectile, with the silhouette of the shooting figure (ten styles) or the default bolt for shooters without a figure (Drones, structures, neutrals, turrets).

**When.** Every frame, for every `view::Entity` with `kind == EntityKind::Projectile` and `subtype == "basic"` that is drawn (`presence > 0`). The own Operative's predicted shot is the same entity with `predicted == true`. The figure is that of the entity `sourceId`. Not drawn: shots whose source is a Wrecker (`game.ts:2401`), and shots of a figure whose kit replaces `shotBolt` (HALO, HUSH: the kit's `basicShot` beat draws them; `game.ts:3068`, `attackPredict.ts:20, 72`). Program projectiles (`subtype` `program`, `homing`) are holograms of ProgramFx.cpp.

**Pools.** One pool `ShotBolt` (shape: unit quad 1 × 1, one segment). The browser had 12 meshes for own predicted shots (`attackPredict.ts:9`) and one mesh per projectile entity otherwise; a count is not fixed by the code for foreign shots (not determinable from the code: an upper bound of simultaneous basic projectiles; 64 is a safe size). Draw order 6 for predicted shots (`attackPredict.ts:25`); entity bolts have no explicit order (0). Alpha blending (not additive), no depth write, two-sided.

**Geometry (both bolts).** The quad is a ribbon around its flight axis that always faces the camera: the head (uv.x = 1) sits at the instance position, the tail (uv.x = 0) lies `Length × scaleZ` behind it along the flight direction, and the width spans the screen-space normal of the projected axis: full width `Width × scaleY` (quad y from −0.5 to +0.5). In the shader `x` = uv.x (0 tail, 1 head) and `y` = uv.y·2 − 1 (−1 to +1 across).

**Colour rule of the nine non-SUDO styles** (`boltShader.ts:143-158`): each style yields `mask` (shape), `core` and `accentMask`. Pixels with mask < 0.02 are dropped. Colour = mix(team × 0.28, team, smoothstep(0.05, 0.45, mask)); then mixed towards the figure's accent by accentMask × 0.48; then towards white by core × 0.82. Alpha = mask × opacity. `fill(d)` below means 1 where d < 0, antialiased over max(1.3 × pixel width of d, 0.015).

**SUDO's colour** (`:146-152`): neonInk = max(team − 0.90 × min channel, 0); if its red > 2 × green and blue > 1.5 × green, blue × 1.38 (capped at 1). fieryAcc = max(accent − 0.85 × min channel of accent, 0). Colour = mix(neonInk × 1.35, fieryAcc × 1.65, accentMask × 0.65), then mixed towards (1.0, 0.97, 0.92) × 2.2 by core × 0.94.

**Burning (BITE).** For the own predicted shot, when the own Operative holds the camp buff BITE (`view::CampBuff` named `BITE` in `Entity::buffs` of the source): every pixel with x < 0.62 is mixed 72 % towards (1.0, 0.24, 0.05) (`boltShader.ts:157`, `attackPredict.ts:80`, `game.ts:2428`). For a shot entity of any BITE holder the browser added two additive pieces to the bolt instead (`units.ts:265-267, 411-417`): a sphere of radius 0.30 m (12 × 8 segments) at the head and a cone of radius 0.16 m and length 0.70 m pointing backwards, centred 0.45 m behind the head; colour #ff6a2a, opacity 0.6, additive, no depth write.

### The ten silhouettes
Length and width in metres (`shot.length`, `shot.width` of each profile, lines 40-46 of `G/figureFx/<figure>.ts`; LUX and AFK lines 20-26). Accent = `accentHex` of the profile.

| Figure | Style | Length | Width | Accent |
|---|---|---|---|---|
| SUDO | 0 | 3.15 | 0.68 | #ffb482 |
| HUSH | 1 | 1.65 | 0.42 | #ede6d8 |
| LUX | 2 | 1.85 | 0.40 | #f5d996 |
| MAGPIE | 3 | 1.65 | 0.40 | #f2873d |
| VOLTY | 4 | 1.80 | 0.46 | #ecffa8 |
| HALO | 5 | 1.85 | 0.44 | #9ec4ff |
| AFK | 6 | 1.85 | 0.40 | #f08c7a |
| OMA | 7 | 1.95 | 0.36 | #aad8ff |
| OPAL | 8 | 1.85 | 0.42 | #dccdff |
| MVP | 9 | 1.85 | 0.44 | #ebc76a |

What each style draws (`boltShader.ts:54-141`), in the shader's x, y:

- **0 SUDO, energy lance.** head = exp(−((x − 0.88)·5.6)² − (y·2.6)²). taperW = mix(0.05, 0.46, smoothstep(0, 0.88, x)) × smoothstep(1.0, 0.89, x). body = exp(−(y / max(taperW, 0.03))² × 2.4) × smoothstep(0, 0.32, x). Two slipstream pairs beside the body: slip1 = exp(−((|y| − mix(0.14, 0.56, smoothstep(0.08, 0.78, x))) / 0.11)²) × smoothstep(0.02, 0.30, x) × smoothstep(0.95, 0.70, x) × 0.85; slip2 = exp(−((|y| − mix(0.32, 0.82, smoothstep(0.15, 0.72, x))) / 0.09)²) × smoothstep(0.06, 0.35, x) × smoothstep(0.88, 0.60, x) × 0.58. mask = max of the four, clamped. core = clamp(exp(−(y / max(taperW × 0.32, 0.02))² × 3.8) × smoothstep(0.15, 0.88, x) + head × 1.15). accentMask = clamp(slip1 × 0.78 + body × (1 − core) × 0.55).
- **1 HUSH, soft slug.** width = mix(0.10, 0.80, smoothstep(0, 0.86, x)); q = (max(0, x − 0.82) / 0.18, y / width); r² = q·q. mask = exp(−2.5 r²) × smoothstep(0, 0.65, x); core = exp(−8 r²) × smoothstep(0.35, 0.9, x); accentMask = mask × (1 − core) × 0.45. (Not drawn in play: HUSH's kit replaces the bolt.)
- **2 LUX, diamond dart in a ring.** sCurve = 0.22 sin((x − 0.1)·7.5) × (1 − smoothstep(0.55, 0.95, x)). Dart: |y − sCurve| < min(0.72 x, 2.1 (1 − x)) × 0.58. Ring: | length((x − 0.62)·2.4, 1.15 y) − 0.68 | < 0.12. mask = max(dart, ring); core = fill(|y − sCurve| − 0.16) for x ≥ 0.35; accentMask = the ring.
- **3 MAGPIE, sawtooth scrap bolt.** teeth = 0.24 × |fract(7x) − 0.5| × 2. Body: |y| < min(0.95 x, 2.3 (1 − x)) × 0.58 + teeth (teeth only for 0.25 ≤ x ≤ 0.82). core = fill(|y| − 0.18) for x ≥ 0.42; accentMask = fill(|y| − 0.46) for 0.20 ≤ x ≤ 0.72, × (1 − core).
- **4 VOLTY, zigzag bolt with two bubbles.** zig = 0.36 × (|fract(3.8x + 0.15) − 0.5| × 4 − 1) × (1 − smoothstep(0.75, 1.0, x)). Bolt: |y − zig| < mix(0.14, 0.34, x). Bubbles: length((x − 0.18)·3, y − 0.48) < 0.18 and length((x − 0.38)·3, y + 0.52) < 0.15. mask = max of the three; core = fill(|y − zig| − 0.11); accentMask = the bubbles.
- **5 HALO, sound wave.** wave = 0.44 sin(12.566 x) sin(π x). Ribbon: |y − wave| < mix(0.14, 0.30, x). Head: length((x − 0.80)·2.8, y) < 0.46. core = fill(|y − wave| − 0.10); accentMask = two bars | |y| − 0.58 | < 0.08 for 0.35 ≤ x ≤ 0.85. (Not drawn in play: HALO's kit replaces the bolt.)
- **6 AFK, keycap block.** Keycap: max(|x − 0.74| − 0.22, |y| − 0.54) < 0. Inner: max(|x − 0.74| − 0.13, |y| − 0.34) < 0. Dashed wake: |y| < 0.14 for x ≤ 0.52 where fract(9x) ≥ 0.35. mask = max(keycap, dashes); core = inner; accentMask = fill(|keycap + 0.05| − 0.05) (a line just inside the keycap's edge).
- **7 OMA, drafting needle.** Shaft: |y| < mix(0.08, 0.20, x) for x ≤ 0.96. Tip (x ≥ 0.72): |y| < max(0, (1 − x)·3.2) × 0.48. Ticks: |y| < 0.48 where fract(10x) ≥ 0.72, for 0.12 ≤ x ≤ 0.72. mask = max of the three; core = fill(|y| − 0.08) for x ≥ 0.30; accentMask = the ticks.
- **8 OPAL, oval prism spear.** oval = length((x − 0.68)·1.9, 1.15 y) − 0.54; ring = |oval| < 0.11. Spear (x ≥ 0.15): |y| < min(0.8 (x − 0.15), 2.2 (1 − x)) × 0.42. Dots: length((x − 0.18)·3.2, y − 0.22) < 0.13 and length((x − 0.32)·3.2, y + 0.26) < 0.11. mask = max of all; core = length((x − 0.72)·2.8, 1.8 y) < 0.26; accentMask = ring and dots.
- **9 MVP, gear head with tick trail.** g = ((x − 0.72)·2.3, 1.15 y), gr = |g|, ga = its angle; tooth = 0.09 where sin(8 ga) ≥ 0 (eight teeth). Gear rim: |gr − (0.44 + tooth)| < 0.13. Hub: gr < 0.18. Ticks: |y| < 0.16 for x ≤ 0.48 where fract(8.5x) ≥ 0.45. mask = max of the three; core = hub; accentMask = rim.

### Flight look
- **Shot entity** (`units.ts:777-789`): base height 1.0 m. A shot that leaves from a muzzle starts at the muzzle and closes onto the entity's path: position = entity position + offset × k, offset = muzzle − (origin.x, 1.0, origin.y), k = min(1, distance to target / distance at birth) if a target is known, else max(0, 1 − age / 0.3 s). The long axis looks at the target at height 0.65 m (0.9 m for a structure's bolt). Uniform scale 1. Figure and Drone shots (not a structure's bolt) grow in length over the first frames: scaleZ = min(1, 0.12 + age × 14) (age in seconds). `amplified` (the own Operative's shot whose `Self::attackDamage` is at least 15 % of the target's `maxIntegrity`, `game.ts:2405`): scale x and y × 1.65.
- **Own predicted shot** (`attackPredict.ts:63-81`, `vfxAttackFlight.ts:155-203`): starts min(distance, 0.65) m ahead of the Operative at height 1.25 m and is moved to the muzzle socket of the profile at once (`game.ts:2901`). Its height closes on the target height by the same fraction as its ground travel: 2.2 m for a target of radius > 1 m, 1.15 m for an Operative, 0.6 m otherwise (`game.ts:2447`). The ground travel aims at the target's edge at 0.78 × radius. The drawn head leads the flight position by min(0.24, 0.25 × travelled metres) (min(0.12, 0.15 × travelled) for figures with synced arrival). Yaw = atan2(dx, dy), no pitch. scaleZ = min(1, (0.12 + travelled) / Length), × 1.2 when amplified; scaleY 1.65 when amplified. Opacity 1; a shot taken back fades linearly to 0 over 120 ms. Hidden while it waits for its muzzle and when the attack is a melee strike (all ten figures hide the bolt on melee, `basicAttackSync.ts:259`).
- The unit tables give no spin and no arc: the bolt flies straight.

### Default bolt (Drones, structures, neutrals, turrets)
`vfxBolt.ts:5-46`. Used when the source has no figure profile (`units.ts:372-376`). Length 1.60 m, width 0.33 m, same camera-facing ribbon. Shader: tail = smoothstep(0, 0.82, x); width = 0.10 + 0.78 tail; tip = max(0, (x − 0.82) / 0.18); d = y² / width² + tip²; alpha = (1 − smoothstep(0.45, 1.0, d)) × smoothstep(0, 0.42, x), dropped below 0.01. Colour = mix(team, white, tail × exp(−4 d)). Team colour is the shot's team (`TEAM_COLOR`); a neutral's is the neutral colour. A structure's bolt (`shot.bolt`) additionally drags a tracer, redrawn each frame from the head's motion (`game.ts:3079-3081`, `vfx.ts:231-253`): one streak of length 1.5 m centred 0.75 m behind the head along the direction of the last movement, height 0.11 m (0.16 m if the source holds BITE), team colour, alpha 0.95; the streak's shape (`vfxShaders.ts:78-82`): along = 0 at the tail to 1 at the head, half-width = mix(0.08, 1.0, along²), alpha × along², white inside 0.38 of the half-width where along ≥ 0.45.

## HandTrails.cpp
`G/figureFx/renderer.ts:12-14, 71-85, 99-163, 225-298`, `G/figureFx/arcPaths.ts:5-136`, `G/figureFx/ribbonShader.ts:17-88`, `G/figureFx/planner.ts:45-165, 217-221`, `G/figureFx/pools.ts:4-5, 10-44`, `G/basicAttackSync.ts:60-72, 259-277`, `G/game.ts:2459-2495, 2597-2599, 2639-2641, 2880-2898, 4248, 4388-4393, 1740, 2684, 2715, 4198`

**Purpose.** A ribbon behind the attacking or casting hand (or tail, cane, key): one per gesture, in the figure's style, lasting 0.20 to 0.46 s.

**Who gets one.** A figure whose profile has the spec and whose kit does not replace `handTrails`. Drawn in play: SUDO, MAGPIE, VOLTY, OMA, OPAL, MVP. LUX and AFK have no trail specs. HALO and HUSH have specs, the trails are planned (their timing hooks hang on them) and never drawn (`renderer.ts:106`).

### When a trail starts
Trail origin = the Operative's ground position, direction = towards the target or aim (normalised; (0, 1) if zero), first sample = the muzzle socket's world position. Colours: team colour of the unit, accent of the profile.

| Case | Condition | Trail |
|---|---|---|
| Own basic attack, wind-up (`game.ts:2466-2495`) | figure has a prep-trail entry (below), time to release ≤ its lead, the attack clip is prepared, no prep trail is active | melee or ranged spec; this is `view::AttackWindup` with `predicted`, started `lead` before `releaseAt` |
| Own basic attack, release (`game.ts:2880-2898`) | figure has a prep-trail entry: if a prep trail is active, the release muzzle point is appended to it (only if its ground distance from the origin ≥ min release radius) and, with a freeze fraction f, its birth is moved back so that its age is at least f; if none is active a trail starts now | melee or ranged spec |
| Own basic attack, release, figure without prep-trail entry | melee only (target edge distance ≤ 1.2 m); first sample height capped at 1.46 m | melee spec |
| Another unit's basic attack (`game.ts:4248`, `view::AttackRelease`) | `melee` only | melee spec |
| Own cast (`game.ts:1740`, `view::CastStart` predicted) | at cast start; not for a direct strike (a Program that is one `del.target_enemy` with only `dmg.direct`) | the cast spec of the kind |
| Own cast of OMA (`game.ts:2684, 2715`) | at the release the game times to the server tick (dash: once moved > 0.14 m or 12 ticks late) | cast spec |
| Another unit's cast (`game.ts:4198`, `view::CastStart`) | at cast start; not for a direct strike | cast spec |

A wind-up that is cancelled deactivates its prep trail at once (`game.ts:2459-2464`). In the browser the `basicPrep` beat was raised exactly while a prep trail was active, also for HALO and HUSH whose trail is not drawn (`game.ts:3083-3089`): at the kit's prep bone, with progress = clamp((now − trail birth) / max(0.05, 0.4 × trail duration), 0, 1). BeatDispatch.cpp owns that beat; this file only needs the same start moment. Cast kind from the Program's shape (`catalog.ts:48-67`): line, cone, circle, target, move as named; `nova` and `self` → self; otherwise aim `enemy` or `ally` → target, aim `point` → circle, else self.

Prep-trail entries (`basicAttackSync.ts:119-238`):

| Figure | Lead s | Melee only | Seed bone | Max sample height | Min release radius | Freeze fraction |
|---|---|---|---|---|---|---|
| SUDO | 0.085 | no | none | 1.46 | 0.46 | 0.28 |
| HALO | 0.085 | no | socket_hand_r | none | 0 | none |
| HUSH | 0.10 | no | socket_hand_r | none | 0 | none |
| LUX | 0.105 | yes | socket_hand_r | 1.85 | 0 | none |
| MAGPIE | 0.10 | no | socket_hand_r | none | 0 | none |

AFK, OMA, MVP, OPAL, VOLTY: no entry. Consequence, as played: a ranged trail is started only for the own SUDO and the own MAGPIE (HALO's and HUSH's are not drawn, LUX has no spec); every other figure shows a trail on melee strikes and casts only.

**SUDO's combo variants** (`planner.ts:62-72`; combo = `AttackWindup::combo` / `AttackRelease::combo`): ranged, combo mod 3 = 1: sweep horizontal, side bias 0.38, height 1.08, radius 0.94, span 145°, half-width 0.10, duration 0.28. Ranged, combo mod 3 = 2: sweep slam, side bias −0.14, height 1.38, radius 0.98, span 150°, half-width 0.11, duration 0.30. Melee, combo odd: sweep slam, side bias 0.22, height 1.20, radius 0.98, span 142°, half-width 0.115 (duration stays 0.28). Since SUDO's ribbon follows the live tail (below), only half-width and duration of these change what is seen.

### Trail specs of every profile
Duration in s; half-width, radius, height, side bias in m; span in degrees. Side bias is positive to the left of the facing. Style and sweep are explained below. `trackBone` is false everywhere except HUSH's melee trail; `trackMaxAge` 0.50, `trackMaxHeight` unlimited and `trackReversalMinStep` 0.04 m are the defaults everywhere (no profile overrides them).

**SUDO** (`sudo.ts:13-34, 55-85`), accent #ffb482, muzzle `spring_tail_end`:

| Trail | Bone | Duration | Half-width | Style | Sweep | Radius | Height | Span | Side bias |
|---|---|---|---|---|---|---|---|---|---|
| ranged | spring_tail_end | 0.30 | 0.145 | 0 | overhead | 0.96 | 1.32 | 148 | −0.34 |
| melee | spring_tail_end | 0.28 | 0.165 | 0 | horizontal | 1.12 | 1.04 | 155 | 0 |
| cast line | spring_tail_end | 0.34 | 0.28 | 0 | overhead | 1.45 | 1.55 | 170 | −0.08 |
| cast cone | spring_tail_end | 0.36 | 0.34 | 0 | fan | 1.85 | 1.35 | 165 | 0 |
| cast circle | spring_tail_end | 0.36 | 0.28 | 0 | slam | 1.45 | 1.50 | 160 | −0.18 |
| cast target | spring_tail_end | 0.30 | 0.24 | 0 | overhead | 1.30 | 1.38 | 135 | −0.32 |
| cast move | spring_tail_end | 0.32 | 0.24 | 0 | dash | 1.35 | 0.95 | 80 | 0 |
| cast self | spring_tail_end | 0.40 | 0.28 | 0 | halo | 1.25 | 1.62 | 310 | 0 |

**HUSH** (`hush.ts:16-38, 59-89`; planned, not drawn), accent #ede6d8, muzzle `socket_emitter` offset (0, 0, 0.04):

| Trail | Bone | Duration | Half-width | Style | Sweep | Radius | Height | Span | Side bias |
|---|---|---|---|---|---|---|---|---|---|
| ranged | socket_hand_r | 0.22 | 0.18 | 1 | thrust | 1.08 | 1.42 | 80 | −0.26 |
| melee (trackBone) | socket_hand_r | 0.28 | 0.17 | 1 | slam | 1.05 | 1.42 | 110 | −0.10 |
| cast line | socket_hand_r | 0.26 | 0.18 | 1 | thrust | 1.24 | 1.42 | 75 | −0.12 |
| cast cone | socket_hand_r | 0.32 | 0.26 | 1 | fan | 1.55 | 1.38 | 140 | 0 |
| cast circle | socket_hand_r | 0.34 | 0.24 | 1 | slam | 1.32 | 1.48 | 140 | −0.18 |
| cast target | socket_hand_r | 0.26 | 0.22 | 1 | thrust | 1.24 | 1.42 | 80 | −0.22 |
| cast move | socket_hand_r | 0.28 | 0.22 | 1 | dash | 1.05 | 1.22 | 70 | 0 |
| cast self | socket_hand_r | 0.38 | 0.24 | 1 | halo | 1.20 | 1.42 | 270 | 0 |

**LUX** (`lux.ts`): no trails. Accent #f5d996, muzzle `socket_hand_r`, secondary `socket_shoulder_l`.

**MAGPIE** (`magpie.ts:12-33, 54-84`), accent #f2873d, muzzle `socket_hand_r`:

| Trail | Bone | Duration | Half-width | Style | Sweep | Radius | Height | Span | Side bias |
|---|---|---|---|---|---|---|---|---|---|
| ranged | socket_hand_r | 0.30 | 0.34 | 5 | horizontal | 1.32 | 1.18 | 135 | −0.28 |
| melee | socket_hand_r | 0.34 | 0.40 | 5 | horizontal | 1.55 | 1.12 | 160 | −0.15 |
| cast line | socket_hand_r | 0.28 | 0.22 | 5 | thrust | 1.40 | 1.18 | 100 | −0.20 |
| cast cone | socket_hand_r | 0.30 | 0.25 | 5 | fan | 1.72 | 1.15 | 155 | 0 |
| cast circle | socket_hand_r | 0.30 | 0.24 | 5 | slam | 1.42 | 1.30 | 145 | −0.16 |
| cast target | socket_hand_r | 0.24 | 0.20 | 5 | horizontal | 1.28 | 1.18 | 120 | −0.24 |
| cast move | socket_hand_r | 0.26 | 0.23 | 5 | dash | 1.32 | 1.05 | 80 | −0.14 |
| cast self | socket_hand_r | 0.34 | 0.22 | 5 | halo | 1.28 | 1.24 | 280 | 0 |

**VOLTY** (`volty.ts:12-33, 54-84`), accent #ecffa8, muzzle `socket_hand_r` offset (0, 0, 0.30):

| Trail | Bone | Duration | Half-width | Style | Sweep | Radius | Height | Span | Side bias |
|---|---|---|---|---|---|---|---|---|---|
| ranged | socket_hand_r | 0.28 | 0.28 | 2 | horizontal | 1.25 | 1.10 | 135 | −0.34 |
| melee | socket_hand_r | 0.30 | 0.36 | 2 | horizontal | 1.45 | 1.05 | 165 | 0 |
| cast line | socket_hand_r | 0.34 | 0.30 | 2 | thrust | 1.35 | 1.12 | 105 | −0.18 |
| cast cone | socket_hand_r | 0.36 | 0.36 | 2 | fan | 1.75 | 1.15 | 165 | 0 |
| cast circle | socket_hand_r | 0.36 | 0.30 | 2 | slam | 1.35 | 1.45 | 155 | −0.16 |
| cast target | socket_hand_r | 0.30 | 0.26 | 2 | thrust | 1.25 | 1.15 | 115 | −0.26 |
| cast move | socket_head_top | 0.34 | 0.34 | 2 | dash | 1.35 | 1.20 | 85 | 0 |
| cast self | socket_hand_r | 0.42 | 0.32 | 2 | halo | 1.30 | 1.25 | 320 | 0 |

**HALO** (`halo.ts:12-33, 54-84`; planned, not drawn), accent #9ec4ff, muzzle `socket_hand_r`:

| Trail | Bone | Duration | Half-width | Style | Sweep | Radius | Height | Span | Side bias |
|---|---|---|---|---|---|---|---|---|---|
| ranged | socket_hand_r | 0.28 | 0.24 | 4 | horizontal | 1.25 | 1.38 | 140 | −0.26 |
| melee | socket_hand_r | 0.20 | 0.15 | 4 | horizontal | 0.88 | 0.78 | 92 | −0.55 |
| cast line | socket_hand_r | 0.34 | 0.26 | 4 | thrust | 1.40 | 1.38 | 105 | −0.18 |
| cast cone | socket_hand_r | 0.36 | 0.34 | 4 | fan | 1.80 | 1.32 | 165 | 0 |
| cast circle | socket_hand_r | 0.44 | 0.15 | 4 | slam | 0.84 | 1.12 | 118 | −0.18 |
| cast target | socket_hand_r | 0.30 | 0.24 | 4 | thrust | 1.30 | 1.42 | 115 | −0.22 |
| cast move | socket_hand_r | 0.22 | 0.12 | 4 | dash | 0.52 | 0.56 | 68 | 0 |
| cast self | socket_hand_r | 0.46 | 0.18 | 4 | halo | 1.12 | 1.24 | 300 | 0 |

**AFK** (`afk.ts`): no trails. Accent #f08c7a, muzzle `socket_muzzle`, secondary `socket_screen`.

**OMA** (`oma.ts:12-33, 54-84`), accent #aad8ff, muzzle `cane_tip`:

| Trail | Bone | Duration | Half-width | Style | Sweep | Radius | Height | Span | Side bias |
|---|---|---|---|---|---|---|---|---|---|
| ranged | cane_tip | 0.20 | 0.11 | 3 | thrust | 0.98 | 0.86 | 65 | −0.18 |
| melee | cane_tip | 0.24 | 0.18 | 3 | slam | 0.88 | 0.68 | 155 | −0.14 |
| cast line | cane_tip | 0.24 | 0.11 | 3 | thrust | 1.06 | 0.86 | 65 | −0.16 |
| cast cone | cane_tip | 0.28 | 0.16 | 3 | fan | 1.08 | 0.56 | 122 | −0.06 |
| cast circle | cane_tip | 0.28 | 0.16 | 3 | slam | 0.94 | 0.56 | 165 | −0.14 |
| cast target | cane_tip | 0.26 | 0.16 | 3 | thrust | 0.92 | 0.78 | 65 | −0.12 |
| cast move | cane_tip | 0.32 | 0.22 | 3 | dash | 1.25 | 0.65 | 70 | 0 |
| cast self | cane_tip | 0.42 | 0.24 | 3 | halo | 1.32 | 0.82 | 320 | 0 |

**OPAL** (`opal.ts:12-33, 54-84`), accent #dccdff, muzzle `socket_hand_r` offset (0, 0, 0.16):

| Trail | Bone | Duration | Half-width | Style | Sweep | Radius | Height | Span | Side bias |
|---|---|---|---|---|---|---|---|---|---|
| ranged | socket_hand_r | 0.24 | 0.05 | 0 | thrust | 1.25 | 1.38 | 95 | −0.20 |
| melee | socket_hand_r | 0.26 | 0.05 | 0 | horizontal | 1.42 | 1.18 | 155 | 0 |
| cast line | socket_hand_r | 0.30 | 0.11 | 0 | thrust | 1.40 | 1.36 | 95 | −0.16 |
| cast cone | socket_hand_r | 0.32 | 0.11 | 0 | fan | 1.75 | 1.22 | 155 | 0 |
| cast circle | socket_hand_r | 0.32 | 0.11 | 0 | slam | 1.35 | 1.46 | 140 | −0.16 |
| cast target | socket_hand_r | 0.26 | 0.11 | 0 | thrust | 1.30 | 1.40 | 100 | −0.22 |
| cast move | socket_head_top | 0.28 | 0.11 | 0 | dash | 1.35 | 1.35 | 75 | 0 |
| cast self | socket_hand_r | 0.36 | 0.11 | 0 | halo | 1.30 | 1.50 | 320 | 0 |

**MVP** (`mvp.ts:12-33, 54-84`), accent #ebc76a, muzzle `socket_hand_r`:

| Trail | Bone | Duration | Half-width | Style | Sweep | Radius | Height | Span | Side bias |
|---|---|---|---|---|---|---|---|---|---|
| ranged | socket_hand_r | 0.26 | 0.14 | 0 | overhead | 0.96 | 1.32 | 135 | −0.22 |
| melee | socket_hand_r | 0.24 | 0.155 | 0 | horizontal | 1.02 | 1.04 | 215 | 0 |
| cast line | socket_hand_r | 0.28 | 0.15 | 4 | thrust | 1.25 | 1.32 | 110 | −0.14 |
| cast cone | socket_hand_r | 0.30 | 0.18 | 0 | fan | 1.38 | 1.22 | 165 | 0 |
| cast circle | socket_hand_r | 0.30 | 0.16 | 0 | slam | 1.15 | 1.34 | 145 | −0.14 |
| cast target | socket_hand_r | 0.24 | 0.13 | 0 | thrust | 0.96 | 1.18 | 105 | −0.14 |
| cast move | windup_key | 0.22 | 0.125 | 4 | dash | 0.62 | 0.98 | 75 | 0 |
| cast self | socket_hand_r | 0.34 | 0.15 | 0 | halo | 1.06 | 1.48 | 320 | 0 |

### The seven sweep modes (`arcPaths.ts:62-135`)
The path is 23 points (22 segments). o = origin on the ground, f = facing unit vector (the sheet's `u`), l = (f.y, −f.x) the left vector (the sheet's `n`), r = radius, h0 = height, span in radians, s = side bias. age = (now − born) / duration, clamped 0..1. The sweep is drawn progressively: `sweepProgress = min(1, 4.2 × age + 0.35)`, and point i has `frac = (i / 22) × sweepProgress` (35 % of the sweep at birth, all of it from age 0.155). Position = o + f × along + l × side, at height h.

| Mode | Formula per point |
|---|---|
| overhead | ang = 0.88π − frac × min(0.86π, span); along = r cos(ang); side = s × (1.2 − 0.65 frac); h = max(0.65, h0 + 0.92 r sin(ang) × 0.82) |
| horizontal | ang = −0.52 span + frac × span; along = r cos(ang); side = r sin(ang) + 0.35 s; h = h0 + 0.14 sin(π frac) |
| fan | as horizontal with r replaced by r × (0.85 + 0.25 sin(π frac)) |
| slam | ang = 0.68π − frac × span × 0.62; along = r cos(ang) + 0.22; side = s; h = max(0.18, 0.95 + 0.85 r sin(ang)) (h0 is not used) |
| halo | ang = frac × span; along = r cos(ang); side = r sin(ang); h = h0 + 0.28 sin(π frac) |
| dash | along = −0.15 − (1 − frac) × 1.45 r; side = s; h = h0 + 0.18 frac |
| thrust | along = −0.25 + frac × 1.25 r; side = s + 0.22 sin(π frac); h = h0 + 0.12 sin(π frac) (span is not used) |

**Snap to the hand** (`arcPaths.ts:5, 124-129`): for every figure except MVP, MAGPIE, HALO, OMA, HUSH (so, of the drawn ones, VOLTY and OPAL), the last point of the path is 35 % the formula and 65 % the newest bone sample.

**Bone samples** (`renderer.ts:107-158`, `planner.ts:141-165`): each frame the trail's bone is read and appended as a sample (at most 24 kept, the oldest dropped) if it moved at least 0.02 m from the last sample (SUDO 0.05 m, trackBone trails 0.04 m). Sampling runs the whole life; for SUDO only while age ≤ 0.36; for trackBone trails while age ≤ 0.50.

**SUDO's ribbon follows the tail** (`arcPaths.ts:16-61`, `renderer.ts:114-137, 160`): every trail of SUDO on `spring_tail_end` ignores the sweep formulas and runs through its samples. A sample is capped at 1.46 m height; it is rejected if it lies less than 0.46 m (ground distance) from the origin, or if the tail reverses: both the last step and the new step longer than 0.04 m and the cosine between them below 0.30. Nothing is drawn below 3 samples. With up to 3 samples the path is the samples; above, a Catmull-Rom curve (the standard uniform one, end points repeated) through all samples with min(23, 3 (n − 1) + 1) points. A trackBone trail (HUSH melee, not drawn) does the same with height cap unlimited, no origin test, cosine limit 0.15 and minimum step 0.04 m.

### Ribbon geometry and the six styles
**Strip** (`renderer.ts:225-279`): along the path, each point gets a side vector = normalize(tangent × direction to camera) × half-width (tangent from the neighbours; flipped where it would point against the previous one), so the ribbon faces the camera. Style 0 also tapers the geometry: half-width × max(0.06, sin(π u)^0.72 × (0.42 + 0.58 u)). u runs 0 at the path's start (tail) to 1 at its end (leading tip); v runs −1 to +1 across.

**Material** (`renderer.ts:71-85`): one draw for all trails and chain arcs, alpha blending (not premultiplied, not additive), no depth write, two-sided, draw order 8. Capacity 32 trails × 22 segments + 20 chain arcs × 4 hops × 6 segments = 7,104 vertices.

**Common shader** (`ribbonShader.ts:22-33, 73-85`), with age 0..1:
- headFade = smoothstep(0, 0.14, 1 − u); tailFade = smoothstep(0, 0.72, u); env = mix(0.25, 1.0, u²) × (1 − age²); halfW = mix(0.18, 1.0, u^0.65) × (1 − 0.42 age); pattern = 1.
- edge = halfW − |v|; mask = smoothstep(−aa, aa, edge) × pattern × tailFade × max(headFade, 0.65), aa = max(1.4 × pixel width, 0.04). Dropped where mask × env + 0.5 snapStar < 0.02.
- rim = smoothstep(0, 0.26, edge); spine = smoothstep(0.44 halfW, 0, |v|). Colour = mix((0.09, 0.07, 0.14), team, rim); mixed towards accent by (1 − spine) × 0.42 × rim (style 0: 0.62); mixed towards white by clamp(spine × 0.85 × smoothstep(0.18, 0.85, u) + 0.95 snapStar). Alpha = clamp(mask × env × 1.18 + 0.85 snapStar, 0, 0.98).

| Style | Name, figures | What changes |
|---|---|---|
| 0 | tapered whip: SUDO, OPAL, MVP (and LUX's chain arc) | tailFade = smoothstep(0, 0.34, u); headFade = smoothstep(0, 0.18, 1 − u); env = mix(0.28, 0.86, u^0.8) × (1 − age)^1.45; belly = sin(π u); halfW = clamp(0.14 + 0.82 belly^0.65 × mix(0.50, 1.0, u), 0.10, 0.96) × (1 − 0.36 age); the centre line is bent: v measured from 0.10 (1 − u) sin(π u); speed lines: pattern = mix(0.82, 1.08, smoothstep(0.25, 0.90, |sin(π (4.5 |v| − 4 u + 6.5 age))|)); a snap star at the tip: smoothstep(0.75, 0, length((u − 0.88)·5.8, 1.55 v)) × (1 − smoothstep(0.08, 0.45, age)); final colour × (1.38 + (0.95 spine + 1.25 snapStar) × rim) |
| 1 | stepped slab: HUSH | halfW = mix(0.55, 1.0, u) × (1 − 0.35 age); pattern = 0.65 for the first 18 % of each fifth of the length, else 1 (five blocks) |
| 2 | electric: VOLTY (chain arcs of SUDO, MAGPIE, VOLTY) | halfW × (0.3 + 0.7 sin(π u)) × (1 − 0.6 age); pattern = 0.78 + 0.22 u |
| 3 | dotted drafting line: OMA (chain arc of AFK) | pattern = 0.30 for the first 24 % of each twelfth, else 1; the dots drift: fract(12 u − 1.5 age) |
| 4 | harmonic wave: HALO, MVP's cast line and cast move | the centre line waves: v measured from 0.45 × 0.22 sin(18.85 u − 6 age) |
| 5 | saw blade: MAGPIE | halfW × (0.45 + 0.55 sin(π u)) × (1 − 0.5 age); ten teeth on the v > 0 edge: tooth = fract(10 u), bite = tooth / 0.78 below 0.78, else (1 − tooth) / 0.22; that edge's halfW × mix(0.42, 1.0, bite); pattern = 0.86 + 0.14 u |

A trail ends when its age reaches 1 (`planner.ts:217-221`). The trail pool is a ring of 32: the 33rd trail overwrites the oldest slot whether or not it is still alive (`planner.ts:109`).

## Passives.cpp
`G/figureFx/passives.ts:15, 75-253`, `G/figureFx/pools.ts:6-8, 46-94`, `G/figureFx/arcPaths.ts:139-164`, `G/figureFx/renderer.ts:87-95, 165-174, 195-222`, `G/game.ts:704, 2089, 2914-2917, 4254-4257, 4397-4432`

**Purpose.** Three additions to basic attacks: an arc that jumps between units struck together (chain arc), extra bolts that leave the same muzzle towards further targets (split volley), and a glow on the muzzle while a charge is held (weapon charge).

### Per-figure numbers (`passive` of each profile)
| Figure | Charge scale | Arc style | Arc half-width m | Arc jitter m | Split bolt length m (0.86 × shot) | Split bolt width m (0.84 × shot) |
|---|---|---|---|---|---|---|
| SUDO | 0.85 | 2 | 0.17 | 0.30 | 2.709 | 0.5712 |
| HUSH | 0.95 | 1 | 0.20 | 0.16 | 1.419 | 0.3528 |
| LUX | 0.85 | 0 | 0.15 | 0.20 | 1.591 | 0.336 |
| MAGPIE | 0.95 | 2 | 0.19 | 0.34 | 1.419 | 0.336 |
| VOLTY | 0.95 | 2 | 0.20 | 0.36 | 1.548 | 0.3864 |
| HALO | 0.85 | 4 | 0.17 | 0.22 | 1.591 | 0.3696 |
| AFK | 0.88 | 3 | 0.16 | 0.26 | 1.591 | 0.336 |
| OMA | 0.80 | 3 | 0.14 | 0.14 | 1.677 | 0.3024 |
| OPAL | 0.85 | 0 | 0.16 | 0.15 | 1.591 | 0.3528 |
| MVP | 0.88 | 4 | 0.17 | 0.22 | 1.591 | 0.3696 |

Arc styles are the ribbon styles of HandTrails.cpp, drawn by the same material, with the unit's team colour and the profile's accent.

### Chain arc
- **When, as played** (`game.ts:2089`, `passives.ts:202-223`): on a `view::Damage` with `sourceKind == BasicAttack` whose attacker is an Operative with a profile and whose kit does not replace `basicImpact` (so not HUSH): if the same attacker's previous basic-attack damage was at most 1 tick earlier or later and struck another target, one arc is drawn from the previous target's position to this one, both at height 1.15 m. The view states the same thing as `view::AttackArc` (attacker, targets in order): one arc through its targets.
- **Shape**: up to 5 hop points (4 hops), at most 20 arcs alive (ring: the 21st overwrites the oldest). Life 0.28 s. Each arc gets a seed in 0..1 (the generator: seed' = (seed × 1664525 + 1013904223) mod 2³², value / (2³² − 1), starting from 1).
- **Path of one hop** from A to B (`arcPaths.ts:139-164`), 7 points (6 segments), w = i / 6, env = sin(π w), p = the ground normal of AB (−dy, dx) / length, age = arc age 0..1: sideways offset j = sin(23.7 w + 61.3 seed + 7.1 × hop index + 14.0 age) × jitter × env along p; height = lerp(A.h, B.h, w) + 0.28 env + cos(19.1 w + 31.0 seed) × jitter × 0.35 × env. So the arc bows 0.28 m upward in the middle and writhes with age.
- **Ribbon**: half-width from the table, style from the table, the hop's u runs 0 at A to 1 at B, ribbon age = arc age (the common shader fades it with 1 − age²; style 0 with (1 − age)^1.45).

### Split volley
- **When, as played** (`game.ts:2914-2917, 4254-4257`, `passives.ts:187-199`): on a basic-attack release of an Operative with a profile: if the same unit released another basic attack at most 1 tick earlier or later at a different target, one extra bolt flies from the muzzle to the current target (target height: 2.2 m for a radius above 1 m, 1.15 m for an Operative, else 0.6 m). The view states it as `view::AttackRelease::extraTargets`: one extra bolt per listed target.
- **Bolt**: the figure's silhouette of ShotBolt.cpp (the shooter's team colour and accent) with length × 0.86 and width × 0.84 (table), opacity 0.94, draw order 7; at most 24 alive (ring).
- **Flight**: starts at the muzzle socket, travels in a straight line (ground and height together) to the target point recorded at the start; duration = clamp(ground distance / max(8, 25 m/s), 0.08, 0.65) s; each frame it covers min(1, (dt / duration) / max(0.05, 1 − t)) of the remaining way; removed at t = 1. Yaw = atan2(dx, dy) of the start direction, fixed. Length grows from the muzzle: scaleZ = min(1, (0.14 + travelled ground metres) / max(0.5, bolt length)).

### Weapon charge
- **Look** (`renderer.ts:216-222`, `game.ts:704`): while a unit's charge level is above 0.05, each frame one charge pulse (ChargePulse.cpp) at the world position of the profile's muzzle bone, with the team colour, scale = the profile's charge scale, and the level 0..1. The accent is passed and not used.
- **State** (`passives.ts:118-151, 250-252`): level clamped 0..1; a level ≤ 0.01 clears it; a chain arc of the unit clears it; it lapses 8.0 s after its last update.
- **When**: see Not built: nothing in play sets a charge.

## Contact.cpp
`G/combatFeedback.ts:16-57`, `G/hitFeedbackModel.ts:4-47`, `G/vfx.ts:94-100, 139-143, 182-184`, `G/bodyContact.ts:31-72`, `G/contactBeat.ts:2-6`, `G/maceContact.ts`, `G/game.ts:1017-1022, 2005-2027`

**Purpose.** What every damage shows on the struck body, whoever dealt it and whatever kit also answers: a glow and a spray of splinters at the contact point, a rim light on the body, a short shove of the body; for a Wrecker's mace a dust ring; for a Program that strikes its target directly, a streak that arrives with the damage.

**When.** Every `view::Damage` with `amount + absorbed` > 0. The kits' `basicHit`, `programHit` and `takeHit` play in addition.

**Scale of a hit** (`hitScale`). fraction = min(1, (amount + absorbed) / max(1, target maximum integrity)); strength = sqrt(min(1, fraction / 0.30)); attention by `Damage::priority`: Ambient 0.40, Observed 0.73, Personal 1, Danger 1 (Danger: the target is the own Operative; Personal: the attacker is; Observed: target or attacker is an Operative; else Ambient). heavy = critical or fraction ≥ 0.15 (`Damage::heavy`).

| Value | Formula |
|---|---|
| size (m) | (0.54 + 0.84 × strength) × attention |
| alpha | attention |
| life (s) | heavy 0.29, else 0.12 + 0.09 × strength |
| flash | (0.30 + 0.42 × strength) × attention, × 0.45 when reduced |
| displacement (m) | (0.045 + 0.135 × strength) × attention; 0 when reduced |
| hold (s) | 0.05 if heavy, not reduced and priority Personal or Danger; else 0 |

**Direction.** The predicted flight's direction for an own predicted shot, else target − attacker, normalised; without an attacker there is none: the splinters then point along (0, 1) and count as delivery `target`.

**Contact point.** Height: structure 2.8 m, Wrecker 2.05 m, Operative 1.16 m, else max(0.5, 0.95 × radius). Ground position: target − direction × R, with R = 0 when the delivery is `area` and the target is not armoured, else 0.84 × target radius. Delivery: Program shapes `circle`, `nova`, `cone` = area; `line`, `move` and everything that is no Program = line; other Programs = target. Armoured: a structure, a Wrecker, or a neutral with radius ≥ 1.25 m.

**Admission** (`SecondaryContacts`). Personal and Danger hits always draw glow and splinters. Of the others at most 8 run at once when the hit is Observed and at most 5 when it is Ambient (one shared list of running contacts, each counted for its `life`); a hit over the limit draws neither glow nor splinters. Rim light and shove do not depend on admission.

**Pieces** (shapes: the shared particle sheet)

| Piece | Shape, orientation | Where | Size | Colour | Alpha | Life |
|---|---|---|---|---|---|---|
| glow | Glow, billboard | contact point | 0.3 × size (armoured 0.4 × size) | attacker's team colour (no attacker: neutral); `#94ddff` when a shield absorbed part | alpha | 0.055 s |
| splinters | Splinters, along the direction | contact point + direction × 0.74 × size, same height | half-length size, half-width 0.70 × size | attacker's team colour | alpha | min(life, 0.13) s |
| mace dust (only a Wrecker's hit: attacker subtype `wrecker`, source Neutral or Drone) | Pressure, ground | target − direction × target radius | 0.98 | `#ddb182` | 0.68 | 0.24 s |

For a Wrecker's hit the contact point is the mace's face (`maceContact.ts`): with scale 1.3 for a neutral Wrecker and 1 otherwise, reach = 2.723 m × scale (hypot(0.81, 2.60)), step = clamp(distance − 0.35 × target radius − reach, −0.85, 0.85); point = Wrecker + direction × (reach + step) at height 1.41 m × scale.

**Rim light and shove of the struck body** (not for armoured targets; `bodyContact.ts`). The body's material is mixed towards the attacker's team colour by light × rim, rim = 1 − smoothstep(0.08, 0.35, |view-space normal z|) (only surfaces turned away from the camera's axis). light = flash × max(0, 1 − age / 0.10) (heavy: / 0.068). The body is shifted along the direction by displacement × max(0, 1 − age / life)². age starts after `hold`; during `hold` the body's pose stands still from the second frame on. Everything ends at age = life. A new hit within 0.08 s of the running one replaces it only if its flash is larger. A figure also flinches (its clip, Figures').

**Strike streak** (Programs whose only effect is direct damage on a targeted enemy, `dashContact.ts:8-11`). The damage is shown later than it happened by min(0.18 s, distance / 44 m/s) (not when it is lethal), and during that time a streak flies from the caster's muzzle to the target: reach = max(0, distance − 0.84 × target radius); progress 0 to 1 over the delay; head = muzzle + direction × reach × progress, height from the muzzle's to 1.16 m linearly with progress. Piece: Streak, along the direction, centred half its length behind the head, length min(travelled distance, 1.65 m), half-width 0.13 m, attacker's team colour, alpha 1, redrawn every frame. OMA's strike: reach = max(0.32, distance − 0.65 × target radius), length at least 0.35 m.

Damage numbers are the interface's.

## Muzzle.cpp
`G/vfx.ts:81-92`, `G/game.ts:4244, 4259-4262`

**Purpose.** The flash at the bore of a structure or a unit without a kit when its shot leaves.

**When.** `view::AttackRelease` of a structure, or of a Drone, neutral or summon whose attack is not melee (centre distance − both radii > 1.2 m). Never for a Wrecker. Operatives have kits and get none.

**Recipe.** radius = 0.28 m × scale. Scale: structure 1.7; unit 0.72 if its target is the own Operative, else 0.40. Direction d = (target − muzzle) on the ground, normalised in three dimensions; for a structure it also has the vertical part 0.9 − muzzle height (the plume pitches down to the target), for units it is flat. Position: the structure's muzzle; a unit's model muzzle, or without one its position + 0.5 × radius along the aim at a height of its radius.

Three Glow billboards, i = 0, 1, 2: at muzzle + d × radius × (0.2 + 0.48 i); size radius × (1 − 0.2 i); colour i = 0 `#fff3d1`, others the team colour; alpha 1 − 0.13 i; life 0.052 s; no growth, no motion.

## ChargePulse.cpp
`G/vfx.ts:126-137`, `G/game.ts:2496-2508, 4118-4146`, `G/figureFx/renderer.ts:216-222`

**Purpose.** A small hot glow on a weapon or device that is charging. It has no life of its own: it is drawn for exactly the frames its caller asks, at the bone's position of that frame.

**Recipe.** One ChargeGlow billboard at the point: size 0.27 m × min(1.8, scale) × (0.70 + 0.50 × level), alpha 0.92, colour as given, level 0–1 (brighter and whiter in the middle with level). At most 12 per frame; further requests in the frame are dropped.

**Callers.**

| Caller | When | Point | Colour | Scale | Level |
|---|---|---|---|---|---|
| heavy basic attack | own Operative, every frame of its attack wind-up (`Action::Attack`, time to release ≤ the figure's wind-up lead) if its attack damage ≥ 15 % of the target's maximum integrity and not reduced | own muzzle (BeatDispatch) | team | 1.35 | 1 − time to release / wind-up lead, clamped 0–1 |
| Uplink accent | every frame of an active Uplink channel (`Action::Uplink`), every Operative | SUDO: bone `spring_tail_end`; AFK: `socket_muzzle` and `socket_screen`; MVP: `windup_key`; others: the figure's muzzle bone with its offset | team; MVP `#ffd34d` | s × 1.1 (SUDO), s × 0.9 and s × 0.85 (AFK muzzle, screen), s (MVP), s × 0.85 (others), with s = 0.40 + 0.24 × progress + 0.14 × anticipation | 0.28 + 0.54 × progress |
| weapon charge passive | `Passives.cpp`, while a figure's charge level > 0.05 | the passive's charge bone | team (the passive's accent colour is not used) | the passive's | the passive's |

## Deaths.cpp
`G/vfx.ts:145-160`, `G/vfxElimination.ts:2-10`, `G/vfxGearSeams.ts:4-66`, `G/vfxFallenBody.ts:56-75`, `G/game.ts:2188-2189, 4170-4172`

**Purpose.** A Drone, neutral or summon goes down in smoke and shards; an Operative's gear sheds flakes at the shoulder and two lit seams on its arms go dark as it falls.

**Unit death.** `view::Death` with kind Drone or Neutral, not a Wrecker (a Wrecker gets `StructureFx`'s burst). s = clamp(radius, 0.85, 1.0).

| Piece | Shape | Where | Size | Colour | Alpha | Life | Motion |
|---|---|---|---|---|---|---|---|
| smoke | Smoke, billboard | (x, height s, y) | s, grows to 1.7 s | `#ab9a91` | 0.65 | 0.42 s | rises 0.95 m/s |
| shards | Shards, billboard, 5 slivers | (x, height s, y) | s | the unit's team colour | 1 | 0.19 s | |

**Operative death.** `view::Death` with kind Operative (BeatDispatch: own at the frame the view shows it dead). In addition to the kit's `death`.
- Flakes: one GearFlakes billboard at the bone `rightShoulder` (if it does not resolve: 1.25 m above the feet), half-width 0.93 m, half-height 0.64 m, team colour, life 0.32 s. Its age runs on the larger of the effect clock and real time, so a stalled frame does not hold it.
- Seams: two flat strips drawn on the falling figure, one from bone `rightUpperArm` to `rightLowerArm`, one from `leftLowerArm` to `leftHand`. Each strip is the same five-sided outline given as (share of the way along the bone, metres across): (0.05, 0), (0.19, 0.073), (0.76, 0.049), (0.93, −0.008), (0.34, −0.068), filled as triangles (0,1,2), (0,2,4), (4,2,3). "Across" is measured on the screen, perpendicular to the bone as seen, and the strip sits 0.13 m nearer to the camera than the bone. Colour by the across value c: c < −0.012: 30 % of the team colour; −0.012 ≤ c < 0.023: the team colour; c ≥ 0.023: the team colour mixed 64 % towards 0.90 white. Opacity = power(age) = (1 − 0.62 × ramp(age, 0.045, 0.125)) × (1 − ramp(age, 0.19, 0.32)), ramp = clamp((age − a) / (b − a), 0, 1): full for 45 ms, down to 38 % by 125 ms, held, then to 0 between 190 and 320 ms. Not drawn at 0 or if a bone is missing. The same power dims the figure's own lights (Figures').
- The fall itself (pose, timing) is Figures'.

## RespawnColumn.cpp
`G/vfx.ts:162-168`, `G/game.ts:939, 2060`

**Purpose.** An Operative comes back on its base: a scan column and a ring that closes onto the spot.

**When.** `view::Respawn` (own: the frame the view shows it alive again), unless the figure's kit replaces `respawnColumn` (HALO, HUSH). The kit's `respawn` beat plays either way.

| Piece | Shape | Where | Size | Colour | Alpha | Life | Delay | Detail |
|---|---|---|---|---|---|---|---|---|
| column | Column, billboard | centre 2.0 m above the spot | half-width 0.8, half-height 2.0 (road to 4 m) | team | 1 | 0.9 s | 0 | bands scroll up 5 band lengths over the life |
| closing ring | Ring, ground | the spot | 1.9, shrinking to 0.95 (grow 0.5) | team | 1 | 0.6 s | 0 | line radius from 0.9 to 0.95 of the size: 1.71 m closing to 0.90 m |
| opening ring | Ring, ground | the spot | 1.4 | `#ffffff` | 0.8 | 0.5 s | 0.25 s | line radius from 0.3 to 0.95 of the size: 0.42 m to 1.33 m |

## StructureFx.cpp
`G/vfx.ts:170-199`, `G/objectiveBurst.ts:6-29`, `G/game.ts:667-669, 2188, 2217-2241, 2741`

**Purpose.** What structures and objectives show when their state changes: online again, cracked, down or destroyed, the Relay captured, a Wrecker killed, a Wrecker landing.

**Structure online.** `view::StructureChanged` with change `Restored`, the structure visible or the fog at it above 0.5. s = max(3.5, 2.6 × radius).

| Piece | Shape | Where | Size | Colour | Alpha | Life | Delay |
|---|---|---|---|---|---|---|---|
| column | Column, billboard, bands scroll 5 per life | centre 3 m up | half-width 1.4, half-height 3 | team | 1 | 0.9 s | 0 |
| ring | Ring, ground, from 0.2 of the size | the structure | s | team | 1 | 0.6 s | 0 |
| ring | Ring, ground, from 0.2 of the size | the structure | 1.4 s | `#ffffff` | 0.7 | 0.7 s | 0.15 s |

**Structure hit (fracture).** When an outer or middle structure's drawn state turns from intact to damaged while visible (the view: `Structure::integrity` crossing the damaged mark; the mark is World's, not in these files).

| Piece | Shape | Where | Size | Colour | Alpha | Life | Motion |
|---|---|---|---|---|---|---|---|
| shards | Shards, billboard, 4 slivers | 2.8 m up | 1.2 | `#ffbd7e` | 1 | 0.14 s | |
| smoke | Smoke, billboard | 2.4 m up | 0.9, grows to 1.53 (× 1.7) | `#8d8582` | 0.7 | 0.36 s | rises 1.1 m/s |

**Objective burst.** Kinds and triggers: `node` (`StructureChanged` Destroyed, kind not core), `core` (Destroyed, kind core), `gate` (change Down), `wrecker` (`view::Death` of subtype `wrecker`), `relay` (`view::ObjectiveChanged` Captured with a team). Structures only when visible or the fog at them is above 0.5. height H: node 3.1, gate 2.2, core 3.8, wrecker 1.7, relay 1.5 m. spread S = max(1.55, radius). "South" is map +y (towards the camera). Values in brackets hold when reduced.

Relay:

| Piece | Shape | Where | Size | Colour | Alpha | Life | Motion |
|---|---|---|---|---|---|---|---|
| ring | Ring, ground, from 0.5 of the size | the Relay | 1.9 S | capturing team | 0.9 (0.55) | 0.62 s | |
| glow | Glow, billboard | 1.5 m up, 0.65 S south | 1.15 S | team | 0.8 (0.4) | 0.24 s | |
| column | Column, billboard, bands scroll 5 per life | centre 1.8 m up | half-width 0.55 S, half-height 2.2 | team | 0.85 | 0.85 s | rises 1.4 m/s (0) |

Node, gate, core, wrecker (the team colour is not used):

| Piece | Count | Shape | Where | Size | Colour | Alpha | Life | Delay | Motion |
|---|---|---|---|---|---|---|---|---|---|
| dust | 1 | Pressure, ground | centre | 1.75 S | `#ceab87` | 0.40 (0.22) | 0.65 s | 0 | |
| flash | 1 | Glow, billboard | H up, 0.65 S south | 1.38 S | `#ffa454`; wrecker `#ffa812` | 0.94 (0.45) | 0.24 s | 0 | |
| embers | 6 (2), i = 0… | Glow, billboard | centre + 0.76 S × (cos 2.4i, sin 2.4i) (radians), 0.26 m up | 0.13 + 0.06 × (i mod 3), shrinking to 40 % | `#ff922f` | 1 | 1.65 s | 0.10 + 0.07 i s | rise 0.28 m/s |
| smoke | 3 (1), i = 0… | Smoke, billboard | x + 0.5 × (i − 1), 0.62 H up, 0.75 S south | 0.45 S, grows × 2.25 | `#797583` | 0.58 | 1.65 s | 0.085 i s | rises 0.85 m/s |

**Wrecker landing.** When a Wrecker's landing clip touches down (Figures reports it), at Wrecker + 1.45 m along its facing.

| Piece | Count | Shape | Where | Size | Colour | Alpha | Life | Motion |
|---|---|---|---|---|---|---|---|---|
| dust | 1 | Pressure, ground | the point | 3.4 | `#b99c82` | 0.52 | 0.48 s | |
| smoke | 3 (reduced 1), i = 0… | Smoke, billboard | x + 0.55 × (i − 1), 0.34 m up | 0.76, grows × 2.1 | `#967f72` | 0.48 | 0.8 s | rises 0.65 m/s |

**Wrecker mace.** The dust ring of a mace hit and the mace's contact point are in `Contact.cpp` (they hang on the damage).

## Pickups.cpp
`G/vfx.ts:14-15, 207-225`, `G/effects.ts:96-108`, `G/vfxLastHitModel.ts:6`, `G/game.ts:1002, 2143-2161, 2232`

**Purpose.** A camp buff taken, a purchase gone through, Credits earned by a last hit.

**Pickup taken.** `view::PickupTaken`, at the unit that took it. Colour cool white `#dcefff`.

| Piece | Count | Shape | Where | Size | Alpha | Life | Delay | Motion |
|---|---|---|---|---|---|---|---|---|
| rings | 3, i = 0, 1, 2 | Ring, flat (ground orientation), from 0.8 of the size | the unit, starting 0.2 m up | 0.95 − 0.12 i, shrinking to 80 % | 1 | 0.55 s | 0.09 i s | rise 3.2 m/s (to about 1.96 m) |
| shards | 1 | Shards, billboard, 8 slivers | 1.2 m up | 1.3 | 1 | 0.4 s | 0 | |

**Purchase.** `view::Purchase` while the own Operative lives, at its drawn position. Colour gold `#ffd34d`.

| Piece | Count | Shape | Where | Size | Life | Delay | Motion |
|---|---|---|---|---|---|---|---|
| ring | 1 | Ring, ground, from 0.3 of the size | feet | 1.6 | 0.5 s | 0 | |
| diamonds | 4, i = 0…3 | Diamond, billboard; centre filled for odd i | x + 0.36 × (i − 1.5); 0.9 m up, odd i 1.2 m | 0.2 | 0.6 s | 0.06 i s | rise 2.2 m/s |

**Credits of a last hit.** `view::LastHit` not denied, at the target's position (unknown: the own Operative's): one Diamond billboard with filled centre, 1.25 m up, size 0.17, gold, life 0.5 s, rising 1.3 m/s.

The number beside it is the interface's; its world anchor is given here because it belongs to the same moment: the text "+N CR" (N rounded) starts 1.35 m above a last-hit target (elimination 3.05 m, Wrecker 3.8 m, other Credits 1.6 m), rises 1.4 m over 1.1 s, pops from scale 1.225 to 1 over the first 15 % of its life and fades as min(1, 2.5 × (1 − t)). A denied last hit shows "denied" at 1.6 m for 0.9 s, rising 1 m. If the target is off screen the amount is shown at the balance in the HUD instead.

## ProgramFx.cpp
`G/programFx.ts:120-322`, `G/programLaunch.ts:1-34`, `G/castPredict.ts:231-261, 407-410, 859-963`, call site `G/game.ts:2930-2937, 2992`

**Purpose.** What Programs put in the world, drawn each frame as holograms (`Holograms`, runtime section): zones, telegraphs and traps, travelling shots with the path still ahead of them, wind-ups with their aim, shields, protection rings, channel rings. Shape comes from the delivery, pattern from the damage type, colour from the team; an enemy announcement gets the warn style. The pattern (`look`) is the Program's (`view::ProgramLook::look`, `harmless` = none); when the Program is unknown (`Entity::program` or `Zone::program` empty: the owner is not seen) the look is none, and shape, colour and warn stay.

**When.** Every frame from `view::Frame`: `Zone` list, `Entity` list (kinds `Projectile`, `Sensor`; `shield`; `statuses`; `action`), and `view::CastStart` for wind-ups. "Enemy" is `Relation::Enemy` (a neutral team is never enemy). Order within the frame: zones, flashes of ended zones, per entity (shot, ward, shield, protection ring, channel ring), wind-ups, then the aim indicator. The status glyphs and buff badges over the bars that the browser drew in the same pass are the interface's.

### Zones (`programFx.ts:257-306`)
Centre: `Zone::pos`, or the source's drawn position while `follows` is set and the source is seen.

A zone that `FieldObjects.cpp` draws as an object gets only a mark from here: kind `Wall`: the wall marks (`WallMarks.cpp`); every other kind: a ring from max(0.05, radius − 0.075) to radius, team colour, look none, opacity 0.54.

In Unreal `FieldObjects.cpp` always draws the kinds `Trap`, `Brush`, `Pickup`, `Smoke`, `Wall` and `Portal` (the
browser fell back to the table only while a pillar or portal model was still loading, `G/field/fieldKit.ts:370-373`).
So these six kinds get the mark above, and their rows in the table are the record of the browser's fallback and are
not built; `Telegraph`, `Barrier`, `TimeStop` and the plain `Zone` are drawn from the table.

Otherwise by `ZoneKind`:

| Kind | Shape | Colour | Look | Opacity | Notes |
|---|---|---|---|---|---|
| `Telegraph` | circle of radius | team | the Program's | enemy 0.95, else 0.70 | enemy: warn (so the warning circle); progress = share of its time elapsed, 0 → 1 at the hit (`startedAt`, `endsAt`; the browser took the longest remaining time it had seen as the total) |
| `Trap` | circle of radius | team | the Program's | 0.45 | |
| `Barrier` | ring max(0.2, radius − 0.28) → radius | `#38bdf8` | tech | 0.88 | |
| `Portal` | ring max(0.2, radius − 0.35) → radius | `#a855f7` | tech | 0.90 | |
| `Wall` | circle of radius, then the wall marks | `#94a3b8` | kinetic | 0.90 | |
| `Pickup` | ring max(0.15, 0.55 radius) → radius | `#34d399` | none | 0.85 | |
| `Smoke` | circle of radius | `#475569` | none | 0.75 | |
| `Brush` | circle of radius | `#15803d` | none | 0.55 | |
| `TimeStop` | ring max(0.2, radius − 0.4) → radius | `#facc15` | tech | 0.90 | |
| `Zone` (any other) | circle of radius | team | the Program's | 0.60 | when it ends, its last circle flashes once: same colour and look, opacity 0.9, 250 ms |

Only the plain `Zone` kind flashes at its end; the others vanish with the frame.

### Shots and their warning lines (`programFx.ts:163-167, 308-322`)
For every `Entity` of kind `Projectile` with subtype `program` or `homing`. Direction = its travel direction (east if it stands). Width = the Program's `width` if its shape is `Line`, else 0.6 m.
- Enemy shot with `rangeLeft` > 0.5 m: a `line` from the shot along its direction, length `rangeLeft`, that width, team colour, the Program's look, opacity 0.4, warn. This is the path a player dodges.
- The shot itself: a `bolt` of that width, team colour, the Program's look (a bolt shows no pattern), opacity 1.

Launch from the hand (`programLaunch.ts`, `game.ts:4265-4275`): the first frame a shot is seen, if its owner is a seen Operative no farther than 2.4 m from the shot, the owner's muzzle socket (position and height) is taken as the tip and the shot's position as the launch point. From then on, with travel = the largest distance from the launch point so far and weight = max(0, 1 − travel / 2.4): the bolt is drawn at its position + (tip − launch) × weight, at height 0.52 + (tip height − 0.52) × weight, and its length is capped at 0.12 + travel (it grows out of the hand). After 2.4 m it is on its true path at 0.52 m. A shot without such an owner (revealed in flight, made by a remote effect) is drawn unshifted with the default height 0.1 m and full length. The record of a shot is dropped the first frame it is not drawn. The offset applies to the outgoing part only, since travel never falls: a returning shot stays on its path.

### Summons and bodies (`programFx.ts:169-203`)
| What | Condition (view) | Shape | Colour | Look | Opacity |
|---|---|---|---|---|---|
| Ward's vision rings | `Entity` kind `Sensor`, subtype `ward` | ring 1.48 → 1.62 and ring 0.42 → 0.52 around it | team | none | 0.42 and 0.58 |
| Shield | `Entity::shield` > 0 | `shield` of radius = body radius + 0.38 | team | tech | 0.80 |
| Protection ring | a status of the table below | ring radius + 0.16 → radius + 0.42 | by status | none | 0.85 |
| Channel ring | enemy Operative in `ActionKind::Channel` (an Uplink is `ActionKind::Uplink` and gets none) | ring radius + 0.30 → radius + 0.55 | team | none | 0.80, warn |

Protection ring colour. One ring per body. The body's statuses are read in order; rank 1 ends the search, rank 2 overwrites whatever was found, rank 3 counts only if nothing was found before it (so among rank 3 the first status in the list wins, and a later rank 2 still replaces it):

| Rank | Status | Colour |
|---|---|---|
| 1 | stasis, reviving | `#facc15` |
| 2 | revive | `#fde047` |
| 2 | invulnerable | `#fef08a` |
| 3 | untargetable | `#c084fc` |
| 3 | spell_shield | `#38bdf8` |
| 3 | health_floor | `#fb7185` |
| 3 | evasion | `#34d399` |
| 3 | damage_reduction | `#93c5fd` |
| 3 | suppress, taunt, forced_attack | `#f43f5e` |
| 3 | commandeer | `#22d3ee` |
| 3 | charm | `#f472b6` |
| 3 | fear, polymorph, tether | `#a855f7` |
| 3 | sleep, ground, break | `#818cf8` |
| 3 | echo, stick | `#f97316` |
| 3 | heal_reduction | `#84cc16` |
| 3 | stealth, camouflage, disguise | `#64748b` |
| 3 | true_sight | `#22d3ee` |
| 3 | terrain_pass, return_anchor | `#38bdf8` |

### Wind-ups (`castPredict.ts:231-261`, `programFx.ts:96-100, 228-249`)
Raised by `view::CastStart` with a wind-up (release later than the start); drawn at the caster's drawn position every frame until `releaseAt`. Shapes by the cast (r = caster's radius, d0 = distance caster → aim point, u towards the aim point, east if d0 ≤ 0.001):

| Cast | Shape |
|---|---|
| names a unit (`CastStart::target` set) | `target` on that unit with its radius; nothing if the unit is not seen |
| Program unknown | ring r + 0.2 → r + 0.5 at the caster |
| `AimShape::Line` | `line` from the caster along u, the Program's length and width |
| `Cone` | `cone` at the caster along u, the Program's range and angle |
| `Circle` | `circle` of the Program's radius at caster + u × min(d0, range) |
| nova (a circle around the caster; `AimShape::Self` with a radius) | `circle` of the Program's radius at the caster |
| `Move` | `line` from the caster along u, length min(distance, max(d0, 1)), width 2 r |
| anything else (`Target` without a unit, `Self`, `None`) | ring r + 0.2 → r + 0.5 at the caster |

Style for other Operatives' casts: team colour, the Program's look, opacity 0.9 and warn for an enemy, 0.6 for an ally, progress = share of the wind-up elapsed (0..1).
A `Line` cast is held past its release (progress 1) until a projectile of that caster and Program is seen, at most the match's command window (3 ticks by default, `ProgramFx` constructor) after the release, so that the warning does not blink off before the shot appears (`G/lineHandoff.ts`).

The own casts are drawn in the present from the prediction (`castPredict.ts:859-963`; in the view these are the `predicted` entries), with these looks:
- own wind-up: the same shapes; opacity 0.6 × ease, ease = 0.5 + 0.5 × smoothstep(progress / 0.33) (half strength at once, full after a third of the wind-up); progress as above. A cast whose release the game times itself (OMA): opacity 0.68 × ease when it names a unit, 0.22 × ease otherwise.
- own channel: ring r + 0.30 → r + 0.55 at the own Operative, team colour, look none, opacity 0.7, progress = share of the channel elapsed.
- own instant area at release: the cast's shape, opacity 0.9 falling linearly to 0 over 260 ms.
- own zones: telegraph circle opacity 0.7 with progress; trap 0.45; other 0.6.
- own shots: `bolt` of the Program's width (homing: 0.6), opacity 1; a shot that ended or waits at a unit fades over 90 ms.
- a prediction the server took back: everything of it is drawn invalid and fades linearly over 220 ms.
- when the own figure's kit replaces the telegraph fill (HUSH only: `hushFx/hushKit.ts:26`), all of the above are drawn with look none at 0.6 × their opacity, and the aim preview with look none (`game.ts:2958-2961, 2977`).

## AimIndicator.cpp
`G/castAim.ts:110-186` (look only), `G/game.ts:1732, 1746, 2703-2709, 2819-2826, 2840-2865, 2969-2978, 3283-3290`, `G/effects.ts:52-85, 121-203, 212-228`, `G/colors.ts:22-27`

**Purpose.** The aim of a cast being placed, the confirmation that it was sent, the queued cast, the hover ring, the click markers, the range circles and the tower's aim line. Whether an aim is valid, where it is clamped and which unit it takes are the view's (`view::AimIndicator`: `shape`, `from`, `to`, `range`, `width`, `angle`, `radius`, `valid`, `snapTarget`); this file owns the look.

**Aim shapes** (drawn every frame while `Self::aim.shown`; s = own position, r = own radius, u from s towards the pointer, towards the enemy side when the pointer is on s):

| Cast | Guide (white) | Main shape (team colour) |
|---|---|---|
| aims at an enemy or ally unit | `range` of the cast range around s | `target` on the unit the aim takes (its radius); none if there is no such unit. An ally cast that may take the caster takes it when nothing else is under the pointer |
| `Line` | none | `line` from s along u, the Program's length and width |
| `Cone` | none | `cone` at s along u, range and angle |
| `Circle` | `range` of the Program's range around s | `circle` of the Program's radius at s + u × min(pointer distance, range) |
| nova | none | `circle` of the radius at s |
| `Move`, blink | `range` of the distance around s | `circle` of radius r + 0.2 at s + u × min(pointer distance, distance) |
| `Move`, dash | none | `line` from s along u, length = distance, width 2 r |
| `Target` (not aimed at a unit), `Self` | none | ring r + 0.15 → r + 0.5 at s |

**Styles** (`game.ts:2977`): main shape: team colour, the Program's look, opacity 0.6. Guide: white `#ffffff`, look none, opacity 0.45. When the cast would be refused (`valid` false: no charge, no resource, no target, out of range, …), both get the invalid style: grey (0.30, 0.32, 0.36), dashed outline, no glow, no white core, pattern halved, everything × 0.75.

**Confirmation flash** (`game.ts:1732, 1746, 2703-2709`): the frame the cast is sent, every main shape of the aim flashes where it was aimed: team colour, the Program's look, opacity 1, 250 ms (`Holograms` flash: hotter, a ripple leaving the outline). Not for a cast that strikes its unit directly, and not when the own kit replaces the telegraph fill (HUSH). For the own OMA, whose casts the game times to the release, the flash plays at the release; an OMA self cast without a main shape flashes a ring 0.72 → 1.15 at the own position instead.

**Queued cast** (a targeted cast out of reach that walks into range; `ProgramSlot::queued`; `game.ts:3283-3290`): `range` of the cast range around the own Operative, white, look none, opacity 0.45; `target` on the unit, team colour, the Program's look, opacity 0.85.

**Hover ring** (`game.ts:708-714, 2819-2826`; `view::Ring::hovered`): a flat ring, inner 0.85, outer 1 (40 segments), scaled to the hovered unit's radius + 0.35, at 0.05 m, opacity 0.9, draw order 2; white `#ffffff` on an own-team unit, `#ff4040` on an attackable enemy, `#7a8090` otherwise.

**Click markers** (`effects.ts:52-85, 212-228`). Flat meshes on the road, draw order 5, no depth write. Each scales from `from` to `to` with e = 1 − (1 − t)², t = age / life; opacity = min(1, 1.6 × (1 − t)) (the stated start opacity is overwritten from the first frame on: every marker is fully opaque until t = 0.375 and then fades linearly). Ring = annulus inner 0.82, outer 1 (48 segments); disc = radius 1 (24 segments); both × the scale in metres.

| Marker | Raised by | Pieces: shape, colour, height m, life ms, scale from → to |
|---|---|---|
| move | a move order on the ground (`Self::orderPoint`, `Order::Move`; `game.ts:1393`) | ring `#7af7e0` 0.05, 340, 1.15 → 0.22; disc `#7af7e0` 0.04, 220, 0.28 → 0.06 |
| attack-move | an attack-move order (`Order::AttackMove`; `game.ts:1505`) | ring `#ff9a3c` 0.045, 480, 0.7 → 0.25; ring `#ff9a3c` 0.05, 360, 1.3 → 0.25 |
| attack | an attack order on a unit (`game.ts:1411, 1500`) | ring `#ff4040` 0.06, 380, (target radius + 0.9) → (target radius + 0.25); follows the target's drawn position every frame |
| refused | a move order to a point that cannot be reached (`game.ts:1379`) | ring `#777777` 0.05, 300, 0.6 → 0.6 (does not move) |

**Range circles** (`effects.ts:121-140`, `game.ts:2840-2865`): a one-pixel line circle of 96 segments at 0.08 m, draw order 4, kept while its condition holds:
- own attack range while attack-move mode is on and the own Operative lives: radius = attack range + max(0, own radius − 0.5) + 0.5, white, opacity 0.5.
- every standing enemy structure (`StructureStatus::Up`) that targets the own Operative, or that the living own Operative is within reach + 4 m of: radius = reach = the structure's attack range + own radius, colour `#ff3b3b`, opacity 0.95 when it targets the own Operative, else 0.3.

**Tower aim line** (`effects.ts:152-203`, `game.ts:2856-2862`): under the same condition as a tower's circle, when the tower has a target that is seen: a dashed ribbon from the tower's muzzle to the target's position at height 0.9 m. Ribbon turned towards the camera, half width 0.072 m; dashes 0.43 m long, one every 0.774 m (0.43 × 1.8), at most 64; colour `#ff3b3b`, opacity 0.85 when the target is the own Operative, else 0.35; draw order 6, no depth write, two-sided.

## WallMarks.cpp
`G/wallMarks.ts:1-39`, used at `G/programFx.ts:275, 292`

**Purpose.** A wall or enclosure pillar looks the same in every state; the marks under it say what the viewer cannot tell from it: "I can walk through this" and "this stops my shots".

**When.** Every frame for every `view::Zone` of kind `Wall`, at the zone's centre, drawn as holograms after the zone's own footprint (or alone, when `FieldObjects.cpp` draws the pillar).

A side of the zone "stops the viewer" when its `Stops` value is `All`, or `Enemy` and the zone's team is not the viewer's.

| Mark | Condition | Shape | Colour | Look | Opacity |
|---|---|---|---|---|---|
| passable | `stopsMove` does not stop the viewer | ring max(0.05, radius − 0.1) → radius | the zone's team colour | none | 0.36 |
| stops shots | `stopsShots` stops the viewer | ring radius → radius + 0.14 | `#38bdf8` (the colour of projectile barriers) | tech | 0.88 |

Both can show at once; a wall that stops the viewer's movement and not their shots shows neither.

## FieldObjects.cpp
`G/field/fieldKit.ts:57-466`, `G/field/material.ts:7-99`, `G/field/ink.ts:5-39`, `G/field/hologram.ts:9-76`,
`G/field/objects.ts:8-24`, `G/world/programs/fieldKit.ts:12-125`, `G/world/programs/coat.ts:5-107`,
`G/world/programs/objects.ts:3-27`, `G/units.ts:105-110, 318, 327-345, 347-390, 440-455, 471-472, 706-714, 763-776`,
`G/programFx.ts:142, 151, 257-277`, `G/game.ts:722, 2441`.

**Purpose.** The solid things a Program leaves on the road: four summons (turret, pet, clone, decoy), the ward, and
six kinds of ground object (trap, brush, pickup, smoke, wall pillar, portal). The flat rings and discs under them
are holograms and belong to `ProgramFx.cpp` and `WallMarks.cpp`; this file draws the bodies.

**Which file is live.** `G/field/fieldKit.ts` is the kit the game uses (`units.ts:270` builds it, `game.ts:722`
hands it to `ProgramFx`). It owns the summons, the ward, trap, brush, pickup and smoke. It keeps an instance of the
older `G/world/programs/fieldKit.ts` ("legacy") and forwards exactly two zone kinds to it: `wall` and `portal`
(`field/fieldKit.ts:371-373`). Everything else of the legacy kit is unreachable (see Not built).

### When each object exists

| Object | View | Condition |
|---|---|---|
| turret, pet | `view::Entity` | `kind == EntityKind::Drone`, `subtype` "turret" / "pet" |
| clone, decoy | `view::Entity` | `kind == EntityKind::Drone`, `subtype` "clone" / "decoy" (`Entity::decoy` is true, `sourceId` the caster) |
| ward | `view::Entity` | `kind == EntityKind::Sensor`, `subtype` "ward" (any other sensor is a plain unit model, not this file) |
| trap, brush, pickup, smoke, wall pillar, portal | `view::Zone` | `kind == ZoneKind::Trap / Brush / Pickup / Smoke / Wall / Portal` |

A summon lives while its entity is listed; a ground object while its zone is listed. A zone with `follows` and a
seen `sourceId` is drawn at the source's position (`programFx.ts:263-269`). A zone hidden because an own prediction
already shows it is skipped (`programFx.ts:147`). Team colour everywhere: A `#ff4f9a`, B `#d8f53a`, Neutral
`#e9edf4` (`colors.ts:44`), taken from `Entity::team` / `Zone::team`.

There is **no removal animation** for any of these: the summon's group is removed in the frame its entity is gone
(`units.ts:791, 851-856`), a ground object is not drawn in the frame its zone is gone. Fading by `Entity::presence`
is the view's; the browser did not fade them.

### Models

All under `art/models/field/programs/<kind>.glb` (`field/fieldKit.ts:81`); each has a base colour texture and an
"LED" mask texture stored in the emissive slot (read as plain numbers, not sRGB; `fieldKit.ts:96, 109`). Drawn at
model scale 1 except as the tables below say. Bounds in metres as delivered (x, height, z; front is +z):

| Kind | Meshes | Bounds min .. max | Skeleton, clips (s) |
|---|---|---|---|
| turret | `turret_base`, `turret_head`, `turret_barrel` | base (−0.63, 0, −0.78)..(0.63, 0.794, 0.533); head (−0.357, 0.735, −0.588)..(0.413, 1.46, 0.199); barrel (−0.291, 1.01, 0.09)..(0.419, 1.307, 0.78) | none |
| pet | `pet` | (−0.32, 0, −0.66)..(0.32, 0.98, 0.66) | 7 bones; `idle` 2.4, `move` 0.567, `attack` 0.8 |
| clone | `clone` | (−0.43, 0, −0.27)..(0.43, 1.88, 0.27) | 8 bones; `idle` 2.6, `move` 0.633, `attack` 0.667 |
| decoy | `decoy` | same bounds as clone | 8 bones; same clips |
| ward | `ward` | (−0.61, 0, −0.4)..(0.61, 0.72, 0.4) | none |
| trap | `trap` | (−0.37, 0, −0.37)..(0.37, 0.28, 0.37) | none |
| brush | `brush` | (−1.03, 0, −1.03)..(1.03, 1.15, 1.03) | none |
| pickup | `pickup` | (−0.37, 0, −0.37)..(0.37, 0.92, 0.37) | none |
| wall pillar | mesh `pillar` of `art/world/gen/programs/field-kit.glb` | (−0.96, 0, −0.96)..(0.96, 1.164, 0.96) | none |
| portal | mesh `portal` of the same file | (−0.971, 0.031, −0.973)..(0.971, 0.483, 0.982) | none |
| smoke | no model: three planes with `art/world/gen/programs/smoke.webp` | see Smoke | |

Until a model has loaded the browser shows a decimated pose from `art/models/field/opening.json`
(`fieldOpening`, `openingParts`); Unreal has the models when the match starts, so that stage is not built.

### The coat of the field models (`field/material.ts`)

One material per (texture, kind, team), two-sided. Per pixel:
- `raw` = base texture; `base` = `raw` under the world's cel light (three bands; the light is free in Unreal).
- `led` = smoothstep(0.18, 0.68, mask.r): where the team paint sits.
- Team enamel (`field/enamel.ts:7-12`): `value` = mix(0.28, 1.13, smoothstep(0.12, 0.66, raw.r)); `dyed` =
  mix(team, white, 0.12 × smoothstep(0.46, 0.72, raw.r)) × `value`; enamel = mix(cel-lit `dyed`, `dyed`, 0.29) +
  team × 0.08 where raw.r ≥ 0.56. So the paint keeps the relief of the texture and 29 % of it ignores shadow.
- Colour = mix(`base`, enamel × `pulse`, `led`), with `pulse` per kind:

| Kind | `pulse` of the team paint |
|---|---|
| trap | 0.45 + 0.55 × (0.5 + 0.5 sin(5.2 t)) (0.45..1.0, period 1.21 s) |
| pickup | 0.82 + 0.30 × (0.5 + 0.5 sin(4.0 t)) (0.82..1.12, period 1.57 s) |
| ward | 0.72 + 0.36 × (0.5 + 0.5 sin(3.4 t)) (0.72..1.08, period 1.85 s) |
| turret, pet, brush, clone, decoy | 1 |

- Brush only, in the vertex stage: sway = sin(2.2 t + 1.4 x + 1.1 z) × 0.075 + cos(1.5 t − 1.7 z) × 0.04 (world
  x, z in metres); each vertex moves by sway × lift along x and sway × 0.6 × lift along z, lift = clamp(model
  height, 0, 1.5). The foot stays put.
- Opaque with depth write, except the clone and decoy fallback models (below).

**Ink outline** (`field/ink.ts`): every field model (not pillar, portal, smoke) is drawn a second time as a
back-face shell pushed out along the normal by 1.35 px on the screen (constant in pixels at any zoom; the code
adds `widthPx × 2 × w / resolution` in clip space), colour `#14111a`, opaque. In Unreal: the project's outline
method at that width and colour.

### Summons and the ward: deploy and idle (`field/fieldKit.ts:164-336`)

`age` = seconds since the entity was first drawn; `phase` = one random angle 0..2π per object, fixed for its life.
`deploy` = easeOutBack(age / 0.24) with overshoot constant 1.35: 1 + 2.35 (u − 1)³ + 1.35 (u − 1)², u clamped 0..1
(peaks at about 1.05 near u = 0.6). `rise` = easeOutCubic(age / 0.22) = 1 − (1 − u)³.

| Kind | Scale (x, height, z) | Position, rotation |
|---|---|---|
| ward | uniform 0.25 + 0.75 × deploy | height = rise × 0.86 + sin(2.6 t + phase) × 0.08 × rise (hovers at 0.86 m, bob ± 0.08 m, period 2.42 s); yaw in the world = sin(1.15 t + phase) × 0.28 rad (the entity's own yaw is cancelled, so the eye faces map south, toward the camera, and scans ± 16°, period 5.46 s) |
| turret | (0.55 + 0.45 × deploy, max(0.08, rise), 0.55 + 0.45 × deploy) | base follows the entity's yaw; head and barrel see below |
| pet, clone, decoy (the field models) | (0.75 + 0.25 × deploy, max(0.12, rise), 0.75 + 0.25 × deploy) | follow the entity's yaw |

The entity's yaw (all units, `units.ts:675-683`): eased toward atan2(travel.x, travel.y) at min(1, dt × 14) per
frame; the view gives `Entity::facing`.

**Turret.** Parts are grouped by mesh name: a name containing "barrel" or "emitter" is the barrel, "head" or
"mantlet" the head, the rest the static base; the barrel is a child of the head.
- Tracking: the head's yaw relative to the base eases toward its goal by min(1, dt × 11) per frame with a target
  and min(1, dt × 4) without (shortest way round; dt clamped to 0..0.1 s). Goal with a target: atan2(target.x −
  turret.x, target.y − turret.y) − base yaw. Goal without: sin(1.05 t + phase) × 0.45 rad (an idle sweep of ± 26°,
  period 5.98 s). The target is `Entity::targetId`; if that is empty, the target of its last attack for 2.0 s after
  the attack (`fieldKit.ts:148-151`, `units.ts:766-771`). A target that is not drawn counts as none.
- Recoil: on each attack of the turret (`view::AttackRelease` with `attacker` = the turret; `units.ts:471-472`,
  `game.ts:2173`), with a = seconds since it: kick = sin(min(1, a / 0.045) × π/2) × max(0, 1 − a / 0.26) for
  0 ≤ a < 0.26, else 0. Barrel moves back by 0.28 m × kick along its own axis and pitches by −0.09 rad × kick
  (about the model's x axis). Peak of about 0.83 at 0.045 s.
- Muzzle (where its shot and muzzle flash start, `fieldKit.ts:155-162`): the point (± 0.28, 1.16, 0.82) m in the
  barrel's frame; the sign alternates with each shot, + for an even count of shots fired so far (the count is
  raised before the shot is drawn, so the first shot leaves at −0.28). The model has one barrel mesh; the offset
  alternates left and right of it.

**Pet** (also the clone and decoy field models): clips by rule, in this order:
1. An attack (`view::AttackRelease` of this entity) plays `attack` once from its start, cross-faded in over
   0.08 s, and holds the choice for max(0.35, 0.92 × clip length) s (pet: 0.736 s; clone, decoy: 0.613 s).
2. Else `move` while the drawn speed (`Entity::speed`) is above 0.25 m/s; its play rate is clamp(speed / 3.4,
   0.65, 2.2).
3. Else `idle`.
Changes between `move`, `idle` and the end of `attack` cross-fade over 0.12 s. `attack` plays once, the others
loop. A `death` clip would play once and hold its last frame, but no delivered model has one and nothing starts it.

### Clone and decoy

Both are drawn as **the caster's own figure** (Figures' model of `Entity::sourceId`'s Operative; if the source is
not seen, the nearest drawn Operative of the same team within 3.5 m; `units.ts:327-345, 353-361`) with a hologram
patch on its material. The figure plays its normal clips. Size: max(1, radius / the rules' base Operative radius)
(`objects.ts:21-24`); the view's `Entity::radius` over the base radius of 0.5 gives the same.

Materialise (`units.ts:706-714`): u = clamp(age / 0.24, 0, 1); height factor = max(0.1, 1 − (1 − u)³); width and
depth factor = 0.84 + 0.16 × height factor; all three times the size above.

Hologram patch on the figure (`field/hologram.ts`), F = (1 − max(0, n·v))^2.1 (rim), h = height in the model's own
space in metres, tint = team colour mixed toward `#88f4ff` by 0.22 (clone) or 0.35 (decoy), `col` = the figure's
normal shaded colour:

| | Clone | Decoy |
|---|---|---|
| Reads as | a solid double with a lit rim | a broadcast phantom with scanlines |
| Moving band | wave = smoothstep(0.82, 0.96, fract(1.4 h − 0.65 t)): one soft band every 0.714 m rising at 0.464 m/s | scan = smoothstep(0.62, 0.92, fract(13 h − 2.4 t)): a line every 0.0769 m rising at 0.185 m/s |
| Colour | mix(col, tint × 1.15, 0.16 + 0.38 F + 0.12 wave) + tint × (0.34 F + 0.14 wave) | mix(col × 0.86, tint × 1.15, 0.20 + 0.44 F + 0.30 scan) + tint × (0.48 F + 0.30 scan) |
| Opacity | clamp(mix(0.80, 0.97, F), 0.78, 0.98) | clamp(mix(0.56, 0.92, F) × (0.86 + 0.14 scan) × flicker, 0.44, 0.95), flicker = 0.94 + 0.06 sin(17 t + 9 h) |
| Depth write | yes | no |
| Outline | team colour × 0.55, opacity 0.86 | team colour × 0.95, opacity 0.72 |

Only if the caster's figure cannot be had does the field model `clone.glb` / `decoy.glb` stand in, with the deploy
of the table above and this look (`field/material.ts:81-94`; `c` = the coat's colour, h = model height, F with the
exponent given):

| | Clone model | Decoy model |
|---|---|---|
| F | (1 − \|n·v\|)^2.1 | (1 − \|n·v\|)^2.0 |
| Band | wave = smoothstep(0.80, 0.96, fract(1.4 h − 0.7 t)) | scan = smoothstep(0.62, 0.90, fract(12 h − 2.2 t)) |
| Colour | mix(c, team × 1.15, 0.16 + 0.36 F + 0.12 wave) + team × 0.30 F | mix(c × 0.76, team × 1.22, 0.30 + 0.44 F + 0.24 scan) + team × (0.46 F + 0.22 scan) |
| Opacity | mix(0.80, 0.96, F) | mix(0.50, 0.90, F) × (0.86 + 0.14 scan) |
| Depth write | yes | no |
| Outline | the normal ink `#14111a` | the normal ink |

In Unreal every figure is loaded before the match, so the stand-in appears only when no caster can be resolved.

### Ground objects of `view::Zone` (`field/fieldKit.ts:370-439`)

`age` = seconds since the zone was first listed; t = the effect clock in seconds; `id` = the zone's id; r =
`Zone::radius`; k = max(floor, easeOutBack(age / duration)) with the same overshoot 1.35.

| Kind | Deploy k | Scale (x, height, z) | Position | Rotation | Coat |
|---|---|---|---|---|---|
| trap | floor 0.15, 0.18 s | (1.35 k, 1.2 k, 1.35 k): the size does not follow r (pad about 1.0 m across) | height 0.018 m | none | team paint pulses 0.45..1.0 at 5.2 rad/s |
| brush | floor 0.12, 0.28 s | (r × (0.7 + 0.3 k), k, r × (0.7 + 0.3 k)), r at least 0.01 | 0.018 m | none | sways (above) |
| pickup | floor 0.12, 0.24 s | (1.15 k, 1.15 k, 1.15 k): does not follow r | 0.14 + sin(2.8 t + 0.7 id) × 0.08 m (bob ± 0.08 m, period 2.24 s) | yaw = 1.35 t + 0.9 id rad (one turn in 4.65 s) | team paint pulses 0.82..1.12 at 4.0 rad/s |
| wall pillar | none (appears at full size) | (r, 1, r), r at least 0.01 | 0.018 m | none | pillar coat below |
| portal | none | (r, 1, r) | 0.018 m | none | portal coat below |
| smoke | none | see Smoke | 0.02 m | | |

Trap, brush and pickup carry the ink outline; pillar, portal and smoke do not. Each of the two wall Programs
publishes one `Wall` zone per surviving pillar, so a destroyed pillar leaves a real gap
(`world/programs/objects.ts:16`); spacing and count are the rules', one pillar per zone at the zone's position.

Under every drawn object except a wall pillar, `ProgramFx.cpp` draws a ring: inner max(0.05, r − 0.075), outer r,
team colour, no pattern, opacity 0.54 (`programFx.ts:272-274`). Under a wall pillar: the marks of `WallMarks.cpp`.
The other per-kind holograms of `programFx.ts:284-298` for trap (circle, opacity 0.45), portal (`#a855f7` ring),
wall (`#94a3b8` circle), pickup (`#34d399` ring), smoke (`#475569` circle) and brush (`#15803d` circle) are what
the browser shows only while a model is still loading; with the models present they never appear.

**Pillar and portal coat** (`world/programs/coat.ts`, one-sided, opaque). The meshes carry vertex colours; alpha 1
= painted armour, alpha 0 = lit team part.
- sun = n · normalize(−0.45, 0.87, 0.32) (a fixed light direction: three.js axes, y up). paint = vertex colour ×
  mix((0.36, 0.41, 0.52), (0.94, 0.94, 0.90), smoothstep(0.16, 0.24, sun)) (two cel bands).
- lit = mix(team, white, 0.12) × (0.97 + 0.055 sin(2.4 t + 2 h)), h = model height in metres.
- colour = mix(lit, paint, vertex alpha).
- Armour texture `art/world/gen/programs/armour.webp`, repeating, projected along the dominant axis of the model
  normal at 1.22 repeats per metre with offset 0.45: colour × (0.20 + 1.36 × texture) blended in by
  smoothstep(0.09, 0.5, vertex red) × vertex alpha.
- Portal only, where vertex alpha is between 0.45 and 0.65 (the well's surface): ρ = distance from the model axis,
  spiral = 0.5 + 0.5 cos(24 ρ − 2 × atan2(z, x) − 2.3 t); colour = (0.014, 0.027, 0.055) + team × (0.035 + 0.32 ×
  spiral⁶ × ρ). A two-armed spiral turning at 1.15 rad/s, brighter toward the rim.
- Last, a dark edge: colour × mix(0.45, 1.0, smoothstep(0.025, 0.11, |n·v|)).

Vertex colours as delivered (RGBA, linear 0..1):

| Mesh | Colour | Where (height m, distance from axis m) |
|---|---|---|
| pillar | (0.67, 0.73, 0.72, 1) pale armour | 0.22..1.11, 0.32..0.74 |
| pillar | (0.02, 0.03, 0.05, 1) near black | 0.00..1.13, 0.33..0.96 |
| pillar | (0.14, 0.20, 0.26, 1) dark blue-grey | 0.12..0.86, 0.51..0.92 |
| pillar | (0.68, 0.29, 0.09, 1) orange | 0.27..1.13, 0.22..0.75 |
| pillar | (0.56, 0.71, 0.75, 0) lit team part | 0.76..1.16, 0.11..0.56 (the top) |
| portal | (0.02, 0.03, 0.05, 1) near black | 0.05..0.44, 0.70..0.96 |
| portal | (0.56, 0.71, 0.75, 0) lit team part | 0.10..0.48, 0.74..0.92 |
| portal | (0.14, 0.20, 0.26, 1) dark blue-grey | 0.04..0.18, 0.81..0.97 |
| portal | (0.68, 0.29, 0.09, 1) orange | 0.14..0.18, 0.84..0.92 |
| portal | (0.07, 0.11, 0.18, 0.55) the spiral surface | 0.03..0.07, 0.83 |
| portal | (0.67, 0.73, 0.72, 1) pale armour | 0.04..0.38, 0.68..0.98 |

The models are imported as delivered; the table is for checking the coat.

**Smoke** (`field/fieldKit.ts:374-390`, `coat.ts:30-33, 93-99`). Not billboards: three fixed planes per zone, all at
the zone's centre at height 0.02 m. One plane: 1.55 m wide, 1.3 m high, its lower edge on the ground, tipped back
by 0.48 rad about its width axis; the three are turned about the vertical by 0, 2.1 and 4.2 rad. Scale of each:
(r, min(1.75, 0.7 r), r). Two-sided, translucent, no depth write, no team colour.
- Motion in the vertex stage (plane's own metres, before scale): x += 0.052 × y × sin(1.6 t + 3 z); y × (0.94 +
  0.08 sin(1.4 t + 4 x)).
- Pixel: vapour = `smoke.webp` rgb; density = its largest channel; opacity = smoothstep(0.004, 0.22, density) ×
  0.65, pixels below 0.012 dropped; colour = (0.075, 0.099, 0.14) + vapour × (0.61, 0.68, 0.78).
- No drift across the road, no deploy, no fade at the end.

Smoke, brush and the ring under them are the same for both teams apart from the ring's colour.

## OccludedFigures.cpp
`G/vfxCoreOcclusion.ts:18-79`, `G/vfxCoreShader.ts:11-89`, `G/vfxCoreWindow.ts:8-22`, `G/game.ts:3719-3835`

**Purpose.** An Operative standing behind a structure, a building or a large unit stays readable: where the body is hidden, the thing in front shows the body as a tinted silhouette with a team-coloured rim and a dark outline around it. The thing in front stays solid; no pixel of it is removed or stippled.

**When.** Every frame, for every visible Operative whose body is drawn (`view::Entity` of kind Operative: own, allies, enemies), up to 16 subjects, while the camera is above the road. Order when there are more: the own Operative first, then the others by distance to the camera's focus.

**Which surfaces show it.** The structures' shells (Core, Defense Nodes, Gates), the Relay, a live Wrecker and other unit models built with the cutaway, and buildings above 0.10 m over the road (`field/enamel.ts:39`, `world/unitShader.ts:152`, `world/buildings/mesh.ts:108`). A surface shows a silhouette only where the body lies behind it at that pixel.

**How the browser finds the hidden part** (free in Unreal; custom depth or stencil does the same). The bodies of the subjects are drawn once more, in their pose of this frame, into a depth and colour image cropped to a window around them (per subject its screen circle grown to 2 × its radius + 4 pixels; the window in steps of 64 pixels). A subject is taken only if something may stand in front of it: the world's occluders, the structures as boxes of half-side 1.65 × structure radius + 0.8 m and height bar height + 2.0 m, and Wreckers, mechs and the Relay as boxes of half-side radius + 1.6 m and height 5.5 m; the test allows a margin of ceil(2 × pixel ratio) + 8 pixels. A subject's screen circle: centre at the point 0.88 m above its feet, radius the projection of 1.95 m (own Operative) or 1.72 m (others) at the depth of the point 0.22 m above its feet.

**The look, per pixel of a surface in front** (`vfxCoreShader.ts:41-85`). "Inside" = the body is behind the surface at this pixel. w = max(2 × pixel ratio, 1.5) pixels.

| Where | Colour |
|---|---|
| inside | fill = mix(armour, body, 0.66), with armour = 0.34 × the surface's lit colour + (0.014, 0.020, 0.036) and body = mix(0.72 × the body's own drawn colour, 0.68 × team colour, 0.44) |
| inside, near the silhouette's edge | mixed towards the rim colour by 0.94 × clamp((w + 0.5 − d) / max(w, 1), 0, 1), d = distance in pixels to the nearest pixel that is not inside (searched 2 pixels to each side). Rim colour = team colour mixed towards (1.0, 0.96, 1.0) by 0.62 for the own Operative and 0.36 for the others |
| outside, near the silhouette | the surface's colour mixed towards (0.018, 0.024, 0.044) by 0.86 × clamp(1 − (d − 0.85) / max(0.85 w, 1), 0, 1), d = distance in pixels to the nearest inside pixel (searched 2 pixels to each side, at most w) |
| elsewhere | unchanged |

Team colour of a pixel: that of the subject whose screen circle's centre is nearest (distance divided by the circle's radius), among subjects that lie more than 0.10 m behind the surface; A `#ff4f9a`, B `#d8f53a`. If none qualifies: (1.0, 0.25, 0.62) with the "others" rim mix.

## CombatLights.cpp
`G/render/combatLights.ts:5-81, 89-112`, `G/game.ts:3032-3052`

**Purpose.** Coloured light on the wet road under what fights: zones, shots in flight, Operatives (stronger while they cast). In the browser these are up to eight entries the road shader reads; in Unreal they are real lights (the runtime's `LightHold` or the module's own), so the road's response is Lumen's and free. Fixed: which things carry a light, their colours, radii, relative strengths and the choice of eight.

**When.** Every frame, unless the world detail setting is low (then none). The list is rebuilt each frame.

| Source (view) | Position (height above road) | Radius m | Colour | Intensity | Priority |
|---|---|---|---|---|---|
| every `view::Zone` | centre, 0.45 m | clamp(0.95 × zone radius, 1.5, 2.8) | the zone's team colour | 0.72 | 1.5 |
| every drawn `Entity` of kind Projectile | its drawn position, max(0.55, its height) | 1.85 | team colour; neutral `#44d2ff` | 0.78 | 2.0 |
| every drawn Operative of team A or B, casting | feet, 0.70 m | 2.1 | team colour | 0.68 | 1.4 |
| every drawn Operative of team A or B, not casting | feet, 0.70 m | 1.35 | team colour | 0.22 | 0.45 |

Team colours: A `#ff4f9a`, B `#d8f53a`, neutral `#e9edf4`. A candidate with intensity ≤ 0.01 or radius ≤ 0.05 is dropped (none of the above is).

**Choice.** score = priority / (1 + 0.08 × ground distance in metres to the camera's focus); the eight highest are lit, so a fight off screen never takes a light from one in view.

**What a light did to the road in the browser** (reference for the strength, not to be rebuilt): with r = max(radius, 0.5) and d the ground offset from the light, nothing beyond |d|² > 2.4 r²; a pool exp(−|d|² / (0.28 r²)) weighted 0.34, plus a reflected streak weighted 0.52: exp(−2.8 |q|²) with q = (d.x / (0.36 r), d.y / (0.88 r) − 0.26) (longer towards the camera, pushed by the rain ripples by 0.10–0.24 m), stronger in puddles (× 0.35 dry to 1.15 wet) and on ripple facets (× 0.45–1.17); colour × intensity; the sum of all lights is limited so its largest channel p becomes 0.92 × min(p, 0.58) / (1 + 0.62 p). The height of a light played no part.

## ObjectiveRings.cpp
`G/objectiveLayer.ts:46-67, 305-311, 478-486`; the numbers are World.md 5.8's.

**Purpose.** The rings on the road that tell both teams who holds the Relay and who is taking it. They belong to the
world by World.md (`ObjectivesLayer.cpp`, not built); they are drawn here because the effects' runtime has the flat
pools and makes their materials from text in every copy of the project (`remote.sh fx`), while the world's
materials are not rebuilt with every copy. Before, a Relay stayed yellow after its capture.

**When.** Every frame, for every `view::Objective` of type Relay; from `Objective::captureRadius` R, `owned`/`owner`,
`up`, `lockedUntil` (against `Frame::now`), `capturing`, `capturingRelation`, `captureProgress`. The holder and the
lock are public, so the circle shows on both teams' screens wherever the camera is; the progress ring shows only while
the view names a capture (it does so only to a team that sees the mast).

| Piece | Radii (m) | Height | Colour | Opacity |
|---|---|---|---|---|
| circle | R − 0.13 to R | 0.05 m | holder's team colour, `#dcefff` while nobody holds it | 0.14 closed (before it opens), 0.42 open, 0.6 held; cut into 60 dashes of 55 % while locked |
| progress | R − 0.62 to R − 0.2 | 0.06 m | the capturing team's colour | filled from north (12 o'clock on the screen) clockwise to the progress at 0.9, the rest at 0.1 |

Pool `shared:objectiveRing` (4, order 3, the flat square of AimIndicator), shader `Shaders/Shared/ObjectiveRing.ush`
(UV, Team, Extra = inner share, fill, rest opacity, fill opacity; P1 = dashes). Fixed: everything in the table; free:
the edges' softness (one pixel).

## Fixed and free

- `MeshPools.{h,cpp}`: fixed: slot choice (same tag, free, oldest), minimum life 0.04 s, the 0.25 s clock slack, linear velocity and spin, the easing 1 − (1 − t)^Ease on scale only, rotation order yaw·pitch·roll, the aim and billboard cases, the defaults, the ground fade min(1, (1 − t) × 2.4) × budget, intensity × (0.72 + 0.28 × budget), the 16 pools' counts and draw order, back-to-front order within a pool; free: culling, how the per-instance data reaches the material.
- `Shapes.{h,cpp}`: fixed: every shape's formula, segment counts and UV layout (the shaders read the UVs); free: normals, vertex order, more segments where a curve shows facets.
- Shared shaders (`Shaders/Shared/*.ush`): fixed: what each draws and where (bands, lines, rings, glyphs, their radii and thicknesses), wipe-in and dissolve timing, the variant and look numbers, opacities, the factors over figures; free: glow, soft edges, depth fade against the road, the exact tone curve of `electricTeam` and `fieryAccent` under Unreal's tone mapping as long as team colours stay saturated.
- `Scheduler.cpp`: fixed: runs on the first frame at or after its time, before the pools are stepped, with the frame's time; nothing dropped; free: the order of calls due in the same frame.
- `Budget.cpp`: fixed: the formula, the floor 0.45, the rate 8 per second, `ScaledCount`; free: nothing.
- `Ghosts.cpp`: fixed: three at once in turn, frozen world pose, life and fade (gone from 45 % to 100 % of life), scan lines, team body with accent-to-white rim, opacity cap 0.38; free: how the pose is copied, vertex budget, refraction or glow.
- `FigureWindows.cpp`: fixed: 12 figures, capsule 0.1–1.75 m with radius 0.34 × its screen length (soft edge 0.8–1.7), ring ellipse of radius + 0.25 m (soft edge 1.2–1.55), the per-shader factors; free: how the mask reaches the materials.
- `CyberlaneFxSparks.cpp`: fixed: the four kinds' motion numbers, size curves, shapes, fades, the recipes of `SparkBurst`, `Embers`, `StarFlare`; free: pool size (2,048), density above the stated counts when the quality setting allows, glow.
- `CyberlaneFxRuntime.cpp` (lights, hit-stop, push): fixed: 12 slots and 6 drawn, slot choice, envelopes, rank, strength × budget, the push envelope and its caps 0.6 m and 0.5 rad, hit-stop only ever extended; free: what a light does to surfaces (real lights, Lumen, the wet road's reflection), candela per unit.
- `BeatDispatch.cpp`: fixed: when each beat is raised and what it carries, the release time of a cast (wind-up clamped 0.02–0.45 s), the 0.3 s re-keying, the 0.03 s pacing of `bShed` and `bEmit`, the dash window 8.5–42 m/s, the heights `th`, the 8 % heavy rule of `takeHit`, the kick table (pixels, durations, cooldowns, directions, envelope) and the zoom pulse (1.8 m, 115 ms in, 385 ms out); free: nothing.
- `Contact.cpp`: fixed: the hit scale (size, alpha, life, flash, displacement, hold), the admission limits (8 observed, 5 ambient), contact point and heights, the pieces with sizes, colours and lives, the splinters' silhouette (five flakes and a crease, gaps open), rim-light and shove timing, the strike streak's delay and length; free: how glow and splinters are shaded (soft edges, bloom), how the rim light is produced on the body's material.
- `Muzzle.cpp`: fixed: three glows, their spacing, sizes, colours, alpha, 0.052 s, the scales 1.7 / 0.72 / 0.40; free: shading of the glow, an added real light.
- `ChargePulse.cpp`: fixed: size formula, alpha 0.92, callers with bones, colours, scales and levels, 12 per frame; free: shading of the glow.
- `Deaths.cpp`: fixed: smoke and shards of a unit (sizes, colours, lives, rise), the flakes (three chips, 0.93 × 0.64 m, 0.32 s), the seams' outline, colours and power curve; free: smoke and flake shading, lighting of the chips.
- `RespawnColumn.cpp`: fixed: column 0.8 × 4 m for 0.9 s, closing team ring 1.71 to 0.90 m in 0.6 s, white ring 0.42 to 1.33 m after 0.25 s; free: shading, depth fade against the road, a real light.
- `StructureFx.cpp`: fixed: per kind the pieces, counts (and the reduced counts), heights, spread, colours, alphas, lives, delays, rise speeds; free: smoke, dust and ember shading, more embers above the stated count when quality allows, real light from the flash.
- `Pickups.cpp`: fixed: three rising cool-white rings and eight shards; gold ring and four diamonds; one diamond per last hit; all sizes, delays, speeds and lives; free: shading and glow.
- `OccludedFigures.cpp`: fixed: who is shown (every drawn Operative, up to 16, own first), on which surfaces, the fill mix (34 % armour, 66 % tinted body), rim colour and mix (0.62 own, 0.36 others), rim and outline widths (2 pixels × pixel ratio), outline colour and strength, the surface stays solid; free: the technique that finds the hidden part.
- `CombatLights.cpp`: fixed: the sources, colours, radii, relative intensities, priorities, the ranking and the limit of eight, none at low world detail; free: the light type and units, the road's response.
- ShotBolt.cpp: fixed: the ten silhouettes (shape formulas, length, width, where team colour, accent and white core go), the default bolt (1.60 × 0.33 m), head at the projectile and tail behind it, heights (1.0 m base, own shot from 1.25 m to the target height), growth of the length after the muzzle (0.12 + 14 × age; own: (0.12 + travel) / length), × 1.65 for an amplified shot, the 120 ms fade of a withdrawn shot, hidden on melee and for HALO and HUSH, the BITE burn colour; free: glow and soft edges of the bolt, real light from it, the look of the BITE ember (sphere and cone may become a flame), the structure bolt's tracer shading, pool size.
- HandTrails.cpp: fixed: which figures draw trails (SUDO, MAGPIE, VOLTY, OMA, OPAL, MVP), when a trail starts (the table of cases, leads 0.085 / 0.10 s), every spec number (bone, duration, half-width, style, sweep, radius, height, span, side bias), the seven sweep formulas and the progressive sweep (0.35 + 4.2 × age), SUDO's ribbon on the live tail with its limits (1.46 m, 0.46 m, cosine 0.30, at least 3 samples), the six styles' silhouettes and fade curves, colours (dark rim (0.09, 0.07, 0.14), team body, accent flank, white spine), draw order 8; free: glow, soft edges, refraction, how many segments the ribbon has above 22, sample smoothing between frames.
- Passives.cpp: fixed: chain arc life 0.28 s, 0.28 m bow, jitter and half-width per figure, style per figure, at most 5 hop points, heights (1.15 m on Operatives as played); split bolt size (× 0.86, × 0.84), opacity 0.94, duration clamp 0.08-0.65 s at 25 m/s, growth from the muzzle; charge glow at the muzzle bone above level 0.05 with the figure's scale, lapse after 8 s; free: glow and flicker of the arc, light from arc and bolt, pool sizes (20 arcs, 24 bolts are the browser's).
- `Holograms.{h,cpp}`: fixed: the eight shapes with their limits, ticks and bracket sizes, the four patterns with their spacings and clocks, outline and tick widths in pixels, the warn, invalid, progress and flash rules, the warning circle, layer heights and order, the 250 ms flash; free: how the quads are instanced, glow softness, antialiasing, depth fade against the road.
- `ProgramFx.cpp`: fixed: shape, colour, look and opacity per zone kind, the shot's width rule and its warning line (opacity 0.4, from 0.5 m of range left), the launch from the muzzle over 2.4 m, ward, shield, protection and channel ring radii, colours and opacities, the wind-up shape per cast and its opacities and ease; free: nothing of the look beyond what `Holograms` leaves free; how the per-shot records are kept.
- `AimIndicator.cpp`: fixed: the shape per cast, main 0.6 in team colour and guide 0.45 in white, the invalid look, the flash at send, marker colours, sizes, lives and the close-in easing, circle radii, colours and opacities, the aim line's dash and width; free: the line circles' thickness (one pixel in the browser), soft edges of markers, how the ribbon faces the camera.
- `WallMarks.cpp`: fixed: the two rings, their radii, colours, looks and opacities, and the rule when each shows; free: nothing.
- FieldObjects.cpp: fixed: which model each kind uses and its size rule (trap and pickup ignore the zone radius, brush, pillar, portal and smoke follow it), the deploy curves and their durations (0.24 / 0.22 s summons, 0.18 trap, 0.28 brush, 0.24 pickup, overshoot 1.35), ward hover 0.86 m and scan, pickup bob and spin, turret tracking rates, idle sweep, recoil and alternating muzzle, the pet's clip rules, clone and decoy drawn as the caster's figure with the two hologram looks (band spacing and speed, opacities, tint), team paint and its pulse rates, three crossed smoke planes with their sizes and opacity 0.65, the portal's two-armed spiral, no removal animation; free: the cel light and shadow bands, how the outline is made (width and colour hold), rim and glow strength of the holograms beyond the stated mixes, the smoke's shading and soft intersection with the road, brush sway detail, real light from the lit team parts.

## Not built

Dead or replaced code found in the reference; none of it is written.

- Shader warm-up (`G/sudoFx/shaderWarmup.ts`, the warm-up spark far below the road at `sudoFxManager.ts:378-382`): a WebGL cost measure.
- The 64 × 64 formula texture that stands in for the flow noise until the image has loaded (`G/sudoFx/textures.ts:8-34`): Unreal has the texture at start.
- The frustum culling spheres of `meshEngine.ts:265-275` and the triangle skipping of the ghost copy (`ghostSnapshot.ts:96-103`): the engine's own culling and the copied pose replace them.
- Fan ribs of ground seal look 2 (`shaders.ts:445`: `fanRibs = 0.0`): the variable is kept in the sums and is always zero; the header comment still promises "fan ribs".
- Starburst list entries 19 to 22 (`geometries.ts:252-253`: lengths 1.58, 0.86, 1.68, 0.90 and their widths): the pool is built with 18 spikes, so the last four entries are never read.
- The wet-road streak and the cel light of the lights (`fxLights.ts:44-126`): replaced by real lights (`Fx.md` section 2).
- `Vfx.structurePulse` (`G/vfx.ts:201-205`, one ring of max(3, 2.4 × radius) for 0.55 s when "the Core opens or a structure crosses its damaged mark"): no call site in `G/`; the damaged mark raises `fracture` instead.
- `Vfx.figureMuzzle` and `Vfx.figureCastBurst` (`G/vfx.ts:102-123`) and with them the `muzzleBurst` and `casts[kind].burstScale` / `life` numbers of the ten figure profiles: called only for a figure without a kit (`G/game.ts:2906, 4249, 4393`), and all ten have kits. The one other caller is the debug showcase (`game.ts:4438`).
- Particle shapes never emitted: Burst (1), Hex (3), Arcs (4), Chevron (5), Disc (9, falls into the shader's default branch), Flash (10), FigureBurst (13, no shader branch of its own). Id 15 is not assigned.
- The pre-fire branches for a figure without an attack-timing profile, and for a profile that does not time the attack (`G/game.ts:2650-2656, 2660-2669`, charge level 1 − time / 0.185 s): all ten figures have a profile that times both melee and ranged, so the heavy-charge glow is only ever raised by the two timed branches (2601, 2643).
- `contactBeat(...).bend` (`G/contactBeat.ts:4`, a body bend for heavy hits): computed, read by nothing.
- `fallDirection` (`G/contactBeat.ts:8-20`): no caller in the files of this part; not an effect.
- The placeholder branch of the fallen body (`G/vfxFallenBody.ts:76-83`: a box tipping by −1.48 rad, lifting 0.30 m): only for bodies without a figure model (before models load); Unreal has the models.
- The cropped depth target's sizing and bucket logic of `G/vfxCoreOcclusion.ts:43-53` and `G/vfxCoreWindow.ts`: a WebGL cost measure, replaced by Unreal's custom depth.
- `ShotContacts` (`G/vfxShotContacts.ts`): no effect; it shortens a shot's last drawn stretch so that it ends 0.78 × target radius before the target's centre when the damage arrives. That is the view's business (`Entity::pos` of a projectile).
- `ShotSpec.wakeLength` and `wakeWidth` of all ten profiles (`G/figureFx/types.ts:85-88`): declared and filled in, read nowhere (grep finds only the definitions). No tracer behind a figure's bolt is built from them.
- `muzzleBurst`, `impact` and `casts.*.burst`, `burstScale`, `life` of the profiles and `BURST_CODE` (`G/figureFx/catalog.ts:28-39`): read only by `vfx.figureMuzzle` and `vfx.figureCastBurst`, which are called only for a figure without a kit (`G/game.ts:2906, 4249, 4393`); all ten figures have kits. The one remaining caller is the debug showcase (`G/game.ts:4438`).
- The trail specs of HALO and HUSH (16 specs): planned and never drawn, because their kits replace `handTrails` (`G/figureFx/renderer.ts:106`). Listed in the sheet as the record; HandTrails.cpp draws nothing for them. With them goes the `trackBone` path (`trackMaxAge`, `trackMaxHeight`, `trackReversalMinStep`): only HUSH's melee trail sets `trackBone`.
- The ranged trails of VOLTY, OMA, OPAL and MVP: a ranged trail is started only through a prep-trail entry (`G/game.ts:2880-2898`), which these four do not have; for other units' attacks only melee starts a trail (`G/game.ts:4248`). The four specs are in the tables and never played.
- For SUDO: sweep mode, radius, height, span and side bias of all eight specs and of the three combo variants (`G/figureFx/planner.ts:62-72`) have no effect, because every SUDO trail is on `spring_tail_end` and takes the live-tail path (`G/figureFx/arcPaths.ts:16`).
- The bolt styles 1 (HUSH) and 5 (HALO) are never seen in flight (kits replace `shotBolt`); they are still reachable through a split-volley bolt (see Unsettled).
- The `burning` branch of the default bolt's shader (`G/vfxBolt.ts:41`): its uniform is never set above 0 (only `attackPredict.ts:80` sets `burning`, on figure bolts).
- Weapon charge in play: `setWeaponCharge` is called only from `debugAttackShowcase` (`G/game.ts:4411, 4431`); no rule event sets a charge. The explicit `triggerSplitVolley` and `triggerChainArc` (multi-hop, from the muzzle) are likewise called only from there (`G/game.ts:4420, 4430`), and `BasicAttackEventInput.extraTargets` / `chainTargets` are never filled in. In play only the two same-tick heuristics run (one extra bolt, one two-point arc). The file header calls them "the two upcoming attack passives" (`G/figureFx/passives.ts:1`).
- `AttackPredictor.muzzle(hand)` (`G/attackPredict.ts:44-53`): no caller.
- `MuzzleAnchor.secondaryBone` (LUX `socket_shoulder_l`, AFK `socket_screen`): feeds only the kit-less `figureMuzzle` secondary burst.
- `Effects.burst` (`G/effects.ts:87-89`: a ring growing from 0.4 to 1.6 × size over 420 ms) and `Effects.flash` (`effects.ts:91-93`: a disc shrinking from 0.35 to 0.05 over 110 ms): no caller anywhere in the client (grep over `packages/client/src`); the file's header still lists "death bursts, muzzle flashes", which `vfx.ts` took over.
- The start opacities passed to the click markers (`effects.ts:66, 71, 84`: 0.9, 0.8, 0.7): overwritten by min(1, 1.6 × (1 − t)) in the first update, so they never show; the sheet gives the curve that is drawn.
- The status glyphs and buff badges that `programFx.ts:204-226` places over the bars, with `BAR_HEIGHT` and `MARK_LIFT`: drawn by the interface (`view::Bar`, `Entity::statuses`, `Entity::buffs`), no part of `ProgramFx.cpp`.
- `ProgramFx.ownDrawn` and `Effects.pendingInput` (measurement of input-to-screen delay): instrumentation, no look.
- The script overlay's ground shapes (`G/scriptOverlayView.ts:34`: look none, opacity 0.5 through the same holograms): a player's own script drawing, outside the list of section 7; `Holograms` can draw them if the view ever carries them.
- `G/world/programs/fieldKit.ts` `dress()` (lines 66-73) and with it `G/world/programs/summonSkins.ts` (`courser.glb`, `double.glb`): no caller; `G/field/fieldKit.ts` only calls the legacy kit's `begin`, `draw`, `end`, `dispose`. The class `SummonSkins` is constructed and never asked for a skin.
- The legacy kit's drawing of pickup, smoke and brush (`world/programs/fieldKit.ts:80-107` for those kinds, `terrainScale`'s pickup branch 0.95, the pickup spin of 0.8 rad/s, the meshes `pickup`, `brush`, `smoke`, `turret`, `pet`, `clone`, `decoy` of `field-kit.glb`, the sheets `sedge.webp` for brush): `field/fieldKit.ts:371-373` forwards only `wall` and `portal`, the other kinds are handled before the legacy kit is reached.
- In `G/world/programs/coat.ts` the branches `DECOY`, `CLONE`, `PICKUP`, `BRUSH` and `PAINTED` (lines 21-29, 67-75, 83-92): the coat is only ever built for `pillar`, `portal` and `smoke`.
- The fallback holograms of `G/programFx.ts:284-298` for trap, portal, wall, pickup, smoke and brush: drawn only while `fieldKit.draw` returns false, which is while a model is loading (pillar, portal) and never for trap, brush, pickup, smoke (`field/fieldKit.ts` always returns true for them, drawing the opening pose). Not built in Unreal, where models are present at match start.
- The opening poses (`G/fieldOpening.ts`, `art/models/field/opening.json`) shown before a field model loads, and the placeholder stride of the pet (`field/fieldKit.ts:329-332`: height min(0.016 × speed, 0.07) × |sin(12 t)|): only before `pet.glb` arrives.
- The `near` argument of `FieldKit.dress` / `begin` (`game.ts:2441`, `units.ts:260`) and the block `field/fieldKit.ts:261-272`: it swaps a mesh's geometry for the same geometry; there is one level of detail.
- The `death` clip handling of rigged field models (`field/fieldKit.ts:203-205`): no delivered model has a `death` clip and no code plays it.
- `unitEnamel` and `structureEnamel` of `G/field/enamel.ts` are not field objects (unit and structure materials; `structureEnamel` is used only by the opening poses); only `FACTION_ENAMEL` matters here.

## Unsettled

Places where code and comment disagree, where this sheet and `Fx.md` disagree, and what could not be determined. Unless a line says otherwise, the code holds, since that is what was played.

- Scheduler against `Fx.md` section 5 ("drops what is more than 0.25 s late"): the code never drops a scheduled call (`sudoFxManager.ts:383-390`); 0.25 s is the clock slack for instances born in the future (`fxKit.ts:98`, `meshEngine.ts:244`, `sparks.ts:354`, `ghostSnapshot.ts:168`). This sheet follows the code. Lights use their own slack of 0.05 s (`fxLights.ts:232`).
- Budget: the comments say "[0.42, 1.0]" (`sudoFxManager.ts:87`) and "> 18 meshes or > 260 sparks" (`:401`); the code's floor is 0.45 and the fall starts above 18.2 meshes or 224 sparks. The code holds.
- Sparks: the browser's pool holds 512 (`sparks.ts:6`), the Unreal pool 2,048; the budget's divisor of 320 live sparks was set against 512. Whether the divisor should grow with the pool is not determinable from the code; the sheet keeps 320.
- `P1` and `Mode`: the browser's `p1` is the look number for VOLUME, BEAM and GROUND_SEAL but the flow speed for STROKE and the phase for SPINNER, while its `p3` is the variant for STROKE and SPINNER. This sheet fixes `P1` = `p1` and `Mode` = `p3` for every shader of the `shared:<pool>` pools. HALO's and OMA's sheets describe `shared:cornerBrackets` and `shared:arcLines` in this naming. SUDO's sheet names them its own way for her `sudo:<pool>` pools, which are written from her sheet alone (`Fx.md` 5.3).
- Default intensity: a slot's initial value is 1.5 (`meshEngine.ts:75`), an emit without a value sets 1.8 (`:198`); 1.8 is what is ever drawn.
- Dome, look 0 of VOLUME: the code's names `baseRim` and `topFade` suggest a glowing base and a faded top, but with the sphere's UV (1 at the pole) the glow sits on the top fifth and the shell fades out at its lowest ring. Kept as drawn.
- Ghost defaults: the slot and the material start with strength 1.9 (`ghostSnapshot.ts:51, 69`), `capture` defaults to 1.85; every caller passes its own value.
- `MeshPools`, same-tag refresh: the refreshed instance restarts at t = 0 each frame, so a held instance never shows its dissolve unless the kit stops refreshing it; shaders that fade with age therefore show held pieces at their first-frame look. Kept as the code does it.
- The death stamp's jitter uses the share of the turn where an angle would be expected (`shaders.ts:544`); kept.
- The particle pools of the `Shared/` files ("The shared particles"): each used particle shape is a shared pool `shared:particle<Shape>` registered by `Runtime/SharedPools.cpp` with a `Count` of 128, a number of this sheet (the browser had one capacity of 640 for all shapes).
- Socket trails: `FCyberlaneFxTrail` carries `Mode`, `Record`, `Fade`, `Tag`, `MinLength`, `bHidden` and the take-up since 2026-11-24, and `FCyberlaneFxMesh` the anchor's start (`AnchorStart`); LUX's trails are plain `TrailStart` calls.
- Clock: settled. The effect clock is the frame's display clock, set by `ApplyFrame` (`Fx.md` 5); the world's seconds serve only a world without a client.
- `ApplyFrame`: settled, see "CyberlaneFxSubsystem.cpp" above.
- The spark pool reports no live count (`CyberlaneFxSparks.h` has no such call), so the budget's spark term is 0 until it does.
- BeatDispatch, `bHeavy` of `basicHit`: Fx.md lists it, but the browser's `onBasicHit` carries no such value (`G/game.ts:2097`, `sudoFxManager.ts:224`). The only heavy flags in the code are `takeHit`'s (≥ 8 % of maximum integrity, absorbed part not counted) and the contact's (critical or ≥ 15 %, absorbed part counted; `view::Damage::heavy`). Not determinable from the code: which of the two `basicHit.bHeavy` is meant to be.
- BeatDispatch, ultimate for others: a cast of another Operative arrives with slot −1, so "fourth slot" is known only for own casts; others' casts count as ultimate only by Program id (`pulse`, `timestop`, `refresh`) or shape `nova`. The set of remembered ultimate ids is keyed by Program id alone and shared by all casters, so once the own Operative has cast id X from its fourth slot, everybody's hits with X count as ultimate. `view::CastStart::ultimate` settles the cast; for `programHit` the view's `Damage` carries no ultimate flag: not determinable from the code how the hit's `bUltimate` is to be derived other than by this memory.
- BeatDispatch, kick table against Fx.md section 4: Fx.md omits the cooldowns (60, 90, 160 ms), the kick that comes with the ultimate zoom pulse ((0.35, 0.94), 6.2 px, 175 ms), and the separate 5.5 px / 115 ms / 300 ms kick of every heavy personal damage contact (`combatFeedback.ts:57`); a heavy basic hit by the own Operative therefore asks for two kicks in one frame and the stronger wins. "Third hit of a row" is `variant index % 3 == 2`, which is the third only for a figure with three or more attack variants.
- BeatDispatch, `dash`: the browser tests the chosen clip `dash` and the drawn speed; whether `Action::Dash` of the view covers exactly the frames the clip is chosen is not determinable from the code.
- BeatDispatch, `basicWindup` for others: raised for the own Operative only; `view::AttackWindup` exists for every attacker. The sheet keeps the browser's rule (own only).
- BeatDispatch, casts of OMA: the held release (drawn on the game's tick, not after the clamped wind-up) exists only for the own OMA; other players' OMA casts use the scheduled release. The comment at `sudoFxManager.ts:276-280` describes it as a property of the figure.
- Contact: the splinters are given `extra` 0.8 for area hits and 0.5 otherwise (`G/vfx.ts:99`), but the Splinters shader never reads `extra`; area and line hits look the same.
- Contact: the contact heights of the shared contact (structure 2.8, Wrecker 2.05, Operative 1.16, else max(0.5, 0.95 r); `combatFeedback.ts:16-17`) differ from the kits' `th` (2.4, 1.15, max(0.55, 0.9 r)) and from `takeHit`'s 1.12. All three are as played.
- Contact, OMA's strike streak: the delay is clamped with `Math.max(0.55, Math.min(0.85, rawTicks))` where `rawTicks` is already in ticks (`G/game.ts:1019-1020`), so OMA's strike arrives 0.55–0.85 ticks late, far shorter than the up to 0.18 s of the others. Whether seconds were meant is not determinable from the code.
- Contact: `rig.toScreen(target.x, h, target.y, 2, 2).visible` (`combatFeedback.ts:57`) passes 2 × 2 as the viewport; only the on-screen test is used, which does not depend on it.
- Deaths: the comment of `vfxGearSeams.ts:3` says "a shorter strip on the opposite cuff"; both strips use the same outline in shares of their bone, so the second is shorter only because lower arm to hand is the shorter bone pair.
- Deaths: the flakes' and the seams' ages mix the effect clock with real time (`vfx.ts:303`, `vfxFallenBody.ts:66`); the sheet gives the effect clock.
- StructureFx: the comment above `Vfx.maceContact` ("A Gate is back: a column that rises and two rings that open", `vfx.ts:181`) belongs to `structureOnline`.
- StructureFx: the objective burst ignores the team colour for node, gate, core and Wrecker (fixed warm colours); only the Relay's is team-coloured. The comment in `vfx.ts:1-2` ("the visible source supplies its colour") does not hold for these.
- StructureFx, fracture: raised by the structure layer when its drawn state turns from intact to damaged; the integrity share of that mark is not in the files of this part: not determinable from the code read here: the damaged threshold.
- Pickups: the pickup rings use the ground orientation while rising to about 2 m: they stay flat, as hoops.
- OccludedFigures: the rim and outline width is 2 × pixel ratio, but both searches look only 2 pixels to each side (`vfxCoreShader.ts:58-59, 75-76`); at a pixel ratio above 1 the lines are therefore at most 2 device pixels wide, thinner than the comment's "2 px" in screen units.
- OccludedFigures: the comment lists Core, Relay, Defense Nodes, Gates and Wrecker as the surfaces; the code also applies it to buildings (`world/buildings/mesh.ts:108`). Which unit models are built with the cutaway define is not determinable from the files of this part.
- CombatLights: "casting" is the server's `casting` field being set (`G/game.ts:3047`); whether that covers the wind-up only (`Action::Cast`) or also a channel (`Action::Channel`) is not determinable from the code read here.
- CombatLights: the header comment speaks of "ability/projectile/impact lights"; no impact pushes a light here (impact light comes from the kits' `LightBurst`).
- ShotBolt: not determinable from the code: the upper bound of basic projectiles alive at once (the browser made one mesh per entity; only the own predicted shots have a pool of 12).
- ShotBolt: BITE is shown two ways: the own predicted shot recolours its tail in the shader, a shot entity gets an additive sphere and cone. Both are kept as played; whether one look was meant for both is not determinable from the code.
- ShotBolt: the comments of styles 3, 6, 8 and 9 promise a "welding-spark wake", "laser wake", "mist dots", "escapement trail"; what exists is what the shader draws inside the quad (listed), no particles.
- HandTrails: `TrailStyle` comment names style 2 "jagged sawtooth/electric"; the shader's style 2 has no teeth, only a lens-shaped width and a brightness ramp. Kept as the code draws it.
- HandTrails: the shader comments attribute style 3 to "AFK, OMA" and style 4 to "HALO, MVP"; AFK has no trail (only its chain arc uses style 3) and HALO's is not drawn.
- HandTrails: the overhead mode's comment says it starts at +158° and ends at +4°; the code starts at 0.88π (158.4°) and ends at 158.4° − min(154.8°, span), so only spans of 154.8° and more reach +3.6°.
- HandTrails: the trail pool overwrites the oldest of 32 slots without checking that it has ended (`planner.ts:109`); with ten figures this was not reached in play, the behaviour at the limit is as coded.
- HandTrails: SUDO's combo variants set analytic sweep parameters that the live-tail path ignores (see Not built); whether the three sweeps were meant to be seen is not determinable from the code. Their half-widths (0.10, 0.11, 0.115) and durations (0.28, 0.30) do apply.
- HandTrails: `sideBias` is documented as "+left / −right"; with l = (f.y, −f.x) in map axes (x east, y south) that vector is the sheet's `n`. Which screen side it is depends on the handedness of the Unreal mapping; the file keeps `n`.
- Passives: a split-volley bolt uses the figure's bolt silhouette even for HALO and HUSH, whose kits replace `shotBolt`; whether their kits should draw it instead is not determinable from the code.
- Passives: the chain arc as played always connects exactly two points at 1.15 m regardless of the targets' kind; `view::AttackArc` carries a list. The multi-hop form with heights by kind (2.2 / 1.15 / 0.6 m) exists only in the debug hook.
- Passives: `drawChargeGlow` receives the accent and drops it (`game.ts:704`); the glow is team-coloured only.
- Passives: the split bolt's material starts as `figureBoltMaterial("sudo", #ff4f9a)`; colours, style, length and width are overwritten every frame from the bolt's figure, `burning` is not (stays 0).
- Protection rings need statuses the view does not carry: `programFx.ts:178-195` reads effect kinds such as stasis, reviving, revive, invulnerable, untargetable, spell_shield, health_floor, evasion, damage_reduction, suppress, taunt, forced_attack, commandeer, charm, fear, polymorph, tether, sleep, ground, break, echo, stick, heal_reduction, stealth, camouflage, disguise, true_sight, terrain_pass, return_anchor; `view::StatusKind` (`entities.h:61`) lists only Slow, Haste, Stun, Root, Airborne, Buff, Debuff, Shield, Dot, Hot, Stack, Reveal, Empower. `view::Status::rules` carries the rules' own kind string for the missing kinds (Fx.md, section 9).
- Protection ring precedence: `revive` and `invulnerable` overwrite an earlier find while every other kind only fills an empty one, and `revive` is tested in a separate statement; whether this order was meant is not determinable from the code. Kept as the code does it.
- Bolt height: a shot launched from an owner's muzzle settles at 0.52 m (`programLaunch.ts:31`), a shot without one flies at the default 0.1 m (`holograms.ts:188`), and the kit's `projectile` beat is given 1.12 m when the bolt has no height (`game.ts:2956`). Three heights for the same kind of shot; kept as the code does it.
- `holograms.ts:31` says "live zones ~0.7"; plain zones are drawn at 0.6 and only telegraphs at 0.7 (`programFx.ts:283, 303`). The code's numbers hold.
- `effects.ts:153` says the tower's aim line is "6 cm wide"; the half width in the code is 0.072 m, so the ribbon is 14.4 cm wide. The code holds.
- `holoPatterns.ts:92` says the kinetic hatching reads "///"; in map coordinates the lines run along (1, −1). Which way that leans on the screen depends on the camera; not determinable from these files.
- Telegraph progress: the browser estimates the total from the longest remaining time it saw, so a telegraph first seen late starts at 0; with the view's `Zone::startedAt` and `endsAt` the true share is available. The sheet uses the true share; the browser's look (starting at 0 on first sight) is the alternative.
- The wind-up table's "nova" row: the view's `AimShape` has no nova; a circle around the caster is assumed to arrive as `Self` with `ProgramLook::radius` > 0. Not determinable from the view headers: how a nova is told from a plain self cast.
- Not determinable from the code: which zone kinds `FieldObjects` takes over at a given moment (it decides per zone and zoom, `fieldKit.draw`), and so when the 0.54 ring replaces the table's shape; see `FieldObjects.cpp`.
- Not determinable from the code: the line width of the range circles in metres (a one-pixel GL line), and the tower muzzle point (`units.ts:1056 aimOf`, Figures' socket).
- The confirmation flash for the own OMA plays at the release instead of at the send, and its dash flashes at the send (`game.ts:1732` against `2703`); whether both timings were intended is not determinable from the code.
- FieldObjects, turret muzzle: the code's comment says "alternating twin barrels if present" (`G/field/fieldKit.ts:154`), the delivered `turret.glb` has one barrel mesh (x −0.291..0.419); the muzzle point still alternates ± 0.28 m. Kept as the code does it. The mesh's own asymmetry in x is the model's.
- FieldObjects, turret muzzle order: `triggerAttack` raises the shot count before the muzzle is read, so the first shot leaves from −0.28; whether the muzzle is read before or after the count for every caller is not determinable from the code: the order of `attackStart` and the projectile's first drawing within one frame.
- FieldObjects, ward: the comment says the eye is aimed "toward the 56° match camera" (`field/fieldKit.ts:281`); the code only cancels the entity's yaw, so the model's front points to map +y (south) with a ± 0.28 rad scan; no pitch is applied. Kept as the code does it.
- FieldObjects, clone and decoy: two hologram looks exist with different numbers, the patch on the caster's figure (`field/hologram.ts`) and the defines of the field model (`field/material.ts`). The sheet treats the figure patch as the look that was played (it is what shows whenever the caster's figure is loaded) and the model as the stand-in.
- FieldObjects, hologram comment: `field/hologram.ts:6` calls the clone's band a "rising pulse"; the term `fract(1.4 h − 0.65 t)` moves upward, so code and comment agree, but the outline branch (lines 59-72) depends on the figure's outline shader text containing `gl_FragColor = vec4(` and `, 1.0);`; whether the outline opacity (0.86 / 0.72) took effect is not determinable from the code read here: the figure's outline shader source.
- FieldObjects, no removal animation and no fade for smoke, pillars, portals, traps: objects vanish in one frame. Whether `Entity::presence` should fade summons in Unreal is the view's decision, not this sheet's.
- FieldObjects, pillar and portal vertex colours: the sheet lists them rounded to two decimals from `field-kit.glb`; the exact shape of the portal's spiral surface (vertices with alpha 0.55 lie on one radius, 0.83) is not determinable from the code: whether the surface is a disc or a band, read the mesh.
- FieldObjects, pet and turret size: no model scale is applied (scale 1) and neither follows `Entity::radius`; `chassisScale` returns 1 for them. Stated as fixed because it is what the code does; no comment confirms intent.
- FieldObjects, cel light of the field coat (`toonShade`: thresholds and shadow colours from `toonLight` in `G/toon.ts`) was not read; the sheet marks it free.
