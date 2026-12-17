import { MAX_NAME_LENGTH } from "@cyberlane/protocol";
import { heroArt, heroIsPlaceholder } from "./art.ts";
import { button, el, field, select, setOptions } from "./dom.ts";
import type { HomeView } from "./playModel.ts";

interface HomeActions {
  name(value: string): void;
  code(value: string): void;
  mode(value: string): HomeView["play"];
  map(value: string): void;
  create(mode: string, map: string): void;
  quick(): void;
  join(): void;
  queue(): void;
  reconnect(): void;
}

export function renderHome(parent: HTMLElement, vm: HomeView, actions: HomeActions): void {
  const main = el("main", "", parent);
  const hero = el("section", "lobby-hero", main);
  const image = el("img", `menu-keyart${heroIsPlaceholder ? " is-placeholder" : ""}`, hero);
  image.src = heroArt;
  image.alt = "";
  const copy = el("div", "menu-hero-copy", hero);
  el("span", "menu-kicker", copy, "A browser MOBA without champions");
  el("h1", "menu-wordmark", copy, "CYBERLANE");
  el("p", "menu-hero-line", copy, "One district. One night. No excuses.");
  const quick = button(copy, "Play", actions.quick, "lobby-quick primary");
  el("span", "menu-action-arrow", quick, "→").setAttribute("aria-hidden", "true");
  quick.disabled = !vm.play.quick || vm.searching;
  el("span", "menu-quick-note", copy, "Quick match against bots");
  if (heroIsPlaceholder) el("span", "menu-art-caption", hero, "LUX / DISTRICT");

  const rail = el("section", "menu-play-rail", main);
  rail.setAttribute("aria-label", "Room and queue options");
  const identity = el("div", "menu-identity", rail);
  const name = el("input", "lobby-name", field(identity, "Player name"));
  name.value = vm.name;
  name.maxLength = MAX_NAME_LENGTH;
  name.placeholder = "Player";
  name.disabled = vm.identity === "account";
  name.addEventListener("input", () => actions.name(name.value));
  el("span", "lobby-identity ui-label", identity, vm.identity);

  const create = el("div", "menu-create", rail);
  const mode = select(create, "Mode", "lobby-mode", vm.play.modes, vm.play.mode);
  const map = select(create, "Map", "lobby-map", vm.play.maps, vm.play.map);
  mode.addEventListener("change", () => {
    const play = actions.mode(mode.value);
    setOptions(map, play.maps, play.map);
  });
  map.addEventListener("change", () => actions.map(map.value));
  button(create, "Create room", () => actions.create(mode.value, map.value), "lobby-create").disabled = !vm.play.mode || vm.searching;

  const join = el("div", "menu-join", rail);
  const code = el("input", "lobby-code", field(join, "Room code"));
  code.value = vm.code;
  code.maxLength = 4;
  code.placeholder = "ABCD";
  code.autocapitalize = "characters";
  code.addEventListener("input", () => actions.code(code.value));
  code.addEventListener("keydown", (event) => {
    if (event.key === "Enter" && !vm.searching) actions.join();
  });
  button(join, "Join", actions.join, "lobby-join").disabled = vm.searching;
  if (vm.canQueue) button(rail, vm.searching ? "Searching…" : "Matchmaking", actions.queue, "lobby-queue");
  if (vm.displaced || vm.reconnectAccount) {
    const notice = el("div", "ui-alert", main, vm.displaced ? "The account signed out or connected from another page. " : "The server sees this browser as a guest. ");
    button(notice, "Reconnect", actions.reconnect, "lobby-reconnect");
  }
  if (vm.result) el("p", "room-note", main, vm.result);
}
