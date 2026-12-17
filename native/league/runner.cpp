// Many matches at once: threads of this process, each with objects of its own (see runner.h). Written for the port.
//
// Everything the threads share is in RunnerState and is touched only while its mutex is held: the jobs of the run
// (a copy, so that the caller's list is never read by two threads), the results, the queue of finished jobs. A
// thread copies its job's text out, lets go of the mutex, works, and takes the mutex again to put the result back.
// The objects a job makes stay on its thread; only text crosses.
#include "league/runner.h"

#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

#include "league/host.h"

namespace cl::league {

namespace {

class RunnerThread {
 public:
  std::thread thread;
};

}  // namespace

struct RunnerState {
  RunnerState(double threads, JobWork work) : count(threads), work(work), environment(environmentText()) {}

  double count;
  JobWork work;
  /** The environment of the thread that made the runner, handed to each of its threads. */
  std::string environment;
  base::Array<base::Ref<RunnerThread>> threads{};

  std::mutex mutex;
  /** Signals the threads: a job is there, or the runner closes. */
  std::condition_variable wake;
  /** Signals the caller: a job is done, or failed. */
  std::condition_variable done;
  base::Array<std::string> jobs{};
  base::Array<std::string> results{};
  /** Jobs finished and not yet reported to the caller, in the order they finished. */
  base::Array<double> finished{};
  double next = 0;
  double total = 0;
  double running = 0;
  bool failed = false;
  std::string error;
  bool closing = false;
  bool closed = false;

  /** The loop of one thread. */
  void serve() {
    adoptEnvironment(environment);
    std::unique_lock lock(mutex);
    for (;;) {
      wake.wait(lock, [this] { return closing || (next < total && !failed); });
      if (closing) return;
      const double index = next;
      next++;
      running++;
      const std::string job = jobs[index];
      lock.unlock();
      std::string result;
      std::string fault;
      bool ok = true;
      try {
        result = work(job);
      } catch (const base::Error& e) {
        ok = false;
        fault = e.message();
      } catch (const std::exception& e) {
        ok = false;
        fault = e.what();
      }
      lock.lock();
      running--;
      if (ok) {
        results.set(index, result);
        finished.push(index);
      } else if (!failed) {
        failed = true;
        error = fault;
      }
      done.notify_all();
    }
  }
};

Runner::Runner(double threads, JobWork work) : state(base::create<RunnerState>(base::max(0.0, base::floor(threads)), work)) {
  const auto shared = &*state;
  for (double i = 0; i < shared->count; i++) {
    const auto slot = base::create<RunnerThread>();
    slot->thread = std::thread([shared] { shared->serve(); });
    shared->threads.push(slot);
  }
}

Runner::~Runner() {
  close();
}

base::Array<std::string> Runner::run(base::Array<std::string> jobs, base::Opt<base::Fn<void(double, std::string)>> onDone) {
  const auto shared = &*state;
  if (shared->closed) throw base::Error("the runner is closed");
  if (shared->count == 0) {
    const base::Array<std::string> results{};
    for (double i = 0; i < jobs.length(); i++) {
      results.push(shared->work(jobs[i]));
      if (onDone.has()) (*onDone)(i, results[i]);
    }
    return results;
  }
  std::unique_lock lock(shared->mutex);
  shared->jobs = base::Array<std::string>::from(jobs);
  shared->results = base::Array<std::string>::filled(jobs.length(), "");
  shared->finished = base::Array<double>{};
  shared->next = 0;
  shared->total = jobs.length();
  shared->running = 0;
  shared->failed = false;
  shared->error = "";
  shared->wake.notify_all();
  double reported = 0;
  while (reported < shared->total) {
    shared->done.wait(lock, [shared] { return shared->finished.length() > 0 || (shared->failed && shared->running == 0); });
    if (shared->finished.length() == 0) break;  // failed, and nothing runs any more
    const base::Array<double> indices = shared->finished;
    const base::Array<std::string> texts = indices.map([shared](double index) { return shared->results[index]; });
    shared->finished = base::Array<double>{};
    lock.unlock();
    std::string fault;
    try {
      for (double k = 0; k < indices.length(); k++) {
        if (onDone.has()) (*onDone)(indices[k], texts[k]);
      }
    } catch (const base::Error& e) {
      fault = e.message();
    } catch (const std::exception& e) {
      fault = e.what();
    }
    lock.lock();
    reported += indices.length();
    if (!fault.empty() && !shared->failed) {
      // What the caller does with a result failed: no further job starts, as when a job fails.
      shared->failed = true;
      shared->error = fault;
    }
  }
  shared->done.wait(lock, [shared] { return shared->running == 0; });
  const base::Array<std::string> results = shared->results;
  const bool failed = shared->failed;
  const std::string error = shared->error;
  shared->total = 0;
  shared->next = 0;
  shared->jobs = base::Array<std::string>{};
  shared->results = base::Array<std::string>{};
  shared->finished = base::Array<double>{};
  if (failed) throw base::Error(error);
  return results;
}

double Runner::threads() const {
  return state->count;
}

void Runner::close() {
  const auto shared = &*state;
  if (shared->closed) return;
  {
    const std::scoped_lock lock(shared->mutex);
    shared->closing = true;
  }
  shared->wake.notify_all();
  for (const auto& slot : shared->threads) {
    if (slot->thread.joinable()) slot->thread.join();
  }
  shared->closed = true;
}

}  // namespace cl::league
