import type { TeamName, ViewEvent } from "@cyberlane/protocol";
import type { Settings } from "../settings.ts";
import { TEAM_COLOR } from "./colors.ts";
import { maceContact } from "./maceContact.ts";
import { CombatNumbersView } from "./combatNumbersView.ts";
import { deliveryOf, healAttribution, hitPriority, hitScale, SecondaryContacts } from "./hitFeedbackModel.ts";
import type { UnitLayer } from "./units.ts";
import type { CameraRig } from "./camera.ts";
import type { Vfx } from "./vfx.ts";

export interface CombatBody {
  x: number; y: number; team: TeamName | "N"; radius: number;
  kind: string; subtype: string; maxIntegrity: number;
}
type Damage = Extract<ViewEvent, { type: "damage" }>;
const heightOf = (p: CombatBody): number =>
  p.kind === "structure" ? 2.8 : p.subtype === "wrecker" ? 2.05 : p.kind === "operative" ? 1.16 : Math.max(0.5, p.radius * 0.95);

export class CombatFeedback {
  readonly numbers: CombatNumbersView;
  private readonly budget = new SecondaryContacts();
  private readonly preference = window.matchMedia("(prefers-reduced-motion: reduce)");
  private readonly settings: Settings;
  private readonly units: UnitLayer;
  private readonly vfx: Vfx;
  constructor(overlay: HTMLElement, settings: Settings, units: UnitLayer, vfx: Vfx) {
    this.numbers = new CombatNumbersView(overlay);
    this.settings = settings;
    this.units = units;
    this.vfx = vfx;
  }

  get reduced(): boolean { return this.preference.matches || this.settings.reducedMotion; }

  damage(event: Damage, target: CombatBody, source: CombatBody | undefined, self: number, shape: string | undefined,
    direction: { dx: number; dy: number } | undefined, now: number, rig: CameraRig, displayed = event.amount): void {
    const total = event.amount + (event.absorbed ?? 0);
    if (total <= 0) return;
    const priority = hitPriority(self, event.attacker, event.target, target.kind === "operative" || source?.kind === "operative");
    const impact = hitScale(total, target.maxIntegrity, priority, this.reduced, event.critical);
    const vx = direction?.dx ?? (source ? target.x - source.x : 0);
    const vy = direction?.dy ?? (source ? target.y - source.y : 0);
    const length = Math.hypot(vx, vy);
    const dx = length ? vx / length : 0, dy = length ? vy / length : 0;
    const slam = source?.subtype === "wrecker" && (event.sourceKind === "neutral" || event.sourceKind === "drone");
    const mace = slam ? maceContact(source, target, source.kind === "neutral" ? 1.3 : 1) : null;
    const h = mace?.h ?? heightOf(target);
    const armour = target.kind === "structure" || target.subtype === "wrecker" || (target.kind === "neutral" && target.radius >= 1.25);
    if (!armour) this.units.hit(event.target, impact, dx, dy, TEAM_COLOR[source?.team ?? "N"]);
    if (this.budget.admit(now / 1000, impact)) {
      const delivery = deliveryOf(shape, event.sourceKind === "program");
      const radius = delivery === "area" && !armour ? 0 : target.radius * 0.84;
      this.vfx.contact(mace?.x ?? target.x - dx * radius, h, mace?.y ?? target.y - dy * radius, dx, length ? dy : 1, TEAM_COLOR[source?.team ?? "N"],
        impact, length ? delivery : "target", (event.absorbed ?? 0) > 0, armour);
    }
    if (slam) this.vfx.maceContact(target.x - dx*target.radius, target.y - dy*target.radius);
    if (impact.heavy && (priority === "personal" || priority === "danger") && this.settings.screenShake && !this.reduced && rig.toScreen(target.x, h, target.y, 2, 2).visible) rig.impact(now, dx, dy);
    if (!this.settings.damageNumbers) return;
    const receipt = { target: event.target, source: event.attacker, x: target.x, y: target.y, h: h + 0.72, heavy: impact.heavy, priority, program: event.program };
    const kind = event.critical ? "crit" : event.sourceKind === "dot" ? "tick" : event.sourceKind === "program" ? "program" : "basic";
    this.numbers.model.add({ ...receipt, kind, amount: displayed }, now);
    if (event.absorbed) this.numbers.model.add({ ...receipt, kind: "shield", amount: event.absorbed }, now);
  }

  heal(target: CombatBody, id: number, amount: number, self: number, now: number, source?: number): void {
    if (!this.settings.damageNumbers) return;
    this.numbers.model.add({
      target: id, ...healAttribution(self,id,source), kind: "heal", amount, x: target.x, y: target.y, h: heightOf(target) + 0.72,
      heavy: amount >= target.maxIntegrity * 0.15
    }, now);
  }
}
