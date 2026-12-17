import type { Settings } from "../settings.ts";
import { qualityPreference } from "../game/render/quality.ts";
import { saveSettings } from "../settings.ts";
import { el, select } from "./dom.ts";
import { graphicsStatusPanel } from "./graphicsPanel.ts";
import type { LiveGraphics } from "./graphicsPanel.ts";

const QUALITY_OPTIONS = [
  { value: "auto", label: "Automatic" },
  { value: "high", label: "High · live reflections, shadows and bloom" },
  { value: "medium", label: "Medium · baked light and reflections" },
  { value: "low", label: "Low · reduced resolution and simpler streets" },
] as const;

export function inputSettings(settings: Settings, change: () => void = () => {}, live?: LiveGraphics): HTMLElement {
  const panel = el("div", "menu-input-settings");
  for (const [key, title] of [["mouseCapture", "Capture mouse during matches"], ["edgePan", "Move camera at screen edge"]] as const) {
    const label = el("label", "menu-setting", panel);
    const control = el("input", "", label);
    control.type = "checkbox";
    control.checked = settings[key];
    label.append(title);
    control.addEventListener("change", () => {
      settings[key] = control.checked;
      saveSettings(settings);
      change();
    });
  }
  const row = el("label", "menu-setting menu-pan-speed", panel);
  el("span", "", row, "Camera pan speed");
  const range = el("input", "", row);
  range.type = "range";
  range.min = "12";
  range.max = "72";
  range.step = "1";
  range.value = String(settings.panSpeed);
  const speed = el("output", "", row, range.value);
  range.addEventListener("input", () => {
    settings.panSpeed = range.valueAsNumber;
    speed.value = range.value;
    saveSettings(settings);
  });
  const quality = select(panel, "Graphics quality (next match)", "menu-quality", QUALITY_OPTIONS, settings.worldQuality);
  quality.addEventListener("change", () => {
    settings.worldQuality = qualityPreference(quality.value);
    saveSettings(settings);
    status.dispatchEvent(new Event("gfx-refresh"));
  });
  const status = graphicsStatusPanel(() => settings.worldQuality, live);
  panel.append(status);
  return panel;
}
