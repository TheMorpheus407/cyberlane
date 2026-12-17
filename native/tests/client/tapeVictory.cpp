// The hand of the tape "victory" and the content its server runs on (tapeHands.h).
#include <filesystem>
#include <string>
#include <utility>

#include "base/base.h"
#include "base/inexact.h"
#include "tests/client/tapeHands.h"

namespace cl::client {

namespace {

using Intent = base::Record<base::Json>;
using Intents = base::Array<Intent>;

/** `v ?? []` for a list. */
base::JsonArray list(const base::Json& v) {
  return v.isArray() ? v.asArray() : base::JsonArray();
}

/** `v ?? {}` for an object. */
base::JsonObject object(const base::Json& v) {
  return v.isObject() ? v.asObject() : base::JsonObject();
}

Intent ultimateDown() {
  return {{"type", "ProgramDown"}, {"slot", 3}, {"key", "R"}, {"shopKey", "P"}};
}

Intent ultimateUp() {
  return {{"type", "ProgramUp"}, {"slot", 3}};
}

class Victory {
 public:
  explicit Victory(base::Fn<double()> random) : random_(std::move(random)) {}

  Intents play(const base::Json& frame, double index) {
    const Intents intents;
    const std::string screen = frame["screen"].asString();
    if (screen == "Home" && !left_) {
      homeStep_++;
      if (homeStep_ == 1) intents.push({{"type", "SetName"}, {"name", "Tape"}});
      // The settings desk on the way: a toggle, a slider, a key bound anew.
      if (homeStep_ == 2) {
        intents.push({{"type", "SettingSet"}, {"id", "screenShake"}, {"on", false}, {"value", 0}, {"choice", ""}},
                     {{"type", "SettingSet"}, {"id", "panSpeed"}, {"on", false}, {"value", 48}, {"choice", ""}});
      }
      if (homeStep_ == 3) intents.push({{"type", "ChooseMode"}, {"id", "1v1"}});
      if (homeStep_ == 4) intents.push({{"type", "KeyBind"}, {"action", "stop"}, {"key", "KeyH"}, {"shift", false}});
      if (homeStep_ == 6) intents.push({{"type", "QuickPlay"}});
    }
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
    if (screen == "Result") {
      result_++;
      if (result_ == 120) intents.push({{"type", "ScoreboardHeld"}, {"held", true}});
      if (result_ == 180) intents.push({{"type", "ScoreboardHeld"}, {"held", false}});
      if (result_ == 200) {
        intents.push({{"type", "KeysReset"}}, {{"type", "SettingSet"}, {"id", "damageNumbers"}, {"on", false}, {"value", 0}, {"choice", ""}});
      }
      if (result_ == 240) {
        left_ = true;
        intents.push({{"type", "LeaveMatch"}});
      }
    }
    // Back in the room the match was started from: a second there, then home.
    if (screen == "Room" && left_ && ++inRoom_ == 60) intents.push({{"type", "RoomLeave"}});
    if (screen == "Match") inMatch(frame, index, intents);
    return intents;
  }

 private:
  void inMatch(const base::Json& frame, double index, const Intents& intents) {
    const base::Json self = frame["self"];
    const base::JsonArray entities = list(frame["entities"]);
    const base::Json map = frame["map"];
    const auto me = entities.find([&](base::Json e) { return self.truthy() && e["id"] == self["entity"]; });
    if (!self.truthy() || !self["alive"].truthy() || !me.has()) return;
    const base::Json pos = (*me)["pos"];
    const double mx = pos["x"].asNumber();
    const double my = pos["y"].asNumber();
    if (!home_.truthy()) home_ = base::JsonObject{{"x", mx}, {"y", my}};
    if (opening_ < 150) {
      opening(frame["shop"], mx, my, map, intents);
      return;
    }
    // Twenty seconds on the Program has its charge: the key again, held for six frames without another order (an order ends the aim).
    played_++;
    if (played_ == 1200) intents.push(ultimateDown());
    if (played_ == 1206) intents.push(ultimateUp());
    if ((played_ >= 1200 && played_ <= 1206) || base::mod(index, 40) != 0) return;
    const auto distance = [&](const base::Json& s) {
      return base::inexact::hypot(s["pos"]["x"].asNumber() - mx, s["pos"]["y"].asNumber() - my);
    };
    const base::JsonArray standing = list(frame["structures"]).filter([](base::Json s) {
      return s["relation"] == "Enemy" && s["status"] != "Destroyed" && s["status"] != "Down";
    });
    standing.sort([&](base::Json a, base::Json b) { return base::truthyOr(distance(a) - distance(b), a["id"].asNumber() - b["id"].asNumber()); });
    const base::Json next = base::Json(standing)[0];
    if (next.truthy() && random_() < 0.9) {
      intents.push({{"type", "Pointer"}, {"ground", next["pos"]}, {"hovered", next["id"]}, {"onMap", true}},
                   {{"type", "AttackUnit"}, {"target", next["id"]}, {"pos", next["pos"]}});
    } else {
      const base::Json to(
          base::JsonObject{{"x", map["width"].asNumber() - home_["x"].asNumber()}, {"y", map["height"].asNumber() - home_["y"].asNumber()}});
      intents.push({{"type", "MoveTo"}, {"pos", to}, {"held", false}});
    }
  }

