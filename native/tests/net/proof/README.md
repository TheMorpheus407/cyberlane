# native/net against the TypeScript game

`interop.mjs` holds the transport against the TypeScript side, on the build machine, from a checkout that has its
node_modules:

```
native/tests/net/proof/run.sh . 8 <checkout of the next version> 9
```

1. **Servers.** TypeScript clients of the `ws` package (the ones the server's tests and tools use) run 21 cases
   against a reference server made of `ws` and `node:http`, configured as `packages/server/src/server.ts` does
   (`maxPayload` 56 KiB, no compression), and against `proof_server.cc` (native/net) answering the same way. Every
   outcome must be the same: HTTP answers and kept-alive connections, handshakes refused with 400 (no key, wrong
   version), UTF-8 of every width, binary, fragmented messages, the largest message and one byte more (1009), text
   that is not UTF-8 (1007), close codes and reasons from the server, terminate (1006), pings both ways, a thousand
   messages in order, a refused upgrade (403), an upgrade on another path, unmasked frames, fragmented control frames
   and unknown opcodes (1002), two hundred clients at once.
2. **Clients.** `proof_client.cc` (native/net) plays a guest against the real TypeScript match server
   (`packages/server/src/main.ts`) of each checkout given: hello, room, start (protocol 9: `ready`), sixty views,
   a ping, a frame that is no JSON (`badJson`) and one above 48 KiB (`tooLarge`), leave, a normal close; once in 1v1
   on Backstreet and once in 4v4 on District.

Result (protocol 8, and protocol 9 with `ready`): every case the same, every client run ok. The proof files end in `.cc` so that the main build, which links every `.cpp` below `native/tests/net` into
the tests, leaves them alone.
