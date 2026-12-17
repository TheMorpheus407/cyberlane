/** Distant streets can be culled together while neighbouring instances share their draw. */
export function spatialCells<T extends { x: number; y: number }>(sites: T[], size: number): T[][] {
  const cells = new Map<string, T[]>();
  for (const site of sites) {
    const key = `${Math.floor(site.x / size)},${Math.floor(site.y / size)}`;
    const cell = cells.get(key);
    if (cell) cell.push(site);
    else cells.set(key, [site]);
  }
  return Array.from(cells.values());
}
