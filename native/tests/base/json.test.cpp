// JSON as JavaScript reads and writes it (against Node on real game files and on hand-picked texts), and typed records,
// enums and unions through their field lists.
//
// The game files are frozen copies in vectors/content/, taken from content/ together with the digests Node recorded for
// them in vectors.json. Copies and digests belong together and never change; content/ changes freely without Node.
#include <string>
#include <tuple>

#include "tests/base/vectors.h"

namespace test = cl::test;
namespace base = cl::base;
using cl::basetest::vectors;
using cl::basetest::vectorsPath;

namespace {

CL_ENUM(DamageType, kinetic, tech, override_);
CL_ENUM_NAMED(Mode, (_4v4, "4v4"), (_4v4_human, "4v4-human"));
CL_ENUM(ShapeKind, capsule, disc);

struct Point {
  double x;
  double y;
};
CL_FIELDS(Point, x, y);

struct CapsuleShape {
  ShapeKind shape = ShapeKind::capsule;
  std::string tag;
  base::Ref<Point> a;
  base::Ref<Point> b;
  double r;
};
CL_FIELDS(CapsuleShape, shape, tag, a, b, r);
CL_TAG(CapsuleShape, shape);

struct DiscShape {
  ShapeKind shape = ShapeKind::disc;
  std::string tag;
  double x;
  double y;
  double r;
};
CL_FIELDS(DiscShape, shape, tag, x, y, r);
CL_TAG(DiscShape, shape);

using WalkShape = base::Union<CapsuleShape, DiscShape>;

struct Unit {
  std::string id;
  DamageType type;
  Mode mode;
  base::Null<std::string> lane;
  base::Opt<double> bonus;
  base::Array<WalkShape> shapes;
  base::Record<double, DamageType> resist;
  std::tuple<std::string, double> pair;
  bool default_;
};
CL_FIELDS(Unit, id, type, mode, lane, bonus, shapes, resist, pair, default_);

struct Base {
  double hp;
};
CL_FIELDS(Base, hp);
struct Derived : Base {
  double extra;
};
CL_FIELDS_EXTENDS(Derived, Base, extra);

struct Replace {
  std::string replace;
};
CL_FIELDS(Replace, replace);
struct Buy {
  std::string buy;
  base::Opt<double> count;
};
CL_FIELDS(Buy, buy, count);

const char* const kUnit =
    R"({"id":"u1","type":"override","mode":"4v4-human","lane":null,"shapes":[{"shape":"disc","tag":"t","x":1,"y":2,"r":3},)"
    R"({"shape":"capsule","tag":"c","a":{"x":0,"y":0},"b":{"x":1,"y":1},"r":0.5}],"resist":{"tech":0.5,"kinetic":1},"pair":["a",2],"default":true})";

}  // namespace

