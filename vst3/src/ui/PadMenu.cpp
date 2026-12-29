// The right-click panel of one HEX-V pad: random sound, note, choke group, card, EXTENDED and name at a glance.
// Opens from the big pads, the tabs of the EXTENDED view and the buttons next to the sequencer.
#include "UiApp.h"
#include "Skin.h"
#include "Widgets.h"
#include "panels/ChokeView.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace VibeVolt::Ui {
namespace {
constexpr double kPanelW = 344.0, kPanelH = 314.0;

void dice(BLContext& ctx, const ResolvedTheme& rt, double cx, double cy, uint32_t face, uint32_t pip) {
  const bool pixels = rt.pixelNearestFilter || rt.panelStyle == PanelStyle::Nova;
  cx = std::round(cx);
  cy = std::round(cy);
  if (pixels) {
    ctx.fill_rect(BLRect(cx - 8.0, cy - 10.0, 16.0, 20.0), BLRgba32(face));
    ctx.fill_rect(BLRect(cx - 10.0, cy - 8.0, 20.0, 16.0), BLRgba32(face));
  } else {
    ctx.fill_round_rect(BLRoundRect(cx - 10.0, cy - 10.0, 20.0, 20.0, 4.5), BLRgba32(face));
  }
  constexpr double at[5][2] = {{-5, -5}, {5, -5}, {0, 0}, {-5, 5}, {5, 5}};
  for (const auto& p : at) {
    if (pixels) ctx.fill_rect(BLRect(cx + p[0] - 1.0, cy + p[1] - 1.0, 3.0, 3.0), BLRgba32(pip));
    else ctx.fill_circle(cx + p[0], cy + p[1], 1.9, BLRgba32(pip));
  }
}
}  // namespace

void UiApp::openVdsVPadMenu(const RectF& anchor, const std::string& padId) {
  drumEditAccent("vdsv") = false;
  drumEditVoice("vdsv") = padId;
  padMenuId_ = padId;
  padMenuAnchor_ = anchor;
  dropdownOpen_ = contextMenuOpen_ = quickTagOpen_ = false;
  hoveredId_.clear();
  hoveredTipTitle_.clear();
  hoveredTipDetail_.clear();
  dirty_ = true;
}

// Adds that panel and its three dots to the button registered last.
void UiApp::addVdsVPadMenu(BLContext& ctx, const ResolvedTheme& rt, const std::string& padId, bool lit) {
  HitItem& hit = hits_.back();
  const RectF& b = hit.rect;
  const bool tight = b.w < 44.0;  // no room beside the name: dots under it
  drawMenuDots(ctx, rt, tight ? b.cx() : b.right() - 3.5, tight ? b.bottom() - 3.4 : b.cy(), lit ? 0xFF0B0D10u : rt.colors.dim, tight);
  hit.tipDetail += (hit.tipDetail.empty() ? "" : " · ") + std::string(tr("RMB: randomize, Choke, MIDI, options", "PPM: losuj, Choke, MIDI, opcje"));
  hit.onDown = [this, padId, anchor = hit.rect, click = std::move(hit.onDown)](double x, double y, int btn, Modifiers mods) {
    if (btn == 1) openVdsVPadMenu(anchor, padId);
    else if (click) click(x, y, btn, mods);
  };
}

