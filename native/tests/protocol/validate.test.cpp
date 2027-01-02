#include "protocol/validate.h"
#include "base/inexact.h"
#include "base/test.h"
#include "protocol/messages.h"
#include "sim/systems/transaction.h"

namespace cl::protocol {

CL_FIELDS(Checked<sim::Command>, ok, value, code, detail);

CL_TEST("validateCommand: accepts the four commands and returns fresh canonical copies") {
  const base::Json move = base::JsonObject{{"type", "move"}, {"x", 12.5}, {"y", -3}};
  const auto r = validateCommand(move);
  test::ok(r.ok);
  test::deepEqual(*r.value, base::JsonObject{{"type", "move"}, {"x", 12.5}, {"y", -3}});
  test::notEqual(base::toJson(*r.value), move);
  test::deepEqual(validateCommand(base::JsonObject{{"type", "stop"}}), base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "stop"}}}});
  test::deepEqual(validateCommand(base::JsonObject{{"type", "attack"}, {"target", 7}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "attack"}, {"target", 7}}}});
  test::deepEqual(validateCommand(base::JsonObject{{"type", "attack"}, {"target", 7}, {"allowOwn", false}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "attack"}, {"target", 7}}}});
  test::deepEqual(validateCommand(base::JsonObject{{"type", "attack"}, {"target", 7}, {"allowOwn", true}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "attack"}, {"target", 7}, {"allowOwn", true}}}});
  test::deepEqual(validateCommand(base::JsonObject{{"type", "attack"}, {"target", 7}, {"keep", true}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "attack"}, {"target", 7}, {"keep", true}}}});
  const auto commit = validateCommand(
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{{"weapon", 2}, {"integrity", 0}}}}}});
  test::deepEqual(
      commit,
      base::JsonObject{{"ok", true},
                       {"value", base::JsonObject{{"type", "commit"},
                                                  {"build", base::JsonObject{{"augments", base::JsonObject{{"weapon", 2}, {"integrity", 0}}}}}}}});
}

CL_TEST("validateCommand: refuses malformed and hostile commands") {
  const base::JsonObject augments;
  for (double i = 0; i < 33; i++) augments.set(base::cat("a", i), 1);
  const base::JsonArray bad = {
      nullptr,
      42,
      "move",
      base::JsonArray{},
      base::JsonArray{base::JsonObject{{"type", "move"}, {"x", 1}, {"y", 1}}},
      base::JsonObject{},
      base::JsonObject{{"type", "fly"}},
      base::JsonObject{{"type", "Move"}, {"x", 1}, {"y", 1}},
      base::JsonObject{{"type", "move"}, {"x", "1"}, {"y", 1}},
      base::JsonObject{{"type", "move"}, {"x", 1}},
      base::JsonObject{{"type", "move"}, {"x", base::Infinity}, {"y", 1}},
      base::JsonObject{{"type", "move"}, {"x", base::NaN}, {"y", 1}},
      base::JsonObject{{"type", "move"}, {"x", 1e9}, {"y", 1}},
      base::JsonObject{{"type", "move"}, {"x", 1}, {"y", 1}, {"extra", true}},
      base::JsonObject{{"type", "stop"}, {"now", true}},
      base::JsonObject{{"type", "attack"}},
      base::JsonObject{{"type", "attack"}, {"target", 0}},
      base::JsonObject{{"type", "attack"}, {"target", -4}},
      base::JsonObject{{"type", "attack"}, {"target", 1.5}},
      base::JsonObject{{"type", "attack"}, {"target", base::inexact::pow(2, 40)}},
      base::JsonObject{{"type", "attack"}, {"target", "7"}},
      base::JsonObject{{"type", "attack"}, {"target", 7}, {"allowOwn", "yes"}},
      base::JsonObject{{"type", "attack"}, {"target", 7}, {"keep", 1}},
      base::JsonObject{{"type", "commit"}},
      base::JsonObject{{"type", "commit"}, {"build", nullptr}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonArray{}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonArray{}}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{{"weapon", "2"}}}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{{"weapon", -1}}}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{{"weapon", 1.5}}}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{{"weapon", 1e6}}}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{{"weapon", base::JsonObject{{"level", 1}}}}}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{{"", 1}}}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{{"a b", 1}}}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::Json::parse(R"({"__proto__": 1})")}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", augments}}}},
      base::Json::parse(R"({"type": "stop", "__proto__": {"x": 1}})"),
  };
  for (const auto& cmd : bad) {
    const auto r = validateCommand(cmd);
    test::equal(r.ok, false, base::cat("accepted ", base::stringify(cmd)));
    if (!r.ok) test::equal(*r.code, ErrorCode::badCommand);
  }
}

