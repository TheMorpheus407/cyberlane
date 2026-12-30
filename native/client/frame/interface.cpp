// The interface's half of the frame, without a page: the reference of native/client/frame/hud and frame/shop.
// What packages/client/src/game/hud.ts, recap.ts, minimap.ts and shop/shop.ts with sheetView.ts do between the
// match and the screen, with the drawing taken out: which model is asked with which arguments, in which order per
// frame, and what lasts between frames (the banner queue, the toast, the kill feed, the recap's hits, the checkout
// of a purchase, the open rows of the sheet). Every text and number comes out of the translated models; nothing is
// worded here.
//
// A part of the frame is what its models returned, as plain data (`plain` below): a Program's visual is its id, name
// and icon tile, a build inside an offer is left out, sets and maps are lists. native/client/frame/hud.cpp and
// shop.cpp call the same models with the same arguments, write the same data for the tape, and lay it into the
// seam's structs (view/hud.h, view/shop.h).
#include "client/frame/interface.h"

#include "base/inexact.h"
#include "client/audio/settingsModel.h"
#include "client/frame/orders.h"
#include "client/game/guide/chargeWaitModel.h"
#include "client/game/hitFeedbackModel.h"
#include "client/game/hud/controlsModel.h"
#include "client/game/hud/formatModel.h"
#include "client/game/hud/killFeedModel.h"
#include "client/game/hud/operativeModel.h"
#include "client/game/hud/scoreboardModel.h"
#include "client/game/hud/teamsModel.h"
#include "client/game/predict.h"
#include "client/game/vfxLastHitModel.h"
#include "client/programs/describe.h"
#include "client/programs/focus.h"
#include "client/shop/programIds.h"
#include "client/shop/purchase.h"
#include "client/shop/sellLock.h"
#include "client/shop/sheetModel.h"
#include "client/shop/sheetNav.h"
#include "sim/content/data.h"
#include "sim/pricing/stats.h"
#include "sim/programs/scaling.h"
#include "sim/systems/respawn.h"

