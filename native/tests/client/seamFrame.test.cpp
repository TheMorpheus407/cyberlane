// The mapping from the client's JSON frame to the seam's view, against twenty-two frames of the reference client
// (native/tests/client/tapes/skirmish.frames.jsonl: one situation of the recorded skirmish per line). Every frame
// is filled; per situation the test names what the view must hold: the match parts field for field, the interface
// parts as the browser's views word them.
#include "client/seam/seamFrame.h"

#include <cmath>
#include <cstddef>
#include <string>
#include <variant>
#include <vector>

#include "base/base.h"
#include "base/test.h"
#include "tests/client/seamTapeFile.h"

namespace cl::client {

namespace {

struct Sample {
  std::string what;
  base::Json frame;
};

const std::vector<Sample>& samples() {
  static const std::vector<Sample> all = [] {
    std::vector<Sample> out;
    const base::Array<std::string> lines = base::split(base::readTextFile(tapeFile("skirmish.frames.jsonl")), "\n");
    const auto n = static_cast<std::size_t>(lines.length());
    for (std::size_t i = 0; i < n; ++i) {
      const std::string line = lines[static_cast<double>(i)];
      if (line.empty()) continue;
      const base::Json entry = base::Json::parse(line);
      out.push_back(Sample{entry["what"].asString(), entry["frame"]});
    }
    return out;
  }();
  return all;
}

/** The frame of a situation; an unknown name ends the test. */
base::Json sample(const std::string& what) {
  for (const Sample& s : samples()) {
    if (s.what == what) return s.frame;
  }
  test::ok(false, "no sample frame named " + what);
  return base::Json();
}

/** How many entries the list `key` of the JSON frame has; 0 for a frame without it. */
double listed(const base::Json& frame, const char* key) {
  const base::Json part = frame[key];
  return part.isArray() ? part.asArray().length() : 0;
}

template <class T>
double countOf(view::List<T> list) {
  return static_cast<double>(list.size());
}

bool near(double a, double b) {
  return std::fabs(a - b) < 1e-4;
}

bool near(float a, double b) {
  return near(static_cast<double>(a), b);
}

view::Screen screenOf(const std::string& name) {
  if (name == "Home") return view::Screen::Home;
  if (name == "Room") return view::Screen::Room;
  if (name == "Loading") return view::Screen::Loading;
  if (name == "Match") return view::Screen::Match;
  if (name == "Result") return view::Screen::Result;
  return view::Screen::Boot;
}

}  // namespace

CL_TEST("seam frame: every sample fills, and the lists are as long as the JSON's") {
  SeamFrame seam;
  test::equal(static_cast<double>(samples().size()), 22.0, "twenty-two situations");
  for (const Sample& s : samples()) {
    const view::Frame& frame = seam.fill(s.frame);
    test::ok(&frame == &seam.last(), s.what + ": last() is the frame fill returned");
    test::ok(frame.screen == screenOf(s.frame["screen"].asString()), s.what + ": screen");
    test::equal(countOf(frame.players), listed(s.frame, "players"), s.what + ": players");
    test::equal(countOf(frame.entities), listed(s.frame, "entities"), s.what + ": entities");
    test::equal(countOf(frame.structures), listed(s.frame, "structures"), s.what + ": structures");
    test::equal(countOf(frame.zones), listed(s.frame, "zones"), s.what + ": zones");
    test::equal(countOf(frame.objectives), listed(s.frame, "objectives"), s.what + ": objectives");
    test::equal(countOf(frame.events), listed(s.frame, "events"), s.what + ": events");
    for (const view::Entity& e : frame.entities) test::ok(frame.find(e.id) == &e, s.what + ": every entity is found by its id");
    if (s.frame["self"].isObject()) {
      // The reference lists the own body while it is alive, and for a while after its fall with the action Dead.
      const view::Entity* own = frame.find(frame.self.entity);
      if (frame.self.alive) test::ok(own != nullptr, s.what + ": the own entity is in the list while alive");
      if (own != nullptr && !frame.self.alive) test::ok(own->action.kind == view::ActionKind::Dead, s.what + ": a fallen own body is listed as Dead");
      if (own != nullptr) test::ok(own->relation == view::Relation::Self, s.what + ": and stands as Self");
    } else {
      test::equal(frame.self.entity, view::kNoEntity, s.what + ": no own entity outside a match");
      test::ok(frame.find(11) == nullptr, s.what + ": nothing to find");
    }
  }
}

CL_TEST("seam frame: Boot and Home hold no match and the home model") {
  SeamFrame seam;
  const view::Frame& boot = seam.fill(sample("screen:Boot"));
  test::ok(boot.screen == view::Screen::Boot);
  test::equal(boot.connected, false);
  test::ok(boot.home.connection == view::Connection::Connecting);
  test::equal(boot.home.canPlay, false, "no quick match before the server named its modes");
  test::equal(boot.orders.note, "0 saved");
  test::equal(boot.orderEditor.open, false);
  test::equal(boot.shop.open, false);
  test::equal(boot.now, 0.0);

  const view::Frame& home = seam.fill(sample("screen:Home"));
  test::ok(home.screen == view::Screen::Home);
  test::equal(home.connected, true);
  test::ok(home.home.connection == view::Connection::Online);
  test::equal(home.home.name, "Player");
  test::equal(home.home.identity, "guest");
  test::equal(home.home.nameLocked, false);
  test::equal(countOf(home.home.modes), 4.0);
  test::equal(home.home.modes[0].id, "4v4");
  test::equal(home.home.modes[0].label, "4 vs 4");
  test::equal(home.home.modes[0].selected, true);
  test::equal(home.home.modes[1].selected, false);
  test::equal(home.home.canPlay, true);
  test::equal(home.orders.canAdd, true);
  test::ok(!home.orders.intro.empty());
}

CL_TEST("seam frame: the build-order editor shows the sheet with endless Credits") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("orderEditor"));
  test::equal(f.orderEditor.open, true);
  test::equal(f.orderEditor.name, "Build order");
  test::equal(countOf(f.orderEditor.figures), 11.0);
  test::equal(f.orderEditor.figures[0].label, "Any Operative");
  test::equal(f.orderEditor.figures[0].selected, true);
  test::equal(f.orderEditor.figures[1].id, "lux");
  test::equal(f.orderEditor.footer, "0 entries · 0 CR");
  test::equal(f.shop.open, true);
  test::equal(f.shop.canShop, true);
  test::equal(f.shop.access, "Endless Credits");
  test::ok(f.shop.view == view::ShopView::Sheet);
  test::equal(f.shop.hero.credits, "1,000,000,000");

  // Body: four groups, open, with 8 + 7 + 2 + 6 stats.
  test::equal(countOf(f.shop.body), 27.0);
  const view::ShopRow& group = f.shop.body[0];
  test::ok(group.kind == view::RowKind::GroupHeader);
  test::equal(group.key, "group:offence");
  test::equal(group.name, "Offence");
  test::equal(group.tag, "8");
  test::equal(group.expanded, true);
  test::equal(group.navigable, true);
  const view::ShopRow& weapon = f.shop.body[1];
  test::ok(weapon.kind == view::RowKind::Stat);
  test::equal(weapon.key, "stat:weapon");
  test::equal(weapon.name, "Weapon power");
  test::equal(weapon.level, "Lv 0");
  test::equal(weapon.now, "50");
  test::equal(weapon.next, "65");
  test::equal(weapon.price, "484");
  test::ok(weapon.priceLook == view::ShopRow::PriceLook::Coin);
  test::equal(weapon.priceDimmed, false);
  test::equal(weapon.tip, "Weapon power (+15/lv · no level cap)");
  test::equal(weapon.pips.total, 5);
  test::equal(weapon.pips.filled, 0);
  test::equal(weapon.up.exists, true);
  test::ok(near(weapon.up.price, 484));
  test::equal(weapon.up.lock, "");
  test::equal(weapon.up.tip, "Weapon power · 50 → 65 · 484 CR");
  test::equal(weapon.down.exists, false);
  test::equal(weapon.inspector.title, "Weapon power");
  test::equal(weapon.inspector.badge, "Lv 0");
  test::ok(!weapon.inspector.summary.empty());
  test::ok(f.shop.body[9].kind == view::RowKind::GroupHeader, "the second group follows the eight stats of the first");
  test::equal(f.shop.body[9].key, "group:defence");

  // Programs: four empty slots and the Uplink.
  test::equal(countOf(f.shop.programs), 5.0);
  const view::ShopRow& slot = f.shop.programs[0];
  test::ok(slot.kind == view::RowKind::EmptySlot);
  test::equal(slot.key, "slot:0");
  test::equal(slot.hotkey, "Q");
  test::equal(slot.name, "Empty slot");
  test::equal(slot.sub, "Click + to install");
  test::equal(slot.price, "106");
  test::equal(slot.up.exists, true);
  test::equal(slot.up.tip, "Choose starter for Q");
  test::equal(slot.expandable, true);
  test::equal(slot.expanded, false);
  const view::ShopRow& innate = f.shop.programs[4];
  test::ok(innate.kind == view::RowKind::Innate);
  test::equal(innate.hotkey, "T");
  test::equal(innate.name, "Uplink");
  test::equal(innate.tag, "Innate");

  // Passives: nothing equipped, the toggle of the add drawer.
  test::equal(countOf(f.shop.passives), 1.0);
  test::ok(f.shop.passives[0].kind == view::RowKind::Actions);
  test::equal(f.shop.passives[0].key, "passive-add-toggle");
  test::equal(f.shop.passives[0].depth, 0);
  test::equal(countOf(f.shop.passives[0].choices), 1.0);
  test::equal(f.shop.passives[0].choices[0].label, "+ add passive (18)");
  test::equal(f.shop.passives[0].choices[0].id, "passive-add-toggle");

  // The samples "shop" and "shopBusy" were taken with this editor open too.
  for (const char* what : {"shop", "shopBusy"}) {
    const view::Frame& again = seam.fill(sample(what));
    test::equal(again.shop.open, true, what);
    test::equal(countOf(again.shop.body), 27.0, what);
    test::ok(again.shop.checkout.phase == view::CheckoutPhase::Idle, what);
  }
}

