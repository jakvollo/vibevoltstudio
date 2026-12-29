// A preset must survive "load, save, load, save", must not depend on what was loaded before it, and must say only
// things the plug-in understands. Every factory preset goes through it, and so does a whole project.
#include "../generated/vibevolt_assets.h"
#include "../src/dsp/LegacyAliases.h"
#include "../src/dsp/NativeDspHost.h"
#include "../src/ui/StudioBridge.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>
using namespace VibeVolt;
using json = nlohmann::json;

namespace {
int failures = 0, linkedDelays = 0;
void fail(const std::string& what) {
  if (++failures <= 400) std::printf("FAIL %s\n", what.c_str());
}

struct Rig : Ui::IHostBridge {
  Dsp::NativeDspHost dsp;
  std::unique_ptr<Ui::StudioModel> model;
  Rig() {
    dsp.loadParamMapJson(std::string(reinterpret_cast<const char*>(Assets::PARAM_MAP_JSON_BYTES), Assets::PARAM_MAP_JSON_SIZE));
    dsp.initDefaultPresets();
    model = std::make_unique<Ui::StudioModel>(this);
  }
  void sendDspMessage(const std::string& m) override { dsp.handleMessageJson(m); }
  void sendParamEdit(uint32_t, double) override {}
  void syncStateToHost(const std::string&) override {}
  void requestWindowResize(int, int) override {}
  json save(const std::string& inst) { return json::parse(model->serializePresetJson(inst, "x")); } // slots as they are
};

bool same(const json& a, const json& b) {
  if (a.is_number() && b.is_number()) return std::abs(a.get<double>() - b.get<double>()) < 1e-6;
  // Two-state knobs may be stored as a number or as a flag.
  if (a.is_boolean() && b.is_number()) return a.get<bool>() == (b.get<double>() > 0.5);
  if (b.is_boolean() && a.is_number()) return same(b, a);
  if (a.type() != b.type() || a.size() != b.size()) return false;
  if (a.is_object()) {
    for (const auto& [k, v] : a.items()) if (!b.contains(k) || !same(v, b[k])) return false;
    return true;
  }
  if (a.is_array()) {
    for (size_t i = 0; i < a.size(); ++i) if (!same(a[i], b[i])) return false;
    return true;
  }
  return a == b;
}

// Slots of macros, LFOs and envelopes are handed out by what is free. Number them by first use, so only real changes show.
json settled(json doc) {
  static const std::pair<const char*, const char*> kinds[]{{"macro", "macros"}, {"lfo", "modLfos"}, {"env", "modEnvs"}};
  for (const auto& [prefix, list] : kinds) {
    std::map<int, int> order;
    const std::string dotted = std::string("mod.") + prefix;
    auto renumber = [&](std::string& text, const std::string& head) {
      if (!text.starts_with(head) || text.size() == head.size() || !std::isdigit(static_cast<unsigned char>(text[head.size()]))) return;
      size_t used = 0;
      const int id = std::stoi(text.substr(head.size()), &used);
      const int to = order.try_emplace(id, static_cast<int>(order.size()) + 1).first->second;
      text = head + std::to_string(to) + text.substr(head.size() + used);
    };
    if (doc.contains("modRoutes"))
      for (auto& r : doc["modRoutes"])
        for (const auto& [field, head] : {std::pair<const char*, std::string>{"source", prefix}, {"target", dotted}}) {
          std::string text = r.value(field, "");
          renumber(text, head);
          r[field] = text;
        }
    if (!doc.contains(list)) continue;
    std::map<int, json> sorted;
    for (auto& e : doc[list]) {
      const int to = order.try_emplace(e.value("id", 0), static_cast<int>(order.size()) + 1).first->second;
      e["id"] = to;
      sorted[to] = e;
    }
    doc[list] = json::array();
    for (auto& [id, e] : sorted) doc[list].push_back(e);
  }
  return doc;
}

// First difference between two saves, as "section: detail".
std::string difference(const json& a, const json& b) {
  for (const auto* side : {&a, &b})
    for (const auto& [k, v] : side->items()) {
      if (!a.contains(k) || !b.contains(k)) return k + " only on one side";
      if (same(a[k], b[k])) continue;
      if (a[k].is_object())
        for (const auto& [n, x] : a[k].items()) if (!b[k].contains(n) || !same(x, b[k][n])) return k + "." + n + ": " + x.dump() + " / " + (b[k].contains(n) ? b[k][n].dump() : "missing");
      return k + ": " + a[k].dump().substr(0, 160) + " / " + b[k].dump().substr(0, 160);
    }
  return {};
}

// The velocity curve is one setting for the whole plug-in: a preset may set it, one that says nothing keeps it.
json withoutVelocity(json doc) {
  for (const char* k : {"velocityCurve", "velocityDeadMin", "velocityDeadMax", "velocityEnabled", "modWheelEnabled"}) doc.erase(k);
  return doc;
}

// Everything the source preset states must be found in what the plug-in saves back.
void covers(const std::string& who, const json& source, const json& saved) {
  static const std::set<std::string> text{"name", "category", "author", "filename", "format", "version", "instrument", "description", "descriptionPl", "tags"};
  for (const auto& [key, value] : source.items()) {
    if (text.count(key) || value.empty()) continue;
    if (!saved.contains(key)) { fail(who + ": '" + key + "' is lost"); continue; }
    const json& got = saved[key];
    if (key == "params" || key == "channelFx" || key == "drumPattern") {
      for (const auto& [k, v] : value.items()) {
        if (k == "seqPlaying" || k == "dawSync") continue;
        // LINK is on unless a preset turns it off, and then both sides take the right time. Older presets state two
        // different times without it: open decision, see the author's queue.
        if (k == "delayTimeL" && !value.contains("delayLink") && value.contains("delayTimeR") && !same(v, value["delayTimeR"])) { ++linkedDelays; continue; }
        if (!got.contains(k) || !same(v, got[k])) fail(who + ": " + key + "." + k + " " + v.dump() + " became " + (got.contains(k) ? got[k].dump() : "nothing"));
      }
    } else if (key == "modLfos" || key == "modEnvs" || key == "macros" || key == "modRoutes") {
      if (value.size() != got.size()) { fail(who + ": " + key + " " + std::to_string(value.size()) + " became " + std::to_string(got.size())); continue; }
      for (size_t i = 0; i < value.size(); ++i)
        for (const auto& [k, v] : value[i].items()) {
          if (k == "target" && v.get<std::string>().find('.') == std::string::npos) continue;
          if (!got[i].contains(k) ? !(k == "curve" && v == "lin") : !same(v, got[i][k])) fail(who + ": " + key + "[" + std::to_string(i) + "]." + k + " changed");
        }
    }
  }
}
}  // namespace

