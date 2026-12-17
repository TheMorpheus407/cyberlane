// Build-order presets: the library as values, the order being edited, and what the menu tile shows.
#include "base/test.h"

#include "client/presets/entries.h"
#include "client/presets/library.h"
#include "client/presets/menuModel.h"
#include "client/presets/orderModel.h"
#include "protocol/presets.h"
#include "sim/pricing/preview.h"
#include "tests/sim/helpers.h"

namespace cl::client {

static base::Ref<protocol::PresetLibrary> library();

static base::Ref<sim::MatchContext> ctx() {
  static thread_local const auto value = sim::scene()->ctx;
  return value;
}

static base::Ref<sim::Preview> preview() {
  static thread_local const auto value = sim::createPreview(ctx()->balance, ctx()->pricingData, ctx()->windowTicks, ctx()->teamSize);
  return value;
}

static base::Ref<protocol::PresetLibrary> EMPTY() {
  static thread_local const auto value = base::make<protocol::PresetLibrary>({.version = protocol::PRESET_FORMAT, .presets = {}, .chosen = {}});
  return value;
}

static std::string label(std::string figure) {
  return base::toUpperCase(figure);
}

static base::Ref<protocol::PresetLibrary> library() {
  const auto carry = base::make<protocol::BuildPreset>(*draftPreset(EMPTY(), base::none, 1));
  carry->name = "Carry";
  carry->steps = {"stat:weapon:up"};
  auto lib = savePreset(EMPTY(), carry);
  const auto lux = base::make<protocol::BuildPreset>(*draftPreset(lib, "lux", 1));
  lux->name = "Lux burst";
  lux->steps = {"add:needle", "stat:compute:up"};
  lib = savePreset(lib, lux);
  return lib;
}

CL_TEST("library: saved, renamed, duplicated and deleted presets stay a library the server accepts") {
  auto lib = library();
  test::deepEqual(lib->presets.map([](base::Ref<protocol::BuildPreset> p) { return base::JsonArray{p->name, base::toJson(p->figure)}; }),
                  base::JsonArray{base::JsonArray{"Carry", nullptr}, base::JsonArray{"Lux burst", "lux"}});
  test::notEqual(lib->presets[0]->id, lib->presets[1]->id);
  const auto longName = base::make<protocol::BuildPreset>(*lib->presets[0]);
  longName->name = base::cat("  ", base::repeat("x", 60), "  ");
  lib = savePreset(lib, longName);
  test::equal(base::length(lib->presets[0]->name), protocol::PRESET_LIMITS()->nameLength);
  const auto blankName = base::make<protocol::BuildPreset>(*lib->presets[0]);
  blankName->name = "  ";
  lib = savePreset(lib, blankName);
  test::equal(lib->presets[0]->name, "Build order", "an empty name falls back to the default");
  lib = duplicatePreset(lib, lib->presets[1]->id, 1);
  test::deepEqual(lib->presets.map([](base::Ref<protocol::BuildPreset> p) { return p->name; }),
                  base::Array<std::string>{"Build order", "Lux burst", "Lux burst copy"});
  test::deepEqual(lib->presets[2]->steps, lib->presets[1]->steps);
  test::equal(base::Set<std::string>::from(lib->presets.map([](base::Ref<protocol::BuildPreset> p) { return p->id; })).size(), 3);
  test::deepEqual(protocol::checkPresetLibrary(base::toJson(base::deepClone(lib))), lib);
  lib = deletePreset(lib, lib->presets[1]->id);
  test::deepEqual(lib->presets.map([](base::Ref<protocol::BuildPreset> p) { return p->name; }),
                  base::Array<std::string>{"Build order", "Lux burst copy"});
}

CL_TEST("library: one preset is in force per Operative, and only one that fits it") {
  auto lib = library();
  const auto carry = lib->presets[0];
  const auto lux = lib->presets[1];
  test::deepEqual(presetsFor(lib, "sudo").map([](base::Ref<protocol::BuildPreset> p) { return p->name; }), base::Array<std::string>{"Carry"});
  test::deepEqual(presetsFor(lib, "lux").map([](base::Ref<protocol::BuildPreset> p) { return p->name; }),
                  base::Array<std::string>{"Carry", "Lux burst"});
  test::equal(chosenFor(lib, "lux"), base::none);
  lib = choosePreset(lib, "lux", lux->id);
  lib = choosePreset(lib, "sudo", lux->id);
  lib = choosePreset(lib, "hush", carry->id);
  test::deepEqual(lib->chosen, base::Record<std::string>{{"lux", lux->id}, {"hush", carry->id}},
                  "a preset made for another Operative cannot be chosen");
  const auto chosen = chosenFor(lib, "lux");
  test::equal(chosen ? base::Opt<std::string>(chosen->name) : base::none, "Lux burst");
  test::equal(chosenFor(lib, base::none), base::none);
  // Making the chosen preset another Operative's, or deleting it, ends the choice.
  const auto copy = base::make<protocol::BuildPreset>(*carry);
  copy->figure = "sudo";
  test::deepEqual(savePreset(lib, copy)->chosen, base::Record<std::string>{{"lux", lux->id}});
  test::deepEqual(deletePreset(lib, lux->id)->chosen, base::Record<std::string>{{"hush", carry->id}});
  test::deepEqual(choosePreset(lib, "lux", base::none)->chosen, base::Record<std::string>{{"hush", carry->id}});
}

CL_TEST("library: at sign-in the account's presets win and the guest's own are added") {
  const auto account = library();
  const auto guest = savePreset(
      savePreset(EMPTY(), base::make<protocol::BuildPreset>({.id = account->presets[0]->id, .name = "Clash", .figure = base::none, .steps = {}})),
      base::make<protocol::BuildPreset>({.id = "guest1", .name = "Guest made", .figure = base::none, .steps = {"stat:weapon:up"}}));
  const auto merged =
      mergeLibraries(choosePreset(account, "lux", account->presets[1]->id), choosePreset(choosePreset(guest, "lux", "guest1"), "sudo", "guest1"));
  test::deepEqual(merged->library->presets.map([](base::Ref<protocol::BuildPreset> p) { return p->name; }),
                  base::Array<std::string>{"Carry", "Lux burst", "Guest made"});
  test::equal(merged->added, 1);
  test::deepEqual(merged->library->chosen, base::Record<std::string>{{"lux", account->presets[1]->id}, {"sudo", "guest1"}});
  test::equal(mergeLibraries(account, EMPTY())->added, 0);
}

CL_TEST("order: the list replays from the empty build with running costs; entries that do not fit stay, marked") {
  const auto order = replayOrder(stepFinderOf(preview()), {"stat:weapon:up", "add:needle", "stat:weapon:up", "stat:gone:up", "stat:integrity:down"});
  test::deepEqual(order->steps, base::Array<std::string>{"stat:weapon:up", "add:needle", "stat:weapon:up", "stat:gone:up", "stat:integrity:down"});
  test::equal(order->problems, 2);
  test::deepEqual(order->entries.map([](base::Ref<OrderEntry> e) { return e->problem != base::none; }),
                  base::Array<bool>{false, false, false, true, true});
  test::equal(order->build->augments.get("weapon"), 2);
  test::deepEqual(order->entries.map([](base::Ref<OrderEntry> e) { return e->adds; }), base::JsonArray{nullptr, "needle", nullptr, nullptr, nullptr});
  test::equal(order->entries[2]->total, order->entries.reduce([](double sum, base::Ref<OrderEntry> e) { return sum + e->cost; }, 0.0));
  test::equal(order->entries[2]->total, preview()->price(base::toJson(order->build)) -
                                            preview()->price(base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}}));
  test::equal(stepIdOf(base::make<StepIdOfOffer>({.id = "needle", .kind = sim::StepKind::programAdd})), "add:needle");
  test::equal(stepIdOf(base::make<StepIdOfOffer>({.id = "stat:weapon:up", .kind = sim::StepKind::stat})), "stat:weapon:up");
}

