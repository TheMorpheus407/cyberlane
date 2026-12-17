// Build-order presets in the account database: stored per account, exported, and gone with the account.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { PresetLibrary } from "@cyberlane/protocol";
import { AccountStore, generateName, migrate, newAccountId, openDatabase, schemaVersion, STANDARD_CHARACTERS } from "../src/index.ts";
import { DatabaseSync } from "node:sqlite";

const NOW = Date.UTC(2026, 10, 23, 12);

function addAccount(store: AccountStore): string {
  const id = newAccountId();
  store.createAccount({ id, displayName: generateName(), passkey: { credentialId: `cred-${id}`, publicKey: new Uint8Array([1, 2, 3]), counter: 0 }, standardCharacters: STANDARD_CHARACTERS, now: NOW });
  return id;
}

const LIBRARY: PresetLibrary = {
  version: 2,
  presets: [{ id: "p1", name: "Carry", figure: null, steps: ["stat:weapon:up", "stat:fireRate:up", "add:needle"] }],
  chosen: { lux: "p1" },
};

test("presets: a database of schema 3 gains the table by migration, with its accounts kept", () => {
  const db = new DatabaseSync(":memory:");
  db.exec("PRAGMA foreign_keys = ON");
  migrate(db, 3, NOW);
  const store = new AccountStore(db);
  const a = addAccount(store);
  assert.deepEqual(migrate(db, undefined, NOW), [4]);
  assert.equal(schemaVersion(db), 4);
  assert.equal(store.presetLibrary(a), null);
  db.close();
});

test("presets: stored per account, replaced as a whole, exported, erased with the account", () => {
  const store = new AccountStore(openDatabase(":memory:"));
  const a = addAccount(store);
  const b = addAccount(store);
  assert.equal(store.presetLibrary(a), null);
  store.setPresetLibrary(a, LIBRARY, NOW);
  assert.deepEqual(store.presetLibrary(a), LIBRARY);
  assert.equal(store.presetLibrary(b), null, "another account sees nothing of it");
  const next: PresetLibrary = { version: 2, presets: [], chosen: {} };
  store.setPresetLibrary(a, next, NOW);
  assert.deepEqual(store.presetLibrary(a), next);
  store.setPresetLibrary(a, LIBRARY, NOW);
  const data = store.exportAccount(a, "test", NOW) as { buildPresets: PresetLibrary };
  assert.deepEqual(data.buildPresets, LIBRARY);
  assert.deepEqual((store.exportAccount(b, "test", NOW) as { buildPresets: PresetLibrary }).buildPresets, { version: 2, presets: [], chosen: {} });
  assert.equal(store.deleteAccount(a, NOW), true);
  assert.equal((store.db.prepare("SELECT COUNT(*) AS n FROM preset_library").get() as { n: number }).n, 0);
  store.db.close();
});
