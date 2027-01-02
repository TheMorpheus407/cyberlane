# CyberlaneSettings: graphics on Unreal's scalability, chosen by hardware

Conventions: `README.md` of this directory. Reference: `C/` = `packages/client/src/`; the goal is
ordinary graphics settings in one menu, decided by the hardware at the first start. They were first built for the
browser in a variant of the client that is not in this tree (`Q/`, see `settings/sheet.md`). Tables of every
setting, the presets and the browser's probe: `settings/sheet.md`.

## 1. What the module is
The lowest Unreal module. It owns the **graphics** settings: what the player can choose, the choice made for him
at the first start from his hardware, and how a choice becomes engine state. It also holds the registry template
all modules register with (`CyberlaneRegistry.h`).

Everything else a player can set (camera, input, combat display, sound, keys) is the game's logic: it lives in
`native/client`, is stored by it, and reaches the interface as `view::Settings`. This module does not store or
show those; the interface's settings screen shows both lists.

**Fixed:** settings live in one ordinary menu; the hardware decides at the first start and never again against a
player's own choice; a player's choice is never overridden; four presets Low, Medium, High, Ultra, and `ultra`
means the models as Meshy delivered them; the frame rate must not fall below the browser client's on the same
machine. **Free:** which engine switches a preset sets, as long as each step down is visibly a reduction made
properly (in the browser even the reductions were badly made).

## 2. From the browser's twelve options to Unreal's groups
The browser had to build each option itself; here most are a scalability group of the engine. An option that has
no meaning in Unreal is dropped, not emulated.

| Browser option (`Q/`) | Here | Applied through |
|---|---|---|
| models: low, medium, high, ultra | `world.detail` | Nanite draws the delivered mesh at every level; the level caps the texture tier and the fallback meshes, and sets `r.Nanite.MaxPixelsPerEdge` (1 at ultra, 1.5, 2, 4) |
| textures: 1024, 2048, 4096, as delivered | `world.textures` | texture group LOD bias and the streaming pool size |
| shadows on/off | `world.shadows`: off, low, high, ultra | `sg.ShadowQuality`; lamp shadows by the World module's rule |
| reflections: off, low, high, ultra | `world.light`: low, medium, high, ultra | `sg.GlobalIlluminationQuality` and `sg.ReflectionQuality`: Lumen with hardware ray tracing at ultra, software Lumen at high, screen-space at medium, none at low |
| effects: low, medium, high | `fx.density` | the effect runtime's budget ceiling (0.6, 0.8, 1) and `sg.EffectsQuality` |
| (rain, steam, traffic were part of effects) | `world.weather`: off, light, full | the World module's counts: none; 480 drops, 280 splashes, 14 steam puffs per vent group; 1,100, 640, 28 |
| (brush density was part of the tier) | `world.plants`: off, on | the World module's crowns and trees: none (the beds stay); 2.6 crowns per m² |
| bloom on/off | `post.bloom`: off, on | post-process settings of the night |
| grade on/off | `post.grade`: off, on | post-process settings of the night |
| outlines on/off | dropped | the toon outline is not built |
| antialias: 0, 2, 4, 8 | `post.antialias`: off, TAA, TSR | `r.AntiAliasingMethod` |
| anisotropy | folded into `world.textures` | |
| renderScale | `display.scale`: 50 to 100 % | `r.ScreenPercentage` |
| frameLimit | `display.frameLimit` | `t.MaxFPS` |
| (browser fullscreen button) | `display.mode`: window, borderless, fullscreen; `display.resolution`; `display.vsync` | `UGameUserSettings` |

Titles, option labels, defaults, cost lines and when each applies: `settings/sheet.md`, section 4.5. Presets
(Low, Medium, High, Ultra) set the eleven settings of the picture and leave `display.frameLimit`, `display.mode`,
`display.resolution` and `display.vsync` as they are: `settings/sheet.md`, section 4.2.

## 3. The choice by hardware
The browser drew a test scene for 0.18 s and scored the frame rate (ultra from 250, high from 90, medium from 25
reference frames per second; software renderers low; mobile chips at most medium). Unreal has this built in:
`UGameUserSettings::RunHardwareBenchmark` gives a CPU and a GPU index, `ApplyHardwareBenchmarkResults` turns them
into scalability levels. Used as it is, with three rules on top:
1. It runs once, at the first start, behind the loading picture; the result is stored with `by = hardware`, the
   adapter's name and the indices.
2. It runs again only when the adapter changed **and** the stored choice was the hardware's. A choice the player
   made (`by = player`) is never replaced.
3. Ultra needs hardware ray tracing support; otherwise the best is High. How much video memory Ultra needs is
   not measured (the proof scene ran on an RTX 5090 with 32 GB); a memory floor is added with the measurements.

The thresholds from the engine's indices to the four presets are **not known yet**: they are set from
measurements on real machines (section 6), not guessed here.

