// A player's session: survives a dropped connection for a grace period, so that a reconnect with the session
// token lands on the same seat. Rate limiting belongs to the connection (see server.ts), not the session.
#pragma once

#include <string>

#include "base/base.h"
#include "net/loop.h"
#include "net/websocket.h"
#include "protocol/messages.h"
#include "protocol/snapshot.h"
#include "sim/systems/events.h"

namespace cl::server {

class Room;

struct TrafficStats {
  double viewMessages;
  double viewBytes;
  double keyMessages;
  double keyBytes;
  double maxViewBytes;
  double skippedViews;
};
CL_FIELDS(TrafficStats, viewMessages, viewBytes, keyMessages, keyBytes, maxViewBytes, skippedViews);

struct SessionAccount {
  std::string id;
  std::string sessionRef;
};
CL_FIELDS(SessionAccount, id, sessionRef);

/**
 * A connection with more than this unsent is dropped: whoever reads nothing at all would otherwise make the server keep
 * every answer for it. Far above what a slow line needs, whose views are skipped long before (session.cpp).
 */
inline constexpr double MAX_UNSENT_BYTES = 2 * 1024 * 1024;

/** Sends one message's text; drops the connection instead if it has stopped taking what it is sent. */
void deliver(base::Ref<net::WebSocket> ws, const std::string& text);

class Session {
 public:
  base::Null<base::Ref<net::WebSocket>> socket = base::none;
  base::Null<base::Ref<Room>> room = base::none;
  /** Timer that removes the session after its connection dropped and no reconnect came. */
  base::Null<base::Ref<net::Timer>> graceTimer = base::none;
  const base::Ref<protocol::ViewEncoder> encoder = base::create<protocol::ViewEncoder>();
  const base::Ref<TrafficStats> traffic =
      base::make<TrafficStats>({.viewMessages = 0, .viewBytes = 0, .keyMessages = 0, .keyBytes = 0, .maxViewBytes = 0, .skippedViews = 0});

  const std::string token;
  /** What the player's address counts as (callers.h), of the connection it has or had last. */
  std::string address;
  /** For a guest: what the client typed (sanitised). For an account: the account's name as the server holds it. */
  std::string name;
  /** `name` as the room shows it (Room::nameMember); meaningless outside a room. */
  std::string roomName;
  /** The Operative this player chose in a room's lobby, or null (the seat then takes one from the rotation). */
  base::Null<protocol::FigureId> figure = base::none;
  /**
   * The script package this player's client said it will run, or null. A statement of the client, not a proof:
   * the server shows it to the room and checks nothing but its form and its level against the room's.
   */
  base::Null<base::Ref<protocol::ScriptClaim>> script = base::none;
  /**
   * The account this session proved with a room ticket, or null for a guest. `sessionRef` is the handle of the
   * account session the ticket came from, so that signing out there ends this session too.
   */
  base::Null<base::Ref<SessionAccount>> account = base::none;

  Session(std::string token, std::string name);

  bool connected();

  void send(protocol::ServerMessage msg);

  /** Sends a window's view, delta-encoded against the last one this connection received. `shared`: the match's. */
  void sendView(protocol::Snapshot snapshot, base::Array<sim::ViewEvent> events, base::Ref<protocol::SharedDeltas> shared);
};

}  // namespace cl::server
