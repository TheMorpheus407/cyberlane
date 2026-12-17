// One script for one match in the native client (runtime.h): packages/client/src/scripts/runtime.ts with the host
// in the client's own thread instead of a worker.
#include "client/scripts/runtime.h"

#include <exception>

namespace cl::client {

namespace {

constexpr double RING = 300;
constexpr double LOG_LINES = 60;

void push(base::Array<double> ring, double v) {
  ring.push(v);
  if (ring.length() > RING) ring.shift();
}

base::Record<bool, script::SwitchDomain> levelDomains(PackageLevel level) {
  using script::SwitchDomain;
  switch (level) {
    case PackageLevel::base_:
      return {{SwitchDomain::movement, false}, {SwitchDomain::attack, false}, {SwitchDomain::programs, false}, {SwitchDomain::shop, true}};
    case PackageLevel::noMovement:
      return {{SwitchDomain::movement, false}, {SwitchDomain::attack, true}, {SwitchDomain::programs, true}, {SwitchDomain::shop, true}};
    case PackageLevel::full:
      break;
  }
  return {{SwitchDomain::movement, true}, {SwitchDomain::attack, true}, {SwitchDomain::programs, true}, {SwitchDomain::shop, true}};
}

}  // namespace

ScriptRuntime::ScriptRuntime(base::Ref<RuntimeOptions> opts)
    : name(opts->package->manifest["name"].isString() ? opts->package->manifest["name"].asString() : std::string()),
      level(opts->level),
      hash(opts->hash),
      stats(base::make<RuntimeStats>({.windows = 0,
                                      .answers = 0,
                                      .commands = 0,
                                      .lateAnswers = 0,
                                      .lateCommands = 0,
                                      .dropped = 0,
                                      .onTime = 0,
                                      .missed = 0,
                                      .answerMs = {},
                                      .roundTripMs = {},
                                      .workerMs = {},
                                      .instructionsLast = 0,
                                      .instructionsPeak = 0,
                                      .memoryBytes = 0})),
      opts(opts),
      hand(base::create<script::HandPriority>(opts->init->tickRate, opts->init->windowTicks)),
      tickRate(opts->init->tickRate) {}

bool ScriptRuntime::owns(double n) {
  return awaiting.has(n) || recent.has(n);
}

void ScriptRuntime::say(std::string line) {
  log.push(base::length(line) > 300 ? base::cat(base::slice(line, 0, 300), "...") : line);
  if (log.length() > LOG_LINES) log.splice(0, log.length() - LOG_LINES);
}

void ScriptRuntime::setHalt(base::Ref<script::HaltReason> why) {
  if (halt) return;
  halt = why;
  current = RuntimeState::halted;
  reason = why->message;
  // A window that ran out of instructions used all of them (the host's counters stop at the last whole window).
  if (why->kind == script::HaltReasonKind::budget && why->tick >= 0 && base::includes(why->message, "instructions"))
    stats->instructionsLast = INSTRUCTION_LIMIT;
}

RuntimeState ScriptRuntime::start() {
  const auto refusal = levelRefusal(name, level, opts->roomLevel);
  if (refusal.has()) {
    current = RuntimeState::refused;
    reason = refusal;
    return current;
  }
  const base::Array<std::string> started{};
  try {
    const auto limits = base::make<script::HostLimitsPatch>({});
    limits->millisecondsPerWindow = SCRIPT_MS_PER_WINDOW;
    const auto options = base::make<script::HostOptions>({.package = opts->package,
                                                          .params = opts->params,
                                                          .init = opts->init,
                                                          .seed = opts->seed,
                                                          .limits = limits,
                                                          .modeAutomation = hostAutomation(opts->roomLevel)});
    options->onLog = base::Fn<void(std::string)>([started](std::string line) { started.push(line); });
    const auto made = script::createScriptHost(options);
    host = made;
    for (const auto& line : started) say(line);
    if (made->hash() != hash) {
      // The host hashes what it runs. If that is not what the menu showed, the script does not run.
      setHalt(base::make<script::HaltReason>({.kind = script::HaltReasonKind::host,
                                              .message = "The package the host loaded is not the package that was locked (the hashes differ). The "
                                                         "script was not started.",
                                              .detail = "",
                                              .tick = -1}));
    } else if (const auto why = made->haltReason()) {
      setHalt(*why);
    } else {
      // Pause and switches set while the script was starting.
      if (paused) made->setPaused(true);
      for (const auto& d : SWITCHES())
        if (!switches[d]) made->setSwitch(d, false);
      current = paused ? RuntimeState::paused : RuntimeState::running;
    }
    noteHostStats();
  } catch (const std::exception& err) {
    current = RuntimeState::refused;
    reason = std::string(err.what());
    host = base::none;
  }
  return current;
}

void ScriptRuntime::onView(base::Ref<sim::PlayerView> view) {
  latestTick = view->tick;
  casting = view->self->casting ? base::Opt<std::string>(view->self->casting->program) : base::none;
  hand->advance(view->tick);
  latestWindow = view->window;
  if (!host || current == RuntimeState::starting || current == RuntimeState::halted || current == RuntimeState::refused || disposed) return;
  const auto h = *host;
  stats->windows++;
  const double before = base::nowMs();
  const auto answer = h->onWindow(view);
  stats->answers++;
  push(stats->roundTripMs, base::nowMs() - before);
  for (const auto& line : answer->log) say(line);
  for (const auto& m : answer->messages) say(base::cat("[team] ", m->text));
  noteHostStats();
  if (const auto halted = h->haltReason()) {
    setHalt(*halted);
    return;
  }
  if (answer->draws.length() > 0 && opts->onDraw) (*opts->onDraw)(answer->draws);
  if (answer->commands.length() == 0) return;
  double sent = 0;
  for (const auto& command : answer->commands) {
    const auto asHand = base::make<script::HandCommand>({.type = base::str(CL_GET(command, type))});
    if (const auto cast = command.tryAs<sim::CommandCast>()) asHand->program = cast->program;
    if (sent >= MAX_SCRIPT_COMMANDS_PER_WINDOW || hand->hasPriority(asHand, latestTick, casting)) {
      stats->dropped++;
      continue;
    }
    const auto n = opts->sink->submit(command);
    if (!n.has()) {
      stats->dropped++;
      continue;
    }
    sent++;
    stats->commands++;
    awaiting.set(*n, view->window);
    if (awaiting.size() > 400) awaiting.del(*awaiting.keys().begin());
  }
  if (sent > 0) push(stats->answerMs, base::nowMs() - before);
}

void ScriptRuntime::noteHostStats() {
  if (!host) return;
  const auto s = (*host)->stats;
  stats->instructionsLast = s->instructionsLast;
  stats->instructionsPeak = s->instructionsPeak;
  stats->memoryBytes = s->memoryBytes;
  const double total = s->packMs + s->luaMs;
  push(stats->workerMs, base::max(0.0, total - hostTimeBefore));
  hostTimeBefore = total;
}

void ScriptRuntime::onAck(double n, double w) {
  const auto meant = awaiting.get(n);
  if (!meant.has()) return;
  awaiting.del(n);
  recent.add(n);
  if (recent.size() > 200) recent.del(*recent.values().begin());
  if (w == *meant)
    stats->onTime++;
  else
    stats->missed++;
}

void ScriptRuntime::onRefused(double n) {
  if (awaiting.del(n)) stats->dropped++;
}

void ScriptRuntime::noteManual(base::Ref<script::HandCommand> command) {
  const auto input = command->type == "cancel" ? base::make<script::HandCommand>({.type = "cancel", .program = casting}) : command;
  const double tick = base::max(0.0, latestTick);
  if (!hand->take(input, tick)) return;
  if (host && (current == RuntimeState::running || current == RuntimeState::paused)) (*host)->noteManual(input, tick);
}

void ScriptRuntime::key(std::string action, bool down) {
  if (host && current == RuntimeState::running)
    (*host)->deliver(base::make<script::DeliveredEvent>({.type = script::DeliveredEventType::key, .action = action, .down = down}));
}

void ScriptRuntime::setPaused(bool on) {
  if (paused == on) return;
  paused = on;
  say(on ? "-- paused by the player --" : "-- resumed --");
  if (host && (current == RuntimeState::running || current == RuntimeState::paused)) {
    (*host)->setPaused(on);
    current = on ? RuntimeState::paused : RuntimeState::running;
  }
}

bool ScriptRuntime::togglePause() {
  setPaused(!paused);
  return paused;
}

void ScriptRuntime::setSwitch(script::SwitchDomain domain, bool on) {
  switches.set(domain, on);
  if (host && (current == RuntimeState::running || current == RuntimeState::paused)) (*host)->setSwitch(domain, on);
}

base::Ref<RuntimeView> ScriptRuntime::view() {
  const auto domains = levelDomains(level);
  const base::Array<script::SwitchDomain> held{};
  double until = 0;
  if (current == RuntimeState::running || current == RuntimeState::paused) {
    const auto priority = hand->snapshot();
    for (const auto& d : SWITCHES()) {
      const double t = priority[d];
      if (t > latestTick && domains[d]) {
        held.push(d);
        until = base::max(until, t);
      }
    }
  }
  base::Null<base::Ref<ErrorPlace>> place = base::none;
  if (halt && !(*halt)->detail.empty())
    place = errorPlace((*halt)->detail, declaredFiles(base::castJson<base::Ref<script::ScriptManifest>>(opts->package->manifest)));
  return base::make<RuntimeView>({.name = name,
                                  .level = level,
                                  .hash = hash,
                                  .state = current,
                                  .reason = reason,
                                  .place = place,
                                  .paused = paused,
                                  .domains = domains,
                                  .switches = switches.clone(),
                                  .hand = held,
                                  .handSeconds = held.length() > 0 ? base::max(0.0, (until - latestTick) / tickRate) : 0,
                                  .stats = stats,
                                  .log = log.slice()});
}

void ScriptRuntime::dispose() {
  if (disposed) return;
  disposed = true;
  host = base::none;
}

}  // namespace cl::client
