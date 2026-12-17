// The database: migrations, backup and restore, deletion and export, names, ownership with a purchase.
import assert from "node:assert/strict";
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { DatabaseSync } from "node:sqlite";
import { test } from "node:test";
import type { MatchReport } from "../src/index.ts";
import {
  AccountStore,
  backupDatabase,
  checkDisplayName,
  checkPasskeyLabel,
  erasureJournalPath,
  generateName,
  inspectBackup,
  migrate,
  MIGRATIONS,
  nameKey,
  newAccountId,
  openDatabase,
  pruneErasures,
  restoreDatabase,
  SCHEMA_VERSION,
  schemaVersion,
  STANDARD_CHARACTERS,
} from "../src/index.ts";

const NOW = Date.UTC(2026, 10, 16, 12);
const KEY = new Uint8Array([1, 2, 3, 4]);

function tmp(): string {
  return mkdtempSync(join(tmpdir(), "cyberlane-accounts-"));
}

function addAccount(store: AccountStore, name = generateName(), cred = `cred-${newAccountId()}`, now = NOW): string {
  const id = newAccountId();
  store.createAccount({ id, displayName: name, passkey: { credentialId: cred, publicKey: KEY, counter: 0 }, standardCharacters: STANDARD_CHARACTERS, now });
  return id;
}

function tables(db: DatabaseSync): string[] {
  return (db.prepare("SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite_%' ORDER BY name").all() as { name: string }[]).map((r) => r.name);
}

