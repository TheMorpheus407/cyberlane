# CyberlaneAudio: the sheet

Conventions: `../README.md`. This sheet holds every number, id and string of the browser client's sound.
Reference paths: `A/` =
`packages/client/src/audio/`; `art/audio/` = the delivered files. References are `file:line`.
Gains are linear unless "dB" is written; `dB(x)` = 10^(x/20). A "time constant" is that of an exponential approach
(Web Audio `setTargetAtTime`): after one time constant 63 % of the way is done, after three 95 %.

Contents: 1 logic and engine, 2 mixer, 3 voice pool, 4 spatialisation, 5 music, 6 announcer, speech channel and
figure lines, 7 subtitles and visual cues, 8 loops, 9 catalogue, 10 preload tiers, then "Missing in the view",
"Fixed and free", "Not determinable".

Which file of the module reads which section (declarations: `../Audio.md`, section 3.1; the same line stands under
each of these headings): `Private/Mixer/Buses.{h,cpp}` 2.1 · `Private/Mixer/BusGains.{h,cpp}` 2.1 (sub-buses),
2.3, 2.4 · `Private/Mixer/Limiter.{h,cpp}` 2.2, 2.3 · `Private/Mixer/Filters.{h,cpp}` 2.1 (crowd, ambient, tilt),
2.5, 5.6 · `Private/Voices/VoicePool.{h,cpp}` 2.1 (voice gain, routing), 3 · `Private/Voices/Spatial.{h,cpp}` 4 ·
`Private/Voices/Loops.{h,cpp}` 8 · `Private/Speech/SpeechPlayer.{h,cpp}` 6.1, 6.2, 6.3 (playback) ·
`Private/Music/MusicPlayer.{h,cpp}` 5 · `Private/Loading/Preload.{h,cpp}` 10 · `Private/Sets/<Name>.cpp` 9.1.

**Who decides, since the seam is complete.** The sections describe the browser, where engine and logic shared one
process. In the port the logic (`native/client/audio/`) applies every rule that picks, admits, queues, ducks or
times a sound, and `view::Audio` carries the result; a file of this module applies only what its line under the
heading names as its own. Where a section's rule is the logic's, the line says so.

**A sound set** (`Private/Sets/<Name>.cpp`) is one directory of delivered files. Its file holds one registrant
and nothing else, with the four values of its row in the table of 9.1:
`CYBERLANE_REGISTER(SoundSet, <Set>) { Registry.Add(TEXT("<set id>"), FCyberlaneSoundSetEntry{TEXT("<content
path>"), ECyberlaneBus::<DefaultBus>, <bPreloadWithMatch>}); }` after `#include "CyberlaneSoundSetRegistry.h"`.
The set id is the directory below `art/audio/` (`sfx/lane`, `music`, `announcer/stadium`, `voices/afk`); the
content path is `/Game/Audio/` + the set id; the registrant's name is the directory in PascalCase with `Sfx`,
`Announcer` or `Voice` in front (`sfx/ui` → `SfxUi`, `announcer/robot_system` → `AnnouncerRobotSystem`,
`voices/afk` → `VoiceAfk`), and `Music` for `music`.

## 1. Which file is logic, which is engine

LOGIC = pure decisions. The client's logic layer (`native/client`) owns them and hands the result to the audio
module as `view::Audio` (`native/client/view/audio.h`). ENGINE = what `CyberlaneAudio` builds with Unreal's sound
classes, submixes and sources.

| File | Side | What it holds |
|---|---|---|
| `A/soundMap.ts` `eventSounds`, `operativeAttackSounds`, `castSoundOf`, `areaSound` (`:360-386`, `:480-779`) | LOGIC | which sound a game event makes: id, position, gain, boost, bus override, sub-bus flags, tier, pan scale, rate, tilt, delay, duck kind, target key |
| `A/soundMap.ts` `SOUNDS` (`:60-233`) | ENGINE data | per sound id: base gain, default bus, priority, copy cap, gap, group cap, default duck. The engine needs it because the pool works on real voice lengths (section 9) |
| `A/matchBridge.ts` | LOGIC | everything that turns views, events, objectives and the own Operative's state into sounds, loops, announcer events, figure lines, music signals, crowd density, subtitle and cue requests; the preload lists |
| `A/mixModel.ts` `computeBusGains`, `duckMultipliers`, `incomingDuckGain`, `crowdTrimGains` (`:53-202`) | LOGIC (numbers), applied by ENGINE | bus gains from volumes, preset, menu or match, ducking |
| `A/mixModel.ts` `spatialize` (`:209-240`) | ENGINE | gain and pan from position, listener, zoom (needs the camera) |
| `A/pool.ts` | ENGINE | voice admission and stealing (needs the lengths of playing sounds) |
| `A/announcerModel.ts` `ANNOUNCER_EVENTS`, `AnnouncerQueue`, `KillStreakTracker` | LOGIC for which event is called (`KillStreakTracker`, cooldown, throttle, variant, follow-ups); the waiting queue with expiry and busy time is ENGINE (it needs the files' lengths), see "Missing in the view" |
| `A/speechChannel.ts` | ENGINE | one channel for announcer and figures: nothing cuts a started line |
| `A/voiceDirector.ts` | LOGIC | which figure says what on which occasion, cooldowns, the global gap, `moreLines`, the texts |
| `A/musicDirector.ts` | LOGIC | the intensity state machine with its 10 s hold |
| `A/musicPlayer.ts` | ENGINE | stems, grid, crossfades, menu themes, beds, end stinger, low-pass, bass carve |
| `A/relayContest.ts` | LOGIC | when "Relay contested" is due |
| `A/matchEnd.ts` | LOGIC | what may still sound after the match is decided |
| `A/cuesModel.ts` | LOGIC | subtitle wrapping and life, threat badges, edge cues (drawn by CyberlaneUI) |
| `A/settingsModel.ts` | LOGIC | the sound settings, defaults, option lists |
| `A/bank.ts` | ENGINE | loading; replaced by Unreal assets and the preload tiers of section 10 |
| `A/engine.ts` | ENGINE | the graph, play, loops, ducking timers, announcer and voice playback, previews |

The table is the browser's cut. In the port three of its ENGINE rows are the logic's as well: `SOUNDS` (the
catalogue's gain, bus, priority and default duck are resolved into each `Sound`), `pool.ts` (admission and
stealing: the logic names the voice a sound takes over in `Sound::steals`) and the announcer's waiting queue with
the speech channel's order (the module reports `SpeechStarted` and `SpeechEnded`, the logic queues by them).

What the logic hands over per frame (`native/client/view/audio.h`): `Audio::sounds` (one `Sound` per admitted
request of `eventSounds` and of the direct plays of `matchBridge.ts`), `Audio::loops`, `Audio::lines` (at most
one), `Audio::music` (mode, intensity, low-pass, bass carve, stinger, bed lift), `Audio::master`,
`Audio::busGain` with `Audio::busFast`, `Audio::subBusDb`, `Audio::limiterThresholdDb`, `Audio::limiterRatio`,
`Audio::mono`. The listener is not in it: CyberlaneGame hands the camera's focus, zoom factor and width to the module (and to the logic as the intent `CameraFocus`).
Section "Missing in the view" says for each thing the browser's logic decides which field carries it now.

## 2. The mixer

### 2.1 Buses and the chain
Files: `Private/Mixer/Buses.{h,cpp}` builds the buses, the sub-buses and the chain. `Private/Mixer/BusGains.{h,cpp}`
moves the sub-buses' gains with the time constants of the sub-bus table (the amounts arrive in
`Audio::subBusDb`). `Private/Mixer/Filters.{h,cpp}` holds the "Processing" of crowd and ambient and the
per-request tilt. `Private/Voices/VoicePool.{h,cpp}` applies routing, voice gain, pan, rate and delay per sound.

Six buses (`A/mixModel.ts:4`, `A/engine.ts:180-187`), all into one sum:

```
source -> [tilt high shelf] -> voice gain -> pan -> bus (or sub-bus) -> mono/stereo sum -> master gain
       -> limiter -> ceiling gain dB(-1.2) = 0.871 -> output                       (A/engine.ts:160-170, 420-422)
```

| Browser bus | Role | Ducked by the table of 2.4 | `view::Bus` and `ECyberlaneBus` |
|---|---|---|---|
| `protected` | alerts and the viewer's own confirmations: never ducked | no | `Protected` (0) |
| `sfx` | the world's fight | yes | `Sfx` (1) |
| `bed` | loops of drones and the swarm, the district's hum and rain | yes | `Bed` (2) |
| `music` | stems, menu themes, the end stinger | yes | `Music` (3) |
| `announcer` | MERIDIAN | no | `Announcer` (4) |
| `voice` | the figures' lines | only by personal and heavy impact | `Voice` (5) |

Sub-buses (`A/engine.ts:189-225`); `view::SubBus` and `ECyberlaneBus`: own cast `OwnCast` (1; 6), incoming
`Incoming` (2; 7), crowd `Crowd` (3; 8), ambient `Ambient` (4; 9); its gain is `Audio::subBusDb[SubBus - 1]`:

| Sub-bus | Feeds | Takes | Processing | Gain and when it moves |
|---|---|---|---|---|
| own cast | `protected` | requests with `ownCast` whose bus is `protected` | none | 1; dB(-3.5) = 0.668 while "incoming skillshot" is active (time constant 0.012 s down, 0.065 s back) (`A/engine.ts:264`) |
| incoming | `protected` | requests with `incoming` whose bus is `protected` (checked before `ownCast`) | none | `incomingDuckGain`: the lowest of -10 dB (interrupt active), -7 dB (announcer speaking), -5 dB (a figure speaking), else 0 dB; time constant 0.012 s when below 0.99, 0.09 s back (`A/mixModel.ts:167-173`, `A/engine.ts:265-266`) |
| crowd | `sfx` | requests on `sfx` with tier `crowd` | high-pass 190 Hz, then high shelf 2200 Hz at -5.5 dB (Q not set: Web Audio default) | dB(-2.5 - 3.5·density), time constant 0.14 s |
| ambient | `sfx` | requests on `sfx` with tier `ambient` | high-pass 260 Hz, then low-pass 3400 Hz (Q not set) | dB(-4.5 - 5.0·density), time constant 0.14 s |

In the port the logic picks the sub-bus (`Sound::subBus`; the browser's tier `own` and "no flag" are
`SubBus::None`) and computes each sub-bus's amount; the module routes (`CyberlaneBusOf`: a sub-bus counts only
below its own bus, any other pair goes to the bus itself) and moves the gain with the time constant of the table,
chosen from where the gain goes (`CyberlaneSubBusTimeConstant`). `Audio::subBusDb` is read as a distance below
the bus whatever its sign: gain = 10^(−|value| / 20).

Tier `own` on `sfx` goes dry to the bus. Routing order: `A/engine.ts:405-414`. Density is the fight's crowd
density 0..1 (2.6). At density 0 the crowd gain is 0.750, the ambient gain 0.596; at 1 they are 0.501 and 0.335.

Per-request filter: when the request's tilt is beyond ±0.05 dB, a high shelf at 2400 Hz with that gain sits before
the voice gain (`A/engine.ts:415-420`). Tilts used: 0, ±1.4, -0.9, 1.1, -1.2 (attack takes), 0, 1.1, -1.2, -0.7
(incoming damage) (`A/soundMap.ts:357, 405`).

Voice gain of one sound = catalogue gain × request gain (default 1) × spatial gain; pan = spatial pan × pan scale
(default 1) (`A/engine.ts:402-404`). A request is not played when the spatial gain is at or below 0.01
(`A/engine.ts:390`). Rate is applied only when 0.25 < rate < 4 (`A/engine.ts:398`). Start = now + max(0, delay).

Mono: the sum is forced to one channel when the setting `monoAudio` is on (`A/engine.ts:239-240`); the pan is then
0 and the distance fall-off stays.

