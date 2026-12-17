interface Point { x: number; y: number }
interface Rect extends Point { width: number; depth: number }
interface Shop extends Point { sx: number }

export const PORT_TEXT = { width: 4.45, depth: 0.58 };

function separation(a: Rect, b: Rect): number {
  const dx = Math.max(b.x - (a.x + a.width), a.x - (b.x + b.width));
  const dy = Math.max(b.y - (a.y + a.depth), a.y - (b.y + b.depth));
  return Math.max(dx,dy);
}

/** Reserve both the printed field and the whole machined berth, including its ring. */
export function portLabel(apron: Rect, berths: readonly Point[], shops: readonly Shop[]): Point {
  const occupied: Rect[] = berths.map(p => ({ x: p.x - 1.55, y: p.y - 1.55, width: 3.1, depth: 3.1 }));
  for (const s of shops) occupied.push({ x: s.x - 2.9*s.sx, y: s.y - 2.25*s.sx, width: 5.8*s.sx, depth: 5.3*s.sx });
  let best = -Infinity, point = { x: apron.x, y: apron.y };
  for (let dy = 0.42; dy + PORT_TEXT.depth < apron.depth - 0.4; dy += 0.25) {
    for (let dx = 0.65; dx + PORT_TEXT.width < apron.width - 0.4; dx += 0.25) {
      const candidate = { x: apron.x + dx, y: apron.y + dy, ...PORT_TEXT };
      const clearance = Math.min(...occupied.map(r => separation(candidate,r)));
      if (clearance <= best) continue;
      best = clearance;
      point = { x: candidate.x, y: candidate.y + 0.47 };
    }
  }
  return point;
}

interface Court extends Point { r: number; spawns: readonly Point[] }

/** Keep the entire brass frame and its embedded lamps clear of every arrival ring. */
export function exchangeMark(base: Court, nominal: Point): Shop {
  let best = { ...nominal, sx: .76 }, score = -Infinity;
  for (const scale of [1, .90, .80, .72]) {
    const halfW = 2.99*scale, halfD = 3.06*scale;
    for (let dy=-6; dy<=6; dy+=.25) for (let dx=-6; dx<=6; dx+=.25) {
      const x=nominal.x+dx, y=nominal.y+dy;
      if (Math.hypot(Math.abs(x-base.x)+halfW, Math.abs(y-base.y)+halfD)>base.r-.18) continue;
      const clear = Math.min(...base.spawns.map(p => Math.hypot(
        Math.max(0, Math.abs(p.x-x)-halfW), Math.max(0, Math.abs(p.y-y)-halfD))));
      const rank = Math.min(0,clear-1.69)*1000 + scale*4 - Math.hypot(dx,dy);
      if (rank>score) { score=rank; best={ x,y,sx:scale }; }
    }
  }
  return best;
}
