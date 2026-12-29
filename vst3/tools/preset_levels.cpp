// Renders .vgpreset files offline and measures loudness plus what the mod wheel and macros do.
// Usage: vibevolt-preset-levels <folder> [shard/shards [cpu]] -> CSV on stdout
//        vibevolt-preset-levels <folder> <shard/shards> hold -> peak of a long held chord (drums: their pattern) and what is left 3 s and 10 s after release
//        vibevolt-preset-levels <folder> <shard/shards> tune -> how far the pitch wanders within a note, and how large one semitone on the keys really is (cents)
//        vibevolt-preset-levels <folder> <shard/shards> rhythm -> how much a bar repeats one of the four before it, and hits per bar
//        vibevolt-preset-levels <folder> <shard/shards> evolve -> level, brightness and hits of a held chord every 2 s, mod wheel at 0, middle and 1
//        vibevolt-preset-levels <folder> <shard/shards> digest [name prefix] -> 64-bit FNV-1a of the raw float output of 8 s with the pattern running (drums), to prove a sound did not change
// lufs = loudest 100 ms, K-weighted (short, so plucks compare fairly with pads). wheel / m1 / m2 = "loudness change dB : spectrum change dB" from 0 to 1.
#include "../src/dsp/NativeDspHost.h"
#include "../src/ui/StudioBridge.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>

