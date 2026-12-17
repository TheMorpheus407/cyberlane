# What the set "first" reached

Written by `node port/oracle/coverage.ts --set first` from the recordings of `port/oracle/sets/first.json`; do not edit. A match reaches a thing when it happened in that match at least once. What no match reached is listed too: the recordings say nothing about it.

## The matches

| Match | Ticks | Game time | End | Commands | Events | Why it is in the set |
| --- | ---: | ---: | --- | ---: | ---: | --- |
| `district-4v4-default` | 37528 | 20:50 | winner A | 9393 | 15727 | the mode as shipped, to the end: lanes, jungle, structures, Gates, the Core; streams of a laner, a denier and a jungler |
| `district-4v4-human-default` | 50804 | 28:13 | winner B | 8071 | 21265 | the long command window (8 ticks) to the end |
| `backstreet-2v2-default` | 31735 | 17:37 | winner A | 4233 | 6417 | the mode's balance overrides to the end |
| `backstreet-1v1-default` | 31181 | 17:19 | winner B | 1855 | 6138 | the smallest match to the end |
| `district-4v4-builds` | 41521 | 23:04 | winner B | 12515 | 19247 | the eight builds of the league with the generic tactic, dodging included |
| `backstreet-2v2-builds-kit` | 28792 | 15:59 | winner A | 3834 | 7784 | builds cast by their hand-written kits |
| `district-4v4-scripts-1` | 51148 | 28:24 | winner A | 27292 | 26422 | eight example scripts in the script host, two of them in the jungle; a stream of each |
| `district-4v4-scripts-2` | 32621 | 18:07 | winner A | 17803 | 13812 | the other four script packages, the generic one playing a build it is handed |
| `backstreet-1v1-scripts` | 53245 | 29:34 | winner A | 6118 | 10605 | scripts with their 1v1 purchase orders (an upgrade that replaces a Program) |
| `backstreet-2v2-assists` | 50206 | 27:53 | winner B | 5698 | 11102 | the four assist scripts, each beside a bot that plays the hand's part |
| `district-4v4-catalogue-1` | 17701 | 9:50 | winner B | 5641 | 7882 | a part of the 87 Programs of the catalogue and the examples that cost up to 6000 Credits alone, three to a seat, bought and cast by the generic tactic; a balance patch gives the Credits and hardens the structures so the match lasts |
| `district-4v4-catalogue-2` | 25200 | 14:00 | stopped by the limit | 6779 | 11412 | a part of the 87 Programs of the catalogue and the examples that cost up to 6000 Credits alone, three to a seat, bought and cast by the generic tactic; a balance patch gives the Credits and hardens the structures so the match lasts |
| `district-4v4-catalogue-3` | 25200 | 14:00 | stopped by the limit | 8526 | 11902 | a part of the 87 Programs of the catalogue and the examples that cost up to 6000 Credits alone, three to a seat, bought and cast by the generic tactic; a balance patch gives the Credits and hardens the structures so the match lasts |
| `district-4v4-catalogue-4` | 17904 | 9:56 | winner A | 4499 | 7737 | a part of the 87 Programs of the catalogue and the examples that cost up to 6000 Credits alone, three to a seat, bought and cast by the generic tactic; a balance patch gives the Credits and hardens the structures so the match lasts |
| `district-4v4-catalogue-dear` | 25200 | 14:00 | stopped by the limit | 5812 | 11682 | the 6 Programs that cost more than that alone (up to 110155 Credits), in a match in which every seat starts with 150000 Credits and the structures are hardened to match |
| `district-4v4-blocks` | 20044 | 11:08 | winner A | 6730 | 9495 | 37 blocks that no Program of the catalogue or the examples contains (act.channel, cc.blind, cc.break, cc.charm, cc.disarm, cc.fear, cc.ground, cc.polymorph, cc.silence, cc.sleep, cc.suppress, cc.taunt, cc.tether, cnd.distance, cnd.facing, cnd.hp, cnd.isolation, cnd.line_of_sight, cnd.target_status, cnd.terrain, def.damage_reduction, def.evasion, def.health_floor, def.invulnerable, def.untargetable, hit.first, hit.return, mob.leap, mob.teleport, rch.cover, rch.damage_taken, rch.last_hit, rch.still, st.vulnerable, trg.chance, trg.on_death, wld.pickup), each in a Program that one step of the shop makes from a catalogue Program; not reachable that way: rch.catch |
| `backstreet-2v2-shoppers` | 12772 | 7:05 | winner B | 2002 | 2833 | two shoppers with a full purse walk every kind of shop step up and down, quote, sell, and send what must be refused; the commands of team B arrive inside the window, one and two ticks late |
| `backstreet-1v1-shopper` | 9763 | 5:25 | winner B | 855 | 1626 | a shopper with the purse the game ships with: steps it cannot pay, refunds, the end of a match it loses |
| `district-4v4-objectives` | 48024 | 26:40 | winner B | 10210 | 21117 | a long match with hard structures and two junglers a team: camps, buffs and their pickups, the Relay, the Wrecker and its mech |
| `district-4v4-human-mixed` | 21600 | 12:00 | stopped by the limit | 4154 | 9949 | builds, the other kits and default bots together in the long window (a mode played by hand runs no scripts), two seats with commands that arrive inside the window, stopped by the limit instead of ending |

Together: 632189 ticks, 186674 windows.

## Systems: functions of the game's sources that ran

From V8's function coverage of every recording process. A function counts as reached when any match entered it. Files of `packages/sim/src` first; the bots and the script host follow because the same recordings check them.

