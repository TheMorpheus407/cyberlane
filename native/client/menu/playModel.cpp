#include "client/menu/playModel.h"

namespace cl::client {

static base::Record<std::string> MODE_LABELS();
static base::Record<std::string> MAP_LABELS();

static base::Record<std::string> MODE_LABELS() {
  static thread_local const base::Record<std::string> value = {
      {"4v4", "4 vs 4"}, {"4v4-human", "4 vs 4 (human window)"}, {"2v2", "2 vs 2"}, {"1v1", "1 vs 1"}};
  return value;
}

static base::Record<std::string> MAP_LABELS() {
  static thread_local const base::Record<std::string> value = {{"district", "District"}, {"backstreet", "Backstreet"}};
  return value;
}

std::string modeLabel(std::string id) {
  return MODE_LABELS().get(id).orElse(id);
}

std::string mapLabel(std::string id) {
  return MAP_LABELS().get(id).orElse(id);
}

base::Ref<PlayModelResult> playModel(base::Array<base::Ref<protocol::ModeInfo>> modes, base::Ref<PlayModelDraft> draft) {
  const auto selected = modes.find([&](base::Ref<protocol::ModeInfo> item) { return item->id == draft->mode; });
  const auto preferred = selected ? selected : modes.find([&](base::Ref<protocol::ModeInfo> item) { return item->id == "4v4"; });
  const auto mode = preferred ? preferred : modes.get(0);
  const auto maps = mode ? mode->maps : base::Array<std::string>{};
  const auto map = maps.includes(draft->map) ? draft->map : maps.get(0).orElse("");
  const auto duel = modes.find([&](base::Ref<protocol::ModeInfo> item) { return item->id == "1v1" && item->maps.length() > 0; });
  const auto quick = duel ? duel : mode;
  return base::make<PlayModelResult>({
      .modes = modes.map([&](base::Ref<protocol::ModeInfo> item) {
        const std::string id = item->id;
        return base::make<PlayModelResultModes>({.value = id, .label = modeLabel(id)});
      }),
      .maps = maps.map([&](std::string id) { return base::make<PlayModelResultMaps>({.value = id, .label = mapLabel(id)}); }),
      .mode = mode ? mode->id : "",
      .map = map,
      .quick = quick && !quick->maps.get(0).orElse("").empty() ? base::make<PlayModelResultQuick>({.mode = quick->id, .map = quick->maps[0]})
                                                               : base::Null<base::Ref<PlayModelResultQuick>>{base::none},
  });
}

base::Ref<HomeModelResult> homeModel(base::Ref<PlayModelResult> play, base::Ref<HomeState> state) {
  return base::make<HomeModelResult>({
      .play = play,
      .name = state->name,
      .code = state->code,
      .identity = state->signedIn ? "account" : "guest",
      .canQueue = state->signedIn,
      .searching = state->searching,
      .displaced = state->displaced,
      .reconnectAccount = !state->signedIn && state->hasProfile,
      .result = state->signedIn ? "" : state->result,
  });
}

}  // namespace cl::client
