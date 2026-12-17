import type { BuildRequest, Command, ViewEvent } from "@cyberlane/protocol";
import type { Preview } from "@cyberlane/sim";
import { purchaseLock } from "./characterModel.ts";

export interface Placement {
  index: number;
  id: string;
  key: string;
}

export interface Intent {
  build: BuildRequest;
  revision: number;
  price: number;
  refund?: number;
  name: string;
  placement?: Placement;
  rowKey?: string;
}

export interface StepFeedback {
  rowKey: string | null;
  kind: "buy" | "sell";
  delta: number;
  text: string;
  at: number;
}

export interface RowError {
  rowKey: string | null;
  text: string;
  at: number;
}

interface Pending {
  intent: Intent;
  phase: "quote" | "commit";
  n: number;
  seq: number | null;
  deadline: number;
}

/** Purchase events carry a revision but no command sequence. Scripts may buy on the same seat. */
export function matchesPurchase(wanted: BuildRequest, actual: BuildRequest, preview: Pick<Preview, "validate">): boolean {
  const ids = new Set([...Object.keys(wanted.augments), ...Object.keys(actual.augments)]);
  for (const id of ids) if ((wanted.augments[id] ?? 0) !== (actual.augments[id] ?? 0)) return false;
  const requested = wanted.programs ?? [];
  const installed = actual.programs ?? [];
  return requested.length === installed.length && requested.every(def => {
    const other = installed.find(p => p.id === def.id);
    if (!other) return false;
    const a = preview.validate(def).program;
    const b = preview.validate(other).program;
    if (!a || !b || a.name !== b.name) return false;
    return a.key === b.key;
  });
}

export class Checkout {
  readonly stats = { quotes: 0, commits: 0, purchases: 0 };
  message = "";
  bad = false;
  pending: Pending | null = null;
  installed: Intent | null = null;
  feedback: StepFeedback | null = null;
  rowError: RowError | null = null;
  private revised: { build: string; revision: number; price: number; refund: number } | null = null;
  private readonly send: (cmd: Command) => number;

  constructor(send: (cmd: Command) => number) { this.send = send; }

  price(build: BuildRequest, revision: number, estimate: number, field: "price" | "refund" = "price"): number {
    const q = this.revised;
    return q && q.revision === revision && q.build === JSON.stringify(build) ? q[field] : estimate;
  }

  clearRowError(): void {
    this.rowError = null;
  }

  buy(intent: Intent, wallet: { credits: number; canShop: boolean }, now: number): void {
    if (purchaseLock(wallet, intent.price, !!this.pending)) return;
    this.bad = false;
    this.rowError = null;
    this.message = (intent.refund ?? 0) > 0 && intent.price === 0 ? `Selling ${intent.name}…` : `Buying ${intent.name}…`;
    this.pending = { phase: "quote", intent, n: this.send({ type: "quote", build: intent.build }), seq: null, deadline: now + 15000 };
    this.stats.quotes++;
  }

  ack(n: number, seq: number): void {
    if (this.pending?.n === n) this.pending.seq = seq;
  }

  refused(n: number, now = performance.now()): void {
    if (this.pending?.n === n) this.fail("Purchase refused by the server.", now);
  }

  tick(now: number): void {
    if (this.pending && now >= this.pending.deadline) this.fail("No purchase confirmation. Check your connection.", now);
  }

  private fail(text: string, now: number): void {
    const rowKey = this.pending?.intent.rowKey ?? null;
    this.message = text;
    this.bad = true;
    this.rowError = { rowKey, text, at: now };
    this.pending = null;
  }

  event(e: ViewEvent, now: number): void {
    const p = this.pending;
    if (!p) return;
    const i = p.intent;
    if (e.type === "purchase" && p.phase === "commit" && e.revision === i.revision + 1) {
      this.installed = i;
      this.stats.purchases++;
      this.pending = null;
      this.rowError = null;
      const target = i.placement ? ` on ${i.placement.key}` : "";
      const refund = e.refund ?? 0;
      const isSell = refund > 0 && e.cost === 0;
      this.message = isSell
        ? `${i.name} sold · +${refund} CR`
        : `${i.name} installed${target} · ${e.cost} CR`;
      this.feedback = {
        rowKey: i.rowKey ?? null,
        kind: isSell ? "sell" : "buy",
        delta: refund - e.cost,
        text: isSell ? `+${refund} CR` : e.cost > 0 ? `−${e.cost} CR` : "Done",
        at: now,
      };
      this.bad = false;
      return;
    }
    if (e.type === "rejected" && e.seq === p.seq) {
      this.fail(e.errors?.[0] ?? reason(e.reason), now);
      return;
    }
    if (e.type !== "quote" || p.phase !== "quote" || e.seq !== p.seq) return;
    if (e.revision !== i.revision) { this.fail(reason("staleQuote"), now); return; }
    if (e.cost > i.price || e.refund < (i.refund ?? 0) || e.reason === "insufficientCredits") {
      this.revised = { build: JSON.stringify(i.build), revision: i.revision, price: e.cost, refund: e.refund };
    }
    if (!e.ok) { this.fail(e.errors[0] ?? reason(e.reason ?? ""), now); return; }
    if (e.cost > i.price) { this.fail(`Server price is ${e.cost} CR. Select again to buy.`, now); return; }
    if ((i.refund ?? 0) > 0 && e.refund < (i.refund ?? 0)) {
      this.fail(`Server refund is ${e.refund} CR. Select again to sell.`, now);
      return;
    }
    const quote = e.refund > 0
      ? { cost: e.cost, revision: e.revision, refund: e.refund }
      : { cost: e.cost, revision: e.revision };
    this.pending = { ...p, phase: "commit", seq: null, deadline: now + 15000,
      n: this.send({ type: "commit", build: i.build, quote }) };
    this.stats.commits++;
  }
}

function reason(code: string): string {
  switch (code) {
    case "notInBase": return "Return to your base or buy while offline.";
    case "programSellLocked": return "This Program was used recently and is still locked for sale.";
    case "insufficientCredits": return "Not enough Credits for the server price.";
    case "priceChanged": return "Price changed. Try again for a fresh quote.";
    case "staleQuote": return "Your build changed. Try that step again.";
    case "invalidBuild": return "That change is not valid for your current build.";
    default: return "Could not apply change" + (code ? " · " + code : ".");
  }
}
