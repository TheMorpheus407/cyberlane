// The adapter that puts the translated rules core (native/sim) behind the replayer's Core (core.h), and main() of the
// sim replayer. Written by hand, not translated: README.md in this folder says what each method calls.
//
// The state hash: this program is linked without native/sim/math/hash.cpp. createHasher below is the same arithmetic
// as packages/sim/src/math/hash.ts (and base::StateHash), and while hashWords() runs it also writes every word it is
// fed into a list, so that a divergence can be explained field by field. No line of the translated core knows.
//
// Players: bots and the script host are not part of the first round, so every seat is replayed from its recorded
// commands (player() returns null); `replay --players` is for when native/bots and native/script exist.
#include <bit>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "base/base.h"
#include "core.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/math/hash.h"
#include "sim/programs/scaling.h"
#include "sim/systems/commands.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/types.h"
#include "sim/view/view.h"
#include "sim/world/world.h"

namespace cl::sim {
namespace {

/** Where the words go while the replayer asks for them; null otherwise. One match is driven from one thread. */
thread_local std::vector<std::uint32_t>* tapped = nullptr;

class TappedHasher : public Hasher {
 public:
  void num(double v) override {
    // Normalise -0 to 0; both behave identically in the rules.
    const auto bits = std::bit_cast<std::uint64_t>(v == 0 ? 0.0 : v);
    word(static_cast<std::uint32_t>(bits));
    word(static_cast<std::uint32_t>(bits >> 32U));
  }
  void int_(double v) override { word(base::toUint32(v)); }
  void bool_(bool v) override { word(v ? 1U : 0U); }
  void str(std::string_view v) override {
    const std::u16string units = base::toUtf16(v);
    word(static_cast<std::uint32_t>(units.size()));
    for (const char16_t unit : units) word(unit);
  }
  std::string digest() override { return base::padStart(base::toString(h1, 16), 8, "0") + base::padStart(base::toString(h2, 16), 8, "0"); }

 private:
  void word(std::uint32_t w) {
    if (tapped != nullptr) tapped->push_back(w);
    h1 = (h1 ^ w) * 0x01000193U;
    h2 = ((h2 ^ w) + 0x9e3779b9U) * 0x85ebca6bU;
    h2 ^= h2 >> 15U;
  }
  std::uint32_t h1 = 0x811c9dc5U;
  std::uint32_t h2 = 0x01000193U;
};

}  // namespace

base::Ref<Hasher> createHasher() {
  return base::create<TappedHasher>();
}

}  // namespace cl::sim

namespace cl::oracle {
namespace {

namespace sim = cl::sim;

/** What packages/league/src/content.ts, loadContent, makes of a map, a mode and the two patches. */
struct Content {
  base::Ref<sim::MapData> map;
  base::Ref<sim::BalanceData> balance;
  base::Ref<sim::ModeData> mode;
  base::Ref<sim::PricingData> pricing;
};

Content loadContent(const std::string& mapId, const std::string& modeId, const std::string& balancePatch, const std::string& pricingPatch) {
  if (!base::RegExp("^[a-z0-9-]+$").test(mapId)) throw std::runtime_error("invalid map id \"" + mapId + "\"");
  const auto modes = base::fromJson<base::Record<base::Ref<sim::ModeData>>>(base::readJsonFile(base::contentPath("modes.json")));
  if (!modes.has(modeId)) throw std::runtime_error("unknown mode \"" + modeId + "\"");
  const auto mode = modes[modeId];
  if (!mode->maps.includes(mapId)) throw std::runtime_error("mode " + modeId + " is not played on " + mapId);
  auto balance = base::fromJson<base::Ref<sim::BalanceData>>(base::readJsonFile(base::contentPath("balance.json")));
  if (!balancePatch.empty()) balance = sim::mergeBalance(balance, base::Json::parse(balancePatch));
  const auto pricing = base::fromJson<base::Ref<sim::PricingData>>(base::readJsonFile(base::contentPath("pricing.json")));
  if (!pricingPatch.empty()) {
    const base::Json values = base::Json::parse(pricingPatch);
    for (const auto& name : values.asObject().keys()) {
      if (!values[name].isNumber()) throw std::runtime_error("CYBERLANE_PRICING: \"" + name + "\" must be a number");
      const auto before = pricing->coefficients.get(name);
      pricing->coefficients.set(
          name, base::make<sim::PricingCoefficient>(
                    {.value = values[name].asNumber(), .why = before.has() ? (*before)->why : std::string("set through CYBERLANE_PRICING")}));
    }
  }
  const auto map = base::fromJson<base::Ref<sim::MapData>>(base::readJsonFile(base::contentPath("maps/" + mapId + ".json")));
  return {map, balance, mode, pricing};
}

class SimCore : public Core {
 public:
  explicit SimCore(const Value& header) {
    const Content content = loadContent(header.stringAt("map", ""), header.stringAt("mode", ""), header.stringAt("balancePatch", ""),
                                        header.stringAt("pricingPatch", ""));
    ctx_ = sim::createContext(content.map, content.balance, content.mode, content.pricing);
    world_ = sim::createWorld(ctx_, header.numberAt("seed", 0));
  }

  int seats() const override { return static_cast<int>(ctx_->seats); }
  int windowTicks() const override { return static_cast<int>(ctx_->windowTicks); }
  int64_t tick() const override { return static_cast<int64_t>(world_->tick); }
  std::string winner() const override {
    if (world_->winner == sim::WINNER_NONE) return "";
    if (world_->winner == sim::WINNER_DRAW) return "draw";
    return base::str(sim::teamName(world_->winner));
  }

  void submit(int seat, std::string_view commandJson) override { sim::submitCommand(ctx_, world_, seat, base::Json::parse(commandJson)); }
  void step() override { sim::step(ctx_, world_); }
  std::string hash() override { return sim::hashWorld(world_); }
  std::vector<uint32_t> hashWords() override {
    std::vector<uint32_t> words;
    sim::tapped = &words;
    try {
      sim::hashWorld(world_);
    } catch (...) {
      sim::tapped = nullptr;
      throw;
    }
    sim::tapped = nullptr;
    return words;
  }
  std::string view(int seat) override { return base::stringify(sim::buildPlayerView(ctx_, world_, seat)); }
  std::string events() override { return base::stringify(world_->events); }
  std::unique_ptr<Player> player(int /*seat*/, const Value& /*spec*/) override { return nullptr; }

 private:
  base::Ref<sim::MatchContext> ctx_;
  base::Ref<sim::World> world_;
};

std::unique_ptr<Core> makeSim(const Value& header) {
  return std::make_unique<SimCore>(header);
}

}  // namespace
}  // namespace cl::oracle

int main(int argc, char** argv) {
  return cl::oracle::replayMain(argc, argv, "sim", &cl::oracle::makeSim);
}
