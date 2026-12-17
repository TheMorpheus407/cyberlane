import type { RosterEntry, ViewEvent } from "@cyberlane/protocol";
import { playerName } from "./formatModel.ts";

export function killFeedModel(event: Extract<ViewEvent, { type: "kill" }>, roster: readonly RosterEntry[]) {
  const person = (seat: number) => {
    const entry = roster.find((p) => p.seat === seat);
    return { name: playerName(roster, seat), team: entry?.team, figure: entry?.figure };
  };
  return {
    attacker: event.killerSeat < 0 ? { name: "Defenses", team: undefined, figure: undefined } : person(event.killerSeat),
    victim: person(event.victimSeat),
    assists: event.assistSeats.length,
  };
}

export type KillFeedModel = ReturnType<typeof killFeedModel>;
