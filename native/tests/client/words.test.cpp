// The words of the interface (client/view/words.h) with languages this test makes itself: folders in a temporary
// directory, as somebody who adds a language would make one. Nothing here knows which languages the game ships.
#include "client/view/words.h"

#include <cmath>
#include <filesystem>
#include <string>
#include <string_view>

#include "base/base.h"
#include "base/host.h"
#include "base/test.h"
#include "client/words/language.h"
#include "client/words/pattern.h"
#include "client/words/say.h"

namespace cl::client {

namespace {

namespace fs = std::filesystem;

/** A content directory of the test's own; it goes with the test. */
class Content {
 public:
  Content() {
    static int made = 0;
    path_ = fs::temp_directory_path() / base::cat("cl-words-", base::floor(base::nowMs() * 1000), "-", ++made);
    fs::create_directories(path_ / "locales");
  }
  Content(const Content&) = delete;
  Content& operator=(const Content&) = delete;
  ~Content() {
    std::error_code ignored;
    fs::remove_all(path_, ignored);
  }
  void file(const std::string& name, const std::string& text) const {
    fs::create_directories((path_ / "locales" / name).parent_path());
    base::writeTextFile((path_ / "locales" / name).string(), text);
  }
  [[nodiscard]] std::string path() const { return path_.string(); }
  [[nodiscard]] std::shared_ptr<view::Words> words(const std::string& forced = "", const std::string& system = "") const {
    return view::Words::create({.contentDir = path_.string(), .forced = forced, .system = system});
  }

 private:
  fs::path path_;
};

/** Polish: a language with four forms, other number signs and a number grouped from 10000 on. */
void polish(const Content& content, const std::string& complete = "true") {
  content.file("pl/language.json", base::cat(R"({"format": 1, "name": "Polski", "complete": )", complete, R"(,
    "plurals": {
      "one": "i = 1 and v = 0",
      "few": "v = 0 and i % 10 = 2..4 and i % 100 != 12..14",
      "many": "v = 0 and i != 1 and i % 10 = 0..1 or v = 0 and i % 10 = 5..9 or v = 0 and i % 100 = 12..14"
    },
    "numbers": {"decimal": ",", "group": "\u00a0", "groupFrom": 10000}})"));
  content.file("pl/menu.json", R"({
    "Off": "Wył.", "Off|shadows": "Wyłączone",
    "Join {server} · {line}": "{line}: {server}",
    "{n} drones of {team}": {"one": "dron drużyny {team}", "few": "{n} drony drużyny {team}", "many": "{n} dronów drużyny {team}", "other": "{n} drona drużyny {team}"},
    "Not yet": ""})");
}

std::string codes(const view::Words& words) {
  std::string out;
  for (const view::Language& language : words.languages()) out += base::cat(out.empty() ? "" : " ", language.code, "=", language.name);
  return out;
}

}  // namespace

CL_TEST("words: English is what is written, without any folder") {
  const auto words = view::Words::create({.contentDir = "/no/such/directory", .forced = "", .system = "de-DE"});
  test::equal(codes(*words), "en=English");
  test::equal(words->active(), "en");
  test::equal(words->say("Off"), "Off");
  test::equal(words->sayIn("shadows", "Off"), "Off");
  test::equal(words->format("Join {server} · {line}", {{"server", "Relay"}, {"line", "3/8"}}), "Join Relay · 3/8");
  test::equal(words->count(1, 0, "{n} entry", "{n} entries"), "1 entry");
  test::equal(words->count(0, 0, "{n} entry", "{n} entries"), "0 entries");
  test::equal(words->count(1234567, 0, "{n} entry", "{n} entries"), "1,234,567 entries");
  test::equal(words->number(-1234.5, 1), "-1,234.5");
  test::equal(words->number(-0.04, 1), "0.0", "nothing is not below nothing");
  test::ok(words->capitals().empty());
}

CL_TEST("words: a folder is all a language needs") {
  const Content content;
  polish(content);
  content.file("README.md", "no language");
  const auto words = content.words();
  test::equal(codes(*words), "en=English pl=Polski");
  test::equal(words->active(), "en");
  const std::uint32_t before = words->revision();
  words->choose("pl");
  test::equal(words->active(), "pl");
  test::ok(words->revision() != before, "what was worded can be worded anew");
  test::equal(words->say("Off"), "Wył.");
  test::equal(words->sayIn("shadows", "Off"), "Wyłączone", "the place's own word");
  test::equal(words->sayIn("sound", "Off"), "Wył.", "a place without one takes the plain word");
  test::equal(words->say("Not yet"), "Not yet", "an empty text is one that is still to come");
  test::equal(words->say("Nobody wrote this"), "Nobody wrote this");
  const auto drones = [&](double n, int decimals) {
    return words->count(n, decimals, "one drone of {team}", "{n} drones of {team}", {{"team", "A"}});
  };
  test::equal(drones(1, 0), "dron drużyny A");
  test::equal(drones(3, 0), "3 drony drużyny A");
  test::equal(drones(12, 0), "12 dronów drużyny A");
  test::equal(drones(1.5, 1), "1,5 drona drużyny A");
  test::equal(words->number(1234, 0), "1234");
  test::equal(words->number(12345.5, 1), "12\u00a0345,5");
  words->choose("en");
  test::equal(words->say("Off"), "Off");
  test::equal(drones(1, 0), "one drone of A");
}

