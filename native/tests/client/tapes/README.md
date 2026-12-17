# Client tapes

Recorded sessions of the client against the match server: per drawn frame what went into the client (intents, socket
events) and what came out (messages sent, one value hash per part of the frame). The `.xz` files are unpacked beside
them on first use.

| File | Session | Read by |
| --- | --- | --- |
| `skirmish.tape.jsonl.xz`, `skirmish.wire.jsonl` | a quick match against bots: build order, shop, editor, a death | `tape.test.cpp` |
| `skirmish.frames.jsonl.xz` | full frames, one per screen and per part of the interface | `seamFrame.test.cpp` |
| `victory.tape.jsonl.xz`, `victory.wire.jsonl` | a duel won against structures that fall to a few hits | `tapeVictory.test.cpp` |

`tapeRecordSkirmish.test.cpp` and `tapeRecordVictory.test.cpp` play the sessions of `tapeSkirmish.cpp` and
`tapeVictory.cpp` with the client against the server and name the first line that differs from the committed tape and
wire. When a change to the client or the content makes the replays differ on purpose, record anew from the repository
root, commit the files and run all tests:

```sh
CL_TAPE_RECORD=1 native/build.sh test 'client\.tapeRecordSkirmish$'
CL_TAPE_RECORD=1 native/build.sh test 'client\.tapeRecordVictory$'
```

`CL_TAPE_RECORD=frames` writes `skirmish.frames.jsonl.xz` as well. A new tape does not need new frames; new frames need
the numbers in `seamFrame.test.cpp` read again. The committed frames come from an older session than the tape, with an
own Program's zone and a predicted attack that the session of `tapeSkirmish.cpp` does not reach.
