// Queue and party from the client's side: the three server messages that concern them folded into one state, and
// the client messages as methods. It owns no connection: it is given a `send` and is fed the server's messages, so
// it works on the game's existing connection (src/net.ts) as well as on the one the demo page opens.
import type { ClientMessage, ErrorCode, MatchResult, PartyInfo, QueueStatus, ServerMessage } from "@cyberlane/protocol";

export interface MatchmakingState {
  /** True once the server has welcomed this connection as an account's. */
  account: boolean;
  party: PartyInfo | null;
  /** The running search, or null. */
  queue: QueueStatus | null;
  /** The result of the last queue match, until the next search starts. */
  result: MatchResult | null;
  /** The last refusal that concerns queue or party, as text for the player. */
  error: string | null;
}

const ERRORS: Partial<Record<ErrorCode, string>> = {
  accountRequired: "Sign in to use the queue.",
  badTicket: "The sign-in for this connection has expired. Reconnect.",
  inRoom: "Leave the room first.",
  inQueue: "You are already searching.",
  notQueued: "You are not searching.",
  unknownMode: "This server has no queue for that mode.",
  unknownParty: "No party has this code.",
  partyFull: "The party is full.",
  notLeader: "Only the party's leader starts the search.",
  partyTooLarge: "The party is larger than a team of this mode.",
  partyNotReady: "Somebody in the party is not connected, not signed in, or still in a room.",
};

export class Matchmaking {
  state: MatchmakingState = { account: false, party: null, queue: null, result: null, error: null };
  private readonly send: (msg: ClientMessage) => void;
  private readonly listeners: ((state: MatchmakingState) => void)[] = [];

  constructor(send: (msg: ClientMessage) => void) {
    this.send = send;
  }

  onChange(fn: (state: MatchmakingState) => void): void {
    this.listeners.push(fn);
  }

  private set(patch: Partial<MatchmakingState>): void {
    this.state = { ...this.state, ...patch };
    for (const l of this.listeners) l(this.state);
  }

  /** Feed every server message through this. Returns true if the message was about queue, party or a result. */
  handle(msg: ServerMessage): boolean {
    switch (msg.t) {
      case "welcome":
        this.set({ account: msg.account === true });
        return false;
      case "party":
        this.set({ party: msg.party });
        return true;
      case "queue":
        this.set(msg.queue ? { queue: msg.queue, error: null } : { queue: null });
        return true;
      case "result":
        this.set({ result: msg.result });
        return true;
      case "error": {
        const text = ERRORS[msg.code];
        if (text === undefined) return false;
        this.set({ error: text });
        return true;
      }
      default:
        return false;
    }
  }

  /** The connection dropped: a search and a party do not survive that on the server. */
  disconnected(): void {
    this.set({ account: false, party: null, queue: null });
  }

  search(mode: string): void {
    this.set({ result: null, error: null });
    this.send({ t: "queue", mode });
  }

  cancel(): void {
    this.send({ t: "unqueue" });
  }

  createParty(): void {
    this.set({ error: null });
    this.send({ t: "party", op: "create" });
  }

  joinParty(code: string): void {
    this.set({ error: null });
    this.send({ t: "party", op: "join", code: code.trim().toUpperCase() });
  }

  leaveParty(): void {
    this.send({ t: "party", op: "leave" });
  }
}

export function resultText(r: MatchResult): string {
  const what = r.outcome === "aborted" ? "The match was aborted; your rating is unchanged." : r.outcome === "win" ? "Victory." : r.outcome === "loss" ? "Defeat." : "A draw.";
  const left = r.left ? " You left before the end, which counts as a defeat." : "";
  const tier = !r.ranked || r.tierAfter === null ? "" : r.tierBefore === r.tierAfter ? ` Tier: ${r.tierAfter}.` : ` Tier: ${r.tierBefore} to ${r.tierAfter}.`;
  return `${what}${left}${tier}`;
}
