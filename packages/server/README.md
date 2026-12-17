# @cyberlane/server

The authoritative match server of milestone M2 (`docs/architecture.md`, section 9): rooms with codes, seat choice,
a real-time clock of 30 ticks per second with the mode's command windows, one filtered view per seat and window,
bots on free seats, command logs that `npm run replay` plays back. Node 22, WebSockets through `ws`.

## Running it

```
npm run dev                 # match server + Vite dev server for the client, prints the address (see packages/client)
npm run server              # match server only, ws://127.0.0.1:8787/ws
npm run build && npm start  # match server that also serves the built client: http://127.0.0.1:8787/
npm run replay -- packages/server/out/matches/<file>.log.jsonl
node packages/server/scripts/measure.ts --mode 4v4 [--bots programs]   # message sizes over a whole bot match
npm run perf [-- --seconds 10]   # speed against the real clock, with thresholds (on a quiet machine)
```

The tests do not measure the machine's pace. The match loop reads its time through `MatchClock` (server option
`clock`, real time by default); the tests hand in `test/clock.ts`, a clock they advance themselves, and check the
loop's rules against it (one tick per 1/30 s, one view per window, catch-up and dropped backlog). Whether the real
thing keeps pace (30 ticks and 10 views a second, matches faster than real time, a quick `--help`) is
`npm run perf`, which prints every measurement next to its threshold, exits with 1 if one is missed, and says when
the load average was too high for the numbers to count.

`src/main.ts` options: `--port 8787`, `--host 127.0.0.1`, `--static <dir>` (serve a built client),
`--log-dir <dir>` (default `packages/server/out/matches`, ignored by git), `--no-log`. The server binds to 127.0.0.1
unless told otherwise.

With accounts (M7, `docs/accounts.md`):

```
node packages/server/src/main.ts --static packages/client/dist \
  --accounts-db accounts.db --origin https://play.example.org [--rp-id example.org] [--trust-proxy] ...
npm run accounts -- backup --db accounts.db --out backup.db     # and status, verify, restore, prune, migrate, ...
npm run accounts:demo                                           # a local server with accounts and the try-out page
```

`--accounts-db` turns on the account interface under `/api/`, tickets in `hello`, parties and queues; the full
option table is in `docs/accounts.md`, section 7. Without it the server is the server of M2: guests and rooms.

## Layout

```
src/server.ts     HTTP and WebSocket, connections, rate limits, sessions, message dispatch, startServer()
src/room.ts       a room: code, mode and map, members, seats, host, start, the match start message
src/match.ts      LiveMatch: world, real-time loop, window boundaries, bots, per-seat views, command log
src/session.ts    a player's session (survives a dropped connection), view encoder, traffic counters
src/matchlog.ts   command log writer in the runner's format (packages/league/src/log.ts)
src/catalog.ts    modes and maps from content/ (through the runner's loader)
src/static.ts     static files for `npm start`
src/staticCompression.ts  shared build/dev compression policy (Node brotli and gzip)
src/api.ts        (M7) the account interface over HTTP, /api/*: origin and content-type checks, the session cookie
src/queue.ts      (M7) parties and queues: who waits, the rooms the matchmaker proposes, booking their results
src/main.ts       command line
scripts/measure.ts  view message sizes over a bot match
scripts/perf.ts     npm run perf: speed against the real clock, with thresholds
test/clock.ts       ManualClock, the match clock the tests advance themselves
```

The message types, the input validation and the snapshot deltas live in `packages/protocol`.

## Static client delivery and reverse proxies

Build with `npm run build` and deploy the entire `packages/client/dist` directory, including originals and their
`.br`/`.gz` siblings. The Vite plugin `packages/client/scripts/delivery.ts` creates these after all assets have been
written, using only Node's codecs: Brotli quality 6 and gzip level 9. It considers HTML, JS, CSS, JSON, source maps,
SVG/text, WASM, GLTF/GLB, binary data and uncompressed BMP/TGA/HDR textures. Files below 1 KiB or above 256 MiB are
skipped; a sidecar is retained only if it saves at least 5% and 128 bytes. PNG/JPEG, WebP/AVIF, KTX2, audio and WOFF2
stay as authored. GLBs declaring Draco or either meshopt geometry extension are also skipped, including mixed
models; embedded PNG textures alone do not mark a GLB's geometry as compressed.

