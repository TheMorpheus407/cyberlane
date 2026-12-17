// Delayed damage echo (dmg.echo): marks a target for a duration, records post-mitigation Integrity damage it takes,
// and detonates for flat damage plus a share of the recorded total when the mark ends.
// Counterplay: shields, invulnerability, stasis and damage reduction deny recorded buildup during the mark;
// `def.cleanse` with scope `all` strips the mark before detonation; stasis or shields at expiry absorb the burst.
#include "sim/programs/blocks/echo.h"
#include "sim/content/data.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Ref<BlockSpec> dmgEcho() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "dmg.echo",
      .axis = "dmg",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Marks a unit, recording post-mitigation Integrity damage during the window and repeating a share plus flat damage when it ends.",
      .note = "Counterplay: shields, stasis and invulnerability prevent buildup during the mark; `def.cleanse` (scope `all`) strips the mark early; "
              "reactive defences absorb the expiry burst. Echo bursts never feed another echo mark.",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(1, 8, "Window during which damage is recorded before detonation.", 3)},
              {"pct", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                   .min = 0.1,
                                                   .max = 0.6,
                                                   .def = 0.25,
                                                   .unit = "share",
                                                   .doc = "Share of recorded Integrity damage repeated on detonation."})},
              {"flat", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                    .min = 0,
                                                    .max = 300,
                                                    .def = 20,
                                                    .unit = "damage",
                                                    .doc = "Flat detonation damage added regardless of recorded damage."})},
              {"type",
               base::make<ParamSpecEnum>(
                   {.kind = ParamSpecTag::enum_, .values = {"tech", "kinetic", "override"}, .def = "tech", .doc = "Damage type of the detonation."})},
              {"from", base::make<ParamSpecEnum>({.kind = ParamSpecTag::enum_,
                                                  .values = {"owner", "team"},
                                                  .def = "owner",
                                                  .doc = "Whose damage to the marked target is recorded: only the caster or the whole team."})},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const double d = ticksOf(rt, n->p["seconds"].asNumber());
            // One echo mark per caster per target at a time: re-marking refreshes rather than multiplying echo stacks.
            addStatus(rt, x, n, *t, StatusKind::echo,
                      base::make<StatusOptions>(
                          {.value = 0, .ticks = d, .stat = n->p["from"].asString(), .key = base::cat(x->seat, ":echo"), .interval = d, .c = c}));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = n->p["seconds"].asNumber();
            const double pct = n->p["pct"].asNumber();
            const double flat = n->p["flat"].asNumber();
            const std::string from = n->p["from"].asString();
            const double window = base::min(secs, pr->k("fightSeconds"));
            const double arr = arrives(pr, n->p["type"].asString());
            pr->echo(n, pct * pr->mul, window, arr, env);
            // Synergy with the build's own weapon output plus reference spell burst during the mark window.
            const double ownDps = pr->stats->weaponPower * pr->stats->fireRate * pr->k("echoOwnerShare") + pr->k("echoRefDps");
            const double teamExtra = from == "team" ? pr->k("echoTeamBonus") * pr->k("echoRefDps") : 0;
            const double recorded = (ownDps + teamExtra) * window;
            // Delayed burst loses a small share to reactive counterplay (cleanse/stasis/shields).
            const double raw = (flat + recorded * pct) * pr->mul * pr->k("echoDelayFactor");
            return raw * arr;
          },
      .pulse =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<Status> s, base::Ref<Entity> t) {
            const double total = (n->p["flat"].asNumber() + s->value * n->p["pct"].asNumber()) * s->mul;
            dealDamage(rt, s->exec, n, t, total, *base::enumFrom<DamageType>(n->p["type"].asString()), false, true);
          },
      .countsAsHit = true,
  });
  return value;
}

}  // namespace cl::sim
