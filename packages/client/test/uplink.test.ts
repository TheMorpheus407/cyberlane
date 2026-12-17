// The Uplink every Operative holds (balance round 2, `innateUplink` in the balance of the match) in the client,
// against the real rules core: the Uplink key with the switch on and off, its prediction, channel and interruption,
// how another player's channel of it is shown, its own place on the action bar with its charge, and the shop's
// reserved id and what the transaction lists.
import assert from "node:assert/strict";
import { test } from "node:test";
import { BUILDS, UPLINK } from "@cyberlane/botclient";
import { loadContent } from "@cyberlane/league";
import type { PlayerView } from "@cyberlane/protocol";
import { toPlayerView, wireView } from "@cyberlane/protocol";
import type { Command, ProgramDef } from "@cyberlane/sim";
import { applyDamage, buildPlayerView, commitBuild, createPreview, submitCommand } from "@cyberlane/sim";
import type { Scene } from "../../sim/test/helpers.ts";
import { operative, place, run, runUntilApplied, scene } from "../../sim/test/helpers.ts";
import type { SlotLock, SlotStatus } from "../src/game/actionbar.ts";
import { ActionBar, UPLINK_NOTE } from "../src/game/actionbar.ts";
import type { AimInput } from "../src/game/castAim.ts";
import { aimCast, CAST_REASON_TEXT, readiness } from "../src/game/castAim.ts";
import { CastPredictor } from "../src/game/castPredict.ts";
import { channelLook, NO_UPLINK_TEXT, uplinkChoice } from "../src/game/uplink.ts";
import { KeyMap } from "../src/keybindings.ts";
import { describeProgram } from "../src/programs/describe.ts";
import { programIcon } from "../src/programs/focus.ts";
import type { ProgramInfo } from "../src/programs/model.ts";
import { innateUplinkDef, ProgramBook } from "../src/programs/model.ts";
import type { ProgramVisual } from "../src/programs/visual.ts";
import { freeId, reservedIds, starterProgram } from "../src/shop/programIds.ts";
import type { FakeElement } from "./fakeDom.ts";
import { byClass, installFakeDom } from "./fakeDom.ts";

installFakeDom();

function botProgram(id: string): ProgramDef {
  for (const b of Object.values(BUILDS)) for (const s of b.opening) if ("program" in s && s.program.id === id) return s.program;
  throw new Error(`no ${id}`);
}

/** The view the client rebuilds from the server's message for a seat. */
function wire(s: Scene, seat = 0): PlayerView {
  const { snapshot, events } = wireView(buildPlayerView(s.ctx, s.world, seat));
  return toPlayerView(snapshot, events);
}

/** What the game hands the aiming for a cast of `info` now (Game.aimInput, without a cursor target). */
function aimFor(v: PlayerView, info: ProgramInfo): AimInput {
  const s = v.self;
  return {
    info,
    sx: s.x,
    sy: s.y,
    selfId: s.id,
    selfRadius: s.radius,
    myTeam: v.team,
    cx: s.x + 3,
    cy: s.y,
    hovered: null,
    charges: s.programs.find((p) => p.id === info.id)?.charges ?? 0,
    bandwidth: s.bandwidth,
    energy: s.energy,
    integrity: s.integrity,
    credits: s.credits,
    disabled: s.disabled,
    rooted: s.rooted,
    busy: s.casting !== null && s.casting.kind === "windup",
    stage: 0,
  };
}

/** The innate Uplink of a scene's balance (asserted to exist). */
function innateOf(s: Scene): ProgramDef {
  const def = innateUplinkDef(s.ctx.balance);
  assert.ok(def, "the scene has the innate Uplink");
  return def;
}

/** A channel that does not take its owner home: three seconds, then a pulse. */
const FOCUS: ProgramDef = {
  id: "focus",
  name: "Focus",
  root: {
    block: "act.channel",
    seconds: 3,
    breaksOnDamage: true,
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] },
    onComplete: [{ block: "del.nova", radius: 3, effects: [{ block: "dmg.direct", amount: 40 }] }],
  },
};

// ---- the Uplink key ----------------------------------------------------------------------------------------------

