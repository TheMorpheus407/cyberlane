// Skill rating: a mean and an uncertainty per account, mode and automation level.
//
// The method is the Bayesian approximation of Weng and Lin ("A Bayesian Approximation Method for Online Ranking",
// Journal of Machine Learning Research 12, 2011), in its Bradley-Terry form with full pairing (algorithm 1 of the
// paper). It is the method behind the OpenSkill libraries. Reasons for it, against the alternatives:
//   - It rates teams as a whole. A team's strength is the sum of its members' means, its variance the sum of their
//     variances; every member is moved by the team's result, in proportion to how uncertain the member still is.
//     Elo and Glicko rate two single players and need an invented rule for teams.
//   - It carries an uncertainty, so a new account moves fast and an established one slowly, and the matchmaker can
//     tell "new" from "average".
//   - It is a closed formula (no iteration, no factor graph), a page of arithmetic that can be tested by hand.
//   - It is free to use. TrueSkill, which it approximates, is patented and its name is a trade mark.
// This file is pure arithmetic: no clock, no storage.

export interface Rating {
  mu: number;
  sigma: number;
}

export interface RatingConfig {
  /** Rating of an account that has not played. */
  mu0: number;
  sigma0: number;
  /** Spread of a single performance around a skill. Between two well-known ratings, one beta apart is a 67 % chance. */
  beta: number;
  /** Added to the variance before every match, so that a rating never freezes and can follow a player who changes. */
  tau: number;
  /** Smallest factor a variance may shrink by in one match (keeps it positive). */
  kappa: number;
}

export const DEFAULT_RATING: RatingConfig = {
  mu0: 25,
  sigma0: 25 / 3,
  beta: 25 / 6,
  tau: 25 / 300,
  kappa: 0.0001,
};

export function initialRating(cfg: RatingConfig = DEFAULT_RATING): Rating {
  return { mu: cfg.mu0, sigma: cfg.sigma0 };
}

function teamOf(members: readonly Rating[], cfg: RatingConfig): { mu: number; var: number } {
  let mu = 0;
  let v = 0;
  for (const m of members) {
    mu += m.mu;
    v += m.sigma * m.sigma + cfg.tau * cfg.tau;
  }
  return { mu, var: v };
}

/** Chance that team `a` beats team `b`, as the model sees it before the match. */
export function winProbability(a: readonly Rating[], b: readonly Rating[], cfg: RatingConfig = DEFAULT_RATING): number {
  const ta = teamOf(a, cfg);
  const tb = teamOf(b, cfg);
  const c = Math.sqrt(ta.var + tb.var + 2 * cfg.beta * cfg.beta);
  return 1 / (1 + Math.exp((tb.mu - ta.mu) / c));
}

/**
 * New ratings after one match. `scores[i]` is team i's result; a higher score beats a lower one, equal scores are a
 * draw (for two teams: `[1, 0]`, `[0, 1]` or `[0, 0]`). The input is not changed.
 */
export function rateTeams(teams: readonly (readonly Rating[])[], scores: readonly number[], cfg: RatingConfig = DEFAULT_RATING): Rating[][] {
  if (teams.length !== scores.length) throw new Error("one score per team");
  if (teams.length < 2) throw new Error("a match needs two teams");
  for (const t of teams) if (t.length === 0) throw new Error("a team needs a member");
  const tau2 = cfg.tau * cfg.tau;
  const agg = teams.map((t) => teamOf(t, cfg));
  return teams.map((members, i) => {
    let omega = 0;
    let delta = 0;
    for (let q = 0; q < teams.length; q++) {
      if (q === i) continue;
      const c = Math.sqrt(agg[i].var + agg[q].var + 2 * cfg.beta * cfg.beta);
      const p = 1 / (1 + Math.exp((agg[q].mu - agg[i].mu) / c));
      const s = scores[i] > scores[q] ? 1 : scores[i] < scores[q] ? 0 : 0.5;
      omega += (agg[i].var / c) * (s - p);
      const gamma = Math.sqrt(agg[i].var) / c;
      delta += ((gamma * agg[i].var) / (c * c)) * p * (1 - p);
    }
    return members.map((m) => {
      const v = m.sigma * m.sigma + tau2;
      const share = v / agg[i].var;
      return {
        mu: m.mu + share * omega,
        sigma: Math.sqrt(v * Math.max(1 - share * delta, cfg.kappa)),
      };
    });
  });
}

export type Outcome = "win" | "loss" | "draw";

export interface RatedSeat<K> {
  /** Whose rating this seat plays on. The same key may sit on several seats (two bots of one type). */
  key: K;
  team: 0 | 1;
  rating: Rating;
  /** Gave up the seat before the end. */
  left?: boolean;
}

export interface SeatUpdate<K> {
  key: K;
  team: 0 | 1;
  before: Rating;
  after: Rating;
  result: Outcome;
  left: boolean;
}

/**
 * Applies the rules for a two-team match that ran to its end.
 *   - Everybody who stayed is rated on the match's result, the team as a whole.
 *   - Whoever left early is rated as having lost, whatever the team achieved without them. The others' ratings are
 *     computed from the real result, with the leaver counted as a member of the team (the match was made that way).
 * `winner` is the winning team or "draw".
 */
