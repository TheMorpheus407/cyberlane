// cyberlane_server [--port 8787] [--host 127.0.0.1] [--log-dir <dir>] [--no-log] [--origin <https://host>]... [--trust-proxy]
//                  [--lan [--announce-port 8777]] [--exit-with-parent] [--seed <n>] [--speed <x>]
//                  [--public-status] [--drain-minutes <n>] and the limits (README.md)
// Starts the match server (packages/server/src/main.ts). The options of that server's accounts and queues are
// refused: this one has neither yet, and a server that took them would only seem to have them.
#include "server/main.h"

#include <exception>
#include <filesystem>

#include "base/host.h"
#include "net/lan.h"
#include "net/loop.h"
#include "net/process.h"
#include "server/callers.h"
#include "server/server.h"

namespace cl::server {

static base::Opt<std::string> option(base::Array<std::string> args, const std::string& name);
static base::Array<std::string> options(base::Array<std::string> args, const std::string& name);
static base::Opt<double> amount(base::Array<std::string> args, const std::string& name, double min, double unit = 1);
static void main(base::Array<std::string> args);

std::string DEFAULT_LOG_DIR() {
  static thread_local const std::string value = std::filesystem::path(base::repoPath("native/out/matches")).lexically_normal().string();
  return value;
}

static base::Opt<std::string> option(base::Array<std::string> args, const std::string& name) {
  const double i = args.indexOf(base::cat("--", name));
  if (i != -1) return args.get(i + 1);
  const auto eq = args.find([&](const std::string& a) { return base::startsWith(a, base::cat("--", name, "=")); });
  return eq.has() ? base::Opt<std::string>(base::slice(*eq, base::length(name) + 3)) : base::none;
}

/** Every value of an option that may be given several times (`--origin a --origin b`, `--origin=a`). */
static base::Array<std::string> options(base::Array<std::string> args, const std::string& name) {
  const base::Array<std::string> out;
  args.forEach([&](const std::string& a, double i) {
    if (a == base::cat("--", name) && args.get(i + 1).has())
      out.push(args[i + 1]);
    else if (base::startsWith(a, base::cat("--", name, "=")))
      out.push(base::slice(a, base::length(name) + 3));
  });
  return out;
}

/** A whole number from `min` in the option's own unit, as `unit` of the caller's. A limit that is not understood ends the start. */
static base::Opt<double> amount(base::Array<std::string> args, const std::string& name, double min, double unit) {
  const auto given = option(args, name);
  if (!given.has() && !args.includes(base::cat("--", name))) return base::none;
  static thread_local const base::RegExp digits("^[0-9]{1,9}$");
  if (!given.has() || !digits.test(*given) || base::toNumber(*given) < min)
    throw base::Error(base::cat("--", name, " must be a whole number, at least ", min));
  return base::toNumber(*given) * unit;
}

base::Ref<LimitsPatch> limitsOf(base::Array<std::string> args, bool open) {
  constexpr double MINUTE = 60000;
  constexpr double MEGABYTE = 1024 * 1024;
  const auto out = base::make<LimitsPatch>({});
  out->maxConnections = amount(args, "max-connections", 1);
  out->maxRooms = amount(args, "max-rooms", 1);
  out->maxSeats = amount(args, "max-seats", 0);
  out->maxAddressConnections = amount(args, "address-connections", 0);
  out->maxAddressRooms = amount(args, "address-rooms", 0);
  out->maxAddressSeats = amount(args, "address-seats", 0);
  out->addressSessionsPerMinute = amount(args, "address-players-per-minute", 0);
  out->addressWrongCodesPerMinute = amount(args, "address-wrong-codes-per-minute", 0);
  out->idleRoomMs = amount(args, "idle-room-minutes", 0, MINUTE);
  out->idleMatchMs = amount(args, "idle-match-minutes", 0, MINUTE);
  out->maxMatchLogBytes = amount(args, "match-log-mb", 0, MEGABYTE);
  out->maxLogBytes = amount(args, "logs-mb", 0, MEGABYTE);
  out->startDelayMs = amount(args, "start-delay-seconds", 0, 1000);
  if (const auto oneTeam = amount(args, "address-one-team", 0); oneTeam.has()) out->addressOneTeam = *oneTeam != 0;
  if (open && !out->idleRoomMs.has()) out->idleRoomMs = 15 * MINUTE;
  if (open && !out->idleMatchMs.has()) out->idleMatchMs = 5 * MINUTE;
  if (open && !out->startDelayMs.has()) out->startDelayMs = 5000;
  if (open && !out->addressOneTeam.has()) out->addressOneTeam = true;
  return out;
}

base::Ref<LoadingTimesPatch> loadingOf(base::Array<std::string> args, bool open) {
  const auto out = base::make<LoadingTimesPatch>({});
  out->capMs = amount(args, "loading-seconds", 1, 1000);
  if (open && !out->capMs.has()) out->capMs = 180000;
  if (open) out->step = 0.05;
  return out;
}

void refuseUnimplemented(base::Array<std::string> args) {
  const base::Array<std::string> refused{"accounts-db", "accounts-url", "accounts-secret-file", "rp-id",        "rp-name",
                                         "server-name", "privacy-url",  "imprint-url",          "registration", "user-verification",
                                         "queue-modes", "rated-queue",  "no-queue-bots",        "history-days", "inactive-days"};
  const auto given = refused.find([&](const std::string& name) {
    return args.some([&](const std::string& a) { return a == "--" + name || base::startsWith(a, "--" + name + "="); });
  });
  if (given.has()) throw base::Error(base::cat("--", *given, ": this server has no accounts and no queues yet"));
}

static void main(base::Array<std::string> args) {
  refuseUnimplemented(args);
  // --lan: a game hosted for the local network (the game starts the server so when its player hosts). It listens on
  // every interface, holds one room that everybody who connects sits down in, and announces it to the network.
  const bool lan = args.includes("--lan");
  const auto portArg = option(args, "port");
  const double port = portArg.has() ? base::toNumber(*portArg) : lan ? net::LAN_PORT : 8787;
  if (!base::isInteger(port) || port < 0 || port > 65535) throw base::Error("--port must be a port number");
  const auto host = option(args, "host").orElse(lan ? "0.0.0.0" : "127.0.0.1");
  const auto staticDir = option(args, "static");
  if (staticDir.has() || args.includes("--static")) throw base::Error("--static: the match server no longer serves the client");
  const auto serverOptions = base::make<ServerOptions>({.port = port, .host = host});
  if (args.includes("--no-log")) {
    serverOptions->logDir = base::Null<std::string>{};
  } else {
    const auto logDir = option(args, "log-dir");
    const auto path = logDir.has() ? *logDir : DEFAULT_LOG_DIR();
    serverOptions->logDir = std::filesystem::absolute(path.empty() ? "." : path).lexically_normal().string();
  }
  serverOptions->trustProxy = args.includes("--trust-proxy");
  serverOptions->publicStatus = args.includes("--public-status");
  const bool open = !lan && (*serverOptions->trustProxy || !(host == "localhost" || isLoopback(host)));
  serverOptions->limits = limitsOf(args, open);
  serverOptions->loading = loadingOf(args, open);
  serverOptions->prepare = true;
  const double drainMs = amount(args, "drain-minutes", 0, 60000).orElse(0);
  // Two options main.ts did not have, for checks from outside (the TypeScript tests set them through startServer):
  // --seed fixes the seed of every match, --speed the pace of the matches' clock (1 is real time).
  const auto seedArg = option(args, "seed");
  if (seedArg.has()) {
    const double seed = base::toNumber(*seedArg);
    if (!base::isInteger(seed) || seed < 1) throw base::Error("--seed must be a positive whole number");
    serverOptions->seed = seed;
  }
  const auto speedArg = option(args, "speed");
  if (speedArg.has()) {
    const double speed = base::toNumber(*speedArg);
    if (!base::isFinite(speed) || speed <= 0) throw base::Error("--speed must be a positive number");
    serverOptions->speed = speed;
  }
  const auto origins = options(args, "origin");
  // The game sends no Origin, only web pages do. A server for strangers lets no page make its visitors connect.
  if (origins.length() > 0 || open) serverOptions->allowedOrigins = origins;
  if (lan) {
    serverOptions->singleRoom = true;
    const auto announceArg = option(args, "announce-port");
    const double announce = announceArg.has() ? base::toNumber(*announceArg) : net::LAN_PORT;
    if (!base::isInteger(announce) || announce < 0 || announce > 65535) throw base::Error("--announce-port must be a port number");
    // 0: a hosted game nobody is told about (checks; players then join by address only).
    if (announce > 0) serverOptions->announcePort = announce;
  }
  const auto server = startServer(serverOptions);
  base::consoleLog(base::cat("Cyberlane match server on ", server->wsUrl));
  if (open) base::consoleLog("  open to strangers: rooms and matches nobody uses are ended, web pages only from --origin");
  if (open && !*serverOptions->trustProxy)
    base::consoleLog("  players reach it without encryption: whoever can read along can take over a seat (README.md, On a public address)");
  if (lan) base::consoleLog(base::cat("  hosting for the local network: ", net::lanAddress(), ":", server->port));
  const auto stopping = base::make<bool>(false);
  const auto stopped = base::make<bool>(false);
  const auto stop = [=](double waitMs) {
    if (!*stopping) base::consoleLog("stopping");
    *stopping = true;
    server->shutdown(waitMs, [=] {
      *stopped = true;
      server->close();
      net::stop();
    });
  };
  // --exit-with-parent: the server of a game that hosts never outlives that game, however the game ended.
  if (args.includes("--exit-with-parent")) {
    const double parent = net::parentProcess();
    const auto watch = net::setInterval(
        [=] {
          if (net::parentProcess() == parent) return;
          if (!*stopping) base::consoleLog("the game that started this server is gone");
          stop(0);
        },
        1000);
    watch->unref();
  }
  net::onInterrupt([=] { stop(drainMs); });
  // The outermost boundary: a fault that got past every handler is logged, and the server goes on serving.
  for (;;) {
    try {
      net::run();
      break;
    } catch (const std::exception& err) {
      base::consoleError(base::cat("internal error, the server goes on: ", err.what()));
      if (*stopped) break;
    }
  }
  // However the loop ended, the server ends with it.
  server->close();
}

double runMain(base::Array<std::string> args) {
  try {
    main(args);
  } catch (const std::exception& err) {
    base::consoleError(err.what());
    return 1;
  }
  return 0;
}

}  // namespace cl::server
