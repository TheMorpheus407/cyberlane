// The files of one language, content/locales/<code>/: language.json says how the language writes numbers, plurals and
// capitals, every other .json file holds texts, {"English text": "text in the language"}. What stands in them is
// somebody else's text and is tested before it is used: size, UTF-8, shape, the places of every pattern. An entry that
// fails is left out and its English text is shown; a language.json that fails takes the language out.
// content/locales/README.md describes the files for those who write them.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "client/words/plural.h"

namespace cl::client::words {

/** How a language writes numbers; the values here are those of English. */
struct NumberSigns {
  std::string decimal = ".";
  std::string group = ",";
  std::string minus = "-";
  /** The first whole number that is written in groups of three: 1000, or 10000 where 1234 stays together. */
  double groupFrom = 1000;
};

/** language.json. */
struct LanguageFile {
  std::string code;
  std::string name;
  /** The system's languages it is for besides its code, in lower case. */
  std::vector<std::string> tags;
  bool complete = false;
  Plurals plurals;
  NumberSigns signs;
  std::vector<std::pair<std::string, std::string>> capitals;
};

/** One text of a language: the text, or its form for each kind of number. */
struct Entry {
  std::string text;
  std::vector<std::pair<std::string, std::string>> forms;
};

struct TextHash {
  using is_transparent = void;
  std::size_t operator()(std::string_view text) const noexcept { return std::hash<std::string_view>{}(text); }
};
/** The texts by their English, or by "English|context". */
using Table = std::unordered_map<std::string, Entry, TextHash, std::equal_to<>>;

/** Where a complaint about a file goes. */
using Complain = std::function<void(const std::string&)>;

/** Whether a folder's name is a language's code: "de", "pt-BR", "sr-Latn-RS", "es-419", written exactly so. */
bool isLanguageCode(std::string_view name);

/** A language's name as a system gives it ("pt_BR.UTF-8"), in the form the tags are held against ("pt-br"); empty for none. */
std::string systemTag(std::string_view name);

/** The languages found below `directory`, in the order of their codes; none when there is no such directory. */
std::vector<LanguageFile> findLanguages(const std::string& directory, const Complain& complain);

/** The texts of a language found before. */
Table readTables(const std::string& directory, const LanguageFile& language, const Complain& complain);

/** A number with a language's signs. */
std::string writeNumber(double value, int decimals, const NumberSigns& signs);

}  // namespace cl::client::words
