#pragma once
#include "DspCommon.h"

namespace VibeVolt::Dsp::StepClock {
// Share straight sixteenths across instruments. Swing delays only the middle
// edge of each pair. A swung step may have more than one sixteenth left.
inline SequencerClockPosition straight(int step, double remaining, double swing) {
  const double s = std::isfinite(swing) ? clamp(swing, -0.5, 0.5) : 0.0;
  const double rem = std::isfinite(remaining) ? remaining : 0.0;
  const int pair = step & 14;
  const double elapsed = clamp((step & 1 ? 2.0 : 1.0 + s) - rem, 0., 2.);
  const int odd = elapsed >= 1.;
  return {true, pair + odd, 1. + odd - elapsed};
}

inline SequencerClockPosition swung(int step, double remaining, double swing) {
  const double s = std::isfinite(swing) ? clamp(swing, -0.5, 0.5) : 0.0;
  const double rem = std::isfinite(remaining) ? clamp(remaining, 0., 1.) : 0.0;
  const double elapsed = (step & 1) + 1. - rem;
  const bool odd = elapsed >= 1. + s;
  return {true, (step & 14) + int(odd), (odd ? 2. : 1. + s) - elapsed};
}
} // namespace VibeVolt::Dsp::StepClock
