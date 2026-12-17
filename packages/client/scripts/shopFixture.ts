import { commitBuild, createPreview, type BuildRequest, type CatalogueStep, type Preview } from "@cyberlane/sim";
import type { StageMatch } from "./lookHud.ts";

export function deepShopBuild(preview: Preview): BuildRequest {
  let build: BuildRequest = { augments: { weapon: 1, fireRate: 1 }, programs: [] };
  const apply = (id: string) => {
    const step = preview.findStep(build, id);
    if (!step) throw new Error(`Missing shop fixture step ${id}`);
    build = step.build;
  };
  const first = (test: (step: CatalogueStep) => boolean) => {
    const step = preview.programCatalogue(build, "needle")?.steps.find(test);
    if (!step) throw new Error("No matching deep-build fixture step");
    apply(step.id);
    return step;
  };
  for (const id of ["contact", "needle", "splitfire", "chargedarc"]) apply(`add:${id}`);
  apply("prog:needle:root.do[0]:shape:del.target_enemy");
  apply("prog:needle:root:act:act.channel");
  for (const source of ["rch.hit", "rch.distance"]) apply(`prog:needle:root.charges:sources:add:${source}`);
  for (const block of ["cc.slow", "vis.reveal", "def.shield"]) first(s => s.kind === "blockAdd" && s.block === block);
  for (const block of ["dmg.direct", "cc.slow", "vis.reveal", "def.shield"]) {
    const value = first(s => s.block === block && s.kind === "scaling" && s.direction === "up" && s.scaleStat === "fireRate");
    // Needle's Damage already scales with Compute. Leave its third scaling slot available for the drawer.
    if (block !== "dmg.direct") {
      first(s => s.path === value.path && s.scalesParam === value.scalesParam && s.direction === "up" && s.scaleStat === "attackRange");
    }
  }
  return build;
}

export function installShopFixture(m: StageMatch, seat: number, build: BuildRequest, locked = false) {
  const player = m.world.players[seat];
  player.credits = 100000;
  player.usedLocks.length = 0;
  const result = commitBuild(m.ctx, m.world, seat, build);
  if (!result.ok) throw new Error(`Fixture rejected: ${result.reason} ${result.errors.join(", ")}`);
  if (locked) {
    const prog = player.programs.find(p => p.prog.id === "contact")!.prog;
    player.usedLocks.push({ prog, until: m.world.tick + m.ctx.rules.credits.usedProgramLockTicks, augments: { ...build.augments } });
  }
  player.credits = locked ? 3027 : 100000;
  return player.revision;
}

export function fixturePreview({ ctx }: StageMatch) {
  return createPreview(ctx.balance, ctx.pricingData, ctx.windowTicks, ctx.teamSize);
}
