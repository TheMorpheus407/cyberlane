// Commands and command windows. Commands are buffered when they arrive and take effect together at the next
// window boundary, ordered by seat and sequence number. That equalises every ping below the window length.
#include "sim/systems/commands.h"
#include "sim/context.h"
#include "sim/programs/casting.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"
#include "sim/systems/movement.h"
#include "sim/systems/orders.h"
#include "sim/systems/targeting.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static bool isFiniteNumber(base::Json v);
static double slotOf(Command cmd);
static void reject(base::Ref<World> world, base::Ref<CommandEnvelope> env, std::string reason);
static void emitQuote(base::Ref<World> world, base::Ref<CommandEnvelope> env, base::Ref<Quote> q);
static void applyOne(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<CommandEnvelope> env);
static void applyAttackMove(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<CommandEnvelope> env, base::Ref<Entity> e,
                            base::Ref<CommandAttackMove> cmd);

/** Commands a seat may have waiting in one window; more are dropped. */
constexpr double MAX_BUFFERED_PER_SEAT = 16;

double currentWindow(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  return base::floor(world->tick / ctx->windowTicks);
}

static bool isFiniteNumber(base::Json v) {
  return v.isNumber() && v.asNumber() == v.asNumber() && v.asNumber() != base::Infinity && v.asNumber() != -base::Infinity;
}

/** Structural check of untrusted input. Rule checks happen when the command is applied. */
bool isWellFormed(base::Json cmd) {
  if (!cmd.isObject()) return false;
  const auto c = cmd;
  const auto type = c["type"];
  if (type == "move") {
    return isFiniteNumber(c["x"]) && isFiniteNumber(c["y"]);
  }
  if (type == "stop") return true;
  if (type == "attack") {
    return isFiniteNumber(c["target"]) && (c["allowOwn"].isUndefined() || c["allowOwn"].isBool()) && (c["keep"].isUndefined() || c["keep"].isBool());
  }
  if (type == "attackMove") {
    return isFiniteNumber(c["x"]) && isFiniteNumber(c["y"]) && (c["target"].isUndefined() || isFiniteNumber(c["target"]));
  }
  if (type == "cast") {
    return c["program"].isString() && base::length(c["program"].asString()) <= 32 && (c["target"].isUndefined() || isFiniteNumber(c["target"])) &&
           ((c["x"].isUndefined() && c["y"].isUndefined()) || (isFiniteNumber(c["x"]) && isFiniteNumber(c["y"])));
  }
  if (type == "cancel") return true;
  if (type == "quote") return c["build"].typeOf() == "object" && !c["build"].isNull();
  if (type == "commit") {
    if (c["build"].typeOf() != "object" || c["build"].isNull()) return false;
    if (c["quote"].isUndefined()) return true;
    const auto q = c["quote"];
    return q.isObject() && isFiniteNumber(q["revision"]) && isFiniteNumber(q["cost"]) && (q["refund"].isUndefined() || isFiniteNumber(q["refund"]));
  }
  return false;
}

/**
 * Accepts a command from a seat into the buffer of the current window. Returns the stamped envelope (which is
 * what a command log records) or null if the command was dropped.
 */
base::Null<base::Ref<CommandEnvelope>> submitCommand(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat, base::Json cmd) {
  const auto player = world->players.get(seat);
  if (!player || world->winner != -1) return base::none;
  const double seq = player->nextSeq++;
  if (!isWellFormed(cmd)) {
    emitPrivate(world, seat, base::make<ViewEventRejected>({.tick = world->tick, .seq = seq, .command = "?", .reason = "malformed"}));
    return base::none;
  }
  double waiting = 0;
  for (const auto& env : world->commandBuffer)
    if (env->seat == seat) waiting++;
  if (waiting >= MAX_BUFFERED_PER_SEAT) {
    emitPrivate(world, seat,
                base::make<ViewEventRejected>({.tick = world->tick, .seq = seq, .command = cmd["type"].asString(), .reason = "tooManyCommands"}));
    return base::none;
  }
  const auto env = base::make<CommandEnvelope>({.seat = seat, .seq = seq, .window = currentWindow(ctx, world), .cmd = base::castJson<Command>(cmd)});
  world->commandBuffer.push(env);
  return env;
}

