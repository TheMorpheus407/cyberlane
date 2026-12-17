// What the records of a league run say about the neutral objectives (M5): how often each was taken, how often
// the team that got more of one won, how that depends on the Credit lead the team had anyway, and how often a
// team that was behind came back. Everything here is counted from `MatchRecord.objectives`.
//
// These are correlations within matches of scripts. A team that is ahead takes more objectives and wins more
// often for both reasons; the tables therefore set every take against the win rate that the same lead at the
// same match time has across all matches of the run ("reference").
import type { MatchRecord } from "./scriptLeague.ts";
import { lengthLine } from "./scriptLeague.ts";
import { wilson } from "./search/stats.ts";

/** A Credit lead (earned by the team minus earned by the other) counts as level within this many Credits. */
export const LEVEL_BAND = 500;

function pct(x: number): string {
  return (x * 100).toFixed(0).padStart(3) + " %";
}

function rateLine(wins: number, n: number): string {
  if (n === 0) return "      -";
  const ci = wilson(wins, n);
  return `${String(wins).padStart(4)}/${String(n).padEnd(4)} ${pct(wins / n)} (${(ci.low * 100).toFixed(0)} to ${(ci.high * 100).toFixed(0)} %)`;
}

/** 1 if team (0 or 1) won, 0.5 for a draw or an unfinished match, else 0. */
function won(r: MatchRecord, team: number): number {
  if (r.winner === (team === 0 ? "A" : "B")) return 1;
  if (r.winner === (team === 0 ? "B" : "A")) return 0;
  return 0.5;
}

function bucket(lead: number): 0 | 1 | 2 {
  return lead < -LEVEL_BAND ? 0 : lead > LEVEL_BAND ? 2 : 1;
}

const BUCKETS = [`behind by more than ${LEVEL_BAND}`, `within ${LEVEL_BAND}`, `ahead by more than ${LEVEL_BAND}`];

/**
 * Win rate of a team by its lead at a full minute, over both teams of every match: reference[minute][bucket] =
 * [wins, games]. Minute 1 is index 0.
 */
function reference(records: MatchRecord[]): [number, number][][] {
  const out: [number, number][][] = [];
  for (const r of records) {
    const leads = r.objectives?.leadByMinute ?? [];
    for (let m = 0; m < leads.length; m++) {
      while (out.length <= m) out.push([[0, 0], [0, 0], [0, 0]]);
      for (const team of [0, 1]) {
        const b = bucket(team === 0 ? leads[m] : -leads[m]);
        out[m][b][0] += won(r, team);
        out[m][b][1] += 1;
      }
    }
  }
  return out;
}

/** The team with more of something won this often, over the matches in which the teams differ. */
function moreWins(records: MatchRecord[], value: (r: MatchRecord, team: number) => number): [number, number, number] {
  let wins = 0;
  let n = 0;
  let level = 0;
  for (const r of records) {
    const a = value(r, 0);
    const b = value(r, 1);
    if (a === b) {
      level++;
      continue;
    }
    n++;
    wins += won(r, a > b ? 0 : 1);
  }
  return [wins, n, level];
}

