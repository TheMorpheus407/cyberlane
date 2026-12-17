import { el } from "./dom.ts";
import { icon } from "./icons.ts";
import { portrait } from "./portrait.ts";
import { showCharacterStage } from "../../menu/stageArt.ts";
import { localFigure, type ScoreboardModel, type resultModel } from "./scoreboardModel.ts";

function drawTeams(parent: HTMLElement, teams: ScoreboardModel): void {
  parent.replaceChildren();
  for (const team of teams) {
    const section = el("section", `board-team team-${team.team}`, parent);
    const table = el("table", "board-table", section);
    const header = el("tr", "", el("thead", "", table));
    for (const column of [team.name, "K", "D", "A", "Last hits", "Credits", "Build cost", "Public build"]) {
      const cell = el("th", "", header, column);
      cell.scope = "col";
    }
    const body = el("tbody", "", table);
    for (const player of team.rows) {
      const row = el("tr", player.own ? "me" : "", body);
      const cell = el("th", "board-player", row);
      cell.scope = "row";
      const identity = el("div", "board-identity", cell);
      if (player.figure) portrait(el("span", "board-face", identity), player.figure, true);
      el("span", "", identity, player.name).title = player.name;
      for (const score of player.scores) el("td", "board-num", row, score);
      el("td", "board-num gold", row, player.credits);
      el("td", "board-num", row, player.price);
      const build = el("td", "board-build", row);
      if (player.augments) el("div", "board-augs", build, player.augments);
      for (const program of player.programs) {
        const chip = el("span", "board-prog", build);
        chip.title = program.details;
        if (program.icon) {
          const image = el("img", "board-prog-icon", chip);
          image.src = program.icon.url;
          image.style.filter = program.icon.filter;
          image.alt = "";
        }
        el("span", "board-prog-name", chip, program.name);
      }
      if (!player.augments && !player.programs.length) el("span", "board-augs", build, "—");
    }
  }
}

export class Scoreboard {
  private readonly root: HTMLElement;
  private readonly content: HTMLElement;

  constructor(parent: HTMLElement, key: string) {
    this.root = el("section", "hud-board hud-dialog hud-frame hidden", parent);
    this.root.setAttribute("aria-label", "Scoreboard");
    const head = el("header", "hud-dialog-head", this.root);
    el("h2", "", head, "Scoreboard");
    el("kbd", "ui-key", head, key);
    this.content = el("div", "board-content", this.root);
  }

  get visible(): boolean {
    return !this.root.classList.contains("hidden");
  }

  show(visible: boolean): void {
    this.root.classList.toggle("hidden", !visible);
  }

  draw(teams: ScoreboardModel): void {
    drawTeams(this.content, teams);
  }
}

export function showResult(parent: HTMLElement, model: ReturnType<typeof resultModel>, teams: ScoreboardModel, leave: () => void): void {
  const overlay = el("div", "hud-end hud-shade", parent);
  const figure = localFigure(teams);
  if (figure) showCharacterStage(el("div", "result-stage", overlay), figure);
  const panel = el("section", `hud-result hud-dialog hud-frame${model.winner ? ` team-${model.winner}` : ""}`, overlay);
  panel.setAttribute("aria-label", "Match result");
  const head = el("header", "hud-result-head", panel);
  const copy = el("div", "result-copy", head);
  const emblem = el("div", "hud-result-emblem", copy);
  emblem.appendChild(icon("core"));
  el("h1", "end-title", copy, model.title);
  if (model.winnerLabel) el("div", "hud-result-winner", copy, model.winnerLabel);
  const facts = el("div", "hud-result-facts", panel);
  for (const [label, value] of [["Takedowns · Allies / Rivals", model.score], ["Match time", model.time]]) {
    const row = el("div", "", facts);
    el("span", "hud-label", row, label);
    el("strong", "", row, value);
  }
  const details = el("details", "hud-result-details", panel);
  el("summary", "", details, "Match scoreboard");
  drawTeams(el("div", "board-content", details), teams);
  const foot = el("footer", "hud-dialog-foot", panel);
  el("button", "end-back primary", foot, "Back to lobby").addEventListener("click", leave);
}