CL_TEST("parseClientMessage: accepts every message type") {
  const base::Array<std::tuple<std::string, base::Json>> cases = {
      {R"({"t":"hello","v":1,"name":"Neo"})", base::JsonObject{{"t", "hello"}, {"v", 1}, {"name", "Neo"}}},
      {R"({"t":"hello","v":1,"name":"Neo","token":"abcdefghijklmnop"})",
       base::JsonObject{{"t", "hello"}, {"v", 1}, {"name", "Neo"}, {"token", "abcdefghijklmnop"}}},
      {R"({"t":"create","mode":"1v1","map":"backstreet"})", base::JsonObject{{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}},
      {R"({"t":"config","mode":"4v4","map":"district"})", base::JsonObject{{"t", "config"}, {"mode", "4v4"}, {"map", "district"}}},
      {R"({"t":"join","code":"abcd"})", base::JsonObject{{"t", "join"}, {"code", "ABCD"}}},
      {R"({"t":"seat","seat":3})", base::JsonObject{{"t", "seat"}, {"seat", 3}}},
      {R"({"t":"seat","seat":null})", base::JsonObject{{"t", "seat"}, {"seat", nullptr}}},
      {R"({"t":"figure","figure":"lux"})", base::JsonObject{{"t", "figure"}, {"figure", "lux"}}},
      {R"({"t":"figure","figure":"sudo"})", base::JsonObject{{"t", "figure"}, {"figure", "sudo"}}},
      {R"({"t":"start"})", base::JsonObject{{"t", "start"}}},
      {R"({"t":"leave"})", base::JsonObject{{"t", "leave"}}},
      {R"({"t":"cmd","n":0,"cmd":{"type":"move","x":1,"y":2}})",
       base::JsonObject{{"t", "cmd"}, {"n", 0}, {"cmd", base::JsonObject{{"type", "move"}, {"x", 1}, {"y", 2}}}}},
      {R"({"t":"ping","c":123.5})", base::JsonObject{{"t", "ping"}, {"c", 123.5}}},
      // M7: a room ticket in the hello, queues and parties
      {R"({"t":"hello","v":2,"name":"Neo","ticket":"abcdefghijklmnop_-AB"})",
       base::JsonObject{{"t", "hello"}, {"v", 2}, {"name", "Neo"}, {"ticket", "abcdefghijklmnop_-AB"}}},
      {R"({"t":"hello","v":2,"name":"Neo","token":"abcdefghijklmnop","ticket":"ABCDEFGHIJKLMNOP"})",
       base::JsonObject{{"t", "hello"}, {"v", 2}, {"name", "Neo"}, {"token", "abcdefghijklmnop"}, {"ticket", "ABCDEFGHIJKLMNOP"}}},
      {R"({"t":"queue","mode":"2v2"})", base::JsonObject{{"t", "queue"}, {"mode", "2v2"}}},
      {R"({"t":"unqueue"})", base::JsonObject{{"t", "unqueue"}}},
      {R"({"t":"party","op":"create"})", base::JsonObject{{"t", "party"}, {"op", "create"}}},
      {R"({"t":"party","op":"leave"})", base::JsonObject{{"t", "party"}, {"op", "leave"}}},
      {R"({"t":"party","op":"join","code":"abcdef"})", base::JsonObject{{"t", "party"}, {"op", "join"}, {"code", "ABCDEF"}}},
      // Scripts in the client: the room's automation level and what a client says it runs
      {R"({"t":"create","mode":"4v4","map":"district","automation":"noMovement"})",
       base::JsonObject{{"t", "create"}, {"mode", "4v4"}, {"map", "district"}, {"automation", "noMovement"}}},
      {R"({"t":"config","mode":"4v4","map":"district","bots":"programs","automation":"human"})",
       base::JsonObject{{"t", "config"}, {"mode", "4v4"}, {"map", "district"}, {"bots", "programs"}, {"automation", "human"}}},
      {base::cat(R"({"t":"script","script":{"name":"bot-needle","level":"full","hash":")", base::repeat("0a", 32), R"("}})"),
       base::JsonObject{{"t", "script"}, {"script", base::JsonObject{{"name", "bot-needle"}, {"level", "full"}, {"hash", base::repeat("0a", 32)}}}}},
      {R"({"t":"script","script":null})", base::JsonObject{{"t", "script"}, {"script", nullptr}}},
      // Protocol v9: loading progress and the word that a client is ready
      {R"({"t":"loading","progress":0.25})", base::JsonObject{{"t", "loading"}, {"progress", 0.25}}},
      {R"({"t":"loading","progress":1})", base::JsonObject{{"t", "loading"}, {"progress", 1}}},
      {R"({"t":"ready"})", base::JsonObject{{"t", "ready"}}},
  };
  for (const auto& [text, expected] : cases) {
    const auto r = parseClientMessage(text);
    test::ok(r.ok, base::cat("refused ", text));
    test::deepEqual(*r.value, expected);
  }
}

CL_TEST("parseClientMessage: refuses broken, oversized and unexpected input with fixed error text") {
  const base::Array<std::tuple<std::string, std::string>> cases = {
      {"", "badJson"},
      {"{", "badJson"},
      {"not json", "badJson"},
      {"null", "badMessage"},
      {"[]", "badMessage"},
      {R"("hello")", "badMessage"},
      {"42", "badMessage"},
      {R"({"t":"nope"})", "badMessage"},
      {R"({"t":"__proto__"})", "badMessage"},
      {R"({"t":"toString"})", "badMessage"},
      {R"({"t":5})", "badMessage"},
      {R"({"type":"hello"})", "badMessage"},
      {R"({"t":"start","extra":1})", "badMessage"},
      {R"({"t":"loading","progress":1.5})", "badMessage"},
      {R"({"t":"loading","progress":"0.5"})", "badMessage"},
      {R"({"t":"loading"})", "badMessage"},
      {R"({"t":"ready","progress":1})", "badMessage"},
      {R"({"t":"start","__proto__":{"admin":true}})", "badMessage"},
      {R"({"t":"hello","v":"1","name":"x"})", "badMessage"},
      {R"({"t":"hello","v":1,"name":5})", "badMessage"},
      {"{\"t\":\"hello\",\"v\":1,\"name\":\"x\",\"token\":\"short\"}", "badMessage"},
      {R"({"t":"hello","v":1,"name":"x","token":"../../../../etc/passwd!!"})", "badMessage"},
      {base::cat(R"({"t":"hello","v":1,"name":")", base::repeat("x", 65), R"("})"), "badMessage"},
      {R"({"t":"create","mode":"../x","map":"district"})", "badMessage"},
      {R"({"t":"create","mode":"4v4"})", "badMessage"},
      {R"({"t":"join","code":"AB"})", "badMessage"},
      {R"({"t":"join","code":"AB1D"})", "badMessage"},
      {R"({"t":"join","code":"ABIO"})", "badMessage"},
      {R"({"t":"seat","seat":-1})", "badMessage"},
      {R"({"t":"seat","seat":1.5})", "badMessage"},
      {R"({"t":"seat","seat":"1"})", "badMessage"},
      {R"({"t":"figure"})", "badMessage"},
      {R"({"t":"create","mode":"4v4","map":"district","automation":"everything"})", "badMessage"},
      {R"({"t":"config","mode":"4v4","map":"district","automation":3})", "badMessage"},
      {R"({"t":"script"})", "badMessage"},
      {R"({"t":"script","script":"bot-needle"})", "badMessage"},
      {base::cat(R"({"t":"script","script":{"name":"Bot Needle","level":"full","hash":")", base::repeat("0a", 32), R"("}})"), "badMessage"},
      {base::cat(R"({"t":"script","script":{"name":"x","level":"human","hash":")", base::repeat("0a", 32), R"("}})"), "badMessage"},
      {base::cat(R"({"t":"script","script":{"name":"x","level":"constructor","hash":")", base::repeat("0a", 32), R"("}})"), "badMessage"},
      {R"({"t":"script","script":{"name":"x","level":"full","hash":"0A"}})", "badMessage"},
      {base::cat(R"({"t":"script","script":{"name":"x","level":"full","hash":")", base::repeat("0a", 32), R"(","files":{}}})"), "badMessage"},
      {base::cat(R"({"t":"script","script":{"name":"x","level":"full","hash":")", base::repeat("0a", 32), R"("},"seat":1})"), "badMessage"},
      {R"({"t":"figure","figure":"LUX"})", "badMessage"},
      {R"({"t":"figure","figure":"ledger"})", "badMessage"},
      {R"({"t":"figure","figure":"constructor"})", "badMessage"},
      {R"({"t":"figure","figure":"__proto__"})", "badMessage"},
      {R"({"t":"figure","figure":3})", "badMessage"},
      {R"({"t":"figure","figure":["lux"]})", "badMessage"},
      {R"({"t":"figure","figure":"lux","seat":2})", "badMessage"},
      {R"({"t":"cmd","n":-1,"cmd":{"type":"stop"}})", "badMessage"},
      {R"({"t":"cmd","cmd":{"type":"stop"}})", "badMessage"},
      {R"({"t":"cmd","n":1,"cmd":{"type":"move","x":1e999,"y":0}})", "badCommand"},
      {R"({"t":"cmd","n":1,"cmd":{"type":"teleport"}})", "badCommand"},
      {"{\"t\":\"hello\",\"v\":2,\"name\":\"x\",\"ticket\":\"short\"}", "badMessage"},
      {R"({"t":"hello","v":2,"name":"x","ticket":"has spaces in it and more"})", "badMessage"},
      {R"({"t":"hello","v":2,"name":"x","ticket":5})", "badMessage"},
      {base::cat(R"({"t":"hello","v":2,"name":"x","ticket":")", base::repeat("A", 65), R"("})"), "badMessage"},
      {R"({"t":"hello","v":2,"name":"x","account":"someone-else"})", "badMessage"},
      {R"({"t":"queue"})", "badMessage"},
      {R"({"t":"queue","mode":"../x"})", "badMessage"},
      {R"({"t":"queue","mode":"2v2","rating":99})", "badMessage"},
      {R"({"t":"unqueue","mode":"2v2"})", "badMessage"},
      {R"({"t":"party"})", "badMessage"},
      {R"({"t":"party","op":"kick"})", "badMessage"},
      {R"({"t":"party","op":"create","code":"ABCDEF"})", "badMessage"},
      {R"({"t":"party","op":"join"})", "badMessage"},
      {R"({"t":"party","op":"join","code":"ABCD"})", "badMessage"},
      {R"({"t":"party","op":"join","code":"ABC1EF"})", "badMessage"},
      {R"({"t":"ping","c":"now"})", "badMessage"},
      {R"({"t":"ping","c":1e999})", "badMessage"},
      {base::cat(R"({"t":"ping","c":1,"pad":")", base::repeat("x", MAX_CLIENT_MESSAGE_BYTES), R"("})"), "tooLarge"},
      {base::cat(base::repeat("[", 2000), base::repeat("]", 2000)), "badMessage"},
  };
  for (const auto& [text, code] : cases) {
    const auto r = parseClientMessage(text);
    test::equal(r.ok, false, base::cat("accepted ", base::slice(text, 0, 60)));
    if (!r.ok) {
      test::equal(base::str(*r.code), code, base::cat("wrong code for ", base::slice(text, 0, 60)));
      test::ok(!base::includes(*r.detail, "passwd") && !base::includes(*r.detail, "admin"), "error text never echoes input");
    }
  }
}

CL_TEST("sanitizeName: strips control and formatting characters, collapses whitespace, limits length") {
  test::equal(sanitizeName("  Neo  ", 16, "Player"), "Neo");
  test::equal(sanitizeName("a" + base::fromCharCode(0) + "b" + base::fromCharCode(0x202e) + "c" + base::fromCharCode(0x200b) + "d", 16, "Player"),
              "abcd");
  test::equal(sanitizeName("a \n\t b", 16, "Player"), "a b");
  const auto ideographicSpace = base::fromCharCode(0x3000);
  test::equal(sanitizeName("Neo" + ideographicSpace + ideographicSpace + "Ana" + ideographicSpace, 16, "Player"), "Neo Ana");
  test::equal(sanitizeName("abcd" + ideographicSpace + "ef", 5, "Player"), "abcd", "no space is left at the cut");
  test::equal(sanitizeName("", 16, "Player"), "Player");
  test::equal(sanitizeName("\a\b", 16, "Player"), "Player");
  test::equal(sanitizeName(base::repeat("x", 40), 16, "Player"), base::repeat("x", 16));
  test::equal(sanitizeName(base::repeat("😀", 20), 16, "Player"), base::repeat("😀", 16));
  test::equal(sanitizeName("<b>Neo</b>", 16, "Player"), "<b>Neo</b>", "HTML is escaped by the client, not mangled here");
}

CL_TEST("sanitizeName: a name nobody can see is no name, and an invisible character makes no second Neo") {
  // Hangul fillers, Arabic letter mark, soft hyphen, the empty Braille pattern, a variation selector.
  for (const double code : {0x3164, 0x115f, 0x1160, 0xffa0, 0x61c, 0xad, 0x34f, 0x180e, 0x2800, 0xfe0f}) {
    const auto blank = base::fromCharCode(code);
    test::equal(sanitizeName(blank + " " + blank, 16, "Player"), "Player", base::cat("only ", code));
    test::equal(sanitizeName("N" + blank + "eo" + blank, 16, "Player"), "Neo", base::cat("with ", code));
  }
  test::equal(sanitizeName("Neo\U000E0041\U000E007F", 16, "Player"), "Neo", "tags beyond the basic plane");
  test::equal(sanitizeName("\U000E0041", 16, "Player"), "Player");
  test::equal(sanitizeName("Zoë 네오 Нео 😀", 16, "Player"), "Zoë 네오 Нео 😀", "letters of every script stay");
}

CL_TEST("validateCommand: a text inside a build keeps the characters it could always hold") {
  const auto build = [](const std::string& name) {
    return base::Json::parse(
        base::cat(R"({"type":"quote","build":{"augments":{},"programs":[{"id":"p","name":")", name, R"(","root":{"block":"act.active"}}]}})"));
  };
  test::ok(validateCommand(build("Heart \u2764\uFE0F")).ok, "recorded matches hold such names");
  test::ok(!validateCommand(build("Heart \u200B")).ok);
}

// ---- M3 commands over the protocol (M2/M3 merge) ---------------------------------------------------------------

static base::Json NEEDLE() {
  static thread_local const base::Json value = base::JsonObject{
      {"id", "needle"},
      {"name", "Needle"},
      {"root",
       base::JsonObject{{"block", "act.active"},
                        {"castTime", 0.1},
                        {"charges", base::JsonObject{{"block", "act.charges"},
                                                     {"max", 1},
                                                     {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 5}}}}}},
                        {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 25}}},
                        {"do", base::JsonArray{base::JsonObject{
                                   {"block", "del.line"},
                                   {"range", 13},
                                   {"width", 1.2},
                                   {"speed", 26},
                                   {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                              {"amount", base::JsonObject{{"flat", 70}, {"compute", 0.6}}}}}}}}}}}};
  return value;
}

