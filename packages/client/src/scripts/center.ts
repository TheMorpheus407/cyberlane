// Scripts on this page: the library of packages, what the room is told about the chosen one, and the script of
// the running match. main.ts owns one ScriptCenter; the lobby's script section and the match view both use it.
//
// The script host, its worker and the examples are loaded on demand (hostApi.ts): when the player opens the
// script section, or at page load if a package was chosen in an earlier visit.
import type { AutomationLevelName, MatchStart, RoomInfo, ScriptClaim } from "@cyberlane/protocol";
import { automationOfMode } from "@cyberlane/protocol";
import type { LockedSelection } from "./library.ts";
import { ScriptLibrary, STORAGE_KEY } from "./library.ts";
import { levelRefusal } from "./levels.ts";
import { ScriptKeys } from "./scriptKeys.ts";
import { MatchScripts } from "./session.ts";

export type HostApi = typeof import("./hostApi.ts");

/** The part of the connection the centre needs. */
export interface ScriptNet {
  send(msg: { t: "script"; script: ScriptClaim | null }): void;
}

export class ScriptCenter {
  library: ScriptLibrary | null = null;
  /** Why loading the script host failed, if it did. */
  loadError: string | null = null;
  private api: Promise<HostApi> | null = null;
  private readonly net: ScriptNet;
  private readonly listeners = new Set<() => void>();
  private room: RoomInfo | null = null;
  private connected = false;
  /** What the server was last told on this connection (JSON), so that nothing is sent twice. */
  private told: string | null = null;
  private match: MatchScripts | null = null;

  constructor(net: ScriptNet) {
    this.net = net;
    // A package chosen in an earlier visit: the host is needed right away (the room is told, a match may start).
    if (this.hasStoredChoice()) void this.load().catch(() => undefined);
  }

  private hasStoredChoice(): boolean {
    try {
      const raw = localStorage.getItem(STORAGE_KEY);
      return raw !== null && typeof (JSON.parse(raw) as { selected?: unknown }).selected === "string";
    } catch {
      return false;
    }
  }

  onChange(fn: () => void): () => void {
    this.listeners.add(fn);
    return () => this.listeners.delete(fn);
  }

  private changed(): void {
    for (const fn of this.listeners) fn();
  }

  /** True once the script host is being loaded or is there. */
  get requested(): boolean {
    return this.api !== null;
  }

  /** Loads the script host and builds the library; safe to call again. */
  load(): Promise<HostApi> {
    if (!this.api) {
      this.api = import("./hostApi.ts").then(
        (api) => {
          const store = { getItem: (k: string) => localStorage.getItem(k), setItem: (k: string, v: string) => localStorage.setItem(k, v) };
          const library = new ScriptLibrary(store, { checkPackage: api.checkPackage, lock: api.lock }, api.EXAMPLES);
          library.onChange(() => {
            this.syncClaim();
            this.changed();
          });
          this.library = library;
          this.loadError = null;
          this.syncClaim();
          this.changed();
          return api;
        },
        (err: unknown) => {
          this.api = null;
          this.loadError = `The script host could not be loaded: ${err instanceof Error ? err.message : String(err)}`;
          this.changed();
          throw err;
        },
      );
    }
    return this.api;
  }

  /** The level that counts for the chosen package right now: the room's, or null outside a room. */
  get roomLevel(): AutomationLevelName | null {
    return this.room ? this.room.automation : null;
  }

  /** Why the chosen package will not run in the current room, or null. */
  refusal(): string | null {
    const pkg = this.library?.selected;
    const level = this.roomLevel;
    if (!pkg || !this.library || level === null) return null;
    const report = this.library.report(pkg);
    if (!report.level || report.hash === null) return `"${pkg.manifest.name}" cannot be loaded: ${report.problems.join("; ") || "its manifest names no level"}`;
    return levelRefusal(pkg.manifest.name, report.level, level);
  }

  /** The connection was (re)opened and greeted: the server knows nothing about this page's choice. */
  welcomed(): void {
    this.connected = true;
    this.told = null;
    this.syncClaim();
  }

  disconnected(): void {
    this.connected = false;
    this.told = null;
  }

  /** The room changed (entered, left, the host set another level, the match started or ended). */
  roomChanged(room: RoomInfo | null): void {
    const before = this.room;
    this.room = room;
    this.syncClaim();
    if (before?.automation !== room?.automation || before?.code !== room?.code || before?.state !== room?.state) this.changed();
  }

  /**
   * Tells the server which package this client will run: the chosen one if it can be locked and fits the room's
   * level, otherwise none. A statement, not a proof; the room labels it so.
   */
  private syncClaim(): void {
    if (!this.connected || !this.library) return;
    // While a match runs the claim is fixed (the server refuses changes anyway).
    if (this.room?.state === "running" || this.library.locked) return;
    let claim = this.library.claim();
    if (claim && this.room && levelRefusal(claim.name, claim.level, this.room.automation)) claim = null;
    const text = JSON.stringify(claim);
    if (text === this.told || (this.told === null && claim === null)) return;
    this.told = text;
    this.net.send({ t: "script", script: claim });
  }

  /**
   * A match starts: the chosen package is locked (copied, hashed, the library closed), checked against the level
   * of the match and started in its worker. Returns at once; the script joins when its host is loaded.
   */
  beginMatch(match: MatchStart): MatchScripts {
    this.match?.dispose();
    const roomLevel = match.automation ?? automationOfMode(match.mode.automation);
    // Lock now, in the same turn as the start message: nothing typed afterwards can reach this match.
    let locked: { selection: LockedSelection | null; problem: string | null } | null = this.library ? this.library.lockForMatch() : null;
    const ready = (async () => {
      if (!locked) {
        if (!this.requested) return { api: null, selection: null, problem: null };
        // A choice from an earlier visit whose host is still loading: lock as soon as the library is there.
        const api = await this.load();
        locked = (this.library as ScriptLibrary).lockForMatch();
        return { api, ...locked };
      }
      return { api: locked.selection ? await this.load() : null, ...locked };
    })().catch((err: unknown) => ({ api: null, selection: null, problem: this.loadError ?? String(err) }));
    const scripts = new MatchScripts(match, roomLevel, ready);
    this.match = scripts;
    this.changed();
    return scripts;
  }

  /** The match is over or was left: its script ends and the library opens again. */
  endMatch(): void {
    this.match?.dispose();
    this.match = null;
    this.library?.unlock();
    this.changed();
  }

  /** The script side of the running match, or null. */
  get current(): MatchScripts | null {
    return this.match;
  }

  /** The key actions of the chosen package, for the key list of the settings; null without a choice. */
  chosenKeys(): ScriptKeys | null {
    const chosen = this.library?.selected;
    return chosen ? new ScriptKeys(chosen.manifest.name, chosen.manifest.keys, localStorage) : null;
  }
}