namespace cl::client {

static double heightOf(base::Ref<DrawnBody> p);

/** How long a line of the kill feed stays (hud/feedback.ts). */
constexpr double KILL_FEED_MS = 6000;
constexpr double KILL_FEED_LINES = 4;
/** The minimap's model is asked again at most this often (game.ts frame). */
constexpr double MINIMAP_MS = 100;
/** The pill of a confirmed purchase (shop.ts FEEDBACK_MS). */
constexpr double FEEDBACK_MS = 1800;

/** The bar flashes this long after a cast went out (actionbar.ts flash). */
constexpr double FLASH_MS = 260;

/** The banner of an own ultimate lasts this long, its badge form this long (sudoFx/cutIn.ts CUT_IN_MS, sudoCutInBadge). */
constexpr double CUT_IN_MS = 1150;
constexpr double CUT_IN_BADGE_MS = 900;

/** Rising credit and last-hit texts (effects.ts:104-108, game.ts:2203). */
constexpr double CREDIT_FLOAT_LIFE_MS = 1100;
constexpr double DENIED_FLOAT_LIFE_MS = 900;
constexpr double CREDIT_HEIGHT_ELIMINATION = 3.05;
constexpr double CREDIT_HEIGHT_WRECKER = 3.8;
constexpr double CREDIT_HEIGHT_OTHER = 1.6;
/** How long each message of the build order's start stands, and what keeps a plain message from replacing it. */
constexpr double START_NOTICE_MS = 1500;
constexpr double START_NOTICE_PRIORITY = 0.5;
/** Off-map coordinate so an unseen Drone last hit shows as the off-screen chip beside Credits. */
constexpr double OFFSCREEN_CREDIT_COORD = -100000;

/** Where a number starts above its unit (combatFeedback.ts heightOf). */
static double heightOf(base::Ref<DrawnBody> p) {
  return p->kind == "structure" ? 2.8 : p->subtype == "wrecker" ? 2.05 : p->kind == "operative" ? 1.16 : base::max(0.5, p->radius * 0.95);
}

static std::string defaultKeyLabel(std::string action);

/** Where the key labels come from: the player's bindings (session.ts hands in the desk's), else the table below. */
static base::Cell<base::Opt<base::Fn<std::string(std::string action)>>> labelSource() {
  static thread_local const base::Cell<base::Opt<base::Fn<std::string(std::string action)>>> value{base::none};
  return value;
}

void setKeyLabels(base::Fn<std::string(std::string action)> source) {
  labelSource().set(source);
}

std::string keyLabel(std::string action) {
  const auto source = labelSource().get();
  return source.has() ? (*source)(action) : defaultKeyLabel(action);
}

/** Key labels as keybindings.ts words them (codeLabel) for a few default bindings, before a session exists. */
static std::string defaultKeyLabel(std::string action) {
  const base::Array<std::string> row1{"Q", "W", "E", "R", "D", "F"};
  const base::Array<std::string> row2{"1", "2", "3", "4", "5", "6"};
  if (base::startsWith(action, "program")) {
    const double n = base::toNumber(base::slice(action, 7)) - 1;
    const auto base_ = row1.concat(row2).get(base::mod(n, 12)).orElse("");
    return n >= 12 ? base::cat("Shift+", base_) : base_;
  }
  const base::Record<std::string> named{{"shop", "B"},   {"uplink", "T"},     {"scoreboard", "Tab"},     {"stop", "S"},        {"attackMove", "A"},
                                        {"menu", "Esc"}, {"cameraLock", "Y"}, {"cameraCenter", "Space"}, {"pauseScripts", "X"}};
  return named.get(action).orElse(action);
}

/** programs/visuals.ts ProgramVisuals without the icon's file and CSS filter (those are the interface's). */
Visuals::Visuals(base::Ref<ProgramBook> book, base::Ref<sim::Preview> preview) : book(book), preview(preview) {}

base::Null<base::Ref<ProgramVisual>> Visuals::of(base::Ref<sim::ProgramDef> def) {
  const auto key = base::stringify(def);
  const auto hit = cache.get(key);
  if (hit.has()) return *hit;
  const auto info = book->info(base::toJson(def));
  base::Null<base::Ref<ProgramVisual>> out = base::none;
  if (info) {
    const auto r = preview->explain(Json{{"augments", Json{}}, {"programs", base::JsonArray{base::toJson(def)}}});
    const base::Null<base::Ref<sim::ProgramPrice>> alone = r.is<sim::PriceBreakdown>() ? r.as<sim::PriceBreakdown>()->programs.get(0) : base::none;
    const auto icon = programIcon(info->prog, alone);
    out = base::make<ProgramVisual>(
        {.info = *info,
         .desc = describeProgram(info->prog, alone),
         .icon = base::make<ProgramVisualIcon>(
             {.set = icon->set, .tile = icon->tile, .url = "", .filter = icon->damageType.has() ? base::str(*icon->damageType) : ""}),
         .alone = alone});
  }
  if (cache.size() > 300) cache.clear();
  cache.set(key, out);
  return out;
}

/** A model's output as plain data for the frame (see the head of this file). */
base::Json plain(base::Json value) {
  if (value.isNullish()) return nullptr;
  if (value.typeOf() == "function") return nullptr;
  if (value.typeOf() != "object") return value;
  if (value.isArray()) return value.asArray().map(plain);
  const auto o = value.asObject();
  if (value["info"].truthy() && value["icon"].truthy() && value["info"].typeOf() == "object") {
    const auto info = value["info"];
    const auto icon = value["icon"];
    return Json{{"id", info["id"]},   {"name", info["name"]}, {"kind", info["kind"]},
                {"set", icon["set"]}, {"tile", icon["tile"]}, {"tint", icon["filter"]}};
  }
  const Json out{};
  for (const auto& [k, v] : o.entries()) {
    if (k == "build" || k == "prog" || k == "def") continue;
    if (k == "spell" && v.truthy() && v.typeOf() == "object") {
      out.set(k, v["id"]);
      continue;
    }
    if (v.typeOf() == "function" || v.isUndefined()) continue;
    out.set(k, plain(v));
  }
  return out;
}

/**
 * The image for each Program row the sheet draws (sheetControls.ts programArt, sheetRows.ts for the Uplink), by the
 * row's key: the Program's visual as plain data. The sheet itself names a Program by its id only; the seam decides
 * between this tile and a dedicated shop tile as programArt does.
 */
Json sheetArt(base::Ref<SheetViewModel> vm, base::Ref<Visuals> visuals) {
  const Json art{};
  const auto put = [&](const std::string& rowKey, base::Ref<sim::ProgramDef> def) {
    const auto visual = visuals->of(def);
    if (visual) art.set(rowKey, plain(base::toJson(*visual)));
  };
  for (const auto& slot : vm->programSlots) {
    if (const auto equipped = slot.tryAs<EquippedProgramView>()) {
      put((*equipped)->rowKey, (*equipped)->spell);
    } else {
      for (const auto& group : slot.as<EmptySlotView>()->choiceGroups)
        for (const auto& c : group->items) put(c->rowKey, c->offer->spell);
    }
  }
  for (const auto& p : vm->passives) put(p->rowKey, p->spell);
  for (const auto& group : vm->passiveGroups)
    for (const auto& c : group->items) put(c->rowKey, c->offer->spell);
  if (vm->innate) put("innate", vm->innate->spell);
  return art;
}

/** The step rows as the sheet draws them, each with its `+ scaling` link (sheetEffectRows.ts drawStepPairRow). */
static void drawnStepRows(const base::Array<base::Ref<ProgramStepRowView>>& rows, const base::Array<base::Ref<ProgramStepRowView>>& out) {
  for (const auto& r : rows) {
    out.push(r);
    drawnStepRows(r->activeScaling, out);
    if (r->scalingOpen)
      for (const auto& group : r->scalingGroups) drawnStepRows(group->items, out);
  }
}

/** A sale or removal as the sheet's `buy` takes it (as sheetNav.cpp findInEquipped hands one on). */
static base::Ref<SheetChoice> saleOf(const std::string& rowKey, base::Ref<PricedSpellOffer> o) {
  return base::make<SheetChoice>(
      {.kind = SheetChoiceKind::buy, .key = rowKey, .offer = base::make<PricedOffer>({*o, o->missing, o->lockedSeconds, o->lock})});
}

/** A button inside an open Program or passive (sheetRows.ts drawEquippedDrawer, sheetDrawers.ts, sheetEffectRows.ts). */
static base::Null<base::Ref<SheetChoice>> choiceInEquipped(base::Ref<EquippedProgramView> eq, const std::string& row, const std::string& id) {
  if (!eq->expanded) return base::none;
  if (row == base::cat("actions:", eq->rowKey)) {
    // The action line: `+ add effect`, `+ tuning`, `Editor ›`, and `Sell +N` unless the row's minus already sells.
    if (id == eq->addEffectsRowKey && eq->additionRows.length() > 0)
      return base::make<SheetChoice>({.kind = SheetChoiceKind::addEffects, .key = eq->programId});
    if (id == eq->scalingRowKey && eq->uninvestedScalingRows.length() > 0)
      return base::make<SheetChoice>({.kind = SheetChoiceKind::addScaling, .key = eq->programId});
    if (id == "editor") return base::make<SheetChoice>({.kind = SheetChoiceKind::editor, .spell = eq->spell});
    const auto sale = eq->removeOffer;
    if (sale && !eq->headerDownSells && id == sale->id) return saleOf(eq->rowKey, *sale);
    return base::none;
  }
  // A recharge source's ×.
  for (const auto& r : eq->rechargeSources)
    if (row == r->rowKey && r->remove && id == r->remove->id) return saleOf(r->rowKey, *r->remove);
  const base::Array<base::Ref<ProgramStepRowView>> steps{};
  drawnStepRows(eq->activeRows, steps);
  for (const auto& eff : eq->effects) {
    if (!eff->expanded) continue;
    // An open effect's `Remove +N` and its `+ scaling` of scalings that belong to no parameter.
    if (row == base::cat("foot:", eff->rowKey) && eff->remove && id == eff->remove->id) return saleOf(eff->rowKey, *eff->remove);
    if (row == id && id == eff->orphanRowKey && eff->orphanScaling.length() > 0)
      return base::make<SheetChoice>({.kind = SheetChoiceKind::paramScaling, .key = id});
    drawnStepRows(eff->params, steps);
    if (eff->orphanOpen) drawnStepRows(eff->orphanScaling, steps);
  }
  if (eq->scalingOpen) drawnStepRows(eq->uninvestedScalingRows, steps);
  // A parameter's `+ scaling`.
  if (row == id && steps.some([&](base::Ref<ProgramStepRowView> r) { return r->scalingRowKey == id && r->availableScaling.length() > 0; }))
    return base::make<SheetChoice>({.kind = SheetChoiceKind::paramScaling, .key = id});
  return base::none;
}

/** A chip over a drawer's list (sheetDrawers.ts drawFamilyBar): `All`, or a family; the selected family again is `All`. */
static base::Null<base::Ref<SheetChoice>> familyChoice(base::Ref<SheetViewModel> vm, const base::Array<base::Ref<EquippedProgramView>>& equipped,
                                                       const std::string& filterKey, const std::string& id) {
  base::Array<base::Ref<FamilyMeta>> families{};
  std::string active = "all";
  if (filterKey == "starters") {
    base::Null<base::Ref<EmptySlotView>> slot = base::none;
    for (const auto& s : vm->programSlots) {
      const auto empty = s.tryAs<EmptySlotView>();
      if (empty && (*empty)->open) {
        slot = *empty;
        break;
      }
    }
    if (!slot) return base::none;
    families = slot->choiceFamilies;
    active = base::str(slot->activeFamily);
  } else if (filterKey == "passives") {
    if (!vm->addPassiveOpen) return base::none;
    families = vm->passiveFamilies;
    active = base::str(vm->activePassiveFamily);
  } else if (base::startsWith(filterKey, "add:")) {
    const auto programId = base::slice(filterKey, 4);
    const auto eq = equipped.find([&](base::Ref<EquippedProgramView> e) {
      return e->programId == programId && e->expanded && e->addEffectsOpen && e->additionRows.length() > 0;
    });
    if (!eq) return base::none;
    families = (*eq)->additionFamilies;
    active = base::str((*eq)->activeAdditionFamily);
  } else {
    return base::none;
  }
  if (families.length() < 2) return base::none;
  if (id == "all") return base::make<SheetChoice>({.kind = SheetChoiceKind::family, .key = filterKey, .family = SheetUiStateFamilyFilter::all});
  const auto shown = families.find([&](base::Ref<FamilyMeta> f) { return base::str(f->id) == id; });
  const auto chosen = base::enumFrom<SheetUiStateFamilyFilter>(active == id ? std::string("all") : id);
  if (!shown.has() || !chosen.has()) return base::none;
  return base::make<SheetChoice>({.kind = SheetChoiceKind::family, .key = filterKey, .family = *chosen});
}

base::Null<base::Ref<SheetChoice>> findSheetChoice(base::Ref<SheetViewModel> vm, std::string row, std::string id) {
  const base::Array<base::Ref<EquippedProgramView>> equipped{};
  for (const auto& slot : vm->programSlots)
    if (const auto e = slot.tryAs<EquippedProgramView>()) equipped.push(*e);
  for (const auto& p : vm->passives) equipped.push(p);
  if (base::startsWith(row, "family:")) return familyChoice(vm, equipped, base::slice(row, 7), id);
  if (row == id && id == vm->addPassiveRowKey && vm->totalPassiveOffers > 0) return base::make<SheetChoice>({.kind = SheetChoiceKind::addPassive});
  for (const auto& eq : equipped) {
    const auto hit = choiceInEquipped(eq, row, id);
    if (hit) return hit;
  }
  return base::none;
}

/** sheetView.ts toggleSet. */
static void toggleKey(const base::Set<std::string>& set, const std::string& id) {
  if (set.has(id))
    set.del(id);
  else
    set.add(id);
}

bool applySheetChoice(base::Ref<SheetUiState> ui, base::Ref<SheetChoice> choice) {
  switch (choice->kind) {
    case SheetChoiceKind::addPassive:
      ui->addPassiveOpen = !ui->addPassiveOpen;
      return true;
    case SheetChoiceKind::paramScaling:
      toggleKey(ui->openParamScaling, choice->key);
      return true;
    case SheetChoiceKind::addEffects:
      toggleKey(ui->openAddEffects, choice->key);
      return true;
    case SheetChoiceKind::addScaling:
      toggleKey(ui->openAddScaling, choice->key);
      return true;
    case SheetChoiceKind::family:
      ui->familyFilter.set(choice->key, choice->family);
      return true;
    case SheetChoiceKind::editor:
    case SheetChoiceKind::buy:
      return false;
  }
  return false;
}

bool querySheetRow(base::Ref<SheetUiState> ui, std::string row, std::string text) {
  if (!base::startsWith(row, "search:")) return false;
  ui->scalingQueries.set(base::slice(row, 7), text);
  return true;
}

Interface::Interface(base::Ref<protocol::MatchStart> start, base::Ref<Match> match, base::Ref<BuildOrders> orders, base::Ref<AudioSettings> sound)
    : start(start),
      match(match),
      preview(sim::createPreview(start->balance, start->pricing, start->windowTicks, start->mode->teamSize)),
      visuals(base::create<Visuals>(match->book, preview)),
      rules(sim::compileRules(start->balance)),
      objRules(objectiveRules(base::castJson<base::Ref<ObjectiveRulesBalance>>(base::toJson(start->balance)))),
      minimap(nullptr),
      checkout(base::create<Checkout>([=](sim::Command cmd) { return match->sendCommand(cmd); })),
      audio(base::create<AudioDirector>(
          start, sound, [=](double seat, base::Null<std::string> program) { return match->infoOf(seat, program); },
          [=](base::Null<double> id) { return match->seatOf(id); },
          [=](double id) -> base::Opt<base::Ref<AudioDirectorLastPosResult>> {
            const auto pos = match->lastPos.get(id);
            if (!pos) return base::none;
            return base::make<AudioDirectorLastPosResult>({.x = pos->x, .y = pos->y, .maxIntegrity = pos->maxIntegrity});
          })),
      // game.ts constructor: the build order in force buys by itself; what it says at the start is a toast of the first frame.
      autoBuy(orders->startAutoBuy(
          start, preview, [=](sim::Command cmd) { return match->sendCommand(cmd); },
          [this](std::string text) { (constructed ? notices : startNotices).push(text); })),
      editor(base::create<ProgramEditor>(
          preview, reservedIds(base::castJson<base::Null<base::Ref<sim::ProgramDef>>>(base::toJson(innateUplinkDef(start->balance)))),
          [this](base::Ref<sim::BuildRequest> build, std::string name, double price, std::string rowKey) {
            buy(build, name, price, base::none, 0, rowKey, clock);
          })) {
  constructed = true;
}

// ---- What the session hands on (game.ts onMessage).

void Interface::onAck(double n, double seq) {
  checkout->ack(n, seq);
  if (autoBuy) autoBuy->onAck(n, seq);
}

void Interface::onRefused(double n, double now) {
  checkout->refused(n, now);
  if (autoBuy) autoBuy->onRefused(n, now);
}

/** hud.ts toast. */
void Interface::toast(std::string text, double now) {
  message = showMessage(message, text, now);
}

void Interface::showNotices(double now) {
  if (startNoticesInTurn) {
    // Nobody reads a message under the loading screen, and the second one would replace the first.
    if (!onScreen || now < startNoticeUntil) return;
    if (startNotices.length() > 0) {
      // A halted script's words stay for their time; this message waits for them.
      if (!visibleMessage(message, now).empty() && (*message)->priority >= 1) return;
      startNotice = *startNotices.shift();
      message = showMessage(message, startNotice, now, START_NOTICE_MS, START_NOTICE_PRIORITY);
      startNoticeUntil = now + START_NOTICE_MS;
      return;
    }
  }
  for (const auto& text : startNotices.splice(0)) toast(text, now);
  for (const auto& text : notices.splice(0)) toast(text, now);
}

void Interface::scriptToast(std::string text, double now) {
  toast(text, now);
}

void Interface::scriptHalted(std::string text, double now) {
  if (startNoticesInTurn && now < startNoticeUntil) {
    startNotices.unshift(startNotice);
    startNoticeUntil = -base::Infinity;
  }
  message = showMessage(message, text, now, 5000, 1);
}

void Interface::enqueue(base::Ref<Banner> banner, double now) {
  queue = advanceAnnouncements(queue, now, banner);
}

/** The announcements of the figures: the tag above the Program's name (the `cutIn` of each figure's kit below game). */
static base::Record<std::string> CUT_IN_TAGS() {
  static thread_local const base::Record<std::string> value = {
      {"sudo", "SUDO // OVERRIDE"},
      {"halo", "HALO // ENCORE"},
      {"magpie", "MAGPIE // SAY HELLO, DOLORES"},
      {"mvp", "MVP // LIVE DEMO"},
      {"afk", "AFK // AUTORUN"},
      {"oma", "OMA // FINAL INSPECTION"},
      {"hush", "HUSH // EVERREST MUTUAL"},
      {"lux", "LUX // LIVE"},
      {"opal", "OPAL // PERFECTION DOESN'T AGE"},
      {"volty", "VOLTY // POWERED BY HIGGSFIELD"},
  };
  return value;
}

/** The title of a Program without a name, for the figures that have one of their own. */
static base::Record<std::string> CUT_IN_FALLBACK_TITLES() {
  static thread_local const base::Record<std::string> value = {
      {"lux", "CLIP THAT"},
      {"volty", "GENERATE"},
  };
  return value;
}

/** game.ts triggerSudoCast and sudoFx/cutIn.ts trigger: an own cast that is an ultimate is announced. */
void Interface::announce(double slot, base::Ref<ProgramInfo> info, double stage, double now) {
  if (info->recall) return;
  const auto candidate = info->stages.get(stage);
  const auto st = candidate ? *candidate : info->stages[0];
  const bool isUltimate =
      slot == 3 || info->id == "pulse" || info->id == "timestop" || info->id == "refresh" || CL_GET(st->shape, kind) == CastShapeTag::nova;
  if (!isUltimate) return;
  const auto entry = start->roster.get(start->seat);
  const std::string figure = entry ? base::str(entry->figure) : "";
  const auto tag = CUT_IN_TAGS().get(figure);
  if (!tag.has() || now - cutInAt < CUT_IN_MS * 0.6) return;
  cutInAt = now;
  const std::string name = base::toUpperCase(base::trim(info->name));
  cutIn = base::make<InterfaceCutIn>({.full = ultimateCutIn && !reducedMotion,
                                      .figure = figure,
                                      .tag = *tag,
                                      .title = !name.empty() ? name : CUT_IN_FALLBACK_TITLES().get(figure).orElse("OVERRIDE"),
                                      .since = now});
}

/** hud.ts observe: a view whose events have reached the picture. */
void Interface::observe(base::Ref<sim::PlayerView> view, double now) {
  const auto objectives = objectiveBanners(objectiveState, view);
  objectiveState = base::make<ObjectiveBannerState>({.openCores = objectives->state->openCores, .firstNodeSeen = objectives->state->firstNodeSeen});
  for (const auto& banner : objectives->banners) enqueue(banner, now);
  for (const auto& event : view->events) {
    if (const auto kill = event.tryAs<sim::ViewEventKill>())
      observedRespawns.set(kill->victimSeat, kill->tick + sim::respawnDelay(rules, kill->tick));
  }
}

/** shop.ts onEvent. */
void Interface::shopEvent(sim::ViewEvent e, base::Ref<sim::PlayerView> view, double now) {
  const auto p = checkout->pending;
  if (e.is<sim::ViewEventPurchase>() && p &&
      !matchesPurchase(p->intent->build,
                       base::make<sim::BuildRequest>({.augments = view->self->build->augments, .programs = view->self->build->programs}), preview))
    return;
  checkout->event(e, now);
  const auto installed = checkout->installed;
  if (const auto purchase = e.tryAs<sim::ViewEventPurchase>(); purchase && installed && purchase->revision == installed->revision + 1)
    plan = base::none;
}

base::Ref<CharacterPlan> Interface::planFor(base::Ref<sim::SelfView> self) {
  if (version != self->revision || !plan) {
    plan = characterPlan(start->balance, base::make<sim::BuildRequest>({.augments = self->build->augments, .programs = self->build->programs}),
                         preview, match->slots);
    version = self->revision;
  }
  return *plan;
}

/** shop.ts buy. */
void Interface::buy(base::Ref<sim::BuildRequest> build, std::string name, double estimate, base::Opt<base::Ref<PurchasePlacement>> placement,
                    double refund, base::Opt<std::string> rowKey, double now) {
  const base::Null<base::Ref<sim::SelfView>> self = lastView ? lastView->self : nullptr;
  if (!self || estimate < 0 || version != self->revision) return;
  const auto price = checkout->price(build, self->revision, estimate);
  checkout->buy(
      base::make<Intent>(
          {.build = build, .revision = self->revision, .price = price, .refund = refund, .name = name, .placement = placement, .rowKey = rowKey}),
      base::make<BuyWallet>({.credits = self->credits, .canShop = self->canShop}), now);
}

/** shop.ts the sheet's `buy` action: nothing while a sell lock runs, away from the shop, a purchase on its way or Credits short. */
void Interface::take(base::Ref<PricedOffer> offer, std::string rowKey, base::Opt<double> slotIndex, base::Opt<base::Ref<sim::ProgramDef>> spell,
                     double now) {
  const base::Null<base::Ref<sim::SelfView>> self = lastView ? lastView->self : nullptr;
  if (base::truthy(offer->lockedSeconds) || !self || !self->canShop || checkout->pending || self->credits < offer->price) return;
  const base::Opt<base::Ref<PurchasePlacement>> placement =
      slotIndex.has() && spell
          ? base::make<PurchasePlacement>({.index = *slotIndex, .id = (*spell)->id, .key = keyLabel(base::cat("program", *slotIndex + 1))})
          : nullptr;
  buy(offer->build, offer->name, offer->price, placement, offer->refund, rowKey, now);
}

/** shop.ts openInEditor: the advanced editor in place of the sheet, straight into the Program of the row. */
void Interface::openInEditor(base::Ref<sim::ProgramDef> spell, double now) {
  editor->intent({{"type", "EditorOpen"}, {"open", true}}, now);
  if (lastView) {
    const auto view = *lastView;
    const double revision = view->self->revision;
    editor->update(
        view, checkout->pending.has(), [this, revision](base::Ref<sim::BuildRequest> b, double cost) { return checkout->price(b, revision, cost); },
        remainingSellLocks(view, start->tickRate), checkout->rowError);
  }
  editor->openProgram(spell);
}

/** sheetView.ts onProgramInstalled: the drawer the purchase came from closes. */
void Interface::onProgramInstalled(base::Opt<double> slotIndex, bool isPassive) {
  if (slotIndex.has() && ui->openStarterSlot == *slotIndex) {
    ui->openStarterSlot = base::none;
    ui->familyFilter.del("starters");
  }
  if (isPassive) {
    ui->addPassiveOpen = false;
    ui->familyFilter.del("passives");
  }
}

/** sheetView.ts onEffectAdded: the add list closes, and the next draw opens the effect that is new. */
void Interface::onEffectAdded(std::string programId) {
  const auto prev = findEquipped(programId);
  pendingExpandEffect = base::make<InterfacePendingExpandEffect>(
      {.programId = programId,
       .known = base::Set<std::string>::from(prev ? prev->effects.map([&](base::Ref<EffectRowView> x) { return x->effectKey; })
                                                  : base::Array<std::string>{})});
  ui->openAddEffects.del(programId);
  ui->familyFilter.del(base::cat("add:", programId));
}

/** sheetView.ts onSelectorApplied: the Program's open trays close. */
void Interface::onSelectorApplied(std::string programId) {
  for (const auto& k : ui->openSelectors.values().toArray()) {
    if (base::startsWith(k, base::cat("sel:", programId, ":"))) ui->openSelectors.del(k);
  }
}

/** sheetView.ts findEquipped. */
base::Null<base::Ref<EquippedProgramView>> Interface::findEquipped(std::string programId) {
  if (!drawn) return base::none;
  for (const auto& s : drawn->programSlots) {
    if (const auto equipped = s.tryAs<EquippedProgramView>(); equipped && (*equipped)->programId == programId) return *equipped;
  }
  for (const auto& p : drawn->passives)
    if (p->programId == programId) return p;
  return base::none;
}

/** An intent of the interface (view/intents.h): the shop's sheet, the scoreboard, the recap. Returns whether it was one. */
bool Interface::intent(PlayerIntent i, double now) {
  clock = now;
  if (intentType(i) == "SpeechStarted") {
    const auto seconds = i.get("seconds").orElse(base::Json{});
    const auto leadSilence = i.get("leadSilence").orElse(base::Json{});
    audio->speechStarted(now, i["serial"].asNumber(), seconds.isNumber() ? seconds.asNumber() : 0,
                         leadSilence.isNumber() ? leadSilence.asNumber() : 0);
    return true;
  }
  if (intentType(i) == "SpeechEnded") {
    audio->speechEnded(now, i["serial"].asNumber());
    return true;
  }
  if (intentType(i) == "VoiceDropped") {
    audio->voiceDropped(now, i["serial"].asNumber());
    return true;
  }
  if (intentType(i) == "CameraFocus") {
    const auto focus = i["focus"].asObject();
    cameraKnown = true;
    cameraX = focus["x"].asNumber();
    cameraY = focus["y"].asNumber();
    cameraZoom = i["zoom"].asNumber();
    cameraWidth = i["width"].asNumber();
    return true;
  }
  if (intentType(i) == "AutoBuyToggle") {
    if (autoBuy) autoBuy->toggle();
    return true;
  }
  // The advanced editor is a view of the open shop (shop.ts setEditor).
  if (shopOpen && editor->intent(i, now)) return true;
  if (shopOpen && editor->shown() != ProgramEditorShown::Sheet && base::startsWith(intentType(i), "Shop") && intentType(i) != "ShopToggle")
    return true;
  const auto type = intentType(i);
  if (type == "ShopToggle") {
    const bool open = i.get("open").orElse(base::Json{}) != false;
    if (open == shopOpen) return true;
    if (match->ended) return true;
    shopOpen = open;
    audio->onShopToggle(now);
    if (!open) checkout->clearRowError();
    if (!open) editor->intent({{"type", "EditorOpen"}, {"open", false}}, now);
    return true;
  }
  if (type == "ShopSearch") {
    const auto text = i.get("text").orElse(base::Json{});
    ui->query = base::str(text.isNullish() ? base::Json("") : text);
    return true;
  }
  if (type == "ShopRowToggle") {
    if (vm) toggleSheetRow(ui, *vm, base::str(i.get("row").orElse(base::Json{})), base::none);
    return true;
  }
  if (type == "ShopStep") {
    // sheetView.ts act / sheetHold.ts fire: the step under the key, unless it is locked or a purchase is on its way.
    const auto vm = this->vm;
    const base::Null<base::Ref<sim::SelfView>> self = lastView ? lastView->self : nullptr;
    if (!vm || !self || !shopOpen) return true;
    const auto rowKey = base::str(i.get("row").orElse(base::Json{}));
    const auto h = findSheetStep(*vm, rowKey, i.get("up").orElse(base::Json{}) == false ? FindSheetStepDir::down : FindSheetStepDir::up);
    if (!h || !h->offer->lock.orElse("").empty()) return true;
    take(h->offer, rowKey, h->slotIndex, h->spell, now);
    return true;
  }
  if (type == "ShopRowChoice") {
    // A button or chip inside a row: the callback of sheetView.ts behind it. A sale or removal is the sheet's `buy`
    // (its button is disabled while the offer is locked); `Editor ›` opens the advanced editor on the Program.
    const auto vm = this->vm;
    if (!vm || !shopOpen) return true;
    const auto id = i.get("id").orElse(base::Json{});
    const auto choice = findSheetChoice(*vm, base::str(i.get("row").orElse(base::Json{})), base::str(id.isNullish() ? base::Json("") : id));
    if (!choice || applySheetChoice(ui, *choice)) return true;
    if (choice->kind == SheetChoiceKind::editor && choice->spell)
      openInEditor(*choice->spell, now);
    else if (choice->kind == SheetChoiceKind::buy && choice->offer && (*choice->offer)->lock.orElse("").empty())
      take(*choice->offer, choice->key, base::none, base::none, now);
    return true;
  }
  if (type == "ShopRowQuery") {
    const auto text = i.get("text").orElse(base::Json{});
    querySheetRow(ui, base::str(i.get("row").orElse(base::Json{})), base::str(text.isNullish() ? base::Json("") : text));
    return true;
  }
  if (type == "ScoreboardHeld") {
    scoreboard = i.get("held").orElse(base::Json{}) == true && !match->ended;
    return true;
  }
  if (type == "RecapClose") {
    if (recap) {
      recap = base::make<InterfaceRecap>(**recap);
      recap->model = nullptr;
    }
    return true;
  }
  return false;
}

void Interface::addCreditFloat(double target, double x, double y, double h, std::string kind, std::string text, double now, double lifeMs) {
  creditFloats.push(base::make<InterfaceCreditFloat>({.id = ++creditFloatSeq,
                                                      .target = target,
                                                      .x = x,
                                                      .y = y,
                                                      .h = h,
                                                      .kind = std::move(kind),
                                                      .text = std::move(text),
                                                      .born = now,
                                                      .end = now + lifeMs}));
}

/** One frame, after the match was stepped: the parts `hud` and `shop`. */
base::Ref<InterfaceFrameResult> Interface::frame(base::Ref<MatchFrame> fr, double now) {
  const auto m = match;
  const auto view = fr->view;
  const auto shown = fr->shown;
  const auto presented = fr->presented;
  lastView = view;
  clock = now;
  const auto selfId = view->self->id;
  // Before the first camera focus, listen at the own Operative. Tapes update the listener after the beats.
  const double listenX = cameraKnown ? cameraX : fr->self ? fr->self->x : view->self->x;
  const double listenY = cameraKnown ? cameraY : fr->self ? fr->self->y : view->self->y;
  if (audio->everyEvent) audio->setListener(listenX, listenY, cameraZoom, cameraWidth);
  showNotices(now);
  for (const auto& v : fr->arrived) audio->onView(now, v);
  for (const auto& v : fr->observed) {
    observe(v, now);
  }
  // ---- Beats (game.ts onView and processEvents, the parts that speak to the HUD and the shop).
  for (const auto& b : fr->beats) {
    if (const auto beat = b.tryAs<MatchBeatToast>()) {
      // game.ts showChargeWait: the line of a charge on its way is read anew in every frame it shows.
      if (beat->chargeWait.has()) {
        const std::string waiting = *beat->chargeWait;
        message = showMessage(message, base::Fn<std::string()>([m, waiting] {
                                const auto wait = m->chargeWait(waiting);
                                return wait ? wait->message : std::string();
                              }),
                              now);
      } else {
        toast(beat->text, now);
      }
      continue;
    }
    if (const auto cast = b.tryAs<MatchBeatCastStart>()) audio->onOwnCast(now, cast->info, cast->fromX, cast->fromY, cast->target);
    if (const auto cast = b.tryAs<MatchBeatCastStart>()) announce(cast->slot, cast->info, cast->stage, now);
    if (const auto attack = b.tryAs<MatchBeatAttackRelease>(); attack && fr->self)
      audio->onOwnAttack(now, fr->self->x, fr->self->y, view->self->attackRange, attack->target, attack->melee);
    if (b.is<MatchBeatOwnRespawn>()) audio->onOwnRespawn(now);
    if (!b.is<MatchBeatEvent>()) continue;
    const auto beat = b.as<MatchBeatEvent>();
    const auto ev = beat->ev;
    if (ev.is<sim::ViewEventPurchase>() || ev.is<sim::ViewEventQuote>() ||
        (ev.is<sim::ViewEventRejected>() && ev.as<sim::ViewEventRejected>()->command == "commit")) {
      // game.ts onView: the shop's events are told at once, to the shop, to auto-buy and to the sound.
      shopEvent(ev, view, now);
      if (autoBuy) autoBuy->onEvent(ev, view->self->credits, now);
      audio->onShopEvent(now, ev.is<sim::ViewEventPurchase>()                                    ? OnShopEventKind::purchase
                              : ev.is<sim::ViewEventQuote>() && ev.as<sim::ViewEventQuote>()->ok ? OnShopEventKind::quote_ok
                                                                                                 : OnShopEventKind::insufficient);
      continue;
    }
    if (ev.is<sim::ViewEventRejected>()) continue;
    if (const auto warning = audio->onEvent(now, ev, selfId, view->team, beat->predicted)) {
      const auto lane = warning->lane.has() ? base::cat(" · ", *warning->lane, " lane") : "";
      enqueue(base::make<Banner>({.text = base::cat(structureName(warning->kind), " under fire", lane), .team = warning->team, .priority = 2}), now);
      pings.push(base::make<MapPing>({{.x = warning->x, .y = warning->y}, warning->team, now}));
      minimapAt = -base::Infinity;
    }
    if (const auto kill = ev.tryAs<sim::ViewEventKill>()) audio->onKill(now, *kill, view->team);
    // combatFeedback.ts damage and heal: the numbers that rise.
    if (const auto damage = ev.tryAs<sim::ViewEventDamage>(); damage && damageNumbers) {
      const auto target = m->lastPos.get(damage->target);
      const double total = damage->amount + damage->absorbed.orElse(0);
      if (target && total > 0) {
        const auto source = damage->attacker.has() ? m->lastPos.get(*damage->attacker) : base::none;
        const auto priority =
            hitPriority(selfId, damage->attacker, damage->target, target->kind == "operative" || (source && source->kind == "operative"));
        const auto impact = hitScale(total, target->maxIntegrity, priority, reducedMotion, damage->critical.orElse(false));
        const auto receipt = base::make<Receipt>({});
        receipt->target = damage->target;
        receipt->source = damage->attacker;
        receipt->x = target->x;
        receipt->y = target->y;
        receipt->h = heightOf(*target) + 0.72;
        receipt->heavy = impact->heavy;
        receipt->priority = priority;
        receipt->program = damage->program;
        const auto kind = damage->critical.orElse(false)                   ? NumberKind::crit
                          : damage->sourceKind == sim::SourceKind::dot     ? NumberKind::tick
                          : damage->sourceKind == sim::SourceKind::program ? NumberKind::program
                                                                           : NumberKind::basic;
        const auto hit = base::make<Receipt>(*receipt);
        hit->kind = kind;
        hit->amount = damage->target == selfId ? beat->shown : damage->amount;
        numbers->add(hit, now);
        if (base::truthy(damage->absorbed.orElse(0))) {
          const auto shield = base::make<Receipt>(*receipt);
          shield->kind = NumberKind::shield;
          shield->amount = *damage->absorbed;
          numbers->add(shield, now);
        }
      }
    }
    if (const auto heal = ev.tryAs<sim::ViewEventHeal>(); heal && damageNumbers) {
      const auto target = m->lastPos.get(heal->target);
      if (target) {
        const auto attribution = healAttribution(selfId, heal->target, heal->source);
        numbers->add(base::make<Receipt>({.target = heal->target,
                                          .source = attribution->source,
                                          .kind = NumberKind::heal,
                                          .priority = *base::enumFrom<HitPriority>(base::str(attribution->priority)),
                                          .amount = heal->amount,
                                          .heavy = heal->amount >= target->maxIntegrity * 0.15,
                                          .x = target->x,
                                          .y = target->y,
                                          .h = heightOf(*target) + 0.72}),
                     now);
      }
    }
    if (const auto lastHit = ev.tryAs<sim::ViewEventLastHit>()) {
      // game.ts:1131-1137, 2191-2209: Drone last hits with Credits (including off-screen/unseen), neutral camps, unpaid last hits and denies.
      const auto droneReward = droneLastHitReward(*lastHit);
      if (droneReward.has()) {
        const auto target = lastHit->target.has() ? m->lastPos.get(*lastHit->target) : base::none;
        const double x = target ? target->x : OFFSCREEN_CREDIT_COORD;
        const double y = target ? target->y : OFFSCREEN_CREDIT_COORD;
        addCreditFloat(lastHit->target.orElse(-1), x, y, LAST_HIT_CREDIT_HEIGHT, "credits", base::cat("+", base::round(*droneReward), " CR"), now,
                       CREDIT_FLOAT_LIFE_MS);
      } else if (lastHit->target.has()) {
        const auto target = m->lastPos.get(*lastHit->target);
        const auto selfPos = m->lastPos.get(selfId);
        const double x = target ? target->x : selfPos ? selfPos->x : view->self->x;
        const double y = target ? target->y : selfPos ? selfPos->y : view->self->y;
        if (lastHit->denied) {
          addCreditFloat(*lastHit->target, x, y, CREDIT_HEIGHT_OTHER, "denied", "denied", now, DENIED_FLOAT_LIFE_MS);
        } else if (lastHit->credits > 0) {
          addCreditFloat(*lastHit->target, x, y, LAST_HIT_CREDIT_HEIGHT, "credits", base::cat("+", base::round(lastHit->credits), " CR"), now,
                         CREDIT_FLOAT_LIFE_MS);
        } else {
          addCreditFloat(*lastHit->target, x, y, LAST_HIT_CREDIT_HEIGHT, "lastHit", "Last hit", now, CREDIT_FLOAT_LIFE_MS);
        }
      }
    }
    if (const auto cred = ev.tryAs<sim::ViewEventCredits>(); cred && cred->amount > 0 && beat->creditAt.has()) {
      // game.ts:2242-2248, effects.ts:104-108: kill, assist, structure, wrecker, denied-drone share, unseen camp.
      const auto src = *beat->creditAt;
      base::Null<double> x = base::none;
      base::Null<double> y = base::none;
      double targetId = -1;
      if (src->hasTarget) {
        targetId = src->target;
        if (const auto p = m->lastPos.get(src->target)) {
          x = p->x;
          y = p->y;
        }
      } else if (src->hasPoint) {
        x = src->x;
        y = src->y;
      }
      if (!x.has() || !y.has()) {
        const auto selfPos = m->lastPos.get(selfId);
        x = selfPos ? selfPos->x : view->self->x;
        y = selfPos ? selfPos->y : view->self->y;
      }
      const double height = cred->reason == "kill" || cred->reason == "assist" ? CREDIT_HEIGHT_ELIMINATION
                            : cred->reason == "wrecker"                        ? CREDIT_HEIGHT_WRECKER
                                                                               : CREDIT_HEIGHT_OTHER;
      addCreditFloat(targetId, *x, *y, height, "credits", base::cat("+", base::round(cred->amount), " CR"), now, CREDIT_FLOAT_LIFE_MS);
    }
    if (const auto kill = ev.tryAs<sim::ViewEventKill>()) {
      feed.push(base::make<InterfaceFeed>({.line = base::toJson(killFeedModel(*kill, start->roster)), .until = now + KILL_FEED_MS}));
      if (feed.length() > KILL_FEED_LINES) feed.shift();
      if (kill->victimSeat == start->seat) {
        if (kill->killerSeat >= 0) {
          const auto entry = start->roster.get(kill->killerSeat);
          killer = entry ? base::Null<std::string>(entry->name) : base::none;
        } else
          killer = "the defenses";
      }
    }
    if (ev.is<sim::ViewEventObjective>()) {
      for (const auto& a : announcementsOf({ev}, view->team, start->map)) {
        enqueue(base::make<Banner>({.text = a->text, .team = a->team, .priority = 2}), now);
        pings.push(base::make<MapPing>({{.x = a->at->x, .y = a->at->y}, a->team, now}));
      }
    }
  }
  while (feed.length() > 0 && feed[0]->until <= now) feed.shift();

  // ---- The shop (shop.ts update), before the HUD asks whether something can be afforded.
  // Auto-buy waits for the clock (Match::live): a commit during the loading is refused by the server, and its
  // back-off (1.5 s doubling to 12 s) would then buy only seconds into the match, when the player may have left
  // the base. The browser, whose loading was short, asked at once.
  if (autoBuy && m->live)
    autoBuy->onView(
        base::make<Wallet>(
            {.canShop = view->self->canShop, .credits = view->self->credits, .build = view->self->build, .revision = view->self->revision}),
        checkout->pending.has(), now);
  checkout->tick(now);
  const auto self = view->self;
  const auto installed = checkout->installed;
  if (installed && self->revision > installed->revision) {
    // The new Program moves from the first free key to the key it was bought on.
    const auto place = installed->placement;
    if (place) {
      const auto slots = m->slots;
      const double assigned = slots.indexOf(place->id);
      if (assigned >= 0 && slots.get(place->index).has() && slots[place->index] == base::none) {
        slots.set(assigned, base::none);
        slots.set(place->index, place->id);
      }
      onProgramInstalled(place->index, false);
    } else if (const auto rowKey = installed->rowKey.orElse(""); base::startsWith(rowKey, "padd:")) {
      onProgramInstalled(base::none, true);
    } else if (base::startsWith(rowKey, "badd:")) {
      const auto programId = base::split(rowKey, ":")[1];
      if (!programId.empty()) onEffectAdded(programId);
    } else if (base::startsWith(rowKey, "radd:")) {
      // sheetView.ts onRechargeAdded.
      const auto programId = base::split(rowKey, ":")[1];
      if (!programId.empty()) ui->openRechargeAdd.del(programId);
    } else if (base::startsWith(rowKey, "selopt:")) {
      const auto programId = base::split(rowKey, ":")[1];
      if (!programId.empty()) onSelectorApplied(programId);
    }
    checkout->installed = base::none;
    if (!shopOpen) toast(checkout->message, now);
  }
  const bool busy = checkout->pending.has();
  // The editor keeps this closure and asks it after the frame (Install, Remove): what it reads is held by value.
  const auto quote = [this, self](base::Ref<sim::BuildRequest> b, double amount, base::Opt<CharacterModelQuotedField> field = base::none) {
    return checkout->price(b, self->revision, amount, field.has() ? *base::enumFrom<PriceField>(base::str(*field)) : PriceField::price);
  };
  const bool affordable =
      self->inBase && self->canShop &&
      canAffordPurchase(planFor(self), base::make<characterModel_detail::Wallet>({.canShop = self->canShop, .credits = self->credits}), busy,
                        [&](base::Ref<sim::BuildRequest> build, double estimate) { return checkout->price(build, self->revision, estimate); });
  Json shop{{"open", false},
            {"affordable", affordable},
            {"canShop", self->canShop},
            {"status", checkout->message},
            {"bad", checkout->bad},
            {"phase", checkout->pending ? base::str(checkout->pending->phase) : "idle"}};
  if (shopOpen) {
    const auto sellLocks = remainingSellLocks(view, start->tickRate);
    const auto wallet = base::make<characterModel_detail::Wallet>({.canShop = self->canShop, .credits = self->credits, .sellLocks = sellLocks});
    const auto activeFeedback = checkout->feedback;
    const auto freshFeedback = activeFeedback && now - activeFeedback->at < FEEDBACK_MS ? activeFeedback : base::none;
    const auto model = characterModel(planFor(self), wallet, busy, quote);
    const auto keyOf = [&](double index) {
      return keyLabel(base::cat("program", index + 1));
    };
    auto sheet = buildSheetViewModel(model, keyOf, keyLabel("uplink"), ui, freshFeedback, checkout->rowError);
    const bool sheetShown = editor->shown() == ProgramEditorShown::Sheet;
    if (pendingExpandEffect && sheetShown) {
      // sheetView.ts draw (shop.ts draws the sheet while the editor is not shown): the effects a purchase added are opened.
      const auto programId = pendingExpandEffect->programId;
      const auto known = pendingExpandEffect->known;
      pendingExpandEffect = base::none;
      base::Null<base::Ref<EquippedProgramView>> eq = base::none;
      for (const auto& s : sheet->programSlots) {
        if (const auto equipped = s.tryAs<EquippedProgramView>(); equipped && (*equipped)->programId == programId) {
          eq = *equipped;
          break;
        }
      }
      if (!eq) {
        for (const auto& p : sheet->passives) {
          if (p->programId == programId) {
            eq = p;
            break;
          }
        }
      }
      if (eq) {
        bool added = false;
        for (const auto& e : eq->effects) {
          if (!known.has(e->effectKey)) {
            ui->expandedEffects.add(e->effectKey);
            added = true;
          }
        }
        if (added) sheet = buildSheetViewModel(model, keyOf, keyLabel("uplink"), ui, freshFeedback, checkout->rowError);
      }
    }
    vm = sheet;
    if (sheetShown) drawn = sheet;
    if (editor->shown() != ProgramEditorShown::Sheet) editor->update(view, busy, quote, sellLocks, checkout->rowError);
    shop = shop.clone();
    shop.assign(Json{{"open", true},
                     {"view", base::str(editor->shown())},
                     {"access", self->canShop ? "Shop open" : "Return to base or buy while offline"},
                     {"credits", self->credits},
                     {"query", ui->query},
                     {"sheet", plain(base::toJson(vm))},
                     {"art", sheetArt(*vm, visuals)}});
    // When the rows' notices and the wallet's pill began (the sheet's model says what, not when); client clock.
    if (freshFeedback)
      shop.set("feedback", Json{{"kind", base::str(freshFeedback->kind)}, {"delta", freshFeedback->delta}, {"at", freshFeedback->at}});
    if (checkout->rowError) shop.set("errorAt", checkout->rowError->at);
  } else {
    vm = base::none;
  }

  // ---- The HUD (hud.ts update and objectives, recap.ts, minimap.ts).
  const double ownHp = fr->self ? fr->self->integrity : presented->self->integrity;
  const bool ownConcealed = fr->self ? fr->self->concealed : view->self->hidden;
  worldState = worldStateFromView(shown, start->map, campMemory, objRules, [&](double x, double y) { return m->fog->at(x, y) > 0.5; });
  queue = advanceAnnouncements(queue, now);
  // A banner becomes active in this frame's calls of the queue, all at this `now`.
  if (queue->active != bannerShown) {
    bannerShown = queue->active;
    bannerSince = now;
  }
  pings = pings.filter([&](base::Ref<MapPing> p) { return now - p->at < 2400; });
  if (now - minimapAt > MINIMAP_MS) {
    minimapAt = now;
    minimap = plain(base::toJson(minimapModel(view, fr->self ? base::make<MapPoint>({.x = fr->self->x, .y = fr->self->y}) : nullptr, {},
                                              minimapMarks(*worldState, start->tickRate), pings, now)));
  }
  recapStep(view, shown, selfId);
  if (view->self->alive) killer = base::none;
  const auto relay = relayModel(view, objRules);
  numbers->expire(now);
  for (double i = creditFloats.length() - 1; i >= 0; i--) {
    if (creditFloats[i]->end <= now) creditFloats.splice(i, 1);
  }
  // The action bar (actionbar.ts update, game.ts slotStatus).
  const auto status = [&](std::string id) {
    const double charges = m->chargesOf(id);
    const auto info = m->ownProgram(view, id);
    if (!info) return base::make<SlotStatus>({.lock = base::none, .charges = charges});
    const auto st = m->stageNow(id, info);
    const base::Null<base::Ref<SlotStatusStage>> stage =
        st->stage > 0 ? base::make<SlotStatusStage>(
                            {.next = st->stage + 1, .of = st->of, .left = st->left / start->tickRate, .total = st->total / start->tickRate})
                      : nullptr;
    const auto lockText = m->slotLock(id, *info, view, st->stage);
    const SlotLock lock = lockText.has() ? base::enumFrom<SlotLockValue>(*lockText) : base::none;
    const base::Null<base::Ref<ChargeWait>> chargeWait =
        lock == SlotLockValue::noCharge && id != m->uplinkId()
            ? chargeWaitModel(*info, view->self->programs.find([&](base::Ref<sim::ProgramStateView> program) { return program->id == id; }),
                              view->self->effects, start->tickRate)
            : base::none;
    return base::make<SlotStatus>({.lock = lock, .charges = charges, .chargeWait = chargeWait, .stage = stage});
  };
  const base::Array<double> flashes{};
  for (double slot = 0; slot <= UPLINK_SLOT; slot++) flashes.push(m->castAt.get(slot).orElse(-base::Infinity) + FLASH_MS);
  const auto bar = actionBarModel(
      view->self, m->slots, m->book->uplink ? m->book->uplink->def : nullptr, m->shiftHeld ? 1 : 0, [&](Action action) { return keyLabel(action); },
      visuals, status, fr->aim ? fr->aim->slot : -1, flashes, now, -1);
  audio->onFrame(now, view, shown, fr->others.map([&](base::Ref<MatchFrameOthers> o) { return o->state; }), fr->renderTick, worldState, listenX,
                 listenY, cameraZoom, cameraWidth);
  audio->submittedFrame(now);
  if (autoBuy) {
    shop = shop.clone();
    shop.set("autoBuy", Json{{"name", autoBuy->name}, {"label", autoBuy->label()}, {"paused", autoBuy->paused}, {"done", autoBuy->done()}});
  }
  // The first-match guides (game.ts frame; hud.ts transientSurface: the field is the surface).
  const bool fieldOpen = !m->ended && !shopOpen && !scoreboard;
  const base::Null<double> previewSlot =
      fr->aim && fieldOpen && view->self->alive && fr->aim->result->shapes.length() > 0 ? base::Null<double>(fr->aim->slot) : base::none;
  const base::Null<base::Ref<InterfaceCutIn>> cutInShown =
      cutIn && now - cutIn->since < (cutIn->full ? CUT_IN_MS : CUT_IN_BADGE_MS) ? cutIn : base::none;
  const auto hudNumbers = numbers->labels.map([&](base::Ref<CombatLabel> label) -> base::Json {
    const auto out = plain(base::toJson(label)).asObject();
    out.set("text", numberText(label));
    return out;
  });
  for (const auto& cf : creditFloats) {
    hudNumbers.push(Json{{"id", cf->id},
                         {"target", cf->target},
                         {"x", cf->x},
                         {"y", cf->y},
                         {"h", cf->h},
                         {"slot", 0},
                         {"kind", cf->kind},
                         {"priority", "personal"},
                         {"heavy", false},
                         {"born", cf->born},
                         {"end", cf->end},
                         {"text", cf->text}});
  }
  const std::string toastText = visibleMessage(message, now);
  const Json hud{
      {"clock", base::padStart(formatClock(shown->timeSeconds), 5, "0")},
      {"strip", plain(base::toJson(teamStripModel(presented, base::make<TeamStripModelMatch>({.roster = start->roster, .tickRate = start->tickRate}),
                                                  observedRespawns)))},
      {"panel",
       [&] {
         const auto panelSelf = base::make<sim::SelfView>(*view->self);
         panelSelf->integrity = ownHp;
         panelSelf->hidden = ownConcealed;
         return plain(base::toJson(hudOperativeModel(panelSelf, presented->self->credits, start->tickRate)));
       }()},
      {"buffs", plain(base::toJson(buffModels(view->self, objRules)))},
      {"relay", relay ? plain(base::toJson(relay)) : nullptr},
      // The banner and the kill feed's lines with their times on the client's clock (the seam puts them on the display clock).
      {"banner", queue->active ? [&] {
         const auto banner = plain(base::toJson(queue->active->banner)).asObject();
         banner.set("since", bannerSince);
         banner.set("until", queue->active->until);
         return base::Json(banner);
       }()
                               : nullptr},
      {"toast", base::toJson(toastText)},
      // Its end on the client's clock and whether it is the one message of priority (hud.ts scriptHalted: a halted
      // script, 5 s, not replaced by a plain message; --c-bad in the tokens). Nothing shown: 0 and false.
      {"toastUntil", toastText.empty() ? 0 : (*message)->until},
      {"toastBad", !toastText.empty() && (*message)->priority >= 1},
      {"killFeed", feed.map([&](base::Ref<InterfaceFeed> f) {
         const auto line = plain(f->line).asObject();
         line.set("until", f->until);
         return base::Json(line);
       })},
      {"scoreboard", scoreboard ? plain(base::toJson(scoreboardModel(view, start->roster, visuals))) : nullptr},
      {"result", m->ended ? base::Json(Json{{"model", plain(base::toJson(resultModel(view)))},
                                            {"board", plain(base::toJson(scoreboardModel(view, start->roster, visuals)))}})
                          : nullptr},
      {"minimap", minimap},
      {"recap", recap && recapOffline ? base::Json(Json{{"killer", recap->killer}, {"model", recap->model}}) : nullptr},
      {"bar", plain(base::toJson(bar))},
      {"numbers", hudNumbers},
      {"controls", plain(base::toJson(controlsModel(keyLabel)))},
      {"cursor", m->aMode                                                                                          ? "AttackMove"
                 : fr->aim                                                                                         ? "Aim"
                 : fr->hovered && base::str(fr->hovered->team) != base::str(view->team) && fr->hovered->attackable ? "Attack"
                                                                                                                   : "None"},
      {"shopKey", keyLabel("shop")},
      {"affordable", affordable},
      {"guides", m->guides ? m->guides->frame(view->self, base::make<Point>({.x = m->predictor->visualX(), .y = m->predictor->visualY()}), fieldOpen,
                                              previewSlot, [&](std::string action) { return keyLabel(action); })
                           : base::Array<base::Json>{}},
      {"cutIn", cutInShown ? base::Json(Json{{"shown", true},
                                             {"full", cutInShown->full},
                                             {"figure", cutInShown->figure},
                                             {"tag", cutInShown->tag},
                                             {"title", cutInShown->title},
                                             {"relation", "Self"},
                                             {"since", cutInShown->since}})
                           : nullptr}};
  const auto editor =
      shopOpen ? this->editor->frame(now)->editor : Json{{"view", "Sheet"}, {"programs", base::JsonArray{}}, {"canAdd", false}, {"draft", nullptr}};
  // The neutral camps as the team remembers them (entities.h Camp; objectiveLayer.ts draws a camp that waits for
  // its first spawn like a cleared one, with the time it comes).
  const auto camps = worldState->camps.map([&](base::Ref<CampState> c, double index) {
    const auto placed = start->map->camps.get(index);
    return Json{{"id", c->id},
                {"type", c->type},
                {"buff", placed && placed->buff.has() ? *placed->buff : ""},
                {"pos", Json{{"x", base::inexact::fround(c->x)}, {"y", base::inexact::fround(c->y)}}},
                {"state", c->phase == CampPhase::up || c->phase == CampPhase::fighting ? "Up"
                          : c->phase == CampPhase::unknown                             ? "Unknown"
                                                                                       : "Cleared"},
                {"respawnAt",
                 (c->phase == CampPhase::cleared || c->phase == CampPhase::waiting) && c->respawnTick.has() ? *c->respawnTick / start->tickRate : 0}};
  });
  return base::make<InterfaceFrameResult>(
      {.hud = hud, .shop = shop, .editor = editor, .audio = plain(base::toJson(audio->frame(now))).asObject(), .camps = camps});
}

/** recap.ts record and update. */
void Interface::recapStep(base::Ref<sim::PlayerView> view, base::Ref<sim::PlayerView> shown, double selfId) {
  if (view != recapSeen) {
    recapSeen = view;
    const auto events = view->events;
    if (recapWasAlive || view->self->alive ||
        events.some([&](sim::ViewEvent ev) { return ev.is<sim::ViewEventDamage>() && ev.as<sim::ViewEventDamage>()->target == selfId; })) {
      const auto previous = view->self->alive && !recapWasAlive ? base::Array<base::Ref<Hit>>{} : hits;
      hits = recentHits(previous, view, start->roster, events, start->tickRate);
    }
    recapWasAlive = view->self->alive;
  }
  const auto killer = this->killer;
  if (!shown->self->alive && !recapOffline) {
    recapOffline = true;
    recap = base::make<InterfaceRecap>(
        {.killer = killer.orElse(""), .rows = hits.slice(), .model = plain(base::toJson(recapModel(hits, shown->tick, start->tickRate)))});
    return;
  }
  if (shown->self->alive && recapOffline) {
    recapOffline = false;
    return;
  }
  if (!recapOffline || !recap) return;
  if (!killer.orElse("").empty() && recap->killer.empty()) recap->killer = *killer;
  // A drawn death can lead the last view that carries its damage events.
  if (!recapWasAlive && hits.at(-1) != recap->rows.at(-1)) {
    recap->rows = hits.slice();
    if (!recap->model.isNull()) recap->model = plain(base::toJson(recapModel(hits, shown->tick, start->tickRate)));
  }
}

}  // namespace cl::client
