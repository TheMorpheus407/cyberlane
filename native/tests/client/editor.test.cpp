// The model behind the Program editor (src/shop/editorModel.ts) against the real block registry and compiler:
// names for everything, starting values, edits by path, type changes, slider mapping, and messages placed at the
// node they name. Every example Program and every bot build must read back unchanged.
#include "base/test.h"
#include "bots/builds.h"
#include "client/shop/editorAmounts.h"
#include "client/shop/editorContext.h"
#include "client/shop/editorDefaults.h"
#include "client/shop/editorEdits.h"
#include "client/shop/editorErrors.h"
#include "client/shop/editorHistory.h"
#include "client/shop/editorLabels.h"
#include "client/shop/editorNodes.h"
#include "client/shop/editorNumbers.h"
#include "client/shop/editorPaths.h"
#include "client/shop/editorPrimitives.h"
#include "sim/content/data.h"
#include "sim/programs/registry.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/programs/validate.h"

namespace cl::test {
static void doesNotMatch(std::string text, std::string pattern, std::string message) {
  ok(!base::RegExp(pattern).test(text), message);
}
}  // namespace cl::test

namespace cl::client {
static base::Array<base::Ref<sim::ProgramDef>> examples();
static base::Array<base::Ref<sim::ProgramDef>> botPrograms();
static base::Array<base::Ref<sim::ProgramDef>> ALL();
static void assertUnderstandable(base::Ref<sim::ProgramDef> def, base::Array<std::string> errors, std::string what);
static base::Ref<sim::ProgramDef> frame(std::string id);

static base::Ref<sim::ProgramSettings> settings() {
  static thread_local const auto value =
      base::fromJson<base::Ref<sim::ProgramSettings>>(base::readJsonFile(base::contentPath("balance.json"))["programs"]);
  return value;
}

static base::Array<base::Ref<sim::ProgramDef>> examples() {
  const auto dir = base::contentPath("programs/examples");
  const base::Array<base::Ref<sim::ProgramDef>> out;
  for (const auto& f : base::readDir(dir).filter([](std::string n) { return base::endsWith(n, ".json"); }).sort()) {
    const auto j = base::readJsonFile(base::cat(dir, "/", f));
    for (const auto& p : j["programs"].asArray()) out.push(base::fromJson<base::Ref<sim::ProgramDef>>(p));
  }
  return out;
}

static base::Array<base::Ref<sim::ProgramDef>> botPrograms() {
  const base::Map<std::string, base::Ref<sim::ProgramDef>> seen;
  for (const auto& b : bots::BUILDS().values()) {
    for (const auto& s : b->opening) {
      if (const auto p = s.tryAs<bots::StepProgram>()) seen.set(p->program->id, p->program);
      if (const auto p = s.tryAs<bots::StepReplace>()) seen.set(p->program->id, p->program);
    }
  }
  return seen.values().toArray();
}

static base::Array<base::Ref<sim::ProgramDef>> ALL() {
  return examples().concat(botPrograms());
}

/** A message is understandable if it is plain text and names a place that exists, or none at all. */
static void assertUnderstandable(base::Ref<sim::ProgramDef> def, base::Array<std::string> errors, std::string what) {
  for (const auto& e : errors) {
    test::equal(base::Json(e).typeOf(), "string", what);
    const auto p = parseError(e);
    if (p->path.has() && !p->path->empty()) test::ok(!nodeAt(def, *p->path).isUndefined(), base::cat(what, ": message names a missing node: ", e));
    const auto text = humanizeError(p->text, p->block, sim::BLOCKS());
    test::ok(base::length(text) > 3, base::cat(what, ": empty message"));
    test::doesNotMatch(text, R"(undefined|NaN|\[object|Program ")", base::cat(what, ": ", text));
  }
  const auto placed = placeErrors(def, errors, sim::BLOCKS());
  test::equal(placed->nodes.length() + placed->header.length() + placed->top.length(), errors.length(), what);
}

CL_TEST("editor: every block, slot and parameter has a name in plain words") {
  const auto ids = sim::BLOCKS().keys();
  test::ok(ids.length() > 0, "registry is non-empty");
  const base::Set<std::string> seenNames;
  for (const auto& id : ids) {
    const auto name = blockName(id, sim::BLOCKS());
    test::ok(base::length(name) > 0, base::cat("block name for ", id));
    test::doesNotMatch(name, R"(^[a-z]{2,4}\.[a-z_]+$|`)", base::cat("plain block name for ", id, ": ", name));
    test::ok(!seenNames.has(name), base::cat("duplicate block name \"", name, "\" on ", id));
    seenNames.add(name);
    for (const auto& slot : sim::BLOCKS()[id]->slots.keys()) test::ok(hasSlotTitle(id, slot), base::cat("slot title for ", id, ".", slot));
    for (const auto& p : sim::BLOCKS()[id]->params.keys()) test::ok(hasParamLabel(id, p), base::cat("label for ", id, ".", p));
    const auto summary = plainText(sim::BLOCKS()[id]->summary, id, sim::BLOCKS());
    test::doesNotMatch(summary, "`|survey", base::cat(id, ": ", summary));
  }
  test::equal(seenNames.size(), ids.length(), "block names are unique");
}

CL_TEST("editor: paths parse, format and address nodes") {
  test::deepEqual(parsePath("root"), base::JsonArray{});
  test::deepEqual(parsePath("root.do[0].onHit[12]"), base::Json::parse(R"([{"slot":"do","index":0},{"slot":"onHit","index":12}])"));
  test::deepEqual(parsePath("root.charges.sources[1]"), base::Json::parse(R"([{"slot":"charges","index":null},{"slot":"sources","index":1}])"));
  test::equal(parsePath("do[0]"), base::none);
  test::equal(parsePath("root..x"), base::none);
  test::equal(formatPath(parsePath("root.charges.sources[1]").orElse({})), "root.charges.sources[1]");
  const auto def = clone(*botPrograms().find([](base::Ref<sim::ProgramDef> p) { return p->id == "lance"; }));
  test::equal(nodeAt(def, "root.do[0].hit")["block"], "hit.pierce");
  test::equal(nodeAt(def, "root.do[0].onHit[1]")["block"], "cc.slow");
  test::equal(nodeAt(def, "root.do[0].onHit[2]"), base::none);
  test::equal(nodeAt(def, "root.do"), base::none, "a list is not a node");
  test::equal(nodeAt(def, "root.constructor"), base::none, "no prototype keys");
  test::equal(nodeAt(def, "root.do[0].onHit[0].amount.flat"), 60);
}

CL_TEST("editor: new blocks start with legal values and their required parts") {
  const auto active = createNode("act.active", sim::BLOCKS());
  test::deepEqual(
      active, base::Json::parse(
                  R"({"block":"act.active","castTime":0,"charges":{"block":"act.charges","max":1,"sources":[{"block":"rch.time","seconds":8}]}})"));
  for (const auto& id : sim::BLOCKS().keys()) {
    const auto n = createNode(id, sim::BLOCKS());
    const auto spec = sim::BLOCKS()[id];
    for (const auto& [name, ps] : spec->params.entries()) {
      if (!n->has(name)) {
        test::ok(ps.is<sim::ParamSpecNumber>() && ps.as<sim::ParamSpecNumber>()->optional.orElse(false),
                 base::cat(id, ".", name, " left out only if optional"));
        continue;
      }
      test::ok(validParam(ps, (*n)[name]), base::cat(id, ".", name, " = ", base::stringify((*n)[name])));
    }
  }
  test::equal((*createNode("act.recast", sim::BLOCKS()))["stages"][0]["block"], "act.stage");
  test::equal(createNode("del.line", sim::BLOCKS())->get("onHit"), base::none, "effect lists are not filled by guesswork");
}

/** A minimal Program around a fresh node of every block, so that it sits where its category may stand. */
static base::Ref<sim::ProgramDef> frame(std::string id) {
  const auto n = base::toJson(createNode(id, sim::BLOCKS()));
  const auto spec = sim::BLOCKS()[id];
  const auto base_ = base::toJson(createNode("act.active", sim::BLOCKS())).asObject();
  const auto hit = [](base::Json inner) {
    return base::JsonObject{{"block", "del.target_enemy"}, {"range", 8}, {"effects", base::JsonArray{inner}}};
  };
  switch (spec->category) {
    case Category::root:
      return base::make<sim::ProgramDef>({.id = "t", .root = n});
    case Category::charges:
    case Category::source:
    case Category::cost:
    case Category::recast:
    case Category::stage:
      if (spec->category == Category::source)
        base_.set("charges", base::JsonObject{{"block", "act.charges"}, {"sources", base::JsonArray{n}}});
      else if (spec->category == Category::stage)
        base_.set("recast", base::JsonObject{{"block", "act.recast"}, {"window", 3}, {"stages", base::JsonArray{n}}});
      else
        base_.set(base::str(spec->category), n);
      base_.set("do", base::JsonArray{base::JsonObject{{"block", "mob.haste"}, {"pct", 0.2}}});
      break;
    case Category::hit: {
      const auto line = base::toJson(createNode("del.line", sim::BLOCKS())).asObject();
      line.set("hit", n);
      line.set("onHit", base::JsonArray{base::toJson(createNode("dmg.direct", sim::BLOCKS()))});
      if (id == "hit.stick")
        line.set("onEnd",
                 base::JsonArray{base::JsonObject{
                     {"block", "del.nova"}, {"radius", 3}, {"effects", base::JsonArray{base::toJson(createNode("dmg.direct", sim::BLOCKS()))}}}});
      base_.set("do", base::JsonArray{line});
      break;
    }
    case Category::trigger:
      return base::make<sim::ProgramDef>({.id = "t", .root = base::JsonObject{{"block", "act.passive"}, {"trigger", n}}});
    case Category::effect:
      if (id == "mob.carry_ally")
        base_.set("do", base::JsonArray{
                            base::JsonObject{{"block", "del.target_ally"}, {"range", 8}, {"includeSelf", false}, {"effects", base::JsonArray{n}}}});
      else
        base_.set("do", base::JsonArray{spec->helpful.orElse(false) ? n : base::Json(hit(n))});
      break;
    default:
      if (id == "wld.sensor")
        return base::make<sim::ProgramDef>({.id = "t", .root = base::JsonObject{{"block", "act.passive"}, {"standing", base::JsonArray{n}}}});
      base_.set("do", base::JsonArray{n});
  }
  return base::make<sim::ProgramDef>({.id = "t", .root = base_});
}

CL_TEST("editor: a new block of every kind compiles or fails with understandable messages") {
  const base::Array<std::string> failing;
  for (const auto& id : sim::BLOCKS().keys()) {
    const auto def = frame(id);
    base::Ref<sim::CompileResult> r;
    test::doesNotThrow([&] { r = sim::compileProgram(base::toJson(def), sim::BLOCKS(), settings()); }, id);
    const auto res = r;
    if (!res->ok) {
      failing.push(id);
      assertUnderstandable(def, res->errors, id);
    }
  }
  // Blocks that need something inside them (a shot needs an effect) fail until it is added, and a catch recharge
  // needs a returning shot elsewhere. Every other leaf block compiles as it is created.
  for (const auto& id : failing)
    test::ok(sim::BLOCKS()[id]->slots.keys().length() > 0 || id == "rch.catch", base::cat(id, " does not compile as created"));
}

CL_TEST("editor: every example Program and bot build reads back unchanged") {
  const auto all = ALL();
  test::ok(all.length() >= 25, base::cat("found ", all.length(), " Programs"));
  for (const auto& original : all) {
    const auto def = clone(original);
    test::deepEqual(def, original, original->id);
    // Rebuilding every node as its own type keeps it as it is (this is what "Change type" does to the rest).
    const base::Array<std::string> paths;
    walkNodes(def, [&](base::Ref<PlainNode>, std::string path) { paths.push(path); });
    test::ok(paths.length() > 1, original->id);
    for (const auto& path : paths) {
      const auto node = nodeAt(def, path);
      const auto r = changeTypeAt(def, path, node["block"].asString(), sim::BLOCKS());
      test::ok(r, base::cat(original->id, " ", path));
      test::equal((*r)->dropped, 0, base::cat(original->id, " ", path));
      test::deepEqual((*r)->moved, base::JsonArray{}, base::cat(original->id, " ", path));
    }
    test::deepEqual(def, original, base::cat(original->id, " after rebuilding every node"));
    const auto a = sim::compileProgram(base::toJson(original), sim::BLOCKS(), settings());
    const auto b = sim::compileProgram(base::toJson(def), sim::BLOCKS(), settings());
    test::ok(a->ok, base::cat(original->id, ": ", a->errors.join("; ")));
    test::equal(b->program ? base::Json((*b->program)->key) : base::Json{}, a->program ? base::Json((*a->program)->key) : base::Json{}, original->id);
  }
}

CL_TEST("editor: changing a block's type keeps parameters and children with the same name") {
  const base::Json line = base::JsonObject{
      {"block", "del.line"},
      {"range", 14},
      {"width", 1.6},
      {"speed", 22},
      {"side", "any"},
      {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}}},
      {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}},
      {"onEnd",
       base::JsonArray{base::JsonObject{{"block", "wld.zone"},
                                        {"radius", 2},
                                        {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.2}, {"seconds", 1}}}}}}}};
  // Skillshot -> circle: range and side stay, on-hit effects go to "effects", the end-of-shot zone goes to the point.
  const auto circle = changeType(line, "del.circle", sim::BLOCKS());
  test::equal((*circle->node)["range"], 14);
  test::equal((*circle->node)["side"], "any");
  test::equal((*circle->node)["radius"], 2.5);
  test::deepEqual((*circle->node)["effects"], line["onHit"]);
  test::deepEqual((*circle->node)["atPoint"], line["onEnd"]);
  test::equal(circle->node->get("hit"), base::none);
  test::equal(circle->dropped, 1, "the hit rule has no place");
  // A range beyond the new domain is clamped.
  const auto longLine = line.asObject().clone();
  longLine.set("range", 300);
  test::equal((*changeType(longLine, "del.cone", sim::BLOCKS())->node)["range"], 20);
  // Damage -> damage over time keeps the amount and type.
  const auto dot =
      changeType(base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 70}, {"compute", 0.6}}}, {"type", "kinetic"}},
                 "dmg.dot", sim::BLOCKS());
  test::deepEqual((*dot->node)["amount"], base::JsonObject{{"flat", 70}, {"compute", 0.6}});
  test::equal((*dot->node)["type"], "kinetic");
  test::equal((*dot->node)["seconds"].typeOf(), "number");
  // A pierce count of 1 is legal for a returning shot, a count above 24 is clamped.
  test::equal((*changeType(base::JsonObject{{"block", "hit.pierce"}, {"max", 2}}, "hit.return", sim::BLOCKS())->node)["max"], 2);
  // Kinds: active -> passive keeps charges and cost and moves the effect list to "standing".
  const base::Json active = base::JsonObject{
      {"block", "act.active"},
      {"castTime", 0.2},
      {"charges",
       base::JsonObject{{"block", "act.charges"}, {"max", 2}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 9}}}}}},
      {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}},
      {"recast", base::JsonObject{{"block", "act.recast"},
                                  {"window", 3},
                                  {"stages", base::JsonArray{base::JsonObject{
                                                 {"block", "act.stage"},
                                                 {"do", base::JsonArray{base::JsonObject{{"block", "mob.blink"}, {"distance", 4}}}}}}}}},
      {"do", base::JsonArray{
                 base::JsonObject{{"block", "del.self"},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 10}}}}},
                 base::JsonObject{{"block", "cnd.hp"},
                                  {"who", "self"},
                                  {"below", 0.3},
                                  {"then", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 50}}}}}}}};
  const auto passive = changeType(active, "act.passive", sim::BLOCKS());
  test::deepEqual((*passive->node)["charges"], active["charges"]);
  test::deepEqual((*passive->node)["cost"], active["cost"]);
  test::deepEqual((*passive->node)["standing"], base::JsonArray{active["do"][0]});
  test::deepEqual(passive->moved, base::JsonArray{base::JsonObject{{"from", "do"}, {"to", "standing"}, {"count", 1}}});
  // No place in a passive: the recast with its stage and blink, the condition with its heal.
  test::equal(passive->dropped, 5);
  // passive -> active: the standing list becomes the cast, charges are filled in because an active needs them.
  const auto back =
      changeType(base::JsonObject{{"block", "act.passive"}, {"standing", base::JsonArray{base::JsonObject{{"block", "mob.haste"}, {"pct", 0.1}}}}},
                 "act.active", sim::BLOCKS());
  test::deepEqual((*back->node)["do"], base::JsonArray{base::JsonObject{{"block", "mob.haste"}, {"pct", 0.1}}});
  test::equal((*back->node)["charges"]["block"], "act.charges");
  // active -> channel: the cast runs when the channel completes; -> toggle: while on.
  test::deepEqual((*changeType(active, "act.channel", sim::BLOCKS())->node)["onComplete"], active["do"]);
  test::deepEqual((*changeType(active, "act.toggle", sim::BLOCKS())->node)["while"], base::JsonArray{active["do"][0]});
  // Every block can become every other block of its category without throwing, and the result keeps legal values.
  for (const auto& id : sim::BLOCKS().keys()) {
    for (const auto& other : blocksOfCategory(sim::BLOCKS()[id]->category, sim::BLOCKS())) {
      const auto r = changeType(base::toJson(createNode(id, sim::BLOCKS())), other->id, sim::BLOCKS());
      test::equal(r->node->block, other->id);
      for (const auto& [name, ps] : other->params.entries()) {
        if (r->node->has(name)) test::ok(validParam(ps, (*r->node)[name]), base::cat(id, " -> ", other->id, ": ", name));
      }
    }
  }
}

