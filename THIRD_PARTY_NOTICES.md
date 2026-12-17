# Third-party notices

Code and fonts in this repository that are not Cyberlane's own, with their copyright notices and licences.
`LICENSING.md` says what applies to everything else. Whoever passes on the source keeps these notices and the
licence files named here; whoever passes on a built game or a built browser client passes them on with it.

| # | Part | Where | Licence | Notice or licence file |
|---|---|---|---|---|
| 1 | Lua 5.4.5 | `native/third_party/lua/` | MIT | `native/third_party/lua/LICENSE` |
| 2 | fdlibm, in V8's form | `native/third_party/fdlibm/fdlibm.h`, `port/league/jsmath.ts` | Sun's fdlibm notice and BSD 3-Clause (V8) | `native/third_party/fdlibm/LICENSE` |
| 3 | musl libc 1.2.4, math functions | `native/third_party/musl-math/`, `native/third_party/cl/libm.h` | MIT, with Sun's and Arm's notices in single files | `native/third_party/musl-math/COPYRIGHT` and the files' headers |
| 4 | wasmoon 1.16.0 | `packages/script-host/src/view.generated.wasm` | MIT | `packages/script-host/scripts/LICENSE.wasmoon` |
| 5 | Lua 5.4, inside wasmoon's runtime | the same file | MIT | `packages/script-host/scripts/LICENSE.lua` |
| 6 | Emscripten's runtime with its allocator, inside wasmoon's runtime | the same file | MIT or University of Illinois/NCSA | `packages/script-host/scripts/LICENSE.emscripten` |
| 7 | musl libc, inside wasmoon's runtime | the same file | MIT, with notices of single files | `packages/script-host/scripts/COPYRIGHT.musl` |
| 8 | LLVM compiler-rt builtins, inside wasmoon's runtime | the same file | Apache 2.0 with LLVM exceptions | `packages/script-host/scripts/LICENSE.compiler-rt` |
| 9 | Inter 4.1 | `art/ui/fonts/inter/` | SIL Open Font License 1.1 | `art/ui/fonts/inter/LICENSE.txt` |
| 10 | JetBrains Mono 2.304 | `art/ui/fonts/jetbrains-mono/` | SIL Open Font License 1.1 | `art/ui/fonts/jetbrains-mono/OFL.txt`, `AUTHORS.txt` |
| 11 | "Hash without Sine" (David Hoskins) | shader code, see below | MIT | below |
| 12 | Regular hexagon distance function (Inigo Quilez) | shader code, see below | MIT | below |

Two published methods are used without any code being taken over; section 6 names them.

## 1. Libraries built into the C++ game (`native/third_party/`)

They are compiled into the server, the tools and, through `native/`, the Unreal client.
`native/third_party/vendor.sh` says which versions were taken and how.

**Lua 5.4.5** (`native/third_party/lua/`, the commit wasmoon 1.16.0 builds, unchanged except for one include at the
end of `luaconf.h`): Copyright © 1994–2022 Lua.org, PUC-Rio. MIT licence; the full text is
`native/third_party/lua/LICENSE` and stands in `lua.h`.

**fdlibm in V8's form** (`native/third_party/fdlibm/fdlibm.h`, and the same functions in TypeScript in
`port/league/jsmath.ts`): exp, log, log10, sin, cos and their kernels, transcribed from V8's `src/base/ieee754.cc`
(V8 12.4). Two notices apply; both are in `native/third_party/fdlibm/LICENSE` in full:

- fdlibm: Copyright © 1993–2004 by Sun Microsystems, Inc. All rights reserved. "Permission to use, copy, modify,
  and distribute this software is freely granted, provided that this notice is preserved."
- V8: Copyright 2016 the V8 project authors. All rights reserved. BSD 3-Clause licence (source and binary forms
  keep the copyright notice, the three conditions and the disclaimer; the names of Google and of the contributors
  are not used to endorse products).

**musl libc 1.2.4, math functions** (`native/third_party/musl-math/`: the sources of Emscripten 3.1.50's musl, every
global name prefixed with `cl_musl_`; `native/third_party/cl/libm.h` is the part of musl's `src/internal/libm.h`
these files need, adapted): Copyright © 2005–2020 Rich Felker, et al. MIT licence
(`native/third_party/musl-math/COPYRIGHT`). Single files carry their own notices, which stay in the files:

