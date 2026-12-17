# port-ship: from the tree to a game a player starts

The design of `unreal/Cyberlane/Build/ship/`. How to use it, how long it takes and what a machine needs:
`docs/unreal/shipping.md`.

## What it is for
The TypeScript game reached its players as a web page: `vite build`, the match server serving the built client
(`--static`), compressed downloads kept in the browser. None of that is carried along. The Unreal game reaches a
player as a directory on the workstation with one launcher and one menu entry, built on the build machine from one
commit of the tree by one command, and replaced as a whole whenever the game is ahead. Nothing here is translated:
every file is written by hand, and no file of it has a TypeScript source.

## The files
| file | job |
|---|---|
| `env.sh` | names and paths every script shares: the play directory and its `.prev`, `.next` and `.lock` siblings, the delivery's work directory (`~/.cache/cyberlane-ship`), the build host and the project copy there (`copies/ship`), the configuration, the dump's arguments, the default scene, a recorded match to deliver, the branches merged as a bridge |
| `package.sh` | the build, in steps that can run alone: `tree` (the commit in a checkout of its own, bridges, npm dependencies of its lock file), `dump` (`Build/dump_scene.ts`), `assets` (`Build/remote.sh` in a copy of its own), `native` (`native/` with the engine's toolchain), `stage` (`Build/stage_scene.py` per staging file), `cook` (`BuildCookRun`), `proof` (the archive started once on the build machine) |
| `ue-clang.cmake` | CMake toolchain: the engine's bundled clang 20 with the libc++ of its sysroot, so that `native/` compiles under its own `cmake/flags.txt` into libraries Unreal can link, and into programs that run on any Linux with glibc 2.28 or newer |
| `bridge/` | a fix that is not in the tree yet (`*.patch`), applied to the delivery's checkout only; it retires itself when the tree has it, and one that applies neither way is reported. Empty now |
| `prove.sh` | one start without a window: the game renders offscreen, writes a still of the delivered scene, ends; killed after 60 s at most; its settings and logs go to a directory of the proof, never to the player's |
| `still_check.py` | the verdict on that start: size of the still, not black and not one colour, no missing asset, no fatal line; prints the frame times the game logged |
| `ship.sh` | the one command: refuse while the game runs, package, fetch into `<play>.next` (unchanged files hard-linked to the current delivery), `ship.json`, icon, prove here, swap the directories under the lock, install the menu entry |
| `launcher/cyberlane` | what the player starts: lock, FHS environment on NixOS, the game's own cache of compiled shaders, main screen from XWayland, Unreal's benchmark at the first start, match server (one line chooses TypeScript stand-in or C++), the game in windowed full screen at the screen's size, a delivered recorded match, everything stopped when the game ends |
| `launcher/cyberlane.desktop` | the menu entry "Cyberlane", written with the play directory's path |

## Decided, and why
- **Built from a commit, never from a worktree.** The delivery checks the commit out into `~/.cache/cyberlane-ship/tree`
  (a git worktree, detached) and builds from there, so that uncommitted work never
  reaches the player and every delivery names what it is (`ship.json`: `built_from`).
- **A project copy of its own on the build machine** (`<build root>/copies/ship`), which imports every asset itself
  from the checkout. Other copies link the main copy's imported world; this one creates its
  `Content/World` and `Content/Materials` before `remote.sh` would link them. A package therefore never contains
  something imported by hand or from another branch.
- **`remote.sh` is called, not copied.** How assets are made belongs to `remote.sh`; the delivery runs its steps in
  the order of `unreal/README.md` and takes new ones where the tree has them.
- **`native/` through the engine's toolchain.** Unreal links its game with its own libc++; a library built by the
  system compiler against libstdc++ has other `std::string` and containers and cannot be linked. `ue-clang.cmake`
  changes only compiler, sysroot and standard library; the flags stay `native/cmake/flags.txt` through
  `native/CMakeLists.txt`, so the core is built with exactly the flags it is checked with. The base tests run against
  that build in every delivery. The same toolchain builds the C++ server as a program that needs nothing of the
  machine but an old glibc.
- **Development configuration.** Logs, the console and `-ExecCmds` stay available, which is what a first play needs
  when something goes wrong; Shipping is one variable (`CYBERLANE_SHIP_CONFIG`) once the game has its own settings
  and a way to report errors.
- **X11 through XWayland for the game window.** On a KDE desktop under Wayland with scaled screens (200 %) Unreal 5.8
  under Wayland would draw at the scaled size and cannot place its window; under XWayland KDE lets X11 programs see
  the real pixels (`xrandr` reports a 3840 x 2560 screen as that) and the window is placed on the primary screen. The
  launcher reads that screen from `xrandr --listmonitors` at every start and asks for windowed full screen at
  exactly that size (`-Res=3840x2560wf -ForceRes`): plain `-fullscreen` takes the nearest mode the X server lists,
  which on a virtual X server without that mode gave 3840 x 2160.
- **A cache of compiled shaders of the game's own.** The first start on a machine compiles every pipeline in the
  driver: 25 to 28 frames per second with stalls of up to 400 ms, against 109 once they are cached. A driver's
  shared cache that is full (1.1 GB) would evict them, so launcher and proof both point NVIDIA's (and Mesa's)
  cache to `~/.cache/cyberlane/shaders`; every delivery's proof fills it before the player starts.
