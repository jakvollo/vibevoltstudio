#include "Drums.h"
#include "StepClock.h"

#include <cmath>
#include <cstdint>

namespace VibeVolt::Dsp {

namespace {

// ============================================================================
// Shared Helpers
// ============================================================================
inline bool iequalsAscii(std::string_view a, std::string_view b) noexcept {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    unsigned char ca = static_cast<unsigned char>(a[i]);
    unsigned char cb = static_cast<unsigned char>(b[i]);
    if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
    if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
    if (ca != cb) return false;
  }
  return true;
}

inline double triangleWave(double p) noexcept {
  const double x = p - 0.25;
  return 1.0 - 4.0 * std::abs(std::round(x) - x);
}

// ============================================================================
// 9009 hats, crash and ride: generated once, shared by all instances
// ============================================================================
const std::array<std::vector<float>, 4>& getD909CymbalMemories() {
  static const std::array<std::vector<float>, 4> memories = {
      Cymbals909::buildMemory(Cymbals909::kSpecs[Cymbals909::Closed]),
      Cymbals909::buildMemory(Cymbals909::kSpecs[Cymbals909::Open]),
      Cymbals909::buildMemory(Cymbals909::kSpecs[Cymbals909::Crash]),
      Cymbals909::buildMemory(Cymbals909::kSpecs[Cymbals909::Ride])};
  return memories;
}

// ============================================================================
// LeanDrum Shared 8-bit CCITT mu-Law EPROM Banks (35 kHz LM-V & 28 kHz LM-V1)
// ============================================================================
struct LeanEpromBank {
  std::vector<float> bd;
  std::vector<float> sd;
  std::vector<float> ss;
  std::vector<float> hat;
  std::vector<float> lt;
  std::vector<float> mt;
  std::vector<float> ht;
  std::vector<float> cr;
  std::vector<float> rd;
  std::vector<float> cb;
  std::vector<float> cp;
  std::vector<float> cab;
  std::vector<float> tam;
  std::vector<float> cga;
};

LeanEpromBank generateLeanEproms(double epromRate) {
  uint32_t rng = 0x198201u;
  auto rand = [&rng]() noexcept -> double {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return (static_cast<double>(rng) / 4294967296.0) * 2.0 - 1.0;
  };
  auto rand01 = [&rand]() noexcept -> double { return (rand() + 1.0) * 0.5; };

  // 4-Layer Acoustic Studio Booth + 1982 Console Preamp -> 8-bit CCITT u-Law EPROM Encoder
  auto makeAcoustic = [epromRate](double durSec, double roomMix, double driveAmt, auto&& fn) -> std::vector<float> {
    const int len = static_cast<int>(std::floor(durSec * epromRate));
    if (len <= 0) return {};
    std::vector<double> raw(static_cast<size_t>(len), 0.0);
    const double dt = 1.0 / epromRate;
    for (int i = 0; i < len; ++i) {
      raw[static_cast<size_t>(i)] = fn(static_cast<double>(i) * dt, i, dt);
    }

    // 1. Tight deadened 1982 LA drum-booth early reflections (7 taps, 1.7..19.2 ms)
    std::vector<double> wet(static_cast<size_t>(len), 0.0);
    if (roomMix > 1e-4) {
      static constexpr std::array<double, 7> tapMs = {1.7, 3.1, 4.9, 7.3, 10.8, 14.6, 19.2};
      static constexpr std::array<double, 7> tapGain = {0.34, -0.27, 0.23, -0.19, 0.15, -0.11, 0.08};
      std::array<int, 7> tapSamp{};
      for (size_t k = 0; k < 7; ++k) {
        tapSamp[k] = std::max(1, static_cast<int>(std::llround(tapMs[k] * 0.001 * epromRate)));
      }
      double roomLp = 0.0;
      const double roomLpC = 1.0 - std::exp((-TWO_PI * 5800.0) / epromRate);
      for (int i = 0; i < len; ++i) {
        double acc = 0.0;
        for (size_t k = 0; k < 7; ++k) {
          const int idx = i - tapSamp[k];
          if (idx >= 0) acc += raw[static_cast<size_t>(idx)] * tapGain[k];
        }
        roomLp += (acc - roomLp) * roomLpC;
        wet[static_cast<size_t>(i)] = raw[static_cast<size_t>(i)] + roomLp * roomMix;
      }
    } else {
      wet = raw;
    }

    // 2. 1982 Console preamp coloration (asymmetric transformer warmth + DC blocker + peak norm)
    double dcX = 0.0;
    double dcY = 0.0;
    const double dcR = 1.0 - (TWO_PI * 24.0) / epromRate;
    double peak = 0.0;
    for (int i = 0; i < len; ++i) {
      const double x = wet[static_cast<size_t>(i)];
      const double sat = std::tanh((x * driveAmt) + 0.04 * x * x) - 0.006;
      const double y = sat - dcX + dcR * dcY;
      dcX = sat;
      dcY = y;
      wet[static_cast<size_t>(i)] = y;
      const double ay = std::abs(y);
      if (ay > peak) peak = ay;
    }

    // Gentle fade-out on final 3 ms to eliminate EPROM end-click
    const int fadeN = std::min(len, std::max(8, static_cast<int>(0.003 * epromRate)));
    const double norm = (peak > 1e-4) ? (0.94 / peak) : 1.0;
    std::vector<float> out(static_cast<size_t>(len), 0.0f);
    for (int i = 0; i < len; ++i) {
      double v = wet[static_cast<size_t>(i)] * norm;
      if (i >= len - fadeN) {
        v *= static_cast<double>(len - 1 - i) / static_cast<double>(fadeN);
      }
      out[static_cast<size_t>(i)] = static_cast<float>(muLawQuantize8Bit(clamp(v, -1.0, 1.0)));
    }
    return out;
  };

  auto makeCymbal = [epromRate, &rand, &rand01](
                        double durSec,
                        int numPartials,
                        double minHz,
                        double maxHz,
                        double baseDecay,
                        double highDamp,
                        double stickLevel,
                        double noiseLevel,
                        double hpCut,
                        bool hasLoop,
                        double loopStartSec,
                        double bellPingHz = 0.0) -> std::vector<float> {
    const int cfLen = hasLoop ? static_cast<int>(std::floor(0.06 * epromRate)) : 0;
    const int outLen = static_cast<int>(std::floor(durSec * epromRate));
    const int rawLen = outLen + cfLen;
    std::vector<float> raw(static_cast<size_t>(std::max(0, rawLen)), 0.0f);
    const double dt = 1.0 / epromRate;
    const double nyquistLimit = epromRate * 0.45;

    constexpr int MAX_PARTIALS = 64;
    std::array<double, MAX_PARTIALS> c{};
    std::array<double, MAX_PARTIALS> s{};
    std::array<double, MAX_PARTIALS> oldS{};
    std::array<double, MAX_PARTIALS> cInc{};
    std::array<double, MAX_PARTIALS> sInc{};
    std::array<double, MAX_PARTIALS> ampEnv{};
    std::array<double, MAX_PARTIALS> decayStep{};

    const double invSqrtPartials = 1.0 / std::sqrt(static_cast<double>(numPartials));
    const double freqRatio = maxHz / minHz;
    const double denomPartials = static_cast<double>(std::max(1, numPartials - 1));

    for (int k = 0; k < numPartials; ++k) {
      const double frac = static_cast<double>(k) / denomPartials;
      const double jitter = (rand01() - 0.5) * 0.14;
      const double f = std::min(nyquistLimit, minHz * std::pow(freqRatio, clamp(frac + jitter, 0.0, 1.0)));
      const double phase0 = rand01() * TWO_PI;
      const double amp = (0.65 + rand01() * 0.55) * invSqrtPartials;
      const double damp = baseDecay * (0.75 + frac * highDamp);

      const size_t ku = static_cast<size_t>(k);
      c[ku] = std::cos(phase0);
      s[ku] = std::sin(phase0);
      const double dPhi = TWO_PI * f * dt;
      cInc[ku] = std::cos(dPhi);
      sInc[ku] = std::sin(dPhi);
      ampEnv[ku] = amp;
      decayStep[ku] = std::exp(-dt * damp);
    }

    double nPrev = 0.0;
    double bpState = 0.0;
    double lpState = 0.0;
    const double hpCoeff = 1.0 - std::exp((-TWO_PI * hpCut) / epromRate);
    const double stickCoeff = 1.0 - std::exp((-TWO_PI * 2200.0) / epromRate);
    const double stickDecayStep = std::exp(-dt * 280.0);
    const double washDecayStep = std::exp(-dt * baseDecay * 0.88);
    double stickEnv = 1.0;
    double washEnv = 1.0;

    const int split = numPartials - 5;

    for (int i = 0; i < rawLen; ++i) {
      const double t = static_cast<double>(i) * dt;
      const double n = rand();
      nPrev += (n - nPrev) * hpCoeff;
      const double hpNoise = n - nPrev;

      lpState += (n - lpState) * stickCoeff;
      bpState += (lpState - bpState) * 0.55;
      double stickBurst = (lpState - bpState) * stickEnv * stickLevel;
      if (bellPingHz > 100.0) {
        stickBurst += (std::sin(TWO_PI * bellPingHz * t) * 0.52 +
                       std::sin(TWO_PI * bellPingHz * 1.56 * t) * 0.34 +
                       std::sin(TWO_PI * bellPingHz * 2.13 * t) * 0.22) *
                      std::exp(-t * 14.5) * stickLevel * 0.62;
      }

      const double shimmerSlope = hpNoise * 0.14;

      for (int k = 0; k < numPartials; ++k) {
        const size_t ku = static_cast<size_t>(k);
        oldS[ku] = s[ku];
        const double nc = c[ku] * cInc[ku] - s[ku] * sInc[ku];
        const double ns = s[ku] * cInc[ku] + c[ku] * sInc[ku];
        c[ku] = nc;
        s[ku] = ns;
      }

      double bronze = 0.0;
      for (int k = 0; k < split; ++k) {
        const size_t ku = static_cast<size_t>(k);
        const double b = 0.12 * oldS[ku + 5] + shimmerSlope;
        const double b2 = b * b;
        const double sinB = b * (1.0 - b2 * (1.0 / 6.0 - b2 * (1.0 / 120.0 - b2 * (1.0 / 5040.0))));
        const double cosB = 1.0 - b2 * (0.5 - b2 * (1.0 / 24.0 - b2 * (1.0 / 720.0 - b2 * (1.0 / 40320.0))));
        bronze += (s[ku] * cosB + c[ku] * sinB) * ampEnv[ku];
        ampEnv[ku] *= decayStep[ku];
      }
      for (int k = split; k < numPartials; ++k) {
        const size_t ku = static_cast<size_t>(k);
        const double b = 0.12 * s[ku - static_cast<size_t>(split)] + shimmerSlope;
        const double b2 = b * b;
        const double sinB = b * (1.0 - b2 * (1.0 / 6.0 - b2 * (1.0 / 120.0 - b2 * (1.0 / 5040.0))));
        const double cosB = 1.0 - b2 * (0.5 - b2 * (1.0 / 24.0 - b2 * (1.0 / 720.0 - b2 * (1.0 / 40320.0))));
        bronze += (s[ku] * cosB + c[ku] * sinB) * ampEnv[ku];
        ampEnv[ku] *= decayStep[ku];
      }

      if ((i & 255) == 255) {
        for (int k = 0; k < numPartials; ++k) {
          const size_t ku = static_cast<size_t>(k);
          const double inv = 1.5 - 0.5 * (c[ku] * c[ku] + s[ku] * s[ku]);
          c[ku] *= inv;
          s[ku] *= inv;
        }
      }

      const double wash = hpNoise * washEnv * noiseLevel;
      const double sig = bronze * 1.1 + wash + stickBurst;
      raw[static_cast<size_t>(i)] = static_cast<float>(clamp(std::tanh(sig * 0.95), -1.0, 1.0));

      stickEnv *= stickDecayStep;
      washEnv *= washDecayStep;
    }

    if (hasLoop && cfLen > 0) {
      const int srcLoopBase = static_cast<int>(std::floor(loopStartSec * epromRate));
      const int fadeZoneStart = outLen - cfLen;
      for (int k = 0; k < cfLen; ++k) {
        const double a = static_cast<double>(k + 1) / static_cast<double>(cfLen + 1);
        const double tailS = static_cast<double>(raw[static_cast<size_t>(fadeZoneStart + k)]);
        const double loopS = static_cast<double>(raw[static_cast<size_t>(srcLoopBase + k)]);
        raw[static_cast<size_t>(fadeZoneStart + k)] = static_cast<float>(tailS * std::sqrt(1.0 - a) + loopS * std::sqrt(a));
      }
    }

    std::vector<float> out(static_cast<size_t>(std::max(0, outLen)), 0.0f);
    for (int i = 0; i < outLen; ++i) {
      out[static_cast<size_t>(i)] = static_cast<float>(muLawQuantize8Bit(static_cast<double>(raw[static_cast<size_t>(i)])));
    }
    return out;
  };

  // Modal acoustic drum synthesizer helper (Bessel membrane modes + shell + stick/beater slap)
  auto synthAcousticMembrane = [&](double durSec, double f0, double pitchDrop, double dropRate,
                                   double bodyDecay, double mode2Mix, double mode3Mix, double mode4Mix,
                                   double shellHz, double slapMix, double slapCutHz, double slapDecay,
                                   double roomMix, double driveAmt) {
    double ph1 = 0.0, ph2 = 0.0, ph3 = 0.0, ph4 = 0.0, phShell = 0.0;
    double bpLp = 0.0, bpHp = 0.0;
    const double lpC = 1.0 - std::exp((-TWO_PI * slapCutHz) / epromRate);
    const double hpC = 1.0 - std::exp((-TWO_PI * (slapCutHz * 0.28)) / epromRate);
    return makeAcoustic(durSec, roomMix, driveAmt, [&](double t, int /*i*/, double dt) {
      const double f = f0 + pitchDrop * std::exp(-t * dropRate);
      ph1 += f * dt;
      ph2 += f * 1.593 * dt;
      ph3 += f * 2.136 * dt;
      ph4 += f * 2.295 * dt;
      phShell += shellHz * dt;
      const double env1 = std::exp(-t * bodyDecay);
      const double env2 = std::exp(-t * bodyDecay * 1.95);
      const double env3 = std::exp(-t * bodyDecay * 2.85);
      const double env4 = std::exp(-t * bodyDecay * 3.6);
      const double head = std::sin(TWO_PI * ph1) * env1
                        + std::sin(TWO_PI * ph2 + 0.4) * mode2Mix * env2
                        + std::sin(TWO_PI * ph3 + 1.1) * mode3Mix * env3
                        + std::sin(TWO_PI * ph4 + 2.0) * mode4Mix * env4
                        + std::sin(TWO_PI * phShell) * 0.22 * std::exp(-t * bodyDecay * 1.4);
      const double n = rand();
      bpLp += (n - bpLp) * lpC;
      bpHp += (bpLp - bpHp) * hpC;
      const double slap = (bpLp - bpHp) * std::exp(-t * slapDecay) * slapMix;
      const double woodTick = (std::sin(TWO_PI * (slapCutHz * 0.62) * t) * 0.55 +
                               std::sin(TWO_PI * (slapCutHz * 1.08) * t) * 0.35) *
                              std::exp(-t * (slapDecay * 1.45)) * (slapMix * 0.55);
      return head * 0.82 + slap + woodTick;
    });
  };

  LeanEpromBank bank;

  // 1. BASS DRUM — 22" close-miked muffled studio maple kick with punchy felt/wood beater
  bank.bd = synthAcousticMembrane(
      0.38, 54.0, 148.0, 82.0, 11.8, 0.24, 0.14, 0.08, 102.0, 0.92, 3400.0, 210.0, 0.15, 1.38);

  // 2. SNARE DRUM — 14"x5.5" punchy 80s studio snare (Bessel top head + 1.4 ms delayed snare-wire comb + booth)
  {
    double ph1 = 0.0, ph2 = 0.0, ph3 = 0.0, ph4 = 0.0;
    double nLp1 = 0.0, nHp1 = 0.0, nLp2 = 0.0, nHp2 = 0.0;
    std::array<double, 128> wireDelay{};
    int wPos = 0;
    const int d1 = std::min(126, std::max(8, static_cast<int>(0.0014 * epromRate)));
    const int d2 = std::min(126, std::max(12, static_cast<int>(0.0021 * epromRate)));
    const int d3 = std::min(126, std::max(16, static_cast<int>(0.00085 * epromRate)));
    const double lp1C = 1.0 - std::exp((-TWO_PI * 7600.0) / epromRate);
    const double hp1C = 1.0 - std::exp((-TWO_PI * 920.0) / epromRate);
    const double lp2C = 1.0 - std::exp((-TWO_PI * 3800.0) / epromRate);
    const double hp2C = 1.0 - std::exp((-TWO_PI * 1650.0) / epromRate);

    bank.sd = makeAcoustic(0.32, 0.24, 1.42, [&](double t, int /*i*/, double dt) {
      const double f1 = 192.0 + 72.0 * std::exp(-t * 115.0);
      ph1 += f1 * dt;
      ph2 += f1 * 1.59 * dt;
      ph3 += f1 * 2.14 * dt;
      ph4 += f1 * 2.53 * dt;
      const double shell = (std::sin(TWO_PI * ph1) * 0.78 +
                            std::sin(TWO_PI * ph2 + 0.5) * 0.34 * std::exp(-t * 28.0) +
                            std::sin(TWO_PI * ph3 + 1.3) * 0.18 * std::exp(-t * 42.0) +
                            std::sin(TWO_PI * ph4) * 0.12 * std::exp(-t * 55.0)) *
                           std::exp(-t * 19.5);

      const double n = rand();
      nLp1 += (n - nLp1) * lp1C;
      nHp1 += (nLp1 - nHp1) * hp1C;
      const double broadWire = nLp1 - nHp1;

      nLp2 += (n - nLp2) * lp2C;
      nHp2 += (nLp2 - nHp2) * hp2C;
      const double midBuzz = nLp2 - nHp2;

      wireDelay[static_cast<size_t>(wPos)] = broadWire + shell * 0.35;
      const double tapA = wireDelay[static_cast<size_t>((wPos - d1 + 128) & 127)];
      const double tapB = wireDelay[static_cast<size_t>((wPos - d2 + 128) & 127)];
      const double tapC = wireDelay[static_cast<size_t>((wPos - d3 + 128) & 127)];
      wPos = (wPos + 1) & 127;

      const double wireOnset = 1.0 - std::exp(-t * 850.0);
      const double wireEnv = wireOnset * (0.68 * std::exp(-t * 14.2) + 0.38 * std::exp(-t * 36.0));
      const double wires = (broadWire * 0.62 + midBuzz * 0.55 + (tapA * 0.45 - tapB * 0.32 + tapC * 0.28)) * wireEnv;

      const double crack = (n * 0.65 +
                            std::sin(TWO_PI * 2680.0 * t) * 0.32 +
                            std::sin(TWO_PI * 4520.0 * t) * 0.22) *
                           std::exp(-t * 220.0) * 0.72;
      return shell * 0.85 + wires * 0.96 + crack;
    });
  }

  // 3. SIDESTICK — Maple drumstick cross-stick across steel snare rim + hollow shell knock
  bank.ss = makeAcoustic(0.095, 0.14, 1.32, [&](double t, int /*i*/, double /*dt*/) {
    const double body =
        std::sin(TWO_PI * 520.0 * t) * 0.24 * std::exp(-t * 90.0) +
        std::sin(TWO_PI * 985.0 * t) * 0.44 * std::exp(-t * 82.0) +
        std::sin(TWO_PI * 1540.0 * t) * 0.52 * std::exp(-t * 76.0) +
        std::sin(TWO_PI * 2410.0 * t) * 0.34 * std::exp(-t * 115.0) +
        std::sin(TWO_PI * 3720.0 * t) * 0.22 * std::exp(-t * 165.0) +
        rand() * 0.42 * std::exp(-t * 260.0);
    return body;
  });

  // 4. HI-HAT — Tight 14" B20 studio hat (seamless loop zone for U37/U91 VCA)
  bank.hat = makeCymbal(1.35, 48, 2400.0, 14600.0, 0.02, 0.26, 0.62, 0.84, 3900.0, true, 0.16, 0.0);

  // 5-7. CONCERT TOMS (LT / MT / HT) — Deadened/taped 80s studio concert toms with stick punch
  bank.lt = synthAcousticMembrane(
      0.44, 82.0, 62.0, 40.0, 8.6, 0.28, 0.14, 0.07, 138.0, 0.58, 2800.0, 170.0, 0.18, 1.28);
  bank.mt = synthAcousticMembrane(
      0.38, 118.0, 82.0, 46.0, 9.6, 0.28, 0.15, 0.07, 196.0, 0.60, 3100.0, 180.0, 0.18, 1.28);
  bank.ht = synthAcousticMembrane(
      0.32, 162.0, 108.0, 52.0, 10.6, 0.28, 0.16, 0.08, 268.0, 0.62, 3400.0, 190.0, 0.18, 1.28);

  // 8-9. CRASH & RIDE — Rich bronze partials + crisp Ride stick-tip ping
  bank.cr = makeCymbal(1.45, 62, 1450.0, 14200.0, 1.85, 1.45, 0.60, 0.82, 2700.0, false, 0.0, 0.0);
  bank.rd = makeCymbal(1.28, 64, 1850.0, 13900.0, 2.35, 1.55, 1.05, 0.66, 3100.0, false, 0.0, 2940.0);

  // 10. COWBELL — Real acoustic LP metal cowbell (inharmonic steel shell modes + wood stick)
  bank.cb = makeAcoustic(0.26, 0.12, 1.35, [&](double t, int /*i*/, double /*dt*/) {
    const double m1 = std::sin(TWO_PI * 562.0 * t);
    const double m2 = std::sin(TWO_PI * 845.0 * t + 0.35 * std::sin(TWO_PI * 283.0 * t) * std::exp(-t * 35.0));
    const double baseBell = (m1 * 0.74 + m2 * 0.72) * std::exp(-t * 13.0);
    const double clang = (std::sin(TWO_PI * 1412.0 * t) * 0.34 +
                          std::sin(TWO_PI * 2190.0 * t) * 0.24 +
                          std::sin(TWO_PI * 3480.0 * t) * 0.15) *
                         std::exp(-t * 52.0);
    const double stick = (rand() * 0.55 + std::sin(TWO_PI * 3150.0 * t) * 0.35) * std::exp(-t * 280.0) * 0.48;
    return baseBell * 0.75 + clang + stick;
  });

  // 11. HANDCLAP — Authentic 8-person studio group handclap (irregular micro-offsets + palm cavity formants + room)
  {
    double bp1Lp = 0.0, bp1Hp = 0.0, bp2Lp = 0.0, bp2Hp = 0.0;
    const double lp1C = 1.0 - std::exp((-TWO_PI * 2850.0) / epromRate);
    const double hp1C = 1.0 - std::exp((-TWO_PI * 820.0) / epromRate);
    const double lp2C = 1.0 - std::exp((-TWO_PI * 5400.0) / epromRate);
    const double hp2C = 1.0 - std::exp((-TWO_PI * 1750.0) / epromRate);
    static constexpr std::array<double, 8> clapMs = {0.0, 4.1, 8.6, 12.2, 16.9, 21.4, 25.8, 29.3};
    static constexpr std::array<double, 8> clapAmp = {0.95, 0.86, 0.92, 0.78, 0.90, 0.84, 0.76, 1.00};

    bank.cp = makeAcoustic(0.36, 0.32, 1.38, [&](double t, int /*i*/, double /*dt*/) {
      const double n = rand();
      bp1Lp += (n - bp1Lp) * lp1C;
      bp1Hp += (bp1Lp - bp1Hp) * hp1C;
      const double palm = bp1Lp - bp1Hp;

      bp2Lp += (n - bp2Lp) * lp2C;
      bp2Hp += (bp2Lp - bp2Hp) * hp2C;
      const double snap = bp2Lp - bp2Hp;

      const double ms = t * 1000.0;
      double env = 0.0;
      for (size_t k = 0; k < 7; ++k) {
        if (ms >= clapMs[k]) {
          env += clapAmp[k] * std::exp(-(ms - clapMs[k]) * 0.38);
        }
      }
      if (ms >= clapMs[7]) {
        env += clapAmp[7] * (0.72 * std::exp(-(ms - clapMs[7]) * 0.048) +
                             0.55 * std::exp(-(ms - clapMs[7]) * 0.24));
      }
      return (palm * 0.76 + snap * 0.64) * env;
    });
  }

  // 12. CABASA — Steel bead chain scraping textured metal cylinder
  {
    double cabLp = 0.0, cabHp = 0.0;
    const double lpC = 1.0 - std::exp((-TWO_PI * 11200.0) / epromRate);
    const double hpC = 1.0 - std::exp((-TWO_PI * 3400.0) / epromRate);
    bank.cab = makeAcoustic(0.18, 0.10, 1.20, [&](double t, int /*i*/, double /*dt*/) {
      const double n = rand();
      cabLp += (n - cabLp) * lpC;
      cabHp += (cabLp - cabHp) * hpC;
      const double beadRipple = 0.65 + 0.35 * std::sin(TWO_PI * 195.0 * t + 0.7 * std::sin(TWO_PI * 48.0 * t));
      const double env = (std::sin(std::min(1.0, t / 0.028) * PI) * 0.58 + std::exp(-t * 25.0)) * beadRipple;
      return (cabLp - cabHp) * env * 1.25;
    });
  }

  // 13. TAMBOURINE — Acoustic brass jingles (10 inharmonic high partials + skin tap)
  {
    double tamHp = 0.0;
    const double hpC = 1.0 - std::exp((-TWO_PI * 4600.0) / epromRate);
    static constexpr std::array<double, 10> jHz = {
        4480.0, 5120.0, 5890.0, 6640.0, 7420.0, 8290.0, 9140.0, 10180.0, 11050.0, 12120.0};
    bank.tam = makeAcoustic(0.26, 0.14, 1.24, [&](double t, int /*i*/, double /*dt*/) {
      const double n = rand();
      tamHp += (n - tamHp) * hpC;
      const double hpN = n - tamHp;
      double jingle = 0.0;
      for (size_t k = 0; k < jHz.size(); ++k) {
        jingle += std::sin(TWO_PI * jHz[k] * t + static_cast<double>(k) * 1.17) * (0.14 - static_cast<double>(k) * 0.006);
      }
      jingle *= std::exp(-t * 17.5);
      const double skinTap = std::sin(TWO_PI * 410.0 * t) * std::exp(-t * 120.0) * 0.24;
      const double burstEnv = (1.0 + 0.48 * std::cos(TWO_PI * 185.0 * t)) * std::exp(-t * 13.5);
      return (hpN * 0.78 + jingle) * burstEnv + skinTap;
    });
  }

  // 14. CONGA — Open acoustic wood conga with fleshy palm slap
  bank.cga = synthAcousticMembrane(
      0.30, 218.0, 96.0, 58.0, 11.4, 0.30, 0.16, 0.08, 332.0, 0.66, 2200.0, 165.0, 0.14, 1.26);

  return bank;
}

const LeanEpromBank& getLeanEproms35k() {
  static const LeanEpromBank bank = generateLeanEproms(35000.0);
  return bank;
}

const LeanEpromBank& getLeanEproms28k() {
  static const LeanEpromBank bank = generateLeanEproms(28000.0);
  return bank;
}

// ============================================================================
// Lemons HEX-V Shared 4096 x 8-bit 2732 EPROM Table
// ============================================================================
constexpr int VDSV_EPROM_LEN = 4096;

std::array<float, VDSV_EPROM_LEN> buildVdsVEpromTable() {
  std::array<float, VDSV_EPROM_LEN> tbl{};
  std::array<float, VDSV_EPROM_LEN> raw{};
  constexpr double nominalRate = 25000.0;
  constexpr std::array<double, 23> modesHz = {
      1787.0, 2039.0, 2341.0, 2617.0, 2927.0, 3251.0, 3583.0, 3919.0, 4283.0, 4649.0,
      5021.0, 5437.0, 5861.0, 6311.0, 6763.0, 7247.0, 7741.0, 8269.0, 8821.0, 9403.0,
      10007.0, 10663.0, 11317.0};

  uint32_t seed = 0x5d551981u;
  auto nextRand = [&seed]() noexcept -> double {
    seed = seed * 1664525u + 1013904223u;
    return (static_cast<double>(seed) / 4294967295.0) * 2.0 - 1.0;
  };

  double hpfPrevIn = 0.0;
  double hpfPrevOut = 0.0;
  double peak = 0.0;

  for (int i = 0; i < VDSV_EPROM_LEN; ++i) {
    const double t = static_cast<double>(i) / nominalRate;
    double acc = 0.0;
    for (size_t m = 0; m < modesHz.size(); ++m) {
      const double f = modesHz[m];
      const double dm = static_cast<double>(m);
      const double fm = std::sin(TWO_PI * (f * 0.37) * t + dm * 0.9) * 0.45;
      acc += std::cos(TWO_PI * f * t + fm + dm * 1.73) * (1.0 - dm * 0.022);
    }
    const double noiseGrain = nextRand() * 3.8;
    const double combined = acc * 0.14 + noiseGrain * 0.32;

    constexpr double alpha = 0.78;
    hpfPrevOut = alpha * (hpfPrevOut + combined - hpfPrevIn);
    hpfPrevIn = combined;

    const int edgeDist = std::min(i, VDSV_EPROM_LEN - 1 - i);
    const double edgeWin = edgeDist < 64
                             ? 0.5 - 0.5 * std::cos((PI * static_cast<double>(edgeDist)) / 64.0)
                             : 1.0;
    const double shaped = hpfPrevOut * edgeWin;
    raw[static_cast<size_t>(i)] = static_cast<float>(shaped);
    const double ap = std::abs(shaped);
    if (ap > peak) peak = ap;
  }

  const double inv = peak > 0.0 ? 1.0 / peak : 1.0;
  for (int i = 0; i < VDSV_EPROM_LEN; ++i) {
    const double scaled = clamp(static_cast<double>(raw[static_cast<size_t>(i)]) * inv, -1.0, 1.0) * 127.0;
    tbl[static_cast<size_t>(i)] = static_cast<float>(std::floor(scaled + 0.5) / 127.0);
  }
  return tbl;
}

const std::array<float, VDSV_EPROM_LEN>& getVdsVEpromTable() {
  static const std::array<float, VDSV_EPROM_LEN> table = buildVdsVEpromTable();
  return table;
}

constexpr std::array<int, 16> VDSV_DEFAULT_MIDI_NOTES = {
    36, 38, 43, 45, 48, 42, 49,
    46, 51, 52, 55, 39, 37, 41, 47, 50};

constexpr std::array<VdsChannelParams, 16> VDSV_DEFAULT_CHANNEL_PARAMS = {{
    {true,  false, 36, 0.34,  0.62, 0.48, 0.55, 0.14, 0.72, 0.92,  0.00, {}}, // bd
    {true,  false, 38, 0.48,  0.28, 0.38, 0.68, 0.64, 0.45, 0.88,  0.00, {}}, // sd
    {true,  false, 43, 0.30,  0.68, 0.56, 0.58, 0.16, 0.55, 0.82,  0.00, {}}, // lt
    {true,  false, 45, 0.48,  0.64, 0.52, 0.62, 0.18, 0.58, 0.82,  0.00, {}}, // mt
    {true,  false, 48, 0.68,  0.60, 0.48, 0.68, 0.20, 0.62, 0.82,  0.00, {}}, // ht
    {true,  true,  42, 0.58,  0.08, 0.24, 0.78, 0.44, 0.40, 0.78,  0.00, {}}, // hh
    {true,  true,  49, 0.48,  0.00, 0.78, 0.82, 0.38, 0.52, 0.80,  0.00, {}}, // cy
    {false, true,  46, 0.54,  0.04, 0.66, 0.80, 0.42, 0.42, 0.78,  0.00, {}}, // p8 (Open Hat slot)
    {false, true,  51, 0.62,  0.00, 0.84, 0.84, 0.30, 0.70, 0.80,  0.00, {}}, // p9 (Ride slot)
    {false, true,  52, 0.36, -0.14, 0.72, 0.76, 0.52, 0.45, 0.80,  0.00, {}}, // p10 (China slot)
    {false, true,  55, 0.74,  0.06, 0.44, 0.88, 0.36, 0.50, 0.76,  0.00, {}}, // p11 (Splash slot)
    {false, false, 39, 0.55,  0.05, 0.34, 0.76, 0.86, 0.68, 0.82,  0.00, {}}, // p12 (Clap slot)
    {false, false, 37, 0.76,  0.18, 0.18, 0.82, 0.32, 0.78, 0.80,  0.00, {}}, // p13 (Rim slot)
    {false, false, 41, 0.22,  0.65, 0.62, 0.52, 0.14, 0.52, 0.82,  0.00, {}}, // p14 (Floor Tom)
    {false, false, 47, 0.58,  0.62, 0.50, 0.65, 0.18, 0.60, 0.82,  0.00, {}}, // p15 (Mid-Hi Tom)
    {false, false, 50, 0.78,  0.55, 0.42, 0.72, 0.22, 0.64, 0.82,  0.00, {}}, // p16 (Hi Perc)
}};

constexpr std::array<std::pair<double, double>, 16> VDSV_BASE_FREQ_RANGES = {{
    {34.0, 128.0},
    {98.0, 285.0},
    {50.0, 195.0},
    {72.0, 275.0},
    {108.0, 415.0},
    {240.0, 920.0},
    {190.0, 760.0},
    {36.0, 560.0},
    {36.0, 560.0},
    {36.0, 560.0},
    {36.0, 560.0},
    {36.0, 560.0},
    {36.0, 560.0},
    {36.0, 560.0},
    {36.0, 560.0},
    {36.0, 560.0},
}};

} // namespace

