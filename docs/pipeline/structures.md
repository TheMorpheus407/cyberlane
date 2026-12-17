# Structures pipeline: from a design direction to a game-ready GLB with states

How Node, Gate and Core were made, and what the game reads of them. Files: `art/models/structures/<name>/`
(the GLB, its textures, and the generated part views in `source/`), runtime table:
`art/models/structures_table.json`. The tools that built them are not part of this repository; this document
describes the stages and the conventions of the result. The build needs no Blender (numpy and Pillow only).

## Why structures are built differently from units

The first structures (`art/models/core`, `gate`, `defense_node`) were one generated model each, with moving parts
cut out by geometric masks. That gave a square plate for a ring, copied turrets and a recharge pose nobody could
read. Three changes:

1. **One generated model per part.** A structure is assembled from separately generated parts (mast and head; bunker
   and turret; plinth with core, one petal used four times, gun crown). A moving part is then a whole, closed mesh.
2. **Lights that carry rules are painted by position, not generated.** Health strips, the recharge dial and the
   Core's data core are painted into the light mask by rules on the surface position of every texel. Generated
   magenta is kept only for plain team lights.
3. **States are bone groups.** Every vertex hangs on exactly one bone; armour plates, functional parts, petals and
   the turret lift each have their own bones and their own clips, so states layer instead of needing one clip per
   combination.

## Stages

| stage | what happens | check |
|---|---|---|
| 0. what it must show | a few sentences per structure | owner, state, range and aim, rank among the three |
| 1. directions | three generated design directions per structure, each sheet: intact view from the game camera plus three states | look at every sheet at game size; choose with a reason |
| 2. part sheets | four views of ONE part, with the chosen direction and the style sheet as references | part alone and closed; functional lights drawn as dark glass; views elevated 30 degrees for parts whose top matters |
| 2b. cut views | the sheet is cut into front, left, back and right | |
| 3. image-to-3D | Tripo H3.1 multiview, detailed, with a face limit per part | the raw model from four sides: front axis (+X for Tripo), proportions, what stands upright |
| 4. build | one build script per structure on a shared library (next section) | triangles, bones, clips; writes the GLB and its textures |
| 5. table | the runtime table `art/models/structures_table.json` is written from the builds | |
| 6. look | stills and videos from headless Chromium | every still at full size, every state in both colours |
| 7. blind check | a viewer who does not know the design describes what the stills show | compare each answer with the key; verify every claim on frames before changing anything |

## What the build does

- **Part**: reads the raw GLB, turns Tripo's front (+X) to +Z, scales to a given size, stands it on the floor. An
  optional non-uniform stretch and vertex edits correct a generated part; every such correction is written in the
  structure's build script.
- **Textures**: flat base colour and magenta hue mask as for the units (source reduced to 2048 first, result 1024,
  eight colours).
- **Texel maps**: the surface position and face normal under every texel (UV triangles rasterised with numpy).
  A painter exposes them as arrays (`x`, `y`, `z`, `nx`, `ny`, `nz`, radius `r`, angle `ang`), and a rule paints
  `team` (R 255), `core` (R 128), `seq(mask, level)` (G 255, B = position in the sequence) or a flat base colour
  for bezels. Generated UV layouts have many small islands: texels outside every triangle take the value of the
  nearest covered texel, and the sequence position is spread six texels into its surroundings, otherwise filtering
  draws dark lines through a light and lights a segment's rim too early.
- **Bones**: functional bones are declared by hand with identity rest rotation (a rotation track means the same in
  every structure). Placing a part adds its triangles under one functional bone and cuts them into armour plates
  (farthest-point seeds on triangle centroids, nearest seed wins), one bone per plate. Plates that carry a light are
  marked and never chosen as damage.
- **Inner frame**: optional per group: the part's radius about its axis sampled on a ring grid (low percentile, so
  it stays inside), pulled in, drawn in two tones; `stepped=True` for shapes with flat steps (plinth under a
  column); `split` breaks it into pieces that fall separately.
- **Clips**: a clip is a function of time that returns world-space transforms for the bones it names (bones it does
  not name follow their parent). The library converts to local tracks, drops tracks that never leave the rest pose
  and writes channels only for the named bones. A ballistic helper throws a plate off, lets it fall, land and optionally
  shrink away; the damage picker chooses the plates of the damaged state with a bias towards the camera side and the
  top.
- **GLB**: one skinned mesh, one primitive per generated part plus one for the inner frame, textures
  embedded as PNG, animations with linear interpolation (30 fps, attack 60 fps).

## Conventions of a structure GLB

- Bones the client drives: `aim` (yaw), `pitch` (angle below the horizon). Bones it reads: `muzzle*`.
- Clip layers: `function` (idle, attack), `plates` (damaged), `lift` (Gate: shutdown, reboot), `petals` (Core: open,
  close), `all` (destroyed). `destroyed` starts from the damaged pose (and from the open pose for the Core).
- Light mask: R 255 team light, R 128 core light, G sequenced light, B sequence position. Sequence order: Node from
  the bottom segment up, Gate and Core clockwise from the back (12 o'clock seen from above).
- A structure that returns (the Gate) has no `destroyed` clip; one that stays down (Node, Core) has one.

## What went wrong and how it was noticed

| problem | noticed by | fix |
|---|---|---|
| thin dark lines through painted lights | the first still | gutter fill of the light mask |
| inner frame poking through plinth and deck | the stills | low percentile, ignore faces near the axis, `stepped` |
| health strip lying lit on the floor after damage | the stills | plates with lights are never damage plates |
| crown generated as an upright wheel | raw views | ring laid flat, pods kept (documented deviation) |
| four petals did not close, core light visible when protected | the stills | narrower petal, wider top, more lean, slimmer column, own power for the core light |
| barrels level while the shot goes steeply down | blind firing check | `pitch` bone, driven by the client |
| gun pod lifting off the crown when pitched | same check | pitch pivot at the shoulders |
| Node read as a utility pylon, not as a weapon | blind line-up | open |

## Open

- A petal generated as a true quarter of a truncated cone would close without the corrections.
- Damage states could dim the big lights or add scorch marks in the base colour (a second texture or a uniform).
- Plate edges follow the generated triangles; cutting along panel seams would look cleaner.
- `gltfpack` compression and a shared texture atlas per structure would cut file size and draw calls.
