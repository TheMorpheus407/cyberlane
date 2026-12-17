// Plays a command log again without bots and compares the state hash at every window boundary.
#include "league/replay.h"

#include "league/match.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/types.h"
#include "sim/world/world.h"

namespace cl::league {

base::Ref<ReplayResult> replayMatch(base::Ref<MatchContent> content, base::Ref<MatchLog> log) {
  const base::Array<std::string> problems = {};
  const auto fp = log->header["content"];
  if (fp["map"] != content->fingerprint->map) problems.push("the map file differs from the one the log was recorded with");
  if (fp["balance"] != content->fingerprint->balance) problems.push("balance.json differs from the one the log was recorded with");
  if (fp["mode"] != content->fingerprint->mode) problems.push("the mode definition differs from the one the log was recorded with");
  if (fp["pricing"] != content->fingerprint->pricing) problems.push("pricing.json differs from the one the log was recorded with");
  const auto ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  const auto world = sim::createWorld(ctx, log->header["seed"].asNumber());
  const auto result = base::make<ReplayResult>({.ok = false,
                                                .windowsChecked = 0,
                                                .firstMismatch = -1,
                                                .expected = "",
                                                .actual = "",
                                                .finalTick = 0,
                                                .finalHash = "",
                                                .winner = base::none,
                                                .problems = problems});
  for (const auto& entry : log->windows) {
    const auto hash = sim::hashWorld(world);
    result->windowsChecked++;
    if (hash != entry["h"]) {
      result->firstMismatch = entry["w"];
      result->expected = entry["h"];
      result->actual = hash;
      problems.push(base::cat("state hash differs at window ", entry["w"], " (tick ", world->tick, ")"));
      break;
    }
    for (const auto& command : entry["c"].isNullish() ? base::JsonArray{} : entry["c"].asArray()) {
      const double seat = command[0].asNumber();
      const double seq = command[1].asNumber();
      const auto cmd = base::castJson<sim::Command>(command[2]);
      sim::resubmitEnvelope(ctx, world, base::make<sim::CommandEnvelope>({.seat = seat, .seq = seq, .window = entry["w"].asNumber(), .cmd = cmd}));
    }
    for (double i = 0; i < ctx->windowTicks && world->winner == sim::WINNER_NONE; i++) sim::step(ctx, world);
  }
  result->finalTick = world->tick;
  result->finalHash = sim::hashWorld(world);
  result->winner = winnerName(world);
  if (result->firstMismatch == -1) {
    if (result->finalHash != log->end["h"]) problems.push("final state hash differs");
    if (result->finalTick != log->end["tick"]) problems.push(base::cat("final tick differs: ", result->finalTick, " instead of ", log->end["tick"]));
    if (base::toJson(result->winner) != log->end["winner"])
      problems.push(base::cat("winner differs: ", base::toJson(result->winner), " instead of ", log->end["winner"]));
  }
  result->ok = problems.length() == 0;
  return result;
}

}  // namespace cl::league
