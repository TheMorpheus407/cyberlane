// Casting validation, wind-ups, channels, toggles, standing upkeep, and Program equipping/granting.
#include "sim/programs/casting.h"
#include "sim/pricing/price.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/interference.h"
#include "sim/programs/exec.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/triggers.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"
#include "sim/systems/respawn.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static base::Ref<CastAim> aimOf(base::Ref<CompiledProgram> prog, double stage);
static void release(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<ProgramState> ps, double stage, base::Ref<FxCtx> c,
                    base::Opt<double> copyUntil = base::none, base::Opt<base::Ref<CompiledProgram>> copySource = base::none);

/**
 * Gives a player Programs that a rule owns (the Programs of a camp buff). They run like bought ones: always-on
 * parts start now, triggers fire, statuses and damage carry their lineage. They are not in the build, cannot be
 * cast, have no price, and start with their charges full. Returns their run-time states for `revokePrograms`.
 */
base::Array<base::Ref<ProgramState>> grantPrograms(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<CompiledProgram>> compiled) {
  const auto e = ownerEntity(rt, player);
  const auto out = base::Array<base::Ref<ProgramState>>{};
  for (const auto& prog : compiled) {
    const auto ps = base::make<ProgramState>({.prog = prog,
                                              .charges = prog->maxCharges,
                                              .fill = 0,
                                              .stage = 0,
                                              .recastUntil = 0,
                                              .live = base::none,
                                              .procAcc = 0,
                                              .nth = 0,
                                              .nextPeriodic = rt->world->tick + periodOf(rt, prog),
                                              .granted = true});
    player->granted.push(ps);
    out.push(ps);
    if (e->alive && prog->kind == ProgramKind::passive && hasStanding(prog)) startStanding(rt, player, ps);
  }
  return out;
}

/** Takes granted Programs away again: their always-on statuses, zones and Sensors end; what is under way stays. */
void revokePrograms(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<ProgramState>> states) {
  for (const auto& ps : states) {
    stopStanding(rt, ps);
    const auto i = player->granted.indexOf(ps);
    if (i >= 0) player->granted.splice(i, 1);
  }
}

/**
 * Replaces a player's equipped Programs after a transaction.
 * A rebuild keeps charges only under the same id with unchanged charges block and structural skeleton, scaling
 * banked progress by price ratio so upgrading capability never mints pre-charged power.
 */
void equipPrograms(base::Ref<Rt> rt, base::Ref<Player> player, base::Array<base::Ref<CompiledProgram>> compiled) {
  const auto world = rt->world;
  const auto old = player->programs;
  const auto next = base::Array<base::Ref<ProgramState>>{};
  for (const auto& prog : compiled) {
    base::Opt<base::Ref<ProgramState>> prev = base::none;
    for (const auto& p : old)
      if (p->prog->id == prog->id) prev = p;
    const auto ps = base::make<ProgramState>({.prog = prog,
                                              .charges = 0,
                                              .fill = 0,
                                              .stage = 0,
                                              .recastUntil = 0,
                                              .live = base::none,
                                              .procAcc = 0,
                                              .nth = 0,
                                              .nextPeriodic = world->tick + periodOf(rt, prog)});
    if (prev && prev->prog->key == prog->key) {
      ps->prog = prev->prog;
      ps->charges = base::min(prev->charges, prog->maxCharges);
      ps->fill = ps->charges >= prog->maxCharges ? 0 : prev->fill;
      ps->stage = prev->stage;
      ps->recastUntil = prev->recastUntil;
      ps->live = prev->live;
      if (ps->live != base::none) ps->live->augments = player->build->augments.clone();
      ps->procAcc = prev->procAcc;
      ps->nth = prev->nth;
      ps->nextPeriodic = prev->nextPeriodic;
    } else if (prev && prev->prog->chargeKey == prog->chargeKey && prev->prog->skeletonKey == prog->skeletonKey && prog->maxCharges > 0) {
      const auto prevPrice =
          base::max(1, priceBuild(rt->ctx->pricing, player->build->augments, base::Array<base::Ref<CompiledProgram>>{prev->prog})->total);
      const auto nextPrice =
          base::max(1, priceBuild(rt->ctx->pricing, player->build->augments, base::Array<base::Ref<CompiledProgram>>{prog})->total);
      const auto ratio = nextPrice > prevPrice ? prevPrice / nextPrice : 1;
      const auto scaled = base::min(prog->maxCharges, (prev->charges + prev->fill) * ratio);
      ps->charges = base::min(prog->maxCharges, base::floor(scaled + 1e-9));
      ps->fill = ps->charges >= prog->maxCharges ? 0 : base::max(0, scaled - ps->charges);
    }
    next.push(ps);
  }
  for (const auto& prev : old) {
    bool kept = false;
    for (const auto& ps : next)
      if (ps->live != base::none && ps->live == prev->live) kept = true;
    if (!kept) stopStanding(rt, prev);
  }
  cancelCasting(rt, player, "rebuilt");
  player->programs = next;
  if (player->copy && !next.some([&](base::Ref<ProgramState> ps) { return ps->prog->key == player->copy->source->key; })) player->copy = base::none;
  const auto e = ownerEntity(rt, player);
  if (e->alive) {
    for (const auto& ps : next)
      if (ps->prog->kind == ProgramKind::passive && ps->live == base::none && hasStanding(ps->prog)) startStanding(rt, player, ps);
  }
}