### packages/sim/src: 994 of 1056 named functions reached (94.1%), in 124 files

| File | Reached | Never entered |
| --- | ---: | --- |
| `content/rules.ts` | 9/9 |  |
| `content/statLimits.ts` | 5/5 |  |
| `context.ts` | 9/9 |  |
| `index.ts` | 0/0 |  |
| `math/hash.ts` | 7/7 |  |
| `math/prng.ts` | 3/3 |  |
| `math/trig.ts` | 3/3 |  |
| `pricing/pass.ts` | 22/24 | `hits`, `lifesteal` |
| `pricing/preview.ts` | 6/14 | `additionSteps`, `coefficient`, `describeAmount`, `describeValue`, `programCatalogue`, `provisional`, `standing`, `statEntries` |
| `pricing/price.ts` | 7/7 |  |
| `pricing/reference.ts` | 0/1 | `safeDistance` |
| `pricing/stats.ts` | 14/15 | `provisionalCoefficients` |
| `pricing/synergy.ts` | 5/5 |  |
| `programs/api.ts` | 18/19 | `classOf` |
| `programs/blockMeta.ts` | 2/2 |  |
| `programs/blocking.ts` | 3/3 |  |
| `programs/blocks/act.ts` | 15/16 | `value` |
| `programs/blocks/blind.ts` | 0/0 |  |
| `programs/blocks/bounce.ts` | 2/2 |  |
| `programs/blocks/break.ts` | 2/2 |  |
| `programs/blocks/cc.ts` | 26/28 | `resolve`, `silences` |
| `programs/blocks/chain.ts` | 5/5 |  |
| `programs/blocks/charm.ts` | 0/0 |  |
| `programs/blocks/cleanse.ts` | 2/2 |  |
| `programs/blocks/common.ts` | 36/36 |  |
| `programs/blocks/conditions.ts` | 19/21 | `hasAnyDebuff`, `hasStatusKind` |
| `programs/blocks/damageReduction.ts` | 3/3 |  |
| `programs/blocks/damageTaken.ts` | 1/1 |  |
| `programs/blocks/def.ts` | 15/16 | `resolve` |
| `programs/blocks/del.ts` | 22/23 | `resolve` |
| `programs/blocks/delArea.ts` | 14/14 |  |
| `programs/blocks/disarm.ts` | 0/0 |  |
| `programs/blocks/dmg.ts` | 11/11 |  |
| `programs/blocks/echo.ts` | 3/3 |  |
| `programs/blocks/evasion.ts` | 1/2 | `resolve` |
| `programs/blocks/fear.ts` | 0/0 |  |
| `programs/blocks/ground.ts` | 3/3 |  |
| `programs/blocks/healReduction.ts` | 2/2 |  |
| `programs/blocks/healthFloor.ts` | 1/2 | `resolve` |
| `programs/blocks/hit.ts` | 3/3 |  |
| `programs/blocks/interference.ts` | 10/11 | `resolve` |
| `programs/blocks/invulnerable.ts` | 2/2 |  |
| `programs/blocks/lifesteal.ts` | 2/2 |  |
| `programs/blocks/mob.ts` | 10/11 | `resolve` |
| `programs/blocks/mobility.ts` | 13/16 | `multiplicity`, `pulse`, `resolve` |
| `programs/blocks/obj.ts` | 7/7 |  |
| `programs/blocks/polymorph.ts` | 4/4 |  |
| `programs/blocks/projectileBlock.ts` | 2/2 |  |
| `programs/blocks/rch.ts` | 24/26 | `gain`, `rate` |
| `programs/blocks/signature.ts` | 18/20 | `pulse`, `resolve` |
| `programs/blocks/sleep.ts` | 4/4 |  |
| `programs/blocks/spellShield.ts` | 2/2 |  |
| `programs/blocks/split.ts` | 10/10 |  |
| `programs/blocks/stasis.ts` | 2/2 |  |
| `programs/blocks/stealth.ts` | 14/15 | `resolve` |
| `programs/blocks/stick.ts` | 2/2 |  |
| `programs/blocks/summons.ts` | 8/9 | `resolve` |
| `programs/blocks/suppress.ts` | 4/4 |  |
| `programs/blocks/taunt.ts` | 4/4 |  |
| `programs/blocks/terrain.ts` | 12/14 | `multiplicity`, `resolve` |
| `programs/blocks/tether.ts` | 3/3 |  |
| `programs/blocks/trg.ts` | 16/17 | `resolve` |
| `programs/blocks/triggers.ts` | 11/11 |  |
| `programs/blocks/untargetable.ts` | 2/2 |  |
| `programs/blocks/wld.ts` | 7/7 |  |
| `programs/casting.ts` | 10/10 |  |
| `programs/charges.ts` | 15/15 |  |
| `programs/derive.ts` | 3/3 |  |
| `programs/exec.ts` | 15/15 |  |
| `programs/interception.ts` | 3/3 |  |
| `programs/lineage.ts` | 0/1 | `lineageOf` |
| `programs/move.ts` | 5/5 |  |
| `programs/objects.ts` | 0/0 |  |
| `programs/projectiles.ts` | 9/9 |  |
| `programs/registry.ts` | 0/1 | `blockRegister` |
| `programs/runtime.ts` | 7/8 | `queueNode` |
| `programs/runtimeTypes.ts` | 2/2 |  |
| `programs/scaling.ts` | 19/19 |  |
| `programs/status.ts` | 9/9 |  |
| `programs/statusHooks.ts` | 11/12 | `consumeEvasion` |
| `programs/triggers.ts` | 13/13 |  |
| `programs/types.ts` | 0/0 |  |
| `programs/uptime.ts` | 8/9 | `observedUptimeTicks` |
| `programs/validate.ts` | 21/23 | `describeDomain`, `show` |
| `programs/zones.ts` | 10/10 |  |
| `shop/activations.ts` | 9/9 |  |
| `shop/format.ts` | 18/20 | `defaultStepSize`, `humanize` |
| `shop/index.ts` | 0/0 |  |
| `shop/modes.ts` | 6/6 |  |
| `shop/offers.ts` | 5/7 | `additionSteps`, `statEntries` |
| `shop/programSteps.ts` | 10/12 | `isStepBlockedBySellLock`, `programCatalogue` |
| `shop/scaling.ts` | 21/22 | `describeNodeValue` |
| `shop/shapes.ts` | 16/16 |  |
| `shop/tree.ts` | 15/15 |  |
| `systems/combat.ts` | 6/7 | `standsAlone` |
| `systems/commands.ts` | 9/11 | `applyAttackMove`, `resubmitEnvelope` |
| `systems/damage.ts` | 4/4 |  |
| `systems/death.ts` | 7/7 |  |
| `systems/droneAggro.ts` | 3/3 |  |
| `systems/drones.ts` | 10/12 | `routeLength`, `routeProgress` |
| `systems/economy.ts` | 3/4 | `teamEarned` |
| `systems/events.ts` | 11/11 |  |
| `systems/hashState.ts` | 7/7 |  |
| `systems/jungle.ts` | 4/5 | `acquireCommandedTarget` |
| `systems/movement.ts` | 15/15 |  |
| `systems/objectives.ts` | 18/18 |  |
| `systems/orders.ts` | 12/13 | `attackMoveStep` |
| `systems/respawn.ts` | 5/5 |  |
| `systems/sellLock.ts` | 11/11 |  |
| `systems/step.ts` | 2/3 | `refreshDerived` |
| `systems/structures.ts` | 5/5 |  |
| `systems/summons.ts` | 2/2 |  |
| `systems/swing.ts` | 2/2 |  |
| `systems/targeting.ts` | 4/4 |  |
| `systems/transaction.ts` | 18/20 | `buildPrice`, `explainBuild` |
| `systems/vision.ts` | 19/19 |  |
| `types.ts` | 0/0 |  |
| `view/entityView.ts` | 14/14 |  |
| `view/view.ts` | 7/7 |  |
| `world/entity.ts` | 16/16 |  |
| `world/grid.ts` | 14/14 |  |
| `world/pathfind.ts` | 7/8 | `pathLength` |
| `world/spatial.ts` | 6/6 |  |
| `world/world.ts` | 1/1 |  |

