import type { MatchStart, PlayerView, ViewEvent } from "@cyberlane/protocol";

type Point = { x: number; y: number };

export function creditSources(view: PlayerView, map: MatchStart["map"]): Map<ViewEvent, number | Point | null> {
  const locations = new Map<string, (number | Point | null)[]>();
  const queue = (tick: number, reason: string, value: number | Point | null) => {
    const key = `${tick}:${reason}`;
    const positions = locations.get(key) ?? [];
    positions.push(value);
    locations.set(key, positions);
  };
  const deaths = new Map(view.events.flatMap((event) => event.type === "death" ? [[event.entity, event.tick] as const] : []));
  for (const event of view.events) {
    if (event.type === "kill") {
      const observed = view.players.find((player) => player.seat === event.victimSeat)?.entityId;
      const target = observed !== undefined && deaths.get(observed) === event.tick ? observed : null;
      if (event.killerSeat === view.seat) queue(event.tick, "kill", target);
      else if (event.assistSeats.includes(view.seat)) queue(event.tick, "assist", target);
    } else if (event.type === "structure" && event.change !== "restored") {
      const target = view.structures.find((structure) => structure.id === event.structure && structure.team !== view.team);
      if (target) queue(event.tick, "structure", target);
    } else if (event.type === "objective" && event.objective === "wrecker" && event.change === "taken" && event.team === view.team) {
      queue(event.tick, "wrecker", map.objectives.find((objective) => objective.type === "wrecker") ?? null);
    } else if (event.type === "lastHit" && !event.denied) {
      queue(event.tick, event.kind === "drone" ? "lastHit" : "camp", event.target);
    }
  }
  const result = new Map<ViewEvent, number | Point | null>();
  for (const event of view.events) {
    if (event.type !== "credits") continue;
    const position = locations.get(`${event.tick}:${event.reason}`)?.shift();
    const shownByLastHit = (event.reason === "lastHit" && position !== undefined) || (event.reason === "camp" && typeof position === "number");
    if (!shownByLastHit) result.set(event, position ?? null);
  }
  return result;
}
