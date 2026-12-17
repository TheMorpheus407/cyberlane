import type { KeyMap } from "../../keybindings.ts";
import { controlsModel } from "./controlsModel.ts";
import { el } from "./dom.ts";
import { icon } from "./icons.ts";

export class ToolsPanel {
  private readonly shop: HTMLButtonElement;
  private readonly help: HTMLElement;
  private readonly helpButton: HTMLButtonElement;

  constructor(root: HTMLElement, keys: KeyMap, openShop: () => void, openMenu: () => void, onHelpToggle = () => {}) {
    const tools = el("div", "hud-tools hud-frame", root);
    this.shop = el("button", "hud-tool hud-shop-button", tools);
    this.shop.append(icon("shop"), "Shop");
    el("kbd", "ui-key", this.shop, keys.label("shop"));
    this.shop.addEventListener("click", openShop);
    this.helpButton = el("button", "hud-tool hud-help-button", tools, "?");
    this.helpButton.title = "Controls";
    this.helpButton.setAttribute("aria-expanded", "false");
    this.helpButton.setAttribute("aria-controls", "match-controls");
    this.helpButton.addEventListener("click", () => {
      this.toggleHelp();
      onHelpToggle();
    });
    const menu = el("button", "hud-tool", tools);
    menu.appendChild(icon("menu"));
    menu.title = `Settings (${keys.label("menu")})`;
    menu.setAttribute("aria-label", menu.title);
    menu.addEventListener("click", openMenu);
    this.help = el("section", "hud-help hud-frame hidden", root);
    this.help.id = "match-controls";
    this.help.setAttribute("aria-label", "Controls");
    const head = el("header", "hud-dialog-head", this.help);
    el("strong", "hud-label", head, "Controls");
    const close = el("button", "hud-tool hud-close", head);
    close.setAttribute("aria-label", "Close controls");
    close.appendChild(icon("close"));
    close.addEventListener("click", () => {
      this.closeHelp();
      onHelpToggle();
      this.helpButton.focus();
    });
    this.helpButton.addEventListener("click", () => {
      if (!this.help.classList.contains("hidden")) close.focus();
    });
    const rows = el("dl", "hud-control-list", this.help);
    for (const [key, action] of controlsModel((binding) => keys.label(binding))) {
      el("dt", "hud-control-key", rows, key);
      el("dd", "hud-control-action", rows, action);
    }
  }

  private lastCanShop: boolean | null = null;
  private lastGlow: boolean | null = null;
  private lastOpen: boolean | null = null;

  setShop(canShop: boolean, glow: boolean, open: boolean): void {
    if (canShop === this.lastCanShop && glow === this.lastGlow && open === this.lastOpen) return;
    this.lastCanShop = canShop;
    this.lastGlow = glow;
    this.lastOpen = open;
    this.shop.classList.toggle("locked", !canShop);
    this.shop.classList.toggle("glow", glow);
    this.shop.setAttribute("aria-expanded", String(open));
    this.shop.title = canShop ? "Open shop" : "Browse shop · purchases in base or while offline";
  }

  private toggleHelp(): void {
    const hidden = this.help.classList.toggle("hidden");
    this.helpButton.setAttribute("aria-expanded", String(!hidden));
  }

  get helpOpen(): boolean {
    return !this.help.classList.contains("hidden");
  }

  closeHelp(): boolean {
    if (!this.helpOpen) return false;
    this.toggleHelp();
    return true;
  }
}
