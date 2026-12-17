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
#pragma once

#include <string>

#include "base/base.h"

namespace cl::protocol {

CL_ENUM(AutomationLevelName, human, base_, noMovement, full);

CL_ENUM(AccountApiErrorCode, badRequest, origin, rateLimited, registrationClosed, registrationFailed, authFailed, notSignedIn, confirmationRequired,
        nameInvalid, nameTaken, lastPasskey, currentPasskey, unknownPasskey, passkeyLimit, notFound, internal);

CL_ENUM(AccountApiErrorReason, length, characters, reserved);

struct AccountApiError {
  AccountApiErrorCode error;
  /** For `nameInvalid`: which rule the name broke. */
  base::Opt<AccountApiErrorReason> reason = base::none;
  /** For `rateLimited`: seconds until the next attempt. */
  base::Opt<double> retryAfter = base::none;
};
CL_FIELDS(AccountApiError, error, reason, retryAfter);

/** A queue a server offers: one per mode, which fixes team size and automation level. */
struct QueueInfo {
  std::string mode;
  AutomationLevelName level;
  double teamSize;
  /** True for "full" only: a ladder exists and the tier is shown. Other levels are rated for matchmaking alone. */
  bool ranked;
};
CL_FIELDS(QueueInfo, mode, level, teamSize, ranked);

/** The actions that need a passkey confirmation of their own, every time. */
CL_ENUM(SensitiveAction, addPasskey, removePasskey, deleteAccount);

/** The result of a confirmation ceremony: a token for the one action it was started for. */
struct Confirmation {
  std::string confirmation;
  /** Seconds the confirmation is good for. It works once. */
  double expiresIn;
};
CL_FIELDS(Confirmation, confirmation, expiresIn);

/** Whether this server keeps accounts and whether the browser is signed in. */
struct SessionStatus {
  bool accounts;
  bool signedIn;
};
CL_FIELDS(SessionStatus, accounts, signedIn);

CL_ENUM(AccountServerInfoRegistration, open, closed);

struct AccountServerInfoNameRules {
  double min;
  double max;
};
CL_FIELDS(AccountServerInfoNameRules, min, max);

struct AccountServerInfoLinks {
  base::Null<std::string> privacy;
  base::Null<std::string> imprint;
};
CL_FIELDS(AccountServerInfoLinks, privacy, imprint);

struct AccountServerInfo {
  /** True. A server without accounts answers `{accounts: false}` and nothing else. */
  bool accounts;
  std::string name;
  /** The domain this server's passkeys are bound to. */
  std::string rpId;
  AccountServerInfoRegistration registration;
  base::Array<base::Ref<QueueInfo>> queues;
  /** Tier names from lowest to highest, and the name shown before enough matches were played. */
  base::Array<std::string> tiers;
  std::string placementTier;
  double placementMatches;
  base::Ref<AccountServerInfoNameRules> nameRules;
  /** The operator's privacy notice and operator identification, if the operator configured them. */
  base::Ref<AccountServerInfoLinks> links;
};
CL_FIELDS(AccountServerInfo, accounts, name, rpId, registration, queues, tiers, placementTier, placementMatches, nameRules, links);

/** Options for `navigator.credentials.create` or `.get` in their JSON form, and the handle of this ceremony. */
struct CeremonyStart {
  std::string flow;
  base::Record<base::Json> options;
};
CL_FIELDS(CeremonyStart, flow, options);

struct PasskeyView {
  std::string id;
  /** The owner's own note, or "". */
  std::string label;
  std::string createdOn;
  base::Null<std::string> lastUsedOn;
  /** True for the passkey this session was signed in with. */
  bool current;
};
CL_FIELDS(PasskeyView, id, label, createdOn, lastUsedOn, current);

struct RatingView {
  std::string mode;
  AutomationLevelName level;
  bool ranked;
  /** The rough tier; null for levels that are not ranked (their rating only serves matchmaking). */
  base::Null<std::string> tier;
  double matches;
  double wins;
  double losses;
  double draws;
};
CL_FIELDS(RatingView, mode, level, ranked, tier, matches, wins, losses, draws);

CL_ENUM(OwnedItemKind, character, skin, item);

CL_ENUM(OwnedItemSource, standard, grant, purchase);

struct OwnedItem {
  OwnedItemKind kind;
  std::string item;
  OwnedItemSource source;
};
CL_FIELDS(OwnedItem, kind, item, source);

CL_ENUM(HistoryViewOutcome, finished, aborted);

CL_ENUM(HistoryViewResult, win, loss, draw, none);

struct HistoryView {
  std::string mode;
  std::string level;
  std::string map;
  bool ranked;
  HistoryViewOutcome outcome;
  HistoryViewResult result;
  bool leftEarly;
  std::string endedOn;
  double durationSeconds;
};
CL_FIELDS(HistoryView, mode, level, map, ranked, outcome, result, leftEarly, endedOn, durationSeconds);

struct AccountViewSession {
  double expiresIn;
};
CL_FIELDS(AccountViewSession, expiresIn);

struct AccountView {
  std::string displayName;
  /** False while the account carries the name the server generated. */
  bool nameChosen;
  std::string createdOn;
  base::Array<base::Ref<PasskeyView>> passkeys;
  base::Array<base::Ref<RatingView>> ratings;
  base::Array<base::Ref<OwnedItem>> ownership;
  base::Array<base::Ref<HistoryView>> history;
  /** Seconds until this session ends. */
  base::Ref<AccountViewSession> session;
  /** True while the account has a single passkey: losing it loses the account, there is no other way back in. */
  bool singlePasskey;
};
CL_FIELDS(AccountView, displayName, nameChosen, createdOn, passkeys, ratings, ownership, history, session, singlePasskey);

struct RoomTicket {
  std::string ticket;
  /** Seconds the ticket is good for. It works once. */
  double expiresIn;
};
CL_FIELDS(RoomTicket, ticket, expiresIn);

struct LadderEntries {
  double rank;
  std::string name;
  std::string tier;
  double matches;
};
CL_FIELDS(LadderEntries, rank, name, tier, matches);

struct Ladder {
  std::string mode;
  /** Best first. Tiers only; the numbers behind them are not published. */
  base::Array<base::Ref<LadderEntries>> entries;
};
CL_FIELDS(Ladder, mode, entries);

}  // namespace cl::protocol
