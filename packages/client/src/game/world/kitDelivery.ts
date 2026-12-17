const planOnly = new Set([
  "facade_a", "facade_b", "facade_c", "base_ring_30deg", "shop_mark",
  "cover_grass_1m", "cover_frame_1m", "cover_corner",
  "camp_dock", "camp_disc_rack", "camp_vendor_niche", "wrecker_barrier_2m", "wrecker_rubble_arc", "relay_plinth",
]);

/** Survey envelopes still locate decals and planting after their old meshes retire. */
export function hasKitModel(name: string): boolean {
  return !planOnly.has(name);
}

export const generatedStreetKit = new Set([
  "wall_2m", "wall_4m", "wall_end", "wall_corner_in", "wall_corner_out", "curb_2m", "trench_edge_2m",
  "frontage_rail_4m", "service_fence_2m",
  "roof_ac", "roof_tank", "roof_vent", "respawn_cradle", "shop_terminal", "camp_scrap_heap",
  "sign_bao", "sign_everrest", "sign_meridian", "sign_gloss", "sign_sirene", "sign_opaline",
  "sign_overvolt", "sign_kestrel", "sign_shop", "sign_blade_opaline", "sign_blade_bao",
  "sign_blade_sirene", "sign_credence",
  "base_shop_bay", "hero_bao_front", "hero_sirene_front", "hero_overvolt_kiosk",
  "hero_kestrel_holo", "hero_bao_annex",
  "hero_everrest_front", "hero_higgsfield_front", "hero_opaline_front", "hero_gloss_front", "hero_longwave_front",
  "skyline_tower_a", "skyline_tower_b", "street_bollard_lamp",
  "vending_glow", "street_bike", "neon_signboard", "street_lamp_neon",
  "street_holdfast_booth",
]);

/** Parts whose lit glass and neon are street light sources: they throw pools on the road and show in its mirror. */
export const selfLitKit = new Set([
  "base_shop_bay", "hero_bao_front", "hero_sirene_front", "hero_overvolt_kiosk", "hero_kestrel_holo", "hero_bao_annex",
  "hero_everrest_front", "hero_higgsfield_front", "hero_opaline_front", "hero_gloss_front", "hero_longwave_front",
  "skyline_tower_a", "skyline_tower_b", "street_bollard_lamp", "vending_glow", "street_bike", "neon_signboard",
  "street_lamp_neon", "street_holdfast_booth",
]);

/** Parts drawn with their glow map in its own colours: the light sources and the base's lit machines. */
export const glowKit = new Set([...selfLitKit, "respawn_cradle", "shop_terminal"]);

/**
 * Pieces that repeat many times along a street or its roofs (District places 1,495 kerbs, 996 wall pieces and 164
 * roof boxes). On the top model tier they are the generator's full mesh only near the camera's focus and the
 * reduced mesh beyond it.
 */
export const repeatingKit = new Set([
  "wall_2m", "wall_4m", "wall_end", "wall_corner_in", "wall_corner_out", "curb_2m", "trench_edge_2m",
  "frontage_rail_4m", "service_fence_2m", "street_bollard_lamp", "roof_ac", "roof_tank", "roof_vent",
]);

/** Wet castings of the street's edges: the shader reads their roughness map and darkens them as stone. */
export const castingKit = new Set([
  "wall_2m", "wall_4m", "wall_end", "wall_corner_in", "wall_corner_out", "curb_2m", "trench_edge_2m",
  "frontage_rail_4m", "service_fence_2m",
]);
