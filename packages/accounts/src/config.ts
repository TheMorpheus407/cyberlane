// What an operator can set, with safe defaults, and the checks that refuse an unsafe combination at start.
import type { LimitConfig } from "./limiter.ts";
import { DEFAULT_LIMITS } from "./limiter.ts";
import type { MatchmakingConfig } from "./matchmaking.ts";
import { DEFAULT_MATCHMAKING } from "./matchmaking.ts";
import type { RatingConfig, TierConfig } from "./rating.ts";
import { DEFAULT_RATING, DEFAULT_TIERS } from "./rating.ts";
import type { SessionConfig } from "./sessions.ts";
import { DEFAULT_SESSIONS } from "./sessions.ts";

/** The ten standard characters every account owns (the cast as changed on 2026-11-15). */
export const STANDARD_CHARACTERS = ["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"] as const;

export interface AccountsConfig {
  /** Path of the SQLite file, or ":memory:" (tests). */
  dbPath: string;
  /**
   * The WebAuthn relying-party id: the domain every passkey of this server is bound to. A passkey made for one id
   * does not work for another, so this must be a domain the operator keeps.
   */
  rpId: string;
  /** Name shown by the browser and the passkey manager. */
  rpName: string;
  /** The web origins the game is served from, e.g. "https://play.example.org". Requests from anywhere else are refused. */
  origins: string[];
  /** Shown in the client and written into data exports. */
  serverName: string;
  /**
   * Where the operator's privacy notice and operator identification (Impressum) are. The account panel links them
   * where an account is created. An address is `https://...` or a path on the server (`/privacy.html`).
   */
  privacyUrl: string | null;
  imprintUrl: string | null;
  /** "closed": existing accounts can sign in, nobody can create one. */
  registration: "open" | "closed";
  /** "required" refuses authenticators that cannot verify their user (PIN, fingerprint); "preferred" asks for it. */
  userVerification: "required" | "preferred";
  /** How long a started ceremony may take. */
  challengeTtlMs: number;
  /** How long a confirmation of a sensitive action stays usable between the passkey ceremony and the action. */
  confirmationTtlMs: number;
  maxPasskeys: number;
  /** Most ceremonies waiting for their answer at once (memory bound under a flood). */
  maxPendingCeremonies: number;
  sessions: SessionConfig;
  limits: LimitConfig;
  rating: RatingConfig;
  tiers: TierConfig;
  matchmaking: MatchmakingConfig;
  standardCharacters: readonly string[];
  /** Matches shown in the account overview. */
  historyShown: number;
  /** Match history older than this is deleted by the daily housekeeping; 0 keeps it. */
  matchHistoryDays: number;
  /** Accounts not seen for this many days are deleted by the daily housekeeping; 0 (default) never deletes. */
  inactiveAccountDays: number;
  ladderSize: number;
  /** Time source in milliseconds (tests). */
  clock: () => number;
}

export type AccountsOptions = Partial<Omit<AccountsConfig, "sessions" | "limits" | "rating" | "tiers" | "matchmaking">> & {
  rpId: string;
  origins: string[];
  sessions?: Partial<SessionConfig>;
  limits?: Partial<LimitConfig>;
  rating?: Partial<RatingConfig>;
  tiers?: Partial<TierConfig>;
  matchmaking?: Partial<MatchmakingConfig>;
};

