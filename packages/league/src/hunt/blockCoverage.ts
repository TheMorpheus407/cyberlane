// Block-level evidence of a hunt: which blocks the candidates actually carried into their matches, and what
// the search found with them. The hunt's ranked checklist of blocks is filled from this table.
import type { BuildSpec } from "@cyberlane/botclient";
import type { Evaluation } from "../search/evaluate.ts";

/** Builds with a block that must have been played before the block counts as searched. */
export const MIN_SCREENED = 8;

export interface CoverageRecord {
  id: string;
  spec: BuildSpec;
  screen: Evaluation;
  confirm: Evaluation | null;
}

export type CoverageStatus = "passed" | "not passed" | "thin" | "not generated";

export interface BlockCoverage {
  block: string;
  /** Candidates whose played build contains the block, and how many of them went through confirmation. */
  screened: number;
  confirmed: number;
  /** Best rate of a candidate with the block (confirmed if it was confirmed, else its screening rate). */
  bestRate: number;
  bestId: string;
  breaches: number;
  status: CoverageStatus;
}

/** Ids of the blocks in the Programs a build buys. The price fitting may have dropped Programs of the genome. */
export function blocksOfSpec(spec: BuildSpec): string[] {
  const seen = new Set<string>();
  const walk = (node: unknown): void => {
    if (Array.isArray(node)) {
      for (const k of node) walk(k);
      return;
    }
    if (node === null || typeof node !== "object") return;
    const n = node as Record<string, unknown>;
    if (typeof n.block === "string") seen.add(n.block);
    for (const key of Object.keys(n)) walk(n[key]);
  };
  for (const step of spec.opening) if ("program" in step && step.program.id !== "uplink") walk(step.program.root);
  return [...seen].sort();
}

export function blockCoverage(records: CoverageRecord[], blocks: string[], ceiling: number, lower: number): BlockCoverage[] {
  const rows = new Map<string, BlockCoverage>();
  for (const block of blocks) rows.set(block, { block, screened: 0, confirmed: 0, bestRate: 0, bestId: "", breaches: 0, status: "not generated" });
  for (const r of records) {
    const ev = r.confirm ?? r.screen;
    const breach = r.confirm !== null && r.confirm.rate > ceiling && r.confirm.interval.low > lower;
    for (const block of blocksOfSpec(r.spec)) {
      const row = rows.get(block);
      if (!row) continue;
      row.screened++;
      if (r.confirm !== null) row.confirmed++;
      if (breach) row.breaches++;
      if (ev.rate > row.bestRate) {
        row.bestRate = ev.rate;
        row.bestId = r.id;
      }
    }
  }
  for (const row of rows.values()) {
    row.status = row.breaches > 0 ? "not passed" : row.screened >= MIN_SCREENED ? "passed" : row.screened > 0 ? "thin" : "not generated";
  }
  return [...rows.values()].sort((a, b) => (a.block < b.block ? -1 : 1));
}

/** The target block that has been played least so far, ties in the order given. */
export function leastCovered(played: { spec: BuildSpec }[], targets: string[]): string | null {
  if (targets.length === 0) return null;
  const count = new Map<string, number>(targets.map((b) => [b, 0]));
  for (const r of played) for (const b of blocksOfSpec(r.spec)) if (count.has(b)) count.set(b, (count.get(b) ?? 0) + 1);
  let best = targets[0];
  for (const b of targets) if ((count.get(b) ?? 0) < (count.get(best) ?? 0)) best = b;
  return best;
}

export function formatBlockCoverage(rows: BlockCoverage[]): string[] {
  const lines: string[] = [];
  const by = (s: CoverageStatus): number => rows.filter((r) => r.status === s).length;
  lines.push("## Block coverage");
  lines.push("");
  lines.push(
    `A block is **passed** when at least ${MIN_SCREENED} played builds carried it and none of them is a confirmed breach; **not passed** when a confirmed breach carries it (evidence about the build, not yet about the block); **thin** below ${MIN_SCREENED} builds; **not generated** when the search's genome never produced it.`,
  );
  lines.push("");
  lines.push(`Passed ${by("passed")}, not passed ${by("not passed")}, thin ${by("thin")}, not generated ${by("not generated")} of ${rows.length}.`);
  lines.push("");
  lines.push("| Block | Status | Builds played | Confirmed | Best rate | Best build | Breaches |");
  lines.push("| --- | --- | ---: | ---: | ---: | --- | ---: |");
  for (const r of rows) {
    lines.push(`| \`${r.block}\` | ${r.status} | ${r.screened} | ${r.confirmed} | ${r.screened > 0 ? (r.bestRate * 100).toFixed(1) + "%" : "—"} | ${r.bestId ? "`" + r.bestId + "`" : "—"} | ${r.breaches} |`);
  }
  lines.push("");
  return lines;
}
