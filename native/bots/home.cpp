// Death, retreat and shopping trips: when a bot leaves the field and when it comes back.
#include "bots/home.h"

#include "bots/brain.h"
#include "bots/geometry.h"
#include "bots/shop.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

static bool enemyOperativeNear(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double range);
static bool uplinkReady(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

// Fraction of Integrity below which the bot goes home no matter what.
constexpr double LAST_RESERVE = 0.15;

static bool enemyOperativeNear(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double range) {
  for (const auto& e : view->entities) {
    if (e->kind == sim::EntityViewKind::operative && base::str(e->team) != base::str(b->init->team) &&
        dist(e->x, e->y, view->self->x, view->self->y) <= range)
      return true;
  }
  return false;
}

/** From this far away the Uplink's channel is quicker than the walk home. */
constexpr double UPLINK_FROM = 30;

/**
 * True if the bot should channel its Uplink now: it has the charge, the way home is long, nobody is near enough
 * to break the channel, and it has not been hit for two seconds.
 */
static bool uplinkReady(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  const auto me = view->self;
  if (me->disabled || dist(me->x, me->y, b->spawn->x, b->spawn->y) < UPLINK_FROM) return false;
  if (view->tick - b->attackedTick < 2 * b->init->tickRate || enemyOperativeNear(b, view, 14)) return false;
  for (const auto& e : view->entities) {
    if (e->kind == sim::EntityViewKind::drone && base::str(e->team) != base::str(b->init->team) && dist(e->x, e->y, me->x, me->y) <= 9) return false;
  }
  for (const auto& s : view->structures) {
    if (s->team != b->init->team && s->status == sim::StructureViewStatus::up && dist(s->x, s->y, me->x, me->y) <= s->attackRange + 2) return false;
  }
  for (const auto& p : me->programs)
    if (p->id == b->uplink) return p->charges >= 1;
  return false;
}

/**
 * Handles death, retreat and shopping trips. Returns the commands for this window, or null if the bot is in the
 * field and free to play.
 */
base::Null<base::Array<sim::Command>> homeLogic(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  observe(b, view);
  const auto me = view->self;
  if (!me->alive) {
    b->mode = BrainMode::field;
    const auto buy = shopCommand(b, view);
    return buy ? base::Array<sim::Command>{*buy} : base::Array<sim::Command>{};
  }
  const double fraction = me->integrity / me->maxIntegrity;
  if (b->mode == BrainMode::field) {
    const double cost = nextCost(b, view);
    // A trip home pays once a good sum has come together, and never before the next purchase is affordable.
    // (Until the search bought Programs for a thousand Credits and more, this waited for 2.5 times the next
    // step, which kept expensive first purchases out of the match for minutes.)
    const bool wantsShop = me->credits >= base::max(b->persona->shopAt, cost) && !enemyOperativeNear(b, view, 12);
    // Low Integrity alone is no reason to leave while no enemy Operative is around: with nobody to finish the bot
    // off it keeps pushing, and walks home only when one shows up or when it is nearly gone.
    const bool low = fraction < b->persona->retreatAt && (fraction < LAST_RESERVE || enemyOperativeNear(b, view, 16));
    if (low || wantsShop) b->mode = BrainMode::home;
  }
  if (b->mode != BrainMode::home) {
    // Passing through the base anyway: buy.
    const auto buy = shopCommand(b, view);
    return buy ? base::Null<base::Array<sim::Command>>{base::Array<sim::Command>{*buy}} : base::none;
  }
  // On the way home by Uplink: stand still until the channel is over (any command with the feet would end it).
  if (me->casting != base::none && me->casting->kind == sim::CastingViewKind::channel) return base::Array<sim::Command>{};
  if (!me->inBase && b->uplink != base::none && view->tick - b->castTick >= 2 * b->init->windowTicks && uplinkReady(b, view)) {
    b->lastKey = "";
    b->castTick = view->tick;
    return base::Array<sim::Command>{base::make<sim::CommandCast>({.type = sim::CommandTag::cast, .program = *b->uplink})};
  }
  // The cast went out in the last window and is not in this view yet: do not walk away from it.
  if (b->uplink != base::none && view->tick - b->castTick < 2 * b->init->windowTicks && !me->inBase) return base::Array<sim::Command>{};
  if (!me->inBase || dist(me->x, me->y, b->spawn->x, b->spawn->y) > 6) return moveTo(b, view, b->spawn->x, b->spawn->y);
  const base::Array<sim::Command> out{};
  const auto buy = shopCommand(b, view);
  if (buy)
    out.push(*buy);
  else if (fraction >= b->persona->returnAt)
    b->mode = BrainMode::field;
  return out;
}

}  // namespace cl::bots
