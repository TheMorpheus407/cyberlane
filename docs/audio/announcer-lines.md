# Announcer lines

The voice that calls the match. In the world it is MERIDIAN's match call, the broadcaster's voice in every
player's ear (`docs/world/brands.md`): dry, factual, fast, with a trace of the broadcast's advertising language in
the few lines that come at most once a match. English, like all voice output.

Status: the full 53-line / 43-event set is recorded and built into the client. `robot_system`, the cold system
intelligence, is the default; `stadium` / Harrison, `anchor` / Nolan, `system` / Vera and the robotic voices
`robot_arena` and `robot_mascot` can be chosen in Sound Settings, with a preview. The three open items of the
candidate round are resolved: `core_exposed_enemy.1` is `Enemy Core is open.`, `wrecker_taken_enemy.1` is `Enemy
claims the Wrecker.`, and loss and warning events are spoken with a cue of their own.

## Rules for the lines

- At most five words. The first word already carries meaning: whose it is (`Your`, `Enemy`, `Teammate`,
  `You're`, `They`) or what it is about (`Relay`, `Wrecker`, `Takedown`, `Victory`). No lead-in words (`The`, `Attention`,
  `And`), no exclamation marks (Eleven v4 gives a trailing `!` a rising, questioning end).
- Own team and enemy team have their own line wherever an event belongs to a team. Where the wording allows it,
  the two lines differ in more than the first word (`Your Gate is down.` against `Enemy Gate breached.`, `Your
  Core is exposed.` against `Enemy Core open.`), so a line half drowned by a fight is still told apart.
- No two lines of different events sound alike: every pair is compared on phones (MFA dictionary
  `english_us_mfa`); the closest pairs are listed at the end of this file. Steps of one family
  (`Double`, `Triple`; `two`, `three`, `four`; streak 3 and 5) are meant to differ in the count only and are not
  compared with each other. The first check removed `Your Gate is offline.` (too close to `Your Gate is back
  online.`, 0.27) and `Wrecker secured.` (too close to `Relay secured.`, 0.30).
- Words the voice model says wrongly are replaced. `Ally lost.` became `Teammate lost.`: Eleven v4 said `ally`
  as /ˈæli/ ("Allie") with all three candidate voices; WhisperX wrote `Allie` or `Ali`, and a blind
  listening check wrote `Alley lost`.
- Frequent lines (H) are the shortest and the most neutral: one or two words, at most three, no wit, no sponsor,
  and one fixed line per event. A fixed short call is learned after a few matches and then filtered by the ear;
  rotating variants make the player listen again. Rarer events have up to three variants. Lines with advertising
  language or a slogan are marked `sponsor`; the game plays a sponsor variant at most once per match.
- The announcer addresses the player (`Your Gate`, `You're out`) and never says "we" for a team; "we" in
  `District sealed. We're live.` is the broadcaster.
- Every line is limited to what its listener may know (`packages/sim/README.md`, rule decisions 25, 52 to 55,
  and the M5 table "What is hidden"). The column "Who knows" names the rule.

Frequency, from what a match produces: a District bot match of 24:39 (league seed 3) had 16 kills, 4 outer Nodes
destroyed, 3 Gates down and 2 back online; human matches have more kills.

| Class | Meaning |
|---|---|
| H | several times in every match: kills and deaths |
| M | a few times per match: structures, objectives, streaks, double takedowns |
| S | at most once per match, or rarer: match start, first wave, Relay open, triple and quadruple takedowns, the end |

## Events

The game event that triggers each line, and who may know it. "Own" and "enemy" are from the listener's side.
Streaks and multi-takedowns are counted by the client from the public kill feed (kills are a public feed of seats,
rule decision 20 and section "Information"): a streak is the number of kills of one Operative since its last death,
a multi-takedown is the number of kills of one Operative with at most 10 s between two of them.

