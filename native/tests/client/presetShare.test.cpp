// Build orders as files and text: what is written, what is read back, and what is refused with which words.
#include "base/test.h"
#include "client/presets/entries.h"
#include "client/presets/library.h"
#include "client/presets/share.h"
#include "protocol/presets.h"
#include "sim/pricing/preview.h"
#include "tests/sim/helpers.h"

namespace cl::client {

static std::string text(base::Record<base::Json> over);
static std::string refusal(std::string raw);

static base::Ref<sim::MatchContext> ctx() {
  static thread_local const auto value = sim::scene()->ctx;
  return value;
}

static base::Ref<sim::Preview> preview() {
  static thread_local const auto value = sim::createPreview(ctx()->balance, ctx()->pricingData, ctx()->windowTicks, ctx()->teamSize);
  return value;
}

static base::Ref<SharedOrder> CARRY() {
  static thread_local const auto value =
      base::make<SharedOrder>({.name = "Smoke carry", .figure = "sudo", .steps = {"stat:weapon:up", "add:needle", "stat:fireRate:up"}});
  return value;
}

static std::string text(base::Record<base::Json> over) {
  const base::JsonObject sharedFile{
      {"format", SHARE_FORMAT}, {"version", SHARE_VERSION}, {"name", "X"}, {"figure", nullptr}, {"entries", base::JsonArray{"stat:weapon:up"}}};
  sharedFile.assign(over);
  return base::stringify(sharedFile);
}

static std::string refusal(std::string raw) {
  const auto r = importShared(stepFinderOf(preview()), raw);
  test::equal(CL_GET(r, ok), false, "refused");
  return CL_GET(r, ok) ? "" : r.as<ReadResultFalse>()->message;
}

CL_TEST("share: a build order is written as small readable JSON and read back as it was") {
  const std::string written = writeShared(base::make<WriteSharedPreset>({.name = CARRY()->name, .figure = CARRY()->figure, .steps = CARRY()->steps}));
  test::deepEqual(base::Json::parse(written), base::JsonObject{{"format", "cyberlane-build-order"},
                                                               {"version", 2},
                                                               {"name", "Smoke carry"},
                                                               {"figure", "sudo"},
                                                               {"entries", base::toJson(CARRY()->steps)}});
  test::ok(base::includes(written, "\n  \"entries\": [\n"), "one entry per line");
  test::deepEqual(importShared(stepFinderOf(preview()), written), base::make<ReadResultTrue>({.ok = true, .order = CARRY(), .notes = {}}));
  test::deepEqual(importShared(stepFinderOf(preview()), base::cat("\uFEFF", written)),
                  base::make<ReadResultTrue>({.ok = true, .order = CARRY(), .notes = {}}), "a byte order mark does not matter");
  test::equal(sharedFileName("Smoke carry"), "smoke-carry.build-order.json");
  test::equal(sharedFileName("  ¿¡ "), "build-order.build-order.json");
}

CL_TEST("share: what is no build-order file is refused, and the message says why") {
  test::match(refusal("hello"), "not a build-order file: the text is not JSON");
  test::match(refusal("[1,2]"), "not a build-order file");
  test::match(refusal(base::stringify(base::JsonObject{{"entries", base::JsonArray{"stat:weapon:up"}}})), "lacks the mark \"cyberlane-build-order\"");
  test::match(refusal(text({{"version", "1"}})), "names no version");
  test::match(refusal(text({{"version", 3}})), R"(newer version of the game \(format 3; this game reads up to 2\))");
  test::match(refusal(text({{"entries", "stat:weapon:up"}})), "no list of entries");
  test::match(refusal(text({{"entries", base::JsonArray::filled(protocol::PRESET_LIMITS()->steps + 1, "stat:weapon:up")}})),
              "has 301 entries; a build order holds at most 300");
  test::match(refusal(text({{"entries", base::JsonArray{"stat:weapon:up", "<img src=x onerror=alert(1)>"}}})),
              "Entry 2 of this build order is not a shop step");
  test::match(refusal(text({{"entries", base::JsonArray{"stat:weapon:up", 7}}})), "Entry 2");
  test::match(refusal(base::repeat("x", SHARE_MAX_CHARS + 1)), "too large");
  test::match(refusal(text({{"entries", base::JsonArray{"stat:nothing:up", "add:ghost"}}})),
              R"(None of the 2 entries .* \(the first: stat:nothing:up\))");
}

CL_TEST("share: entries this game's shop does not know are left out, counted and named; the rest is imported") {
  const auto read =
      importShared(stepFinderOf(preview()), text({{"name", "Mixed"},
                                                  {"entries", base::JsonArray{"stat:weapon:up", "stat:nothing:up", "add:needle", "add:ghost",
                                                                              "prog:ghost:proc:up", "a:b", "c:d", "e:f", "stat:weapon:up"}}}));
  test::ok(CL_GET(read, ok));
  test::deepEqual(read.as<ReadResultTrue>()->order->steps, base::Array<std::string>{"stat:weapon:up", "add:needle", "stat:weapon:up"});
  test::deepEqual(read.as<ReadResultTrue>()->notes,
                  base::Array<std::string>{
                      "6 entries are not in this game's shop and were left out: stat:nothing:up, add:ghost, prog:ghost:proc:up, a:b and 2 more."});
  const auto one = importShared(stepFinderOf(preview()), text({{"entries", base::JsonArray{"stat:weapon:up", "stat:nothing:up"}}}));
  test::ok(CL_GET(one, ok));
  test::deepEqual(one.as<ReadResultTrue>()->notes, base::Array<std::string>{"1 entry is not in this game's shop and was left out: stat:nothing:up."});
}

CL_TEST("share: a missing name and an unknown Operative are mended with a note") {
  const auto read = readShared(text({{"name", "  \a "}, {"figure", "nobody"}}));
  test::ok(CL_GET(read, ok));
  test::equal(read.as<ReadResultTrue>()->order->name, "Imported build order");
  test::equal(read.as<ReadResultTrue>()->order->figure, base::none);
  test::equal(read.as<ReadResultTrue>()->notes.length(), 2);
  const auto long_ = readShared(text({{"name", base::repeat("n", protocol::PRESET_LIMITS()->nameLength + 1)}}));
  test::ok(CL_GET(long_, ok) && long_.as<ReadResultTrue>()->order->name == "Imported build order");
}

CL_TEST("share: an imported build order is a new copy with an id and a name of its own") {
  const auto empty = base::make<protocol::PresetLibrary>({.version = protocol::PRESET_FORMAT, .presets = {}, .chosen = {}});
  const auto first = adoptPreset(empty, base::make<AdoptPresetOrder>({.name = CARRY()->name, .figure = CARRY()->figure, .steps = CARRY()->steps}), 5);
  const auto lib = savePreset(empty, first);
  const auto again = adoptPreset(lib, base::make<AdoptPresetOrder>({.name = CARRY()->name, .figure = CARRY()->figure, .steps = CARRY()->steps}), 5);
  test::notEqual(again->id, first->id);
  test::equal(again->name, "Smoke carry 2");
  const auto both = savePreset(lib, again);
  test::equal(both->presets.length(), 2, "nothing was replaced");
  test::deepEqual(protocol::checkPresetLibrary(base::deepClone(base::toJson(both))), both, "the library with the import is one the server accepts");
  const auto round = importShared(stepFinderOf(preview()),
                                  writeShared(base::make<WriteSharedPreset>(
                                      {.name = both->presets[1]->name, .figure = both->presets[1]->figure, .steps = both->presets[1]->steps})));
  test::ok(CL_GET(round, ok));
  test::deepEqual(round.as<ReadResultTrue>()->order->steps, CARRY()->steps);
}

CL_TEST("share: a file of format 1 (the build of 2026-11-23) is migrated; a repeated Program purchase waits, an unknown one is left out") {
  const auto read = importShared(stepFinderOf(preview()),
                                 text({{"version", 1}, {"entries", base::JsonArray{"add:needle", "stat:weapon:up", "add:needle", "add:ghost"}}}));
  test::ok(CL_GET(read, ok));
  test::deepEqual(read.as<ReadResultTrue>()->order->steps, base::Array<std::string>{"add:needle:needle", "stat:weapon:up", "add:needle"},
                  "the repeat stays, marked, for the player's word");
  test::match(read.as<ReadResultTrue>()->notes.join(" "), "older game: 1 repeated Program purchase waits for your word");
  test::match(read.as<ReadResultTrue>()->notes.join(" "), R"(1 entry is not in this game's shop and was left out: add:ghost:ghost\.)");
}

}  // namespace cl::client