void cancelCasting(base::Ref<Rt> rt, base::Ref<Player> player, std::string reason) {
  if (player->casting == base::none && player->channel == base::none) return;
  const auto e = ownerEntity(rt, player);
  const auto id = player->casting != base::none ? player->casting->ps->prog->id : player->channel->ps->prog->id;
  player->casting = base::none;
  player->channel = base::none;
  e->busyUntil = rt->world->tick;
  emitPrivate(rt->world, player->seat,
              base::make<ViewEventCastEnded>({.type = ViewEventTag::castEnded, .tick = rt->world->tick, .program = id, .reason = reason}));
}

/** Ends a channel because its owner chose to do something else (move, attack, stop, cancel). */
void interruptByOwner(base::Ref<Rt> rt, base::Ref<Player> player) {
  if (player->channel != base::none) cancelCasting(rt, player, "cancelled");
}

static base::Ref<CastAim> aimOf(base::Ref<CompiledProgram> prog, double stage) {
  return prog->aims[base::min(stage, prog->aims.length() - 1)];
}

/** The radius `team` is shown: a disguised Operative has that of its Drone (view/entityView.cpp). */
static double shownRadius(base::Ref<MatchContext> ctx, base::Ref<Entity> e, double team) {
  if (!isDisguisedFrom(e, team)) return e->radius;
  const auto type = ctx->rules->drones->types.get(base::enumFrom<DroneType>(e->disguise).orElse(DroneType::melee));
  return type ? type->radius : e->radius;
}

/**
 * Checks a cast command against the rules and, if it is legal, spends the charge and the cost and starts the
 * cast. Returns null if the cast was accepted, otherwise the reason for the refusal.
 */
