// Writes port/oracle/sets/first.json: the first set of twenty matches. The set is data and is committed; this file is
// how it was made and how it is made again when the catalogue grows (the Programs are dealt out to seats by rule,
// not by hand):   node port/oracle/makeset.ts
import { writeFileSync } from "node:fs";
import { join } from "node:path";
import { REPO } from "./lib/core.ts";
import type { MatchSpec } from "./lib/match.ts";
import type { PlayerSpec } from "./lib/players.ts";
import { programsForMissingBlocks } from "./lib/blocks.ts";
import { catalogueIds, exampleIds, programDefOf } from "./lib/players.ts";

const DISTRICT_LANES = ["top", "bottom", "bottom", "top"];
const lua = (pkg: string, lane: string, role?: string): PlayerSpec => ({ type: "lua:" + pkg, lane, ...(role ? { role } : {}) });
const bot = (type: string, lane: string): PlayerSpec => ({ type, lane });

// Every Program of the catalogue and of the examples, three to a seat, eight seats to a match. A seat buys in the
// order of its list and waits for what it cannot pay yet, so the Programs are dealt by price: each seat's list rises,
// and what costs more than a match's purse (a Program alone can cost a hundred thousand Credits) goes to one match
// of its own in which everybody starts rich.
const PLANS = [
  ["compute", "integrity", "weapon", "bandwidth", "plating", "fireRate"],
  ["weapon", "fireRate", "integrity", "critChance", "lifesteal", "attackRange"],
  ["integrity", "plating", "firewall", "chassis", "resilience", "integrityRegen"],
  ["compute", "bandwidth", "bandwidthRegen", "energy", "energyRegen", "rechargeHaste"],
  ["mobility", "vision", "kineticPen", "techPen", "healPower", "projectileSpeed"],
];
const { createPreview } = await import("@cyberlane/sim");
const { loadContent } = await import("@cyberlane/league");
const content = loadContent("district", "4v4");
const preview = createPreview(content.balance, content.pricing, 3, 4);
const PURSE = 9000;
const LIMIT = 6000;
interface Priced {
  id: string;
  price: number;
}
const priced: Priced[] = catalogueIds()
  .concat(exampleIds())
  .map((id) => ({ id, price: preview.price({ augments: {}, programs: [programDefOf(id)] }) }));
for (const p of priced) if (p.price < 0) throw new Error(`the Program ${p.id} is not legal alone`);
const byPrice = (a: Priced, b: Priced): number => a.price - b.price || (a.id < b.id ? -1 : 1);
const cheap = priced.filter((p) => p.price <= LIMIT).sort(byPrice);
const dear = priced.filter((p) => p.price > LIMIT).sort(byPrice);
const PER_SEAT = 3;
const catCount = Math.ceil(cheap.length / (8 * PER_SEAT));
const hard = { outer: { integrity: 5000 }, middle: { integrity: 6000 }, gate: { integrity: 7000 }, core: { integrity: 10000 } };
const catMatches: MatchSpec[] = [];
for (let m = 0; m < catCount; m++) {
  const seats: PlayerSpec[] = [];
  for (let s = 0; s < 8; s++) {
    // Seat number over all catalogue matches; its k-th Program comes from the k-th third of the price order.
    const n = m * 8 + s;
    const programs: string[] = [];
    for (let k = 0; k < PER_SEAT; k++) programs.push(cheap[(k * catCount * 8 + n) % cheap.length].id);
    seats.push({ type: "cat", lane: DISTRICT_LANES[s % 4], programs: [...new Set(programs)], plan: PLANS[(m + s) % PLANS.length], dodge: s % 4 === 1 });
  }
  catMatches.push({
    name: `district-4v4-catalogue-${m + 1}`,
    map: "district",
    mode: m % 2 === 0 ? "4v4" : "4v4-human",
    seed: 100 + m,
    maxMinutes: 14,
    roster: seats.slice(0, 4),
    rosterB: seats.slice(4),
    balancePatch: { credits: { start: PURSE, passivePerSecond: 12 }, structures: hard },
    why: `a part of the ${cheap.length} Programs of the catalogue and the examples that cost up to ${LIMIT} Credits alone, three to a seat, bought and cast by the generic tactic; a balance patch gives the Credits and hardens the structures so the match lasts`,
  });
}
{
  const seats: PlayerSpec[] = [];
  for (let s = 0; s < 8; s++) {
    const programs = dear.filter((_, i) => i % 8 === s).map((p) => p.id);
    if (programs.length === 0) programs.push(cheap[cheap.length - 1 - s].id);
    seats.push({ type: "cat", lane: DISTRICT_LANES[s % 4], programs, plan: PLANS[s % PLANS.length], dodge: s % 4 === 2 });
  }
  catMatches.push({
    name: "district-4v4-catalogue-dear",
    map: "district",
    mode: "4v4",
    seed: 100 + catCount,
    maxMinutes: 14,
    roster: seats.slice(0, 4),
    rosterB: seats.slice(4),
    // Rich seats buy hundreds of Augment levels after their Programs; structures of paper would fall in a minute.
    balancePatch: { credits: { start: 150000, passivePerSecond: 12 }, structures: { outer: { integrity: 200000 }, middle: { integrity: 250000 }, gate: { integrity: 300000 }, core: { integrity: 500000 } } },
    why: `the ${dear.length} Programs that cost more than that alone (up to ${dear.length > 0 ? dear[dear.length - 1].price : 0} Credits), in a match in which every seat starts with 150000 Credits and the structures are hardened to match`,
  });
}
{
  // Blocks that no Program of the catalogue or the examples contains, each in a Program one shop step away from one.
  const { made, unreached } = await programsForMissingBlocks(catalogueIds().concat(exampleIds()), LIMIT);
  const seats: PlayerSpec[] = [];
  for (let s = 0; s < 8; s++) {
    const defs = made.filter((_, i) => i % 8 === s).map((m, k) => ({ ...m.def, id: `${m.from}${s}${k}`.slice(0, 24), name: `${String(m.def.name)} (${m.block})` }));
    seats.push({ type: "cat", lane: DISTRICT_LANES[s % 4], defs, plan: PLANS[s % PLANS.length], dodge: false });
  }
  catMatches.push({
    name: "district-4v4-blocks",
    map: "district",
    mode: "4v4",
    seed: 101 + catCount,
    maxMinutes: 14,
    roster: seats.slice(0, 4),
    rosterB: seats.slice(4),
    balancePatch: { credits: { start: PURSE, passivePerSecond: 12 }, structures: hard },
    why: `${made.length} blocks that no Program of the catalogue or the examples contains (${made.map((m) => m.block).join(", ")}), each in a Program that one step of the shop makes from a catalogue Program${unreached.length > 0 ? "; not reachable that way: " + unreached.join(", ") : ""}`,
  });
}

