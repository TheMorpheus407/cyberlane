// The little of the machine that translated code may touch: files, the console, the clock and where `content/` is.
// The rules core (native/sim) uses none of it except `contentPath` for the JSON files it imports.
//
//   readFileSync(path, "utf8")                    base::readTextFile(path)
//   writeFileSync(path, text)                     base::writeTextFile(path, text)
//   existsSync(path)                              base::fileExists(path)
//   readdirSync(dir)                              base::readDir(dir)             (names, sorted)
//   readdirSync(dir, { recursive: true })         base::readDirRecursive(dir)    (paths below dir with `/`, sorted)
//   statSync(path).isDirectory()                  base::isDirectory(path)
//   join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..", "docs", "x.md")     base::repoPath("docs/x.md")
//   console.log(text)                             base::consoleLog(text)
//   console.error(text)                           base::consoleError(text)
//   performance.now(), Date.now()                 base::nowMs()      (the clock base::setClock gave, else the machine's)
//   import data from "../../content/x.json"       base::readJsonFile(base::contentPath("x.json"))
//
// Processes, sockets, HTTP, workers and timers have no rule: the files that use them are designed, not translated
// (port/guide.md, "Files outside the rules").
#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "base/array.h"

namespace cl::base {

/** The text of a file; fails with the path if it cannot be read. */
std::string readTextFile(const std::string& path);
/** Writes a file, replacing it; fails with the path if it cannot be written. */
void writeTextFile(const std::string& path, std::string_view text);
bool fileExists(const std::string& path);
// The names in a directory, sorted (Node gives them in the order of the file system).
Array<std::string> readDir(const std::string& path);
// Every file and directory below a directory, as paths relative to it, sorted.
Array<std::string> readDirRecursive(const std::string& path);
bool isDirectory(const std::string& path);

/** A line on standard output. */
void consoleLog(std::string_view text);
/** A line on standard error. */
void consoleError(std::string_view text);

/** Milliseconds on a clock that only moves forward; for measuring durations, never for the rules. */
double nowMs();
/**
 * Makes `nowMs` of this thread answer with `clock` (an empty function: the machine's clock again). The client sets its
 * frame clock at the start of every step, so that translated files that read the time can be replayed.
 */
void setClock(std::function<double()> clock);

/**
 * The path of a file below `content/`. The directory is the environment variable CL_CONTENT if set, else the one the
 * build was configured with.
 */
std::string contentPath(std::string_view relative);

// The path of a file of the repository, for tests that read sources or documents: the directory above `content/`.
std::string repoPath(std::string_view relative);

}  // namespace cl::base
