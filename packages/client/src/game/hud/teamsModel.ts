import type { MatchStart, PlayerView, TeamName } from "@cyberlane/protocol";
import { fraction, playerName } from "./formatModel.ts";

export const TEAMS = ["A", "B"] as const;

export function structureName(kind: string): string {
  switch (kind) {
    case "outer": return "Outer Node";
    case "middle": return "Middle Node";
    case "gate": return "Gate";
    case "core": return "Core";
    default: return kind;
  }
}

export function teamName(team: TeamName, own: TeamName): string {
  return team === own ? "Allies" : "Rivals";
}

export function teamStripModel(
  view: PlayerView,
  match: Pick<MatchStart, "roster" | "tickRate">,
  observedRespawns: ReadonlyMap<number, number> = new Map(),
) {
  const order = ["core", "gate", "middle", "outer"];
  const teams = TEAMS.map((team) => {
    const players = view.players.filter((player) => player.team === team);
    const structures = view.structures.filter((structure) => structure.team === team);
    const cores = structures.filter((structure) => structure.kind === "core");
    const lanes = [...new Set(structures.flatMap((structure) => structure.lane ?? []))].sort();
    const group = (items: typeof structures) => items.sort((a, b) => order.indexOf(a.kind) - order.indexOf(b.kind)).map((structure) => {
      const seconds = structure.status === "down" && structure.backOnlineTick !== null
        ? Math.max(0, Math.ceil((structure.backOnlineTick - view.tick) / match.tickRate)) : null;
      const state = structure.status !== "up" ? structure.status
        : structure.vulnerable ? (structure.kind === "core" ? "open" : "up") : "shielded";
      return {
        name: structureName(structure.kind), id: structure.mapId,
        glyph: structure.kind === "core" || structure.kind === "gate" ? structure.kind : "node",
        state, seconds,
        health: structure.integrity === null ? null : fraction(structure.integrity, structure.maxIntegrity),
      } as const;
    });
    return {
      team, name: teamName(team, view.team), score: players.reduce((sum, player) => sum + player.kills, 0),
      players: players.map((player) => {
        const publicRespawn = observedRespawns.get(player.seat);
        const publiclyAlive = publicRespawn !== undefined ? view.tick >= publicRespawn
          : player.deaths === 0 || view.entities.some((entity) => entity.kind === "operative" && entity.id === player.entityId) ? true : null;
        const alive = player.seat === view.seat ? view.self.alive : player.alive ?? publiclyAlive;
        const respawn = player.respawnTick ?? publicRespawn;
        const ticks = player.seat === view.seat ? view.self.respawnIn
          : respawn === undefined ? null : respawn - view.tick;
        const seconds = alive === false && ticks !== null ? Math.max(0, Math.ceil(ticks / match.tickRate)) : null;
        return {
          seat: player.seat, name: playerName(match.roster, player.seat),
          figure: match.roster.find((entry) => entry.seat === player.seat)?.figure,
          state: alive === null ? "unknown" : alive ? "alive" : "offline",
          seconds, own: player.seat === view.seat,
        };
      }),
      structures: [group(cores), ...lanes.map((lane) => group(structures.filter((structure) => structure.lane === lane)))].filter((lane) => lane.length),
    };
  });
  return teams;
}

export type TeamStripModel = ReturnType<typeof teamStripModel>;
