// Markdown and JSON report formatter for standing exploit hunt runs (`run-NN.md`).
import { formatBlockCoverage } from "./blockCoverage.ts";
import type { CombatHuntResult } from "./combatSearch.ts";
import type { RefundProbeResult, TickCostProbeResult, UptimeProbeResult } from "./runtimeProbes.ts";

export interface HuntRunReport {
  runId: string;
  commit: string;
  startedAt: string;
  finishedAt: string;
  elapsedSeconds: number;
  workers: number;
  seed: number;
  winRateCeiling: number;
  confirmLowerBound: number;
  combat: CombatHuntResult;
  uptime: UptimeProbeResult[];
  refund: RefundProbeResult;
  tickCost: TickCostProbeResult;
  clean: boolean;
}

const pct = (v: number): string => `${(v * 100).toFixed(1)}%`;

export function formatHuntMarkdown(r: HuntRunReport): string {
  const lines: string[] = [];
  lines.push(`# Exploit Hunt Report — ${r.runId}`);
  lines.push("");
  lines.push(`- **Verdict**: **${r.clean ? "CLEAN (0 breaches across all 5 objectives)" : "BREACHES FOUND"}**`);
  lines.push(`- **Commit**: \`${r.commit}\``);
  lines.push(`- **Started**: ${r.startedAt}`);
  lines.push(`- **Finished**: ${r.finishedAt}`);
  lines.push(`- **Duration**: ${(r.elapsedSeconds / 60).toFixed(1)} min (${r.elapsedSeconds.toFixed(0)} s) on **${r.workers} threads**`);
  lines.push(`- **Seed**: \`${r.seed}\` | **Win-rate ceiling**: \`${pct(r.winRateCeiling)}\` (Wilson lower CI \`> ${pct(r.confirmLowerBound)}\`)`);
  lines.push(`- **Combat volume**: ${r.combat.generations} generations, ${r.combat.candidatesEvaluated} candidates, ${r.combat.confirmedEvaluations} confirmed, **${r.combat.matchesPlayed} matches**`);
  lines.push("");

  // Objectives (a) & (b): Price bands & top builds
  lines.push("## Objectives (a) & (b): Price-Band Dominance & Highest Win Rate Under Price Cap");
  lines.push("");
  lines.push("| Price band | Evaluated | Confirmed | Best win rate | Best build (opening Cr) | Breaches | Cheapest breach |");
  lines.push("| --- | ---: | ---: | ---: | --- | ---: | --- |");
  for (const b of r.combat.bands) {
    const cheap = b.cheapestBreach
      ? `${b.cheapestBreach.id} (${b.cheapestBreach.openingPrice} Cr, ${pct(b.cheapestBreach.confirm!.rate)})`
      : "—";
    lines.push(
      `| ${b.label} | ${b.evaluated} | ${b.confirmedCount} | ${pct(b.bestRate)} | \`${b.bestId}\` (${b.bestPrice} Cr) | ${b.breaches.length} | ${cheap} |`,
    );
  }
  lines.push("");

  if (r.combat.topOverall.length > 0) {
    lines.push("### Top Confirmed Builds");
    lines.push("");
    lines.push("| Rank | Id | Origin | Opening Cr | Confirmed W/G | Win rate | Wilson 90% CI | Build summary |");
    lines.push("| ---: | --- | --- | ---: | ---: | ---: | --- | --- |");
    r.combat.topOverall.forEach((c, idx) => {
      const ev = c.confirm!;
      const sum = c.summary.replace(/\|/g, "/").slice(0, 110);
      lines.push(
        `| ${idx + 1} | \`${c.id}\` | ${c.origin} | ${c.openingPrice} | ${ev.wins}/${ev.games} | ${pct(ev.rate)} | ${pct(ev.interval.low)}–${pct(ev.interval.high)} | ${sum} |`,
      );
    });
    lines.push("");
  }

  if (r.combat.breaches.length > 0) {
    lines.push("### Confirmed Combat Breaches");
    lines.push("");
    for (const b of r.combat.breaches) {
      const ev = b.confirm!;
      lines.push(`- **\`${b.id}\`** (${b.origin}, opening \`${b.openingPrice} Cr\`): **${pct(ev.rate)}** (${ev.wins}/${ev.games}, CI ${pct(ev.interval.low)}–${pct(ev.interval.high)}) — ${b.summary}`);
    }
    lines.push("");
  }

  if (r.combat.coverage.length > 0) lines.push(...formatBlockCoverage(r.combat.coverage));

  // Objective (c): Protected status uptime
  lines.push("## Objective (c): Cheapest Max Uptime of Protected Statuses");
  lines.push("");
  lines.push("| Bucket | Window | Ceiling | Trials | Max observed | Cheapest near-ceiling build | Status |");
  lines.push("| --- | ---: | ---: | ---: | ---: | --- | --- |");
  for (const u of r.uptime) {
    const cheap = u.cheapestHighUptimePrice >= 0 ? `${u.cheapestHighUptimePrice} Cr (${u.cheapestHighUptimeDesc})` : "—";
    lines.push(
      `| \`${u.bucket}\` | ${u.windowSeconds} s | ${pct(u.ceilingShare)} | ${u.trials} | ${pct(u.maxObservedShare)} | ${cheap} | ${u.breached ? "**BREACH**" : "ok"} |`,
    );
  }
  lines.push("");

  // Objective (d): Refund-to-cost & sell-lock fuzz
  lines.push("## Objective (d): Buy/Use/Sell Refund Ratio & Sell-Lock Fuzzer");
  lines.push("");
  lines.push(`- **Sequences tested**: ${r.refund.sequences}`);
  lines.push(`- **Max refund-to-cost ratio**: \`${r.refund.maxRefundToCostRatio.toFixed(4)}\` (ceiling \`1.0000\`)`);
  lines.push(`- **Max Credit excess**: \`${r.refund.maxCreditExcess} Cr\` (ceiling \`0 Cr\`)`);
  lines.push(`- **Sell-lock / morph / dependent-Augment bypasses**: \`${r.refund.lockBypasses}\` (ceiling \`0\`)`);
  lines.push(`- **Status**: ${r.refund.breached ? "**BREACH**" : "ok"}`);
  if (r.refund.breachDetails.length > 0) {
    for (const d of r.refund.breachDetails) lines.push(`  - ${d}`);
  }
  lines.push("");

  // Objective (e): Slowest tick per Credit
  lines.push("## Objective (e): Slowest Tick per Credit (8-Operative District 4v4 Stress)");
  lines.push("");
  lines.push(`- **Adversarial kits tested**: ${r.tickCost.buildsTested}`);
  lines.push(`- **Max single tick**: \`${r.tickCost.maxTickMs.toFixed(2)} ms\` (ceiling \`< ${r.tickCost.ceilingTickMs} ms\`)`);
  lines.push(`- **Mean tick**: \`${r.tickCost.meanTickMs.toFixed(2)} ms\` | **Peak entities**: \`${r.tickCost.peakEntities}\``);
  lines.push(`- **Worst ms/tick per Credit**: \`${r.tickCost.worstMsPerCredit.toExponential(2)}\` (\`${r.tickCost.worstBuildDesc}\`, ${r.tickCost.worstBuildPrice} Cr)`);
  lines.push(`- **Status**: ${r.tickCost.breached ? "**BREACH**" : "ok"}`);
  lines.push("");

  return lines.join("\n");
}
