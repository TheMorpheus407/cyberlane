// The modes and maps a room can choose from, read once from content/ through the headless runner's loader.
import { readFileSync } from "node:fs";
import { join } from "node:path";
import type { MatchContent } from "@cyberlane/league";
import { CONTENT_DIR, loadContent } from "@cyberlane/league";
import type { ModeInfo } from "@cyberlane/protocol";
import type { ModeData } from "@cyberlane/sim";

export class ContentCatalog {
  private readonly modes = new Map<string, ModeData>();
  private readonly cache = new Map<string, MatchContent>();

  private readonly dir: string;

  constructor(dir: string = CONTENT_DIR) {
    this.dir = dir;
    const raw = JSON.parse(readFileSync(join(dir, "modes.json"), "utf8")) as Record<string, ModeData>;
    // A Map, so that ids coming from clients ("constructor", "__proto__") never reach Object.prototype.
    for (const id of Object.keys(raw)) this.modes.set(id, raw[id]);
  }

  modeInfos(): ModeInfo[] {
    return Array.from(this.modes, ([id, m]) => ({
      id,
      maps: m.maps.slice(),
      teamSize: m.teamSize,
      windowTicks: m.windowTicks,
      automation: m.automation,
    }));
  }

  mode(id: string): ModeData | undefined {
    return this.modes.get(id);
  }

  has(modeId: string, mapId: string): boolean {
    const m = this.modes.get(modeId);
    return m !== undefined && m.maps.includes(mapId);
  }

  /** Map, balance and mode for a match; loaded once per pair and shared (the match never changes content). */
  load(modeId: string, mapId: string): MatchContent {
    const key = `${modeId}/${mapId}`;
    let c = this.cache.get(key);
    if (!c) {
      c = loadContent(mapId, modeId, this.dir);
      this.cache.set(key, c);
    }
    return c;
  }
}
