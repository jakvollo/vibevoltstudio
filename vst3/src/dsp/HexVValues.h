#pragma once
// HEX-V 1981: the values used by HexVVoices.h, with where each comes from (docs/devdoc/audits/wiernosc_hexv.md).
// PART = service schematic, DIY = value list of the DIY rebuild, HW = matched to the hardware, EST = estimate.

namespace VibeVolt::Dsp::VoicesHexV {

// ---- envelopes (all cards share one circuit) ----
inline constexpr double kEnvelopeFarad = 470e-9;       // DIY  C3, C4
inline constexpr double kDecayMinOhm = 10e3;           // DIY  R46
inline constexpr double kDecayPotOhm = 1e6;            // DIY  DECAY, linear
inline constexpr double kEnvelopeVolts = 13.0;         // EST  full charge from a +-15 V op amp
inline constexpr double kDiode = 0.6 / kEnvelopeVolts;    // PART the caps discharge through D12, D13
inline constexpr double kVcaOff = kDiode;                 // HW   the VCAs close where the capacitors stop
inline constexpr double kClickSec = 0.0097;            // HW   R101 and C7 alone would give 33 ms
inline constexpr double kClickOff = 0.095;             // HW   the click VCA closes above the diode drop
inline constexpr double kAccent = 1.16;                // EST  velocity that charges the hit envelope fully
inline constexpr double kChargeSec = 0.0011;           // HW   opening of the click and of the second VCA
inline constexpr double kBodyChargeSec = 0.0029;       // HW   opening of the first VCA: the drum rises after the click

// ---- oscillator ----
inline constexpr double kRise = 0.51;                  // HW   DIY parts (R65, R68) give 0.55
inline constexpr double kToneLowpassHz = 141.0;        // HW   C22 0.47 uF against 2.4k: R120 is only 1k of it
inline constexpr double kBendHalf = 0.25;              // HW   BEND that gives half of the depth

// ---- drum cards: what the schematic leaves to trimmers and knobs ----
// The knob laws are set so that the INIT knobs give the usual sound of the hardware.
struct DrumValues {
  double filterHz;
  double filterRatio;  // cutoff at full knob against filterHz
  double envToFilter;
  double resonance;
  bool bendFollowsHit;  // PART link note: bass and snare bend alike however hard they are hit
  double bendUp;        // octaves the hit starts above PITCH, against bendCurve()
  double bendDown;      // octaves the tail falls below PITCH
  double decayTaper;    // knob^taper
  double balanceTaper;
  double clickTaper;
  double gain;          // EST  loudness at the INIT knobs as on the first revision
};

inline constexpr DrumValues kKick{600.0, 40.0, 0.098, 0.42, false, 2.53, 2.39, 2.2, 1.4, 1.0, 5.02};      // HW
inline constexpr DrumValues kSnare{600.0, 40.0, 0.0, 0.29, false, 2.15, 3.60, 2.2, 4.3, 0.65, 7.03};     // HW
inline constexpr DrumValues kLowTom{850.0, 40.0, 0.0, 0.30, true, 3.08, 3.58, 1.35, 1.35, 1.0, 3.86};    // HW
inline constexpr DrumValues kTom{850.0, 40.0, 0.0, 0.30, true, 2.20, 3.05, 1.35, 1.35, 1.0, 5.42};       // HW
inline constexpr DrumValues kHighTom{850.0, 40.0, 0.0, 0.30, true, 2.10, 2.30, 1.35, 1.35, 1.0, 8.15};   // HW

inline const DrumValues& drumValues(int pad, int bass, int snare, int low, int high) noexcept {
  return pad == bass ? kKick : pad == snare ? kSnare : pad == low ? kLowTom : pad == high ? kHighTom : kTom;
}

inline constexpr double kNoiseGain = 1.15;   // EST
inline constexpr double kToneMix = 1.0;      // EST  levels of the two ends of the TONE/NOISE pot
inline constexpr double kNoiseMix = 1.5;     // HW
inline constexpr double kClickMix = 0.298;   // HW
inline constexpr double kHatLevel = 0.73;    // EST  level of the hi-hat envelope

// ---- hi-hat and cymbal cards: only the hi-hat envelope is taken from the circuit ----
struct MetalValues {
  double highpassHz;
  double gain;
};

inline constexpr MetalValues kHat{3650.0, 1.55};     // EST
inline constexpr MetalValues kCymbal{1380.0, 1.38};  // EST

inline constexpr double kClickHighpassHz = 2600.0;  // EST
inline constexpr double kHatClickSec = 0.0022;      // EST
inline constexpr double kBellSec = 0.036;           // EST
inline constexpr double kCymbalBendSec = 0.072;     // EST
inline constexpr double kMetalFilterHz = 1450.0;    // EST
inline constexpr double kMetalFilterRatio = 12.5;   // EST
inline constexpr double kMetalResonance = 0.06;     // EST

}  // namespace VibeVolt::Dsp::VoicesHexV
