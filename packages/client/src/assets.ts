// Where the client finds its images. Everything lives in art/ and is not copied into the client: the dev server reads
// it from there, and the build copies exactly the files listed here (with hashed names). Only URLs are made here;
// nothing is fetched until a match needs it (figures of the seats in play, the voice lines of those figures).
// Browser only (import.meta.glob is Vite's).
import { repeatingKit } from "./game/world/kitDelivery.ts";
import { tieredFiles, tierOfFile, type ModelTier } from "./game/world/modelTier.ts";

const figureGlbs = import.meta.glob(["../../../art/models/operatives/*/*.glb", "!**/animations/**"], { query: "?url", import: "default", eager: true }) as Record<string, string>;
const figureHeroMaps = import.meta.glob("../../../art/models/operatives/*/maps/*.{png,webp}", { query: "?url", import: "default", eager: true }) as Record<string, string>;
const sfxFiles = import.meta.glob("../../../art/audio/sfx/*/*.ogg", { query: "?url", import: "default", eager: true }) as Record<string, string>;
const musicFiles = import.meta.glob("../../../art/audio/music/*.ogg", { query: "?url", import: "default", eager: true }) as Record<string, string>;
const voiceFiles = import.meta.glob(
  ["../../../art/audio/voices/*/*.mp3", "!**/*_sample.mp3", "!**/round1/**", "!**/designs/**", "!**/dialogues/**", "!**/*_dry.mp3"],
  { query: "?url", import: "default", eager: true },
) as Record<string, string>;
const announcerFiles = import.meta.glob(
  ["../../../art/audio/announcer/*/*.mp3", "!../../../art/audio/announcer/*/*_sample.mp3"],
  { query: "?url", import: "default", eager: true },
) as Record<string, string>;

function baseName(path: string): string {
  const file = path.slice(path.lastIndexOf("/") + 1);
  return file.slice(0, file.lastIndexOf("."));
}

function dirName(path: string): string {
  const parts = path.split("/");
  return parts[parts.length - 2] ?? "";
}

/** Figure id -> URL of its match GLB (art/models/operatives/<id>/<id>.glb). */
export const FIGURE_URLS: Record<string, string> = {};
/** Figure id -> URL of its high-detail close-view GLB (art/models/operatives/<id>/<id>_close.glb), fetched lazily only when a close view opens. */
export const FIGURE_CLOSE_URLS: Record<string, string> = {};
for (const [path, url] of Object.entries(figureGlbs)) {
  const dir = dirName(path);
  const base = baseName(path);
  if (base === dir) FIGURE_URLS[dir] = url;
  else if (base === `${dir}_close`) FIGURE_CLOSE_URLS[dir] = url;
}

/** Figure id -> map name (stem) -> URL under art/models/operatives/<id>/maps/. */
export const FIGURE_HERO_MAPS: Record<string, Record<string, string>> = {};
for (const [path, url] of Object.entries(figureHeroMaps)) {
  const parts = path.split("/");
  const id = parts[parts.length - 3] ?? "";
  const map = baseName(path);
  if (!id) continue;
  (FIGURE_HERO_MAPS[id] ??= {})[map] = url;
}
/** Sound id (the file name, as in docs/audio/sound-list.md) -> URL. */
export const SFX_URLS: Record<string, string> = {};
for (const [path, url] of Object.entries(sfxFiles)) SFX_URLS[baseName(path)] = url;

/** Music id -> URL. */
export const MUSIC_URLS: Record<string, string> = {};
for (const [path, url] of Object.entries(musicFiles)) MUSIC_URLS[baseName(path)] = url;

/** Voice line id (file name without extension, e.g. `lux_match_start`) -> URL. */
export const VOICE_URLS: Record<string, string> = {};
for (const [path, url] of Object.entries(voiceFiles)) VOICE_URLS[baseName(path)] = url;

/** Announcer line id (`<candidate>/<event>`, e.g. `anchor/gate_down_enemy`) -> URL. */
export const ANNOUNCER_URLS: Record<string, string> = {};
for (const [path, url] of Object.entries(announcerFiles)) ANNOUNCER_URLS[`${dirName(path)}/${baseName(path)}`] = url;

