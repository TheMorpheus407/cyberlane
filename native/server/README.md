# native/server

The match server as a plain program, `cyberlane_server`: rooms, the tick loop, seats, the loading screen with the
common start (protocol 9), reconnects. `packages/server` on `native/net`; the design and what differs is in
`port/design/port-host.md`.

```
cyberlane_server [--port 8787] [--host 127.0.0.1] [--log-dir <dir>] [--no-log] [--origin <https://host>]... [--trust-proxy]
                 [--lan [--announce-port 8777]] [--exit-with-parent]   (a game hosted for the local network, below)
                 [--seed <n>] [--speed <x>]          (for checks: a fixed seed for every match, the pace of the clock)
                 [--public-status] [--drain-minutes <n>] and the limits   (a server on a public address, below)
```

It prints `Cyberlane match server on ws://<host>:<port>/ws`, reads `content/` from `CL_CONTENT` (else from the
directory it was built with) and ends with 0 on SIGTERM and SIGINT ("The end"). Without an accounts service (the
service's own program comes later) it serves guests and rooms for free play; free seats are played by the mode's bots. The options of
accounts and queues (`--accounts-db`, `--queue-modes`, `--rated-queue`, `--no-queue-bots` and the others of
`docs/accounts.md`) end the start with a sentence and exit code 1.

`--lan` is a game hosted for the local network (the game starts the server so when its player hosts,
`native/client/session/lan.h`): it listens on `0.0.0.0` and port 8777 unless told otherwise, holds one room which its
first player opens and everybody who connects later is put into (a full room answers `roomFull`), and announces that
room once a second to the network (`native/net/lan.h`; `--announce-port 0` for none). `--exit-with-parent` ends the
server when the process that started it is gone.

## On a public address

The server speaks plain HTTP and WebSocket. On the internet it belongs on `127.0.0.1` behind a reverse proxy that
terminates TLS, passes `/ws` on and nothing else, and writes the caller's address into `X-Forwarded-For`:

```
cyberlane_server --port 8787 --trust-proxy --log-dir /var/lib/cyberlane/matches --drain-minutes 10
```

`--trust-proxy` takes a player's address from the **last** entry of `X-Forwarded-For`, the one the proxy wrote. Set it
only behind a proxy of your own, and let nobody reach the port past it: whoever does can claim any address. Without it
the header counts for nothing and all players behind the proxy count as one address (the server says so in its log).
An IPv6 address counts as its /64.

A server is taken to be **open to strangers** if it has `--trust-proxy` or listens beyond this machine, and is not
`--lan`. Such a server ends what nobody uses, and without `--origin` no web page may open its WebSocket (the game sends
no `Origin` and is not affected). It also keeps one player from spoiling the match of the others ("Fair play"). A
player's own server and a game in the local network do none of this.

Without the proxy everything travels in the open, the token of a player too: whoever can read along can take over the
seat. A server that listens beyond this machine without `--trust-proxy` says so when it starts.

### Limits

Every option takes a whole number; 0 switches a limit off (not for the first two). What an address may use is set so
that eight players behind one connection play together or each in a match of their own.

| Option | Limits | Default |
|---|---|---|
| `--max-connections` | open connections; more are refused with HTTP status 503 | 256 |
| `--max-rooms` | open rooms | 64 |
| `--max-seats` | seats of all running matches together, bots included | 32 (four 4v4) |
| `--address-connections` | open connections of one address; more are refused with status 429 | 16 |
| `--address-rooms` | open rooms that were opened from one address | 8 |
| `--address-seats` | seats of the running matches in those rooms | 16 |
| `--address-players-per-minute` | new players (a hello without a known token) from one address | 30 |
| `--address-wrong-codes-per-minute` | wrong room codes from one address; then every `join` from there is refused for a while | 10 |
| `--address-one-team` | 1: players of one address play in one team while others play too; 0: they sit where they like | 1 if open to strangers, else 0 |
| `--start-delay-seconds` | no start for this long after the host changed mode, map or automation level with others in the room | 5 if open to strangers, else 0 |
| `--loading-seconds` | the longest a match waits for a player who is loading (at least 1) | 180 if open to strangers, else 600 |
| `--idle-room-minutes` | a room without a match in which nobody did anything is closed | 15 if open to strangers, else 0 |
| `--idle-match-minutes` | a match in which no player did anything is ended | 5 if open to strangers, else 0 |
| `--match-log-mb` | one match log (a 4v4 of 15 minutes has about 1); at the limit the log ends, the match goes on | 16 |
| `--logs-mb` | all match logs together; the oldest are deleted | 1024 |

**`--max-seats` is the capacity.** One process plays all matches on one processor core. A 4v4 with bots costs 9 to 12 %
of a fast core, so 32 seats are a little under half of one; on a slower machine set less. A start beyond the limit is
answered with `serverFull`, and the room stays. Whether the machine keeps up is in the log ("too slow for the matches
running") and in `/status` (`lateTicks`, `lateResets`). More capacity is a second process on another port with a log
directory of its own.

Fixed: 40 messages a second per connection (a connection that keeps exceeding it is closed with code 1008), 24 KB of
messages a second per connection and 64 KB per address, with 128 and 192 KB within a few seconds and 56 KB of an address
in one go, back a fifth of a second later (a message beyond that is answered with `rateLimited` and its number, unread:
a build of 48 KB takes 15 to 25 ms to read and price on a Ryzen 7 5700X3D), 120 new
connections and 1200 changes of rooms a minute per address (a start counts as ten), 10 s from the connection to the
hello, 2 MB waiting for a connection that does not read. A player whose connection drops keeps the place in a room and
the seat in a match for 60 s; without a room the session goes after 5 s.

### Fair play

The server decides everything, and a client is sent only what its team sees. What that does not cover:

- **Loading.** The progress of a loading player is its client's own word. Only more than it ever reported counts, a
  second reconnect starts no new wait, and among strangers a player is waited for only while it gets on by 5 % a minute
  and for `--loading-seconds` at most. The match then starts without it; it joins when done.
- **A second client.** Somebody with a client in each team sees both teams' sight. With `--address-one-team 1` players
  of one address cannot face each other as long as somebody of another address plays with them; among themselves
  (a family, with or without bots) they can, and with others they play in one team. Without the rule the log says when
  it happens. It also says so, with the rule or without, when a player comes back into a running match from the address
  of the other team; nobody is thrown out for that, since a family whose own line fails looks just the same. A second
  client over another line, or a friend who tells what he sees, cannot be noticed. Neither can a household that has IPv4
  and IPv6: its two addresses are not known to belong together, so it counts as two if the server's name leads to both.
- **Automation levels.** Except "Fully scripted" a level is a promise of the official client, no protection. In matches
  at the levels "Human" and "Base scripts" the server looks at the orders of each seat (attack, attack-move, stop, cast,
  cancel) and writes one line if they come as no hand gives them: 480 within a minute, or 190 of 200 in the same quarter
  of the time between two views. An attack or a cast just after a cast of the same seat does not count for the second: the
  game itself holds it until that cast has taken effect, so it follows the view whoever gives it. Nobody is told, nothing
  else happens. What this does not find: a script that only attacks and casts, and casts again before the third view after
  its last cast (unless it reaches the 480); one that waits a moment of changing length after each view; and one that has
  given fewer than 200 of these orders in the match.

### Match logs

Logs hold every accepted command, so that a match can be replayed. Only files with the names the server gives its logs
(`<map>-<mode>-<code>-<date>-<time>-seed<n>.log.jsonl`) are counted and deleted; move what is to be kept out of the
directory. A directory that cannot be written, a full disk or a log at its limit never costs a match: it goes on
without a (whole) log, and the line about its end says why.

### Watching it

`/healthz` answers `ok`, and `stopping` with status 503 once the server is to end. `/status` gives numbers as JSON:
`state`, `uptimeSeconds`, `connections`, `sessions`, `rooms`, `matches`, `seats` and their limits, `lateTicks` (ticks that
ran late or were dropped) and `lateResets` (times a match stood still for more than a quarter of a second). It holds no
names, codes or addresses, and only this machine gets it: a request that a proxy passed on (with `X-Forwarded-For` or
`Forwarded`) or that comes from elsewhere is answered 404 unless `--public-status` is set.

### What is logged

Standard output has one line for every room opened and closed and every match started and ended: the room's code, mode,
map, seed and the number of humans; one more if players of one address face each other in a match with others (at the
start or after one of them came back, once a match), and one if a seat's orders come as no hand gives them (room, seat
number and what was odd). No names, no tokens, no addresses. An **address** (an IPv6 one as its /64) is written in five
cases only, for whoever has to block it: a connection closed for flooding, connections refused, wrong room codes
refused, messages refused for their size (these three at most once a minute together for one address), and a message
that caused an internal error. Those lines are limited to one a second for the whole server; what is left out is
counted. How long they are kept is up to whatever keeps the output (journald, a file). Match logs hold no names and no
addresses.

### The end

SIGTERM or SIGINT: no new room, match or player from then on. Running matches may go on for `--drain-minutes` (0 unless
given; players who lose the connection still get back in), then every client is told with close code 1001 and a reason,
and the program ends with 0. A second signal does not wait for the matches. Whatever starts the server must give it
that long (systemd: `TimeoutStopSec` above the minutes given).

## Files

| File | From | How |
|---|---|---|
| `server.h/.cpp` | `server.ts` | written by hand: connections, limits, hello and reconnect, rooms |
| `match`, `room`, `session`, `loading`, `catalog`, `index` | the files of the same names | translated from the file of the same name, with the design's notes |
| `main.h/.cpp`, `program.cc` | `main.ts` | translated and by hand: options, `runMain`; the entry point |
| `basis.h/.cpp` | new | what all matches of a mode on a map share (rules context, the bots' copy of the content and their price preview); the program builds it for every pair before it listens, so that a start does not hold up running matches |
| `matchlog.h/.cpp`, `random.h/.cpp` | `matchlog.ts`, `node:crypto` | written by hand (platform code) |
| `hands.h/.cpp` | new | written by hand: input that no hand produces |
| `callers.h/.cpp` | new | written by hand: whose connection it is behind a proxy, the limits per address |
| `accounts.h/.cpp` | new | written by hand: what the server asks the accounts service |

How it is held against the TypeScript server: `native/tests/server/milestone.test.cpp` (whole matches with bots on
every seat: the recorded command log, first written by the TypeScript server and re-recorded from C++ after a deliberate
change), `native/tests/server/milestone/` (the program over sockets beside the TypeScript
server: the same log and the same frames; the TypeScript reference client on a seat; ending in every state), and the
eight translated tests of `packages/server/test`.
