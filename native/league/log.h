// Command log of a match: enough to play it again without bots. JSON Lines, one line per command window.
#pragma once

#include <string>
#include <tuple>

#include "base/base.h"
#include "sim/systems/commands.h"

namespace cl::league {

// Format 2 (M3): the header also carries the fingerprint of content/pricing.json, and commands include casts,
// quotes and builds with Programs.
inline constexpr double LOG_FORMAT = 2;

struct LogHeaderContent {
  std::string map;
  std::string balance;
  std::string mode;
  std::string pricing;
};
CL_FIELDS(LogHeaderContent, map, balance, mode, pricing);

struct LogHeader {
  std::string type = "header";
  double format;
  std::string map;
  std::string mode;
  double seed;
  double tickRate;
  double windowTicks;
  base::Ref<LogHeaderContent> content;
};
CL_FIELDS(LogHeader, type, format, map, mode, seed, tickRate, windowTicks, content);

/** State hash at the start of window `w`, and the commands that arrived during it as [seat, seq, command]. */
struct LogWindow {
  double w;
  std::string h;
  base::Opt<base::Array<std::tuple<double, double, sim::Command>>> c = base::none;
};
CL_FIELDS(LogWindow, w, h, c);

struct LogEnd {
  std::string type = "end";
  double tick;
  std::string h;
  base::Null<std::string> winner;
  bool aborted;
};
CL_FIELDS(LogEnd, type, tick, h, winner, aborted);

struct MatchLog {
  base::Json header;
  base::Array<base::Json> windows;
  base::Json end;
};
CL_FIELDS(MatchLog, header, windows, end);

base::Ref<LogWindow> logWindow(double w, std::string hash, base::Array<base::Ref<sim::CommandEnvelope>> envelopes);
std::string serialiseLog(base::Ref<MatchLog> log);
base::Ref<MatchLog> parseLog(std::string text);

}  // namespace cl::league
