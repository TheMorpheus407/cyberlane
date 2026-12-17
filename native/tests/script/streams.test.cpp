// The whole script host against the oracle's streams (native/oracle/README.md, "Streams"): a script seat of a
// recorded match, the views it was shown in full, and what the TypeScript host answered. Here the same package is
// locked and started with the same parameters, seed and limits, shown the same views (with the same pings, messages
// and hand commands before each), and must answer every window with the same commands, pings and messages and be
// halted or not as recorded; its package hash must be the recorded one. Committed (a copy of port/oracle/recordings/quick, in native/tests/script/streams): the script seat of the quick set
// (bot-needle, 150 windows). CL_SCRIPT_STREAMS=<dir> replays every script stream of that directory (the first set,
// on the build machine: native/tests/script/lua/streams.sh).
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "base/test.h"
#include "script/host.h"
#include "script/node.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"

namespace cl::script {

namespace {

std::vector<std::string> readLines(const std::string& path) {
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

/** A value with the members of every object in the order of their keys: two values are equal when these texts are. */
base::Json canonical(const base::Json& v) {
  if (v.isArray()) {
    const base::JsonArray out;
    for (const auto& x : v.asArray()) out.push(canonical(x));
    return base::Json(out);
  }
  if (v.isObject()) {
    const base::JsonObject in = v.asObject();
    base::Array<std::string> keys{};
    for (const auto& k : in.keys()) keys.push(k);
    keys.sort();
    const base::JsonObject out;
    for (const auto& k : keys) out.set(k, canonical(in[k]));
    return base::Json(out);
  }
  return v;
}

/** Replays one stream; returns the number of windows, or -1 if it is not a script seat's. */
double replay(const std::string& path) {
  const std::vector<std::string> lines = readLines(path);
  const base::Json head = base::Json::parse(lines.at(0));
  const base::Json start = head["start"];
  if (!start.isObject()) return -1;
  const std::string where = path.substr(path.rfind('/') + 1);

  base::Opt<base::Ref<HostLimitsPatch>> limits = base::none;
  if (start["limits"].isObject()) limits = base::fromJson<base::Ref<HostLimitsPatch>>(start["limits"], "limits");
  const auto options = base::make<HostOptions>({
      .package = base::Union<ScriptPackage, LockedPackage>(loadScript(start["package"].asString())),
      .params = start["params"],
      .init = base::fromJson<base::Ref<ScriptInit>>(start["init"], "init"),
      .seed = start["seed"].asNumber(),
      .limits = limits,
      .modeAutomation = start["modeAutomation"].isString() ? base::Opt<std::string>(start["modeAutomation"].asString()) : base::none,
  });
  const base::Ref<ScriptHost> host = createScriptHost(options);
  test::equal(host->hash(), start["hash"].asString(), where + ": the hash the package locks to");

  double windows = 0;
  for (std::size_t i = 1; i < lines.size(); i++) {
    const base::Json w = base::Json::parse(lines[i]);
    const std::string at = base::cat(where, ", window ", w["w"].asNumber(), " (tick ", w["tick"].asNumber(), ")");
    const base::JsonArray manual = w["manual"].isArray() ? w["manual"].asArray() : base::JsonArray{};
    if (w["delivered"].isArray()) {
      for (const auto& e : w["delivered"].asArray()) host->deliver(base::fromJson<base::Ref<DeliveredEvent>>(e, "delivered"));
    }
    for (const auto& c : manual) {
      const base::Opt<std::string> program = c["program"].isString() ? base::Opt<std::string>(c["program"].asString()) : base::none;
      host->noteManual(base::make<HandCommand>({.type = c["type"].asString(), .program = program}));
    }
    const base::Ref<WindowResult> result = host->onWindow(base::fromJson<base::Ref<sim::PlayerView>>(w["view"], "view"));

    // What the stream holds as commands is what the seat sent: the hand's commands first (an assist seat), then the
    // script's. The hand's are the `manual` of the next window; here they are taken off the front by count.
    const base::JsonArray recorded = w["commands"].asArray();
    const base::JsonArray mine = base::toJson(result->commands).asArray();
    const double hand = recorded.length() - mine.length();
    if (hand < 0)
      test::fail(
          base::cat(at, ": the host answered ", mine.length(), " commands, the stream has ", recorded.length(), ": ", base::Json(mine).stringify()));
    const base::JsonArray expected = recorded.slice(hand);
    const std::string want = canonical(base::Json(expected)).stringify();
    const std::string got = canonical(base::Json(mine)).stringify();
    if (want != got) test::fail(base::cat(at, ": the commands differ\n      expected: ", want, "\n      native:   ", got));
    test::equal(canonical(base::toJson(result->pings)).stringify(), canonical(w["pings"]).stringify(), at + ": pings");
    test::equal(canonical(base::toJson(result->messages)).stringify(), canonical(w["messages"]).stringify(), at + ": team messages");
    const auto halted = host->haltReason();
    test::equal(halted ? base::str((*halted)->kind) : std::string("-"), w["halted"].isObject() ? w["halted"]["kind"].asString() : std::string("-"),
                at + ": halted");
    windows++;
  }
  return windows;
}

base::Array<std::string> streams() {
  const char* dir = std::getenv("CL_SCRIPT_STREAMS");
  const std::string root = dir != nullptr ? std::string(dir) : base::repoPath("native/tests/script/streams");
  base::Array<std::string> out{};
  for (const auto& name : base::readDir(root)) {
    if (base::includes(name, ".stream.jsonl")) out.push(root + "/" + name);
  }
  return out;
}

}  // namespace

CL_TESTS() {
  for (const auto& path : streams()) {
    test::add(base::cat("answers the stream ", base::slice(path, base::lastIndexOf(path, "/") + 1), " as the TypeScript host did"), [=] {
      const double windows = replay(path);
      if (windows < 0) {
        base::consoleLog(base::cat("# ", path, ": a bot's stream, not a script's"));
        return;
      }
      test::ok(windows > 0, "the stream has windows");
      base::consoleLog(base::cat("# ", path, ": ", windows, " windows answered the same"));
    });
  }
}

}  // namespace cl::script
