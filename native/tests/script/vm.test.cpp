// native/script's Lua state against the WebAssembly one of the TypeScript host, operation by operation: traces
// written by native/tests/script/lua/trace.ts (README.md there) are replayed on LuaVm, and every call must give the
// same text, the same failure (kind and message) and the same count of VM instructions. The committed traces are
// snippets on a bare state (number subtypes, the order of string keys, musl's math, formatting, the limits) and one
// script seat of the oracle (bot-needle, 150 windows through the real host: prelude, library, package, view packets,
// host calls). CL_SCRIPT_TRACES=<dir> replays every trace in that directory instead (the full set, on the second
// machine).
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "base/test.h"
#include "script/stdlib.h"
#include "script/vm.h"

namespace cl::script {

namespace {

std::vector<std::string> readTrace(const std::string& path) {
  std::string text;
  if (path.size() > 3 && path.compare(path.size() - 3, 3, ".xz") == 0) {
#ifdef _WIN32
    // cmd.exe quotes with double quotes; xz is Git for Windows' (usr\\bin on PATH), read in binary mode.
    std::unique_ptr<FILE, int (*)(FILE*)> in(_popen(("xz -dc \"" + path + "\"").c_str(), "rb"), _pclose);
#else
    std::unique_ptr<FILE, int (*)(FILE*)> in(popen(("xz -dc '" + path + "'").c_str(), "r"), pclose);
#endif
    if (!in) base::fail("cannot run xz for " + path);
    char buffer[65536];
    std::size_t n = 0;
    while ((n = std::fread(buffer, 1, sizeof buffer, in.get())) > 0) text.append(buffer, n);
  } else {
    text = base::readTextFile(path);
  }
  std::vector<std::string> lines;
  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    if (end > at) lines.push_back(text.substr(at, end - at));
    at = end + 1;
  }
  return lines;
}

base::Uint8Array fromBase64(const std::string& text) {
  static const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  unsigned value = 0;
  int bits = 0;
  for (const char c : text) {
    if (c == '=') break;
    const std::size_t i = alphabet.find(c);
    if (i == std::string::npos) continue;
    value = (value << 6) | static_cast<unsigned>(i);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<char>((value >> bits) & 0xff));
    }
  }
  const base::Uint8Array bytes(static_cast<double>(out.size()));
  for (std::size_t i = 0; i < out.size(); i++) bytes.set(static_cast<double>(i), static_cast<unsigned char>(out[i]));
  return bytes;
}

/**
 * The schema the TypeScript host read views with, as trace.ts wrote it (VIEW and EVENTS of schema.ts): the reader is
 * held against the TypeScript one independently of the translation of schema.ts.
 */
base::Json schemaJson() {
  static thread_local const base::Json value = base::readJsonFile(base::repoPath("native/tests/script/lua/schema.json"));
  return value;
}
base::Ref<Struct> schemaView() {
  return base::fromJson<base::Ref<Struct>>(schemaJson()["view"], "view");
}
base::Array<base::Ref<Struct>> schemaEvents() {
  return base::fromJson<base::Array<base::Ref<Struct>>>(schemaJson()["events"], "events");
}

std::string excerpt(const std::string& a, const std::string& b) {
  std::size_t i = 0;
  while (i < a.size() && i < b.size() && a[i] == b[i]) i++;
  const std::size_t from = i > 60 ? i - 60 : 0;
  return "first difference at byte " + std::to_string(i) + "\n      expected: ..." + a.substr(from, 160) + "\n      native:   ..." +
         b.substr(from, 160);
}

