import { objectiveLandmarkDimensions } from "./objectiveLandmarks.ts";
import { residentialEnvelopes } from "./residences.ts";

export const pocketDimensions = {
  "parcel-window": [2.6,1.94,2.95],
  "canteen-window": [2.25,2.41,3],
  "meter-room": [1.68,1.45,1.88],
  "cooler-booth": [1.58,1.36,1.93],
  "parts-locker": [2.05,1.12,2.06],
  "stair-hall": [1.68,1.85,3.68],
} as const;

export const openBay = (kind: string): boolean => ["meter-room","parts-locker","cooler-booth"].includes(kind);

/** Reserve the roof, sign and steps before any level of detail arrives. */
export const arcadeEnvelopes = {
  "bao-arcade": [9.4, 3.15, 6.05],
  "longwave-arcade": [10.4, 3.5, 6.75],
  "credence-gallery": [9.6, 3.94, 6.05],
  "service-row": [7.6, 5.60, 4.37],
  "market-hall": [8.2, 4.19, 3.81],
  "credence-bourse": [4.8, 4.95, 4.91],
  "rail-terrace": [9.2, 2.72, 6.68],
  "kestrel-garage": [7.8, 4.13, 5.45],
  "bao-corner": [6.6, 3.22, 5.16],
  "wash-terrace": [11.0, 4.02, 7.75],
  ...residentialEnvelopes,
} as const satisfies Record<string, readonly [width: number, depth: number, height: number]>;

type Arcade = keyof typeof arcadeEnvelopes;

/** Native UV architecture faces local +Z with its footprint centred at ground level. */
export const buildingNames = [
  "credence", "bao", "kestrel", "longwave", "overvolt", "spotless",
  "holdfast", "charge", "tenement", "courtyard", "corner-house", "substation", "kiosk",
  "transit-booth",
  ...(Object.keys(pocketDimensions) as (keyof typeof pocketDimensions)[]),
  ...(Object.keys(arcadeEnvelopes) as Arcade[]),
  ...(Object.keys(objectiveLandmarkDimensions) as (keyof typeof objectiveLandmarkDimensions)[]),
] as const;

export type BuildingName = typeof buildingNames[number];
type LodFiles = Readonly<Record<"high" | "medium" | "low", string>>;

export const buildingAssets: Readonly<Record<string, LodFiles>> = Object.fromEntries(
  buildingNames.map(name => [name, {
    high: name + "-high.glb",
    medium: name + "-medium.glb",
    low: name + "-low.glb",
  }]),
);
