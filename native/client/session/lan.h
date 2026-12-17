// A game in the local network, without accounts: one player hosts, the others join by the host's address or from the
// list of hosts their game hears in the network. New with the engine's game (the browser's had rooms on one server).
//
// Hosting: the game starts the match server delivered with it as a program of its own (`cyberlane_server --lan`),
// bound to every interface of the machine, waits until the server says that it listens, connects to it and opens
// the server's one room. Joining: the game leaves its own server, connects to the host's and is put into that room
// by the server. When a game in the network ends, for whatever reason, the game goes back to its own server and the
// menu says in plain words what happened.
//
// This file holds what does not touch the session: the server's program, the list of hosts heard, the reading of a
// typed address, the words. session.cpp moves the connection and the screens.
#pragma once

#include <string>

#include "base/base.h"
#include "net/lan.h"
#include "net/process.h"

namespace cl::client {

using Json = base::Record<base::Json>;

struct LanOptions {
  /** The match server's program; empty where the installation has none (the game then joins, and cannot host). */
  std::string serverProgram = "";
  /** A directory the game may write to: the hosted server's output (`lan-server.log`) and its match logs. */
  std::string logDir = "";
  /** The port a hosted game listens on (TCP) and games are announced on (UDP). */
  double port = net::LAN_PORT;
};
CL_FIELDS(LanOptions, serverProgram, logDir, port);

/**
 * Off: no game in the network. Starting: the own server is starting. Hosting: this game hosts. Joining: connecting
 * to a host. Joined: in a host's room or match.
 */
CL_ENUM(LanState, Off, Starting, Hosting, Joining, Joined);

/** An address a player typed, read: where to connect and how it is shown. */
struct LanTarget {
  std::string host;
  double port;
  /** ws://host:port/ws */
  std::string url;
  /** host:port */
  std::string shown;
};
CL_FIELDS(LanTarget, host, port, url, shown);

/**
 * Reads what a player typed into the address field: `192.168.1.20`, `192.168.1.20:8777`, a machine's name with or
 * without a port, also with `ws://` before and `/ws` after it. Null for what is none of these.
 */
base::Null<base::Ref<LanTarget>> parseLanAddress(std::string text, double defaultPort);

/** Why a host could not be reached, in the player's words. `why` is TransportEventClose::why, or one of the session's own. */
std::string lanFailureText(std::string why, base::Ref<LanTarget> target);

/** A game heard in the network. */
struct LanGame {
  /** host:port, what LanJoin takes. */
  std::string address;
  /** The host's player name. */
  std::string name;
  /** "4v4 · District · 2/8 players". */
  std::string line;
  /** False for a host of another version of the game. */
  bool joinable;
  double seenAt;
};
CL_FIELDS(LanGame, address, name, line, joinable, seenAt);

CL_ENUM(LanHostCheck, waiting, ready, failed);

class LanDesk {
 public:
  LanState state = LanState::Off;
  /** The address field as typed. */
  std::string typed = "";
  /** Why hosting or joining did not work; shown at home until the next try. */
  std::string error = "";
  /** What ended the last game in the network ("The host ended the game."); shown at home until the next try. */
  std::string notice = "";
  /** Joining and Joined: the host. */
  base::Null<base::Ref<LanTarget>> target = base::none;
  /** Starting: when the server was started. Joining: when the try began. */
  double since = 0;
  /** Hosting and Joined: when the connection was found closed, or null while it is open. */
  base::Null<double> lostAt = base::none;
  const base::Ref<LanOptions> options;

  explicit LanDesk(base::Ref<LanOptions> options);

  bool canHost();
  /** Starts the match server for the local network. False, with `error` set, if it cannot be started. */
  bool startHost(double now);
  /** Starting: has the server said that it listens? `failed` sets `error` and ends the server. */
  LanHostCheck checkHost(double now);
  /** True while the own server runs. */
  bool hostRuns();
  /** Ends the own server, if there is one. */
  void stopHost(double now);
  /** The own server's address for this game itself. */
  std::string hostUrl();
  /** What the host's friends type: this machine's address in the network and the port. */
  std::string hostAddress();

  /** Takes the announcements that arrived and forgets hosts not heard for a while. */
  void listen(double now);
  /** What the menu shows (view::Lan). */
  Json frame(double now);

 private:
  base::Opt<base::Ref<net::ChildProcess>> server = base::none;
  base::Opt<base::Ref<net::LanListener>> listener = base::none;
  bool listenerTried = false;
  base::Array<base::Ref<LanGame>> games = {};
  /** This machine's address in the network, asked once per hosting. */
  std::string ownAddress = "";
  /** When the own server was last ended, on the client's clock (its announcements linger for a moment). */
  double ownEndedAt = -base::Infinity;
};

}  // namespace cl::client
