// Matchmaking for one queue (one mode, which fixes team size and automation level). Pure: it is given the waiting
// tickets, the bots it may use and the time, and returns the matches to start. The server's queue calls it on a timer.
//
// Rules, in the order they apply:
//   1. A ticket is one player or one invited group. A group is never split and always plays on one team.
//   2. A ticket's strength is the mean of its members' rating means.
//   3. Every ticket has a search window around its strength that starts at `initialWindow` and widens by
//      `windowPerSecond` for every second waited, up to `maxWindow`. Two tickets may meet when their strengths differ
//      by no more than the wider of their two windows. So nobody waits for ever, and nobody is matched further away
//      than `maxWindow`.
//   4. The ticket that has waited longest is served first. It takes the closest tickets that still fit into the two
//      teams until every seat is taken.
//   5. If seats stay free and the oldest ticket has waited `botFillAfterMs`, bots take the free seats. Before that
//      the ticket keeps waiting for people.
//   6. Teams: among all ways to put the tickets on two teams, take the one with the most even number of people per
//      team, and among those the one with the smallest difference in summed strength.
//   7. Bots: each free seat gets the bot whose rating brings the two sums closest together; a bot type already in
//      the match is avoided while another one is about as good.
import type { Rating, RatingConfig } from "./rating.ts";
import { DEFAULT_RATING, winProbability } from "./rating.ts";

export interface TicketMember {
  key: string;
  rating: Rating;
}

export interface QueueTicket {
  id: string;
  members: TicketMember[];
  /** Time the ticket entered the queue, in milliseconds on the caller's clock. */
  since: number;
}

export interface BotCandidate {
  key: string;
  rating: Rating;
}

export interface MatchmakingConfig {
  initialWindow: number;
  windowPerSecond: number;
  maxWindow: number;
  /** Free seats are given to bots once the oldest ticket of a match has waited this long. */
  botFillAfterMs: number;
  /** A second bot of a type already in the match is taken only if it is this much closer to the wanted strength. */
  repeatBotPenalty: number;
}

export const DEFAULT_MATCHMAKING: MatchmakingConfig = {
  initialWindow: 2.5,
  windowPerSecond: 0.25,
  maxWindow: 12.5,
  botFillAfterMs: 20_000,
  repeatBotPenalty: 2,
};

export type ProposedSeat = { kind: "player"; key: string; ticket: string; rating: Rating } | { kind: "bot"; key: string; rating: Rating };

export interface ProposedMatch {
  tickets: string[];
  /** Team A and team B, each `teamSize` seats. */
  teams: [ProposedSeat[], ProposedSeat[]];
  /** The model's chance that team A wins; 0.5 is a perfectly even match. */
  winChanceA: number;
  /** Longest wait among the tickets, in milliseconds. */
  waitedMs: number;
}

export function ticketStrength(t: QueueTicket): number {
  let sum = 0;
  for (const m of t.members) sum += m.rating.mu;
  return sum / t.members.length;
}

export function searchWindow(waitedMs: number, cfg: MatchmakingConfig): number {
  return Math.min(cfg.maxWindow, cfg.initialWindow + (cfg.windowPerSecond * Math.max(0, waitedMs)) / 1000);
}

/** Can these group sizes be put on two teams of `teamSize`? (Subset sums; the numbers are tiny.) */
function fits(sizes: number[], teamSize: number): boolean {
  const total = sizes.reduce((a, b) => a + b, 0);
  if (total > teamSize * 2) return false;
  let reachable = new Set<number>([0]);
  for (const s of sizes) {
    const next = new Set(reachable);
    for (const r of reachable) if (r + s <= teamSize) next.add(r + s);
    reachable = next;
  }
  for (const a of reachable) if (total - a <= teamSize) return true;
  return false;
}

interface Split {
  a: QueueTicket[];
  b: QueueTicket[];
}

function bestSplit(tickets: QueueTicket[], teamSize: number): Split | null {
  const n = tickets.length;
  const strengths = tickets.map((t) => ticketStrength(t) * t.members.length);
  let people = 0;
  let total = 0;
  for (let i = 0; i < n; i++) {
    people += tickets[i].members.length;
    total += strengths[i];
  }
  // A free seat is counted at the mean strength of the people in the match: that is what a fitting bot will bring.
  const mean = total / people;
  let best: { mask: number; head: number; diff: number } | null = null;
  // The first ticket stays on team A: the mirrored split is the same match.
  for (let mask = 1; mask < 1 << n; mask += 2) {
    let sizeA = 0;
    let sumA = 0;
    for (let i = 0; i < n; i++) {
      if (mask & (1 << i)) {
        sizeA += tickets[i].members.length;
        sumA += strengths[i];
      }
    }
    const sizeB = people - sizeA;
    if (sizeA > teamSize || sizeB > teamSize) continue;
    const head = Math.abs(sizeA - sizeB);
    const diff = Math.abs(sumA + (teamSize - sizeA) * mean - (total - sumA + (teamSize - sizeB) * mean));
    if (!best || head < best.head || (head === best.head && diff < best.diff - 1e-9)) best = { mask, head, diff };
  }
  if (!best) return null;
  const split: Split = { a: [], b: [] };
  for (let i = 0; i < n; i++) (best.mask & (1 << i) ? split.a : split.b).push(tickets[i]);
  return split;
}

