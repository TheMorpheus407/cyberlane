// RuntimeView, INSTRUCTION_LIMIT, SWITCHES, median (with RuntimeState, RuntimeStats) of packages/client/src/scripts/runtime.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#pragma once

#include <string>

#include "base/base.h"
#include "client/scripts/levels.h"
#include "client/scripts/library.h"
#include "script/control.h"

namespace cl::client {

base::Array<script::SwitchDomain> SWITCHES();

/** Instructions a window may use (the host's default limit), for the budget display. */
inline constexpr double INSTRUCTION_LIMIT = 2000000;

CL_ENUM(RuntimeState, starting, running, paused, halted, refused);

struct RuntimeStats {
  /** Views handed to the script, and answers that came back. */
  double windows;
  double answers;
  /** Commands handed to the command path. */
  double commands;
  /** Answers with commands that came after the next view (one window late: sent; more: dropped). */
  double lateAnswers;
  /** Commands sent from answers that were one window late (they are expected to land one window on). */
  double lateCommands;
  /** Commands not sent: from answers two or more windows late, beyond the per-window cap, or refused by the command path. */
  double dropped;
  /** Acknowledged commands: stamped with the window of their view, or with a later one. */
  double onTime;
  double missed;
  /** Milliseconds from the arrival of a view to its commands handed to the connection (the last 300 answers with commands). */
  base::Array<double> answerMs;
  /** Milliseconds from the arrival of a view to the script's answer back on the page, with or without commands (the last 300). */
  base::Array<double> roundTripMs;
  /** Milliseconds the worker spent on a window, packing the view and running the script (the last 300). */
  base::Array<double> workerMs;
  double instructionsLast;
  double instructionsPeak;
  double memoryBytes;
};
CL_FIELDS(RuntimeStats, windows, answers, commands, lateAnswers, lateCommands, dropped, onTime, missed, answerMs, roundTripMs, workerMs,
          instructionsLast, instructionsPeak, memoryBytes);

struct RuntimeView {
  std::string name;
  PackageLevel level;
  std::string hash;
  RuntimeState state;
  /** Why the script does not run: the halt's or the refusal's sentence. */
  base::Null<std::string> reason;
  /** The Lua error behind a halt, with file and line where it names them. */
  base::Null<base::Ref<ErrorPlace>> place;
  bool paused;
  /** Which domains the package's level permits at all, and the player's switches. */
  base::Record<bool, script::SwitchDomain> domains;
  base::Record<bool, script::SwitchDomain> switches;
  /** Domains in which the hand has priority right now, and for how many seconds more. */
  base::Array<script::SwitchDomain> hand;
  double handSeconds;
  base::Ref<RuntimeStats> stats;
  /** The script's last lines of output, oldest first. */
  base::Array<std::string> log;
};
CL_FIELDS(RuntimeView, name, level, hash, state, reason, place, paused, domains, switches, hand, handSeconds, stats, log);

/** Median of a list of measurements; 0 for none. */
double median(base::Array<double> values);

}  // namespace cl::client
