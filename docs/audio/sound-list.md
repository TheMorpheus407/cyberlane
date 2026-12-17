# Cyberlane sound list

Every sound of the game outside the voices: 163 effects in `art/audio/sfx/<group>/`, six music files in
`art/audio/music/` (two menu themes, the match loop with its percussion-free base stem `match_base.ogg` and the two
escalation layers `match_objective.ogg` and `match_core.ogg`), and the stingers. The announcer's lines are in
`docs/audio/announcer-lines.md`; which event of a match plays which sound in the Unreal game is
`docs/unreal/modules/audio/sheet.md`.

The set grew in rounds, and this document keeps what each round established:

- The first set (sections 1 to 6): 57 entries from a text-to-audio generator, cut and levelled, with a few signals
  made by synthesis where the generator could not produce a clean electronic sound.
- The overhaul (section 7): 36 dedicated effects for Operative attacks, hits, deaths and re-entry, structure, shield
  and heal hits, private confirmations, Program shapes (ally and enemy, control, telegraph warning) and distinct
  objective and Core cues; two bar-aligned music escalation layers.
- Three passes over the combat sounds: per-Operative attack and hit sounds (`op_atk_<figure>`, `op_hit_<figure>`, with
  round-robin variants `op_atk_<figure>_2/3`), `own_hit_confirm`, `own_hit_heavy`, `heavy_hit_impact`,
  `incoming_damage`, `incoming_damage_low`, `wrecker_ground_impact`, `wrecker_despawn`; the Program cast and hit cues
  rebuilt with pre-cast sweeps, sub-weight and tails; the three adaptive match stems rebuilt at 120.00 BPM in D minor
  (`match_loop.ogg` -28.6 LUFS sparse, `match_objective.ogg` -24.5 LUFS driving, `match_core.ogg` -22.5 LUFS
  climax) with `victory.ogg` (6.80 s). Since the last of these passes no shipped sound holds a synthesized layer:
  every effect, reinforcement layer and announcer alert tone that was synthesized has been replaced with generated
  audio. Where sections 1 to 6 say "procedural", they describe the file of the first set; replaced files are kept in
  `previous/` next to the current one.
- The events that had no sound of their own (section 8): nine files built from the game's own sounds.

All cast voice lines are levelled to -20.0 LUFS (±0.4 LU, true peak at most -1.5 dBTP).

## How the set was made

- Sound effects: Higgsfield `mirelo_text_to_audio`. Music and the two stingers: `elevenlabs_music_v2_5` with
  `force_instrumental`.
- Every take was cut to its core with ffmpeg/numpy (1.5 ms fade-in, cosine fade-out), levelled per loudness class (below) and encoded as OGG Vorbis q6, 44.1 kHz. Positional world sounds are mono; interface, alerts, stingers, ambience and music are stereo. Unedited originals of the used takes sit in `raw/` next to the files.
- Loops: the melee and ranged movement loops are rebuilt from single generated steps placed on a fixed grid with circular overlap-add, so the loop point cannot click and the cadence stays exact. The ambience is a texture of quiet 3 s grains from the generated take (events removed, RMS matched, sine windows at 50 % overlap). The match loop is cut on bar lines with an 80 ms phase-aligned crossfade.
- Where the generator could not produce clean electronic signals (alarm, lock-on warning, horn, error buzz, recharge, ESCORT chime), the first set's file was procedural (numpy synthesis) and is marked as such in the tables.
- Every candidate was checked by listening, alone and under a neutral file name, several times; lengths, levels and loop joints are measured, never estimated by ear. A file counts as final when most listens say it matches its description and none reports a voice, breathing, groaning or an animal sound; a loop must also be seamless.

## What the synthesis of the first set showed

- Loops are synthesized circularly (periodic noise, FFT filtering, circular overlap-add), so the joint is continuous before encoding; the encoder error at the joint stays below its 95th percentile elsewhere in the file. A loop's joint is measured played as an endless loop and compared with the boundaries around it (level step over 5 ms, energy above 3 kHz in the 2 ms around it, where a click would show).
- Clean tonal glides are the risk. A rising saw or square servo tone was heard as a chiptune chirp, a gliding low motor tone as a synth bassline, a falling whine as a dog howl or whimper. What passed: stepped pitch changes, fixed-pitch buzz, inharmonic partials, strictly periodic machine pulses, and noise shaped by gear-tooth roughness.

