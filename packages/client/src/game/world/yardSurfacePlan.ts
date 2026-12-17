import type { MapData } from "@cyberlane/protocol";

const courts = {
  discs: { tile: 0, title: "SPOTLESS" },
  hounds: { tile: 1, title: "SALVAGE YARD" },
  vendor: { tile: 2, title: "OVERVOLT" },
  strays: { tile: 3, title: "CHARGING DEPOT" },
  wrecker: { tile: 4, title: "WRECKER" },
  relay: { tile: 5, title: "RELAY" },
  loadTest: { tile: 6, title: "PROVING YARD" },
  returns: { tile: 7, title: "RETURNS BAY" },
};

export function serviceCourt(site: { type: string; id: string }) {
  if (site.type === "strays") {
    if (site.id.endsWith(".2")) return courts.loadTest;
    if (site.id.endsWith(".3")) return courts.returns;
  }
  return Object.hasOwn(courts, site.type) ? courts[site.type as keyof typeof courts] : undefined;
}

export function yardSurfacePlan(map: MapData) {
  const lookup = new Uint8Array(map.width * map.height);
  const regions = [];
  for (const site of [...map.camps, ...map.objectives]) {
    const court = serviceCourt(site);
    if (!court) continue;
    const radius = site.type === "wrecker" ? 6.7 : site.type === "relay" ? 4.8 : 4.36;
    const id = regions.push({ x: site.x, z: site.y, radius, stock: court.tile });
    const left = Math.max(0, Math.floor(site.x-radius));
    const right = Math.min(map.width, Math.ceil(site.x+radius));
    for (let z = Math.max(0,Math.floor(site.y-radius)); z < Math.min(map.height,Math.ceil(site.y+radius)); z++) {
      lookup.fill(id, z*map.width+left, z*map.width+right);
    }
  }
  return regions.length ? { lookup,regions } : null;
}

/** The mounting shoe under the Relay and the Wrecker, kept below a step: when the objective spawns its body sits on the same axis. */
export function objectiveMounts(map: Pick<MapData, "objectives">) {
  return map.objectives.flatMap(o => {
    if (o.type !== "wrecker" && o.type !== "relay") return [];
    const width = o.type === "relay" ? 2.48 : 3.45;
    return [{ kind: o.type === "relay" ? "relay-foot" : "slew-bearing", x: o.x, y: o.y, bottom: .006, yaw: 0, width, depth: width,
      height: o.type === "relay" ? .16 : .14 }];
  });
}
