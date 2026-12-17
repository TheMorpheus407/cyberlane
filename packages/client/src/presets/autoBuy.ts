// Auto-buy in a match: buys the next entries of the active build order whenever the shop is in reach and the
// wallet pays for them. No DOM: the game hands in views, acknowledgements and events, and gets commands and
// notices back, so that the whole run can be tested in Node against the rules core.
//
// The purchase is an ordinary `commit` of the build after the entries, bound to the build revision and the cost
// the plan was made for. The server prices and checks it like a purchase made by hand; if the build changed in
// between (a purchase by hand in the same moment) it is refused as stale instead of overwriting that purchase,
// and if the server's price differs (a reservation is in force) its own figure is taken when the wallet pays it.
import type { BuildRequest, Command, PlayerView, ViewEvent } from "@cyberlane/protocol";
import { advanceByPurchase, planAutoBuy, purchaseNotice, type AutoBuyPlan, type StepFinder } from "./autoBuyPlan.ts";

export interface AutoBuyHost {
  send(cmd: Command): number;
  notice(text: string): void;
  /** True when two builds are the same purchase state (shop/purchase.ts). */
  same(wanted: BuildRequest, actual: BuildRequest): boolean;
}

type Wallet = Pick<PlayerView["self"], "canShop" | "credits" | "build" | "revision">;

interface Pending {
  n: number;
  seq: number | null;
  revision: number;
  plan: AutoBuyPlan;
  cost: number;
  deadline: number;
  /** The server's own price was already taken once for this plan. */
  repriced: boolean;
}

/** The notice for entries passed over: they are said, and nothing is bought in their place. */
function skippedNotice(count: number): string {
  return `Auto-buy: ${count} ${count === 1 ? "entry does" : "entries do"} not fit this build, skipped`;
}

const FIRST_RETRY_MS = 1500;
const LONGEST_RETRY_MS = 12000;
const ANSWER_MS = 4000;

export class AutoBuy {
  paused = false;
  private pointer = 0;
  private pending: Pending | null = null;
  private known: { revision: number; build: BuildRequest } | null = null;
  /** Nothing is planned again before the wallet holds this much, for this revision and pointer. */
  private waitFor: { revision: number; pointer: number; credits: number } | null = null;
  private retryAt = 0;
  private retryMs = FIRST_RETRY_MS;
  private readonly finder: StepFinder;
  private readonly steps: readonly string[];
  private readonly host: AutoBuyHost;
  readonly name: string;

  constructor(finder: StepFinder, preset: { name: string; steps: readonly string[] }, host: AutoBuyHost) {
    this.finder = finder;
    this.steps = preset.steps;
    this.name = preset.name;
    this.host = host;
  }

  get done(): boolean { return this.pointer >= this.steps.length; }
  get progress(): { bought: number; total: number } { return { bought: this.pointer, total: this.steps.length }; }

  /** The shop's pause control: how far the order is, and what a click does. */
  get label(): string {
    if (this.done) return "Auto-buy complete";
    return `Auto-buy ${this.pointer}/${this.steps.length} ${this.paused ? "paused · resume" : "· pause"}`;
  }

  toggle(): void {
    this.paused = !this.paused;
    this.waitFor = null;
    this.retryAt = 0;
  }

  /** Once per view. `shopBusy`: a purchase by hand is on its way, which auto-buy never crosses. */
  onView(self: Wallet, shopBusy: boolean, now: number): void {
    this.follow(self);
    if (this.pending) {
      if (now < this.pending.deadline) return;
      this.pending = null;
      this.backOff(now);
    }
    if (this.paused || this.done || shopBusy || !self.canShop || now < this.retryAt) return;
    const w = this.waitFor;
    if (w && w.revision === self.revision && w.pointer === this.pointer && self.credits < w.credits) return;
    const plan = planAutoBuy(this.finder, self.build, this.steps, this.pointer, self.credits);
    if (plan.bought.length === 0) {
      // Entries passed over are consumed even when nothing is bought, and said once.
      if (plan.skipped.length > 0) this.host.notice(skippedNotice(plan.skipped.length));
      this.pointer = plan.pointer;
      this.waitFor = plan.needs === null ? null : { revision: self.revision, pointer: this.pointer, credits: plan.needs };
      return;
    }
    this.commit(plan, self.revision, plan.cost, now, false);
  }

  private commit(plan: AutoBuyPlan, revision: number, cost: number, now: number, repriced: boolean): void {
    // A plan whose switches make the build cheaper is a transaction that pays back: the core checks both figures.
    const quote = cost >= 0 ? { revision, cost } : { revision, cost: 0, refund: -cost };
    const n = this.host.send({ type: "commit", build: plan.build, quote });
    this.pending = { n, seq: null, revision, plan, cost, deadline: now + ANSWER_MS, repriced };
  }

  /** Keeps the pointer in step with what the build became: the own purchase, or one made by hand or by a script. */
  private follow(self: Wallet): void {
    const known = this.known;
    if (known && known.revision === self.revision) return;
    this.known = { revision: self.revision, build: self.build };
    this.waitFor = null;
    if (!known) {
      // The first view. After a page reload in a running match the build already holds the order's first
      // entries: the order goes on behind them instead of buying them a second time.
      this.pointer = advanceByPurchase(this.finder, { augments: {}, programs: [] }, self.build, this.steps, 0, this.host.same, this.steps.length);
      return;
    }
    const p = this.pending;
    if (p && self.revision === p.revision + 1 && this.host.same(p.plan.build, self.build)) {
      this.pointer = p.plan.pointer;
      this.pending = null;
      this.retryMs = FIRST_RETRY_MS;
      this.host.notice(purchaseNotice(p.plan.bought, p.cost));
      if (p.plan.skipped.length > 0) this.host.notice(skippedNotice(p.plan.skipped.length));
      return;
    }
    this.pointer = advanceByPurchase(this.finder, known.build, self.build, this.steps, this.pointer, this.host.same);
  }

  onAck(n: number, seq: number): void {
    if (this.pending?.n === n) this.pending.seq = seq;
  }

  /** The server refused the command before the core saw it. */
  onRefused(n: number, now: number): void {
    if (this.pending?.n !== n) return;
    this.pending = null;
    this.backOff(now);
  }

  onEvent(e: ViewEvent, credits: number, now: number): void {
    const p = this.pending;
    if (!p || p.seq === null) return;
    if (e.type === "quote" && e.seq === p.seq) {
      // The figures that come with a refusal for a changed price: taken once, if the wallet pays them.
      if (!p.repriced && e.ok && e.revision === p.revision && e.cost - e.refund <= credits) {
        this.commit(p.plan, p.revision, e.cost - e.refund, now, true);
      } else {
        this.pending = null;
        this.backOff(now);
      }
      return;
    }
    if (e.type !== "rejected" || e.seq !== p.seq) return;
    if (e.reason === "priceChanged" && !p.repriced) return;
    this.pending = null;
    this.backOff(now);
  }

  private backOff(now: number): void {
    this.retryAt = now + this.retryMs;
    this.retryMs = Math.min(LONGEST_RETRY_MS, this.retryMs * 2);
  }
}
