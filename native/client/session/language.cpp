// The language row of the settings (language.h).
#include "client/session/language.h"

#include <variant>

#include "client/words/say.h"

namespace cl::client {

namespace {
const std::string ROW = "language";
/** The choice "System": the client's store and the intent name it so, the words have an empty code for it. */
const std::string SYSTEM = "system";

base::Json option(const std::string& id, const std::string& label, const std::string& tip, bool selected) {
  return base::Json(base::JsonObject{{"id", id}, {"label", label}, {"tip", tip}, {"selected", selected}, {"enabled", true}});
}
}  // namespace

LanguageChoice::LanguageChoice(base::Ref<Store> store, std::shared_ptr<view::Words> words) : store_(store), words_(std::move(words)) {
  if (!words_) return;
  const auto stored = store_->get(LANGUAGE_STORAGE_KEY);
  // A code of a language that is gone chooses nothing and stays in the store: it holds again when the language is back.
  if (stored.has() && *stored != SYSTEM) words_->restore(*stored);
}

bool LanguageChoice::intent(const view::Intent& intent) {
  const auto* set = std::get_if<view::SettingSet>(&intent);
  if (set == nullptr || set->id != ROW) return false;
  if (!words_) return true;
  bool known = set->choice == SYSTEM;
  for (const view::Language& language : words_->languages()) known = known || language.code == set->choice;
  if (!known) return true;
  words_->choose(set->choice == SYSTEM ? std::string() : set->choice);
  store_->set(LANGUAGE_STORAGE_KEY, set->choice);
  return true;
}

void LanguageChoice::frame(const base::Record<base::Json>& frame, bool inMatch) const {
  if (!words_ || inMatch) return;
  const base::Json settings = frame.get("settings").orElse(base::Json{});
  if (!settings.isObject() || !settings["settings"].isArray()) return;
  const std::string& chosen = words_->chosen();
  base::JsonArray choices;
  choices.push(option(SYSTEM, say("System"), "", chosen.empty()));
  for (const view::Language& language : words_->languages()) {
    // A language is called by its own name in every language, so that a player finds his.
    const std::string tip = language.complete ? std::string() : say("This translation is not finished. What is missing is shown in English.");
    choices.push(option(language.code, language.name, tip, language.code == chosen));
  }
  if (chosen == view::kPseudo) choices.push(option(chosen, chosen, "", true));
  settings["settings"].asArray().push(
      base::Json(base::JsonObject{{"id", ROW}, {"category", ROW}, {"label", say("Language")}, {"kind", "Choice"}, {"choices", choices}}));
}

}  // namespace cl::client
