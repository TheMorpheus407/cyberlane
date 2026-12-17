// Everything that reads or writes account rows. Synchronous (node:sqlite is), short statements, explicit
// transactions. No IP address, no device description and no session token ever reaches this file.
import { randomBytes } from "node:crypto";
import type { DatabaseSync } from "node:sqlite";
import type { PresetLibrary } from "@cyberlane/protocol";
import { checkPresetLibrary, emptyPresetLibrary } from "@cyberlane/protocol";
import { appendErasure, eraseAccountRows } from "./db.ts";
import { generateName, nameKey } from "./names.ts";
import type { Level, Outcome, RatedSeat, Rating, RatingConfig, SeatUpdate } from "./rating.ts";
import { conservative, DEFAULT_RATING, initialRating, mergeByKey, rateAbort, rateMatch } from "./rating.ts";

const DAY_MS = 86_400_000;

export function dayOf(ms: number): number {
  return Math.floor(ms / DAY_MS);
}

function isoDay(day: number | null): string | null {
  return day === null ? null : new Date(day * DAY_MS).toISOString().slice(0, 10);
}

function isoTime(seconds: number): string {
  return new Date(seconds * 1000).toISOString();
}

export interface AccountRow {
  id: string;
  kind: "player" | "bot";
  displayName: string;
  nameChosen: boolean;
  createdDay: number;
  lastSeenDay: number;
}

export interface PasskeyRow {
  credentialId: string;
  accountId: string;
  publicKey: Uint8Array;
  counter: number;
  label: string;
  createdAt: number;
  lastUsedDay: number | null;
}

export interface RatingRow extends Rating {
  mode: string;
  level: Level;
  matches: number;
  wins: number;
  losses: number;
  draws: number;
}

export interface EntitlementRow {
  kind: "character" | "skin" | "item";
  item: string;
  source: "standard" | "grant" | "purchase";
  receiptId: string | null;
  acquiredDay: number;
  revokedAt: number | null;
}

export interface MatchSeatReport {
  seat: number;
  team: "A" | "B";
  /** Account id of the player, or the bot's account id (`bot:<type>`). */
  accountId: string;
  isBot: boolean;
  left: boolean;
  /**
   * The rating the seat was matched with, taken when the match was made. It is used only if the account no longer
   * exists when the match is booked (deleted during the match): the others are then still rated on the match as it
   * was made, and nothing is written for the account that is gone.
   */
  rating?: Rating;
}

export interface MatchReport {
  /** Unique per match; a second report with the same id changes nothing. */
  id: string;
  mode: string;
  level: Level;
  map: string;
  ranked: boolean;
  outcome: "finished" | "aborted";
  winner: "A" | "B" | "draw" | null;
  endedAt: number;
  durationSeconds: number;
  seats: MatchSeatReport[];
}

export interface RatingChange {
  before: Rating;
  after: Rating;
  matchesBefore: number;
  matchesAfter: number;
  result: Outcome | "none";
  left: boolean;
}

export interface HistoryEntry {
  id: string;
  mode: string;
  level: string;
  map: string;
  ranked: boolean;
  outcome: "finished" | "aborted";
  result: Outcome | "none";
  leftEarly: boolean;
  endedAt: number;
  durationSeconds: number;
}

export function botAccountId(type: string): string {
  return `bot:${type}`;
}

/** A fresh account id: 16 random bytes. It doubles as the WebAuthn user handle. */
export function newAccountId(): string {
  return randomBytes(16).toString("base64url");
}

export class AccountStore {
  readonly db: DatabaseSync;
  private readonly ratingCfg: RatingConfig;
  /** File the erasures are journalled to, or null (in-memory databases). */
  private readonly journal: string | null;

  constructor(db: DatabaseSync, options: { rating?: RatingConfig; erasureJournal?: string | null } = {}) {
    this.db = db;
    this.ratingCfg = options.rating ?? DEFAULT_RATING;
    this.journal = options.erasureJournal ?? null;
  }

  private tx<T>(fn: () => T): T {
    this.db.exec("BEGIN IMMEDIATE");
    try {
      const r = fn();
      this.db.exec("COMMIT");
      return r;
    } catch (err) {
      this.db.exec("ROLLBACK");
      throw err;
    }
  }

