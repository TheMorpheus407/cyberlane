// The account service of one server: database, ceremonies, sessions and limits behind one object. It knows nothing
// about HTTP or WebSockets; packages/server/src/api.ts and queue.ts sit on top of it.
//
// What the service takes from a client and what it knows itself are kept apart: a client hands over the handle of a
// ceremony and the authenticator's answer, a name it would like, a label, a token. Which account a token belongs to,
// what that account owns and how it is rated is read from the server's own state, never from the request.
import { createHash, randomBytes } from "node:crypto";
import type { DatabaseSync } from "node:sqlite";
import type { AccountApiErrorCode, AccountServerInfo, AccountView, CeremonyStart, Confirmation, HistoryView, Ladder, PresetLibrary, QueueInfo, RatingView, RoomTicket, SensitiveAction } from "@cyberlane/protocol";
import { checkPresetLibrary, emptyPresetLibrary } from "@cyberlane/protocol";
import type { AccountsConfig, AccountsOptions } from "./config.ts";
import { resolveConfig } from "./config.ts";
import { erasureJournalPath, openDatabase } from "./db.ts";
import { RateLimiter } from "./limiter.ts";
import { checkDisplayName, checkPasskeyLabel, NAME_MAX_LENGTH, NAME_MIN_LENGTH } from "./names.ts";
import { CeremonyError, Ceremonies, SENSITIVE_ACTIONS } from "./passkeys.ts";
import type { Level, Rating } from "./rating.ts";
import { isRanked, tierOf } from "./rating.ts";
import type { AccountSession, SessionEnd } from "./sessions.ts";
import { SessionStore } from "./sessions.ts";
import type { MatchReport, RatingChange } from "./store.ts";
import { AccountStore, botAccountId, newAccountId } from "./store.ts";

const STATUS: Record<AccountApiErrorCode, number> = {
  badRequest: 400,
  origin: 403,
  rateLimited: 429,
  registrationClosed: 403,
  registrationFailed: 400,
  authFailed: 401,
  notSignedIn: 401,
  confirmationRequired: 403,
  nameInvalid: 400,
  nameTaken: 409,
  lastPasskey: 409,
  currentPasskey: 409,
  unknownPasskey: 404,
  passkeyLimit: 409,
  notFound: 404,
  internal: 500,
};

export class AccountError extends Error {
  readonly code: AccountApiErrorCode;
  readonly status: number;
  readonly reason: "length" | "characters" | "reserved" | undefined;
  readonly retryAfter: number | undefined;

  constructor(code: AccountApiErrorCode, extra: { reason?: "length" | "characters" | "reserved"; retryAfterMs?: number } = {}) {
    super(code);
    this.code = code;
    this.status = STATUS[code];
    this.reason = extra.reason;
    this.retryAfter = extra.retryAfterMs === undefined ? undefined : Math.max(1, Math.ceil(extra.retryAfterMs / 1000));
  }
}

function isoDay(day: number | null): string | null {
  return day === null ? null : new Date(day * 86_400_000).toISOString().slice(0, 10);
}

export interface SignedIn {
  /** The session token, to be set as the cookie. Null when the caller's existing session was renewed. */
  token: string | null;
  session: AccountSession;
  view: AccountView;
  /** Sessions that ended because of this sign-in (another account's session on the same browser). */
  ended: string[];
}

export interface MatchOutcome extends RatingChange {
  tierBefore: string | null;
  tierAfter: string | null;
}

export class AccountService {
  readonly cfg: AccountsConfig;
  readonly store: AccountStore;
  readonly sessions: SessionStore;
  readonly limiter: RateLimiter;
  readonly ceremonies: Ceremonies;
  private readonly db: DatabaseSync;
  private lastPruneDay = -1;

  constructor(options: AccountsOptions) {
    this.cfg = resolveConfig(options);
    this.db = openDatabase(this.cfg.dbPath);
    this.store = new AccountStore(this.db, { rating: this.cfg.rating, erasureJournal: this.cfg.dbPath === ":memory:" ? null : erasureJournalPath(this.cfg.dbPath) });
    this.limiter = new RateLimiter(this.cfg.limits);
    this.ceremonies = new Ceremonies(this.cfg);
    // Whatever ends a session (sign-out, removal of its passkey, deletion, a newer session taking its place, its
    // time running out), two things follow in the same step: the ceremonies it started are dropped, and whoever
    // runs this service is told, so that connections opened with the session do not outlive it.
    this.sessions = new SessionStore(this.cfg.sessions, (session, reason) => {
      this.ceremonies.cancelSession(session.ref);
      for (const [key, c] of this.confirmations) if (c.sessionRef === session.ref) this.confirmations.delete(key);
      this.onSessionEnded?.(session.ref, reason, session.accountId);
    });
  }

