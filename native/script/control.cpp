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
#include "script/control.h"
#include "script/package.h"

namespace cl::script {

static base::Record<Domain> COMMAND_DOMAIN();
static base::Record<base::Record<bool, Domain>, AutomationLevel> LEVEL_DOMAINS();
static base::Record<double, AutomationLevel> LEVEL_RANK();

base::Array<SwitchDomain> SWITCH_DOMAINS() {
  static thread_local const base::Array<SwitchDomain> value = {SwitchDomain::movement, SwitchDomain::attack, SwitchDomain::programs,
                                                               SwitchDomain::shop};
  return value;
}

static base::Record<Domain> COMMAND_DOMAIN() {
  static thread_local const base::Record<Domain> value = {{"move", Domain::movement}, {"stop", Domain::movement}, {"attackMove", Domain::movement},
                                                          {"attack", Domain::attack}, {"cast", Domain::programs}, {"cancel", Domain::programs},
                                                          {"quote", Domain::shop},    {"commit", Domain::shop},   {"ping", Domain::comms},
                                                          {"say", Domain::comms}};
  return value;
}

static base::Record<base::Record<bool, Domain>, AutomationLevel> LEVEL_DOMAINS() {
  static thread_local const base::Record<base::Record<bool, Domain>, AutomationLevel> value = {
      {AutomationLevel::base_,
       {{Domain::movement, false}, {Domain::attack, false}, {Domain::programs, false}, {Domain::shop, true}, {Domain::comms, false}}},
      {AutomationLevel::noMovement,
       {{Domain::movement, false}, {Domain::attack, true}, {Domain::programs, true}, {Domain::shop, true}, {Domain::comms, true}}},
      {AutomationLevel::full,
       {{Domain::movement, true}, {Domain::attack, true}, {Domain::programs, true}, {Domain::shop, true}, {Domain::comms, true}}}};
  return value;
}

static base::Record<double, AutomationLevel> LEVEL_RANK() {
  static thread_local const base::Record<double, AutomationLevel> value = {
      {AutomationLevel::base_, 1}, {AutomationLevel::noMovement, 2}, {AutomationLevel::full, 3}};
  return value;
}

/** The domain of a command type, or null for a type this host does not know. */
base::Null<Domain> domainOf(std::string type) {
  return COMMAND_DOMAIN().get(type);
}

bool levelAllows(AutomationLevel level, Domain domain) {
  return LEVEL_DOMAINS()[level][domain];
}

/**
 * The highest script level a mode permits, from the `automation` entry of content/modes.json: "human" permits
 * no script, "base" and "noMovement" permit up to that level, anything else ("scripted", "full") permits all.
 */
base::Null<AutomationLevel> modeLevel(base::Opt<std::string> automation) {
  if (automation == "human") return base::none;
  if (automation == "base" || automation == "noMovement") return base::enumFrom<AutomationLevel>(*automation);
  return AutomationLevel::full;
}

bool levelWithin(AutomationLevel level, base::Null<AutomationLevel> allowed) {
  return allowed != base::none && LEVEL_RANK()[level] <= LEVEL_RANK()[*allowed];
}

HandPriority::HandPriority(double tickRate, double windowTicks) : tickRate{tickRate}, windowTicks{windowTicks} {}

bool HandPriority::take(base::Ref<HandCommand> command, double tick) {
  const double until = tick + this->tickRate;
  const auto domain = domainOf(command->type);
  if (domain == Domain::movement)
    this->movement = until;
  else if (domain == Domain::attack)
    this->attack = until;
  else if (domain == Domain::shop)
    this->shop = until;
  else if (domain == Domain::programs && command->program.has()) {
    this->programs.set(*command->program, until);
    if (command->type == "cast") {
      this->pendingCast = base::make<HandPriorityPendingCast>({.program = *command->program, .until = tick + 2 * this->windowTicks});
      this->activeCast = base::make<HandPriorityActiveCast>({.program = *command->program, .startedAt = tick, .seenInView = false});
    }
  } else
    return false;
  return true;
}

void HandPriority::advance(double tick, base::Opt<std::string> castingProgram) {
  for (const auto& [id, until] : this->programs)
    if (until <= tick) this->programs.del(id);
  if (this->pendingCast && this->pendingCast->until <= tick) this->pendingCast = base::none;
  if (this->activeCast) {
    if (castingProgram.has() && castingProgram == this->activeCast->program) {
      this->activeCast->seenInView = true;
    } else if (this->activeCast->seenInView || tick >= this->activeCast->startedAt + 2 * this->windowTicks) {
      this->activeCast = base::none;
    }
  }
}

/** True while a manually started cast or channel is actively casting/channeling (or in-flight for a channel/wind-up). */
bool HandPriority::hasActiveManualCast(double tick, base::Opt<std::string> castingProgram, base::Opt<base::Fn<bool(std::string)>> isChannelOrWindup) {
  if (!this->activeCast) return false;
  if (castingProgram.has() && castingProgram == this->activeCast->program) return true;
  if (!this->activeCast->seenInView && tick < this->activeCast->startedAt + 2 * this->windowTicks && isChannelOrWindup.has() &&
      (*isChannelOrWindup)(this->activeCast->program) == true) {
    return true;
  }
  return false;
}

bool HandPriority::hasPriority(base::Ref<HandCommand> command, double tick, base::Opt<std::string> casting,
                               base::Opt<base::Fn<bool(std::string)>> isChannelOrWindup) {
  const auto domain = domainOf(command->type);
  if (this->hasActiveManualCast(tick, casting, isChannelOrWindup)) {
    // Never let a script abort an active manual cast or channel via move, stop, attackMove, attack, or cancel.
    if (domain == Domain::movement || domain == Domain::attack || command->type == "cancel") return true;
  }
  if (domain == Domain::movement) return tick < this->movement;
  if (domain == Domain::attack) return tick < this->attack;
  if (domain == Domain::shop) return tick < this->shop;
  const auto pending = this->pendingCast && tick < this->pendingCast->until ? base::Opt<std::string>(this->pendingCast->program) : base::none;
  const auto program = command->type == "cancel" ? (casting.has() ? casting : pending) : command->program;
  return domain == Domain::programs && program.has() && tick < this->programs.get(*program).orElse(0);
}

base::Record<double, SwitchDomain> HandPriority::snapshot() {
  return {{SwitchDomain::movement, this->movement},
          {SwitchDomain::attack, this->attack},
          {SwitchDomain::programs, base::max(base::Array<double>{0}.concat(this->programs.values().toArray()))},
          {SwitchDomain::shop, this->shop}};
}

base::Record<double> HandPriority::programSnapshot() {
  base::Record<double> result;
  for (const auto& [id, until] : this->programs) result.set(id, until);
  return result;
}

Control::Control(AutomationLevel level, double tickRate, double windowTicks)
    : level(level), hand{base::create<HandPriority>(tickRate, windowTicks)} {}

void Control::setPaused(bool paused) {
  this->paused = paused;
}

bool Control::isPaused() {
  return this->paused;
}

void Control::setSwitch(SwitchDomain domain, bool on) {
  // A value that is none of the four has no text here (TypeScript prints whatever it was handed): its number stands in.
  if (!SWITCH_DOMAINS().includes(domain)) throw base::Error(base::cat("unknown assistance switch \"", static_cast<double>(domain), "\""));
  this->switches.set(domain, on);
}

void Control::noteManual(base::Ref<HandCommand> command, double tick) {
  this->hand->take(command, tick);
}

void Control::observe(base::Ref<GateView> view) {
  this->hand->advance(view->tick, view->self->casting ? base::Opt<std::string>(view->self->casting->program) : base::none);
}

base::Ref<ControlSnapshot> Control::snapshot() {
  return base::make<ControlSnapshot>({
      .level = this->level,
      .paused = this->paused,
      .domains = LEVEL_DOMAINS()[this->level].clone(),
      .switches = this->switches.clone(),
      .hand = this->hand->snapshot(),
      .handPrograms = this->hand->programSnapshot(),
  });
}

/** Null if the command may pass, otherwise the reason it is held back. */
base::Null<BlockReason> Control::gate(base::Ref<GateCommand> command, base::Ref<GateView> view) {
  const auto domain = domainOf(command->type);
  if (domain == base::none) return BlockReason::malformed;
  if (this->paused) return BlockReason::paused;
  if (!LEVEL_DOMAINS()[this->level][*domain]) return BlockReason::level;
  if (domain != Domain::comms) {
    if (!this->switches[*base::enumFrom<SwitchDomain>(base::str(*domain))]) return BlockReason::switch_;
    if (this->hand->hasPriority(command, view->tick, view->self->casting ? base::Opt<std::string>(view->self->casting->program) : base::none,
                                view->isChannelOrWindup))
      return BlockReason::hand;
  }
  const bool moveHeldByHand =
      this->hand->hasPriority(base::make<HandCommand>({.type = "move"}), view->tick,
                              view->self->casting ? base::Opt<std::string>(view->self->casting->program) : base::none, view->isChannelOrWindup);
  if (command->type == "cast" && command->program.has() && view->isMobility.has() && (*view->isMobility)(*command->program) == true) {
    if (this->level == AutomationLevel::noMovement) return BlockReason::wouldMove;
    if (moveHeldByHand) return BlockReason::hand;
  }
  if (command->type == "attack" && (this->level == AutomationLevel::noMovement || moveHeldByHand)) {
    const auto target = command->target.has() && command->target->isNumber() ? view->find(command->target->asNumber()) : base::none;
    if (!target) return this->level == AutomationLevel::noMovement ? BlockReason::wouldMove : BlockReason::hand;
    const double dx = target->x - view->self->x;
    const double dy = target->y - view->self->y;
    if (base::sqrt(dx * dx + dy * dy) - target->radius > view->self->attackRange) {
      return this->level == AutomationLevel::noMovement ? BlockReason::wouldMove : BlockReason::hand;
    }
  }
  return base::none;
}

}  // namespace cl::script
