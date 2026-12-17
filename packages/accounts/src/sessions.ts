// Sessions and room tickets. Both live only in this process's memory: a restart signs everybody out, nothing about a
// session is ever written to disk, and a token from one server means nothing to another.
//
//   session token  32 random bytes, handed to the browser in a HttpOnly cookie after a passkey ceremony. Short-lived
//                  (hours). The map is keyed by the token's SHA-256, so the token itself is not kept anywhere.
//   room ticket    32 random bytes, valid for seconds and for one use. The page asks for one with its session cookie
//                  and sends it in the first message of a WebSocket connection. The cookie never travels in a
//                  message and no token ever travels in an address.
import { createHash, randomBytes } from "node:crypto";

export interface AccountSession {
  /** Internal handle of the session (not the token): lets the server close what belongs to it. */
  ref: string;
  accountId: string;
  /** The passkey this session was opened with. */
  credentialId: string;
  createdAt: number;
  expiresAt: number;
}

/** Why a session ended: its time ran out, a newer session took its place (a cap), or it was ended on purpose. */
export type SessionEnd = "expired" | "evicted" | "revoked";

export interface SessionConfig {
  sessionTtlMs: number;
  ticketTtlMs: number;
  maxSessionsPerAccount: number;
  maxSessions: number;
}

export const DEFAULT_SESSIONS: SessionConfig = {
  sessionTtlMs: 12 * 3600_000,
  ticketTtlMs: 60_000,
  maxSessionsPerAccount: 8,
  maxSessions: 50_000,
};

function digest(token: string): string {
  return createHash("sha256").update(token).digest("base64url");
}

function newToken(): string {
  return randomBytes(32).toString("base64url");
}

export class SessionStore {
  /** By the SHA-256 of the token. */
  private readonly sessions = new Map<string, AccountSession>();
  /** The same sessions by their handle, and the key each one is stored under. */
  private readonly refs = new Map<string, { key: string; session: AccountSession }>();
  private readonly tickets = new Map<string, { sessionRef: string; accountId: string; expiresAt: number }>();
  private readonly cfg: SessionConfig;

  /** Told about every session that ends, for whatever reason, so that nothing opened with it outlives it. */
  private readonly onEnd: ((session: AccountSession, reason: SessionEnd) => void) | null;

  constructor(cfg: SessionConfig = DEFAULT_SESSIONS, onEnd: ((session: AccountSession, reason: SessionEnd) => void) | null = null) {
    this.cfg = cfg;
    this.onEnd = onEnd;
  }

  get size(): number {
    return this.sessions.size;
  }

  /**
   * The one place a session ends. Whether it ran out of time, was pushed out by a newer one or was revoked: its
   * tickets go with it and the owner of the store is told.
   */
  private drop(key: string, reason: SessionEnd): AccountSession | null {
    const s = this.sessions.get(key);
    if (!s) return null;
    this.sessions.delete(key);
    this.refs.delete(s.ref);
    for (const [k, t] of this.tickets) if (t.sessionRef === s.ref) this.tickets.delete(k);
    this.onEnd?.(s, reason);
    return s;
  }

  /**
   * Is this very object still a session? A request may hold a session object it looked up earlier; after a
   * sign-out, an eviction or the expiry that object is no longer in the store, and this says so.
   */
  isLive(s: AccountSession, now: number): boolean {
    return this.refs.get(s.ref)?.session === s && s.expiresAt > now;
  }

  /** Opens a session and returns its token. The only moment the token exists on the server. */
  create(accountId: string, credentialId: string, now: number): { token: string; session: AccountSession } {
    this.sweep(now);
    const own = Array.from(this.sessions.entries()).filter(([, s]) => s.accountId === accountId);
    own.sort((a, b) => a[1].createdAt - b[1].createdAt);
    while (own.length >= this.cfg.maxSessionsPerAccount) {
      const [key] = own.shift() as [string, AccountSession];
      this.drop(key, "evicted");
    }
    if (this.sessions.size >= this.cfg.maxSessions) {
      // Full: the oldest session of anyone goes. Maps keep insertion order.
      const first = this.sessions.keys().next();
      if (!first.done) this.drop(first.value, "evicted");
    }
    const token = newToken();
    const key = digest(token);
    const session: AccountSession = { ref: randomBytes(9).toString("base64url"), accountId, credentialId, createdAt: now, expiresAt: now + this.cfg.sessionTtlMs };
    this.sessions.set(key, session);
    this.refs.set(session.ref, { key, session });
    return { token, session };
  }

  get(token: string | null | undefined, now: number): AccountSession | null {
    if (!token || token.length > 128) return null;
    const key = digest(token);
    const s = this.sessions.get(key);
    if (!s) return null;
    if (s.expiresAt <= now) {
      this.drop(key, "expired");
      return null;
    }
    return s;
  }

  byRef(ref: string, now: number): AccountSession | null {
    const entry = this.refs.get(ref);
    if (!entry) return null;
    return entry.session.expiresAt > now ? entry.session : null;
  }

  revoke(token: string): AccountSession | null {
    return this.drop(digest(token), "revoked");
  }

  /** Ends every session of an account (deletion). Returns the handles of what was ended. */
  revokeAccount(accountId: string, exceptRef?: string): string[] {
    const refs: string[] = [];
    for (const [key, s] of this.sessions) {
      if (s.accountId !== accountId || s.ref === exceptRef) continue;
      this.drop(key, "revoked");
      refs.push(s.ref);
    }
    for (const [key, t] of this.tickets) if (t.accountId === accountId && t.sessionRef !== exceptRef) this.tickets.delete(key);
    return refs;
  }

  /** Ends the sessions that were opened with a passkey that has just been removed. */
  revokeCredential(credentialId: string): string[] {
    const refs: string[] = [];
    for (const [key, s] of this.sessions) {
      if (s.credentialId !== credentialId) continue;
      this.drop(key, "revoked");
      refs.push(s.ref);
    }
    return refs;
  }

  issueTicket(session: AccountSession, now: number): { ticket: string; expiresInMs: number } {
    this.sweep(now);
    const ticket = newToken();
    this.tickets.set(digest(ticket), { sessionRef: session.ref, accountId: session.accountId, expiresAt: Math.min(now + this.cfg.ticketTtlMs, session.expiresAt) });
    return { ticket, expiresInMs: this.cfg.ticketTtlMs };
  }

  /** A ticket works once. It is gone after this call whether it was good or not. */
  redeemTicket(ticket: string, now: number): { accountId: string; sessionRef: string; sessionExpiresAt: number } | null {
    if (!ticket || ticket.length > 128) return null;
    const key = digest(ticket);
    const t = this.tickets.get(key);
    if (!t) return null;
    this.tickets.delete(key);
    if (t.expiresAt <= now) return null;
    const s = this.byRef(t.sessionRef, now);
    if (!s) return null;
    return { accountId: t.accountId, sessionRef: t.sessionRef, sessionExpiresAt: s.expiresAt };
  }

  sweep(now: number): void {
    for (const [key, s] of this.sessions) if (s.expiresAt <= now) this.drop(key, "expired");
    for (const [key, t] of this.tickets) if (t.expiresAt <= now) this.tickets.delete(key);
  }
}