test("Uplink key, switch on: the balance's Uplink by its id, its charge from the view, the core's channel and the way home", () => {
  assert.equal(loadContent("backstreet", "1v1").balance.innateUplink?.enabled, true, "the shipped balance has the switch on");
  const s = scene({ uplink: true });
  const book = new ProgramBook(s.ctx.balance);
  const def = innateOf(s);
  const me = operative(s, 0);
  place(s, me, 40, 20);
  let v = wire(s);
  const c = uplinkChoice(book, v);
  assert.ok(c.info !== null && c.innate, "B casts the innate Uplink");
  assert.equal(c.info, book.uplink);
  assert.equal(c.info.id, def.id);
  assert.deepEqual([c.info.kind, c.info.recall], ["channel", true]);
  assert.deepEqual(v.self.build.programs, [], "it is in no build");
  assert.deepEqual(v.self.programs.map((p) => p.id), [def.id], "its state is in the own view");
  // It starts without a charge: refused before anything is sent, in the words any Program gets.
  const empty = aimCast(aimFor(v, c.info));
  assert.equal(empty.cmd, null);
  assert.equal(empty.reason, "noCharge");
  assert.equal(CAST_REASON_TEXT[empty.reason], "No charge");
  // Forty seconds later the view has the charge, and the key sends the cast the core takes.
  run(s, 40 * 30 + 3);
  v = wire(s);
  const ready = aimCast(aimFor(v, c.info));
  assert.equal(ready.reason, null);
  assert.ok(ready.cmd);
  assert.equal(ready.cmd.program, def.id);
  const spent = s.world.players[0].spent;
  submitCommand(s.ctx, s.world, 0, ready.cmd as Command);
  runUntilApplied(s);
  run(s, 2);
  v = wire(s);
  assert.deepEqual([v.self.casting?.kind, v.self.casting?.program], ["channel", def.id], "the core channels it");
  assert.equal(v.self.programs.find((p) => p.id === def.id)?.charges, 0, "its charge is spent");
  run(s, 5 * 30 + 3);
  v = wire(s);
  assert.equal(v.self.casting, null);
  assert.equal(v.self.inBase, true, "home after the channel");
  assert.ok(Math.abs(me.x - 40) > 20, `teleported: x = ${me.x}`);
  assert.equal(s.world.players[0].spent, spent, "nothing was paid for it");
  // Nobody's public build lists it, so the scoreboard (which shows the public builds) does not either.
  for (const p of v.players) assert.ok(!p.build.programs.some((d) => d.id === def.id), `seat ${p.seat}'s build`);
});

test("Uplink key, switch on: a bought Program that also takes its owner home keeps its own slot; B stays the innate Uplink", () => {
  const s = scene({ uplink: true });
  const book = new ProgramBook(s.ctx.balance);
  const def = innateOf(s);
  s.world.players[0].credits = 5000;
  const express = { ...(JSON.parse(JSON.stringify(UPLINK)) as ProgramDef), id: "express", name: "Express" };
  const q = commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [express] });
  assert.ok(q.ok, q.reason ?? "");
  const v = wire(s);
  assert.deepEqual(v.self.build.programs.map((d) => d.id), ["express"]);
  const c = uplinkChoice(book, v);
  assert.ok(c.info !== null && c.innate);
  assert.equal(c.info.id, def.id);
  // What the bar, the figure and the holograms look up: the build first, then the innate Uplink.
  assert.equal(book.held(v.self.build.programs, "express")?.recall, true);
  assert.equal(book.held(v.self.build.programs, def.id), book.uplink);
  assert.equal(book.held(v.self.build.programs, "nothing"), null);
});

test("Uplink key, switch off: as before the switch, the build's Uplink, and the toast without one", () => {
  const s = scene();
  const book = new ProgramBook(s.ctx.balance);
  assert.equal(innateUplinkDef(s.ctx.balance), null);
  assert.equal(book.uplink, null);
  let v = wire(s);
  assert.deepEqual(v.self.programs, []);
  assert.deepEqual(uplinkChoice(book, v), { info: null, text: NO_UPLINK_TEXT });
  assert.equal(NO_UPLINK_TEXT, "No Uplink in your build: the shop sells one");
  assert.equal(book.held(v.self.build.programs, "uplink"), null, "nothing is held without a purchase");
  // Bought in the base, then out into the map.
  s.world.players[0].credits = 5000;
  const q = commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [UPLINK] });
  assert.ok(q.ok, q.reason ?? "");
  place(s, operative(s, 0), 40, 20);
  run(s, 40 * 30 + 3);
  v = wire(s);
  const c = uplinkChoice(book, v);
  assert.ok(c.info !== null && !c.innate, "the build's Uplink");
  assert.equal(c.info.id, "uplink");
  const r = aimCast(aimFor(v, c.info));
  assert.equal(r.reason, null);
  submitCommand(s.ctx, s.world, 0, r.cmd as Command);
  runUntilApplied(s);
  run(s, 5 * 30 + 6);
  assert.equal(wire(s).self.inBase, true);
});

