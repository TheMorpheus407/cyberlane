import assert from "node:assert/strict";
import test from "node:test";
import { loadContent } from "@cyberlane/league";
import type { MatchLoading, MatchStart } from "@cyberlane/protocol";
import type { LoadParts } from "../src/game/loading/loadingModel.ts";
import { loadDetail, loadingScreen, loadProgress } from "../src/game/loading/loadingModel.ts";

function start(seat: number): MatchStart {
  const c = loadContent("backstreet", "2v2");
  return {
    modeId: "2v2", mapId: "backstreet", seat, team: seat < 2 ? "A" : "B", tickRate: 30, windowTicks: 3,
    map: c.map, balance: c.balance, mode: c.mode, pricing: c.pricing, automation: "full",
    roster: [
      { seat: 0, team: "A", name: "Ann", bot: null, figure: "hush" },
      { seat: 1, team: "A", name: "tank bot", bot: "tank", figure: "lux" },
      { seat: 2, team: "B", name: "poke bot", bot: "poke", figure: "oma" },
      { seat: 3, team: "B", name: "Ben", bot: null, figure: "sudo" },
    ],
  };
}

const status = (o: Partial<MatchLoading>): MatchLoading => ({ phase: "loading", ms: 60_000, progress: [0, 1, 1, 0], ready: [false, true, true, false], ...o });

const parts = (o: Partial<LoadParts>): LoadParts => ({
  bytes: { received: 0, expected: 0, kept: 0 }, models: { done: 0, total: 40 }, sounds: false, built: false, frames: { done: 0, total: 12 }, settled: false, ...o,
});

test("loading progress: the download by its bytes, then building, drawing and the streamed start view; 1 only at the end", () => {
  assert.equal(loadProgress(parts({})), 0);
  assert.equal(loadProgress(parts({ bytes: { received: 100, expected: 500, kept: 0 } })), 0.09);
  assert.equal(loadProgress(parts({ bytes: { received: 0, expected: 0, kept: 300 }, models: { done: 20, total: 40 } })), 0.575, "a kept copy counts as arrived");
  assert.equal(loadProgress(parts({ bytes: { received: 10, expected: 500, kept: 0 }, models: { done: 40, total: 40 }, sounds: true })), 0.75, "every model built: the download is complete");
  const almost = parts({ models: { done: 40, total: 40 }, sounds: true, built: true, frames: { done: 12, total: 12 } });
  assert.ok(loadProgress(almost) < 1, "the streamed parts of the start view are still loading");
  assert.equal(loadProgress({ ...almost, settled: true }), 1);
  assert.equal(loadProgress(parts({ models: { done: 0, total: 0 } })), 0.7, "a client without world or figures has nothing to wait for there");
});

test("loading detail: megabytes downloaded of announced, the rate, what came from this computer, the models built", () => {
  assert.equal(loadDetail(parts({ bytes: { received: 312e6, expected: 540e6, kept: 0 }, models: { done: 41, total: 76 } }), 24e6),
    "Downloading 312 of 540 MB · 24 MB/s · building 41 of 76 models");
  assert.equal(loadDetail(parts({ bytes: { received: 5e6, expected: 8e6, kept: 2.5e6 }, models: { done: 3, total: 9 } }), 0),
    "Downloading 5.0 of 8.0 MB · 2.5 MB from this computer · building 3 of 9 models");
  assert.equal(loadDetail(parts({ bytes: { received: 0, expected: 0, kept: 120e6 }, models: { done: 10, total: 76 } }), 0),
    "Loading from this computer · 120 MB · building 10 of 76 models");
  assert.equal(loadDetail(parts({ models: { done: 0, total: 76 } }), 0), "Starting the downloads · building 0 of 76 models");
  assert.equal(loadDetail(parts({ models: { done: 76, total: 76 } }), 0), "Drawing the match");
});

test("loading screen: own team first, bots ready at once, the own progress live, the others' as the server tells", () => {
  const s = loadingScreen(start(3), status({ progress: [0.42, 1, 1, 0] }), 0, { progress: 0.256, ready: false, detail: "Downloading 12 of 40 MB" }, 0);
  assert.equal(s.visible, true);
  assert.equal(s.mapId, "backstreet");
  assert.equal(s.map, "Backstreet");
  assert.equal(s.mode, "2 vs 2");
  assert.deepEqual(s.teams.map((t) => [t.team, t.title]), [["B", "Your team"], ["A", "Enemy team"]]);
  assert.deepEqual(s.teams[0].seats.map((x) => [x.name, x.figure, x.state, x.label, x.you]), [["poke bot", "oma", "bot", "Bot", false], ["Ben", "sudo", "loading", "25 %", true]]);
  assert.deepEqual(s.teams[1].seats.map((x) => [x.name, x.label]), [["Ann", "42 %"], ["tank bot", "Bot"]]);
  assert.equal(s.status, "25 % · Downloading 12 of 40 MB");
  assert.equal(s.countdown, null);
});

test("loading screen: ready and waiting for the others, then the countdown over the match, then nothing", () => {
  const m = start(0);
  const waiting = loadingScreen(m, status({ ms: 30_000, ready: [true, true, true, false], progress: [1, 1, 1, 0.5] }), 1000, { progress: 1, ready: true, detail: "Ready" }, 5400);
  assert.equal(waiting.visible, true, "the screen stays until the others are in");
  assert.equal(waiting.status, "Waiting for 1 player · the match starts at the latest in 26 s");
  const countdown = status({ phase: "countdown", ms: 3000, ready: [true, true, true, true], progress: [1, 1, 1, 1] });
  const shown = loadingScreen(m, countdown, 10_000, { progress: 1, ready: true, detail: "Ready" }, 10_100);
  assert.equal(shown.visible, false);
  assert.equal(shown.countdown, 3);
  assert.equal(loadingScreen(m, countdown, 10_000, { progress: 1, ready: true, detail: "Ready" }, 12_500).countdown, 1);
  assert.equal(loadingScreen(m, countdown, 10_000, { progress: 1, ready: true, detail: "Ready" }, 13_000).countdown, null);
  assert.equal(loadingScreen(m, status({ phase: "running", ms: 0 }), 13_000, { progress: 1, ready: true, detail: "Ready" }, 13_050).countdown, null);
});

test("loading screen: after the time limit a player still loading is shown joining late, and so is the own late join", () => {
  const m = start(0);
  const late = status({ phase: "countdown", ms: 3000, ready: [true, true, true, false], progress: [1, 1, 1, 0.61] });
  const other = loadingScreen(m, late, 0, { progress: 1, ready: true, detail: "Ready" }, 0);
  assert.deepEqual(other.teams[1].seats.find((x) => x.name === "Ben"), { seat: 3, name: "Ben", figure: "sudo", you: false, state: "late", percent: 61, label: "Joins late · 61 %" });
  const own = loadingScreen(start(3), status({ phase: "running", ms: 0 }), 0, { progress: 0.7, ready: false, detail: "Drawing the match" }, 0);
  assert.equal(own.visible, true, "the screen stays until the own client has loaded");
  assert.equal(own.status, "The match has started · you join when loaded · Drawing the match");
  assert.equal(own.countdown, null);
  assert.equal(loadingScreen(start(3), status({ phase: "running", ms: 0 }), 0, { progress: 1, ready: true, detail: "Ready" }, 0).visible, false);
});
