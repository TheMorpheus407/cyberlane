# The Unreal modules: how they hang together and what one file must pass

Seven modules under `unreal/Cyberlane/Source/`, each with a design in this directory (`World.md`, `Figures.md`,
`Fx.md`, `UI.md`, `Audio.md`, `Settings.md`, `Game.md`). Where a
module's numbers fill more than its design, they are in sheets beside it (`fx/`, `ui/`, `audio/`, `settings/`). A design lists the module's
files, one per responsibility; for each file its purpose, its declarations, the fixed behaviour with its numbers
and timings, and the C++ file in `native/` it relies on.

| Module | Holds | Depends on |
|---|---|---|
| `CyberlaneSettings` | graphics settings on Unreal's scalability, chosen by hardware; the registry template | |
| `CyberlaneWorld` | the map from the laid-out world, ground, markings, lamps, the night, weather, fog of war, objectives | Settings |
| `CyberlaneFigures` | Operatives, units, structures: delivered model, skeleton, clips, sockets, attack timing | Settings, World |
| `CyberlaneFx` | effects: one runtime, one directory per figure, one file per ability | Settings, World, Figures |
| `CyberlaneAudio` | sound, music, voices, announcer | Settings |
| `CyberlaneUI` | HUD, shop, build orders, menus, loading screen in Slate | Settings |
| `CyberlaneGame` | match flow, loading, camera, input; owns the client and the order of a frame | all |
| `CyberlaneNative` | no code: the include root of `native/` (later its libraries) | |

## The one seam
Every module reads the game through `native/client/view/` and nothing else (`native/client/view/README.md`).
`UCyberlaneMatchSubsystem` (CyberlaneGame) owns the `cl::view::Client`; each frame it sends the collected
intents, advances the client and calls `ApplyFrame(const cl::view::Frame&)` on the subsystems of World,
Figures, Fx, Audio and UI, in that order. A module never keeps a pointer into a frame beyond the call.

Rules that follow:
- No module computes a fact of the game. If a file needs something the frame does not give, the field is added to
  the view (`native/client/view/`); the file does not derive it.
- Game values are the view's; what a module owns is how the thing looks, sounds and moves on the screen. Numbers in
  a design are binding where the design says "fixed" or "binding" (shapes, colours, timings, sizes, readability); light,
  material response, glow, particles, soft edges and the motion of secondary things may look better than the
  browser did.
- What Unreal has is used: Lumen, virtual shadow maps, Nanite, height fog, the animation system, sound classes and
  submixes, scalability groups. A design never asks for a hand-built replacement of one of these.

## Coordinates
`CyberlaneWorld/Public/CyberlaneCoords.h`. Map metres (x east, y south, height up) become Unreal centimetres with
`MapToWorld(x, y, height)` = (x·100, y·100, height·100). A model imported from glTF keeps its front (glTF +Z) along
Unreal +Y; a yaw of the view (front towards map (sin yaw, cos yaw)) is `YawToRotator(yaw)` = Unreal yaw −yaw.

## Self-registration
A thing that exists once per file registers itself in that file; no list is edited by hand.
```cpp
CYBERLANE_REGISTER(Figure, Halo) {
  Registry.Add(TEXT("halo"), FCyberlaneFigureEntry{ ... });
}
```
Kinds: `WorldLayer` (World), `Figure`, `Unit`, `Structure` (Figures), `Kit`, `Ability` (Fx), `Screen` (UI),
`SoundSet` (Audio), `Setting` (Settings). A kind is declared by `Public/Cyberlane<Kind>Registry.h` of its module
(entry type, registry type, accessor `Cyberlane<Kind>Registry()`). `Build/make_registries.py` finds every
`CYBERLANE_REGISTER(Kind, Name)` line and writes `Private/Generated/<Module>Registries.gen.cpp` (not committed),
which calls the registrants in the order of their names. `Build/remote.sh build` runs it before every build.

## Layout of a module's sources
```
Source/Cyberlane<Module>/
  Cyberlane<Module>.Build.cs
  Public/                     what other modules may include: the subsystem, the registry headers, shared types
  Private/<Area>/<File>.cpp   one responsibility per file; a header beside it only if another file of the module uses it
  Private/Generated/          registries (build result)
```
Names: types `FCyberlane…`, `UCyberlane…`, `ACyberlane…`; one log category per module (`LogCyberlane<Module>`).
Assets are never referenced by a path written twice: a model's content path is derived from its path below `art/`
by `CyberlaneAssets::ContentPath` (World), the same rule the import script uses.

## What a file rests on and what it must pass
A file rests on its entry of the design, the frozen headers it uses (the view, the module's `Public/`, the headers
named in the entry) and this file. It is its one `.cpp` (and the header named in its entry, if any).
It must pass: `Build/remote.sh build` with warnings as errors for the project's modules; `Build/make_registries.py
--check`; the automation tests named in its entry (`Build/remote.sh test <filter>`); for files that draw, the stills
named in its entry rendered by `Build/remote.sh shot`; the completeness check (every declaration of the entry is
defined, no placeholder, no "TODO"); agreement with its entry.

## What the toolchain enforces
- The toolchain fails on warnings by itself (clang with `-Werror`, so a `/*` inside a comment stops a build); the
  modules raise shadowed variables and undefined identifiers in `#if` to errors as well. Unsafe type casts are not
  errors: Unreal's vectors are double and half its setters take float, so every file would be casts.
- `Build/remote.sh test` runs the project's automation tests headless and fails when one fails or none matches, for
  example `Cyberlane.World.Coords` and `Cyberlane.Game.CameraRig` (pose, projection, zoom, clamping and glide of the
  match camera against the numbers of `camera.ts` and `cameraFocus.ts`).
- Adding a file changes no other file: a new layer is one `.cpp` with one `CYBERLANE_REGISTER` line; the registries
  are generated from it.

## Everything is text
No `.uasset` is made by hand. Models, skeletons, clips, textures and sounds are imported from the delivered files by
scripts (`Build/import_world.py` and its siblings); materials are built by script (`Build/make_materials.py`) or are
HLSL in the module's `Shaders/`; levels are spawned at start from the view. `Content/` is a build result.
