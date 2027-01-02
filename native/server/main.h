// cyberlane_server [--port 8787] [--host 127.0.0.1] [--log-dir <dir>] [--no-log] [--origin <https://host>]... [--trust-proxy]
//                  [--lan [--announce-port 8777]] [--exit-with-parent] [--seed <n>] [--speed <x>]
//                  [--public-status] [--drain-minutes <n>] and the limits (README.md)
// Starts the match server (packages/server/src/main.ts). The options of that server's accounts and queues are
// refused: this one has neither yet, and a server that took them would only seem to have them.
#pragma once

#include <string>

#include "base/base.h"
#include "server/server.h"

namespace cl::server {

std::string DEFAULT_LOG_DIR();

/** Throws for an option of the TypeScript server's accounts and queues, which this server does not have. */
void refuseUnimplemented(base::Array<std::string> args);

/**
 * The options that set the server's limits. A server for strangers (`open`: it listens beyond this machine or stands
 * behind a proxy, and is no game hosted for the local network) also ends what nobody uses, gives a room a moment to see
 * what its host changed and keeps players of one address in one team, unless told otherwise; a player's own server does
 * not: it waits for its player. Throws for a value that is no limit.
 */
base::Ref<LimitsPatch> limitsOf(base::Array<std::string> args, bool open);

/**
 * How long a match waits for its players to load. Among strangers three minutes, and only for whoever gets on: at least
 * 5 % within the time a stalled player is given. Elsewhere DEFAULT_LOADING.
 */
base::Ref<LoadingTimesPatch> loadingOf(base::Array<std::string> args, bool open);

/**
 * The program: starts the server for these arguments (the command line without the program's name), runs the loop
 * until SIGINT or SIGTERM, and returns the exit code (1 after an error, whose message it prints). The first signal lets
 * running matches end for as long as --drain-minutes says (0 unless given), a second one ends them. A fault that gets
 * past every handler while it serves is printed, and it serves on.
 */
double runMain(base::Array<std::string> args);

}  // namespace cl::server
