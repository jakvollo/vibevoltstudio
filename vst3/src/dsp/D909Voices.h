#pragma once
// 9009 kick, snare, toms, rim and clap built after the circuit: triangle oscillators with
// voltage-controlled pitch, diode shapers, RC envelopes, bridged-T networks and shared noise.
// Component values live in D909Values.h.
#include "D909Values.h"

namespace VibeVolt::Dsp::Voices909 {

struct Kick {
  Triangle osc;
  Shaper shaper;
  Sweep sweep;
  Decay amp, noiseEnv, pulse;
  OnePole coupling, noiseLp, pulseHp;
  double gain = 0.0, volume = 1.0, base = 0.0, span = 0.0, attack = 0.0;
  void set(double levelKnob, double tune, double attackKnob, double decay, double pitch, double time, double sr) noexcept {
    const auto& c = kKick;
    base = c.baseHz * pitch / sr;
    span = c.sweepHz * pitch / sr;
    attack = attackKnob;
    volume = levelKnob;
    sweep.set(c.chargeMs, c.pulseMs, knob(c.sweepMs, tune), sr);
    amp.set(knob(c.decayMs, decay) * time, c.holdMs * time, sr);
    noiseEnv.set(c.noiseMs, 0.0, sr);
    pulse.set(0.25, 1.0, sr);
    shaper.set(c.shape, c.bias);
    coupling.set(c.highpassHz, sr);
    noiseLp.set(c.noiseLpHz, sr);
    pulseHp.set(300.0, sr);
  }
  void hit(double velocity) noexcept {
    osc.phase = 0.0;
    gain = velocity;
    sweep.hit();
    amp.hit();
    noiseEnv.hit();
    pulse.hit();
  }
  void stop() noexcept { gain = 0.0; }
  bool on() const noexcept { return gain * amp.v > kSilent; }
  double next(double noise) noexcept {
    const auto& c = kKick;
    const double body = shaper(osc.next(base + span * sweep.next())) * amp.next();
    const double click = noiseLp.low(noise) * noiseEnv.next() * c.noiseLevel +
                         pulseHp.high(pulse.next()) * c.pulseLevel;
    return railed(coupling.high(body + click * attack) * gain * volume, c.rail) * c.level;
  }
};

struct Snare {
  Triangle osc1, osc2;
  Shaper shaper;
  Sweep sweep;
  Decay env1, env2, noiseEnv, airEnv, click;
  OnePole coupling, bodyHp;
  TwoPole noiseLp, airHp;
  double gain = 0.0, volume = 1.0, base = 0.0, span = 0.0, snap = 0.0;
  void set(double levelKnob, double tune, double tone, double snappy, double pitch, double time, double sr) noexcept {
    const auto& c = kSnare;
    const double hz = knob(c.tuneHz, tune);
    base = hz * pitch / sr;
    span = (c.sweepOffsetHz + hz * c.sweepShare) * pitch / sr;
    snap = knob(c.snappy, snappy) * c.noiseLevel;
    volume = levelKnob;
    sweep.set(0.47, 2.0, knob(c.sweepMs, tune), sr);
    env1.set(c.tone1Ms * time, 1.0, sr);
    env2.set(c.tone2Ms * time, 1.0, sr);
    noiseEnv.set(knob(c.noiseMs, tone) * time, c.noiseHoldMs * time, sr);
    airEnv.set(c.airMs, 1.0, sr);
    click.set(c.clickMs, 0.1, sr);
    shaper.set(c.shape, c.bias);
    coupling.set(c.highpassHz, sr);
    bodyHp.set(c.bodyHpHz, sr);
    noiseLp.set(c.noiseLpHz, c.noiseLpQ, sr);
    airHp.set(c.airHpHz, c.airHpQ, sr);
  }
  void hit(double velocity) noexcept {
    osc1.phase = osc2.phase = 0.0;
    gain = velocity;
    sweep.hit();
    env1.hit();
    env2.hit();
    noiseEnv.hit();
    airEnv.hit();
    click.hit();
  }
  void stop() noexcept { gain = 0.0; }
  bool on() const noexcept { return gain * std::max({env1.v, env2.v, noiseEnv.v}) > kSilent; }
  double next(double noise) noexcept {
    const auto& c = kSnare;
    const double step = base + span * sweep.next();
    const double body = shaper(osc1.next(step)) * env1.next() +
                        shaper(osc2.next(step * c.ratio)) * env2.next() * c.tone2Level;
    noiseLp.push(noise);
    airHp.push(noiseLp.lp);
    const double rattle = bodyHp.high(noiseLp.lp) * noiseEnv.next() + airHp.hp * airEnv.next() * c.airLevel;
    const double sum = coupling.high(body + click.next() * c.clickLevel) + rattle * snap;
    return railed(sum * gain * volume, c.rail) * c.level;
  }
};

struct Tom {
  Triangle main, low, high;
  Shaper shaper;
  Decay mainEnv, lowEnv, highEnv, click;
  OnePole coupling, noiseLp;
  double fast = 0.0, slow = 0.0, fastMul = 0.0, slowMul = 0.0;
  double gain = 0.0, volume = 1.0, base = 0.0, span = 0.0;
  const TomValues* c = &kToms[0];
  void set(const TomValues& values, double levelKnob, double tune, double decay, double pitch, double time, double sr) noexcept {
    c = &values;
    volume = levelKnob;
    base = knob(c->tuneHz, tune) * pitch / sr;
    span = c->sweepHz * pitch / sr;
    fastMul = fall(kTomFastMs, sr);
    slowMul = fall(kTomSlowMs, sr);
    mainEnv.set(knob(c->mainMs, decay) * time, c->mainHoldMs * time, sr);
    lowEnv.set(knob(c->lowMs, decay) * time, c->lowHoldMs * time, sr);
    highEnv.set(c->highMs * time, 0.0, sr);
    click.set(c->clickMs, 0.1, sr);
    shaper.set(c->shape, c->bias);
    coupling.set(c->highpassHz, sr);
    noiseLp.set(c->noiseLpHz, sr);
  }
  void hit(double velocity) noexcept {
    main.phase = low.phase = high.phase = 0.0;
    fast = slow = 1.0;
    gain = velocity;
    mainEnv.hit();
    lowEnv.hit();
    highEnv.hit();
    click.hit();
  }
  void stop() noexcept { gain = 0.0; }
  bool on() const noexcept { return gain * std::max(mainEnv.v, lowEnv.v) > kSilent; }
  double next(double tomNoise) noexcept {
    const double step = base + span * (kTomFastShare * fast + slow);
    fast *= fastMul;
    slow *= slowMul;
    const double top = highEnv.next();
    const double body = shaper(main.next(step)) * mainEnv.next() +
                        shaper(low.next(step * c->lowRatio)) * lowEnv.next() * c->lowLevel +
                        shaper(high.next(step * c->highRatio)) * top * c->highLevel;
    const double sum = coupling.high(body + click.next() * c->clickLevel) +
                       noiseLp.low(tomNoise) * top * c->noiseLevel;
    return railed(sum * gain * volume, c->rail) * c->level;
  }
};

struct Rim {
  std::array<TwoPole, 3> net;
  TwoPole output;
  Decay env;
  int pos = 0, pulseLen = 1;
  double gain = 0.0, volume = 1.0;
  void set(double levelKnob, double pitch, double time, double sr) noexcept {
    const auto& c = kRim;
    volume = levelKnob;
    for (size_t i = 0; i < 3; ++i) net[i].set(c.hz[i] * pitch, c.q[i], sr);
    output.set(c.highpassHz, c.highpassQ, sr);
    env.set(c.decayMs * time, c.gateMs * time, sr);
    pulseLen = std::max(1, static_cast<int>(c.pulseMs * 0.001 * sr));
  }
  void hit(double velocity) noexcept {
    gain = velocity;
    pos = 0;
    env.hit();
  }
  void stop() noexcept {
    gain = 0.0;
    for (auto& n : net) n.clear();
    output.clear();
  }
  bool on() const noexcept { return gain * env.v > kSilent; }
  double next() noexcept {
    const auto& c = kRim;
    const double x = pos < pulseLen ? 1.0 : 0.0;
    if (pos < pulseLen) ++pos;
    double sum = 0.0;
    for (size_t i = 0; i < 3; ++i) {
      net[i].push(x);
      sum += net[i].bp * c.mix[i];
    }
    output.push(std::tanh(sum * c.drive) * env.next());  // antiparallel diodes, then the VCA
    return railed(output.hp * gain * volume, c.rail) * c.level;
  }
};

}  // namespace VibeVolt::Dsp::Voices909
