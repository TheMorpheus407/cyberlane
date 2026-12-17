import type { StructureView } from "@cyberlane/protocol";
import { clearOfTransients } from "./hud/transientLayoutModel.ts";
import { CombatNumbers, numberText } from "./combatNumbersModel.ts";
import { clearOfPanels, numberBounds, numberRise, placeNumber } from "./combatNumberLayout.ts";
import type { ScreenBounds } from "./hud/transientLayoutModel.ts";
import type { UnitVisual } from "./units.ts";
import type { CameraRig } from "./camera.ts";
import "./combatFeedback.css";

export class CombatNumbersView {
  readonly model = new CombatNumbers();
  readonly personalBounds: ScreenBounds[] = [];
  private readonly nodes = new Map<number, HTMLDivElement>();
  private readonly offsets = new Map<number, { x: number; y: number; h: number }>();
  private readonly parent: HTMLElement;
  constructor(parent: HTMLElement) { this.parent = parent; }

  draw(now: number, rig: CameraRig, width: number, height: number, reduced: boolean, units: ReadonlyMap<number, UnitVisual>, structures: readonly StructureView[], plates: readonly ScreenBounds[] = [], panels: readonly ScreenBounds[] = []): void {
    this.model.expire(now);
    const occupied: ScreenBounds[] = [...plates];
    this.personalBounds.length = 0;
    if (this.model.labels.length) {
      for (const v of units.values()) {
        if (!v.shape.barWidth || v.e.inert) continue;
        const barH = v.shape.barHeight + (v.figure?.barLift ?? 0);
        const p = rig.toScreen(v.x, barH, v.y, width, height);
        if (!p.visible) continue;
        const edge = rig.toScreen(v.x + v.shape.barWidth * 0.62, barH, v.y, width, height);
        const op = v.e.kind === "operative";
        const feet = rig.toScreen(v.x, 0, v.y, width, height);
        const half = Math.max(edge.x - p.x + 4, op ? 56 : 0);
        occupied.push({ left: p.x - half, right: p.x + half, top: p.y - (op ? 38 : 6), bottom: feet.y + 8 });
      }
    }
    if (this.model.labels.length) for (const s of structures) {
      if (!s.visible) continue;
      const head = rig.toScreen(s.x, s.status !== "up" ? 2.6 : s.kind === "core" ? 7.5 : 6.6, s.y, width, height);
      const foot = rig.toScreen(s.x + s.radius, 0, s.y + s.radius, width, height);
      if (!head.visible && !foot.visible) continue;
      const half = Math.abs(foot.x - head.x) + 8;
      occupied.push({ left: head.x-half, right: head.x+half, top: head.y-10, bottom: foot.y+7 });
    }
    const visible = new Set<number>();
    const active = new Set<number>();
    const labels = this.model.labels;
    labels.sort((a, b) => b.rank - a.rank || a.id - b.id);
    for (const label of labels) {
      active.add(label.id);
      const unit = units.get(label.target);
      let offset = this.offsets.get(label.id);
      const anchorH = offset?.h ?? (unit ? Math.max(label.h, unit.shape.barHeight + (unit.figure?.barLift ?? 0)) : label.h);
      const p = rig.toScreen(unit?.x ?? label.x, anchorH, unit?.y ?? label.y, width, height);
      if (!p.visible) continue;
      const value = numberText(label);
      const half = Math.max(18, value.length * (label.heavy ? 9 : 8) + 7);
      if (!offset) {
        const placed = placeNumber(p.x, p.y, label.slot % 2 ? -1 : 1, half, occupied, width, height);
        if (!placed && label.priority !== "danger" && label.priority !== "personal") continue;
        offset = {
          x: placed ? placed.x - p.x : (label.slot % 2 ? -1 : 1) * (half + 18),
          y: placed ? placed.y - p.y : -52 - 26 * Math.floor(label.slot / 2),
          h: anchorH,
        };
        this.offsets.set(label.id, offset);
      }
      const x = Math.max(half, Math.min(width - half, p.x + offset.x));
      const y = clearOfPanels(x, Math.max(14, Math.min(height - 14, p.y + offset.y - (reduced ? 0 : numberRise(now - label.born)))), half, 13, panels, height);
      const box = numberBounds(x, y, half, 13);
      if (label.priority === "observed" && !clearOfTransients(box, occupied)) continue;
      occupied.push(box);
      if (label.priority === "danger" || label.priority === "personal") this.personalBounds.push(box);
      visible.add(label.id);
      let node = this.nodes.get(label.id);
      if (!node) {
        node = document.createElement("div");
        node.className = `combat-number ${label.priority} ${label.kind}${label.heavy ? " heavy" : ""}`;
        this.parent.append(node);
        this.nodes.set(label.id, node);
      }
      if (node.textContent !== value) node.textContent = value;
      node.style.transform = `translate(${x.toFixed(2)}px,${y.toFixed(2)}px) translate(-50%,-50%)`;
      node.style.opacity = String(Math.min(1, (label.end - now) / (label.priority === "danger" ? 65 : 150)));
    }
    for (const [id, node] of this.nodes) if (!visible.has(id)) { node.remove(); this.nodes.delete(id); }
    for (const id of this.offsets.keys()) if (!active.has(id)) this.offsets.delete(id);
  }

  clear(): void {
    this.personalBounds.length = 0;
    this.model.labels.length = 0;
    for (const node of this.nodes.values()) node.remove();
    this.nodes.clear();
    this.offsets.clear();
  }
}