CL_TEST("editor: add, remove and move by path") {
  const auto def = base::make<sim::ProgramDef>({.id = "t", .root = base::toJson(createNode("act.active", sim::BLOCKS()))});
  const auto p0 = addChild(def, "root", "do", createNode("del.line", sim::BLOCKS()), sim::BLOCKS());
  test::equal(p0, "root.do[0]");
  const auto p1 = addChild(def, "root", "do", createNode("mob.dash", sim::BLOCKS()), sim::BLOCKS());
  test::equal(p1, "root.do[1]");
  test::equal(addChild(def, "root.do[0]", "onHit", createNode("dmg.direct", sim::BLOCKS()), sim::BLOCKS()), "root.do[0].onHit[0]");
  test::equal(addChild(def, "root", "cost", createNode("res.cost", sim::BLOCKS()), sim::BLOCKS()), "root.cost");
  test::equal(addChild(def, "root", "nope", createNode("res.cost", sim::BLOCKS()), sim::BLOCKS()), base::none);
  test::equal(addChild(def, "root.do[7]", "onHit", createNode("dmg.direct", sim::BLOCKS()), sim::BLOCKS()), base::none);
  test::ok(sim::compileProgram(base::toJson(def), sim::BLOCKS(), settings())->ok,
           sim::compileProgram(base::toJson(def), sim::BLOCKS(), settings())->errors.join("; "));

  test::equal(moveAt(def, "root.do[1]", -1), "root.do[0]");
  test::equal(nodeAt(def, "root.do[0]")["block"], "mob.dash");
  test::equal(moveAt(def, "root.do[0]", -1), base::none);
  test::equal(moveAt(def, "root.cost", 1), base::none);

  test::ok(removeAt(def, "root.cost"));
  test::equal(nodeAt(def, "root.cost"), base::none);
  test::ok(removeAt(def, "root.do[1].onHit[0]"));
  test::equal(nodeAt(def, "root.do[1]")["onHit"], base::none, "an emptied list goes away");
  test::equal(removeAt(def, "root"), false);
  test::equal(removeAt(def, "root.do[9]"), false);
}