// ============================================================================
// 1. D808DrumMachine Implementation
// ============================================================================
void D808DrumMachine::BilinearBpf3::configure(double fs) noexcept {
  if (cachedSr_ == fs) return;
  cachedSr_ = fs;
  const double c = 2.0 * fs;
  fosPole_ = (c + pRe1_) / (c - pRe1_);

  const double denom = (c - pRe0_) * (c - pRe0_) + pIm0_ * pIm0_;
  const double pReZ = (c * c - (pRe0_ * pRe0_ + pIm0_ * pIm0_)) / denom;
  const double pImZ = (2.0 * pIm0_ * c) / denom;
  b1_ = 2.0 * pReZ;
  b2_ = -(pReZ * pReZ + pImZ * pImZ);

  const double zZeroD = (c + zRe0_) / (c - zRe0_);
  const double kD = (kS_ * (c - zRe0_) * c) / ((c - pRe1_) * denom);
  a0_ = kD;
  a1_ = -kD * (zZeroD - 1.0);
  a2_ = -kD * zZeroD;
}

double D808DrumMachine::BilinearBpf3::process(double x, double sampleRate) noexcept {
  configure(sampleRate);
  const double fosOut = x - fosX1_ + fosPole_ * fosY1_;
  fosX1_ = x;
  fosY1_ = fosOut;

  const double out = a0_ * fosOut + s1_;
  s1_ = a1_ * fosOut + b1_ * out + s2_;
  s2_ = a2_ * fosOut + b2_ * out;
  return out;
}

int D808DrumMachine::voiceIndex(std::string_view id) noexcept {
  for (int i = 0; i < VOICE_COUNT; ++i) {
    if (D808_VOICES[static_cast<size_t>(i)] == id) return i;
  }
  return -1;
}

static uint8_t parseChokeGroupStr(std::string_view s) noexcept {
  if (s == "g1" || s == "G1") return 1;
  if (s == "g2" || s == "G2") return 2;
  if (s == "g3" || s == "G3") return 3;
  if (s == "g4" || s == "G4") return 4;
  return 0;
}

D808DrumMachine::D808DrumMachine() {
  chokeMult_.fill(1.0);
  for (int i = 0; i < 16; ++i) {
    accents_[static_cast<size_t>(i)] = (i % 4 == 0);
  }
  for (int s : {0, 3, 6, 10, 12}) pattern_[BD][static_cast<size_t>(s)] = true;
  for (int s : {4, 12}) pattern_[SD][static_cast<size_t>(s)] = true;
  for (int s : {0, 2, 4, 6, 8, 10, 12, 14, 15}) pattern_[CH][static_cast<size_t>(s)] = true;
  for (int s : {2, 10}) pattern_[OH][static_cast<size_t>(s)] = true;
  for (int s : {4, 12}) pattern_[CP][static_cast<size_t>(s)] = true;
  for (int s : {1, 7, 11}) pattern_[CB][static_cast<size_t>(s)] = true;
}

void D808DrumMachine::silenceVoice(int voiceIdx) noexcept {
  switch (voiceIdx) {
    case BD: kick_.stop(); break;
    case SD: snare_.stop(); break;
    case LT: toms_[0].stop(); break;
    case MT: toms_[1].stop(); break;
    case HT: toms_[2].stop(); break;
    case RS: rim_.stop(); break;
    case CP: clap_.stop(); break;
    case CB: cowbell_.stop(); break;
    case CY: cymbal_.stop(); break;
    case OH: openHat_.stop(); break;
    case CH: closedHat_.stop(); break;
    default: break;
  }
}

void D808DrumMachine::setEnvironment(const EnvironmentState& env) {
  envImpact_ = env;
}

void D808DrumMachine::triggerVoice(int voiceIdx, double velocity) noexcept {
  if (voiceIdx < 0 || voiceIdx >= VOICE_COUNT) return;
  const uint8_t grp = chokeGroup_[static_cast<size_t>(voiceIdx)];
  if (grp > 0) {
    for (int other = 0; other < VOICE_COUNT; ++other) {
      if (other != voiceIdx && chokeGroup_[static_cast<size_t>(other)] == grp) {
        chokeFading_[static_cast<size_t>(other)] = 1u;
      }
    }
  }
  chokeFading_[static_cast<size_t>(voiceIdx)] = 0u;
  chokeMult_[static_cast<size_t>(voiceIdx)] = 1.0;

  const double vel = clamp(velocity, 0.2, 1.35);
  switch (voiceIdx) {
    case BD: kick_.hit(vel); break;
    case SD: snare_.hit(vel); break;
    case LT: toms_[0].hit(vel); break;
    case MT: toms_[1].hit(vel); break;
    case HT: toms_[2].hit(vel); break;
    case RS: rim_.hit(vel); break;
    case CP: clap_.hit(vel); break;
    case CB: cowbell_.hit(vel); break;
    case CY: cymbal_.hit(vel); break;
    case OH: openHat_.hit(vel); break;
    case CH:
      closedHat_.hit(vel);
      openHat_.drain();  // the closed hat drains the open hat capacitor
      break;
    default:
      break;
  }
}

void D808DrumMachine::triggerPad(const std::string& padId, double velocity) {
  const int idx = voiceIndex(padId);
  if (idx >= 0) triggerVoice(idx, velocity);
}

void D808DrumMachine::setPatternStep(
    int step, const std::string& voiceId, bool active, int accentTriState) {
  const int idx = voiceIndex(voiceId);
  if (step >= 0 && step < 16 && idx >= 0) {
    pattern_[static_cast<size_t>(idx)][static_cast<size_t>(step)] = active;
    if (accentTriState >= 0) accents_[static_cast<size_t>(step)] = (accentTriState != 0);
  }
}

void D808DrumMachine::setSequencerState(bool playing, double bpm) {
  seqPlaying_ = playing;
  bpm_ = clamp(bpm, 40.0, 240.0);
  if (playing) {
    currentStep_ = -1;
    stepSamples_ = 0.0;
    chain_.resetBarProgress();
  }
}

int D808DrumMachine::getCurrentStep() const {
  if (!seqPlaying_) return -1;
  return repeatActive_ ? lastAudibleStep_ : currentStep_;
}

void D808DrumMachine::setStepRepeat(bool active, int lengthSteps) {
  const int safeLen = (lengthSteps == 1 || lengthSteps == 2 || lengthSteps == 4 || lengthSteps == 8) ? lengthSteps : 2;
  if (active && !repeatActive_) {
    repeatAnchor_ = std::max(currentStep_, 0);
    // The anchor is already sounding. Keep the timer running through the loop.
    repeatSubStep_ = currentStep_ >= 0 ? 1 : 0;
    lastAudibleStep_ = currentStep_;
  } else if (!active && repeatActive_ && !repeatSlip_ && seqPlaying_ && currentStep_ >= 0) {
    currentStep_ = lastAudibleStep_;
  }
  int slot = 0;
  if (active && !repeatActive_) {
    chain_.hold();
  } else if (!active && repeatActive_ && chain_.release(slot)) {
    pattern_ = chainPatterns_[static_cast<size_t>(slot)];
    accents_ = chainAccents_[static_cast<size_t>(slot)];
  }
  repeatLen_ = safeLen;
  repeatActive_ = active;
}

void D808DrumMachine::clearPatternChainSlot(int slotIdx) {
  if (slotIdx < 0 || slotIdx >= 4) return;
  auto& p = chainPatterns_[static_cast<size_t>(slotIdx)];
  for (auto& row : p) row.fill(false);
  chainAccents_[static_cast<size_t>(slotIdx)].fill(false);
}

void D808DrumMachine::setPatternChainSlotStep(int slotIdx, int step, const std::string& voiceId, bool active, int accentTriState) {
  if (slotIdx < 0 || slotIdx >= 4 || step < 0 || step >= 16) return;
  const int idx = voiceIndex(voiceId);
  if (idx >= 0) {
    chainPatterns_[static_cast<size_t>(slotIdx)][static_cast<size_t>(idx)][static_cast<size_t>(step)] = active;
    if (accentTriState >= 0) chainAccents_[static_cast<size_t>(slotIdx)][static_cast<size_t>(step)] = (accentTriState != 0);
  }
}

void D808DrumMachine::setPatternChainConfig(bool enabled, int activeSlot, const std::array<bool, 4>& populated, const std::array<int, 4>& repeatCounts) {
  chain_.configure(enabled, activeSlot, populated, repeatCounts);
}

bool D808DrumMachine::getClockPosition(double sampleRate, SequencerClockPosition& out) const {
  if (!seqPlaying_ || currentStep_ < 0) return false;
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);
  out = StepClock::straight(currentStep_, stepSamples_ / std::max(1.,base16th), swing_);
  return true;
}

void D808DrumMachine::alignClockPosition(int step, double frac, double sampleRate) {
  if (!seqPlaying_) return;
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);
  const auto pos = StepClock::swung(step,frac,swing_);
  currentStep_ = pos.step;
  stepSamples_ = pos.frac * base16th;
}

void D808DrumMachine::setParam(const std::string& key, const ParamVal& value) {
  if (key == "revision") {
    revision_ = (value.asString() == "boom_mod") ? Revision::BoomMod : Revision::Stock1980;
  } else if (key == "masterVol") {
    masterVol_ = value.asNumber(masterVol_);
  } else if (key == "accentLevel") {
    accentLevel_ = value.asNumber(accentLevel_);
  } else if (key == "bpm") {
    bpm_ = clamp(value.asNumber(bpm_), 40.0, 240.0);
  } else if (key == "swing") {
    swing_ = clamp(value.asNumber(swing_), 0.0, 0.4);
  } else if (key == "bdLevel") {
    bdLevel_ = value.asNumber(bdLevel_);
  } else if (key == "bdTone") {
    bdTone_ = value.asNumber(bdTone_);
  } else if (key == "bdDecay") {
    bdDecay_ = value.asNumber(bdDecay_);
  } else if (key == "sdLevel") {
    sdLevel_ = value.asNumber(sdLevel_);
  } else if (key == "sdTone") {
    sdTone_ = value.asNumber(sdTone_);
  } else if (key == "sdSnappy") {
    sdSnappy_ = value.asNumber(sdSnappy_);
  } else if (key == "ltLevel") {
    ltLevel_ = value.asNumber(ltLevel_);
  } else if (key == "ltTuning") {
    ltTuning_ = value.asNumber(ltTuning_);
  } else if (key == "ltConga") {
    ltConga_ = value.asBool();
  } else if (key == "mtLevel") {
    mtLevel_ = value.asNumber(mtLevel_);
  } else if (key == "mtTuning") {
    mtTuning_ = value.asNumber(mtTuning_);
  } else if (key == "mtConga") {
    mtConga_ = value.asBool();
  } else if (key == "htLevel") {
    htLevel_ = value.asNumber(htLevel_);
  } else if (key == "htTuning") {
    htTuning_ = value.asNumber(htTuning_);
  } else if (key == "htConga") {
    htConga_ = value.asBool();
  } else if (key == "rsLevel") {
    rsLevel_ = value.asNumber(rsLevel_);
  } else if (key == "rsClaves") {
    rsClaves_ = value.asBool();
  } else if (key == "cpLevel") {
    cpLevel_ = value.asNumber(cpLevel_);
  } else if (key == "cbLevel") {
    cbLevel_ = value.asNumber(cbLevel_);
  } else if (key == "cyLevel") {
    cyLevel_ = value.asNumber(cyLevel_);
  } else if (key == "cyTone") {
    cyTone_ = value.asNumber(cyTone_);
  } else if (key == "cyDecay") {
    cyDecay_ = value.asNumber(cyDecay_);
  } else if (key == "ohLevel") {
    ohLevel_ = value.asNumber(ohLevel_);
  } else if (key == "ohDecay") {
    ohDecay_ = value.asNumber(ohDecay_);
  } else if (key == "chLevel") {
    chLevel_ = value.asNumber(chLevel_);
  } else if (key.size() > 5 && key.compare(key.size() - 5, 5, "Choke") == 0) {
    const int idx = voiceIndex(std::string_view(key).substr(0, key.size() - 5));
    if (idx >= 0) chokeGroup_[static_cast<size_t>(idx)] = parseChokeGroupStr(value.asString());
  }
}

