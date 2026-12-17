#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/sheetCopy.h"
#include "client/shop/starters.h"
#include "sim/content/data.h"
#include "sim/pricing/preview.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"

namespace cl::client {

struct Offer {
  std::string id;
  std::string name;
  std::string before;
  std::string after;
  base::Opt<std::string> resolvedBefore = base::none;
  base::Opt<std::string> resolvedAfter = base::none;
  double price;
  double refund;
  sim::StepDirection direction;
  sim::StepKind kind;
  base::Opt<bool> sellRestricted = base::none;
  base::Ref<sim::BuildRequest> build;
};
CL_FIELDS(Offer, id, name, before, after, resolvedBefore, resolvedAfter, price, refund, direction, kind, sellRestricted, build);

struct SpellOffer : Offer {
  base::Opt<bool> dormantScale = base::none;
  base::Opt<sim::ScaleKey> scaleStat = base::none;
  base::Opt<std::string> scalesParam = base::none;
  std::string block;
  std::string path;
  std::string field;
};
CL_FIELDS_EXTENDS(SpellOffer, Offer, dormantScale, scaleStat, scalesParam, block, path, field);

CL_ENUM(StarterOfferEntryKind, active, passive);
struct StarterOffer : Offer {
  base::Ref<sim::ProgramDef> spell;
  StarterOfferEntryKind entryKind;
  ShopFamily family;
  std::string summary;
  std::string counterplay;
  base::Null<std::string> mainBlock;
  base::Array<base::Ref<StarterFactsResult>> facts;
};
CL_FIELDS_EXTENDS(StarterOffer, Offer, spell, entryKind, family, summary, counterplay, mainBlock, facts);

struct StatPlan {
  std::string id;
  std::string label;
  std::string unit;
  std::string group;
  double level;
  double maxLevel;
  double value;
  double perLevel;
  base::Null<base::Ref<Offer>> next;
  base::Null<base::Ref<Offer>> prev;
  std::string detail;
  std::string summary;
  std::string counterplay;
  base::Null<std::string> rowHint;
};
CL_FIELDS(StatPlan, id, label, unit, group, level, maxLevel, value, perLevel, next, prev, detail, summary, counterplay, rowHint);

struct SlotPlan {
  base::Null<std::string> id;
  base::Null<base::Ref<sim::ProgramDef>> spell;
  base::Null<std::string> mainBlock;
  std::string summary;
  std::string counterplay;
  base::Fn<double()> programPrice;
  base::Fn<base::Array<base::Ref<sim::ProgramValueView>>()> values;
  base::Fn<base::Array<base::Ref<SpellOffer>>()> offers;
  base::Fn<base::Null<base::Ref<SpellOffer>>()> remove;
};
CL_FIELDS(SlotPlan, id, spell, mainBlock, summary, counterplay, programPrice, values, offers, remove);

struct CharacterPlan {
  base::Array<base::Ref<StatPlan>> stats;
  base::Array<base::Ref<SlotPlan>> slots;
  base::Array<base::Ref<SlotPlan>> passives;
  base::Array<base::Ref<StarterOffer>> starters;
  base::Array<base::Ref<StarterOffer>> passiveOffers;
  base::Null<base::Ref<sim::ProgramDef>> innate;
  double chassisBonusHp;
};
CL_FIELDS(CharacterPlan, stats, slots, passives, starters, passiveOffers, innate, chassisBonusHp);

/** Price the whole build once per revision. Income ticks only change which offers can be used. */
base::Ref<CharacterPlan> characterPlan(base::Ref<sim::BalanceData> balance, base::Ref<sim::BuildRequest> draft, base::Ref<sim::Preview> preview,
                                       base::Array<base::Null<std::string>> ids);

namespace characterModel_detail {
struct Wallet {
  bool canShop;
  double credits;
  /** Remaining post-use sell lock seconds (> 0) per equipped Program id. */
  base::Opt<base::Record<double>> sellLocks = base::none;
};
CL_FIELDS(Wallet, canShop, credits, sellLocks);

}  // namespace characterModel_detail

double missingCredits(base::Ref<characterModel_detail::Wallet> wallet, double price);
base::Null<std::string> purchaseLock(base::Ref<characterModel_detail::Wallet> wallet, double price, bool pending);
bool canAffordPurchase(base::Ref<CharacterPlan> plan, base::Ref<characterModel_detail::Wallet> wallet, bool pending,
                       base::Fn<double(base::Ref<sim::BuildRequest> build, double estimate)> quoted);

struct PricedOffer : Offer {
  double missing;
  double lockedSeconds;
  base::Null<std::string> lock;
};
CL_FIELDS_EXTENDS(PricedOffer, Offer, missing, lockedSeconds, lock);

struct PricedSpellOffer : SpellOffer {
  double missing;
  double lockedSeconds;
  base::Null<std::string> lock;
};
CL_FIELDS_EXTENDS(PricedSpellOffer, SpellOffer, missing, lockedSeconds, lock);

struct PricedStarterOffer : StarterOffer {
  double missing;
  double lockedSeconds;
  base::Null<std::string> lock;
};
CL_FIELDS_EXTENDS(PricedStarterOffer, StarterOffer, missing, lockedSeconds, lock);

struct CharacterModelResultStats {
  std::string id;
  std::string label;
  std::string unit;
  std::string group;
  double level;
  double maxLevel;
  double value;
  double perLevel;
  base::Null<base::Ref<PricedOffer>> next;
  base::Null<base::Ref<PricedOffer>> prev;
  std::string detail;
  std::string summary;
  std::string counterplay;
  base::Null<std::string> rowHint;
};
CL_FIELDS(CharacterModelResultStats, id, label, unit, group, level, maxLevel, value, perLevel, next, prev, detail, summary, counterplay, rowHint);

struct CharacterModelResultSlots {
  base::Null<std::string> id;
  base::Null<base::Ref<sim::ProgramDef>> spell;
  base::Null<std::string> mainBlock;
  std::string summary;
  std::string counterplay;
  double sellLockSeconds;
  base::Fn<double()> programPrice;
  base::Fn<base::Array<base::Ref<sim::ProgramValueView>>()> values;
  base::Fn<base::Array<base::Ref<PricedSpellOffer>>()> upgrades;
  base::Fn<base::Null<base::Ref<PricedSpellOffer>>()> remove;
};
CL_FIELDS(CharacterModelResultSlots, id, spell, mainBlock, summary, counterplay, sellLockSeconds, programPrice, values, upgrades, remove);

struct CharacterModelResult {
  double credits;
  bool canShop;
  bool pending;
  base::Null<base::Ref<sim::ProgramDef>> innate;
  double chassisBonusHp;
  base::Array<base::Ref<PricedStarterOffer>> starters;
  base::Array<base::Ref<PricedStarterOffer>> passiveOffers;
  base::Null<base::Ref<PricedStarterOffer>> quickStarter;
  base::Array<base::Ref<CharacterModelResultStats>> stats;
  base::Array<base::Ref<CharacterModelResultSlots>> slots;
  base::Array<base::Ref<CharacterModelResultSlots>> passives;
};
CL_FIELDS(CharacterModelResult, credits, canShop, pending, innate, chassisBonusHp, starters, passiveOffers, quickStarter, stats, slots, passives);

CL_ENUM(CharacterModelQuotedField, price, refund);
base::Ref<CharacterModelResult> characterModel(
    base::Ref<CharacterPlan> plan, base::Ref<characterModel_detail::Wallet> wallet, bool pending,
    base::Fn<double(base::Ref<sim::BuildRequest>, double estimate, base::Opt<CharacterModelQuotedField>)> quoted =
        [](base::Ref<sim::BuildRequest>, double estimate, base::Opt<CharacterModelQuotedField>) { return estimate; });

using CharacterModel = CharacterModelResult;
using Purchase = base::Union<PricedStarterOffer, PricedOffer, PricedSpellOffer>;

}  // namespace cl::client
