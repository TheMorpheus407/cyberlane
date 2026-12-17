import type { ModeInfo } from "@cyberlane/protocol";

const MODE_LABELS: Record<string, string> = { "4v4": "4 vs 4", "4v4-human": "4 vs 4 (human window)", "2v2": "2 vs 2", "1v1": "1 vs 1" };
const MAP_LABELS: Record<string, string> = { district: "District", backstreet: "Backstreet" };

export const modeLabel = (id: string): string => MODE_LABELS[id] ?? id;
export const mapLabel = (id: string): string => MAP_LABELS[id] ?? id;

export function playModel(modes: readonly ModeInfo[], draft: { mode: string; map: string }) {
  const mode = modes.find((item) => item.id === draft.mode) ?? modes.find((item) => item.id === "4v4") ?? modes[0];
  const maps = mode?.maps ?? [];
  const map = maps.includes(draft.map) ? draft.map : maps[0] ?? "";
  const quick = modes.find((item) => item.id === "1v1" && item.maps.length > 0) ?? mode;
  return {
    modes: modes.map(({ id }) => ({ value: id, label: modeLabel(id) })),
    maps: maps.map((id) => ({ value: id, label: mapLabel(id) })),
    mode: mode?.id ?? "",
    map,
    quick: quick?.maps[0] ? { mode: quick.id, map: quick.maps[0] } : null,
  };
}

export interface HomeState {
  name: string;
  code: string;
  signedIn: boolean;
  searching: boolean;
  displaced: boolean;
  hasProfile: boolean;
  result: string;
}

export function homeModel(play: ReturnType<typeof playModel>, state: HomeState) {
  return {
    play,
    name: state.name,
    code: state.code,
    identity: state.signedIn ? "account" : "guest",
    canQueue: state.signedIn,
    searching: state.searching,
    displaced: state.displaced,
    reconnectAccount: !state.signedIn && state.hasProfile,
    result: state.signedIn ? "" : state.result,
  };
}

export type HomeView = ReturnType<typeof homeModel>;