CL_TEST("editor: compiler messages land at their node, in plain words") {
  const auto def = clone(*botPrograms().find([](base::Ref<sim::ProgramDef> p) { return p->id == "lance"; }));
  const auto line = nodeAt(def, "root.do[0]");
  line.asObject().set("speed", 500);
  nodeAt(def, "root").asObject().set("do", base::JsonArray{line, base::JsonObject{{"block", "del.laser"}}});
  nodeAt(def, "root.charges")["sources"][0].asObject().del("seconds");
  def->proc = 3;
  const auto r = sim::compileProgram(base::toJson(def), sim::BLOCKS(), settings());
  test::equal(r->ok, false);
  assertUnderstandable(def, r->errors, "broken lance");
  const auto placed = placeErrors(def, r->errors, sim::BLOCKS());
  const auto at = [&](std::string path) {
    return placed->nodes.filter([&](base::Ref<PlacedError> n) { return n->path == path; });
  };
  test::deepEqual(at("root.do[0]").map([](base::Ref<PlacedError> n) { return base::JsonArray{base::toJson(n->field), n->text}; }),
                  base::JsonArray{base::JsonArray{"speed", "\"Speed\" must be a number between 5 and 80 m/s, got 500"}});
  test::deepEqual(at("root.do[1]").map([](base::Ref<PlacedError> n) { return n->text; }), base::JsonArray{"Unknown block \"del.laser\""});
  test::deepEqual(at("root.charges.sources[0]").map([](base::Ref<PlacedError> n) { return base::JsonArray{base::toJson(n->field), n->text}; }),
                  base::JsonArray{base::JsonArray{"seconds", "\"Duration\" is missing (a number between 0.5 and 600 s)"}});
  test::deepEqual(placed->header, base::JsonArray{base::JsonObject{{"field", "proc"}, {"text", "Proc must be a number between 0 and 1, got 3"}}});

  // Messages about nodes that are gone (the tree changed since) go to the top instead of the wrong card.
  const auto stale =
      placeErrors(base::make<sim::ProgramDef>({.id = "t", .root = base::toJson(createNode("act.active", sim::BLOCKS()))}), r->errors, sim::BLOCKS());
  test::ok(stale->top.some([](std::string t) { return t == "Line skillshot: \"Speed\" must be a number between 5 and 80 m/s, got 500"; }),
           stale->top.join(" | "));
  test::equal(stale->nodes.length(), 1, "only the charges message still has its node");

  // Slot messages and messages of the whole build.
  const auto empty =
      sim::compileProgram(base::JsonObject{{"id", "e"},
                                           {"root", base::JsonObject{{"block", "act.active"},
                                                                     {"charges", base::toJson(createNode("act.charges", sim::BLOCKS()))},
                                                                     {"do", base::JsonArray{}}}}},
                          sim::BLOCKS(), settings());
  const auto emptyPlaced =
      placeErrors(base::make<sim::ProgramDef>({.id = "e", .root = base::JsonObject{{"block", "act.active"}, {"do", base::JsonArray{}}}}),
                  empty->errors, sim::BLOCKS());
  test::deepEqual(emptyPlaced->nodes.map([](base::Ref<PlacedError> n) { return base::JsonArray{base::toJson(n->field), n->text}; }),
                  base::JsonArray{base::JsonArray{"do", "\"Effects\" needs at least one entry: what the cast does"}});
  const base::Array<std::string> buildErrors = {"Program \"x\": its hits trigger on-hit Daemons (proc 1) and it is an on-hit Daemon itself",
                                                "two Programs share the id \"x\""};
  const auto build = placeErrors(def, buildErrors, sim::BLOCKS());
  test::deepEqual(build->top,
                  base::JsonArray{"Its hits trigger on-hit Daemons (proc 1) and it is an on-hit Daemon itself", "Two Programs share the id \"x\""});
  test::equal(humanizeError("stacks \"on: target\" need a unit; put the block inside a delivery or a trigger, or use \"on: self\"", "stk.stack",
                            sim::BLOCKS()),
              "Stacks \"Stack bearer: The unit hit\" need a unit; put the block inside a delivery or a trigger, or use \"Stack bearer: Me\"");
  test::equal(humanizeError("a shot needs something in onHit or onEnd", "del.line", sim::BLOCKS()),
              "A shot needs something in \"On hit\" or \"On end\"");
  // Garbage in, no exceptions out.
  test::doesNotThrow([&] {
    placeErrors(base::make<sim::ProgramDef>({.id = "x", .root = 5}), {"", "root.do[999999999999] (x): y", "Program \"\": root.a.b.c: d"},
                sim::BLOCKS());
  });
}

