# Shipping the Unreal game: from the tree to a game a player starts

The scripts are in `unreal/Cyberlane/Build/` (`remote.sh`, `shared_machine.sh`, `machines.sh`, `no_epic.sh`) and in
`unreal/Cyberlane/Build/ship/` (`package.sh`, `ship.sh`, `prove.sh`, `connect.sh`, the launcher, `package_windows.sh`
and `windows/`); their design is `port/design/port-ship.md`. Sections 1 to 7 are about the Linux game, section 8
about the Windows one.

Three roles appear below. One machine can play all of them:

- **the workstation**: the machine with the checkout, where the scripts are started. Nothing heavy runs on it
  except, at the end of a delivery, the delivered game itself for half a minute.
- **the build machine**: where the editor, the compilers, the cook and the first proof run. It is this machine
  (`local`, the default) or one reached with ssh.
- **the Windows machine**: where the Windows game is built, reached with ssh (section 8).

## 1. In one command
From any worktree whose `HEAD` should become the installed game, while nobody plays it:

    unreal/Cyberlane/Build/ship/ship.sh

It builds the committed tree on the build machine, brings the result to this machine, starts it once without a
window to prove that it draws here, and replaces the play directory (`CYBERLANE_PLAY`, default `~/Games/Cyberlane`)
as a whole; the delivery before it stays beside it as `<play>.prev/`. It refuses while the game runs. Uncommitted
files are never delivered: the build checks the commit out on its own.

| what | command |
|---|---|
| deliver `HEAD` | `ship.sh` |
| deliver another commit | `ship.sh --commit <rev>` |
| deliver again what the build machine built last | `ship.sh --deliver-only` |
| a delivery waited because the game was started meanwhile | `ship.sh --install` |
| deliver without starting the game on this machine | `ship.sh --no-prove-here` |
| build only, step by step | `package.sh [--commit <rev>] [tree dump assets native stage cook proof]` |
| look at what the launcher would start | `CYBERLANE_DRY=1 <play>/cyberlane` |

## 2. The way, step by step
`package.sh` runs these steps; each one's duration and exit code go to `<ship home>/logs/<run>/times.tsv`, its output
to `<step>.log` beside it (`<ship home>` is `CYBERLANE_SHIP_HOME`, default `~/.cache/cyberlane-ship`).

| step | where | what |
|---|---|---|
| `tree` | workstation | the commit in `<ship home>/tree` (a detached git worktree of its own), the branches of `--with` merged in, the bridges applied (section 5), `npm ci` of the commit's lock file from npm's cache |
| `dump` | workstation (Node, seconds) | `Build/dump_scene.ts`: the whole of District as the TypeScript layout code places it, and links to the delivered models |
| `assets` | build machine | in the delivery's own project copy `<build root>/copies/ship`, which imports everything itself: build the editor target, repack the models, import the world, materials, ground, decals, the rigged figures with every clip checked, effects, interface pictures, sounds (`remote.sh assets`) |
| `native` | build machine | `native/` with its own flags (`native/cmake/flags.txt`) through the engine's clang 20 and libc++ (`ship/ue-clang.cmake`), so that Unreal can link it; the base tests run against that build; the C++ match server |
| `stage` | workstation | one scene file per staging file of `Build/scenes` (`Build/stage_scene.py`) |
| `cook` | build machine | the editor and game targets (`Build.sh -waitmutex`), then `BuildCookRun`: cook, stage, pack into IoStore, archive to `<copy>/package/Linux`; the match server goes to `<copy>/package/Server`, a recorded match (`CYBERLANE_SHIP_REPLAY`) to `<copy>/package/Replays` |
| `proof` | build machine | the archive started once without a window at 3840 x 2560 (`prove.sh`): it must write a still of the default scene and end, the still must not be black or of one colour (`still_check.py`), and the log must name no missing asset |

`ship.sh` then fetches the archive into `<play>.next/` (unchanged files are hard links to the current delivery), adds
the scenes, the launcher, `LIESMICH.txt`, `ship.json` (what was built from what, when, how long it took) and an icon
cut from the proof's still, proves the delivery on this machine (`prove.sh`, then `connect.sh`: the launcher's own
server, the game from the menu into a match, one click, the own Operative walks), swaps the directories under the
lock and writes the menu entry `~/.local/share/applications/cyberlane.desktop`.

### Where logs and proofs end up

| what | where |
|---|---|
| every step's output and the run's times | `<ship home>/logs/<run>/<step>.log`, `times.tsv` |
| the build machine's proof (still, game log) | `<ship home>/proof-build/`; in the delivery `proof/build-machine.jpg` |
| this machine's proof | `<ship home>/proof-here/`; in the delivery `proof/workstation.jpg`, `proof/workstation.log` |
| the connected match of this machine | `<ship home>/connect-here/`, `connect-here.txt`; in the delivery `proof/connected.jpg`, `proof/connected.txt` |
| what the delivery is | `<play>/ship.json`: `built_from`, `delivered`, `protocol`, `scene`, `config`, the seconds per step, `proof_here` |
| on the build machine | `<copy>/logs/`: one log per step, the editor's own log per editor step (`<step>-editor.log`), every failed try beside it |