| Event | Trigger in the game | Who knows (rule) | Class |
|---|---|---|---|
| `match_start` | first tick of the match, after the horn (`match_start_horn`) | everyone | S |
| `first_wave` | event `wave` with wave 1 (10 s) | public: wave counter (25) | S |
| `kill_you` | event `kill`, killer is the listener | public kill feed (20) | H |
| `kill_ally` | event `kill`, victim is an enemy, killer is not the listener (also no killer) | public kill feed | H |
| `death_ally` | event `kill`, victim is an ally of the listener | public kill feed | H |
| `death_you` | event `kill`, victim is the listener | public kill feed | H |
| `multi2_own`, `multi3_own`, `multi4_own` | second, third, fourth kill of one Operative of the listener's team within 10 s of the previous one; replaces `kill_you` / `kill_ally` for that kill | public kill feed | M, S, S |
| `multi2_enemy`, `multi3_enemy`, `multi4_enemy` | the same for an enemy Operative; replaces `death_ally` / `death_you` | public kill feed | M, S, S |
| `streak3_you`, `streak5_you` | the listener reaches 3 / 5 kills without dying; played after the kill line | public kill feed | M, S |
| `streak3_enemy`, `streak5_enemy` | an enemy reaches 3 / 5 | public kill feed | M, S |
| `shutdown_own` | the listener's team kills an enemy on a streak of 3 or more; replaces the kill line | public kill feed | M |
| `shutdown_enemy` | an enemy kills an Operative of the listener's team on a streak of 3 or more; replaces the death line | public kill feed | M |
| `node_lost_own` | event `structure` `destroyed`, outer or middle Node of the listener's team | public structure state (25) | M |
| `node_destroyed_enemy` | the same for an enemy Node | public structure state | M |
| `gate_down_own` | event `structure` `down`, a Gate of the listener's team | public structure state | M |
| `gate_down_enemy` | the same for an enemy Gate | public structure state | M |
| `gate_restored_own` | event `structure` `restored`, own Gate | public structure state | M |
| `gate_restored_enemy` | the same for an enemy Gate | public structure state | M |
| `core_exposed_own` | own Core's `vulnerable` turns true (the first own Gate went down); played right after `gate_down_own` | public structure state | M |
| `core_exposed_enemy` | the same for the enemy Core, after `gate_down_enemy` | public structure state | M |
| `core_sealed_own` | own Core's `vulnerable` turns false (every own Gate is back) | public structure state | M |
| `core_sealed_enemy` | the same for the enemy Core | public structure state | M |
| `core_under_fire_own` | a `damage` event on the own Core; at most once per 20 s | own team sees its Core (structures are vision sources, 24; damage is perceived with the target, "Information") | M |
| `core_destroyed_own` | event `structure` `destroyed` on the own Core; `defeat` follows after the explosion (3.2 s) | public | S |
| `core_destroyed_enemy` | the same on the enemy Core; `victory` follows | public | S |
| `lane_top`, `lane_bottom` | appended after a Node, Gate or Wrecker line on District when the lane matters (0.25 s gap); Backstreet has one lane and gets no tag | the lane of a structure and of the mech are public (25, 83) | M |
| `relay_open` | match time 2:00, when the Relay can first be captured (`objectives.relay.firstSeconds`) | public rule | S |
| `relay_captured_own` | event `objective` `captured`, team = listener's team | public (77) | M |
| `relay_captured_enemy` | the same, enemy team | public (77) | M |
| `relay_contested_own` | while the listener's team holds the Relay, `capturingTeam` in the view turns to the enemy; at most once per 20 s | only the holder's team: the holder always sees its own mast (M5 table); never played to the team without the Relay | M |
| `wrecker_spawned` | event `objective` `spawned` (5:00, then 5 min after each take); variant 1 the first time, variant 2 later | public (`spawned`) | S |
| `wrecker_taken_own` | event `objective` `taken`, team = listener's team; followed by the lane tag of the mech | public with the lane (83) | M |
| `wrecker_taken_enemy` | the same, enemy team; followed by the lane tag | public with the lane (83) | M |
| `victory` | event `matchEnd`, winner = listener's team | public | S |
| `defeat` | event `matchEnd`, winner = the other team | public | S |
| `draw` | event `matchEnd`, `draw` (both Cores fell in one tick, rule 4) | public | S |

