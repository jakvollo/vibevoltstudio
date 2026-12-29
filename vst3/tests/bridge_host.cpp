// VST3 smoke host. Load the two actual binaries, not linked-in processor copies.
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/common/memorystream.h"
#ifdef _WIN32
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/gui/iplugview.h"
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include "../src/bridge/Link.h"
#include <stdexcept>
#include <string>
using namespace Steinberg;
using namespace Steinberg::Vst;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

// A DAW gives the two ends of a loop queue blocks of different sizes, in either order
// within a cycle. After warm-up every sample must arrive exactly once: a ramp with no jumps.
static int loopBreaks(bool splitProducer, bool splitConsumer, unsigned block) {
  namespace B = VibeVolt::Bridge;
  auto queue = std::make_unique<B::Queue>();
  B::Cushion cushion;
  unsigned seed = 12345, sent = 0;
  auto rnd = [&](unsigned n) { seed = seed * 1103515245u + 12345u; return (seed >> 16) % n; };
  std::array<float, 2048> in{}, out{}, unused{};
  float last = 0.f;
  int breaks = 0;
  for (int cycle = 0; cycle < 3000; ++cycle) {
    auto produce = [&] {
      for (unsigned done = 0; done < block;) {
        const unsigned n = splitProducer ? std::min(block - done, 1 + rnd(block / 2)) : block;
        for (unsigned i = 0; i < n; ++i) in[i] = static_cast<float>(++sent);
        CHECK(queue->push(in.data(), in.data(), n, 7));
        done += n;
      }
    };
    auto consume = [&] {
      for (unsigned done = 0; done < block;) {
        const unsigned n = splitConsumer ? std::min(block - done, 1 + rnd(block / 2)) : block;
        queue->popSteady(out.data(), unused.data(), n, 7, cushion);
        for (unsigned i = 0; i < n; ++i) {
          if (cycle > 200 && out[i] != last + 1.f) ++breaks;
          last = out[i];
        }
        done += n;
      }
    };
    if (rnd(2)) { produce(); consume(); } else { consume(); produce(); }
  }
  return breaks;
}

static void loopJitterTest() {
  for (unsigned block : {64u, 512u, 1024u})
    for (int split = 0; split < 4; ++split) {
      const int breaks = loopBreaks(split & 1, split & 2, block);
      std::printf("loop block %u split %d: %d breaks\n", block, split, breaks);
      CHECK(breaks == 0);
    }
}

struct Plugin {
#ifdef _WIN32
  HMODULE module;
#else
  void* module;
#endif
  IPluginFactory* factory{};
  IComponent* component{};
  IAudioProcessor* audio{};
  std::array<float, 1024> l{}, r{};
  explicit Plugin(const char* path) {
#ifdef _WIN32
    module = LoadLibraryA(path);
    CHECK(module);
    auto enter = reinterpret_cast<bool (*)()>(GetProcAddress(module, "InitDll"));
    auto get = reinterpret_cast<IPluginFactory* (PLUGIN_API *)()>(GetProcAddress(module, "GetPluginFactory"));
    CHECK(get && (!enter || enter())); // InitDll is optional
#else
    module = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!module) throw std::runtime_error(dlerror());
    auto enter = reinterpret_cast<bool (*)(void*)>(dlsym(module, "ModuleEntry"));
    auto get = reinterpret_cast<IPluginFactory* (*)()>(dlsym(module, "GetPluginFactory"));
    CHECK(enter && get && enter(module));
#endif
    factory = get();
    PClassInfo info{};
    CHECK(factory && factory->getClassInfo(0, &info) == kResultOk);
    CHECK(factory->createInstance(info.cid, IComponent::iid, (void**)&component) == kResultOk);
    CHECK(component->initialize(nullptr) == kResultOk);
    CHECK(component->queryInterface(IAudioProcessor::iid, (void**)&audio) == kResultOk);
    ProcessSetup setup{kRealtime, kSample32, 1024, 48000};
    CHECK(audio->setupProcessing(setup) == kResultOk);
    CHECK(component->setActive(true) == kResultOk);
    audio->setProcessing(true);
  }
  ~Plugin() {
    audio->setProcessing(false);
    component->setActive(false);
    audio->release();
    component->terminate();
    component->release();
    factory->release();
#ifdef _WIN32
    if (auto leave = reinterpret_cast<bool (*)()>(GetProcAddress(module, "ExitDll"))) leave();
    FreeLibrary(module);
#else
    reinterpret_cast<bool (*)()>(dlsym(module, "ModuleExit"))();
    dlclose(module);
#endif
  }
  void block(int n, int mode=-1, int target=1, float pulse=0, bool bypass=false) {
    ProcessData data;
    ParameterChanges params(3);
    int32 index = 0;
    auto change = [&](ParamID id, double value) {
      auto* q = params.addParameterData(id, index);
      CHECK(q && q->addPoint(0, value, index) == kResultOk);
    };
    float* samples[] = {l.data(),r.data()};
    AudioBusBuffers in{}, out{};
    out.numChannels = 2;
    out.channelBuffers32 = samples;
    l.fill(0); r.fill(0);
    if (mode >= 0) {
      change(100, target/8.);
      change(101, mode/4.);
      change(102, bypass);
      data.inputParameterChanges = &params;
      in = out;
      data.numInputs = 1;
      data.inputs = &in;
      l[3] = pulse; r[3] = -pulse/2;
    }
    data.numOutputs = 1;
    data.outputs = &out;
    data.numSamples = n;
    data.symbolicSampleSize = kSample32;
    CHECK(audio->process(data) == kResultOk);
    std::printf("mode %d slot %d n %d L %f R %f\n",mode,target,n,l[3],r[3]);
  }
  // Gives the external-input rack the FX loop through the normal project state.
  void useLoopOnExtIn() {
    MemoryStream saved;
    CHECK(component->getState(&saved) == kResultOk);
    std::string blob(saved.getData(), static_cast<size_t>(saved.getSize()));
    const std::string before = "\"rack\":\"\"", after = "\"rack\":\"extin\"";
    const auto at = blob.find(before);
    CHECK(at != std::string::npos);
    blob.replace(at, before.size(), after);
    const uint32 length = static_cast<uint32>(blob.size() - 8); // magic + length header
    std::memcpy(blob.data() + 4, &length, sizeof(length));
    MemoryStream changed(blob.data(), static_cast<TSize>(blob.size()));
    CHECK(component->setState(&changed) == kResultOk);
  }
  void expect(float x) {
    CHECK(std::abs(l[3]-x)<1e-5 && std::abs(r[3]+x/2)<1e-5);
  }
};

