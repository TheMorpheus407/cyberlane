# Announcer voice

The voice that calls the match (in the game's world: MERIDIAN's match call). The lines, the game events that trigger
them and the rules by which the game picks a line (who hears it, variants, sponsor lines, queueing):
`docs/audio/announcer-lines.md`.

## Voice sets

One folder per voice; every folder holds the same set of files, so the voices are interchangeable.

| Folder | Label in Sound Settings | Character |
|---|---|---|
| `robot_system` | Robot · System | the league's cold system intelligence; the default |
| `stadium` | Stadium · Harrison | an arena announcer with drive and punch: projected and energetic, short and clean |
| `anchor` | Anchor · Nolan | a factual sports-broadcast anchor: calm authority, the same even tone for good and bad news |
| `system` | System · Vera | a cool public-address voice: precise, even and detached |
| `robot_arena` | Robot · Arena | a robotic arena announcer |
| `robot_mascot` | Robot · Mascot (Arcade) | a robotic arcade mascot |

The player chooses the voice in Sound Settings (with a preview); `robot_system` is the default.

## Files

- `<voice>/<event>.mp3`: one line. The name is the event of `docs/audio/announcer-lines.md`, with `_own` / `_enemy`
  (or `_you` / `_ally`) for the side it is spoken to and `_2`, `_3` for the variants of one event
  (`gate_down_own.mp3`, `lane_top_3.mp3`). 57 line files per voice.
- `<voice>/<voice>_sample.mp3`: several lines in a row, for listening to the voice outside the game. The game does
  not load it.

All lines are English. The human voices (`stadium`, `anchor`, `system`) are built-in presets (Harrison, Nolan, Vera)
spoken by ElevenLabs v4; no voice clone is used. Their lines are levelled to -20 LUFS with a true peak of at most
-1.5 dBTP, their samples to -16 LUFS.
