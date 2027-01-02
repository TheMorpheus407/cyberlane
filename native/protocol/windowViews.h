// The views of one window boundary. What a team sees is built, rounded and turned into JSON once and shared by its
// seats; per seat only the own Operative and the private events are added. A bot gets the rounded view as typed data,
// equal in every value to toPlayerView(wireView(buildPlayerView(...))), without the way through JSON.
//
// Shared parts are immutable, as snapshots are (applyDelta): a bot gets lists of its own, but the records in them are
// those of the other bots of its team, and the Program definitions those of all bots of the match. Nothing in a bot's
// view is an object of the world or part of what people are sent: whatever a bot does to it, no message changes.
#pragma once

#include <array>

#include "base/base.h"
#include "protocol/snapshot.h"
#include "sim/context.h"
#include "sim/types.h"
#include "sim/view/types.h"

namespace cl::protocol {

/**
 * The Program definitions of a match as its views show them. A definition is frozen when it is compiled and stands in
 * every view of its owner, so it is copied once and its JSON is written once. One object per match. Definitions are held
 * weakly: what is left of those the world has given up is swept as new ones come (base::WeakMap), so a player who commits
 * new Programs for a whole match does not make this grow.
 */
class ShownDefinitions {
 public:
  /** The copy that views show in place of the world's own object. */
  base::Ref<sim::ProgramDef> copyOf(const base::Ref<sim::ProgramDef>& def) const;
  /** The JSON of such a copy, written when the copy was made: what a bot does to the copy does not change it. */
  base::Json jsonOf(const base::Ref<sim::ProgramDef>& copy) const;
  /** What a team was shown last: a record that stays as it is keeps its JSON object (jsonLike.h). By team, never mixed. */
  struct Lists {
    base::Null<base::JsonArray> entities = base::none;
    base::Null<base::JsonArray> structures = base::none;
  };
  mutable std::array<Lists, 2> shown;

 private:
  const base::WeakMap<base::Ref<sim::ProgramDef>, base::Ref<sim::ProgramDef>> copies;
  const base::WeakMap<base::Ref<sim::ProgramDef>, base::Json> texts;
};

class WindowViews {
 public:
  WindowViews(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, base::Ref<ShownDefinitions> definitions)
      : ctx(ctx), world(world), definitions(definitions) {}

  /** What a remote client is sent: as wireView(buildPlayerView(ctx, world, seat)). */
  base::Ref<WireViewResult> wire(double seat);
  /**
   * Writes what the team of `seat` is sent. Never needed; but called for the people before the bots get their views, it
   * saves a copy, as the bots can then have the records that the messages were written from.
   */
  void prepare(double seat);
  /** What a bot is given: as toPlayerView of the same. */
  base::Ref<sim::PlayerView> forBot(double seat);

 private:
  /** A team's view at `tick`: commands handed in do not change it, a tick does. */
  struct Team {
    double tick = -1;
    /** As the rules core builds it; it is copied and never handed out. */
    base::Ref<sim::TeamView> raw;
    /** Rounded, each made when first needed: the records the messages are written from, and those the bots are given. */
    base::Ref<sim::TeamView> forPeople = nullptr;
    base::Ref<sim::TeamView> forBots = nullptr;
    /** The JSON of `forPeople`. */
    base::Null<base::JsonObject> json = base::none;
  };
  Team& team(double index);
  base::Ref<sim::TeamView> rounded(const Team& t);
  base::JsonObject json(Team& t);
  base::Ref<sim::SelfView> self(double seat);
  /** The events of a seat: those its team has in `shown`, and its own. */
  base::Array<sim::ViewEvent> events(const Team& t, const base::Ref<sim::TeamView>& shown, double seat);

  base::Ref<sim::MatchContext> ctx;
  base::Ref<sim::World> world;
  base::Ref<ShownDefinitions> definitions;
  std::array<Team, 2> teams;
};

}  // namespace cl::protocol
