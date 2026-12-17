import { el, setText, setValue } from "./dom.ts";
import { icon } from "./icons.ts";
import type { RecapModel } from "./recapModel.ts";

export class RecapPanel {
  private readonly root: HTMLElement;
  private readonly reopen: HTMLButtonElement;
  private readonly title: HTMLElement;
  private readonly body: HTMLElement;

  constructor(parent: HTMLElement) {
    this.reopen = el("button", "hud-recap-button hud-tool hidden", parent, "Damage recap");
    this.reopen.addEventListener("click", () => this.show(true));
    this.root = el("section", "recap hud-dialog hud-frame hidden", parent);
    this.root.setAttribute("aria-label", "Damage recap");
    const head = el("header", "hud-dialog-head", this.root);
    el("h2", "", head, "Damage recap");
    const close = el("button", "hud-tool hud-close", head);
    close.setAttribute("aria-label", "Close damage recap");
    close.appendChild(icon("close"));
    close.addEventListener("click", () => this.dismiss());
    this.title = el("div", "recap-title", this.root);
    this.body = el("div", "recap-body", this.root);
  }

  identify(killer: string | null): void {
    setText(this.title, killer ? `Taken offline by ${killer}` : "Taken offline");
  }

  draw(model: RecapModel): void {
    this.body.replaceChildren();
    if (!model.groups.length) {
      el("p", "recap-empty", this.body, "No recent damage recorded.");
      return;
    }
    const summary = el("div", "recap-summary", this.body);
    el("span", "hud-label", summary, "Damage taken");
    el("strong", "", summary, model.total);
    const sources = el("div", "recap-groups", this.body);
    for (const hit of model.groups) {
      const row = el("div", "recap-row", sources);
      row.dataset.type = hit.type;
      el("span", `recap-who team-${hit.team ?? "N"}`, row, hit.who).title = hit.who;
      el("span", "recap-with", row, `${hit.with} ×${hit.hits}`).title = hit.with;
      el("span", `recap-amount type-${hit.type}`, row, hit.value);
      setValue(row, "--fill", `${Math.round(hit.share * 100)}%`);
    }
    el("h3", "hud-label recap-order-title", this.body, "Timeline");
    for (const hit of model.timeline) {
      const row = el("div", "recap-hit", this.body);
      el("time", "", row, hit.time);
      el("span", "recap-who", row, hit.who).title = hit.who;
      el("span", "recap-with", row, hit.with).title = hit.with;
      el("span", `recap-amount type-${hit.type}`, row, hit.value);
    }
  }

  show(visible: boolean): void {
    this.root.classList.toggle("hidden", !visible);
    this.reopen.classList.add("hidden");
  }

  dismiss(): boolean {
    if (this.root.classList.contains("hidden")) return false;
    this.root.classList.add("hidden");
    this.reopen.classList.remove("hidden");
    return true;
  }

  dispose(): void {
    this.root.remove();
    this.reopen.remove();
  }
}
