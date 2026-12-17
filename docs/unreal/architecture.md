# Cyberlane in C++ and Unreal Engine: the target, without legacy

Status: the plan the port follows. The designs under `docs/unreal/modules/` hold the modules' details.

The goals behind it: the game is planned for Unreal directly and without legacy, so that nothing of the browser's
making is carried into a release; the TypeScript game is retired as the reference once the C++ game has reached it,
for speed and for independence from the browser; every file has one job and is checked on its own; and where
something can look better than it did in the browser, it should.

## 1. Principles
1. **One implementation.** The rules exist once, in C++, and the server and the client run the same code. The
   TypeScript game is the reference while the port runs and is retired when the C++ game has reached it.
2. **Nothing of the browser is carried along.** No embedded JavaScript, no web view. What the browser shaped (three.js
   housekeeping, GLSL, HTML and CSS) is designed anew for Unreal; what was good as it is (the rules core, the protocol,
   the script interface, bots, the league tools, all content, every tuned number) is translated file by file.
3. **One file, one job.** A target file has one responsibility. It follows from its source file, the frozen
   declarations around it and its check, and a change to it touches no other file.
4. **Declarations first, then frozen.** First every header is written and the tree is made to compile empty, then the
   bodies are written. A file that needs a declaration changed has it changed in one place for all; a body never
   edits it.
5. **No shared tables.** Figures, kits, Programs, effects and screens register themselves; registries are generated
   from the tree. Adding a file never changes another file.
6. **Checks per file, in seconds, and objective.** The core builds without the engine, so a file compiles and its tests
   run anywhere. The TypeScript game is the oracle: same input, same output, compared by machine.
7. **Everything is text.** Maps, materials, effects and interface are built by code and scripts in the repository; what
   the editor stores as binary files is a build result and is never made by hand.
8. **What Unreal has, is used:** light, shadows, reflections, haze, dense meshes, animation, settings by hardware,
   packaging. Nothing of that is built by us again.

## 2. Layout of the repository
```
content/            unchanged: maps, catalogue, balance, pricing, modes, Programs, scripts (data, read by all)
native/             C++20 without the engine; CMake; builds and tests in seconds on any machine
  base/             what the translation needs once: ordered map and set, deterministic math, JSON, hashing, ids
  sim/              the rules core            <- packages/sim/src         (127 files, 26,300 lines)
  protocol/         messages and codec        <- packages/protocol/src    (7)
  script/           the script host on Lua    <- packages/script-host/src (20), native Lua instead of WebAssembly
  bots/             the built-in bots         <- packages/botclient/src   (17)
  server/           the match server, a plain program without the engine <- packages/server/src (12)
  league/           league, balance, hunt as command-line tools          <- packages/league/src (67)
  client/           the client's logic without pictures: prediction, view of a match, shop, build orders, settings
                    <- the parts of packages/client/src that import neither three.js nor the DOM
  tests/            the tests, translated with their files <- packages/*/test
  oracle/           matches recorded from the TypeScript game: commands in, state hash and views per tick out
unreal/Cyberlane/   the game client; links native/ as it is
  Source/CyberlaneGame      match flow, loading, camera, input
  Source/CyberlaneWorld     the map from content and placement data, ground, structures, the light of the night
  Source/CyberlaneFigures   figures: delivered model, skeleton, clips, sockets, attack timing
  Source/CyberlaneFx        effects: one runtime, one directory per figure, one file per ability
  Source/CyberlaneUI        HUD, shop, build orders, menus, loading screen in Slate (C++), no widget assets
  Source/CyberlaneAudio     sound and voices
  Source/CyberlaneSettings  graphics settings on Unreal's scalability, chosen by hardware at the first start
  Build/                    scripts that import the delivered models and build materials and effects
port/               the port's own tools: manifest, guide, checks (deleted at the end)
```
Dependencies point one way: `base <- sim <- protocol <- {script, bots, server, league, client} <- unreal`. The Unreal
modules read a match only through `native/client` (one immutable view per frame and a stream of events) and send
commands through it; no Unreal file reads the rules core directly, and nothing in `native/` knows the engine.