CL_TEST("seam frame: the room with its seats, levels and the figure choice") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("screen:Room"));
  test::ok(f.screen == view::Screen::Room);
  test::equal(f.room.heading, "ROOM");
  test::equal(f.room.context, "Host: Tape");
  test::equal(f.room.canConfigure, true);
  test::equal(f.room.canStart, true);
  test::equal(f.room.seated, true);
  test::equal(f.room.queue, false);
  test::equal(countOf(f.room.teams), 2.0);
  test::equal(f.room.teams[0].name, "Magenta");
  test::ok(f.room.teams[1].team == view::Team::B);
  test::equal(f.room.teams[1].count, "0/4");
  test::equal(countOf(f.room.teams[0].seats), 4.0);
  const view::RoomSeat& own = f.room.teams[0].seats[0];
  test::equal(own.own, true);
  test::equal(own.name, "Tape");
  test::equal(own.figure, "lux");
  test::equal(own.bot, false);
  test::equal(own.empty, false);
  const view::RoomSeat& bot = f.room.teams[0].seats[1];
  test::equal(bot.id, 1);
  test::equal(bot.bot, true);
  test::equal(bot.canSit, true);
  test::equal(countOf(f.room.levels), 4.0);
  test::equal(f.room.levels[3].id, "full");
  test::equal(f.room.levels[3].selected, true);
  test::equal(f.room.levels[0].selected, false);
  test::equal(countOf(f.room.bots), 2.0);
  test::equal(f.room.bots[0].id, "programs");
  test::equal(f.room.bots[0].label, "Program bots");
  test::equal(f.room.bots[0].selected, true);
  test::equal(f.room.bots[1].id, "default");
  test::equal(f.room.bots[1].label, "Augment bots");
  test::equal(f.room.bots[1].selected, false);
  test::equal(f.room.levelBadge, "Fully scripted");
  test::equal(f.room.setupSummary, "4 vs 4 · District · Bots with Programs");
  test::equal(f.room.picker.heading, "Choose your operative");
  test::equal(f.room.picker.enabled, true);
  test::equal(f.room.picker.featured, "lux");
  test::equal(f.room.picker.featuredChosen, true);
  test::equal(countOf(f.room.picker.figures), 10.0);
  test::equal(f.room.picker.figures[0].label, "LUX");
  test::equal(f.room.picker.figures[0].selected, true);
  test::equal(countOf(f.room.picker.figures[1].others), 1.0);
  test::equal(f.room.picker.figures[1].others[0].name, "bot burst");
  test::equal(f.room.picker.figures[1].others[0].human, false);
  test::equal(f.room.error, "");
}

CL_TEST("seam frame: a start the server refuses is said in the room") {
  // The session keeps its one status line (lobby.ts) with the home part of the frame, also while a room is shown.
  const base::JsonObject frame = sample("screen:Room").asObject().clone();
  const base::JsonObject home = frame["home"].asObject().clone();
  home.set("error", "Take a seat before you start.");
  frame.set("home", home);
  SeamFrame seam;
  const view::Frame& f = seam.fill(frame);
  test::ok(f.screen == view::Screen::Room);
  test::equal(f.room.error, "Take a seat before you start.");
  test::equal(f.room.canStart, true);
}

CL_TEST("seam frame: loading brings the match, the own Operative and the HUD's models") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("screen:Loading"));
  test::ok(f.screen == view::Screen::Loading);
  test::ok(near(f.now, -0.15));
  test::equal(f.tick, -5);
  test::equal(f.map.id, "district");
  test::equal(f.map.mode, "4v4");
  test::ok(near(f.map.width, 240));
  test::equal(f.map.viewerIsB, false);
  test::ok(f.world == nullptr, "the world is laid out elsewhere");

  test::equal(f.players[0].name, "Tape");
  test::equal(f.players[0].figure, "lux");
  test::ok(f.players[0].relation == view::Relation::Self);
  test::ok(f.players[4].team == view::Team::B);
  test::ok(f.players[4].relation == view::Relation::Enemy);
  test::equal(f.players[4].bot, true);
  test::equal(f.players[4].entity, 15);

  test::ok(f.loading.phase == view::LoadingPhase::Loading);
  test::equal(f.loading.mapName, "District");
  test::equal(countOf(f.loading.seats), 8.0);
  test::equal(f.loading.seats[0].own, true);
  test::equal(f.loading.seats[0].label, "0 %");
  test::equal(f.loading.seats[5].bot, true);
  test::equal(f.loading.seats[5].label, "Bot");
  test::ok(f.loading.seats[5].relation == view::Relation::Enemy);
  test::ok(near(f.loading.seats[5].progress, 1));

  // The own Operative.
  test::equal(f.self.entity, 11);
  test::equal(f.self.seat, 0);
  test::ok(f.self.team == view::Team::A);
  test::equal(f.self.alive, true);
  test::ok(near(f.self.integrity.value, 600));
  test::ok(near(f.self.integrity.max, 600));
  test::ok(near(f.self.integrity.ratePerSecond, 2));
  test::ok(near(f.self.bandwidth.max, 300));
  test::ok(near(f.self.credits, 1100));
  test::ok(near(f.self.attackRange, 6));
  test::equal(f.self.inBase, true);
  test::equal(f.self.canShop, true);
  test::ok(f.self.order == view::Order::None);
  test::equal(f.self.targetId, view::kNoEntity);
  test::equal(f.self.aim.shown, false);
  test::equal(f.self.aim.slot, -1);
  test::equal(countOf(f.self.programs), 25.0);
  test::equal(f.self.programs[0].key, "Q");
  test::equal(f.self.programs[0].id, "");
  const view::ProgramSlot& uplink = f.self.programs[24];
  test::equal(uplink.uplink, true);
  test::equal(uplink.id, "uplink");
  test::equal(uplink.key, "T");
  test::equal(uplink.icon, "utility/13");
  test::ok(uplink.lock == view::SlotLock::NoCharge);
  test::ok(uplink.shape == view::AimShape::Self);
  test::equal(uplink.blocked, "noCharge");

  const view::Entity* body = f.find(f.self.entity);
  test::ok(body != nullptr);
  test::ok(body->kind == view::EntityKind::Operative);
  test::equal(body->subtype, "lux");
  test::ok(body->team == view::Team::A);
  test::ok(near(body->pos.x, 12));
  test::ok(near(body->pos.y, 70));
  test::ok(body->action.kind == view::ActionKind::Idle);
  test::equal(body->bar.shown, true);
  test::ok(body->bar.rank == view::BarRank::Own);
  test::equal(body->bar.segments, 6);
  test::equal(body->bar.label, "Tape");
  test::equal(body->ring.shown, true);

  test::equal(f.structures[0].mapId, "A.core");
  test::equal(f.structures[0].kind, "core");
  test::ok(f.structures[0].status == view::StructureStatus::Up);
  test::ok(f.structures[0].relation == view::Relation::Ally);
  test::ok(near(f.structures[0].maxIntegrity, 5000));
  test::equal(f.structures[0].bar.shown, true);
  test::ok(f.objectives[0].type == view::ObjectiveType::Relay);
  test::ok(near(f.objectives[0].captureRadius, 6));
  test::ok(f.objectives[1].type == view::ObjectiveType::Wrecker);
  test::equal(f.fog.cols, 240);
  test::equal(f.fog.rows, 150);
  test::equal(static_cast<double>(f.fog.revision), 1.0);

  // The HUD.
  test::equal(f.hud.clock, "00:00");
  test::equal(f.hud.panel.figure, "lux");
  test::equal(countOf(f.hud.panel.meters), 3.0);
  test::equal(f.hud.panel.meters[0].label, "Integrity");
  test::equal(f.hud.panel.meters[0].value, "600 / 600");
  test::ok(near(f.hud.panel.meters[0].fill, 1));
  test::equal(f.hud.panel.credits, "1,100");
  test::equal(countOf(f.hud.panel.stats), 6.0);
  test::equal(f.hud.panel.stats[1].value, "1.00");
  test::equal(f.hud.panel.stats[1].label, "Basic attacks per second");
  test::equal(f.hud.panel.respawn, "");
  test::equal(f.hud.own.name, "Allies");
  test::ok(f.hud.own.relation == view::Relation::Ally);
  test::equal(countOf(f.hud.own.players), 4.0);
  test::equal(f.hud.own.players[0].own, true);
  test::ok(f.hud.own.players[0].state == view::SeatState::Alive);
  test::equal(f.hud.own.players[0].tip, "Tape · alive");
  test::equal(countOf(f.hud.own.lanes), 3.0);
  test::ok(f.hud.own.lanes[0].structures[0].state == view::PipState::Shielded);
  test::equal(f.hud.own.lanes[0].structures[0].tip, "Core · shielded");
  test::ok(near(f.hud.own.lanes[0].structures[0].health, 1));
  test::ok(f.hud.own.lanes[1].structures[1].state == view::PipState::Up);
  test::equal(f.hud.other.name, "Rivals");
  test::ok(f.hud.other.relation == view::Relation::Enemy);
  test::equal(f.hud.toast.shown, true);
  test::equal(f.hud.toast.text, "Build order Tape order: auto-buy is on (pause it in the shop)");
  test::equal(countOf(f.hud.controls), 16.0);
  test::equal(f.hud.controls[0].keys, "Right click");
  test::equal(f.hud.controls[0].text, "Move or attack a target");
  // Ten structures, the Relay and the Wrecker, three Operatives in sight, the own.
  test::equal(countOf(f.hud.minimap.blips), 16.0);
  test::ok(f.hud.minimap.blips[0].kind == view::BlipKind::Structure);
  test::equal(f.hud.minimap.blips[0].structure, "core");
  test::ok(f.hud.minimap.blips[0].relation == view::Relation::Ally);
  test::ok(f.hud.minimap.blips[10].kind == view::BlipKind::Relay);
  test::equal(f.hud.minimap.blips[10].timer, "2:00");
  test::ok(f.hud.minimap.blips[11].kind == view::BlipKind::Wrecker);
  test::ok(f.hud.minimap.blips[15].kind == view::BlipKind::Self);
  test::ok(f.hud.cursor == view::Hud::Cursor::None);

  // The sound.
  test::equal(countOf(f.audio.sounds), 1.0);
  test::equal(f.audio.sounds[0].id, "match_start_horn");
  test::ok(f.audio.sounds[0].bus == view::Bus::Protected);
  test::ok(f.audio.sounds[0].subBus == view::SubBus::None);
  test::equal(f.audio.sounds[0].priority, 10);
  test::ok(near(f.audio.sounds[0].gain, 0.95));
  test::equal(f.audio.sounds[0].positional, false);

  const view::Frame& match = seam.fill(sample("screen:Match"));
  test::ok(match.screen == view::Screen::Match);
  test::ok(match.loading.phase == view::LoadingPhase::Go);
  test::equal(match.shop.open, false);
  test::equal(match.shop.affordable, true);
  test::equal(match.shop.autoBuy, "Auto-buy 0/2 · pause");
  test::equal(match.hud.toast.shown, false);
}

