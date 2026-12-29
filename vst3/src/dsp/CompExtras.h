#pragma once
// Goal-named compressors and the brickwall limiter of the rack's last slot. One AMOUNT knob sets how
// deep they work and the level is restored on its own, so 0% changes nothing and 100% is extreme.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace VibeVolt::Dsp {

struct CompExtras {
  enum class Kind : uint8_t { None = 0, Smooth, Punch, Pump, Crush, Limit };

  void reset() noexcept { *this = CompExtras{}; }

  // ceilingLin: the THRESH / CEILING knob. amount 0..1. trim: MAKEUP (INPUT on the limiter).
  void prepare(Kind kind, double sampleRate, double ceilingLin, double amount, double trim) noexcept {
    struct Spec { double attackMs, releaseMs, ratio, kneeDb, reachDb; };
    static constexpr Spec kSpecs[] = {
        {10.0, 120.0, 2.0, 6.0, 0.0},
        {18.0, 320.0, 3.0, 14.0, 20.0},  // Smooth: slow and soft
        {28.0, 90.0, 4.5, 4.0, 20.0},    // Punch: lets the hit through
        {1.5, 240.0, 9.0, 4.0, 26.0},    // Pump: grabs fast, breathes back
        {0.4, 70.0, 30.0, 6.0, 42.0},    // Crush
        {0.0, 110.0, 1000.0, 0.0, 24.0}, // Limit
    };
    kind_ = kind;
    const Spec& s = kSpecs[static_cast<size_t>(kind)];
    const auto coeff = [&](double ms) { return ms <= 0.0 ? 1.0 : 1.0 - std::exp(-1.0 / (ms * 0.001 * sampleRate)); };
    attack_ = coeff(s.attackMs);
    release_ = coeff(s.releaseMs);
    guardAttack_ = coeff(1.0);
    guardRelease_ = coeff(160.0);
    holdSamples_ = kind == Kind::Limit ? static_cast<int>(0.012 * sampleRate) : 0;
    ceilingDb_ = 20.0 * std::log10(std::max(ceilingLin, 0.001));
    trimDb_ = 20.0 * std::log10(std::max(trim, 0.01));
    knee_ = s.kneeDb;
    if (kind == Kind::Limit) {
      driveDb_ = amount * s.reachDb + trimDb_;
      return;
    }
    thresholdDb_ = ceilingDb_ - amount * s.reachDb;
    slope_ = (1.0 - 1.0 / s.ratio) * std::min(1.0, amount * 4.0); // fades in, so 0% is the untouched signal
    // Give back what a normal programme level loses.
    makeupDb_ = -reductionDb(-12.0) * (kind == Kind::Crush ? 0.92 : 0.8);
  }

  void process(double& l, double& r) noexcept {
    const double in = 20.0 * std::log10(std::max({std::fabs(l), std::fabs(r), 1e-7}));
    guard_ += (in - guard_) * (in > guard_ ? guardAttack_ : guardRelease_);
    // Hiss and hum between notes are not lifted: below -56 dB the added gain folds back quickly.
    const double quiet = std::max(0.0, -56.0 - guard_) * 2.5;

    if (kind_ == Kind::Limit) {
      const double drive = driveDb_ > 0.0 ? std::max(0.0, driveDb_ - quiet) : driveDb_;
      const double want = std::min(0.0, ceilingDb_ - (in + drive));
      if (want <= gainDb_) {
        gainDb_ = want; // at once: nothing gets past the ceiling
        hold_ = holdSamples_;
      } else if (hold_ > 0) {
        --hold_;
      } else {
        gainDb_ += (want - gainDb_) * release_;
      }
      const double g = std::pow(10.0, (drive + gainDb_) * 0.05);
      l *= g;
      r *= g;
      return;
    }

    const double want = reductionDb(in);
    gainDb_ += (want - gainDb_) * (want < gainDb_ ? attack_ : release_);
    const double lift = std::max(0.0, makeupDb_ - quiet);
    const double g = std::pow(10.0, (gainDb_ + lift) * 0.05);
    l *= g;
    r *= g;
    if (kind_ == Kind::Crush) { // the onset that slips through is rounded off instead of jumping out
      l = std::tanh(l * 1.1) * 0.95;
      r = std::tanh(r * 1.1) * 0.95;
    }
    const double trim = std::pow(10.0, trimDb_ * 0.05);
    l *= trim;
    r *= trim;
  }

 private:
  double reductionDb(double levelDb) const noexcept {
    const double over = levelDb - thresholdDb_;
    if (knee_ > 0.0 && std::fabs(over) < knee_ * 0.5) {
      const double x = over + knee_ * 0.5;
      return -slope_ * x * x / (2.0 * knee_);
    }
    return over > 0.0 ? -slope_ * over : 0.0;
  }

  Kind kind_ = Kind::None;
  double attack_ = 0.0, release_ = 0.0, guardAttack_ = 0.0, guardRelease_ = 0.0;
  double ceilingDb_ = 0.0, thresholdDb_ = 0.0, slope_ = 0.0, knee_ = 0.0;
  double makeupDb_ = 0.0, trimDb_ = 0.0, driveDb_ = 0.0;
  double gainDb_ = 0.0, guard_ = -120.0;
  int hold_ = 0, holdSamples_ = 0;
};

} // namespace VibeVolt::Dsp
