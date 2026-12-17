// Live WebSocket purchase safety and server-validator equivalence tests (invariants a, b, f).
import assert from "node:assert/strict";
import { test } from "node:test";
import { validateBuild } from "@cyberlane/protocol";
import type { BuildRequest, ProgramDef } from "@cyberlane/sim";
import { DEFAULT_CATALOGUE, buildPrice, findStep, getEntity, normaliseBuild } from "@cyberlane/sim";
import { LiveMatch, startServer } from "../src/index.ts";
import { ManualClock } from "./clock.ts";
import { connect } from "./helpers.ts";

const quiet = (): void => {};
const TICK_MS = 1000 / 30;

async function startDuel(): Promise<{
  server: Awaited<ReturnType<typeof startServer>>;
  clock: ManualClock;
  live: LiveMatch;
  client: Awaited<ReturnType<typeof connect>>;
  stepWindows(count: number): Promise<void>;
}> {
  const clock = new ManualClock();
  let match: LiveMatch | null = null;
  const server = await startServer({ port: 0, log: quiet, clock, loading: { countdownMs: 0 }, hooks: { matchStart: (_room, m) => (match = m) } });
  const client = await connect(server.wsUrl);
  client.send({ t: "create", mode: "1v1", map: "backstreet" });
  await client.until(() => client.room !== null);
  client.send({ t: "start" });
  await client.until(() => client.running, 15000, "the clock");
  assert.ok(match, "match should have started");
  const live = match as LiveMatch;
  const stepWindows = async (count: number): Promise<void> => {
    await client.flush();
    const target = live.world.tick + count * live.ctx.windowTicks;
    clock.advance(count * live.ctx.windowTicks * TICK_MS + 1);
    await client.until(() => (client.view?.tick ?? -1) >= target, 15000, `view tick ${target}`);
  };
  return { server, clock, live, client, stepWindows };
}

test("server purchase safety: live WS refuses un-toggled negative-stat maxed build at tick 0", async () => {
  const { server, live, client, stepWindows } = await startDuel();
  try {
    const exploit: BuildRequest = {
      augments: {
        weapon: 30,
        fireRate: 20,
        attackRange: 12,
        projectileSpeed: 10,
        plating: 20,
        firewall: 20,
        mobility: 6,
        compute: 30,
        integrityRegen: 30,
        integrity: 3,
      },
      programs: [
        {
          id: "sub",
          root: {
            block: "act.toggle",
            charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 1 }] },
            upkeep: { block: "res.cost", energy: 20 },
            while: [
              {
                block: "del.self",
                effects: [
                  { block: "st.debuff", stat: "weaponPower", amount: 500, seconds: 2 },
                  { block: "st.debuff", stat: "plating", amount: 200, seconds: 2 },
                  { block: "st.debuff", stat: "firewall", amount: 200, seconds: 2 },
                  { block: "cc.slow", pct: 0.8, seconds: 2 },
                ],
              },
            ],
          },
        },
      ],
    };

    client.cmd({ type: "commit", build: exploit });
    await stepWindows(2);

    const p0 = live.world.players[0];
    const op0 = getEntity(live.world, p0.entityId);
    assert.ok(op0);
    assert.equal(p0.revision, 0, "exploit build must not commit");
    assert.equal(p0.build.programs.length, 0, "no exploit Program equipped");
    assert.equal(op0.atkDamage, live.ctx.rules.operative.attack.damage, "live Operative AD must remain at base");
    assert.ok(buildPrice(live.ctx, exploit) > 160000, "authoritative price must remain > 160,000 Cr");
    const refusal = client.views.flatMap((v) => v.events).find((ev) => ev.type === "rejected");
    assert.ok(refusal && refusal.type === "rejected");
    assert.equal(refusal.reason, "insufficientCredits");
  } finally {
    client.close();
    await server.close();
  }
});

test("server purchase safety: live WS delayed-shield buy -> cast -> sell -> rebuy -> sell mints zero Credits", async () => {
  const { server, live, client, stepWindows } = await startDuel();
  try {
    const pc = live.ctx.pricing;
    const addBuf = findStep(pc, { augments: {}, programs: [] }, "add:buffer", DEFAULT_CATALOGUE);
    assert.ok(addBuf);
    const wrapDelay = findStep(pc, addBuf.build, "prog:buffer:root.do[0]:wrap:del.delay", DEFAULT_CATALOGUE);
    assert.ok(wrapDelay);

    const p0 = live.world.players[0];
    const startCredits = p0.credits;
    // Buy delayed buffer.
    client.cmd({ type: "commit", build: wrapDelay.build });
    await stepWindows(2);
    assert.equal(p0.revision, 1);

    // Wait for 1 charge to fill (buffer recharge is 16 seconds = 160 command windows).
    await stepWindows(170);
    // Cast in base, wait 3 windows (0.3s) so delay is scheduled in fxDelayed, then attempt to sell before it lands.
    client.cmd({ type: "cast", program: "buffer" });
    await stepWindows(3);
    const beforeSell = p0.credits;
    client.cmd({ type: "commit", build: { augments: {}, programs: [] } });
    await stepWindows(2);
    // Even if passive ticked a Credit or two, no full 294-Credit refund was granted while delayed shield was pending.
    assert.ok(p0.credits - beforeSell < 50, `delayed buffer refunded before resolving (delta=${p0.credits - beforeSell})`);

    // Rebuy and sell after expiry.
    await stepWindows(6);
    client.cmd({ type: "commit", build: wrapDelay.build });
    await stepWindows(2);
    await stepWindows(60); // wait for shield expiry
    client.cmd({ type: "commit", build: { augments: {}, programs: [] } });
    await stepWindows(2);

    // Compare against theoretical maximum (start + passive Credits at current tick).
    const maxPassive = Math.ceil((live.world.tick / live.ctx.rules.tickRate) * live.ctx.rules.credits.passivePerSecond) + 5;
    assert.ok(
      p0.credits <= startCredits + maxPassive,
      `live WS Credit conservation violated: credits=${p0.credits} > start(${startCredits}) + maxPassive(${maxPassive})`,
    );
  } finally {
    client.close();
    await server.close();
  }
});