Left out on purpose:

- **Buffs** (ESCORT, BITE, OVERCLOCK): that a camp was cleared or a buff collected, dropped or ended is told to
  nobody (M5 table). The pickup sounds in `docs/audio/sound-list.md` cover the own pickup.
- **Team wipe** ("all enemies down"): it would announce the life state of the other team, which is private to a
  team (25). `multi4_*` counts four kills of one Operative and claims nothing more.
- **The Wrecker under attack, a fight in the pit, an enemy capture attempt seen from outside:** known only to teams
  that see the pit or the mast.
- **Respawn, shop, Credits:** private and frequent; `ui_purchase` and the respawn effects cover them. The KESTREL
  and CREDENCE slogans would wear out at that rate.

## Playback

- One announcer line at a time. A line that waited more than 2 s is dropped, except the end of the match.
- Priority when lines meet: match end and Core destroyed, then `core_under_fire_own`, then Gate and Core states,
  then Relay and Wrecker, then kills (multi-takedown and shutdown lines replace the plain kill line of that
  kill), then streaks. A higher line interrupts nothing; it jumps the queue.
- `core_exposed_*` follows the Gate line of the same Gate after 0.3 s; a lane tag follows its line after 0.25 s.
- Files: `art/audio/announcer/<voice>/<event>.mp3` for variant 1, `<event>_<n>.mp3` for variant n; -20 LUFS
  integrated like the character barks, true peak at most -1.5 dBTP, edges cut to 60 ms before and 120 ms after
  the speech. Combat effects peak at -20 LUFS momentary (`docs/audio/sound-list.md`), so the announcer needs its
  own gain in the mix, and a duck of the music while a line plays.

## What the candidate round showed

What the candidate round (twelve lines, three voices) showed about the lines themselves, and why three of them
changed for the full set:

- `Wrecker to the enemy.` runs together and can be heard as `Record to the enemy` (in 7 of 9 sample hearings,
  by WhisperX once). `Enemy took the Wrecker.` avoids the reduction but has seven syllables (about 1.8 s with these
  voices).
- `Enemy Core open.` gets a pause between `Core` and `open` with every voice. `Enemy Core is open.` is one
  syllable longer.
- One cue per voice for every line makes loss lines sound like gain lines (the stadium voice sounds upbeat on
  `Teammate lost.`, `Your Gate is down.`, `Defeat.`). Loss lines therefore got a cue of their own.

## Lines

Variant 1 of each event is its default; the game rotates through the other variants, except that a `sponsor`
variant is played at most once per match and `wrecker_spawned` uses variant 2 only for a returning Wrecker.
`sample` marks the twelve lines recorded with every candidate. The table between the markers is read by the
recording tool; keep its columns.

