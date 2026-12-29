#pragma once
// Per instrument EXT MOD settings and input conditioning (DC block, tone, drive, signal presence).
#include <algorithm>
#include <cmath>
#include <string>
#include "DspCommon.h"

namespace VibeVolt::Dsp {

// Holds the synth's own notes as a carrier, so the current patch sounds without a keyboard.
// Mode 1 keeps them down; mode 2 presses them again on every pluck of the input and releases in silence.
struct ExtTonePlayer {
  int held[3] = {};
  int count = 0;
  double fast = 0.0, slow = 0.0, sinceOnset = 1.0, quiet = 0.0;

  void forget() noexcept { count = 0; fast = slow = quiet = 0.0; }

  template <class Press, class Release>
  void update(int mode, const int (&notes)[3], int wanted, const float* src, int n, double sr, Press press, Release release) {
    const double dt = n / sr;
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = std::max(peak, std::abs(src[i]));
    fast = std::max(static_cast<double>(peak), fast * std::exp(-dt / 0.03));
    const bool onset = fast > 0.012 && fast > slow * 1.6 && sinceOnset > 0.09;
    slow += (fast - slow) * (1.0 - std::exp(-dt / 0.12));
    sinceOnset = onset ? 0.0 : std::min(1.0, sinceOnset + dt);
    quiet = fast < 0.006 ? quiet + dt : 0.0;

    bool same = count == wanted;
    for (int i = 0; same && i < count; ++i) same = held[i] == notes[i];
    auto up = [&] {
      for (int i = 0; i < count; ++i) release(held[i]);
      count = 0;
    };
    auto down = [&] {
      up();
      for (int i = 0; i < wanted; ++i) press(held[count++] = notes[i]);
    };
    if (mode == 1) {
      if (!same) down();
    } else if (mode == 2) {
      if (onset) down();
      else if (count && quiet > 0.25) up();
      else if (count && !same) down();
    } else if (count) {
      up();
    }
  }
};

struct ExtModChannel {
  double am = 0.0, rm = 0.0, fm = 0.0;
  int amOsc = 63, rmOsc = 63, fmOsc = 63;  // bit per destination
  double gain = 1.0, tone = 1.0;
  bool post = false;  // take the signal after the EXT IN effects rack
  bool keep = false;  // keep modulating while the input is quiet (drone patches used as a pedal)
  int toneMode = 0;   // 0 off, 1 hold, 2 retriggered by the input
  int toneNote = 48;  // C3
  int toneChord = 0;  // single, octave, fifth, minor, major
  ExtTonePlayer player;
  ExtFeed feed;

  // Fills the notes of the chosen chord and returns how many there are. Mono synths get the root only.
  int toneNotes(int (&out)[3], bool mono) const noexcept {
    static constexpr int kSteps[5][3] = {{0, -1, -1}, {0, 12, -1}, {0, 7, -1}, {0, 3, 7}, {0, 4, 7}};
    int count = 0;
    for (int step : kSteps[mono ? 0 : toneChord])
      if (step >= 0) out[count++] = toneNote + step;
    return count;
  }

  // True when the key belongs to EXT MOD (and was taken).
  bool set(const std::string& key, const ParamVal& v) noexcept {
    if (key.compare(0, 3, "ext") != 0) return false;
    auto unit = [&] { return clamp(v.asNumber(0.0), 0.0, 1.0); };
    auto mask = [&] { return static_cast<int>(clamp(v.asNumber(63.0), 0.0, 63.0)); };
    if (key == "extAm") am = unit();
    else if (key == "extRm") rm = unit();
    else if (key == "extFm") fm = unit();
    else if (key == "extAmOsc") amOsc = mask();
    else if (key == "extRmOsc") rmOsc = mask();
    else if (key == "extFmOsc") fmOsc = mask();
    else if (key == "extModGain") gain = clamp(v.asNumber(1.0), 0.0, 8.0);
    else if (key == "extModTone") tone = unit();
    else if (key == "extModPost") post = v.asBool();
    else if (key == "extModKeep") keep = v.asBool();
    else if (key == "extTone") toneMode = static_cast<int>(clamp(v.asNumber(0.0), 0.0, 2.0));
    else if (key == "extToneNote") toneNote = static_cast<int>(clamp(v.asNumber(48.0), 24.0, 96.0));
    else if (key == "extToneChord") toneChord = static_cast<int>(clamp(v.asNumber(0.0), 0.0, 4.0));
    else return false;
    return true;
  }

