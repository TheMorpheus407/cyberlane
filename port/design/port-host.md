# port-host: the transport, the script host on native Lua, the match server

The design of `native/net`, `native/script`, `native/server`, their tests under `native/tests/{net,script,server}` and
`native/third_party` (protocol 9). Which target file is of which kind is in `port/manifest.json` (the entries with
`designed_by: port-host`); this text says why.

Kinds: **rule** (translated by `port/guide.md`), **hand** (written by hand), **design** (translated by the guide with
the differences its section below lists), **dropped** (with the reason).

## How each piece is checked

| Piece | Checked by |
|---|---|
| `native/net` | `native/tests/net/transport.test.cpp` (11 tests, Clang, GCC, address and UB sanitizers); `native/tests/net/proof/` against the TypeScript side: 21 cases of `ws` clients the same against `ws`/`node:http` and against `native/net`; the C++ client playing the TypeScript match server in protocol 8 and 9 (1v1 Backstreet, 4v4 District, sixty views each); cross-compiled and linked for Windows (x86-64, `zig c++` with mingw), not run there |
| `native/third_party` (Lua at the commit of wasmoon 1.16.0, musl's inexact math) | built with the rest |
| Lua state, view reader (`native/script/vm`, `reader`) | `native/tests/script/vm.test.cpp` replays traces of the TypeScript host at the level of its Lua state: every call gives the same text and the same instruction count. Committed: 17 snippets and one script seat (bot-needle, 150 windows). On the build machine: all 18 script seats of the oracle's first set (`native/tests/script/lua/all.sh`, up to 1200 windows each), every call the same |
| `codec`, `env`, declarations of `schema` | through the traces (the packets are the TypeScript host's; the reader reads them as the WebAssembly reader did) |
| the rest of `script` | its translated tests; the streams of the oracle through the whole host: `replay --stream` |
| the accounts client (`native/server/accounts`) | `native/tests/server/accountsClient.test.cpp` against a stand-in of the service on `native/net` (routes, secret, shapes, failures) |
| the rest of `server` | its translated tests, which start a server and talk to it over sockets (form below) |

## native/net: the transport, once

Not a translation: Node's `ws`, `node:http` and timers have no C++ counterpart in the repository, and the four users
(server, built-in bots, league tools, client) need one transport. Written by hand; the headers are in the terms of the
guide (numbers `double`, objects `base::Ref`, callbacks `base::Fn`), so that translated code calls them like any
other declaration, and the names are those of `ws` and of Node so that a design can say "as in TypeScript".

| File | Job |
|---|---|
| `loop.h/.cpp` | One loop per thread on `poll` (`WSAPoll` on Windows): sockets, timers ordered by time and creation, immediates, the interrupt (SIGINT/SIGTERM, Ctrl+C) through a wake-up pipe. `setTimeout`, `setInterval`, `clearTimeout`, `unref`, `setImmediate` as in Node (a delay below 1 ms is 1 ms; a late interval does not run twice). `run` (until nothing keeps it going or `stop`), `runUntil(done, ms)` (how `await` is written in tests and tools), `runFor`, `runOnce(ms)` (for a host with its own frame loop: the Unreal client) |
| `url.h/.cpp` | `ws`, `wss`, `http`, `https` addresses: host, port (default by scheme), path, IPv6 in brackets |
| `websocket.h/.cpp` | RFC 6455 for both ends with the behaviour of `ws` where the RFC leaves room: the close handshake and its 30 s timeout, close codes of protocol errors (1002), bad UTF-8 (1007), too large (1009), automatic pong, `terminate` (1006), "Unexpected server response: 403", "socket hang up", "WebSocket was closed before the connection was established". Text frames are checked to be UTF-8. No compression (the TypeScript server switches it off), no extensions, no subprotocols |
| `http.h/.cpp` | An HTTP/1.1 server: requests read whole (Content-Length or chunked), kept-alive connections, limits on head (16 KiB, 431) and body (1 MiB, 413), the upgrade handed to the handler (`accept`, `refuse`, `destroy`, as `wss.handleUpgrade` and `socket.end`), a broken handshake answered 400 as `ws` does. A client: `fetch` (callback) and `awaitFetch` (runs the loop) |
| `stream.h/.cpp`, `detail.h`, `platform.cpp`, `text.cpp` | the inside: a TCP connection with its buffers, BSD sockets and Winsock, SHA-1 and base64 of the handshake, UTF-8 checking |

Decided:
- **One thread, one loop.** As in Node; base's reference counts are not atomic. A program that needs the network on
  another thread runs a loop there and passes plain data across.
- **No TLS yet.** The match server sits behind the operator's reverse proxy (it takes `--trust-proxy`), so it never
  needs TLS. The game client does, to reach a public server over `wss://`. `connect` refuses `wss://` and `https://`
  with an error that says so. TLS goes into `stream` (OpenSSL on Linux, SChannel on Windows, or the OpenSSL Unreal
  ships) without changing a header. Open.
- **Name lookup blocks** inside `connect` and `fetch` (`getaddrinfo`). Fine for the server (local service) and the
  tools; the client should resolve on another thread or keep it short. Open.
- **The proof programs** (`native/tests/net/proof/*.cc`) end in `.cc` so that the main build, which links every `.cpp`
  below `native/tests/<module>` into its tests, leaves them alone.

## native/third_party

| Directory | What | Licence |
|---|---|---|
| `lua/` | Lua at `be908a7` of github.com/lua/lua, the commit wasmoon 1.16.0 builds (34 commits after 5.4.4, 20 before 5.4.5; `lua.h` says 5.4.5), every file wasmoon compiles | MIT (`lua/LICENSE`, from `lua.h`) |
| `musl-math/` | the inexact double functions Lua calls (`sin cos tan asin acos atan atan2 exp log log2 log10 pow` and their helpers) from musl 1.2.4 as emscripten 3.1.50 ships it, every global name prefixed `cl_musl_` | MIT (`musl-math/COPYRIGHT`) |
| `cl/` | ours: `cl_luaconf.h`, `cl_musl_math.h`, the part of musl's `libm.h` those files need | ours |
| `vendor.sh` | how both were made from their sources, so that it can be done and checked again | |

Lua is compiled as C++ (it is written for that): its errors are then exceptions and unwind the host's C++ frames (the
count hook, the view reader, the host function) properly instead of jumping over them. musl's files stay C. One change
to Lua's sources: three lines at the end of `luaconf.h` include `cl_luaconf.h`, which sets what makes this Lua behave
as the WebAssembly one the scripts were written against:

- **The string hash seed.** Lua seeds its string hashing from the clock and three addresses. The TypeScript host
  pinned the clock and ran each script in a fresh WebAssembly instance, so every state there had the same seed,
  `0xa22245bf` (read from the `global_State` of such a state). With it, strings hash as there, and `pairs` walks a
  table with string keys in the same order. Proven by the traces (the order of 60 tables of string keys, and every
  command a script built from a table).
- **musl's math.** The WebAssembly Lua computed `math.sin`, `math.cos`, `^` and the rest with musl (no JavaScript
  math is imported); glibc and the Windows C library round some results differently in the last bit, and
  `dodge.lua` builds its directions from `math.cos`/`math.sin`. Native Lua calls musl's code, compiled without
  contraction and fast-math: the same bits on Linux and Windows. Proven by the traces (800 random arguments through
  fifteen functions, printed with `%a`).
