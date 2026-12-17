import type { Action } from "../../keybindings.ts";
import { programAction, SLOTS_PER_LAYER } from "./actionBarModel.ts";

export function controlsModel(label: (action: Action) => string) {
  const programKeys = Array.from({ length: SLOTS_PER_LAYER }, (_, index) => label(programAction(index)));
  return [
    ["Right click", "Move or attack a target"],
    [`${label("attackMove")}, then left click`, "Attack-move: walk there and attack what comes into range; on an enemy, attack it; on an allied Drone, deny"],
    ["Shift + right click", "Attack-move click without the key (switch in Settings, Keys)"],
    [label("stop"), "Stop"],
    [programKeys.join(" "), "Aim a Program, then release or click to cast"],
    ["Shift + Program key", "Use the second Program layer"],
    [label("uplink"), "Uplink to base"],
    [label("shop"), "Open the shop"],
    [`Hold ${label("scoreboard")}`, "Show the scoreboard"],
    [`Hold ${label("cameraCenter")}`, "Center camera on your Operative"],
    [label("cameraLock"), "Toggle camera lock"],
    [[label("panUp"), label("panLeft"), label("panDown"), label("panRight")].join(" / "), "Pan the camera"],
    ["Mouse wheel", "Zoom"],
    ["Minimap", "Left click to pan, right click to move"],
    [label("pauseScripts"), "Pause or resume your script"],
    [label("menu"), "Cancel aim or open settings"],
  ];
}