  // -------------------------------------------------------------------------------------------------------------
  // Accounts and names

  private nameTaken(key: string): boolean {
    return this.db.prepare("SELECT 1 FROM account WHERE name_key = ?").get(key) !== undefined;
  }

  /** A generated name nobody carries yet. */
  freeGeneratedName(): string {
    for (let i = 0; i < 50; i++) {
      const name = generateName();
      if (!this.nameTaken(nameKey(name))) return name;
    }
    // Twenty by twenty words and ten thousand numbers: this happens only if the table is nearly full of them.
    return `Operative${randomBytes(4).toString("hex").slice(0, 7)}`;
  }

  /** Creates a player account with its first passkey and the standard characters, as one transaction. */
  createAccount(input: { id: string; displayName: string; passkey: { credentialId: string; publicKey: Uint8Array; counter: number }; standardCharacters: readonly string[]; now: number }): AccountRow {
    return this.tx(() => {
      let name = input.displayName;
      if (this.nameTaken(nameKey(name))) name = this.freeGeneratedName();
      const day = dayOf(input.now);
      this.db.prepare("INSERT INTO account (id, kind, display_name, name_key, name_chosen, created_day, last_seen_day) VALUES (?, 'player', ?, ?, 0, ?, ?)").run(input.id, name, nameKey(name), day, day);
      this.insertPasskey(input.id, input.passkey, "", input.now);
      this.grantStandardRows(input.id, input.standardCharacters, input.now);
      return { id: input.id, kind: "player" as const, displayName: name, nameChosen: false, createdDay: day, lastSeenDay: day };
    });
  }

  /** The rating identity of a bot type. Bots have no passkey and cannot sign in. */
  ensureBot(type: string, now: number): string {
    const id = botAccountId(type);
    const day = dayOf(now);
    this.db.prepare("INSERT OR IGNORE INTO account (id, kind, display_name, name_key, name_chosen, created_day, last_seen_day) VALUES (?, 'bot', ?, ?, 1, ?, ?)").run(id, `${type} bot`, `bot:${type}`, day, day);
    return id;
  }

  account(id: string): AccountRow | null {
    const r = this.db.prepare("SELECT id, kind, display_name, name_chosen, created_day, last_seen_day FROM account WHERE id = ?").get(id) as
      | { id: string; kind: "player" | "bot"; display_name: string; name_chosen: number; created_day: number; last_seen_day: number }
      | undefined;
    if (!r) return null;
    return { id: r.id, kind: r.kind, displayName: r.display_name, nameChosen: r.name_chosen === 1, createdDay: r.created_day, lastSeenDay: r.last_seen_day };
  }

  touch(id: string, now: number): void {
    this.db.prepare("UPDATE account SET last_seen_day = ? WHERE id = ? AND last_seen_day < ?").run(dayOf(now), id, dayOf(now));
  }

  /** Sets a checked name. Returns false if another account carries it. */
  setDisplayName(id: string, name: string, key: string): boolean {
    return this.tx(() => {
      const holder = this.db.prepare("SELECT id FROM account WHERE name_key = ?").get(key) as { id: string } | undefined;
      if (holder && holder.id !== id) return false;
      this.db.prepare("UPDATE account SET display_name = ?, name_key = ?, name_chosen = 1 WHERE id = ? AND kind = 'player'").run(name, key, id);
      return true;
    });
  }

  /** Replaces a name with a generated one (the operator's answer to an offensive name). */
  resetDisplayName(id: string): string | null {
    return this.tx(() => {
      const name = this.freeGeneratedName();
      const r = this.db.prepare("UPDATE account SET display_name = ?, name_key = ?, name_chosen = 0 WHERE id = ? AND kind = 'player'").run(name, nameKey(name), id);
      return Number(r.changes) > 0 ? name : null;
    });
  }

  // -------------------------------------------------------------------------------------------------------------
  // Passkeys

