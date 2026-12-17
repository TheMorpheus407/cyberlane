// One tape of port/client/record.ts played through the client and held against it frame by frame (tapeReplay.cpp).
#pragma once

#include <string>

#include "base/base.h"
#include "client/session/connection.h"

namespace cl::client {

/**
 * Plays native/tests/client/tapes/<scenario>.tape.jsonl and reports to the running test: the first frame whose
 * messages or parts differ fails it, and at the end the tape must have had `atLeast` frames.
 */
void replayTape(std::string scenario, double atLeast);

/** A frame's `rx` (the socket's events as the tape writes them) as the client's transport reports them. */
base::Array<TransportEvent> eventsOf(base::Json rx);

/** The frame as record.ts hashes it: every part that is an object or a list by itself, the scalars together as `clock`. */
base::Json partsOf(base::Record<base::Json> frame);

base::Json referenceShape(const std::string& part, base::Json value, const base::Json& parts);

/** The parts of the script side (client/scripts), which no tape holds (tests/live/scriptMatch.test.cpp plays them). */
bool scriptSide(const std::string& part);

}  // namespace cl::client