CL_TEST("seam frame: the shop after a purchase, an equipped Program and what Credits allow") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("shopProgram"));
  test::equal(f.shop.open, true);
  test::ok(f.shop.view == view::ShopView::Sheet);
  test::equal(f.shop.access, "Shop open");
  test::equal(f.shop.hero.credits, "16");
  test::equal(f.shop.hero.figure, "lux");
  test::ok(near(f.shop.hero.artScale, 1));
  test::equal(f.shop.hero.chassis, "");
  test::ok(f.shop.checkout.phase == view::CheckoutPhase::Idle);
  test::equal(f.shop.checkout.message, "Holo Brush installed on Q · 395 CR");
  test::equal(f.shop.checkout.bad, false);
  test::equal(f.shop.autoBuy, "Auto-buy 1/2 · pause");
  test::equal(f.shop.autoBuyPaused, false);
  test::equal(f.shop.autoBuyTip, "Build order Tape order: the next entries are bought whenever you can pay for them here");

  test::equal(countOf(f.events), 1.0);
  const view::Purchase* bought = std::get_if<view::Purchase>(&f.events[0].beat);
  test::ok(bought != nullptr, "the beat is a Purchase");
  test::ok(near(bought->cost, 395));
  test::ok(near(f.events[0].at, 1.6));
  test::equal(f.events[0].tick, 48);

  const view::ShopRow& brush = f.shop.programs[0];
  test::ok(brush.kind == view::RowKind::Equipped);
  test::equal(brush.key, "slot:0");
  test::equal(brush.hotkey, "Q");
  test::equal(brush.name, "Holo Brush");
  test::equal(brush.level, "Lv 1");
  test::equal(brush.sub, "2");
  test::equal(brush.pips.total, 4);
  test::equal(brush.pips.filled, 1);
  test::equal(brush.price, "12");
  test::equal(brush.priceDimmed, false);
  test::equal(brush.up.tip, "Holo Brush · Charges (2 → 3) · 12 CR");
  test::equal(brush.down.exists, true);
  test::equal(brush.down.sells, true);
  test::ok(near(brush.down.price, 395));
  test::equal(brush.down.tip, "Sell Holo Brush · +395 CR");
  test::equal(brush.down.pop, "Refund 395");
  test::equal(brush.expandable, true);
  test::equal(brush.expanded, false);
  test::equal(brush.inspector.title, "Holo Brush");
  test::equal(brush.inspector.badge, "Slot Q");
  test::ok(f.shop.programs[1].kind == view::RowKind::EmptySlot, "a closed Program has no rows under it");

  const view::ShopRow& empty = f.shop.programs[1];
  test::equal(empty.hotkey, "W");
  test::equal(empty.price, "95");
  test::equal(empty.priceDimmed, true);
  test::ok(near(empty.up.missing, 79));
  test::equal(empty.up.lock, "Need 79 CR");
  test::equal(empty.up.tip, "Choose starter for W · Need 79 CR");

  const view::ShopRow& weapon = f.shop.body[1];
  test::equal(weapon.level, "Lv 1");
  test::equal(weapon.pips.filled, 1);
  test::equal(weapon.price, "533");
  test::equal(weapon.priceDimmed, true);
  test::equal(weapon.up.lock, "Need 517 CR");
  test::ok(near(weapon.up.missing, 517));
  test::equal(weapon.up.tip, "Weapon power · 65 → 80 · 533 CR · Need 517 CR");
  test::equal(weapon.down.exists, true);
  test::ok(near(weapon.down.price, 532));
  test::equal(weapon.down.tip, "Sell Weapon power · 65 → 50 · +532 CR");
  test::equal(weapon.down.pop, "Refund 532");
  test::equal(weapon.down.sells, false);

  // The action bar's slot takes key, icon and wording from the bar's model.
  const view::ProgramSlot& slot = f.self.programs[0];
  test::equal(slot.id, "brush");
  test::equal(slot.name, "Holo Brush");
  test::equal(slot.key, "Q");
  test::equal(slot.icon, "utility/16");
  test::equal(slot.chargeTime, "22s");
  test::equal(slot.cost, "15 BW");
  test::ok(slot.lock == view::SlotLock::NoCharge);
  test::equal(slot.maxCharges, 2);
  test::ok(near(slot.bandwidthCost, 15));
  test::equal(f.hud.toast.text, "Auto-buy: Weapon power · 533 CR");
  test::equal(f.audio.sounds[0].id, "ui_purchase");
}

/** The row of a panel with this key; an unknown key ends the test. */
static const view::ShopRow& rowOf(view::List<view::ShopRow> rows, const std::string& key) {
  for (const view::ShopRow& r : rows) {
    if (r.key == key) return r;
  }
  test::ok(false, "no shop row " + key);
  static const view::ShopRow none;
  return none;
}

