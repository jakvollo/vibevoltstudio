#include <vector>
#include "../src/dsp/SynthsPart3.h"
// Every knob and fader on screen must be a modulation destination, and the DSP must know its range.
#include "../src/dsp/NativeDspHost.h"
#include "../src/ui/UiApp.h"
#include "../src/ui/ValueEntry.h"
#include "../generated/vibevolt_assets.h"
#include <blend2d/blend2d.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
using namespace VibeVolt;
using Dsp::ParamVal;

namespace {
struct Host : Ui::IHostBridge {
  Dsp::NativeDspHost dsp;
  Host() {
    dsp.loadParamMapJson(std::string(reinterpret_cast<const char*>(Assets::PARAM_MAP_JSON_BYTES), Assets::PARAM_MAP_JSON_SIZE));
    dsp.initDefaultPresets();
  }
  std::string clip;
  std::string clipboardText() const override { return clip.substr(0, kClipboardMax); }
  void sendDspMessage(const std::string& m) override { dsp.handleMessageJson(m); }
  int edits = 0, values = 0;
  void sendParamEdit(uint32_t, double) override { ++edits; }
  void sendParamValues(const std::vector<std::pair<uint32_t, double>>& v) override { values += static_cast<int>(v.size()); }
  void syncStateToHost(const std::string&) override {}
  void requestWindowResize(int, int) override {}
  void run(int blocks) {
    float l[256], r[256];
    float* bl[]{l};
    float* br[]{r};
    for (int i = 0; i < blocks; ++i) dsp.processMultiBus(bl, br, 1, 256, 48000.0, {});
  }
};
}  // namespace

