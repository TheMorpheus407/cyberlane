// Standing adversarial exploit hunt CLI: `npm run hunt -- --minutes 125 --workers 24 --out <folder>/run-01.md`
import * as cp from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { availableParallelism } from "node:os";
import { dirname } from "node:path";
import { BLOCKS, createPreview } from "@cyberlane/sim";
import { loadContent } from "../content.ts";
import { createPool } from "../search/pool.ts";
import { runCombatHunt } from "./combatSearch.ts";
import type { HuntRunReport } from "./report.ts";
import { formatHuntMarkdown } from "./report.ts";
import { huntRefundAndLock, huntTickCost, huntUptime } from "./runtimeProbes.ts";

function arg(name: string, fallback: string): string {
  const i = process.argv.indexOf(`--${name}`);
  return i >= 0 && process.argv[i + 1] !== undefined ? process.argv[i + 1] : fallback;
}

function numArg(name: string, fallback: number): number {
  const raw = arg(name, "");
  if (!raw) return fallback;
  const v = Number(raw);
  return Number.isFinite(v) ? v : fallback;
}

function gitShortCommit(): string {
  try {
    const fn = (cp as unknown as { spawnSync(cmd: string, args: string[], opts: { encoding: string }): { status: number; stdout: string } }).spawnSync;
    const res = fn("git", ["rev-parse", "--short", "HEAD"], { encoding: "utf8" });
    return res.status === 0 ? res.stdout.trim() : "unknown";
  } catch {
    return "unknown";
  }
}