/** The report as text. Records without objective data (from before M5) are left out and counted. */
export function formatObjectives(records: MatchRecord[]): string {
  const withData = records.filter((r) => r.objectives !== undefined);
  const lines: string[] = [];
  if (withData.length === 0) return "no match of these records carries objective data";
  lines.push(`${withData[0].map} ${withData[0].mode}: ${withData.length} matches with objective data${withData.length < records.length ? ` (${records.length - withData.length} without)` : ""}`);
  lines.push(lengthLine(withData));
  const mean = (f: (r: MatchRecord) => number): number => withData.reduce((n, r) => n + f(r), 0) / withData.length;
  const o = (r: MatchRecord): NonNullable<MatchRecord["objectives"]> => r.objectives as NonNullable<MatchRecord["objectives"]>;
  lines.push(
    `per match, both teams together: camps ${mean((r) => o(r).camps[0] + o(r).camps[1]).toFixed(1)}, buffs collected ${mean((r) => o(r).buffs[0] + o(r).buffs[1]).toFixed(1)} (${mean((r) => o(r).steals[0] + o(r).steals[1]).toFixed(1)} of them taken from the other team), Relay captures ${mean((r) => o(r).relayCaptures[0] + o(r).relayCaptures[1]).toFixed(1)}, Relay held ${pct(mean((r) => (o(r).relaySeconds[0] + o(r).relaySeconds[1]) / Math.max(1, r.minutes * 60)))} of the match, Relay Credits ${mean((r) => o(r).relayCredits[0] + o(r).relayCredits[1]).toFixed(0)}, Wreckers ${mean((r) => o(r).wreckers[0] + o(r).wreckers[1]).toFixed(2)}`,
  );
  lines.push("");
  lines.push("the team with more of it won (matches in which the teams differ)");
  const kinds: [string, (r: MatchRecord, team: number) => number][] = [
    ["Wreckers taken", (r, t) => o(r).wreckers[t]],
    ["Relay seconds held", (r, t) => Math.round(o(r).relaySeconds[t])],
    ["Relay captures", (r, t) => o(r).relayCaptures[t]],
    ["buffs collected", (r, t) => o(r).buffs[t]],
    ["buffs taken from the enemy", (r, t) => o(r).steals[t]],
    ["camps cleared", (r, t) => o(r).camps[t]],
  ];
  for (const [name, value] of kinds) {
    const [wins, n, level] = moreWins(withData, value);
    lines.push(`  ${name.padEnd(28)} ${rateLine(wins, n)}${level > 0 ? `   level in ${level}` : ""}`);
  }
  lines.push("");
  lines.push("takes by the lead the taking team had at that moment; reference = win rate of a team with a lead of that kind at the same minute, over all matches");
  const ref = reference(withData);
  for (const kind of ["wrecker", "relay", "steal"] as const) {
    const rows: [number, number, number, number][] = [[0, 0, 0, 0], [0, 0, 0, 0], [0, 0, 0, 0]];
    for (const r of withData) {
      for (const e of o(r).events) {
        if (e.kind !== kind) continue;
        const b = bucket(e.lead);
        rows[b][0] += won(r, e.team);
        rows[b][1] += 1;
        const minute = Math.min(ref.length - 1, Math.max(0, Math.round(e.tick / 1800) - 1));
        const cell = ref[minute]?.[b];
        if (cell && cell[1] > 0) {
          rows[b][2] += cell[0] / cell[1];
          rows[b][3] += 1;
        }
      }
    }
    const total = rows[0][1] + rows[1][1] + rows[2][1];
    lines.push(`  ${kind}: ${total} takes`);
    for (let b = 0; b < 3; b++) {
      const [wins, n, refSum, refN] = rows[b];
      if (n === 0) continue;
      const expected = refN > 0 ? refSum / refN : 0;
      lines.push(`    ${BUCKETS[b].padEnd(26)} ${pct(n / total)} of the takes; the taker won ${rateLine(wins, n)}, reference ${pct(expected)}, difference ${((wins / n - expected) * 100 >= 0 ? "+" : "") + ((wins / n - expected) * 100).toFixed(0)} points`);
    }
  }
  lines.push("");
  lines.push("coming back: the team that was behind in Credits earned at that minute won");
  for (const minute of [5, 10, 15, 20]) {
    for (const gap of [LEVEL_BAND, 2 * LEVEL_BAND]) {
      let wins = 0;
      let n = 0;
      for (const r of withData) {
        const lead = o(r).leadByMinute[minute - 1];
        if (lead === undefined || Math.abs(lead) <= gap) continue;
        n++;
        wins += won(r, lead > 0 ? 1 : 0);
      }
      lines.push(`  minute ${String(minute).padStart(2)}, behind by more than ${String(gap).padStart(4)}: ${rateLine(wins, n)}`);
    }
  }
  return lines.join("\n");
}
