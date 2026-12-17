// The hand of the tape "skirmish" (tapeHands.h): the tape's intents from the same frames and draws of the seed.
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "base/base.h"
#include "base/inexact.h"
#include "tests/client/tapeHands.h"

namespace cl::client {

namespace {

using Intent = base::Record<base::Json>;
using Intents = base::Array<Intent>;

/** `v?.[key]`: undefined for anything but an object. */
base::Json at(const base::Json& v, const std::string& key) {
  return v.isObject() ? v[key] : base::Json();
}

/** `v ?? []` for a list. */
base::JsonArray list(const base::Json& v) {
  return v.isArray() ? v.asArray() : base::JsonArray();
}

/** The first item of a list, undefined for none. */
base::Json first(const base::JsonArray& items) {
  return base::Json(items)[0];
}

/** An offer that can be taken now: one short of Credits carries its lock. */
bool takeable(const base::Json& offer) {
  return offer.truthy() && !at(offer, "lock").truthy();
}

/** The cheapest offer that can be taken now. */
base::Json cheapest(const base::JsonArray& items) {
  return first(items.filter([](base::Json c) { return takeable(c["offer"]); }).sort([](base::Json a, base::Json b) {
    return a["offer"]["price"].asNumber() - b["offer"]["price"].asNumber();
  }));
}

base::JsonArray groupItems(const base::Json& groups) {
  return list(groups).flatMap([](base::Json g) { return list(g["items"]); });
}

/** The parameter rows of an open Program the sheet draws, each with its `+ scaling`. */
base::JsonArray tourSteps(const base::Json& eq) {
  const base::JsonArray open = list(eq["effects"]).filter([](base::Json e) { return e["expanded"].truthy(); });
  const base::JsonArray scaling = eq["scalingOpen"].truthy() ? list(eq["uninvestedScalingRows"]) : base::JsonArray();
  const base::JsonArray params = open.flatMap([](base::Json e) { return list(e["params"]); });
  return base::JsonArray{eq["activeRows"], params, scaling}.flatMap(list);
}

Intent choice(const base::Json& row, const base::Json& id) {
  return {{"type", "ShopRowChoice"}, {"row", row}, {"id", id}};
}

Intent stepUp(const base::Json& row) {
  return {{"type", "ShopStep"}, {"row", row}, {"up", true}};
}

Intent toggle(const base::Json& row) {
  return {{"type", "ShopRowToggle"}, {"row", row}};
}

std::string actions(const base::Json& eq) {
  return base::cat("actions:", eq["rowKey"].asString());
}

constexpr std::size_t TOUR_STEPS = 18;

/** The tour of the third shop visit: every kind of button inside a row once, one per step, on the sheet and its first
 * equipped Program (undefined for none); a step that finds nothing to press says nothing. */
base::Opt<Intent> tour(std::size_t step, const base::Json& s, const base::Json& eq) {
  const bool expanded = at(eq, "expanded").truthy();
  switch (step) {
    // `+ add passive`, a family chip, the same chip again (back to All), the cheapest passive or the toggle closed again.
    case 0:
      if (s["totalPassiveOffers"].asNumber() > 0) return choice(s["addPassiveRowKey"], s["addPassiveRowKey"]);
      break;
    case 1:
    case 2:
      if (s["passiveFamilies"][1].truthy()) return choice("family:passives", s["passiveFamilies"][1]["id"]);
      break;
    case 3: {
      const base::Json c = cheapest(groupItems(s["passiveGroups"]));
      return c.truthy() ? stepUp(c["rowKey"]) : choice(s["addPassiveRowKey"], s["addPassiveRowKey"]);
    }
    // The first Program opened, `+ add effect`, the family of its cheapest effect, that effect.
    case 4:
      if (eq.truthy() && !expanded) return toggle(eq["rowKey"]);
      break;
    case 5:
      if (expanded && list(eq["additionRows"]).length() > 0) return choice(actions(eq), eq["addEffectsRowKey"]);
      break;
    case 6: {
      const base::Json c = at(eq, "addEffectsOpen").truthy() ? cheapest(list(eq["additionRows"])) : base::Json();
      if (at(c, "family").truthy() && list(eq["additionFamilies"]).length() > 1) {
        return choice(base::cat("family:add:", eq["programId"].asString()), c["family"]);
      }
      break;
    }
    case 7: {
      const base::Json c = at(eq, "addEffectsOpen").truthy() ? cheapest(groupItems(eq["additionGroups"])) : base::Json();
      if (c.truthy()) return stepUp(c["rowKey"]);
      break;
    }
    // `+ tuning`, a parameter's `+ scaling` and the search box of its list.
    case 8:
      if (expanded && list(eq["uninvestedScalingRows"]).length() > 0) return choice(actions(eq), eq["scalingRowKey"]);
      break;
    case 9: {
      const auto p = expanded ? tourSteps(eq).find([](base::Json r) { return list(r["availableScaling"]).length() > 0; }) : base::none;
      if (p.has()) return choice((*p)["scalingRowKey"], (*p)["scalingRowKey"]);
      break;
    }
    case 10: {
      const auto p = expanded ? tourSteps(eq).find([](base::Json r) { return r["scalingOpen"].truthy() && list(r["availableScaling"]).length() > 0; })
                              : base::none;
      if (p.has()) return Intent{{"type", "ShopRowQuery"}, {"row", base::cat("search:", (*p)["scalingRowKey"].asString())}, {"text", "ra"}};
      break;
    }
    // An open effect taken out by its Remove.
    case 11: {
      const auto e = expanded ? list(eq["effects"]).find([](base::Json x) { return x["expanded"].truthy() && takeable(x["remove"]); }) : base::none;
      if (e.has()) return choice(base::cat("foot:", (*e)["rowKey"].asString()), (*e)["remove"]["id"]);
      break;
    }
    // A recharge source added and taken out again by its ×.
    case 12:
      if (expanded && list(eq["rechargeChoices"]).length() > 0 && !eq["rechargeAddOpen"].truthy()) return toggle(eq["rechargeAddRowKey"]);
      break;
    case 13: {
      const base::Json c = at(eq, "rechargeAddOpen").truthy() ? cheapest(list(eq["rechargeChoices"])) : base::Json();
      if (c.truthy()) return stepUp(c["rowKey"]);
      break;
    }
    case 14: {
      const auto r = expanded ? list(eq["rechargeSources"]).find([](base::Json x) { return takeable(x["remove"]); }) : base::none;
      if (r.has()) return choice((*r)["rowKey"], (*r)["remove"]["id"]);
      break;
    }
    // `Editor ›` and back to the sheet; then the Program's sale, where the row's minus does not sell it already.
    case 15:
      if (expanded) return choice(actions(eq), "editor");
      break;
    case 16:
      return Intent{{"type", "EditorOpen"}, {"open", false}};
    default:
      if (expanded && takeable(eq["removeOffer"]) && !eq["headerDownSells"].truthy()) return choice(actions(eq), eq["removeOffer"]["id"]);
  }
  return base::none;
}

void walkSteps(const base::Json& v, const base::JsonArray& out) {
  if (v.isArray()) {
    for (const auto& item : v.asArray()) walkSteps(item, out);
    return;
  }
  if (!v.isObject()) return;
  const base::JsonObject o = v.asObject();
  if (v["rowKey"].isString() && (o.has("up") || o.has("down") || o.has("offer"))) {
    const base::Json up = v["up"].isNullish() ? v["offer"] : v["up"];
    out.push(base::JsonObject{{"rowKey", v["rowKey"]}, {"up", up.isNullish() ? nullptr : up}, {"down", v["down"].isNullish() ? nullptr : v["down"]}});
  }
  for (const auto& [key, item] : o) {
    if (key != "navRows") walkSteps(item, out);
  }
}

struct Spoken {
  base::Json serial;
  double start;
  double end;
};

class Skirmish {
 public:
  explicit Skirmish(base::Fn<double()> random) : random_(std::move(random)) {}

