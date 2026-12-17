// Command log of a live match (matchlog.h): packages/server/src/matchlog.ts. The file is opened once and every line
// is written and flushed as it comes, as writeSync did; that is platform code (std::FILE), the rest is the source.
#include "server/matchlog.h"

#include <cstdio>
#include <filesystem>

#include "base/fspath.h"
#include "sim/systems/transaction.h"

namespace cl::server {

struct MatchLogWriter::File {
  std::FILE* handle = nullptr;
  File() = default;
  File(const File&) = delete;
  File& operator=(const File&) = delete;
  ~File() {
    if (handle != nullptr) std::fclose(handle);
  }
};

MatchLogWriter::MatchLogWriter(std::string path, base::Ref<league::LogHeader> header) : path(path) {
  const std::filesystem::path parent = base::fsPath(path).parent_path();
  std::error_code ignored;
  if (!parent.empty()) std::filesystem::create_directories(parent, ignored);
  file = base::create<File>();
#ifdef _WIN32
  file->handle = _wfopen(base::fsPath(path).c_str(), L"wb");
#else
  file->handle = std::fopen(path.c_str(), "wb");
#endif
  if (file->handle == nullptr) base::fail("cannot write the match log " + path);
  line(base::toJson(header));
}

void MatchLogWriter::window(base::Ref<league::LogWindow> entry) {
  if (entry->c.has() && entry->c->length() > 0) {
    line(base::toJson(entry));
    return;
  }
  const base::JsonObject bare;
  bare.set("w", base::Json(entry->w));
  bare.set("h", base::Json(entry->h));
  line(base::Json(bare));
}

void MatchLogWriter::end(base::Ref<league::LogEnd> record) {
  line(base::toJson(record));
  close();
}

void MatchLogWriter::close() {
  if (!file) return;
  // nothing left to do with a file that cannot be closed
  file = nullptr;
}

void MatchLogWriter::line(base::Json value) {
  if (!file) return;
  const std::string text = value.stringify() + "\n";
  if (std::fwrite(text.data(), 1, text.size(), file->handle) != text.size() || std::fflush(file->handle) != 0) {
    error = std::string("cannot write to ") + path;
    close();
  }
}

}  // namespace cl::server
