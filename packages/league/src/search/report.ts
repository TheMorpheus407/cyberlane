// What a search found, in the terms of the price function.
//
//   expectation   With equal prices a build should win half of its matches. Builds do not spend exactly the
//                 same at every moment, so one slope is fitted over all matches: P(win) = sigmoid(slope x
//                 log(price ratio)). A build's expectation is the mean of that over its matches.
//   excess        win rate minus expectation. Far above zero: the build gets more than it pays for.
//   price terms   Every build is priced at a fixed budget (what its purchase order owns once that many Credits
//                 are spent) and its breakdown is turned into shares: how much of the price is the stun, the
//                 attack stat, the damage on Drones, and so on. Across all builds a term that goes with a
//                 positive excess looks too cheap, one that goes with a negative excess too dear.
//   blocks        For every block: in how many builds it sits, and how many of those are clearly above or
//                 clearly below their expectation.
import type { Preview, PriceBreakdown, ProgramDef } from "@cyberlane/sim";
import type { Evaluation } from "./evaluate.ts";
import type { Genome } from "./genome.ts";
import { blocksOf, buildAt, describeGenome } from "./genome.ts";
import { fitPriceSlope, ridge, sigmoid, wilson } from "./stats.ts";

export interface Entry {
  id: string;
  generation: number;
  /** How the genome came to be: random, mutation of <id>, cross of <id> and <id>, control, reference. */
  origin: string;
  genome: Genome;
  evaluation: Evaluation;
}

export interface Suspect {
  term: string;
  /** Share of the build's price. */
  share: number;
  /** Excess that goes with this term across all builds (the regression coefficient). */
  trend: number;
}

export interface Finding {
  id: string;
  origin: string;
  generation: number;
  games: number;
  rate: number;
  low: number;
  high: number;
  expected: number;
  excess: number;
  excessLow: number;
  excessHigh: number;
  /** P(E) at the budget, and the mean P(E) seen in its matches at the sample times. */
  price: number;
  priceAt: number[];
  shares: Record<string, number>;
  blocks: string[];
  /** Means per match: casts, kills, deaths, minutes. */
  casts: number;
  kills: number;
  deaths: number;
  minutes: number;
  /** The terms of this build's price that look too cheap (for a strong build) or too dear (for a weak one). */
  suspects: Suspect[];
  description: string;
}

export interface TermRow {
  term: string;
  builds: number;
  meanShare: number;
  /** Mean excess of the builds, weighted by the term's share of their price. */
  weightedExcess: number;
  /** Excess per unit of share, from the ridge regression over all terms at once. */
  coefficient: number;
  verdict: "too cheap" | "too dear" | "";
}

export interface BlockRow {
  block: string;
  builds: number;
  strong: number;
  weak: number;
  meanExcess: number;
}

export interface Report {
  slope: number;
  budget: number;
  margin: number;
  matches: number;
  findings: Finding[];
  terms: TermRow[];
  blocks: BlockRow[];
}

/** Follows a breakdown path (root.do[0].onHit[1]) through a definition and returns the blocks on the way. */
function blocksOnPath(def: ProgramDef, path: string): string[] {
  const out: string[] = [];
  let node: unknown = def.root;
  const parts = path.split(".");
  for (let i = 1; i < parts.length && node !== null && typeof node === "object"; i++) {
    const m = /^([A-Za-z]+)(?:\[(\d+)\])?$/.exec(parts[i]);
    if (!m) break;
    let next: unknown = (node as Record<string, unknown>)[m[1]];
    if (m[2] !== undefined && Array.isArray(next)) next = next[Number(m[2])];
    else if (Array.isArray(next)) next = next[0];
    node = next;
    if (node !== null && typeof node === "object" && typeof (node as { block?: unknown }).block === "string") out.push((node as { block: string }).block);
  }
  return out;
}

function shortTerm(term: string): string {
  const t = term.replace(" (always on)", "");
  if (t === "value") return "";
  const colon = t.indexOf(":");
  return colon > 0 ? t.slice(0, colon) : t;
}

/**
 * Shares of a build's price by term. Program lines are named by block and term ("cc.stun", "dmg.direct on
 * Drones and camps", "wld.zone control synergy"); lines of the build as a whole by their term ("attack").
 * A second family names the delivery an effect is priced under ("via del.line"), because the price of an effect
 * is mostly its delivery weight.
 */
