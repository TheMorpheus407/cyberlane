// Script packages as players of a headless match. A seat whose bot type is "lua:<package>" is played by that
// package of content/scripts, running in the script host exactly as it would in a player's client: it gets the
// seat's filtered view and nothing else, and its commands pass the host's level check before they are submitted.
//
// A session belongs to one match. Every script gets a fresh Lua runtime, so that a script's behaviour depends
// on the match and not on what ran in the process before.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/api.h"
#include "bots/builds.h"
#include "league/content.h"
#include "league/match.h"
#include "script/host.h"

namespace cl::league {

inline const std::string SCRIPT_PREFIX = "lua:";
/** "gen:<build>": the generic script package (content/scripts/bot-generic) playing a build it is handed. */
inline const std::string GENERIC_PREFIX = "gen:";
inline const std::string GENERIC_PACKAGE = "bot-generic";
/** "ts:<build>": the TypeScript build bot (generic tactic) playing a build that is not in the register. */
inline const std::string TS_PREFIX = "ts:";
/**
 * "ord:<script>:<build>": the example script bot-<script> with the purchase order of a build from the book in
 * place of its own (its kit and its tactics stay). This is how an order is tried before it is written down.
 */
inline const std::string ORDER_PREFIX = "ord:";

bool isScript(std::string type);

/** Builds by name, for bot types that play a build given in full (`gen:<name>`, `ts:<name>`). */
using BuildBook = base::Record<base::Ref<bots::BuildSpec>>;

/** The build a type names, if it names one: from the book, else from the register of @cyberlane/botclient. */
base::Null<base::Ref<bots::BuildSpec>> buildOf(std::string type, BuildBook book = {});

/** What a script did in a match, for the summary. */
struct ScriptReport {
  double seat;
  std::string name;
  std::string hash;
  /** Null if the script ran to the end of the match. */
  base::Null<base::Ref<script::HaltReason>> halted;
  double windows;
  double instructionsPeak;
  double instructionsMean;
  double memoryPeakBytes;
  double commands;
  double blocked;
  /** Measured time in seconds: packing views, and the Lua side (unpacking and the script). */
  double packSeconds;
  double luaSeconds;
  /** Lines the script printed: the first twenty, the last ten, and how many between them were dropped. */
  base::Array<std::string> log;
  base::Array<std::string> logTail;
  double logDropped;
};
CL_FIELDS(ScriptReport, seat, name, hash, halted, windows, instructionsPeak, instructionsMean, memoryPeakBytes, commands, blocked, packSeconds,
          luaSeconds, log, logTail, logDropped);

class ScriptSession {
 public:
  virtual ~ScriptSession() = default;
  virtual base::Ref<bots::Bot> createBot(base::Ref<BotSpec> spec, base::Ref<bots::BotInit> init) = 0;
  virtual base::Array<base::Ref<ScriptReport>> report() = 0;
};

/** Opens a session with `count` fresh runtimes (one per seat that a script will play). */
base::Ref<ScriptSession> openScripts(double count);

struct ScriptMatchResult : MatchResult {
  base::Array<base::Ref<ScriptReport>> scripts;
};
CL_FIELDS_EXTENDS(ScriptMatchResult, MatchResult, scripts);

/** runMatch for rosters that may name script packages. Without any, it is runMatch. */
base::Ref<ScriptMatchResult> runScriptMatch(base::Ref<MatchContent> content, base::Ref<MatchOptions> options);

/**
 * A team of one bot type on the lanes of the mode's default roster. For script packages the seat that the
 * default roster gives to a jungler plays the jungle; every other seat plays its lane.
 */
base::Array<base::Ref<BotSpec>> teamOf(base::Ref<MatchContent> content, std::string type, BuildBook book = {});

/** One line per script that did not run to the end, empty if all did. */
base::Array<std::string> haltLines(base::Array<base::Ref<ScriptReport>> scripts);

}  // namespace cl::league
