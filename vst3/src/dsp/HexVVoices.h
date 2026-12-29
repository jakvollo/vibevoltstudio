#pragma once
// HEX-V 1981: one card per pad, used only while EXTENDED is off, built after the voice card of the circuit.
// Two envelopes (one independent of the hit, one following it) drain through shared diodes into the DECAY pot.
// Tone and filtered noise are mixed, pass a first VCA, the click joins, and a second VCA passes both.
// The knobs belong to the pad (Params); the pad's envelope fields (Channel) tell the machine whether it still sounds.
#include "DspCommon.h"
#include "HexVValues.h"

namespace VibeVolt::Dsp::VoicesHexV {

// Coefficients shared by all pads for one block.
struct Rates {
  double sampleRate = 48000.0, cutoffMult = 1.0, resonanceMult = 1.0, envTime = 1.0;
  double toneLp = 0.0, clickDecay = 0.0, clickHp = 0.0, hatClickDecay = 0.0, bellDecay = 0.0, cymbalBend = 0.0;
  double hatHp = 0.0, cymbalHp = 0.0, metalOctaves = 0.0, charge = 0.0, bodyCharge = 0.0;
  double kickOctaves = 0.0, snareOctaves = 0.0, tomOctaves = 0.0;

  void set(double sr, double envTimeMult, double cutoff, double resonance) noexcept {
    sampleRate = sr;
    envTime = envTimeMult;
    cutoffMult = cutoff;
    resonanceMult = resonance;
    const auto onePole = [sr](double hz) { return 1.0 - std::exp((-TWO_PI * hz) / sr); };
    const auto fall = [sr](double seconds) { return std::exp(-1.0 / (seconds * sr)); };
    toneLp = onePole(kToneLowpassHz);
    charge = onePole(1.0 / (TWO_PI * kChargeSec));
    bodyCharge = onePole(1.0 / (TWO_PI * kBodyChargeSec));
    clickDecay = fall(kClickSec * envTime);
    clickHp = onePole(kClickHighpassHz);
    hatClickDecay = fall(kHatClickSec);
    bellDecay = fall(kBellSec);
    cymbalBend = fall(kCymbalBendSec * envTime);
    hatHp = onePole(kHat.highpassHz);
    cymbalHp = onePole(kCymbal.highpassHz);
    metalOctaves = std::log2(kMetalFilterRatio);
    kickOctaves = std::log2(kKick.filterRatio);
    snareOctaves = std::log2(kSnare.filterRatio);
    tomOctaves = std::log2(kTom.filterRatio);
  }
};

template <class Filter>
struct Card {
  double phase = 0.0, toneLp = 0.0, noiseHp = 0.0, noiseHp2 = 0.0, clickHp = 0.0;
  double epromPhase = 0.0, bellPhase1 = 0.0, bellPhase2 = 0.0;
  int epromIdx = 0, epromDir = 1;
  double steady = 0.0, struck = 0.0, click = 0.0;  // the three envelope capacitors, 1 = full charge
  double drainAlone = 0.0, drainBoth = 0.0;        // per block, from DECAY
  double balance = 0.0, clickKnob = 0.0;           // per block, the knobs after their tapers
  double vcaOne = 0.0, vcaTwo = 0.0, vcaClick = 0.0;  // gains, rising with the charge time
  Filter filter;

  // quiet: the previous hit has died away, so the oscillator starts from zero again.
  void hit(bool quiet, double velocity) noexcept {
    if (quiet) phase = 0.0;
    bellPhase1 = 0.0;
    bellPhase2 = 0.25;
    steady = 1.0;
    // The diodes only charge: a soft hit on a ringing drum does not pull it down.
    struck = std::max(struck, clamp(velocity / kAccent, 0.0, 1.0));
    click = 1.0;
  }
  // Silences the card. The place reached in the memory stays, as on the first revision.
  void stop() noexcept {
    const int position = epromIdx, direction = epromDir;
    *this = Card{};
    epromIdx = position;
    epromDir = direction;
  }

