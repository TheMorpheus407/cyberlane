// The loading screen and the countdown over the match: draws a LoadingScreen (loadingModel.ts), nothing else.
import { operativeArt } from "../../menu/art.ts";
import { el, setText, setValue } from "../hud/dom.ts";
import type { LoadingScreen } from "./loadingModel.ts";

/** The key image of each map, generated with Higgsfield (art/ui/gen/loading/). */
const KEY_ART = import.meta.glob("../../../../../art/ui/gen/loading/*.webp", { query: "?url", import: "default", eager: true }) as Record<string, string>;

interface SeatNodes {
  card: HTMLElement;
  label: HTMLElement;
}

export class LoadingView {
  private readonly screen: HTMLElement;
  private readonly status: HTMLElement;
  private readonly countdown: HTMLElement;
  private readonly seats = new Map<number, SeatNodes>();

  /** `drawMap` paints the map into the screen's canvas once. */
  constructor(parent: HTMLElement, first: LoadingScreen, drawMap: (canvas: HTMLCanvasElement) => void) {
    this.screen = el("section", "match-loading", parent);
    this.screen.setAttribute("aria-label", "Loading the match");
    const url = KEY_ART[`../../../../../art/ui/gen/loading/${first.mapId}.webp`];
    if (url) {
      const art = el("img", "ml-keyart", this.screen);
      art.alt = "";
      // Faded in once decoded, so that it never draws half a picture.
      art.addEventListener("load", () => art.classList.add("shown"), { once: true });
      art.src = url;
    }
    const head = el("header", "ml-head", this.screen);
    const titles = el("div", "ml-titles", head);
    el("span", "ml-kicker", titles, "Match found");
    el("h1", "ml-map", titles, first.map);
    el("p", "ml-mode", titles, first.mode);
    const canvas = el("canvas", "ml-minimap", head);
    canvas.setAttribute("aria-hidden", "true");
    drawMap(canvas);
    const board = el("div", "ml-board", this.screen);
    // Small teams stand side by side, four a side in two rows.
    board.dataset.size = String(Math.max(...first.teams.map((t) => t.seats.length)));
    first.teams.forEach((team, i) => {
      if (i > 0) el("div", "ml-versus", board, "VS");
      const row = el("section", `ml-team team-${team.team}${team.own ? " own" : ""}`, board);
      el("h2", "ml-team-title", row, team.title);
      const cards = el("div", "ml-cards", row);
      for (const seat of team.seats) {
        const card = el("article", `ml-card${seat.you ? " you" : ""}`, cards);
        card.dataset.seat = String(seat.seat);
        const art = el("img", "ml-art", card);
        art.alt = "";
        operativeArt(art, seat.figure);
        const who = el("div", "ml-who", card);
        el("span", "ml-figure", who, seat.figure.toUpperCase());
        el("span", "ml-name", who, seat.name);
        const bar = el("div", "ml-bar", card);
        el("div", "ml-fill", bar);
        const label = el("span", "ml-label", card);
        this.seats.set(seat.seat, { card, label });
      }
    });
    this.status = el("p", "ml-status", this.screen);
    this.status.setAttribute("role", "status");
    this.countdown = el("div", "match-countdown hidden", parent);
    this.countdown.setAttribute("aria-live", "assertive");
    this.draw(first);
  }

  draw(s: LoadingScreen): void {
    this.screen.classList.toggle("hidden", !s.visible);
    setText(this.status, s.status);
    for (const team of s.teams) {
      for (const seat of team.seats) {
        const nodes = this.seats.get(seat.seat);
        if (!nodes) continue;
        nodes.card.dataset.state = seat.state;
        setValue(nodes.card, "--p", `${seat.percent}%`);
        setText(nodes.label, seat.label);
      }
    }
    this.countdown.classList.toggle("hidden", s.countdown === null);
    if (s.countdown !== null) setText(this.countdown, String(s.countdown));
  }

  dispose(): void {
    this.screen.remove();
    this.countdown.remove();
  }
}