CL_TEST("editor: sliders and steps stay inside every parameter's domain") {
  for (const auto& spec : sim::BLOCKS().values()) {
    for (const auto& [name, ps] : spec->params.entries()) {
      const auto number = ps.tryAs<sim::ParamSpecNumber>();
      if (!number) continue;
      const auto d = base::make<NumberDomain>({.min = number->min, .max = number->max, .integer = number->integer});
      const auto what = base::cat(spec->id, ".", name);
      const auto hi = sliderMax(d);
      if (sliderScale(d) != Scale::lin) test::equal(hi, SLIDER_STEPS, what);
      test::equal(fromSlider(d, 0), number->min, what);
      test::equal(fromSlider(d, hi), number->max, what);
      double last = -base::Infinity;
      for (double pos = 0; pos <= hi; pos++) {
        const auto v = fromSlider(d, pos);
        test::ok(validParam(ps, v), base::cat(what, ": ", v));
        test::ok(v >= last, base::cat(what, ": the slider runs one way"));
        last = v;
      }
      const auto probe = number->def.orElse(number->min);
      const auto back = fromSlider(d, toSlider(d, probe));
      test::ok(base::abs(back - probe) <= base::max(stepFor(d), probe * 0.05), base::cat(what, ": ", probe, " -> ", back));
      if (number->integer.orElse(false)) test::equal(stepFor(d), 1, what);
    }
  }
  test::equal(stepFor(base::make<NumberDomain>({.min = 0, .max = 1})), 0.05);
  test::equal(sliderScale(base::make<NumberDomain>({.min = 0.5, .max = 600})), Scale::log);
}

