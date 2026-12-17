// Records a tape: the client against the match server, both of native/, playing a scripted session, written as the
// replays read them (tapeReplay.h), so that a client or content change can renew the tapes.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

/** The player of a session: from the frame drawn and its number, the intents handed in with the next frame. */
using TapeHand = base::Fn<base::Array<base::Record<base::Json>>(base::Record<base::Json> frame, double index)>;

struct TapeSession {
  std::string scenario;
  /** Makes the hand; `random` is drawn from the seed. */
  base::Fn<TapeHand(base::Fn<double()> random)> hand;
  double seed = 7;
  /** At most this long; a session that comes back from the result screen ends two seconds after that. */
  double seconds = 120;
  /** The server's content directory (the victory's weak structures); absent: the repository's. */
  base::Opt<std::string> contentDir = base::none;
  /** Whether to keep the full frames port/client/samples.py picks (skirmish.frames.jsonl). */
  bool samples = false;
};

/** A session's files, unpacked: the wire is the socket's traffic with views cut to their envelope; no frames without `samples`. */
struct TapeFiles {
  std::string tape, wire, frames;
};

TapeFiles recordTape(const TapeSession& session);

/** Writes the files into native/tests/client/tapes: the wire as it is, tape and frames also packed with `xz -9`. */
void writeTape(const TapeFiles& files, const std::string& scenario);

/** The recording against the files on disk: empty if they are the same, else each file that differs with its first line that does. */
std::string checkTape(const TapeFiles& files, const std::string& scenario);

}  // namespace cl::client
