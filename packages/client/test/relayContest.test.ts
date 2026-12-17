// "Your Relay is contested" (src/audio/relayContest.ts): called when an enemy's progress on the own Relay starts to
// rise, once per attempt, and never while the bar runs back to zero without a capture.
import assert from "node:assert/strict";
import test from "node:test";
import { RelayContest } from "../src/audio/relayContest.ts";

type Side = "A" | "B";
const relay = (owner: Side | null, capturing: Side | null, progress: number | null) => ({ owner, capturing, progress });
const calls = (views: ReturnType<typeof relay>[]): boolean[] => {
  const contest = new RelayContest();
  return views.map((r) => contest.update(r, "A"));
};

test("an enemy begins to take the own Relay: one call, as its progress starts to rise", () => {
  assert.deepEqual(calls([relay("A", null, 0), relay("A", "B", 0.05), relay("A", "B", 0.1), relay("A", "B", 0.2), relay("A", "B", 0.3)]),
    [false, false, true, false, false]);
});

test("the progress falls back to zero without a capture: no call", () => {
  // The bar is first seen already running back (the team comes into sight of the mast) and sinks to zero.
  assert.deepEqual(calls([relay("A", "B", 0.6), relay("A", "B", 0.5), relay("A", "B", 0.3), relay("A", "B", 0.1), relay("A", null, 0)]),
    [false, false, false, false, false]);
});

test("one call per attempt: a new attempt after the bar was back at zero is called again", () => {
  assert.deepEqual(calls([
    relay("A", "B", 0.1), relay("A", "B", 0.2), relay("A", "B", 0.1), relay("A", "B", 0.2), relay("A", null, 0),
    relay("A", "B", 0.1), relay("A", "B", 0.2),
  ]), [false, true, false, false, false, false, true]);
});

test("the own team's capture and a Relay nobody holds are not the own Relay contested", () => {
  assert.deepEqual(calls([relay("B", "A", 0.1), relay("B", "A", 0.2), relay(null, "B", 0.1), relay(null, "B", 0.2)]), [false, false, false, false]);
});
