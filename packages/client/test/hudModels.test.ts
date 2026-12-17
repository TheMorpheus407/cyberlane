import assert from "node:assert/strict";
import { test } from "node:test";
import type { PlayerView, RosterEntry, ViewEvent } from "@cyberlane/protocol";
import { buildPlayerView, commitBuild } from "@cyberlane/sim";
import { scene } from "../../sim/test/helpers.ts";
import { actionBarModel, assignSlots } from "../src/game/hud/actionBarModel.ts";
import { advanceAnnouncements, emptyAnnouncements, objectiveBanners } from "../src/game/hud/announcementsModel.ts";
import { creditSources } from "../src/game/hud/creditFeedbackModel.ts";
import { showMessage, visibleMessage } from "../src/game/hud/messageModel.ts";
import { minimapModel } from "../src/game/hud/minimapModel.ts";
import { operativeModel } from "../src/game/hud/operativeModel.ts";
import { recapModel, recentHits } from "../src/game/hud/recapModel.ts";
import { localFigure, resultModel } from "../src/game/hud/scoreboardModel.ts";
import { scriptChipModel } from "../src/game/hud/scriptChipModel.ts";
import { teamStripModel } from "../src/game/hud/teamsModel.ts";
import { DEFAULT_BINDINGS } from "../src/keybindings.ts";
import { describeProgram } from "../src/programs/describe.ts";
import { ProgramBook } from "../src/programs/model.ts";
import type { ProgramVisual } from "../src/programs/visual.ts";
import type { RuntimeView } from "../src/scripts/runtime.ts";
import { starterProgram } from "../src/shop/programIds.ts";

const roster: RosterEntry[] = [
  { seat: 0, name: "Player", team: "A", bot: null, figure: "hush" },
  { seat: 1, name: "Rival", team: "B", bot: "tank", figure: "lux" },
];

function matchView() {
  const s = scene({ teamSize: 1 });
  return { s, view: buildPlayerView(s.ctx, s.world, 0) };
}

test("Program slot assignment fills holes without moving equipped Programs", () => {
  const old = ["alpha", null, "delta", "removed"];
  assert.deepEqual(assignSlots(old, ["delta", "omega", "alpha", "next", "spare"]), ["alpha", "omega", "delta", "next"]);
  assert.deepEqual(old, ["alpha", null, "delta", "removed"]);
});

test("the visible layer derives lock, next charge, costs and recast from client readiness", () => {
  const s = scene({ uplink: true });
  const book = new ProgramBook(s.ctx.balance);
  const def = starterProgram("test-program");
  s.world.players[0].credits = 10_000;
  assert.equal(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [def] }).ok, true);
  const self = buildPlayerView(s.ctx, s.world, 0).self;
  const uplink = book.uplink?.def;
  assert.ok(uplink);
  self.programs = self.programs.map((state) => state.id === def.id ? { ...state, charges: 1, fill: .55, maxCharges: 2 } : state);
  const slots = new Array<string | null>(24).fill(null);
  slots[12] = def.id;
  const results = actionBarModel(
    self, slots, uplink, 1, (action) => DEFAULT_BINDINGS[action].code,
    {
      of(program): ProgramVisual | null {
        const info = book.info(program);
        if (!info) return null;
        return { info, desc: describeProgram(info.prog), icon: { set: "attack", tile: 0, url: "/icon.png", filter: "" }, alone: null };
      },
    },
    (id) => id === def.id ? { lock: "noEnergy", charges: 0, stage: { next: 2, of: 3, left: .5, total: 2 } } : { lock: "noCharge" },
    12, [...new Array<number>(12).fill(0), 260], 20, 12,
  );
  assert.equal(results.layer, "Shift layer");
  assert.equal(results.visible.length, 12);
  const equipped = results.visible[0].program;
  assert.ok(equipped);
  assert.deepEqual([equipped.lockText, equipped.charges, equipped.recharge, equipped.cost], ["EN", "0", 0, "30 BW"]);
  assert.deepEqual(equipped.stage, { label: "2/3 0.5s", fill: .25 });
  assert.equal(equipped.aiming && equipped.flash, true);
  assert.equal(results.innate?.key, "KeyB");
  assert.equal(results.tooltip?.innate, true);
  assert.equal(results.visible[1].program, null);
});