const RP_ID_PATTERN = /^(?=.{1,253}$)[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?(?:\.[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?)*$/;

/**
 * Checks that the relying-party id and the origins belong together and are safe:
 *   - an origin is `https://host[:port]`; plain http is accepted for `localhost` only (development and tests),
 *   - every origin's host is the relying-party id or a subdomain of it (WebAuthn would refuse anything else),
 *   - the id is a domain name, not an address (WebAuthn refuses IP addresses).
 * Returns the origins in the exact form a browser sends them.
 */
export function checkOrigins(rpId: string, origins: readonly string[]): string[] {
  if (!RP_ID_PATTERN.test(rpId)) throw new Error(`the relying-party id "${rpId}" is not a lower-case domain name`);
  if (/^\d+(\.\d+){3}$/.test(rpId)) throw new Error("the relying-party id must be a domain name; passkeys cannot be bound to an IP address");
  if (origins.length === 0) throw new Error("at least one origin is needed");
  return origins.map((raw) => {
    let url: URL;
    try {
      url = new URL(raw);
    } catch {
      throw new Error(`"${raw}" is not an origin (expected https://host or https://host:port)`);
    }
    if (url.origin === "null" || raw.replace(/\/$/, "") !== url.origin) throw new Error(`"${raw}" is not a bare origin (no path, no credentials, lower case)`);
    const local = url.hostname === "localhost";
    if (url.protocol !== "https:" && !(url.protocol === "http:" && local)) throw new Error(`"${raw}": passkeys need https (http is accepted for localhost only)`);
    if (url.hostname !== rpId && !url.hostname.endsWith(`.${rpId}`)) throw new Error(`"${raw}" is outside the relying-party id "${rpId}"; a passkey made there would not work`);
    return url.origin;
  });
}

/** A link the client may show: an https address or a path on this server. Anything else is refused. */
export function checkLink(raw: string | null | undefined, what: string): string | null {
  if (raw === null || raw === undefined || raw === "") return null;
  if (/^\/[A-Za-z0-9._~\-/]*$/.test(raw) && !raw.startsWith("//")) return raw;
  let url: URL;
  try {
    url = new URL(raw);
  } catch {
    throw new Error(`${what}: "${raw}" is neither an https address nor a path on this server`);
  }
  if (url.protocol !== "https:") throw new Error(`${what}: "${raw}" must be an https address or a path on this server`);
  return url.href;
}

export function resolveConfig(o: AccountsOptions): AccountsConfig {
  const origins = checkOrigins(o.rpId, o.origins);
  const cfg: AccountsConfig = {
    dbPath: o.dbPath ?? ":memory:",
    rpId: o.rpId,
    rpName: o.rpName ?? "Cyberlane",
    origins,
    serverName: o.serverName ?? o.rpId,
    privacyUrl: checkLink(o.privacyUrl, "privacy notice"),
    imprintUrl: checkLink(o.imprintUrl, "operator identification"),
    registration: o.registration ?? "open",
    userVerification: o.userVerification ?? "preferred",
    challengeTtlMs: o.challengeTtlMs ?? 5 * 60_000,
    confirmationTtlMs: o.confirmationTtlMs ?? 120_000,
    maxPasskeys: o.maxPasskeys ?? 8,
    maxPendingCeremonies: o.maxPendingCeremonies ?? 20_000,
    sessions: { ...DEFAULT_SESSIONS, ...o.sessions },
    limits: { ...DEFAULT_LIMITS, ...o.limits },
    rating: { ...DEFAULT_RATING, ...o.rating },
    tiers: { ...DEFAULT_TIERS, ...o.tiers },
    matchmaking: { ...DEFAULT_MATCHMAKING, ...o.matchmaking },
    standardCharacters: o.standardCharacters ?? STANDARD_CHARACTERS,
    historyShown: o.historyShown ?? 20,
    matchHistoryDays: o.matchHistoryDays ?? 180,
    inactiveAccountDays: o.inactiveAccountDays ?? 0,
    ladderSize: o.ladderSize ?? 100,
    clock: o.clock ?? Date.now,
  };
  if (cfg.tiers.bounds.length !== cfg.tiers.names.length - 1) throw new Error("tiers: one bound fewer than names is needed");
  if (cfg.maxPasskeys < 2) throw new Error("maxPasskeys must allow a backup passkey (at least 2)");
  if (cfg.sessions.sessionTtlMs > 7 * 24 * 3600_000) throw new Error("sessions are meant to be short-lived; at most 7 days");
  return cfg;
}

/** Cookie that carries the session token. With https it uses the `__Host-` prefix, which browsers bind to the exact host. */
export function sessionCookieName(cfg: AccountsConfig): string {
  return cfg.origins.every((o) => o.startsWith("https://")) ? "__Host-cl_session" : "cl_session";
}

export function sessionCookieSecure(cfg: AccountsConfig): boolean {
  return cfg.origins.every((o) => o.startsWith("https://"));
}
