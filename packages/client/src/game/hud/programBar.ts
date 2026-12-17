import { el, setText, setValue } from "./dom.ts";
import { SLOTS_PER_LAYER, type ActionBarModel, type SlotModel } from "./actionBarModel.ts";
import { fillTip, UPLINK_NOTE } from "./programTip.ts";
import type { TransientLayoutView } from "./transientLayoutView.ts";

class ProgramSlot {
  readonly root: HTMLButtonElement;
  private readonly image: HTMLImageElement;
  private readonly key: HTMLElement;
  private readonly charges: HTMLElement;
  private readonly chargeTime: HTMLElement;
  private readonly sweep: HTMLElement;
  private readonly cost: HTMLElement;
  private readonly lock: HTMLElement;
  private readonly stage: HTMLElement;
  private drawn = false;
  private lastKey = "";
  private lastIconUrl: string | undefined;
  private lastIconFilter: string | undefined;
  private lastHint: string | undefined;
  private lastCharges: string | undefined;
  private lastChargeTime: string | undefined;
  private lastCost: string | undefined;
  private lastCostLabel: string | undefined;
  private lastLock: string | null | undefined;
  private lastLockText: string | undefined;
  private lastStageLabel: string | undefined;
  private lastStageFill = -1;
  private lastAiming = false;
  private lastFlash = false;
  private lastOn = false;
  private lastHasProgram = false;
  private lastRecharge = -1;
  private sweepAngle: string | null = null;
  private readonly innate: boolean;

  constructor(parent: HTMLElement, innate: boolean, select: () => void, hover: (on: boolean) => void) {
    this.innate = innate;
    this.root = el("button", innate ? "abar-slot abar-uplink hidden" : "abar-slot empty", parent);
    this.root.type = "button";
    this.image = el("img", "abar-icon", this.root);
    this.image.draggable = false;
    this.image.alt = "";
    this.sweep = el("span", "abar-sweep", this.root);
    this.lock = el("span", "abar-lock", this.root);
    this.key = el("span", "abar-key", this.root);
    this.charges = el("span", "abar-charges", this.root);
    this.chargeTime = el("span", "abar-charge-time", this.root);
    this.cost = el("span", "abar-cost", this.root);
    this.stage = el("span", "abar-stage hidden", this.root);
    this.root.addEventListener("pointerenter", () => hover(true));
    this.root.addEventListener("pointerleave", () => hover(false));
    this.root.addEventListener("focus", () => hover(true));
    this.root.addEventListener("blur", () => hover(false));
    this.root.addEventListener("pointerdown", (event) => {
      event.preventDefault();
      if (event.button === 0 || event.button === undefined) select();
    });
    this.root.addEventListener("click", (event) => {
      if (event.detail === 0) select();
    });
  }

  draw(model: SlotModel): void {
    const p = model.program;
    const hasP = p !== null;
    const iconUrl = p?.visual.icon.url;
    const iconFilter = p?.visual.icon.filter;
    const hint = p?.hint;
    const charges = p?.charges;
    const chargeTime = p?.chargeTime;
    const cost = p?.cost;
    const costLabel = p?.costLabel;
    const lock = p?.lock;
    const lockText = p?.lockText;
    const stageLabel = p?.stage?.label;
    const stageFill = p?.stage ? Math.round(p.stage.fill * 1000) : -1;
    const aiming = p?.aiming === true;
    const flash = p?.flash === true;
    const on = p?.on === true;
    const recharge = p?.recharge == null ? -1 : Math.round(p.recharge * 1000);
    if (
      this.drawn && model.key === this.lastKey && hasP === this.lastHasProgram
      && iconUrl === this.lastIconUrl && iconFilter === this.lastIconFilter
      && hint === this.lastHint && charges === this.lastCharges && chargeTime === this.lastChargeTime
      && cost === this.lastCost && costLabel === this.lastCostLabel
      && lock === this.lastLock && lockText === this.lastLockText
      && stageLabel === this.lastStageLabel && stageFill === this.lastStageFill
      && aiming === this.lastAiming && flash === this.lastFlash && on === this.lastOn
      && recharge === this.lastRecharge
    ) return;
    this.drawn = true;
    this.lastKey = model.key; this.lastHasProgram = hasP;
    this.lastIconUrl = iconUrl; this.lastIconFilter = iconFilter;
    this.lastHint = hint; this.lastCharges = charges; this.lastChargeTime = chargeTime;
    this.lastCost = cost; this.lastCostLabel = costLabel;
    this.lastLock = lock; this.lastLockText = lockText;
    this.lastStageLabel = stageLabel; this.lastStageFill = stageFill;
    this.lastAiming = aiming; this.lastFlash = flash; this.lastOn = on;
    this.lastRecharge = recharge;
    const states = p ? [
      p.lock ? `lock-${p.lock}` : "", p.aiming ? "aiming" : "", p.flash ? "flash" : "",
      p.on ? "on" : "", p.stage ? "recast" : "",
    ] : ["empty"];
    this.root.className = ["abar-slot", this.innate ? "abar-uplink" : "", ...states].filter(Boolean).join(" ");
    this.root.tabIndex = p ? 0 : -1;
    const description = p ? [p.hint, p.cost].filter(Boolean).join(", ") : "Empty Program slot";
    this.root.setAttribute("aria-label", `${model.key}: ${description}`);
    setText(this.key, model.key.startsWith("Shift+") ? model.key.slice(6) : model.key);
    const url = p?.visual.icon.url;
    if (!url) this.image.removeAttribute("src");
    else if (this.image.getAttribute("src") !== url) this.image.src = url;
    this.image.style.filter = p?.visual.icon.filter ?? "";
    setText(this.charges, p?.charges ?? "");
    setText(this.chargeTime, p?.chargeTime ?? "");
    setText(this.cost, p?.costLabel || (this.innate && p ? "Uplink" : ""));
    setText(this.lock, p?.lockText ?? "");
    this.sweepAngle = p?.recharge == null ? null : `${(p.recharge * 360).toFixed(1)}deg`;
    this.sweep.classList.toggle("charging", this.sweepAngle !== null);
    if (this.sweepAngle !== null) setValue(this.sweep, "--recharge", this.sweepAngle);
    this.stage.classList.toggle("hidden", !p?.stage);
    if (p?.stage) {
      setText(this.stage, p.stage.label);
      setValue(this.stage, "--fill", `${(p.stage.fill * 100).toFixed(1)}%`);
    }
  }

