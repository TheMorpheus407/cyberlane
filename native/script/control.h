// Automation levels, assistance switches, the master pause and the priority of the hand (spec v3 section 5,
// spec v2 section 50). This is the part of the host a client's interface talks to.
//
// The rules decided here, where the specification leaves room:
// - A command belongs to one domain: movement (move, stop, attackMove), attack (attack, also on own Drones),
//   programs (cast, cancel), shop (quote, commit) or comms (ping, say).
// - The level of the locked package decides which domains exist for the script at all. "base" has the shop,
//   "noMovement" everything but movement, "full" everything.
// - At "noMovement" an attack is passed on only if the target is in attack range right now: the rules core
//   makes an attacker walk up to a target that is out of range, and that would be the script moving the
//   Operative. (It cannot stop a chase that starts later; see the README, "What the core lacks".)
// - A manual movement, attack or Program command takes priority for one second in that control only.
// - A switch that is off drops the script's commands of that domain. The master pause stops the script from
//   being run at all; it sees the next window after the pause as if nothing had been missed.
#pragma once

#include <string>
#include "base/base.h"
#include "script/package.h"

namespace cl::script {

CL_ENUM(Domain, movement, attack, programs, shop, comms);
/** The domains a player can switch off one by one. Communication follows the master pause only. */
CL_ENUM(SwitchDomain, movement, attack, programs, shop);

base::Array<SwitchDomain> SWITCH_DOMAINS();

/** The domain of a command type, or null for a type this host does not know. */
base::Null<Domain> domainOf(std::string type);

bool levelAllows(AutomationLevel level, Domain domain);

/**
 * The highest script level a mode permits, from the `automation` entry of content/modes.json: "human" permits
 * no script, "base" and "noMovement" permit up to that level, anything else ("scripted", "full") permits all.
 */
base::Null<AutomationLevel> modeLevel(base::Opt<std::string> automation = base::none);

bool levelWithin(AutomationLevel level, base::Null<AutomationLevel> allowed);

/** Why a command of the script was not passed on. */
CL_ENUM(BlockReason, level, switch_, hand, paused, malformed, wouldMove, tooMany);

struct GateViewSelfCasting {
  std::string program;
};
CL_FIELDS(GateViewSelfCasting, program);

struct GateViewSelf {
  double x;
  double y;
  double attackRange;
  base::Null<base::Ref<GateViewSelfCasting>> casting;
};
CL_FIELDS(GateViewSelf, x, y, attackRange, casting);

struct FindResult {
  double x;
  double y;
  double radius;
};
CL_FIELDS(FindResult, x, y, radius);

/** What the gate needs to know about the moment: the tick, and the own Operative as the view shows it. */
struct GateView {
  double tick;
  base::Ref<GateViewSelf> self;
  /** Looks up a unit or structure by handle. */
  base::Fn<base::Opt<base::Ref<FindResult>>(double handle)> find;
  /** True if the equipped Program with this id moves or relocates the Operative (mob.* displacement/teleport). */
  base::Opt<base::Fn<bool(std::string programId)>> isMobility = base::none;
  /** True if the equipped Program with this id is a channel or has a cast wind-up that movement/attacks would abort. */
  base::Opt<base::Fn<bool(std::string programId)>> isChannelOrWindup = base::none;
};
CL_FIELDS(GateView, tick, self, find, isMobility, isChannelOrWindup);

struct ControlSnapshot {
  AutomationLevel level;
  bool paused;
  /** Which domains the level permits. */
  base::Record<bool, Domain> domains;
  base::Record<bool, SwitchDomain> switches;
  /** Per domain: the tick until which the hand has priority (exclusive); 0 if it has none. */
  base::Record<double, SwitchDomain> hand;
  base::Record<double> handPrograms;
};
CL_FIELDS(ControlSnapshot, level, paused, domains, switches, hand, handPrograms);

struct HandCommand {
  std::string type;
  base::Opt<std::string> program = base::none;
};
CL_FIELDS(HandCommand, type, program);

struct HandPriorityPendingCast {
  std::string program;
  double until;
};
CL_FIELDS(HandPriorityPendingCast, program, until);

struct HandPriorityActiveCast {
  std::string program;
  double startedAt;
  bool seenInView;
};
CL_FIELDS(HandPriorityActiveCast, program, startedAt, seenInView);

class HandPriority {
 private:
  double movement = 0;
  double attack = 0;
  double shop = 0;
  base::Opt<base::Ref<HandPriorityPendingCast>> pendingCast = base::none;
  base::Opt<base::Ref<HandPriorityActiveCast>> activeCast = base::none;
  const base::Map<std::string, double> programs;
  const double tickRate;
  const double windowTicks;

 public:
  HandPriority(double tickRate, double windowTicks);
  bool take(base::Ref<HandCommand> command, double tick);
  void advance(double tick, base::Opt<std::string> castingProgram = base::none);
  /** True while a manually started cast or channel is actively casting/channeling (or in-flight for a channel/wind-up). */
  bool hasActiveManualCast(double tick, base::Opt<std::string> castingProgram = base::none,
                           base::Opt<base::Fn<bool(std::string id)>> isChannelOrWindup = base::none);
  bool hasPriority(base::Ref<HandCommand> command, double tick, base::Opt<std::string> casting = base::none,
                   base::Opt<base::Fn<bool(std::string id)>> isChannelOrWindup = base::none);
  base::Record<double, SwitchDomain> snapshot();
  base::Record<double> programSnapshot();
};

struct GateCommand : HandCommand {
  base::Opt<base::Json> target = base::none;
};
CL_FIELDS_EXTENDS(GateCommand, HandCommand, target);

class Control {
 public:
  const AutomationLevel level;

 private:
  bool paused = false;
  base::Record<bool, SwitchDomain> switches = {
      {SwitchDomain::movement, true}, {SwitchDomain::attack, true}, {SwitchDomain::programs, true}, {SwitchDomain::shop, true}};
  const base::Ref<HandPriority> hand;

 public:
  Control(AutomationLevel level, double tickRate, double windowTicks);
  void setPaused(bool paused);
  bool isPaused();
  void setSwitch(SwitchDomain domain, bool on);
  void noteManual(base::Ref<HandCommand> command, double tick);
  void observe(base::Ref<GateView> view);
  base::Ref<ControlSnapshot> snapshot();
  /** Null if the command may pass, otherwise the reason it is held back. */
  base::Null<BlockReason> gate(base::Ref<GateCommand> command, base::Ref<GateView> view);
};

}  // namespace cl::script
