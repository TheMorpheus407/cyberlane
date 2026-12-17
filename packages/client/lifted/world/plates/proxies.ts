// Proxy of packages/client/src/game/world/plates/proxies.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
import { type ShopName, type StreetVolume } from "../../../src/game/world/shopPlan.ts";
import { type Fixture } from "../../../src/game/world/fixtures.ts";

export interface Proxy extends StreetVolume { bottom: number; kind: string; fixture?: Fixture; retail?: ShopName; counter?: "bao" | "charge" | "salvage" | "vendor" }
