#pragma once

#include "base/base.h"
#include "client/shop/editorPrimitives.h"

namespace cl::client {

/** Step of a number field: 1 for whole numbers, otherwise from the width of the range. */
double stepFor(base::Ref<NumberDomain> d);

/** Removes floating point noise: 0.30000000000000004 -> 0.3. */
double tidy(double v);

double clampNumber(base::Ref<NumberDomain> d, double v);

CL_ENUM(Scale, lin, log, sqrt);

/** Positions of a non-linear slider (an arrow key moves one position, about 3.6 % on a log scale of 1:1200). */
inline constexpr double SLIDER_STEPS = 200;

/**
 * Wide ranges get a non-linear slider so that small values stay reachable (a recharge of 0.5 to 600 seconds):
 * logarithmic if the range starts above 0, square root if it starts at 0.
 */
Scale sliderScale(base::Ref<NumberDomain> d);

/**
 * Highest slider position; sliders run over whole positions 0..sliderMax. Linear sliders have one position per
 * step from the minimum, and the last one is the maximum even if the range is not a whole number of steps.
 */
double sliderMax(base::Ref<NumberDomain> d);

/** Slider position of a value. */
double toSlider(base::Ref<NumberDomain> d, double v);

/** Value of a slider position, snapped and inside the domain. */
double fromSlider(base::Ref<NumberDomain> d, double pos);

/** A starting value inside a range: the geometric middle for ranges above 0, a quarter for ranges from 0. */
double sensibleNumber(base::Ref<NumberDomain> d);

}  // namespace cl::client