CL_TEST("validateCommand: accepts attackMove, cast, cancel, quote and commit with Programs as fresh copies") {
  test::deepEqual(validateCommand(base::JsonObject{{"type", "attackMove"}, {"x", 3}, {"y", 4}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "attackMove"}, {"x", 3}, {"y", 4}}}});
  test::deepEqual(validateCommand(base::JsonObject{{"type", "attackMove"}, {"x", 3}, {"y", 4}, {"target", 9}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "attackMove"}, {"x", 3}, {"y", 4}, {"target", 9}}}});
  test::deepEqual(validateCommand(base::JsonObject{{"type", "cast"}, {"program", "needle"}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "cast"}, {"program", "needle"}}}});
  test::deepEqual(validateCommand(base::JsonObject{{"type", "cast"}, {"program", "lock"}, {"target", 12}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "cast"}, {"program", "lock"}, {"target", 12}}}});
  test::deepEqual(validateCommand(base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"x", 1.5}, {"y", 2}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"x", 1.5}, {"y", 2}}}});
  test::deepEqual(validateCommand(base::JsonObject{{"type", "cancel"}}),
                  base::JsonObject{{"ok", true}, {"value", base::JsonObject{{"type", "cancel"}}}});
  const base::Json build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}, {"programs", base::JsonArray{NEEDLE()}}};
  const auto q = validateCommand(base::JsonObject{{"type", "quote"}, {"build", build}});
  test::ok(q.ok);
  test::deepEqual(*q.value, base::JsonObject{{"type", "quote"}, {"build", build}});
  const auto c = validateCommand(base::JsonObject{{"type", "commit"}, {"build", build}, {"quote", base::JsonObject{{"revision", 3}, {"cost", 412}}}});
  test::ok(c.ok);
  test::deepEqual(*c.value, base::JsonObject{{"type", "commit"}, {"build", build}, {"quote", base::JsonObject{{"revision", 3}, {"cost", 412}}}});
  const auto cRefund = validateCommand(
      base::JsonObject{{"type", "commit"}, {"build", build}, {"quote", base::JsonObject{{"revision", 3}, {"cost", 0}, {"refund", 120}}}});
  test::ok(cRefund.ok);
  test::deepEqual(*cRefund.value,
                  base::JsonObject{{"type", "commit"}, {"build", build}, {"quote", base::JsonObject{{"revision", 3}, {"cost", 0}, {"refund", 120}}}});
  // A fresh copy all the way down: nothing the client sent is passed on by reference.
  const auto v = c.value->as<sim::CommandCommit>();
  test::notEqual(v->build["programs"][0], NEEDLE());
  test::notEqual(v->build["programs"][0]["root"]["do"][0], NEEDLE()["root"]["do"][0]);
  test::deepEqual(
      validateCommand(
          base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}}}}),
      base::JsonObject{{"ok", true},
                       {"value", base::JsonObject{{"type", "commit"},
                                                  {"build", base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}}}}}});
}

