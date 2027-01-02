// The sandbox against a list of known ways out. Each case is a script that tries something and reports what
// happened; none of them may reach a file, a process, the network, native code, bytecode, the host's objects,
// unbounded time or unbounded memory, and none may take the host down with it.
#include "base/test.h"
#include "script/host.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"

namespace cl::script {

struct WindowOnceResult {
  base::Ref<ScriptHost> host;
  double ms;
};
CL_FIELDS(WindowOnceResult, host, ms);

/** Runs `body` as the script's on_window once and returns the halted reason, or null. */
static WindowOnceResult windowOnce(const std::string& body, base::Opt<base::Ref<HostLimitsPatch>> limits = base::none) {
  const auto s = sim::scene();
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, "function on_window(view)\n" + body + "\nend",
                            base::make<HostSetup>({.limits = limits}));
  test::equal(host->haltReason(), base::none, "the script loads");
  const double started = base::nowMs();
  const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
  const double ms = base::nowMs() - started;
  test::deepEqual(result->commands, base::Array<sim::Command>{}, "a halted window sends nothing");
  // The host stays usable: further windows are answered, with nothing.
  test::deepEqual(host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0))->commands, base::Array<sim::Command>{});
  return {host, ms};
}

CL_TEST("runtime: the embedded interpreter is Lua 5.4") {
  const auto out = printed(R"lua(
    print(_VERSION)
    print(math.type(1), math.type(1.0), 7 // 2, 7.0 // 2, 1 << 4, #utf8.char(228))
    local t <close> = setmetatable({}, { __close = function() print("closed") end })
    print(string.format("%q", 1/3))
  )lua");
  test::equal(out[0], "Lua 5.4");
  // Integer subtype, floor division, bit operators, utf8 and to-be-closed variables: all 5.3 or 5.4 features;
  // <close> and the hexadecimal float of %q exist only in 5.4.
  test::equal(out[1], "integer\tfloat\t3\t3.0\t16\t2");
  test::equal(out[2], "0x1.5555555555555p-2");
  test::equal(out[3], "closed");
}

CL_TEST("standard library: exactly the listed names are there") {
  const auto out = printed(R"lua(
    local names = {}
    for k, v in pairs(_G) do
      if type(v) == "table" and k ~= "_G" then
        for k2 in pairs(v) do names[#names + 1] = k .. "." .. k2 end
      else
        names[#names + 1] = k
      end
    end
    table.sort(names)
    for i = 1, #names, 8 do print(table.concat(names, " ", i, math.min(#names, i + 7))) end
  )lua");
  const auto expected =
      base::Array<std::string>{
          "_G _VERSION assert collectgarbage",
          "coroutine.close coroutine.create coroutine.isyieldable coroutine.resume coroutine.running coroutine.status coroutine.wrap coroutine.yield",
          "error getmetatable ipairs",
          ("math.abs math.acos math.asin math.atan math.ceil math.cos math.deg math.exp math.floor math.fmod math.huge math.log math.max "
           "math.maxinteger math.min math.mininteger math.modf math.pi math.rad math.random math.randomseed math.sin math.sqrt math.tan "
           "math.tointeger math.type math.ult"),
          "next pairs pcall print rawequal rawget rawlen rawset require select setmetatable",
          ("string.byte string.char string.find string.format string.len string.lower string.pack string.packsize string.rep string.reverse "
           "string.sub string.unpack string.upper"),
          "table.concat table.insert table.move table.pack table.remove table.sort table.unpack",
          "tonumber tostring type",
          "utf8.char utf8.charpattern utf8.codepoint utf8.codes utf8.len utf8.offset",
          "xpcall"}
          .join(" ");
  test::equal(out.join(" "), expected);
}

static const base::Array<std::string> ABSENT{"io",
                                             "os",
                                             "debug",
                                             "package",
                                             "dofile",
                                             "loadfile",
                                             "load",
                                             "loadstring",
                                             "string.dump",
                                             "string.gsub",
                                             "string.match",
                                             "string.gmatch",
                                             "math.randomseed and nil",
                                             "(\"x\").dump",
                                             "(\"x\").gsub",
                                             "_G.io",
                                             "_ENV.os",
                                             "rawget(_G, 'debug')",
                                             "coroutine.debug",
                                             "getmetatable('') or nil"};

CL_TEST("escape: files, processes, the debug library, loaders and bytecode are not reachable") {
  const auto out =
      printed(ABSENT.map([](const std::string& expr) { return base::cat("print(", base::stringify(expr), ", tostring(", expr, "))"); }).join("\n"));
  for (double i = 0; i < ABSENT.length(); ++i) test::equal(out[i], ABSENT[i] + "\tnil");
}

CL_TEST("escape: require gives only declared modules and the helper library") {
  const auto out = printed(
      R"lua(
    for _, name in ipairs({ "io", "os", "debug", "package", "ffi", "socket", "undeclared", "cyberlane.nothing", "../main" }) do
      local ok, why = pcall(require, name)
      print(name, ok, (string.find(tostring(why), "not part of this script package")) ~= nil)
    end
    print(type(require("cyberlane")), type(require("cyberlane.geometry")), require("mine").value, require("deep.er").value)
    print(require("mine") == require("mine"))
  )lua",
      base::make<HostSetup>({.modules = base::Record<std::string>{{"mine.lua", "return { value = 7 }"}, {"deep/er.lua", "return { value = 8 }"}}}));
  for (double i = 0; i < 9; ++i) test::match(out[i], "\tfalse\ttrue$", out[i]);
  test::equal(out[9], "table\ttable\t7\t8");
  test::equal(out[10], "true");
}

CL_TEST("escape: a precompiled chunk is refused when the package is locked") {
  using std::string_literals::operator""s;
  const auto pkg = packageOf("\x1bLuaT\0\x19\u0093\r\n\x1a\n"s);
  test::throws([&] { lock(pkg); }, "precompiled chunk");
  const auto mod = packageOf("return 1", base::make<HostSetup>({.modules = base::Record<std::string>{{"m.lua", "\x1bLua"}}}));
  test::throws([&] { lock(mod); }, "precompiled chunk");
}

CL_TEST("escape: the text metatable cannot be read or replaced, and text methods are the sandbox's") {
  const auto out = printed(R"lua(
    print(getmetatable(""))
    print(pcall(setmetatable, "", {}))
    print(pcall(function() return ("aaaa"):rep(1e7) end))
    print(("a.b"):find(".", 1), ("a.b"):find("%a"))
    print(pcall(string.rep, "x", 1e12))
  )lua");
  test::equal(out[0], "false");
  test::match(out[1], "^false\t");
  test::match(out[2], "^false\t.*larger than 1 MB");
  test::equal(out[3], "2\tnil", "find searches plain text: a dot is a dot, %a is not a class");
  test::match(out[4], "^false\t");
}

CL_TEST("escape: nothing of the host is inside the Lua state") {
  const auto out = printed(R"lua(
    local seen, kinds = {}, {}
    local function walk(v, depth)
      local t = type(v)
      kinds[t] = true
      if t ~= "table" or seen[v] or depth > 8 then return end
      seen[v] = true
      for k, x in pairs(v) do walk(k, depth + 1) walk(x, depth + 1) end
      local mt = getmetatable(v)
      if type(mt) == "table" then walk(mt, depth + 1) end
    end
    function on_window(view)
      walk(_G, 0)
      walk(require("cyberlane"), 0)
      walk(view, 0)
      local list = {}
      for k in pairs(kinds) do list[#list + 1] = k end
      table.sort(list)
      print(table.concat(list, " "))
    end
  )lua");
  // No userdata and no light userdata: there is no host object to hold on to.
  test::equal(out[0], "boolean function number string table");
}

CL_TEST("escape: view tables that are reused between windows are read-only") {
  const auto out = printed(R"lua(
    function on_window(view)
      print(pcall(function() view.self.build.augments.weapon = 99 end))
      print(pcall(function() view.players[1].build.programs[1] = {} end))
      print(pcall(setmetatable, view.self.build, {}))
      local mine = require("cyberlane").build()
      mine.augments.weapon = 3
      print(mine.augments.weapon, view.self.build.augments.weapon)
    end
  )lua");
  test::match(out[0], "^false\t.*read-only");
  test::match(out[1], "^false\t.*read-only");
  test::match(out[2], "^false\t");
  test::equal(out[3], "3\t0", "a copy can be changed and leaves the view alone");
}

static const std::pair<std::string, std::string> LOOPS[] = {
    {"a plain endless loop", "while true do end"},
    {"shielded by pcall", "while true do pcall(function() while true do end end) end"},
    {"nested pcall", "pcall(function() while true do pcall(function() while true do end end) end end) while true do end"},
    {"inside a coroutine",
     "local co = coroutine.wrap(function() while true do pcall(function() while true do end end) end end) while true do pcall(co) end"},
    {"many coroutines", "while true do local co = coroutine.create(function() while true do end end) coroutine.resume(co) end"},
    {"in an error handler", "xpcall(function() error('x') end, function() while true do end end) while true do end"},
    {"in a comparator", "local t = {} for i = 1, 100 do t[i] = i end table.sort(t, function(a, b) while true do end end)"},
    {"in a metamethod", "local t = setmetatable({}, { __index = function(t, k) while true do end end }) local x = t.a"},
    {"in a to-be-closed variable", "local x <close> = setmetatable({}, { __close = function() while true do end end }) while true do end"},
    {"in a handler after the budget error", "xpcall(function() while true do end end, function() while true do end end)"},
    {"in __tostring of an error", "error(setmetatable({}, { __tostring = function() while true do end end }))"},
    {"recursion without end", "local function f() return f() end f()"},
    {"a goto loop", "::top:: goto top"}};

CL_TESTS() {
  for (const auto& [name, body] : LOOPS) {
    test::add(base::cat("budget: ", name, " is stopped"), [=] {
      const auto [host, ms] = windowOnce(body, base::make<HostLimitsPatch>({.instructionsPerWindow = 200'000}));
      const auto reason = host->haltReason();
      test::ok(reason, "halted");
      test::ok(reason->kind == HaltReasonKind::budget || name == "in __tostring of an error",
               base::cat("kind ", base::str(reason->kind), ": ", reason->detail));
      test::match(reason->message, "instructions|error");
      test::ok(ms < test::timeLimit(2000), base::cat("stopped in ", base::toFixed(ms, 0), " ms"));
    });
  }
}

CL_TEST("budget: finalizers, which Lua would run outside the budget, are refused") {
  const auto host = windowOnce("setmetatable({}, { __gc = function() while true do end end })").host;
  const auto reason = host->haltReason();
  test::equal(reason->kind, HaltReasonKind::error);
  test::match(reason ? reason->detail : "", "__gc is not available to scripts");
  // Adding the field after the metatable was set has no effect in Lua: the loop below ends by itself.
  const auto later =
      windowOnce("for i = 1, 2000 do local mt = {} setmetatable({}, mt) mt.__gc = function() while true do end end end collectgarbage('count')");
  test::equal(later.host->haltReason(), base::none);
}

CL_TEST("budget: a script that swallows the budget error and returns is halted all the same") {
  const auto host = windowOnce("pcall(function() while true do end end)", base::make<HostLimitsPatch>({.instructionsPerWindow = 100'000})).host;
  test::equal(host->haltReason()->kind, HaltReasonKind::budget);
}

CL_TEST("budget: a window inside the budget is not disturbed, and the count is deterministic") {
  const std::string body = "local n = 0 for i = 1, 20000 do n = n + i end";
  const auto a = windowOnce(body, base::make<HostLimitsPatch>({.instructionsPerWindow = 500'000}));
  const auto b = windowOnce(body, base::make<HostLimitsPatch>({.instructionsPerWindow = 500'000}));
  test::equal(a.host->haltReason(), base::none);
  test::equal(a.host->stats->instructionsLast, b.host->stats->instructionsLast);
  // Two VM instructions per turn of the loop, counted in steps of a thousand.
  test::ok(a.host->stats->instructionsLast >= 40000 && a.host->stats->instructionsLast <= 45000, base::str(a.host->stats->instructionsLast));
}

// The runtime copies the path of the running program into its memory. Unpinned, a longer path shifts every
// address in the Lua state, and with the addresses the hash seed and the order of `pairs`. (The browser's
// language is the other such input; scripts/browser-check.ts compares a whole match across the two.)

CL_TEST("time: few instructions can take long, and only the optional time limit ends that") {
  // Sorting a hundred thousand numbers is one VM instruction. A thousand such sorts stay far inside the
  // instruction budget and take seconds.
  const std::string slow = R"lua(
    local t = {}
    for i = 1, 100000 do t[i] = (i * 7919) % 100003 end
    for round = 1, 1000 do
      for i = 1, 100000, 997 do t[i] = (t[i] * 31 + round) % 100003 end
      table.sort(t)
    end
    print("done"))lua";
  const auto limited = windowOnce(slow, base::make<HostLimitsPatch>({.millisecondsPerWindow = 300}));
  const auto reason = limited.host->haltReason();
  test::equal(reason->kind, HaltReasonKind::budget);
  test::match(reason ? reason->message : "", "longer than 300 ms in one command window");
  test::ok(limited.host->stats->instructionsLast < 2'000'000, "the instruction budget was not what stopped it");
  test::ok(limited.ms >= 300 && limited.ms < test::timeLimit(5000), base::cat("stopped after ", base::toFixed(limited.ms, 0), " ms"));
  // The same limit leaves a script alone that is merely busy.
  const auto busy = windowOnce("local n = 0 for i = 1, 400000 do n = n + i end", base::make<HostLimitsPatch>({.millisecondsPerWindow = 5000}));
  test::equal(busy.host->haltReason(), base::none);
  // And it cannot be swallowed either.
  const auto caught =
      windowOnce("pcall(function() " + slow + " end) print(\"still here\")", base::make<HostLimitsPatch>({.millisecondsPerWindow = 300}));
  test::equal(caught.host->haltReason()->kind, HaltReasonKind::budget);
}

CL_TEST("budget: loading the package and on_start have their own budget") {
  const auto setup = base::make<HostSetup>({.limits = base::make<HostLimitsPatch>({.instructionsAtStart = 300'000})});
  const auto host = bareHost("while true do end", setup);
  test::equal(host->haltReason()->kind, HaltReasonKind::budget);
  test::equal(host->haltReason()->tick, -1);
  const auto host2 = bareHost("function on_start() while true do end end", setup);
  test::equal(host2->haltReason()->kind, HaltReasonKind::budget);
}

static const std::pair<std::string, std::string> HOGS[] = {
    {"a growing table", "local t = {} while true do t[#t + 1] = { #t } end"},
    {"texts that double", "local s = 'x' while true do s = s .. s end"},
    {"many long texts", "local t = {} while true do t[#t + 1] = string.rep('x', 100000) .. #t end"},
    {"a hog that swallows the error", "local t = {} while true do pcall(function() while true do t[#t + 1] = { #t } end end) end"},
    {"a huge concat", "local t = {} local s = string.rep('x', 1000000) for i = 1, 200 do t[i] = s end local u = table.concat(t)"}};

CL_TESTS() {
  for (const auto& [name, body] : HOGS) {
    test::add(base::cat("memory: ", name, " is stopped at the limit"), [=] {
      const double limit = 8 * 1024 * 1024;
      const auto [host, ms] = windowOnce(body, base::make<HostLimitsPatch>({.instructionsPerWindow = 50'000'000, .memoryBytes = limit}));
      const auto reason = host->haltReason();
      test::ok(reason, "halted");
      test::ok(reason->kind == HaltReasonKind::memory || reason->kind == HaltReasonKind::budget, base::cat("kind ", base::str(reason->kind)));
      test::ok(host->stats->memoryPeakBytes <= limit, base::cat("peak ", host->stats->memoryPeakBytes));
      test::ok(ms < test::timeLimit(5000), base::cat("stopped in ", base::toFixed(ms, 0), " ms"));
    });
  }
}

CL_TEST("crash: an error in the script halts it with the place and a stack trace") {
  const auto host = windowOnce("local t = nil\nreturn t.x").host;
  const auto reason = host->haltReason();
  test::equal(reason->kind, HaltReasonKind::error);
  test::match(reason ? reason->detail : "", "main:3: attempt to index a nil value");
  test::match(reason ? reason->detail : "", "stack traceback");
  test::equal(reason->message, "The script stopped with an error.");
}

CL_TEST("crash: odd error values, deep recursion and runaway output do not take the host down") {
  for (const auto& body : base::Array<std::string>{
           "error({})", "error(nil)", "error(setmetatable({}, { __tostring = function() error('again') end }))",
           "local function f() return 1 + f() end f()", "local function f() pcall(f) end f() error('after')",
           "local cl = require('cyberlane') for i = 1, 200000 do cl.send({ type = 'move', x = i, y = i }) end",
           "require('cyberlane').send({ type = 'move', x = 0/0, y = 1 })", "require('cyberlane').move('a', 2)", "error(string.rep('x', 900000))",
           "local t = {} t.t = t require('cyberlane').send({ type = 'commit', build = t })", "coroutine.wrap(function() error('inside') end)()"}) {
    const auto host = windowOnce(body).host;
    // Halted by the script's own error, or by the budget if the script got that far first: never a failure of
    // the runtime or of the host.
    const auto reason = host->haltReason();
    const auto kind = reason ? base::str(reason->kind) : "";
    test::ok(kind == "error" || kind == "budget", body + " -> " + base::stringify(reason));
    test::ok((reason ? reason->detail.length() : 0) < 5000, "the error text is cut");
  }
}

CL_TEST("crash: a syntax error or a failing module is reported at the start") {
  const auto a = bareHost("this is not lua");
  test::equal(a->haltReason()->kind, HaltReasonKind::error);
  test::match(a->haltReason() ? a->haltReason()->detail : "", "main:1:");
  const auto b = bareHost("require('broken')", base::make<HostSetup>({.modules = base::Record<std::string>{{"broken.lua", "local x = = 2"}}}));
  test::match(b->haltReason() ? b->haltReason()->detail : "", "broken:1:");
  const auto c =
      bareHost("require('a')",
               base::make<HostSetup>({.modules = base::Record<std::string>{{"a.lua", "return require('b')"}, {"b.lua", "return require('a')"}}}));
  test::match(c->haltReason() ? c->haltReason()->detail : "", "require each other in a circle");
}

CL_TEST("determinism: the same script, seed and views give the same random numbers and table order") {
  const std::string main = R"lua(
    math.randomseed(42)
    local t = {}
    for _, k in ipairs({ "alpha", "beta", "gamma", "delta", "epsilon", "zeta", "eta", "theta" }) do t[k] = math.random(1000) end
    local keys = {}
    for k, v in pairs(t) do keys[#keys + 1] = k .. "=" .. v end
    print(table.concat(keys, ","))
    print(pcall(math.randomseed))
  )lua";
  const auto a = printed(main);
  const auto b = printed(main);
  test::equal(a[0], b[0]);
  test::match(a[1], "^false\t", "seeding from the clock is not available");
  const auto c = printed("print(math.random(1000000))", base::make<HostSetup>({.seed = 5}));
  const auto d = printed("print(math.random(1000000))", base::make<HostSetup>({.seed = 5}));
  const auto e = printed("print(math.random(1000000))", base::make<HostSetup>({.seed = 6}));
  test::equal(c[0], d[0]);
  test::notEqual(c[0], e[0]);
}

CL_TEST("lock: the package is hashed, and the hash follows every part of it") {
  const auto package = [](const std::string& main, const std::string& module, base::Opt<AutomationLevel> level = base::none) {
    return packageOf(main, base::make<HostSetup>({.level = level, .modules = base::Record<std::string>{{"m.lua", module}}}));
  };
  const base::Json top = base::JsonObject{{"lane", "top"}};
  const base::Json bottom = base::JsonObject{{"lane", "bottom"}};
  const auto locked = lock(package("print(1)", "return 1"), top);
  test::match(locked->hash, "^[0-9a-f]{64}$");
  test::equal(lock(package("print(1)", "return 1"), top)->hash, locked->hash);
  test::notEqual(lock(package("print(2)", "return 1"), top)->hash, locked->hash, "main file");
  test::notEqual(lock(package("print(1)", "return 2"), top)->hash, locked->hash, "module");
  test::notEqual(lock(package("print(1)", "return 1"), bottom)->hash, locked->hash, "parameters");
  test::notEqual(lock(package("print(1)", "return 1", AutomationLevel::base_), top)->hash, locked->hash, "manifest");
  test::frozen("base, base.modules and base.manifest");
}

CL_TEST("lock: a package with undeclared, missing or misnamed parts is refused with every reason") {
  const auto bad =
      base::make<ScriptPackage>({.manifest = base::JsonObject{{"name", "Bad Name"},
                                                              {"api", 7},
                                                              {"automation", "everything"},
                                                              {"modules", base::JsonArray{"../x.lua", "cyberlane/geometry.lua", "gone.lua"}}},
                                 .files = base::JsonObject{{"main.lua", ""}, {"extra.lua", ""}}});
  base::Array<std::string> problems;
  try {
    lock(bad);
  } catch (const PackageError& err) {
    problems = err.problems;
  }
  const auto text = problems.join("\n");
  test::match(text, R"("name" must be)");
  test::match(text, R"("api" must be 1)");
  test::match(text, R"("automation" must be one of base, noMovement, full)");
  test::match(text, R"("\.\./x\.lua" is not a valid file name)");
  test::match(text, "belongs to the host's helper library");
  test::match(text, R"("gone\.lua" is declared in the manifest but is not in the package)");
  test::match(text, R"("extra\.lua" is in the package but not declared)");
}

CL_TEST("lock: nothing can be loaded after the start") {
  // The host offers no way to add code to a running script, and the script cannot compile text itself.
  const auto out = printed(R"lua(
    print(load, loadstring, dofile)
    print(pcall(require, "later"))
  )lua");
  test::equal(out[0], "nil\tnil\tnil");
  test::match(out[1], "^false\t.*not part of this script package");
}

}  // namespace cl::script