/** Feeds a recorded envelope back in, for replays. The envelope must belong to the current window. */
void resubmitEnvelope(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<CommandEnvelope> env) {
  const auto player = world->players.get(env->seat);
  if (!player) throw base::Error(base::cat("replay: unknown seat ", env->seat));
  if (env->window != currentWindow(ctx, world)) {
    throw base::Error(base::cat("replay: command of window ", env->window, " offered in window ", currentWindow(ctx, world)));
  }
  if (!isWellFormed(base::toJson(env->cmd))) throw base::Error("replay: malformed command");
  player->nextSeq = env->seq + 1;
  world->commandBuffer.push(base::make<CommandEnvelope>({.seat = env->seat, .seq = env->seq, .window = env->window, .cmd = env->cmd}));
}

static double slotOf(Command cmd) {
  // An attack-move is a movement command: a later move or stop in the same window replaces it, and the window's
  // action (attack, cast) is applied after it.
  if (cmd.is<CommandMove>() || cmd.is<CommandStop>() || cmd.is<CommandAttackMove>()) return 0;
  if (cmd.is<CommandAttack>() || cmd.is<CommandCast>() || cmd.is<CommandCancel>()) return 1;
  if (cmd.is<CommandQuote>()) return 2;
  return 3;
}

/**
 * Applies the buffered commands of the windows that have ended. Per seat, one movement command, one action
 * (attack, cast or cancel), one quote and one shop transaction take effect, the latest of each; they are applied
 * in that order, seat by seat.
 */
void applyCommands(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto buffer = world->commandBuffer;
  if (buffer.length() == 0) return;
  const double window = currentWindow(ctx, world);
  const base::Array<base::Ref<CommandEnvelope>> due{};
  const base::Array<base::Ref<CommandEnvelope>> later{};
  for (const auto& env : buffer) (env->window < window ? due : later).push(env);
  world->commandBuffer = later;
  due.sort([](base::Ref<CommandEnvelope> a, base::Ref<CommandEnvelope> b) { return base::truthyOr(a->seat - b->seat, a->seq - b->seq); });
  double i = 0;
  while (i < due.length()) {
    const double seat = due[i]->seat;
    const base::Array<base::Opt<base::Ref<CommandEnvelope>>> chosen{base::none, base::none, base::none, base::none};
    for (; i < due.length() && due[i]->seat == seat; i++) chosen.set(slotOf(due[i]->cmd), due[i]);
    for (const auto& env : chosen)
      if (env) applyOne(ctx, world, *env);
  }
}

static void reject(base::Ref<World> world, base::Ref<CommandEnvelope> env, std::string reason) {
  emitPrivate(world, env->seat,
              base::make<ViewEventRejected>({.tick = world->tick, .seq = env->seq, .command = base::str(CL_GET(env->cmd, type)), .reason = reason}));
}

static void emitQuote(base::Ref<World> world, base::Ref<CommandEnvelope> env, base::Ref<Quote> q) {
  emitPrivate(world, env->seat,
              base::make<ViewEventQuote>({
                  .tick = world->tick,
                  .seq = env->seq,
                  .ok = q->ok,
                  .cost = q->cost,
                  .refund = q->refund,
                  .price = q->price,
                  .revision = q->revision,
                  .reason = q->reason,
                  .errors = q->errors.slice(),
              }));
}