export function termShares(b: PriceBreakdown, programs: ProgramDef[]): Record<string, number> {
  const out: Record<string, number> = {};
  const total = Math.max(1, b.total);
  const add = (name: string, credits: number): void => {
    out[name] = (out[name] ?? 0) + credits / total;
  };
  for (const l of b.lines) if (l.program === "") add(l.term, l.credits);
  for (const p of b.programs) {
    const def = programs.find((d) => d.id === p.id);
    for (const l of p.lines) {
      if (p.id === "uplink") {
        add("uplink", l.credits);
        continue;
      }
      const term = shortTerm(l.term);
      add(term === "" ? l.block : `${l.block} ${term}`, l.credits);
      if (!def || l.credits <= 0) continue;
      const chain = blocksOnPath(def, l.path);
      const carrier = chain.find((id) => id.startsWith("del.") || id.startsWith("trg.") || id === "wld.zone" || id === "wld.trap");
      if (carrier !== undefined && carrier !== l.block) add(`via ${carrier}`, l.credits);
    }
  }
  return out;
}

export interface AnalyseOptions {
  /** Credits at which every genome is priced for the breakdown. */
  budget: number;
  /** Excess beyond which a build counts as clearly strong or weak, if its interval agrees. */
  margin: number;
  /** Interval width for strong and weak. */
  z: number;
}

/** Turns evaluated genomes into the report. */
export function analyseEntries(entries: Entry[], preview: Preview, o: AnalyseOptions): Report {
  const xs: number[] = [];
  const ys: number[] = [];
  for (const e of entries) {
    for (const r of e.evaluation.records) {
      xs.push(r.logRatio);
      ys.push(r.result);
    }
  }
  const slope = fitPriceSlope(xs, ys);
  const findings: Finding[] = [];
  for (const e of entries) {
    const ev = e.evaluation;
    let expected = 0;
    for (const r of ev.records) expected += sigmoid(slope * r.logRatio);
    expected = ev.records.length > 0 ? expected / ev.records.length : 0.5;
    const ci = wilson(ev.wins, ev.games, o.z);
    const at = buildAt(e.genome, o.budget, preview);
    const explained = preview.explain({ augments: at.augments, programs: at.programs });
    const shares = "reason" in explained ? {} : termShares(explained, at.programs);
    findings.push({
      id: e.id,
      origin: e.origin,
      generation: e.generation,
      games: ev.games,
      rate: ev.rate,
      low: ci.low,
      high: ci.high,
      expected,
      excess: ev.rate - expected,
      excessLow: ci.low - expected,
      excessHigh: ci.high - expected,
      price: at.price,
      priceAt: ev.priceAt,
      shares,
      blocks: blocksOf(e.genome),
      casts: ev.casts,
      kills: ev.kills,
      deaths: ev.deaths,
      minutes: ev.minutes,
      suspects: [],
      description: describeGenome(e.genome),
    });
  }

  // Terms: one column per term that at least three builds have.
  const count: Record<string, number> = {};
  for (const f of findings) for (const t of Object.keys(f.shares)) if (f.shares[t] !== 0) count[t] = (count[t] ?? 0) + 1;
  const names = Object.keys(count)
    .filter((t) => count[t] >= 3)
    .sort();
  const X = findings.map((f) => names.map((t) => f.shares[t] ?? 0));
  const y = findings.map((f) => f.excess);
  const w = findings.map((f) => f.games);
  // The ridge is the weight of a few typical builds: a term that only three builds carry cannot get a wild value.
  const meanGames = w.length > 0 ? w.reduce((a, b) => a + b, 0) / w.length : 1;
  const coef = names.length > 0 ? ridge(X, y, w, meanGames * 0.5) : [];
  const terms: TermRow[] = names.map((term, k) => {
    let shareSum = 0;
    let weight = 0;
    let weighted = 0;
    for (const f of findings) {
      const s = f.shares[term] ?? 0;
      if (s === 0) continue;
      shareSum += s;
      weight += Math.abs(s) * f.games;
      weighted += Math.abs(s) * f.games * f.excess;
    }
    const c = coef[k];
    const agree = weight > 0 && (weighted / weight) * c > 0;
    const verdict = count[term] >= 5 && agree && Math.abs(c) >= 0.3 ? (c > 0 ? "too cheap" : "too dear") : "";
    return { term, builds: count[term], meanShare: shareSum / count[term], weightedExcess: weight > 0 ? weighted / weight : 0, coefficient: c, verdict };
  });
  terms.sort((a, b) => b.coefficient - a.coefficient);
  const trend: Record<string, number> = {};
  for (const t of terms) trend[t.term] = t.coefficient;
  for (const f of findings) {
    const s: Suspect[] = [];
    for (const t of Object.keys(f.shares)) {
      if (trend[t] === undefined || f.shares[t] <= 0.02) continue;
      // For a strong build the suspects are its terms with a positive trend, for a weak one those with a negative.
      if ((f.excess >= 0 && trend[t] > 0) || (f.excess < 0 && trend[t] < 0)) s.push({ term: t, share: f.shares[t], trend: trend[t] });
    }
    s.sort((a, b) => Math.abs(b.share * b.trend) - Math.abs(a.share * a.trend));
    f.suspects = s.slice(0, 4);
  }

  const blockStats: Record<string, BlockRow> = {};
  for (const f of findings) {
    for (const id of f.blocks) {
      const row = (blockStats[id] ??= { block: id, builds: 0, strong: 0, weak: 0, meanExcess: 0 });
      row.builds++;
      row.meanExcess += f.excess;
      if (f.excessLow > o.margin) row.strong++;
      if (f.excessHigh < -o.margin) row.weak++;
    }
  }
  const blocks = Object.keys(blockStats)
    .sort()
    .map((id) => ({ ...blockStats[id], meanExcess: blockStats[id].meanExcess / blockStats[id].builds }));
  findings.sort((a, b) => b.excess - a.excess || (a.id < b.id ? -1 : 1));
  return { slope, budget: o.budget, margin: o.margin, matches: xs.length, findings, terms, blocks };
}