test("the innate Uplink's prediction, channel and interruption are those of any channel", () => {
  const s = scene({ uplink: true });
  const book = new ProgramBook(s.ctx.balance);
  const info = book.uplink as ProgramInfo;
  const pred = new CastPredictor({ tickRate: 30, windowTicks: s.ctx.windowTicks, lineClear: () => true, width: s.ctx.map.width, height: s.ctx.map.height });
  const aim = { sx: 40, sy: 20, ax: 43, ay: 20, target: null, team: "A" as const };
  // Predicted at the key: four seconds of channel hold the Operative, shown as the Uplink (Game.ownChannel).
  const c = pred.begin(1, info, 0, aim, 100);
  assert.equal(c.channel, 120);
  assert.equal(pred.busyUntil(), 220);
  assert.equal(c.info.recall, true, "the own figure plays the Uplink clip");
  // An own order ends it, as the core ends it.
  pred.ownerActed(130);
  assert.equal(pred.busyUntil(), 130);
  // Damage ends it in the core: the own view says so, and the prediction is taken back.
  pred.begin(2, info, 0, aim, 300);
  const me = operative(s, 0);
  place(s, me, 40, 20);
  run(s, 40 * 30 + 3);
  submitCommand(s.ctx, s.world, 0, aimCast(aimFor(wire(s), info)).cmd as Command);
  runUntilApplied(s);
  run(s, 30);
  assert.equal(wire(s).self.casting?.kind, "channel");
  const foe = s.world.players.find((p) => p.team !== s.world.players[0].team) as (typeof s.world.players)[number];
  const hitter = operative(s, foe.seat);
  applyDamage(s.ctx, s.world, me, { targetId: me.id, amount: 30, type: "kinetic", sourceKind: "basicAttack", attackerId: hitter.id, attackerTeam: hitter.team, attackerSeat: foe.seat, programId: null, tick: s.world.tick });
  // The view of the window holds the event (a view goes out at every window boundary; looked at tick by tick here).
  let v = wire(s);
  let ended: PlayerView["events"][number] | undefined;
  for (let i = 0; i < 2 * s.ctx.windowTicks && !ended; i++) {
    run(s, 1);
    v = wire(s);
    ended = v.events.find((e) => e.type === "castEnded");
  }
  assert.ok(ended && ended.type === "castEnded", "the own view reports the end of the channel");
  assert.deepEqual([ended.program, ended.reason], [info.id, "interrupted"], "the toast reads \"uplink: interrupted\", as for any Program");
  assert.equal(v.self.casting, null);
  assert.ok(Math.abs(me.x - 40) < 0.01, "not teleported");
  const takenBefore = pred.stats.takenBack;
  pred.castEnded(ended.program, 320, 0);
  assert.equal(pred.stats.takenBack, takenBefore + 1, "the prediction of the channel is taken back");
  assert.equal(pred.busyUntil(), 130, "and no longer holds the Operative");
});

test("another player's channel of the innate Uplink is shown as the Uplink; other channels as channels", () => {
  for (const innate of [true, false]) {
    const s = scene(innate ? { uplink: true } : {});
    const book = new ProgramBook(s.ctx.balance);
    const foeSeat = (s.world.players.find((p) => p.team !== s.world.players[0].team) as { seat: number }).seat;
    s.world.players[0].credits = 5000;
    // Switched off, the Uplink has to be bought; switched on, a channel of another kind is bought next to it.
    assert.ok(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: innate ? [FOCUS] : [UPLINK, FOCUS] }).ok);
    place(s, operative(s, 0), 40, 20);
    place(s, operative(s, foeSeat), 45, 20);
    run(s, 40 * 30 + 3);
    const seen = (): PlayerView["entities"][number] => {
      const v = wire(s, foeSeat);
      const e = v.entities.find((x) => x.kind === "operative" && x.seat === 0);
      assert.ok(e, "the enemy sees the caster");
      return e;
    };
    assert.equal(channelLook(book, wire(s, foeSeat), seen()), null, "no channel yet");
    submitCommand(s.ctx, s.world, 0, { type: "cast", program: "uplink" });
    runUntilApplied(s);
    run(s, 3);
    const e = seen();
    assert.deepEqual([e.casting?.kind, e.casting?.program], ["channel", "uplink"]);
    assert.equal(channelLook(book, wire(s, foeSeat), e), "uplink", `the enemy draws the Uplink (switch ${innate ? "on" : "off"})`);
    run(s, 5 * 30 + 6);
    submitCommand(s.ctx, s.world, 0, { type: "cast", program: "focus" });
    runUntilApplied(s);
    run(s, 3);
    // The caster is home now: the team mate's view of seat 0 shows the other channel.
    const mate = s.world.players.find((p) => p.seat !== 0 && p.team === s.world.players[0].team) as { seat: number };
    const v = wire(s, mate.seat);
    const own = v.entities.find((x) => x.kind === "operative" && x.seat === 0);
    assert.ok(own && own.casting?.program === "focus");
    assert.equal(channelLook(book, v, own), "channel");
  }
});

