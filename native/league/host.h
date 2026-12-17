// What the league's tools need of the machine beyond native/base/host.h: the environment, files that grow, directories
// and paths, output without a line end, the date, the processors and the commit. Written for the port, with no
// TypeScript file of its own: it stands for the parts of Node's `process`, `fs`, `path` and `os` the league uses, so
// that its files translate by rule (port/design/port-league.md, "The rule for the league").
//
//   process.env.X, process.env.X = v, delete process.env.X     getEnv("X"), setEnv("X", v), deleteEnv("X")
//   appendFileSync(p, t)                                      appendTextFile(p, t)
//   mkdirSync(p, { recursive: true })                         makeDirectory(p)
//   join(a, b, c), dirname(p), resolve(p)                     joinPath(a, b, c), dirname(p), resolvePath(p)
//   process.stdout.write(t), process.stderr.write(t)          writeStdout(t), writeStderr(t)
//   Date.now(), new Date().toISOString()                      dateNow(), isoDate(dateNow())
//   availableParallelism()                                    availableParallelism()
//
// The environment is per thread, as it is per worker in Node: a thread starts from the process environment, a
// change is seen by the thread that made it, and a runner (runner.h) hands its threads a copy of the environment of
// the thread that made it, as a worker thread or a child process gets the environment it was started in.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::league {

/** `process.env[name]`: the value, or none. */
base::Opt<std::string> getEnv(std::string name);
/** `process.env[name] = value`, for this thread and the runners it makes from now on. */
void setEnv(std::string name, std::string value);
/** `delete process.env[name]`. */
void deleteEnv(std::string name);
/** What this thread changed of the process environment, as text: what a runner hands to its threads. */
std::string environmentText();
/** Takes over the changes `environmentText()` gave, in place of this thread's own. */
void adoptEnvironment(std::string text);

/** `appendFileSync(path, text)`. */
void appendTextFile(std::string path, std::string text);
/** `mkdirSync(path, { recursive: true })`. */
void makeDirectory(std::string path);

/** `join(...parts)` of node:path, for a list. */
std::string joinPaths(base::Array<std::string> parts);
/** `join(a, b, ...)` of node:path. */
template <class... Parts>
std::string joinPath(Parts... parts) {
  return joinPaths(base::Array<std::string>{std::string(parts)...});
}
/** `dirname(path)` of node:path. */
std::string dirname(std::string path);
/** `resolve(path)` of node:path: absolute, against the working directory. */
std::string resolvePath(std::string path);

/** `process.stdout.write(text)`: the text as it is, without a line end. */
void writeStdout(std::string text);
/** `process.stderr.write(text)`. */
void writeStderr(std::string text);

/** `Date.now()`: milliseconds since 1970 by the wall clock. For reports, never for the rules. */
double dateNow();
/** `new Date(ms).toISOString()`: `2026-11-24T19:30:00.000Z`. */
std::string isoDate(double ms);

/** `availableParallelism()` of node:os: the processors this program may use. */
double availableParallelism();

/**
 * What `git rev-parse --short HEAD` prints for the repository the tools run in (base::repoPath), read from its
 * `.git` without starting git (a worktree, packed references and a detached head included); "unknown" where it
 * cannot be read. Shortened to eight characters, as git shortens them in this repository.
 */
std::string gitHeadShort();

}  // namespace cl::league
