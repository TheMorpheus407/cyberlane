// A match of two script packages, played the same way in Node (hosts in the thread) and in a browser (each
// script in a Web Worker). Shared by browser-check.ts and page.ts; whoever calls it says how a player is made.
import type { BalanceData, Command, MapData, ModeData, PlayerView, PricingData } from "@cyberlane/sim";
import { buildPlayerView, createContext, createHasher, createWorld, hashWorld, step, submitCommand, teamName, WINNER_NONE } from "@cyberlane/sim";
import type { HaltReason, HostStats, ScriptPackage, WorkerStartOptions } from "../../src/index.ts";

export interface DuelInput {
  map: MapData;
  balance: BalanceData;
  mode: ModeData;
  pricing: PricingData;
  /** One package per seat. */
  packages: ScriptPackage[];
  seed: number;
  /** Command windows to play at most. */
  windows: number;
}

export interface DuelPlayer {
  window(view: PlayerView): Promise<{ commands: Command[]; halt: HaltReason | null }>;
  stats(): HostStats | null;
}

export interface DuelResult {
  windows: number;
  tick: number;
  /** Hash of the final state of the rules core. */
  hash: string;
  winner: number;
  commands: number;
  /** Hash over every command of every seat in order. */
  digest: string;
  /** VM instructions per seat, all windows together. */
  instructions: number[];
  halts: (string | null)[];
}

export async function playDuel(input: DuelInput, makePlayer: (seat: number, options: WorkerStartOptions) => Promise<DuelPlayer>): Promise<DuelResult> {
  const ctx = createContext(input.map, input.balance, input.mode, input.pricing);
  const world = createWorld(ctx, input.seed);
  const copy = <T>(value: T): T => JSON.parse(JSON.stringify(value)) as T;
  const players: DuelPlayer[] = [];
  for (let seat = 0; seat < ctx.seats; seat++) {
    const lane = (input.mode.defaultBots ?? [])[seat % ctx.teamSize]?.lane ?? "mid";
    players.push(
      await makePlayer(seat, {
        package: input.packages[seat],
        params: { lane, role: "lane" },
        init: {
          seat,
          team: teamName(world.players[seat].team),
          slot: world.players[seat].slot,
          teamSize: ctx.teamSize,
          tickRate: ctx.rules.tickRate,
          windowTicks: ctx.windowTicks,
          map: copy(input.map),
          balance: copy(ctx.balance),
          mode: copy(input.mode),
          pricing: copy(input.pricing),
        },
        seed: (input.seed * 7919 + seat * 104729 + 17) | 0,
        modeAutomation: input.mode.automation,
      }),
    );
  }
  const digest = createHasher();
  const halts: (string | null)[] = players.map(() => null);
  let commands = 0;
  let windows = 0;
  while (world.winner === WINNER_NONE && windows < input.windows) {
    for (let seat = 0; seat < ctx.seats; seat++) {
      const answer = await players[seat].window(buildPlayerView(ctx, world, seat));
      if (answer.halt && halts[seat] === null) halts[seat] = `${answer.halt.kind}: ${answer.halt.message} ${answer.halt.detail.split("\n")[0]}`;
      for (const cmd of answer.commands) {
        digest.int(seat);
        digest.str(JSON.stringify(cmd));
        if (submitCommand(ctx, world, seat, cmd)) commands++;
      }
    }
    windows++;
    for (let i = 0; i < ctx.windowTicks && world.winner === WINNER_NONE; i++) step(ctx, world);
  }
  return {
    windows,
    tick: world.tick,
    hash: hashWorld(world),
    winner: world.winner,
    commands,
    digest: digest.digest(),
    instructions: players.map((p) => p.stats()?.instructionsTotal ?? -1),
    halts,
  };
}
