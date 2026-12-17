// Queue and party from the client's side: the three server messages that concern them folded into one state, and
// the client messages as methods. It owns no connection: it is given a `send` and is fed the server's messages, so
// it works on the game's existing connection (src/net.ts) as well as on the one the demo page opens.
#include "client/account/matchmaking.h"

#include "protocol/messages.h"

namespace cl::client {

static base::Record<std::string, protocol::ErrorCode> ERRORS();

static base::Record<std::string, protocol::ErrorCode> ERRORS() {
  static thread_local const base::Record<std::string, protocol::ErrorCode> value = {
      {protocol::ErrorCode::accountRequired, "Sign in to use the queue."},
      {protocol::ErrorCode::badTicket, "The sign-in for this connection has expired. Reconnect."},
      {protocol::ErrorCode::inRoom, "Leave the room first."},
      {protocol::ErrorCode::inQueue, "You are already searching."},
      {protocol::ErrorCode::notQueued, "You are not searching."},
      {protocol::ErrorCode::unknownMode, "This server has no queue for that mode."},
      {protocol::ErrorCode::unknownParty, "No party has this code."},
      {protocol::ErrorCode::partyFull, "The party is full."},
      {protocol::ErrorCode::notLeader, "Only the party's leader starts the search."},
      {protocol::ErrorCode::partyTooLarge, "The party is larger than a team of this mode."},
      {protocol::ErrorCode::partyNotReady, "Somebody in the party is not connected, not signed in, or still in a room."},
  };
  return value;
}

Matchmaking::Matchmaking(base::Fn<void(protocol::ClientMessage msg)> send) : send(send) {}

void Matchmaking::onChange(base::Fn<void(base::Ref<MatchmakingState> state)> fn) {
  listeners.push(fn);
}

void Matchmaking::set(base::Ref<SetPatch> patch) {
  state = base::make<MatchmakingState>(*state);
  if (patch->account.has()) state->account = *patch->account;
  if (patch->party.has()) state->party = *patch->party;
  if (patch->queue.has()) state->queue = *patch->queue;
  if (patch->result.has()) state->result = *patch->result;
  if (patch->error.has()) state->error = *patch->error;
  for (const auto& l : listeners) l(state);
}

/** Feed every server message through this. Returns true if the message was about queue, party or a result. */
bool Matchmaking::handle(protocol::ServerMessage msg) {
  switch (CL_GET(msg, t)) {
    case protocol::ServerMessageTag::welcome:
      set(base::make<SetPatch>({.account = msg.as<protocol::ServerMessageWelcome>()->account == true}));
      return false;
    case protocol::ServerMessageTag::party:
      set(base::make<SetPatch>({.party = msg.as<protocol::ServerMessageParty>()->party}));
      return true;
    case protocol::ServerMessageTag::queue: {
      const auto msgQueue = msg.as<protocol::ServerMessageQueue>();
      set(msgQueue->queue ? base::make<SetPatch>({.queue = msgQueue->queue, .error = base::Null<std::string>{base::none}})
                          : base::make<SetPatch>({.queue = base::Null<base::Ref<protocol::QueueStatus>>{base::none}}));
      return true;
    }
    case protocol::ServerMessageTag::result:
      set(base::make<SetPatch>({.result = base::Null<base::Ref<protocol::MatchResult>>{msg.as<protocol::ServerMessageResult>()->result}}));
      return true;
    case protocol::ServerMessageTag::error: {
      const auto text = ERRORS().get(msg.as<protocol::ServerMessageError>()->code);
      if (!text.has()) return false;
      set(base::make<SetPatch>({.error = base::Null<std::string>{*text}}));
      return true;
    }
    default:
      return false;
  }
}

/** The connection dropped: a search and a party do not survive that on the server. */
void Matchmaking::disconnected() {
  set(base::make<SetPatch>({.account = false,
                            .party = base::Null<base::Ref<protocol::PartyInfo>>{base::none},
                            .queue = base::Null<base::Ref<protocol::QueueStatus>>{base::none}}));
}

void Matchmaking::search(std::string mode) {
  set(base::make<SetPatch>({.result = base::Null<base::Ref<protocol::MatchResult>>{base::none}, .error = base::Null<std::string>{base::none}}));
  send(base::make<protocol::ClientMessageQueue>({.mode = mode}));
}

void Matchmaking::cancel() {
  send(base::make<protocol::ClientMessageUnqueue>({}));
}

void Matchmaking::createParty() {
  set(base::make<SetPatch>({.error = base::Null<std::string>{base::none}}));
  send(base::make<protocol::ClientMessageParty>({.op = protocol::ClientMessagePartyOp::create}));
}

void Matchmaking::joinParty(std::string code) {
  set(base::make<SetPatch>({.error = base::Null<std::string>{base::none}}));
  send(base::make<protocol::ClientMessagePartyJoin>({.op = protocol::ClientMessagePartyJoinOp::join, .code = base::toUpperCase(base::trim(code))}));
}

void Matchmaking::leaveParty() {
  send(base::make<protocol::ClientMessageParty>({.op = protocol::ClientMessagePartyOp::leave}));
}

std::string resultText(base::Ref<protocol::MatchResult> r) {
  const std::string what = r->outcome == protocol::MatchResultOutcome::aborted ? "The match was aborted; your rating is unchanged."
                           : r->outcome == protocol::MatchResultOutcome::win   ? "Victory."
                           : r->outcome == protocol::MatchResultOutcome::loss  ? "Defeat."
                                                                               : "A draw.";
  const std::string left = r->left ? " You left before the end, which counts as a defeat." : "";
  const std::string tier = !r->ranked || r->tierAfter == base::none ? ""
                           : r->tierBefore == r->tierAfter          ? base::cat(" Tier: ", *r->tierAfter, ".")
                                                                    : base::cat(" Tier: ", r->tierBefore.orElse("null"), " to ", *r->tierAfter, ".");
  return base::cat(what, left, tier);
}

}  // namespace cl::client
