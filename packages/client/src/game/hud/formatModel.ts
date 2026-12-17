export function formatClock(seconds: number): string {
  const time = Math.max(0, Math.floor(seconds));
  return `${Math.floor(time / 60)}:${String(time % 60).padStart(2, "0")}`;
}

export function fraction(value: number, maximum: number): number {
  return maximum > 0 ? Math.max(0, Math.min(1, value / maximum)) : 0;
}

export function playerName(roster: readonly { seat: number; name: string }[], seat: number): string {
  return roster.find((player) => player.seat === seat)?.name ?? `Seat ${seat + 1}`;
}

export const numberFormat = new Intl.NumberFormat("en-US");
