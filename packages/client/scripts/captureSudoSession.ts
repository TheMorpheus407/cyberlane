// `captureSudoFx.ts` with FX_MODE=play FX_ONLY=session: about two minutes of ordinary play in one piece (walking,
// last hits on a wave, a fight with her Programs, walking again, the Uplink home, the shop, walking out), a still
// every second and the per-frame timeline of `playProbe.ts`, searched for what a player would call an artefact:
// a clip that flickers, a dash without a dash, an effect light alive while nothing is cast.
import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import type { Entity } from "@cyberlane/sim";
import { createDrone, submitCommand } from "@cyberlane/sim";
import { sleep } from "./cdp.ts";
import type { PlayStage } from "./captureSudoPlay.ts";
import { clipRuns, findAnomalies, pageNow, readPlayProbe, startPlayProbe } from "./playProbe.ts";
import type { Span } from "./playProbe.ts";

/** Lights of an effect may outlive it by this long before a quiet span starts. */
const SETTLE_MS = 2200;

export async function captureSession(s: PlayStage): Promise<string[]> {
  const { tab, game: g, spot, fwd } = s;
  const dir = join(s.out, "session");
  mkdirSync(dir, { recursive: true });
  await s.reset(40);
  await startPlayProbe(tab);
  const mark = await pageNow(tab);
  const spans: Span[] = [];

  let filming = true;
  const stills = (async () => {
    while (filming) {
      await tab.eval(`(() => { const me = ${g}.latest.self; ${g}.debugCamera(me.x, me.y, 24, false); })()`);
      const at = Math.round((await pageNow(tab)) - mark);
      await tab.screenshot(join(dir, `session_${String(at).padStart(6, "0")}ms.png`));
      await sleep(650);
    }
  })();

  const span = async (name: string, quiet: boolean, body: () => Promise<void>): Promise<void> => {
    if (quiet) await sleep(SETTLE_MS);
    const from = await pageNow(tab);
    await body();
    spans.push({ name, from, to: await pageNow(tab), quiet });
  };
  const self = () => tab.eval<{ x: number; y: number }>(`(() => { const me = ${g}.latest.self; return { x: me.x, y: me.y }; })()`);
  const walk = async (dx: number, dy: number, ms: number): Promise<void> => {
    const me = await self();
    await s.rightClickGround(me.x + fwd * dx, me.y + dy);
    await sleep(ms);
  };

  for (let round = 0; round < 2; round++) {
    await span(`walk out ${round}`, true, async () => {
      // Out and back, so two rounds stay in the middle of the lane, clear of both sides' defence nodes.
      const out = round === 0 ? 1 : -1;
      await walk(9 * out, 0.8, 2400);
      await walk(4 * out, -1.6, 1500);
    });

    await span(`last hits ${round}`, false, async () => {
      const me = await self();
      const wave = await s.server("wave", (m) => {
        const foeTeam = s.foe(m).team === 0 ? 0 : 1;
        return [[4.6, 0.9], [5.4, -0.8], [6.2, 0.2]].map(([dx, dy]) => {
          const d: Entity = createDrone(m.ctx, m.world, foeTeam, 0, "melee", me.x + fwd * dx, me.y + dy);
          d.hp = 40;
          d.atkReadyTick = m.world.tick + 50000;
          return { x: d.x, y: d.y };
        });
      });
      for (const d of wave) {
        await s.rightClickGround(d.x, d.y - 0.4);
        await sleep(1900);
      }
    });

    await span(`walk about ${round}`, true, async () => {
      await walk(-5, 2.2, 1500);
      await walk(0, -3.4, 1200);
      await walk(6, 1.2, 1700);
      await walk(-3, 0, 1000);
      await sleep(900);
    });

    await span(`fight ${round}`, false, async () => {
      const me = await self();
      const foe = { x: me.x + fwd * 4.6, y: me.y + 0.2 };
      await s.server("foe steps in and attacks", (m) => {
        const f = s.foe(m);
        const own = s.self(m);
        f.x = f.prevX = f.goalX = foe.x;
        f.y = f.prevY = f.goalY = foe.y;
        f.hp = f.maxHp = 8000;
        own.hp = own.maxHp = 8000;
        f.atkReadyTick = m.world.tick;
        submitCommand(m.ctx, m.world, s.enemySeat, { type: "attack", target: own.alias[f.team === 0 ? 0 : 1] });
      });
      await s.rightClickGround(foe.x, foe.y - 0.4);
      await sleep(2300);
      await s.castAt("KeyQ", "q", 81, foe.x, foe.y);
      await sleep(1300);
      await s.castAt("KeyW", "w", 87, foe.x, foe.y);
      await sleep(1200);
      await s.castAt("KeyE", "e", 69, foe.x, foe.y);
      await sleep(1400);
      await s.rightClickGround(foe.x, foe.y - 0.4);
      await sleep(1600);
      await s.server("foe leaves", (m) => {
        const f = s.foe(m);
        f.x = f.prevX = f.goalX = spot.x + fwd * 100;
        f.order = 0;
        f.targetId = 0;
        f.atkReadyTick = m.world.tick + 50000;
      });
      await s.key("KeyS", "s", 83);
    });
  }

  await span("walk before the Uplink", true, async () => {
    await walk(-9, 1, 2300);
  });
  let home = { x: 0, y: 0 };
  await span("Uplink", false, async () => {
    const from = await self();
    // The lane's own waves have reached her by now; the channel needs five seconds without a hit.
    await s.server("send the enemy wave away", (m) => {
      const own = s.self(m);
      for (const e of m.world.entities) {
        if (e.kind !== "drone" || !e.alive || e.team === own.team) continue;
        e.x = e.prevX = e.goalX = spot.x + fwd * 110;
        e.path.length = 0;
        e.targetId = 0;
        e.atkReadyTick = m.world.tick + 50000;
      }
    });
    await sleep(1200);
    await s.pressUplink();
    await tab.waitFor(`Math.hypot(${g}.latest.self.x - ${from.x}, ${g}.latest.self.y - ${from.y}) > 20`, "Uplink arrival", 9000);
    home = await self();
  });
  await span("standing at the base", true, async () => {
    await sleep(2500);
  });
  await span("shop", true, async () => {
    await s.key("KeyP", "p", 80);
    await sleep(3000);
    await s.key("KeyP", "p", 80);
    await sleep(900);
  });
  await span("walk out of the base", true, async () => {
    await walk(7, 0, 1800);
    await walk(5, 2, 1500);
    await walk(6, -2, 1700);
    await sleep(800);
  });

  filming = false;
  await stills;
  const rows = await readPlayProbe(tab, mark);
  const found = findAnomalies(rows, spans, mark);
  const base = rows.filter((r) => Math.hypot(r.x - home.x, r.y - home.y) < 0.5 && r.clip === "run").length;
  if (base > 12) found.push(`${base} frames of the run clip within half a metre of the arrival point`);
  writeFileSync(join(s.out, "session-timeline.json"), JSON.stringify({
    seconds: (rows[rows.length - 1].ms - mark) / 1000,
    frames: rows.length,
    spans: spans.map((x) => ({ name: x.name, quiet: x.quiet, from: Math.round(x.from - mark), to: Math.round(x.to - mark) })),
    anomalies: found,
    runs: clipRuns(rows, mark).map((r) => ({ ...r, at: Math.round(r.at), topSpeed: +r.topSpeed.toFixed(1) })),
  }, null, 1));
  console.log(`SESSION ${((rows[rows.length - 1].ms - mark) / 1000).toFixed(0)} s, ${rows.length} frames, anomalies: ${found.length}`);
  for (const f of found) console.log("  ANOMALY", f);
  return found;
}
