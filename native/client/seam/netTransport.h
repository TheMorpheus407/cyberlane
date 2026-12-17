// The client's socket on native/net, and its small values in a file: the two things a client is handed besides the
// seam (native/client/session/connection.h: Transport, Store).
#pragma once

#include <string>

#include "base/base.h"
#include "client/session/connection.h"

namespace cl::client {

/**
 * One WebSocket of native/net behind the client's polled Transport. The socket's callbacks only append to a list;
 * `poll()` gives native/net's loop one turn without waiting (net::runOnce(0)) and hands the list out. A socket
 * that was dropped (`open` again, `close`) is terminated and what it still reports is ignored.
 */
base::Ref<Transport> createNetTransport();

/**
 * Small texts by key in one JSON file (`<directory>/client.json`): session token, settings, key bindings, build
 * orders. Read once; written when a value changed. A file that cannot be read or parsed is an empty store.
 */
base::Ref<Store> createFileStore(std::string directory);

/** A store that forgets with the process (tests, a tape's replay). */
base::Ref<Store> createMemoryStore();

}  // namespace cl::client
