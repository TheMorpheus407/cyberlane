# CyberlaneWorld: the map, its ground, its light, its weather

Conventions: `README.md` of this directory. Reference paths: `G/` = `packages/client/src/game/`, `W/` = `G/world/`.

## 1. What the module is, and what it is not
The world has two halves, and only one of them is in this module.

**The layout is logic and lives in `native/client/world/`.** Where every wall piece, building, lamp, marking and
plant stands is decided by rules that are pure, seeded and tuned (36 files, about 2,800 lines today). They are
translated file by file like the rules core, and they have an oracle: the TypeScript game computes the placements
of both maps (`W/groundAudit/inventory.ts`, and `unreal/Cyberlane/Build/dump_scene.ts` writes them out), the C++
layout must give the same list. Section 2 is the list of those files for the manifest. Their result reaches this
module as `cl::view::World` (`native/client/view/world.h`).

**This module instantiates.** It turns the laid-out world into Unreal objects, lights it, wets it, rains on it and
shows what changes with the match (fog of war, objectives, pickups). It decides no position.

**What is not built again** (the browser client had to; Unreal has it): the toon and night shader over every
material (`kitShader.ts`, `buildings/mesh.ts` streetLight, `materialLayer.ts`, `edgeFinish.ts`), baked lamp spill
and window reflections as textures (`lightBake.ts`, `windowReflections.ts`, `lightScreens.ts`), glow cards and
light cones (`atmosphere/lampGlow.ts`, `lightCones.ts`), the planar mirror of the road (`wetRoad.ts`, `wetness.ts`,
`rainFilm.ts`, `render/streetOptics.ts`), bloom and grade passes, cel shadows, the painted ground plates projected
along the camera (`plates/material.ts`, `geometry.ts`, `library.ts`, `scenery.ts`), tier switching by distance
(`buildings/detail.ts`, `streets.ts`: Nanite draws the delivered mesh), instancing housekeeping (`kit.ts`,
`kitVisibility.ts`, `spatialCells.ts`, `shownMatrices.ts`).

The same holds for these files, which no row below names (`replaced.md` has one line on each): the 14 m near field
inside which the full mesh drew (`kitNearField.ts`: tier switching); packing visible cells into one draw and merging
outline hulls (`packedInstances.ts`, `kitOutlines.ts`: instancing housekeeping and the ink outline); the aura cards
before signs, drawn mainly for the road's mirror (`atmosphere/holoAuras.ts`: glow cards); the lit windows per
building kind as data for the baked reflections (`buildings/windowSockets.ts`, `windowCatalog.json`: windows light
through their delivered emissive maps and Lumen); the grid and pitch of the painted plates (`plates/layout.ts`,
`plates/faceSource.ts`, `plates/surfaceFinish.ts`); the graybox ground shown before the kit is drawn
(`G/mapmesh.ts`, except its fog texture, 5.7); the frustum culling and the reduced copy for shadow and mirror
passes of `installedFixture.ts`; loading helpers (`assetUrl.ts`, `streamTexture.ts`, `paint.ts`: textures and
models come from the import); `G/worldShaders.ts` (a list of re-exports); `sky.ts` (no file of the browser client
imports it; the background is 5.1's). `structureShader.ts` is the material of Nodes, Gates and Cores and belongs
to CyberlaneFigures (`Figures.md`, section 7, light masks).

## 2. The layout rules: files for `native/client/world/` (translated, with an oracle)
Target `native/client/world/<same name>.{h,cpp}`, namespace `cyberlane::client::world`. Translation rules are the
guide's; three points matter here more than elsewhere:
- **Seeded and ordered.** The layout uses mulberry32 (`W/random.ts`) with seeds made from the map; the same calls
  in the same order give the same world. No reordering, no early exits that skip a draw.
- **`Math.round`** rounds halves towards +infinity (−2.5 becomes −2); `native/base` has the function.
- **`Math.sin` in a seed** (`W/lampSites.ts`: `|sin(x·15.13 + y·27.53)·1397.11| mod 1`) is not bit-stable across
  math libraries. The oracle decides; if it differs, the seed moves to `native/base`'s table sine and the
  TypeScript game is changed with it in the same step.

| Source | Lines | Job |
|---|---|---|
| `G/worldPlan.ts` | 328 | `planWorld`: walls, corners and curbs traced from the contour, floor and roof tiles, camps, base furniture |
| `W/fields.ts` | 144 | distance fields of the walkable shapes, clips, floor kinds |
| `W/contours.ts` | 176 | marching squares and simplification of the outline |
| `W/placements.ts` | 148 | the `Placement` type, `onBlockBehindRim`, rim scenery |
| `W/solidFootprints.ts` | 84 | occupancy of nav cells, `fitSolid`, `fitWall` |
| `W/edgeStock.ts` | 29 | which piece stands on which kind of edge, the wall sill |
| `W/framePort.ts` | 47 | fitting the shop mark |
| `W/streetDressing.ts` | 34 | second stage: shops, buildings, lower city, lanterns, signs |
| `W/streetClearance.ts` | 411 | the street kit's clearance: `clearStreetPieces` (streetSigns' own pass) and `settleStreetKit`, the one pass at the end of `streetDressing` that moves or leaves out booths, furniture, lamps and street pieces standing in a kerb's part above the deck, a building, a front, the kit, a sign, another piece or a doorway, with one spacing for the lamps of every rule; it reads `art/world/kit_drawn.json` (what the scene draws, written by `packages/client/scripts/groundAudit/kitDrawn.ts`), which becomes data of the C++ layout as it is |
| `W/shopPlan.ts`, `furniturePlan.ts`, `lampSites.ts`, `fixtures.ts`, `exchangeGuides.ts`, `accessPlan.ts`, `yardSurfacePlan.ts`, `streetPlan.ts`, `enamelPlan.ts`, `printFrame.ts`, `floorClearance.ts`, `filteredStock.ts`, `drawnGround.ts`, `overlook.ts`, `structureLightPlan.ts`, `foregroundBank.ts`, `kitchenVents.ts`, `random.ts` | 88, 30, 38, 17, 20, 88, 47, 99, 116, 13, 8, 21, 67, 69, 13, 13, 19, 11 | one rule each, as named |
| `W/streetSigns.ts` | 805 | shop bay, skyline towers, signs and every street fixture |
| `W/buildings/layout.ts`, `dimensions.ts`, `catalog.ts`, `plots.ts`, `edges.ts`, `frontageRows.ts`, `cornerLots.ts`, `streetside.ts`, `objectiveLandmarks.ts`, `interiorLots.ts`, `blockCourts.ts`, `residences.ts`, `neighbourShops.ts`, `plantedFurniture.ts`, `lowerCity.ts`, `bankPlan.ts`, `lodFiles.ts` | 141, 22, 51, 47, 48, 108, 84, 39, 62, 49, 34, 46, 42, 23, 84, 72, 23 | building plots and what stands on them |
| `W/plates/brushPlan.ts`, `curb.ts`, `commercial.ts`, `landmarks.ts`, `laneSection.ts` | 115, 31, 31, 59, 11 | brush beds and the live plate rules |
| `W/plates/proxies.ts` | 38 | only its type `Proxy` (line 16), which `curb.ts`, `commercial.ts` and `landmarks.ts` use: `plates/proxies.h`; its function `proxyVolumes` (18-38) is not translated |
| `W/cityPlan.ts`, `W/solidSurvey.ts` | 55, 40 | a test proxy and a survey that two translated tests need (`worldPlanStreets.test.ts`, `solidFootprints.test.ts`) |
| `W/kitDelivery.ts`, `W/structureFootprint.ts` | 25, 7 | data: which planned parts are drawn, footprint scale |
| `W/groundAudit/inventory.ts` | 108 | the list of everything placed: becomes `layout.cpp`, which fills `view::World` |
| the numbers of the Core ring and berths in `W/kitShader.ts:252-268`, `W/pavingStock.ts`; of hexes in `W/nodeHalo.ts`; of lamp colours in `W/windowReflections.ts:13-36`, `W/atmosphere.ts`; of the vents in `W/atmosphere.ts:138-150` with `W/atmosphere/hash.ts` | | new file `marks.cpp` and `lamps.cpp`: these numbers leave the shaders and become `Mark` and `Lamp` entries (section 5 has them). `lamps.cpp` also fills `World::vents`: one per storm grate with spread max(0.5, 0.4 × width), warm where `hash(1.9 x + 2.7 y)` exceeds 0.45, and two more on District; `hash` is sin-based (`hash.ts:3`), so the rule of `Math.sin` in a seed above applies to it |

