// The account database: one SQLite file through Node's built-in `node:sqlite`, no outside service.
// This file owns the schema (as numbered migrations), opening, backup and restore. Everything that reads or writes
// rows lives in store.ts.
import { createHash } from "node:crypto";
import { appendFileSync, closeSync, copyFileSync, existsSync, fsyncSync, openSync, readFileSync, renameSync, rmSync, writeSync } from "node:fs";
import { dirname } from "node:path";
import { DatabaseSync } from "node:sqlite";

export interface Migration {
  version: number;
  name: string;
  sql: string;
}

/**
 * Migrations are applied in order, each in its own transaction, and never edited after release: a change to the
 * schema is a new entry. Times are unix seconds (`*_at`) or unix days (`*_day`) where a day is precise enough.
 */
export const MIGRATIONS: readonly Migration[] = [
  {
    version: 1,
    name: "identity",
    sql: `
      CREATE TABLE account (
        id            TEXT PRIMARY KEY,
        kind          TEXT NOT NULL DEFAULT 'player' CHECK (kind IN ('player', 'bot')),
        display_name  TEXT NOT NULL,
        name_key      TEXT NOT NULL UNIQUE,
        name_chosen   INTEGER NOT NULL DEFAULT 0 CHECK (name_chosen IN (0, 1)),
        created_day   INTEGER NOT NULL,
        last_seen_day INTEGER NOT NULL
      ) STRICT;

      CREATE TABLE passkey (
        credential_id TEXT PRIMARY KEY,
        account_id    TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        public_key    BLOB NOT NULL,
        counter       INTEGER NOT NULL,
        label         TEXT NOT NULL DEFAULT '',
        created_at    INTEGER NOT NULL,
        last_used_day INTEGER
      ) STRICT;
      CREATE INDEX passkey_account ON passkey(account_id);
    `,
  },
  {
    version: 2,
    name: "rating and match history",
    sql: `
      CREATE TABLE rating (
        account_id  TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        mode        TEXT NOT NULL,
        level       TEXT NOT NULL CHECK (level IN ('human', 'base', 'noMovement', 'full')),
        mu          REAL NOT NULL,
        sigma       REAL NOT NULL,
        matches     INTEGER NOT NULL DEFAULT 0,
        wins        INTEGER NOT NULL DEFAULT 0,
        losses      INTEGER NOT NULL DEFAULT 0,
        draws       INTEGER NOT NULL DEFAULT 0,
        updated_day INTEGER NOT NULL,
        PRIMARY KEY (account_id, mode, level)
      ) STRICT, WITHOUT ROWID;

      CREATE TABLE match (
        id         TEXT PRIMARY KEY,
        mode       TEXT NOT NULL,
        level      TEXT NOT NULL,
        map        TEXT NOT NULL,
        ranked     INTEGER NOT NULL CHECK (ranked IN (0, 1)),
        outcome    TEXT NOT NULL CHECK (outcome IN ('finished', 'aborted')),
        winner     TEXT CHECK (winner IN ('A', 'B', 'draw')),
        ended_at   INTEGER NOT NULL,
        duration_s INTEGER NOT NULL
      ) STRICT;
      CREATE INDEX match_ended ON match(ended_at);

      CREATE TABLE match_player (
        match_id     TEXT NOT NULL REFERENCES match(id) ON DELETE CASCADE,
        seat         INTEGER NOT NULL,
        team         TEXT NOT NULL CHECK (team IN ('A', 'B')),
        account_id   TEXT REFERENCES account(id) ON DELETE SET NULL,
        is_bot       INTEGER NOT NULL CHECK (is_bot IN (0, 1)),
        result       TEXT NOT NULL CHECK (result IN ('win', 'loss', 'draw', 'none')),
        left_early   INTEGER NOT NULL DEFAULT 0 CHECK (left_early IN (0, 1)),
        mu_before    REAL,
        sigma_before REAL,
        mu_after     REAL,
        sigma_after  REAL,
        PRIMARY KEY (match_id, seat)
      ) STRICT, WITHOUT ROWID;
      CREATE INDEX match_player_account ON match_player(account_id);
    `,
  },
  {
    version: 3,
    name: "ownership and receipts",
    sql: `
      -- A receipt outlives its account (accounting records have their own retention); the link is cut on deletion.
      CREATE TABLE receipt (
        id           TEXT PRIMARY KEY,
        account_id   TEXT REFERENCES account(id) ON DELETE SET NULL,
        provider     TEXT NOT NULL,
        provider_ref TEXT NOT NULL,
        status       TEXT NOT NULL CHECK (status IN ('paid', 'refunded', 'revoked')),
        amount_minor INTEGER NOT NULL,
        currency     TEXT NOT NULL,
        created_at   INTEGER NOT NULL,
        detail       TEXT NOT NULL DEFAULT '{}',
        UNIQUE (provider, provider_ref)
      ) STRICT;
      CREATE INDEX receipt_account ON receipt(account_id);

      CREATE TABLE entitlement (
        id           INTEGER PRIMARY KEY,
        account_id   TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        kind         TEXT NOT NULL CHECK (kind IN ('character', 'skin', 'item')),
        item         TEXT NOT NULL,
        source       TEXT NOT NULL CHECK (source IN ('standard', 'grant', 'purchase')),
        receipt_id   TEXT REFERENCES receipt(id),
        acquired_day INTEGER NOT NULL,
        revoked_at   INTEGER,
        UNIQUE (account_id, kind, item),
        CHECK (source <> 'purchase' OR receipt_id IS NOT NULL)
      ) STRICT;
    `,
  },
  {
    version: 4,
    name: "build-order presets",
    sql: `
      -- One JSON document per account (packages/protocol/src/presets.ts); checked before it is written.
      CREATE TABLE preset_library (
        account_id TEXT PRIMARY KEY REFERENCES account(id) ON DELETE CASCADE,
        data       TEXT NOT NULL,
        updated_at INTEGER NOT NULL
      ) STRICT;
    `,
  },
];