// A released West 259 note must end below the drone zone of LPG OFFSET; it used to hum on for up to a minute.
void releasedNotesEnd(const json& list) {
  for (json preset : list) {
    double top = preset["params"].value("lpgOffset", 0.0);
    for (const auto& r : preset.value("modRoutes", json::array()))
      if (r.value("target", "") == "wc259.lpgOffset") top = std::max(top, r.value("max", 0.0));
    if (top >= 0.35) continue;
    preset["channelFx"] = {{"reverbEnabled", false}, {"delayEnabled", false}};
    Rig rig;
    rig.model->setActiveInstrument("wc259");
    rig.model->loadPresetFromJson("wc259", preset.dump());
    rig.model->noteOn(48, 0.9, "wc259");
    float l[512], r[512];
    float* left[] = {l};
    float* right[] = {r};
    double middle = 0, end = 0;
    for (int b = 0; b < 1500; ++b) { // 1 s held, 15 s released
      if (b == 94) rig.model->noteOff(48, "wc259");
      std::fill(l, l + 512, 0.f);
      std::fill(r, r + 512, 0.f);
      rig.dsp.processMultiBus(left, right, 1, 512, 48000.0);
      if (b > 800 && b < 850) for (float v : l) middle = std::max(middle, std::abs(double(v)));
      if (b >= 1450) for (float v : l) end = std::max(end, std::abs(double(v)));
    }
    if (end > 3e-4 && end > middle * 0.5) fail("wc259 / " + preset.value("name", "?") + ": does not fade after release, " + std::to_string(middle) + " then " + std::to_string(end)); // a long decay is fine
  }
}