`W/surfaces.ts` (21 lines) is not data to translate: it holds which delivered texture lies on which floor kind,
as three.js textures. It is this module's (`GroundLayer.cpp`, 5.2); the textures come from the import.

Not translated (tests and proxies only): `galleryPlan.ts`, `utilityPlan.ts`, six test-only files of `plates/`
(`arcade.ts`, `concourse.ts`, `exchanges.ts`, `frontages.ts`, `nodeShops.ts`, `promenade.ts`),
`groundAudit/measure.ts`, `placed.ts`, `shape.ts`, `tolerances.ts`, `clearance.ts` (they stay as checks of the
TypeScript game until it is retired).

**The delivered models' newest state** (31 buildings at `ultra`, all nine hero fronts, every street-kit part in
four tiers, tiered furniture and lantern) came with placement code that differs from the earlier layout's (the
street kit's: larger vehicles, `facingTheStreet`, pieces that step aside; the buildings': deeper fronts step
back). The layout is translated from the TypeScript game with both in it. **Open:** Higgsfield's shop is a street
front at x = 94.5 in the buildings' placement code and a building at the corner lot in the street kit's; the
translation takes whichever the TypeScript game holds.

## 3. Files of the module
`Public/` (frozen once written; other modules include these):

| File | Purpose and declarations |
|---|---|
| `CyberlaneCoords.h` (exists) | `CyberlaneCoords::MapToWorld`, `WorldToMap`, `ThreeToWorld`, `ThreeDir`, `YawToRotator`, `FromThreeMatrix` |
| `CyberlaneWorldSubsystem.h` (exists, grows) | `UCyberlaneWorldSubsystem`: `ApplyFrame(const view::Frame&)` (builds the world when `Frame::world->revision` changes, then runs the layers' frame hooks); `LoadScene(File)` (the proof path, section 6); `IsWalkable(x, y)`, `GroundHeight(x, y)` (0 on the floor, 0.895 on the deck), `MapWidth`, `MapHeight`; `float Seen(x, y) const` (the fog value at a map point, for Figures and Fx to dim what stands in unseen ground) |
| `CyberlaneWorldLayerRegistry.h` (exists, grows) | `FCyberlaneWorldBuild { UWorld* World; const view::World* Layout; const FJsonObject* Scene; UCyberlaneWorldSubsystem* Subsystem; }`, `FCyberlaneWorldLayerEntry { int32 Order; TFunction<void(const FCyberlaneWorldBuild&)> Build; TFunction<void(const view::Frame&, UWorld*)> Frame; }` (`Frame` may be empty) |
| `CyberlaneAssets.h` | `CyberlaneAssets::ContentPath(view::Text Model, ECyberlaneTier Tier) -> FString` (`world/gen/buildings/bao` at ultra → `/Game/World/buildings_bao_ultra`; the rule of `Build/import_world.py`: last directory and file name joined by `_`, every other character than letters, digits and `_` as `_`), `FindMesh(Path) -> UStaticMesh*` (asset registry, logs `CYBERLANE asset missing: <path>` once per path), `ECyberlaneTier { Low, Medium, High, Ultra }`, `TierFor(Model) -> ECyberlaneTier` (the finest tier delivered for the model, capped by the setting `world.detail` of CyberlaneSettings) |
| `CyberlaneNight.h` | `struct FCyberlaneNight` with the look's numbers (section 5.1) and `const FCyberlaneNight& CyberlaneNight()`; Figures and Fx read the key light's direction and the exposure from it |

`Private/Layers/` (each file one `CYBERLANE_REGISTER(WorldLayer, <Name>)`; `Order` in brackets):

| File | Purpose | Reference |
|---|---|---|
| `EnvironmentLayer.cpp` [0] (exists) | the night: moon, sky fill, height fog, exposure and Lumen settings | `G/worldLight.ts`, `G/game.ts:587-593`, the grade of `render/streetBloom.ts` as intent |
| `GroundLayer.cpp` [10] | floor per floor kind at height 0 and the deck at 0.895 from the grid and outlines, wet | `G/worldPlan.ts:183-222`, `W/surfaces.ts`, `W/wetness.ts` as intent |
| `PlacedModelsLayer.cpp` [20] | every `view::Placed` as instances, by install rule | `G/worldView.ts:313-318`, `W/buildings/mesh.ts:126-196`, `W/groundAudit/placed.ts:27-35`; for the families `lantern` and `guide`: `W/streetLamps.ts`, `W/exchangeLights.ts`, `W/installedFixture.ts` (the fit only) |
| `ShopInteriorsLayer.cpp` [21] | the rooms behind the glazing of six lit shop fronts, on two painted layers | `W/shopInteriors.ts`, `W/kitShader.ts:333-367`, `G/worldView.ts:179, 324` |
| `MarkingsLayer.cpp` [30] | every `view::Mark` on the ground | `W/enamelPlan.ts`, `W/markings.ts`, `W/lettering.ts`, `W/exchangePaint.ts`, `W/kitShader.ts:252-268`, `W/nodeHalo.ts`, `W/accessCovers.ts`, `W/yardSurfaces.ts` |
| `LampsLayer.cpp` [40] | every `view::Lamp` as a light | `W/atmosphere.ts`, `W/lampSites.ts`, `W/fixtures.ts`, `W/windowReflections.ts:13-36` |
| `BrushLayer.cpp` [50] | brush beds: soil and crowns, following the fog | `W/plates/cover.ts`, `W/plates/specimens.ts`, `canopyExposure.ts`, `canopyLight.ts` |
| `RainLayer.cpp` [60] | rain streaks and splashes around the camera | `W/atmosphere/rain.ts` |
| `GratesLayer.cpp` [31] (exists) | the storm grates' covers, until `MarkingsLayer.cpp` draws `MarkKind::Grate` | `W/accessPlan.ts`, `W/accessCovers.ts` |
| `SteamLayer.cpp` [61] (exists) | steam from the storm grates, the alley vents and the kitchen flues, with a drain light under each vent | `W/atmosphere/steam.ts` (its puff seeds: `W/atmosphere/hash.ts`), `W/atmosphere.ts:137-153`, `W/plates/steam.ts`, `W/kitchenVents.ts` |
| `TrafficLayer.cpp` [62] (exists) | distant traffic below the deck, drones over District's central alley | `W/atmosphere/distantTraffic.ts` |
| `RainSplashLayer.cpp` [63] (exists) | where the rain lands: spark and ring on the road around the camera's focus | `W/atmosphere/rain.ts` (splashes) |
| `SignAurasLayer.cpp` [64] (exists) | the scanning glow before freestanding signs | `W/atmosphere/holoAuras.ts` |
| `CyberlaneStreetAir.{h,cpp}` (exists) | the actor the four moving layers draw with: one instanced field of unit quads per material, per-instance numbers, all motion in material code | |
| `FogOfWarLayer.cpp` [70] (exists) | unseen ground under a veil with a soft edge that follows vision | `G/fog.ts`, `W/shaderCommon.ts:5-27`, `G/mapmesh.ts:19-22` (the fog texture) |
| `CutawayLayer.cpp` [71] | foreground roofs and storefronts fade where a unit stands behind them | `W/shaderCommon.ts:81-99`, `W/sceneryCutaway.ts`, `G/game.ts:3661` |
| `ObjectivesLayer.cpp` [80] | Relay circle and progress, Wrecker rings, camp octagons | `G/objectiveLayer.ts`, `G/objectives.ts` |
| `PickupsLayer.cpp` [81] | pickups: model, hover, spin, ring | `G/objectiveLayer.ts` |
| `StructureLightLayer.cpp` [82] | the light the nearest structures throw | `W/structureLight.ts`, `W/structureLightPlan.ts` |
| `SceneMeshesLayer.cpp` [20], `SceneLightsLayer.cpp` [40] (exist) | the proof path: meshes and lights from a scene file (section 6); they do nothing when the build has a `Layout` | |

`Private/` beside the layers: `CyberlaneAssets.cpp`, `CyberlaneNight.cpp`, `CyberlaneWorldSubsystem.cpp` (exists),
`CyberlaneJson.h` (exists), `CyberlaneGroundMesh.{h,cpp}` (builds one `UProceduralMeshComponent` section from a
cell mask: row runs of cells merged into quads, UV = map metres; used by GroundLayer and FogOfWarLayer),
`CyberlaneRingMesh.{h,cpp}` (a flat ring, arc or polygon as a procedural mesh with UV.x = angle 0..1 and UV.y =
radius 0..1: `FCyberlaneRingMesh::Make(Inner, Outer, Sides, StartAngle, EndAngle)`; used by MarkingsLayer,
ObjectivesLayer, PickupsLayer and by Figures for the ground ring).

Materials are text (`Build/make_materials.py`, one function per material, section 5.9).

## 4. The frame of the module
`ApplyFrame`: if `Frame.world` is set and its `revision` differs from the built one, destroy every actor the module
spawned and call each layer's `Build` in ascending `Order` with `Layout = Frame.world`; then call each layer's
`Frame` hook. A layer keeps its own actors (tagged `CyberlaneWorld`) and finds them again by tag; layers share no
state except through the subsystem.

## 5. Fixed behaviour, per file

### 5.1 `CyberlaneNight.{h,cpp}` and `EnvironmentLayer.cpp`
The look: a wet neon night; lamps and windows light their surroundings; reflections, haze, shadows; and from the
specification: what matters for play stays the clearest thing on the road. The numbers below are the proof
scene's (`Build/scenes/night.json`, four rounds of stills) and are the **starting point, not final**: light is a
free field (README). They are settled once figures stand in the picture.

| Number | Value |
|---|---|
| Moon | directional, direction in three.js axes (−0.5, −0.72, 0.38), 1.6 lux, colour (0.50, 0.64, 1.0), volumetric scattering 1 |
| Sky fill | sky light with the engine's grey cube (`/Engine/EngineResources/GrayLightTextureCube`), intensity 1.5, colour (0.10, 0.20, 0.55), lower hemisphere not black |
| Height fog | at height −2 m, density 0.03, height falloff 0.12, inscattering (0.02, 0.05, 0.12), volumetric on, scattering distribution 0.6, extinction scale 1, view distance 200 m, albedo (0.85, 0.9, 1.0) |
| Exposure | manual, bias −0.4, no physical camera exposure |
| Post | bloom 1.3 (threshold −1), vignette 0.4, film slope 0.88, toe 0.55, saturation 1.05, contrast 1.05, ambient occlusion 0.6 |
| Lumen | global illumination and reflections, scene lighting quality 2, scene detail 4, final gather 4, reflection quality 4, two reflection bounces; these four follow the setting `world.light` |
| Emissive | delivered emissive maps × 5 (`EmissiveStrength`), × `Placed::glow` |
| Console | `r.VolumetricFog.GridPixelSize 6`, `r.VolumetricFog.GridSizeZ 128`, `r.Lumen.Reflections.MaxRoughnessToTrace 0.6` |

Binding: the background behind everything is near black blue (0x06080d); no lightning; signs hum
slowly (0.95 ± 0.05 at 2.4 rad/s) and other self-lit parts (0.97 ± 0.03), never flicker; team colours (A 0xff4f9a,
B 0xd8f53a) never appear in scenery light.

### 5.2 `GroundLayer.cpp`
- Floor: one mesh per floor kind present (`view::FloorKind`), cells of the grid that are open and of that kind, at
  height 0. Deck: cells inside the map that are not open, at height 0.895 (`ROOF_Y`; a block is 1.0 high, walls are
  0.6 deep). Outside the map there is no ground: the lower city shows (gallery at −4.2, street at −12).
- The mask is the rules' grid (0.5 m); the edge is cut along `World::outlines` (the outline is simplified with
  tolerance 0.03 m and is what the wall pieces stand on), so that no step of the grid shows beside a curb.