CL_TEST("words: places are filled once, in the language's order, and never from what is put in") {
  const Content content;
  polish(content);
  const auto words = content.words("pl");
  test::equal(words->format("Join {server} · {line}", {{"server", "{line}"}, {"line", "{server}"}}), "{server}: {line}");
  test::equal(words::fill("{a}{b} { a} {a", {{"a", "1"}}), "1{b} { a} {a");
}

CL_TEST("words: which language is shown: forced, chosen, the system's if finished, English") {
  const Content content;
  polish(content, "false");
  content.file("pt-BR/language.json", R"j({"format": 1, "name": "Português (Brasil)", "for": ["pt"], "complete": true})j");
  test::equal(content.words("", "pl_PL.UTF-8")->active(), "en", "a language that is not finished is only the player's choice");
  test::equal(content.words("", "pt_BR.UTF-8")->active(), "pt-BR");
  test::equal(content.words("", "pt-PT")->active(), "pt-BR", "by \"for\"");
  test::equal(content.words("", "en_GB")->active(), "en");
  test::equal(content.words("", "C")->active(), "en");
  test::equal(content.words("", "ja-JP")->active(), "en");
  test::equal(content.words("pl", "pt-BR")->active(), "pl", "forced");
  test::equal(content.words("PL_pl", "")->active(), "pl", "forced, as a system writes it");
  test::equal(content.words("nothing", "pt-BR")->active(), "pt-BR", "what cannot be forced is passed over");
  test::equal(content.words("../../pl", "")->active(), "en");

  const auto words = content.words("en", "pt-BR");
  test::equal(words->active(), "en");
  words->restore("pl");
  test::equal(words->active(), "en", "the choice of an earlier run does not lift a forced language");
  words->choose("pl");
  test::equal(words->active(), "pl", "the player's does");
  words->choose("");
  test::equal(words->active(), "pt-BR", "the system's");
  words->restore("xx");
  test::equal(words->chosen(), "", "a stored code that is not known chooses nothing");
  test::equal(words->active(), "pt-BR");
}

CL_TEST("words: the developer's language marks every text and keeps its places") {
  const Content content;
  const auto words = content.words("pseudo");
  test::equal(words->active(), "pseudo");
  test::equal(codes(*words), "en=English", "it is not offered");
  test::equal(words->format("Join {server}", {{"server", "Relay"}}), "[Jöîñ Relay ~~~~~]");
  test::equal(words->count(1, 0, "{n} entry", "{n} entries"), "[1 éñtrý ~~~~]");
  test::equal(words->say(""), "");
}

CL_TEST("words: a bad entry stays English and the others hold") {
  const Content content;
  polish(content);
  content.file("pl/bad.json", R"({
    "Fine": "Dobrze",
    "Kick {name}": "Wyrzuć {nmae}",
    "Leave": "Wyjdź {name}",
    "Turned": "a\u202eb",
    "Broken": "a\u0007b",
    "Half": "a\ud800b",
    "{n} seats": {"one": "{n} miejsce", "few": "miejsca", "other": "{n} miejsca"},
    "{n} rooms": {"one": "{n} pokój", "some": "{n} pokoje", "other": "{n} pokoju"},
    "Number": 7,
    "List": ["a"]})");
  content.file("pl/broken.json", R"({"Later": )");
  content.file("pl/list.json", R"(["Off"])");
  content.file("pl/deep.json", R"({"a": {"one": {"two": "x"}}})");
  content.file("pl/bytes.json", "{\"Bytes\": \"a\xff\", \"Overlong\": \"\xc0\xaf\"}");
  const auto words = content.words("pl");
  test::equal(words->say("Fine"), "Dobrze");
  test::equal(words->say("Off"), "Wył.");
  for (const char* english : {"Kick {name}", "Leave", "Turned", "Broken", "Half", "Number", "List", "Bytes", "Overlong"})
    test::equal(words->say(english), english);
  test::equal(words->count(1, 0, "{n} seat", "{n} seats"), "1 seat", "a form that lost its number takes the entry with it");
  test::equal(words->count(1, 0, "{n} room", "{n} rooms"), "1 room", "and so does a form the language does not have");
}

