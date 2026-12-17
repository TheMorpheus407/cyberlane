# Lua traces

Recordings of the TypeScript script host at the level of its Lua state, frozen as of commit `3086bca`.
`../vm.test.cpp` replays them on native/script's `LuaVm`: every call has to give the same text, the same failure (kind
and message) and the same count of VM instructions.

| File | What it pins |
| --- | --- |
| `cases.jsonl.xz` | 18 snippets on a bare state: number subtypes and their text, the order `pairs` walks string keys in, musl's math, `string.format`, the instruction budget (loops, `pcall`, coroutines), the memory limit, errors (a text, a table, the runtime, the Lua and the C stack overflowing), `table.sort`, string functions, seeded random numbers, a chunk that does not compile |
| `stream-bot-needle.jsonl.xz` | seat 3 (`bot-needle`) of the recording `quick-backstreet-2v2-builds`, 150 windows through the real host: prelude, API, library, package, view packets and every host call with its reply; `vm.test.cpp` also holds the embedded prelude, API and library to the texts loaded here |
| `schema.json` | the view and the 24 events as the TypeScript host read them; the replay reads the view packets with it, independently of the native translation of the schema |

## Why they are not renewed

They record the WebAssembly Lua of the TypeScript host (the commit wasmoon 1.16.0 builds), and that host is frozen:
recording again has nothing new to record. The host's replies are part of the traces, so changes to the native host,
the rules or the content leave the replay alone; it holds only `LuaVm` (`native/third_party/lua` with
`native/third_party/cl/cl_luaconf.h`) to the WebAssembly state. When the native side departs from it on purpose
(another Lua, a changed prelude, API or library module), the comparison in `vm.test.cpp` is changed or dropped; a new
recording from the old host would only repeat the old behaviour.