- Surfaces per kind as `W/surfaces.ts:6-15` names them, delivered textures below `art/world/gen/` laid out in map
  metres: lane `road.webp`, base and alley `paving.webp`, trench `finishes/service-concrete.webp`, roof (the deck)
  `roof.webp`; repeating, anisotropy 4 (`surfaces.ts:17-18`). At the lowest quality the browser laid
  `finishes/pavement-grain.webp` on the lane instead (`surfaces.ts:14`). Wetness: material `M_WetGround` (5.9).
- Readability, fixed: the floor is 26 % darker at the outline and reaches full brightness 0.78 m inside
  (`W/kitShader.ts:215`); this stays, as a darkening by distance to the outline (a second UV channel carries the
  distance in metres, capped at 1).
- Test `Cyberlane.World.Ground`: for District, the area of the floor meshes equals open cells × 0.25 m² within
  0.5 %; no floor vertex outside the map.

### 5.3 `PlacedModelsLayer.cpp`
- One `UInstancedStaticMeshComponent` per content path (`CyberlaneAssets::ContentPath(Placed.model,
  TierFor(Placed.model))`), static mobility, shadows on.
- Transform by install rule. `Origin`: T(pos, height) · R(yaw) · S(scale). `Box`: the mesh's bounds are moved so
  that the centre of their bottom face is the origin, one uniform scale `min(box.width / size.x, box.depth /
  size.z, box.height / size.y)` (sizes in the model's own axes: x across, y up, z deep), then T · R. `Fill`: the
  same pivot, per-axis scale `box / size`. Bounds are the imported mesh's (`UStaticMesh::GetBoundingBox`, in the
  model's axes: Unreal X = model x, Unreal Y = model z, Unreal Z = model y).
- Wall pieces are welded at draw time, fixed (`G/worldView.ts:317`): `wall_2m` scale along its length × 1.18 if
  the planned scale is below 0.85 (× 1 below 0.22), else × 1.08; `wall_4m` × 1.03.
- `Placed::glow` and the night's emissive factor go on the component as the material parameter `EmissiveStrength`.
- `Placed::cutsAway` components carry the custom primitive data the CutawayLayer drives (5.7).
- Lamp housings (models of family `lantern`, and `street_lamp_neon`, `street_bollard_lamp`, `inset-beacon`) cast no
  shadow: their light sits inside them.
- The lanterns (family `lantern`: `world/gen/fixtures/quay-lantern`, delivered per tier, `W/streetLamps.ts:5-8`)
  and the exchange's guide beacons (family `guide`: `world/gen/fixtures/inset-beacon`, one file,
  `W/exchangeLights.ts:5-6`) are placed like every other model with install `Box`. What `W/installedFixture.ts`
  added in the browser (culling with a margin of 8 m for shadows and the mirror, a reduced copy for those passes)
  is the engine's.
