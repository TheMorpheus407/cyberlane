#include "client/world/kitDelivery.h"

namespace cl::client {

static base::Set<std::string> planOnly();

static base::Set<std::string> planOnly() {
  static thread_local const base::Set<std::string> value = base::Set<std::string>::from(base::Array<std::string>{
      "facade_a",
      "facade_b",
      "facade_c",
      "base_ring_30deg",
      "shop_mark",
      "cover_grass_1m",
      "cover_frame_1m",
      "cover_corner",
      "camp_dock",
      "camp_disc_rack",
      "camp_vendor_niche",
      "wrecker_barrier_2m",
      "wrecker_rubble_arc",
      "relay_plinth",
  });
  return value;
}

/** Survey envelopes still locate decals and planting after their old meshes retire. */
bool hasKitModel(std::string name) {
  return !planOnly().has(name);
}

base::Set<std::string> generatedStreetKit() {
  static thread_local const base::Set<std::string> value = base::Set<std::string>::from(base::Array<std::string>{
      "wall_2m",
      "wall_4m",
      "wall_end",
      "wall_corner_in",
      "wall_corner_out",
      "curb_2m",
      "trench_edge_2m",
      "frontage_rail_4m",
      "service_fence_2m",
      "roof_ac",
      "roof_tank",
      "roof_vent",
      "respawn_cradle",
      "shop_terminal",
      "camp_scrap_heap",
      "sign_bao",
      "sign_everrest",
      "sign_meridian",
      "sign_gloss",
      "sign_sirene",
      "sign_opaline",
      "sign_overvolt",
      "sign_kestrel",
      "sign_shop",
      "sign_blade_opaline",
      "sign_blade_bao",
      "sign_blade_sirene",
      "sign_credence",
      "base_shop_bay",
      "hero_bao_front",
      "hero_sirene_front",
      "hero_overvolt_kiosk",
      "hero_kestrel_holo",
      "hero_bao_annex",
      "hero_everrest_front",
      "hero_higgsfield_front",
      "hero_opaline_front",
      "hero_gloss_front",
      "hero_longwave_front",
      "skyline_tower_a",
      "skyline_tower_b",
      "street_bollard_lamp",
      "vending_glow",
      "street_bike",
      "neon_signboard",
      "street_lamp_neon",
      "street_holdfast_booth",
  });
  return value;
}

base::Set<std::string> selfLitKit() {
  static thread_local const base::Set<std::string> value = base::Set<std::string>::from(base::Array<std::string>{
      "base_shop_bay",       "hero_bao_front",      "hero_sirene_front",     "hero_overvolt_kiosk",   "hero_kestrel_holo",
      "hero_bao_annex",      "hero_everrest_front", "hero_higgsfield_front", "hero_opaline_front",    "hero_gloss_front",
      "hero_longwave_front", "skyline_tower_a",     "skyline_tower_b",       "street_bollard_lamp",   "vending_glow",
      "street_bike",         "neon_signboard",      "street_lamp_neon",      "street_holdfast_booth",
  });
  return value;
}

base::Set<std::string> glowKit() {
  static thread_local const base::Set<std::string> value =
      base::Set<std::string>::from(selfLitKit().values().toArray().concat(base::Array<std::string>{"respawn_cradle", "shop_terminal"}));
  return value;
}

base::Set<std::string> repeatingKit() {
  static thread_local const base::Set<std::string> value = base::Set<std::string>::from(base::Array<std::string>{
      "wall_2m",
      "wall_4m",
      "wall_end",
      "wall_corner_in",
      "wall_corner_out",
      "curb_2m",
      "trench_edge_2m",
      "frontage_rail_4m",
      "service_fence_2m",
      "street_bollard_lamp",
      "roof_ac",
      "roof_tank",
      "roof_vent",
  });
  return value;
}

base::Set<std::string> castingKit() {
  static thread_local const base::Set<std::string> value = base::Set<std::string>::from(base::Array<std::string>{
      "wall_2m",
      "wall_4m",
      "wall_end",
      "wall_corner_in",
      "wall_corner_out",
      "curb_2m",
      "trench_edge_2m",
      "frontage_rail_4m",
      "service_fence_2m",
  });
  return value;
}

}  // namespace cl::client
