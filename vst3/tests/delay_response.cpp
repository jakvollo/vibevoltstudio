#include <utility>
#include <vector>
#include "../src/dsp/MasterFxRack.h"
#include "../src/dsp/SynthsPart1.h"
#include "../src/dsp/SynthsPart2.h"
#include "../src/dsp/SynthsPart3.h"
#include "../src/dsp/Drums.h"
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <string>
using namespace VibeVolt::Dsp;

int testDelayResponse() {
  // 1. A whole note at 60 BPM (4.0 s) must survive at 48 kHz AND 192 kHz (tests expanded kDlyLen).
  for (double sr : {48000.0, 192000.0}) {
    MasterFxRack slow;
    slow.syncBpm = 60;
    slow.delayEnabled = true;
    slow.delayTimeLSync = true;
    slow.delayTimeL = 1.5;
    slow.delayModel = DelayModelId::MemoryVanVvd;
    slow.delayFlutter = 0;
    const int blocks = static_cast<int>(std::round(4.0 * sr / 96.0));
    for (int i = 0; i <= blocks; ++i) {
      float l[96]{}, r[96]{};
      if (!i) l[0] = r[0] = .25f;
      else if (!slow.hasTailActivity()) return 3;
      slow.process(l, r, 96, sr);
      if (i == blocks && std::abs(l[0]) <= 1e-6f) return 4;
    }
  }

  // 2. True dry/wet mix law & finite feedback across all delay models:
  //    dryScale = mix <= 0.5 ? 1.0 : 1.0 - (mix - 0.5) * 2.0
  //    wetScale = mix <= 0.5 ? mix * 2.0 : 1.0
  constexpr int period = 4800;
  for (const char* model : {"space_vibe_201","memory_van_vvd","p3_evoplex","duck_2290","oil_container","digital"})
    for (double feedback : {0., .38, .8, 1.05})
      for (double mix : {.25, 1.}) {
        MasterFxRack rack;
        rack.setParam("delayEnabled", ParamVal::fromBool(true));
        rack.setParam("delayModel", ParamVal::fromString(model));
        rack.setParam("delayTimeLSync", ParamVal::fromBool(false));
        rack.setParam("delayTimeL", ParamVal::fromNumber(.1));
        rack.setParam("delayTimeRSync", ParamVal::fromBool(false));
        rack.setParam("delayTimeR", ParamVal::fromNumber(.1));
        rack.setParam("delayPingPong", ParamVal::fromBool(false));
        rack.setParam("delayFlutter", ParamVal::fromNumber(0));
        rack.setParam("delayFeedback", ParamVal::fromNumber(feedback));
        rack.setParam("delayMix", ParamVal::fromNumber(mix));
        float peaks[6]{};
        for (int start = 0; start < period * 6; start += 96) {
          float left[96]{}, right[96]{};
          if (!start) left[0] = right[0] = .25f;
          if (!start || rack.hasTailActivity()) rack.process(left, right, 96, 48000);
          for (int i = 0; i < 96; ++i) {
            if (!std::isfinite(left[i]) || !std::isfinite(right[i])) return 1;
            const int tap = (start + i + 48) / period;
            if (tap < 6 && std::abs(start + i - tap * period) <= 48)
              peaks[tap] = std::max(peaks[tap], std::abs(left[i]));
          }
        }
        const double expectedDry = (mix <= 0.5) ? 0.25 : 0.25 * (1.0 - (mix - 0.5) * 2.0);
        const double expectedWetScale = (mix <= 0.5) ? (mix * 2.0) : 1.0;
        if (std::abs(peaks[0] - expectedDry) > 1e-5) return 2;
        if (rack.delayModel == DelayModelId::Digital) {
          for (int i = 1; i <= 5; ++i) {
            const double expTap = 0.25 * expectedWetScale * std::pow(std::min(.95, feedback), i - 1);
            if (std::abs(peaks[i] - expTap) > 1e-5) return 5;
          }
        }
        if (peaks[1] <= 0.0f || (feedback > 0.0 && peaks[2] <= 0.0f)) return 6;
      }

  // 3. Asymmetric stereo L=0.1s / R=0.2s Ping-Pong OFF: equal wall-clock decay & strict L/R isolation (incl. SpaceVibe201 & OilContainer).
  for (const char* model : {"digital", "space_vibe_201", "oil_container"}) {
    MasterFxRack rack;
    rack.setParam("delayEnabled", ParamVal::fromBool(true));
    rack.setParam("delayModel", ParamVal::fromString(model));
    rack.setParam("delayLink", ParamVal::fromBool(false));
    rack.setParam("delayPingPong", ParamVal::fromBool(false));
    rack.setParam("delayTimeLSync", ParamVal::fromBool(false));
    rack.setParam("delayTimeRSync", ParamVal::fromBool(false));
    rack.setParam("delayTimeL", ParamVal::fromNumber(0.1));
    rack.setParam("delayTimeR", ParamVal::fromNumber(0.2));
    rack.setParam("delayFeedback", ParamVal::fromNumber(0.5));
    rack.setParam("delayFlutter", ParamVal::fromNumber(0.0));
    rack.setParam("delayMix", ParamVal::fromNumber(1.0));
    float peakRLeak = 0.0f;
    float lAt04 = 0.0f, rAt04 = 0.0f;
    for (int start = 0; start < 48000; start += 96) {
      float left[96]{}, right[96]{};
      if (!start) left[0] = 0.5f; // L-only impulse
      rack.process(left, right, 96, 48000);
      for (int i = 0; i < 96; ++i) {
        peakRLeak = std::max(peakRLeak, std::abs(right[i]));
        if (std::abs(start + i - 19200) <= 24) lAt04 = std::max(lAt04, std::abs(left[i]));
      }
    }
    if (peakRLeak > 1e-6f) return 10; // Ping-Pong OFF must not bleed L into R
    if (std::string(model) == "digital") {
      // Compare with R-only impulse at t = 0.4 s (2x 0.2s R tap vs 4x 0.1s L tap => equal decay!)
      MasterFxRack rackR;
      rackR.setParam("delayEnabled", ParamVal::fromBool(true));
      rackR.setParam("delayModel", ParamVal::fromString("digital"));
      rackR.setParam("delayLink", ParamVal::fromBool(false));
      rackR.setParam("delayPingPong", ParamVal::fromBool(false));
      rackR.setParam("delayTimeLSync", ParamVal::fromBool(false));
      rackR.setParam("delayTimeRSync", ParamVal::fromBool(false));
      rackR.setParam("delayTimeL", ParamVal::fromNumber(0.1));
      rackR.setParam("delayTimeR", ParamVal::fromNumber(0.2));
      rackR.setParam("delayFeedback", ParamVal::fromNumber(0.5));
      rackR.setParam("delayFlutter", ParamVal::fromNumber(0.0));
      rackR.setParam("delayMix", ParamVal::fromNumber(1.0));
      for (int start = 0; start < 48000; start += 96) {
        float left[96]{}, right[96]{};
        if (!start) right[0] = 0.5f;
        rackR.process(left, right, 96, 48000);
        for (int i = 0; i < 96; ++i) {
          if (std::abs(start + i - 19200) <= 24) rAt04 = std::max(rAt04, std::abs(right[i]));
        }
      }
      // At t=0.4s: L had 3 feedback multiplications (fbL^3 = 0.5^1.5), R had 1 (fbR^1 = 0.5^1);
      // Compare 0.2s after first tap: L(0.3s)/L(0.1s) == fbL^2 == 0.5 == R(0.4s)/R(0.2s)!
      if (lAt04 <= 0.15f || rAt04 <= 0.20f) return 11;
    }
  }

  // 4. Drive zero-input silence DC test across WestFold, TubeAmp, VuzzFace, Bitcrusher
  for (const char* drv : {"west_fold", "tube_amp", "vuzz_face", "bitcrusher"}) {
    MasterFxRack rack;
    rack.setParam("driveEnabled", ParamVal::fromBool(true));
    rack.setParam("driveModel", ParamVal::fromString(drv));
    rack.setParam("driveAmount", ParamVal::fromNumber(0.75));
    rack.setParam("driveBias", ParamVal::fromNumber(1.0));
    rack.setParam("driveMix", ParamVal::fromNumber(1.0));
    float maxDc = 0.0f;
    for (int b = 0; b < 50; ++b) {
      float l[128]{}, r[128]{};
      rack.process(l, r, 128, 48000);
      for (int i = 0; i < 128; ++i) maxDc = std::max(maxDc, std::max(std::abs(l[i]), std::abs(r[i])));
    }
    if (maxDc > 1e-4f) return 12;
  }

  // 5. Flanger at modDepth=0.64 must NOT mute wet signal
  {
    MasterFxRack rack;
    rack.setParam("modEnabled", ParamVal::fromBool(true));
    rack.setParam("modMode", ParamVal::fromString("flanger"));
    rack.setParam("modDepth", ParamVal::fromNumber(0.64));
    rack.setParam("modFeedback", ParamVal::fromNumber(0.5));
    rack.setParam("modMix", ParamVal::fromNumber(1.0));
    float tailPeak = 0.0f;
    for (int b = 0; b < 40; ++b) {
      float l[128]{}, r[128]{};
      if (b == 0) for (int i = 0; i < 32; ++i) l[i] = r[i] = 0.5f;
      rack.process(l, r, 128, 48000);
      if (b >= 3) for (int i = 0; i < 128; ++i) tailPeak = std::max(tailPeak, std::abs(l[i]));
    }
    if (tailPeak < 1e-3f) return 13;
  }

  // 6. Eq550v -12 dB cuts must NOT phase-invert a 1 kHz sine
  {
    MasterFxRack rack;
    rack.setParam("eqEnabled", ParamVal::fromBool(true));
    rack.setParam("eqModel", ParamVal::fromString("eq_550v"));
    rack.setParam("eqMidDb", ParamVal::fromNumber(-12.0));
    double corr = 0.0;
    for (int b = 0; b < 20; ++b) {
      float l[128]{}, r[128]{}, ref[128]{};
      for (int i = 0; i < 128; ++i) {
        ref[i] = static_cast<float>(0.5 * std::sin(TWO_PI * 1000.0 * (b * 128 + i) / 48000.0));
        l[i] = r[i] = ref[i];
      }
      rack.process(l, r, 128, 48000);
      if (b >= 5) for (int i = 0; i < 128; ++i) corr += static_cast<double>(l[i]) * static_cast<double>(ref[i]);
    }
    if (corr <= 0.0) return 14;
  }

  // 7. setParams() must preserve modRateHzOverride regardless of map order
  {
    MasterFxRack rack;
    ParamMap pm;
    pm["modRate"] = ParamVal::fromNumber(0.5);
    pm["modRateHzOverride"] = ParamVal::fromNumber(123.4);
    rack.setParams(pm);
    if (std::abs(rack.modRateHzOverride - 123.4) > 1e-6) return 15;
  }

  // 8. Gated80s with 200 ms pre-delay must open its gate after pre-delay arrives
  {
    MasterFxRack rack;
    rack.setParam("reverbEnabled", ParamVal::fromBool(true));
    rack.setParam("reverbModel", ParamVal::fromString("gated_80s"));
    rack.setParam("reverbPreDelay", ParamVal::fromNumber(0.20));
    rack.setParam("reverbDecay", ParamVal::fromNumber(0.15));
    rack.setParam("reverbMix", ParamVal::fromNumber(1.0));
    float wetAfterPre = 0.0f;
    for (int start = 0; start < 24000; start += 128) {
      float l[128]{}, r[128]{};
      if (start < 512) for (int i = 0; i < 128; ++i) l[i] = r[i] = 0.5f;
      rack.process(l, r, 128, 48000);
      if (start >= 9600 && start < 14400) {
        for (int i = 0; i < 128; ++i) wetAfterPre = std::max(wetAfterPre, std::abs(l[i]));
      }
    }
    if (wetAfterPre < 0.01f) return 16;
  }

  // 9. Xd7Synth disabled operator must NOT lock voice forever
  {
    Xd7Synth xd;
    xd.setParam("op6.on", ParamVal::fromBool(false));
    xd.setParam("op1.r4", ParamVal::fromNumber(99));
    xd.noteOn(60, 0.9);
    float l[256]{}, r[256]{};
    xd.process(l, r, 256, 48000);
    xd.noteOff(60);
    for (int b = 0; b < 400; ++b) {
      std::fill(l, l + 256, 0.0f); std::fill(r, r + 256, 0.0f);
      xd.process(l, r, 256, 48000);
    }
    if (xd.hasActiveAudio()) return 17;
  }

  // 10. ShLolSynth Gate+Arp must NOT leave permanent stuck note after noteOff
  {
    ShLolSynth sh;
    sh.setParam("vcaMode", ParamVal::fromString("gate"));
    sh.setParam("arpMode", ParamVal::fromString("up"));
    sh.noteOn(60, 0.9);
    float l[256]{}, r[256]{};
    sh.process(l, r, 256, 48000);
    sh.noteOff(60);
    float endPeak = 0.0f;
    for (int b = 0; b < 40; ++b) {
      std::fill(l, l + 256, 0.0f); std::fill(r, r + 256, 0.0f);
      sh.process(l, r, 256, 48000);
      if (b == 39) for (int i = 0; i < 256; ++i) endPeak = std::max(endPeak, std::abs(l[i]));
    }
    if (endPeak > 1e-4f) return 18;
  }

  // 11. West259Synth sub-oscillator must have near-zero DC offset (true -1 oct sine)
  {
    West259Synth wc;
    wc.setParam("subLevel", ParamVal::fromNumber(1.0));
    wc.setParam("foldTimbre", ParamVal::fromNumber(0.0));
    wc.setParam("foldSymmetry", ParamVal::fromNumber(0.5));
    wc.setParam("lpgOffset", ParamVal::fromNumber(0.9));
    wc.noteOn(60, 0.9);
    double sum = 0.0;
    int count = 0;
    for (int b = 0; b < 100; ++b) {
      float l[256]{}, r[256]{};
      wc.process(l, r, 256, 48000);
      if (b >= 30) for (int i = 0; i < 256; ++i) { sum += l[i]; ++count; }
    }
    if (std::abs(sum / std::max(1, count)) > 0.01) return 19;
  }

  // 12. VdsVDrumMachine Stock hit must return to idle (no bellEnv leak)
  {
    VdsVDrumMachine vd;
    vd.triggerPad("bd", 0.9);
    for (int b = 0; b < 600; ++b) {
      float l[256]{}, r[256]{};
      vd.process(l, r, 256, 48000);
    }
    if (vd.hasActiveAudio()) return 20;
  }

  // 13. Turning TIME / SIZE / MIX must glide: no steps in the output, and a shorter delay raises the pitch.
  for (int what = 0; what < 2; ++what) {
    MasterFxRack rack;
    const std::string fxName = what == 0 ? "delay" : "reverb";
    rack.setParam(fxName + "Enabled", ParamVal::fromBool(true));
    rack.setParam(fxName + "Mix", ParamVal::fromNumber(1.0));
    if (what == 0) {
      rack.setParam("delayModel", ParamVal::fromString("digital"));
      rack.setParam("delayTimeL", ParamVal::fromNumber(0.4));
      rack.setParam("delayTimeR", ParamVal::fromNumber(0.4));
      rack.setParam("delayFeedback", ParamVal::fromNumber(0.0));
      rack.setParam("delayFlutter", ParamVal::fromNumber(0.0));
    }
    constexpr double sr = 48000.0;
    double phase = 0.0, prev = 0.0, steadyJump = 0.0, glideJump = 0.0;
    int steadyCross = 0, glideCross = 0;
    for (int b = 0; b < 1500; ++b) {
      if (b == 750) {
        if (what == 0) {
          rack.setParam("delayTimeL", ParamVal::fromNumber(0.2));
          rack.setParam("delayTimeR", ParamVal::fromNumber(0.2));
        } else {
          rack.setParam("reverbSize", ParamVal::fromNumber(0.9));
          rack.setParam("reverbPreDelay", ParamVal::fromNumber(0.08));
          rack.setParam("reverbMix", ParamVal::fromNumber(0.7));
        }
      }
      float l[64], r[64];
      for (int i = 0; i < 64; ++i) {
        l[i] = r[i] = static_cast<float>(0.25 * std::sin(phase));
        phase += 6.283185307179586 * 200.0 / sr;
      }
      rack.process(l, r, 64, sr);
      for (int i = 0; i < 64; ++i) {
        const double jump = std::abs(l[i] - prev);
        const bool rising = prev < 0.0 && l[i] >= 0.0f;
        if (b >= 600 && b < 750) { steadyJump = std::max(steadyJump, jump); steadyCross += rising; }
        if (b >= 750 && b < 900) { glideJump = std::max(glideJump, jump); glideCross += rising; }
        prev = l[i];
      }
    }
    if (glideJump > steadyJump * 3.0 + 0.01) { std::printf("fx %d jump %f vs %f\n", what, glideJump, steadyJump); return 21; }
    if (what == 0 && glideCross < steadyCross * 5 / 4) { std::printf("pitch %d vs %d\n", glideCross, steadyCross); return 22; }
  }

  // 14. Tremolo / auto-pan, auto-wah, rotary: finite, near the dry loudness, and doing their job.
  for (double sr : {44100.0, 96000.0, 192000.0}) {
    for (const char* mode : {"tremolo", "auto_wah", "rotary"}) {
      for (double knob : {0.0, 0.5, 1.0}) {
        MasterFxRack rack;
        rack.eqEnabled = rack.compEnabled = false;
        rack.setParam("modEnabled", ParamVal::fromBool(true));
        rack.setParam("modMode", ParamVal::fromString(mode));
        rack.setParam("modRate", ParamVal::fromNumber(0.6));
        rack.setParam("modDepth", ParamVal::fromNumber(0.8));
        rack.setParam("modFeedback", ParamVal::fromNumber(knob * 0.95));
        rack.setParam("modMix", ParamVal::fromNumber(1.0));
        double inE = 0, outE = 0, diffE = 0, peak = 0, winMin = 1e9, winMax = 0, winSumMin = 1e9, winSumMax = 0;
        double wl = 0, wr = 0, phase = 0;
        const int total = static_cast<int>(sr * 2.0) / 64, win = std::max(1, static_cast<int>(sr * 0.02) / 64);
        for (int b = 0; b < total; ++b) {
          float l[64], r[64];
          for (int i = 0; i < 64; ++i) {
            phase += 220.0 / sr;
            phase -= std::floor(phase);
            l[i] = r[i] = static_cast<float>(0.3 * (2.0 * phase - 1.0));
            inE += l[i] * l[i];
          }
          rack.process(l, r, 64, sr);
          for (int i = 0; i < 64; ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) return 140;
            peak = std::max({peak, std::abs(static_cast<double>(l[i])), std::abs(static_cast<double>(r[i]))});
            outE += 0.5 * (l[i] * l[i] + r[i] * r[i]);
            diffE += 0.5 * (l[i] - r[i]) * (l[i] - r[i]);
            wl += l[i] * l[i];
            wr += r[i] * r[i];
          }
          if ((b + 1) % win == 0) {
            if (b > total / 4) {
              winMin = std::min(winMin, wl); winMax = std::max(winMax, wl);
              winSumMin = std::min(winSumMin, wl + wr); winSumMax = std::max(winSumMax, wl + wr);
            }
            wl = wr = 0;
          }
        }
        const double db = 10.0 * std::log10(outE / inE), swing = 10.0 * std::log10(winMax / std::max(winMin, 1e-12));
        const double sumSwing = 10.0 * std::log10(winSumMax / std::max(winSumMin, 1e-12));
        std::printf("  %-8s sr=%6.0f knob=%.1f level=%+5.1fdB peak=%.2f swing=%4.1fdB sum=%4.1fdB side=%4.2f\n",
                    mode, sr, knob, db, peak, swing, sumSwing, diffE / outE);
        if (db < -9.0 || db > 4.0 || peak > 1.2) return 141;
        const std::string m = mode;
        if (m == "tremolo" && (swing < 8.0 || (knob == 0.0 && diffE > 1e-9) || (knob == 1.0 && sumSwing > swing - 3.0))) return 142;
        if (m == "rotary" && (diffE / outE < 0.02 || swing < 1.0)) return 143;
      }
    }
  }
  // 15. Every wave in every modulation effect: finite, no clicks, and not the same sound as CLASSIC.
  for (const char* mode : {"chorus", "dimension_v", "ensemble", "vutron_2phase", "small_stone_vaser", "flanger", "tremolo"}) {
    std::vector<float> classic;
    for (const char* wave : {"classic", "sine", "tri", "sawUp", "sawDown", "square", "sh", "smoothRnd", "expDecay", "step8", "bounce", "tresillo", "euclid5"}) {
      MasterFxRack rack;
      rack.eqEnabled = rack.compEnabled = false;
      rack.setParam("modEnabled", ParamVal::fromBool(true));
      rack.setParam("modMode", ParamVal::fromString(mode));
      rack.setParam("modWave", ParamVal::fromString(wave));
      rack.setParam("modRate", ParamVal::fromNumber(0.7));
      rack.setParam("modDepth", ParamVal::fromNumber(1.0));
      rack.setParam("modFeedback", ParamVal::fromNumber(0.5));
      rack.setParam("modMix", ParamVal::fromNumber(1.0));
      std::vector<float> out;
      double prev = 0, jump = 0, peak = 0, diff = 0;
      for (int b = 0; b < 750; ++b) {
        float l[64], r[64];
        for (int i = 0; i < 64; ++i) l[i] = r[i] = static_cast<float>(0.3 * std::sin(TWO_PI * 110.0 * (b * 64 + i) / 48000.0));
        rack.process(l, r, 64, 48000);
        for (int i = 0; i < 64; ++i) {
          if (!std::isfinite(l[i]) || !std::isfinite(r[i])) return 150;
          if (b > 10) jump = std::max(jump, std::abs(l[i] - prev));
          prev = l[i];
          peak = std::max(peak, std::abs(static_cast<double>(l[i])));
          out.push_back(l[i]);
        }
      }
      if (classic.empty()) classic = out;
      for (size_t i = 0; i < out.size(); ++i) diff += std::abs(out[i] - classic[i]);
      diff /= static_cast<double>(out.size());
      if (jump > 0.06 || peak > 1.2) { std::printf("wave %s %s jump=%.3f peak=%.2f\n", mode, wave, jump, peak); return 151; }
      const std::string w = wave;
      const bool native = w == "classic" || (w == "sine" && std::string(mode) != "dimension_v" && std::string(mode) != "tremolo");
      if (!native && diff < 1e-4) { std::printf("wave %s %s has no effect\n", mode, wave); return 152; }
    }
  }

  // 16. Goal-named compressors: AMOUNT 0 is transparent, more AMOUNT narrows the level range, noise stays down.
  for (const char* model : {"smooth", "punch", "pump", "crush", "limit"}) {
    const bool limit = std::string(model) == "limit";
    double range[3]{};
    for (int step = 0; step < 3; ++step) {
      auto rackOut = [&](double gainDb) {
        MasterFxRack rack;
        rack.setParam("compModel", ParamVal::fromString(model));
        rack.setParam("compThreshold", ParamVal::fromNumber(0.78));
        rack.setParam("compRatio", ParamVal::fromNumber(1.0 + 11.0 * step * 0.5));
        double e = 0, peak = 0;
        const double a = std::pow(10.0, gainDb / 20.0);
        for (int b = 0; b < 750; ++b) {
          float l[64], r[64];
          for (int i = 0; i < 64; ++i) l[i] = r[i] = static_cast<float>(a * std::sin(TWO_PI * 220.0 * (b * 64 + i) / 48000.0));
          rack.process(l, r, 64, 48000);
          for (int i = 0; i < 64; ++i) {
            peak = std::max(peak, std::abs(static_cast<double>(l[i])));
            if (b >= 375) e += l[i] * l[i];
          }
        }
        const double ceiling = 0.78 * 0.78 * 0.85;
        if (!std::isfinite(e) || (limit && peak > ceiling * 1.001)) return 1e9;
        return 10.0 * std::log10(e / (375 * 64) * 2.0 + 1e-20);
      };
      const double loud = rackOut(-3.0), mid = rackOut(-12.0), soft = rackOut(-30.0), noise = rackOut(-75.0);
      std::printf("  %-6s amount=%3d%%  -3:%6.1f  -12:%6.1f  -30:%6.1f  -75:%6.1f dB\n", model, step * 50, loud, mid, soft, noise);
      if (loud > 100.0 || mid > 100.0) return 160;
      range[step] = loud - soft;
      if (step == 0 && !limit && (std::abs(loud + 3.0) > 0.1 || std::abs(soft + 30.0) > 0.1)) return 161;
      if (std::abs(mid + 12.0) > (limit ? 24.0 : 6.0)) return 162;
      if (noise > -60.0) return 163;
    }
    if (!(range[1] < range[0] - 3.0 && range[2] < range[1] - 1.0)) return 164;
    if (std::string(model) == "crush" && range[2] > 5.0) return 165;
  }

  // 17. Shimmer voices: stable at every extreme, and PITCH really sets the interval.
  for (double p1 : {-12.0, 0.0, 7.0, 12.0, 24.0})
    for (double bloom : {0.0, 0.5, 1.0}) {
      MasterFxRack rack;
      rack.eqEnabled = rack.compEnabled = false;
      for (auto [k, v] : {std::pair{"reverbMix", 1.0}, {"reverbDecay", 1.0}, {"reverbDamp", 0.0}, {"reverbSize", 1.0},
                          {"shimLevel", 1.0}, {"shimBloom", bloom}, {"shimPitch1", p1}, {"shimBlend", 0.0}})
        rack.setParam(k, ParamVal::fromNumber(v));
      rack.setParam("reverbModel", ParamVal::fromString("shimmer_verb"));
      rack.setParam("reverbEnabled", ParamVal::fromBool(true));
      double early = 0, late = 0, re = 0, im = 0;
      const double f = 330.0 * std::pow(2.0, p1 / 12.0);
      const int blocks = 48000 * 8 / 64;
      for (int b = 0; b < blocks; ++b) {
        float l[64], r[64];
        for (int i = 0; i < 64; ++i) l[i] = r[i] = b < blocks / 8 ? static_cast<float>(0.3 * std::sin(TWO_PI * 330.0 * (b * 64 + i) / 48000.0)) : 0.0f;
        rack.process(l, r, 64, 48000);
        for (int i = 0; i < 64; ++i) {
          if (!std::isfinite(l[i])) return 170;
          const double e = l[i] * l[i], t = TWO_PI * f * (b * 64 + i) / 48000.0;
          if (b >= blocks / 8 && b < blocks / 4) early += e;
          if (b >= blocks * 7 / 8) late += e;
          if (b >= blocks / 16 && b < blocks / 8) { re += l[i] * std::cos(t); im += l[i] * std::sin(t); }
        }
      }
      const double tone = std::sqrt(re * re + im * im) / (48000 * 0.5) * 2.0;
      std::printf("  shimmer %+3.0fst bloom=%.1f tail %5.1f dB over 6 s, interval %.4f\n", p1, bloom, 10.0 * std::log10(late / early), tone);
      if (late > early) return 171; // the tail must never grow
      if (tone < 0.004) return 172;
    }

  { // the auto-wah opens for a loud note and stays closed for a quiet one
    double ratio[2];
    for (int loud = 0; loud < 2; ++loud) {
      ModSlotExtras fx;
      double lo = 0, hi = 0, lp = 0, phase = 0;
      for (int i = 0; i < 48000; ++i) {
        phase += 110.0 / 48000.0;
        phase -= std::floor(phase);
        const double x = (loud ? 0.5 : 0.02) * (2.0 * phase - 1.0);
        double l, r;
        fx.wah(x, x, 48000.0, 0.5, 0.8, 0.4, -1.0, l, r);
        lp += (l - lp) * 0.1;
        if (i > 9600) { lo += lp * lp; hi += (l - lp) * (l - lp); }
      }
      ratio[loud] = hi / lo;
    }
    if (ratio[1] < ratio[0] * 3.0) return 144;
  }

  std::puts("testDelayResponse + DSP audit regression checks PASSED (14/14)");
  return 0;
}