function seatsOf(tickets: QueueTicket[]): ProposedSeat[] {
  const out: ProposedSeat[] = [];
  for (const t of tickets) for (const m of t.members) out.push({ kind: "player", key: m.key, ticket: t.id, rating: m.rating });
  return out;
}

function sumMu(seats: ProposedSeat[]): number {
  let s = 0;
  for (const x of seats) s += x.rating.mu;
  return s;
}

/** Fills the free seats of both teams with bots. Returns false if there is no bot to use. */
function fillWithBots(teams: [ProposedSeat[], ProposedSeat[]], teamSize: number, bots: readonly BotCandidate[], cfg: MatchmakingConfig): boolean {
  const people = teams[0].length + teams[1].length;
  const free = teamSize * 2 - people;
  if (free === 0) return true;
  if (bots.length === 0) return false;
  const mean = (sumMu(teams[0]) + sumMu(teams[1])) / people;
  const used = new Map<string, number>();
  for (let n = 0; n < free; n++) {
    const freeA = teamSize - teams[0].length;
    const freeB = teamSize - teams[1].length;
    // The team with more free seats goes first; with equal numbers, the weaker one.
    const side: 0 | 1 = freeA > freeB ? 0 : freeB > freeA ? 1 : sumMu(teams[0]) <= sumMu(teams[1]) ? 0 : 1;
    const other = side === 0 ? 1 : 0;
    const freeThis = side === 0 ? freeA : freeB;
    const freeOther = side === 0 ? freeB : freeA;
    // The strength that would even the sums if every other free seat brought the mean.
    const wanted = sumMu(teams[other]) + freeOther * mean - (sumMu(teams[side]) + (freeThis - 1) * mean);
    let pick = bots[0];
    let cost = Infinity;
    for (const b of bots) {
      const c = Math.abs(b.rating.mu - wanted) + (used.get(b.key) ?? 0) * cfg.repeatBotPenalty;
      if (c < cost) {
        cost = c;
        pick = b;
      }
    }
    used.set(pick.key, (used.get(pick.key) ?? 0) + 1);
    teams[side].push({ kind: "bot", key: pick.key, rating: pick.rating });
  }
  return true;
}

/**
 * The matches that can start now. Tickets of a returned match must be taken out of the queue by the caller.
 * `bots` may be empty: then only full matches of people are made.
 */
export function findMatches(
  tickets: readonly QueueTicket[],
  teamSize: number,
  bots: readonly BotCandidate[],
  now: number,
  cfg: MatchmakingConfig = DEFAULT_MATCHMAKING,
  ratingCfg: RatingConfig = DEFAULT_RATING,
): ProposedMatch[] {
  const waiting = tickets.filter((t) => t.members.length >= 1 && t.members.length <= teamSize).sort((x, y) => x.since - y.since || (x.id < y.id ? -1 : 1));
  const taken = new Set<string>();
  const out: ProposedMatch[] = [];
  const seats = teamSize * 2;
  for (const anchor of waiting) {
    if (taken.has(anchor.id)) continue;
    const anchorStrength = ticketStrength(anchor);
    const anchorWindow = searchWindow(now - anchor.since, cfg);
    const near = waiting
      .filter((t) => t !== anchor && !taken.has(t.id))
      .map((t) => ({ t, gap: Math.abs(ticketStrength(t) - anchorStrength) }))
      .filter((x) => x.gap <= Math.max(anchorWindow, searchWindow(now - x.t.since, cfg)))
      .sort((x, y) => x.gap - y.gap || x.t.since - y.t.since);
    const chosen: QueueTicket[] = [anchor];
    let people = anchor.members.length;
    for (const { t } of near) {
      if (people === seats) break;
      if (!fits([...chosen.map((c) => c.members.length), t.members.length], teamSize)) continue;
      chosen.push(t);
      people += t.members.length;
    }
    const waitedMs = now - anchor.since;
    if (people < seats && (waitedMs < cfg.botFillAfterMs || bots.length === 0)) continue;
    const split = bestSplit(chosen, teamSize);
    if (!split) continue;
    const teams: [ProposedSeat[], ProposedSeat[]] = [seatsOf(split.a), seatsOf(split.b)];
    if (!fillWithBots(teams, teamSize, bots, cfg)) continue;
    for (const t of chosen) taken.add(t.id);
    out.push({
      tickets: chosen.map((t) => t.id),
      teams,
      winChanceA: winProbability(
        teams[0].map((s) => s.rating),
        teams[1].map((s) => s.rating),
        ratingCfg,
      ),
      waitedMs,
    });
  }
  return out;
}