  /** The first seconds in the base: the shop opened, a Program bought on the ultimate's slot, the shop closed, the Program cast. */
  void opening(const base::Json& shop, double mx, double my, const base::Json& map, const Intents& intents) {
    opening_++;
    if (opening_ == 60) intents.push({{"type", "ShopToggle"}, {"open", true}});
    if (opening_ == 66) intents.push({{"type", "ShopRowToggle"}, {"row", "slot:3"}});
    if (opening_ > 70 && opening_ < 100 && base::mod(opening_, 6) == 0 && !ultimate_ && shop.truthy() && shop["open"].truthy() &&
        shop["phase"] == "idle" && shop["sheet"].truthy()) {
      const auto offer = stepRows(shop["sheet"]).find([](base::Json r) {
        return r["up"].truthy() && !r["up"]["lock"].truthy() && !base::startsWith(r["rowKey"].asString(), "stat:");
      });
      if (offer.has()) {
        ultimate_ = true;
        intents.push({{"type", "ShopStep"}, {"row", (*offer)["rowKey"]}, {"up", true}});
      }
    }
    if (opening_ == 110) intents.push({{"type", "ShopToggle"}, {"open", false}});
    if (opening_ == 120) {
      const base::Json ground(base::JsonObject{{"x", mx + (mx < map["width"].asNumber() / 2 ? 3 : -3)}, {"y", my}});
      intents.push({{"type", "Pointer"}, {"ground", ground}, {"hovered", -1}, {"onMap", true}}, ultimateDown());
    }
    if (opening_ == 140) intents.push(ultimateUp());
  }

  base::Fn<double()> random_;
  double homeStep_ = 0;
  double loaded_ = 0;
  double result_ = 0;
  bool left_ = false;
  double inRoom_ = 0;
  /** Where the own Operative stood when it was first seen alive. */
  base::Json home_;
  double opening_ = 0;
  /** Whether the Program on the ultimate's slot is bought. */
  bool ultimate_ = false;
  double played_ = 0;
};

}  // namespace

TapeHand victoryHand(base::Fn<double()> random) {
  const auto hand = base::create<Victory>(std::move(random));
  return [hand](base::Record<base::Json> frame, double index) {
    return hand->play(base::Json(frame), index);
  };
}

std::string victoryContent() {
  std::string dir;
  for (double i = 0;; i++) {
    dir = base::cat((std::filesystem::temp_directory_path() / "cl-tape-content-").string(), i);
    if (std::filesystem::create_directory(dir)) break;
  }
  std::filesystem::copy(base::contentPath(""), dir, std::filesystem::copy_options::recursive);
  const std::string path = base::cat(dir, "/modes.json");
  const base::Json modes = base::Json::parse(base::readTextFile(path));
  for (const base::Json& mode : modes.asObject().values()) {
    const base::JsonObject overrides = object(mode["balanceOverrides"]);
    const base::JsonObject structures = object(base::Json(overrides)["structures"]);
    for (const char* kind : {"outer", "middle", "gate", "core"}) {
      const base::JsonObject weak = object(base::Json(structures)[kind]).clone();
      weak.set("integrity", 60);
      structures.set(kind, weak);
    }
    overrides.set("structures", structures);
    mode.asObject().set("balanceOverrides", overrides);
  }
  base::writeTextFile(path, modes.stringify(2));
  return dir;
}

}  // namespace cl::client