// A West 259 patch meant for melodies keeps its pitch: no slow FM, no random or looping pitch, and a modulator that follows the key.
void playablePitch(const json& list) {
  const std::set<std::string> asJudged{"Broken Music Box", "Rusted Bell Clusters", "Thru-Zero Choir Vowel"}; // the author likes these as they are
  for (const json& preset : list) {
    const std::string name = preset.value("name", "?");
    if (preset.value("category", "") == "SFX & Perc" || asJudged.count(name)) continue;
    const json& p = preset["params"];
    const std::string mode = p.value("modMode", "track");
    const double fm = p.value("fmIndex", 0.0) + std::max(0.0, p.value("f2ToFm", 0.0)) * 0.75;
    if (mode != "track" && fm > 0.002) fail("wc259 / " + name + ": FM from a modulator that does not follow the key");
    if (p.value("rndRate", 0.0) > 0.001 && std::abs(p.value("rndToPitch", 0.0)) * 7.0 > 0.15) fail("wc259 / " + name + ": random pitch");
    if (p.value("f2Loop", false) && std::abs(p.value("f2ToPitch", 0.0)) * 12.0 > 0.3) fail("wc259 / " + name + ": looping pitch");
    const double coarse = p.value("modCoarse", 0.0);
    if (mode == "track" && fm > 0.06 && coarse > 0 && coarse < 5) fail("wc259 / " + name + ": MOD COARSE counts semitones, not a ratio");
  }
}

// Each LM-V revision survives a preset and a project. A fresh instrument is Hardware Matched, old files without the key are not.
static void lmvRevisions() {
  const auto of = [](const json& preset) { return preset.value("params", json::object()).value("revision", std::string()); };
  const auto engineHas = [](Rig& rig, const std::string& revision) {
    return json::parse(rig.dsp.exportStateJson())["instruments"]["leandrum"].value("revision", std::string()) == revision;
  };
  {
    auto fresh = std::make_unique<Rig>();
    if (of(fresh->save("leandrum")) != "lmv_matched" || !engineHas(*fresh, "lmv_matched")) fail("a fresh LM-V is not Hardware Matched");
  }
  for (const auto& [stored, expected] : std::vector<std::pair<std::string, std::string>>{
           {"lmv_35khz", "lmv_35khz"}, {"lmv1_28khz", "lmv1_28khz"}, {"lmv_matched", "lmv_matched"}, {"", "lmv_35khz"}}) {
    json params = json::object();
    if (!stored.empty()) params["revision"] = stored;
    else params["bpm"] = 100;
    auto rig = std::make_unique<Rig>();
    if (!rig->model->loadPresetFromJson("leandrum", json{{"params", params}}.dump()) || of(rig->save("leandrum")) != expected || !engineHas(*rig, expected))
      fail("LM-V revision does not survive a preset");

    auto source = std::make_unique<Rig>(), window = std::make_unique<Rig>(), engine = std::make_unique<Rig>();
    json project = json::parse(source->model->exportStateJson()), state = json::parse(source->dsp.exportStateJson());
    for (json* file : {&project, &state}) {
      if (stored.empty()) (*file)["instruments"]["leandrum"].erase("revision");
      else (*file)["instruments"]["leandrum"]["revision"] = stored;
    }
    if (!window->model->importStateJson(project.dump()) || of(window->save("leandrum")) != expected) fail("LM-V project, window, " + stored);
    if (!engine->dsp.importStateJson(state.dump()) || !engineHas(*engine, expected)) fail("LM-V project, engine, " + stored);
  }
}

