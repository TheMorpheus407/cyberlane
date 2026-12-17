interface Frame { a: number; b: number; c: number; d: number; e: number; f: number }

/** Keep the centre of the painted footprint as a reversed street baseline turns towards the reader. */
export function printFrame(frame: Frame, cx: number, cy: number): Frame {
  const { a, b, c, d, e, f } = frame;
  let angle = Math.atan2(b, a);
  if (angle > Math.PI / 2) angle -= Math.PI;
  if (angle < -Math.PI / 2) angle += Math.PI;
  angle = Math.max(-Math.PI / 3, Math.min(Math.PI / 3, angle));
  const x = Math.cos(angle), y = Math.sin(angle), sx = Math.hypot(a, b), sy = Math.hypot(c, d);
  const na = x * sx, nb = y * sx, nc = -y * sy, nd = x * sy;
  return { a: na, b: nb, c: nc, d: nd, e: e + (a - na) * cx + (c - nc) * cy, f: f + (b - nb) * cx + (d - nd) * cy };
}
