// The match server's client of the accounts service (native/server/accounts.h) against a stand-in of the service made
// with native/net: the routes, the secret, the shapes of the answers, and what counts as a failure.
#include <string>

#include "base/test.h"
#include "net/http.h"
#include "net/loop.h"
#include "server/accounts.h"

namespace cl::server {

namespace {

/** The service's internal routes, answered as the design says, and what was asked. */
struct Service {
  base::Ref<net::HttpServer> http = net::createServer(base::make<net::HttpServerOptions>({.maxBodyBytes = 64.0 * 1024}));
  base::Array<std::string> asked{};
  std::string secret = "s3cret";
  bool broken = false;
  /** If set, every route answers 200 with this body. */
  std::string fixedBody;

  Service() {
    http->onRequest([this](base::Ref<net::HttpRequest> req, base::Ref<net::HttpResponse> res) {
      asked.push(req->method + " " + req->url);
      const auto json = [&](double status, const std::string& body) {
        res->writeHead(status, {{"content-type", "application/json"}});
        res->end(body);
      };
      if (req->headers.get("authorization").orElse("") != "Bearer " + secret) return json(404, "{\"error\":\"notFound\"}");
      if (broken) return json(500, "{\"error\":\"internal\"}");
      if (!fixedBody.empty()) return json(200, fixedBody);
      if (req->url == "/internal/tickets/redeem") {
        const base::Json body = base::Json::parse(req->body);
        if (body["ticket"].asString() != "good") return json(404, "{\"error\":\"notFound\"}");
        return json(200, "{\"accountId\":\"acc-1\",\"displayName\":\"Ada\",\"sessionRef\":\"ref-1\"}");
      }
      if (req->url == "/internal/sessions/check") return json(200, "{\"usable\":[\"ref-1\"],\"existing\":[\"acc-1\"]}");
      if (req->url == "/internal/queue/settings") return json(200, "{\"botFillAfterMs\":45000}");
      if (req->url == "/internal/queue/propose") {
        return json(
            200,
            "{\"proposals\":[{\"tickets\":[\"q1\"],\"teams\":[[{\"kind\":\"human\",\"key\":\"acc-1\",\"rating\":{\"mu\":25,\"sigma\":8.3},\"tier\":"
            "null}],"
            "[{\"kind\":\"bot\",\"key\":\"bot:laner\",\"rating\":{\"mu\":20,\"sigma\":2},\"tier\":null}]],\"winChanceA\":0.62,\"waitedMs\":46000}]}");
      }
      if (req->url == "/internal/matches")
        return json(200, "{\"changes\":{\"acc-1\":{\"result\":\"win\",\"left\":false,\"tierBefore\":null,\"tierAfter\":\"Bronze\"}}}");
      json(404, "{\"error\":\"notFound\"}");
    });
    http->listen(0, "127.0.0.1");
  }
  ~Service() {
    http->close();
    http->closeAllConnections();
  }
  [[nodiscard]] std::string url() const { return "http://127.0.0.1:" + base::str(http->port()); }
};

}  // namespace

CL_TEST("a ticket: proven, unknown, or the service unreachable") {
  Service service;
  const auto client = createAccountsClient(base::make<AccountsClientOptions>({.url = service.url(), .secret = "s3cret"}));
  base::Null<base::Ref<ProvenAccount>> proven = base::none;
  bool answered = false;
  client->redeemTicket(
      "good",
      [&](base::Null<base::Ref<ProvenAccount>> p) {
        proven = p;
        answered = true;
      },
      [&](std::string why) { test::fail(why); });
  test::ok(net::runUntil([&] { return answered; }, 5000), "answered");
  test::ok(proven, "proven");
  test::equal((*proven)->displayName, std::string("Ada"));
  test::equal((*proven)->sessionRef, std::string("ref-1"));
  answered = false;
  client->redeemTicket(
      "spent",
      [&](base::Null<base::Ref<ProvenAccount>> p) {
        proven = p;
        answered = true;
      },
      [&](std::string why) { test::fail(why); });
  test::ok(net::runUntil([&] { return answered; }, 5000), "answered");
  test::equal(proven, base::none);
  const auto nowhere = createAccountsClient(base::make<AccountsClientOptions>({.url = "http://127.0.0.1:1", .secret = "x", .timeoutMs = 2000.0}));
  std::string failure;
  nowhere->redeemTicket(
      "good", [&](base::Null<base::Ref<ProvenAccount>> /*p*/) { test::fail("no answer expected"); }, [&](std::string why) { failure = why; });
  test::ok(net::runUntil([&] { return !failure.empty(); }, 5000), "failed");
  test::match(failure, "POST /internal/tickets/redeem");
}

CL_TEST("the secret is sent; a wrong one is refused like an unknown route") {
  Service service;
  service.secret = "other";
  const auto client = createAccountsClient(base::make<AccountsClientOptions>({.url = service.url(), .secret = "s3cret"}));
  std::string failure;
  client->queueSettings([&](base::Ref<QueueSettings> /*s*/) { test::fail("refused expected"); }, [&](std::string why) { failure = why; });
  test::ok(net::runUntil([&] { return !failure.empty(); }, 5000), "failed");
  test::match(failure, "the queue settings");
}

CL_TEST("the queue's questions and the booking come back as records") {
  Service service;
  const auto client = createAccountsClient(base::make<AccountsClientOptions>({.url = service.url(), .secret = "s3cret"}));
  double settings = 0;
  base::Array<base::Ref<Proposal>> proposals{};
  base::Record<base::Ref<BookedChange>> changes;
  base::Ref<SessionCheck> check;
  bool proposed = false;
  bool booked = false;
  const auto fail = [](std::string why) {
    test::fail(why);
  };
  client->queueSettings([&](base::Ref<QueueSettings> s) { settings = s->botFillAfterMs; }, fail);
  client->checkSessions(
      base::Array<std::string>{"ref-1", "ref-2"}, base::Array<std::string>{"acc-1"}, [&](base::Ref<SessionCheck> c) { check = c; }, fail);
  const auto ticket = base::make<ProposeTicket>({.id = "q1", .since = 1000, .members = base::Array<std::string>{"acc-1"}});
  client->propose(
      base::make<ProposeRequest>({.mode = "1v1",
                                  .level = "full",
                                  .teamSize = 1,
                                  .now = 47000,
                                  .tickets = base::Array<base::Ref<ProposeTicket>>{ticket},
                                  .botTypes = base::Array<std::string>{"laner"}}),
      [&](base::Array<base::Ref<Proposal>> p) {
        proposals = p;
        proposed = true;
      },
      fail);
  const auto seat = base::make<MatchSeatReport>(
      {.seat = 0, .team = "A", .accountId = "acc-1", .isBot = false, .left = false, .rating = base::make<Rating>({.mu = 25, .sigma = 8.3})});
  client->recordMatch(
      base::make<MatchReport>({.id = "m-1",
                               .mode = "1v1",
                               .level = "full",
                               .map = "backstreet",
                               .ranked = true,
                               .outcome = "finished",
                               .winner = std::string("A"),
                               .endedAt = 5,
                               .durationSeconds = 600,
                               .seats = base::Array<base::Ref<MatchSeatReport>>{seat}}),
      [&](base::Record<base::Ref<BookedChange>> c) {
        changes = c;
        booked = true;
      },
      fail);
  test::ok(net::runUntil([&] { return settings > 0 && check && proposed && booked; }, 5000), "all four answered");
  test::equal(settings, 45000.0);
  test::deepEqual(check->usable, base::Array<std::string>{"ref-1"});
  test::equal(proposals.length(), 1.0);
  test::equal(base::str(proposals[0]->teams[1][0]->kind), std::string("bot"));
  test::equal(proposals[0]->teams[0][0]->rating->sigma, 8.3);
  test::equal(proposals[0]->winChanceA, 0.62);
  test::equal(*changes["acc-1"]->tierAfter, std::string("Bronze"));
  test::ok(service.asked.includes("POST /internal/matches"), "the booking was posted");
}

CL_TEST("an answer of the wrong shape is a failure, not a crash") {
  Service service;
  service.broken = true;
  const auto client = createAccountsClient(base::make<AccountsClientOptions>({.url = service.url(), .secret = "s3cret"}));
  std::string failure;
  client->recordMatch(
      base::make<MatchReport>({.id = "m",
                               .mode = "1v1",
                               .level = "full",
                               .map = "backstreet",
                               .ranked = false,
                               .outcome = "aborted",
                               .winner = base::none,
                               .endedAt = 0,
                               .durationSeconds = 0,
                               .seats = base::Array<base::Ref<MatchSeatReport>>{}}),
      [&](base::Record<base::Ref<BookedChange>> /*c*/) { test::fail("no booking expected"); }, [&](std::string why) { failure = why; });
  test::ok(net::runUntil([&] { return !failure.empty(); }, 5000), "failed");
  test::match(failure, "500");
}

CL_TEST("an answer that is no object is a failure, not a crash") {
  Service service;
  service.fixedBody = "[1,2]";
  const auto client = createAccountsClient(base::make<AccountsClientOptions>({.url = service.url(), .secret = "s3cret"}));
  std::string proposeFailure;
  std::string bookingFailure;
  client->propose(
      base::make<ProposeRequest>({.mode = "1v1",
                                  .level = "full",
                                  .teamSize = 1,
                                  .now = 0,
                                  .tickets = base::Array<base::Ref<ProposeTicket>>{},
                                  .botTypes = base::Array<std::string>{}}),
      [&](base::Array<base::Ref<Proposal>> /*p*/) { test::fail("no proposals expected"); }, [&](std::string why) { proposeFailure = why; });
  client->recordMatch(
      base::make<MatchReport>({.id = "m",
                               .mode = "1v1",
                               .level = "full",
                               .map = "backstreet",
                               .ranked = false,
                               .outcome = "aborted",
                               .winner = base::none,
                               .endedAt = 0,
                               .durationSeconds = 0,
                               .seats = base::Array<base::Ref<MatchSeatReport>>{}}),
      [&](base::Record<base::Ref<BookedChange>> /*c*/) { test::fail("no booking expected"); }, [&](std::string why) { bookingFailure = why; });
  test::ok(net::runUntil([&] { return !proposeFailure.empty() && !bookingFailure.empty(); }, 5000), "both failed");
  test::match(proposeFailure, "the proposals");
  test::match(bookingFailure, "the booking");
}

}  // namespace cl::server
