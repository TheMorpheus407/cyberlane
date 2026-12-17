// Operative voice lines: who says what on which occasion, cooldowns, cadence and subtitle text (pure).

/** When an Operative speaks. The figure's bible (docs/characters/<id>.md) names the occasion of each line. */
export type VoiceOccasion =
  | "select"
  | "matchStart"
  | "kill"
  | "death"
  | "buying"
  | "lowIntegrity"
  | "skillshotHit"
  | "beforeHit"
  | "hitTaken"
  | "nodeDestroyed"
  | "impressed"
  | "fogHit"
  | "victory";

/**
 * The recorded lines of each figure (art/audio/voices/<id>/) by occasion.
 * `select` plays the Operative's signature intro line on portrait selection in the lobby/room;
 * `victory` celebrates a match win with the character's triumphant kill/signature line when available.
 */
export const VOICE_LINES: Record<string, Partial<Record<VoiceOccasion, string>>> = {
  lux: {
    matchStart: "lux_match_start",
    skillshotHit: "lux_focus_clip_that",
    lowIntegrity: "lux_low_integrity",
    kill: "lux_kill_on_halo",
  },
  hush: {
    matchStart: "hush_match_start",
    beforeHit: "hush_before_hit",
    kill: "hush_kill",
    death: "hush_death",
  },
  magpie: {
    matchStart: "magpie_match_start",
    kill: "magpie_kill_steal",
    hitTaken: "magpie_hit_taken",
    death: "magpie_death",
  },
  halo: {
    matchStart: "halo_match_start",
    kill: "halo_kill",
    buying: "halo_buying",
    death: "halo_death",
  },
  afk: {
    matchStart: "afk_match_start",
    kill: "afk_kill",
    death: "afk_death",
    impressed: "afk_impressed",
  },
  oma: {
    matchStart: "oma_match_start",
    nodeDestroyed: "oma_node_destroyed",
    kill: "oma_kill",
    death: "oma_death",
  },
  opal: {
    matchStart: "opal_match_start",
    kill: "opal_kill",
    death: "opal_death",
    buying: "opal_buying",
  },
  volty: {
    death: "volty_death_four_seasons",
  },
  mvp: {
    matchStart: "mvp_match_start",
    kill: "mvp_kill",
    death: "mvp_death",
    buying: "mvp_buying",
  },
  sudo: {
    matchStart: "sudo_match_start",
    kill: "sudo_kill",
    death: "sudo_death",
    fogHit: "sudo_fog_hit",
  },
};

/** Exact subtitle text for every recorded Operative line (as in the cast's line sheet). */
export const VOICE_TEXT: Record<string, string> = {
  lux_match_start: "Chat, we're live. Try to keep up.",
  lux_focus_clip_that: "Hold still. Hold still. Clip that.",
  lux_low_integrity: "Not the face. NOT the face!",
  lux_kill_on_halo: "And that's why I get the close-ups!",
  hush_match_start: "Let us be gentle with each other... as far as the rules allow.",
  hush_before_hit: "I am sorry... about this.",
  hush_kill: "Rest now. You will be back in a moment.",
  hush_death: "Ah... My turn.",
  magpie_match_start: "Dolores, say hello to the nice people!",
  magpie_kill_steal: "Ooh, is that yours? Not anymore!",
  magpie_hit_taken: "Ouch! Son of a socket wrench, that stung!",
  magpie_death: "Hah! Worth it!",
  halo_match_start: "Hello, district! Four more seasons.",
  halo_kill: "This one's for the fans!",
  halo_buying: "The label will bill me for that.",
  halo_death: "Please... don't use that take.",
  afk_match_start: "Is it on? ... It's on.",
  afk_kill: "Huh... that branch works.",
  afk_death: "Okay. That's a bug. Mine or yours?",
  afk_impressed: "Wait. Wait, show me how you did that.",
  oma_match_start: "Shall we? I have a programme at nine.",
  oma_node_destroyed: "Load-bearing weld, left side. I told them.",
  oma_kill: "You telegraph, dear.",
  oma_death: "At my age one sits down when one can.",
  opal_match_start: "Perfection doesn't age.",
  opal_kill: "Flawless.",
  opal_death: "This unit will be... I will be right back.",
  opal_buying: "New season. New me.",
  volty_death_four_seasons: "...four seasons.",
  mvp_match_start: "Welcome to the demo. Please hold your questions.",
  mvp_kill: "That feature is now live.",
  mvp_death: "This is a known issue.",
  mvp_buying: "Thank you to our investors. Both of them.",
  sudo_match_start: "Thank you for holding. How can I ruin your day?",
  sudo_kill: "Ticket closed.",
  sudo_death: "Have you tried... Ugh. Respawning.",
  sudo_fog_hit: "That wasn't in your vision, sweetie. I checked server-side.",
};

/** Seconds before the same figure says a line for the same occasion again. */
export const VOICE_COOLDOWN: Record<VoiceOccasion, number> = {
  select: 0,
  matchStart: 1e9,
  kill: 6,
  death: 3,
  buying: 45,
  lowIntegrity: 40,
  skillshotHit: 25,
  beforeHit: 35,
  hitTaken: 30,
  nodeDestroyed: 20,
  impressed: 60,
  fogHit: 30,
  victory: 1e9,
};

