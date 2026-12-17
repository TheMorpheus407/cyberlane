// The recipe probe: the example Programs in content/programs/examples are checked against the vocabulary and
// priced. Each file rebuilds one mechanic class from the forty recipes of docs/design/ability-survey.md,
// section 6, with own names and own numbers; it says how faithful it is and which blocks are missing.
#include "league/recipes.h"

#include "base/host.h"
#include "league/host.h"
#include "sim/pricing/preview.h"

namespace cl::league {

base::Array<base::Ref<NotBuiltEntry>> NOT_BUILT() {
  static thread_local const base::Array<base::Ref<NotBuiltEntry>> value = {
      base::make<NotBuiltEntry>({.recipe = 6, .missing = "wld.pet (a summoned unit with its own attack and aura); trg.on_cast for the cast counter"}),
      base::make<NotBuiltEntry>({.recipe = 11, .missing = "wld.wall with def.projectile_destroy (an object that stops enemy shots); del.vector"}),
      base::make<NotBuiltEntry>({.recipe = 12, .missing = "mob.portal (a passage through terrain that both teams can use)"}),
      base::make<NotBuiltEntry>({.recipe = 13, .missing = "def.revive (return from lethal damage after a delay)"}),
      base::make<NotBuiltEntry>({.recipe = 14, .missing = "def.rewind (position and Integrity of some seconds ago)"}),
      base::make<NotBuiltEntry>({.recipe = 15, .missing = "def.parry (a window that negates and answers what it caught)"}),
      base::make<NotBuiltEntry>({.recipe = 18, .missing = "cc.banish and wld.clone"}),
      base::make<NotBuiltEntry>({.recipe = 19, .missing = "wld.wall (passable, with an effect on crossing), wld.clone, del.vector"}),
      base::make<NotBuiltEntry>({.recipe = 23, .missing = "frm.combine (Programs assembled from components at run time)"}),
      base::make<NotBuiltEntry>({.recipe = 24, .missing = "wld.wall and ter.destroy; needs a navigation grid that can change"}),
      base::make<NotBuiltEntry>({.recipe = 25, .missing = "frm.kit_swap (a state that swaps the set of castable Programs)"}),
      base::make<NotBuiltEntry>({.recipe = 26, .missing = "no example file yet (cc.forced_attack is implemented)"}),
      base::make<NotBuiltEntry>({.recipe = 27, .missing = "cc.return_target (send a unit back to a marked position)"}),
      base::make<NotBuiltEntry>({.recipe = 28, .missing = "mob.portal with wld.destructible"}),
      base::make<NotBuiltEntry>({.recipe = 30, .missing = "def.revive on a dead ally"}),
      base::make<NotBuiltEntry>({.recipe = 31, .missing = "def.rewind and def.invulnerable"}),
      base::make<NotBuiltEntry>({.recipe = 32, .missing = "hit.projectile_interaction (a zone that changes friendly shots passing through)"}),
      base::make<NotBuiltEntry>({.recipe = 33, .missing = "cc.suppress with a destructible carrier and a conditional execute"}),
      base::make<NotBuiltEntry>({.recipe = 36, .missing = "wld.anchor with act.mode_select, wld.smoke and st.vulnerable"}),
      base::make<NotBuiltEntry>({.recipe = 37, .missing = "msc.isolate (a separate arena for two units)"}),
  };
  return value;
}

base::Array<base::Ref<RecipeFile>> loadRecipes(std::string dir) {
  namespace fs = base;
  // readdirSync is not declared in packages/node-min.d.ts, which this package does not own.
  const auto list = fs::readDir(dir);
  const base::Array<base::Ref<RecipeFile>> out;
  for (const auto& file : list.filter([&](std::string f) { return base::endsWith(f, ".json"); }).sort()) {
    const auto data = base::Json::parse(fs::readTextFile(joinPath(dir, file)));
    out.push(base::make<RecipeFile>({
        .file = file,
        .recipe = data["recipe"],
        .class_ = data["class"],
        .fidelity = data["fidelity"],
        .missing = data["missing"].isNullish() ? base::Json(base::JsonArray{}) : data["missing"],
        .programs = data["programs"].isNullish() ? base::Json(base::JsonArray{}) : data["programs"],
    }));
  }
  return out;
}

base::Array<base::Ref<RecipeResult>> probeRecipes(base::Ref<sim::BalanceData> balance, base::Ref<sim::PricingData> pricing, double windowTicks,
                                                  base::Array<base::Ref<RecipeFile>> recipes) {
  const auto preview = sim::createPreview(balance, pricing, windowTicks);
  return recipes.map([&](base::Ref<RecipeFile> r) {
    const auto b = preview->explain(base::JsonObject{{"augments", base::JsonObject{}}, {"programs", r->programs}});
    const bool ok = !b.is<sim::BuildProblem>();
    return base::make<RecipeResult>({
        .file = r->file,
        .recipe = r->recipe,
        .class_ = r->class_,
        .fidelity = r->fidelity,
        .missing = r->missing,
        .valid = ok,
        .errors = ok ? base::Array<std::string>{} : b.as<sim::BuildProblem>()->errors,
        .price = ok ? b.as<sim::PriceBreakdown>()->total : 0,
        .breakdown = ok ? base::Null<base::Ref<sim::PriceBreakdown>>(b.as<sim::PriceBreakdown>()) : base::none,
    });
  });
}

/** The probe as text: one block per recipe with its price and the lines of its breakdown. */
std::string formatRecipes(base::Array<base::Ref<RecipeResult>> results, bool verbose) {
  const base::Array<std::string> lines;
  const double valid = results.filter([&](base::Ref<RecipeResult> r) { return r->valid; }).length();
  lines.push(base::cat(results.length(), " example recipes, ", valid, " valid; ",
                       results.filter([&](base::Ref<RecipeResult> r) { return r->fidelity == "full"; }).length(), " full, ",
                       results.filter([&](base::Ref<RecipeResult> r) { return r->fidelity != "full"; }).length(), " approximate"));
  lines.push("");
  lines.push("recipe  file                     fidelity     P(E)   Programs (price, uses per minute)");
  for (const auto& r : results) {
    const auto programs = r->breakdown
                              ? r->breakdown->programs
                                    .map([&](base::Ref<sim::ProgramPrice> p) {
                                      return base::cat(p->id, " ", base::round(p->credits), " (", base::toFixed(p->usesPerMinute, 1), "/min)");
                                    })
                                    .join(", ")
                              : "INVALID: " + r->errors.join(" | ");
    lines.push(base::Array<std::string>{base::padStart(base::str(r->recipe), 6), " ", base::padEnd(base::replace(r->file, ".json", ""), 24),
                                        base::padEnd(r->fidelity.asString(), 11), base::padStart(base::str(r->price), 6), "  ", programs}
                   .join(" "));
    if (verbose && r->breakdown) {
      for (const auto& p : r->breakdown->programs) {
        for (const auto& l : p->lines)
          lines.push(base::cat(base::padEnd("", 12), base::padEnd(p->id, 12), " ", base::padEnd(l->path, 40), " ", base::padEnd(l->block, 18), " ",
                               base::padEnd(l->term, 34), " ", base::padStart(base::toFixed(l->credits, 0), 7)));
      }
      if (r->missing.asArray().length() > 0) lines.push(base::cat(base::padEnd("", 12), "missing: ", r->missing.asArray().join("; ")));
      lines.push("");
    }
  }
  lines.push("");
  lines.push("not built, with the block that is missing:");
  for (const auto& n : NOT_BUILT()) lines.push(base::cat(base::padStart(base::str(n->recipe), 6), "  ", n->missing));
  return lines.join("\n");
}

}  // namespace cl::league