export const SCHEMA_VERSION = MIGRATIONS[MIGRATIONS.length - 1].version;

export interface OpenOptions {
  /** Apply pending migrations (default). `false` opens the file as it is. */
  migrate?: boolean;
  /** Stop at this schema version (tests of the migrations). */
  upTo?: number;
  readOnly?: boolean;
}

function applyPragmas(db: DatabaseSync, readOnly: boolean): void {
  db.exec("PRAGMA foreign_keys = ON");
  db.exec("PRAGMA busy_timeout = 5000");
  if (!readOnly) {
    // WAL keeps readers (backup, export) from blocking the writer; FULL makes a committed rating survive a power cut.
    db.exec("PRAGMA journal_mode = WAL");
    db.exec("PRAGMA synchronous = FULL");
  }
}

export function schemaVersion(db: DatabaseSync): number {
  const table = db.prepare("SELECT name FROM sqlite_master WHERE type = 'table' AND name = 'schema_migration'").get();
  if (!table) return 0;
  const row = db.prepare("SELECT MAX(version) AS v FROM schema_migration").get() as { v: number | null };
  return row.v ?? 0;
}

/** Applies the pending migrations and returns the versions it applied. */
export function migrate(db: DatabaseSync, upTo: number = SCHEMA_VERSION, now: number = Date.now()): number[] {
  db.exec("CREATE TABLE IF NOT EXISTS schema_migration (version INTEGER PRIMARY KEY, name TEXT NOT NULL, applied_at INTEGER NOT NULL) STRICT");
  const current = schemaVersion(db);
  if (current > SCHEMA_VERSION) {
    throw new Error(`the database has schema version ${current}, this server knows up to ${SCHEMA_VERSION}; use a newer server, do not downgrade`);
  }
  const applied: number[] = [];
  for (const m of MIGRATIONS) {
    if (m.version <= current || m.version > upTo) continue;
    db.exec("BEGIN IMMEDIATE");
    try {
      db.exec(m.sql);
      db.prepare("INSERT INTO schema_migration (version, name, applied_at) VALUES (?, ?, ?)").run(m.version, m.name, Math.floor(now / 1000));
      db.exec("COMMIT");
    } catch (err) {
      db.exec("ROLLBACK");
      throw new Error(`migration ${m.version} (${m.name}) failed and was rolled back: ${err instanceof Error ? err.message : String(err)}`);
    }
    applied.push(m.version);
  }
  return applied;
}