// Each HEX-V revision survives a preset and a project; a save from before the default changed keeps the earlier sound.
static void hexvRevisions() {
  const auto of = [](const json& preset) { return preset.value("params", json::object()).value("revision", std::string()); };
  const auto engineHas = [](Rig& rig, const std::string& revision) {
    const json state = json::parse(rig.dsp.exportStateJson());
    return state["instruments"]["vdsv"].value("revision", std::string()) == revision;
  };
  {
    auto fresh = std::make_unique<Rig>();
    if (of(fresh->save("vdsv")) != "vdsv_1981" || !engineHas(*fresh, "vdsv_1981")) fail("a fresh HEX-V is not on VibeVolt Take 1");
  }
  // stored value (empty: no key) -> what must come back
  for (const auto& [stored, expected] : std::vector<std::pair<std::string, std::string>>{
           {"vdsv_1981", "vdsv_1981"}, {"vds7_mod", "vds7_mod"}, {"vdsv_1981b", "vdsv_1981b"}, {"", "vdsv_1981"}, {"vds5_1981", "vdsv_1981"}}) {
    const std::string what = stored.empty() ? "no revision" : stored;
    json params = json::object();
    if (!stored.empty()) params["revision"] = stored;
    else params["bpm"] = 100;
    auto rig = std::make_unique<Rig>();
    if (!rig->model->loadPresetFromJson("vdsv", json{{"params", params}}.dump()) || of(rig->save("vdsv")) != expected || !engineHas(*rig, expected))
      fail("HEX-V preset with " + what);

    // A project as it was written then, loaded by the window and by the engine.
    auto source = std::make_unique<Rig>(), window = std::make_unique<Rig>(), engine = std::make_unique<Rig>();
    json project = json::parse(source->model->exportStateJson());
    if (stored.empty()) project["instruments"]["vdsv"].erase("revision");
    else project["instruments"]["vdsv"]["revision"] = stored;
    if (!window->model->importStateJson(project.dump()) || of(window->save("vdsv")) != expected) fail("HEX-V project, window, " + what);
    json state = json::parse(source->dsp.exportStateJson());
    if (stored.empty()) state["instruments"]["vdsv"].erase("revision");
    else state["instruments"]["vdsv"]["revision"] = stored;
    if (!engine->dsp.importStateJson(state.dump()) || !engineHas(*engine, expected)) fail("HEX-V project, engine, " + what);
  }
}

