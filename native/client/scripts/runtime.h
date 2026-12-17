// One script for one match in the native client: the script host of native/script fed with the server's views, its
// commands handed to the client's command path. What packages/client/src/scripts/runtime.ts is, without its worker.
//
// The browser ran the host in a worker and got each answer a little later. Here the host runs in the client's own
// thread, inside the frame that took the view in: the script sees exactly the view the server sent for a window
// (never the prediction), once, in order, and its commands go out before the next view can arrive, so an answer is
// never late. The rest is the browser's: the room's level is checked before the host is made, a package whose hash
// is not the locked one does not run, at most four script commands go out per window, the hand's priority holds a
// command back, and a script that fails, runs out of budget or takes too long is halted with a reason. Nothing
// here touches the hand's own commands.
#pragma once

#include <string>

#include "base/base.h"
#include "client/scripts/levels.h"
#include "client/scripts/runtimeView.h"
#include "protocol/account.h"
#include "script/control.h"
#include "script/draw.h"
#include "script/host.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::client {

/** Script commands sent per window at most. The server takes six commands a window from a seat, hand and script together. */
inline constexpr double MAX_SCRIPT_COMMANDS_PER_WINDOW = 4;

/**
 * Milliseconds one window of the script may take before it is halted (the start: ten times as long). The host runs
 * in the frame of the game; the instruction budget bounds what a script computes, this bounds what one instruction
 * can cost (a sort of a large table). Far above what a script needs: the examples take well under a millisecond.
 */
inline constexpr double SCRIPT_MS_PER_WINDOW = 200;

/** Where the script's commands go: the same path a hand's commands take. Returns the command number, or null if it was not sent. */
class ScriptSink {
 public:
  virtual ~ScriptSink() = default;
  virtual base::Null<double> submit(sim::Command command) = 0;
};

struct RuntimeOptions {
  base::Ref<script::ScriptPackage> package;
  base::Opt<base::Json> params = base::none;
  /** Hash and level of the locked package, as the library computed them. */
  std::string hash;
  PackageLevel level;
  /** The room's automation level; a package above it is refused here, before any host exists. */
  protocol::AutomationLevelName roomLevel;
  base::Ref<script::ScriptInit> init;
  double seed;
  base::Ref<ScriptSink> sink;
  /** What the script drew in a window, for the player's overlay (never sent anywhere). */
  base::Opt<base::Fn<void(base::Array<script::DrawOp> ops)>> onDraw = base::none;
};

class ScriptRuntime {
 public:
  const std::string name;
  const PackageLevel level;
  const std::string hash;
  const base::Ref<RuntimeStats> stats;

  explicit ScriptRuntime(base::Ref<RuntimeOptions> opts);

  RuntimeState state() const { return current; }
  base::Null<base::Ref<script::HaltReason>> haltReason() const { return halt; }

  /** True if command `n` came from the script (its refusals are the script's to read, not toasts for the player). */
  bool owns(double n);

  /**
   * Checks the level, makes the host and starts the script. Never throws: a package the room does not permit, a
   * package the host refuses and a script that fails while loading all end in a state with a reason.
   */
  RuntimeState start();

  /** A view arrived from the server: the script runs its window on it, and its commands go to the command path. */
  void onView(base::Ref<sim::PlayerView> view);

  /** The server acknowledged command `n` into window `w`. */
  void onAck(double n, double w);

  /** The server refused command `n` before the core saw it. */
  void onRefused(double n);

  /** Gives the selected control to the hand immediately. */
  void noteManual(base::Ref<script::HandCommand> command);

  /** A key of the package's actions went down or up: an event of the script's next window. */
  void key(std::string action, bool down);

  /** Master pause: while paused the script is not run and sends nothing. */
  void setPaused(bool paused);
  bool togglePause();
  bool isPaused() const { return paused; }

  /** Switches the script's commands of one domain on or off. */
  void setSwitch(script::SwitchDomain domain, bool on);

  /** Everything the match panel shows. */
  base::Ref<RuntimeView> view();

  /** The window of the newest view. */
  double window() const { return latestWindow; }

  /** Ends the script and its host (the match is over or was left). */
  void dispose();

 private:
  void say(std::string line);
  void setHalt(base::Ref<script::HaltReason> reason);
  void noteHostStats();

  const base::Ref<RuntimeOptions> opts;
  base::Null<base::Ref<script::ScriptHost>> host = base::none;
  RuntimeState current = RuntimeState::starting;
  base::Null<std::string> reason = base::none;
  base::Null<base::Ref<script::HaltReason>> halt = base::none;
  bool paused = false;
  base::Record<bool, script::SwitchDomain> switches = {{script::SwitchDomain::movement, true},
                                                       {script::SwitchDomain::attack, true},
                                                       {script::SwitchDomain::programs, true},
                                                       {script::SwitchDomain::shop, true}};
  const base::Ref<script::HandPriority> hand;
  base::Opt<std::string> casting = base::none;
  double latestTick = -1;
  double latestWindow = -1;
  const double tickRate;
  base::Array<std::string> log = {};
  /** Sent script commands that wait for their acknowledgement: command number to the window they were decided for. */
  const base::Map<double, double> awaiting = {};
  const base::Set<double> recent = {};
  double hostTimeBefore = 0;
  bool disposed = false;
};

}  // namespace cl::client
