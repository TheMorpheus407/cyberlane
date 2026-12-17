// Queue and party from the client's side: the three server messages that concern them folded into one state, and
// the client messages as methods. It owns no connection: it is given a `send` and is fed the server's messages, so
// it works on the game's existing connection (src/net.ts) as well as on the one the demo page opens.
#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"

namespace cl::client {

struct MatchmakingState {
  /** True once the server has welcomed this connection as an account's. */
  bool account;
  base::Null<base::Ref<protocol::PartyInfo>> party;
  /** The running search, or null. */
  base::Null<base::Ref<protocol::QueueStatus>> queue;
  /** The result of the last queue match, until the next search starts. */
  base::Null<base::Ref<protocol::MatchResult>> result;
  /** The last refusal that concerns queue or party, as text for the player. */
  base::Null<std::string> error;
};
CL_FIELDS(MatchmakingState, account, party, queue, result, error);

struct SetPatch {
  base::Opt<bool> account = base::none;
  base::Opt<base::Null<base::Ref<protocol::PartyInfo>>> party = base::none;
  base::Opt<base::Null<base::Ref<protocol::QueueStatus>>> queue = base::none;
  base::Opt<base::Null<base::Ref<protocol::MatchResult>>> result = base::none;
  base::Opt<base::Null<std::string>> error = base::none;
};
CL_FIELDS(SetPatch, account, party, queue, result, error);

class Matchmaking {
 public:
  base::Ref<MatchmakingState> state =
      base::make<MatchmakingState>({.account = false, .party = base::none, .queue = base::none, .result = base::none, .error = base::none});

 private:
  const base::Fn<void(protocol::ClientMessage msg)> send;
  const base::Array<base::Fn<void(base::Ref<MatchmakingState> state)>> listeners = {};

 public:
  explicit Matchmaking(base::Fn<void(protocol::ClientMessage msg)> send);
  void onChange(base::Fn<void(base::Ref<MatchmakingState> state)> fn);

 private:
  void set(base::Ref<SetPatch> patch);

 public:
  /** Feed every server message through this. Returns true if the message was about queue, party or a result. */
  bool handle(protocol::ServerMessage msg);

  /** The connection dropped: a search and a party do not survive that on the server. */
  void disconnected();

  void search(std::string mode);
  void cancel();
  void createParty();
  void joinParty(std::string code);
  void leaveParty();
};

std::string resultText(base::Ref<protocol::MatchResult> r);

}  // namespace cl::client
