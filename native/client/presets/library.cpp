// The preset library as values: every change returns a new library. Pure.
#include "client/presets/library.h"

#include "client/presets/entries.h"
#include "protocol/presets.h"

namespace cl::client {

static std::string freeId(base::Ref<protocol::PresetLibrary> library, double seed);
static std::string freeName(base::Ref<protocol::PresetLibrary> library, std::string wanted);

/**
 * A library in the format this build writes. One of an older format is migrated (entries.ts): `repeats` counts the
 * Program purchases that now wait for the player's word, `migrated` whether anything had to change.
 */
base::Ref<MigrateLibraryResult> migrateLibrary(base::Ref<protocol::PresetLibrary> library) {
  if (library->version >= protocol::PRESET_FORMAT) return base::make<MigrateLibraryResult>({.library = library, .migrated = false, .repeats = 0});
  double repeats = 0;
  const auto presets = library->presets.map([&](base::Ref<protocol::BuildPreset> p) {
    const auto m = migrateSteps(p->steps);
    repeats += m->repeats;
    const auto copy = base::make<protocol::BuildPreset>(*p);
    copy->steps = m->steps;
    return copy;
  });
  return base::make<MigrateLibraryResult>(
      {.library = base::make<protocol::PresetLibrary>({.version = protocol::PRESET_FORMAT, .presets = presets, .chosen = library->chosen}),
       .migrated = true,
       .repeats = repeats});
}

base::Array<base::Ref<protocol::BuildPreset>> presetsFor(base::Ref<protocol::PresetLibrary> library, base::Null<std::string> figure) {
  return library->presets.filter([&](base::Ref<protocol::BuildPreset> p) { return p->figure == base::none || p->figure == figure; });
}

/** The preset in force for an Operative, or null. */
base::Null<base::Ref<protocol::BuildPreset>> chosenFor(base::Ref<protocol::PresetLibrary> library, base::Null<std::string> figure) {
  if (figure == base::none) return base::none;
  const auto id = library->chosen.get(*figure);
  return presetsFor(library, figure).find([&](base::Ref<protocol::BuildPreset> p) { return p->id == id; });
}

static std::string freeId(base::Ref<protocol::PresetLibrary> library, double seed) {
  double n = seed;
  while (library->presets.some([&](base::Ref<protocol::BuildPreset> p) { return p->id == base::cat("p", base::toString(n, 36)); })) n++;
  return base::cat("p", base::toString(n, 36));
}

static std::string freeName(base::Ref<protocol::PresetLibrary> library, std::string wanted) {
  const auto taken = base::Set<std::string>::from(library->presets.map([&](base::Ref<protocol::BuildPreset> p) { return p->name; }));
  if (!taken.has(wanted)) return wanted;
  for (double n = 2;; n++) {
    const auto suffix = base::cat(" ", n);
    const auto name = base::slice(wanted, 0, protocol::PRESET_LIMITS()->nameLength - base::length(suffix)) + suffix;
    if (!taken.has(name)) return name;
  }
}

bool canAdd(base::Ref<protocol::PresetLibrary> library) {
  return library->presets.length() < protocol::PRESET_LIMITS()->presets;
}

/** A new empty preset (not yet in the library). `seed` only has to differ between calls (a clock value). */
base::Ref<protocol::BuildPreset> draftPreset(base::Ref<protocol::PresetLibrary> library, base::Null<std::string> figure, double seed) {
  return base::make<protocol::BuildPreset>(
      {.id = freeId(library, seed), .name = freeName(library, "Build order"), .figure = figure, .steps = base::Array<std::string>{}});
}

/**
 * A build order that came from outside (a file, the clipboard) as a new preset of this library, not yet in it:
 * an id of its own and a name no other preset has, so that it never replaces anything.
 */
base::Ref<protocol::BuildPreset> adoptPreset(base::Ref<protocol::PresetLibrary> library, base::Ref<AdoptPresetOrder> order, double seed) {
  return base::make<protocol::BuildPreset>({.id = freeId(library, seed),
                                            .name = freeName(library, order->name),
                                            .figure = order->figure,
                                            .steps = order->steps.slice(0, protocol::PRESET_LIMITS()->steps)});
}

/** Puts a preset into the library, replacing the one with its id. A choice it no longer fits is dropped. */
base::Ref<protocol::PresetLibrary> savePreset(base::Ref<protocol::PresetLibrary> library, base::Ref<protocol::BuildPreset> preset) {
  const auto trimmed = base::slice(base::trim(preset->name), 0, protocol::PRESET_LIMITS()->nameLength);
  const std::string name = trimmed.empty() ? "Build order" : trimmed;
  const auto next = base::make<protocol::BuildPreset>(*preset);
  next->name = name;
  next->steps = preset->steps.slice(0, protocol::PRESET_LIMITS()->steps);
  const bool known = library->presets.some([&](base::Ref<protocol::BuildPreset> p) { return p->id == next->id; });
  const auto presets = known ? library->presets.map([&](base::Ref<protocol::BuildPreset> p) { return p->id == next->id ? next : p; })
                             : library->presets.concat(base::Array<base::Ref<protocol::BuildPreset>>{next});
  const base::Record<std::string> chosen;
  for (const auto& [figure, id] : library->chosen.entries()) {
    if (id != next->id || next->figure == base::none || next->figure == figure) chosen.set(figure, id);
  }
  return base::make<protocol::PresetLibrary>({.version = protocol::PRESET_FORMAT, .presets = presets, .chosen = chosen});
}

base::Ref<protocol::PresetLibrary> deletePreset(base::Ref<protocol::PresetLibrary> library, std::string id) {
  const base::Record<std::string> chosen;
  for (const auto& [figure, chosenId] : library->chosen.entries())
    if (chosenId != id) chosen.set(figure, chosenId);
  return base::make<protocol::PresetLibrary>({.version = protocol::PRESET_FORMAT,
                                              .presets = library->presets.filter([&](base::Ref<protocol::BuildPreset> p) { return p->id != id; }),
                                              .chosen = chosen});
}

base::Ref<protocol::PresetLibrary> duplicatePreset(base::Ref<protocol::PresetLibrary> library, std::string id, double seed) {
  const auto source = library->presets.find([&](base::Ref<protocol::BuildPreset> p) { return p->id == id; });
  if (!source || !canAdd(library)) return library;
  const auto copy = base::make<protocol::BuildPreset>(**source);
  copy->id = freeId(library, seed);
  copy->name = freeName(library, base::slice(base::cat(source->name, " copy"), 0, protocol::PRESET_LIMITS()->nameLength));
  copy->steps = source->steps.slice();
  return base::make<protocol::PresetLibrary>({.version = protocol::PRESET_FORMAT,
                                              .presets = library->presets.concat(base::Array<base::Ref<protocol::BuildPreset>>{copy}),
                                              .chosen = library->chosen});
}

/** Sets or clears (`id` null) the preset in force for an Operative. */
base::Ref<protocol::PresetLibrary> choosePreset(base::Ref<protocol::PresetLibrary> library, std::string figure, base::Null<std::string> id) {
  const auto chosen = library->chosen.clone();
  if (id != base::none && presetsFor(library, figure).some([&](base::Ref<protocol::BuildPreset> p) { return p->id == id; }))
    chosen.set(figure, *id);
  else
    chosen.del(figure);
  return base::make<protocol::PresetLibrary>({.version = protocol::PRESET_FORMAT, .presets = library->presets, .chosen = chosen});
}

/**
 * The account's library with the presets this browser made as a guest added (those whose id the account does not
 * hold yet, as far as the limit allows). The account's own entries and choices win.
 */
base::Ref<MergeLibrariesResult> mergeLibraries(base::Ref<protocol::PresetLibrary> account, base::Ref<protocol::PresetLibrary> local) {
  const auto presets = account->presets.slice();
  for (const auto& p : local->presets) {
    if (presets.length() >= protocol::PRESET_LIMITS()->presets) break;
    if (!presets.some([&](base::Ref<protocol::BuildPreset> x) { return x->id == p->id; })) presets.push(p);
  }
  const auto chosen = local->chosen.clone();
  chosen.assign(account->chosen);
  for (const auto& [figure, id] : chosen.entries()) {
    const auto preset = presets.find([&](base::Ref<protocol::BuildPreset> p) { return p->id == id; });
    if (!preset || (preset->figure != base::none && preset->figure != figure)) chosen.del(figure);
  }
  return base::make<MergeLibrariesResult>(
      {.library = base::make<protocol::PresetLibrary>({.version = protocol::PRESET_FORMAT, .presets = presets, .chosen = chosen}),
       .added = presets.length() - account->presets.length()});
}

}  // namespace cl::client