  Intents play(const base::Json& frame, double index) {
    const Intents intents;
    // What the audio module would report: a spoken line starts in the frame after it was handed out and ends 1.2 s later.
    for (const auto& line : list(at(at(frame, "audio"), "lines"))) speaking_.push_back({line["serial"], index + 1, index + 73});
    for (const Spoken& s : speaking_) {
      if (s.start == index) intents.push({{"type", "SpeechStarted"}, {"serial", s.serial}});
      if (s.end == index) intents.push({{"type", "SpeechEnded"}, {"serial", s.serial}});
    }
    const std::string screen = frame["screen"].asString();
    if (screen == "Home" && !asked_) atHome(frame, intents);
    if (screen == "Loading") {
      loaded_ = base::min(1, loaded_ + 1.0 / 60);
      const double done = base::round(loaded_ * 40);
      intents.push({{"type", "LoadingProgress"},
                    {"modelsDone", done},
                    {"modelsTotal", 40},
                    {"soundsDone", done},
                    {"soundsTotal", 40},
                    {"built", loaded_ >= 0.6 ? 1 : 0},
                    {"warm", base::max(0, (loaded_ - 0.6) / 0.3)},
                    {"settled", loaded_ >= 1},
                    {"ready", loaded_ >= 1}});
    }
    if (screen == "Match") inMatch(frame, index, intents);
    return intents;
  }

