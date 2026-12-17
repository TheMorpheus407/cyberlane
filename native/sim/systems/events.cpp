// Events of a command window. Each event is recorded once as the truth (server side) and, filtered at the moment
// it happens, once per team that may perceive it. Entity references in team events are that team's aliases.
#include "sim/systems/events.h"

#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static void toTeams(base::Ref<World> world, base::Fn<base::Null<ViewEvent>(double)> make);

void clearWindowEvents(base::Ref<World> world) {
  world->events.setLength(0);
  world->teamEvents[0].setLength(0);
  world->teamEvents[1].setLength(0);
  for (const auto& list : world->seatEvents) list.setLength(0);
}

static void toTeams(base::Ref<World> world, base::Fn<base::Null<ViewEvent>(double)> make) {
  const auto a = make(0);
  if (a.has()) world->teamEvents[0].push(*a);
  const auto b = make(1);
  if (b.has()) world->teamEvents[1].push(*b);
}

/** Public events go to both teams unchanged. */
void emitPublic(base::Ref<World> world, ViewEvent ev) {
  world->teamEvents[0].push(ev);
  world->teamEvents[1].push(ev);
}

void emitPrivate(base::Ref<World> world, double seat, ViewEvent ev) {
  world->seatEvents[seat].push(ev);
}

/** A team perceives damage if it sees the target; it learns the attacker only if it sees the attacker too. */
void emitDamage(base::Ref<World> world, base::Ref<Entity> target, base::Opt<base::Ref<Entity>> attacker, base::Ref<DamageInstance> inst, double dealt,
                double absorbed) {
  world->events.push(base::make<SimEventDamage>({.tick = world->tick, .targetId = target->id, .amount = dealt, .instance = inst}));
  toTeams(world, [&](double team) -> base::Null<ViewEvent> {
    if (!seenByTeam(target, team)) return base::none;
    // The owner's own team always knows whose Program it was; others only if they see the owner (and not disguised).
    const bool knowsAttacker = attacker.has() && seenByTeam(*attacker, team) && !isDisguisedFrom(*attacker, team);
    return base::make<ViewEventDamage>({
        .tick = world->tick,
        .target = displayAlias(target, team),
        .attacker = knowsAttacker ? base::Null<double>(displayAlias(*attacker, team)) : base::none,
        .amount = dealt,
        .damageType = inst->type,
        .sourceKind = inst->sourceKind,
        .program = knowsAttacker ? inst->programId : base::Null<std::string>(base::none),
        .absorbed = absorbed,
        .critical = knowsAttacker && inst->critical.orElse(false) ? base::Opt<bool>(true) : base::none,
    });
  });
}

/** A team perceives an attack being launched only if it sees the attacker. Secondary split targets are fog-filtered. */
void emitAttack(base::Ref<World> world, base::Ref<Entity> attacker, base::Ref<Entity> target,
                base::Opt<base::Array<base::Ref<Entity>>> extraTargets) {
  toTeams(world, [&](double team) -> base::Null<ViewEvent> {
    if (!seenByTeam(attacker, team)) return base::none;
    base::Opt<base::Array<double>> seenExtra = base::none;
    if (extraTargets.has() && extraTargets->length() > 0) {
      for (double i = 0; i < extraTargets->length(); i++) {
        const auto u = (*extraTargets)[i];
        if (seenByTeam(u, team)) {
          if (!seenExtra.has()) seenExtra = base::Array<double>{};
          seenExtra->push(displayAlias(u, team));
        }
      }
    }
    const auto ev = base::make<ViewEventAttack>({
        .tick = world->tick,
        .attacker = displayAlias(attacker, team),
        .target = seenByTeam(target, team) ? base::Null<double>(displayAlias(target, team)) : base::none,
    });
    if (seenExtra.has()) ev->extraTargets = seenExtra;
    return ev;
  });
}