int testModDestinations() {
  int failures = 0;
  auto fail = [&](const std::string& what) { std::printf("FAIL %s\n", what.c_str()); ++failures; };

  // 1. What is drawn on every panel, the FX racks and the mixer is offered as a destination.
  auto host = std::make_unique<Host>();
  auto app = std::make_unique<Ui::UiApp>(host.get());
  auto& m = app->model();
  constexpr int W = 1200, H = 718;
  BLImage img(W, H, BL_FORMAT_PRGB32);
  app->setViewportSize(W, H);
  std::set<std::string> seen;
  for (const auto& inst : m.instruments()) {
    m.setActiveInstrument(inst.id);
    for (int view = 0; view < 6; ++view) {
      app->setMacroDrawerOpen(view == 4);
      app->setTab(view == 2 || view == 3 ? Ui::WorkspaceTab::FxRack : view == 5 ? Ui::WorkspaceTab::Mixer : Ui::WorkspaceTab::Synth);
      app->setFxMasterMode(view == 3);
      app->setVdsVExtendedView(view == 1);
      app->setVunoExtendedView(view == 1);
      if (inst.id == "vdsv") m.setInstrumentParam("vdsv", "bdExtOn", ParamVal::fromBool(true));
      if (view == 4) app->showExtModTab();
      app->render(img);
      const auto offered = m.modulatableParamsAllGrouped(inst.id);
      for (const std::string& id : app->numericControls()) {
        if (id.rfind("studio.", 0) == 0 || !seen.insert(id).second) continue;
        if (std::none_of(offered.begin(), offered.end(), [&](const auto* p) { return p->canonicalId == id; }))
          fail("not a destination: " + id + " (" + inst.id + ")");
      }
    }
  }
  std::printf("controls checked: %d\n", static_cast<int>(seen.size()));

  // 2. The DSP resolves the range of every offered destination, pads and extended sections included.
  int targets = 0;
  std::vector<std::string> added;
  for (const auto& inst : m.instruments()) {
    m.setActiveInstrument(inst.id);
    for (const auto* p : m.modulatableParamsAllGrouped(inst.id))
      if (p->scope != "mod" && (p->instrumentId == inst.id || p->vstId == 0) && !p->key.ends_with("voiceAmp")) added.push_back(p->canonicalId);
  }
  std::sort(added.begin(), added.end());
  added.erase(std::unique(added.begin(), added.end()), added.end());
  // One message for all of them; the model's own path would resend the whole list per route.
  std::string bulk;
  for (const auto& id : added) {
    const auto* p = m.findParam(id);
    if (p->vstId != 0 && !host->dsp.knowsTarget(id)) fail("unknown in the parameter map: " + id);
    if (p->vstId == 0) {
      m.addModRoute("lfo1", id);
      if (!host->dsp.knowsTarget(id)) fail("DSP has no range: " + id);
      m.removeModRoute(m.modRoutes().back().id);
    }
    ++targets;
  }
  std::printf("destinations checked: %d\n", targets);

  // 3. LFO -> macro -> knob, LFO -> mod wheel, two macros in a loop, and a macro never driving itself.
  auto fresh = std::make_unique<Host>();
  Ui::StudioModel s;
  s.setHostBridge(fresh.get());
  s.setActiveInstrument("modelv");
  const int a = s.addNextVisibleMacroForInstrument("modelv"), b = s.addNextVisibleMacroForInstrument("modelv");
  const std::string ma = "macro" + std::to_string(a), mb = "macro" + std::to_string(b);
  const size_t before = s.modRoutes().size();
  s.addModRoute(ma, "studio." + ma);
  if (s.modRoutes().size() != before) fail("a macro may drive itself");
  s.addModRoute("lfo1", "studio." + ma);
  if (s.modRoutes().back().target != "mod." + ma + ".value") fail("macro knob target");
  s.addModRoute(ma, "modelv.cutoff");
  s.addModRoute("lfo1", "studio.modWheel");
  auto range = [&](const std::string& source) {
    double lo = 1.0, hi = 0.0;
    for (int i = 0; i < 1500; ++i) {
      fresh->run(1);
      const double v = fresh->dsp.sourceValue(source);
      lo = std::min(lo, v);
      hi = std::max(hi, v);
    }
    return hi - lo;
  };
  if (range(ma) < 0.3) fail("LFO does not move a macro");
  if (range("modWheel") < 0.3) fail("LFO does not move the mod wheel");
  s.addModRoute(ma, "studio." + mb);
  s.addModRoute(mb, "studio." + ma);
  const double loop = range(mb);
  if (!(loop >= 0.0 && loop <= 1.0)) fail("macro loop left 0..1");

  // 4. A preset keeps the LFO -> macro link when its macros land in other slots.
  const std::string doc = s.serializePresetJson("modelv", "chain");
  s.addModRoute("lfo2", "xd7.masterVol");
  s.loadPresetFromJson("modelv", doc);
  bool linked = false;
  for (const auto& r : s.modRoutes())
    for (const auto& q : s.modRoutes())
      linked = linked || (r.target == "mod." + q.source + ".value" && q.target == "modelv.cutoff");
  if (!linked) fail("preset lost the LFO -> macro -> cutoff link");

  // 5. Typed values, read back through the knob's own formatter.
  std::vector<std::string> time, notes, pitch;
  for (int i = 0; i <= 1000; ++i) {
    const double sec = 0.025 + std::pow(i / 1000.0, 2.2) * 3.775;
    char buf[32];
    std::snprintf(buf, sizeof(buf), sec >= 1.0 ? "%.2fs" : "%.0fms", sec >= 1.0 ? sec : sec * 1000.0);
    time.push_back(buf);
    notes.push_back(i < 500 ? "1/4" : "1/8");
    std::snprintf(buf, sizeof(buf), "%+.2f", i / 500.0 - 1.0);
    pitch.push_back(buf);
  }
  auto secondsAt = [](double n) { return 0.025 + std::pow(n, 2.2) * 3.775; };
  auto typed = [&](const std::vector<std::string>& t, const char* text) { return Ui::normFromTypedValue(t, text).value_or(-1.0); };
  for (const auto& [text, sec] : {std::pair{"250 ms", 0.25}, {"0,25s", 0.25}, {"250", 0.25}, {"1.2 s", 1.2}, {"9 s", 3.8}})
    if (std::abs(secondsAt(typed(time, text)) - sec) > sec * 0.02) fail(std::string("typed time ") + text);
  if (std::abs(typed(time, "50%") - 0.5) > 1e-9) fail("typed percent");
  if (typed(notes, "250 ms") >= 0.0) fail("a time was accepted while the knob shows note values");
  if (typed(notes, "1/8") < 0.5) fail("typed note value");
  if (std::abs(typed(pitch, "-0.5") - 0.25) > 0.002) fail("typed bipolar value");

  // 6. A preset change touches no DAW parameter; NEXT / PREV PRESET step once per press.
  s.loadPreset("modelv", 0);
  fresh->edits = fresh->values = 0;
  s.stepPreset("modelv", 1);
  if (fresh->edits != 0) fail("a preset change reports " + std::to_string(fresh->edits) + " touched parameters");
  if (fresh->values == 0) fail("a preset change does not refresh the DAW display");
  const auto* next = s.findParam("studio.qolPresetNext");
  const auto* prevP = s.findParam("studio.qolPresetPrev");
  const int at = s.activePresetIndex("modelv");
  s.applyHostParamNormalized(next->vstId, 1.0);
  const int one = s.activePresetIndex("modelv");
  s.applyHostParamNormalized(next->vstId, 1.0);
  if (one == at || s.activePresetIndex("modelv") != one) fail("NEXT PRESET must step exactly once per press");
  s.applyHostParamNormalized(next->vstId, 0.0);
  s.applyHostParamNormalized(prevP->vstId, 1.0);
  if (s.activePresetIndex("modelv") != at) fail("PREV PRESET does not step back");

  // 7. Strina: a held chord keeps every note, and BASS never brings a muted CELLO back.
  for (const char* variant : {"plain", "ensemble", "phaser", "para", "split"}) {
    const std::string var = variant;
    Dsp::StrinaVSynth syn;
    syn.setParam("ensembleMode", Dsp::ParamVal::fromString(var == "plain" || var == "para" ? "off" : "stereo"));
    syn.setParam("phaserOn", Dsp::ParamVal::fromBool(var == "phaser"));
    syn.setParam("bassSplit", Dsp::ParamVal::fromBool(var == "split"));
    syn.setParam("crescendo", Dsp::ParamVal::fromNumber(var == "para" ? 0.6 : 0.1));
    const int notes[] = {48, 55, 60, 64, 71};
    for (int n : notes) syn.noteOn(n, 0.8);
    std::vector<double> level[5];
    for (int w = 0; w < 30; ++w) {
      std::vector<float> l(48000, 0.0f), r(48000, 0.0f);
      for (int b = 0; b < 48000; b += 480) syn.process(l.data() + b, r.data() + b, 480, 48000.0);
      if (w < 6) continue;
      for (int k = 0; k < 5; ++k) {
        const double f = 440.0 * std::pow(2.0, (notes[k] - 69) / 12.0);
        double re = 0, im = 0;
        for (int i = 0; i < 48000; ++i) {
          const double win = 0.5 - 0.5 * std::cos(6.283185307179586 * i / 48000.0), a = 6.283185307179586 * f * i / 48000.0;
          re += (l[i] + r[i]) * win * std::cos(a);
          im += (l[i] + r[i]) * win * std::sin(a);
        }
        level[k].push_back(10.0 * std::log10(re * re + im * im + 1e-20));
      }
    }
    std::printf("strina %-8s", variant);
    for (int k = 0; k < 5; ++k) {
      const auto [lo, hi] = std::minmax_element(level[k].begin(), level[k].end());
      std::printf("  %d: %4.1f dB swing, end %+4.1f", notes[k], *hi - *lo, level[k].back() - level[k].front());
    }
    std::puts("");
    for (int k = 0; k < 5; ++k) // slow beating between notes is fine, a note that stays quieter is not
      if (*std::max_element(level[k].end() - 8, level[k].end()) < *std::max_element(level[k].begin(), level[k].begin() + 8) - 1.5)
        fail(std::string("strina ") + variant + ": a held note fades");
  }
  {
    auto bass = [](double contra, double cello, double level) {
      Dsp::StrinaVSynth syn;
      for (const char* k : {"violaLevel", "violinLevel", "trumpetLevel", "hornLevel", "choirLevel"}) syn.setParam(k, Dsp::ParamVal::fromNumber(0.0));
      syn.setParam("contraLevel", Dsp::ParamVal::fromNumber(contra));
      syn.setParam("celloLevel", Dsp::ParamVal::fromNumber(cello));
      syn.setParam("bassLevel", Dsp::ParamVal::fromNumber(level));
      syn.noteOn(43, 0.8);
      double e = 0;
      for (int b = 0; b < 100; ++b) {
        float l[480]{}, r[480]{};
        syn.process(l, r, 480, 48000.0);
        if (b > 30) for (float x : l) e += x * x;
      }
      return 10.0 * std::log10(e + 1e-12);
    };
    double last = bass(0.0, 0.0, 0.8);
    if (last < -20.0) fail("BASS alone is silent");
    for (double c = 0.01; c <= 1.0; c += 0.11) {
      const double now = bass(c, 0.0, 0.8);
      if (now < last - 0.05) fail("raising CONTRA makes the bass quieter");
      last = now;
    }
  }
  // A list of titles pasted into the preset search shows every one of them.
  std::set<std::string> wanted;
  for (const auto& inst : m.instruments()) {
    const auto& list = m.presetsFor(inst.id);
    for (size_t i = 0; i < list.size(); i += 14) wanted.insert(list[i].name);
  }
  for (const auto& name : wanted) host->clip += name + "; ";
  app->setOverlay(Ui::OverlayKind::PresetBrowser);
  app->render(img);
  app->beginPresetSearch(true);
  Ui::Modifiers ctrl;
  ctrl.ctrl = true;
  app->onKeyDown('V', 0, ctrl);
  app->render(img);
  std::printf("pasted %d titles (%d characters), %d presets shown\n", static_cast<int>(wanted.size()), static_cast<int>(host->clip.size()), app->presetRowsShown());
  if (app->presetRowsShown() < static_cast<int>(wanted.size()) || app->presetRowsShown() > static_cast<int>(wanted.size()) * 2) fail("preset search after pasting a list");
  std::printf(failures ? "%d FAILURES\n" : "mod destinations: PASS\n", failures);
  return failures ? 1 : 0;
}
