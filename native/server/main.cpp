// cyberlane_server [--port 8787] [--host 127.0.0.1] [--log-dir <dir>] [--no-log] [--origin <https://host>]... [--trust-proxy]
//                  [--lan [--announce-port 8777]] [--exit-with-parent] [--seed <n>] [--speed <x>]
// Starts the match server (packages/server/src/main.ts). The options of that server's accounts and queues are
// refused: this one has neither yet, and a server that took them would only seem to have them.
#include "server/main.h"

#include <exception>
#include <filesystem>

#include "base/host.h"
#include "net/lan.h"
#include "net/loop.h"
#include "net/process.h"
#include "server/server.h"

namespace cl::server {

static base::Opt<std::string> option(base::Array<std::string> args, const std::string& name);
static base::Array<std::string> options(base::Array<std::string> args, const std::string& name);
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
  serverOptions->prepare = true;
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
  if (origins.length() > 0) serverOptions->allowedOrigins = origins;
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
  if (lan) base::consoleLog(base::cat("  hosting for the local network: ", net::lanAddress(), ":", server->port));
  const auto stopped = base::make<bool>(false);
  const auto stop = [=] {
    *stopped = true;
    base::consoleLog("stopping");
    server->close();
    net::stop();
  };
  // --exit-with-parent: the server of a game that hosts never outlives that game, however the game ended.
  if (args.includes("--exit-with-parent")) {
    const double parent = net::parentProcess();
    const auto watch = net::setInterval(
        [=] {
          if (net::parentProcess() == parent) return;
          base::consoleLog("the game that started this server is gone");
          stop();
        },
        1000);
    watch->unref();
  }
  net::onInterrupt(stop);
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
