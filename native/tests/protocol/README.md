# Protocol fixtures

The three JSON Lines files in `fixtures/` are frozen as of `4db4503`. That commit refreshed the server's
`start` message. The client frames and view stream still match the original recording in `3086bca`.

| File | What the tests pin |
| --- | --- |
| `server.jsonl` | Exact JSON bytes for 54 server messages across 11 kinds. The `start` message carries the Backstreet map, balance, 2v2 mode and pricing. |
| `client.jsonl` | The parser's verdict for 94 inputs, including the value and re-encoded bytes for 36 accepted frames and the error code and detail for 58 rejections. |
| `views.jsonl` | The match setup followed by 500 raw views of seat 2, the exact frame for each view and the value hash of the view decoded from the stream. Windows 0 and 250 carry full snapshots. The other 498 carry deltas. |

`writeFixtures.cc` plays a 2v2 on Backstreet with seed 31. The bots play mid as poke, burst, zone and tank.
The match uses the original Core positions, home areas and Drone route, with standing guard disabled.
Resetting the encoder at window 250 models a reconnect.

## Checking and renewing

From the repository root, build the C++ writer and compare all three files without changing them.

```sh
native/build.sh --compiler clang build
native/out/clang-RelWithDebInfo/cl-protocol-fixtures --check
```

Renew the fixtures only for an intentional protocol change, including a change to content sent in `start`.
If a change to bots or gameplay shifts the view inputs, preserve the recorded match in the writer.

```sh
native/out/clang-RelWithDebInfo/cl-protocol-fixtures --write
git diff -- native/tests/protocol/fixtures/
native/build.sh --compiler clang test '^protocol\.fixtures'
```

Review the changed frames before committing. The tests compare the writer's output byte for byte and replay
the fixtures through the codec. On an unchanged tree the diff should be empty.
