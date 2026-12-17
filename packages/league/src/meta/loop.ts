// The yardstick of balance round 2: a population, its table in script play, the stable mixture of that table,
// and a search that tries to beat the mixture. One pass:
//
//   1. table     every member against every other, played by scripts (the ten example scripts with their
//                current purchase orders; builds a search found, played by the generic script)
//   2. mixture   the equilibrium of the table, with its uncertainty from tables drawn again
//   3. search    builds that beat the mixture, found with the fast TypeScript tactic
//   4. confirm   the best of each family of what was found, played by the generic script against the members
//                that carry the mixture
//   5. decide    the best confirmed build joins the population if it beats the mixture clearly; then the next
//                pass. Otherwise, or after the last pass, the procedure ends.
//
// Everything is deterministic and every match is in a journal, so the same command run again continues where
// it stopped and, once finished, prints the same report from the journals alone.
import type { BuildSpec } from "@cyberlane/botclient";
import type { Preview, ProgramDef } from "@cyberlane/sim";
import { createPrng } from "@cyberlane/sim";
import type { MatchRecord } from "../scriptLeague.ts";
import { lengthLine, problems } from "../scriptLeague.ts";
import type { BuildBook } from "../scripts.ts";
import { GENERIC_PREFIX } from "../scripts.ts";
import type { Pool } from "../search/pool.ts";
import type { Interval } from "../search/stats.ts";
import type { Family, Kind } from "./family.ts";
import { familyOf, isUplink, programKinds } from "./family.ts";
import type { LuaJob, LuaPool } from "./luaPool.ts";
import type { Cell, MixtureReport } from "./matrix.ts";
import { mixtureOf, rateAgainstMixture, tableOf } from "./matrix.ts";
import type { Opponent } from "./orders.ts";
import type { Found, MixtureSearchOptions } from "./search.ts";
import { genomeOfSpec, searchAgainst } from "./search.ts";

export interface Member {
  name: string;
  /** Who plays it in the table: `lua:bot-<script>` or `gen:<name>`. */
  type: string;
  /** The same member for the TypeScript tactic, and for reading what it buys. */
  build: BuildSpec;
  origin: string;
  family: Family;
}

export interface MetaOptions {
  map: string;
  mode: string;
  /** Seeds of the table (each with the sides swapped). */
  seeds: number[];
  /** Seeds of a confirmation. */
  confirmSeeds: number[];
  /** Fresh seeds for the build that leads a confirmation (none: the confirmation's own rate decides). */
  verifySeeds: number[];
  passes: number;
  /** A confirmed build joins the population if its rate against the mixture is above this and its interval above one half. */
  join: number;
  /** Families confirmed per pass. */
  candidates: number;
  /** Credits at which builds are read (family, what every build owns). */
  budget: number;
  /** Weight below which a member is not part of the search's field. */
  fieldWeight: number;
  search: MixtureSearchOptions;
  searchSeed: number;
  bootstrapRounds: number;
  /** Table and mixture only: no search, no confirmation. */
  tableOnly?: boolean;
}

export function metaDefaults(map: string, mode: string, search: MixtureSearchOptions): MetaOptions {
  const district = map === "district";
  return {
    map,
    mode,
    seeds: district ? [1, 2] : Array.from({ length: 20 }, (_, i) => i + 1),
    confirmSeeds: district ? [1, 2] : [1, 2, 3, 4, 5],
    verifySeeds: district ? [3, 4] : [21, 22, 23, 24, 25, 26, 27, 28, 29, 30],
    passes: district ? 2 : 5,
    join: 0.55,
    candidates: district ? 3 : 5,
    budget: district ? 2500 : 4500,
    fieldWeight: 0.01,
    search,
    searchSeed: 1,
    bootstrapRounds: 400,
  };
}

