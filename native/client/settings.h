// Settings, DEFAULT_SETTINGS of packages/client/src/settings.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#pragma once

#include "base/base.h"
#include "client/audio/settingsModel.h"
#include "client/game/render/quality.h"

namespace cl::client {

struct Settings : AudioSettings {
  QualityPreference worldQuality;
  /** Move the camera when the mouse touches the screen edge. */
  bool edgePan;
  bool mouseCapture;
  /** Camera speed for edge and arrow-key panning, metres per second. */
  double panSpeed;
  /** Camera starts locked on the own Operative. */
  bool cameraLocked;
  /** Mark on enemy Drone health bars: below it, one basic attack kills. */
  bool lastHitMarker;
  /** Floating numbers for own damage. */
  bool damageNumbers;
  bool screenShake;
  bool reducedMotion;
  /** Brief diagonal cut-in announcement banner on own ultimate casts (automatically simplified if reducedMotion is on). */
  bool ultimateCutIn;
  /** Program keys cast at the cursor at once (quick cast). Programs arrive in M3. */
  bool quickCast;
  /** Shift + right click is an attack-move click (the click without the attack-move key first). */
  bool attackMoveClick;
  /** The world as models: the map from the world kit, Node, Gate and Core, Drones and neutrals; off: the graybox. */
  bool world;
  /** The Operatives as their figures (GLB models with clips); off: the placeholder bodies of M2. */
  bool figures;
  /** Live 3D figure on shop, room and result stages; off: static stage painting (splash composition). */
  bool stage3d;
};
CL_FIELDS_EXTENDS(Settings, AudioSettings, worldQuality, edgePan, mouseCapture, panSpeed, cameraLocked, lastHitMarker, damageNumbers, screenShake,
                  reducedMotion, ultimateCutIn, quickCast, attackMoveClick, world, figures, stage3d);

base::Ref<Settings> DEFAULT_SETTINGS();

}  // namespace cl::client
