import { arcadeEnvelopes,pocketDimensions } from "./catalog.ts";
import { objectiveLandmarkDimensions } from "./objectiveLandmarks.ts";

export { pocketDimensions } from "./catalog.ts";

export const envelopes = {
  credence: [5.8,5.8,5.44], bao: [3.8,4.18,4.05], kestrel: [4.6,3.63,3.91],
  longwave: [4.2,4.13,4.13], spotless: [4.1,4.05,3.72], overvolt: [3.4,2.9,2.80],
  holdfast: [4.3,4.13,3.83], charge: [4.1,4.4,3.42], tenement: [4.35,4.78,6.08],
  courtyard: [5.2,4.23,5.39], "corner-house": [5.1,4.9,5.39],
  substation: [3.5,3.05,3.30], kiosk: [2.45,2.33,1.98],
  // Vans and haulers at their size beside a figure (1.7 to 2.3 m tall): on the plots of before they stood 1.5 to
  // 1.6 m tall, shorter than everyone walking past.
  vehicle: [4.75,2.3,2.2], planter: [2.1,.95,1.23], bench: [1.9,.72,.95],
  "market-hauler": [4.5,2.15,2.0], "transit-booth": [3.25,2.77,3.06],
  "planter-hazel": [2.1,.95,1.23], "planter-rain": [2.1,.95,1.23],
  ...arcadeEnvelopes,
  ...pocketDimensions,
  ...objectiveLandmarkDimensions,
} as const;

export type BuildingKind = keyof typeof envelopes;
export type PocketKind = keyof typeof pocketDimensions;
export const isPocketKind = (name: string): name is PocketKind => Object.hasOwn(pocketDimensions,name);
