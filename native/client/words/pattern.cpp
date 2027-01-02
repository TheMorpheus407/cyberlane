// Named places, the test of foreign texts and the developer's language (pattern.h).
#include "client/words/pattern.h"

#include <cstddef>
#include <cstdint>

namespace cl::client::words {

namespace {

constexpr std::size_t LONGEST_NAME = 32;

bool isLetter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/** The name of the place that starts at `at` (its opening brace); empty when none starts there. */
std::string_view placeAt(std::string_view text, std::size_t at) {
  if (text[at] != '{' || at + 1 >= text.size() || !isLetter(text[at + 1])) return {};
  std::size_t end = at + 1;
  while (end < text.size() && (isLetter(text[end]) || (text[end] >= '0' && text[end] <= '9'))) ++end;
  if (end >= text.size() || text[end] != '}' || end - at - 1 > LONGEST_NAME) return {};
  return text.substr(at + 1, end - at - 1);
}

/** Reads the character at `at` and moves behind it; false for bytes that are no UTF-8. */
bool nextCharacter(std::string_view text, std::size_t& at, std::uint32_t& character) {
  const auto byte = [&](std::size_t k) {
    return static_cast<unsigned char>(text[k]);
  };
  const unsigned char first = byte(at);
  const std::size_t length = first < 0x80 ? 1 : (first & 0xE0) == 0xC0 ? 2 : (first & 0xF0) == 0xE0 ? 3 : (first & 0xF8) == 0xF0 ? 4 : 0;
  if (length == 0 || at + length > text.size()) return false;
  character = length == 1 ? first : first & (0xFFU >> (length + 1));
  for (std::size_t k = 1; k < length; ++k) {
    if ((byte(at + k) & 0xC0) != 0x80) return false;
    character = (character << 6) | (byte(at + k) & 0x3FU);
  }
  // The shortest form only, no halves of surrogate pairs, nothing beyond the last code point.
  constexpr std::uint32_t SMALLEST[] = {0, 0, 0x80, 0x800, 0x10000};
  if (character < SMALLEST[length] || (character >= 0xD800 && character <= 0xDFFF) || character > 0x10FFFF) return false;
  at += length;
  return true;
}

}  // namespace

std::set<std::string> places(std::string_view pattern) {
  std::set<std::string> out;
  for (std::size_t at = 0; at < pattern.size(); ++at) {
    if (const std::string_view name = placeAt(pattern, at); !name.empty()) out.emplace(name);
  }
  return out;
}

std::string fill(std::string_view pattern, const view::WordArgs& args) {
  std::string out;
  out.reserve(pattern.size() + 32);
  for (std::size_t at = 0; at < pattern.size();) {
    const std::string_view name = placeAt(pattern, at);
    const std::string* value = nullptr;
    for (const auto& [key, given] : args) {
      if (!name.empty() && key == name) value = &given;
    }
    if (value == nullptr) {
      out += pattern[at++];
      continue;
    }
    out += *value;
    at += name.size() + 2;
  }
  return out;
}

bool isCleanText(std::string_view text) {
  for (std::size_t at = 0; at < text.size();) {
    std::uint32_t c = 0;
    if (!nextCharacter(text, at, c)) return false;
    const bool control = (c < 0x20 && c != '\n') || (c >= 0x7F && c < 0xA0) || c == 0xFEFF || c == 0x2028 || c == 0x2029;
    const bool turns = c == 0x061C || c == 0x200E || c == 0x200F || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069);
    if (control || turns) return false;
  }
  return true;
}

std::string pseudoText(std::string_view english) {
  if (english.empty()) return {};
  constexpr std::string_view PLAIN = "aeiouyAEIOUYcnszCNSZ";
  constexpr std::string_view ACCENTED[] = {"à", "é", "î", "ö", "ü", "ý", "À", "É", "Î", "Ö", "Ü", "Ý", "ç", "ñ", "š", "ž", "Ç", "Ñ", "Š", "Ž"};
  std::string out = "[";
  for (std::size_t at = 0; at < english.size();) {
    if (const std::string_view name = placeAt(english, at); !name.empty()) {
      out += english.substr(at, name.size() + 2);
      at += name.size() + 2;
      continue;
    }
    const std::size_t letter = PLAIN.find(english[at]);
    if (letter == std::string_view::npos) {
      out += english[at];
    } else {
      out += ACCENTED[letter];
    }
    ++at;
  }
  // Other languages are longer than English: a third is what a box has to have room for.
  out += ' ';
  out.append(english.size() / 3 + 1, '~');
  return out + "]";
}

}  // namespace cl::client::words
