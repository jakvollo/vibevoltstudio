#include "QolLinksView.h"
#include "../UiApp.h"
#include "../I18n.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace VibeVolt::Ui {

namespace {
bool sQolViewOpen = false;
} // namespace

bool QolLinksView::isOpen() noexcept { return sQolViewOpen; }
void QolLinksView::setOpen(bool open) noexcept { sQolViewOpen = open; }

bool QolLinksView::renderIfOpen(UiApp& app, BLContext& ctx, const ResolvedTheme& rt, const RectF& pop) {
  if (!sQolViewOpen) return false;

  auto col = [](uint32_t c) { return BLRgba32(c); };
  auto tr = [&app](const char* en, const char* pl) -> std::string {
    return std::string(app.tr(en, pl));
  };

  // Header bar inside Settings modal (matches Settings / Theme Gallery style)
  const RectF hdr{pop.x, pop.y, pop.w, 38.0};
  ctx.set_fill_style(col(ThemeEngine::withAlpha(rt.colors.panel, 255)));
  ctx.fill_round_rect(hdr.x, hdr.y, hdr.w, hdr.h, 8.0);
  ctx.set_stroke_style(col(ThemeEngine::withAlpha(rt.colors.border, 120)));
  ctx.set_stroke_width(1.0);
  ctx.stroke_line(hdr.x + 12.0, hdr.bottom(), hdr.right() - 12.0, hdr.bottom());

  app.drawAndRegisterActionButton(
      ctx, rt, {pop.x + 12.0, pop.y + 8.0, 74.0, 22.0}, "set.qol.back",
      tr("← BACK", "← WRÓĆ"), false, rt.colors.dim,
      tr("Back to Settings", "Powrót do Ustawień"), "",
      [&app]() {
        sQolViewOpen = false;
        app.markDirty();
      },
      8.2f, true);

  // Title
  {
    const BLFont font = app.themes().makeSansFont(12.0f, true);
    const std::string title = tr("DAW QoL LINKS (MIDI / AUTOMATION)", "LINKI QoL DLA DAW (MIDI / AUTOMACJA)");
    ctx.set_fill_style(col(rt.colors.text));
    ctx.fill_utf8_text(BLPoint(pop.x + 98.0, pop.y + 23.0), font, title.c_str(), title.size());
  }

  app.drawAndRegisterActionButton(
      ctx, rt, {pop.right() - 34.0, pop.y + 8.0, 26.0, 22.0}, "set.qol.close",
      "[X]", false, rt.colors.dim, tr("Close", "Zamknij"), "",
      [&app]() {
        sQolViewOpen = false;
        app.setOverlay(OverlayKind::None);
      },
      9.5f, true);

  const double lx = pop.x + 14.0;
  const double lw = pop.w - 28.0;
  double y = hdr.bottom() + 10.0;

  // Instruction strip
  {
    const RectF tipBox{lx, y, lw, 40.0};
    ctx.set_fill_style(col(ThemeEngine::withAlpha(rt.colors.accent, 20)));
    ctx.fill_round_rect(tipBox.x, tipBox.y, tipBox.w, tipBox.h, 5.0);
    ctx.set_stroke_style(col(ThemeEngine::withAlpha(rt.colors.accent, 90)));
    ctx.set_stroke_width(1.0);
    ctx.stroke_round_rect(tipBox.x + 0.5, tipBox.y + 0.5, tipBox.w - 1.0, tipBox.h - 1.0, 5.0);

    const BLFont fMono = app.themes().makeMonoFont(8.4f, false);
    const std::string line1 = tr(
        "Click a button or move a knob, then link the DAW's last tweaked parameter.",
        "Kliknij przycisk lub rusz gałką, potem w DAW przypisz ostatnio ruszony parametr.");
    const std::string line2 = tr(
        "Links work with the plugin window closed too. Only THEME needs it open.",
        "Linki działają też przy zamkniętym oknie wtyczki. Tylko MOTYW wymaga otwartego.");
    ctx.set_fill_style(col(rt.colors.text));
    ctx.fill_utf8_text(BLPoint(tipBox.x + 10.0, tipBox.y + 16.0), fMono, line1.c_str(), line1.size());
    ctx.set_fill_style(col(ThemeEngine::withAlpha(rt.colors.dim, 220)));
    ctx.fill_utf8_text(BLPoint(tipBox.x + 10.0, tipBox.y + 31.0), fMono, line2.c_str(), line2.size());
    y += tipBox.h + 10.0;
  }

  // Grid of link controls: triggers are buttons, the rest are knobs
  struct QolCard {
    const char* canonicalId;
    const char* labelEn;
    const char* labelPl;
    const char* tipEn;
    const char* tipPl;
    uint32_t accent;
  };
  const std::array<QolCard, 8> cards = {{
      {"studio.qolPreset", "PRESET", "PRESET",
       "Turn a knob to go through every preset of the active synth. Link a hardware knob or an automation clip", "Kręć, aby przejść przez wszystkie presety aktywnego syntezatora. Przypisz gałkę kontrolera albo automatyzację", rt.colors.accent},
      {"studio.qolPresetNext", "PRESET +1", "PRESET +1",
       "One press = next preset. Works with the window closed too", "Jedno naciśnięcie = następny preset. Działa też przy zamkniętym oknie", rt.colors.accent},
      {"studio.qolPresetPrev", "PRESET -1", "PRESET -1",
       "One press = previous preset. Works with the window closed too", "Jedno naciśnięcie = poprzedni preset. Działa też przy zamkniętym oknie", rt.colors.accent},
      {"studio.qolInstrument", "SYNTH", "SYNTH",
       "Switches between all instruments", "Przełącza pomiędzy instrumentami", rt.colors.accent2},
      {"studio.qolPatternSlot", "SLOT A-D", "SLOT A-D",
       "Selects sequence slot A, B, C, or D", "Wybiera slot sekwencji A, B, C lub D", 0xFF38BDF8u},
      {"studio.qolPatternChain", "CHAIN", "ŁAŃCUCH",
       "Toggles Pattern Chain ON/OFF (>= 50%)", "Włącza/wyłącza Pattern Chain (>= 50%)", 0xFF4ADE80u},
      {"studio.qolThemeNext", "THEME +1", "MOTYW +1",
       "Trigger >= 50% switches to next theme", "Skok >= 50% włącza kolejny motyw", 0xFFF59E0Bu},
      {"studio.qolThemePrev", "THEME -1", "MOTYW -1",
       "Trigger >= 50% switches to previous theme", "Skok >= 50% włącza poprzedni motyw", 0xFFF59E0Bu},
  }};

  const int cols = 3;
  const double gap = 10.0;
  const double cardW = (lw - gap * (cols - 1)) / cols;
  const double cardH = 104.0;
  const std::string instId = app.model().activeInstrumentId();

  for (size_t i = 0; i < cards.size(); ++i) {
    const int r = static_cast<int>(i / cols);
    const int c = static_cast<int>(i % cols);
    const RectF card{lx + c * (cardW + gap), y + r * (cardH + gap), cardW, cardH};
    const auto& qc = cards[i];

    app.drawSectionWithTip(ctx, rt, card, tr(qc.labelEn, qc.labelPl), tr(qc.tipEn, qc.tipPl), qc.accent);

    auto fmt = [&app, &instId, cid = std::string(qc.canonicalId)](double norm) -> std::string {
      if (cid == "studio.qolPreset") {
        const auto ps = app.model().presetOrder(instId);
        if (ps.empty()) return "0";
        const int idx = std::clamp(static_cast<int>(std::llround(norm * static_cast<double>(ps.size() - 1))), 0, static_cast<int>(ps.size() - 1));
        char buf[16]{};
        std::snprintf(buf, sizeof(buf), "#%d", idx + 1);
        return buf;
      }
      if (cid == "studio.qolInstrument") {
        const auto& is = app.model().instruments();
        if (is.empty()) return "-";
        const int idx = std::clamp(static_cast<int>(std::llround(norm * static_cast<double>(is.size() - 1))), 0, static_cast<int>(is.size() - 1));
        return is[static_cast<size_t>(idx)].name;
      }
      if (cid == "studio.qolPatternSlot") {
        const int slot = std::clamp(static_cast<int>(std::llround(norm * 3.0)), 0, 3);
        return std::string(1, static_cast<char>('A' + slot));
      }
      if (cid == "studio.qolPatternChain") {
        return norm >= 0.5 ? "ON" : "OFF";
      }
      return norm >= 0.5 ? "TRIG" : "IDLE";
    };

    const std::string cid = qc.canonicalId;
    if (cid.ends_with("Next") || cid.ends_with("Prev")) {
      app.drawAndRegisterActionButton(ctx, rt, {card.x + 14.0, card.y + 46.0, card.w - 28.0, 26.0}, "qol.btn." + cid,
                                      cid.ends_with("Next") ? ">" : "<", false, qc.accent, tr(qc.labelEn, qc.labelPl), tr(qc.tipEn, qc.tipPl),
                                      [&app, cid]() { // press and release, so the DAW sees this parameter as the last one touched
                                        app.model().setCanonicalNormalized(cid, 1.0);
                                        app.model().setCanonicalNormalized(cid, 0.0);
                                      }, 11.0f, true);
      continue;
    }
    const RectF knobR{card.x + (card.w - 64.0) * 0.5, card.y + 24.0, 64.0, 72.0};
    app.drawAndRegisterKnob(ctx, rt, knobR, qc.canonicalId, tr(qc.labelEn, qc.labelPl),
                            tr(qc.tipEn, qc.tipPl), false, qc.accent, fmt);
  }

  return true;
}

} // namespace VibeVolt::Ui
