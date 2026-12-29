#pragma once
// CHK view: pick a choke group above the step row, see which pads belong to it (the rest is shaded)
// and click pads to add or remove them. Shared by all four drum machines.
#include "../UiApp.h"

namespace VibeVolt::Ui::ChokeView {

inline constexpr uint32_t kColors[4] = {0xFF38BDF8u, 0xFFF59E0Bu, 0xFF22C55Eu, 0xFFA855F7u};

inline std::string key(const std::string& inst, const std::string& pad) {
  return pad + (inst == "vdsv" ? "ExtChoke" : "Choke");
}

inline std::string groupOf(UiApp& app, const std::string& inst, const std::string& pad) {
  return app.model().getStr(inst, key(inst, pad), "off");
}

// Returns true when the view is open, i.e. the pad click was used up here.
inline bool click(UiApp& app, const std::string& inst, const std::string& pad) {
  const int group = app.chokeView(inst);
  if (!group) return false;
  const std::string id = "g" + std::to_string(group);
  app.model().setInstrumentParam(inst, key(inst, pad), Dsp::ParamVal::fromString(groupOf(app, inst, pad) == id ? "off" : id));
  app.markDirty();
  return true;
}

// Draw over a pad (or its whole column): members get the group colour as a frame, the rest is shaded.
inline void mark(UiApp& app, BLContext& ctx, const std::string& inst, const std::string& pad, const BLPath& shape) {
  const int group = app.chokeView(inst);
  if (!group) return;
  if (!pad.empty() && groupOf(app, inst, pad) == "g" + std::to_string(group)) {
    ctx.set_stroke_style(BLRgba32(kColors[group - 1]));
    ctx.set_stroke_width(2.4);
    ctx.stroke_path(shape);
  } else {
    ctx.set_fill_style(BLRgba32(0xB4000000u));
    ctx.fill_path(shape);
  }
}

inline void mark(UiApp& app, BLContext& ctx, const std::string& inst, const std::string& pad, const RectF& r) {
  if (!app.chokeView(inst)) return;
  BLPath p;
  p.add_round_rect(BLRoundRect(r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0, 4.0));
  mark(app, ctx, inst, pad, p);
}

}  // namespace VibeVolt::Ui::ChokeView
