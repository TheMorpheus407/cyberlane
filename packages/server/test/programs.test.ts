// Programs over the real connection: quotes, whole-build commits bound to a quote, casts and their refusals,
// attack-move, and the large build messages, all through the WebSocket, the protocol checks and the core.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { PlayerView, ProgramDef, ViewEvent } from "@cyberlane/protocol";
import { MAX_CLIENT_MESSAGE_BYTES } from "@cyberlane/protocol";
import { startServer } from "../src/index.ts";
import type { TestClient } from "./helpers.ts";
import { connect } from "./helpers.ts";

const NEEDLE: ProgramDef = {
  id: "needle",
  name: "Needle",
  root: {
    block: "act.active",
    castTime: 0.1,
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 6 }] },
    do: [{ block: "del.line", range: 13, width: 1.2, speed: 26, onHit: [{ block: "dmg.direct", amount: 40 }] }],
  },
};

function events(c: TestClient, type: ViewEvent["type"]): ViewEvent[] {
  return c.views.flatMap((v) => v.events).filter((e) => e.type === type);
}

async function startSolo(speed: number): Promise<{ c: TestClient; close: () => Promise<void> }> {
  const server = await startServer({ port: 0, log: () => {}, speed, seed: 5 });
  const c = await connect(server.wsUrl, "Caster");
  c.send({ t: "create", mode: "1v1", map: "backstreet", bots: "programs" });
  await c.until(() => c.room !== null);
  c.send({ t: "start" });
  await c.until(() => c.views.length > 2, 10000, "first views");
  return {
    c,
    close: async () => {
      c.close();
      await server.close();
    },
  };
}

test("programs: quote, a commit bound to it, a stale quote refused with fresh numbers, all over the connection", async () => {
  const { c, close } = await startSolo(4);
  try {
    assert.equal(c.room?.seats.find((s) => s.human === null)?.bot, "tank", "team B starts half-way through the rotation");
    const build = { augments: {}, programs: [NEEDLE] };
    c.cmd({ type: "quote", build });
    await c.until(() => events(c, "quote").length > 0, 10000, "quote");
    const q = events(c, "quote")[0];
    assert.ok(q.type === "quote" && q.ok && q.cost > 0 && q.price >= q.cost, JSON.stringify(q));
    assert.equal(q.revision, c.view?.self.revision);
    // A quote changes nothing.
    assert.equal(c.view?.self.build.programs.length, 0);
    c.cmd({ type: "commit", build, quote: { revision: q.revision, cost: q.cost } });
    await c.until(() => (c.view?.self.build.programs.length ?? 0) === 1, 10000, "purchase");
    const v = c.view as PlayerView;
    const bought = events(c, "purchase")[0];
    assert.ok(bought.type === "purchase" && bought.cost === q.cost && bought.revision === q.revision + 1);
    assert.equal(v.self.revision, q.revision + 1);
    assert.equal(v.self.programs[0].id, "needle");
    assert.equal(v.self.programs[0].charges, 0, "a newly bought Program starts empty");
    assert.equal(v.self.buildPrice, q.price);
    assert.equal(v.players[v.seat].buildPrice, q.price, "the standing price is public");
    // The same quote again is stale now: refused, and the current numbers come with the refusal.
    const quotes = events(c, "quote").length;
    c.cmd({ type: "commit", build: { augments: { weapon: 1 }, programs: [NEEDLE] }, quote: { revision: q.revision, cost: q.cost } });
    await c.until(() => events(c, "rejected").some((e) => e.type === "rejected" && e.command === "commit"), 10000, "stale refusal");
    const refused = events(c, "rejected").find((e) => e.type === "rejected" && e.command === "commit");
    assert.ok(refused && refused.type === "rejected" && refused.reason === "staleQuote");
    await c.until(() => events(c, "quote").length > quotes, 10000, "fresh quote");
    const fresh = events(c, "quote")[quotes];
    assert.ok(fresh.type === "quote" && fresh.revision === q.revision + 1 && fresh.cost > 0, JSON.stringify(fresh));
    // An invalid Program is refused by the core with readable reasons.
    const bad = { ...NEEDLE, root: { ...(NEEDLE.root as object), do: [{ block: "del.line", range: 500, width: 1, speed: 20, onHit: [] }] } };
    c.cmd({ type: "quote", build: { augments: {}, programs: [bad] } });
    await c.until(() => events(c, "quote").some((e) => e.type === "quote" && e.reason === "invalidProgram"), 10000, "refused quote");
    const no = events(c, "quote").find((e) => e.type === "quote" && e.reason === "invalidProgram");
    assert.ok(no && no.type === "quote" && no.reason === "invalidProgram" && no.errors.some((m) => m.includes('"range" must be')), JSON.stringify(no));
  } finally {
    await close();
  }
});

