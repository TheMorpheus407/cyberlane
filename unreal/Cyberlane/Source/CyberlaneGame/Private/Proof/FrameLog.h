#pragma once
#include "CoreMinimal.h"
#include "client/view/frame.h"

/**
 * The frame times of a match's start, for the loading's proof: with -CyberlaneFrameLog=<file> every frame from the
 * loading screen's first to ten seconds into the match is kept (wall clock, never the game's capped step) and written
 * as lines "seconds since the loading began, stretch, the frame's clock, milliseconds"; the log gets one summary line
 * per stretch (loading, countdown, the match's first second, its first ten). Without the argument it does nothing.
 */
namespace CyberlaneFrameLog {
void Note(const cl::view::Frame& Frame);
}
