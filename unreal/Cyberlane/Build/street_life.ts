// What moves in the street without being part of the match, as the browser client placed it: the storm grates and
// the steam that rises from them (world/accessPlan.ts, world/atmosphere.ts), the kitchen flues of the Bao houses
// (world/kitchenVents.ts, world/plates/steam.ts), the freestanding signs that carry a holographic aura
// (world/atmosphere/holoAuras.ts) and the lanes of the traffic far below (world/atmosphere/distantTraffic.ts).
// dump_scene.ts writes the result into the scene file as "streetLife"; the layers of CyberlaneWorld draw it
// (Layers/SteamLayer.cpp, GratesLayer.cpp, TrafficLayer.cpp, SignAurasLayer.cpp). Positions are map metres.
import type { MapData } from "@cyberlane/protocol";
import { planWorld, type KitDims } from "../../../packages/client/src/game/worldPlan.ts";
import { accessPlan } from "../../../packages/client/src/game/world/accessPlan.ts";
import { hash } from "../../../packages/client/src/game/world/atmosphere/hash.ts";
import { kitchenVents } from "../../../packages/client/src/game/world/kitchenVents.ts";
import { streetDressing } from "../../../packages/client/src/game/world/streetDressing.ts";
import { streetPlan } from "../../../packages/client/src/game/world/streetPlan.ts";
import { SIGN_GLOW_RGB } from "../../../packages/client/src/game/world/windowReflections.ts";

const r3 = (v: number): number => Math.round(v * 1000) / 1000;

export function streetLife(map: MapData, kit: Record<string, KitDims>, objectiveRadius: Record<string, number>) {
  const plan = planWorld(map, { kit, scenery: true, objectiveRadius });
  const dressing = streetDressing(map, plan, kit);
  const covers = accessPlan(map, streetPlan(map, plan.placements), plan.walk);

  // Storm grates in the gutters: the cover on the road, and the steam above it (atmosphere.ts:137-143).
  const grates = covers.filter(c => c.kind === "grate").map(c => ({ x: r3(c.x), y: r3(c.y), angle: r3(c.angle), width: c.width, depth: r3(c.depth) }));
  const manholes = covers.filter(c => c.kind === "manhole").map(c => ({ x: r3(c.x), y: r3(c.y), angle: r3(c.angle), width: c.width }));
  const vents = covers.filter(c => c.kind === "grate").map(c => {
    const warm = hash(c.x * 1.9 + c.y * 2.7) > 0.45;
    return { x: r3(c.x), y: r3(c.y), angle: r3(c.angle), spread: r3(Math.max(0.5, c.width * 0.4)), rise: 2.6, color: warm ? [1.0, 0.76, 0.44] : [0.42, 0.82, 1.0] };
  });
  // District: two vents in the mouth of the central alley (atmosphere.ts:144-149).
  if (map.id === "district") {
    vents.push(
      { x: 117.6, y: 115.6, angle: 0, spread: 0.8, rise: 3.1, color: [0.34, 0.78, 1.0] },
      { x: 122.6, y: 115.2, angle: 0, spread: 0.8, rise: 3.0, color: [1.0, 0.72, 0.34] },
    );
  }

  // The copper kitchen flues on the Bao houses: a plume 1.3 m wide and 1.8 m high above each.
  const flues = kitchenVents(dressing.streetscape).map(v => ({ x: r3(v.x), y: r3(v.z), height: r3(v.y), phase: r3(v.phase) }));

  // Freestanding signs with an aura (holoAuras.ts:14, 28-44): a card before the sign's face.
  const auras = dressing.signs.filter(s => s.part.startsWith("sign_") && SIGN_GLOW_RGB[s.part]).map(s => {
    const blade = s.part.startsWith("sign_blade_");
    const rgb = SIGN_GLOW_RGB[s.part];
    const h = (blade ? 2.55 : 1.55) * s.sy;
    return {
      x: r3(s.x + Math.sin(s.yaw) * 0.14), y: r3(s.y + Math.cos(s.yaw) * 0.14), height: r3(s.elev + h * 0.5), yaw: r3(s.yaw),
      width: r3((blade ? 1.15 : 2.95) * s.sx), tall: r3(h), color: rgb.map(c => r3(c / 255)), seed: r3(hash(s.x * 1.7 + s.y * 2.3)),
    };
  });

  // Traffic far below the deck, and on District the delivery drones over the central north alley
  // (distantTraffic.ts:26-58): one light streak per entry, running along x through its span.
  const traffic: { x0: number; height: number; y: number; span: number; speed: number; dir: number; color: number[]; length: number; phase: number }[] = [];
  const lane = (xCentre: number, span: number, height: number, y: number, count: number, dir: number, warm: boolean, seed: number): void => {
    for (let i = 0; i < count; i++) {
      const s = hash(seed + i * 13.7);
      traffic.push({
        x0: r3(xCentre - span * 0.5), height: r3(height + (hash(seed + i * 5.3) - 0.5) * 1.1), y: r3(y + (hash(seed + i * 9.1) - 0.5) * 1.8), span,
        speed: r3(4.5 + s * 6.5), dir, color: warm ? [1.0, 0.68, 0.24] : [0.32, 0.84, 1.0], length: r3(1.4 + s * 1.8), phase: r3(hash(seed + i * 19.3)),
      });
    }
  };
  lane(map.width * 0.5, map.width * 0.9, -2.6, map.height - 15.5, 18, 1, true, 10);
  lane(map.width * 0.5, map.width * 0.9, -4.4, map.height - 13.2, 16, -1, false, 40);
  lane(map.width * 0.5, map.width * 0.9, -6.2, map.height + 4.5, 22, 1, true, 70);
  lane(map.width * 0.5, map.width * 0.9, -8.0, map.height + 9.0, 20, -1, false, 110);
  lane(map.width * 0.5, map.width * 0.9, -5.5, -6.0, 18, 1, false, 150);
  lane(map.width * 0.5, map.width * 0.9, -3.8, -11.5, 18, -1, true, 190);
  if (map.id === "district") {
    lane(120, 28, 3.1, 107.5, 5, 1, false, 230);
    lane(120, 28, 4.2, 105.0, 4, -1, true, 260);
  }
  return { grates, manholes, vents, flues, auras, traffic };
}