/** Opens (and by default migrates) the account database. `:memory:` gives a private database for tests. */
export function openDatabase(path: string, options: OpenOptions = {}): DatabaseSync {
  const db = new DatabaseSync(path, { readOnly: options.readOnly === true });
  try {
    applyPragmas(db, options.readOnly === true);
    if (options.readOnly) {
      if (schemaVersion(db) > SCHEMA_VERSION) throw new Error("the database is newer than this server");
    } else if (options.migrate !== false) {
      migrate(db, options.upTo);
    }
  } catch (err) {
    db.close();
    throw err;
  }
  return db;
}

function integrity(db: DatabaseSync): string {
  const rows = db.prepare("PRAGMA integrity_check").all() as { integrity_check: string }[];
  const fk = db.prepare("PRAGMA foreign_key_check").all();
  if (fk.length > 0) return `${fk.length} foreign key violation(s)`;
  return rows.map((r) => r.integrity_check).join("; ");
}

export interface BackupInfo {
  file: string;
  schemaVersion: number;
  accounts: number;
}

/**
 * Writes a consistent copy of the open database to `file` (SQLite's VACUUM INTO: a snapshot in one transaction, safe
 * while the server runs) and checks the copy. Refuses to overwrite.
 */
export function backupDatabase(db: DatabaseSync, file: string): BackupInfo {
  if (existsSync(file)) throw new Error(`refusing to overwrite ${file}`);
  db.prepare("VACUUM INTO ?").run(file);
  return inspectBackup(file);
}

/** Opens a backup read-only and checks that it is a healthy account database this server can use. */
export function inspectBackup(file: string): BackupInfo {
  if (!existsSync(file)) throw new Error(`no such file: ${file}`);
  const db = new DatabaseSync(file, { readOnly: true });
  try {
    const result = integrity(db);
    if (result !== "ok") throw new Error(`${file} failed the integrity check: ${result}`);
    const version = schemaVersion(db);
    if (version === 0) throw new Error(`${file} is not a Cyberlane account database`);
    if (version > SCHEMA_VERSION) throw new Error(`${file} has schema version ${version}, this server knows up to ${SCHEMA_VERSION}`);
    const accounts = (db.prepare("SELECT COUNT(*) AS n FROM account WHERE kind = 'player'").get() as { n: number }).n;
    return { file, schemaVersion: version, accounts };
  } finally {
    db.close();
  }
}

export interface RestoreInfo extends BackupInfo {
  /** Where the database that was in place before the restore went, or null if there was none. */
  previous: string | null;
  migrated: number[];
  /** Accounts deleted again because they were erased after the backup was taken. */
  erasuresReplayed: number;
}

/**
 * Puts a backup in place as the account database at `target`. The server must not be running. An existing database
 * is moved aside (never deleted), the backup is checked, copied, migrated to the current schema, and the erasure
 * journal is replayed so that accounts deleted after the backup was taken stay deleted.
 */
export function restoreDatabase(backupFile: string, target: string, now: number = Date.now()): RestoreInfo {
  const info = inspectBackup(backupFile);
  let previous: string | null = null;
  if (existsSync(target)) {
    previous = `${target}.before-restore-${new Date(now).toISOString().replace(/[:.]/g, "-")}`;
    // Fold the write-ahead log into the old file first, so that the file moved aside is complete on its own.
    const old = new DatabaseSync(target);
    try {
      old.exec("PRAGMA wal_checkpoint(TRUNCATE)");
    } finally {
      old.close();
    }
    renameSync(target, previous);
  }
  for (const suffix of ["-wal", "-shm"]) rmSync(target + suffix, { force: true });
  copyFileSync(backupFile, target);
  const db = openDatabase(target, { migrate: false });
  try {
    const migrated = migrate(db, SCHEMA_VERSION, now);
    const erasuresReplayed = replayErasures(db, erasureJournalPath(target));
    return { ...info, file: target, previous, migrated, erasuresReplayed, schemaVersion: schemaVersion(db) };
  } finally {
    db.close();
  }
}

// ---------------------------------------------------------------------------------------------------------------
// Erasure journal. A deleted account must stay deleted when an older backup is restored. The journal is a text file
// next to the database with one line per erasure: unix seconds and the SHA-256 of the account id. The id itself is
// random and gone from the database, so the hash identifies nobody; it only lets a restore find the row again.

