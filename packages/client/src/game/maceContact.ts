// Lower striking face of the generated flail sampled at attack.hit (0.80 s), in rig space.
const face = { x: 0.81, h: 1.41, z: 2.60 };
export function maceContact(source: { x: number; y: number }, victim: { x: number; y: number; radius: number }, scale: number) {
  const dx = victim.x - source.x, dy = victim.y - source.y;
  const range = Math.hypot(dx, dy);
  const ux = dx / (range || 1), uy = dy / (range || 1);
  const reach = Math.hypot(face.x, face.z) * scale;
  const step = Math.max(-0.85, Math.min(0.85, range - victim.radius * 0.35 - reach));
  return { yaw: Math.atan2(dx, dy) - Math.atan2(face.x, face.z), stepX: step * ux, stepY: step * uy,
    x: source.x + ux * (reach + step), h: face.h * scale, y: source.y + uy * (reach + step) };
}