### packages/botclient/src: 111 of 115 named functions reached (96.5%), in 16 files

| File | Reached | Never entered |
| --- | ---: | --- |
| `analyse.ts` | 4/4 |  |
| `bots/builder.ts` | 1/2 | `createDodgeOnly` |
| `bots/denier.ts` | 2/2 |  |
| `bots/jungler.ts` | 9/9 |  |
| `bots/laner.ts` | 2/2 |  |
| `brain.ts` | 7/7 |  |
| `builds.ts` | 1/1 |  |
| `dodge.ts` | 9/10 | `sine` |
| `geometry.ts` | 4/5 | `distanceToLane` |
| `home.ts` | 3/3 |  |
| `index.ts` | 1/1 |  |
| `kit.ts` | 8/8 |  |
| `lane.ts` | 20/20 |  |
| `objectives.ts` | 16/16 |  |
| `shop.ts` | 8/9 | `catalogueStepDone` |
| `tactic.ts` | 16/16 |  |

### packages/script-host/src: 173 of 221 named functions reached (78.3%), in 18 files

| File | Reached | Never entered |
| --- | ---: | --- |
| `codec.ts` | 16/16 |  |
| `control.ts` | 18/21 | `levelAllows`, `setPaused`, `setSwitch` |
| `draw.ts` | 6/6 |  |
| `encoder.generated.ts` | 30/39 | `e_Point`, `e_attackArc`, `e_blocked`, `e_key`, `e_matchEnd`, `e_ping`, `e_quote`, `e_say`, `fail` |
| `env.ts` | 1/1 |  |
| `host.ts` | 30/39 | `block`, `controlState`, `createScriptHost`, `deliver`, `halt`, `isChannelOrWindup`, `setPaused`, `setSwitch`, `stripStepBuild` |
| `index.ts` | 0/0 |  |
| `native-fingerprint.generated.ts` | 0/0 |  |
| `native-runtime.ts` | 2/2 |  |
| `node.ts` | 2/3 | `listScripts` |
| `package.ts` | 7/9 | `<instance_members_initializer>`, `PackageError` |
| `performance.ts` | 2/2 |  |
| `schema.ts` | 6/12 | `encodeEvent`, `encodePlan`, `encodeView`, `fail`, `unknownFields`, `walk` |
| `sha256.ts` | 2/2 |  |
| `stdlib.generated.ts` | 0/0 |  |
| `view-wasm.ts` | 33/33 |  |
| `vm.ts` | 18/21 | `errorText`, `get deadReason`, `get timedOut` |
| `worker.ts` | 0/15 | `<instance_members_initializer>`, `ScriptWorker`, `ask`, `deliver`, `get haltReason`, `giveUp`, `noteManual`, `serveScriptHost`, `setPaused`, `setSwitch`, `shutDown`, `start`, `stop`, `tell`, `window` |

