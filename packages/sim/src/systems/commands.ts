// Commands and command windows. Commands are buffered when they arrive and take effect together at the next
// window boundary, ordered by seat and sequence number. That equalises every ping below the window length.
import type { MatchContext } from "../context.ts";
import type { Entity, World } from "../types.ts";
import type { ProgramDef } from "../programs/types.ts";
import { ORDER_MOVE } from "../types.ts";
import { getEntity, resolveAlias } from "../world/entity.ts";
import { castProgram, interruptByOwner } from "../programs/runtime.ts";
import type { ViewEvent } from "./events.ts";
import { emitPrivate } from "./events.ts";
import { setGoal } from "./movement.ts";
import { acquireTarget, clearOrder, startAttack } from "./orders.ts";
import { attackBlockReason } from "./targeting.ts";
import type { Quote, QuoteRef } from "./transaction.ts";
import { commitBuild, quoteBuild } from "./transaction.ts";

/**
 * What a player may ask for. `target` is an entity handle from the player's own view.
 * - cast: use a Program of the own build. `target` names a unit for targeted Programs, `x`, `y` an aim point for
 *   everything that is aimed or placed. The cast is checked when the command is applied.
 * - cancel: end the own channel.
 * - quote: ask what a build would cost right now; the answer is a private `quote` event.
 * - commit: buy a build. With `quote` the commit is bound to an earlier quote and refused if the build revision
 *   or the cost has changed since.
 * - attackMove: walk to the point and attack the enemies that come into attack range on the way (units before
 *   structures, never own Drones); with `target`, attack that unit first. At the point it stays in attack mode
 *   (orders.ts); another movement or attack command ends it. Added in the M2/M3 merge, so that clients and
 *   scripts need not run the rule.
 * - attack with `keep`: when the target is gone, stay in attack mode as an attack-move standing where the
 *   Operative is. The client sends it for a click on an enemy; without it the order ends with
 *   its target and the Operative stands guard like any without an order (orders.ts).
 * - stop: ends the order and makes the Operative hold: it takes no target by itself until its next move, attack
 *   or attack-move. A script that picks every target itself sends `stop` between them.
 * Reserved for later milestones: summonCommand, ping, say.
 */
export type Command =
  | { type: "move"; x: number; y: number }
  | { type: "stop" }
  | { type: "attack"; target: number; allowOwn?: boolean; keep?: boolean }
  | { type: "attackMove"; x: number; y: number; target?: number }
  | { type: "cast"; program: string; target?: number; x?: number; y?: number }
  | { type: "cancel" }
  | { type: "quote"; build: BuildRequest }
  | { type: "commit"; build: BuildRequest; quote?: QuoteRef };

/**
 * A build as a command names it: the whole purchase state. Augments that are left out count as level 0, and a
 * missing `programs` list means no Programs. Definitions are untrusted data and are validated when applied.
 */
export interface BuildRequest {
  augments: Record<string, number>;
  programs?: ProgramDef[];
}

export interface CommandEnvelope {
  seat: number;
  /** Per-seat counter, assigned on arrival. */
  seq: number;
  /** Window in which the command arrived; it is applied at the end of that window. */
  window: number;
  cmd: Command;
}

/** Commands a seat may have waiting in one window; more are dropped. */
const MAX_BUFFERED_PER_SEAT = 16;

export function currentWindow(ctx: MatchContext, world: World): number {
  return Math.floor(world.tick / ctx.windowTicks);
}

function isFiniteNumber(v: unknown): v is number {
  return typeof v === "number" && v === v && v !== Infinity && v !== -Infinity;
}

/** Structural check of untrusted input. Rule checks happen when the command is applied. */
export function isWellFormed(cmd: unknown): cmd is Command {
  if (typeof cmd !== "object" || cmd === null) return false;
  const c = cmd as Record<string, unknown>;
  switch (c.type) {
    case "move":
      return isFiniteNumber(c.x) && isFiniteNumber(c.y);
    case "stop":
      return true;
    case "attack":
      return isFiniteNumber(c.target) && (c.allowOwn === undefined || typeof c.allowOwn === "boolean") && (c.keep === undefined || typeof c.keep === "boolean");
    case "attackMove":
      return isFiniteNumber(c.x) && isFiniteNumber(c.y) && (c.target === undefined || isFiniteNumber(c.target));
    case "cast":
      return (
        typeof c.program === "string" &&
        c.program.length <= 32 &&
        (c.target === undefined || isFiniteNumber(c.target)) &&
        ((c.x === undefined && c.y === undefined) || (isFiniteNumber(c.x) && isFiniteNumber(c.y)))
      );
    case "cancel":
      return true;
    case "quote":
      return typeof c.build === "object" && c.build !== null;
    case "commit": {
      if (typeof c.build !== "object" || c.build === null) return false;
      if (c.quote === undefined) return true;
      const q = c.quote as Record<string, unknown> | null;
      return (
        typeof q === "object" &&
        q !== null &&
        isFiniteNumber(q.revision) &&
        isFiniteNumber(q.cost) &&
        (q.refund === undefined || isFiniteNumber(q.refund))
      );
    }
    default:
      return false;
  }
}