const matches: MatchSpec[] = [
  { name: "district-4v4-default", map: "district", mode: "4v4", seed: 1, streams: [0, 2, 3], why: "the mode as shipped, to the end: lanes, jungle, structures, Gates, the Core; streams of a laner, a denier and a jungler" },
  { name: "district-4v4-human-default", map: "district", mode: "4v4-human", seed: 2, why: "the long command window (8 ticks) to the end" },
  { name: "backstreet-2v2-default", map: "backstreet", mode: "2v2", seed: 3, streams: [0, 1], why: "the mode's balance overrides to the end" },
  { name: "backstreet-1v1-default", map: "backstreet", mode: "1v1", seed: 4, why: "the smallest match to the end" },
  {
    name: "district-4v4-builds",
    map: "district",
    mode: "4v4",
    seed: 5,
    roster: [bot("poke", "top"), bot("burst", "bottom"), bot("onhit", "bottom"), bot("tank", "top")],
    rosterB: [bot("assassin", "top"), bot("zone", "bottom"), bot("dodger", "bottom"), bot("augments", "top")],
    streams: [0, 5, 6],
    why: "the eight builds of the league with the generic tactic, dodging included",
  },
  {
    name: "backstreet-2v2-builds-kit",
    map: "backstreet",
    mode: "2v2",
    seed: 6,
    roster: [bot("poke.kit", "mid"), bot("burst.kit", "mid")],
    rosterB: [bot("onhit.kit", "mid"), bot("tank.kit", "mid")],
    streams: [0, 3],
    why: "builds cast by their hand-written kits",
  },
  {
    name: "district-4v4-scripts-1",
    map: "district",
    mode: "4v4",
    seed: 8,
    roster: [lua("bot-needle", "top"), lua("bot-lockdown", "bottom"), lua("bot-stinger", "bottom"), lua("bot-bulwark", "top", "jungle")],
    rosterB: [lua("bot-lunge", "top"), lua("bot-mire", "bottom"), lua("bot-ram", "bottom"), lua("bot-snare", "top", "jungle")],
    streams: [0, 1, 2, 3, 4, 5, 6, 7],
    why: "eight example scripts in the script host, two of them in the jungle; a stream of each",
  },
  {
    name: "district-4v4-scripts-2",
    map: "district",
    mode: "4v4",
    seed: 9,
    roster: [lua("bot-baseline", "top"), lua("bot-carry", "bottom"), lua("bot-ghost", "bottom"), { type: "gen:poke", lane: "top" }],
    rosterB: [lua("bot-carry", "top", "jungle"), { type: "gen:zone", lane: "bottom" }, lua("bot-baseline", "bottom"), lua("bot-ghost", "top")],
    streams: [0, 1, 2, 3],
    why: "the other four script packages, the generic one playing a build it is handed",
  },
  {
    name: "backstreet-1v1-scripts",
    map: "backstreet",
    mode: "1v1",
    seed: 10,
    roster: [lua("bot-lockdown", "mid")],
    rosterB: [lua("bot-lunge", "mid")],
    streams: [0, 1],
    why: "scripts with their 1v1 purchase orders (an upgrade that replaces a Program)",
  },
  {
    name: "backstreet-2v2-assists",
    map: "backstreet",
    mode: "2v2",
    seed: 11,
    roster: [
      { type: "assist:assist-orbwalk", lane: "mid", pilot: "laner", hand: ["move", "stop", "commit"] },
      { type: "assist:assist-combo", lane: "mid", pilot: "burst", hand: ["move", "stop", "attack", "commit"] },
    ],
    rosterB: [
      { type: "assist:assist-dodge", lane: "mid", pilot: "poke", hand: ["move", "stop", "attack", "cast", "commit"] },
      { type: "assist:assist-shop", lane: "mid", pilot: "laner", hand: ["move", "stop", "attack"] },
    ],
    streams: [0, 1, 2, 3],
    why: "the four assist scripts, each beside a bot that plays the hand's part",
  },
  ...catMatches,
  {
    name: "backstreet-2v2-shoppers",
    map: "backstreet",
    mode: "2v2",
    seed: 17,
    maxMinutes: 12,
    roster: [{ type: "shopper", lane: "mid" }, bot("laner", "mid")],
    rosterB: [{ type: "shopper", lane: "mid", late: 1, shopper: { every: 4, maxPrograms: 6 } }, { type: "denier", lane: "mid", late: 2 }],
    balancePatch: { credits: { start: 40000 } },
    why: "two shoppers with a full purse walk every kind of shop step up and down, quote, sell, and send what must be refused; the commands of team B arrive inside the window, one and two ticks late",
  },
  {
    name: "backstreet-1v1-shopper",
    map: "backstreet",
    mode: "1v1",
    seed: 18,
    maxMinutes: 10,
    roster: [{ type: "shopper", lane: "mid", shopper: { every: 10, maxPrograms: 2 } }],
    rosterB: [bot("laner", "mid")],
    why: "a shopper with the purse the game ships with: steps it cannot pay, refunds, the end of a match it loses",
  },
  {
    name: "district-4v4-objectives",
    map: "district",
    mode: "4v4",
    seed: 19,
    maxMinutes: 30,
    roster: [bot("jungler", "top"), bot("jungler", "bottom"), bot("tank", "bottom"), bot("laner", "top")],
    rosterB: [bot("jungler", "top"), bot("jungler", "bottom"), bot("onhit", "bottom"), bot("denier", "top")],
    balancePatch: { structures: { outer: { integrity: 6000 }, middle: { integrity: 7000 }, gate: { integrity: 8000 }, core: { integrity: 12000 } } },
    streams: [0],
    why: "a long match with hard structures and two junglers a team: camps, buffs and their pickups, the Relay, the Wrecker and its mech",
  },
  {
    name: "district-4v4-human-mixed",
    map: "district",
    mode: "4v4-human",
    seed: 20,
    maxMinutes: 12,
    roster: [bot("poke", "top"), bot("burst.kit", "bottom"), { type: "denier", lane: "bottom", late: 5 }, bot("jungler", "top")],
    rosterB: [bot("zone.kit", "top"), bot("assassin.kit", "bottom"), { type: "laner", lane: "bottom", late: 3 }, bot("tank", "top")],
    why: "builds, the other kits and default bots together in the long window (a mode played by hand runs no scripts), two seats with commands that arrive inside the window, stopped by the limit instead of ending",
  },
];

if (matches.length !== 20) process.stderr.write(`note: the set has ${matches.length} matches (${catMatches.length} for the catalogue)\n`);
writeFileSync(join(REPO, "port", "oracle", "sets", "first.json"), JSON.stringify({ set: "first", madeBy: "port/oracle/makeset.ts", matches }, null, 1) + "\n");
process.stdout.write(`${matches.length} matches; ${cheap.length} Programs up to ${LIMIT} Credits and ${dear.length} above dealt out\n`);
