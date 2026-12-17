// One contact edge decays while the body settles back over its feet.
export function contactBeat(age: number, heavy: boolean) {
  const lead = Math.max(0, 1 - age / (heavy ? 0.068 : 0.10));
  const bend = heavy ? Math.min(1, (age + 0.012) / 0.055) * Math.max(0, 1 - Math.max(0, age - 0.095) / 0.19) : 0;
  return { light: lead, bend };
}

export function fallDirection(x: number, y: number, neighbours: Iterable<{ x: number; y: number }>, facing: number) {
  let nearest = Infinity;
  let yaw = facing;
  for (const other of neighbours) {
    const dx = x - other.x, dy = y - other.y;
    const distance = dx * dx + dy * dy;
    if (distance > 0 && distance < nearest) {
      nearest = distance;
      yaw = Math.atan2(dx, dy);
    }
  }
  return yaw;
}