// The icons are the browser's (shop/sheetIcons.ts, sheetControls.ts statIcon and programArt), asked of its own
// functions for the rows of these two frames.
CL_TEST("seam frame: the shop's icons, from the stat atlases, the tiles and each Program's icon") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("shopStarters"));
  test::equal(f.shop.hero.name, "LUX");
  test::equal(f.shop.hero.figure, "lux");
  // Body: a cell of one of the two atlases, or a stat's own tile.
  test::equal(rowOf(f.shop.body, "stat:weapon").icon, "atlas:base:0-0");
  test::equal(rowOf(f.shop.body, "stat:projectileSpeed").icon, "atlas:extra:1-0");
  test::equal(rowOf(f.shop.body, "stat:energy").icon, "atlas:base:2-2");
  test::equal(rowOf(f.shop.body, "stat:chassis").icon, "atlas:extra:0-2");
  test::equal(rowOf(f.shop.body, "stat:critChance").icon, "tile:attack/14");
  test::equal(rowOf(f.shop.body, "stat:lifesteal").icon, "shop:lifesteal");
  test::equal(rowOf(f.shop.body, "stat:rechargeHaste").icon, "shop:rch_time");
  test::equal(rowOf(f.shop.body, "stat:healPower").icon, "tile:control/10");
  test::equal(rowOf(f.shop.body, "stat:weapon").iconTint, "");
  test::equal(rowOf(f.shop.body, "group:offence").icon, "", "a group's head has none");
  for (const view::ShopRow& r : f.shop.body) {
    if (r.kind == view::RowKind::Stat) test::ok(!r.icon.empty(), std::string("stat row with an icon: ") + std::string(r.key));
  }
  // The open starter drawer: family headings, and each starter's icon: its own tile in its damage type's tint, or a
  // dedicated shop tile (by its main block), never tinted.
  test::equal(rowOf(f.shop.programs, "famhead:drawer:starters:damage").icon, "tile:attack/01");
  test::equal(rowOf(f.shop.programs, "famhead:drawer:starters:signature").icon, "shop:revive");
  const view::ShopRow& needle = rowOf(f.shop.programs, "starter:0:needle");
  test::equal(needle.icon, "tile:attack/01");
  test::equal(needle.iconTint, "tech");
  test::equal(rowOf(f.shop.programs, "starter:0:contact").iconTint, "kinetic");
  test::equal(rowOf(f.shop.programs, "starter:0:buffer").icon, "tile:control/11");
  test::equal(rowOf(f.shop.programs, "starter:0:buffer").iconTint, "");
  const view::ShopRow& echo = rowOf(f.shop.programs, "starter:0:echo");
  test::equal(echo.icon, "shop:echo");
  test::equal(echo.iconTint, "");
  test::equal(rowOf(f.shop.programs, "starter:0:revive").icon, "shop:revive");
  int starters = 0;
  for (const view::ShopRow& r : f.shop.programs) {
    if (r.kind != view::RowKind::Starter) continue;
    ++starters;
    test::ok(!r.icon.empty(), std::string("starter with an icon: ") + std::string(r.key));
  }
  test::equal(starters, 48);
  test::equal(rowOf(f.shop.programs, "slot:1").icon, "", "an empty slot shows its plus");
  const view::ShopRow& uplink = rowOf(f.shop.programs, "innate");
  test::equal(uplink.icon, "tile:utility/13");
  test::equal(uplink.iconTint, "");

  // An equipped Program whose main block has a shop tile shows that tile; opened, every row under it has its own.
  const base::Json equippedFrame = base::Json::parse(sample("shopEquipped").stringify());
  const base::Json brushJson = equippedFrame["shop"]["sheet"]["programSlots"][0];
  test::equal(seam.fill(equippedFrame).shop.programs[0].icon, "shop:brush");
  brushJson.asObject().set("expanded", true);
  brushJson.asObject().set("rechargeAddOpen", true);
  const view::Frame& open = seam.fill(equippedFrame);
  const view::ShopRow& brush = rowOf(open.shop.programs, "slot:0");
  test::equal(brush.icon, "shop:brush");
  test::equal(brush.iconTint, "");
  test::equal(rowOf(open.shop.programs, "eff:brush:root.do[0]").icon, "shop:brush");
  const std::string selector = brushJson["selectors"][0]["rowKey"].asString();
  test::equal(rowOf(open.shop.programs, selector).icon, "tile:utility/15");
  const std::string source = brushJson["rechargeSources"][0]["rowKey"].asString();
  test::equal(rowOf(open.shop.programs, source).icon, "shop:rch_time");
  const std::string addHit = brushJson["rechargeChoices"][0]["rowKey"].asString();
  test::equal(rowOf(open.shop.programs, addHit).icon, "tile:utility/14");
  const std::string charges = brushJson["activeRows"][0]["rowKey"].asString();
  test::equal(rowOf(open.shop.programs, charges).icon, "tile:control/09");
  const std::string cost = brushJson["removalRows"][0]["rowKey"].asString();
  test::equal(rowOf(open.shop.programs, cost).icon, "tile:utility/15");
  test::equal(rowOf(open.shop.programs, "innate").icon, "tile:utility/13");

  // The passives' drawer (no recorded frame has it open): a passive shows its own dedicated tile (sheetIcons.ts
  // PASSIVE_TILES), never the image the interface laid under its key, and never tinted.
  const base::Json passiveFrame = base::Json::parse(sample("shopStarters").stringify());
  const base::Json sheet = passiveFrame["shop"]["sheet"];
  sheet.asObject().set("addPassiveOpen", true);
  sheet.asObject().set("passiveGroups", base::Json::parse(R"([
    {"id": "damage", "label": "Damage", "shortLabel": "Damage", "items": [
      {"rowKey": "padd:splitfire", "family": "damage", "mainBlock": "dmg.direct",
       "offer": {"spell": "splitfire", "name": "Split Fire", "price": 900, "facts": []}}]},
    {"id": "signature", "label": "Signature", "shortLabel": "Signature", "items": [
      {"rowKey": "padd:overclock", "family": "signature", "mainBlock": "st.boost",
       "offer": {"spell": "overclock", "name": "Overclock", "price": 700, "facts": []}}]}])"));
  passiveFrame["shop"]["art"].asObject().set("padd:splitfire", base::Json::parse(R"({"set": "attack", "tile": 1, "tint": "kinetic"})"));
  const view::Frame& passives = seam.fill(passiveFrame);
  test::equal(rowOf(passives.shop.passives, "famhead:drawer:passives:damage").icon, "tile:attack/01");
  const view::ShopRow& splitfire = rowOf(passives.shop.passives, "padd:splitfire");
  test::equal(splitfire.icon, "tile:attack/11");
  test::equal(splitfire.iconTint, "");
  test::equal(rowOf(passives.shop.passives, "padd:overclock").icon, "shop:overclock");
}

CL_TEST("seam frame: the scoreboard's rows by relation") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("scoreboard"));
  test::equal(f.hud.scoreboard.shown, true);
  test::equal(f.hud.scoreboard.ended, false);
  test::equal(f.result.shown, false);
  test::equal(countOf(f.hud.scoreboard.rows), 8.0);
  const view::ScoreRow& own = f.hud.scoreboard.rows[0];
  test::equal(own.name, "Tape");
  test::equal(own.figure, "lux");
  test::equal(own.own, true);
  test::ok(own.relation == view::Relation::Ally);
  test::equal(own.kills, 0);
  test::equal(own.lastHits, 0);
  test::equal(own.credits, "7");
  test::equal(own.price, "1,100");
  test::equal(own.augments, "Fire rate 1 · Weapon 1");
  test::equal(countOf(own.programs), 1.0);
  test::equal(own.programs[0].name, "Holo Brush");
  test::equal(own.programs[0].icon, "utility/16");
  test::equal(own.programs[0].tint, "");
  test::ok(own.programs[0].tip.starts_with("Applies brush."));
  const view::ScoreRow& rival = f.hud.scoreboard.rows[4];
  test::equal(rival.name, "tank bot");
  test::ok(rival.relation == view::Relation::Enemy);
  test::equal(rival.lastHits, -1, "not known for an enemy");
  test::equal(rival.credits, "");
  test::equal(rival.programs[0].icon, "control/11");

  test::equal(seam.fill(sample("screen:Match")).hud.scoreboard.shown, false);
}

CL_TEST("seam frame: combat numbers on the client's clock in seconds, and the damage beat") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("numbers"));
  test::equal(countOf(f.hud.numbers), 3.0);
  const view::CombatNumber& first = f.hud.numbers[0];
  test::equal(static_cast<double>(first.serial), 1.0);
  test::equal(first.target, 16);
  test::ok(first.kind == view::NumberKind::Program);
  test::ok(first.rank == view::NumberRank::Observed);
  test::equal(first.text, "◆109");
  test::equal(first.heavy, true);
  test::equal(first.taken, false);
  test::equal(first.slot, 0);
  test::ok(near(first.height, 1.88));
  test::ok(near(first.pos.y, 122.6));
  test::ok(near(first.since, 19.1333333));
  test::ok(near(first.until, 19.9133333));
  test::ok(f.hud.numbers[1].kind == view::NumberKind::Basic);
  test::equal(f.hud.numbers[1].slot, 1);
  test::equal(f.hud.numbers[2].text, "42");

  test::equal(countOf(f.events), 1.0);
  const view::Damage* hit = std::get_if<view::Damage>(&f.events[0].beat);
  test::ok(hit != nullptr, "the beat is a Damage");
  test::equal(hit->target, 12);
  test::equal(hit->attacker, 16);
  test::ok(near(hit->amount, 41.67));
  test::ok(hit->damageType == view::DamageType::Kinetic);
  test::ok(hit->sourceKind == view::SourceKind::BasicAttack);
  test::ok(hit->priority == view::Damage::Priority::Observed);
  test::ok(hit->shape == view::AimShape::None);
  test::equal(hit->lethal, false);
  test::equal(hit->program, "");
  test::equal(f.events[0].tick, 425);
  test::ok(f.hud.cursor == view::Hud::Cursor::Attack);
}

CL_TEST("seam frame: a zone of an own Program and the order in hand") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("zones"));
  test::equal(countOf(f.zones), 1.0);
  const view::Zone& brush = f.zones[0];
  test::equal(brush.id, 94);
  test::ok(brush.kind == view::ZoneKind::Brush);
  test::ok(brush.team == view::Team::A);
  test::ok(brush.relation == view::Relation::Ally);
  test::ok(near(brush.radius, 2.5));
  test::ok(near(brush.endsAt, 51.5));
  test::ok(brush.stopsMove == view::Stops::None);
  test::equal(brush.sourceId, f.self.entity);
  test::equal(brush.program, "brush");
  test::ok(f.self.order == view::Order::Move);
  test::equal(f.self.hasOrderPoint, true);
  test::equal(countOf(f.self.route), 1.0);
  test::ok(f.find(f.self.entity)->action.kind == view::ActionKind::Move);
}

