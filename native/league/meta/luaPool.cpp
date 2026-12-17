// Matches of script packages on several processes, with a journal: the script league's counterpart to
// search/pool.ts. A process per worker (each script needs a WebAssembly instance of its own, and a process
// keeps a crash to itself), never more than eight; jobs go to whichever worker is free.
//
// The journal holds one line per finished match under the key of scriptLeague.pairingKey: the pairing, the
// builds it names, the content files and a fingerprint of the code. A run started again answers what it has
// from the file. Results come back in the order of the jobs.
//
// Designed for the port (port/design/port-league.md, "meta/luaPool.ts"). The worker processes are the threads of a
// Runner, started on the first match as the processes were, so that they take the environment of that moment (the
// coefficients of meta/fit.ts reach them so). Their work is playLuaJobText, what meta/luaWorker.ts did: a job crosses
// as the JSON of `{ job, maxMinutes, book }` with the part of the book it names, its record comes back as JSON.
#include "league/meta/luaPool.h"

#include "league/host.h"
#include "league/runner.h"

namespace cl::league {

static base::Map<std::string, base::Ref<MatchContent>> contents();
static BuildBook bookFor(base::Ref<Pairing> p, BuildBook book);
static std::string playLuaJobText(std::string text);

namespace {

/** What the pool sent to a worker process: the job, the safety limit and the part of the book the job names. */
struct LuaPoolMessage {
  base::Ref<LuaJob> job;
  double maxMinutes;
  BuildBook book;
};
CL_FIELDS(LuaPoolMessage, job, maxMinutes, book);

/** A line of the journal: `{ k: key, r: record }`. */
struct LuaPoolJournalLine {
  std::string k;
  base::Ref<MatchRecord> r;
};
CL_FIELDS(LuaPoolJournalLine, k, r);

class CreateLuaPoolObject : public LuaPool {
 public:
  explicit CreateLuaPoolObject(base::Ref<LuaPoolOptions> options)
      : options(options), count(base::max(0.0, base::min(MAX_PROCESSES, options->processes.orElse(8)))), maxMinutes(options->maxMinutes.orElse(60)) {
    processes = count;
    if (options->journal.has()) {
      const std::string journal = *options->journal;
      makeDirectory(dirname(journal));
      if (base::fileExists(journal)) {
        for (const auto& line : base::split(base::readTextFile(journal), "\n")) {
          if (base::length(line) == 0) continue;
          try {
            const auto rec = base::parse<base::Ref<LuaPoolJournalLine>>(line);
            cache.set(rec->k, rec->r);
          } catch (const base::Error&) {
            // A line cut off by an interruption: that match is simply played again.
          }
        }
      }
    }
  }

  base::Array<base::Ref<MatchRecord>> run(base::Array<base::Ref<LuaJob>> jobs, BuildBook book,
                                          base::Opt<base::Fn<void(double, double)>> onProgress) override {
    const auto out = base::Array<base::Opt<base::Ref<MatchRecord>>>::filled(jobs.length(), base::none);
    const base::Array<base::Ref<LuaJob>> play{};
    const base::Array<std::string> keys{};
    const base::Map<std::string, base::Array<double>> inFlight{};
    double done = 0;
    for (double i = 0; i < jobs.length(); i++) {
      const auto job = jobs[i];
      const std::string key =
          pairingKey(contentOf(job->map, job->mode), base::make<Pairing>({.a = job->a, .b = job->b, .seed = job->seed}), false, maxMinutes, book);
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
        play.push(job);
      } else {
        waiting->push(i);
      }
    }
    const auto finish = [&](double k, base::Ref<MatchRecord> r) {
      remember(keys[k], r);
      for (const auto& i : *inFlight.get(keys[k])) {
        out.set(i, r);
        done++;
        if (onProgress.has()) (*onProgress)(done, jobs.length());
      }
    };
    if (count == 0) {
      for (double k = 0; k < play.length(); k++) {
        const auto job = play[k];
        finish(k, playPairing(contentOf(job->map, job->mode), base::make<Pairing>({.a = job->a, .b = job->b, .seed = job->seed}), false, maxMinutes,
                              book));
      }
    } else {
      start();
      const auto texts = play.map([&](base::Ref<LuaJob> job) {
        return base::stringify(base::make<LuaPoolMessage>({.job = job, .maxMinutes = maxMinutes, .book = bookFor(job, book)}));
      });
      (*runner)->run(texts, [&](double k, std::string text) { finish(k, base::parse<base::Ref<MatchRecord>>(text)); });
    }
    return out.map([](base::Opt<base::Ref<MatchRecord>> r) { return *r; });
  }

  void close() override {
    if (runner.has()) (*runner)->close();
  }

 private:
  void remember(std::string key, base::Ref<MatchRecord> r) {
    cache.set(key, r);
    stats->played++;
    stats->cpuSeconds += r->wallSeconds;
    stats->gameMinutes += r->minutes;
    if (options->journal.has()) appendTextFile(*options->journal, base::stringify(base::make<LuaPoolJournalLine>({.k = key, .r = r})) + "\n");
  }

  /** The workers start with the first match that needs them, in the environment of that moment. */
  void start() {
    if (!runner.has()) runner = base::create<Runner>(count, playLuaJobText);
  }

  base::Ref<LuaPoolOptions> options;
  double count;
  double maxMinutes;
  base::Map<std::string, base::Ref<MatchRecord>> cache{};
  base::Opt<base::Ref<Runner>> runner = base::none;
};

}  // namespace

static base::Map<std::string, base::Ref<MatchContent>> contents() {
  static thread_local const base::Map<std::string, base::Ref<MatchContent>> value{};
  return value;
}

base::Ref<MatchContent> contentOf(std::string map, std::string mode) {
  // The content of a run follows the two patches of the environment (content.ts). A pool's worker processes
  // inherit the environment they are started in, so a caller that changes a patch closes its pool and opens
  // a new one (meta/fit.ts does, vector by vector); the key keeps the patches apart here.
  const std::string id = base::cat(map, "/", mode, "/", getEnv("CYBERLANE_PRICING").orElse(""), "/", getEnv("CYBERLANE_BALANCE").orElse(""));
  const auto c = contents().get(id);
  if (c.has()) return *c;
  const auto loaded = loadContent(map, mode);
  contents().set(id, loaded);
  return loaded;
}

/** The part of a book that a pairing names: what a worker needs, and no more. */
static BuildBook bookFor(base::Ref<Pairing> p, BuildBook book) {
  const BuildBook out{};
  for (const auto& type : base::Array<std::string>{p->a, p->b}) {
    const auto parts = base::split(type, ":");
    for (const auto& part : parts) {
      if (!book.has(part)) continue;
      const auto built = buildOf(type, book);
      if (built != base::none && *built == book[part]) out.set(part, book[part]);
    }
  }
  return out;
}

/** The work of the pool's threads, what meta/luaWorker.ts did: no state besides the loaded content (per thread). */
static std::string playLuaJobText(std::string text) {
  const auto message = base::parse<base::Ref<LuaPoolMessage>>(text);
  const auto job = message->job;
  return base::stringify(playPairing(contentOf(job->map, job->mode), base::make<Pairing>({.a = job->a, .b = job->b, .seed = job->seed}), false,
                                     message->maxMinutes, message->book));
}

base::Ref<LuaPool> createLuaPool(base::Ref<LuaPoolOptions> options) {
  return base::create<CreateLuaPoolObject>(options);
}

}  // namespace cl::league
