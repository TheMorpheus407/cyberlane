// The one door between the game's logic and whatever shows it. The Unreal modules include this directory and
// nothing else of native/; nothing in native/ includes the engine.
//
//     auto client = cl::view::Client::create(config);
//     every drawn frame:
//         client->send(intent);                 // any number, as the player acts
//         const Frame& frame = client->advance(secondsSinceLastFrame);
//         draw(frame); play(frame.events);      // valid until the next advance()
//
// The client owns the connection, the timeline, prediction, the shop's and the interface's logic. It never blocks:
// advance() takes what has arrived from the network, steps its clocks and builds the frame.
#pragma once

#include <memory>
#include <string>

#include "client/view/frame.h"
#include "client/view/intents.h"
#include "client/view/words.h"

namespace cl::view {

struct ClientConfig {
  /** Directory of the game's content (content/ of the repository as shipped). */
  std::string contentDir;
  /** Directory the client may write to: settings, key bindings, build orders, the session token. */
  std::string userDir;
  /** WebSocket URL of the match server; empty to stay offline until an intent connects. */
  std::string serverUrl;
  /** A tape to play back instead of connecting (what one client received and did: port/client/record.ts); empty for a live client. */
  std::string replayFile;
  /**
   * A game in the local network (intents LanHost and LanJoin; Frame::lan). `lanServer` is the match server's program
   * delivered with the game, which the client starts when its player hosts; empty where there is none (the game then
   * joins and cannot host). `lanLogDir` takes that server's output and match logs (empty: `userDir`). `lanPort` is
   * the port a hosted game listens on and is announced on; 0 for the usual one (8777).
   */
  std::string lanServer;
  std::string lanLogDir;
  int lanPort = 0;
  /**
   * The words in the player's language (words.h), the same object the widgets use; null for plain English. A client that
   * has them keeps the player's choice of the language in `userDir` and lists it among the settings (id "language").
   */
  std::shared_ptr<Words> words;
};

class Client {
 public:
  virtual ~Client() = default;

  /** The real client (defined in native/client; links the rules core, the protocol and the network). */
  static std::unique_ptr<Client> create(const ClientConfig& config);

  /**
   * Steps the client by `seconds` of real time and returns the frame to draw. The reference and everything it
   * points to stay valid until the next call.
   */
  virtual const Frame& advance(double seconds) = 0;

  /** The frame of the last advance() (an empty frame of phase Boot before the first). */
  virtual const Frame& frame() const = 0;

  /** Something the player did. Takes effect in the next advance(); never fails here (a refusal is a Rejected beat). */
  virtual void send(const Intent& intent) = 0;
};

}  // namespace cl::view