CL_TEST("seam frame: loops, music, the mix and a subtitle") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("audioLoops"));
  test::equal(countOf(f.audio.loops), 2.0);
  const view::Loop& hum = f.audio.loops[0];
  test::equal(static_cast<double>(hum.key), 1.0);
  test::equal(hum.id, "drone_melee_move_loop");
  test::equal(hum.positional, true);
  test::ok(hum.bus == view::Bus::Bed);
  test::ok(near(hum.gain, 0.52));
  test::ok(near(hum.smoothing, 0.08));
  test::ok(near(hum.pos.x, 34.05408));
  test::ok(f.audio.music.mode == view::MusicMode::Match);
  test::ok(f.audio.music.intensity == view::MusicIntensity::Objective);
  test::ok(near(f.audio.music.lowpassHz, 18000));
  test::ok(near(f.audio.master, 0.68));
  test::ok(near(f.audio.busGain[0], 0.8925));
  test::ok(near(f.audio.busGain[4], 0.969));
  test::equal(f.audio.busFast[0], true);
  test::equal(f.audio.busFast[5], false);
  test::ok(near(f.audio.subBusDb[1], -7));
  test::ok(near(f.audio.limiterThresholdDb, -6));
  test::equal(f.audio.mono, false);
  test::equal(countOf(f.hud.subtitles), 1.0);
  test::equal(f.hud.subtitles[0].announcer, true);
  test::equal(f.hud.subtitles[0].speaker, "MERIDIAN");
  test::equal(f.hud.subtitles[0].text, "Drones deployed.");
  test::ok(near(f.hud.subtitles[0].until, 36.8666667));
  test::ok(near(f.hud.subtitleScale, 1));

  const view::CastStart* cast = std::get_if<view::CastStart>(&f.events[0].beat);
  test::ok(cast != nullptr, "the beat is a CastStart");
  test::equal(cast->caster, 12);
  test::equal(cast->program, "spike");
  test::ok(cast->shape == view::AimShape::Target);
  test::ok(cast->aim == view::CastAim::Enemy);
  test::equal(cast->target, 17);
  test::equal(cast->stage, 1);
  test::equal(cast->predicted, false);
}

CL_TEST("seam frame: six beats of one frame in their order") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("events"));
  test::equal(countOf(f.events), 6.0);
  const view::AttackRelease* melee = std::get_if<view::AttackRelease>(&f.events[0].beat);
  test::ok(melee != nullptr);
  test::equal(melee->attacker, 98);
  test::equal(melee->target, 18);
  test::equal(melee->melee, true);
  test::equal(melee->shot, view::kNoEntity);
  const view::AttackRelease* ranged = std::get_if<view::AttackRelease>(&f.events[1].beat);
  test::ok(ranged != nullptr);
  test::equal(ranged->melee, false);
  const view::Damage* daemon = std::get_if<view::Damage>(&f.events[2].beat);
  test::ok(daemon != nullptr);
  test::ok(daemon->sourceKind == view::SourceKind::Daemon);
  test::ok(daemon->damageType == view::DamageType::Tech);
  test::ok(daemon->priority == view::Damage::Priority::Ambient);
  test::equal(daemon->program, "sting");
  const view::Damage* drone = std::get_if<view::Damage>(&f.events[3].beat);
  test::ok(drone != nullptr);
  test::ok(drone->sourceKind == view::SourceKind::Drone);
  test::ok(near(drone->amount, 8.5));
  test::ok(f.events[5].at >= f.events[0].at, "in time order");
  test::equal(countOf(f.hud.numbers), 6.0);
  test::ok(f.find(27)->kind == view::EntityKind::Neutral);
}

CL_TEST("seam frame: the own death in the kill feed, the panel, the sound and the spoken line") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("killFeed"));
  test::equal(countOf(f.hud.killFeed), 1.0);
  test::equal(f.hud.killFeed[0].attacker.name, "Defenses");
  test::ok(f.hud.killFeed[0].attacker.relation == view::Relation::Neutral);
  test::equal(f.hud.killFeed[0].victim.name, "Tape");
  test::equal(f.hud.killFeed[0].victim.figure, "lux");
  test::ok(f.hud.killFeed[0].victim.relation == view::Relation::Ally);
  test::equal(countOf(f.hud.killFeed[0].assists), 0.0);
  const view::Kill* kill = std::get_if<view::Kill>(&f.events[2].beat);
  test::ok(kill != nullptr, "the third beat is the Kill");
  test::equal(kill->victim, 0);
  test::equal(kill->killer, view::kNoSeat);
  test::equal(f.self.alive, false);
  test::ok(near(f.self.respawnAt, 79.8));
  test::equal(f.hud.panel.respawn, "Back online in 10s");
  test::equal(f.hud.panel.meters[0].value, "7 / 600");
  test::equal(f.audio.sounds[0].id, "op_death_ally");
  test::equal(f.audio.sounds[0].positional, true);
  // The Program was used a moment ago: selling it is locked, and the lock counts down.
  const view::ShopRow& brush = f.shop.programs[0];
  test::ok(near(brush.down.lockedSeconds, 23));
  test::equal(brush.down.lock, "Locked for 23s after use");
  test::equal(brush.down.pop, "", "no refund pop on a locked step");

  const view::Frame& line = seam.fill(sample("audioLine"));
  test::equal(countOf(line.audio.lines), 1.0);
  test::equal(line.audio.lines[0].id, "announcer/robot_system/death_you");
  test::ok(line.audio.lines[0].kind == view::LineKind::Announcer);
  test::equal(static_cast<double>(line.audio.lines[0].serial), 3.0);
  test::ok(near(line.audio.lines[0].gain, 1));
  test::equal(line.audio.lines[0].positional, false);
}

CL_TEST("seam frame: the death recap and a purchase under way") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("recap"));
  test::equal(f.hud.recap.shown, true);
  test::equal(f.hud.recap.title, "Taken offline by the defenses");
  test::equal(f.hud.recap.total, "616");
  test::equal(countOf(f.hud.recap.groups), 4.0);
  const view::RecapGroup& gate = f.hud.recap.groups[0];
  test::equal(gate.who, "Gate");
  test::ok(gate.relation == view::Relation::Enemy);
  test::equal(gate.with, "Structure attack");
  test::equal(gate.damage, "kinetic");
  test::equal(gate.type, "Kinetic");
  test::equal(gate.value, "500");
  test::equal(gate.hits, 3);
  test::ok(near(gate.share, 0.8114411));
  test::equal(countOf(f.hud.recap.timeline), 12.0);
  test::equal(f.hud.recap.timeline[0].secondsBefore, "−4.2s");
  test::equal(f.hud.recap.timeline[0].amount, "167");
  test::ok(f.shop.checkout.phase == view::CheckoutPhase::Quote);
  test::equal(f.shop.checkout.message, "Buying Brush radius · Bandwidth…");
  test::equal(f.shop.body[1].up.lock, "Pending", "every step waits while a purchase is on its way");
  test::equal(f.shop.affordable, false);
  test::ok(near(f.audio.music.lowpassHz, 680), "the music is muffled while offline");
  test::equal(f.hud.subtitles[0].text, "You're out.");

  test::equal(seam.fill(sample("screen:Match")).hud.recap.shown, false);
}

CL_TEST("seam frame: the advanced editor's list and a Program's cards") {
  SeamFrame seam;
  const view::Frame& list = seam.fill(sample("editorList"));
  test::ok(list.shop.view == view::ShopView::EditorList);
  test::ok(list.shop.checkout.phase == view::CheckoutPhase::Commit);
  test::equal(list.editor.canAdd, true);
  test::equal(countOf(list.editor.programs), 1.0);
  test::equal(list.editor.programs[0].id, "brush");
  test::equal(list.editor.programs[0].name, "Holo Brush");
  test::equal(list.editor.programs[0].icon, "tile:utility/16");
  test::equal(list.editor.programs[0].remove, "Locked for 22s after use");
  test::equal(list.editor.programs[0].removable, false);
  test::equal(countOf(list.editor.draft.cards), 0.0);

  const view::Frame& f = seam.fill(sample("editorProgram"));
  test::ok(f.shop.view == view::ShopView::EditorProgram);
  const view::EditorDraft& draft = f.editor.draft;
  test::equal(draft.id, "brush");
  test::equal(draft.name, "Holo Brush");
  test::equal(countOf(draft.kinds), 4.0);
  test::equal(draft.kinds[0].value, "act.active");
  test::equal(draft.kinds[0].label, "Active cast");
  test::equal(draft.kinds[0].selected, true);
  test::equal(draft.kinds[1].selected, false);
  test::equal(draft.procInert, true);
  test::equal(draft.install, "Installed");
  test::equal(draft.installable, false);
  test::equal(draft.readOnly, true);
  test::equal(countOf(draft.cards), 5.0);
  const view::EditorCard& root = draft.cards[0];
  test::equal(root.path, "root");
  test::equal(root.depth, 0);
  test::equal(root.title, "Activation: Active cast");
  test::equal(root.category, "Activation");
  test::ok(root.kind == view::BlockKind::Other, "an Activation has no colour of its own");
  test::equal(root.cost, "+28 CR");
  test::equal(countOf(root.slots), 3.0);
  test::equal(root.slots[0].slot, "charges");
  test::equal(root.slots[0].title, "Charges");
  test::equal(countOf(root.slots[0].children), 1.0);
  test::equal(root.slots[0].children[0], "root.charges");
  const view::EditorParam& maximum = draft.cards[1].params[0];
  test::equal(maximum.param, "max");
  test::equal(maximum.label, "Maximum");
  test::ok(maximum.kind == view::ParamKind::Number);
  test::ok(near(maximum.value, 2));
  test::ok(near(maximum.min, 1));
  test::ok(near(maximum.max, 10));
  test::ok(near(maximum.step, 1));
  test::equal(maximum.whole, true);
  test::ok(maximum.scale == view::EditorParam::Scale::Linear);
  test::equal(maximum.doc, "Largest number of charges held.");
  test::equal(draft.cards[2].depth, 2);
  test::equal(draft.cards[3].cost, "-23 CR");
  test::equal(draft.cards[3].cheaper, true);
  test::equal(draft.cards[4].title, "Holo brush");
  test::equal(draft.cards[4].dearest, true);
  test::equal(countOf(draft.cards[4].params), 4.0);
}