- **A recorded match can travel with the game.** Until the real client connects, `CYBERLANE_SHIP_REPLAY=<stream on
  the build machine>` delivers `Replays/default.replay.jsonl` (made by `Build/stream_to_replay.py`), and the launcher
  and the proof hand it to the game's stand-in client; the scene is then the whole map (`live`). Without it the
  launcher shows the staged scene.
- **Scripts that a running delivery does not read again.** `package.sh` and `ship.sh` are one function each, read
  completely before they run; bash otherwise reads a script while it runs, and a change to the file (a merge,
  an edit) would shift what it reads next.
- **Graphics by hardware.** The game's own choice (`CyberlaneSettings`, designed in `docs/unreal/modules/Settings.md`)
  is not written yet; until it is, the launcher runs Unreal's own benchmark once (`scalability auto`, which stores
  its result in the game's `GameUserSettings.ini`) and never again once a result exists.
- **The stand-in server.** The launcher starts `node packages/server/src/main.ts` of a checkout of the TypeScript game
  on the first free port from 8787 and gives the game `-CyberlaneServer=ws://127.0.0.1:<port>/ws`. One line of the
  launcher (`SERVER=typescript`) becomes `SERVER=native` when `Server/cyberlane-server` is delivered. The launcher
  logs it when the stand-in's protocol differs from the one recorded for the game.
- **The lock.** The launcher holds `<play>.lock` shared for as long as it and the game run (the game inherits it, so
  a crashed launcher still protects a running game); `ship.sh` takes it exclusively for the swap and refuses to start
  while it is held. A delivery that finds the game started meanwhile stays in `<play>.next` (`ship.sh --install`).
- **Proved twice.** On the build machine in every delivery (it gates the delivery), and on the workstation before the
  swap, unless the game runs or a screen recorder (OBS) is open (nothing heavy during a recording). The proof renders
  at the size of the main screen.

## What differs from the TypeScript game on purpose
- The game is installed, not served: no static hosting, no download compression, no cache in the browser.
- The match server runs on the player's machine beside the game and only while the game runs, bound to 127.0.0.1.
- Settings by hardware come from Unreal's benchmark instead of the browser's probe of WebGL (`gpuProbe.ts`), until
  `CyberlaneSettings` replaces both.

## How each file is checked
| file | check |
|---|---|
| `package.sh`, `ship.sh`, `env.sh` | every delivery runs them; each step's duration and exit code go to `logs/<run>/times.tsv`, a failing step stops the delivery and names its log; `bash -n` |
| `ue-clang.cmake` | the `native` step: `native/` configures with it, the base library and its tests build with `-Werror` under `flags.txt`, the tests run (7 of 7), and the rest of `native/` is reported library by library |
| `bridge/` | the proof: a cooked game that misses an asset fails `still_check.py`; the first package failed it with 85 missing assets, the one with the bridge passed |
| `prove.sh`, `still_check.py` | they ran on both machines; the check failed a real fault (the empty registry) and passed the fixed package |
| `launcher/cyberlane` | `CYBERLANE_DRY=1` prints the server and game command lines for this machine; a start with the game replaced by a stub proved server start, lock and stop; the game's own window path (X11, windowed full screen at 3840 x 2560) ran on an invisible Xvfb and wrote a still of that size; the full screen on the main screen needs a person in front of it (`docs/unreal/shipping.md`, section 7) |
