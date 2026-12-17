// Many matches' feel numbers (feel.ts) as one report: the 10th percentile, the median and the 90th of every
// quantity a player would notice, with the sample each stands on.
import type { Death, MatchFeel, SeatFeel, Trip } from "./feel.ts";
import { IDLE_SECONDS, LANE_SECONDS, PRICE_MINUTES, SLICE_SECONDS } from "./feel.ts";

/** One played match: who sat where, who won, and what it felt like. */
export interface FeelRecord {
  map: string;
  mode: string;
  seed: number;
  /** Bot type of every seat, team A first. */
  bots: string[];
  winner: string | null;
  finished: boolean;
  feel: MatchFeel;
}

export interface Spread {
  n: number;
  p10: number;
  median: number;
  p90: number;
  mean: number;
}

export function spread(values: number[]): Spread {
  const v = values.filter((x) => Number.isFinite(x)).sort((a, b) => a - b);
  if (v.length === 0) return { n: 0, p10: 0, median: 0, p90: 0, mean: 0 };
  const at = (q: number): number => {
    const i = (v.length - 1) * q;
    const lo = Math.floor(i);
    return v[lo] + (v[Math.min(v.length - 1, lo + 1)] - v[lo]) * (i - lo);
  };
  return { n: v.length, p10: at(0.1), median: at(0.5), p90: at(0.9), mean: v.reduce((a, b) => a + b, 0) / v.length };
}

export interface FeelReport {
  matches: number;
  unfinished: number;
  spreads: Record<string, Spread>;
  shares: Record<string, { part: number; of: number }>;
  byBot: Record<string, Record<string, Spread>>;
}


