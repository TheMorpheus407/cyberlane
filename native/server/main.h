// cyberlane_server [--port 8787] [--host 127.0.0.1] [--log-dir <dir>] [--no-log] [--origin <https://host>]... [--trust-proxy]
//                  [--lan [--announce-port 8777]] [--exit-with-parent] [--seed <n>] [--speed <x>]
// Starts the match server (packages/server/src/main.ts). The options of that server's accounts and queues are
// refused: this one has neither yet, and a server that took them would only seem to have them.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::server {

std::string DEFAULT_LOG_DIR();

/** Throws for an option of the TypeScript server's accounts and queues, which this server does not have. */
void refuseUnimplemented(base::Array<std::string> args);

/**
 * The program: starts the server for these arguments (the command line without the program's name), runs the loop
 * until SIGINT or SIGTERM, and returns the exit code (1 after an error, whose message it prints). A fault that gets
 * past every handler while it serves is printed, and it serves on.
 */
double runMain(base::Array<std::string> args);

}  // namespace cl::server