### Measured
On a build machine with 24 threads and an RTX 5090, while other work used it (load 4 to 8):

| step | first package (empty copy) | a later package | with new models and a recorded match |
|---|---|---|---|
| tree | 14 s (checkout of 9,156 files) | 7 s | 6 s |
| dump | 4 s | 14 s | 3 s |
| assets | 200 s (100 models, 2.7 GB of content, 21 figures) | 119 s (with ground and figure materials) | 102 s |
| native | 7 s | 2 s | 29 s (new headers) |
| stage | under 1 s | 1 s | 1 s |
| cook | 92 s | 19 s | 26 s (with the replay made from a 251 MB stream) |
| proof on the build machine | 19 s | 19 s | 20 s |
| **package** | **about 5 min 40 s** | **181 s** | **187 s** |
| fetch to the workstation | 18 s (2.0 GB) | 6 s | 6 s |
| proof on the workstation | 29 s (the game ran 28 s) | 27 s | 24 s |
| **`ship.sh` in all** | | **3 min 34 s** | **3 min 37 s** |

Assets and cook depend on what changed: an imported model is skipped when it is already there, the cook takes only
changed packages, and the game target is relinked only when code changed. The tree has grown since these numbers
were taken (more assets, the sounds, the interface), so today's times are longer; the proportions hold.

Size: the archive was **2.1 GB** (`Cyberlane/` 1.8 GB, of it 1.5 GB of cooked content in one IoStore container;
`Engine/` 315 MB), built without debug files. The delivery and the one before it took 3.8 GB (unchanged files are
shared as hard links; the content container changes with every cook). The cook took its shaders from the Zen cache
that the editors of a build machine share: 10,914 shaders of the editor's and 2,935 of the game's library. On a
machine whose cache is empty the first cook compiles them and takes longer; this was not measured.

### What a package leaves out
- **The engine's Vulkan debug layers** (`libVkLayer_*`, `VkLayer_*.json`, 271 MB on Linux). They load only with
  `-vulkandebug` or `r.Vulkan.EnableValidation`. The Vulkan loader beside them stays. For a start with the layers set
  `VK_LAYER_PATH`, which the game only adds to, to the engine's `Engine/Binaries/ThirdParty/Vulkan/Linux`.
- **The neural denoiser of the path tracer** (`NNEDenoiser` with the ONNX runtime), which the engine switches on for
  every project: the game never draws with the path tracer. `Cyberlane.uproject` switches it off.
- **The lists of staged files** (`Manifest_*Files_*.txt`): nothing reads them on a PC, and the times in them change
  with every build.

The content container is packed with Oodle Kraken at level 7 (`DefaultGame.ini`), the engine's own level for a
distribution; its default for a Development build is 4. Measured on one cook: 1,887 MB instead of 1,977 MB, 99 s instead
of 8 s to pack, and 2.5 s instead of 2.2 s of processor time to unpack all of it in one thread.

Together these took the game folder of the Linux package from 2,753 MB to 2,242 MB.

## 3. The machines, and what the game needs of them

### `machines.env`
Which machine builds and where its folders are is local knowledge and not part of the repository.
`Build/machines.sh` (sourced by every script) reads it from the first of these files that exists: `$CYBERLANE_MACHINES`,
`unreal/Cyberlane/Build/machines.env` (ignored by git), `~/.config/cyberlane/machines.env`. The committed
`Build/machines.env.example` is the template: copy it, fill it in. Lines are `KEY=value`; a variable set in the
environment wins over the file. Without any file everything runs on this machine with the defaults.

| variable | meaning | default |
|---|---|---|
| `CYBERLANE_BUILD_HOST` | ssh name of the build machine, or `local` | `local` |
| `CYBERLANE_BUILD_ROOT` | folder of the project copies there, absolute or below the home folder | `cyberlane-build` |
| `CYBERLANE_ENGINE_ROOT` | Unreal Engine 5.8 there (the folder that holds `Engine/`) | `<build root>/UnrealEngine/5.8.3` |
| `CYBERLANE_BUILD_PYTHON` | a Python there with Pillow, numpy and pygltflib | `python3` |
| `CYBERLANE_PLAY` | where `ship.sh` installs the game on this machine | `~/Games/Cyberlane` |
| `CYBERLANE_SHIP_HOME` | where a delivery keeps its checkout, scene dump, logs and proofs | `~/.cache/cyberlane-ship` |
| `CYBERLANE_TS_PLAY` | a checkout of the browser game whose match server can stand in (`CYBERLANE_SERVER=typescript`) | `~/Games/cyberlane-typescript` |
| `CYBERLANE_FHS` | the FHS environment a NixOS machine starts the game in | none: `steam-run` |
| `CYBERLANE_PROVE_PYTHON` | a Python with Pillow for `still_check.py`, when the system's has none | `python3` |
| `CYBERLANE_WIN_HOST` | ssh name of the Windows machine (section 8) | none; `package_windows.sh` and `checks/lan/windows.sh` require it |

A remote build machine is reached with `ssh -o BatchMode=yes` and `rsync`: a key that needs no typing, and the same
user's home folder for relative paths.

