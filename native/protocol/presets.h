// Build-order presets: what a player prepares in the menu and the client buys from in a match (auto-buy).
// A preset is an ordered list of shop catalogue step ids (docs/shop-catalogue.md, "Stable Step ID Grammar"); it
// carries no prices and no definitions, so it stays valid when numbers change, and every purchase made from it
// is an ordinary `commit` the server prices and checks. The library is stored in the browser for guests and with
// the account for signed-in players (account.ts: GET and POST /api/account/presets).
#pragma once

#include <string>

#include "base/base.h"

namespace cl::protocol {

struct BuildPreset {
  /** Chosen by the client; unique within a library. */
  std::string id;
  std::string name;
  /** The Operative it was made for, or null for any. */
  base::Null<std::string> figure;
  /** Catalogue step ids in purchase order. */
  base::Array<std::string> steps;
};
CL_FIELDS(BuildPreset, id, name, figure, steps);

struct PresetLibrary {
  /**
   * The entry format the library was written in. 1 (or no number): the build of 2026-11-23 afternoon, where a
   * Program purchase was `add:<entry>` and bought one more copy whenever it was replayed. 2: a Program purchase
   * names the instance it buys, `add:<entry>:<instance>`. A client migrates a library of an older format when it
   * loads it (client presets/entries.ts); the server stores what a client sends.
   */
  double version;
  base::Array<base::Ref<BuildPreset>> presets;
  /** The preset in force per Operative (figure id to preset id). An Operative without an entry plays without one. */
  base::Record<std::string> chosen;
};
CL_FIELDS(PresetLibrary, version, presets, chosen);

struct PresetLimits {
  double presets;
  double steps;
  double nameLength;
  double stepLength;
  double idLength;
};
CL_FIELDS(PresetLimits, presets, steps, nameLength, stepLength, idLength);

base::Ref<PresetLimits> PRESET_LIMITS();

/** The entry format this build writes (see `PresetLibrary.version`). */
inline constexpr double PRESET_FORMAT = 2;

base::Ref<PresetLibrary> emptyPresetLibrary();

/** True for a string with the shape of a catalogue step id (whether the shop knows it is another question). */
bool isPresetStep(base::Json step);

/** A preset name as it is stored: without control characters, trimmed; "" if nothing is left or it is too long. */
std::string presetName(base::Json name);

/**
 * Untrusted data (a request body, localStorage) as a library, or null if anything in it is out of shape or over a
 * limit, or written in a format newer than this build knows. A library without a format number is of format 1.
 * Entries of `chosen` that name no preset, or a preset made for another Operative, are dropped.
 */
base::Null<base::Ref<PresetLibrary>> checkPresetLibrary(base::Json raw);

}  // namespace cl::protocol