## 4. Files
`Public/`: `CyberlaneRegistry.h` (exists), `CyberlaneSettingRegistry.h` (exists, grows by FCyberlaneOption,
ECyberlaneApply and seven members of FCyberlaneSettingEntry, with FName and FText from the engine's core header it
already includes:
`struct FCyberlaneOption { FName Value; FText Label; };`
`enum class ECyberlaneApply : uint8 { Now, NextMatch, Restart };`
`struct FCyberlaneSettingEntry { FName Category; FText Label; FText Cost; TArray<FCyberlaneOption> Options; FName Default; ECyberlaneApply When = ECyberlaneApply::Now; TFunction<void(int32 Level)> Apply; bool bNumber = false; };`
`Category` is `graphics` for every setting of this module; `Label` is the title of the row; `Cost` is the cost
line, empty for none; `Options` are the choices in the menu's order, a level is an index into them; `Default`
is the `Value` of the option in force before anything is chosen; `Apply` gets the level that comes into force;
`bNumber` makes the row a field to type a whole number into;
the two lines after the struct stay as they are), `CyberlaneSettingsSubsystem.h`
(new; declares ECyberlanePreset, ECyberlaneChosenBy, FCyberlaneHardware, FCyberlaneRendererStatus,
FOnCyberlaneSettingChanged and UCyberlaneSettingsSubsystem; it includes the setting registry's header for
FCyberlaneOption and ECyberlaneApply, `Subsystems/GameInstanceSubsystem.h` for FSubsystemCollectionBase, and its
own generated header; FName and FString are the engine's. Exactly:
`enum class ECyberlanePreset : uint8 { Low, Medium, High, Ultra, Custom };`
`enum class ECyberlaneChosenBy : uint8 { Unset, Hardware, Player };`
`struct FCyberlaneHardware { FString Adapter; float CpuIndex = 0.f; float GpuIndex = 0.f; bool bRayTracing = false; ECyberlaneChosenBy By = ECyberlaneChosenBy::Unset; };`
`struct FCyberlaneRendererStatus { FString Adapter; FString Driver; bool bSoftware = false; ECyberlanePreset Preset = ECyberlanePreset::High; bool bMeasured = false; float AverageMs = 0.f; float P95Ms = 0.f; };`
`DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCyberlaneSettingChanged, FName, int32);`
`UCLASS() class CYBERLANESETTINGS_API UCyberlaneSettingsSubsystem : public UGameInstanceSubsystem { GENERATED_BODY() public: virtual void Initialize(FSubsystemCollectionBase& Collection) override; int32 Level(FName Id) const; int32 Chosen(FName Id) const; TArray<FCyberlaneOption> Options(FName Id) const; void Choose(FName Id, int32 Level); void ChoosePreset(ECyberlanePreset Preset); ECyberlanePreset Preset() const; void BeginMatch(); TArray<FName> Waiting(ECyberlaneApply When) const; FCyberlaneHardware Hardware() const; FCyberlaneRendererStatus Status() const; void NoteFrame(double Seconds); static const TArray<FName>& MenuOrder(); FOnCyberlaneSettingChanged OnChanged; private: void Load(); void Save() const; void ChooseByHardware(); void Enforce(FName Id); static FName PresetValue(ECyberlanePreset Preset, FName Id); TMap<FName, FName> ChosenValue; TMap<FName, int32> InForce; FCyberlaneHardware Machine; TArray<float> FrameMs; float LastAverageMs = 0.f; float LastP95Ms = 0.f; bool bLastMeasured = false; };`
What each member does is `settings/sheet.md`, section 2.2; the delegate's parameters are the setting's id and the
level that came into force).

Most files of `Private/` define members of `UCyberlaneSettingsSubsystem` (named in their row), which the Public header
declares.

