import type { PlayerView, ProgramDef, ProgramStateView } from "@cyberlane/protocol";
import { PROGRAM_SLOTS, type Action } from "../../keybindings.ts";
import type { ProgramVisual } from "../../programs/visual.ts";
import type { ChargeWait } from "../guide/chargeWaitModel.ts";
import { fraction } from "./formatModel.ts";

export const SLOTS_PER_LAYER = PROGRAM_SLOTS / 2;

export interface VisualSource {
  of(def: ProgramDef): ProgramVisual | null;
}

export type SlotLock = "noCharge" | "noBandwidth" | "noEnergy" | "noIntegrity" | "noCredits" | "disabled" | "outOfRange" | "busy" | null;

export interface SlotStatus {
  lock: SlotLock;
  charges?: number;
  chargeWait?: ChargeWait | null;
  stage?: { next: number; of: number; left: number; total: number } | null;
}

const locks: Record<Exclude<SlotLock, null>, { short: string; text: string }> = {
  noCharge: { short: "", text: "No charge" },
  noBandwidth: { short: "BW", text: "Not enough Bandwidth" },
  noEnergy: { short: "EN", text: "Not enough Energy" },
  noIntegrity: { short: "HP", text: "Not enough Integrity" },
  noCredits: { short: "CR", text: "Not enough Credits" },
  disabled: { short: "LOCK", text: "Casting disabled" },
  outOfRange: { short: "RANGE", text: "Out of range" },
  busy: { short: "", text: "Already casting" },
};

export function programAction(slot: number): Action {
  return `program${slot + 1}`;
}

export function assignSlots(previous: readonly (string | null)[], active: readonly string[]): (string | null)[] {
  const next = previous.map((id) => id !== null && active.includes(id) ? id : null);
  for (const id of active) {
    const free = next.indexOf(null);
    if (free === -1) break;
    if (!next.includes(id)) next[free] = id;
  }
  return next;
}

function slotModel(key: string, visual: ProgramVisual | null, state: ProgramStateView | undefined, status: SlotStatus, aiming: boolean, flash: boolean) {
  if (!visual || !state) return { key, program: null };
  const charges = status.charges ?? state.charges;
  const recharge = charges < state.maxCharges ? charges < state.charges ? 0 : fraction(state.fill, 1) : null;
  const { bandwidth, energy, integrity, credits } = visual.info.cost;
  const costs = ([[bandwidth, "BW"], [energy, "EN"], [integrity, "HP"], [credits, "CR"]] as const)
    .flatMap(([value, unit]) => value > 0 ? [`${Math.round(value)} ${unit}`] : []);
  const stage = status.stage;
  return {
    key,
    program: {
      visual, recharge, aiming, flash, on: state.on, lock: status.lock,
      lockText: status.lock ? locks[status.lock].short : "",
      hint: status.chargeWait?.message ?? (status.lock ? `${visual.info.name} · ${locks[status.lock].text}` : visual.info.name),
      chargeTime: status.chargeWait?.label ?? "",
      charges: !status.chargeWait && (state.maxCharges > 1 || charges === 0) ? String(charges) : "",
      cost: costs.join(" · "),
      costLabel: costs.length > 1 ? `${costs[0]} +` : costs[0] ?? "",
      stage: stage ? { label: `${stage.next}/${stage.of} ${stage.left.toFixed(1)}s`, fill: fraction(stage.left, stage.total) } : null,
    },
  };
}

export function actionBarModel(
  self: PlayerView["self"],
  slots: readonly (string | null)[],
  uplink: ProgramDef | null,
  layer: number,
  labels: (action: Action) => string,
  visuals: VisualSource,
  status: (id: string) => SlotStatus,
  aiming: number,
  flashes: readonly number[],
  now: number,
  hover: number,
) {
  const defs = new Map(self.build.programs.map((def) => [def.id, visuals.of(def)] as const));
  const states = new Map(self.programs.map((state) => [state.id, state] as const));
  for (const state of self.programs) if (state.borrowed) defs.set(state.id, visuals.of(state.borrowed));
  const drawSlot = (slot: number, id: string | null, visual: ProgramVisual | null, label: string) =>
    slotModel(label, visual, id ? states.get(id) : undefined, id && visual && states.has(id) ? status(id) : { lock: null }, aiming === slot, now < flashes[slot]);
  const visible = slots.slice(layer * SLOTS_PER_LAYER, (layer + 1) * SLOTS_PER_LAYER).map((id, index) => {
    const slot = layer * SLOTS_PER_LAYER + index;
    return drawSlot(slot, id, id ? defs.get(id) ?? null : null, labels(programAction(slot)));
  });
  const innate = uplink ? drawSlot(PROGRAM_SLOTS, uplink.id, visuals.of(uplink), labels("uplink")) : null;
  const tip = hover === SLOTS_PER_LAYER ? innate?.program : visible[hover]?.program;
  return {
    visible, innate,
    layer: layer === 1 ? "Shift layer" : slots.slice(SLOTS_PER_LAYER).some((id) => id !== null) ? "Hold Shift for more" : "",
    shifted: layer === 1,
    passives: [...defs.values()].filter((visual): visual is ProgramVisual => visual?.info.kind === "passive"),
    tooltip: tip ? { visual: tip.visual, innate: hover === SLOTS_PER_LAYER } : null,
  };
}

export function overclockModel(seconds: number | null, boost: { regen: number; recharge: number }) {
  return seconds === null ? "" : `OVERCLOCK · Regen ×${Number((1 + boost.regen).toFixed(2))} · Recharge +${Math.round(boost.recharge * 100)}% · ${Math.ceil(seconds)}s`;
}

export type ActionBarModel = ReturnType<typeof actionBarModel>;
export type SlotModel = ActionBarModel["visible"][number];
