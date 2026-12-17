// Build-order presets: what a player prepares in the menu and the client buys from in a match (auto-buy).
// A preset is an ordered list of shop catalogue step ids (docs/shop-catalogue.md, "Stable Step ID Grammar"); it
// carries no prices and no definitions, so it stays valid when numbers change, and every purchase made from it
// is an ordinary `commit` the server prices and checks. The library is stored in the browser for guests and with
// the account for signed-in players (account.ts: GET and POST /api/account/presets).
#include "protocol/presets.h"

#include "protocol/messages.h"

namespace cl::protocol {

static base::RegExp ID();
static base::RegExp STEP();
static bool isRecord(base::Json v);
static base::Null<base::Ref<BuildPreset>> checkedPreset(base::Json raw);

base::Ref<PresetLimits> PRESET_LIMITS() {
  static thread_local const base::Ref<PresetLimits> value =
      base::make<PresetLimits>({.presets = 40, .steps = 300, .nameLength = 40, .stepLength = 200, .idLength = 32});
  return value;
}

static base::RegExp ID() {
  static thread_local const base::RegExp value("^[A-Za-z0-9_-]+$");
  return value;
}

// The step grammar's alphabet: ids, tree paths such as root.do[0].onHit[1], and block names.
static base::RegExp STEP() {
  static thread_local const base::RegExp value(R"(^[A-Za-z0-9_.:\[\]+-]+$)");
  return value;
}

base::Ref<PresetLibrary> emptyPresetLibrary() {
  return base::make<PresetLibrary>({.version = PRESET_FORMAT, .presets = {}, .chosen = {}});
}

static bool isRecord(base::Json v) {
  return v.typeOf() == "object" && !v.isNull() && !v.isArray();
}

/** True for a string with the shape of a catalogue step id (whether the shop knows it is another question). */
bool isPresetStep(base::Json step) {
  return step.isString() && base::length(step.asString()) > 0 && base::length(step.asString()) <= PRESET_LIMITS()->stepLength &&
         STEP().test(step.asString());
}

/** A preset name as it is stored: without control characters, trimmed; "" if nothing is left or it is too long. */
std::string presetName(base::Json name) {
  if (!name.isString()) return "";
  const std::string label = base::trim(base::RegExp(R"([\u0000-\u001f\u007f])", "g").replace(name.asString(), ""));
  return base::length(label) > PRESET_LIMITS()->nameLength ? "" : label;
}

static base::Null<base::Ref<BuildPreset>> checkedPreset(base::Json raw) {
  if (!isRecord(raw)) return base::none;
  const base::Json id = raw["id"];
  const base::Json name = raw["name"];
  const base::Json figure = raw["figure"];
  const base::Json steps = raw["steps"];
  if (!id.isString() || base::length(id.asString()) > PRESET_LIMITS()->idLength || !ID().test(id.asString())) return base::none;
  const std::string label = presetName(name);
  if (base::length(label) == 0) return base::none;
  if (!figure.isNull() && !isFigure(figure)) return base::none;
  if (!steps.isArray() || steps.asArray().length() > PRESET_LIMITS()->steps) return base::none;
  const base::Array<std::string> list = {};
  for (const auto& step : steps.asArray()) {
    if (!isPresetStep(step)) return base::none;
    list.push(step.asString());
  }
  return base::make<BuildPreset>(
      {.id = id.asString(), .name = label, .figure = figure.isNull() ? base::Null<std::string>(base::none) : figure.asString(), .steps = list});
}

/**
 * Untrusted data (a request body, localStorage) as a library, or null if anything in it is out of shape or over a
 * limit, or written in a format newer than this build knows. A library without a format number is of format 1.
 * Entries of `chosen` that name no preset, or a preset made for another Operative, are dropped.
 */
base::Null<base::Ref<PresetLibrary>> checkPresetLibrary(base::Json raw) {
  if (!isRecord(raw) || !raw["presets"].isArray() || raw["presets"].asArray().length() > PRESET_LIMITS()->presets) return base::none;
  const base::Json version = raw["version"].isUndefined() ? base::Json(1) : raw["version"];
  if (!version.isNumber() || !base::isInteger(version.asNumber()) || version.asNumber() < 1 || version.asNumber() > PRESET_FORMAT) return base::none;
  const base::Array<base::Ref<BuildPreset>> presets = {};
  const base::Set<std::string> ids = {};
  for (const auto& item : raw["presets"].asArray()) {
    const auto preset = checkedPreset(item);
    if (!preset || ids.has(preset->id)) return base::none;
    ids.add(preset->id);
    presets.push(*preset);
  }
  const base::Record<std::string> chosen = {};
  if (!raw["chosen"].isUndefined()) {
    if (!isRecord(raw["chosen"])) return base::none;
    for (const auto& [figure, id] : raw["chosen"].asObject().entries()) {
      if (!isFigure(figure) || !id.isString()) return base::none;
      const auto preset = presets.find([&](base::Ref<BuildPreset> p) { return p->id == id.asString(); });
      if (preset && (preset->figure == base::none || *preset->figure == figure)) chosen.set(figure, id.asString());
    }
  }
  return base::make<PresetLibrary>({.version = version.asNumber(), .presets = presets, .chosen = chosen});
}

}  // namespace cl::protocol
