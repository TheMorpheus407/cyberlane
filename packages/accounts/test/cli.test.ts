// The operator's commands, run in-process against files in a temporary directory.
import assert from "node:assert/strict";
import { existsSync, mkdtempSync, readdirSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import { AccountStore, erasureJournalPath, newAccountId, openDatabase, STANDARD_CHARACTERS } from "../src/index.ts";
import { runCli } from "../src/cli.ts";

const NOW = Date.UTC(2026, 10, 16, 12);

function run(args: string[], now = NOW): { code: number; text: string } {
  const lines: string[] = [];
  const code = runCli(args, (l) => lines.push(l), now);
  return { code, text: lines.join("\n") };
}

test("commands: migrate, status, backup, verify, restore, prune, reset-name, delete-account", () => {
  const dir = mkdtempSync(join(tmpdir(), "cyberlane-cli-"));
  try {
    const db = join(dir, "accounts.db");
    assert.equal(run([]).code, 2);
    assert.equal(run(["status", "--db", db]).code, 1, "no database yet");
    assert.match(run(["migrate", "--db", db]).text, /applied migration\(s\) 1, 2, 3, 4; schema is now 4/);
    assert.match(run(["migrate", "--db", db]).text, /nothing to do/);

    const handle = openDatabase(db);
    const store = new AccountStore(handle, { erasureJournal: erasureJournalPath(db) });
    const add = (name: string, seenDaysAgo = 0): string => {
      const id = newAccountId();
      store.createAccount({ id, displayName: name, passkey: { credentialId: `c-${id}`, publicKey: new Uint8Array([1]), counter: 0 }, standardCharacters: STANDARD_CHARACTERS, now: NOW - seenDaysAgo * 86_400_000 });
      return id;
    };
    add("QuietRelay0001");
    add("ColdGate0002");
    add("LateNode0003", 500);
    handle.close();

    const status = run(["status", "--db", db]);
    assert.match(status.text, /schema 4 \(current\), 3 account\(s\), 3 passkey\(s\)/);
    assert.equal(/QuietRelay|ColdGate/.test(status.text), false, "status names nobody");

    const copy = join(dir, "backup.db");
    assert.match(run(["backup", "--db", db, "--out", copy]).text, /3 account\(s\), integrity checked/);
    assert.equal(run(["backup", "--db", db, "--out", copy]).code, 1, "a backup is never overwritten");
    assert.match(run(["verify", "--file", copy]).text, /^ok: schema 4, 3 account\(s\)$/);
    assert.equal(run(["verify", "--file", join(dir, "missing.db")]).code, 1);

    // After the backup: one account is erased, one name is reset, an inactive account is pruned.
    assert.equal(run(["delete-account", "--db", db, "--name", "ColdGate0002"]).code, 0);
    assert.equal(run(["delete-account", "--db", db, "--name", "ColdGate0002"]).code, 1);
    assert.equal(run(["reset-name", "--db", db, "--name", "QuietRelay0001"]).code, 0);
    assert.match(run(["prune", "--db", db, "--inactive-days", "365", "--history-days", "180"]).text, /0 match record\(s\) and 1 inactive account\(s\)/);
    assert.match(run(["status", "--db", db]).text, /1 account\(s\)/);

    // Restoring the backup brings back the reset name's account, not the two that were erased since.
    const restored = run(["restore", "--db", db, "--from", copy]);
    assert.equal(restored.code, 0);
    assert.match(restored.text, /restored 3 account\(s\)/);
    assert.match(restored.text, /replayed 2 erasure\(s\)/);
    assert.match(run(["status", "--db", db]).text, /1 account\(s\)/);
    assert.equal(readdirSync(dir).filter((f) => f.includes(".before-restore-")).length, 1, "the replaced database is kept");
    assert.ok(existsSync(erasureJournalPath(db)));
    assert.match(run(["prune", "--db", db, "--erasure-days", "30"], NOW + 40 * 86_400_000).text, /erasure journal: 0 line\(s\) kept/);

    assert.equal(run(["explode", "--db", db]).code, 1);
    assert.equal(run(["backup", "--db", db]).code, 1, "--out is required");
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
