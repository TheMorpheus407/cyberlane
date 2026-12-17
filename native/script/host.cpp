// The script host: one locked script package, one Lua state, one player.
//
// Per command window the embedder hands over the player's filtered view and gets back the commands the script
// wants to send. The host sits between the two and enforces what the client owes the game: the automation
// level of the package, the assistance switches, the pause and the priority of the hand. Everything else (is
// the target in range, is there a charge, may this be bought here) is the rules core's business, which checks
// a script's commands exactly like a hand's.
//
// The host never throws at the embedder after it was created. A script that fails, runs too long or needs too
// much memory is halted with a reason; the player's own input is not touched by any of this.
#include "script/host.h"

#include "script/codec.h"
#include "script/env.h"
#include "script/schema.h"
#include "script/sha256.h"
#include "script/stdlib.h"
#include "sim/context.h"
#include "sim/pricing/preview.h"
#include "sim/shop/types.h"
#include "sim/types.h"

namespace cl::script {

static base::Ref<WindowResult> EMPTY();
static base::Map<std::string, std::string> libraryHashCache();
static bool isLocked(base::Union<ScriptPackage, LockedPackage> pkg);
static std::string must(base::Ref<CallResult> result, std::string what);
static base::Json stripStepBuild(base::Ref<sim::CatalogueStep> step);
static base::Json fixBuild(base::Json build);
static base::Set<std::string> MOBILITY_CAST_BLOCKS();
static bool nodeHasMobility(base::Json raw);
static base::Ref<GateView> makeGateView(base::Ref<sim::PlayerView> view);

base::Ref<HostLimits> DEFAULT_LIMITS() {
  static thread_local const auto value = base::make<HostLimits>(
      {.instructionsPerWindow = 2'000'000, .instructionsAtStart = 20'000'000, .memoryBytes = 64 * 1024 * 1024, .millisecondsPerWindow = 0});
  return value;
}

/** The start compiles the helper library and the package: it may take this many times the time of a window. */
constexpr double START_TIME_FACTOR = 10;

/** Instructions booked for one price preview, validation or breakdown the host computes for the script. */
constexpr double PREVIEW_COST = 10'000;
/** Commands of one window that are looked at; a script that sends more gets the rest back as blocked. */
constexpr double MAX_COMMANDS = 16;
constexpr double MAX_SAY_CHARS = 200;

/** Key events one window passes on; a player's ten fingers need fewer. */
constexpr double MAX_KEYS_PER_WINDOW = 8;

static base::Ref<WindowResult> EMPTY() {
  static thread_local const auto value = base::make<WindowResult>({.commands = {}, .pings = {}, .messages = {}, .draws = {}, .log = {}});
  return value;
}

static base::Map<std::string, std::string> libraryHashCache() {
  static thread_local const base::Map<std::string, std::string> value;
  return value;
}

/** Hash of the Lua code that ships with the host and runs next to every script. */
std::string libraryHash() {
  auto hash = libraryHashCache().get("native");
  if (hash.has()) return *hash;
  const auto names = LIBRARY().keys().sort();
  const auto text = base::Array<std::string>{PRELUDE_SOURCE(), API_SOURCE(), NATIVE_RUNTIME_HASH()}
                        .concat(names.map([&](std::string n) { return n + "\n" + LIBRARY()[n]; }))
                        .map([&](std::string p) { return base::cat(base::length(p), ":", p); })
                        .join("\n");
  hash = sha256Hex(utf8Encoder()->encode(text));
  libraryHashCache().set("native", *hash);
  return *hash;
}

static bool isLocked(base::Union<ScriptPackage, LockedPackage> pkg) {
  return pkg.is<LockedPackage>();
}

/** Checks, hashes and locks a package with its parameters, as the host does at match start. */
base::Ref<LockedPackage> lock(base::Ref<ScriptPackage> pkg, base::Opt<base::Json> params) {
  return lockPackage(pkg, params.orElse(base::Json{}), libraryHash());
}

namespace {

struct Seen {
  std::string augments;
  base::Array<base::Json> programs;
  base::Null<std::string> programsText;
};
CL_FIELDS(Seen, augments, programs, programsText);

CL_ENUM(HostEventTag, status, blocked, ping, say, key);
CL_ENUM(StatusEventChange, applied, removed);

struct StatusEvent {
  HostEventTag type = HostEventTag::status;
  double tick;
  double target;
  StatusEventChange change;
  std::string kind;
  std::string name;
  double value;
  bool hostile;
};
CL_FIELDS(StatusEvent, type, tick, target, change, kind, name, value, hostile);
CL_TAG(StatusEvent, type);

struct HostEventBlocked {
  HostEventTag type = HostEventTag::blocked;
  double tick;
  std::string command;
  BlockReason reason;
};
CL_FIELDS(HostEventBlocked, type, tick, command, reason);
CL_TAG(HostEventBlocked, type);

struct HostEventPing : Ping {
  HostEventTag type = HostEventTag::ping;
  double tick;
};
CL_FIELDS_EXTENDS(HostEventPing, Ping, type, tick);
CL_TAG(HostEventPing, type);

struct HostEventSay {
  HostEventTag type = HostEventTag::say;
  double tick;
  double seat;
  std::string text;
};
CL_FIELDS(HostEventSay, type, tick, seat, text);
CL_TAG(HostEventSay, type);

struct HostEventKey : KeyEvent {
  double tick;
};
CL_FIELDS_EXTENDS(HostEventKey, KeyEvent, tick);
CL_TAG(HostEventKey, type);

using HostEvent = base::Union<StatusEvent, HostEventBlocked, HostEventPing, HostEventSay, HostEventKey>;

class ScriptHostObject : public ScriptHost {
 private:
  base::Ref<LuaVm> vm;
  double dispatch;
  base::Ref<Control> control;
  base::Ref<ScriptInit> init;
  base::Ref<Interner> strings = base::create<Interner>();
  base::Ref<Writer> body = base::create<Writer>(base::shl(1, 16));
  base::Opt<base::Fn<void(std::string)>> onLog;
  base::Opt<base::Fn<void(base::Ref<HaltReason>)>> onHalt;
  base::Null<base::Ref<HaltReason>> halted;
  std::string lastControl;
  base::Array<base::Ref<Seen>> builds;
  /** Statuses per unit handle as of the last window, as "kind|name|hostile" to value. */
  base::Map<double, base::Map<std::string, double>> statuses;
  base::Array<HostEvent> pending;
  double lastTick = 0;
  double lastPingTick = -1e9;
  double lastSayTick = -1e9;
  /** Lines the script printed in the call that halted it. */
  base::Array<std::string> lastWords;

