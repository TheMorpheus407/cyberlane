// The league for script packages: lists of matches between the example bots of content/scripts (and their
// TypeScript models), one record per match, and the tables made from the records.
//
// A match list is plain data, so it can be split over several processes and the records put together again.
#pragma once

#include <string>

#include "base/base.h"
#include "league/content.h"
#include "league/match.h"
#include "league/scripts.h"

namespace cl::league {

/** The eleven example bots, in the order of the tables. */
base::Array<std::string> SCRIPT_BOTS();

/** Example bot to the build of @cyberlane/botclient it was ported from. Snare and Ram have no model. */
base::Record<std::string> MODEL_OF();

struct Pairing {
  /** Bot types of team A and team B: a build name, or lua:<package>. Every seat of a team plays the same. */
  std::string a;
  std::string b;
  double seed;
};
CL_FIELDS(Pairing, a, b, seed);

struct MatchRecord : Pairing {
  std::string map;
  std::string mode;
  bool finished;
  base::Null<std::string> winner;
  double minutes;
  /** Identity of the final state and of all window/seat/sequence/command entries, for host regressions. */
  base::Opt<std::string> finalHash = base::none;
  base::Opt<std::string> commandHash = base::none;
  /** One line per script that was halted. */
  base::Array<std::string> halts;
  /** Null if the replay was not asked for. */
  base::Null<bool> replayIdentical;
  double wallSeconds;
  /** Seconds spent packing views for scripts and inside Lua, summed over all scripts of the match. */
  double packSeconds;
  double luaSeconds;
  double scripts;
  double windows;
  /** The largest number of VM instructions any script used in one window, and the mean over all scripts. */
  double instructionsPeak;
  double instructionsMean;
  double memoryPeakBytes;
  base::Array<double> kills;
  base::Array<double> lastHits;
  base::Array<double> denies;
  base::Array<double> casts;
  /** M5: neutral objectives per team, the takes with the Credit lead at that moment, and the lead by minute. */
  base::Opt<base::Ref<ObjectiveSummary>> objectives = base::none;
  /** Credits earned per team over the match. */
  base::Opt<base::Array<double>> earned = base::none;
};
CL_FIELDS_EXTENDS(MatchRecord, Pairing, map, mode, finished, winner, minutes, finalHash, commandHash, halts, replayIdentical, wallSeconds,
                  packSeconds, luaSeconds, scripts, windows, instructionsPeak, instructionsMean, memoryPeakBytes, kills, lastHits, denies, casts,
                  objectives, earned);

std::string scriptType(std::string name);

base::Ref<MatchRecord> playPairing(base::Ref<MatchContent> content, base::Ref<Pairing> p, bool verify, double maxMinutes = 60, BuildBook book = {});

/** Every bot against its neighbour in the list (the last against the first), so that each plays in every seed. */
base::Array<base::Ref<Pairing>> finishList(base::Array<double> seeds, base::Array<std::string> bots = SCRIPT_BOTS());

/** Every ported bot against its TypeScript model, each seed with the sides swapped. */
base::Array<base::Ref<Pairing>> versusList(base::Array<double> seeds);

/** Every bot against every other, each seed with the sides swapped. */
base::Array<base::Ref<Pairing>> tableList(base::Array<double> seeds, base::Array<std::string> bots = SCRIPT_BOTS());

/** The same team on both sides: eight Lua bots, or their TypeScript models, for the speed comparison. */
base::Array<base::Ref<Pairing>> speedList(base::Array<double> seeds, base::Array<std::string> bots);

/** Two bot types against each other, each seed with the sides swapped. */
base::Array<base::Ref<Pairing>> duelList(std::string a, std::string b, base::Array<double> seeds);

/**
 * The confirmation list: every candidate against every bot of the reference group, each seed with the sides
 * swapped. A candidate is a bot type; the league's search hands over its builds as `gen:<name>`.
 */
base::Array<base::Ref<Pairing>> confirmList(base::Array<std::string> candidates, base::Array<double> seeds,
                                            base::Array<std::string> refs = SCRIPT_BOTS());

/** The probe list: every probe against its twin, each seed with the sides swapped (probes.ts). */
base::Array<base::Ref<Pairing>> probeList(base::Array<std::string> probes, base::Array<double> seeds, base::Fn<std::string(std::string name)> twin);

/**
 * The probes: one row per probe with what it bought instead of Augments, its rate against its twin, the 95 %
 * interval and the verdict against one half.
 */
std::string formatProbes(base::Array<base::Ref<MatchRecord>> records, base::Array<std::string> probes, base::Fn<double(std::string name)> price);

/**
 * Fingerprint of everything besides the content files that decides how a match of scripts goes: the rules core,
 * the TypeScript bots, the script host with its helper library, the script packages, and the match loop.
 * A journal keyed with it never answers a match from before a change to any of them.
 */
std::string codeFingerprint();

/** Key of one match in a journal: the pairing, the builds it names, the content, the code, and how it is played. */
std::string pairingKey(base::Ref<MatchContent> content, base::Ref<Pairing> p, bool verify, double maxMinutes, BuildBook book = {});

/** One line for a duel: how often the first type won, and what both sides did on average. */
std::string formatDuel(base::Array<base::Ref<MatchRecord>> records, std::string a, std::string b);

struct StandingResult {
  double games;
  double wins;
  double rate;
  double low;
  double high;
  double minutes;
};
CL_FIELDS(StandingResult, games, wins, rate, low, high, minutes);

/**
 * Wins of a bot type over a list of records, draws and unfinished matches as halves, with the 95 % Wilson
 * interval of the rate.
 */
base::Ref<StandingResult> standing(base::Array<base::Ref<MatchRecord>> records, std::string type);

/** Share of the matches whose length lies in the target range of the map (spec v3 section 3), and the mean length. */
std::string lengthLine(base::Array<base::Ref<MatchRecord>> records);

/**
 * The confirmation of candidates: one row per candidate with its rate against the reference group, the 95 %
 * interval and the verdict against the 65 % mark, then its rate against each reference bot.
 */
std::string formatConfirm(base::Array<base::Ref<MatchRecord>> records, base::Array<std::string> candidates,
                          base::Array<std::string> refs = SCRIPT_BOTS());

base::Array<std::string> problems(base::Array<base::Ref<MatchRecord>> records);

/** The completion check: one line per match, then what went wrong, if anything. */
std::string formatFinish(base::Array<base::Ref<MatchRecord>> records);

/** Lua bot against its TypeScript model. */
std::string formatVersus(base::Array<base::Ref<MatchRecord>> records);

/** Every bot against every other: one row per bot, then the matrix. */
std::string formatTable(base::Array<base::Ref<MatchRecord>> records, base::Array<std::string> bots = SCRIPT_BOTS());

/** Game minutes per second of computing, and where the time goes. */
std::string formatSpeed(base::Array<base::Ref<MatchRecord>> records);

}  // namespace cl::league