- **`table.sort`'s pivot.** For a partition of more than 100 elements that comes out unbalanced, Lua takes a pivot
  from `clock()` and `time()`: in the WebAssembly build the number of comparisons, and so a script's instructions,
  varied from run to run. Here the "random" part is 0. The only behaviour that differs on purpose, and it makes the
  host deterministic where the TypeScript one was not.

## native/script: the script host on native Lua

What the TypeScript host was: a Lua 5.4 state inside a WebAssembly instance, reached through the raw C API from
JavaScript (`vm.ts`), fed with byte packets that a schema-driven encoder wrote (`codec.ts`, `schema.ts`) and that a
reader assembled into the WebAssembly module turned into tables (`view-wasm.ts`, the "native" variant), behind a
sandbox written in Lua (`lua/host/prelude.lua`, `api.lua`, the library `lua/lib/*.lua`), with levels, switches and the
hand's priority enforced on what the script queued (`control.ts`), packages checked, hashed and locked
(`package.ts`, `sha256.ts`), and in the browser a Web Worker around it (`worker.ts`).

What it is here: the same, with Lua linked directly. Everything a script can observe is kept: the Lua version and
build, the libraries opened and the sandbox the prelude makes of them (the prelude, API and library are the same
Lua text), the packet format and the tables the reader builds (sizes, field order, integer and float subtypes), the
instruction count of the hook and its errors, the memory limit and its errors, the time limit, the host function and
its replies. Proven at the level of the Lua state by the traces (above). What a script can observe that differs:
`collectgarbage("count")` and the memory a script reaches its limit with (objects are larger with 64-bit pointers,
at most twice as large; the allocator counts a native byte as half a byte of the limit, so nothing that fitted in
the browser is refused here and a recursion still ends in "stack overflow" before "memory", as the sandbox's tests
expect; a script that lived on lists of numbers or long texts gets up to twice the room), `tostring` of a table or function and the order of `pairs` over tables keyed by tables or functions
(addresses; the README of the script host already says no result may depend on it), and `table.sort`'s pivot (above).

