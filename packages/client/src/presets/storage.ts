// Where the preset library lives: in this browser always (guests have nothing else, and a match reads it from
// here), and with the account when one is signed in. The account's copy is the one that counts; presets made
// as a guest in this browser are added to it at the first sign-in. A library of an older format is migrated where
// it is read (library.ts) and written back in the current format.
import type { PresetLibrary } from "@cyberlane/protocol";
import { checkPresetLibrary, emptyPresetLibrary } from "@cyberlane/protocol";
import { mergeLibraries, migrateLibrary } from "./library.ts";

const KEY = "cyberlane.presets.v1";
const PATH = "/api/account/presets";

/** The library of this browser, migrated (and written back) if it was stored by an older build. */
export function loadLocalLibrary(): PresetLibrary {
  let stored: PresetLibrary | null;
  try {
    const raw = localStorage.getItem(KEY);
    stored = raw ? checkPresetLibrary(JSON.parse(raw)) : null;
  } catch {
    stored = null;
  }
  if (!stored) return emptyPresetLibrary();
  const m = migrateLibrary(stored);
  if (m.migrated) saveLocal(m.library);
  return m.library;
}

function saveLocal(library: PresetLibrary): void {
  try {
    localStorage.setItem(KEY, JSON.stringify(library));
  } catch {
    // private mode: the library lasts for this page only
  }
}

async function request(method: "GET" | "POST", library?: PresetLibrary): Promise<PresetLibrary | null> {
  try {
    const res = await fetch(PATH, {
      method,
      credentials: "same-origin",
      cache: "no-store",
      headers: method === "POST" ? { "content-type": "application/json" } : {},
      body: method === "POST" ? JSON.stringify({ library }) : undefined,
    });
    return res.ok ? checkPresetLibrary(await res.json()) : null;
  } catch {
    return null;
  }
}

export type SyncState = "local" | "account" | "unsaved";

export class PresetStore {
  library = loadLocalLibrary();
  /** `account`: the account holds this library; `unsaved`: signed in, but the last save did not reach the server. */
  state: SyncState = "local";
  private signedIn = false;
  private readonly changed: () => void;

  constructor(changed: () => void) {
    this.changed = changed;
  }

  /** Called when the page learns whether an account is signed in. */
  async account(signedIn: boolean): Promise<void> {
    if (signedIn === this.signedIn) return;
    this.signedIn = signedIn;
    if (!signedIn) {
      this.state = "local";
      this.changed();
      return;
    }
    const fetched = await request("GET");
    const migrated = fetched ? migrateLibrary(fetched) : null;
    const remote = migrated?.library ?? null;
    if (!remote || !this.signedIn) {
      this.state = remote ? this.state : "unsaved";
      this.changed();
      return;
    }
    const merged = mergeLibraries(remote, this.library);
    this.library = merged.library;
    saveLocal(this.library);
    this.state = "account";
    if (merged.added > 0 || migrated?.migrated) await this.push();
    this.changed();
  }

  async save(library: PresetLibrary): Promise<void> {
    this.library = library;
    saveLocal(library);
    this.changed();
    if (this.signedIn) {
      await this.push();
      this.changed();
    }
  }

  private async push(): Promise<void> {
    this.state = (await request("POST", this.library)) ? "account" : "unsaved";
  }
}
