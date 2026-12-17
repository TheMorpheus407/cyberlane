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
#pragma once

#include <string>

#include "base/base.h"
#include "script/control.h"
#include "script/draw.h"
#include "script/package.h"
#include "script/vm.h"
#include "sim/content/data.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::script {

/** What every player knows before the match. The same data a TypeScript bot receives as its `init`. */
struct ScriptInit {
  double seat;
  sim::TeamName team;
  /** Index within the team. */
  double slot;
  double teamSize;
  double tickRate;
  double windowTicks;
  base::Ref<sim::MapData> map;
  /** The balance numbers in effect (with the mode's overrides). */
  base::Ref<sim::BalanceData> balance;
  base::Ref<sim::ModeData> mode;
  /** The published price coefficients; left out, the pricing shipped with the rules core is used. */
  base::Opt<base::Ref<sim::PricingData>> pricing = base::none;
};
CL_FIELDS(ScriptInit, seat, team, slot, teamSize, tickRate, windowTicks, map, balance, mode, pricing);

struct HostLimits {
  /** VM instructions a script may use per command window (events and on_window together). */
  double instructionsPerWindow;
  /** VM instructions for loading the package and running on_start. */
  double instructionsAtStart;
  /** Bytes of memory the Lua state may hold. */
  double memoryBytes;
  /**
   * Milliseconds one command window may take (the start: ten times as long); 0 for no limit. The count bounds what
   * a script computes, and it is the same on every machine; it does not bound time, because a single
   * instruction can sort a large table or copy a large text. This limit does, and it depends on the machine:
   * set it far above what a script needs, as a safety net. In a browser the worker's timeout does the same job.
   */
  double millisecondsPerWindow;
};
CL_FIELDS(HostLimits, instructionsPerWindow, instructionsAtStart, memoryBytes, millisecondsPerWindow);

base::Ref<HostLimits> DEFAULT_LIMITS();

CL_ENUM(HaltReasonKind, error, budget, memory, crash, host);

struct HaltReason {
  /** error: the script raised an error. budget, memory: a limit. crash: the Lua runtime failed. host: a fault of the host itself. */
  HaltReasonKind kind;
  /** One sentence for the player. */
  std::string message;
  /** The Lua error with its stack trace, if there is one. */
  std::string detail;
  /** Tick of the window in which it happened; -1 for the start. */
  double tick;
};
CL_FIELDS(HaltReason, kind, message, detail, tick);

struct Ping {
  double seat;
  double x;
  double y;
  std::string kind;
};
CL_FIELDS(Ping, seat, x, y, kind);

struct TeamMessage {
  double seat;
  std::string text;
};
CL_FIELDS(TeamMessage, seat, text);

CL_ENUM(KeyEventType, key);

/** A key the package declared (manifest "keys"), pressed or released by its own player. */
struct KeyEvent {
  KeyEventType type = KeyEventType::key;
  std::string action;
  bool down;
};
CL_FIELDS(KeyEvent, type, action, down);

struct WindowResult {
  /** Commands to submit for the player, already inside the package's automation level. */
  base::Array<sim::Command> commands;
  /** Pings and team messages the script wants to send. The rules core has no such commands yet; the embedder relays them. */
  base::Array<base::Ref<Ping>> pings;
  base::Array<base::Ref<TeamMessage>> messages;
  /** What the script drew for its own player, checked and capped (draw.ts). The client draws it; nothing else sees it. */
  base::Array<DrawOp> draws;
  /** Lines the script printed. */
  base::Array<std::string> log;
};
CL_FIELDS(WindowResult, commands, pings, messages, draws, log);

struct HostStats {
  double windows;
  /** VM instructions of the last window and the most any window used. */
  double instructionsLast;
  double instructionsPeak;
  double instructionsAtStart;
  /** VM instructions of all windows together. */
  double instructionsTotal;
  double memoryBytes;
  double memoryPeakBytes;
  /** Commands passed on and held back so far. */
  double commands;
  double blocked;
  /** Measured time, for profiling only: packing the views, and running the Lua side (unpacking and the script). */
  double packMs;
  double luaMs;
};
CL_FIELDS(HostStats, windows, instructionsLast, instructionsPeak, instructionsAtStart, instructionsTotal, memoryBytes, memoryPeakBytes, commands,
          blocked, packMs, luaMs);

struct HostLimitsPatch {
  base::Opt<double> instructionsPerWindow = base::none;
  base::Opt<double> instructionsAtStart = base::none;
  base::Opt<double> memoryBytes = base::none;
  base::Opt<double> millisecondsPerWindow = base::none;
};
CL_FIELDS(HostLimitsPatch, instructionsPerWindow, instructionsAtStart, memoryBytes, millisecondsPerWindow);