 public:
  ScriptHostObject(base::Ref<LuaVm> vm, double dispatch, base::Ref<LockedPackage> pkg, base::Ref<HostOptions> options, base::Ref<HostLimits> limits)
      : vm(vm), dispatch(dispatch) {
    package = pkg;
    level = pkg->manifest->automation;
    this->limits = limits;
    init = options->init;
    control = base::create<Control>(level, init->tickRate, init->windowTicks);
    onLog = options->onLog;
    onHalt = options->onHalt;
    stats = base::make<HostStats>({});
  }

  friend class cl::script::ScriptHost;

 private:
  void start(double seed) {
    const auto pkg = package;
    const auto add = [&](std::string name, std::string source) {
      return guard(vm->call(dispatch, {1, name, source}), -1).has();
    };
    if (!add("cyberlane", API_SOURCE())) return;
    for (const auto& name : LIBRARY().keys().sort())
      if (!add(name, LIBRARY()[name])) return;
    for (const auto& name : pkg->modules.keys().sort())
      if (!add(name, pkg->modules[name])) return;
    const auto main = base::split(base::slice(pkg->main, 0, -4), "/").join(".");
    if (!add(main, pkg->mainSource)) return;
    const base::Json config = base::JsonObject{
        {"seed", base::bitOr(seed, 0)},
        {"main", main},
        {"control", base::toJson(control->snapshot())},
        {"init",
         base::JsonObject{
             {"apiVersion", API_VERSION},
             {"seat", init->seat},
             {"team", base::str(init->team)},
             {"slot", init->slot},
             {"teamSize", init->teamSize},
             {"tickRate", init->tickRate},
             {"windowTicks", init->windowTicks},
             {"map", base::toJson(init->map)},
             {"balance", base::toJson(init->balance)},
             {"mode", base::toJson(init->mode)},
             {"params", pkg->params.isNullish() ? base::JsonObject{} : pkg->params},
             {"level", base::str(level)},
             {"package", base::JsonObject{{"name", pkg->manifest->name}, {"version", pkg->manifest->version.orElse("")}, {"hash", pkg->hash}}}}}};
    lastControl = canonicalJson(config["control"]);
    const auto text = guard(vm->call(dispatch, {2, packetParts([&](base::Ref<Writer> w) { writeAny(w, strings, config); })}), -1);
    stats->instructionsAtStart = vm->instructions;
    try {
      if (text.has()) takeOutput(*text, nullptr);
    } catch (const base::Error& e) {
      halt(base::make<HaltReason>(
          {.kind = HaltReasonKind::host, .message = "The script host failed; the script was stopped.", .detail = e.message(), .tick = -1}));
    }
  }

