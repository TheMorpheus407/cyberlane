// Scripts in the native client: the library of packages, what the room is told about the chosen one, and the
// script of the running match. What packages/client/src/scripts/center.ts is; the session owns one.
//
// The browser loaded the script host and the examples on demand, when the player opened the Scripts tile or when
// a package was chosen in an earlier visit. Here the host is linked into the game; the library is still built at
// the same two moments (the tile's first opening, or at once when a choice is stored), so the tile's note says what
// the browser's said. The player's own packages are kept in the client's store (client.json in the user folder),
// under the browser's key; the examples are content/scripts as the game ships it.
#pragma once

#include <string>

#include "base/base.h"
#include "client/scripts/library.h"
#include "client/scripts/matchScripts.h"
#include "client/session/connection.h"
#include "protocol/messages.h"
#include "script/host.h"

namespace cl::client {

/** The library's storage on the client's store (the browser's localStorage). */
class StoreKeyValues : public KeyValueStore {
 public:
  explicit StoreKeyValues(base::Ref<Store> store) : store(store) {}
  base::Null<std::string> getItem(std::string key) override { return store->get(key); }
  void setItem(std::string key, std::string value) override { store->set(key, value); }

 private:
  const base::Ref<Store> store;
};

/** The script host's checks as the library asks for them (hostApi.ts checkPackage and lock). */
class HostChecks : public PackageChecks {
 public:
  base::Array<std::string> checkPackage(base::Ref<script::ScriptPackage> pkg, base::Opt<base::Json> params = base::none) override;
  base::Ref<LockResult> lock(base::Ref<script::ScriptPackage> pkg, base::Opt<base::Json> params = base::none) override;
};

/** The packages of content/scripts, put together as the league's loader does (hostApi.ts examples). */
base::Array<base::Ref<script::ScriptPackage>> examplePackages();

/** A package's name and the actions its keys stand for (manifest "keys"). */
struct ScriptKeySource {
  std::string name;
  base::Array<base::Ref<script::KeyAction>> actions;
};
CL_FIELDS(ScriptKeySource, name, actions);

/**
 * What a script would be told at the start of a 1v1 on Backstreet, from the game's content: for the editor's
 * "Check", which loads a package and runs its `on_start` before any match exists (hostApi.ts trialInit).
 */
base::Ref<script::ScriptInit> trialInit();

class ScriptCenter {
 public:
  /** The library, once it is built (load). */
  base::Null<base::Ref<ScriptLibrary>> library = base::none;
  /** Why building the library failed, if it did. */
  base::Null<std::string> loadError = base::none;

  /** `send` hands a message to the server (the connection's send). */
  ScriptCenter(base::Ref<Store> store, base::Fn<void(protocol::ClientMessage message)> send);

  /** True once the library was asked for. */
  bool requested() const { return asked; }

  /** Builds the library; safe to call again. */
  void load();

  /** The level that counts for the chosen package right now: the room's, or null outside a room. */
  base::Null<protocol::AutomationLevelName> roomLevel();

  /** Why the chosen package will not run in the current room, or null. */
  base::Null<std::string> refusal();

  /** The connection was (re)opened and greeted: the server knows nothing about this client's choice. */
  void welcomed();
  void disconnected();

  /** The room changed (entered, left, the host set another level, the match started or ended). */
  void roomChanged(base::Null<base::Ref<protocol::RoomInfo>> room);

  /**
   * A match starts: the chosen package is locked (copied, hashed, the library closed), checked against the level of
   * the match and started. `keys` are the package's key actions as the player bound them.
   */
  base::Ref<MatchScripts> beginMatch(base::Ref<protocol::MatchStart> match, base::Null<base::Ref<ScriptKeys>> keys, base::Ref<ScriptGameHooks> hooks,
                                     std::string pauseKey);

  /** The match is over or was left: its script ends and the library opens again. */
  void endMatch();

  /** The script side of the running match, or null. */
  base::Null<base::Ref<MatchScripts>> current() const { return match; }

  /** The name and key actions of the chosen package (in a match: the locked one), for the key list; null without one. */
  base::Null<base::Ref<ScriptKeySource>> chosenKeys();

  /** A number that changes whenever the library or the room changed (the key list follows the chosen package). */
  double revision() const { return changes; }

 private:
  /** Tells the server which package this client will run: the chosen one if it fits the room, otherwise none. */
  void syncClaim();
  bool hasStoredChoice();

  const base::Ref<Store> store;
  const base::Fn<void(protocol::ClientMessage message)> send;
  bool asked = false;
  base::Null<base::Ref<protocol::RoomInfo>> room = base::none;
  bool connected = false;
  /** What the server was last told on this connection (JSON), so that nothing is sent twice. */
  base::Null<std::string> told = base::none;
  base::Null<base::Ref<MatchScripts>> match = base::none;
  double changes = 0;
};

}  // namespace cl::client