CL_TEST("seam frame: the own attack predicted, with its shot in the entities") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(sample("predicted"));
  test::equal(countOf(f.events), 2.0);
  const view::AttackWindup* windup = std::get_if<view::AttackWindup>(&f.events[0].beat);
  test::ok(windup != nullptr);
  test::equal(windup->attacker, f.self.entity);
  test::equal(windup->target, 260);
  test::equal(windup->predicted, true);
  test::ok(near(windup->targetPos.x, 120.81));
  test::equal(f.events[0].tick, -1, "a beat the client derived");
  const view::AttackRelease* release = std::get_if<view::AttackRelease>(&f.events[1].beat);
  test::ok(release != nullptr);
  test::equal(release->predicted, true);
  test::equal(release->melee, false);
  test::equal(release->shot, 1000003058);
  test::ok(near(release->impactAt, 102.2813889));
  const view::Entity* shot = f.find(release->shot);
  test::ok(shot != nullptr, "the shot is found by the id the beat names");
  test::ok(shot->kind == view::EntityKind::Projectile);
  test::equal(shot->predicted, true);
  test::equal(shot->sourceId, f.self.entity);
  const view::Entity* body = f.find(f.self.entity);
  test::ok(body->action.kind == view::ActionKind::Attack);
  test::equal(body->action.predicted, true);
  test::equal(body->action.target, 260);
  test::equal(f.self.targetId, 260);
  test::ok(f.self.order == view::Order::Attack);
  test::ok(f.hud.cursor == view::Hud::Cursor::Attack);
  test::equal(f.audio.sounds[0].id, "op_atk_lux");
  test::equal(static_cast<double>(f.audio.sounds[0].steals), 35.0);
  test::ok(near(f.audio.sounds[0].panScale, 0.25));
  test::equal(countOf(f.audio.loops), 3.0);
}

CL_TEST("seam frame: the first-match guides and the banner of an own ultimate") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(base::Json::parse(
      R"({"screen":"Match","team":"A",
          "hud":{"guides":[{"id":"firstProgram","text":"Buy your first Program in base","slot":-1,"key":"P","onGround":false,"pos":{"x":0,"y":0},"dir":{"x":0,"y":0}},
                           {"id":"firstCast","text":"Release R to cast","slot":3,"key":"R","onGround":false,"pos":{"x":0,"y":0},"dir":{"x":0,"y":0}},
                           {"id":"lane","text":"To lane","slot":-1,"key":"","onGround":true,"pos":{"x":18.5,"y":37.25},"dir":{"x":0.6,"y":-0.8}},
                           {"id":"lane","text":"Hold Space to follow the lane","slot":-1,"key":"Space","onGround":false,"pos":{"x":0,"y":0},"dir":{"x":0,"y":0}},
                           {"id":"move"}],
                 "cutIn":{"shown":true,"full":false,"figure":"lux","tag":"LUX // LIVE","title":"CLIP THAT","relation":"Self","since":61500}}})"));
  test::equal(countOf(f.hud.guides), 5.0);
  test::equal(f.hud.guides[0].id, "firstProgram");
  test::equal(f.hud.guides[0].key, "P");
  test::equal(f.hud.guides[0].slot, -1);
  test::equal(f.hud.guides[0].onGround, false);
  test::equal(f.hud.guides[1].text, "Release R to cast");
  test::equal(f.hud.guides[1].slot, 3);
  test::equal(f.hud.guides[2].text, "To lane");
  test::equal(f.hud.guides[2].onGround, true);
  test::ok(near(f.hud.guides[2].pos.x, 18.5) && near(f.hud.guides[2].pos.y, 37.25));
  test::ok(near(f.hud.guides[2].dir.x, 0.6) && near(f.hud.guides[2].dir.y, -0.8));
  test::equal(f.hud.guides[3].key, "Space");
  test::equal(f.hud.guides[4].id, "move");
  test::equal(f.hud.guides[4].slot, -1, "a mark without a slot points at none");
  test::equal(f.hud.cutIn.shown, true);
  test::equal(f.hud.cutIn.full, false);
  test::equal(f.hud.cutIn.figure, "lux");
  test::equal(f.hud.cutIn.tag, "LUX // LIVE");
  test::equal(f.hud.cutIn.title, "CLIP THAT");
  test::ok(f.hud.cutIn.relation == view::Relation::Self);
  test::ok(near(f.hud.cutIn.since, 61.5));

  const view::Frame& none = seam.fill(base::Json::parse(R"({"screen":"Match","hud":{"guides":[],"cutIn":null}})"));
  test::equal(countOf(none.hud.guides), 0.0);
  test::equal(none.hud.cutIn.shown, false);
  test::equal(none.hud.cutIn.title, "");
}

CL_TEST("seam frame: missing, null and foreign parts fall back, and a refill replaces everything") {
  SeamFrame seam;
  test::ok(seam.last().screen == view::Screen::Boot, "an empty frame before the first fill");
  test::ok(seam.fill(base::Json()).screen == view::Screen::Boot, "undefined");
  test::ok(seam.fill(base::Json::parse("null")).screen == view::Screen::Boot, "null");
  test::ok(seam.fill(base::Json::parse("[1,2]")).screen == view::Screen::Boot, "not an object");

  const view::Frame& odd = seam.fill(base::Json::parse(
      R"({"screen":"Nowhere","now":"soon","entities":7,"self":null,"players":[null,{"team":"C","relation":"Friend"}],
          "structures":[{"status":"Gone","bar":3}],"zones":[{"kind":"Hole","stopsMove":true}],
          "hud":{"strip":[null,3],"numbers":{},"panel":{"stats":[1,null]},"killFeed":[{"assists":2}],"minimap":{"places":[{}]}},
          "shop":{"open":true,"phase":"waiting","sheet":{"bodyGroups":[null,{"rows":[{}]}],
                  "programSlots":[{"kind":"equipped","expanded":true,"effects":[{"expanded":true,"params":[null]}]},7]}},
          "editor":{"draft":{"cards":[{"params":[{"kind":"Dial"}],"slots":[null]}]}},
          "audio":{"sounds":[{"bus":"loud","duck":"quake"}],"busGain":[0.5,"x"],"music":7},
          "events":[{"type":"Toast","text":"hello"},{"type":"Damage","damageType":"Plasma","priority":7},null]})"));
  test::ok(odd.screen == view::Screen::Boot, "an unknown screen is the default");
  test::equal(odd.now, 0.0);
  test::equal(countOf(odd.entities), 0.0);
  test::equal(odd.self.entity, view::kNoEntity);
  test::equal(countOf(odd.players), 2.0);
  test::ok(odd.players[1].team == view::Team::A, "an unknown team is the default");
  test::ok(odd.players[1].relation == view::Relation::Neutral);
  test::ok(odd.structures[0].status == view::StructureStatus::Up);
  test::equal(odd.structures[0].bar.shown, false);
  test::ok(odd.zones[0].kind == view::ZoneKind::Zone);
  test::ok(odd.zones[0].stopsMove == view::Stops::None);
  test::equal(countOf(odd.events), 1.0, "a type without a beat in the seam is left out");
  const view::Damage* hit = std::get_if<view::Damage>(&odd.events[0].beat);
  test::ok(hit != nullptr);
  test::ok(hit->damageType == view::DamageType::Kinetic);
  test::ok(hit->priority == view::Damage::Priority::Ambient);
  test::equal(hit->target, view::kNoEntity);
  test::equal(countOf(odd.hud.numbers), 0.0);
  test::equal(countOf(odd.hud.panel.stats), 2.0);
  test::equal(countOf(odd.hud.killFeed[0].assists), 2.0, "assists the model only counts");
  test::equal(countOf(odd.hud.minimap.blips), 1.0);
  test::ok(odd.shop.checkout.phase == view::CheckoutPhase::Idle);
  test::ok(odd.shop.body[0].kind == view::RowKind::GroupHeader);
  test::ok(odd.shop.body[2].kind == view::RowKind::Stat);
  test::equal(odd.shop.body[2].next, "Max");
  test::ok(odd.shop.programs[0].kind == view::RowKind::Equipped);
  test::ok(odd.shop.programs[1].kind == view::RowKind::Effect);
  test::equal(odd.shop.programs[1].depth, 1);
  test::ok(odd.shop.programs[2].kind == view::RowKind::StepRow);
  test::equal(odd.shop.programs[2].depth, 2);
  test::ok(odd.editor.draft.cards[0].params[0].kind == view::ParamKind::Number);
  test::ok(odd.audio.sounds[0].bus == view::Bus::Sfx);
  test::ok(odd.audio.sounds[0].duck == view::Duck::None);
  test::ok(near(odd.audio.busGain[0], 0.5));
  test::ok(near(odd.audio.busGain[1], 1));
  test::ok(odd.audio.music.mode == view::MusicMode::Silent);

  // What a frame handed out is replaced by the next: the same frame filled again reads the same.
  const std::string before(seam.fill(sample("shopProgram")).shop.programs[0].inspector.summary);
  test::ok(!before.empty());
  test::equal(countOf(seam.fill(sample("screen:Home")).shop.programs), 0.0);
  const view::Frame& again = seam.fill(sample("shopProgram"));
  test::equal(again.shop.programs[0].inspector.summary, before);
  test::equal(again.shop.programs[0].key, "slot:0");
}

