import { ROOM_AUTOMATION_LEVELS } from "@cyberlane/protocol";
import type { ModeInfo, RoomInfo } from "@cyberlane/protocol";
import { ENFORCEMENT_NOTE, LEVEL_LABEL, LEVEL_TEXT } from "../scripts/levels.ts";
import { mapLabel, modeLabel, playModel } from "./playModel.ts";
import { operativeModel } from "./operativeModel.ts";

export function roomModel(room: RoomInfo, modes: readonly ModeInfo[]) {
  const queue = room.kind === "queue";
  const running = room.state === "running";
  const canConfigure = !queue && !running && room.isHost;
  const level = room.automation ?? "full";
  const own = room.seats.find((seat) => seat.seat === room.you);
  const mapOptions = playModel(modes, room);
  const teamName = (team: "A" | "B"): string => team === "A" ? "Magenta" : "Lime";
  return {
    code: queue ? room.ranked ? "Ranked match" : "Queue match" : room.code,
    context: queue ? `${modeLabel(room.mode)} · ${mapLabel(room.map)}` : `Host: ${room.hostName}`,
    queue, running, canConfigure,
    seated: !!own,
    picker: queue ? null : operativeModel(own?.figure ?? null, running, room.seats, room.you),
    pickerTitle: own ? "Choose your operative" : "Take a seat to choose an operative",
    pickerDescription: "Your pick sets your look and voice. Everyone starts with the same stats. Buy Programs and stat upgrades in the match shop.",
    summary: `${modeLabel(room.mode)} · ${mapLabel(room.map)} · ${room.bots === "default" ? "Bots without Programs" : "Bots with Programs"}`,
    modes: mapOptions.modes,
    maps: mapOptions.maps,
    mode: room.mode,
    map: room.map,
    bots: room.bots,
    level,
    levelLabel: LEVEL_LABEL[level],
    levelText: LEVEL_TEXT[level],
    levels: ROOM_AUTOMATION_LEVELS.map((value) => ({ value, label: LEVEL_LABEL[value] })),
    enforcement: `${queue ? "Set by the server for this mode." : room.isHost ? "You set it as the host." : "Set by the host."} ${ENFORCEMENT_NOTE}`,
    watching: room.watching.length ? `Without a seat: ${room.watching.join(", ")}` : "",
    result: room.lastWinner ? `Last match: ${room.lastWinner === "draw" ? "draw" : `Team ${teamName(room.lastWinner)} won`}` : "",
    status: running ? own ? "Joining match…" : "Match in progress" : canConfigure || queue ? "" : "Waiting for host",
    teams: (["A", "B"] as const).map((team) => {
      const seats = room.seats.filter((seat) => seat.team === team);
      return {
        team,
        name: teamName(team),
        count: `${seats.filter((seat) => seat.human).length}/${seats.length}`,
        seats: seats.map((seat) => ({
          id: seat.seat,
          own: seat.seat === room.you,
          figure: seat.figure,
          name: seat.human?.name ?? `Bot · ${seat.bot} (${seat.lane})`,
          canSit: !seat.human && !queue && !running,
          tier: seat.human?.tier ?? (seat.human?.account ? "Account" : ""),
          reconnecting: seat.human?.connected === false,
          claim: seat.human?.script ? {
            ...seat.human.script,
            shortHash: seat.human.script.hash.slice(0, 12),
            levelLabel: LEVEL_LABEL[seat.human.script.level],
          } : null,
        })),
      };
    }),
  };
}

export type RoomView = ReturnType<typeof roomModel>;
