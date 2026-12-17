// RuntimeView, INSTRUCTION_LIMIT, SWITCHES, median (with RuntimeState, RuntimeStats) of packages/client/src/scripts/runtime.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
import { type SwitchDomain } from "@cyberlane/script-host";
import { type ErrorPlace } from "../../src/scripts/library.ts";
import { type PackageLevel } from "../../src/scripts/levels.ts";

export const SWITCHES: readonly SwitchDomain[] = ["movement", "attack", "programs", "shop"];

/** Instructions a window may use (the host's default limit), for the budget display. */
export const INSTRUCTION_LIMIT = 2_000_000;

export type RuntimeState = "starting" | "running" | "paused" | "halted" | "refused";

export interface RuntimeStats {
  /** Views handed to the script, and answers that came back. */
  windows: number;
  answers: number;
  /** Commands handed to the command path. */
  commands: number;
  /** Answers with commands that came after the next view (one window late: sent; more: dropped). */
  lateAnswers: number;
  /** Commands sent from answers that were one window late (they are expected to land one window on). */
  lateCommands: number;
  /** Commands not sent: from answers two or more windows late, beyond the per-window cap, or refused by the command path. */
  dropped: number;
  /** Acknowledged commands: stamped with the window of their view, or with a later one. */
  onTime: number;
  missed: number;
  /** Milliseconds from the arrival of a view to its commands handed to the connection (the last 300 answers with commands). */
  answerMs: number[];
  /** Milliseconds from the arrival of a view to the script's answer back on the page, with or without commands (the last 300). */
  roundTripMs: number[];
  /** Milliseconds the worker spent on a window, packing the view and running the script (the last 300). */
  workerMs: number[];
  instructionsLast: number;
  instructionsPeak: number;
  memoryBytes: number;
}

export interface RuntimeView {
  name: string;
  level: PackageLevel;
  hash: string;
  state: RuntimeState;
  /** Why the script does not run: the halt's or the refusal's sentence. */
  reason: string | null;
  /** The Lua error behind a halt, with file and line where it names them. */
  place: ErrorPlace | null;
  paused: boolean;
  /** Which domains the package's level permits at all, and the player's switches. */
  domains: Record<SwitchDomain, boolean>;
  switches: Record<SwitchDomain, boolean>;
  /** Domains in which the hand has priority right now, and for how many seconds more. */
  hand: SwitchDomain[];
  handSeconds: number;
  stats: RuntimeStats;
  /** The script's last lines of output, oldest first. */
  log: string[];
}

/** Median of a list of measurements; 0 for none. */
export function median(values: number[]): number {
  if (values.length === 0) return 0;
  const s = values.slice().sort((a, b) => a - b);
  return s[Math.floor(s.length / 2)];
}
