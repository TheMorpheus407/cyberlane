# Operatives pipeline: from a concept sheet to a game-ready GLB on the shared skeleton

How the ten Operatives were made, and what the game reads of them. All ten share one skeleton and one set of
clips; a figure brings its mesh, skin weights, spring bones, attachments and its clip variants. Files:
`art/models/operatives/<id>/`, runtime table: `art/models/operatives/operatives_table.json`. The tools that built
them are not part of this repository; this document describes the stages, what each stage has to deliver and the
conventions of the result. Blender ran without a window (`-b`).

## 1. One manifest per figure

`art/models/operatives/<id>/manifest.json` describes a figure. Figures of the first run carry: `id` (stable key, used
for folders and file names), `handle` (display name), `description`, `team_light`, `concept` (the generator's job
IDs), `scale` (`height_m` or `head_top_m`), `texture` (toon arguments, head-region options), `face` (what the head
redraw takes from the costume sheet), `fit` (spring chains, region rules, skin options), `hands` (grip angle and
held prop per hand), `attachments` (props and parts at sockets), `extra_bones` (parts with their own motion),
`spring`, `colliders`, `clips` (`variants` with a reason, `params`), and `derived` (legScale, runSpeed, height,
sockets, paths of the built files). Figures rebuilt from a rigged delivery (section 7) carry `sources` and
`budgets` (triangles, joints, textures of the match file) and, most of them, `skeleton` and `clips` instead. The
game does not read the manifests; it reads the GLBs and `operatives_table.json`.

## 2. What every Operative shares