static void run(int argc, char** argv) {
  CHECK(argc == 3);
  loopJitterTest();
  Plugin synth(argv[1]), fx(argv[2]);
#ifdef _WIN32
  // Use a hidden parent so CI also exercises editor creation, clicks and removal.
  TUID cid{};
  CHECK(fx.component->getControllerClassId(cid) == kResultOk);
  IEditController* ctrl = nullptr;
  CHECK(fx.factory->createInstance(cid, IEditController::iid, (void**)&ctrl) == kResultOk);
  CHECK(ctrl && ctrl->initialize(nullptr) == kResultOk);
  auto* view = ctrl->createView(ViewType::kEditor);
  HWND parent = CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,352,224,nullptr,nullptr,nullptr,nullptr);
  CHECK(view && parent && view->attached(parent,kPlatformTypeHWND) == kResultOk);
  HWND child = GetWindow(parent,GW_CHILD);
  CHECK(child);
  SendMessageW(child,WM_LBUTTONDOWN,0,MAKELPARAM(62,80));
  SendMessageW(child,WM_LBUTTONDOWN,0,MAKELPARAM(272,120));
  CHECK(ctrl->getParamNormalized(100) == .125 && ctrl->getParamNormalized(101) == .5);
  SendMessageW(child,WM_LBUTTONDOWN,0,MAKELPARAM(250,160));
  CHECK(ctrl->getParamNormalized(101) == 1.);
  CHECK(view->removed() == kResultOk);
  view->release();
  DestroyWindow(parent);
  ctrl->terminate();
  ctrl->release();
#endif
  fx.block(128,0,0,.1f); fx.expect(.1f);
  fx.block(128,0,1,.1f); fx.expect(0);
  synth.block(128); synth.expect(.1f);
  fx.block(128,2,1,.2f); fx.expect(0);
  synth.block(128); synth.expect(0);
  fx.block(128,2,1); fx.expect(.2f);
  synth.block(128); synth.expect(0);
  fx.block(64,2,1,.1f,true); fx.expect(.1f);
  Plugin send(argv[2]);
  fx.block(96,1); fx.expect(0);
  send.block(96,0,1,.125f); send.expect(0);
  synth.block(96); synth.expect(0);
  fx.block(96,1); fx.expect(.125f);
  send.block(32,0,2,.25f); send.expect(.25f);
  Plugin second(argv[1]);
  send.block(32,0,2,.25f); send.expect(0);
  second.block(32); second.expect(.25f);
  synth.block(32); synth.expect(0);
  // FX loop: needs both ends; an unconnected LOOP SEND is silent and never blocks the synth.
  Plugin loopSend(argv[2]), loopRet(argv[2]);
  loopSend.block(64,3,2,.3f); loopSend.expect(0);
  loopRet.block(64,4,2,.3f); loopRet.expect(0); // returned to VibeVolt, not to this track
  loopSend.block(64,3,2); loopSend.expect(0);
  second.block(64); second.expect(0);
  loopRet.block(64,4,2); loopRet.expect(0);
  // Full round trip: EXT IN > rack > LOOP SEND > (DAW effects) > LOOP RET > rack > output.
  second.useLoopOnExtIn();
  second.block(64);
  loopSend.block(64,3,2); loopSend.block(64,3,2);
  send.block(64,0,2,.25f); second.block(64); second.expect(0);
  loopSend.block(64,3,2); loopSend.expect(.25f);
  loopRet.block(64,4,2,.1f); loopRet.expect(0);
  send.block(64,0,2); second.block(64); second.expect(.1f);
  std::puts("VST3 pair passed");
}

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  try {
    run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "FAILED: %s\n", e.what());
    return 1;
  }
  return 0;
}
