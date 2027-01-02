// The words of the interface in the player's language. The game is written in English; every other language is one
// folder content/locales/<code>/ of plain JSON (its README.md says how one is made). Which languages there are is what
// lies in that folder: no code, menu or test names one.
//
// One object per running game, made before the client. The client gets it (ClientConfig::words) and so do the widgets
// that hold words of their own, also when a recorded match is played and there is no real client.
//
// A text is looked up by its English wording, which is also what is shown when the language has none for it: with
// English nothing is looked up and every text comes back as it went in.
//
// No call throws. All calls come from the thread that steps the client.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "client/view/types.h"

namespace cl::view {

struct WordsConfig {
  /** Directory of the game's content; the languages are the folders below its locales/. */
  std::string contentDir;
  /** A language asked for on the command line: it holds until the player chooses another. Empty: none. */
  std::string forced;
  /** The operating system's language as it names it ("de-AT", "pt_BR.UTF-8"). Empty: not known. */
  std::string system;
};

/** A language the game can be shown in. */
struct Language {
  std::string code;  // "en", or the folder's name: "fr", "pt-BR"
  std::string name;  // in the language itself: "Français"
  /** Whether it is finished. One that is not is never chosen by the system's language, only by the player. */
  bool complete = false;
};

/** What stands for {name} in a pattern. */
using WordArg = std::pair<std::string_view, std::string>;
using WordArgs = std::vector<WordArg>;

class Words {
 public:
  virtual ~Words() = default;

  /** Reads what languages there are and chooses one: the forced, else the system's, else English. */
  static std::shared_ptr<Words> create(const WordsConfig& config);

  // ---- The choice.

  /** English, then every language found, in the order of their codes. */
  virtual const std::vector<Language>& languages() const = 0;
  /** The code of the language shown now: "en", a folder's name, or kPseudo. */
  virtual const std::string& active() const = 0;
  /** What the player chose: a code of languages(), or empty for the system's language. */
  virtual const std::string& chosen() const = 0;
  /** The player's choice of an earlier run. A forced language stays; a code that is not known (any more) chooses nothing. */
  virtual void restore(std::string_view code) = 0;
  /** The player chooses: a code of languages(), or empty for the system's language. */
  virtual void choose(std::string_view code) = 0;
  /** Counts up with every change of the language shown, so that what was worded before can be worded anew. */
  virtual std::uint32_t revision() const = 0;

  // ---- The words.

  /** A whole text. */
  virtual std::string say(std::string_view english) const = 0;
  /**
   * A text that means something else, or is bent differently, in another place ("Off" of the shadows): `context` is a
   * short stable id, never shown. A language that words the place itself has "Off|shadows"; else its "Off" is taken.
   */
  virtual std::string sayIn(std::string_view context, std::string_view english) const = 0;
  /** A pattern with named places: format("Join {server}", {{"server", name}}). What is put in is never read as a pattern. */
  virtual std::string format(std::string_view pattern, const WordArgs& args) const = 0;
  /**
   * A text with a number of things: count(n, 0, "{n} entry", "{n} entries"). `decimals`: how many the number is shown
   * with, which decides the form in some languages. {n} is the number with the language's signs. `one` is the English
   * for exactly 1; a text that does not change in English gives the same twice.
   */
  virtual std::string count(double n, int decimals, std::string_view one, std::string_view other, const WordArgs& args = {}) const = 0;
  /** A number with the language's signs: 12345.5 with one decimal is "12,345.5" in English. */
  virtual std::string number(double value, int decimals) const = 0;
  /** Pairs applied before a text is put in capitals: what the general rule gets wrong for the language (i, İ in Turkish). */
  virtual const std::vector<std::pair<std::string, std::string>>& capitals() const = 0;
};

/** The developer's language: every text that went through the lookup, in brackets, with accents and a third longer. */
inline constexpr std::string_view kPseudo = "pseudo";

}  // namespace cl::view