 private:
  /** A build order of two steps, named, saved and put in force; then a quick match of four against four. */
  void atHome(const base::Json& frame, const Intents& intents) {
    const base::Json orders = at(frame, "orders");
    homeStep_++;
    // In the order's editor the passives' drawer is opened, filtered, shown whole again and closed, nothing bought.
    const base::Json sheet = at(at(frame, "shop"), "sheet");
    const base::Json family = sheet.truthy() ? at(sheet["passiveFamilies"][1], "id") : base::Json();
    if (sheet.truthy() && (homeStep_ == 2 || homeStep_ == 8)) intents.push(choice(sheet["addPassiveRowKey"], sheet["addPassiveRowKey"]));
    if (family.truthy() && (homeStep_ == 4 || homeStep_ == 6)) intents.push(choice("family:passives", family));
    if (homeStep_ == 1) intents.push({{"type", "SetName"}, {"name", "Tape"}}, {{"type", "OrderNew"}});
    if (homeStep_ == 3 || homeStep_ == 5) intents.push(stepUp("stat:weapon"));
    if (homeStep_ == 7) intents.push({{"type", "OrderName"}, {"text", "Tape order"}});
    if (homeStep_ == 9) intents.push({{"type", "OrderSave"}}, {{"type", "OrderClose"}});
    // The order saved first is in force already: this choice only proves the tile's chooser is there at home.
    const base::Json row = first(list(at(orders, "rows")));
    if (homeStep_ == 11 && at(orders, "figure").truthy() && row.truthy()) {
      intents.push({{"type", "OrderChoose"}, {"figure", orders["figure"]}, {"id", row["id"]}});
    }
    // The tape is a match of four against four: the menu's Play alone would be a duel.
    if (homeStep_ == 12) intents.push({{"type", "ChooseMode"}, {"id", "4v4"}});
    if (homeStep_ == 13) {
      asked_ = true;
      intents.push({{"type", "QuickPlay"}});
    }
  }