test("the team strip reports known respawns and mirrors public structure changes without inferring health", () => {
  const { view } = matchView();
  const gate = view.structures.find((s) => s.team === "B" && s.kind === "gate");
  const core = view.structures.find((s) => s.team === "B" && s.kind === "core");
  assert.ok(gate && core);
  const staged: PlayerView = {
    ...view, tick: 100,
    players: view.players.map((p) => p.team === "B" ? { ...p, kills: 2, deaths: 1 } : p),
    structures: view.structures.map((s) => s.id === gate.id
      ? { ...s, status: "down", backOnlineTick: 310 }
      : s.id === core.id ? { ...s, vulnerable: true, integrity: null } : s),
  };
  const model = teamStripModel(staged, { roster, tickRate: 30 }, new Map([[1, 220]]));
  assert.deepEqual(model.map((side) => side.name), ["Allies", "Rivals"]);
  assert.equal(model[1].score, 2);
  assert.deepEqual(model[1].players.map((player) => [player.state, player.seconds]), [["offline", 4]]);
  const enemy = model[1].structures.flat();
  assert.equal(enemy.find((s) => s.id === gate.mapId)?.seconds, 7);
  assert.equal(enemy.find((s) => s.id === core.mapId)?.state, "open");
  assert.equal(enemy.find((s) => s.id === core.mapId)?.health, null);
  assert.equal(teamStripModel(staged, { roster, tickRate: 30 })[1].players[0].state, "unknown");
  assert.equal(teamStripModel({ ...staged, tick: 220 }, { roster, tickRate: 30 }, new Map([[1, 220]]))[1].players[0].state, "alive");
});

test("the banner queue preserves the current callout, promotes objectives and deduplicates repeated messages", () => {
  const banner = { text: "First Node down", team: "A", priority: 2 } as const;
  const gate = { text: "Gate down", team: "B", priority: 2 } as const;
  const core = { text: "Core open", team: "B", priority: 3 } as const;
  let queue = advanceAnnouncements(emptyAnnouncements, 100, banner);
  queue = advanceAnnouncements(queue, 150, gate);
  queue = advanceAnnouncements(queue, 160, core);
  queue = advanceAnnouncements(queue, 170, gate);
  assert.equal(queue.active?.banner, banner);
  assert.deepEqual(queue.waiting, [core, gate]);
  queue = advanceAnnouncements(queue, 2950);
  assert.equal(queue.active?.banner, core);
  queue = advanceAnnouncements(queue, 6000);
  assert.equal(queue.active?.banner, gate);
  assert.equal(advanceAnnouncements(queue, 9000), emptyAnnouncements);
});

test("first Node is announced once, and a Gate opening a Core yields both banners", () => {
  const { view } = matchView();
  const node = view.structures.find((s) => s.kind === "outer");
  const gate = view.structures.find((s) => s.kind === "gate");
  assert.ok(node && gate);
  const original = objectiveBanners({ openCores: null, firstNodeSeen: null }, view);
  assert.deepEqual(original.banners, []);
  const first = objectiveBanners(original.state, { ...view, events: [{ type: "structure", structure: node.id, change: "destroyed", tick: 1 }] });
  assert.match(first.banners[0].text, /^First Node down/);
  const second = objectiveBanners(first.state, {
    ...view,
    events: [{ type: "structure", structure: gate.id, change: "down", tick: 2 }],
    structures: view.structures.map((s) => s.team === gate.team && s.kind === "core" ? { ...s, vulnerable: true } : s),
  });
  assert.deepEqual(second.banners.map((banner) => banner.text), ["Your Gate down", "Your Core open"]);
  const reconnect = objectiveBanners({ openCores: null, firstNodeSeen: null }, {
    ...view, events: [],
    structures: view.structures.map((s) => s.id === node.id ? { ...s, status: "destroyed" } : s),
  });
  assert.equal(reconnect.state.firstNodeSeen, true);
});

