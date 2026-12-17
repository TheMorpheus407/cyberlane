# Rebuilding the public C API view reader

`src/view-wasm.ts` emits a schema reader and appends it to the installed wasmoon runtime. The extension
creates fresh ordinary Lua tables using only functions already exported by wasmoon's public Lua C API.
It never reads or writes a Lua object through a pointer. There are no Lua struct offsets, value tags,
record templates, raw node copies, layout probes, replacement allocators or native geometry helpers.
The Lua decoder in `src/schema.ts` remains the test oracle and the diagnostic fallback.

From the repository root, using the already installed Node and workspace dependencies:

```
node packages/script-host/scripts/embed-encoder.ts
node packages/script-host/scripts/embed-wasm.ts
node packages/script-host/scripts/embed-lua.ts
```

Each generator accepts `--check` and compares its complete output. No compiler, download or new dependency
is needed. The upstream interpreter is the installed wasmoon 1.16.0 `dist/glue.wasm`; its existing instructions,
imports, exports and data segments are preserved. Its MIT licence is in `scripts/LICENSE.wasmoon`; the runtime it embeds (Lua, and Emscripten's C runtime with its
allocator) keeps the licences in `scripts/LICENSE.lua`, `scripts/LICENSE.emscripten`, `scripts/COPYRIGHT.musl` and
`scripts/LICENSE.compiler-rt` (`THIRD_PARTY_NOTICES.md` at the repository's root says which part is which).
Node regenerates and compares the artifact before loading it. Workers transform the embedder's existing
`wasmUri` in memory. The emitted artifact's hash participates in the native variant's library hash.

## Calling convention and ownership

The native closure is private to the trusted prelude. Its four arguments are the host packet, the one-based
body position, the rooted string pool and the weak table identifying empty generic maps. It returns a new
view and the next one-based packet position. The wire format and packet header remain unchanged. Scripts
cannot call the decoder or supply arbitrary bytes; packets come from the host's checked encoder.

The closure's one integer upvalue points to host-owned NUL-terminated schema field names. Decoder functions
use four parameters: Lua state, packet pointer, zero-based packet offset and field-name buffer pointer.
Recursive calls return the next offset and leave their new value on the Lua stack. The only memory loads
read the packet, whose Lua string is rooted for the entire protected call. All table access, string access,
allocation and writes go through Lua's API, including its garbage-collector barriers. Generic map keys use
`lua_rawset`, preserving embedded NUL bytes; known schema names use `lua_setfield`.
Generic arrays start empty and receive sequential `lua_rawseti` writes like the Lua oracle: preallocation
can change the `#`/`rawlen` border for arrays with nil holes. Schema lists have non-nil items and reserve space.

The transformation depends on standard WebAssembly binary sections, wasmoon's exported C API signatures
and its single extensible function table. It locates functions by export name, rejects unsupported
imports/table shapes, appends types/functions/code and one table entry, and leaves existing indices intact.
Porting Lua needs a compatible exported API or an update to that adapter. `lua_Integer` is i64 and
`lua_Number` is f64 in this dependency. The adapter does not claim to accept every Emscripten build.

## Debugging and measurement

`CYBERLANE_LUA_VARIANT` is read for each fresh Node runtime:

| Value | Runtime and view handling |
| --- | --- |
| `baseline` | Original wasmoon, original JavaScript encoder and exact main-branch Lua prelude |
| `pure` | Original wasmoon, generated JavaScript encoder, generational GC and early host-reference release |
| `native` (default) | Pure improvements plus this public C API reader |

Existing runtimes keep the variant with which they were created. Browsers use the default. The switch is a
host debugging setting and is never exposed as a script operation. Packet crossing, fresh-table semantics,
memory cap, instruction limit and count-hook grain stay the same. Native construction executes no Lua VM
instructions; the instruction statistics therefore exclude that construction work.
