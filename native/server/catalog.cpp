// The modes and maps a room can choose from, read once from content/ through the headless runner's loader.
#include "server/catalog.h"

namespace cl::server {

ContentCatalog::ContentCatalog(std::string dir) : dir(dir) {
  const auto raw = base::parse<base::Record<base::Ref<sim::ModeData>>>(base::readTextFile(dir + "/modes.json"));
  // A Map, so that ids coming from clients ("constructor", "__proto__") never reach Object.prototype.
  for (const auto& id : raw.keys()) modes.set(id, raw[id]);
}

base::Array<base::Ref<protocol::ModeInfo>> ContentCatalog::modeInfos() {
  return modes.entries().toArray().map([](const auto& entry) {
    const auto& [id, m] = entry;
    return base::make<protocol::ModeInfo>({
        .id = id,
        .maps = m->maps.slice(),
        .teamSize = m->teamSize,
        .windowTicks = m->windowTicks,
        .automation = m->automation,
    });
  });
}

base::Opt<base::Ref<sim::ModeData>> ContentCatalog::mode(std::string id) {
  return modes.get(id);
}

bool ContentCatalog::has(std::string modeId, std::string mapId) {
  const auto m = modes.get(modeId);
  return m.has() && (*m)->maps.includes(mapId);
}

/** Map, balance and mode for a match; loaded once per pair and shared (the match never changes content). */
base::Ref<league::MatchContent> ContentCatalog::load(std::string modeId, std::string mapId) {
  const auto key = base::cat(modeId, "/", mapId);
  auto c = cache.get(key);
  if (!c) {
    c = league::loadContent(mapId, modeId, this->dir);
    cache.set(key, *c);
  }
  return *c;
}

base::Ref<MatchBasis> ContentCatalog::basis(std::string modeId, std::string mapId) {
  const auto key = base::cat(modeId, "/", mapId);
  auto b = bases.get(key);
  if (!b) {
    b = createMatchBasis(load(modeId, mapId));
    bases.set(key, *b);
  }
  return *b;
}

}  // namespace cl::server