void UiApp::renderPadMenu(BLContext& ctx, const ResolvedTheme& rt) {
  if (padMenuId_.empty()) return;
  const auto pads = model_.vdsvActivePads();
  const auto found = std::find_if(pads.begin(), pads.end(), [&](const auto& p) { return p.id == padMenuId_; });
  if (found == pads.end() || model_.activeInstrumentId() != "vdsv" || overlay_ != OverlayKind::None) {
    padMenuId_.clear();
    return;
  }
  const StudioModel::VdsVPadUiInfo pad = *found;
  const std::string pid = pad.id;

  // Beside a big pad; below or above a small button.
  const RectF& a = padMenuAnchor_;
  const double top = 66.0, low = kDesignH - currentDockHeight() - 6.0 - kPanelH;
  RectF r{0, 0, kPanelW, kPanelH};
  if (a.w > 76.0) {
    r.x = a.right() + 8.0 + kPanelW < kDesignW - 8.0 ? a.right() + 8.0 : a.x - 8.0 - kPanelW;
    r.y = a.cy() - kPanelH * 0.5;
  } else {
    r.x = a.x;
    r.y = a.bottom() + 6.0 <= low ? a.bottom() + 6.0 : a.y - 6.0 - kPanelH;
  }
  r.x = std::round(std::clamp(r.x, 8.0, kDesignW - 8.0 - kPanelW));
  r.y = std::round(std::clamp(r.y, top, low));

  padMenuRect_ = r;

  const bool pixels = rt.pixelNearestFilter || rt.panelStyle == PanelStyle::Nova;
  const double round = pixels || rt.panelStyle == PanelStyle::PixelBios || rt.panelStyle == PanelStyle::Plotter ? 0.0 : 7.0;
  ctx.fill_round_rect(BLRoundRect(r.x + 3.0, r.y + 5.0, r.w, r.h, round), BLRgba32(0x90000000u));
  ctx.fill_round_rect(BLRoundRect(r.x, r.y, r.w, r.h, round), BLRgba32(0xFF000000u | ThemeEngine::blendColor(rt.colors.sectionBg, 0xFF05070Au, 0.35f)));
  ctx.set_stroke_width(pixels ? 2.0 : 1.4);
  ctx.stroke_round_rect(BLRoundRect(r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0, round), BLRgba32(pad.color));
  registerCustomHit(r, "ov.pad.bg", "", "", [](double, double, int, Modifiers) {});

  const RectF in{r.x + 12.0, r.y + 10.0, r.w - 24.0, r.h - 20.0};
  double y = in.y;
  auto button = [&](const RectF& b, const std::string& id, const std::string& text, bool on, uint32_t color,
                    const std::string& tip, std::function<void()> act, float size = 8.4f) {
    drawAndRegisterActionButton(ctx, rt, b, "ov.pad." + id, text, on, color, tip, "", [this, act = std::move(act)]() { act(); dirty_ = true; }, size, true);
  };
  auto caption = [&](const char* text, double cy) {
    drawText(ctx, themes_.makeMonoFont(8.0f, true), text, in.x, cy, 74.0, rt.colors.dim, TextAlign::Left);
  };
  auto edit = [this](auto change) { return [this, change]() { pushUndoSnapshot(); change(); }; };

  // Title: the pad itself, its name and note.
  BLPath hex;
  for (int i = 0; i < 6; ++i) {
    const double t = (i * 60.0 - 90.0) * 0.017453292519943295;
    const double hx = in.x + 9.0 + 9.0 * std::cos(t), hy = y + 9.0 + 9.0 * std::sin(t);
    i ? hex.line_to(hx, hy) : hex.move_to(hx, hy);
  }
  hex.close();
  ctx.fill_path(hex, BLRgba32(pad.color));
  drawText(ctx, themes_.makeSansFont(12.0f, true), pad.name, in.x + 26.0, y + 9.0, 170.0, rt.colors.text, TextAlign::Left);
  button({in.right() - 22.0, y - 1.0, 22.0, 20.0}, "close", "X", false, rt.colors.dim, tr("Close (Esc)", "Zamknij (Esc)"), [this]() { padMenuId_.clear(); });
  y += 28.0;

  // Random sound first: the panel stays open, so the dice can be thrown again and again.
  const RectF rnd{in.x, y, 206.0, 42.0};
  button(rnd, "rnd", "", false, pad.color, tr("New random sound for this pad only (Ctrl+Z undoes)", "Nowe losowe brzmienie tylko tego pada (Ctrl+Z cofa)"),
         edit([this, pid]() {
           model_.randomizeVdsVPad(pid);
           model_.triggerDrumPad("vdsv", pid, 1.0);
         }));
  dice(ctx, rt, rnd.x + 26.0, rnd.cy(), pad.color, 0xFF0B0D10u);
  drawText(ctx, themes_.makeSansFont(11.5f, true), tr("RANDOMIZE PAD", "LOSUJ PAD"), rnd.x + 46.0, rnd.cy(), rnd.w - 52.0, rt.colors.text, TextAlign::Left);
  button({rnd.right() + 6.0, y, in.right() - rnd.right() - 6.0, 42.0}, "hit", tr("HIT", "UDERZ"), false, pad.color, tr("Play this pad", "Zagraj ten pad"),
         [this, pid]() { model_.triggerDrumPad("vdsv", pid, 1.0); }, 10.0f);
  y += 52.0;

  const double cx0 = in.x + 78.0, cw = in.right() - cx0, bh = 24.0, step = 32.0;
  caption(tr("MIDI NOTE", "NUTA MIDI"), y + bh * 0.5);
  const bool learning = vdsvMidiLearnPad_ == pid;
  auto note = [&](int d) { return edit([this, pid, n = std::clamp(pad.midiNote + d, 0, 127)]() { model_.setVdsVPadMidiNote(pid, n); }); };
  button({cx0, y, 34.0, bh}, "down", "-", false, pad.color, tr("One semitone down", "Pół tonu w dół"), note(-1), 11.0f);
  drawText(ctx, themes_.makeMonoFont(11.0f, true), midiNoteToLabel(pad.midiNote), cx0 + 62.0, y + bh * 0.5, 52.0, rt.colors.text, TextAlign::Center);
  button({cx0 + 90.0, y, 34.0, bh}, "up", "+", false, pad.color, tr("One semitone up", "Pół tonu w górę"), note(1), 11.0f);
  button({cx0 + 130.0, y, cw - 130.0, bh}, "learn", learning ? tr("PRESS A KEY...", "NACIŚNIJ KLAWISZ") : "MIDI LEARN", learning, 0xFFF59E0Bu,
         tr("Click, then press a MIDI key or a key on the screen", "Kliknij, potem naciśnij klawisz MIDI albo klawisz na ekranie"), [this, pid]() { armVdsVMidiLearn(pid); });
  y += step;

  caption("CHOKE", y + bh * 0.5);
  constexpr std::array<const char*, 5> groups = {"off", "g1", "g2", "g3", "g4"};
  const double gw = (cw - 16.0) / 5.0;
  for (int i = 0; i < 5; ++i)
    button({cx0 + i * (gw + 4.0), y, gw, bh}, std::string("choke.") + groups[static_cast<size_t>(i)], i ? "CHK" + std::to_string(i) : "OFF", pad.choke == groups[static_cast<size_t>(i)],
           i ? ChokeView::kColors[i - 1] : 0xFF94A3B8u, tr("Pads of one group cut each other off (4 ms fade)", "Pady z jednej grupy ucinają się nawzajem (zanik 4 ms)"),
           edit([this, pid, g = std::string(groups[static_cast<size_t>(i)])]() { model_.setInstrumentParam("vdsv", pid + "ExtChoke", Dsp::ParamVal::fromString(g)); }), 7.8f);
  y += step;

  caption(tr("CARD", "KARTA"), y + bh * 0.5);
  const double half = (cw - 4.0) * 0.5;
  for (const bool metal : {false, true})
    button({cx0 + (metal ? half + 4.0 : 0.0), y, half, bh}, metal ? "metal" : "drum", metal ? "CYMBAL" : "DRUM", pad.isMetal == metal, pad.color,
           metal ? tr("Metal card: hats and cymbals", "Karta metalowa: hi-haty i talerze") : tr("Drum card: kick, snare and toms", "Karta bębna: stopa, werbel i tomy"),
           edit([this, pid, metal]() { model_.setVdsVPadMeta(pid, nullptr, nullptr, &metal); }));
  y += step;

  caption("EXTENDED", y + bh * 0.5);
  const double third = (cw - 8.0) / 3.0;
  for (const bool on : {false, true})
    button({cx0 + (on ? third + 4.0 : 0.0), y, third, bh}, on ? "ext.on" : "ext.off", on ? "ON" : "OFF", pad.extOn == on, on ? 0xFF38BDF8u : 0xFF94A3B8u,
           on ? tr("Extended engine for this pad", "Silnik rozszerzony dla tego pada") : tr("Classic circuit only", "Tylko klasyczny układ"),
           edit([this, pid, on]() { model_.setInstrumentParam("vdsv", pid + "ExtOn", Dsp::ParamVal::fromBool(on)); }));
  button({cx0 + 2.0 * (third + 4.0), y, third, bh}, "ext.open", tr("OPEN >", "OTWÓRZ >"), false, 0xFF38BDF8u, tr("Open the EXTENDED view", "Otwórz widok EXTENDED"),
         [this]() { vdsvExtendedView_ = true; padMenuId_.clear(); });
  y += step;

  caption(tr("NAME", "NAZWA"), y + bh * 0.5);
  constexpr std::array<const char*, 12> names = {"KICK", "SNARE", "TOM", "CLAP", "RIM", "PERC", "CH", "OH", "CRASH", "RIDE", "CHINA", "SPLASH"};
  constexpr std::array<double, 7> column = {0.0, 0.14, 0.31, 0.485, 0.63, 0.80, 1.0};  // SPLASH needs more room than CH
  for (int i = 0; i < 12; ++i) {
    const std::string name = names[static_cast<size_t>(i)];
    const double left = column[static_cast<size_t>(i % 6)] * (cw + 3.0), right = column[static_cast<size_t>(i % 6) + 1] * (cw + 3.0) - 3.0;
    button({cx0 + left, y + (i / 6) * 23.0, right - left, 20.0}, "name." + name, name, pad.name == name, pad.color, tr("Rename the pad", "Zmień nazwę pada"),
           edit([this, pid, name]() { model_.setVdsVPadMeta(pid, &name, nullptr, nullptr); }), 6.6f);
  }

  // Rare actions sit at the bottom, away from the dice.
  const double fy = r.bottom() - 10.0 - bh, fw = (in.w - 12.0) / 3.0;
  const bool room = pads.size() < 16, own = pid.size() >= 2 && pid[0] == 'p';
  button({in.x, fy, fw, bh}, "clone", room ? tr("DUPLICATE", "DUPLIKUJ") : "16/16", false, 0xFF22C55Eu, tr("Copy of this pad on the next free note", "Kopia tego pada na następnej wolnej nucie"), [this, pid, room]() {
    if (!room) return;
    pushUndoSnapshot();
    const std::string copy = model_.addVdsVPadClone(pid);
    if (copy.empty()) return;
    drumEditVoice("vdsv") = padMenuId_ = copy;
    model_.triggerDrumPad("vdsv", copy, 1.0);
  });
  button({in.x + fw + 6.0, fy, fw, bh}, "reset", tr("RESET EXTENDED", "RESET EXTENDED"), false, 0xFF94A3B8u, tr("EXTENDED values of this pad back to default", "Wartości EXTENDED tego pada do domyślnych"),
         edit([this, pid]() { model_.resetVdsVPadExtended(pid); }), 7.6f);
  if (own)
    button({in.x + 2.0 * (fw + 6.0), fy, fw, bh}, "remove", tr("REMOVE PAD", "USUŃ PAD"), false, 0xFFEF4444u, tr("Frees the slot and the MIDI note (Ctrl+Z undoes)", "Zwalnia miejsce i nutę MIDI (Ctrl+Z cofa)"), edit([this, pid]() {
             if (model_.removeVdsVPad(pid)) drumEditVoice("vdsv") = "bd";
             padMenuId_.clear();
           }));
}
}  // namespace VibeVolt::Ui
