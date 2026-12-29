// EXT MOD tab of the MOD drawer: the input card, the held tone (the carrier), and one card per modulation type
// with an amount knob and the oscillators it drives. Every control has a hover description. Values are plain instrument params, so presets and projects carry them.
#include "UiApp.h"
#include "Widgets.h"
#include "../dsp/ExtMod.h"
#include <algorithm>
#include <cmath>

namespace VibeVolt::Ui {

void UiApp::drawExtModKnob(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, const std::string& key,
                           const std::string& label, uint32_t accent, const std::string& valueText, const std::string& tip) {
  drawAndRegisterKnob(ctx, rt, r, model_.activeInstrumentId() + "." + key, label, tip, false, accent,
                      [valueText](double) { return valueText; });
}

void UiApp::renderExtModPanel(BLContext& ctx, const ResolvedTheme& rt, const RectF& area) {
  const std::string inst = model_.activeInstrumentId();
  const Dsp::ExtTargets& targets = Dsp::extTargets(inst);
  const bool drum = inst == "d808" || inst == "d909" || inst == "leandrum" || inst == "vdsv";
  auto pct = [](double v) { return std::to_string(static_cast<int>(std::llround(v * 100.0))) + "%"; };

  const double gap = 8.0;
  const double h = std::min(area.h, 196.0);
  const double w = (area.w - 4.0 * gap) / 5.0;
  auto cardAt = [&](int i) { return RectF{area.x + i * (w + gap), area.y, w, h}; };
  // Hovering a card title explains the whole card. Registered first, so the controls stay on top.
  auto card = [&](const RectF& r, const char* title, uint32_t color, const std::string& help) {
    drawSectionCard(ctx, themes_, rt, r, title, color);
    registerCustomHit({r.x, r.y, r.w, 22.0}, std::string("extmod.card.") + title, title, help,
                      [](double, double, int, Modifiers) {});
  };
  auto setNum = [this, inst](const std::string& key, double v) {
    pushUndoSnapshot();
    model_.setInstrumentParam(inst, key, Dsp::ParamVal::fromNumber(v));
    dirty_ = true;
  };

  // INPUT: where the modulator comes from and how it is conditioned.
  const RectF in = cardAt(0);
  card(in, "EXT IN", 0xFF94A3B8u,
       tr("The signal that modulates the synth: your guitar, voice, drums or any track sent in by DAW sidechain or VibeVolt Bridge.",
          "Sygnał, który moduluje syntezator: gitara, głos, bębny lub dowolna ścieżka podana sidechainem w DAW albo przez VibeVolt Bridge."));
  bool signal = false;
  if (const auto tel = bridge_ ? bridge_->getTelemetry() : nullptr)
    signal = tel->extPeakL.load(std::memory_order_relaxed) > 0.002f || tel->extPeakR.load(std::memory_order_relaxed) > 0.002f;
  const bool keep = model_.getBool(inst, "extModKeep", false);
  ctx.fill_circle(BLCircle(in.x + 16.0, in.y + 34.0, 4.0), BLRgba32(signal ? 0xFF4ADE80u : 0xFF475569u));
  drawText(ctx, themes_.makeMonoFont(8.0f, true),
           signal ? tr("SIGNAL", "SYGNAŁ") : tr("NO SIGNAL", "BRAK SYGNAŁU"),
           in.x + 26.0, in.y + 34.0, in.w - 34.0, signal ? rt.colors.text : rt.colors.dim, TextAlign::Left);
  registerCustomHit({in.x + 8.0, in.y + 26.0, in.w - 16.0, 17.0}, "extmod.signal", tr("Input status", "Stan wejścia"),
                    tr("Green means a signal is arriving at EXT IN. If it stays grey while you play, check the sidechain or Bridge routing in your DAW.",
                       "Zielone światło: sygnał dociera do EXT IN. Jeśli mimo grania jest szare, sprawdź sidechain albo Bridge w DAW."),
                    [](double, double, int, Modifiers) {});
  const double gainVal = model_.getNum(inst, "extModGain", 1.0);
  const double toneVal = model_.getNum(inst, "extModTone", 1.0);
  const double toneHz = 500.0 * std::pow(32.0, toneVal);
  drawExtModKnob(ctx, rt, {in.x + in.w * 0.08, in.y + 46.0, in.w * 0.40, 84.0}, "extModGain", "GAIN", 0xFF94A3B8u,
                 std::to_string(static_cast<int>(std::llround(gainVal * 100.0))) + "%",
                 tr("Drive of the modulator. The input level is matched automatically, so 100% is normal; higher values clip it softly for a harsher sound. Double-click resets.",
                    "Przester modulatora. Poziom wejścia wyrównuje się sam, więc 100% to normalnie; wyżej łagodnie go przesterowuje i ostrzy brzmienie. Dwuklik zeruje."));
  drawExtModKnob(ctx, rt, {in.x + in.w * 0.52, in.y + 46.0, in.w * 0.40, 84.0}, "extModTone", "FILTER", 0xFF94A3B8u,
                 std::to_string(static_cast<int>(std::llround(toneHz / 100.0) * 100)) + " Hz",
                 tr("Low-pass filter on the modulator only. Lower it to calm harsh FM or string noise; the synth sound itself is not filtered.",
                    "Filtr dolnoprzepustowy tylko na modulatorze. Obniż, by uspokoić ostre FM lub szum strun; samego brzmienia syntezatora nie filtruje."));
  const double bw = (in.w - 24.0) * 0.5;
  auto flag = [&](double x, const char* key, const std::string& offText, const std::string& onText,
                  const std::string& title, const std::string& tip) {
    const bool on = model_.getBool(inst, key, false);
    drawAndRegisterActionButton(ctx, rt, {x, in.bottom() - 30.0, bw, 20.0}, std::string("extmod.") + key,
                                on ? onText : offText, on, 0xFF94A3B8u, title, tip,
                                [this, inst, key, on]() {
                                  pushUndoSnapshot();
                                  model_.setInstrumentParam(inst, key, Dsp::ParamVal::fromBool(!on));
                                  dirty_ = true;
                                }, 7.4f, true);
  };
  flag(in.x + 10.0, "extModPost", tr("PRE FX", "PRZED FX"), tr("POST FX", "PO FX"), tr("Where the modulator is taken from", "Skąd brać modulator"),
       tr("PRE FX: the input as it arrives. POST FX: after the effects of the EXT IN channel. Muting EXT IN in the mixer silences the dry signal and keeps the modulation in both cases.",
          "PRZED FX: sygnał prosto z wejścia. PO FX: po efektach kanału EXT IN. Wyciszenie EXT IN w mikserze usuwa czysty sygnał, a modulacja działa dalej w obu trybach."));
  flag(in.x + 14.0 + bw, "extModKeep", tr("QUIET: BYPASS", "CISZA: BYPASS"), tr("QUIET: HOLD", "CISZA: TRZYMAJ"),
       tr("What happens when the input goes quiet", "Co się dzieje, gdy wejście milknie"),
       tr("BYPASS: after about 2 s the synth returns to its plain sound. HOLD: modulation stays on, so with RM at 100% the synth is silent until you play (guitar pedal use).",
          "BYPASS: po ok. 2 s wraca zwykłe brzmienie syntezatora. TRZYMAJ: modulacja zostaje, więc przy RM 100% syntezator milczy, dopóki nie zagrasz (jak efekt gitarowy)."));

  // TONE: the synth plays its own patch, so there is something to modulate without a keyboard.
  const RectF tc = cardAt(1);
  card(tc, tr("TONE", "TON"), 0xFF4ADE80u,
       tr("Makes the synth play by itself, using the current preset with all its oscillators, filter, envelopes and modulation. That sound is what AM, RM and FM act on.",
          "Syntezator gra sam, bieżącym presetem ze wszystkimi oscylatorami, filtrem, obwiedniami i modulacjami. Na tym dźwięku działają AM, RM i FM."));
  if (drum) {
    drawText(ctx, themes_.makeMonoFont(8.0f, false), tr("DRUMS PLAY FROM THE SEQUENCER", "AUTOMAT GRA Z SEKWENCERA"),
             tc.cx(), tc.cy(), tc.w - 16.0, rt.colors.dim, TextAlign::Center);
  } else {
    const int mode = static_cast<int>(model_.getNum(inst, "extTone", 0.0));
    struct Mode { const char* en; const char* pl; const char* helpEn; const char* helpPl; };
    static constexpr Mode kModes[3] = {
        {"OFF", "WYŁ", "The synth sounds only when you play it from the keyboard, MIDI or its sequencer.",
         "Syntezator gra tylko z klawiatury, MIDI lub własnego sekwencera."},
        {"HOLD", "TRZYMAJ", "The note below is held all the time, no keys needed. Best with sustaining patches. PANIC or OFF stops it.",
         "Wybrana niżej nuta gra bez przerwy, klawisze niepotrzebne. Najlepsze z brzmieniami, które wybrzmiewają stale. Zatrzymuje je WYŁ lub PANIC."},
        {"PLUCK", "Z GITARY", "Every pluck or hit on the input restarts the synth's envelopes; silence releases the note. Works with plucks, pianos and other decaying patches.",
         "Każde szarpnięcie struny lub uderzenie na wejściu uruchamia obwiednie od nowa; cisza puszcza nutę. Działa też z brzmieniami, które wybrzmiewają (pluck, piano)."},
    };
    const double mw = (tc.w - 16.0 - 8.0) / 3.0;
    for (int m = 0; m < 3; ++m)
      drawAndRegisterActionButton(ctx, rt, {tc.x + 8.0 + m * (mw + 4.0), tc.y + 28.0, mw, 22.0}, "extmod.tone" + std::to_string(m),
                                  tr(kModes[m].en, kModes[m].pl), mode == m, 0xFF4ADE80u,
                                  std::string(tr("TONE: ", "TON: ")) + std::string(tr(kModes[m].en, kModes[m].pl)),
                                  tr(kModes[m].helpEn, kModes[m].helpPl),
                                  [setNum, m]() { setNum("extTone", m); }, 7.4f, true);

    static constexpr const char* kNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int note = static_cast<int>(model_.getNum(inst, "extToneNote", 48.0));
    const double nw = (tc.w - 16.0 - 16.0) / 5.0;
    const int steps[4] = {-12, -1, 1, 12};
    const char* stepNames[4] = {"-OCT", "-1", "+1", "+OCT"};
    for (int i = 0; i < 4; ++i) {
      const int slot = i < 2 ? i : i + 1;
      const int next = std::clamp(note + steps[i], 24, 96);
      drawAndRegisterActionButton(ctx, rt, {tc.x + 8.0 + slot * (nw + 4.0), tc.y + 62.0, nw, 22.0}, "extmod.note" + std::to_string(i),
                                  stepNames[i], false, 0xFF4ADE80u, tr("Pitch of the tone", "Wysokość tonu"),
                                  std::abs(steps[i]) == 12 ? tr("Moves the tone by an octave.", "Przesuwa ton o oktawę.")
                                                           : tr("Moves the tone by a semitone. Tune it to your song or to an open string for a more musical ring mod.",
                                                                "Przesuwa ton o półton. Dostrój go do utworu lub pustej struny, a ring mod zabrzmi muzykalniej."),
                                  [setNum, next]() { setNum("extToneNote", next); }, 7.4f, true);
    }
    drawText(ctx, themes_.makeMonoFont(11.0f, true), std::string(kNames[note % 12]) + std::to_string(note / 12 - 1),
             tc.x + 8.0 + 2.0 * (nw + 4.0) + nw * 0.5, tc.y + 73.0, nw, rt.colors.text, TextAlign::Center);

    const bool mono = Dsp::extMono(inst);
    const int chord = mono ? 0 : static_cast<int>(model_.getNum(inst, "extToneChord", 0.0));
    const char* chordEn[5] = {"1", "OCT", "5TH", "MIN", "MAJ"};
    const char* chordPl[5] = {"1", "OKT", "5TA", "MOLL", "DUR"};
    const char* helpEn[5] = {"A single note.", "The note and its octave.", "Power chord: the note and its fifth.", "Minor chord.", "Major chord."};
    const char* helpPl[5] = {"Pojedyncza nuta.", "Nuta i jej oktawa.", "Power chord: nuta i jej kwinta.", "Akord molowy.", "Akord durowy."};
    drawText(ctx, themes_.makeMonoFont(8.0f, false), mono ? tr("MONO SYNTH: ONE NOTE", "SYNTEZATOR MONO: JEDNA NUTA") : tr("CHORD", "UKŁAD"),
             tc.cx(), tc.y + 102.0, tc.w - 16.0, rt.colors.dim, TextAlign::Center);
    const double cw = (tc.w - 16.0 - 16.0) / 5.0;
    for (int i = 0; i < 5; ++i)
      drawAndRegisterActionButton(ctx, rt, {tc.x + 8.0 + i * (cw + 4.0), tc.bottom() - 30.0, cw, 20.0}, "extmod.chord" + std::to_string(i),
                                  tr(chordEn[i], chordPl[i]), chord == i, 0xFF4ADE80u, tr("Notes of the tone", "Układ tonu"),
                                  mono ? tr("This synth plays one note at a time, so the tone is always a single note.",
                                            "Ten syntezator gra jedną nutę naraz, więc ton to zawsze pojedyncza nuta.")
                                       : tr(helpEn[i], helpPl[i]),
                                  [setNum, i, mono]() { if (!mono) setNum("extToneChord", i); }, 7.4f, true);
  }

  struct Kind { const char* key; const char* oscKey; const char* title; uint32_t color; const char* helpEn; const char* helpPl; };
  static constexpr Kind kKinds[3] = {
      {"extAm", "extAmOsc", "AM", 0xFF38BDF8u,
       "Amplitude modulation: the input pushes the synth's volume up and down at audio rate. The synth stays audible in silence. Good for tremolo, pumping with drums and rough growl.",
       "Modulacja amplitudy: sygnał z wejścia porusza głośnością syntezatora w tempie fali. W ciszy syntezator nadal słychać. Daje tremolo, pompowanie pod bębny i szorstki warkot."},
      {"extRm", "extRmOsc", "RM", 0xFFF59E0Bu,
       "Ring modulation: oscillator times input. At 100% only the sum and difference tones remain: metallic, bell-like and robot sounds. Silent when the input is silent (with QUIET: HOLD).",
       "Modulacja pierścieniowa: oscylator razy sygnał z wejścia. Na 100% zostają tylko tony sumacyjne i różnicowe: metal, dzwony, robot. Bez sygnału cisza (przy CISZA: TRZYMAJ)."},
      {"extFm", "extFmOsc", "FM", 0xFFA855F7u,
       "Frequency modulation: the input bends the oscillator pitch at audio rate (thru-zero, so it stays in tune). Low values add grit, high values turn it into a new sound.",
       "Modulacja częstotliwości: sygnał z wejścia ugina wysokość oscylatora w tempie fali (thru-zero, więc strój się trzyma). Mało: chropowatość. Dużo: zupełnie nowe brzmienie."},
  };
  for (int k = 0; k < 3; ++k) {
    const Kind& kind = kKinds[k];
    const RectF kc = cardAt(k + 2);
    card(kc, kind.title, kind.color, tr(kind.helpEn, kind.helpPl));
    if (k == 2 && !targets.fm) {
      drawText(ctx, themes_.makeMonoFont(8.0f, false), tr("NO FM ON THIS INSTRUMENT", "TEN INSTRUMENT NIE MA FM"),
               kc.cx(), kc.cy(), kc.w - 16.0, rt.colors.dim, TextAlign::Center);
      continue;
    }
    drawExtModKnob(ctx, rt, {kc.cx() - 34.0, kc.y + 24.0, 68.0, 88.0}, kind.key, kind.title, kind.color,
                   pct(model_.getNum(inst, kind.key, 0.0)),
                   std::string(tr("How strongly the input acts on the chosen oscillators. Double-click sets 0%.",
                                  "Jak mocno wejście działa na wybrane oscylatory. Dwuklik ustawia 0%.")));

    // Destination chips: up to three per row.
    const int mask = static_cast<int>(model_.getNum(inst, kind.oscKey, 63.0));
    const int perRow = std::min(3, targets.count);
    const double cw = (kc.w - 16.0 - (perRow - 1) * 4.0) / perRow;
    const int rows = (targets.count + 2) / 3;
    for (int i = 0; i < targets.count; ++i) {
      const RectF chip{kc.x + 8.0 + (i % 3) * (cw + 4.0), kc.bottom() - 8.0 - (rows - i / 3) * 24.0 + 4.0, cw, 20.0};
      const bool on = !targets.fm || (mask >> i & 1);
      drawAndRegisterActionButton(ctx, rt, chip, std::string("extmod.") + kind.oscKey + std::to_string(i), targets.names[i], on,
                                  kind.color, std::string(kind.title) + " -> " + targets.names[i],
                                  targets.fm ? tr("Click to connect or disconnect this oscillator. Each of AM, RM and FM has its own choice.",
                                                  "Kliknij, by podłączyć lub odłączyć ten oscylator. AM, RM i FM mają osobny wybór.")
                                             : tr("This instrument has no separate oscillators here, so it is modulated at its output.",
                                                  "Ten instrument nie ma tu osobnych oscylatorów, więc modulowane jest jego wyjście."),
                                  [this, inst, oscKey = std::string(kind.oscKey), i, mask, fm = targets.fm]() {
                                    if (!fm) return;
                                    pushUndoSnapshot();
                                    model_.setInstrumentParam(inst, oscKey, Dsp::ParamVal::fromNumber((mask ^ (1 << i)) & 63));
                                    dirty_ = true;
                                  }, 7.6f, true);
    }
  }
}

}  // namespace VibeVolt::Ui
