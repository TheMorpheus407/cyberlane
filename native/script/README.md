# native/script

The script host on native Lua: what `packages/script-host` is, with Lua linked directly instead of compiled to
WebAssembly. The design, file by file, what is kept, what differs and why: `port/design/port-host.md`.

| File | What | State |
|---|---|---|
| `vm.h/.cpp` | one Lua state: allocator with its limit, the count hook and the budget, compile, call, the host function | written, frozen |
| `reader.h/.cpp` | the view reader: packets into fresh tables through the C API, as the WebAssembly reader built them | written, frozen |
| `codec.h/.cpp` | the packet format and the interning of texts | written, frozen |
| `env.h/.cpp` | text to bytes and back (lossy as TextDecoder), the clock | written, frozen |
| `stdlib.h`, `stdlib.generated.cpp`, `embed.py` | the prelude, the API, the helper library and the runtime fingerprint, embedded from `packages/script-host/lua` | generated (`python3 native/script/embed.py --check`) |
| `schema.h` | the description of the view; the body is translated | declared, frozen |
| the rest | `control`, `draw`, `sha256`, `index` by rule; `package`, `host`, `node` by design | translated |

Lua is `native/third_party/lua` (the commit wasmoon 1.16.0 builds) with musl's math, the WebAssembly states' string
hash seed and a deterministic sort pivot (`native/third_party/cl/cl_luaconf.h`). How the Lua state is held against
the TypeScript host: `native/tests/script/vm.test.cpp` replays traces written by `native/tests/script/lua/trace.ts`;
`native/tests/script/lua/all.sh` does it for every script stream of the oracle.