base::Null<std::string> castProgram(base::Ref<Rt> rt, double seat, base::Ref<CastCommand> cmd) {
  const auto world = rt->world;
  const auto player = world->players[seat];
  const auto e = ownerEntity(rt, player);
  const auto copy = player->copy && player->copy->state->prog->id == cmd->program && world->tick < player->copy->until ? player->copy : base::none;
  if (copy && !repriceCopy(rt->ctx, player)) return "unknownProgram";
  const auto ps = copy ? base::Opt<base::Ref<ProgramState>>(copy->state)
                       : player->programs.find([&](base::Ref<ProgramState> p) { return p->prog->id == cmd->program; });
  if (!ps) return "unknownProgram";
  if (!e->alive) return "dead";
  const auto prog = ps->prog;
  if (prog->kind == ProgramKind::passive) return "passive";
  if (base::bitAnd(e->prot, PROT_STASIS) != 0) return "disabled";
  const auto allowCleanse = prog->usableWhileDisabled == true && base::bitAnd(e->cc, base::bitOr(CC_AIRBORNE, CC_SUPPRESS)) == 0;
  if ((disabled(e) || base::bitAnd(e->cc, CC_NO_CAST) != 0) && !allowCleanse) return "disabled";
  if (player->casting != base::none || player->channel != base::none) return "busy";
  if (prog->kind == ProgramKind::toggle && ps->live != base::none) {
    stopStanding(rt, *ps);
    recordUsedLock(rt, player, prog);
    return base::none;
  }
  if (base::bitAnd(e->cc, CC_SILENCE) != 0 && !allowCleanse) return "silenced";
  double stage = 0;
  if (ps->stage > 0) {
    if (world->tick < ps->recastUntil)
      stage = ps->stage;
    else
      ps->stage = 0;
  }
  if (stage == 0) {
    if (ps->charges < 1) return "noCharge";
    const auto short_ = canPay(e, prog->cost, player->credits);
    if (short_ != base::none) return short_;
  }
  const auto aim = aimOf(prog, stage);
  if (aim->groundMobility && base::bitAnd(e->cc, CC_ROOT) != 0) return "rooted";
  if (aim->anyMobility == true && base::bitAnd(e->cc, CC_GROUND) != 0) return "grounded";

  const auto c = blankCtx(e->x, e->y);
  c->dx = player->team == 0 ? 1 : -1;
  base::Opt<base::Ref<Entity>> target = base::none;
  if (aim->kind == AimKind::enemy || aim->kind == AimKind::ally) {
    if (cmd->target == base::none) {
      if (aim->kind == AimKind::ally && aim->includeSelf)
        target = e;
      else
        return "needsTarget";
    } else {
      target = resolveAlias(world, player->team, *cmd->target);
      if (!target || (target->team != player->team && !seenByTeam(*target, player->team))) return "notVisible";
    }
    if (!target->alive || target->inert || !isUnit(*target)) return "invalidTarget";
    // A refusal is free, so it may only say what the caster's team is shown: range comes before the target's class, and
    // the class is that of an illusion's or a disguise's looks. A cast that finds something else inside has no effect.
    if (base::bitAnd(target->prot, base::bitOr(PROT_UNTARGETABLE, PROT_STASIS)) != 0 && !isDisguisedFrom(*target, player->team))
      return "untargetable";
    const auto enemy = target->team != player->team;
    if (enemy != (aim->kind == AimKind::enemy)) return "wrongSide";
    const auto dx = target->x - e->x;
    const auto dy = target->y - e->y;
    double aimRange = aim->range;
    if (aim->rangeNodes && aim->rangeNodes->length() > 0) {
      double scaledMin = base::Infinity;
      for (double ri = 0; ri < aim->rangeNodes->length(); ri++) {
        const auto rn = resolveScaledNodeForEntity(prog->nodes[(*aim->rangeNodes)[ri]], e, rt->ctx->rules->tickRate);
        scaledMin = base::min(scaledMin, rn->p["range"].asNumber());
      }
      if (scaledMin < base::Infinity) aimRange = scaledMin;
    }
    const auto reach = aimRange + shownRadius(rt->ctx, *target, player->team);
    if (dx * dx + dy * dy > reach * reach) return "outOfRange";
    if (aim->classes.indexOf(base::str(shownKind(*target, player->team))) < 0) return "wrongClass";
    if (target->kind == EntityKind::structure && !target->vulnerable) return "invulnerable";
    if (target->id == e->id && !aim->includeSelf) return "notSelf";
    c->aimId = target->id;
    c->ax = target->x;
    c->ay = target->y;
  }
  if (cmd->x != base::none && cmd->y != base::none) {
    const auto g = rt->ctx->grid;
    c->ax = base::max(0, base::min(g->width, *cmd->x));
    c->ay = base::max(0, base::min(g->height, *cmd->y));
  } else if (aim->kind == AimKind::point) {
    return "needsPoint";
  }
  const auto ax = c->ax - e->x;
  const auto ay = c->ay - e->y;
  const auto ad = base::sqrt(ax * ax + ay * ay);
  if (ad > 1e-6) {
    c->dx = ax / ad;
    c->dy = ay / ad;
    e->facingX = c->dx;
    e->facingY = c->dy;
  }

  const auto copyUntil = copy ? base::Opt<double>(copy->until) : base::none;
  const auto copySource = copy ? base::Opt<base::Ref<CompiledProgram>>(copy->source) : base::none;
  const auto castTicks = ticksOf(rt, prog->castSeconds);
  if (copyUntil != base::none && world->tick + castTicks >= *copyUntil) return "expired";
  if (stage == 0) {
    ps->charges--;
    pay(e, prog->cost, 1);
    payCredits(rt, player, prog->cost);
  }
  recordUsedLock(rt, player, copySource.orElse(prog));
  if (copy) player->copy = base::none;
  if (e->stealth > 0 || e->disguise != "") breakStealth(rt, e, BreakStealthReason::act);
  // A cast keeps cover from hiding the caster through its wind-up and for a while after (spec v3 section 7,
  // concealment). The Uplink only takes its owner home: recalling from cover gives nothing away.
  if (prog->innate != true) e->exposedUntil = base::max(e->exposedUntil, world->tick + castTicks + rt->ctx->rules->revealAfterActTicks);
  emitCast(world, e, prog->id, castTicks, target, c->ax, c->ay, *base::enumFrom<EmitCastAim>(base::str(aim->kind)));
  if (prog->kind == ProgramKind::toggle && prog->group != "none") {
    for (const auto& other : player->programs) {
      if (other != *ps && other->prog->kind == ProgramKind::toggle && other->prog->group == prog->group) stopStanding(rt, other);
    }
  }
  if (castTicks > 0) {
    player->casting = base::make<CastState>(
        {.ps = *ps, .endTick = world->tick + castTicks, .stage = stage, .c = c, .copyUntil = copyUntil, .copySource = copySource});
    e->busyUntil = world->tick + castTicks;
  } else {
    release(rt, player, *ps, stage, c, copyUntil, copySource);
  }
  return base::none;
}

