// The runner every league tool plays its matches on, and the host functions of the league. Written for the port (no
// TypeScript original): what search/pool.ts promised of its workers (answers in the order of the jobs, whatever order
// the workers finish in) is held here for any number of threads, with work that finishes in a scrambled order.
#include "league/runner.h"

#include <chrono>
#include <thread>

#include "base/test.h"
#include "league/host.h"

namespace cl::league {

static double JOBS_HERE();
static std::string scrambled(std::string job);
static std::string failing(std::string job);
static std::string environment(std::string job);
static base::Array<std::string> numbers(double n);

/** How many jobs this thread has done: module-level state, which is per thread. */
static double JOBS_HERE() {
  static thread_local const base::Cell<double> value(0);
  value.set(value.get() + 1);
  return value.get();
}

/** A job whose answer depends only on the job, which takes a time that depends on the job and on the thread. */
static std::string scrambled(std::string job) {
  const double n = base::toNumber(job);
  const double done = JOBS_HERE();
  std::this_thread::sleep_for(std::chrono::microseconds(static_cast<std::chrono::microseconds::rep>(base::mod(n * 7919 + done * 104729, 997))));
  double h = n;
  for (double i = 0; i < 1000; i++) h = base::mod(h * 31 + i, 1000003);
  return base::cat(n, ":", h);
}

static std::string failing(std::string job) {
  if (job == "13") throw base::Error("job 13 refuses");
  return job;
}

static std::string environment(std::string /*job*/) {
  return getEnv("CL_RUNNER_TEST").orElse("(none)");
}

static base::Array<std::string> numbers(double n) {
  const base::Array<std::string> out{};
  for (double i = 0; i < n; i++) out.push(base::str(i));
  return out;
}

CL_TEST("runner: the results are in the order of the jobs, and the same with 0, 1, 3 and 8 threads") {
  const auto jobs = numbers(200);
  base::Opt<base::Array<std::string>> first = base::none;
  for (const double threads : base::Array<double>{0, 1, 3, 8}) {
    const auto runner = base::create<Runner>(threads, scrambled);
    const auto results = runner->run(jobs);
    test::equal(results.length(), 200.0, base::cat(threads, " threads"));
    test::equal(results[17], scrambled("17"), base::cat(threads, " threads: job 17"));
    if (first.has()) test::deepEqual(results, *first, base::cat(threads, " threads against 0"));
    first = results;
    // A second run on the same threads gives the same again.
    test::deepEqual(runner->run(jobs), results, base::cat(threads, " threads, second run"));
    runner->close();
  }
}

CL_TEST("runner: every finished job is reported once, on the calling thread") {
  const auto runner = base::create<Runner>(4, scrambled);
  const auto caller = std::this_thread::get_id();
  const base::Array<double> seen{};
  bool elsewhere = false;
  runner->run(numbers(100), [&](double index, std::string result) {
    if (std::this_thread::get_id() != caller) elsewhere = true;
    test::equal(result, scrambled(base::str(index)), base::cat("job ", index));
    seen.push(index);
  });
  test::ok(!elsewhere, "onDone ran on another thread");
  const auto sorted = seen.slice();
  sorted.sort([](double a, double b) { return a - b; });
  test::deepEqual(sorted, numbers(100).map([](std::string s) { return base::toNumber(s); }));
}

CL_TEST("runner: a job that fails ends the run with its message, and the runner stays usable") {
  for (const double threads : base::Array<double>{0, 3}) {
    const auto runner = base::create<Runner>(threads, failing);
    test::throws([&] { runner->run(numbers(40)); }, "job 13 refuses");
    test::deepEqual(runner->run(numbers(5)), numbers(5), base::cat(threads, " threads: the next run"));
  }
}

CL_TEST("runner: a failure in onDone ends the run, after the running jobs") {
  const auto runner = base::create<Runner>(3, scrambled);
  test::throws(
      [&] {
        runner->run(numbers(30), [](double index, std::string /*r*/) {
          if (index == 4) throw base::Error("cannot write the journal");
        });
      },
      "cannot write the journal");
  test::equal(runner->run(numbers(3)).length(), 3.0);
}

CL_TEST("runner: its threads see the environment of the thread that made it, as it was then") {
  setEnv("CL_RUNNER_TEST", "first");
  const auto before = base::create<Runner>(2, environment);
  setEnv("CL_RUNNER_TEST", "second");
  test::deepEqual(before->run(numbers(4)), base::Array<std::string>{"first", "first", "first", "first"});
  const auto after = base::create<Runner>(2, environment);
  test::deepEqual(after->run(numbers(2)), base::Array<std::string>{"second", "second"});
  deleteEnv("CL_RUNNER_TEST");
  test::equal(getEnv("CL_RUNNER_TEST"), base::none);
  const auto deleted = base::create<Runner>(1, environment);
  test::deepEqual(deleted->run(numbers(1)), base::Array<std::string>{"(none)"});
}

CL_TEST("runner: a closed runner refuses to run") {
  const auto runner = base::create<Runner>(2, scrambled);
  runner->close();
  runner->close();
  test::throws([&] { runner->run(numbers(1)); }, "closed");
}

CL_TEST("host: paths and dates as node:path and Date write them") {
  test::equal(joinPath("a", "b/", "../c"), std::string("a/c"));
  test::equal(joinPath("out", "journal.jsonl"), std::string("out/journal.jsonl"));
  test::equal(joinPath("/x/", "y"), std::string("/x/y"));
  test::equal(joinPath("a", "/b"), std::string("a/b"));
  test::equal(joinPath("", ""), std::string("."));
  test::equal(joinPath("./x"), std::string("x"));
  test::equal(dirname("a/b/c.json"), std::string("a/b"));
  test::equal(dirname("file"), std::string("."));
  test::equal(dirname("/x"), std::string("/"));
  test::equal(dirname("a/b/"), std::string("a"));
  test::equal(isoDate(0), std::string("1970-01-01T00:00:00.000Z"));
  test::equal(isoDate(1795545388807), std::string("2026-11-24T18:36:28.807Z"));
  test::equal(isoDate(951782400000), std::string("2000-02-29T00:00:00.000Z"));
  test::ok(dateNow() > 1795545388807, "the wall clock");
  test::ok(availableParallelism() >= 1);
  // The check machine gets a copy of the tree without .git.
  const std::string commit = gitHeadShort();
  test::ok(commit == "unknown" || base::length(commit) == 8, commit);
}

}  // namespace cl::league
