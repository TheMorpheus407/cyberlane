import type { PlayerView, RosterEntry, ViewEvent } from "@cyberlane/protocol";
import { fraction, numberFormat, playerName } from "./formatModel.ts";
import { structureName } from "./teamsModel.ts";

const sourceNames: Record<string, string> = {
  basicAttack: "Basic attack", program: "Program", daemon: "On-hit Daemon",
  dot: "Damage over time", summon: "Summon", reflect: "Reflected damage",
  world: "Environment", structure: "Structure attack", drone: "Drone attack", neutral: "Camp attack",
};

function source(view: PlayerView, roster: readonly RosterEntry[], handle: number | null) {
  if (handle === null) return { name: "Unseen attacker", team: null, seat: -1 };
  const entity = view.entities.find((candidate) => candidate.id === handle);
  if (entity?.kind === "operative") return { name: playerName(roster, entity.seat), team: entity.team, seat: entity.seat };
  if (entity?.kind === "drone") return { name: `${entity.subtype} Drone`, team: entity.team, seat: -1 };
  if (entity?.kind === "neutral") return { name: `Camp · ${entity.subtype}`, team: entity.team, seat: -1 };
  const structure = view.structures.find((candidate) => candidate.id === handle);
  if (structure) return { name: structureName(structure.kind), team: structure.team, seat: -1 };
  return { name: entity?.kind ?? "Unknown", team: entity?.team ?? null, seat: -1 };
}

function toHit(view: PlayerView, roster: readonly RosterEntry[], event: Extract<ViewEvent, { type: "damage" }>) {
  const attacker = source(view, roster, event.attacker);
  const def = view.players.find((p) => p.seat === attacker.seat)?.build.programs.find((program) => program.id === event.program);
  const suffix = event.sourceKind === "dot" ? " (over time)" : event.sourceKind === "daemon" ? " (on hit)" : "";
  return {
    tick: event.tick, who: attacker.name, team: attacker.team,
    with: event.program ? `${def?.name ?? event.program}${suffix}` : sourceNames[event.sourceKind] ?? event.sourceKind,
    amount: event.amount, absorbed: event.absorbed ?? 0, type: event.damageType,
  };
}

export type Hit = ReturnType<typeof toHit>;

export function recentHits(previous: readonly Hit[], view: PlayerView, roster: readonly RosterEntry[], events: readonly ViewEvent[], tickRate: number) {
  const hits = events.flatMap((event) => event.type === "damage" && event.target === view.self.id ? [toHit(view, roster, event)] : []);
  return [...previous, ...hits].filter((hit) => hit.tick >= view.tick - tickRate * 15);
}

export function recapModel(rows: readonly Hit[], tick: number, tickRate: number) {
  const total = rows.reduce((sum, hit) => sum + hit.amount, 0);
  const groups = new Map<string, Hit & { hits: number }>();
  for (const hit of rows) {
    const key = JSON.stringify([hit.who, hit.with, hit.type, hit.team]);
    const group = groups.get(key);
    if (group) {
      group.amount += hit.amount;
      group.hits++;
    } else {
      groups.set(key, { ...hit, hits: 1 });
    }
  }
  const lastTick = rows.at(-1)?.tick ?? tick;
  return {
    total: numberFormat.format(Math.round(total)),
    groups: [...groups.values()].sort((a, b) => b.amount - a.amount).map((group) => ({
      ...group, value: numberFormat.format(Math.round(group.amount)), share: fraction(group.amount, total),
    })),
    timeline: rows.slice(-12).map((hit) => ({
      ...hit,
      time: `${hit.tick < lastTick ? "−" : ""}${((lastTick - hit.tick) / tickRate).toFixed(1)}s`,
      value: `${numberFormat.format(Math.round(hit.amount))}${hit.absorbed > 0 ? ` (+${Math.round(hit.absorbed)} shield)` : ""}`,
    })),
  };
}

export type RecapModel = ReturnType<typeof recapModel>;