- Test `Cyberlane.World.Placed`: the number of instances equals `World::placed.size()`; no `asset missing` line.
  Still: `base-a` (focus 11 / 52).

### 5.4 `MarkingsLayer.cpp` (all fixed: geometry, sizes, opacity)
Drawn as flat meshes 2 to 5 cm above the floor (never decals on walls), unlit-emissive only where said.
- **Core ring** (around each base's Core): groove at radius 5.45 (darkens the floor × 0.34 in a band of ± 0.36);
  outer ring at 5.65 (band 0.014 to 0.075) with a halo (± 0.22, × 0.08); inner ring 5.20; panel arc 4.72 (× 0.16);
  ring colour steel cyan (0.08, 0.32, 0.62); twelve team dashes at radius 5.42 where cos(12θ) exceeds 0.80 to 0.91,
  colour A (0.68, 0.14, 0.38), B (0.46, 0.66, 0.12), × 0.72; inner bezel × (0.84, 0.89, 0.96) out to 5.45–5.85.
  The ring stays below bloom.
- **Road paint**: shoulder line 0.18 wide at lane radius − 0.56, opacity 0.63, only runs of 1 m and more; centre
  dashes 1.15 × 0.105 every 4 m, opacity 0.56; every 16 m a chevron 0.82 × 0.52 (opacity 0.42) pointing to the
  lane's middle and a hazard block 0.82 × 0.26 (0.58), a two-digit station number of size 0.9 and "<LANE> TRANSIT"
  of size 0.25; service and drain labels 0.33, site labels 0.35, "A/B FRAME PORT" 0.38, spawn numbers 01–05 of
  size 0.52; exchange mark 4.65 s × 4.26 s, opacity 0.95, gold (#ffd34d). Letter advance 0.68 × size, space 0.44 ×
  size. Pigments are the delivered sheet `art/world/gen/enamel/paint.webp`.
- **The two sheets.** `paint.webp` (1536 × 1024) holds the motifs in cells of 512 px, three to a row, in the order
  shoulder, dash, hazard, chevron, station, exchange (`W/enamelPlan.ts:6`); a mark shows the inner 508 px of its
  cell (`W/markings.ts:28`), stretched to its width and depth, turned by its angle, at its opacity. Letters come
  from `art/world/gen/enamel/type.webp`: eight glyphs to a row, rows 96 px high in a sheet 512 px high, in the
  order A to Z, then 0 to 9 (`W/lettering.ts:20`, `W/enamelPlan.ts:7`); a glyph's quad is 0.68 × size wide and
  size high, centred on its advance (`lettering.ts:9-18`), at 0.015 m (`:19`), colour (0.47, 0.50, 0.50) with the
  sheet's alpha × the label's opacity (`:42`).
- **The exchange mark** is drawn apart from the other paint (`W/exchangePaint.ts`): its cell is the 508 px at
  (1026, 514) of `paint.webp` (`:28`), at 0.012 m (`:40`), alpha × 0.94 (`:35`). Its gold is lifted: mask =
  smoothstep(0.18, 0.48, (r + g) / 2 − 0.85 b), colour × mix(0.68, 1.38, mask) + (0.36, 0.28, 0.06) × mask
  (`:31-33`); in fog of war it keeps 0.62 × mask + 0.18 of its lit colour (`:34`), so that the wordmark does not
  switch off at the edge of sight.
- The browser painted all marks but the exchange into one texture of 16 px per metre under the wet floor
  (`W/markings.ts:8`); here `M_Ground` carries the baked markings (section 6) and this layer draws the rest.
- **Hexes** under Nodes and Gates: flat-top hexagon, R = 2.95 (Gate) or 2.55 (Node), outer inradius 0.987 R, pad
  hex 0.611 R, dark groove (0.014, 0.018, 0.030), team line at team colour × 0.46, alpha at most 0.62, clipped to
  walkable ground. Below bloom.
- **Camp pad** 6 × 6 m; **court surfaces** radius 6.7 (Wrecker), 4.8 (Relay), 4.36 (camps); **grates** 2.1 × 0.82
  and **manholes** of 1.05 m diameter with their delivered textures.
- Test `Cyberlane.World.Marks`: counts per `MarkKind` equal the layout's. Still: `core-a` (focus 23 / 75).

### 5.5 `LampsLayer.cpp`
- One light per `view::Lamp`, at `MapToWorld(pos, height + coneHeight)`; colour `rgb`. Lantern, neon, bollard:
  point light, source radius 0.1 m, attenuation radius 7 × `coneRadius`, intensity 300 cd × `power`, × 0.35 for
  cool lamps (blue above red), volumetric scattering 0.5 (lantern), 0.25 (neon), 0.4 (bollard). Rail lens and
  sign: no light of their own (their emissive surface lights through Lumen). Shop front: rect light 4.4 m wide.
- Shadows: lamps of `power` ≥ 0.6 cast shadows at the settings `world.light` high and ultra; none at low.
- Fixed colours (from the layout, listed so that a still can be checked): lantern amber 255/166/58 (86 %) or
  cool 44/174/255; neon lamp cool (0.18, 0.78, 1) one in three, else (1, 0.64, 0.2); bollard amber 255/168/52
  (13 in 20), cyan 38/206/255 (5 in 20), else 132/206/255; rail lens blue 58/192/255 one in four, else amber
  255/162/62.
- Intensities are a free field and start from the proof (lantern 234 cd, neon 72 cd, bollard 50 cd).

### 5.6 `BrushLayer.cpp`, `RainLayer.cpp`, `SteamLayer.cpp`, `TrafficLayer.cpp`
- **Brush**: per bed a soil plane at 0.017 m with a stone rim band 0.14–0.21 m, colour (0.068, 0.086, 0.118); the
  crowns as instances by model with `radius` and `height`. Density is the layout's by the setting `world.plants`
  (1.3, 1.85, 2.6 crowns per m²). Crowns follow the fog of war with blend 1 − exp(−dt / 0.28 s).
  How a crown is fitted (`W/plates/specimens.ts`): the model's pivot is the centre of the bottom of its bounds
  (`:46`); horizontal scale = `radius` / the largest horizontal distance of a vertex from that pivot, vertical scale
  = `height` / the model's height (`:49-60`); it stands at 0.02 m, turned by its yaw (`:61-62`). Wind: a vertex
  moves sideways by y² × 0.035 × sin(0.78 t + 0.51 x + 0.34 z), y its height in the model, (x, z) the crown's place
  (`:34-35`). Leaves are lifted by their own colour × (0.38, 0.43, 0.34) (`:40`), and the fog of war darkens crowns
  at 40 % of its strength (`:41`); the lift is a free field under Unreal's light.
- **Rain** (none at `world.weather` off): a box of 46 × 18 × 32 m wrapped around the camera's focus; 1,100 drops
  (high) or 480 (medium), 640 or 280 splashes; fall speed 15.5 m/s × 0.72–1.28, direction (0.15, −1, 0.04) in
  three.js axes; streaks 0.018–0.030 m wide and 0.95–1.65 m long, fading in from 0.35 to 2.2 m above the ground and
  out from 14.5 to 18 m; colour (0.56, 0.78, 1.0). Splashes: 2.6 to 3.6 landings per second per splash point, a
  spark for the first 30 % of its life, then a ring growing to 0.23 m, at 0.03 m. The counts may rise with the
  quality setting; speed, direction and sizes are fixed.
- **Steam**: per `view::Vent` 28 puffs (high) or 14, each living 6 to 9 s, rising 2.6 m, drifting with wind
  (0.95, 0.22) × age², alpha at most 0.26; warm (1, 0.76, 0.44) or cool (0.42, 0.82, 1). Built: 5.12.
  **Kitchen flues** (`W/plates/steam.ts`, at the highest quality only: `W/plates/scenery.ts:35`): above each flue
  of the buildings `bao` and `bao-corner` (`W/kitchenVents.ts`) one plume 1.3 m wide and 1.8 m high (`steam.ts:11`),
  colour (0.71, 0.61, 0.48), alpha at most 0.25 (`:42`); with h the height in the plume (0..1) and lengths in
  shares of its width: the centre line drifts by 0.1 h × sin(7.2 h − 1.3 t + phase) + 0.09 h (`:36`), the density
  across is exp(−(d / w)²) with w = 0.039 + 0.19 h (`:37-39`), fading in over the lowest 12 % and out from 22 % to
  the top (`:40`). Built as a narrow string of wisps of `M_Steam`
  (5.12); `view::Vent` carries no height and a flue sits on a roof (open, 5.12).
- **Traffic**: six lanes 2.6 to 8 m below the floor, speed 4.5 to 11 m/s; secondary, free in its look. Built: 5.12.
- Rain and steam are instanced meshes with material code (Fx.md 1).

### 5.7 `FogOfWarLayer.cpp` and `CutawayLayer.cpp`
- **Fog of war** (built): `Frame::fog` (1 m cells, eased by the logic at 7 per second) goes
  into the material's own texture `T_FogField` (256 x 256 bytes, the field in its top left corner) whenever
  `revision` changes; the post-process material `M_FogOfWar` (`Build/make_fog_of_war.py`, `remote.sh fog`,
  `/Game/FogOfWar`, both assets) on an unbound volume of the layer's own veils unseen ground and what stands on it,
  before depth of field and after the figures' drawn look. It is drawn from one second after the match screen began
  and rolls in over 0.6 s, never while the loading runs: drawn in the loading's frames it lost the graphics device in
  most packaged starts. The veil is the browser's
  form, `shade = mix(grey, colour, k) · tint + floor`, `result = mix(shade, colour, smoothstep(0.04, 0.96, seen))`;
  the browser's numbers (k 0.26, tint (0.39, 0.44, 0.56), floor (0.003, 0.005, 0.010)) read as a light shade on
  this game's lit streets, so it is a step deeper here (k 0.22, tint (0.30, 0.36, 0.50), floor (0.004, 0.007, 0.014))
  and a thin mist drifts through unseen streets below 3 m. `seen` is read through a cubic B-spline over the metre
  grid (four bilinear reads; the browser: one byte per cell, linear, `G/mapmesh.ts:19-22`), and a slow noise moves
  the boundary by a fraction of a cell along the edge only. Where the field is 1 the pixel is returned untouched.
  What stays a landmark keeps part of its colour: light sources by their brightness up to 85 % (the browser: signs
  45–92 %, self-lit parts 38–92 %), walls and roofs by their height up to 35 % at 9 m (the browser: building
  emission 72–96 %), the lower city and everything beyond the map's edge 90 %.
  **Closed ground is filled in.** The field knows only ground a unit can stand on; the browser left blocks and
  buildings unseen for ever and lit 1 m of wall beside seen ground. Here every closed cell takes the values of the
  nearest open cells along twelve rays (within 32 m, weighted by 1 / distance²): a house front lining a seen
  street is as clear as the street (what the team sees looks exactly as without the pass), one lining an unseen
  street lies in the fog with it, and the veil reads as one region with one edge. Closed ground no ray connects to
  a street counts as seen. `Cyberlane.FogOfWar` (console): 0 off, 1 on, 2 paints the field. A scene's
  `"fogOfWar": {"off": true}` leaves the pass out, `{"scalars": {...}, "colors": {...}}` sets the material's numbers.
  Cost at 3840 x 2560 on the RTX 5090, in the package: 0.12 to 0.13 ms on the card per frame, 0.2 ms on the game
  thread in frames whose field changed. `UCyberlaneWorldSubsystem::Seen(x, y)` reads the view's field on the CPU;
  above 0.5 is seen.
- **Cut-away**: up to 16 units (the frame's Operatives first, then the nearest others) open the foreground: a
  `Placed::cutsAway` component fades to alpha 0.04 inside an ellipse of 1.42 r × 1.54 r around the unit as seen
  from the camera, and a storefront within 3.8 m of a unit towards the camera does the same. The rings on the
  ground are drawn at 0.03 m and always win.

### 5.8 `ObjectivesLayer.cpp`, `PickupsLayer.cpp`, `StructureLightLayer.cpp` (fixed)
- **Relay**: capture circle from R − 0.13 to R (R = `Objective::captureRadius`) at 0.05 m, colour of the holder's
  team or 0xdcefff, strength 0.14 closed, 0.42 open, 0.6 held, dashed in 60 segments while locked; progress ring
  from R − 0.62 to R − 0.2 at 0.06 m filling clockwise from north in the capturing team's colour at 0.9, the rest
  at 0.1; on a capture a ring of 1.9 × the radius living 0.62 s with a column and a glow.
  (Built: the circle and the progress ring are drawn by the effects' `Shared/ObjectiveRings.cpp`, fx/shared.md;
  the capture's ring, column and glow by `Shared/StructureFx.cpp`.)
- **Wrecker**: leash ring at the leash radius (10 m by default), dashed in 90, red 0xff3b3b at 0.45 while it
  fights, else 0.16; the empty pit shows a ring 3.0–3.3 filling towards the return at 0.65; a taken mech carries a
  ring 1.65–1.95 in its team's colour at 0.85.
- **Camps**: octagon of radius 3.12 and 2.82, cool (0.32, 0.72, 1) with amber facets (1, 0.68, 0.24) while up;
  strength 0.3 up, 0.14 unknown, 0.07 cleared, filling towards the respawn.
- **Pickups**: model `pickup_<buff>` (bite, escort, overclock), glow in the buff's colour (BITE 0xff5a26, ESCORT
  0x22e3ff, OVERCLOCK 0x4d94ff); pops in over 0.28 s; hovers at 0.22 m + 0.085 · sin(2.7 t); spins at 1.15 rad/s;
  ring 0.84–0.95 in the buff's colour emptying with the time left (fill alpha 0.72, rest 0.12), dashed in 18 if it
  was dropped by an Operative. No blinking before it expires. Labels and countdowns are the interface's.
- **Structure light**: the two nearest standing, visible structures within 27 m of the camera's focus throw their
  team's colour: radius 1.80 (Core) or 0.95 (Node), strength 0.88, or 0.36 for a protected Core.

### 5.10 `SceneMeshesLayer.cpp`, `SceneLightsLayer.cpp` (exist; the scene file's world until the layout is native)
`SceneMeshesLayer` (order 10): the scene's `meshes` (`asset` = `/Game/World/<key>`, `matrix` = a three.js world
matrix) as one instanced static mesh component per asset; `materialScalars` on every material instance,
`assetMaterials.<key>.scalars` on one asset's; assets of `noShadowAssets` cast no shadow. The asset registry is
scanned only where packages are files (never in a cooked game). It logs `CYBERLANE meshes: <n> placements of <m>
assets, <k> assets missing`. `SceneLightsLayer` (order 20): the scene's `lights`: `kind` point (default), spot
(`dir`, `cone`, `innerCone`), rect (`width`, `height`) or directional (`dir`, `lux`); `pos` in three.js metres,
`color`, `candela`, `range`, `sourceRadius`, `shadows`, `volumetric`; `figuresOnly` puts a light on lighting
channel 1, which only bodies are on. Both go when `PlacedModelsLayer` and `LampsLayer` draw `Frame::world`.

### 5.11 `ShopInteriorsLayer.cpp`
The browser drew a room behind the ground-floor glazing of six shop fronts (not at the lowest detail,
`G/worldView.ts:179`): two painted layers per shop, the lit rear wall and what stands near the glass, sliding
against each other as the camera travels. The layer sets, on the instances of these six models, the material
parameters of `M_ShopInterior` (built by `Build/make_materials.py`).

| Model (`world/gen/streetkit/…`) | Pane in model metres: x from, x to, y from, y to | Depth m | Coat while loading |
|---|---|---|---|
| `hero_bao_front` | −2.70, 2.70, 0.16, 2.04 | 2.5 | #3a2210 |
| `hero_sirene_front` | −2.58, 2.18, 0.12, 2.08 | 2.6 | #3a2a14 |
| `hero_everrest_front` | −2.56, 2.60, 0.14, 2.12 | 2.5 | #3a2210 |
| `hero_opaline_front` | −2.44, 2.45, 0.14, 1.94 | 2.5 | #2c3238 |
| `hero_gloss_front` | −2.33, 2.35, 0.27, 1.80 | 2.5 | #3a2410 |
| `hero_longwave_front` | −2.46, 2.47, 0.20, 1.92 | 2.5 | #3a2410 |

(`W/shopInteriors.ts:18-23`.) Textures: `interior_<shop>_rear.webp` and `interior_<shop>_near.webp` beside the
models (`:15`).
- The pane is the front face inside the box (edges softened over 0.08 m, `W/kitShader.ts:338-343`).
- The view ray in the model's axes has its vertical part taken at a fifth (`:348`), so the steep camera meets the
  people from behind and not the floor. The rear layer is read where the ray has gone 0.8 × depth, the near layer
  at 0.24 × depth (`:351-352`); the rear is painted 1 / 0.78 as wide as the pane, the near 1 / 0.9 (`:354-355`).
- Light: rear × (0.45 + 0.75 × rear) × 1.25, darkened to 45 % in the 7 % of the width next to the side walls
  (`:359-362`); the near layer over it by its alpha, × 0.28 where dark up to × 1.9 where it is a lamp (`:363-364`);
  94 % of the pane is the room (`:366`). All of it × the placement's emissive strength.
- Free: glass reflection, how the room lights the pavement (Lumen). Not determinable from the code: whether the
  fronts as the generator delivers them now still have a flat pane at these boxes, and what a front without an
  entry gets (`hero_higgsfield_front`; a third picture `interior_<shop>_room.webp` lies beside each of the six
  pairs and no code of the browser client reads it). The first still
  decides whether this file is needed at all; until then it is the last of the layers to be written.

### 5.12 The street's life (exists)
What moves in the street without being part of the match. Built as Fx.md 1 decides: instanced quads, motion and
look in material code (`Build/make_street_life.py` writes `/Game/StreetLife/M_Steam`, `M_Grate`, `M_RainSplash`,
`M_Traffic`, `M_SignAura`; `remote.sh life`), no Niagara, nothing per frame on the CPU except the splashes' focus.
The places are the browser's: `Build/street_life.ts` runs the same layout code and `dump_scene.ts` writes them as
`"streetLife"` (`grates`, `manholes`, `vents`, `flues`, `auras`, `traffic`); on District 63 grates, 65 vents,
11 flues, 154 signs, 121 streaks. A look file tunes them with `"streetLifeLook"` (`steamPuffs` 28, `steamOpacity`
0.26, `steamGlow` 0.16, `steamLight` 8 cd, `splashes` 1400, `splashStrength` 1, `trafficStrength` 3, `auraStrength` 1).
- **Steam.** Every storm grate and the two vents in the mouth of District's central alley breathe 28 stratified
  wisps (14 per Bao kitchen flue): evenly spaced phases with a coprime slot permutation spread consecutive billows
  across the grate's slots without clumping. Each billow lives 8.1 to 9.5 s in a narrow speed band, rises smoothly
  2.6 m (alley vents 3.1 and 3.0 m, kitchen flues 1.8 m), widens from 0.16 to 0.64–0.88 m, and bends into a slow
  coherent night breeze `(0.95, 0.22)` shared across the vent (no per-card jitter and no velocity kink near the
  road); warm (1, 0.76, 0.44) or cool (0.42, 0.82, 1) by the browser's hash of its place. The wisps are lit by the
  street's lights through the translucency volume (a wisp beside a neon mast takes its colour) and by a soft drain
  light under each vent (8 cd, 3.8 m, source radius 55 cm, no shadow), which tints both the rising vapor and the
  wet road around the grate; `DepthFade` over 40 cm prevents hard seams against walls or the road.
  The billowing field uses three smooth octaves of gently curved waves driven strictly by bounded billow age in
  `[0, 1]` (never by rotating unbounded world time, so motion stays calm and time-invariant across long matches),
  with a smooth ~1.3 s fade-in, long airy dissolve, and feather-soft see-through edges.
- **Grates.** The cover lies where the browser laid it (2.1 x 0.82 m in the lanes' gutters every 14 m on
  alternating sides, 1.65 x 0.64 m in the alleys, three per base), projected flush onto the road as a deferred decal
  (`M_Grate`, `SortOrder = -1`, inheriting `M_Ground`'s rain-rippled wet normal) from `art/world/gen/grate.webp`,
  stripped of its blue cast and baked highlights, darkened with world-space grime, rust and wet roughness variation so
  it sits embedded in the wet asphalt as background street furniture.
- **Rain splashes.** The browser's numbers (2.6 to 3.6 landings per second per point, spark for the first 30 %,
  ring to 0.23 m, box 46 x 32 m around the focus, 3 cm above the road); 1,400 points instead of 640.
- **Traffic** and **sign auras**: the browser's lanes, speeds, colours and shapes; additive, secondary.
- Open: the hum of signs and windows (material code of the delivered models, which belongs to the look's
  materials); manholes; `view::Vent` lacks rise, colour, slot angle and the flues.

### 5.9 Materials built by `Build/make_materials.py`
`M_Ground` (exists, `Build/make_ground.py`, section 6) replaces `M_WetGround` on the ground. `M_WetGround` (was):
delivered texture in world space, puddles from a noise field (parameters `TileSize`,
`PuddleLevel`, `PuddleSharpness`, `RoughnessDamp` 0.28–0.42, `RoughnessPuddle` 0.03, `PuddleDarken` 0.55); grows the
edge darkening of 5.2. `M_Marking`: unlit-translucent or lit by parameter, colour, opacity, optional dash count
around a ring (`Dashes`, `DashDuty`), fill fraction (`Fill` 0..1 clockwise from north). `M_FogOfWar`: post-process
material of 5.7 (exists; built with its texture `T_FogField` by `Build/make_fog_of_war.py` below `/Game/FogOfWar`). `M_ShopInterior`: the room behind a pane (5.11; parameters `InteriorRear`, `InteriorNear`,
`InteriorBox`, `InteriorDepth`). `M_Rain`, `M_Steam` if section 7 decides for material code. Every parameter a design names is a
material parameter of that name.

## 6. The proof scene stays the first user
**Full-quality deliveries (2026-11-24).** The world's models are drawn in the generator's own delivery: where a
part has a file `<part>-ultra.glb` beside the one the layout names, `dump_scene.ts` takes it, else the best tier
there is. Since 2026-11-25 every building has one: the nine made with Tripo H3.1 had only a reduced `-high`
(5,000 to 14,000 triangles, 768 to 2048 px, which read as muddy houses at the match camera) and are drawn from
their masters, fetched again from the generator. The Hounds camps' scrap heap (`camp_scrap_heap`) also takes the generated
street-kit bin (`art/world/gen/streetkit/camp_scrap_heap-ultra.glb`, 304,837 triangles, 2048 px maps, fitted by
`dump_scene.ts` and backed by rusty drums and a steel boiler tank in `dress_scene.py`) in place of the 2,500-triangle stand-in. 141 files are imported (2 GB of GLB, 2.5 GB of content); a still
of the bottom lane holds about 2,200 placements of 81 assets and renders in 7 ms at 3440 x 1440. The scene of the
lane stills was dumped with the newest buildings (towers, Higgsfield's shop as a street front) and the newest
street kit and props, with their placement code.
The dump also writes what the first proof lacked: the deck is open where the browser cuts it (`openDrop`: the
opening south of the bottom lane, the drops beside the bases), `ground_lower` is the promenade and gallery at
-4.2 m, `ground_street` the lower street outside the map, and rigged models (the Holdfast structures) are listed
with their places for the Figures module. `Build/stage_scene.py` turns the dump into one still's scene: camera,
radius, staged figures, lights that reach only figures, look (`Build/scenes/lane-*.json`).

**The ground's edge.**
Until then the dump laid floor and deck as row strips of 0.25 m cells of the rules' grid: a staircase over every
slanted or curved kerb, deck plates over the walls' tops or short of them, and the empty background showing blue at
the walls' feet and at the deck's open ends. `Build/ground_cut.ts` now cuts every level along its true edge, as 5.2
asks: marching squares on a 12.5 cm grid (25 and 50 cm for the lower city), every crossing found by bisection of the
level's own test, the full cells of a row joined into strips that carry their neighbours' vertices (no T-junction).
The reference is the line the kerb walls stand on (`plan.loops`, the simplified contour): the floor reaches 0.45 m
behind it, under the walls' 0.6 m bodies, so no gap opens at their feet; the deck begins 5 cm behind it, above the
walls' bodies (0.85 m) and behind their fronts (2 to 7 cm in front of the line), as the browser's roof began
(`CLIP.roofMin`). At the openings and the map's edge the deck ends 5 cm inside the quay castings that stand there.
`ground_skirt` (delivered `finishes/service-concrete.webp`, UVs in metres) closes every edge that no higher level
covers, down to the next level below (deck to floor, deck to gallery at the openings and the map's edge, gallery to
lower street); `ground_under`, a plane of the night's background colour 0.6 m under the lower street, is what any
gap left would show. `import_world.py` imports the `ground_*` meshes anew at every run (the other models are kept).

`Build/dump_scene.ts` writes a scene file from the TypeScript layout; `LoadScene` builds it through the same layers
(`SceneMeshesLayer`, `SceneLightsLayer`, `EnvironmentLayer`). It is the oracle's other face: the placements it
writes are what `native/client/world` must reproduce, and its still (`Build/remote.sh shot`) is what the layers must
match when they are fed from the view instead. Checked on 2026-11-24 after the restructuring: the base scene
(1,351 placements of 81 models, 64 lights) builds through the layers and renders at 3428 × 1624 with a mean frame
time of 4.6 ms (218 frames per second; median 4.5, 95th percentile 5.9, 99th 7.0) on the build machine.

**The map from this tree alone.** `node Build/dump_scene.ts <dir> 120 125 24 400` runs in this tree and gives
4,869 placements, 220 lamps and 98 assets.

**Taking the world down.** `UCyberlaneWorldSubsystem::LoadScene` records every actor its layers spawn while it
builds; `Unload()` destroys them and forgets the scene and the walkable grid, and `LoadScene` on a standing world
unloads first. A layer therefore spawns its actors inside its `Build` call and keeps no actor it did not spawn
there (a layer that spawns later, in `ApplyFrame`, destroys its own actors when
`Frame::world` changes). Checked with two matches in one run and with a second map (`Game.md`, section 9).

**The match camera's look (fixed; keep it, change it only where something breaks).**
- `Build/make_ground.py` builds `M_Ground` (it replaces `M_WetGround` on all four ground meshes) from two maps that
  `Build/bake_ground_map.py` bakes from the map file at 17 texels per metre: the distance to the kerb (16 bit) and
  markings, team, wear and water (RGBA). On the walkable floor it lays out a street at the scale the camera shows:
  kerb stone, gutter, a paved border of the delivered paving, an edge line, an asphalt middle from the delivered road
  texture with its blue cast taken out, repair patches, seams, cast manhole lids (the delivered `manhole.webp`), a
  broken centre line along each lane, the structures' ranges and the bases' rings in the team's colour, water in the
  gutters with rain rings. The bases are plazas of stone laid in rings around the plaza's middle; the Core stands at
  the plaza's front since 2026-11-25 with its foot ring and range ring, and the home area behind it (healing, shop:
  `bases[].home` of the map) is painted in the team's colour as a bold ring, a broken ring inside it and 24 short
  spokes pointing in (`bake_ground_map.py`). `remote.sh ground` bakes,
  sends and builds.
- `Build/make_figure_materials.py` adds a rim term (Fresnel, exponent 5, `RimColour`, `RimStrength`, 0 by default)
  to the project's copies of the glTF parents, and builds `M_FxRing` (team ring with a soft dark disc under the
  figure). The staged figures set both from their team.
- Light (`Build/scenes/lane-look.json`, written by `Build/scenes/write_match_camera.py`): a dark neutral street
  that takes its colour from the lights; one coloured spot per shop front in the colour of its sign; the layout's
  own masts, bollards and lanterns (`Build/dump_scene.ts`, `LAMPS`); small lights in the kerb line; two
  lights that reach only figures. A staging file may add a neon mast (`lampLights`: a 1200 cd spot thrown onto
  the road, the pool of a layout mast); `Build/stage_scene.py` refuses added kit whose box meets a building, a
  front, a sign or other kit, and a lamp within 2.5 m of a layout lamp (the
  twelve masts once staged around base A and the four in the bottom lane stood in shops and planters); local exposure (highlights 0.72) so that lit fronts keep their detail; rain as
  short fine streaks that thin towards the camera (`M_Rain`).
- Frame times at 3440 x 1440 on the build machine: lane middle 7.7 ms (130 frames per second, 28 figures, 138
  lights), base 7.1 ms (142), Node 8.2 ms (121).

**Wear, wetness and the figures' drawn look.** The world's delivered materials carry a wear node (`Build/make_wear.py`), the ground a
film of rain and pools (`Build/make_ground.py`, `Wetness`), decals from delivered atlases are placed by rule
(`Build/dress_scene.py`, `Layers/SceneDecalsLayer.cpp`), figures and structures are redrawn by a post-process pass
(`Build/make_figure_toon.py`; a body marks itself through the material parameter `RimStrength`: 0.10 team A, 0.20
team B, 0.30 no team, 0.05 more for a structure). `Build/remote.sh assets` builds all of it, so a package has it.
Open: frame rates on a quiet machine (the played match carries 7,469 decals over the whole map), a still from a
package (the cooked game loads every part of the look; its first run lost the GPU on an overloaded
machine), the layout rules of `dress_scene.py` as files of `native/client/world` once that lays the map out.

## 7. Open in this design
- Rain, steam and the capture burst: Niagara systems built from scripts, or C++ with material code. The test and
  its result go into `Fx.md`; the two weather files follow from it.
- Texture streaming is on again (it had been switched off while the grey default material was diagnosed).
  Measured on the proof scene at 3428 × 1624: mean frame time 4.4 to 4.7 ms with streaming against 4.6 ms
  without, so no cost; the still differs from the non-streamed one by 2.3 to 2.8 of 255 per channel on average,
  where two runs of the same setting differ by 0.3, and a crop at full size shows no loss. A pool of 4,000 MB
  instead of the default 1,000 MB changed nothing. Not measured: the video memory it saves.
  On the whole map at 3840 x 2560 the models as first delivered needed up to 954 MB of the 1,000 MB pool and the nine
  master buildings lift that to 1,275 MB, so `world.textures` High and Ultra set a pool of 3,000 MB
  (`Settings/WorldTextures.cpp`).
- Tiers below `ultra` and what each quality setting changes belong to `Settings.md`; this design names the
  settings it reads (`world.detail`, `world.light`, `world.weather`, `world.plants`).