Files of `packages/sim/src` with no function entered in any match: `content/data.ts`, `pricing/reference.ts`, `programs/lineage.ts`, `programs/registry.ts`, `shop/types.ts`, `view/types.ts`. (Files that hold only types have no functions and are not listed.)

## Programs

The catalogue (`content/catalogue.json`) and the examples (`content/programs/examples`) hold 90 Programs by id. Bought in a match: 90. Cast by command in a match: 70 (a passive Program is never cast; it works by owning it).

- **Never bought:** none
- **Bought but never cast by command:** `splitfire`, `chargedarc`, `blastcore`, `siphon`, `sharpshot`, `cryo`, `reaper`, `barbedplate`, `orbit`, `overclock`, `beacon`, `blight`, `safetynet`, `arcsurge`, `signalburn`, `trophy`, `rescue`, `thirdmark`, `barbs`, `scoutdart`
- Other Programs that were cast (the builds of the bots and scripts, the Uplink, Programs granted by buffs): `aegis`, `bulwark`, `contact02`, `contact32`, `contact61`, `contact71`, `finish`, `lance`, `lock`, `lunge`, `mire`, `needle01`, `needle04`, `needle12`, `needle14`, `needle22`, `needle23`, `needle33`, `needle42`, `needle53`, `needle63`, `needle73`, `overclock00`, `patch`, `pulse51`, `quicken`, `ram`, `refresh44`, `ricochet13`, `slip`, `snare10`, `snare11`, `snare20`, `snare21`, `snare30`, `snare31`, `snare40`, `snare41`, `snare50`, `snare60`, `snare70`, `spear`, `spike`, `uplink`

### Blocks

The register (`BLOCKS`) has 132 blocks. In a Program somebody owned: 131. In a Program somebody cast: 107.

- **In no owned Program:** `rch.catch`
- **Owned but in no Program that was cast:** `act.passive`, `cnd.time_in_state`, `def.evasion`, `def.health_floor`, `def.invulnerable`, `def.lifesteal`, `def.untargetable`, `del.chain`, `del.split`, `dmg.execute`, `mob.carry_ally`, `mob.teleport`, `st.debuff`, `st.heal_reduction`, `trg.chance`, `trg.low_health`, `trg.on_attack_hit`, `trg.on_cast`, `trg.on_damage_taken`, `trg.on_death`, `trg.on_kill`, `trg.on_program_hit`, `trg.periodic`, `wld.sensor`

What the Programs left in the world, by kind: objects `homing`, `sensor`, `shot`, `summon:clone`, `summon:decoy`, `summon:pet`, `summon:turret`, `ward`, `zone:barrier`, `zone:brush`, `zone:pickup`, `zone:portal`, `zone:smoke`, `zone:telegraph`, `zone:time_stop`, `zone:trap`, `zone:wall`, `zone:zone`; statuses `airborne`, `blind`, `break`, `buff:fireRate`, `buff:recharge`, `buff:resourceRegen`, `buff:weaponPower`, `camouflage`, `cc_immune`, `charm`, `damage_reduction:pct`, `debuff:plating`, `debuff:weaponPower`, `disarm`, `disguise:melee`, `dot`, `echo:owner`, `empower`, `fatigue`, `fear`, `forced_attack`, `ground`, `haste`, `heal_reduction`, `hot`, `invulnerable`, `lifesteal:basicAttack`, `polymorph`, `portal_cd`, `return_anchor`, `reveal`, `revive`, `root`, `shield`, `silence`, `slow`, `spell_shield`, `stack`, `stasis`, `stealth`, `stick`, `stun`, `suppress`, `taunt`, `terrain_pass`, `tether`, `time_stop`, `true_sight`, `untargetable`, `vulnerable`.

## The shop

A shop step has one of 14 kinds and a direction. Taken by a shopper: `stat:up` 36, `stat:down` 36, `param:up` 35, `param:down` 35, `mode:up` 32, `mode:down` 32, `scaling:up` 35, `scaling:down` 34, `proc:up` 26, `proc:down` 26, `blockAdd:up` 35, `blockAdd:down` 30, `blockRemove:up` 33, `blockRemove:down` 35, `programAdd:up` 39, `programRemove:down` 34, `shape:up` 32, `shape:down` 34, `activation:up` 32, `activation:down` 34, `hitRule:up` 24, `hitRule:down` 24, `sourceAdd:up` 32, `conditionWrap:up` 29, `conditionWrap:down` 33.

- **Kind and direction never taken:** `programAdd:down`, `programRemove:up`, `sourceAdd:down` (a kind the catalogue never offered in that direction for the builds the shoppers held is in this list too)
- Different steps taken (kind, direction, block, field): 274.
- Quotes answered: `malformedBuild` 14, `ok` 197, `priceChanged` 15, `programSellLocked` 75, `staleQuote` 15. Purchases: 2677.
- Sent to be refused by the shoppers: 24 kinds, 335 times.

### Refusals

