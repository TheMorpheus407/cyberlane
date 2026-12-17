// HUD events arrive in 100 ms batches. Keep each batch exactly once and release it at
// its world tick, with a deadline if the interpolation clock stalls after the match.
#include "client/game/contactViews.h"
