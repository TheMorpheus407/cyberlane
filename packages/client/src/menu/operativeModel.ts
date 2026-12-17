import { FIGURES } from "@cyberlane/protocol";
import type { FigureId, RoomInfo } from "@cyberlane/protocol";

const CAST: Record<FigureId, { name: string; line: string }> = {
  lux: { name: "LUX", line: "She streams after her label dropped her." },
  hush: { name: "HUSH", line: "A former hospice worker who apologises before he hits." },
  magpie: { name: "MAGPIE", line: "A mechanic rebuilt from stolen parts." },
  halo: { name: "HALO", line: "A pop idol who scripts in secret." },
  afk: { name: "AFK", line: "His rig plays. He eats noodles." },
  oma: { name: "OMA", line: "She tears down the Gates she built." },
  sudo: { name: "SUDO", line: "An admin who knows every bug." },
  opal: { name: "OPAL", line: "Built from Lux’s scans to replace her." },
  volty: { name: "VOLTY", line: "The generator's own mascot. Exhausted." },
  mvp: { name: "MVP", line: "Theatre automaton, rebuilt in a garage." },
};

export function operativeModel(selected: FigureId | null, disabled: boolean, seats: RoomInfo["seats"] = [], own: number | null = null) {
  const cards = FIGURES.map((id) => ({
    id,
    ...CAST[id],
    selected: id === selected,
    others: seats.filter((seat) => seat.figure === id && seat.seat !== own).map((seat) => ({
      team: seat.team,
      human: Boolean(seat.human),
      name: seat.human?.name ?? `bot ${seat.bot}`,
    })),
  }));
  return { cards, disabled, featured: cards.find((card) => card.selected) ?? cards[0] };
}

export type OperativeView = ReturnType<typeof operativeModel>;

export function previewLine(id: FigureId, lines: Readonly<Record<string, string>>): string | undefined {
  const intro = `${id}_match_start`;
  return lines[intro] ? intro : Object.keys(lines).find((line) => line.startsWith(`${id}_`));
}
