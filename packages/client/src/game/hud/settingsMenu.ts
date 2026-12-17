import { soundPanel } from "../../audio/panel.ts";
import type { AnnouncerVoice } from "../../audio/settingsModel.ts";
import type { KeyMap } from "../../keybindings.ts";
import { keySettings } from "../../menu/keyPanel.ts";
import type { ScriptKeys } from "../../scripts/scriptKeys.ts";
import type { LiveGraphics } from "../../menu/graphicsPanel.ts";
import { inputSettings } from "../../menu/settingsPanel.ts";
import { saveSettings, type Settings } from "../../settings.ts";
import { el } from "./dom.ts";
import { icon } from "./icons.ts";

const toggles = [
  ["lastHitMarker", "Last-hit mark on enemy Drones"],
  ["damageNumbers", "Damage numbers"],
  ["screenShake", "Camera impulse on heavy hits"],
  ["ultimateCutIn", "Ultimate cut-in announcement"],
  ["reducedMotion", "Reduce combat motion"],
] as const;

interface SettingsActions {
  applyAudio(next: Settings): void;
  previewAnnouncer?(voice: AnnouncerVoice): void;
  inputChanged(): void;
  /** The tier the match draws at and its frame time, for the graphics lines. */
  graphics?: LiveGraphics;
  fullscreen(): void;
  leave(): void;
  close(): void;
}

export function settingsMenu(settings: Settings, keys: KeyMap, actions: SettingsActions, scriptKeys: ScriptKeys | null = null): HTMLElement {
  const panel = el("section", "game-menu hud-frame");
  panel.setAttribute("aria-label", "Settings");
  const head = el("header", "hud-dialog-head", panel);
  el("h2", "", head, "Settings");
  const dismiss = el("button", "hud-tool hud-close", head);
  dismiss.setAttribute("aria-label", "Close settings");
  dismiss.appendChild(icon("close"));
  dismiss.addEventListener("click", actions.close);

  const body = el("div", "game-menu-body", panel);
  body.appendChild(inputSettings(settings, actions.inputChanged, actions.graphics));
  for (const [key, text] of toggles) {
    const label = el("label", "", body);
    const box = el("input", "", label);
    box.type = "checkbox";
    box.checked = settings[key];
    box.addEventListener("change", () => {
      settings[key] = box.checked;
      saveSettings(settings);
    });
    label.append(text);
  }
  const keyFold = el("details", "game-menu-keys", body);
  el("summary", "game-menu-title", keyFold, "Keys");
  keyFold.appendChild(keySettings(keys, settings, scriptKeys));
  el("div", "game-menu-title", body, "Sound");
  body.appendChild(soundPanel(settings, { onChange: actions.applyAudio, onPreviewAnnouncer: actions.previewAnnouncer }));
  const fullscreen = el("button", "game-fullscreen", body, document.fullscreenElement ? "Exit fullscreen" : "Fullscreen (F11)");
  fullscreen.addEventListener("click", actions.fullscreen);
  el("button", "danger", body, "Leave match").addEventListener("click", actions.leave);
  return panel;
}
