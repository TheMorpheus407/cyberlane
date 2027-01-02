// What the league's tools need of the machine beyond native/base/host.h (see host.h). Written for the port.
#include "league/host.h"

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <thread>

#include "base/fspath.h"

namespace cl::league {

static base::Record<base::Null<std::string>> OVERLAY();
static std::string readGitFile(std::string path);
static base::Opt<std::string> refValue(std::string gitDir, std::string commonDir, std::string ref);

// What this thread changed of the process environment: a value, or null where it was deleted. The process
// environment itself is never changed, so that threads never meet on it.
static base::Record<base::Null<std::string>> OVERLAY() {
  static thread_local const base::Record<base::Null<std::string>> value{};
  return value;
}

base::Opt<std::string> getEnv(std::string name) {
  const auto changed = OVERLAY().get(name);
  if (changed.has()) {
    const base::Null<std::string> value = *changed;
    if (value == base::none) return base::none;
    return *value;
  }
  const auto value = std::getenv(name.c_str());
  if (value == nullptr) return base::none;
  return std::string(value);
}

void setEnv(std::string name, std::string value) {
  OVERLAY().set(name, value);
}

void deleteEnv(std::string name) {
  OVERLAY().set(name, base::none);
}

std::string environmentText() {
  return base::stringify(OVERLAY());
}

void adoptEnvironment(std::string text) {
  const auto overlay = OVERLAY();
  for (const auto& name : overlay.keys()) overlay.del(name);
  overlay.assign(base::parse<base::Record<base::Null<std::string>>>(text));
}

void appendTextFile(std::string path, std::string text) {
  std::ofstream out(base::fsPath(path), std::ios::binary | std::ios::app);
  out << text;
  out.flush();
  if (!out) throw base::Error(base::cat("cannot append to ", path));
}

void makeDirectory(std::string path) {
  std::error_code failed;
  std::filesystem::create_directories(base::fsPath(path), failed);
  if (failed && !std::filesystem::is_directory(base::fsPath(path)))
    throw base::Error(base::cat("cannot make the directory ", path, ": ", failed.message()));
}

std::string joinPaths(base::Array<std::string> parts) {
  const auto present = parts.filter([](std::string part) { return !part.empty(); });
  if (present.length() == 0) return ".";
  const std::string text = std::filesystem::path(present.join("/")).lexically_normal().generic_string();
  return text.empty() ? "." : text;
}

std::string dirname(std::string path) {
  std::string trimmed = path;
  while (base::length(trimmed) > 1 && base::endsWith(trimmed, "/")) trimmed = base::slice(trimmed, 0, -1);
  const double slash = base::lastIndexOf(trimmed, "/");
  if (slash < 0) return ".";
  if (slash == 0) return "/";
  return base::slice(trimmed, 0, slash);
}

std::string resolvePath(std::string path) {
  // On Windows an absolute path begins with a drive (C:/...).
  if (base::startsWith(path, "/") || base::fsPath(path).is_absolute()) return joinPath(path);
  return joinPath(std::filesystem::current_path().generic_string(), path);
}

void writeStdout(std::string text) {
  std::fwrite(text.data(), 1, text.size(), stdout);
  std::fflush(stdout);
}

void writeStderr(std::string text) {
  std::fwrite(text.data(), 1, text.size(), stderr);
  std::fflush(stderr);
}

double dateNow() {
  const auto since = std::chrono::system_clock::now().time_since_epoch();
  return static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(since).count());
}

std::string isoDate(double ms) {
  const auto at =
      std::chrono::sys_time<std::chrono::milliseconds>(std::chrono::milliseconds(static_cast<std::chrono::milliseconds::rep>(base::floor(ms))));
  const std::string seconds = std::format("{:%Y-%m-%dT%H:%M:%S}", std::chrono::floor<std::chrono::seconds>(at));
  return base::cat(seconds, ".", base::padStart(base::str(base::mod(base::floor(ms), 1000)), 3, "0"), "Z");
}

double availableParallelism() {
  const double count = std::thread::hardware_concurrency();
  return count > 0 ? count : 1;
}

static std::string readGitFile(std::string path) {
  return base::fileExists(path) ? base::trim(base::readTextFile(path)) : "";
}

/** The commit a reference names: its own file, else the packed references. */
static base::Opt<std::string> refValue(std::string gitDir, std::string commonDir, std::string ref) {
  for (const auto& dir : base::Array<std::string>{gitDir, commonDir}) {
    const std::string own = readGitFile(joinPath(dir, ref));
    if (!own.empty()) return own;
  }
  const std::string packed = readGitFile(joinPath(commonDir, "packed-refs"));
  for (const auto& line : base::split(packed, "\n")) {
    if (base::endsWith(line, " " + ref)) return base::slice(line, 0, base::indexOf(line, " "));
  }
  return base::none;
}

std::string gitHeadShort() {
  try {
    const std::string root = dirname(base::repoPath("content"));
    const std::string dotGit = joinPath(root, ".git");
    std::string gitDir = dotGit;
    if (!base::isDirectory(dotGit)) {
      const std::string link = readGitFile(dotGit);
      if (!base::startsWith(link, "gitdir: ")) return "unknown";
      gitDir = base::slice(link, 8);
      if (!base::startsWith(gitDir, "/")) gitDir = joinPath(root, gitDir);
    }
    std::string commonDir = gitDir;
    const std::string common = readGitFile(joinPath(gitDir, "commondir"));
    if (!common.empty()) commonDir = base::startsWith(common, "/") ? common : joinPath(gitDir, common);
    const std::string head = readGitFile(joinPath(gitDir, "HEAD"));
    std::string commit = head;
    if (base::startsWith(head, "ref: ")) {
      const auto named = refValue(gitDir, commonDir, base::slice(head, 5));
      if (!named.has()) return "unknown";
      commit = *named;
    }
    if (base::length(commit) < 8) return "unknown";
    return base::slice(commit, 0, 8);
  } catch (const base::Error&) {
    return "unknown";
  }
}

}  // namespace cl::league
