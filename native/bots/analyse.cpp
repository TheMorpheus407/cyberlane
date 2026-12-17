// Reads a Program definition the way a player reads it before using it: what a cast must name, how far and in
// what shape it reaches, and what it does (damage, control, protection, movement). The generic tactic
// (tactic.ts) decides from this alone, so that a bot can play any legal build, not only hand-written ones.
//
// The input is the compiled form of a public definition (`Preview.validate`): the same data every client has.
#include "bots/analyse.h"

#include "sim/programs/scaling.h"
#include "sim/programs/types.h"

namespace cl::bots {

static double readOwnerStat(base::Ref<OwnerStats> s, sim::BodyScaleKey key);
static double amountOf(base::Json a, base::Ref<OwnerStats> s);
static base::Record<base::Json> resolvedParams(base::Ref<sim::CNode> n, base::Ref<OwnerStats> s);
static base::Record<Shape> HOSTILE_DELIVERIES();

/** Integrity of the target a percentage is read against when a bot estimates damage. */
constexpr double REF_TARGET = 800;

static double readOwnerStat(base::Ref<OwnerStats> s, sim::BodyScaleKey key) {
  const auto v = base::field<base::Opt<double>>(s, base::str(key));
  return v.has() ? *v : 0;
}

static double amountOf(base::Json a, base::Ref<OwnerStats> s) {
  if (a.isUndefined()) return 0;
  if (a.isNumber()) return a.asNumber();
  double total = a["flat"].asNumber() + a["perStack"].asNumber() * 2 + a["perMetre"].asNumber() * 8;
  for (double i = 0; i < sim::BODY_SCALE_KEYS().length(); i++) {
    const auto k = sim::BODY_SCALE_KEYS()[i];
    const auto c = a[base::str(k)];
    if (c.isNumber() && c.asNumber() > 0) total += c.asNumber() * readOwnerStat(s, k);
  }
  return total;
}

static base::Record<base::Json> resolvedParams(base::Ref<sim::CNode> n, base::Ref<OwnerStats> s) {
  if (!n->scales) return n->p;
  const auto out = n->p.clone();
  for (const auto& key : n->scales->keys()) {
    const auto ps = n->spec->params.get(key);
    if (!ps.has() || !ps->is<sim::ParamSpecNumber>()) continue;
    out.set(key, sim::evalScaledParam(n->block, key, ps->as<sim::ParamSpecNumber>(), n->p, (*n->scales)[key],
                                      [&](sim::BodyScaleKey k) { return readOwnerStat(s, k); }));
  }
  return out;
}

static base::Record<Shape> HOSTILE_DELIVERIES() {
  static thread_local const base::Record<Shape> value = {
      {"del.target_enemy", Shape::target}, {"del.line", Shape::line},     {"del.line_area", Shape::lineArea},
      {"del.cone", Shape::cone},           {"del.circle", Shape::circle}, {"del.nova", Shape::nova},
      {"del.attack", Shape::attack},       {"del.global", Shape::global}, {"wld.trap", Shape::trap},
  };
  return value;
}

namespace {

CL_ENUM(WalkSide, owner, enemy, ally);

}  // namespace

/** What one compiled Program is for, in the terms the tactic decides by. */
base::Ref<Play> analyse(base::Ref<sim::CompiledProgram> prog, base::Ref<OwnerStats> stats) {
  const auto aim = prog->aims[0];
  const auto root = prog->nodes[0];
  double castRange = aim->range;
  if (aim->rangeNodes && aim->rangeNodes->length() > 0) {
    double minRange = base::Infinity;
    for (const auto& idx : *aim->rangeNodes) {
      const auto rn = prog->nodes[idx];
      const auto rp = resolvedParams(rn, stats);
      const auto range = rp.get("range").orElse(base::Json{});
      if (range.isNumber() && range.asNumber() < minRange) minRange = range.asNumber();
    }
    if (minRange < base::Infinity) castRange = minRange;
  }
  const auto p = base::make<Play>({
      .id = prog->id,
      .kind = *base::enumFrom<PlayKind>(base::str(prog->kind)),
      .aim = *base::enumFrom<PlayAim>(base::str(aim->kind)),
      .castRange = castRange,
      .castClasses = aim->classes.slice(),
      .groundMobility = aim->groundMobility,
      .windup = prog->castSeconds,
      .channel = prog->kind == sim::ProgramKind::channel ? root->p["seconds"].asNumber() : 0,
      .bandwidth = prog->cost->bandwidth,
      .energy = prog->cost->energy,
      .integrity = prog->cost->integrity,
      .credits = prog->cost->credits,
      .maxCharges = prog->maxCharges,
      .shape = Shape::none,
      .reach = 0,
      .radius = 0,
      .width = 0,
      .speed = 0,
      .delay = 0,
      .affects = base::Array<std::string>{},
      .multi = false,
      .damage = 0,
      .stun = 0,
      .root = 0,
      .slow = 0,
      .push = 0,
      .pull = 0,
      .rider = false,
      .needsLow = 0,
      .heal = 0,
      .shield = 0,
      .attackBuff = false,
      .statBuff = false,
      .haste = false,
      .ally = false,
      .move = PlayMove::none,
      .moveDistance = 0,
      .blink = false,
      .teleport = false,
      .neutralControl = false,
      .hostile = false,
  });
  // `mul`: how often the node runs per use on one unit. `side`: who the effects below land on.
  base::Fn<void(double, double, WalkSide, double)> walk;
  walk = [&](double idx, double mul, WalkSide side, double low) {
    const auto n = prog->nodes[idx];
    const auto q = resolvedParams(n, stats);
    const auto kids = [&](std::string slot, double m, base::Opt<WalkSide> sArg = base::none, base::Opt<double> lArg = base::none) {
      const auto s = sArg.orElse(side);
      const double l = lArg.orElse(low);
      for (const auto& k : n->kids.get(slot).orElse(base::Array<double>{})) walk(k, m, s, l);
    };
    const auto shape = HOSTILE_DELIVERIES().get(n->block);
    if (shape.has()) {
      const auto hostileSide = q.get("side").orElse(base::Json{}) != "ally";
      if (hostileSide && p->shape == Shape::none && (n->atCast || n->block == "del.nova" || n->block == "del.attack")) {
        p->shape = *shape;
        p->affects = base::castJson<base::Array<std::string>>(q["affects"]).slice();
        if (shape == Shape::target)
          p->reach = q["range"].asNumber();
        else if (shape == Shape::line) {
          p->reach = q["range"].asNumber();
          p->width = q["width"].asNumber();
          p->speed = q["speed"].asNumber();
          const auto hit = n->kids.has("hit") && n->kids["hit"].length() > 0 ? prog->nodes[n->kids["hit"][0]]->block : "hit.first";
          if (hit != "hit.first") p->multi = true;
        } else if (shape == Shape::lineArea) {
          p->reach = q["range"].asNumber();
          p->width = q["width"].asNumber();
          p->multi = true;
        } else if (shape == Shape::cone) {
          p->reach = q["range"].asNumber();
          p->width = (q["range"].asNumber() * q["angle"].asNumber()) / 90;
          p->multi = true;
        } else if (shape == Shape::circle) {
          p->reach = q["range"].asNumber() + q["radius"].asNumber();
          p->radius = q["radius"].asNumber();
          p->delay = q["delay"].asNumber();
          p->multi = true;
        } else if (shape == Shape::nova) {
          p->reach = q["radius"].asNumber();
          p->radius = q["radius"].asNumber();
          p->multi = true;
        } else if (shape == Shape::trap) {
          p->reach = q["range"].asNumber();
          p->radius = q["radius"].asNumber();
        } else if (shape == Shape::global) {
          p->reach = 1000;
          p->multi = true;
        }
      }
      const auto s = hostileSide ? WalkSide::enemy : WalkSide::ally;
      if (n->block == "del.attack")
        kids("onHit", mul * q["count"].asNumber(), s);
      else if (n->block == "del.line") {
        kids("onHit", mul, s);
        kids("onEnd", mul * 0.5, s);
      } else if (n->block == "del.circle") {
        kids("effects", mul, s);
        kids("atPoint", mul, s);
      } else if (n->block == "wld.trap")
        kids("onTrigger", mul * 0.3, s);
      else
        kids("effects", mul, s);
      if (n->block == "del.attack") p->attackBuff = true;
      return;
    }
    if (n->block == "act.active") {
      kids("do", mul);
    } else if (n->block == "act.channel") {
      kids("onStart", mul);
      kids("onTick", mul * base::max(1, base::floor(q["seconds"].asNumber() / q["interval"].asNumber())));
      kids("onComplete", mul);
    } else if (n->block == "act.toggle") {
      kids("while", mul);
    } else if (n->block == "act.passive") {
      kids("standing", mul);
    } else if (n->block == "del.self") {
      // Hostile effects in here are drawbacks the owner accepts; they are no reason to cast.
      for (const auto& k : n->kids.get("effects").orElse(base::Array<double>{}))
        if (!prog->nodes[k]->spec->hostile.orElse(false)) walk(k, mul, WalkSide::owner, low);
    } else if (n->block == "del.target_ally") {
      p->ally = true;
      kids("effects", mul, WalkSide::ally);
    } else if (n->block == "del.delay") {
      kids("then", mul * q["repeat"].asNumber());
    } else if (n->block == "wld.zone") {
      const auto hostileSide = q.get("side").orElse(base::Json{}) != "ally";
      if (hostileSide && p->shape == Shape::none) {
        p->shape = Shape::nova;
        p->reach = q["radius"].asNumber();
        p->radius = q["radius"].asNumber();
        p->affects = base::castJson<base::Array<std::string>>(q["affects"]).slice();
      }
      if (hostileSide) p->multi = true;
      // A unit that walks out takes the first pulses only.
      const auto pulses = base::max(1, base::min(3, base::floor(q["seconds"].asNumber() / q["interval"].asNumber())));
      kids("effects", mul * pulses, hostileSide ? WalkSide::enemy : WalkSide::ally);
    } else if (n->block == "cnd.hp") {
      const auto below =
          q.get("who").orElse(base::Json{}) == "target" && !q.get("below").orElse(base::Json{}).isUndefined() ? q["below"].asNumber() : low;
      kids("then", mul, side, below);
      kids("else", mul * 0.3, side, low);
    } else if (n->block == "cnd.time_in_state" || n->block == "cnd.target_status" || n->block == "cnd.facing" || n->block == "cnd.isolation" ||
               n->block == "cnd.line_of_sight" || n->block == "cnd.distance" || n->block == "cnd.terrain") {
      kids("then", mul * 0.5);
      kids("else", mul * 0.5);
    } else if (n->block == "del.split" || n->block == "del.chain") {
      p->multi = true;
      kids("effects", mul, WalkSide::enemy);
    } else if (n->block == "stk.stack") {
      kids("onAdd", mul);
      kids("onThreshold", mul / base::max(1, q.get("threshold").orElse(1).asNumber()));
      kids("onConsume", mul);
      if (side == WalkSide::enemy) p->rider = true;
    } else if (n->block == "dmg.direct") {
      const auto d = (amountOf(q.get("amount").orElse(base::Json{}), stats) +
                      (q.get("pctOf").orElse(base::Json{}) == "none"
                           ? 0
                           : q["pct"].asNumber() * REF_TARGET * (q.get("pctOf").orElse(base::Json{}) == "max" ? 1 : 0.5))) *
                     mul;
      if (side == WalkSide::enemy) {
        p->damage += d;
        if (low > 0 && d > 0) p->needsLow = base::max(p->needsLow, low);
      }
    } else if (n->block == "dmg.dot") {
      if (side == WalkSide::enemy)
        p->damage += (amountOf(q.get("amount").orElse(base::Json{}), stats) +
                      (q.get("pctOf").orElse(base::Json{}) == "none" ? 0 : q["pct"].asNumber() * REF_TARGET * 0.6)) *
                     base::min(q["seconds"].asNumber(), 4) * base::min(mul, 1.5);
    } else if (n->block == "dmg.execute") {
      if (side == WalkSide::enemy) {
        p->needsLow = base::max(p->needsLow, q["threshold"].asNumber());
        p->damage += q["threshold"].asNumber() * REF_TARGET * mul;
      }
    } else if (n->block == "dmg.echo") {
      if (side == WalkSide::enemy) {
        p->damage += (q["flat"].asNumber() + q["pct"].asNumber() * 180) * mul;
        p->rider = true;
      }
    } else if (n->block == "cc.stun" || n->block == "cc.airborne" || n->block == "cc.taunt" || n->block == "cc.fear" || n->block == "cc.charm" ||
               n->block == "cc.sleep" || n->block == "cc.suppress" || n->block == "cc.polymorph" || n->block == "cc.banish" ||
               n->block == "cc.forced_attack") {
      if (side == WalkSide::enemy) p->stun = base::max(p->stun, q["seconds"].asNumber());
    } else if (n->block == "cc.time_stop") {
      if (p->shape == Shape::none) {
        p->shape = Shape::circle;
        p->reach = q["range"].asNumber() + q["radius"].asNumber();
        p->radius = q["radius"].asNumber();
        p->affects = base::Array<std::string>{"operative"};
        p->multi = true;
      }
      p->stun = base::max(p->stun, q["seconds"].asNumber());
    } else if (n->block == "cc.root") {
      if (side == WalkSide::enemy) p->root = base::max(p->root, q["seconds"].asNumber());
    } else if (n->block == "cc.slow") {
      if (side == WalkSide::enemy) p->slow = base::max(p->slow, q["pct"].asNumber() * q["seconds"].asNumber());
    } else if (n->block == "cc.knockback") {
      if (side == WalkSide::enemy) p->push = base::max(p->push, q["distance"].asNumber());
    } else if (n->block == "cc.pull") {
      if (side == WalkSide::enemy) p->pull = base::max(p->pull, q["distance"].asNumber());
    } else if (n->block == "mob.swap") {
      if (side == WalkSide::enemy) p->pull = base::max(p->pull, 4);
    } else if (n->block == "st.debuff" || n->block == "st.vulnerable" || n->block == "cc.silence" || n->block == "cc.blind" ||
               n->block == "cc.disarm" || n->block == "cc.ground" || n->block == "cc.break" || n->block == "cc.tether" ||
               n->block == "st.heal_reduction" || n->block == "st.steal" || n->block == "vis.reveal" || n->block == "frm.copy") {
      if (side == WalkSide::enemy) p->rider = true;
    } else if (n->block == "msc.neutral_interaction") {
      p->neutralControl = true;
      if (side == WalkSide::enemy) p->rider = true;
    } else if (n->block == "def.heal") {
      p->heal += amountOf(q.get("amount").orElse(base::Json{}), stats) * mul;
    } else if (n->block == "def.shield") {
      p->shield += amountOf(q.get("amount").orElse(base::Json{}), stats) * mul;
    } else if (n->block == "def.damage_reduction" || n->block == "def.invulnerable" || n->block == "def.stasis" || n->block == "def.untargetable" ||
               n->block == "def.health_floor" || n->block == "def.spell_shield" || n->block == "def.cleanse" || n->block == "def.evasion" ||
               n->block == "def.projectile_block" || n->block == "def.revive" || n->block == "def.rewind") {
      if (side != WalkSide::enemy) p->shield += 150 * mul;
    } else if (n->block == "def.lifesteal") {
      p->attackBuff = true;
    } else if (n->block == "st.buff") {
      if (q.get("stat").orElse(base::Json{}) == "weaponPower" || q.get("stat").orElse(base::Json{}) == "fireRate")
        p->attackBuff = true;
      else
        p->statBuff = true;
    } else if (n->block == "frm.stance") {
      if (q.get("gainStat").orElse(base::Json{}) == "weaponPower" || q.get("gainStat").orElse(base::Json{}) == "fireRate")
        p->attackBuff = true;
      else
        p->statBuff = true;
    } else if (n->block == "st.boost" || n->block == "cd.reduce" || n->block == "cd.reset" || n->block == "vis.true_sight" ||
               n->block == "vis.disguise" || n->block == "vis.remote_view" || n->block == "wld.sensor" || n->block == "wld.pet" ||
               n->block == "wld.clone" || n->block == "wld.decoy" || n->block == "wld.smoke" || n->block == "wld.pickup" || n->block == "ter.brush" ||
               n->block == "mob.portal") {
      p->statBuff = true;
    } else if (n->block == "wld.turret") {
      if (p->shape == Shape::none) {
        p->shape = Shape::circle;
        p->reach = q["range"].asNumber() + q["attackRange"].asNumber();
        p->radius = q["attackRange"].asNumber();
        p->affects = base::Array<std::string>{"operative", "drone"};
        p->multi = true;
      }
      p->damage += amountOf(q.get("amount").orElse(base::Json{}), stats) * 3 * mul;
    } else if (n->block == "wld.wall" || n->block == "wld.enclosure") {
      if (q.get("stopsMove").orElse(base::Json{}) == "none") {
        // Stops projectiles only: a screen to retreat behind, used like a shield (cast towards the own base).
        if (side != WalkSide::enemy) p->shield += 150 * mul;
        return;
      }
      if (p->shape == Shape::none) {
        p->shape = Shape::circle;
        const auto rad = n->block == "wld.enclosure" ? q["radius"].asNumber() : q["width"].asNumber() * 0.5;
        p->reach = q["range"].asNumber() + rad;
        p->radius = rad;
        p->affects = base::Array<std::string>{"operative"};
        p->multi = true;
      }
      p->root = base::max(p->root, 1);
      p->rider = true;
    } else if (n->block == "mob.haste" || n->block == "vis.stealth" || n->block == "vis.camouflage" || n->block == "mob.terrain_pass") {
      p->haste = true;
    } else if (n->block == "mob.dash") {
      p->move = *base::enumFrom<PlayMove>(q["toward"].asString());
      p->moveDistance = q["distance"].asNumber();
    } else if (n->block == "mob.leap") {
      p->move = PlayMove::aim;
      p->moveDistance = q["distance"].asNumber();
    } else if (n->block == "mob.grapple") {
      p->move = PlayMove::aim;
      p->moveDistance = q["range"].asNumber();
      kids("onHit", mul, WalkSide::enemy);
    } else if (n->block == "mob.blink") {
      p->move = PlayMove::aim;
      p->moveDistance = q["distance"].asNumber();
      p->blink = true;
    } else if (n->block == "mob.return") {
      p->move = PlayMove::aim;
      p->moveDistance = 6;
      p->blink = true;
    } else if (n->block == "mob.teleport") {
      p->teleport = true;
    }
  };
  walk(0, 1, *base::enumFrom<WalkSide>("owner"), 0);
  p->hostile = p->damage > 0 || p->stun > 0 || p->root > 0 || p->slow > 0 || p->push > 0 || p->pull > 0 || p->rider;
  return p;
}

}  // namespace cl::bots
