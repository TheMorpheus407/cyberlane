// The language among the settings, through the seam's door as the engine uses it: the row, the player's choice, and that
// it is there again at the next start. The languages are the test's own.
#include <filesystem>
#include <string>

#include "base/base.h"
#include "base/host.h"
#include "base/test.h"
#include "client/view/client.h"
#include "tests/client/seamTapeFile.h"

namespace cl::client {

namespace {

namespace fs = std::filesystem;

/** A directory of the test's own with content/ and user/; it goes with the test. */
class Place {
 public:
  Place() {
    // The clock the last client left behind gives the same name in every run; two at a time need the machine's.
    base::setClock({});
    path_ = fs::temp_directory_path() / base::cat("cl-language-", base::floor(base::nowMs() * 1000));
    fs::create_directories(path_ / "user");
    language("eo", R"({"format": 1, "name": "Esperanto", "complete": true})", R"({"Language": "Lingvo", "System": "Sistemo"})");
    language("nv", R"({"format": 1, "name": "Diné"})", "{}");
  }
  Place(const Place&) = delete;
  Place& operator=(const Place&) = delete;
  ~Place() {
    std::error_code ignored;
    fs::remove_all(path_, ignored);
  }
  /** A client as the game starts it, without a server. */
  std::unique_ptr<view::Client> start(const std::string& forced = "", const std::string& system = "") {
    words = view::Words::create({.contentDir = (path_ / "content").string(), .forced = forced, .system = system});
    view::ClientConfig config;
    config.contentDir = base::repoPath("content");
    config.userDir = user();
    config.words = words;
    return view::Client::create(config);
  }
  std::string user() const { return (path_ / "user").string(); }

  std::shared_ptr<view::Words> words;

 private:
  void language(const std::string& code, const std::string& file, const std::string& texts) const {
    const fs::path folder = path_ / "content/locales" / code;
    fs::create_directories(folder);
    base::writeTextFile((folder / "language.json").string(), file);
    base::writeTextFile((folder / "session.json").string(), texts);
  }
  fs::path path_;
};

const view::Setting* row(const view::Frame& frame) {
  for (const view::Setting& setting : frame.settings.settings) {
    if (setting.id == "language") return &setting;
  }
  return nullptr;
}

/** "id=label" of every choice, the chosen one with a star. */
std::string shown(const view::Setting& setting) {
  std::string out;
  for (const view::Choice& choice : setting.choices)
    out += base::cat(out.empty() ? "" : " ", choice.id, "=", choice.label, choice.selected ? "*" : "");
  return out;
}

void choose(view::Client& client, const std::string& code) {
  client.send(view::SettingSet{.id = "language", .choice = code});
}

}  // namespace

CL_TEST("language row: the system, English and every language there is, by its own name") {
  Place place;
  const auto client = place.start();
  const view::Setting* setting = row(client->advance(0.1));
  test::ok(setting != nullptr);
  test::ok(setting->kind == view::SettingKind::Choice);
  test::equal(setting->label, "Language");
  test::equal(shown(*setting), "system=System* en=English eo=Esperanto nv=Diné");
  test::equal(setting->choices[2].tip, "", "a finished one needs no word");
  test::ok(!setting->choices[3].tip.empty(), "one that is not says so");
}

CL_TEST("language row: the choice changes the words at once and holds at the next start") {
  Place place;
  {
    const auto client = place.start();
    client->advance(0.1);
    choose(*client, "eo");
    test::equal(place.words->active(), "eo");
    const view::Setting* setting = row(client->advance(0.1));
    test::equal(setting->label, "Lingvo");
    test::equal(shown(*setting), "system=Sistemo en=English eo=Esperanto* nv=Diné");
    choose(*client, "tlh");
    test::equal(place.words->active(), "eo", "a code that is not in the list changes nothing");
  }
  {
    const auto client = place.start();
    test::equal(place.words->active(), "eo");
    choose(*client, "system");
  }
  const auto client = place.start("", "eo_XX");
  test::equal(place.words->chosen(), "");
  test::equal(place.words->active(), "eo", "the system's own");
}

CL_TEST("language row: a stored code nobody knows, and a language asked for on the command line") {
  Place place;
  base::writeTextFile(place.user() + "/client.json", R"({"cyberlane.language.v1": "../../etc"})");
  {
    const auto client = place.start();
    test::equal(place.words->active(), "en");
    test::equal(shown(*row(client->advance(0.1))), "system=System* en=English eo=Esperanto nv=Diné");
    choose(*client, "eo");
  }
  const auto client = place.start("en");
  test::equal(place.words->active(), "en", "the command line holds against the choice of an earlier run");
}

CL_TEST("language row: a recorded match has the words and the row outside the match alone") {
  Place place;
  place.words = view::Words::create({.contentDir = "", .forced = "", .system = ""});
  view::ClientConfig config;
  config.contentDir = base::repoPath("content");
  config.replayFile = tapeFile("skirmish.tape.jsonl");
  config.words = place.words;
  const std::unique_ptr<view::Client> client = view::Client::create(config);
  double home = 0;
  double match = 0;
  for (double i = 0; i < 1200 && match < 3; i++) {
    const view::Frame& frame = client->advance(1.0 / 60);
    if (frame.screen == view::Screen::Home) {
      home++;
      test::ok(row(frame) != nullptr);
    }
    if (frame.screen == view::Screen::Match) {
      match++;
      test::ok(row(frame) == nullptr, "not during a match");
    }
  }
  test::ok(home > 0 && match > 0);
}

}  // namespace cl::client