### What a build machine needs
- **Linux, x86-64**, with **Unreal Engine 5.8** at `CYBERLANE_ENGINE_ROOT`: built from source, or Epic's installed
  build for Linux. The copies were built with 5.8.3. The engine is shared by all project copies and never changed
  by the scripts (but for `no_epic.sh`, below).
- **A graphics card with Vulkan** that passes Unreal's shader model 6 profile, with ray tracing for Lumen: the
  proof, the stills (`remote.sh shot`, `live`, `play`) and the editor steps outside a delivery draw on it, all
  offscreen (`-RenderOffscreen`, no window, no display needed). The scripts read the card's free memory with
  `nvidia-smi`; without it they take the card for full and start after the waiting limit.
- **Tools**: bash, rsync, git, CMake, Ninja, `flock`, Python 3 with Pillow, numpy and pygltflib
  (`CYBERLANE_BUILD_PYTHON`; the model repack), Blender only for `clips.sh reference`. `native/`, with the C++ match
  server that `remote.sh server` starts for checks, is compiled by the engine's own clang.
- **Disk**: the engine, and per project copy the imported content (2.7 GB at the first package), the build's
  intermediate files and the package (2.1 GB).

The workstation needs bash, git, rsync, ssh, Node 22.18 or newer with npm (the scene dump), Python 3 with Pillow,
and, to prove a delivery, what a playing machine needs (section 6).

### Project copies
`remote.sh` works in a project copy on the build machine. Without `CYBERLANE_COPY` that is the main copy,
`<build root>/Cyberlane` (with `<build root>/logs`, `models`, `native`). `CYBERLANE_COPY=<name>` works in
`<build root>/copies/<name>/` with its own project directory, build, logs and models, so that several lines of work
do not build into each other. A new named copy links the main copy's imported world (`Content/World`,
`Content/Materials`), read-only by convention: it imports its own assets below another content path and leaves
`import` and `py make_materials.py` to the main copy. A copy that imports everything itself (a delivery's `ship`
copy) makes those two folders before its first sync. `remote.sh sync` sends the compiled trees (`Cyberlane/` without
content, `native/`) by content and without the sender's file times, so a source that changed is always newer than the
objects in the copy; with the times kept, a source that arrived older than an earlier build's objects was not
compiled again and the game mixed old and new code.

`remote.sh` with no argument lists its commands: `sync`, `build`, the asset steps (`models`, `import`, `figures`,
`ground`, `decals`, `life`, `fog`, `fx`, `ui`, `audio`, `assets` for all of them), `native`, `shot`, `live`, `play`,
`server`, `test`, `mcp`, `run`. A recorded oracle stream that lies on the build machine is named `remote:<path>`.

### Nothing goes to Epic
`Build/no_epic.sh <engine root>`, run once on the build machine, switches the editor's usage data and its unattended
crash reports off: it sets `bSendUsageData=False` and `bSendUnattendedBugReports=False` in the engine's
`Engine/Config/BaseEditorSettings.ini` (the original is kept beside it as `.before-no-epic`) and in the user's
`~/.config/Epic/UnrealEngine/5.8/Saved/Config/LinuxEditor/EditorSettings.ini`, and lists the crash report clients the
engine has. It can be run again at any time. On Windows `build.ps1` sets the same two switches before every step
that starts the engine. Without it a headless editor that crashes sends its report by itself.

### What the package needs on the machine that plays
- **Shared libraries in the usual places.** NixOS has none; there the game runs inside an FHS environment: the one
  `CYBERLANE_FHS` names (for example the one the machine's engine setup uses: Vulkan loader, X11 and Wayland
  libraries, ALSA, PulseAudio, PipeWire), else the system's `steam-run`.
- **Vulkan with shader model 6 and ray tracing.** The project targets `SF_VULKAN_SM6` only; Lumen runs on hardware ray
  tracing.
- **The real pixels of the main screen.** Under Wayland Unreal 5.8 creates its window without high pixel density: on
  a 3840 x 2560 screen scaled by 200 % it would draw 1920 x 1280, scaled up by the compositor, and Wayland does not
  let it choose a screen. Under XWayland a desktop that lets X11 programs scale themselves (KDE does) shows the game
  the real pixels, and the window can be placed on the X11 primary screen. The launcher therefore starts the game
  with `-sdlvideodriver=x11` in full screen at exactly the size of the primary screen, placed at its position, as
  `xrandr --listmonitors` reports them at that moment (`-Res=<w>x<h>f -ForceRes -WinX=<x> -WinY=<y>
  -NoLoadingScreen`; without the engine's movie player, which the game does not use, the window opens with the
  engine's start and not early and black, so the window manager shows its title bar for 0.3 to 1.5 s in place of
  about 4 s). On Linux Unreal 5.8 draws both of its full-screen modes as a full-screen window of the desktop's size
  (SDL's desktop full screen; the screen's mode never changes), but only the full-screen start (`f`) asks the window
  manager after the window is mapped; the windowed full-screen start (`wf`) asks before, and KWin then maximizes
  the new window with its title bar. A player who chose "Windowed" in the Graphics tile gets no screen arguments and
  the game places its window; "Borderless" starts like full screen, which on Linux it is.
