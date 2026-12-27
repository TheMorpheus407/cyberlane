# Cyberlane

A MOBA in a wet neon city at night. Two teams of Operatives fight along lanes for Relays, Nodes and the enemy Core;
between fights every player buys Augments and Programs, and a Program is an ability assembled from building blocks
and priced by what it can do. Automation is a supported way to play: everything a hand can do, a Lua script may do.

The game is written in C++ and drawn with Unreal Engine 5.8. It plays against bots, in rooms on a match server, and
in the local network without an account. It runs on Linux and on Windows.

Cyberlane is in early development. Things break; the open points are in the issues.

## What is in this repository

| Folder | What it is |
|---|---|
| `native/` | The game without the engine, in C++20: rules core (`native/sim/`), protocol, match server, bots, the Lua script host, the league tools and the client's logic. Deterministic; the server and the client run the same rules. |
| `unreal/Cyberlane/` | The Unreal Engine project: world, figures, effects, sound, interface, match flow. It links `native/` and draws what the client logic says. |
| `content/` | The game's data: maps, balance numbers, the building blocks' prices, starter Programs, bot scripts. JSON and Lua. |
| `art/` | The delivered assets the build imports: models, textures, icons, sounds, voices, music, fonts. See `LICENSING.md`. |
| `packages/` | Frozen legacy, being retired: the earlier browser game in TypeScript. The scene build still runs its layout code to place the city. Read it, never change it (`CONTRIBUTING.md`). |
| `port/` | Frozen legacy, being retired: the tools that held the C++ against the TypeScript game during the translation (`CONTRIBUTING.md`). |
| `docs/` | Designs: `docs/unreal/architecture.md` first, then `docs/unreal/modules/` (one design per engine module), `docs/unreal/shipping.md` (build and delivery), `docs/spec/`, `docs/rules/`, `docs/design/`, `docs/characters/`, `docs/scripting/`. |
| `tools/` | `tools/design` draws the maps; `tools/public-check` keeps private material out of this repository; `tools/legacy-check` keeps the frozen legacy from changing or growing. |

## Building and running

There are two builds. The rules, the server and the tools build with CMake and need no engine. The game itself needs
Unreal Engine 5.8 and a graphics card with Vulkan (Linux) or Direct3D 12 (Windows).

### The rules core, the server and the tests (no engine)

Needs CMake 3.25 or newer, Ninja, Clang 18 or newer (or GCC 14), and `xz`.

    native/build.sh                 # configure, build, run every test
    native/build.sh test sim        # the tests whose name matches
    native/build.sh --remote <host> # the same on another machine reached by ssh

The match server is the target `cyberlane_server` (`native/server/README.md`); the league's command line is
`cl-league` (`native/league`).

The earlier TypeScript game is frozen, and its tests are not maintained.

### The game on Linux

The engine work runs on a *build machine*: the machine you sit at, or another one reached with ssh. Say which in a
local configuration file. The copy command creates it from the tracked example. Git ignores the copy.

    cp unreal/Cyberlane/Build/machines.env.example unreal/Cyberlane/Build/machines.env
    $EDITOR unreal/Cyberlane/Build/machines.env     # the build machine, its folders, where the engine is

`unreal/README.md` lists what the build machine needs (Unreal Engine 5.8 for Linux, a Vulkan card, rsync, Python
with Pillow, numpy and pygltflib). The machine that starts packaging also needs Node.js 22.18 or newer for the
frozen TypeScript code that places the city. Run either command from the repository root.

    unreal/Cyberlane/Build/ship/package.sh          # from this commit to a packaged game on the build machine
    unreal/Cyberlane/Build/ship/ship.sh             # the same, then fetch it, prove that it starts and draws, install it

The packaging script checks the commit out, dumps the city's layout, imports every asset, builds `native/` with the engine's
toolchain, cooks and packs the game and starts it once without a window to prove that it draws. The shipping script installs
the result into `CYBERLANE_PLAY` (default `~/Games/Cyberlane`) with a launcher that starts the match
server and the game. A first build imports about 2 GB of models and compiles the engine's shaders; it takes a while.

Single steps (build the editor target, import one model, render a still, play a scripted match without a window,
run the automation tests) are commands of `unreal/Cyberlane/Build/remote.sh`; run it without arguments for the list.
`docs/unreal/shipping.md` describes the whole pipeline.

### The game on Windows

The Windows game is built on a Windows 11 machine (x64) with Unreal Engine 5.8 from the Epic Games Launcher, driven
over ssh from Linux. Set CYBERLANE_WIN_HOST in the local configuration file created above.

    unreal/Cyberlane/Build/ship/package_windows.sh

The script uses `unreal/Cyberlane/Build/ship/windows/setup.ps1` for setup and
`unreal/Cyberlane/Build/ship/windows/build.ps1` to build and cook. It fetches the package and installs it
to `C:\Games\Cyberlane` with a Start menu entry. `docs/unreal/shipping.md`, section 8.

## Playing

Start the installed launcher (cyberlane on Linux, "Cyberlane" in the Windows Start menu). "Play" starts a
match of four against four against bots. The installer copies a German guide to keys and settings into the game
folder from [the Linux guide](unreal/Cyberlane/Build/ship/LIESMICH.txt) or
[the Windows guide](unreal/Cyberlane/Build/ship/windows/LIESMICH.txt). Open **Settings** in the main menu for credits.

### A game in the local network

No account and no internet are needed.

1. The host clicks **Host a game** in the row "Local network" of the main menu. The game starts a match server that
   the network can reach and opens its room. The room shows the host's address, for example `192.168.1.20:8777`.
2. The others see the game under **Games in this network** and click it. If it does not appear, they type the
   host's address into "Host's address" and click **Connect**.
3. Everyone picks a seat and an Operative; free seats are played by bots. The host clicks **Start match**.

The host's firewall must let TCP 8777 (the match) and UDP 8777 (the announcement that fills the list) in from the
local network. Linux and Windows play together.

## Scripting

A player's script is Lua 5.4 in a sandbox; it sees what the player sees and sends the commands a hand could send.
`docs/scripting/tutorial.md` starts from nothing, `docs/scripting/api.md` is the reference, `content/scripts/` holds
the bots as examples.

## Contributing

Read `CONTRIBUTING.md`, then `docs/unreal/architecture.md` and the design of the module you touch; the designs are
kept true to the code.

## Credits

All images, 3D models, animations, music, sound effects and voices were generated with Higgsfield (higgsfield.ai)

## Licence

Copyright (C) 2026 Cedric Mössner. Cyberlane's source code, game data and documentation text are licensed
under the GNU Affero General Public License, version 3 ([LICENSE](LICENSE)). [LICENSING.md](LICENSING.md)
contains the additional permission to link and distribute the game with Unreal Engine and the terms for
names and marks.

You may copy and reuse the Higgsfield-generated assets under the [asset terms](LICENSING.md#assets).
The assets are outside the AGPL. The restrictions on AI training and branding apply. Third-party code and
fonts retain [their own licences](THIRD_PARTY_NOTICES.md).

If this is your first build, run the native build and test script before opening the Unreal project. The native build needs no engine and gives a quick check of your compiler and tools before the larger Unreal import and first level build.

