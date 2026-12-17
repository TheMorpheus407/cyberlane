import assert from "node:assert/strict";
import { test } from "node:test";
import { operative, run } from "../helpers.ts";
import { A, active, cast, duel, equip, programState, total } from "../programs.ts";

test("st.boost resolver: accelerates recharge sources and resource regeneration when active or standing", () => {
  const s = duel(10);
  const chargeProg = active("zap", [{ block: "del.target_enemy", range: 8, effects: [{ block: "dmg.direct", amount: 50 }] }], {
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] },
  });
  const boostProg = {
    id: "oc",
    name: "Overclock",
    root: {
      block: "act.passive",
      standing: [
        { block: "st.boost", stat: "recharge", amount: 1 },
        { block: "st.boost", stat: "resourceRegen", amount: 1 },
      ],
    },
  };
  equip(s, A, [chargeProg, boostProg]);
  programState(s, A, "zap").charges = 0;
  programState(s, A, "zap").fill = 0;
  const a = operative(s, A);
  a.bw = 0;
  // With +100% recharge speed, a 10 s charge fills in 5 s (150 ticks after the standing effect resolves on tick 1).
  run(s, 151);
  assert.equal(programState(s, A, "zap").charges, 1, "10 s recharge completes in 5 s at +100% recharge boost");
  // Base bandwidth regen is 3/s; +100% -> 6/s -> ~30 bandwidth in 5 s (outside base).
  assert.ok(a.bw > 25, `bandwidth regenerated at boosted rate (got ${a.bw})`);

  // Timed active cast version also applies and expires.
  const s2 = duel(10);
  const timedBoost = active("surge", [{ block: "st.boost", stat: "recharge", amount: 0.5, seconds: 2 }], {
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] },
  });
  equip(s2, A, [chargeProg, timedBoost]);
  programState(s2, A, "zap").charges = 0;
  programState(s2, A, "zap").fill = 0;
  programState(s2, A, "surge").charges = 1;
  cast(s2, A, "surge");
  run(s2, 120);
  assert.ok(programState(s2, A, "zap").fill > 0.45, `timed boost sped up fill (got ${programState(s2, A, "zap").fill})`);
});

test("st.boost price: scales with boost amount, duration and build Programs that use charges", () => {
  const regenLow = { id: "r1", root: { block: "act.passive", standing: [{ block: "st.boost", stat: "resourceRegen", amount: 0.5 }] } };
  const regenHigh = { id: "r2", root: { block: "act.passive", standing: [{ block: "st.boost", stat: "resourceRegen", amount: 1.5 }] } };
  assert.ok(total([regenHigh]) > total([regenLow]), "stronger resourceRegen boost costs more");

  const rchSolo = { id: "b1", root: { block: "act.passive", standing: [{ block: "st.boost", stat: "recharge", amount: 0.5 }] } };
  const rchStrong = { id: "b2", root: { block: "act.passive", standing: [{ block: "st.boost", stat: "recharge", amount: 1.5 }] } };
  assert.ok(total([rchStrong]) > total([rchSolo]), "stronger recharge boost costs more");

  const nuke = active("nuke", [{ block: "del.target_enemy", range: 8, effects: [{ block: "dmg.direct", amount: 120 }] }], {
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 8 }] },
  });
  const synergyDelta = total([nuke, rchSolo]) - total([nuke]) - total([rchSolo]);
  assert.ok(synergyDelta > 0, `recharge boost costs extra with charged Programs (synergy ${synergyDelta})`);
});
