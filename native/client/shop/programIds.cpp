#include "client/shop/programIds.h"

#include "sim/programs/types.h"

namespace cl::client {

/** Ids no Program of a build may have in this match: the innate Uplink's (the core refuses another Program under it). */
base::Array<std::string> reservedIds(base::Null<base::Ref<sim::ProgramDef>> innate) {
  return innate == base::none ? base::Array<std::string>{} : base::Array<std::string>{innate->id};
}

/** A starting point for "New Program": a plain skillshot that the editor turns into anything. */
base::Ref<sim::ProgramDef> starterProgram(std::string id) {
  return base::make<sim::ProgramDef>({
      .id = id,
      .name = "New Program",
      .root =
          base::JsonObject{
              {"block", "act.active"},
              {"castTime", 0.15},
              {"charges",
               base::JsonObject{
                   {"block", "act.charges"},
                   {"max", 1},
                   {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 8}}}},
               }},
              {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 30}}},
              {"do", base::JsonArray{base::JsonObject{
                         {"block", "del.line"},
                         {"range", 11},
                         {"width", 1.2},
                         {"speed", 24},
                         {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 60}}}},
                     }}},
          },
  });
}

/**
 * An id that is not yet used in `taken` and is none of `reserved`, derived from `base` (lower-case letters, digits,
 * "-" and "_").
 */
std::string freeId(std::string base_, base::Array<std::string> taken, base::Array<std::string> reserved) {
  const auto used = base::Set<std::string>::from(taken);
  for (const auto& id : reserved) used.add(id);
  std::string root =
      base::slice(base::RegExp("^[^a-z0-9]+").replace(base::RegExp("[^a-z0-9_-]", "g").replace(base::toLowerCase(base_), "-"), ""), 0, 24);
  if (root.empty()) root = "program";
  if (!base::RegExp("^[a-z0-9]").test(root)) root = base::cat("p", root);
  if (!used.has(root)) return root;
  for (double i = 2; i < 1000; i++) {
    const auto id = base::cat(base::slice(root, 0, 28), "-", i);
    if (!used.has(id)) return id;
  }
  return base::cat(base::slice(root, 0, 20), "-", used.size());
}

}  // namespace cl::client