### 2.2 Limiter
File: `Private/Mixer/Limiter.{h,cpp}` (threshold and ratio arrive as `Audio::limiterThresholdDb` and
`Audio::limiterRatio`; the master gain is `Private/Mixer/BusGains.{h,cpp}`'s, from `Audio::master`).

A compressor after the master gain (`A/engine.ts:162-168`): knee 6 dB, attack 0.002 s, release 0.12 s; threshold
and ratio from the preset, moved with a time constant of 0.05 s (`A/engine.ts:259-260`). Behind it a fixed gain of
-1.2 dB, so that true peaks stay below -1.0 dBTP. The master gain moves with a time constant of 0.025 s.

### 2.3 The four mix presets (`A/mixModel.ts:53-102`)
Files: `Private/Mixer/BusGains.{h,cpp}` and `Private/Mixer/Limiter.{h,cpp}` read this section as the source of the
values they receive; neither holds the table. The logic computes master, bus gains and the limiter's values from
it and sends them in `Audio::master`, `Audio::busGain`, `Audio::limiterThresholdDb`, `Audio::limiterRatio`. The
module's own numbers here are the time constants: per bus 0.018 s when `Audio::busFast` is set and 0.11 s
otherwise (the seam's two values stand for the finer list at the end of this section), master 0.025 s, limiter
0.05 s.

| | standard | focused | broadcast | night |
|---|---|---|---|---|
| master | 0.80 | 0.80 | 0.82 | 0.56 |
| protected | 1.05 | 1.18 | 1.02 | 0.96 |
| sfx | 0.68 | 0.78 | 0.64 | 0.62 |
| bed | 0.52 | 0.20 | 0.44 | 0.22 |
| music in a match | 0.86 | 0.46 | 1.12 | 0.68 |
| music in the menu | 1.32 | 0.96 | 1.42 | 0.95 |
| announcer | 1.02 | 1.10 | 1.16 | 0.94 |
| voice | 0.88 | 0.70 | 0.92 | 0.82 |
| limiter threshold | -6 dB | -6 dB | -5 dB | -16 dB |
| limiter ratio | 12 | 12 | 10 | 16 |

Stated aim of the calibration (`A/mixModel.ts:49-52`): a match averages about -24 LUFS integrated with true peaks
at most -1.0 dBTP, the menu themes about -25 LUFS.

Bus gain targets (`A/mixModel.ts:185-202`), with the player's volumes (each 0..1) and the duck factors of 2.4:

- master = 0 if muted, else `masterVolume` × preset master
- protected = (0 if `sfxVolume` is 0, else max(0.35, `sfxVolume`)) × preset protected
- sfx = `sfxVolume` × preset sfx × duck(sfx)
- bed = `sfxVolume` × preset bed × duck(bed)
- music = `musicVolume` × (menu or match value) × duck(music); "menu" is whether the music mode is menu
- announcer = `announcerVolume` × preset announcer
- voice = `voiceVolume` × preset voice × duck(voice)

Defaults of the settings (`A/settingsModel.ts:46-60`): master 0.85, sfx 0.85, announcer 0.95, voice 0.85, music
0.65, muted off, preset `standard`, announcer voice `robot_system`, mono off, subtitles on, subtitle scale 1, visual
cues on, more lines off. Option lists with their labels (`A/settingsModel.ts:24-44`): presets "Standard" (note
"Balanced competitive mix (-24 LUFS target)"), "Focused" ("Higher combat & alert clarity, quieter music and bed"),
"Broadcast" ("Fuller MERIDIAN music and prominent announcer"), "Night / Quiet" ("Reduced peaks and softer overall
dynamics"); announcer voices in this order "Robot · System" (`robot_system`), "Stadium · Harrison" (`stadium`),
"Anchor · Nolan" (`anchor`), "System · Vera" (`system`), "Robot · Arena" (`robot_arena`), "Robot · Mascot (Arcade)"
(`robot_mascot`); subtitle scales "100%", "150%", "200%". An unknown stored preset falls back to `standard`, an
unknown voice to `robot_system`, an unknown scale to 1, a volume is clamped to 0..1.

Time constants of the bus gains (`A/engine.ts:261-271`): protected 0.02 s; announcer 0.02 s; sfx and bed 0.018 s
while any of threat, announcer speaking, personal, heavy or program impact is active, else 0.11 s; music 0.14 s
while dead, else 0.12 s while the own Uplink is channelled, else as sfx; voice 0.018 s while personal or heavy
impact is active, else 0.08 s.

### 2.4 Ducking (`A/mixModel.ts:109-164`)
File: `Private/Mixer/BusGains.{h,cpp}` reads this section as background only: every cut, trigger and timer below
is the logic's and arrives folded into `Audio::busGain` and `Audio::subBusDb`. The module does not act on
`Sound::duck`.

Per bus the largest cut of all active states wins (the cuts do not add). `protected` and `announcer` are never cut.

| State | sfx | bed | music | voice | Lasts |
|---|---|---|---|---|---|
| threat | -5.0 dB | -6.5 dB | -4.5 dB | | the sound's length clamped to 0.35..1.4 s from its start; a later, longer one extends it (`A/engine.ts:323-337`) |
| announcer speaking | -4.0 dB | -5.5 dB | -5.5 dB | | while an announcer file plays |
| a figure speaking | -4.0 dB | -3.5 dB | -4.5 dB | | while a figure's line plays |
| personal impact | -2.5 dB | | -3.2 dB | -2.8 dB | 0.16 s |
| heavy impact | -4.0 dB | -5.0 dB | -5.0 dB | -4.2 dB | 0.30 s (and personal for 0.30 s) |
| program impact | -4.5 dB | -5.0 dB | -4.5 dB | | 0.26 s |
| own Uplink channelled | | -4.0 dB | -5.2 dB | | while the state holds |
| safe in the own base | | | -2.0 dB | | while the state holds |
| dead | | | -7.5 dB | | while the state holds |

Triggers. A request carries a duck kind; without one the catalogue's default applies (`none` or `threat`, section
9) (`A/engine.ts:429-430`). What each kind starts (`A/engine.ts:339-376`):

| Duck kind | Starts |
|---|---|
| `threat` | threat for the played file's length clamped to 0.35..1.4 s; also silences non-urgent figure lines until then (6.4) |
| `personal` | personal 0.16 s |
| `heavy` | heavy 0.30 s and personal 0.30 s |
| `program` | program 0.26 s |
| `incomingSkillshot` | incoming skillshot 0.16 s (the own-cast sub-bus to -3.5 dB), heavy 0.20 s, personal 0.20 s |
| `interrupt` | interrupt 0.52 s (the incoming sub-bus to -10 dB) and threat for max(0.45 s, file length), clamped as above |

Each timer only ever extends (the later end wins). The gains are recomputed when a state starts and once more
after the last timer ends (threat: end + 40 ms; impacts: the latest end + 30 ms, at least 40 ms).

### 2.5 Music shaping filters
File: `Private/Mixer/Filters.{h,cpp}`. Section 5.6.

### 2.6 Crowd density (`A/matchBridge.ts:738-740`, `A/engine.ts:285-290`)
Each damage event between two Operatives notes the time. Entries older than 4.0 s are dropped. Density =
clamp(0, (count of entries of the last 2.2 s - 2) / 7, 1). The engine takes a new value only when it differs by at
least 0.04 from the one in use. Density at or above 0.45 also switches the music's bass carve on (5.6).

## 3. The voice pool (`A/pool.ts`, `A/engine.ts:15, 78, 392-396, 424`)
File: `Private/Voices/VoicePool.{h,cpp}`. Its own of this section: 24 voices, and the 25 ms fade of the voice
`Sound::steals` names. The seven admission checks, the gaps, caps and the choice of the victim are the logic's
(`native/client/audio/`); the module starts every sound of `Audio::sounds` and reports with `VoiceDropped` the
ones it could not start (file not loaded, spatial gain at or below 0.01, no free component) and every voice whose
sound has ended: the logic counts a voice until that report, because it knows no file's length (section 11 says
what happens without it). It holds 8 spare
components beside the 24, because a stolen voice still fades while its successor starts.

24 voices for effects; 4 of them are reserved for requests of priority 8 or more ("20 routine + 4 reserved").
Announcer, figure lines, music, beds and loops do not use the pool. Priority of a request = catalogue priority +
boost; higher is more important. A voice is counted until now ≥ its start + file length / rate.

Admission checks, in this order; the first that refuses ends the request (`A/pool.ts:69-131`):

1. **Gap of the id.** Refused if the same id started less than `gap` ms ago.
2. **Gap of the group.** If the sound has a group with a group gap, and (priority < 8 or the group is "strict"):
   refused if any sound of the group started less than the group gap ago.
3. **Same target.** If the request has a target key and priority < 8: refused if a request with the same key
   started less than 85 ms ago. (The table of last starts per key keeps at most 160 keys, the oldest goes.)
4. **Cap of the group.** If the group has a cap and that many of its sounds play: the oldest of them (earliest
   start) is taken; refused if its priority is higher than the request's, else it is stolen and the request plays.
5. **Cap of the id.** If `max` copies of the id play: the same rule with the oldest copy.
6. **Room.** A request of priority ≥ 8 may use all 24 voices; any other only 20, counted over the playing voices
   of priority < 8. It plays without stealing if fewer than 24 voices play in all and its own count is below its
   limit.
7. **Stealing when full.** Candidates: all voices for priority ≥ 8, else only the voices of priority < 8. The
   victim is the one of lowest priority, among equals the oldest. Refused if there is no victim or the victim's
   priority is higher than the request's (an equal one is stolen).

A stolen voice fades out over 25 ms (gain to 0 with a time constant of 25/3 ms, stopped after 25 ms)
(`A/engine.ts:395, 433-444`). The checks 4 and 5 return before 6: a group or id steal does not look at the room.
The pool's counters (played, stolen, dropped full, cap, gap, group, target) are a debug report only.

## 4. Spatialisation (`A/mixModel.ts:209-240`)
File: `Private/Voices/Spatial.{h,cpp}`: the whole section is its own, as one pure function.

The listener is the camera's focus on the ground (`A/matchBridge.ts:572`, `game/game.ts:2807`), `zoom` = camera
distance / default distance, and `width` = the view's aspect / (16/9), at least 1. A request without a position has
gain 1 and pan 0. The logic decides at the same listener what is started at all (a sound above gain 0.01, a figure's
line from 0.22 on): CyberlaneGame hands the camera to the logic as the intent `CameraFocus` and to the module with
`SetListener` (sounds belong to what the screen shows, not to the own figure's place: the
port's logic had listened at the own Operative and dropped a fight on the screen 32 m or more from it).

```
z    = clamp(0.65, zoom, 1.65)
w    = clamp(1, width, 3)
dx   = (x - listenerX) / z / w
dy   = (y - listenerY) · 1.2 / z
d    = hypot(dx, dy)
gain = 1                                   if d <= 11
     = 0                                   if d >= 32
     = (1 - (d - 11) / (32 - 11)) ^ 1.6    otherwise
pan  = 0 if mono, else clamp(-0.85, (dx / 13.5) · 0.85, 0.85)
```
Constants: near 11 m, far 32 m, largest pan 0.85, reached 13.5 m to the side of the focus at the default zoom (the
screen's edge). x is east, so a positive pan is right. A figure's positional line: section 6.3.

The width is the Unreal client's (the browser had none, every view was heard as if 16:9). The view's
side edge on the focus's row lies 24 m · tan(17.5°) · aspect from the focus at the default distance: 11.35 m at 3:2
(3840 x 2560), 13.45 m at 16:9, 18.08 m at 3440 x 1440. A view of 16:9 or narrower keeps the numbers
above exactly (at 3:2 the fade begins at 11 m, 0.35 m inside the view's edge on the focus's row). A wider view stretches the side distance by its width, so that its edge is heard as a 16:9 edge is (pan
0.847, gain 0.82); unstretched, the top corners of a 3440 x 1440 view were at gain 0.04 (−28 dB) and the outer quarter
of each side had one pan. The depth is not stretched (the vertical field of view is the same on every screen).

`CyberlaneSpatialize(Listener, Position, bMono)` is this formula and nothing else; the default distance is 24 m
(`Game.md`, section 5), so `Listener.Zoom` = camera distance / 24. Values the test `Cyberlane.Audio.Spatial`
checks, the sound D metres east of the focus (same y), as gain / pan, each within 0.001:

| Zoom | D = 0 | D = 11 | D = 20 | D = 32 | D = 40 |
|---|---|---|---|---|---|
| 0.65 | 1 / 0 | 0.5885 / 0.85 | 0.0107 / 0.85 | 0 / 0.85 | 0 / 0.85 |
| 1 | 1 / 0 | 1 / 0.6926 | 0.4085 / 0.85 | 0 / 0.85 | 0 / 0.85 |
| 1.65 | 1 / 0 | 1 / 0.4198 | 0.9160 / 0.7632 | 0.4420 / 0.85 | 0.2032 / 0.85 |

Further: 5 m west at zoom 1: 1 / −0.3148; 20 m north (same x) at zoom 1: 0.2135 / 0; 5 m east at zoom 3 (counts
as 1.65): 1 / 0.1908; with `bMono` every pan is 0 and the gains stay. With width 1.34375 (3440 x 1440) at zoom 1:
18.0771 m east or west 0.8198 / ±0.8470, 20 m north 0.2135 / 0; at zoom 1.375, 25 m east 0.8143 / 0.85; width 0.5
counts as 1 (11 m east: 1 / 0.6926), width 5 as 3 (30 m east: 1 / 0.6296).

## 5. Music (`A/musicPlayer.ts`, `A/musicDirector.ts`)
File: `Private/Music/MusicPlayer.{h,cpp}`. Its own: 5.1 (the switch of modes), 5.2, 5.3, 5.4, 5.7 and of 5.8 the
steps 4 and 5. The logic's, arriving in `view::Music`: which mode is in force (`mode`; the browser's "none" is
`Silent`, the end sequence is `MatchEnd`), the director of 5.5 (`intensity`), the states of 5.6 (`lowpassHz`,
`bassCarveDb`, applied by `Private/Mixer/Filters.{h,cpp}`), the stinger's choice (`stinger`), the beds' lift
(`bedLift`), and the steps 1 to 3, 6 and 7 of 5.8, except that the module's subsystem fades the playing effects
and stops the loops when the mode becomes `MatchEnd` (`../Audio.md`, section 3.2).

### 5.1 Modes
`menu`, `match`, none (`A/musicPlayer.ts:6`). The client starts in `menu` and returns to it when a match is left
(`main.ts:34, 78`); a match's bridge sets `match` when it is made (`A/matchBridge.ts:204`). A switch of mode
(`A/musicPlayer.ts:54-66`): a pending end stinger is cancelled, a playing stinger stops within 0.05 s, whatever
plays (menu theme, stems, beds) fades to 0 with a time constant of 0.35/3 s and stops after 0.35 s (stems and beds
0.40 s); then the new mode starts. Entering `match` sets the intensity to calm.

### 5.2 Menu themes (`A/musicPlayer.ts:135-158`)
`menu_theme_a` and `menu_theme_b` alternate, a first: each entry into the menu and each end of a theme takes the
next one (a theme is not looped; when it ends the other starts). A theme fades in linearly from 0.001 to 1 over
0.55 s. Lengths of the delivered files: a 73.57 s, b 74.21 s.

### 5.3 Stems
Four stems, one per intensity (`A/musicPlayer.ts:16-21`): base = `match_base`, calm = `match_loop`, objective =
`match_objective`, core = `match_core`. Each file is 32.000 s, 44.1 kHz stereo; the score is 120.00 BPM, so one bar
is 2.000 s and a stem is 16 bars (`A/musicDirector.ts:18-19`). All stems loop at once and in phase; only the stem
of the current intensity has gain 1, the others 0. Start (`A/musicPlayer.ts:160-188, 209-227`): the calm stem
starts 0.05 s after it is ready (that instant is the origin of the bar grid); every other stem starts when it is
loaded, at the offset (time since the origin) modulo its length. A stem that starts audible rises from 0 to 1 with a
time constant of 0.35 s. All stems go through the low-pass and the bass carve of 5.6 into the music bus.

### 5.4 Changing the intensity (`A/musicPlayer.ts:68-88`)
| Transition | Starts | Crossfade (linear, the new stem to 1, all others to 0) |
|---|---|---|
| to base | 0.015 s from now | 0.35 s |
| from base to any | 0.015 s from now | 0.70 s |
| to core (not from base) | the next quarter bar (0.5 s grid) | 0.45 s |
| from calm to objective | the next half bar (1.0 s grid) | 0.85 s |
| any other (objective to calm, core to objective, core to calm) | the next half bar (1.0 s grid) | 1.35 s |

"The next grid point" (`A/musicDirector.ts:77-82`): the origin if now is not after it, else origin + ceil((now -
origin + 0.04) / grid) × grid: a point less than 40 ms ahead is skipped. Until the start every stem holds its
current gain.

### 5.5 The director (`A/musicDirector.ts:23-75`, signals from `A/matchBridge.ts:736-762`)
State calm at the start of a match. Each frame, from five signals:

- `coreExposed` = any Core that stands is vulnerable, or the own Core was hit less than 6.0 s ago
- `objectiveActive` = the Relay is being captured by someone, or the Wrecker stands or its remains are seen, or a
  Wrecker mech marches, or an outer Node, a middle Node or a Gate was hit less than 5.0 s ago
- `heavyFight` = at least 3 damage events between Operatives in the last 4.0 s
- `inSafeBase` = the own Operative is alive, within the own base's radius of its centre, and the own Core was not
  hit in the last 3.0 s
- `dead` = the own Operative is not alive

Rules, first that applies:
1. `inSafeBase` or `dead`: **base**; the objective hold is cleared.
2. `coreExposed` now or less than 10 s ago: **core**.
3. `objectiveActive` or `heavyFight` now, or either less than 10 s ago while neither in base nor dead: **objective**.
4. else **calm**.

The hold is 10.0 s (`EXIT_HOLD_SECONDS`): a raised state stays 10 s after its cause ended; the Core's hold is not
cleared by the base, so leaving the base goes straight back to core. Forced base: when the own Operative respawns
and when its own Uplink arrives, the fight list is emptied, the director is set to base with the objective hold
cleared, and the intensity base is sent at once (`A/matchBridge.ts:333-339, 357-366`). After the match is decided
the director is no longer asked.

### 5.6 Low-pass and bass carve (`A/musicPlayer.ts:90-102, 161-172`; inputs `A/engine.ts:275-281`)
File: `Private/Mixer/Filters.{h,cpp}` (the two filters sit on the stems' submix, where
`Private/Music/MusicPlayer.{h,cpp}` sends the four stems). The logic picks the state and sends the cutoff as
`Music::lowpassHz` and the carve as `Music::bassCarveDb`; the module picks the time constant from the target:
cutoff at or below 680 Hz 0.16 s, up to 2400 Hz 0.20 s, up to 3600 Hz 0.022 s, above 0.28 s; carve below 0 dB
0.022 s, at 0 dB 0.14 s. (The browser's one further case, 0.022 s for a cutoff of the base or the Uplink that is
reached during a program impact, is not carried by the seam and is not reproduced.)

Low-pass on the stems (Q 0.707), cutoff by the first state that holds:

| State | Cutoff | Time constant |
|---|---|---|
| dead | 680 Hz | 0.16 s |
| safe in the own base | 2000 Hz | 0.20 s |
| own Uplink channelled | 2400 Hz | 0.20 s |
| program impact active (2.4) | 3600 Hz | 0.022 s |
| none | 18000 Hz | 0.28 s |

(The time constant is chosen in the order dead, program impact, base or Uplink, none: with program impact during
base or Uplink the cutoff is the base's or Uplink's and the time constant 0.022 s.)

Bass carve: a peaking filter at 85 Hz, Q 1.1; -4.8 dB (time constant 0.022 s) while heavy impact or program impact
is active or the crowd density is ≥ 0.45, else 0 dB (time constant 0.14 s).

### 5.7 Beds (`A/musicPlayer.ts:9, 189-206`)
Two loops on the bed bus under every match, started with the match's music once both are loaded and rising from 0
with a time constant of 0.45 s: `district_bluehour_loop` (gain 0.85, 36.0 s, stereo) and `district_rain_loop` (gain
1, 24.0 s, stereo). They stop with a change of mode (5.1) and stay through the end sequence.

### 5.8 The end of a match (`A/matchBridge.ts:764-776`, `A/musicPlayer.ts:104-133`, `A/engine.ts:492-529`)
In the frame the view names a winner, once:
1. Threat badges and edge cues are cleared; subtitles stay.
2. All playing effects except `core_destroyed` fade over 40 ms; the pool is emptied; all loops stop at once; the
   figures' waiting lines and all waiting announcer calls except the end's own (`core_destroyed_own`,
   `core_destroyed_enemy`, `victory`, `defeat`, `draw`) are dropped; a line being spoken is spoken to its end; all
   duck timers, the Uplink, base and dead states and the crowd density are reset.
3. From now on only these start (`A/matchEnd.ts:10-28`): the effect `core_destroyed`, every effect of the group
   `ui`, the five announcer calls above, the figure occasion `victory`. No loop starts.
4. The stems fade with a time constant of 0.22/3 s and stop after 0.27 s; the beds stay and move to 1.45 × their
   gain with a time constant of 0.35 s; the music mode becomes none.
5. After a breath of 1.35 s the stinger plays on the music bus at gain 0.95: `victory` (6.80 s) if the viewer's
   team won, else `defeat` (3.70 s), also on a draw.
6. The announcer call `victory`, `defeat` or `draw` is queued 2.15 s after the winner is known.
7. If the viewer's team won, the own figure's `victory` line is requested 4.1 s after the winner is known.

Leaving the match (`A/matchBridge.ts:841-850`): everything of the world stops, the announcer and a figure's line
are cut (announcer: gain to 0 with a time constant of 0.02 s, stopped after 0.06 s; line: 40 ms), queues and
cooldowns are reset, subtitles and cues are cleared, the mode goes to `menu`.

## 6. Announcer, speech channel, figure lines

### 6.1 The announcer's queue (`A/announcerModel.ts:129-263`)
File: `Private/Speech/SpeechPlayer.{h,cpp}` reads this section as background: queue, cooldowns, variants,
follow-ups, busy time and the choice of the voice are the logic's. Each file to speak arrives as one `Line` with
the id `announcer/<voice>/<file>` (a follow-up is a `Line` of its own, sent after the `SpeechEnded` of the file
before it). The module's own: announcer files play at `Line::gain`, unplaced, on the announcer bus; the preview
(`LineKind::Preview`) stops a line in progress with a fade of 80 ms; the cut when a match is left (gain to 0,
stopped after 0.06 s).

An event is refused when the same event was accepted less than its cooldown ago; `kill_ally` and `death_ally` are
refused when a call of higher priority is already waiting. Otherwise a variant is picked and the call waits with
its expiry = now + time-to-live (never, where the table says ∞). An event of priority ≥ 95 removes all waiting
calls below 95. Order of leaving: highest priority, among equals the earliest. When `victory`, `defeat` or `draw`
leaves the queue, the queue is emptied. Waited past its expiry: dropped. Nothing leaves while the announcer is
locked (a call and its follow-ups play) or before "busy until".

Variants: rotated per event (turn 0, 1, 2, …), skipping sponsor variants once one sponsor variant was used in the
match (if only sponsor variants remain they are used); `wrecker_spawned` uses variant 1 the first time and variant
2 every later time. Sponsor variants: `match_start_3`, `node_lost_own_2`, `victory_2`.

Follow-ups (`A/announcerModel.ts:187-197`): with a lane (only on maps with more than one lane, and only for
structures of the top or bottom lane) the call is followed by `lane_top` or `lane_bottom` (rotating its three
takes) 0.10 s after the first file ended; with a Core follow-up by `core_exposed_own` or `core_exposed_enemy`
(always its first variant) 0.30 s after the previous file ended. Both can follow one call, lane first.

Timing in the engine (`A/engine.ts:553-701`): a call may be queued after a delay (table 9.3, "delay"). When a call
starts: locked, busy until now + 1.4 s while its files load; when its first file plays: busy until now + its length
+ for each follow-up (its delay + its length, 1.4 s if unknown) + 0.22 s; the duck state "announcer speaking" holds
while a file plays (not in the gaps before follow-ups). When the last file ended: unlocked, busy until now + 0.22 s,
the speech channel is freed. Announcer files play at gain 1, unplaced, on the announcer bus. If the first file
cannot be loaded, the subtitle is shown for 2.0 s with the call's and its follow-ups' texts joined by spaces and
the call ends.

Voices: six directories `art/audio/announcer/<voice>/` with the same 57 files each: `robot_system`, `stadium`,
`anchor`, `system`, `robot_arena`, `robot_mascot` (the order of the setting's list, 2.3; their sets: 9.1); the
setting `announcer` chooses. A file missing in the chosen voice is taken from `stadium` (`A/engine.ts:582-586`). Speaker name in
subtitles: "MERIDIAN". Preview button of the sound settings: stops announcer and figure line (line fade 80 ms) and
plays `gate_down_enemy` of the chosen voice with the subtitle "Enemy Gate breached." (`A/engine.ts:704-714`).

Kill calls (`A/announcerModel.ts:266-328`). Per seat: a streak (kills without dying; reset on death) and a multi
count (kills with at most 10.0 s between them; a kill counts only when killer and victim are of different teams).
One call per kill, first that applies: multi count ≥ 2 → `multi2/3/4_own` if the killer is of the viewer's team,
else `_enemy` (count capped at 4); the victim had a streak ≥ 3 → `shutdown_enemy` if the victim is of the viewer's
team, else `shutdown_own`; the victim is the viewer → `death_you`; of the viewer's team → `death_ally`; the killer
is the viewer → `kill_you`; else `kill_ally`. Then, when the killer's streak has just reached 3 or 5:
`streak3_you` / `streak5_you` if the killer is the viewer, `streak3_enemy` / `streak5_enemy` if the killer is of
the other team (nothing for a teammate).

Other triggers (`A/matchBridge.ts`): `first_wave` on the wave event of wave 1 (`:390`); `match_start` 2.15 s after
the horn (`:715`); `core_under_fire_own` on every damage to the own Core (the cooldown of 20 s thins it) (`:476`);
`core_destroyed_*` 0.42 s after the event (`:508`); `gate_down_*` after 0.36 s with lane and, if that team's Core
was not yet vulnerable, the Core follow-up (`:511-519`); `gate_restored_*` with lane (`:521`); `node_lost_own` /
`node_destroyed_enemy` after 0.34 s with lane, for outer and middle Nodes (`:525-527`); `relay_captured_*` after
0.24 s (`:538`); `wrecker_spawned` (`:541`); `wrecker_taken_*` with lane 0.42 s after the fallen Wrecker hits the
ground, or 1.68 s after the event if no landing is seen (`:256-263, 543-553`); `core_sealed_*` when a standing
Core stops being vulnerable (`:656`); `relay_open` when the Relay comes up after having been down (`:699`);
`relay_contested_own` by the rule below (`:701`). The catalogue's `streak*`, `shutdown*` and `multi*` come from
the kill rule only.

Relay contested (`A/relayContest.ts`): the progress counts while the viewer's team owns the Relay and another team
is named as capturing. The call is due in the first update in which that progress is higher than in the update
before, once per attempt; the attempt ends (and the rule re-arms) when the progress is absent or ≤ 0.

### 6.2 The speech channel (`A/speechChannel.ts`)
File: `Private/Speech/SpeechPlayer.{h,cpp}`. The order of the channel, the breath of 0.3 s and the stale times
are the logic's: it sends the next `Line` only after `SpeechEnded` of the one before. The module's own: one line
sounds at a time and nothing but a preview cuts it; it sends `SpeechStarted{serial, seconds, leadSilence}` in the
frame a line begins to sound (length and leading silence from `Content/Audio/catalogue.json`) and
`SpeechEnded{serial}` in the frame it has ended, was cut, or could not be played. A figure's line plays as 6.3
"Playback" says: `Line::positional` chooses between the own figure's form and another figure's.

One channel for MERIDIAN and the figures. Nothing cuts a line that has started. While a line is spoken and for a
breath of 0.3 s after its end, nothing starts. Then: the announcer's next call if one may leave its queue; if
announcer calls wait but may not leave yet (busy time), nothing starts (figures do not overtake); else the waiting
figure line of highest priority, among equals the earliest. A figure's line that waited past its stale time is
dropped, never played late. The channel is asked every frame and at every end of a line.

### 6.3 Figure lines (`A/voiceDirector.ts`, `A/engine.ts:782-840`, `A/matchBridge.ts:792-811`)
Occasions with cooldown (same figure, same occasion) and stale time:

| Occasion | Cooldown s | Stale after s | Trigger (own figure unless said) |
|---|---|---|---|
| `select` | 0 | 1 | figure chosen in the room: plays the figure's `matchStart` line, else its `death` line; outside the channel (it stops a line in progress with an 80 ms fade), gain 1, unplaced (`A/engine.ts:717-741`) |
| `matchStart` | once | 6 | from 3.8 s after the horn, when the announcer is not busy; retried each frame until said or 8.5 s after the horn |
| `kill` | 6 | 3.5 | the killer's line when it killed an Operative of the other team (any seat) |
| `death` | 3 | 2.5 | the victim's line (any seat); only with `moreLines` |
| `buying` | 45 | 3 | a purchase |
| `lowIntegrity` | 40 | 2 | first frame below 30 % Integrity in a life (re-armed on respawn) |
| `skillshotHit` | 25 | 2 | an own line-shaped Program damaged an enemy Operative |
| `beforeHit` | 35 | 1.5 | an own attack or cast released at an enemy Operative |
| `hitTaken` | 30 | 2 | damage from a seen Operative |
| `nodeDestroyed` | 20 | 3 | an enemy outer or middle Node fell |
| `impressed` | 60 | 3 | a teammate (not the viewer) killed an enemy Operative; only with `moreLines` |
| `fogHit` | 30 | 2 | damage with no known attacker and not from the world |
| `victory` | once | 6 | 4.1 s after a won match; plays the figure's `kill` line, else its `matchStart` line |

**`moreLines`** (setting, default off): off, a figure speaks only on `kill`; on, on every occasion
(`A/voiceDirector.ts:162-169`). The `select` preview is not bound by it.

Checks of a request, in order (`A/engine.ts:782-801`, `A/voiceDirector.ts:237-263`): the match is not over (or the
occasion is `victory`); the figure has a line for the occasion; the file is loaded (else loading starts and nothing
is said); for another seat's figure its position must be known and the spatial gain there at least 0.22; not
during a threat duck unless the priority is ≥ 3 or the occasion is `select` or `victory`; the cooldown; the
**global gap of 6.5 s** since the last accepted line of any figure (other than `select`), applied only to
priority < 2 and not to `select`, `matchStart`, `victory`. Priorities: own figure 2, own `matchStart` 3, own
`victory` 3, other figures 1.

Playback: on the voice bus. Own figure: gain 1, pan 0. Another figure: gain 0.62 + 0.38 × spatial gain, pan =
spatial pan × 0.5 (position at the time of the request). The duck state "a figure speaking" holds while it plays.
Speaker name in subtitles: the figure's id in capitals.

Lines and their texts (`A/voiceDirector.ts:25-124`); file = `art/audio/voices/<figure>/<line>.mp3`:

| Figure | Occasion: line id: text |
|---|---|
| lux | matchStart: `lux_match_start`: "Chat, we're live. Try to keep up." · skillshotHit: `lux_focus_clip_that`: "Hold still. Hold still. Clip that." · lowIntegrity: `lux_low_integrity`: "Not the face. NOT the face!" · kill: `lux_kill_on_halo`: "And that's why I get the close-ups!" |
| hush | matchStart: `hush_match_start`: "Let us be gentle with each other... as far as the rules allow." · beforeHit: `hush_before_hit`: "I am sorry... about this." · kill: `hush_kill`: "Rest now. You will be back in a moment." · death: `hush_death`: "Ah... My turn." |
| magpie | matchStart: `magpie_match_start`: "Dolores, say hello to the nice people!" · kill: `magpie_kill_steal`: "Ooh, is that yours? Not anymore!" · hitTaken: `magpie_hit_taken`: "Ouch! Son of a socket wrench, that stung!" · death: `magpie_death`: "Hah! Worth it!" |
| halo | matchStart: `halo_match_start`: "Hello, district! Four more seasons." · kill: `halo_kill`: "This one's for the fans!" · buying: `halo_buying`: "The label will bill me for that." · death: `halo_death`: "Please... don't use that take." |
| afk | matchStart: `afk_match_start`: "Is it on? ... It's on." · kill: `afk_kill`: "Huh... that branch works." · death: `afk_death`: "Okay. That's a bug. Mine or yours?" · impressed: `afk_impressed`: "Wait. Wait, show me how you did that." |
| oma | matchStart: `oma_match_start`: "Shall we? I have a programme at nine." · nodeDestroyed: `oma_node_destroyed`: "Load-bearing weld, left side. I told them." · kill: `oma_kill`: "You telegraph, dear." · death: `oma_death`: "At my age one sits down when one can." |
| opal | matchStart: `opal_match_start`: "Perfection doesn't age." · kill: `opal_kill`: "Flawless." · death: `opal_death`: "This unit will be... I will be right back." · buying: `opal_buying`: "New season. New me." |
| volty | death: `volty_death_four_seasons`: "...four seasons." |
| mvp | matchStart: `mvp_match_start`: "Welcome to the demo. Please hold your questions." · kill: `mvp_kill`: "That feature is now live." · death: `mvp_death`: "This is a known issue." · buying: `mvp_buying`: "Thank you to our investors. Both of them." |
| sudo | matchStart: `sudo_match_start`: "Thank you for holding. How can I ruin your day?" · kill: `sudo_kill`: "Ticket closed." · death: `sudo_death`: "Have you tried... Ugh. Respawning." · fogHit: `sudo_fog_hit`: "That wasn't in your vision, sweetie. I checked server-side." |

## 7. Subtitles and visual cues (`A/cuesModel.ts`, `A/engine.ts:643, 762-837`)
A subtitle is raised when a file starts to sound, whatever the volumes or mute.
- Announcer: one subtitle per file (the call, then each follow-up), for the file's length.
- Figure line: the leading silence is measured (first sample at or above 4.5 % of the file's peak, searched in
  2 ms steps within the first 0.35 s; 0 if the peak is below 0.0001). If it is above 25 ms the subtitle comes that
  much later and lasts max(0.6 s, length - silence); else at once for the file's length. It is not shown if the
  line was stopped meanwhile.
- Shown for clamp(1.8 s, duration + 0.65 s, 6.0 s) (`A/cuesModel.ts:108`).
- Wrapping: whitespace collapsed; at most 2 lines of at most 40 characters, broken at words; text beyond that ends
  with "…" after trailing ".,;:" and spaces are removed (`A/cuesModel.ts:49-79`). The rows are drawn joined by a
  space.
- At most one entry per kind; a new announcer entry removes every entry, a new voice entry only a voice entry; at
  most 2 entries (`A/cuesModel.ts:109-114`).
- Shown only with the setting `subtitles`; size by `subtitleScale` (1, 1.5, 2).

Threat badges (setting `visualCues`), in this order (`A/cuesModel.ts:139-151`, `A/matchBridge.ts:782-787`):
"STRUCTURE LOCK" (danger; an enemy structure that stands targets the own Operative), "STUNNED" or "ROOTED" (danger;
stunned wins), "CORE UNDER FIRE" (danger; own Core hit less than 5.0 s ago), else "CORE EXPOSED" (warn; own Core
vulnerable).

Edge cues (setting `visualCues`): direction from the source relative to the listener: centre if the source is
unknown or nearer than 2.5 m, else left or right if |dx| ≥ |dy|, else top or bottom (`A/cuesModel.ts:85-96`). A cue
with the same direction and label only extends the existing one; at most 6. Slots: centre and top "upper", bottom
"lower", left, right.

| Label | Severity | Lasts | Source | Trigger |
|---|---|---|---|---|
| "CORE UNDER FIRE" | danger | 2.2 s | own Core | damage to the own Core |
| "UNSEEN HIT" | warn | 1.3 s | none (centre: never points at fog) | damage ≥ 25 from an unknown attacker by basic attack or Program, at most every 4.0 s |
| "RELAY SECURED" / "ENEMY RELAY" | objective | 2.0 s | the Relay | Relay captured by the own / the other team |
| "WRECKER UP" | objective | 2.2 s | the pit | Wrecker spawned |
| "INCOMING AREA" | warn | 1.3 s | the telegraph | an enemy ground telegraph appears |
| "RELAY CONTESTED" | warn | 2.0 s | the Relay | the rule of 6.1 |

## 8. Loops (`A/engine.ts:446-489`, `A/matchBridge.ts:271-303, 575-595`)
File: `Private/Voices/Loops.{h,cpp}`. The logic decides which loops live, what each follows, and its gain
(catalogue gain × request gain, in `Loop::gain`), rate, bus and time constant (`Loop::smoothing`); "unplaced" is
`Loop::positional` false. The module's own: a loop is kept by `Loop::key`, starts silent, moves gain and pan with
`Loop::smoothing`, moves the rate with 0.05 s (at once while silent, gain ≤ 0.005), and a loop that left
`Audio::loops` fades to silence with its last `smoothing` and is then stopped.

One loop per id. It is started silent the first time a position is given and never stops before the match's world
stops; with no position it fades to gain 0. Gain = catalogue gain × request gain × spatial gain (1 if "unplaced"),
gain and pan moved with a time constant of 0.08 s unless given. Rate: set at once when the loop comes up from
silence, else moved with a time constant of 0.05 s. Silent means gain ≤ 0.005. No loop starts after the match is
decided.

| Loop | Bus | Catalogue gain | File length | Follows | Rate, gain, time constant |
|---|---|---|---|---|---|
| `drone_melee_move_loop` | bed | 0.52 | 1.2 s | the moving melee drone (or any drone neither ranged nor siege) nearest to the listener | 1, 1, 0.08 s |
| `drone_ranged_move_loop` | bed | 0.50 | 2.0 s | the nearest moving ranged drone | same |
| `drone_siege_move_loop` | bed | 0.58 | 2.0 s | the nearest moving siege drone | same |
| `swarm_hum_loop` | bed | 0.55 | 2.0 s | the nearest neutral of subtype `discs` (moving or not) | same |
| `uplink_channel_loop` | sfx | 0.95 | 2.0 s | the leading Uplink channel: the own one if active, else the nearest active one | rate 0.86 + 0.68 × progress; gain 0.84 + 0.36 × progress and unplaced (own), 0.62 + 0.28 × progress (other); 0.035 s, 0.03 s when it ends |

"Moving" = move speed above 0 and a displacement this frame. While the leading Uplink channel is the own one, the
state "own Uplink channelled" of 2.4 and 5.6 is on. The two beds of 5.7 are the music player's.

## 9. The catalogue

### 9.1 Delivered files (`art/audio/`, 795 files, 62 MB)
What the browser ships (`assets.ts:8-17`): `sfx/*/*.ogg`, `music/*.ogg`, `voices/*/*.mp3` without `*_sample.mp3`,
`*_dry.mp3`, `round1/`, `designs/`, `dialogues/`, and `announcer/*/*.mp3` without `*_sample.mp3`. The id of a file
is its name without extension (announcer: `<voice>/<name>`).

The last four columns are the sound sets (`Private/Sets/<Name>.cpp`; the form of the file is in this sheet's
introduction): the registrant's name with the set id in brackets, the content path, `DefaultBus` and
`bPreloadWithMatch` of its `FCyberlaneSoundSetEntry`. 24 sets: 7 + 1 + 10 + 6.

| Directory | Shipped | Format | Not shipped | Set: registrant (set id) | Content path | DefaultBus | bPreloadWithMatch |
|---|---|---|---|---|---|---|---|
| `sfx/lane/` | 13 | Ogg Vorbis 44.1 kHz mono | `previous/` 10 ogg, `raw/` 13 mp3 | `SfxLane` (`sfx/lane`) | `/Game/Audio/sfx/lane` | `Sfx` | true |
| `sfx/combat/` | 67 | same | `previous/` 30 ogg | `SfxCombat` (`sfx/combat`) | `/Game/Audio/sfx/combat` | `Sfx` | true |
| `sfx/structures/` | 24 | same | `previous/` 14, `raw/` 6 | `SfxStructures` (`sfx/structures`) | `/Game/Audio/sfx/structures` | `Sfx` | true |
| `sfx/jungle/` | 19 | same | `previous/` 13, `raw/` 14 | `SfxJungle` (`sfx/jungle`) | `/Game/Audio/sfx/jungle` | `Sfx` | true |
| `sfx/programs/` | 25 | same | `previous/` 38, `raw/` 10 | `SfxPrograms` (`sfx/programs`) | `/Game/Audio/sfx/programs` | `Sfx` | true |
| `sfx/ui/` | 13 | same; `victory` and `defeat` stereo | `previous/` 2, `raw/` 5 | `SfxUi` (`sfx/ui`) | `/Game/Audio/sfx/ui` | `Protected` | true |
| `sfx/ambience/` | 2 | Ogg Vorbis 44.1 kHz stereo | `raw/` 3 | `SfxAmbience` (`sfx/ambience`) | `/Game/Audio/sfx/ambience` | `Bed` | true |
| `sfx/` | | | `provenance.jsonl`, `sample_damage_types.mp3`, `sample_lane.mp3` | no set | | | |
| `music/` | 6 | Ogg Vorbis 44.1 kHz stereo | `previous/` 6 ogg (`<name>__pre_v2`, `__pre_v3`), `raw/` 5 mp3 (`<name>__r<n>t<n>`), `provenance.jsonl`, `sample_music.mp3` | `Music` (`music`) | `/Game/Audio/music` | `Music` | true |
| `voices/<figure>/` | 37 in ten directories (4 per figure, volty 1) | MP3 44.1 kHz mono | per figure `<figure>_sample.mp3`; `volty_death_four_seasons_dry.mp3`; `round1/` (earlier takes, 52 files), `designs/` (3 wav, 2 lists), `dialogues/` (3 mp3), `cast_sample.mp3`, `provenance.jsonl` | ten sets, `Voice<Figure>` (`voices/<figure>`): `VoiceAfk` (`voices/afk`), `VoiceHalo` (`voices/halo`), `VoiceHush` (`voices/hush`), `VoiceLux` (`voices/lux`), `VoiceMagpie` (`voices/magpie`), `VoiceMvp` (`voices/mvp`), `VoiceOma` (`voices/oma`), `VoiceOpal` (`voices/opal`), `VoiceSudo` (`voices/sudo`), `VoiceVolty` (`voices/volty`) | `/Game/Audio/voices/<figure>`, for `VoiceAfk` `/Game/Audio/voices/afk` | `Voice` | false |
| `announcer/<voice>/` | 57 in each of six directories = 342 | MP3 44.1 kHz mono | per voice `<voice>_sample.mp3`; `candidates.json`, `provenance.jsonl`, `README.md` | six sets, `Announcer<Voice>` (`announcer/<voice>`): `AnnouncerRobotSystem` (`announcer/robot_system`), `AnnouncerStadium` (`announcer/stadium`), `AnnouncerAnchor` (`announcer/anchor`), `AnnouncerSystem` (`announcer/system`), `AnnouncerRobotArena` (`announcer/robot_arena`), `AnnouncerRobotMascot` (`announcer/robot_mascot`) | `/Game/Audio/announcer/<voice>`, for `AnnouncerRobotSystem` `/Game/Audio/announcer/robot_system` | `Announcer` | false |

`DefaultBus` is the bus of a sound the view names no bus for: a `Line` (announcer and figure lines), and what the
music player plays by itself (stems and menu themes on `Music`, the two beds on `Bed`; the stingers `victory` and
`defeat` of `sfx/ui/` go to `Music` by the music player's own rule, 5.8). A `Sound` and a `Loop` carry their bus.
`bPreloadWithMatch` true: every match loads the set by the tiers of section 10; false: a match loads the set only
when it is the chosen announcer voice or the voice of a figure of the roster.

163 effects (nine of them added for section 11), of them 4 stereo: the two beds and the stingers `sfx/ui/victory.ogg` and `sfx/ui/defeat.ogg`. Sum
shipped: 548 files. Effect names: `<thing>_<action>`, takes
numbered `_2`, `_3` or `_01..03`, loops end in `_loop`, viewer-side variants in `_own` / `_enemy` / `_ally`.

### 9.2 Effects: the rule of each sound id (`A/soundMap.ts:60-233`)
File = `art/audio/sfx/<directory>/<id>.ogg`. "Prio" is the pool priority (higher wins; ≥ 8 may use the reserved
voices). Bus: the default is `protected` for priority ≥ 8, else `sfx`; the table shows the bus in force. "Max" =
copies at once; "gap" = least time between two starts of the id. Group: name, copies of the group at once, least
time between starts in the group; "strict" = the group gap also binds priority ≥ 8. Duck = the default duck kind.
Tilt and pan scale are not properties of an id: they come with the request (9.4).

**`sfx/lane/`**

| Id | Prio | Gain | Max | Gap ms | Bus | Group (max, gap ms) | Duck |
|---|---|---|---|---|---|---|---|
| `drone_melee_move_loop` | 1 | 0.52 | 1 | 0 | bed | | |
| `drone_ranged_move_loop` | 1 | 0.50 | 1 | 0 | bed | | |
| `drone_siege_move_loop` | 1 | 0.58 | 1 | 0 | bed | | |
| `drone_melee_attack` | 2 | 0.22 | 2 | 165 | sfx | `drone_atk` (2, 155) | |
| `drone_ranged_shot` | 2 | 0.25 | 2 | 165 | sfx | `drone_atk` (2, 155) | |
| `drone_siege_mortar_fire` | 3 | 0.62 | 2 | 160 | sfx | | |
| `drone_siege_mortar_impact` | 3 | 0.68 | 2 | 160 | sfx | | |
| `drone_hit_metal_01`, `_02`, `_03` | 1 | 0.18 | 1 | 180 | sfx | `drone_metal` (2, 170) | |
| `drone_melee_death` | 3 | 0.54 | 2 | 130 | sfx | `drone_die` (2, 110) | |
| `drone_ranged_death` | 3 | 0.54 | 2 | 130 | sfx | `drone_die` (2, 110) | |
| `drone_siege_death` | 4 | 0.74 | 2 | 130 | sfx | | |

**`sfx/combat/`**

| Id | Prio | Gain | Max | Gap ms | Bus | Group (max, gap ms) | Duck |
|---|---|---|---|---|---|---|---|
| `op_attack_ranged` | 5 | 0.84 | 3 | 80 | sfx | `op_atk` (2, 75) | |
| `op_attack_melee` | 5 | 0.86 | 3 | 80 | sfx | `op_melee` (2, 75) | |
| `op_atk_<f>`, `op_atk_<f>_2`, `op_atk_<f>_3` for f = sudo, hush, lux, magpie, volty, halo, afk, oma, opal, mvp (30 ids) | 5 | 0.96 | 3 | 80 | sfx | `op_atk` (4, 25) | |
| `op_hit_sudo`, `op_hit_lux`, `op_hit_volty`, `op_hit_afk` | 6 | 0.92 | 3 | 55 | sfx | `op_hit` (3, 45) | |
| `op_hit_halo`, `op_hit_oma`, `op_hit_mvp` | 6 | 0.96 | 3 | 55 | sfx | `op_hit` (3, 45) | |
| `op_hit_opal` | 6 | 0.98 | 3 | 55 | sfx | `op_hit` (3, 45) | |
| `op_hit_hush` | 6 | 1.00 | 3 | 55 | sfx | `op_hit` (3, 45) | |
| `op_hit_magpie` | 6 | 1.02 | 3 | 55 | sfx | `op_hit` (3, 45) | |
| `own_hit_confirm` | 9 | 0.82 | 3 | 45 | protected | | |
| `own_hit_heavy` | 10 | 1.04 | 2 | 70 | protected | | |
| `heavy_hit_impact` | 8 | 0.92 | 2 | 85 | sfx | | |
| `incoming_damage_light_1..4` | 7 | 0.78 | 1 | 160 | protected | `inc_light` (1, 210) strict | |
| `incoming_damage`, `_2`, `_3`, `_4` | 10 | 0.96 | 2 | 70 | protected | `inc_dmg` (2, 115) strict | |
| `incoming_damage_low`, `_low_2`, `_low_3` | 11 | 1.04 | 2 | 80 | protected | `inc_dmg` (2, 115) strict | |
| `incoming_distress` | 10 | 0.90 | 1 | 1200 | protected | | |
| `op_hit` | 4 | 0.56 | 3 | 85 | sfx | `op_hit` (2, 75) | |
| `structure_hit` | 3 | 0.64 | 2 | 140 | sfx | `struct_hit` (2, 130) | |
| `shield_hit` | 6 | 0.80 | 2 | 95 | sfx | | |
| `shield_up` | 6 | 0.74 | 2 | 160 | sfx | | |
| `heal_pulse` | 5 | 0.60 | 1 | 650 | sfx | | |
| `op_death_enemy` | 8 | 0.92 | 2 | 120 | protected | | |
| `op_death_ally` | 8 | 0.88 | 2 | 120 | protected | | |
| `op_respawn` | 11 | 0.68 | 1 | 500 | protected | | |
| `op_death_self` (section 11) | 11 | 0.90 | 1 | 500 | protected | | |
| `low_health_pulse` | 9 | 0.78 | 1 | 1800 | protected | | threat |

A group's cap and gap are those of the rule of the id being requested: `op_atk` is (2, 75) for `op_attack_ranged`
and (4, 25) for the figures' takes; `op_hit` is (2, 75) for `op_hit` and (3, 45) for the figures' cues. The count of
playing voices and the last start are shared by the group's name.

**`sfx/structures/`**

| Id | Prio | Gain | Max | Gap ms | Bus | Duck |
|---|---|---|---|---|---|---|
| `node_shot` | 5 | 0.76 | 2 | 130 | sfx | |
| `gate_volley` | 6 | 0.82 | 1 | 220 | sfx | |
| `structure_target_warning` | 9 | 0.88 | 1 | 450 | protected | threat |
| `node_destroyed` | 8 | 0.92 | 1 | 0 | protected | |
| `gate_destroyed` | 9 | 0.96 | 1 | 0 | protected | threat |
| `gate_recharge` | 6 | 0.72 | 1 | 0 | sfx | |
| `gate_online` | 7 | 0.82 | 1 | 0 | sfx | |
| `core_alarm` | 9 | 0.90 | 1 | 1200 | protected | threat |
| `core_damage_stage` | 8 | 0.92 | 1 | 500 | protected | threat |
| `core_destroyed` | 10 | 1.0 | 1 | 0 | protected | threat |
| `obj_relay_own` | 8 | 0.86 | 1 | 300 | protected | |
| `obj_relay_enemy` | 8 | 0.86 | 1 | 300 | protected | threat |
| `obj_relay_tick` | 4 | 0.55 | 1 | 450 | sfx | |
| `obj_wrecker_spawn` | 9 | 0.90 | 1 | 500 | protected | threat |
| `obj_wrecker_own` | 8 | 1.10 | 1 | 300 | sfx | |
| `obj_wrecker_enemy` | 8 | 1.12 | 1 | 300 | sfx | threat |
| `obj_core_exposed_own` | 9 | 0.92 | 1 | 500 | protected | threat |
| `obj_core_exposed_enemy` | 9 | 0.90 | 1 | 500 | protected | |
| `obj_node_own` (section 11) | 9 | 0.86 | 1 | 300 | protected | threat |
| `obj_node_enemy` (section 11) | 8 | 0.86 | 1 | 300 | protected | |
| `obj_gate_own` (section 11) | 9 | 0.92 | 1 | 500 | protected | threat |
| `obj_gate_enemy` (section 11) | 9 | 0.90 | 1 | 500 | protected | |
| `obj_relay_open` (section 11) | 7 | 0.80 | 1 | 500 | protected | |
| `obj_relay_contested` (section 11) | 9 | 0.86 | 1 | 1200 | protected | threat |

**`sfx/jungle/`**

| Id | Prio | Gain | Max | Gap ms | Bus | Duck |
|---|---|---|---|---|---|---|
| `hound_growl` | 3 | 0.68 | 1 | 1500 | sfx | |
| `hound_bite` | 3 | 0.60 | 2 | 95 | sfx | |
| `hound_death` | 4 | 0.72 | 2 | 0 | sfx | |
| `vendor_rattle` | 3 | 0.68 | 1 | 1500 | sfx | |
| `vendor_snap` | 3 | 0.62 | 2 | 95 | sfx | |
| `vendor_can_drop` | 4 | 0.72 | 1 | 0 | sfx | |
| `wrecker_step` | 4 | 0.72 | 2 | 260 | sfx | |
| `wrecker_swing` | 5 | 0.82 | 1 | 220 | sfx | |
| `wrecker_impact` | 6 | 0.86 | 1 | 220 | sfx | |
| `wrecker_collapse` | 9 | 1.04 | 1 | 0 | protected | threat |
| `wrecker_ground_impact` | 10 | 1.06 | 1 | 0 | protected | threat |
| `wrecker_despawn` | 7 | 0.84 | 1 | 400 | protected | |
| `swarm_hum_loop` | 1 | 0.55 | 1 | 0 | bed | |
| `swarm_attack` | 2 | 0.45 | 2 | 90 | sfx | |
| `swarm_death` | 3 | 0.65 | 2 | 60 | sfx | |
| `buff_escort_pickup`, `buff_bite_pickup`, `buff_overclock_pickup` | 7 | 0.84 | 1 | 0 | protected | |
| `buff_expired` (section 11) | 6 | 0.84 | 1 | 400 | protected | |

**`sfx/programs/`**

| Id | Prio | Gain | Max | Gap ms | Bus | Group (max, gap ms) | Duck |
|---|---|---|---|---|---|---|---|
| `kinetic_cast`, `tech_cast` | 6 | 0.82 | 3 | 50 | sfx | | |
| `override_cast` | 6 | 0.84 | 3 | 50 | sfx | | |
| `kinetic_hit` | 5 | 0.80 | 3 | 55 | sfx | `prog_hit` (4, 40) | |
| `tech_hit` | 5 | 0.82 | 3 | 55 | sfx | `prog_hit` (4, 40) | |
| `override_hit` | 5 | 0.84 | 3 | 55 | sfx | `prog_hit` (4, 40) | |
| `kinetic_area`, `tech_area`, `override_area` | 6 | 0.88 | 2 | 130 | sfx | `prog_area` (2, 110) | |
| `prog_line_ally` | 7 | 0.94 | 3 | 55 | sfx | | |
| `prog_line_enemy` | 8 | 1.02 | 3 | 55 | protected | | |
| `prog_cone_ally` | 6 | 0.82 | 2 | 70 | sfx | `prog_aoe` (2, 95) | |
| `prog_cone_enemy` | 7 | 0.88 | 2 | 70 | sfx | `prog_aoe` (2, 95) | |
| `prog_circle_warn` | 8 | 0.82 | 2 | 120 | protected | | |
| `prog_nova_ally` | 6 | 0.84 | 2 | 90 | sfx | `prog_aoe` (2, 95) | |
| `prog_nova_enemy` | 7 | 0.90 | 2 | 90 | sfx | `prog_aoe` (2, 95) | |
| `prog_target_ally` | 6 | 0.76 | 3 | 55 | sfx | | |
| `prog_target_enemy` | 7 | 0.82 | 3 | 55 | sfx | | |
| `prog_move_dash` | 6 | 0.74 | 2 | 75 | sfx | | |
| `prog_move_blink` | 6 | 0.78 | 2 | 75 | sfx | | |
| `prog_cc_hit` | 9 | 0.90 | 2 | 110 | protected | | threat |
| `uplink_channel_loop` | 6 | 0.95 | 1 | 0 | sfx | | |
| `uplink_break` | 9 | 1.02 | 2 | 80 | protected | | threat |
| `uplink_depart` | 8 | 0.92 | 2 | 80 | sfx | | |
| `uplink_arrive` | 9 | 0.96 | 2 | 80 | protected | | |

**`sfx/ui/`** (all on `protected` except the two stingers; this group still sounds after the match's end)

| Id | Prio | Gain | Max | Gap ms | Bus |
|---|---|---|---|---|---|
| `confirm_lasthit` | 9 | 0.86 | 2 | 55 | protected |
| `confirm_deny` | 9 | 0.84 | 1 | 70 | protected |
| `confirm_kill` | 9 | 0.94 | 1 | 140 | protected |
| `confirm_assist` | 8 | 0.82 | 1 | 140 | protected |
| `ui_click` | 5 | 0.70 | 1 | 45 | protected |
| `ui_purchase` | 9 | 0.85 | 1 | 100 | protected |
| `ui_quote` | 3 | 0.55 | 1 | 150 | protected |
| `ui_insufficient` | 9 | 0.84 | 1 | 280 | protected |
| `ui_ping` | 7 | 0.75 | 1 | 250 | protected |
| `countdown_tick` (section 11) | 9 | 0.80 | 1 | 300 | protected |
| `match_start_horn` (2.40 s) | 10 | 0.95 | 1 | 0 | protected |
| `victory` (6.80 s), `defeat` (3.70 s) | 10 | 0.95 | 1 | 0 | music (played by the music player, outside the pool) |

**`sfx/ambience/`**: `district_bluehour_loop` (prio 0, gain 0.85, bed), `district_rain_loop` (prio 0, gain 1, bed):
the beds of 5.7.

### 9.3 Announcer events (`A/announcerModel.ts:67-111`)
File = `art/audio/announcer/<voice>/<file>.mp3`. TTL = how long a call may wait; "once" = cooldown of a whole match.

| Event | Prio | TTL s | Cooldown s | Files and texts |
|---|---|---|---|---|
| `match_start` | 20 | 4.0 | once | `match_start` "Live from the district." · `match_start_2` "District sealed. We're live." · `match_start_3` "One district. One night." (sponsor) |
| `first_wave` | 22 | 6.0 | once | `first_wave` "Drones deployed." · `first_wave_2` "First wave deployed." |
| `kill_you` | 36 | 1.8 | 1.5 | `kill_you` "Takedown." |
| `kill_ally` | 25 | 1.5 | 4.5 | `kill_ally` "Enemy down." |
| `death_ally` | 24 | 1.5 | 4.5 | `death_ally` "Teammate lost." |
| `death_you` | 38 | 1.9 | 2.0 | `death_you` "You're out." |
| `multi2_own` | 52 | 1.9 | 1.0 | `multi2_own` "Double takedown." |
| `multi3_own` | 56 | 2.2 | 1.0 | `multi3_own` "Triple takedown." |
| `multi4_own` | 60 | 2.5 | 1.0 | `multi4_own` "Four takedowns." |
| `multi2_enemy` | 50 | 1.9 | 1.0 | `multi2_enemy` "They took two." |
| `multi3_enemy` | 54 | 2.2 | 1.0 | `multi3_enemy` "They took three." |
| `multi4_enemy` | 58 | 2.5 | 1.0 | `multi4_enemy` "They took four." |
| `streak3_you` | 44 | 2.0 | 10.0 | `streak3_you` "You're trending." |
| `streak5_you` | 48 | 2.2 | 10.0 | `streak5_you` "You're the headline." |
| `streak3_enemy` | 42 | 1.9 | 10.0 | `streak3_enemy` "Enemy is trending." |
| `streak5_enemy` | 46 | 2.0 | 10.0 | `streak5_enemy` "Enemy makes headlines." |
| `shutdown_own` | 55 | 2.0 | 1.5 | `shutdown_own` "Streak cancelled." |
| `shutdown_enemy` | 53 | 2.0 | 1.5 | `shutdown_enemy` "Your streak is over." |
| `node_lost_own` | 70 | 2.2 | 1.0 | `node_lost_own` "Your Node has fallen." · `node_lost_own_2` "Node lost. Replacement invoiced." (sponsor) |
| `node_destroyed_enemy` | 70 | 2.2 | 1.0 | `node_destroyed_enemy` "Enemy Node destroyed." · `node_destroyed_enemy_2` "Enemy Node scrapped." |
| `gate_down_own` | 78 | 2.5 | 1.0 | `gate_down_own` "Your Gate is down." |
| `gate_down_enemy` | 78 | 2.5 | 1.0 | `gate_down_enemy` "Enemy Gate breached." |
| `gate_restored_own` | 72 | 2.0 | 1.0 | `gate_restored_own` "Your Gate is back online." |
| `gate_restored_enemy` | 71 | 2.0 | 1.0 | `gate_restored_enemy` "Enemy Gate back online." |
| `core_exposed_own` | 82 | 3.0 | 1.0 | `core_exposed_own` "Your Core is exposed." |
| `core_exposed_enemy` | 82 | 3.0 | 1.0 | `core_exposed_enemy` "Enemy Core is open." |
| `core_sealed_own` | 76 | 2.2 | 1.0 | `core_sealed_own` "Your Core is protected." |
| `core_sealed_enemy` | 75 | 2.2 | 1.0 | `core_sealed_enemy` "Enemy Core sealed again." |
| `core_under_fire_own` | 88 | 2.0 | 20.0 | `core_under_fire_own` "Your Core is under fire." |
| `core_destroyed_own` | 95 | ∞ | once | `core_destroyed_own` "Your Core is gone." |
| `core_destroyed_enemy` | 95 | ∞ | once | `core_destroyed_enemy` "Enemy Core collapses." |
| `lane_top` | 70 | 2.0 | 0 | `lane_top`, `lane_top_2`, `lane_top_3`, each "Top lane." |
| `lane_bottom` | 70 | 2.0 | 0 | `lane_bottom`, `lane_bottom_2`, `lane_bottom_3`, each "Bottom lane." |
| `relay_open` | 64 | 2.2 | once | `relay_open` "Relay is live." · `relay_open_2` "Relay open for capture." |
| `relay_captured_own` | 66 | 2.2 | 1.0 | `relay_captured_own` "Relay secured." |
| `relay_captured_enemy` | 66 | 2.2 | 1.0 | `relay_captured_enemy` "Enemy took the Relay." |
| `relay_contested_own` | 68 | 1.9 | 20.0 | `relay_contested_own` "Relay contested." · `relay_contested_own_2` "Your Relay is contested." |
| `wrecker_spawned` | 65 | 2.4 | 5.0 | `wrecker_spawned` "Wrecker in the pit." (first time) · `wrecker_spawned_2` "Wrecker returns." (later) |
| `wrecker_taken_own` | 69 | 2.5 | 1.0 | `wrecker_taken_own` "Wrecker joins you." |
| `wrecker_taken_enemy` | 69 | 2.5 | 1.0 | `wrecker_taken_enemy` "Enemy claims the Wrecker." |
| `victory` | 100 | ∞ | once | `victory` "Victory." · `victory_2` "Victory. You saw it here." (sponsor) |
| `defeat` | 100 | ∞ | once | `defeat` "Defeat." · `defeat_2` "Defeat. That's the night." |
| `draw` | 100 | ∞ | once | `draw` "Draw. Both Cores fell." |

43 events, 57 files per voice. `lane_top` and `lane_bottom` are only ever follow-ups. In the code "once" is a
cooldown of 1e9 s; `relay_open` being "once" means only the first opening of a match is called.

### 9.4 Which request a game event makes (`A/soundMap.ts:360-779`, `A/matchBridge.ts`)
Fields not named are the defaults: gain 1, boost 0, bus of the catalogue, tier none (dry), pan scale 1, rate 1, no
tilt, no delay, duck of the catalogue. "At X" = positional at X; "unplaced" = no position.

**Basic attack of an Operative** (`:360-386`). Own: boost 3, bus protected, tier own, pan scale 0.25; others: tier
crowd. The figure's three takes rotate per figure (turn n: take n mod 3), with rate from [1.0, 1.024, 0.977, 1.013,
0.988, 1.028] and tilt from [0, 1.4, -1.4, -0.9, 1.1, -1.2] dB (both n mod 6). Ranged: the take at gain 1.08 (own)
/ 0.44. Melee: the take at 1.06 / 0.42 plus `op_attack_melee` at 0.28 / 0.18 with the same rate and no tilt. A
figure without takes: `op_attack_melee` or `op_attack_ranged` at 1.05 / 0.44. Melee means: for the own predicted
attack, attack range ≤ 3.0 m (`A/matchBridge.ts:238`); for an event, attacker and target at most 2.3 m apart, or
the attacker is the own Operative with attack range ≤ 3.0 m (`:433-440`). The own Operative's attack and cast
sound at the predicted release; the server's event for the same release is skipped (`:452`).

**Attack of anything else** (`:415-437, 513-516`): wrecker (drone or neutral) `wrecker_swing`; drone ranged
`drone_ranged_shot`, siege `drone_siege_mortar_fire`, other `drone_melee_attack`; structure gate `gate_volley`,
other `node_shot`; neutral hounds `hound_bite`, discs `swarm_attack`, vendor `vendor_snap`, strays
`drone_melee_attack`. At the attacker; tier ambient for drones other than the wrecker (gain 0.72), else crowd
(gain 0.92). Also `hound_growl` at a hound's attack and `vendor_rattle` at a vendor's (their gaps of 1500 ms thin
them) (`A/matchBridge.ts:459-463`).

**Damage** (`:518-716`). Nothing for damage over time, world damage, or amount + absorbed < 0.5. Terms: total =
amount + absorbed; fraction = min(1, total / target's max Integrity); heavy = fraction ≥ 0.15 (or total ≥ 160 when
the max is unknown); light = fraction < 0.08; rate = 0.93 heavy, 1.06 light, else 1.0; sizeGain = 0.84 + 0.34 ×
min(1, fraction / 0.20); target key = "hit:" + target id; shielded = absorbed > 0 and absorbed ≥ amount. All at the
target. Damage sounds start two presented frames after their event is handled (`A/matchBridge.ts:149-157, 454`).

*The viewer is hit.* effFrac = fraction (or min(1, total/600) without a max). Poke = no Program, not heavy,
effFrac < 0.055, and (attacker not an Operative or effFrac < 0.04). Low = own Integrity share < 0.40 before the
hit. Critical = share < 0.30 before, or after the hit. All with bus protected, the incoming sub-bus, tier own:
- shielded: `shield_hit`, gain 0.65 (poke) / 1.02, boost 1 / 4, pan scale 0, duck `incomingSkillshot` if a
  Program, else none (poke) or `personal`
- else poke: the next of `incoming_damage_light_1..4`, gain 0.58 + 0.34 × min(1, effFrac / 0.055), pan scale 0,
  rate from [1.0, 1.024, 0.978, 1.012], tilt from [0, 1.1, -1.2, -0.7] dB (turn mod 4), duck none
- else: the next of `incoming_damage_low`, `_low_2`, `_low_3` when low, otherwise of `incoming_damage`, `_2`, `_3`,
  `_4` (separate turns); gain 0.86 + 0.32 × clamp(0, (effFrac - 0.055) / 0.145, 1), boost 5, pan scale 0, rate
  (0.93 if heavy) × the same rate list, the same tilt list, duck `incomingSkillshot` if a Program, else `heavy`
  if heavy or low, else `personal`; and when critical also `incoming_distress`, gain 0.92, boost 4, pan scale 0
- then one more: by a Program `<type>_hit` (gain 1.02 heavy / 0.88, boost 4, pan scale 0.18, rate, duck
  `incomingSkillshot`, incoming sub-bus); else by a wrecker `wrecker_impact` (gain 0.92, boost 3, tier own, pan
  scale 0.25, catalogue bus); else, heavy and not shielded, `heavy_hit_impact` (gain 0.76, boost 3, tier own, pan
  scale 0, rate 0.94, catalogue bus)

*The viewer hits.* First `own_hit_heavy` (gain min(1.16, 0.96 × sizeGain)) if heavy, else `own_hit_confirm` (gain
min(0.92, 0.78 × sizeGain)); boost 4, protected, tier own, pan scale 0.18, rate, duck `program` if a Program,
else `heavy` if heavy, else `personal`. Then one, first that applies, each protected, tier own, with rate and
target key: shielded `shield_hit` (0.90, boost 3, pan 0.24, no rate); a Program `<type>_hit` (1.08 heavy / 0.92,
boost 3, pan 0.26, duck `program`); a structure `structure_hit` (0.90, boost 2, pan 0.28); the own figure's
`op_hit_<figure>` (1.10 on an Operative, else 0.86; boost 4, pan 0.24, delay 0.010 s); a drone, neutral or sensor
the next of `drone_hit_metal_01..03` (0.68, boost 2, pan 0.30, catalogue bus).

*Operatives fight, the viewer not part of it* (attacker or target is an Operative): tier crowd, target key:
shielded `shield_hit` 0.56; a Program `<type>_hit` at 0.82 with boost 1 and duck `heavy` if heavy, else 0.60, with
rate; a siege drone's hit `drone_siege_mortar_impact` 0.62; a wrecker's `wrecker_impact` 0.82; else on a structure
`structure_hit` 0.54 with rate, on an Operative the attacking figure's `op_hit_<figure>` (or `op_hit`) at min(0.54,
0.40 × sizeGain) with rate, on anything else the next metal hit at 0.42 with tier ambient; and when heavy also
`heavy_hit_impact` 0.62, boost 1, rate 0.94 (no target key).

*Everything else* (tier ambient, target key): shielded `shield_hit` 0.42; a Program `<type>_hit` 0.48 with rate; a
siege drone's hit `drone_siege_mortar_impact` 0.54; a wrecker's `wrecker_impact` 0.78 (tier crowd); a structure
`structure_hit` 0.46; a drone, neutral or sensor the next metal hit 0.40.

`<type>` is the damage type: `kinetic`, `override`, anything else `tech` (`:463-466`).

**Death** (`:439-461, 717-722`): at the unit, boost 3 if it is the viewer's; tier ambient for drones other than
the wrecker, else own. Wrecker `wrecker_collapse`; drone ranged `drone_ranged_death`, siege `drone_siege_death`,
other `drone_melee_death`; sensor `swarm_death`; Operative of the viewer's team `op_death_ally`, else
`op_death_enemy`; neutral hounds `hound_death`, discs `swarm_death`, vendor `vendor_can_drop`, strays
`drone_melee_death`.

**Heal** of at least 45: `heal_pulse`; own: unplaced, gain 0.9, boost 2, tier own; other: at the unit, 0.52, tier
crowd. **Last hit**: `confirm_lasthit`, denied `confirm_deny`, unplaced, on the raw view (not delayed to render
time) (`A/matchBridge.ts:388-389`). **Pickup** of escort, bite or overclock: `buff_<name>_pickup` at the unit.
**Purchase**: `ui_purchase`; a valid quote `ui_quote`; not enough Credits `ui_insufficient`
(`A/matchBridge.ts:345-354`). **Structure event**: restored `gate_online`; destroyed Core `core_destroyed`, Gate
`gate_destroyed`, other `node_destroyed`; at the structure.

**Cast** (`:480-500, 732-755`). No sound for Uplink (recall) Programs. Id by shape: move `prog_move_blink` (a
blink) or `prog_move_dash`; line, cone, nova, target `prog_<shape>_ally` if the caster is of the viewer's team,
else `_enemy`; self `shield_up` if the Program shields, else `heal_pulse` if it heals, else `<type>_cast`; circle
`<type>_cast`; unknown Program `<type>_cast`. At the caster. Own: gain 1.08, boost 4, protected, own-cast sub-bus,
tier own, pan scale 0.25, duck `program`; plus the figure's `op_atk_<figure>` (first take) at gain 0.24, boost 1,
own-cast flag, tier own, pan scale 0.25. Hostile: 0.98, boost 3, protected if a line else sfx, tier own, duck
`program`. Friendly: 0.64, sfx, tier crowd.

**Zones** (`A/matchBridge.ts:613-635`): a ground telegraph appearing: `prog_circle_warn` at it, boost 1 if
hostile; a telegraph that vanishes less than 6 render ticks after it was last seen: `<type>_area` at it, duck
`program`; a zone appearing that does not follow a unit: `<type>_area`, duck `program`, once per zone.

**Structures and the own state per frame** (`A/matchBridge.ts:637-734`): an enemy structure newly targeting the
own Operative `structure_target_warning` (unplaced); a standing Core becoming vulnerable `obj_core_exposed_own` /
`_enemy` (unplaced); a Core passing a quarter of lost Integrity (stage = floor(lost share × 4), stages 1..3)
`core_damage_stage` at it, and for the own Core also `core_alarm` (unplaced) at most every 240 ticks; a fallen
Gate less than 4.3 s before it is back `gate_recharge` at it, once per outage; the own Operative newly stunned or
rooted `prog_cc_hit` (unplaced, protected); own Relay capture progress passing a sixth (steps 1..5) while the
Relay is seen `obj_relay_tick` at it; own Integrity below 30 % while alive `low_health_pulse` every 2.8 s; a
moving wrecker `wrecker_step` at the nearest one at most every 0.62 s; the first view of a match
`match_start_horn`; respawn `op_respawn`.

**Objective banners** (`game/objectives.ts:435-449`, `game/game.ts:3703-3710`): Relay captured `obj_relay_own` /
`obj_relay_enemy`; Wrecker spawned `obj_wrecker_spawn` and `wrecker_step` at the pit; Wrecker taken
`obj_wrecker_own` / `obj_wrecker_enemy` with a delay of 1.72 s.

**Wrecker** (`A/matchBridge.ts:255-269`): the fallen mech hits the ground `wrecker_ground_impact` at it, boost 4,
protected, tier own, duck `threat`; its remains vanish `wrecker_despawn` at it, tier own.

**Uplink** (`A/matchBridge.ts:305-333`): break `uplink_break` (own: unplaced, 1.08, boost 5, protected, duck
`interrupt`; other: at it, 0.82, boost 1, sfx, duck none); depart `uplink_depart` (own: unplaced, 1.0, boost 3,
protected; other: 0.88, boost 1, sfx); arrive `uplink_arrive` (own: unplaced, 1.0, boost 3, protected, delay
0.14 s; other: 0.78, sfx, delay 0.10 s).

## 10. Preload tiers (`A/matchBridge.ts:46-142, 207-234`, `A/bank.ts:100-106`)
File: `Private/Loading/Preload.{h,cpp}`: the whole section is its own. `CyberlanePreloadTier(Id, Set, Match)` by
the set id (9.1), first rule that applies:

| Set | Sound | Tier |
|---|---|---|
| `sfx/ambience` | both beds | 0 (the music player asks for them) |
| `music` | `match_base` | 1 |
| `music` | `match_objective`, `match_core` | 2 |
| `music` | `match_loop`, `menu_theme_a`, `menu_theme_b` | 0 |
| any other `sfx/…` | one of the 63 ids of tier 1 below | 1 |
| any other `sfx/…` | `op_atk_<f>`, `op_atk_<f>_2`, `op_atk_<f>_3`, `op_hit_<f>` with f in `Match.Figures` | 1 |
| any other `sfx/…` | every other id (the takes of absent figures and the two stingers included) | 2 |
| `voices/<f>` | f is `Match.OwnFigure` | 1 |
| `voices/<f>` | f is in `Match.Figures` | 2 |
| `voices/<f>` | any other f | 0 |
| `announcer/<v>` | v is not `Match.AnnouncerVoice` | 0 |
| `announcer/<v>` | the file's event is one of the 30 events of tier 1 below; the event of a file is its name without a final `_2` or `_3` | 1 |
| `announcer/<v>` | every other file | 3 |

Tier 0 is loaded by no tier; `FCyberlanePreload::Find` loads such a sound when it is asked for. The counts for the
loading screen (`NumDone`, `NumTotal`) are over the tiers 1 to 3 of the match in force; a file that failed counts
as done.

In the list of tier 1, `incoming_damage_light_1..4` stands for the four ids `incoming_damage_light_1` to
`incoming_damage_light_4` and `incoming_damage_2..4` for `incoming_damage_2`, `incoming_damage_3`,
`incoming_damage_4`.

A match loads its sounds in three tiers, one after the other; within a tier all at once. A sound asked for before
it is loaded is not played (its loading starts) (`A/engine.ts:383-388`). A missing or broken file is reported once
and the game plays without it.

- **Tier 1:** these 63 effects: `countdown_tick` (section 11; it sounds before the match does), `match_start_horn`, `ui_purchase`, `ui_quote`, `ui_insufficient`, `ui_ping`,
  `confirm_lasthit`, `confirm_deny`, `confirm_kill`, `confirm_assist`, `op_attack_ranged`, `op_attack_melee`,
  `own_hit_confirm`, `own_hit_heavy`, `heavy_hit_impact`, `incoming_damage_light_1..4`, `incoming_damage`,
  `incoming_damage_2..4`, `incoming_damage_low`, `incoming_damage_low_2`, `incoming_damage_low_3`,
  `incoming_distress`, `op_hit`, `structure_hit`, `shield_hit`, `shield_up`, `heal_pulse`, `op_death_enemy`,
  `op_death_ally`, `op_respawn`, `low_health_pulse`, `structure_target_warning`, `core_alarm`, `wrecker_collapse`,
  `wrecker_ground_impact`, `wrecker_despawn`, `prog_cc_hit`, `prog_circle_warn`, `prog_line_ally`,
  `prog_line_enemy`, `prog_cone_ally`, `prog_cone_enemy`, `prog_nova_ally`, `prog_nova_enemy`, `prog_target_ally`,
  `prog_target_enemy`, `prog_move_dash`, `prog_move_blink`, `uplink_channel_loop`, `uplink_break`, `uplink_depart`,
  `uplink_arrive`, `tech_cast`, `tech_hit`, `kinetic_cast`, `kinetic_hit`, `override_cast`, `override_hit`; the
  three attack takes and the hit cue of every figure in the match; the stem `match_base`; all lines of the own
  figure; of the chosen announcer voice every file of the events `match_start`, `first_wave`, `kill_you`,
  `kill_ally`, `death_you`, `death_ally`, `multi2_own`, `multi2_enemy`, `node_lost_own`, `node_destroyed_enemy`,
  `gate_down_own`, `gate_down_enemy`, `gate_restored_own`, `gate_restored_enemy`, `core_exposed_own`,
  `core_exposed_enemy`, `core_sealed_own`, `core_sealed_enemy`, `core_under_fire_own`, `core_destroyed_own`,
  `core_destroyed_enemy`, `lane_top`, `lane_bottom`, `relay_captured_own`, `relay_captured_enemy`,
  `wrecker_spawned`, `wrecker_taken_own`, `wrecker_taken_enemy`, `victory`, `defeat`.
- **Tier 2:** every other effect of the catalogue; the stems `match_objective` and `match_core`; all lines of the
  other figures in the match.
- **Tier 3:** the remaining announcer files of the chosen voice.

Outside the tiers: the calm stem `match_loop` and the two beds are loaded by the music player when the match's
music starts (`A/musicPlayer.ts:174, 191`); the horn is loaded and then played at the first view; the menu themes
are streamed; a figure's `select` line and the announcer's preview file are loaded when asked for.

## 11. Every event its own sound (`AudioDirector::everyEvent`)
In the engine's game a destroyed tower had no sound of its own, like much else. Three causes, in the order of
their weight.

1. **The pool never emptied.** Section 3 counts a voice until its file has ended; the logic does not know a file's
   length and waits for `VoiceDropped`, which the module sent only for what it could not start. Every voice that
   did sound stayed in the pool, and once 24 were held a request was let in only by stealing a voice of at most its
   own priority (check 7): `node_destroyed` (8), the deaths (8), every routine sound. `VoicePool.cpp` now reports a
   voice when its component has ended.
2. **What the browser's game played beside the bridge was not ported.** `objectives.ts` gives each objective
   notice its sounds and `game.ts` played them; `units.ts` raised the Wrecker's landing and its power-down from its
   death clip. The reference client has neither.
3. **Events the browser left to the announcer alone, or to a placed sound nobody stands near.** A Node falling in
   the other lane had a call and nothing else.

The rules below are the logic's, in `native/client/frame/audio.cpp`, behind `AudioDirector::everyEvent`. The seam
sets it (`Session::everyEventSounds`); the reference client and its tapes keep the browser's bridge. "News" = an
unplaced request on bus protected, sub-bus incoming, tier own, pan scale 0: the incoming sub-bus steps back 7 dB
while the announcer speaks (2.4), so the call that follows a cue is never under it.

| Event | Request | The announcer's call |
|---|---|---|
| A Node (outer, middle) is destroyed, anywhere | news `obj_node_own` or `obj_node_enemy`; beside it `node_destroyed` at the Node as before (9.4), heard within its 32 m | `node_lost_own` / `node_destroyed_enemy` 0.34 s later, as before |
| A Gate goes down and the Core was open already | news `obj_gate_own` or `obj_gate_enemy`; beside it `gate_destroyed` at the Gate as before | `gate_down_*` 0.36 s later, as before |
| A Gate goes down and opens the Core | no Gate news: `obj_core_exposed_own` / `_enemy` (9.4) is the signal, now as news (on protected it measured 2 to 5 dB over the call that follows), with `gate_destroyed` at the Gate | `gate_down_*` with the follow-up `core_exposed_*`, as before |
| A Gate is back online | `gate_online` at the Gate; if the Gate's distance gain at the listener is below 0.25: as news at gain 0.6 | `gate_restored_*`, as before |
| The Core is destroyed | `core_destroyed` at the Core; below a distance gain of 0.25: as news at gain 0.9 | `core_destroyed_*` 0.42 s later, as before |
| The Relay is captured | news `obj_relay_own` or `obj_relay_enemy` (`objectives.ts:435` played it unplaced on protected) | `relay_captured_*` 0.24 s later, as before |
| The Relay opens | news `obj_relay_open` | `relay_open`, now 0.24 s later |
| The own Relay is being taken | news `obj_relay_contested` | `relay_contested_own`, now 0.24 s later |
| The Wrecker stands in its pit | news `obj_wrecker_spawn`, and `wrecker_step` at the pit (`objectives.ts:439`) | `wrecker_spawned`, now 0.24 s later (the browser spoke into the signal's attack) |
| The Wrecker is taken | `obj_wrecker_own` or `obj_wrecker_enemy`, unplaced, delay 1.72 s (`game.ts:3762`) | `wrecker_taken_*` 0.42 s after the landing, as before |
| The Wrecker's body lands (in its pit, or as a mech) | `wrecker_ground_impact` at the body, boost 4, bus protected with sub-bus incoming (the call follows 0.42 s on), tier own, duck threat, 1.36 s after its death (0.68 of the 2.0 s death clip, `units.ts:596`) | |
| The pit's Wrecker powers down | `wrecker_despawn` at the body, tier own, 2.09 s after its death (0.72 of the clip held, 0.65 s of fading, `units.ts:581-583`) | |
| The own Operative is eliminated | `op_death_self`, unplaced, boost 3, bus protected, sub-bus incoming, tier own, pan scale 0, in place of `op_death_ally` | `death_you`, now 0.30 s later |
| A camp buff of the own Operative runs out (it lives, and a buff it held is gone) | `buff_expired`, unplaced | |
| The shop opens or closes | `ui_click` at gain 0.8 | |
| An enemy Operative's basic attack (the browser: the crowd's 0.44 of the own 1.08 on bus sfx, some 14 dB under the own, 9.4) | `rivalAttackSounds` (`soundMap.cpp`): the own attack's requests with the same round-robin take, at the enemy, fully panned, priority 5 without the own's boost. Aimed at the own Operative: bus protected like the own, 5 dB below its gains, no crowd tier. Aimed at anything else: bus sfx, tier crowd, 1 dB below the own gains (about 7 dB under the own at a quiet moment, more as the fight grows dense, 2.6) | |
| The countdown's last three seconds (the seam, `seamSound.cpp`: the match's director starts with the screen Match) | `countdown_tick`, unplaced, on bus protected, in the frame the countdown reaches 3, 2 and 1 s; the last at rate 1.26 | the horn with the screen Match, as before |

Left without a sound on purpose: a wave leaving its base after the first (twice a minute; the first has
`first_wave`), Credits arriving (the last hit, the kill and the purchase have theirs), a cast that is refused (the
HUD says why), a kill the own Operative has no part in (the announcer's `kill_ally` / `death_ally`).

## Missing in the view
Fourteen things the first form of `native/client/view/audio.h` had no field for; each item names what carries it
now. A file reads the field and derives nothing. The three
items marked **open** are read as written here until the seam says otherwise.

1. **The bus `protected`**: `view::Bus::Protected`; the six values are the browser's six buses in the order
   protected, sfx, bed, music, announcer, voice. The volume floor of 0.35 is in the gain the logic sends.
2. **Sub-bus flags of a sound** (`ownCast`, `incoming`): `Sound::subBus` = `OwnCast`, `Incoming`.
3. **Mix tier of a sound**: `Sound::subBus` = `Crowd`, `Ambient`; the tier own is `None`. The pool priority is
   `Sound::priority` (higher wins, as in the browser); the module does not read it.
4. **Duck kind**: `Sound::duck` (`view::Duck`). The logic runs the timers and folds the cuts into `busGain` and
   `subBusDb`; the module does not read it.
5. **Tilt**: `Sound::tiltDb`.
6. **Target key**: the logic's, with the rest of the admission; not in the view.
7. **A loop's smoothing time**: `Loop::smoothing`; a loop is kept by `Loop::key`; "unplaced" is `Loop::positional`
   false.
8. **Lines**: `Audio::lines` holds `Line` (serial, id, kind, positional, pos, gain). Queue, priorities, follow-ups
   and subtitle texts stay in the logic. The way back exists: the intents `SpeechStarted{serial, seconds,
   leadSilence}`, `SpeechEnded{serial}`, `VoiceDropped{serial}` (`native/client/view/intents.h`).
9. **Music context**: `Music::lowpassHz` and `Music::bassCarveDb` (the state is resolved to the two targets); the
   crowd density arrives as `Audio::subBusDb` of crowd and ambient.
10. **The end sequence**: `MusicMode::MatchEnd` with `Music::stinger` and `Music::bedLift`. **Open:** no field says
    "fade the playing effects"; the module does it when the mode becomes `MatchEnd` (`../Audio.md`, section 3.2).
11. **Master gain, mute, limiter**: `Audio::master` (0 when muted), `Audio::limiterThresholdDb`,
    `Audio::limiterRatio`.
12. **Time constants of bus gain moves**: `Audio::busFast` (0.018 s or 0.11 s; the browser's finer list of 2.3 is
    given up for these two); the sub-buses' gains are `Audio::subBusDb`, their time constants the module's (2.1).
    **Open:** the sign of `subBusDb` ("in dB below their bus"); the module takes the magnitude as the distance
    below the bus.
13. **The listener's zoom**: the module's own input, handed over by CyberlaneGame with
    `UCyberlaneAudioSubsystem::SetListener(focus, camera distance / 24)`; the view has no listener.
14. **Previews**: `LineKind::Preview`.

Still without a statement in the header, **open:** whether `Sound::gain` and `Loop::gain` include the
catalogue's gain of 9.2. This design reads them as final before spatialisation (catalogue gain × request gain is
the logic's), since the header gives the module no catalogue.

## Fixed and free
**Fixed:** every number of sections 2 to 10: bus and preset gains, the ducking table and its durations, the limiter
values and the -1.2 dB ceiling, the filters, the pool's size, reserve, checks and order, the 25 ms steal fade, the
spatial formula, the bar length, grids and crossfade lengths, the director's rules and the 10 s hold, the end
sequence's times, the announcer table, the breath of 0.3 s, cooldowns, stale times, the 6.5 s gap, every text, the
subtitle rules, the catalogue values, the preload tiers' content.
**Free:** how the graph is built in Unreal (sound classes, submixes, submix effects, source effects, Quartz for
the grid); the kind of limiter and of each filter as long as the stated values hold; streaming or not; the debug
report. A reverb, an occlusion model or a different distance curve is not asked for and is not added.

## Not determinable
- not determinable from the code: the Q of the crowd and ambient sub-bus filters and of the tilt shelf (never set;
  the browser's defaults apply).
- not determinable from the code: the limiter's make-up gain and exact curve (the browser's built-in compressor;
  only knee, attack, release, threshold and ratio are set). The loudness aim of 2.3 has to be met by measurement.
- not determinable from the code: the loudness class of each file ("gain trim on top of the file's loudness-class
  target", `A/soundMap.ts:19`); the classes are in `docs/audio/`, which this sheet did not take as a source.
- not determinable from the code: what plays `ui_click` and `ui_ping`; no file of the browser client requests them (`ui_ping`
  is only preloaded).
- not determinable from the code: whether the six announcer voices are all final; `art/audio/announcer/README.md`
  calls three of them candidates, the default in the settings is `robot_system`.
- The comment "53 lines across 43 events" (`A/announcerModel.ts:66`) does not match the table: it has 57 files.
- After a draw the browser plays the `defeat` stinger and the `draw` call; whether that is intended is not stated.
