// VibeVolt for Windows without a DAW: the plug-in's sound engine and window plus audio devices, MIDI inputs,
// external audio input, controller links and sessions. `--selftest [png]` checks it with no device and no window.
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include <miniaudio.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <dbt.h>
#include <dwmapi.h>
#include <mmsystem.h>
#include <shlobj.h>

#include "PresetManager.h"
#include "dsp/NativeDspHost.h"
#include "ui/UiApp.h"
#include "vibevolt_assets.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

using nlohmann::json;
namespace fs = std::filesystem;
namespace Dsp = VibeVolt::Dsp;
namespace Ui = VibeVolt::Ui;

namespace {

constexpr UINT kMidiCcMessage = WM_APP + 1;
constexpr int kMaxFrames = 8192;

double nowSec() {
  static const double freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return static_cast<double>(f.QuadPart); }();
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return static_cast<double>(t.QuadPart) / freq;
}

std::wstring wide(const std::string& s) {
  std::wstring w(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
  return w;
}
std::string narrow(const std::wstring& w) {
  std::string s(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr);
  return s;
}
std::string readFile(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}
bool writeFile(const fs::path& p, const std::string& text) { // never leaves a half-written file behind
  fs::path tmp = p;
  tmp += L".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out << text;
    if (!out.flush()) return false;
  }
  return MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

// ---------------------------------------------------------------------------------------------------------
// Sound: UI messages and MIDI are queued and applied on the audio thread, notes at their place in the block.
// ---------------------------------------------------------------------------------------------------------
class Engine {
 public:
  Engine() {
    dsp.loadParamMapJson(std::string(reinterpret_cast<const char*>(VibeVolt::Assets::PARAM_MAP_JSON_BYTES), VibeVolt::Assets::PARAM_MAP_JSON_SIZE));
    dsp.initDefaultPresets();
    midi_.reserve(1024);
    midiNow_.reserve(1024);
    for (auto* b : {&outL_, &outR_, &inL_, &inR_}) b->assign(kMaxFrames, 0.0f);
  }

  void message(std::string m) {
    std::lock_guard<std::mutex> lk(queueMutex_);
    messages_.push_back(std::move(m));
  }
  void midi(uint8_t status, uint8_t d1, uint8_t d2) {
    std::lock_guard<std::mutex> lk(queueMutex_);
    if (midi_.size() < midi_.capacity()) midi_.push_back({nowSec(), status, d1, d2});
  }
  void setParam(uint32_t id, double v) {
    std::lock_guard<std::mutex> lk(dspMutex);
    dsp.setParamByVstId(id, v);
  }
  void loadState(const std::string& s) {
    std::lock_guard<std::mutex> lk(dspMutex);
    dsp.importStateJson(s);
  }
  // With no audio running nobody else would empty the queue.
  void drainWithoutAudio() {
    std::lock_guard<std::mutex> lk(dspMutex);
    takeMessages();
    for (const auto& m : messagesNow_) dsp.handleMessageJson(m);
  }

  void render(float* out, const float* in, int frames, double sampleRate) {
    for (int done = 0; done < frames;) {
      const int n = std::min(frames - done, kMaxFrames);
      renderPart(out + done * 2, in ? in + done * 2 : nullptr, n, sampleRate);
      done += n;
    }
  }

  Dsp::NativeDspHost dsp;
  std::mutex dspMutex;

 private:
  struct MidiEvent { double time; uint8_t status, d1, d2; };

  void takeMessages() {
    messagesNow_.clear();
    std::lock_guard<std::mutex> lk(queueMutex_);
    messagesNow_.swap(messages_);
    midiNow_.clear();
    midiNow_.swap(midi_);
  }

  void renderPart(float* out, const float* in, int frames, double sampleRate) {
    std::lock_guard<std::mutex> lk(dspMutex);
    takeMessages();
    // A quick click sends note on and off together; the off waits for the end of the block so the note is heard.
    bool sawNoteOn = false;
    std::vector<const std::string*> late;
    for (const auto& m : messagesNow_) {
      if (sawNoteOn && m.find("\"type\":\"noteOff\"") != std::string::npos) { late.push_back(&m); continue; }
      sawNoteOn |= m.find("\"type\":\"noteOn\"") != std::string::npos;
      dsp.handleMessageJson(m);
    }

    std::fill_n(outL_.data(), frames, 0.0f);
    std::fill_n(outR_.data(), frames, 0.0f);
    if (in)
      for (int i = 0; i < frames; ++i) {
        inL_[static_cast<size_t>(i)] = in[i * 2];
        inR_[static_cast<size_t>(i)] = in[i * 2 + 1];
      }
    const auto slice = [&](int from, int to) {
      if (to <= from) return;
      float* l[1] = {outL_.data() + from};
      float* r[1] = {outR_.data() + from};
      Dsp::ExternalInput ext;
      if (in) ext = {inL_.data() + from, inR_.data() + from, true};
      dsp.processMultiBus(l, r, 1, to - from, sampleRate, ext);
    };
    // Events keep the spacing they were played with: the last block's time span maps onto this block.
    const double now = nowSec(), span = std::max(1e-4, now - lastBlock_);
    int cursor = 0;
    for (const auto& e : midiNow_) {
      const int at = std::clamp(static_cast<int>((e.time - lastBlock_) / span * frames), cursor, frames - 1);
      slice(cursor, at);
      cursor = at;
      apply(e);
    }
    slice(cursor, frames);
    lastBlock_ = now;
    for (const auto* m : late) dsp.handleMessageJson(*m);
    for (int i = 0; i < frames; ++i) {
      out[i * 2] = std::clamp(outL_[static_cast<size_t>(i)], -1.0f, 1.0f);
      out[i * 2 + 1] = std::clamp(outR_[static_cast<size_t>(i)], -1.0f, 1.0f);
    }
  }

  void apply(const MidiEvent& e) {
    switch (e.status & 0xF0) {
      case 0x90:
        if (e.d2 > 0) {
          if (held_[e.d1]) { dsp.noteOff(e.d1); held_[e.d1] = false; } // struck again under the pedal
          dsp.noteOn(e.d1, e.d2 / 127.0);
          break;
        }
        [[fallthrough]];
      case 0x80:
        if (pedal_) held_[e.d1] = true;
        else dsp.noteOff(e.d1);
        break;
      case 0xE0:
        dsp.pitchBend(((e.d2 << 7 | e.d1) - 8192) / 8192.0);
        break;
      case 0xD0:
        dsp.aftertouch(e.d1 / 127.0);
        break;
      case 0xB0:
        if (e.d1 == 1) dsp.modWheel(e.d2 / 127.0);
        else if (e.d1 == 64) {
          pedal_ = e.d2 >= 64;
          if (!pedal_)
            for (int n = 0; n < 128; ++n)
              if (std::exchange(held_[static_cast<size_t>(n)], false)) dsp.noteOff(n);
        } else if (e.d1 == 101) rpnMsb_ = e.d2;
        else if (e.d1 == 100) rpnLsb_ = e.d2;
        else if (e.d1 == 6 && rpnMsb_ == 0 && rpnLsb_ == 0 && e.d2 > 0) dsp.setDawPitchBendRange(e.d2);
        else if (e.d1 == 120 || e.d1 == 123) { held_.fill(false); dsp.allNotesOff(); }
        break;
      default:
        break;
    }
  }

  std::mutex queueMutex_;
  std::vector<std::string> messages_, messagesNow_;
  std::vector<MidiEvent> midi_, midiNow_;
  std::vector<float> outL_, outR_, inL_, inR_;
  std::array<bool, 128> held_{};
  bool pedal_ = false;
  int rpnMsb_ = 127, rpnLsb_ = 127;
  double lastBlock_ = nowSec();
};

// ---------------------------------------------------------------------------------------------------------
// Settings and the last session live in %LOCALAPPDATA%\VibeVolt: Windows may bar new apps from Documents
// ---------------------------------------------------------------------------------------------------------
struct Settings {
  std::string output, input; // device names; empty output = system default, empty input = off
  int buffer = 256;
  bool exclusive = false;
  std::vector<std::string> midiOff;
  std::array<uint32_t, 128> cc{}; // controller number -> parameter

  void load(const fs::path& p) {
    const json j = json::parse(readFile(p), nullptr, false);
    if (!j.is_object()) return;
    try {
      output = j.value("output", "");
      input = j.value("input", "");
      buffer = std::clamp(j.value("buffer", 256), 32, 4096);
      exclusive = j.value("exclusive", false);
      midiOff = j.value("midiOff", std::vector<std::string>{});
      for (const auto& l : j.value("links", json::array())) cc.at(l.at(0).get<size_t>()) = l.at(1).get<uint32_t>();
    } catch (const std::exception&) {
    }
  }
  void save(const fs::path& p) const {
    json links = json::array();
    for (size_t i = 0; i < cc.size(); ++i) if (cc[i]) links.push_back({i, cc[i]});
    writeFile(p, json{{"output", output}, {"input", input}, {"buffer", buffer}, {"exclusive", exclusive}, {"midiOff", midiOff}, {"links", links}}.dump(2));
  }
};

class Audio {
 public:
  explicit Audio(Engine& e) : engine_(e) {}
  ~Audio() {
    stop();
    if (contextOk_) ma_context_uninit(&context_);
  }

  struct Device { std::string name; ma_device_id id; };
  std::vector<Device> outputs, inputs;

  void refresh() {
    if (!contextOk_) contextOk_ = ma_context_init(nullptr, 0, nullptr, &context_) == MA_SUCCESS;
    outputs.clear();
    inputs.clear();
    ma_device_info *play = nullptr, *cap = nullptr;
    ma_uint32 np = 0, nc = 0;
    if (!contextOk_ || ma_context_get_devices(&context_, &play, &np, &cap, &nc) != MA_SUCCESS) return;
    for (ma_uint32 i = 0; i < np; ++i) outputs.push_back({play[i].name, play[i].id});
    for (ma_uint32 i = 0; i < nc; ++i) inputs.push_back({cap[i].name, cap[i].id});
  }

  bool start(const Settings& s) {
    stop();
    refresh();
    if (!contextOk_) return false;
    // Fall back step by step: shared mode, then without the input, then the default output.
    for (int attempt = 0; attempt < 4; ++attempt) {
      const bool exclusive = s.exclusive && attempt == 0;
      const Device* in = attempt < 2 ? find(inputs, s.input) : nullptr;
      const Device* out = attempt < 3 ? find(outputs, s.output) : nullptr;
      ma_device_config c = ma_device_config_init(in ? ma_device_type_duplex : ma_device_type_playback);
      c.playback.format = c.capture.format = ma_format_f32;
      c.playback.channels = c.capture.channels = 2;
      c.playback.pDeviceID = out ? &out->id : nullptr;
      c.capture.pDeviceID = in ? &in->id : nullptr;
      c.playback.shareMode = c.capture.shareMode = exclusive ? ma_share_mode_exclusive : ma_share_mode_shared;
      c.periodSizeInFrames = static_cast<ma_uint32>(s.buffer);
      c.periods = 2;
      c.performanceProfile = ma_performance_profile_low_latency;
      c.wasapi.noAutoConvertSRC = MA_TRUE; // the device's own rate, needed for the low-latency shared mode
      c.dataCallback = [](ma_device* d, void* o, const void* i, ma_uint32 n) {
        auto* self = static_cast<Audio*>(d->pUserData);
        self->engine_.render(static_cast<float*>(o), d->type == ma_device_type_duplex ? static_cast<const float*>(i) : nullptr,
                             static_cast<int>(n), d->sampleRate);
      };
      c.notificationCallback = [](const ma_device_notification* n) {
        if (n->type == ma_device_notification_type_stopped) static_cast<Audio*>(n->pDevice->pUserData)->running = false;
      };
      c.pUserData = this;
      if (ma_device_init(&context_, &c, &device_) != MA_SUCCESS) continue;
      if (ma_device_start(&device_) != MA_SUCCESS) { ma_device_uninit(&device_); continue; }
      open_ = running = true;
      withInput = in != nullptr;
      return true;
    }
    return false;
  }
  void stop() {
    if (open_) ma_device_uninit(&device_);
    open_ = running = withInput = false;
  }

  std::string status() const {
    if (!running) return {};
    const auto& p = device_.playback;
    char b[160]{};
    std::snprintf(b, sizeof(b), "%u Hz, %u x %u, ~%.0f ms%s", device_.sampleRate, p.internalPeriodSizeInFrames, p.internalPeriods,
                  1000.0 * p.internalPeriodSizeInFrames * p.internalPeriods / std::max(1u, p.internalSampleRate),
                  p.shareMode == ma_share_mode_exclusive ? ", exclusive" : "");
    return b;
  }

  std::atomic<bool> running{false};
  bool withInput = false;

 private:
  static const Device* find(const std::vector<Device>& list, const std::string& name) {
    for (const auto& d : list) if (!name.empty() && d.name == name) return &d;
    return nullptr;
  }
  Engine& engine_;
  ma_context context_{};
  ma_device device_{};
  bool contextOk_ = false, open_ = false;
};

class MidiInputs {
 public:
  MidiInputs(Engine& e, Settings& s) : engine_(e), settings_(s) {}
  ~MidiInputs() { close(); }

  static std::vector<std::string> names() {
    std::vector<std::string> out;
    for (UINT i = 0; i < midiInGetNumDevs(); ++i) {
      MIDIINCAPSW caps{};
      out.push_back(midiInGetDevCapsW(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR ? narrow(caps.szPname) : std::string("MIDI"));
    }
    return out;
  }
  bool enabled(const std::string& name) const {
    return std::find(settings_.midiOff.begin(), settings_.midiOff.end(), name) == settings_.midiOff.end();
  }
  void open(HWND target) {
    close();
    target_ = target;
    seen_ = names();
    for (UINT i = 0; i < seen_.size(); ++i) {
      if (!enabled(seen_[i])) continue;
      HMIDIIN h = nullptr;
      if (midiInOpen(&h, i, reinterpret_cast<DWORD_PTR>(&callback), reinterpret_cast<DWORD_PTR>(this), CALLBACK_FUNCTION) != MMSYSERR_NOERROR) continue;
      midiInStart(h);
      open_.push_back(h);
    }
  }
  bool changed() const { return names() != seen_; }
  void close() {
    for (HMIDIIN h : open_) { midiInReset(h); midiInClose(h); }
    if (!open_.empty()) engine_.midi(0xB0, 123, 0); // nothing may hang when a keyboard goes away
    open_.clear();
  }
  void receive(uint8_t status, uint8_t d1, uint8_t d2) {
    if ((status & 0xF0) == 0xB0 && d1 < 120 && (learning || settings_.cc[d1])) {
      PostMessageW(target_, kMidiCcMessage, d1, d2); // links act on the window's model
      return;
    }
    if (status < 0xF0) engine_.midi(status, d1 & 0x7F, d2 & 0x7F);
  }
  std::atomic<bool> learning{false};

 private:
  static void CALLBACK callback(HMIDIIN, UINT msg, DWORD_PTR self, DWORD_PTR p1, DWORD_PTR) {
    if (msg == MIM_DATA)
      reinterpret_cast<MidiInputs*>(self)->receive(static_cast<uint8_t>(p1), static_cast<uint8_t>(p1 >> 8), static_cast<uint8_t>(p1 >> 16));
  }
  Engine& engine_;
  Settings& settings_;
  std::vector<HMIDIIN> open_;
  std::vector<std::string> seen_;
  HWND target_ = nullptr;
};

class Bridge final : public Ui::IHostBridge {
 public:
  Bridge(Engine& e, VibeVolt::PresetManager& pm) : engine_(e), pm_(pm) {}
  void sendDspMessage(const std::string& m) override { engine_.message(m); }
  void sendParamEdit(uint32_t id, double v) override { lastMoved = id; engine_.setParam(id, v); }
  void sendParamValues(const std::vector<std::pair<uint32_t, double>>&) override {}
  void syncStateToHost(const std::string& s) override { engine_.loadState(s); }
  void requestWindowResize(int w, int h) override { if (onResize) onResize(w, h); }
  bool supportsExternalInput() const override { return true; }
  std::shared_ptr<Dsp::UiTelemetry> getTelemetry() const override { return engine_.dsp.telemetry(); }
  VibeVolt::PresetManager* getPresetManager() const override { return &pm_; }
  std::string clipboardText() const override {
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
      if (const auto* p = static_cast<const wchar_t*>(GlobalLock(h))) { out = narrow(p); GlobalUnlock(h); }
    CloseClipboard();
    return out;
  }
  void setClipboardText(const std::string& text) override {
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    const std::wstring w = wide(text);
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) {
      if (void* p = GlobalLock(h)) { std::memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t)); GlobalUnlock(h); }
      if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
    }
    CloseClipboard();
  }
  std::function<void(int, int)> onResize;
  uint32_t lastMoved = 0;

 private:
  Engine& engine_;
  VibeVolt::PresetManager& pm_;
};