The view packet stays: it is the interface between the host and the prelude's Lua code, whose instructions are
counted, so keeping it keeps the counts; and it costs little natively.

| Source (`packages/script-host/src`) | Target (`native/script`) | Kind | How it is checked |
|---|---|---|---|
| `vm.ts` | `vm.h/.cpp`, `viewDecoder.cpp` | hand | traces (the tests hand the reader the schema TypeScript read with, so they need no `schema.cpp`) |
| `view-wasm.ts` | `reader.h/.cpp` | hand: the reader in C++, the same Lua C API calls in the same order | traces |
| `codec.ts` | `codec.h/.cpp` | hand: `DataView` and `TextEncoder.encodeInto` have no rule; the bytes are the same | traces (packets), `api.test` |
| `env.ts` | `env.h/.cpp` | hand: `utf8Encoder()->encode`, `utf8Decoder()->decode` (lossy as TextDecoder), `nowMs` | traces (error texts) |
| `schema.ts` | `schema.h/.cpp` | rule | `schema.test`, traces (reader), streams |
| `control.ts` | `control.h/.cpp` | rule | `control.test` |
| `draw.ts` | `draw.h/.cpp` | rule | `draw.test` |
| `sha256.ts` | `sha256.h/.cpp` | rule | `package` hashes in the streams' headers |
| `package.ts` | `package.h/.cpp` | design (below, "package") | `sandbox.test`, the hashes |
| `host.ts` | `host.h/.cpp` | design (below, "host") | the oracle's streams, the host's tests |
| `node.ts` | `node.h/.cpp` | design (below, "node") | tests that load packages |
| `index.ts` | `index.h/.cpp` | rule (passes names on) |  |
| `stdlib.generated.ts` (not in the manifest) | `stdlib.h`, `stdlib.generated.cpp` | hand: generated from `packages/script-host/lua/` by `native/script/embed.py` (`--check` fails when stale) | the library hash |
| `native-fingerprint.generated.ts` | the constant `NATIVE_RUNTIME_HASH` in `stdlib.h` | hand | the library hash |
| `encoder.generated.ts` |  | dropped: a faster copy of `schema.ts`'s encoder for V8; natively `encodeView` is fast enough and is the one encoder |  |
| `native-runtime.ts` |  | dropped: loads and patches the WebAssembly module |  |
| `performance.ts` |  | dropped: switches between the three WebAssembly variants; there is one form here (the "native" one: the reader builds the view, the prelude has the native variant's three lines) |  |
| `worker-entry.ts` |  | dropped: the entry of a Web Worker |  |
| `worker.ts` |  | dropped: a Web Worker existed so that a slow script could not freeze the page and could be killed. Natively the host's own time limit (`millisecondsPerWindow`, looked at every 1000 instructions) ends a slow window, and a window of the example scripts takes well under a millisecond. The client runs the host where it runs its per-window work; a thread of its own can be put behind the same calls later if measurements ask for it |  |

### host (design)

Translate `host.ts` by the guide, with these differences (all from WebAssembly or from `async`):

- `createRuntime`, `createScriptHost` and `LuaRuntime` are synchronous: `createRuntime()` makes the `LuaVm` with
  `LuaVm::create(base::make<VmOptions>({.memoryBytes = DEFAULT_LIMITS()->memoryBytes}))`.
- There is one variant. Leave out `hostVariant`, `preludeForVariant` and the import of `encoder.generated.ts`;
  `this.encodeView` is `schema.h`'s `encodeView`, the prelude is `PRELUDE_SOURCE` (already the native variant's text,
  `stdlib.h`), and the prelude is called with `{ ref: vm.viewDecoder() }` as its third argument.
