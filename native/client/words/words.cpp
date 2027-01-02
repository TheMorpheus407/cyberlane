// The words of the interface (client/view/words.h): which language is shown, and its texts. Only the texts of the
// language shown are in memory. Everything that can throw is caught here; the engine's modules never see it.
#include "client/view/words.h"

#include <algorithm>
#include <exception>

#include "base/host.h"
#include "base/string.h"
#include "client/words/language.h"
#include "client/words/pattern.h"
#include "client/words/say.h"

namespace cl::client {

namespace {

const std::string ENGLISH = "en";

void complain(const std::string& what) {
  base::consoleError(base::cat("cyberlane words: ", what));
}

class WordBook final : public view::Words {
 public:
  explicit WordBook(const view::WordsConfig& config) {
    languages_.push_back({.code = ENGLISH, .name = "English", .complete = true});
    try {
      directory_ = base::cat(config.contentDir, "/locales");
      system_ = words::systemTag(config.system);
      files_ = words::findLanguages(directory_, &complain);
      for (const words::LanguageFile& file : files_) languages_.push_back({.code = file.code, .name = file.name, .complete = file.complete});
      if (config.forced == view::kPseudo) {
        forced_ = config.forced;
      } else if (!config.forced.empty()) {
        forced_ = match(words::systemTag(config.forced), false);
        if (forced_.empty()) complain("the language asked for on the command line is not there");
      }
    } catch (const std::exception& e) {
      complain(e.what());
    }
    settle();
  }

  const std::vector<view::Language>& languages() const override { return languages_; }
  const std::string& active() const override { return active_; }
  const std::string& chosen() const override { return forced_.empty() ? chosen_ : forced_; }
  std::uint32_t revision() const override { return revision_; }

  void restore(std::string_view code) override {
    chosen_ = known(code) ? std::string(code) : std::string();
    settle();
  }

  void choose(std::string_view code) override {
    forced_.clear();
    restore(code);
  }

  std::string say(std::string_view english) const override {
    if (active_ == view::kPseudo) return words::pseudoText(english);
    const words::Entry* entry = find(english);
    return entry != nullptr && !entry->text.empty() ? entry->text : std::string(english);
  }

  std::string sayIn(std::string_view context, std::string_view english) const override {
    if (!table_.empty()) {
      const words::Entry* entry = find(base::cat(english, "|", context));
      if (entry != nullptr && !entry->text.empty()) return entry->text;
    }
    return say(english);
  }

  std::string format(std::string_view pattern, const view::WordArgs& args) const override { return words::fill(say(pattern), args); }

  std::string count(double n, int decimals, std::string_view one, std::string_view other, const view::WordArgs& args) const override {
    std::string pattern(n == 1 && decimals <= 0 ? one : other);
    if (active_ == view::kPseudo) {
      pattern = words::pseudoText(pattern);
    } else if (const words::Entry* entry = find(other)) {
      if (!entry->text.empty()) pattern = entry->text;
      // The form of the number; the one every number has; else the English.
      for (const std::string_view wanted : {words::PLURAL_OTHER, file_->plurals.form(n, decimals)}) {
        for (const auto& [form, text] : entry->forms) {
          if (form == wanted) pattern = text;
        }
      }
    }
    view::WordArgs all = args;
    all.emplace_back("n", number(n, decimals));
    return words::fill(pattern, all);
  }

  std::string number(double value, int decimals) const override {
    return words::writeNumber(value, decimals, file_ != nullptr ? file_->signs : words::NumberSigns{});
  }

  const std::vector<std::pair<std::string, std::string>>& capitals() const override {
    static const std::vector<std::pair<std::string, std::string>> none;
    return file_ != nullptr ? file_->capitals : none;
  }

 private:
  const words::Entry* find(std::string_view key) const {
    const auto at = table_.find(key);
    return at == table_.end() ? nullptr : &at->second;
  }

  const words::LanguageFile* fileOf(std::string_view code) const {
    const auto at = std::find_if(files_.begin(), files_.end(), [&](const words::LanguageFile& file) { return file.code == code; });
    return at == files_.end() ? nullptr : &*at;
  }

  bool known(std::string_view code) const { return code == ENGLISH || fileOf(code) != nullptr; }

  /** The language for a tag: the one that has it, else for the tag without its last part ("de-at", "de"); empty for none. */
  std::string match(std::string tag, bool completeOnly) const {
    while (!tag.empty()) {
      if (tag == ENGLISH) return ENGLISH;
      for (const words::LanguageFile& file : files_) {
        if (completeOnly && !file.complete) continue;
        if (base::toLowerCase(file.code) == tag || std::find(file.tags.begin(), file.tags.end(), tag) != file.tags.end()) return file.code;
      }
      const std::size_t cut = tag.rfind('-');
      tag.resize(cut == std::string::npos ? 0 : cut);
    }
    return {};
  }

  /** Shows the language that holds now: the forced, else the chosen, else the system's if it is finished, else English. */
  void settle() {
    std::string wanted = !forced_.empty() ? forced_ : !chosen_.empty() ? chosen_ : match(system_, true);
    if (wanted.empty()) wanted = ENGLISH;
    if (wanted == active_) return;
    table_.clear();
    file_ = fileOf(wanted);
    try {
      if (file_ != nullptr) table_ = words::readTables(directory_, *file_, &complain);
    } catch (const std::exception& e) {
      complain(e.what());
    }
    active_ = wanted;
    ++revision_;
  }

  std::string directory_;
  std::string system_, forced_, chosen_, active_ = ENGLISH;
  std::vector<words::LanguageFile> files_;
  std::vector<view::Language> languages_;
  /** The language shown and its texts; null and empty for English. */
  const words::LanguageFile* file_ = nullptr;
  words::Table table_;
  std::uint32_t revision_ = 0;
};

thread_local std::shared_ptr<const view::Words> given;

}  // namespace

void useWords(std::shared_ptr<const view::Words> words) {
  given = std::move(words);
}

std::string say(std::string_view english) {
  return given ? given->say(english) : std::string(english);
}

std::string sayIn(std::string_view context, std::string_view english) {
  return given ? given->sayIn(context, english) : std::string(english);
}

std::string sayFormat(std::string_view pattern, const view::WordArgs& args) {
  return given ? given->format(pattern, args) : words::fill(pattern, args);
}

std::string sayCount(double n, int decimals, std::string_view one, std::string_view other, const view::WordArgs& args) {
  if (given) return given->count(n, decimals, one, other, args);
  view::WordArgs all = args;
  all.emplace_back("n", words::writeNumber(n, decimals, {}));
  return words::fill(n == 1 && decimals <= 0 ? one : other, all);
}

}  // namespace cl::client

namespace cl::view {

std::shared_ptr<Words> Words::create(const WordsConfig& config) {
  return std::make_shared<cl::client::WordBook>(config);
}

}  // namespace cl::view
