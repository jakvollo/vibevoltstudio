// Colour tag button next to the preset selector: one click toggles the colour used last, right click opens
// the eight swatches. It edits the same tags as the preset browser.
#include "UiApp.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>

namespace VibeVolt::Ui {
namespace {
constexpr uint32_t kColors[8] = {0xFFEF4444u, 0xFFF97316u, 0xFFEAB308u, 0xFF22C55Eu,
                                 0xFF06B6D4u, 0xFF3B82F6u, 0xFF8B5CF6u, 0xFF94A3B8u};
const char* const kNamesEn[8] = {"red", "orange", "yellow", "green", "cyan", "blue", "violet", "grey"};
const char* const kNamesPl[8] = {"czerwony", "pomarańczowy", "żółty", "zielony", "turkusowy", "niebieski", "fioletowy", "szary"};
}  // namespace

// userconfig.json holds the only copy of the tags and every open instance writes it, so read it again before
// each save. Otherwise an instance with an old or empty list would erase the tags made elsewhere.
void UiApp::loadPresetTags() {
  UserConfig disk;
  const auto& path = userConfig_.lastPath();
  if (path.empty() ? disk.load() : disk.loadFrom(path)) userConfig_.data().presetTagsJson = disk.data().presetTagsJson;
  try {
    const auto parsed = nlohmann::json::parse(userConfig_.data().presetTagsJson);
    std::unordered_map<std::string, std::vector<uint8_t>> overrides;
    for (auto it = parsed.begin(); it != parsed.end(); ++it) {
      if (!it.value().is_array()) continue;
      auto& tags = overrides[it.key()];
      for (const auto& t : it.value()) {
        if (t.is_number_integer()) tags.push_back(static_cast<uint8_t>(std::clamp(t.get<int>(), 0, 7)));
      }
    }
    model_.setPresetTagOverrides(overrides);
  } catch (...) {
  }
}

void UiApp::togglePresetTagAndSave(const std::string& inst, int presetIndex, int color) {
  loadPresetTags();
  model_.togglePresetTag(inst, presetIndex, color);
  userConfig_.data().presetTagsJson = model_.presetTagOverridesJson();
  writeUserConfig();
  dirty_ = true;
}

void UiApp::toggleActivePresetTag(int color) {
  const std::string inst = model_.activeInstrumentId();
  userConfig_.data().quickTagColor = color;
  togglePresetTagAndSave(inst, model_.activePresetIndex(inst), color);
}

void UiApp::renderQuickTagButton(BLContext& ctx, const ResolvedTheme& rt, const RectF& r) {
  const std::string inst = model_.activeInstrumentId();
  const auto tags = model_.effectivePresetTags(inst, model_.activePresetIndex(inst));
  const int last = std::clamp(userConfig_.data().quickTagColor, 0, 7);
  const bool hov = isHovered("strip.tag");
  quickTagAnchor_ = r;

  // Untagged: hollow ring. Tagged: a disc split into one slice per colour.
  const double cx = r.cx(), cy = r.cy(), rad = 6.0;
  if (tags.empty()) {
    ctx.set_stroke_style(BLRgba32(hov ? kColors[last] : rt.colors.dim));
    ctx.set_stroke_width(1.6);
    ctx.stroke_circle(cx, cy, rad - 0.5);
  } else {
    const double step = 6.283185307179586 / static_cast<double>(tags.size());
    for (size_t i = 0; i < tags.size(); ++i) {
      const BLRgba32 c(kColors[tags[i] & 7]);
      if (tags.size() == 1) ctx.fill_circle(BLCircle(cx, cy, rad), c);
      else ctx.fill_pie(BLArc(cx, cy, rad, rad, -1.5707963267948966 + step * i, step), c);
    }
    ctx.set_stroke_style(BLRgba32(hov ? 0xFFFFFFFFu : 0x88000000u));
    ctx.set_stroke_width(1.0);
    ctx.stroke_circle(cx, cy, rad);
  }

  drawMenuDots(ctx, rt, r.right() - 1.0, cy, rt.colors.dim);
  registerCustomHit(r, "strip.tag", tr("Colour tag", "Kolor presetu"),
                    std::string(tr("LMB: add / remove ", "LPM: nadaj / zdejmij kolor ")) +
                        tr(kNamesEn[last], kNamesPl[last]) + std::string(tr(" · RMB: pick a colour", " · PPM: wybierz kolor")),
                    [this, last](double, double, int btn, Modifiers) {
                      if (btn == 0) toggleActivePresetTag(last);
                      else if (btn == 1) { quickTagOpen_ = true; dirty_ = true; }
                    });
}

void UiApp::renderQuickTagPopup(BLContext& ctx, const ResolvedTheme& rt) {
  if (!quickTagOpen_) return;
  const std::string inst = model_.activeInstrumentId();
  const auto tags = model_.effectivePresetTags(inst, model_.activePresetIndex(inst));
  const RectF pop{quickTagAnchor_.cx() - 100.0, quickTagAnchor_.bottom() + 4.0, 200.0, 30.0};
  ctx.fill_round_rect(BLRoundRect(pop.x, pop.y, pop.w, pop.h, 6.0), BLRgba32(0xF20E121Au));
  ctx.set_stroke_style(BLRgba32(rt.colors.accent));
  ctx.set_stroke_width(1.0);
  ctx.stroke_round_rect(pop.x + 0.5, pop.y + 0.5, pop.w - 1.0, pop.h - 1.0, 6.0);
  registerCustomHit(pop, "ov.qt.bg", "", "", [](double, double, int, Modifiers) {});
  for (int c = 0; c < 8; ++c) {
    const RectF cell{pop.x + 4.0 + c * 24.0, pop.y + 3.0, 24.0, 24.0};
    const std::string id = "ov.qt." + std::to_string(c);
    const bool on = std::find(tags.begin(), tags.end(), static_cast<uint8_t>(c)) != tags.end();
    const double rad = on || isHovered(id) ? 8.0 : 6.5;
    ctx.fill_circle(BLCircle(cell.cx(), cell.cy(), rad), BLRgba32(kColors[c]));
    if (on) {
      ctx.set_stroke_style(BLRgba32(0xFFFFFFFFu));
      ctx.set_stroke_width(1.8);
      ctx.stroke_circle(cell.cx(), cell.cy(), rad);
    }
    registerCustomHit(cell, id, tr(kNamesEn[c], kNamesPl[c]), "", [this, c](double, double, int btn, Modifiers) {
      if (btn == 0 || btn == 1) toggleActivePresetTag(c);
    });
  }
}

}  // namespace VibeVolt::Ui
