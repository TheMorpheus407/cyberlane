# Maps

Layout proposals, drawn by `tools/design/draw_district.py` and `tools/design/draw_maps.py`. The `*_base.png`
files are label-free versions used as the layout reference when a map is painted in the game's style.

## District (4v4), layout v4

- One Core per team, in a base plaza that opens only onto the two lanes.
  The Core stands at the plaza's front, 13 m before the home area: a disc of 9 m around the spawn pads at the
  plaza's back, the only place where a team heals fast and shops. The same on Backstreet.
- Two lanes (top: solo, bottom: duo), two Defense Nodes per lane and team: an outer Node and an inner Node, the
  Gate.
- Jungle: per half two alley loops joined by a cross alley. Every path leads on; camps sit in pockets beside the
  paths. Two entrances from each half-lane, plus the trench.
- Trench: walkable link between both lanes through the middle of the map.

| Camp | Count per half | Reward (proposal) |
|---|---|---|
| Strays (decommissioned lane drones, white lights) | 3 | Credits |
| Disc swarm | 1 (top loop) | ESCORT: two discs follow the holder as Sensors, more vision, reveals hidden things |
| Scrap hounds | 1 (bottom loop) | BITE: basic attacks slow and burn |
| Feral vendor | 1 (top loop) | OVERCLOCK: resource regeneration and faster cooldowns |
| Relay (antenna mast, trench top) | shared | While held: team vision of the trench and extra Credit income |
| Wrecker (construction mech, trench bottom) | shared | The mech joins a lane for the team that took it |

Buffs drop as pickups, last a limited time and can be stolen. Values and timers belong to balancing.

Since milestone M5 all of them have rules: `packages/sim/README.md`, section "M5: neutral
objectives" (the rules as a player would hear them, the decisions taken where this table is silent, what each team
learns), values in `content/balance.json` under `camps`, `buffs` and `objectives`. In short: a buff lies at its camp's post for 30 s and lasts 120 s; the Relay is
held by standing at it and pays every member of the holding team; the Wrecker's mech joins the lane on which the
team that took it is furthest ahead.

## Backstreet (1v1 and 2v2)

One lane, three Defense Nodes per team destroyed in order, four side alleys that each run around one building
block and return to the lane, cover at the lane edges and in the alleys.

## Structures

- **Outer Node:** a plain tower (design: slim pylon with emitter ring).
- **Gate:** the innermost Node of each lane. Tower and inhibitor in one. While it is down, the enemy's drone waves
  on that lane are reinforced. After a few minutes it recharges and comes back online with reduced Integrity.
  It must look clearly heavier and more dangerous than an outer Node.
- **Core:** fires on enemies in range itself. Vulnerable only while at least one Gate is down; protected again
  once every Gate is back online. With both Gates down it fires more slowly.
- Backstreet uses the same model with three steps: outer Node, middle Node, Gate.

Timers, reinforcement and damage values belong to balancing.

## Models

- **Structures:** Node "halo pylon" (2.6 x 5.7 m), Gate "bastion with dial" (6.4 x 5.3 x 5.8 m), Core "petal vault"
  (8.4 x 8.4 x 7.8 m): `art/models/structures/`, table `art/models/structures_table.json`. What each one shows and
  how (owner, Integrity on sequenced lights, damaged, Gate down with a recharge dial, Core protected against
  vulnerable, aim and shot) and how they are made: `docs/pipeline/structures.md`. The first models under
  `art/models/{defense_node,gate,core}` stay until the client switches.
- **World kit:** 42 parts (floors, block edges and roofs, cover, camp pads and tells, Relay plinth, Wrecker site,
  base ring, shop, re-entry, three buff pickups, rim facades and signs): `art/world/kit/`, table
  `art/world/world_table.json`.
- Decided for lack of a rule, open to change: block height 1.0 m (client 0.8 m); structures face the camera with +Z;
  a Gate that is down shows its recharge on the dial from the first second; the dial doubles as the Gate's Integrity
  display while it is online; the Core's own light is dim while it is protected; pickups glow cool white and differ
  by silhouette, never by a team colour.