  // Once per block: how fast the capacitors drain through the DECAY pot.
  void setKnobs(const DrumValues& v, double decayKnob, double balanceKnob, double click01, const Rates& r) noexcept {
    balance = std::pow(clamp(balanceKnob, 0.0, 1.0), v.balanceTaper);
    clickKnob = std::pow(clamp(click01, 0.0, 1.0), v.clickTaper);
    setDecay(std::pow(clamp(decayKnob, 0.0, 1.0), v.decayTaper), r);
  }
  void setDecay(double knob, const Rates& r) noexcept {
    const double seconds = (kDecayMinOhm + clamp(knob, 0.0, 1.0) * kDecayPotOhm) * kEnvelopeFarad * r.envTime;
    drainAlone = 1.0 - std::exp(-1.0 / (seconds * r.sampleRate));
    drainBoth = 1.0 - std::exp(-1.0 / (2.0 * seconds * r.sampleRate));
  }

  static double open(double volts) noexcept { return volts > kVcaOff ? (volts - kVcaOff) / (1.0 - kVcaOff) : 0.0; }
  static double above(double volts) noexcept { return volts > kDiode ? (volts - kDiode) / (1.0 - kDiode) : 0.0; }

  // Only the higher capacitor feeds the shared pot; once both are level they drain together, half as fast.
  void drain() noexcept {
    if (steady > struck) {
      steady -= (steady - kDiode) * drainAlone;
      if (steady < struck) steady = struck;
    } else if (struck > kDiode) {
      struck -= (struck - kDiode) * drainBoth;
      steady = struck;
    }
  }

  // Kick, snare or tom card. Returns the pad's sample before panning.
  template <class Channel, class Params>
  double drum(const DrumValues& v, double filterOctaves, const Rates& r, Channel& ch, const Params& p, double baseHz,
              double white) noexcept {
    // The oscillator is linear in voltage, so the pitch falls in a straight line with the envelope.
    const double bendEnv = above(v.bendFollowsHit ? struck : steady);
    // BEND spreads the pitch both ways: the hit starts above PITCH and the tail ends below it. Below zero it rises.
    const double depth = std::abs(p.bend) / (std::abs(p.bend) + kBendHalf);
    const double startHz = baseHz * fastExp2(p.bend < 0.0 ? -depth * v.bendUp : depth * v.bendUp);
    const double endHz = p.bend > 0.0 ? baseHz * fastExp2(-depth * v.bendDown) : baseHz;
    const double hz = clamp(endHz + (startHz - endHz) * bendEnv, 5.0, r.sampleRate * 0.42);
    phase += hz / r.sampleRate;
    if (phase >= 1.0) phase -= 1.0;

    double at = phase + 0.5 * kRise;  // starts on the way up through zero
    if (at >= 1.0) at -= 1.0;
    const double triangle = at < kRise ? -1.0 + 2.0 * at / kRise : 1.0 - 2.0 * (at - kRise) / (1.0 - kRise);
    toneLp += (triangle - toneLp) * r.toneLp;

    const double cut = clamp(p.tone + above(struck) * kAccent * v.envToFilter * 0.62, 0.0, 1.35);
    const double cutHz = v.filterHz * fastExp2(cut * filterOctaves) * r.cutoffMult;
    const double noise = filter.process(white * kNoiseGain, cutHz, clamp(v.resonance * r.resonanceMult, 0.0, 0.82), r.sampleRate);

    const double mix = toneLp * (1.0 - balance) * kToneMix + noise * balance * kNoiseMix;
    const double clickGain = click > kClickOff ? (click - kClickOff) / (1.0 - kClickOff) : 0.0;
    // CLICK turns the drum down against a click of fixed level.
    vcaOne += (open(steady) - vcaOne) * r.bodyCharge;
    vcaTwo += (open(struck) * kAccent - vcaTwo) * r.charge;
    vcaClick += (clickGain - vcaClick) * r.charge;
    const double first = mix * (1.0 - clickKnob) * vcaOne + noise * kClickMix * vcaClick;
    const double sample = first * vcaTwo * ch.chokeMult * v.gain * p.level;

    drain();
    click *= r.clickDecay;
    ch.ampEnv = open(struck) * open(steady);
    ch.noiseEnv = ch.ampEnv;
    ch.clickEnv = open(struck) * clickGain;
    return safeAudioRail(sample);
  }

