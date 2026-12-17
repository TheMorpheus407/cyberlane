# native/

The game in C++20 without the engine (`docs/unreal/architecture.md`). Each directory is a module and a static
library; `tests/<module>/**/x.test.cpp` is one test program each. What every translated file is written with is
`base/`; how TypeScript is written with it is `port/guide.md`.

```
native/build.sh --remote <host>                 configure, build, run all tests on the build machine (nothing heavy here)
native/build.sh --remote <host> --compiler gcc  the same with GCC; --sanitize, --type Debug, test <regex>, format, tidy
native/build.sh --remote <host> --ephemeral     the same in a fresh directory, removed on exit (short-lived worktrees)
CL_CHECK_REMOTE=<host> port/check.sh native/sim/world/grid.cpp   one file alone: `ok`, or the errors
node native/tests/base/vectors/generate.mjs   recompute the values Node gives (only when a case is added)
```

- `cmake/flags.txt`: the compiler flags, read by CMake and by the per-file check. Strict floating point (no
  fast-math, no fused multiply-add), warnings as errors.
- `cmake/modules.txt`: the modules and what each builds on.
- `.clang-format`, `.clang-tidy`: the one format and the short rule set of the static analysis.
- `out/`: build directories (ignored by git).

## What is measured (2026-11-24, build machine)

- `base` against Node 22: arithmetic on 857 special and random values and 1500 pairs, number formatting and parsing,
  string methods beyond ASCII, 345 sorts including comparators that are inconsistent or random, 40 digests of the
  TypeScript state hasher, key orders of Map and plain objects, and `JSON.parse`/`JSON.stringify` of all 44 files
  of `content/`: identical, with Clang 23 and GCC 16, optimised and not, and clean under the address and
  undefined-behaviour sanitizers.
- The worked example (`sim/world/grid`, `sim/world/pathfind`, `sim/math/prng`, `sim/math/hash`): the navigation grids of
  the three maps and 400 path queries on each give the digests of the TypeScript game, bit for bit.
- Speed of the worked example against Node on the same machine: building District's grid 10 ms here, 20 ms in Node;
  400 path queries on District 205 ms here, 115 ms in Node. A faithful translation is not automatically faster than
  V8: where JavaScript's just-in-time compiler turns numbers into 32-bit integers (index-heavy loops like A*), code
  that keeps every number a `double` and checks every index is slower. Such kernels can be given integer types after
  parity, each change checked by the oracle.
