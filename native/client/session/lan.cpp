// A game in the local network (lan.h): the server's program, the hosts heard, the typed address, the words.
#include "client/session/lan.h"

#include "client/menu/playModel.h"
#include "protocol/messages.h"

namespace cl::client {

/** The server has this long to say that it listens. It reads the game's content first (a second on a slow disk). */
constexpr double HOST_START_MS = 15000;
/** A host announces itself every second; one that was not heard for this long is gone from the list. */
constexpr double GAME_KEPT_MS = 3500;
/** What the server prints when it listens (native/server/main.cpp). */
const std::string SERVER_READY = "Cyberlane match server on ";

static bool allOf(const std::string& text, const std::string& allowed) {
  for (const char c : text) {
    if (allowed.find(c) == std::string::npos) return false;
  }
  return true;
}

base::Null<base::Ref<LanTarget>> parseLanAddress(std::string text, double defaultPort) {
  std::string t = base::trim(text);
  if (base::startsWith(base::toLowerCase(t), "ws://")) t = base::slice(t, 5);
  if (base::endsWith(t, "/ws")) t = base::slice(t, 0, -3);
  if (base::endsWith(t, "/")) t = base::slice(t, 0, -1);
  std::string host = t;
  double port = defaultPort;
  const double colon = base::lastIndexOf(t, ":");
  if (colon >= 0) {
    host = base::slice(t, 0, colon);
    const std::string digits = base::slice(t, colon + 1);
    if (digits.empty() || digits.size() > 5 || !allOf(digits, "0123456789")) return base::none;
    port = base::toNumber(digits);
    if (port < 1 || port > 65535) return base::none;
  }
  // A name of letters, digits, dots and hyphens, or four numbers with dots between them.
  if (host.empty() || host.size() > 253 || !allOf(host, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")) return base::none;
  if (base::startsWith(host, ".") || base::endsWith(host, ".") || base::startsWith(host, "-") || base::includes(host, "..")) return base::none;
  if (allOf(host, "0123456789.")) {
    const auto parts = base::split(host, ".");
    if (parts.length() != 4) return base::none;
    for (const auto& part : parts) {
      if (part.empty() || part.size() > 3 || base::toNumber(part) > 255) return base::none;
    }
  }
  return base::make<LanTarget>({.host = host, .port = port, .url = base::cat("ws://", host, ":", port, "/ws"), .shown = base::cat(host, ":", port)});
}

std::string lanFailureText(std::string why, base::Ref<LanTarget> target) {
  const std::string at = target->shown;
  if (why == "refused")
    return base::cat("No game is hosted at ", at,
                     ". That computer answered, but no game listens there: the host has closed the game, or the address is another computer's.");
  if (why == "unreachable")
    return base::cat(at, " cannot be reached from this computer. Check the address, and that both computers are in the same network.");
  if (why == "unknown host")
    return base::cat("No computer named \"", target->host,
                     "\" was found. Type the host's address in numbers, for example 192.168.1.20:", target->port, ".");
  if (why == "no room") return base::cat("A Cyberlane server answers at ", at, ", but nobody hosts a game there.");
  if (why == "full") return base::cat("The game at ", at, " is full.");
  if (why == "version")
    return base::cat("The game at ", at, " runs another version of Cyberlane. The host and everybody who joins need the same version.");
  // No answer at all: a wrong address answers as little as a firewall that drops what arrives.
  return base::cat("No answer from ", at, ". Either the address is wrong, or the host's firewall blocks the game: the host has to allow TCP port ",
                   target->port, ".");
}

LanDesk::LanDesk(base::Ref<LanOptions> options) : options(options) {}

bool LanDesk::canHost() {
  return !this->options->serverProgram.empty();
}

std::string LanDesk::hostUrl() {
  return base::cat("ws://127.0.0.1:", this->options->port, "/ws");
}

std::string LanDesk::hostAddress() {
  return base::cat(this->ownAddress.empty() ? "127.0.0.1" : this->ownAddress, ":", this->options->port);
}

bool LanDesk::startHost(double now) {
  this->error = "";
  this->notice = "";
  if (!this->canHost()) {
    this->error = "This installation cannot host a game: its match server is missing.";
    return false;
  }
  this->stopHost(now);
  const std::string dir = this->options->logDir.empty() ? "." : this->options->logDir;
  try {
    this->server = net::startProcess(this->options->serverProgram,
                                     {"--lan", "--port", base::str(this->options->port), "--announce-port", base::str(this->options->port),
                                      "--exit-with-parent", "--log-dir", base::cat(dir, "/lan-matches")},
                                     base::cat(dir, "/lan-server.log"));
  } catch (const base::Error& e) {
    this->error = base::cat("The match server did not start: ", e.message(), ".");
    return false;
  }
  this->ownAddress = net::lanAddress();
  this->since = now;
  return true;
}

LanHostCheck LanDesk::checkHost(double now) {
  if (!this->server.has()) return LanHostCheck::failed;
  const std::string said = (*this->server)->output();
  if (base::includes(said, SERVER_READY) && (*this->server)->running()) return LanHostCheck::ready;
  if ((*this->server)->running() && now - this->since < HOST_START_MS) return LanHostCheck::waiting;
  // It ended, or it never said that it listens. Its last line says why.
  const auto lines = base::split(base::trim(said), "\n");
  const std::string last = lines.length() > 0 ? base::trim(lines[lines.length() - 1]) : "";
  if (base::includes(said, "cannot listen")) {
    this->error = base::cat("Port ", this->options->port,
                            " is already in use on this computer. Another Cyberlane may be hosting here; close it and host again.");
  } else {
    this->error = base::cat("The match server did not start", last.empty() ? "" : ": ", last, last.empty() || base::endsWith(last, ".") ? "" : ".");
  }
  this->stopHost(now);
  return LanHostCheck::failed;
}

bool LanDesk::hostRuns() {
  return this->server.has() && (*this->server)->running();
}

void LanDesk::stopHost(double now) {
  if (this->server.has()) {
    (*this->server)->stop();
    // The own game's last announcements are still in the air: it is not offered to the host that just ended it.
    const std::string own = this->hostAddress();
    const auto others = this->games.filter([&](base::Ref<LanGame> g) { return g->address != own; });
    this->games.setLength(0);
    for (const auto& g : others) this->games.push(g);
    this->ownEndedAt = now;
  }
  // Dropping the object waits for the program's end (half a second at most) and ends it otherwise.
  this->server = base::none;
}

void LanDesk::listen(double now) {
  if (!this->listenerTried) {
    this->listenerTried = true;
    try {
      this->listener = net::createLanListener(this->options->port);
    } catch (const base::Error& e) {
      // No list then; joining by address is what stays.
    }
  }
  if (this->listener.has()) {
    for (const auto& heard : (*this->listener)->receive()) {
      base::Json said;
      try {
        said = base::Json::parse(heard->text);
      } catch (const base::Error& e) {
        continue;
      }
      if (!said.isObject() || said["cyberlane"] != "lan" || !said["port"].isNumber()) continue;
      const double port = said["port"].asNumber();
      if (port < 1 || port > 65535 || port != base::floor(port)) continue;
      const std::string address = base::cat(heard->address, ":", port);
      // The own game is not offered to its host.
      // (Nor in the seconds after it ended, while announcements that were already sent still arrive.)
      const bool own = heard->address == this->ownAddress && port == this->options->port;
      if (own && (this->state == LanState::Hosting || now - this->ownEndedAt < GAME_KEPT_MS)) continue;
      const bool sameVersion = said["v"] == protocol::PROTOCOL_VERSION;
      const std::string name = said["name"].isString() ? base::slice(base::trim(said["name"].asString()), 0, 24) : "";
      std::string line;
      if (!sameVersion) {
        line = "another version of Cyberlane";
      } else {
        line = base::cat(said["mode"].isString() ? modeLabel(base::slice(said["mode"].asString(), 0, 24)) : "",
                         said["map"].isString() ? base::cat(" · ", mapLabel(base::slice(said["map"].asString(), 0, 24))) : "");
        if (said["humans"].isNumber() && said["seats"].isNumber())
          line = base::cat(line, " · ", base::floor(said["humans"].asNumber()), "/", base::floor(said["seats"].asNumber()), " players");
        if (said["running"] == true) line = base::cat(line, " · match running");
      }
      const auto game =
          base::make<LanGame>({.address = address, .name = name.empty() ? "Player" : name, .line = line, .joinable = sameVersion, .seenAt = now});
      const double known = this->games.findIndex([&](base::Ref<LanGame> g) { return g->address == address; });
      if (known >= 0)
        this->games.set(known, game);
      else if (this->games.length() < 12)
        this->games.push(game);
    }
  }
  const auto fresh = this->games.filter([&](base::Ref<LanGame> g) { return now - g->seenAt <= GAME_KEPT_MS; });
  if (fresh.length() != this->games.length()) {
    this->games.setLength(0);
    for (const auto& g : fresh) this->games.push(g);
  }
}

Json LanDesk::frame(double now) {
  (void)now;
  const bool hosting = this->state == LanState::Hosting;
  std::string status;
  if (this->state == LanState::Starting) status = "Starting the game's server…";
  if (this->state == LanState::Joining && this->target) status = base::cat("Connecting to ", this->target->shown, "…");
  if ((hosting || this->state == LanState::Joined) && this->lostAt.has())
    status = hosting ? "The game's server does not answer…" : "The connection to the host is interrupted. Trying again…";
  std::string hint;
  if (hosting) {
    hint = this->ownAddress.empty()
               ? "This computer has no network connection: nobody else can join."
               : base::cat("Friends in your network join with this address. If they cannot connect, this computer's firewall has to allow TCP port ",
                           this->options->port, ".");
  }
  const base::Array<base::Json> list = {};
  for (const auto& g : this->games)
    list.push(base::Json(Json{{"address", g->address}, {"name", g->name}, {"line", g->line}, {"joinable", g->joinable}}));
  return Json{{"available", this->canHost()},
              {"state", base::str(this->state)},
              {"address", this->typed},
              {"status", status},
              {"error", this->error},
              {"notice", this->notice},
              {"hostAddress", hosting                                           ? this->hostAddress()
                              : this->state == LanState::Joined && this->target ? this->target->shown
                                                                                : ""},
              {"hostHint", hint},
              {"port", this->options->port},
              {"listening", this->listener.has()},
              {"games", base::Json(list)}};
}

}  // namespace cl::client