## Loudness targets

One-shots are measured as maximum momentary loudness (EBU R128 M, 400 ms window, file padded by 0.4 s); loops, ambience and music as integrated loudness. True peak ceiling -1 dBTP everywhere; the limiter may take at most 3 dB so transients keep their attack. Measured on the delivered OGG files with ffmpeg ebur128.

| Class | Measure | Target (LUFS) | Files | Measured range | Max true peak |
|---|---|---|---|---|---|
| heavy (destruction, Gate salvo, big impacts) | M_max | -17.0 | 7 | -17.4 to -17.0 | -2.0 dBTP |
| stinger (horn, victory, defeat) | M_max | -18.0 | 3 | -18.1 to -18.0 | -8.1 dBTP |
| combat one-shots | M_max | -20.0 | 27 | -28.0 to -19.9 | -1.0 dBTP |
| alerts and warnings | M_max | -20.0 | 4 | -20.0 to -19.9 | -10.4 dBTP |
| interface and buff signets | M_max | -22.0 | 6 | -22.3 to -22.0 | -3.2 dBTP |
| very frequent (hit on metal) | M_max | -23.0 | 3 | -23.2 to -23.1 | -1.8 dBTP |
| soft interface (price quote) | M_max | -28.0 | 1 | -28.0 to -28.0 | -2.5 dBTP |
| movement and idle loops | I | -30.0 | 4 | -30.1 to -30.0 | -8.9 dBTP |
| menu themes | I | -26.0 | 2 | -26.1 to -26.0 | -10.1 dBTP |
| match loop | I | -28.0 | 1 | -27.9 to -27.9 | -15.0 dBTP |
| ambience | I | -36.0 | 1 | -36.1 to -36.1 | -22.9 dBTP |
| rain bed | I | -24.0 | 1 | -24.0 to -24.0 | not measured |

9 very short combat sounds stay below their M target because the limiter cap protects their attack: `kinetic_cast` (-8.0 dB), `hound_bite` (-7.1 dB), `drone_melee_death` (-4.0 dB), `drone_ranged_shot` (-3.4 dB), `tech_hit` (-3.1 dB), `swarm_death` (-2.9 dB), `kinetic_hit` (-2.0 dB), `override_cast` (-1.6 dB), `vendor_can_drop` (-1.3 dB). The 400 ms window underrates clicks this short; on a 50 ms window (high-pass 60 Hz, +4 dB shelf above 1.5 kHz) they measure -18.7 to -13.4 dB, inside the class spread of -20.3 to -12.4 (median -16.4). They are left as they are; the game mix can trim per sound. Menu themes (-26 LUFS integrated, about -23 at their loudest moment) and the match loop (-28) sit clearly under the combat effects (-20 at their loudest moment); the ambience (-36) sits far below everything.

## Blind assignment tests

Can a listener who is given one file under a neutral name say which damage type and role, or which Drone type and
role, it belongs to? Heard one file at a time: damage types 8 of 9 and 9 of 9 (the one miss: `override_cast` taken
for a Kinetic hit), Drone types (movement, attack, death) 9 of 9 in both runs. Grouping the damage-type sounds
freely from neutral descriptions alone put 5 of 9 into a correct family.

## Effects

### 1. Lane drones

