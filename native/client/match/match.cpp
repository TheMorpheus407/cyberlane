// One match without pictures: the reference of native/client/match/. It is packages/client/src/game/game.ts with
// everything that draws taken out: views in, the clock, the prediction of the own Operative, of its basic attack
// and of its casts, the queue of what happens at render time, orders and casts out of intents. What game.ts
// handed to three.js, to the DOM and to the sound engine leaves here as state of the frame (frame.ts) or as a
// beat. The order of statements inside a function is game.ts's, so that both can be read side by side; the name
// of the function in game.ts stands in each comment.
//
// Not here, on purpose: the clip timing of single figures (basicAttackSync.ts, sudoAttackSync.ts,
// omaTimingSync.ts, the `omaCasts` of game.ts). The seam gives the rules' release times; lining a clip up with
// them is the Figures module's (native/client/view/README.md, rule 5).
#include "client/match/match.h"

#include "sim/types.h"

#include "base/inexact.h"
#include "client/audio/matchEnd.h"
#include "client/game/contactIntegrity.h"
#include "client/game/dashContact.h"
#include "client/game/guide/emptySlotModel.h"
#include "client/game/hud/actionBarModel.h"
#include "client/game/hud/creditFeedbackModel.h"
#include "client/game/predict.h"
#include "client/game/uplink.h"
#include "protocol/codec.h"

