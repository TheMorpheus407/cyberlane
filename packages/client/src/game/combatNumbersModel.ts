import type { HitPriority } from "./hitFeedbackModel.ts";

type NumberKind = "basic" | "program" | "tick" | "crit" | "heal" | "shield";
export interface Receipt {
  target: number;
  source: number | null;
  kind: NumberKind;
  program?: string | null;
  priority: HitPriority;
  amount: number;
  heavy: boolean;
  x: number;
  y: number;
  h: number;
}
export interface CombatLabel extends Receipt {
  id: number;
  slot: number;
  rank: number;
  born: number;
  updated: number;
  end: number;
}

const rankOf = (r: Receipt): number =>
  ({ ambient: 0, observed: 2, personal: 12, danger: 12 }[r.priority]) + (r.heavy ? 3 : 0)
  + ({ tick: 0, basic: 1, heal: 2, shield: 2, program: 3, crit: 4 }[r.kind]);

export class CombatNumbers {
  readonly labels: CombatLabel[] = [];
  private sequence = 0;

  expire(now: number): void {
    for (let i = this.labels.length - 1; i >= 0; i--) if (this.labels[i].end <= now) this.labels.splice(i, 1);
  }

  add(hit: Receipt, now: number): void {
    if (hit.amount <= 0 || hit.priority === "ambient") return;
    this.expire(now);
    if (hit.program && (hit.priority === "personal" || hit.priority === "observed")) {
      // Two Operatives can cast the same program on the same target inside one label lifetime.
      // Keep the personal receipt legible when the displayed program and amount coincide.
      for (let i = this.labels.length - 1; i >= 0; i--) {
        const label = this.labels[i];
        if (label.target !== hit.target || label.program !== hit.program || label.kind !== hit.kind ||
            Math.round(label.amount) !== Math.round(hit.amount)) continue;
        if (label.priority === "personal" && hit.priority === "observed") return;
        if (label.priority === "observed" && hit.priority === "personal") this.labels.splice(i, 1);
      }
    }
    const local = this.labels.filter(label => label.target === hit.target);
    const repeat = local.find(label => now - label.updated <= 120 && label.kind === hit.kind && label.source === hit.source && label.program === hit.program && label.heavy === hit.heavy);
    const rank = rankOf(hit);
    const end = now + (rank >= 8 ? 780 : rank >= 5 ? 650 : 450);
    if (repeat) {
      repeat.amount += hit.amount;
      Object.assign(repeat, { x: hit.x, y: hit.y, h: hit.h, updated: now, end });
      return;
    }
    const personal = hit.priority === "personal" || hit.priority === "danger";
    const pool = local.length >= 2 ? local : this.labels.length >= 24 ? this.labels : [];
    if (!personal && pool.length) {
      const observed = pool.filter(label => label.priority === "observed");
      const weakest = observed.sort((a, b) => a.rank - b.rank || a.updated - b.updated)[0];
      if (!weakest || weakest.rank > rank) return;
      this.labels.splice(this.labels.indexOf(weakest), 1);
    }
    let slot = 0;
    while (this.labels.some(label => label.target === hit.target && label.slot === slot)) slot++;
    this.labels.push({ ...hit, rank, slot, id: ++this.sequence, born: now, updated: now, end });
  }
}

export function numberText(label: CombatLabel): string {
  const prefix = { basic: "", tick: "·", program: "◆", crit: "✦", shield: "⬡", heal: "+" }[label.kind];
  const sign = label.priority === "danger" && label.kind !== "heal" ? "−" : "";
  return prefix + sign + Math.max(1, Math.round(label.amount));
}