CL_TEST("editor: amounts keep their shortest form") {
  const base::Record<double> expected{{"flat", 70}};
  for (const auto& stat : sim::BODY_SCALE_STATS()) expected.set(base::str(stat->key), stat->key == sim::BodyScaleKey::compute ? 0.6 : 0);
  expected.set("perStack", 0);
  expected.set("perMetre", 0);
  test::deepEqual(amountParts(base::JsonObject{{"flat", 70}, {"compute", 0.6}}), expected);
  for (const auto& stat : sim::BODY_SCALE_STATS()) {
    const base::Json amount = base::JsonObject{{"flat", 12}, {base::str(stat->key), stat->amtCap}};
    test::deepEqual(amountValue(amountParts(amount)), amount);
  }
  test::equal(base::toJson(amountValue(amountParts(40))), 40);
  test::deepEqual(amountValue(amountParts(base::JsonObject{{"flat", 0}, {"weaponPower", 1.1}})), base::JsonObject{{"weaponPower", 1.1}});
  test::equal(base::toJson(amountValue(amountParts("x"))), 0);
  for (const auto& p : ALL()) {
    walkNodes(p, [&](base::Ref<PlainNode> n, std::string) {
      const auto spec = sim::BLOCKS()[n->block];
      for (const auto& [name, ps] : spec->params.entries()) {
        if (!ps.is<sim::ParamSpecAmount>() || !n->has(name)) continue;
        const auto v = base::toJson(amountValue(amountParts((*n)[name])));
        test::ok(validParam(ps, v), base::cat(p->id, " ", n->block, ".", name));
        test::deepEqual(amountParts(v), amountParts((*n)[name]));
      }
    });
  }
  test::ok(isNode(base::JsonObject{{"block", "x"}}) && !isNode(nullptr) && !isNode(base::JsonArray{}));
}

