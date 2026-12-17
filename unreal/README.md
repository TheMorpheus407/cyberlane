# Cyberlane in Unreal Engine

The Unreal client of Cyberlane: a C++ project for Unreal Engine 5.8 that draws and plays the game the rules core
and the client logic in `native/` run. Architecture: `docs/unreal/architecture.md`; packaging and delivery:
`docs/unreal/shipping.md`.

- `Cyberlane/`: the project. Seven modules under `Source/` (designs: `docs/unreal/modules/`): `CyberlaneSettings`
  (graphics and display settings), `CyberlaneWorld` (map, ground, lamps, night, weather, fog of war),
  `CyberlaneFigures` (Operatives, units, structures and their clips), `CyberlaneFx` (effects, one directory per
  figure), `CyberlaneAudio` (sound, music, voices), `CyberlaneUI` (HUD, shop, menus in Slate) and `CyberlaneGame`
  (match flow, loading, camera, input); `CyberlaneNative` is the include root of `native/`. Imported content,
  binaries, caches and the generated registries are not in git; the scripts rebuild them on the build machine.
- `Cyberlane/Build/remote.sh`: everything that is done with Unreal (build, repack and import models, materials,
  stills, played checks, tests, the native libraries). Run it without arguments for the list. Nothing opens a window.
- `Cyberlane/Build/ship/package.sh`: the whole way from a commit to a packaged game (`docs/unreal/shipping.md`).
- `Cyberlane/Build/make_registries.py`: generates the registries from the `CYBERLANE_REGISTER` lines of the tree.
- `Cyberlane/Build/dump_scene.ts`: writes a scene file from the TypeScript game's layout code.
- `Cyberlane/Build/scenes/night.json`: the look (environment, material parameters, console variables).

## The build machine
The editor and the game are built and run on the build machine: this machine itself (the default) or another one
that the scripts reach by ssh. Its name and paths come from the local, git-ignored file
`Cyberlane/Build/machines.env` (read by `Build/machines.sh`, which lists every variable): `CYBERLANE_BUILD_HOST`
(the ssh name, or `local`), `CYBERLANE_BUILD_ROOT` (the folder of project copies there, `<build root>` in the texts;
with `CYBERLANE_COPY=<name>` the scripts work in `<build root>/copies/<name>`) and `CYBERLANE_ENGINE_ROOT` (the
engine). It needs Linux, an installed build of Unreal Engine 5.8 (5.8.3 was used) with its bundled clang toolchain,
a graphics card with Vulkan (the editor and the game run with `-RenderOffscreen`), `rsync`, `bash` and a `python3`
with Pillow, numpy and pygltflib. The workstation that drives it needs `ssh`, `rsync`, Node.js and `python3` with
Pillow and numpy.

## From nothing to a still
    node unreal/Cyberlane/Build/dump_scene.ts tmp/unreal           # scene.json and models/ for the place at base A
    unreal/Cyberlane/Build/remote.sh build
    unreal/Cyberlane/Build/remote.sh models tmp/unreal/models
    unreal/Cyberlane/Build/remote.sh import
    unreal/Cyberlane/Build/remote.sh py make_materials.py
    unreal/Cyberlane/Build/remote.sh shot tmp/unreal/scene.json tmp/unreal/shot.png 3428 1624 30

## From nothing to a game that plays
    node unreal/Cyberlane/Build/dump_scene.ts tmp/unreal/map 120 75 24 400          # the whole of District from this tree
    unreal/Cyberlane/Build/remote.sh build
    unreal/Cyberlane/Build/remote.sh assets tmp/unreal/map/models                      # models, import, materials, ground, figures
    python3 unreal/Cyberlane/Build/stage_scene.py tmp/unreal/map/scene.json unreal/Cyberlane/Build/figures_catalogue.json \
        unreal/Cyberlane/Build/scenes/live.json tmp/unreal/map/live.json
    unreal/Cyberlane/Build/remote.sh test                                              # the automation tests
    unreal/Cyberlane/Build/remote.sh live tmp/unreal/map/live.json <replay> <dir> 62,504    # stills of a recorded match
    unreal/Cyberlane/Build/remote.sh play tmp/unreal/map/live.json <replay> <dir> unreal/Cyberlane/Build/checks/flow.input
    unreal/Cyberlane/Build/remote.sh server start 8787                                 # a match server for the real client
    unreal/Cyberlane/Build/remote.sh play tmp/unreal/map/live.json none <dir> unreal/Cyberlane/Build/checks/first-move.input -- -CyberlaneServer=ws://127.0.0.1:8787/ws

`<replay>` is a `.replay.jsonl` (`Build/stream_to_replay.py` makes one from a recorded stream of views).
`Build/checks/*.input` are scripts of inputs (the form is in `CyberlaneGame/Private/Input/
InputScript.h`); with `-CyberlaneLogIntents` every intent is logged with what the client would send. The game's
design, its switches and its checks: `docs/unreal/modules/Game.md`.

## The scene file
Read by `UCyberlaneWorldSubsystem::LoadScene` and the scene layers of CyberlaneWorld. Coordinates are three.js world space: metres, y up, x east, z south.

| Key | Meaning |
|---|---|
| `meshes` | `[{asset, matrix}]`: asset key (`/Game/World/<asset>`), column-major three.js world matrix (16 numbers). One instanced component per asset. |
| `lights` | `[{kind: point/spot/rect, pos, dir?, color, candela, range, sourceRadius?, cone?, shadows?, volumetric?}]` |
| `camera` | `{focusX, focusY, distance, aspect}`: the match camera's focus on the ground (map metres) and its distance |
| `map` | `{id, width, height, cell, cols, rows, walk}`: the rules' walkable grid as run lengths |
| `env` | moon (`moonDir`, `moonLux`, `moonColor`), sky fill (`skyIntensity`, `skyColor`), fog (`fogDensity`, `fogFalloff`, `fogHeight`, `fogColor`, `fogExtinction`, `fogAnisotropy`), `exposure`, `bloom`, `vignette`, Lumen qualities |
| `materialScalars`, `materialColors` | parameters set on every material (for example `EmissiveStrength`) |
| `assetMaterials` | `{asset: {scalars, colors}}`: parameters for one asset |
| `noShadowAssets` | assets that cast no shadow (lamp housings around their own light) |
| `console` | console commands run after the world is built |

Command line of the game: `-CyberlaneScene=<file>`, and for a still `-CyberlaneShot=<png> -CyberlaneWarmup=<seconds>`.