test("migrations: step by step, data survives, a newer database is refused, a failing step leaves no trace", () => {
  const dir = tmp();
  try {
    const file = join(dir, "accounts.db");
    // A database as the first release would have left it: schema 1, one account with a passkey.
    const v1 = openDatabase(file, { upTo: 1 });
    assert.equal(schemaVersion(v1), 1);
    assert.deepEqual(tables(v1), ["account", "passkey", "schema_migration"]);
    v1.prepare("INSERT INTO account (id, kind, display_name, name_key, name_chosen, created_day, last_seen_day) VALUES ('acc1', 'player', 'Neo', 'neo', 1, 20000, 20000)").run();
    v1.prepare("INSERT INTO passkey (credential_id, account_id, public_key, counter, created_at) VALUES ('c1', 'acc1', ?, 7, 1700000000)").run(KEY);
    v1.close();

    // Opening it with the current server brings it up to date and keeps what was there.
    const db = openDatabase(file);
    assert.equal(schemaVersion(db), SCHEMA_VERSION);
    assert.deepEqual(tables(db), ["account", "entitlement", "match", "match_player", "passkey", "preset_library", "rating", "receipt", "schema_migration"]);
    const store = new AccountStore(db);
    assert.equal(store.account("acc1")?.displayName, "Neo");
    assert.equal(store.passkey("c1")?.counter, 7);
    assert.deepEqual(Array.from(store.passkey("c1")?.publicKey ?? []), [1, 2, 3, 4]);
    assert.deepEqual(
      (db.prepare("SELECT version FROM schema_migration ORDER BY version").all() as { version: number }[]).map((r) => r.version),
      MIGRATIONS.map((m) => m.version),
    );
    assert.deepEqual(migrate(db), [], "a second run applies nothing");
    // The new tables work with the old account.
    store.grantStandard("acc1", STANDARD_CHARACTERS, NOW);
    assert.equal(store.entitlements("acc1").length, 10);

    // A database from a newer server is not touched.
    db.prepare("INSERT INTO schema_migration (version, name, applied_at) VALUES (99, 'future', 0)").run();
    db.close();
    assert.throws(() => openDatabase(file), /newer server/);

    // A migration that fails rolls back completely.
    const broken = new DatabaseSync(":memory:");
    migrate(broken, 1);
    broken.exec("CREATE TABLE rating (x INTEGER)"); // in the way of migration 2
    assert.throws(() => migrate(broken), /migration 2 .* rolled back/);
    assert.equal(schemaVersion(broken), 1);
    assert.equal(tables(broken).includes("match"), false, "nothing of the failed step remains");
    broken.close();

    // Foreign keys are enforced.
    const fk = openDatabase(":memory:");
    assert.throws(() => fk.prepare("INSERT INTO passkey (credential_id, account_id, public_key, counter, created_at) VALUES ('x', 'nobody', ?, 0, 0)").run(KEY));
    fk.close();
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("backup and restore: a checked copy while the database is open; restore keeps the old file and replays erasures", () => {
  const dir = tmp();
  try {
    const file = join(dir, "accounts.db");
    const db = openDatabase(file);
    const store = new AccountStore(db, { erasureJournal: erasureJournalPath(file) });
    const stays = addAccount(store, "Stays");
    const goes = addAccount(store, "Goes");

    const backup = join(dir, "backup-1.db");
    const info = backupDatabase(db, backup);
    assert.deepEqual({ accounts: info.accounts, schemaVersion: info.schemaVersion }, { accounts: 2, schemaVersion: SCHEMA_VERSION });
    assert.throws(() => backupDatabase(db, backup), /refusing to overwrite/);

    // After the backup: one account is deleted by its owner, a new one appears.
    assert.equal(store.deleteAccount(goes, NOW + 1000), true);
    const later = addAccount(store, "Later");
    assert.equal(store.stats().accounts, 2);
    db.close();

    // A file that is not a database, or not ours, is refused before anything is touched.
    const junk = join(dir, "junk.db");
    writeFileSync(junk, "this is not a database");
    assert.throws(() => restoreDatabase(junk, file));
    const foreign = join(dir, "foreign.db");
    const f = new DatabaseSync(foreign);
    f.exec("CREATE TABLE t (x)");
    f.close();
    assert.throws(() => restoreDatabase(foreign, file), /not a Cyberlane account database/);

    const restored = restoreDatabase(backup, file, NOW + 5000);
    assert.equal(restored.erasuresReplayed, 1, "the account deleted after the backup is deleted again");
    assert.ok(restored.previous && existsSync(restored.previous), "the database that was in place is kept aside");
    const again = openDatabase(file);
    const s2 = new AccountStore(again);
    assert.equal(s2.account(stays)?.displayName, "Stays");
    assert.equal(s2.account(goes), null, "erasure survives the restore");
    assert.equal(s2.account(later), null, "what came after the backup is not in it");
    again.close();
    // The file kept aside is the complete state from before the restore.
    assert.equal(inspectBackup(restored.previous as string).accounts, 2);

    // The journal holds hashes, not ids, and can be trimmed to the backup retention.
    const journal = readFileSync(erasureJournalPath(file), "utf8");
    assert.equal(journal.includes(goes), false);
    assert.match(journal, /^\d+ [0-9a-f]{64}\n$/);
    assert.equal(pruneErasures(erasureJournalPath(file), 30, NOW + 10 * 86_400_000), 1);
    assert.equal(pruneErasures(erasureJournalPath(file), 30, NOW + 40 * 86_400_000), 0);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

function report(id: string, seats: [string, "A" | "B", boolean?][], winner: "A" | "B" | "draw" | null = "A", outcome: "finished" | "aborted" = "finished"): MatchReport {
  return {
    id,
    mode: "2v2",
    level: "full",
    map: "backstreet",
    ranked: true,
    outcome,
    winner,
    endedAt: NOW,
    durationSeconds: 600,
    seats: seats.map(([accountId, team, left], seat) => ({ seat, team, accountId, isBot: accountId.startsWith("bot:"), left: left === true })),
  };
}

test("matches: booked once, ratings and history written together; bots have ratings of their own", () => {
  const store = new AccountStore(openDatabase(":memory:"));
  const a = addAccount(store);
  const b = addAccount(store);
  const laner = store.ensureBot("laner", NOW);
  const poke = store.ensureBot("poke", NOW);
  assert.equal(store.ensureBot("laner", NOW), laner, "one identity per bot type");

  const changes = store.recordMatch(report("m1", [[a, "A"], [laner, "A"], [b, "B"], [poke, "B"]]));
  assert.ok(changes);
  assert.ok((changes.get(a)?.after.mu ?? 0) > 25 && (changes.get(laner)?.after.mu ?? 0) > 25);
  assert.ok((changes.get(b)?.after.mu ?? 99) < 25 && (changes.get(poke)?.after.mu ?? 99) < 25);
  assert.equal(changes.get(a)?.result, "win");
  assert.deepEqual([changes.get(a)?.matchesBefore, changes.get(a)?.matchesAfter], [0, 1]);

  // The same match reported again (a retry after a hiccup) changes nothing.
  const before = store.rating(a, "2v2", "full");
  assert.equal(store.recordMatch(report("m1", [[a, "A"], [laner, "A"], [b, "B"], [poke, "B"]])), null);
  assert.deepEqual(store.rating(a, "2v2", "full"), before);
  assert.equal(store.stats().matches, 1);

  // Ratings are kept per mode and level.
  assert.equal(store.rating(a, "1v1", "full").matches, 0);
  assert.equal(store.rating(a, "2v2", "human").matches, 0);
  assert.deepEqual({ matches: before.matches, wins: before.wins, losses: before.losses }, { matches: 1, wins: 1, losses: 0 });
  assert.equal(store.rating(laner, "2v2", "full").wins, 1);

  // An aborted match is in the history and moves only the one who left.
  const ab = store.recordMatch(report("m2", [[a, "A", true], [laner, "A"], [b, "B"], [poke, "B"]], null, "aborted"));
  assert.ok(ab);
  assert.equal(ab.get(a)?.result, "loss");
  assert.ok((ab.get(a)?.after.mu ?? 99) < before.mu);
  assert.equal(ab.get(b)?.result, "none");
  assert.deepEqual(ab.get(b)?.after, ab.get(b)?.before);
  assert.equal(store.rating(b, "2v2", "full").matches, 1, "an aborted match does not count for those who stayed");

  const h = store.history(a, 10);
  assert.equal(h.length, 2);
  assert.deepEqual(
    h.map((x) => [x.id, x.outcome, x.result, x.leftEarly]).sort(),
    [
      ["m1", "finished", "win", false],
      ["m2", "aborted", "loss", true],
    ],
  );
  // The ladder lists players with enough matches, never bots.
  assert.deepEqual(store.ladder("2v2", "full", 1, 10).map((r) => r.matches).length, 2);
  assert.equal(store.ladder("2v2", "full", 5, 10).length, 0);
  store.db.close();
});

test("export and deletion: the person gets everything, and everything about the person goes", () => {
  const store = new AccountStore(openDatabase(":memory:"));
  const a = addAccount(store, "QuietRelay0001", "cred-a");
  const b = addAccount(store, "ColdGate0002", "cred-b");
  const bot = store.ensureBot("laner", NOW);
  assert.equal(store.setDisplayName(a, "Trinity", "trinity"), true);
  store.addPasskey(a, { credentialId: "cred-a2", publicKey: KEY, counter: 3 }, "backup key", NOW, 8);
  store.recordMatch(report("m1", [[a, "A"], [bot, "A"], [b, "B"], [bot, "B"]]));
  store.recordPurchase({ receiptId: "r1", accountId: a, provider: "test", providerRef: "order-1", amountMinor: 499, currency: "EUR", items: [{ kind: "skin", item: "lux-mecha" }], detail: { vat: 19 }, now: NOW });

  const data = store.exportAccount(a, "test server", NOW) as Record<string, unknown[]> & { account: Record<string, unknown>; notStored: string };
  assert.equal(data.account.id, a);
  assert.equal(data.account.displayName, "Trinity");
  assert.equal(data.passkeys.length, 2);
  assert.equal((data.passkeys[1] as { label: string }).label, "backup key");
  assert.equal(data.ratings.length, 1);
  assert.equal(data.ownership.length, 11);
  assert.equal(data.receipts.length, 1);
  assert.equal(data.matches.length, 1);
  const text = JSON.stringify(data);
  assert.equal(text.includes(b), false, "nothing about the other player is in the export");
  assert.match(data.notStored, /no IP address/);
  assert.equal(store.exportAccount(bot, "x", NOW), null, "a bot is not a person");
  assert.equal(store.exportAccount("nobody", "x", NOW), null);

  assert.equal(store.deleteAccount(a, NOW), true);
  assert.equal(store.deleteAccount(a, NOW), false);
  const count = (sql: string): number => (store.db.prepare(sql).get(a) as { n: number }).n;
  assert.equal(count("SELECT COUNT(*) AS n FROM account WHERE id = ?"), 0);
  assert.equal(count("SELECT COUNT(*) AS n FROM passkey WHERE account_id = ?"), 0);
  assert.equal(count("SELECT COUNT(*) AS n FROM rating WHERE account_id = ?"), 0);
  assert.equal(count("SELECT COUNT(*) AS n FROM entitlement WHERE account_id = ?"), 0);
  assert.equal(count("SELECT COUNT(*) AS n FROM match_player WHERE account_id = ?"), 0);
  assert.equal(count("SELECT COUNT(*) AS n FROM receipt WHERE account_id = ?"), 0);
  // No column of any table still holds the id or the name.
  const dump = tables(store.db)
    .map((t) => JSON.stringify(store.db.prepare(`SELECT * FROM ${t}`).all()))
    .join("\n");
  assert.equal(dump.includes(a), false);
  assert.equal(dump.includes("Trinity"), false);
  assert.equal(dump.includes("cred-a"), false);
  // What stays: the other player's match with an empty seat where the account was, and the receipt without its owner.
  const seat = store.db.prepare("SELECT account_id, mu_before, mu_after, result FROM match_player WHERE match_id = 'm1' AND seat = 0").get() as Record<string, unknown>;
  assert.deepEqual({ ...seat }, { account_id: null, mu_before: null, mu_after: null, result: "win" });
  assert.equal(store.history(b, 10).length, 1);
  assert.equal((store.db.prepare("SELECT COUNT(*) AS n FROM receipt").get() as { n: number }).n, 1);
  // The name is free again.
  assert.equal(store.setDisplayName(b, "Trinity", "trinity"), true);
  store.db.close();
});

test("housekeeping: old matches go, accounts not seen for a long time go when the operator says so", () => {
  const store = new AccountStore(openDatabase(":memory:"));
  const old = addAccount(store, generateName(), "c-old", NOW - 400 * 86_400_000);
  const active = addAccount(store, generateName(), "c-new");
  store.recordMatch({ ...report("m-old", [[old, "A"], [active, "B"]]), endedAt: NOW - 200 * 86_400_000 });
  store.recordMatch(report("m-new", [[old, "A"], [active, "B"]]));
  assert.deepEqual(store.prune({ matchDays: 180, now: NOW }), { matches: 1, accounts: 0 });
  assert.equal(store.history(active, 10).length, 1);
  assert.deepEqual(store.prune({ inactiveDays: 365, now: NOW }), { matches: 0, accounts: 1 });
  assert.equal(store.account(old), null);
  assert.ok(store.account(active));
  store.db.close();
});

test("ownership: standard characters for everyone, grants, and a purchase with its receipt", () => {
  const store = new AccountStore(openDatabase(":memory:"));
  const a = addAccount(store);
  assert.deepEqual(
    store.entitlements(a).map((e) => `${e.kind}:${e.item}:${e.source}`),
    [...STANDARD_CHARACTERS].sort().map((c) => `character:${c}:standard`),
  );
  // The standard set grows: existing accounts get the newcomer, nothing is doubled.
  store.grantStandard(a, [...STANDARD_CHARACTERS, "ledger"], NOW);
  assert.equal(store.entitlements(a).length, 11);
  assert.equal(store.grant(a, "skin", "lux-founder", NOW), true);
  assert.equal(store.grant(a, "skin", "lux-founder", NOW), false);

  store.recordPurchase({ receiptId: "r1", accountId: a, provider: "shop", providerRef: "o-1", amountMinor: 999, currency: "EUR", items: [{ kind: "skin", item: "hush-visor" }, { kind: "item", item: "banner-1" }], now: NOW });
  const bought = store.entitlements(a).filter((e) => e.source === "purchase");
  assert.deepEqual(
    bought.map((e) => [e.item, e.receiptId]),
    [
      ["banner-1", "r1"],
      ["hush-visor", "r1"],
    ],
  );
  // The provider's reference is unique: a payment notification delivered twice books nothing twice.
  assert.throws(() => store.recordPurchase({ receiptId: "r2", accountId: a, provider: "shop", providerRef: "o-1", amountMinor: 999, currency: "EUR", items: [], now: NOW }));
  // A purchased entry without a receipt cannot exist.
  assert.throws(() => store.db.prepare("INSERT INTO entitlement (account_id, kind, item, source, acquired_day) VALUES (?, 'skin', 'x', 'purchase', 0)").run(a));
  store.db.close();
});

test("names: a checked set of characters, unique without regard to case and separators; generated names fit the rules", () => {
  for (const good of ["Neo", "Trinity_99", "a.b-c", "The One", "x1y", "ABCDEFGHIJKLMNOP"]) assert.equal(checkDisplayName(good).ok, true, good);
  const reason = (s: unknown): string => {
    const r = checkDisplayName(s);
    return r.ok ? "ok" : r.reason;
  };
  assert.equal(reason("ab"), "length");
  assert.equal(reason("ABCDEFGHIJKLMNOPQ"), "length");
  assert.equal(reason("a-b"), "length"); // two letters once the separator is dropped
  assert.equal(reason("a-bc"), "ok");
  assert.equal(reason("a--b"), "characters");
  assert.equal(reason(" Neo"), "characters");
  assert.equal(reason("Neo "), "characters");
  assert.equal(reason("Ne  o"), "characters");
  assert.equal(reason("Nеo"), "characters"); // a Cyrillic e
  assert.equal(reason("Neo​"), "characters");
  assert.equal(reason("<b>Neo</b>"), "characters");
  assert.equal(reason("Neo\n"), "characters");
  assert.equal(reason("Zoë"), "characters");
  assert.equal(reason(42), "characters");
  assert.equal(reason("Admin"), "reserved");
  assert.equal(reason("x.Moderator"), "reserved");
  assert.equal(reason("Cyber.Lane"), "reserved");
  assert.equal(reason("laner bot"), "reserved");
  assert.equal(nameKey("N.e-o_ X"), "neox");

  for (let i = 0; i < 200; i++) {
    const n = generateName();
    assert.ok(n.length <= 16 && /^[A-Za-z]+[0-9]{4}$/.test(n), n);
  }

  const store = new AccountStore(openDatabase(":memory:"));
  const a = addAccount(store, "QuietRelay0001");
  const b = addAccount(store, "QuietRelay0001");
  assert.notEqual(store.account(b)?.displayName, "QuietRelay0001", "a generated name that is taken is replaced");
  const neo = checkDisplayName("Neo");
  assert.ok(neo.ok);
  assert.equal(store.setDisplayName(a, neo.name, neo.key), true);
  const clash = checkDisplayName("n.E-o");
  assert.ok(clash.ok);
  assert.equal(store.setDisplayName(b, clash.name, clash.key), false, "taken, whatever the case and separators");
  assert.equal(store.setDisplayName(a, clash.name, clash.key), true, "the holder may restyle the own name");
  const reset = store.resetDisplayName(a);
  assert.ok(reset && store.account(a)?.nameChosen === false);

  assert.equal(checkPasskeyLabel("phone"), "phone");
  assert.equal(checkPasskeyLabel(""), "");
  assert.equal(checkPasskeyLabel("<script>"), null);
  assert.equal(checkPasskeyLabel("x".repeat(25)), null);
  store.db.close();
});
