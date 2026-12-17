import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { strideOf } from "../scripts/strideMeasure.ts";
import type { StrideFrame } from "../scripts/strideMeasure.ts";

/** A run at `speed` with a cycle of `cycle` seconds; a foot is down for `stance` of its cycle and slips `slip` metres while down. */
function run(speed: number, cycle: number, stance: number, slip: number): StrideFrame[] {
  const frames: StrideFrame[] = [];
  const foot = (time: number, offset: number): [number, number, number] => {
    const phase = ((time / cycle + offset) % 1 + 1) % 1;
    const stepStart = (Math.floor(time / cycle + offset) - offset) * cycle;
    const planted = speed * stepStart + 0.4;
    if (phase < stance) return [planted + slip * (phase / stance), 0.08, 0.2];
    const swing = (phase - stance) / (1 - stance);
    return [planted + slip + (speed * cycle - slip) * swing, 0.08 + 0.2 * Math.sin(Math.PI * swing), 0.2];
  };
  for (let i = 0; i < 240; i++) {
    const time = i / 60;
    frames.push({ t: time * 1000, x: speed * time, y: 0, left: foot(time, 0), right: foot(time, 0.5), sx: 0, sy: 0 });
  }
  return frames;
}

describe("stride measurement", () => {
  it("finds no slide, the step length and the cadence of a run whose feet are planted", () => {
    const s = strideOf(run(5, 0.75, 0.25, 0), 5);
    assert.ok(Math.abs(s.measuredSpeed - 5) < 0.05);
    assert.ok(s.slideCmMax < 0.2, `slide ${s.slideCmMax}`);
    assert.ok(Math.abs(s.stepM - 1.875) < 0.1, `step ${s.stepM}`);
    assert.ok(Math.abs(s.stepsPerMinute - 160) <= 4, `cadence ${s.stepsPerMinute}`);
  });

  it("reports the slide of feet that slip while they carry weight", () => {
    const s = strideOf(run(5, 0.5, 0.3, 0.3), 5);
    assert.ok(s.slideCmMax > 20 && s.slideCmMax < 32, `slide ${s.slideCmMax}`);
  });

  it("leaves out the stretches where the unit is not at the speed under test", () => {
    const frames = run(5, 0.75, 0.25, 0).map((f, i) => (i > 120 ? { ...f, x: 5 * 2 } : f));
    const s = strideOf(frames, 5);
    assert.ok(s.straightFrames < 130);
    assert.ok(s.slideCmMax < 0.2);
  });
});
