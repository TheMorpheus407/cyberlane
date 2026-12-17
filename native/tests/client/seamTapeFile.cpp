// Unpacks a tape on first use (see seamTapeFile.h): the one place of the client's tests that starts a program.
#include "tests/client/seamTapeFile.h"

#include <cstdlib>
#include <filesystem>
#include <random>
#include <string>

#include "base/base.h"

namespace cl::client {

std::string tapeFile(std::string name) {
  const std::string path = base::repoPath(base::cat("native/tests/client/tapes/", name));
  const std::string packed = base::cat(path, ".xz");
  std::error_code ec;
  const bool hasUnpacked = std::filesystem::exists(path, ec) && !ec;
  const bool hasPacked = std::filesystem::exists(packed, ec) && !ec;
  if (hasUnpacked) {
    if (!hasPacked) return path;
    const auto unpackedTime = std::filesystem::last_write_time(path, ec);
    const bool unpackedOk = !ec;
    const auto packedTime = std::filesystem::last_write_time(packed, ec);
    if (unpackedOk && !ec && unpackedTime >= packedTime) return path;
  }
  // Unpacked under a unique name and moved into place, so that tests started in parallel never collide on the same
  // temporary file or read a half-written tape.
  std::random_device rng;
  const std::string part = base::cat(path, ".", std::to_string(rng()), ".", std::to_string(rng()), ".part");
#ifdef _WIN32
  const std::string command = base::cat("xz -dc \"", packed, "\" > \"", part, "\"");
#else
  const std::string command = base::cat("xz -dc '", packed, "' > '", part, "'");
#endif
  const int code = std::system(command.c_str());  // NOLINT(concurrency-mt-unsafe,cert-env33-c,bugprone-command-processor)
  if (code != 0) base::fail(base::cat("cannot unpack ", packed, " (is xz installed?)"));
  // A rename within the directory replaces the tape in one step (what `mv -f` did), on Windows as on Linux.
  std::filesystem::rename(part, path, ec);
  if (ec) {
    std::filesystem::remove(part, ec);
    if (!std::filesystem::exists(path, ec)) base::fail(base::cat("cannot move the unpacked tape into place: ", path));
  }
  return path;
}

}  // namespace cl::client