- **Compiled shaders.** The first start on a machine compiles every pipeline in the driver: 25 to 28 frames per second
  with stalls up to 400 ms were measured, against 100 to 109 once they are cached. A driver's shared cache can be
  full and evict, so the launcher and the proof use a cache of the game's own, `~/.cache/cyberlane/shaders`, and
  every delivery's proof on this machine fills it before a player starts.
- **Graphics settings by hardware**: the game chooses its quality level by the hardware at its first start and keeps
  the player's choices (`docs/unreal/modules/Settings.md`); the launcher sets nothing.

## 4. What the player starts
The menu entry **Cyberlane**, or `<play>/cyberlane` (template: `Build/ship/launcher/cyberlane`). The launcher:
1. takes the play directory's lock shared (a delivery cannot replace the game under it) and refuses a second start;
2. starts the match server on the first free port from 8787, bound to 127.0.0.1: the C++ server delivered in
   `Server/cyberlane-server` (the line `SERVER=native` at the top of the launcher); bots fill a match on the server.
   `CYBERLANE_SERVER=typescript` starts the browser game's server from a checkout of it instead (`CYBERLANE_TS_PLAY`;
   the wire format is the same), `CYBERLANE_SERVER=none` starts none;
3. links the game's settings and keys into the user's data directory (`~/.local/share/cyberlane`), so that they
   outlive a delivery;
4. starts the game full screen on the main screen with `-CyberlaneScene=<Scenes/<scene>.json>`,
   `-CyberlaneServer=ws://127.0.0.1:<port>/ws`, the interface's scale read from the desktop
   (`CYBERLANE_UI_SCALE` overrides it) and, when the delivery carries a recorded match,
   `-CyberlaneReplay=<Replays/default.replay.jsonl>`;
5. starts the game once more when the driver took the graphics device away; when the game ends, stops the server
   (its whole process group) and frees the lock; when the launcher itself is stopped, it ends the game too. A start
   that fails shows a desktop notification naming the log.

### A game in the local network, and the ports it needs
The launcher also hands the game `-CyberlaneLanServer=<Server/cyberlane-server>` and
`-CyberlaneLanLog=<state directory>` (`docs/unreal/modules/Game.md`, 7.1). When the player hosts ("Host a game"),
the game starts that program a second time itself (`--lan`: every interface, **TCP 8777**, announced on **UDP 8777**)
and ends it when the host leaves; it runs inside the game's FHS environment and ends with the game in any case
(`--exit-with-parent`). The launcher's own server, for matches against bots, stays on 127.0.0.1.

| who | needs open, inbound | for |
|---|---|---|
| the host | TCP 8777 | the guests' connections to the hosted match server |
| a guest who wants to see games in its list | UDP 8777 | the announcements of hosted games; without it a join by the typed address still works |

