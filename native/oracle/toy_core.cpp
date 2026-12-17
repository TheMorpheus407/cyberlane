// The toy core: the C++ twin of createToyReference in port/oracle/lib/core.ts, line for line. It is not a game. It
// exists so that recorder, replayer and explainer can be tested end to end before native/sim is translated: a few
// seats that walk and buy, a state hash over ints, doubles, booleans and strings, views, events, refused commands.
//
// Built with -DTOY_FAULT=<n> it carries one deliberate mistake, which the self-test (check.sh) must find:
//   1  movement adds the step in x with a different rounding (a wrong double in the state)
//   2  income is paid one tick late (a wrong int a second after the start)
//   3  the view shows other seats at any distance (state right, a view wrong)
//   4  an "arrived" event carries the tick after the right one (state and views right, events wrong)
//   5  the player answers a full purse with "blade" instead of "crown" (the core right, a player wrong)
#include <cmath>
#include <map>
#include <stdexcept>

#include "core.h"
#include "hash.h"

#ifndef TOY_FAULT
#define TOY_FAULT 0
#endif

namespace cl::oracle {
namespace {

struct ToySeat {
  double x = 0;
  double y = 0;
  double goalX = 0;
  double goalY = 0;
  bool moving = false;
  int64_t credits = 0;
  std::vector<std::string> items;
  int64_t nextSeq = 0;
};

struct ToyCommand {
  int seat = 0;
  int64_t seq = 0;
  std::string type;
  double x = 0;
  double y = 0;
  std::string item;
};

std::string num(double v) {
  return writeJson(Value::number(v));
}

class ToyPlayer : public Player {
 public:
  std::string onWindow(std::string_view viewJson) override {
    const Value view = parseJson(viewJson);
    std::string out = "[";
    const auto push = [&out](const std::string& cmd) {
      if (out.size() > 1) out += ",";
      out += cmd;
    };
    if (!view.find("winner")->isNull()) return "[]";
    const auto t = static_cast<int64_t>(view.numberAt("tick", 0));
    const auto seat = static_cast<int64_t>(view.numberAt("seat", 0));
    const Value& self = *view.find("self");
    if (!self.find("moving")->asBool()) {
      const int64_t k = t / 3 + seat * 7;
      push("{\"type\":\"move\",\"x\":" + num(static_cast<double>(5 + (k * 37) % 60)) + ",\"y\":" + num(5.5 + static_cast<double>((k * 11) % 30)) +
           "}");
    }
    static const char* shelf[3] = {"boots", "blade", "hat"};
    if (t > 0 && t % 300 == 0) push(std::string("{\"type\":\"buy\",\"item\":\"") + shelf[(t / 300 + seat) % 3] + "\"}");
    if (seat == 1 && t % 300 == 150) push("{\"type\":\"dance\"}");
    if (self.numberAt("credits", 0) >= 400) push(TOY_FAULT == 5 ? "{\"type\":\"buy\",\"item\":\"blade\"}" : "{\"type\":\"buy\",\"item\":\"crown\"}");
    if (!view.find("others")->items().empty() && t % 60 == 30) push("{\"type\":\"stop\"}");
    return out + "]";
  }
};

class ToyCore : public Core {
 public:
  explicit ToyCore(const Value& header) {
    seed_ = static_cast<int64_t>(header.numberAt("seed", 0));
    const int seats = header.stringAt("mode", "") == "duo" ? 2 : 4;
    for (int i = 0; i < seats; i++) {
      ToySeat p;
      p.x = 10 + 7.5 * i + static_cast<double>(seed_ % 7) * 0.1;
      p.y = 20 - 3.25 * i;
      players_.push_back(p);
    }
    seatEvents_.resize(players_.size());
  }

  int seats() const override { return static_cast<int>(players_.size()); }
  int windowTicks() const override { return kWindowTicks; }
  int64_t tick() const override { return tick_; }
  std::string winner() const override { return winner_; }