  /** Set by the server: called for every session that ends, with its handle, the reason and its account. */
  onSessionEnded: ((sessionRef: string, reason: SessionEnd, accountId: string) => void) | null = null;

  now(): number {
    return this.cfg.clock();
  }

  close(): void {
    this.db.close();
  }

  // -------------------------------------------------------------------------------------------------------------
  // Limits

  /** Counts one request of a caller against a rule and refuses with `rateLimited` when the rule is used up. */
  limit(rule: "api" | "login" | "register" | "registerGlobal" | "rename", caller: string): void {
    const r = this.limiter.take(rule, caller, this.now());
    if (!r.ok) throw new AccountError("rateLimited", { retryAfterMs: r.retryAfterMs });
  }

  // -------------------------------------------------------------------------------------------------------------
  // Public information

  info(queues: QueueInfo[]): AccountServerInfo {
    return {
      accounts: true,
      name: this.cfg.serverName,
      rpId: this.cfg.rpId,
      registration: this.cfg.registration,
      queues,
      tiers: this.cfg.tiers.names.slice(),
      placementTier: this.cfg.tiers.placementName,
      placementMatches: this.cfg.tiers.placementMatches,
      nameRules: { min: NAME_MIN_LENGTH, max: NAME_MAX_LENGTH },
      links: { privacy: this.cfg.privacyUrl, imprint: this.cfg.imprintUrl },
    };
  }

  // -------------------------------------------------------------------------------------------------------------
  // Registration and sign-in

  /** Starts a registration. Nothing is asked and nothing is stored until the authenticator has answered. */
  async registerOptions(caller: string): Promise<CeremonyStart> {
    if (this.cfg.registration !== "open") throw new AccountError("registrationClosed");
    this.limit("login", caller);
    return this.ceremonies.beginRegistration({ purpose: "register", accountId: newAccountId(), name: this.store.freeGeneratedName(), exclude: [], sessionRef: null }, this.now());
  }

  async registerVerify(caller: string, flow: unknown, response: unknown): Promise<SignedIn> {
    if (this.cfg.registration !== "open") throw new AccountError("registrationClosed");
    const now = this.now();
    // New accounts are counted per caller and for the whole server; a failed ceremony gives the attempt back.
    this.limit("register", caller);
    const global = this.limiter.take("registerGlobal", "*", now);
    if (!global.ok) {
      this.limiter.refund("register", caller);
      throw new AccountError("rateLimited", { retryAfterMs: global.retryAfterMs });
    }
    let done;
    try {
      done = await this.ceremonies.finishRegistration(flow, response, "register", now);
    } catch (err) {
      this.limiter.refund("register", caller);
      this.limiter.refund("registerGlobal", "*");
      if (err instanceof CeremonyError) throw new AccountError("registrationFailed");
      throw err;
    }
    if (this.store.passkey(done.credential.credentialId)) {
      this.limiter.refund("register", caller);
      this.limiter.refund("registerGlobal", "*");
      throw new AccountError("registrationFailed");
    }
    const account = this.store.createAccount({ id: done.accountId, displayName: done.name, passkey: done.credential, standardCharacters: this.cfg.standardCharacters, now });
    const { token, session } = this.sessions.create(account.id, done.credential.credentialId, now);
    return { token, session, view: this.view(session), ended: [] };
  }

  async loginOptions(caller: string): Promise<CeremonyStart> {
    this.limit("login", caller);
    return this.ceremonies.beginAuthentication(this.now());
  }

