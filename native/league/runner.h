// Many matches at once: threads of this process, each with objects of its own. Written for the port, with no
// TypeScript file of its own. In TypeScript the league spread its matches over worker threads (search/pool.ts) and
// over processes (meta/luaPool.ts, cli/scripts.ts, cli/feel.ts); here every tool uses this one runner
// (port/design/port-league.md, "How the tools run many matches").
//
// A job goes to a thread as text and its result comes back as text, as a message to a worker did in JavaScript:
// objects belong to the thread that made them (native/base/ref.h), so nothing else may cross. The work is a plain
// function, which cannot hold an object of the calling thread; what it keeps from one job to the next (a loaded map,
// a script package) is module-level state, which is per thread. Jobs start in their order and results come back in
// the order of the jobs, whatever order they finish in: a run gives the same answer with any number of threads.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::league {

/** The work of a runner: a job's text to its result's text. It runs on the runner's threads. */
using JobWork = std::string (*)(std::string);

struct RunnerState;

/** Held as `base::Ref<Runner>` (`base::create<Runner>(threads, work)`): one owner, the thread that made it. */
class Runner {
 public:
  /**
   * Starts `threads` threads, each with a copy of the environment of the calling thread (host.h). With 0 threads the
   * jobs run on the calling thread, one after the other, in the same way.
   */
  Runner(double threads, JobWork work);
  ~Runner();

  /**
   * Hands the jobs to the threads in their order and waits for all of them. `onDone(index, result)` is called on the
   * calling thread for every finished job, in the order they finish. A job that throws: no further job is started,
   * the running ones are waited for, and `run` throws an error with that job's message. The results are in the order
   * of the jobs.
   */
  base::Array<std::string> run(base::Array<std::string> jobs, base::Opt<base::Fn<void(double, std::string)>> onDone = base::none);
  [[nodiscard]] double threads() const;
  /** Lets the threads end after the job they are on and waits for them; a closed runner cannot run again. */
  void close();

 private:
  base::Ref<RunnerState> state;
};

}  // namespace cl::league
