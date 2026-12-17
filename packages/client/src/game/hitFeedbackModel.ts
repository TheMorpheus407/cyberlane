export type HitPriority = "ambient" | "observed" | "personal" | "danger";
export type Delivery = "line" | "area" | "target";

export function hitPriority(self: number, source: number | null, target: number, operative: boolean): HitPriority {
  if (target === self) return "danger";
  if (source === self) return "personal";
  return operative ? "observed" : "ambient";
}

export function healAttribution(self: number, target: number, source?: number) {
  return { source: source ?? null, priority: target === self || source === self ? "personal" as const : "observed" as const };
}

export function deliveryOf(shape: string | undefined, program: boolean): Delivery {
  if (shape === "circle" || shape === "nova" || shape === "cone") return "area";
  if (shape === "line" || shape === "move" || !program) return "line";
  return "target";
}

export function hitScale(amount: number, maxIntegrity: number, priority: HitPriority, reduced: boolean, critical = false) {
  const fraction = Math.min(1, Math.max(0, amount) / Math.max(1, maxIntegrity));
  const strength = Math.sqrt(Math.min(1, fraction / 0.30));
  const attention = { ambient: 0.40, observed: 0.73, personal: 1, danger: 1 }[priority];
  const heavy = critical || fraction >= 0.15;
  return {
    heavy, priority,
    size: (0.54 + 0.84 * strength) * attention,
    alpha: attention,
    life: heavy ? 0.29 : 0.12 + 0.09 * strength,
    flash: (0.30 + 0.42 * strength) * attention * (reduced ? 0.45 : 1),
    displacement: reduced ? 0 : (0.045 + 0.135 * strength) * attention,
    hold: heavy && !reduced && (priority === "personal" || priority === "danger") ? 0.05 : 0,
  };
}
export type HitScale = ReturnType<typeof hitScale>;

// Reserve capacity for the player even if all nearby waves land on the same frame.
export class SecondaryContacts {
  private ends: number[] = [];
  admit(now: number, hit: HitScale): boolean {
    if (hit.priority === "personal" || hit.priority === "danger") return true;
    this.ends = this.ends.filter(end => end > now);
    if (this.ends.length >= (hit.priority === "ambient" ? 5 : 8)) return false;
    this.ends.push(now + hit.life);
    return true;
  }
}