<!-- lines:begin -->
| Line | Text | Class | Note |
|---|---|---|---|
| `match_start.1` | Live from the district. | S | sample |
| `match_start.2` | District sealed. We're live. | S | |
| `match_start.3` | One district. One night. | S | sponsor: CYBERLANE slogan |
| `first_wave.1` | Drones deployed. | S | |
| `first_wave.2` | First wave deployed. | S | |
| `kill_you.1` | Takedown. | H | sample |
| `kill_ally.1` | Enemy down. | H | |
| `death_ally.1` | Teammate lost. | H | sample |
| `death_you.1` | You're out. | H | sample |
| `multi2_own.1` | Double takedown. | M | |
| `multi3_own.1` | Triple takedown. | S | |
| `multi4_own.1` | Four takedowns. | S | |
| `multi2_enemy.1` | They took two. | M | |
| `multi3_enemy.1` | They took three. | S | |
| `multi4_enemy.1` | They took four. | S | |
| `streak3_you.1` | You're trending. | M | |
| `streak5_you.1` | You're the headline. | S | |
| `streak3_enemy.1` | Enemy is trending. | M | sample |
| `streak5_enemy.1` | Enemy makes headlines. | S | |
| `shutdown_own.1` | Streak cancelled. | M | |
| `shutdown_enemy.1` | Your streak is over. | M | |
| `node_lost_own.1` | Your Node has fallen. | M | |
| `node_lost_own.2` | Node lost. Replacement invoiced. | M | sponsor: HOLDFAST, "A replacement has been invoiced." |
| `node_destroyed_enemy.1` | Enemy Node destroyed. | M | |
| `node_destroyed_enemy.2` | Enemy Node scrapped. | M | |
| `gate_down_own.1` | Your Gate is down. | M | sample |
| `gate_down_enemy.1` | Enemy Gate breached. | M | sample |
| `gate_restored_own.1` | Your Gate is back online. | M | |
| `gate_restored_enemy.1` | Enemy Gate back online. | M | |
| `core_exposed_own.1` | Your Core is exposed. | M | |
| `core_exposed_enemy.1` | Enemy Core is open. | M | sample |
| `core_sealed_own.1` | Your Core is protected. | M | |
| `core_sealed_enemy.1` | Enemy Core sealed again. | M | |
| `core_under_fire_own.1` | Your Core is under fire. | M | |
| `core_destroyed_own.1` | Your Core is gone. | S | |
| `core_destroyed_enemy.1` | Enemy Core collapses. | S | |
| `lane_top.1` | Top lane. | M | tag |
| `lane_bottom.1` | Bottom lane. | M | tag |
| `relay_open.1` | Relay is live. | S | |
| `relay_open.2` | Relay open for capture. | S | |
| `relay_captured_own.1` | Relay secured. | M | sample |
| `relay_captured_enemy.1` | Enemy took the Relay. | M | |
| `relay_contested_own.1` | Relay contested. | M | |
| `relay_contested_own.2` | Your Relay is contested. | M | |
| `wrecker_spawned.1` | Wrecker in the pit. | S | |
| `wrecker_spawned.2` | Wrecker returns. | S | returning Wrecker only |
| `wrecker_taken_own.1` | Wrecker joins you. | M | |
| `wrecker_taken_enemy.1` | Enemy claims the Wrecker. | M | sample |
| `victory.1` | Victory. | S | sample |
| `victory.2` | Victory. You saw it here. | S | sponsor: MERIDIAN slogan |
| `defeat.1` | Defeat. | S | sample |
| `defeat.2` | Defeat. That's the night. | S | |
| `draw.1` | Draw. Both Cores fell. | S | |
<!-- lines:end -->

## Closest pairs

<!-- pairs:begin -->
Closest pairs of lines of different events (phone edit distance over the longer line, MFA dictionary `english_us_mfa`; 0 = identical, 1 = nothing in common; under 0.4 would be listed as similar):

| Distance | Line | Line |
|---|---|---|
| 0.40 | `kill_you.1` Takedown. | `multi4_own.1` Four takedowns. |
| 0.44 | `gate_down_enemy.1` Enemy Gate breached. | `gate_restored_enemy.1` Enemy Gate back online. |
| 0.44 | `gate_restored_own.1` Your Gate is back online. | `gate_restored_enemy.1` Enemy Gate back online. |
| 0.44 | `core_exposed_enemy.1` Enemy Core open. | `core_destroyed_enemy.1` Enemy Core collapses. |
| 0.45 | `kill_you.1` Takedown. | `multi2_own.1` Double takedown. |
| 0.47 | `gate_down_own.1` Your Gate is down. | `gate_restored_own.1` Your Gate is back online. |
| 0.47 | `core_sealed_own.1` Your Core is protected. | `relay_contested_own.2` Your Relay is contested. |
| 0.50 | `kill_you.1` Takedown. | `multi3_own.1` Triple takedown. |
| 0.50 | `streak3_you.1` You're trending. | `streak3_enemy.1` Enemy is trending. |
| 0.50 | `streak5_enemy.1` Enemy makes headlines. | `gate_restored_enemy.1` Enemy Gate back online. |
| 0.50 | `node_destroyed_enemy.2` Enemy Node scrapped. | `gate_down_enemy.1` Enemy Gate breached. |
| 0.50 | `node_destroyed_enemy.2` Enemy Node scrapped. | `core_exposed_enemy.1` Enemy Core open. |
<!-- pairs:end -->