CL_TEST("seam frame: the fields the seam gained (camps, order marks, costs, pickups, range rings, attack kinds)") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(base::Json::parse(
      R"({"screen":"Match","self":{"entity":5,"orderAt":3.5,"orderMark":"Refused","orderTarget":41,
                  "programs":[{"slot":0,"id":"lunge","energyCost":10,"integrityCost":25,"creditsCost":120}]},
          "entities":[{"id":77,"kind":"Pickup","expiresAt":40,"lasts":30,"buffLasts":90,
                       "action":{"kind":"Uplink","serial":3,"startedAt":10,"endsAt":14,"progress":0.5,"anticipation":0.25}}],
          "structures":[{"id":3,"rangeShown":0.95}],
          "zones":[{"id":1500000000,"predicted":true},{"id":9}],
          "camps":[{"id":"campA","type":"hounds","buff":"BITE","pos":{"x":12,"y":34},"state":"Cleared","respawnAt":95.5},{"state":"Up"},{}],
          "hud":{"recap":{"killer":"x","model":{"total":"1","groups":[],"timeline":[{"time":"0.0s","who":"a","with":"b","value":"84","type":"tech"}]}}},
          "editor":{"programs":[{"id":"p","icon":{"set":"core","tile":3,"tint":"override"}}]},
          "audio":{"sounds":[{"duck":"incomingSkillshot"}]},
          "events":[{"type":"AttackWindup","attacker":5,"combo":2,"melee":true},
                    {"type":"Damage","target":8,"combo":1,"melee":true},
                    {"type":"Uplink","entity":8,"step":"Arrive","pos":{"x":1,"y":2}}]})"));
  test::ok(f.self.orderMark == view::OrderMark::Refused);
  test::equal(f.self.orderTarget, 41);
  test::ok(near(f.self.programs[0].integrityCost, 25));
  test::ok(near(f.self.programs[0].creditsCost, 120));
  test::ok(near(f.entities[0].lasts, 30));
  test::ok(near(f.entities[0].buffLasts, 90));
  test::ok(f.entities[0].action.kind == view::ActionKind::Uplink);
  test::ok(near(f.entities[0].action.anticipation, 0.25));
  test::ok(near(f.structures[0].rangeShown, 0.95));
  test::equal(f.zones[0].predicted, true);
  test::equal(f.zones[1].predicted, false);
  test::equal(countOf(f.camps), 3.0);
  test::equal(f.camps[0].id, "campA");
  test::equal(f.camps[0].type, "hounds");
  test::equal(f.camps[0].buff, "BITE");
  test::ok(near(f.camps[0].pos.y, 34));
  test::ok(f.camps[0].state == view::CampState::Cleared);
  test::ok(near(f.camps[0].respawnAt, 95.5));
  test::ok(f.camps[1].state == view::CampState::Up);
  test::ok(f.camps[2].state == view::CampState::Unknown, "a camp without a state is not known");
  test::equal(f.hud.recap.timeline[0].damage, "tech");
  test::equal(f.editor.programs[0].iconTint, "override");
  test::ok(f.audio.sounds[0].duck == view::Duck::IncomingSkillshot);
  const view::AttackWindup* windup = std::get_if<view::AttackWindup>(&f.events[0].beat);
  test::ok(windup != nullptr && windup->melee && windup->combo == 2);
  const view::Damage* hit = std::get_if<view::Damage>(&f.events[1].beat);
  test::ok(hit != nullptr && hit->melee && hit->combo == 1);
  const view::Uplink* home = std::get_if<view::Uplink>(&f.events[2].beat);
  test::ok(home != nullptr && home->step == view::UplinkStep::Arrive && home->entity == 8);
}

CL_TEST("seam frame: live client clock maps hud.numbers lifetimes onto Frame::now") {
  SeamFrame seam;
  const base::Json raw = base::Json::parse(
      R"({"screen":"Match","now":14.2,"hud":{"numbers":[
          {"id":1000001,"target":11,"x":90.5,"y":120.25,"h":1.35,"slot":0,"kind":"credits","priority":"personal","heavy":false,"born":39000,"end":40100,"text":"+20 CR"},
          {"id":1000002,"target":12,"x":92,"y":121,"h":1.6,"slot":0,"kind":"denied","priority":"personal","heavy":false,"born":39100,"end":40000,"text":"denied"},
          {"id":1000003,"target":13,"x":94,"y":122,"h":1.35,"slot":0,"kind":"lastHit","priority":"personal","heavy":false,"born":39200,"end":40300,"text":"Last hit"}]}})");
  // Client clock is 39,250 ms while match display clock is 14.2 s (+25.05 s offset from menus/loading).
  const view::Frame& f = seam.fill(raw, base::none, 39250.0);
  test::equal(countOf(f.hud.numbers), 3.0);
  const view::CombatNumber& cred = f.hud.numbers[0];
  test::ok(cred.kind == view::NumberKind::Credits);
  test::equal(cred.text, "+20 CR");
  test::ok(near(cred.height, 1.35));
  test::ok(near(f.now - cred.since, 0.25), "credit float age matches elapsed client time");
  test::ok(near(cred.until - cred.since, 1.1), "credit float life is 1.1 s");
  test::ok(f.hud.numbers[1].kind == view::NumberKind::Denied);
  test::ok(near(f.hud.numbers[1].until - f.hud.numbers[1].since, 0.9), "denied life is 0.9 s");
  test::ok(f.hud.numbers[2].kind == view::NumberKind::LastHit);
  test::ok(near(f.now - f.hud.numbers[2].since, 0.05), "lastHit age is 50 ms");
}

namespace {

/** The row of a shop panel by its key; null when it is not there. */
const view::ShopRow* findRow(view::List<view::ShopRow> rows, const std::string& key) {
  for (const view::ShopRow& r : rows) {
    if (std::string(r.key) == key) return &r;
  }
  return nullptr;
}

/** A frame in which every part that carries a time the client stamped has one; the client's clock is 40 s ahead. */
const char* const kStamped = R"({"screen":"Match","now":12.0,
  "self":{"entity":5,"team":"A","alive":true,"orderAt":51.6,"orderMark":"Move","hasOrderPoint":true,"orderPoint":{"x":10,"y":20},
          "programs":[{"slot":0,"id":"needle","name":"Needle","castAt":51.8},{"slot":1,"id":"sweep","name":"Sweep","castAt":0,"chargeReadyAt":17.5}]},
  "hud":{"killFeed":[{"attacker":{"name":"Tape","team":"A"},"victim":{"name":"Bot","team":"B"},"assists":0,"until":58500}],
         "toast":"Script halted: out of memory","toastUntil":56500,"toastBad":true,
         "banner":{"text":"Enemy Gate down","team":"A","priority":2,"since":51000,"until":53850},
         "cutIn":{"shown":true,"full":true,"figure":"sudo","tag":"SUDO // OVERRIDE","title":"ROOT ACCESS","relation":"Self","since":51900},
         "minimap":{"activePings":[{"x":50,"y":60,"team":"A","at":50800}]}},
  "audio":{"subtitles":[{"announcer":true,"speaker":"MERIDIAN","text":"Enemy Gate down.","until":54.5}],
           "edgeCues":[{"label":"UNSEEN HIT","severity":"danger","side":"left","until":53.25}]},
  "shop":{"open":true,"credits":500,"feedback":{"kind":"buy","delta":-80,"at":51500},"errorAt":51950,
          "sheet":{"bodyGroups":[{"rowKey":"g:core","label":"Core","rows":[
            {"rowKey":"stat:hp","id":"hp","label":"Integrity","level":1,"notice":{"feedback":{"kind":"buy","text":"+1 level"},"error":null}},
            {"rowKey":"stat:plating","id":"plating","label":"Plating","level":0,"notice":{"feedback":null,"error":"Not enough Credits"}}]}]}},
  "editor":{"view":"EditorProgram","programs":[],"canAdd":true,"draft":{"id":"p1","name":"Mine","notice":"Saved","noticeAt":51200,"flashAt":51400}},
  "loading":{"phase":"Countdown","countdownEndsAt":54000}})";

}  // namespace

CL_TEST("seam frame: what a widget decides by stands beside the word it shows") {
  SeamFrame seam;
  const view::Frame& f = seam.fill(base::Json::parse(R"({"screen":"Match",
    "entities":[{"id":7,"kind":"Pickup","buffs":[{"name":"BITE","endsAt":30,"left":0.5}]}],
    "hud":{"buffs":[{"name":"ESCORT","time":"12 s"}]},
    "editor":{"view":"EditorProgram","programs":[],"draft":{"id":"p1","name":"Mine","cards":[
      {"path":"root","category":"Activation"},{"path":"root.do[0]","category":"Delivery"},{"path":"root.do[0].onHit[0]","category":"Effect"},
      {"path":"root.do[1]","category":"Action"},{"path":"root.do[2]","category":"Condition"}]}}})"),
                                   base::none, 0.0);
  test::equal(countOf(f.entities), 1.0);
  test::equal(f.entities[0].buffs[0].id, "BITE");
  test::equal(f.entities[0].buffs[0].name, "BITE");
  test::equal(countOf(f.hud.panel.buffs), 1.0);
  test::equal(f.hud.panel.buffs[0].id, "ESCORT");
  const view::List<view::EditorCard>& cards = f.editor.draft.cards;
  test::equal(countOf(cards), 5.0);
  const view::BlockKind kinds[] = {view::BlockKind::Other, view::BlockKind::Delivery, view::BlockKind::Effect, view::BlockKind::Action,
                                   view::BlockKind::Condition};
  for (std::size_t k = 0; k < cards.size(); ++k) test::ok(cards[k].kind == kinds[k], std::string(cards[k].path));
}