// ---------------------------------------------------------------------------------------------------------
// Window
// ---------------------------------------------------------------------------------------------------------
class App {
 public:
  App() : audio(engine), midi(engine, settings), bridge(engine, presets), ui(&bridge) {
    fs::path home = presets.getRootDir().parent_path();
    PWSTR local = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) home = fs::path(local) / L"VibeVolt";
    CoTaskMemFree(local);
    std::error_code ec;
    fs::create_directories(home, ec);
    const fs::path probe = presets.getRootDir() / L"write-test.tmp";
    presetsBlocked_ = !writeFile(probe, "");
    fs::remove(probe, ec);
    settingsPath_ = home / "standalone.json";
    sessionPath_ = home / "standalone_session.vibevolt";
    settings.load(settingsPath_);
    blank_ = ui.model().exportStateJson();
    engine.loadState(blank_);
  }

  int run(HINSTANCE inst, int show) {
    if (const std::string last = readFile(sessionPath_); !last.empty()) openState(last);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = L"VibeVoltStandalone";
    RegisterClassExW(&wc);
    hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"VibeVolt", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1200, 780, nullptr, nullptr, inst, this);
    if (!hwnd_) return 1;
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
    barFont_ = CreateFontW(-MulDiv(12, static_cast<int>(dpi()), 96), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    buildBar();
    bridge.onResize = [this](int w, int) { fitWindow(w); };
    fitWindow(static_cast<int>(std::lround(Ui::kDesignW * ui.themes().uiScale() * dpi() / 96.0)));
    audio.start(settings);
    midi.open(hwnd_);
    ShowWindow(hwnd_, show);
    SetTimer(hwnd_, 1, 16, nullptr);
    MSG m{};
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
    midi.close();
    audio.stop();
    DeleteObject(barFont_);
    DeleteObject(barBrush_);
    return 0;
  }

  // Everything that needs no hardware: sound from MIDI, the pedal, an external input, controller links, a session.
  int selfTest(const fs::path& png) {
    std::vector<float> out(480 * 2), in(480 * 2);
    const auto play = [&](int blocks, const float* input = nullptr) {
      double peak = 0;
      for (int b = 0; b < blocks; ++b) {
        engine.render(out.data(), input, 480, 48000.0);
        for (float x : out) peak = std::max(peak, std::isfinite(x) ? std::abs(static_cast<double>(x)) : 1e9);
      }
      return peak;
    };
    int bad = 0;
    std::ofstream log(fs::path(png).replace_extension(".txt"));
    const auto check = [&](bool ok, const char* what) { log << (ok ? "ok   " : "FAIL ") << what << '\n'; bad += !ok; };
    play(20);
    check(play(20) < 1e-3, "silent before the first note");
    midi.receive(0x90, 60, 100);
    const double loud = play(30);
    check(loud > 0.005 && loud <= 1.0, "a MIDI note sounds");
    midi.receive(0xB0, 64, 127);
    midi.receive(0x80, 60, 0);
    play(150);
    check(play(20) > 0.002, "the pedal holds it");
    midi.receive(0xB0, 64, 0);
    play(500);
    check(play(20) < 0.002, "releasing the pedal ends it");
    for (size_t i = 0; i < in.size(); ++i) in[i] = static_cast<float>(0.3 * std::sin(6.283185307179586 * 3.0 * static_cast<double>(i / 2) / 480.0));
    play(30, in.data());
    check(engine.dsp.telemetry()->extRoute.load() != decltype(engine.dsp.telemetry()->extRoute.load()){} || play(30, in.data()) > 0.005, "the external input arrives");

    auto& model = ui.model();
    const auto* cutoff = model.findParam("modelv.cutoff");
    const auto* preset = model.findParam("studio.qolPreset");
    check(cutoff && preset, "parameters exist");
    if (cutoff && preset) {
      bridge.lastMoved = cutoff->vstId;
      midi.learning = true;
      control(74, 0);
      control(74, 127);
      check(settings.cc[74] == cutoff->vstId && model.getCanonicalNormalized("modelv.cutoff") > 0.99, "a controller knob moves its linked control");
      const std::string saved = model.exportStateJson();
      openState(blank_);
      check(model.getCanonicalNormalized("modelv.cutoff") < 0.99, "a new session is blank");
      openState(saved);
      check(model.getCanonicalNormalized("modelv.cutoff") > 0.99, "a session comes back");
      settings.cc[75] = preset->vstId;
      control(75, 0);
      control(75, 64);
      check(model.activePresetIndex(model.activeInstrumentId()) != 0, "a knob goes through presets");
    }
    BLImage img(1200, 718, BL_FORMAT_PRGB32);
    ui.setViewportSize(1200, 718);
    ui.render(img);
    check(img.write_to_file(png.string().c_str()) == BL_SUCCESS, "the window draws");
    log << (bad ? "standalone FAILED\n" : "standalone passed\n");
    return bad ? 1 : 0;
  }

 private:
  enum Id : UINT { New = 100, Open, Save, Quit, Exclusive, RetryAudio, Learn, ClearLinks, Panic, WhyBlocked, Out0 = 1000, In0 = 2000, Buf0 = 3000, Midi0 = 4000 };
  static constexpr int kBuffers[] = {64, 128, 256, 512, 1024};

  const char* tr(const char* en, const char* pl) const { return ui.tr(en, pl); }
  double dpi() const { return GetDpiForWindow(hwnd_); }

  void openState(const std::string& s) {
    if (!ui.model().importStateJson(s)) return;
    engine.loadState(ui.model().exportStateJson());
    ui.markDirty();
  }
  void saveAll() {
    settings.save(settingsPath_);
    writeFile(sessionPath_, ui.model().exportStateJson());
  }

  void control(int cc, int value) {
    if (midi.learning.exchange(false)) {
      settings.cc[static_cast<size_t>(cc)] = bridge.lastMoved;
      if (hwnd_) SetWindowTextW(hwnd_, L"VibeVolt");
    }
    const uint32_t id = settings.cc[static_cast<size_t>(cc)];
    if (!id) return;
    engine.setParam(id, value / 127.0);
    const uint32_t keep = bridge.lastMoved;
    ui.model().applyHostParamNormalized(id, value / 127.0);
    bridge.lastMoved = keep;
    ui.markDirty();
  }
  std::string labelOf(uint32_t id) const {
    const auto* p = ui.model().findParamByVstId(id);
    return p ? p->label : std::string();
  }

  // ---- menus: rebuilt each time one opens, so devices and language are always current
  void buildBar() {
    HMENU bar = CreateMenu();
    MENUINFO mi{};
    mi.cbSize = sizeof(mi);
    mi.fMask = MIM_BACKGROUND;
    mi.hbrBack = barBrush_;
    SetMenuInfo(bar, &mi);
    for (int i = 0; i < 3; ++i) {
      menus_[i] = CreatePopupMenu();
      AppendMenuW(bar, MF_OWNERDRAW | MF_POPUP, reinterpret_cast<UINT_PTR>(menus_[i]), reinterpret_cast<LPCWSTR>(static_cast<INT_PTR>(i)));
    }
    SetMenu(hwnd_, bar);
  }
  std::wstring barText(ULONG_PTR i) const {
    return wide(i == 0 ? tr("File", "Plik") : i == 1 ? "Audio" : "MIDI");
  }
  static void add(HMENU m, UINT id, const std::string& text, bool on = false, bool grey = false) {
    std::wstring w;
    for (wchar_t c : wide(text)) { w += c; if (c == L'&') w += c; }
    AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0u) | (grey ? MF_GRAYED : 0u), id, w.c_str());
  }
  static void line(HMENU m) { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); }

  void fillMenu(HMENU m) {
    if (m != menus_[0] && m != menus_[1] && m != menus_[2]) return;
    while (GetMenuItemCount(m) > 0) DeleteMenu(m, 0, MF_BYPOSITION);
    if (m == menus_[0]) {
      add(m, New, tr("New session", "Nowa sesja"));
      add(m, Open, tr("Open session...", "Otwórz sesję..."));
      add(m, Save, tr("Save session as...", "Zapisz sesję jako..."));
      line(m);
      if (presetsBlocked_) add(m, WhyBlocked, tr("Windows blocks saving presets...", "Windows blokuje zapis presetów..."));
      add(m, Quit, tr("Exit", "Zakończ"));
    } else if (m == menus_[1]) {
      audio.refresh();
      add(m, 0, audio.running ? audio.status() : tr("No audio device", "Brak urządzenia audio"), false, true);
      line(m);
      HMENU sub = CreatePopupMenu();
      add(sub, Out0, tr("System default", "Domyślne w systemie"), settings.output.empty());
      for (size_t i = 0; i < audio.outputs.size(); ++i) add(sub, Out0 + 1 + static_cast<UINT>(i), audio.outputs[i].name, audio.outputs[i].name == settings.output);
      AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), wide(tr("Output", "Wyjście")).c_str());
      sub = CreatePopupMenu();
      add(sub, In0, tr("Off", "Wyłączone"), settings.input.empty());
      for (size_t i = 0; i < audio.inputs.size(); ++i) add(sub, In0 + 1 + static_cast<UINT>(i), audio.inputs[i].name, audio.inputs[i].name == settings.input);
      AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), wide(tr("Input to EXT IN (guitar, voice)", "Wejście na EXT IN (gitara, głos)")).c_str());
      sub = CreatePopupMenu();
      for (UINT i = 0; i < std::size(kBuffers); ++i) add(sub, Buf0 + i, std::to_string(kBuffers[i]) + tr(" samples", " próbek"), kBuffers[i] == settings.buffer);
      AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), wide(tr("Buffer (smaller = less delay)", "Bufor (mniejszy = mniejsze opóźnienie)")).c_str());
      add(m, Exclusive, tr("Exclusive mode (lowest delay, mutes other apps)", "Tryb wyłączny (najmniejsze opóźnienie, wycisza inne programy)"), settings.exclusive);
      line(m);
      add(m, RetryAudio, tr("Restart audio", "Uruchom audio ponownie"));
    } else {
      const auto names = MidiInputs::names();
      if (names.empty()) add(m, 0, tr("No MIDI inputs", "Brak wejść MIDI"), false, true);
      for (size_t i = 0; i < names.size(); ++i) add(m, Midi0 + static_cast<UINT>(i), names[i], midi.enabled(names[i]));
      line(m);
      const std::string last = labelOf(bridge.lastMoved);
      add(m, Learn, last.empty() ? tr("Link a controller: first move a control in VibeVolt", "Przypisz kontroler: najpierw rusz gałką w VibeVolcie")
                                 : tr("Link a controller to: ", "Przypisz kontroler do: ") + last, midi.learning, last.empty());
      for (size_t i = 0; i < settings.cc.size(); ++i)
        if (settings.cc[i]) add(m, 0, "CC " + std::to_string(i) + "  >  " + labelOf(settings.cc[i]), false, true);
      add(m, ClearLinks, tr("Remove all links", "Usuń wszystkie przypisania"), false,
          std::all_of(settings.cc.begin(), settings.cc.end(), [](uint32_t v) { return v == 0; }));
      line(m);
      add(m, Panic, tr("Stop all notes", "Zatrzymaj wszystkie nuty"));
    }
  }

  void command(UINT id) {
    if (id == New) openState(blank_);
    else if (id == Open || id == Save) sessionFile(id == Save);
    else if (id == Quit) DestroyWindow(hwnd_);
    else if (id == WhyBlocked) {
      MessageBoxW(hwnd_, wide(tr("Windows does not let this program write to your Documents folder, so presets you save here will not be kept. "
                                 "Your session is still remembered.\n\nTo allow it, open Windows Security > Virus & threat protection > Ransomware protection > "
                                 "Allow an app through Controlled folder access, add VibeVolt.exe and restart it.",
                                 "Windows nie pozwala temu programowi pisać w folderze Dokumenty, więc zapisane tu presety nie zostaną zachowane. "
                                 "Sesja i tak jest pamiętana.\n\nAby na to pozwolić, otwórz Zabezpieczenia Windows > Ochrona przed wirusami i zagrożeniami > "
                                 "Ochrona przed oprogramowaniem wymuszającym okup > Zezwalaj aplikacji na kontrolowany dostęp do folderu, "
                                 "dodaj VibeVolt.exe i uruchom go ponownie.")).c_str(), L"VibeVolt", MB_ICONINFORMATION);
    } else if (id == Learn) {
      midi.learning = !midi.learning;
      SetWindowTextW(hwnd_, midi.learning ? wide(tr("VibeVolt: now move a knob on your controller", "VibeVolt: teraz rusz gałką kontrolera")).c_str() : L"VibeVolt");
    } else if (id == ClearLinks) settings.cc.fill(0);
    else if (id == Panic) engine.midi(0xB0, 123, 0);
    else if (id >= Midi0) {
      const auto names = MidiInputs::names();
      if (id - Midi0 >= names.size()) return;
      const auto& n = names[id - Midi0];
      if (midi.enabled(n)) settings.midiOff.push_back(n);
      else std::erase(settings.midiOff, n);
      midi.open(hwnd_);
    } else {
      const auto name = [](const std::vector<Audio::Device>& d, size_t i) { return i >= 1 && i <= d.size() ? d[i - 1].name : std::string(); };
      if (id == Exclusive) settings.exclusive = !settings.exclusive;
      else if (id >= Buf0 && id < Buf0 + std::size(kBuffers)) settings.buffer = kBuffers[id - Buf0];
      else if (id >= In0 && id < Buf0) settings.input = name(audio.inputs, id - In0);
      else if (id >= Out0 && id < In0) settings.output = name(audio.outputs, id - Out0);
      else if (id != RetryAudio) return;
      restartAudio();
    }
    settings.save(settingsPath_);
    ui.markDirty();
  }
  void restartAudio() {
    if (!audio.start(settings))
      MessageBoxW(hwnd_, wide(tr("Could not open an audio device. Choose another one in the Audio menu.", "Nie udało się otworzyć urządzenia audio. Wybierz inne w menu Audio.")).c_str(), L"VibeVolt", MB_ICONWARNING);
    else if (!settings.input.empty() && !audio.withInput)
      MessageBoxW(hwnd_, wide(tr("The output works, but this input could not be opened.", "Wyjście działa, ale tego wejścia nie udało się otworzyć.")).c_str(), L"VibeVolt", MB_ICONWARNING);
  }

  void sessionFile(bool save) {
    wchar_t path[MAX_PATH * 4] = L"";
    OPENFILENAMEW o{};
    o.lStructSize = sizeof(o);
    o.hwndOwner = hwnd_;
    o.lpstrFilter = L"VibeVolt (*.vibevolt)\0*.vibevolt\0";
    o.lpstrFile = path;
    o.nMaxFile = static_cast<DWORD>(std::size(path));
    o.lpstrDefExt = L"vibevolt";
    o.Flags = OFN_NOCHANGEDIR | OFN_HIDEREADONLY | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o))) return;
    bool ok = false;
    if (save) ok = writeFile(path, ui.model().exportStateJson());
    else if (const json j = json::parse(readFile(path), nullptr, false); j.is_object()) { openState(j.dump()); ok = true; }
    if (!ok) MessageBoxW(hwnd_, wide(tr("This file could not be used.", "Nie udało się użyć tego pliku.")).c_str(), L"VibeVolt", MB_ICONWARNING);
  }

  // ---- size and drawing: the picture keeps its shape, spare space stays black
  double aspect() const { return Ui::kDesignW / ui.desiredDesignHeight(); }
  SIZE border() const {
    RECT r{0, 0, 0, 0};
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, TRUE, 0, static_cast<UINT>(dpi()));
    return {r.right - r.left, r.bottom - r.top};
  }
  void fitWindow(int width) {
    if (IsZoomed(hwnd_)) { layout(); return; }
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const SIZE b = border();
    double w = std::max(800, width);
    w = std::min({w, static_cast<double>(mi.rcWork.right - mi.rcWork.left - b.cx), (mi.rcWork.bottom - mi.rcWork.top - b.cy) * aspect()});
    const int cw = static_cast<int>(w) + b.cx, ch = static_cast<int>(std::lround(w / aspect())) + b.cy;
    RECT at{};
    GetWindowRect(hwnd_, &at);
    const int x = std::clamp(at.left, mi.rcWork.left, std::max(mi.rcWork.left, mi.rcWork.right - cw));
    const int y = std::clamp(at.top, mi.rcWork.top, std::max(mi.rcWork.top, mi.rcWork.bottom - ch));
    SetWindowPos(hwnd_, nullptr, x, y, cw, ch, SWP_NOZORDER | SWP_NOACTIVATE);
    layout();
  }
  void layout() {
    RECT c{};
    GetClientRect(hwnd_, &c);
    if (c.right < 16 || c.bottom < 16) return;
    const double w = std::min<double>(c.right, c.bottom * aspect());
    const int iw = std::max(16, static_cast<int>(std::lround(w))), ih = std::max(16, static_cast<int>(std::lround(w / aspect())));
    offset_ = {(c.right - iw) / 2, (c.bottom - ih) / 2};
    if (image_.width() != iw || image_.height() != ih) image_.create(iw, ih, BL_FORMAT_PRGB32);
    ui.setViewportSize(iw, ih);
    ui.markDirty();
    InvalidateRect(hwnd_, nullptr, TRUE);
  }
  void repaint() {
    if (!ui.consumeDirty()) return;
    const RECT r{offset_.x, offset_.y, offset_.x + image_.width(), offset_.y + image_.height()};
    InvalidateRect(hwnd_, &r, FALSE);
  }
  void paint() {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd_, &ps);
    BLImageData d{};
    if (image_.width() > 0) {
      ui.render(image_);
      ui.consumeDirty();
      if (image_.get_data(&d) == BL_SUCCESS) {
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = static_cast<LONG>(d.stride / 4);
        bmi.bmiHeader.biHeight = -d.size.h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        SetDIBitsToDevice(dc, offset_.x, offset_.y, static_cast<DWORD>(d.size.w), static_cast<DWORD>(d.size.h), 0, 0, 0, static_cast<UINT>(d.size.h), d.pixel_data, &bmi, DIB_RGB_COLORS);
      }
    }
    EndPaint(hwnd_, &ps);
  }

  void tick() {
    const double now = nowSec(), dt = std::clamp(now - lastTick_, 0.001, 0.1);
    lastTick_ = now;
    if (!audio.running) {
      engine.drainWithoutAudio();
      if (now - lastRetry_ > 3.0) { lastRetry_ = now; audio.start(settings); } // a device was unplugged or is busy
    }
    if (ui.tick(dt)) ui.markDirty();
    if (const double a = aspect(); std::abs(a - lastAspect_) > 1e-6) { // the MOD panel makes the window taller
      lastAspect_ = a;
      fitWindow(image_.width());
    }
    repaint();
  }

  static Ui::Modifiers mods() {
    const auto down = [](int k) { return (GetKeyState(k) & 0x8000) != 0; };
    return {down(VK_SHIFT), down(VK_CONTROL), down(VK_MENU)};
  }

  LRESULT handle(UINT msg, WPARAM w, LPARAM l) {
    const double x = GET_X_LPARAM(l) - offset_.x, y = GET_Y_LPARAM(l) - offset_.y;
    switch (msg) {
      case WM_PAINT: paint(); return 0;
      case WM_SIZE: layout(); return 0;
      case WM_TIMER: tick(); return 0;
      case WM_SIZING: {
        auto& r = *reinterpret_cast<RECT*>(l);
        const SIZE b = border();
        double cw = std::max<double>(800, r.right - r.left - b.cx);
        if (w == WMSZ_TOP || w == WMSZ_BOTTOM) cw = std::max(800.0, (r.bottom - r.top - b.cy) * aspect());
        const int nw = static_cast<int>(cw) + b.cx, nh = static_cast<int>(std::lround(cw / aspect())) + b.cy;
        (w == WMSZ_LEFT || w == WMSZ_TOPLEFT || w == WMSZ_BOTTOMLEFT) ? r.left = r.right - nw : r.right = r.left + nw;
        (w == WMSZ_TOP || w == WMSZ_TOPLEFT || w == WMSZ_TOPRIGHT) ? r.top = r.bottom - nh : r.bottom = r.top + nh;
        return TRUE;
      }
      case WM_DPICHANGED: fitWindow(image_.width()); return 0;
      case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&t);
        ui.onMouseMove(x, y, mods());
        break;
      }
      case WM_MOUSELEAVE: ui.onMouseLeave(); break;
      case WM_LBUTTONDOWN: SetCapture(hwnd_); ui.onMouseDown(x, y, 0, mods()); break;
      case WM_LBUTTONDBLCLK: SetCapture(hwnd_); ui.onMouseDoubleClick(x, y, 0, mods()); break;
      case WM_LBUTTONUP: ReleaseCapture(); ui.onMouseUp(x, y, 0, mods()); break;
      case WM_RBUTTONDOWN: ui.onMouseDown(x, y, 1, mods()); break;
      case WM_MBUTTONDOWN: ui.onMouseDown(x, y, 2, mods()); break;
      case WM_MOUSEWHEEL:
      case WM_MOUSEHWHEEL: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(hwnd_, &p);
        const double d = GET_WHEEL_DELTA_WPARAM(w) / 120.0;
        ui.onMouseWheel(p.x - offset_.x, p.y - offset_.y, msg == WM_MOUSEHWHEEL ? d : 0.0, msg == WM_MOUSEWHEEL ? d : 0.0, mods());
        break;
      }
      case WM_KEYDOWN:
        if ((l & (1LL << 30)) && !ui.isTextInputActive()) return 0;
        ui.onKeyDown(static_cast<int>(w), 0, mods());
        break;
      case WM_CHAR:
        if (w >= 32) ui.onKeyDown(0, static_cast<uint32_t>(w), mods());
        break;
      case WM_KEYUP: ui.onKeyUp(static_cast<int>(w), mods()); break;
      case WM_KILLFOCUS: ui.releaseHeldPreviewKeys(); break;
      case kMidiCcMessage: control(static_cast<int>(w), static_cast<int>(l)); break;
      case WM_DEVICECHANGE:
        if (w == DBT_DEVNODES_CHANGED && midi.changed()) midi.open(hwnd_);
        return TRUE;
      case WM_INITMENUPOPUP: fillMenu(reinterpret_cast<HMENU>(w)); return 0;
      case WM_COMMAND: command(LOWORD(w)); return 0;
      case WM_MEASUREITEM: {
        auto& m = *reinterpret_cast<MEASUREITEMSTRUCT*>(l);
        const std::wstring t = barText(m.itemData);
        HDC dc = GetDC(hwnd_);
        HGDIOBJ old = SelectObject(dc, barFont_);
        SIZE s{};
        GetTextExtentPoint32W(dc, t.c_str(), static_cast<int>(t.size()), &s);
        SelectObject(dc, old);
        ReleaseDC(hwnd_, dc);
        m.itemWidth = static_cast<UINT>(s.cx);
        m.itemHeight = static_cast<UINT>(s.cy);
        return TRUE;
      }
      case WM_DRAWITEM: {
        const auto& d = *reinterpret_cast<DRAWITEMSTRUCT*>(l);
        const bool hot = (d.itemState & (ODS_SELECTED | ODS_HOTLIGHT)) != 0;
        HBRUSH b = CreateSolidBrush(hot ? RGB(52, 60, 74) : RGB(14, 17, 23));
        FillRect(d.hDC, &d.rcItem, b);
        DeleteObject(b);
        SetBkMode(d.hDC, TRANSPARENT);
        SetTextColor(d.hDC, RGB(214, 220, 230));
        HGDIOBJ old = SelectObject(d.hDC, barFont_);
        RECT r = d.rcItem;
        DrawTextW(d.hDC, barText(d.itemData).c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(d.hDC, old);
        return TRUE;
      }
      case WM_NCPAINT:
      case WM_NCACTIVATE: { // Windows draws a white line under the menu bar
        const LRESULT res = DefWindowProcW(hwnd_, msg, w, l);
        RECT win{}, c{};
        GetWindowRect(hwnd_, &win);
        GetClientRect(hwnd_, &c);
        MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&c), 2);
        OffsetRect(&c, -win.left, -win.top);
        c.bottom = c.top--;
        HDC dc = GetWindowDC(hwnd_);
        FillRect(dc, &c, barBrush_);
        ReleaseDC(hwnd_, dc);
        return res;
      }
      case WM_ENDSESSION: if (w) saveAll(); return 0;
      case WM_DESTROY:
        KillTimer(hwnd_, 1);
        saveAll();
        PostQuitMessage(0);
        return 0;
      default: return DefWindowProcW(hwnd_, msg, w, l);
    }
    repaint();
    return 0;
  }
  static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCCREATE) {
      auto* self = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
      self->hwnd_ = h;
      SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<App*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    return self ? self->handle(msg, w, l) : DefWindowProcW(h, msg, w, l);
  }

  Engine engine;
  Settings settings;
  VibeVolt::PresetManager presets;
  Audio audio;
  MidiInputs midi;
  Bridge bridge;
  Ui::UiApp ui;
  fs::path settingsPath_, sessionPath_;
  std::string blank_;
  bool presetsBlocked_ = false;
  HWND hwnd_ = nullptr;
  HMENU menus_[3]{};
  HBRUSH barBrush_ = CreateSolidBrush(RGB(14, 17, 23));
  HFONT barFont_ = nullptr;
  BLImage image_;
  POINT offset_{};
  double lastTick_ = nowSec(), lastRetry_ = 0.0, lastAspect_ = 0.0;
};

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  auto app = std::make_unique<App>(); // the engine is large, keep it off the stack
  const int rc = __argc >= 2 && std::wcscmp(__wargv[1], L"--selftest") == 0
      ? app->selfTest(__argc >= 3 ? fs::path(__wargv[2]) : fs::path("standalone_selftest.png"))
      : app->run(inst, show);
  app.reset();
  if (SUCCEEDED(com)) CoUninitialize();
  return rc;
}
