// EXT MOD through the host: no signal means the patch is untouched, a signal changes it and stays bounded.
#include "../src/dsp/NativeDspHost.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
using VibeVolt::Dsp::NativeDspHost;

namespace {
std::vector<float> renderExt(const std::string& id, const std::vector<const char*>& keys, double amount, double input) {
  auto dsp = std::make_unique<NativeDspHost>();
  dsp->handleMessageJson(R"({"type":"setActiveInstrument","id":")" + id + "\"}");
  dsp->handleMessageJson(R"({"type":"setChannelOutput","id":"extin","enabled":false})");
  for (const char* key : keys)
    dsp->handleMessageJson(R"({"type":"setParam","id":")" + id + R"(","key":")" + key + R"(","value":)" + std::to_string(amount) + "}");
  const bool drum = id == "d808" || id == "d909" || id == "leandrum" || id == "vdsv";
  if (drum) dsp->handleMessageJson(R"({"type":"drumPad","id":")" + id + R"(","voice":"bd","velocity":0.9})");
  else dsp->handleMessageJson(R"({"type":"noteOn","id":")" + id + R"(","midi":57,"velocity":0.9})");
  std::vector<float> out;
  float in[256], l[256], r[256];
  float* busL[] = {l};
  float* busR[] = {r};
  double phase = 0.0;
  for (int block = 0; block < 60; ++block) {
    for (float& v : in) {
      v = static_cast<float>(input * std::sin(phase));
      phase += 6.283185307179586 * 331.0 / 48000.0;
    }
    dsp->processMultiBus(busL, busR, 1, 256, 48000.0, {in, in});
    out.insert(out.end(), l, l + 256);
  }
  return out;
}
// Plays nothing from the keyboard: a plucked input (new pluck every half second) or silence, for two seconds.
std::vector<float> toneRender(const std::string& id, const std::string& params, bool signal) {
  auto dsp = std::make_unique<NativeDspHost>();
  dsp->handleMessageJson(R"({"type":"setActiveInstrument","id":")" + id + "\"}");
  dsp->handleMessageJson(R"({"type":"setChannelOutput","id":"extin","enabled":false})");
  dsp->handleMessageJson(R"({"type":"setParams","id":")" + id + R"(","params":)" + params + "}");
  std::vector<float> out;
  float in[256], l[256], r[256];
  float* busL[] = {l};
  float* busR[] = {r};
  double t = 0.0;
  for (int block = 0; block < 375; ++block) {
    for (float& v : in) {
      v = signal ? static_cast<float>(0.3 * std::exp(-std::fmod(t, 0.5) * 6.0) * std::sin(6.283185307179586 * 196.0 * t)) : 0.0f;
      t += 1.0 / 48000.0;
    }
    dsp->processMultiBus(busL, busR, 1, 256, 48000.0, {in, in});
    out.insert(out.end(), l, l + 256);
  }
  return out;
}
double toneLevel(const std::string& id, const std::string& params, bool signal) {
  double level = 0.0;
  for (float v : toneRender(id, params, signal)) level += std::abs(v);
  return level;
}
}  // namespace