CL_TEST("order: taking back removes the entry and what depended on it") {
  const auto withNeedle = replayOrder(stepFinderOf(preview()), {"add:needle"});
  const auto catalogue = preview()->programCatalogue(withNeedle->build, "needle");
  const auto up = catalogue ? catalogue->steps.find([](base::Ref<sim::CatalogueStep> s) {
    return s->direction == sim::StepDirection::up && s->kind == sim::StepKind::param;
  })
                            : base::none;
  test::ok(up);
  const auto order = replayOrder(stepFinderOf(preview()), {"stat:weapon:up", "add:needle", up->id, "stat:weapon:up", up->id});
  test::equal(order->steps.length(), 5);
  // A stat's minus takes the last such step out.
  const auto minus = takeBack(stepFinderOf(preview()), order, "stat:weapon:down");
  test::deepEqual(minus ? base::Opt<base::Array<std::string>>(minus->steps) : base::none,
                  base::Array<std::string>{"stat:weapon:up", "add:needle", up->id, up->id});
  // Removing the Program takes its purchase and its upgrades out.
  const auto removed = takeBack(stepFinderOf(preview()), order, "remove:needle");
  test::deepEqual(removed ? base::Opt<base::Array<std::string>>(removed->steps) : base::none,
                  base::Array<std::string>{"stat:weapon:up", "stat:weapon:up"});
  // Removing the purchase entry from the list drops the upgrades that no longer resolve.
  test::deepEqual(removeEntry(stepFinderOf(preview()), order, 1)->steps, base::Array<std::string>{"stat:weapon:up", "stat:weapon:up"});
  test::equal(takeBack(stepFinderOf(preview()), order, "stat:integrity:down"), base::none, "nothing of that kind was bought");
  test::equal(takeBack(stepFinderOf(preview()), order, "remove:ghost"), base::none);
}