CL_TEST("json: nesting counts open arrays and objects, with a hard recursion limit") {
  const auto nested = [](std::size_t levels) {
    return std::string(levels, '[') + "0" + std::string(levels, ']');
  };
  test::equal(base::Json::parse(nested(128)).stringify(), nested(128));
  test::throws([&] { base::Json::parse(nested(129)); }, "nested too deeply");
  test::throws([&] { base::Json::parse(nested(20'000), 20'000); }, "nested too deeply");
  test::equal(base::Json::parse(R"([{"x":1},{}])", 2).stringify(), R"([{"x":1},{}])");
  test::throws([] { base::Json::parse(R"([{"x":{}}])", 2); }, "nested too deeply");
}

CL_TEST("json: every frozen game file is read and written as Node does") {
  double files = 0;
  for (const base::Json& c : vectors()["jsonFiles"].asArray()) {
    const std::string& path = c["path"].asString();
    const base::Json value = base::readJsonFile(vectorsPath("content/" + path));
    const std::string compact = value.stringify();
    base::StateHash compactHash;
    compactHash.str(compact);
    test::equal(base::length(compact), c["compactLength"].asNumber(), path + ": length of JSON.stringify");
    test::equal(compactHash.digest(), c["compact"].asString(), path + ": JSON.stringify");
    base::StateHash prettyHash;
    prettyHash.str(value.stringify(2));
    test::equal(prettyHash.digest(), c["pretty"].asString(), path + ": JSON.stringify with indent 2");
    ++files;
  }
  test::ok(files >= 40, "the frozen copies in vectors/content/ were found");
}

CL_TEST("json: texts with escapes, key orders, numbers at the edges") {
  for (const base::Json& c : vectors()["jsonTexts"].asArray()) {
    const base::Json value = base::Json::parse(c["text"].asString());
    test::equal(value.stringify(), c["compact"].asString(), c["text"].asString());
    test::equal(value.stringify(2), c["pretty"].asString(), c["text"].asString());
  }
}

CL_TEST("json: what JSON.parse rejects is rejected") {
  for (const base::Json& text : vectors()["jsonBad"].asArray()) {
    test::throws([&] { base::Json::parse(text.asString()); }, "JSON: ", "\"" + text.asString() + "\"");
  }
}

CL_TEST("json: dynamic values behave as JavaScript values") {
  const base::Json value = base::Json::parse(R"({"n":1.5,"s":"x","b":false,"z":null,"list":[1,"two"],"o":{"k":0}})");
  test::equal(value["n"].asNumber(), 1.5);
  test::equal(value["list"][1].asString(), "two");
  test::ok(value["missing"].isUndefined() && value["list"][9].isUndefined());
  test::ok(value["z"].isNull() && value["z"].isNullish() && !value["b"].isNullish());
  test::equal(value["n"].typeOf(), "number");
  test::equal(value["z"].typeOf(), "object");
  test::equal(value["list"].typeOf(), "object");
  test::ok(value["list"].isArray() && !value["list"].isObject() && value["o"].isObject());
  test::ok(!value["b"].truthy() && !value["z"].truthy() && value["o"].truthy() && !value["o"]["k"].truthy());
  test::throws([&] { static_cast<void>(value["s"].asNumber()); }, "expected a number, got string");

  const base::Json alias = value["o"];
  alias.asObject().set("k", 7);
  test::equal(value["o"]["k"].asNumber(), 7, "an object is shared, not copied");
  test::ok(value["o"] == alias && !(value["o"] == base::Json::parse(R"({"k":7})")), "=== is identity for objects");
  test::ok(value["o"].deepEquals(base::Json::parse(R"({"k":7})")));
  const base::Json clone = value.deepClone();
  clone["o"].asObject().set("k", 8);
  test::equal(value["o"]["k"].asNumber(), 7, "a deep clone shares nothing");
  test::equal(base::str(value["list"]), "1,two");
}

CL_TEST("reflect: a record is read strictly and written in field order") {
  const auto unit = base::parse<base::Ref<Unit>>(kUnit);
  test::equal(unit->id, "u1");
  test::ok(unit->type == DamageType::override_ && unit->mode == Mode::_4v4_human);
  test::equal(base::str(unit->type), "override");
  test::equal(base::str(unit->mode), "4v4-human");
  test::ok(!unit->lane.has() && !unit->bonus.has());
  test::equal(unit->shapes.length(), 2);
  test::ok(unit->shapes[0].is<DiscShape>() && unit->shapes[1].is<CapsuleShape>());
  test::equal(unit->shapes[1].as<CapsuleShape>()->b->x, 1);
  test::equal(CL_GET(unit->shapes[0], r), 3);
  test::equal(CL_GET(unit->shapes[1], tag), "c");
  test::ok(!unit->shapes[0].tryAs<CapsuleShape>().has());
  test::deepEqual(unit->resist.keys().map([](DamageType t) { return base::str(t); }), base::Array<std::string>{"tech", "kinetic"});
  test::equal(std::get<1>(unit->pair), 2);
  test::ok(unit->default_);
  test::equal(base::stringify(unit), kUnit, "null is written, the absent optional is not, the keyword field has its name");

  test::throws([] { base::parse<base::Ref<Point>>(R"({"x":1})"); }, "value.y: missing");
  test::throws([] { base::parse<base::Ref<Point>>(R"({"x":1,"y":"2"})"); }, "value.y: expected a number");
  test::throws([] { base::parse<base::Ref<Point>>(R"({"x":1,"y":2,"z":3})"); }, "key \"z\" is not a field");
  test::throws([] { base::parse<DamageType>(R"("magic")"); }, "declared literals");
  test::throws([] { base::parse<WalkShape>(R"({"shape":"square"})"); }, "no alternative");
  test::ok(!base::enumFrom<Mode>("5v5").has() && base::enumFrom<Mode>("4v4") == Mode::_4v4);
  test::equal(base::enumNames<DamageType>().size(), 3U);
}

CL_TEST("reflect: records with a base, unions told apart by their keys, comparison and copies") {
  const auto derived = base::parse<base::Ref<Derived>>(R"({"hp":5,"extra":1})");
  test::equal(derived->hp + derived->extra, 6);
  test::equal(base::stringify(derived), R"({"hp":5,"extra":1})");

  using Step = base::Union<Replace, Buy>;
  const Step buy = base::parse<Step>(R"({"buy":"augment","count":2})");
  test::ok(buy.is<Buy>());
  test::ok(base::parse<Step>(R"({"replace":"slot"})").is<Replace>());

  const auto a = base::make<Point>({.x = 1, .y = 2});
  const auto b = base::make<Point>({.x = 1, .y = 2});
  test::ok(!(a == b), "two objects");
  test::deepEqual(a, b, "with equal contents");
  const auto c = base::deepClone(a);
  c->x = 0;
  test::equal(a->x, 1);
  test::notDeepEqual(a, c);
  test::deepEqual(base::Array<base::Ref<Point>>{a}, base::Json::parse(R"([{"x":1,"y":2}])"));
}
