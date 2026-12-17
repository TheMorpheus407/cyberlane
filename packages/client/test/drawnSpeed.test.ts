import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { drawnSpeed, newSpeedTrack } from "../src/game/drawnSpeed.ts";

const FRAME = 1 / 60;
const WALK = 4.4;
/** Above this a figure counts as dashing (`figureAnim.ts`). */
const DASH = 11;

describe("drawn ground speed", () => {
  it("reads a steady walk as its speed", () => {
    const track = newSpeedTrack();
    let speed = 0;
    for (let i = 0; i < 10; i++) speed = drawnSpeed(track, WALK * FRAME, FRAME);
    assert.ok(Math.abs(speed - WALK) < 1e-9);
  });

  it("does not read one uneven frame of a walk as a dash, at any walking speed in the game", () => {
    for (const walk of [WALK, 5.5, 7]) {
      const track = newSpeedTrack();
      for (let i = 0; i < 5; i++) drawnSpeed(track, walk * FRAME, FRAME);
      // Two frames' worth of ground in one frame's time, then nothing in the next: what an uneven frame looks like.
      const spike = drawnSpeed(track, walk * FRAME * 2, FRAME);
      const after = drawnSpeed(track, 0, FRAME);
      assert.ok(spike < DASH, `walk ${walk}: spike reads ${spike.toFixed(1)}`);
      assert.ok(Math.abs(after - walk) < 1e-9, "the frame after still reads as walking");
    }
  });

  it("divides a stalled frame's step by the time that passed", () => {
    const track = newSpeedTrack();
    for (let i = 0; i < 5; i++) drawnSpeed(track, WALK * FRAME, FRAME);
    assert.ok(drawnSpeed(track, WALK * 0.3, 0.3) <= WALK + 1e-6);
  });

  it("shows a stop one frame late and a dash within two frames", () => {
    const track = newSpeedTrack();
    for (let i = 0; i < 5; i++) drawnSpeed(track, WALK * FRAME, FRAME);
    drawnSpeed(track, 26 * FRAME, FRAME);
    assert.ok(drawnSpeed(track, 26 * FRAME, FRAME) > DASH);
    drawnSpeed(track, 0, FRAME);
    assert.equal(drawnSpeed(track, 0, FRAME), 0);
  });

  it("shows a teleport as a jump in its own frame and nothing after it", () => {
    const track = newSpeedTrack();
    for (let i = 0; i < 5; i++) drawnSpeed(track, WALK * FRAME, FRAME);
    assert.ok(drawnSpeed(track, 60, FRAME) > 45, "far above any dash");
    assert.ok(drawnSpeed(track, 0, FRAME) > 45, "still a jump in the frame after, never a walk or a dash");
    assert.equal(drawnSpeed(track, 0, FRAME), 0);
  });
});
