#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/types.h"

namespace cl::client {

base::Record<std::string, Category> CATEGORY_NAMES();

std::string humanizeName(std::string name);

std::string blockName(std::string id, Blocks blocks);

std::string categoryName(std::string c);

std::string slotTitle(std::string blockId, std::string slot);

/** True when a slot resolves to a non-empty readable plain-words title. */
bool hasSlotTitle(std::string blockId, std::string slot);

std::string paramLabel(std::string blockId, std::string param);

/** True when a parameter resolves to a non-empty readable plain-words label. */
bool hasParamLabel(std::string blockId, std::string param);

std::string valueLabel(std::string value, base::Opt<std::string> param = base::none);

/** Unit text next to a number field. Shares are shown as percentages by the editor instead. */
std::string unitLabel(std::string unit);

/** "share" units are shown as a percentage: 0.3 share -> "30%", 0.02 "share per second" -> "2% per second". */
std::string readout(double value, std::string unit);

/**
 * Text from a spec (summary or doc) for players: remarks about the survey and the spec dropped, `names` and block
 * ids in plain words.
 */
std::string plainText(std::string text, base::Null<std::string> blockId, Blocks blocks);

std::string capitalize(std::string s);

std::string lowerFirst(std::string s);

/** Doc line of a slot without the leading "act.charges: " that names the block it takes. */
std::string slotDoc(std::string doc, Blocks blocks);

base::Array<std::string> orderedSlots(base::Ref<sim::BlockSpec> spec);

}  // namespace cl::client
