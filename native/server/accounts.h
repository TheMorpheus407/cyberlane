// What the match server says to the accounts and matchmaking service. The service (packages/accounts: passkeys,
// sessions, ratings, the matchmaker, the database) stays a web service of its own, in TypeScript; the TypeScript server
// had it inside its process and called it synchronously. Here every question is an HTTP request with a JSON body to
// the service's internal routes, authenticated by a shared secret, and the answer comes back later through the loop.
// The service tells the match server two things on its own, as POSTs to the match server's internal routes
// (server.h): a session that ended (sign-out, expiry, deleted account) and an account that was renamed.
//
// The design, with what each call replaces and what differs because it is asynchronous: port/design/port-host.md,
// "The match server and the accounts service".
#pragma once

#include <string>

#include "base/base.h"

namespace cl::server {

struct AccountsClientOptions {
  /** The service's base address, `http://127.0.0.1:8790`. */
  std::string url;
  /** Sent as `Authorization: Bearer <secret>` on every call; the service sends it back on its own calls. */
  std::string secret;
  /** Milliseconds a call may take before it counts as failed. Default 5000. */
  base::Opt<double> timeoutMs = base::none;
};
CL_FIELDS(AccountsClientOptions, url, secret, timeoutMs);

/** The account a room ticket proved (AccountService.redeemTicket). */
struct ProvenAccount {
  std::string accountId;
  std::string displayName;
  /** The handle of the account session the ticket came from: when it ends, this connection's account ends too. */
  std::string sessionRef;
};
CL_FIELDS(ProvenAccount, accountId, displayName, sessionRef);

/** The periodic sweep (server.ts, runHousekeeping): which of the sessions and accounts the server holds still count. */
struct SessionCheck {
  /** The session refs asked about whose account session is alive and whose account is usable. */
  base::Array<std::string> usable;
  /** The account ids asked about that still exist. */
  base::Array<std::string> existing;
};
CL_FIELDS(SessionCheck, usable, existing);

/** What the queue needs to know of the service once (QueueManager read `service.cfg`). */
struct QueueSettings {
  /** Free seats are given to bots once the oldest ticket of a match has waited this long. */
  double botFillAfterMs;
};
CL_FIELDS(QueueSettings, botFillAfterMs);

struct Rating {
  double mu;
  double sigma;
};
CL_FIELDS(Rating, mu, sigma);

/** One ticket of a queue as the matchmaker sees it: who, since when (the match server's clock). */
struct ProposeTicket {
  std::string id;
  double since;
  /** Account ids. */
  base::Array<std::string> members;
};
CL_FIELDS(ProposeTicket, id, since, members);

/** One look at one queue (QueueManager.tick: ratings, bot candidates and findMatches, now inside the service). */
struct ProposeRequest {
  std::string mode;
  /** The level of the mode ("base", "noMovement" or "full"). */
  std::string level;
  double teamSize;
  /** The match server's clock, the one `since` is on. */
  double now;
  base::Array<base::Ref<ProposeTicket>> tickets;
  /** The bot types that may fill seats; empty when the queue has no bots. */
  base::Array<std::string> botTypes;
};
CL_FIELDS(ProposeRequest, mode, level, teamSize, now, tickets, botTypes);

CL_ENUM(ProposalSeatKind, bot, human);

struct ProposalSeat {
  ProposalSeatKind kind;
  /** An account id, or for a bot its rating identity ("bot:<type>"). */
  std::string key;
  /** The rating the seat was matched with; the booking uses it. */
  base::Ref<Rating> rating;
  /** The tier shown next to a human's seat in a ranked mode (service.tier); null for bots and unranked modes. */
  base::Null<std::string> tier;
};
CL_FIELDS(ProposalSeat, kind, key, rating, tier);

struct Proposal {
  base::Array<std::string> tickets;
  /** Team A and team B, each `teamSize` seats. */
  base::Array<base::Array<base::Ref<ProposalSeat>>> teams;
  double winChanceA;
  double waitedMs;
};
CL_FIELDS(Proposal, tickets, teams, winChanceA, waitedMs);

struct MatchSeatReport {
  double seat;
  /** "A" or "B". */
  std::string team;
  std::string accountId;
  bool isBot;
  bool left;
  base::Ref<Rating> rating;
};
CL_FIELDS(MatchSeatReport, seat, team, accountId, isBot, left, rating);

/** A match made by the queue, ended or aborted (packages/accounts/src/store.ts, MatchReport). */
struct MatchReport {
  /** Unique per match; a second report with the same id changes nothing. */
  std::string id;
  std::string mode;
  std::string level;
  std::string map;
  bool ranked;
  /** "finished" or "aborted". */
  std::string outcome;
  /** "A", "B", "draw" or null. */
  base::Null<std::string> winner;
  double endedAt;
  double durationSeconds;
  base::Array<base::Ref<MatchSeatReport>> seats;
};
CL_FIELDS(MatchReport, id, mode, level, map, ranked, outcome, winner, endedAt, durationSeconds, seats);

/** What a booking changed for one account, as far as its player is told (protocol: MatchResult). */
struct BookedChange {
  /** "win", "loss", "draw" or "none". */
  std::string result;
  bool left;
  base::Null<std::string> tierBefore;
  base::Null<std::string> tierAfter;
};
CL_FIELDS(BookedChange, result, left, tierBefore, tierAfter);

/** Every call answers later, from the loop, exactly once: `done`, or `failed` with the reason. */
class AccountsClient {
 public:
  virtual ~AccountsClient() = default;
  /** POST /internal/tickets/redeem. Null: the ticket is unknown, spent or expired. A ticket is spent either way. */
  virtual void redeemTicket(const std::string& ticket, base::Fn<void(base::Null<base::Ref<ProvenAccount>> proven)> done,
                            base::Fn<void(std::string why)> failed) = 0;
  /** POST /internal/sessions/check. */
  virtual void checkSessions(base::Array<std::string> sessionRefs, base::Array<std::string> accountIds,
                             base::Fn<void(base::Ref<SessionCheck> check)> done, base::Fn<void(std::string why)> failed) = 0;
  /** GET /internal/queue/settings. */
  virtual void queueSettings(base::Fn<void(base::Ref<QueueSettings> settings)> done, base::Fn<void(std::string why)> failed) = 0;
  /** POST /internal/queue/propose. */
  virtual void propose(base::Ref<ProposeRequest> request, base::Fn<void(base::Array<base::Ref<Proposal>> proposals)> done,
                       base::Fn<void(std::string why)> failed) = 0;
  /** POST /internal/matches: books a match; the changes by account id (none for an aborted or unrated match). */
  virtual void recordMatch(base::Ref<MatchReport> report, base::Fn<void(base::Record<base::Ref<BookedChange>> changes)> done,
                           base::Fn<void(std::string why)> failed) = 0;
};

base::Ref<AccountsClient> createAccountsClient(base::Ref<AccountsClientOptions> options);

}  // namespace cl::server