/** What a build owns once `budget` Credits are spent in its order (upgrades left out: they come late). */
export function ownedAt(preview: Preview, spec: BuildSpec, budget: number): { augments: Record<string, number>; programs: ProgramDef[]; price: number } {
  const build = { augments: {} as Record<string, number>, programs: [] as ProgramDef[] };
  let price = 0;
  const tryStep = (apply: (b: typeof build) => void): boolean => {
    const next = { augments: { ...build.augments }, programs: build.programs.slice() };
    apply(next);
    const p = preview.price(next);
    if (p < 0 || p > budget) return false;
    build.augments = next.augments;
    build.programs = next.programs;
    price = p;
    return true;
  };
  let open = true;
  for (const step of spec.opening) {
    if ("replace" in step) continue;
    if ("program" in step) {
      if (build.programs.some((q) => q.id === step.program.id)) continue;
      if (!tryStep((b) => b.programs.push(step.program))) {
        open = false;
        break;
      }
    } else if ("augment" in step && !tryStep((b) => (b.augments[step.augment] = (b.augments[step.augment] ?? 0) + 1))) {
      open = false;
      break;
    }
  }
  const plan = spec.plans[0] ?? [];
  for (let i = 0; open && plan.length > 0 && i < 200; i++) {
    let total = 0;
    for (const id of Object.keys(build.augments)) total += build.augments[id];
    let bought = false;
    for (let k = 0; k < plan.length && !bought; k++) {
      const id = plan[(total + k) % plan.length];
      const next = { augments: { ...build.augments, [id]: (build.augments[id] ?? 0) + 1 }, programs: build.programs };
      const p = preview.price(next);
      if (p < 0) continue;
      if (p > budget) {
        open = false;
        break;
      }
      build.augments = next.augments;
      price = p;
      bought = true;
    }
    if (!bought) break;
  }
  return { ...build, price };
}

export function familyAt(preview: Preview, spec: BuildSpec, budget: number): Family {
  return familyOf(preview, ownedAt(preview, spec, budget));
}

/** What every one of the given builds owns at the budget: Augments (lowest level among them) and kinds of Programs. */
export function commonPurchases(preview: Preview, specs: BuildSpec[], budget: number): { augments: Record<string, number>; kinds: Kind[] } {
  const augments: Record<string, number> = {};
  let kinds: Kind[] | null = null;
  specs.forEach((spec, i) => {
    const owned = ownedAt(preview, spec, budget);
    const mine = new Set<Kind>();
    for (const p of owned.programs) if (!isUplink(p)) for (const k of programKinds(p)) mine.add(k);
    kinds = kinds === null ? [...mine] : kinds.filter((k) => mine.has(k));
    if (i === 0) for (const id of Object.keys(owned.augments)) augments[id] = owned.augments[id];
    else for (const id of Object.keys(augments)) augments[id] = Math.min(augments[id], owned.augments[id] ?? 0);
  });
  for (const id of Object.keys(augments)) if (augments[id] <= 0) delete augments[id];
  return { augments, kinds: kinds ?? [] };
}

export interface Confirmation {
  id: string;
  family: string;
  origin: string;
  /** Rate against the field in the search (TypeScript tactic). */
  searchRate: number;
  /** Rate against the mixture in script play, with its 95 % interval. */
  rate: number;
  low: number;
  high: number;
  games: number;
  /** For the build that led the confirmation: its rate on seeds no selection has seen. */
  verified?: Interval & { rate: number; games: number };
  build: BuildSpec;
}

export interface PassReport {
  pass: number;
  members: { name: string; type: string; origin: string; family: string; kinds: Kind[] }[];
  cells: Cell[][];
  mixture: MixtureReport;
  /** Members and families with a weight of 5 % or more. */
  carriers: string[];
  families: { key: string; weight: number }[];
  common: { augments: Record<string, number>; kinds: Kind[] };
  matches: number;
  lengthLine: string;
  problems: string[];
  searched: number;
  confirmations: Confirmation[];
  /** The confirmed build that joined the population after this pass, or null. */
  joined: string | null;
  verdict: string;
}

