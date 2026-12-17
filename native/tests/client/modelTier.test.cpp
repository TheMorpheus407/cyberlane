#include "client/world/modelTier.h"
#include "base/test.h"
#include "client/world/propFiles.h"
#include "script/sha256.cpp"  // NOLINT(bugprone-suspicious-include): the client test links without the script module.

namespace cl::client {

static const auto createHash = script::sha256Hex;

static const std::string gen = base::repoPath(base::cat("packages/client/test/", "../../../art/world/gen/"));

CL_TEST("the top setting draws the generator's delivery, the others their own tier") {
  test::equal(modelTier(WorldQuality::high), ModelTier::ultra);
  test::equal(modelTier(WorldQuality::medium), ModelTier::medium);
  test::equal(modelTier(WorldQuality::low), ModelTier::low);
}

CL_TEST("a file name carries its tier at the end, also when the part's name has hyphens") {
  test::deepEqual(tierOfFile("street_bike-ultra"), base::make<TierOfFileResult>({.part = "street_bike", .tier = ModelTier::ultra}));
  test::deepEqual(tierOfFile("planter-rain-low"), base::make<TierOfFileResult>({.part = "planter-rain", .tier = ModelTier::low}));
  test::deepEqual(tierOfFile("wall_4m"), base::make<TierOfFileResult>({.part = "wall_4m", .tier = base::none}));
}

CL_TEST("a missing tier falls to the next lower one, and only without one to a higher") {
  const auto has = [&](base::Array<ModelTier> tiers) {
    return base::Set<ModelTier>::from(tiers);
  };
  test::equal(nearestTier(has({ModelTier::low, ModelTier::high, ModelTier::ultra}), ModelTier::medium), ModelTier::low);
  test::equal(nearestTier(has({ModelTier::high, ModelTier::ultra}), ModelTier::low), ModelTier::high);
  test::equal(nearestTier(has({ModelTier::low, ModelTier::medium, ModelTier::high}), ModelTier::ultra), ModelTier::high);
  test::equal(nearestTier(has({}), ModelTier::ultra), base::none);
}

CL_TEST("one file per part: its tier where it has tiers, the untiered file otherwise") {
  const base::Record<std::string> files{{"wall_4m", "a"}, {"lamp-ultra", "b"}, {"lamp-low", "c"}, {"lamp", "old"}, {"bench-high", "d"}};
  test::deepEqual(tieredFiles(files, ModelTier::ultra), base::Record<std::string>{{"wall_4m", "a"}, {"lamp", "b"}, {"bench", "d"}});
  test::deepEqual(tieredFiles(files, ModelTier::medium), base::Record<std::string>{{"wall_4m", "a"}, {"lamp", "c"}, {"bench", "d"}});
}

CL_TEST("a prop streams from its coarsest file up to the tier of the setting") {
  test::deepEqual(propFiles("bench", WorldQuality::low), base::Array<std::string>{"bench-low.glb"});
  test::deepEqual(propFiles("bench", WorldQuality::high),
                  base::Array<std::string>{"bench-low.glb", "bench-medium.glb", "bench-high.glb", "bench-ultra.glb"});
}

namespace {

struct Size {
  double bytes;
  double triangles;
  double basePixels;
};
CL_FIELDS(Size, bytes, triangles, basePixels);

}  // namespace

CL_TESTS() {
  for (const auto& directory : base::Array<std::string>{"streetkit", "furniture", "fixtures"}) {
    test::add(directory + ": every delivered object has all four tiers, with the sizes its table names", [=] {
      const auto table = base::castJson<base::Record<base::Record<base::Ref<Size>>>>(base::readJsonFile(gen + directory + "/tiers.json"));
      const auto records =
          base::split(base::trim(base::readTextFile(gen + directory + "/provenance-tiers.jsonl")), "\n").map([&](const std::string& line) {
            return base::Json::parse(line);
          });
      const auto tiered = base::Set<std::string>::from(base::readDir(gen + directory)
                                                           .filter([&](const std::string& f) { return base::endsWith(f, ".glb"); })
                                                           .map([&](const std::string& f) { return tierOfFile(base::slice(f, 0, -4)); })
                                                           .filter([&](base::Ref<TierOfFileResult> f) { return f->tier.has(); })
                                                           .map([&](base::Ref<TierOfFileResult> f) { return f->part; }));
      test::deepEqual(tiered.values().toArray().sort(), table.keys().sort());
      for (const auto& [part, tiers] : table.entries()) {
        test::deepEqual(tiers.keys().sort(), MODEL_TIERS().map([&](ModelTier tier) { return base::str(tier); }).sort(), part);
        // No tier is heavier than the one above it (a shrub whose leaves cannot be collapsed keeps its mesh), and ultra
        // is the full delivery.
        test::ok(tiers["ultra"]->triangles > 150000, part + " ultra is the full mesh");
        test::ok(tiers["ultra"]->basePixels >= 2048, part + " ultra keeps the delivered maps");
        for (double i = 1; i < MODEL_TIERS().length(); i++) {
          test::ok(tiers[base::str(MODEL_TIERS()[i - 1])]->triangles <= tiers[base::str(MODEL_TIERS()[i])]->triangles,
                   base::cat(part, " ", base::str(MODEL_TIERS()[i])));
        }
        for (const auto& tier : MODEL_TIERS()) {
          const auto file = base::cat(gen, directory, "/", part, "-", base::str(tier), ".glb");
          test::ok(base::fileExists(file), base::cat(part, " ", base::str(tier)));
          const auto raw = base::readTextFile(file);
          const base::Uint8Array bytes(static_cast<double>(raw.size()));
          double i = 0;
          for (const char byte : raw) bytes.set(i++, byte);
          test::equal(bytes.length(), tiers[base::str(tier)]->bytes, base::cat(part, " ", base::str(tier)));
          const auto record = records.find(
              [&](base::Json r) { return r["file"] == base::cat("art/world/gen/", directory, "/", part, "-", base::str(tier), ".glb"); });
          test::equal(record.has() ? (*record)["sha256"] : base::Json{}, createHash(bytes), base::cat(part, " ", base::str(tier), " record"));
        }
      }
    });
  }
}

}  // namespace cl::client
