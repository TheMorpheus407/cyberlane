// What the match server asks the accounts service (accounts.h): each call one HTTP request with a JSON body to the
// service's internal routes, the answer read into the records of accounts.h. Exactly one of `done` and `failed` is
// called, later, from the loop; an answer that does not have the expected shape is a failure.
#include "server/accounts.h"

#include "net/http.h"

namespace cl::server {

namespace {

/** Reads an answer into `T` and hands it on, or reports why it could not be read. */
template <class T>
void deliver(base::Json answer, const std::string& where, base::Fn<void(T)> done, base::Fn<void(std::string)> failed) {
  base::Opt<T> value = base::none;
  try {
    value = base::fromJson<T>(answer, where);
  } catch (const base::Error& e) {
    failed(where + ": " + e.message());
    return;
  }
  done(*value);
}

/** `answer[key]`, or undefined when the answer is no object, which `deliver` then reports as the wrong shape. */
base::Json member(const base::Json& answer, const std::string& key) {
  return answer.isObject() ? answer[key] : base::Json();
}

class AccountsClientObject : public AccountsClient {
 public:
  explicit AccountsClientObject(base::Ref<AccountsClientOptions> options) : options(options) {}

  void redeemTicket(const std::string& ticket, base::Fn<void(base::Null<base::Ref<ProvenAccount>>)> done,
                    base::Fn<void(std::string)> failed) override {
    const base::JsonObject body;
    body.set("ticket", base::Json(ticket));
    request(
        "POST", "/internal/tickets/redeem", base::Json(body),
        [=](double status, base::Json answer) {
          if (status == 404) {
            done(base::none);
            return;
          }
          deliver<base::Ref<ProvenAccount>>(answer, "the redeemed ticket", [=](base::Ref<ProvenAccount> proven) { done(proven); }, failed);
        },
        failed);
  }

  void checkSessions(base::Array<std::string> sessionRefs, base::Array<std::string> accountIds, base::Fn<void(base::Ref<SessionCheck>)> done,
                     base::Fn<void(std::string)> failed) override {
    const base::JsonObject body;
    body.set("sessionRefs", base::toJson(sessionRefs));
    body.set("accountIds", base::toJson(accountIds));
    request(
        "POST", "/internal/sessions/check", base::Json(body),
        [=](double /*status*/, base::Json answer) { deliver<base::Ref<SessionCheck>>(answer, "the session check", done, failed); }, failed);
  }

  void queueSettings(base::Fn<void(base::Ref<QueueSettings>)> done, base::Fn<void(std::string)> failed) override {
    request(
        "GET", "/internal/queue/settings", base::Json(),
        [=](double /*status*/, base::Json answer) { deliver<base::Ref<QueueSettings>>(answer, "the queue settings", done, failed); }, failed);
  }

  void propose(base::Ref<ProposeRequest> proposeRequest, base::Fn<void(base::Array<base::Ref<Proposal>>)> done,
               base::Fn<void(std::string)> failed) override {
    request(
        "POST", "/internal/queue/propose", base::toJson(proposeRequest),
        [=](double /*status*/, base::Json answer) {
          deliver<base::Array<base::Ref<Proposal>>>(member(answer, "proposals"), "the proposals", done, failed);
        },
        failed);
  }

  void recordMatch(base::Ref<MatchReport> report, base::Fn<void(base::Record<base::Ref<BookedChange>>)> done,
                   base::Fn<void(std::string)> failed) override {
    const base::JsonObject body;
    body.set("report", base::toJson(report));
    request(
        "POST", "/internal/matches", base::Json(body),
        [=](double /*status*/, base::Json answer) {
          deliver<base::Record<base::Ref<BookedChange>>>(member(answer, "changes"), "the booking", done, failed);
        },
        failed);
  }

 private:
  base::Ref<AccountsClientOptions> options;

  /** One request; `done` gets the status (200, or 404 where that is an answer) and the parsed body. */
  void request(const std::string& method, const std::string& path, base::Json body, base::Fn<void(double, base::Json)> done,
               base::Fn<void(std::string)> failed) {
    const base::Record<std::string> headers = {{"authorization", "Bearer " + options->secret}};
    base::Opt<std::string> text = base::none;
    if (!body.isUndefined()) {
      headers.set("content-type", "application/json");
      text = body.stringify();
    }
    const auto init = base::make<net::FetchInit>({.method = method, .headers = headers, .body = text, .timeoutMs = options->timeoutMs.orElse(5000)});
    const std::string where = method + " " + path;
    net::fetch(
        options->url + path, init,
        [=](base::Ref<net::FetchResponse> response) {
          if (response->status != 200 && response->status != 404) {
            failed(base::cat(where, ": ", response->status, " ", base::slice(response->body, 0, 200)));
            return;
          }
          base::Json answer;
          try {
            answer = response->body.empty() ? base::Json() : base::Json::parse(response->body);
          } catch (const base::Error& e) {
            failed(where + ": " + e.message());
            return;
          }
          done(response->status, answer);
        },
        [=](std::string why) { failed(where + ": " + why); });
  }
};

}  // namespace

base::Ref<AccountsClient> createAccountsClient(base::Ref<AccountsClientOptions> options) {
  return base::create<AccountsClientObject>(options);
}

}  // namespace cl::server