CL_TEST("menu: the tile names the preset in force for the picked Operative and offers the fitting ones") {
  const auto lib = library();
  const auto off = presetMenuModel(lib, "lux", label, SyncState::local);
  test::equal(off->note, "LUX: auto-buy off");
  test::deepEqual(
      off->choice ? base::Opt<base::Array<std::string>>(off->choice->options.map([](base::Ref<PresetMenuModelChoiceOptions> o) { return o->label; }))
                  : base::none,
      base::Array<std::string>{"Off: buy by hand", "Carry", "Lux burst"});
  test::equal(off->choice ? base::Opt<std::string>(off->choice->selected) : base::none, "");
  // The native game keeps them in its user folder (the browser said "this browser").
  test::match(off->storage, "this computer");
  const auto on = presetMenuModel(choosePreset(lib, "lux", lib->presets[1]->id), "lux", label, SyncState::account);
  test::equal(on->note, "LUX: Lux burst");
  test::deepEqual(
      on->rows.map([](base::Ref<PresetRow> r) { return base::JsonArray{r->name, r->scope, r->entries, r->active}; }),
      base::JsonArray{base::JsonArray{"Carry", "Any Operative", "1 entry", false}, base::JsonArray{"Lux burst", "LUX", "2 entries", true}});
  test::match(on->storage, "account");
  test::equal(presetMenuModel(lib, base::none, label, SyncState::local)->choice, base::none);
  test::equal(presetMenuModel(EMPTY(), "lux", label, SyncState::local)->note, "");
  auto full = EMPTY();
  for (double i = 0; i < protocol::PRESET_LIMITS()->presets; i++) full = savePreset(full, draftPreset(full, base::none, i));
  test::equal(presetMenuModel(full, "lux", label, SyncState::local)->canAdd, false);
}

}  // namespace cl::client
