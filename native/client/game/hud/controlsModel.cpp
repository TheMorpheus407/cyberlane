#include "client/game/hud/controlsModel.h"
#include "client/game/hud/actionBarModel.h"

namespace cl::client {

base::Array<base::Array<std::string>> controlsModel(base::Fn<std::string(Action action)> label) {
  const base::Array<std::string> programKeys{};
  for (double index = 0; index < SLOTS_PER_LAYER; index++) {
    programKeys.push(label(programAction(index)));
  }
  return {
      {"Right click", "Move or attack a target"},
      {base::cat(label("attackMove"), ", then left click"),
       "Attack-move: walk there and attack what comes into range; on an enemy, attack it; on an allied Drone, deny"},
      {"Shift + right click", "Attack-move click without the key (switch in Settings, Keys)"},
      {label("stop"), "Stop"},
      {programKeys.join(" "), "Aim a Program, then release or click to cast"},
      {"Shift + Program key", "Use the second Program layer"},
      {label("uplink"), "Uplink to base"},
      {label("shop"), "Open the shop"},
      {base::cat("Hold ", label("scoreboard")), "Show the scoreboard"},
      {base::cat("Hold ", label("cameraCenter")), "Center camera on your Operative"},
      {label("cameraLock"), "Toggle camera lock"},
      {base::Array<std::string>{label("panUp"), label("panLeft"), label("panDown"), label("panRight")}.join(" / "), "Pan the camera"},
      {"Mouse wheel", "Zoom"},
      {"Minimap", "Left click to pan, right click to move"},
      {label("pauseScripts"), "Pause or resume your script"},
      {label("menu"), "Cancel aim or open settings"},
  };
}

}  // namespace cl::client
