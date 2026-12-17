// Script packages as players of a headless match. A seat whose bot type is "lua:<package>" is played by that
// package of content/scripts, running in the script host exactly as it would in a player's client: it gets the
// seat's filtered view and nothing else, and its commands pass the host's level check before they are submitted.
//
// A session belongs to one match. Every script gets a fresh Lua runtime, so that a script's behaviour depends
// on the match and not on what ran in the process before.
#include "league/scripts.h"

#include "bots/bots/builder.h"
#include "bots/index.h"
#include "script/node.h"

namespace cl::league {

namespace {
struct ParseTypeResult;
}

static base::Map<std::string, base::Ref<script::ScriptPackage>> packages();
static base::Ref<ParseTypeResult> parseType(std::string type);
static base::Ref<script::ScriptPackage> packageOf(std::string type);
static base::Array<base::Ref<BotSpec>> rosters(base::Ref<MatchContent> content, base::Ref<MatchOptions> options);

bool isScript(std::string type) {
  return base::startsWith(type, SCRIPT_PREFIX) || base::startsWith(type, GENERIC_PREFIX) || base::startsWith(type, ORDER_PREFIX);
}

/** The build a type names, if it names one: from the book, else from the register of @cyberlane/botclient. */
base::Null<base::Ref<bots::BuildSpec>> buildOf(std::string type, BuildBook book) {
  const base::Null<std::string> prefix = base::startsWith(type, GENERIC_PREFIX) ? GENERIC_PREFIX
                                         : base::startsWith(type, TS_PREFIX)    ? TS_PREFIX
                                         : base::startsWith(type, ORDER_PREFIX) ? base::Null<std::string>(ORDER_PREFIX)
                                                                                : base::none;
  if (prefix == base::none) return base::none;
  const auto name = base::split(base::slice(type, base::length(*prefix)), ":").get(prefix == ORDER_PREFIX ? 1 : 0).orElse("undefined");
  const auto specific = book.get(name);
  const auto build = specific.has() ? specific : bots::BUILDS().get(name);
  if (!build)
    throw base::Error(
        base::cat("unknown build \"", name, "\" in \"", type, "\" (known: ", book.keys().concat(bots::BUILDS().keys()).join(", "), ")"));
  return build;
}

static base::Map<std::string, base::Ref<script::ScriptPackage>> packages() {
  static thread_local const base::Map<std::string, base::Ref<script::ScriptPackage>> value;
  return value;
}

namespace {
struct ParseTypeResult {
  std::string name;
  base::Null<std::string> variant;
};
CL_FIELDS(ParseTypeResult, name, variant);
}  // namespace

/**
 * "lua:<package>" or "lua:<package>:<variant>": the variant is a free word handed to the script as params.variant.
 * "gen:<build>" or "gen:<build>:<variant>" is the generic package; the build travels in the seat's BotSpec.
 */
static base::Ref<ParseTypeResult> parseType(std::string type) {
  if (base::startsWith(type, GENERIC_PREFIX))
    return base::make<ParseTypeResult>(
        {.name = GENERIC_PACKAGE, .variant = base::split(base::slice(type, base::length(GENERIC_PREFIX)), ":").get(1)});
  if (base::startsWith(type, ORDER_PREFIX)) {
    const auto parts = base::split(base::slice(type, base::length(ORDER_PREFIX)), ":");
    const auto script = parts[0];
    const auto variant = parts.get(2);
    return base::make<ParseTypeResult>({.name = "bot-" + script, .variant = variant});
  }
  const auto parts = base::split(base::slice(type, base::length(SCRIPT_PREFIX)), ":");
  const auto name = parts[0];
  const auto variant = parts.get(1);
  return base::make<ParseTypeResult>({.name = name, .variant = variant});
}

static base::Ref<script::ScriptPackage> packageOf(std::string type) {
  const auto name = parseType(type)->name;
  auto pkg = packages().get(name);
  if (!pkg) {
    pkg = script::loadScript(name);
    packages().set(name, *pkg);
  }
  return *pkg;
}

namespace {
struct OpenScriptsHostsDropped {
  double n;
};
CL_FIELDS(OpenScriptsHostsDropped, n);

struct OpenScriptsHosts {
  double seat;
  std::string team;
  std::string name;
  base::Ref<script::ScriptHost> host;
  base::Array<std::string> log;
  base::Array<std::string> tail;
  base::Ref<OpenScriptsHostsDropped> dropped;
};
CL_FIELDS(OpenScriptsHosts, seat, team, name, host, log, tail, dropped);

class OpenScriptsObject : public ScriptSession {
 public:
  explicit OpenScriptsObject(double count) {
    for (double i = 0; i < count; i++) runtimes.push(script::createRuntime());
  }

