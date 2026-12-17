// Original Cyberlane naming guard (spec v3 section 1): ensures no foreign game, character, item,
// signature ability, or banned trademark appears in player-facing content, rules docs, or sim source/tests.
import assert from "node:assert/strict";
import { readdirSync, readFileSync, statSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { test } from "node:test";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");

const BANNED_NAMES = [
  // Foreign game/MOBA items, abilities, and banned trademarks
  "phoenix", "halo", "spellblade", "lifeline", "oracle", "chrono", "aegis", "prowler",
  "ghost cloak", "ghost step", "chronosphere", "chronobreak", "chronoshift", "golden freeze",
  "deadshot", "spellburn", "zhonya", "sterak", "sheen", "trinity force", "thornmail", "sunfire",
  "black king", "aether lens", "dagon", "aghanim", "roshan", "nashor",
  // Foreign game titles and iconic characters/abilities
  "ezreal", "mystic shot", "caitlyn", "peacemaker", "cease and desist", "ashe", "crystal arrow",
  "orianna", "shockwave", "annie", "tibbers", "vayne", "silver bolts", "miss fortune", "kalista",
  "nautilus", "yasuo", "wind wall", "bard", "zilean", "ekko", "fiora", "riposte", "lee sin",
  "pudge", "meat hook", "shadow demon", "dark seer", "zeus", "thundergod", "techies", "faceless void",
  "invoker", "ymir", "merlin", "symmetra", "lucio", "crossfade", "mercy", "tracer", "baptiste",
  "cypher", "trapwire", "sova", "recon bolt", "astra", "kill contract", "mordekaiser", "sylas",
  "rubick", "viego", "sivir", "malzahar", "warwick", "shaco", "neeko", "thresh", "tahm", "urgot",
  "pyke", "darius", "teemo", "anivia", "jarvan", "yorick", "zyra", "akali", "ivern", "rengar",
  "evelynn", "twitch", "league of legends", "dota", "overwatch", "valorant", "diablo", "smite",
];

function walkTs(dir: string, out: string[]): void {
  for (const name of readdirSync(dir)) {
    const full = join(dir, name);
    if (statSync(full).isDirectory()) {
      walkTs(full, out);
    } else if (name.endsWith(".ts")) {
      out.push(full);
    }
  }
}

test("naming: zero foreign game names or banned trademarks in content, rules docs, and sim sources", () => {
  const files: string[] = [
    join(ROOT, "content", "catalogue.json"),
    join(ROOT, "content", "pricing.json"),
    join(ROOT, "docs", "rules", "buyable.md"),
    join(ROOT, "docs", "shop-catalogue.md"),
    join(ROOT, "docs", "spec", "cyberlane-v3.md"),
  ];
  walkTs(join(ROOT, "packages", "sim", "src"), files);
  walkTs(join(ROOT, "packages", "sim", "test"), files);

  const selfPath = fileURLToPath(import.meta.url);
  const patterns = BANNED_NAMES.map((name) => ({
    name,
    re: new RegExp(`(^|[^a-z])${name.replace(/[.*+?^${}()|[\]\\]/g, "\\$&")}([^a-z]|$)`, "i"),
  }));

  const hits: string[] = [];
  for (const file of files) {
    if (file === selfPath) continue;
    const text = readFileSync(file, "utf8");
    const rel = file.startsWith(ROOT + "/") ? file.slice(ROOT.length + 1) : file;
    for (const { name, re } of patterns) {
      if (re.test(text)) hits.push(`${rel}: contains "${name}"`);
    }
  }
  assert.deepEqual(hits, [], `foreign names found:\n${hits.join("\n")}`);
});
