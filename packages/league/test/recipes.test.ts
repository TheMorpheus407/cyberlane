// The recipe probe and the build comparison: the examples are valid and priced, every recipe of the survey is
// either rebuilt or listed with what is missing, no name from another game is in the game's content, and the
// comparison plays builds against each other with swapped sides.
import assert from "node:assert/strict";
import { test } from "node:test";
import { readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { BUILDS } from "@cyberlane/botclient";
import { compareBuilds, formatComparison, outliers } from "../src/compare.ts";
import { CONTENT_DIR, loadContent } from "../src/content.ts";
import { runMatch } from "../src/match.ts";
import { NOT_BUILT, formatRecipes, loadRecipes, probeRecipes } from "../src/recipes.ts";
import { programsReference } from "../src/reference.ts";
import { replayMatch } from "../src/replay.ts";

test("recipes: at least twenty of the forty are valid definitions with a price and a breakdown", () => {
  const content = loadContent("district", "4v4");
  const recipes = loadRecipes();
  const results = probeRecipes(content.balance, content.pricing, content.mode.windowTicks, recipes);
  assert.ok(results.length >= 20, `${results.length} examples`);
  for (const r of results) {
    assert.ok(r.valid, `${r.file}: ${r.errors.join(" | ")}`);
    assert.ok(r.price >= 25 && r.breakdown !== null, `${r.file}: priced`);
    assert.ok(r.breakdown.programs.every((p) => p.lines.length > 0), `${r.file}: every Program has lines in its breakdown`);
    assert.ok(r.fidelity === "full" || r.missing.length > 0, `${r.file}: an approximate rebuild says what is missing`);
    assert.ok(r.class.length > 20, `${r.file}: describes its mechanic class`);
  }
  const text = formatRecipes(results, true);
  assert.match(text, /20 example recipes, 20 valid/);
  assert.match(text, /not built, with the block that is missing:/);
});

test("recipes: every one of the forty is either rebuilt or listed with the block that is missing", () => {
  const built = loadRecipes().map((r) => r.recipe);
  const all = built.concat(NOT_BUILT.map((n) => n.recipe)).sort((a, b) => a - b);
  assert.deepEqual(all, Array.from({ length: 40 }, (_, i) => i + 1));
  for (const n of NOT_BUILT) assert.ok(n.missing.length > 8, `recipe ${n.recipe} names its missing block`);
});

test("recipes: no name from another game is in the game's content", () => {
  // Names of characters, items, and abilities from other games plus explicitly banned trademarks.
  const foreign = [
    "ezreal", "mystic shot", "caitlyn", "peacemaker", "cease and desist", "ashe", "crystal arrow", "orianna", "shockwave", "annie", "tibbers",
    "vayne", "silver bolts", "miss fortune", "strut", "kalista", "rend", "nautilus", "dredge", "yasuo", "wind wall", "bard", "zilean", "chronoshift",
    "ekko", "chronobreak", "fiora", "riposte", "lee sin", "dragon's rage", "pudge", "meat hook", "shadow demon", "disruption", "dark seer", "zeus",
    "thundergod", "techies", "proximity mine", "faceless void", "chronosphere", "invoker", "ymir", "merlin", "puppet", "gladiator", "showdown",
    "symmetra", "lucio", "crossfade", "mercy", "resurrect", "tracer", "recall", "baptiste", "deadlock", "annihilation", "cypher", "trapwire",
    "sova", "recon bolt", "astra", "kill contract", "paladin", "magic missile", "league of legends", "dota", "overwatch", "valorant", "diablo", "smite",
    "phoenix", "halo", "spellblade", "lifeline", "oracle", "chrono", "aegis", "prowler", "ghost cloak", "ghost step", "golden freeze", "deadshot",
    "spellburn", "zhonya", "sterak", "sheen", "thornmail", "sunfire", "black king", "aether lens", "dagon", "aghanim", "roshan", "nashor",
  ];
  const root = join(CONTENT_DIR, "..");
  const texts: [string, string][] = loadRecipes().map((r) => [r.file, JSON.stringify(r).toLowerCase()]);
  texts.push(["bot builds", JSON.stringify(BUILDS).toLowerCase()]);
  texts.push(["pricing.json", readFileSync(join(CONTENT_DIR, "pricing.json"), "utf8").toLowerCase()]);
  texts.push(["catalogue.json", readFileSync(join(CONTENT_DIR, "catalogue.json"), "utf8").toLowerCase()]);
  texts.push(["docs/rules/buyable.md", readFileSync(join(root, "docs", "rules", "buyable.md"), "utf8").toLowerCase()]);
  texts.push(["docs/shop-catalogue.md", readFileSync(join(root, "docs", "shop-catalogue.md"), "utf8").toLowerCase()]);
  const blocksDir = join(root, "packages", "sim", "src", "programs", "blocks");
  for (const file of readdirSync(blocksDir)) {
    if (!file.endsWith(".ts")) continue;
    texts.push([`blocks/${file}`, readFileSync(join(blocksDir, file), "utf8").toLowerCase()]);
  }
  for (const [where, text] of texts) {
    for (const name of foreign) {
      // Whole words only: "rend" must not match "render", "bard" not "bombard".
      const hit = new RegExp(`(^|[^a-z])${name}([^a-z]|$)`).test(text);
      assert.ok(!hit, `${where} contains "${name}"`);
    }
  }
});

test("reference: docs/design/programs-reference.md is what the register and the pricing data say", () => {
  const text = programsReference(loadContent("district", "4v4").pricing);
  const file = readFileSync(join(CONTENT_DIR, "..", "docs", "design", "programs-reference.md"), "utf8");
  assert.equal(file, text, "out of date: run node packages/league/src/cli/reference.ts");
  assert.match(text, /\| `del\.line` \| 1 \| done \|/);
  assert.match(text, /\| `creditsPerValue` \| 1\.3 \|/);
  assert.match(text, /\| `speed` \| 5 to 80 m\/s \|/);
});

test("compare: every build meets every other on both sides, and the table shows win rates next to prices", () => {
  const content = loadContent("backstreet", "1v1");
  const r = compareBuilds(content, { seeds: [1], builds: ["burst", "dodger", "augments"], sampleMinutes: [2, 5] });
  assert.equal(r.matches, 3 * 2, "three pairings, one seed, two sides");
  assert.equal(r.unfinished, 0);
  for (const b of r.builds) {
    assert.equal(b.matches, 4);
    assert.ok(b.priceAt[0] > 500 && b.priceAt[1] > b.priceAt[0], `${b.name}: prices grow over the match: ${b.priceAt.join(", ")}`);
  }
  assert.equal(r.builds.reduce((n, b) => n + b.wins, 0) + r.pairs.reduce((n, p) => n + p.other, 0), r.matches, "every match has one winner or none");
  assert.ok(r.builds.find((b) => b.name === "burst")!.casts > 5, "the build with Programs casts them");
  // A build without Programs casts nothing, except the Uplink where every Operative holds one.
  if (loadContent("backstreet", "1v1").balance.innateUplink?.enabled !== true) assert.equal(r.builds.find((b) => b.name === "augments")!.casts, 0);
  const text = formatComparison(r);
  assert.match(text, /backstreet 1v1: 3 builds, 1 seeds, sides swapped: 2 matches per pairing, 6 in all/);
  assert.match(text, /P@2min\s+P@5min/);
  assert.ok(Array.isArray(outliers(r)));
});

test("compare: a match between builds with Programs replays to identical hashes", () => {
  const content = loadContent("backstreet", "2v2");
  const { log, summary } = runMatch(content, {
    seed: 4,
    roster: [{ type: "poke", lane: "mid" }, { type: "tank", lane: "mid" }],
    rosterB: [{ type: "zone", lane: "mid" }, { type: "assassin", lane: "mid" }],
  });
  assert.equal(summary.finished, true);
  assert.ok(summary.players.every((p) => p.programs.length >= 2 && p.casts > 0), "all four bought Programs and cast them");
  const r = replayMatch(content, log);
  assert.deepEqual(r.problems, []);
  assert.equal(r.finalHash, summary.finalHash);
  // The same match again gives the same hash; another pricing file would be reported.
  assert.equal(runMatch(content, { seed: 4, roster: [{ type: "poke", lane: "mid" }, { type: "tank", lane: "mid" }], rosterB: [{ type: "zone", lane: "mid" }, { type: "assassin", lane: "mid" }] }).summary.finalHash, summary.finalHash);
  const other = { ...content, fingerprint: { ...content.fingerprint, pricing: "0000000000000000" } };
  assert.ok(replayMatch(other, log).problems.some((p) => /pricing\.json differs/.test(p)));
});