CL_TEST("editor: undo and redo step through the edits; edits of one field in quick succession are one step") {
  const auto def = clone(*botPrograms().find([](base::Ref<sim::ProgramDef> p) { return p->id == "needle"; }));
  const auto h = base::create<EditHistory>(def);
  test::equal(h->canUndo(), false);
  const auto line = nodeAt(def, "root.do[0]");
  // A slider drag: many values of one field within a moment are one step.
  const base::Array<double> ranges{12, 11, 10, 9};
  for (double i = 0; i < ranges.length(); i++) {
    line.asObject().set("range", ranges[i]);
    h->record(def, "root.do[0]|p:range", 1000 + i * 50);
  }
  def->name = "Thin Needle";
  h->record(def, "header|name", 1300);
  // A structural edit never merges.
  addChild(def, "root.do[0]", "onHit", createNode("cc.slow", sim::BLOCKS()), sim::BLOCKS());
  h->record(def, base::none, 1310);
  const auto back1 = *h->undo();
  const auto onHit = back1->root["do"][0]["onHit"];
  test::equal(onHit.isArray() ? base::Json(onHit.asArray().length()) : base::Json(false), 1, "the added slow is gone");
  const auto back2 = *h->undo();
  test::equal(back2->name, "Needle", "then the name");
  const auto back3 = *h->undo();
  test::equal(nodeAt(back3, "root.do[0]")["range"], 13, "then the whole drag at once");
  test::equal(h->undo(), base::none, "nothing before the start");
  test::equal(nodeAt(*h->redo(), "root.do[0]")["range"], 9, "redo brings the drag back");
  test::equal(h->canRedo(), true);
  // A new edit after an undo drops what could have been redone.
  const auto now = *h->redo();
  now->name = "Other";
  h->record(now, "header|name", 9000);
  test::equal(h->canRedo(), false);
  // The same field after a pause is a new step; an unchanged definition records nothing.
  now->name = "Other 2";
  h->record(now, "header|name", 12000);
  h->record(now, "header|name", 12001);
  test::equal((*h->undo())->name, "Other");
  h->reset(now);
  test::equal(h->canUndo() || h->canRedo(), false, "opening another Program starts over");
}

