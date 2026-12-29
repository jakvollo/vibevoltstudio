#pragma once
// 9009 hi-hats, crash and ride: original synthesis, no recorded audio.
// The memory contents are generated from seeded random modes shaped by coarse third-octave
// levels; the playback path (fixed or tuned clock, 6-bit steps held between clock ticks,
// 4-pole output filter, RC decay of the hats) follows the circuit.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "D909CymbalValues.h"

namespace VibeVolt::Dsp::Cymbals909 {

inline constexpr double kPi = 3.14159265358979323846;
template <size_t N>
double lerpTable(const std::array<double, N>& t, double x) noexcept {
  const double p = std::clamp(x, 0.0, static_cast<double>(N - 1));
  const size_t i = std::min(static_cast<size_t>(p), N - 2);
  return t[i] + (t[i + 1] - t[i]) * (p - static_cast<double>(i));
}

inline double envelopeDb(const Spec& s, double pos) noexcept {
  size_t i = 0;
  while (i + 2 < kEnvAt.size() && pos > kEnvAt[i + 1]) ++i;
  const double f = std::clamp((pos - kEnvAt[i]) / (kEnvAt[i + 1] - kEnvAt[i]), 0.0, 1.0);
  return s.envDb[i] + (s.envDb[i + 1] - s.envDb[i]) * f;
}

inline std::vector<float> buildMemory(const Spec& s) {
  constexpr int kModes = 288;
  uint32_t rng = s.seed | 1u;
  auto rand01 = [&rng]() noexcept {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return static_cast<double>(rng) / 4294967296.0;
  };
  struct Mode { double c, s, ci, si, body, hit, loss; };
  std::vector<Mode> modes(kModes);
  const double top = 0.49 * s.refClockHz;
  const double hitLoss = std::exp(-1.0 / s.hitSteps);
  for (int k = 0; k < kModes; ++k) {
    // Half the modes evenly spaced (a plate), half per octave, so the low end is not empty.
    const double u = (k / 2 + 0.15 + 0.7 * rand01()) / (kModes / 2);
    const bool even = (k & 1) != 0;
    const double f = even ? 180.0 + (top - 180.0) * u : 180.0 * std::pow(top / 180.0, u);
    const double both = 1.0 / (top - 180.0) + 1.0 / (f * std::log(top / 180.0));
    const double band = 3.0 * std::log2(f / 200.0);
    // Energy per Hz from the band level, divided by the number of modes per Hz.
    const double perMode = 1.0 / (0.2316 * f * both * (kModes / 2));
    const double uneven = s.spread * (rand01() + rand01() + rand01() - 1.5) * 2.0;
    const double g = std::sqrt(perMode) * std::pow(10.0, uneven / 20.0);
    const double ph = 2.0 * kPi * rand01();
    const double w = 2.0 * kPi * f / s.refClockHz;
    const double lossDb = s.lowLossDb + (s.highLossDb - s.lowLossDb) * std::clamp((band - 6.0) / 10.0, 0.0, 1.0);
    modes[static_cast<size_t>(k)] = {std::cos(ph), std::sin(ph), std::cos(w), std::sin(w),
        g * std::pow(10.0, lerpTable(s.bodyDb, band) / 20.0),
        g * std::pow(10.0, lerpTable(s.hitDb, band) / 20.0),
        std::pow(10.0, -lossDb / 20.0 / s.length)};
  }
  std::vector<float> out(static_cast<size_t>(s.length));
  double hp1 = 0.0, hp2 = 0.0;
  std::vector<double> x(static_cast<size_t>(s.length));
  for (auto& v : x) {
    double sum = 0.0;
    for (auto& m : modes) {
      sum += m.s * (m.body + m.hit);
      const double c = m.c * m.ci - m.s * m.si;
      m.s = m.s * m.ci + m.c * m.si;
      m.c = c;
      m.body *= m.loss;
      m.hit *= hitLoss;
    }
    const double n = rand01() * 2.0 - 1.0;
    hp1 += (n - hp1) * 0.6;
    hp2 += (n - hp1 - hp2) * 0.6;
    v = sum + (n - hp1 - hp2) * s.noise;
  }
  // The memory holds an even level in 6-bit steps; the overall decay is applied behind the DAC.
  const int win = 384;
  double power = 0.0;
  for (int i = 0; i < std::min(win, s.length); ++i) power += x[static_cast<size_t>(i)] * x[static_cast<size_t>(i)];
  std::vector<double> flat(x.size());
  for (int i = 0; i < s.length; ++i) {
    const int a = i + win / 2, b = i - win / 2;
    if (b > 0 && a < s.length) power += x[static_cast<size_t>(a)] * x[static_cast<size_t>(a)] - x[static_cast<size_t>(b - 1)] * x[static_cast<size_t>(b - 1)];
    flat[static_cast<size_t>(i)] = x[static_cast<size_t>(i)] / std::sqrt(std::max(power, 1e-12) / win);
  }
  for (int i = 0; i < s.length; ++i) {
    const double q = std::round(std::tanh(flat[static_cast<size_t>(i)] / s.limit) * 31.5 - 0.5) + 0.5;
    const double pos = static_cast<double>(i) / s.length;
    const double fade = std::min(1.0, (s.length - i) / 600.0);
    out[static_cast<size_t>(i)] = static_cast<float>(q / 31.5 * std::pow(10.0, envelopeDb(s, pos) / 20.0) * fade * s.level);
  }
  return out;
}

inline double closedDecaySec(double knob) noexcept {
  return lerpTable(kClosedDecaySec, knob * 5.0);
}
inline double openDecaySec(double knob) noexcept {
  return lerpTable(kOpenDecaySec, knob * 5.0);
}
inline double crashClockHz(double knob) noexcept {
  return kCrashClockHz * std::exp2(lerpTable(kCrashTune, knob * 5.0) / 12.0);
}
inline double rideClockHz(double knob) noexcept {
  return kRideClockHz * std::exp2(lerpTable(kRideTune, knob * 5.0) / 12.0);
}

// Oversampled path behind the DAC, so that steps between clock ticks do not alias.
class OutputStage {
 public:
  int factor() const noexcept { return os_; }
  void configure(double sampleRate) noexcept {
    if (sampleRate == sr_) return;
    sr_ = sampleRate;
    os_ = sampleRate < 60000.0 ? 4 : (sampleRate < 120000.0 ? 2 : 1);
    taps_ = 24 * os_;
    double sum = 0.0;
    for (int i = 0; i < taps_; ++i) {
      const double t = i - (taps_ - 1) * 0.5;
      const double a = 2.0 * kPi * 0.475 / os_ * t;
      const double w = 0.42 - 0.5 * std::cos(2.0 * kPi * (i + 0.5) / taps_) + 0.08 * std::cos(4.0 * kPi * (i + 0.5) / taps_);
      fir_[static_cast<size_t>(i)] = std::sin(a) / a * w;
      sum += fir_[static_cast<size_t>(i)];
    }
    for (int i = 0; i < taps_; ++i) fir_[static_cast<size_t>(i)] /= sum;
    // Two Sallen-Key stages: 5.6k with 1200p/1000p and 2700p/390p.
    design(0, 25900.0, 0.548);
    design(1, 27700.0, 1.316);
    reset();
  }
  void reset() noexcept {
    ring_.fill(0.0);
    z_ = {};
    head_ = 0;
    tail_ = 0;
  }
  bool active() const noexcept { return tail_ > 0; }
  void push(double x) noexcept {
    if (x != 0.0) tail_ = 64 * os_;
    for (int k = 0; k < 2; ++k) {
      auto& z = z_[static_cast<size_t>(k)];
      const auto& c = c_[static_cast<size_t>(k)];
      const double y = c[0] * x + z[0];
      z[0] = 2.0 * c[0] * x - c[1] * y + z[1];
      z[1] = c[0] * x - c[2] * y;
      x = y;
    }
    head_ = (head_ + 1) % taps_;
    ring_[static_cast<size_t>(head_)] = x;
    if (tail_ > 0 && --tail_ == 0) reset();
  }
  double read() const noexcept {
    if (os_ == 1) return ring_[static_cast<size_t>(head_)];
    double y = 0.0;
    int j = head_;
    for (int i = 0; i < taps_; ++i) {
      y += ring_[static_cast<size_t>(j)] * fir_[static_cast<size_t>(i)];
      if (--j < 0) j = taps_ - 1;
    }
    return y;
  }

 private:
  void design(size_t k, double hz, double q) noexcept {
    const double w = std::tan(kPi * std::min(hz / (sr_ * os_), 0.45));
    const double n = 1.0 / (1.0 + w / q + w * w);
    c_[k] = {w * w * n, 2.0 * (w * w - 1.0) * n, (1.0 - w / q + w * w) * n};
  }
  double sr_ = 0.0;
  int os_ = 4;
  int taps_ = 96;
  int head_ = 0;
  int tail_ = 0;
  std::array<double, 96> fir_{};
  std::array<double, 96> ring_{};
  std::array<std::array<double, 2>, 2> z_{};
  std::array<std::array<double, 3>, 2> c_{};
};

}  // namespace VibeVolt::Dsp::Cymbals909
