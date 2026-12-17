// The client's Program side without a browser: quick-cast aiming (what the preview shows, what a release sends,
// why it would be refused), the shapes derived from every catalogue Program, and the fog field against the core's
// own vision at every cell centre.
import assert from "node:assert/strict";
import { test } from "node:test";
import { BUILDS, UPLINK } from "@cyberlane/botclient";
import { loadContent } from "@cyberlane/league";
import type { Entity, ProgramDef } from "@cyberlane/sim";
import { buildPlayerView, coverAt, createContext, createWorld, getEntity, step, teamSees } from "@cyberlane/sim";
import type { AimInput } from "../src/game/castAim.ts";
import { aimCast, readiness } from "../src/game/castAim.ts";
import { FogField } from "../src/game/fog.ts";
import { Nav } from "../src/game/nav.ts";
import type { ProgramInfo } from "../src/programs/model.ts";
import { ProgramBook } from "../src/programs/model.ts";

const content = loadContent("district", "4v4");
const book = new ProgramBook(content.balance);

function program(id: string): ProgramInfo {
  for (const b of Object.values(BUILDS)) {
    for (const s of b.opening) if ("program" in s && s.program.id === id) return book.info(s.program) as ProgramInfo;
  }
  throw new Error(`no ${id}`);
}

function input(info: ProgramInfo, o: Partial<AimInput> = {}): AimInput {
  return {
    info,
    sx: 50,
    sy: 50,
    selfId: 1,
    selfRadius: 0.5,
    myTeam: "A",
    cx: 60,
    cy: 50,
    hovered: null,
    charges: 1,
    bandwidth: 300,
    energy: 100,
    integrity: 600,
    credits: 500,
    disabled: false,
    rooted: false,
    busy: false,
    ...o,
  };
}

test("casting: a Program that costs Credits per use is locked without them, like the core refuses it", () => {
  const toll = book.info({
    id: "toll",
    root: {
      block: "act.active",
      charges: { block: "act.charges", sources: [{ block: "rch.time", seconds: 6 }] },
      cost: { block: "res.cost", credits: 30 },
      do: [{ block: "del.target_enemy", range: 7, effects: [{ block: "dmg.direct", amount: 50 }] }],
    },
  }) as ProgramInfo;
  assert.equal(toll.cost.credits, 30);
  assert.equal(readiness(input(toll, { credits: 29 })), "noCredits");
  assert.equal(readiness(input(toll, { credits: 30 })), null);
});

test("casting: every catalogue Program compiles in the client and has a shape to aim with", () => {
  const defs: ProgramDef[] = [UPLINK];
  for (const b of Object.values(BUILDS)) for (const s of b.opening) if ("program" in s) defs.push(s.program);
  for (const def of defs) {
    const info = book.info(def);
    assert.ok(info, `${def.id} compiles`);
    const r = aimCast(input(info));
    assert.ok(r.shapes.length > 0, `${def.id} shows a preview`);
  }
  assert.equal(book.info(UPLINK)?.recall, true, "the Uplink is recognised for the B key");
  assert.equal(program("needle").recall, false);
});

test("casting: a skillshot aims from the caster towards the cursor and sends the cursor as its point", () => {
  const r = aimCast(input(program("needle"), { cx: 50, cy: 60 }));
  assert.equal(r.reason, null);
  const line = r.shapes.find((s) => s.main)?.shape;
  assert.ok(line && line.kind === "line");
  assert.equal(line.length, 13);
  assert.ok(Math.abs(line.dx) < 1e-9 && Math.abs(line.dy - 1) < 1e-9, "towards the cursor");
  assert.deepEqual(r.cmd, { type: "cast", program: "needle", x: 50, y: 60 });
});

test("casting: a ground circle is pulled in to its cast range, like the core does", () => {
  const r = aimCast(input(program("mire"), { cx: 80, cy: 50 }));
  const circle = r.shapes.find((s) => s.main)?.shape;
  assert.ok(circle && circle.kind === "circle");
  assert.ok(Math.abs(circle.x - 61) < 1e-9, `centre at the 11 m cast range (${circle.x})`);
  assert.ok(r.shapes.some((s) => s.shape.kind === "range"), "with the range ring");
});

test("casting: a targeted Program takes the enemy under the cursor, refuses nothing, an ally, or out of range", () => {
  const lock = program("lock");
  assert.equal(aimCast(input(lock)).reason, "needsTarget");
  const enemy = { id: 9, x: 56, y: 50, radius: 0.5, team: "B", kind: "operative" };
  const ok = aimCast(input(lock, { hovered: enemy }));
  assert.equal(ok.reason, null);
  assert.equal(ok.cmd?.target, 9);
  assert.equal(aimCast(input(lock, { hovered: { ...enemy, x: 59 } })).reason, "outOfRange", "8 m range, centre to edge");
  assert.equal(aimCast(input(lock, { hovered: { ...enemy, team: "A" } })).reason, "needsTarget", "an ally is no target for it");
  assert.equal(aimCast(input(lock, { hovered: { ...enemy, kind: "drone" } })).reason, "needsTarget", "Lock takes Operatives only");
});

test("casting: readiness mirrors the core's checks the client can know", () => {
  const needle = program("needle");
  assert.equal(readiness(input(needle, { charges: 0 })), "noCharge");
  assert.equal(readiness(input(needle, { bandwidth: 10 })), "noBandwidth");
  assert.equal(readiness(input(needle, { disabled: true })), "disabled");
  assert.equal(readiness(input(needle, { busy: true })), "busy");
  assert.equal(readiness(input(program("slip"), { rooted: true })), "rooted", "a dash cannot be cast while rooted");
  assert.equal(readiness(input(program("sting"))), "passive");
  assert.equal(aimCast(input(needle, { charges: 0 })).cmd, null, "nothing is sent that the core would refuse");
});

test("casting: the fog field drawn from the view equals the core's vision at every cell centre", () => {
  const ctx = createContext(content.map, content.balance, content.mode, content.pricing);
  const world = createWorld(ctx, 3);
  for (let i = 0; i < 30 * 45; i++) step(ctx, world);
  const nav = new Nav(ctx.map, ctx.balance, "A");
  for (const seat of [0, 4]) {
    const view = buildPlayerView(ctx, world, seat);
    const team = world.players[seat].team;
    const fog = new FogField(nav, ctx.map.width, ctx.map.height);
    fog.compute(view);
    fog.ease(0, true);
    const self = getEntity(world, world.players[seat].entityId) as Entity;
    let cells = 0;
    let seen = 0;
    for (let j = 0; j < fog.rows; j++) {
      for (let i = 0; i < fog.cols; i++) {
        const x = i + 0.5;
        const y = j + 0.5;
        if (!nav.isOpen(x, y)) continue;
        // A probe unit at the cell centre: what the core would say about a body standing there.
        const probe = { ...self, x, y, kind: "operative", team: 1 - team, coverId: coverAt(ctx.grid, x, y) } as Entity;
        const core = teamSees(ctx, world, team, probe, 14);
        const client = fog.value[j * fog.cols + i] === 1;
        assert.equal(client, core, `seat ${seat}: cell (${x}, ${y})`);
        cells++;
        if (core) seen++;
      }
    }
    assert.ok(cells > 5000 && seen > 500, `${cells} open cells checked, ${seen} seen`);
  }
});