  private insertPasskey(accountId: string, p: { credentialId: string; publicKey: Uint8Array; counter: number }, label: string, now: number): void {
    this.db.prepare("INSERT INTO passkey (credential_id, account_id, public_key, counter, label, created_at, last_used_day) VALUES (?, ?, ?, ?, ?, ?, ?)").run(p.credentialId, accountId, p.publicKey, p.counter, label, Math.floor(now / 1000), dayOf(now));
  }

  /** Adds a further passkey. Returns false if this credential is already registered (to anyone) or the limit is reached. */
  addPasskey(accountId: string, p: { credentialId: string; publicKey: Uint8Array; counter: number }, label: string, now: number, max: number): boolean {
    return this.tx(() => {
      if (this.db.prepare("SELECT 1 FROM passkey WHERE credential_id = ?").get(p.credentialId)) return false;
      const n = (this.db.prepare("SELECT COUNT(*) AS n FROM passkey WHERE account_id = ?").get(accountId) as { n: number }).n;
      if (n >= max) return false;
      this.insertPasskey(accountId, p, label, now);
      return true;
    });
  }

  passkey(credentialId: string): PasskeyRow | null {
    const r = this.db.prepare("SELECT credential_id, account_id, public_key, counter, label, created_at, last_used_day FROM passkey WHERE credential_id = ?").get(credentialId) as
      | { credential_id: string; account_id: string; public_key: Uint8Array; counter: number; label: string; created_at: number; last_used_day: number | null }
      | undefined;
    if (!r) return null;
    return { credentialId: r.credential_id, accountId: r.account_id, publicKey: new Uint8Array(r.public_key), counter: r.counter, label: r.label, createdAt: r.created_at, lastUsedDay: r.last_used_day };
  }

  passkeys(accountId: string): PasskeyRow[] {
    const rows = this.db.prepare("SELECT credential_id FROM passkey WHERE account_id = ? ORDER BY created_at, credential_id").all(accountId) as { credential_id: string }[];
    return rows.map((r) => this.passkey(r.credential_id)).filter((p): p is PasskeyRow => p !== null);
  }

  /**
   * The last step of a sign-in, after the signature was verified. The verification ran against the counter read
   * before it started, and other verifications of the same passkey may have finished meanwhile. So the passkey is
   * read again here and the new counter is accepted only against what is stored now, in one transaction:
   *   - the passkey must still exist and still belong to the account (it may have been removed meanwhile);
   *   - if either counter is above zero, the new one must be greater than the stored one. Two answers with the same
   *     counter (an authenticator and its clone) therefore cannot both sign in, however their verifications
   *     overlap, and the stored counter never moves backwards. Passkeys that always report zero stay accepted.
   * Returns false if the sign-in must be refused.
   */
  commitAuthentication(credentialId: string, accountId: string, counter: number, now: number): boolean {
    return this.tx(() => {
      const row = this.db.prepare("SELECT p.counter FROM passkey p JOIN account a ON a.id = p.account_id WHERE p.credential_id = ? AND p.account_id = ? AND a.kind = 'player'").get(credentialId, accountId) as
        | { counter: number }
        | undefined;
      if (!row) return false;
      if ((counter > 0 || row.counter > 0) && counter <= row.counter) return false;
      this.db.prepare("UPDATE passkey SET counter = ?, last_used_day = ? WHERE credential_id = ? AND account_id = ?").run(counter, dayOf(now), credentialId, accountId);
      return true;
    });
  }

  setPasskeyLabel(accountId: string, credentialId: string, label: string): boolean {
    const r = this.db.prepare("UPDATE passkey SET label = ? WHERE credential_id = ? AND account_id = ?").run(label, credentialId, accountId);
    return Number(r.changes) > 0;
  }

  /** Removes a passkey of the account. The last one stays: an account without a passkey could never be opened again. */
  removePasskey(accountId: string, credentialId: string): "removed" | "last" | "unknown" {
    return this.tx(() => {
      const own = this.db.prepare("SELECT 1 FROM passkey WHERE credential_id = ? AND account_id = ?").get(credentialId, accountId);
      if (!own) return "unknown";
      const n = (this.db.prepare("SELECT COUNT(*) AS n FROM passkey WHERE account_id = ?").get(accountId) as { n: number }).n;
      if (n <= 1) return "last";
      this.db.prepare("DELETE FROM passkey WHERE credential_id = ? AND account_id = ?").run(credentialId, accountId);
      return "removed";
    });
  }