export function rateMatch<K>(seats: readonly RatedSeat<K>[], winner: 0 | 1 | "draw", cfg: RatingConfig = DEFAULT_RATING): SeatUpdate<K>[] {
  const teams: [Rating[], Rating[]] = [[], []];
  const index: number[] = [];
  for (const s of seats) {
    index.push(teams[s.team].length);
    teams[s.team].push(s.rating);
  }
  const real = rateTeams(teams, winner === "draw" ? [0, 0] : winner === 0 ? [1, 0] : [0, 1], cfg);
  // The same match with each side losing, for the seats that left.
  const lost: [Rating[][] | null, Rating[][] | null] = [null, null];
  return seats.map((s, i) => {
    const left = s.left === true;
    const result: Outcome = left ? "loss" : winner === "draw" ? "draw" : winner === s.team ? "win" : "loss";
    let after = real[s.team][index[i]];
    if (left && winner !== 1 - s.team) {
      lost[s.team] ??= rateTeams(teams, s.team === 0 ? [0, 1] : [1, 0], cfg);
      after = (lost[s.team] as Rating[][])[s.team][index[i]];
    }
    return { key: s.key, team: s.team, before: s.rating, after, result, left };
  });
}

/**
 * A match that was aborted (server stopped, internal error, everybody gone) changes no rating, with one exception:
 * a seat that left before the abort is rated as having lost against the other team. Seats that stayed get nothing.
 */
export function rateAbort<K>(seats: readonly RatedSeat<K>[], cfg: RatingConfig = DEFAULT_RATING): SeatUpdate<K>[] {
  const teams: [Rating[], Rating[]] = [[], []];
  const index: number[] = [];
  for (const s of seats) {
    index.push(teams[s.team].length);
    teams[s.team].push(s.rating);
  }
  const lost: [Rating[][] | null, Rating[][] | null] = [null, null];
  const out: SeatUpdate<K>[] = [];
  seats.forEach((s, i) => {
    if (s.left !== true) return;
    if (teams[0].length === 0 || teams[1].length === 0) return;
    lost[s.team] ??= rateTeams(teams, s.team === 0 ? [0, 1] : [1, 0], cfg);
    out.push({ key: s.key, team: s.team, before: s.rating, after: (lost[s.team] as Rating[][])[s.team][index[i]], result: "loss", left: true });
  });
  return out;
}

/**
 * One new rating per key. A key that sat on several seats (bots of one type) gets the mean of its seats' changes
 * and the smallest of their uncertainties, so that one match never counts twice for it.
 */
export function mergeByKey<K>(updates: readonly SeatUpdate<K>[]): Map<K, { before: Rating; after: Rating; results: Outcome[]; left: boolean }> {
  const groups = new Map<K, SeatUpdate<K>[]>();
  for (const u of updates) {
    const g = groups.get(u.key);
    if (g) g.push(u);
    else groups.set(u.key, [u]);
  }
  const out = new Map<K, { before: Rating; after: Rating; results: Outcome[]; left: boolean }>();
  for (const [key, g] of groups) {
    const before = g[0].before;
    let dmu = 0;
    let sigma = Infinity;
    for (const u of g) {
      dmu += u.after.mu - u.before.mu;
      sigma = Math.min(sigma, u.after.sigma);
    }
    out.set(key, { before, after: { mu: before.mu + dmu / g.length, sigma }, results: g.map((u) => u.result), left: g.some((u) => u.left) });
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------------------
// What a player sees: a rough tier, never the number.

export interface TierConfig {
  /** Shown until an account has played this many matches in the mode. */
  placementMatches: number;
  placementName: string;
  /** Tier names from lowest to highest, and the lower bound of each tier but the first, on `mu - 2 * sigma`. */
  names: string[];
  bounds: number[];
}

export const DEFAULT_TIERS: TierConfig = {
  placementMatches: 5,
  placementName: "Unplaced",
  names: ["Bronze", "Silver", "Gold", "Platinum", "Diamond"],
  bounds: [14, 19, 24, 29],
};

/** A cautious estimate: the skill the account very likely has at least. Used for tiers and for ordering a ladder. */
export function conservative(r: Rating): number {
  return r.mu - 2 * r.sigma;
}

export function tierOf(r: Rating, matches: number, cfg: TierConfig = DEFAULT_TIERS): string {
  if (matches < cfg.placementMatches) return cfg.placementName;
  const c = conservative(r);
  let i = 0;
  while (i < cfg.bounds.length && c >= cfg.bounds[i]) i++;
  return cfg.names[Math.min(i, cfg.names.length - 1)];
}

// ---------------------------------------------------------------------------------------------------------------
// Automation levels (spec v3, section 5). Only "full" can be enforced against a modified client, so only it is ranked.

export const LEVELS = ["human", "base", "noMovement", "full"] as const;
export type Level = (typeof LEVELS)[number];

/** The level of a mode from the `automation` entry of content/modes.json ("scripted" is the old word for "full"). */
export function levelOfMode(automation: string | undefined): Level {
  if (automation === "human" || automation === "base" || automation === "noMovement") return automation;
  return "full";
}

export function isRanked(level: Level): boolean {
  return level === "full";
}
