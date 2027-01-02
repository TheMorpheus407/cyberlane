// The modes and maps a room can choose from, read once from content/ through the headless runner's loader.
#pragma once

#include <string>

#include "base/base.h"
#include "league/content.h"
#include "protocol/messages.h"
#include "server/basis.h"
#include "sim/content/data.h"

namespace cl::server {

class ContentCatalog {
 private:
  const base::Map<std::string, base::Ref<sim::ModeData>> modes;
  const base::Map<std::string, base::Ref<league::MatchContent>> cache;
  const base::Map<std::string, base::Ref<MatchBasis>> bases;

  const std::string dir;

 public:
  explicit ContentCatalog(std::string dir = league::CONTENT_DIR());

  base::Array<base::Ref<protocol::ModeInfo>> modeInfos();

  base::Opt<base::Ref<sim::ModeData>> mode(std::string id);

  bool has(std::string modeId, std::string mapId);

  /** Map, balance and mode for a match; loaded once per pair and shared (the match never changes content). */
  base::Ref<league::MatchContent> load(std::string modeId, std::string mapId);

  /** What the matches of a pair have in common (basis.h); built once per pair and shared. */
  base::Ref<MatchBasis> basis(std::string modeId, std::string mapId);
};

}  // namespace cl::server