// ---- the action bar --------------------------------------------------------------------------------------------

/** What the bar needs of the visuals: the compiled info and the generated card, with a placeholder icon URL. */
function visualsOf(book: ProgramBook): { of(def: ProgramDef): ProgramVisual | null } {
  return {
    of(def) {
      const info = book.info(def);
      if (!info) return null;
      const icon = programIcon(info.prog);
      return { info, desc: describeProgram(info.prog), icon: { set: icon.set, tile: icon.tile, url: `icon:${def.id}`, filter: "" }, alone: null };
    },
  };
}

/** The bar's status as the game gives it (Game.slotStatus): the client's readiness of the Program, the view's charges. */
function statusFor(book: ProgramBook, v: PlayerView): (id: string) => SlotStatus {
  return (id) => {
    const info = book.held(v.self.build.programs, id) as ProgramInfo;
    const r = readiness(aimFor(v, info));
    const lock = (r === "noCharge" || r === "noBandwidth" || r === "noEnergy" || r === "disabled" || r === "busy" ? r : null) as SlotLock;
    return { lock, charges: v.self.programs.find((p) => p.id === id)?.charges ?? 0 };
  };
}

function sweepDegrees(background: string): number | null {
  const m = /transparent ([\d.]+)deg/.exec(background);
  return m ? Number(m[1]) : null;
}

test("action bar, switch on: the Uplink on its own place with the key B, its charge and its recharge; the 24 slots stay the build's", () => {
  const s = scene({ uplink: true });
  const book = new ProgramBook(s.ctx.balance);
  const def = innateOf(s);
  const parent = document.createElement("div") as unknown as FakeElement;
  const bar = new ActionBar(parent as unknown as HTMLElement, new KeyMap({}), visualsOf(book));
  bar.setUplink(book.uplink?.def ?? null);
  const frame = (now: number): PlayerView => {
    const v = wire(s);
    bar.assign(v);
    bar.update(v, statusFor(book, v), now);
    return v;
  };
  assert.ok(parent.classList.contains("with-uplink"), "the console widens by the slot");
  frame(0);
  const grid = byClass(parent, "abar-grid")[0];
  const own = byClass(parent, "abar-uplink");
  assert.equal(own.length, 1, "one place of its own");
  assert.ok(!grid.children.includes(own[0]), "not one of the build's slots");
  assert.equal(grid.children.length, 12);
  assert.ok(grid.children.every((c) => c.classList.contains("empty")), "the build is empty, so are its slots");
  assert.deepEqual(bar.slots.filter((x) => x !== null), []);
  assert.equal(bar.slotOf(def.id), ActionBar.UPLINK_SLOT);
  assert.equal(bar.uplinkId, def.id);
  // At the start: no charge (it starts empty), the recharge sweep at its beginning, locked like any empty Program.
  let r = bar.uplinkReport();
  assert.ok(r);
  assert.equal(r.key, "B");
  assert.equal(r.charges, "0");
  assert.match(r.className, /lock-noCharge/);
  assert.equal(sweepDegrees(r.sweep), 0);
  // Half way through its 40 seconds the sweep is half round.
  run(s, 20 * 30);
  frame(1000);
  r = bar.uplinkReport();
  const half = sweepDegrees(r?.sweep ?? "");
  assert.ok(half !== null && half > 170 && half < 190, `half way: ${half} degrees`);
  // Charged: no count, no sweep, no lock.
  run(s, 20 * 30 + 3);
  frame(2000);
  r = bar.uplinkReport();
  assert.deepEqual([r?.charges, r?.sweep, r?.lock], ["", "", ""]);
  assert.doesNotMatch(r?.className ?? "", /lock-/);
  // A bought Program takes the first slot of the build; the Uplink keeps its place, also on the Shift layer.
  s.world.players[0].credits = 5000;
  assert.ok(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [botProgram("needle")] }).ok);
  frame(3000);
  assert.equal(bar.slots[0], "needle");
  assert.equal(bar.slotOf("needle"), 0);
  assert.ok(!grid.children[0].classList.contains("empty"));
  bar.setLayer(true);
  frame(3100);
  assert.equal(bar.uplinkReport()?.key, "B", "the same place on the second layer");
  bar.setLayer(false);
  // A cast flashes its slot; a click on it asks the game to cast it.
  bar.flash(ActionBar.UPLINK_SLOT, 4000);
  frame(4100);
  assert.match(bar.uplinkReport()?.className ?? "", /flash/);
  let clicked = -1;
  bar.onSlotClick = (n) => (clicked = n);
  own[0].dispatch("pointerdown");
  assert.equal(clicked, ActionBar.UPLINK_SLOT);
  // Hovering it shows the Uplink's card with the note that it comes with every Operative.
  own[0].dispatch("pointerenter");
  frame(4200);
  const tip = byClass(parent, "abar-tip")[0];
  assert.ok(!tip.classList.contains("hidden"));
  assert.ok(tip.textContent.includes(book.uplink?.name ?? "?") && tip.textContent.includes(UPLINK_NOTE), tip.textContent);
  own[0].dispatch("pointerleave");
  frame(4300);
  assert.ok(tip.classList.contains("hidden"));
  bar.dispose();
  assert.ok(!parent.classList.contains("with-uplink"));
});