  // -------------------------------------------------------------------------------------------------------------
  // Ownership

  private grantStandardRows(accountId: string, characters: readonly string[], now: number): void {
    const stmt = this.db.prepare("INSERT OR IGNORE INTO entitlement (account_id, kind, item, source, acquired_day) VALUES (?, 'character', ?, 'standard', ?)");
    for (const c of characters) stmt.run(accountId, c, dayOf(now));
  }

  /** Gives the account every standard character it does not have yet (the standard set may grow). */
  grantStandard(accountId: string, characters: readonly string[], now: number): void {
    this.tx(() => this.grantStandardRows(accountId, characters, now));
  }

  /** An entry given by the operator, without a purchase. */
  grant(accountId: string, kind: EntitlementRow["kind"], item: string, now: number): boolean {
    const r = this.db.prepare("INSERT OR IGNORE INTO entitlement (account_id, kind, item, source, acquired_day) VALUES (?, ?, ?, 'grant', ?)").run(accountId, kind, item, dayOf(now));
    return Number(r.changes) > 0;
  }

  /**
   * A purchase: the receipt and what it bought, in one transaction. Not wired to any payment provider yet; it exists
   * so that the tables are proven to carry a purchase (and a test holds that).
   */
  recordPurchase(input: { receiptId: string; accountId: string; provider: string; providerRef: string; amountMinor: number; currency: string; items: { kind: EntitlementRow["kind"]; item: string }[]; detail?: unknown; now: number }): void {
    this.tx(() => {
      this.db
        .prepare("INSERT INTO receipt (id, account_id, provider, provider_ref, status, amount_minor, currency, created_at, detail) VALUES (?, ?, ?, ?, 'paid', ?, ?, ?, ?)")
        .run(input.receiptId, input.accountId, input.provider, input.providerRef, input.amountMinor, input.currency, Math.floor(input.now / 1000), JSON.stringify(input.detail ?? {}));
      const stmt = this.db.prepare("INSERT INTO entitlement (account_id, kind, item, source, receipt_id, acquired_day) VALUES (?, ?, ?, 'purchase', ?, ?)");
      for (const it of input.items) stmt.run(input.accountId, it.kind, it.item, input.receiptId, dayOf(input.now));
    });
  }

  entitlements(accountId: string): EntitlementRow[] {
    const rows = this.db.prepare("SELECT kind, item, source, receipt_id, acquired_day, revoked_at FROM entitlement WHERE account_id = ? ORDER BY kind, item").all(accountId) as {
      kind: EntitlementRow["kind"];
      item: string;
      source: EntitlementRow["source"];
      receipt_id: string | null;
      acquired_day: number;
      revoked_at: number | null;
    }[];
    return rows.map((r) => ({ kind: r.kind, item: r.item, source: r.source, receiptId: r.receipt_id, acquiredDay: r.acquired_day, revokedAt: r.revoked_at }));
  }

  // -------------------------------------------------------------------------------------------------------------
  // Ratings and matches

  rating(accountId: string, mode: string, level: Level): RatingRow {
    const r = this.db.prepare("SELECT mu, sigma, matches, wins, losses, draws FROM rating WHERE account_id = ? AND mode = ? AND level = ?").get(accountId, mode, level) as
      | { mu: number; sigma: number; matches: number; wins: number; losses: number; draws: number }
      | undefined;
    if (!r) return { ...initialRating(this.ratingCfg), mode, level, matches: 0, wins: 0, losses: 0, draws: 0 };
    return { ...r, mode, level };
  }

  ratings(accountId: string): RatingRow[] {
    return this.db.prepare("SELECT mode, level, mu, sigma, matches, wins, losses, draws FROM rating WHERE account_id = ? ORDER BY mode, level").all(accountId) as unknown as RatingRow[];
  }

