import type { PlayerView, TeamName, ViewEvent } from "@cyberlane/protocol";
import { structureName } from "./teamsModel.ts";

export interface Banner {
  text: string;
  team: TeamName | null;
  priority: number;
}

export interface AnnouncementQueue {
  active: { banner: Banner; until: number } | null;
  waiting: readonly Banner[];
}

export const emptyAnnouncements: AnnouncementQueue = { active: null, waiting: [] };
const HOLD_MS = 2850;
const MAX_WAITING = 5;

export function advanceAnnouncements(queue: AnnouncementQueue, now: number, incoming?: Banner): AnnouncementQueue {
  const active = queue.active && now < queue.active.until ? queue.active : null;
  let waiting = queue.waiting;
  if (incoming && active?.banner.text !== incoming.text && !waiting.some((banner) => banner.text === incoming.text)) {
    waiting = [...waiting, incoming].sort((a, b) => b.priority - a.priority).slice(0, MAX_WAITING);
  }
  if (active) return active === queue.active && waiting === queue.waiting ? queue : { active, waiting };
  if (!waiting.length) return emptyAnnouncements;
  return { active: { banner: waiting[0], until: now + HOLD_MS }, waiting: waiting.slice(1) };
}

export function structureBanner(
  structure: PlayerView["structures"][number],
  change: Extract<ViewEvent, { type: "structure" }>["change"],
  own: TeamName,
  firstNode: boolean,
): Banner | null {
  const team = structure.team;
  const whose = team === own ? "Your" : "Enemy";
  if (structure.kind === "core" && change === "destroyed") return null;
  if (firstNode) return { text: `First Node down · ${whose} ${structureName(structure.kind)}`, team, priority: 2 };
  const verb = change === "destroyed" || change === "down" ? "down" : "back online";
  // Gate-down and its Core-open use the same priority to preserve their order in a busy queue.
  return { text: `${whose} ${structureName(structure.kind)} ${verb}`, team, priority: structure.kind === "gate" && change === "down" ? 3 : 1 };
}

export function coreBanners(previous: readonly TeamName[] | null, structures: PlayerView["structures"], own: TeamName) {
  const open = structures.filter((structure) => structure.kind === "core" && structure.status === "up" && structure.vulnerable).map((structure) => structure.team);
  const banners: Banner[] = previous === null ? [] : open.filter((team) => !previous.includes(team)).map((team) => ({
    text: `${team === own ? "Your" : "Enemy"} Core open`, team, priority: 3,
  }));
  return { open, banners };
}

export interface ObjectiveBannerState {
  openCores: TeamName[] | null;
  firstNodeSeen: boolean | null;
}

function isNode(structure: PlayerView["structures"][number]): boolean {
  return structure.kind === "outer" || structure.kind === "middle";
}

export function objectiveBanners(state: ObjectiveBannerState, view: PlayerView) {
  const changes = view.events.filter((event) => event.type === "structure");
  const fresh = new Set(changes.filter((event) => event.change === "destroyed").map((event) => event.structure));
  let firstNodeSeen = state.firstNodeSeen ?? view.structures.some((s) => isNode(s) && s.status === "destroyed" && !fresh.has(s.id));
  const banners: Banner[] = [];
  for (const event of changes) {
    const structure = view.structures.find((s) => s.id === event.structure);
    if (!structure) continue;
    const first = !firstNodeSeen && event.change === "destroyed" && isNode(structure);
    if (first) firstNodeSeen = true;
    const banner = structureBanner(structure, event.change, view.team, first);
    if (banner) banners.push(banner);
  }
  const cores = coreBanners(state.openCores, view.structures, view.team);
  return {
    state: { openCores: cores.open, firstNodeSeen },
    banners: [...banners, ...cores.banners],
  };
}
