// Original Cyberlane naming guard (spec v3 section 1): ensures no foreign game, character, item,
// signature ability, or banned trademark appears in player-facing content, rules docs, or sim source/tests.
#include "base/host.h"
#include "base/regex.h"
#include "base/test.h"

namespace cl::sim {

static void walkTs(std::string dir, base::Array<std::string> out);

static const std::string ROOT = base::slice(base::repoPath(""), 0, -1);

static base::Array<std::string> BANNED_NAMES() {
  static thread_local const base::Array<std::string> value = {
      // Foreign game/MOBA items, abilities, and banned trademarks
      "phoenix",
      "halo",
      "spellblade",
      "lifeline",
      "oracle",
      "chrono",
      "aegis",
      "prowler",
      "ghost cloak",
      "ghost step",
      "chronosphere",
      "chronobreak",
      "chronoshift",
      "golden freeze",
      "deadshot",
      "spellburn",
      "zhonya",
      "sterak",
      "sheen",
      "trinity force",
      "thornmail",
      "sunfire",
      "black king",
      "aether lens",
      "dagon",
      "aghanim",
      "roshan",
      "nashor",
      // Foreign game titles and iconic characters/abilities
      "ezreal",
      "mystic shot",
      "caitlyn",
      "peacemaker",
      "cease and desist",
      "ashe",
      "crystal arrow",
      "orianna",
      "shockwave",
      "annie",
      "tibbers",
      "vayne",
      "silver bolts",
      "miss fortune",
      "kalista",
      "nautilus",
      "yasuo",
      "wind wall",
      "bard",
      "zilean",
      "ekko",
      "fiora",
      "riposte",
      "lee sin",
      "pudge",
      "meat hook",
      "shadow demon",
      "dark seer",
      "zeus",
      "thundergod",
      "techies",
      "faceless void",
      "invoker",
      "ymir",
      "merlin",
      "symmetra",
      "lucio",
      "crossfade",
      "mercy",
      "tracer",
      "baptiste",
      "cypher",
      "trapwire",
      "sova",
      "recon bolt",
      "astra",
      "kill contract",
      "mordekaiser",
      "sylas",
      "rubick",
      "viego",
      "sivir",
      "malzahar",
      "warwick",
      "shaco",
      "neeko",
      "thresh",
      "tahm",
      "urgot",
      "pyke",
      "darius",
      "teemo",
      "anivia",
      "jarvan",
      "yorick",
      "zyra",
      "akali",
      "ivern",
      "rengar",
      "evelynn",
      "twitch",
      "league of legends",
      "dota",
      "overwatch",
      "valorant",
      "diablo",
      "smite",
  };
  return value;
}

static void walkTs(std::string dir, base::Array<std::string> out) {
  for (const auto& name : base::readDir(dir)) {
    const auto full = base::cat(dir, "/", name);
    if (base::isDirectory(full)) {
      walkTs(full, out);
    } else if (base::endsWith(name, ".ts")) {
      out.push(full);
    }
  }
}

namespace {

struct Pattern {
  std::string name;
  base::RegExp re;
};
CL_FIELDS(Pattern, name, re);

}  // namespace

CL_TEST("naming: zero foreign game names or banned trademarks in content, rules docs, and sim sources") {
  const base::Array<std::string> files = {
      base::repoPath("content/catalogue.json"), base::repoPath("content/pricing.json"),      base::repoPath("docs/rules/buyable.md"),
      base::repoPath("docs/shop-catalogue.md"), base::repoPath("docs/spec/cyberlane-v3.md"),
  };
  walkTs(base::repoPath("packages/sim/src"), files);
  walkTs(base::repoPath("packages/sim/test"), files);

  const auto selfPath = base::repoPath("packages/sim/test/naming.test.ts");
  const auto patterns = BANNED_NAMES().map([&](std::string name) {
    const auto escaped = base::RegExp(R"([.*+?^${}()|[\]\\])", "g").replace(name, "\\$&");
    return base::make<Pattern>({.name = name, .re = base::RegExp(base::cat("(^|[^a-z])", escaped, "([^a-z]|$)"), "i")});
  });

  const base::Array<std::string> hits = {};
  for (const auto& file : files) {
    if (file == selfPath) continue;
    const auto text = base::readTextFile(file);
    const auto rel = base::startsWith(file, ROOT + "/") ? base::slice(file, base::length(ROOT) + 1) : file;
    for (const auto& pattern : patterns) {
      const auto name = pattern->name;
      const auto re = pattern->re;
      if (re.test(text)) hits.push(base::cat(rel, ": contains \"", name, "\""));
    }
  }
  test::deepEqual(hits, base::Array<std::string>{}, base::cat("foreign names found:\n", hits.join("\n")));
}

}  // namespace cl::sim
