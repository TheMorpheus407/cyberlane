import { el, setText, setValue } from "./dom.ts";
import { icon } from "./icons.ts";
import { portrait } from "./portrait.ts";
import type { TeamStripModel } from "./teamsModel.ts";

export class TeamStrip {
  private readonly root: HTMLElement;
  private readonly clock: HTMLElement;
  private readonly sides: { name: HTMLElement; roster: HTMLElement; structures: HTMLElement; rosterKey: string; structuresKey: string }[];
  private readonly scores: HTMLElement[] = [];

  constructor(parent: HTMLElement) {
    this.root = el("section", "hud-top hud-frame", parent);
    this.root.setAttribute("aria-label", "Match status");
    const left = el("div", "hud-team team-side-a", this.root);
    const centre = el("div", "hud-clock-block", this.root);
    this.clock = el("time", "hud-clock", centre, "00:00");
    const score = el("div", "hud-score", centre);
    this.scores.push(el("strong", "team-A", score, "0"));
    el("span", "hud-score-divider", score, "·");
    this.scores.push(el("strong", "team-B", score, "0"));
    this.sides = [left, el("div", "hud-team team-side-b", this.root)].map((side, index) => {
      const team = index === 0 ? "A" : "B";
      side.classList.add(`team-${team}`);
      const header = el("div", "hud-team-header", side);
      const name = el("strong", "hud-team-name", header);
      name.title = `Team ${team}`;
      const roster = el("div", "hud-team-roster", header);
      const structures = el("div", "hud-structures", side);
      return { name, roster, structures, rosterKey: "", structuresKey: "" };
    });
  }

  drawClock(clock: string): void {
    setText(this.clock, clock);
  }

  draw(model: TeamStripModel): void {
    model.forEach((team, index) => {
      setText(this.scores[index], String(team.score));
      const side = this.sides[index];
      setText(side.name, team.name);
      const rosterKey = JSON.stringify(team.players);
      if (rosterKey !== side.rosterKey) {
        side.rosterKey = rosterKey;
        this.drawRoster(side.roster, team.players);
      }
      const structuresKey = JSON.stringify(team.structures);
      if (structuresKey !== side.structuresKey) {
        side.structuresKey = structuresKey;
        this.drawStructures(side.structures, team.structures);
      }
    });
  }

  private drawRoster(root: HTMLElement, players: TeamStripModel[number]["players"]): void {
    root.replaceChildren();
    for (const player of players) {
      const face = el("div", `hud-team-face ${player.state}${player.own ? " own" : ""}`, root);
      const state = player.seconds === null ? player.state : `back online in ${player.seconds}s`;
      face.title = `${player.name} · ${state}`;
      if (player.figure) portrait(face, player.figure, true);
      if (player.state === "offline") el("span", "hud-team-respawn", face, player.seconds === null ? "×" : String(player.seconds));
      if (player.state === "unknown") el("span", "hud-team-unknown", face, "?");
    }
  }

  private drawStructures(root: HTMLElement, groups: TeamStripModel[number]["structures"]): void {
    root.replaceChildren();
    for (const lane of groups) {
      const group = el("div", "hud-structure-group", root);
      for (const structure of lane) {
        const cell = el("span", `hud-structure ${structure.state}`, group);
        cell.title = `${structure.name} · ${structure.state}${structure.seconds === null ? "" : ` (${structure.seconds}s)`}`;
        cell.appendChild(icon(structure.glyph));
        if (structure.state === "shielded") cell.appendChild(icon("lock")).classList.add("hud-structure-lock");
        if (structure.seconds !== null) el("span", "hud-structure-time", cell, String(structure.seconds));
        if (structure.health !== null && (structure.state === "up" || structure.state === "open")) {
          const health = el("span", "hud-structure-health", cell);
          setValue(health, "--fill", `${Math.round(structure.health * 100)}%`);
        }
      }
    }
  }
}
