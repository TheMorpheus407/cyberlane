import type { PlayerView, RosterEntry } from "@cyberlane/protocol";
import type { VisualSource } from "./actionBarModel.ts";
import { formatClock, numberFormat, playerName } from "./formatModel.ts";
import { TEAMS, teamName } from "./teamsModel.ts";

export function scoreboardModel(view: PlayerView, roster: readonly RosterEntry[], visuals: VisualSource) {
  return TEAMS.map((team) => ({
    team,
    name: teamName(team, view.team),
    rows: view.players.filter((player) => player.team === team).map((p) => ({
      name: playerName(roster, p.seat),
      figure: roster.find((entry) => entry.seat === p.seat)?.figure,
      own: p.seat === view.seat,
      scores: [p.kills, p.deaths, p.assists, p.lastHits].map((n) => n === null ? "—" : String(n)),
      credits: p.credits === null ? "—" : numberFormat.format(p.credits),
      price: numberFormat.format(Math.round(p.buildPrice)),
      augments: Object.entries(p.build.augments).filter(([, value]) => value > 0).map(([id, value]) => {
        const spaced = id.replace(/([A-Z])/g, " $1").toLowerCase();
        return `${spaced.charAt(0).toUpperCase()}${spaced.slice(1)} ${value}`;
      }).join(" · "),
      programs: p.build.programs.map((def) => {
        const visual = visuals.of(def);
        return {
          name: visual?.info.name ?? def.name ?? def.id,
          icon: visual?.icon,
          details: visual ? [visual.desc.summary, ...visual.desc.lines.map((line) => `${"  ".repeat(line.depth)}${line.text}`)].join("\n") : "",
        };
      }),
    })),
  }));
}

export type ScoreboardModel = ReturnType<typeof scoreboardModel>;

export function localFigure(teams: ScoreboardModel) {
  return teams.flatMap(team => team.rows).find(player => player.own)?.figure;
}

export function resultModel(view: PlayerView) {
  const winner = view.winner === "A" || view.winner === "B" ? view.winner : null;
  const total = (team: "A" | "B") => view.players.filter((player) => player.team === team).reduce((n, p) => n + p.kills, 0);
  return {
    title: winner === null ? "Draw" : winner === view.team ? "Victory" : "Defeat",
    winner,
    winnerLabel: winner === null ? null : `${teamName(winner, view.team)} secured the match`,
    time: formatClock(view.timeSeconds),
    score: `${total(view.team)} – ${total(view.team === "A" ? "B" : "A")}`,
  };
}
