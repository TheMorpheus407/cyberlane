// What the loading screen shows (it is there so that all players start in sync and the world can build up
// in full): the map, both teams with their figures and every player's progress, then the
// countdown to the match clock. Pure: the screen (loadingView.ts) only draws this.
import type { FigureId, MatchLoading, MatchStart, TeamName } from "@cyberlane/protocol";
import { mapLabel, modeLabel } from "../../menu/playModel.ts";

/** The models' bytes since the match began to load (downloads.ts). */
export interface LoadBytes {
  /** Arrived over the network. */
  received: number;
  /** Announced by the downloads started so far. */
  expected: number;
  /** Taken from the copies kept on this computer. */
  kept: number;
}

/** How far the own client has got, by part (matchLoader.ts). */
export interface LoadParts {
  bytes: LoadBytes;
  /** Models built (world parts and figures that arrived or failed), of all the match needs. */
  models: { done: number; total: number };
  sounds: boolean;
  /** The world view is built with the whole kit. */
  built: boolean;
  /** Frames drawn behind the screen, of those the warm-up needs. */
  frames: { done: number; total: number };
  /** Nothing is loading any more for the start view (buildings and fixtures stream by what the camera sees). */
  settled: boolean;
}

// Shares of the bar: at the quality Meshy delivers the download is most of the wait, building the models next.
const WEIGHTS = { download: 0.45, models: 0.25, sounds: 0.05, built: 0.05, frames: 0.1, settled: 0.1 };

const share = (p: { done: number; total: number }): number => (p.total > 0 ? Math.min(1, p.done / p.total) : 1);

/** What has arrived of what was announced, a kept copy counting as arrived; all of it once every model is built. */
function downloaded(p: LoadParts): number {
  if (p.models.done >= p.models.total) return 1;
  const all = p.bytes.expected + p.bytes.kept;
  return all > 0 ? Math.min(1, (p.bytes.received + p.bytes.kept) / all) : 0;
}

/** The own progress, 0 to 1; 1 only when every part is done. */
export function loadProgress(p: LoadParts): number {
  const sum = WEIGHTS.download * downloaded(p) + WEIGHTS.models * share(p.models) + WEIGHTS.sounds * (p.sounds ? 1 : 0)
    + WEIGHTS.built * (p.built ? 1 : 0) + WEIGHTS.frames * share(p.frames) + WEIGHTS.settled * (p.settled ? 1 : 0);
  return Math.min(1, Math.max(0, Math.round(sum * 1000) / 1000));
}

/** Megabytes as the screen writes them: whole above ten, one decimal below. */
function megabytes(bytes: number): string {
  const mb = bytes / 1e6;
  return mb >= 10 ? String(Math.round(mb)) : mb.toFixed(1);
}

/** The own loading in words: what is downloaded, how fast, what came from this computer, what is built. */
export function loadDetail(p: LoadParts, rate: number): string {
  const models = `building ${p.models.done} of ${p.models.total} models`;
  if (p.models.done < p.models.total) {
    const kept = p.bytes.kept > 0 ? ` · ${megabytes(p.bytes.kept)} MB from this computer` : "";
    if (p.bytes.expected === 0) return p.bytes.kept > 0 ? `Loading from this computer · ${megabytes(p.bytes.kept)} MB · ${models}` : `Starting the downloads · ${models}`;
    const speed = rate > 0 ? ` · ${megabytes(rate)} MB/s` : "";
    return `Downloading ${megabytes(p.bytes.received)} of ${megabytes(p.bytes.expected)} MB${speed}${kept} · ${models}`;
  }
  return p.settled ? "Ready" : "Drawing the match";
}

export interface LoadingSeat {
  seat: number;
  name: string;
  figure: FigureId;
  you: boolean;
  /** "bot": ready by nature; "late": the clock runs without this player, who joins when loaded. */
  state: "bot" | "loading" | "ready" | "late";
  /** 0 to 100. */
  percent: number;
  label: string;
}

export interface LoadingTeam {
  team: TeamName;
  title: string;
  own: boolean;
  seats: LoadingSeat[];
}

export interface LoadingScreen {
  /** False once the own client is ready and the server counts down or runs the clock. */
  visible: boolean;
  /** The map's id, for its key image. */
  mapId: string;
  map: string;
  mode: string;
  /** The own team first. */
  teams: LoadingTeam[];
  status: string;
  /** Seconds left in the countdown, shown over the match; null outside it. */
  countdown: number | null;
}

export interface OwnLoading {
  progress: number;
  ready: boolean;
  /** The own loading in words (loadDetail). */
  detail: string;
}

/** `status` with `statusAt`: the server's last word and when it came (performance.now()); `now` the same clock. */
export function loadingScreen(match: MatchStart, status: MatchLoading | null, statusAt: number, own: OwnLoading, now: number): LoadingScreen {
  const phase = status?.phase ?? "loading";
  const left = status ? Math.max(0, status.ms - (now - statusAt)) : 0;
  const seats = match.roster.map((r): LoadingSeat => {
    const you = r.seat === match.seat;
    const ready = you ? own.ready : (status?.ready[r.seat] ?? r.bot !== null);
    const progress = you ? own.progress : (status?.progress[r.seat] ?? 0);
    const state = r.bot !== null ? "bot" : ready ? "ready" : phase === "loading" ? "loading" : "late";
    const percent = state === "bot" || state === "ready" ? 100 : Math.min(99, Math.floor(progress * 100));
    const label = state === "bot" ? "Bot" : state === "ready" ? "Ready" : state === "late" ? `Joins late · ${percent} %` : `${percent} %`;
    return { seat: r.seat, name: r.name, figure: r.figure, you, state, percent, label };
  });
  const teams = (["A", "B"] as const).map((team): LoadingTeam => ({
    team,
    own: team === match.team,
    title: team === match.team ? "Your team" : "Enemy team",
    seats: seats.filter((s) => match.roster[s.seat].team === team),
  }));
  if (teams[1].own) teams.reverse();
  const waiting = seats.filter((s) => s.state === "loading" && !s.you).length;
  const seconds = Math.ceil(left / 1000);
  let statusText: string;
  if (!own.ready) statusText = phase === "loading" ? `${Math.min(99, Math.floor(own.progress * 100))} % · ${own.detail}` : `The match has started · you join when loaded · ${own.detail}`;
  else if (phase !== "loading") statusText = "Everybody is in";
  else statusText = `Waiting for ${waiting} ${waiting === 1 ? "player" : "players"} · the match starts at the latest in ${seconds} s`;
  return {
    visible: !(own.ready && phase !== "loading"),
    mapId: match.mapId,
    map: mapLabel(match.mapId),
    mode: modeLabel(match.modeId),
    teams,
    status: statusText,
    countdown: own.ready && phase === "countdown" && left > 0 ? Math.max(1, seconds) : null,
  };
}