test("new feedback replaces ordinary messages and a script halt gets time to be read", () => {
  const noCharge = showMessage(null, "No charge", 100);
  const range = showMessage(noCharge, "Out of range", 250);
  assert.equal(visibleMessage(range, 600), "Out of range");
  assert.equal(visibleMessage(range, 1750), "");
  const halt = showMessage(range, "Script halted", 500, 5000, 1);
  assert.equal(showMessage(halt, "Target not visible", 1000), halt);
  assert.equal(showMessage(halt, "Target not visible", 5500).text, "Target not visible");
});

test("live feedback updates while visible and can end before the toast expires", () => {
  let wait = "Needle ready in 2s";
  const message = showMessage(null, () => wait, 100);
  assert.equal(visibleMessage(message, 100), "Needle ready in 2s");
  wait = "Needle ready in 1s";
  assert.equal(visibleMessage(message, 300), "Needle ready in 1s");
  wait = "";
  assert.equal(visibleMessage(message, 1000), "");
});

const runtime: RuntimeView = {
  name: "Local script", level: "noMovement", hash: "a".repeat(64), state: "running", reason: null, place: null, paused: false,
  domains: { movement: false, attack: true, programs: true, shop: true },
  switches: { movement: false, attack: true, programs: true, shop: false },
  hand: ["attack"], handSeconds: .81, log: ["one", "two", "three", "four", "five", "six"],
  stats: {
    windows: 12, answers: 12, commands: 7, lateAnswers: 1, lateCommands: 1,
    dropped: 0, onTime: 4, missed: 1, answerMs: [2, 3, 4], roundTripMs: [], workerMs: [],
    instructionsLast: 1_000_000, instructionsPeak: 1_100_000, memoryBytes: 1000,
  },
};

test("the script chip is absent until loaded, displays switches, and reports a halt once", () => {
  assert.equal(scriptChipModel(null, false, false, "X").panel, null);
  for (const state of ["starting", "refused"] as const) {
    assert.equal(scriptChipModel({ ...runtime, state }, false, false, "X").panel, null);
  }
  const live = scriptChipModel(runtime, false, false, "X");
  assert.equal(live.panel?.state, "running");
  assert.equal(live.panel?.load, .5);
  assert.equal(live.panel?.switches.find((entry) => entry.domain === "movement")?.disabled, true);
  assert.equal(live.panel?.switches.find((entry) => entry.domain === "shop")?.checked, false);
  assert.deepEqual(live.panel?.log, runtime.log.slice(1));
  const paused = scriptChipModel({ ...runtime, state: "paused", paused: true }, false, false, "X");
  assert.equal(paused.panel?.pause, "Resume (X)");
  assert.equal(paused.panel?.hand, "");
  const halted = { ...runtime, state: "halted", reason: "Budget exceeded", place: { file: "main.lua", line: 15, text: "loop" } } as const;
  const initial = scriptChipModel(halted, false, false, "X");
  assert.equal(initial.panel?.state, "halted");
  assert.match(initial.message ?? "", /Budget exceeded.*line 15/);
  assert.equal(scriptChipModel(halted, false, true, "X").message, null);
  assert.equal(scriptChipModel(runtime, true, false, "X").panel, null);
});

