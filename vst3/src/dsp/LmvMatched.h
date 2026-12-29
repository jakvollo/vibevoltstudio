#pragma once
// LM-V "Hardware Matched": own memories (rendered from LmvMatchedValues.h when the instrument is built) and the
// playback path of the circuit. Drums.cpp only triggers a voice and asks for its next sample.
// The two older revisions do not use anything from here.
#include <array>
#include <vector>

namespace VibeVolt::Dsp {

class LmvMatchedPlayer {
public:
  static constexpr int kVoices = 15;  // bd sd ss ch oh lt mt ht cr rd cb cp cab tam cga

  LmvMatchedPlayer();

  // Once per block. pitch = playback speed of each voice, 1 = middle of the tune knob.
  void prepare(double sampleRate, double cutoffMult, const std::array<double, kVoices>& pitch) noexcept;
  void trigger(int voice) noexcept { state_[static_cast<size_t>(voice)] = State{}; }
  // False once the voice has reached the end of its memory.
  bool next(int voice, double& out) noexcept;

  // Decay of the capacitor shared by the hats, per sample. The knob sets the closed one, the open one is fixed.
  // 10k and the 100k pot, in parallel with the 1M that is always there, against 1 uF: 10 to 99 ms.
  static constexpr double closedHatSeconds(double knob) noexcept {
    const double pot = 10e3 + (knob < 0.0 ? 0.0 : knob > 1.0 ? 1.0 : knob) * 100e3;
    return pot * 1e6 / (pot + 1e6) * 1e-6;
  }
  static constexpr double kOpenHatSeconds = 1.0;

private:
  struct State {
    double pos = 0.0, lp1 = 0.0, lp2 = 0.0, lp3 = 0.0, lp4 = 0.0, out = 0.0, cut = 0.0;
    int n = 0;  // samples since the hit
  };
  std::array<const std::vector<float>*, kVoices> memory_{};
  std::array<State, kVoices> state_{};
  std::array<double, kVoices> step_{};
  double sampleRate_ = 48000.0, cutoffMult_ = 1.0, outCoeff_ = 1.0;
};

}  // namespace VibeVolt::Dsp