  /**
   * Books a match the server played: the history rows and the new ratings, as one transaction. Returns the change per
   * account, or null if this match id was booked before (a retry changes nothing).
   */
  recordMatch(report: MatchReport): Map<string, RatingChange> | null {
    return this.tx(() => {
      if (this.db.prepare("SELECT 1 FROM match WHERE id = ?").get(report.id)) return null;
      const current = new Map<string, RatingRow>();
      // Accounts that were deleted since the match was made. They still count as members of their team for the
      // others' ratings (with the rating they were matched with), but nothing is written for them: no rating row,
      // no link and no numbers in the history. An erased account is never brought back by a booking.
      const gone = new Set<string>();
      for (const s of report.seats) {
        if (current.has(s.accountId)) continue;
        if (this.account(s.accountId)) {
          current.set(s.accountId, this.rating(s.accountId, report.mode, report.level));
        } else {
          gone.add(s.accountId);
          current.set(s.accountId, { ...(s.rating ?? initialRating(this.ratingCfg)), mode: report.mode, level: report.level, matches: 0, wins: 0, losses: 0, draws: 0 });
        }
      }
      const seats: RatedSeat<string>[] = report.seats.map((s) => {
        const r = current.get(s.accountId) as RatingRow;
        return { key: s.accountId, team: s.team === "A" ? 0 : 1, rating: { mu: r.mu, sigma: r.sigma }, left: s.left };
      });
      let updates: SeatUpdate<string>[];
      if (report.outcome === "finished" && report.winner !== null) {
        updates = rateMatch(seats, report.winner === "draw" ? "draw" : report.winner === "A" ? 0 : 1, this.ratingCfg);
      } else {
        updates = rateAbort(seats, this.ratingCfg);
      }
      const merged = mergeByKey(updates);
      const changes = new Map<string, RatingChange>();
      const day = dayOf(report.endedAt);
      const upsert = this.db.prepare(
        `INSERT INTO rating (account_id, mode, level, mu, sigma, matches, wins, losses, draws, updated_day) VALUES (?, ?, ?, ?, ?, 1, ?, ?, ?, ?)
         ON CONFLICT (account_id, mode, level) DO UPDATE SET mu = excluded.mu, sigma = excluded.sigma, matches = matches + 1,
           wins = wins + excluded.wins, losses = losses + excluded.losses, draws = draws + excluded.draws, updated_day = excluded.updated_day`,
      );
      for (const [accountId, m] of merged) {
        if (gone.has(accountId)) continue;
        const row = current.get(accountId) as RatingRow;
        const count = (o: Outcome): number => m.results.filter((x) => x === o).length;
        upsert.run(accountId, report.mode, report.level, m.after.mu, m.after.sigma, count("win"), count("loss"), count("draw"), day);
        changes.set(accountId, { before: m.before, after: m.after, matchesBefore: row.matches, matchesAfter: row.matches + 1, result: m.results[0], left: m.left });
      }
      for (const [accountId, row] of current) {
        if (!changes.has(accountId) && !gone.has(accountId)) changes.set(accountId, { before: row, after: row, matchesBefore: row.matches, matchesAfter: row.matches, result: "none", left: false });
      }
      this.db
        .prepare("INSERT INTO match (id, mode, level, map, ranked, outcome, winner, ended_at, duration_s) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)")
        .run(report.id, report.mode, report.level, report.map, report.ranked ? 1 : 0, report.outcome, report.winner, Math.floor(report.endedAt / 1000), Math.round(report.durationSeconds));
      const seatStmt = this.db.prepare("INSERT INTO match_player (match_id, seat, team, account_id, is_bot, result, left_early, mu_before, sigma_before, mu_after, sigma_after) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
      report.seats.forEach((s, i) => {
        const u = updates.find((x) => x.key === s.accountId && x.team === (s.team === "A" ? 0 : 1) && x.before === seats[i].rating) ?? null;
        const before = seats[i].rating;
        const after = merged.get(s.accountId)?.after ?? before;
        if (gone.has(s.accountId)) {
          seatStmt.run(report.id, s.seat, s.team, null, s.isBot ? 1 : 0, u ? u.result : "none", s.left ? 1 : 0, null, null, null, null);
          return;
        }
        seatStmt.run(report.id, s.seat, s.team, s.accountId, s.isBot ? 1 : 0, u ? u.result : "none", s.left ? 1 : 0, before.mu, before.sigma, after.mu, after.sigma);
      });
      return changes;
    });
  }

  // -------------------------------------------------------------------------------------------------------------
  // Build-order presets

  /** The account's preset library as stored, or null if it never saved one. */
  presetLibrary(accountId: string): PresetLibrary | null {
    const row = this.db.prepare("SELECT data FROM preset_library WHERE account_id = ?").get(accountId) as { data: string } | undefined;
    return row ? checkPresetLibrary(JSON.parse(row.data)) : null;
  }

  setPresetLibrary(accountId: string, library: PresetLibrary, now: number): void {
    this.db
      .prepare("INSERT INTO preset_library (account_id, data, updated_at) VALUES (?, ?, ?) ON CONFLICT (account_id) DO UPDATE SET data = excluded.data, updated_at = excluded.updated_at")
      .run(accountId, JSON.stringify(library), Math.floor(now / 1000));
  }

  history(accountId: string, limit: number): HistoryEntry[] {
    const rows = this.db
      .prepare(
        `SELECT m.id, m.mode, m.level, m.map, m.ranked, m.outcome, m.ended_at, m.duration_s, p.result, p.left_early
         FROM match_player p JOIN match m ON m.id = p.match_id WHERE p.account_id = ? ORDER BY m.ended_at DESC, m.id LIMIT ?`,
      )
      .all(accountId, limit) as { id: string; mode: string; level: string; map: string; ranked: number; outcome: "finished" | "aborted"; ended_at: number; duration_s: number; result: Outcome | "none"; left_early: number }[];
    return rows.map((r) => ({ id: r.id, mode: r.mode, level: r.level, map: r.map, ranked: r.ranked === 1, outcome: r.outcome, result: r.result, leftEarly: r.left_early === 1, endedAt: r.ended_at, durationSeconds: r.duration_s }));
  }

  /** The ladder of a mode: placed player accounts ordered by their cautious estimate. Bots are not listed. */
  ladder(mode: string, level: Level, minMatches: number, limit: number): { displayName: string; rating: Rating; matches: number }[] {
    const rows = this.db
      .prepare(
        `SELECT a.display_name, r.mu, r.sigma, r.matches FROM rating r JOIN account a ON a.id = r.account_id
         WHERE r.mode = ? AND r.level = ? AND a.kind = 'player' AND r.matches >= ? ORDER BY (r.mu - 2 * r.sigma) DESC, a.display_name LIMIT ?`,
      )
      .all(mode, level, minMatches, limit) as { display_name: string; mu: number; sigma: number; matches: number }[];
    return rows.map((r) => ({ displayName: r.display_name, rating: { mu: r.mu, sigma: r.sigma }, matches: r.matches })).sort((a, b) => conservative(b.rating) - conservative(a.rating));
  }

  // -------------------------------------------------------------------------------------------------------------
  // Rights of the person: a copy of everything, and deletion

  /** Everything the database holds about the account, in a readable form. */
  exportAccount(accountId: string, serverName: string, now: number): Record<string, unknown> | null {
    const a = this.account(accountId);
    if (!a || a.kind !== "player") return null;
    const matches = this.db
      .prepare(
        `SELECT m.id, m.mode, m.level, m.map, m.ranked, m.outcome, m.winner, m.ended_at, m.duration_s,
                p.seat, p.team, p.result, p.left_early, p.mu_before, p.sigma_before, p.mu_after, p.sigma_after
         FROM match_player p JOIN match m ON m.id = p.match_id WHERE p.account_id = ? ORDER BY m.ended_at, m.id`,
      )
      .all(accountId) as Record<string, number | string | null>[];
    const receipts = this.db.prepare("SELECT id, provider, provider_ref, status, amount_minor, currency, created_at, detail FROM receipt WHERE account_id = ? ORDER BY created_at").all(accountId) as Record<string, number | string>[];
    return {
      format: "cyberlane-account-export/1",
      server: serverName,
      exportedAt: new Date(now).toISOString(),
      account: { id: a.id, displayName: a.displayName, displayNameChosenByYou: a.nameChosen, createdOn: isoDay(a.createdDay), lastSeenOn: isoDay(a.lastSeenDay) },
      passkeys: this.passkeys(accountId).map((p) => ({
        credentialId: p.credentialId,
        publicKey: Buffer.from(p.publicKey).toString("base64url"),
        signatureCounter: p.counter,
        label: p.label,
        createdAt: isoTime(p.createdAt),
        lastUsedOn: isoDay(p.lastUsedDay),
      })),
      ratings: this.ratings(accountId).map((r) => ({ mode: r.mode, automationLevel: r.level, mean: r.mu, uncertainty: r.sigma, matches: r.matches, wins: r.wins, losses: r.losses, draws: r.draws })),
      ownership: this.entitlements(accountId).map((e) => ({ kind: e.kind, item: e.item, source: e.source, receipt: e.receiptId, acquiredOn: isoDay(e.acquiredDay), revokedAt: e.revokedAt === null ? null : isoTime(e.revokedAt) })),
      buildPresets: this.presetLibrary(accountId) ?? emptyPresetLibrary(),
      receipts: receipts.map((r) => ({ id: r.id, provider: r.provider, providerReference: r.provider_ref, status: r.status, amountMinor: r.amount_minor, currency: r.currency, createdAt: isoTime(Number(r.created_at)), detail: JSON.parse(String(r.detail)) as unknown })),
      matches: matches.map((m) => ({
        id: m.id,
        mode: m.mode,
        automationLevel: m.level,
        map: m.map,
        ranked: m.ranked === 1,
        outcome: m.outcome,
        winner: m.winner,
        endedAt: isoTime(Number(m.ended_at)),
        durationSeconds: m.duration_s,
        yourSeat: m.seat,
        yourTeam: m.team,
        yourResult: m.result,
        youLeftEarly: m.left_early === 1,
        ratingBefore: { mean: m.mu_before, uncertainty: m.sigma_before },
        ratingAfter: { mean: m.mu_after, uncertainty: m.sigma_after },
      })),
      notStored: "This server stores no e-mail address, no password, no real name, no IP address and no description of your devices. Sessions exist only in the server's memory.",
    };
  }

  /**
   * Deletes the account: passkeys, name, ratings and ownership entries go; its seats in other players' match rows
   * lose the link and the rating numbers; receipts lose the link. The erasure is journalled first, so that a later
   * restore of an older backup deletes the account again.
   */
  deleteAccount(accountId: string, now: number): boolean {
    const a = this.account(accountId);
    if (!a || a.kind !== "player") return false;
    if (this.journal) appendErasure(this.journal, accountId, now);
    return this.tx(() => eraseAccountRows(this.db, accountId));
  }

  // -------------------------------------------------------------------------------------------------------------
  // Housekeeping

  /** Removes match history older than `matchDays` and, if asked, player accounts not seen for `inactiveDays`. */
  prune(options: { matchDays?: number; inactiveDays?: number; now: number }): { matches: number; accounts: number } {
    let matches = 0;
    let accounts = 0;
    if (options.matchDays !== undefined) {
      const cutoff = Math.floor(options.now / 1000) - options.matchDays * 86400;
      matches = Number(this.db.prepare("DELETE FROM match WHERE ended_at < ?").run(cutoff).changes);
    }
    if (options.inactiveDays !== undefined) {
      const cutoff = dayOf(options.now) - options.inactiveDays;
      const ids = this.db.prepare("SELECT id FROM account WHERE kind = 'player' AND last_seen_day < ?").all(cutoff) as { id: string }[];
      for (const { id } of ids) if (this.deleteAccount(id, options.now)) accounts++;
    }
    return { matches, accounts };
  }

  stats(): { accounts: number; bots: number; passkeys: number; matches: number; schema: number } {
    const n = (sql: string): number => (this.db.prepare(sql).get() as { n: number }).n;
    return {
      accounts: n("SELECT COUNT(*) AS n FROM account WHERE kind = 'player'"),
      bots: n("SELECT COUNT(*) AS n FROM account WHERE kind = 'bot'"),
      passkeys: n("SELECT COUNT(*) AS n FROM passkey"),
      matches: n("SELECT COUNT(*) AS n FROM match"),
      schema: n("SELECT MAX(version) AS n FROM schema_migration"),
    };
  }
}
