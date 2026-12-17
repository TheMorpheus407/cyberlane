// The account interface of a server: JSON over HTTPS under /api/, next to the WebSocket of the match server.
// These are the shapes both sides share. The session itself is a HttpOnly cookie the page never sees; a WebSocket
// connection proves its account with a one-time ticket in its `hello` (messages.ts).
//
//   GET  /api/info                 -> AccountServerInfo               public. A server without accounts answers
//                                                                     `{accounts: false}` here and 404 elsewhere
//   GET  /api/session              -> SessionStatus                   public; never an error status, so that a
//                                                                     page can ask without a failed request
//   POST /api/register/options     -> CeremonyStart                   starts a registration (no input)
//   POST /api/register/verify      {flow, response} -> AccountView    creates the account, signs in
//   POST /api/login/options        -> CeremonyStart
//   POST /api/login/verify         {flow, response} -> AccountView    signs in (also renews a signed-in session)
//   POST /api/logout               -> {}
//   GET  /api/account              -> AccountView
//   POST /api/account/name         {name} -> AccountView
//   GET  /api/account/export       -> the account's data as a JSON download
//   POST /api/confirm/options      {action, id?} -> CeremonyStart     confirmation of one sensitive action by the
//                                                                     signed-in account (`id`: the passkey to remove)
//   POST /api/confirm/verify       {flow, response} -> Confirmation   only a passkey of that account counts; it
//                                                                     never signs in or switches the account
//   POST /api/account/delete       {confirm: "delete", confirmation} -> {}
//   POST /api/passkeys/options     {confirmation} -> CeremonyStart
//   POST /api/passkeys/verify      {flow, response, label?} -> AccountView
//   POST /api/passkeys/label       {id, label} -> AccountView
//   POST /api/passkeys/remove      {id, confirmation} -> AccountView
//
// The three sensitive actions (adding a passkey, removing one, deleting the account) each need a `confirmation`
// of their own, every time: a token from a passkey ceremony that was started for exactly that action by the same
// session. It works once and for two minutes. Without a good one the answer is `confirmationRequired`.
//   POST /api/ticket               -> RoomTicket
//   GET  /api/account/presets      -> PresetLibrary                   the account's build-order presets (presets.ts)
//   POST /api/account/presets      {library} -> PresetLibrary         replaces them; out of shape or over a limit
//                                                                     is `badRequest`
//   GET  /api/ladder?mode=<id>     -> Ladder                          public, ranked modes only
//
// Every failure is `{error: AccountApiErrorCode}` with a matching HTTP status. Sign-in failures all look the same.

export type AutomationLevelName = "human" | "base" | "noMovement" | "full";

export type AccountApiErrorCode =
  | "badRequest"
  | "origin"
  | "rateLimited"
  | "registrationClosed"
  | "registrationFailed"
  | "authFailed"
  | "notSignedIn"
  | "confirmationRequired"
  | "nameInvalid"
  | "nameTaken"
  | "lastPasskey"
  | "currentPasskey"
  | "unknownPasskey"
  | "passkeyLimit"
  | "notFound"
  | "internal";

export interface AccountApiError {
  error: AccountApiErrorCode;
  /** For `nameInvalid`: which rule the name broke. */
  reason?: "length" | "characters" | "reserved";
  /** For `rateLimited`: seconds until the next attempt. */
  retryAfter?: number;
}

/** A queue a server offers: one per mode, which fixes team size and automation level. */
export interface QueueInfo {
  mode: string;
  level: AutomationLevelName;
  teamSize: number;
  /** True for "full" only: a ladder exists and the tier is shown. Other levels are rated for matchmaking alone. */
  ranked: boolean;
}

/** The actions that need a passkey confirmation of their own, every time. */
export type SensitiveAction = "addPasskey" | "removePasskey" | "deleteAccount";

/** The result of a confirmation ceremony: a token for the one action it was started for. */
export interface Confirmation {
  confirmation: string;
  /** Seconds the confirmation is good for. It works once. */
  expiresIn: number;
}

/** Whether this server keeps accounts and whether the browser is signed in. */
export interface SessionStatus {
  accounts: boolean;
  signedIn: boolean;
}

export interface AccountServerInfo {
  /** True. A server without accounts answers `{accounts: false}` and nothing else. */
  accounts: boolean;
  name: string;
  /** The domain this server's passkeys are bound to. */
  rpId: string;
  registration: "open" | "closed";
  queues: QueueInfo[];
  /** Tier names from lowest to highest, and the name shown before enough matches were played. */
  tiers: string[];
  placementTier: string;
  placementMatches: number;
  nameRules: { min: number; max: number };
  /** The operator's privacy notice and operator identification, if the operator configured them. */
  links: { privacy: string | null; imprint: string | null };
}

/** Options for `navigator.credentials.create` or `.get` in their JSON form, and the handle of this ceremony. */
export interface CeremonyStart {
  flow: string;
  options: Record<string, unknown>;
}

export interface PasskeyView {
  id: string;
  /** The owner's own note, or "". */
  label: string;
  createdOn: string;
  lastUsedOn: string | null;
  /** True for the passkey this session was signed in with. */
  current: boolean;
}

export interface RatingView {
  mode: string;
  level: AutomationLevelName;
  ranked: boolean;
  /** The rough tier; null for levels that are not ranked (their rating only serves matchmaking). */
  tier: string | null;
  matches: number;
  wins: number;
  losses: number;
  draws: number;
}

export interface OwnedItem {
  kind: "character" | "skin" | "item";
  item: string;
  source: "standard" | "grant" | "purchase";
}

export interface HistoryView {
  mode: string;
  level: string;
  map: string;
  ranked: boolean;
  outcome: "finished" | "aborted";
  result: "win" | "loss" | "draw" | "none";
  leftEarly: boolean;
  endedOn: string;
  durationSeconds: number;
}

export interface AccountView {
  displayName: string;
  /** False while the account carries the name the server generated. */
  nameChosen: boolean;
  createdOn: string;
  passkeys: PasskeyView[];
  ratings: RatingView[];
  ownership: OwnedItem[];
  history: HistoryView[];
  /** Seconds until this session ends. */
  session: { expiresIn: number };
  /** True while the account has a single passkey: losing it loses the account, there is no other way back in. */
  singlePasskey: boolean;
}

export interface RoomTicket {
  ticket: string;
  /** Seconds the ticket is good for. It works once. */
  expiresIn: number;
}

export interface Ladder {
  mode: string;
  /** Best first. Tiers only; the numbers behind them are not published. */
  entries: { rank: number; name: string; tier: string; matches: number }[];
}
