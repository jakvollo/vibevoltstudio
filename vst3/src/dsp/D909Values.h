#pragma once
// 9009 analogue voices: component-level values used by D909Voices.h.
// Knob tables hold four points: 0, 0.3, 0.7 and 1.
#include "DrumCircuit.h"

namespace VibeVolt::Dsp::Voices909 {

using namespace DrumCircuit;

struct KickValues {
  double baseHz = 49.3;
  double sweepHz = 195.2;
  double chargeMs = 0.37;
  double pulseMs = 2.79;
  Knob4 sweepMs{6.33, 9.54, 17.3, 29.4};
  Knob4 decayMs{12.8, 39.4, 65.2, 106.5};
  double holdMs = 59.2;
  double shape = 1.72;
  double bias = 0.0919;
  double highpassHz = 148.6;
  double noiseLpHz = 193.3;
  double noiseMs = 16.3;
  double noiseLevel = 0.929;
  double pulseLevel = 0.72;
  double rail = 0.688;
  double level = 1.0;
};

struct SnareValues {
  Knob4 tuneHz{130.3, 146.4, 205.8, 234.0};
  double ratio = 1.43;
  double sweepOffsetHz = 43.2;
  double sweepShare = 0.514;
  Knob4 sweepMs{8.6, 7.2, 6.2, 6.0};
  double tone1Ms = 28.8;
  double tone2Ms = 24.6;
  double tone2Level = 0.539;
  double shape = 2.38;
  double bias = 0.359;
  double highpassHz = 86.1;
  double noiseLpHz = 8490.0;
  double noiseLpQ = 1.94;
  double bodyHpHz = 1539.0;
  double airHpHz = 4047.0;
  double airHpQ = 1.31;
  Knob4 noiseMs{32.0, 48.2, 99.5, 128.8};
  double noiseHoldMs = 68.7;
  double airMs = 0.202;
  double airLevel = 1.6;
  Knob4 snappy{0.0, 0.16, 0.514, 0.647};
  double noiseLevel = 0.669;
  double clickLevel = 6.01;
  double clickMs = 0.0236;
  double rail = 0.828;
  double level = 0.47;
};

struct TomValues {
  Knob4 tuneHz;
  double sweepHz;          // slow part (2.2M, 0.1u); the fast part is 2.2M / 470k times larger
  double lowRatio;         // capacitor ratios of the three oscillators
  double highRatio;
  Knob4 mainMs;
  Knob4 lowMs;
  double mainHoldMs;
  double lowHoldMs;
  double highMs;           // 0.056u x 470k
  double lowLevel;
  double highLevel;
  double noiseLevel;
  double clickLevel;
  double clickMs;
  double noiseLpHz;
  double rail;
  double shape;
  double bias;
  double highpassHz;
  double level;
};

inline constexpr double kTomFastMs = 22.1;   // 0.047u x 470k
inline constexpr double kTomSlowMs = 220.0;  // 0.1u x 2.2M
inline constexpr double kTomFastShare = 2200.0 / 470.0;
inline constexpr double kTomNoiseHz = 722.0;  // 2 x 0.0047u, 220k, 10k
inline constexpr double kTomNoiseQ = 2.35;

struct RimValues {
  std::array<double, 3> hz{461.0, 220.5, 1100.0};
  std::array<double, 3> q{7.21, 5.2, 4.19};
  std::array<double, 3> mix{1.28, 1.8, 2.07};
  double pulseMs = 0.471;
  double drive = 1.7;
  double decayMs = 72.8;
  double gateMs = 0.0;
  double highpassHz = 244.5;
  double highpassQ = 1.34;
  double rail = 0.359;
  double level = 0.65;
};

VV_DRUM_VALUES KickValues kKick{};
VV_DRUM_VALUES SnareValues kSnare{};
VV_DRUM_VALUES RimValues kRim{};
VV_DRUM_VALUES ClapValues kClap{944.6, 3.44, 11.5, 3.0, 14.6, 54.5, 766.2, 3012.6, 0.97, 0.152, 1.08, 9.8};
// Integrators 0.022u/0.033u/0.012u, 0.018u/0.027u/0.01u, 0.015u/0.022u/0.0082u; sweeps scale with 1/C.
VV_DRUM_VALUES std::array<TomValues, 3> kToms{{
    {{60.0, 74.3, 104.0, 118.5}, 8.0, 0.668, 1.8, {79.3, 110.9, 134.0, 131.6}, {35.0, 120.0, 200.9, 203.5}, 9.88, 62.2, 21.4, 0.321, 0.971, 0.706, 9.54, 0.374, 760.4, 0.84, 3.28, 0.166, 120.8,0.44},
    {{76.0, 91.6, 127.0, 146.0}, 11.2, 0.604, 1.8, {52.4, 62.1, 87.0, 91.2}, {34.8, 69.6, 107.2, 136.8}, 17.3, 44.2, 25.7, 0.382, 0.698, 0.495, 10.5, 0.187, 1238.2, 1.16, 3.42, 0.212, 112.1,0.385},
    {{87.7, 108.6, 148.4, 168.3}, 13.4, 0.687, 1.76, {50.0, 72.7, 88.1, 97.2}, {35.5, 79.7, 102.9, 116.1}, 13.0, 15.7, 19.5, 0.434, 0.825, 0.531, 14.0, 0.00988, 837.5, 1.26, 3.21, 0.203, 145.2,0.4},
}};

}  // namespace VibeVolt::Dsp::Voices909
