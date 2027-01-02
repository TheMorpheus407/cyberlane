// Command log of a live match (matchlog.h): packages/server/src/matchlog.ts. The file is opened once and every line
// is written and flushed as it comes, as writeSync did; that is platform code (std::FILE), the rest is the source.
#include "server/matchlog.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <list>
#include <unordered_map>
#include <vector>

#include "base/fspath.h"
#include "sim/systems/transaction.h"

namespace cl::server {

static std::FILE* openForWriting(const std::string& path);

static std::FILE* openForWriting(const std::string& path) {
#ifdef _WIN32
  return _wfopen(base::fsPath(path).c_str(), L"wb");
#else
  return std::fopen(path.c_str(), "wb");
#endif
}

struct MatchLogStore::Files {
  struct Entry {
    std::string path;
    double bytes;
    bool open;
  };
  /** Oldest first. */
  std::list<Entry> all;
  /** The logs being written, by path. */
  std::unordered_map<std::string, std::list<Entry>::iterator> open;
  double total = 0;
};

MatchLogStore::MatchLogStore(std::string dir, double maxMatchBytes, double maxTotalBytes)
    : dir(dir), files(base::create<Files>()), maxMatchBytes(maxMatchBytes), maxTotalBytes(maxTotalBytes) {
  std::error_code ec;
  std::filesystem::create_directories(base::fsPath(dir), ec);
  // Whether a file can be made there is only known by making one.
  const std::string probe = dir + "/.cyberlane-write-test";
  std::FILE* made = openForWriting(probe);
  if (made == nullptr) {
    problem = "cannot write match logs to " + dir;
    return;
  }
  std::fclose(made);
  std::filesystem::remove(base::fsPath(probe), ec);

  static thread_local const base::RegExp name("^.+-[A-Z]+-[0-9]{8}-[0-9]{6}-seed[0-9]+\\.log\\.jsonl$");
  struct Found {
    std::filesystem::file_time_type at;
    Files::Entry entry;
  };
  std::vector<Found> found;
  for (std::filesystem::directory_iterator it(base::fsPath(dir), ec), end; !ec && it != end; it.increment(ec)) {
    const std::string file = base::fsString(it->path().filename());
    std::error_code unreadable;
    if (!name.test(file) || !it->is_regular_file(unreadable)) continue;
    const double bytes = static_cast<double>(it->file_size(unreadable));
    const auto at = it->last_write_time(unreadable);
    if (!unreadable) found.push_back({at, {dir + "/" + file, bytes, false}});
  }
  std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.at != b.at ? a.at < b.at : a.entry.path < b.entry.path; });
  for (const Found& f : found) {
    files->all.push_back(f.entry);
    files->total += f.entry.bytes;
  }
  grow("", 0);
}

MatchLogStore::~MatchLogStore() = default;

std::string MatchLogStore::grow(const std::string& path, double bytes) {
  const auto megabytes = [](double b) {
    return base::cat(base::round(b / 1024 / 1024 * 100) / 100, " MB");
  };
  const auto mine = files->open.find(path);
  const double before = mine == files->open.end() ? 0 : mine->second->bytes;
  if (maxMatchBytes > 0 && before + bytes > maxMatchBytes) return "the log reached its limit of " + megabytes(maxMatchBytes);
  for (auto oldest = files->all.begin(); maxTotalBytes > 0 && files->total + bytes > maxTotalBytes;) {
    if (oldest == files->all.end()) return "the logs being written reached the limit of all logs, " + megabytes(maxTotalBytes);
    if (oldest->open) {
      ++oldest;
      continue;
    }
    // A log somebody else removed is gone as well: no error.
    std::error_code ec;
    std::filesystem::remove(base::fsPath(oldest->path), ec);
    if (ec) return "cannot delete the old log " + oldest->path;
    files->total -= oldest->bytes;
    oldest = files->all.erase(oldest);
    deleted++;
  }
  if (bytes <= 0) return "";
  if (mine != files->open.end()) {
    mine->second->bytes += bytes;
  } else {
    files->all.push_back({path, bytes, true});
    files->open[path] = std::prev(files->all.end());
  }
  files->total += bytes;
  return "";
}

void MatchLogStore::finished(const std::string& path) {
  const auto mine = files->open.find(path);
  if (mine == files->open.end()) return;
  mine->second->open = false;
  files->open.erase(mine);
}

struct MatchLogWriter::File {
  std::FILE* handle = nullptr;
  File() = default;
  File(const File&) = delete;
  File& operator=(const File&) = delete;
  ~File() {
    if (handle != nullptr) std::fclose(handle);
  }
};

MatchLogWriter::MatchLogWriter(std::string path, base::Ref<league::LogHeader> header, base::Null<base::Ref<MatchLogStore>> store)
    : path(path), store(store) {
  const std::filesystem::path parent = base::fsPath(path).parent_path();
  std::error_code ignored;
  if (!parent.empty()) std::filesystem::create_directories(parent, ignored);
  file = base::create<File>();
  file->handle = openForWriting(path);
  if (file->handle == nullptr) {
    fail("cannot write to " + path);
    return;
  }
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
  if (store) (*store)->finished(path);
}

void MatchLogWriter::fail(std::string why) {
  error = why;
  close();
}

void MatchLogWriter::line(base::Json value) {
  if (!file) return;
  const std::string text = value.stringify() + "\n";
  if (store) {
    const std::string refused = (*store)->grow(path, static_cast<double>(text.size()));
    if (!refused.empty()) return fail(refused);
  }
  if (std::fwrite(text.data(), 1, text.size(), file->handle) != text.size() || std::fflush(file->handle) != 0) fail("cannot write to " + path);
}

}  // namespace cl::server
