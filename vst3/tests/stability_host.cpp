// Loads the built plug-in like a DAW does: sample rates, buffer sizes, offline render, project save/load, several copies,
// and the preset triggers with the window closed.
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
using namespace Steinberg;
using namespace Steinberg::Vst;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

static HostApplication gHost;

struct Library {
  HMODULE module;
  IPluginFactory* factory;
  explicit Library(const char* path) : module(LoadLibraryA(path)) {
    CHECK(module);
    if (auto enter = reinterpret_cast<bool (*)()>(GetProcAddress(module, "InitDll"))) CHECK(enter());
    factory = reinterpret_cast<IPluginFactory*(PLUGIN_API*)()>(GetProcAddress(module, "GetPluginFactory"))();
    CHECK(factory);
  }
};

struct Synth {
  IComponent* component{};
  IAudioProcessor* audio{};
  std::vector<std::vector<float>> data;
  double rate;
  Synth(Library& lib, double sampleRate, int maxBlock, int32 mode = kRealtime) : rate(sampleRate) {
    PClassInfo info{};
    CHECK(lib.factory->getClassInfo(0, &info) == kResultOk);
    CHECK(lib.factory->createInstance(info.cid, IComponent::iid, (void**)&component) == kResultOk);
    CHECK(component->initialize(&gHost) == kResultOk);
    CHECK(component->queryInterface(IAudioProcessor::iid, (void**)&audio) == kResultOk);
    ProcessSetup setup{mode, kSample32, maxBlock, sampleRate};
    CHECK(audio->setupProcessing(setup) == kResultOk);
    CHECK(component->activateBus(kAudio, kOutput, 0, true) == kResultOk);
    CHECK(component->setActive(true) == kResultOk);
    audio->setProcessing(true);
    data.assign(2, std::vector<float>(static_cast<size_t>(maxBlock)));
  }
  ~Synth() {
    audio->setProcessing(false);
    component->setActive(false);
    audio->release();
    component->terminate();
    component->release();
  }
  // note > 0 starts, < 0 stops. Returns the block's peak.
  double block(int n, int note = 0, IParameterChanges* changes = nullptr) {
    EventList events;
    if (note != 0) {
      Event e{};
      e.type = note > 0 ? Event::kNoteOnEvent : Event::kNoteOffEvent;
      if (note > 0) { e.noteOn.pitch = static_cast<int16>(note); e.noteOn.velocity = 0.9f; e.noteOn.noteId = -1; }
      else { e.noteOff.pitch = static_cast<int16>(-note); e.noteOff.noteId = -1; }
      events.addEvent(e);
    }
    float* ch[] = {data[0].data(), data[1].data()};
    AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = ch;
    ProcessData d;
    d.numOutputs = 1;
    d.outputs = &out;
    d.numSamples = n;
    d.symbolicSampleSize = kSample32;
    d.inputEvents = &events;
    d.inputParameterChanges = changes;
    CHECK(audio->process(d) == kResultOk);
    double peak = 0;
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < n; ++i) {
        CHECK(std::isfinite(ch[c][i]));
        peak = std::max(peak, std::abs(static_cast<double>(ch[c][i])));
      }
    return peak;
  }
  std::string state() {
    MemoryStream s;
    CHECK(component->getState(&s) == kResultOk);
    return {s.getData(), static_cast<size_t>(s.getSize())};
  }
  void load(std::string blob) {
    MemoryStream s(blob.data(), static_cast<TSize>(blob.size()));
    CHECK(component->setState(&s) == kResultOk);
  }
};

static double playOneSecond(Synth& s, int maxBlock, bool vary) {
  unsigned seed = 7;
  double peak = 0;
  int note = 0;
  for (int done = 0, next = 0; done < static_cast<int>(s.rate);) {
    seed = seed * 1103515245u + 12345u;
    const int n = vary ? 1 + static_cast<int>((seed >> 16) % static_cast<unsigned>(maxBlock)) : maxBlock;
    int send = 0;
    if (done >= next) {
      send = note ? -note : 48 + (done / 4000) % 24;
      note = note ? 0 : send;
      next = done + static_cast<int>(s.rate / 10);
    }
    peak = std::max(peak, s.block(n, send));
    done += n;
  }
  if (note) s.block(maxBlock, -note);
  return peak;
}

