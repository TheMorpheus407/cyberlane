// Plays many matches at once, on at most twelve worker threads, and remembers every result in a journal file.
//
// The journal is what makes long runs interruptible: a line per finished match, keyed by a fingerprint of the
// job and the content files. A run that is started again with the same journal answers every match it has
// already played from the file and continues where it stopped. Results come back in the order of the jobs,
// whatever order the workers finish in, so that everything built on top stays deterministic.
//
// Designed for the port (port/design/port-league.md, "search/pool.ts"). The worker threads are a Runner whose work is
// playJobText, what search/worker.ts did: a job crosses as the JSON of its MatchJob and comes back as the JSON of its
// MatchOutcome, as a message to a worker was cloned. With no workers a job is played in this thread on the job
// itself, as the TypeScript does.
#include "league/search/pool.h"

#include "league/host.h"
#include "league/runner.h"

namespace cl::league {

static std::string playJobText(std::string text);

namespace {

/** A line of the journal: `{ k: key, r: outcome }`. */
struct PoolJournalLine {
  std::string k;
  base::Ref<MatchOutcome> r;
};
CL_FIELDS(PoolJournalLine, k, r);

class CreatePoolObject : public Pool {
 public:
  explicit CreatePoolObject(base::Ref<PoolOptions> options) : options(options), count(workerCount(options->workers)) {
    workers = count;
    if (options->journal.has()) {
      const std::string journal = *options->journal;
      makeDirectory(dirname(journal));
      if (base::fileExists(journal)) {
        for (const auto& line : base::split(base::readTextFile(journal), "\n")) {
          if (base::length(line) == 0) continue;
          try {
            const auto rec = base::parse<base::Ref<PoolJournalLine>>(line);
            cache.set(rec->k, rec->r);
          } catch (const base::Error&) {
            // A line cut off by an interruption: that match is simply played again.
          }
        }
      }
    }
    if (count > 0) runner = base::create<Runner>(count, playJobText);
  }

  base::Array<base::Ref<MatchOutcome>> run(base::Array<base::Ref<MatchJob>> jobs, base::Opt<base::Fn<void(double, double)>> onProgress) override {
    const auto out = base::Array<base::Opt<base::Ref<MatchOutcome>>>::filled(jobs.length(), base::none);
    double done = 0;
    // Equal jobs inside one call are played once: the jobs to play, their keys, and the places each one answers.
    const base::Array<base::Ref<MatchJob>> play{};
    const base::Array<std::string> keys{};
    const base::Map<std::string, base::Array<double>> inFlight{};
    for (double i = 0; i < jobs.length(); i++) {
      const std::string key = jobKey(jobs[i]);
      const auto have = cache.get(key);
      if (have.has()) {
        out.set(i, *have);
        stats->fromJournal++;
        done++;
        continue;
      }
      const auto waiting = inFlight.get(key);
      if (!waiting.has()) {
        inFlight.set(key, base::Array<double>{i});
        keys.push(key);
        play.push(jobs[i]);
      } else {
        waiting->push(i);
      }
    }
    const auto finish = [&](double k, base::Ref<MatchOutcome> o) {
      remember(keys[k], o);
      for (const auto& i : *inFlight.get(keys[k])) {
        out.set(i, o);
        done++;
        if (onProgress.has()) (*onProgress)(done, jobs.length());
      }
    };
    if (count == 0) {
      for (double k = 0; k < play.length(); k++) finish(k, runJob(play[k]));
    } else {
      (*runner)->run(play.map([](base::Ref<MatchJob> job) { return base::stringify(job); }),
                     [&](double k, std::string text) { finish(k, base::parse<base::Ref<MatchOutcome>>(text)); });
    }
    return out.map([](base::Opt<base::Ref<MatchOutcome>> o) { return *o; });
  }

  void close() override {
    if (runner.has()) (*runner)->close();
  }

 private:
  void remember(std::string key, base::Ref<MatchOutcome> outcome) {
    cache.set(key, outcome);
    stats->played++;
    stats->cpuSeconds += outcome->wallSeconds;
    stats->gameMinutes += outcome->minutes;
    if (options->journal.has()) appendTextFile(*options->journal, base::stringify(base::make<PoolJournalLine>({.k = key, .r = outcome})) + "\n");
  }

  base::Ref<PoolOptions> options;
  double count;
  base::Map<std::string, base::Ref<MatchOutcome>> cache{};
  base::Opt<base::Ref<Runner>> runner = base::none;
};

}  // namespace

/** The work of the pool's threads, what search/worker.ts did: no state besides the loaded content (per thread). */
static std::string playJobText(std::string text) {
  return base::stringify(runJob(base::parse<base::Ref<MatchJob>>(text)));
}

double workerCount(base::Opt<double> asked) {
  const double want = asked.orElse(DEFAULT_WORKERS);
  return base::max(0.0, base::min(base::min(MAX_WORKERS, want), base::max(1.0, availableParallelism() - 1)));
}

base::Ref<Pool> createPool(base::Ref<PoolOptions> options) {
  return base::create<CreatePoolObject>(options);
}

}  // namespace cl::league