export function aggregate(records: FeelRecord[]): FeelReport {
  const sp: Record<string, number[]> = {};
  const sh: Record<string, { part: number; of: number }> = {};
  const bots: Record<string, Record<string, number[]>> = {};
  const add = (name: string, ...values: number[]): void => void (sp[name] ??= []).push(...values);
  const share = (name: string, part: number, of: number): void => {
    const s = (sh[name] ??= { part: 0, of: 0 });
    s.part += part;
    s.of += of;
  };
  const bot = (type: string, name: string, value: number): void => void ((bots[type] ??= {})[name] ??= []).push(value);
  for (const r of records) {
    const m = r.feel;
    const minutes = m.seconds / 60;
    add("match length, minutes", minutes);
    if (m.firstContactSecond !== null) add("first damage between Operatives, second", m.firstContactSecond);
    if (m.firstBloodSecond !== null) add("first kill, second", m.firstBloodSecond);
    share("matches without a kill", m.firstBloodSecond === null ? 1 : 0, 1);
    add("kills per match", m.kills);
    add("kills per 10 minutes", (m.kills / minutes) * 10);
    for (const t of m.referenceTtk) add(`reference: seconds of basic attacks to kill the Operative opposite, minute ${t.minute}`, t.seconds);
    const falls: number[][] = [[], []];
    for (const s of m.structures) falls[s.team].push(s.second);
    for (const list of falls) list.sort((a, b) => a - b).forEach((second, i) => add(`structure ${i + 1} of a team falls, minute`, second / 60));
    add("last change of the Credit lead, share of the match", m.lastLeadChangeSecond / m.seconds);
    share("matches in which the Credit lead never changed hands", m.lastLeadChangeSecond === 0 ? 1 : 0, 1);
    if (m.leaderAt4 >= 0 && (r.winner === "A" || r.winner === "B")) share("the side ahead in Credits at minute 4 wins", (r.winner === "A" ? 0 : 1) === m.leaderAt4 ? 1 : 0, 1);
    for (const s of m.seats) seat(r, m, s);
  }
  function seat(r: FeelRecord, m: MatchFeel, s: SeatFeel): void {
    const type = r.bots[s.seat] ?? "?";
    const minutes = m.seconds / 60;
    if (s.firstPurchaseSecond !== null) {
      add("first purchase after the start, second", s.firstPurchaseSecond);
      add("Credits held at the first purchase", s.firstPurchaseCredits);
      bot(type, "first purchase, s", s.firstPurchaseSecond);
    }
    share("seats that never bought after the start", s.firstPurchaseSecond === null ? 1 : 0, 1);
    if (s.firstProgramSecond !== null) add("first Program bought, second", s.firstProgramSecond);
    add("purchases per seat and match", s.purchases);
    share("purchases made while dead", s.purchasesWhileDead, s.purchases);
    s.slices.forEach((slice, i) => {
      const length = Math.min(SLICE_SECONDS, m.seconds - i * SLICE_SECONDS) / 60;
      if (length < 0.5) return;
      const label = `minutes ${(i * SLICE_SECONDS) / 60} to ${((i + 1) * SLICE_SECONDS) / 60}`;
      add(`Credits per minute, ${label}`, slice.earned / length);
      share(`from last hits, ${label}`, slice.lastHits, slice.earned);
      share(`from kills and assists, ${label}`, slice.takedowns, slice.earned);
      share(`passive, ${label}`, slice.passive, slice.earned);
    });
    PRICE_MINUTES.forEach((minute, i) => s.priceAt[i] !== undefined && add(`build price at minute ${minute}`, s.priceAt[i]));
    add("Credits unspent, share of all earned (mean over the match)", s.unspentShare);
    add("deaths per seat and match", s.deaths.length);
    bot(type, "deaths per match", s.deaths.length);
    for (const d of s.deaths) death(d);
    add("dead, share of the match", s.deadSeconds / m.seconds);
    bot(type, "dead, share", s.deadSeconds / m.seconds);
    const uplinks = s.trips.filter((t) => t.via === "uplink");
    add("Uplink casts per seat and match", uplinks.length);
    add("Uplink casts per seat and 10 minutes", (uplinks.length / minutes) * 10);
    bot(type, "Uplink casts per match", uplinks.length);
    add("walks home per seat and match", s.trips.length - uplinks.length);
    for (const t of s.trips) trip(t);
    const away = s.trips.reduce((n, t) => n + (t.awaySeconds ?? 0), 0);
    add("away on trips home, share of the match", away / m.seconds);
    bot(type, "away on trips, share", away / m.seconds);
    add("in the own base while alive, share of the match", s.baseSeconds / m.seconds);
    add("nothing happens (10 s and longer), share of the time alive", s.aliveSeconds > 0 ? s.idleSeconds / s.aliveSeconds : 0);
    bot(type, "nothing happens, share", s.aliveSeconds > 0 ? s.idleSeconds / s.aliveSeconds : 0);
    // A trip home is itself a stretch without an action; what is left is waiting in the lane or walking to it.
    const awayIdle = s.trips.reduce((n, t) => n + ((t.awaySeconds ?? 0) >= IDLE_SECONDS ? (t.awaySeconds as number) : 0), 0);
    add("nothing happens outside trips home, share of the time alive", s.aliveSeconds > 0 ? Math.max(0, s.idleSeconds - awayIdle) / s.aliveSeconds : 0);
    add("out of play (dead, on a trip home or idle), share of the match", Math.min(1, (s.deadSeconds + Math.max(away, s.idleSeconds)) / m.seconds));
    add("last hits per minute", s.lastHits / minutes);
    lane(m, s);
    share("last hits of the enemy Drones that died near the seat", s.lastHits, s.dronesDiedNear);
  }
  // The early lane: what an Operative loses to the wave, to the Operative opposite and to towers, and earns.
  function lane(m: MatchFeel, s: SeatFeel): void {
    const laneMinutes = Math.min(LANE_SECONDS, m.seconds) / 60;
    const t = s.laneTaken;
    add("lane, minutes 0 to 10: Integrity lost to enemy Drones per minute", t.drone / laneMinutes);
    add("lane, minutes 0 to 10: Integrity lost to enemy Operatives per minute", t.operative / laneMinutes);
    add("lane, minutes 0 to 10: Integrity lost to enemy towers per minute", t.structure / laneMinutes);
    share("lane, minutes 0 to 10: Integrity lost that came from Drones", t.drone, t.drone + t.operative + t.structure);
    add("lane, minutes 0 to 10: deaths per seat", s.deaths.filter((d) => d.second < LANE_SECONDS).length);
    add("lane, minutes 0 to 10: Uplink casts per seat", s.trips.filter((x) => x.via === "uplink" && x.second < LANE_SECONDS).length);
    const early = s.slices.slice(0, LANE_SECONDS / SLICE_SECONDS);
    add("lane, minutes 0 to 10: Credits earned, start included", early.reduce((n, x) => n + x.earned, 0));
    add("lane, minutes 0 to 10: Credits from last hits", early.reduce((n, x) => n + x.lastHits, 0));
  }
  function death(d: Death): void {
    if (d.ttkSeconds !== null) {
      add("time to kill, seconds", d.ttkSeconds);
      add("basic attacks that hit in the killing engagement", d.attackHits);
      add("direct Program hits in the killing engagement", d.programHits);
    }
    share("deaths without damage from an enemy Operative", d.ttkSeconds === null ? 1 : 0, 1);
    share("deaths under an enemy tower", d.underTower ? 1 : 0, 1);
    share("deaths dealt by a Drone", d.source === "drone" ? 1 : 0, 1);
    share("deaths dealt by a tower", d.source === "structure" ? 1 : 0, 1);
    share("deaths during which an own structure fell", d.structuresLost > 0 ? 1 : 0, 1);
    add("respawn, seconds", d.respawnSeconds);
    const bucket = d.second < 240 ? "minutes 0 to 4" : d.second < 480 ? "minutes 4 to 8" : d.second < 720 ? "minutes 8 to 12" : "after minute 12";
    add(`respawn, seconds, death in ${bucket}`, d.respawnSeconds);
  }
  function trip(t: Trip): void {
    const kind = t.via === "uplink" ? "Uplink" : "walk home";
    if (t.via === "uplink") {
      share("Uplink channels completed", t.outcome === "completed" ? 1 : 0, 1);
      share("Uplink channels broken", t.outcome === "broken" ? 1 : 0, 1);
      if (t.outcome === "completed" && t.backSeconds !== null) add("Uplink: channel start to back within 12 m of the place left, seconds", t.backSeconds);
    }
    if (t.outcome !== "completed") return;
    if (t.awaySeconds !== null) add(`${kind}: last action in the lane to first action back, seconds`, t.awaySeconds);
    share(`${kind}: trips with a purchase`, t.shopped ? 1 : 0, 1);
    add(`${kind}: Integrity share when leaving`, t.integrityShare);
    add(`${kind}: Credits carried home`, t.credits);
  }
  const spreads: Record<string, Spread> = {};
  for (const name of Object.keys(sp)) spreads[name] = spread(sp[name]);
  const byBot: Record<string, Record<string, Spread>> = {};
  for (const type of Object.keys(bots).sort()) {
    byBot[type] = {};
    for (const name of Object.keys(bots[type])) byBot[type][name] = spread(bots[type][name]);
  }
  return { matches: records.length, unfinished: records.filter((r) => !r.finished).length, spreads, shares: sh, byBot };
}