CL_TEST("editor: parameters that do nothing in the combination are named with the reason") {
  // Damage without a percentage part: the share and its cap do nothing; per metre counts only below a skillshot.
  const auto lance = clone(*botPrograms().find([](base::Ref<sim::ProgramDef> p) { return p->id == "lance"; }));
  const auto dmg = inertParams(lance, "root.do[0].onHit[0]", sim::BLOCKS());
  test::ok(dmg.has("pct") && dmg.has("pctCap"));
  test::ok(!dmg.has("amount.perMetre"), "below a skillshot's hits the distance counts");
  test::ok(dmg.has("amount.perStack"));
  const auto n = nodeAt(lance, "root.do[0].onHit[0]");
  n.asObject().set("pctOf", "max");
  test::ok(inertParams(lance, "root.do[0].onHit[0]", sim::BLOCKS()).has("pctCap"), "a share of 0 has nothing to cap");
  n.asObject().set("pct", 0.05);
  test::ok(!inertParams(lance, "root.do[0].onHit[0]", sim::BLOCKS()).has("pctCap"));
  // A ground circle below another delivery lies where that delivery hit: its range is not used.
  const auto mire = clone(*botPrograms().find([](base::Ref<sim::ProgramDef> p) { return p->id == "mire"; }));
  test::ok(!inertParams(mire, "root.do[0]", sim::BLOCKS()).has("range"), "at cast level the range pulls the point in");
  const auto nested = base::make<sim::ProgramDef>(
      {.id = "x",
       .root =
           base::JsonObject{{"block", "act.active"},
                            {"do", base::JsonArray{base::JsonObject{
                                       {"block", "del.line"},
                                       {"range", 10},
                                       {"width", 1},
                                       {"speed", 20},
                                       {"onHit", base::JsonArray{base::JsonObject{
                                                     {"block", "del.circle"},
                                                     {"range", 8},
                                                     {"radius", 2},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}}}}}}}}}});
  test::match(inertParams(nested, "root.do[0].onHit[0]", sim::BLOCKS()).get("range").orElse(""), "where that delivery hit");
  test::equal(inertParams(nested, "root.do[0].onHit[0].effects[0]", sim::BLOCKS()).has("amount.perMetre"), false,
              "the distance the shot flew carries down to what its hit sets off");
  test::equal(inertParams(mire, "root.do[0].atPoint[0].effects[0]", sim::BLOCKS()).has("amount.perMetre"), true,
              "no shot above: nothing counts metres");
  // A timer that runs once has no interval; a stun's extra per metre counts only below a skillshot.
  const auto timer = base::make<sim::ProgramDef>(
      {.id = "t",
       .root = base::JsonObject{{"block", "act.active"},
                                {"do", base::JsonArray{base::JsonObject{
                                           {"block", "del.delay"},
                                           {"seconds", 1},
                                           {"repeat", 1},
                                           {"then", base::JsonArray{base::JsonObject{
                                                        {"block", "del.nova"},
                                                        {"radius", 3},
                                                        {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}}}}}}}}}});
  test::ok(inertParams(timer, "root.do[0]", sim::BLOCKS()).has("interval"));
  const auto stun = inertParams(timer, "root.do[0].then[0].effects[0]", sim::BLOCKS());
  test::ok(stun.has("perMetre") && stun.has("maxSeconds"));
  // Directly in the always-on part a buff lasts while the Program is on.
  const auto passive = base::make<sim::ProgramDef>(
      {.id = "p",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "plating"}, {"amount", 10}, {"seconds", 5}}}}}});
  test::match(inertParams(passive, "root.standing[0]", sim::BLOCKS()).get("seconds").orElse(""), "as long as the Program is on");
  // Consuming stacks adds none and lets none fade.
  const auto consume = base::make<sim::ProgramDef>(
      {.id = "c",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"do", base::JsonArray{base::JsonObject{
                      {"block", "del.target_enemy"},
                      {"range", 8},
                      {"effects", base::JsonArray{base::JsonObject{{"block", "stk.stack"}, {"key", "mark"}, {"op", "consume"}}}}}}}}});
  const auto st = inertParams(consume, "root.do[0].effects[0]", sim::BLOCKS());
  test::ok(st.has("add") && st.has("seconds") && st.has("threshold") && !st.has("max"));
  // Without direct hits the proc coefficient counts nothing.
  test::equal(hasDirectHits(lance), true);
  test::equal(hasDirectHits(passive), false);
  // Every example and bot Program: reasons are plain sentences.
  for (const auto& p : ALL()) {
    walkNodes(p, [&](base::Ref<PlainNode>, std::string path) {
      for (const auto& why : inertParams(p, path, sim::BLOCKS()).values())
        test::match(why, R"(^[A-Z"].*\.$)", base::cat(p->id, " ", path, ": ", why));
    });
  }
}

