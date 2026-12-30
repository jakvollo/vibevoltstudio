// Preset colour tags survive a restart, a reinstall and other open instances: tagging one preset or saving
// any setting never drops the tags already stored in userconfig.json.
#include "../src/ui/UiApp.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
using namespace VibeVolt;
using json = nlohmann::json;

int testPresetTags() {
  const auto path = std::filesystem::temp_directory_path() / "vibevolt_preset_tags_test.json";
#ifdef _WIN32
  _putenv_s("VIBEVOLT_CONFIG_PATH", path.string().c_str());
#else
  setenv("VIBEVOLT_CONFIG_PATH", path.string().c_str(), 1);
#endif
  int failed = 0;
  auto check = [&](bool ok, const char* what) { std::printf("%s: %s\n", ok ? "ok" : "FAIL", what); failed += !ok; };
  auto stored = [&] { std::ifstream f(path); return json::parse(f)["presetTags"]; };
  auto start = [] {
    auto app = std::make_unique<Ui::UiApp>(nullptr);
    app->model().setActiveInstrument("shlol");
    return app;
  };
  std::filesystem::remove(path);
  const std::string active = [&] {
    auto app = start();
    return "shlol|" + app->model().presetsFor("shlol").at(size_t(app->model().activePresetIndex("shlol"))).name;
  }();
  const json old = {{"modelv|Kept A", {1}}, {"xd7|Kept B", {2, 5}}, {active, {3}}};
  { std::ofstream(path) << json{{"version", 1}, {"presetTags", old}}.dump(); }

  auto a = start();
  const auto shown = a->model().effectivePresetTags("shlol", a->model().activePresetIndex("shlol"));
  check(shown.size() == 1 && shown[0] == 3, "saved colour is shown right after start");
  a->toggleActivePresetTag(4);  // no preset browser opened before
  check(stored() == json({{"modelv|Kept A", {1}}, {"xd7|Kept B", {2, 5}}, {active, {3, 4}}}), "first tag after start keeps the others");

  auto b = start();
  a->toggleActivePresetTag(6);
  b->setLanguage(b->language() == Ui::Language::Pl ? Ui::Language::En : Ui::Language::Pl);
  check(stored()[active] == json({3, 4, 6}), "a setting saved in a second instance keeps new tags");
  b->toggleActivePresetTag(3);
  check(stored() == json({{"modelv|Kept A", {1}}, {"xd7|Kept B", {2, 5}}, {active, {4, 6}}}), "removing one colour keeps the rest");
  std::filesystem::remove(path);
  return failed;
}
