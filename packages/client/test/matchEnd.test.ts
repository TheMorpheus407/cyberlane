// Nothing of the fight sounds after the deciding view (src/audio/matchEnd.ts, the own attack prediction in game.ts,
// the gate in the engine). The fault: the own attack's sound went on firing after the victory.
import assert from "node:assert/strict";
import { test } from "node:test";
import { FIGURES } from "@cyberlane/protocol";
import { ANNOUNCER_EVENTS, type AnnouncerEvent } from "../src/audio/announcerModel.ts";
import { callAfterEnd, effectAfterEnd, lineAfterEnd, stillFighting } from "../src/audio/matchEnd.ts";
import { figureAttackVariants, figureHitCue, operativeAttackSounds, SOUNDS, VOICE_COOLDOWN } from "../src/audio/soundMap.ts";
import type { VoiceOccasion } from "../src/audio/voiceDirector.ts";
import { AttackFlights } from "../src/game/vfxAttackFlight.ts";

/** The tick of the view that names the winner; the server sends no view after it. */
const END = 145;
const attacker = { x: 0, y: 0, mode: "attack", target: 11, range: 6 };
const target = { x: 5, y: 0, radius: 0.5, height: 0.6 };

test("every figure: its basic attack sounds while the match runs, and no attack sound starts from the deciding view on", () => {
  for (const figure of FIGURES) {
    const shots = new AttackFlights(25, 3, 30);
    const starts: { tick: number; id: string }[] = [];
    let releasesAfter = 0;
    // 60 frames a second from tick 100 to 190: the own Operative stands in range of its target the whole time.
    for (let frame = 0; frame <= 180; frame++) {
      const est = 100 + frame / 2;
      const winner = est >= END ? "A" : null;
      const fired = shots.update(frame * 1000 / 60, est, attacker, () => target, stillFighting(true, winner), est - 4.5);
      if (!fired) continue;
      if (winner !== null) releasesAfter++;
      for (const melee of [false, true]) {
        for (const r of operativeAttackSounds(figure, melee, true, {})) if (winner === null || effectAfterEnd(r.id)) starts.push({ tick: est, id: r.id });
      }
    }
    assert.ok(starts.some((s) => s.tick < END && figureAttackVariants(figure).includes(s.id)), `${figure} attacked with its own sound before the end`);
    assert.equal(releasesAfter, 0, `${figure}: the prediction released an attack after the end`);
    assert.deepEqual(starts.filter((s) => s.tick >= END), [], figure);
  }
});

test("after the end: every figure's kit sounds and every fight effect are refused; the Core's fall and the interface play", () => {
  for (const figure of FIGURES) {
    for (const id of [...figureAttackVariants(figure), figureHitCue(figure), "op_attack_melee", "op_attack_ranged"]) {
      assert.ok(id && SOUNDS[id], `${figure}: ${id} is a sound of the list`);
      assert.equal(effectAfterEnd(id), false, `${figure}: ${id}`);
    }
  }
  for (const [id, info] of Object.entries(SOUNDS)) {
    assert.equal(effectAfterEnd(id), id === "core_destroyed" || info.group === "ui", id);
  }
  const ends: AnnouncerEvent[] = ["core_destroyed_own", "core_destroyed_enemy", "victory", "defeat", "draw"];
  for (const event of Object.keys(ANNOUNCER_EVENTS) as AnnouncerEvent[]) assert.equal(callAfterEnd(event), ends.includes(event), event);
  for (const occasion of Object.keys(VOICE_COOLDOWN) as VoiceOccasion[]) assert.equal(lineAfterEnd(occasion), occasion === "victory", occasion);
});