- `libraryHash()` hashes exactly what the TypeScript native variant hashed: `PRELUDE_SOURCE`, `API_SOURCE`,
  `NATIVE_RUNTIME_HASH`, then the library sorted by name, each part as `length + ":" + text`, joined by `"\n"`; so a
  package locks to the hash it had in the browser (`lock` and the streams' `hash` agree). The constant names the
  runtime a package's behaviour was fixed with; it changes when the Lua build or the library changes.
- `vm.call(...)` takes `base::Array<CallArg>`; `{ ref: x }` is `base::make<CallRef>({.ref = x})`. `CallResult` is one
  record (`ok`, `value`, `kind`, `message`), so `if (result.ok)` is `if (result->ok)` and `result.kind` is
  `*result->kind`.
- `JSON.parse(text)` of the script's output and of host function arguments is `base::Json::parse`; the output is read
  as `base::Json` (`out["c"]`, `out["l"]`), commands are checked with `isWellFormed` on the JSON and then parsed into
  `sim::Command`. `fixBuild` works on the JSON.
- `onWindow` takes the typed `sim::PlayerView`; `encodeView` and `encodeBuilds` take its JSON form
  (`base::toJson(view)`), `hostEvents` and `makeGateView` the typed one.
- `Object.isFrozen(pkg)` in `isLocked`: `LockedPackage` is its own type here; `HostOptions.package` is
  `base::Union<ScriptPackage, LockedPackage>` and `isLocked` is `is<LockedPackage>()`.
- `Partial<HostLimits>` is a record `HostLimitsPatch` with every field `base::Opt<double>`; the merge is field by field.
- `deliver`'s parameter (a ping, a team message or a key) is a record `DeliveredEvent` with `type`
  (`CL_ENUM(DeliveredEventType, ping, say, key)`) and the optional fields of the three.
- Errors caught as `err instanceof Error ? err.stack ?? err.message : String(err)` are `e.message()`.

### package (design)

Translate by the guide; the manifest and the files of a package come from outside (a player's download), so they are
checked as untyped data: `ScriptPackage.manifest` is `base::Json` and `files` is `base::Json` (an object of texts), and
every `typeof m.x !== "string"` is `!m["x"].isString()`. `LockedPackage` holds the typed `ScriptManifest` made after the
checks passed (`base::parse<base::Ref<ScriptManifest>>`). `Object.freeze` and `deepFreeze`: the value itself (guide).

### node (design)

Translate by the guide's table of `base/host.h`: `existsSync` is `base::fileExists`, `readFileSync` is
`base::readTextFile`, `readdirSync` is `base::readDir` (sorted already), `statSync(p).isDirectory()` is
`base::isDirectory`, `join(a, b)` is `a + "/" + b`, `dirname(x)` the part before the last `/`. `SCRIPTS_DIR` is
`base::contentPath("scripts")`.

### The tests of script

They call the host as the client does (`createScriptHost`, `onWindow`, `haltReason`, `stats`, `setSwitch`,
`setPaused`, `noteManual`, `controlState`, `deliver`, `hash`, `level`, `lock`), awaiting only the host's creation, which
is synchronous here (guide: an `async` test is a plain one). They translate by rule once `host.h` and the sim test
support they import (`packages/sim/test/helpers.ts`, `programs.ts`) exist; some also need `loadScript` (node), the
bots (`BUILDS`, `UPLINK`, `createBot`) and `scripts/docs.ts`.

| Test | Kind | Note |
|---|---|---|
| `helpers.ts` (support) | rule | `hostFor`, `bareHost`, `play`, ... become synchronous; its dynamic `import()` is a plain include |
| `api`, `assist`, `control`, `dodge`, `draw`, `information`, `innate-uplink`, `keys`, `library`, `tutorial` | rule | `tutorial` reads `docs/scripting/tutorial.md` with `base::readTextFile(base::repoPath(...))` |
| `sandbox` | design | by rule, except the test that changes `process.argv[1]` and compares addresses: it guarded the WebAssembly instance's environment and is left out (its name is not in `port/oracle/testnames/script/sandbox.test.txt`). Its bounds hold natively (instructions of a 20,000-step loop between 40,000 and 45,000; the time limit; memory peaks under the limit) |
| `schema` | design | by rule, except "an event type the host does not know still reaches the script" (a typed view cannot hold an event of an unknown type here: the protocol decides what becomes of one, the host never sees it) and "the generated library is current" (it reads `src/stdlib.generated.ts`): natively `python3 native/script/embed.py --check` and the test "the embedded prelude, API and library are what the TypeScript host loaded" do that job |
| `reference` | dropped | it checks `scripts/docs.ts`, the TypeScript tool that writes `docs/scripting/api.md` from the Lua comments; tool and test stay TypeScript until `packages/` is retired (open: the reference's generator after that) |
| `view` | dropped | it compares the three WebAssembly variants and their generated artifacts; the traces are its native counterpart |
| `worker` | dropped | the Web Worker (above) |

## native/server: the match server as a plain program

The TypeScript server is one Node process: HTTP (health, the account API, the built client's static files), the
WebSocket, sessions, rooms with their matches, the loading gate of protocol 9, and, with `--accounts-db`, the account
service with its database inside. Here it is the program `cyberlane_server` (the name the shipping scripts expect, which
ship it with the game; it takes `main.ts`'s options and ends cleanly on SIGTERM and SIGINT), built on `native/net`,
running everything on one loop as Node did. What changes:

- **Static files and their compression are dropped.** They served the browser client, which goes. The server answers
  `/healthz`, its internal routes and, without accounts, `/api/info` and `/api/session` with
  `{"accounts":false,"signedIn":false}` as before; every other path is 404 with the old text.
- **The account API moves out.** `api.ts` serves the players' account API (passkeys, sessions, history, presets) from
  `AccountService`. It belongs to the accounts service, which stays a TypeScript web service: `api.ts` moves to
  `packages/accounts` with a program of its own (open, see the end). The match server keeps everything that needs the game
  connection (tickets on `hello`, the queue and parties, the booking of queue matches) and asks the service for the
  rest (next section).
- **Timers are `native/net`'s,** through the `MatchClock` seam where the TypeScript had it (matches, the loading gate),
  so that tests still move a `ManualClock`.

| Source (`packages/server/src`) | Target (`native/server`) | Kind | Note |
|---|---|---|---|
| `index.ts` | `index.h/.cpp` | rule | passes names on |
| `loading.ts` (protocol 9) | `loading.h/.cpp` | rule | only the `MatchClock` seam of `match.h` |
| `match.ts` | `match.h/.cpp` | design ("match") |  |
| `session.ts` | `session.h/.cpp` | design ("session") |  |
| `room.ts` | `room.h/.cpp` | design ("room") |  |
| `catalog.ts` | `catalog.h/.cpp` | design ("catalog") |  |
| `matchlog.ts` | `matchlog.h/.cpp` | hand | appends lines to a file: platform code (`std::FILE`), the rest as the TypeScript |
| `queue.ts` | `queue.h/.cpp` | hand | the queue on the accounts client (next section): proposals and bookings answer later |
| `server.ts` | `server.h/.cpp` | hand | the security boundary and the async `hello`; plan below |
| `main.ts` | `main.h/.cpp`, the program `cyberlane_server` | design ("main") |  |
| (new) | `accounts.h/.cpp` | hand | what the match server asks the service: HTTP and JSON over `net::fetch`; written and tested |
| `api.ts` |  | dropped | moves with the accounts service (above) |
| `static.ts`, `staticCompression.ts` |  | dropped | the browser client's files |

### match (design)

By the guide, with: `MatchClock` is a class of pure virtual methods whose handles are `base::Ref<net::Timer>`
(`setTimeout(base::Fn<void()> fn, double ms)`, `clearTimeout(base::Ref<net::Timer> handle)`, `now()`); `REAL_CLOCK` is
`base::Ref<MatchClock> REAL_CLOCK()` over `net::setTimeout`, `net::clearTimeout` and `net::now`; `timer: unknown` is
`base::Ref<net::Timer>` (null for none); `performance.now()` is `base::nowMs()`; `cloneJson` is `base::deepClone`; the
arrow field `loop` is a private method handed over as `[self = base::self(this)] { self->loop(); }`. The timer's
function must hold the object, here and in `LoadingGate` (which is a `base::Self` for that): a match that ends inside
its own tick is let go by its room while `loop()` still runs, and a JavaScript object lives on there. (The first
version of this note said `[this]`; the address sanitizer found the use after free at the end of the first match
`cyberlane_server` played to its end.)

### session (design)

By the guide, with: `socket: WebSocket | null` is `base::Null<base::Ref<net::WebSocket>>` and the `ws` calls keep their
names (`readyState()`, `send`, `bufferedAmount()`); `graceTimer` is `base::Null<base::Ref<net::Timer>>`; `account` is a
record `SessionAccount { id, sessionRef }`, nullable. `connected` is a method.

### room (design)

By the guide, with: `stamp(new Date())` (local time for log file names) reads the time with `std::time` and
`localtime_r`/`localtime_s` (the one platform call of the file, allowed there); `join(dir, name)` is `dir + "/" + name`;
`services.clock ?? REAL_CLOCK` is `services->clock.has() ? *services->clock : REAL_CLOCK()`.

### catalog (design)

By the guide, with: `readFileSync(join(dir, "modes.json"))` is `base::readTextFile(dir + "/modes.json")`; `CONTENT_DIR`
(league) is `base::contentPath("")` without the trailing slash; `loadContent` is league's.

### main (design)

`main.ts` has two parts: `accountOptions(args)` and `main()`. The options of the C++ server are `main.ts`'s
(`--port`, `--host`, `--log-dir`, `--no-log`, `--trust-proxy`, `--queue-modes`, `--rated-queue`, `--no-queue-bots`),
with the accounts options replaced by those of the seam: `--accounts-url <http://host:port>` and
`--accounts-secret-file <file>` (the secret is not on the command line, where `ps` shows it); `--accounts-db`,
`--origin`, `--rp-id` and the rest go to the accounts service's program. `--origin` stays on the match server as the
list of web origins allowed to open the WebSocket (`allowedOrigins`). `--static` is refused with a sentence saying the
server no longer serves the client. `main()` starts the server, prints the same lines, and ends on `net::onInterrupt`
(SIGINT, SIGTERM) with `server->close()` and `net::stop()`, then runs the loop (`net::run()`). In C++ the file exports
`double runMain(base::Array<std::string> args)` in place of the unexported `main()` (declare it in `main.h`): it does
what `main()` does for these arguments and returns the exit code (0, or 1 after printing an error's message to
standard error with `base::consoleError`). Do NOT write `int main(int argc, char** argv)` and nothing with `argc`,
`argv`, `process`: the program's entry is `native/server/program.cc` (written by hand), which calls `runMain`. The
options: without `--accounts-url` `accountOptions` returns `base::none`; with it, it needs `--accounts-secret-file`
and returns `AccountsClientOptions` (`url`, `secret` = the trimmed text of that file). `ServerOptions` has no `staticDir`
and no `queue`; `--origin` values go into `allowedOrigins`. `--static` throws `base::Error("--static is gone: the
match server no longer serves the browser client")`.

### server (by hand)

`startServer(options)` binds before it returns (synchronous; `close()` too). The rest is `server.ts` translated, on
`net::createServer` and `Upgrade::accept` with the same checks in the same order (path, Origin, connection count; frame
size, the byte and the UTF-16 limit, the token bucket, `parseClientMessage`), with these changes:

- `randomBytes(18).toString("base64url")` and `randomInt` come from the operating system's random source (a small
  function of the file; tokens are not the rules, so `base` has no rule for it).
- **`hello` with a ticket is asynchronous.** The connection asks the service (`redeemTicket`) and holds every further
  frame of that connection (at most 16; more close it with 1008) until the answer; then `hello` continues where the
  TypeScript continued after `accounts.redeemTicket`, and the held frames are handled in order. A failed call is
  answered as an invalid ticket (`badTicket`), so the client gets a new ticket and tries again.
- **Liveness of account sessions** (`checkAccount`): the server keeps the sessions it proved; a session counts as
  alive until the service says it ended (`POST /internal/session-ended {ref, reason}` to the match server: the old
  `onSessionEnded` callback, with the same consequences: "expired" makes a guest, any other reason closes with 4001).
  The periodic sweep (`runHousekeeping`, every 60 s) asks `checkSessions` for all of them and closes or downgrades as
  before. The difference: an account deleted by the operator's command is noticed at the next sweep or notice, not at
  the next `hello`.
- `renamed` (from `api.ts`) arrives as `POST /internal/renamed {accountId, name}`.
- Internal routes answer only requests with the shared secret (`Authorization: Bearer`), else 404, as if they did not
  exist.
- `RunningServer.accounts` becomes the `AccountsClient` (null without accounts); tests that read the database directly
  use the service's routes instead (below).

### The tests of server

They start a server and talk to it over sockets; the form is below ("How the tests ... are written here") and is
used once in `native/tests/server/helpers` (by hand) and `clock` (rule).

| Test | Kind | Note |
|---|---|---|
| `helpers.ts` (support) | hand | `TestClient` on `net::connect`; `until`, `flush`, `opened` run the loop; written with protocol's declarations |
| `clock.ts` (support) | rule | `ManualClock` implements `MatchClock`; its handles are a small `net::Timer` of its own |
| `firstWave`, `information`, `loading`, `lobby`, `match`, `programs`, `purchaseSafety`, `robustness` | rule | `match` registers its spy bot by setting an entry of `BOT_TYPES()` (a shared record); `robustness` relies on the close codes and the `binary`/`tooLarge` errors that `native/net` gives as `ws` did (proven) |
| `accountHelpers.ts` (support) | design | `shortMatchContent` by rule; `startAccountServer` starts the accounts service's program (node) and a match server pointed at it; a test skips with a sentence where node or the program is missing |
| `accounts` | design | the WebSocket part (tickets, Origin) against the service's program; the HTTP part and the CLI stay with the service's own tests (dropped here) |
| `queue`, `review` | design | against the service's program; what read the database directly (`store.stats`, SQL) asks the service's routes; the tests of `review` on a request held open across a sign-out and on re-confirmation over HTTP test the account API and stay with the service (dropped here) |
| `presets` | dropped | only the account API (`/api/presets`) |
| `static`, `staticBuild`, `staticDev` | dropped | the browser client's files |

## The match server and the accounts service

The TypeScript server called `AccountService` in its own process, synchronously, and the service's SQLite database
answered at once. Here the service is another process, so every question is a request that answers later. What the
match server asks (`native/server/accounts.h`, `AccountsClient`; JSON bodies, `Authorization: Bearer <secret>`):

| Call | Replaces | When |
|---|---|---|
| `POST /internal/tickets/redeem {ticket}` -> `{accountId, displayName, sessionRef}` or 404 | `accounts.redeemTicket` | `hello` with a ticket (the connection's frames wait for it) |
| `POST /internal/sessions/check {sessionRefs, accountIds}` -> `{usable, existing}` | `accountUsable`, `accountExists` in the sweep | every 60 s (`housekeeping`), and before every look of the queue for the sessions in it |
| `GET /internal/queue/settings` -> `{botFillAfterMs}` | `service.cfg.matchmaking` | once at start, again when it failed |
| `POST /internal/queue/propose {mode, level, teamSize, now, tickets, botTypes}` -> `[proposal]` | `ratingOf`, `botRating`, `findMatches`, `tier` | every matchmaker tick, per mode with tickets |
| `POST /internal/matches {report}` -> `{changes by account id}` | `recordMatch` | at the end of a queue match; retried as before (five attempts) |

What the service tells the match server (`POST` to the match server's internal routes, same secret): a session that
ended (`/internal/session-ended {ref, reason}`) and an account that was renamed (`/internal/renamed {accountId, name}`).
The service is told where the match server is by its own configuration.

What differs, and why it is acceptable:
- **Ratings are read when the matchmaker looks,** not when a ticket enters the queue (the ticket kept them in
  TypeScript). A rating changes only when a match is booked, so the two differ only for a player whose last match was
  booked while they already waited.
- **A ticket's `hello` takes a round trip** to the service (local: about a millisecond); the client sees its `welcome`
  that much later and nothing else changes.
- **The matchmaker's decision is the service's,** as it was (`findMatches` is in `packages/accounts`); the match server
  only keeps who waits, the parties and the rooms.
- **If the service is down,** guests play as before, a ticket `hello` is answered `badTicket`, the queue keeps its
  tickets and tries again at the next tick, and a booking is retried as a failed database write was.

What the service needs for this (`packages/accounts`, open): a program of its own (`packages/accounts/src/main.ts`)
that serves `api.ts` (moved from `packages/server`) and the five internal routes above, calls the match server's two
routes, reads the shared secret from a file, and knows the match server's address. The native client needs the
service's address besides the match server's (open: from the server list, or from `welcome`, which would be a protocol
change).

## How the tests of script and server are written here

The rules the tests of `script` and `server` are written by, beside the section "Tests" of `port/guide.md`.
A test is one thread with one loop; where TypeScript awaited, the test runs the loop until what it waited
for has happened, and the server, every client and every timer of the test are served meanwhile, as Node serves them
while a promise is pending.

| TypeScript | here |
|---|---|
| `const server = await startServer({ port: 0, clock, log })` | `const auto server = startServer(base::make<ServerOptions>({...}));` (binds before it returns) |
| `await server.close()` | `server->close();` |
| `const c = await connect(server.wsUrl, "Ada")` | `const auto c = connect(server->wsUrl, "Ada");` (helpers: runs the loop until `welcome`) |
| `await c.until(() => c.room !== null, 5000, "room")` | `c->until([&] { return c->room != base::none; }, 5000, "room");` |
| `await c.flush()`, `await c.opened()` | `c->flush();`, `c->opened();` |
| `await sleep(50)`, `await new Promise((r) => setTimeout(r, 50))` | `sleep(50);` (helpers: `net::runFor(50)`) |
| `clock.advance(ms)`, `clock.stall(ms)` | the same (`ManualClock`) |
| `await Promise.all([connect(a), connect(b)])` | the calls one after the other: each runs the loop, so the others' sockets are served meanwhile |
| `new WebSocket(url)`, `ws.on("close", (code) => ...)`, `ws.send(buf, { binary: true })`, `ws.terminate()` | `net::connect(url)`, `ws->onClose([&](double code, std::string reason) { ... })`, `ws->sendBinary(bytes)`, `ws->terminate()` |
| `const res = await fetch(url, init)`, `await res.json()` | `const auto res = net::awaitFetch(url, base::make<net::FetchInit>({...}));`, `base::Json::parse(res->body)` |
| `await assert.rejects(() => f(), /x/)` | `test::throws([&] { f(); }, "x");` |
| `await createScriptHost(options)` | `createScriptHost(options)` (synchronous) |
| `t.after(() => server.close())` | at the end of the test body |

A client or socket that the test made can outlive the test (the loop holds an open socket): `TestClient`'s destructor
lets go of its handlers and terminates the socket, so that no callback reaches a test that has ended (found and fixed
in `native/net`'s own tests).

## Open

- **`queue.cpp`** (the queue on the accounts client) is not written; it needs the accounts service's program.
- **TLS** for `wss://` in the client (native/net, "Decided").
- **Windows:** the Lua build sets `/fp:precise /fp:contract-` for MSVC; musl's files are C99 with compound literals,
  which MSVC's C compiler accepts from VS 2019 16.8 (`/std:c11`); clang-cl takes them anyway.
- **The accounts service's program** and its internal routes; the client's knowledge of the service's address.
- **The reference's generator** (`scripts/docs.ts`) after `packages/` is retired.
- **The Lua sources** (`packages/script-host/lua`) move to `native/script/lua` when `packages/` is retired;
  `embed.py` reads them from there then.