- Copyright © 1993 by Sun Microsystems, Inc. All rights reserved. ("Permission to use, copy, modify, and distribute
  this software is freely granted, provided that this notice is preserved."), from FreeBSD's msun: `acos.c`,
  `asin.c`, `atan.c`, `atan2.c`, `cos.c`, `__cos.c`, `log10.c`, `__rem_pio2.c`, `__rem_pio2_large.c`, `sin.c`,
  `__sin.c`, `tan.c`.
- Copyright 2004 Sun Microsystems, Inc. All Rights Reserved. (the same permission): `__tan.c`.
- Copyright © 2018, Arm Limited. MIT licence (from Arm's Optimized Routines): `exp.c`, `exp_data.c`, `exp_data.h`,
  `log.c`, `log_data.c`, `log_data.h`, `log2.c`, `log2_data.c`, `log2_data.h`, `pow.c`, `pow_data.c`, `pow_data.h`.
- `__math_divzero.c`, `__math_invalid.c`, `__math_oflow.c`, `__math_uflow.c`, `__math_xflow.c` and the parts taken
  into `cl/libm.h` have no notice of their own; musl's `COPYRIGHT` covers them.

## 2. The script runtime of the browser game (`packages/script-host/`)

`packages/script-host/src/view.generated.wasm` is a compiled program that is part of this repository: the
WebAssembly runtime of the npm package **wasmoon 1.16.0** (`dist/glue.wasm`), unchanged in its instructions and
data, with a reader appended that `packages/script-host/src/view-wasm.ts` emits
(`packages/script-host/scripts/native-reader.md`). The browser client and the Node server load it. What it contains:

- **wasmoon 1.16.0**: Copyright © 2023 Gabriel Francisco. MIT licence (`packages/script-host/scripts/LICENSE.wasmoon`).
- **Lua 5.4**, which wasmoon compiles to WebAssembly: Copyright © 1994–2022 Lua.org, PUC-Rio. MIT licence
  (`packages/script-host/scripts/LICENSE.lua`).
- **Emscripten's runtime**, with which wasmoon is built, including its allocator emmalloc (wasmoon's build selects
  it): Copyright © 2010–2014 Emscripten authors; emmalloc Copyright 2018 The Emscripten Authors. Available under the
  MIT licence and the University of Illinois/NCSA Open Source License
  (`packages/script-host/scripts/LICENSE.emscripten` holds both).
- **musl libc**, Emscripten's C library, of which the runtime links the functions Lua calls: Copyright © 2005–2020
  Rich Felker, et al. MIT licence, with the notices of single files (Sun Microsystems, Arm Limited and others) that
  `packages/script-host/scripts/COPYRIGHT.musl` lists.
- **LLVM compiler-rt builtins**, the arithmetic helpers Emscripten links: Copyright © 2009–2019 by the contributors
  listed in LLVM's CREDITS.TXT. Apache License 2.0 with LLVM exceptions; older parts under the University of
  Illinois/NCSA Open Source License and the MIT licence (`packages/script-host/scripts/LICENSE.compiler-rt`).

The published wasmoon package does not record the Emscripten version it was built with. The licence texts here are
those of Emscripten 3.1.50, the version whose C library the C++ game's math was matched against (section 1).

## 3. Fonts (`art/ui/fonts/`)

Unchanged files of the projects' releases (`art/ui/fonts/README.md` has the sources and checksums). They keep the
SIL Open Font License; the reservation of rights on Cyberlane's assets (`LICENSING.md`) does not apply to them.

- **Inter 4.1**: Copyright © 2016 The Inter Project Authors (https://github.com/rsms/inter). SIL Open Font
  License 1.1 (`art/ui/fonts/inter/LICENSE.txt`).
- **JetBrains Mono 2.304**: Copyright 2020 The JetBrains Mono Project Authors
  (https://github.com/JetBrains/JetBrainsMono). SIL Open Font License 1.1 (`art/ui/fonts/jetbrains-mono/OFL.txt`,
  `AUTHORS.txt`).

## 4. "Hash without Sine" by David Hoskins

Source: https://www.shadertoy.com/view/4djSRW. Taken over: the hash functions with the constants 0.1031, 0.1030,
0.0973 and 33.33, in GLSL in `packages/client/src/game/holoPatterns.ts` (`hash12`) and
`packages/client/src/game/world/pavingStock.ts`, in HLSL in
`unreal/Cyberlane/Source/CyberlaneFx/Shaders/Shared/Holograms.ush` and in the material code of
`unreal/Cyberlane/Build/make_figure_toon.py`, `make_fog_of_war.py`, `make_ground.py`, `make_street_life.py` and
`make_wear.py`. The source's notice:

```
// Hash without Sine
// MIT License...
/* Copyright (c)2014 David Hoskins.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.*/
```

## 5. Regular hexagon distance function by Inigo Quilez

Source: the article "2D distance functions", https://iquilezles.org/articles/distfunctions2d/, entry "Regular
Hexagon - exact" (`sdHexagon`). Taken over: that function, as `sdHexagon` in
`packages/client/src/game/holoPatterns.ts` and as `sdHex` in `packages/client/src/game/world/nodeHalo.ts`. The
Unreal shaders compute their hexagons in a form of their own.

The article's code carries no notice of its own. The author licenses it on the index of his articles
(https://iquilezles.org/articles/): "all technical code snippets you'll find are under the MIT license". The MIT
licence with the author as copyright holder:

```
Copyright (c) Inigo Quilez

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of
the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

## 6. Published methods, written anew here

Named so that their origin can be followed; no code was copied and no licence condition applies.

- **Mulberry32**, a 32-bit seeded generator by Tommy Ettinger, dedicated to the public domain: `packages/sim/src/math/prng.ts`,
  `packages/client/src/game/world/random.ts`, `native/sim/math/prng.cpp`, `native/client/world/random.cpp`.
- **Interleaved gradient noise**, the dither formula Jorge Jimenez published ("Next Generation Post Processing in
  Call of Duty: Advanced Warfare", 2014): `packages/client/src/game/render/streetBloom.ts`.

## 7. What is fetched at build time and is not in this repository

- The TypeScript game's dependencies are installed by npm from `package-lock.json`, which lists every package with
  its version and licence: three and its types (MIT), ws and its types (MIT), @simplewebauthn/server (MIT), vite
  (MIT), typescript (Apache 2.0), wasmoon (MIT) and what they depend on. A built client or server carries the
  notices of the packages bundled into it.
- Unreal Engine, with the third-party libraries Epic delivers with it (SDL3 among them, which the Linux client
  links), is used under Epic Games' licence for the engine. `LICENSING.md` says how that fits with the code's
  licence.
