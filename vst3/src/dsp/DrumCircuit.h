#pragma once
// Building blocks shared by the circuit-based drum voices.
#include <algorithm>
#include <array>
#include <cmath>

// The fitting tool outside the repository needs the component values writable.
#ifdef VV_DRUM_CALIBRATION
#define VV_DRUM_VALUES inline
#else
#define VV_DRUM_VALUES inline constexpr
#endif

namespace VibeVolt::Dsp::DrumCircuit {

using Knob4 = std::array<double, 4>;  // positions 0, 0.3, 0.7, 1
using Knob5 = std::array<double, 5>;  // positions 0, 0.25, 0.5, 0.75, 1

inline constexpr double kTau = 6.28318530717958647692;

inline double knob(const Knob4& v, double k) noexcept {
  k = std::clamp(k, 0.0, 1.0);
  if (k < 0.3) return v[0] + (v[1] - v[0]) * (k / 0.3);
  if (k < 0.7) return v[1] + (v[2] - v[1]) * ((k - 0.3) / 0.4);
  return v[2] + (v[3] - v[2]) * ((k - 0.7) / 0.3);
}

inline double knob(const Knob5& v, double k) noexcept {
  const double x = std::clamp(k, 0.0, 1.0) * 4.0;
  const int i = std::min(3, static_cast<int>(x));
  return v[static_cast<size_t>(i)] + (v[static_cast<size_t>(i) + 1] - v[static_cast<size_t>(i)]) * (x - i);
}

inline double fall(double ms, double sr) noexcept { return std::exp(-1000.0 / (std::max(0.01, ms) * sr)); }

// Triangle core, reset by the trigger.
struct Triangle {
  double phase = 0.0;
  double next(double step) noexcept {
    phase += step;
    phase -= std::floor(phase);
    const double p = phase + 0.25;
    return 1.0 - 4.0 * std::fabs(p - std::floor(p) - 0.5);
  }
};

// Diode pair after the oscillator; `bias` is the mismatch of the two diodes.
struct Shaper {
  double drive = 1.0, bias = 0.0, zero = 0.0, scale = 1.0;
  void set(double d, double b) noexcept {
    drive = d;
    bias = b;
    zero = std::tanh(b);
    scale = 1.0 / std::tanh(d);
  }
  double operator()(double x) const noexcept { return (std::tanh(x * drive + bias) - zero) * scale; }
};

struct OnePole {
  double z = 0.0, a = 0.0;
  void set(double hz, double sr) noexcept { a = 1.0 - std::exp(-kTau * std::min(hz, sr * 0.45) / sr); }
  double low(double x) noexcept { return z += (x - z) * a; }
  double high(double x) noexcept { return x - low(x); }
};

// Two-pole section (trapezoidal state variable form).
struct TwoPole {
  double s1 = 0.0, s2 = 0.0, g = 0.0, k = 1.0, d = 1.0;
  double lp = 0.0, bp = 0.0, hp = 0.0;
  void set(double hz, double q, double sr) noexcept {
    g = std::tan(kTau * 0.5 * std::min(hz, sr * 0.45) / sr);
    k = 1.0 / q;
    d = 1.0 / (1.0 + g * (g + k));
  }
  void push(double x) noexcept {
    hp = (x - (g + k) * s1 - s2) * d;
    bp = g * hp + s1;
    lp = g * bp + s2;
    s1 = 2.0 * bp - s1;
    s2 = 2.0 * lp - s2;
  }
  void clear() noexcept { s1 = s2 = lp = bp = hp = 0.0; }
};

// RC discharge that starts after a hold.
struct Decay {
  double v = 0.0, mul = 0.0;
  int pos = 0, holdLen = 0;
  void set(double ms, double holdMs, double sr) noexcept {
    mul = fall(ms, sr);
    holdLen = static_cast<int>(holdMs * 0.001 * sr);
  }
  void hit() noexcept {
    v = 1.0;
    pos = 0;
  }
  double next() noexcept {
    const double out = v;
    if (pos < holdLen) ++pos;
    else v *= mul;
    return out;
  }
};

// Capacitor charged during the trigger pulse, then discharged.
struct Sweep {
  double v = 0.0, up = 0.0, mul = 0.0;
  int pos = 0, len = 0;
  void set(double chargeMs, double pulseMs, double ms, double sr) noexcept {
    up = 1.0 - fall(chargeMs, sr);
    mul = fall(ms, sr);
    len = static_cast<int>(pulseMs * 0.001 * sr);
  }
  void hit() noexcept {
    v = 0.0;
    pos = 0;
  }
  double next() noexcept {
    if (pos < len) {
      ++pos;
      v += (1.0 - v) * up;
    } else {
      v *= mul;
    }
    return v;
  }
};

inline constexpr double kSilent = 1.0e-4;

// Output amplifier running into its supply: LEVEL and accent push the sum against the rail.
inline double railed(double x, double rail) noexcept {
  const double a = std::fabs(x) / rail;
  if (a < 0.85) return x;
  return std::copysign(rail * (0.85 + 0.15 * std::tanh((a - 0.85) / 0.15)), x);
}

struct ClapValues {  // four saw envelopes, then a tail through a darker path
  double bandHz;
  double bandQ;
  double spacingMs;
  double burstMs;
  double lastMs;
  double tailMs;
  double tailLpHz;
  double burstHpHz;
  double burstLevel;
  double tailLevel;
  double rail;
  double level;
};

struct Clap {
  TwoPole band;
  OnePole tailLp, burstHp, attackLp;
  double gain = 0.0, volume = 1.0, burst = 0.0, tail = 0.0;
  double burstMul = 0.0, lastMul = 0.0, tailMul = 0.0;
  int pos = -1, spacing = 1;
  const ClapValues* v = nullptr;
  void set(const ClapValues& values, double levelKnob, double time, double sr) noexcept {
    v = &values;
    const auto& c = values;
    volume = levelKnob;
    band.set(c.bandHz, c.bandQ, sr);
    tailLp.set(c.tailLpHz, sr);
    burstHp.set(c.burstHpHz, sr);
    attackLp.set(400.0, sr);
    burstMul = fall(c.burstMs, sr);
    lastMul = fall(c.lastMs * time, sr);
    tailMul = fall(c.tailMs * time, sr);
    spacing = std::max(1, static_cast<int>(c.spacingMs * 0.001 * sr));
  }
  void hit(double velocity) noexcept {
    gain = velocity;
    pos = 0;
    tail = 0.0;
  }
  void stop() noexcept {
    gain = 0.0;
    pos = -1;
  }
  bool on() const noexcept { return pos >= 0; }
  double next(double noise) noexcept {
    const auto& c = *v;
    if (pos <= 3 * spacing && pos % spacing == 0) burst = 1.0;  // four saw envelopes
    if (pos == 3 * spacing) tail = 1.0;
    band.push(noise);
    const double source = band.bp * band.k;
    const double out = burstHp.high(source * burst) * c.burstLevel +
                       tailLp.low(source) * attackLp.low(tail) * c.tailLevel;
    burst *= pos < 3 * spacing ? burstMul : lastMul;
    tail *= tailMul;
    if (++pos > 3 * spacing && std::max(burst, tail) < kSilent) pos = -1;
    return railed(out * gain * volume, c.rail) * c.level;
  }
};

}  // namespace VibeVolt::Dsp::DrumCircuit