Clients always request the original URL, for example `/assets/hush-<hash>.glb`. The handler negotiates existing
sidecars from `Accept-Encoding`, honours quality values, wildcard and exclusions, and prefers br, then gzip, then
identity at equal quality. Without that header it sends identity; excluding every available representation gives
406. No request-time compression runs on the match server. World `?gz` imports now emit normal hashed `.glb` URLs
through a compatibility plugin; browsers decode the HTTP representation automatically. There is no separate
application-level gzip download path in new builds. Deploy the new client and handler together: the new handler
does not expose direct `.gz`/`.br` URLs from an old build.

Responses carry the original MIME type (including `model/gltf-binary`, `application/wasm`, `audio/ogg` and
`audio/mpeg`), `Content-Encoding` for compressed representations, `Vary: Accept-Encoding`, the selected body's
`Content-Length`, `Last-Modified`, a representation-specific weak ETag, and `X-Content-Type-Options: nosniff`.
Unknown extensions use `application/octet-stream`. `/assets/<name>-<8-character Vite hash>.<ext>` gets
`public, max-age=31536000, immutable`; all other names, HTML/SPA routes and portraits get `public, no-cache` with
validators. `no-cache` permits storage and requires revalidation. GET/HEAD honour conditional requests, including
ETag precedence over dates. Weak validators satisfy `If-None-Match` but cannot satisfy a specific `If-Match` or
ETag `If-Range`; `If-Match: *` works. HEAD carries GET metadata and no body.

OGG, MP3, WAV and M4A stay in identity representation and advertise `Accept-Ranges: bytes`. A single GET range,
including open and suffix forms, returns 206 with its `Content-Range` and exact length. Unsatisfiable ranges return
416; malformed or multipart ranges are ignored with a full 200. An `If-Range` date can permit a range; a stale date
or an ETag requests a full body. HEAD ignores Range. Other asset types ignore Range. Static requests are limited
to 8 KiB URLs, 2 KiB `Accept-Encoding`, 256-character Range headers and 256 MiB selected files. Unsupported methods
get 405. Malformed encodings, dot traversal, backslashes and control/null bytes are refused; realpath containment
checks apply to files, sidecars and SPA fallback, including symlinks. Dotfiles and directories are never listed or
served. `/` serves index.html; missing extensionless routes can use the SPA fallback, while missing asset URLs get
404. Build trees must be trusted and read-only to the serving process; use atomic deployment and retain older
hashed assets while old tabs may still reference them.

For a reverse proxy or CDN:

- Forward `Accept-Encoding` and conditional/range headers. Preserve `Vary`, validators, content type, encoding,
  length and range response headers, including on 304 responses. Cache by the negotiated representation; a gzip
  response must never be reused for an identity-only client.
- Leave already encoded responses alone. If the proxy transforms/decompresses/recompresses a body, it must update
  its length and validators consistently. Serving this directory directly requires the same sidecar negotiation
  and MIME rules; simply publishing `.gz` files is insufficient.
- Respect revalidation for HTML and unversioned files. Apply the one-year policy only to the hashed asset names.
  Keep `/api/` and WebSocket handling on their existing paths and cache policies. Preserve WebSocket upgrades.
- Deploy originals and sidecars together. ETags are based on file metadata and can differ across replicas, which
  can cause an extra 200 during revalidation. They are deliberately weak and must not be promoted to strong tags.

Development uses the same handler and codec policy for requested `/@fs/.../art/` assets. It lazily caches copies
under the repository's `tmp/static/vite-*`, evicts around a 64 MiB budget (a single large asset can exceed it), checks
source metadata for changes, forces revalidation, and removes the cache when Vite closes. Vite still transforms
source modules for HMR; their transfer sizes do not represent a production bundle. Use `npm run build` followed by `npm start`
after building, `vite preview`, or the measurement script for production code-transfer measurements. None opens
a browser window automatically.

