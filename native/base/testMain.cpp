// The `main` of every test program and the out-of-line parts of base/test.h.
// usage: <test program> [text | --filter text]   runs the tests whose name contains the text (all without it); exit
//                                                code 1 on failure. A crash names the test it happened in.
//        <test program> --list                   prints the names of the tests in the order they run; runs none
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include "base/test.h"

namespace cl::test {

namespace {
struct Case {
  std::string name;
  std::function<void()> body;
};

/** What a test file registers during static initialisation, in the order it is written: a test, or statements that make tests. */
struct Written {
  std::string name;
  void (*body)();
  void (*maker)();
};

std::vector<Written>& written() {
  static std::vector<Written> all;
  return all;
}

/** Where `add` puts a test while the statements of a `CL_TESTS()` run. */
std::vector<Case>* making = nullptr;

/** Every test in the order node runs them. The makers run here, after static initialisation. */
std::vector<Case> cases() {
  std::vector<Case> all;
  for (const Written& w : written()) {
    if (w.maker == nullptr) {
      all.push_back({w.name, w.body});
      continue;
    }
    making = &all;
    w.maker();
    making = nullptr;
  }
  return all;
}

/** The test that runs now, for the report of a crash. */
char current[1024] = "(before the first test)";

void crashed(int signal) {
  std::printf("not ok - CRASHED (signal %d) in test: %s\n", signal, current);
  std::fflush(stdout);
  std::_Exit(128 + signal);
}
}  // namespace

Registration::Registration(const char* name, void (*body)()) noexcept {
  written().push_back({name, body, nullptr});
}

Registration::Registration(void (*maker)()) noexcept {
  written().push_back({"", nullptr, maker});
}

void add(const std::string& name, const std::function<void()>& body) {
  if (making == nullptr) throw base::Error("test::add is called inside CL_TESTS() { ... } only");
  making->push_back({name, body});
}

namespace detail {
void failAt(const std::string& what, const std::string& message, const std::source_location& where) {
  std::string text = message.empty() ? what : message + " (" + what + ")";
  text += base::cat(" at ", where.file_name(), ":", static_cast<double>(where.line()));
  throw Failure(text);
}
}  // namespace detail

void match(std::string_view text, std::string_view pattern, const std::string& message, const std::source_location& where) {
  if (!base::RegExp(pattern).test(text)) {
    detail::failAt(base::cat("expected \"", text, "\" to match /", pattern, "/"), message, where);
  }
}

void throws(const std::function<void()>& body, std::string_view pattern, const std::string& message, const std::source_location& where) {
  std::string thrown;
  try {
    body();
  } catch (const Failure&) {
    throw;
  } catch (const std::exception& error) {
    thrown = error.what();
    if (!pattern.empty() && !base::RegExp(pattern).test(thrown)) {
      detail::failAt(base::cat("expected an error matching /", pattern, "/, got \"", thrown, "\""), message, where);
    }
    return;
  }
  detail::failAt("expected an error, none was thrown", message, where);
}

void doesNotThrow(const std::function<void()>& body, const std::string& message, const std::source_location& where) {
  try {
    body();
  } catch (const Failure&) {
    throw;
  } catch (const std::exception& error) {
    detail::failAt(base::cat("expected no error, got \"", error.what(), "\""), message, where);
  }
}

void fail(const std::string& message, const std::source_location& where) {
  detail::failAt("failed", message, where);
}

int runAll(std::string_view filter) {
  int failures = 0;
  int ran = 0;
  std::signal(SIGSEGV, crashed);
  std::signal(SIGABRT, crashed);
  std::signal(SIGFPE, crashed);
#ifdef SIGBUS
  std::signal(SIGBUS, crashed);  // not on Windows
#endif
  for (const Case& test : cases()) {
    if (test.name.find(filter) == std::string::npos) continue;
    ++ran;
    std::snprintf(current, sizeof current, "%s", test.name.c_str());
    try {
      test.body();
      std::printf("ok - %s\n", test.name.c_str());
    } catch (const std::exception& error) {
      ++failures;
      std::printf("not ok - %s\n    %s\n", test.name.c_str(), error.what());
    }
  }
  std::printf("# %d tests, %d failed\n", ran, failures);
  // A program that ran nothing has tested nothing: that is a failure, not a pass.
  if (ran == 0) {
    std::printf("# no test matched\n");
    return 1;
  }
  return failures;
}

void listAll() {
  for (const Case& test : cases()) std::printf("%s\n", test.name.c_str());
}

}  // namespace cl::test

int main(int argc, char** argv) {
  try {
    if (argc > 1 && std::strcmp(argv[1], "--list") == 0) {
      cl::test::listAll();
      return 0;
    }
    const bool named = argc > 2 && std::strcmp(argv[1], "--filter") == 0;
    return cl::test::runAll(named ? argv[2] : argc > 1 ? argv[1] : "") == 0 ? 0 : 1;
  } catch (const std::exception& error) {
    std::printf("not ok - the test program itself: %s\n", error.what());
    return 1;
  }
}
