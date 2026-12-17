import "../../ui/hud-scripts.css";
import type { SwitchDomain } from "@cyberlane/script-host";
import { SWITCHES } from "../../scripts/runtime.ts";
import { el, setText, setValue } from "./dom.ts";
import { icon } from "./icons.ts";
import type { ScriptChipModel } from "./scriptChipModel.ts";

interface PanelActions {
  togglePause(): void;
  setSwitch(domain: SwitchDomain, on: boolean): void;
}

export class ScriptChip {
  private readonly root: HTMLElement;
  private readonly chip: HTMLButtonElement;
  private readonly name: HTMLElement;
  private readonly state: HTMLElement;
  private readonly panel: HTMLElement;
  private readonly title: HTMLElement;
  private readonly info: HTMLElement;
  private readonly error: HTMLElement;
  private readonly pause: HTMLButtonElement;
  private readonly meter: HTMLElement;
  private readonly budget: HTMLElement;
  private readonly timing: HTMLElement;
  private readonly hand: HTMLElement;
  private readonly log: HTMLElement;
  private readonly switches: HTMLElement;
  private readonly boxes = new Map<SwitchDomain, { input: HTMLInputElement; label: HTMLElement }>();
  private logKey = "";

  constructor(parent: HTMLElement, actions: PanelActions) {
    this.root = el("div", "hud-script hidden", parent);
    this.chip = el("button", "hud-script-chip hud-tool hud-frame", this.root);
    this.chip.setAttribute("aria-expanded", "false");
    this.chip.setAttribute("aria-controls", "match-script-controls");
    this.chip.appendChild(icon("script"));
    this.name = el("span", "hud-script-name", this.chip);
    this.state = el("span", "hud-script-state", this.chip);
    this.chip.addEventListener("click", () => this.setOpen(this.panel.classList.contains("hidden")));
    this.panel = el("section", "script-panel hud-frame hidden", this.root);
    this.panel.id = "match-script-controls";
    this.panel.setAttribute("aria-label", "Script controls");
    const head = el("header", "hud-dialog-head", this.panel);
    this.title = el("h2", "", head);
    const close = el("button", "hud-tool hud-close", head);
    close.appendChild(icon("close"));
    close.setAttribute("aria-label", "Close script controls");
    close.addEventListener("click", () => {
      this.setOpen(false);
      this.chip.focus();
    });
    const body = el("div", "hud-script-body", this.panel);
    this.info = el("span", "hud-script-info", body);
    this.error = el("div", "hud-script-error", body);
    this.switches = el("div", "script-panel-switches", body);
    this.pause = el("button", "script-panel-pause hud-tool", body);
    this.pause.addEventListener("click", () => actions.togglePause());
    el("div", "hud-label", body, "Last window");
    this.meter = el("div", "hud-script-meter", body);
    this.budget = el("div", "hud-script-info", body);
    this.timing = el("div", "hud-script-info", body);
    this.hand = el("div", "hud-script-hand", body);
    el("div", "hud-label", body, "Log");
    this.log = el("div", "script-panel-log", el("div", "hud-script-log-frame", body));
    for (const domain of SWITCHES) {
      const label = el("label", "script-panel-switch", this.switches);
      const box = el("input", "", label);
      box.type = "checkbox";
      box.dataset.domain = domain;
      box.addEventListener("change", () => {
        actions.setSwitch(domain, box.checked);
        box.blur();
      });
      this.boxes.set(domain, { input: box, label: el("span", "", label) });
    }
  }

  draw(model: ScriptChipModel | null): void {
    this.root.classList.toggle("hidden", !model);
    if (!model) {
      this.setOpen(false);
      return;
    }
    this.root.dataset.state = model.state;
    setText(this.name, model.name);
    this.name.title = model.name;
    setText(this.state, model.state);
    setText(this.title, model.name);
    setText(this.info, `${model.access} · ${model.hash.slice(0, 12)}`);
    setText(this.error, model.error);
    this.info.title = `Package SHA-256: ${model.hash}`;
    setText(this.pause, model.pause ?? "");
    this.pause.classList.toggle("hidden", !model.pause);
    setValue(this.meter, "--fill", `${(model.load * 100).toFixed(1)}%`);
    setText(this.budget, model.budget);
    setText(this.timing, model.timing);
    setText(this.hand, model.hand);
    for (const entry of model.switches) {
      const box = this.boxes.get(entry.domain);
      if (!box) continue;
      setText(box.label, entry.label);
      box.input.disabled = entry.disabled;
      box.input.checked = entry.checked;
    }
    const key = JSON.stringify(model.log);
    if (key !== this.logKey) {
      this.logKey = key;
      this.log.replaceChildren();
      if (!model.log.length) el("div", "hud-script-info", this.log, "No output");
      for (const line of model.log) el("div", "script-panel-line", this.log, line);
    }
  }

  private setOpen(open: boolean): void {
    this.panel.classList.toggle("hidden", !open);
    this.chip.setAttribute("aria-expanded", String(open));
  }

  dismiss(): boolean {
    if (this.panel.classList.contains("hidden")) return false;
    this.setOpen(false);
    return true;
  }

  text(): string {
    if (this.root.classList.contains("hidden")) return "";
    return this.panel.classList.contains("hidden") ? this.chip.innerText : this.root.innerText;
  }

  dispose(): void {
    this.root.remove();
  }
}
