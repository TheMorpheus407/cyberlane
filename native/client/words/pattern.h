// Texts with named places ("Join {server}") and the tests a text of a language file must pass before it is shown.
#pragma once

#include <set>
#include <string>
#include <string_view>

#include "client/view/words.h"

namespace cl::client::words {

/** The names of a pattern's places. A place is a brace, a letter, up to 31 letters or digits, a brace; other braces are text. */
std::set<std::string> places(std::string_view pattern);

/** The pattern with its places filled, in one pass: what is put in is not read again. A place without a value stays as it is. */
std::string fill(std::string_view pattern, const view::WordArgs& args);

/**
 * Whether a text can be shown as it is: sound UTF-8 without control characters and without the signs that turn the
 * direction of the writing (with them a text can show something else than it says).
 */
bool isCleanText(std::string_view text);

/** The text as the developer's language shows it: accents on the letters, a third longer, in brackets; its places kept. */
std::string pseudoText(std::string_view english);

}  // namespace cl::client::words