The accounts and matchmaking service stays a web service of its own; it is not part of the game process.

## 3. Why the port can be done file by file
- **The core uses only exact arithmetic.** `packages/sim` calls `max`, `min`, `floor`, `sqrt`, `round`, `ceil`, `abs`
  and `imul` and no other math function. With doubles, the same order of operations, no fast-math and no fused
  multiply-add, C++ gives bit for bit what JavaScript gives. `native/base` holds the few places where JavaScript
  differs from C++ (rounding of halves, integer conversion, iteration order of maps and sets, string comparison).
- **The oracle.** The TypeScript game records matches: the commands of every tick, the hash of the state after every
  tick, the views sent. The C++ core replays them and must give the same hashes. The 77 test files of the core are
  translated with it. The protocol is checked against bytes the TypeScript codec wrote; the script host by running the
  same Lua scripts on the same views; bots and league by the same seeds giving the same matches.
- **A wrong file is found by the machine** and names itself: the failing check says which file differs and where.
  That is what lets hundreds of small, separate files add up to one correct program.

## 4. The contract of one file
A translated file has: the source file in TypeScript, its target path, the frozen declarations of its own file and of
the files it uses, the guide (`port/guide.md`: how each TypeScript construct is written here) and its check. It
changes only itself; it compiles and its tests run. Translation is faithful: same names, same structure, same numbers,
same order of operations; no cleverness, no restructuring, comments carried over.

What a file cannot get past: the compiler with warnings as errors, the formatter and the static analysis; a
completeness check by machine (every exported name of the source exists in the target, no placeholder, no "TODO", no
function that returns a constant where the source computes, nothing left out); the translated tests and the oracle; and
the rules of the guide (faithful to the source, no copied blocks, no dead remains, clear names).

For the Unreal modules a file has, instead of a source file to translate, its design (purpose, declarations, the
fixed behaviour with its numbers and timings, the old file as reference). It may look better than the browser did
within these bounds: light, material, glow, particles, soft edges and motion of secondary things are free; shapes,
colours, timings and readability of effects, the interface's layout and every game value are fixed.

## 5. Order of work
- **Foundation:** `native/base` and the build; the guide; the manifest of every target file with source,
  declarations and check (`port/manifest.json`); the oracle recorder in the TypeScript game and the replayer; the
  checks; the interface between `native/client` and Unreal; the designs of the seven Unreal modules, each as a list
  of files with purpose and declarations; the pipeline that builds assets from scripts.
- **Step 1, declarations:** every translated file's header is written. The tree is made to compile.
- **Step 2, bodies and tests,** file by file. `sim` first, because everything is checked against it.
- **Step 3, the Unreal modules,** from their designs: world, figures, effects, interface, sound, settings.
- **Integration (throughout):** everything is built continuously, oracle and tests run, a failure is traced to its
  file, declarations stay frozen and a change to one is made in one place for all.
- **What can be nicer becomes nicer during the transfer,** for everything a player sees or hears, within the bounds
  of section 4: the designs of the Unreal modules say per file what is free. The rules core is the exception while
  it is checked bit for bit against the TypeScript game: there nothing is changed; what could be cleaner is listed
  and done after the core has reached the oracle.
- **Mechanical translation only where a machine proves it:** translation by rule is used where the result is proven
  against the TypeScript game, and for simple, named repairs. The Unreal modules, where design counts, are written
  part by part, each part owning its files. The modules are built file by file (`bUseUnity = false`), so that what
  is checked alone is what is built.
- **Parity and retirement:** a list of what the TypeScript game does, checked off against the C++ game and played;
  when it holds, `packages/` and the browser client are removed and `port/` with them.

## 6. Open points
- The interface (HUD, shop, build orders, menus: 103 files of HTML and CSS today) is written anew in Slate. It is the
  largest piece that cannot be translated and has no oracle but the eye.
- Effects are built in C++ and material code, not in Niagara assets made by hand; whether Niagara systems can be built
  wholly from scripts well enough is tested in the foundation.
- Login outside a browser needs one new endpoint in the accounts service.
- A Windows build needs a Windows machine; Linux builds here.
- Until parity the browser game stays the playable one and gets no new features.
