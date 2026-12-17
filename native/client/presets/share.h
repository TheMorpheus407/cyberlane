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
#pragma once

#include <string>

#include "base/base.h"
#include "client/presets/entries.h"

namespace cl::client {

inline const std::string SHARE_FORMAT = "cyberlane-build-order";
inline constexpr double SHARE_VERSION = 2;
/** Larger texts are refused unread: 300 entries of the longest id stay far below this. */
inline constexpr double SHARE_MAX_CHARS = 96 * 1024;
inline const std::string SHARE_EXTENSION = ".build-order.json";

/** What a shared text holds: a build order without an id of its own (the library gives it one). */
struct SharedOrder {
  std::string name;
  base::Null<std::string> figure;
  base::Array<std::string> steps;
};
CL_FIELDS(SharedOrder, name, figure, steps);

struct ReadResultTrue {
  bool ok = true;
  base::Ref<SharedOrder> order;
  base::Array<std::string> notes;
};
CL_FIELDS(ReadResultTrue, ok, order, notes);
CL_TAG(ReadResultTrue, ok);

struct ReadResultFalse {
  bool ok = false;
  std::string message;
};
CL_FIELDS(ReadResultFalse, ok, message);
CL_TAG(ReadResultFalse, ok);

using ReadResult = base::Union<ReadResultTrue, ReadResultFalse>;

struct WriteSharedPreset {
  std::string name;
  base::Null<std::string> figure;
  base::Array<std::string> steps;
};
CL_FIELDS(WriteSharedPreset, name, figure, steps);

std::string writeShared(base::Ref<WriteSharedPreset> preset);

/** A file name from the order's name: lower case, words joined by hyphens. */
std::string sharedFileName(std::string name);

/**
 * Reads a shared text as far as its shape goes. Refused: anything that is not this format, a newer version, more
 * entries than a build order holds, an entry that is not a step id. Mended with a note: a missing or unusable
 * name, an Operative this game does not know (the order then fits any).
 */
ReadResult readShared(std::string text);

/**
 * Reads a shared text and looks every entry up in the shop. Entries the shop does not know (or no longer offers
 * at that point of the order) are left out and named; what was bought for them goes with them. An order of which
 * nothing is left is refused.
 */
ReadResult importShared(base::Ref<StepFinder> finder, std::string text);

}  // namespace cl::client
