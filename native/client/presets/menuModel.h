// What the menu's build-order tile shows. Pure.
#pragma once

#include <string>

#include "base/base.h"
#include "client/presets/entries.h"
#include "client/presets/syncState.h"
#include "protocol/presets.h"

namespace cl::client {

struct PresetRow {
  std::string id;
  std::string name;
  /** "Any Operative" or the Operative's name. */
  std::string scope;
  std::string entries;
  /** In force for the Operative picked right now. */
  bool active;
  /** What of the order does not fit this game's shop (entries.ts); "" when everything does or it is not checked yet. */
  std::string warning;
};
CL_FIELDS(PresetRow, id, name, scope, entries, active, warning);

struct PresetMenuModelChoiceOptions {
  std::string value;
  std::string label;
};
CL_FIELDS(PresetMenuModelChoiceOptions, value, label);

struct PresetMenuModelChoice {
  std::string label;
  base::Array<base::Ref<PresetMenuModelChoiceOptions>> options;
  std::string selected;
};
CL_FIELDS(PresetMenuModelChoice, label, options, selected);

struct PresetMenuModel {
  /** The tile's one-line summary. */
  std::string note;
  /** The choice for the picked Operative: "" is playing without a build order. */
  base::Null<base::Ref<PresetMenuModelChoice>> choice;
  base::Array<base::Ref<PresetRow>> rows;
  bool canAdd;
  std::string storage;
};
CL_FIELDS(PresetMenuModel, note, choice, rows, canAdd, storage);

/**
 * `check`: the order checked against the shop (entries.ts); null until the shop's catalogue is loaded, then every
 * row says what of its order does not fit, before a match uses it.
 */
base::Ref<PresetMenuModel> presetMenuModel(
    base::Ref<protocol::PresetLibrary> library, base::Null<std::string> figure, base::Fn<std::string(std::string figure)> label, SyncState state,
    base::Null<base::Fn<base::Array<base::Ref<OrderProblem>>(base::Array<std::string> steps)>> check = base::none);

}  // namespace cl::client
