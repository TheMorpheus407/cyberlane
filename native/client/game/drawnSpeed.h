// The ground speed a drawn unit is judged by (run, dash, jump). One frame's step divided by one frame's time is
// not it: frames are uneven, so a walking unit shows twice its speed for a single frame now and then, which used
// to start a dash clip and the dash effects under a walking figure, and none of it for the frame after, which
// flickered the run clip. A unit is as fast as the slower of two readings: the faster of this frame and the one
// before, or the last three frames together. A stop shows a frame late, a dash after a frame or two, a jump
// (teleport) in the very frame it happens, and a lone uneven frame not at all.
// Pure logic, tested in `packages/client/test/drawnSpeed.test.ts`.

#pragma once

#include "base/base.h"

namespace cl::client {

/** The two frames before this one: distance moved and time taken. */
struct SpeedTrack {
  double d1;
  double t1;
  double d2;
  double t2;
};
CL_FIELDS(SpeedTrack, d1, t1, d2, t2);

base::Ref<SpeedTrack> newSpeedTrack();

/** Feeds this frame's step (metres) and its real duration (seconds); returns the speed to judge the unit by. */
double drawnSpeed(base::Ref<SpeedTrack> track, double dist, double dt);

}  // namespace cl::client
