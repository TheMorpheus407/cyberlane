// One match as a job: plain data in, plain data out, so that it can run in this process or in a worker thread
// and be remembered in a journal. A job names both teams (a registered build, or a build given in full), the
// map, the mode, the seed, and optionally coefficients that differ from content/pricing.json (calibration runs).
import type { BuildSpec } from "@cyberlane/botclient";
import type { PricingData } from "@cyberlane/sim";
import { createHasher } from "@cyberlane/sim";
import type { MatchContent } from "../content.ts";
import { loadContent } from "../content.ts";
import type { BotSpec } from "../match.ts";
import { runMatch } from "../match.ts";
import type { SeatTelemetry } from "../telemetry.ts";

export interface TeamSpec {
  /** Name of a registered bot type, or a label for `build`. */
  name: string;
  /** A build given in full; every seat of the team plays it. */
  build?: BuildSpec;
}

export interface MatchJob {
  map: string;
  mode: string;
  seed: number;
  a: TeamSpec;
  b: TeamSpec;
  sampleMinutes: number[];
  maxMinutes: number;
  telemetry?: boolean;
  /** Coefficients that replace those of content/pricing.json for this match. */
  coefficients?: Record<string, number>;
}

export interface TeamOutcome {
  /** Mean P(E) over the team's seats at each sample time; -1 where the match had ended before. */
  price: number[];
  /** Means per player. */
  kills: number;
  deaths: number;
  casts: number;
  lastHits: number;
  earned: number;
  /** Mean P(E) at the end of the match. */
  finalPrice: number;
}

export interface MatchOutcome {
  winner: "A" | "B" | "draw" | "none";
  minutes: number;
  a: TeamOutcome;
  b: TeamOutcome;
  wallSeconds: number;
  telemetry?: SeatTelemetry[];
}

const contents = new Map<string, MatchContent>();

function contentFor(job: MatchJob): MatchContent {
  const id = `${job.map}/${job.mode}`;
  let base = contents.get(id);
  if (!base) {
    base = loadContent(job.map, job.mode);
    contents.set(id, base);
  }
  if (!job.coefficients) return base;
  const pricing: PricingData = { version: base.pricing.version, coefficients: { ...base.pricing.coefficients } };
  for (const name of Object.keys(job.coefficients)) {
    const old = pricing.coefficients[name];
    pricing.coefficients[name] = { value: job.coefficients[name], why: old ? old.why : "set by a calibration run of the league" };
  }
  return { ...base, pricing };
}

/** Fingerprint of everything a job's result depends on besides the code: the job and the content files. */
export function jobKey(job: MatchJob): string {
  const c = contentFor({ ...job, coefficients: undefined });
  const h = createHasher();
  h.str(JSON.stringify(job));
  h.str(c.fingerprint.map + c.fingerprint.balance + c.fingerprint.mode + c.fingerprint.pricing);
  const g = createHasher();
  g.str("league-job");
  g.str(JSON.stringify([job.seed, job.a.name, job.b.name, job.map, job.mode]));
  g.str(JSON.stringify(job));
  return h.digest() + g.digest();
}

function roster(content: MatchContent, team: TeamSpec): BotSpec[] {
  return (content.mode.defaultBots ?? []).map((d) => (team.build ? { type: team.name, lane: d.lane, build: team.build } : { type: team.name, lane: d.lane }));
}

/** Runs one job in this thread. */
export function runJob(job: MatchJob): MatchOutcome {
  const content = contentFor(job);
  const { summary } = runMatch(content, {
    seed: job.seed,
    roster: roster(content, job.a),
    rosterB: roster(content, job.b),
    maxMinutes: job.maxMinutes,
    sampleMinutes: job.sampleMinutes,
    telemetry: job.telemetry === true,
    keepLog: false,
  });
  const size = content.mode.teamSize;
  const team = (first: number): TeamOutcome => {
    const out: TeamOutcome = { price: [], kills: 0, deaths: 0, casts: 0, lastHits: 0, earned: 0, finalPrice: 0 };
    for (let k = 0; k < job.sampleMinutes.length; k++) {
      const s = summary.priceSamples[k];
      if (!s) {
        out.price.push(-1);
        continue;
      }
      let sum = 0;
      for (let seat = first; seat < first + size; seat++) sum += s.prices[seat];
      out.price.push(sum / size);
    }
    for (let seat = first; seat < first + size; seat++) {
      const p = summary.players[seat];
      out.kills += p.kills / size;
      out.deaths += p.deaths / size;
      out.casts += p.casts / size;
      out.lastHits += p.lastHits / size;
      out.earned += p.creditsEarned / size;
      out.finalPrice += p.buildPrice / size;
    }
    return out;
  };
  const winner = summary.winner === "A" ? "A" : summary.winner === "B" ? "B" : summary.winner === "draw" ? "draw" : "none";
  const out: MatchOutcome = { winner, minutes: summary.durationSeconds / 60, a: team(0), b: team(size), wallSeconds: summary.wallSeconds };
  if (summary.telemetry) out.telemetry = summary.telemetry;
  return out;
}
