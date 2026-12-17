#include "base/host.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>
#include <vector>

#include "base/error.h"
#include "base/fspath.h"
#include "base/string.h"

#ifndef CL_CONTENT_DIR
#define CL_CONTENT_DIR ""
#endif

namespace cl::base {

std::string readTextFile(const std::string& path) {
  std::ifstream file(fsPath(path), std::ios::binary);
  if (!file) fail(cat("cannot read ", path));
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

void writeTextFile(const std::string& path, std::string_view text) {
  std::ofstream file(fsPath(path), std::ios::binary | std::ios::trunc);
  file.write(text.data(), static_cast<std::streamsize>(text.size()));
  if (!file) fail(cat("cannot write ", path));
}

bool fileExists(const std::string& path) {
  std::error_code ignored;
  return std::filesystem::exists(fsPath(path), ignored);
}

void consoleLog(std::string_view text) {
  std::printf("%.*s\n", static_cast<int>(text.size()), text.data());
}

void consoleError(std::string_view text) {
  std::fprintf(stderr, "%.*s\n", static_cast<int>(text.size()), text.data());
}

namespace {
thread_local std::function<double()> givenClock;
}  // namespace

void setClock(std::function<double()> clock) {
  givenClock = std::move(clock);
}

double nowMs() {
  if (givenClock) return givenClock();
  const auto sinceStart = std::chrono::steady_clock::now().time_since_epoch();
  return std::chrono::duration<double, std::milli>(sinceStart).count();
}

std::string contentPath(std::string_view relative) {
  const char* fromEnvironment = std::getenv("CL_CONTENT");  // NOLINT(concurrency-mt-unsafe): read once per call, never set
  const std::string directory = fromEnvironment != nullptr ? fromEnvironment : CL_CONTENT_DIR;
  if (directory.empty()) fail("the content directory is unknown: set CL_CONTENT");
  return cat(directory, "/", relative);
}

std::string repoPath(std::string_view relative) {
  return cat(contentPath(".."), "/", relative);
}

Array<std::string> readDir(const std::string& path) {
  std::vector<std::string> names;
  std::error_code error;
  for (std::filesystem::directory_iterator it(fsPath(path), error), end; !error && it != end; it.increment(error)) {
    names.push_back(fsString(it->path().filename()));
  }
  if (error) fail(cat("cannot read the directory ", path));
  std::sort(names.begin(), names.end());
  Array<std::string> out;
  for (const std::string& name : names) out.push(name);
  return out;
}

Array<std::string> readDirRecursive(const std::string& path) {
  std::vector<std::string> names;
  std::error_code error;
  for (std::filesystem::recursive_directory_iterator it(fsPath(path), error), end; !error && it != end; it.increment(error)) {
    names.push_back(fsGenericString(std::filesystem::relative(it->path(), fsPath(path))));
  }
  if (error) fail(cat("cannot read the directory ", path));
  std::sort(names.begin(), names.end());
  Array<std::string> out;
  for (const std::string& name : names) out.push(name);
  return out;
}

bool isDirectory(const std::string& path) {
  std::error_code error;
  return std::filesystem::is_directory(fsPath(path), error);
}

}  // namespace cl::base
