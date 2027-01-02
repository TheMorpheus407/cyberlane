# native/net

The one transport of the game, without the engine, for Linux and Windows: the match server, the built-in bots, the
league tools and the game client all speak the protocol of `packages/protocol` through it.

| Header | What |
|---|---|
| `loop.h` | the loop a program runs on, its timers (`setTimeout`, `setInterval`), `run`, `runUntil`, `runOnce`, interrupts |
| `url.h` | `ws://`, `wss://`, `http://`, `https://` addresses |
| `websocket.h` | WebSocket connections (RFC 6455), both ends, with the names of the `ws` package |
| `http.h` | an HTTP/1.1 server (plain requests and the upgrade) and a client (`fetch`, `awaitFetch`) |
| `lan.h` | the local network: this machine's address in it, announcements to everybody in it (UDP broadcast) and a listener for them |
| `process.h` | a program started by this one (the match server of a game that hosts), and the parent's id for a program that must not outlive it |

A server's port is open to everybody, so what one connection can make it hold, and for how long, is bounded by default:
unread output, control frames, open HTTP connections, headers, and every wait for the other side. Request bodies are
refused unless a server asks for them. Most of the limits are options (`WebSocketOptions`, `HttpServerOptions`). Fixed are
the allowance for control frames (`websocket.cpp`), the 100 header lines of a request (`http.cpp`) and the time the other
side has to end a connection this one has ended (`LINGER_TIMEOUT`, `CLOSE_TIMEOUT`). `native/tests/net/hostile.test.cpp`
tries them.

The headers are written in the terms of `port/guide.md` (numbers are `double`, objects `base::Ref`, functions
`base::Fn`), so translated code calls them like any other; the bodies are platform code. One loop per thread; what a
thread made belongs to it. The design, what is not done and why: `port/design/port-host.md`.
