// The seam between the client's logic (native/client) and whatever draws it (the Unreal modules, a test, a
// recorder): small value types every view header uses. No engine types, no includes beyond the standard library.
//
// Conventions of this directory:
// - Map space as the rules use it: metres, x east, y south, height up. A direction is a unit vector in map space,
//   as the rules core keeps facing (facingX, facingY).
// - Time: `Seconds` is match time on the client's display clock (the clock entities are drawn at), `Tick` is the
//   rules core's tick (30 per second).
// - Everything a Frame hands out (spans, string views) is owned by the client and stays valid until the next
//   Client::advance(). A consumer copies what it keeps.
// - Names follow the rules core's view types (packages/sim/src/view/types.ts) where a field is the same thing.
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace cl::view {

using EntityId = std::int32_t;  // team-scoped handle, as the server sends it; stable while the entity is seen
using Seat = std::int32_t;      // player seat, -1 for none
using Tick = std::int32_t;
using Seconds = double;

inline constexpr EntityId kNoEntity = -1;
inline constexpr Seat kNoSeat = -1;
inline constexpr int kTicksPerSecond = 30;

enum class Team : std::uint8_t { A, B, Neutral };

/** How the viewer stands to a thing: decides ring, bar and effect colours (team colour is by relation, not by side). */
enum class Relation : std::uint8_t { Self, Ally, Enemy, Neutral };

struct Vec2 {
  float x = 0.f;
  float y = 0.f;
};

/** A fraction that fills or drains over time, given so that the drawing side can animate it without asking again. */
struct Meter {
  float value = 0.f;  // now
  float max = 0.f;
  float ratePerSecond = 0.f;  // change of `value` per second while nothing else happens (regeneration, decay)
};

template <typename T>
using List = std::span<const T>;
using Text = std::string_view;

}  // namespace cl::view