namespace {
constexpr double kSr = 48000.0;
struct Link : VibeVolt::Ui::IHostBridge {
  VibeVolt::Dsp::NativeDspHost& host;
  explicit Link(VibeVolt::Dsp::NativeDspHost& h) : host(h) {}
  void sendDspMessage(const std::string& m) override { host.handleMessageJson(m); }
  void sendParamEdit(uint32_t, double) override {}
  void syncStateToHost(const std::string&) override {}
  void requestWindowResize(int, int) override {}
};

struct Biquad {
  double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
  double run(double x) {
    const double y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};

struct Result {
  bool loaded = false;
  double peakDb = -240, lufs = -240;
  std::array<double, 9> bands{}; // dB per octave band from 62 Hz
};

// modWheel < 0 and macro == 0 leave the preset as stored.
Result render(const std::string& inst, const std::string& text, double wheel, int macro, double macroValue) {
  auto host = std::make_unique<VibeVolt::Dsp::NativeDspHost>();
  Link link(*host);
  auto model = std::make_unique<VibeVolt::Ui::StudioModel>(&link);
  model->setActiveInstrument(inst);
  Result out;
  out.loaded = model->loadPresetFromJson(inst, text);
  if (wheel >= 0) model->setModWheel(wheel);
  if (macro > 0) { // the preset's Nth macro may land in any global slot
    int nth = 0;
    for (const auto& m : model->macros())
      if (m.owner == inst && ++nth == macro) { model->setMacroValue(m.id, macroValue); break; }
  }
  const bool drums = inst == "d808" || inst == "d909" || inst == "leandrum" || inst == "vdsv";
  if (!drums) model->noteOn(48, 0.9, inst);
  Biquad k1[2], k2[2];
  for (int c = 0; c < 2; ++c) {
    k1[c] = {1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585};
    k2[c] = {1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621};
  }
  std::array<Biquad, 9> band{}, band2{};
  for (int b = 0; b < 9; ++b) {
    const double w = 6.283185307179586 * std::min(62.5 * std::pow(2.0, b), 16000.0) / kSr, alpha = std::sin(w) / 2.8, a0 = 1 + alpha;
    band[b] = {alpha / a0, 0, -alpha / a0, -2 * std::cos(w) / a0, (1 - alpha) / a0};
    band2[b] = band[b];
  }
  std::array<double, 9> bandPower{};
  std::vector<float> l(512), r(512);
  float* left[] = {l.data()};
  float* right[] = {r.data()};
  std::vector<double> blocks;
  double peak = 0.0;
  for (int block = 0; block < 190; ++block) { // about 2 s
    if (drums && block % 24 == 0) {
      const int hit[] = {36, 42, 38, 46};
      model->noteOn(hit[(block / 24) % 4], 0.9, inst);
    }
    if (!drums && block == 140) model->noteOff(48, inst);
    std::fill(l.begin(), l.end(), 0.f);
    std::fill(r.begin(), r.end(), 0.f);
    host->processMultiBus(left, right, 1, 512, kSr);
    double k = 0;
    for (int i = 0; i < 512; ++i) {
      peak = std::max({peak, std::abs(double(l[i])), std::abs(double(r[i]))});
      const double kl = k2[0].run(k1[0].run(l[i])), kr = k2[1].run(k1[1].run(r[i]));
      k += kl * kl + kr * kr;
      const double mono = 0.5 * (l[i] + r[i]);
      for (int b = 0; b < 9; ++b) {
        const double y = band2[b].run(band[b].run(mono)); // twice: steep enough that loud lows do not hide the highs
        bandPower[b] += y * y;
      }
    }
    blocks.push_back(k / 512.0);
  }
  double loudest = 0;
  for (size_t i = 0; i + 10 <= blocks.size(); ++i) {
    double s = 0;
    for (size_t j = i; j < i + 10; ++j) s += blocks[j];
    loudest = std::max(loudest, s / 10.0);
  }
  out.peakDb = 20 * std::log10(peak + 1e-12);
  out.lufs = -0.691 + 10 * std::log10(loudest + 1e-12);
  for (int b = 0; b < 9; ++b) out.bands[b] = 10 * std::log10(bandPower[b] / (190.0 * 512.0) + 1e-9);
  return out;
}

std::string change(const Result& a, const Result& b) {
  double s = 0;
  for (int i = 0; i < 9; ++i) s += std::abs(a.bands[i] - b.bands[i]);
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.1f:%.1f", b.lufs - a.lufs, s / 9.0);
  return buf;
}
} // namespace

// Share of real time one core spends on 8 held notes (drums: all pads twice a second), window closed.
double cpuLoad(const std::string& inst, const std::string& text) {
  auto host = std::make_unique<VibeVolt::Dsp::NativeDspHost>();
  Link link(*host);
  auto model = std::make_unique<VibeVolt::Ui::StudioModel>(&link);
  model->setActiveInstrument(inst);
  model->loadPresetFromJson(inst, text);
  for (int n : {36, 38, 42, 46, 48, 51, 55, 60}) model->noteOn(n, 0.9, inst);
  std::vector<float> l(256), r(256);
  float* left[] = {l.data()};
  float* right[] = {r.data()};
  const auto t0 = std::chrono::steady_clock::now();
  for (int b = 0; b < 188; ++b) host->processMultiBus(left, right, 1, 256, kSr);
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / (188 * 256 / kSr) * 100.0;
}

// Fingerprint of 8 s of output: equal sums mean the preset still sounds bit for bit the same.
void digestTest(const std::string& inst, const std::string& text, const std::string& file) {
  auto host = std::make_unique<VibeVolt::Dsp::NativeDspHost>();
  Link link(*host);
  auto model = std::make_unique<VibeVolt::Ui::StudioModel>(&link);
  model->setActiveInstrument(inst);
  const bool loaded = model->loadPresetFromJson(inst, text);
  if (inst == "d808" || inst == "d909" || inst == "leandrum" || inst == "vdsv")
    model->setInstrumentParam(inst, "seqPlaying", VibeVolt::Dsp::ParamVal::fromBool(true));
  else
    model->noteOn(48, 0.9, inst);
  std::vector<float> l(256), r(256);
  float* left[] = {l.data()};
  float* right[] = {r.data()};
  unsigned long long sum = 1469598103934665603ULL;
  double peak = 0;
  for (int b = 0; b < static_cast<int>(8 * kSr / 256); ++b) {
    std::fill(l.begin(), l.end(), 0.f);
    std::fill(r.begin(), r.end(), 0.f);
    host->processMultiBus(left, right, 1, 256, kSr);
    for (const auto* channel : {&l, &r}) {
      const auto* bytes = reinterpret_cast<const unsigned char*>(channel->data());
      for (size_t i = 0; i < channel->size() * sizeof(float); ++i) sum = (sum ^ bytes[i]) * 1099511628211ULL;
      for (float v : *channel) peak = std::max(peak, std::abs(double(v)));
    }
  }
  std::printf("%s,%d,%016llx,peak %.1f\n", file.c_str(), loaded, sum, 20 * std::log10(peak + 1e-9));
}

// Holds a C minor add 9 chord (one low note for basses and leads) for 13 s, then lets it ring out. Prints peak and what is left at the end.
void holdTest(const std::string& inst, const std::string& text, const std::string& category, const std::string& file) {
  auto host = std::make_unique<VibeVolt::Dsp::NativeDspHost>();
  Link link(*host);
  auto model = std::make_unique<VibeVolt::Ui::StudioModel>(&link);
  model->setActiveInstrument(inst);
  model->loadPresetFromJson(inst, text);
  std::vector<int> notes{48, 55, 62, 63};
  if (category == "Bass") notes = {36};
  if (category == "Lead") notes = {48};
  if (category == "Drum Kits") { notes.clear(); model->setInstrumentParam(inst, "seqPlaying", VibeVolt::Dsp::ParamVal::fromBool(true)); }
  for (int n : notes) model->noteOn(n, 0.85, inst);
  std::vector<float> l(256), r(256);
  float* left[] = {l.data()};
  float* right[] = {r.data()};
  double peak = 0, soon = 0, tail = 0;
  const int blocks = static_cast<int>(23 * kSr / 256), off = static_cast<int>(13 * kSr / 256);
  for (int b = 0; b < blocks; ++b) {
    if (b == off) {
      for (int n : notes) model->noteOff(n, inst);
      if (notes.empty()) model->setInstrumentParam(inst, "seqPlaying", VibeVolt::Dsp::ParamVal::fromBool(false));
    }
    std::fill(l.begin(), l.end(), 0.f);
    std::fill(r.begin(), r.end(), 0.f);
    host->processMultiBus(left, right, 1, 256, kSr);
    for (int i = 0; i < 256; ++i)
      for (float v : {l[i], r[i]}) {
        peak = std::max(peak, std::abs(double(v)));
        if (b > off + 560 && b < off + 600) soon = std::max(soon, std::abs(double(v)));
        if (b > blocks - 40) tail = std::max(tail, std::abs(double(v)));
      }
  }
  std::printf("%s,peak %.1f,3s %.1f,10s %.1f\n", file.c_str(), 20 * std::log10(peak + 1e-9), 20 * std::log10(soon + 1e-9), 20 * std::log10(tail + 1e-9));
}

// Spectrum on a 5-cent grid, 110 Hz .. 7 kHz, from 0.17 s of a held note.
std::vector<double> logSpectrum(const std::vector<float>& x, size_t from) {
  constexpr int kSize = 8192;
  std::vector<double> out(1440);
  for (size_t k = 0; k < out.size(); ++k) {
    const double w = 6.283185307179586 * 110.0 * std::pow(2.0, k / 240.0) / kSr, c = 2 * std::cos(w);
    double a = 0, b = 0;
    for (int i = 0; i < kSize; ++i) {
      const double v = x[from + i] * (0.5 - 0.5 * std::cos(6.283185307179586 * i / kSize)) + c * a - b;
      b = a;
      a = v;
    }
    out[k] = std::sqrt(std::sqrt(std::max(0.0, a * a + b * b - c * a * b)));
  }
  return out;
}

// Shift in cents that lays spectrum b best over a, and how alike they then are (0..1).
std::pair<int, double> bestShift(const std::vector<double>& a, const std::vector<double>& b) {
  std::pair<int, double> best{0, -1};
  for (int s = -60; s <= 60; ++s) {
    double ab = 0, aa = 1e-12, bb = 1e-12;
    for (int k = 60; k < static_cast<int>(a.size()) - 60; ++k) { ab += a[k] * b[k + s]; aa += a[k] * a[k]; bb += b[k + s] * b[k + s]; }
    const double like = ab / std::sqrt(aa * bb);
    if (like > best.second) best = {s * 5, like};
  }
  return best;
}

void tuneTest(const std::string& inst, const std::string& text, const std::string& label) {
  auto note = [&](int midi) {
    auto host = std::make_unique<VibeVolt::Dsp::NativeDspHost>();
    Link link(*host);
    auto model = std::make_unique<VibeVolt::Ui::StudioModel>(&link);
    model->setActiveInstrument(inst);
    auto doc = nlohmann::json::parse(text);
    doc["channelFx"] = {{"reverbEnabled", false}, {"delayEnabled", false}, {"chorusEnabled", false}};
    model->loadPresetFromJson(inst, doc.dump());
    model->noteOn(midi, 0.85, inst);
    std::vector<float> out, l(256), r(256);
    float* left[] = {l.data()};
    float* right[] = {r.data()};
    for (int b = 0; b < 380; ++b) {
      std::fill(l.begin(), l.end(), 0.f);
      std::fill(r.begin(), r.end(), 0.f);
      host->processMultiBus(left, right, 1, 256, kSr);
      for (int i = 0; i < 256; ++i) out.push_back(0.5f * (l[i] + r[i]));
    }
    return out;
  };
  const auto low = note(55), high = note(56);
  const auto first = logSpectrum(low, 9600);
  int wander = 0;
  double alike = 1;
  for (size_t at : {19200, 33600, 52800, 76800}) {
    const auto s = bestShift(first, logSpectrum(low, at));
    if (s.second > 0.5) wander = std::max(wander, std::abs(s.first)); // below that the note has already died away
    alike = std::min(alike, s.second);
  }
  const auto step = bestShift(first, logSpectrum(high, 9600));
  std::printf("%s|wander %d|semitone %d|alike %.2f|steady %.2f\n", label.c_str(), wander, step.first, step.second, alike);
}

// How much a bar repeats one of the four before it (1 = the same rhythm over and over) and how many hits a bar has, for macro 1 at 0, middle and 1.
void rhythmTest(const std::string& inst, const std::string& text, const std::string& name) {
  std::printf("%s", name.c_str());
  for (double macro : {0.0, 0.5, 1.0}) {
    auto host = std::make_unique<VibeVolt::Dsp::NativeDspHost>();
    Link link(*host);
    auto model = std::make_unique<VibeVolt::Ui::StudioModel>(&link);
    model->setActiveInstrument(inst);
    auto doc = nlohmann::json::parse(text);
    doc["channelFx"] = {{"reverbEnabled", false}, {"delayEnabled", false}};
    model->loadPresetFromJson(inst, doc.dump());
    for (const auto& m : model->macros())
      if (m.owner == inst) { model->setMacroValue(m.id, macro); break; }
    model->noteOn(43, 0.85, inst);
    constexpr int kStep = 3000, kBars = 12; // 1/32 note at 120 BPM
    std::vector<float> l(250), r(250);
    float* left[] = {l.data()};
    float* right[] = {r.data()};
    std::vector<double> level;
    for (int s = 0; s < 32 * kBars; ++s) {
      double e = 0, last = 0; // brightness counts too: a filter rhythm hardly moves the level
      for (int b = 0; b < kStep / 250; ++b) {
        std::fill(l.begin(), l.end(), 0.f);
        std::fill(r.begin(), r.end(), 0.f);
        host->processMultiBus(left, right, 1, 250, kSr);
        for (float v : l) { e += (v - last) * (v - last); last = v; }
      }
      level.push_back(10 * std::log10(e / kStep + 1e-10));
    }
    double alike = 0, hits = 0;
    for (int bar = 5; bar < kBars; ++bar) {
      double best = -1;
      for (int back = 1; back <= 4; ++back) { // a pattern of up to four bars counts as the same rhythm
        double ma = 0, mb = 0, ab = 0, aa = 1e-9, bb = 1e-9;
        for (int s = 0; s < 32; ++s) { ma += level[(bar - back) * 32 + s] / 32; mb += level[bar * 32 + s] / 32; }
        for (int s = 0; s < 32; ++s) {
          const double x = level[(bar - back) * 32 + s] - ma, y = level[bar * 32 + s] - mb;
          ab += x * y; aa += x * x; bb += y * y;
        }
        best = std::max(best, ab / std::sqrt(aa * bb));
      }
      alike += best;
      for (int s = 0; s < 32; ++s) if (level[bar * 32 + s] - level[bar * 32 + s - 1] > 2.0) ++hits;
    }
    std::printf("|m%.1f alike %.2f hits %.1f", macro, alike / (kBars - 5), hits / (kBars - 5));
  }
  std::printf("\n");
}

// What a held chord does over 24 s: level, brightness (dB of the slope against the level) and hits, every 2 s.
void evolveTest(const std::string& inst, const std::string& text, const std::string& name, double wheel) {
  auto host = std::make_unique<VibeVolt::Dsp::NativeDspHost>();
  Link link(*host);
  auto model = std::make_unique<VibeVolt::Ui::StudioModel>(&link);
  model->setActiveInstrument(inst);
  auto doc = nlohmann::json::parse(text);
  doc["channelFx"] = {{"reverbEnabled", false}, {"delayEnabled", false}};
  model->loadPresetFromJson(inst, doc.dump());
  if (wheel > 0) model->setModWheel(wheel);
  for (int n : {48, 55, 60}) model->noteOn(n, 0.85, inst);
  std::vector<float> l(250), r(250);
  float* left[] = {l.data()};
  float* right[] = {r.data()};
  std::printf("%s (wheel %.1f)", name.c_str(), wheel);
  double before = 0;
  for (int part = 0; part < 12; ++part) {
    double level = 0, slope = 0, last = 0;
    int hits = 0;
    for (int s = 0; s < 32; ++s) {
      double step = 1e-10;
      for (int b = 0; b < 12; ++b) {
        std::fill(l.begin(), l.end(), 0.f);
        std::fill(r.begin(), r.end(), 0.f);
        host->processMultiBus(left, right, 1, 250, kSr);
        for (float v : l) { level += v * v; step += (v - last) * (v - last); last = v; }
      }
      slope += step;
      const double now = 10 * std::log10(step / 3000);
      if (now - before > 1.5) ++hits;
      before = now;
    }
    std::printf("|%.0f %.0f %d", 10 * std::log10(level / 96000 + 1e-10), 10 * std::log10(slope / (level + 1e-9)), hits);
  }
  std::printf("\n");
}

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  const bool cpu = argc > 3 && std::string(argv[3]) == "cpu";
  size_t shard = 0, shards = 1;
  if (argc > 2) std::sscanf(argv[2], "%zu/%zu", &shard, &shards);
  std::vector<std::filesystem::path> files;
  for (const auto& e : std::filesystem::directory_iterator(argv[1]))
    if (e.path().extension() == ".vgpreset") files.push_back(e.path());
  std::sort(files.begin(), files.end());
  for (size_t f = shard; f < files.size(); f += shards) {
    std::ifstream in(files[f], std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();
    const auto doc = nlohmann::json::parse(text);
    const std::string inst = doc.value("instrument", "");
    if (argc > 3 && std::string(argv[3]) == "digest") {
      if (argc < 5 || files[f].filename().string().rfind(argv[4], 0) == 0) digestTest(inst, text, files[f].filename().string());
      continue;
    }
    if (cpu) {
      std::printf("%s,%s,%.2f\n", inst.c_str(), files[f].filename().string().c_str(), cpuLoad(inst, text));
      continue;
    }
    if (argc > 3 && std::string(argv[3]) == "hold") {
      holdTest(inst, text, doc.value("category", ""), files[f].filename().string());
      continue;
    }
    if (argc > 3 && std::string(argv[3]) == "rhythm") {
      rhythmTest(inst, text, doc.value("name", ""));
      continue;
    }
    if (argc > 3 && std::string(argv[3]) == "evolve") {
      for (double wheel : {0.0, 0.5, 1.0}) evolveTest(inst, text, doc.value("name", ""), wheel);
      continue;
    }
    if (argc > 3 && std::string(argv[3]) == "tune") {
      tuneTest(inst, text, doc.value("name", "") + "|" + doc.value("category", ""));
      continue;
    }
    const Result base = render(inst, text, -1, 0, 0);
    std::string extra;
    const auto routes = doc.value("modRoutes", nlohmann::json::array());
    auto has = [&](const std::string& s) {
      return std::any_of(routes.begin(), routes.end(), [&](const auto& r) { return r.value("source", "") == s; });
    };
    extra += "," + (has("modWheel") ? change(render(inst, text, 0, 0, 0), render(inst, text, 1, 0, 0)) : std::string("-"));
    for (int m = 1; m <= 2; ++m)
      extra += "," + (has("macro" + std::to_string(m)) ? change(render(inst, text, -1, m, 0), render(inst, text, -1, m, 1)) : std::string("-"));
    std::printf("%s,%s,%s,%d,%.1f,%.1f%s\n", inst.c_str(), files[f].filename().string().c_str(), doc.value("category", "").c_str(),
                base.loaded, base.peakDb, base.lufs, extra.c_str());
  }
  return 0;
}
