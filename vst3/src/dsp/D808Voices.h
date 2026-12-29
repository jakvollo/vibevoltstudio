#pragma once
// 8008 voices built after the circuit: bridged-T networks struck by the trigger pulse, swing-type
// VCAs on the metal oscillators and shared noise. Component values live in D808Values.h.
#include "D808Values.h"

namespace VibeVolt::Dsp::Voices808 {

// Trigger pulse after its divider and coupling capacitor: an edge on top of a plateau.
struct Trigger {
  int pos = 1 << 28, len = 1;
  double e = 0.0, mul = 0.0, up = 0.0, down = 0.0, flat = 0.0, amount = 0.0;
  void set(double ms, double plateau, double edge, double edgeMs, double edgeFall, double sr) noexcept {
    len = std::max(1, static_cast<int>(ms * 0.001 * sr + 0.5));
    mul = fall(edgeMs, sr);
    up = edge * edgeMs * 0.001 * sr * (1.0 - mul);  // mean over a sample, the edge can be shorter
    down = up * edgeFall;
    flat = plateau;
  }
  void hit(double velocity) noexcept {
    amount = velocity;
    pos = 0;
  }
  void clear() noexcept {
    pos = 1 << 28;
    e = 0.0;
  }
  double next() noexcept {
    if (pos > len) return e *= mul;
    e *= mul;
    if (pos == 0) e += amount * up;
    if (pos == len) e -= amount * down;
    const double out = (pos < len ? amount * flat : 0.0) + e;
    ++pos;
    return out;
  }
};

// Bridged-T network around an op-amp: pitch and ringing time can move while it sounds.
struct Ringer {
  TwoPole f;
  double step = 0.0, last = 0.0, strike = 0.0, limit = 1.0;
  void set(double ringMs, double sr) noexcept {
    step = kTau * 0.5 / sr;
    strike = ringMs * 0.001 * kTau;
  }
  double next(double x, double hz, double ms) noexcept {
    if (hz != last) {
      if (last > 0.0) f.s1 *= last / hz;  // the capacitor voltages do not jump
      last = hz;
      const double w = hz * step;
      f.g = w * (1.0 + w * w * (1.0 / 3.0 + w * w * (2.0 / 15.0)));
    }
    f.k = 2000.0 / (kTau * hz * ms);
    f.d = 1.0 / (1.0 + f.g * (f.g + f.k));
    f.push(x);
    const double top = limit / (strike * hz);  // the op-amp stops at its supply
    f.s1 = std::clamp(f.s1, -top, top);
    return f.bp * strike * hz;
  }
  bool ringing() const noexcept { return (std::fabs(f.s1) + std::fabs(f.s2)) * strike * last > kSilent * 0.2; }
};

// Output amplifier: LEVEL sits in the feedback next to a small capacitor.
struct LevelAmp {
  OnePole lp;
  double gain = 1.0;
  void set(double levelKnob, double pf, double sr) noexcept {
    gain = levelKnob;
    const double ohms = 1.0 / (1.0 / (1.0e5 * std::max(levelKnob, 0.02)) + 1.0 / 4.7e5);
    lp.set(1.0e12 / (kTau * ohms * pf), sr);
  }
  double operator()(double x) noexcept { return lp.low(x) * gain; }
};

struct Kick {
  Ringer net;
  Trigger trigger;
  OnePole tone, coupling;
  double t = 1.0e9, dt = 0.0, sigh = 0.0, sighMul = 0.0, volume = 1.0, pitch = 1.0, ms = 100.0;
  void set(double levelKnob, double toneKnob, double decay, double longer, double pitchScale, double time, double bright, double sr) noexcept {
    const auto& c = kKick;
    dt = 1000.0 / sr;
    volume = levelKnob;
    pitch = pitchScale;
    ms = knob(c.decayMs, decay) * longer * time;
    sighMul = fall(ms / c.sighPower, sr);
    net.set(c.ringMs, sr);
    trigger.set(c.pulseMs, c.plateau, c.edge, c.edgeMs, c.edgeFall, sr);
    tone.set(knob(c.toneHz, toneKnob) * bright, sr);
    coupling.set(c.highpassHz, sr);
  }
  void hit(double velocity) noexcept {
    trigger.hit(velocity);
    sigh = std::pow(velocity, kKick.sighPower);
    t = 0.0;
  }
  void stop() noexcept {
    net.f.clear();
    trigger.clear();
    t = 1.0e9;
  }
  bool on() const noexcept { return t < 20.0 || net.ringing(); }
  double next() noexcept {
    const auto& c = kKick;
    const double lift = t < c.attackMs ? 1.0 : std::exp(-(t - c.attackMs) / c.settleMs);
    const double hz = (c.bodyHz + (c.attackHz - c.bodyHz) * lift + c.sighHz * sigh) * pitch;
    sigh *= sighMul;
    t += dt;
    const double x = trigger.next();
    const double sum = x + net.next(x, hz, ms);
    return railed(coupling.high(tone.low(sum)) * volume, c.rail) * c.level;
  }
};

struct Snare {
  Ringer low, high;
  Trigger lowHit, highHit;
  Decay env;
  TwoPole noiseHp;
  OnePole noiseLp, coupling;
  LevelAmp amp;
  double gain = 0.0, pitch = 1.0, time = 1.0, blend = 0.5, snap = 0.0;
  void set(double levelKnob, double tone, double snappy, double pitchScale, double timeScale, double sr) noexcept {
    const auto& c = kSnare;
    amp.set(levelKnob, c.ampPf, sr);
    pitch = pitchScale;
    time = timeScale;
    blend = knob(c.tone, tone);
    snap = knob(c.snappy, snappy) * c.noiseLevel;
    low.set(c.lowRingMs, sr);
    high.set(c.highRingMs, sr);
    lowHit.set(c.pulseMs, c.lowPlateau, c.lowEdge, c.lowEdgeMs, 1.0, sr);
    highHit.set(c.pulseMs, c.highPlateau, 0.0, 1.0, 0.0, sr);
    env.set(c.noiseMs * time, c.noiseHoldMs, sr);
    noiseHp.set(c.noiseHz, c.noiseQ, sr);
    noiseLp.set(c.noiseLpHz, sr);
    coupling.set(c.couplingHz, sr);
  }
  void hit(double velocity) noexcept {
    gain = velocity;
    lowHit.hit(velocity);
    highHit.hit(velocity);
    env.hit();
  }
  void stop() noexcept {
    low.f.clear();
    high.f.clear();
    lowHit.clear();
    highHit.clear();
    env.v = 0.0;
  }
  bool on() const noexcept { return env.v * gain > kSilent || low.ringing() || high.ringing(); }
  double next(double noise) noexcept {
    const auto& c = kSnare;
    const double x = lowHit.next();
    const double y = highHit.next();
    const double a = x + low.next(x, c.lowHz * pitch, c.lowMs * time);
    const double b = y + high.next(y, c.highHz * pitch, c.highMs * time);
    noiseHp.push(noiseLp.low(noise) * env.next() * gain * snap);
    const double sum = a * (1.0 - blend) + b * blend + coupling.high(noiseHp.hp) * 3.7;  // 27k against 100k
    return railed(amp(sum), c.rail) * c.level;
  }
};

struct Tom {
  Ringer net;
  Trigger trigger;
  Decay noiseEnv;
  OnePole noiseLp;
  LevelAmp output;
  const TomValues* c = &kToms[0];
  double gain = 0.0, hz = 100.0, ms = 50.0, amp = 0.0, ampMul = 0.0, bend = 0.0;
  bool conga = false;
  void set(const TomValues& values, double levelKnob, double tuning, bool congaSwitch, double pitch, double time, double sr) noexcept {
    c = &values;
    output.set(levelKnob, c->ampPf, sr);
    conga = congaSwitch;
    const auto& range = conga ? c->congaHz : c->tomHz;
    const double k = std::clamp(tuning, 0.0, 1.0);
    const double r = 1.0 / std::sqrt(1.0 + 0.5 * (1.0 - k)), r0 = 1.0 / std::sqrt(1.5);
    hz = (range[0] + (range[1] - range[0]) * (r - r0) / (1.0 - r0)) * pitch;
    ms = (conga ? c->congaMs : c->tomMs) * time;
    bend = c->bend;
    ampMul = fall(ms * 0.5, sr);
    net.set(conga ? c->congaRingMs : c->tomRingMs, sr);
    net.limit = c->swell;
    trigger.set(1.0, 0.0, conga ? c->congaEdge : c->tomEdge, c->edgeMs, 0.0, sr);
    noiseEnv.set(c->noiseMs * time, 0.0, sr);
    noiseLp.set(c->noiseHz, sr);
  }
  void hit(double velocity) noexcept {
    gain = velocity;
    amp = velocity * velocity;
    trigger.hit(velocity);
    noiseEnv.hit();
  }
  void stop() noexcept {
    net.f.clear();
    trigger.clear();
    noiseEnv.v = 0.0;
    amp = 0.0;
  }
  bool on() const noexcept { return amp > 1.0e-6 || net.ringing() || noiseEnv.v * gain > kSilent; }
  double next(double pink) noexcept {
    const double x = trigger.next();
    double sum = x + net.next(x, hz * (1.0 + bend * amp), ms);
    amp *= ampMul;
    const double rumble = noiseLp.low(pink) * noiseEnv.next() * gain * c->noiseLevel;
    sum = railed(sum, c->rail);
    if (!conga) sum += rumble;
    return output(sum) * c->level;
  }
};

struct Rim {
  Ringer low, high;
  Trigger lowHit, highHit;
  Decay gate;
  Shaper shaper;
  TwoPole output;
  OnePole coupling;
  double volume = 1.0, pitch = 1.0, time = 1.0;
  bool claves = false;
  void set(double levelKnob, bool clavesSwitch, double pitchScale, double timeScale, double sr) noexcept {
    const auto& c = kRim;
    volume = levelKnob;
    claves = clavesSwitch;
    pitch = pitchScale;
    time = timeScale;
    low.set(c.lowRingMs, sr);
    high.set(c.highRingMs, sr);
    lowHit.set(1.0, 0.0, c.lowEdge, c.lowEdgeMs, 0.0, sr);
    highHit.set(1.0, 0.0, c.highEdge, c.highEdgeMs, 0.0, sr);
    coupling.set(c.couplingHz, sr);
    gate.set(c.gateMs * time, c.gateHoldMs, sr);
    shaper.set(c.drive, c.bias);
    output.set(c.highpassHz, c.highpassQ, sr);
  }
  void hit(double velocity) noexcept {
    lowHit.hit(velocity);
    highHit.hit(velocity);
    gate.hit();
  }
  void stop() noexcept {
    low.f.clear();
    high.f.clear();
    output.clear();
    lowHit.clear();
    highHit.clear();
    gate.v = 0.0;
  }
  bool on() const noexcept { return gate.v > kSilent || high.ringing(); }
  double next() noexcept {
    const auto& c = kRim;
    const double y = highHit.next();
    if (claves) return coupling.high(high.next(y, c.clavesHz * pitch, c.clavesMs * time)) * volume * c.clavesLevel;
    const double x = lowHit.next();
    const double sum = (x + low.next(x, c.lowHz * pitch, c.lowMs * time)) * c.lowLevel + y +
                       high.next(y, c.highHz * pitch, c.highMs * time);
    output.push((shaper(sum) + c.bias) * gate.next());
    return coupling.high(output.hp) * volume * c.level;
  }
};

struct Cowbell {
  Decay fast, slow;
  TwoPole band;
  double gain = 0.0, volume = 1.0;
  void set(double levelKnob, double pitch, double time, double sr) noexcept {
    const auto& c = kCowbell;
    volume = levelKnob;
    fast.set(c.fastMs * time, 0.0, sr);
    slow.set(c.slowMs * time, c.slowBend, sr);
    band.set(c.bandHz * pitch, c.bandQ, sr);
  }
  void hit(double velocity) noexcept {
    gain = velocity;
    fast.hit();
    slow.hit();
  }
  void stop() noexcept { fast.v = slow.v = 0.0; }
  bool on() const noexcept { return gain * std::max(fast.v, slow.v) > kSilent; }
  double next(double first, double second) noexcept {
    const auto& c = kCowbell;
    const double env = fast.next() * (1.0 - c.slowLevel) + slow.next() * c.slowLevel;
    const double x = (first * c.firstLevel + second) * env;
    band.push(x);
    return (band.bp * band.k + x * c.leak) * gain * volume * c.level;
  }
};

// Swing-type VCA: the transistor chops the envelope voltage at the rate of the metal signal.
struct SwingVca {
  Shaper shaper;
  double fast = 0.0, fastMul = 0.0, slow = 0.0, slowMul = 0.0, share = 0.0;
  double floor = 0.0, squash = 1.0, up = 1.0, down = 1.0, out = 0.0;
  void set(double drive, double bias, double attackMs, double floorLevel, double squashAmount, double sr) noexcept {
    shaper.set(drive, bias);
    up = 1.0 - fall(attackMs, sr);
    down = 1.0 - fall(0.4, sr);
    floor = floorLevel;
    squash = squashAmount;
  }
  void decay(double fastMs, double slowMs, double slowShare, double sr) noexcept {
    fastMul = fall(fastMs, sr);
    slowMul = fall(slowMs, sr);
    share = slowShare;
  }
  void hit() noexcept { fast = slow = 1.0; }
  void stop() noexcept { fast = slow = out = 0.0; }
  double level() const noexcept { return fast * (1.0 - share) + slow * share; }
  bool on() const noexcept { return level() > std::max(floor, kSilent) || out > kSilent; }
  double next(double metal) noexcept {
    const double e = std::max(0.0, (level() - floor) / (1.0 - floor));
    fast *= fastMul;
    slow *= slowMul;
    const double target = e * (1.0 + squash) / (e + squash);
    out += (target - out) * (target > out ? up : down);
    return out * shaper(metal);
  }
};

// The envelope falls slowly until a second transistor opens and drains its capacitor.
struct Hat {
  SwingVca vca;
  TwoPole output;
  OnePole coupling;
  LevelAmp amp;
  const HatValues* c = &kClosedHat;
  double gain = 0.0, slowMul = 0.0, fastMul = 0.0;
  int pos = 0, gate = 0, tail = 0, tailLen = 1;
  void set(const HatValues& values, double levelKnob, double decay, double time, double sr) noexcept {
    c = &values;
    amp.set(levelKnob, c->ampPf, sr);
    vca.set(c->drive, c->bias, c->attackMs, c->floor, c->squash, sr);
    slowMul = fall(c->slowMs * time, sr);
    fastMul = fall(c->fastMs * time, sr);
    gate = static_cast<int>(knob(c->gateMs, decay) * time * 0.001 * sr);
    output.set(c->highpassHz, c->highpassQ, sr);
    coupling.set(c->couplingHz, sr);
    tailLen = static_cast<int>(0.004 * sr);
  }
  void hit(double velocity) noexcept {
    gain = velocity;
    pos = 0;
    vca.hit();
  }
  void stop() noexcept { vca.stop(); }
  void drain() noexcept { pos = 1 << 28; }
  bool on() const noexcept { return vca.on() || tail > 0; }
  double next(double metal) noexcept {
    tail = vca.on() ? tailLen : tail - 1;
    vca.fastMul = pos < gate ? slowMul : fastMul;
    if (pos < gate) ++pos;
    output.push(vca.next(metal));
    return amp(coupling.high(output.hp)) * gain * c->level;
  }
};

// Three paths: a body in the lower band, a shimmer and a short hit in the upper one.
struct Cymbal {
  SwingVca low, hit_, mid;
  TwoPole lowHp, midHp, hitHp;
  OnePole hitEdge, lowLp;
  LevelAmp amp;
  double gain = 0.0, bodyGain = 1.0, hitGain = 1.0;
  int tail = 0, tailLen = 1;
  void set(double levelKnob, double tone, double decay, double time, double sr) noexcept {
    const auto& c = kCymbal;
    amp.set(levelKnob, c.ampPf, sr);
    const double slow = knob(c.decayMs, decay) * time;
    low.set(c.drive, c.bias, c.lowAttackMs, c.floor, c.squash, sr);
    low.decay(slow, slow, 1.0, sr);
    mid.set(c.drive, c.bias, c.midAttackMs, c.floor, c.squash, sr);
    mid.decay(c.midFastMs * time, slow, c.midShare, sr);
    hit_.set(c.drive, c.bias, c.hitAttackMs, c.floor, c.squash, sr);
    hit_.decay(c.hitFastMs * time, c.hitSlowMs * time, c.hitShare, sr);
    lowHp.set(c.lowHpHz, c.lowHpQ, sr);
    lowLp.set(c.lowLpHz, sr);
    midHp.set(c.midHpHz, c.midHpQ, sr);
    hitHp.set(c.hitHpHz, c.hitHpQ, sr);
    hitEdge.set(c.hitEdgeHz, sr);
    // TONE, 20k with a grounded wiper: one side loads the hit, the other the body.
    const double k = std::clamp(tone, 0.0, 1.0);
    const auto load = [](double a, double b) { return a * b / (a + b); };
    const double top = load(20.0 * k, 22.0), bottom = load(22.2 - 20.0 * k, 15.0);
    hitGain = top / (top + 22.0) / 22.0 * 31.8;
    bodyGain = bottom / (bottom + 10.0) / 15.0 * 31.8;
    tailLen = static_cast<int>(0.004 * sr);
  }
  void hit(double velocity) noexcept {
    gain = velocity;
    low.hit();
    hit_.hit();
    mid.hit();
  }
  void stop() noexcept {
    low.stop();
    hit_.stop();
    mid.stop();
  }
  bool on() const noexcept { return low.on() || mid.on() || hit_.on() || tail > 0; }
  double next(double lowBand, double highBand) noexcept {
    const auto& c = kCymbal;
    tail = low.on() || mid.on() || hit_.on() ? tailLen : tail - 1;
    lowHp.push(low.next(lowBand));
    midHp.push(mid.next(highBand));
    hitHp.push(hitEdge.high(hit_.next(highBand)));
    const double body = lowLp.low(lowHp.hp) * c.lowGain + midHp.hp * c.midGain;
    return amp(body * bodyGain + hitHp.hp * c.hitGain * hitGain) * gain * c.level;
  }
};

}  // namespace VibeVolt::Dsp::Voices808