struct HostOptions {
  /** The script package; it is checked, hashed and locked here unless it already is. */
  base::Union<ScriptPackage, LockedPackage> package;
  /** Fixed with the package and given to the script as `init.params`: the role to play, for example. */
  base::Opt<base::Json> params = base::none;
  base::Ref<ScriptInit> init;
  /** Seed of the script's math.random. The match seed is not known to a client; any number will do. */
  base::Opt<double> seed = base::none;
  base::Opt<base::Ref<HostLimitsPatch>> limits = base::none;
  /** `automation` of the mode (content/modes.json). The package is refused if it asks for more than the mode permits. */
  base::Opt<std::string> modeAutomation = base::none;
  /** Where a browser finds wasmoon's glue.wasm. */
  base::Opt<std::string> wasmUri = base::none;
  base::Opt<base::Fn<void(std::string line)>> onLog = base::none;
  base::Opt<base::Fn<void(base::Ref<HaltReason> reason)>> onHalt = base::none;
};
CL_FIELDS(HostOptions, package, params, init, seed, limits, modeAutomation, wasmUri, onLog, onHalt);

/** Hash of the Lua code that ships with the host and runs next to every script. */
std::string libraryHash();

/** Checks, hashes and locks a package with its parameters, as the host does at match start. */
base::Ref<LockedPackage> lock(base::Ref<ScriptPackage> pkg, base::Opt<base::Json> params = base::none);

CL_ENUM(DeliveredEventType, ping, say, key);

struct DeliveredEvent {
  DeliveredEventType type;
  base::Opt<double> seat = base::none;
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
  base::Opt<std::string> kind = base::none;
  base::Opt<std::string> text = base::none;
  base::Opt<std::string> action = base::none;
  base::Opt<bool> down = base::none;
};
CL_FIELDS(DeliveredEvent, type, seat, x, y, kind, text, action, down);

class LuaRuntime;

// (An interface here: the host's state is the body's, in a class of host.cpp that implements it and sets the four
// fields.)
class ScriptHost {
 public:
  virtual ~ScriptHost() = default;
  base::Ref<LockedPackage> package;
  AutomationLevel level;
  base::Ref<HostLimits> limits;
  base::Ref<HostStats> stats;

  /**
   * Locks the package, loads it into the runtime's Lua state and runs `on_start`. Throws only if the package
   * cannot be locked, asks for more than the mode permits, or the runtime was used before. A script that fails
   * while loading gives a host that is halted with the reason.
   */
  static base::Ref<ScriptHost> start(base::Ref<LuaRuntime> runtime, base::Ref<HostOptions> options);

  /** Null while the script runs; otherwise why it was halted. A halted script stays halted. */
  virtual base::Null<base::Ref<HaltReason>> haltReason() = 0;

  virtual std::string hash() = 0;

  /** Master pause: while paused the script is not run and sends nothing. */
  virtual void setPaused(bool paused) = 0;

  /** Switches the script's commands of one domain on or off: "movement", "attack", "programs" or "shop". */
  virtual void setSwitch(SwitchDomain domain, bool on) = 0;

  /**
   * Tells the host that the player issued a command by hand. For one second from `tick` (default: the tick of
   * the last view) the script's commands in that command's domain are held back.
   */
  virtual void noteManual(base::Ref<HandCommand> command, base::Opt<double> tick = base::none) = 0;

  /** Level, pause, switches and the hand's priority as they are now. */
  virtual base::Ref<ControlSnapshot> controlState() = 0;

  /**
   * Hands the script a ping or a team message of a team mate, or a key of its own player; it arrives as an event
   * in the next window. A key the package did not declare, a key while paused and keys beyond the window's
   * share are dropped: the key is the player's input, and it does nothing where no running script waits for it.
   */
  virtual void deliver(base::Ref<DeliveredEvent> event) = 0;

  /**
   * One command window: the script's `on_event` for every event of the window and then `on_window`. Returns the
   * commands that passed the level, the switches and the hand's priority. Never throws.
   */
  virtual base::Ref<WindowResult> onWindow(base::Ref<sim::PlayerView> view) = 0;
};

/**
 * A fresh Lua state in its own WebAssembly instance, not yet running anything. Creating one is the only step
 * that is asynchronous (the instance has to be compiled); a runtime serves exactly one host.
 */
class LuaRuntime {
 public:
  explicit LuaRuntime(base::Ref<LuaVm> vm);

  /** Hands the state to a host; a second host cannot have it. */
  base::Ref<LuaVm> take();

 private:
  base::Null<base::Ref<LuaVm>> vm;
};

struct CreateRuntimeOptions {
  base::Opt<std::string> wasmUri = base::none;
};
CL_FIELDS(CreateRuntimeOptions, wasmUri);

/** Creates the Lua state for one script. `wasmUri` tells a browser where to find wasmoon's glue.wasm. */
base::Ref<LuaRuntime> createRuntime(base::Ref<CreateRuntimeOptions> options = base::make<CreateRuntimeOptions>({}));

/**
 * Starts a script on a runtime that was created before: locks the package, loads it and runs `on_start`.
 * Synchronous, so a match loop can start its scripts where it starts its other bots.
 */
base::Ref<ScriptHost> startScriptHost(base::Ref<LuaRuntime> runtime, base::Ref<HostOptions> options);

/** Creates a host in one step: a runtime, then the script on it. */
base::Ref<ScriptHost> createScriptHost(base::Ref<HostOptions> options);

}  // namespace cl::script