namespace cl::client {

static base::Record<std::string> REJECT_TEXT();

static base::Record<std::string> REJECT_TEXT() {
  static thread_local const base::Record<std::string> value = {
      {"notVisible", "Target not visible"},
      {"unreachable", "Cannot get there"},
      {"invulnerable", "Target is invulnerable"},
      {"friendly", "Cannot attack allies"},
      {"ownDroneNeedsAllowOwn", "Own Drones only with attack-move"},
      {"notImplemented", "Not in play yet"},
      {"notInBase", "Shop only in base or while offline"},
      {"insufficientCredits", "Not enough Credits"},
      {"dead", "Offline"},
      {"self", "Cannot attack yourself"},
  };
  return value;
}

/** A held right button gives a new move at most this often, and only after the pointer moved this far (game.ts, frame). */
constexpr double HELD_MOVE_MS = 110;
constexpr double HELD_MOVE_DISTANCE = 0.4;
/** A unit this close to the own Operative's edge is struck, not shot at (game.ts). */
constexpr double MELEE_REACH = 1.2;

Match::Match(base::Ref<protocol::MatchStart> match, base::Ref<MatchLink> link, base::Ref<MatchSettings> settings)
    : match(match),
      nav(base::create<Nav>(match->map, match->balance, match->team)),
      fog([&] {
        const auto relayRules = match->balance->objectives->relay;
        return base::create<FogField>(nav, match->map->width, match->map->height,
                                      relayArea(match->map, relayRules ? base::Opt<base::Array<std::string>>(relayRules->visionTags) : base::none,
                                                !relayRules || relayRules->implemented));
      }()),
      timeline(base::create<Timeline>(match->tickRate, match->windowTicks)),
      predictor(base::create<Predictor>(nav)),
      book(base::create<ProgramBook>(match->balance)),
      attackPred(base::create<AttackFlights>(match->balance->operative->attack->projectileSpeed, match->windowTicks, match->tickRate)),
      castPred(base::create<CastPredictor>(base::make<CastPredictorOptions>(
          {.tickRate = match->tickRate,
           .windowTicks = match->windowTicks,
           .lineClear = [this](double ax, double ay, double bx, double by) { return nav->lineOfSight(ax, ay, bx, by); },
           .width = match->map->width,
           .height = match->map->height}))),
      link(link),
      settings(settings),
      gate(base::create<ActionGate>(match->windowTicks)),
      revealTicks(base::round(match->balance->operative->revealAfterActSeconds.orElse(2) * match->tickRate)),
      lookup([this](double id) -> base::Null<base::Ref<TargetInfo>> {
        const auto v = latest;
        if (!v) return base::none;
        const auto e = v->entities.find([&](base::Ref<sim::EntityView> x) { return x->id == id; });
        if (e) return predictor->targetInfo(*e, *v, estNow(), this->match->tickRate, attackPred);
        const auto s = v->structures.find(
            [&](base::Ref<sim::StructureView> x) { return x->id == id && x->status == sim::StructureViewStatus::up && x->visible; });
        return s ? base::Null<base::Ref<TargetInfo>>(base::make<TargetInfo>({.x = s->x, .y = s->y, .radius = s->radius})) : base::none;
      }) {}

/** game.ts startClock: the clock starts at `at` (ms); `anchored`: the views' tick 0 falls on it. */
void Match::startClock(double at, bool anchored) {
  this->goAt = at;
  if (anchored) this->timeline->anchor(0, at);
}

bool Match::lastHitMarker() {
  return this->settings->lastHitMarker;
}

base::Null<std::string> Match::uplinkId() {
  return book->uplink ? base::Null<std::string>(book->uplink->def->id) : base::none;
}

double Match::slotOf(std::string id) {
  return id == this->uplinkId() ? UPLINK_SLOT : this->slots.indexOf(id);
}

// -------------------------------------------------------------------------------------------------------------
// Messages

/** game.ts onMessage. */
void Match::onMessage(protocol::ServerMessage msg, double now) {
  this->now = now;
  if (const auto view = msg.tryAs<protocol::ViewMessage>())
    onView(*view, now);
  else if (const auto ack = msg.tryAs<protocol::ServerMessageAck>()) {
    const auto applies = protocol::effectTick(ack->w, this->match->windowTicks);
    if (this->guides) this->guides->ack(ack->n, applies, ack->q);
    this->predictor->ack(ack->n, applies, ack->q);
    this->orders->ack(ack->n, applies);
    this->castPred->ack(ack->n, applies, ack->w);
    this->seqOfN.set(ack->n, ack->q);
    this->nOfSeq.set(ack->q, ack->n);
    if (this->nOfSeq.size() > 400) this->nOfSeq.del(*this->nOfSeq.keys().begin());
    if (this->seqOfN.size() > 400) this->seqOfN.del(*this->seqOfN.keys().begin());
    for (const auto& c : this->sentCasts)
      if (c->n == ack->n) c->seq = ack->q;
    for (const auto& d : this->gate->ack(ack->n, ack->w)) this->actionDropped(d->n, d->kind);
    this->flushHeld();
    // The window the server put a script's command into, against the window it was decided for.
    if (this->scripts) this->scripts->onAck(ack->n, ack->w);
  } else if (const auto error = msg.tryAs<protocol::ServerMessageError>(); error && error->n.has()) {
    this->predictor->refused(*error->n);
    this->orders->forget(*error->n);
    this->attackPred->refused(*error->n, now);
    this->gate->forget(*error->n);
    this->castRefused(*error->n, error->code == protocol::ErrorCode::rateLimited ? "Too many commands" : "Command refused");
    if (this->scripts) this->scripts->onRefused(*error->n);
    if (error->code == protocol::ErrorCode::rateLimited && !this->foreign.has(*error->n)) this->toast("Too many commands");
  } else if (msg.is<protocol::ServerMessageStart>()) {
    // Reconnected: a full view follows.
    this->decoder->reset();
  }
}

/** game.ts onView. */
void Match::onView(base::Ref<protocol::ViewMessage> msg, double now) {
  const auto view = this->decoder->apply(msg);
  if (!view) return;
  this->arrived.push(*view);
  this->shotContacts->observe(this->latest, *view);
  this->timeline->push(*view, now);
  if (this->guides) this->guides->onView(this->latest, *view);
  this->latest = view;
  this->predictor->onView(*view);
  this->fog->compute(*view);
  if (this->fogFirst) {
    this->fog->ease(0, true);
    this->fogFirst = false;
  }
  // The own figure falls when the view says so (the death event at render time comes later) and gets up when
  // the view brings it back.
  if (this->wasAlive == true && !view->self->alive)
    this->beats.push(base::make<MatchBeatOwnDown>({.at = view->tick, .x = view->self->x, .y = view->self->y}));
  if (this->wasAlive == false && view->self->alive)
    this->beats.push(base::make<MatchBeatOwnRespawn>({.at = view->tick, .x = view->self->x, .y = view->self->y}));
  this->wasAlive = view->self->alive;
  // One rule for all discontinuous relocations (Uplink, respawn, teleports, swaps, portals, rewinds).
  const auto ownSample = base::make<OwnMotionSample>({.tick = view->tick, .x = view->self->x, .y = view->self->y, .alive = view->self->alive});
  const auto relocation = detectOwnRelocation(this->lastOwnServer, ownSample, this->match->tickRate);
  this->lastOwnServer = ownSample;
  if (relocation)
    this->beats.push(base::make<MatchBeatRelocation>(
        {.at = view->tick, .fromX = relocation->fromX, .fromY = relocation->fromY, .toX = relocation->toX, .toY = relocation->toY}));
  // Events: own feedback now, everything that shows in the world at render time.
  this->castPred->onView(*view, this->timeline->now(now), now);
  this->gate->prune(this->timeline->now(now));
  const auto changes = view->events.filter([](sim::ViewEvent e) {
    const auto structure = e.tryAs<sim::ViewEventStructure>();
    return structure && structure->change != sim::StructureChange::restored;
  });
  contactViews->push(*view, now,
                     base::truthy(changes.length()) ? base::max(changes.map([](sim::ViewEvent e) { return CL_GET(e, tick); })) : view->tick);
  const auto creditAt = creditSources(*view, this->match->map);
  for (const auto& ev : view->events) {
    if (const auto e = ev.tryAs<sim::ViewEventDeath>()) {
      this->deadUnits.add(e->entity);
      if (this->deadUnits.size() > 200) this->deadUnits.del(*this->deadUnits.values().begin());
    }
  }
  for (const auto& ev : view->events) {
    if (const auto e = ev.tryAs<sim::ViewEventRejected>()) {
      this->predictor->rejected(e->seq);
      const auto n = this->nOfSeq.get(e->seq);
      if (e->command == "cast") {
        if (n != base::none) this->castRefused(*n, CAST_REASON_TEXT().get(e->reason).orElse(e->reason), e->reason);
        continue;
      }
      if (e->command == "commit") {
        this->beats.push(base::make<MatchBeatEvent>({.at = e->tick, .ev = ev, .predicted = false, .shown = 0}));
        continue;
      }
      if ((e->command == "attack" || e->command == "attackMove") && n != base::none) this->attackPred->refused(*n, now);
      // A refusal of a script's command is the script's to read (it gets the same event), not a toast.
      const auto text = n != base::none && this->foreign.has(*n) ? base::none : REJECT_TEXT().get(e->reason);
      if (text.has() && !text->empty()) this->toast(*text);
      this->beats.push(base::make<MatchBeatEvent>({.at = e->tick, .ev = ev, .predicted = false, .shown = 0}));
      continue;
    }
    if (ev.is<sim::ViewEventPurchase>() || ev.is<sim::ViewEventQuote>()) {
      // The shop's: told at once, not at render time.
      this->beats.push(base::make<MatchBeatEvent>({.at = CL_GET(ev, tick), .ev = ev, .predicted = false, .shown = 0}));
      continue;
    }
    const auto s = base::make<ScheduledEvent>({{.tick = CL_GET(ev, tick), .ev = ev}});
    if (const auto e = ev.tryAs<sim::ViewEventDamage>();
        e && e->program.has() && e->program->has() && !(*e->program)->empty() && e->attacker.has() && e->sourceKind == sim::SourceKind::program) {
      const auto ip = this->timeline->at(e->tick);
      const auto bodies = ip ? interpolate(*ip) : base::Array<base::Ref<EntityState>>{};
      const auto caster = bodies.find([&](base::Ref<EntityState> b) { return b->e->id == e->attacker; });
      const auto target = bodies.find([&](base::Ref<EntityState> b) { return b->e->id == e->target; });
      if (caster && target) {
        const auto info = this->infoOf(this->seatOf(e->attacker), *e->program);
        const bool lethal = view->events.some([&](sim::ViewEvent event) {
          const auto death = event.tryAs<sim::ViewEventDeath>();
          return death && death->entity == e->target;
        });
        if (directStrike(info)) {
          const auto dist = base::inexact::hypot(target->x - caster->x, target->y - caster->y);
          const auto ticks = base::min(0.18, dist / 44) * this->match->tickRate;
          if (!lethal) s->tick += ticks;
          s->tracer = base::make<ScheduledEventTracer>({.start = s->tick - ticks});
        } else if (!lethal) {
          const double travel = dashTravel(info, base::make<Body>({.x = caster->x, .y = caster->y, .radius = caster->e->radius}),
                                           base::make<Body>({.x = target->x, .y = target->y, .radius = target->e->radius}));
          s->tick += travel * this->match->tickRate;
          if (travel > 0) s->dashDeadline = s->tick + this->timeline->windowTicks + 1;
        }
      }
    }
    if (const auto e = ev.tryAs<sim::ViewEventDeath>()) {
      for (const auto& queued : this->queue) {
        if (const auto damage = queued->ev.tryAs<sim::ViewEventDamage>(); damage && damage->target == e->entity) {
          queued->tick = base::min(queued->tick, e->tick);
          queued->dashDeadline = base::none;
        }
      }
    }
    if (ev.is<sim::ViewEventCredits>()) {
      const auto found = creditAt.get(ev);
      if (found.has()) {
        const auto src = base::make<CreditSource>({});
        if (found->has()) {
          if (std::holds_alternative<double>(**found)) {
            src->hasTarget = true;
            src->target = std::get<double>(**found);
          } else {
            const auto pt = std::get<base::Ref<Point>>(**found);
            src->hasPoint = true;
            src->x = pt->x;
            src->y = pt->y;
          }
        }
        s->creditAt = src;
      }
    }
    if (const auto e = ev.tryAs<sim::ViewEventAttack>(); e && e->attacker == view->self->id && this->attackPred->confirm(e->target, e->tick))
      s->predicted = true;
    if (const auto e = ev.tryAs<sim::ViewEventCast>(); e && e->caster == view->self->id) {
      if (this->guides && uplinkId() != e->program) this->guides->ownCast();
      const auto c = sentCasts.find([&](base::Ref<SentCast> x) { return !x->seen && x->program == e->program; });
      if (c) c->seen = true;
      if (this->castPred->confirm(*e)) s->predictedCast = true;
    }
    if (const auto e = ev.tryAs<sim::ViewEventDamage>(); e && e->attacker == view->self->id && e->sourceKind == sim::SourceKind::basicAttack)
      this->attackPred->scheduleHit(e->target, e->tick);
    if (const auto e = ev.tryAs<sim::ViewEventDamage>(); e && e->attacker == view->self->id && e->sourceKind == sim::SourceKind::program &&
                                                         e->program.has() && e->program->has() && !(*e->program)->empty())
      this->castPred->scheduleHit(**e->program, e->target, e->tick);
    this->queue.push(s);
  }
  for (const auto& item : this->queue) {
    const auto e = item->ev.tryAs<sim::ViewEventCastEnded>();
    if (!e || e->reason != "interrupted") continue;
    if (const auto info = ownProgram(*view, e->program); info && info->recall) {
      if (!item->interruptContact.has()) {
        const auto found = interruptingContact(queue, view->self->id, e->tick);
        if (found.has()) item->interruptContact = base::Ref<Due>(*found);
      }
      if (item->interruptContact) item->tick = item->interruptContact->tick;
    }
  }
  attackPred->onView(base::make<ShotView>(
      {.tick = view->tick,
       .self = base::make<ShotViewSelf>({.id = view->self->id,
                                         .attackCooldown = view->self->attackCooldown,
                                         .attackReadyIn = view->self->attackReadyIn,
                                         .alive = view->self->alive}),
       .entities = view->entities.map([](base::Ref<sim::EntityView> e) {
         return base::make<ShotViewEntities>({.id = e->id, .sourceId = e->sourceId, .targetId = e->targetId, .kind = e->kind, .subtype = e->subtype});
       })}));
  queue.sort([](base::Ref<ScheduledEvent> a, base::Ref<ScheduledEvent> b) { return a->tick - b->tick; });
  this->followAttackMove(*view);
  if (this->scripts) {
    // After a script's shot the hand's standing order is given again (scripts/handOrder.ts); then the script decides
    // on this view. Before the clock it waits with the hand (game.ts heldView, goLive).
    this->scripts->afterView(*view);
    if (this->live)
      this->scripts->window(*view);
    else
      this->heldView = *view;
  }
  if (view->winner != base::none) this->ended = true;
}

/** game.ts castRefused: the charge shown as spent comes back, and the reason is said. */
void Match::castRefused(double n, std::string text, base::Opt<std::string> reason) {
  if (this->castPred->takeBack(n, this->now)) this->beats.push(base::make<MatchBeatRetracted>({.at = this->estNow(), .n = n}));
  this->gate->forget(n);
  this->orders->forget(n);
  const double i = sentCasts.findIndex([&](base::Ref<SentCast> c) { return c->n == n; });
  if (i < 0) return;
  const auto c = this->sentCasts[i];
  this->sentCasts.splice(i, 1);
  this->predictedStage.del(c->program);
  const auto s = this->spent.get(c->program);
  if (s) {
    s->charges = base::max(0, s->charges - 1);
    if (s->charges == 0) this->spent.del(c->program);
  }
  // A queued cast the core still found out of range (the unit walked on): walk on and try again.
  if (reason == "outOfRange" && c->queued && this->castQueue->requeue(*c->queued, this->orderStamp)) return;
  if (!this->foreign.has(n)) this->toast(text);
}

/** game.ts followAttackMove: the attack-move's target choice is the core's; the prediction follows it. */
void Match::followAttackMove(base::Ref<sim::PlayerView> view) {
  const auto s = view->self;
  const auto step = client::followAttackMove(
      base::make<OwnOrderView>({.alive = s->alive,
                                .order = *base::enumFrom<OwnOrderViewOrder>(base::str(s->order)),
                                .targetId = s->targetId,
                                .attackMove = s->attackMove ? base::Null<base::Ref<OwnOrderViewAttackMove>>(
                                                                  base::make<OwnOrderViewAttackMove>({.x = s->attackMove->x, .y = s->attackMove->y}))
                                                            : base::none}),
      view->tick, estNow(), orders, base::make<FollowAttackMovePredicted>({.mode = base::str(predictor->mode), .target = predictor->target}));
  if (step.has() && step->is<FollowStepAttack>()) {
    this->predictor->adoptAttack(step->as<FollowStepAttack>()->target);
    this->attackPred->setOrder(-1);
  } else if (step.has() && step->is<FollowStepMove>()) {
    this->predictor->adoptMove(step->as<FollowStepMove>()->x, step->as<FollowStepMove>()->y);
  } else if (step.has() && step->is<FollowStepStand>()) {
    this->predictor->endOrder();
  }
}

// -------------------------------------------------------------------------------------------------------------
// Orders

double Match::estNow() {
  return this->timeline->now(this->now);
}

void Match::toast(std::string text) {
  this->beats.push(base::make<MatchBeatToast>({.at = this->estNow(), .text = text, .chargeWait = base::none}));
}

/** game.ts slotStatus, the part the charge countdown reads. */
base::Null<base::Ref<ChargeWait>> Match::chargeWait(std::string id) {
  const auto v = this->latest;
  const auto info = v ? ownProgram(*v, id) : base::none;
  if (!v || !info) return base::none;
  const auto lock = slotLock(id, *info, *v, stageNow(id, info)->stage);
  if (!lock.has() || *lock != "noCharge" || uplinkId() == id) return base::none;
  return chargeWaitModel(*info, (*v)->self->programs.find([&](base::Ref<sim::ProgramStateView> program) { return program->id == id; }),
                         (*v)->self->effects, this->match->tickRate);
}

/** game.ts showChargeWait: a toast that counts down with the charge. */
bool Match::showChargeWait(std::string id) {
  const auto wait = chargeWait(id);
  if (!wait || wait->message.empty()) return false;
  this->beats.push(base::make<MatchBeatToast>({.at = this->estNow(), .text = wait->message, .chargeWait = id}));
  return true;
}

double Match::send(sim::Command cmd) {
  const auto n = this->link->command(cmd);
  this->noteOrigin(n, cmd);
  return n;
}

/** A command of the shop or of auto-buy (game.ts hands `cmd => this.send(cmd)` to both). */
double Match::sendCommand(sim::Command cmd) {
  return this->send(cmd);
}

/** game.ts noteOrigin. */
void Match::noteOrigin(double n, sim::Command cmd) {
  if (cmd.is<sim::CommandMove>() || cmd.is<sim::CommandStop>() || cmd.is<sim::CommandAttack>() || cmd.is<sim::CommandAttackMove>())
    this->orders->ordered(n, this->estNow());
  if (this->origin == MatchOrigin::hand) {
    if (this->scripts) this->scripts->manual(cmd);
    return;
  }
  this->foreign.add(n);
  if (this->foreign.size() > 400) this->foreign.del(*this->foreign.values().begin());
}

/**
 * game.ts foreignCommand: a command that does not come from the hand (the script's, or the hand's own earlier
 * order given again after a script's shot). It takes the hand's path without what belongs to a hand.
 */
base::Null<double> Match::foreignCommand(sim::Command cmd, ForeignCommandOrigin origin, double now) {
  this->now = now;
  const auto v = this->latest;
  if (!v || this->ended) return base::none;
  const auto before = this->origin;
  this->origin = *base::enumFrom<MatchOrigin>(base::str(origin));
  try {
    const double result = [&] {
      const auto est = this->estNow();
      switch (CL_GET(cmd, type)) {
        case sim::CommandTag::move: {
          this->castPred->ownerActed(est);
          const auto n = this->send(cmd);
          if (v->self->alive) this->predictor->issueMove(n, cmd.as<sim::CommandMove>()->x, cmd.as<sim::CommandMove>()->y, est);
          return n;
        }
        case sim::CommandTag::stop: {
          this->castPred->ownerActed(est);
          const auto n = this->send(cmd);
          this->predictor->issueStop(n, est);
          this->attackPred->setOrder(n);
          return n;
        }
        case sim::CommandTag::attackMove: {
          this->castPred->ownerActed(est);
          const auto n = this->send(cmd);
          this->attackPred->setOrder(n);
          if (cmd.as<sim::CommandAttackMove>()->target != base::none && this->lookup(*cmd.as<sim::CommandAttackMove>()->target))
            this->predictor->issueAttack(n, *cmd.as<sim::CommandAttackMove>()->target, est);
          else if (v->self->alive)
            this->predictor->issueMove(n, cmd.as<sim::CommandAttackMove>()->x, cmd.as<sim::CommandAttackMove>()->y, est);
          return n;
        }
        case sim::CommandTag::attack: {
          this->castPred->ownerActed(est);
          const auto n = this->sendAction(ActionKind::attack, cmd);
          // The same order again (scripts repeat it until the shot leaves) keeps the prediction as it is.
          if (this->predictor->mode != PredictorMode::attack || this->predictor->target != cmd.as<sim::CommandAttack>()->target)
            this->predictor->issueAttack(n, cmd.as<sim::CommandAttack>()->target, est);
          this->attackPred->setOrder(n);
          return n;
        }
        case sim::CommandTag::cast:
          return this->foreignCast(cmd.as<sim::CommandCast>(), *v);
        case sim::CommandTag::cancel: {
          this->castPred->ownerActed(est);
          return this->send(cmd);
        }
        default:
          // quote, commit: the shop's commands; nothing to predict.
          return this->send(cmd);
      }
    }();
    this->origin = before;
    return result;
  } catch (...) {
    this->origin = before;
    throw;
  }
}

/** game.ts foreignCast. */
double Match::foreignCast(base::Ref<sim::CommandCast> cmd, base::Ref<sim::PlayerView> v) {
  const auto info = this->ownProgram(v, cmd->program);
  if (!info || info->kind == sim::ProgramKind::passive || !v->self->alive) return this->sendAction(ActionKind::cast, cmd);
  const auto s = v->self;
  const auto stage = this->stageNow(info->id, info)->stage;
  const auto found = cmd->target != base::none ? this->lookup(*cmd->target) : base::none;
  const auto target = cmd->target != base::none && found
                          ? base::Null<base::Ref<AimUnit>>(base::make<AimUnit>(
                                {.id = *cmd->target, .x = found->x, .y = found->y, .radius = found->radius, .team = "", .kind = ""}))
                          : base::none;
  const auto ready = readiness(base::make<AimInput>({
                         .info = *info,
                         .sx = this->predictor->x,
                         .sy = this->predictor->y,
                         .selfId = s->id,
                         .selfRadius = s->radius,
                         .myTeam = base::str(v->team),
                         .cx = cmd->x.orElse(s->x),
                         .cy = cmd->y.orElse(s->y),
                         .hovered = base::none,
                         .charges = this->chargesOf(info->id),
                         .bandwidth = s->bandwidth,
                         .energy = s->energy,
                         .integrity = s->integrity,
                         .credits = s->credits,
                         .disabled = s->disabled,
                         .rooted = s->rooted,
                         .busy = this->busyNow(s),
                         .stage = stage,
                     })) == base::none &&
                     (cmd->target == base::none || target != base::none);
  if (!ready) return this->sendAction(ActionKind::cast, cmd);
  return sendCast(slotOf(info->id), *info, base::make<AimResult>({.cmd = cmd, .reason = base::none, .shapes = {}, .target = target}), stage);
}

/** game.ts sendAction: sends an action, or holds it while an own cast still waits for its window boundary. */
double Match::sendAction(ActionKind kind, sim::Command cmd) {
  const auto est = this->estNow();
  if (this->origin != MatchOrigin::hand || (!this->gate->castOpen(est) && this->heldCast == base::none)) {
    const auto n = this->send(cmd);
    this->gate->note(n, kind, est);
    this->rememberAction(n, cmd);
    return n;
  }
  const auto n = this->link->reserve();
  this->noteOrigin(n, cmd);
  this->rememberAction(n, cmd);
  if (kind == ActionKind::cast) {
    if (this->heldCast) this->castRefused(this->heldCast->n, "Replaced by the next cast");
    this->heldCast = base::make<HeldAction>({.n = n, .cmd = cmd});
  } else {
    this->dropHeldAttack();
    this->heldAttack = base::make<HeldAction>({.n = n, .cmd = cmd});
  }
  return n;
}

void Match::rememberAction(double n, sim::Command cmd) {
  this->actionCmds.set(n, cmd);
  if (this->actionCmds.size() > 64) this->actionCmds.del(*this->actionCmds.keys().begin());
}

/** game.ts flushHeld: the cast once no earlier cast waits, the attack after it. */
void Match::flushHeld() {
  const auto est = this->estNow();
  if (this->heldCast && !this->gate->castOpen(est)) {
    const auto h = this->heldCast;
    this->heldCast = base::none;
    this->link->commandAs(h->n, h->cmd);
    this->gate->note(h->n, ActionKind::cast, est);
  }
  if (this->heldAttack && !this->heldCast && !this->gate->castOpen(est)) {
    const auto h = this->heldAttack;
    this->heldAttack = base::none;
    this->link->commandAs(h->n, h->cmd);
    this->gate->note(h->n, ActionKind::attack, est);
  }
}

/** game.ts dropHeldAttack. */
void Match::dropHeldAttack() {
  const auto h = this->heldAttack;
  if (!h) return;
  this->heldAttack = base::none;
  this->predictor->refused(h->n);
  this->attackPred->refused(h->n, this->now);
}

/** game.ts actionDropped: the core dropped action `n` for a later action in the same window. */
void Match::actionDropped(double n, ActionKind kind) {
  if (kind == ActionKind::cast) {
    this->castRefused(n, "Replaced by a later order in the same moment");
    return;
  }
  const auto cmd = this->actionCmds.get(n);
  if (!cmd.has() || this->attackPred->currentOrder() != n || this->heldAttack) return;
  const auto again = this->link->reserve();
  this->predictor->renumber(n, again);
  this->attackPred->renumber(n, again);
  this->rememberAction(again, *cmd);
  this->heldAttack = base::make<HeldAction>({.n = again, .cmd = *cmd});
}

/** game.ts orderMove. Points inside walls snap to the nearest place the server will route to. */
void Match::orderMove(double x, double y, bool marker, bool internal) {
  const auto v = this->latest;
  if (!v || !v->self->alive) return;
  const auto p = this->nav->reachable(this->predictor->x, this->predictor->y, x, y, this->predictor->radius);
  if (!p) {
    if (marker) {
      this->orderPoint = base::make<MatchOrderPoint>({.x = x, .y = y, .at = this->now, .kind = MatchOrderPointKind::refused});
      this->orderTarget = base::none;
    }
    return;
  }
  // A move of the player's own ends a queued cast; the walk into range of that cast does not.
  if (!internal) {
    this->movementOrdered();
    if (this->guides) this->guides->laneOrdered(v->self);
  }
  const auto n = this->send(base::make<sim::CommandMove>({.x = p->x, .y = p->y}));
  // The walk is the order in force: an attack the core dropped for a cast is not sent again behind it.
  this->attackPred->setOrder(n);
  const bool routed = this->predictor->issueMove(n, p->x, p->y, this->estNow());
  if (!internal && routed && this->guides) this->guides->moveOrdered(n, this->predictor->route());
  if (marker) {
    const auto end = this->marksRouteEnd && routed ? moveEnd(this->predictor->x, this->predictor->y, x, y, this->predictor->route())
                                                   : base::make<MoveEnd>({.x = p->x, .y = p->y, .refused = false});
    this->orderPoint = base::make<MatchOrderPoint>(
        {.x = end->x, .y = end->y, .at = this->now, .kind = end->refused ? MatchOrderPointKind::refused : MatchOrderPointKind::move});
    this->orderTarget = base::none;
  }
}

/** game.ts orderAttack. */
void Match::orderAttack(base::Ref<Pickable> target, bool allowOwn) {
  const auto v = this->latest;
  if (!v || !v->self->alive) return;
  this->orderStamp++;
  this->cancelQueuedCast(base::none);
  this->castPred->ownerActed(this->estNow());
  const auto n = this->sendAction(ActionKind::attack, allowOwn ? base::make<sim::CommandAttack>({.target = target->id, .allowOwn = true})
                                                               : base::make<sim::CommandAttack>({.target = target->id, .keep = true}));
  this->predictor->issueAttack(n, target->id, this->estNow());
  this->attackPred->setOrder(n);
  this->orderPoint = base::none;
  this->orderTarget = base::make<MatchOrderTarget>({.id = target->id, .at = this->now});
}

/** game.ts movementOrdered: a held attack and a queued cast are no longer wanted; a channel ends. */
void Match::movementOrdered() {
  this->orderStamp++;
  this->dropHeldAttack();
  this->cancelQueuedCast(base::none);
  this->castPred->ownerActed(this->estNow());
}

/** game.ts escaped: an own cast that takes the Operative away ends every order given before it. */
void Match::escaped(double n) {
  this->dropHeldAttack();
  this->attackPred->setOrder(n);
  this->predictor->endOrder();
  this->orders->ordered(n, this->estNow());
  if (this->origin == MatchOrigin::hand && this->scripts) this->scripts->escaped();
}

/** game.ts orderStop. */
void Match::orderStop() {
  this->movementOrdered();
  const auto n = send(base::make<sim::CommandStop>({}));
  this->predictor->issueStop(n, this->estNow());
  this->attackPred->setOrder(n);
}

/** game.ts pickableOf, pickableOfStructure: the unit or structure an intent names, as it may be ordered at. */
base::Null<base::Ref<Pickable>> Match::pickable(double id) {
  const auto v = this->latest;
  if (!v) return base::none;
  const auto state = statesNow.get(id);
  const auto e =
      state ? base::Opt<base::Ref<sim::EntityView>>(state->e) : v->entities.find([&](base::Ref<sim::EntityView> x) { return x->id == id; });
  if (e) {
    if (e->kind == sim::EntityViewKind::projectile || e->kind == sim::EntityViewKind::pickup || e->inert || this->hidden.has(e->id))
      return base::none;
    const auto pos = this->lastPos.get(e->id);
    return base::make<Pickable>({
        .id = e->id,
        .x = pos ? pos->x : e->x,
        .y = pos ? pos->y : e->y,
        // A Sensor is small and hovers: it is clicked on its disc, a little more generously than its body.
        .radius = e->kind == sim::EntityViewKind::sensor ? base::max(e->radius, 0.55) : e->radius,
        .team = e->team,
        .kind = base::str(e->kind),
        .attackable = !e->inert && (base::str(e->team) != base::str(v->team) || e->kind == sim::EntityViewKind::drone),
    });
  }
  const auto s = v->structures.find([&](base::Ref<sim::StructureView> x) { return x->id == id; });
  if (s) return this->pickableOfStructure(*s);
  return base::none;
}

base::Ref<Pickable> Match::pickableOfStructure(base::Ref<sim::StructureView> s) {
  return base::make<Pickable>({.id = s->id,
                               .x = s->x,
                               .y = s->y,
                               .radius = s->radius,
                               .team = *base::enumFrom<sim::ViewTeam>(base::str(s->team)),
                               .kind = "structure",
                               .attackable = s->status == sim::StructureViewStatus::up && s->vulnerable});
}

/** game.ts orderAttackMove: the core walks to the point and takes the targets; the client only sends the command. */
void Match::orderAttackMove(double x, double y, base::Null<base::Ref<Pickable>> target) {
  const auto v = this->latest;
  if (!v || !v->self->alive) return;
  const auto reachable = this->nav->reachable(this->predictor->x, this->predictor->y, x, y, this->predictor->radius);
  const auto p = reachable ? *reachable : base::make<ReachableResult>({.x = x, .y = y});
  const auto cmd = target ? base::make<sim::CommandAttackMove>({.x = p->x, .y = p->y, .target = target->id})
                          : base::make<sim::CommandAttackMove>({.x = p->x, .y = p->y});
  this->movementOrdered();
  const auto n = this->send(cmd);
  this->attackPred->setOrder(n);
  if (target)
    this->predictor->issueAttack(n, target->id, this->estNow());
  else
    this->predictor->issueMove(n, p->x, p->y, this->estNow());
  this->orderPoint = base::make<MatchOrderPoint>({.x = p->x, .y = p->y, .at = this->now, .kind = MatchOrderPointKind::attackMove});
  this->orderTarget = target ? base::Null<base::Ref<MatchOrderTarget>>(base::make<MatchOrderTarget>({.id = target->id, .at = this->now}))
                             : base::Null<base::Ref<MatchOrderTarget>>(base::none);
}

// -------------------------------------------------------------------------------------------------------------
// Casting (quick cast at the pointer)

base::Null<base::Ref<ProgramInfo>> Match::programInSlot(double slot) {
  const auto v = this->latest;
  const auto id = this->slots.get(slot).orElse(base::none);
  if (!v || !id.has() || id->empty()) return base::none;
  return this->ownProgram(*v, *id);
}

base::Null<base::Ref<ProgramInfo>> Match::ownProgram(base::Ref<sim::PlayerView> view, std::string id) {
  const auto state = view->self->programs.find([&](base::Ref<sim::ProgramStateView> p) { return p->id == id; });
  const auto borrowed = state ? state->borrowed.orElse(base::none) : base::none;
  return borrowed ? this->book->info(base::toJson(*borrowed)) : this->book->held(view->self->build->programs, id);
}

/** Charges the bar and the checks count with: the server's, minus casts it has not answered yet. */
double Match::chargesOf(std::string id) {
  const auto v = this->latest;
  const auto st = v ? v->self->programs.find([&](base::Ref<sim::ProgramStateView> p) { return p->id == id; }) : base::none;
  if (!st) return 0;
  const auto s = this->spent.get(id);
  return base::max(0, st->charges - (s && s->until > this->now ? s->charges : 0));
}

/** Busy while the own wind-up or channel runs, in the prediction and on the server. */
bool Match::busyNow(base::Ref<sim::SelfView> s) {
  return (s->casting != base::none && s->casting->kind == sim::CastingViewKind::windup) ||
         this->estNow() < base::max(this->castPred->busyUntil(), this->castPred->serverBusyUntil());
}

/** game.ts aimInput. */
base::Null<base::Ref<AimInput>> Match::aimInput(base::Ref<ProgramInfo> info) {
  const auto v = this->latest;
  const auto g = this->pointer && this->pointer->onMap ? this->pointer : base::none;
  if (!v || !g) return base::none;
  const auto s = v->self;
  const auto h = this->hovered;
  return base::make<AimInput>({
      .info = info,
      .sx = this->predictor->visualX(),
      .sy = this->predictor->visualY(),
      .selfId = s->id,
      .selfRadius = s->radius,
      .myTeam = base::str(v->team),
      .cx = g->x,
      .cy = g->y,
      .hovered = h ? base::Null<base::Ref<AimUnit>>(
                         base::make<AimUnit>({.id = h->id, .x = h->x, .y = h->y, .radius = h->radius, .team = base::str(h->team), .kind = h->kind}))
                   : base::none,
      .charges = this->chargesOf(info->id),
      .bandwidth = s->bandwidth,
      .energy = s->energy,
      .integrity = s->integrity,
      .credits = s->credits,
      .disabled = s->disabled,
      .rooted = s->rooted,
      .busy = this->busyNow(s),
      .stage = this->stageNow(info->id, info)->stage,
  });
}

/** game.ts beginAim: a Program key went down. */
void Match::beginAim(double slot, std::string keyLabel, std::string shopLabel) {
  const auto v = this->latest;
  if (!v) return;
  const auto info = this->programInSlot(slot);
  if (!info) {
    this->toast(emptySlotMessage(keyLabel, v->self->canShop, shopLabel));
    return;
  }
  if (!v->self->alive) {
    this->toast("Offline");
    return;
  }
  if (info->kind == sim::ProgramKind::passive) {
    toast(base::cat(info->name, " is passive: always on"));
    return;
  }
  this->aMode = false;
  this->aiming = base::make<MatchAiming>({.slot = slot, .info = *info});
  if (chargesOf((*info)->id) == 0) showChargeWait((*info)->id);
}

void Match::cancelAim() {
  this->aiming = base::none;
}

/** game.ts releaseAim: the key came up or the left button confirmed. */
void Match::releaseAim() {
  const auto a = this->aiming;
  if (!a) return;
  this->refreshHover();
  this->cancelAim();
  this->castNow(a->slot, a->info);
}

/** game.ts castNow. */
void Match::castNow(double slot, base::Ref<ProgramInfo> info) {
  const auto input = this->aimInput(info);
  if (!input) return;
  this->orderStamp++;
  const auto r = aimCast(*input);
  if (!r->cmd) {
    // A targeted Program out of reach: walk into range and cast there (queued cast), instead of refusing.
    if (r->reason == "outOfRange" && r->target) {
      this->queueCast(slot, info, *r->target);
      return;
    }
    if (r->reason != "noCharge" || !showChargeWait(info->id)) toast(CAST_REASON_TEXT().get(r->reason.orElse("")).orElse("Cannot cast now"));
    return;
  }
  this->cancelQueuedCast(base::none);
  this->sendCast(slot, info, r, input->stage.orElse(0));
}

/** game.ts sendCast: sends a cast the aim allows and predicts it. */
double Match::sendCast(double slot, base::Ref<ProgramInfo> info, base::Ref<AimResult> r, double stage) {
  const auto cmd = r->cmd;
  if (!cmd) return -1;
  const auto est = this->estNow();
  const auto n = this->sendAction(ActionKind::cast, *cmd);
  const auto now = this->now;
  this->sentCasts.push(base::make<SentCast>({.n = n, .slot = slot, .program = info->id, .at = now, .seq = base::none, .seen = false}));
  if (this->sentCasts.length() > 30) this->sentCasts.shift();
  if (info->maxCharges > 0 && stage == 0) {
    const auto s = this->spent.get(info->id);
    // Shown as spent until the server's charges have caught up (two windows and a margin).
    this->spent.set(info->id, base::make<MatchSpent>({.charges = (s && s->until > now ? s->charges : 0) + 1,
                                                      .until = now + ((this->match->windowTicks * 2 + 8) * 1000) / this->match->tickRate}));
  }
  // The prediction: the wind-up starts now at the drawn Operative, and what the core will create follows.
  const auto target = r->target && cmd->target != base::none
                          ? base::Null<base::Ref<CastAimInfoTarget>>(base::make<CastAimInfoTarget>(
                                {.id = r->target->id, .x = r->target->x, .y = r->target->y, .radius = r->target->radius}))
                          : base::none;
  const auto candidate = info->stages.get(stage);
  const auto st = candidate ? *candidate : info->stages[0];
  if (CL_GET(st->shape, kind) == CastShapeTag::move) escaped(n);
  // A cast shows the figure from its wind-up on; the Uplink gives nothing away (spec v3 section 7, concealment).
  if (!info->recall) this->conceal->acted(est, this->revealTicks, this->ticks(info->castSeconds));
  const auto ax = target ? target->x : (cmd->x.has() ? *cmd->x : this->predictor->visualX() + this->predictor->facingX);
  const auto ay = target ? target->y : (cmd->y.has() ? *cmd->y : this->predictor->visualY() + this->predictor->facingY);
  this->castPred->begin(n, info, stage,
                        base::make<CastAimInfo>({.sx = this->predictor->x,
                                                 .sy = this->predictor->y,
                                                 .ax = cmd->x.orElse(this->predictor->x),
                                                 .ay = cmd->y.orElse(this->predictor->y),
                                                 .target = target,
                                                 .team = base::str(this->match->team)}),
                        est);
  this->beats.push(base::make<MatchBeatCastStart>({.at = est,
                                                   .n = n,
                                                   .slot = slot,
                                                   .info = info,
                                                   .stage = stage,
                                                   .target = target ? base::Null<double>(target->id) : base::none,
                                                   .fromX = this->predictor->visualX(),
                                                   .fromY = this->predictor->visualY(),
                                                   .toX = ax,
                                                   .toY = ay,
                                                   .releaseAt = est + this->ticks(info->castSeconds)}));
  this->noteStageCast(info, stage, est);
  this->castAt.set(slot, now);
  if (cmd->x != base::none && cmd->y != base::none) this->predictor->face(target ? target->x : *cmd->x, target ? target->y : *cmd->y);
  return n;
}

/** game.ts uplink: the Uplink key casts at once, like a release. */
void Match::uplink() {
  const auto v = this->latest;
  if (!v || this->ended) return;
  const auto c = uplinkChoice(this->book, *v);
  if (const auto missing = c.tryAs<UplinkChoiceNone>()) {
    this->toast(missing->text);
    return;
  }
  if (!v->self->alive) {
    this->toast("Offline");
    return;
  }
  if (this->aiming) this->cancelAim();
  const auto held = c.as<UplinkChoiceHeld>();
  this->castNow(held->innate ? UPLINK_SLOT : this->slotOf(held->info->id), held->info);
}

/** game.ts slotLock: why a slot cannot be cast right now. */
base::Null<std::string> Match::slotLock(std::string id, base::Ref<ProgramInfo> info, base::Ref<sim::PlayerView> v, double stage) {
  const auto aimed = aimInput(info);
  const auto input = aimed ? *aimed
                           : base::make<AimInput>({
                                 .info = info,
                                 .sx = v->self->x,
                                 .sy = v->self->y,
                                 .selfId = v->self->id,
                                 .selfRadius = v->self->radius,
                                 .myTeam = base::str(v->team),
                                 .cx = v->self->x,
                                 .cy = v->self->y,
                                 .hovered = base::none,
                                 .charges = this->chargesOf(id),
                                 .bandwidth = v->self->bandwidth,
                                 .energy = v->self->energy,
                                 .integrity = v->self->integrity,
                                 .credits = v->self->credits,
                                 .disabled = v->self->disabled,
                                 .rooted = v->self->rooted,
                                 .busy = false,
                                 .stage = stage,
                             });
  const auto r = readiness(input);
  if (r == "noCharge" || r == "noBandwidth" || r == "noEnergy" || r == "noIntegrity" || r == "noCredits" || r == "disabled" || r == "busy") return r;
  if (r == "rooted") return "disabled";
  // Out of range: a targeted Program while a unit under the pointer is beyond its reach (a cast now walks there first).
  const auto h = this->hovered;
  const auto st = info->stages[base::min(stage, info->stages.length() - 1)];
  if ((st->aim == StageInfoAim::enemy || st->aim == StageInfoAim::ally) && h &&
      (st->aim == StageInfoAim::enemy) == (base::str(h->team) != base::str(v->team))) {
    const auto reach = st->castRange + h->radius;
    if (base::inexact::hypot(h->x - this->predictor->x, h->y - this->predictor->y) > reach) return "outOfRange";
  }
  return base::none;
}

// -------------------------------------------------------------------------------------------------------------
// Intents (game.ts pointerDown, attackMoveClick, action)

/** The pointer on the ground and what is under it. */
void Match::setPointer(double x, double y, base::Null<double> hovered, bool onMap) {
  this->pointer = base::make<MatchPointer>({.x = x, .y = y, .hovered = hovered, .onMap = onMap});
  this->refreshHover();
}

/** game.ts pick, as far as the client decides it: the drawing side names the unit, the client says whether it counts. */
void Match::refreshHover() {
  const auto v = this->latest;
  const auto p = this->pointer;
  this->hovered = base::none;
  if (!v || !p || !p->onMap || p->hovered == base::none || !v->self->alive) return;
  const auto h = this->pickable(*p->hovered);
  if (!h) return;
  if (h->kind == "structure") {
    if (base::str(h->team) != base::str(v->team) &&
        v->structures.some([&](base::Ref<sim::StructureView> s) { return s->id == h->id && s->status == sim::StructureViewStatus::up; }))
      this->hovered = h;
    return;
  }
  // Own units count only for a deny (attack-move on an own Drone) and while an ally-targeted Program is aimed.
  const auto allyAim = this->aiming != base::none && this->aiming->info->aim == ProgramInfoAim::ally;
  if (base::str(h->team) == base::str(v->team) && !(this->aMode && h->kind == "drone") && !allyAim) return;
  this->hovered = h;
}

bool Match::open() {
  return this->live && !this->ended;
}

/** Right click on the ground; `held` while the button stays down. */
void Match::moveTo(double x, double y, bool held, double now) {
  this->now = now;
  if (!this->open()) return;
  if (this->aiming) {
    // While a Program is aimed the right button cancels, and does nothing else.
    if (!held) this->cancelAim();
    return;
  }
  if (held) {
    const auto d = this->heldMove;
    if (!d || now - d->at < HELD_MOVE_MS || base::inexact::hypot(x - d->lastX, y - d->lastY) <= HELD_MOVE_DISTANCE) return;
    this->heldMove = base::make<MatchHeldMove>({.lastX = x, .lastY = y, .at = now});
    this->orderMove(x, y, false);
    return;
  }
  if (this->shiftHeld && this->settings->attackMoveClick) {
    this->heldMove = base::none;
    this->attackMoveClick(x, y, base::none);
    return;
  }
  this->aMode = false;
  this->orderMove(x, y, true);
  this->heldMove = base::make<MatchHeldMove>({.lastX = x, .lastY = y, .at = now});
}

/** Right click on a unit or structure. */
void Match::attackUnit(double target, double now, base::Null<base::Ref<Point>> at) {
  this->now = now;
  if (!this->open()) return;
  if (this->aiming) {
    this->cancelAim();
    return;
  }
  const auto h = this->pickable(target);
  const base::Null<base::Ref<Point>> p = at        ? at
                                         : pointer ? base::Null<base::Ref<Point>>(base::make<Point>({.x = pointer->x, .y = pointer->y}))
                                         : h       ? base::Null<base::Ref<Point>>(base::make<Point>({.x = h->x, .y = h->y}))
                                                   : base::none;
  if (!p) return;
  if (this->shiftHeld && this->settings->attackMoveClick) {
    this->heldMove = base::none;
    this->attackMoveClick(p->x, p->y, h);
    return;
  }
  this->aMode = false;
  this->heldMove = base::none;
  if (h && base::str(h->team) != base::str(this->match->team) && h->attackable) {
    this->orderAttack(*h, false);
  } else if (h && h->kind == "structure") {
    // A shielded structure cannot be attacked yet: walk up to it and say why.
    this->orderMove(p->x, p->y, true);
    this->toast("Target is invulnerable");
  } else {
    this->orderMove(p->x, p->y, true);
  }
}

/** The attack-move confirmed on the ground or on a unit. */
void Match::attackMoveTo(double x, double y, base::Null<double> target, double now) {
  this->now = now;
  if (!this->open()) return;
  this->attackMoveClick(x, y, target == base::none ? base::none : this->pickable(*target));
}

/** game.ts attackMoveClick: onto an enemy it attacks that enemy first, onto an own Drone it denies. */
void Match::attackMoveClick(double x, double y, base::Null<base::Ref<Pickable>> h) {
  this->aMode = false;
  if (h && base::str(h->team) == base::str(this->match->team) && h->kind == "drone") {
    // Deny: an explicit attack with allowOwn; the attack-move itself never takes an own Drone.
    this->orderAttack(*h, true);
  } else if (h && base::str(h->team) != base::str(this->match->team) && h->attackable) {
    this->orderAttackMove(x, y, h);
  } else {
    this->orderAttackMove(x, y, base::none);
  }
}

void Match::stop(double now) {
  this->now = now;
  if (!this->open()) return;
  this->aMode = false;
  this->heldMove = base::none;
  this->orderStop();
}

void Match::attackMoveMode(bool on) {
  if (this->open()) this->aMode = on;
}

void Match::programDown(double slot, std::string keyLabel, std::string shopLabel, double now) {
  this->now = now;
  if (!this->open()) return;
  if (slot == UPLINK_SLOT)
    this->uplink();
  else
    this->beginAim(slot, keyLabel, shopLabel);
}

void Match::programUp(double slot, double now) {
  this->now = now;
  if (this->aiming && this->aiming->slot == slot) this->releaseAim();
}

/** Right click or Escape while aiming, Escape with a queued cast or in attack-move mode. Returns whether it did something. */
bool Match::cancel(double now) {
  this->now = now;
  if (this->aiming)
    this->cancelAim();
  else if (this->castQueue->current)
    this->cancelQueuedCast(base::none);
  else if (this->aMode)
    this->aMode = false;
  else
    return false;
  return true;
}

void Match::uplinkKey(double now) {
  this->now = now;
  if (this->open()) this->uplink();
}

void Match::minimapMove(double x, double y, double now) {
  this->now = now;
  if (this->open()) this->orderMove(x, y, true);
}

// -------------------------------------------------------------------------------------------------------------
// Recast stages

double Match::ticks(double seconds) {
  return seconds <= 0 ? 0 : base::max(1, base::round(seconds * this->match->tickRate));
}

/** game.ts stageNow: the recast stage a Program is at as the client counts it now. */
base::Ref<StageNowResult> Match::stageNow(std::string id, base::Null<base::Ref<ProgramInfo>> info) {
  const auto none = base::make<StageNowResult>({.stage = 0, .of = info ? info->stages.length() : 1, .left = 0, .total = 0});
  if (!info || info->stages.length() < 2) return none;
  const auto est = this->estNow();
  const auto total = this->ticks(info->recastWindow);
  const auto pred = this->predictedStage.get(id);
  if (pred && est < pred->validUntil)
    return pred->stage > 0 ? base::make<StageNowResult>(
                                 {.stage = pred->stage, .of = info->stages.length(), .left = base::max(0, pred->windowEnd - est), .total = total})
                           : none;
  const auto v = this->latest;
  const auto st = v ? v->self->programs.find([&](base::Ref<sim::ProgramStateView> p) { return p->id == id; }) : base::none;
  if (!v || !st || st->stage == 0) return none;
  const auto left = st->stageTicksLeft - (est - v->tick);
  // A cast now reaches the core about one window later: a stage about to close counts as closed.
  if (left <= this->match->windowTicks / 2) return none;
  return base::make<StageNowResult>({.stage = st->stage, .of = info->stages.length(), .left = left, .total = total});
}

/** game.ts noteStageCast. */
void Match::noteStageCast(base::Ref<ProgramInfo> info, double stage, double est) {
  if (info->stages.length() < 2) return;
  const auto windup = this->ticks(info->castSeconds);
  const auto next = stage + 1 < info->stages.length() ? stage + 1 : 0;
  this->predictedStage.set(info->id, base::make<MatchPredictedStage>({
                                         .stage = next,
                                         .until = est + windup + this->ticks(info->recastWindow),
                                         .windowEnd = est + windup + this->ticks(info->recastWindow),
                                         .total = this->ticks(info->recastWindow),
                                         .validUntil = est + windup + 2 * this->match->windowTicks + 9,
                                     }));
}

// -------------------------------------------------------------------------------------------------------------
// Queued cast: a targeted Program out of range walks into range first

/** game.ts queueCast. */
void Match::queueCast(double slot, base::Ref<ProgramInfo> info, base::Ref<AimUnit> target) {
  this->dropHeldAttack();
  this->castPred->ownerActed(this->estNow());
  this->castQueue->queue(slot, info, target->id, this->orderStamp);
  this->updateQueuedCast(this->estNow());
}

void Match::cancelQueuedCast(base::Null<std::string> reason) {
  if (!this->castQueue->current) return;
  this->castQueue->cancel();
  if (reason.has() && !reason->empty()) this->toast(*reason);
}

/** game.ts updateQueuedCast: every frame, walk on towards the unit, cast once in range, or give up. */
void Match::updateQueuedCast(double est) {
  const auto q = this->castQueue->current;
  const auto v = this->latest;
  if (!q || !v) return;
  const auto unit = v->entities.find([&](base::Ref<sim::EntityView> x) { return x->id == q->target; });
  const auto tower = unit ? base::none : v->structures.find([&](base::Ref<sim::StructureView> x) {
    return x->id == q->target && x->status == sim::StructureViewStatus::up && x->visible;
  });
  const auto pos = this->lastPos.get(q->target);
  const auto seen = (unit != base::none || tower != base::none) && !this->hidden.has(q->target) && pos != base::none;
  const auto kind = unit ? base::str(unit->kind) : "structure";
  const auto team = unit ? base::str(unit->team) : (tower ? base::str(tower->team) : "N");
  const auto radius = unit ? unit->radius : (tower ? tower->radius : 0.5);
  const auto s = this->statesNow.get(q->target);
  const auto stage = this->stageNow(q->info->id, q->info)->stage;
  const auto input = this->aimInput(q->info);
  if (!input) return;
  const auto probe = [&](double tx, double ty) {
    const auto copy = base::make<AimInput>(**input);
    copy->stage = stage;
    copy->cx = tx;
    copy->cy = ty;
    copy->hovered = base::make<AimUnit>({.id = q->target, .x = tx, .y = ty, .radius = radius, .team = team, .kind = kind});
    return aimCast(copy);
  };
  const auto step = this->castQueue->step(base::make<QueueView>({
      .est = est,
      .alive = v->self->alive,
      .sx = this->predictor->x,
      .sy = this->predictor->y,
      .target =
          seen && pos
              ? base::Null<base::Ref<QueueViewTarget>>(base::make<QueueViewTarget>(
                    {.x = pos->x, .y = pos->y, .radius = radius, .dx = s ? s->dx : 0, .dy = s ? s->dy : 0, .moveSpeed = unit ? unit->moveSpeed : 0}))
              : base::none,
      .died = this->deadUnits.has(q->target),
      .castRange = q->info->stages[base::min(stage, q->info->stages.length() - 1)]->castRange,
      // The unit is drawn 1.5 windows in the past, and a cast applies about one window from now.
      .aheadTicks = this->timeline->delay + this->match->windowTicks,
      .tickRate = this->match->tickRate,
      .check = [&](double tx, double ty) { return probe(tx, ty)->reason; },
  }));
  if (const auto cancel = step.tryAs<QueueStepCancel>()) {
    if (cancel->reason.has() && !cancel->reason->empty()) toast(*cancel->reason);
  } else if (const auto move = step.tryAs<QueueStepMove>()) {
    this->orderMove(move->x, move->y, false, true);
  } else if (const auto cast = step.tryAs<QueueStepCast>()) {
    const auto r = probe(cast->x, cast->y);
    if (!r->cmd) return;
    // Stop where it casts (the walk was the client's), and cast.
    const auto stop = this->send(base::make<sim::CommandStop>({}));
    this->predictor->issueStop(stop, est);
    this->sendCast(cast->queued->slot, cast->queued->info, r, stage);
    const auto c = sentCasts.get(sentCasts.length() - 1);
    if (c) c->queued = cast->queued;
  }
}

// -------------------------------------------------------------------------------------------------------------
// Frame

/** The Program a seat holds under an id: from its public build, or the innate Uplink every seat holds. */
base::Null<base::Ref<ProgramInfo>> Match::infoOf(double seat, base::Null<std::string> program) {
  if (program == base::none || seat < 0) return base::none;
  const auto player = latest ? latest->players.get(seat) : base::none;
  return book->held(player ? base::Opt<base::Array<base::Ref<sim::ProgramDef>>>(player->build->programs) : base::none, program);
}

double Match::seatOf(base::Null<double> id) {
  if (id == base::none) return -1;
  const auto e = latest ? latest->entities.find([&](base::Ref<sim::EntityView> x) { return x->id == *id; }) : base::none;
  return e ? e->seat : -1;
}

bool Match::isOperative(double id) {
  if (latest && id == latest->self->id) return true;
  const auto state = statesNow.get(id);
  const auto e = state    ? base::Opt<base::Ref<sim::EntityView>>(state->e)
                 : latest ? latest->entities.find([&](base::Ref<sim::EntityView> x) { return x->id == id; })
                          : base::none;
  return !e ? latest && latest->players.some([&](base::Ref<sim::PlayerInfo> player) { return player->entityId == id; })
            : e->kind == sim::EntityViewKind::operative;
}

void Match::setLastPos(double id, double x, double y, double radius, sim::ViewTeam team, std::string kind, std::string subtype, double maxIntegrity) {
  const auto existing = this->lastPos.get(id);
  if (existing) {
    existing->x = x;
    existing->y = y;
    existing->radius = radius;
    existing->team = team;
    existing->kind = kind;
    existing->subtype = subtype;
    existing->maxIntegrity = maxIntegrity;
  } else {
    this->lastPos.set(
        id, base::make<DrawnBody>({.x = x, .y = y, .radius = radius, .team = team, .kind = kind, .subtype = subtype, .maxIntegrity = maxIntegrity}));
  }
}

/** game.ts processEvents: the view events whose time the picture has reached become beats, in order. */
void Match::processEvents(double renderTick, double selfId) {
  double i = 0;
  while (i < this->queue.length() && this->queue[i]->tick <= renderTick) {
    const auto item = queue[i];
    const auto ev = item->ev;
    const double tick = item->tick;
    const auto predicted = item->predicted;
    const auto predictedCast = item->predictedCast;
    i++;
    // After a pause without frames old events are dropped instead of replayed in one burst; deaths still hide
    // their units.
    if (CL_GET(ev, tick) < renderTick - 30) {
      if (const auto death = ev.tryAs<sim::ViewEventDeath>()) hidden.add(death->entity);
      continue;
    }
    double shown = 0;
    switch (CL_GET(ev, type)) {
      case sim::ViewEventTag::castEnded: {
        const auto e = ev.as<sim::ViewEventCastEnded>();
        this->castPred->castEnded(e->program, this->timeline->now(this->now), this->now);
        if (e->reason != "rebuilt") toast(base::cat(e->program, ": ", e->reason == "targetGone" ? "target gone" : e->reason));
        break;
      }
      case sim::ViewEventTag::damage: {
        const auto e = ev.as<sim::ViewEventDamage>();
        if (!this->lastPos.has(e->target)) continue;
        if (e->attacker == selfId && e->program.has() && e->program->has() && !(*e->program)->empty())
          this->castPred->contact(**e->program, e->target);
        shown = e->amount;
        if (e->target == selfId) {
          const auto bracket = this->timeline->at(e->tick - 0.01);
          if (bracket && bracket->b) {
            const auto a = bracket->a;
            const auto b = bracket->b;
            const auto hp = [&](double t) {
              return contactIntegrity(a->self->integrity, b->self->integrity, selfId, b->events, t);
            };
            shown = meterLoss(hp(e->tick - 1), hp(e->tick), e->amount);
          }
        }
        break;
      }
      case sim::ViewEventTag::death: {
        const auto e = ev.as<sim::ViewEventDeath>();
        this->hidden.add(e->entity);
        break;
      }
      case sim::ViewEventTag::pickup: {
        const auto e = ev.as<sim::ViewEventPickup>();
        if (!e->implemented)
          toast(base::cat(e->buff, " picked up (no effect yet)"));
        else if (e->entity == selfId && e->ticks.has())
          toast(base::cat(e->buff, " for ", base::round(*e->ticks / match->tickRate), " s"));
        break;
      }
      default:
        break;
    }
    this->beats.push(base::make<MatchBeatEvent>(
        {.at = tick, .ev = ev, .predicted = predicted == true || predictedCast == true, .shown = shown, .creditAt = item->creditAt}));
  }
  if (i > 0) this->queue.splice(0, i);
}

/**
 * game.ts frame: one drawn frame. `now` is the client's clock in milliseconds, `dtMs` the time since the frame
 * before. Returns null until the first view has arrived.
 */
base::Null<base::Ref<MatchFrame>> Match::step(double now, double dtMs) {
  this->now = now;
  if (!this->live && now >= this->goAt) {
    // game.ts goLive: the clock runs, and the script gets the view it has waited for.
    this->live = true;
    const auto held = this->heldView;
    this->heldView = base::none;
    if (held && this->scripts) this->scripts->window(*held);
  }
  const auto view = this->latest;
  if (!view) return base::none;
  const auto seconds = dtMs / 1000;
  const auto est = this->timeline->now(now);
  const auto renderTick = est - this->timeline->delay;
  this->renderTick = renderTick;
  if (!view->self->alive) this->conceal->reset();
  const auto ownConcealed = view->self->alive && this->conceal->hidden(view->self->hidden, est);
  // The own wind-up or channel holds the Operative (no walking, no attacks) in the prediction as in the core.
  const auto busy = this->castPred->busyUntil();
  this->predictor->holdUntil = busy;
  this->attackPred->holdUntil = busy;
  this->predictor->swing = this->attackPred->swing;
  this->flushHeld();
  this->updateQueuedCast(est);
  this->predictor->update(est, dtMs, this->lookup);
  const auto ip = this->timeline->at(renderTick);
  const auto sample = ip ? (ip->f > 0.5 && ip->b ? *ip->b : ip->a) : *view;
  const base::Array<base::Ref<sim::PlayerView>> observed;
  this->contactViews->advance(renderTick, now, [&](base::Ref<sim::PlayerView> v) { observed.push(v); });
  const auto presented = this->contactViews->current.orElse(sample);
  const auto timelineHp = ip && ip->b ? contactIntegrity(ip->a->self->integrity, ip->b->self->integrity, view->self->id, ip->b->events, renderTick)
                                      : (ip ? ip->a->self->integrity : presented->self->integrity);
  const auto shown = sample->structures == presented->structures ? sample : [&] {
    const auto copy = base::make<sim::PlayerView>(*sample);
    copy->structures = presented->structures;
    return copy;
  }();
  const auto states = ip ? interpolate(*ip) : base::Array<base::Ref<EntityState>>{};
  this->statesNow.clear();
  for (const auto& s : states) {
    this->setLastPos(s->e->id, s->x, s->y, s->e->radius, s->e->team, base::str(s->e->kind), s->e->subtype, s->e->maxIntegrity);
    this->statesNow.set(s->e->id, s);
  }
  for (const auto& s : view->structures)
    this->setLastPos(s->id, s->x, s->y, s->radius, *base::enumFrom<sim::ViewTeam>(base::str(s->team)), "structure", s->kind, s->maxIntegrity);
  const auto selfPosition = this->lastPos.get(view->self->id);
  if (selfPosition && view->self->alive) {
    selfPosition->x = this->predictor->visualX();
    selfPosition->y = this->predictor->visualY();
  }
  // dashContact.ts takes the queue and the bodies by their shape; here the same queue items are handed over as what they extend.
  const base::Map<double, base::Ref<Body>> bodies;
  for (const auto& [id, body] : this->lastPos) bodies.set(id, base::make<Body>({.x = body->x, .y = body->y, .radius = body->radius}));
  const base::Array<base::Ref<Due>> due = this->queue.map([](base::Ref<ScheduledEvent> entry) { return base::Ref<Due>(entry); });
  waitForDashContact(due, renderTick, bodies);
  // The function sorts the list it was given when it moved an item: the same (stable) sort puts the queue in that order.
  bool moved = false;
  for (double k = 0; k < due.length(); k++) {
    if (due[k] != base::Ref<Due>(this->queue[k])) moved = true;
  }
  if (moved) this->queue.sort([](base::Ref<ScheduledEvent> x, base::Ref<ScheduledEvent> y) { return x->tick - y->tick; });
  const auto ownHp = base::min(view->self->maxIntegrity, timelineHp + pendingDamage(this->queue.map([](base::Ref<ScheduledEvent> entry) {
                                                           return base::make<PendingDamageQueue>({.tick = entry->tick, .ev = entry->ev});
                                                         }),
                                                                                    view->self->id, renderTick));
  this->processEvents(renderTick, view->self->id);
  // The own Operative is drawn where the prediction says, everything else at render time.
  const base::Array<base::Ref<MatchFrameOthers>> others;
  const base::Set<double> present;
  for (const auto& s : states) {
    present.add(s->e->id);
    if (this->hidden.has(s->e->id)) continue;
    if (s->e->id == view->self->id) continue;
    if (s->e->kind == sim::EntityViewKind::projectile) {
      // An own basic shot that a predicted one stands for is not shown twice.
      if (s->e->subtype == "basic" && s->e->sourceId == view->self->id && this->attackPred->covers(s->e->targetId, s->e->id)) continue;
      // An own Program shot that a predicted one stands for is not shown twice (game.ts:2942).
      if (s->e->subtype != "basic" && s->e->sourceId == view->self->id && this->castPred->covers(s->e->id)) continue;
      const auto flight = this->shotContacts->sample(s, ip ? ip->b : base::none, renderTick);
      if (flight) others.push(base::make<MatchFrameOthers>({.state = *flight, .integrity = flight->e->integrity}));
      continue;
    }
    const auto delayed = pendingDamage(
        this->queue.map([](base::Ref<ScheduledEvent> entry) { return base::make<PendingDamageQueue>({.tick = entry->tick, .ev = entry->ev}); }),
        s->e->id, renderTick);
    others.push(base::make<MatchFrameOthers>(
        {.state = s, .integrity = base::truthy(delayed) ? base::min(s->e->maxIntegrity, s->e->integrity + delayed) : s->e->integrity}));
  }
  for (const auto& id : this->hidden)
    if (!present.has(id)) this->hidden.del(id);
  base::Null<base::Ref<MatchFrameSelf>> self = base::none;
  if (view->self->alive && view->entities.some([&](base::Ref<sim::EntityView> e) { return e->id == view->self->id; })) {
    const auto sx = this->predictor->visualX();
    const auto sy = this->predictor->visualY();
    self = base::make<MatchFrameSelf>(
        {.x = sx, .y = sy, .facingX = this->predictor->facingX, .facingY = this->predictor->facingY, .integrity = ownHp, .concealed = ownConcealed});
    const auto e = *view->entities.find([&](base::Ref<sim::EntityView> x) { return x->id == view->self->id; });
    this->setLastPos(view->self->id, sx, sy, e->radius, *base::enumFrom<sim::ViewTeam>(base::str(view->team)), "operative", e->subtype,
                     view->self->maxIntegrity);
  }
  const auto attackPredState = predictor->attackPrediction();
  const auto attackTargetAt = [&](double id) -> base::Null<base::Ref<Target>> {
    const auto p = this->lastPos.get(id);
    if (!p || this->hidden.has(id)) return base::none;
    if (!this->statesNow.has(id) && !view->structures.some([&](base::Ref<sim::StructureView> st) {
          return st->id == id && st->visible && st->status == sim::StructureViewStatus::up;
        }))
      return base::none;
    const double height = p->radius > 1 ? 2.2 : isOperative(id) ? 1.15 : 0.6;
    const auto known = this->lookup(id);
    if (!known) return base::make<Target>({{.x = p->x, .y = p->y}, p->radius, height});
    return base::make<Target>({{.x = p->x, .y = p->y}, known->radius, height, known->x, known->y, known->drift});
  };
  // The server stops at the deciding view; predicting on would release the own attack for ever.
  const auto fighting = stillFighting(view->self->alive, view->winner.has() ? base::Null<std::string>(base::str(*view->winner)) : base::none);
  const auto swingBefore = this->attackPred->swing;
  const auto fired = this->attackPred->update(now, est, attackPredState, attackTargetAt, fighting, renderTick);
  // An attack that starts and is released in the same frame (the target was in range with the attack ready).
  if (fired && swingBefore == base::none)
    this->beats.push(base::make<MatchBeatAttackWindup>(
        {.at = est, .target = this->attackPred->shots[this->attackPred->shots.length() - 1]->target, .releaseAt = est}));
  if (swingBefore == base::none && this->attackPred->swing != base::none) {
    const auto readyIn = this->attackPred->nextReadySeconds(est, attackPredState, attackTargetAt, view->self->alive);
    this->beats.push(base::make<MatchBeatAttackWindup>(
        {.at = est, .target = *this->attackPred->swing, .releaseAt = est + readyIn.orElse(0) * this->match->tickRate}));
  }
  if (fired) {
    // The predicted shot leaves now: the core keeps the figure visible from the release (concealment).
    this->conceal->acted(est, this->revealTicks);
    const auto shot = this->attackPred->shots[this->attackPred->shots.length() - 1];
    const auto t = attackTargetAt(shot->target);
    const auto melee =
        t != base::none && base::inexact::hypot(t->x - attackPredState->x, t->y - attackPredState->y) - view->self->radius - t->radius <= MELEE_REACH;
    this->beats.push(base::make<MatchBeatAttackRelease>(
        {.at = est, .target = shot->target, .shot = OWN_SHOT_ID + shot->firedTick, .impactAt = shot->estimateHit, .melee = melee}));
  }
  // Hover and the held right button.
  this->refreshHover();
  // The own casts in the present: wind-ups, shots, zones and telegraphs ahead of the server (castPredict.ts).
  const base::Array<base::Ref<DrawnUnit>> drawnUnits;
  for (const auto& o : others) {
    const auto s = o->state;
    if (s->e->kind == sim::EntityViewKind::operative || s->e->kind == sim::EntityViewKind::drone || s->e->kind == sim::EntityViewKind::neutral)
      drawnUnits.push(base::make<DrawnUnit>(
          {.id = s->e->id, .x = s->x, .y = s->y, .radius = s->e->radius, .team = base::str(s->e->team), .kind = base::str(s->e->kind)}));
  }
  for (const auto& s : shown->structures)
    if (s->status == sim::StructureViewStatus::up)
      drawnUnits.push(
          base::make<DrawnUnit>({.id = s->id, .x = s->x, .y = s->y, .radius = s->radius, .team = base::str(s->team), .kind = "structure"}));
  const base::Array<base::Ref<PredictedShape>> predicted;
  this->castPred->draw(
      est, now, self ? base::Null<base::Ref<DrawSelf>>(base::make<DrawSelf>({.x = self->x, .y = self->y, .r = view->self->radius})) : base::none,
      drawnUnits,
      [&](double id) -> base::Null<base::Ref<DrawUnitAtResult>> {
        const auto p = this->lastPos.get(id);
        return p && !this->hidden.has(id)
                   ? base::Null<base::Ref<DrawUnitAtResult>>(base::make<DrawUnitAtResult>({.x = p->x, .y = p->y, .r = p->radius}))
                   : base::none;
      },
      0,
      [&](HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece> piece) {
        std::string program;
        double castSerial = 0;
        double pieceIndex = 0;
        if (piece.has()) {
          for (const auto& c : this->castPred->casts) {
            for (double pi = 0; pi < c->pieces.length(); pi++) {
              const auto& cp = c->pieces[pi];
              bool same = false;
              if (piece->is<ShotPiece>() && cp.is<ShotPiece>())
                same = piece->as<ShotPiece>() == cp.as<ShotPiece>();
              else if (piece->is<HomingPiece>() && cp.is<HomingPiece>())
                same = piece->as<HomingPiece>() == cp.as<HomingPiece>();
              else if (piece->is<ZonePiece>() && cp.is<ZonePiece>())
                same = piece->as<ZonePiece>() == cp.as<ZonePiece>();
              else if (piece->is<AreaPiece>() && cp.is<AreaPiece>())
                same = piece->as<AreaPiece>() == cp.as<AreaPiece>();
              if (same) {
                program = c->program;
                castSerial = c->serial;
                pieceIndex = pi;
                break;
              }
            }
            if (!program.empty()) break;
          }
        }
        predicted.push(base::make<PredictedShape>({.shape = shape.visit([]<class T>(base::Ref<T> part) -> HoloShape { return base::make<T>(*part); }),
                                                   .style = base::make<HoloStyle>(*style),
                                                   .piece = piece,
                                                   .program = program,
                                                   .castSerial = castSerial,
                                                   .pieceIndex = pieceIndex}));
      },
      renderTick);
  base::Null<base::Ref<MatchFrameAim>> aim = base::none;
  if (this->aiming) {
    const auto input = this->aimInput(this->aiming->info);
    if (input) aim = base::make<MatchFrameAim>({.slot = this->aiming->slot, .result = aimCast(*input)});
  }
  base::Null<base::Ref<MatchFrameQueued>> queued = base::none;
  const auto q = this->castQueue->current;
  if (q && view->self->alive) {
    const auto st = q->info->stages[base::min(this->stageNow(q->info->id, q->info)->stage, q->info->stages.length() - 1)];
    queued = base::make<MatchFrameQueued>({.slot = q->slot, .target = q->target, .range = st->castRange});
  }
  this->assignSlots(*view);
  this->fog->ease(seconds);
  const auto beats = this->beats;
  this->beats = {};
  const auto arrived = this->arrived;
  this->arrived = {};
  return base::make<MatchFrame>({.view = *view,
                                 .shown = shown,
                                 .presented = presented,
                                 .observed = observed,
                                 .arrived = arrived,
                                 .ip = ip,
                                 .est = est,
                                 .renderTick = renderTick,
                                 .others = others,
                                 .self = self,
                                 .hovered = this->hovered,
                                 .aim = aim,
                                 .queued = queued,
                                 .predicted = predicted,
                                 .beats = beats,
                                 .slots = this->slots});
}

/** actionbar.ts assign: when the build changed, its Programs take the slots, each keeping the one it has. */
void Match::assignSlots(base::Ref<sim::PlayerView> view) {
  if (this->slotRevision == view->self->revision) return;
  this->slotRevision = view->self->revision;
  const auto active = view->self->build->programs.flatMap([&](base::Ref<sim::ProgramDef> def) {
    if (def->id == this->uplinkId()) return base::Array<std::string>{};
    const auto info = this->book->info(base::toJson(def));
    return info && info->kind != sim::ProgramKind::passive ? base::Array<std::string>{def->id} : base::Array<std::string>{};
  });
  this->slots = client::assignSlots(this->slots, active);
}

/** What an Operative is doing that is a channel, as figures show it (game.ts figureState). */
base::Null<ChannelOfResult> Match::channelOf(base::Ref<sim::PlayerView> view, base::Ref<sim::EntityView> e) {
  const auto look = channelLook(book, view, e);
  return look.has() ? base::Null<ChannelOfResult>(*base::enumFrom<ChannelOfResult>(base::str(*look))) : base::none;
}
}  // namespace cl::client
