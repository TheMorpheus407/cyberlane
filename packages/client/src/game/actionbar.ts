import type { PlayerView, ProgramDef } from "@cyberlane/protocol";
import { PROGRAM_SLOTS, type KeyMap } from "../keybindings.ts";
import {
  actionBarModel, assignSlots, overclockModel, programAction, SLOTS_PER_LAYER, type SlotStatus, type VisualSource,
} from "./hud/actionBarModel.ts";
import { el } from "./hud/dom.ts";
import { ProgramBar } from "./hud/programBar.ts";
import type { TransientLayoutView } from "./hud/transientLayoutView.ts";

export type { SlotLock, SlotStatus, VisualSource } from "./hud/actionBarModel.ts";
export { fillTip, UPLINK_NOTE } from "./hud/programTip.ts";

export class ActionBar {
  static readonly UPLINK_SLOT = PROGRAM_SLOTS;
  static readonly actionOf = programAction;
  readonly slots = new Array<string | null>(PROGRAM_SLOTS).fill(null);
  private readonly bar: ProgramBar;
  private readonly parent: HTMLElement;
  private readonly keys: KeyMap;
  private readonly visuals: VisualSource;
  private readonly ownStage: HTMLElement | null;
  private uplink: ProgramDef | null = null;
  private layer = 0;
  private aiming = -1;
  private hovered = -1;
  private overclock = "";
  private revision: number | null = null;
  private readonly flashes = new Array<number>(PROGRAM_SLOTS + 1).fill(0);
  onSlotClick: ((slot: number) => void) | null = null;

  constructor(parent: HTMLElement, keys: KeyMap, visuals: VisualSource, stage?: HTMLElement, layout?: TransientLayoutView) {
    this.parent = parent;
    this.keys = keys;
    this.visuals = visuals;
    this.ownStage = stage ? null : el("div", "hud-programs", parent);
    const mount = stage ?? this.ownStage ?? parent;
    this.bar = new ProgramBar(mount, (index) => {
      this.onSlotClick?.(index === SLOTS_PER_LAYER ? ActionBar.UPLINK_SLOT : this.layer * SLOTS_PER_LAYER + index);
    }, (index, on) => {
      if (on) this.hovered = index;
      else if (this.hovered === index) this.hovered = -1;
    }, layout);
  }

  setUplink(def: ProgramDef | null): void {
    this.uplink = def;
    this.parent.classList.toggle("with-uplink", def !== null);
    this.bar.setInnateVisible(def !== null);
    this.revision = null;
  }

  get uplinkId(): string | null {
    return this.uplink?.id ?? null;
  }

  slotOf(id: string): number {
    return id === this.uplinkId ? ActionBar.UPLINK_SLOT : this.slots.indexOf(id);
  }

  assign(view: PlayerView): void {
    if (this.revision === view.self.revision) return;
    this.revision = view.self.revision;
    const active = view.self.build.programs.flatMap((def) => {
      if (def.id === this.uplinkId) return [];
      const visual = this.visuals.of(def);
      return visual && visual.info.kind !== "passive" ? [def.id] : [];
    });
    const next = assignSlots(this.slots, active);
    this.slots.splice(0, this.slots.length, ...next);
  }

  setLayer(shift: boolean): void {
    this.layer = shift ? 1 : 0;
  }

  setAiming(slot: number): void {
    this.aiming = slot;
  }

  flash(slot: number, now: number): void {
    if (slot >= 0) this.flashes[slot] = now + 260;
  }

  update(view: PlayerView, status: (id: string) => SlotStatus, now: number): void {
    this.bar.draw(actionBarModel(
      view.self, this.slots, this.uplink, this.layer, (action) => this.keys.label(action),
      this.visuals, status, this.aiming, this.flashes, now, this.hovered,
    ));
  }

  setOverclock(seconds: number | null, boost = { regen: 1, recharge: 0.3 }): void {
    this.overclock = overclockModel(seconds, boost);
    this.bar.drawOverclock(this.overclock);
  }

  overclockReport() {
    return { on: !!this.overclock, text: this.overclock };
  }

  uplinkReport() {
    return this.uplink ? this.bar.uplinkReport() : null;
  }

  dispose(): void {
    this.parent.classList.remove("with-uplink");
    this.bar.dispose();
    this.ownStage?.remove();
  }
}
