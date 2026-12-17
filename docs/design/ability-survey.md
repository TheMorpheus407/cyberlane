# Cyberlane ability survey: building blocks from existing games

Version 1, 2026-11-15. Input for the Program system (spec v2, sections 15 to 38). All numbers that change with patches
carry a source and the retrieval date 2026-11-15.

## Contents

1. [Summary](#1-summary)
2. [Method and sources](#2-method-and-sources)
3. [Building-block vocabulary](#3-building-block-vocabulary)
4. [Comparison with the spec](#4-comparison-with-the-spec)
5. [Evadability under perfect scripting](#5-evadability-under-perfect-scripting)
6. [Forty abilities as recipes](#6-forty-abilities-as-recipes)
7. [Price anchors](#7-price-anchors)
8. [Mechanics from Overwatch, Valorant and Diablo](#8-mechanics-from-overwatch-valorant-and-diablo)
9. [Open questions and unverified claims](#9-open-questions-and-unverified-claims)
- [Appendix A. Sources](#appendix-a-sources)
- [Appendix B. Hand-tagged random sample](#appendix-b-hand-tagged-random-sample)
- [Appendix C. Keyword frequency over all 2,049 abilities](#appendix-c-keyword-frequency-over-all-2049-abilities)

---

## 1. Summary

- **Material.** 2,049 abilities from four public data sets (League of Legends 865, Dota 2 778, Overwatch 276, Valorant
  130) were read by script. A seeded random sample of 158 abilities was decomposed into building blocks by hand. About
  220 wiki and official pages were fetched to check numbers and unusual mechanics in all seven game series,
  including Smite 2, Heroes of Newerth and Diablo II/III/IV.
- **Shape of the space.** An ability uses 3.8 blocks on average. The sampled abilities use 115 distinct blocks, so the
  vocabulary has a long tail: a few blocks appear everywhere, many appear once.
- **Tier 1 (31 blocks)** expresses 32 % of sampled abilities completely (95 % bootstrap interval 25 to 40 %) and 71 % with
  at most one block missing. **Tiers 1 and 2 (73 blocks)** express 74 % completely (67 to 81 %) and 95 % with at most one
  missing block. Tier 3 holds the signature mechanics: revive, rewind, copying enemy abilities, banish, time stop, portals,
  clones. Details in [4.4](#44-priority-tiers).
- **Largest gaps in the spec:** (1) death-related defences: health floor, revive, rewind of state; (2) Break, the
  suppression of passives, which matters doubly because the spec makes Daemons as strong as actives; (3) facing and
  line-of-sight conditions; (4) effects when a displaced unit collides with a wall or another unit; (5) neutral camps as a
  target class, which the spec predates. Further gaps in [4.2](#42-gaps-mechanics-the-spec-cannot-express).
- **Price ladder from cooldown data** (League of Legends medians, Data Dragon 16.22.1): damage skillshot 8 s, shield or
  heal 10 s, hard-CC skillshot 11 s, dash 12 s, targeted hard CC 12 s, untargetability 16 s, spell shield or parry 20 s;
  ultimates: execute 85 s, targeted hard CC 108 s, area hard CC 110 s, global reach 138 s; Flash and Guardian Angel 300 s.
  Dota 2 shows the same order. The ranking is in [7.3](#73-ranking-of-expensive-and-cheap-blocks).
- **Perfect scripting.** A script's reaction time is the network and tick latency, roughly 0.1 to 0.3 s. Every skillshot
  then has a computable distance inside which it cannot be dodged by walking (for a Morgana-Q-like binding about 490 units
  of 1,300, for a Nautilus-Q-like hook about 890 of 1,122, at 0.2 s). Instant targeted effects can only be answered before
  or after they land. Reactive defences such as spell shields and stasis become close to perfect and must be priced on
  that basis. Details in [5](#5-evadability-under-perfect-scripting).
- **From the non-MOBAs:** Diablo IV's Ritual/Invocation runes and Season 9 Horadric Spells (condition fills an
  accumulator, accumulator pays for an effect, modifiers bolt onto an existing skill), the per-skill proc coefficient of
  Diablo III and IV, Valorant's information kit and per-ability credit prices, Overwatch's performance-charged ultimates and
  its Stadium powers that rewrite one ability each.

---

## 2. Method and sources

### 2.1 What was surveyed

"Reviewed individually" counts the figures whose ability texts or wiki pages were read and decomposed one by one in this
work: the hand-tagged sample, the curated cooldown lists of section 7, the data-set lookups for examples, the wiki checks
and the recipes. "Read by script" means the ability texts went through the keyword tagger of [2.4](#24-keyword-tagger-as-a-second-signal).

| Game | Roster (as of source date) | Read by script | Reviewed individually | Main sources |
|---|---|---|---|---|
| League of Legends | 173 champions, newest Locke (2026-06-24) [lol:List_of_champions] | 173 champions, 865 abilities [DD] | 146 (53 from the random sample, 60 through text lookups, 22 through wiki pages, the rest through the curated cooldown classes; overlaps counted once) | Data Dragon 16.22.1, LoL wiki |
| Dota 2 | 127 heroes, patch 7.41f (2026-09-15), newest Largo [dfeed:herolist] | 127 heroes, 778 entries incl. sub-abilities, 597 visible [DC] | 95 (38 sample, 57 text lookups, 24 wiki or data-feed pages, plus curated classes) | dotaconstants, official data feed, Liquipedia |
| Smite 2 (open beta OB47) | 95 to 98 gods (the wiki's count and its pantheon lists disagree) [smite2:Gods] | none (no open data set used) | 10 gods through wiki pages (Loki, Merlin, Discordia, Jing Wei, Ymir, Thor, Ra, Zeus, Bacchus, Cu Chulainn) | Smite 2 wiki |
| Heroes of Newerth | 139 heroes; official servers closed 2022-06-20; "Reborn" beta since 2025-11-11 with about 80 heroes [wp:HoN] | none | 10 heroes through wiki pages (Puppet Master, Gemini, Gladiator, Pebbles, Kinesis, Chronos, Pollywog Priest, Engineer, Valkyrie, Devourer) | HoN fandom wiki |
| Overwatch | 54 heroes [ow:Heroes] | 54 heroes, 276 abilities incl. weapons [OF] | 47 (24 sample, 15 text lookups, 27 wiki pages) | OverFast (scrape of the official hero pages), Overwatch wiki |
| Valorant | 30 agents, newest Hush (patch 13.09) [val:patch-13-09] | 30 agents, 130 abilities [VA] | 30, all (17 sample, 19 text lookups, 20 wiki pages) | valorant-api.com, Valorant wiki, official patch notes |
| Diablo II / III / IV | class skill systems, item powers, runes | none | D2: five class skill systems (Sorceress, Paladin, Assassin, Druid, Necromancer) and four runewords; D3: three skills with all five runes, 14 legendary items, Kanai's Cube; D4: Fireball variants, six aspects, four runes, Spiritborn, Horadric Spells | classic.battle.net archive, official D3 site, maxroll, fextralife, wowhead |

Number checks and unusual mechanics were researched in four groups (League of Legends with Smite; Dota 2 with HoN;
Overwatch with Valorant; Diablo). Pages were read through the normal page URLs or, where a wiki refused automated
fetching (Fandom, Liquipedia, wiki.gg), through the same wiki's public read-only MediaWiki API. Every claim taken
from them carries the page it came from. Data sets were downloaded and evaluated directly.

### 2.2 Source tags

Every example and number carries one tag:

| Tag | Meaning |
|---|---|
| `[DD]` | Ability text in Riot Data Dragon 16.22.1 (official static data) |
| `[DC]` | Ability text or flag in OpenDota dotaconstants (extracted from game files) |
| `[OF]` | Ability text from the official Overwatch hero pages via OverFast API |
| `[VA]` | Ability text from valorant-api.com (community mirror of game files) |
| `[lol:Page]`, `[smite2:Page]`, `[lp:Page]`, `[dhero:id]`, `[ditem:id]`, `[hon:Page]`, `[ow:Page]`, `[val:Page]`, `[d2:…]`, `[d3:…]`, `[d4:…]` | Verified at a web page; the key resolves to a URL in [Appendix A](#appendix-a-sources) |
| `(m)` | From memory, not re-checked in this work |

Data-set texts confirm what an ability does; they rarely contain numbers. Numbers come from wiki pages or from the data
fields for cooldowns.

### 2.3 Hand-tagged sample and coverage estimate

- **Sample.** Python `random.Random(20261115)`, stratified: 60 League of Legends, 45 Dota 2, 30 Overwatch, 25 Valorant
  abilities drawn from the full lists. Two Dota entries had no usable text (Ringmaster *Crack*, Oracle *Prognosticate*) and
  were dropped, leaving 158. Two more (the Overwatch weapons *Caduceus Blaster* and *Light Gun*) contain no Program block
  after normalisation and are left out of the coverage figures, which therefore use n = 156.
- **Tagging.** Each ability got the set of blocks it needs; parameter values are free. Normalisation for a top-down game:
  a lobbed projectile counts as a ground circle with travel delay; an aura counts as a zone anchored to the caster; runtime
  costs (mana, energy, health, secondary meters) are parameters every Program has; percent-health, true damage and
  distance scaling are parameters of direct damage; marks, stacks, thresholds and consumption form one stack block;
  Overwatch and Valorant primary weapons map to Cyberlane's basic attack and were left out of the Program count.
- **Coverage.** An ability is *fully covered* by a tier set when all its blocks are in the set, and *nearly covered* when
  at most one is missing. Intervals come from 4,000 bootstrap resamples of the 156 abilities.
- **Check against an optimiser.** A greedy optimiser that adds the block with the highest gain in full coverage reaches
  35 % with 31 blocks; the hand-chosen Tier 1 reaches 32 % with 31 blocks. The gap comes from two deliberate choices
  (targeted delivery and the stack block, see 4.4), so the choice is close to what the data allow.
- **Limits.** One rater, no second opinion. The sample covers four of the seven series; Smite 2, HoN and Diablo feed the
  vocabulary and the gap analysis, and the coverage numbers rest on the other four. Valorant is utility-heavy, Overwatch descriptions are
  one-liners, and Dota's list includes sub-abilities (for example *Stop Sun Ray*). Coverage numbers are therefore
  estimates with roughly ±7 points of sampling error and an unknown rater bias.
- **Frequency classes** used in the vocabulary: *very common* = in at least 10 % of sampled abilities; *common* = 3 to 10 %;
  *rare* = below 3 % but found in several figures or games; *single case* = one or two figures known. Where a block is not
  in the sample, the class is an estimate from the data-set lookups and is marked "est.".

### 2.4 Keyword tagger as a second signal

All 2,049 abilities were also tagged by regular expressions (around 100 rules). Measured against the hand tags of the
sample, the tagger is good for slow (precision 0.81, recall 1.00), stun (0.83/0.77), dash (0.93/0.81) and root
(0.80/0.80), and poor for heal (0.41/0.93), shield (0.39/1.00), unit-targeted delivery (0.41/0.75) and zones
(0.75/0.21). Its table ([Appendix C](#appendix-c-keyword-frequency-over-all-2049-abilities)) is used only for per-game
contrasts, for example "33 % of Valorant agents have a flash or nearsight effect".

Dota's data carries explicit behaviour flags, which are more reliable than text: of 597 visible hero abilities, 32 % are
unit-targeted, 27 % no-target, 26 % point-targeted, 17 % passive, 16 % area, 4 % channelled, 4 % autocast attack
modifiers; 56 are innate abilities [DC].

---

## 3. Building-block vocabulary

Block IDs use an axis prefix: `act` activation, `del` delivery, `hit` hit rules, `dmg` damage, `cc` crowd control and
displacement, `st` status, `def` healing and protection, `mob` movement, `wld` summons and world objects, `vis` vision,
`res` resources, `cd` cooldowns, `trg` triggers, `cnd` conditions, `stk` stacks and marks, `ter` terrain, `frm`
transformation, `msc` miscellaneous. Percentages in the frequency column are shares of the 158 sampled abilities.
Game abbreviations: LoL, Dota, Smite (Smite 2), HoN, OW, Val, D2/D3/D4.

### 3.1 Activation

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `act.active` | Manual cast; the default | almost every ability | very common |
| `act.passive` | Always on, or fires on an event without input | LoL Vayne W *Silver Bolts* is now passive [lol:Vayne]; Dota Sven *Great Cleave* [DC]; OW sub-role passives [ow:Passive_ability] | very common (16 %; 17 % of Dota abilities carry the Passive flag [DC]) |
| `act.toggle` | On/off state, often with upkeep or mode switch | Dota Witch Doctor *Voodoo Restoration* drains mana per second [DC]; OW Lúcio *Crossfade* [OF]; Val Viper *Toxic Screen* burns fuel while up [val:Viper]; D2 Paladin auras, one at a time [d2:paladin-offense] | common (3 %) |
| `act.channel` | Sustained cast, interrupted by disables, often immobile | Dota Shadow Shaman *Shackles* [DC]; LoL Karthus *Requiem* 3 s [DD]; OW Reaper *Death Blossom* [OF]; LoL Warwick R [DD] | common (3 %; 4 % Channeled flag in Dota) |
| `act.charge_up` | Holding the input grows range, speed or damage | LoL Xerath Q range grows while charging [DD]; Val Sova *Shock Bolt* velocity [VA]; Val Breach *Fault Line* distance [VA]; OW Baptiste *Exo Boots* [OF] | rare to common (2 %) |
| `act.recast` | Second or third activation of the same ability inside a window | LoL Lux E detonates on recast [DD]; LoL Lissandra E teleports to the claw [DD]; LoL Ahri R three casts [DD]; LoL Riven Q three strikes [DD] | common (6 %) |
| `act.charges` | Stored uses that recharge independently | LoL Rumble E holds 2 harpoons [DD]; LoL Vi E 2 charges [DD]; Val Phoenix *Curveball* 2 charges [val:Phoenix]; LoL Teemo R mushroom ammo [DD] | common (4 %) |
| `act.autocast` | Attack modifier applied automatically while enabled | Dota *Autocast* flag on 21 abilities, e.g. Drow Ranger *Frost Arrows* [DC] | rare (Dota only) |
| `act.timed` | Fires itself on a schedule | LoL Rakan passive shield [DD]; D3 *Belt of the Trove* casts Bombardment every 4 s [d3:belt] | rare |
| `act.mode_select` | Variant chosen at cast time from a fixed menu | Val Miks *M-pulse* concuss or heal [VA]; Val Astra star becomes smoke, stun or pull [val:Astra]; LoL Hwei 3 subjects × 3 spells [lol:Hwei] | rare |
| `act.while_disabled` | Castable during crowd control | LoL Tryndamere R [lol:Tryndamere]; Dota Templar Assassin *Refraction* with Shard [dhero:46] | single case to rare |

### 3.2 Delivery

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `del.self` | Affects only the caster | Dota Sven *God's Strength* [DC]; LoL Olaf W [DD] | very common (implicit) |
| `del.target_enemy` | Unit-targeted; cannot be missed by walking once cast | Dota Lion *Hex* [DC]; LoL Vi R [DD]; LoL Malzahar R [DD]; Dota Legion Commander *Duel* [DC] | very common in Dota (32 % Unit Target flag incl. ally targets [DC]), common in LoL (8 % of sample), nearly absent in OW and Val |
| `del.target_ally` | Unit-targeted on an ally | Dota Oracle *False Promise* [dhero:111]; LoL Zilean R [lol:Zilean]; OW Brigitte *Repair Pack* [OF]; OW Lifeweaver *Life Grip* [ow:Lifeweaver] | common (4 %) |
| `del.line` | Travelling projectile; parameters width, speed, range, cast time | LoL Ezreal Q [lol:Ezreal]; LoL Morgana Q [lol:Morgana]; Dota Pudge *Meat Hook* [dhero:14]; OW Soldier: 76 *Helix Rockets* [OF] | very common (14 %) |
| `del.line_area` | Instant rectangle | LoL Poppy Q [DD]; LoL Xin Zhao W thrust [DD]; OW Reinhardt *Earthshatter* [OF] | common (3 %) |
| `del.cone` | Sector in front of the caster | Dota Jakiro *Dual Breath* [DC]; OW Junker Queen *Carnage* [OF]; LoL Xayah R fan [DD] | common (6 %) |
| `del.circle` | Area at a target point, instant, delayed or reached by a lob | Dota Kunkka *Torrent* [DC]; LoL Volibear E [DD]; LoL Annie R [DD]; Val Harbor *Storm Surge* [VA]; OW Emre *Cyber Frag* [OF] | very common (14 %, plus 5 % lobbed) |
| `del.nova` | Area centred on the caster | Dota Slardar *Slithereen Crush* [DC]; OW Reaper *Death Blossom* [OF]; LoL Rengar W [DD] | very common (11 %) |
| `del.anchor` | Area or effect originating from an own object | LoL Orianna R around the Ball [DD]; LoL Syndra spheres [DD]; Val Astra stars [val:Astra]; Dota Visage familiar *Stone Form* [DC] | rare |
| `del.beam` | Instant line (hitscan) or sustained beam | LoL Xerath Q [DD]; LoL Lux R [DD]; OW Zarya *Particle Cannon* [OF]; OW Sombra *Hack* [ow:Sombra] | rare in MOBAs (1 %), common as OW weapons |
| `del.chain` | Jumps from target to target | LoL Brand R up to 5 bounces [DD]; Dota Lich *Chain Frost* up to 10 bounces [DC]; D3 *Myken's Ball of Hate* lets Electrocute chain back [d3:orb] | rare (1 to 2 %) |
| `del.global` | Map-wide reach, or hits all enemies | LoL Ashe R [lol:Ashe]; LoL Karthus R [DD]; Dota Zeus *Thundergod's Wrath* [DC]; Val Tejo *Armageddon* aimed on a map view [VA] | rare (2 %), high impact |
| `del.vector` | Two-point placement: start and direction | Dota Windranger *Gale Force* [DC]; Dota Tusk *Walrus Kick* [DC]; Val Viper *Toxic Screen* [VA]; HoN Engineer *Steam Turret* [hon:Engineer] | rare (2 %) |
| `del.ring` | Only the edge or a band of the area counts | LoL Lillia Q true damage at the edge [DD]; LoL Zaahen E edge bonus [DD]; LoL Veigar E cage stuns on crossing [DD] | rare |
| `del.arc` | Curved path | LoL Diana Q [DD] | single case |
| `del.trail` | Leaves an effect along a path | LoL Singed *Poison Trail* [DD]; Dota Batrider *Firefly* [DC]; Val Fade *Haunt* trails [val:Fade] | rare |
| `del.expanding` | Area that grows or advances as a wave | Dota Tidehunter *Ravage* [DC]; Dota Medusa *Gorgon's Grasp* three growing groups [DC]; Val Tejo *Armageddon* wave [VA] | rare |
| `del.attack` | Empowers or converts the next basic attack(s) | LoL Garen Q [DD]; LoL Kayle E becomes ranged [DD]; LoL Twitch R piercing attacks [DD]; Dota Earthshaker *Enchant Totem* [DC] | common (8 %) |
| `del.delay` | Timer between cast and effect, or detonation later | LoL Poppy Q eruption [DD]; Val Gekko *Mosh Pit* [VA]; Val Killjoy *Lockdown* 13 s windup [val:Killjoy] | common (9 %) |

### 3.3 Hit rules and projectile behaviour

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `hit.first` | Stops at the first valid target (default) | LoL Ahri E [DD]; LoL Dr. Mundo Q [DD]; Dota Pudge *Meat Hook* [DC] | very common |
| `hit.first_of_class` | Passes some target classes, stops at others | LoL Ashe R stops at the first champion [lol:Ashe]; LoL Ezreal W sticks to champions, structures, epic monsters [DD] | common (est.) |
| `hit.pierce` | Hits everything along the path, often with falloff | LoL Neeko E [DD]; LoL Caitlyn Q with reduced damage after the first [DD]; D3 *Light of Grace* makes Ray of Frost pierce [d3:orb] | common (4 %) |
| `hit.bounce` | Ricochets off walls or units | Val Sova *Shock Bolt* up to two wall bounces [VA]; Smite Discordia apple bounces off walls [smite2:Discordia]; D4 Fireball *Illumination* bounces and explodes [d4:Fireball] | rare |
| `hit.return` | Comes back to the caster, may hit again or be caught | LoL Ahri Q true damage on the way back [DD]; LoL Gnar Q catch reduces the cooldown [DD] | rare |
| `hit.stick` | Attaches to the first target and acts later | LoL Ezreal W [DD]; LoL Fizz R [DD] | rare |
| `hit.split` | Spawns child projectiles on hit or expiry | LoL Vel'Koz Q [DD]; D3 Magic Missile *Split* [d3:magic-missile] | rare |
| `hit.mutate` | Projectile changes after a hit | LoL Neeko E grows and roots longer after hitting [DD] | single case |
| `hit.multi` | Several projectiles, spread or volley | Dota Medusa *Split Shot* [DC]; Dota Weaver *Geminate Attack* [DC]; LoL Kai'Sa Q missiles [lol:Kai'Sa]; Val Jett *Blade Storm* knives [VA] | rare to common (1 %, est. higher) |
| `hit.projectile_interaction` | Projectiles interact with each other or with zones | LoL Galio Q two blasts merge into a tornado [DD]; OW Baptiste *Amplification Matrix* doubles friendly projectiles passing through [ow:Baptiste]; Dota Faceless Void *Distortion Field* slows incoming attack projectiles [dhero:41] | rare |

### 3.4 Damage

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `dmg.direct` | Damage from flat values and stat scaling | almost every damaging ability | very common (42 % of sampled abilities deal damage) |
| `dmg.pct_hp` | Percent of current, maximum or missing health (parameter of direct damage) | LoL Dr. Mundo Q current health [DD]; LoL Vayne W max health [lol:Vayne]; LoL Kayle E missing health [DD]; Dota Zeus *Static Field* current health [DC] | common (7 %) |
| `dmg.true` | Ignores resistances (Override in spec terms) | LoL Lillia Q edge [DD]; Dota *Pure* damage, e.g. *Meat Hook* [DC] | rare to common |
| `dmg.dot` | Damage over time | Dota Ringmaster *Impalement Arts* bleed [DC]; Dota Jakiro *Dual Breath* [DC] | common (8 %) |
| `dmg.execute` | Kills below a threshold, or damage rising steeply with missing health | LoL Pyke R, Urgot R, Cho'Gath R, Garen R, Darius R [DD]; Dota Axe *Culling Blade* [DC]; Val Deadlock *Annihilation* [VA] | rare (1 to 2 %), almost always ultimates |
| `dmg.distance` | Effect grows with distance travelled | LoL Ashe R stun 1 to 3.5 s [lol:Ashe]; Dota Mirana *Sacred Arrow* stun up to 5 s at 1,500 units [dhero:9]; HoN Valkyrie *Javelin of Light* 0.5 to 5 s [hon:Valkyrie]; LoL Jinx R gains damage as it travels [DD] | rare, iconic |
| `dmg.echo` | Damage stored on a target and released later | LoL Zed R repeats a share of damage dealt [DD]; LoL Mel passive detonates once lethal [lol:Mel]; OW Illari *Captive Sun* explodes after significant damage [OF] | rare |

### 3.5 Crowd control and displacement

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `cc.slow` | Movement speed reduction | LoL Ashe W [DD]; Dota Drow Ranger *Frost Arrows* [DC] | very common (14 %; keyword tagger 18 % of all 2,049) |
| `cc.stun` | No movement, attacks or casts | LoL Nautilus Q [lol:Nautilus]; Dota Sven *Storm Hammer* [DC]; Val concuss effects (Breach *Fault Line*) [VA] | common (8 %) |
| `cc.root` | No movement; may still attack and cast | LoL Morgana Q [lol:Morgana]; OW Junkrat *Steel Trap* 2.5 s [ow:Junkrat] | common (3 %) |
| `cc.airborne` | Knock-up: stun that cleanse items cannot remove in LoL | LoL Vi R [DD]; Quicksilver Sash cannot remove Airborne [lol:Quicksilver_Sash] | rare to common (2 %) |
| `cc.knockback` | Pushed away | LoL Vayne E [DD]; OW Pharah *Concussive Blast* [OF] | common (5 %) |
| `cc.pull` | Pulled toward a point or the caster | Dota *Meat Hook* [DC]; OW Zarya *Graviton Surge* [OF]; LoL Orianna R [DD] | rare to common |
| `cc.throw` | Displaced unit becomes a projectile or collision source | LoL Lee Sin R: enemies the kicked target hits are knocked up [DD]; Dota Tiny *Toss* [DC]; HoN Pebbles *Chuck* [hon:Pebbles]; LoL Urgot E flips the champion behind him [DD] | rare (2 %) |
| `cc.wall_stun` | Displacement that stuns only if the target hits terrain | LoL Vayne E, Poppy E [DD]; OW Domina, Val Hush *Displacement* [ow:Domina] [val:patch-13-09] | rare, rising in new designs |
| `cc.silence` | No Program casts (Valorant: suppress; OW: hack) | Dota Silencer *Global Silence* [DC]; Val KAY/O *ZERO/point* [val:KAY/O]; OW Sombra *Hack* 1 s lockout [ow:Sombra] | rare to common (1 to 2 %) |
| `cc.disarm` | No basic attacks | Dota Crystal Maiden *Frostbite* [DC]; Val Vyse *Steel Garden* jams primary weapons [val:Vyse]; D4 Daze [d4:Stats] | rare (1 to 2 %) |
| `cc.polymorph` | Hex: no attacks, no casts, usually slowed | Dota Lion *Hex* [DC]; LoL Lulu W [DD]; HoN Pollywog Priest *Morph* [hon:Pollywog_Priest] | rare |
| `cc.fear` / `cc.charm` / `cc.taunt` | Forced walk away / toward / attack the caster | LoL Fiddlesticks Q (fear), Ahri E (charm), Rammus E (taunt) [DD]; Dota Axe *Berserker's Call* [DC] | rare |
| `cc.sleep` | Disable that breaks on damage | OW Ana *Sleep Dart* up to 5 s [ow:Ana]; Smite *Mesmerize* [smite2:Crowd_Control] | rare |
| `cc.suppress` | Hard disable that cleanses cannot remove, usually channelled | LoL Malzahar R, Warwick R [DD] | rare |
| `cc.ground` | No movement abilities (Smite: cripple) | LoL Cassiopeia W [DD]; Smite *Cripple* [smite2:Crowd_Control] | rare |
| `cc.nearsight` | Vision reduced or screen blinded | LoL Nocturne R, Graves W [DD]; Val Omen *Paranoia* [VA]; Val flashes (33 % of agents by keyword) | rare in MOBAs, common in Valorant |
| `cc.blind` | Basic attacks miss | LoL Teemo Q [DD] | rare |
| `cc.break` | Passives disabled | Dota Silver Edge, *Viper Strike* [lp:Break]; Dota Hoodwink *Sharpshooter* [DC] | rare |
| `cc.banish` | Target removed from play, untouchable, cannot act | Dota Shadow Demon *Disruption* [DC]; Dota Outworld Destroyer *Astral Imprisonment* [DC]; LoL Mordekaiser R moves both into a death realm [DD]; Smite *Banish* [smite2:Crowd_Control] | rare |
| `cc.time_stop` | Everything in an area frozen, caster exempt | Dota Faceless Void *Chronosphere* [dhero:41] | single case |
| `cc.tether` | Linked; breaking the link needs distance | LoL LeBlanc E roots if the chain holds 1.5 s [DD]; Val Fade *Seize* [val:Fade]; Val Cypher *Trapwire* [VA] | rare |
| `cc.fire_rate_slow` | Attack speed reduction | Dota Viper *Nethertoxin* [DC]; Dota Medusa *Stone Gaze* [DC] | rare |
| `cc.forced_attack` | Target attacks the nearest unit, allies included | HoN Puppet Master *Puppet Show* [hon:Puppet_Master]; Dota Winter Wyvern *Winter's Curse* [DC] | rare; conflicts with Cyberlane's no-friendly-fire rule |
| `cc.swap` | Positions exchanged | Dota Vengeful Spirit *Nether Swap* [DC] | rare |
| `cc.return_target` | Target sent back to a marked position | Dota Kunkka *X Marks the Spot* [DC]; HoN Gladiator *Showdown* [hon:Gladiator] | rare |

Smite 2's own list for comparison: hard CC = banish, disarm, mesmerize, polymorph, root, silence, stun, taunt, knockback,
knock-up; soft CC = blind, cripple, intoxicate, slow, tremble (forced walk toward the source), vortex (pull to a point)
[smite2:Crowd_Control]. Diablo IV: slow, chill (enough chill becomes freeze), freeze, immobilise, stun, knockback,
knockdown, daze, fear, taunt, tether [d4:Stats].

### 3.6 Status effects

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `st.buff` | Stat increase (damage, attack speed, resistances) | LoL Olaf W [DD]; LoL Miss Fortune W 40 to 100 % attack speed [lol:Miss_Fortune]; Dota *God's Strength* [DC] | very common (10 %) |
| `st.debuff` | Stat reduction | LoL Rumble E magic resist [DD]; LoL Kayle Q armour and magic resist [DD] | common (4 %) |
| `st.vulnerable` | Target takes more damage | OW Zenyatta *Orb of Discord* +30 % [ow:Zenyatta]; Val Killjoy *Alarmbot* [VA]; D4 Vulnerable +20 % [d4:Stats] | rare to common (2 %) |
| `st.heal_reduction` | Less healing received | OW Ana *Biotic Grenade* −100 % [ow:Ana]; LoL Singed R adds Grievous Wounds [DD]; OW global rule: taking damage cuts healing received by 30 % for 3 s [ow:Passive_ability] | rare (1 %) |
| `st.max_health_loss` | Temporary maximum-health reduction | Val *decay* (Viper, Fade) [VA]; OW Doctrine ultimate lowers enemy maximum health [ow:Doctrine] | rare |

### 3.7 Healing, shields and protective states

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `def.heal` | Instant or over-time healing | LoL Soraka W, Sona W [DD]; Dota *Purification* [DC]; OW *Biotic Field* [OF] | common (9 %) |
| `def.shield` | Temporary extra health | LoL Lux W, Janna E [DD]; OW Zarya *Particle Barrier* [OF] | common (4 %) |
| `def.shield_regen` | Shield that comes back on a timer | LoL Rakan passive [DD]; LoL Blitzcrank passive on low health [DD] | rare |
| `def.damage_reduction` | Percent or flat reduction | OW Roadhog *Take a Breather* [OF]; Dota Bristleback from the rear [DC] | rare (1 %) |
| `def.lifesteal` | Healing from damage dealt | Dota Lone Druid *Spirit Link* [DC]; LoL Warwick R [DD] | rare (1 %) |
| `def.evasion` | Basic attacks miss the holder | LoL Jax E, Nilah W [DD]; Dota Arc Warden *Magnetic Field* (from outside) [DC] | rare |
| `def.block_instances` | Blocks N hits regardless of size | Dota Templar Assassin *Refraction* 3 to 6 instances [dhero:46]; Val Iso *Double Tap* blocks one hit [VA] | rare |
| `def.barrier` | Deployed or carried object with health that blocks projectiles, often directional | OW Reinhardt *Barrier Field*, Brigitte *Barrier Shield* [OF]; LoL Braum E frontal [lol:Braum]; Val Harbor *Cove* [VA] | rare in MOBAs, common in OW |
| `def.projectile_destroy` | Removes enemy projectiles in an area | LoL Yasuo W, Samira W [lol:Yasuo] [lol:Samira]; OW D.Va *Defense Matrix* [ow:D.Va] | rare |
| `def.reflect` | Sends effects back | OW Genji *Deflect* [ow:Genji]; Dota Lotus Orb [lp:Lotus_Orb]; LoL Mel W converts projectiles into homing bolts [lol:Mel] | rare |
| `def.absorb_convert` | Damage taken becomes another resource | OW Sigma *Kinetic Grasp* 60 % into overhealth [ow:Sigma]; Dota Abaddon *Borrowed Time* damage heals [dhero:102]; Dota Medusa *Mana Shield* [DC] | rare |
| `def.spell_shield` | Negates the next hostile Program | LoL Sivir E, Morgana E [DD]; Banshee's Veil 40 s [lol:Banshee's_Veil]; Linken's Sphere 14 s [lp:Linken's_Sphere] | rare |
| `def.parry` | Short window that negates and punishes | LoL Fiora W 0.75 s [lol:Fiora]; LoL Jax E [DD] | rare |
| `def.cleanse` | Removes crowd control and debuffs | LoL Gangplank W [DD]; Quicksilver Sash 90 s [lol:Quicksilver_Sash]; OW Kiriko *Protection Suzu* [ow:Kiriko]; Dota basic and strong dispel [lp:Dispel] | rare to common (3 %) |
| `def.cc_immune` | Crowd control has no effect for a while | LoL Olaf R [DD]; Dota Black King Bar 9/8/7 s [lp:Black_King_Bar]; Smite *Purification Beads* 2 s [smite2:Purification_Beads] | rare |
| `def.untargetable` | Cannot be selected by targeted Programs | LoL Fizz E, Vladimir W [DD]; LoL Xayah R [DD] | rare (1 %) |
| `def.invulnerable` | No damage taken, may still act | OW Kiriko *Suzu* 0.5 s [ow:Kiriko]; LoL Kayle R on an ally [DD]; OW Venture *Burrow* [OF] | rare |
| `def.stasis` | Invulnerable and untargetable, cannot act | Zhonya's Hourglass 2.5 s [lol:Zhonya's_Hourglass]; LoL Bard R on anyone hit [DD]; Smite *Time-lock Aegis* 2.25 s [smite2:Time-lock_Aegis] | rare |
| `def.health_floor` | Health cannot drop below a value | LoL Tryndamere R, Kindred R (also for enemies in the zone) [lol:Kindred]; Dota Dazzle *Shallow Grave* [dhero:50]; OW Baptiste *Immortality Field* 25 % floor [ow:Baptiste] | rare; found in LoL, Dota 2 and Overwatch |
| `def.delay_damage` | Damage and healing held back and settled later | Dota Oracle *False Promise* [dhero:111] | single case |
| `def.revive` | Return from death without the respawn timer | LoL Guardian Angel [lol:Guardian_Angel], Zilean R [lol:Zilean], Akshan passive [lol:Akshan]; Dota *Reincarnation* [dhero:42]; OW Mercy *Resurrect* [ow:Mercy]; Val Sage, Phoenix, Clove [val:Sage] [val:Phoenix] [val:Clove] | rare; found in LoL, Dota 2, Overwatch and Valorant (Smite 2, HoN and Diablo not checked for it) |
| `def.rewind` | Restore position and health from seconds ago | LoL Ekko R 4 s [lol:Ekko]; OW Tracer *Recall* 3 s [ow:Tracer]; Dota Weaver *Time Lapse* 5 s [dhero:63] | rare |
| `def.disjoint` | Movement makes in-flight projectiles miss | Dota blinks, some teleports, invisibility [lp:Disjoint]; Dota Phantom Assassin *Blur* [DC] | rare (a rule more than a block) |
| `def.share_damage` | Damage split or passed to other units | Dota Warlock *Fatal Bonds* [DC]; HoN Puppet Master *Voodoo Puppet* [hon:Puppet_Master] | rare |

### 3.8 Movement

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `mob.dash` | Fast move over a distance, can be interrupted | LoL Lucian E, Vayne Q [DD]; OW Sojourn *Power Slide* [OF]; Val Waylay *Lightspeed* [VA] | very common (10 %) |
| `mob.leap` | Jump, usually over units and walls | LoL Warwick R [DD]; OW Doomfist *Seismic Slam* [OF]; OW Hazard *Violent Leap* [OF] | common (6 %) |
| `mob.blink` | Instant reposition | Dota Anti-Mage and Queen of Pain *Blink* [DC]; LoL Ezreal E [DD]; Flash [lol:Summoner_spell] | common (3 %) |
| `mob.haste` | Temporary movement speed | LoL Sivir passive [DD]; LoL Sona E [DD]; Val Neon sprint +35 % [val:Neon] | common (9 %) |
| `mob.dash_to_unit` | Gap close onto an enemy or ally | LoL Talon Q, Xin Zhao E, Rakan E (ally) [DD] | common (est.) |
| `mob.teleport` | Long-range or delayed relocation, often to allied objects | LoL Twisted Fate R [DD]; Dota Nature's Prophet *Teleportation* [DC]; Val Omen *From the Shadows* [VA]; Val Chamber *Rendezvous* [VA] | rare (2 %) |
| `mob.grapple` | Pull self to a point or unit | OW Wrecking Ball *Grappling Claw* [OF]; LoL Thresh Q recast [DD]; LoL Nautilus Q into terrain [lol:Nautilus] | rare |
| `mob.return` | Back to a previous own position | LoL LeBlanc W [DD]; Val Waylay *Refract* [val:Waylay]; Dota Io *Relocate* returns after expiry [DC] | rare |
| `mob.terrain_pass` | Moves through walls or ignores collision | Dota Lina *Flame Cloak* [DC]; LoL K'Sante R knocks through walls [DD] | rare |
| `mob.carry_ally` | Moves an ally with or to the caster | LoL Kalista R [lol:Kalista]; OW Lifeweaver *Life Grip* [ow:Lifeweaver]; OW Jetpack Cat tows an ally [ow:Jetpack_Cat]; Dota Snapfire *Gobble Up* [DC] | rare |
| `mob.portal` | Two linked points anyone eligible can traverse | LoL Bard E (allies and enemies) [DD]; OW Symmetra *Teleporter* [ow:Symmetra]; LoL Ryze R [DD] | rare |
| `mob.vertical` | Flight or levitation (maps to "airborne, ignores ground effects" top-down) | Val Jett *Drift* [VA]; Smite Jing Wei flight after leaving the fountain [smite2:Jing_Wei]; Val Hush *Flow* [VA] | rare; limited relevance top-down |

### 3.9 Summons and world objects

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `wld.zone` | Persistent area that applies effects (includes auras anchored to a unit) | LoL Cassiopeia W [DD]; Dota Viper *Nethertoxin* [DC]; OW Soldier: 76 *Biotic Field* [OF]; Dota Omniknight *Degen Aura* [DC] | common (7 % plus 2 % auras) |
| `wld.pet` | Autonomous or commanded unit | LoL Annie R Tibbers [DD]; OW Ashe *B.O.B.* [OF]; Val Gekko *Thrash* controlled [VA] | common (3 %) |
| `wld.turret` | Stationary attacker | OW Torbjörn *Deploy Turret* [OF]; Dota Shadow Shaman *Urnaconda* serpent ward [DC]; Dota Clinkz *Burning Army* [DC] | rare (1 %) |
| `wld.clone` | Copy of a unit that fights | LoL Shaco R [DD]; Dota Phantom Lancer, Naga Siren illusions [DC]; Dota Dark Seer *Wall of Replica* copies enemies [DC] | rare |
| `wld.decoy` | Fake unit for deception | LoL Wukong W [DD]; Val Yoru *Fakeout* [val:Yoru]; LoL Fiddlesticks effigies [DD] | rare |
| `wld.trap` | Hidden or armed object triggered by contact | LoL Teemo R [DD]; Dota Techies *Proximity Mines* invisible even to True Sight [DC]; Val Cypher *Trapwire* [VA] | rare (1 to 2 %) |
| `wld.sensor` | Object that gives vision | Dota Observer Ward 1,600 vision, 360 s [lp:Observer_Ward]; Val Cypher *Spycam* [val:Cypher] | rare as ability, common as item |
| `wld.wall` | Blocks movement, sometimes projectiles | LoL Anivia W, Trundle E [DD]; Smite Ymir *Ice Wall* [smite2:Ymir]; Val Deadlock *Barrier Mesh* [VA]; Val Astra *Cosmic Divide* blocks bullets [val:Astra] | rare (1 %, est. higher) |
| `wld.enclosure` | Ring or arena that traps | Dota Clockwerk *Power Cogs* [dhero:51]; LoL Jarvan IV R [DD]; OW Mauga *Cage Fight* [OF]; Dota Mars *Arena of Blood* [DC] | rare |
| `wld.smoke` | Vision-blocking object | Val smokes in 40 % of agents by keyword [VA]; LoL Graves W reduces sight [DD] | rare in MOBAs, very common in Valorant |
| `wld.pickup` | Object on the ground the owner or team collects for an effect | Val Gekko globules give the charge back [val:Gekko]; LoL Xayah feathers, Gnar boulder [DD]; Val ultimate orbs [val:Orbs]; Val Iso orbs refresh the shield [val:Iso] | common (4 %) |
| `wld.anchor` | Own object used as origin or destination of other Programs | Dota Earth Spirit *Stone Remnant* [DC]; Val Veto *Crosscut* teleport target [VA]; LoL Zed W shadow [DD] | rare |
| `wld.destructible` | Any created object has health, and destroying it ends the effect (parameter) | OW Baptiste field device 150 HP [ow:Baptiste]; Val KAY/O knife 20 HP, Killjoy *Lockdown* 200 HP [val:KAY/O] [val:Killjoy] | common as parameter in OW and Valorant |
| `wld.convert_terrain` | Map features become units or projectiles | Dota Nature's Prophet *Nature's Call* turns trees into Treants [DC]; HoN Kinesis lifts trees or ground [hon:Kinesis] | single case |

### 3.10 Vision and stealth

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `vis.reveal_area` | Pulse or scan that shows enemies in an area | Val Sova *Recon Bolt* (line of sight) [VA]; LoL Lux E reveals its area [DD]; Dota *Scan* 900 radius, 8 s [lp:Scan] | common (4 % incl. targeted reveals) |
| `vis.reveal_target` | Marks one enemy as visible | OW Sombra *Hack* 8 s reveal [ow:Sombra]; Dota Bounty Hunter *Track* [DC]; LoL LeBlanc E true sight [DD] | rare |
| `vis.reveal_global` | Shows all enemies | OW Widowmaker *Infra-Sight* 15 s, team-wide [ow:Widowmaker]; LoL Twisted Fate R [DD]; Val Cypher *Neural Theft* [val:Cypher] | rare |
| `vis.stealth` | Invisible until revealed | LoL Twitch Q, Wukong W [DD]; HoN Valkyrie *Prism* global team stealth 18 s [hon:Valkyrie]; OW Sombra after *Translocator* 6.5 s [ow:Sombra] | rare (1 %, est. higher) |
| `vis.camouflage` | Hidden unless enemies are near, or depending on terrain | LoL Pyke W [DD]; LoL Akshan W near terrain or brush [lol:Akshan]; Dota Phantom Assassin *Blur* [DC] | rare |
| `vis.disguise` | Looks like another unit | LoL Neeko passive [DD] | single case |
| `vis.true_sight` | Detects stealth | Dota Sentry Ward 1,050 radius [ditem:43]; LoL Twisted Fate R [DD] | rare |
| `vis.remote_view` | Controllable or placed viewpoint | Val Cypher *Spycam*, Sova *Owl Drone* [VA] | rare |
| `vis.trail` | Leaves a visible track of the target | Val Fade *Haunt* 12 s trails [val:Fade]; Dota Grimstroke *Ink Trail* [DC] | rare |

### 3.11 Resources and cooldown manipulation

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `res.cost` | Mana, energy or nothing (parameter) | 556 of 692 LoL active spells show a generic resource cost, 92 "No Cost" [DD] | very common |
| `res.health_cost` | Pays with own health | LoL Dr. Mundo Q, Vladimir W [DD]; Dota Terrorblade *Demon Zeal* [DC] | rare (1 %) |
| `res.meter` | Secondary resource filled by actions, decaying, with thresholds or overheat | LoL Rengar ferocity, Rumble heat [DD]; Smite Bacchus drunk meter thresholds 30/60 % [smite2:Bacchus]; Smite Cu Chulainn rage [smite2:Cu_Chulainn]; Val Viper fuel, Neon battery [val:Viper] [val:Neon] | common (5 %) |
| `res.refund` | Resource back on hit or kill | LoL Ezreal W [DD]; LoL Kalista E mana on kill [lol:Kalista] | rare (2 %) |
| `res.burn` | Removes enemy resource | Dota Anti-Mage *Mana Break*, Nyx *Mana Burn* [DC] | rare |
| `res.stat_steal` | Takes stats from the target | LoL Mordekaiser R [DD]; Dota Slark *Essence Shift* [DC] | rare |
| `res.economy` | Affects gold or credits | Dota Doom *Devour* bonus gold [DC]; LoL Akshan passive 100 gold [lol:Akshan] | rare |
| `res.performance_charge` | Charge earned by dealing damage, healing, kills or objectives | OW ultimates: 5 points/s plus 1 point per damage or healing [ow:Ultimate_ability]; Val ultimate points from kills, deaths, orbs, plant/defuse [val:Abilities]; Val signatures recharging every 2 kills [val:Agents] | pervasive in OW and Valorant |
| `cd.reduce` | Cooldown shortened by events | LoL Ezreal Q 1.5 s on hit [lol:Ezreal]; LoL Miss Fortune W 2 s per new target [lol:Miss_Fortune]; OW Junker Queen *Carnage* per enemy hit [OF] | common (3 %) |
| `cd.reset_on_kill` | Full reset on kill or takedown | LoL Kalista E [lol:Kalista]; LoL Katarina passive [DD]; Val Jett *Blade Storm* refills on kills [VA] | rare |
| `cd.reset_all` | Resets all cooldowns | Dota Refresher Orb 180 s [ditem:110]; Dota Tinker *Rearm*, own abilities only [dhero:34]; Smite *Time-lock Aegis* restores 7.5 s of cooldowns [smite2:Time-lock_Aegis] | rare |
| `cd.enemy` | Slows or freezes enemy cooldowns | Dota Faceless Void *Time Dilation* [DC] | single case |
| `cd.ally` | Speeds up ally cooldowns | OW Kiriko *Kitsune Rush* [OF] | single case |

### 3.12 Triggers and conditions

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `trg.on_attack_hit` | On basic-attack hit | LoL Sivir passive, Kled W [DD]; Dota *Great Cleave* [DC] | common (6 %; keyword tagger finds on-hit text for 60 % of LoL champions) |
| `trg.every_nth` | On the Nth attack or hit | LoL Vayne W third hit [lol:Vayne]; Dota Slardar *Bash of the Deep* after 3 attacks [DC]; LoL Jhin fourth shot [DD] | rare to common |
| `trg.on_cast` | After the owner casts any Program | LoL Lucian, Ambessa passives [DD]; LoL Annie passive after 4 casts [DD]; D4 rune Yul: Offering when a cooldown skill is cast [d4:Runes] | rare (1 %) |
| `trg.on_program_hit` | When one of the owner's Programs hits | LoL Lillia passive [DD]; Dota Zeus *Static Field* [DC] | rare to common |
| `trg.on_kill` | On kill, takedown or last hit | LoL Talon Q refund [DD]; LoL Mordekaiser R keeps stats [DD]; D2 *Infinity* casts Chain Lightning on kill [d2:runewords] | common (3 %) |
| `trg.on_damage_taken` | When hit | Dota Techies *Reactive Tazer* punishes attackers [DC]; D2 *Last Wish* Fade when struck [d2:runewords] | rare |
| `trg.low_health` | Below a health threshold | LoL Blitzcrank passive [DD]; Dota Aeon Disk below 70 % [lp:Aeon_Disk]; Dota *Borrowed Time* below 400 HP [dhero:102] | rare |
| `trg.on_death` | When the owner dies | LoL Sion, Karthus passives [DD]; Val Clove casts smokes while dead [val:Clove]; Val Phoenix returns to the marker on lethal damage [VA] | rare |
| `trg.periodic` | On a fixed interval | LoL Rakan passive [DD]; OW Lifeweaver *Tree of Life* [OF]; Val Miks *M-pulse* pulses [VA] | common (3 %) |
| `trg.ally_event` | Ally heals or shields the owner, or an enemy gets immobilised | LoL Lucian passive [DD] | rare |
| `trg.enemy_cast` | Punishes an enemy for casting | Dota Pugna *Nether Ward* [DC]; Dota Silencer *Last Word* [DC] | rare |
| `trg.target_moves` | Punishes the target for moving | Dota Bloodseeker *Rupture* [DC]; D4 rune Bac gains Offering per 5 m the owner moves [d4:Runes] | rare |
| `trg.displaced_collision` | Displaced unit hits terrain or a unit | see `cc.wall_stun`, `cc.throw` | rare, rising |
| `trg.chance` | Random proc | D2 runeword procs [d2:runewords]; Dota Ogre Magi *Multicast* [dhero:84]; HoN Chronos *Rewind* chance to heal back damage [hon:Chronos]; D3 proc coefficient [d3:proc]; D4 Lucky Hit [d4:maxroll-stats] | rare in MOBAs, central in Diablo |
| `cnd.hp` | Own or target health threshold | LoL Olaf W missing-health shield [DD]; LoL Kayle E [DD] | common (est.) |
| `cnd.distance` | Behaviour depends on distance | LoL Talon Q melee vs leap [DD]; LoL Ashe R [lol:Ashe] | rare to common |
| `cnd.facing` | Relative angle or direction of movement | Dota Riki *Backstab*, Bristleback, Mars *Bulwark* [DC]; LoL Cassiopeia R stuns those facing her [DD]; Dota Medusa *Stone Gaze* [DC]; Val Reyna *Leer* [VA]; Smite Ra *Divine Light* [smite2:Ra]; LoL Vayne and Janna passives (moving toward) [DD] | common (3 %) |
| `cnd.time_in_state` | Effect after staying in a state for a time | LoL LeBlanc E 1.5 s [DD]; Dota Medusa 2 s of looking [DC]; Dota Viper *Nethertoxin* ramp [DC]; Dota Weaver *Threads of Fate* 1.5 s within 700 [dhero:63] | common (3 %) |
| `cnd.target_status` | Target has a given effect | LoL Brand R slows ablaze targets [DD]; OW Anran amplifies burning [OF] | rare to common (2 %) |
| `cnd.position` | Caster or target inside or outside an area | LoL Volibear E shields if he is inside the blast [DD]; Dota Arc Warden field blocks attacks from outside [DC] | rare |
| `cnd.edge` | Edge versus centre of an area | LoL Lillia Q, Zaahen E [DD]; LoL Xerath W centre bonus [DD] | rare |
| `cnd.line_of_sight` | Unobstructed ray between two points | Val Sova *Recon Bolt* reveals in line of sight [VA]; OW Zenyatta orb drops 1.5 s after sight is lost [ow:Zenyatta] | pervasive in shooters, implicit in MOBAs |
| `cnd.isolation` | Target has no allies nearby | LoL Kha'Zix Q [DD] | single case |
| `cnd.match_time` | Depends on match clock | LoL Unleashed Teleport after 10:00 [lol:Teleport]; Dota Night Stalker *Void* at night [DC] | rare |
| `cnd.terrain_type` | Depends on map surface | Dota Meepo *Geomancy* (tree, dirt, water) [dhero:82]; LoL Akshan W near terrain [lol:Akshan]; LoL Ivern W bonus in brush [DD] | rare |
| `cnd.recent_damage` | Uses damage taken in a time window | LoL Rengar W heals a share of damage taken in the last seconds [DD]; LoL Ekko R [lol:Ekko] | rare |

### 3.13 Stacks and marks

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `stk.stack` | Stacks or marks on a target or the owner, with threshold, consume and decay options | LoL Vayne W [lol:Vayne]; LoL Kalista E [lol:Kalista]; LoL Twitch E [DD]; LoL Ezreal W [DD]; OW Illari *Captive Sun* [OF] | common (6 % after merging marks, stacks and consumption) |
| `stk.permanent` | Grows for the whole match | LoL Nasus Q [DD]; Dota Pudge *Flesh Heap* [DC]; LoL Kindred hunts [lol:Kindred] | rare |
| `stk.threshold_state` | Meter thresholds unlock states | Smite Bacchus 30 % and 60 % [smite2:Bacchus]; Smite Zeus charges [smite2:Zeus] | rare |
| `stk.charge_finisher` | Generator skills store charges, a finisher releases them | D2 Assassin *Tiger Strike*, *Claws of Thunder* [d2:assassin-martialarts] | single case (system) |

### 3.14 Terrain

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `ter.wall` | Temporary impassable terrain | LoL Trundle E [DD]; LoL Taliyah R [DD]; Smite Ymir *Ice Wall* 2.5 to 4.5 s [smite2:Ymir] | rare |
| `ter.enclosure` | Closed ring | see `wld.enclosure` | rare |
| `ter.destroy` | Removes terrain | Smite Ymir recast destroys own wall [smite2:Ymir]; Dota Batrider *Firefly* destroys trees [DC] | rare |
| `ter.create_brush` | Creates stealth terrain | LoL Ivern W [DD] | single case |
| `ter.ride` | Movement along created terrain | LoL Taliyah R surfs her wall [DD] | single case |
| `ter.platform` | Raised walkable terrain | OW Lifeweaver *Petal Platform* [ow:Lifeweaver] | single case, limited top-down use |

### 3.15 Transformation and kit changes

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `frm.kit_swap` | State that swaps the set of available abilities | LoL Nidalee R, Jayce R, Elise [DD]; Smite Merlin three stances [smite2:Merlin]; Dota Kez *Switch Discipline* [dhero:145]; D2 Druid forms [d2:druid-shapeshifting] | common (3 %) |
| `frm.empower` | Temporary state that upgrades other abilities | LoL Yunara R, K'Sante R [DD]; Smite Cu Chulainn berserk [smite2:Cu_Chulainn]; OW Doctrine *Infuse* [ow:Doctrine] | common (3 %) |
| `frm.evolve` | Abilities upgrade at stat or progress thresholds | LoL Kai'Sa at 100 bonus AD / 100 AP / 100 % bonus attack speed [lol:Kai'Sa]; LoL Kha'Zix evolutions [DD] | rare |
| `frm.copy` | Uses an enemy's ability or kit | Dota Rubick *Spell Steal* [dhero:86]; LoL Sylas R [lol:Sylas]; OW Echo *Duplicate* [ow:Echo]; LoL Viego [lol:Viego]; Dota Morphling *Morph* [dhero:10]; HoN Kinesis *Thoughtsteal* [hon:Kinesis] | rare |
| `frm.combine` | Abilities assembled from components at run time | Dota Invoker 3 orbs → 10 spells [dhero:74]; LoL Hwei 9 spells [lol:Hwei]; D4 Season 9 Horadric Spells [d4:horadric] | rare, highly relevant to Cyberlane |
| `frm.stat_shift` | Moves stats between pools | Dota Morphling *Attribute Shift* [dhero:10] | single case |

### 3.16 Miscellaneous

| ID | Definition | Examples | Frequency |
|---|---|---|---|
| `msc.control_summon` | Direct control of a summon or object | Val Gekko *Thrash*, Sova *Owl Drone*, Skye *Trailblazer* [VA]; Dota Visage familiars [DC] | rare |
| `msc.steer_projectile` | Projectile steered after launch | Val Skye *Guiding Light*, Fade *Prowler*, Hush *Suspension* [VA] | rare |
| `msc.attach` | Owner rides inside or on another unit | LoL Yuumi W [DD]; Dota Lifestealer *Infest* [DC] | rare |
| `msc.isolate` | Separate dimension or duel arena | LoL Mordekaiser R [DD]; Val Iso *Kill Contract* 13 s duel [val:Iso]; Val Yoru *Dimensional Drift* [val:Yoru]; Dota Legion Commander *Duel* [DC] | rare |
| `msc.neutral_interaction` | Consumes, converts or controls neutral or enemy creeps | Dota Chen *Holy Persuasion*, Doom *Devour* gains creep abilities [DC]; LoL Ivern frees camps (m) | rare; new relevance through Cyberlane's jungle |
| `msc.objective` | Interacts with mode objectives | Val Gekko *Wingman* plants and defuses [VA]; Val Hush picks up the Spike from range [VA] | rare |
| `msc.self_restriction` | Drawback on the caster | LoL Xerath Q slows himself while charging [DD]; LoL Blitzcrank cannot move while the hand flies [lol:Blitzcrank]; LoL Briar W forces her to chase [DD] | common as a discount lever |
| `msc.spread` | Effect passes to allies by touch | LoL Nilah W [DD] | single case |
| `msc.random` | Randomised outcome | Smite Merlin *Aspect of Pandemonium* random stance [smite2:Merlin]; Dota Ringmaster random items [dhero:131]; Dota Pangolier reduces enemy random effects [DC] | rare |
| `msc.rhythm` | Input timing on a beat | Dota Largo songs [dhero:155] | single case, not transferable to scripts |

---

## 4. Comparison with the spec

### 4.1 Where the spec is strong

The spec's lists in sections 17 to 38 cover the high-frequency part of the vocabulary almost completely: all activation
types except casting while disabled and cast-time mode selection; all frequent delivery shapes (point, line, cone, circle,
ring, rectangle, arc, beam, chain, trail, caster- and target-centred, expanding, persistent); projectiles with pierce,
bounce, return, split, delay and child effects; damage with percent-health, execute and time or distance scaling; 17 CC
types; a broad defensive list including spell shields, reflect, redirect, conversion and stored damage; mobility including
portals and return to a previous position; summons, zones, terrain, fog, stealth and Sensors. Every Tier 1 block has a
spec home.

### 4.2 Gaps: mechanics the spec cannot express

Ordered by importance for Cyberlane. "Importance" combines frequency in the games, how often a counterplay depends on it,
and how expensive it is to retrofit.

| # | Missing mechanic | Examples | Why it matters for Cyberlane | Suggested addition |
|---|---|---|---|---|
| 1 | **Death-related defences:** health floor, revive, rewind of state | LoL Tryndamere R, Kindred R, Zilean R, Guardian Angel, Ekko R; Dota *Shallow Grave*, *Reincarnation*, *Time Lapse*; OW Baptiste field, Mercy, Tracer; Val Sage, Phoenix, Clove | Found in LoL, Dota 2, Overwatch and Valorant, in each game in several forms (Smite 2, HoN and Diablo not checked for it). Spec section 26 has invulnerability and stasis but no health floor; section 12 knows only the timed respawn; section 28 restores position without health. Revive also interacts with kill rewards and death triggers (section 12 rules) | `def.health_floor`, `def.revive` (self on lethal damage, ally after death), `def.rewind` (snapshot of position, health, resources at t − Δ). Define how death rewards and owner-death triggers behave when a revive fires |
| 2 | **Break** (passives suppressed) | Dota Silver Edge, *Viper Strike*, Hoodwink *Sharpshooter* [lp:Break] | Section 15 makes Daemons as expressive as actives. Without a counter class, passive-heavy builds have no answer except raw damage. Dota added Break for this reason | `cc.break(duration, scope)`: suspends `act.passive` and `act.timed` Programs of the target; priced on the value of what it suspends |
| 3 | **Facing and line of sight as conditions** | Dota *Backstab*, Bristleback, *Bulwark*, *Stone Gaze*; LoL Cassiopeia R; Smite Ra; Val flashes and *Leer*; OW frontal barriers; Val *Recon Bolt* | Section 19 has distance and "terrain/location" but no relative angle and no ray test. Top-down Operatives need a defined facing (movement direction or aim direction) for this to work | `cnd.facing(angle, reference: aim or movement)`, `cnd.line_of_sight(blockers: terrain, walls, smoke)` |
| 4 | **Collision effects of forced movement** | LoL Vayne E, Poppy E, Lee Sin R, Urgot E; OW Domina; Val Hush; Dota *Toss*, *Walrus Kick*; HoN *Chuck* | Section 27 has knockback, pull and forced movement; section 18 has "projectile collision" only. Wall-stuns are a cheap, high-skill way to make CC conditional, which helps pricing | `trg.displaced_collision(with: terrain, unit)` and the option to treat a displaced unit as a projectile with its own child effects |
| 5 | **Neutral camps** as target class and camp interactions | Dota Chen, Doom *Devour*, Nature's Prophet; LoL Ivern (m), LoL's *Smite* summoner spell (m), Nunu Q and Cho'Gath R on monsters (m) | Section 38's target classes predate the jungle decision of 2026-11-15. Camp buffs create conditions ("has camp buff") and stealing interactions | Target class `neutral`; condition "has camp buff X"; damage multipliers vs neutrals; rules for converting or controlling neutrals |
| 6 | Secondary meters | LoL Rumble heat (overheat penalty), Rengar ferocity; Smite Bacchus, Cu Chulainn; Val Viper fuel, Neon battery | Common (5 %). Section 30 has Bandwidth and Energy as pools that regenerate; meters that fill by actions, decay, and unlock thresholds are a different shape | `res.meter(fill events, decay, thresholds, overheat)` |
| 7 | Pickups | Val Gekko globules, ultimate orbs, Iso orbs; LoL Xayah, Gnar | 4 % of the sample. Zones "trigger when entered" come close, but ownership, team filters and charge return are missing | `wld.pickup(owner/team filter, effect on pickup, lifetime)` |
| 8 | Kit-swap state | LoL Nidalee, Jayce, Elise, Gnar; Smite Merlin; Dota Kez; D2 Druid | Section 16 has "state transitions", but no rule that a state gates which Programs are castable | `frm.kit_swap`: named owner states with Program sets per state; price as the union with a discount for exclusivity |
| 9 | Hex and banish as named classes | Dota *Hex*, *Disruption*, *Astral Imprisonment*; LoL Lulu W, Mordekaiser R; Smite banish and polymorph | Composable from silence + disarm + slow (hex) and stasis-on-enemy (banish), but the spec's stasis reads as self-only | Allow `def.stasis` on enemies (banish) and a hex preset |
| 10 | Copying enemy abilities | Dota Rubick, Morphling; LoL Sylas, Viego; OW Echo; HoN Kinesis | Section 40 forbids rewriting enemy Programs; copying is not addressed. A copied Program's price is unknown at purchase time | Decide explicitly; if allowed, price copy as a fixed budget cap on the copied Program |
| 11 | Projectile-modifying zones, steerable projectiles, teleport to own projectile | OW *Amplification Matrix*; Dota *Distortion Field*; Val Skye, Fade, Hush; Dota Puck *Ethereal Jaunt*; LoL Lissandra E | Not expressible as listed; child effects cover parts | Zone filter "projectiles passing through: modify"; projectile option "steerable"; mobility target "own projectile" |
| 12 | Isolation / separate dimension | LoL Mordekaiser R; Val Iso, Yoru | Section 35 can enclose; a separate plane where outsiders cannot interact is different | `msc.isolate(participants, duration)` |
| 13 | Randomness and proc coefficients | Diablo procs, Lucky Hit; Dota *Multicast*; HoN *Rewind* | The deterministic seeded core allows random procs, but section 7 only rules out randomness in prices. Without a per-Program proc coefficient, multi-hit Programs multiply on-hit Daemons | Policy: prefer deterministic "every N" triggers; if procs exist, give every Program a proc coefficient |
| 14 | Mode selection at cast time; cast while disabled | Val Miks, Astra; LoL Hwei; LoL Tryndamere R | Missing from section 17 | `act.mode_select`, `act.while_disabled` (price high) |
| 15 | Directional barrier objects | OW Reinhardt, Brigitte; LoL Braum E | Section 26 has projectile blocking, section 34 walls; a carried directional shield with health sits between | `def.barrier(arc, health, carried or placed)` |
| 16 | Edge/centre sub-regions | LoL Lillia Q, Zaahen E, Xerath W | Section 21 has ring and circle, not "different effect in the core" | `cnd.edge` / falloff profile per area |
| 17 | Enemy-behaviour triggers | Dota *Rupture* (target moves), *Nether Ward* and *Last Word* (enemy casts) | Section 18's movement and cast triggers read as owner events | Triggers scoped to the affected unit |
| 18 | Forced attacks on allies | HoN *Puppet Show*; Dota *Winter's Curse* | Conflicts with "no friendly fire" (section 20) | Probably exclude; record the decision |
| 19 | Performance-charged costs | OW and Val ultimates | Credits already price capability; a second, performance-based cost channel is a design choice | Optional cost type `res.performance_charge` |

### 4.3 Spec entries that rarely occur in the games

These can wait. Some are cheap parameters and cost little to implement anyway.

| Spec entry (section) | What the survey found | Priority |
|---|---|---|
| Decelerating projectile (22) | No clear case found in the data lookups (Ahri Q slows at the turn (m)) | low |
| Accelerating projectile (22) | Ashe R 1,500 → 2,100 [lol:Ashe], Jinx R gains damage as it travels [DD] | low, cheap parameter |
| Delayed projectile (22) | Delays sit on areas far more often than on projectiles | low |
| Arc geometry (21) | Diana Q [DD] | low |
| Ring and expanding geometries (21) | Veigar E, Lillia Q, Kinetic Field; Ravage, Gorgon's Grasp | low to medium |
| Damage-type triggers: Kinetic/Tech/Override dealt (18) | No case found; the closest is Kayn's form choice (m) | low |
| Shield breaks (18) | Rare (Ivern E, Sion W (m)) | low |
| Summon killed (18) | Shaco R explodes on death [DD], Yoru *Fakeout* flashes when destroyed [val:Yoru] | low |
| Owner respawns (18) | Smite Jing Wei flight on leaving the fountain [smite2:Jing_Wei] | low |
| Leaving an area (18) | Rare; mostly arena edges | low |
| Movement begins/stops (18) | Owner-side rare; the target-side version (Rupture) is the interesting one | low |
| Current match time (19) | Unleashed Teleport at 10:00 [lol:Teleport] | low |
| Base stats as a condition (19) | Not visible in games; an implementation concern of section 24 | low |
| Scaling from resources (23) | Blitzcrank passive shield from mana [DD], Medusa *Mana Shield* [DC] | low |
| Conversion of damage into a resource, damage sharing, redirect (26) | Each rare (Zarya, Medusa, Sigma; *Fatal Bonds*; *Voodoo Puppet*) | low to medium |
| Fire-rate slow, sleep, charm, taunt, suppression (27) | Each rare | medium (cheap once CC exists) |
| Nearsight (27, 36) | Rare in MOBAs, common in Valorant | medium (fog makes it strong) |
| Movement to Sensors (28) | Rare (ward hopping (m)) | low |
| Carry allies, create terrain while moving, portals (28) | Each rare | low |
| Decoy, mine (33) | Rare | low |
| Destroy temporary terrain (35) | Ymir recast, Batrider *Firefly* trees | low |
| Camouflage, hidden summons (36) | Rare | low |
| Timed automatic activation (17) | Rakan passive, D3 *Belt of the Trove* | low |

### 4.4 Priority tiers

**Tier 1, 31 blocks.** Chosen for coverage, with two adjustments: stacks and marks (Vayne W, Kalista E)
are one merged block, and targeted delivery is in because its price premium is a core design question.

| Axis | Blocks | Spec home |
|---|---|---|
| Activation | `act.active` (implicit), `act.passive`, `act.recast`, `act.charges` | 17 |
| Delivery | `del.target_enemy`, `del.target_ally`, `del.line`, `del.line_area`, `del.cone`, `del.circle` (incl. lob), `del.nova`, `del.attack`, `del.delay` | 20, 21, 22, 25 |
| Hit rule | `hit.pierce` (with `hit.first` as default) | 22 |
| Trigger | `trg.on_attack_hit` | 18, 25 |
| Damage | `dmg.direct` (flat, stat, percent-health, true and distance as parameters), `dmg.dot` | 23 |
| Crowd control | `cc.slow`, `cc.stun`, `cc.root`, `cc.knockback`, `cc.airborne` | 27 |
| Defence | `def.heal`, `def.shield` | 26 |
| Status | `st.buff`, `st.debuff` | 27 |
| Movement | `mob.dash`, `mob.blink`, `mob.leap`, `mob.haste` | 28 |
| World | `wld.zone` (incl. auras) | 34 |
| Stacks | `stk.stack` (apply, threshold, consume, decay) | 31 |

Coverage of the 156 sampled abilities: **32 % fully** (95 % interval 25 to 40 %), **71 % with at most one block missing**
(64 to 78 %). By game: LoL 30 %, Dota 2 35 %, Overwatch 46 %, Valorant 16 % fully. Valorant is low because its kits lean on
smokes, reveals, pickups and fuel meters. The blocks most often missing at Tier 1 are pickups, reveals, facing conditions,
cooldown reduction, toggles, channels, kill triggers, kit swaps and cleanses.

**Tier 2, 42 blocks.**

| Axis | Blocks |
|---|---|
| Activation | `act.toggle`, `act.channel`, `act.charge_up` |
| Delivery and hit | `del.global`, `del.vector`, `del.chain`, `del.beam`, `hit.multi` |
| Triggers | `trg.periodic`, `trg.every_nth`, `trg.on_kill`, `trg.on_cast` |
| Conditions | `cnd.facing`, `cnd.time_in_state`, `cnd.target_status`, `cnd.hp`, `cnd.distance` |
| Crowd control and damage | `cc.silence`, `cc.nearsight`, `cc.pull`, `cc.throw` (with `trg.displaced_collision`), `st.vulnerable`, `dmg.execute` |
| Defence | `def.cleanse`, `def.untargetable`, `def.barrier`, `def.damage_reduction`, `def.lifesteal` |
| Movement | `mob.terrain_pass`, `mob.teleport` |
| World | `wld.pet`, `wld.turret`, `wld.pickup`, `wld.smoke`, `wld.anchor`, `wld.trap`, `wld.wall` |
| Vision | `vis.reveal` (area and target), `vis.stealth` |
| Cooldowns and transformation | `cd.reduce`, `frm.kit_swap`, `frm.empower` |

Tiers 1 and 2 together, 73 blocks: **74 % fully** (67 to 81 %), **95 % with at most one missing** (91 to 98 %). By game:
LoL 70 %, Dota 2 70 %, Overwatch 89 %, Valorant 72 % fully.

**Tier 3, everything else.** In the sample: suppression, decoys, evasion, position conditions, ring geometry, disarm,
fire-rate slow, heal reduction, sensors, projectile interaction, mutate, return, self-restriction, low-health and
damage-taken triggers, tether, spread, ally events, stick, banish, stat steal, charm, taunt, combine, delayed damage,
sharing, disjoint, randomness, terrain conversion, invulnerability, summon control, economy, copy, return to position,
rewind, enclosure, grapple, vertical movement, bounce, instance blocking, kill resets. Outside the sample: revive, health
floor, stasis, spell shield, reflect, projectile destruction, absorb-and-convert, cc immunity, break, polymorph, fear,
sleep, time stop, portals, clones, camouflage, disguise, true sight, remote view, trails, meters, burn, performance charge,
global reset, enemy and ally cooldown changes, isolation, steering, attach, neutral interactions, cast-time mode selection,
cast while disabled. Tier 3 is the remaining quarter of abilities, and it contains most of what players remember as
"signature" abilities.

Two remarks on using the tiers:

- Tier order is not price order. Several Tier 3 blocks (revive, stasis, global hits-all) are the most expensive in
  section 7, and several Tier 1 blocks are cheap.
- Cyberlane's 4v4 format lowers the expected number of enemies inside an area compared with 5v5, so area CC is worth
  somewhat less per cast and single-target CC relatively more (an estimate without measurement).

---

## 5. Evadability under perfect scripting

### 5.1 Reaction model

A perfect script reacts as soon as it learns of a threat. The news reaches it after a server tick and a network delay, and
its answer needs the same way back. With Cyberlane's 30 Hz tick:

- effective reaction time t_r ≈ up to one tick until the event is sent + one-way latency to the client + the script's next
  update + one-way latency back + up to one tick until the move is applied;
- with 30 to 60 ms one-way latency this gives roughly **0.1 to 0.3 s**; the examples below use 0.2 s and show 0.1 and 0.3 s
  for sensitivity.

Players with low ping therefore dodge more. Fog adds a second limit: the spec forbids sending unseen projectiles
(section 45), so a projectile becomes visible only when it enters the target team's vision.

**Skillshot line.** Let r be the target's body radius, w the projectile width, v_m the target's movement speed, v_p the
projectile speed, t_c the visible cast time, d the distance at cast. The target must move ℓ = r + w/2 sideways (worst case:
centred on the path). It escapes by walking only if

    t_c + (d − r) / v_p − t_r ≥ ℓ / v_m

so the **undodgeable distance** is d* = v_p · (ℓ / v_m + t_r − t_c) + r. Inside d* a skillshot is as reliable as a
targeted ability. With fog, d is replaced by min(d, distance at which the projectile becomes visible).

**Ground circle with delay.** With total warning δ (cast time plus delay) and radius R, a target at the centre escapes if
δ − t_r ≥ (R + r) / v_m. The largest radius a centred target can still leave is R_max = v_m · (δ − t_r) − r.

### 5.2 Worked examples

Assumptions: body radius 65 units and movement speed 335 units/s, roughly League of Legends values (m). Projectile numbers
are verified; Pudge and Mirana are evaluated in the same League-like units to compare shapes; Dota's real body sizes differ.
Cast times for Pudge (0.3 s) and Mirana (0.5 s) are from memory (m).

| Ability (source) | Speed | Width | Cast | Range | d* at t_r 0.1 s | d* at 0.2 s | d* at 0.3 s |
|---|---|---|---|---|---|---|---|
| Ezreal Q [lol:Ezreal] | 2,000 | 120 | 0.25 | 1,200 | 511 (43 %) | 711 (59 %) | 911 (76 %) |
| Blitzcrank Q [lol:Blitzcrank] | 1,800 | 140 | 0.25 | ~1,115 | 520 (47 %) | 700 (63 %) | 880 (79 %) |
| Morgana Q [lol:Morgana] | 1,200 | 140 | 0.25 | 1,300 | 369 (28 %) | 489 (38 %) | 609 (47 %) |
| Nautilus Q [lol:Nautilus] | 2,000 | 180 | 0.25 | 1,122 | 690 (62 %) | 890 (79 %) | 1,090 (97 %) |
| Pudge *Meat Hook* [dhero:14] | 1,600 | 100 | 0.3 (m) | 1,300 | 294 (23 %) | 454 (35 %) | 614 (47 %) |
| Mirana *Sacred Arrow* [dhero:9] | 900 | 115 | 0.5 (m) | 3,000 | 34 (1 %) | 124 (4 %) | 214 (7 %) |
| Ashe R [lol:Ashe] | 1,500 → 2,100 | 260 | 0.25 | global | 713 to 972 | 863 to 1,182 | 1,013 to 1,392 |

Percentages are the share of the range inside which a perfect script cannot walk out. Readings:

- Morgana's long root is paid with a slow missile: a script escapes it beyond about 490 units, more than half its range.
- Nautilus's wide fast hook is almost targeted under scripting: at 0.3 s latency only the last 3 % of its range is dodgeable.
- Mirana's arrow is dodgeable at any distance by anyone who sees it. Its reward (stun up to 5 s at 1,500 units) only pays
  against targets that do not see it coming, which in Cyberlane means targets without vision of the arrow.
- Ashe R from fog: if the arrow becomes visible at a sight radius of about 1,350 units (m), it arrives 0.61 to 0.71 s later,
  while the target needs 0.78 s (0.58 s to move plus 0.2 s latency). Vision radius becomes a dodge parameter.

Largest circle radius a centred target can leave (R_max, same assumptions):

| Total warning δ | 0.25 s | 0.5 s | 0.75 s | 1.0 s | 1.5 s | 2.0 s |
|---|---|---|---|---|---|---|
| t_r 0.1 s | 0 | 69 | 153 | 236 | 404 | 572 |
| t_r 0.2 s | 0 | 36 | 119 | 203 | 370 | 538 |
| t_r 0.3 s | 0 | 2 | 86 | 169 | 337 | 504 |

A circle with less than about half a second of total warning is undodgeable from its centre, whatever its size.

### 5.3 Delivery types by evadability

| Delivery | Can a perfect script escape? | How | Parameters that decide it |
|---|---|---|---|
| Targeted, instant | No, once the cast resolves | Only before: stay out of cast range, deny vision before the cast, have untargetability or a spell shield active at resolution, interrupt the cast time | cast range, cast time, target's mobility, vision |
| Targeted homing projectile | Only with blink, teleport or untargetability during the flight, if the rules allow disjoint | Disjoint, timed stasis, spell shield | projectile speed (flight time is the defensive window), disjoint rule |
| Line skillshot | Yes beyond d*, no inside | Sidestep | speed, width, cast time, range, target speed and size, vision radius, t_r |
| Instant line area or cone | Only during the windup | Leave during windup | windup, length, width, angle |
| Beam or hitscan | No | Break line of sight, leave range | range, line of sight |
| Ground circle with delay | Yes if δ − t_r ≥ (R + r) / v_m | Walk out | delay, radius, telegraph visibility |
| Caster-centred nova | During windup, or by keeping distance | Positioning | windup, radius, caster mobility |
| Anchor-centred area (Orianna R) | Mostly by positioning away from the visible anchor | Keep distance | anchor visibility, windup, radius |
| Chain | By spacing | Stay further than the hop range from allies | hop range, hop count |
| Global hits-all | No | Only invulnerability, spell shield, stasis, or interrupting the channel | channel time, damage, vision requirement |
| Global skillshot | As a line skillshot; warning begins at the vision edge | Sidestep | speed, width, vision radius |
| Tether | By distance, or by disabling the caster | Run, interrupt | leash range, time until it triggers |
| Persistent zone | Always, by not entering; its value is area denial | Avoid | size, duration |
| Hidden trap | No while unseen; fully once revealed | True sight, reveal | stealth, arming time, detection radius |
| Summon or pet | Outrun or kill it | Kite | summon speed, health |
| Wall or enclosure | Only during the formation time | Step out | formation time |

### 5.4 Parameters the games use as balance levers

| Lever | Examples |
|---|---|
| Projectile speed | Morgana Q 1,200 with a 2 to 3 s root versus Ezreal Q 2,000 with damage only [lol:Morgana] [lol:Ezreal]; Dota *Sacred Arrow* 900 [dhero:9] |
| Width | Nautilus Q 180 [lol:Nautilus]; Ashe R 260 [lol:Ashe] |
| Cast time and charging | Caitlyn Q revs up for 1 s [DD]; Xerath Q range grows while he slows himself [DD]; Hoodwink *Sharpshooter* charges up [DC] |
| Self-restriction during the cast | Blitzcrank cannot move or attack while the hand flies [lol:Blitzcrank]; Fiora cannot act during the parry [lol:Fiora] |
| Delay and windup | Val Killjoy *Lockdown* 13 s windup, Vyse *Steel Garden* 4.4 s, KAY/O *ZERO/point* 1 s [val:Killjoy] [val:Vyse] [val:KAY/O]; Dota *Kinetic Field* and *Arena of Blood* form after a short time [DC] |
| Reward scales with distance | Ashe R stun 1 to 3.5 s; Mirana up to 5 s at 1,500 units; HoN *Javelin of Light* 0.5 to 5 s [lol:Ashe] [dhero:9] [hon:Valkyrie] |
| Cooldown | Blitzcrank Q 20 → 16 s versus Morgana Q 10 s for similar CC [lol:Blitzcrank] [lol:Morgana] |
| Disjoint rules | Dota lets blinks, some teleports and invisibility dodge projectiles, but marks some (Lich *Chain Frost*, Gyrocopter missile) as undodgeable [lp:Disjoint] |
| Damage lockout on escapes | Dota Blink Dagger is unusable for 3 s after hero damage [lp:Blink_Dagger] |
| Escalating cooldowns or durations | Black King Bar 9/8/7 s per use [lp:Black_King_Bar]; Aeon Disk 105/125/145/165 s [lp:Aeon_Disk] |
| Vision | Projectiles and telegraphs are information; fog decides when warning starts (sections 36 and 45 of the spec) |
| Aim assistance priced as a resource | OW Soldier: 76 *Tactical Visor* (auto-aim for 6 s) costs 2,750 ultimate points [ow:Soldier:_76]; in Cyberlane scripts aim perfectly for free, so aim help has no value as a block |

### 5.5 Defensive reactions under perfect timing

| Reaction | What perfect timing achieves | How games limit it |
|---|---|---|
| Stasis (Zhonya's 2.5 s, 120 s, 3,250 gold [lol:Zhonya's_Hourglass]; Smite *Time-lock Aegis* 2.25 s, 140 s [smite2:Time-lock_Aegis]) | Negates any single burst or projectile whose warning exceeds t_r; waits out short zones | Long cooldown; cannot act; position fixed, so enemies set up on the exit; the Stopwatch (a one-time stasis) was removed in V14.1 [lol:Stopwatch] |
| Untargetable dash (Fizz E 12 s, Vladimir W 22 s with a health cost [DD]) | Dodges targeted projectiles and the moment of an area hit | Short duration; cooldown; health cost; areas still hit afterwards |
| Spell shield (Sivir E, Morgana E 21 s [DD]; Banshee's Veil 40 s, restarting on champion damage [lol:Banshee's_Veil]; Linken's Sphere 14 s, targeted only [lp:Linken's_Sphere]) | Timed shields negate the most valuable Program; passive ones negate the first | Passive versions pop on the cheapest targeted Program; single instance; cooldown reset when damaged |
| Cleanse (Cleanse 240 s [lol:Summoner_spell]; Quicksilver Sash 90 s, cannot remove Airborne or stasis [lol:Quicksilver_Sash]; Smite *Purification Beads* 2 s immunity, 150 s [smite2:Purification_Beads]) | Any cleansable CC lasts only t_r | Long cooldowns; uncleansable classes (Airborne in LoL); basic versus strong dispel tiers in Dota [lp:Dispel] |
| Debuff immunity (Black King Bar 9/8/7 s, 95 s, 4,050 gold [lp:Black_King_Bar]) | Pre-emptive immunity through a fight | Duration shrinks per use; 55 % of Dota abilities with cooldowns of 60 s or more pierce debuff immunity, against 23 % of shorter ones (37 of 67 versus 72 of 310 with a known flag [DC]) |
| Brief invulnerability (OW Kiriko *Suzu* 0.5 s, 14 s [ow:Kiriko]; Tracer *Recall* 0.9 s [ow:Tracer]) | Negates a large hit if timed | Very short window; *Suzu* is thrown, so its travel time is part of the reaction |
| Parry and reflect (Fiora W 0.75 s, 24 → 16 s [lol:Fiora]; Genji *Deflect* up to 1.5 s, 8 s [ow:Genji]; Lotus Orb 5 s, 15 s [lp:Lotus_Orb]; Mel W [lol:Mel]) | Turns the attacker's effect against them; Fiora stuns if she parried an immobilising effect | Short window; cannot act; exceptions (Ignite, Exhaust, turrets); Lotus Orb still lets the holder take the spell |
| Automatic triggers (Aeon Disk below 70 % HP, 2.5 s of zero damage taken and dealt [lp:Aeon_Disk]; Guardian Angel 300 s [lol:Guardian_Angel]; *Borrowed Time* below 400 HP [dhero:102]) | Already perfect without a script | Escalating cooldowns; thresholds; high item cost |
| Blink (Flash 300 s [lol:Summoner_spell]; Blink Dagger 15 s, 2,250 gold [lp:Blink_Dagger]) | Leaves any skillshot path and walls at will | Longest cooldown among LoL summoner spells; Blink Dagger's damage lockout prevents it as a reactive escape |
| Disjoint (Dota) | Blink, teleport or invisibility drops in-flight projectiles | Per-projectile undodgeable flags [lp:Disjoint] |

### 5.6 Consequences for Cyberlane pricing

1. **Price hostile effects by warning time.** Define W as the time between the first observable sign (cast start, visible
   projectile, visible telegraph) and the effect. W ≤ t_r means the effect behaves as targeted and must be priced as such.
   For line skillshots, price the share of range inside d*, computed with a fixed reference t_r so prices do not depend on
   a player's ping.
2. **Instant effects bypass reactive defences.** If instant targeted hard CC exists, cleanse is its only answer. Either
   keep instant hard CC very expensive, or give all hard CC a minimum windup so that timed defences have something to react
   to.
3. **Passive blockers versus timed blockers.** A first-instance blocker (Linken's, Banshee's) is popped by the cheapest
   targeted Program every time in scripted play; it is worth about that cheapest Program. A timed blocker under script
   control waits for the most valuable one; it is worth about that Program. The first should be cheap, the second
   expensive.
4. **Lockout levers.** Damage lockout (Blink Dagger), escalating cooldowns (Black King Bar, Aeon Disk), windups on the
   defence itself (Fiora), partial negation, and uncleansable CC classes are the tools the games use to
   keep perfect reactions affordable. All are expressible as Program drawbacks and conditions.
5. **Fog is part of evadability.** A long-range skillshot's effective warning is min(range, typical vision radius). Vision
   purchases therefore also buy dodging.
6. **Latency fairness** is an open question: a constant server-side input delay would equalise t_r between players at the
   cost of responsiveness ([9.2](#92-design-questions-raised)).

---

## 6. Forty abilities as recipes

### 6.1 Notation

    recipe   := [activation] delivery "->" hitrule ":" effects { ";" clause }
    clause   := "on" trigger ["if" condition] ":" effects
    effects  := effect { "+" effect }
    params   := (name value, ...)      numbers with source; "~" marks orders of magnitude

Block names follow section 3. `ult` marks an ultimate slot; costs and cooldowns are from the cited page.

### 6.2 Recipes

**League of Legends**

1. **Ezreal Q** *Mystic Shot* [lol:Ezreal]
   `active cd 5.5→4.5 s | del.line(w 120, v 2000, r 1200, cast 0.25) -> hit.first: dmg.direct(AD) ; on hit: cd.reduce(all own, 1.5 s)`
   (also applies on-hit effects (m))
2. **Caitlyn Q** *Piltover Peacemaker* [DD]
   `active cd ~8 s | cast 1.0 s | del.line -> hit.pierce(falloff after first): dmg.direct(AD)`
3. **Vi R** *Cease and Desist* [DD]
   `ult cd ~115 s | del.target_enemy(champion) -> mob.dash_to_unit + cc.knockback(units in path) ; on arrival: cc.airborne + dmg.direct`
4. **Ashe R** *Enchanted Crystal Arrow* [lol:Ashe]
   `ult cd 100/80/60 s | del.global.line(w 260, v 1500→2100, cast 0.25) -> hit.first_of_class(champion): dmg.direct + cc.stun(1–3.5 s, dmg.distance) + cc.slow(area around impact)`
5. **Orianna R** *Command: Shockwave* [DD]
   `ult cd ~95 s | del.anchor(Ball).nova(R) + del.delay(short) -> all enemies: dmg.direct + cc.pull(toward Ball)`
6. **Annie R** with passive *Pyromania* [DD]
   `ult cd ~115 s | del.circle(R) -> dmg.direct ; wld.pet(Tibbers: attacks, aura dmg.dot) ; passive: stk.stack(self, +1 per cast); at 4: next damaging Program adds cc.stun`
7. **Vayne W** *Silver Bolts* [lol:Vayne]
   `act.passive | trg.on_attack_hit -> stk.stack(target, 3.5 s); at 3: dmg.true(4–10 % max HP, min 40–100) + consume`
8. **Miss Fortune W** *Strut* [lol:Miss_Fortune]
   `act.passive: mob.haste after 4 s without taking damage ; active cd 12 s: st.buff(attack speed +40–100 %, 4 s) ; on Love Tap hit (new target): cd.reduce(self, 2 s)`
9. **Kalista E** *Rend* [lol:Kalista]
   `act.passive: on attack or Q hit: stk.stack(spear, target, 4 s, refresh) ; active cd 10→8 s | del.nova(range) -> targets with spears: dmg.direct(per spear) + cc.slow(10–42 %, 2 s) ; on kill: cd.reset_on_kill + res.refund(mana)`
10. **Nautilus Q** *Dredge Line* [lol:Nautilus]
    `active cd 14→10 s | del.line(w 180, v 2000, r 1122, cast 0.25) -> hit.first: cc.pull(both toward each other, 0.9 s) + cc.stun(1 s) + dmg.direct ; on terrain hit: mob.grapple(to terrain) + cd.reduce(50 %) + res.refund(50 %)`
11. **Yasuo W** *Wind Wall* [lol:Yasuo]
    `active cd 25→17 s | del.vector -> wld.wall(projectile-only, 4 s): def.projectile_destroy(enemy non-turret projectiles)`
12. **Bard E** *Magical Journey* [DD]
    `active cd ~19 s | del.target(terrain edge) -> mob.portal(one way through terrain, usable by allies and enemies, limited duration)`
13. **Zilean R** *Chronoshift* [lol:Zilean]
    `ult cd 120/90/60 s | del.target_ally(or self) -> stk.stack(mark, 5 s) ; on lethal damage if marked: def.revive(after 3 s, heal 600/850/1100 + 200 % AP)`
14. **Ekko R** *Chronobreak* [lol:Ekko]
    `ult cd 110/80/50 s | del.self -> def.rewind(position of 4 s ago) + def.heal(100–800, by health lost in that window) ; on arrival: del.nova -> dmg.direct`
15. **Fiora W** *Riposte* [lol:Fiora]
    `active cd 24→16 s | del.self -> def.parry(0.75 s, damage and debuffs incl. CC, msc.self_restriction: cannot act) ; then del.line -> hit.first_of_class(champion): cc.slow(25 %, 2 s) ; if a parried effect was immobilising: cc.stun(2 s) instead of slow`
16. **Lee Sin R** *Dragon's Rage* [DD]
    `ult cd ~85 s | del.target_enemy -> cc.knockback(long) + dmg.direct ; cc.throw: enemies the target collides with: cc.airborne + dmg.direct`

**Dota 2**

17. **Pudge** *Meat Hook* [dhero:14] [DC]
    `active cd 18→12 s | del.line(w 100, v 1600, r 1300) -> hit.first(any unit, ally or enemy): cc.pull(to caster) + dmg.true ; if non-ancient creep: dmg.execute ; Aghanim's Shard: damage per distance pulled, cooldown halved on ally hooks [ditem:609]`
18. **Shadow Demon** *Disruption* [DC]
    `active cd ~23 s | del.target_enemy or del.target_ally -> cc.banish(short) ; on end: wld.clone(of target, x2, caster-controlled, bonus base damage)`
19. **Dark Seer** *Wall of Replica* [DC]
    `ult cd ~100 s | del.vector -> wld.wall(passable, long) ; on enemy hero crossing: cc.slow + dmg.direct + wld.clone(of that enemy, caster-controlled)`
20. **Zeus** *Thundergod's Wrath* [DC]
    `ult cd ~130 s | del.global(all enemy heroes) -> vis.true_sight(around each, brief) + dmg.direct`
21. **Techies** *Proximity Mines* [DC]
    `ult | del.circle(place) -> wld.trap(invisible, not revealed by true sight, visible to enemies within 500) ; on enemy inside radius after a delay: dmg.direct`
22. **Faceless Void** *Chronosphere* [dhero:41]
    `ult cd 155→135 s | del.circle(radius 500) -> wld.zone(3.75–4.75 s): cc.time_stop(all units inside except caster and his units) ; pierces debuff immunity`
23. **Invoker** [dhero:74]
    `three orb Programs (Quas, Wex, Exort): act.passive(stat per level) + act.toggle(orb instance: st.buff) ; Invoke (innate, cd 7 s): frm.combine(multiset of 3 orbs -> one of 10 spells), hold 2`

**Smite 2**

24. **Ymir** *Ice Wall* [smite2:Ymir]
    `active cd 15→13 s | del.vector -> wld.wall(blocks all characters, 2.5–4.5 s) + cc.knockback(on spawn) ; recast: ter.destroy(own wall)`
25. **Merlin** stances [smite2:Merlin]
    `frm.kit_swap(Arcane | Fire | Ice): abilities 1–3 and the ultimate's effect depend on the stance ; next stance chosen during the ultimate's explosion ; Aspect of Pandemonium: ultimate rolls a random stance and two random abilities (msc.random)`

**Heroes of Newerth**

26. **Puppet Master** *Puppet Show* [hon:Puppet_Master]
    `active | del.target_enemy -> cc.forced_attack(nearest unit within 400, friend or foe, 2–3.5 s; these attacks cannot kill)`
27. **Gladiator** *Showdown* [hon:Gladiator]
    `active | del.target_enemy -> stk.stack(mark: target's current position) ; after 4 s or on recast: cc.return_target(teleport back to the mark)`

**Overwatch**

28. **Symmetra** *Teleporter* [ow:Symmetra]
    `active cd 12 s | mob.portal(entrance at caster, exit up to 25 m, 10 s, allies, wld.destructible)`
29. **Lúcio** *Crossfade* [OF]
    `act.toggle(two songs) | wld.zone(aura on caster): song A: def.heal(allies in radius) | song B: mob.haste(allies in radius)`
30. **Mercy** *Resurrect* [ow:Mercy]
    `active cd 30 s | cast 1.75 s | del.target_ally(dead, 5.5 m) -> def.revive(full health)`
31. **Tracer** *Recall* [ow:Tracer]
    `active cd 12 s | del.self -> def.rewind(position, health, ammo of 3 s ago) + def.invulnerable(0.9 s)`
32. **Baptiste** *Amplification Matrix* [ow:Baptiste]
    `ult 2,550 points | del.vector(window, 10 s) -> wld.zone(filter: friendly projectiles passing through): hit.projectile_interaction(damage ×2, healing ×2)`

**Valorant**

33. **Deadlock** *Annihilation* [VA]
    `ult 7 points | del.line(zone) -> hit.first(enemy): cc.suppress(cocoon) + cc.pull(along a path) ; if the cocoon (wld.destructible) is not destroyed by allies before the path ends: dmg.execute`
34. **Cypher** *Trapwire* [VA] [val:Cypher]
    `active 200 credits | del.vector(wire between surfaces) -> wld.trap(stealthed, destructible) ; on enemy contact: cc.tether + vis.reveal_target ; after a delay if not destroyed: cc.stun(daze)`
35. **Sova** *Recon Bolt* [VA] [val:Sova]
    `signature (free each round) cd 60 s | act.charge_up(velocity) | del.line(up to 2 wall bounces: hit.bounce) -> wld.sensor(destructible): trg.periodic: vis.reveal_area(enemies in range and line of sight)`
36. **Astra** stars and abilities [val:Astra]
    `stars 150 credits each, up to 5 | from Astral Form: del.global(place wld.anchor star) ; later per star act.mode_select: wld.smoke(14.25 s) | cc.pull(gravity well) + st.vulnerable | cc.stun(concuss 2.5 s) ; Dissipate: move a star`
37. **Iso** *Kill Contract* [val:Iso]
    `ult 7 points | del.line(zone) -> hit.first(enemy): msc.isolate(caster and target in a 1v1 arena, 13 s)`

**Diablo**

38. **D2 Paladin** *Might* aura [d2:paladin-offense]
    `act.toggle(only one aura active at a time) | wld.zone(aura, radius 10.6→36 yards with skill level): st.buff(party damage)`
39. **D3 Wizard** *Magic Missile* with runes and a legendary [d3:magic-missile] [d3:orb]
    `del.line -> hit.first: dmg.direct(230 % weapon, Arcane) ; choose 1 of 5 runes: Seeker = homing | Split = hit.multi(3 × 80 %) | Conflagrate = hit.pierce + dmg.dot(130 % over 3 s, stacks 3) | Glacial Spike = Cold + del.nova(4.5 yd) + freeze(1 s, once per 5 s per enemy) | Charged Blast = 325 % ; legendary Mirrorball: hit.multi(+2 missiles)`
40. **D4 runeword** Bac + Jah [d4:Runes] [d4:Jah]
    `Ritual Bac: trg.target_moves(self, every 5 m): +50 Offering ; Invocation Jah: when Offering ≥ 350 (cd 3.5 s): next Evade becomes the Sorcerer's Teleport ; Offering beyond the cost strengthens the effect`

These forty cover hooks (17, 10), walls (11, 24), portals (12, 28), clones (18, 19), kit swap (25) and composition (23),
global ultimates (4, 20), traps (21, 34), zones (22, 32), auras (29, 38), revive (13, 30), rewind (14, 31) and return to a
mark (27), as well as the named baseline examples (1, 2, 3, 4, 5, 6, 7, 8, 9, 10).

---

## 7. Price anchors

### 7.1 Cooldown medians by mechanic class

Curated lists of abilities whose mechanic is unambiguous; cooldowns are means over ranks from the data sets. Ammo-based
abilities show 0 s (Rumble E, Teemo R, Caitlyn W, Yuumi W; Kassadin R shows 4 s, its stacking cost is from memory (m)) and
pull medians down.

| Class (League of Legends, [DD]) | n | Median | Range | Members |
|---|---|---|---|---|
| All basic abilities Q/W/E | 501 | 10 s | | all |
| All ultimates | 171 | 100 s | | all |
| Damage-only line skillshot | 10 | 8 s | 5–14 | Ezreal Q, Caitlyn Q, Nidalee Q, Xerath Q, Varus Q, Ryze Q, Kalista Q, Zoe Q, Sivir Q, Viktor E |
| Slowing skillshot | 7 | 7 s | 0–13 | Ashe W, Dr. Mundo Q, Kayle Q, Rumble E, Gnar Q, Lulu Q, Jinx W |
| Heal (basic) | 6 | 10 s | 3–25 | Soraka W, Sona W, Nami W, Yuumi E, Milio W, Taric Q |
| Shield (basic) | 8 | 10 s | 9–15 | Lux W, Janna E, Karma E, Lulu E, Orianna E, Sett W, Sion W, Ivern E |
| Hard-CC line skillshot | 15 | 11 s | 3–18 | Morgana Q, Blitzcrank Q, Nautilus Q, Thresh Q, Lux Q, Ahri E, Leona E, Zyra E, Amumu Q, Elise E, Neeko E, Xerath E, Jhin W, Pyke Q, Bard Q |
| Dash (basic) | 12 | 12 s | 4–21 | Lucian E, Vayne Q, Graves E, Riven E, Corki W, Kindred Q, Fiora Q, Zeri E, Caitlyn E, Ekko E, Akali E, Tristana W |
| Targeted hard CC (basic) | 11 | 12 s | 9–18 | Pantheon W, Ryze W, Alistar W, Singed E, Fiddlesticks Q, Rammus E, Lulu W, Maokai W, Vayne E, Nocturne E, Poppy E |
| Blink | 4 | 11 s | 4–20 | Ezreal E, Shaco Q, Katarina E, Kassadin R |
| Untargetable (basic) | 4 | 16 s | 0–22 | Fizz E, Vladimir W, Master Yi Q, Yuumi W |
| Wall or terrain (basic) | 4 | 16.5 s | 8–18 | Anivia W, Trundle E, Ornn Q, Yorick W |
| Spell shield, projectile block, parry | 10 | 20 s | 12–27 | Sivir E, Morgana E, Nocturne W, Yasuo W, Samira W, Braum E, Mel W, Fiora W, Jax E, Shen W |
| Stealth (basic) | 4 | 17 s | 12–20 | Twitch Q, Akali W, Wukong W, Pyke W |
| Execute (ultimate) | 5 | 85 s | 70–100 | Pyke R, Urgot R, Cho'Gath R, Garen R, Darius R |
| Stealth (ultimate) | 3 | 85 s | 80–90 | Talon R, Kha'Zix R, Rengar R |
| Cleanse or CC immunity | 4 | 95 s | 18–145 | Gangplank W, Olaf R, Alistar R, Milio R |
| Targeted hard CC (ultimate) | 6 | 108 s | 85–115 | Malzahar R, Vi R, Lissandra R, Mordekaiser R, Lee Sin R, Jarvan IV R |
| Revive, health floor, invulnerability (ultimate) | 5 | 110 s | 90–150 | Zilean R, Kindred R, Tryndamere R, Kayle R, Taric R |
| Untargetable (ultimate) | 3 | 110 s | 100–120 | Zed R, Xayah R, Kayn R |
| Area hard CC (ultimate) | 19 | 110 s | 75–140 | Amumu, Malphite, Orianna, Leona, Sejuani, Nami, Sona, Rell, Diana, Wukong, Kennen, Fiddlesticks, Ornn, Rakan, Seraphine, Neeko, Cassiopeia, Zyra, Bard R |
| Pet ultimates | 3 | 130 s | 115–130 | Annie R, Yorick R, Ivern R |
| Global or map-range ultimate | 14 | 138 s | 65–180 | Ashe, Ezreal, Jinx, Draven, Gangplank, Karthus, Soraka, Shen, Twisted Fate, Senna, Pantheon, Galio, Nocturne, Ryze R |

| Class (Dota 2, [DC]) | n | Median | Range | Members |
|---|---|---|---|---|
| All hero abilities with a cooldown | 546 | 17.5 s | | all |
| Blink (basic) | 2 | 9 s | 8–9 | Anti-Mage, Queen of Pain |
| Damage nuke, area or line | 6 | 9 s | 2–12 | *Dragon Slave*, *Arc Lightning*, *Scream of Pain*, *Shadowraze*, *Illusory Orb*, *Earth Spike* |
| Targeted stun or hex (basic) | 8 | 13 s | 10–18 | Lion and Shadow Shaman *Hex* 18 s, *Storm Hammer*, *Magic Missile*, *Chaos Bolt*, *Fireblast*, *Dragon Tail*, *Wraithfire Blast* |
| Banish (basic) | 3 | 20 s | 15–23 | *Disruption*, *Astral Imprisonment*, *Nightmare* |
| Stealth | 5 | 21 s | 10–110 | *Shadow Walk*, *Skeleton Walk*, *Shukuchi*, *Vendetta*, *Moonlight Shadow* |
| Illusions | 4 | 24 s | 16–80 | *Doppelganger*, *Mirror Image*, *Conjure Image*, *Phantasm* |
| Hook | 2 | 30 s | 15–45 | *Meat Hook*, *Hookshot* |
| Execute or finisher (ultimate) | 4 | 72 s | 60–100 | *Culling Blade*, *Reaper's Scythe*, *Finger of Death*, *Laguna Blade* |
| Global (any slot) | 7 | 80 s | 23–150 | *Thundergod's Wrath* 130, *Global Silence* 120, *Haunt* 150, *Teleportation* 42, *Sun Strike* 23, *Ice Blast* 45, *Relocate* 80 |
| Anti-death or revive | 5 | 85 s | 24–150 | *Shallow Grave* 24, *False Promise* 85, *Borrowed Time* 75, *Reincarnation* 150, *Supernova* 120 |
| Targeted disable (ultimate) | 4 | 92 s | 55–130 | *Fiend's Grip*, *Primal Roar*, *Doom*, *Duel* |
| Area disable (ultimate) | 10 | 108 s | 75–170 | *Black Hole* 170, *Chronosphere* 145, *Ravage* 145, *Reverse Polarity*, *Song of the Siren*, *Winter's Curse*, *Dream Coil*, *Static Storm*, *Arena of Blood*, *Overgrowth* |

### 7.2 Further anchors

- **LoL summoner spells** (shared by every champion) [lol:Summoner_spell] [lol:Teleport]: Flash 300 s, Teleport 300 s
  (Unleashed Teleport 330 → 240 s after 10:00), Ghost, Heal, Cleanse, Exhaust 240 s, Barrier and Ignite 180 s.
- **LoL items** [lol:Zhonya's_Hourglass] [lol:Guardian_Angel] [lol:Quicksilver_Sash] [lol:Banshee's_Veil]: Zhonya's
  stasis 2.5 s, 120 s, 3,250 gold; Guardian Angel revive, 300 s, 3,200 gold; Quicksilver Sash cleanse 90 s, 1,300 gold;
  Banshee's Veil spell shield 40 s, 3,000 gold.
- **Dota items** [lp:Blink_Dagger] [lp:Black_King_Bar] [lp:Linken's_Sphere] [lp:Lotus_Orb] [lp:Aeon_Disk] [ditem:110]:
  Blink Dagger 15 s, 2,250 gold, damage lockout 3 s; Black King Bar 95 s, 4,050 gold, 9/8/7 s; Linken's Sphere 14 s,
  4,800 gold; Lotus Orb 15 s, 3,850 gold; Aeon Disk 105 → 165 s, 3,000 gold; Refresher Orb 180 s, 5,000 gold.
- **Smite 2 relics** [smite2:Purification_Beads] [smite2:Aegis_of_Acceleration] [smite2:Time-lock_Aegis]: Beads 150 s,
  both Aegis variants 140 s. Smite 2 ultimates mostly 60 to 110 s (Ra 80 → 60, Zeus 90 → 70, Thor 110 → 90; Merlin 40 → 20
  as an outlier) [smite2:Ra] [smite2:Zeus] [smite2:Thor] [smite2:Merlin].
- **Overwatch.** Basic abilities in the checked set have a median cooldown of 12 s (n = 15, range 6 to 30 s); the outlier
  at 30 s is Mercy's *Resurrect* [ow:Mercy]. Ultimate costs [ow:Ultimate_ability] run from 1,375 points (Tracer) and
  1,400 (Widowmaker's information-only *Infra-Sight*) to 2,900 (Juno, Lúcio), 3,025 (Doctrine) and 3,100 (Sombra,
  Mizuki). Team-wide sustain and area-disable ultimates sit in the upper third, single-target damage and information in the
  lower third. Charge accrues at 5 points/s plus 1 point per damage or healing; damage and healing on tanks give 40 % less
  [ow:Passive_ability].
- **Valorant** [val:Abilities] [val:Credits]. Abilities cost 100 to 400 credits per round; every signature ability is free
  once per round. Information is priced highest: Sova's *Owl Drone* 400; Cypher's *Cyber Cage* smoke 100 is the cheapest.
  Ultimates cost 7 points (Astra, Cypher, Deadlock, Harbor, Iso, Omen, Phoenix, Reyna, Sage, Veto), 8 (most) or 9 (Killjoy,
  Tejo, Viper). Revive sits at the low end (Sage 7) because death only lasts until the round ends.

### 7.3 Ranking of expensive and cheap blocks

"Data" means the cost is visible in cooldown, slot, gold or points in the cited sources. "Estimate" marks a judgement where
the games do not show a clean number, mostly about how the block behaves under perfect scripting.

| Rank | Block | Evidence from the games | Cost channel | Confidence |
|---|---|---|---|---|
| 1 | Revive and health floor (`def.revive`, `def.health_floor`) | Guardian Angel 300 s; *Reincarnation* 180 → 120 s; LoL revive/floor ultimates median 110 s; Valorant puts *Resurrection* at 7 points because rounds reset | Longest item cooldowns, ultimate slot | Data. Under scripting it triggers perfectly by itself, so its price must assume perfect use (estimate) |
| 2 | Global undodgeable effects (`del.global` hitting all) | Karthus R 180 s, Zeus 130 s, *Global Silence* 120 s; global skillshots cheaper (Jinx R 65 s, Ashe R 100 → 60 s) because they can be dodged | Ultimate slot, long cooldown | Data |
| 3 | Area hard CC (`cc.stun`/`cc.time_stop` in `del.circle`/`del.nova`, ≥ 1.5 s) | LoL median 110 s (n 19); Dota median 108 s (n 10); *Black Hole* 170 s; *Chronosphere* pierces debuff immunity | Ultimate slot | Data |
| 4 | Blink and flexible teleport (`mob.blink`, `mob.teleport`) | Flash 300 s, Teleport 300 s; Blink Dagger damage lockout; basic blinks short or conditional (Ezreal E 20 s with a small damage component) | Summoner slot, lockouts | Data; Dota's 8 to 9 s hero blinks are identity exceptions |
| 5 | Instant targeted hard CC (`del.target_enemy` + stun, suppress, hex, banish) | LoL ultimates median 108 s; Dota ultimates 92 s; basic versions 12 to 18 s with short durations (Dota *Hex* 18 s) | Ultimate slot or short duration | Data for cooldowns; durations partly (m) |
| 6 | Stasis, invulnerability, untargetability (self, timed) | Zhonya's 120 s and 3,250 gold; LoL untargetable ultimates 110 s; basic untargetability 16 s with health costs | Item cooldown, short windows | Data |
| 7 | Cleanse and CC immunity | Cleanse 240 s; Quicksilver 90 s; Black King Bar 95 s with shrinking duration; Smite Beads 150 s; LoL median 95 s | Long cooldowns, escalation | Data |
| 8 | Execute (`dmg.execute`) | LoL ultimates median 85 s; Dota 72 s | Ultimate slot | Data |
| 9 | Spell shield, reflect, parry, projectile destruction | LoL basics median 20 s, twice the median basic ability (10 s); Banshee's 40 s restarting on damage; Linken's 14 s targeted only | Doubled cooldown, single instance | Data. Timed versions become near perfect under scripting (estimate) |
| 10 | Stealth | Basic 12 to 21 s (LoL 17, Dota 21); long or team-wide versions are ultimates (Talon, Kha'Zix, Rengar R 85 s; Mirana 110 s; HoN *Prism* team-wide) | Cooldown, duration | Data |
| 11 | Pets, turrets, clones | Pet ultimates 115 to 130 s; small summons near 0 to 15 s; illusions 16 to 80 s | Mixed | Data, wide spread |
| 12 | Walls and enclosures | Basic walls 17 s; long walls and enclosures as ultimates 105 to 150 s (Azir R, Jarvan IV R, Taliyah R) | Cooldown scales with length and closure | Data |
| 13 | Hard-CC skillshot | 11 s versus 8 s for damage-only, and slower missiles (Morgana 1,200 versus Ezreal 2,000) or longer cooldowns (Blitzcrank 20 → 16 s) | Cooldown plus speed and width | Data |
| 14 | Dash | 12 s | Cooldown | Data |
| 15 | Shield, heal | 10 s | Cooldown | Data |
| 16 | Slow | Slowing skillshots 7 s | Cooldown | Data |
| 17 | Damage skillshot | 5 to 9 s (Ezreal Q 5.5 → 4.5 s) | Cooldown | Data |
| 18 | Traps and mines | Ammo-based, near 0 s cooldown (Teemo R, Caitlyn W, Jhin E), weak individually | Ammo, arming time, visibility | Data |
| 19 | Passive stats and on-hit effects | No cooldown; small per-hit values (Vayne W 4 to 10 % max health every third hit) | Magnitude | Data |

Two qualifications:

- Information is priced inconsistently across genres: Widowmaker's global reveal is among Overwatch's cheapest ultimates,
  while Valorant's most expensive basic ability is a scouting drone. For Cyberlane, whose scripts can exploit every
  revealed position perfectly, information should be priced high (estimate).
- Dota prices debuff-immunity piercing into ultimates (55 % pierce at cooldowns of 60 s or more versus 23 % below). In
  Cyberlane "ignores CC immunity" or "ignores spell shield" should be a priced flag.

### 7.4 Discount levers the games use

Each lever makes a strong block affordable; all are expressible as Program drawbacks or conditions.

| Lever | Examples |
|---|---|
| Slow or narrow projectile | Morgana Q, Mirana arrow |
| Long cast time or charge-up with self-slow | Caitlyn Q 1 s; Xerath Q |
| Immobility or no actions during the cast | Blitzcrank Q; Fiora W; channels (Karthus R 3 s) |
| Visible delay | Lux E, Killjoy *Lockdown* 13 s, Vyse *Steel Garden* 4.4 s |
| Conditional payoff | Vayne E and Poppy E stun only into walls; Cassiopeia R stuns only those facing her; Annie stun every fifth cast |
| Health cost | Vladimir W, Dr. Mundo Q, Terrorblade *Demon Zeal* |
| Limited target classes | Ashe R stops on champions only; Linken's blocks targeted only |
| Lockouts and escalation | Blink Dagger damage lockout; Black King Bar and Aeon Disk escalation |
| Recharge by performance | Valorant signatures every 2 kills; Overwatch Stadium's Mercy power gives Resurrect charges that only recharge through damage [ow:Mercy/Stadium] |
| Destructible source | Overwatch and Valorant objects with health (Baptiste field 150 HP, KAY/O knife 20 HP, Killjoy *Lockdown* 200 HP) |

---

## 8. Mechanics from Overwatch, Valorant and Diablo

### 8.1 Overwatch

| Mechanic | What it does | Transfer to Cyberlane |
|---|---|---|
| Performance-charged ultimate [ow:Ultimate_ability] | 5 points/s plus 1 point per damage or healing; costs 1,375 to 3,100; tanks give 40 % less charge | A cost type for Programs: charge filled by dealt damage, healing or mitigation. Self-balancing because it scales with contribution; needs care so that scripts farming Drones do not fill it |
| Stadium powers and items [ow:Stadium] | Between rounds, players buy items with cash and pick free powers (4 slots, 12 per hero, permanent once chosen) that rewrite one ability: Genji *Deflect* lasts 1 s longer and covers both sides; Mercy gets 3 *Resurrect* charges that recharge only through damage; Ana's *Sleep Dart* becomes a 3 m area with half duration [ow:Genji/Stadium] [ow:Mercy/Stadium] [ow:Ana/Stadium] | Direct precedent for modifier blocks with explicit trade-offs (area for duration, charges for recharge condition). Stadium only gets balance updates since 2026-07-15 and was played by about 6 % of players [ow:Stadium], a warning that modifier depth alone does not carry a mode |
| Perks [ow:Perks] | Two mid-match level-ups, each a choice of one of two | Low-friction in-match progression; Cyberlane already has Credits |
| Deployable barriers with health | Reinhardt, Brigitte, Symmetra, Sigma [OF] | `def.barrier`: directional projectile blocking with its own health |
| Ally repositioning | Lifeweaver *Life Grip* pulls an ally, invulnerable during the pull [ow:Lifeweaver]; Jetpack Cat tows [ow:Jetpack_Cat] | `mob.carry_ally` as a support tool |
| Projectile amplification zone | Baptiste *Amplification Matrix* [ow:Baptiste] | `hit.projectile_interaction` in zones |
| Global rules on healing | Taking damage cuts healing received by 30 % for 3 s (15 % on tanks) [ow:Passive_ability] | A global anti-sustain rule instead of mandatory heal-reduction purchases |
| Echo *Duplicate* [ow:Echo] | Becomes a copy of an enemy hero for 15 s | See gap 10 |

### 8.2 Valorant

| Mechanic | What it does | Transfer to Cyberlane |
|---|---|---|
| Per-ability credit prices [val:Abilities] | 100 to 400 credits per charge, one free signature per round | The closest real precedent for "buy abilities with match currency"; useful to calibrate relative prices (scouting 400, smoke 100 to 300, flash 150 to 250) |
| Information kit | *Recon Bolt* (pulse reveal with line of sight), *Owl Drone* (controlled scout), *Trapwire* (hidden wire that reveals and tethers), *Spycam*, *Neural Theft* (reveal from a corpse), *Haunt* and *Prowler* (trails, homing scout) [VA] [val:Sova] [val:Cypher] [val:Fade] | Cyberlane's fog, Sensors and server-side visibility (sections 36, 37, 45) make these strong. They give scripts information instead of damage, which suits a scripted game |
| Smokes as objects | Vision-blocking spheres or walls, some with fuel (Viper) [val:Viper] | `wld.smoke` with a line-of-sight blocker; fuel as `res.meter` |
| Map-targeted placement | Brimstone, Clove, Tejo, Omen aim on a tactical map [VA] | `del.global` ground placement with weak effects; useful for scripts that act on remembered information |
| Ultimate points from kills, deaths, orbs and objectives [val:Orbs] | Orbs are map pickups that give one point | Neutral camps or lane pickups could fill a performance charge |
| Recharge every two kills | Phoenix, Yoru, Neon, Waylay, Hush signatures [val:Agents] | Kill-gated charge as a discount lever |
| Reclaimable summons | Gekko's creatures become globules; picking one up returns the charge after a cooldown [val:Gekko] | `wld.pickup` that refunds; lets summons be cheap if the owner takes the risk of retrieving them |
| Long windup area control | Killjoy *Lockdown* 13 s, Vyse *Steel Garden* 4.4 s [val:Killjoy] [val:Vyse] | Telegraph as an explicit discount, see 5.4 |
| Post-death casting | Clove casts smokes while dead (6 s instead of 14 s) [val:Clove] | Spec already allows owner-death triggers (section 12); Clove shows a reduced-strength variant |
| Duel arena | Iso *Kill Contract* [val:Iso] | `msc.isolate`, gap 12 |
| Weapon jam | Vyse *Steel Garden* disables primary weapons for 8 s [val:Vyse] | `cc.disarm` on basic attacks only, distinct from silence |

### 8.3 Diablo

Diablo is the best model for "a block changes an ability", because its systems are exactly that: base skills plus
modifiers from points, runes, items and seasonal powers.

| System | What it does | Transfer to Cyberlane |
|---|---|---|
| D2 synergies [d2:patchchanges] [d2:sorceress-fire] | Points in related skills strengthen a skill: Fireball +14 % per level of Fire Bolt and of Meteor | Price discounts or bonuses for Programs that share components (same element, same geometry); also a warning: synergy webs push builds toward one optimum |
| D2 charge-up and finishers [d2:assassin-martialarts] | Generator skills store up to 3 charges; a finisher releases them with its own effect; charges from different generators combine | `stk.stack` generator/consumer pairs across Programs |
| D2 runewords [d2:runewords] | Runes in a set order grant skills of any class (Enigma: Teleport), procs (*Doom* 5 % Volcano on striking), auras and charged skills (*Infinity* 30 charges of Cyclone Armor) | Composition by ordered components; "chance to cast on X" as trigger + effect; charges on an item as a finite repetition budget, which matches spec section 32 |
| D3 skill runes [d3:magic-missile] [d3:multishot] [d3:wave-of-light] | Each skill has five runes that change damage type, projectile count, homing, piercing, area, or add CC (Multishot: cost down and Lightning; chill; knockback; damage; rockets) | Template for a modifier layer: one base Program plus one variant from a closed menu. Easy to price because each rune is a bounded delta |
| D3 legendary powers [d3:orb] [d3:wand] [d3:boots] [d3:belt] | Items that rewrite a skill: *Mirrorball* +2 missiles; *Light of Grace* pierce; *Etched Sigil* auto-casts Energy Twister while channelling; *Belt of the Trove* auto-casts Bombardment every 4 s; *Aether Walker* removes Teleport's cooldown and adds a resource cost; *Lut Socks* triple Leap; *Serpent's Sparker* +1 Hydra | Modifiers that swap cost channels (cooldown for resource), add automation (auto-cast), add count, or add capacity. All are spec-expressible and all need explicit prices |
| Kanai's Cube [d3:kanai] | Extract a legendary power into one of three (later four) slots | Separates "what the modifier does" from "where it sits"; analogous to buying a modifier once and attaching it |
| Proc coefficient (D3) and Lucky Hit (D4) [d3:proc] [d4:maxroll-stats] | Every skill has a hidden multiplier on "on hit" chances; area and multi-hit skills get less; Fireball has 33 % | **Necessary for Cyberlane:** without a per-Program proc coefficient, on-hit Daemons multiply with multi-hit Programs and the price explodes. Use it even for deterministic triggers (count partial hits) |
| D4 skill tree since patch 3.0 (2026-04-28) [d4:Skills] [d4:Fireball] | Each skill takes one Major and two Minor upgrades; Fireball's Majors: faster and stronger, bouncing with explosions, or converted to Frost | Variants that change the skill's tag (Fire → Frost) change which other modifiers apply; Cyberlane needs tags on Programs for the same reason |
| D4 aspects and the Codex [d4:Codex] | Legendary powers are salvaged into an account-wide codex and imprinted on other items | A library of owned modifiers; in a match economy this would be "modifiers bought once, attachable to any Program" |
| D4 Vessel of Hatred runes [d4:Runes] [d4:Jah] [d4:mein-mmo-runes] | Ritual rune: condition generates Offering (Yul: casting a cooldown skill; Bac: every 5 m moved). Invocation rune: spends Offering on an effect (Ohm: War Cry; Jah: next Evade becomes Teleport). Overflow strengthens the effect | Decouples trigger from effect with an accumulator in between. Pricing becomes tractable: price the accumulator's fill rate and the effect per unit of Offering separately |
| D4 Season 9 Horadric Spells [d4:horadric] | A spell built from one Catalyst (base effect), one Infusion (element) and three Arcana (modifiers), bound to an existing skill and cast with it | The closest existing match to Cyberlane's composition: base, element, modifiers, attachment point |
| D4 category conversion [d4:Spiritborn] | *Rod of Kepeleke* turns Core skills into free Basic skills | Re-tagging a Program changes its slot rules and costs; needs a price model |

### 8.4 Pattern for Cyberlane

The Diablo systems, Overwatch Stadium and the spec point to the same structure:

1. **Base Program** = delivery + hit rule + effects (Tier 1 and 2 blocks).
2. **Tags** on every Program (element, delivery class, damage class, area/single). Modifiers and Daemons select by tag.
3. **Modifiers** = bounded deltas with their own price: count, pierce, homing, area for duration, charges for recharge
   condition, cooldown for resource, auto-cast on a schedule.
4. **Triggers with an accumulator** (Ritual → Offering → Invocation) for any "when X, do Y" chain, priced as fill rate ×
   value per unit.
5. **Proc coefficient** per Program for all on-hit and on-cast chains.

---

## 9. Open questions and unverified claims

### 9.1 Unverified or contradictory facts

- **From memory, not re-checked:** League body radius 65 units, movement speed about 335, champion sight radius about
  1,350 (used in section 5); cast points of Pudge's hook (0.3 s) and Mirana's arrow (0.5 s); Ezreal Q applying on-hit
  effects; Ahri Q slowing at the turn; Ivern freeing camps; Smite summoner damage to monsters; Nunu Q and Cho'Gath R on
  monsters; ward hopping; Ivern E and Sion W shield-break effects; Kayn's form choice by damage type; durations of basic
  targeted CC in League (Pantheon W about 1 s).
- **Wiki contradictions:** the LoL summoner-spell overview lists Teleport at 420 s while the Teleport page says 300 s
  [lol:Summoner_spell] [lol:Teleport]; Ashe R's data template lists five cooldown ranks (100/90/80/70/60) against three on
  the champion page [lol:Ashe]; Mel W's nova duration is given as 0.75 s and 2 s [lol:Mel]; Smite 2's god count is 95 in the
  text and 98 in the lists [smite2:Gods]; Valorant ability costs differ between pages for Neon (300/200 versus 250/250),
  Miks M-pulse (250 versus 300), Sage *Barrier Orb* (300 versus 400) and Yoru *Fakeout* (200 versus 100)
  [val:Abilities] [val:Credits]; Phoenix's ultimate is 7 points in patch notes 13.02 but 6 on his wiki page [val:patch-13-02];
  Hush's ultimate cost and D.Mon's ultimate cost were not found; Diablo IV's Jah rune costs 350 Offering with a 3.5 s
  cooldown on fextralife and 250 Offering with 2 s on mein-mmo [d4:Jah] [d4:mein-mmo-runes].
- **Outdated sources:** the Dota 2 Fandom wiki stops at patch 7.35 and was not used; Facets (7.36) were removed in 7.41
  [lp:Facets]; Tinker's *Rearm* no longer resets items [dhero:34]; the D4 enhancement-plus-upgrade tree was replaced in
  patch 3.0 [d4:Skills]; several D4 aspects named in older guides (Gravitational, Grasping Whirlwind) are retired [d4:Gravitational];
  dotaconstants may lag the live patch by days.
- **Smite 1** facts (roster about 130, its CC list including madness and fear) could not be checked; the fetched Smite
  wikis for Smite 1 refused access. HoN's wiki pages carry no version; their changelogs end at 4.10.1.
- **Coverage numbers** rest on one rater and 156 abilities from four games (section 2.3).
- **Keyword-tagger shares** in Appendix C are noisy for heals, shields, targeted delivery and zones (section 2.4).

### 9.2 Design questions raised

1. Should revive, health floor and rewind exist in Cyberlane, and how do death rewards and owner-death triggers behave
   when a revive fires? (gap 1)
2. Break: which Program classes does it suspend (passives only, timed, auras, summons' Daemons)? (gap 2)
3. What is an Operative's facing: aim direction or movement direction? Does line of sight ignore Drones and summons? (gap 3)
4. Latency fairness: a constant input delay for everyone, a fixed reference t_r only for pricing, or both? (5.6)
5. Disjoint: do homing projectiles follow a blinking target? Dota's answer makes blinks much stronger. (5.3)
6. Do random procs exist, or only deterministic "every N" triggers? Either way, every Program needs a proc coefficient. (gap 13)
7. May Programs copy enemy Programs, and with which price cap? (gap 10)
8. Forced attacks on allies conflict with "no friendly fire"; exclude explicitly? (gap 18)
9. Are secondary meters and performance charge wanted as cost types next to Bandwidth and Energy? (gaps 6, 19)
10. Which interactions with neutral camps are allowed: stealing camp buffs, controlling camp monsters, consuming them for
    effects? (gap 5)
11. May Programs affect Credits (bounties, gold on kill)? The spec warns against Credit amplification (section 10); the
    games use it sparingly (Akshan 100 gold, Doom *Devour*).
12. Projectile visibility in fog: should a projectile that leaves fog carry a minimum warning, or is surprise from fog a
    deliberate reward for vision control? (5.2)
13. Instant hard CC: allowed at a high price, or does every hard CC get a minimum windup? (5.6)
14. Information pricing: should reveals be priced high because scripts exploit them perfectly? (7.3)

---

## Appendix A. Sources

All retrieved 2026-11-15. Pages marked "via API" refused automated page fetches and were read through the same wiki's
public MediaWiki API (read-only).

**Data sets**

- `[DD]` Riot Data Dragon 16.22.1: https://ddragon.leagueoflegends.com/cdn/16.22.1/data/en_US/championFull.json (version list https://ddragon.leagueoflegends.com/api/versions.json)
- `[DC]` OpenDota dotaconstants: https://raw.githubusercontent.com/odota/dotaconstants/master/build/abilities.json, …/hero_abilities.json, …/heroes.json
- `[OF]` OverFast API (scrape of the official Overwatch hero pages): https://overfast-api.tekrop.fr/heroes and https://overfast-api.tekrop.fr/heroes/{hero}?locale=en-us
- `[VA]` valorant-api.com: https://valorant-api.com/v1/agents?isPlayableCharacter=true

**Key prefixes**

| Key | URL pattern |
|---|---|
| `lol:Page` | https://wiki.leagueoflegends.com/en-us/Page |
| `smite2:Page` | https://wiki.smite2.com/w/Page |
| `lp:Page` | https://liquipedia.net/dota2/Page (via API) |
| `dhero:id` | https://www.dota2.com/datafeed/herodata?language=english&hero_id=id |
| `ditem:id` | https://www.dota2.com/datafeed/itemdata?language=english&item_id=id |
| `dfeed:herolist` | https://www.dota2.com/datafeed/herolist?language=english |
| `hon:Page` | https://hon.fandom.com/wiki/Page (via API) |
| `ow:Page` | https://overwatch.fandom.com/wiki/Page (via API) |
| `val:Page` | https://valorant.fandom.com/wiki/Page (via API) |

**League of Legends wiki pages:** Summoner_spell, Teleport, Zhonya%27s_Hourglass, Guardian_Angel, Quicksilver_Sash,
Mercurial_Scimitar, Banshee%27s_Veil, Stopwatch, Ashe, Template:Data_Ashe/Enchanted_Crystal_Arrow, Ezreal, Blitzcrank,
Morgana, Nautilus, Kalista, Vayne, Miss_Fortune, Fiora, Hwei, Kai%27Sa, Viego, Sylas, Zilean, Ekko, Akshan, Kindred,
Tryndamere, Mel, Yasuo, Samira, Braum, List_of_champions.

**Smite 2 wiki pages:** Purification_Beads, Talisman_of_Purification, Aegis_of_Acceleration, Time-lock_Aegis, Loki,
Merlin, Crowd_Control, Discordia, Jing_Wei, Ymir, Thor, Ra, Zeus, Bacchus, Cu_Chulainn, Gods.

**Dota 2:** Liquipedia Blink_Dagger, Black_King_Bar, Black_King_Bar/Changelogs, Linken%27s_Sphere, Lotus_Orb, Aeon_Disk,
Disjoint, Break, Dispel, Facets, Version_7.36, Version_7.41, Mirana, Invoker, Tinker, Faceless_Void, Scan,
Observer_Ward, Buildings, Largo, Kez, Ringmaster; official data feed herodata ids 9 (Mirana), 10 (Morphling), 14 (Pudge),
33 (Enigma), 34 (Tinker), 41 (Faceless Void), 42 (Wraith King), 46 (Templar Assassin), 50 (Dazzle), 51 (Clockwerk),
63 (Weaver), 74 (Invoker), 82 (Meepo), 84 (Ogre Magi), 86 (Rubick), 102 (Abaddon), 111 (Oracle), 113 (Arc Warden),
131 (Ringmaster), 145 (Kez), 155 (Largo); itemdata ids 1 (Blink Dagger), 42 (Observer Ward), 43 (Sentry Ward),
108 (Aghanim's Scepter), 110 (Refresher Orb), 116 (Black King Bar), 123 (Linken's Sphere), 226 (Lotus Orb), 249 (Silver
Edge), 256 (Aeon Disk), 609 (Aghanim's Shard); herolist; patch list https://www.dota2.com/datafeed/patchnoteslist?language=english.

**Heroes of Newerth:** hon.fandom.com Puppet_Master, Gemini, Gladiator, Pebbles, Kinesis, Chronos, Pollywog_Priest,
Engineer, Valkyrie, Devourer. `[wp:HoN]` https://en.wikipedia.org/wiki/Heroes_of_Newerth;
https://worthplaying.com/article/2025/11/11/news/148190-heroes-of-newerth-reborn-rolls-out-open-beta-100k-tournament-soon-trailer/;
https://www.gosugamers.net/entertainment/news/77839-interview-heroes-of-newerth-reborn-developer-remains-hopeful-about-the-moba-s-big-comeback

**Overwatch wiki pages:** Ultimate_ability, Stadium, Genji/Stadium, Mercy/Stadium, Ana/Stadium, Passive_ability, Perks,
Heroes, Kiriko, Genji, Baptiste, Tracer, Echo, Soldier:_76, Ana, Sombra, D.Va, Sigma, Lifeweaver, Mercy, Mei, Zenyatta,
Widowmaker, Junkrat, Symmetra, Doctrine, Anran, Jetpack_Cat, Domina, Freja. (The Kiriko Stadium page contains a vandalised
joke power and was not used.)

**Valorant:** valorant.fandom.com Credits, Abilities, Orbs, Agents, Sage, Phoenix, Clove, KAY/O, Cypher, Iso, Vyse, Gekko,
Astra, Yoru, Fade, Sova, Killjoy, Viper, Neon, Waylay, Tejo, Veto, Miks; `[val:patch-13-02]`
https://playvalorant.com/en-us/news/game-updates/valorant-patch-notes-13-02; `[val:patch-13-09]`
https://playvalorant.com/en-us/news/game-updates/valorant-patch-notes-1309

**Diablo**

| Key | URL |
|---|---|
| `d2:patchchanges` | https://classic.battle.net/diablo2exp/beta/patchchanges.shtml |
| `d2:sorceress-fire` | https://classic.battle.net/diablo2exp/skills/sorceress-fire.shtml |
| `d2:paladin-combat` | https://classic.battle.net/diablo2exp/skills/paladin-combat.shtml |
| `d2:paladin-offense` | https://classic.battle.net/diablo2exp/skills/paladin-offense.shtml |
| `d2:assassin-martialarts` | https://classic.battle.net/diablo2exp/skills/assassin-martialarts.shtml |
| `d2:runewords` | https://classic.battle.net/diablo2exp/items/runewords-110.shtml |
| `d2:druid-shapeshifting` | https://classic.battle.net/diablo2exp/skills/druid-shapeshifting.shtml |
| `d2:necromancer` | https://classic.battle.net/diablo2exp/skills/necromancer-poison.shtml, …/necromancer-summoning.shtml |
| `d3:magic-missile` | https://us.diablo3.blizzard.com/en-us/class/wizard/active/magic-missile |
| `d3:multishot` | https://us.diablo3.blizzard.com/en-us/class/demon-hunter/active/multishot |
| `d3:wave-of-light` | https://us.diablo3.blizzard.com/en-us/class/monk/active/wave-of-light |
| `d3:orb` | https://eu.diablo3.blizzard.com/en-gb/item/orb/ |
| `d3:wand` | https://eu.diablo3.blizzard.com/en-gb/item/wand/ |
| `d3:boots` | https://eu.diablo3.blizzard.com/en-gb/item/boots/ |
| `d3:belt` | https://eu.diablo3.blizzard.com/en-gb/item/belt/ |
| `d3:kanai` | https://maxroll.gg/d3/resources/kanais-cube |
| `d3:proc` | https://us.forums.blizzard.com/en/d3/t/proc-coefficients-the-lie-of-omission/20197 ; https://maxroll.gg/d3/resources/area-damage-explained |
| `d3:elective` | https://blizzardwatch.com/2019/12/06/diablo-4-elective-mode/ |
| `d4:Skills` | https://diablo4.wiki.fextralife.com/Skills |
| `d4:Fireball` | https://diablo4.wiki.fextralife.com/Fireball ; https://www.wowhead.com/diablo-4/skill/165023 |
| `d4:Codex` | https://diablo4.wiki.fextralife.com/Codex+of+Power |
| `d4:aspects` | https://diablo4.wiki.fextralife.com/Spiritborn_Legendary_Aspects ; …/Rogue_Legendary_Aspects ; …/Sorcerer_Legendary_Aspects |
| `d4:Gravitational` | https://diablo4.wiki.fextralife.com/Gravitational+Aspect |
| `d4:maxroll-stats` | https://maxroll.gg/d4/getting-started/stats-for-beginners |
| `d4:Stats` | https://diablo4.wiki.fextralife.com/Stats+and+Attributes ; https://www.purediablo.com/diablo4/Crowd_control |
| `d4:Runes` | https://diablo4.wiki.fextralife.com/Runes ; https://diablo4.wiki.fextralife.com/Ohm |
| `d4:Jah` | https://diablo4.wiki.fextralife.com/Jah |
| `d4:mein-mmo-runes` | https://mein-mmo.de/en/runes-rune-words-in-diablo-4-list-of-all-44-runes-and-what-they-do,1171023/ |
| `d4:Glyphs` | https://diablo4.wiki.fextralife.com/Glyphs |
| `d4:Spiritborn` | https://diablo4.wiki.fextralife.com/Spirit+Hall ; https://diablo4.wiki.fextralife.com/Spiritborn |
| `d4:horadric` | https://blizzardwatch.com/2025/05/23/d4-horadric-spell-system/ |
| `d4:rework` | https://diablobytes.com/diablo-iv/guides/skill-tree-rework/ ; https://us.forums.blizzard.com/en/d4/t/gginotes-unofficial-patch-notes-loh-30-update/246470 |
| `d4:seasons` | https://www.diablobytes.com/diablo-iv/seasons/season-7/ (also season-8 to season-15) |

---

## Appendix B. Hand-tagged random sample

Seed 20261115; 158 abilities after dropping two entries without text. Block IDs as in section 3; `(lob)` and `(aura)` mark
the normalisations of section 2.3; runtime costs are listed for completeness even though the coverage count ignores them.

| # | Game | Figure | Slot | Ability | Blocks |
|---|---|---|---|---|---|
| 0 | LoL | Kayle | E | Starfire Spellblade | `act.passive`, `trg.on_attack_hit`, `dmg.direct`, `del.attack`, `dmg.pct_hp` |
| 1 | LoL | Ambessa | P | Drakehound's Step | `act.passive`, `trg.on_cast`, `mob.dash`, `del.attack`, `st.buff`, `res.refund` |
| 2 | LoL | Olaf | W | Tough It Out | `del.self`, `st.buff`, `def.shield`, `cnd.hp` |
| 3 | LoL | Twitch | R | Spray and Pray | `del.self`, `st.buff`, `del.attack`, `hit.pierce` |
| 4 | LoL | Warwick | R | Infinite Duress | `mob.leap`, `cc.suppress`, `act.channel`, `dmg.direct`, `def.lifesteal` |
| 5 | LoL | Vayne | P | Night Hunter | `act.passive`, `mob.haste`, `cnd.facing` |
| 6 | LoL | Talon | Q | Noxian Diplomacy | `del.target_enemy`, `dmg.direct`, `mob.dash`, `cnd.distance`, `trg.on_kill`, `cd.reduce`, `def.heal` |
| 7 | LoL | Ziggs | E | Hexplosive Minefield | `wld.trap`, `dmg.direct`, `cc.slow` |
| 8 | LoL | Singed | R | Insanity Potion | `del.self`, `st.buff`, `frm.empower`, `st.heal_reduction` |
| 9 | LoL | Fiddlesticks | P | A Harmless Scarecrow | `act.passive`, `wld.sensor`, `wld.decoy` |
| 10 | LoL | Lillia | P | Dream-Laden Bough | `act.passive`, `trg.on_attack_hit`, `dmg.dot`, `dmg.pct_hp` |
| 11 | LoL | Galio | Q | Winds of War | `del.line`, `hit.projectile_interaction`, `wld.zone`, `dmg.direct`, `dmg.dot`, `dmg.pct_hp` |
| 12 | LoL | Twisted Fate | R | Destiny | `del.global`, `vis.reveal`, `act.recast`, `mob.teleport` |
| 13 | LoL | Twitch | E | Contaminate | `del.nova`, `stk.stack`, `stk.stack(consume)`, `dmg.direct` |
| 14 | LoL | Xin Zhao | E | Audacious Charge | `del.target_enemy`, `mob.dash`, `del.nova`, `dmg.direct`, `cc.slow`, `st.buff`, `cnd.target_status` |
| 15 | LoL | Yunara | R | Transcend One's Self | `del.self`, `frm.empower` |
| 16 | LoL | Neeko | E | Tangle-Barbs | `del.line`, `hit.pierce`, `cc.root`, `dmg.direct`, `hit.mutate` |
| 17 | LoL | Sona | E | Song of Celerity | `wld.zone(aura)`, `mob.haste` |
| 18 | LoL | Gnar | Q | Boomerang Throw / Boulder Toss | `del.line`, `hit.pierce`, `hit.return`, `cc.slow`, `dmg.direct`, `wld.pickup`, `cd.reduce`, `frm.kit_swap` |
| 19 | LoL | Vi | E | Relentless Force | `del.attack`, `del.cone`, `act.charges`, `dmg.direct` |
| 20 | LoL | Briar | W | Blood Frenzy / Snack Attack | `mob.leap`, `st.buff`, `del.attack`, `act.recast`, `def.heal`, `msc.self_restriction` |
| 21 | LoL | Aphelios | W | Phase | `frm.kit_swap` |
| 22 | LoL | Janna | P | Tailwind | `act.passive`, `mob.haste`, `cnd.facing`, `trg.on_attack_hit`, `dmg.direct` |
| 23 | LoL | Rakan | E | Battle Dance | `del.target_ally`, `mob.dash`, `def.shield`, `act.recast` |
| 24 | LoL | Tristana | E | Explosive Charge | `act.passive`, `trg.on_kill`, `del.nova`, `del.target_enemy`, `dmg.direct`, `stk.stack(mark)`, `stk.stack`, `del.delay` |
| 25 | LoL | Garen | Q | Decisive Strike | `def.cleanse`, `mob.haste`, `del.attack`, `cc.silence`, `dmg.direct` |
| 26 | LoL | Elise | E | Cocoon / Rappel | `del.line`, `cc.stun`, `vis.reveal`, `frm.kit_swap`, `def.untargetable`, `mob.leap`, `del.target_enemy` |
| 27 | LoL | Blitzcrank | P | Mana Barrier | `act.passive`, `trg.low_health`, `def.shield` |
| 28 | LoL | Rengar | Q | Savagery | `del.attack`, `dmg.direct`, `st.buff`, `res.meter` |
| 29 | LoL | Poppy | Q | Hammer Shock | `del.line_area`, `dmg.direct`, `dmg.pct_hp`, `wld.zone`, `cc.slow`, `del.delay` |
| 30 | LoL | Ezreal | W | Essence Flux | `del.line`, `stk.stack(mark)`, `stk.stack(consume)`, `dmg.direct`, `res.refund` |
| 31 | LoL | Rakan | P | Fey Feathers | `act.passive`, `trg.periodic`, `def.shield` |
| 32 | LoL | Zeri | R | Lightning Crash | `del.nova`, `dmg.direct`, `st.buff`, `stk.stack`, `frm.empower`, `del.chain` |
| 33 | LoL | Xin Zhao | W | Wind Becomes Lightning | `del.cone`, `del.line_area`, `dmg.direct`, `cc.slow`, `stk.stack(mark)` |
| 34 | LoL | Urgot | E | Disdain | `mob.dash`, `def.shield`, `cc.stun`, `cc.throw`, `dmg.direct` |
| 35 | LoL | K'Sante | R | All Out | `del.target_enemy`, `cc.knockback`, `mob.terrain_pass`, `mob.dash`, `frm.empower`, `st.buff` |
| 36 | LoL | LeBlanc | E | Ethereal Chains | `del.line`, `cc.tether`, `cnd.time_in_state`, `cc.root`, `dmg.direct`, `vis.reveal` |
| 37 | LoL | Xerath | Q | Arcanopulse | `act.charge_up`, `del.beam`, `hit.pierce`, `dmg.direct` |
| 38 | LoL | Dr. Mundo | Q | Infected Bonesaw | `del.line`, `dmg.pct_hp`, `cc.slow`, `def.heal`, `res.health_cost` |
| 39 | LoL | Locke | E | Ashen Pursuit | `mob.blink`, `del.nova`, `dmg.direct`, `del.attack`, `mob.dash`, `stk.stack(consume)` |
| 40 | LoL | Nilah | W | Jubilant Veil | `del.self`, `mob.haste`, `def.evasion`, `def.damage_reduction`, `msc.spread` |
| 41 | LoL | Lucian | P | Lightslinger | `act.passive`, `trg.on_cast`, `del.attack`, `trg.ally_event`, `dmg.direct` |
| 42 | LoL | Fizz | R | Chum the Waters | `del.line`, `hit.stick`, `del.delay`, `cc.airborne`, `cc.knockback`, `cc.slow`, `del.circle`, `dmg.direct`, `dmg.distance` |
| 43 | LoL | Rengar | W | Battle Roar | `del.nova`, `dmg.direct`, `def.heal`, `def.cleanse`, `res.meter` |
| 44 | LoL | Annie | R | Summon: Tibbers | `del.circle`, `dmg.direct`, `wld.pet`, `dmg.dot` |
| 45 | LoL | Sivir | P | Fleet of Foot | `act.passive`, `trg.on_attack_hit`, `mob.haste` |
| 46 | LoL | Mordekaiser | R | Realm of Death | `del.target_enemy`, `cc.banish`, `res.stat_steal`, `trg.on_kill` |
| 47 | LoL | Ahri | E | Charm | `del.line`, `cc.charm`, `dmg.direct` |
| 48 | LoL | Lissandra | E | Glacial Path | `del.line`, `hit.pierce`, `dmg.direct`, `act.recast`, `mob.blink` |
| 49 | LoL | Rumble | E | Electro Harpoon | `del.line`, `dmg.direct`, `cc.slow`, `st.debuff`, `act.charges`, `res.meter` |
| 50 | LoL | Kayle | Q | Radiant Blast | `del.line`, `dmg.direct`, `cc.slow`, `st.debuff` |
| 51 | LoL | Xayah | R | Featherstorm | `mob.leap`, `def.untargetable`, `del.cone`, `dmg.direct`, `wld.pickup` |
| 52 | LoL | Volibear | E | Sky Splitter | `del.circle`, `del.delay`, `dmg.pct_hp`, `cc.slow`, `def.shield`, `cnd.position` |
| 53 | LoL | Kled | W | Violent Tendencies | `act.passive`, `trg.on_attack_hit`, `st.buff`, `trg.every_nth`, `dmg.pct_hp` |
| 54 | LoL | Shen | E | Shadow Dash | `mob.dash`, `hit.pierce`, `cc.taunt`, `dmg.direct`, `res.refund` |
| 55 | LoL | Lillia | Q | Blooming Blows | `act.passive`, `trg.on_attack_hit`, `mob.haste`, `stk.stack`, `del.nova`, `dmg.direct`, `dmg.true`, `del.ring` |
| 56 | LoL | Lux | E | Lucent Singularity | `del.circle`, `wld.zone`, `cc.slow`, `vis.reveal`, `act.recast`, `dmg.direct` |
| 57 | LoL | Zaahen | E | Aureate Rush | `mob.dash`, `del.nova`, `del.ring`, `dmg.direct`, `dmg.pct_hp` |
| 58 | LoL | Kled | E | Jousting | `mob.dash`, `hit.pierce`, `dmg.direct`, `act.recast`, `mob.haste` |
| 59 | LoL | Brand | R | Pyroclasm | `del.target_enemy`, `del.chain`, `dmg.direct`, `cnd.target_status`, `cc.slow` |
| 60 | Dota | Ring Master | 2 | Impalement Arts | `del.line`, `dmg.direct`, `cc.slow`, `dmg.dot`, `dmg.pct_hp` |
| 61 | Dota | Queen of Pain | 1 | Blink | `mob.blink` |
| 62 | Dota | Sven | 3 | God's Strength | `del.self`, `st.buff` |
| 63 | Dota | Earthshaker | 1 | Enchant Totem | `del.attack`, `st.buff`, `dmg.direct` |
| 64 | Dota | Invoker | 1 | Wex | `act.passive`, `st.buff`, `frm.combine` |
| 65 | Dota | Techies | 1 | Reactive Tazer | `del.target_ally`, `mob.haste`, `trg.on_damage_taken`, `cc.disarm`, `dmg.direct`, `act.recast`, `del.delay`, `del.nova` |
| 66 | Dota | Sven | 1 | Great Cleave | `act.passive`, `trg.on_attack_hit`, `del.cone` |
| 67 | Dota | Shadow Demon | 4 | Demonic Cleanse | `del.target_ally`, `def.cleanse`, `def.heal`, `del.delay` |
| 68 | Dota | Oracle | 5 | False Promise | `del.target_ally`, `def.delay_damage`, `def.cleanse` |
| 69 | Dota | Lone Druid | 1 | Spirit Link | `act.passive`, `mob.haste`, `def.lifesteal`, `def.share_damage(shared lifesteal)` |
| 70 | Dota | Weaver | 2 | Geminate Attack | `act.passive`, `del.attack`, `hit.multi` |
| 71 | Dota | Ring Master | 5 | Crack | dropped (no usable text) |
| 72 | Dota | Medusa | 0 | Split Shot | `act.passive`, `del.attack`, `hit.multi` |
| 73 | Dota | Kunkka | 0 | Torrent | `del.circle`, `del.delay`, `cc.airborne`, `dmg.direct`, `cc.slow` |
| 74 | Dota | Phantom Assassin | 2 | Blur | `del.self`, `vis.stealth`, `mob.haste`, `def.disjoint` |
| 75 | Dota | Windranger | 3 | Gale Force | `del.vector`, `del.circle`, `cc.knockback` |
| 76 | Dota | Clinkz | 4 | Burning Army | `del.line_area`, `wld.turret` |
| 77 | Dota | Terrorblade | 3 | Demon Zeal | `res.health_cost`, `st.buff`, `mob.haste`, `def.heal` |
| 78 | Dota | Viper | 1 | Nethertoxin | `del.circle`, `wld.zone`, `dmg.dot`, `cnd.time_in_state`, `cc.fire_rate_slow` |
| 79 | Dota | Earth Spirit | 1 | Rolling Boulder | `mob.dash`, `cc.stun`, `dmg.direct`, `wld.anchor`, `del.delay` |
| 80 | Dota | Jakiro | 0 | Dual Breath | `del.cone`, `cc.slow`, `dmg.dot` |
| 81 | Dota | Arc Warden | 1 | Magnetic Field | `del.circle`, `wld.zone`, `st.buff`, `def.evasion`, `cnd.position` |
| 82 | Dota | Anti-Mage | 1 | Blink | `mob.blink` |
| 83 | Dota | Crystal Maiden | 1 | Frostbite | `del.target_enemy`, `cc.root`, `cc.disarm`, `dmg.dot` |
| 84 | Dota | Dragon Knight | 1 | Dragon Tail | `del.target_enemy`, `cc.stun`, `dmg.direct`, `del.nova` |
| 85 | Dota | Lina | 3 | Flame Cloak | `del.self`, `mob.terrain_pass`, `st.buff`, `stk.stack` |
| 86 | Dota | Omniknight | 0 | Purification | `del.target_ally`, `def.heal`, `del.nova`, `dmg.direct` |
| 87 | Dota | Pangolier | 7 | Fortune Favors the Bold | `act.passive`, `msc.random` |
| 88 | Dota | Nature's Prophet | 2 | Nature's Call | `del.circle`, `wld.convert_terrain`, `wld.pet` |
| 89 | Dota | Oracle | 6 | Prognosticate | dropped (no usable text) |
| 90 | Dota | Shadow Shaman | 4 | Urnaconda | `del.circle`, `dmg.direct`, `wld.turret` |
| 91 | Dota | Tusk | 4 | Walrus Kick | `del.vector`, `del.target_enemy`, `cc.knockback`, `cc.stun`, `cc.slow`, `dmg.direct`, `cc.throw`, `cd.reduce` |
| 92 | Dota | Underlord | 0 | Firestorm | `del.circle`, `wld.zone`, `dmg.direct`, `dmg.dot`, `dmg.pct_hp` |
| 93 | Dota | Grimstroke | 5 | Ink Trail | `act.passive`, `trg.on_attack_hit`, `vis.reveal`, `st.debuff` |
| 94 | Dota | Slardar | 2 | Bash of the Deep | `act.passive`, `trg.every_nth`, `cc.stun`, `dmg.direct` |
| 95 | Dota | Omniknight | 3 | Degen Aura | `act.passive`, `wld.zone(aura)`, `cc.slow` |
| 96 | Dota | Slardar | 1 | Slithereen Crush | `del.nova`, `cc.stun`, `cc.slow`, `dmg.direct`, `wld.zone` |
| 97 | Dota | Phoenix | 8 | Stop Sun Ray | `act.toggle` |
| 98 | Dota | Medusa | 2 | Gorgon's Grasp | `del.circle`, `del.delay`, `cc.root`, `dmg.dot`, `vis.reveal` |
| 99 | Dota | Medusa | 5 | Stone Gaze | `del.nova`, `cnd.facing`, `cc.slow`, `cc.fire_rate_slow`, `cnd.time_in_state`, `cc.stun`, `st.vulnerable` |
| 100 | Dota | Witch Doctor | 1 | Voodoo Restoration | `act.toggle`, `wld.zone(aura)`, `def.heal` |
| 101 | Dota | Night Stalker | 0 | Void | `del.target_enemy`, `dmg.direct`, `cc.slow`, `cnd.time_in_state`, `cc.stun` |
| 102 | Dota | Visage | 3 | Stone Form | `msc.control_summon`, `del.circle`, `cc.stun`, `dmg.direct`, `def.invulnerable`, `def.heal` |
| 103 | Dota | Doom | 0 | Devour | `del.target_enemy`, `dmg.execute`, `frm.copy`, `res.economy` |
| 104 | Dota | Zeus | 6 | Static Field | `act.passive`, `trg.on_attack_hit`, `dmg.pct_hp` |
| 105 | OW | Wrecking Ball | 2 | Roll | `frm.kit_swap`, `mob.haste` |
| 106 | OW | Tracer | 2 | Recall | `def.rewind`, `mob.return` |
| 107 | OW | Reinhardt | 4 | Earthshatter | `del.cone`, `cc.stun`, `dmg.direct` |
| 108 | OW | Mercy | 1 | Caduceus Blaster | `(primary weapon)` |
| 109 | OW | Doomfist | 2 | Seismic Slam | `mob.leap`, `del.nova`, `dmg.direct` |
| 110 | OW | Shion | 2 | Joyride | `mob.haste`, `act.recast`, `del.line`, `cc.throw` |
| 111 | OW | D.Va | 1 | Light Gun | `(primary weapon)` |
| 112 | OW | Brigitte | 3 | Barrier Shield | `act.channel`, `def.barrier`, `cnd.facing` |
| 113 | OW | Sojourn | 1 | Power Slide | `mob.dash`, `act.recast`, `mob.leap` |
| 114 | OW | Symmetra | 3 | Photon Barrier | `def.barrier` |
| 115 | OW | Hazard | 2 | Violent Leap | `mob.leap`, `act.recast`, `del.cone`, `cc.knockback`, `dmg.direct` |
| 116 | OW | Emre | 1 | Cyber Frag | `del.circle(lob)`, `del.delay`, `del.circle`, `dmg.direct` |
| 117 | OW | Junker Queen | 2 | Carnage | `del.cone`, `dmg.dot`, `cd.reduce` |
| 118 | OW | Hazard | 4 | Downpour | `del.circle`, `cc.root`, `dmg.direct` |
| 119 | OW | Lifeweaver | 5 | Tree of Life | `wld.zone`, `trg.periodic`, `def.heal` |
| 120 | OW | Zarya | 1 | Particle Barrier | `del.self`, `def.shield`, `res.meter` |
| 121 | OW | Ashe | 3 | B.O.B. | `wld.pet`, `mob.dash`, `cc.airborne`, `dmg.direct` |
| 122 | OW | Soldier: 76 | 3 | Helix Rockets | `del.line`, `del.circle`, `dmg.direct` |
| 123 | OW | Zarya | 3 | Graviton Surge | `del.line`, `del.circle`, `cc.pull`, `dmg.dot` |
| 124 | OW | Mauga | 3 | Cage Fight | `wld.enclosure` |
| 125 | OW | Illari | 1 | Captive Sun | `del.line`, `cc.slow`, `stk.stack(mark)`, `stk.stack(threshold)`, `dmg.direct` |
| 126 | OW | Roadhog | 3 | Take a Breather | `del.self`, `def.heal`, `def.damage_reduction`, `act.channel` |
| 127 | OW | Illari | 3 | Outburst | `mob.dash`, `cc.knockback`, `act.charges` |
| 128 | OW | Anran | 1 | Fan the Flames | `del.cone`, `st.vulnerable`, `cnd.target_status` |
| 129 | OW | Reaper | 3 | Death Blossom | `del.nova`, `act.channel`, `dmg.direct` |
| 130 | OW | Pharah | 3 | Concussive Blast | `del.line`, `del.circle`, `cc.knockback` |
| 131 | OW | Soldier: 76 | 2 | Biotic Field | `wld.zone`, `def.heal` |
| 132 | OW | Brigitte | 1 | Repair Pack | `del.target_ally`, `def.heal` |
| 133 | OW | Wrecking Ball | 1 | Grappling Claw | `mob.grapple`, `cc.knockback`, `dmg.direct` |
| 134 | OW | Baptiste | 4 | Exo Boots | `act.charge_up`, `mob.leap` |
| 135 | Val | Harbor | Grenade | Storm Surge | `del.circle(lob)`, `del.circle`, `cc.nearsight`, `cc.slow` |
| 136 | Val | Viper | Ability2 | Toxic Screen | `del.line_area`, `act.toggle`, `wld.smoke`, `st.debuff`, `res.meter` |
| 137 | Val | Gekko | Passive | Globule | `wld.pickup`, `act.charges`, `cd.reduce` |
| 138 | Val | KAY/O | Ability2 | ZERO/point | `del.circle(lob)`, `del.nova`, `cc.silence` |
| 139 | Val | Deadlock | Ultimate | Annihilation | `del.line`, `cc.suppress`, `cc.pull`, `dmg.execute` |
| 140 | Val | Jett | Passive | Drift | `act.passive`, `mob.vertical` |
| 141 | Val | Harbor | Ability2 | Cove | `del.circle`, `wld.smoke`, `def.barrier` |
| 142 | Val | Neon | Passive | Battery | `act.passive`, `res.meter` |
| 143 | Val | Miks | Grenade | M-pulse | `del.circle(lob)`, `act.toggle`, `trg.periodic`, `del.nova`, `cc.stun`, `def.heal` |
| 144 | Val | Omen | Ultimate | From the Shadows | `del.global`, `mob.teleport`, `wld.decoy` |
| 145 | Val | Reyna | Grenade | Leer | `del.line`, `del.delay`, `cc.nearsight`, `cnd.facing` |
| 146 | Val | Breach | Grenade | Aftershock | `del.circle`, `del.delay`, `trg.periodic`, `dmg.direct` |
| 147 | Val | Tejo | Ultimate | Armageddon | `del.global`, `del.vector`, `dmg.direct`, `del.delay` |
| 148 | Val | Killjoy | Ability1 | ALARMBOT | `wld.trap`, `vis.stealth`, `st.vulnerable`, `dmg.direct`, `wld.pickup` |
| 149 | Val | Veto | Grenade | Crosscut | `wld.anchor`, `mob.teleport` |
| 150 | Val | Viper | Ability1 | Poison Cloud | `del.circle(lob)`, `wld.smoke`, `st.debuff`, `act.toggle`, `res.meter`, `wld.pickup` |
| 151 | Val | Gekko | Grenade | Mosh Pit | `del.circle(lob)`, `wld.zone`, `dmg.dot`, `del.delay`, `wld.pickup` |
| 152 | Val | Sova | Ability1 | Shock Bolt | `del.line`, `act.charge_up`, `hit.bounce`, `del.circle`, `dmg.direct` |
| 153 | Val | KAY/O | Grenade | FRAG/ment | `del.circle(lob)`, `wld.zone`, `dmg.direct` |
| 154 | Val | Deadlock | Grenade | Barrier Mesh | `del.circle(lob)`, `wld.wall`, `del.delay` |
| 155 | Val | Iso | Ability2 | Double Tap | `del.self`, `def.block_instances` |
| 156 | Val | Gekko | Ultimate | Thrash | `wld.pet`, `msc.control_summon`, `mob.dash`, `cc.stun`, `del.nova`, `wld.pickup` |
| 157 | Val | Viper | Passive | Toxin | `act.passive`, `st.debuff`, `res.meter` |
| 158 | Val | Waylay | Ability1 | Lightspeed | `mob.dash`, `act.charges`, `mob.leap` |
| 159 | Val | Jett | Ultimate | Blade Storm | `del.line`, `act.charges`, `cd.reset_on_kill`, `trg.on_kill`, `dmg.direct` |

## Appendix C. Keyword frequency over all 2,049 abilities

Share of abilities (ab) and share of figures with at least one such ability (fig), per game, from the regular-expression
tagger of section 2.4. Read with the precision and recall figures given there; several rows are noisy. Tag names are the
tagger's own, close to the block IDs.

| Tag | LoL ab / fig | Dota ab / fig | OW ab / fig | Val ab / fig | All ab |
|---|---|---|---|---|---|
| `def.heal` | 27 % / 74 % | 14 % / 50 % | 22 % / 61 % | 5 % / 20 % | 19.9 % |
| `cc.slow` | 23 % / 79 % | 20 % / 72 % | 4 % / 20 % | 8 % / 27 % | 18.4 % |
| `del.unit_target` | 13 % / 51 % | 31 % / 89 % | 1 % / 6 % | 1 % / 3 % | 17.5 % |
| `act.passive` | 20 % / 100 % | 23 % / 94 % | 0 % / 0 % | 0 % / 0 % | 17.1 % |
| `del.ground_area` | 14 % / 50 % | 11 % / 44 % | 5 % / 24 % | 40 % / 93 % | 13.5 % |
| `del.projectile_line` | 20 % / 67 % | 5 % / 27 % | 8 % / 37 % | 12 % / 43 % | 12.4 % |
| `st.buff` | 15 % / 55 % | 14 % / 58 % | 2 % / 9 % | 0 % / 0 % | 11.8 % |
| `del.self_area` | 18 % / 64 % | 6 % / 32 % | 4 % / 19 % | 2 % / 7 % | 10.8 % |
| `def.shield` | 14 % / 51 % | 8 % / 39 % | 8 % / 28 % | 5 % / 17 % | 10.5 % |
| `dmg.dot` | 9 % / 34 % | 11 % / 48 % | 4 % / 13 % | 4 % / 13 % | 8.7 % |
| `cc.stun` | 9 % / 35 % | 11 % / 50 % | 1 % / 6 % | 8 % / 30 % | 8.5 % |
| `trg.on_hit` | 14 % / 60 % | 5 % / 32 % | 0 % / 0 % | 0 % / 0 % | 8.1 % |
| `mob.dash` | 12 % / 42 % | 2 % / 10 % | 7 % / 31 % | 4 % / 17 % | 7.0 % |
| `res.meter` | 9 % / 29 % | 4 % / 22 % | 8 % / 28 % | 6 % / 13 % | 6.9 % |
| `hit.pierce` | 12 % / 47 % | 2 % / 13 % | 3 % / 15 % | 2 % / 7 % | 6.5 % |
| `del.ally_target` | 7 % / 24 % | 7 % / 31 % | 5 % / 20 % | 1 % / 3 % | 6.2 % |
| `act.recast` | 11 % / 42 % | 0 % / 0 % | 1 % / 7 % | 20 % / 63 % | 6.1 % |
| `stk.stacks` | 9 % / 31 % | 6 % / 28 % | 0 % / 0 % | 0 % / 0 % | 5.9 % |
| `cc.pull` | 6 % / 23 % | 4 % / 17 % | 3 % / 15 % | 8 % / 30 % | 5.0 % |
| `mob.leap` | 7 % / 28 % | 2 % / 12 % | 8 % / 31 % | 1 % / 3 % | 4.9 % |
| `act.charges` | 7 % / 28 % | 2 % / 13 % | 6 % / 30 % | 1 % / 3 % | 4.8 % |
| `sum.unit` | 5 % / 18 % | 5 % / 27 % | 1 % / 6 % | 4 % / 17 % | 4.7 % |
| `mob.haste` | 6 % / 28 % | 4 % / 24 % | 1 % / 6 % | 4 % / 17 % | 4.6 % |
| `frm.transform` | 5 % / 15 % | 4 % / 13 % | 3 % / 11 % | 7 % / 23 % | 4.5 % |
| `msc.facing` | 5 % / 23 % | 5 % / 24 % | 4 % / 17 % | 0 % / 0 % | 4.5 % |
| `vis.stealth` | 4 % / 17 % | 4 % / 20 % | 1 % / 4 % | 8 % / 27 % | 4.0 % |
| `vis.reveal` | 6 % / 24 % | 2 % / 13 % | 1 % / 4 % | 6 % / 17 % | 3.9 % |
| `cc.root` | 6 % / 28 % | 2 % / 14 % | 1 % / 4 % | 0 % / 0 % | 3.7 % |
| `cc.ground` | 5 % / 20 % | 3 % / 14 % | 2 % / 11 % | 0 % / 0 % | 3.6 % |
| `act.channel` | 3 % / 14 % | 5 % / 26 % | 1 % / 4 % | 3 % / 10 % | 3.5 % |
| `sum.wall` | 5 % / 21 % | 1 % / 6 % | 3 % / 13 % | 8 % / 27 % | 3.4 % |
| `cc.knockback` | 4 % / 19 % | 2 % / 10 % | 5 % / 26 % | 2 % / 7 % | 3.4 % |
| `cd.reduce_reset` | 6 % / 29 % | 1 % / 6 % | 1 % / 4 % | 2 % / 7 % | 3.2 % |
| `dmg.true` | 3 % / 16 % | 4 % / 17 % | 0 % / 0 % | 0 % / 0 % | 3.0 % |
| `trg.low_health` | 7 % / 29 % | 1 % / 3 % | 0 % / 0 % | 0 % / 0 % | 3.0 % |
| `mob.blink` | 3 % / 13 % | 3 % / 15 % | 2 % / 11 % | 4 % / 13 % | 2.9 % |
| `stk.consume` | 4 % / 18 % | 1 % / 4 % | 3 % / 13 % | 4 % / 17 % | 2.9 % |
| `sum.zone` | 4 % / 16 % | 1 % / 7 % | 2 % / 9 % | 8 % / 30 % | 2.8 % |
| `del.weapon` | 0 % / 0 % | 0 % / 0 % | 20 % / 100 % | 0 % / 0 % | 2.6 % |
| `st.mark` | 4 % / 16 % | 1 % / 3 % | 0 % / 2 % | 5 % / 17 % | 2.5 % |
| `cc.airborne` | 6 % / 25 % | 0 % / 0 % | 0 % / 2 % | 1 % / 3 % | 2.5 % |
| `dmg.pct_hp` | 5 % / 25 % | 1 % / 3 % | 0 % / 0 % | 0 % / 0 % | 2.5 % |
| `sum.clone` | 1 % / 6 % | 4 % / 15 % | 1 % / 7 % | 1 % / 3 % | 2.3 % |
| `def.lifesteal` | 2 % / 9 % | 3 % / 15 % | 0 % / 0 % | 0 % / 0 % | 2.2 % |
| `del.chain` | 3 % / 12 % | 1 % / 7 % | 1 % / 6 % | 4 % / 13 % | 2.1 % |
| `def.cleanse` | 1 % / 3 % | 4 % / 21 % | 0 % / 2 % | 0 % / 0 % | 2.0 % |
| `cc.silence` | 2 % / 7 % | 2 % / 12 % | 1 % / 2 % | 3 % / 10 % | 1.9 % |
| `trg.on_kill` | 3 % / 14 % | 1 % / 4 % | 0 % / 0 % | 3 % / 13 % | 1.8 % |
| `act.charge_up` | 2 % / 12 % | 1 % / 6 % | 3 % / 15 % | 0 % / 0 % | 1.8 % |
| `act.toggle` | 2 % / 6 % | 2 % / 6 % | 1 % / 7 % | 2 % / 10 % | 1.8 % |
| `st.vulnerable` | 1 % / 4 % | 3 % / 15 % | 1 % / 4 % | 3 % / 13 % | 1.8 % |
| `sum.smoke` | 1 % / 4 % | 1 % / 6 % | 0 % / 0 % | 14 % / 40 % | 1.7 % |
| `sum.trap` | 2 % / 8 % | 1 % / 6 % | 2 % / 7 % | 2 % / 7 % | 1.7 % |
| `stk.permanent` | 2 % / 7 % | 2 % / 13 % | 0 % / 0 % | 1 % / 3 % | 1.5 % |
| `sum.turret` | 2 % / 8 % | 1 % / 6 % | 1 % / 4 % | 1 % / 3 % | 1.5 % |
| `def.untargetable` | 3 % / 12 % | 1 % / 5 % | 0 % / 0 % | 0 % / 0 % | 1.5 % |
| `del.beam_instant` | 1 % / 6 % | 1 % / 4 % | 3 % / 13 % | 1 % / 3 % | 1.4 % |
| `trg.chance` | 0 % / 1 % | 3 % / 17 % | 0 % / 0 % | 0 % / 0 % | 1.3 % |
| `mob.return` | 1 % / 4 % | 1 % / 3 % | 0 % / 2 % | 8 % / 17 % | 1.3 % |
| `def.invuln` | 1 % / 3 % | 2 % / 11 % | 2 % / 11 % | 0 % / 0 % | 1.3 % |
| `del.cone` | 2 % / 10 % | 1 % / 6 % | 1 % / 4 % | 0 % / 0 % | 1.3 % |
| `sum.object_anchor` | 2 % / 5 % | 1 % / 3 % | 2 % / 9 % | 2 % / 7 % | 1.3 % |
| `def.dr` | 2 % / 8 % | 1 % / 6 % | 2 % / 9 % | 0 % / 0 % | 1.3 % |
| `cc.blind_nearsight` | 1 % / 4 % | 1 % / 5 % | 0 % / 0 % | 8 % / 33 % | 1.2 % |
| `cc.fear` | 2 % / 8 % | 1 % / 6 % | 0 % / 0 % | 0 % / 0 % | 1.2 % |
| `msc.attach` | 2 % / 7 % | 0 % / 2 % | 1 % / 6 % | 0 % / 0 % | 1.1 % |
| `del.global` | 1 % / 6 % | 2 % / 9 % | 0 % / 0 % | 0 % / 0 % | 1.1 % |
| `cc.banish` | 0 % / 2 % | 2 % / 6 % | 0 % / 2 % | 2 % / 3 % | 1.1 % |
| `del.vector` | 1 % / 7 % | 1 % / 9 % | 0 % / 0 % | 0 % / 0 % | 1.1 % |
| `st.debuff` | 1 % / 7 % | 1 % / 9 % | 0 % / 0 % | 0 % / 0 % | 1.1 % |
| `cc.disarm` | 0 % / 2 % | 2 % / 15 % | 0 % / 0 % | 1 % / 3 % | 1.1 % |
| `msc.wall_collide` | 2 % / 9 % | 0 % / 2 % | 1 % / 7 % | 0 % / 0 % | 1.1 % |
| `res.economy` | 1 % / 4 % | 2 % / 6 % | 0 % / 0 % | 0 % / 0 % | 1.0 % |
| `act.autocast` | 0 % / 0 % | 3 % / 16 % | 0 % / 0 % | 0 % / 0 % | 1.0 % |
| `msc.ally_move` | 1 % / 6 % | 1 % / 5 % | 1 % / 4 % | 0 % / 0 % | 0.9 % |
| `frm.steal` | 1 % / 2 % | 1 % / 5 % | 0 % / 0 % | 4 % / 17 % | 0.9 % |
| `dmg.execute` | 2 % / 8 % | 0 % / 2 % | 0 % / 0 % | 0 % / 0 % | 0.8 % |
| `dmg.distance` | 1 % / 7 % | 1 % / 4 % | 0 % / 0 % | 0 % / 0 % | 0.8 % |
| `trg.nth_attack` | 2 % / 8 % | 0 % / 2 % | 0 % / 0 % | 0 % / 0 % | 0.8 % |
| `cc.tether` | 0 % / 2 % | 1 % / 4 % | 0 % / 2 % | 2 % / 10 % | 0.8 % |
| `cc.break` | 1 % / 3 % | 1 % / 7 % | 0 % / 0 % | 0 % / 0 % | 0.7 % |
| `def.cc_immune` | 1 % / 3 % | 1 % / 5 % | 1 % / 4 % | 0 % / 0 % | 0.7 % |
| `def.proj_block` | 1 % / 3 % | 0 % / 1 % | 3 % / 13 % | 1 % / 3 % | 0.7 % |
| `def.reflect` | 0 % / 2 % | 1 % / 6 % | 1 % / 4 % | 0 % / 0 % | 0.7 % |
| `sum.portal` | 1 % / 4 % | 1 % / 2 % | 0 % / 2 % | 0 % / 0 % | 0.6 % |
| `sum.enclosure` | 1 % / 3 % | 1 % / 3 % | 0 % / 0 % | 1 % / 3 % | 0.5 % |
| `res.burn_steal` | 0 % / 1 % | 1 % / 7 % | 0 % / 0 % | 0 % / 0 % | 0.5 % |
| `def.revive` | 0 % / 2 % | 0 % / 2 % | 1 % / 4 % | 2 % / 7 % | 0.5 % |
| `mob.terrain` | 1 % / 5 % | 0 % / 1 % | 0 % / 0 % | 0 % / 0 % | 0.5 % |
| `cc.suppress` | 1 % / 3 % | 0 % / 0 % | 0 % / 0 % | 3 % / 10 % | 0.5 % |
| `trg.on_death` | 0 % / 2 % | 1 % / 4 % | 0 % / 2 % | 1 % / 3 % | 0.5 % |
| `trg.on_cast` | 1 % / 5 % | 0 % / 0 % | 0 % / 0 % | 0 % / 0 % | 0.4 % |
| `hit.return` | 1 % / 3 % | 0 % / 1 % | 0 % / 0 % | 0 % / 0 % | 0.3 % |
| `vis.remote_view` | 0 % / 1 % | 0 % / 0 % | 1 % / 4 % | 2 % / 7 % | 0.3 % |
| `cc.taunt` | 1 % / 3 % | 0 % / 2 % | 0 % / 0 % | 0 % / 0 % | 0.3 % |
| `cc.charm` | 0 % / 2 % | 0 % / 1 % | 0 % / 2 % | 0 % / 0 % | 0.3 % |
| `cc.polymorph` | 1 % / 2 % | 0 % / 1 % | 0 % / 0 % | 0 % / 0 % | 0.3 % |
| `st.heal_reduction` | 0 % / 2 % | 0 % / 0 % | 0 % / 2 % | 0 % / 0 % | 0.2 % |
| `cc.sleep` | 0 % / 1 % | 0 % / 1 % | 0 % / 2 % | 0 % / 0 % | 0.2 % |
| `vis.disguise` | 0 % / 1 % | 0 % / 1 % | 0 % / 0 % | 0 % / 0 % | 0.2 % |
| `trg.on_damage_taken` | 0 % / 1 % | 0 % / 2 % | 0 % / 0 % | 0 % / 0 % | 0.2 % |
| `cc.time_stop` | 0 % / 1 % | 0 % / 1 % | 0 % / 0 % | 0 % / 0 % | 0.1 % |
| `def.cant_die` | 0 % / 0 % | 0 % / 2 % | 0 % / 0 % | 0 % / 0 % | 0.1 % |
| `def.spellshield` | 0 % / 1 % | 0 % / 0 % | 0 % / 0 % | 0 % / 0 % | 0.0 % |
| `res.health_cost` | 0 % / 0 % | 0 % / 1 % | 0 % / 0 % | 0 % / 0 % | 0.0 % |
