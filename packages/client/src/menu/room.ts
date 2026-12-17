import type { AutomationLevelName, FigureId } from "@cyberlane/protocol";
import { operativeArt } from "./art.ts";
import { button, el, select } from "./dom.ts";
import { renderOperatives } from "./operative.ts";
import type { RoomView } from "./roomModel.ts";

interface RoomActions {
  pick(id: FigureId): void;
  preview(id: FigureId): void;
  configure(mode: string, map: string, bots?: "default" | "programs", automation?: AutomationLevelName): void;
  seat(id: number | null): void;
  start(): void;
  leave(): void;
}

function renderConfig(parent: HTMLElement, vm: RoomView, actions: RoomActions): void {
  const box = el("section", "room-config", parent);
  el("h3", "menu-kicker", box, "Match setup");
  if (vm.canConfigure) {
    const row = el("div", "room-fields", box);
    const mode = select(row, "Mode", "lobby-mode", vm.modes, vm.mode);
    const map = select(row, "Map", "lobby-map", vm.maps, vm.map);
    const bots = select(row, "Free seats", "lobby-bots", [
      { value: "programs", label: "Program bots" }, { value: "default", label: "Augment bots" },
    ], vm.bots);
    mode.addEventListener("change", () => actions.configure(mode.value, vm.map));
    map.addEventListener("change", () => actions.configure(vm.mode, map.value));
    bots.addEventListener("change", () => actions.configure(vm.mode, vm.map, bots.value === "default" ? "default" : "programs"));
  } else {
    el("p", "room-note", box, vm.summary);
  }
  const level = el("div", "lobby-level", box);
  if (vm.canConfigure) {
    const choice = select(level, "Automation level", "lobby-automation", vm.levels, vm.level);
    choice.addEventListener("change", () => actions.configure(vm.mode, vm.map, undefined, choice.value as AutomationLevelName));
  } else {
    el("span", "ui-label", level, "Automation level");
    el("span", "script-level", level, vm.levelLabel).dataset.level = vm.level;
  }
  el("p", "lobby-level-text room-note", level, vm.levelText);
  const disclosure = el("details", "room-enforcement", level);
  el("summary", "", disclosure, "How levels are enforced");
  el("p", "room-note", disclosure, vm.enforcement);
}

function renderTeams(parent: HTMLElement, vm: RoomView, sit: RoomActions["seat"]): void {
  const teams = el("div", "lobby-teams", parent);
  for (const team of vm.teams) {
    const column = el("section", `lobby-team team-${team.team}`, teams);
    const head = el("h3", "lobby-team-title", column, team.name);
    el("span", "ui-label", head, team.count);
    for (const seat of team.seats) {
      const row = el("div", `lobby-seat${seat.own ? " me" : ""}`, column);
      const img = el("img", "seat-portrait", row);
      img.alt = seat.figure.toUpperCase();
      operativeArt(img, seat.figure);
      const name = el("span", "seat-name", row, seat.name);
      name.title = seat.name;
      if (seat.tier) el("span", "seat-tier ui-label", row, seat.tier);
      if (seat.reconnecting) el("span", "seat-off", row, "Reconnecting");
      if (seat.canSit) button(row, "Sit", () => sit(seat.id), "seat-take small ghost").setAttribute("aria-label", `Sit in ${team.name} seat ${seat.id + 1}`);
      if (seat.claim) {
        const claim = el("span", "seat-script", row, `${seat.claim.name} · `);
        claim.title = `Stated by the client, unverified. SHA-256: ${seat.claim.hash}`;
        el("span", "script-level", claim, seat.claim.levelLabel).dataset.level = seat.claim.level;
        el("span", "", claim, ` ${seat.claim.shortHash} · Unverified`);
      }
    }
  }
}

export function renderRoom(parent: HTMLElement, vm: RoomView, actions: RoomActions, result: string): HTMLElement {
  const layout = el("main", "room-layout", parent);
  if (vm.picker) renderOperatives(layout, vm.picker, actions.pick, actions.preview, vm.pickerTitle, vm.pickerDescription);
  const sidebar = el("aside", "room-sidebar", layout);
  const header = el("div", "room-heading", sidebar);
  el("span", "menu-kicker", header, vm.queue ? "Matchmaking" : "Room code");
  el("h2", "lobby-room-code", header, vm.code);
  el("span", "room-note", header, vm.context);
  const controls = el("div", "lobby-actions", sidebar);
  if (vm.canConfigure) button(controls, "Start match", actions.start, "lobby-start primary");
  if (vm.status) el("span", "room-note", controls, vm.status);
  button(controls, vm.queue && vm.running ? "Leave match (counts as defeat)" : "Leave room", actions.leave, "lobby-leave ghost");
  if (!vm.queue && !vm.running && vm.seated) button(controls, "Stand up", () => actions.seat(null), "lobby-stand ghost");
  renderConfig(sidebar, vm, actions);
  renderTeams(sidebar, vm, actions.seat);
  if (vm.watching) el("p", "room-note", sidebar, vm.watching);
  if (vm.result || result) el("p", "room-note", sidebar, vm.result || result);
  return layout;
}
