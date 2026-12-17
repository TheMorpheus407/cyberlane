import type { MapData } from "@cyberlane/protocol";
import type { PlaceOnPlot } from "./streetside.ts";

/** The whole swept silhouette, including the wrecking ball, stays behind the walkable bank. */
export const objectiveLandmarkDimensions = {
  "wash-line": [3.718,2.6,2.621], "salvage-winch": [3.503,2.441,3.3],
  "vendor-bank": [2.601,2.1,1.993], "charging-rack": [3.126,2.4,2.23],
  "demolition-jib": [5.5,2.435,3.602], "relay-array": [2.572,2.407,4.4],
} as const;
type Machine = keyof typeof objectiveLandmarkDimensions;
const equipment: Record<string,Machine> = { discs:"wash-line", hounds:"salvage-winch", vendor:"vendor-bank", strays:"charging-rack" };

interface Lens {
  x:number; y:number; z:number; width:number; height:number; rgb:readonly [number,number,number]; power:number;
}

// The installed lens mesh provides the surveyed lens centre and facing at each station.
const lamps: Readonly<Record<string, readonly Lens[]>> = {
  "charging-rack": [
    { x:-0.844, y:1.2265, z:0.5724, width:0.24, height:0.085, rgb:[1,0.65,0.29], power:0.88 },
    { x:0.0938, y:1.2265, z:0.5725, width:0.24, height:0.085, rgb:[1,0.65,0.29], power:0.88 },
    { x:0.9378, y:1.2265, z:0.5633, width:0.24, height:0.085, rgb:[1,0.65,0.29], power:0.88 },
  ],
  "demolition-jib": [
    { x:0.275, y:1.4408, z:0.8267, width:0.38, height:0.14, rgb:[1,0.68,0.38], power:0.88 },
  ],
  "relay-array": [
    { x:0.3086, y:1.496, z:0.7107, width:0.39, height:0.13, rgb:[0.69,0.84,1], power:0.88 },
  ],
  "salvage-winch": [
    { x:1.191, y:2.409, z:0.2117, width:0.3, height:0.12, rgb:[1,0.57,0.23], power:0.88 },
  ],
  "vendor-bank": [
    { x:-0.6502, y:1.435, z:0.9628, width:0.29, height:0.105, rgb:[0.4,0.79,1], power:0.88 },
    { x:0.1821, y:1.435, z:0.9287, width:0.29, height:0.105, rgb:[0.4,0.79,1], power:0.88 },
    { x:0.7023, y:1.435, z:0.8956, width:0.29, height:0.105, rgb:[0.4,0.79,1], power:0.88 },
  ],
  "wash-line": [
    { x:0.2231, y:2.2541, z:1.0791, width:0.72, height:0.16, rgb:[1,0.77,0.46], power:0.88 },
  ],
};

export function objectiveLampSockets(kind:string): readonly Lens[] { return lamps[kind] ?? []; }

export function objectiveLandmarkPlaces(map: MapData, add: PlaceOnPlot): void {
  const stations = [
    ...map.camps.map(c => ({ x:c.x, y:c.y, machine:equipment[c.type], broad:false })),
    ...map.objectives.map(o => ({ x:o.x, y:o.y, machine:o.type === "relay" ? "relay-array" as const : "demolition-jib" as const, broad:true })),
  ];
  for (const s of stations) {
    const ahead = s.x <= map.width/2 ? -1 : 1;
    const offsets = [0,.52,-.52,1.05,-1.05,1.57,-1.57,2.15,-2.15,Math.PI];
    const depth = objectiveLandmarkDimensions[s.machine][1];
    const inner = (s.broad ? 7.4 : 5.6) + depth/2;
    for (const radius of [inner,inner+1.5,inner+3,inner+4.5]) {
      if (offsets.some(a => {
        const yaw = a*ahead;
        return add({ x:s.x-Math.sin(yaw)*radius, y:s.y-Math.cos(yaw)*radius, yaw },s.machine,.8,1);
      })) break;
    }
  }
}