| ID | File | Length | Character | Model / method | Status | Note |
|---|---|---|---|---|---|---|
| `drone_melee_move_loop` | `sfx/lane/drone_melee_move_loop.ogg` | 1.20 s | six-legged crab drone: fast, light servo ticks and small metal foot taps, skittering | Mirelo, rebuilt from single steps | final | built from single steps of a generated skitter take (tripod gait grid, circular overlap-add) |
| `drone_ranged_move_loop` | `sfx/lane/drone_ranged_move_loop.ogg` | 1.60 s | bipedal rifle drone: medium two-beat walk, servo whir plus a firm footfall per step | Mirelo, rebuilt from single steps | **open** | Measured: four steps every 0.394 to 0.404 s. |
| `drone_siege_move_loop` | `sfx/lane/drone_siege_move_loop.ogg` | 2.40 s | four-legged mortar drone: slow, heavy, deep hydraulic servo and thudding feet | procedural (numpy synthesis) | usable | procedural: four footfalls (sub thud 46 Hz, low metal modes, low noise body) exactly every 0.60 s (envelope: 0.599 to 0.603 s), a band-pass noise sweep 220 to 430 Hz before each step, quiet low rumble bed; starts on a footfall; the joint matches the same-leg step inside the loop (level step 23.5 dB against 23.9 dB, above 3 kHz -38.4 dB against -38.3 dB). |
| `drone_melee_attack` | `sfx/lane/drone_melee_attack.ogg` | 0.45 s | claw slash: sharp scissor-like metal snap with a tiny whoosh | Mirelo | final |  |
| `drone_ranged_shot` | `sfx/lane/drone_ranged_shot.ogg` | 0.21 s | small energy rifle: compact bright zap with a crisp snap, light | Mirelo, re-cut/edited | final | manual re-cut to keep the zap tail |
| `drone_siege_mortar_fire` | `sfx/lane/drone_siege_mortar_fire.ogg` | 0.20 s | mortar launch: deep hollow tube thump with a short pneumatic push | Mirelo | final | 0.2 s, shorter than the planned 0.4 s |
| `drone_siege_mortar_impact` | `sfx/lane/drone_siege_mortar_impact.ogg` | 0.93 s | shell impact: sharp dry explosion with short debris crackle | Mirelo, re-cut/edited | final | manual re-cut removes an incoming whistle |
| `drone_hit_metal` | `sfx/lane/drone_hit_metal_01.ogg`<br>`sfx/lane/drone_hit_metal_02.ogg`<br>`sfx/lane/drone_hit_metal_03.ogg` | 0.09 s, 0.30 s, 0.08 s | generic hit on drone armour: short dull metal clank, very frequent | Mirelo | final | three variants; _03 is _01 pitched +1.5 semitones |
| `drone_melee_death` | `sfx/lane/drone_melee_death.ogg` | 1.20 s | small drone breaks: crunchy crack, spark fizz, quick falling power-down chirp | Mirelo | usable | crisp dry crunch without spark or power-down chirp. A composite with a falling chirp was dropped: the chirp reads as an owl-like 'woo' or a creature squeak |
| `drone_ranged_death` | `sfx/lane/drone_ranged_death.ogg` | 1.20 s | slim drone collapses: limbs clatter to the ground, spark, power-down chirp | Mirelo | final |  |
| `drone_siege_death` | `sfx/lane/drone_siege_death.ogg` | 1.60 s | heavy drone destroyed: thick crunch, muffled internal blast, falling plates | Mirelo | final |  |

### 2. Structures