export interface MetaResult {
  options: MetaOptions;
  passes: PassReport[];
  members: Member[];
  book: BuildBook;
}

function tableJobs(o: MetaOptions, types: string[]): LuaJob[] {
  const jobs: LuaJob[] = [];
  for (let i = 0; i < types.length; i++) {
    for (let j = i + 1; j < types.length; j++) {
      for (const seed of o.seeds) {
        jobs.push({ map: o.map, mode: o.mode, a: types[i], b: types[j], seed });
        jobs.push({ map: o.map, mode: o.mode, a: types[j], b: types[i], seed });
      }
    }
  }
  return jobs;
}

/** Sum of the weights per family, largest first. */
export function familyWeights(members: Member[], weights: number[]): { key: string; weight: number }[] {
  const sum = new Map<string, number>();
  members.forEach((m, i) => sum.set(m.family.key, (sum.get(m.family.key) ?? 0) + weights[i]));
  return [...sum.entries()].map(([key, weight]) => ({ key, weight })).sort((a, b) => b.weight - a.weight || (a.key < b.key ? -1 : 1));
}

export async function runMeta(lua: LuaPool, ts: Pool, preview: Preview, start: Member[], o: MetaOptions, log: (line: string) => void): Promise<MetaResult> {
  const members = start.slice();
  const book: BuildBook = {};
  for (const m of members) if (m.type.startsWith(GENERIC_PREFIX)) book[m.name] = m.build;
  const passes: PassReport[] = [];
  const carried: { origin: string; genome: ReturnType<typeof genomeOfSpec> }[] = [];
  for (let pass = 1; pass <= o.passes; pass++) {
    // 1. The table.
    const types = members.map((m) => m.type);
    const jobs = tableJobs(o, types);
    log(`pass ${pass}: table of ${members.length} members, ${jobs.length} matches`);
    const records: MatchRecord[] = await lua.run(jobs, book, (done, total) => {
      if (done % Math.max(1, Math.floor(total / 5)) === 0) log(`  table: ${done} of ${total}`);
    });
    const cells = tableOf(types, records);
    // 2. The mixture.
    const mixture = mixtureOf(cells, createPrng(1000 + pass), o.bootstrapRounds);
    const carriers = members.filter((_, i) => mixture.weights[i] >= 0.05).map((m) => m.name);
    const families = familyWeights(members, mixture.weights);
    const support = members.map((m, i) => ({ m, i, w: mixture.weights[i] })).filter((x) => x.w >= o.fieldWeight);
    const common = commonPurchases(preview, members.filter((_, i) => mixture.weights[i] >= 0.05).map((m) => m.build), o.budget);
    log(`pass ${pass}: mixture ${support.map((x) => `${x.m.name} ${(x.w * 100).toFixed(0)} %`).join(", ")}`);
    if (o.tableOnly) {
      // Table and mixture alone: where the computing time does not reach for a search (said so in the report).
      passes.push({
        pass,
        members: members.map((m) => ({ name: m.name, type: m.type, origin: m.origin, family: m.family.key, kinds: m.family.kinds })),
        cells,
        mixture,
        carriers,
        families,
        common,
        matches: records.length,
        lengthLine: lengthLine(records),
        problems: problems(records),
        searched: 0,
        confirmations: [],
        joined: null,
        verdict: "no search was run against this mixture",
      });
      break;
    }
    // 3. The search against the mixture.
    const field: Opponent[] = support.map((x) => ({ name: `field-${x.m.name}`, build: { ...x.m.build, name: `field-${x.m.name}`, dodge: true }, weight: x.w }));
    const seeds = members.map((m) => ({ origin: `member ${m.name}`, genome: genomeOfSpec(m.build) })).concat(carried);
    const found = await searchAgainst(ts, preview, createPrng(o.searchSeed * 7919 + pass), `p${pass}`, field, seeds, o.search, (gen, measured, best) => {
      log(`  search generation ${gen}: ${measured} builds; best ${best.map((b) => `${b.id} ${(b.rate * 100).toFixed(0)} %`).join(", ")}`);
    });
    // 4. Families, and the confirmation of the best of each.
    const picked: (Found & { family: Family })[] = [];
    const seenFamily = new Set<string>();
    for (const f of found) {
      const family = familyAt(preview, f.build, o.budget);
      if (seenFamily.has(family.key)) continue;
      seenFamily.add(family.key);
      picked.push({ ...f, family });
      if (picked.length >= o.candidates) break;
    }
    // The search's two best also when they share a family: the family's second build may be the stronger one in script play.
    for (const f of found.slice(0, 2)) if (!picked.some((p) => p.id === f.id)) picked.push({ ...f, family: familyAt(preview, f.build, o.budget) });
    const confirmBook: BuildBook = { ...book };
    for (const p of picked) confirmBook[p.id] = p.build;
    const confirmJobs: LuaJob[] = [];
    for (const p of picked) {
      for (const x of support) {
        for (const seed of o.confirmSeeds) {
          confirmJobs.push({ map: o.map, mode: o.mode, a: GENERIC_PREFIX + p.id, b: x.m.type, seed });
          confirmJobs.push({ map: o.map, mode: o.mode, a: x.m.type, b: GENERIC_PREFIX + p.id, seed });
        }
      }
    }
    log(`pass ${pass}: confirmation of ${picked.length} builds, ${confirmJobs.length} matches`);
    const confirmRecords = await lua.run(confirmJobs, confirmBook);
    const confirmations: Confirmation[] = picked.map((p) => {
      const type = GENERIC_PREFIX + p.id;
      const row = tableOf([type].concat(support.map((x) => x.m.type)), confirmRecords.filter((r) => r.a === type || r.b === type))[0].slice(1);
      const r = rateAgainstMixture(row, support.map((x) => x.w));
      return { id: p.id, family: p.family.key, origin: p.origin, searchRate: p.rate, rate: r.rate, low: r.low, high: r.high, games: r.games, build: p.build };
    });
    confirmations.sort((a, b) => b.rate - a.rate || (a.id < b.id ? -1 : 1));
    // The best of several measured rates is too high by selection. The build that leads the confirmation plays
    // seeds that no selection has seen, and that rate is the one the decision and the report use.
    const best = confirmations[0];
    let verified: (Interval & { rate: number; games: number }) | null = null;
    let verifyRecords: MatchRecord[] = [];
    if (best && o.verifySeeds.length > 0) {
      const type = GENERIC_PREFIX + best.id;
      const verifyJobs: LuaJob[] = [];
      for (const x of support) {
        for (const seed of o.verifySeeds) {
          verifyJobs.push({ map: o.map, mode: o.mode, a: type, b: x.m.type, seed });
          verifyJobs.push({ map: o.map, mode: o.mode, a: x.m.type, b: type, seed });
        }
      }
      log(`pass ${pass}: ${best.id} leads the confirmation with ${(best.rate * 100).toFixed(0)} %; ${verifyJobs.length} matches on fresh seeds`);
      verifyRecords = await lua.run(verifyJobs, confirmBook);
      const row = tableOf([type].concat(support.map((x) => x.m.type)), verifyRecords)[0].slice(1);
      verified = rateAgainstMixture(row, support.map((x) => x.w));
      best.verified = verified;
    }
    // 5. The decision.
    const judged = verified ?? best;
    let joined: string | null = null;
    let verdict: string;
    const shown = judged ? `${(judged.rate * 100).toFixed(0)} % (${(judged.low * 100).toFixed(0)} to ${(judged.high * 100).toFixed(0)} %, ${judged.games} matches${verified ? " on fresh seeds" : ""})` : "";
    if (!best || !judged) verdict = "the search found nothing to confirm";
    else if (judged.rate > o.join && judged.low > 0.5) {
      if (pass < o.passes) {
        joined = `find-${pass}`;
        verdict = `${best.id} beats the mixture clearly: ${shown}. It joins the population as ${joined}`;
      } else verdict = `${best.id} beats the mixture clearly: ${shown}. This was the last pass, so the mixture is not stable yet`;
    } else verdict = `no build beats the mixture clearly: the best of the confirmation, ${best.id}, wins ${shown}`;
    log(`pass ${pass}: ${verdict}`);
    passes.push({
      pass,
      members: members.map((m) => ({ name: m.name, type: m.type, origin: m.origin, family: m.family.key, kinds: m.family.kinds })),
      cells,
      mixture,
      carriers,
      families,
      common,
      matches: records.length,
      lengthLine: lengthLine(records),
      problems: problems(records).concat(problems(confirmRecords)).concat(problems(verifyRecords)),
      searched: found.length,
      confirmations,
      joined,
      verdict,
    });
    // What this pass found seeds the next search.
    for (const f of found.slice(0, 6)) carried.push({ origin: `pass ${pass}: ${f.id}`, genome: f.genome });
    if (joined === null || !best) break;
    const build: BuildSpec = { ...best.build, name: joined };
    book[joined] = build;
    members.push({ name: joined, type: GENERIC_PREFIX + joined, build, origin: `search, pass ${pass} (${best.id})`, family: familyAt(preview, build, o.budget) });
  }
  return { options: o, passes, members, book };
}

