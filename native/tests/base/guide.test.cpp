// Every rule of port/guide.md that the worked example does not already exercise, written out once and run, so that
// the guide cannot promise a form that does not compile or does not behave as the TypeScript does. The TypeScript
// each test stands for is quoted above it.
#include <string>
#include <tuple>
#include <variant>

#include "base/inexact.h"
#include "tests/base/vectors.h"

namespace cl::guide {

// export type Stops = "walls" | "units";   export type BlockReason = "switch" | "not-ready";
CL_ENUM(Stops, walls, units);
CL_ENUM_NAMED(BlockReason, (switch_, "switch"), (not_ready, "not-ready"));

// interface UnitRules { integrity: number; radius: number }
// interface DroneRules extends UnitRules { lane: string; reward?: number }
struct UnitRules {
  double integrity;
  double radius;
};
CL_FIELDS(UnitRules, integrity, radius);
struct DroneRules : UnitRules {
  std::string lane;
  base::Opt<double> reward = base::none;
};
CL_FIELDS_EXTENDS(DroneRules, UnitRules, lane, reward);

// type SimEvent = { type: "credits"; tick: number; amount: number } | { type: "death"; tick: number; id: number };
CL_ENUM(SimEventTag, credits, death);
struct SimEventCredits {
  SimEventTag type = SimEventTag::credits;
  double tick;
  double amount;
};
CL_FIELDS(SimEventCredits, type, tick, amount);
CL_TAG(SimEventCredits, type);
struct SimEventDeath {
  SimEventTag type = SimEventTag::death;
  double tick;
  double id;
};
CL_FIELDS(SimEventDeath, type, tick, id);
CL_TAG(SimEventDeath, type);
using SimEvent = base::Union<SimEventCredits, SimEventDeath>;

// interface Entity { id: number; hp: number; target: Entity | null; tags: string[]; alias: [number, number] }
struct Entity {
  double id;
  double hp;
  base::Null<base::Ref<Entity>> target;
  base::Array<std::string> tags;
  base::Array<double> alias;
};
CL_FIELDS(Entity, id, hp, target, tags, alias);

// export const CELL = 0.5;   const NAME = "district";   (module-level numbers and texts are plain constants)
inline constexpr double CELL = 0.5;
const std::string NAME = "district";

// const TABLE: number[] = [1, 2, 4];   (module level: a function with the value inside)
static base::Array<double> TABLE() {
  static thread_local const base::Array<double> value = {1, 2, 4};
  return value;
}

// const cache = new Map<string, number>();   let calls = 0;   (module-level state)
static base::Map<std::string, double> cache() {
  static thread_local const base::Map<std::string, double> value;
  return value;
}
static base::Cell<double> calls() {
  static thread_local const base::Cell<double> value(0);
  return value;
}

// class Pricer implements Counter { private total = 0; constructor(private rate: number) {}
//   add(n: number): this { this.total += n * this.rate; return this; }   get sum(): number { return this.total; } }
class Counter {
 public:
  virtual ~Counter() = default;
  virtual double sum() = 0;
};
class Pricer : public Counter, public base::Self {
 public:
  explicit Pricer(double rate) : rate(rate) {}
  base::Ref<Pricer> add(double n) {
    total += n * rate;
    return base::self(this);
  }
  double sum() override { return total; }

