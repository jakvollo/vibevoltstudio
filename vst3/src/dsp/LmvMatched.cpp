#include "LmvMatched.h"

#include "DspCommon.h"
#include "LmvMatchedValues.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace VibeVolt::Dsp {
namespace {

using namespace LmvMatched;

struct Noise {
  uint32_t s;
  double uniform() noexcept {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<double>(s) / 2147483648.0 - 1.0;
  }
  double operator()() noexcept { return uniform() + uniform() + uniform(); }
};

struct Biquad {
  double b0, b1, b2, a1, a2, z1 = 0.0, z2 = 0.0;
  Biquad(bool highpass, double hz, double q, double rate) noexcept {
    const double w = TWO_PI * hz / rate, c = std::cos(w), alpha = std::sin(w) / (2.0 * q), a0 = 1.0 + alpha;
    const double k = highpass ? (1.0 + c) / 2.0 : (1.0 - c) / 2.0;
    b0 = b2 = k / a0;
    b1 = (highpass ? -2.0 : 2.0) * k / a0;
    a1 = -2.0 * c / a0;
    a2 = (1.0 - alpha) / a0;
  }
  double operator()(double x) noexcept {
    const double y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};

// Third-octave band of noise with unit power: fourth-order edges.
std::vector<double> bandNoise(int band, int length, double rate, uint32_t seed) {
  const double lo = band == 0 ? 60.0 : kBandBaseHz * std::exp2(band / 3.0);
  const double hi = kBandBaseHz * std::exp2((band + 1) / 3.0);
  Biquad h1(true, lo, 0.5412, rate), h2(true, lo, 1.3066, rate);
  const bool top = hi > rate * 0.46;
  Biquad l1(false, top ? rate * 0.46 : hi, 0.5412, rate), l2(false, top ? rate * 0.46 : hi, 1.3066, rate);
  Noise white{seed};
  std::vector<double> x(static_cast<size_t>(length));
  double power = 1e-12;
  for (int i = -512; i < length; ++i) {
    double v = h2(h1(white()));
    if (!top) v = l2(l1(v));
    if (i < 0) continue;
    x[static_cast<size_t>(i)] = v;
    power += v * v;
  }
  const double gain = std::sqrt(length / power);
  for (double& v : x) v *= gain;
  return x;
}

double bandEnvelope(const Band& b, double ms) noexcept {
  return (1.0 - std::exp(-ms / b.attackMs)) * ((1.0 - b.slowShare) * std::exp(-std::pow(ms / b.fastMs, b.curve)) +
                                               b.slowShare * std::exp(-ms / b.slowMs));
}

std::vector<float> render(const Source& s, int length, double rate, uint32_t seed) {
  std::vector<double> x(static_cast<size_t>(length), 0.0);
  const double tick = 1000.0 / rate;  // ms
  std::vector<double> glided(x.size()), rise(x.size());
  for (size_t i = 0; i < x.size(); ++i) {
    const double ms = (static_cast<double>(i) + 0.5) * tick, open = 1.0 - std::exp(-ms / s.attackMs);
    glided[i] = (ms + s.glide * s.glideMs * (1.0 - std::exp(-ms / s.glideMs))) * 0.001;
    rise[i] = open * open;
  }
  for (const auto& tone : s.tones) {
    if (tone.level <= 0.0f) continue;
    const double fall = std::exp(-tick / tone.decayMs);
    double level = tone.level * std::exp(-0.5 * tick / tone.decayMs);
    for (size_t i = 0; i < x.size() && level > 1e-6; ++i, level *= fall)
      x[i] += level * rise[i] * std::sin(TWO_PI * (tone.hz * glided[i] + tone.phase));
  }
  for (int b = 0; b < kBands; ++b) {
    const Band& band = s.bands[static_cast<size_t>(b)];
    if (band.level <= 0.0f) continue;
    const auto noise = bandNoise(b, length, rate, seed + 0x9e3779b9u * static_cast<uint32_t>(b + 1));
    const auto envelope = [&](int i) {
      const double ms = (i + 0.5) * tick;
      double env = 0.0;
      for (const auto& hit : s.hits)
        if (hit.level > 0.0f && ms >= hit.ms) env += hit.level * bandEnvelope(band, ms - hit.ms);
      return env;
    };
    // Every sample during the attack, later a straight line between points 16 samples apart.
    const int exact = std::min(length, static_cast<int>(0.05 * rate));
    double from = 0.0, slope = 0.0;
    for (int i = 0; i < length; ++i) {
      double env;
      if (i < exact) env = envelope(i);
      else {
        const int part = (i - exact) & 15;
        if (part == 0) {
          from = envelope(i);
          slope = (envelope(i + 16) - from) / 16.0;
        }
        env = from + slope * part;
      }
      x[static_cast<size_t>(i)] += band.level * env * noise[static_cast<size_t>(i)];
    }
  }
  // Fade at the end, peak normalisation, 8-bit companding.
  double peak = 1e-9;
  for (int i = 0; i < length; ++i) {
    const double left = (s.endMs - (i + 0.5) * tick) / s.fadeMs;
    double& v = x[static_cast<size_t>(i)];
    v *= std::pow(clamp(left, 0.0, 1.0), 1.5);
    peak = std::max(peak, std::abs(v));
  }
  std::vector<float> out(x.size());
  for (size_t i = 0; i < x.size(); ++i) out[i] = static_cast<float>(muLawQuantize8Bit(clamp(x[i] * 0.94 / peak, -1.0, 1.0)));
  return out;
}

const std::array<std::vector<float>, kMemories>& memories() {
  static const auto all = [] {
    std::array<std::vector<float>, kMemories> m;
    for (size_t i = 0; i < m.size(); ++i) m[i] = render(kSources[i], kLength[i], kRate[i], 0x198201u + static_cast<uint32_t>(i));
    return m;
  }();
  return all;
}

}  // namespace

LmvMatchedPlayer::LmvMatchedPlayer() {
  const auto& all = memories();  // rendered here, never on the audio thread
  for (size_t v = 0; v < memory_.size(); ++v) memory_[v] = &all[static_cast<size_t>(kVoiceMemory[v])];
}

void LmvMatchedPlayer::prepare(double sampleRate, double cutoffMult, const std::array<double, kVoices>& pitch) noexcept {
  sampleRate_ = sampleRate;
  cutoffMult_ = cutoffMult;
  outCoeff_ = 1.0 - std::exp(-TWO_PI * std::min(sampleRate * 0.49, kOutputHz) / sampleRate);
  for (size_t v = 0; v < step_.size(); ++v) step_[v] = kClock[v] * pitch[v] / sampleRate;
}

bool LmvMatchedPlayer::next(int voice, double& out) noexcept {
  const size_t u = static_cast<size_t>(voice);
  State& s = state_[u];
  const auto& memory = *memory_[u];
  const FilterValues* filter = kVoiceFilter[u] == 1 ? &kBassFilter : kVoiceFilter[u] == 2 ? &kTomFilter : nullptr;
  const int index = static_cast<int>(s.pos), length = static_cast<int>(memory.size());
  // The counter stops at the end of the memory; a filter still holds some charge then.
  if (index >= length + (filter ? static_cast<int>(kClock[u] * 0.05) : 0)) return false;
  // Companding DAC, held between two clock ticks.
  double x = index < length ? static_cast<double>(memory[static_cast<size_t>(index)]) : 0.0;
  if (filter) {
    // Four poles, no resonance: a 5.6 ms pulse charges the capacitor, then it discharges in 100 ms.
    if ((s.n & 15) == 0 || (s.n < 1024 && (s.n & 1) == 0)) {
      const double t = s.n / sampleRate_;
      const double env = t < kPulseSec ? (1.0 - std::exp(-t / filter->chargeSec)) / (1.0 - std::exp(-kPulseSec / filter->chargeSec))
                                       : std::exp(-(t - kPulseSec) / kDischargeSec);
      const double hz = filter->floorHz * std::exp2(filter->octaves * env + filter->hitOctaves * std::exp(-t / filter->hitSec)) * cutoffMult_;
      s.cut = 1.0 - std::exp(-TWO_PI * std::min(hz, sampleRate_ * 0.43) / sampleRate_);
    }
    s.lp1 += (x - s.lp1) * s.cut;
    s.lp2 += (s.lp1 - s.lp2) * s.cut;
    s.lp3 += (s.lp2 - s.lp3) * s.cut;
    s.lp4 += (s.lp3 - s.lp4) * s.cut;
    x = s.lp4;
  }
  ++s.n;
  s.out += (x - s.out) * outCoeff_;
  s.pos += step_[u];
  out = s.out * kVoiceGain[u];
  return true;
}

}  // namespace VibeVolt::Dsp
