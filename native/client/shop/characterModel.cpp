#include "client/shop/characterModel.h"

#include "client/programs/model.h"
#include "sim/shop/index.h"

namespace cl::client {

static double stepOrder(base::Ref<sim::CatalogueStep> s);
static base::Ref<Offer> toOffer(base::Ref<sim::CatalogueStep> step);
static base::Ref<SpellOffer> toSpellOffer(base::Ref<sim::CatalogueStep> step, base::Ref<sim::Standing> standing);
static base::Ref<SlotPlan> buildSlot(base::Ref<sim::BuildRequest> draft, base::Ref<sim::Preview> preview, base::Ref<sim::Standing> standing,
                                     base::Null<std::string> id, base::Null<base::Ref<sim::ProgramDef>> spell);

static double stepOrder(base::Ref<sim::CatalogueStep> s) {
  if (s->kind == sim::StepKind::programRemove) return 7;
  if (s->kind == sim::StepKind::blockRemove) return 6;
  if (s->kind == sim::StepKind::conditionWrap) return 5;
  if (s->kind == sim::StepKind::sourceAdd) return 4;
  if (s->kind == sim::StepKind::shape || s->kind == sim::StepKind::activation || s->kind == sim::StepKind::hitRule) return 4;
  if (s->direction == sim::StepDirection::down) return 3;
  if (s->kind == sim::StepKind::blockAdd) return 2;
  if (s->kind == sim::StepKind::scaling) return 1;
  return 0;
}

static base::Ref<Offer> toOffer(base::Ref<sim::CatalogueStep> step) {
  return base::make<Offer>({
      .id = step->id,
      .name = step->label,
      .before = step->before,
      .after = step->after,
      .resolvedBefore = step->resolvedBefore,
      .resolvedAfter = step->resolvedAfter,
      .price = step->cost,
      .refund = step->refund,
      .direction = step->direction,
      .kind = step->kind,
      .sellRestricted = base::truthy(step->lockedSeconds.orElse(0)),
      .build = step->build,
  });
}

static base::Ref<SpellOffer> toSpellOffer(base::Ref<sim::CatalogueStep> step, base::Ref<sim::Standing> standing) {
  return base::make<SpellOffer>({*toOffer(step),
                                 step->scaleStat.has() && *step->scaleStat != sim::ScaleKey::perStack &&
                                     *step->scaleStat != sim::ScaleKey::perMetre &&
                                     sim::readStandingStat(standing, *base::enumFrom<sim::BodyScaleKey>(base::str(*step->scaleStat))) == 0,
                                 step->scaleStat, step->scalesParam, step->block, step->path, step->field});
}

static base::Ref<SlotPlan> buildSlot(base::Ref<sim::BuildRequest> draft, base::Ref<sim::Preview> preview, base::Ref<sim::Standing> standing,
                                     base::Null<std::string> id, base::Null<base::Ref<sim::ProgramDef>> spell) {
  if (!spell) {
    return base::make<SlotPlan>({base::none, base::none, base::none, "", "", [] { return 0; },
                                 [values = base::Array<base::Ref<sim::ProgramValueView>>{}] { return values; },
                                 [offers = base::Array<base::Ref<SpellOffer>>{}] { return offers; }, [] { return base::none; }});
  }
  const auto compiled = preview->validate(base::toJson(*spell))->program;
  const auto entry = sim::DEFAULT_CATALOGUE()->programs.find(
      [&](base::Ref<sim::CatalogueProgramEntry> p) { return p->id == base::RegExp(R"(-\d+$)").replace(spell->id, ""); });
  const auto mainBlock = primaryProgramBlock(compiled);
  const auto copy = entry ? base::make<CopyInfo>({.summary = entry->description.orElse(""), .counterplay = entry->counterplay.orElse("")})
                          : describeBlock(mainBlock.orElse(""));
  // Ask the catalogue which steps it locks once per revision. The view supplies the live duration.
  const auto lockProbe = base::make<sim::CatalogueOptions>({.sellLockSeconds = base::Record<double>{{spell->id, 1}}});
  const base::Cell<base::Opt<base::Array<base::Ref<SpellOffer>>>> offers;
  const base::Cell<base::Opt<base::Null<base::Ref<sim::ProgramCatalogue>>>> cached;
  const auto load = [=] {
    if (!cached.get().has()) cached.set(preview->programCatalogue(draft, spell->id, base::none, lockProbe));
    return *cached.get();
  };
  return base::make<SlotPlan>(
      {.id = id,
       .spell = spell,
       .mainBlock = mainBlock,
       .summary = copy->summary,
       .counterplay = copy->counterplay,
       .programPrice =
           [=] {
             const auto catalogue = load();
             return catalogue ? catalogue->price : 0;
           },
       .values =
           [=] {
             const auto catalogue = load();
             return catalogue ? catalogue->values : base::Array<base::Ref<sim::ProgramValueView>>{};
           },
       .offers =
           [=] {
             if (!offers.get().has()) {
               const auto catalogue = load();
               offers.set((catalogue ? catalogue->steps : base::Array<base::Ref<sim::CatalogueStep>>{})
                              .slice()
                              .sort([&](base::Ref<sim::CatalogueStep> a, base::Ref<sim::CatalogueStep> b) { return stepOrder(a) - stepOrder(b); })
                              .map([&](base::Ref<sim::CatalogueStep> step) { return toSpellOffer(step, standing); }));
             }
             return *offers.get();
           },
       .remove =
           [=] {
             const auto catalogue = load();
             const auto rem = catalogue ? catalogue->remove : base::none;
             return rem.has() ? base::Null<base::Ref<SpellOffer>>(toSpellOffer(*rem, standing)) : base::none;
           }});
}

/** Price the whole build once per revision. Income ticks only change which offers can be used. */
base::Ref<CharacterPlan> characterPlan(base::Ref<sim::BalanceData> balance, base::Ref<sim::BuildRequest> draft, base::Ref<sim::Preview> preview,
                                       base::Array<base::Null<std::string>> ids) {
  const auto programs = draft->programs.orElse({});
  const auto standing = preview->standing(draft->augments);
  const auto innate = innateUplinkDef(balance);
  const auto stats = preview->statEntries(draft).map([&](base::Ref<sim::StatEntry> s) {
    const auto unitSuffix = !s->unit.empty() ? base::cat(" ", s->unit) : "";
    return base::make<StatPlan>({.id = s->id,
                                 .label = s->label,
                                 .unit = s->unit,
                                 .group = base::str(s->group),
                                 .level = s->level,
                                 .maxLevel = s->maxLevel,
                                 .value = s->value,
                                 .perLevel = s->perLevel,
                                 .next = s->up ? base::Null<base::Ref<Offer>>(toOffer(*s->up)) : base::none,
                                 .prev = s->down ? base::Null<base::Ref<Offer>>(toOffer(*s->down)) : base::none,
                                 .detail = base::cat(s->label, " (+", s->perLevel, unitSuffix, "/lv · no level cap)"),
                                 .summary = s->description.orElse(""),
                                 .counterplay = s->counterplay.orElse(""),
                                 .rowHint = s->tradeOff});
  });

  const auto chassisAug = balance->augments.get("chassis");
  const auto chassis = stats.find([&](base::Ref<StatPlan> s) { return s->id == "chassis"; });
  const double chassisLevel = chassis ? chassis->level : 0;
  const double chassisBonusHp = chassisLevel * (chassisAug ? chassisAug->integrityPerLevel.orElse(40) : 40);

  // A starter the build holds already buys a further copy: its offer says so, so that it is never taken for an upgrade.
  const auto held = base::Set<std::string>::from(
      draft->programs.orElse({}).map([&](base::Ref<sim::ProgramDef> p) { return base::RegExp(R"(-\d+$)").replace(p->id, ""); }));
  const auto allAdditions = preview->additionSteps(draft).flatMap([&](base::Ref<sim::CatalogueStep> step) -> base::Array<base::Ref<StarterOffer>> {
    if (!step->program) return {};
    const auto compiled = preview->validate(base::toJson(*step->program))->program;
    const auto addition = toOffer(step);
    if (held.has(step->targetId)) addition->name = base::cat(step->label, " (a second copy)");
    addition->id = step->targetId;
    addition->before = "";
    addition->after = step->entrySummary.orElse(step->after);
    return {base::make<StarterOffer>({*addition, *step->program,
                                      *base::enumFrom<StarterOfferEntryKind>(base::str(step->entryKind.orElse(sim::CatalogueStepEntryKind::active))),
                                      step->entryFamily.has() ? *base::enumFrom<ShopFamily>(base::str(*step->entryFamily)) : ShopFamily::other,
                                      step->entryDescription.orElse(""), step->entryCounterplay.orElse(""), primaryProgramBlock(compiled),
                                      compiled ? starterFacts(*compiled, standing) : base::Array<base::Ref<StarterFactsResult>>{}})};
  });
  const auto starters = allAdditions.filter([&](base::Ref<StarterOffer> o) { return o->entryKind == StarterOfferEntryKind::active; })
                            .sort([&](base::Ref<StarterOffer> a, base::Ref<StarterOffer> b) { return a->price - b->price; });
  const auto passiveOffers = allAdditions.filter([&](base::Ref<StarterOffer> o) { return o->entryKind == StarterOfferEntryKind::passive; })
                                 .sort([&](base::Ref<StarterOffer> a, base::Ref<StarterOffer> b) { return a->price - b->price; });

  const auto slotted = base::Set<std::string>::from(
      ids.filter([&](base::Null<std::string> id) { return id.has(); }).map([&](base::Null<std::string> id) { return *id; }));
  const auto slots = ids.map([&](base::Null<std::string> id) {
    return buildSlot(draft, preview, standing, id, programs.find([&](base::Ref<sim::ProgramDef> p) { return id == p->id; }));
  });
  const auto passives = programs.filter([&](base::Ref<sim::ProgramDef> p) { return !slotted.has(p->id); }).map([&](base::Ref<sim::ProgramDef> p) {
    return buildSlot(draft, preview, standing, p->id, p);
  });
  return base::make<CharacterPlan>(
      {.stats = stats,
       .slots = slots,
       .passives = passives,
       .starters = starters,
       .passiveOffers = passiveOffers,
       .innate = innate.has() ? base::Null<base::Ref<sim::ProgramDef>>(base::castJson<base::Ref<sim::ProgramDef>>(*innate)) : base::none,
       .chassisBonusHp = chassisBonusHp});
}

double missingCredits(base::Ref<characterModel_detail::Wallet> wallet, double price) {
  return base::max(0, price - wallet->credits);
}

base::Null<std::string> purchaseLock(base::Ref<characterModel_detail::Wallet> wallet, double price, bool pending) {
  if (!wallet->canShop) return "Return to base";
  if (pending) return "Pending";
  return wallet->credits < price ? base::Null<std::string>(base::cat("Need ", price - wallet->credits, " CR")) : base::none;
}

bool canAffordPurchase(base::Ref<CharacterPlan> plan, base::Ref<characterModel_detail::Wallet> wallet, bool pending,
                       base::Fn<double(base::Ref<sim::BuildRequest>, double)> quoted) {
  if (!wallet->canShop || pending) return false;
  const auto affordable = [&](base::Ref<Offer> offer) {
    return offer->direction == sim::StepDirection::up && purchaseLock(wallet, quoted(offer->build, offer->price), pending) == base::none;
  };
  return plan->stats.some([&](base::Ref<StatPlan> stat) { return stat->next && affordable(*stat->next); }) ||
         (plan->slots.some([&](base::Ref<SlotPlan> slot) { return !slot->spell; }) && plan->starters.some(affordable)) ||
         plan->passiveOffers.some(affordable) || plan->slots.some([&](base::Ref<SlotPlan> slot) { return slot->offers().some(affordable); }) ||
         plan->passives.some([&](base::Ref<SlotPlan> slot) { return slot->offers().some(affordable); });
}

base::Ref<CharacterModelResult> characterModel(base::Ref<CharacterPlan> plan, base::Ref<characterModel_detail::Wallet> wallet, bool pending,
                                               base::Fn<double(base::Ref<sim::BuildRequest>, double, base::Opt<CharacterModelQuotedField>)> quoted) {
  const auto offer = [=]<class Priced, class T>(base::Ref<T> o, double lockSecs = 0) {
    const double price = quoted(o->build, o->price, base::none);
    const double missing = missingCredits(wallet, price);
    const double lockedSeconds = o->sellRestricted.orElse(false) ? lockSecs : 0;
    auto copy = *o;
    copy.price = price;
    copy.refund = base::truthy(o->refund) ? quoted(o->build, o->refund, CharacterModelQuotedField::refund) : 0;
    return base::make<Priced>({copy, missing, lockedSeconds,
                               base::truthy(lockedSeconds) ? base::Null<std::string>(base::cat("Locked for ", lockedSeconds, "s after use"))
                                                           : purchaseLock(wallet, price, pending)});
  };
  const auto starters = plan->starters.map([&](base::Ref<StarterOffer> o) { return offer.operator()<PricedStarterOffer>(o); })
                            .sort([&](base::Ref<PricedStarterOffer> a, base::Ref<PricedStarterOffer> b) { return a->price - b->price; });
  const auto passiveOffers = plan->passiveOffers.map([&](base::Ref<StarterOffer> o) { return offer.operator()<PricedStarterOffer>(o); })
                                 .sort([&](base::Ref<PricedStarterOffer> a, base::Ref<PricedStarterOffer> b) { return a->price - b->price; });
  const auto wrapSlot = [&](base::Ref<SlotPlan> s) {
    const double lockSecs = s->spell && wallet->sellLocks ? wallet->sellLocks->get(s->spell->id).orElse(0) : 0;
    return base::make<CharacterModelResultSlots>(
        {.id = s->id,
         .spell = s->spell,
         .mainBlock = s->mainBlock,
         .summary = s->summary,
         .counterplay = s->counterplay,
         .sellLockSeconds = lockSecs,
         .programPrice = [=] { return s->programPrice(); },
         .values = [=] { return s->values(); },
         .upgrades = [=] { return s->offers().map([&](base::Ref<SpellOffer> o) { return offer.operator()<PricedSpellOffer>(o, lockSecs); }); },
         .remove =
             [=] {
               return s->remove() ? base::Null<base::Ref<PricedSpellOffer>>(offer.operator()<PricedSpellOffer>(*s->remove(), lockSecs)) : base::none;
             }});
  };
  return base::make<CharacterModelResult>(
      {.credits = wallet->credits,
       .canShop = wallet->canShop,
       .pending = pending,
       .innate = plan->innate,
       .chassisBonusHp = plan->chassisBonusHp,
       .starters = starters,
       .passiveOffers = passiveOffers,
       .quickStarter = starters.find([&](base::Ref<PricedStarterOffer> starter) { return starter->id == "needle"; }),
       .stats = plan->stats.map([&](base::Ref<StatPlan> s) {
         return base::make<CharacterModelResultStats>(
             {.id = s->id,
              .label = s->label,
              .unit = s->unit,
              .group = s->group,
              .level = s->level,
              .maxLevel = s->maxLevel,
              .value = s->value,
              .perLevel = s->perLevel,
              .next = s->next ? base::Null<base::Ref<PricedOffer>>(offer.operator()<PricedOffer>(*s->next)) : base::none,
              .prev = s->prev ? base::Null<base::Ref<PricedOffer>>(offer.operator()<PricedOffer>(*s->prev)) : base::none,
              .detail = s->detail,
              .summary = s->summary,
              .counterplay = s->counterplay,
              .rowHint = s->rowHint});
       }),
       .slots = plan->slots.map(wrapSlot),
       .passives = plan->passives.map(wrapSlot)});
}

}  // namespace cl::client
