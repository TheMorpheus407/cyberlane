// node packages/server/src/main.ts [--port 8787] [--host 127.0.0.1] [--static <dir>] [--log-dir <dir>] [--no-log]
//      [--accounts-db <file> --origin <https://host> [--origin ...] [--rp-id <domain>] [--rp-name <text>]
//       [--server-name <text>] [--privacy-url <url>] [--imprint-url <url>]
//       [--registration open|closed] [--user-verification preferred|required]
//       [--trust-proxy] [--queue-modes <id,id>] [--rated-queue] [--no-queue-bots] [--history-days <n>] [--inactive-days <n>]]
// Starts the match server. With --static it also serves the built client, so one process hosts the whole game.
// With --accounts-db it keeps accounts, ratings and queues (docs/accounts.md says what each option means).
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import type { AccountsOptions } from "@cyberlane/accounts";
import type { ServerOptions } from "./server.ts";
import { startServer } from "./server.ts";

const HERE = dirname(fileURLToPath(import.meta.url));
export const DEFAULT_LOG_DIR = join(HERE, "..", "out", "matches");

function option(args: string[], name: string): string | undefined {
  const i = args.indexOf(`--${name}`);
  if (i !== -1) return args[i + 1];
  const eq = args.find((a) => a.startsWith(`--${name}=`));
  return eq ? eq.slice(name.length + 3) : undefined;
}

/** Every value of an option that may be given several times (`--origin a --origin b`, `--origin=a`). */
function options(args: string[], name: string): string[] {
  const out: string[] = [];
  args.forEach((a, i) => {
    if (a === `--${name}` && args[i + 1] !== undefined) out.push(args[i + 1]);
    else if (a.startsWith(`--${name}=`)) out.push(a.slice(name.length + 3));
  });
  return out;
}

function days(args: string[], name: string): number | undefined {
  const raw = option(args, name);
  if (raw === undefined) return undefined;
  const n = Number(raw);
  if (!Number.isInteger(n) || n < 0) throw new Error(`--${name} must be a number of days`);
  return n;
}

/** The account options from the command line, or undefined if the server runs without accounts. */
export function accountOptions(args: string[]): AccountsOptions | undefined {
  const db = option(args, "accounts-db");
  if (!db) return undefined;
  const origins = options(args, "origin");
  if (origins.length === 0) throw new Error("--accounts-db needs --origin <https://host>: the web address players open the game at");
  // By default the passkeys are bound to the host of the first origin. Name a parent domain with --rp-id to let
  // several hosts of one domain share the accounts; it cannot be changed later without losing every passkey.
  const rpId = option(args, "rp-id") ?? new URL(origins[0]).hostname;
  const registration = option(args, "registration") ?? "open";
  if (registration !== "open" && registration !== "closed") throw new Error("--registration must be open or closed");
  const uv = option(args, "user-verification") ?? "preferred";
  if (uv !== "preferred" && uv !== "required") throw new Error("--user-verification must be preferred or required");
  const out: AccountsOptions = { dbPath: resolve(db), rpId, origins, registration, userVerification: uv };
  const rpName = option(args, "rp-name");
  if (rpName) out.rpName = rpName;
  const serverName = option(args, "server-name");
  if (serverName) out.serverName = serverName;
  const privacy = option(args, "privacy-url");
  if (privacy) out.privacyUrl = privacy;
  const imprint = option(args, "imprint-url");
  if (imprint) out.imprintUrl = imprint;
  const history = days(args, "history-days");
  if (history !== undefined) out.matchHistoryDays = history;
  const inactive = days(args, "inactive-days");
  if (inactive !== undefined) out.inactiveAccountDays = inactive;
  return out;
}

async function main(): Promise<void> {
  const args = process.argv.slice(2);
  const port = Number(option(args, "port") ?? 8787);
  if (!Number.isInteger(port) || port < 0 || port > 65535) throw new Error("--port must be a port number");
  const host = option(args, "host") ?? "127.0.0.1";
  const staticDir = option(args, "static");
  const accounts = accountOptions(args);
  const serverOptions: ServerOptions = {
    port,
    host,
    staticDir: staticDir ? resolve(staticDir) : null,
    logDir: args.includes("--no-log") ? null : resolve(option(args, "log-dir") ?? DEFAULT_LOG_DIR),
    trustProxy: args.includes("--trust-proxy"),
  };
  if (accounts) {
    serverOptions.accounts = accounts;
    const modes = option(args, "queue-modes");
    serverOptions.queue = {
      bots: !args.includes("--no-queue-bots"),
      modes: modes ? modes.split(",").map((m) => m.trim()) : null,
      rated: args.includes("--rated-queue"),
    };
  }
  const server = await startServer(serverOptions);
  console.log(`Cyberlane match server on ${server.wsUrl}`);
  if (staticDir) console.log(`  game: ${server.httpUrl}`);
  if (accounts) console.log(`  accounts: ${accounts.dbPath}, passkeys bound to "${accounts.rpId}", pages at ${accounts.origins.join(", ")}`);
  const stop = (): void => {
    console.log("stopping");
    void server.close().then(() => process.exit(0));
  };
  process.on("SIGINT", stop);
  process.on("SIGTERM", stop);
}

// Only when run as a program: tests import accountOptions from this file.
if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  main().catch((err: unknown) => {
    console.error(err instanceof Error ? err.message : String(err));
    process.exitCode = 1;
  });
}
