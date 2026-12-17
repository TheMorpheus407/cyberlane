import { test } from "node:test";
import assert from "node:assert/strict";
import type { ModeInfo, RoomInfo } from "@cyberlane/protocol";
import { homeModel, playModel } from "../src/menu/playModel.ts";
import { operativeModel, previewLine } from "../src/menu/operativeModel.ts";
import { roomModel } from "../src/menu/roomModel.ts";

const modes: ModeInfo[] = [
  { id: "4v4", maps: ["district"], windowTicks: 3, teamSize: 4, automation: "full" },
  { id: "1v1", maps: ["backstreet"], windowTicks: 3, teamSize: 1, automation: "full" },
];
const room: RoomInfo = {
  code: "ABCD", mode: "4v4", map: "district", state: "lobby", hostName: "Host", isHost: true,
  you: 2, seats: [
    { seat: 2, slot: 2, team: "A", human: { name: "Host", connected: true }, bot: "burst", lane: "top", figure: "lux" },
    { seat: 3, slot: 3, team: "B", human: null, bot: "tank", lane: "top", figure: "lux" },
  ],
  watching: [], lastWinner: null, bots: "programs", automation: "full",
};

test("Quick play uses the smallest duel mode while room creation keeps the chosen legal map", () => {
  assert.equal(playModel(modes, { mode: "", map: "" }).mode, "4v4");
  assert.deepEqual(playModel(modes, { mode: "4v4", map: "district" }).quick, { mode: "1v1", map: "backstreet" });
  assert.equal(playModel(modes, { mode: "1v1", map: "district" }).map, "backstreet");
  assert.equal(playModel([], { mode: "", map: "" }).quick, null);
});

test("The room view has ten distinct Operatives, with a featured selection and other seat markers", () => {
  const view = roomModel(room, modes);
  assert.equal(view.picker?.featured.id, "lux");
  assert.equal(new Set(view.picker?.cards.map((card) => card.id)).size, 10);
  assert.deepEqual(view.picker?.featured.others, [{ name: "bot tank", human: false, team: "B" }]);
  assert.equal(view.canConfigure, true);
  assert.equal(view.teams[1].seats[0].canSit, true);
  const spectator = roomModel({ ...room, you: null, isHost: false }, modes);
  assert.equal(spectator.seated, false);
  assert.equal(spectator.picker?.cards.some((card) => card.selected), false);
  assert.equal(spectator.canConfigure, false);
});

test("The room explains the Operative choice and match shop for every selection", () => {
  const view = roomModel(room, modes);
  assert.ok(view.picker);
  assert.match(view.pickerDescription, /look and voice/);
  assert.match(view.pickerDescription, /Everyone starts with the same stats/);
  assert.match(view.pickerDescription, /Buy Programs and stat upgrades in the match shop/);
  for (const card of view.picker.cards) {
    const seats = room.seats.map((seat) => seat.seat === room.you ? { ...seat, figure: card.id } : seat);
    const selected = roomModel({ ...room, seats }, modes);
    assert.equal(selected.picker?.featured.id, card.id);
    assert.equal(selected.pickerDescription, view.pickerDescription);
  }
});

test("Fixed queue rosters and running rooms keep their existing permissions", () => {
  const queue = roomModel({ ...room, kind: "queue", ranked: true }, modes);
  assert.equal(queue.code, "Ranked match");
  assert.equal(queue.picker, null);
  assert.equal(queue.canConfigure, false);
  assert.equal(queue.teams[1].seats[0].canSit, false);
  const running = roomModel({ ...room, state: "running" }, modes);
  assert.equal(running.canConfigure, false);
  assert.equal(running.picker?.disabled, true);
});

test("A voice preview prefers the intro and can use another voiced line when the intro is absent", () => {
  const lines = { lux_low_integrity: "/hit", lux_match_start: "/intro", volty_death_four_seasons: "/outro" };
  assert.equal(previewLine("lux", lines), "lux_match_start");
  assert.equal(previewLine("volty", lines), "volty_death_four_seasons");
  assert.equal(previewLine("hush", lines), undefined);
  assert.equal(operativeModel(null, false).cards.filter((card) => card.selected).length, 0);
});


test("Queue is exposed for signed-in connections while a guest can reconnect an existing profile", () => {
  const play = playModel(modes, { mode: "", map: "" });
  const guest = { name: "Guest", code: "", signedIn: false, searching: false, displaced: false, hasProfile: true, result: "Victory" };
  assert.equal(homeModel(play, guest).reconnectAccount, true);
  assert.equal(homeModel(play, guest).canQueue, false);
  const signedIn = homeModel(play, { ...guest, signedIn: true, searching: true });
  assert.equal(signedIn.canQueue, true);
  assert.equal(signedIn.searching, true);
  assert.equal(signedIn.result, "");
});
