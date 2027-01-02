// Command log of a live match, in the format of the headless runner (packages/league/src/log.ts), so that
// `npm run replay -- <file>` plays a match from the server exactly like one from `npm run match`.
// Lines are written as the match goes: the header at the start, one line per finished window, the end record last.
//
// A log holds every accepted command in full, so its size is in the players' hands: MatchLogStore bounds one log and
// all of them together. A log that cannot be written never costs the match, only the log.
#pragma once

#include <string>

#include "base/base.h"
#include "league/log.h"

namespace cl::server {

/** The directory of a server's match logs and how much may lie in it. One server per directory. */
class MatchLogStore {
 public:
  /**
   * `maxMatchBytes` for one log, `maxTotalBytes` for all together, 0 for no limit. Creates the directory and counts the
   * logs that are there; what is over the limit is deleted at once, the oldest first. Only files with the names this
   * server gives its logs are counted and deleted.
   */
  MatchLogStore(std::string dir, double maxMatchBytes, double maxTotalBytes);
  ~MatchLogStore();
  MatchLogStore(const MatchLogStore&) = delete;
  MatchLogStore& operator=(const MatchLogStore&) = delete;

  const std::string dir;
  /** Why no log can be written into the directory; empty if one can. */
  std::string problem;
  /** Logs deleted so far to stay below the limit. */
  double deleted = 0;

  /**
   * Books `bytes` more for the log at `path` that is being written, and deletes the oldest finished logs to make room
   * for them. Returns why they must not be written, or an empty text.
   */
  std::string grow(const std::string& path, double bytes);
  /** The log at `path` is closed: from now on it may be deleted. */
  void finished(const std::string& path);

 private:
  struct Files;
  base::Ref<Files> files;
  double maxMatchBytes;
  double maxTotalBytes;
};

class MatchLogWriter {
 public:
  /** `store`: the limits the log is held to; without one it has none (tests). */
  MatchLogWriter(std::string path, base::Ref<league::LogHeader> header, base::Null<base::Ref<MatchLogStore>> store = base::none);

  /** Set when the file could not be opened, a write failed or a limit was reached; the match goes on without a log. */
  base::Null<std::string> error = base::none;

  std::string path;

  void window(base::Ref<league::LogWindow> entry);
  void end(base::Ref<league::LogEnd> record);
  void close();

 private:
  /** The open file (matchlog.cpp); null once closed. */
  struct File;
  base::Ref<File> file;
  base::Null<base::Ref<MatchLogStore>> store;

  void fail(std::string why);
  void line(base::Json value);
};

}  // namespace cl::server