Every refusal a seat was told (command and reason): `?:malformed` 54, `attack:dead` 2, `attack:friendly` 14, `attack:notVisible` 531, `attack:ownDroneNeedsAllowOwn` 11, `attack:untargetable` 46, `cancel:nothingToCancel` 14, `cast:busy` 303, `cast:dead` 9, `cast:disabled` 73, `cast:noCharge` 81, `cast:noCredits` 74, `cast:notVisible` 4, `cast:outOfRange` 28, `cast:passive` 50, `cast:unknownProgram` 14, `cast:untargetable` 25, `commit:aboveMaxLevel` 14, `commit:insufficientCredits` 15, `commit:invalidLevel` 15, `commit:invalidProgram` 27, `commit:notInBase` 11, `commit:priceChanged` 15, `commit:programSellLocked` 181, `commit:staleQuote` 15, `commit:unknownAugment` 15, `move:dead` 22, `stop:tooManyCommands` 24.

- **Reason words in the sources that no seat was told:** `expired`, `grounded`, `invalidTarget`, `invulnerable`, `needsPoint`, `needsTarget`, `notSelf`, `notTargetable`, `rooted`, `self`, `silenced`, `unknownSeat`, `unreachable`, `wrongClass`, `wrongSide` (found by pattern in commands.ts, transaction.ts, casting.ts and targeting.ts; a word in this list may also be one that is never sent to a seat)
- Ends of a cast: `cancelled` 21, `died` 10, `interrupted` 149, `rebuilt` 1.

## Commands and events

- Commands sent: `(not a command)` 42, `attack` 52693, `attackMove` 26, `cancel` 14, `cast` 7863, `commit` 3000, `dance` 14, `move` 82309, `quote` 300, `stop` 5759. **Types never sent:** none.
- Authoritative events: `buff` 180, `camp` 223, `cast` 6987, `damage` 214600, `kill` 310, `lastHit` 7550, `matchEnd` 16, `objective` 152, `pickup` 201, `purchase` 2677, `structure` 115, `wave` 1143. **Types never recorded:** none.
- Events in views: `attack` 1443310, `attackArc` 388, `cast` 45219, `castEnded` 181, `credits` 8501, `damage` 1488491, `death` 103580, `heal` 24238, `kill` 2306, `lastHit` 7997, `matchEnd` 94, `objective` 1120, `pickup` 892, `purchase` 2677, `quote` 316, `rejected` 1687, `respawn` 1129, `structure` 712, `wave` 4366. **Types never seen by a seat:** none.
- Structures: `destroyed` 80, `down` 31, `restored` 4. Objectives: `relay:captured` 108, `wrecker:joined` 12, `wrecker:spawned` 20, `wrecker:taken` 12. Buffs: `buff:BITE:dropped` 10, `buff:BITE:expired` 58, `buff:ESCORT:dropped` 7, `buff:ESCORT:expired` 48, `buff:OVERCLOCK:dropped` 11, `buff:OVERCLOCK:expired` 46, `pickup:BITE` 74, `pickup:ESCORT` 60, `pickup:OVERCLOCK` 67.
- Damage by source and type: `basicAttack:kinetic` 37353, `daemon:kinetic` 349, `daemon:override` 245, `daemon:tech` 1413, `dot:tech` 3248, `drone:kinetic` 157665, `neutral:kinetic` 2446, `program:kinetic` 562, `program:override` 17, `program:tech` 5991, `reflect:tech` 223, `structure:kinetic` 4589, `summon:kinetic` 146, `summon:tech` 353.
- Kinds of entity that stood in a world: `drone:clone`, `drone:decoy`, `drone:melee`, `drone:pet`, `drone:ranged`, `drone:siege`, `drone:turret`, `drone:wrecker`, `neutral:discs`, `neutral:hounds`, `neutral:relay`, `neutral:strays`, `neutral:vendor`, `neutral:wrecker`, `operative:operative`, `pickup:BITE`, `pickup:ESCORT`, `pickup:OVERCLOCK`, `projectile:basic`, `projectile:homing`, `projectile:program`, `sensor:sensor`, `sensor:ward`, `structure:core`, `structure:gate`, `structure:middle`, `structure:outer`, `zone:barrier`, `zone:brush`, `zone:pickup`, `zone:portal`, `zone:smoke`, `zone:telegraph`, `zone:time_stop`, `zone:trap`, `zone:wall`, `zone:zone`.

## Players