  void inMatch(const base::Json& frame, double index, const Intents& intents) {
    const base::Json self = at(frame, "self");
    const base::JsonArray entities = list(at(frame, "entities"));
    const base::Json map = frame["map"];
    const base::Json me = first(entities.filter([&](base::Json e) { return self.truthy() && e["id"] == self["entity"]; }));
    const base::Json shop = at(frame, "shop");
    if (shop.truthy() && shopping_ > 0) {
      inShop(frame, shop, intents);
      return;
    }
    if (shop.truthy() && !shop["open"].truthy() && at(self, "canShop").truthy() && index >= nextShop_) {
      nextShop_ = index + 1500;
      drawerVisits_++;
      // The tour of the third visit needs longer: four purchases among its steps.
      shopping_ = drawerVisits_ == 3 ? 420 : 150;
      return;
    }
    if (base::mod(index, 900) == 450) intents.push({{"type", "ScoreboardHeld"}, {"held", true}});
    if (base::mod(index, 900) == 480) intents.push({{"type", "ScoreboardHeld"}, {"held", false}});
    if (self.truthy() && !self["alive"].truthy() && index >= 3300) fell_ = true;
    if (!at(self, "alive").truthy() || !me.truthy()) return;
    if (!home_.truthy()) home_ = base::JsonObject{{"x", me["pos"]["x"]}, {"y", me["pos"]["y"]}};
    // Once, the way home by the Uplink (charged after 45 s): the key, then five seconds without an order.
    if (index >= 3000 && index < 3300) {
      if (index == 3000) intents.push({{"type", "Stop"}});
      if (index == 3010) intents.push({{"type", "UplinkKey"}});
      return;
    }
    // Once, a walk into the enemy's base until the own Operative has gone offline there, at most fifty seconds.
    const bool walking = index >= 3300 && !fell_ && index < 6300;
    if (walking && base::mod(index, 45) == 0) {
      const base::Json to(
          base::JsonObject{{"x", map["width"].asNumber() - home_["x"].asNumber()}, {"y", map["height"].asNumber() - home_["y"].asNumber()}});
      intents.push({{"type", "MoveTo"}, {"pos", to}, {"held", false}});
      return;
    }
    if (walking) return;
    const double mx = me["pos"]["x"].asNumber();
    const double my = me["pos"]["y"].asNumber();
    if (holding_ > 0) {
      holding_--;
      const base::Json to(base::JsonObject{{"x", mx + 6 * base::inexact::cos(index / 20)}, {"y", my + 6 * base::inexact::sin(index / 20)}});
      intents.push({{"type", "MoveTo"}, {"pos", to}, {"held", true}});
      return;
    }
    const auto distance = [&](const base::Json& e) {
      return base::inexact::hypot(e["pos"]["x"].asNumber() - mx, e["pos"]["y"].asNumber() - my);
    };
    // A last hit whenever one is to be had: an enemy Drone within ten metres that two attacks end.
    if (base::mod(index, 15) == 0) {
      const base::Json low = first(entities
                                       .filter([&](base::Json e) {
                                         const base::Json integrity = e["integrity"];
                                         return e["relation"] == "Enemy" && e["kind"] == "Drone" && !e["inert"].truthy() &&
                                                (integrity.isNullish() ? base::Infinity : integrity.asNumber()) <= 110 && distance(e) <= 10;
                                       })
                                       .sort([](base::Json a, base::Json b) { return a["id"].asNumber() - b["id"].asNumber(); }));
      if (low.truthy()) {
        intents.push({{"type", "Pointer"}, {"ground", low["pos"]}, {"hovered", low["id"]}, {"onMap", true}},
                     {{"type", "AttackUnit"}, {"target", low["id"]}});
        next_ = index + 60;
        return;
      }
    }
    if (index < next_) return;
    next_ = index + 20 + base::floor(random_() * 70);
    const base::Json foe = first(
        entities
            .filter([](base::Json e) {
              return e["relation"] == "Enemy" && !e["inert"].truthy() && (e["kind"] == "Drone" || e["kind"] == "Operative" || e["kind"] == "Neutral");
            })
            .sort([&](base::Json a, base::Json b) { return base::truthyOr(distance(a) - distance(b), a["id"].asNumber() - b["id"].asNumber()); }));
    const double cx = map["width"].asNumber() / 2 + (random_() - 0.5) * 16;
    const double cy = map["height"].asNumber() / 2 + (random_() - 0.5) * 16;
    const base::Json centre(base::JsonObject{{"x", cx}, {"y", cy}});
    const double roll = random_();
    intents.push({{"type", "Pointer"},
                  {"ground", foe.truthy() ? foe["pos"] : centre},
                  {"hovered", foe.truthy() ? foe["id"] : base::Json(-1)},
                  {"onMap", true}});
    if (foe.truthy() && roll < 0.4) {
      intents.push({{"type", "AttackUnit"}, {"target", foe["id"]}});
    } else if (roll < 0.6) {
      intents.push({{"type", "MoveTo"}, {"pos", centre}, {"held", false}});
    } else if (roll < 0.72) {
      const base::Json target = foe.truthy() && random_() < 0.5 ? foe["id"] : base::Json(-1);
      intents.push({{"type", "AttackMoveMode"}, {"on", true}}, {{"type", "AttackMoveTo"}, {"pos", centre}, {"target", target}});
    } else if (roll < 0.8) {
      intents.push({{"type", "Stop"}});
    } else if (roll < 0.9) {
      intents.push({{"type", "MoveTo"}, {"pos", base::JsonObject{{"x", mx + 4}, {"y", my}}}, {"held", false}});
      holding_ = 30;
    } else if (roll < 0.93 && index > 4600) {
      intents.push({{"type", "UplinkKey"}});
    } else if (roll < 0.93) {
      intents.push({{"type", "Stop"}});
    } else {
      intents.push({{"type", "ProgramDown"}, {"slot", 0}, {"key", "Q"}, {"shopKey", "B"}}, {{"type", "ProgramUp"}, {"slot", 0}});
    }
  }