async function main(): Promise<void> {
  if (process.argv.includes("--help")) {
    console.log(
      "Usage: npm run hunt -- [--hours N | --minutes N | --seconds N] [--workers N] [--seed N] [--pop N] [--gens N] [--ceiling 0.65] [--confirm-rounds 5] [--blocks a,b,c] [--out path.md]",
    );
    return;
  }

  const hours = numArg("hours", 0);
  const minutes = numArg("minutes", hours > 0 ? hours * 60 : 5);
  const seconds = numArg("seconds", minutes * 60);
  const workers = Math.max(1, Math.floor(numArg("workers", Math.max(1, availableParallelism() - 1))));
  const seed = Math.floor(numArg("seed", 20261121));
  const population = Math.max(6, Math.floor(numArg("pop", 24)));
  const maxGenerations = Math.max(1, Math.floor(numArg("gens", 10_000)));
  const winRateCeiling = numArg("ceiling", 0.65);
  const confirmLowerBound = numArg("lower", 0.55);
  const screenRounds = Math.max(1, Math.floor(numArg("screen-rounds", 1)));
  const confirmRounds = Math.max(1, Math.floor(numArg("confirm-rounds", 5)));
  const uptimeTrials = Math.max(4, Math.floor(numArg("uptime-trials", seconds >= 3600 ? 24 : 12)));
  const refundSeqs = Math.max(20, Math.floor(numArg("refund-seqs", seconds >= 3600 ? 240 : 80)));
  // --blocks a,b,c: the hunt plays these blocks first (the rows of the ranked checklist that are not covered).
  const targetBlocks = arg("blocks", "").split(",").filter((b) => b.length > 0);
  for (const b of targetBlocks) if (!BLOCKS[b]) throw new Error(`--blocks: unknown block "${b}"`);
  const outPath = arg("out", "");
  const runId = arg("run-id", outPath ? outPath.split("/").pop()!.replace(/\.md$/, "") : `hunt-${seed}`);

  const startedAt = new Date().toISOString();
  const startMs = Date.now();
  const deadlineMs = startMs + seconds * 1000;
  const commit = arg("commit", "") || process.env.HUNT_COMMIT || gitShortCommit();
  const verifyRounds = Math.max(0, Math.floor(numArg("verify-rounds", confirmRounds >= 3 ? 12 : 0)));

  console.log(`[hunt:${runId}] commit=${commit} workers=${workers} seed=${seed} budget=${seconds}s pop=${population} ceiling=${(winRateCeiling * 100).toFixed(0)}%`);

  // Phase 1: Runtime probes — Objectives (c) Uptime, (d) Refund/Lock, (e) Tick Cost.
  console.log(`[hunt:${runId}] running objective (c): protected status uptime search (${uptimeTrials} trials/bucket)...`);
  const uptime = huntUptime(seed, uptimeTrials);
  for (const u of uptime) {
    console.log(`  uptime ${u.bucket.padEnd(17)} max=${(u.maxObservedShare * 100).toFixed(1)}% / ${(u.ceilingShare * 100).toFixed(0)}%  ${u.breached ? "BREACH" : "ok"}`);
  }

  console.log(`[hunt:${runId}] running objective (d): buy/use/sell refund & lock fuzzer (${refundSeqs} sequences)...`);
  const refund = huntRefundAndLock(seed, refundSeqs);
  console.log(`  refund ratio=${refund.maxRefundToCostRatio.toFixed(4)} excess=${refund.maxCreditExcess} bypasses=${refund.lockBypasses}  ${refund.breached ? "BREACH" : "ok"}`);

  console.log(`[hunt:${runId}] running objective (e): 8-Operative tick-cost stress probe...`);
  const tickCost = huntTickCost(seed, 6, 15);
  console.log(`  tick max=${tickCost.maxTickMs.toFixed(2)}ms mean=${tickCost.meanTickMs.toFixed(2)}ms peakEnt=${tickCost.peakEntities}  ${tickCost.breached ? "BREACH" : "ok"}`);

  // Phase 2: Multi-threaded combat exploit search — Objectives (a) & (b).
  const content = loadContent("backstreet", "1v1");
  const preview = createPreview(content.balance, content.pricing, content.mode.windowTicks);
  const pool = createPool({ workers });

  const writeSnapshot = (combat: HuntRunReport["combat"]): HuntRunReport => {
    const clean = !combat.breached && uptime.every((u) => !u.breached) && !refund.breached && !tickCost.breached;
    const report: HuntRunReport = {
      runId,
      commit,
      startedAt,
      finishedAt: new Date().toISOString(),
      elapsedSeconds: (Date.now() - startMs) / 1000,
      workers,
      seed,
      winRateCeiling,
      confirmLowerBound,
      combat,
      uptime,
      refund,
      tickCost,
      clean,
    };
    if (outPath) {
      mkdirSync(dirname(outPath), { recursive: true });
      writeFileSync(outPath, formatHuntMarkdown(report));
      const jsonPath = outPath.endsWith(".md") ? outPath.replace(/\.md$/, ".json") : `${outPath}.json`;
      const lite = {
        ...report,
        combat: {
          ...report.combat,
          bands: report.combat.bands.map((b) => ({
            ...b,
            breaches: b.breaches.map((x) => ({ id: x.id, origin: x.origin, openingPrice: x.openingPrice, summary: x.summary, rate: x.confirm?.rate, games: x.confirm?.games, spec: x.spec })),
            cheapestBreach: b.cheapestBreach ? { id: b.cheapestBreach.id, openingPrice: b.cheapestBreach.openingPrice, rate: b.cheapestBreach.confirm?.rate } : null,
          })),
          topOverall: report.combat.topOverall.map((x) => ({ id: x.id, origin: x.origin, openingPrice: x.openingPrice, summary: x.summary, rate: x.confirm?.rate, games: x.confirm?.games, interval: x.confirm?.interval, spec: x.spec })),
          breaches: report.combat.breaches.map((x) => ({ id: x.id, origin: x.origin, openingPrice: x.openingPrice, summary: x.summary, rate: x.confirm?.rate, games: x.confirm?.games, interval: x.confirm?.interval, spec: x.spec })),
        },
      };
      writeFileSync(jsonPath, JSON.stringify(lite, null, 2) + "\n");
    }
    return report;
  };

  try {
    const combat = await runCombatHunt(pool, preview, {
      seed,
      deadlineMs,
      maxGenerations,
      population,
      winRateCeiling,
      confirmLowerBound,
      screenRounds,
      confirmRounds,
      verifyRounds,
      map: "backstreet",
      mode: "1v1",
      maxMinutes: 35,
      blocks: Object.keys(BLOCKS).sort(),
      targetBlocks,
      onProgress(state) {
        const elapsed = ((Date.now() - startMs) / 60000).toFixed(1);
        const top = state.topOverall[0];
        console.log(
          `[hunt:${runId}] gen=${state.generations} elapsed=${elapsed}m matches=${state.matchesPlayed} cands=${state.candidatesEvaluated} breaches=${state.breaches.length} best=${top ? `${top.id}@${(top.confirm!.rate * 100).toFixed(1)}%(${top.openingPrice}Cr)` : "none"}`,
        );
        writeSnapshot(state);
      },
    });
    const finalReport = writeSnapshot(combat);
    console.log(`[hunt:${runId}] DONE in ${(finalReport.elapsedSeconds / 60).toFixed(1)} min — verdict: ${finalReport.clean ? "CLEAN" : "BREACHES FOUND"}`);
    if (outPath) console.log(`[hunt:${runId}] report written to ${outPath}`);
    process.exitCode = finalReport.clean ? 0 : 1;
  } finally {
    await pool.close();
  }
}

await main();