  /**
   * Finishes a sign-in. Every way this can fail gives the same answer, `authFailed`: an unknown passkey, a wrong
   * signature, a used or expired challenge and a counter that went backwards cannot be told apart from outside.
   * With `currentToken` of a live session of the same account the session is renewed in place (a re-authentication
   * before a sensitive action); otherwise a new session starts.
   */
  async loginVerify(caller: string, flow: unknown, response: unknown, currentToken: string | null): Promise<SignedIn> {
    this.limit("login", caller);
    const now = this.now();
    let done;
    try {
      done = await this.ceremonies.finishAuthentication(
        flow,
        response,
        (id) => {
          const p = this.store.passkey(id);
          return p ? { credentialId: p.credentialId, accountId: p.accountId, publicKey: p.publicKey, counter: p.counter } : null;
        },
        now,
      );
    } catch (err) {
      if (err instanceof CeremonyError) throw new AccountError("authFailed");
      throw err;
    }
    // The verification above ran against a counter read before it started. The sign-in counts only if the passkey
    // is still there, still this account's, and its stored counter still lies below the new one.
    if (!this.store.commitAuthentication(done.credentialId, done.accountId, done.newCounter, this.now())) throw new AccountError("authFailed");
    this.store.touch(done.accountId, now);
    this.store.grantStandard(done.accountId, this.cfg.standardCharacters, now);
    const current = this.sessions.get(currentToken, now);
    if (current && current.accountId === done.accountId) {
      current.credentialId = done.credentialId;
      return { token: null, session: current, view: this.view(current), ended: [] };
    }
    const ended: string[] = [];
    if (current && currentToken) {
      this.sessions.revoke(currentToken);
      ended.push(current.ref);
    }
    const { token, session } = this.sessions.create(done.accountId, done.credentialId, now);
    return { token, session, view: this.view(session), ended };
  }

  /** The session of a token, or `notSignedIn`. */
  require(token: string | null): AccountSession {
    const s = this.sessions.get(token, this.now());
    if (!s || !this.store.account(s.accountId)) throw new AccountError("notSignedIn");
    return s;
  }

  /**
   * Is this session object still good for anything? Every action that is given a session asks this first, and asks
   * it again after every wait (a request body still arriving, the library verifying an answer), because a session
   * can end while the request that holds it is under way. A session is good while it is still in the store and not
   * expired, its account exists, and the passkey it was opened with still belongs to that account.
   */
  private live(s: AccountSession): void {
    if (!this.sessions.isLive(s, this.now())) throw new AccountError("notSignedIn");
    const a = this.store.account(s.accountId);
    if (!a || a.kind !== "player") throw new AccountError("notSignedIn");
    if (this.store.passkey(s.credentialId)?.accountId !== s.accountId) throw new AccountError("notSignedIn");
  }

  /**
   * Confirmations that were given and not used yet, by the SHA-256 of their token. A confirmation is the result of
   * a passkey ceremony for one action of one session: it works once, for that action (and, for removing a passkey,
   * for that passkey), from that session, for a short time. It ends with its session.
   */
  private readonly confirmations = new Map<string, { sessionRef: string; action: SensitiveAction; target: string | null; expiresAt: number }>();

  /**
   * Takes the confirmation a sensitive action came with. The token is spent by this call whatever the outcome, so a
   * confirmation can never be tried against a second action. There is no time window in which a session may act
   * without one: adding a passkey, removing a passkey and deleting the account each need their own, every time.
   */
  private consume(s: AccountSession, token: unknown, action: SensitiveAction, target: string | null): void {
    this.live(s);
    if (typeof token !== "string" || token.length === 0 || token.length > 128) throw new AccountError("confirmationRequired");
    const key = createHash("sha256").update(token).digest("base64url");
    const c = this.confirmations.get(key);
    this.confirmations.delete(key);
    if (!c || c.expiresAt <= this.now() || c.sessionRef !== s.ref || c.action !== action || c.target !== target) throw new AccountError("confirmationRequired");
  }

  private lookup = (id: string): { credentialId: string; accountId: string; publicKey: Uint8Array; counter: number } | null => {
    const p = this.store.passkey(id);
    return p ? { credentialId: p.credentialId, accountId: p.accountId, publicKey: p.publicKey, counter: p.counter } : null;
  };

  /**
   * Starts the confirmation of one sensitive action. Unlike a sign-in it is bound to the session, its account and
   * the action: the browser is told which passkeys count (the account's own), and the answer is accepted only from
   * one of them. `target` names the passkey to remove; the other actions have none.
   */
  async confirmOptions(s: AccountSession, action: unknown, target: unknown): Promise<CeremonyStart> {
    this.live(s);
    if (typeof action !== "string" || !(SENSITIVE_ACTIONS as readonly string[]).includes(action)) throw new AccountError("badRequest");
    const what = action as SensitiveAction;
    if (what === "removePasskey" ? typeof target !== "string" || target.length === 0 || target.length > 1366 : target !== undefined && target !== null) throw new AccountError("badRequest");
    this.limit("login", `account:${s.accountId}`);
    const credentials = this.store.passkeys(s.accountId).map((p) => p.credentialId);
    const start = await this.ceremonies.beginAuthentication(this.now(), { accountId: s.accountId, sessionRef: s.ref, credentials, action: what, target: what === "removePasskey" ? (target as string) : null });
    // The session may have ended while the options were being made; then the ceremony must not stay behind.
    if (!this.sessions.isLive(s, this.now())) {
      this.ceremonies.cancelSession(s.ref);
      throw new AccountError("notSignedIn");
    }
    return start;
  }