void D808DrumMachine::stopAllVoices() {
  seqPlaying_ = false;
  repeatActive_ = false;
  for (int v = 0; v < VOICE_COUNT; ++v) silenceVoice(v);
}

bool D808DrumMachine::hasActiveAudio() const {
  return seqPlaying_ || kick_.on() || snare_.on() || toms_[0].on() || toms_[1].on() || toms_[2].on() ||
         rim_.on() || clap_.on() || cowbell_.on() || closedHat_.on() || openHat_.on() || cymbal_.on();
}

void D808DrumMachine::process(float* outL, float* outR, int numSamples, double sampleRate) {
  if (numSamples <= 0 || sampleRate <= 0.0 || !outL || !outR) return;

  const CircuitEnvFactors envF = computeCircuitEnvFactors(envImpact_, 0.35, 0.75, 0.15);
  const bool isBoom = (revision_ == Revision::BoomMod);
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);

  const double pitch = std::pow(2.0, envF.pitchOffsetSemis / 12.0);
  const double time = envF.envTimeMult;
  // Boom mod: larger network capacitors and more feedback.
  kick_.set(bdLevel_, bdTone_, bdDecay_, isBoom ? 2.2 : 1.0, isBoom ? pitch * 0.85 : pitch, time, envF.cutoffMult, sampleRate);
  snare_.set(sdLevel_, sdTone_, sdSnappy_, pitch, time, sampleRate);
  toms_[0].set(Voices808::kToms[0], ltLevel_, ltTuning_, ltConga_, pitch, time, sampleRate);
  toms_[1].set(Voices808::kToms[1], mtLevel_, mtTuning_, mtConga_, pitch, time, sampleRate);
  toms_[2].set(Voices808::kToms[2], htLevel_, htTuning_, htConga_, pitch, time, sampleRate);
  rim_.set(rsLevel_, rsClaves_, pitch, time, sampleRate);
  clap_.set(Voices808::kClap, cpLevel_, time, sampleRate);
  cowbell_.set(cbLevel_, pitch, time, sampleRate);
  closedHat_.set(Voices808::kClosedHat, chLevel_, 0.0, time, sampleRate);
  openHat_.set(Voices808::kOpenHat, ohLevel_, ohDecay_, time, sampleRate);
  cymbal_.set(cyLevel_, cyTone_, cyDecay_, time, sampleRate);
  const double humInc = envF.humLevel > 0.0 ? 50.0 / sampleRate : 0.0;

  for (size_t m = 0; m < 6; ++m) {
    metalDts_[m] = (metalFreqs_[m] * pitch) / sampleRate;
  }

  for (int i = 0; i < numSamples; ++i) {
    if (seqPlaying_) {
      if (stepSamples_ <= 0.0) {
        const int prevStep = currentStep_;
        currentStep_ = (currentStep_ + 1) & 15;
        if ((!repeatActive_ || repeatSlip_) && prevStep == 15 && currentStep_ == 0) {
          int nextSlot = -1;
          if (chain_.advanceOnBarWrap(nextSlot) && nextSlot >= 0 && nextSlot < 4) {
            pattern_ = chainPatterns_[static_cast<size_t>(nextSlot)];
            accents_ = chainAccents_[static_cast<size_t>(nextSlot)];
          }
        }
        int playStep = currentStep_;
        if (repeatActive_) {
          playStep = (repeatAnchor_ + (repeatSubStep_ % repeatLen_)) & 15;
          repeatSubStep_ = (repeatSubStep_ + 1) % repeatLen_;
        }
        lastAudibleStep_ = playStep;
        const size_t stepIdx = static_cast<size_t>(playStep);
        const double acc = accents_[stepIdx] ? 1.0 + accentLevel_ * 0.35 : 0.85;
        for (int v = 0; v < VOICE_COUNT; ++v) {
          if (pattern_[static_cast<size_t>(v)][stepIdx]) {
            triggerVoice(v, acc);
          }
        }
        const bool isEven = (currentStep_ & 1) == 0;
        const double swingFactor = isEven ? 1.0 + swing_ : 1.0 - swing_;
        stepSamples_ += base16th * swingFactor;
      }
      stepSamples_ -= 1.0;
    }

    const double nWhite = noise_.nextWhite();

    const double nPink = noise_.nextPink();
    const double bdOut = kick_.on() ? kick_.next() : 0.0;
    const double sdOut = snare_.on() ? snare_.next(nWhite) : 0.0;
    const double ltOut = toms_[0].on() ? toms_[0].next(nPink) : 0.0;
    const double mtOut = toms_[1].on() ? toms_[1].next(nPink) : 0.0;
    const double htOut = toms_[2].on() ? toms_[2].next(nPink) : 0.0;
    const double rsOut = rim_.on() ? rim_.next() : 0.0;
    const double cpOut = clap_.on() ? clap_.next(nWhite) : 0.0;

    // Six square oscillators feed the cowbell, both hats and the cymbal.
    double cbOut = 0.0;
    double chOut = 0.0;
    double ohOut = 0.0;
    double cyOut = 0.0;
    const bool hatsOn = closedHat_.on() || openHat_.on() || cymbal_.on();
    if (hatsOn || cowbell_.on()) {
      std::array<double, 6> square{};
      double metal = 0.0;
      constexpr double w = 0.4798;
      for (size_t m = 0; m < 6; ++m) {
        const double dt = metalDts_[m];
        double p = metalPhases_[m] + dt;
        if (p >= 1.0) p -= 1.0;
        metalPhases_[m] = p;
        const double pwEdge = p >= w ? p - w : p - w + 1.0;
        square[m] = (p < w ? 1.0 : -1.0) + polyBlep(p, dt) - polyBlep(pwEdge, dt);
        metal += square[m];
      }
      if (cowbell_.on()) cbOut = cowbell_.next(square[4], square[5]);
      if (hatsOn) {
        // Lower band for the cymbal body only, upper band for the hats and the cymbal shimmer.
        const double lowBand = metalBpf1_.process(metal * 0.15, sampleRate);
        const double highBand = metalBpf2_.process(metal * 0.15, sampleRate);
        if (closedHat_.on()) chOut = closedHat_.next(highBand);
        if (openHat_.on()) ohOut = openHat_.next(highBand);
        if (cymbal_.on()) cyOut = cymbal_.next(lowBand, highBand);
      }
    }

    double hum = 0.0;
    if (envF.humLevel > 0.0) {
      humPhase_ += humInc;
      if (humPhase_ >= 1.0) humPhase_ -= std::floor(humPhase_);
      hum = std::sin(humPhase_ * TWO_PI) * envF.humLevel;
    }

    const double chokeDec = 1.0 / std::max(1.0, std::round(0.004 * sampleRate));
    for (int v = 0; v < VOICE_COUNT; ++v) {
      const size_t vu = static_cast<size_t>(v);
      if (chokeFading_[vu]) {
        chokeMult_[vu] = std::max(0.0, chokeMult_[vu] - chokeDec);
        if (chokeMult_[vu] <= 0.0) {
          chokeFading_[vu] = 0u;
          silenceVoice(v);
        }
      }
    }

    const double mix =
        bdOut * chokeMult_[BD] + sdOut * chokeMult_[SD] + ltOut * chokeMult_[LT] +
        mtOut * chokeMult_[MT] + htOut * chokeMult_[HT] + rsOut * chokeMult_[RS] +
        cpOut * chokeMult_[CP] + cbOut * chokeMult_[CB] + chOut * chokeMult_[CH] +
        ohOut * chokeMult_[OH] + cyOut * chokeMult_[CY] + hum;
    const float finalSample = static_cast<float>(safeAudioRail(mix * masterVolToGain(masterVol_)));

    outL[i] += finalSample;
    outR[i] += finalSample;
  }
}

// ============================================================================
// 2. D909DrumMachine Implementation
// ============================================================================
int D909DrumMachine::voiceIndex(std::string_view id) noexcept {
  for (int i = 0; i < VOICE_COUNT; ++i) {
    if (D909_VOICES[static_cast<size_t>(i)] == id) return i;
  }
  return -1;
}

D909DrumMachine::D909DrumMachine() {
  const auto& memories = getD909CymbalMemories();
  for (size_t v = 0; v < memories.size(); ++v) {
    cymMem_[v] = memories[v].data();
    cymLen_[v] = static_cast<int>(memories[v].size());
  }

  chokeMult_.fill(1.0);
  for (int i = 0; i < 16; ++i) {
    accents_[static_cast<size_t>(i)] = (i % 4 == 0);
  }
  for (int s : {0, 4, 8, 12}) pattern_[BD][static_cast<size_t>(s)] = true;
  for (int s : {4, 12}) pattern_[SD][static_cast<size_t>(s)] = true;
  for (int s : {2, 6, 10, 14}) pattern_[OH][static_cast<size_t>(s)] = true;
  for (int s : {0, 1, 3, 4, 5, 7, 8, 9, 11, 12, 13, 15}) pattern_[CH][static_cast<size_t>(s)] = true;
  for (int s : {14}) pattern_[RS][static_cast<size_t>(s)] = true;
  for (int s : {4, 12}) pattern_[CP][static_cast<size_t>(s)] = true;
  for (int s : {0}) pattern_[CR][static_cast<size_t>(s)] = true;
}

void D909DrumMachine::silenceVoice(int voiceIdx) noexcept {
  switch (voiceIdx) {
    case BD: kick_.stop(); break;
    case SD: snare_.stop(); break;
    case LT: toms_[0].stop(); break;
    case MT: toms_[1].stop(); break;
    case HT: toms_[2].stop(); break;
    case RS: rim_.stop(); break;
    case CP: clap_.stop(); break;
    case CH: chPos_ = -1.0; chEnv_ = 0.0; break;
    case OH: ohPos_ = -1.0; ohEnv_ = 0.0; break;
    case CR: crPos_ = -1.0; crEnv_ = 0.0; break;
    case RD: rdPos_ = -1.0; rdEnv_ = 0.0; break;
    default: break;
  }
}

void D909DrumMachine::setEnvironment(const EnvironmentState& env) {
  envImpact_ = env;
}

void D909DrumMachine::triggerVoice(int voiceIdx, double velocity) noexcept {
  if (voiceIdx < 0 || voiceIdx >= VOICE_COUNT) return;
  const uint8_t grp = chokeGroup_[static_cast<size_t>(voiceIdx)];
  if (grp > 0) {
    for (int other = 0; other < VOICE_COUNT; ++other) {
      if (other != voiceIdx && chokeGroup_[static_cast<size_t>(other)] == grp) {
        chokeFading_[static_cast<size_t>(other)] = 1u;
      }
    }
  }
  chokeFading_[static_cast<size_t>(voiceIdx)] = 0u;
  chokeMult_[static_cast<size_t>(voiceIdx)] = 1.0;

  const double vel = clamp(velocity, 0.2, 1.35);
  switch (voiceIdx) {
    case BD: kick_.hit(vel); break;
    case SD: snare_.hit(vel); break;
    case LT: toms_[0].hit(vel); break;
    case MT: toms_[1].hit(vel); break;
    case HT: toms_[2].hit(vel); break;
    case RS: rim_.hit(vel); break;
    case CP: clap_.hit(vel); break;
    case CH:
      chPos_ = 0.0;
      chEnv_ = 0.85 * vel;
      ohEnv_ *= 0.04;
      break;
    case OH:
      ohPos_ = 0.0;
      ohEnv_ = 0.85 * vel;
      break;
    case CR:
      crPos_ = 0.0;
      crEnv_ = 0.85 * vel;
      break;
    case RD:
      rdPos_ = 0.0;
      rdEnv_ = 0.85 * vel;
      break;
    default:
      break;
  }
}

void D909DrumMachine::triggerPad(const std::string& padId, double velocity) {
  const int idx = voiceIndex(padId);
  if (idx >= 0) triggerVoice(idx, velocity);
}

void D909DrumMachine::setPatternStep(
    int step, const std::string& voiceId, bool active, int accentTriState) {
  const int idx = voiceIndex(voiceId);
  if (step >= 0 && step < 16 && idx >= 0) {
    pattern_[static_cast<size_t>(idx)][static_cast<size_t>(step)] = active;
    if (accentTriState >= 0) accents_[static_cast<size_t>(step)] = (accentTriState != 0);
  }
}

void D909DrumMachine::setSequencerState(bool playing, double bpm) {
  seqPlaying_ = playing;
  bpm_ = clamp(bpm, 40.0, 240.0);
  if (playing) {
    currentStep_ = -1;
    stepSamples_ = 0.0;
    chain_.resetBarProgress();
  }
}

int D909DrumMachine::getCurrentStep() const {
  if (!seqPlaying_) return -1;
  return repeatActive_ ? lastAudibleStep_ : currentStep_;
}

void D909DrumMachine::setStepRepeat(bool active, int lengthSteps) {
  const int safeLen = (lengthSteps == 1 || lengthSteps == 2 || lengthSteps == 4 || lengthSteps == 8) ? lengthSteps : 2;
  if (active && !repeatActive_) {
    repeatAnchor_ = std::max(currentStep_, 0);
    // The anchor is already sounding. Keep the timer running through the loop.
    repeatSubStep_ = currentStep_ >= 0 ? 1 : 0;
    lastAudibleStep_ = currentStep_;
  } else if (!active && repeatActive_ && !repeatSlip_ && seqPlaying_ && currentStep_ >= 0) {
    currentStep_ = lastAudibleStep_;
  }
  int slot = 0;
  if (active && !repeatActive_) {
    chain_.hold();
  } else if (!active && repeatActive_ && chain_.release(slot)) {
    pattern_ = chainPatterns_[static_cast<size_t>(slot)];
    accents_ = chainAccents_[static_cast<size_t>(slot)];
  }
  repeatLen_ = safeLen;
  repeatActive_ = active;
}

void D909DrumMachine::clearPatternChainSlot(int slotIdx) {
  if (slotIdx < 0 || slotIdx >= 4) return;
  auto& p = chainPatterns_[static_cast<size_t>(slotIdx)];
  for (auto& row : p) row.fill(false);
  chainAccents_[static_cast<size_t>(slotIdx)].fill(false);
}

void D909DrumMachine::setPatternChainSlotStep(int slotIdx, int step, const std::string& voiceId, bool active, int accentTriState) {
  if (slotIdx < 0 || slotIdx >= 4 || step < 0 || step >= 16) return;
  const int idx = voiceIndex(voiceId);
  if (idx >= 0) {
    chainPatterns_[static_cast<size_t>(slotIdx)][static_cast<size_t>(idx)][static_cast<size_t>(step)] = active;
    if (accentTriState >= 0) chainAccents_[static_cast<size_t>(slotIdx)][static_cast<size_t>(step)] = (accentTriState != 0);
  }
}

void D909DrumMachine::setPatternChainConfig(bool enabled, int activeSlot, const std::array<bool, 4>& populated, const std::array<int, 4>& repeatCounts) {
  chain_.configure(enabled, activeSlot, populated, repeatCounts);
}

bool D909DrumMachine::getClockPosition(double sampleRate, SequencerClockPosition& out) const {
  if (!seqPlaying_ || currentStep_ < 0) return false;
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);
  out = StepClock::straight(currentStep_, stepSamples_ / std::max(1.,base16th), shuffle_);
  return true;
}

void D909DrumMachine::alignClockPosition(int step, double frac, double sampleRate) {
  if (!seqPlaying_) return;
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);
  const auto pos = StepClock::swung(step,frac,shuffle_);
  currentStep_ = pos.step;
  stepSamples_ = pos.frac * base16th;
}

void D909DrumMachine::setParam(const std::string& key, const ParamVal& value) {
  if (key == "revision") {
    revision_ = (value.asString() == "techno_clip") ? Revision::TechnoClip : Revision::Stock1983;
  } else if (key == "masterVol") {
    masterVol_ = value.asNumber(masterVol_);
  } else if (key == "accentLevel") {
    accentLevel_ = value.asNumber(accentLevel_);
  } else if (key == "bpm") {
    bpm_ = clamp(value.asNumber(bpm_), 40.0, 240.0);
  } else if (key == "shuffle") {
    shuffle_ = clamp(value.asNumber(shuffle_), 0.0, 0.38);
  } else if (key == "bdLevel") {
    bdLevel_ = value.asNumber(bdLevel_);
  } else if (key == "bdTune") {
    bdTune_ = value.asNumber(bdTune_);
  } else if (key == "bdAttack") {
    bdAttack_ = value.asNumber(bdAttack_);
  } else if (key == "bdDecay") {
    bdDecay_ = value.asNumber(bdDecay_);
  } else if (key == "sdLevel") {
    sdLevel_ = value.asNumber(sdLevel_);
  } else if (key == "sdTune") {
    sdTune_ = value.asNumber(sdTune_);
  } else if (key == "sdTone") {
    sdTone_ = value.asNumber(sdTone_);
  } else if (key == "sdSnappy") {
    sdSnappy_ = value.asNumber(sdSnappy_);
  } else if (key == "ltLevel") {
    ltLevel_ = value.asNumber(ltLevel_);
  } else if (key == "ltTune") {
    ltTune_ = value.asNumber(ltTune_);
  } else if (key == "ltDecay") {
    ltDecay_ = value.asNumber(ltDecay_);
  } else if (key == "mtLevel") {
    mtLevel_ = value.asNumber(mtLevel_);
  } else if (key == "mtTune") {
    mtTune_ = value.asNumber(mtTune_);
  } else if (key == "mtDecay") {
    mtDecay_ = value.asNumber(mtDecay_);
  } else if (key == "htLevel") {
    htLevel_ = value.asNumber(htLevel_);
  } else if (key == "htTune") {
    htTune_ = value.asNumber(htTune_);
  } else if (key == "htDecay") {
    htDecay_ = value.asNumber(htDecay_);
  } else if (key == "rsLevel") {
    rsLevel_ = value.asNumber(rsLevel_);
  } else if (key == "cpLevel") {
    cpLevel_ = value.asNumber(cpLevel_);
  } else if (key == "chLevel") {
    chLevel_ = value.asNumber(chLevel_);
  } else if (key == "chDecay") {
    chDecay_ = value.asNumber(chDecay_);
  } else if (key == "ohLevel") {
    ohLevel_ = value.asNumber(ohLevel_);
  } else if (key == "ohDecay") {
    ohDecay_ = value.asNumber(ohDecay_);
  } else if (key == "crLevel") {
    crLevel_ = value.asNumber(crLevel_);
  } else if (key == "crTune") {
    crTune_ = value.asNumber(crTune_);
  } else if (key == "rdLevel") {
    rdLevel_ = value.asNumber(rdLevel_);
  } else if (key == "rdTune") {
    rdTune_ = value.asNumber(rdTune_);
  } else if (key.size() > 5 && key.compare(key.size() - 5, 5, "Choke") == 0) {
    const int idx = voiceIndex(std::string_view(key).substr(0, key.size() - 5));
    if (idx >= 0) chokeGroup_[static_cast<size_t>(idx)] = parseChokeGroupStr(value.asString());
  }
}

void D909DrumMachine::stopAllVoices() {
  seqPlaying_ = false;
  repeatActive_ = false;
  kick_.stop();
  snare_.stop();
  for (auto& tom : toms_) tom.stop();
  rim_.stop();
  clap_.stop();
  chPos_ = -1.0;
  ohPos_ = -1.0;
  crPos_ = -1.0;
  rdPos_ = -1.0;
  chEnv_ = 0.0;
  ohEnv_ = 0.0;
  crEnv_ = 0.0;
  rdEnv_ = 0.0;
  hatStage_.reset();
  cymStage_.reset();
}

bool D909DrumMachine::hasActiveAudio() const {
  if (seqPlaying_ || kick_.on() || snare_.on() || toms_[0].on() || toms_[1].on() || toms_[2].on() ||
      rim_.on() || clap_.on() ||
      (chPos_ >= 0.0 && chEnv_ > 0.001) || (ohPos_ >= 0.0 && ohEnv_ > 0.001) ||
      (crPos_ >= 0.0 && crEnv_ > 0.002) || (rdPos_ >= 0.0 && rdEnv_ > 0.002) ||
      hatStage_.active() || cymStage_.active()) {
    return true;
  }
  return false;
}