function pct(x: number, signed = false): string {
  const v = (x * 100).toFixed(0);
  return (signed && x >= 0 ? "+" : "") + v + " %";
}

function findingLines(f: Finding, rank: number): string[] {
  const lines: string[] = [];
  lines.push(
    `${String(rank).padStart(3)}. ${f.id}  ${pct(f.rate)} of ${f.games} (${pct(f.low)} to ${pct(f.high)}), expected ${pct(f.expected)}, excess ${pct(f.excess, true)}; P(E) ${f.price} at the budget; ${f.origin}`,
  );
  lines.push(f.description);
  const top = Object.keys(f.shares)
    .filter((t) => Math.abs(f.shares[t]) >= 0.03)
    .sort((a, b) => f.shares[b] - f.shares[a])
    .slice(0, 8)
    .map((t) => `${t} ${pct(f.shares[t])}`);
  lines.push(`     per match: ${f.casts.toFixed(0)} casts, ${f.kills.toFixed(1)} kills, ${f.deaths.toFixed(1)} deaths, ${f.minutes.toFixed(1)} minutes; P(E) in play ${f.priceAt.map((p) => p.toFixed(0)).join(" / ")}`);
  lines.push(`     price: ${top.join(", ")}`);
  if (f.suspects.length > 0) lines.push(`     ${f.excess >= 0 ? "looks too cheap" : "looks too dear"}: ${f.suspects.map((s) => `${s.term} (${pct(s.share)} of the price, trend ${s.trend >= 0 ? "+" : ""}${s.trend.toFixed(2)})`).join(", ")}`);
  return lines;
}

/** The report as text: ranking from both ends, terms, blocks. */
export function formatReport(r: Report, top = 20): string {
  const lines: string[] = [];
  lines.push(`${r.findings.length} builds, ${r.matches} matches. Slope of winning against the price ratio: ${r.slope.toFixed(2)} (a build that has spent 10 % more is expected to win ${pct(sigmoid(r.slope * Math.log(1.1)))}).`);
  lines.push(`Breakdowns are taken at a budget of ${r.budget} Credits. "Strong" and "weak" mean: the whole interval lies more than ${pct(r.margin)} above or below the expectation.`);
  lines.push("");
  lines.push(`== The ${Math.min(top, r.findings.length)} builds that win most above what their price lets expect`);
  r.findings.slice(0, top).forEach((f, i) => lines.push(...findingLines(f, i + 1)));
  lines.push("");
  lines.push(`== The ${Math.min(top, r.findings.length)} builds that win least`);
  r.findings
    .slice(-top)
    .reverse()
    .forEach((f, i) => lines.push(...findingLines(f, i + 1)));
  lines.push("");
  lines.push("== Price terms: excess that goes with a term's share of the price (positive: too cheap, negative: too dear)");
  lines.push(["term".padEnd(44), "builds".padStart(6), "share".padStart(7), "excess".padStart(8), "trend".padStart(7), " verdict"].join(" "));
  for (const t of r.terms) lines.push([t.term.padEnd(44), String(t.builds).padStart(6), pct(t.meanShare).padStart(7), pct(t.weightedExcess, true).padStart(8), ((t.coefficient >= 0 ? "+" : "") + t.coefficient.toFixed(2)).padStart(7), " " + t.verdict].join(" "));
  lines.push("");
  lines.push("== Blocks: in how many builds, how many of them clearly strong, how many clearly weak");
  lines.push(["block".padEnd(22), "builds".padStart(6), "strong".padStart(7), "weak".padStart(6), "mean excess".padStart(12)].join(" "));
  for (const b of r.blocks) lines.push([b.block.padEnd(22), String(b.builds).padStart(6), String(b.strong).padStart(7), String(b.weak).padStart(6), pct(b.meanExcess, true).padStart(12)].join(" "));
  return lines.join("\n");
}
