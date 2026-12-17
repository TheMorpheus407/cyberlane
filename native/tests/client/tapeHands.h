// The hands that play the tapes' sessions (tapeRecord.h), each a function of the frames it is shown and of the seed.
#pragma once

#include <string>

#include "base/base.h"
#include "tests/client/tapeRecord.h"

namespace cl::client {

/**
 * Every row of the shop's sheet that has a step, wherever it stands (stats, slots, the open drawer's offers), as
 * `{rowKey, up, down}`: the offers of its plus and minus, null where it has none.
 */
base::JsonArray stepRows(const base::Json& sheet);

/**
 * The hand of the tape "skirmish": a build order at home, then a quick match against bots on the first mode the
 * server offers. It loads in a second, walks down its lane, attacks what it meets, places attack-moves, stops, holds
 * the right button, visits the shop and the editor, goes home by the Uplink and once into the enemy's base.
 */
TapeHand skirmishHand(base::Fn<double()> random);

/**
 * The hand of the tape "victory": a duel on the smallest mode, on a server whose structures fall to a few hits
 * (victoryContent). At home it names itself, changes two settings and a key and chooses the mode. In its base it buys a
 * Program on the fourth key, the ultimate's, and casts it, and again twenty seconds on; between the casts it walks down
 * the lane hitting the nearest enemy structure that stands. It reads the result for four seconds, resets the keys and
 * leaves the match, and the room a second later.
 */
TapeHand victoryHand(base::Fn<double()> random);

/**
 * The content the server of "victory" runs on: the repository's, copied into a new temporary directory, with every
 * mode's structures at an integrity of 60, so that a match is won in a minute. Returns the directory.
 */
std::string victoryContent();

}  // namespace cl::client