`CYBERLANE_LAN_PORT=<n>` before the start chooses another port for both (every player of a game needs the same one;
a guest can also type it behind the host's address). The launcher touches no system configuration: the firewall
lines a player adds on Linux are in the delivered `LIESMICH.txt`; on Windows the installation writes the rules
(section 8). `Build/checks/lan/run.sh` drives a hosted game between two Linux deliveries without a window,
`checks/lan/windows.sh` between the Windows machine and a Linux one.

### Logs
`~/.local/state/cyberlane/launcher.log` and `server.log` (matches in `matches/`), the hosted server's
`lan-server.log` and `lan-matches/` beside them, and the game's own `<play>/Game/Cyberlane/Saved/Logs/Cyberlane.log`.

## 5. Delivering again
`ship.sh` is safe to run whenever nobody is playing:
- It refuses at once while the game runs (the lock is held). If the game is started during a delivery, the swap is
  not done: the delivery waits in `<play>.next/` and `ship.sh --install` puts it in place later.
- A delivery whose proof fails on the build machine or here is never installed; the one before stays.
- The proof here starts the game for 25 to 30 seconds on the graphics card without a window. It is skipped (and the
  build machine's proof alone gates) while OBS is open on this machine, so that nothing heavy starts during a
  recording; `ship.json` says so (`proof_here`).
- One delivery at a time: the checkout and the copy on the build machine are shared, `package.sh` holds a lock. The
  copy names the package build that uses it (`package.owner`), so a second build naming the same copy from another
  ship home refuses.
- Only the delivery's own copy on the build machine is built in; the main copy and other named copies are not
  touched.
- `package.sh` and `ship.sh` are each one function that bash reads whole before running it, so editing them while a
  delivery runs does not disturb it.

**Bridges** (each is listed in `ship.json`'s `built_from`):
- `--with <branch>` (or `CYBERLANE_SHIP_WITH`, empty by default) merges a branch into the delivery's checkout before
  anything is built, for the time something a delivery needs lives on a branch the tree has not merged yet.
  `<branch>:theirs` lets the branch's side win where both changed the same lines. A merge that conflicts fails the
  step `tree`.
- A `*.patch` in `Build/ship/bridge/` is applied to the delivery's checkout only, never committed. One that no
  longer applies because the tree has the fix is reported as retired; one that applies neither way is reported and
  left out. None is in force.
- `package.sh` checks that the tree's `DefaultGame.ini` cooks `/Game/World`: the game loads its world by path, and a
  package cooked without it starts and draws figures but no world.

### The build machine is shared
A build machine may be used by several project copies at once. Editors, games and compilers then fill its graphics
card and its memory, and whatever starts while either is full dies on the way: a fatal `Out of memory on Vulkan` in
`VulkanMemory.cpp` (`AllocateBufferMemory` in the render thread), `Cannot create a Vulkan device`, signal 11 of the
trace's own thread at start-up, or the kernel's OOM killer. A delivery then fails in `assets`, each time at another
step, with no fault in a script or an asset. Two things made it worse: steps that judged themselves by the copy's
shared `Saved/Logs/Cyberlane.log` (a step passed although its editor had crashed, because the log had lines; a crash
before the log was written showed the previous step's lines), and a `/tmp` held in memory that stale files filled.

So every step that starts an editor, a compiler or the game on the build machine waits for room and tries again by
itself when the machine kills it, and fails at once when its own script or code is wrong:

| step | waits for | tries | counted as the script's fault (no retry) |
|---|---|---|---|
| editor steps of `remote.sh` (import, figures, ground, decals, life, fx, ui, audio, `py`) | in a delivery 8 GB of memory + free swap and no card (`-nullrhi`); elsewhere also 6 GB of card | 6 | `CYBERLANE_STEP_FAILED` (an exception in the script, `run_step.py`) |
| `remote.sh build`, the two targets of `cook` | memory between tries | 3 | an error in a source file |
| native's builds | memory between tries | 3 | the third failure |
| the cook (`BuildCookRun`) | 12 GB of memory | 3 | the third failure |
| the proof on the build machine (`prove.sh`) | 12 GB of card, 8 GB of memory | 4 starts | a start that ended by itself without a good still |

`Build/shared_machine.sh` does it (it runs on the build machine; `room`, `editor`, `blame`): one editor at a time in
a copy (`logs/editor.lock`), the editor's log of its own (`logs/<step>-editor.log`, every failed try's beside it as
`<step>-try<n>-editor.log`), success only on exit 0 and `CYBERLANE_STEP_OK`, at most 20 minutes of waiting for room
before it starts anyway, 45 minutes per try, no core files. Editors start with `-trace=off -notraceserver
-notracethreading`: the trace's thread crashed editor starts while the trace server was forked and while the
console output device was made, and nothing here uses Unreal Insights. A delivery's editor steps start without a
graphics device (`CYBERLANE_EDITOR_NULLRHI=1`, set by `package.sh`): none of the asset scripts draws, the saved
assets are the same but for the editor-only thumbnail the card's editor renders into each (about 5 KB, never
cooked), and the shaders are compiled by the cook. Elsewhere the editor keeps the card (`remote.sh fx` reads the
material's shader errors from it) and falls back to `-nullrhi` after a try the card killed. Both targets of the cook
are built with `-waitmutex`, because the engine is shared and `BuildCookRun`'s own build gives up at once when
another copy's UnrealBuildTool holds the engine's mutex. The knobs are in the head of `shared_machine.sh`.

## 6. What the game needs on another machine
- **Linux, x86-64**, glibc 2.28 or newer (Unreal's toolchain builds against Rocky Linux 8), and a Vulkan 1.3 driver
  that passes Unreal's shader model 6 profile (`VP_UE_Vulkan_SM6`): the project targets `SF_VULKAN_SM6` only, with no
  shader model 5 fallback, so a card without it does not start the game. Ray tracing is checked at run time
  (`VP_UE_Vulkan_SM6_RT`); without it Lumen would have to trace in software, which was not tried. About 2.1 GB of
  disk; 5.1 GB of video memory at the peak at 3840 x 2560 in the proof scene (texture streaming on).
- On NixOS: an FHS environment (`steam-run`, or one built with `buildFHSEnv` and named in `CYBERLANE_FHS`). On other
  distributions nothing beyond the graphics driver; the archive carries Unreal's runtime and SDL 3.
- The match server is delivered with the game (`Server/cyberlane-server`) and needs nothing.
- For a game in the local network: the ports of section 4.
- **Windows** is built on a Windows machine (Unreal cannot package for Windows from Linux): section 8.

## 7. What the proofs cover, and what needs a person
Proved by machine in every delivery, each with its log (section 2):
1. **From the tree to a package, by one command:** the commit checked out, dumped, imported, built, cooked and
   packed into an archive that runs without engine and editor.
2. **`native/` with its own flags in the engine's toolchain:** `native/` configures with `ue-clang.cmake` (clang 20,
   the engine's libc++), the libraries the game links build under `flags.txt` with `-Werror`, and the base tests
   pass against that build.
3. **The package starts and draws, without a window, and ends by itself,** on the build machine and on the
   workstation, at 3840 x 2560 or the main screen's size. Measured on an RTX 5090: a still scene with the world,
   figures, lights, rain and team rings at 99.7 frames per second on average (18.9 ms at the 99th percentile), the
   whole map with a recorded match at 94.2 on average (15.0 ms at the 99th percentile, at most 19.7 ms).
4. **The check catches a broken package:** a package that started and drew figures but no world (85 assets missing,
   the cooked registry emptied by a forced rescan) was failed by `still_check.py`.
5. **The connected match** (`connect.sh`): the launcher's server, the game from the menu through loading into a
   match, the real client, and the own Operative at another place three seconds after a right click.
6. **Delivering:** `ship.sh` builds, fetches, proves and swaps the directories, keeps the previous delivery and
   writes the menu entry; it refuses at once while the lock is held, and a delivery whose swap finds the game
   started meanwhile stays in `.next`.

Proved once by machine, on an invisible X server (Xvfb): with the launcher's arguments the packaged game opens its
window through SDL's X11 driver, draws with Vulkan into it at 3840 x 2560 and writes a still of that size (plain
`-fullscreen` gave 3840 x 2160 there, which is why the launcher asks for the size itself); and with several screens
under KWin 6.8 and XWayland the game lands on the primary screen in full screen while the pointer is on that screen.

Not proved by the pipeline, because it needs a person in front of the screen (a delivery shows nothing on a screen):
- that the window comes up on the main screen when the pointer is on another one: a window manager may place a new
  X11 window itself and ignore the position the game asks for; the game then goes full screen where it was placed;
- that the picture is sharp under the desktop's scaling, and how SDR output looks on a screen that runs with HDR
  switched on;
- the frame rate in the real window: presentation through XWayland, the compositor and vsync are not in the
  offscreen numbers;
- sound from the speakers (the proofs run with `-nosound` or write the sound to a file), mouse and keyboard in the
  player's hands;
- that the menu entry appears in the desktop's launcher and starts with the desktop session's `DISPLAY` and `PATH`,
  and that a failed start shows its notification.

## 8. Windows: the build machine, the script, what a Windows package is
The scripts are `unreal/Cyberlane/Build/ship/package_windows.sh` (started on the workstation) and
`Build/ship/windows/` (`setup.ps1`, `build.ps1`, `prove.ps1`, `session.ps1`, `seam_check.cpp`, `wsync.py`,
`LIESMICH.txt`). Linux is unchanged by all of it.

### The machine
A Windows machine reached with ssh, named in `CYBERLANE_WIN_HOST` (no default; the scripts stop without it):
- **Windows 11 on x64**, with Windows' own **OpenSSH server**, PowerShell as the ssh shell, and an account with
  administrator rights that signs in by key (`setup` and `install` write below `C:\`, set firewall rules and
  shortcuts for all users);
- **Unreal Engine 5.8 from the Epic Games Launcher** at `C:\Program Files\Epic Games\UE_5.8` (`D:\Epic Games\UE_5.8`
  is looked at too; `CYBERLANE_UE_ROOT` on that machine names another place). Epic gives its binary engine only
  through the launcher, after a sign-in with an Epic account: that is the one part done by hand, once.
  `package_windows.sh doctor` says what it finds. The Linux copies were built with 5.8.3, and the assets they import
  load in 5.8.4 unchanged;
- a graphics card with Direct3D 12 and shader model 6, and a user signed in at its screen for the proofs that must
  be seen on the screen;
- disk for the engine, the build tools and the copies: everything of the build lives below `C:\cyberlane` (tools,
  Visual Studio, copies, logs, downloads); the installed game is `C:\Games\Cyberlane`.

### Setting it up (`package_windows.sh setup`, again at any time; 5 minutes the first time)
`setup.ps1` installs what is missing and leaves the rest: Visual Studio 2022 Build Tools in `C:\cyberlane\vs2022`
(MSVC 14.44, Windows SDK 10.0.22621, ATL, the .NET 4.6.2 targeting pack and the .NET Framework 4.8 SDK, without which
UnrealBuildTool refuses the editor target, and Clang), the Visual C++ runtime, LLVM 20.1.8 (Unreal 5.8's preferred
Clang on Windows) in `tools\llvm`, CMake, Ninja, Node 22, Python 3.13 with Pillow and NumPy, and Git (whose `xz`
unpacks the recorded matches). A Build Tools instance the machine already has is left as it is. It also changes
three settings of the machine: long paths on (Unreal's paths pass 260 characters), the virus scanner skips
`C:\cyberlane` and `C:\Program Files\Epic Games` (builds and cooks write hundreds of thousands of files), and
standby on mains power off (a build runs for an hour). Nothing of it needs a Microsoft sign-in.

### MSVC cannot compile `native/`
Its front end used over 160 GB of memory for `league/search/genome.cpp` (and tens of GB for three more files) on
their 13 to 17 levels of nested brace initialisers, also with `/Od`. `native/` is built with Clang for the MSVC ABI
(`--target=x86_64-pc-windows-msvc`, the flags of `native/cmake/flags.txt` as on Linux, warnings as errors, the
release runtime `/MD`), and the game, which UnrealBuildTool compiles with MSVC, links those libraries: same C++
library, same runtime, same types. `seam_check.cpp` proves exactly that link (below).

The game's own modules are compiled by MSVC, which refuses things the Linux build's Clang lets through: a standard
header that only another header happened to bring in (`<string>`, `<vector>`), a local variable named like a member
of the class or of its base (C4458, an error in Unreal's settings), a parameter named like its type and then used
with `::`. A change made and built on Linux alone can bring new ones; the step `editor` names them in a few minutes.

### From a commit to a Windows package (`package_windows.sh`)
`package_windows.sh [--commit <rev>] [--with <branch>]... [step...]`, steps in this order (no step named: all but
`setup`, `doctor`, `league` and `play`):

| step | where | what |
|---|---|---|
| `tree`, `dump`, `stage` | workstation | package.sh's own steps, in a home of their own (`~/.cache/cyberlane-ship-windows`); the scene is the whole map (`live`), as in the Linux deliveries |
| `content` | build machine, then the PC | the imported assets are the same for every platform: taken from the Linux delivery's project copy (`copies/ship`) when its import used the dump settings of this build's dump and was built from the same tree or from one that differs in nothing the asset scripts read, else imported by the asset scripts in a copy of their own on the build machine (`copies/windows`); then sent to the PC, changed files only (`wsync.py`: Windows has no rsync) |
| `send` | PC | the tree's sources, `native/`, `content/`, the scenes and what the native tests read to `C:\cyberlane\copies\<name>` (`CYBERLANE_WIN_COPY`, default `ship`) |
| `native` | PC | `native/` with Clang 20.1.8, then every native test (a test that fails while all threads run tests is run once more alone: some hold a limit of time) and the oracle's recorded matches |
| `seam` | PC | the game's native path compiled as Unreal compiles it, against the PC's server and, when the build machine has one, against its server through ssh tunnels |
| `editor` | PC | `CyberlaneEditor` Win64 |
| `test` | PC | the automation tests headless (`Cyberlane` filter) |
| `cook` | PC | the game target, `BuildCookRun -platform=Win64`, archive to `<copy>\package\Windows`, then the server, the scenes, `LIESMICH.txt` and `ship.json` beside the game |
| `proof` | PC | the archive started without a window at the screen's size: a still, and the game ends by itself |
| `fetch` | workstation | the archive to `~/.cache/cyberlane-ship-windows/package/Windows` and a zip of it beside |
| `install` | PC | the package to `C:\Games\Cyberlane` (replaced; refused while the game runs from there), the Start menu entry and the desktop shortcut "Cyberlane" for every user, the firewall rules of the group "Cyberlane" |
| `play` | PC | only when named: the installed game on the PC's own screen, started by its shortcut with no argument (`prove.ps1 -Mode shortcut`): the window covers the main screen without a title bar, Enter starts a match against bots, right clicks walk, pictures of the screen |
| `league` | PC | only when named: league matches per hour, the C++ and the TypeScript league |

Every step on the PC runs outside the ssh connection (a dropped connection ends no build) and is followed through
its log; the PC's logs (`C:\cyberlane\logs\<copy>\<step>.log`) come back to
`~/.cache/cyberlane-ship-windows/logs/<run>/win/`, the times of the steps go to `times.tsv` beside.

### What a Windows package is, and how it starts
The archive is Unreal's Windows layout (`Cyberlane.exe`, `Cyberlane\`, `Engine\`) plus what the Linux launcher hands
over, as files, because a Windows game is started by its own executable (a shortcut, Explorer, a store):
- `Server\cyberlane-server.exe`: the game starts it itself when no `-CyberlaneServer` is given
  (`CyberlaneGame/Private/Client/LocalServer.cpp`): bound to 127.0.0.1 on a port the system chooses, without a
  window, inside a job object that ends it with the game, also after a crash. On Linux the launcher does this and
  nothing changes there.
- The same program hosts a game in the local network ("Host a game"): the client starts it a second time with
  `--lan` on TCP 8777, announced on UDP 8777 (`native/net/process.cpp`: `CreateProcess` with the output file as the
  only inherited handle, no window, a job that ends it with the game, and an event named after the server's
  process by which the game asks it to stop, so that guests read "The host ended the game."; `native/net/lan.cpp`
  lists the adapters with `GetAdaptersAddresses`). The game finds the program beside itself; it needs no
  `-CyberlaneLanServer`. The hosted server writes `lan-server.log` and `lan-matches\` into the game's log folder.
- `Scenes\` with the launcher's scene as `default.json`, which the game finds without an argument.
- `Engine\Build\InstalledProjectBuild.txt`: the game keeps its settings, keys and logs in
  `%LOCALAPPDATA%\Cyberlane\Saved` (Unreal's rule for an installed game), so they outlive a new build.
- Direct3D 12 with shader model 6 only (`DefaultEngine.ini`), as Linux has Vulkan with shader model 6 only.
- Full screen by default comes from the game's own settings (`display.mode`); the interface's scale is Windows'
  scale of the screen (the DPI rule asks the system), so no launcher argument is needed.

### What the installation does on the PC (`package_windows.sh install`)
- **The game** goes to `C:\Games\Cyberlane` with robocopy `/MIR`: what the new build no longer has goes, unchanged
  files stay. The step refuses while `Cyberlane.exe` or its server runs from there. The player's settings, keys and
  logs are in `%LOCALAPPDATA%\Cyberlane\Saved` and are not touched.
- **Shortcuts** "Cyberlane" in the Start menu and on the desktop of every user
  (`C:\ProgramData\Microsoft\Windows\Start Menu\Programs`, `C:\Users\Public\Desktop`).
- **The firewall**, group "Cyberlane". Allowed, for private networks only: inbound TCP 8777 to
  `Server\cyberlane-server.exe` (a game hosted for the local network) and inbound UDP 8777 to the game (the list of
  games heard in the network). Everything else that comes in for the two programs is blocked by rules of their own:
  the game's other UDP ports and all its TCP, the server's other TCP ports and all its UDP, and both outside
  private networks. The block rules are there because Windows asks the player whether the program may be reached
  from public and private networks about every listening socket of a program that no rule of that program decides,
  puts the question in front of the game, and writes block rules for the whole program while it asks. The game has
  such a socket besides its own two: a Development build of Unreal opens its trace control port (TCP 1985, every
  interface; the engine has no switch for it). With every socket decided Windows has nothing to ask, and nobody in
  the network reaches the trace port. A rule for a port alone, without the program, does not keep Windows from
  asking.

Two things about such questions are worth knowing when a check drives the screen: the question stays on the desktop
after the game has ended, one for every start that raised it, so a later start seems to raise it again; and a window
of that kind is not found by its title among the top-level windows (`EnumWindows`), only as the window in front.

### Two things Windows does differently for the game
- **The desktop's scaling.** Windows tells a program that does not declare itself aware of scaling that a
  3840 x 2560 screen scaled by 2 is 1920 x 1280, and stretches its picture; an Unreal game is such a program unless
  `bAllowHighDPIInGameMode` is set. It is set for Windows only (`Config/Windows/WindowsEngine.ini`): the game then
  draws 3840 x 2560 and the DPI rule takes the interface's scale (2) from the system, which is what the Linux
  launcher hands over there. Unreal drops that awareness again for a game started with `-unattended`, so the proofs
  on the screen start the game without it.
- **Who is in front.** A game started by a hidden program (the proofs) does not come to the front by itself; a
  player's double click brings it there. `session.ps1` asks for the front and sends its Enter and its clicks only
  while the window in front is the game's.

### The proofs on the PC (`windows/prove.ps1`, `Build/checks/lan/windows.sh`)
An ssh connection has no screen. What must be seen on the screen runs in the desktop of the user signed in there,
through a scheduled task of that user that exists for the run only (`prove.ps1`, `InSession`); the helper's own
window is hidden (`conhost --headless`), the game's is not.

| proof | how | what it shows |
|---|---|---|
| `proof` (step) | `prove.ps1 -Mode still`, no window, the screen's size | the package draws the default scene |
| `play` (step) | `prove.ps1 -Mode shortcut` | the installed game from its desktop shortcut, no argument, the player's own settings: the window covers the main screen without a title bar, Windows asks nothing, Enter starts a match against bots, right clicks walk; pictures of the screen |
| connected | `prove.ps1 -Mode play -Server ws://<host>:<port>/ws` | menu, loading, a match on a server of another machine, the own figure walks, stills and frame times at the screen's size |
| a game in the network, Windows hosts | `checks/lan/windows.sh host <linux> <delivery> <out>` | the Windows game hosts on 8777, a Linux game joins by address, both play, each sees the other walk, the host leaves and the guest reads why |
| a game in the network, Windows joins from its list | `checks/lan/windows.sh list <linux> <delivery> <out>` | a Linux game hosts, the Windows game hears it (UDP 8777), joins from the list, and is sent home when the host ends the game |

### Measured (16 cores, an RTX 3090, 3840 x 2560, the preset the game chose: ultra)
| | |
|---|---|
| setup, first time | 5 min |
| `native/`: build, then 205 tests and three recorded matches | 6 min, 4.5 min |
| editor target, first build | 3 min |
| automation tests | 50 of 50, 40 s |
| game target, cook, stage, pack (first cook) | 2.5 min + 5.5 min |
| package | 2.44 GB, zip 2.3 GB |
| from the double click to the menu | 3.7 s (18 s the very first time) |
| match, render scale 100 / 75 / 67 / 50 % | 20 / 32 / 37 / 54 frames per second (median frame time 49.8 / 31.5 / 26.7 / 18.6 ms) |

The game chooses ultra with render scale 100 % for the RTX 3090 as it does for the RTX 5090, which gives 20 frames
per second at this screen size. Every match stalls once for about 1.3 s in its first seconds.

### Fixed for Windows in the code (Linux unchanged)
`native/`: paths as UTF-8 through `base/fspath.h` (a user folder with a letter outside ASCII in its name was another
folder before); `client.json` was written once and never again (`std::rename` does not replace a file on Windows);
the server's output buffering (a size of 0 ends a Windows program); musl's `<features.h>`; the regex classes (`\w`
matched "ä", `[\s\S]` missed characters above 255); the tests' pipes, temporary files and fork; Winsock's byte
counts; the child process and the adapter list of a game in the local network. And one fault that every ARM64 build
had, Linux too: musl's `log` and `log2` read a table laid out for another compiler setting.