| Match | Seat | Player | Commands it sent |
| --- | ---: | --- | --- |
| `district-4v4-default` | 0 | (the mode's default bot) | attack 310, cast 15, commit 13, move 895, stop 15 |
| `district-4v4-default` | 1 | (the mode's default bot) | attack 339, cast 17, commit 13, move 1027, stop 16 |
| `district-4v4-default` | 2 | (the mode's default bot) | attack 410, cast 17, commit 12, move 944, stop 14 |
| `district-4v4-default` | 3 | (the mode's default bot) | attack 167, cast 11, commit 12, move 546, stop 8 |
| `district-4v4-default` | 4 | (the mode's default bot) | attack 300, cast 14, commit 13, move 1002, stop 21 |
| `district-4v4-default` | 5 | (the mode's default bot) | attack 278, cast 14, commit 12, move 607, stop 12 |
| `district-4v4-default` | 6 | (the mode's default bot) | attack 545, cast 15, commit 12, move 979, stop 17 |
| `district-4v4-default` | 7 | (the mode's default bot) | attack 160, cast 11, commit 12, move 560, stop 8 |
| `district-4v4-human-default` | 0 | (the mode's default bot) | attack 262, cast 22, commit 18, move 585, stop 11 |
| `district-4v4-human-default` | 1 | (the mode's default bot) | attack 344, cast 26, commit 16, move 907, stop 11 |
| `district-4v4-human-default` | 2 | (the mode's default bot) | attack 418, cast 22, commit 16, move 874, stop 11 |
| `district-4v4-human-default` | 3 | (the mode's default bot) | attack 125, cast 18, commit 16, move 474, stop 10 |
| `district-4v4-human-default` | 4 | (the mode's default bot) | attack 304, cast 25, commit 18, move 464, stop 7 |
| `district-4v4-human-default` | 5 | (the mode's default bot) | attack 362, cast 26, commit 16, move 704, stop 8 |
| `district-4v4-human-default` | 6 | (the mode's default bot) | attack 307, cast 27, commit 15, move 808, stop 9 |
| `district-4v4-human-default` | 7 | (the mode's default bot) | attack 142, cast 19, commit 14, move 596, stop 14 |
| `backstreet-2v2-default` | 0 | (the mode's default bot) | attack 333, cast 19, commit 14, move 704, stop 18 |
| `backstreet-2v2-default` | 1 | (the mode's default bot) | attack 378, cast 19, commit 14, move 605, stop 6 |
| `backstreet-2v2-default` | 2 | (the mode's default bot) | attack 314, cast 17, commit 16, move 680, stop 13 |
| `backstreet-2v2-default` | 3 | (the mode's default bot) | attack 352, cast 20, commit 14, move 691, stop 6 |
| `backstreet-1v1-default` | 0 | (the mode's default bot) | attack 297, cast 17, commit 14, move 811, stop 9 |
| `backstreet-1v1-default` | 1 | (the mode's default bot) | attack 218, cast 13, commit 17, move 451, stop 8 |
| `district-4v4-builds` | 0 | poke | attack 312, cast 137, commit 13, move 1037, stop 25 |
| `district-4v4-builds` | 1 | burst | attack 392, cast 95, commit 13, move 1169, stop 29 |
| `district-4v4-builds` | 2 | onhit | attack 446, cast 44, commit 14, move 932, stop 17 |
| `district-4v4-builds` | 3 | tank | attack 402, cast 80, commit 9, move 921, stop 10 |
| `district-4v4-builds` | 4 | assassin | attack 358, cast 84, commit 15, move 1235, stop 31 |
| `district-4v4-builds` | 5 | zone | attack 344, cast 86, commit 14, move 1225, stop 27 |
| `district-4v4-builds` | 6 | dodger | attack 525, cast 22, commit 15, move 821, stop 10 |
| `district-4v4-builds` | 7 | augments | attack 422, cast 18, commit 14, move 1120, stop 32 |
| `backstreet-2v2-builds-kit` | 0 | poke.kit | attack 328, cast 152, commit 12, move 448, stop 10 |
| `backstreet-2v2-builds-kit` | 1 | burst.kit | attack 308, cast 88, commit 17, move 645, stop 7 |
| `backstreet-2v2-builds-kit` | 2 | onhit.kit | attack 280, cast 32, commit 13, move 440, stop 2 |
| `backstreet-2v2-builds-kit` | 3 | tank.kit | attack 290, cast 84, commit 10, move 661, stop 7 |
| `district-4v4-scripts-1` | 0 | lua:bot-needle | attack 1754, cast 142, commit 16, move 1166, stop 367 |
| `district-4v4-scripts-1` | 1 | lua:bot-lockdown | attack 2348, cast 123, commit 16, move 1172, stop 242 |
| `district-4v4-scripts-1` | 2 | lua:bot-stinger | attack 2710, cast 69, commit 16, move 1577, stop 253 |
| `district-4v4-scripts-1` | 3 | lua:bot-bulwark (jungle) | attack 943, cast 94, commit 10, move 592, stop 77 |
| `district-4v4-scripts-1` | 4 | lua:bot-lunge | attack 1417, cast 77, commit 13, move 1492, stop 411 |
| `district-4v4-scripts-1` | 5 | lua:bot-mire | attack 2036, cast 108, commit 19, move 1088, stop 268 |
| `district-4v4-scripts-1` | 6 | lua:bot-ram | attack 1731, cast 126, commit 13, move 1936, stop 278 |
| `district-4v4-scripts-1` | 7 | lua:bot-snare (jungle) | attack 960, cast 53, commit 13, move 1474, stop 92 |
| `district-4v4-scripts-2` | 0 | lua:bot-baseline | attack 1503, cast 10, commit 11, move 626, stop 183 |
| `district-4v4-scripts-2` | 1 | lua:bot-carry | attack 1383, cast 15, commit 13, move 1152, stop 246 |
| `district-4v4-scripts-2` | 2 | lua:bot-ghost | attack 1112, cast 20, commit 10, move 979, stop 101 |
| `district-4v4-scripts-2` | 3 | gen:poke | attack 941, cast 77, commit 11, move 813, stop 176 |
| `district-4v4-scripts-2` | 4 | lua:bot-carry (jungle) | attack 531, cast 9, commit 11, move 426, stop 77 |
| `district-4v4-scripts-2` | 5 | gen:zone | attack 1351, cast 74, commit 12, move 1053, stop 221 |
| `district-4v4-scripts-2` | 6 | lua:bot-baseline | attack 1145, cast 13, commit 10, move 744, stop 207 |
| `district-4v4-scripts-2` | 7 | lua:bot-ghost | attack 1129, cast 17, commit 10, move 1162, stop 219 |
| `backstreet-1v1-scripts` | 0 | lua:bot-lockdown | attack 1506, cast 124, commit 29, move 920, stop 441 |
| `backstreet-1v1-scripts` | 1 | lua:bot-lunge | attack 1315, cast 126, commit 26, move 1275, stop 356 |
| `backstreet-2v2-assists` | 0 | assist:assist-orbwalk beside laner | attack 386, commit 21, move 659, stop 10 |
| `backstreet-2v2-assists` | 1 | assist:assist-combo beside burst | attack 615, cast 55, commit 21, move 1349, stop 5 |
| `backstreet-2v2-assists` | 2 | assist:assist-dodge beside poke | attack 434, cast 212, commit 29, move 872, stop 6 |
| `backstreet-2v2-assists` | 3 | assist:assist-shop beside laner | attack 338, commit 18, move 654, stop 14 |
| `district-4v4-catalogue-1` | 0 | cat ex:09-barbs:barbs+smoke+ex:34-snare-wire:snarewire | attack 206, cast 40, commit 9, move 228, stop 15 |
| `district-4v4-catalogue-1` | 1 | cat overclock+scanner+rewind | attack 203, cast 32, commit 11, move 456, stop 9 |
| `district-4v4-catalogue-1` | 2 | cat needle+cage+signalcopy | attack 217, cast 154, commit 11, move 447, stop 4 |
| `district-4v4-catalogue-1` | 3 | cat sweep+siphonstat+revive | attack 168, cast 57, commit 27, move 740, stop 13 |
| `district-4v4-catalogue-1` | 4 | cat beam+sighteye+snapback | attack 166, cast 72, commit 22, move 566, stop 26 |
| `district-4v4-catalogue-1` | 5 | cat pulse+barbedplate+decoy | attack 217, cast 37, commit 10, move 406, stop 1 |
| `district-4v4-catalogue-1` | 6 | cat contact+wall+cloak | attack 141, cast 54, commit 10, move 177, stop 1 |
| `district-4v4-catalogue-1` | 7 | cat ripple+ex:08-stride:overdrive+hound | attack 181, cast 64, commit 8, move 430, stop 5 |
| `district-4v4-catalogue-2` | 0 | cat overdrive+safetynet+ex:04-cold-arrow:coldarrow | attack 233, cast 20, commit 16, move 370, stop 2 |
| `district-4v4-catalogue-2` | 1 | cat arcsurge+rescue+ex:03-breach-arrest:breach | attack 218, cast 19, commit 13, move 506, stop 5 |
| `district-4v4-catalogue-2` | 2 | cat spark+purge+ex:29-two-tracks:mendtrack | attack 260, cast 158, commit 97, move 615, stop 8 |
| `district-4v4-catalogue-2` | 3 | cat stride+stasis+timestop | attack 196, cast 50, commit 25, move 571, stop 9 |
| `district-4v4-catalogue-2` | 4 | cat snare+ex:16-send-off:sendoff+ex:39-bolt-variants:bolt | attack 273, cast 234, commit 15, move 345, stop 4 |
| `district-4v4-catalogue-2` | 5 | cat trophy+gate+ex:39-bolt-variants:boltseeker | attack 357, cast 275, commit 14, move 315, stop 14 |
| `district-4v4-catalogue-2` | 6 | cat buffer+ex:08-stride:stride+banish | attack 188, cast 54, commit 14, move 365, stop 8 |
| `district-4v4-catalogue-2` | 7 | cat echo+mirror+ex:10-anchor-line:anchorline | attack 123, cast 65, commit 38, move 682, stop 5 |
| `district-4v4-catalogue-3` | 0 | cat blight+ex:07-third-mark:thirdmark+ex:20-grid-surge:gridsurge | attack 221, cast 17, commit 14, move 333, stop 9 |
| `district-4v4-catalogue-3` | 1 | cat sharpshot+ex:02-long-bore:longbore+ex:05-implosion:implosion | attack 260, cast 106, commit 22, move 707, stop 5 |
| `district-4v4-catalogue-3` | 2 | cat orbit+ward+targetredirect | attack 252, cast 59, commit 16, move 976, stop 30 |
| `district-4v4-catalogue-3` | 3 | cat refresh+reaper+ex:39-bolt-variants:boltheavy | attack 309, cast 191, commit 14, move 534, stop 9 |
| `district-4v4-catalogue-3` | 4 | cat signalburn+ex:17-tow-cable:towcable+chargedarc | attack 216, cast 33, commit 16, move 454, stop 12 |
| `district-4v4-catalogue-3` | 5 | cat sticky+phasewalk+ex:09-barbs:rip | attack 406, cast 138, commit 14, move 775, stop 6 |
| `district-4v4-catalogue-3` | 6 | cat ricochet+grapple+ex:35-scout-dart:scoutdart | attack 225, cast 71, commit 106, move 548, stop 11 |
| `district-4v4-catalogue-3` | 7 | cat mend+swap+ex:09-barbs:barbs | attack 179, cast 56, commit 15, move 1113, stop 48 |
| `district-4v4-catalogue-4` | 0 | cat ex:01-marker-round:marker+cryo+overclock | attack 90, cast 93, commit 98, move 616, stop 12 |
| `district-4v4-catalogue-4` | 1 | cat field+stalk+needle | attack 123, cast 65, commit 12, move 391, stop 10 |
| `district-4v4-catalogue-4` | 2 | cat breach+ex:40-pacer:pacer+sweep | attack 171, cast 29, commit 10, move 184, stop 5 |
| `district-4v4-catalogue-4` | 3 | cat beacon+blastcore+beam | attack 123, cast 28, commit 11, move 197, stop 4 |
| `district-4v4-catalogue-4` | 4 | cat spellward+stance+pulse | attack 140, cast 68, commit 10, move 195, stop 5 |
| `district-4v4-catalogue-4` | 5 | cat siphon+ex:38-war-banner:warbanner+contact | attack 143, cast 89, commit 120, move 423, stop 6 |
| `district-4v4-catalogue-4` | 6 | cat brush+campcommand+ripple | attack 172, cast 67, commit 18, move 385, stop 6 |
| `district-4v4-catalogue-4` | 7 | cat guise+ex:21-floor-charge:floorcharge+overdrive | attack 161, cast 41, commit 11, move 161, stop 6 |
| `district-4v4-catalogue-dear` | 0 | cat ex:29-two-tracks:speedtrack | attack 169, cast 72, commit 8, move 164, stop 8 |
| `district-4v4-catalogue-dear` | 1 | cat ex:22-stasis-dome:stasisdome | attack 205, cast 7, commit 8, move 131, stop 8 |
| `district-4v4-catalogue-dear` | 2 | cat splitfire | attack 216, cast 7, commit 8, move 862 |
| `district-4v4-catalogue-dear` | 3 | cat turret | attack 100, cast 76, commit 41, move 628, stop 25 |
| `district-4v4-catalogue-dear` | 4 | cat ex:39-bolt-variants:boltburn | attack 217, cast 151, commit 43, move 727, stop 102 |
| `district-4v4-catalogue-dear` | 5 | cat ex:39-bolt-variants:boltfrost | attack 367, cast 273, commit 11, move 246, stop 5 |
| `district-4v4-catalogue-dear` | 6 | cat ex:20-grid-surge:gridsurge | attack 201, cast 8, commit 5, move 137, stop 12 |
| `district-4v4-catalogue-dear` | 7 | cat ex:10-anchor-line:anchorline | attack 199, cast 34, commit 9, move 318, stop 4 |
| `district-4v4-blocks` | 0 | cat | attack 309, cast 174, commit 10, move 271, stop 3 |
| `district-4v4-blocks` | 1 | cat | attack 226, cast 183, commit 12, move 338, stop 1 |
| `district-4v4-blocks` | 2 | cat | attack 169, cast 151, commit 10, move 645, stop 4 |
| `district-4v4-blocks` | 3 | cat | attack 181, cast 159, commit 43, move 660, stop 13 |
| `district-4v4-blocks` | 4 | cat | attack 238, cast 134, commit 20, move 591, stop 19 |
| `district-4v4-blocks` | 5 | cat | attack 300, cast 71, commit 11, move 358, stop 12 |
| `district-4v4-blocks` | 6 | cat | attack 146, cast 91, commit 12, move 224 |
| `district-4v4-blocks` | 7 | cat | attack 225, cast 93, commit 12, move 606, stop 5 |
| `backstreet-2v2-shoppers` | 0 | shopper | (not a command) 15, attack 29, attackMove 9, cancel 5, cast 76, commit 304, dance 5, move 14, quote 104, stop 114 |
| `backstreet-2v2-shoppers` | 1 | laner | attack 110, cast 8, commit 8, move 137, stop 4 |
| `backstreet-2v2-shoppers` | 2 | shopper | (not a command) 18, attack 34, attackMove 12, cancel 6, cast 129, commit 378, dance 6, move 18, quote 132, stop 138 |
| `backstreet-2v2-shoppers` | 3 | denier | attack 133, cast 7, commit 8, move 41 |
| `backstreet-1v1-shopper` | 0 | shopper | (not a command) 9, attack 18, attackMove 5, cancel 3, cast 36, commit 207, dance 3, move 8, quote 64, stop 68 |
| `backstreet-1v1-shopper` | 1 | laner | attack 94, cast 3, commit 4, move 321, stop 12 |
| `district-4v4-objectives` | 0 | jungler | attack 177, cast 9, commit 11, move 890, stop 14 |
| `district-4v4-objectives` | 1 | jungler | attack 280, cast 14, commit 15, move 848, stop 7 |
| `district-4v4-objectives` | 2 | tank | attack 510, cast 117, commit 11, move 1230, stop 26 |
| `district-4v4-objectives` | 3 | laner | attack 390, cast 22, commit 14, move 1109, stop 31 |
| `district-4v4-objectives` | 4 | jungler | attack 159, cast 13, commit 14, move 624, stop 12 |
| `district-4v4-objectives` | 5 | jungler | attack 148, cast 16, commit 14, move 549, stop 7 |
| `district-4v4-objectives` | 6 | onhit | attack 484, cast 56, commit 15, move 970, stop 24 |
| `district-4v4-objectives` | 7 | denier | attack 419, cast 22, commit 18, move 892, stop 29 |
| `district-4v4-human-mixed` | 0 | poke | attack 136, cast 59, commit 1, move 400, stop 7 |
| `district-4v4-human-mixed` | 1 | burst.kit | attack 158, cast 51, commit 5, move 481, stop 4 |
| `district-4v4-human-mixed` | 2 | denier | attack 159, cast 13, commit 8, move 254, stop 3 |
| `district-4v4-human-mixed` | 3 | jungler | attack 63, cast 7, commit 6, move 157, stop 3 |
| `district-4v4-human-mixed` | 4 | zone.kit | attack 125, cast 27, commit 5, move 315, stop 5 |
| `district-4v4-human-mixed` | 5 | assassin.kit | attack 143, cast 36, commit 7, move 506, stop 3 |
| `district-4v4-human-mixed` | 6 | laner | attack 128, cast 14, commit 8, move 277, stop 1 |
| `district-4v4-human-mixed` | 7 | tank | attack 130, cast 38, commit 5, move 402, stop 4 |
