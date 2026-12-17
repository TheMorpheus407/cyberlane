// Loading without a file: a missing or broken figure stays a placeholder body and a missing sound stays silent,
// each said once in the console, nothing waits for them and nothing retries; the URL lists of the build point into
// art/ (no copies in the client).
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import * as THREE from "three";
import table from "../../../art/models/operatives/operatives_table.json" with { type: "json" };
import { SoundBank } from "../src/audio/bank.ts";
import type { FigureTable } from "../src/game/figures.ts";
import { FigureLibrary } from "../src/game/figures.ts";
import { UnitLayer } from "../src/game/units.ts";

const here = dirname(fileURLToPath(import.meta.url));

test("a figure whose file is missing: one console line, the placeholder stays, no second fetch", async () => {
  const warnings: string[] = [];
  let fetches = 0;
  const lib = new FigureLibrary({
    table: table as unknown as FigureTable,
    urls: { lux: "/assets/lux.glb", hush: "/assets/hush.glb" },
    load: async (url) => {
      fetches++;
      throw new Error(`404 for ${url}`);
    },
    warn: (l) => warnings.push(l),
  });
  assert.equal(await lib.request("lux"), null);
  assert.equal(await lib.request("lux"), null);
  assert.equal(lib.state("lux"), "failed");
  assert.equal(fetches, 1, "a failed figure is not fetched again");
  assert.equal(warnings.length, 1);
  assert.match(warnings[0], /lux.*unavailable.*placeholder/);
  assert.equal(lib.create("lux", 0xff4f9a), null, "no figure: the caller draws the placeholder");
  // A figure that has no file at all fails the same way, without a fetch.
  assert.equal(await lib.request("oma"), null);
  assert.equal(fetches, 1);
  assert.equal(warnings.length, 2);
  assert.deepEqual(lib.report().lux, { state: "failed", reason: "404 for /assets/lux.glb" });
});

test("the unit layer draws a placeholder body for an Operative whose figure failed, and the match goes on", async () => {
  const lib = new FigureLibrary({
    table: table as unknown as FigureTable,
    urls: { lux: "/assets/lux.glb" },
    load: async () => {
      throw new Error("404");
    },
    warn: () => {},
  });
  const scene = new THREE.Scene();
  const balance = JSON.parse(readFileSync(join(here, "../../../content/balance.json"), "utf8"));
  const layer = new UnitLayer(scene, balance, null, {
    lib,
    figureOf: () => "lux",
    state: (_e, speed) => ({ alive: true, speed, stunned: false, channel: null, victory: false }),
  });
  const e = {
    id: 7,
    kind: "operative" as const,
    subtype: "",
    team: "A" as const,
    x: 10,
    y: 10,
    radius: 0.5,
    integrity: 600,
    maxIntegrity: 600,
    seat: 0,
    lane: null,
    targetId: null,
    sourceId: null,
    inert: false, buffs: [], expiresIn: 0, detects: false, attackCharge: 0,
    shield: 0,
    moveSpeed: 5,
    effects: [],
    disabled: false,
    rooted: false,
    casting: null,
    vx: 0,
    vy: 0,
    rangeLeft: 0,
    program: null,
    vision: 0,
    hidden: false,
  };
  layer.sync([{ e, x: 10, y: 10, dx: 0, dy: 0 }], 7, 1 / 60, 1);
  await lib.request("lux");
  for (let i = 0; i < 5; i++) layer.sync([{ e, x: 10 + i * 0.1, y: 10, dx: 1, dy: 0 }], 7, 1 / 60, 1 + i / 60);
  const v = layer.visuals.get(7);
  assert.ok(v, "the Operative is drawn");
  assert.equal(v.figure, null);
  assert.ok((v.body as THREE.Mesh).isMesh, "as the placeholder body");
  assert.equal(layer.figureFrame.placeholders, 1);
  // Triggers on a placeholder do nothing harmful.
  layer.attackStart(7, null);
  layer.castStart(7, "cast_point", 0.2);
  layer.hit(7);
  layer.kill(7);
  layer.dispose();
});

test("a sound that cannot be fetched or decoded: silent, one console line, fetched once", async () => {
  const warnings: string[] = [];
  let fetches = 0;
  const bank = new SoundBank<string>({
    urls: { kinetic_hit: "/a/kinetic_hit.ogg", tech_hit: "/a/tech_hit.ogg", broken: "/a/broken.ogg" },
    group: () => "sfx",
    fetchBytes: async (url) => {
      fetches++;
      if (url.includes("kinetic")) throw new Error("HTTP 404");
      return new ArrayBuffer(16);
    },
    warn: (l) => warnings.push(l),
  });
  // Before the first input there is no decoder: the bytes are fetched, nothing is decoded yet.
  assert.equal(await bank.load("tech_hit"), null);
  bank.setDecoder(async (b) => {
    if (b.byteLength !== 16) throw new Error("bad");
    return "decoded";
  });
  assert.equal(await bank.load("tech_hit"), "decoded");
  assert.equal(bank.get("tech_hit"), "decoded");
  assert.equal(await bank.load("kinetic_hit"), null);
  assert.equal(await bank.load("kinetic_hit"), null);
  assert.equal(bank.get("kinetic_hit"), null);
  assert.equal(await bank.load("not_in_the_list"), null);
  assert.equal(fetches, 2, "tech_hit once, kinetic_hit once, nothing for a sound without a file");
  assert.equal(warnings.length, 2);
  assert.match(warnings[0], /kinetic_hit.*unavailable/);
  assert.deepEqual(bank.stats.failed, ["kinetic_hit", "not_in_the_list"]);
  assert.equal(bank.stats.bytes.sfx, 16);
});

test("the client's asset lists point into art/ and nothing of art/ is copied into the client", () => {
  const src = readFileSync(join(here, "../src/assets.ts"), "utf8");
  for (const dir of ["art/models/operatives", "art/audio/sfx", "art/audio/music", "art/audio/voices"]) assert.ok(src.includes(`../../../${dir}/`), dir);
  const vite = readFileSync(join(here, "../vite.config.ts"), "utf8");
  assert.ok(vite.includes("portraitsPlugin"), "portraits are cut at build time, not stored");
});