static void release(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<ProgramState> ps, double stage, base::Ref<FxCtx> c,
                    base::Opt<double> copyUntil, base::Opt<base::Ref<CompiledProgram>> copySource) {
  const auto world = rt->world;
  const auto prog = ps->prog;
  if (copyUntil != base::none && world->tick >= *copyUntil) {
    emitPrivate(world, player->seat,
                base::make<ViewEventCastEnded>({.type = ViewEventTag::castEnded, .tick = world->tick, .program = prog->id, .reason = "expired"}));
    return;
  }
  const auto e = ownerEntity(rt, player);
  const auto aim = aimOf(prog, stage);
  if (aim->kind == AimKind::enemy || aim->kind == AimKind::ally) {
    const auto t = liveUnit(rt, c->aimId);
    if (!t || base::bitAnd(t->prot, base::bitOr(PROT_UNTARGETABLE, PROT_STASIS)) != 0) {
      emitPrivate(
          world, player->seat,
          base::make<ViewEventCastEnded>({.type = ViewEventTag::castEnded, .tick = world->tick, .program = prog->id, .reason = "targetGone"}));
      return;
    }
  }
  c->x = e->x;
  c->y = e->y;
  c->sx = e->x;
  c->sy = e->y;
  // Fog-safe Signal Copy memory: record only when an opposing team actually saw this eligible release (never from fog or disguise, never copies of copies).
  if (ps->granted != true && prog->innate != true && !prog->recast && (prog->kind == ProgramKind::active || prog->kind == ProgramKind::channel) &&
      !prog->nodes.some([&](base::Ref<CNode> node) { return node->block == "frm.copy"; })) {
    const double opp = player->team == 0 ? 1 : 0;
    if (seenByTeam(e, opp) && e->disguise == "") player->lastSeenCast.set(opp, prog);
  }
  const auto root = rootOf(prog);
  const auto stages = prog->recast != base::none ? prog->recast->kids["stages"] : base::Array<double>{};
  if (stage < stages.length()) {
    ps->stage = stage + 1;
    const auto recEnd = world->tick + ticksOf(rt, prog->recast->p["window"].asNumber());
    ps->recastUntil = copyUntil != base::none ? base::min(recEnd, *copyUntil) : recEnd;
  } else {
    ps->stage = 0;
  }
  if (prog->kind == ProgramKind::toggle) {
    startStanding(rt, player, ps);
    fireOnCast(rt, player);
    return;
  }
  const auto x = newExec(rt, player, prog, ExecKind::program, newActivation(rt), false);
  if (ps->granted == true) x->granted = true;
  if (copyUntil != base::none) x->expiresAt = copyUntil;
  if (copySource != base::none) x->copySource = copySource;
  if (prog->kind == ProgramKind::channel) {
    const auto secs = ticksOf(rt, root->p["seconds"].asNumber());
    const auto interval = ticksOf(rt, root->p["interval"].asNumber());
    const auto chEnd = copyUntil != base::none ? base::min(world->tick + secs, *copyUntil) : world->tick + secs;
    if (chEnd <= world->tick) return;
    player->channel =
        base::make<ChannelState>({.ps = ps, .exec = x, .startTick = world->tick, .endTick = chEnd, .nextTick = world->tick + interval, .c = c});
    e->busyUntil = chEnd;
    run(rt, x, root, "onStart", c);
    fireOnCast(rt, player);
    return;
  }
  if (stage == 0)
    run(rt, x, root, "do", c);
  else
    run(rt, x, prog->nodes[stages[stage - 1]], "do", c);
  fireOnCast(rt, player);
}