CL_TEST("validateCommand: refuses malformed Program commands and hostile definitions") {
  const base::JsonObject deep = {{"block", "x"}};
  auto cur = deep;
  for (double i = 0; i < 40; i++) {
    const base::JsonObject next = {{"block", "x"}};
    cur.set("kid", next);
    cur = next;
  }
  const auto wide = base::JsonArray::filled(9000, 1);
  const base::JsonArray programs;
  for (double i = 0; i < 40; i++) programs.push(base::JsonObject{{"id", base::cat("p", i)}, {"root", base::JsonObject{}}});
  const base::JsonArray bad = {
      base::JsonObject{{"type", "attackMove"}, {"x", 1}},
      base::JsonObject{{"type", "attackMove"}, {"x", 1}, {"y", 2}, {"target", 0}},
      base::JsonObject{{"type", "attackMove"}, {"x", 1}, {"y", 2}, {"allowOwn", true}},
      base::JsonObject{{"type", "cast"}},
      base::JsonObject{{"type", "cast"}, {"program", ""}},
      base::JsonObject{{"type", "cast"}, {"program", "Needle"}},
      base::JsonObject{{"type", "cast"}, {"program", base::repeat("x", 40)}},
      base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"target", -1}},
      base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"x", 1}},
      base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"x", 1}, {"y", base::Infinity}},
      base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"x", 1e9}, {"y", 0}},
      base::JsonObject{{"type", "cast"}, {"program", "needle"}, {"extra", 1}},
      base::JsonObject{{"type", "cancel"}, {"now", true}},
      base::JsonObject{{"type", "quote"}},
      base::JsonObject{{"type", "quote"}, {"build", base::JsonObject{{"programs", base::JsonArray{}}}}},
      base::JsonObject{{"type", "quote"}, {"build", base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonObject{}}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                                  {"programs", base::JsonArray{base::JsonObject{{"root", base::JsonObject{}}}}}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                                  {"programs", base::JsonArray{base::JsonObject{{"id", "Bad Id"}, {"root", base::JsonObject{}}}}}}}},
      base::JsonObject{
          {"type", "commit"},
          {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                     {"programs", base::JsonArray{base::JsonObject{{"id", "a"}, {"root", base::JsonObject{}}, {"extra", 1}}}}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                                  {"programs", base::JsonArray{base::JsonObject{{"id", "a"},
                                                                                                {"name", base::cat("x", base::fromCharCode(0x202e))},
                                                                                                {"root", base::JsonObject{}}}}}}}},
      base::JsonObject{
          {"type", "commit"},
          {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                     {"programs", base::JsonArray{base::JsonObject{
                                                      {"id", "a"}, {"root", base::JsonObject{{"block", "act.active"}, {"bad key", 1}}}}}}}}},
      base::JsonObject{
          {"type", "commit"},
          {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                     {"programs", base::JsonArray{base::JsonObject{
                                                      {"id", "a"}, {"root", base::Json::parse(R"({"block":"act.active","__proto__":{"x":1}})")}}}}}}},
      base::JsonObject{
          {"type", "commit"},
          {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                     {"programs", base::JsonArray{base::JsonObject{
                                                      {"id", "a"}, {"root", base::JsonObject{{"block", "act.active"}, {"constructor", 1}}}}}}}}},
      base::JsonObject{
          {"type", "commit"},
          {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                     {"programs", base::JsonArray{base::JsonObject{
                                                      {"id", "a"}, {"root", base::JsonObject{{"block", "act.active"}, {"x", nullptr}}}}}}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                                  {"programs", base::JsonArray{base::JsonObject{
                                                                   {"id", "a"}, {"root", base::JsonObject{{"block", base::repeat("x", 60)}}}}}}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                                  {"programs", base::JsonArray{base::JsonObject{{"id", "a"}, {"root", deep}}}}}}},
      base::JsonObject{
          {"type", "commit"},
          {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                     {"programs", base::JsonArray{base::JsonObject{
                                                      {"id", "a"}, {"root", base::JsonObject{{"block", "act.active"}, {"list", wide}}}}}}}}},
      base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{}}, {"programs", programs}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}}}},
                       {"quote", base::JsonObject{{"revision", -1}, {"cost", 1}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}}}},
                       {"quote", base::JsonObject{{"revision", 1}, {"cost", "1"}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}}}},
                       {"quote", base::JsonObject{{"revision", 1}, {"cost", 0}, {"refund", -1}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}}}},
                       {"quote", base::JsonObject{{"revision", 1}, {"cost", 0}, {"refund", "5"}}}},
      base::JsonObject{{"type", "commit"},
                       {"build", base::JsonObject{{"augments", base::JsonObject{}}}},
                       {"quote", base::JsonObject{{"revision", 1}, {"cost", 1}, {"x", 1}}}},
  };
  for (const auto& cmd : bad) {
    const auto r = validateCommand(cmd);
    test::equal(r.ok, false, base::cat("accepted ", base::slice(base::stringify(cmd), 0, 120)));
    if (!r.ok) test::equal(*r.code, ErrorCode::badCommand);
  }
}