void D909DrumMachine::process(float* outL, float* outR, int numSamples, double sampleRate) {
  if (numSamples <= 0 || sampleRate <= 0.0 || !outL || !outR) return;

  const CircuitEnvFactors envF = computeCircuitEnvFactors(envImpact_, 0.3, 0.7, -0.1);
  const bool isTechno = (revision_ == Revision::TechnoClip);
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);
  const double pitchScale = std::pow(2.0, envF.pitchOffsetSemis / 12.0);

  const double envTime = envF.envTimeMult;
  kick_.set(bdLevel_, bdTune_, bdAttack_, bdDecay_, pitchScale, envTime, sampleRate);
  snare_.set(sdLevel_, sdTune_, sdTone_, sdSnappy_, pitchScale, envTime, sampleRate);
  toms_[0].set(Voices909::kToms[0], ltLevel_, ltTune_, ltDecay_, pitchScale, envTime, sampleRate);
  toms_[1].set(Voices909::kToms[1], mtLevel_, mtTune_, mtDecay_, pitchScale, envTime, sampleRate);
  toms_[2].set(Voices909::kToms[2], htLevel_, htTune_, htDecay_, pitchScale, envTime, sampleRate);
  rim_.set(rsLevel_, pitchScale, envTime, sampleRate);
  clap_.set(Voices909::kClap, cpLevel_, envTime, sampleRate);
  tomNoise_.set(Voices909::kTomNoiseHz, Voices909::kTomNoiseQ, sampleRate);

  // Hats: fixed clock, RC decay. Crash and ride: TUNE changes the clock, so pitch and length move together.
  hatStage_.configure(sampleRate);
  cymStage_.configure(sampleRate);
  const int cymOs = hatStage_.factor();
  const double osRate = sampleRate * cymOs;
  const double hatStep = Cymbals909::kHatClockHz / osRate;
  const double crStep = Cymbals909::crashClockHz(crTune_) / osRate;
  const double rdStep = Cymbals909::rideClockHz(rdTune_) / osRate;
  const double chCoeff = std::exp(-1.0 / (Cymbals909::closedDecaySec(chDecay_) * sampleRate));
  const double ohCoeff = std::exp(-1.0 / (Cymbals909::openDecaySec(ohDecay_) * sampleRate));

  for (int i = 0; i < numSamples; ++i) {
    if (seqPlaying_) {
      if (stepSamples_ <= 0.0) {
        const int prevStep = currentStep_;
        currentStep_ = (currentStep_ + 1) & 15;
        if ((!repeatActive_ || repeatSlip_) && prevStep == 15 && currentStep_ == 0) {
          int nextSlot = -1;
          if (chain_.advanceOnBarWrap(nextSlot) && nextSlot >= 0 && nextSlot < 4) {
            pattern_ = chainPatterns_[static_cast<size_t>(nextSlot)];
            accents_ = chainAccents_[static_cast<size_t>(nextSlot)];
          }
        }
        int playStep = currentStep_;
        if (repeatActive_) {
          playStep = (repeatAnchor_ + (repeatSubStep_ % repeatLen_)) & 15;
          repeatSubStep_ = (repeatSubStep_ + 1) % repeatLen_;
        }
        lastAudibleStep_ = playStep;
        const size_t stepIdx = static_cast<size_t>(playStep);
        const double acc = accents_[stepIdx] ? 1.0 + accentLevel_ * 0.35 : 0.85;
        for (int v = 0; v < VOICE_COUNT; ++v) {
          if (pattern_[static_cast<size_t>(v)][stepIdx]) {
            triggerVoice(v, acc);
          }
        }
        const bool isEven = (currentStep_ & 1) == 0;
        stepSamples_ += base16th * (isEven ? 1.0 + shuffle_ : 1.0 - shuffle_);
      }
      stepSamples_ -= 1.0;
    }

    const double nWhite = noise_.nextWhite();

    double bdOut = 0.0;
    if (kick_.on()) {
      bdOut = kick_.next(nWhite);
      if (isTechno) bdOut = fastTanh(bdOut * 2.4);
    }
    const double sdOut = snare_.on() ? snare_.next(nWhite) : 0.0;
    tomNoise_.push(nWhite);
    double tomOut = 0.0;
    for (size_t t = 0; t < 3; ++t) {
      if (toms_[t].on()) tomOut += toms_[t].next(tomNoise_.hp) * chokeMult_[LT + t];
    }
    const double rsOut = rim_.on() ? rim_.next() : 0.0;
    const double cpOut = clap_.on() ? clap_.next(nWhite) : 0.0;

    // Generated memories -> 6-bit DAC held between clock ticks -> decay VCA -> 4-pole output filter
    auto playMemory = [&](size_t v, double& pos, double gain, double step) noexcept {
      const int idx = static_cast<int>(pos);
      if (pos < 0.0 || idx >= cymLen_[v]) {
        pos = -1.0;
        return 0.0;
      }
      pos += step;
      return static_cast<double>(cymMem_[v][idx]) * gain;
    };
    if (chEnv_ <= 0.0005) chPos_ = -1.0;
    if (ohEnv_ <= 0.0005) ohPos_ = -1.0;
    double hatOut = 0.0;
    if (chPos_ >= 0.0 || ohPos_ >= 0.0 || hatStage_.active()) {
      const double chGain = chEnv_ * chLevel_ * chokeMult_[CH];
      const double ohGain = ohEnv_ * ohLevel_ * chokeMult_[OH];
      for (int k = 0; k < cymOs; ++k) {
        hatStage_.push(playMemory(Cymbals909::Closed, chPos_, chGain, hatStep) +
                       playMemory(Cymbals909::Open, ohPos_, ohGain, hatStep));
      }
      hatOut = hatStage_.read();
      chEnv_ *= chCoeff;
      ohEnv_ *= ohCoeff;
    }
    double cymOut = 0.0;
    if (crPos_ >= 0.0 || rdPos_ >= 0.0 || cymStage_.active()) {
      const double crGain = crEnv_ * crLevel_ * chokeMult_[CR];
      const double rdGain = rdEnv_ * rdLevel_ * chokeMult_[RD];
      for (int k = 0; k < cymOs; ++k) {
        cymStage_.push(playMemory(Cymbals909::Crash, crPos_, crGain, crStep) +
                       playMemory(Cymbals909::Ride, rdPos_, rdGain, rdStep));
      }
      cymOut = cymStage_.read();
    }

    const double mix = bdOut * chokeMult_[BD] + sdOut * chokeMult_[SD] + tomOut +
                       rsOut * chokeMult_[RS] + cpOut * chokeMult_[CP] + hatOut + cymOut;

    const double chokeDec = 1.0 / std::max(1.0, std::round(0.004 * sampleRate));
    for (int v = 0; v < VOICE_COUNT; ++v) {
      const size_t vu = static_cast<size_t>(v);
      if (chokeFading_[vu]) {
        chokeMult_[vu] = std::max(0.0, chokeMult_[vu] - chokeDec);
        if (chokeMult_[vu] <= 0.0) {
          chokeFading_[vu] = 0u;
          silenceVoice(v);
        }
      }
    }
    const float out = static_cast<float>(safeAudioRail(mix * masterVolToGain(masterVol_)));

    outL[i] += out;
    outR[i] += out;
  }
}

// ============================================================================
// 3. LeanDrumMachine Implementation
// ============================================================================
int LeanDrumMachine::voiceIndex(std::string_view id) noexcept {
  for (int i = 0; i < VOICE_COUNT; ++i) {
    if (LEAN_VOICES[static_cast<size_t>(i)] == id) return i;
  }
  return -1;
}

LeanDrumMachine::LeanDrumMachine() {
  // Warm both 35 kHz (LM-V) and 28 kHz (LM-V1) shared EPROM banks on construction
  // so revision switching never allocates or synthesizes on the audio thread.
  const LeanEpromBank& b35 = getLeanEproms35k();
  const LeanEpromBank& b28 = getLeanEproms28k();

  auto viewOf = [](const std::vector<float>& v) noexcept -> PcmView {
    return PcmView{v.data(), static_cast<int>(v.size())};
  };

  auto populateViews = [&](const LeanEpromBank& b, std::array<PcmView, VOICE_COUNT>& dst) {
    dst[BD] = viewOf(b.bd);
    dst[SD] = viewOf(b.sd);
    dst[SS] = viewOf(b.ss);
    dst[CH] = viewOf(b.hat);
    dst[OH] = viewOf(b.hat);
    dst[LT] = viewOf(b.lt);
    dst[MT] = viewOf(b.mt);
    dst[HT] = viewOf(b.ht);
    dst[CR] = viewOf(b.cr);
    dst[RD] = viewOf(b.rd);
    dst[CB] = viewOf(b.cb);
    dst[CP] = viewOf(b.cp);
    dst[CAB] = viewOf(b.cab);
    dst[TAM] = viewOf(b.tam);
    dst[CGA] = viewOf(b.cga);
  };
  populateViews(b35, bufs35k_);
  populateViews(b28, bufs28k_);

  // Align DSP default pans with paramRegistry.ts (all 0.0 center) so voices at UI PAN 0
  // are exact L == R center even before a preset or pan knob edit is applied.
  for (int idx = 0; idx < VOICE_COUNT; ++idx) {
    const size_t u = static_cast<size_t>(idx);
    levels_[u] = (idx == BD || idx == SD) ? 0.92 : 0.76;
    pans_[u] = 0.0;
    // Authentic 1982 LM-V schematic: 4-pole CEM3320 LPF with ~30 ms attack CV pulse is on Bass, Toms, and Conga ONLY.
    // Snare, Sidestick, Clap, Cowbell, Cabasa, Tambourine, Hats & Cymbals go straight through 4558 op-amps!
    voiceHasCem3320_[u] = (idx == BD || idx == LT || idx == MT || idx == HT || idx == CGA) ? 1u : 0u;
    voiceIsHat_[u] = (idx == CH || idx == OH) ? 1u : 0u;
  }

  chokeMult_.fill(1.0);
  for (int i = 0; i < 16; ++i) {
    accents_[static_cast<size_t>(i)] = (i == 0 || i == 4 || i == 8 || i == 12);
  }
  for (int s : {0, 6, 8, 10}) pattern_[BD][static_cast<size_t>(s)] = true;
  for (int s : {4, 12}) pattern_[SD][static_cast<size_t>(s)] = true;
  for (int s : {0, 2, 4, 6, 8, 10, 12, 14}) pattern_[CH][static_cast<size_t>(s)] = true;
  for (int s : {14}) pattern_[OH][static_cast<size_t>(s)] = true;
  for (int s : {4, 12}) pattern_[CP][static_cast<size_t>(s)] = true;
  for (int s : {1, 3, 5, 7, 9, 11, 13, 15}) pattern_[CAB][static_cast<size_t>(s)] = true;
  for (int s : {3, 11}) pattern_[CB][static_cast<size_t>(s)] = true;
}

void LeanDrumMachine::setEnvironment(const EnvironmentState& env) {
  envImpact_ = env;
}

void LeanDrumMachine::triggerVoice(int voiceIdx, double velocity) noexcept {
  if (voiceIdx < 0 || voiceIdx >= VOICE_COUNT) return;
  const uint8_t grp = chokeGroup_[static_cast<size_t>(voiceIdx)];
  if (grp > 0) {
    for (int other = 0; other < VOICE_COUNT; ++other) {
      if (other != voiceIdx && chokeGroup_[static_cast<size_t>(other)] == grp) {
        chokeFading_[static_cast<size_t>(other)] = 1u;
      }
    }
  }
  chokeFading_[static_cast<size_t>(voiceIdx)] = 0u;
  chokeMult_[static_cast<size_t>(voiceIdx)] = 1.0;

  auto& st = voices_[static_cast<size_t>(voiceIdx)];
  st.pos = 0.0;
  st.active = true;
  st.vel = clamp(velocity, 0.25, 1.3);
  matched_.trigger(voiceIdx);
  st.cemEnv = 1.0; // Trigger ~30 ms CEM3320 dynamic attack CV pulse
  if (voiceIdx == CH) {
    // U37 discharges the 1uF cap rapidly and chokes OH cleanly
    chActiveCap_ = true;
    ohActiveCap_ = false;
    voices_[OH].active = false;
    hatVcaCap_ = 1.0;
  } else if (voiceIdx == OH) {
    ohActiveCap_ = true;
    chActiveCap_ = false;
    voices_[CH].active = false;
    hatVcaCap_ = 1.0;
  }
}

void LeanDrumMachine::triggerPad(const std::string& padId, double velocity) {
  const int idx = voiceIndex(padId);
  if (idx >= 0) triggerVoice(idx, velocity);
}

void LeanDrumMachine::setPatternStep(
    int step, const std::string& voiceId, bool active, int accentTriState) {
  const int idx = voiceIndex(voiceId);
  if (step >= 0 && step < 16 && idx >= 0) {
    pattern_[static_cast<size_t>(idx)][static_cast<size_t>(step)] = active;
    if (accentTriState >= 0) accents_[static_cast<size_t>(step)] = (accentTriState != 0);
  }
}

void LeanDrumMachine::setSequencerState(bool playing, double bpm) {
  seqPlaying_ = playing;
  bpm_ = clamp(bpm, 40.0, 240.0);
  if (playing) {
    currentStep_ = -1;
    stepSamples_ = 0.0;
    chain_.resetBarProgress();
  }
}

int LeanDrumMachine::getCurrentStep() const {
  if (!seqPlaying_) return -1;
  return repeatActive_ ? lastAudibleStep_ : currentStep_;
}

void LeanDrumMachine::setStepRepeat(bool active, int lengthSteps) {
  const int safeLen = (lengthSteps == 1 || lengthSteps == 2 || lengthSteps == 4 || lengthSteps == 8) ? lengthSteps : 2;
  if (active && !repeatActive_) {
    repeatAnchor_ = std::max(currentStep_, 0);
    // The anchor is already sounding. Keep the timer running through the loop.
    repeatSubStep_ = currentStep_ >= 0 ? 1 : 0;
    lastAudibleStep_ = currentStep_;
  } else if (!active && repeatActive_ && !repeatSlip_ && seqPlaying_ && currentStep_ >= 0) {
    currentStep_ = lastAudibleStep_;
  }
  int slot = 0;
  if (active && !repeatActive_) {
    chain_.hold();
  } else if (!active && repeatActive_ && chain_.release(slot)) {
    pattern_ = chainPatterns_[static_cast<size_t>(slot)];
    accents_ = chainAccents_[static_cast<size_t>(slot)];
  }
  repeatLen_ = safeLen;
  repeatActive_ = active;
}

void LeanDrumMachine::clearPatternChainSlot(int slotIdx) {
  if (slotIdx < 0 || slotIdx >= 4) return;
  auto& p = chainPatterns_[static_cast<size_t>(slotIdx)];
  for (auto& row : p) row.fill(false);
  chainAccents_[static_cast<size_t>(slotIdx)].fill(false);
}

void LeanDrumMachine::setPatternChainSlotStep(int slotIdx, int step, const std::string& voiceId, bool active, int accentTriState) {
  if (slotIdx < 0 || slotIdx >= 4 || step < 0 || step >= 16) return;
  const int idx = voiceIndex(voiceId);
  if (idx >= 0) {
    chainPatterns_[static_cast<size_t>(slotIdx)][static_cast<size_t>(idx)][static_cast<size_t>(step)] = active;
    if (accentTriState >= 0) chainAccents_[static_cast<size_t>(slotIdx)][static_cast<size_t>(step)] = (accentTriState != 0);
  }
}

void LeanDrumMachine::setPatternChainConfig(bool enabled, int activeSlot, const std::array<bool, 4>& populated, const std::array<int, 4>& repeatCounts) {
  chain_.configure(enabled, activeSlot, populated, repeatCounts);
}

bool LeanDrumMachine::getClockPosition(double sampleRate, SequencerClockPosition& out) const {
  if (!seqPlaying_ || currentStep_ < 0) return false;
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);
  out = StepClock::straight(currentStep_, stepSamples_ / std::max(1.,base16th), shuffle_);
  return true;
}

void LeanDrumMachine::alignClockPosition(int step, double frac, double sampleRate) {
  if (!seqPlaying_) return;
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);
  const auto pos = StepClock::swung(step,frac,shuffle_);
  currentStep_ = pos.step;
  stepSamples_ = pos.frac * base16th;
}

void LeanDrumMachine::setParam(const std::string& key, const ParamVal& value) {
  const std::string_view sv(key);
  if (sv.starts_with("lvl_") || sv.starts_with("level.")) {
    const std::string_view id = sv.starts_with("lvl_") ? sv.substr(4) : sv.substr(6);
    const int idx = voiceIndex(id);
    if (idx >= 0) levels_[static_cast<size_t>(idx)] = value.asNumber(levels_[static_cast<size_t>(idx)]);
    return;
  }
  if (sv.starts_with("pan_") || sv.starts_with("pan.")) {
    const int idx = voiceIndex(sv.substr(4));
    if (idx >= 0) pans_[static_cast<size_t>(idx)] = clamp(value.asNumber(pans_[static_cast<size_t>(idx)]), -1.0, 1.0);
    return;
  }

  if (sv == "revision") {
    revision_ = (value.asString() == "lmv1_28khz") ? Revision::Lmv1_28kHz
                : (value.asString() == "lmv_matched") ? Revision::HardwareMatched : Revision::Lmv_35kHz;
  } else if (sv == "masterVol") {
    masterVol_ = value.asNumber(masterVol_);
  } else if (sv == "bpm") {
    bpm_ = clamp(value.asNumber(bpm_), 40.0, 240.0);
  } else if (sv == "shuffle") {
    shuffle_ = clamp(value.asNumber(shuffle_), 0.0, 0.4);
  } else if (sv == "hiHatDecay") {
    hiHatDecay_ = value.asNumber(hiHatDecay_);
  } else if (sv == "tuneBass") {
    tuneBass_ = value.asNumber(tuneBass_);
  } else if (sv == "tuneSnare") {
    tuneSnare_ = value.asNumber(tuneSnare_);
  } else if (sv == "tuneTom") {
    tuneTom_ = value.asNumber(tuneTom_);
  } else if (sv == "tuneConga") {
    tuneConga_ = value.asNumber(tuneConga_);
  } else if (sv.size() > 5 && sv.substr(sv.size() - 5) == "Choke") {
    const int idx = voiceIndex(sv.substr(0, sv.size() - 5));
    if (idx >= 0) chokeGroup_[static_cast<size_t>(idx)] = parseChokeGroupStr(value.asString());
  }
}

void LeanDrumMachine::stopAllVoices() {
  seqPlaying_ = false;
  repeatActive_ = false;
  hatVcaCap_ = 0.0;
  chActiveCap_ = false;
  ohActiveCap_ = false;
  for (auto& v : voices_) {
    v.active = false;
    v.pos = 0.0;
    v.cemEnv = 0.0;
    v.lp1 = v.lp2 = v.lp3 = v.lp4 = 0.0;
  }
}

bool LeanDrumMachine::hasActiveAudio() const {
  if (seqPlaying_) return true;
  for (int i = 0; i < VOICE_COUNT; ++i) {
    if (voices_[static_cast<size_t>(i)].active) return true;
  }
  return false;
}

void LeanDrumMachine::process(float* outL, float* outR, int numSamples, double sampleRate) {
  if (numSamples <= 0 || sampleRate <= 0.0 || !outL || !outR) return;

  const CircuitEnvFactors envF = computeCircuitEnvFactors(envImpact_, 0.15, 0.55, 0.0);
  const bool isLm1 = (revision_ == Revision::Lmv1_28kHz);
  const bool isMatched = (revision_ == Revision::HardwareMatched);
  const double epromRate = isLm1 ? 28000.0 : 35000.0;
  const auto& bufArr = isLm1 ? bufs28k_ : bufs35k_;
  const double hatLoopRestart = std::floor(0.22 * epromRate);
  const double baseStep = epromRate / sampleRate;
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);

  // U37 1uF Capacitor discharge rates through U91 CEM3360 VCA
  // The closed hat is fixed; the OH DECAY knob sets the open one (0.68 s at the default 0.45).
  const double ohDecaySec = isMatched ? LmvMatchedPlayer::kOpenHatSeconds : 0.08 + clamp(hiHatDecay_, 0.0, 1.0) * (4.0 / 3.0);
  const double chDecaySec = isMatched ? LmvMatchedPlayer::closedHatSeconds(hiHatDecay_) : 0.068;
  const double chCapDecay = std::exp(-1.0 / (chDecaySec * sampleRate));
  const double ohCapDecay = std::exp(-1.0 / (ohDecaySec * sampleRate));

  // CEM3320 ~30 ms attack CV pulse decay + 4558 op-amp anti-ultrasonic rolloff
  const double cemDecay = std::exp(-1.0 / (0.032 * sampleRate));
  const double opAmpLpHz = std::min(sampleRate * 0.43, isLm1 ? 11500.0 : 14800.0);
  const double opAmpCoeff = 1.0 - std::exp((-TWO_PI * opAmpLpHz) / sampleRate);

  const double bdMult = std::pow(2.0, tuneBass_ * 0.75);
  const double sdMult = std::pow(2.0, tuneSnare_ * 0.75);
  const double tomMult = std::pow(2.0, tuneTom_ * 0.8);
  const double cgaMult = std::pow(2.0, tuneConga_ * 0.8);

  for (int vIdx = 0; vIdx < VOICE_COUNT; ++vIdx) {
    const size_t u = static_cast<size_t>(vIdx);
    double pm = 1.0;
    if (vIdx == BD) pm = bdMult;
    else if (vIdx == SD || vIdx == SS) pm = sdMult;
    else if (vIdx == LT || vIdx == MT || vIdx == HT) pm = tomMult;
    else if (vIdx == CGA) pm = cgaMult;

    voicePitchMult_[u] = pm;
    voiceLpCoeff_[u] = opAmpCoeff;
    voiceGain_[u] = levels_[u];
    const double panAng = ((pans_[u] + 1.0) * PI) * 0.25;
    voicePanL_[u] = std::cos(panAng);
    voicePanR_[u] = std::sin(panAng);
  }

  if (isMatched) matched_.prepare(sampleRate, envF.cutoffMult, voicePitchMult_);

  for (int i = 0; i < numSamples; ++i) {
    if (seqPlaying_) {
      if (stepSamples_ <= 0.0) {
        const int prevStep = currentStep_;
        currentStep_ = (currentStep_ + 1) & 15;
        if ((!repeatActive_ || repeatSlip_) && prevStep == 15 && currentStep_ == 0) {
          int nextSlot = -1;
          if (chain_.advanceOnBarWrap(nextSlot) && nextSlot >= 0 && nextSlot < 4) {
            pattern_ = chainPatterns_[static_cast<size_t>(nextSlot)];
            accents_ = chainAccents_[static_cast<size_t>(nextSlot)];
          }
        }
        int playStep = currentStep_;
        if (repeatActive_) {
          playStep = (repeatAnchor_ + (repeatSubStep_ % repeatLen_)) & 15;
          repeatSubStep_ = (repeatSubStep_ + 1) % repeatLen_;
        }
        lastAudibleStep_ = playStep;
        const size_t stepIdx = static_cast<size_t>(playStep);
        const double acc = accents_[stepIdx] ? 1.2 : 0.85;
        for (int v = 0; v < VOICE_COUNT; ++v) {
          if (pattern_[static_cast<size_t>(v)][stepIdx]) {
            triggerVoice(v, acc);
          }
        }
        const bool isEven = (currentStep_ & 1) == 0;
        stepSamples_ += base16th * (isEven ? 1.0 + shuffle_ : 1.0 - shuffle_);
      }
      stepSamples_ -= 1.0;
    }

    if (chActiveCap_) hatVcaCap_ *= chCapDecay;
    else if (ohActiveCap_) hatVcaCap_ *= ohCapDecay;

    double sumL = 0.0;
    double sumR = 0.0;

    for (int vIdx = 0; vIdx < VOICE_COUNT; ++vIdx) {
      const size_t u = static_cast<size_t>(vIdx);
      auto& st = voices_[u];
      if (!st.active) continue;

      double sample = 0.0;
      if (isMatched) {
        if (!matched_.next(vIdx, sample) || (voiceIsHat_[u] == 1u && hatVcaCap_ < 0.0005)) {
          st.active = false;
          continue;
        }
        sample *= st.vel * voiceGain_[u] * (voiceIsHat_[u] == 1u ? hatVcaCap_ : 1.0);
      } else {
        const PcmView& buf = bufArr[u];
        const double bufLenD = static_cast<double>(buf.length);
        const bool isHat = (voiceIsHat_[u] == 1u);
        if (isHat) {
          if (hatVcaCap_ < 0.0005) {
            st.active = false;
            continue;
          }
          while (st.pos >= bufLenD) {
            st.pos = hatLoopRestart + (st.pos - bufLenD);
          }
        }

        const int idx = static_cast<int>(std::floor(st.pos));
        if (idx < 0 || idx >= buf.length) {
          st.active = false;
          continue;
        }

        // Authentic AM6070 Zero-Order Hold (ZOH) DAC output — preserves true variable-clock staircase grit!
        const double rawEprom = static_cast<double>(buf.data[idx]);

        sample = rawEprom * st.vel * voiceGain_[u];
        if (isHat) {
          sample *= hatVcaCap_;
        }

        if (voiceHasCem3320_[u] != 0u) {
          // Authentic 4-pole CEM3320 (24 dB/oct, zero resonance) with ~30 ms dynamic attack CV pulse:
          // opens wide on transient impact, closes on decay tail to hide 8-bit u-law quantization hiss!
          const double pm = clamp(voicePitchMult_[u], 0.45, 1.5);
          const double floorHz = (vIdx == BD ? 1650.0 : 2350.0) * pm * envF.cutoffMult;
          const double peakHz = (isLm1 ? 8800.0 : 11800.0) * pm * envF.cutoffMult;
          const double dynCut = clamp(floorHz + (peakHz - floorHz) * st.cemEnv, 500.0, sampleRate * 0.43);
          const double c = 1.0 - std::exp((-TWO_PI * dynCut) / sampleRate);
          st.lp1 += (sample - st.lp1) * c;
          st.lp2 += (st.lp1 - st.lp2) * c;
          st.lp3 += (st.lp2 - st.lp3) * c;
          st.lp4 += (st.lp3 - st.lp4) * c;
          sample = st.lp4;
          st.cemEnv *= cemDecay;
        } else {
          // Direct 4558 op-amp path (Snare, Clap, Sidestick, Cowbell, Hats, Cymbals) — full crispness & ZOH bite!
          const double coeff = voiceLpCoeff_[u];
          st.lp1 += (sample - st.lp1) * coeff;
          sample = st.lp1;
        }

        st.pos += baseStep * voicePitchMult_[u];
      }

      if (chokeFading_[u]) {
        const double chokeDec = 1.0 / std::max(1.0, std::round(0.004 * sampleRate));
        chokeMult_[u] = std::max(0.0, chokeMult_[u] - chokeDec);
        if (chokeMult_[u] <= 0.0) {
          chokeFading_[u] = 0u;
          st.active = false;
        }
      }
      sample *= chokeMult_[u];

      sumL += sample * voicePanL_[u];
      sumR += sample * voicePanR_[u];
    }

    const double mGain = masterVolToGain(masterVol_);
    outL[i] += static_cast<float>(safeAudioRail(sumL * mGain));
    outR[i] += static_cast<float>(safeAudioRail(sumR * mGain));
  }
}