int testPresetRoundTrip() {
  const json bank = json::parse(std::string(reinterpret_cast<const char*>(Assets::FACTORY_PRESETS_JSON_BYTES), Assets::FACTORY_PRESETS_JSON_SIZE));
  // Uses every field a modulation preset can have, with no value left at its default.
  const std::string full = R"({"params":{},"modWheelEnabled":true,"velocityEnabled":true,"velocityCurve":3,"velocityDeadMin":0.1,"velocityDeadMax":0.8,
    "macros":[{"id":3,"name":"ALPHA","value":0.23,"visible":true,"enabled":false}],
    "modLfos":[{"id":2,"name":"L2","visible":true,"enabled":false,"rate":0.91,"audioRate":true,"sync":true,"shape":"bounce","depth":0.31,"phaseOffset":0.42,"retrigger":true,"bipolar":false},
               {"id":5,"name":"L5","visible":true,"enabled":true,"rate":0.13,"audioRate":false,"sync":true,"shape":"euclid5","depth":0.77,"phaseOffset":0.12,"retrigger":true,"bipolar":false}],
    "modEnvs":[{"id":4,"name":"E4","visible":true,"enabled":false,"trigger":"transient","attack":0.11,"decay":0.72,"sustain":0.93,"release":0.64,"depth":0.35,"sensitivity":0.86,"smoothing":0.47}],
    "modRoutes":[{"source":"lfo2","target":"INST.masterVol","min":0.2,"max":0.7,"depth":0.4,"bipolar":true,"curve":"exp"},
                 {"source":"lfo5","target":"mod.lfo2.rate","min":0.1,"max":0.6,"depth":-0.5,"bipolar":false,"curve":"log"},
                 {"source":"env4","target":"mod.lfo5.depth","min":0.3,"max":0.9,"depth":0.6,"bipolar":false},
                 {"source":"macro3","target":"fx.INST.reverbMix","min":0.0,"max":0.5,"depth":1.0,"bipolar":true},
                 {"source":"velocity","target":"mod.env4.attack","min":0.0,"max":0.5,"depth":1.0,"bipolar":false}]})";

  std::set<std::string> known;
  int count = 0;
  for (const auto& [inst, list] : bank.items()) {
    std::string dirt = full;
    for (size_t at; (at = dirt.find("INST")) != std::string::npos;) dirt.replace(at, 4, inst);
    if (inst == "vuno106") dirt.replace(dirt.find("masterVol"), 9, "vcaLevel");
    auto clean = std::make_unique<Rig>();
    auto used = std::make_unique<Rig>();
    if (known.empty()) for (const auto& p : clean->model->allParams()) known.insert(p.canonicalId);
    json start = clean->save(inst);
    if (!used->model->loadPresetFromJson(inst, dirt)) fail(inst + ": the full modulation preset does not load");
    covers(inst + " / full", settled(json::parse(dirt)), settled(used->save(inst)));

    for (const auto& preset : list) {
      ++count;
      const std::string who = inst + " / " + preset.value("name", "?");
      if (!clean->model->loadPresetFromJson(inst, preset.dump())) { fail(who + ": does not load"); continue; }
      const json stored = clean->save(inst), first = settled(stored);
      json source = preset;
      ::VibeVolt::Aliases::normalizePresetJson(source);
      covers(who, settled(source), first);
      // The same preset after a completely different one.
      used->model->loadPresetFromJson(inst, dirt);
      used->model->loadPresetFromJson(inst, preset.dump());
      if (const auto d = difference(withoutVelocity(first), withoutVelocity(settled(used->save(inst)))); !d.empty()) fail(who + ": the previous preset leaks, " + d);
      // Saved and loaded again.
      used->model->loadPresetFromJson(inst, dirt);
      used->model->loadPresetFromJson(inst, stored.dump());
      if (const auto d = difference(first, settled(used->save(inst))); !d.empty()) fail(who + ": changed by save and load, " + d);
      // Routes must lead somewhere.
      for (const auto& r : source.value("modRoutes", json::array())) {
        std::string target = r.value("target", "");
        if (target.find('.') == std::string::npos) target = inst + "." + target;
        if (!known.count(target) && !target.starts_with("mod.") && !target.ends_with(".voiceAmp")) fail(who + ": unknown target " + target);
        if (r.value("depth", 0.0) == 0.0 || r.value("min", 0.0) >= r.value("max", 1.0)) fail(who + ": dead route to " + target);
      }
    }
    // A whole project with this instrument: the window and the engine must both restore it.
    used->model->loadPresetFromJson(inst, dirt);
    auto copy = std::make_unique<Rig>();
    const std::string project = used->model->exportStateJson();
    if (!copy->model->importStateJson(project)) fail(inst + ": project does not load");
    if (const auto d = difference(settled(used->save(inst)), settled(copy->save(inst))); !d.empty()) fail(inst + ": project, " + d);
    copy = std::make_unique<Rig>();
    const json engine = json::parse(used->dsp.exportStateJson());
    copy->dsp.importStateJson(engine.dump());
    const json again = json::parse(copy->dsp.exportStateJson());
    for (const char* key : {"modLfos", "modEnvs", "macros", "modRoutes"})
      if (!engine.contains(key) || !again.contains(key) || !same(engine[key], again[key])) fail(inst + ": engine state, " + key);
  }
  hexvRevisions();
  lmvRevisions();
  releasedNotesEnd(bank["wc259"]);
  playablePitch(bank["wc259"]);
  std::printf("%d presets, %d problems, %d with a linked stereo delay\n", count, failures, linkedDelays);
  return failures ? 1 : 0;
}
