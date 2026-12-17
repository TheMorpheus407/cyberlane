// Another program started by this one: the match server a game starts when its player hosts for the local network.
// Nothing here waits; the child is asked whether it still runs.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::net {

class ChildProcess {
 public:
  virtual ~ChildProcess() = default;
  /** True until the program ended (by itself or through `stop`). */
  virtual bool running() = 0;
  /** Asks the program to end (SIGTERM; on Windows an event the program waits for); `running()` turns false when it has. Dropping the object ends it for sure. */
  virtual void stop() = 0;
  /** What the program has written so far (its output and errors, which go to the file named at its start). */
  virtual std::string output() = 0;
};

/**
 * Starts `program` with `args`; its output and errors go to `outputFile` (written anew). The child inherits the
 * environment and nothing else: no open file, no socket. Fails with base::Error if the program cannot be started.
 */
base::Ref<ChildProcess> startProcess(const std::string& program, base::Array<std::string> args, const std::string& outputFile);

/**
 * The process that started this one, as a number that changes when that process ends (the system hands an orphan to
 * another parent). A program that must not outlive its parent compares it with the value at its start. 0 where the
 * system cannot say.
 */
double parentProcess();

}  // namespace cl::net
