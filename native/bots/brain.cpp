// What every default bot carries: its persona, its memory, and the helpers that turn decisions into commands.
// Everything is decided from the filtered player view and this memory; a bot never sees the world itself.
#include "bots/brain.h"

#include "sim/context.h"
#include "sim/types.h"

namespace cl::bots {

static base::Array<base::Array<std::string>> PLANS();

static base::Array<base::Array<std::string>> PLANS() {
  static thread_local const base::Array<base::Array<std::string>> value = {
      {"weapon", "integrity", "weapon", "fireRate", "plating"},
      {"weapon", "weapon", "fireRate", "integrity", "plating"},
      {"integrity", "weapon", "plating", "weapon", "fireRate", "mobility"},
  };
  return value;
}

/**
 * Id of the Uplink every Operative holds without buying it (content/balance.json, `innateUplink`), or null if
 * that switch is off: then a bot goes home by Uplink only if its build buys one.
 */
base::Null<std::string> innateUplink(base::Ref<BotInit> init) {
  const auto data = init->balance->innateUplink;
  if (!data || !data->enabled) return base::none;
  const base::Json id = data->definition.isObject() || data->definition.isNullish() ? data->definition["id"] : base::Json{};
  return id.isString() ? base::Null<std::string>(id.asString()) : base::none;
}

base::Ref<Brain> createBrain(base::Ref<BotInit> init, bool deny, base::Array<Step> opening,
                             base::Opt<base::Array<base::Array<std::string>>> plansArg) {
  const auto plans = plansArg.has() ? *plansArg : PLANS();
  // The bot's own random stream: match seed and seat. It only shapes the persona; play itself is deterministic.
  const auto prng = sim::createPrng(base::ushr(init->seed * 7919 + init->seat * 104729 + 17, 0));
  const auto base_ = init->map->bases.find([&](base::Ref<sim::MapBase> b) { return b->team == init->team; });
  if (!base_) throw base::Error(base::cat("map has no base for team ", base::str(init->team)));
  const auto persona = base::make<Persona>({
      .retreatAt = 0.25 + prng->next() * 0.15,
      .returnAt = 0.9,
      .standoff = 3 + prng->next() * 2,
      .aggression = 1 + prng->next() * 0.3,
      .shopAt = 1200 + prng->int_(5) * 150,
      .plan = plans.get(prng->int_(plans.length())).orElse({}),
      .deny = deny,
  });
  const base::Record<base::Ref<LaneLine>> lines = {};
  for (const auto& lane : init->map->lanes) lines.set(lane->id, laneLine(init->map, lane->id, init->team));
  const auto homeLine = lines.get(init->lane);
  const auto home = homeLine.has() ? *homeLine : laneLine(init->map, init->lane, init->team);
  return base::make<Brain>({
      .init = init,
      .persona = persona,
      .prng = prng,
      .line = home,
      .homeLane = home->id,
      .lines = lines,
      .spawn = base_->spawns.get(init->slot).orElse(base_->spawns[0]),
      .mode = BrainMode::field,
      .lastKey = "",
      .lastWindow = -100,
      // Mirrored for team B, so that both teams' bots stand on the same side of the lane as seen on the map.
      .lateral = (init->team == sim::TeamName::A ? 1 : -1) * (base::mod(init->slot, 2) == 0 ? 1 : -1) * (1 + base::shr(init->slot, 1)) * 1.2,
      .sieging = false,
      .attackerId = 0,
      .attackedTick = -1000,
      .downUntil = base::Array<double>::filled(init->teamSize * 2, 0),
      .preview = init->preview.has() ? *init->preview
                                     : sim::createPreview(init->balance, init->pricing.has() ? *init->pricing : sim::DEFAULT_PRICING(),
                                                          init->windowTicks, init->teamSize),
      // Where every Operative holds an Uplink from the start, nobody buys one: the step is taken out of the order.
      .opening = opening.filter([&](Step s) { return !(s.is<StepProgram>() && s.as<StepProgram>()->program->id == innateUplink(init)); }),
      .shop = base::make<BrainShop>({.revision = -1, .next = base::Infinity, .unbound = false, .sentWindow = -10}),
      .seen = {},
      .castTick = -100,
      .uplink = innateUplink(init),
      .zoneThreat = {},
      .dodgeAll = false,
      .objectives = base::make<ObjectiveMemory>({.retry = 0, .block = 0, .commit = 0, .gather = 0, .mech = base::none, .unreached = {}}),
      .jungle = false,
  });
}

// ---- commands ---------------------------------------------------------------------------------------------------

std::string moveKey(double x, double y) {
  return base::cat("m:", base::round(x), ":", base::round(y));
}

/** Sends a command unless the same one was just sent or is visibly still in effect. Keeps the log small. */
base::Array<sim::Command> issue(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, sim::Command cmd) {
  std::string key;
  if (const auto cmdMove = cmd.tryAs<sim::CommandMove>())
    key = moveKey(cmdMove->x, cmdMove->y);
  else if (const auto cmdAttack = cmd.tryAs<sim::CommandAttack>())
    key = base::cat("a:", cmdAttack->target, ":", cmdAttack->allowOwn == true ? 1 : 0);
  else
    key = base::str(CL_GET(cmd, type));
  if (key == b->lastKey) {
    if (view->window - b->lastWindow <= 2) return {};
    const auto self = view->self;
    if (const auto cmdAttack = cmd.tryAs<sim::CommandAttack>();
        cmdAttack && self->order == sim::SelfViewOrder::attack && self->targetId == cmdAttack->target)
      return {};
    if (cmd.is<sim::CommandMove>() && self->order == sim::SelfViewOrder::move) return {};
    if (cmd.is<sim::CommandStop>() && self->order == sim::SelfViewOrder::none) return {};
  }
  b->lastKey = key;
  b->lastWindow = view->window;
  return {cmd};
}

base::Array<sim::Command> moveTo(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double x, double y) {
  if (dist(view->self->x, view->self->y, x, y) < 0.7) {
    return view->self->order == sim::SelfViewOrder::none ? base::Array<sim::Command>{} : issue(b, view, base::make<sim::CommandStop>({}));
  }
  return issue(b, view, base::make<sim::CommandMove>({.x = x, .y = y}));
}

base::Array<sim::Command> attack(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Union<sim::EntityView, sim::StructureView> target,
                                 bool allowOwn) {
  return issue(b, view,
               allowOwn ? base::make<sim::CommandAttack>({.target = CL_GET(target, id), .allowOwn = true})
                        : base::make<sim::CommandAttack>({.target = CL_GET(target, id)}));
}

// ---- memory ----------------------------------------------------------------------------------------------------

// Reads the events of the window into the bot's memory: who shot at it, and who died when.
void observe(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  const auto r = b->init->balance->respawn;
  for (const auto& ev : view->events) {
    // Whoever hurts the bot is its attacker, by basic attack or by Program. (Until the league's search, only
    // basic attacks counted, and a bot stood still under targeted Programs cast from beyond its attack range.)
    const auto evDamage = ev.tryAs<sim::ViewEventDamage>();
    const bool byOperative = evDamage && (evDamage->sourceKind == sim::SourceKind::basicAttack || evDamage->sourceKind == sim::SourceKind::program ||
                                          evDamage->sourceKind == sim::SourceKind::daemon || evDamage->sourceKind == sim::SourceKind::dot);
    if (evDamage && byOperative && evDamage->target == view->self->id && evDamage->attacker.has()) {
      b->attackerId = *evDamage->attacker;
      b->attackedTick = evDamage->tick;
    } else if (const auto evKill = ev.tryAs<sim::ViewEventKill>()) {
      // The respawn delay follows from published numbers and the time of death.
      const double minutes = base::floor(evKill->tick / (60 * b->init->tickRate));
      const double delay = base::min(r->maxSeconds, r->baseSeconds + r->perMinuteSeconds * minutes);
      b->downUntil.set(evKill->victimSeat, evKill->tick + base::round(delay * b->init->tickRate));
    }
  }
}

// Number of enemy Operatives that are alive right now, from the kill feed.
double enemiesAlive(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  double n = 0;
  for (const auto& p : view->players) {
    if (p->team != b->init->team && view->tick >= b->downUntil.get(p->seat).orElse(base::NaN)) n++;
  }
  return n;
}

}  // namespace cl::bots
