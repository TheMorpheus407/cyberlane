// The preset library as values: every change returns a new library. Pure.
#pragma once

#include <string>

#include "base/base.h"
#include "protocol/presets.h"

namespace cl::client {

struct MigrateLibraryResult {
  base::Ref<protocol::PresetLibrary> library;
  bool migrated;
  double repeats;
};
CL_FIELDS(MigrateLibraryResult, library, migrated, repeats);

/**
 * A library in the format this build writes. One of an older format is migrated (entries.ts): `repeats` counts the
 * Program purchases that now wait for the player's word, `migrated` whether anything had to change.
 */
base::Ref<MigrateLibraryResult> migrateLibrary(base::Ref<protocol::PresetLibrary> library);

base::Array<base::Ref<protocol::BuildPreset>> presetsFor(base::Ref<protocol::PresetLibrary> library, base::Null<std::string> figure);

/** The preset in force for an Operative, or null. */
base::Null<base::Ref<protocol::BuildPreset>> chosenFor(base::Ref<protocol::PresetLibrary> library, base::Null<std::string> figure);

bool canAdd(base::Ref<protocol::PresetLibrary> library);

/** A new empty preset (not yet in the library). `seed` only has to differ between calls (a clock value). */
base::Ref<protocol::BuildPreset> draftPreset(base::Ref<protocol::PresetLibrary> library, base::Null<std::string> figure, double seed);

struct AdoptPresetOrder {
  std::string name;
  base::Null<std::string> figure;
  base::Array<std::string> steps;
};
CL_FIELDS(AdoptPresetOrder, name, figure, steps);

/**
 * A build order that came from outside (a file, the clipboard) as a new preset of this library, not yet in it:
 * an id of its own and a name no other preset has, so that it never replaces anything.
 */
base::Ref<protocol::BuildPreset> adoptPreset(base::Ref<protocol::PresetLibrary> library, base::Ref<AdoptPresetOrder> order, double seed);

/** Puts a preset into the library, replacing the one with its id. A choice it no longer fits is dropped. */
base::Ref<protocol::PresetLibrary> savePreset(base::Ref<protocol::PresetLibrary> library, base::Ref<protocol::BuildPreset> preset);

base::Ref<protocol::PresetLibrary> deletePreset(base::Ref<protocol::PresetLibrary> library, std::string id);

base::Ref<protocol::PresetLibrary> duplicatePreset(base::Ref<protocol::PresetLibrary> library, std::string id, double seed);

/** Sets or clears (`id` null) the preset in force for an Operative. */
base::Ref<protocol::PresetLibrary> choosePreset(base::Ref<protocol::PresetLibrary> library, std::string figure, base::Null<std::string> id);

struct MergeLibrariesResult {
  base::Ref<protocol::PresetLibrary> library;
  double added;
};
CL_FIELDS(MergeLibrariesResult, library, added);

/**
 * The account's library with the presets this browser made as a guest added (those whose id the account does not
 * hold yet, as far as the limit allows). The account's own entries and choices win.
 */
base::Ref<MergeLibrariesResult> mergeLibraries(base::Ref<protocol::PresetLibrary> account, base::Ref<protocol::PresetLibrary> local);

}  // namespace cl::client