**Skeleton** (`skeleton/skeleton.json`): `root`, `hips`, `spine`, `chest`, `upperChest`, `neck`, `head`, `left|right` +
`Shoulder`, `UpperArm`, `LowerArm`, `Hand`, `UpperLeg`, `LowerLeg`, `Foot`, `Toes` (VRM names, 23 bones). glTF axes
(+Y up, +Z forward, +X = the character's left), metres, identity rest rotation on every joint, so a rotation track
means the same on every body and proportions live only in the joint offsets.

**Figure bones** (in `<id>_skeleton.json` under `extra_bones`):
- `leftFingers`, `rightFingers`: one finger-bundle bone per hand at the knuckle line; the grip angle per hand and clip
  comes from `hands` (held prop: 55-78 degrees; empty hand: about 20; open in `cast_line` and `channel`, and on the
  floor in `respawn` and at the end of `death`, where curled fingers went 6 cm into the floor);
- `<joint>Half` at shoulder, elbow and knee: parented to the joint's parent, rotated by half the joint's local rotation
  (baked into every clip and recomputed at runtime, see section 6).
Sockets: `socket_hand_r|l` (now the fist centre from the hand frame, so a held prop sits in the closed hand),
`socket_shoulder_l`, `socket_head_top`, `socket_back`, `socket_tail`, `socket_ground`. Spring bones:
`spring_<chain>_<n>` plus `spring_<chain>_end`; a chain may start at a socket (`region: socket_chain`, SUDO's tail).

**Clips** (`animations/clips/<name>.json`, 30 fps, also `animations/operative_anims.glb`): 19 clips total: `idle`, `run`,
`attack_ranged` (marker `fire`), `attack_melee` (`hit`), `cast_point`, `cast_line`, `cast_cone`, `cast_target`,
`cast_self` (`cast`), `channel`, `dash` (`go`, `land`), `hit`, `stun`, `death`, `respawn`, `uplink`,
`uplink_depart` (`snap`), `uplink_arrive` (`land`), `victory`.
Sources include eight retargeted from the Meshy library, shared scripted clips (among them the canonical
`cast_cone` and `cast_target`), per-Operative exaggerated attack and cast variants across all ten figures, and
per-Operative Uplink suites:

**Per-figure Uplink suites** (injected losslessly into all ten GLBs): each Operative
brings a bespoke 1.60 s `uplink` channel loop tailored to its signature prop (SUDO's overhead loading-spinner tail,
HUSH's confessional cross-chest vigil, LUX's runway broadcast wave + mirror check, MAGPIE thumping DOLORES as a radio
mast, VOLTY's bouncy mascot cheer, HALO's concert mic farewell, AFK scrolling his phone while twin backpack arms act as
satellite antennae, OMA checking her watch on her cane with a servo-boot toe tap, OPAL's rigid mannequin crest frame,
MVP's ballet en pointe crown with 360-deg `windup_key` spin), plus tailored `uplink_depart` (anticipation coil into
upward lift) and `uplink_arrive` (drop-in landing cushion on the base re-entry pad).

**Per-figure attack and cast suites** (injected losslessly into existing GLBs without modifying meshes, UVs, weights
or textures): every
Operative brings bespoke variants for `attack_ranged`, `attack_melee`, `cast_line`, `cast_cone`, `cast_point`,
`cast_target`, `dash`, and `cast_self` authored for 55-80 px match-camera readability (bold silhouette wind-up,
extended release pose with 120-180 ms hold, clean recovery). Examples: SUDO concentrates tail bend in base segments 1-2
so her 0.95 m tail whips over her right shoulder and extends past her silhouette with `spring_tail_end` as muzzle; AFK
keeps his hands on his phone and noodle cup while `rig_arm_gun` and `rig_arm_screen` execute turret swings; VOLTY uses
whole-body mascot hops and tilts to overcome his 29 cm arms; MVP pairs ballet arabesques/pirouettes with rapid
`windup_key` spin bursts. They were compared with the earlier clips at the exact match camera (1600x900, 24 m,
52 deg) and close up.

| clip | duration, marker | what reads at 17 m |
|---|---|---|
| attack_ranged | 0.6 s, fire 0.20 | torso coils and the hand is cocked beside the head, the arm snaps to full length at shoulder height while the torso uncoils and the hips shift forward, recoil up and back, the free arm counter-swings back and out |
| cast_point | 0.8 s, cast 0.34 | the hand sweeps up above the shoulder, then strikes down to a floor spot 5 m ahead with a 22 degree forward bend and a 7 cm hip drop; free arm swings back |
| cast_line | 0.8 s, cast 0.32 | both hands drawn back to the waist beside the body (not to the chest) with a backward lean, then both arms thrust straight out from the shoulders with an 18 cm hip lunge, palms forward |

The rig jobs brought eight more library clips (232 Cowboy_Quick_Draw_Shooting, 259/260/262
pushes, 125/129 spell casts, 279 point forward, 387 thumbs up); none was
clean enough to replace a scripted clip (small arm motion, walking or deep lean), so they are not used.

**Clip variants** (`clips.variants`, on the canonical skeleton plus the figure's part bones):
SUDO `attack_ranged` (the tail strikes over her right shoulder, the hands keep the idle), AFK `attack_ranged` (his
hands keep phone and noodle cup, the rig's gun arm swings forward and fires), VOLTY `uplink` (the right arm waves
beside the head; the short arms cannot reach the ear). The SUDO strike spreads 180 degrees of bend over the six tail
segments, decreasing towards the tip (a share growing towards the tip rolled the tail into a loop behind her).
**Parameters** (`clips.params`): `mirror` (LUX, HALO, OMA, OPAL: `uplink` mirrored, the empty left hand goes to the
ear, the weapon hand stays free; the weapon had gone into the head), `run_stride` (OMA 0.6: hips
and leg swing scaled about the mean pose, feet keep the clip's roll, the slower run speed falls out of the foot pass),
`posture` (OMA: constant forward bend of spine and chest, head lifted), `clearance` (default on).

## 3. What a concept sheet and its turnaround must give

1. **One continuous, closed body.** Clothing closed enough for the platform's checker; trousers if the legs could read
   as bare (OPAL's legs were porcelain in the sheet; the turnaround prompt asks for straight-leg pearl trousers over
   the boots with waistband, crease and folds, in a warmer white than the skin, which reads clearly).
2. **Arms clear of the body** at 40-45 degrees, hands open (finger bundles need open hands at rest).
3. **One team light, flat magenta (#FF3DA8), crisp, no glow.** Everything else unlit. Check the result for magenta
   that is not the light: lips and irises of MVP and SUDO came out magenta-ish in the Tripo texture and would glow in
   team colour (fix: `texture.head.led_keep_rows`, or draw the light as shapes from the redraw, `led: circle|ellipse`).
4. **Separate parts are left out** of the turnaround: held props, backpacks, tails, keys (they come from Tripo
   image-to-3D, section 5).
5. **Check every side view for its facing and its near arm.** gpt_image drew both side views of MAGPIE from her right
   (v1) and then a mirror image as the left view (v2: face to the right, left arm in front); mirroring that view gave a
   correct left view. One-sided details (AFK's high sock, OMA's thermos, MAGPIE's cheek plate) jumped sides and were
   repainted per view.
6. **Big flat details.** The face no longer depends on the turnaround (section 4), so the sheet's face only has to
   be right in the costume sheet.

## 4. Stages for one more figure

| stage | what happens | check |
|---|---|---|
| 1. turnaround | a four-view sheet generated from a layout prompt, a character block and a render block, with the costume sheet and the props sheet as references | facing and near arm of both side views, one-sided details, only the light magenta |
| 1b. cut and fix views | the sheet is cut into front, left, back and right; one-sided details are repainted per view if needed | |
| 2. image-to-3D | Tripo H3.1 multiview | four-view preview; a grey texture (MAGPIE v2: mean 105, spread 8) means the texture stage failed: retry with changed texture settings (`texture_alignment: geometry`, another `texture_seed`) |
| 2b. face +Z | the model is turned by -90 degrees so that it faces +Z | |
| 3. Meshy rig | automatic rigging of the turned model at the figure's height, with one library clip as reference | worked for all eight, including the mascot VOLTY |
| 4. manifest | `manifest.json` (section 1) | |
| 5. textures and head render | flat textures and a front render of the head (without a redraw the head region carries the model's own colours; the GLB is usable) | |
| 6. head redraw | a generated front view of the face in the costume sheet's style | the face in `<id>_head_compose.png` (render, registered redraw, result) |
| 7. local build | fit, bake and build (section 5) | |
| 8. props | each prop from image-to-3D, then normalised (orientation, length, grip, toon textures) | previews of the normalised props |
| 9. variants | the figure's clip variants, baked again | |
| 10. look, measure, review | stills and clips from headless Chromium, measurements, the skin check | verify every claim of a review on frames or numbers before changing anything |

## 5. What the local steps do

- **Toon textures**: flat base colour and LED mask of the body at 1024 (source downscaled to 2048 first); the
  body's LED mask is left empty when the light lives in the head or on a prop.
- **Head texture**: own 1024 region for the front-facing triangles of head and neck in a 2048x1024 atlas (left half
  body, right half head; about 2100-2300 texels per metre against a few dozen texels per face before). `render`:
  numpy rasteriser, front orthographic view of head and neck in the flat body colours. `compose`: the redraw is
  registered to the render by silhouette (scale and shift with the best overlap, IoU 0.93-0.99 except HALO 0.80,
  whose redraw dropped the collar), blended over the interior with a feathered edge so the outline keeps the model's
  colours, snapped to a 12-18 colour palette; LEDs: body LED carried over (`led: none`, optionally limited to rows),
  or clean filled ellipses/circles from the redraw's magenta (`led: circle|ellipse`, `led_row` spaces N equal lights
  evenly, `led_scale`, `led_bar` adds a lit bar at mask level 0.55 behind a row of lights).
- **Head redraw**: gpt_image_2_5 (1:1, 2k) gets the head render as first reference (framing and
  outline of the real mesh) and the costume sheet as second (the face); the result is a clean front view in the
  sheet's style. The face prompt sits in the manifest.
- **Fit**: scale, floor, joints from the Meshy rig, sockets, spring chains, plus region
  rules (`reweight`), weight smoothing (Laplacian on the welded mesh; elbow and knee 8 iterations, shoulder off,
  because smoothing the shoulder folded the armpit: 2 % flipped triangles against 0.01 % without), half-angle helper
  bones (`h = 2 min(parent, child)` per vertex moves to the helper), finger bundles and the hand frame (finger
  direction, curl axis, palm normal, fist centre; the palm offset is capped at 3 cm, VOLTY's mitten measured 19 cm
  thick and put the fist inside the body), and `split_legs` (OPAL, MVP: below the crotch a vertex keeps only the leg
  of its own side; applied after smoothing and helpers, which otherwise mix the touching inner thighs again; knee
  radius ratio 0.51/0.42 -> 0.91/0.89). Fit options used once: `uplink_head_contact`, `uplink_hand_out`,
  `uplink_elbow_up` (HUSH: hand held at the ear with the elbow raised, so the huge forearm passes above the
  shoulder).
- **Bake**: a foot pass, the manifest's parameters and variants, and a clearance pass: forearm,
  hand and held-prop points are tested against the skinned torso and thighs (nearest surface point and its normal),
  real penetrations are pushed out with arm IK (1.5 cm margin, capped, smoothed over time); a side whose penetration
  does not drop keeps the clip's own arm. Then finger, helper and part tracks (MVP's key turns at 12 rpm, in loops
  rounded to half turns).
- **Build** (Blender): atlas and head-region UVs (per triangle corner), figure bones, props from normalised
  Tripo GLBs with their own toon textures (`kind: glb`; orientation from the hand frame with `aim_hand`/`front_hand`),
  skinned props on spring chains (`chain`, `chain_axis`), parts with jointed arms (`arms`, AFK's rig), scripted
  fallbacks (`pip`, `lipstick`, `cranes`, `phone`).
- **Props**: Tripo prop to game prop: main axis by PCA (or a raw axis) to +Z, spin, length,
  grip point at the origin; toon textures at 512 with every magenta painted out unless the prop is the light.
- **Skin check** (`<id>_skin_check.json`): CPU skinning of shoulder, elbow and knee zones (vertices near the joint
  that hang mainly on that joint's bones) over the clips with raised or bent limbs; radius ratio to the joint
  (collapse) and flipped triangles, Meshy weights against corrected weights.

## 6. Runtime notes (three.js)

- Load the figure GLB and use its clips (or the shared `operative_anims.glb` through `rig.ts`).
- Helper bones: every frame `xHalf.quaternion = slerp(identity, x.quaternion, 0.5)` after the mixer (needed for the
  shared clips, harmless for the embedded ones, which carry the same tracks).
- Spring bones: reset to rest before the mixer, take the mixer's rotation as the target after it; a keyed chain bone
  (SUDO's tail strike) follows its track with `keyedStiffness` (default 0.8), the spring adds follow-through.
- The body mesh is the largest skinned mesh (skinned props are skinned meshes too; the first measurement of AFK and
  SUDO measured the rig and the tail).
- Team colour: one uniform per figure; LED mask in the atlas or on the prop; fully lit texels get a 40 % white core,
  a lit bar at mask 0.55 stays plain team colour; max-filtered mip chain keeps thin lights at distance.
- Run: `timeScale = moveSpeed / runSpeed` (table).

## 7. HQ Dual-LOD Pipeline (Meshy 7 Ultra + Blender Polish)

Proven end-to-end on SUDO (stylized anime body + separate hard-surface tail) and HUSH (armored brute with visor LEDs,
respirator grille, asymmetric forearm wraps and dangling cranes).

### Generator bake-off findings

Three high-resolution 3D generators were tested head-to-head on identical clean front/4-view turnaround inputs:

| Generator | Settings | Raw mesh | Verdict |
|---|---|---|---|
| **Meshy 7 Ultra** (`meshy_v7_image_to_3d`) | `ultra_mode: true`, `target_polycount: 300000`, `topology: triangle`, `should_remesh: true`, `enable_pbr: true`, `pose_mode: a-pose`, `symmetry_mode: auto`, clean front view + material `texture_prompt` | ~309k tris, ~20 MB, 2K PBR | **Winner on both figures.** Strongest faces, eyes/visors, hard-surface relief (HUSH's 4x4 confessional grille and 5 exact round visor lights), clean hands and matte cloth roughness. Single-view back omissions (HUSH's 5 back-coat flames, SUDO's invented back-hood mark) are quick and deterministic to fix in Blender UV projection. |
| **Tripo H3.1 Multiview** (`tripo_h3_1_multiview_to_3d`) | `face_limit: 500000`, `geometry_quality: detailed`, `texture_quality: detailed`, `pbr: true`, `texture_alignment: original_image`, 4 views (`front/left/back/right`) | ~480k tris, ~22 MB, 4K PBR | Accurate 4-view proportions and crisp 4K textures, suited to asymmetric mechanical props and structures. Weaker on character faces/visors (eerie sunken anime eyes on SUDO; 8 shiny metal beads replacing HUSH's 5 visor dots) and overly glossy vinyl roughness on fabric. |
| **Hunyuan3D v3** (`hunyuan3d_v3_image_to_3d`) | `face_count: 1000000`, `enable_pbr: true`, `generate_type: Normal`, 4 views (`front/back/left/right`) | ~1,000k tris, ~60 MB, 4K PBR | Highest face count, weakest character fidelity: uncanny sculpted doll faces, mirrored single-sided accessories (dual boom-mics on SUDO, wristbands mirrored onto both arms on HUSH) and softened mechanical detail on HUSH's grille and visor. |

### Blender polish, Smart-UV baking and Dual-LOD build

1. **Pre-clean turnaround views**: fix single-sided asymmetry in the front view before calling Meshy 7 Ultra (for HUSH,
   cleaning mirrored wristbands off his right forearm made Meshy output accurate asymmetry in one pass).
2. **Mesh cleanup & UV-space repaint**:
   - Raw glTF files split vertices along UV seams (~80k duplicates); weld with `remove_doubles(1e-5)` before decimating
     so decimation stays 100 % watertight.
   - Generate clean Smart-UV layouts on the decimated Close (~95k body) and Match (~30k body) targets with a `2.4-2.6x`
     head UV scale boost, then bake `BaseColor`, `MetallicRoughness` and `LED` from the 300k master via C++ `BVHTree`
     nearest-surface transfer. This eliminates Collapse decimation UV zig-zags on striped socks and
     stole hems while keeping faces sharp.
   - Paint character-specific details directly in UV/3D space: strict team-LED masks (neutralizing pink/orange base under
     LED regions so Team B lime stays pure), back-coat emblems/fixes, facial touches (SUDO's cheek plaster, corner fang
     and chest key+paw emblem; HUSH's 5 back-coat candle flames and exact 5-dot visor mask), and matte cloth roughness
     tuning.
   - Replace low-poly separate props where hard-surface precision matters (SUDO's tail was rebuilt as
     a beveled 11-segment cybernetic tail with glowing joint rings and an 8-petal loading-spinner emitter crown).
3. **Auto-rigging & skeleton fit**:
   - Rig the cleaned 95k body via `3d_rigging` (`enable_animation: false`; a geometry-only GLB keeps the
     upload light).
   - Fit onto the shared 23-bone skeleton + half-angle helpers + finger bundles + spring chains
     (`ik_residual_max_cm = 0.0`) and inject all 19 clips (including all signature attack, cast and Uplink variants).
   - Export two LODs from the same rigged source:
     - **Match LOD** (`<id>.glb`, ~35k tris near / ~10.7k far via runtime `MeshoptSimplifier`, ~3.3-3.4 MB, 2K unflattened
       WebP BaseColor + LED, all 19 clips).
     - **Close LOD** (`<id>_close.glb`, ~100-103k tris, ~7.1-7.3 MB, 2K WebP BaseColor + LED + MetallicRoughness, 4 stage
       clips `idle/victory/uplink/attack_ranged`), loaded lazily (`FIGURE_CLOSE_URLS` in `packages/client/src/assets.ts`
       and `packages/client/src/menu/stage3d.ts`) only when a close view opens.
4. **Keep painted detail under the cel shader**: side-by-side toon renders
   show unflattened 2K textures read cleaner than 16-color quantization in both match 3x and close-ups while keeping the
   exact cel-shaded silhouette from `src/game/toon.ts`.

## 8. Open problems

- The three reworked clips (`attack_ranged`, `cast_point`, `cast_line`) did not read better than the first ones in
  blind reviews at game size: at the game camera the figure faces the camera, so any forward motion runs along the
  line of sight. A next attempt should either judge the clips with the figure turned 45-90 degrees (as in play) or
  move more of the action sideways and upwards; a short muzzle or cast effect in the game will carry much of the
  reading.
- The variant attacks of AFK (rig arm) and SUDO (tail) read weakly.
- VOLTY's shoulders collapse when the short arms go up (radius ratio 0.37) and fold triangles (19 % of the zone);
  OMA's chunky cardigan sleeves fold at the elbow with or without corrections (17 %).
- Team lights on the face are small at the game camera, which looks down on the top of the head.
- The redraw follows the costume sheet, not always every detail: HUSH's redraw shows the eyes under the bar.
- Feet slide while getting up in `respawn` on long-legged figures (HALO up to 47 cm in one phase) and VOLTY's short
  legs slide in `run` (18 cm); scripted clips remain plainer than motion capture.