  /**
   * Finishes a confirmation. A passkey of another account is refused like any wrong answer: nobody is signed in,
   * no session changes hands, and nothing is confirmed. On success the caller gets a token that the one action it
   * was asked for must carry. The session itself is unchanged.
   */
  async confirmVerify(s: AccountSession, flow: unknown, response: unknown): Promise<Confirmation> {
    this.live(s);
    this.limit("login", `account:${s.accountId}`);
    let done;
    try {
      done = await this.ceremonies.finishAuthentication(flow, response, this.lookup, this.now(), { accountId: s.accountId, sessionRef: s.ref });
    } catch (err) {
      if (err instanceof CeremonyError) throw new AccountError("authFailed");
      throw err;
    }
    // The library took its time: the session is asked again before anything is changed.
    this.live(s);
    if (done.accountId !== s.accountId) throw new AccountError("authFailed");
    if (done.action === null) throw new AccountError("authFailed");
    if (!this.store.commitAuthentication(done.credentialId, done.accountId, done.newCounter, this.now())) throw new AccountError("authFailed");
    const now = this.now();
    for (const [key, c] of this.confirmations) if (c.expiresAt <= now) this.confirmations.delete(key);
    const token = randomBytes(32).toString("base64url");
    this.confirmations.set(createHash("sha256").update(token).digest("base64url"), { sessionRef: s.ref, action: done.action, target: done.target, expiresAt: now + this.cfg.confirmationTtlMs });
    return { confirmation: token, expiresIn: Math.floor(this.cfg.confirmationTtlMs / 1000) };
  }

  /** Ends the session. Returns its handle so that the server can close what was opened with it. */
  logout(token: string | null): string | null {
    if (!token) return null;
    return this.sessions.revoke(token)?.ref ?? null;
  }

  // -------------------------------------------------------------------------------------------------------------
  // The account

  view(s: AccountSession): AccountView {
    this.live(s);
    const a = this.store.account(s.accountId);
    if (!a) throw new AccountError("notSignedIn");
    const now = this.now();
    const passkeys = this.store.passkeys(a.id);
    const ratings: RatingView[] = this.store.ratings(a.id).map((r) => ({
      mode: r.mode,
      level: r.level,
      ranked: isRanked(r.level),
      tier: isRanked(r.level) ? tierOf(r, r.matches, this.cfg.tiers) : null,
      matches: r.matches,
      wins: r.wins,
      losses: r.losses,
      draws: r.draws,
    }));
    const history: HistoryView[] = this.store.history(a.id, this.cfg.historyShown).map((h) => ({
      mode: h.mode,
      level: h.level,
      map: h.map,
      ranked: h.ranked,
      outcome: h.outcome,
      result: h.result,
      leftEarly: h.leftEarly,
      endedOn: new Date(h.endedAt * 1000).toISOString().slice(0, 10),
      durationSeconds: h.durationSeconds,
    }));
    return {
      displayName: a.displayName,
      nameChosen: a.nameChosen,
      createdOn: isoDay(a.createdDay) as string,
      passkeys: passkeys.map((p) => ({ id: p.credentialId, label: p.label, createdOn: new Date(p.createdAt * 1000).toISOString().slice(0, 10), lastUsedOn: isoDay(p.lastUsedDay), current: p.credentialId === s.credentialId })),
      ratings,
      ownership: this.store
        .entitlements(a.id)
        .filter((e) => e.revokedAt === null)
        .map((e) => ({ kind: e.kind, item: e.item, source: e.source })),
      history,
      session: { expiresIn: Math.max(0, Math.floor((s.expiresAt - now) / 1000)) },
      singlePasskey: passkeys.length < 2,
    };
  }

  displayName(accountId: string): string | null {
    return this.store.account(accountId)?.displayName ?? null;
  }

