#pragma once
// LFO waveforms shared by the MOD panel and the rack's modulation effects.
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace VibeVolt::Dsp {

enum class ModLfoShape : uint8_t {
  Sine = 0,
  Tri,
  SawUp,
  SawDown,
  Square,
  SampleHold,
  SmoothRnd,
  ExpDecay,
  Step8,
  Bounce,
  Tresillo,
  Euclid5
};

inline ModLfoShape parseLfoShapeName(std::string_view s) noexcept {
  if (s == "tri") return ModLfoShape::Tri;
  if (s == "sawUp" || s == "saw") return ModLfoShape::SawUp;
  if (s == "sawDown" || s == "ramp") return ModLfoShape::SawDown;
  if (s == "square" || s == "sq") return ModLfoShape::Square;
  if (s == "sh" || s == "sampleHold") return ModLfoShape::SampleHold;
  if (s == "smoothRnd" || s == "smooth") return ModLfoShape::SmoothRnd;
  if (s == "expDecay" || s == "exp") return ModLfoShape::ExpDecay;
  if (s == "step8") return ModLfoShape::Step8;
  if (s == "bounce") return ModLfoShape::Bounce;
  if (s == "tresillo") return ModLfoShape::Tresillo;
  if (s == "euclid5") return ModLfoShape::Euclid5;
  return ModLfoShape::Sine;
}

// Value 0..1 at phase `p`. rndPrev / rndNow are the random values of the previous and the current cycle.
inline double lfoShapeValue(ModLfoShape shape, double p, double rndPrev, double rndNow) noexcept {
  const double ph = p - std::floor(p);
  switch (shape) {
    case ModLfoShape::Sine:
      return 0.5 + 0.5 * std::sin(ph * 6.283185307179586);
    case ModLfoShape::Tri:
      return (ph < 0.5) ? (ph * 2.0) : (2.0 - ph * 2.0);
    case ModLfoShape::SawUp:
      return ph;
    case ModLfoShape::SawDown:
      return 1.0 - ph;
    case ModLfoShape::Square:
      return (ph < 0.5) ? 1.0 : 0.0;
    case ModLfoShape::SampleHold:
      return rndNow;
    case ModLfoShape::SmoothRnd: {
      const double t = ph * ph * (3.0 - 2.0 * ph);
      return rndPrev + (rndNow - rndPrev) * t;
    }
    case ModLfoShape::Step8:
      return std::floor(ph * 8.0) / 7.0;
    case ModLfoShape::Bounce: {
      // Four progressively shorter parabolic bounces within one cycle.
      const double start = ph < 0.5 ? 0.0 : ph < 0.75 ? 0.5 : ph < 0.875 ? 0.75 : 0.875;
      const double length = start < 0.75 ? (1.0 - start) * 0.5 : 0.125;
      const double t = (ph - start) / length;
      return (1.0 - start) * 4.0 * t * (1.0 - t);
    }
    case ModLfoShape::Tresillo:
    case ModLfoShape::Euclid5: {
      // Onsets at 0,3,6 or 0,2,3,5,6. Phase offset rotates the pattern.
      const unsigned mask = shape == ModLfoShape::Tresillo ? 0x49u : 0x6du;
      const double position = ph * 8.0;
      const auto step = static_cast<unsigned>(position);
      const double decay = 1.0 - (position - step);
      return (mask & (1u << step)) ? decay * decay : 0.0;
    }
    case ModLfoShape::ExpDecay:
      return std::exp(-5.0 * ph);
  }
  return 0.5;
}

// The wave that moves a modulation effect. "Classic" keeps the motion built into the modelled circuit.
struct FxWave {
  bool classic = true;
  ModLfoShape shape = ModLfoShape::Sine;
  uint32_t cycle = 0;

  void set(std::string_view name) noexcept {
    classic = name.empty() || name == "classic";
    shape = parseLfoShapeName(name);
  }
  void reset() noexcept { cycle = 0; last_.fill(-1.0); }
  void prepare(double sampleRate) noexcept { smooth_ = 1.0 - std::exp(-1.0 / (0.003 * sampleRate)); }

  // Value 0..1 for one of the effect's lines. Jumps are rounded over 3 ms, so a square does not click.
  double at(int line, double phase) noexcept {
    const double whole = std::floor(phase);
    const uint32_t n = cycle + static_cast<uint32_t>(whole);
    const double v = lfoShapeValue(shape, phase, random(n - 1u), random(n));
    double& s = last_[static_cast<size_t>(line)];
    if (s < 0.0) s = v;
    s += (v - s) * smooth_;
    return s;
  }

 private:
  static double random(uint32_t n) noexcept {
    n = (n ^ 0x9E3779B9u) * 0x85EBCA6Bu;
    n = (n ^ (n >> 13)) * 0xC2B2AE35u;
    return static_cast<double>((n ^ (n >> 16)) >> 8) / 16777215.0;
  }
  std::array<double, 3> last_{-1.0, -1.0, -1.0};
  double smooth_ = 0.01;
};

} // namespace VibeVolt::Dsp
