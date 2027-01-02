// The reader of a language's files (language.h).
#include "client/words/language.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <set>
#include <system_error>

#include "base/fspath.h"
#include "base/host.h"
#include "base/json.h"
#include "base/string.h"
#include "client/words/pattern.h"

namespace cl::client::words {

namespace {

constexpr double FORMAT = 1;
constexpr std::size_t MOST_LANGUAGES = 64;
constexpr std::size_t MOST_FILES = 64;
/** So many entries of a language are looked at, the refused and the empty ones among them. */
constexpr std::size_t MOST_ENTRIES = 20000;
constexpr std::size_t LARGEST_LANGUAGE_FILE = 16 * 1024;
constexpr std::size_t LARGEST_TABLE = 2 * 1024 * 1024;
constexpr std::size_t LONGEST_TEXT = 4000;
constexpr std::size_t LONGEST_NAME = 40;
constexpr std::size_t LONGEST_SIGN = 4;
/** So many refused entries of a file are named; the rest is only counted (tools/words-check names them all). */
constexpr int NAMED_ENTRIES = 5;
/** A table is an object of texts and of objects of texts. */
constexpr int TABLE_DEPTH = 2;

const std::string LANGUAGE_FILE = "language.json";

/** A text file of at most `most` bytes; nothing, and `why`, when it cannot be read or is no sound UTF-8. */
std::optional<std::string> readSmallFile(const std::string& path, std::size_t most, std::string& why) {
  std::error_code error;
  if (!std::filesystem::is_regular_file(base::fsPath(path), error)) {
    why = "is missing or no file";
    return std::nullopt;
  }
  std::ifstream file(base::fsPath(path), std::ios::binary);
  std::string text(most + 1, '\0');
  file.read(text.data(), static_cast<std::streamsize>(text.size()));
  if (file.bad() || !file.is_open()) {
    why = "cannot be read";
    return std::nullopt;
  }
  text.resize(static_cast<std::size_t>(file.gcount()));
  if (text.size() > most) {
    why = base::cat("is larger than ", most, " bytes");
    return std::nullopt;
  }
  return text;
}

bool isLower(char c) {
  return c >= 'a' && c <= 'z';
}
bool isUpper(char c) {
  return c >= 'A' && c <= 'Z';
}
bool isDigit(char c) {
  return c >= '0' && c <= '9';
}

/** "menu.json": what a file of texts may be called; other names in the folder are not looked at. */
bool isTableName(std::string_view name) {
  if (!name.ends_with(".json") || name == LANGUAGE_FILE || name.size() > 64) return false;
  const std::string_view stem = name.substr(0, name.size() - 5);
  return !stem.empty() && std::all_of(stem.begin(), stem.end(), [](char c) { return isLower(c) || isDigit(c) || c == '-'; });
}

/** A field of language.json that is a text, tested; false when it is there and is none. */
bool textField(const base::JsonObject& from, const char* key, std::size_t longest, std::string& out) {
  const base::Json value = from.get(key).orElse(base::Json{});
  if (value.isUndefined()) return true;
  const std::string* text = value.ifString();
  if (text == nullptr || text->empty() || text->size() > longest || !isCleanText(*text)) return false;
  out = *text;
  return true;
}

base::JsonObject part(const base::JsonObject& from, const char* key, bool& sound) {
  const base::Json value = from.get(key).orElse(base::Json{});
  if (value.isUndefined()) return {};
  if (value.isObject()) return value.asObject();
  sound = false;
  return {};
}

/** Reads language.json into `out`; the reason when it cannot be used, empty when it can. */
std::string readLanguage(const std::string& path, LanguageFile& out) {
  std::string why;
  const auto text = readSmallFile(path, LARGEST_LANGUAGE_FILE, why);
  if (!text) return why;
  base::Json parsed;
  try {
    parsed = base::Json::parse(*text, TABLE_DEPTH);
  } catch (const std::exception& e) {
    return base::cat("is no sound JSON: ", e.what());
  }
  if (!parsed.isObject()) return "is no JSON object";
  const base::JsonObject o = parsed.asObject();
  if (!(o.get("format").orElse(base::Json{}) == base::Json(FORMAT))) return base::cat("must have \"format\": ", FORMAT);
  if (!textField(o, "name", LONGEST_NAME, out.name) || out.name.empty()) return "has no usable \"name\"";
  const base::Json complete = o.get("complete").orElse(base::Json{});
  if (!complete.isUndefined() && !complete.isBool()) return "has a \"complete\" that is neither true nor false";
  out.complete = complete.isBool() && complete.asBool();
  bool sound = true;
  if (const base::Json tags = o.get("for").orElse(base::Json{}); !tags.isUndefined()) {
    if (!tags.isArray()) return "has a \"for\" that is no list";
    for (const auto& tag : tags.asArray()) {
      if (!tag.isString() || !isLanguageCode(tag.asString())) return "names something in \"for\" that is no language code";
      out.tags.push_back(base::toLowerCase(tag.asString()));
    }
  }
  const base::JsonObject plurals = part(o, "plurals", sound);
  for (const auto& form : plurals.keys()) {
    const base::Json value = plurals[form];
    const std::string* rule = value.ifString();
    if (rule == nullptr || !out.plurals.add(form, *rule)) return "has a rule in \"plurals\" that cannot be read";
  }
  const base::JsonObject numbers = part(o, "numbers", sound);
  if (!textField(numbers, "decimal", LONGEST_SIGN, out.signs.decimal) || !textField(numbers, "group", LONGEST_SIGN, out.signs.group) ||
      !textField(numbers, "minus", LONGEST_SIGN, out.signs.minus))
    return "has a sign in \"numbers\" that cannot be used";
  if (const base::Json from = numbers.get("groupFrom").orElse(base::Json{}); !from.isUndefined()) {
    if (!from.isNumber() || !(from.asNumber() >= 1000 && from.asNumber() <= 1e9)) return "has a \"groupFrom\" that is no number from 1000 on";
    out.signs.groupFrom = from.asNumber();
  }
  const base::JsonObject capitals = part(o, "capitals", sound);
  for (const auto& small : capitals.keys()) {
    const base::Json value = capitals[small];
    const std::string* large = value.ifString();
    if (large == nullptr || small.empty() || small.size() > LONGEST_SIGN || large->empty() || large->size() > LONGEST_SIGN || !isCleanText(small) ||
        !isCleanText(*large))
      return "has a pair in \"capitals\" that cannot be used";
    out.capitals.emplace_back(small, *large);
  }
  return sound ? "" : "has a part that is no object";
}

/** The English of a key: what stands before the context. */
std::string_view englishOf(std::string_view key) {
  return key.substr(0, key.find('|'));
}

enum class Taken { Yes, Empty, No };

/** What a language's rules say about the forms of its texts, reckoned once for all of them. */
struct Forms {
  std::vector<std::string_view> known;
  std::vector<std::string_view> single;
};

bool isIn(const std::vector<std::string_view>& forms, std::string_view form) {
  return std::find(forms.begin(), forms.end(), form) != forms.end();
}

/** Puts one text of a file into `out`. An empty text is one that is not translated yet. */
Taken take(const std::string& key, const base::Json& value, const Forms& language, Entry& out) {
  if (key.empty() || key.size() > LONGEST_TEXT || !isCleanText(key)) return Taken::No;
  const std::set<std::string> wanted = places(englishOf(key));
  const auto fits = [&](const std::string& text, const std::set<std::string>& needed) {
    return text.size() <= LONGEST_TEXT && isCleanText(text) && places(text) == needed;
  };
  if (const std::string* text = value.ifString()) {
    if (text->empty()) return Taken::Empty;
    if (!fits(*text, wanted)) return Taken::No;
    out.text = *text;
    return Taken::Yes;
  }
  if (!value.isObject()) return Taken::No;
  const base::JsonObject forms = value.asObject();
  // "one thing" needs no number; "{n} things" does.
  std::set<std::string> without = wanted;
  without.erase("n");
  for (const auto& form : forms.keys()) {
    const base::Json shape = forms[form];
    const std::string* text = shape.ifString();
    if (text == nullptr || !isIn(language.known, form)) return Taken::No;
    if (text->empty()) continue;
    if (!fits(*text, wanted) && !(isIn(language.single, form) && fits(*text, without))) return Taken::No;
    out.forms.emplace_back(form, *text);
  }
  return out.forms.empty() ? Taken::Empty : Taken::Yes;
}

}  // namespace

bool isLanguageCode(std::string_view name) {
  std::size_t at = 0;
  const auto run = [&](auto kind) {
    const std::size_t start = at;
    while (at < name.size() && kind(name[at])) ++at;
    return at - start;
  };
  const std::size_t language = run(isLower);
  if (language < 2 || language > 3) return false;
  // A script: "-Latn".
  if (at + 2 < name.size() && name[at] == '-' && isUpper(name[at + 1]) && isLower(name[at + 2])) {
    at += 2;
    if (run(isLower) != 3) return false;
  }
  // A region: "-BR" or "-419".
  if (at < name.size() && name[at] == '-') {
    ++at;
    const bool number = at < name.size() && isDigit(name[at]);
    if (number ? run(isDigit) != 3 : run(isUpper) != 2) return false;
  }
  return at == name.size();
}

std::string systemTag(std::string_view name) {
  // POSIX puts the character set and a variant behind the language: "de_DE.UTF-8", "sr_RS@latin".
  std::string tag = base::toLowerCase(name.substr(0, name.find_first_of(".@:")));
  std::replace(tag.begin(), tag.end(), '_', '-');
  return tag == "c" || tag == "posix" ? std::string() : tag;
}

std::vector<LanguageFile> findLanguages(const std::string& directory, const Complain& complain) {
  std::vector<LanguageFile> out;
  if (!base::isDirectory(directory)) return out;
  for (const auto& name : base::readDir(directory)) {
    // The path is made of names that were tested, never of what a file says.
    if (!isLanguageCode(name)) continue;
    const std::string folder = base::cat(directory, "/", name);
    if (!base::isDirectory(folder)) continue;
    if (name == "en") {
      complain("locales/en is not read: English is the language the game is written in");
      continue;
    }
    if (out.size() == MOST_LANGUAGES) {
      complain(base::cat("only the first ", MOST_LANGUAGES, " languages are read"));
      break;
    }
    LanguageFile language;
    language.code = name;
    if (const std::string why = readLanguage(base::cat(folder, "/", LANGUAGE_FILE), language); !why.empty()) {
      complain(base::cat("the language ", name, " is left out: its ", LANGUAGE_FILE, " ", why));
      continue;
    }
    out.push_back(std::move(language));
  }
  return out;
}

Table readTables(const std::string& directory, const LanguageFile& language, const Complain& complain) {
  Table out;
  const std::string folder = base::cat(directory, "/", language.code);
  const Forms forms{.known = language.plurals.forms(), .single = language.plurals.singles()};
  std::size_t files = 0, entries = 0;
  for (const auto& name : base::readDir(folder)) {
    if (entries > MOST_ENTRIES) break;
    if (!isTableName(name) || ++files > MOST_FILES) continue;
    const std::string shown = base::cat(language.code, "/", name);
    std::string why;
    const auto text = readSmallFile(base::cat(folder, "/", name), LARGEST_TABLE, why);
    if (!text) {
      complain(base::cat(shown, " ", why));
      continue;
    }
    base::Json parsed;
    try {
      parsed = base::Json::parse(*text, TABLE_DEPTH);
    } catch (const std::exception& e) {
      complain(base::cat(shown, " is no sound JSON: ", e.what()));
      continue;
    }
    if (!parsed.isObject()) {
      complain(base::cat(shown, " is no JSON object"));
      continue;
    }
    const base::JsonObject texts = parsed.asObject();
    int refused = 0;
    for (const auto& key : texts.keys()) {
      if (++entries > MOST_ENTRIES) {
        complain(base::cat(language.code, ": only the first ", MOST_ENTRIES, " texts are read"));
        break;
      }
      Entry entry;
      const Taken taken = take(key, texts[key], forms, entry);
      if (taken == Taken::Yes) out.try_emplace(key, std::move(entry));
      if (taken != Taken::No) continue;
      if (++refused <= NAMED_ENTRIES)
        complain(base::cat(shown, ": the text for \"", isCleanText(key) ? base::slice(key, 0, 80) : "?", "\" cannot be used and stays English"));
    }
    if (refused > NAMED_ENTRIES) complain(base::cat(shown, ": and ", refused - NAMED_ENTRIES, " more"));
  }
  return out;
}

std::string writeNumber(double value, int decimals, const NumberSigns& signs) {
  // What has no such form (no number, or one so large that its digits mean nothing) is shown as it is.
  if (!std::isfinite(value) || std::fabs(value) >= 1e15) return base::str(value);
  const std::string shown = base::toFixed(std::fabs(value), std::clamp(decimals, 0, 9));
  const std::size_t point = shown.find('.');
  const std::string whole = shown.substr(0, point);
  std::string out = value < 0 && base::toNumber(shown) != 0 ? signs.minus : std::string();
  const bool grouped = base::toNumber(whole) >= signs.groupFrom;
  for (std::size_t k = 0; k < whole.size(); ++k) {
    if (grouped && k > 0 && (whole.size() - k) % 3 == 0) out += signs.group;
    out += whole[k];
  }
  if (point != std::string::npos) out += signs.decimal + shown.substr(point + 1);
  return out;
}

}  // namespace cl::client::words
