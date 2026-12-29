#include "Link.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <atomic>
#ifdef _WIN32
#include <windows.h>
#include <commctrl.h>
#include <cstring>
#endif
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace VibeVolt::Bridge {
static const FUID processorId(0xB9358C25, 0x57754AFB, 0x92AE1C56, 0xA1100132);
static const FUID controllerId(0x27B61CDF, 0x63CD46BF, 0xB2613B56, 0x90A499DF);
enum : ParamID { Target = 100, Direction, Bypass };

struct State {
  uint8_t version = 1, target = 0, mode = 0, bypass = 0;
  bool load(IBStream* stream) {
    int32 bytes = 0;
    return stream && stream->read(this, 4, &bytes) == kResultOk && bytes == 4 &&
           version == 1 && target <= slots && mode <= LoopReturn && bypass <= 1;
  }
};
static_assert(sizeof(State) == 4);

class Effect final : public AudioEffect {
  static constexpr uint32_t packState(State s) noexcept {
    return uint32_t(s.version) | (uint32_t(s.target) << 8) | (uint32_t(s.mode) << 16) | (uint32_t(s.bypass) << 24);
  }
  static constexpr State unpackState(uint32_t v) noexcept {
    return State{uint8_t(v & 0xFFu), uint8_t((v >> 8) & 0xFFu), uint8_t((v >> 16) & 0xFFu), uint8_t((v >> 24) & 0xFFu)};
  }
  Mapping mapping;
  Client client;
  std::atomic<uint32_t> statePacked_{packState(State{})};
  std::atomic<bool> wantClose_{false};
public:
  Effect() { setControllerClass(controllerId); }
  static FUnknown* create(void*) { return static_cast<IAudioProcessor*>(new Effect); }
  tresult PLUGIN_API initialize(FUnknown* context) override {
    auto result = AudioEffect::initialize(context);
    if (result != kResultOk) return result;
    addAudioInput(STR16("Stereo In"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
    return kResultOk;
  }
  tresult PLUGIN_API setBusArrangements(SpeakerArrangement* in, int32 ni,
                                         SpeakerArrangement* out, int32 no) override {
    return ni == 1 && no == 1 && in && out && *in == SpeakerArr::kStereo &&
           *out == SpeakerArr::kStereo ? kResultTrue : kResultFalse;
  }
  tresult PLUGIN_API setActive(TBool active) override {
    if (!active) {
      wantClose_.store(true, std::memory_order_release);
      client.close();
    }
    return AudioEffect::setActive(active);
  }
  tresult PLUGIN_API setProcessing(TBool active) override {
    if (!active) {
      wantClose_.store(true, std::memory_order_release);
      client.close();
    }
    return kResultOk;
  }
  uint32 PLUGIN_API getTailSamples() override { return kInfiniteTail; }
  tresult PLUGIN_API getState(IBStream* stream) override {
    State snap = unpackState(statePacked_.load(std::memory_order_acquire));
    int32 bytes = 0;
    return stream && stream->write(&snap, 4, &bytes) == kResultOk && bytes == 4 ? kResultOk : kResultFalse;
  }
  tresult PLUGIN_API setState(IBStream* stream) override {
    State next;
    if (!next.load(stream)) return kResultFalse;
    statePacked_.store(packState(next), std::memory_order_release);
    wantClose_.store(true, std::memory_order_release);
    return kResultOk;
  }
  tresult PLUGIN_API process(ProcessData& data) override {
    State cur = unpackState(statePacked_.load(std::memory_order_acquire));
    bool stateMutated = false;
    if (auto* changes = data.inputParameterChanges) {
      for (int32 i=0; i<changes->getParameterCount(); ++i) {
        auto* q = changes->getParameterData(i);
        int32 offset = 0;
        double v = 0;
        if (!q || !q->getPointCount() ||
            q->getPoint(q->getPointCount()-1, offset, v) != kResultOk || !std::isfinite(v)) continue;
        v = std::clamp(v, 0., 1.);
        switch (q->getParameterId()) {
          case Target: cur.target = uint8_t(std::lround(v * slots)); stateMutated = true; break;
          case Direction: cur.mode = uint8_t(std::lround(v * 4)); stateMutated = true; break;
          case Bypass: cur.bypass = v >= .5; stateMutated = true; break;
        }
      }
    }
    if (stateMutated) {
      statePacked_.store(packState(cur), std::memory_order_release);
    }
    if (wantClose_.exchange(false, std::memory_order_acq_rel) || !cur.target || cur.bypass) {
      client.close();
    }
    if (data.numSamples <= 0) return kResultOk;
    if (data.symbolicSampleSize != kSample32 || !data.outputs || data.numOutputs != 1)
      return kResultFalse;
    auto& out = data.outputs[0];
    if (out.numChannels != 2 || !out.channelBuffers32) return kResultFalse;
    auto** dst = out.channelBuffers32;
    if (!dst[0] || !dst[1]) return kResultFalse;
    const float* src[2]{};
    if (data.numInputs && data.inputs && data.inputs[0].numChannels == 2 &&
        data.inputs[0].channelBuffers32) {
      for (int c=0; c<2; ++c)
        if (!(data.inputs[0].silenceFlags & (1u << c))) src[c] = data.inputs[0].channelBuffers32[c];
    }
    const auto n = static_cast<unsigned>(data.numSamples);
    const bool paired = !cur.bypass && cur.target &&
        client.connect(mapping.get(), cur.target, Word(processSetup.sampleRate), Mode(cur.mode)) &&
        client.transfer(src[0], src[1], dst[0], dst[1], n);
    if (!paired) {
      for (int c=0; c<2; ++c) {
        if (!src[c]) std::fill_n(dst[c], n, 0.f);
        else if (src[c] != dst[c]) std::copy_n(src[c], n, dst[c]);
      }
    }
    out.silenceFlags = 0;
    for (int c=0; c<2; ++c)
      if (std::all_of(dst[c], dst[c]+n, [](float x){ return x == 0.f; }))
        out.silenceFlags |= 1u << c;
    return kResultOk;
  }
};

#ifdef _WIN32
#include "EditorWin.h"
#endif

class Controller final : public EditController {
public:
#ifdef _WIN32
  IPlugView* PLUGIN_API createView(FIDString name) override {
    return name && std::strcmp(name, ViewType::kEditor) == 0 ? new BridgeView(this) : nullptr;
  }
#endif
  static FUnknown* create(void*) { return static_cast<IEditController*>(new Controller); }
  tresult PLUGIN_API initialize(FUnknown* context) override {
    auto result = EditController::initialize(context);
    if (result != kResultOk) return result;
    auto* target = new StringListParameter(STR16("VibeVolt Instance"), Target);
    for (auto* name : {STR16("OFF"),STR16("1"),STR16("2"),STR16("3"),STR16("4"),
                       STR16("5"),STR16("6"),STR16("7"),STR16("8")}) target->appendString(name);
    parameters.addParameter(target);
    auto* mode = new StringListParameter(STR16("Mode"), Direction);
    mode->appendString(STR16("IN"));
    mode->appendString(STR16("OUT"));
    mode->appendString(STR16("IN+OUT"));
    mode->appendString(STR16("LOOP SEND"));
    mode->appendString(STR16("LOOP RET"));
    parameters.addParameter(mode);
    parameters.addParameter(STR16("Bypass"), nullptr, 1, 0,
                            ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, Bypass);
    return kResultOk;
  }
  tresult PLUGIN_API setComponentState(IBStream* stream) override {
    State s;
    if (!s.load(stream)) return kResultFalse;
    setParamNormalized(Target, double(s.target)/slots);
    setParamNormalized(Direction, double(s.mode)/4);
    setParamNormalized(Bypass, s.bypass);
    return kResultOk;
  }
};
} // namespace VibeVolt::Bridge

BEGIN_FACTORY_DEF("VibeVolt Audio", "https://github.com/jakvollo/vibevoltstudio", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(VibeVolt::Bridge::processorId), PClassInfo::kManyInstances,
           kVstAudioEffectClass, "VibeVolt Bridge", 0, "Fx|Tools", "1.0.0", kVstVersionString,
           VibeVolt::Bridge::Effect::create)
DEF_CLASS2(INLINE_UID_FROM_FUID(VibeVolt::Bridge::controllerId), PClassInfo::kManyInstances,
           kVstComponentControllerClass, "VibeVolt Bridge Controller", 0, "", "1.0.0", kVstVersionString,
           VibeVolt::Bridge::Controller::create)
END_FACTORY
