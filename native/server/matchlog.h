// Command log of a live match, in the format of the headless runner (packages/league/src/log.ts), so that
// `npm run replay -- <file>` plays a match from the server exactly like one from `npm run match`.
// Lines are written as the match goes: the header at the start, one line per finished window, the end record last.
#pragma once

#include <string>

#include "base/base.h"
#include "league/log.h"

namespace cl::server {

class MatchLogWriter {
 public:
  MatchLogWriter(std::string path, base::Ref<league::LogHeader> header);

  /** Set when a write failed; the match goes on without a log. */
  base::Null<std::string> error = base::none;

  std::string path;

  void window(base::Ref<league::LogWindow> entry);
  void end(base::Ref<league::LogEnd> record);
  void close();

 private:
  /** The open file (matchlog.cpp); null once closed. */
  struct File;
  base::Ref<File> file;

  void line(base::Json value);
};

}  // namespace cl::server