  // Hi-hat or cymbal card: a memory read up and down by its own clock.
  template <class Channel, class Params>
  double metal(bool hat, const Rates& r, Channel& ch, const Params& p, const float* eprom, int length,
               double baseClock, double bellStep1, double bellStep2, double white, double ampCoeff,
               double filterCoeff) noexcept {
    const double velClock = 0.88 + ch.velNorm * 0.22;
    const double clockHz = clamp(baseClock * fastExp2(p.bend * 2.1 * ch.bendEnv) * velClock, 1800.0, r.sampleRate * 1.95);

    epromPhase += clockHz / r.sampleRate;
    while (epromPhase >= 1.0) {
      epromPhase -= 1.0;
      epromIdx += epromDir;
      if (epromIdx >= length - 1) {
        epromIdx = length - 1;
        epromDir = -1;
      } else if (epromIdx <= 0) {
        epromIdx = 0;
        epromDir = 1;
      }
    }
    const double memory = static_cast<double>(eprom[epromIdx]);
    const double source = memory * (1.0 - p.balance) + white * p.balance * 0.9;

    const double hpC = hat ? r.hatHp : r.cymbalHp;
    noiseHp += (source - noiseHp) * hpC;
    const double hp1 = source - noiseHp;
    noiseHp2 += (hp1 - noiseHp2) * hpC;
    const double hp2 = (hp1 - noiseHp2) * (hat ? kHat.gain : kCymbal.gain);

    double transient = 0.0;
    if (!hat) {
      bellPhase1 += bellStep1;
      bellPhase2 += bellStep2;
      if (bellPhase1 >= 1.0) bellPhase1 -= 1.0;
      if (bellPhase2 >= 1.0) bellPhase2 -= 1.0;
      const double mod = std::sin(TWO_PI * bellPhase2) * 1.35;
      const double bell = std::sin(TWO_PI * bellPhase1 + mod);
      transient = (bell * 0.55 + white * 0.45) * std::max(ch.clickEnv, ch.fltEnv * 0.25) * p.click * 0.95;
    } else {
      clickHp += (white - clickHp) * r.clickHp;
      transient = (white - clickHp) * ch.clickEnv * p.click * 1.25;
    }

    const double cut = clamp(p.tone + ch.fltEnv * 0.45 + (ch.velNorm - 0.7) * 0.25, 0.0, 1.35);
    const double cutHz = kMetalFilterHz * fastExp2(cut * r.metalOctaves) * r.cutoffMult;
    const double filtered = filter.process(hp2, cutHz, clamp(kMetalResonance * r.resonanceMult, 0.0, 0.75), r.sampleRate);

    // The hi-hat card runs on the same envelope circuit as the drums; the cymbal keeps its own decay.
    const double level = hat ? open(steady) * open(struck) * kAccent * kHatLevel : ch.ampEnv;
    const double sample = (filtered * level * 1.35 + transient) * ch.trigRamp * ch.chokeMult * p.level;

    if (hat) {
      drain();
      ch.ampEnv = open(steady) * open(struck);
    } else {
      ch.ampEnv *= ampCoeff;
    }
    ch.noiseEnv = ch.ampEnv;
    ch.fltEnv *= filterCoeff;
    ch.bendEnv *= r.cymbalBend;
    ch.clickEnv *= hat ? r.hatClickDecay : r.bellDecay;
    return safeAudioRail(sample);
  }
};

}  // namespace VibeVolt::Dsp::VoicesHexV
