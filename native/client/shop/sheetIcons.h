// Pure icon lookup for the shop character sheet. Only icon bindings and universal fallbacks live here;
// everything else on the sheet is driven generically from @cyberlane/sim's catalogue and block registry.
#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/sheetCopy.h"
#include "sim/shop/types.h"

namespace cl::client {

CL_ENUM(StatIconSpecAtlas, base_, extra);

struct StatIconSpec {
  StatIconSpecAtlas atlas;
  double col;
  double row;
};
CL_FIELDS(StatIconSpec, atlas, col, row);

/** Universal fallback cell in stats-extra.webp for any stat added in future core updates. */
base::Ref<StatIconSpec> FALLBACK_STAT_ICON();

base::Null<std::string> statIconTile(std::string statId);

base::Ref<StatIconSpec> statIconSpec(std::string statId);

CL_ENUM(SectionIconSpecSection, body, programs, passives);

base::Ref<StatIconSpec> sectionIconSpec(SectionIconSpecSection section);

/** Strip numeric instance suffixes ("sharpshot-2" -> "sharpshot") before matching passive icon overrides. */
base::Null<std::string> passiveIconTile(std::string programId);

/** Optional dedicated shop tile for any block (falls back to PROGRAM_ICONS for round16 tiles). */
std::string blockIconTile(std::string block);

/** Shop-tile override for a Program (used when its primary mechanic has a dedicated shop tile). */
base::Null<std::string> programShopTile(std::string programId, base::Null<std::string> mainBlock, bool isPassive);

std::string familyIconTile(ShopFamily family);

std::string stepIconTile(std::string block, std::string field, sim::StepKind kind);

}  // namespace cl::client
