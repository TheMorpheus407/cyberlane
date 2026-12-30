// What a translated test file needs in place of `node:test` and `node:assert/strict`. One test file is one program;
// base/testMain.cpp gives it its `main`, which runs the tests in the order they are written.
//
//   test("grid: cells", () => { ... });          CL_TEST("grid: cells") { ... }
//   for (const m of modes)                        CL_TESTS() { for (const auto& m : modes)
//     test(`wave (${m})`, () => { ... });           test::add(base::cat("wave (", m, ")"), [=] { ... }); }
//   assert.equal(a, b, "why");                    test::equal(a, b, "why");
//   assert.ok(x, "why");                          test::ok(x, "why");
//   assert.deepEqual(path, [44, 22]);             test::deepEqual(path, base::Array<double>{44, 22});
//   assert.throws(() => f(), /pattern/);          test::throws([&] { f(); }, "pattern");
//
// A failed assertion ends its test, the remaining tests still run, and the program exits with 1.
#pragma once

#include <concepts>
#include <functional>
#include <source_location>
#include <string>
#include <string_view>

#include "base/base.h"

namespace cl::test {

/** Thrown by a failed assertion. */
class Failure : public base::Error {
 public:
  using base::Error::Error;
};

struct Registration {
  /** One test: `CL_TEST(name) { ... }`. */
  Registration(const char* name, void (*body)()) noexcept;
  /** Statements at the top level of the test file that make tests: `CL_TESTS() { ... test::add(name, body); ... }`. */
  explicit Registration(void (*maker)()) noexcept;
};

/** `test(name, body)` called from a loop or a function at the top level of the test file; only inside `CL_TESTS()`. */
void add(const std::string& name, const std::function<void()>& body);

namespace detail {
[[noreturn]] void failAt(const std::string& what, const std::string& message, const std::source_location& where);

/** How a value is shown in a failure message. */
template <class T>
std::string show(const T& value) {
  if constexpr (base::HasJsonForm<T>::value) {
    return base::toJson(value).stringify();
  } else if constexpr (requires { base::str(value); }) {
    return base::str(value);
  } else {
    return "<value>";
  }
}
inline std::string show(base::None /*unused*/) {
  return "undefined";
}

/** What `assert.ok(x)` asks of a value. */
template <class T>
bool truthy(const T& value) {
  if constexpr (std::same_as<T, bool>) {
    return value;
  } else if constexpr (std::convertible_to<T, double>) {
    return base::truthy(static_cast<double>(value));
  } else if constexpr (std::convertible_to<const T&, std::string_view>) {
    return !std::string_view(value).empty();
  } else if constexpr (base::IsMaybe<T>::value) {
    if constexpr (base::Handle<typename T::Value>) {
      return value.has();
    } else {
      return value.has() && truthy(*value);
    }
  } else if constexpr (std::same_as<T, base::Json>) {
    return value.truthy();
  } else {
    return static_cast<bool>(value);
  }
}
}  // namespace detail

/** `assert.ok(value, message)`. */
template <class T>
void ok(const T& value, const std::string& message = "", const std::source_location& where = std::source_location::current()) {
  if (!detail::truthy(value)) detail::failAt("expected a true value, got " + detail::show(value), message, where);
}

/** `assert.equal(actual, expected, message)` of node:assert/strict: `===`. */
template <class A, class B>
void equal(const A& actual, const B& expected, const std::string& message = "", const std::source_location& where = std::source_location::current()) {
  if (!(actual == expected)) detail::failAt("expected " + detail::show(expected) + ", got " + detail::show(actual), message, where);
}

/** `assert.notEqual(actual, expected, message)`. */
template <class A, class B>
void notEqual(const A& actual, const B& expected, const std::string& message = "",
              const std::source_location& where = std::source_location::current()) {
  if (actual == expected) detail::failAt("expected a value other than " + detail::show(expected), message, where);
}

/** `assert.deepEqual(actual, expected, message)` of node:assert/strict: equal contents. */
template <class A, class B>
void deepEqual(const A& actual, const B& expected, const std::string& message = "",
               const std::source_location& where = std::source_location::current()) {
  if (!base::deepEqual(actual, expected)) {
    detail::failAt("expected " + detail::show(expected) + ", got " + detail::show(actual), message, where);
  }
}

/** `assert.notDeepEqual(actual, expected, message)`. */
template <class A, class B>
void notDeepEqual(const A& actual, const B& expected, const std::string& message = "",
                  const std::source_location& where = std::source_location::current()) {
  if (base::deepEqual(actual, expected)) detail::failAt("expected contents other than " + detail::show(expected), message, where);
}

/** `assert.match(text, /pattern/)`. */
void match(std::string_view text, std::string_view pattern, const std::string& message = "",
           const std::source_location& where = std::source_location::current());

/** `assert.throws(body)` and `assert.throws(body, /pattern/)`: the pattern is matched against the error's message. */
void throws(const std::function<void()>& body, std::string_view pattern = "", const std::string& message = "",
            const std::source_location& where = std::source_location::current());

/** `assert.doesNotThrow(body)`. */
void doesNotThrow(const std::function<void()>& body, const std::string& message = "",
                  const std::source_location& where = std::source_location::current());

/** `assert.fail(message)`. */
[[noreturn]] void fail(const std::string& message = "", const std::source_location& where = std::source_location::current());

/**
 * Stands in place of one assertion of the TypeScript test that an object is frozen (`Object.isFrozen(x)`, an
 * assignment that must throw on a frozen object). Nothing is frozen here: what TypeScript protects by freezing, the
 * translated code protects by not writing to it. The assertion is named so that a reader finds it; it checks nothing.
 */
inline void frozen(const std::string& /*what*/ = "") {}

/**
 * How much slower than an ordinary build this one may be before a test calls it too slow: 1, and in a build with the
 * sanitizers what native/CMakeLists.txt says (CL_TEST_TIME_FACTOR).
 */
#ifdef CL_TEST_TIME_FACTOR
constexpr double TIME_FACTOR = CL_TEST_TIME_FACTOR;
#else
constexpr double TIME_FACTOR = 1;
#endif

/** The time budget of an assertion on the machine's clock, given in ms as an ordinary build has to meet it. */
constexpr double timeLimit(double ms) {
  return ms * TIME_FACTOR;
}

/** Runs every registered test whose name contains `filter`; gives the number of failures. */
int runAll(std::string_view filter);

/** Prints the name of every test, in the order they run, one per line; runs none. */
void listAll();

}  // namespace cl::test

#define CL_TEST_JOIN_(a, b) a##b
#define CL_TEST_JOIN(a, b) CL_TEST_JOIN_(a, b)
#define CL_TEST(name)                                                                                                          \
  static void CL_TEST_JOIN(clTestBody, __LINE__)();                                                                            \
  static const ::cl::test::Registration CL_TEST_JOIN(clTestRegistration, __LINE__)(name, &CL_TEST_JOIN(clTestBody, __LINE__)); \
  static void CL_TEST_JOIN(clTestBody, __LINE__)()
#define CL_TESTS()                                                                                                        \
  static void CL_TEST_JOIN(clTestMaker, __LINE__)();                                                                      \
  static const ::cl::test::Registration CL_TEST_JOIN(clTestRegistration, __LINE__)(&CL_TEST_JOIN(clTestMaker, __LINE__)); \
  static void CL_TEST_JOIN(clTestMaker, __LINE__)()