CL_TEST("seam frame: every time the client stamped is on Frame::now, 40 s behind the client's clock") {
  SeamFrame seam;
  // The client's clock reads 52,000 ms, the display clock 12 s: 40 s of menus and loading lie between them.
  const view::Frame& f = seam.fill(base::Json::parse(kStamped), base::none, 52000.0);
  test::ok(near(f.now, 12.0));
  // The move order 0.4 s ago, the cast of Q 0.2 s ago; a slot never cast stays 0.
  test::ok(near(f.self.orderAt, 11.6), base::cat("orderAt ", f.self.orderAt));
  test::equal(countOf(f.self.programs), 2.0);
  test::ok(near(f.self.programs[0].castAt, 11.8), base::cat("castAt ", f.self.programs[0].castAt));
  test::ok(f.self.programs[1].castAt == 0.0, "a slot never cast has castAt 0");
  // The next charge is written on the display clock already (ticks / tick rate, as stageEndsAt): taken as it is.
  test::ok(near(f.self.programs[1].chargeReadyAt, 17.5), base::cat("chargeReadyAt ", f.self.programs[1].chargeReadyAt));
  test::ok(f.self.programs[0].chargeReadyAt == 0.0, "a slot that names no next charge has chargeReadyAt 0");
  // The halted script's message goes in 4.5 s and is the bad one.
  test::equal(f.hud.toast.shown, true);
  test::ok(near(f.hud.toast.until, 16.5), base::cat("toast until ", f.hud.toast.until));
  test::equal(f.hud.toast.bad, true);
  // The kill line lives 6.5 s more, the banner began 1 s ago and holds 2.85 s, the cut-in began 0.1 s ago, the ping 1.2 s ago.
  test::equal(countOf(f.hud.killFeed), 1.0);
  test::ok(near(f.hud.killFeed[0].until, 18.5), base::cat("killFeed until ", f.hud.killFeed[0].until));
  test::equal(f.hud.banner.shown, true);
  test::ok(near(f.hud.banner.since, 11.0) && near(f.hud.banner.until, 13.85), base::cat("banner ", f.hud.banner.since, " to ", f.hud.banner.until));
  test::equal(f.hud.cutIn.shown, true);
  test::ok(near(f.hud.cutIn.since, 11.9), base::cat("cutIn since ", f.hud.cutIn.since));
  test::equal(countOf(f.hud.minimap.rings), 1.0);
  test::ok(near(f.hud.minimap.rings[0].since, 10.8), base::cat("ring since ", f.hud.minimap.rings[0].since));
  // The sound's cues are written in seconds of the client's clock.
  test::equal(countOf(f.hud.subtitles), 1.0);
  test::ok(near(f.hud.subtitles[0].until, 14.5), base::cat("subtitle until ", f.hud.subtitles[0].until));
  test::equal(countOf(f.hud.edgeCues), 1.0);
  test::ok(near(f.hud.edgeCues[0].until, 13.25), base::cat("edge cue until ", f.hud.edgeCues[0].until));
  // The shop: the purchase 0.5 s ago flashes its row and puts "-80" over the wallet; the row error is 50 ms old.
  const view::ShopRow* bought = findRow(f.shop.body, "stat:hp");
  const view::ShopRow* refused = findRow(f.shop.body, "stat:plating");
  test::ok(bought != nullptr && refused != nullptr, "both stat rows are there");
  if (bought != nullptr && refused != nullptr) {
    test::ok(bought->notice.kind == view::RowNotice::Kind::Buy);
    test::ok(near(bought->notice.at, 11.5), base::cat("purchase notice at ", bought->notice.at));
    test::ok(refused->notice.kind == view::RowNotice::Kind::Error);
    test::ok(near(refused->notice.at, 11.95), base::cat("error notice at ", refused->notice.at));
  }
  test::equal(f.shop.hero.delta, "-80");
  test::equal(f.shop.hero.deltaGain, false);
  test::ok(near(f.shop.hero.deltaAt, 11.5), base::cat("wallet pill at ", f.shop.hero.deltaAt));
  // The editor's notice and flash.
  test::ok(near(f.editor.draft.noticeAt, 11.2) && near(f.editor.draft.flashAt, 11.4),
           base::cat("editor notice ", f.editor.draft.noticeAt, ", flash ", f.editor.draft.flashAt));
  // The countdown ends in 2 s.
  test::ok(near(f.loading.countdownEndsAt - f.now, 2.0), base::cat("countdown left ", f.loading.countdownEndsAt - f.now));
}

CL_TEST("seam frame: an instant keeps its display time while the display clock runs, and is placed anew where it stands or jumps") {
  const base::Json stamped = base::Json::parse(kStamped);
  const auto at = [&](double now) {
    const auto copy = stamped.asObject().clone();
    copy.set("now", base::Json(now));
    return base::Json(copy);
  };
  {
    // The display clock follows the server's ticks and runs a little slower than the client's milliseconds here:
    // what was stamped once keeps its time, so that a drawing side can tell a new order or a new cast by its time.
    SeamFrame seam;
    double order = 0;
    double cast = 0;
    double ring = 0;
    double notice = 0;
    double frames = 0;
    double kept = 0;
    for (double i = 0; i < 120; i++) {
      const view::Frame& f = seam.fill(at(12.0 + i * 0.016), base::none, 52000.0 + i * 20.0);
      if (i == 0) {
        order = f.self.orderAt;
        cast = f.self.programs[0].castAt;
        ring = f.hud.minimap.rings[0].since;
        notice = f.editor.draft.noticeAt;
      }
      frames++;
      if (f.self.orderAt == order && f.self.programs[0].castAt == cast && f.hud.minimap.rings[0].since == ring && f.editor.draft.noticeAt == notice)
        kept++;
    }
    test::equal(kept, frames, "every frame hands out the same times for the same instants");
    // A cast in the 2.4 s since: placed when it is first seen, with its age on the client's clock.
    const auto later = at(12.0 + 120 * 0.016).asObject().clone();
    const auto self = later["self"].asObject().clone();
    const auto programs = self["programs"].asArray().slice();
    const auto q = programs[0].asObject().clone();
    q.set("castAt", base::Json(54.39));
    programs.set(0, base::Json(q));
    self.set("programs", base::Json(programs));
    later.set("self", base::Json(self));
    const view::Frame& f = seam.fill(base::Json(later), base::none, 52000.0 + 120 * 20.0);
    test::ok(near(f.now - f.self.programs[0].castAt, 0.01), base::cat("a new cast is 10 ms old (", f.now - f.self.programs[0].castAt, ")"));
    test::equal(f.self.orderAt, order, "the old order keeps its time");
  }
  {
    // Before the match clock starts the display clock stands (at -0.1 s) while the countdown runs on the client's:
    // its end is placed anew in every frame, and the number counts 3, 2, 1.
    SeamFrame seam;
    const auto countdown = at(-0.1).asObject().clone();
    countdown.set("loading", base::Json::parse(R"({"phase":"Countdown","countdownEndsAt":55000})"));
    const base::Json frame(countdown);
    double left[3] = {0, 0, 0};
    for (int i = 0; i < 3; i++) {
      const view::Frame& f = seam.fill(frame, base::none, 52000.0 + i * 1000.0);
      left[i] = f.loading.countdownEndsAt - f.now;
    }
    test::ok(near(left[0], 3.0) && near(left[1], 2.0) && near(left[2], 1.0), base::cat("seconds left ", left[0], ", ", left[1], ", ", left[2]));
  }
  {
    // A jump of the display clock (the timeline catching up): the ages stay those of the client's clock.
    SeamFrame seam;
    const double before = seam.fill(at(12.0), base::none, 52000.0).self.orderAt;
    test::ok(near(before, 11.6));
    const view::Frame& jumped = seam.fill(at(17.016), base::none, 52020.0);
    test::ok(near(jumped.now - jumped.self.orderAt, 0.42),
             base::cat("the order is 0.42 s old after the jump (", jumped.now - jumped.self.orderAt, ")"));
    const view::Frame& on = seam.fill(at(17.032), base::none, 52040.0);
    test::ok(near(on.now - on.self.orderAt, 0.44), base::cat("and runs on from there (", on.now - on.self.orderAt, ")"));
  }
  {
    // The menus have no display clock (`now` 0): every instant is placed anew, its age is right in every frame.
    SeamFrame seam;
    const auto menu = stamped.asObject().clone();
    menu.del("now");
    menu.set("screen", base::Json("Home"));
    const base::Json frame(menu);
    const view::Frame& first = seam.fill(frame, base::none, 52000.0);
    test::ok(near(first.now - first.shop.hero.deltaAt, 0.5));
    const view::Frame& second = seam.fill(frame, base::none, 52500.0);
    test::ok(near(second.now - second.shop.hero.deltaAt, 1.0),
             base::cat("the pill is 1 s old half a second later (", second.now - second.shop.hero.deltaAt, ")"));
  }
  {
    // Without the client's clock (a frame laid on its own) the seconds are those of the client's clock, as written.
    SeamFrame seam;
    const view::Frame& f = seam.fill(stamped);
    test::ok(near(f.self.orderAt, 51.6) && near(f.hud.cutIn.since, 51.9) && near(f.hud.subtitles[0].until, 54.5));
  }
}

}  // namespace cl::client