CL_TEST("words: a language has a limit of entries, and those that cannot be used count too") {
  const Content content;
  polish(content);
  const auto table = [](const std::string& text, int entries) {
    std::string out = "{";
    for (int k = 0; k < entries; ++k) out += base::cat("\"", text, " ", k, " {n}\": {\"one\": \"x\", \"few\": \"x\"},");
    return out + "\"" + text + "\": \"x\"}";
  };
  // Every entry of a file is refused: "few" is no form of a single number and lacks its {n}.
  content.file("pl/a.json", table("a", 100));
  content.file("pl/b.json", table("b", 25000));
  std::string said;
  const auto complain = [&](const std::string& what) {
    said += what + "\n";
  };
  const auto languages = words::findLanguages(base::cat(content.path(), "/locales"), complain);
  test::equal(static_cast<double>(languages.size()), 1);
  const words::Table texts = words::readTables(base::cat(content.path(), "/locales"), languages[0], complain);
  test::ok(texts.contains("a"), "the files before the limit are read");
  test::ok(!texts.contains("b") && !texts.contains("Off"), "nothing behind it is");
  test::ok(said.find("only the first 20000 texts are read") != std::string::npos, said);
}

CL_TEST("words: a language whose language.json cannot be used is left out") {
  const Content content;
  polish(content);
  const auto refused = [&](const std::string& json) {
    content.file("fr/language.json", json);
    return codes(*content.words()) == "en=English pl=Polski";
  };
  test::ok(refused(""));
  test::ok(refused(R"({"name": "Français"})"), "no format");
  test::ok(refused(R"({"format": 2, "name": "Français"})"), "a format of the future");
  test::ok(refused(R"({"format": 1})"), "no name");
  test::ok(refused(R"({"format": 1, "name": "a\u202eb"})"));
  test::ok(refused(R"({"format": 1, "name": "Français", "complete": "yes"})"));
  test::ok(refused(R"({"format": 1, "name": "Français", "for": ["french"]})"));
  test::ok(refused(R"({"format": 1, "name": "Français", "plurals": {"one": "n is 1"}})"));
  test::ok(refused(R"({"format": 1, "name": "Français", "numbers": {"group": ""}})"));
  test::ok(refused(R"({"format": 1, "name": "Français", "numbers": {"groupFrom": 3}})"));
  test::ok(refused(R"({"format": 1, "name": "Français", "capitals": {"i": 1}})"));
  test::ok(refused(R"({"format": 1, "name": "Français", "numbers": []})"));
  test::ok(refused(std::string(20000, ' ') + R"({"format": 1, "name": "Français"})"), "too large");
  test::ok(!refused(R"({"format": 1, "name": "Français", "note": "a field this build does not know"})"));
  // Names that are no code are not looked into, also where the file system does not tell a from A.
  const bool tellsCase = !fs::exists(fs::path(content.path()) / "locales" / "FR");
  for (const char* name : {"FR", "f", "french", "fr_FR", "fr-fr", "fr-FRA", "en", "pl.old"})
    if (tellsCase || std::string_view(name) != "FR") content.file(base::cat(name, "/language.json"), R"({"format": 1, "name": "X"})");
  test::equal(codes(*content.words()), "en=English fr=Français pl=Polski");
}

CL_TEST("words: a language's code") {
  for (const char* code : {"de", "pt-BR", "sr-Latn", "sr-Latn-RS", "es-419", "fil"}) test::ok(words::isLanguageCode(code), code);
  for (const char* code : {"", "d", "DE", "de-", "de-de", "de-DEU", "-DE", "de-Latin", "de/..", "..", "de-DE-x", "es-41", "de-BR-Latn"})
    test::ok(!words::isLanguageCode(code), code);
}

CL_TEST("words: the texts of the client's logic follow the words it was given") {
  const Content content;
  polish(content);
  test::equal(say("Off"), "Off");
  useWords(content.words("pl"));
  test::equal(say("Off"), "Wył.");
  test::equal(sayIn("shadows", "Off"), "Wyłączone");
  test::equal(say(WORDS("Off")), "Wył.");
  test::equal(sayFormat("Join {server} · {line}", {{"server", "S"}, {"line", "L"}}), "L: S");
  test::equal(sayCount(2, 0, "one drone of {team}", "{n} drones of {team}", {{"team", "A"}}), "2 drony drużyny A");
  useWords(nullptr);
  test::equal(sayFormat("Join {server} · {line}", {{"server", "S"}, {"line", "L"}}), "Join S · L");
  test::equal(sayCount(1, 0, "one drone of {team}", "{n} drones of {team}", {{"team", "A"}}), "one drone of A");
}

/** Whatever languages the game ships: each is read without a complaint, by the same rules as the test's own. */
CL_TEST("words: every shipped language can be shown") {
  const std::string directory = base::repoPath("content/locales");
  base::Array<std::string> complaints;
  const auto complain = [&](const std::string& what) {
    complaints.push(what);
  };
  const auto languages = words::findLanguages(directory, complain);
  for (const words::LanguageFile& language : languages) test::ok(!words::readTables(directory, language, complain).empty(), language.code);
  test::equal(complaints.join("; "), "");
  double folders = 0;
  for (const auto& name : base::readDir(directory)) folders += base::isDirectory(base::cat(directory, "/", name)) ? 1 : 0;
  test::equal(static_cast<double>(languages.size()), folders, "every folder is a language");
}

}  // namespace cl::client