const fmt = (x: number): string => (Math.abs(x) >= 100 ? x.toFixed(0) : Math.abs(x) >= 10 ? x.toFixed(1) : x.toFixed(2));

export function formatFeel(report: FeelReport, title: string): string {
  const lines = [title, `${report.matches} matches, ${report.unfinished} not finished`, "", "quantity".padEnd(78) + "n".padStart(6) + "p10".padStart(9) + "median".padStart(9) + "p90".padStart(9) + "mean".padStart(9)];
  for (const name of Object.keys(report.spreads)) {
    const s = report.spreads[name];
    lines.push(name.padEnd(78) + String(s.n).padStart(6) + fmt(s.p10).padStart(9) + fmt(s.median).padStart(9) + fmt(s.p90).padStart(9) + fmt(s.mean).padStart(9));
  }
  lines.push("", "share".padEnd(78) + "part".padStart(9) + "of".padStart(9) + "%".padStart(7));
  for (const name of Object.keys(report.shares)) {
    const s = report.shares[name];
    lines.push(name.padEnd(78) + fmt(s.part).padStart(9) + fmt(s.of).padStart(9) + (s.of > 0 ? ((100 * s.part) / s.of).toFixed(0) : "-").padStart(7));
  }
  const columns = Object.keys(Object.values(report.byBot)[0] ?? {});
  lines.push("", "medians per bot type".padEnd(24) + columns.map((c) => c.padStart(24)).join(""));
  for (const type of Object.keys(report.byBot)) lines.push(type.padEnd(24) + columns.map((c) => fmt(report.byBot[type][c]?.median ?? 0).padStart(24)).join(""));
  return lines.join("\n") + "\n";
}