  base::Ref<bots::Bot> createBot(base::Ref<BotSpec> spec, base::Ref<bots::BotInit> init) override {
    if (!isScript(spec->type)) return spec->build ? bots::createBuildBot(base::deepClone(*spec->build))(init) : bots::createBot(spec->type, init);
    const auto runtime = runtimes.pop();
    if (!runtime) throw base::Error("more script seats than runtimes were prepared");
    const base::Array<std::string> log;
    const base::Array<std::string> tail;
    const auto dropped = base::make<OpenScriptsHostsDropped>({.n = 0});
    const auto host =
        script::startScriptHost(*runtime, base::make<script::HostOptions>({
                                              .package = packageOf(spec->type),
                                              .params =
                                                  [&] {
                                                    const base::JsonObject params = {{"lane", spec->lane}, {"role", spec->role.orElse("lane")}};
                                                    if (!parseType(spec->type)->variant.orElse("").empty())
                                                      params.set("variant", *parseType(spec->type)->variant);
                                                    // The generic package plays what it is handed: purchase order and Augment cycles, nothing else.
                                                    if (spec->build) {
                                                      const base::JsonObject build = {{"name", spec->build->name},
                                                                                      {"opening", base::toJson(spec->build->opening)},
                                                                                      {"plans", base::toJson(spec->build->plans)}};
                                                      if (spec->build->style) build.set("style", base::toJson(*spec->build->style));
                                                      params.set("build", build);
                                                    }
                                                    return base::Json(params);
                                                  }(),
                                              .init = base::make<script::ScriptInit>({.seat = init->seat,
                                                                                      .team = init->team,
                                                                                      .slot = init->slot,
                                                                                      .teamSize = init->teamSize,
                                                                                      .tickRate = init->tickRate,
                                                                                      .windowTicks = init->windowTicks,
                                                                                      .map = init->map,
                                                                                      .balance = init->balance,
                                                                                      .mode = init->mode,
                                                                                      .pricing = init->pricing}),
                                              // A script's random stream, like a TypeScript bot's persona, follows the match seed and the seat.
                                              .seed = base::bitOr(init->seed * 7919 + init->seat * 104729 + 17, 0),
                                              // The safety net for a batch: a script that needs ten seconds for one window is stopped. The example
                                              // bots need under a millisecond, so this never shapes a match that a replay has to reproduce.
                                              .limits = base::make<script::HostLimitsPatch>({.millisecondsPerWindow = 10'000}),
                                              .modeAutomation = init->mode->automation,
                                              .onLog =
                                                  [=](std::string line) {
                                                    if (log.length() < 20) {
                                                      log.push(line);
                                                      return;
                                                    }
                                                    tail.push(line);
                                                    if (tail.length() > 10) {
                                                      tail.shift();
                                                      dropped->n++;
                                                    }
                                                  },
                                          }));
    const auto entry = base::make<OpenScriptsHosts>({.seat = init->seat,
                                                     .team = base::str(init->team),
                                                     .name = base::slice(spec->type, base::length(SCRIPT_PREFIX)),
                                                     .host = host,
                                                     .log = log,
                                                     .tail = tail,
                                                     .dropped = dropped});
    hosts.push(entry);
    class CreateBotObject : public bots::Bot {
     public:
      CreateBotObject(base::Ref<script::ScriptHost> host, base::Array<base::Ref<OpenScriptsHosts>> hosts, base::Ref<OpenScriptsHosts> entry)
          : host(host), hosts(hosts), entry(entry) {}

      base::Array<sim::Command> onWindow(base::Ref<sim::PlayerView> view) override {
        const auto result = host->onWindow(view);
        // Pings and team messages are not commands of the rules core yet: the session carries them to the
        // scripts of the same team, where they arrive as events of the next window.
        if (result->pings.length() > 0 || result->messages.length() > 0) {
          for (const auto& other : hosts) {
            if (other == entry || other->team != entry->team) continue;
            for (const auto& ping : result->pings)
              other->host->deliver(base::make<script::DeliveredEvent>(
                  {.type = script::DeliveredEventType::ping, .seat = ping->seat, .x = ping->x, .y = ping->y, .kind = ping->kind}));
            for (const auto& message : result->messages)
              other->host->deliver(
                  base::make<script::DeliveredEvent>({.type = script::DeliveredEventType::say, .seat = message->seat, .text = message->text}));
          }
        }
        return result->commands;
      }

     private:
      base::Ref<script::ScriptHost> host;
      base::Array<base::Ref<OpenScriptsHosts>> hosts;
      base::Ref<OpenScriptsHosts> entry;
    };
    return base::create<CreateBotObject>(host, hosts, entry);
  }

  base::Array<base::Ref<ScriptReport>> report() override {
    return hosts
        .map([&](base::Ref<OpenScriptsHosts> h) {
          return base::make<ScriptReport>(
              {.seat = h->seat,
               .name = h->name,
               .hash = h->host->hash(),
               .halted = h->host->haltReason(),
               .windows = h->host->stats->windows,
               .instructionsPeak = h->host->stats->instructionsPeak,
               .instructionsMean = h->host->stats->windows > 0 ? h->host->stats->instructionsTotal / h->host->stats->windows : 0,
               .memoryPeakBytes = h->host->stats->memoryPeakBytes,
               .commands = h->host->stats->commands,
               .blocked = h->host->stats->blocked,
               .packSeconds = h->host->stats->packMs / 1000,
               .luaSeconds = h->host->stats->luaMs / 1000,
               .log = h->log,
               .logTail = h->tail,
               .logDropped = h->dropped->n});
        })
        .sort([](base::Ref<ScriptReport> a, base::Ref<ScriptReport> b) { return a->seat - b->seat; });
  }

 private:
  base::Array<base::Ref<script::LuaRuntime>> runtimes;
  base::Array<base::Ref<OpenScriptsHosts>> hosts;
};
}  // namespace

/** Opens a session with `count` fresh runtimes (one per seat that a script will play). */
base::Ref<ScriptSession> openScripts(double count) {
  return base::create<OpenScriptsObject>(count);
}

/** The roster a match will use, as runMatch works it out. */
static base::Array<base::Ref<BotSpec>> rosters(base::Ref<MatchContent> content, base::Ref<MatchOptions> options) {
  const auto a = options->roster.has() ? *options->roster : content->mode->defaultBots.orElse({}).map([&](base::Ref<sim::ModeDataDefaultBots> d) {
    return base::make<BotSpec>({.type = d->type, .lane = d->lane});
  });
  return a.concat(options->rosterB.orElse(a));
}

/** runMatch for rosters that may name script packages. Without any, it is runMatch. */
base::Ref<ScriptMatchResult> runScriptMatch(base::Ref<MatchContent> content, base::Ref<MatchOptions> options) {
  const auto count = rosters(content, options).filter([&](base::Ref<BotSpec> s) { return isScript(s->type); }).length();
  if (count == 0) return base::make<ScriptMatchResult>({*runMatch(content, options), {}});
  const auto session = openScripts(count);
  const auto copy = base::make<MatchOptions>(*options);
  copy->createBot = [=](base::Ref<BotSpec> spec, base::Ref<bots::BotInit> init) {
    return session->createBot(spec, init);
  };
  const auto result = runMatch(content, copy);
  return base::make<ScriptMatchResult>({*result, session->report()});
}

/**
 * A team of one bot type on the lanes of the mode's default roster. For script packages the seat that the
 * default roster gives to a jungler plays the jungle; every other seat plays its lane.
 */
base::Array<base::Ref<BotSpec>> teamOf(base::Ref<MatchContent> content, std::string type, BuildBook book) {
  const auto build = buildOf(type, book);
  return content->mode->defaultBots.orElse({}).map([&](base::Ref<sim::ModeDataDefaultBots> d) {
    return base::make<BotSpec>({.type = type, .lane = d->lane, .build = build, .role = d->type == "jungler" ? "jungle" : "lane"});
  });
}

/** One line per script that did not run to the end, empty if all did. */
base::Array<std::string> haltLines(base::Array<base::Ref<ScriptReport>> scripts) {
  return scripts.filter([&](base::Ref<ScriptReport> s) { return s->halted.has(); }).map([&](base::Ref<ScriptReport> s) {
    return base::cat("seat ", s->seat, " (", s->name, ") halted at tick ", s->halted->tick, ": ", s->halted->message, " ",
                     base::split(s->halted->detail, "\n")[0]);
  });
}

}  // namespace cl::league
