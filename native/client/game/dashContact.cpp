#include "client/game/dashContact.h"

#include "base/inexact.h"

namespace cl::client {

// Direct targeted damage has no server projectile. All other deliveries already have a carrier.
bool directStrike(base::Opt<base::Null<base::Ref<ProgramInfo>>> info) {
  return info.has() && *info && (*info)->prog->nodes.some([&](base::Ref<sim::CNode> n) {
    return n->block == "del.target_enemy" && n->kids.get("effects") && n->kids["effects"].length() == 1 &&
           (*info)->prog->nodes[n->kids["effects"][0]]->block == "dmg.direct";
  });
}

/** A moving target or interpolation boundary can leave the dash a frame short of the projected edge. */
void waitForDashContact(base::Array<base::Ref<Due>> queue, double tick, base::Map<double, base::Ref<Body>> bodies) {
  bool changed = false;
  for (const auto& item : queue) {
    if (item->tick > tick) break;
    if (!item->dashDeadline.has() || *item->dashDeadline <= tick) continue;
    const auto evDamage = item->ev.tryAs<sim::ViewEventDamage>();
    if (!evDamage || !evDamage->attacker.has()) continue;
    const auto source = bodies.get(*evDamage->attacker);
    const auto target = bodies.get(evDamage->target);
    if (source && target && base::inexact::hypot(target->x - source->x, target->y - source->y) > source->radius + target->radius + 0.16) {
      item->tick = base::min(*item->dashDeadline, tick + 0.25);
      changed = true;
    }
  }
  if (changed) {
    for (const auto& item : queue)
      if (item->interruptContact) item->tick = item->interruptContact->tick;
    queue.sort([](base::Ref<Due> a, base::Ref<Due> b) { return a->tick - b->tick; });
  }
}

double dashTravel(base::Opt<base::Null<base::Ref<ProgramInfo>>> info, base::Ref<Body> source, base::Ref<Body> victim) {
  const base::Opt<base::Array<base::Ref<sim::CNode>>> nodes =
      info.has() && *info ? base::Opt<base::Array<base::Ref<sim::CNode>>>{(*info)->prog->nodes} : base::none;
  if (!nodes) return 0;
  for (const auto& delivery : *nodes) {
    if (delivery->block != "del.target_enemy") continue;
    const auto effects = delivery->kids.get("effects").orElse(base::Array<double>{}).map([&](double id) { return (*nodes)[id]; });
    const auto dash =
        effects.find([](base::Ref<sim::CNode> n) { return n->block == "mob.dash" && n->p.get("toward").orElse(base::Json{}) == "target"; });
    if (!dash || !effects.some([](base::Ref<sim::CNode> n) { return n->block == "dmg.direct"; })) continue;
    const double reach = base::max(0, base::inexact::hypot(source->x - victim->x, source->y - victim->y) - source->radius - victim->radius);
    const auto distance = dash->p.get("distance").orElse(base::Json{});
    const auto speed = dash->p.get("speed").orElse(base::Json{});
    return base::min(reach, distance.isNumber()                      ? distance.asNumber()
                            : distance.isNull() || distance.isBool() ? double(distance.truthy())
                                                                     : base::toNumber(base::str(distance))) /
           base::max(1, speed.isNumber()                   ? speed.asNumber()
                        : speed.isNull() || speed.isBool() ? double(speed.truthy())
                                                           : base::toNumber(base::str(speed)));
  }
  return 0;
}

double pendingDamage(base::Array<base::Ref<PendingDamageQueue>> queue, double target, double tick) {
  double amount = 0;
  for (const auto& entry : queue) {
    const auto ev = entry->ev;
    if (const auto evDamage = ev.tryAs<sim::ViewEventDamage>()) {
      if (evDamage->target == target && evDamage->tick <= tick && tick < entry->tick) amount += evDamage->amount;
    }
  }
  return amount;
}

}  // namespace cl::client