/**
 * Emits the ordered jump chain of a `del.chain` release. Each team receives only the targets it sees, in jump order;
 * if no target is visible, the team receives nothing. The attacker and Program id are named only if the team sees
 * the attacker (matching `emitDamage`, decision 54).
 */
void emitAttackArc(base::Ref<World> world, base::Opt<base::Ref<Entity>> attacker, base::Array<base::Ref<Entity>> targets,
                   base::Null<std::string> programId) {
  if (targets.length() == 0) return;
  toTeams(world, [&](double team) -> base::Null<ViewEvent> {
    const base::Array<double> seen = {};
    for (double i = 0; i < targets.length(); i++) {
      const auto u = targets[i];
      if (seenByTeam(u, team)) seen.push(displayAlias(u, team));
    }
    if (seen.length() == 0) return base::none;
    const bool knowsAttacker = attacker.has() && !attacker->removed && seenByTeam(*attacker, team) && !isDisguisedFrom(*attacker, team);
    return base::make<ViewEventAttackArc>({
        .tick = world->tick,
        .attacker = knowsAttacker ? base::Null<double>(displayAlias(*attacker, team)) : base::none,
        .targets = seen,
        .program = knowsAttacker ? programId : base::none,
    });
  });
}

/**
 * A cast is perceived by the teams that see the caster at that moment, with its aim: the wind-up is the warning
 * a dodging script works with. A cast from the fog is not perceived; what it creates is seen when it enters vision.
 */
void emitCast(base::Ref<World> world, base::Ref<Entity> caster, std::string program, double windup, base::Opt<base::Ref<Entity>> target, double x,
              double y, EmitCastAim aim) {
  world->events.push(base::make<SimEventCast>({.tick = world->tick, .seat = caster->seat, .program = program}));
  toTeams(world, [&](double team) -> base::Null<ViewEvent> {
    if (!seenByTeam(caster, team)) return base::none;
    // The aim point of a cast on a unit is that unit's position: it is given only to a team that sees the unit.
    const bool seesTarget = target.has() && seenByTeam(*target, team);
    const bool known = !target.has() || seesTarget;
    return base::make<ViewEventCast>({
        .tick = world->tick,
        .caster = displayAlias(caster, team),
        .program = program,
        .windup = windup,
        .aim = *base::enumFrom<ViewEventCastAim>(base::str(aim)),
        .target = seesTarget ? base::Null<double>(displayAlias(*target, team)) : base::none,
        .x = known ? x : caster->x,
        .y = known ? y : caster->y,
    });
  });
}

/** Healing is perceived by the teams that see the unit healed. */
void emitHeal(base::Ref<World> world, base::Ref<Entity> target, double amount, base::Opt<base::Ref<Entity>> source) {
  if (amount <= 0) return;
  toTeams(world, [&](double team) -> base::Null<ViewEvent> {
    if (!seenByTeam(target, team)) return base::none;
    const bool knowsSource = source && seenByTeam(*source, team) && !isDisguisedFrom(*source, team);
    return base::make<ViewEventHeal>({
        .tick = world->tick,
        .target = displayAlias(target, team),
        .amount = amount,
        .source = knowsSource ? base::Opt<double>(displayAlias(*source, team)) : base::none,
    });
  });
}

void emitSeen(base::Ref<World> world, EmitSeenType type, base::Ref<Entity> e) {
  toTeams(world, [&](double team) -> base::Null<ViewEvent> {
    if (!seenByTeam(e, team)) return base::none;
    const auto tick = world->tick;
    const auto entity = displayAlias(e, team);
    if (type == EmitSeenType::death) return base::make<ViewEventDeath>({.tick = tick, .entity = entity});
    return base::make<ViewEventRespawn>({.tick = tick, .entity = entity});
  });
}

void emitStructureChange(base::Ref<World> world, base::Ref<Entity> s, StructureChange change) {
  toTeams(world, [&](double team) -> base::Null<ViewEvent> {
    return base::make<ViewEventStructure>({.tick = world->tick, .structure = s->alias[team], .change = change});
  });
}

}  // namespace cl::sim
