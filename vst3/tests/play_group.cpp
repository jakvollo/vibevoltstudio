// PLAY buttons chosen together in MULTI mode start in the same sample, stop together and never become
// modulation targets. Driven by clicks on the mixer, as on screen.
#include "../src/dsp/NativeDspHost.h"
#include "../src/ui/UiApp.h"
#include "../generated/vibevolt_assets.h"
#include <blend2d/blend2d.h>
#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
using namespace VibeVolt;
using Dsp::ParamVal;

namespace {
struct Host : Ui::IHostBridge {
  Dsp::NativeDspHost dsp;
  std::vector<std::string> starts;  // group messages sent to the engine
  std::vector<std::pair<uint32_t, double>> edits;
  Host() {
    dsp.loadParamMapJson(std::string(reinterpret_cast<const char*>(Assets::PARAM_MAP_JSON_BYTES), Assets::PARAM_MAP_JSON_SIZE));
    dsp.initDefaultPresets();
  }
  void sendDspMessage(const std::string& m) override {
    if (m.find("playAllSeq") != std::string::npos) starts.push_back(m);
    dsp.handleMessageJson(m);
  }
  void sendParamEdit(uint32_t id, double v) override { edits.emplace_back(id, v); }
  void sendParamValues(const std::vector<std::pair<uint32_t, double>>&) override {}
  void syncStateToHost(const std::string&) override {}
  void requestWindowResize(int, int) override {}
};
constexpr std::array<const char*, 3> kGroup{"d808", "d909", "shlol"};
}  // namespace

