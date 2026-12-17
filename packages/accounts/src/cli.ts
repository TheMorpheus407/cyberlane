// npm run accounts -- <command> --db <file> [options]
//
//   status                              schema version and row counts
//   migrate                             apply pending migrations (the server does this at start as well)
//   backup --out <file>                 write a checked, consistent copy; safe while the server runs
//   verify --file <backup>              check a backup without touching anything
//   restore --from <backup>             put a backup in place; the server must be stopped. The database that was
//                                       there is kept next to it, and erasures made since the backup are replayed
//   prune [--history-days <n>] [--inactive-days <n>] [--erasure-days <n>]
//                                       delete old match history, accounts not seen for n days, journal lines
//   reset-name --name <display name>    replace a display name with a generated one
//   delete-account --name <display name>   erase an account on its owner's request made outside the game
//
// The commands print what they did and nothing about anybody: counts, versions, file names.
import { existsSync } from "node:fs";
import { resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { backupDatabase, erasureJournalPath, inspectBackup, migrate, openDatabase, pruneErasures, restoreDatabase, SCHEMA_VERSION, schemaVersion } from "./db.ts";
import { AccountStore } from "./store.ts";

function option(args: string[], name: string): string | undefined {
  const i = args.indexOf(`--${name}`);
  if (i !== -1) return args[i + 1];
  const eq = args.find((a) => a.startsWith(`--${name}=`));
  return eq ? eq.slice(name.length + 3) : undefined;
}

function need(args: string[], name: string): string {
  const v = option(args, name);
  if (!v) throw new Error(`--${name} is required`);
  return v;
}

function count(args: string[], name: string): number | undefined {
  const raw = option(args, name);
  if (raw === undefined) return undefined;
  const n = Number(raw);
  if (!Number.isInteger(n) || n < 0) throw new Error(`--${name} must be a whole number of days`);
  return n;
}

const USAGE = "usage: accounts <status|migrate|backup|verify|restore|prune|reset-name|delete-account> --db <file> [options]";

/** Runs one command. Returns the process exit code; everything it says goes through `out`. */
export function runCli(args: string[], out: (line: string) => void, now: number = Date.now()): number {
  const command = args[0];
  try {
    if (!command || command === "help" || command === "--help") {
      out(USAGE);
      return command ? 0 : 2;
    }
    if (command === "verify") {
      const info = inspectBackup(resolve(need(args, "file")));
      out(`ok: schema ${info.schemaVersion}, ${info.accounts} account(s)`);
      return 0;
    }
    const dbPath = resolve(need(args, "db"));
    if (command === "restore") {
      const info = restoreDatabase(resolve(need(args, "from")), dbPath, now);
      out(`restored ${info.accounts} account(s) into ${dbPath} (schema ${info.schemaVersion})`);
      if (info.previous) out(`the database that was in place is kept as ${info.previous}; delete it once the restore is confirmed`);
      if (info.migrated.length > 0) out(`applied migration(s) ${info.migrated.join(", ")}`);
      out(`replayed ${info.erasuresReplayed} erasure(s) made after the backup was taken`);
      return 0;
    }
    if (!existsSync(dbPath)) {
      if (command !== "migrate") throw new Error(`no database at ${dbPath}`);
    }
    if (command === "migrate") {
      const db = openDatabase(dbPath, { migrate: false });
      try {
        const applied = migrate(db, SCHEMA_VERSION, now);
        out(applied.length > 0 ? `applied migration(s) ${applied.join(", ")}; schema is now ${schemaVersion(db)}` : `nothing to do; schema is ${schemaVersion(db)}`);
      } finally {
        db.close();
      }
      return 0;
    }
    const db = openDatabase(dbPath, { migrate: false });
    try {
      const version = schemaVersion(db);
      if (command === "status") {
        if (version < SCHEMA_VERSION) {
          out(`schema ${version}, this server expects ${SCHEMA_VERSION}: run "migrate"`);
          return 0;
        }
        const s = new AccountStore(db).stats();
        out(`schema ${s.schema} (current), ${s.accounts} account(s), ${s.passkeys} passkey(s), ${s.bots} bot rating identit(ies), ${s.matches} match record(s)`);
        return 0;
      }
      if (command === "backup") {
        const info = backupDatabase(db, resolve(need(args, "out")));
        out(`wrote ${info.file}: schema ${info.schemaVersion}, ${info.accounts} account(s), integrity checked`);
        out("the copy holds personal data: keep it encrypted, off this machine, and no longer than your stated retention");
        return 0;
      }
      if (version !== SCHEMA_VERSION) throw new Error(`the database has schema ${version}; run "migrate" first`);
      const store = new AccountStore(db, { erasureJournal: erasureJournalPath(dbPath) });
      if (command === "prune") {
        const r = store.prune({ matchDays: count(args, "history-days"), inactiveDays: count(args, "inactive-days"), now });
        out(`deleted ${r.matches} match record(s) and ${r.accounts} inactive account(s)`);
        const erasureDays = count(args, "erasure-days");
        if (erasureDays !== undefined) out(`erasure journal: ${pruneErasures(erasureJournalPath(dbPath), erasureDays, now)} line(s) kept`);
        return 0;
      }
      if (command === "reset-name" || command === "delete-account") {
        const name = need(args, "name");
        const row = db.prepare("SELECT id FROM account WHERE kind = 'player' AND display_name = ?").get(name) as { id: string } | undefined;
        if (!row) throw new Error("no account carries this display name");
        if (command === "reset-name") {
          store.resetDisplayName(row.id);
          out("the name was replaced with a generated one");
        } else {
          store.deleteAccount(row.id, now);
          out("the account was deleted; a running server refuses its sessions from now on");
        }
        return 0;
      }
      throw new Error(`unknown command "${command}"\n${USAGE}`);
    } finally {
      db.close();
    }
  } catch (err) {
    out(`error: ${err instanceof Error ? err.message : String(err)}`);
    return 1;
  }
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  process.exitCode = runCli(process.argv.slice(2), (line) => console.log(line));
}
