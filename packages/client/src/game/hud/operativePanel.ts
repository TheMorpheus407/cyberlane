import type { RosterEntry } from "@cyberlane/protocol";
import "../../ui/concealment.css";
import { buffSvg } from "../statusMarks.ts";
import { el, setText, setValue } from "./dom.ts";
import { icon } from "./icons.ts";
import { STATS, type BuffModel, type OperativeModel } from "./operativeModel.ts";
import { portrait } from "./portrait.ts";

export class OperativePanel {
  readonly creditAnchor: HTMLElement;
  private readonly panel: HTMLElement;
  private readonly meters: { row: HTMLElement; label: HTMLElement; value: HTMLElement }[];
  private readonly stats: HTMLElement[];
  private readonly credits: HTMLElement;
  private readonly status: HTMLElement;
  private readonly buffs: HTMLElement;
  private buffKey = "";
  private buffLabels: string[] = [];
  private statusTitle = "";

  constructor(root: HTMLElement, player: RosterEntry | undefined, figureName: string) {
    this.panel = el("section", `hud-operative hud-frame team-${player?.team ?? "A"}`, root);
    this.panel.setAttribute("aria-label", "Your Operative");
    this.buffs = el("div", "hud-buffs", this.panel);
    const face = el("div", "hud-operative-face", this.panel);
    if (player) portrait(face, player.figure, true);
    const details = el("div", "hud-operative-details", this.panel);
    const head = el("div", "hud-operative-head", details);
    el("strong", "hud-operative-name", head, figureName);
    const credit = el("div", "hud-credit", head);
    this.creditAnchor = credit;
    credit.title = "Credits";
    this.credits = el("span", "hud-credit-amount", credit);
    el("span", "hud-credit-label", credit, "CR");
    this.meters = ["integrity", "bandwidth", "energy"].map((resource) => {
      const row = el("div", `hud-meter ${resource}`, details);
      return { row, label: el("span", "hud-meter-label", row), value: el("span", "hud-meter-value", row) };
    });
    const stats = el("div", "hud-stats", this.panel);
    this.stats = STATS.map(([glyph, label]) => {
      const cell = el("span", "hud-stat", stats);
      cell.title = label;
      cell.appendChild(icon(glyph));
      return el("span", "hud-stat-value", cell);
    });
    this.status = el("div", "hud-operative-status hidden", this.panel);
  }

  draw(model: OperativeModel): void {
    setText(this.credits, model.credits);
    model.meters.forEach((meter, index) => {
      const { row, value, label } = this.meters[index];
      setValue(row, "--fill", `${(meter.fill * 100).toFixed(1)}%`);
      row.classList.toggle("depleted", meter.fill === 0);
      setText(value, meter.value);
      setText(label, meter.label);
    });
    model.stats.forEach((value, index) => setText(this.stats[index], value));
    this.panel.classList.toggle("offline", model.respawn !== null);
    const status = model.respawn ?? model.status;
    setText(this.status, status);
    this.status.classList.toggle("hidden", !status);
    this.status.classList.toggle("is-concealed", model.respawn === null && model.hidden);
    const title = model.hidden ? "No enemy sees you. An attack or cast shows you for a moment." : status === "Revealed" ? "In cover, but an enemy can see you" : "";
    if (title !== this.statusTitle) {
      this.statusTitle = title;
      this.status.title = title;
    }
  }

  drawBuffs(models: BuffModel[]): void {
    if (models.length === 0 && this.buffKey === "") return;
    let key = "";
    for (let i = 0; i < models.length; i++) key += `${i ? "|" : ""}${models[i].name}:${models[i].time}`;
    if (key !== this.buffKey) {
      this.buffKey = key;
      this.buffs.replaceChildren();
      this.buffLabels = models.map((buff) => {
        const chip = el("div", `hud-buff hud-frame${buff.low ? " low" : ""}`, this.buffs);
        const glyph = buffSvg(document, buff.name);
        if (glyph) chip.appendChild(glyph);
        el("span", "hud-buff-name", chip, buff.name);
        el("span", "hud-buff-time", chip, buff.time);
        return `${buff.name} ${buff.time}`;
      });
    }
    models.forEach((buff, index) => {
      const chip = this.buffs.children.item(index);
      if (chip instanceof HTMLElement) setValue(chip, "--fill", `${Math.round(buff.fill * 100)}%`);
    });
  }

  reportBuffs(): string[] {
    return this.buffLabels;
  }
}
