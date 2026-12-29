#pragma once
// Tremolo / auto-pan, auto-wah and rotary speaker for the rack's MOD slot.
// No allocation: the rotary speaker reads the rack's own modulation delay buffers.
#include <algorithm>
#include <cmath>

namespace VibeVolt::Dsp {

struct ModSlotExtras {
  static constexpr double kTau = 6.283185307179586;

  void reset() noexcept { *this = ModSlotExtras{}; }

  // `phase` 0..1. spread 0 = both channels together, 1 = opposite (auto-pan).
  static void tremolo(double phase, double depth, double spread, double l, double r, double& outL, double& outR) noexcept {
    const double gL = 1.0 - depth * (0.5 - 0.5 * std::cos(phase * kTau));
    const double gR = 1.0 - depth * (0.5 - 0.5 * std::cos((phase + spread * 0.5) * kTau));
    outL = l * gL;
    outR = r * gR;
  }

  // Release time of the auto-wah's envelope for a RATE knob position.
  static double wahReleaseSec(double rate) noexcept { return 0.8 * std::pow(0.05, std::clamp(rate, 0.0, 1.0)); }

  // Band-pass swept by the playing level, or by the tempo LFO when `lfo` >= 0.
  void wah(double l, double r, double sampleRate, double rate, double sens, double reso, double lfo,
           double& outL, double& outR) noexcept {
    const double mag = std::max(std::abs(l), std::abs(r));
    const double sec = mag > env_ ? 0.004 : wahReleaseSec(rate);
    env_ += (mag - env_) * (1.0 - std::exp(-1.0 / (sec * sampleRate)));
    const double level = env_ * (1.0 + sens * 7.0);
    const double sweep = lfo >= 0.0 ? lfo * sens : level / (level + 0.7);
    if ((tick_++ & 7) == 0) {
      const double hz = std::min(260.0 * std::pow(10.0, sweep), sampleRate * 0.4);
      wahG_ = std::tan(kTau * 0.5 * hz / sampleRate);
      wahK_ = 1.0 / (1.2 + std::clamp(reso, 0.0, 0.95) * 9.0);
    }
    outL = svf(l, 0);
    outR = svf(r, 1);
  }

  // Rotor speed of the SPEED knob: a slow turn at the bottom, a fast one at the top, about 2.2 Hz half way.
  static constexpr double kRotorMinHz = 0.6, kRotorMaxHz = 8.0;
  static double rotorHz(double knob) noexcept {
    return kRotorMinHz * std::pow(kRotorMaxHz / kRotorMinHz, std::clamp(knob, 0.0, 1.0));
  }

  // One step of the two rotors. The speeds chase the RATE knob: the light horn quickly, the heavy drum slowly.
  void turnRotors(double targetHz, double sampleRate) noexcept {
    const double hz = std::min(targetHz, 12.0);
    if (hornHz_ < 0.0) { hornHz_ = hz; drumHz_ = hz * 0.86; }
    hornHz_ += (hz - hornHz_) * (1.0 - std::exp(-1.0 / (0.45 * sampleRate)));
    drumHz_ += (hz * 0.86 - drumHz_) * (1.0 - std::exp(-1.0 / (1.6 * sampleRate)));
    horn_ += hornHz_ / sampleRate;
    if (horn_ >= 1.0) horn_ -= 1.0;
    drum_ += drumHz_ / sampleRate;
    if (drum_ >= 1.0) drum_ -= 1.0;
  }

  // `read(channel, samples)` returns the delayed input. drive 0..1, depth 0..1.
  template <class Read>
  void rotary(double sampleRate, double depth, double drive, Read&& read, double& outL, double& outR) noexcept {
    const double split = 1.0 - std::exp(-kTau * 800.0 / sampleRate);
    const double gain = 1.0 + drive * 5.0, norm = 1.0 / (1.0 + drive * 2.2);
    double out[2];
    for (int ch = 0; ch < 2; ++ch) {
      // Two microphones 90 degrees apart around the cabinet.
      const double hornPos = std::cos((horn_ + ch * 0.25) * kTau);
      const double drumPos = std::cos((drum_ + ch * 0.25) * kTau);
      const double hornIn = read(ch, (0.0012 - hornPos * 0.00042 * depth) * sampleRate);
      const double drumIn = read(ch, (0.0012 - drumPos * 0.00020 * depth) * sampleRate);
      hornLp_[ch] += (hornIn - hornLp_[ch]) * split;
      drumLp_[ch] += (drumIn - drumLp_[ch]) * split;
      const double horn = (hornIn - hornLp_[ch]) * (1.0 - depth * 0.55 * (0.5 - 0.5 * hornPos));
      const double drum = drumLp_[ch] * (1.0 - depth * 0.30 * (0.5 - 0.5 * drumPos));
      const double sum = horn * 1.15 + drum;
      out[ch] = drive > 0.001 ? std::tanh(sum * gain) * norm : sum;
    }
    outL = out[0];
    outR = out[1];
  }

private:
  double svf(double in, int ch) noexcept {
    const double a1 = 1.0 / (1.0 + wahG_ * (wahG_ + wahK_));
    const double v3 = in - ic2_[ch];
    const double v1 = a1 * ic1_[ch] + wahG_ * a1 * v3;
    const double v2 = ic2_[ch] + wahG_ * v1;
    ic1_[ch] = 2.0 * v1 - ic1_[ch];
    ic2_[ch] = 2.0 * v2 - ic2_[ch];
    if (!std::isfinite(v1) || !std::isfinite(v2)) { ic1_[ch] = ic2_[ch] = 0.0; return 0.0; }
    return v1 * std::sqrt(wahK_) * 1.6; // wide enough to keep its level when the resonance goes up
  }

  double env_ = 0.0, wahG_ = 0.03, wahK_ = 0.5;
  double ic1_[2]{}, ic2_[2]{};
  unsigned tick_ = 0;
  double hornHz_ = -1.0, drumHz_ = -1.0, horn_ = 0.0, drum_ = 0.0;
  double hornLp_[2]{}, drumLp_[2]{};
};

} // namespace VibeVolt::Dsp
