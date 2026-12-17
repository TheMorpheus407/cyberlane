import "../ui/keys.css";
import type { Action, KeyBinding, KeyMap } from "../keybindings.ts";
import type { ScriptKeys } from "../scripts/scriptKeys.ts";
import { shadowedAction } from "../scripts/scriptKeys.ts";
import { saveSettings } from "../settings.ts";
import type { Settings } from "../settings.ts";
import { button, el } from "./dom.ts";
import { bindingOf, keyRows, titleOf } from "./keyPanelModel.ts";

/**
 * The key list of the settings. A click on a key waits for the next key press and binds it; Escape leaves the
 * key as it was. The press is taken before the match input sees it, so rebinding inside a match orders nothing.
 * `script`: the actions of the chosen (or, in a match, the locked) script package, listed after the game's.
 */
export function keySettings(keys: KeyMap, settings: Settings, script: ScriptKeys | null = null): HTMLElement {
  const panel = el("div", "key-settings");
  const list = el("dl", "key-list", panel);
  let waiting: { id: string; stop: AbortController } | null = null;

  const row = (id: string, title: string, label: string, action: Action | null, bind: (binding: KeyBinding) => void): void => {
    el("dt", "key-name", list, title);
    const key = button(el("dd", "key-cell", list), waiting?.id === id ? "Press a key" : label, () => listen(id, action, bind), "key-bind ui-key");
    key.setAttribute("aria-label", `${title}: ${label}. Change key`);
    key.classList.toggle("is-waiting", waiting?.id === id);
  };

  const draw = (): void => {
    list.replaceChildren();
    for (const { action, title } of keyRows()) row(action, title, keys.label(action), action, (b) => keys.rebind(action, b));
    if (!script || script.empty) return;
    el("dt", "key-group", list, `Script ${script.packageName}`);
    for (const r of script.rows()) {
      const shadow = shadowedAction(keys.bindings, r.binding);
      const title = shadow ? `${r.title} (in its matches before ${titleOf(shadow)})` : r.title;
      row(`script:${r.id}`, title, keys.labelOf(r.binding), null, (b) => script.rebind(r.id, b));
    }
  };

  const listen = (id: string, action: Action | null, bind: (binding: KeyBinding) => void): void => {
    waiting?.stop.abort();
    const stop = new AbortController();
    waiting = { id, stop };
    window.addEventListener("keydown", (event) => {
      event.preventDefault();
      event.stopImmediatePropagation();
      const binding = event.code === "Escape" ? null : bindingOf(action, event);
      if (!binding && event.code !== "Escape") return;
      if (binding) bind(binding);
      stop.abort();
      waiting = null;
      draw();
    }, { capture: true, signal: stop.signal });
    draw();
  };

  const click = el("label", "menu-setting", panel);
  const box = el("input", "", click);
  box.type = "checkbox";
  box.checked = settings.attackMoveClick;
  click.append("Shift + right click attack-moves");
  box.addEventListener("change", () => {
    settings.attackMoveClick = box.checked;
    saveSettings(settings);
  });
  button(panel, "Reset keys", () => {
    waiting?.stop.abort();
    waiting = null;
    keys.resetToDefaults();
    script?.reset();
    draw();
  }, "key-reset");
  el("p", "key-note room-note", panel, "Shift + a Program key is the second Program layer. A script's keys reach only your own script while it runs; they do nothing without it. Captions inside a running match follow at the next match.");
  draw();
  return panel;
}
