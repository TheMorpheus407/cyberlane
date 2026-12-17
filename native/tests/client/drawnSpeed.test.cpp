#include "client/game/drawnSpeed.h"
#include "base/test.h"

namespace cl::client {

static constexpr double FRAME = 1.0 / 60;
static constexpr double WALK = 4.4;
/** Above this a figure counts as dashing (`figureAnim.ts`). */
static constexpr double DASH = 11;

[[maybe_unused]] static const std::string suite = "drawn ground speed";

CL_TEST("reads a steady walk as its speed") {
  const auto track = newSpeedTrack();
  double speed = 0;
  for (double i = 0; i < 10; i++) speed = drawnSpeed(track, WALK * FRAME, FRAME);
  test::ok(base::abs(speed - WALK) < 1e-9);
}

CL_TEST("does not read one uneven frame of a walk as a dash, at any walking speed in the game") {
  for (const auto& walk : base::Array<double>{WALK, 5.5, 7}) {
    const auto track = newSpeedTrack();
    for (double i = 0; i < 5; i++) drawnSpeed(track, walk * FRAME, FRAME);
    // Two frames' worth of ground in one frame's time, then nothing in the next: what an uneven frame looks like.
    const double spike = drawnSpeed(track, walk * FRAME * 2, FRAME);
    const double after = drawnSpeed(track, 0, FRAME);
    test::ok(spike < DASH, base::cat("walk ", walk, ": spike reads ", base::toFixed(spike, 1)));
    test::ok(base::abs(after - walk) < 1e-9, "the frame after still reads as walking");
  }
}

CL_TEST("divides a stalled frame's step by the time that passed") {
  const auto track = newSpeedTrack();
  for (double i = 0; i < 5; i++) drawnSpeed(track, WALK * FRAME, FRAME);
  test::ok(drawnSpeed(track, WALK * 0.3, 0.3) <= WALK + 1e-6);
}

CL_TEST("shows a stop one frame late and a dash within two frames") {
  const auto track = newSpeedTrack();
  for (double i = 0; i < 5; i++) drawnSpeed(track, WALK * FRAME, FRAME);
  drawnSpeed(track, 26 * FRAME, FRAME);
  test::ok(drawnSpeed(track, 26 * FRAME, FRAME) > DASH);
  drawnSpeed(track, 0, FRAME);
  test::equal(drawnSpeed(track, 0, FRAME), 0);
}

CL_TEST("shows a teleport as a jump in its own frame and nothing after it") {
  const auto track = newSpeedTrack();
  for (double i = 0; i < 5; i++) drawnSpeed(track, WALK * FRAME, FRAME);
  test::ok(drawnSpeed(track, 60, FRAME) > 45, "far above any dash");
  test::ok(drawnSpeed(track, 0, FRAME) > 45, "still a jump in the frame after, never a walk or a dash");
  test::equal(drawnSpeed(track, 0, FRAME), 0);
}

}  // namespace cl::client
