// A script's price preview must be the price the rules core charges, in team modes too. Control is priced for
// what the allies add on a held target, so the price of a stun depends on the team size; a host that previews
// without it quotes too little in a 4v4, the purchase is refused, and a bot that trusts its preview stops buying
// (found in balance round 1: the stun build won 1 of 72 District matches for that reason).
import assert from "node:assert/strict";
import { test } from "node:test";
import { BUILDS } from "@cyberlane/botclient";
import { createScriptHost } from "@cyberlane/script-host";
import { buildPlayerView, createContext, createWorld, quoteBuild, teamName } from "@cyberlane/sim";
import type { ProgramDef } from "@cyberlane/sim";
import { loadContent } from "../src/content.ts";
import { previewFor } from "../src/search/setup.ts";
import { runScriptMatch, teamOf } from "../src/scripts.ts";

function stunOf(): ProgramDef {
  for (const step of BUILDS.burst.opening) if ("program" in step && step.program.id === "lock") return step.program;
  throw new Error("the registered stun Program is gone");
}

async function scriptPrice(mapId: string, modeId: string): Promise<number> {
  const content = loadContent(mapId, modeId);
  const ctx = createContext(content.map, content.balance, content.mode, content.pricing);
  const world = createWorld(ctx, 1);
  const log: string[] = [];
  const host = await createScriptHost({
    package: {
      manifest: { name: "probe", api: 1, automation: "full", modules: [] },
      files: {
        "main.lua": `
          local cl = require("cyberlane")
          function on_window(view)
            print(tostring(cl.price({ augments = {}, programs = { cl.init.params.stun } })))
          end
        `,
      },
    },
    params: { stun: stunOf() },
    init: { seat: 0, team: teamName(0), slot: 0, teamSize: ctx.teamSize, tickRate: ctx.rules.tickRate, windowTicks: ctx.windowTicks, map: content.map, balance: ctx.balance, mode: content.mode, pricing: content.pricing },
    onLog: (line) => log.push(line),
  });
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  host.onWindow(buildPlayerView(ctx, world, 0));
  assert.equal(log.length, 1, log.join(" | "));
  // What the rules core would charge the same seat for the same build.
  const quote = quoteBuild(ctx, world, 0, { augments: {}, programs: [stunOf()] });
  assert.equal(Number(log[0]), quote.price, `${modeId}: the script previews ${log[0]}, the rules core charges ${quote.price}`);
  return Number(log[0]);
}

test("price preview of a script: equal to the rules core's price in a duel and in a 4v4, where a stun costs more", async () => {
  const duel = await scriptPrice("backstreet", "1v1");
  const team = await scriptPrice("district", "4v4");
  assert.equal(duel, previewFor("backstreet", "1v1").price({ augments: {}, programs: [stunOf()] }));
  assert.equal(team, previewFor("district", "4v4").price({ augments: {}, programs: [stunOf()] }));
  assert.ok(team > duel, `a stun in a team of four (${team}) costs more than in a duel (${duel})`);
});

test("district: a team of the stun script buys through a match without a refused purchase", async () => {
  // Eight minutes: since balance round 2 the seat with the least income has the stun after six and before eight.
  const content = loadContent("district", "4v4");
  // Nine minutes since M5 (it was six): a script shops on a trip home or while dead, and with camps chosen by worth
  // and objectives to play, one seat of seeds 1 to 3 holds the Credits for the stun at minute six without having
  // been home yet. At nine minutes all four own it in all three seeds. No purchase is refused either way.
  const { summary, scripts } = await runScriptMatch(content, { seed: 1, roster: teamOf(content, "lua:bot-lockdown"), rosterB: teamOf(content, "lua:bot-baseline"), maxMinutes: 9 });
  const refused = scripts.flatMap((s) => s.log.concat(s.logTail)).filter((line) => line.includes("purchase refused"));
  assert.deepEqual(refused, []);
  for (const p of summary.players.filter((x) => x.team === "A")) assert.ok(p.programs.includes("lock"), `seat ${p.seat} owns the stun: ${p.programs.join(",")}`);
});
