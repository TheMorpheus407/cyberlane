// Command log of a match: enough to play it again without bots. JSON Lines, one line per command window.
#include "league/log.h"

namespace cl::league {

base::Ref<LogWindow> logWindow(double w, std::string hash, base::Array<base::Ref<sim::CommandEnvelope>> envelopes) {
  const auto entry = base::make<LogWindow>({.w = w, .h = hash});
  if (envelopes.length() > 0) entry->c = envelopes.map([&](base::Ref<sim::CommandEnvelope> e) { return std::tuple{e->seat, e->seq, e->cmd}; });
  return entry;
}

std::string serialiseLog(base::Ref<MatchLog> log) {
  const base::Array<std::string> lines = {base::stringify(log->header)};
  for (const auto& w : log->windows) lines.push(base::stringify(w));
  lines.push(base::stringify(log->end));
  return lines.join("\n") + "\n";
}

base::Ref<MatchLog> parseLog(std::string text) {
  const auto lines = base::split(text, "\n").filter([&](std::string l) { return base::length(l) > 0; });
  if (lines.length() < 2) throw base::Error("log is empty");
  const auto header = base::Json::parse(lines[0]);
  if (header["type"] != "header" || header["format"] != LOG_FORMAT)
    throw base::Error(base::cat("not a Cyberlane command log of format ", LOG_FORMAT));
  const auto end = base::Json::parse(lines[lines.length() - 1]);
  if (end["type"] != "end") throw base::Error("log has no end record (match did not finish writing)");
  const base::Array<base::Json> windows = {};
  for (double i = 1; i < lines.length() - 1; i++) windows.push(base::Json::parse(lines[i]));
  return base::make<MatchLog>({.header = header, .windows = windows, .end = end});
}

}  // namespace cl::league
