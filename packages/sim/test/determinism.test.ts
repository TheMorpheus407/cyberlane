import assert from "node:assert/strict";
import { test } from "node:test";
import { hashWorld, resubmitEnvelope, step, submitCommand } from "../src/index.ts";
import type { Command, CommandEnvelope } from "../src/index.ts";
import { loadMap, scene } from "./helpers.ts";
import type { Scene } from "./helpers.ts";

/** A fixed script of commands: every seat walks about, attacks what it is told, and shops. */
function script(s: Scene, window: number, seat: number): Command[] {
  const k = (window * 7 + seat * 13) % 40;
  if (window % 20 === seat) {
    const team = s.world.players[seat].team;
    const x = team === 0 ? 20 + k : 60 - k;
    return [{ type: "move", x, y: 16 + (k % 9) }];
  }
  if (window % 50 === 10 + seat) return [{ type: "commit", build: { augments: { weapon: 1 + Math.floor(window / 400) } } }];
  if (window % 33 === seat) return [{ type: "attack", target: 1 + (k % 14), allowOwn: k % 2 === 0 }];
  return [];
}

function play(windows: number, record?: CommandEnvelope[][]): { hashes: string[]; scene: Scene } {
  const s = scene({ waves: true, armedStructures: true });
  const hashes: string[] = [];
  for (let w = 0; w < windows; w++) {
    hashes.push(hashWorld(s.world));
    const envelopes: CommandEnvelope[] = [];
    for (let seat = 0; seat < s.ctx.seats; seat++) {
      for (const cmd of script(s, w, seat)) {
        const env = submitCommand(s.ctx, s.world, seat, cmd);
        if (env) envelopes.push(env);
      }
    }
    record?.push(envelopes);
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
  hashes.push(hashWorld(s.world));
  return { hashes, scene: s };
}

test("determinism: the same commands give the same state hash at every window boundary", () => {
  const a = play(1500);
  const b = play(1500);
  assert.deepEqual(a.hashes, b.hashes);
  assert.ok(new Set(a.hashes).size > 1400, "and the state does change from window to window");
  assert.ok(a.scene.world.lanes[0].wavesSpawned >= 4 && a.scene.world.players.some((p) => p.spent > 0), "the script exercised waves and the shop");
});

test("determinism: replaying the recorded envelopes reproduces every hash", () => {
  const record: CommandEnvelope[][] = [];
  const original = play(900, record);
  const s = scene({ waves: true, armedStructures: true });
  for (let w = 0; w < record.length; w++) {
    assert.equal(hashWorld(s.world), original.hashes[w], `window ${w}`);
    // Through JSON, as a log on disk would be.
    for (const env of JSON.parse(JSON.stringify(record[w])) as CommandEnvelope[]) resubmitEnvelope(s.ctx, s.world, env);
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
  assert.equal(hashWorld(s.world), original.hashes[record.length]);
});

test("determinism: one changed command changes the hashes from its window on", () => {
  const record: CommandEnvelope[][] = [];
  const original = play(300, record);
  const s = scene({ waves: true, armedStructures: true });
  let diverged = -1;
  for (let w = 0; w < record.length; w++) {
    if (hashWorld(s.world) !== original.hashes[w] && diverged < 0) diverged = w;
    for (const env of record[w]) {
      const cmd = w === 100 && env.cmd.type === "move" ? { ...env.cmd, x: env.cmd.x + 0.001 } : env.cmd;
      resubmitEnvelope(s.ctx, s.world, { ...env, cmd });
    }
    if (w === 100 && record[w].length === 0) resubmitEnvelope(s.ctx, s.world, { seat: 0, seq: 999, window: w, cmd: { type: "move", x: 33, y: 21 } });
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
  assert.ok(diverged === 100 || diverged === 101, `hashes differ from window ${diverged}`);
});

test("determinism: a full District world steps identically twice", () => {
  const run = (): string => {
    const s = scene({ map: loadMap("district"), teamSize: 4, waves: true, armedStructures: true });
    for (let i = 0; i < 30 * 60 * 3; i++) step(s.ctx, s.world);
    return hashWorld(s.world);
  };
  assert.equal(run(), run());
});

test("determinism: the rules core uses no clock, no random source and no forbidden math", async () => {
  const { readFileSync } = await import("node:fs");
  const { join, dirname } = await import("node:path");
  const { fileURLToPath } = await import("node:url");
  const root = join(dirname(fileURLToPath(import.meta.url)), "..", "src");
  // The M1 files by name, so that none of them can silently leave the scan ...
  const known = [
    "context.ts", "types.ts", "index.ts",
    "content/data.ts", "content/rules.ts",
    "math/hash.ts", "math/prng.ts",
    "world/entity.ts", "world/grid.ts", "world/pathfind.ts", "world/spatial.ts", "world/world.ts",
    "systems/combat.ts", "systems/commands.ts", "systems/damage.ts", "systems/death.ts", "systems/drones.ts",
    "systems/economy.ts", "systems/events.ts", "systems/hashState.ts", "systems/jungle.ts", "systems/movement.ts",
    "systems/orders.ts", "systems/respawn.ts", "systems/step.ts", "systems/structures.ts", "systems/targeting.ts",
    "systems/transaction.ts", "systems/vision.ts",
    "view/view.ts",
  ];
  // ... and every other source file of the core that exists (Programs, pricing, whatever comes later).
  // readdirSync is not in packages/node-min.d.ts, which this package does not own; it is typed here.
  const fs = (await import("node:fs")) as unknown as { readdirSync(path: string, options: { recursive: boolean }): string[] };
  const files = fs
    .readdirSync(root, { recursive: true })
    .map((f) => String(f).split("\\").join("/"))
    .filter((f) => f.endsWith(".ts"))
    .sort();
  for (const f of known) assert.ok(files.includes(f), `${f} is part of the scan`);
  for (const f of ["programs/runtime.ts", "programs/status.ts", "programs/objects.ts", "programs/validate.ts", "programs/blocks/del.ts", "pricing/price.ts", "math/trig.ts"]) {
    assert.ok(files.includes(f), `${f} is part of the scan`);
  }
  assert.ok(files.length >= 50, `${files.length} source files scanned`);
  const allowed = new Set(["sqrt", "abs", "min", "max", "floor", "round", "ceil", "imul"]);
  for (const file of files) {
    const text = readFileSync(join(root, file), "utf8");
    assert.ok(!/Math\.random|Date\.|performance\.|setTimeout|setInterval|process\.|require\(|from "node:/.test(text), `${file}: no clock, randomness or I/O`);
    for (const m of text.matchAll(/Math\.([a-zA-Z0-9]+)/g)) {
      assert.ok(allowed.has(m[1]), `${file}: Math.${m[1]} is not on the list of exact operations`);
    }
    assert.ok(!/\*\*/.test(text.replace(/\/\*\*[\s\S]*?\*\//g, "")), `${file}: no exponent operator`);
  }
});