CL_TEST("parseClientMessage: bound nesting during parsing and keep room for the entire definition") {
  const auto message = [](double levels, const std::string& leaf) {
    return base::cat(R"({"t":"cmd","n":1,"cmd":{"type":"quote","build":{"augments":{},"programs":[{"id":"a","root":)", base::repeat("[", levels),
                     leaf, base::repeat("]", levels), "}]}}}");
  };
  test::ok(parseClientMessage(message(32, "")).ok);
  test::ok(parseClientMessage(message(31, "1")).ok);
  // A scalar at level 33 fits the parser's container budget but fails definition validation.
  test::equal(*parseClientMessage(message(32, "1")).code, ErrorCode::badCommand);
  test::equal(*parseClientMessage(message(33, "")).code, ErrorCode::badJson);
  const auto deep = message(20'000, "1");
  test::ok(base::length(deep) < MAX_BUILD_MESSAGE_BYTES);
  test::equal(*parseClientMessage(deep).code, ErrorCode::badJson);
}

CL_TEST("parseClientMessage: a build may use the larger limit, nothing else may") {
  const base::JsonArray programs;
  for (double i = 0; i < 24; i++) {
    const auto program = NEEDLE().asObject().clone();
    program.set("id", base::cat("needle-", i));
    programs.push(program);
  }
  const auto commit = base::stringify(base::JsonObject{
      {"t", "cmd"},
      {"n", 1},
      {"cmd", base::JsonObject{{"type", "commit"}, {"build", base::JsonObject{{"augments", base::JsonObject{}}, {"programs", programs}}}}}});
  test::ok(base::length(commit) > MAX_CLIENT_MESSAGE_BYTES && base::length(commit) < MAX_BUILD_MESSAGE_BYTES,
           base::cat("a 24-Program build is ", base::length(commit), " bytes"));
  test::equal(parseClientMessage(commit).ok, true);
  const auto quote = base::replace(commit, R"("commit")", R"("quote")");
  test::equal(parseClientMessage(quote).ok, true);
  const auto padMove = base::stringify(base::JsonObject{
      {"t", "cmd"}, {"n", 1}, {"cmd", base::JsonObject{{"type", "move"}, {"x", 1}, {"y", 2}}}, {"pad", base::repeat("x", MAX_CLIENT_MESSAGE_BYTES)}});
  const auto r = parseClientMessage(padMove);
  test::equal(r.ok, false);
  if (!r.ok) test::equal(*r.code, ErrorCode::tooLarge);
  const auto huge = base::stringify(base::JsonObject{
      {"t", "cmd"},
      {"n", 1},
      {"cmd",
       base::JsonObject{{"type", "commit"},
                        {"build", base::JsonObject{{"augments", base::JsonObject{}},
                                                   {"programs", base::JsonArray{base::JsonObject{{"id", "a"},
                                                                                                 {"name", base::repeat("x", MAX_BUILD_MESSAGE_BYTES)},
                                                                                                 {"root", base::JsonObject{}}}}}}}}}});
  const auto h = parseClientMessage(huge);
  test::equal(h.ok, false);
  if (!h.ok) test::equal(*h.code, ErrorCode::tooLarge);
  test::equal(parseClientMessage(base::replace(commit, R"("type":"commit")", "\"type\" :\r\n\t\"commit\"")).ok, true);
}

CL_TEST("parseClientMessage: a large frame with a long run of white space is refused without a crash") {
  const auto spaces = base::repeat(" ", 35'000);
  const base::Array<std::tuple<std::string, ErrorCode>> cases = {
      {base::cat(R"("type")", spaces, R"(:"quote")"), ErrorCode::badJson},
      {base::cat(R"({"t":"cmd","n":1,"cmd":{"type")", spaces, R"(:"quote"}})"), ErrorCode::badCommand},
      {base::cat(R"({"t":"cmd","n":1,"cmd":{"type")", spaces, R"(:"move"}})"), ErrorCode::tooLarge},
  };
  for (const auto& [text, code] : cases) {
    const auto r = parseClientMessage(text);
    test::equal(r.ok, false);
    if (!r.ok) test::equal(*r.code, code);
  }
}

CL_TEST("figures: the published cast, each accepted, nothing else") {
  test::equal(FIGURES().length(), 10);
  test::equal(base::Set<FigureId>::from(FIGURES()).size(), 10);
  for (const auto& f : FIGURES()) {
    test::ok(isFigure(base::str(f)));
    const auto r = parseClientMessage(base::stringify(base::JsonObject{{"t", "figure"}, {"figure", base::str(f)}}));
    test::ok(r.ok && CL_GET(*r.value, t) == ClientMessageTag::figure && r.value->as<ClientMessageFigure>()->figure == f, base::str(f));
  }
  for (const auto& v : base::JsonArray{"", " lux", "lux ", "Lux", "hasOwnProperty", "toString", nullptr, base::Json{}, 0, base::JsonObject{}}) {
    test::equal(isFigure(v), false, base::str(v));
  }
}

}  // namespace cl::protocol
