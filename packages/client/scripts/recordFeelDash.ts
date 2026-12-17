import { writeFileSync } from "node:fs";
import { join } from "node:path";
import { BUILDS } from "@cyberlane/botclient";
import { commitBuild, getEntity, ORDER_NONE, castProgram, type Entity, type MatchContext, type World } from "@cyberlane/sim";
import { sleep, type Tab } from "./cdp.ts";
import type { SceneRecorder } from "./soundCapture.ts";
import { beginContactAudit, endContactAudit } from "./recordFeelAudit.ts";

type Match = { world: World; ctx: MatchContext };

export async function recordDash(tab: Tab, recorder: SceneRecorder, out: string,
  stage: <T>(label: string, fn: (match: Match) => T) => Promise<T>,
  put: (entity: Entity, x: number, y: number) => void, stand: (fn: ((match: Match) => void) | null) => void) {
  const game = "window.__cyber.game()";
  const seat = await tab.eval<number>(game + ".match.seat");
  const roster = await tab.eval<{ name: string }[]>(game + ".match.roster");
  const setup = await stage("equip the normal Assassin opening", ({ ctx, world }) => {
    const local = world.players[seat];
    const player = world.players.find(p => p.team !== local.team && /assassin/i.test(roster[p.seat].name))
      ?? world.players.find(p => p.team !== local.team)!;
    const caster = getEntity(world, player.entityId)!;
    const victim = getEntity(world, local.entityId)!;
    const item = BUILDS.assassin.opening.find(item => "program" in item && item.program.id === "lunge");
    if (!item || !("program" in item)) throw Error("Missing Lunge");
    const spawn = ctx.bases[player.team].spawns[player.slot];
    put(caster, spawn.x, spawn.y);
    player.credits = 100000;
    const quote = commitBuild(ctx, world, player.seat, { augments: {}, programs: [item.program] });
    if (!quote.ok) throw Error("Assassin build refused: " + quote.reason);
    const ps = player.programs.find(p => p.prog.id === "lunge")!;
    ps.charges = 0;
    caster.en = caster.enMax;
    const pin = () => {
      put(victim, 117.5, 26);
      put(caster, 123, 26);
      victim.order = caster.order = ORDER_NONE;
      caster.atkReadyTick = victim.atkReadyTick = world.tick + 60;
    };
    pin();
    stand(pin);
    return { seat: player.seat, victim: victim.id };
  });
  await tab.eval(game + ".debugCamera(120,26,24)");
  await sleep(1400);
  await beginContactAudit(tab, "dash");
  await recorder.begin("dash");
  await sleep(850);
  await stage("cast Lunge", ({ ctx, world }) => {
    const player = world.players[setup.seat], target = getEntity(world, setup.victim)!;
    const state = player.programs.find(p => p.prog.id === "lunge")!;
    state.charges = state.prog.maxCharges;
    getEntity(world, player.entityId)!.en = getEntity(world, player.entityId)!.enMax;
    stand(() => put(target, 117.5, 26));
    const refused = castProgram({ ctx, world }, setup.seat, { program: "lunge", target: target.alias[player.team] });
    if (refused) throw Error("Lunge refused: " + refused);
  });
  await sleep(1600);
  stand(null);
  await recorder.finish("dash", "Assassin Lunge against the local Operative");
  const audit = await endContactAudit(tab) as { contacts: {program?: string; ownTarget: boolean; sourceDistance: number}[] };
  writeFileSync(join(out, "dash-frames.json"), JSON.stringify({ startMs: recorder.startMs, audit }, null, 2));
  if (!audit.contacts.some(c => c.program === "lunge" && c.ownTarget && c.sourceDistance <= 1.3))
    throw Error("No visible Lunge contact at the local body");
}