// ---- the report ---------------------------------------------------------------------------------------------

function pct(x: number, digits = 0): string {
  return (x * 100).toFixed(digits) + " %";
}

export function formatPass(p: PassReport): string {
  const lines: string[] = [];
  lines.push(`Pass ${p.pass}: ${p.members.length} members, ${p.matches} matches in script play`);
  lines.push(["member".padEnd(12), "family".padEnd(34), "weight".padStart(7), "5 to 95 %".padStart(12), "in mix".padStart(7), "vs mix".padStart(7), "  origin"].join(" "));
  const order = p.members.map((_, i) => i).sort((a, b) => p.mixture.weights[b] - p.mixture.weights[a] || a - b);
  for (const i of order) {
    const m = p.members[i];
    lines.push(
      [
        m.name.padEnd(12),
        m.family.padEnd(34),
        pct(p.mixture.weights[i]).padStart(7),
        `${(p.mixture.low[i] * 100).toFixed(0)} to ${(p.mixture.high[i] * 100).toFixed(0)} %`.padStart(12),
        pct(p.mixture.present[i]).padStart(7),
        pct(p.mixture.against[i]).padStart(7),
        "  " + m.origin,
      ].join(" "),
    );
  }
  lines.push("");
  lines.push("weight: share in the stable mixture of the measured table. 5 to 95 %: the same over tables drawn again from the measured rates. in mix: share of those tables in which the member weighs 5 % or more. vs mix: the member's rate against the mixture (50 % for the members that carry it).");
  lines.push(`members with 5 % or more: ${p.carriers.length} (${p.carriers.join(", ")})`);
  const fams = p.families.filter((f) => f.weight >= 0.05);
  lines.push(`families with 5 % or more: ${fams.length} (${fams.map((f) => `${f.key} ${pct(f.weight)}`).join("; ")})`);
  const common: string[] = Object.keys(p.common.augments)
    .sort()
    .map((id) => `${id} level ${p.common.augments[id]}`)
    .concat(p.common.kinds.map((k) => `a Program of the kind "${k}"`));
  lines.push(`owned by every member with 5 % or more, at the budget: ${common.length > 0 ? common.join(", ") : "nothing"}`);
  lines.push(`best member against the mixture on tables drawn again: ${pct(p.mixture.bestAgainst.median, 1)} (${pct(p.mixture.bestAgainst.low, 1)} to ${pct(p.mixture.bestAgainst.high, 1)}): how far the measured mixture may be off`);
  lines.push(p.lengthLine);
  lines.push(p.problems.length === 0 ? "every match ended, no script was halted" : `${p.problems.length} PROBLEMS:`);
  for (const b of p.problems) lines.push("  " + b);
  lines.push("");
  lines.push(`Search against the mixture: ${p.searched} finalists; confirmed in script play (generic script against the members with weight):`);
  lines.push(["build".padEnd(10), "family".padEnd(34), "search".padStart(7), "script".padStart(7), "95 % interval".padStart(14), "matches".padStart(8), "  origin"].join(" "));
  for (const c of p.confirmations) {
    lines.push([c.id.padEnd(10), c.family.padEnd(34), pct(c.searchRate).padStart(7), pct(c.rate).padStart(7), `${(c.low * 100).toFixed(0)} to ${(c.high * 100).toFixed(0)} %`.padStart(14), String(c.games).padStart(8), "  " + c.origin].join(" "));
    if (c.verified) lines.push(`${"".padEnd(10)} ${"  the same build on fresh seeds".padEnd(34)} ${"".padStart(7)} ${pct(c.verified.rate).padStart(7)} ${`${(c.verified.low * 100).toFixed(0)} to ${(c.verified.high * 100).toFixed(0)} %`.padStart(14)} ${String(c.verified.games).padStart(8)}`);
  }
  lines.push("search: rate against the mixture with the TypeScript tactic. script: the same build played by the generic script against the members with weight. The leader of that list is the best of several measurements, so it plays fresh seeds, and that second rate is the one that counts.");
  lines.push(p.verdict);
  return lines.join("\n");
}