  report() {
    return {
      key: this.key.textContent ?? "", charges: this.charges.textContent ?? "", className: this.root.className,
      sweep: this.sweepAngle === null ? "" : `conic-gradient(transparent ${this.sweepAngle}, rgba(4, 6, 12, 0.72) 0)`,
      lock: this.lock.textContent ?? "",
    };
  }
}

export class ProgramBar {
  private readonly root: HTMLElement;
  private readonly layer: HTMLElement;
  private readonly passives: HTMLElement;
  private readonly overclock: HTMLElement;
  private readonly slots: ProgramSlot[];
  private readonly uplink: ProgramSlot;
  private readonly tip: HTMLElement;
  private tipVisual: ActionBarModel["passives"][number] | null = null;
  private lastPassives: ActionBarModel["passives"] | null = null;
  private lastInnateVisible: boolean | null = null;
  private lastShifted: boolean | null = null;
  private lastTipVisible: boolean | null = null;
  private lastOverclock: string | null = null;

  constructor(stage: HTMLElement, select: (index: number) => void, hover: (index: number, on: boolean) => void, layout?: TransientLayoutView) {
    this.root = el("section", "abar hud-frame", stage);
    this.root.setAttribute("aria-label", "Programs");
    const head = el("div", "abar-head", this.root);
    el("span", "hud-label", head, "Programs");
    this.overclock = el("span", "abar-overclock hidden", head);
    this.layer = el("span", "abar-layer", head);
    this.passives = el("div", "abar-passives", head);
    const row = el("div", "abar-row", this.root);
    const grid = el("div", "abar-grid", row);
    const create = (index: number, innate: boolean) => new ProgramSlot(innate ? row : grid, innate, () => select(index), (on) => hover(index, on));
    this.slots = Array.from({ length: SLOTS_PER_LAYER }, (_, index) => create(index, false));
    this.uplink = create(SLOTS_PER_LAYER, true);
    this.tip = el("div", "abar-tip hud-frame ptip hidden", stage);
    layout?.mount("programTip", this.tip, () => !this.tip.classList.contains("hidden"));
  }

  draw(model: ActionBarModel): void {
    for (let i = 0; i < model.visible.length; i++) this.slots[i].draw(model.visible[i]);
    this.setInnateVisible(model.innate !== null);
    if (model.innate) this.uplink.draw(model.innate);
    setText(this.layer, model.layer);
    if (model.shifted !== this.lastShifted) {
      this.lastShifted = model.shifted;
      this.layer.classList.toggle("on", model.shifted);
    }

    let passivesChanged = this.lastPassives === null || model.passives.length !== this.lastPassives.length;
    if (!passivesChanged && this.lastPassives) {
      for (let i = 0; i < model.passives.length; i++) {
        if (model.passives[i] !== this.lastPassives[i]) { passivesChanged = true; break; }
      }
    }
    if (passivesChanged) {
      this.lastPassives = model.passives.slice();
      this.passives.replaceChildren();
      for (const passive of model.passives) {
        const image = el("img", "abar-passive-icon", this.passives);
        image.src = passive.icon.url;
        image.style.filter = passive.icon.filter;
        image.title = `${passive.info.name} (passive): ${passive.desc.summary}`;
        image.alt = passive.info.name;
      }
    }

    const tipVisible = model.tooltip !== null;
    if (tipVisible !== this.lastTipVisible) {
      this.lastTipVisible = tipVisible;
      this.tip.classList.toggle("hidden", !tipVisible);
    }
    if (model.tooltip) {
      const { visual, innate } = model.tooltip;
      const kind = innate ? "uplink" : "program";
      if (visual !== this.tipVisual || kind !== this.tip.dataset.kind) {
        this.tipVisual = visual;
        this.tip.dataset.kind = kind;
        fillTip(this.tip, visual);
        if (innate) el("div", "ptip-note", this.tip, UPLINK_NOTE);
      }
    }
  }

  setInnateVisible(visible: boolean): void {
    if (visible === this.lastInnateVisible) return;
    this.lastInnateVisible = visible;
    this.uplink.root.classList.toggle("hidden", !visible);
  }

  drawOverclock(text: string): void {
    if (text === this.lastOverclock) return;
    this.lastOverclock = text;
    setText(this.overclock, text);
    this.overclock.classList.toggle("hidden", !text);
  }

  uplinkReport() {
    return this.uplink.report();
  }

  dispose(): void {
    this.root.remove();
    this.tip.remove();
  }
}
