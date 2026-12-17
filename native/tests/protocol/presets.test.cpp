// Build-order presets: the check both the server and the client run on untrusted libraries.
#include "protocol/presets.h"
#include "base/test.h"

namespace cl::protocol {

static base::Json preset(base::JsonObject over = {}) {
  const base::JsonObject value{{"id", "p1"}, {"name", "Carry"}, {"figure", nullptr}, {"steps", base::JsonArray{"stat:weapon:up", "add:needle"}}};
  value.assign(over);
  return value;
}

CL_TEST("presets: a well-formed library passes and comes back clean") {
  const auto lib = checkPresetLibrary(base::JsonObject{
      {"presets", base::JsonArray{preset(), preset({{"id", "p2"},
                                                    {"name", "  Lux burst "},
                                                    {"figure", "lux"},
                                                    {"steps", base::JsonArray{"prog:needle:root.do[0].onHit[1]:amount.weaponPower:up"}}})}},
      {"chosen", base::JsonObject{{"lux", "p2"}, {"sudo", "p1"}}},
      {"extra", 1}});
  test::deepEqual(
      lib, base::JsonObject{
               {"version", 1},
               {"presets",
                base::JsonArray{base::JsonObject{
                                    {"id", "p1"}, {"name", "Carry"}, {"figure", nullptr}, {"steps", base::JsonArray{"stat:weapon:up", "add:needle"}}},
                                base::JsonObject{{"id", "p2"},
                                                 {"name", "Lux burst"},
                                                 {"figure", "lux"},
                                                 {"steps", base::JsonArray{"prog:needle:root.do[0].onHit[1]:amount.weaponPower:up"}}}}},
               {"chosen", base::JsonObject{{"lux", "p2"}, {"sudo", "p1"}}}});
  test::deepEqual(checkPresetLibrary(base::JsonObject{{"presets", base::JsonArray{}}}),
                  base::JsonObject{{"version", 1}, {"presets", base::JsonArray{}}, {"chosen", base::JsonObject{}}});
}

CL_TEST("presets: the format number is carried; a library without one is format 1, a newer one is refused") {
  const auto current = checkPresetLibrary(base::JsonObject{
      {"version", PRESET_FORMAT}, {"presets", base::JsonArray{preset({{"steps", base::JsonArray{"add:needle:needle", "add:needle:needle-2"}}})}}});
  test::equal(current ? base::Json(current->version) : base::Json{}, PRESET_FORMAT);
  const auto legacy = checkPresetLibrary(base::JsonObject{{"presets", base::JsonArray{preset()}}});
  test::equal(legacy ? base::Json(legacy->version) : base::Json{}, 1);
  for (const auto& version : base::JsonArray{PRESET_FORMAT + 1, 0, 1.5, "2"}) {
    test::equal(checkPresetLibrary(base::JsonObject{{"version", version}, {"presets", base::JsonArray{}}}), base::none,
                base::cat("format ", base::str(version)));
  }
}

CL_TEST("presets: a choice that names no preset, or one made for another Operative, is dropped") {
  const auto lib = checkPresetLibrary(base::JsonObject{{"presets", base::JsonArray{preset({{"figure", "lux"}})}},
                                                       {"chosen", base::JsonObject{{"lux", "p1"}, {"sudo", "p1"}, {"hush", "gone"}}}});
  test::deepEqual(lib ? base::toJson(lib->chosen) : base::Json{}, base::JsonObject{{"lux", "p1"}});
}

CL_TEST("presets: out of shape or over a limit is refused as a whole") {
  const base::JsonArray bad{
      nullptr,
      base::JsonArray{},
      base::JsonObject{{"presets", "x"}},
      base::JsonObject{{"presets", base::JsonArray{preset(), preset()}}},
      base::JsonObject{{"presets", base::JsonArray{preset({{"id", "a b"}})}}},
      base::JsonObject{{"presets", base::JsonArray{preset({{"id", base::repeat("x", PRESET_LIMITS()->idLength + 1)}})}}},
      base::JsonObject{{"presets", base::JsonArray{preset({{"name", "   "}})}}},
      base::JsonObject{{"presets", base::JsonArray{preset({{"name", base::repeat("n", PRESET_LIMITS()->nameLength + 1)}})}}},
      base::JsonObject{{"presets", base::JsonArray{preset({{"figure", "nobody"}})}}},
      base::JsonObject{{"presets", base::JsonArray{preset({{"steps", base::JsonArray{"stat:weapon:up", 3}}})}}},
      base::JsonObject{{"presets", base::JsonArray{preset({{"steps", base::JsonArray{"<script>"}}})}}},
      base::JsonObject{{"presets", base::JsonArray{preset({{"steps", base::JsonArray{base::repeat("s", PRESET_LIMITS()->stepLength + 1)}}})}}},
      base::JsonObject{{"presets", base::JsonArray{preset({{"steps", base::JsonArray::filled(PRESET_LIMITS()->steps + 1, "stat:weapon:up")}})}}},
      base::JsonObject{{"presets",
                        [&] {
                          const base::JsonArray presets{};
                          for (double i = 0; i < PRESET_LIMITS()->presets + 1; i++) {
                            presets.push(preset({{"id", base::cat("p", i)}}));
                          }
                          return presets;
                        }()}},
      base::JsonObject{{"presets", base::JsonArray{preset()}}, {"chosen", base::JsonObject{{"nobody", "p1"}}}},
      base::JsonObject{{"presets", base::JsonArray{preset()}}, {"chosen", base::JsonArray{}}}};
  for (const auto& raw : bad) {
    test::equal(checkPresetLibrary(raw), base::none, base::slice(base::stringify(raw), 0, 80));
  }
}

}  // namespace cl::protocol
