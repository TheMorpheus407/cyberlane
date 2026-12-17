import type { Settings } from "../settings.ts";
import { soundPanel } from "../audio/panel.ts";
import type { AnnouncerVoice } from "../audio/settingsModel.ts";
import { el } from "./dom.ts";
import type { KeyMap } from "../keybindings.ts";
import { keySettings } from "./keyPanel.ts";
import type { ScriptKeys } from "../scripts/scriptKeys.ts";
import { softwareNoticePanel } from "./graphicsPanel.ts";
import { inputSettings } from "./settingsPanel.ts";

export function renderHeader(parent: HTMLElement, connection: string, status: string, room: boolean): void {
  const header = el("header", "menu-topbar", parent);
  const brand = el("div", "menu-brand", header);
  el("span", "menu-logo", brand).setAttribute("aria-hidden", "true");
  el("span", "", brand, "CYBERLANE");
  el("span", "menu-top-location", header, room ? "Match lobby" : "Main menu");
  const live = el("span", "lobby-conn", header, status);
  live.dataset.status = connection;
}

export type MenuTile = "account" | "sound" | "settings" | "keys";

function tile(name: MenuTile, title: string, summary: string, content: HTMLElement, open: boolean, change: (name: MenuTile, open: boolean) => void): HTMLDetailsElement {
  const node = el("details", `menu-tile menu-tile-${name} ui-panel ui-fold`);
  node.open = open;
  const head = el("summary", "menu-tile-summary", node);
  el("span", "menu-tile-title", head, title);
  if (summary) el("span", "menu-tile-note", head, summary);
  const body = el("div", "menu-tile-body", node);
  body.append(content);
  node.addEventListener("toggle", () => {
    if (node.isConnected) change(name, node.open);
  });
  return node;
}

export function renderTiles(parent: HTMLElement, contents: {
  account: HTMLElement;
  scripts?: HTMLElement;
  settings: Settings;
  keys: KeyMap;
  scriptKeys?: ScriptKeys | null;
  open: ReadonlySet<MenuTile>;
  identity: string;
  change(name: MenuTile, open: boolean): void;
  sound(settings: Settings): void;
  previewAnnouncer?(voice: AnnouncerVoice): void;
}): HTMLElement {
  const cpuDrawn = softwareNoticePanel();
  if (cpuDrawn) parent.append(cpuDrawn);
  const shelf = el("section", "menu-tiles", parent);
  shelf.setAttribute("aria-label", "Player tools");
  const account = tile("account", "Account", contents.identity, contents.account, contents.open.has("account"), contents.change);
  el("p", "menu-account-unavailable room-note", account.querySelector<HTMLElement>(".menu-tile-body") ?? account, "This server plays as guests only.");
  shelf.append(account);
  if (contents.scripts) shelf.append(contents.scripts);
  shelf.append(
    tile("sound", "Sound", contents.settings.muted ? "Muted" : "Audio mix", soundPanel(contents.settings, { onChange: contents.sound, onPreviewAnnouncer: contents.previewAnnouncer }), contents.open.has("sound"), contents.change),
    tile("settings", "Settings", "Input & graphics", inputSettings(contents.settings), contents.open.has("settings"), contents.change),
    tile("keys", "Keys", `Attack-move ${contents.keys.label("attackMove")} · rebind`, keySettings(contents.keys, contents.settings, contents.scriptKeys ?? null), contents.open.has("keys"), contents.change),
  );
  return shelf;
}
