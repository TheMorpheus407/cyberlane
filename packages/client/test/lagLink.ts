// A 1v1 match on the real rules core seen by the client's order handling over a slow connection: each way `lagMs`
// (150 ms unless given) plus up to as much jitter, in order (one connection), a view per command window. Used by the
// latency tests.
import { loadContent } from "@cyberlane/league";
import { wireView } from "@cyberlane/protocol";
import type { Command, PlayerView } from "@cyberlane/protocol";
import { buildPlayerView, createContext, createWorld, getEntity, mergeBalance, refreshDerived, step, submitCommand } from "@cyberlane/sim";
import type { CommandEnvelope, Entity, MatchContext, World } from "@cyberlane/sim";

export const FRAME = 1000 / 60;

export interface Delivery {
  at: number;
  view?: PlayerView;
  ack?: { n: number; applies: number; seq: number };
}

export class LagLink {
  readonly ctx: MatchContext;
  readonly world: World;
  readonly me: Entity;
  readonly foe: Entity;
  /** The lane's middle and its direction: the tests place the fight along it. */
  readonly mid: { x: number; y: number };
  readonly ux: number;
  readonly uy: number;
  private seed = 7;
  private lastDown = 0;
  private lastUp = 0;
  private nextN = 0;
  private readonly inbox: Delivery[] = [];
  private readonly toServer: { at: number; n: number; cmd: Command }[] = [];

  private readonly lagMs: number;

  /**
   * `guard`: whether Operatives without an order stand guard as shipped (sim, systems/orders.ts). A script in which
   * an Operative is only a target, or stands until its opening, switches it off.
   */
  constructor(lagMs = 150, guard = true) {
    this.lagMs = lagMs;
    const content = loadContent("backstreet", "1v1");
    let balance = mergeBalance(content.balance, { drones: { firstWaveSeconds: 1000000 }, credits: { usedProgramLockSeconds: 0 } });
    if (!guard) balance = mergeBalance(balance, { operative: { guard: { leash: 0 } } });
    this.ctx = createContext(content.map, balance, content.mode);
    this.world = createWorld(this.ctx, 1);
    for (const s of this.world.structures) s.atkDamage = 0;
    this.me = getEntity(this.world, this.world.players[0].entityId) as Entity;
    this.foe = getEntity(this.world, this.world.players[1].entityId) as Entity;
    this.foe.maxHp = this.foe.hp = 1000000;
    const lane = this.ctx.map.lanes[0].waypoints;
    const a = lane[0];
    const b = lane[lane.length - 1];
    const len = Math.hypot(b.x - a.x, b.y - a.y);
    this.ux = (b.x - a.x) / len;
    this.uy = (b.y - a.y) / len;
    this.mid = { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2 };
  }

  /** The point `along` metres from the lane's middle, along the lane. */
  at(along: number): { x: number; y: number } {
    return { x: this.mid.x + this.ux * along, y: this.mid.y + this.uy * along };
  }

  put(e: Entity, along: number): void {
    const p = this.at(along);
    e.x = e.prevX = p.x;
    e.y = e.prevY = p.y;
    e.path = [];
    e.pathIdx = 0;
    refreshDerived(this.ctx, this.world);
  }

  private delay(now: number, last: number): number {
    this.seed = (this.seed * 1103515245 + 12345) % 2147483648;
    return Math.max(last, now + this.lagMs + (this.seed / 2147483648) * this.lagMs);
  }

  /** Sends a command of the own seat at client time `ms`; returns its number. */
  send(ms: number, cmd: Command): number {
    const n = this.nextN++;
    this.lastUp = this.delay(ms, this.lastUp);
    this.toServer.push({ at: this.lastUp, n, cmd });
    return n;
  }

  /**
   * Runs the server up to client time `ms` (commands arriving, ticks, a view per window) and returns the messages
   * that have reached the client by then. `submitted` sees every own command the server accepted, `ticked` runs
   * after every tick.
   */
  advance(ms: number, ticked?: () => void, submitted?: (cmd: Command, env: CommandEnvelope) => void): Delivery[] {
    const { ctx, world } = this;
    while (world.tick < Math.floor((ms * 30) / 1000)) {
      const now = (world.tick * 1000) / 30;
      for (let i = 0; i < this.toServer.length; i++) {
        const c = this.toServer[i];
        if (c.at > now) continue;
        this.toServer.splice(i--, 1);
        const env = submitCommand(ctx, world, 0, c.cmd);
        if (!env) continue;
        submitted?.(c.cmd, env);
        this.lastDown = this.delay(now, this.lastDown);
        this.inbox.push({ at: this.lastDown, ack: { n: c.n, applies: (env.window + 1) * ctx.windowTicks, seq: env.seq } });
      }
      step(ctx, world);
      ticked?.();
      if (world.tick % ctx.windowTicks === 0) {
        const { snapshot, events } = wireView(buildPlayerView(ctx, world, 0));
        this.lastDown = this.delay((world.tick * 1000) / 30, this.lastDown);
        this.inbox.push({ at: this.lastDown, view: { ...snapshot, events } });
      }
    }
    this.inbox.sort((x, y) => x.at - y.at);
    const due: Delivery[] = [];
    while (this.inbox.length > 0 && this.inbox[0].at <= ms) due.push(this.inbox.shift() as Delivery);
    return due;
  }
}
