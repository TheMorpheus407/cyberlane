import assert from "node:assert/strict";
import { test } from "node:test";
import type { Command, ViewEvent } from "@cyberlane/protocol";
import { Checkout } from "../src/shop/purchase.ts";
import { STARTERS } from "../src/shop/starters.ts";

const intent = { build: { augments: { weapon: 1 } }, revision: 4, price: 20, name: "Weapon power" };
const wallet = { credits: 20, canShop: true };
const quote: Extract<ViewEvent, { type: "quote" }> = { type: "quote", tick: 10, seq: 8, ok: true, cost: 20, refund: 0, price: 200, revision: 4, errors: [], reason: null };

test("one click binds one commit to its own quote and ignores duplicate and unrelated answers", () => {
  const sent: Command[] = [];
  const c = new Checkout(cmd => sent.push(cmd));
  c.buy(intent, { ...wallet, credits: 19 }, 0);
  c.buy(intent, { ...wallet, canShop: false }, 0);
  assert.equal(sent.length, 0);
  c.buy(intent, wallet, 0);
  c.buy(intent, wallet, 1);
  c.ack(1, 8);
  c.event({ ...quote, seq: 7 }, 2);
  c.event(quote, 3);
  c.event(quote, 4);
  assert.deepEqual(sent, [{ type: "quote", build: intent.build }, { type: "commit", build: intent.build, quote: { revision: 4, cost: 20 } }]);
  c.event({ type: "purchase", cost: 20, credits: 0, tick: 11, revision: 5 }, 5);
  assert.equal(c.installed, intent);
  assert.equal(c.message, "Weapon power installed · 20 CR");
  assert.deepEqual(c.stats, { quotes: 1, commits: 1, purchases: 1 });
});

test("the starter receipt names the bound key chosen at purchase and the confirmed cost", () => {
  const checkout = new Checkout(() => 1);
  const contact = STARTERS.find(s => s.id === "contact");
  assert.ok(contact);
  const placement = { index: 3, id: contact.id, key: "T" };
  const build = { augments: {}, programs: [contact] };
  checkout.buy({ build, revision: 4, price: 20, name: "Contact", placement }, wallet, 0);
  checkout.ack(1, quote.seq);
  checkout.event({ ...quote, cost: 18 }, 1);
  checkout.event({ type: "purchase", cost: 18, credits: 2, tick: 11, revision: 5 }, 2);
  assert.deepEqual(checkout.installed?.placement, placement);
  assert.equal(checkout.message, "Contact installed on T · 18 CR");
});

test("a changed price needs a new click, refusals and timeouts allow retry", () => {
  const sent: Command[] = [];
  const c = new Checkout(cmd => sent.push(cmd));
  c.buy(intent, wallet, 0);
  c.ack(1, 8);
  c.event({ ...quote, cost: 22 }, 4);
  assert.equal(c.price(intent.build, 4, 20), 22);
  assert.equal(c.price(intent.build, 5, 20), 20);
  assert.equal(c.stats.commits, 0);
  assert.equal(c.bad, true);
  c.buy({ ...intent, price: 22 }, { ...wallet, credits: 22 }, 5);
  c.refused(2);
  assert.equal(c.pending, null);
  c.buy(intent, wallet, 6);
  c.tick(20000);
  assert.equal(c.pending, null);
});

test("selling binds refund in commit.quote and reports the refunded Credits even at 0 Credits", () => {
  const sent: Command[] = [];
  const c = new Checkout(cmd => sent.push(cmd));
  const sellIntent = { build: { augments: {}, programs: [] }, revision: 4, price: 0, refund: 250, name: "Weapon power" };
  c.buy(sellIntent, { credits: 0, canShop: true }, 0);
  assert.equal(c.message, "Selling Weapon power…");
  c.ack(1, 8);
  c.event({ ...quote, cost: 0, refund: 250 }, 2);
  assert.deepEqual(sent, [
    { type: "quote", build: sellIntent.build },
    { type: "commit", build: sellIntent.build, quote: { revision: 4, cost: 0, refund: 250 } },
  ]);
  c.event({ type: "purchase", cost: 0, refund: 250, credits: 250, tick: 11, revision: 5 }, 5);
  assert.equal(c.message, "Weapon power sold · +250 CR");
  assert.equal(c.bad, false);
});

test("a revised refund binds the next sale to the amount actually offered", () => {
  const c = new Checkout(() => 1);
  const sell = { ...intent, price: 0, refund: 25, rowKey: "stat:weapon" };
  c.buy(sell, wallet, 0);
  c.ack(1, quote.seq);
  c.event({ ...quote, cost: 0, refund: 18 }, 1);
  assert.equal(c.rowError?.rowKey, sell.rowKey);
  assert.match(c.rowError?.text ?? "", /18 CR/);
  c.buy({ ...sell, refund: c.price(sell.build, sell.revision, sell.refund, "refund") }, wallet, 2);
  c.ack(1, quote.seq);
  c.event({ ...quote, cost: 0, refund: 18 }, 3);
  assert.equal(c.stats.commits, 1);
});

test("a late sell-lock rejection explains the refusal on the originating row", () => {
  const c = new Checkout(() => 1);
  c.buy({ ...intent, rowKey: "slot:0" }, wallet, 0);
  c.ack(1, quote.seq);
  c.event({ ...quote, ok: false, reason: "programSellLocked" }, 1);
  assert.equal(c.rowError?.rowKey, "slot:0");
  assert.match(c.rowError?.text ?? "", /used recently/);
  assert.equal(c.stats.commits, 0);
});