  void submit(int seat, std::string_view commandJson) override {
    if (seat < 0 || seat >= seats() || !winner_.empty()) return;
    ToySeat& p = players_[static_cast<size_t>(seat)];
    const int64_t seq = p.nextSeq++;
    const Value c = parseJson(commandJson);
    const Value* type = c.find("type");
    ToyCommand cmd;
    cmd.seat = seat;
    cmd.seq = seq;
    bool ok = false;
    if (type != nullptr && type->type() == Value::Type::String) {
      cmd.type = type->asString();
      const Value* x = c.find("x");
      const Value* y = c.find("y");
      const Value* item = c.find("item");
      if (cmd.type == "move" && x != nullptr && y != nullptr && x->type() == Value::Type::Number && y->type() == Value::Type::Number) {
        cmd.x = x->asNumber();
        cmd.y = y->asNumber();
        ok = true;
      } else if (cmd.type == "stop") {
        ok = true;
      } else if (cmd.type == "buy" && item != nullptr && item->type() == Value::Type::String) {
        cmd.item = item->asString();
        ok = true;
      }
    }
    if (!ok) {
      seatEvents_[static_cast<size_t>(seat)].push_back("{\"type\":\"rejected\",\"tick\":" + std::to_string(tick_) +
                                                       ",\"seq\":" + std::to_string(seq) + ",\"reason\":\"malformed\"}");
      return;
    }
    buffer_.push_back(cmd);
  }

  void step() override {
    if (!winner_.empty()) return;
    if (tick_ % kWindowTicks == 0) {
      events_.clear();
      for (auto& list : seatEvents_) list.clear();
      std::vector<ToyCommand> waiting;
      waiting.swap(buffer_);
      for (const ToyCommand& env : waiting) {
        if (winner_.empty()) apply(env);
      }
    }
    for (size_t i = 0; i < players_.size(); i++) {
      ToySeat& p = players_[i];
      if (p.moving) {
        const double dx = p.goalX - p.x;
        const double dy = p.goalY - p.y;
        const double d = std::sqrt(dx * dx + dy * dy);
        if (d <= kSpeed) {
          p.x = p.goalX;
          p.y = p.goalY;
          p.moving = false;
          events_.push_back("{\"type\":\"arrived\",\"tick\":" + std::to_string(TOY_FAULT == 4 ? tick_ + 1 : tick_) +
                            ",\"seat\":" + std::to_string(i) + "}");
        } else {
#if TOY_FAULT == 1
          p.x += dx * (kSpeed / d);
#else
          p.x += (dx / d) * kSpeed;
#endif
          p.y += (dy / d) * kSpeed;
        }
      }
      if (tick_ % 30 == (TOY_FAULT == 2 ? 0 : 29)) p.credits += 10 + static_cast<int64_t>(std::floor(p.x / 8));
    }
    tick_++;
  }

  std::string hash() override {
    WordHasher h;
    feed(h);
    return h.digest();
  }

  std::vector<uint32_t> hashWords() override {
    std::vector<uint32_t> words;
    WordHasher h(&words);
    feed(h);
    return words;
  }

  std::string view(int seat) override {
    const ToySeat& me = players_[static_cast<size_t>(seat)];
    std::string out = "{\"tick\":" + std::to_string(tick_) + ",\"seat\":" + std::to_string(seat) +
                      ",\"winner\":" + (winner_.empty() ? "null" : "\"" + winner_ + "\"");
    out += ",\"self\":{\"x\":" + num(me.x) + ",\"y\":" + num(me.y) + ",\"moving\":" + (me.moving ? "true" : "false") +
           ",\"credits\":" + std::to_string(me.credits) + ",\"items\":[";
    for (size_t i = 0; i < me.items.size(); i++) out += (i > 0 ? ",\"" : "\"") + me.items[i] + "\"";
    out += "]},\"others\":[";
    bool first = true;
    for (size_t i = 0; i < players_.size(); i++) {
      const ToySeat& p = players_[i];
      if (static_cast<int>(i) == seat) continue;
      if (TOY_FAULT != 3 && std::sqrt((p.x - me.x) * (p.x - me.x) + (p.y - me.y) * (p.y - me.y)) > 12) continue;
      if (!first) out += ",";
      first = false;
      out += "{\"seat\":" + std::to_string(i) + ",\"x\":" + num(std::floor(p.x * 100) / 100) + ",\"y\":" + num(std::floor(p.y * 100) / 100) + "}";
    }
    out += "],\"events\":" + join(seatEvents_[static_cast<size_t>(seat)]) + "}";
    return out;
  }

