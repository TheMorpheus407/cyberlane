import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { applyDamage, createDrone, dropPickup, getEntity } from "@cyberlane/sim";
import { innateUplinkDef } from "../src/programs/model.ts";
import { sleep } from "./cdp.ts";

export interface StageMatch {
  ctx: MatchContext;
  world: World;
}

interface HudReview {
  page: {
    eval<T>(expression: string): Promise<T>;
    waitFor(expression: string, ms: number, label: string): Promise<boolean>;
    clickEl(selector: string): Promise<boolean>;
    key(code: string, key: string, keyCode: number): Promise<void>;
    mouse(type: "mouseMoved", x: number, y: number): Promise<void>;
  };
  shot(name: string): Promise<void>;
  stage<T>(label: string, setup: (match: StageMatch) => T): Promise<T>;
  hold(setup: ((match: StageMatch) => void) | null): void;
  cam(x: number, y: number): Promise<void>;
  put(entity: Entity, x: number, y: number): void;
  self(match: StageMatch): Entity;
  op(match: StageMatch, seat: number): Entity;
  width: number;
  height: number;
  roster: readonly { seat: number; team: "A" | "B" }[];
  mine: "A" | "B";
  scriptExpected: boolean;
}

export async function captureHudStates(review: HudReview) {
  const { page, shot, stage, hold, cam, put, self, op, width, height, roster, mine, scriptExpected } = review;
  const myTeam = mine === "A" ? 0 : 1;
  const fwd = mine === "A" ? 1 : -1;
  const expect = async (expression: string, state: string, timeout = 4500): Promise<void> => {
    if (!await page.waitFor(expression, timeout, state)) throw new Error(`HUD state missing: ${state}`);
  };
  const chip = await page.eval<boolean>(`!!document.querySelector(".hud-script:not(.hidden) .hud-script-chip")`);
  if (chip !== scriptExpected) throw new Error("Unexpected script chip visibility");
  await expect(`(() => {
    const operative = document.querySelector(".hud-operative-face .hud-portrait");
    const roster = [...document.querySelectorAll(".hud-team-face .hud-portrait")];
    return operative && roster.length > 0 && [operative, ...roster].every((image) =>
      image.complete && image.naturalWidth > 0 && image.classList.contains("is-face")
      && image.offsetWidth > image.parentElement.clientWidth && image.offsetHeight > image.parentElement.clientHeight);
  })()`, "cropped splash portraits");
  const layout = await page.eval<{ separate: boolean; centerFree: boolean }>(`(() => {
    const rect = (s) => document.querySelector(s).getBoundingClientRect();
    const left = rect(".hud-operative"), programs = rect(".hud-programs"), map = rect(".hud-map");
    const top = rect(".hud-top"), tools = rect(".hud-tools");
    return {
      separate: left.right < programs.left && programs.right < map.left && top.right < tools.left,
      centerFree: document.elementFromPoint(innerWidth / 2, innerHeight / 2)?.matches(".game-canvas") === true,
    };
  })()`);
  if (!layout.separate || !layout.centerFree) throw new Error(`HUD areas overlap at ${width} × ${height}: ${JSON.stringify(layout)}`);
  if (chip) {
    await page.clickEl(".hud-script-chip");
    await page.key("KeyX", "x", 88);
    await expect(`document.querySelector(".hud-script[data-state='paused'] .script-panel:not(.hidden)")`, "paused script panel", 2500);
    await shot("20-script-paused");
    await page.key("KeyX", "x", 88);
    await page.clickEl(".hud-script-chip");
  }
  await page.clickEl(".hud-help-button");
  await shot("21-controls");
  await page.key("Escape", "Escape", 27);
  await page.clickEl('.hud-tool[aria-label^="Settings"]');
  await shot("22-settings");
  await page.key("Escape", "Escape", 27);

  const fight = { x: 120, y: 125 };
  const rival = roster.find((entry) => entry.team !== mine)?.seat ?? 1;
  const droneId = await stage("HUD combat: opponents and Drones by the lower lane, a timed buff, spent resources and an empty Uplink charge", (m) => {
    const me = self(m);
    const opponent = op(m, rival);
    put(me, fight.x - fwd * 3.3, fight.y + 1.4);
    put(opponent, fight.x + fwd * 3.5, fight.y - .4);
    me.hp = me.maxHp * .65;
    me.bw = me.bwMax * .54;
    me.en = me.enMax * .72;
    // Screenshot capture can take longer than the first recharge on a busy GPU.
    const innateId = innateUplinkDef(m.ctx.balance)?.id;
    const uplink = m.world.players[me.seat].programs.find(program => program.prog.id === innateId);
    if (!uplink) throw new Error("The HUD combat setup requires an innate Uplink");
    uplink.charges = 0;
    uplink.fill = 0;
    dropPickup(m.ctx, m.world, "BITE", me.x, me.y, 0, -1);
    for (const team of [0, 1] as const) {
      const direction = team === 0 ? -1 : 1;
      createDrone(m.ctx, m.world, team, 1, "melee", fight.x + direction * 2, fight.y - 1);
      createDrone(m.ctx, m.world, team, 1, "ranged", fight.x + direction * 5, fight.y - 1.8);
    }
    return createDrone(m.ctx, m.world, (1 - myTeam) as 0 | 1, 1, "melee", fight.x + fwd, fight.y + 1).id;
  });
  await cam(fight.x, fight.y);
  await expect('document.querySelector(".abar-uplink.lock-noCharge")', "spent Uplink charge");
  await page.mouse("mouseMoved", width * .54, height * .45);
  await page.key("KeyB", "b", 66);
  await expect(`document.querySelector(".hud-toast.show")?.textContent?.includes("No charge")`, "Program message", 2500);
  await shot("23-combat-message");
  hold((m) => {
    const me = self(m);
    if (me.alive && me.hp < me.maxHp * .45) me.hp = me.maxHp * .45;
  });

  const damage = (m: StageMatch, attacker: Entity, target: Entity, amount: number) => {
    applyDamage(m.ctx, m.world, target, {
      targetId: target.id, amount, type: "kinetic", sourceKind: "basicAttack", attackerId: attacker.id,
      attackerTeam: attacker.team, attackerSeat: attacker.seat, programId: null, tick: m.world.tick,
    });
  };
  await stage("HUD event: a last hit near the Operative and the first enemy Node goes down", (m) => {
    const me = self(m);
    const drone = getEntity(m.world, droneId);
    const node = m.world.structures.find((structure) => structure.team !== myTeam && structure.subtype === "outer");
    if (node) {
      node.vulnerable = true;
      damage(m, me, node, node.hp + 5000);
    }
    if (drone) damage(m, me, drone, drone.hp + 5000);
  });
  await expect(`document.querySelector(".hud-banner.show")?.textContent?.includes("First Node down")`, "first Node banner");
  await expect(`document.querySelector(".float.gold")`, "world Credit feedback", 1500);
  await shot("24-first-node");

  await stage("HUD objectives: an enemy Gate goes down and its Core opens", (m) => {
    const gate = m.world.structures.find((structure) => structure.team !== myTeam && structure.subtype === "gate");
    if (!gate) return;
    gate.vulnerable = true;
    damage(m, self(m), gate, gate.hp + 5000);
  });
  await expect(`document.querySelector(".hud-banner.show")?.textContent?.includes("Gate down")`, "Gate banner", 6500);
  await shot("27-gate-down");
  await expect(`document.querySelector(".hud-banner.show")?.textContent?.includes("Core open")`, "Core banner", 6500);
  await shot("28-core-open");

  hold(null);
  await stage("HUD recap: the rival takes the own Operative offline", (m) => {
    const me = self(m);
    const opponent = op(m, rival);
    const instance = {
      targetId: me.id, attackerId: opponent.id, attackerTeam: opponent.team, attackerSeat: opponent.seat,
      programId: null, tick: m.world.tick, sourceKind: "basicAttack",
    } as const;
    m.world.damageQueue.push(
      { ...instance, type: "kinetic", amount: 65 },
      { ...instance, type: "override", amount: Math.max(1, me.hp - 50) },
    );
  });
  await expect(`document.querySelector(".recap:not(.hidden)")`, "damage recap");
  await sleep(500);
  await shot("25-damage-recap");
  await stage("HUD result: the enemy Core falls", (m) => {
    const core = m.world.structures.find((structure) => structure.team !== myTeam && structure.subtype === "core");
    if (!core) return;
    core.vulnerable = true;
    damage(m, self(m), core, core.hp + 5000);
  });
  await expect(`document.querySelector(".hud-result")`, "match result");
  await shot("26-result");
  await page.clickEl(".hud-result-details summary");
  await expect(`document.querySelector(".hud-result-details[open] .board-player")`, "result scoreboard");
  await shot("29-result-scoreboard");
  return { width, height, scriptChip: chip, ...layout };
}