/** The table of rates of one pass: rows against columns, in percent. */
export function formatTableOf(p: PassReport): string {
  const names = p.members.map((m) => m.name);
  const lines = [["".padEnd(12)].concat(names.map((n) => n.slice(0, 7).padStart(7))).join(" ")];
  p.cells.forEach((row, i) => {
    lines.push([names[i].padEnd(12)].concat(row.map((c, j) => (i === j ? "-" : c.games === 0 ? "" : ((c.wins / c.games) * 100).toFixed(0)).padStart(7))).join(" "));
  });
  return lines.join("\n");
}

export function formatMeta(r: MetaResult): string {
  const o = r.options;
  const out: string[] = [];
  out.push(`${o.map} ${o.mode}: population, table, stable mixture, search against the mixture`);
  out.push(`table seeds ${o.seeds[0]} to ${o.seeds[o.seeds.length - 1]} with swapped sides (${o.seeds.length * 2} matches per pair), confirmation seeds ${o.confirmSeeds[0]} to ${o.confirmSeeds[o.confirmSeeds.length - 1]}, families read at ${o.budget} Credits`);
  out.push("");
  for (const p of r.passes) {
    out.push(formatPass(p));
    out.push("");
  }
  const last = r.passes[r.passes.length - 1];
  out.push("Rates of the last table, row against column, in percent:");
  out.push(formatTableOf(last));
  out.push("");
  const best = last.confirmations[0];
  const fams = last.families.filter((f) => f.weight >= 0.05);
  out.push("Result");
  out.push(`  ways to play with weight: ${last.carriers.length} members in ${fams.length} families (${fams.map((f) => f.key).join("; ")})`);
  const judged = best ? (best.verified ?? best) : null;
  out.push(`  highest rate of a build the search found against the final mixture, in script play${best?.verified ? " on fresh seeds" : ""}: ${best && judged ? `${pct(judged.rate)} (${pct(judged.low)} to ${pct(judged.high)}, ${judged.games} matches, ${best.id}, ${best.family})` : "none"}`);
  out.push(`  ${last.joined === null ? "the population is as the last pass left it" : "the last pass still added a build"}; passes run: ${r.passes.length} of ${o.passes}`);
  return out.join("\n");
}