/** Replays one trace; returns the number of calls compared. Fails at the first difference. */
double replay(const std::string& path) {
  const std::vector<std::string> lines = readTrace(path);
  base::Ref<LuaVm> vm;
  std::string where = path;
  base::Array<std::string> skip{};
  base::JsonArray pending{};
  double pendingAt = 0;
  double calls = 0;
  double window = 0;
  for (const std::string& text : lines) {
    const base::Json line = base::Json::parse(text);
    const std::string op = line["op"].asString();
    if (op == "case") {
      where = path + ": " + line["name"].asString();
      skip = base::Array<std::string>{};
      for (const auto& s : line["skip"].asArray()) skip.push(s.asString());
    } else if (op == "stream") {
      where = path + ": " + line["package"].asString();
    } else if (op == "create") {
      vm = LuaVm::create(base::make<VmOptions>({.memoryBytes = line["memoryBytes"].asNumber()}));
      window = 0;
    } else if (op == "limit") {
      vm->memoryLimit = line["bytes"].asNumber();
    } else if (op == "compile") {
      const auto args = line["args"].asArray();
      if (line["error"].isString()) {
        std::string pattern;
        for (const char c : line["error"].asString()) {
          if (std::string("\\^$.|?*+()[]{}").find(c) != std::string::npos) pattern.push_back('\\');
          pattern.push_back(c);
        }
        test::throws([&] { vm->compile(args[0].asString(), args[1].asString()); }, pattern, where);
      } else {
        test::equal(vm->compile(args[0].asString(), args[1].asString()), line["result"].asNumber(), where + ": the reference of a compiled chunk");
      }
    } else if (op == "hostFunction") {
      const double ref = vm->hostFunction([&](std::string hostOp, std::string arg) {
        while (pendingAt < pending.length() && pending[pendingAt]["charge"].isNumber()) vm->charge(pending[pendingAt++]["charge"].asNumber());
        if (pendingAt >= pending.length()) base::fail("a host call the trace does not have: " + hostOp);
        const base::Json host = pending[pendingAt++]["host"];
        if (host["op"].asString() != hostOp || host["arg"].asString() != arg)
          base::fail("the host was asked something else: " + hostOp + " " + arg + "\n  expected " + host.stringify());
        return fromBase64(host["reply"].asString());
      });
      test::equal(ref, line["ref"].asNumber(), where + ": the reference of the host function");
    } else if (op == "viewDecoder") {
      test::equal(vm->viewDecoderFor(schemaView(), schemaEvents()), line["result"].asNumber(), where + ": the reference of the view reader");
    } else if (op == "setTraceback") {
      vm->setTraceback(line["args"].asArray()[0].asNumber());
    } else if (op == "beginBudget") {
      const auto args = line["args"].asArray();
      vm->beginBudget(args[0].asNumber(), args.length() > 1 && args[1].isNumber() ? args[1].asNumber() : 0);
    } else if (op == "charge") {
      vm->charge(line["args"].asArray()[0].asNumber());
    } else if (op == "call") {
      base::Array<CallArg> args{};
      for (const auto& a : line["args"].asArray()) {
        if (a["s"].isString()) {
          args.push(CallArg(a["s"].asString()));
        } else if (a["n"].isNumber()) {
          args.push(CallArg(a["n"].asNumber()));
        } else if (a["b"].isString()) {
          args.push(CallArg(fromBase64(a["b"].asString())));
        } else if (a["p"].isArray()) {
          base::Array<base::Uint8Array> parts{};
          for (const auto& p : a["p"].asArray()) parts.push(fromBase64(p.asString()));
          args.push(CallArg(parts));
        } else {
          args.push(CallArg(base::make<CallRef>({.ref = a["r"].asNumber()})));
        }
      }
      pending = line["events"].asArray();
      pendingAt = 0;
      const auto result = vm->call(line["fn"].asNumber(), args, line["keep"].asBool());
      const base::Json want = line["result"];
      const std::string at = where + (window > 0 ? ", call " + base::str(window) : "");
      window++;
      test::equal(result->ok, want["ok"].asBool(), at + ": ok" + (result->ok ? "" : " (" + result->message + ")"));
      if (want["ok"].asBool()) {
        const std::string expected = want["value"].asString();
        if (result->value != expected) test::fail(at + ": the text differs, " + excerpt(expected, result->value));
      } else {
        test::equal(base::str(*result->kind), want["kind"].asString(), at + ": the kind of failure");
        if (result->message != want["message"].asString())
          test::fail(at + ": the message differs, " + excerpt(want["message"].asString(), result->message));
      }
      if (!skip.includes("instructions")) test::equal(vm->instructions, line["instructions"].asNumber(), at + ": instructions");
      test::equal(pendingAt, pending.length(), at + ": every host call of the trace was made");
      calls++;
    }
  }
  return calls;
}

base::Array<std::string> traces() {
  const char* dir = std::getenv("CL_SCRIPT_TRACES");
  const std::string root = dir != nullptr ? std::string(dir) : base::repoPath("native/tests/script/lua");
  base::Array<std::string> out{};
  for (const auto& name : base::readDir(root)) {
    if (base::endsWith(name, ".jsonl") || base::endsWith(name, ".jsonl.xz")) out.push(root + "/" + name);
  }
  return out;
}

}  // namespace

CL_TEST("the version and the limits of the state") {
  const auto vm = LuaVm::create(base::make<VmOptions>({.memoryBytes = 64.0 * 1024 * 1024}));
  test::equal(vm->luaVersion(), 504.0);
  test::equal(vm->deadReason(), base::none);
  test::throws([&] { vm->compile("\x1bLua", "=binary"); }, "attempt to load a binary chunk");
}

CL_TEST("the embedded prelude, API and library are what the TypeScript host loaded") {
  const std::vector<std::string> lines = readTrace(base::repoPath("native/tests/script/lua/stream-bot-needle.jsonl.xz"));
  double modules = 0;
  bool prelude = false;
  for (const std::string& text : lines) {
    const base::Json line = base::Json::parse(text);
    const std::string op = line["op"].asString();
    if (op == "compile" && line["args"].asArray()[1].asString() == "=host.prelude") {
      test::ok(line["args"].asArray()[0].asString() == PRELUDE_SOURCE(), "the prelude (native variant) is the same text");
      prelude = true;
    }
    if (op != "call") continue;
    const auto args = line["args"].asArray();
    // dispatch(1, name, source) adds a module.
    if (args.length() == 3 && args[0]["n"].isNumber() && args[0]["n"].asNumber() == 1 && args[1]["s"].isString()) {
      const std::string name = args[1]["s"].asString();
      const std::string source = args[2]["s"].asString();
      if (name == "cyberlane") {
        test::ok(source == API_SOURCE(), "the API is the same text");
        modules++;
      } else if (LIBRARY().has(name)) {
        test::ok(source == LIBRARY()[name], "the library module " + name + " is the same text");
        modules++;
      }
    }
  }
  test::ok(prelude, "the trace compiles the prelude");
  test::equal(modules, LIBRARY().keys().length() + 1, "every module of the library and the API was compared");
}

CL_TESTS() {
  for (const auto& path : traces()) {
    test::add(base::cat("replays the trace ", base::slice(path, base::lastIndexOf(path, "/") + 1)), [=] {
      const double calls = replay(path);
      test::ok(calls > 0, "the trace has calls");
      base::consoleLog(base::cat("# ", path, ": ", calls, " calls the same"));
    });
  }
}

}  // namespace cl::script