| File | Purpose | Reference |
|---|---|---|
| `Private/Settings/<Name>.cpp`: `WorldDetail`, `WorldTextures`, `WorldShadows`, `WorldLight`, `WorldWeather`, `WorldPlants`, `FxDensity`, `PostBloom`, `PostGrade`, `PostAntialias`, `DisplayScale`, `DisplayFrameLimit`, `DisplayMode`, `DisplayResolution`, `DisplayVsync` | one setting each: `CYBERLANE_REGISTER(Setting, <Name>)` adds its id with title, cost line, options, default, when it applies and what applying does (its row of `settings/sheet.md`, section 4.5) | `Q/game/render/graphicsOptions.ts`, `Q/game/render/graphicsText.ts`, `C/game/render/quality.ts` |
| `Private/EngineSwitches.cpp`, `Private/FramePacing.cpp` (with `EngineSwitches.h`) | the engine's side of the settings: its console variables and its own record; the frame limit out of the player's and the display's | |
| `Private/Presets.cpp` | the four presets as values of the eleven settings of the picture (`settings/sheet.md`, section 4.2); defines `ChoosePreset`, `Preset` and the private `PresetValue` | `Q/game/render/graphicsOptions.ts` |
| `Private/HardwareChoice.cpp` | the benchmark, the three rules, the thresholds; defines the private `ChooseByHardware` and `Hardware` | `Q/game/render/gpuProbe.ts`, `Q/game/render/graphicsChoice.ts`, `C/game/render/rendererInfo.ts` |
| `Private/Store.cpp` | reads and writes the choices (`GameUserSettings.ini`, section `Cyberlane`): value per setting, `By`, adapter, indices, the last frame-time figure, `StoreVersion`; one rule for the store of an earlier game (a `display.mode=borderless` without `StoreVersion` 2 was the old default and is no choice, settings/sheet.md section 2.1); defines the private `Load` and `Save` | `C/settings.ts` |
| `Private/CyberlaneSettingsSubsystem.cpp` | holds the chosen values and the levels in force, applies at start in registration order, applies a choice when it is due, tells listeners (`settings/sheet.md`, section 2.2); defines `Initialize`, `Level`, `Chosen`, `Options`, `Choose`, `BeginMatch`, `Waiting`, `MenuOrder`, `Enforce` | |
| `Private/RendererStatus.cpp` | what the graphics panel shows: adapter, driver, software or not, preset in force, the frame-time figure (`settings/sheet.md`, section 7: the last 240 frames, average and 95th percentile); defines `Status` and `NoteFrame` | `C/menu/graphicsPanel.ts:16-47`, `C/game/render/rendererInfo.ts:119-147` |

The other modules read levels by id (`world.detail`, `world.light`, `world.weather`, `world.plants`,
`post.grade`, `fx.density`) with `Level` and listen to `OnChanged`; CyberlaneGame calls `BeginMatch` when a match's loading
starts and `NoteFrame` once per drawn frame.

## 5. Checks
- Automation tests (`Cyberlane.Settings`): every registered setting has a default inside its options
  (`display.resolution`: inside `Options("display.resolution")`); each preset names a value for each of the eleven
  settings of the picture and none for `display.frameLimit`, `display.mode`, `display.resolution`, `display.vsync`; `Choose` marks the player's choice and survives a restart of the subsystem;
  the hardware rules (changed adapter with `by = hardware` re-measures, with `by = player` does not).
- Per preset: the proof scene's still and frame time on the build machine, and the same on the weakest machine
  available, in `docs/unreal/modules/settings/measurements.md`.

## 5a. The look's layers by level
The wear of the city and the figures' drawn look (`World.md`, section 6) are layers that
a level can drop. Measured on an RTX 5090 at 3840 x 2560 in the played District match, no layer costs more than
0.3 ms on the card (decals 0.2 ms and 62 draw calls, the figures' pass 0.1 ms, the key light's shadows 0.3 ms, the
wet film nothing measurable), so on that class of machine nothing is dropped. What a weaker card pays is not
measured (section 6); the order below is by what a player misses least.

| Layer | Switch it reads | Ultra | High | Medium | Low |
|---|---|---|---|---|---|
| Decals: leaks, grime, graffiti, posters on walls and roofs | scene `decals` (the layout's list) | all | all | walls of the lanes and quays only, no roofs | none |
| Decals on the ground: stains, cracks, base inlays | the same | all | all | all | base inlays only |
| Litter and stickers (the smallest decals) | the same | all | all | none | none |
| Clutter models behind the kerbs | scene `meshes` | all | all | all | none |
| Wear in the delivered materials | `Wear`, `Wet` (material parameters) | 1 | 1 | 1 | 1 (the shader is the same; it is not a saving) |
| Wet road: film, pools, ripples, rain rings | `Wetness`, `Streak` on the ground | 1, 0.34 | 1, 0.34 | 1, 0.34 | 1, 0 (follows `world.light`: without traced reflections the film is a sheen of the lamps only) |
| Figures' drawn look: bands, shade, ink, rim | `figureToon` (`off`, `CreaseStrength`, `RimPx`) | all | all | all | bands and ink, no crease lines (never off: it is how a figure reads) |
| The figures' key light casts their shadow on themselves | the key light's `shadows` | on | on | off | off |

These follow `world.detail` (decals, clutter) and `world.shadows` (the key light); no new setting is added to the
menu. Until `native/client/world` lays the map out, the layout's list is the staged scene's
(`Build/dress_scene.py` takes the layers as options of a staging file's `"dress"`: `walls`, `roofs`, `litter`,
`clutter`).

## 6. Open
- **No weak machine is on the bench.** The thresholds of section 3 and the proof that Low is playable on an
  integrated chip need one; until then the presets are set by the engine's own mapping and marked as unmeasured.
- Texture streaming is on (measured: no cost in frame time on the proof scene, `World.md`, section 7); what
  each `world.textures` level saves in video memory is not measured yet.
- The browser's URL overrides (`?quality=`, `?mute=` …) become command-line switches of the same names for tests
  only (`-CyberlaneSetting=<id>=<value>`, `settings/sheet.md`, section 9).