  /** In the shop: open it, take steps up on rows that can be paid for, one step down, close it. */
  void inShop(const base::Json& frame, const base::Json& shop, const Intents& intents) {
    shopping_--;
    if (!shop["open"].truthy()) {
      if (shopping_ > 0) intents.push({{"type", "ShopToggle"}, {"open", true}});
      return;
    }
    if (shopping_ == 0) {
      intents.push({{"type", "ShopToggle"}, {"open", false}});
      return;
    }
    if (!drawerOpened_) {
      // The first visit opens the starter drawer of the first slot, so that a Program is among the offers.
      drawerOpened_ = true;
      intents.push(toggle("slot:0"));
      return;
    }
    const bool idle = shop["phase"] == "idle";
    const base::Json sheet = shop["sheet"];
    // The third visit presses the buttons inside the rows (TOUR), a step every six frames once no purchase is on its way.
    if (drawerVisits_ >= 3 && toured_ < TOUR_STEPS) {
      if (base::mod(shopping_, 6) != 0 || !idle || !sheet.truthy()) return;
      const base::Json eq = first(list(sheet["programSlots"]).filter([](base::Json slot) { return slot["kind"] == "equipped"; }));
      const base::Opt<Intent> intent = tour(toured_, sheet, eq);
      if (intent.has()) intents.push(*intent);
      toured_++;
      return;
    }
    // The second visit looks into the advanced editor: opens the first Program, changes its cast time, takes it back, leaves.
    if (drawerVisits_ >= 2 && edited_ < 7 && shopping_ < 120 && base::mod(shopping_, 6) == 0) {
      const base::Json program = first(list(at(at(frame, "editor"), "programs")));
      edited_++;
      if (edited_ == 1) intents.push({{"type", "EditorOpen"}, {"open", true}});
      if (edited_ == 2 && program.truthy()) intents.push({{"type", "EditorEdit"}, {"id", program["id"]}});
      // Without a Program in the list yet, the same step comes again.
      if (edited_ == 2 && !program.truthy()) edited_--;
      if (edited_ == 3) intents.push({{"type", "EditorSetNumber"}, {"path", "root"}, {"param", "castTime"}, {"set", true}, {"value", 0.5}});
      if (edited_ == 4) intents.push({{"type", "EditorUndo"}});
      if (edited_ == 5) intents.push({{"type", "EditorBack"}});
      if (edited_ == 6) intents.push({{"type", "EditorOpen"}, {"open", false}});
      return;
    }
    if (!idle || base::mod(shopping_, 12) != 0 || !sheet.truthy()) return;
    const base::JsonArray rows = stepRows(sheet);
    const base::JsonArray down = bought_ >= 3 && shopping_ < 40 ? rows.filter([](base::Json r) { return takeable(r["down"]); }) : base::JsonArray();
    const base::JsonArray up = rows.filter([](base::Json r) { return takeable(r["up"]); });
    if (down.length() > 0) {
      intents.push({{"type", "ShopStep"}, {"row", down[base::floor(random_() * down.length())]["rowKey"]}, {"up", false}});
      bought_ = 0;
    } else if (up.length() > 0) {
      // Any row that can be paid for, drawn from the seed.
      intents.push(stepUp(up[base::floor(random_() * up.length())]["rowKey"]));
      bought_++;
    }
  }

  base::Fn<double()> random_;
  bool asked_ = false;
  double loaded_ = 0;
  double next_ = 0;
  double holding_ = 0;
  /** Whether the own Operative has gone offline once on its walk into the enemy's base. */
  bool fell_ = false;
  double shopping_ = 0;
  double nextShop_ = 0;
  double homeStep_ = 0;
  double drawerVisits_ = 0;
  double edited_ = 0;
  std::size_t toured_ = 0;
  std::vector<Spoken> speaking_;
  bool drawerOpened_ = false;
  /** Where the own Operative stood when it was first seen alive. */
  base::Json home_;
  double bought_ = 0;
};

}  // namespace

base::JsonArray stepRows(const base::Json& sheet) {
  const base::JsonArray out;
  walkSteps(sheet, out);
  return out;
}

TapeHand skirmishHand(base::Fn<double()> random) {
  const auto hand = base::create<Skirmish>(std::move(random));
  return [hand](base::Record<base::Json> frame, double index) {
    return hand->play(base::Json(frame), index);
  };
}

}  // namespace cl::client