`node packages/client/scripts/measure-delivery.ts --dist packages/client/dist --out tmp/static/after.json` starts
temporary servers bound to 127.0.0.1, drives one headless Chromium process, measures a District 4v4 first match and
a second visit with the same profile/cache, then closes everything. Static tests are `test/static.test.ts`,
`test/staticBuild.test.ts` and `test/staticDev.test.ts`.

## Messages

| Client to server | |
|---|---|
| `hello {v, name, token?, ticket?}` | first message; with `token` the session resumes (reconnect onto the same seat). A second hello renames a guest. With `ticket` (M7, a one-time room ticket from `POST /api/ticket`) the connection belongs to an account: the server uses the account's name and ignores `name` |
| `queue {mode}` / `unqueue` | (M7, accounts only) enter or leave the queue of a mode, alone or as the leader of a party |
| `party {op: "create" \| "leave"}` / `party {op: "join", code}` | (M7, accounts only) an invited group that queues together and stays on one team |
| `create {mode, map, bots?}` / `join {code}` / `leave` | rooms; the creator is host and sits down on the first seat, joiners on a free seat of the emptier team. `bots`: `"default"` (the mode's Augment-only bots) or `"programs"` (the Program bots) |
| `config {mode, map, bots?, automation?}`, `start` | host only, before the match. `automation` (also on `create`) sets the room's automation level: `human`, `base`, `noMovement` or `full`; a change of mode without it brings the new mode's level |
| `seat {seat \| null}` | take a free seat or stand up, before the match |
| `script {script: {name, level, hash} \| null}` | before the match: the script package this player's client says it will run, or none. Kept with the session like the figure (also outside a room, for queue matches). A claim above the room's level is refused with `scriptLevel` and dropped |
| `cmd {n, cmd}` | a core command for the own seat: `move`, `stop`, `attack`, `attackMove {x, y, target?}`, `cast {program, target?, x?, y?}`, `cancel`, `quote {build}`, `commit {build, quote?}` with `build = {augments, programs?}`; `n` is the client's counter |
| `ping {c}` | answered with `pong {c, tick}` |

| Server to client | |
|---|---|
| `welcome {token, name, modes, account?}` | session token (kept by the client for reconnects) and the mode list for the lobby; `account: true` if a ticket proved an account |
| `room {room}` / `lobby` | room state for this client (including the bot style), or no room. Since M7 a room has a `kind` ("custom" or "queue") and `ranked`, and a seat's `human` says whether the player is an `account` and, in ranked rooms, the `tier` |
| `party {party \| null}` / `queue {queue \| null}` / `result {result}` | (M7) the client's party, its search, and what a finished queue match did (outcome, whether the player left, tier before and after) |
| `start {match}` | seat, team, tick rate, window length, map, balance in effect, mode, roster, and the price function's coefficients in effect (`pricing`). **No seed.** Since the scripts in the client: `automation`, the room's level when the match started, and per roster entry the `script` claim fixed at the start |
| `view {key, s, e}` | once per window: a full snapshot (`key`) or a delta against the previous view, plus the window's events |
| `ack {n, w, q}` | command `n` was stamped with window `w` (it takes effect at tick `(w + 1) * windowTicks`), core sequence `q` |
| `error {code, n?, detail}` | refused message or command; fixed text, never echoes input |

## Time, windows and views

The loop advances the world one tick per 1/30 s (drift-corrected; a stalled process drops its backlog instead of
fast-forwarding). Right after the tick that ends a window, in one synchronous run: the log line of the window that
ended is written, the state hash of the new window is taken, every seat's view is built once with the core's
`buildPlayerView` and brought into wire form (`wireView`: numbers rounded to 0.01, entities sorted by handle). Bots
answer theirs; humans are sent theirs, delta-encoded per connection. A command that arrives afterwards is stamped
with the new window and takes effect at its end. This is exactly the order of the headless runner, which is why the
log replays.

**Bots** are the existing `botclient` bots. They run in the server and receive exactly the wire form a remote client
rebuilds from its messages (`test/match.test.ts` checks that), and their commands take the same validation path as a
human's. With the bot style `"programs"` the free seats get the Program builds of `packages/botclient/src/builds.ts`
in the rotation poke, burst, zone, tank, assassin, onhit (team B starts at tank, so a 1v1 or 2v2 pits different
builds against each other); lanes stay those of the mode's default roster. Matches and bots run on the pricing the
server loaded (`content/pricing.json`), which the start message publishes.

**Deltas** carry, besides the per-field changes of M2, every whole-value field of the view that changed (zones since
M3; before the merge, zones froze at their keyframe value), and lists of records with ids (Program states) as patches
(`{"$p": [[index, changed fields], ...]}`) where that is shorter.

## Validation and limits

Every frame goes through: token bucket (40 messages/s, burst 80; more than 400 dropped frames close the connection
with 1008), binary frames refused, 4 KiB application limit (refused with an error) except for a `cmd` that carries a
build (`quote`, `commit`: 48 KiB, enough for 24 Programs; a large frame is parsed only if it can be such a command),
56 KiB WebSocket limit (the connection is closed with 1009), JSON parse, strict schema per message type (unknown types
and unknown fields are refused; every accepted message is rebuilt from checked fields; Program definitions are
rebuilt from plain values only: objects with simple keys, lists, finite numbers, printable texts of at most 48
characters, booleans; depth 32, 8000 values, 32 Programs per message), then room and seat checks, then the core's
rule checks (the core's validator answers invalid Programs with readable reasons in the quote or the refusal). Per seat and window at most 6 commands reach the core (below its own buffer of 16, so the core never drops a
command the log did not see). Rooms: 64; members per room: 16; connections: 256; reconnect grace: 60 s; WebSocket
heartbeat every 20 s. Exceptions in a message handler are caught and answered with `internal`; an exception inside a
match's tick loop ends that match as aborted and leaves the server running.

## Accounts, tickets and queues (M7)

Design, rules and the operator's guide: `docs/accounts.md`. What the server adds around `@cyberlane/accounts`:

- **HTTP** (`src/api.ts`): `/api/*` in the shapes of `packages/protocol/src/account.ts`. Same origin only: a `POST`
  needs an `Origin` from the configured list and a JSON body (64 KiB at most), a `GET` marked cross-site is refused,
  no CORS header is sent, every answer is `no-store`. The session token lives in a `HttpOnly`, `SameSite=Strict`
  cookie and nowhere else. Nothing of a request is logged. A `POST` body is read to its end before the session is
  looked up, so that a request held open cannot act for a session that ended meanwhile. Adding a passkey, removing
  one and deleting the account each carry a one-time `confirmation` from `/api/confirm/*` (a passkey ceremony for
  that one action); a signed-in session alone does none of them. `GET /api/info` and `GET /api/session` never
  answer with an error status, also on a server without accounts (`{"accounts": false, ...}`), so that a page can
  ask who it is without a failed request.
- **WebSocket**: the upgrade is refused for a browser page from another origin (clients without an `Origin` header
  are let through). A `ticket` in `hello` binds the session to an account; an account has one live session, and a
  newer one takes over the older one's room and seat (`Room.handover`). The account service reports every account
  session that ends: signing out, deleting the account, removing the passkey a session was opened with or being
  pushed out by a newer session closes its connection with code 4001; a session that runs out of time turns its
  connection into a guest's, which keeps room and seat and is sent a `welcome` without `account`. Every message
  checks that the session behind an account's connection is alive; a sweep once a minute (`housekeeping()`) also
  closes connections whose account no longer exists.
- **Queue rooms** (`src/queue.ts`, `Room.kind === "queue"`): made by the matchmaker with fixed seats and bots, no
  host, not joinable by code except by their own players, not restartable. When their match ends or is aborted the
  room calls the queue before it forgets who sat where; the queue books the match (`AccountService.recordMatch`,
  one transaction keyed by the match id) and sends each player a `result`. A seat whose player left during the
  match (and did not come back) is reported as left.
- **Figures in queue rooms.** A queue room starts its match the moment it is made, so the Operative is chosen
  before: a `figure` message outside a room is kept on the session and goes along into the next room. In a running
  queue room it is refused with `notInLobby` like in any running room.
- **Custom rooms** are what they were. Accounts may use them; nothing in them is rated.
- **Log lines** name no player and no address ("room ABCD: created by an account").

## Command log

`packages/server/out/matches/<map>-<mode>-<room>-<date>-<time>-seed<n>.log.jsonl`, written line by line while the
match runs, in the format of `npm run match` (header with seed and content fingerprints, one line per window with
its state hash and the commands that arrived in it, end record). An aborted match (room closed) completes its
current window first, so its log replays to the same final state as well.

## Information

What a client receives: the room (names, seats), the published content (map, balance in effect, mode, pricing), its
own filtered view per window and its own acknowledgements and errors. The match seed is not sent: it would reveal the
bots' personas. `test/information.test.ts` plays a District match with two clients on different teams at 40x speed,
the free seats filled with Program bots, both humans buying a Program through a quote and a bound commit and casting
it at enemies. At every window boundary it records straight from the world what each team sees; every view a client
rebuilds from its messages must equal the core's own view of that seat field for field, contain exactly the entities
and zones the team sees at their true positions and Integrity, structure Integrity only while seen, no enemy Credits,
last hits, life state or charges, no enemy Operative's target, the Program behind a shot or zone only with its owner,
a stack's name only with its owner, vision radii of own units only, exactly the team's and the seat's events, and no
message may carry a field outside the protocol. The test checks that Program activity happened (own casts, enemy
casts, wind-ups, shots, zones and statuses in view).

Two things this test found, both fixed: zones were not carried by snapshot deltas (they froze at their keyframe
value; a correctness bug, not a leak), and a stack's name was shown on a unit even when its owner was unseen (a
small leak by the rule of decision 54; fixed in the core's view).

## Tests

`npm test` runs them with the Node test runner (port 0, 127.0.0.1, faster clocks where it helps):

- `lobby.test.ts`: create, join by code, seats, host rights, mode change, start with bots; host hand-over; closing.
- `match.test.ts`: 30 ticks/s and one view per window in real time; a human against a bot to a destroyed Core, acks,
  final view, log replays exactly; aborted match log replays; reconnect onto the same seat with a full view; bots
  receive the wire form.
- `information.test.ts`: see above (about 3,000 views checked per run).
- `programs.test.ts`: over the real connection: a quote, a commit bound to it, a stale quote refused with fresh
  numbers, an invalid Program refused with the core's reasons, a cast acknowledged, perceived and spending its charge,
  its refusals (`noCharge`, `unknownProgram`, `nothingToCancel`) with the command's sequence number, attack-move in the
  own view, and a 24-Program build in one message.
- `accounts.test.ts` (M7): the account interface over HTTP with a software authenticator (cookie attributes, origin
  and content-type checks, uniform sign-in failures, a log without tokens, names or addresses, name, passkeys,
  export, deletion, re-confirmation, limits) and the WebSocket side (ticket, the server's name for an account,
  guests, one connection per account, the origin check, a server without accounts).
- `queue.test.ts` (M7): two accounts and two bots find a 2v2 match and the server plays it to a destroyed Core, the
  ratings move as the method says; a party stays on one team and a leaver is rated as a loser; an abandoned match
  is aborted, a new connection of the account keeps the seat, a stopping server books the running match as
  aborted. The matches played to the end use a temporary copy of the content with fragile structures
  (`shortMatchContent`), because a tick costs about forty times as much under the test runner on this machine as
  when run directly.
- `robustness.test.ts`: garbage before and after hello (bad JSON, binary, oversized, deep nesting, prototype keys,
  unknown fields), a 64 KiB frame, hostile commands, a 2,000-message flood; the match, the other client and the
  replay of the log stay intact; connection, room and member limits.

## Measurements (2026-11-15, this machine)

View messages per window, `scripts/measure.ts`, default bots, seed 3, seat 0 and seat n:

| | delta avg | median | p95 | max | per client | full snapshot avg |
|---|---|---|---|---|---|---|
| District 4v4 (29.6 min) | 1,231 / 1,368 B | 1,182 / 1,321 B | 2,005 / 2,130 B | 4,701 / 6,076 B | 12-13 KiB/s | 10,380 / 11,119 B |
| Backstreet 1v1 (12.6 min) | 623 / 661 B | 566 / 605 B | 1,186 / 1,251 B | 2,173 / 2,970 B | 6 KiB/s | 5,578 / 5,849 B |

With Programs (M2/M3 merge, `scripts/measure.ts --bots programs`, seed 3, seat 0): District 4v4 with Program bots
(29.5 min) delta avg 1,818 B, median 1,722 B, p95 3,032 B, max 10,265 B, about 18 KiB/s; full snapshots avg 28.9 KB
(the builds travel in full: every Program definition of every player). Without the list patches the deltas were 2,375
B on average, mostly the allies' charge states. The same seed with the default bots: 1,401 B. Backstreet 1v1 with
Program bots: 1,182 B.

The first message on a connection is a full snapshot (about 5.5 KB at the start of a District match, about 7.2 KB with
Program bots). A window's
boundary work (hash, 8 views, bots, encoding) takes 0.33 ms on average and 6.9 ms at most; the tick rate measured over
the WebSocket is 30 ± 1 per second with 10 views per second in the 4v4 mode.

## Decisions taken here

1. The match seed is server-side only (bot personas).
2. Views travel with numbers rounded to 0.01 and entities sorted by handle; server-side bots get the same form.
3. 6 commands per seat and window; everything above is refused with `rateLimited` before the core sees it.
4. A human who leaves or drops keeps the seat for the match; the Operative stands idle (no bot takes over). The same
   session gets the seat back on reconnect or rejoin.
5. Joining a running match gives no seat; such members wait in the lobby (no spectator view in M2).
6. When the last member leaves, the room closes and a running match is aborted (logged, replayable).
7. A second `hello` on a connection renames the player (the lobby lets you change the name after connecting).
8. Free seats get the mode's default bot for that slot (`content/modes.json`).
9. No Origin check on the WebSocket: the server is meant for 127.0.0.1 in M2. A public server needs one.
   *(M7: a server with accounts checks it against `--origin`; `allowedOrigins` turns the check on without accounts.)*
10. (M2/M3 merge) Build commands may use 48 KiB; the WebSocket limit rose from 16 to 56 KiB for them.
11. (M2/M3 merge) The room's bot style defaults to `"default"` on the server; the browser client creates rooms with
    `"programs"` unless the player chose otherwise.
12. (M2/M3 merge) The Program bot rotation is poke, burst, zone, tank, assassin, onhit; team B starts at its fourth
    entry.
13. (M7) The decisions about accounts, rating and queues are listed in `docs/accounts.md`, section 10. Two of them
    change what this file said before: the protocol version is 2, and the log line of a new room no longer names
    its creator.

14. (Scripts in the client) A room has an automation level (`RoomInfo.automation`). A queue room has the level of
    its mode (`automation` in `content/modes.json`); a free room starts with the level of its mode, which is
    `full` in every scripted mode, so scripts are allowed in free rooms by default, and its host may set any of the
    four. The level and the players' script claims are fixed when the match starts.
15. (Scripts in the client) The server shows what a client says it runs (name, level, hash of its script package)
    on the player's seat and checks only the form of the claim and its level against the room's. It is a statement,
    not a proof: the server cannot tell a hand's command from a script's, so it enforces no level. Only `full`
    means the same against every client, which is why only it is ranked. The protocol version is 3.

## Known limits

- One process, rooms in memory. A server restart ends all matches (their logs lack the end record).
- No spectators and no replay viewer yet (M7).
- Views are built from scratch for every seat and window; the delta is computed afterwards. Fine at 8 seats (0.33 ms).
- Text JSON; a binary encoding would cut the 1.2 KB further (architecture section 7 keeps that for later).
