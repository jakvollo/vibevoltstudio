#pragma once
// EXT MOD: the external input as an audio-rate modulator (AM / RM / FM) of chosen oscillators.
// Header only and allocation free. With nothing routed every tap is null and the engines run unchanged.
#include <cmath>
#include <cstring>
#include <string>

namespace VibeVolt::Dsp {

constexpr int kExtTaps = 6;

// One destination: an oscillator (or the whole output for instruments without free oscillators).
struct ExtTap {
  double x = 0.0;  // current external sample, -1..1
  double am = 0.0, rm = 0.0, fm = 0.0;
  // Thru-zero linear FM: the increment may turn negative, so pitch centre stays put.
  // The depth grows faster near the top: fine control low down, up to 16x the pitch increment at full FM,
  // so that a quiet guitar is still clearly heard. Callers wrap or clamp the phase themselves.
  double rate(double inc) const noexcept { return inc * (1.0 + (4.0 + 12.0 * fm * fm) * fm * x); }
  double gain() const noexcept { return (1.0 - am * 0.5 * (1.0 - x)) * (1.0 - rm * (1.0 - x)); }
};

// Synths that play one note at a time: a held tone is just its root.
inline bool extMono(std::string_view id) noexcept {
  return id == "modelv" || id == "mvs20" || id == "shlol" || id == "carp2600" || id == "v303";
}

inline double extGain(const ExtTap* t) noexcept { return t ? t->gain() : 1.0; }
inline double extRate(const ExtTap* t, double inc) noexcept { return t ? t->rate(inc) : inc; }

struct ExtFeed {
  const float* buf = nullptr;
  ExtTap tap[kExtTaps];
  void tick(int i) noexcept {
    const double x = buf ? static_cast<double>(buf[i]) : 0.0;
    for (auto& t : tap) t.x = x;
  }
  const ExtTap* routed(int slot) const noexcept {
    const ExtTap& t = tap[slot];
    return buf && (t.am > 0.0 || t.rm > 0.0 || t.fm > 0.0) ? &t : nullptr;
  }
};

// What each instrument can be routed to. Shared by the host and the MOD panel.
struct ExtTargets {
  const char* id;
  int count;
  bool fm;  // false: AM / RM on the output only
  const char* names[kExtTaps];
};

inline const ExtTargets& extTargets(const std::string& id) noexcept {
  static constexpr ExtTargets kAll[] = {
      {"modelv", 3, true, {"OSC 1", "OSC 2", "OSC 3"}},
      {"vp8000", 2, true, {"OSC 1", "OSC 2"}},
      {"mvs20", 2, true, {"VCO 1", "VCO 2"}},
      {"profit5", 2, true, {"OSC A", "OSC B"}},
      {"vuno106", 1, true, {"DCO"}},
      {"ovxa", 2, true, {"VCO 1", "VCO 2"}},
      {"shlol", 1, true, {"VCO"}},
      {"xd7", 6, true, {"OP1", "OP2", "OP3", "OP4", "OP5", "OP6"}},
      {"carp2600", 3, true, {"VCO 1", "VCO 2", "VCO 3"}},
      {"xpanda", 2, true, {"VCO 1", "VCO 2"}},
      {"wc259", 2, true, {"MOD OSC", "MAIN OSC"}},
      {"v303", 1, true, {"VCO"}},
  };
  static constexpr ExtTargets kOutput = {"", 1, false, {"OUTPUT"}};
  for (const auto& t : kAll)
    if (id == t.id) return t;
  return kOutput;
}

}  // namespace VibeVolt::Dsp