static void applyOne(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<CommandEnvelope> env) {
  const auto player = world->players[env->seat];
  const auto e = *getEntity(world, player->entityId);
  const auto cmd = env->cmd;
  if (const auto cmdCommit = cmd.tryAs<CommandCommit>()) {
    const auto quote = commitBuild(ctx, world, env->seat, cmdCommit->build, cmdCommit->quote);
    if (!quote->ok) {
      const auto ev =
          base::make<ViewEventRejected>({.tick = world->tick, .seq = env->seq, .command = "commit", .reason = quote->reason.orElse("refused")});
      if (quote->errors.length() > 0) ev->errors = quote->errors.slice();
      emitPrivate(world, env->seat, ev);
      // A refused commit comes with the current numbers, so that the client can retry without a round trip.
      if (quote->reason == "staleQuote" || quote->reason == "priceChanged") emitQuote(world, env, quote);
    }
    return;
  }
  if (const auto cmdQuote = cmd.tryAs<CommandQuote>()) {
    emitQuote(world, env, quoteBuild(ctx, world, env->seat, cmdQuote->build));
    return;
  }
  if (!e->alive) {
    reject(world, env, "dead");
    return;
  }
  const auto rt = base::make<Rt>({.ctx = ctx, .world = world});
  if (const auto cmdCast = cmd.tryAs<CommandCast>()) {
    // A gap closer of this cast ends the orders given before it, not later ones (programs/move.ts).
    const double before = e->castSeq;
    e->castSeq = env->seq;
    const auto reason = castProgram(
        rt, env->seat, base::make<CastCommand>({.program = cmdCast->program, .target = cmdCast->target, .x = cmdCast->x, .y = cmdCast->y}));
    if (reason != base::none) {
      e->castSeq = before;
      reject(world, env, *reason);
    }
    return;
  }
  if (cmd.is<CommandCancel>()) {
    if (player->channel == base::none)
      reject(world, env, "nothingToCancel");
    else
      interruptByOwner(rt, player);
    return;
  }
  // Moving, stopping and attacking end a channel: the owner chose to do something else.
  interruptByOwner(rt, player);
  if (cmd.is<CommandStop>()) {
    clearOrder(e);
    // Only `stop` makes an Operative hold; a move, an attack and an attack-move end the hold (orders.ts).
    e->hold = true;
  } else if (const auto cmdMove = cmd.tryAs<CommandMove>()) {
    e->hold = false;
    e->targetId = 0;
    e->allowOwn = false;
    e->amActive = false;
    e->keepAttacking = false;
    e->selfTarget = false;
    if (setGoal(ctx, world, e, cmdMove->x, cmdMove->y)) {
      e->order = ORDER_MOVE;
    } else {
      clearOrder(e);
      reject(world, env, "unreachable");
    }
  } else if (const auto cmdAttackMove = cmd.tryAs<CommandAttackMove>()) {
    e->hold = false;
    applyAttackMove(ctx, world, env, e, *cmdAttackMove);
  } else {
    // The handle is resolved through the team's own table, so a guessed id of an unseen entity resolves to nothing.
    const auto cmdAttack = cmd.as<CommandAttack>();
    const auto target = resolveAlias(world, player->team, cmdAttack->target);
    const bool allowOwn = cmdAttack->allowOwn.orElse(false);
    const auto reason = attackBlockReason(e, target, allowOwn);
    if (reason != base::none) {
      reject(world, env, *reason);
      return;
    }
    e->hold = false;
    e->amActive = false;
    e->keepAttacking = cmdAttack->keep.orElse(false);
    startAttack(e, *target, allowOwn);
  }
  e->orderSeq = env->seq;
}

/**
 * Attack-move: walk to the point and attack what comes into range on the way (orders.ts). A named target is
 * attacked first if it is a legal target; if it is not, the refusal is reported and the attack-move goes on
 * without it. Without a target, the enemy in range nearest to the point is taken at once (units before
 * structures). Own Drones are never taken; denying stays an explicit `attack` with `allowOwn`.
 */
static void applyAttackMove(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<CommandEnvelope> env, base::Ref<Entity> e,
                            base::Ref<CommandAttackMove> cmd) {
  const auto g = ctx->grid;
  e->amActive = true;
  e->amX = base::max(0, base::min(g->width - 0.001, cmd->x));
  e->amY = base::max(0, base::min(g->height - 0.001, cmd->y));
  base::Opt<base::Ref<Entity>> target;
  if (cmd->target.has()) {
    const auto named = resolveAlias(world, world->players[env->seat]->team, *cmd->target);
    const auto reason = attackBlockReason(e, named, false);
    if (reason == base::none)
      target = named;
    else
      reject(world, env, *reason);
  }
  if (target) {
    startAttack(e, *target, false);
    return;
  }
  target = acquireTarget(world, e, e->amX, e->amY);
  if (target) {
    startAttack(e, *target, false, true);
    return;
  }
  e->targetId = 0;
  e->allowOwn = false;
  e->selfTarget = false;
  if (setGoal(ctx, world, e, e->amX, e->amY)) {
    e->order = ORDER_MOVE;
  } else {
    clearOrder(e);
    reject(world, env, "unreachable");
  }
}

}  // namespace cl::sim