export function erasureJournalPath(dbPath: string): string {
  return `${dbPath}.erasures`;
}

export function erasureHash(accountId: string): string {
  return createHash("sha256").update(`cyberlane-erasure:${accountId}`).digest("hex");
}

/** Flushes a file's content (or a directory's entries) to the disk. */
function syncPath(path: string): void {
  const fd = openSync(path, "r");
  try {
    fsyncSync(fd);
  } finally {
    closeSync(fd);
  }
}

/**
 * Appends one erasure and returns only when the line is on the disk: the file is synced after every line, and the
 * directory once when the file is created, so that neither the line nor the file itself is lost with the power.
 * The database commits the erasure afterwards with `synchronous = FULL`; the journal must not be the weaker of the
 * two, or a restore after a crash could bring a deleted account back. `synced` is told what was flushed (tests).
 */
export function appendErasure(journal: string, accountId: string, now: number, synced?: (what: "file" | "directory") => void): void {
  const fresh = !existsSync(journal);
  const fd = openSync(journal, "a", 0o600);
  try {
    writeSync(fd, `${Math.floor(now / 1000)} ${erasureHash(accountId)}\n`);
    fsyncSync(fd);
    synced?.("file");
  } finally {
    closeSync(fd);
  }
  if (fresh) {
    syncPath(dirname(journal));
    synced?.("directory");
  }
}

/** Deletes every account whose id is named in the journal. Returns how many were deleted. */
export function replayErasures(db: DatabaseSync, journal: string): number {
  if (!existsSync(journal)) return 0;
  const hashes = new Set<string>();
  for (const line of readFileSync(journal, "utf8").split("\n")) {
    const hash = line.trim().split(" ")[1];
    if (hash && /^[0-9a-f]{64}$/.test(hash)) hashes.add(hash);
  }
  if (hashes.size === 0) return 0;
  const ids = (db.prepare("SELECT id FROM account WHERE kind = 'player'").all() as { id: string }[]).map((r) => r.id).filter((id) => hashes.has(erasureHash(id)));
  if (ids.length === 0) return 0;
  db.exec("BEGIN IMMEDIATE");
  try {
    for (const id of ids) eraseAccountRows(db, id);
    db.exec("COMMIT");
  } catch (err) {
    db.exec("ROLLBACK");
    throw err;
  }
  return ids.length;
}

/**
 * Removes an account and everything that hangs on it. Must run inside a transaction. Match rows of other players
 * stay; this account's seat in them loses its link and its rating numbers. Receipts stay without the link.
 */
export function eraseAccountRows(db: DatabaseSync, accountId: string): boolean {
  db.prepare("UPDATE match_player SET account_id = NULL, mu_before = NULL, sigma_before = NULL, mu_after = NULL, sigma_after = NULL WHERE account_id = ?").run(accountId);
  // Entitlements go before the account so that the receipt they point to is no longer referenced by this account.
  db.prepare("DELETE FROM entitlement WHERE account_id = ?").run(accountId);
  db.prepare("DELETE FROM preset_library WHERE account_id = ?").run(accountId);
  const r = db.prepare("DELETE FROM account WHERE id = ?").run(accountId);
  return Number(r.changes) > 0;
}

/** Drops journal lines older than `keepDays` (set this to the backup retention). Returns the lines kept. */
export function pruneErasures(journal: string, keepDays: number, now: number = Date.now()): number {
  if (!existsSync(journal)) return 0;
  const cutoff = Math.floor(now / 1000) - keepDays * 86400;
  const kept = readFileSync(journal, "utf8")
    .split("\n")
    .filter((line) => {
      const at = Number(line.split(" ")[0]);
      return line.trim() !== "" && Number.isFinite(at) && at >= cutoff;
    });
  const tmp = `${journal}.tmp`;
  rmSync(tmp, { force: true });
  appendFileSync(tmp, kept.length > 0 ? kept.join("\n") + "\n" : "", { mode: 0o600 });
  // The shortened journal replaces the old one only once it is on the disk itself.
  syncPath(tmp);
  renameSync(tmp, journal);
  syncPath(dirname(journal));
  return kept.length;
}