  /** Builds a packet (header of new texts, then the body) as one byte string: the reply of a host function. */
  base::Uint8Array packet(base::Fn<void(base::Ref<Writer>)> write) {
    const auto parts = packetParts(write);
    const base::Uint8Array all(parts[0].length() + parts[1].length());
    for (double i = 0; i < parts[0].length(); i++) all.set(i, parts[0][i]);
    for (double i = 0; i < parts[1].length(); i++) all.set(parts[0].length() + i, parts[1][i]);
    return all;
  }

  base::Array<base::Uint8Array> packetParts(base::Fn<void(base::Ref<Writer>)> write) {
    strings->begin();
    body->reset();
    write(body);
    return {strings->finish(), body->done()};
  }

  /** Null and a halted host if the call failed, else the call's text. */
  base::Null<std::string> guard(base::Ref<CallResult> result, double tick) {
    if (result->ok) return result->value;
    const base::Record<std::string, CallResultKind> sentence = {
        {CallResultKind::error, "The script stopped with an error."},
        {CallResultKind::budget,
         vm->timedOut() ? tick < 0
                              ? base::cat("The script ran longer than ", limits->millisecondsPerWindow * START_TIME_FACTOR, " ms while starting.")
                              : base::cat("The script ran longer than ", limits->millisecondsPerWindow, " ms in one command window.")
         : tick < 0     ? base::cat("The script used more than ", limits->instructionsAtStart, " instructions while starting.")
                        : base::cat("The script used more than ", limits->instructionsPerWindow, " instructions in one command window.")},
        {CallResultKind::memory, base::cat("The script needs more than ", base::round(limits->memoryBytes / 1048576), " MB of memory.")},
        {CallResultKind::crash, "The Lua runtime failed."}};
    // What the script printed before it failed is the first thing its author wants to read. After an error or
    // a spent budget the Lua state is intact and can hand the lines over; after the other two it is not asked.
    if (*result->kind == CallResultKind::error || *result->kind == CallResultKind::budget) {
      try {
        vm->beginBudget(200'000);
        const auto said = vm->call(dispatch, {4});
        if (said->ok && !said->value.empty()) lastWords = takeOutput(said->value, nullptr)->log;
      } catch (...) {
        // The halt is reported without them.
      }
    }
    halt(base::make<HaltReason>({.kind = *base::enumFrom<HaltReasonKind>(base::str(*result->kind)),
                                 .message = sentence[*result->kind],
                                 .detail = result->message,
                                 .tick = tick}));
    return base::none;
  }

  void halt(base::Ref<HaltReason> reason) {
    if (halted) return;
    halted = reason;
    try {
      if (onHalt) (*onHalt)(reason);
    } catch (...) {
      // A listener's fault is not the script's.
    }
  }

 public:
  /** Null while the script runs; otherwise why it was halted. A halted script stays halted. */
  base::Null<base::Ref<HaltReason>> haltReason() override { return halted; }
  std::string hash() override { return package->hash; }

  // ---- what a client's interface calls -------------------------------------------------------------------------

  /** Master pause: while paused the script is not run and sends nothing. */
  void setPaused(bool paused) override { control->setPaused(paused); }
  /** Switches the script's commands of one domain on or off: "movement", "attack", "programs" or "shop". */
  void setSwitch(SwitchDomain domain, bool on) override { control->setSwitch(domain, on); }
  /**
   * Tells the host that the player issued a command by hand. For one second from `tick` (default: the tick of
   * the last view) the script's commands in that command's domain are held back.
   */
  void noteManual(base::Ref<HandCommand> command, base::Opt<double> tick) override { control->noteManual(command, tick.orElse(lastTick)); }
  /** Level, pause, switches and the hand's priority as they are now. */
  base::Ref<ControlSnapshot> controlState() override { return control->snapshot(); }

  /**
   * Hands the script a ping or a team message of a team mate, or a key of its own player; it arrives as an event
   * in the next window. A key the package did not declare, a key while paused and keys beyond the window's
   * share are dropped: the key is the player's input, and it does nothing where no running script waits for it.
   */
  void deliver(base::Ref<DeliveredEvent> event) override {
    if (pending.length() >= 64) return;
    if (event->type == DeliveredEventType::key) {
      const auto declared = package->manifest->keys && package->manifest->keys->some([&](base::Ref<KeyAction> k) { return event->action == k->id; });
      const auto keys = pending.filter([&](HostEvent e) { return e.is<HostEventKey>(); }).length();
      if (!declared || control->isPaused() || keys >= MAX_KEYS_PER_WINDOW) return;
      pending.push(base::make<HostEventKey>({{.action = *event->action, .down = event->down == true}, lastTick}));
      return;
    }
    const auto delivered = base::toJson(event).asObject();
    delivered.set("tick", lastTick);
    pending.push(base::castJson<HostEvent>(delivered));
  }

  // ---- the window ---------------------------------------------------------------------------------------------

  /**
   * One command window: the script's `on_event` for every event of the window and then `on_window`. Returns the
   * commands that passed the level, the switches and the hand's priority. Never throws.
   */
  base::Ref<WindowResult> onWindow(base::Ref<sim::PlayerView> view) override {
    if (halted) return EMPTY();
    lastTick = view->tick;
    const auto gateView = makeGateView(view);
    control->observe(gateView);
    if (control->isPaused()) {
      // Nothing is remembered across a pause: the script wakes up with the view of that moment.
      statuses.clear();
      pending.setLength(0);
      return EMPTY();
    }
    try {
      const auto t0 = nowMs();
      const auto events = hostEvents(view);
      const auto control = this->control->snapshot();
      const auto controlText = canonicalJson(base::toJson(control));
      const auto parts = packetParts([&](base::Ref<Writer> w) {
        w->need(1);
        if (controlText != lastControl) {
          lastControl = controlText;
          w->u8(1);
          writeAny(w, strings, base::toJson(control));
        } else {
          w->u8(0);
        }
        const auto json = base::toJson(view);
        if (events.length() > 0) json.asObject().set("events", json["events"].asArray().concat(base::toJson(events).asArray()));
        encodeView(w, strings, json);
        encodeBuilds(w, json);
      });
      const auto t1 = nowMs();
      vm->beginBudget(limits->instructionsPerWindow, limits->millisecondsPerWindow);
      const auto text = guard(vm->call(dispatch, {3, parts}), view->tick);
      stats->packMs += t1 - t0;
      stats->luaMs += nowMs() - t1;
      stats->instructionsTotal += vm->instructions;
      stats->windows++;
      stats->instructionsLast = vm->instructions;
      if (vm->instructions > stats->instructionsPeak) stats->instructionsPeak = vm->instructions;
      stats->memoryBytes = vm->memoryUsed;
      stats->memoryPeakBytes = vm->memoryPeak;
      if (!text.has()) {
        if (lastWords.length() == 0) return EMPTY();
        const auto result = base::make<WindowResult>(*EMPTY());
        result->log = lastWords;
        return result;
      }
      if (text->empty()) return EMPTY();
      return takeOutput(*text, gateView);
    } catch (const base::Error& e) {
      const auto detail = e.message();
      halt(base::make<HaltReason>(
          {.kind = HaltReasonKind::host, .message = "The script host failed; the script was stopped.", .detail = detail, .tick = view->tick}));
      return EMPTY();
    }
  }

 private:
  /** Sends the builds that changed since the script last saw them. */
  void encodeBuilds(base::Ref<Writer> w, base::Json view) {
    const auto countAt = w->pos;
    w->need(1);
    w->u8(0);
    double count = 0;
    for (const auto& p : view["players"].asArray()) {
      const auto build = p["build"];
      std::string augments;
      for (const auto& k : build["augments"].asObject().keys()) augments += base::cat(k, ":", build["augments"][k], ";");
      const auto seat = p["seat"].asNumber();
      const auto seen = builds.get(seat);
      const auto programs = build["programs"].asArray();
      bool same = seen && seen->augments == augments && seen->programs.length() == programs.length();
      base::Null<std::string> programsText = base::none;
      if (same && seen) {
        for (double i = 0; i < programs.length(); i++) {
          if (seen->programs[i] == programs[i]) continue;
          // Not the same objects (a view that came over the wire is rebuilt): compare by content.
          programsText = base::stringify(programs);
          if (!seen->programsText.has()) seen->programsText = base::stringify(seen->programs);
          same = seen->programsText == programsText;
          break;
        }
      }
      if (same) {
        if (seen) seen->programs = programs;
        continue;
      }
      builds.set(seat, base::make<Seen>({.augments = augments, .programs = programs, .programsText = programsText}));
      w->need(4);
      w->i32(seat);
      writeAny(w, strings, build);
      count++;
    }
    w->bytes.set(countAt, count);
  }

  /** Events the host makes itself: statuses that came and went, commands it held back, pings and messages. */
  base::Array<HostEvent> hostEvents(base::Ref<sim::PlayerView> view) {
    const auto out = pending;
    pending = base::Array<HostEvent>{};
    const auto before = statuses;
    const base::Map<double, base::Map<std::string, double>> now;
    for (const auto& e : view->entities) {
      const auto old = before.get(e->id);
      if (e->effects.length() == 0 && !old) continue;
      const base::Map<std::string, double> current;
      for (const auto& fx : e->effects) {
        const auto key = base::cat(fx->kind, "|", fx->name, "|", fx->hostile ? 1 : 0);
        current.set(key, fx->value);
        if (!old || !old->has(key)) {
          out.push(base::make<StatusEvent>({.tick = view->tick,
                                            .target = e->id,
                                            .change = StatusEventChange::applied,
                                            .kind = fx->kind,
                                            .name = fx->name,
                                            .value = fx->value,
                                            .hostile = fx->hostile}));
        }
      }
      if (old) {
        for (const auto& [key, value] : *old) {
          if (current.has(key)) continue;
          const auto parts = base::split(key, "|");
          out.push(base::make<StatusEvent>({.tick = view->tick,
                                            .target = e->id,
                                            .change = StatusEventChange::removed,
                                            .kind = parts[0],
                                            .name = parts[1],
                                            .value = value,
                                            .hostile = parts[2] == "1"}));
        }
      }
      if (current.size() > 0) now.set(e->id, current);
    }
    // A unit that left the view takes its statuses with it; nothing is reported about what cannot be seen.
    statuses = now;
    return out;
  }

  /** Reads what the script queued, and passes on what its level, the switches and the hand allow. */
  base::Ref<WindowResult> takeOutput(std::string text, base::Ref<GateView> view) {
    if (text.empty()) return EMPTY();
    const auto out = base::Json::parse(text);
    const auto result = base::make<WindowResult>({.commands = {}, .pings = {}, .messages = {}, .draws = {}, .log = {}});
    if (out["l"].isArray()) {
      for (const auto& line : out["l"].asArray()) {
        if (!line.isString()) continue;
        result->log.push(line.asString());
        try {
          if (onLog) (*onLog)(line.asString());
        } catch (...) {
          // A listener's fault is not the script's.
        }
      }
    }
    // Before the first window there is no view to act on: commands queued by on_start are dropped.
    if (!view) return result;
    const auto tick = view->tick;
    const auto block = [&](std::string command, BlockReason reason) {
      stats->blocked++;
      if (pending.length() < 64) pending.push(base::make<HostEventBlocked>({.tick = tick, .command = command, .reason = reason}));
    };
    const auto commands = out["c"].isArray() ? out["c"].asArray() : base::JsonArray{};
    for (double i = 0; i < commands.length(); i++) {
      const auto raw = commands[i];
      const auto type = raw.isObject() && raw["type"].isString() ? raw["type"].asString() : "?";
      if (i >= MAX_COMMANDS) {
        block(type, BlockReason::tooMany);
        continue;
      }
      if (type == "?" || raw.isNull() || !domainOf(type).has() || domainOf(type) == Domain::comms) {
        block(type, BlockReason::malformed);
        continue;
      }
      const auto command = base::make<GateCommand>({{.type = type}, raw["target"]});
      if (raw["program"].isString()) command->program = raw["program"].asString();
      const auto reason = control->gate(command, view);
      if (reason.has()) {
        block(type, *reason);
        continue;
      }
      if (type == "quote" || type == "commit") raw.asObject().set("build", fixBuild(raw["build"]));
      if (!sim::isWellFormed(raw)) {
        block(type, BlockReason::malformed);
        continue;
      }
      result->commands.push(base::castJson<sim::Command>(raw));
      stats->commands++;
    }
    const auto pings = out["p"].isArray() ? out["p"].asArray() : base::JsonArray{};
    const auto says = out["s"].isArray() ? out["s"].asArray() : base::JsonArray{};
    const auto second = init->tickRate;
    for (const auto& raw : pings) {
      const auto reason = control->gate(base::make<GateCommand>({{.type = "ping"}}), view);
      if (reason.has())
        block("ping", *reason);
      else if (!raw.isObject() || !raw["x"].isNumber() || !raw["y"].isNumber() || tick - lastPingTick < second)
        block("ping", BlockReason::tooMany);
      else {
        lastPingTick = tick;
        result->pings.push(base::make<Ping>({.seat = init->seat,
                                             .x = raw["x"].asNumber(),
                                             .y = raw["y"].asNumber(),
                                             .kind = raw["kind"].isString() ? base::slice(raw["kind"].asString(), 0, 24) : "ping"}));
      }
    }
    for (const auto& raw : says) {
      const auto reason = control->gate(base::make<GateCommand>({{.type = "say"}}), view);
      if (reason.has())
        block("say", *reason);
      else if (!raw.isString() || tick - lastSayTick < second)
        block("say", BlockReason::tooMany);
      else {
        lastSayTick = tick;
        result->messages.push(base::make<TeamMessage>({.seat = init->seat, .text = base::slice(raw.asString(), 0, MAX_SAY_CHARS)}));
      }
    }
    const auto drawn = readDraws(out["d"], tick, init->tickRate);
    result->draws = drawn->ops;
    if (drawn->malformed > 0) block("draw", BlockReason::malformed);
    if (drawn->tooMany > 0) block("draw", BlockReason::tooMany);
    return result;
  }
};

}  // namespace

/**
 * Locks the package, loads it into the runtime's Lua state and runs `on_start`. Throws only if the package
 * cannot be locked, asks for more than the mode permits, or the runtime was used before. A script that fails
 * while loading gives a host that is halted with the reason.
 */
base::Ref<ScriptHost> ScriptHost::start(base::Ref<LuaRuntime> runtime, base::Ref<HostOptions> options) {
  const auto pkg = isLocked(options->package) ? options->package.as<LockedPackage>() : lock(options->package.as<ScriptPackage>(), options->params);
  const auto allowed = modeLevel(options->modeAutomation);
  if (options->modeAutomation.has() && !levelWithin(pkg->manifest->automation, allowed)) {
    throw base::Error(!allowed.has() ? base::cat("this mode is played by hand: no script may run (package \"", pkg->manifest->name, "\")")
                                     : base::cat("this mode permits scripts up to the level \"", base::str(*allowed), "\", and the package \"",
                                                 pkg->manifest->name, "\" asks for \"", base::str(pkg->manifest->automation), "\""));
  }
  const auto limits = base::make<HostLimits>(*DEFAULT_LIMITS());
  if (const auto patch = options->limits) {
    limits->instructionsPerWindow = patch->instructionsPerWindow.orElse(limits->instructionsPerWindow);
    limits->instructionsAtStart = patch->instructionsAtStart.orElse(limits->instructionsAtStart);
    limits->memoryBytes = patch->memoryBytes.orElse(limits->memoryBytes);
    limits->millisecondsPerWindow = patch->millisecondsPerWindow.orElse(limits->millisecondsPerWindow);
  }
  const auto vm = runtime->take();
  vm->memoryLimit = limits->memoryBytes;
  if (vm->luaVersion() != 504) throw base::Error(base::cat("the Lua runtime reports version ", vm->luaVersion(), ", expected 504 (Lua 5.4)"));
  const auto init = options->init;
  // The team size is part of the price (control is worth what the allies add on a held target): without it
  // a script's preview in a team mode is lower than what the rules core charges, and its purchases are refused.
  const auto preview = sim::createPreview(init->balance, init->pricing ? *init->pricing : sim::DEFAULT_PRICING(), init->windowTicks, init->teamSize);
  // Set below, once the host exists; the host function needs its interner.
  const base::Cell<base::WeakRef<ScriptHostObject>> host;
  const auto hostFn = vm->hostFunction([=](std::string op, std::string arg) {
    const auto h = host.get().lock();
    h->vm->charge(PREVIEW_COST);
    base::Json reply;
    const auto value = base::Json::parse(arg);
    if (op == "price" || op == "explain") {
      const auto r = preview->explain(fixBuild(value));
      if (const auto problem = r.tryAs<sim::BuildProblem>())
        reply = base::JsonObject{{"reason", problem->reason}, {"errors", base::toJson(problem->errors)}};
      else
        reply = op == "price" ? base::JsonObject{{"price", r.as<sim::PriceBreakdown>()->total}} : base::JsonObject{{"breakdown", base::toJson(r)}};
    } else if (op == "validate") {
      const auto r = preview->validate(value);
      reply = r->ok ? base::JsonObject{{"ok", true}} : base::JsonObject{{"ok", false}, {"errors", base::toJson(r->errors)}};
    } else if (op == "catalogue") {
      const auto cat = preview->catalogue(base::castJson<base::Ref<sim::BuildRequest>>(fixBuild(value)));
      reply = base::JsonObject{{"catalogue", base::JsonObject{{"price", cat->price},
                                                              {"standing", base::toJson(cat->standing)},
                                                              {"stats", cat->stats.map([&](base::Ref<sim::StatEntry> s) -> base::Json {
                                                                 const auto stat = base::toJson(s).asObject();
                                                                 stat.set("up", s->up ? stripStepBuild(*s->up) : base::Json(nullptr));
                                                                 stat.set("down", s->down ? stripStepBuild(*s->down) : base::Json(nullptr));
                                                                 return stat;
                                                               })},
                                                              {"programs", cat->programs.map([&](base::Ref<sim::ProgramCatalogue> p) -> base::Json {
                                                                 const auto program = base::toJson(p).asObject();
                                                                 program.set("steps", p->steps.map(stripStepBuild));
                                                                 program.set("remove", p->remove ? stripStepBuild(*p->remove) : base::Json(nullptr));
                                                                 return program;
                                                               })},
                                                              {"additions", cat->additions.map(stripStepBuild)},
                                                              {"steps", cat->steps.map(stripStepBuild)}}}};
    } else if (op == "step") {
      const auto req = value;
      const auto step = req.isObject() && req["id"].isString()
                            ? preview->findStep(base::castJson<base::Ref<sim::BuildRequest>>(fixBuild(req["build"])), req["id"].asString())
                            : base::Null<base::Ref<sim::CatalogueStep>>{};
      reply = step ? base::JsonObject{{"step", base::toJson(*step)}} : base::JsonObject{};
    } else if (op == "describeAmount") {
      const auto req = value;
      const auto aug = req.isObject() && req["augments"].isObject() ? base::castJson<base::Record<double>>(req["augments"]) : base::Record<double>{};
      reply = base::JsonObject{{"breakdown", base::toJson(preview->describeAmount(req.isObject() ? req["amount"] : base::Json{}, aug))}};
    } else {
      throw base::Error("unknown host function");
    }
    return h->packet([&](base::Ref<Writer> w) { writeAny(w, h->strings, reply); });
  });
  vm->beginBudget(limits->instructionsAtStart, limits->millisecondsPerWindow * START_TIME_FACTOR);
  const auto prelude = vm->compile(PRELUDE_SOURCE(), "=host.prelude");
  const auto entries = must(
      vm->call(prelude, {decoderLua(), base::make<CallRef>({.ref = hostFn}), base::make<CallRef>({.ref = vm->viewDecoder()})}, true), "host prelude");
  const auto dispatch = base::toNumber(must(vm->call(base::toNumber(entries), {1}, true), "host prelude"));
  vm->setTraceback(base::toNumber(must(vm->call(base::toNumber(entries), {2}, true), "host prelude")));
  const auto result = base::create<ScriptHostObject>(vm, dispatch, pkg, options, limits);
  host.set(result);
  result->start(options->seed.orElse(1));
  return result;
}

static std::string must(base::Ref<CallResult> result, std::string what) {
  if (!result->ok) throw base::Error(base::cat(what, ": ", result->message));
  return result->value;
}

static base::Json stripStepBuild(base::Ref<sim::CatalogueStep> step) {
  const auto summary = base::toJson(step).asObject();
  summary.del("build");
  return summary;
}

/**
 * A Lua table without entries does not say whether it is a list or a map; the script's side writes it as a
 * list. The one place of a build where an empty map is meant is `augments`.
 */
static base::Json fixBuild(base::Json build) {
  if (!build.isObject()) return build;
  const auto b = build.asObject();
  if (build["augments"].isArray() && build["augments"].asArray().length() == 0) b.set("augments", base::JsonObject{});
  if (build["augments"].isUndefined()) b.set("augments", base::JsonObject{});
  if (build["programs"].isUndefined()) b.set("programs", base::JsonArray{});
  return b;
}

static base::Set<std::string> MOBILITY_CAST_BLOCKS() {
  static thread_local const auto value = base::Set<std::string>::from(base::Array<std::string>{
      "mob.dash", "mob.blink", "mob.leap", "mob.teleport", "mob.grapple", "mob.return", "mob.swap", "mob.portal", "mob.carry_ally"});
  return value;
}

static bool nodeHasMobility(base::Json raw) {
  if (!raw.truthy() || raw.typeOf() != "object") return false;
  if (raw.isArray()) {
    for (double i = 0; i < raw.asArray().length(); i++)
      if (nodeHasMobility(raw[i])) return true;
    return false;
  }
  const auto obj = raw.asObject();
  if (raw["block"].isString() && MOBILITY_CAST_BLOCKS().has(raw["block"].asString())) return true;
  for (const auto& k : obj.keys()) {
    if (k == "block") continue;
    if (nodeHasMobility(obj[k])) return true;
  }
  return false;
}

static base::Ref<GateView> makeGateView(base::Ref<sim::PlayerView> view) {
  const base::Cell<base::Null<base::Set<std::string>>> mobilityIds(base::none);
  const base::Cell<base::Null<base::Set<std::string>>> channelWindupIds(base::none);
  const auto ensureMaps = [=] {
    if (mobilityIds.get().has()) return;
    mobilityIds.set(base::Set<std::string>{});
    channelWindupIds.set(base::Set<std::string>{});
    const auto ownPlayer = view->players.find([&](base::Ref<sim::PlayerInfo> p) { return p->seat == view->seat; });
    if (ownPlayer) {
      for (const auto& prog : ownPlayer->build->programs) {
        if (nodeHasMobility(prog->root)) mobilityIds.get()->add(prog->id);
        const auto root = prog->root;
        if (root["block"] == "act.channel" || (root["castTime"].isNumber() && root["castTime"].asNumber() > 0)) {
          channelWindupIds.get()->add(prog->id);
        }
      }
    }
    // Innate Uplink is a 3 s teleport channel to base.
    for (const auto& ps : view->self->programs) {
      if (ps->id == "uplink") {
        mobilityIds.get()->add(ps->id);
        channelWindupIds.get()->add(ps->id);
      }
    }
  };
  return base::make<GateView>({
      .tick = view->tick,
      .self = base::make<GateViewSelf>({.x = view->self->x,
                                        .y = view->self->y,
                                        .attackRange = view->self->attackRange,
                                        .casting = view->self->casting ? base::make<GateViewSelfCasting>({.program = view->self->casting->program})
                                                                       : base::Ref<GateViewSelfCasting>{}}),
      .find = [=](double handle) -> base::Opt<base::Ref<FindResult>> {
        for (const auto& e : view->entities)
          if (e->id == handle) return base::make<FindResult>({.x = e->x, .y = e->y, .radius = e->radius});
        for (const auto& s : view->structures)
          if (s->id == handle) return base::make<FindResult>({.x = s->x, .y = s->y, .radius = s->radius});
        return base::none;
      },
      .isMobility =
          [=](std::string programId) {
            ensureMaps();
            return mobilityIds.get()->has(programId);
          },
      .isChannelOrWindup =
          [=](std::string programId) {
            ensureMaps();
            return channelWindupIds.get()->has(programId);
          },
  });
}

LuaRuntime::LuaRuntime(base::Ref<LuaVm> vm) {
  this->vm = vm;
}

/** Hands the state to a host; a second host cannot have it. */
base::Ref<LuaVm> LuaRuntime::take() {
  const auto vm = this->vm;
  if (!vm) throw base::Error("this Lua runtime already runs a script; create a new one");
  this->vm = base::none;
  return *vm;
}

/** Creates the Lua state for one script. `wasmUri` tells a browser where to find wasmoon's glue.wasm. */
base::Ref<LuaRuntime> createRuntime(base::Ref<CreateRuntimeOptions> /*options*/) {
  return base::create<LuaRuntime>(LuaVm::create(base::make<VmOptions>({.memoryBytes = DEFAULT_LIMITS()->memoryBytes})));
}

/**
 * Starts a script on a runtime that was created before: locks the package, loads it and runs `on_start`.
 * Synchronous, so a match loop can start its scripts where it starts its other bots.
 */
base::Ref<ScriptHost> startScriptHost(base::Ref<LuaRuntime> runtime, base::Ref<HostOptions> options) {
  return ScriptHost::start(runtime, options);
}

/** Creates a host in one step: a runtime, then the script on it. */
base::Ref<ScriptHost> createScriptHost(base::Ref<HostOptions> options) {
  // Refuse a bad package before a runtime is made for it.
  const auto pkg = isLocked(options->package) ? options->package.as<LockedPackage>() : lock(options->package.as<ScriptPackage>(), options->params);
  const auto runtime = createRuntime(base::make<CreateRuntimeOptions>({.wasmUri = options->wasmUri}));
  const auto copy = base::make<HostOptions>(*options);
  copy->package = pkg;
  return ScriptHost::start(runtime, copy);
}

}  // namespace cl::script
