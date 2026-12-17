// Anonymous passkey accounts, ownership records, ratings and matchmaking for one Cyberlane server.
export type { AccountsConfig, AccountsOptions } from "./config.ts";
export { checkLink, checkOrigins, resolveConfig, sessionCookieName, sessionCookieSecure, STANDARD_CHARACTERS } from "./config.ts";
export type { BackupInfo, Migration, OpenOptions, RestoreInfo } from "./db.ts";
export {
  appendErasure,
  backupDatabase,
  erasureHash,
  erasureJournalPath,
  inspectBackup,
  migrate,
  MIGRATIONS,
  openDatabase,
  pruneErasures,
  replayErasures,
  restoreDatabase,
  SCHEMA_VERSION,
  schemaVersion,
} from "./db.ts";
export type { LimitConfig, LimitName, LimitRule } from "./limiter.ts";
export { addressGroup, DEFAULT_LIMITS, RateLimiter } from "./limiter.ts";
export type { BotCandidate, MatchmakingConfig, ProposedMatch, ProposedSeat, QueueTicket, TicketMember } from "./matchmaking.ts";
export { DEFAULT_MATCHMAKING, findMatches, searchWindow, ticketStrength } from "./matchmaking.ts";
export type { NameCheck } from "./names.ts";
export { checkDisplayName, checkPasskeyLabel, generateName, NAME_MAX_LENGTH, NAME_MIN_LENGTH, nameKey } from "./names.ts";
export type { CeremonyFailure, CeremonyPurpose, NewCredential, StoredCredential } from "./passkeys.ts";
export { CeremonyError, Ceremonies } from "./passkeys.ts";
export type { Level, Outcome, RatedSeat, Rating, RatingConfig, SeatUpdate, TierConfig } from "./rating.ts";
export {
  conservative,
  DEFAULT_RATING,
  DEFAULT_TIERS,
  initialRating,
  isRanked,
  levelOfMode,
  LEVELS,
  mergeByKey,
  rateAbort,
  rateMatch,
  rateTeams,
  tierOf,
  winProbability,
} from "./rating.ts";
export type { MatchOutcome, SignedIn } from "./service.ts";
export { AccountError, AccountService } from "./service.ts";
export type { AccountSession, SessionConfig, SessionEnd } from "./sessions.ts";
export { DEFAULT_SESSIONS, SessionStore } from "./sessions.ts";
export type { AccountRow, EntitlementRow, HistoryEntry, MatchReport, MatchSeatReport, PasskeyRow, RatingChange, RatingRow } from "./store.ts";
export { AccountStore, botAccountId, dayOf, newAccountId } from "./store.ts";