// ============================================================================
// 4. VdsVDrumMachine Implementation
// ============================================================================
double VdsVDrumMachine::Ssm2044VoiceFilter::process(
    double input, double cutoffHz, double resonance, double sampleRate) noexcept {
  const double fc = clamp(cutoffHz, 45.0, sampleRate * 0.43);
  if (sampleRate != cSr_ || std::abs(fc - cFc_) > fc * 0.0005) {
    cSr_ = sampleRate;
    cFc_ = fc;
    const double g = std::tan((PI * fc) / sampleRate);
    const double G = g / (1.0 + g);
    cG_ = G;
    cOneMinusG_ = 1.0 - G;
    const double G2 = G * G;
    cG2_ = G2;
    cG3_ = G2 * G;
    cG4_ = G2 * G2;
  }
  const double G = cG_;
  const double oneMinusG = cOneMinusG_;
  const double G2 = cG2_;
  const double G3 = cG3_;
  const double G4 = cG4_;

  const double k = clamp(resonance, 0.0, 1.0) * 3.1;
  const double S = oneMinusG * (G3 * s1_ + G2 * s2_ + G * s3_ + s4_);
  const double u = fastTanh((input - k * S) / (1.0 + k * G4) / 1.9) * 1.9;

  const double v1 = (u - s1_) * G;
  const double y1 = v1 + s1_;
  s1_ = y1 + v1;

  const double v2 = (y1 - s2_) * G;
  const double y2 = v2 + s2_;
  s2_ = y2 + v2;

  const double v3 = (y2 - s3_) * G;
  const double y3 = v3 + s3_;
  s3_ = y3 + v3;

  const double v4 = (y3 - s4_) * G;
  const double y4 = v4 + s4_;
  s4_ = y4 + v4;

  return y4;
}

void VdsVDrumMachine::TptSvf::process(
    double in, double cutoffHz, double res, double sr,
    double& lp, double& bp, double& hp, double& notch) noexcept {
  const double fc = clamp(cutoffHz, 30.0, sr * 0.43);
  const double g = std::tan((PI * fc) / sr);
  const double k = clamp(2.0 - clamp(res, 0.0, 0.96) * 1.94, 0.08, 2.0);
  const double a1 = 1.0 / (1.0 + g * (g + k));
  const double a2 = g * a1;
  const double a3 = g * a2;
  const double v3 = in - ic2;
  const double v1 = a1 * ic1 + a2 * v3;
  const double v2 = ic2 + a2 * ic1 + a3 * v3;
  ic1 = 2.0 * v1 - ic1;
  ic2 = 2.0 * v2 - ic2;
  lp = v2;
  bp = v1;
  hp = in - k * v1 - v2;
  notch = lp + hp;
}

int VdsVDrumMachine::voiceIndex(std::string_view id) noexcept {
  for (int i = 0; i < MAX_VOICES; ++i) {
    if (VDSV_VOICES[static_cast<size_t>(i)] == id) return i;
  }
  return -1;
}

int VdsVDrumMachine::defaultMidiNoteForIndex(int idx) noexcept {
  if (idx < 0 || idx >= MAX_VOICES) return 36;
  return VDSV_DEFAULT_MIDI_NOTES[static_cast<size_t>(idx)];
}

std::string_view VdsVDrumMachine::padIdForMidi(int midi) const noexcept {
  for (int i = 0; i < MAX_VOICES; ++i) {
    const auto& p = chParams_[static_cast<size_t>(i)];
    if (p.active && p.midiNote == midi) {
      return VDSV_VOICES[static_cast<size_t>(i)];
    }
  }
  return {};
}

VdsVDrumMachine::VdsVDrumMachine() {
  epromTable_ = getVdsVEpromTable().data();

  for (int i = 0; i < 16; ++i) {
    accents_[static_cast<size_t>(i)] = (i % 4 == 0);
  }
  for (int idx = 0; idx < MAX_VOICES; ++idx) {
    const size_t u = static_cast<size_t>(idx);
    chParams_[u] = VDSV_DEFAULT_CHANNEL_PARAMS[u];
    auto& e = chParams_[u].ext;
    e.enabled = false;
    e.fmRatio = 0.29;
    e.fmDecay = 0.24;
    e.noiseLpf = 0.96;
    if (chParams_[u].isMetal) {
      e.waveform = (idx == HH || idx == 7) ? 0.42 : (idx == 9 ? 0.98 : 0.68);
      e.harmSpread = 0.42;
      e.noiseHpf = (idx == HH || idx == 7) ? 0.76 : 0.66;
      e.noiseDecay = (idx == HH) ? 0.24 : 0.68;
      e.shimmer = 0.32;
      e.transMode = (idx == CY || idx == 8) ? 4 : 1; // Bell for CY/Ride, Stick for Hats/Crashes
      e.transTone = 0.70;
      e.transDecay = (idx == CY || idx == 8) ? 0.52 : 0.24;
      e.resonance = 0.10;
      e.filterEnv = 0.22;
    }
    channels_[u].epromIdx = (idx * 733) % EPROM_LEN;
    channels_[u].epromDir = 1;
    cards_[u].epromIdx = channels_[u].epromIdx;
    channels_[u].trigRamp = 1.0;
    channels_[u].velNorm = 0.8;
    channels_[u].chokeMult = 1.0;
    for (int k = 0; k < BRONZE_PARTIALS; ++k) {
      channels_[u].bronzePhase[static_cast<size_t>(k)] =
          std::fmod(static_cast<double>((idx + 1) * 0.173 + k * 0.317), 1.0);
    }
  }
}

void VdsVDrumMachine::setEnvironment(const EnvironmentState& env) {
  envImpact_ = env;
}

void VdsVDrumMachine::triggerVoice(int voiceIdx, double velocity, bool isSubHit) noexcept {
  if (voiceIdx < 0 || voiceIdx >= MAX_VOICES) return;
  const auto& p = chParams_[static_cast<size_t>(voiceIdx)];
  auto& ch = channels_[static_cast<size_t>(voiceIdx)];
  const double vel = clamp(velocity, 0.15, 1.25);

  // Choke group handling (smooth 4 ms fade-out on peer voices in same group G1..G4)
  if (p.ext.chokeGroup > 0) {
    for (int other = 0; other < MAX_VOICES; ++other) {
      if (other == voiceIdx) continue;
      if (chParams_[static_cast<size_t>(other)].ext.chokeGroup == p.ext.chokeGroup) {
        auto& och = channels_[static_cast<size_t>(other)];
        if (och.ampEnv > 0.0001 || och.noiseEnv > 0.0001 || och.clickEnv > 0.0001) {
          och.choking = true;
          och.rollRemaining = 0;
        }
      }
    }
  }

  ch.choking = false;
  ch.chokeMult = 1.0;

  // Humanize per-hit micro-variation (ONLY when ext.enabled && humanize > 0)
  if (p.ext.enabled && p.ext.humanize > 0.0001) {
    const double h = p.ext.humanize;
    const double r1 = noise_.nextWhite();
    const double r2 = noise_.nextWhite();
    const double r3 = noise_.nextWhite();
    ch.hitPitchMult = std::pow(2.0, (r1 * 0.22 * h) / 12.0); // up to +-22 cents
    ch.hitCutMult = 1.0 + r2 * 0.12 * h;
    ch.hitDecMult = 1.0 + r3 * 0.10 * h;
    ch.phase = (r1 + 1.0) * 0.25 * h;
    ch.fmPhase = (r2 + 1.0) * 0.5 * h;
  } else {
    ch.hitPitchMult = 1.0;
    ch.hitCutMult = 1.0;
    ch.hitDecMult = 1.0;
    if (ch.ampEnv < 0.005) {
      ch.phase = 0.0;
    }
    ch.fmPhase = 0.0;
  }

  ch.subPhase = ch.phase * 0.5;
  ch.mode2Phase = 0.0;
  ch.mode3Phase = 0.25;
  ch.trigRamp = ch.ampEnv < 0.002 ? 0.0 : 0.35;
  ch.velNorm = vel;
  cards_[static_cast<size_t>(voiceIdx)].hit(ch.ampEnv < 0.005, vel);
  if (p.ext.enabled) {
    ch.hitPitchMult *= std::pow(2.0, p.ext.velMod(1, vel));                 // up to about an octave
    ch.hitDecMult *= std::max(0.1, 1.0 + p.ext.velMod(2, vel) * 1.4);
    ch.hitCutMult *= std::pow(2.0, p.ext.velMod(3, vel) * 3.0);
  }
  ch.bendEnv = 1.0 * (0.76 + vel * 0.34);
  ch.fmEnv = vel;
  ch.ampEnv = vel;
  ch.noiseEnv = vel;
  ch.fltEnv = vel;
  ch.clickEnv = vel;
  ch.bellEnv = p.ext.enabled ? vel : 0.0;
  ch.transAgeSec = 0.0;
  ch.gateHoldSec = 0.0;
  ch.attackEnv = (p.ext.enabled && p.ext.ampAttack > 0.002) ? 0.0 : 1.0;

  if (p.isMetal) {
    ch.cymWashLp = 0.0;
    ch.cymWashHp = 0.0;
    ch.cymAirHp = 0.0;
    ch.cymFlangeBp1 = 0.0;
    ch.cymFlangeBp2 = 0.0;
    ch.cymApX.fill(0.0);
    ch.cymApY.fill(0.0);
    ch.bellPhase1 = 0.0;
    ch.bellPhase2 = 0.25;
    ch.bellPhase3 = 0.50;
    if (p.ext.enabled) {
      for (int k = 0; k < BRONZE_PARTIALS; ++k) {
        const double fk = static_cast<double>(k) / static_cast<double>(BRONZE_PARTIALS - 1);
        const double targetE = vel * (0.96 - fk * 0.28);
        ch.bronzeEnv[static_cast<size_t>(k)] =
            std::min(1.35, std::max(targetE, ch.bronzeEnv[static_cast<size_t>(k)] * 0.55 + targetE * 0.72));
      }
      // v35 C6: Initialize organic bronze bloom & per-hit carrier phase diversity
      ch.cymBloomEnv = 0.0;
      for (int k = 0; k < 6; ++k) {
        const double jitter = 0.13 * (noise_.nextWhite() * 0.5 + 0.5);
        ch.metalHiPhase[static_cast<size_t>(k)] =
            std::fmod(ch.metalHiPhase[static_cast<size_t>(k)] + jitter, 1.0);
      }
    }
  }

  // Schedule Flam / Drag / Roll sub-hits (RT-safe sample countdown, never re-triggers recursively)
  if (!isSubHit && p.ext.enabled && p.ext.flamRoll > 0) {
    const double sr = lastSampleRate_ > 8000.0 ? lastSampleRate_ : 48000.0;
    const double spreadSec = 0.012 + p.ext.clapSpread * 0.055; // 12..67 ms
    const double beat16Sec = 15.0 / clamp(bpm_, 40.0, 240.0);
    if (p.ext.flamRoll == 1) { // Flam: 1 accented main hit after quiet grace hit
      ch.rollRemaining = 1;
      ch.rollSpacingSamples = std::max(64, static_cast<int>(std::llround(spreadSec * 0.55 * sr)));
      ch.rollCountdown = ch.rollSpacingSamples;
      ch.rollVel = clamp(vel * 1.15, 0.2, 1.25);
      ch.ampEnv *= 0.58;
      ch.noiseEnv *= 0.58;
      ch.clickEnv *= 0.62;
    } else if (p.ext.flamRoll == 2) { // Drag: 2 rapid grace hits + main hit
      ch.rollRemaining = 2;
      ch.rollSpacingSamples = std::max(64, static_cast<int>(std::llround(spreadSec * 0.5 * sr)));
      ch.rollCountdown = ch.rollSpacingSamples;
      ch.rollVel = clamp(vel * 0.92, 0.2, 1.25);
      ch.ampEnv *= 0.55;
      ch.noiseEnv *= 0.55;
    } else { // 3=2x Roll, 4=3x Roll, 5=4x Roll synced to BPM subdivision
      const int hits = (p.ext.flamRoll == 3) ? 1 : (p.ext.flamRoll == 4 ? 2 : 3);
      const double subSec = beat16Sec / static_cast<double>(hits + 1);
      ch.rollRemaining = hits;
      ch.rollSpacingSamples = std::max(96, static_cast<int>(std::llround(subSec * sr)));
      ch.rollCountdown = ch.rollSpacingSamples;
      ch.rollVel = clamp(vel * 0.88, 0.2, 1.25);
    }
  }
}

void VdsVDrumMachine::triggerPad(const std::string& padId, double velocity) {
  const int idx = voiceIndex(padId);
  if (idx >= 0) triggerVoice(idx, velocity, false);
}

void VdsVDrumMachine::setParam(const std::string& key, const ParamVal& value) {
  const std::string_view sv(key);
  if (sv == "revision") {
    const auto id = value.asString();
    revision_ = id == "vds7_mod" ? Revision::HotMod : id == "vdsv_1981b" ? Revision::HexVCircuit : Revision::Stock1981;
    return;
  }
  if (sv == "bpm") {
    bpm_ = clamp(value.asNumber(bpm_), 40.0, 240.0);
    return;
  }
  if (sv == "shuffle") {
    shuffle_ = clamp(value.asNumber(shuffle_), 0.0, 0.35);
    return;
  }
  if (sv == "masterVol") {
    masterVol_ = clamp(value.asNumber(masterVol_), 0.0, 1.5);
    return;
  }
  if (sv == "psuSag") {
    psuSag_ = clamp(value.asNumber(psuSag_), 0.0, 1.0);
    return;
  }

  if (sv.starts_with("pan_")) {
    const int idx = voiceIndex(sv.substr(4));
    if (idx >= 0) {
      auto& p = chParams_[static_cast<size_t>(idx)];
      p.pan = clamp(value.asNumber(p.pan), -1.0, 1.0);
    }
    return;
  }

  // Split voice prefix: check 3-char prefixes (p10..p16) BEFORE 2-char prefixes (bd..cy, p8, p9)
  int idx = -1;
  std::string_view sub;
  if (sv.size() > 3) {
    const int idx3 = voiceIndex(sv.substr(0, 3));
    if (idx3 >= 0) {
      idx = idx3;
      sub = sv.substr(3);
    }
  }
  if (idx < 0 && sv.size() > 2) {
    const int idx2 = voiceIndex(sv.substr(0, 2));
    if (idx2 >= 0) {
      idx = idx2;
      sub = sv.substr(2);
    }
  }
  if (idx < 0) return;

  auto& p = chParams_[static_cast<size_t>(idx)];
  auto& e = p.ext;

  // Core stock HEX-V params
  if (iequalsAscii(sub, "pitch")) p.pitch = clamp(value.asNumber(p.pitch), 0.0, 1.0);
  else if (iequalsAscii(sub, "bend")) p.bend = clamp(value.asNumber(p.bend), -1.0, 1.0);
  else if (iequalsAscii(sub, "decay")) p.decay = clamp(value.asNumber(p.decay), 0.0, 1.0);
  else if (iequalsAscii(sub, "tone")) p.tone = clamp(value.asNumber(p.tone), 0.0, 1.0);
  else if (iequalsAscii(sub, "balance")) p.balance = clamp(value.asNumber(p.balance), 0.0, 1.0);
  else if (iequalsAscii(sub, "click")) p.click = clamp(value.asNumber(p.click), 0.0, 1.0);
  else if (iequalsAscii(sub, "level")) p.level = clamp(value.asNumber(p.level), 0.0, 1.3);
  else if (iequalsAscii(sub, "active")) p.active = value.asBool();
  else if (iequalsAscii(sub, "isMetal")) p.isMetal = value.asBool();
  else if (iequalsAscii(sub, "midiNote")) p.midiNote = static_cast<int>(clamp(std::llround(value.asNumber(p.midiNote)), 0LL, 127LL));

  // EXTENDED Mode params
  else if (iequalsAscii(sub, "extOn")) e.enabled = value.asBool();
  else if (iequalsAscii(sub, "extWave")) e.waveform = clamp(value.asNumber(e.waveform), 0.0, 1.0);
  else if (iequalsAscii(sub, "extSub")) e.subOct = clamp(value.asNumber(e.subOct), 0.0, 1.0);
  else if (iequalsAscii(sub, "extFmDepth")) e.fmDepth = clamp(value.asNumber(e.fmDepth), 0.0, 1.0);
  else if (iequalsAscii(sub, "extFmRatio")) e.fmRatio = clamp(value.asNumber(e.fmRatio), 0.0, 1.0);
  else if (iequalsAscii(sub, "extFmDecay")) e.fmDecay = clamp(value.asNumber(e.fmDecay), 0.0, 1.0);
  else if (iequalsAscii(sub, "extHarm")) e.harmSpread = clamp(value.asNumber(e.harmSpread), 0.0, 1.0);
  else if (iequalsAscii(sub, "extSweepTime")) e.sweepTime = clamp(value.asNumber(e.sweepTime), 0.0, 1.0);
  else if (iequalsAscii(sub, "extSweepCurve")) {
    const std::string s = value.asString();
    if (s == "lin") e.sweepCurve = 1;
    else if (s == "snap") e.sweepCurve = 2;
    else e.sweepCurve = 0;
  } else if (iequalsAscii(sub, "extNoiseType")) {
    const std::string s = value.asString();
    if (s == "pink") e.noiseType = 1;
    else if (s == "banded") e.noiseType = 2;
    else if (s == "grain") e.noiseType = 3;
    else if (s == "metal") e.noiseType = 4;
    else e.noiseType = 0;
  } else if (iequalsAscii(sub, "extNoiseDecay")) e.noiseDecay = clamp(value.asNumber(e.noiseDecay), 0.0, 1.0);
  else if (iequalsAscii(sub, "extNoiseHpf")) e.noiseHpf = clamp(value.asNumber(e.noiseHpf), 0.0, 1.0);
  else if (iequalsAscii(sub, "extNoiseLpf")) e.noiseLpf = clamp(value.asNumber(e.noiseLpf), 0.0, 1.0);
  else if (iequalsAscii(sub, "extWire")) e.snareWire = clamp(value.asNumber(e.snareWire), 0.0, 1.0);
  else if (iequalsAscii(sub, "extShimmer")) e.shimmer = clamp(value.asNumber(e.shimmer), 0.0, 1.0);
  else if (iequalsAscii(sub, "extTransMode")) {
    const std::string s = value.asString();
    if (s == "stick") e.transMode = 1;
    else if (s == "beater") e.transMode = 2;
    else if (s == "rim") e.transMode = 3;
    else if (s == "bell") e.transMode = 4;
    else if (s == "clap") e.transMode = 5;
    else e.transMode = 0;
  } else if (iequalsAscii(sub, "extTransTone")) e.transTone = clamp(value.asNumber(e.transTone), 0.0, 1.0);
  else if (iequalsAscii(sub, "extTransDecay")) e.transDecay = clamp(value.asNumber(e.transDecay), 0.0, 1.0);
  else if (iequalsAscii(sub, "extClapSpread")) e.clapSpread = clamp(value.asNumber(e.clapSpread), 0.0, 1.0);
  else if (iequalsAscii(sub, "extFltMode")) {
    const std::string s = value.asString();
    if (s == "bpf") e.filterMode = 1;
    else if (s == "hpf") e.filterMode = 2;
    else if (s == "notch") e.filterMode = 3;
    else e.filterMode = 0;
  } else if (iequalsAscii(sub, "extRes")) e.resonance = clamp(value.asNumber(e.resonance), 0.0, 1.0);
  else if (iequalsAscii(sub, "extFltEnv")) e.filterEnv = clamp(value.asNumber(e.filterEnv), -1.0, 1.0);
  else if (iequalsAscii(sub, "extFltDecay")) e.filterDecay = clamp(value.asNumber(e.filterDecay), 0.0, 1.0);
  else if (iequalsAscii(sub, "extLowEq")) e.lowShelf = clamp(value.asNumber(e.lowShelf), -1.0, 1.0);
  else if (iequalsAscii(sub, "extHighEq")) e.highShelf = clamp(value.asNumber(e.highShelf), -1.0, 1.0);
  else if (iequalsAscii(sub, "extDrive")) e.drive = clamp(value.asNumber(e.drive), 0.0, 1.0);
  else if (iequalsAscii(sub, "extBias")) e.driveBias = clamp(value.asNumber(e.driveBias), -1.0, 1.0);
  else if (iequalsAscii(sub, "extPunch")) e.punch = clamp(value.asNumber(e.punch), -1.0, 1.0);
  else if (iequalsAscii(sub, "extBitClk")) e.bitClock = clamp(value.asNumber(e.bitClock), 0.0, 1.0);
  else if (iequalsAscii(sub, "extWidth")) e.stereoWidth = clamp(value.asNumber(e.stereoWidth), 0.0, 1.0);
  else if (iequalsAscii(sub, "extChoke")) {
    const std::string s = value.asString();
    if (s == "g1") e.chokeGroup = 1;
    else if (s == "g2") e.chokeGroup = 2;
    else if (s == "g3") e.chokeGroup = 3;
    else if (s == "g4") e.chokeGroup = 4;
    else e.chokeGroup = 0;
  } else if (iequalsAscii(sub, "extAttack")) e.ampAttack = clamp(value.asNumber(e.ampAttack), 0.0, 1.0);
  else if (iequalsAscii(sub, "extDecCurve")) {
    const std::string s = value.asString();
    if (s == "punch") e.decayCurve = 1;
    else if (s == "gated") e.decayCurve = 2;
    else e.decayCurve = 0;
  } else if (iequalsAscii(sub, "extRoll")) {
    const std::string s = value.asString();
    if (s == "flam") e.flamRoll = 1;
    else if (s == "drag") e.flamRoll = 2;
    else if (s == "roll2") e.flamRoll = 3;
    else if (s == "roll3") e.flamRoll = 4;
    else if (s == "roll4") e.flamRoll = 5;
    else e.flamRoll = 0;
  } else if (iequalsAscii(sub, "extVelTimbre")) e.velTimbre = clamp(value.asNumber(e.velTimbre), 0.0, 1.0);
  else if (iequalsAscii(sub, "extHuman")) e.humanize = clamp(value.asNumber(e.humanize), 0.0, 1.0);
  else if (iequalsAscii(sub, "extVel1Amt")) e.velAmt[0] = clamp(value.asNumber(e.velAmt[0]), -1.0, 1.0);
  else if (iequalsAscii(sub, "extVel2Amt")) e.velAmt[1] = clamp(value.asNumber(e.velAmt[1]), -1.0, 1.0);
  else if (iequalsAscii(sub, "extVel1Dest") || iequalsAscii(sub, "extVel2Dest")) {
    static constexpr const char* kDest[] = {"off", "pitch", "decay", "filter", "fm", "noise", "drive"};
    const std::string s = value.asString();
    int& dest = e.velDest[iequalsAscii(sub, "extVel1Dest") ? 0 : 1];
    dest = 0;
    for (int i = 1; i < 7; ++i)
      if (s == kDest[i]) dest = i;
  }
}

