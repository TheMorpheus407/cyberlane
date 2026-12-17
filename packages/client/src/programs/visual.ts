// What the HUD shows of a Program, as visuals.ts makes it. Only the type, in a module without the bundler's icon
// list, so that HUD parts that run in Node tests (the action bar) can name it.
import type { ProgramPrice } from "@cyberlane/sim";
import type { ProgramDescription } from "./describe.ts";
import type { IconSet } from "./focus.ts";
import type { ProgramInfo } from "./model.ts";

export interface ProgramVisual {
  info: ProgramInfo;
  desc: ProgramDescription;
  icon: { set: IconSet; tile: number; url: string; filter: string };
  /** The Program priced alone (regulation Operative, no Augments), or null if the price function refused it. */
  alone: ProgramPrice | null;
}