/**
 * Seconds a figure's line may wait for the speech channel (speechChannel.ts) before it is stale and dropped: a
 * take-down line still fits after the announcer's call on the same kill, a start line after the match start call.
 */
export const VOICE_STALE: Record<VoiceOccasion, number> = {
  select: 1,
  matchStart: 6,
  kill: 3.5,
  death: 2.5,
  buying: 3,
  lowIntegrity: 2,
  skillshotHit: 2,
  beforeHit: 1.5,
  hitTaken: 2,
  nodeDestroyed: 3,
  impressed: 3,
  fogHit: 2,
  victory: 6,
};

/**
 * Whether a figure speaks on this occasion. In play the lines came too often; a line after taking down an
 * enemy Operative is the one that is welcome. So by default only the take-down line;
 * every other occasion with the setting "More lines".
 */
export function speaksOn(occasion: VoiceOccasion, moreLines: boolean): boolean {
  return moreLines || occasion === "kill";
}

/**
 * The figures' lines when an Operative dies: the killer's take-down line if it killed an enemy Operative; with
 * "More lines" also the victim's line and the own figure's when a teammate made the kill.
 */
export function killLines(killerSeat: number, victimSeat: number, mySeat: number, teamOf: (seat: number) => string | undefined, moreLines: boolean): { seat: number; occasion: VoiceOccasion }[] {
  const killerTeam = killerSeat >= 0 ? teamOf(killerSeat) : undefined;
  const takedown = killerTeam !== undefined && killerTeam !== teamOf(victimSeat);
  const lines: { seat: number; occasion: VoiceOccasion }[] = [];
  if (takedown) lines.push({ seat: killerSeat, occasion: "kill" });
  if (!moreLines) return lines;
  lines.push({ seat: victimSeat, occasion: "death" });
  if (takedown && killerSeat !== mySeat && killerTeam === teamOf(mySeat)) lines.push({ seat: mySeat, occasion: "impressed" });
  return lines;
}

/** Who speaks: the own Operative's lines outrank everyone else's. */
export const VOICE_PRIORITY = { own: 2, other: 1, ownMatchStart: 3, victory: 3 } as const;

export interface VoiceGo {
  line: string;
  text: string;
  speaker: string;
}

/**
 * Which Operative barks are said at all: cooldowns per figure and occasion, a match-wide cadence for other
 * Operatives' chatter, and quiet for non-urgent barks during critical alerts. When a line is said is the speech
 * channel's (speechChannel.ts): it waits for the line in progress and never cuts it.
 */
export class VoiceDirector {
  /** Minimum global cadence gap between non-priority barks across all Operatives, seconds. */
  readonly globalCadence: number;
  private readonly last = new Map<string, number>();
  private lastGlobalAt = -1e9;
  private threatBusyUntil = 0;
  readonly stats = { said: 0, cooldown: 0, missing: 0, yieldedThreat: 0, cadence: 0 };

  constructor(globalCadence = 0) {
    this.globalCadence = globalCadence;
  }

  /** Resolves the voice line ID for a figure & occasion, including select/victory reuse of existing cast files. */
  static lineFor(figure: string, occasion: VoiceOccasion): string | null {
    const entry = VOICE_LINES[figure];
    if (!entry) return null;
    if (occasion === "select") return entry.matchStart ?? entry.death ?? null;
    if (occasion === "victory") return entry.kill ?? entry.matchStart ?? null;
    return entry[occasion] ?? null;
  }

  static textFor(line: string): string {
    return VOICE_TEXT[line] ?? "";
  }

  /** Informs the voice director that a critical alert/threat sounds until `until` (seconds). */
  setThreatBusy(until: number): void {
    this.threatBusyUntil = Math.max(this.threatBusyUntil, until);
  }

  reset(): void {
    this.last.clear();
    this.lastGlobalAt = -1e9;
    this.threatBusyUntil = 0;
  }

  /** The line the figure says now or as soon as the channel is free, or null if it says nothing. */
  request(now: number, figure: string, occasion: VoiceOccasion, priority: number): VoiceGo | null {
    const line = VoiceDirector.lineFor(figure, occasion);
    if (!line) {
      this.stats.missing++;
      return null;
    }
    if (occasion !== "select" && occasion !== "victory" && priority < VOICE_PRIORITY.ownMatchStart && now < this.threatBusyUntil) {
      this.stats.yieldedThreat++;
      return null;
    }
    const key = `${figure}:${occasion}`;
    const last = this.last.get(key);
    if (last !== undefined && now - last < VOICE_COOLDOWN[occasion]) {
      this.stats.cooldown++;
      return null;
    }
    if (this.globalCadence > 0 && occasion !== "select" && occasion !== "matchStart" && occasion !== "victory" && priority < VOICE_PRIORITY.own) {
      if (now - this.lastGlobalAt < this.globalCadence) {
        this.stats.cadence++;
        return null;
      }
    }
    this.last.set(key, now);
    if (occasion !== "select") this.lastGlobalAt = now;
    this.stats.said++;
    return { line, text: VoiceDirector.textFor(line), speaker: figure.toUpperCase() };
  }
}