void updateCasting(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e) {
  const auto world = rt->world;
  const auto cast = player->casting;
  if (cast != base::none) {
    if (!e->alive || disabled(e)) {
      cancelCasting(rt, player, "interrupted");
    } else if (cast->copyUntil != base::none && world->tick >= *cast->copyUntil) {
      cancelCasting(rt, player, "expired");
    } else if (world->tick >= cast->endTick) {
      player->casting = base::none;
      release(rt, player, cast->ps, cast->stage, cast->c, cast->copyUntil, cast->copySource);
    }
  }
  const auto ch = player->channel;
  if (ch != base::none) {
    const auto root = rootOf(ch->ps->prog);
    if (!e->alive || disabled(e) || (root->p.get("breaksOnDamage") == base::Json(true) && e->hurtTick >= ch->startTick)) {
      cancelCasting(rt, player, "interrupted");
      return;
    }
    const auto c = childCtx(ch->c);
    c->x = e->x;
    c->y = e->y;
    c->sx = e->x;
    c->sy = e->y;
    if (world->tick >= ch->endTick) {
      player->channel = base::none;
      if (ch->exec->expiresAt == base::none || world->tick < *ch->exec->expiresAt) run(rt, ch->exec, root, "onComplete", c);
    } else if (world->tick >= ch->nextTick) {
      ch->nextTick += ticksOf(rt, root->p["interval"].asNumber());
      run(rt, ch->exec, root, "onTick", c);
    }
  }
}

void updateStanding(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<Entity> e, base::Array<base::Ref<ProgramState>> list) {
  const auto outsideBase = e->alive && !inOwnBase(rt->ctx, e);
  const auto movingWithStandingEffect =
      e->alive && e->pathIdx < e->path.length() && (e->speed > e->baseSpeed + 1e-9 || e->terrainPass || e->stealth > 0);
  for (const auto& ps : list) {
    const auto prog = ps->prog;
    if (prog->kind == ProgramKind::toggle && ps->live != base::none) {
      const auto share = 1 / rt->ctx->rules->tickRate;
      const auto u = prog->upkeep;
      if (!e->alive || e->bw < u->bandwidth * share || e->en < u->energy * share || (u->integrity > 0 && e->hp <= u->integrity * share))
        stopStanding(rt, ps);
      else
        pay(e, u, share);
    }
    if ((outsideBase || movingWithStandingEffect) && ps->live != base::none && ps->granted != true) {
      recordUsedLock(rt, player, prog);
    }
    if (prog->trigger != base::none && prog->trigger->block == "trg.periodic" && e->alive && rt->world->tick >= ps->nextPeriodic) {
      ps->nextPeriodic = rt->world->tick + ticksOf(rt, prog->trigger->p["seconds"].asNumber());
      fireDaemon(rt, player, ps, base::none, base::none);
    }
  }
}

}  // namespace cl::sim