// The initial bundle contains only URLs. The server negotiates compressed GLBs as the match streams them.
const kitGlbs = import.meta.glob([
  "../../../art/world/kit/*.glb",
  "!../../../art/world/kit/pickup_*.glb",
  "../../../art/models/field/pickups/*.glb",
  "!../../../art/world/kit/{facade_*,cover_*,shop_mark,base_ring_30deg}.glb",
  "!../../../art/world/kit/{camp_dock,camp_disc_rack,camp_vendor_niche,camp_scrap_heap,wrecker_barrier_2m,wrecker_rubble_arc,relay_plinth}.glb",
  "!../../../art/world/kit/{wall_*,roof_ac,roof_tank,roof_vent,curb_2m,trench_edge_2m,sign_*,respawn_cradle,shop_terminal}.glb",
  "../../../art/world/gen/streetkit/*.glb",
], { query: "?gz", import: "default", eager: true }) as Record<string, string>;
const structureGlbs = import.meta.glob("../../../art/world/gen/holdfast/{node,gate,core}.glb", { query: "?gz", import: "default", eager: true }) as Record<string, string>;
const unitGlbs = import.meta.glob("../../../art/models/field/units/*.glb", { query: "?gz", import: "default", eager: true }) as Record<string, string>;

/** Every kit file of the build by its stem; a generated part has one file per model tier (world/modelTier.ts). */
const KIT_FILES: Record<string, string> = {};
for (const [path, url] of Object.entries(kitGlbs)) KIT_FILES[baseName(path)] = url;
/** Animated structure with its restored material finish. */
export const STRUCTURE_URLS: Record<string, string> = {};
for (const [path, url] of Object.entries(structureGlbs)) STRUCTURE_URLS[baseName(path)] = url;
/** Unit model (art/models/<name>/<name>.glb) -> URL. */
export const UNIT_URLS: Record<string, string> = {};
for (const [path, url] of Object.entries(unitGlbs)) UNIT_URLS[baseName(path)] = url;

/** The picker's portrait of a figure, cut from its texture atlas by scripts/portraits.ts. */
export function portraitUrl(id: string): string {
  return `${import.meta.env.BASE_URL}portraits/${id}.png`;
}

/**
 * On the top tier a part is the generator's full mesh; reduced files of it draw where the full one cannot be told
 * from them (world/kitVisibility.ts): `low` in the shadow pass and the road's mirror, and for the pieces that
 * repeat along a street `high` in the picture beyond the near field. Empty for the other tiers.
 */
export function kitReducedUrls(tier: ModelTier): Record<string, { far?: string; passes?: string }> {
  const reduced: Record<string, { far?: string; passes?: string }> = {};
  if (tier !== "ultra") return reduced;
  for (const stem of Object.keys(KIT_FILES)) {
    const { part, tier: own } = tierOfFile(stem);
    if (own !== "ultra") continue;
    reduced[part] = { far: repeatingKit.has(part) ? KIT_FILES[`${part}-high`] : undefined, passes: KIT_FILES[`${part}-low`] };
  }
  return reduced;
}

/**
 * Test hook: `?missing=<id>,<sound>` makes the client ask for files that do not exist instead (the smoke run checks
 * that a match starts with a figure or a sound missing).
 */
const missing = new Set((new URLSearchParams(location.search).get("missing") ?? "").split(",").filter((s) => s.length > 0));
function withMissing(table: Record<string, string>): Record<string, string> {
  for (const k of Object.keys(table)) if (missing.has(k)) table[k] = `${import.meta.env.BASE_URL}missing/${k}.bin`;
  return table;
}
for (const table of [FIGURE_URLS, FIGURE_CLOSE_URLS, SFX_URLS, MUSIC_URLS, VOICE_URLS, ANNOUNCER_URLS, STRUCTURE_URLS, UNIT_URLS]) withMissing(table);

/** The plan and the opening library share the same part names as the streamed GLBs: one URL per part, in the tier asked for. */
export function kitUrls(tier: ModelTier): Record<string, string> {
  return withMissing(tieredFiles(KIT_FILES, tier));
}