test("Credit feedback uses a unit only if a corresponding visible event carries its handle", () => {
  const { s, view } = matchView();
  const rival = view.players.find((player) => player.team === "B");
  assert.ok(rival);
  const kill: ViewEvent = { type: "kill", tick: 30, killerSeat: view.seat, victimSeat: rival.seat, assistSeats: [] };
  const payment: ViewEvent = { type: "credits", tick: 30, reason: "kill", amount: 120 };
  const hit: ViewEvent = { type: "credits", tick: 30, reason: "lastHit", amount: 20 };
  const lastHit: ViewEvent = { type: "lastHit", tick: 30, kind: "drone", subtype: "melee", target: 11, denied: false, credits: 20 };
  const events: ViewEvent[] = [kill, payment, hit, lastHit];
  assert.equal(creditSources({ ...view, events }, s.ctx.map).get(payment), null);
  const visible = creditSources({ ...view, events: [...events, { type: "death", tick: 30, entity: rival.entityId }] }, s.ctx.map);
  assert.equal(visible.get(payment), rival.entityId);
  assert.equal(visible.has(hit), false);
  const hidden = creditSources({ ...view, events: [hit, { ...lastHit, target: null }] }, s.ctx.map);
  assert.equal(hidden.has(hit), false);
});

test("recap groups damage by type and attributes a hit from fog without naming an Operative", () => {
  const { view } = matchView();
  const hits = recentHits([], view, roster, [
    { type: "damage", tick: 0, sourceKind: "program", attacker: null, target: view.self.id, amount: 40, damageType: "tech", absorbed: 10 },
    { type: "damage", tick: 0, sourceKind: "program", attacker: null, target: view.self.id, amount: 30, damageType: "kinetic" },
  ], 30);
  const model = recapModel(hits, 0, 30);
  assert.equal(model.total, "70");
  assert.equal(model.groups.length, 2);
  assert.deepEqual(model.groups.map((hit) => hit.who), ["Unseen attacker", "Unseen attacker"]);
  assert.equal(model.timeline[0].value, "40 (+10 shield)");
  assert.equal(recentHits(hits, { ...view, tick: 460 }, roster, [], 30).length, 0);
});

test("the minimap layers keep private position separate, faction markers visible and old pings out", () => {
  const { view } = matchView();
  const pings = [{ x: 1, y: 1, team: null, at: 0 }, { x: 2, y: 2, team: "B", at: 2400 }] as const;
  const scope = minimapModel(view, { x: 6, y: 7 }, [], [{ x: 22, y: 2, kind: "relay", owner: null, locked: true, capturing: null, progress: null, opensIn: 70 }], pings, 2800);
  assert.deepEqual(scope.self, { x: 6, y: 7, team: "A" });
  assert.equal(scope.structures.length, view.structures.length);
  assert.equal(scope.places[0].timer, "1:10");
  assert.equal(scope.activePings.length, 1);
  assert.equal(scope.rings.length, 1);
});

test("the personal strip clamps resource fills, and the match result orders the score from your side", () => {
  const { view } = matchView();
  const operative = operativeModel({ ...view.self, integrity: 1.2, bandwidth: -1, energy: 9999, alive: false, respawnIn: 45 }, 2300, 30);
  assert.equal(operative.meters[0].value.startsWith("2 /"), true);
  assert.deepEqual(operative.meters.slice(1).map((meter) => meter.fill), [0, 1]);
  assert.equal(operative.credits, "2,300");
  assert.equal(operative.respawn, "Back online in 2s");
  const result = resultModel({ ...view, team: "B", winner: "B", players: view.players.map((p) => ({ ...p, kills: p.team === "B" ? 5 : 1 })) });
  assert.deepEqual([result.title, result.winnerLabel, result.score], ["Victory", "Allies secured the match", "5 – 1"]);
});

test("the result stage belongs to the local seat even when its team is second", () => {
  const player = { name: "Guest", own: false, scores: [], credits: "0", price: "0", augments: "", programs: [] };
  assert.equal(localFigure([{ team: "A", name: "Rivals", rows: [{ ...player, figure: "volty" }] },
    { team: "B", name: "Allies", rows: [{ ...player, own: true, figure: "hush" }] }]), "hush");
  assert.equal(localFigure([]), undefined);
});