| ID | File | Length | Character | Model / method | Status | Note |
|---|---|---|---|---|---|---|
| `node_shot` | `sfx/structures/node_shot.ogg` | 0.60 s | outer Node: punchy charged bolt with a resonant metallic ring | Mirelo | final |  |
| `gate_volley` | `sfx/structures/gate_volley.ogg` | 1.30 s | Gate salvo: three heavy shots in quick succession, deep and punchy | Mirelo | final |  |
| `structure_target_warning` | `sfx/structures/structure_target_warning.ogg` | 0.46 s | lock-on alert: two quick rising synthetic beeps, urgent but clean | procedural (numpy synthesis) | final | procedural; all generated takes were squeaks, clicks or three beeps |
| `node_destroyed` | `sfx/structures/node_destroyed.ogg` | 2.00 s | tower falls: electrical overload crackle, crunching steel, debris | Mirelo | final |  |
| `gate_destroyed` | `sfx/structures/gate_destroyed.ogg` | 2.60 s | Gate explodes and collapses: heavy crunch, deep boom, rumbling debris | Mirelo | final | take r1t2 contained a male grunt and was discarded |
| `gate_recharge` | `sfx/structures/gate_recharge.ogg` | 4.20 s | Gate recharging: rising electrical whine with accelerating pulses, about four seconds | procedural (numpy synthesis) | final | procedural; generated takes had a groan-like formant, hiss or no pulses |
| `gate_online` | `sfx/structures/gate_online.ogg` | 1.25 s | Gate back online: deep mechanical clamp plus a bright power-up tone and short hum | procedural (numpy synthesis) | final | procedural: latch click and heavy clamp (struck-metal modes over a 62 Hz thud), power-up as a 7-step staircase 620 to 1760 Hz instead of a glide (the earlier composite's glide sounded like a vocal 'woo'), sustained tone with a fifth, soft-clipped 100 Hz hum. The last 29 ms of the fade-out lie below -90 dBFS (no exact zeros) |
| `core_alarm` | `sfx/structures/core_alarm.ogg` | 1.45 s | Core under attack: two pulses of an industrial electronic siren | procedural (numpy synthesis) | final | procedural; generated takes were slide whistles, shrieks or three pulses |
| `core_damage_stage` | `sfx/structures/core_damage_stage.ogg` | 2.00 s | Core loses a stage: deep metal stress creak, booming impact, electric crackle | Mirelo | final | take r1t2 had a groan-like sweep and was discarded |
| `core_destroyed` | `sfx/structures/core_destroyed.ogg` | 3.20 s | match end: Core implodes then explodes, deep boom, collapsing steel, discharge fading to rumble | Mirelo | final |  |

### 3. Jungle

| ID | File | Length | Character | Model / method | Status | Note |
|---|---|---|---|---|---|---|
| `hound_growl` | `sfx/jungle/hound_growl.ogg` | 1.00 s | scrap hound warning: low mechanical motor rattle with distorted speaker buzz, dog-like contour, no organic voice | procedural (numpy synthesis) | final | procedural: strictly periodic motor pulses 30 to 39 Hz (metal tick plus low knock), fixed-pitch speaker buzz at 83 Hz (clipped, 5 bit, small-speaker band), gear whine, relay click at the start, two-swell level contour. |
| `hound_bite` | `sfx/jungle/hound_bite.ogg` | 0.45 s | steel jaws clamp: hard snap with teeth clack | Mirelo | final |  |
| `hound_death` | `sfx/jungle/hound_death.ogg` | 1.20 s | hound breaks down: sputtering motor, parts clatter, fading whine | procedural (numpy synthesis) | final | procedural: motor pulses slowing from 46 to 4 Hz with growing dropouts (low knock, metal tick, short chug above 1.5 kHz), five metal clatter hits, a quiet inharmonic whine that drops in three hard steps and flickers with the pulses. Last 21 ms of the fade below -90 dBFS (no exact zeros) |
| `vendor_rattle` | `sfx/jungle/vendor_rattle.ogg` | 0.70 s | feral vending machine agitated: cans rattling in a shaking metal cabinet | Mirelo | final |  |
| `vendor_snap` | `sfx/jungle/vendor_snap.ogg` | 0.39 s | vending machine bite: heavy hatch slams shut like jaws, hard clang | Mirelo | final |  |
| `vendor_can_drop` | `sfx/jungle/vendor_can_drop.ogg` | 0.90 s | can drops: rolls down the chute and clunks into the tray | Mirelo | final | take r2t2 contained a vocal-like hum and was discarded |
| `wrecker_step` | `sfx/jungle/wrecker_step.ogg` | 0.75 s | Wrecker footstep: massive heavy thud with hydraulic hiss | procedural (numpy synthesis) | final | procedural: sub thud 38 Hz with fast pitch drop, low metal modes, concrete crunch and click at 0 ms, hydraulic hiss (2.2 to 6.5 kHz) from 70 ms, small settle clunk at 0.33 s; the measured attack is at 0 ms. |
| `wrecker_swing` | `sfx/jungle/wrecker_swing.ogg` | 1.20 s | wrecking ball swing: rattling chain links and a deep whoosh | Mirelo, re-cut/edited | final | manual re-cut, longer fade |
| `wrecker_impact` | `sfx/jungle/wrecker_impact.ogg` | 1.00 s | wrecking ball hits: huge heavy impact, cracking concrete | Mirelo | final |  |
| `wrecker_collapse` | `sfx/jungle/wrecker_collapse.ogg` | 2.60 s | Wrecker falls: heavy metal crash, chains, hydraulic hiss, debris settles | Mirelo | usable |  |
| `swarm_hum_loop` | `sfx/jungle/swarm_hum_loop.ogg` | 3.00 s | disc swarm idle: many small rotors whirring, smooth airy buzz | procedural (numpy synthesis) | final | procedural: 24 rotors (blade-pass 240 to 380 Hz, darker harmonics, slow periodic speed drift), each with its own blade-chopped air band; built circularly, joint like its surroundings (level step 2.0 dB, percentile 58; above 3 kHz percentile 7). |
| `swarm_attack` | `sfx/jungle/swarm_attack.ogg` | 0.50 s | window-cleaning disc attack: sharp high-pressure jet spurt with a tiny click | Mirelo | final |  |
| `swarm_death` | `sfx/jungle/swarm_death.ogg` | 0.90 s | disc dies: quick electrical pop, plastic and metal clatter on pavement | Mirelo | final |  |
| `buff_escort_pickup` | `sfx/jungle/buff_escort_pickup.ogg` | 1.15 s | ESCORT signet: bright two-note sensor chime with small rotors spinning up, airy | procedural (numpy synthesis) | final | procedural; generated takes contained a whisper and a grunt |
| `buff_bite_pickup` | `sfx/jungle/buff_bite_pickup.ogg` | 1.12 s | BITE signet: aggressive metal snap then a short burning sizzle | Mirelo, two takes layered | usable | composite (snap + sizzle); crackle is noisy, start not crisp enough |
| `buff_overclock_pickup` | `sfx/jungle/buff_overclock_pickup.ogg` | 0.25 s | OVERCLOCK signet: energy drink can cracks open, fizz, quick rising electric zing | Mirelo | final | 0.25 s |

### 4. Programs by damage type

| ID | File | Length | Character | Model / method | Status | Note |
|---|---|---|---|---|---|---|
| `kinetic_cast` | `sfx/programs/kinetic_cast.ogg` | 0.50 s | Kinetic launch: dry pneumatic thunk with a ratchet click, physical | Mirelo | final |  |
| `kinetic_hit` | `sfx/programs/kinetic_hit.ogg` | 0.13 s | Kinetic hit: hard dry slug-on-steel crack, no ringing tail | Mirelo | final |  |
| `kinetic_area` | `sfx/programs/kinetic_area.ogg` | 1.20 s | Kinetic area: heavy ground slam, dry concrete crack, scattering gravel | Mirelo, two takes layered | final | composite (slam from r1t1 + gravel from r2t1) |
| `tech_cast` | `sfx/programs/tech_cast.ogg` | 0.19 s | Tech launch: clean electric charge-and-release zap, bright and precise | Mirelo | final | 0.19 s, shorter than planned |
| `tech_hit` | `sfx/programs/tech_hit.ogg` | 0.26 s | Tech hit: crisp clean electric snap | procedural (numpy synthesis) | final | procedural: discharge click with two micro-sparks, short square-ish zap falling 3.4 to 2.1 kHz, gated 118 Hz buzz, small high ring, no noise tail. M_max -23.1 LUFS (limiter cap, see the loudness note). |
| `tech_area` | `sfx/programs/tech_area.ogg` | 1.10 s | Tech area: expanding electric field, clean crackle and smooth hum dissipating | procedural (numpy synthesis) | final | procedural: discharge pop and low thump, 110 Hz hum (two detuned voices) through a low-pass that opens to 5.2 kHz within 0.22 s and closes while the hum fades, sparse tonal crackle pings with falling density. |
| `override_cast` | `sfx/programs/override_cast.ogg` | 0.34 s | Override launch: corrupted digital glitch burst, stuttering, bit-crushed | Mirelo, re-cut/edited | final | manual re-cut to three glitch bursts |
| `override_hit` | `sfx/programs/override_hit.ogg` | 0.45 s | Override hit: harsh distorted data-corruption crunch | Mirelo | final |  |
| `override_area` | `sfx/programs/override_area.ogg` | 1.30 s | Override area: ominous low distorted glitch swell with sub rumble | Mirelo | final |  |

### 5. Interface

| ID | File | Length | Character | Model / method | Status | Note |
|---|---|---|---|---|---|---|
| `ui_purchase` | `sfx/ui/ui_purchase.ogg` | 0.60 s | purchase confirmed: crisp coin clink plus a clean bright chime | Mirelo | final |  |
| `ui_quote` | `sfx/ui/ui_quote.ogg` | 0.11 s | price quote shown: soft tiny digital tick | Mirelo | final |  |
| `ui_insufficient` | `sfx/ui/ui_insufficient.ogg` | 0.30 s | not enough Credits: dull low double buzz | procedural (numpy synthesis) | final | procedural; generated take was harsh and high |
| `ui_ping` | `sfx/ui/ui_ping.ogg` | 0.25 s | map ping: single bright clear chime with short tail | Mirelo | final |  |
| `match_start_horn` | `sfx/ui/match_start_horn.ogg` | 1.72 s | match start: one powerful electronic stadium horn blare | procedural (numpy synthesis) | final | procedural; generated takes were crowd roar, garbled speech or two blasts |
| `victory` | `sfx/ui/victory.ogg` | 6.01 s | victory stinger: short triumphant electronic fanfare, bright resolve | ElevenLabs Music v2.5 | final |  |
| `defeat` | `sfx/ui/defeat.ogg` | 3.70 s | defeat stinger: short dark falling phrase, low and final | ElevenLabs Music v2.5 | final |  |

### 6a. Ambience

| ID | File | Length | Character | Model / method | Status | Note |
|---|---|---|---|---|---|---|
| `district_bluehour_loop` | `sfx/ambience/district_bluehour_loop.ogg` | 36.00 s | sealed district at blue hour: distant city hum, soft wind, faint electrical hum, no distinct events | Mirelo, rebuilt as grain texture | final | grain texture from the round-1 take; round-2 take had birds and footsteps |
| `district_rain_loop` | `sfx/ambience/district_rain_loop.ogg` | 24.00 s | steady medium rain on wet asphalt and awnings in a narrow street, wide, no thunder, no events | Mirelo; left and right channel are the steadiest stretches of two different takes, each closed by an equal-power crossfade | usable | levelled to -24 LUFS, 12 dB above the hum, so that it stays audible on the bed bus |

### 6b. Music

| ID | File | Length | Character | Model / method | Status | Note |
|---|---|---|---|---|---|---|
| `menu_theme_a` | `music/menu_theme_a.ogg` | 73.57 s | Menu theme A, 'broadcast ident': confident, punchy broken-beat drums, rubbery bass, bright brass-like synth stabs | ElevenLabs Music v2.5 | final | round-1 takes were standard 80s synthwave and were discarded |
| `menu_theme_b` | `music/menu_theme_b.ogg` | 74.21 s | Menu theme B, 'blue hour lobby': sleek and slightly ominous, marimba/glass mallet arpeggios, deep sub, dry minimal percussion, newsroom time-signal pips | ElevenLabs Music v2.5 | final |  |
| `match_loop` | `music/match_loop.ogg` | 63.98 s | Match loop: steady 120 BPM groove, restrained, muted plucked ostinato, rolling bass, no lead melody, no drops | ElevenLabs Music v2.5 | final | 32-bar loop at 120.03 BPM, I -28.0 LUFS |
| `match_objective` | `music/match_objective.ogg` | 31.99 s | Adaptive rising/objective layer: 120 BPM A minor, glassy marimba/mallet ostinato, tight syncopated hi-hats, pulsing sub-bass | ElevenLabs Music v2.5 | final | 16-bar loop aligned to `match_loop` (120.03 BPM), I -26.5 LUFS, TP -13.8 dBTP |
| `match_core` | `music/match_core.ogg` | 31.99 s | Adaptive Core-exposed climax layer: 120 BPM A minor, driving breakbeat drums, urgent staccato brass-synth pulses, deep sub | ElevenLabs Music v2.5 | final | 16-bar loop aligned to `match_loop` (120.03 BPM), I -25.0 LUFS, TP -12.5 dBTP |

### 7. Sound overhaul: additions and rebuilds

All 46 rebuilt and added SFX are loudness-matched to the classes above (`TP <= -1.0 dBTP`). Replaced originals are kept under `art/audio/sfx/<group>/previous/`.

- **Rebuilt existing (10)**: `match_start_horn` (2.15 s broadcast stadium horn), `core_alarm` (1.38 s industrial double-pulse klaxon), `drone_ranged_move_loop` (1.60 s even bipedal alloy gait, fixes open limping loop), `drone_siege_move_loop` (2.40 s heavy crawler gait without hiss), `drone_melee_death` (0.74 s electrical short-circuit & clatter), `tech_cast` (0.35 s fuller layered arc launch), `tech_hit` (0.26 s punchy electric discharge), `buff_bite_pickup` (0.82 s machined jaw-clamp + surge), `buff_overclock_pickup` (0.74 s can-tab crack + rising 4-step chime), `wrecker_collapse` (2.15 s hydraulic blowout + steel collapse without vocal groan).
- **Combat & material hits (`sfx/combat/`, 11)**: `op_attack_ranged`, `op_attack_melee`, `op_hit`, `structure_hit`, `shield_hit`, `shield_up`, `heal_pulse`, `op_death_enemy`, `op_death_ally`, `op_respawn`, `low_health_pulse`.
- **Private confirmations & UI (`sfx/ui/`, 5)**: `confirm_lasthit`, `confirm_deny`, `confirm_kill`, `confirm_assist`, `ui_click`.
- **Program shapes, ally/enemy & CC (`sfx/programs/`, 12)**: `prog_line_ally`, `prog_line_enemy`, `prog_cone_ally`, `prog_cone_enemy`, `prog_circle_warn`, `prog_nova_ally`, `prog_nova_enemy`, `prog_target_ally`, `prog_target_enemy`, `prog_move_dash`, `prog_move_blink`, `prog_cc_hit`.
- **Objective & Core cues (`sfx/structures/`, 8)**: `obj_relay_own`, `obj_relay_enemy`, `obj_relay_tick`, `obj_wrecker_spawn`, `obj_wrecker_own`, `obj_wrecker_enemy`, `obj_core_exposed_own`, `obj_core_exposed_enemy`.

### 8. Events that had no sound of their own

Several events of a match had no sound: a Node or Gate falling out of earshot, the Relay opening and being taken,
the own death, a buff's end, the countdown. Nine files; which event asks for which is
`docs/unreal/modules/audio/sheet.md`, section 11.

**How they are built, and why not as takes.** 99 takes were generated for them (62 with `mirelo_text_to_audio`,
37 with `elevenlabs_music_v2_5`). None became a file as it was:
- Mirelo answered most requests for a signal, a chime or a power-down with foley (a crash, clatter, a dog, coughs)
  or with a rumble 20 to 40 dB under full scale. A listening check of a near-empty take is worth nothing: a take
  has to be brought to level before it is judged, and each take used here was looked at as a spectrogram as well.
- The music model gave a bass hit with its reverb where a rise was asked for: measured per quarter second, what
  lies above 300 Hz is 10 to 20 dB under the bass and falls with it. Asked for brighter, it wrote fanfares with
  trumpets and drums.
- What the takes do hold is used: five low hits and crashes, one rising swell, one buzz.

The voice of each cue is a sound the game already has, replayed lower, in steps, by resampling and
summing only (no synthesis): the takedown's chime (`confirm_kill`) for Nodes and Gates, the Relay's own sounds for
the Relay (its capture's chord `obj_relay_own`, higher and short, for its opening; its tick `obj_relay_tick` over a
buzz for its being taken), the low-health heartbeat (`low_health_pulse`) for the own death, the purchase's
chime (`ui_purchase`) for a buff's end, the interface's click (`ui_click`) for the countdown. Rising steps confirm,
falling steps warn; a Gate's cue is a Node's with one step and one weight more. The falling ones step and do not
glide: a chime sliding down was heard as "a hollow vocal moan" (the first set had found the same for tonal
glides).

Loudness (maximum momentary, as above): the Nodes' news -18.0 LUFS (under the placed explosion's -17), the Gates'
-16.5 (the level of `obj_core_exposed_*`), the Relay's two -19.0, the own death -20.0, the buff's end -21.0 (at -24 it stood
2.6 dB over a fight's mix in a recorded match), the countdown's beat -21.0. All mono, OGG Vorbis q6, 44.1 kHz.

| ID | File | Length | Character | Model / method | Status | Note |
|---|---|---|---|---|---|---|
| `obj_node_enemy` | `sfx/structures/obj_node_enemy.ogg` | 0.81 s | an enemy Node fell, anywhere: a tight low hit, then the takedown's chime twice, the second a fourth higher | low hit: take `obj_node_enemy_m8` (music model), 30-260 Hz, decaying; `confirm_kill` at -7 st and at -2 st; cut, resampled, summed, levelled | final |  |
| `obj_node_own` | `sfx/structures/obj_node_own.ogg` | 1.13 s | the own Node fell: a dark hit, then the chime twice, the second a fourth lower | dark hit: take `obj_node_own_m4` (music model), its first second; `confirm_kill` at -5 st and at -10 st; cut, resampled, summed, levelled | final |  |
| `obj_gate_enemy` | `sfx/structures/obj_gate_enemy.ogg` | 1.29 s | an enemy Gate fell beside an open Core: a heavy boom, a soft rising swell, the chime three times, each higher | boom: take `obj_gate_enemy_m9`, 28-320 Hz; swell: take `obj_relay_open_m3`, its rising second, 15 dB down; `confirm_kill` at -12, -7 and -3 st; cut, resampled, summed, levelled | final |  |
| `obj_gate_own` | `sfx/structures/obj_gate_own.ogg` | 1.83 s | the own Gate fell beside an open Core: a crash, the chime three times, each lower | crash: take `obj_gate_own_m2`, 1.7 s; `confirm_kill` at -7, -12 and -17 st; cut, resampled, summed, levelled | final |  |
| `obj_relay_open` | `sfx/structures/obj_relay_open.ogg` | 0.85 s | the Relay can be taken: a rising hum, then the Relay's own chord as two short high signals, the second higher | hum: take `obj_relay_open_m3`, its rising part, 250-3500 Hz; `obj_relay_own`'s first 0.2 and 0.3 s at +5 and +10 st, above 400 Hz; cut, resampled, summed, levelled | final |  |
| `obj_relay_contested` | `sfx/structures/obj_relay_contested.ogg` | 0.67 s | the own Relay is being taken: a buzz with the Relay's tick four times, two pitches in turn | buzz: take `obj_relay_contested_m4`, 0.6 s; `obj_relay_tick` at 0, -5, 0, -5 st, 0.12 s apart; cut, resampled, summed, levelled | final |  |
| `op_death_self` | `sfx/combat/op_death_self.ogg` | 1.28 s | the own Operative is eliminated, heard from inside the suit: the death's hit, then one last heartbeat that slows and stops | `op_death_ally` from its hit on (0.32 to 0.86 s of the file); `low_health_pulse` at -3 st, slowing to 0.7 of its speed; cut, resampled, summed, levelled | final |  |
| `buff_expired` | `sfx/jungle/buff_expired.ogg` | 0.63 s | a camp buff of the own Operative ran out: the purchase's chime, twice and falling, cut short | `ui_purchase`'s first 0.2 s at -5 st and 0.24 s at -10 st; cut, resampled, summed, levelled | final |  |
| `countdown_tick` | `sfx/ui/countdown_tick.ogg` | 0.30 s | one beat of the countdown before the horn (played at 3, 2 and 1 s, the last a major third higher): a tight thump under the interface's click | thump: take `obj_node_enemy_m8`, 35-200 Hz, decaying in 0.07 s; `ui_click` at -5 st; cut, resampled, summed, levelled | final |  |

## Generator problems worth knowing

Mirelo returns silent files (peak below -30 dBFS) for roughly one take in five at 2 s and for most takes at 1 s; it
turns prompts with "death", "growl" or "drone" into breathing, groans, animal voices or musical drones; electric
prompts often come back as plain hiss. All items that the tables of the first set mark `open` or `usable`
(`drone_ranged_move_loop`, `drone_siege_move_loop`, `drone_melee_death`, `wrecker_collapse`, `buff_bite_pickup`)
were rebuilt in the overhaul (section 7).

## Listening samples

- `art/audio/sfx/sample_lane.mp3`: a drone wave walks in, attacks an outer Node, the Node answers, the drones die (13 s).
- `art/audio/sfx/sample_damage_types.mp3`: Kinetic, Tech, Override, each launch, hit, area (12.5 s).
- `art/audio/music/sample_music.mp3`: 20 s each of menu theme A, menu theme B and the match loop (62 s).