  bool wanted() const noexcept { return am + rm + fm + curAm_ + curRm_ + curFm_ > 0.0; }

  // Fills buf and the taps for this block. Without an input signal everything glides back to zero,
  // so a patch that uses EXT MOD still sounds normal before anything is connected.
  bool prepare(const float* src, float* buf, int n, double sr, const ExtTargets& t) noexcept {
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = std::max(peak, std::abs(src[i]));
    if (peak > 0.002f) hold_ = 2.0 * sr;
    else hold_ = std::max(0.0, hold_ - n);
    const double present = keep || hold_ > 0.0 ? 1.0 : 0.0;
    // A held pedal tone starts already modulated: gliding in would let the bare tone through for a moment.
    const bool fromRest = keep && toneMode && curAm_ + curRm_ + curFm_ == 0.0;
    const double k = fromRest ? 1.0 : 1.0 - std::exp(-n / (0.02 * sr));
    auto glide = [&](double& cur, double target) {
      cur += (target * present - cur) * k;
      if (target * present == 0.0 && cur < 1.0e-4) cur = 0.0;
    };
    glide(curAm_, am);
    glide(curRm_, rm);
    glide(curFm_, t.fm ? fm : 0.0);
    if (curAm_ + curRm_ + curFm_ <= 0.0) return false;

    const double dcR = 1.0 - 2.0 * PI * 18.0 / sr;
    const double lpA = 1.0 - std::exp(-2.0 * PI * std::min(500.0 * std::pow(32.0, tone), 0.45 * sr) / sr);
    const double refDecay = std::exp(-1.0 / (1.5 * sr));
    for (int i = 0; i < n; ++i) {
      const double x = std::isfinite(src[i]) ? static_cast<double>(src[i]) : 0.0;
      dcY_ = x - dcX_ + dcR * dcY_;
      dcX_ = x;
      lp_ += (dcY_ - lp_) * lpA;
      // Level matching: scale against the recent peak, so a quiet guitar modulates as deeply as a loud loop
      // while the shape of each pluck stays. Below -40 dB it fades out again instead of boosting noise.
      ref_ = std::max(ref_ * refDecay, std::abs(lp_));
      const double quiet = std::min(1.0, ref_ / 0.01);
      const double level = 0.8 / std::max(ref_, 0.02) * quiet * quiet;
      // Soft clip: unity slope around zero, reaches exactly +-1 at +-1.5.
      const double z = clamp(lp_ * level * gain, -1.5, 1.5);
      buf[i] = static_cast<float>(z - z * z * z * (4.0 / 27.0));
    }
    feed.buf = buf;
    for (int i = 0; i < kExtTaps; ++i) {
      const bool there = i < t.count;
      // Output-only instruments have a single destination that is always on.
      feed.tap[i].am = there && (!t.fm || (amOsc >> i & 1)) ? curAm_ : 0.0;
      feed.tap[i].rm = there && (!t.fm || (rmOsc >> i & 1)) ? curRm_ : 0.0;
      feed.tap[i].fm = there && t.fm && (fmOsc >> i & 1) ? curFm_ : 0.0;
    }
    return true;
  }

private:
  double curAm_ = 0.0, curRm_ = 0.0, curFm_ = 0.0;
  double dcX_ = 0.0, dcY_ = 0.0, lp_ = 0.0, hold_ = 0.0, ref_ = 0.0;
};

}  // namespace VibeVolt::Dsp