void VdsVDrumMachine::setPatternStep(
    int step, const std::string& voiceId, bool active, int accentTriState) {
  const int s = step & 15;
  const int idx = voiceIndex(voiceId);
  if (idx >= 0) pattern_[static_cast<size_t>(idx)][static_cast<size_t>(s)] = active;
  if (accentTriState >= 0) accents_[static_cast<size_t>(s)] = (accentTriState != 0);
}

void VdsVDrumMachine::setSequencerState(bool playing, double bpm) {
  const bool wasPlaying = seqPlaying_;
  seqPlaying_ = playing;
  bpm_ = clamp(bpm, 40.0, 240.0);
  if (playing && !wasPlaying) {
    currentStep_ = 0;
    stepSampleCounter_ = 0.0;
    hasTriggeredStep_ = false;
    chain_.resetBarProgress();
  } else if (!playing) {
    hasTriggeredStep_ = false;
  }
}

int VdsVDrumMachine::getCurrentStep() const {
  if (!seqPlaying_ || !hasTriggeredStep_) return -1;
  return repeatActive_ ? (lastAudibleStep_ & 15) : ((currentStep_ + 15) & 15);
}

void VdsVDrumMachine::setStepRepeat(bool active, int lengthSteps) {
  const int safeLen = (lengthSteps == 1 || lengthSteps == 2 || lengthSteps == 4 || lengthSteps == 8) ? lengthSteps : 2;
  if (active && !repeatActive_) {
    repeatAnchor_ = hasTriggeredStep_ ? ((currentStep_ + 15) & 15) : 0;
    repeatSubStep_ = hasTriggeredStep_ ? 1 : 0;
    lastAudibleStep_ = repeatAnchor_;
  } else if (!active && repeatActive_ && !repeatSlip_ && hasTriggeredStep_) {
    // This engine stores the next step, unlike the other drum machines.
    currentStep_ = (lastAudibleStep_ + 1) & 15;
  }
  int slot = 0;
  if (active && !repeatActive_) {
    chain_.hold();
  } else if (!active && repeatActive_ && chain_.release(slot)) {
    pattern_ = chainPatterns_[static_cast<size_t>(slot)];
    accents_ = chainAccents_[static_cast<size_t>(slot)];
  }
  repeatLen_ = safeLen;
  repeatActive_ = active;
}

void VdsVDrumMachine::clearPatternChainSlot(int slotIdx) {
  if (slotIdx < 0 || slotIdx >= 4) return;
  auto& p = chainPatterns_[static_cast<size_t>(slotIdx)];
  for (auto& row : p) row.fill(false);
  chainAccents_[static_cast<size_t>(slotIdx)].fill(false);
}

void VdsVDrumMachine::setPatternChainSlotStep(int slotIdx, int step, const std::string& voiceId, bool active, int accentTriState) {
  if (slotIdx < 0 || slotIdx >= 4 || step < 0 || step >= 16) return;
  const int idx = voiceIndex(voiceId);
  if (idx >= 0) {
    chainPatterns_[static_cast<size_t>(slotIdx)][static_cast<size_t>(idx)][static_cast<size_t>(step)] = active;
    if (accentTriState >= 0) chainAccents_[static_cast<size_t>(slotIdx)][static_cast<size_t>(step)] = (accentTriState != 0);
  }
}

void VdsVDrumMachine::setPatternChainConfig(bool enabled, int activeSlot, const std::array<bool, 4>& populated, const std::array<int, 4>& repeatCounts) {
  chain_.configure(enabled, activeSlot, populated, repeatCounts);
}

bool VdsVDrumMachine::getClockPosition(double sampleRate, SequencerClockPosition& out) const {
  if (!seqPlaying_) return false;
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);
  out = StepClock::straight(currentStep_ - 1, stepSampleCounter_ / std::max(1.,base16th), shuffle_);
  return true;
}

void VdsVDrumMachine::alignClockPosition(int step, double frac, double sampleRate) {
  if (!seqPlaying_) return;
  const double base16th = (sampleRate * 60.0) / (bpm_ * 4.0);
  const auto pos = StepClock::swung(step,frac,shuffle_);
  currentStep_ = (pos.step + 1) & 15;
  stepSampleCounter_ = pos.frac * base16th;
  hasTriggeredStep_ = true;
}

void VdsVDrumMachine::stopAllVoices() {
  seqPlaying_ = false;
  repeatActive_ = false;
  for (auto& ch : channels_) {
    ch.ampEnv = 0.0;
    ch.noiseEnv = 0.0;
    ch.clickEnv = 0.0;
    ch.bellEnv = 0.0;
    ch.fltEnv = 0.0;
    ch.attackEnv = 0.0;
    ch.cymBloomEnv = 0.0;
    ch.rollRemaining = 0;
    ch.rollCountdown = 0;
    ch.wireBuf.fill(0.0f);
    ch.filter = Ssm2044VoiceFilter{};
    ch.svf = TptSvf{};
  }
  for (auto& card : cards_) card.stop();
}

bool VdsVDrumMachine::hasActiveAudio() const {
  if (seqPlaying_) return true;
  for (int i = 0; i < MAX_VOICES; ++i) {
    const auto& p = chParams_[static_cast<size_t>(i)];
    const auto& ch = channels_[static_cast<size_t>(i)];
    const bool multiClapAlive =
        p.ext.enabled && p.ext.transMode == 5 &&
        ch.transAgeSec < (0.045 + (0.042 + p.ext.transDecay * 0.19) * 6.5);
    if (ch.ampEnv >= 0.00012 || ch.noiseEnv >= 0.00012 || ch.clickEnv >= 0.00012 ||
        (p.ext.enabled && ch.bellEnv >= 0.00012) || multiClapAlive || ch.rollRemaining > 0) {
      return true;
    }
  }
  return false;
}

