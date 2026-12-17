// The home area: the place to regenerate lies behind the Core, and the Core stands in front, where it can be
// attacked while defenders live. On the played maps the Core stands at the plaza's front and
// the home area (healing, shop, sortie) is a disc around the spawn pads behind it.
import assert from "node:assert/strict";
import { test } from "node:test";
import { inOwnBase } from "../src/index.ts";
import { loadBalance, loadMap, operative, place, run, scene, structure } from "./helpers.ts";

const MAPS: [string, number][] = [
  ["district", 4],
  ["backstreet", 2],
];

for (const [id, teamSize] of MAPS) {
  test(`home area (${id}): the Core stands in front of it, out of every basic attack's reach from inside`, () => {
    const map = loadMap(id);
    const balance = loadBalance();
    const coreRadius = balance.structures.core.radius;
    const range = balance.operative.attack.range;
    // The longest basic attack that can be bought, with the attacker's own body.
    const longest = range + balance.augments.attackRange.perLevel * balance.augments.attackRange.maxLevel + balance.operative.radius;
    for (const b of map.bases) {
      const home = b.home;
      assert.ok(home, "a played map names its home area");
      const core = map.structures.find((s) => s.kind === "core" && s.team === b.team);
      assert.ok(core, "the base has a Core");
      const dx = core.x - home.x;
      const dy = core.y - home.y;
      const gap = Math.sqrt(dx * dx + dy * dy) - home.r;
      assert.equal(gap, 13, "13 m from the home area's edge to the Core's centre");
      assert.ok(Math.hypot(home.x - b.x, home.y - b.y) + home.r <= b.r, "the home area lies inside the plaza");
      assert.ok(Math.hypot(core.x - b.x, core.y - b.y) + coreRadius < b.r, "the Core stands on the plaza");
      for (const p of b.spawns) assert.ok(Math.hypot(p.x - home.x, p.y - home.y) < home.r, "every spawn pad lies in the home area");
      // An attacker with the plain range who hits the Core from its lane side (the half that faces away from the
      // home area) stands farther from the home area than the longest basic attack reaches.
      const ux = dx / (gap + home.r);
      const uy = dy / (gap + home.r);
      const reach = coreRadius + range;
      for (const side of [-1, -0.5, 0, 0.5, 1]) {
        const along = Math.sqrt(1 - side * side);
        const x = core.x + (ux * along - uy * side) * reach;
        const y = core.y + (uy * along + ux * side) * reach;
        const away = Math.hypot(x - home.x, y - home.y) - home.r;
        assert.ok(away > longest, `an attacker at ${x.toFixed(1)}/${y.toFixed(1)} is ${away.toFixed(1)} m from the home area, the longest basic attack is ${longest} m`);
      }
    }
    // Both bases alike: team B's is team A's mirrored left to right.
    const [a, bb] = map.bases;
    assert.equal(bb.home?.x, map.width - (a.home?.x ?? 0));
    assert.equal(bb.home?.y, a.home?.y);
    assert.equal(bb.home?.r, a.home?.r);
  });

  test(`home area (${id}): an Operative at its Core is not healed by the base, one in the home area is`, () => {
    const s = scene({ map: loadMap(id), teamSize });
    const hz = s.ctx.rules.tickRate;
    for (const seat of [0, teamSize]) {
      const e = operative(s, seat);
      const team = seat === 0 ? "A" : "B";
      const core = structure(s, `${team}.core`);
      const spawn = s.ctx.bases[e.team].spawns[0];
      const towardsHome = spawn.x < core.x ? -1 : 1;
      // Beside the Core, on the side of the home area: where a defender stood and was healed before.
      place(s, e, core.x + towardsHome * (core.radius + 2), core.y);
      assert.equal(inOwnBase(s.ctx, e), false, "the Core is outside the home area");
      e.hp = e.maxHp / 2;
      run(s, hz);
      assert.ok(Math.abs(e.hp - (e.maxHp / 2 + e.regen * hz)) < 1e-6, "one second at the Core gives the body's own regeneration and nothing more");
      place(s, e, spawn.x, spawn.y);
      assert.equal(inOwnBase(s.ctx, e), true, "the spawn pad is in the home area");
      e.hp = e.maxHp / 2;
      run(s, hz);
      const gained = e.hp - e.maxHp / 2;
      assert.ok(Math.abs(gained - (e.regen * hz + e.maxHp * s.ctx.rules.baseRegenPerTick * hz)) < 1e-6, "one second in the home area gives the base's share on top");
    }
  });
}
