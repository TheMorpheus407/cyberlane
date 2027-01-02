# native/server

The match server as a plain program, `cyberlane_server`: rooms, the tick loop, seats, the loading screen with the
common start (protocol 9), reconnects. `packages/server` on `native/net`; the design and what differs is in
`port/design/port-host.md`.

```
cyberlane_server [--port 8787] [--host 127.0.0.1] [--log-dir <dir>] [--no-log] [--origin <https://host>]... [--trust-proxy]
                 [--lan [--announce-port 8777]] [--exit-with-parent]   (a game hosted for the local network, below)
                 [--seed <n>] [--speed <x>]          (for checks: a fixed seed for every match, the pace of the clock)
```

It prints `Cyberlane match server on ws://<host>:<port>/ws`, reads `content/` from `CL_CONTENT` (else from the
directory it was built with) and ends with 0 on SIGTERM and SIGINT. Without an accounts service (the service's own
program comes later) it serves guests and rooms for free play; free seats are played by the mode's bots. The options of
accounts and queues (`--accounts-db`, `--queue-modes`, `--rated-queue`, `--no-queue-bots` and the others of
`docs/accounts.md`) end the start with a sentence and exit code 1.

`--lan` is a game hosted for the local network (the game starts the server so when its player hosts,
`native/client/session/lan.h`): it listens on `0.0.0.0` and port 8777 unless told otherwise, holds one room which its
first player opens and everybody who connects later is put into (a full room answers `roomFull`), and announces that
room once a second to the network (`native/net/lan.h`; `--announce-port 0` for none). `--exit-with-parent` ends the
server when the process that started it is gone.

| File | From | How |
|---|---|---|
| `server.h/.cpp` | `server.ts` | written by hand: connections, limits, hello and reconnect, rooms |
| `match`, `room`, `session`, `loading`, `catalog`, `index` | the files of the same names | translated from the file of the same name, with the design's notes |
| `main.h/.cpp`, `program.cc` | `main.ts` | translated and by hand: options, `runMain`; the entry point |
| `basis.h/.cpp` | new | what all matches of a mode on a map share (rules context, the bots' copy of the content and their price preview); the program builds it for every pair before it listens, so that a start does not hold up running matches |
| `matchlog.h/.cpp`, `random.h/.cpp` | `matchlog.ts`, `node:crypto` | written by hand (platform code) |
| `accounts.h/.cpp` | new | written by hand: what the server asks the accounts service |

How it is held against the TypeScript server: `native/tests/server/milestone.test.cpp` (whole matches with bots on
every seat: the recorded command log, first written by the TypeScript server and re-recorded from C++ after a deliberate
change), `native/tests/server/milestone/` (the program over sockets beside the TypeScript
server: the same log and the same frames; the TypeScript reference client on a seat; ending in every state), and the
eight translated tests of `packages/server/test`.
