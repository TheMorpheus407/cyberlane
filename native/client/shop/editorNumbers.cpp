#include "client/shop/editorNumbers.h"

#include "base/inexact.h"

namespace cl::client {

static double decimals(double step);
static double snapNice(double v);

static double decimals(double step) {
  const std::string s = base::str(step);
  const double dot = base::indexOf(s, ".");
  return dot < 0 ? 0 : base::length(s) - dot - 1;
}

/** Step of a number field: 1 for whole numbers, otherwise from the width of the range. */
double stepFor(base::Ref<NumberDomain> d) {
  if (d->step.has()) return *d->step;
  if (d->integer.orElse(false)) return 1;
  const double span = d->max - d->min;
  if (span <= 0.5) return 0.01;
  if (span <= 1.5) return 0.05;
  if (span <= 20) return 0.1;
  if (span <= 400) return 1;
  return 5;
}

/** Removes floating point noise: 0.30000000000000004 -> 0.3. */
double tidy(double v) {
  return base::toNumber(base::toFixed(v, 6));
}

double clampNumber(base::Ref<NumberDomain> d, double v) {
  double x = base::min(d->max, base::max(d->min, v));
  if (d->integer.orElse(false)) x = base::min(d->max, base::max(d->min, base::round(x)));
  return tidy(x);
}

/**
 * Wide ranges get a non-linear slider so that small values stay reachable (a recharge of 0.5 to 600 seconds):
 * logarithmic if the range starts above 0, square root if it starts at 0.
 */
Scale sliderScale(base::Ref<NumberDomain> d) {
  if (d->min > 0 && d->max / d->min >= 50) return Scale::log;
  if (d->min <= 0 && d->max - d->min >= 100) return Scale::sqrt;
  return Scale::lin;
}

/** Rounds a value of a non-linear slider to two meaningful digits or so. */
static double snapNice(double v) {
  const double a = base::abs(v);
  const double q = a < 1 ? 0.05 : a < 10 ? 0.1 : a < 100 ? 1 : a < 1000 ? 5 : 10;
  return base::round(v / q) * q;
}

/**
 * Highest slider position; sliders run over whole positions 0..sliderMax. Linear sliders have one position per
 * step from the minimum, and the last one is the maximum even if the range is not a whole number of steps.
 */
double sliderMax(base::Ref<NumberDomain> d) {
  if (sliderScale(d) != Scale::lin) return SLIDER_STEPS;
  return base::max(1, base::ceil((d->max - d->min) / stepFor(d) - 1e-9));
}

/** Slider position of a value. */
double toSlider(base::Ref<NumberDomain> d, double v) {
  const double x = base::min(d->max, base::max(d->min, v));
  const Scale scale = sliderScale(d);
  if (scale == Scale::lin) return base::min(sliderMax(d), base::round((x - d->min) / stepFor(d)));
  double t = base::NaN;
  if (scale == Scale::log)
    t = base::inexact::log(x / d->min) / base::inexact::log(d->max / d->min);
  else
    t = base::sqrt((x - d->min) / (d->max - d->min));
  return base::round(t * SLIDER_STEPS);
}

/** Value of a slider position, snapped and inside the domain. */
double fromSlider(base::Ref<NumberDomain> d, double pos) {
  const Scale scale = sliderScale(d);
  if (scale == Scale::lin) {
    const double step = stepFor(d);
    const double i = base::min(sliderMax(d), base::max(0, base::round(pos)));
    const double places = base::max(decimals(step), decimals(d->min));
    return clampNumber(d, base::toNumber(base::toFixed(d->min + i * step, places)));
  }
  const double t = base::min(1, base::max(0, pos / SLIDER_STEPS));
  if (t <= 0) return d->min;
  if (t >= 1) return d->max;
  const double raw = scale == Scale::log ? d->min * base::inexact::pow(d->max / d->min, t) : d->min + (d->max - d->min) * t * t;
  return clampNumber(d, snapNice(raw));
}

/** A starting value inside a range: the geometric middle for ranges above 0, a quarter for ranges from 0. */
double sensibleNumber(base::Ref<NumberDomain> d) {
  const double raw = d->min > 0 ? base::sqrt(d->min * d->max) : d->min + (d->max - d->min) / 4;
  return clampNumber(d, snapNice(raw));
}

}  // namespace cl::client
