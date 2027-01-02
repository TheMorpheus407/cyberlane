// Snapshots on the wire. A view leaves the server in one canonical form (live values rounded to 0.01, entities sorted
// by handle); bots on the server receive exactly this form too, so a bot never knows more than a remote client.
// After the first full snapshot on a connection the server sends deltas: changed fields, new and vanished entities.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::protocol {

struct ViewMessage;

/** A player view without its events: the state part, which is delta-encoded. */
// On the wire a snapshot is the JSON object itself: its keys stand in the order in which wireView made them.
using Snapshot = base::JsonObject;

// export interface SnapshotDelta: the JSON object itself, as diffSnapshot makes it and applyDelta reads it. Its keys
// stand in the order of their making (`add`, `upd` and `del` when first needed), which a record cannot carry.
//   tick: number;
//   window: number;
//   timeSeconds: number;
//   /** Present only when it changed. */
//   winner?: Snapshot["winner"];
//   /** Changed fields of the own Operative. */
//   self?: Fields<SelfView>;
//   /** Changed fields per player, by index into `players`. */
//   players?: [number, Fields<PlayerInfo>][];
//   /** Changed fields per structure, by index into `structures` (map order, fixed). */
//   structures?: [number, Fields<StructureView>][];
//   /** Entities that were not in the previous snapshot, in full. */
//   add?: EntityView[];
//   /** Changed fields of entities that stay, with their handle. */
//   upd?: (Fields<EntityView> & { id: number })[];
//   /** Handles of entities that are no longer in view. */
//   del?: number[];
//   /** Zones, telegraphs and traps in view (M3), in full, present only when the list changed. */
//   zones?: Snapshot["zones"];
//   /** The Relay and the Wrecker (M5), in full, present only when something about them changed. */
//   objectives?: Snapshot["objectives"];
using SnapshotDelta = base::JsonObject;

/** Rounds to 0.01. Integers pass unchanged; -0 becomes 0, so that a value survives a JSON round trip unchanged. */
double roundNumber(double v);

template <class T>
T copyViewData(T value, bool round) {
  const base::Json valueJson = base::toJson(value);
  if (valueJson.isNumber()) {
    const double v = valueJson.asNumber();
    return base::fromJson<T>(round ? roundNumber(v) : v == 0 ? 0 : v, "value");
  }
  if (valueJson.isNull() || valueJson.typeOf() != "object") return value;
  if (valueJson.isArray()) {
    return base::fromJson<T>(valueJson.asArray().map([&](base::Json v) { return copyViewData(v, round); }), "value");
  }
  const base::Record<base::Json> out;
  for (const auto& k : valueJson.asObject().keys()) out.set(k, copyViewData(valueJson[k], round));
  return base::fromJson<T>(out, "value");
}

/** Fresh deep copy of plain JSON data with every number rounded to 0.01. */
template <class T>
T roundDeep(T value) {
  return copyViewData(value, true);
}

struct WireViewResult {
  Snapshot snapshot;
  base::Array<sim::ViewEvent> events;
};
CL_FIELDS(WireViewResult, snapshot, events);

/** The canonical wire form of a player view: what a remote client reconstructs and what a server-side bot gets. */
base::Ref<WireViewResult> wireView(base::Ref<sim::PlayerView> view);

base::Ref<sim::PlayerView> toPlayerView(Snapshot snapshot, base::Array<sim::ViewEvent> events);

/** True if the two snapshots cannot be bridged by a delta (another seat, or the fixed lists changed length). */
bool needsKeyframe(Snapshot prev, Snapshot next);

/**
 * What the deltas of one window have in common. The snapshots of a team's seats share their lists of players, structures
 * and entities (windowViews.h), so what a delta says about these lists is worked out for the first seat and handed to the
 * next ones that have the same lists before and after. Only the last answer is kept. One object per match; what it
 * hands out is part of several deltas and must be treated as immutable, as snapshots are.
 */
class SharedDeltas {
 public:
  /** The part of a delta about the lists: `players`, `structures`, `add`, `upd` and `del`, as far as needed. */
  base::JsonObject lists(Snapshot prev, Snapshot next);
  /**
   * The text of a view, as encodeMessage writes it. A list that stood in a view of the same tick already is not written
   * again: the seats of a team share theirs. It is known by being the same object, never by being alike, so a team only
   * ever gets the text of its own lists.
   */
  std::string encode(const ViewMessage& msg);

 private:
  base::Array<base::Json> lastFrom;
  base::Array<base::Json> lastTo;
  base::Null<base::JsonObject> last = base::none;
  /** The lists written for this tick, with their texts. */
  std::vector<std::pair<base::Json, std::string>> written;
  double writtenAt = -1;
};

/** What changed from `prev` to `next`. The answer is the same with and without `shared`. */
SnapshotDelta diffSnapshot(Snapshot prev, Snapshot next, base::Null<base::Ref<SharedDeltas>> shared = base::none);

/**
 * Applies a delta and returns the new snapshot. `prev` is not changed; unchanged entities, players and structures
 * are shared with it, so snapshots must be treated as immutable.
 */
Snapshot applyDelta(Snapshot prev, SnapshotDelta d);

/** Server side, one per connection: turns snapshots into view messages, full the first time, deltas after that. */
class ViewEncoder {
 private:
  base::Null<Snapshot> prev = base::none;

 public:
  /** The next message will carry a full snapshot (new connection, reconnect, or a skipped message). */
  void reset();

  /** `shared`: what the encoders of one match have in common; without it each works on its own. */
  base::Ref<ViewMessage> message(Snapshot snapshot, base::Array<sim::ViewEvent> events, base::Null<base::Ref<SharedDeltas>> shared = base::none);
};

/** Client side: rebuilds full views from view messages. Returns null for a delta without a base. */
class ViewDecoder {
 public:
  base::Null<Snapshot> snapshot = base::none;

  void reset();

  base::Null<base::Ref<sim::PlayerView>> apply(base::Ref<ViewMessage> msg);
};

}  // namespace cl::protocol