/**
 * Accepts a command from a seat into the buffer of the current window. Returns the stamped envelope (which is
 * what a command log records) or null if the command was dropped.
 */
export function submitCommand(ctx: MatchContext, world: World, seat: number, cmd: unknown): CommandEnvelope | null {
  const player = world.players[seat];
  if (!player || world.winner !== -1) return null;
  const seq = player.nextSeq++;
  if (!isWellFormed(cmd)) {
    emitPrivate(world, seat, { type: "rejected", tick: world.tick, seq, command: "?", reason: "malformed" });
    return null;
  }
  let waiting = 0;
  for (const env of world.commandBuffer) if (env.seat === seat) waiting++;
  if (waiting >= MAX_BUFFERED_PER_SEAT) {
    emitPrivate(world, seat, { type: "rejected", tick: world.tick, seq, command: cmd.type, reason: "tooManyCommands" });
    return null;
  }
  const env: CommandEnvelope = { seat, seq, window: currentWindow(ctx, world), cmd };
  world.commandBuffer.push(env);
  return env;
}

/** Feeds a recorded envelope back in, for replays. The envelope must belong to the current window. */
export function resubmitEnvelope(ctx: MatchContext, world: World, env: CommandEnvelope): void {
  const player = world.players[env.seat];
  if (!player) throw new Error(`replay: unknown seat ${env.seat}`);
  if (env.window !== currentWindow(ctx, world)) {
    throw new Error(`replay: command of window ${env.window} offered in window ${currentWindow(ctx, world)}`);
  }
  if (!isWellFormed(env.cmd)) throw new Error("replay: malformed command");
  player.nextSeq = env.seq + 1;
  world.commandBuffer.push({ seat: env.seat, seq: env.seq, window: env.window, cmd: env.cmd });
}

function slotOf(cmd: Command): number {
  // An attack-move is a movement command: a later move or stop in the same window replaces it, and the window's
  // action (attack, cast) is applied after it.
  if (cmd.type === "move" || cmd.type === "stop" || cmd.type === "attackMove") return 0;
  if (cmd.type === "attack" || cmd.type === "cast" || cmd.type === "cancel") return 1;
  if (cmd.type === "quote") return 2;
  return 3;
}

/**
 * Applies the buffered commands of the windows that have ended. Per seat, one movement command, one action
 * (attack, cast or cancel), one quote and one shop transaction take effect, the latest of each; they are applied
 * in that order, seat by seat.
 */
export function applyCommands(ctx: MatchContext, world: World): void {
  const buffer = world.commandBuffer;
  if (buffer.length === 0) return;
  const window = currentWindow(ctx, world);
  const due: CommandEnvelope[] = [];
  const later: CommandEnvelope[] = [];
  for (const env of buffer) (env.window < window ? due : later).push(env);
  world.commandBuffer = later;
  due.sort((a, b) => a.seat - b.seat || a.seq - b.seq);
  let i = 0;
  while (i < due.length) {
    const seat = due[i].seat;
    const chosen: (CommandEnvelope | undefined)[] = [undefined, undefined, undefined, undefined];
    for (; i < due.length && due[i].seat === seat; i++) chosen[slotOf(due[i].cmd)] = due[i];
    for (const env of chosen) if (env) applyOne(ctx, world, env);
  }
}

function reject(world: World, env: CommandEnvelope, reason: string): void {
  emitPrivate(world, env.seat, { type: "rejected", tick: world.tick, seq: env.seq, command: env.cmd.type, reason });
}

function emitQuote(world: World, env: CommandEnvelope, q: Quote): void {
  emitPrivate(world, env.seat, {
    type: "quote",
    tick: world.tick,
    seq: env.seq,
    ok: q.ok,
    cost: q.cost,
    refund: q.refund,
    price: q.price,
    revision: q.revision,
    reason: q.reason,
    errors: q.errors.slice(),
  });
}