  std::string events() override { return join(events_); }

  std::unique_ptr<Player> player(int, const Value& spec) override {
    if (spec.stringAt("type", "") != "toy") return nullptr;
    return std::make_unique<ToyPlayer>();
  }

 private:
  static constexpr int kWindowTicks = 3;
  static constexpr double kSpeed = 0.15;

  int64_t seed_ = 0;
  int64_t tick_ = 0;
  std::string winner_;
  std::vector<ToySeat> players_;
  std::vector<ToyCommand> buffer_;
  std::vector<std::string> events_;
  std::vector<std::vector<std::string>> seatEvents_;

  static std::string join(const std::vector<std::string>& list) {
    std::string out = "[";
    for (size_t i = 0; i < list.size(); i++) out += (i > 0 ? "," : "") + list[i];
    return out + "]";
  }

  void feed(WordHasher& h) const {
    h.integer(tick_);
    h.integer(seed_);
    h.str(utf16(winner_));
    h.integer(static_cast<int64_t>(players_.size()));
    for (size_t i = 0; i < players_.size(); i++) {
      const ToySeat& p = players_[i];
      h.integer(static_cast<int64_t>(i));
      h.num(p.x);
      h.num(p.y);
      h.boolean(p.moving);
      h.num(p.goalX);
      h.num(p.goalY);
      h.integer(p.credits);
      h.integer(p.nextSeq);
      h.integer(static_cast<int64_t>(p.items.size()));
      for (const std::string& item : p.items) h.str(utf16(item));
    }
    h.integer(static_cast<int64_t>(buffer_.size()));
    for (const ToyCommand& env : buffer_) {
      h.integer(env.seat);
      h.integer(env.seq);
      h.str(utf16(env.type));
    }
  }

  void apply(const ToyCommand& env) {
    ToySeat& p = players_[static_cast<size_t>(env.seat)];
    if (env.type == "move") {
      p.goalX = env.x;
      p.goalY = env.y;
      p.moving = true;
    } else if (env.type == "stop") {
      p.moving = false;
    } else if (env.type == "buy") {
      static const std::map<std::string, int64_t> prices = {{"boots", 40}, {"blade", 90}, {"crown", 400}};
      const auto price = prices.find(env.item);
      if (price == prices.end() || p.credits < price->second) {
        seatEvents_[static_cast<size_t>(env.seat)].push_back("{\"type\":\"rejected\",\"tick\":" + std::to_string(tick_) +
                                                             ",\"seq\":" + std::to_string(env.seq) + ",\"reason\":\"" +
                                                             (price == prices.end() ? "unknownItem" : "tooExpensive") + "\"}");
        return;
      }
      p.credits -= price->second;
      p.items.push_back(env.item);
      events_.push_back("{\"type\":\"purchase\",\"tick\":" + std::to_string(tick_) + ",\"seat\":" + std::to_string(env.seat) + ",\"item\":\"" +
                        env.item + "\",\"cost\":" + std::to_string(price->second) + "}");
      if (env.item == "crown") {
        winner_ = env.seat % 2 == 0 ? "A" : "B";
        events_.push_back("{\"type\":\"matchEnd\",\"tick\":" + std::to_string(tick_) + ",\"winner\":\"" + winner_ + "\"}");
      }
    }
  }
};

std::unique_ptr<Core> makeToy(const Value& header) {
  return std::make_unique<ToyCore>(header);
}

}  // namespace
}  // namespace cl::oracle

int main(int argc, char** argv) {
  return cl::oracle::replayMain(argc, argv, "toy", &cl::oracle::makeToy);
}
