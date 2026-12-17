// The queued cast (src/game/castQueue.ts): a targeted Program cast on a unit beyond its range walks into range
// and casts there; the player's own orders, the unit leaving sight or dying, and reasons walking does not cure end
// it. Pure logic, driven with made-up frames.
import assert from "node:assert/strict";
import { test } from "node:test";
import { BUILDS } from "@cyberlane/botclient";
import { loadContent } from "@cyberlane/league";
import type { QueuedCast, QueueView } from "../src/game/castQueue.ts";
import { CastQueue, QUEUE_MARGIN } from "../src/game/castQueue.ts";
import type { ProgramInfo } from "../src/programs/model.ts";
import { ProgramBook } from "../src/programs/model.ts";

const book = new ProgramBook(loadContent("district", "4v4").balance);
function program(id: string): ProgramInfo {
  for (const b of Object.values(BUILDS)) for (const s of b.opening) if ("program" in s && s.program.id === id) return book.info(s.program) as ProgramInfo;
  throw new Error(`no ${id}`);
}
const lock = program("lock");

/** A frame: the Operative at (sx, 50), the unit at (tx, 50); the quick-cast check says out of range beyond 8 m + radius. */
function frame(o: Partial<QueueView> & { sx: number; tx?: number | null; reason?: string | null }): QueueView {
  const tx = o.tx === undefined ? 70 : o.tx;
  const sx = o.sx;
  return {
    est: o.est ?? 100,
    alive: o.alive ?? true,
    sx,
    sy: 50,
    target: tx === null ? null : (o.target ?? { x: tx, y: 50, radius: 0.5, dx: 0, dy: 0, moveSpeed: 0 }),
    died: o.died ?? false,
    castRange: 8,
    aheadTicks: o.aheadTicks ?? 7.5,
    tickRate: 30,
    check: (x, y) => (o.reason !== undefined ? o.reason : Math.hypot(x - sx, y - 50) > 8.5 ? "outOfRange" : null),
  };
}

test("queued cast: out of range it walks towards the unit, and casts once it is inside the range", () => {
  const q = new CastQueue();
  q.queue(0, lock, 9, 1);
  const first = q.step(frame({ sx: 50 }));
  assert.deepEqual(first, { kind: "move", x: 70, y: 50 }, "a move order towards the unit");
  assert.deepEqual(q.step(frame({ sx: 52, est: 101 })), { kind: "wait" }, "no new route while the unit stands where it was");
  // At 8.4 m centre to centre: inside the 8.5 m reach, but not by the safety margin yet.
  assert.equal(q.step(frame({ sx: 61.6, est: 110 })).kind, "wait");
  const cast = q.step(frame({ sx: 70 - (8.5 - QUEUE_MARGIN) + 0.01, est: 112 }));
  assert.equal(cast.kind, "cast");
  assert.ok(cast.kind === "cast" && cast.queued.info.id === "lock" && cast.queued.target === 9);
  assert.equal(q.current, null, "done once cast");
  assert.deepEqual(q.step(frame({ sx: 62 })), { kind: "idle" });
});

test("queued cast: a unit that walks is taken ahead along its way, and followed with new routes", () => {
  const q = new CastQueue();
  q.queue(0, lock, 9, 1);
  const walking = { x: 70, y: 50, radius: 0.5, dx: 1, dy: 0, moveSpeed: 4 };
  // 7.5 ticks of render delay plus window at 4 m/s: 1 m ahead of where it is drawn.
  assert.deepEqual(q.step(frame({ sx: 50, target: walking })), { kind: "move", x: 71, y: 50 });
  assert.deepEqual(q.step(frame({ sx: 51, est: 103, target: { ...walking, x: 71 } })), { kind: "wait" }, "replans at most every 6 ticks");
  assert.deepEqual(q.step(frame({ sx: 52, est: 106, target: { ...walking, x: 71 } })), { kind: "move", x: 72, y: 50 });
  // The drawn unit is in range, the expected one is not: it walks on.
  assert.equal(q.step(frame({ sx: 63.6, est: 107, target: { ...walking, x: 71.5 } })).kind, "wait");
});

test("queued cast: the unit leaving sight ends it with a message, its death with another; offline ends it quietly", () => {
  const q = new CastQueue();
  q.queue(0, lock, 9, 1);
  assert.deepEqual(q.step(frame({ sx: 50, tx: null })), { kind: "cancel", reason: "Lock: target out of sight" });
  assert.equal(q.current, null);
  q.queue(0, lock, 9, 1);
  assert.deepEqual(q.step(frame({ sx: 50, tx: null, died: true })), { kind: "cancel", reason: "Lock: target gone" });
  q.queue(0, lock, 9, 1);
  assert.deepEqual(q.step(frame({ sx: 50, alive: false })), { kind: "cancel", reason: null });
});

test("queued cast: reasons walking does not cure end it; a wind-up or a stun only makes it wait", () => {
  const q = new CastQueue();
  q.queue(0, lock, 9, 1);
  assert.deepEqual(q.step(frame({ sx: 50, reason: "noBandwidth" })), { kind: "cancel", reason: "Lock: Not enough Bandwidth" });
  q.queue(0, lock, 9, 1);
  assert.equal(q.step(frame({ sx: 65, reason: "busy" })).kind, "move", "busy: walks on and waits");
  assert.equal(q.step(frame({ sx: 65, reason: "disabled", est: 101 })).kind, "wait");
  assert.ok(q.current !== null);
});

test("queued cast: an order of the player's own ends it; a refusal for range queues it again only without one", () => {
  const q = new CastQueue();
  const first = q.queue(0, lock, 9, 4);
  q.cancel();
  assert.equal(q.current, null);
  assert.deepEqual(q.step(frame({ sx: 50 })), { kind: "idle" });
  // The core refused the cast as out of range (the unit walked on): again, as long as the player gave no order.
  assert.equal(q.requeue(first, 5), false, "the player gave an order since (count 4 -> 5)");
  assert.equal(q.requeue(first, 4), true);
  const again = q.current as QueuedCast | null;
  assert.ok(again);
  assert.equal(again.retries, 1);
  q.cancel();
  assert.equal(q.requeue({ ...again, retries: 2 }, 4), false, "at most twice");
});