int testPlayGroup() {
  int failures = 0;
  auto check = [&](bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
  };
  auto host = std::make_unique<Host>();
  auto app = std::make_unique<Ui::UiApp>(host.get());
  auto& m = app->model();
  BLImage img(1200, 718, BL_FORMAT_PRGB32);
  app->setViewportSize(1200, 718);
  app->setTab(Ui::WorkspaceTab::Mixer);
  app->render(img);
  auto click = [&](const std::string& id, bool shift = false) {
    double x = 0, y = 0;
    if (!app->controlCentre(id, x, y)) { check(false, ("no control " + id).c_str()); return; }
    Ui::Modifiers mods{};
    mods.shift = shift;
    app->onMouseDown(x, y, 0, mods);
    app->onMouseUp(x, y, 0, mods);
    app->render(img);
  };
  auto playing = [&](const char* id) { return m.getBool(id, "seqPlaying", false); };
  auto allPlaying = [&](bool value) {
    for (const char* id : kGroup)
      if (playing(id) != value) return false;
    return true;
  };
  // The samples at which each sequencer moves to its next step, one sample per audio block.
  auto stepTimes = [&](int samples) {
    std::array<std::vector<int>, 3> at;
    std::array<int, 3> last{-99, -99, -99};
    float l[1], r[1];
    float* bl[]{l};
    float* br[]{r};
    for (int i = 0; i < samples; ++i) {
      host->dsp.processMultiBus(bl, br, 1, 1, 48000.0, {});
      for (size_t c = 0; c < 3; ++c) {
        const int step = host->dsp.telemetry()->seqStep[static_cast<size_t>(Dsp::telemetryChannelIndex(kGroup[c]))].load();
        if (step != last[c]) { at[c].push_back(i); last[c] = step; }
      }
    }
    return at;
  };
  auto inStep = [](const std::array<std::vector<int>, 3>& at) { return at[0].size() >= 3 && at[0] == at[1] && at[0] == at[2]; };
  for (const char* id : kGroup) {
    m.setInstrumentParam(id, "bpm", ParamVal::fromNumber(120.0));
    m.setInstrumentParam(id, "swing", ParamVal::fromNumber(0.0));    // 8008
    m.setInstrumentParam(id, "shuffle", ParamVal::fromNumber(0.0));  // 9009 and shlol
    m.setInstrumentParam(id, "dawSync", ParamVal::fromBool(false));
  }

  app->setMultiMode(true);
  app->render(img);
  for (const char* id : kGroup) click(std::string("mix.seq.") + id);
  check(host->starts.empty() && allPlaying(false), "choosing a PLAY button starts nothing");
  host->edits.clear();
  click("mix.seq.d909");
  check(host->starts.size() == 1 && allPlaying(true), "one message starts the whole group");
  auto times = stepTimes(20000);
  check(inStep(times), "the group starts and steps in the same samples");
  for (const auto& [id, value] : host->edits) host->dsp.setParamByVstId(id, value);  // the DAW echoes the buttons
  times = stepTimes(20000);
  // The fifth step is due 24000 samples after the start; a restart would move it.
  check(inStep(times) && std::abs(times[0][1] - 4000) <= 1, "the echo from the DAW does not restart them");

  click("mix.seq.shlol");
  check(host->starts.size() == 2 && allPlaying(false), "one message stops the whole group");

  // Mixed states: one already plays; the others take the clicked button's new state and join its phase.
  m.setInstrumentParam("d808", "seqPlaying", ParamVal::fromBool(true));
  stepTimes(3500);
  app->render(img);
  click("mix.seq.d909");
  check(allPlaying(true) && host->starts.back().find("d808") == std::string::npos, "the playing one is left running");
  times = stepTimes(20000);
  check(times[0].size() >= 3 && times[1].size() >= 3, "all move");
  const auto near = [](int a, int b) { return std::abs(a - b) <= 2; };
  check(near(times[0].back(), times[1].back()) && near(times[0].back(), times[2].back()), "late joiners are in phase");
  click("mix.seq.shlol");
  m.setInstrumentParam("d808", "seqPlaying", ParamVal::fromBool(true));
  app->render(img);
  click("mix.seq.d808");
  check(allPlaying(false), "mixed states end up equal to the clicked one");

  m.setInstrumentParam("d909", "bpm", ParamVal::fromNumber(137.0));
  app->render(img);
  click("mix.seq.d909");
  times = stepTimes(14000);
  check(times[0].size() >= 2 && times[1].size() >= 2 && std::abs(times[0][1] - 6000) <= 1 && std::abs(times[1][1] - 5255) <= 1,
        "a group start keeps each tempo");
  click("mix.seq.d909");

  // Never a modulation target, also when picked with the frame together with faders.
  const size_t routesBefore = m.modRoutes().size();
  click("multi.vel");
  check(m.modRoutes().size() == routesBefore, "only PLAY chosen: nothing to bind");
  app->setMultiMode(true);
  app->simulateMarquee(0, 70, 1200, 560);
  app->onMouseUp(1200, 560, 0, {});
  app->render(img);
  click("multi.vel");
  bool toPlay = false;
  for (const auto& route : m.modRoutes()) toPlay = toPlay || route.target.find("seq") != std::string::npos;
  check(m.modRoutes().size() > routesBefore && !toPlay, "a frame binds the faders and leaves PLAY out");

  // Shift+click takes one out of the group.
  app->setTab(Ui::WorkspaceTab::Mixer);
  app->setMacroDrawerOpen(false);
  app->setMultiMode(true);
  app->render(img);
  for (const char* id : kGroup) click(std::string("mix.seq.") + id);
  click("mix.seq.shlol", true);
  click("mix.seq.d808");
  check(playing("d808") && playing("d909") && !playing("shlol"), "Shift+click removes one");
  click("mix.seq.d808");

  // Outside MULTI the button works on its own, as before.
  app->setMultiMode(false);
  app->render(img);
  const size_t sent = host->starts.size();
  click("mix.seq.d808");
  check(playing("d808") && !playing("d909") && !playing("shlol") && host->starts.size() == sent, "plain click unchanged");
  if (!failures) std::printf("Play group tests passed\n");
  return failures;
}