test("programs: a cast is acknowledged, perceived, spends the charge, and its refusals come back with the core's reason", async () => {
  const { c, close } = await startSolo(4);
  try {
    c.cmd({ type: "commit", build: { augments: {}, programs: [NEEDLE] } });
    await c.until(() => (c.view?.self.programs[0]?.charges ?? 0) >= 1, 15000, "a charge");
    const before = c.views.length;
    const n = c.cmd({ type: "cast", program: "needle", x: (c.view?.self.x ?? 0) + 8, y: c.view?.self.y ?? 0 });
    await c.until(() => c.received.some((r) => r.msg.t === "ack" && r.msg.n === n), 5000, "ack");
    await c.until(() => c.views.slice(before).some((v) => v.events.some((e) => e.type === "cast" && e.caster === v.self.id)), 10000, "own cast event");
    const castEv = c.views.slice(before).flatMap((v) => v.events).find((e) => e.type === "cast") as Extract<ViewEvent, { type: "cast" }>;
    assert.equal(castEv.program, "needle");
    assert.equal(castEv.aim, "point");
    assert.ok(castEv.windup > 0, "the wind-up is announced");
    await c.until(() => c.views.slice(before).some((v) => v.entities.some((e) => e.subtype === "program" && e.sourceId === v.self.id && e.program === "needle")), 10000, "own shot");
    const after = c.views.slice(before).find((v) => v.self.programs[0].charges === 0);
    assert.ok(after, "the charge was spent");
    // Casting again at once: no charge.
    const m = c.cmd({ type: "cast", program: "needle", x: 10, y: 10 });
    await c.until(() => events(c, "rejected").some((e) => e.type === "rejected" && e.command === "cast"), 10000, "refusal");
    const r = events(c, "rejected").find((e) => e.type === "rejected" && e.command === "cast");
    assert.ok(r && r.type === "rejected" && r.reason === "noCharge", JSON.stringify(r));
    const ack = c.received.find((x) => x.msg.t === "ack" && x.msg.n === m);
    assert.ok(ack && ack.msg.t === "ack" && ack.msg.q === r.seq, "the refusal names the command's sequence number");
    c.cmd({ type: "cast", program: "nothing", x: 1, y: 1 });
    await c.until(() => events(c, "rejected").some((e) => e.type === "rejected" && e.reason === "unknownProgram"), 10000, "unknown Program");
    c.cmd({ type: "cancel" });
    await c.until(() => events(c, "rejected").some((e) => e.type === "rejected" && e.reason === "nothingToCancel"), 10000, "nothing to cancel");
  } finally {
    await close();
  }
});

test("programs: attack-move over the connection, and a 24-Program build in one message", async () => {
  const { c, close } = await startSolo(2);
  try {
    const v0 = c.view as PlayerView;
    c.cmd({ type: "attackMove", x: v0.self.x + 20, y: v0.self.y });
    await c.until(() => c.view?.self.attackMove !== null && (c.view?.self.route.length ?? 0) > 0, 10000, "attack-move in the own view");
    assert.ok(c.view?.self.attackMove && Math.abs(c.view.self.attackMove.x - (v0.self.x + 20)) < 0.5);
    const programs = Array.from({ length: 24 }, (_, i) => ({ ...NEEDLE, id: `needle-${i}`, name: `Needle ${i}` }));
    const text = JSON.stringify({ t: "cmd", n: 99, cmd: { type: "quote", build: { augments: {}, programs } } });
    assert.ok(text.length > MAX_CLIENT_MESSAGE_BYTES);
    c.sendRaw(text);
    await c.until(() => c.received.some((r) => r.msg.t === "ack" && r.msg.n === 99), 5000, "ack of the large quote");
    await c.until(() => events(c, "quote").length > 0, 10000, "answer");
    const q = events(c, "quote")[0];
    assert.ok(q.type === "quote" && q.cost > 1000 && (q.ok || q.reason === "insufficientCredits"), JSON.stringify(q).slice(0, 300));
    assert.equal(c.closed, false);
  } finally {
    await close();
  }
});
