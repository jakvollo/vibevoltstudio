#pragma once
// 8008: component-level values used by D808Voices.h. Knob tables hold five points, 0 to 1.
// Signals are scaled so that 1 is the supply of the op-amps; the accented trigger reaches it.
// ringMs is C x R of the feedback branch: it sets how hard the trigger strikes a network.
#include "DrumCircuit.h"

namespace VibeVolt::Dsp::Voices808 {

using namespace DrumCircuit;

struct KickValues {
  double bodyHz = 49.6;     // 2 x 0.015u, 1M, (6.8k + 47k) || 470k || 1M
  double attackHz = 123.8;  // 47k shorted by the transistor
  double attackMs = 3.5;    // trigger, then 0.1u charged through 1M to 0.6 V
  double settleMs = 3.38;    // estimate
  double sighHz = 9.91;      // estimate: leakage of the shorting transistor
  double sighPower = 5.07;  // estimate: a junction conducts, so the pitch follows the level steeply
  Knob5 decayMs{21.0, 55.0, 200.0, 290.0, 540.0};  // 470k feedback, 47k || 500kB over 47k
  double ringMs = 15.0;     // 0.015u x 1M
  double pulseMs = 1.0;
  double plateau = 0.0269;   // 4.7k against 100k
  double edge = 0.783;        // 0.015u across the 100k
  double edgeMs = 0.067;
  double edgeFall = 0.04;   // diode to ground
  Knob5 toneHz{353.5, 400.2, 881.9, 1900.0, 7241.2};  // 220 + (10kC || 10k), 0.1u
  double highpassHz = 3.0;
  double rail = 1.0;
  double level = 1.02;
};

struct SnareValues {
  double lowHz = 172.3;   // 0.027u, 0.056u, 820k, 680
  double highHz = 339.8;  // 0.0068u, 0.015u, 1M, 2.2k
  double lowMs = 29.2;
  double highMs = 8.82;
  double lowRingMs = 22.1;  // 0.027u x 820k
  double highRingMs = 6.8;  // 0.0068u x 1M
  double pulseMs = 1.0;
  double lowPlateau = 0.0107;  // 680 against 100k
  double lowEdge = 1.81;        // 0.0068u across the 100k
  double lowEdgeMs = 0.0046;
  double highPlateau = 0.0287;  // 220 against 8.2k
  Knob5 tone{0.0, 0.159, 0.394, 0.649, 0.826};  // 100kB between the two networks
  double noiseHz = 2750.0;  // 2 x 0.0018u, 22k, 47k
  double noiseQ = 0.908;
  double noiseLpHz = 1721.1;   // 0.001u + 0.0027u at the switching transistor, 15k
  double couplingHz = 590.0;   // 0.01u, 27k
  double noiseMs = 33.0;       // 0.47u x 2 x 30k, the transistor conducts half of the time
  double noiseHoldMs = 15.9;
  Knob5 snappy{0.00375, 0.0266, 0.372, 0.736, 1.0};  // 10kB + 1k, less two junctions
  double noiseLevel = 0.53;  // estimate
  double ampPf = 220.0;
  double rail = 1.0;
  double level = 1.29;
};

struct TomValues {
  std::array<double, 2> tomHz;    // TUNING at 0 and 1; between them 1 / sqrt(1k + 500)
  std::array<double, 2> congaHz;
  double tomMs;       // 820k feedback cancels one capacitor: 2 x C x 820k
  double congaMs;
  double tomRingMs;   // C x 820k
  double congaRingMs;
  double bend;        // estimate: diodes across the tuning resistor raise the pitch of loud hits
  double tomEdge;     // 4.7k against 22k; the conga adds 1.5k across it
  double congaEdge;
  double edgeMs;      // 0.0068u through 22k
  double noiseHz;     // 22k into 0.018u, 0.015u, 0.01u
  double noiseMs;     // 0.039u or 0.033u x 2.2M
  double noiseLevel;  // estimate
  double ampPf;
  double rail;
  double swell;       // estimate: how far the capacitors swing past a clipped output
  double level;
};

struct RimValues {
  double lowHz = 451.6;    // 2 x 0.0047u, 1M, 5.6k
  double highHz = 1759.7;  // 0.0044u, 0.0022u, 820k, 1k
  double lowMs = 8.24;
  double highMs = 2.15;
  double lowRingMs = 4.7;
  double highRingMs = 1.8;
  double lowEdge = 0.256;   // 0.01u, 47k, 10k
  double lowEdgeMs = 0.363;
  double highEdge = 0.0531;  // 0.01u, 33k, 10k
  double highEdgeMs = 0.146;
  double lowLevel = 0.244;    // 220k against 22k at the transistor
  double drive = 16.8;       // 14 V through 22k and 10k against one junction
  double bias = 0.588;        // estimate
  double gateMs = 7.17;      // 0.47u x 10k
  double gateHoldMs = 2.86;
  double highpassHz = 589.0;  // 2 x 0.0047u, 10k, 330k
  double highpassQ = 9.58;
  double couplingHz = 1592.0;  // 0.01u, 10k
  double level = 0.585;
  double clavesHz = 2430.0;  // 2 x 0.0022u, 820k, 1k
  double clavesMs = 10.2;    // estimate: 390k feedback cancels nearly all of the damping
  double clavesLevel = 0.699;
};

struct CowbellValues {
  double bandHz = 1033.0;  // 0.01u, 0.0033u, 470k, 2.2k || 10k || 10k
  double bandQ = 7.6;
  double firstLevel = 0.522;  // 540 Hz against 800 Hz
  double fastMs = 14.8;     // 0.47u, 33k
  double slowMs = 121.6;     // estimate: 1u
  double slowLevel = 0.226;   // estimate
  double slowBend = 0.0;
  double leak = 0.048;       // estimate: edges passing around the band-pass
  double level = 1.43;
};

struct HatValues {
  double highpassHz;
  double highpassQ;
  double couplingHz;
  double drive;    // estimate: the gating transistor chops the envelope
  double bias;     // estimate
  double attackMs;
  double slowMs;   // before the discharge transistor opens
  double fastMs;   // after it
  Knob5 gateMs;    // when it opens
  double floor;    // two junctions against the supply
  double squash;   // estimate
  double ampPf;
  double level;
};

struct CymbalValues {
  double drive = 2.75;  // estimate
  double bias = 1.06;   // estimate
  double lowHpHz = 2498.0;  // 2 x 0.0015u, 22k, 82k
  double lowHpQ = 0.965;
  double lowLpHz = 3500.0;  // 100k, 0.0033u
  double midHpHz = 8842.0;  // 2 x 0.001u, 18k, 18k
  double midHpQ = 1.0;
  double hitHpHz = 8842.0;  // the same with a gain of 2.8
  double hitHpQ = 1.45;
  double hitEdgeHz = 7092.0;  // 0.0033u, 6.8k
  Knob5 decayMs{590.0, 850.0, 1180.0, 1480.0, 1700.0};  // 1u x ((470k + 2MB) || 4M)
  double lowAttackMs = 9.23;  // 2.2u, 33k || 44k
  double midAttackMs = 3.97;   // 0.47u, 33k
  double midFastMs = 60.6;   // 1u + 0.47u
  double midShare = 0.39;      // 10k of 43k feeds the slow part
  double hitAttackMs = 0.12;
  double hitFastMs = 11.2;    // 1u into 2.2u through 22k
  double hitSlowMs = 392.3;   // both into 39k
  double hitShare = 0.344;
  double floor = 0.189;        // two junctions against the supply
  double squash = 2.12;        // estimate
  double lowGain = 0.108;       // estimate
  double midGain = 1.0;
  double hitGain = 5.34;       // (1 + 39 / 22) against (1 + 39 / 39)
  double ampPf = 220.0;
  double level = 0.443;
};

VV_DRUM_VALUES KickValues kKick{};
VV_DRUM_VALUES SnareValues kSnare{};
VV_DRUM_VALUES RimValues kRim{};
VV_DRUM_VALUES CowbellValues kCowbell{};
VV_DRUM_VALUES CymbalValues kCymbal{};
VV_DRUM_VALUES std::array<TomValues, 3> kToms{{
    {{80.9, 99.3}, {185.0, 224.5}, 75.1, 71.5, 45.9, 45.9, 0.015, 0.2, 0.0936, 0.16, 402.0, 140.0, 0.08, 1000.0, 1.0, 1.5, 1.3},
    {{124.5, 153.5}, {259.0, 319.0}, 55.1, 36.8, 28.9, 22.1, 0.0177, 0.533, 0.049, 0.16, 482.0, 120.0, 0.16, 1000.0, 1.0, 0.805, 0.709},
    {{170.5, 211.5}, {375.0, 466.0}, 39.0, 34.0, 22.1, 22.1, 0.0248, 0.489, 0.0514, 0.16, 723.0, 120.0, 0.165, 1000.0, 1.0, 1.39, 0.49},
}};
// 2 x 0.0047u, 100k, 10k || 27k; 0.0027u x 1M; 0.047u x 1M; 0.001u into 82k
VV_DRUM_VALUES ClapValues kClap{1253.0, 3.06, 10.7, 2.83, 16.9, 37.5, 1610.0, 1984.5, 1.33, 0.503, 1.0, 1.77};
// 2 x 0.001u, 2.7k, 68k; 470p, 33k; 0.47u x (2 x 33k || 330k)
VV_DRUM_VALUES HatValues kClosedHat{11746.0, 3.47, 10260.0, 2.39, -0.0996, 1.03, 25.9, 18.5, {0.0, 0.0, 0.0, 0.0, 0.0}, 0.029, 100.0, 220.0, 3.72};
// 2 x 0.0015u, 2.7k, 68k; 470p, 39k; 0.47u x (1M || 6.6M), then 100k; 10u charged through 100k + 2MB to 0.6 V
VV_DRUM_VALUES HatValues kOpenHat{7830.0, 0.386, 8680.0, 0.948, 0.672, 0.396, 375.8, 43.1, {18.6, 245.0, 308.7, 451.6, 533.7}, 0.145, 100.0, 220.0, 3.59};

inline constexpr double kBandLowHz = 3454.0;   // 2 x 0.0068u, 82k, 560
inline constexpr double kBandHighHz = 7117.0;  // 2 x 0.0033u, 82k, 560
inline constexpr double kBandQ = 6.05;

}  // namespace VibeVolt::Dsp::Voices808
