// The Drones have a delay at the start, also on the real server. The rules let the first wave leave at 30 s
// on District and 26 s on Backstreet (spec v3 section 3). Here every mode and map the menu offers (the server's
// `welcome` list; the quick match is 1v1 against a bot) is played on the real server, one human seat and the
// mode's bots on the test's clock: the human sees no Drone before that time and the first wave event at it,
// counted from the match's first tick.
import assert from "node:assert/strict";
import { test } from "node:test";
import { LiveMatch, startServer } from "../src/index.ts";
import { ManualClock } from "./clock.ts";
import { connect } from "./helpers.ts";

const quiet = (): void => {};
const STATED: Record<string, number> = { district: 30, backstreet: 26 };

async function firstWaveTick(modeId: string, mapId: string): Promise<{ wave: number; droneBefore: boolean; rule: number }> {
  const clock = new ManualClock();
  let match: LiveMatch | null = null;
  const server = await startServer({ port: 0, log: quiet, clock, loading: { countdownMs: 0 }, hooks: { matchStart: (_room, m) => (match = m) } });
  try {
    const a = await connect(server.wsUrl, "Human");
    a.send({ t: "create", mode: modeId, map: mapId });
    await a.until(() => a.room !== null);
    a.send({ t: "start" });
    await a.until(() => a.running, 30000, "the clock");
    const live = match as LiveMatch | null;
    assert.ok(live, `the ${modeId} match started`);
    let droneBefore = false;
    for (let s = 0; s < 45; s++) {
      clock.advance(1000);
      const target = Math.floor(live.world.tick / live.ctx.windowTicks) * live.ctx.windowTicks;
      await a.until(() => (a.view?.tick ?? -1) >= target, 30000, `views at tick ${target}`);
      for (const v of a.views) {
        const wave = v.events.find((e) => e.type === "wave");
        if (wave) {
          a.close();
          return { wave: wave.tick, droneBefore, rule: live.ctx.rules.drones.firstWave };
        }
        if (v.entities.some((e) => e.kind === "drone")) droneBefore = true;
      }
      a.views.length = 0;
    }
    throw new Error(`no wave in 45 s of ${modeId} on ${mapId}`);
  } finally {
    await server.close();
  }
}

test("first wave: every mode the menu offers sends its first Drones at the stated time in a real server match", async () => {
  const probe = await startServer({ port: 0, log: quiet, clock: new ManualClock() });
  const a = await connect(probe.wsUrl, "Menu");
  const modes = a.last("welcome")?.modes ?? [];
  a.close();
  await probe.close();
  assert.ok(modes.length >= 4, `the menu offers ${modes.map((m) => m.id).join(", ")}`);
  for (const mode of modes) {
    for (const map of mode.maps) {
      const r = await firstWaveTick(mode.id, map);
      assert.equal(r.rule, STATED[map] * 30, `${mode.id} on ${map}: the rules data says ${r.rule / 30} s`);
      assert.equal(r.wave, r.rule, `${mode.id} on ${map}: the first wave left at tick ${r.wave}`);
      assert.equal(r.droneBefore, false, `${mode.id} on ${map}: no Drone before the first wave`);
    }
  }
});
