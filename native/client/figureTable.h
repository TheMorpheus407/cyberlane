// The Operative figures' display names, from content/figures.json (written by port/client/figures.py from the figures'
// runtime table art/models/operatives/operatives_table.json). The table's shape (heights, run speeds, spring chains,
// clips and markers) belongs to the Figures module; the client's logic reads the one thing it words with: a handle.
// Reference: packages/client/src/figureTable.ts (figureLabel).
#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

/** The display name of a figure (its handle), or the id in capitals. */
std::string figureLabel(std::string id);

}  // namespace cl::client
