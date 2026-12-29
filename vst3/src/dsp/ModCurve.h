#pragma once
// Response curve of one modulation route: how the source's travel maps to the target's travel.
#include <cmath>
#include <cstdint>
#include <string_view>

namespace VibeVolt::Dsp {

enum class ModCurve : uint8_t { Lin = 0, Log, Exp };

inline ModCurve parseModCurve(std::string_view s) noexcept {
  return s == "log" ? ModCurve::Log : s == "exp" ? ModCurve::Exp : ModCurve::Lin;
}
inline const char* modCurveName(ModCurve c) noexcept {
  return c == ModCurve::Log ? "log" : c == ModCurve::Exp ? "exp" : "lin";
}

// `u` is 0..1, or -1..1 for a bipolar route (each side is bent on its own, the centre stays put).
inline double bendModCurve(ModCurve c, double u) noexcept {
  if (c == ModCurve::Lin) return u;
  const double a = std::fmin(std::fabs(u), 1.0);
  const double v = c == ModCurve::Exp ? std::pow(a, 2.5) : 1.0 - std::pow(1.0 - a, 2.5);
  return u < 0.0 ? -v : v;
}

} // namespace VibeVolt::Dsp
