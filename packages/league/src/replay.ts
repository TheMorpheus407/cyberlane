// Plays a command log again without bots and compares the state hash at every window boundary.
import { createContext, createWorld, hashWorld, resubmitEnvelope, step, WINNER_NONE } from "@cyberlane/sim";
import type { MatchContent } from "./content.ts";
import type { MatchLog } from "./log.ts";
import { winnerName } from "./match.ts";

export interface ReplayResult {
  ok: boolean;
  windowsChecked: number;
  /** First window whose hash differs, or -1. */
  firstMismatch: number;
  expected: string;
  actual: string;
  finalTick: number;
  finalHash: string;
  winner: string | null;
  problems: string[];
}

export function replayMatch(content: MatchContent, log: MatchLog): ReplayResult {
  const problems: string[] = [];
  const fp = log.header.content;
  if (fp.map !== content.fingerprint.map) problems.push("the map file differs from the one the log was recorded with");
  if (fp.balance !== content.fingerprint.balance) problems.push("balance.json differs from the one the log was recorded with");
  if (fp.mode !== content.fingerprint.mode) problems.push("the mode definition differs from the one the log was recorded with");
  if (fp.pricing !== content.fingerprint.pricing) problems.push("pricing.json differs from the one the log was recorded with");
  const ctx = createContext(content.map, content.balance, content.mode, content.pricing);
  const world = createWorld(ctx, log.header.seed);
  const result: ReplayResult = {
    ok: false,
    windowsChecked: 0,
    firstMismatch: -1,
    expected: "",
    actual: "",
    finalTick: 0,
    finalHash: "",
    winner: null,
    problems,
  };
  for (const entry of log.windows) {
    const hash = hashWorld(world);
    result.windowsChecked++;
    if (hash !== entry.h) {
      result.firstMismatch = entry.w;
      result.expected = entry.h;
      result.actual = hash;
      problems.push(`state hash differs at window ${entry.w} (tick ${world.tick})`);
      break;
    }
    for (const [seat, seq, cmd] of entry.c ?? []) resubmitEnvelope(ctx, world, { seat, seq, window: entry.w, cmd });
    for (let i = 0; i < ctx.windowTicks && world.winner === WINNER_NONE; i++) step(ctx, world);
  }
  result.finalTick = world.tick;
  result.finalHash = hashWorld(world);
  result.winner = winnerName(world);
  if (result.firstMismatch === -1) {
    if (result.finalHash !== log.end.h) problems.push("final state hash differs");
    if (result.finalTick !== log.end.tick) problems.push(`final tick differs: ${result.finalTick} instead of ${log.end.tick}`);
    if (result.winner !== log.end.winner) problems.push(`winner differs: ${result.winner} instead of ${log.end.winner}`);
  }
  result.ok = problems.length === 0;
  return result;
}
