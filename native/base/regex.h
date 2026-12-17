// Regular expressions for the patterns the game uses: validation of names and ids, and a few replacements. The
// grammar is ECMAScript's without look-behind, named groups and Unicode classes, and without the `u` flag: a
// pattern matches UTF-16 code units, as JavaScript's does. `.` is one code unit (a character beyond the basic plane
// is two), `\uXXXX` and `\xXX` are code units, also as the ends of a range in a class, and `\s` is JavaScript's
// white space; `\w`, `\d` and `\b` know ASCII only, as in JavaScript. Texts go in and come out as UTF-8; a match
// that takes one half of a surrogate pair comes out as base::fromUtf16 writes a lone surrogate. A pattern and a
// text that are both ASCII are matched by byte, which is the same there and faster.
//
// What differs from JavaScript: "i" folds the case of ASCII letters only, `\S` inside a class knows the white space
// of ASCII only, and `split` neither splits at empty matches nor adds the groups of the separator to the parts.
//
//   /^[a-z0-9_]{1,24}$/.test(s)                  base::RegExp("^[a-z0-9_]{1,24}$").test(s)
//   s.replace(/([a-z])([A-Z])/g, "$1 $2")        base::RegExp("([a-z])([A-Z])", "g").replace(s, "$1 $2")
//   const m = /^(\w+)\[(\d+)\]$/.exec(s)         const auto m = base::RegExp("^(\\w+)\\[(\\d+)\\]$").exec(s);
#pragma once

#include <string>
#include <string_view>

#include "base/array.h"
#include "base/fn.h"
#include "base/optional.h"
#include "base/ref.h"

namespace cl::base {

class RegExp {
 public:
  /** `flags`: "g" (replace every match), "i" (ignore case). */
  explicit RegExp(std::string_view pattern, std::string_view flags = "");

  /** `re.test(text)`. */
  [[nodiscard]] bool test(std::string_view text) const;
  /** `re.exec(text)` and `text.match(re)` without "g": the match and its groups, empty if there is none. */
  [[nodiscard]] Opt<Array<Opt<std::string>>> exec(std::string_view text) const;
  /** `text.replace(re, replacement)`; `$1`, `$2` and `$&` in the replacement stand for groups and the match. */
  [[nodiscard]] std::string replace(std::string_view text, std::string_view replacement) const;
  /** `text.replace(re, (match, group1, ...) => ...)`: the callback gets the match and its groups as a list. */
  [[nodiscard]] std::string replace(std::string_view text, const Fn<std::string(const Array<Opt<std::string>>&)>& replacement) const;
  /** `text.split(re)`. */
  [[nodiscard]] Array<std::string> split(std::string_view text) const;

 private:
  struct Compiled;
  Ref<Compiled> compiled_;
  bool global_ = false;
};

/** `text.split(separator)` with a string separator; an empty separator splits into code units. */
Array<std::string> split(std::string_view text, std::string_view separator);

}  // namespace cl::base
