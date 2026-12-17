#include "client/shop/characterModel.h"
#include "base/test.h"
#include "client/shop/purchase.h"
#include "client/shop/starters.h"
#include "sim/pricing/preview.h"
#include "sim/systems/commands.h"
#include "tests/sim/helpers.h"

namespace cl::client {

static base::Ref<sim::MatchContext> ctx() {
  static thread_local const auto value = sim::scene(base::make<sim::SceneOptions>({.uplink = true}))->ctx;
  return value;
}

static base::Ref<sim::Preview> preview() {
  static thread_local const auto value = sim::createPreview(ctx()->balance, ctx()->pricingData, ctx()->windowTicks, ctx()->teamSize);
  return value;
}

static base::Ref<sim::BuildRequest> draft() {
  static thread_local const auto value =
      base::make<sim::BuildRequest>({.augments = {{"weapon", 1}}, .programs = base::Array<base::Ref<sim::ProgramDef>>{STARTERS()[0]}});
  return value;
}

static base::Ref<CharacterPlan> plan() {
  static thread_local const auto value = characterPlan(ctx()->balance, draft(), preview(), {base::none, STARTERS()[0]->id, base::none});
  return value;
}

CL_TEST("starter and passive offers use whole-build deltas and all 23 stats expose up and down steps") {
  const auto price = [](auto o) {
    return o->price;
  };
  const double credits = base::max(plan()->starters.concat(plan()->passiveOffers).map(price).concat(plan()->slots[1]->offers().map(price)));
  const auto m = characterModel(plan(), base::make<characterModel_detail::Wallet>({.canShop = true, .credits = credits}), false);
  test::equal(m->innate->id, "uplink");
  test::equal(m->stats.length(), 23);
  test::deepEqual(m->slots.map([](base::Ref<CharacterModelResultSlots> slot) -> base::Null<std::string> {
    if (slot->spell) return slot->spell->id;
    return base::none;
  }),
                  base::Array<base::Null<std::string>>{base::none, STARTERS()[0]->id, base::none});
  const auto id = [](auto s) {
    return s->id;
  };
  test::deepEqual(m->starters.map(id).sort(), STARTERS().map(id).sort());
  test::deepEqual(m->passiveOffers.map(id).sort(), PASSIVES().map(id).sort());
  test::ok(m->slots.every([](auto slot) { return !requires { slot->buy; }; }));
  const double basePrice = preview()->price(base::toJson(draft()));
  const auto checkOffer = [&](auto o) {
    const double nextPrice = preview()->price(base::toJson(o->build));
    test::equal(o->price, base::max(0, nextPrice - basePrice));
    test::equal(o->refund, nextPrice < basePrice ? base::floor(ctx()->balance->credits->sellRefund.orElse(0) * (basePrice - nextPrice)) : 0);
    test::ok(!(o->build->programs && o->build->programs->some([](base::Ref<sim::ProgramDef> p) { return p->id == "uplink"; })));
    test::equal(o->lock, base::none);
  };
  for (const auto& o : m->starters.concat(m->passiveOffers)) checkOffer(o);
  for (const auto& o : m->slots[1]->upgrades()) checkOffer(o);
  const auto stat = m->stats.find([](base::Ref<CharacterModelResultStats> s) { return s->id == "weapon"; });
  test::equal(stat->level, 1);
  test::equal(stat->value, ctx()->balance->operative->attack->damage + ctx()->balance->augments["weapon"]->perLevel);
  const auto next = base::make<sim::BuildRequest>(*draft());
  next->augments = {{"weapon", 2}};
  test::equal(stat->next->price, preview()->price(base::toJson(next)) - basePrice);
  test::ok(stat && stat->prev && stat->prev->refund > 0 && stat->prev->price == 0, "levelled stat exposes a sell step");
  test::equal(m->stats.find([](base::Ref<CharacterModelResultStats> s) { return s->id == "attackRange"; })->prev, base::none,
              "level 0 stat has no sell step");
}

CL_TEST("starter cards show live scaled readouts and timed recharge before purchase") {
  const auto model = characterModel(plan(), base::make<characterModel_detail::Wallet>({.canShop = true, .credits = 0}), false);
  const base::Record<base::Json> facts;
  for (const auto& offer : model->starters) {
    facts.set(offer->id,
              base::toJson(offer->facts.map([](base::Ref<StarterFactsResult> fact) { return base::Array<std::string>{fact->label, fact->value}; })));
  }
  test::deepEqual(base::JsonObject{{"needle", facts["needle"]},
                                   {"contact", facts["contact"]},
                                   {"ripple", facts["ripple"]},
                                   {"buffer", facts["buffer"]},
                                   {"stride", facts["stride"]}},
                  base::Json::parse(R"({
                    "needle": [["Damage", "20 + 40% Compute = 20"], ["Recharge", "16 s"]],
                    "contact": [["Damage", "20 + 30% Weapon power = 39.5"], ["Recharge", "15 s"]],
                    "ripple": [["Damage", "20 + 35% Compute = 20"], ["Recharge", "13 s"]],
                    "buffer": [["Shield", "20 + 30% Compute + 4% Max integrity = 44"], ["Recharge", "17 s"]],
                    "stride": [["Distance", "3 m"], ["Recharge", "18 s"]]
                  })"));
  const auto needle = model->starters.find([](base::Ref<PricedStarterOffer> offer) { return offer->id == "needle"; });
  test::ok(needle);
  const auto installed = characterPlan(ctx()->balance, needle->build, preview(), {needle->spell->id});
  test::equal(installed->slots[0]->values().find([](base::Ref<sim::ProgramValueView> v) { return v->param == "amount"; })->breakdown->text,
              "20 + 40% Compute = 20");
  test::equal(installed->slots[0]
                  ->offers()
                  .find([](base::Ref<SpellOffer> offer) { return offer->name == "Damage" && offer->direction == sim::StepDirection::up; })
                  ->before,
              "20");
  test::equal(installed->slots[0]
                  ->offers()
                  .find([](base::Ref<SpellOffer> offer) { return offer->name == "Recharge" && offer->direction == sim::StepDirection::up; })
                  ->before,
              "16 s");
}

CL_TEST("installed attack passives appear in passives list with their own steps and removal") {
  const auto split = *PASSIVES().find([](base::Ref<sim::ProgramDef> p) { return p->id == "splitfire"; });
  const auto withPassive =
      base::make<sim::BuildRequest>({.augments = {{"weapon", 1}}, .programs = base::Array<base::Ref<sim::ProgramDef>>{STARTERS()[0], split}});
  const auto p = characterPlan(ctx()->balance, withPassive, preview(), {STARTERS()[0]->id, base::none});
  test::equal(p->passives.length(), 1);
  test::equal(p->passives[0]->id, "splitfire");
  test::ok(
      p->passives[0]->offers().some([](base::Ref<SpellOffer> o) { return o->name == "Extra targets" && o->direction == sim::StepDirection::up; }));
  test::ok(p->passives[0]->offers().some([](base::Ref<SpellOffer> o) { return o->kind == sim::StepKind::programRemove && o->refund > 0; }));
}

CL_TEST("income unlocks exactly at the price, base and pending locks apply to stats, buys and upgrades") {
  const auto model = [](double credits, bool canShop, bool pending) {
    return characterModel(plan(), base::make<characterModel_detail::Wallet>({.canShop = canShop, .credits = credits}), pending);
  };
  const double cost = plan()->starters[0]->price;
  test::equal(model(cost - 1, true, false)->starters[0]->lock, "Need 1 CR");
  test::equal(model(cost, true, false)->starters[0]->lock, base::none);
  for (const auto& [m, reason] : base::Array<std::tuple<base::Ref<CharacterModelResult>, std::string>>{{model(9000, false, false), "Return to base"},
                                                                                                       {model(9000, true, true), "Pending"}}) {
    test::ok(m->starters.every([&](base::Ref<PricedStarterOffer> starter) { return starter->lock == reason; }));
    test::equal(m->stats[0]->next->lock, reason);
    test::equal(m->slots[1]->upgrades()[0]->lock, reason);
  }
  const auto capped =
      characterPlan(ctx()->balance, base::make<sim::BuildRequest>({.augments = {{"weapon", ctx()->balance->augments["weapon"]->maxLevel}}}),
                    preview(), {base::none});
  test::ok(capped->stats.find([](base::Ref<StatPlan> s) { return s->id == "weapon"; })->next, "levels go on beyond the reference level");
  test::ok(capped->stats.find([](base::Ref<StatPlan> s) { return s->id == "weapon"; })->prev);
}

CL_TEST("a matching revision from another buyer only confirms the actual normalized build") {
  const auto program = preview()->validate(base::toJson(STARTERS()[0]))->program;
  const base::Opt<base::Ref<sim::ProgramDef>> normalized = program ? base::Opt<base::Ref<sim::ProgramDef>>(program->def) : base::none;
  test::ok(normalized);
  test::ok(matchesPurchase(
      draft(),
      base::make<sim::BuildRequest>({.augments = {{"weapon", 1}, {"compute", 0}}, .programs = base::Array<base::Ref<sim::ProgramDef>>{*normalized}}),
      preview()));
  const auto levelled = base::make<sim::BuildRequest>(*draft());
  levelled->augments = {{"weapon", 2}};
  test::ok(!matchesPurchase(draft(), levelled, preview()));
  const auto other = base::make<sim::ProgramDef>(**normalized);
  other->name = "Other";
  const auto renamed = base::make<sim::BuildRequest>(*draft());
  renamed->programs = base::Array<base::Ref<sim::ProgramDef>>{other};
  test::ok(!matchesPurchase(draft(), renamed, preview()));
  const auto replaced = base::make<sim::BuildRequest>(*draft());
  replaced->programs = base::Array<base::Ref<sim::ProgramDef>>{STARTERS()[1]};
  test::ok(!matchesPurchase(draft(), replaced, preview()));
}

CL_TEST("the HUD shop signal follows the cheapest available up-offer at its quoted price") {
  const auto quoted = [](base::Ref<sim::BuildRequest>, double estimate, base::Opt<CharacterModelQuotedField> = base::none) {
    return estimate + 10;
  };
  const auto wallet = base::make<characterModel_detail::Wallet>({.canShop = true, .credits = 5000});
  const auto model = characterModel(plan(), wallet, false, quoted);
  const auto prices = model->stats
                          .flatMap([](base::Ref<CharacterModelResultStats> stat) {
                            return stat->next ? base::Array<double>{stat->next->price} : base::Array<double>{};
                          })
                          .concat(model->starters.map([](base::Ref<PricedStarterOffer> starter) { return starter->price; }))
                          .concat(model->passiveOffers.map([](base::Ref<PricedStarterOffer> passive) { return passive->price; }))
                          .concat(model->slots.flatMap([](base::Ref<CharacterModelResultSlots> slot) {
                            return slot->upgrades()
                                .filter([](base::Ref<PricedSpellOffer> u) { return u->direction == sim::StepDirection::up; })
                                .map([](base::Ref<PricedSpellOffer> upgrade) { return upgrade->price; });
                          }));
  const double minimum = base::min(prices);
  const auto below = base::make<characterModel_detail::Wallet>(*wallet);
  below->credits = minimum - 1;
  test::ok(!canAffordPurchase(plan(), below, false, quoted));
  const auto exact = base::make<characterModel_detail::Wallet>(*wallet);
  exact->credits = minimum;
  test::ok(canAffordPurchase(plan(), exact, false, quoted));
  test::ok(!canAffordPurchase(plan(), wallet, true, quoted));
  const auto away = base::make<characterModel_detail::Wallet>(*wallet);
  away->canShop = false;
  test::ok(!canAffordPurchase(plan(), away, false, quoted));
}

CL_TEST("a full build has no starter or passive offers even if a key is empty") {
  const auto balance = base::make<sim::BalanceData>(*ctx()->balance);
  balance->programs = base::make<sim::ProgramSettings>(*ctx()->balance->programs);
  balance->programs->maxProgramsPerBuild = 1;
  const auto capped = sim::createPreview(balance, ctx()->pricingData, ctx()->windowTicks, ctx()->teamSize);
  const auto m = characterModel(characterPlan(balance, draft(), capped, {(*draft()->programs)[0]->id, base::none}),
                                base::make<characterModel_detail::Wallet>({.canShop = true, .credits = 500}), false);
  test::deepEqual(m->starters, base::Array<base::Ref<PricedStarterOffer>>{});
  test::deepEqual(m->passiveOffers, base::Array<base::Ref<PricedStarterOffer>>{});
  test::equal(m->slots[1]->spell, base::none);
}

CL_TEST("the slot shortcut uses the quoted Needle offer, its unique id and its purchase lock") {
  const auto model = characterModel(plan(), base::make<characterModel_detail::Wallet>({.canShop = true, .credits = 0}), false,
                                    [](base::Ref<sim::BuildRequest>, double, base::Opt<CharacterModelQuotedField>) { return 17; });
  test::equal(model->quickStarter, base::Null<base::Ref<PricedStarterOffer>>(
                                       model->starters.find([](base::Ref<PricedStarterOffer> offer) { return offer->id == "needle"; })));
  test::equal(model->quickStarter->spell->id, "needle-2");
  test::equal(model->quickStarter->lock, "Need 17 CR");
  const auto empty = base::make<CharacterPlan>(*plan());
  empty->starters = {};
  test::equal(characterModel(empty, base::make<characterModel_detail::Wallet>({.canShop = true, .credits = 0}), false)->quickStarter, base::none);
}

}  // namespace cl::client
