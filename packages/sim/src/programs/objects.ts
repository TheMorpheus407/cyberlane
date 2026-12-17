// World objects that Programs create: re-exports travelling/homing shots (projectiles.ts) and zones (zones.ts).
export type { ShotOptions } from "./projectiles.ts";
export { MAX_PROJECTILES_PER_SEAT, movePrograms, spawnHoming, spawnShot } from "./projectiles.ts";
export { stopsBody, stopsProjectile } from "./interception.ts";
export type { ZoneOptions } from "./zones.ts";
export { MAX_SUMMONS_PER_SEAT, MAX_ZONES_PER_SEAT, claimSingleSpawn, enforceSummonCap, enforceZoneCap, removeZonesOf, spawnZone, tickZones, zonesOfNode } from "./zones.ts";