function applyOne(ctx: MatchContext, world: World, env: CommandEnvelope): void {
  const player = world.players[env.seat];
  const e = getEntity(world, player.entityId) as Entity;
  const cmd = env.cmd;
  if (cmd.type === "commit") {
    const quote = commitBuild(ctx, world, env.seat, cmd.build, cmd.quote);
    if (!quote.ok) {
      const ev: ViewEvent = { type: "rejected", tick: world.tick, seq: env.seq, command: "commit", reason: quote.reason ?? "refused" };
      if (quote.errors.length > 0) ev.errors = quote.errors.slice();
      emitPrivate(world, env.seat, ev);
      // A refused commit comes with the current numbers, so that the client can retry without a round trip.
      if (quote.reason === "staleQuote" || quote.reason === "priceChanged") emitQuote(world, env, quote);
    }
    return;
  }
  if (cmd.type === "quote") {
    emitQuote(world, env, quoteBuild(ctx, world, env.seat, cmd.build));
    return;
  }
  if (!e.alive) {
    reject(world, env, "dead");
    return;
  }
  const rt = { ctx, world };
  if (cmd.type === "cast") {
    // A gap closer of this cast ends the orders given before it, not later ones (programs/move.ts).
    const before = e.castSeq;
    e.castSeq = env.seq;
    const reason = castProgram(rt, env.seat, cmd);
    if (reason !== null) {
      e.castSeq = before;
      reject(world, env, reason);
    }
    return;
  }
  if (cmd.type === "cancel") {
    if (player.channel === null) reject(world, env, "nothingToCancel");
    else interruptByOwner(rt, player);
    return;
  }
  // Moving, stopping and attacking end a channel: the owner chose to do something else.
  interruptByOwner(rt, player);
  if (cmd.type === "stop") {
    clearOrder(e);
    // Only `stop` makes an Operative hold; a move, an attack and an attack-move end the hold (orders.ts).
    e.hold = true;
  } else if (cmd.type === "move") {
    e.hold = false;
    e.targetId = 0;
    e.allowOwn = false;
    e.amActive = false;
    e.keepAttacking = false;
    e.selfTarget = false;
    if (setGoal(ctx, world, e, cmd.x, cmd.y)) {
      e.order = ORDER_MOVE;
    } else {
      clearOrder(e);
      reject(world, env, "unreachable");
    }
  } else if (cmd.type === "attackMove") {
    e.hold = false;
    applyAttackMove(ctx, world, env, e, cmd);
  } else {
    // The handle is resolved through the team's own table, so a guessed id of an unseen entity resolves to nothing.
    const target = resolveAlias(world, player.team, cmd.target);
    const allowOwn = cmd.allowOwn === true;
    const reason = attackBlockReason(e, target, allowOwn);
    if (reason !== null) {
      reject(world, env, reason);
      return;
    }
    e.hold = false;
    e.amActive = false;
    e.keepAttacking = cmd.keep === true;
    startAttack(e, target as Entity, allowOwn);
  }
  e.orderSeq = env.seq;
}

/**
 * Attack-move: walk to the point and attack what comes into range on the way (orders.ts). A named target is
 * attacked first if it is a legal target; if it is not, the refusal is reported and the attack-move goes on
 * without it. Without a target, the enemy in range nearest to the point is taken at once (units before
 * structures). Own Drones are never taken; denying stays an explicit `attack` with `allowOwn`.
 */
function applyAttackMove(ctx: MatchContext, world: World, env: CommandEnvelope, e: Entity, cmd: Extract<Command, { type: "attackMove" }>): void {
  const g = ctx.grid;
  e.amActive = true;
  e.amX = Math.max(0, Math.min(g.width - 0.001, cmd.x));
  e.amY = Math.max(0, Math.min(g.height - 0.001, cmd.y));
  let target: Entity | undefined;
  if (cmd.target !== undefined) {
    const named = resolveAlias(world, world.players[env.seat].team, cmd.target);
    const reason = attackBlockReason(e, named, false);
    if (reason === null) target = named;
    else reject(world, env, reason);
  }
  if (target) {
    startAttack(e, target, false);
    return;
  }
  target = acquireTarget(world, e, e.amX, e.amY);
  if (target) {
    startAttack(e, target, false, true);
    return;
  }
  e.targetId = 0;
  e.allowOwn = false;
  e.selfTarget = false;
  if (setGoal(ctx, world, e, e.amX, e.amY)) {
    e.order = ORDER_MOVE;
  } else {
    clearOrder(e);
    reject(world, env, "unreachable");
  }
}
