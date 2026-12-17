// The speech channel on the level of events (src/audio/speechChannel.ts): which lines start, end and are dropped,
// and when, with several lines arriving at once. The fault: at the start of a match only "Thank you
// for holding" was heard of SUDO's line.
import assert from "node:assert/strict";
import test from "node:test";
import { AnnouncerQueue, type AnnouncerEvent } from "../src/audio/announcerModel.ts";
import { SpeechChannel, type SpeechEvent } from "../src/audio/speechChannel.ts";
import { VOICE_PRIORITY, VOICE_STALE, VoiceDirector, type VoiceOccasion } from "../src/audio/voiceDirector.ts";

type Arrival = { at: number; announce: AnnouncerEvent } | { at: number; figure: string; occasion: VoiceOccasion; priority: number };

/** Plays the arrivals through one channel in steps of 50 ms, as the engine does each frame; a line lasts `seconds[line]`. */
function play(arrivals: Arrival[], seconds: Record<string, number>, until: number): SpeechEvent[] {
  const announcer = new AnnouncerQueue();
  const voices = new VoiceDirector();
  const channel = new SpeechChannel<null>();
  let endsAt = Infinity;
  for (let step = 0; step * 0.05 <= until; step++) {
    const now = step * 5 / 100;
    for (const a of arrivals.filter((x) => Math.abs(x.at - now) < 1e-6)) {
      if ("announce" in a) {
        announcer.enqueue(now, a.announce);
      } else {
        const go = voices.request(now, a.figure, a.occasion, a.priority);
        if (go) channel.wait(go.line, a.priority, now + VOICE_STALE[a.occasion], null);
      }
    }
    if (now >= endsAt - 1e-6) {
      channel.ended(now);
      endsAt = Infinity;
    }
    const next = channel.next(now, announcer);
    if (next) {
      const line = next.kind === "announcer" ? next.call.file : next.line;
      channel.started(now, line);
      endsAt = now + seconds[line];
    }
  }
  return channel.history;
}

test("match start: the announcer's call, SUDO's start line and the first wave are each heard to their end, in turn", () => {
  const events = play([
    { at: 2.15, figure: "sudo", occasion: "matchStart", priority: VOICE_PRIORITY.ownMatchStart },
    { at: 2.15, announce: "match_start" },
    { at: 5, announce: "first_wave" },
  ], { match_start: 1.9, sudo_match_start: 4.2, first_wave: 1.3 }, 12);
  assert.deepEqual(events, [
    { at: 2.15, kind: "start", line: "match_start" },
    { at: 4.05, kind: "end", line: "match_start" },
    { at: 4.35, kind: "start", line: "sudo_match_start" },
    { at: 8.55, kind: "end", line: "sudo_match_start" },
    { at: 8.85, kind: "start", line: "first_wave" },
    { at: 10.15, kind: "end", line: "first_wave" },
  ]);
});

test("a take-down: the announcer first, then the killer's own line; a line that waited too long is dropped", () => {
  const events = play([
    { at: 20, figure: "magpie", occasion: "kill", priority: VOICE_PRIORITY.other },
    { at: 20, figure: "hush", occasion: "kill", priority: VOICE_PRIORITY.own },
    { at: 20, announce: "kill_you" },
    { at: 20.5, announce: "gate_down_enemy" },
  ], { kill_you: 0.8, gate_down_enemy: 1.5, hush_kill: 2.6, magpie_kill_steal: 2.4 }, 30);
  assert.deepEqual(events, [
    { at: 20, kind: "start", line: "kill_you" },
    { at: 20.8, kind: "end", line: "kill_you" },
    { at: 21.1, kind: "start", line: "gate_down_enemy" },
    { at: 22.6, kind: "end", line: "gate_down_enemy" },
    { at: 22.9, kind: "start", line: "hush_kill" },
    { at: 23.55, kind: "drop", line: "magpie_kill_steal" },
    { at: 25.5, kind: "end", line: "hush_kill" },
  ]);
});