int testExtMod() {
  // Held tone: the synth plays itself; a ring modulator pedal is loud with input and silent without.
  const std::pair<const char*, const char*> pedals[] = {
      {"carp2600", R"({"extTone":1,"extToneNote":43,"vco1Level":0.7,"vco2Level":0.55,"vco3Level":0.5,"adsrSustain":1,"cutoff":0.64,"extRm":1,"extRmOsc":7,"extModGain":1.3,"extModKeep":true})"},
      {"wc259", R"({"extTone":1,"extToneNote":36,"lpgOffset":0.55,"subLevel":0,"extRm":1,"extRmOsc":3,"extFm":0.2,"extFmOsc":2,"extModGain":1.3,"extModKeep":true})"}};
  for (const auto& [id, params] : pedals) {
    const double played = toneLevel(id, params, true), quiet = toneLevel(id, params, false);
    std::printf("pedal %-9s played %.1f quiet %.1f\n", id, played, quiet);
    if (played < 20.0) { std::printf("%s: pedal makes no sound\n", id); return 6; }
    if (quiet > played * 0.02) { std::printf("%s: tone leaks in silence\n", id); return 7; }
  }
  for (const char* id : {"modelv", "vp8000", "mvs20", "profit5", "vuno106", "ovxa", "shlol", "xd7", "carp2600",
                         "xpanda", "strina", "wc259", "v303"}) {
    const double held = toneLevel(id, R"({"extTone":1})", false), off = toneLevel(id, R"({"extTone":0})", false);
    const double plucked = toneLevel(id, R"({"extTone":2})", true), silent = toneLevel(id, R"({"extTone":2})", false);
    std::printf("tone  %-9s held %.1f off %.1f plucked %.1f silent %.1f\n", id, held, off, plucked, silent);
    if (held + plucked <= 1.0 || plucked <= 1.0) { std::printf("%s: tone does not play\n", id); return 9; }
    if (off > 0.01 || silent > 0.01) { std::printf("%s: tone plays when it should not\n", id); return 10; }
  }
  // CARP 26: FM must reach each oscillator on its own.
  for (int osc = 0; osc < 3; ++osc) {
    const std::string only = R"({"extTone":1,"adsrSustain":1,"vco1Level":)" + std::to_string(osc == 0) + R"(,"vco2Level":)" +
                             std::to_string(osc == 1) + R"(,"vco3Level":)" + std::to_string(osc == 2) + R"(,"extFmOsc":)" +
                             std::to_string(1 << osc) + R"(,"extFm":)";
    const auto clean = toneRender("carp2600", only + "0}", true), bent = toneRender("carp2600", only + "1}", true);
    double level = 0.0, diff = 0.0;
    for (size_t i = 0; i < clean.size(); ++i) {
      level += std::abs(clean[i]);
      diff += std::abs(bent[i] - clean[i]);
    }
    std::printf("carp2600 VCO%d FM changes %.0f%%\n", osc + 1, 100.0 * diff / std::max(level, 1e-9));
    if (level <= 1.0 || diff < level * 0.3) { std::printf("carp2600: FM does not reach VCO%d\n", osc + 1); return 11; }
  }
  for (const char* id : {"modelv", "vp8000", "mvs20", "profit5", "vuno106", "ovxa", "shlol", "xd7", "carp2600",
                         "xpanda", "strina", "wc259", "v303", "d808", "d909", "leandrum", "vdsv"}) {
    const std::vector<const char*> all = {"extAm", "extRm", "extFm"};
    const auto plain = renderExt(id, {}, 0.0, 0.0);
    const auto idle = renderExt(id, all, 0.7, 0.0);
    const auto driven = renderExt(id, all, 0.7, 0.8);
    double level = 0.0, idleDiff = 0.0, drivenDiff = 0.0, peak = 0.0;
    for (size_t i = 0; i < plain.size(); ++i) {
      if (!std::isfinite(driven[i])) { std::printf("%s: not finite\n", id); return 1; }
      level += std::abs(plain[i]);
      idleDiff += std::abs(idle[i] - plain[i]);
      drivenDiff += std::abs(driven[i] - plain[i]);
      peak = std::max(peak, static_cast<double>(std::abs(driven[i])));
    }
    std::printf("%-9s level %.1f idle %.3f driven %.2f peak %.2f\n", id, level, idleDiff, drivenDiff, peak);
    if (level <= 0.0) { std::printf("%s: silent reference\n", id); return 2; }
    if (idleDiff > level * 0.02) { std::printf("%s: changed without input\n", id); return 3; }
    if (drivenDiff < level * 0.05) { std::printf("%s: input has no effect\n", id); return 4; }
    if (peak > 8.0) { std::printf("%s: runaway\n", id); return 5; }

    // Each type on its own, fed with a weak signal like a guitar straight into an interface.
    for (const char* key : all) {
      const bool output = std::string(id) == "strina" || id[0] == 'd' || std::string(id) == "leandrum" || std::string(id) == "vdsv";
      if (std::string(key) == "extFm" && output) continue;
      const auto one = renderExt(id, {key}, 1.0, 0.1);
      double diff = 0.0;
      for (size_t i = 0; i < plain.size(); ++i) diff += std::abs(one[i] - plain[i]);
      std::printf("          %s alone, weak input: %.0f%%\n", key, 100.0 * diff / level);
      if (diff < level * 0.05) { std::printf("%s: %s does nothing\n", id, key); return 8; }
    }
  }
  return 0;
}