  setName(s: AccountSession, raw: unknown): AccountView {
    this.live(s);
    const check = checkDisplayName(raw);
    if (!check.ok) throw new AccountError("nameInvalid", { reason: check.reason });
    this.limit("rename", s.accountId);
    if (!this.store.setDisplayName(s.accountId, check.name, check.key)) throw new AccountError("nameTaken");
    return this.view(s);
  }

  exportData(s: AccountSession): Record<string, unknown> {
    this.live(s);
    const data = this.store.exportAccount(s.accountId, this.cfg.serverName, this.now());
    if (!data) throw new AccountError("notSignedIn");
    return data;
  }

  /** The account's build-order presets; an account that never saved any has an empty library. */
  presets(s: AccountSession): PresetLibrary {
    this.live(s);
    return this.store.presetLibrary(s.accountId) ?? emptyPresetLibrary();
  }

  setPresets(s: AccountSession, raw: unknown): PresetLibrary {
    this.live(s);
    const library = checkPresetLibrary(raw);
    if (!library) throw new AccountError("badRequest");
    this.store.setPresetLibrary(s.accountId, library, this.now());
    return library;
  }

  /** Deletes the account and ends all its sessions. Returns the handles of the ended sessions. */
  deleteAccount(s: AccountSession, confirmation: unknown): string[] {
    this.consume(s, confirmation, "deleteAccount", null);
    this.store.deleteAccount(s.accountId, this.now());
    return this.sessions.revokeAccount(s.accountId);
  }

  // -------------------------------------------------------------------------------------------------------------
  // Passkeys of a signed-in account

  async addPasskeyOptions(s: AccountSession, confirmation: unknown): Promise<CeremonyStart> {
    this.consume(s, confirmation, "addPasskey", null);
    const a = this.store.account(s.accountId);
    if (!a) throw new AccountError("notSignedIn");
    const existing = this.store.passkeys(a.id);
    if (existing.length >= this.cfg.maxPasskeys) throw new AccountError("passkeyLimit");
    const start = await this.ceremonies.beginRegistration({ purpose: "addPasskey", accountId: a.id, name: a.displayName, exclude: existing.map((p) => p.credentialId), sessionRef: s.ref }, this.now());
    // The session may have ended while the options were being made; then the ceremony must not stay behind.
    if (!this.sessions.isLive(s, this.now())) {
      this.ceremonies.cancelSession(s.ref);
      throw new AccountError("notSignedIn");
    }
    return start;
  }

  async addPasskeyVerify(s: AccountSession, flow: unknown, response: unknown, rawLabel: unknown): Promise<AccountView> {
    this.live(s);
    const label = rawLabel === undefined ? "" : checkPasskeyLabel(rawLabel);
    if (label === null) throw new AccountError("badRequest");
    const now = this.now();
    let done;
    try {
      done = await this.ceremonies.finishRegistration(flow, response, "addPasskey", now);
    } catch (err) {
      if (err instanceof CeremonyError) throw new AccountError("registrationFailed");
      throw err;
    }
    // The ceremony was started by this very session for this very account; a handle from elsewhere does not count.
    if (done.accountId !== s.accountId || done.sessionRef !== s.ref) throw new AccountError("registrationFailed");
    // The library took its time. The session is asked again, right before the passkey is written: it may have been
    // signed out, its passkey removed or its account deleted meanwhile, and then nothing is added.
    this.live(s);
    if (!this.store.addPasskey(s.accountId, done.credential, label, this.now(), this.cfg.maxPasskeys)) throw new AccountError("registrationFailed");
    return this.view(s);
  }

  setPasskeyLabel(s: AccountSession, id: unknown, rawLabel: unknown): AccountView {
    this.live(s);
    const label = checkPasskeyLabel(rawLabel);
    if (typeof id !== "string" || label === null) throw new AccountError("badRequest");
    if (!this.store.setPasskeyLabel(s.accountId, id, label)) throw new AccountError("unknownPasskey");
    return this.view(s);
  }

  /**
   * Removes a passkey (a lost device). The passkey this session was opened with cannot be removed here: the lost one
   * is never the one in use. Sessions opened with the removed passkey end; the last passkey stays.
   * Returns the new view and the handles of the ended sessions.
   */
  removePasskey(s: AccountSession, id: unknown, confirmation: unknown): { view: AccountView; ended: string[] } {
    this.live(s);
    if (typeof id !== "string") throw new AccountError("badRequest");
    this.consume(s, confirmation, "removePasskey", id);
    if (id === s.credentialId) throw new AccountError("currentPasskey");
    const r = this.store.removePasskey(s.accountId, id);
    if (r === "unknown") throw new AccountError("unknownPasskey");
    if (r === "last") throw new AccountError("lastPasskey");
    return { view: this.view(s), ended: this.sessions.revokeCredential(id) };
  }