test("server purchase safety: live WS bound commit rejects omitted quote.refund when refund is nonzero", async () => {
  const { server, live, client, stepWindows } = await startDuel();
  try {
    const p0 = live.world.players[0];
    const buyWeapon: BuildRequest = { augments: { weapon: 1 }, programs: [] };
    client.cmd({ type: "commit", build: buyWeapon });
    await stepWindows(2);
    assert.equal(p0.revision, 1);

    // Omitting refund (treated as 0) when selling weapon:1 must be rejected as priceChanged.
    const empty: BuildRequest = { augments: {}, programs: [] };
    client.cmd({ type: "commit", build: empty, quote: { revision: 1, cost: 0 } });
    await stepWindows(2);
    assert.equal(p0.revision, 1, "omitted quote.refund must not commit when refund > 0");
    const refusal = client.views.flatMap((v) => v.events).find((ev) => ev.type === "rejected");
    assert.ok(refusal && refusal.type === "rejected" && refusal.reason === "priceChanged");

    // Providing exact quote.refund commits cleanly.
    const expectedRefund = buildPrice(live.ctx, buyWeapon);
    client.cmd({ type: "commit", build: empty, quote: { revision: 1, cost: 0, refund: expectedRefund } });
    await stepWindows(2);
    assert.equal(p0.revision, 2, "bound commit with exact quote.refund should succeed");
  } finally {
    client.close();
    await server.close();
  }
});

test("server purchase safety (invariant f): server & shared validators agree on malformed and deep ASTs", async () => {
  const { server, live, client, stepWindows } = await startDuel();
  try {
    let deep: Record<string, unknown> = { block: "dmg.direct", amount: 50 };
    for (let i = 0; i < 16; i++) deep = { block: "cnd.hp", who: "self", below: 0.9, then: [deep] };

    const invalidProgs: ProgramDef[] = [
      { id: "deep", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 8 }] }, do: [deep] } },
      { id: "slow", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 8 }] }, do: [{ block: "del.target_enemy", range: 10, speed: 1e-6, effects: [{ block: "dmg.direct", amount: 50 }] }] } },
      { id: "hot", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 8 }] }, do: [{ block: "del.self", effects: [{ block: "def.heal", amount: 80, seconds: 0.05 }] }] } },
      { id: "repro", root: { block: "act.active", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 8 }] }, do: [{ block: "wld.pet", range: 6, integrity: 100, attackDamage: 10, attackRange: 4, moveSpeed: 4, seconds: 5, onDeath: [{ block: "wld.pet", range: 4, integrity: 100, attackDamage: 10, attackRange: 4, moveSpeed: 4, seconds: 5 }] }] } },
    ];

    for (const prog of invalidProgs) {
      const req: BuildRequest = { augments: {}, programs: [prog] };
      const protoCheck = validateBuild(req);
      const simCheck = normaliseBuild(live.ctx.rules, req);
      // Either protocol or sim rejects every single one of them.
      assert.equal(protoCheck.ok && !("reason" in simCheck), false, `expected ${prog.id} to be rejected by shared validators`);

      client.cmd({ type: "commit", build: req });
      await stepWindows(2);
      assert.equal(live.world.players[0].revision, 0, `server accepted invalid build ${prog.id}`);
    }

    // Valid build accepted identically by validateBuild, normaliseBuild, and live WS commit.
    const validReq: BuildRequest = {
      augments: { compute: 1 },
      programs: [
        {
          id: "okbolt",
          root: {
            block: "act.active",
            charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 8 }] },
            do: [{ block: "del.target_enemy", range: 10, effects: [{ block: "dmg.direct", amount: 60 }] }],
          },
        },
      ],
    };
    assert.equal(validateBuild(validReq).ok, true);
    assert.equal(!("reason" in normaliseBuild(live.ctx.rules, validReq)), true);
    client.cmd({ type: "commit", build: validReq });
    await stepWindows(2);
    assert.equal(live.world.players[0].revision, 1, "valid build should commit cleanly over WS");
  } finally {
    client.close();
    await server.close();
  }
});