static void run(const char* path) {
  Library lib(path);
  for (double rate : {44100.0, 48000.0, 96000.0})
    for (int size : {32, 256, 2048})
      for (bool vary : {false, true}) {
        Synth s(lib, rate, size);
        const double peak = playOneSecond(s, size, vary);
        std::printf("%6.0f Hz, block %4d%s: peak %.3f\n", rate, size, vary ? " (varying)" : "", peak);
        CHECK(peak > 0.001 && peak < 2.0);
      }
  {
    Synth s(lib, 48000, 1024, kOffline);
    CHECK(playOneSecond(s, 1024, false) > 0.001);
  }
  {
    std::vector<std::unique_ptr<Synth>> copies;
    for (int i = 0; i < 8; ++i) copies.push_back(std::make_unique<Synth>(lib, 48000, 512));
    for (int b = 0; b < 100; ++b)
      for (size_t i = 0; i < copies.size(); ++i) copies[i]->block(512, b == static_cast<int>(i) ? 48 + static_cast<int>(i) : 0);
    const std::string saved = copies[0]->state();
    CHECK(saved.size() > 1000);
    copies[1]->load(saved);
    copies[1]->block(512);
    CHECK(copies[1]->state() == saved);
    CHECK(copies[2]->block(512) >= 0);
  }
  { // PRESET +1 with no window: exactly one step, and the sound engine follows.
    Synth s(lib, 48000, 512);
    TUID cid{};
    CHECK(s.component->getControllerClassId(cid) == kResultOk);
    IEditController* ctrl = nullptr;
    CHECK(lib.factory->createInstance(cid, IEditController::iid, (void**)&ctrl) == kResultOk);
    CHECK(ctrl->initialize(&gHost) == kResultOk);
    FUnknownPtr<IConnectionPoint> a(s.component), b(ctrl);
    CHECK(a && b && a->connect(b) == kResultOk && b->connect(a) == kResultOk);
    ParamID next = 0, prev = 0, knob = 0;
    for (int32 i = 0; i < ctrl->getParameterCount(); ++i) {
      ParameterInfo info{};
      ctrl->getParameterInfo(i, info);
      char title[128]{};
      for (int c = 0; c < 127 && info.title[c]; ++c) title[c] = static_cast<char>(info.title[c]);
      if (std::string(title) == "QoL: Next Preset") next = info.id;
      if (std::string(title) == "QoL: Prev Preset") prev = info.id;
      if (std::string(title) == "QoL: Preset Select") knob = info.id;
    }
    CHECK(next && prev && knob);
    std::string blob = s.state();
    MemoryStream stream(blob.data(), static_cast<TSize>(blob.size()));
    CHECK(ctrl->setComponentState(&stream) == kResultOk);
    auto press = [&](ParamID id) {
      ctrl->setParamNormalized(id, 1.0);
      ctrl->setParamNormalized(id, 1.0);
      ctrl->setParamNormalized(id, 0.0);
      s.block(512);
      return s.state();
    };
    CHECK(press(next) == blob); // a value replayed while a project loads must not move the preset
    std::this_thread::sleep_for(std::chrono::milliseconds(2100));
    const std::string first = press(next), second = press(next);
    CHECK(first != blob && second != first);
    std::printf("closed window: %zu, %zu, %zu bytes of state\n", blob.size(), first.size(), second.size());
    CHECK(playOneSecond(s, 512, false) > 0.0005);
    // The PRESET knob: a sweep changes presets, the same value again and a move within one step do not.
    auto turn = [&](double v) { ctrl->setParamNormalized(knob, v); s.block(512); return s.state(); };
    const auto t0 = std::chrono::steady_clock::now();
    std::string at = second;
    int moves = 0;
    for (int i = 1; i <= 64; ++i) {
      const std::string now = turn(i / 127.0);
      moves += now != at;
      at = now;
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 64.0;
    std::printf("preset knob: %d presets over half a turn, %.1f ms per step\n", moves, ms);
    CHECK(moves >= 10 && moves < 64 && ms < 100.0);
    CHECK(turn(64 / 127.0) == at && turn(64 / 127.0 + 0.0005) == at);
    a->disconnect(b);
    b->disconnect(a);
    ctrl->terminate();
    ctrl->release();
  }
  { // Channel aftertouch, sent the way a DAW sends it, drives a MOD route: full pressure pulls VOLUME down.
    Synth s(lib, 48000, 512);
    TUID cid{};
    CHECK(s.component->getControllerClassId(cid) == kResultOk);
    IEditController* ctrl = nullptr;
    CHECK(lib.factory->createInstance(cid, IEditController::iid, (void**)&ctrl) == kResultOk);
    CHECK(ctrl->initialize(&gHost) == kResultOk);
    ParamID pressure = 0, wheel = 0;
    {
      FUnknownPtr<IMidiMapping> map(ctrl);
      CHECK(map && map->getMidiControllerAssignment(0, 0, kAfterTouch, pressure) == kResultTrue);
      CHECK(map->getMidiControllerAssignment(0, 0, kCtrlModWheel, wheel) == kResultTrue && wheel != pressure);
    }
    std::string blob = s.state();
    const std::string key = "\"activeId\":\"", routes = "\"modRoutes\":[";
    const size_t id = blob.find(key) + key.size(), at = blob.find(routes);
    CHECK(blob.find(key) != std::string::npos && at != std::string::npos);
    const std::string active = blob.substr(id, blob.find('"', id) - id);
    const char* comma = blob[at + routes.size()] == ']' ? "" : ",";
    blob.insert(at + routes.size(), "{\"id\":\"at\",\"source\":\"aftertouch\",\"target\":\"" + active +
                                        ".masterVol\",\"min\":0,\"max\":1,\"depth\":-1}" + std::string(comma));
    const uint32 length = static_cast<uint32>(blob.size() - 8);  // the header is 4 bytes of magic and the length
    std::memcpy(blob.data() + 4, &length, sizeof(length));
    s.load(blob);
    CHECK(s.state().find("\"aftertouch\"") != std::string::npos);  // the route survives save and load
    s.block(512, 60);
    auto level = [&](double value) {
      ParameterChanges changes;
      int32 index = 0, point = 0;
      IParamValueQueue* queue = changes.addParameterData(pressure, index);
      CHECK(queue && queue->addPoint(0, value, point) == kResultOk);
      s.block(512, 0, &changes);
      for (int b = 0; b < 40; ++b) s.block(512);
      double peak = 0;
      for (int b = 0; b < 40; ++b) peak = std::max(peak, s.block(512));
      return peak;
    };
    const double none = level(0.0), half = level(0.5), full = level(1.0), back = level(0.0);
    std::printf("aftertouch 0 / 0.5 / 1 / 0: peak %.3f / %.3f / %.3f / %.3f\n", none, half, full, back);
    CHECK(none > 0.01 && half < none * 0.8 && full < half * 0.5 && back > none * 0.8);
    ctrl->terminate();
    ctrl->release();
  }
  std::puts("stability passed");
}

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  try {
    run(argc > 1 ? argv[1] : "");
  } catch (const std::exception& e) {
    std::fprintf(stderr, "FAILED: %s\n", e.what());
    return 1;
  }
  return 0;
}