 private:
  double total = 0;
  double rate;
};

// class PackageError extends Error { constructor(message: string, readonly code: string) { super(message); } }
class PackageError : public base::Error {
 public:
  PackageError(const std::string& message, std::string code) : base::Error(message), code(std::move(code)) {}
  std::string code;
};

static double sumAbove(base::Array<double> list, double floor_, base::Opt<double> cap = base::none);

// function sumAbove(list: number[], floor: number, cap?: number): number
static double sumAbove(base::Array<double> list, double floor_, base::Opt<double> cap) {
  double total = 0;
  for (const auto& v : list) {
    if (v > floor_) total += v;
  }
  return cap.has() ? base::min(total, *cap) : total;
}

CL_TEST("guide: records with a base, optional fields and literals") {
  // const d: DroneRules = { integrity: 10, radius: 0.5, lane: "mid" };
  const auto d = base::make<DroneRules>({{.integrity = 10, .radius = 0.5}, "mid"});
  test::equal(d->integrity, 10);
  test::ok(!d->reward.has());
  // d.reward ??= 3;   const r = d.reward ?? 0;
  if (!d->reward.has()) d->reward = 3;
  test::equal(d->reward.orElse(0), 3);
  // const u: UnitRules = d;   (a DroneRules is a UnitRules)
  const base::Ref<UnitRules> u = d;
  u->radius = 1;
  test::equal(d->radius, 1);
  // const copy = { ...d, lane: "top" };
  const auto copy = base::make<DroneRules>(*d);
  copy->lane = "top";
  test::equal(d->lane, "mid");
  test::equal(base::stringify(copy), R"({"integrity":10,"radius":1,"lane":"top","reward":3})");
}

CL_TEST("guide: unions, narrowing, common fields and switch") {
  // const events: SimEvent[] = [{ type: "credits", tick: 3, amount: 5 }, { type: "death", tick: 4, id: 7 }];
  const base::Array<SimEvent> events{base::make<SimEventCredits>({.tick = 3, .amount = 5}), base::make<SimEventDeath>({.tick = 4, .id = 7})};
  double credits = 0;
  double lastTick = 0;
  double deaths = 0;
  for (const auto& ev : events) {
    // if (ev.type === "credits") credits += ev.amount;
    if (const auto evCredits = ev.tryAs<SimEventCredits>()) credits += evCredits->amount;
    // lastTick = ev.tick;   (a field every alternative has)
    lastTick = CL_GET(ev, tick);
    // switch (ev.type) { case "death": deaths++; break; default: break; }
    switch (CL_GET(ev, type)) {
      case SimEventTag::death:
        deaths++;
        break;
      default:
        break;
    }
  }
  test::equal(credits, 5);
  test::equal(lastTick, 4);
  test::equal(deaths, 1);
  // events.sort((a, b) => b.tick - a.tick);
  events.sort([](SimEvent a, SimEvent b) { return CL_GET(b, tick) - CL_GET(a, tick); });
  test::ok(events[0].is<SimEventDeath>());
  // a value that is a string or a number:   let v: string | number = 5;   if (typeof v === "number") v += 1;
  std::variant<std::string, double> v = 5.0;
  if (std::holds_alternative<double>(v)) v = std::get<double>(v) + 1;
  test::equal(std::get<double>(v), 6);
}

CL_TEST("guide: objects alias, null is told apart from an object, optional chains") {
  // const a: Entity = { id: 1, hp: 10, target: null, tags: [], alias: [0, 0] };   const b = { ...a, id: 2, target: a };
  const auto a = base::make<Entity>({.id = 1, .hp = 10, .target = base::none, .tags = {}, .alias = {0, 0}});
  const auto b = base::make<Entity>(*a);
  b->id = 2;
  b->target = a;
  // The spread copied the reference to the tags, not the tags.
  b->tags.push("shared");
  test::equal(a->tags.length(), 1);
  // b.target.hp -= 4;   const hp = b.target?.hp ?? 0;   const none = a.target?.hp ?? -1;
  b->target->hp -= 4;
  test::equal(a->hp, 6);
  const double hp = b->target ? b->target->hp : 0;
  const double none = a->target ? a->target->hp : -1;
  test::equal(hp, 6);
  test::equal(none, -1);
  // if (b.target === a) ...   if (!a.target) ...   a.alias[1] = 9;   a.alias[0]++;
  test::ok(b->target == a && !a->target);
  a->alias.set(1, 9);
  a->alias.set(0, a->alias[0] + 1);
  test::deepEqual(a->alias, base::Array<double>{1, 9});
  // Reading a field by a computed name:   (a as any)[key]
  test::equal(base::field<double>(a, "hp"), 6);
  // Object.keys(a)
  test::deepEqual(base::toJson(a).asObject().keys(), base::Array<std::string>{"id", "hp", "target", "tags", "alias"});
}

CL_TEST("guide: module-level values and state, classes, errors") {
  test::equal(TABLE()[2], 4);
  test::equal(base::cat(NAME, " ", CELL), "district 0.5");
  cache().set("k", 1);
  calls().set(calls().get() + 1);
  test::equal(*cache().get("k") + calls().get(), 2);
  // const p = new Pricer(2).add(3).add(4);   p.sum
  const auto p = base::create<Pricer>(2)->add(3)->add(4);
  test::equal(p->sum(), 14);
  const base::Ref<Counter> counter = p;
  test::ok(counter.is<Pricer>());
  // try { throw new PackageError("bad", "E1"); } catch (e) { if (e instanceof PackageError) code = e.code; else throw e; }
  std::string code;
  try {
    throw PackageError("bad", "E1");
  } catch (const PackageError& e) {
    code = e.code;
    test::equal(e.message(), "bad");
  }
  test::equal(code, "E1");
  test::throws([] { throw base::Error("limit reached"); }, "limit");
}

CL_TEST("guide: numbers, truthiness, strings") {
  // const n = 7;   n % 2;   n / 2;   n >> 1;   (n & 4) !== 0;   n | 0;   ~~(n / 2)
  const double n = 7;
  test::equal(base::mod(n, 2), 1);
  test::equal(n / 2, 3.5);
  test::equal(base::shr(n, 1), 3);
  test::ok(base::bitAnd(n, 4) != 0);
  test::equal(base::bitOr(n / 2, 0), 3);
  // if (n) ...   const d = a.d - b.d || a.id - b.id;   const s = ""; if (!s) ...
  test::ok(base::truthy(n));
  const double same = 3;
  test::equal(base::truthyOr(n - 7, same - 2), 1);
  const std::string s;
  test::ok(s.empty());
  // `${n} of ${TABLE.length}`   String(n)   n.toFixed(1)   s.length   key < other
  test::equal(base::cat(n, " of ", TABLE().length()), "7 of 3");
  test::equal(base::str(n) + base::toFixed(n, 1), "77.0");
  test::equal(base::length("héé"), 3);
  test::ok(base::less("a.10", "a.9"));
  // const kind: Stops = "walls";   kind === "walls";   `stops at ${kind}`;   const r: BlockReason = "not-ready"
  const Stops kind = Stops::walls;
  test::ok(kind == Stops::walls);
  test::equal(base::cat("stops at ", base::str(kind), " / ", base::str(BlockReason::not_ready), " / ", base::str(BlockReason::switch_)),
              "stops at walls / not-ready / switch");
  test::equal(sumAbove({1, 5, 9}, 2), 14);
  test::equal(sumAbove({1, 5, 9}, 2, 10), 10);
}

CL_TEST("guide: lists, records, tuples, closures, loops") {
  // const list = [3, 1, 2];   const [first, second] = pair();   list.splice(1, 1, ...more);   [...list, 9]
  const base::Array<double> list{3, 1, 2};
  const auto pair = [] {
    return std::tuple<double, std::string>{1, "one"};
  };
  const auto [first, second] = pair();
  test::equal(base::cat(first, second), "1one");
  const base::Array<double> more{7, 8};
  list.splice(1, 1, more);
  test::deepEqual(list.concat(base::Array<double>{9}), base::Array<double>{3, 7, 8, 2, 9});
  // const byId: Record<string, number> = {};   byId[key] = (byId[key] ?? 0) + 1;   for (const key in byId) ...
  const base::Record<double> byId;
  for (const auto& key : base::Array<std::string>{"b", "a", "b"}) byId.set(key, byId.get(key).orElse(0) + 1);
  std::string seen;
  for (const auto& key : byId.keys()) seen += key;
  for (const auto& [key, value] : byId) seen += base::str(value);
  test::equal(seen, "ba21");
  test::deepEqual(byId.keys().sort(), base::Array<std::string>{"a", "b"});
  // outer: for (const x of list) { for (const y of more) { if (y > x) continue outer; } hits++; }
  double hits = 0;
  for (const auto& x : list) {
    const bool skip = [&] {
      for (const auto& y : more) {
        if (y > x) return true;
      }
      return false;
    }();
    if (skip) continue;
    hits++;
  }
  test::equal(hits, 1);
  // function depth(n: number): number { return n <= 0 ? 0 : 1 + depth(n - 1); }   (nested and recursive)
  base::Fn<double(double)> depth;
  depth = [&](double level) {
    return level <= 0 ? 0 : 1 + depth(level - 1);
  };
  test::equal(depth(4), 4);
  // const adders = [1, 2].map((k) => (x: number) => x + k);   (closures that escape capture by value)
  const auto adders = base::Array<double>{1, 2}.map([](double k) { return base::Fn<double(double)>([=](double x) { return x + k; }); });
  test::equal(adders[1](10), 12);
  // const best = list.find((x) => x > 7);   const last = list.pop()!;   list.length = 0;
  test::equal(*list.find([](double x) { return x > 7; }), 8);
  test::equal(*list.pop(), 2);
  list.setLength(0);
  test::equal(list.length(), 0);
}

CL_TEST("guide: dynamic values") {
  // function width(p: Record<string, unknown>): number { return typeof p.range === "number" ? p.range : Array.isArray(p.area) ? p.area.length : 0; }
  const auto width = [](base::Record<base::Json> p) {
    const base::Json range = p.get("range").orElse(base::Json());
    const base::Json area = p.get("area").orElse(base::Json());
    return range.isNumber() ? range.asNumber() : area.isArray() ? area.asArray().length() : 0;
  };
  test::equal(width(base::Json::parse(R"({"range":4})").asObject()), 4);
  test::equal(width(base::Json::parse(R"({"area":[1,2]})").asObject()), 2);
  test::equal(width(base::Json::parse("{}").asObject()), 0);
  // const def = JSON.parse(text) as DroneRules;   JSON.stringify(def)
  const auto def = base::parse<base::Ref<DroneRules>>(R"({"integrity":1,"radius":2,"lane":"mid"})");
  test::equal(base::stringify(def), R"({"integrity":1,"radius":2,"lane":"mid"})");
}

// for (const mode of ["4v4", "2v2"]) { test(`made in a loop (${mode})`, () => { assert.ok(mode.length === 3); }); }
CL_TESTS() {
  for (const auto& mode : base::Array<std::string>{"4v4", "2v2"}) {
    test::add(base::cat("made in a loop (", mode, ")"), [=] { test::ok(base::length(mode) == 3); });
  }
}

// Math.hypot(3, 4) === 5; Math.hypot(1e200, 1e200) is finite; Math.hypot(0, 0) === 0     (values of Node 22)
CL_TEST("Math.hypot as V8 computes it") {
  test::equal(base::inexact::hypot(3, 4), 5);
  test::equal(base::inexact::hypot(0, 0), 0);
  test::equal(base::inexact::hypot(1e200, 1e200), 1.414213562373095e+200);
  test::equal(base::inexact::hypot(0.1, 0.2), 0.223606797749979);
  test::equal(base::inexact::hypot(-52, 0.5), 52.002403790594144);
}

// interface Spec { id: string; resolve: (n: number) => number }   JSON.stringify(spec) leaves `resolve` out
struct SpecWithFunction {
  std::string id;
  base::Fn<double(double)> resolve;
};
CL_FIELDS(SpecWithFunction, id, resolve);

CL_TEST("a function in a record is left out of JSON, as JSON.stringify leaves it out") {
  const auto spec = base::make<SpecWithFunction>({.id = "x", .resolve = [](double n) { return n * 2; }});
  test::equal(base::stringify(spec), R"({"id":"x"})");
  const auto copy = base::deepClone(spec);
  test::equal(copy->id, "x");
  test::ok(!copy->resolve);
}

// type Compact = number | Record<string, number>;   JSON.stringify({ amount: 5 }), JSON.stringify({ amount: { flat: 5 } })
struct WithVariant {
  std::variant<double, base::Record<double>> amount;
};
CL_FIELDS(WithVariant, amount);

CL_TEST("a union of a number and an object in JSON") {
  test::equal(base::stringify(base::make<WithVariant>({.amount = 5.0})), R"({"amount":5})");
  const auto read = base::parse<base::Ref<WithVariant>>(R"({"amount":{"flat":5}})");
  test::equal(std::get<base::Record<double>>(read->amount)["flat"], 5);
  test::equal(base::stringify(read), R"({"amount":{"flat":5}})");
}

// interface PlainNode { block: string; [key: string]: unknown }
struct OpenNode : base::Record<base::Json> {
  std::string block;
};
CL_FIELDS(OpenNode, block);

CL_TEST("a record with an index signature keeps the keys it does not declare, in their order") {
  const auto node = base::parse<base::Ref<OpenNode>>(R"({"budget":3,"block":"dmg.direct","amount":{"flat":5}})");
  test::equal(node->block, "dmg.direct");
  test::equal((*node)["budget"].asNumber(), 3);
  test::equal(base::stringify(node), R"({"budget":3,"block":"dmg.direct","amount":{"flat":5}})");
  node->block = "dmg.dot";
  node->set("seconds", 2.0);
  test::equal(base::stringify(node), R"({"budget":3,"block":"dmg.dot","amount":{"flat":5},"seconds":2})");
  // { block: "cnd.hp", below: 0.5 }
  const auto made = base::make<OpenNode>({base::Record<base::Json>{{"below", 0.5}}, "cnd.hp"});
  test::equal(base::stringify(made), R"({"block":"cnd.hp","below":0.5})");
}

// interface Hit { program?: string | null }   {}, { program: null } and { program: "x" } are three things on the wire
struct HitWithNull {
  base::Opt<base::Null<std::string>> program = base::none;
};
CL_FIELDS(HitWithNull, program);

CL_TEST("an optional field that may be null keeps absent, null and a value apart through JSON") {
  test::equal(base::stringify(base::parse<base::Ref<HitWithNull>>("{}")), "{}");
  test::equal(base::stringify(base::parse<base::Ref<HitWithNull>>(R"({"program":null})")), R"({"program":null})");
  test::equal(base::stringify(base::parse<base::Ref<HitWithNull>>(R"({"program":"x"})")), R"({"program":"x"})");
  test::equal(base::stringify(base::deepClone(base::parse<base::Ref<HitWithNull>>(R"({"program":null})"))), R"({"program":null})");
}

// interface Wire { id: number; name: string; buffs: string[] }   made as { buffs, id, name }
struct WireOrdered {
  double id;
  std::string name;
  base::Array<std::string> buffs;
};
CL_FIELDS(WireOrdered, id, name, buffs);
CL_JSON_ORDER(WireOrdered, buffs, id);

CL_TEST("a record written in the order the source makes its keys") {
  const auto w = base::make<WireOrdered>({.id = 1, .name = "a", .buffs = {}});
  test::equal(base::stringify(w), R"({"buffs":[],"id":1,"name":"a"})");
  test::equal(base::parse<base::Ref<WireOrdered>>(R"({"id":2,"name":"b","buffs":["x"]})")->name, "b");
}

}  // namespace cl::guide
