// Matches of script packages on several processes, with a journal: the script league's counterpart to
// search/pool.ts. A process per worker (each script needs a WebAssembly instance of its own, and a process
// keeps a crash to itself), never more than eight; jobs go to whichever worker is free.
//
// The journal holds one line per finished match under the key of scriptLeague.pairingKey: the pairing, the
// builds it names, the content files and a fingerprint of the code. A run started again answers what it has
// from the file. Results come back in the order of the jobs.
//
// Designed for the port (port/design/port-league.md, "meta/luaPool.ts"): the processes are the threads of a Runner
// (league/runner.h), each script gets a Lua state of its own on its thread, and `run` returns when every job is done.
// What a worker process did (meta/luaWorker.ts) is the runner's work here. A crash of the script host is no longer
// kept to one process; the native host has no WebAssembly instance to lose.
#pragma once

#include <string>

#include "base/base.h"
#include "league/content.h"
#include "league/scriptLeague.h"
#include "league/scripts.h"

namespace cl::league {

inline constexpr double MAX_PROCESSES = 12;

struct LuaJob : Pairing {
  std::string map;
  std::string mode;
};
CL_FIELDS_EXTENDS(LuaJob, Pairing, map, mode);

struct LuaPoolStats {
  double played;
  double fromJournal;
  double cpuSeconds;
  double gameMinutes;
};
CL_FIELDS(LuaPoolStats, played, fromJournal, cpuSeconds, gameMinutes);

/** The interface of the TypeScript: `run` and `close` are overridden, `stats` and `processes` are fields. */
class LuaPool {
 public:
  virtual ~LuaPool() = default;
  /** Plays the jobs; `book` holds the builds that `gen:`, `ts:` and `ord:` types name. */
  virtual base::Array<base::Ref<MatchRecord>> run(base::Array<base::Ref<LuaJob>> jobs, BuildBook book,
                                                  base::Opt<base::Fn<void(double, double)>> onProgress = base::none) = 0;
  virtual void close() = 0;
  base::Ref<LuaPoolStats> stats = base::make<LuaPoolStats>({.played = 0, .fromJournal = 0, .cpuSeconds = 0, .gameMinutes = 0});
  double processes = 0;
};

struct LuaPoolOptions {
  /** Worker processes; 0 plays in this process. */
  base::Opt<double> processes = base::none;
  base::Opt<std::string> journal = base::none;
  base::Opt<double> maxMinutes = base::none;
};
CL_FIELDS(LuaPoolOptions, processes, journal, maxMinutes);

base::Ref<MatchContent> contentOf(std::string map, std::string mode);
base::Ref<LuaPool> createLuaPool(base::Ref<LuaPoolOptions> options = base::make<LuaPoolOptions>({}));

}  // namespace cl::league
