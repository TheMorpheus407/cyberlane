// A build order as a file or a piece of text that players pass on. Pure: text in, a checked order or a message
// out. The text is untrusted (somebody else wrote it), so it is read strictly and nothing of it is ever used as
// markup; the entries are the shop's catalogue step ids and are only ever looked up in the shop.
//
//   {
//     "format": "cyberlane-build-order",
//     "version": 2,
//     "name": "Smoke carry",
//     "figure": null,                       (or the id of the Operative it was made for)
//     "entries": ["stat:weapon:up", "add:needle:needle", …]
//   }
//
// Version 1 (the build of 2026-11-23) wrote a Program purchase as "add:needle"; such a file is migrated like a
// stored library (entries.ts): a repeated purchase of the same Program waits for the player's word.
#include "client/presets/share.h"

#include "client/presets/entries.h"
#include "client/presets/orderModel.h"
#include "protocol/messages.h"
#include "protocol/presets.h"

namespace cl::client {

static ReadResult fail(std::string message);

std::string writeShared(base::Ref<WriteSharedPreset> preset) {
  return base::cat(base::stringify(base::JsonObject{{"format", SHARE_FORMAT},
                                                    {"version", SHARE_VERSION},
                                                    {"name", preset->name},
                                                    {"figure", base::toJson(preset->figure)},
                                                    {"entries", base::toJson(preset->steps)}},
                                   2),
                   "\n");
}

/** A file name from the order's name: lower case, words joined by hyphens. */
std::string sharedFileName(std::string name) {
  const std::string base_ = base::RegExp("^-+|-+$", "g").replace(base::RegExp("[^a-z0-9]+", "g").replace(base::toLowerCase(name), "-"), "");
  return base::cat(base_.empty() ? "build-order" : base_, SHARE_EXTENSION);
}

const std::string NOT_ONE = "This is not a build-order file";

static ReadResult fail(std::string message) {
  return base::make<ReadResultFalse>({.ok = false, .message = message});
}

/**
 * Reads a shared text as far as its shape goes. Refused: anything that is not this format, a newer version, more
 * entries than a build order holds, an entry that is not a step id. Mended with a note: a missing or unusable
 * name, an Operative this game does not know (the order then fits any).
 */
ReadResult readShared(std::string text) {
  if (base::length(text) > SHARE_MAX_CHARS)
    return fail(base::cat(NOT_ONE, ": it is too large (a build order has at most ", protocol::PRESET_LIMITS()->steps, " entries)."));
  base::Json raw;
  try {
    raw = base::Json::parse(base::RegExp("^\uFEFF").replace(text, ""));
  } catch (const base::Error&) {
    return fail(base::cat(NOT_ONE, ": the text is not JSON."));
  }
  if (!raw.isObject()) return fail(base::cat(NOT_ONE, "."));
  const base::Json format = raw["format"];
  const base::Json version = raw["version"];
  const base::Json name = raw["name"];
  const base::Json figure = raw["figure"];
  const base::Json entries = raw["entries"];
  if (format != SHARE_FORMAT) return fail(base::cat(NOT_ONE, ": it lacks the mark \"", SHARE_FORMAT, "\"."));
  if (!version.isNumber() || !base::isInteger(version.asNumber()) || version.asNumber() < 1)
    return fail(base::cat(NOT_ONE, ": it names no version."));
  if (version.asNumber() > SHARE_VERSION)
    return fail(base::cat("This build order was written by a newer version of the game (format ", version, "; this game reads up to ", SHARE_VERSION,
                          "). Update the game to import it."));
  if (!entries.isArray()) return fail(base::cat(NOT_ONE, ": it has no list of entries."));
  if (entries.asArray().length() > protocol::PRESET_LIMITS()->steps)
    return fail(base::cat("This build order has ", entries.asArray().length(), " entries; a build order holds at most ",
                          protocol::PRESET_LIMITS()->steps, "."));
  const double bad = entries.asArray().findIndex([&](base::Json entry) { return !protocol::isPresetStep(entry); });
  if (bad >= 0) return fail(base::cat("Entry ", bad + 1, " of this build order is not a shop step. Nothing was imported."));
  const base::Array<std::string> notes{};
  std::string label = protocol::presetName(name);
  if (label == "") {
    label = "Imported build order";
    notes.push("It had no usable name and was given one.");
  }
  base::Null<std::string> made = base::none;
  if (protocol::isFigure(figure))
    made = figure.asString();
  else if (!figure.isNull() && !figure.isUndefined())
    notes.push("It was made for an Operative this game does not know and now fits any Operative.");
  auto steps = base::castJson<base::Array<std::string>>(entries);
  if (version.asNumber() < SHARE_VERSION) {
    const auto m = migrateSteps(steps);
    steps = m->steps;
    if (m->repeats > 0)
      notes.push(base::cat("It comes from an older game: ",
                           m->repeats == 1 ? "1 repeated Program purchase waits" : base::cat(m->repeats, " repeated Program purchases wait"),
                           " for your word in the editor (a second copy, or remove it)."));
  }
  return base::make<ReadResultTrue>({.ok = true, .order = base::make<SharedOrder>({.name = label, .figure = made, .steps = steps}), .notes = notes});
}

/** How many unknown entries a message names before it only counts. */
constexpr double NAMED = 4;

/**
 * Reads a shared text and looks every entry up in the shop. Entries the shop does not know (or no longer offers
 * at that point of the order) are left out and named; what was bought for them goes with them. An order of which
 * nothing is left is refused.
 */
ReadResult importShared(base::Ref<StepFinder> finder, std::string text) {
  const auto read = readShared(text);
  if (!CL_GET(read, ok)) return read;
  const auto readTrue = read.as<ReadResultTrue>();
  // Entries the shop does not take are left out, and with them what depended on them; a repeat waiting for the
  // player's word stays (it is shown and never bought until confirmed).
  auto steps = readTrue->order->steps;
  const base::Array<std::string> unknown{};
  for (;;) {
    const auto order = replayOrder(finder, steps);
    const auto out = base::Set<double>::from(order->entries.flatMap(
        [&](base::Ref<OrderEntry> e, double i) { return e->problem != base::none && !e->waiting ? base::Array<double>{i} : base::Array<double>{}; }));
    if (out.size() == 0) break;
    for (const auto& i : out) unknown.push(steps[i]);
    steps = steps.filter([&](std::string /*_*/, double i) { return !out.has(i); });
  }
  if (unknown.length() == 0) {
    const auto copy = base::make<ReadResultTrue>(*readTrue);
    copy->order = base::make<SharedOrder>(*readTrue->order);
    copy->order->steps = steps;
    return copy;
  }
  if (steps.length() == 0)
    return fail(base::cat("None of the ", unknown.length(), " entries of this build order exists in this game's shop (the first: ", unknown[0],
                          "). Nothing was imported."));
  const std::string named = unknown.slice(0, NAMED).join(", ");
  const std::string more = unknown.length() > NAMED ? base::cat(" and ", unknown.length() - NAMED, " more") : "";
  const std::string count = unknown.length() == 1 ? "1 entry is" : base::cat(unknown.length(), " entries are");
  const auto order = base::make<SharedOrder>(*readTrue->order);
  order->steps = steps;
  return base::make<ReadResultTrue>(
      {.ok = true,
       .order = order,
       .notes = readTrue->notes.concat(base::Array<std::string>{
           base::cat(count, " not in this game's shop and ", unknown.length() == 1 ? "was" : "were", " left out: ", named, more, ".")})});
}

}  // namespace cl::client