CL_TEST("editor: a new block starts with values that fit where it goes") {
  const auto zoneProgram = base::make<sim::ProgramDef>(
      {.id = "z",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"do", base::JsonArray{base::JsonObject{
                      {"block", "del.circle"},
                      {"range", 10},
                      {"radius", 3},
                      {"atPoint", base::JsonArray{base::JsonObject{{"block", "wld.zone"}, {"radius", 3}, {"seconds", 3}, {"interval", 0.5}}}}}}}}});
  // Damage below a zone: sixty per cast split over six pulses, not sixty on every pulse.
  const auto inZone = placeContext(zoneProgram, "root.do[0].atPoint[0]", "effects", sim::BLOCKS());
  test::equal(inZone->runs, 6);
  test::equal(inZone->hasUnit, true);
  test::equal((*createNode("dmg.direct", sim::BLOCKS(), 0, inZone))["amount"], 8, "45 for an area over 6 pulses, rounded");
  // A single target keeps the full value; a timer that runs three times splits it.
  const auto shot = clone(*botPrograms().find([](base::Ref<sim::ProgramDef> p) { return p->id == "needle"; }));
  test::equal((*createNode("dmg.direct", sim::BLOCKS(), 0, placeContext(shot, "root.do[0]", "onHit", sim::BLOCKS())))["amount"], 60);
  const auto timer = base::make<sim::ProgramDef>(
      {.id = "t",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"do", base::JsonArray{base::JsonObject{{"block", "del.delay"}, {"seconds", 1}, {"repeat", 3}, {"then", base::JsonArray{}}}}}}});
  const auto inTimer = placeContext(timer, "root.do[0]", "then", sim::BLOCKS());
  test::equal(inTimer->runs, 3);
  test::equal(inTimer->atCast, true, "a timer keeps the aim of the cast");
  // A condition at cast level reads the owner (there is no unit); inside a delivery the unit hit.
  const auto atCast = placeContext(shot, "root", "do", sim::BLOCKS());
  test::equal((*createNode("cnd.hp", sim::BLOCKS(), 0, atCast))["who"], "self");
  test::equal((*createNode("cnd.hp", sim::BLOCKS(), 0, placeContext(shot, "root.do[0]", "onHit", sim::BLOCKS())))["who"], "target");
  test::equal((*createNode("stk.stack", sim::BLOCKS(), 0, atCast))["on"], "self");
  // And it compiles where it was put: a condition added at cast level is valid at once.
  const auto withCondition = clone(shot);
  addChild(withCondition, "root", "do", createNode("cnd.hp", sim::BLOCKS(), 0, atCast), sim::BLOCKS());
  addChild(withCondition, "root.do[1]", "then",
           createNode("def.shield", sim::BLOCKS(), 0, placeContext(withCondition, "root.do[1]", "then", sim::BLOCKS())), sim::BLOCKS());
  test::deepEqual(sim::compileProgram(base::toJson(withCondition), sim::BLOCKS(), settings())->errors, base::JsonArray{});
}
}  // namespace cl::client
