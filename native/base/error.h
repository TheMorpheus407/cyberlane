// The error type of the translated code: `throw new Error(message)` is `throw base::Error(message)`.
#pragma once

#include <stdexcept>
#include <string>

namespace cl::base {

class Error : public std::runtime_error {
 public:
  explicit Error(const std::string& message) : std::runtime_error(message) {}
  /** The text given at construction (`e.message` in TypeScript). */
  [[nodiscard]] std::string message() const { return what(); }
};

/** Throws `Error(message)`. Out of line, so that the checks in the containers stay small at their call sites. */
[[noreturn]] void fail(const std::string& message);

}  // namespace cl::base