  // -------------------------------------------------------------------------------------------------------------
  // Room tickets

  ticket(s: AccountSession): RoomTicket {
    this.live(s);
    const t = this.sessions.issueTicket(s, this.now());
    return { ticket: t.ticket, expiresIn: Math.floor(t.expiresInMs / 1000) };
  }

  /** What a WebSocket connection learns from a ticket: the account and its name, as the server knows them. */
  redeemTicket(ticket: string): { accountId: string; displayName: string; sessionRef: string } | null {
    const now = this.now();
    const t = this.sessions.redeemTicket(ticket, now);
    if (!t) return null;
    const a = this.store.account(t.accountId);
    if (!a || a.kind !== "player") return null;
    this.store.touch(a.id, now);
    return { accountId: a.id, displayName: a.displayName, sessionRef: t.sessionRef };
  }

  /** Is the account session behind a connection still alive (not expired, not ended)? One map lookup. */
  sessionAlive(ref: string): boolean {
    return this.sessions.byRef(ref, this.now()) !== null;
  }

  /** The same, and the account still exists (the operator's command can delete it while the server runs). */
  accountUsable(ref: string): boolean {
    const s = this.sessions.byRef(ref, this.now());
    return s !== null && this.accountExists(s.accountId);
  }

  accountExists(accountId: string): boolean {
    return this.store.account(accountId)?.kind === "player";
  }

  // -------------------------------------------------------------------------------------------------------------
  // Ratings

  ratingOf(accountId: string, mode: string, level: Level): Rating & { matches: number } {
    const r = this.store.rating(accountId, mode, level);
    return { mu: r.mu, sigma: r.sigma, matches: r.matches };
  }

  /** The rating of a bot type in a mode; the bot's rating identity is created on first use. */
  botRating(type: string, mode: string, level: Level): Rating & { matches: number } {
    this.store.ensureBot(type, this.now());
    return this.ratingOf(botAccountId(type), mode, level);
  }

  /** The tier shown for a rating, or null where the level is not ranked. */
  tier(r: Rating, matches: number, level: Level): string | null {
    return isRanked(level) ? tierOf(r, matches, this.cfg.tiers) : null;
  }

  /** Books a match this server played. Returns each account's change, or null if the match was booked before. */
  recordMatch(report: MatchReport): Map<string, MatchOutcome> | null {
    const changes = this.store.recordMatch(report);
    if (!changes) return null;
    const out = new Map<string, MatchOutcome>();
    for (const [id, c] of changes) {
      out.set(id, { ...c, tierBefore: this.tier(c.before, c.matchesBefore, report.level), tierAfter: this.tier(c.after, c.matchesAfter, report.level) });
    }
    return out;
  }

  ladder(mode: string, level: Level): Ladder {
    if (!isRanked(level)) throw new AccountError("notFound");
    const rows = this.store.ladder(mode, level, this.cfg.tiers.placementMatches, this.cfg.ladderSize);
    return { mode, entries: rows.map((r, i) => ({ rank: i + 1, name: r.displayName, tier: tierOf(r.rating, r.matches, this.cfg.tiers), matches: r.matches })) };
  }

  // -------------------------------------------------------------------------------------------------------------

  /** Drops what has expired in memory and, once a day, old match history and (if configured) inactive accounts. */
  housekeeping(): { matches: number; accounts: number } {
    const now = this.now();
    this.sessions.sweep(now);
    this.ceremonies.sweep(now);
    this.limiter.sweep(now);
    for (const [key, c] of this.confirmations) if (c.expiresAt <= now) this.confirmations.delete(key);
    const day = Math.floor(now / 86_400_000);
    if (day === this.lastPruneDay) return { matches: 0, accounts: 0 };
    this.lastPruneDay = day;
    return this.store.prune({
      matchDays: this.cfg.matchHistoryDays > 0 ? this.cfg.matchHistoryDays : undefined,
      inactiveDays: this.cfg.inactiveAccountDays > 0 ? this.cfg.inactiveAccountDays : undefined,
      now,
    });
  }
}