void VdsVDrumMachine::process(float* outL, float* outR, int numSamples, double sampleRate) {
  if (numSamples <= 0 || sampleRate <= 0.0 || !outL || !outR) return;
  lastSampleRate_ = sampleRate;

  const bool isVds7 = (revision_ == Revision::HotMod);
  const CircuitEnvFactors envF = computeCircuitEnvFactors(envImpact_, isVds7 ? 0.55 : 0.9, 0.85, 0.25);
  const bool isSchematic = (revision_ == Revision::HexVCircuit);
  VoicesHexV::Rates cardRates;
  if (isSchematic) cardRates.set(sampleRate, envF.envTimeMult, envF.cutoffMult, envF.resMult);

  const double hpf800Coeff = 1.0 - std::exp((-TWO_PI * 800.0) / sampleRate);
  const double hpf400Coeff = 1.0 - std::exp((-TWO_PI * 400.0) / sampleRate);
  const double hhHpfCoeff = 1.0 - std::exp((-TWO_PI * 3650.0) / sampleRate);
  const double cyHpfCoeff = 1.0 - std::exp((-TWO_PI * 1380.0) / sampleRate);
  const double clickHpfCoeff = 1.0 - std::exp((-TWO_PI * 2600.0) / sampleRate);
  const double vcoLpfCoeff = 1.0 - std::exp((-TWO_PI * (isVds7 ? 6200.0 : 2550.0)) / sampleRate);

  const double clickDecayCoeff = std::exp(-1.0 / (0.0022 * sampleRate));
  const double bellDecayCoeff = std::exp(-1.0 / (0.036 * sampleRate));
  const double bdBendCoeff = std::exp(-1.0 / (0.032 * envF.envTimeMult * sampleRate));
  const double sdBendCoeff = std::exp(-1.0 / (0.038 * envF.envTimeMult * sampleRate));
  const double tomBendCoeff = std::exp(-1.0 / (0.050 * envF.envTimeMult * sampleRate));
  const double cymBendCoeff = std::exp(-1.0 / (0.072 * envF.envTimeMult * sampleRate));
  const double rampInc = 1.0 / std::max(1.0, std::round(0.0006 * sampleRate));
  const double chokeDec = 1.0 / std::max(1.0, std::round(0.004 * sampleRate));
  const double dtSec = 1.0 / sampleRate;

  const double extMetal6HpfC = 1.0 - std::exp((-TWO_PI * 3150.0) / sampleRate);
  const double extBronzeHpfC = 1.0 - std::exp((-TWO_PI * 1560.0) / sampleRate);
  const double extChinaHpfC = 1.0 - std::exp((-TWO_PI * 520.0) / sampleRate);
  const double extMetalBpLpC = 1.0 - std::exp((-TWO_PI * 7600.0) / sampleRate);
  const double extMetalBpHpC = 1.0 - std::exp((-TWO_PI * 2400.0) / sampleRate);
  const double clapF1C = 1.0 - std::exp((-TWO_PI * 1180.0) / sampleRate);
  const double clapF2C = 1.0 - std::exp((-TWO_PI * 2850.0) / sampleRate);

  const double lowEqCoeff = 1.0 - std::exp((-TWO_PI * 160.0) / sampleRate);
  const double highEqCoeff = 1.0 - std::exp((-TWO_PI * 4800.0) / sampleRate);
  const double dcR = 1.0 - (TWO_PI * 20.0) / sampleRate;
  const double punchFastC = 1.0 - std::exp(-1.0 / (0.002 * sampleRate));
  const double punchSlowC = 1.0 - std::exp(-1.0 / (0.035 * sampleRate));
  const double psuAttC = 1.0 - std::exp(-1.0 / (0.004 * sampleRate));
  const double psuRelC = 1.0 - std::exp(-1.0 / (0.042 * sampleRate));

  const double baseStepSamples = (sampleRate * 60.0) / (bpm_ * 4.0);
  static const double LOG2_12_5 = std::log2(12.5);
  static const double LOG2_26 = std::log2(26.0);
  static const double LOG2_28 = std::log2(28.0);
  const double srMax42 = sampleRate * 0.42;
  const double srMax44 = sampleRate * 0.44;
  const double srMax195 = sampleRate * 1.95;

  static constexpr std::array<double, 6> kMetal6Ratios = {1.0, 1.4827, 1.8003, 2.5460, 2.6303, 3.8967};
  // 24 irrational B20 cast-bronze plate ratios (dense flexural modes 1.0x..8.86x)
  static constexpr std::array<double, BRONZE_PARTIALS> kBronzeRatios = {
      1.0000, 1.1387, 1.2894, 1.4471, 1.6180, 1.7983, 1.9876, 2.1935,
      2.4142, 2.6519, 2.9087, 3.1844, 3.4816, 3.8029, 4.1492, 4.5238,
      4.9285, 5.3661, 5.8394, 6.3518, 6.9063, 7.5072, 8.1581, 8.8634};
  // 24 rebuilt conical-flange Oriental China doublet ratios (dark trashy low-mid pang + tight beating shimmer)
  static constexpr std::array<double, BRONZE_PARTIALS> kChinaRatios = {
      0.6210, 0.6445, 0.7930, 0.8240, 0.9850, 1.0280, 1.2140, 1.2690,
      1.4820, 1.5460, 1.8150, 1.8980, 2.2150, 2.3180, 2.6950, 2.8350,
      3.3100, 3.5050, 4.1200, 4.3950, 5.1800, 5.5600, 6.4800, 7.3500};

  for (int idx = 0; idx < MAX_VOICES; ++idx) {
    const size_t u = static_cast<size_t>(idx);
    const auto& p = chParams_[u];
    if (p.isMetal) {
      const bool isHhSlot = (idx == HH);
      const double minClk = isHhSlot ? 14000.0 : 7500.0;
      const double spanClk = isHhSlot ? 4.4 : 5.6;
      vBaseFreqOrClk_[u] = minClk * std::pow(spanClk, p.pitch);
      const double maxDecSec = isHhSlot ? 0.58 : 2.6;
      const double decSec = (isHhSlot ? 0.022 : 0.065) + std::pow(std::max(0.0, p.decay), 1.95) * maxDecSec;
      vAmpCoeff_[u] = std::exp(-1.0 / (decSec * envF.envTimeMult * sampleRate));
      vBellStep1_[u] = (3120.0 * (0.85 + p.pitch * 0.35)) / sampleRate;
      vBellStep2_[u] = (4790.0 * (0.85 + p.pitch * 0.35)) / sampleRate;
    } else {
      const auto [fMin, fMax] = VDSV_BASE_FREQ_RANGES[u];
      vBaseFreqOrClk_[u] = fMin * std::pow(fMax / fMin, p.pitch);
      const double maxDecSec = (idx == BD) ? 1.05 : (idx == SD ? 0.88 : 1.35);
      const double decSec = (0.028 + std::pow(std::max(0.0, p.decay), 1.9) * maxDecSec) * envF.envTimeMult;
      vAmpCoeff_[u] = std::exp(-1.0 / (decSec * sampleRate));
    }
    vFltCoeff_[u] = std::exp(-1.0 / ((0.03 + p.decay * 0.45) * sampleRate));
    const double panAngle = ((p.pan + 1.0) * 0.5) * (PI * 0.5);
    vPanL_[u] = std::cos(panAngle) * SQRT2;
    vPanR_[u] = std::sin(panAngle) * SQRT2;
    if (isSchematic) {
      if (p.isMetal) cards_[u].setDecay(p.decay, cardRates);
      else cards_[u].setKnobs(VoicesHexV::drumValues(idx, BD, SD, LT, HT), p.decay, p.balance, p.click, cardRates);
    }
  }

  for (int i = 0; i < numSamples; ++i) {
    if (seqPlaying_) {
      if (stepSampleCounter_ <= 0.0) {
        const int s = currentStep_ & 15;
        if ((!repeatActive_ || repeatSlip_) && hasTriggeredStep_ && s == 0) {
          int nextSlot = -1;
          if (chain_.advanceOnBarWrap(nextSlot) && nextSlot >= 0 && nextSlot < 4) {
            pattern_ = chainPatterns_[static_cast<size_t>(nextSlot)];
            accents_ = chainAccents_[static_cast<size_t>(nextSlot)];
          }
        }
        hasTriggeredStep_ = true;
        int playStep = s;
        if (repeatActive_) {
          playStep = (repeatAnchor_ + (repeatSubStep_ % repeatLen_)) & 15;
          repeatSubStep_ = (repeatSubStep_ + 1) % repeatLen_;
        }
        lastAudibleStep_ = playStep;
        const size_t su = static_cast<size_t>(playStep);
        const bool isAcc = accents_[su];
        const double vel = isAcc ? 1.16 : 0.85;
        for (int v = 0; v < MAX_VOICES; ++v) {
          if (chParams_[static_cast<size_t>(v)].active && pattern_[static_cast<size_t>(v)][su]) {
            triggerVoice(v, vel, false);
          }
        }
        const bool isEven = (s & 1) == 0;
        const double swingRatio = isEven ? 1.0 + shuffle_ : 1.0 - shuffle_;
        stepSampleCounter_ += baseStepSamples * swingRatio;
        currentStep_ = (currentStep_ + 1) & 15;
      }
      stepSampleCounter_ -= 1.0;
    }

    const double nWhite = noise_.nextWhite();

    double mixL = 0.0;
    double mixR = 0.0;
    double lowEnergySum = 0.0;

    for (int idx = 0; idx < MAX_VOICES; ++idx) {
      const size_t u = static_cast<size_t>(idx);
      const auto& p = chParams_[u];
      auto& ch = channels_[u];

      // Process RT-safe Flam / Roll countdown
      if (ch.rollRemaining > 0) {
        ch.rollCountdown -= 1;
        if (ch.rollCountdown <= 0) {
          ch.rollRemaining -= 1;
          ch.rollCountdown = ch.rollSpacingSamples;
          triggerVoice(idx, ch.rollVel, true);
        }
      }

      const bool multiClapAlive =
          p.ext.enabled && p.ext.transMode == 5 &&
          ch.transAgeSec < (0.045 + (0.042 + p.ext.transDecay * 0.19) * 6.5);
      if (ch.ampEnv < 0.00012 && ch.noiseEnv < 0.00012 && ch.clickEnv < 0.00012 &&
          (!p.ext.enabled || ch.bellEnv < 0.00012) && !multiClapAlive) {
        continue;
      }

      if (ch.choking) {
        ch.chokeMult -= chokeDec;
        if (ch.chokeMult <= 0.0) {
          ch.chokeMult = 0.0;
          ch.ampEnv = 0.0;
          ch.noiseEnv = 0.0;
          ch.clickEnv = 0.0;
          ch.bellEnv = 0.0;
          ch.choking = false;
          continue;
        }
      }

      if (ch.trigRamp < 1.0) {
        ch.trigRamp = std::min(1.0, ch.trigRamp + rampInc);
      }

      // =====================================================================
      // BIT-EXACT STOCK 1981 Lemons HEX-V CIRCUIT WHEN EXTENDED == OFF
      // =====================================================================
      if (!p.ext.enabled) {
        const double ampCoeff = vAmpCoeff_[u];
        const double fltCoeff = vFltCoeff_[u];

        if (isSchematic) {
          auto& card = cards_[u];
          double out = 0.0;
          if (p.isMetal) {
            out = card.metal(idx == HH, cardRates, ch, p, epromTable_, EPROM_LEN, vBaseFreqOrClk_[u], vBellStep1_[u],
                             vBellStep2_[u], nWhite, ampCoeff, fltCoeff);
          } else {
            const bool isBd = (idx == BD), isSd = (idx == SD);
            out = card.drum(VoicesHexV::drumValues(idx, BD, SD, LT, HT),
                            isBd ? cardRates.kickOctaves : isSd ? cardRates.snareOctaves : cardRates.tomOctaves, cardRates,
                            ch, p, vBaseFreqOrClk_[u], nWhite);
            if (idx == BD || idx == LT) lowEnergySum += std::abs(out);
          }
          mixL += out * vPanL_[u];
          mixR += out * vPanR_[u];
          continue;
        }

        if (p.isMetal) {
          const bool isHhSlot = (idx == HH);
          const double baseClk = vBaseFreqOrClk_[u];
          const double velClk = 0.88 + ch.velNorm * 0.22;
          const double clockHz = clamp(
              baseClk * fastExp2(p.bend * 2.1 * ch.bendEnv) * velClk,
              1800.0,
              srMax195);

          ch.epromPhase += clockHz / sampleRate;
          while (ch.epromPhase >= 1.0) {
            ch.epromPhase -= 1.0;
            ch.epromIdx += ch.epromDir;
            if (ch.epromIdx >= EPROM_LEN - 1) {
              ch.epromIdx = EPROM_LEN - 1;
              ch.epromDir = -1;
            } else if (ch.epromIdx <= 0) {
              ch.epromIdx = 0;
              ch.epromDir = 1;
            }
          }
          ch.epromHold = static_cast<double>(epromTable_[ch.epromIdx]);

          const double sourceMix = ch.epromHold * (1.0 - p.balance) + nWhite * p.balance * 0.9;

          const double hpC = isHhSlot ? hhHpfCoeff : cyHpfCoeff;
          ch.noiseHpfState += (sourceMix - ch.noiseHpfState) * hpC;
          const double hp1 = sourceMix - ch.noiseHpfState;
          ch.noiseHpf2State += (hp1 - ch.noiseHpf2State) * hpC;
          const double hp2 = (hp1 - ch.noiseHpf2State) * (isHhSlot ? 1.55 : 1.38);

          double transientSig = 0.0;
          if (!isHhSlot) {
            ch.bellPhase1 += vBellStep1_[u];
            ch.bellPhase2 += vBellStep2_[u];
            if (ch.bellPhase1 >= 1.0) ch.bellPhase1 -= 1.0;
            if (ch.bellPhase2 >= 1.0) ch.bellPhase2 -= 1.0;
            const double mod = std::sin(TWO_PI * ch.bellPhase2) * 1.35;
            const double bellTone = std::sin(TWO_PI * ch.bellPhase1 + mod);
            transientSig = (bellTone * 0.55 + nWhite * 0.45) * std::max(ch.clickEnv, ch.fltEnv * 0.25) * p.click * 0.95;
          } else {
            ch.clickHpfState += (nWhite - ch.clickHpfState) * clickHpfCoeff;
            transientSig = (nWhite - ch.clickHpfState) * ch.clickEnv * p.click * 1.25;
          }

          const double cutExp = clamp(p.tone + ch.fltEnv * 0.45 + (ch.velNorm - 0.7) * 0.25, 0.0, 1.35);
          const double cutHz = 1450.0 * fastExp2(cutExp * LOG2_12_5) * envF.cutoffMult;
          const double res = isVds7 ? 0.22 : 0.06;
          const double filteredBody = ch.filter.process(hp2, cutHz, clamp(res * envF.resMult, 0.0, 0.75), sampleRate);

          const double voiceSample = (filteredBody * ch.ampEnv * 1.35 + transientSig) * ch.trigRamp * ch.chokeMult * p.level;
          const double shaped = isVds7 ? fastTanh(voiceSample * 1.32) : safeAudioRail(voiceSample);

          mixL += shaped * vPanL_[u];
          mixR += shaped * vPanR_[u];

          ch.ampEnv *= ampCoeff;
          ch.noiseEnv = ch.ampEnv;
          ch.fltEnv *= fltCoeff;
          ch.bendEnv *= cymBendCoeff;
          ch.clickEnv *= isHhSlot ? clickDecayCoeff : bellDecayCoeff;
          continue;
        }

        // Stock HEX-V Drum Voice Card (BD, SD, LT, MT, HT, or cloned Drum pads)
        const double baseHz = vBaseFreqOrClk_[u];
        const double velBend = (idx == BD || idx == SD) ? 1.0 : 0.9 + ch.velNorm * 0.18;
        const double sweepOct = p.bend * 3.6 * ch.bendEnv * velBend;
        const double curHz = clamp(baseHz * fastExp2(sweepOct), 20.0, srMax42);
        ch.phase += curHz / sampleRate;
        if (ch.phase >= 1.0) ch.phase -= 1.0;

        const double triLin = triangleWave(ch.phase);
        const double sinFond = std::sin(TWO_PI * ch.phase);
        const double vcoRaw = triLin * 0.72 + sinFond * 0.28 + triLin * std::abs(triLin) * (isVds7 ? 0.14 : 0.06);
        ch.vcoLpfState += (vcoRaw - ch.vcoLpfState) * vcoLpfCoeff;

        const double hCoeff = (idx == SD) ? hpf400Coeff : hpf800Coeff;
        ch.noiseHpfState += (nWhite - ch.noiseHpfState) * hCoeff;
        const double noiseHp = (nWhite - ch.noiseHpfState) * 1.15;

        ch.clickHpfState += (nWhite - ch.clickHpfState) * clickHpfCoeff;
        const double clickPulse = ((nWhite - ch.clickHpfState) * 0.8 + sinFond * 0.25) * ch.clickEnv * p.click * 1.35;

        const double noiseInput = noiseHp * ch.ampEnv + clickPulse * 0.85;
        const double filterBaseHz = (idx == BD) ? 110.0 : (idx == SD ? 310.0 : 145.0);
        const double filterLog2Span = (idx == SD) ? LOG2_28 : LOG2_26;
        const double envModAmt = (idx == SD) ? ch.fltEnv * 0.14 : ch.fltEnv * 1.15;
        const double velCutMod = (ch.velNorm - 0.7) * 0.28;
        const double cutExp = clamp(p.tone + envModAmt * 0.62 + velCutMod, 0.0, 1.35);
        const double cutHz = filterBaseHz * fastExp2(cutExp * filterLog2Span) * envF.cutoffMult;
        const double res = (idx == SD) ? (isVds7 ? 0.38 : 0.22) : (isVds7 ? 0.26 : 0.05);

        const double filteredNoiseClick = ch.filter.process(
            noiseInput, cutHz, clamp(res * envF.resMult, 0.0, 0.82), sampleRate);

        const double vcoBody = ch.vcoLpfState * ch.ampEnv * (1.0 - p.balance);
        const double noisePortion = filteredNoiseClick * (0.28 + p.balance * 1.25);
        const double voiceSample = (vcoBody + noisePortion + clickPulse * 0.32) * ch.trigRamp * ch.chokeMult * 1.18 * p.level;
        const double bCoeff = (idx == BD) ? bdBendCoeff : (idx == SD ? sdBendCoeff : tomBendCoeff);

        const double shaped = isVds7 ? fastTanh(voiceSample * 1.32) : safeAudioRail(voiceSample);
        if (idx == BD || idx == LT) lowEnergySum += std::abs(shaped);

        mixL += shaped * vPanL_[u];
        mixR += shaped * vPanR_[u];

        ch.ampEnv *= ampCoeff;
        ch.noiseEnv = ch.ampEnv;
        ch.fltEnv *= fltCoeff;
        ch.bendEnv *= bCoeff;
        ch.clickEnv *= clickDecayCoeff;
        continue;
      }

      // =====================================================================
      // Lemons HEX-V EXTENDED ENGINE (END-GAME PERCUSSION & CYMBAL SYNTH)
      // =====================================================================
      const auto& e = p.ext;
      const double velDyn = (ch.velNorm - 0.7) * e.velTimbre;

      // Attack swell ramp (0..150 ms — great for Crash swell / reverse effects!)
      if (ch.attackEnv < 1.0) {
        const double attSec = std::max(0.0005, e.ampAttack * 0.15);
        ch.attackEnv = std::min(1.0, ch.attackEnv + dtSec / attSec);
      }
      ch.transAgeSec += dtSec;

      // Decay shaping (Exp / Punch / Gated)
      const double maxDecSec = p.isMetal ? 3.1 : 1.45;
      const double decBaseSec = (0.022 + std::pow(std::max(0.0, p.decay), 1.9) * maxDecSec) *
                                envF.envTimeMult * ch.hitDecMult * (1.0 + velDyn * 0.35);
      double shapedAmpEnv = ch.ampEnv;
      double ampStepCoeff = std::exp(-1.0 / (std::max(0.008, decBaseSec) * sampleRate));
      if (e.decayCurve == 1) { // Punch: holds fuller then drops fast
        shapedAmpEnv = std::sqrt(std::max(0.0, ch.ampEnv));
        ampStepCoeff = std::exp(-1.0 / (std::max(0.008, decBaseSec * 0.72) * sampleRate));
      } else if (e.decayCurve == 2) { // Gated 80s drum!
        ch.gateHoldSec += dtSec;
        const double gateDur = std::max(0.025, decBaseSec * 0.55);
        if (ch.gateHoldSec < gateDur) {
          ampStepCoeff = std::exp(-1.0 / (std::max(0.4, decBaseSec * 3.0) * sampleRate));
        } else {
          ampStepCoeff = std::exp(-1.0 / (0.014 * sampleRate)); // crisp 14 ms gate slam
        }
      }
      const double ampOutEnv = shapedAmpEnv * ch.attackEnv;

      // Pitch sweep curve & independent sweep time (5..600 ms)
      const double sweepSec = (0.005 + std::pow(e.sweepTime, 2.0) * 0.595) * envF.envTimeMult;
      const double sweepCoeff = std::exp(-1.0 / (sweepSec * sampleRate));
      double bendVal = ch.bendEnv;
      if (e.sweepCurve == 1) bendVal = clamp(ch.bendEnv, 0.0, 1.5);
      else if (e.sweepCurve == 2) bendVal = ch.bendEnv * ch.bendEnv * ch.bendEnv;

      // FM envelope & ratio (0.50 .. 8.00)
      const double fmDecSec = 0.005 + std::pow(e.fmDecay, 2.0) * 0.795;
      const double fmCoeff = std::exp(-1.0 / (fmDecSec * sampleRate));
      const double fmRatioVal = 0.5 + e.fmRatio * 7.5;
      const double fmIdx = clamp(e.fmDepth + e.velMod(4, ch.velNorm) * 0.8, 0.0, 1.0) *
                           (1.0 + std::max(0.0, velDyn) * 0.8) * 5.2 * ch.fmEnv;

      // 1. TONE / METALLIC CORE
      double toneSig = 0.0;
      double metalDirectBody = 0.0;
      if (p.isMetal) {
        const double baseClk = vBaseFreqOrClk_[u] * ch.hitPitchMult;
        const double clockHz = clamp(baseClk * fastExp2(p.bend * 2.1 * bendVal), 1800.0, srMax195);
        const double w = e.waveform; // 0=EPROM, 0.33=6-Osc Analog, 0.67=Modal B20 Bronze, 1.0=Dark China

        // Always advance Lemons 2732 EPROM counter when needed (pure EPROM or subtle hardware sheen on Bronze/China)
        ch.epromPhase += clockHz / sampleRate;
        while (ch.epromPhase >= 1.0) {
          ch.epromPhase -= 1.0;
          ch.epromIdx += ch.epromDir;
          if (ch.epromIdx >= EPROM_LEN - 1) { ch.epromIdx = EPROM_LEN - 1; ch.epromDir = -1; }
          else if (ch.epromIdx <= 0) { ch.epromIdx = 0; ch.epromDir = 1; }
        }
        ch.epromHold = static_cast<double>(epromTable_[ch.epromIdx]);
        const double epromSig = ch.epromHold * ampOutEnv;

        // Generator B: 6-Oscillator Analog Metallic + CMOS XOR Ring-Mod Network (8008 / Open Hat)
        double metal6Sig = 0.0;
        if (w > 0.03 && w < 0.66) {
          const double fBase = clamp(390.0 * fastExp2(p.pitch * 1.85 + p.bend * 1.15 * bendVal) * ch.hitPitchMult, 180.0, 3200.0);
          const double spread = 0.94 + e.harmSpread * 0.32;
          double sq[6];
          double sqSum = 0.0;
          for (int k = 0; k < 6; ++k) {
            const size_t ku = static_cast<size_t>(k);
            const double fk = clamp(fBase * std::pow(kMetal6Ratios[ku], spread), 140.0, srMax44);
            double& ph = ch.metal6Phase[ku];
            ph += fk / sampleRate;
            if (ph >= 1.0) ph -= 1.0;
            // Band-softened asymmetric pulse + XOR ring-mod source
            sq[k] = (ph < 0.48 ? 1.0 : -1.0);
            sqSum += sq[k];
          }
          // Authentic CMOS XOR / ring-mod cross-products create dense high-frequency metallic sidebands
          const double xorRing = (sq[0] * sq[3] + sq[1] * sq[4] + sq[2] * sq[5]) * 0.34;
          const double rawCluster = sqSum * 0.14 + xorRing + epromSig * 0.14;
          ch.extMetalBp1 += (rawCluster - ch.extMetalBp1) * extMetalBpLpC;
          ch.extMetalBp2 += (ch.extMetalBp1 - ch.extMetalBp2) * extMetalBpHpC;
          metal6Sig = ((ch.extMetalBp1 - ch.extMetalBp2) * 1.65 + rawCluster * 0.32) * ampOutEnv;
        }

        // Generator C/D (v43 Acoustic B20 Physical Bronze Plate & Conical China):
        // Replaces aliased square waves with chaotic nonlinear sine-FM bronze turbulence +
        // 3-band frequency-dependent acoustic plate wash (Body / Shimmer / Air) + 4-stage phase dispersion.
        // Zero organ whistling, zero square-wave buzz, zero digital grit.
        double bronzeSig = 0.0;
        if (w > 0.34) {
          const double chinaBlend = clamp((w - 0.67) / 0.33, 0.0, 1.0);
          static constexpr std::array<double, 6> kMidBronzeRatios = {1.000, 1.371, 1.819, 2.347, 3.019, 3.881};
          static constexpr std::array<double, 6> kHiAirRatios = {1.000, 1.293, 1.667, 2.113, 2.671, 3.317};
          static constexpr std::array<double, 4> kApCoeffs = {0.72, -0.66, 0.54, -0.44};

          // Two-stage impact-to-bloom envelope (acoustic cymbals bloom organically right after stick contact)
          const double bloomCoeff = 1.0 - std::exp(-1.0 / ((0.006 + e.shimmer * 0.028) * sampleRate));
          ch.cymBloomEnv += (1.0 - ch.cymBloomEnv) * bloomCoeff;
          const double bloomGain = (1.0 - e.shimmer * 0.24) + ch.cymBloomEnv * (e.shimmer * 0.32);

          // High-frequency noise derivative (violet air tilt) for silky acoustic top-end
          const double nDiff = nWhite - ch.nPrevMetal;
          ch.nPrevMetal = nWhite;

          // Nonlinear plate wave-turbulence index: denser chaotic shimmer on impact, smoother silk in tail
          const double turbIdx = (0.58 + 0.72 * ch.fltEnv) * (0.65 + e.harmSpread * 0.65) * (1.0 + chinaBlend * 0.55);

          // Bank 1: Mid-Bronze inharmonic chaotic sine-FM plate modes (780 Hz - 4.8 kHz warm bronze body/shimmer)
          const double fMidBase = clamp((760.0 - chinaBlend * 180.0) * fastExp2(p.pitch * 1.18 + p.bend * 0.55 * bendVal) * ch.hitPitchMult, 340.0, 2400.0);
          const double midSpread = 0.90 + e.harmSpread * 0.28;
          double mSin[6];
          double midSum = 0.0;
          for (int k = 0; k < 6; ++k) {
            const size_t ku = static_cast<size_t>(k);
            const double fk = clamp(fMidBase * std::pow(kMidBronzeRatios[ku], midSpread), 240.0, srMax44);
            double& ph = ch.bronzeMidPhase[ku];
            ph += fk / sampleRate;
            if (ph >= 1.0) ph -= 1.0;
            const double fb = ch.bronzePrev[ku] * turbIdx;
            const double sv = std::sin(TWO_PI * ph + fb);
            ch.bronzePrev[ku] = sv;
            mSin[k] = sv;
            midSum += sv;
          }
          // Pairwise multiplicative ring products create dense continuous bronze sidebands without aliasing
          const double midRing = (mSin[0] * mSin[3] + mSin[1] * mSin[4] + mSin[2] * mSin[5]) * 0.36;
          const double midCarrier = midSum * 0.14 + midRing * 0.62;

          // Bank 2: Upper-Air inharmonic chaotic sine-FM shimmer (2.8 - 13.5 kHz silky bronze sheen)
          const double fHiBase = clamp((2850.0 - chinaBlend * 420.0) * fastExp2(p.pitch * 0.88) * ch.hitPitchMult, 1400.0, 5600.0);
          double hSin[6];
          double hiSum = 0.0;
          for (int k = 0; k < 6; ++k) {
            const size_t ku = static_cast<size_t>(k);
            const double fk = clamp(fHiBase * kHiAirRatios[ku], 1150.0, srMax44);
            double& ph = ch.metalHiPhase[ku];
            ph += fk / sampleRate;
            if (ph >= 1.0) ph -= 1.0;
            const double fb = ch.bronzePrev[ku + 6u] * (turbIdx * 0.85);
            const double sv = std::sin(TWO_PI * ph + fb);
            ch.bronzePrev[ku + 6u] = sv;
            hSin[k] = sv;
            hiSum += sv;
          }
          const double hiRing = (hSin[0] * hSin[4] + hSin[1] * hSin[5] + hSin[2] * hSin[3]) * 0.36;
          const double hiCarrier = hiSum * 0.11 + hiRing * 0.64;

          // Continuous acoustic bronze continuum: dense metallic-colored noise + chaotic plate modes
          const double noiseColor = nWhite * 0.58 + nDiff * 0.42;
          const double ringWash = noiseColor * (0.48 * midCarrier + 0.52 * hiCarrier);
          const double airNoise = nDiff * 0.38 + nWhite * 0.30;
          const double rawWash = ringWash * 0.58 + airNoise * 0.52 + (midCarrier * 0.12 + hiCarrier * 0.10);

          // 4-stage cascaded first-order allpass phase disperser smears coherence into physical plate resonance
          double disp = rawWash;
          for (int st = 0; st < 4; ++st) {
            const size_t su = static_cast<size_t>(st);
            const double y = kApCoeffs[su] * (disp - ch.cymApY[su]) + ch.cymApX[su];
            ch.cymApX[su] = disp;
            ch.cymApY[su] = y;
            disp = y;
          }

          // Frequency-dependent acoustic plate damping:
          // Band 1: Warm Bronze Body/Mid (900 Hz - 5.2 kHz, decays naturally with full ampOutEnv)
          const double bodyDampHz = clamp((2800.0 + p.pitch * 3200.0) + (6800.0 - chinaBlend * 2200.0) * ch.fltEnv, 1800.0, srMax44);
          const double washLpC = 1.0 - std::exp((-TWO_PI * bodyDampHz) / sampleRate);
          ch.cymWashLp += (disp - ch.cymWashLp) * washLpC;

          // Band 2: Silky High-Air Sizzle (> 6.2 kHz, bright on impact, melts softly faster than mid wash!)
          const double airHpC = 1.0 - std::exp((-TWO_PI * 6200.0) / sampleRate);
          ch.cymAirHp += (disp - ch.cymAirHp) * airHpC;
          const double airDecayWeight = 0.24 + 0.54 * ch.fltEnv; // Natural high-frequency plate air damping!
          const double airSilk = (disp - ch.cymAirHp) * airDecayWeight * (1.0 - chinaBlend * 0.30);

          // Organic slow bronze plate beating (e.shimmer)
          ch.shimmerPhase += (2.8 + e.shimmer * 4.4) * dtSec;
          if (ch.shimmerPhase >= 1.0) ch.shimmerPhase -= 1.0;
          const double shimMod = 1.0 + e.shimmer * 0.12 * std::sin(TWO_PI * ch.shimmerPhase);

          // Focused Ride Bow / Cast Bell Dome ping (4-mode realistic cast bronze bell, damped naturally!)
          double bellPing = 0.0;
          if (chinaBlend < 0.65 && (e.fmDepth > 0.03 || ch.bellEnv > 0.001)) {
            const double bellAmt = (1.0 - chinaBlend * 1.4) * (0.08 + e.fmDepth * 0.44);
            if (bellAmt > 0.005) {
              const double fBell = clamp(2280.0 * fastExp2(p.pitch * 0.92 + (e.fmRatio - 0.35) * 0.55) * ch.hitPitchMult, 1100.0, 6400.0);
              ch.bellPhase1 += fBell / sampleRate;
              ch.bellPhase2 += clamp(fBell * 1.506, 1500.0, srMax44) / sampleRate;
              ch.bellPhase3 += clamp(fBell * 2.094, 1800.0, srMax44) / sampleRate;
              if (ch.bellPhase1 >= 1.0) ch.bellPhase1 -= 1.0;
              if (ch.bellPhase2 >= 1.0) ch.bellPhase2 -= 1.0;
              if (ch.bellPhase3 >= 1.0) ch.bellPhase3 -= 1.0;
              const double dome = (std::sin(TWO_PI * ch.bellPhase1) * 0.54 +
                                   std::sin(TWO_PI * ch.bellPhase2) * 0.30 +
                                   std::sin(TWO_PI * ch.bellPhase3) * 0.16);
              bellPing = dome * ch.bellEnv * ch.bellEnv * bellAmt;
            }
          }

          double plateOut = (ch.cymWashLp * 0.98 + airSilk * 0.92) * ampOutEnv * bloomGain * shimMod + bellPing;

          // Conical Oriental China flange bark: upturned-edge acoustic trash roar (1.3-3.2 kHz), clean & natural!
          if (chinaBlend > 0.02) {
            const double flangeFc = clamp((1480.0 + p.pitch * 1300.0 + e.harmSpread * 380.0), 980.0, 3900.0);
            const double flLpC = 1.0 - std::exp((-TWO_PI * (flangeFc * 1.55)) / sampleRate);
            const double flHpC = 1.0 - std::exp((-TWO_PI * (flangeFc * 0.64)) / sampleRate);
            const double flangeIn = disp * 1.18 + (midCarrier * noiseColor) * 0.88;
            ch.cymFlangeBp1 += (flangeIn - ch.cymFlangeBp1) * flLpC;
            ch.cymFlangeBp2 += (ch.cymFlangeBp1 - ch.cymFlangeBp2) * flHpC;
            const double flangeBand = (ch.cymFlangeBp1 - ch.cymFlangeBp2);
            const double trashEnv = ampOutEnv * (0.34 + 0.66 * ch.fltEnv);
            const double chinaTrash = fastTanh(flangeBand * (1.45 + 0.75 * ch.fltEnv)) * 0.80 * trashEnv;
            const double dryWash = (ch.cymWashLp * 0.64 + airSilk * 0.52) * trashEnv;
            const double chinaSig = chinaTrash * 0.68 + dryWash * 0.60;
            plateOut = plateOut * (1.0 - chinaBlend) + chinaSig * chinaBlend;
          }

          bronzeSig = plateOut * ch.attackEnv;
        }

        double rawMetal = 0.0;
        if (w <= 0.333) {
          const double t = w * 3.0;
          rawMetal = epromSig * (1.0 - t) + metal6Sig * t;
        } else if (w <= 0.667) {
          const double t = (w - 0.333) * 3.0;
          rawMetal = metal6Sig * (1.0 - t) + bronzeSig * t;
        } else {
          rawMetal = bronzeSig;
        }

        // Musical pitch-tracking 2-pole Cymbal High-Pass Filter:
        // Preserves natural 550-950 Hz bronze body on large 18"-22" rides/crashes while keeping splashes & hats crisp!
        double hpC = cyHpfCoeff;
        if (w >= 0.15 && w <= 0.52) {
          hpC = extMetal6HpfC;
        } else if (w > 0.52) {
          const double cb = clamp((w - 0.67) / 0.33, 0.0, 1.0);
          const double bronzeHpHz = clamp((480.0 + p.pitch * 980.0) * (1.0 - cb * 0.22), 380.0, 2200.0);
          hpC = 1.0 - std::exp((-TWO_PI * bronzeHpHz) / sampleRate);
        }
        ch.extMetalHp1 += (rawMetal - ch.extMetalHp1) * hpC;
        const double mhp1 = rawMetal - ch.extMetalHp1;
        ch.extMetalHp2 += (mhp1 - ch.extMetalHp2) * hpC;
        metalDirectBody = (mhp1 - ch.extMetalHp2) * 1.42;

        // Optional low metallic gong/dome sub weight (added post-cymbal-HPF when user explicitly dials SUB OCT > 0)
        if (e.subOct > 0.001) {
          const double subHz = clamp(240.0 * fastExp2(p.pitch * 1.5 + p.bend * bendVal) * ch.hitPitchMult, 55.0, 950.0);
          ch.subPhase += subHz / sampleRate;
          if (ch.subPhase >= 1.0) ch.subPhase -= 1.0;
          metalDirectBody += std::sin(TWO_PI * ch.subPhase) * ampOutEnv * e.subOct * 0.45;
        }
      } else {
        // EXTENDED Drum Voice Card
        const double baseHz = vBaseFreqOrClk_[u] * ch.hitPitchMult;
        const double curHz = clamp(baseHz * fastExp2(p.bend * 3.6 * bendVal), 18.0, srMax42);
        ch.fmPhase += clamp(curHz * fmRatioVal, 10.0, srMax42) / sampleRate;
        if (ch.fmPhase >= 1.0) ch.fmPhase -= 1.0;
        const double fmMod = (fmIdx > 1e-4) ? std::sin(TWO_PI * ch.fmPhase) * fmIdx : 0.0;

        ch.phase += curHz / sampleRate;
        if (ch.phase >= 1.0) ch.phase -= 1.0;
        const double pMod = ch.phase + fmMod * 0.15915494; // rad -> cycles
        const double phWrap = pMod - std::floor(pMod);

        const double sSin = std::sin(TWO_PI * phWrap);
        const double sTri = triangleWave(phWrap);
        const double sSaw = 2.0 * phWrap - 1.0;
        const double sPls = (phWrap < 0.36 ? 1.0 : -1.0);
        const double w = e.waveform;
        double vcoWave = sTri;
        if (w <= 0.333) {
          const double t = w * 3.0;
          vcoWave = sSin * (1.0 - t) + sTri * t;
        } else if (w <= 0.667) {
          const double t = (w - 0.333) * 3.0;
          vcoWave = sTri * (1.0 - t) + sSaw * t;
        } else {
          const double t = (w - 0.667) * 3.0;
          vcoWave = sSaw * (1.0 - t) + sPls * t;
        }

        // Bessel circular membrane overtones (1.593x and 2.136x)
        if (e.harmSpread > 0.001) {
          ch.mode2Phase += clamp(curHz * (1.593 + e.harmSpread * 0.14), 25.0, srMax42) / sampleRate;
          ch.mode3Phase += clamp(curHz * (2.136 + e.harmSpread * 0.28), 30.0, srMax42) / sampleRate;
          if (ch.mode2Phase >= 1.0) ch.mode2Phase -= 1.0;
          if (ch.mode3Phase >= 1.0) ch.mode3Phase -= 1.0;
          const double mEnv = ch.ampEnv * ch.ampEnv;
          vcoWave += (std::sin(TWO_PI * ch.mode2Phase) * 0.42 +
                      std::sin(TWO_PI * ch.mode3Phase) * 0.26) *
                     e.harmSpread * mEnv;
        }

        // Sub-octave weight (-1 oct)
        if (e.subOct > 0.001) {
          ch.subPhase += (curHz * 0.5) / sampleRate;
          if (ch.subPhase >= 1.0) ch.subPhase -= 1.0;
          vcoWave += std::sin(TWO_PI * ch.subPhase) * e.subOct * 0.72;
        }

        ch.vcoLpfState += (vcoWave - ch.vcoLpfState) * vcoLpfCoeff;
        const double rawBlend = clamp(std::max(e.waveform > 0.4 ? (e.waveform - 0.4) * 1.6 : 0.0, e.fmDepth), 0.0, 1.0);
        toneSig = ch.vcoLpfState * (1.0 - rawBlend * 0.75) + vcoWave * (rawBlend * 0.75);
      }

      // 2. NOISE, SNARE WIRE & WASH
      double rawNoise = nWhite;
      if (e.noiseType == 1) { // Pink
        ch.pink0 = 0.99765 * ch.pink0 + nWhite * 0.0990460;
        ch.pink1 = 0.96300 * ch.pink1 + nWhite * 0.2965164;
        ch.pink2 = 0.57000 * ch.pink2 + nWhite * 1.0526913;
        rawNoise = (ch.pink0 + ch.pink1 + ch.pink2 + nWhite * 0.1848) * 0.34;
      } else if (e.noiseType == 2) { // Banded mid-focused (SR-invariant ~2.7 kHz LP / ~820 Hz HP)
        const double bLpC = 1.0 - std::exp((-TWO_PI * 2700.0) / sampleRate);
        const double bHpC = 1.0 - std::exp((-TWO_PI * 820.0) / sampleRate);
        ch.pink0 += (nWhite - ch.pink0) * bLpC;
        ch.pink1 += (ch.pink0 - ch.pink1) * bHpC;
        rawNoise = (ch.pink0 - ch.pink1) * 2.2;
      } else if (e.noiseType == 3) { // Granular stepped ZOH (SR-invariant ~8.8 kHz clock)
        const int grainPeriod = std::max(1, static_cast<int>(std::round(5.0 * (sampleRate / 44100.0))));
        if (++ch.grainCnt >= grainPeriod) {
          ch.grainCnt = 0;
          ch.grainHold = nWhite;
        }
        rawNoise = ch.grainHold * 1.15;
      } else if (e.noiseType == 4) { // Metallic high-freq carrier ring-mod sizzle (live phases!)
        ch.metalNoisePhase1 += clamp(4180.0 * ch.hitPitchMult, 800.0, srMax44) / sampleRate;
        ch.metalNoisePhase2 += clamp(6937.0 * ch.hitPitchMult, 1200.0, srMax44) / sampleRate;
        if (ch.metalNoisePhase1 >= 1.0) ch.metalNoisePhase1 -= 1.0;
        if (ch.metalNoisePhase2 >= 1.0) ch.metalNoisePhase2 -= 1.0;
        const double mCarrier = std::sin(TWO_PI * ch.metalNoisePhase1) + std::sin(TWO_PI * ch.metalNoisePhase2);
        rawNoise = nWhite * (0.55 + 0.45 * mCarrier) * 1.15;
      }

      const double nHpHz = 80.0 * std::pow(125.0, e.noiseHpf);      // 80 Hz .. 10 kHz
      const double nLpHz = 800.0 * std::pow(22.5, e.noiseLpf);      // 800 Hz .. 18 kHz
      const double nHpC = 1.0 - std::exp((-TWO_PI * clamp(nHpHz, 40.0, srMax44)) / sampleRate);
      const double nLpC = 1.0 - std::exp((-TWO_PI * clamp(nLpHz, 200.0, srMax44)) / sampleRate);
      ch.extNoiseHp += (rawNoise - ch.extNoiseHp) * nHpC;
      const double nHpOut = rawNoise - ch.extNoiseHp;
      ch.extNoiseLp += (nHpOut - ch.extNoiseLp) * nLpC;
      double noiseShaped = ch.extNoiseLp * 1.35;

      // Independent Noise Decay (15 ms .. 3.5 s)
      const double nDecSec = (0.015 + std::pow(e.noiseDecay, 2.2) * 3.485) * ch.hitDecMult;
      const double nDecCoeff = std::exp(-1.0 / (nDecSec * sampleRate));

      // Shimmer modulation on cymbal wash (dedicated phase so plate shimmerPhase is not double-stepped)
      if (e.shimmer > 0.001) {
        ch.noiseShimmerPhase += (4.8 + e.shimmer * 6.2) * dtSec;
        if (ch.noiseShimmerPhase >= 1.0) ch.noiseShimmerPhase -= 1.0;
        noiseShaped *= (1.0 - e.shimmer * 0.24 + e.shimmer * 0.24 * std::sin(TWO_PI * ch.noiseShimmerPhase));
      }

      // Snare Wire delayed bottom-head comb resonator
      double wireSig = 0.0;
      if (e.snareWire > 0.001) {
        const double bodyRef = p.isMetal ? metalDirectBody : (toneSig * ampOutEnv);
        ch.wireBuf[static_cast<size_t>(ch.wireWrite)] = static_cast<float>(noiseShaped * ch.noiseEnv + bodyRef * 0.45);
        const int d1 = std::min(WIRE_BUF_SIZE - 2, std::max(8, static_cast<int>(0.0014 * sampleRate)));
        const int d2 = std::min(WIRE_BUF_SIZE - 2, std::max(12, static_cast<int>(0.0021 * sampleRate)));
        const int d3 = std::min(WIRE_BUF_SIZE - 2, std::max(6, static_cast<int>(0.00085 * sampleRate)));
        const double tA = ch.wireBuf[static_cast<size_t>((ch.wireWrite - d1 + WIRE_BUF_SIZE) & (WIRE_BUF_SIZE - 1))];
        const double tB = ch.wireBuf[static_cast<size_t>((ch.wireWrite - d2 + WIRE_BUF_SIZE) & (WIRE_BUF_SIZE - 1))];
        const double tC = ch.wireBuf[static_cast<size_t>((ch.wireWrite - d3 + WIRE_BUF_SIZE) & (WIRE_BUF_SIZE - 1))];
        ch.wireWrite = (ch.wireWrite + 1) & (WIRE_BUF_SIZE - 1);
        wireSig = (tA * 0.52 - tB * 0.36 + tC * 0.30) * e.snareWire * 1.45;
      }

      // 3. TRANSIENT & EXCITER (Click / Stick / Beater / Rim / Cast Bell / Studio Multi-Clap)
      const double trHz = clamp(300.0 * std::pow(33.3, e.transTone), 250.0, srMax44);
      const double trDecSec = 0.001 + std::pow(e.transDecay, 2.0) * 0.079; // 1..80 ms crisp transient
      const double trDecCoeff = std::exp(-1.0 / (trDecSec * sampleRate));
      const double bellDecSec = 0.025 + std::pow(e.transDecay, 1.7) * 0.355; // 25..380 ms cast bronze bell ring!
      const double bellEnvCoeff = std::exp(-1.0 / (bellDecSec * sampleRate));
      const double trLpC = 1.0 - std::exp((-TWO_PI * trHz) / sampleRate);
      const double trHpC = 1.0 - std::exp((-TWO_PI * (trHz * 0.45)) / sampleRate);
      ch.transBp1 += (nWhite - ch.transBp1) * trLpC;
      ch.transBp2 += (ch.transBp1 - ch.transBp2) * trHpC;
      const double trBp = (ch.transBp1 - ch.transBp2) * 2.1;

      double transientSig = 0.0;
      if (e.transMode == 0) { // Stock Click
        transientSig = trBp * ch.clickEnv * p.click * 1.35;
      } else if (e.transMode == 1) { // Hickory Wood Stick Tip
        ch.transPhase1 += trHz / sampleRate;
        ch.transPhase2 += clamp(trHz * 2.18, 400.0, srMax44) / sampleRate;
        if (ch.transPhase1 >= 1.0) ch.transPhase1 -= 1.0;
        if (ch.transPhase2 >= 1.0) ch.transPhase2 -= 1.0;
        const double tipPing = std::sin(TWO_PI * ch.transPhase1) * 0.52 + std::sin(TWO_PI * ch.transPhase2) * 0.28;
        transientSig = (tipPing + trBp * 0.65) * ch.clickEnv * p.click * 1.38;
      } else if (e.transMode == 2) { // Felt Beater
        const double bHz = clamp(trHz * 0.35, 120.0, 1800.0);
        ch.transPhase1 += bHz / sampleRate;
        if (ch.transPhase1 >= 1.0) ch.transPhase1 -= 1.0;
        transientSig = (std::sin(TWO_PI * ch.transPhase1) * 0.75 + ch.transBp1 * 0.5) * ch.clickEnv * p.click * 1.5;
      } else if (e.transMode == 3) { // Rim Crack
        ch.transPhase1 += trHz / sampleRate;
        ch.transPhase2 += clamp(trHz * 1.62, 300.0, srMax44) / sampleRate;
        if (ch.transPhase1 >= 1.0) ch.transPhase1 -= 1.0;
        if (ch.transPhase2 >= 1.0) ch.transPhase2 -= 1.0;
        transientSig = (std::sin(TWO_PI * ch.transPhase1) * 0.55 +
                        std::sin(TWO_PI * ch.transPhase2) * 0.45 + trBp * 0.4) *
                       ch.clickEnv * p.click * 1.55;
      } else if (e.transMode == 4) { // 3-Partial Acoustic Ride Bell Dome + Articulate Stick Tip Ping
        const double b1Hz = clamp(trHz * 0.82, 1050.0, srMax44);
        const double b2Hz = clamp(b1Hz * 1.563, 1550.0, srMax44);
        const double b3Hz = clamp(b1Hz * 2.417, 2300.0, srMax44);
        ch.transPhase1 += b1Hz / sampleRate;
        ch.transPhase2 += b2Hz / sampleRate;
        ch.transPhase3 += b3Hz / sampleRate;
        if (ch.transPhase1 >= 1.0) ch.transPhase1 -= 1.0;
        if (ch.transPhase2 >= 1.0) ch.transPhase2 -= 1.0;
        if (ch.transPhase3 >= 1.0) ch.transPhase3 -= 1.0;
        const double domeMod = std::sin(TWO_PI * ch.transPhase3) * (0.16 + 0.38 * ch.clickEnv);
        const double domeRing = (std::sin(TWO_PI * ch.transPhase1 + domeMod * 0.35) * 0.62 +
                                 std::sin(TWO_PI * ch.transPhase2 + domeMod * 0.22) * 0.28 +
                                 std::sin(TWO_PI * ch.transPhase3) * 0.14) *
                                ch.bellEnv;
        const double stickTip = trBp * ch.clickEnv * 0.82;
        transientSig = (domeRing * 0.74 + stickTip) * p.click * 1.15;
      } else if (e.transMode == 5) { // Studio Multi-Clap (dual palm/skin formants + 4 staggered snaps + room tail)
        const double spMs = 6.0 + e.clapSpread * 36.0; // 6..42 ms human hand spread
        const double ageMs = ch.transAgeSec * 1000.0;
        const double tailMs = 42.0 + e.transDecay * 190.0;
        double snapEnv = 0.0;
        static constexpr double kClapOffsets[4] = {0.0, 0.29, 0.63, 1.0};
        for (int k = 0; k < 4; ++k) {
          const double t0 = spMs * kClapOffsets[k];
          if (ageMs >= t0) {
            const double dtM = ageMs - t0;
            snapEnv += (k == 3 ? 0.95 : 0.78) * std::exp(-dtM / (k == 3 ? 5.2 : 3.4));
          }
        }
        const double roomEnv = (ageMs >= spMs) ? (0.42 * std::exp(-(ageMs - spMs) / tailMs)) : 0.0;
        ch.clapFormant1 += (nWhite - ch.clapFormant1) * clapF1C;
        ch.clapFormant2 += (nWhite - ch.clapFormant2) * clapF2C;
        const double palmBody = (ch.clapFormant2 - ch.clapFormant1) * 2.35; // 1.18..2.85 kHz vocal/palm band
        transientSig = (palmBody * 0.72 + trBp * 0.45) * (snapEnv + roomEnv) * (0.40 + p.click * 1.15) * ch.velNorm;
      }

      // Combine Tone + Noise + Snare Wire + Transient
      const double preFltBody = p.isMetal
                                    ? (metalDirectBody * (1.0 - p.balance * 0.68) + noiseShaped * ch.noiseEnv * p.balance * 1.12)
                                    : (toneSig * ampOutEnv * (1.0 - p.balance) + noiseShaped * ch.noiseEnv * (0.25 + p.balance * 1.25));
      // Velocity -> noise scales the noise and wire layers against the tone.
      const double velNoise = clamp(e.velMod(5, ch.velNorm) * 1.5, -1.0, 2.0);
      const double fltIn = preFltBody + wireSig + transientSig * 0.65 +
                           velNoise * (noiseShaped * ch.noiseEnv * p.balance * 1.12 + wireSig);

      // 4. FILTER & EQ (SSM2044 LPF / SVF BPF / HPF / Notch + Bipolar Filter Env + Low/High Shelf)
      // Cymbal card spans 1,150 Hz .. 21,800 Hz (clamped to 0.44*SR) so 8..18 kHz bronze air is never choked!
      const double fDecSec = 0.015 + std::pow(e.filterDecay, 2.0) * 1.985;
      const double fDecCoeff = std::exp(-1.0 / (fDecSec * sampleRate));
      const double fBaseHz = p.isMetal ? 1150.0 : 90.0;
      const double fSpan = p.isMetal ? 4.25 : 7.2; // octaves
      const double envShift = (e.filterEnv >= 0.0)
                                  ? (e.filterEnv * ch.fltEnv * 0.85)
                                  : (e.filterEnv * ch.fltEnv * 0.95);
      const double cutNorm = clamp(p.tone + envShift + velDyn * 0.45, 0.0, 1.35);
      const double cutHz = clamp(fBaseHz * fastExp2(cutNorm * fSpan) * envF.cutoffMult * ch.hitCutMult,
                                 45.0, p.isMetal ? srMax44 : srMax42);
      const double resVal = clamp(e.resonance * 0.95 * envF.resMult, 0.0, 0.95);

      double fltOut = fltIn;
      if (e.filterMode == 0) {
        fltOut = ch.filter.process(fltIn, cutHz, resVal, sampleRate);
      } else {
        double lp = 0.0, bp = 0.0, hp = 0.0, nt = 0.0;
        ch.svf.process(fltIn, cutHz, resVal, sampleRate, lp, bp, hp, nt);
        if (e.filterMode == 1) fltOut = bp * 1.45;
        else if (e.filterMode == 2) fltOut = hp;
        else fltOut = nt;
      }

      double sig = fltOut + transientSig * 0.38;

      // Low & High Shelf EQ (-12..+12 dB)
      if (std::abs(e.lowShelf) > 0.002) {
        ch.lowShelfState += (sig - ch.lowShelfState) * lowEqCoeff;
        const double lg = fastExp2(e.lowShelf * 2.0) - 1.0;
        sig += ch.lowShelfState * lg;
      }
      if (std::abs(e.highShelf) > 0.002) {
        ch.highShelfState += (sig - ch.highShelfState) * highEqCoeff;
        const double hg = fastExp2(e.highShelf * 2.0) - 1.0;
        sig += (sig - ch.highShelfState) * hg;
      }

      // 5. DRIVE + ASYMMETRY BIAS + PUNCH + BIT/CLOCK CRUNCH
      const double drive = clamp(e.drive + e.velMod(6, ch.velNorm), 0.0, 1.0);
      if (drive > 0.002 || std::abs(e.driveBias) > 0.002) {
        const double gain = 1.0 + drive * drive * 13.0;
        const double bias = e.driveBias * 0.65;
        const double driven = fastTanh(sig * gain + bias) - fastTanh(bias);
        const double dcOut = driven - ch.dcBlockX1 + dcR * ch.dcBlockY1;
        ch.dcBlockX1 = driven;
        ch.dcBlockY1 = dcOut;
        sig = dcOut * (1.0 / (1.0 + drive * 0.35));
      }

      if (std::abs(e.punch) > 0.002) {
        const double absS = std::abs(sig);
        ch.punchFast += (absS - ch.punchFast) * punchFastC;
        ch.punchSlow += (absS - ch.punchSlow) * punchSlowC;
        const double transDelta = clamp((ch.punchFast - ch.punchSlow) * 4.5, -0.8, 1.5);
        sig *= clamp(1.0 + e.punch * transDelta * 1.25, 0.2, 2.4);
      }

      if (e.bitClock > 0.002) {
        const double rateDiv = std::max(1.0, (1.0 + e.bitClock * e.bitClock * 18.0) * (sampleRate / 44100.0));
        ch.bitPhase += 1.0 / rateDiv;
        if (ch.bitPhase >= 1.0) {
          ch.bitPhase -= 1.0;
          const double bits = 12.0 - e.bitClock * 9.0;
          const double steps = std::pow(2.0, bits - 1.0);
          ch.bitHold = std::round(clamp(sig, -1.5, 1.5) * steps) / steps;
        }
        sig = ch.bitHold;
      }

      sig = safeAudioRail(sig * ch.trigRamp * ch.chokeMult * 1.18 * p.level);
      if (!p.isMetal && vBaseFreqOrClk_[u] < 130.0) lowEnergySum += std::abs(sig);

      // Stereo Width decorrelation (0.0 = pure mono panned, 1.0 = lush wide stereo all-pass spread)
      double sigL = sig;
      double sigR = sig;
      if (e.stereoWidth > 0.002) {
        const double aL1 = 0.62, aL2 = -0.48;
        const double yL1 = -aL1 * sig + ch.apL1;
        ch.apL1 = sig + aL1 * yL1;
        const double yL2 = -aL2 * yL1 + ch.apL2;
        ch.apL2 = yL1 + aL2 * yL2;

        const double aR1 = -0.58, aR2 = 0.44;
        const double yR1 = -aR1 * sig + ch.apR1;
        ch.apR1 = sig + aR1 * yR1;
        const double yR2 = -aR2 * yR1 + ch.apR2;
        ch.apR2 = yR1 + aR2 * yR2;

        const double w = e.stereoWidth * 0.72;
        sigL = sig * (1.0 - w * 0.35) + yL2 * (w * 0.45);
        sigR = sig * (1.0 - w * 0.35) + yR2 * (w * 0.45);
      }

      mixL += sigL * vPanL_[u];
      mixR += sigR * vPanR_[u];

      // Advance envelopes
      ch.ampEnv *= ampStepCoeff;
      ch.noiseEnv *= nDecCoeff;
      ch.fltEnv *= fDecCoeff;
      ch.fmEnv *= fmCoeff;
      ch.clickEnv *= trDecCoeff;
      ch.bellEnv *= (e.transMode == 4) ? bellEnvCoeff : trDecCoeff;
      if (e.sweepCurve == 1) {
        ch.bendEnv = std::max(0.0, ch.bendEnv - dtSec / std::max(0.005, sweepSec));
      } else {
        ch.bendEnv *= sweepCoeff;
      }
    }

    // Global Kit PSU SAG (organic shared analog power rail droop under heavy bass hits; 100% bypassed at 0.0)
    double railMult = 1.0;
    if (psuSag_ > 0.0005) {
      const double targetLoad = clamp(lowEnergySum * 0.85 + (std::abs(mixL) + std::abs(mixR)) * 0.14, 0.0, 2.5);
      const double c = (targetLoad > psuRailEnv_) ? psuAttC : psuRelC;
      psuRailEnv_ += (targetLoad - psuRailEnv_) * c;
      railMult = clamp(1.0 - psuSag_ * 0.38 * std::min(1.0, psuRailEnv_), 0.55, 1.0);
    }

    const double mGain = masterVolToGain(masterVol_ / 1.5);
    outL[i] += static_cast<float>(safeAudioRail(mixL * 0.72 * mGain * railMult));
    outR[i] += static_cast<float>(safeAudioRail(mixR * 0.72 * mGain * railMult));
  }
}

} // namespace VibeVolt::Dsp