test("action bar, switch off: no place of its own; a bought Uplink takes a slot of the build like any Program", () => {
  const s = scene();
  const book = new ProgramBook(s.ctx.balance);
  const parent = document.createElement("div") as unknown as FakeElement;
  const bar = new ActionBar(parent as unknown as HTMLElement, new KeyMap({}), visualsOf(book));
  bar.setUplink(book.uplink?.def ?? null);
  assert.ok(!parent.classList.contains("with-uplink"));
  assert.ok(byClass(parent, "abar-uplink")[0].classList.contains("hidden"));
  s.world.players[0].credits = 5000;
  assert.ok(commitBuild(s.ctx, s.world, 0, { augments: {}, programs: [UPLINK] }).ok);
  const v = wire(s);
  bar.assign(v);
  bar.update(v, statusFor(book, v), 0);
  assert.equal(bar.uplinkReport(), null);
  assert.equal(bar.slots[0], "uplink");
  assert.equal(bar.slotOf("uplink"), 0);
  assert.ok(byClass(parent, "abar-uplink")[0].classList.contains("hidden"));
});

// ---- shop and editor -------------------------------------------------------------------------------------------

test("editor ids reserve the innate Uplink and the core explains conflicts", () => {
  const s = scene({ uplink: true });
  const innate = innateOf(s);
  const reserved = reservedIds(innate);
  assert.deepEqual(reserved, [innate.id]);
  assert.deepEqual(reservedIds(null), []);
  assert.equal(freeId(innate.id, [], reserved), `${innate.id}-2`);
  assert.equal(freeId(innate.id, [`${innate.id}-2`], reserved), `${innate.id}-3`);
  assert.equal(freeId("uplink", [], []), "uplink", "switched off the id is free");
  assert.equal(freeId("custom", [], reserved), "custom", "New Program is untouched");
  const mine = { ...starterProgram(innate.id), name: "Homebrew" };
  const preview = createPreview(s.ctx.balance, s.ctx.pricingData, s.ctx.windowTicks, s.ctx.teamSize);
  const refused = preview.explain({ augments: {}, programs: [mine] });
  assert.ok("reason" in refused);
  assert.equal(refused.reason, "invalidProgram");
  assert.ok(refused.errors.some((e) => e.startsWith(`Program "${innate.id}": this id is reserved for the Uplink every Operative has`)), refused.errors.join(" | "));
});

test("transaction: the price, the breakdown and the list of Programs are those of the purchases; the Uplink is none of them", () => {
  const s = scene({ uplink: true });
  const innate = innateOf(s);
  const preview = createPreview(s.ctx.balance, s.ctx.pricingData, s.ctx.windowTicks, s.ctx.teamSize);
  const needle = botProgram("needle");
  const plain = preview.explain({ augments: { weapon: 1 }, programs: [needle] });
  const listed = preview.explain({ augments: { weapon: 1 }, programs: [needle, innate] });
  assert.ok(!("reason" in plain) && !("reason" in listed));
  assert.equal(listed.total, plain.total);
  assert.deepEqual(plain.programs.map((p) => p.id), ["needle"]);
  assert.deepEqual(listed.programs.map((p) => p.id), ["needle"], "the breakdown by Program never lists it");
  assert.equal(preview.price({ augments: {}, programs: [] }), 0, "an empty build costs nothing, Uplink and all");
});
