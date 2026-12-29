#pragma once
// 9009 hi-hats, crash and ride: numbers used by D909Cymbals.h.
#include <array>
#include <cstdint>

namespace VibeVolt::Dsp::Cymbals909 {

inline constexpr double kHatClockHz = 31570.0;
inline constexpr int kBands = 19;  // third octaves from 200 Hz
inline constexpr int kEnvPoints = 14;

struct Spec {
  uint32_t seed;
  int length;            // memory steps
  double refClockHz;     // clock at which the band levels apply
  double spread;         // how uneven the modes are, dB
  double noise;          // share of noise between the modes
  double lowLossDb;      // extra loss over the whole memory, low modes
  double highLossDb;     // same, high modes
  double hitSteps;       // decay of the stick sound, clock steps
  double limit;          // memory full scale in units of the running level (soft limited)
  double level;
  std::array<double, kBands> bodyDb;
  std::array<double, kBands> hitDb;
  std::array<double, kEnvPoints> envDb;  // overall level at kEnvAt
};

// Position in memory, as a fraction of its length.
inline constexpr std::array<double, kEnvPoints> kEnvAt = {
    0.0, 0.002, 0.005, 0.01, 0.02, 0.04, 0.08, 0.14, 0.22, 0.32, 0.45, 0.6, 0.8, 1.0};

enum Voice { Closed = 0, Open, Crash, Ride };

#ifdef VV_CYMBAL_CALIBRATION
inline std::array<Spec, 4> kSpecs{};
#else
// Band levels and level curves are rounded summary values; the sound itself is generated.
inline constexpr std::array<Spec, 4> kSpecs = {{
    // Closed
    {0x909a1u, 8192, 31570.0, 1.8, 0.2, 0.0, 0.0, 300.0, 1.0, 0.501,
     {-24.3, -23.3, -18.4, -25.0, -20.1, -25.9, -21.5, -21.4, -21.6, -19.9, -23.2, -21.2, -20.0, -12.6, -12.0, -5.0, -6.6, -5.4, -10.4},
     {-23.1, -25.5, -16.5, -26.8, -21.7, -30.8, -8.0, -24.3, -29.0, -24.4, -25.9, -32.4, -31.6, -18.1, -20.8, -15.9, -16.4, -15.8, -23.3},
     {-0.4, -1.2, -1.0, -0.5, 0.0, -0.9, -1.8, -3.5, -5.0, -8.8, -18.6, -29.9, -45.0, -60.1}},
    // Open
    {0x92890u, 16384, 31570.0, 3.0, 0.3, 0.0, 0.0, 300.0, 1.2, 0.672,
     {-60.0, -30.7, -43.0, -23.8, -25.2, -22.6, -44.6, -15.8, -39.2, -11.2, -26.6, -17.6, -22.4, -7.2, -14.4, -6.3, -8.1, -5.8, -8.6},
     {-39.9, -10.5, -23.6, -31.2, -32.4, -47.6, -49.4, -7.3, -28.1, -21.5, -31.5, -31.8, -29.2, -22.0, -24.0, -13.3, -18.9, -17.7, -12.2},
     {-1.0, -8.2, -2.4, 0.0, -1.2, -0.2, -1.6, -5.4, -6.9, -8.1, -12.2, -15.8, -22.6, -29.4}},
    // Crash
    {0x9477fu, 32768, 33675.0, 5.5, 0.1, 0.0, 4.0, 400.0, 1.75, 0.9719,
     {-42.5, -51.4, -45.7, -23.0, -24.9, -9.8, -24.6, -28.0, -24.2, -27.3, -16.6, -18.9, -18.2, -5.2, -5.5, -3.3, -10.0, -2.4, -9.4},
     {-20.8, -15.5, -14.6, -2.7, -3.5, 13.8, -11.2, 7.4, -10.0, -7.0, -4.2, -24.2, -41.8, -27.4, -26.9, -34.1, -28.5, -35.5, -8.7},
     {-3.4, -12.7, -8.3, 0.0, -3.1, -2.9, -4.0, -3.6, -7.2, -8.2, -12.2, -15.3, -23.4, -31.5}},
    // Ride
    {0x9666eu, 32768, 28605.0, 7.0, 0.1, 0.0, 22.0, 400.0, 1.35, 0.9627,
     {-60.0, -60.0, -30.9, -29.2, -44.6, -22.6, -26.6, -33.0, -13.0, -36.8, -23.0, -20.8, -8.2, -14.8, -10.0, -7.6, 0.1, -8.4, -11.1},
     {-24.4, -17.8, -51.4, -37.4, -21.1, -3.8, -19.0, -49.6, -11.9, -33.2, -28.3, -16.8, -24.9, -35.2, -9.8, -20.2, -22.0, -16.9, -7.8},
     {-2.0, 0.0, -2.7, -3.8, -3.4, -3.7, -6.0, -8.1, -11.8, -13.8, -18.3, -21.2, -28.7, -36.2}},
}};
#endif

// Knob positions 0, 2, 4, 6, 8, 10; tuning in semitones.
inline constexpr std::array<double, 6> kClosedDecaySec{0.0105, 0.0242, 0.0465, 0.0789, 0.1043, 0.1145};
inline constexpr std::array<double, 6> kOpenDecaySec{0.0951, 0.1451, 0.2034, 0.2620, 0.4227, 0.5148};
inline constexpr std::array<double, 6> kCrashTune{0.0, 1.15, 3.41, 6.98, 9.72, 12.19};
inline constexpr std::array<double, 6> kRideTune{0.0, 1.15, 3.50, 6.36, 9.68, 12.64};
inline constexpr double kCrashClockHz = 27630.0;
inline constexpr double kRideClockHz = 26755.0;

}  // namespace VibeVolt::Dsp::Cymbals909
