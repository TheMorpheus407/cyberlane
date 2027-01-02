# Contributing to Cyberlane

The game is the C++ code in `native/` and the Unreal project in `unreal/Cyberlane/`. The repository still holds the
earlier browser game in TypeScript that the C++ was translated from; it is frozen and is being retired.

## What is frozen

- `packages/`, the earlier browser game, and `port/`, the tools that held the C++ against it;
- the TypeScript scene scripts under `unreal/Cyberlane/Build/` (`*.ts`);
- the Node configuration: `package.json`, `package-lock.json`, `tsconfig.json`;
- every other file listed in `tools/legacy-check/frozen.txt`.

Read them to learn what the C++ must reproduce. Never change them. Delete one only when an issue says so, and then
as `tools/legacy-check/README.md` describes. `tools/legacy-check/check.py` refuses every other change to them and
every new reference to them from the rest of the tree.

Behaviour that the designs in `docs/` do not spell out follows the C++ code in `native/`.

## Where a change goes

| Change | Goes into |
|---|---|
| rules, match server, bots, client logic | `native/` |
| city layout | `native/client/world/` and nowhere else |
| drawing, sound, input, menus | `unreal/Cyberlane/` |
| numbers | `content/` |

A layout change is not delivered yet. The packaged scene is still laid out by the frozen TypeScript code (step
`dump` of `unreal/Cyberlane/Build/ship/package.sh`), so a change in `native/client/world/` builds and passes its
tests, and the game does not show it until the scene is built from the C++ layout.

## Checks before a commit

Each of these must exit 0:

    python3 tools/public-check/check.py     # nothing private in the tracked files
    python3 tools/legacy-check/check.py     # the frozen legacy unchanged, no new references to it
    native/build.sh --compiler clang all    # configure, build and run every test of native/ with Clang
    native/build.sh --compiler gcc all      # the same with GCC

- The two checks need Python 3 and git.
- `native/build.sh` needs CMake 3.25 or newer, Ninja, Clang 18 or newer or GCC 14 or newer, and `xz` (the tests
  unpack their recorded tapes with it). With `--remote <host>` it copies the tree to another machine over ssh (needs
  `rsync`) and runs there; that machine needs the same tools. With `ccache` installed it compiles again only what
  changed, also in a second checkout; with `lld` the test programs link faster. Neither is needed.

`tools/public-check/install.sh` installs a pre-commit and a pre-push hook that run both checks. A change to
`unreal/` also runs the automation tests (`unreal/Cyberlane/Build/remote.sh test`).

## What never goes into this repository

The repository is public and holds only what the game needs. `tools/public-check/README.md` lists what the check
refuses and what to do when it stops you.

## Issues

One concern per issue, in five sections:

- **Goal:** what is true once the issue is done.
- **Context:** the files, designs and facts the work starts from, with paths.
- **What to change:** the changes, file by file where that helps.
- **Acceptance:** checks anyone can run that say whether it is done.
- **Out of scope:** what the issue leaves alone.
