// The ground speed a drawn unit is judged by (run, dash, jump). One frame's step divided by one frame's time is
// not it: frames are uneven, so a walking unit shows twice its speed for a single frame now and then, which used
// to start a dash clip and the dash effects under a walking figure, and none of it for the frame after, which
// flickered the run clip. A unit is as fast as the slower of two readings: the faster of this frame and the one
// before, or the last three frames together. A stop shows a frame late, a dash after a frame or two, a jump
// (teleport) in the very frame it happens, and a lone uneven frame not at all.
// Pure logic, tested in `packages/client/test/drawnSpeed.test.ts`.

/** The two frames before this one: distance moved and time taken. */
export interface SpeedTrack {
  d1: number;
  t1: number;
  d2: number;
  t2: number;
}

export function newSpeedTrack(): SpeedTrack {
  return { d1: 0, t1: 0, d2: 0, t2: 0 };
}

/** Feeds this frame's step (metres) and its real duration (seconds); returns the speed to judge the unit by. */
export function drawnSpeed(track: SpeedTrack, dist: number, dt: number): number {
  if (!(dt > 0)) return 0;
  const frame = Math.max(dist / dt, track.t1 > 0 ? track.d1 / track.t1 : 0);
  const window = (track.d2 + track.d1 + dist) / (track.t2 + track.t1 + dt);
  track.d2 = track.d1;
  track.t2 = track.t1;
  track.d1 = dist;
  track.t1 = dt;
  return Math.min(frame, window);
}
