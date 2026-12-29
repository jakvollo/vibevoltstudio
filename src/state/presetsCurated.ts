// Curated factory presets: adds missing v303 INIT + high-craft patches for Strings & Choir, Pluck & Arp, Brass & Poly, and Workshop.
import type { SynthPreset } from './presets.ts';
import { patcher, type Move } from './presetsWest.ts';

type Over = Record<string, any>;
type Bank = Record<string, SynthPreset[]>;

const hall = (mix = 0.24, decay = 0.62, model = 'hall_224') => ({
  reverbEnabled: true, reverbModel: model, reverbMix: mix, reverbDecay: decay,
});
const plate = (mix = 0.18, decay = 0.44) => ({
  reverbEnabled: true, reverbModel: 'plate_140', reverbMix: mix, reverbDecay: decay,
});
const echo = (mix = 0.20, fb = 0.36, model = 'memory_van_vvd') => ({
  delayEnabled: true, delayModel: model, delayMix: mix, delayFeedback: fb,
});
const chorus = (mix = 0.28, mode = 'chorus') => ({
  modEnabled: true, modMode: mode, modMix: mix,
});
const fx = (...parts: Over[]) => ({ channelFx: Object.assign({}, ...parts) });

export function curatedPresets(): Bank {
  const out: Bank = {};

  // ---- V-303: Missing INIT + Workshop Acid Lab ----
  out.v303 = [
    {
      name: 'INIT',
      category: 'Init',
      params: {
        wave: 'saw', bpm: 124, masterVol: 0.72, shuffle: 0.0,
        cutoff: 0.50, resonance: 0.18, envMod: 0.35, decay: 0.45,
        accent: 0.40, overdrive: 0.0, glideMs: 60,
      },
      v303Steps: [
        12, 12, 12, 12, 12, 12, 12, 12,
        12, 12, 12, 12, 12, 12, 12, 12,
      ],
    },
    {
      name: 'Acid Squelch Lab',
      category: 'Workshop',
      params: {
        wave: 'saw', bpm: 132, masterVol: 0.72, shuffle: 0.08,
        cutoff: 0.28, resonance: 0.76, envMod: 0.74, decay: 0.34,
        accent: 0.86, overdrive: 0.26, glideMs: 52,
      },
      v303Steps: [
        64 + 12, 12, 128 + 15, 19, 12, 256 + 12, 64 + 24, 19,
        12, 128 + 17, 15, 12, 64 + 10, 128 + 12, 24, 19,
      ],
      macros: [
        { id: 1, name: 'SQUELCH', value: 0.5, visible: true, enabled: true },
        { id: 2, name: 'GRIT', value: 0.5, visible: true, enabled: true },
      ],
      modRoutes: [
        { source: 'macro1', target: 'v303.cutoff', min: 0.12, max: 0.72, depth: 1, bipolar: true },
        { source: 'macro1', target: 'v303.resonance', min: 0.45, max: 0.94, depth: 1, bipolar: true },
        { source: 'macro2', target: 'v303.overdrive', min: 0.0, max: 0.68, depth: 1, bipolar: true },
        { source: 'macro2', target: 'v303.decay', min: 0.16, max: 0.74, depth: 1, bipolar: true },
        { source: 'modWheel', target: 'v303.cutoff', min: 0.28, max: 0.78, depth: 1 },
        { source: 'modWheel', target: 'v303.envMod', min: 0.74, max: 0.98, depth: 1 },
      ],
      channelFx: {
        delayEnabled: true, delayModel: 'space_vibe_201', delayMix: 0.18, delayFeedback: 0.34,
      },
    },
  ];

  // ---- Strina: Strings & Choir + Brass & Poly ----
  const st = patcher(out, 'strina', {
    contraLevel: 0.35, celloLevel: 0.68, violaLevel: 0.62, violinLevel: 0.55,
    trumpetLevel: 0.0, hornLevel: 0.0, choirLevel: 0.0, choirVowel: 0.42, bassLevel: 0.25,
    paraphonic: false, crescendo: 0.38, sustain: 0.52, brilliance: 0.48,
    vibRate: 0.48, vibDepth: 0.22, vibDelay: 0.35,
    ensembleMode: 'stereo', ensDepth: 0.72, ensRate: 0.44, stereoWidth: 0.85,
    phaserOn: false, phaserRate: 0.28, phaserDepth: 0.35,
  });
  st('Obsidian Tape Ensemble', 'Strings & Choir',
    { contraLevel: 0.52, celloLevel: 0.82, violaLevel: 0.70, violinLevel: 0.42, brilliance: 0.38, crescendo: 0.46, sustain: 0.62, phaserOn: true, phaserRate: 0.22, phaserDepth: 0.44 },
    [['SHIMMER', ['brilliance', 0.28], ['violinLevel', 0.25]], ['SWIRL', ['phaserDepth', 0.32], ['ensDepth', 0.20]]],
    [['brilliance', 0.34], ['vibDepth', 0.28]],
    fx(hall(0.28, 0.72, 'ambient_space')));
  st('Cathedral Formant Choir', 'Strings & Choir',
    { contraLevel: 0.20, celloLevel: 0.42, violaLevel: 0.30, violinLevel: 0.18, choirLevel: 0.92, choirVowel: 0.32, ensembleMode: 'choir', brilliance: 0.44, crescendo: 0.54, sustain: 0.68 },
    [['VOWEL', ['choirVowel', 0.32], ['brilliance', 0.22]], ['BLOOM', ['crescendo', 0.25], ['ensDepth', 0.22]]],
    [['choirVowel', 0.42], ['vibDepth', 0.24]],
    fx(hall(0.32, 0.78, 'hall_224')));
  st('Tape Section Brass', 'Brass & Poly',
    { contraLevel: 0.30, celloLevel: 0.45, violaLevel: 0.35, violinLevel: 0.25, trumpetLevel: 0.84, hornLevel: 0.78, brilliance: 0.56, crescendo: 0.18, sustain: 0.40, ensembleMode: 'classic', ensDepth: 0.55 },
    [['BLARE', ['brilliance', 0.26], ['trumpetLevel', 0.16]], ['ENSEMBLE', ['ensDepth', 0.28], ['vibDepth', 0.22]]],
    [['brilliance', 0.32], ['vibDepth', 0.26]],
    fx(plate(0.18, 0.48)));

  // ---- SH-LOL: Pluck & Arp + Brass & Poly ----
  const sh = patcher(out, 'shlol', {
    revision: 'stock_gray', range: '8', tune: 0, portamento: 0.0,
    sawLevel: 0.78, pulseLevel: 0.45, subLevel: 0.30, subMode: '1oct', noiseLevel: 0.0,
    pwmSource: 'man', pwmAmt: 0.28, lfoRate: 0.48, lfoShape: 'tri', vcoMod: 0.0,
    cutoff: 0.32, resonance: 0.26, envAmt: 0.62, modAmt: 0.0, kbdTrack: 0.65,
    vcaMode: 'env', attack: 0.0, decay: 0.24, sustain: 0.0, release: 0.22,
  });
  sh('Analog Rain Pluck', 'Pluck & Arp',
    { sawLevel: 0.45, pulseLevel: 0.85, subLevel: 0.28, pwmAmt: 0.36, cutoff: 0.28, resonance: 0.34, envAmt: 0.68, decay: 0.22, release: 0.28 },
    [['BRIGHT', ['cutoff', 0.28], ['envAmt', 0.22]], ['SNAP', ['decay', 0.20], ['resonance', 0.24]]],
    [['cutoff', 0.36], ['modAmt', 0.24]],
    fx(echo(0.24, 0.42), plate(0.16, 0.40)));
  sh('Glass Sub Pluck', 'Pluck & Arp',
    { sawLevel: 0.15, pulseLevel: 0.90, subLevel: 0.62, subMode: '1oct', pwmSource: 'lfo', pwmAmt: 0.42, lfoRate: 0.32, cutoff: 0.36, resonance: 0.44, envAmt: 0.56, decay: 0.19, release: 0.26 },
    [['GLASS', ['cutoff', 0.24], ['resonance', 0.22]], ['BODY', ['subLevel', 0.26], ['decay', 0.18]]],
    [['cutoff', 0.32], ['pwmAmt', 0.28]],
    fx(chorus(0.26), echo(0.22, 0.38)));
  sh('Mono Brass Fanfare', 'Brass & Poly',
    { sawLevel: 0.95, pulseLevel: 0.38, subLevel: 0.22, cutoff: 0.42, resonance: 0.22, envAmt: 0.52, attack: 0.06, decay: 0.38, sustain: 0.58, release: 0.24, lfoRate: 0.56 },
    [['PUNCH', ['cutoff', 0.26], ['envAmt', 0.22]], ['WARMTH', ['subLevel', 0.24], ['attack', 0.06]]],
    [['cutoff', 0.34], ['vcoMod', 0.18]],
    fx(plate(0.18, 0.46)));

  // ---- VU106: Pluck & Arp ----
  const vu = patcher(out, 'vuno106', {
    revision: 'j106_1984', range: '8', sawOn: true, pulseOn: true, subLevel: 0.25,
    pwmMode: 'lfo', pwmAmt: 0.30, lfoRate: 0.42, lfoDelay: 0.15, hpfMode: 1,
    cutoff: 0.30, resonance: 0.28, envAmt: 0.64, kbdTrack: 0.65,
    attack: 0.0, decay: 0.24, sustain: 0.0, release: 0.26, chorusMode: 2,
  });
  vu('Velvet Chorus Pluck', 'Pluck & Arp',
    { sawOn: true, pulseOn: true, subLevel: 0.32, cutoff: 0.32, resonance: 0.30, envAmt: 0.66, decay: 0.26, release: 0.30, chorusMode: 2 },
    [['BLOOM', ['cutoff', 0.28], ['decay', 0.20]], ['CHIME', ['resonance', 0.24], ['pwmAmt', 0.25]]],
    [['cutoff', 0.38], ['resonance', 0.20]],
    fx(echo(0.22, 0.36), plate(0.16, 0.42)));

  // ---- Prompt-5: Pluck & Arp ----
  const p5 = patcher(out, 'profit5', {
    revision: 'rev2_ssm2040', oscAFreq: 0, oscASaw: true, oscAPulse: true, oscASync: false,
    oscBFreq: 0, oscBFine: 0.08, oscBSaw: false, oscBTri: true, oscBPulse: false,
    oscALevel: 0.85, oscBLevel: 0.55, cutoff: 0.34, resonance: 0.32, fltEnvAmt: 0.62,
    fltAttack: 0.0, fltDecay: 0.22, fltSustain: 0.0, fltRelease: 0.24,
    ampAttack: 0.0, ampDecay: 0.28, ampSustain: 0.0, ampRelease: 0.26, unison: false,
    lfoRate: 0.48, lfoInitialAmt: 0.0,
  });
  p5('Poly-Mod Crystal Pluck', 'Pluck & Arp',
    { oscBFreq: 12, oscBLevel: 0.48, cutoff: 0.32, resonance: 0.36, fltEnvAmt: 0.68, fltDecay: 0.20, ampDecay: 0.26 },
    [['CRYSTAL', ['cutoff', 0.28], ['resonance', 0.22]], ['TAIL', ['ampDecay', 0.22], ['fltDecay', 0.18]]],
    [['cutoff', 0.36], ['lfoInitialAmt', 0.24]],
    fx(chorus(0.24), echo(0.20, 0.35), plate(0.16, 0.42)));

  // ---- OV-Xa: Strings & Choir ----
  const ov = patcher(out, 'ovxa', {
    revision: 'ovxa_12', osc1Pitch: 0, osc1Saw: true, osc1Pulse: false,
    osc2Pitch: 0, osc2Saw: true, osc2Pulse: true, osc2Detune: 0.14,
    cutoff: 0.46, resonance: 0.22, fltEnvAmt: 0.26, kbdTrack: 0.55, panSpread: 0.82,
    lfoRate: 0.44, lfoOscAmt: 0.06, lfoFltAmt: 0.08,
    fltAttack: 0.32, fltDecay: 0.55, fltSustain: 0.72, fltRelease: 0.52,
    ampAttack: 0.36, ampDecay: 0.50, ampSustain: 0.82, ampRelease: 0.56, unison: false,
  });
  ov('Midnight Brass Strings', 'Strings & Choir',
    { osc2Detune: 0.18, cutoff: 0.44, resonance: 0.24, fltEnvAmt: 0.30, panSpread: 0.90 },
    [['SILK', ['cutoff', 0.26], ['fltAttack', 0.18]], ['DRIFT', ['osc2Detune', 0.14], ['lfoOscAmt', 0.12]]],
    [['cutoff', 0.34], ['lfoFltAmt', 0.22]],
    fx(chorus(0.26, 'ensemble'), hall(0.26, 0.66)));

  // ---- X-Panda: Strings & Choir ----
  const xp = patcher(out, 'xpanda', {
    revision: 'xpanda_1984', polyMode: 'poly', panSpread: 0.75,
    vco1Pitch: 0, vco1Tri: false, vco1Saw: true, vco1Pulse: true, vco1Pw: 0.42, vco1Level: 0.76,
    vco2Pitch: 0, vco2Fine: 0.08, vco2Tri: false, vco2Saw: true, vco2Pulse: false, vco2Pw: 0.5,
    vco2Sync: false, vco2Level: 0.72, fmAmt: 0.04, noiseLevel: 0.04,
    filterMode: 'bp4', cutoff: 0.48, resonance: 0.46, fltEnvAmt: 0.22, kbdTrack: 0.65,
    env1Attack: 0.34, env1Decay: 0.52, env1Sustain: 0.72, env1Release: 0.50,
    env2Attack: 0.38, env2Decay: 0.48, env2Sustain: 0.84, env2Release: 0.56,
  });
  xp('Formant Glass Choir', 'Strings & Choir',
    { filterMode: 'bp4', cutoff: 0.46, resonance: 0.52, noiseLevel: 0.08, fmAmt: 0.06 },
    [['FORMANT', ['cutoff', 0.22], ['resonance', 0.20]], ['AIR', ['noiseLevel', 0.12], ['fmAmt', 0.14]]],
    [['cutoff', 0.30], ['fmAmt', 0.16]],
    fx(chorus(0.24, 'ensemble'), hall(0.30, 0.72, 'ambient_space')));

  // ---- XD7: Pluck & Arp ----
  const xdOps = (algorithm: number, feedback: number, ops: number[][]) => {
    const p: Over = { algorithm, feedback };
    for (let i = 0; i < 6; i++) {
      const [ratio, level, r2, velSens = 2, detune = 0] = ops[i] ?? [1, 0, 55];
      Object.assign(p, {
        [`op${i + 1}.on`]: level > 0, [`op${i + 1}.ratio`]: ratio, [`op${i + 1}.level`]: level,
        [`op${i + 1}.detune`]: detune, [`op${i + 1}.velSens`]: velSens,
        [`op${i + 1}.r1`]: 99, [`op${i + 1}.r2`]: r2, [`op${i + 1}.r3`]: r2, [`op${i + 1}.r4`]: 56,
        [`op${i + 1}.l1`]: 99, [`op${i + 1}.l2`]: 0, [`op${i + 1}.l3`]: 0, [`op${i + 1}.l4`]: 0,
      });
    }
    return p;
  };
  const xd = patcher(out, 'xd7', {
    revision: 'mk2_16bit', transpose: 0, lfoSpeed: 36, lfoPmd: 0, lfoAmd: 0, lfoWave: 'sine',
  });
  const nylonWheel: Move[] = [['op2.level', 22], ['lfoPmd', 18]];
  xd('FM Nylon Harp', 'Pluck & Arp',
    xdOps(5, 2, [[1, 99, 44, 3, 0], [2, 68, 56, 3, 2], [1, 88, 42, 3, -2], [3, 62, 60, 2, 1], [2, 74, 48, 2, 3], [5, 52, 66, 2, -2]]),
    [['PLUCK', ['op2.level', 16], ['op4.level', 18]], ['SHIMMER', ['op5.level', 18], ['op6.level', 20]]],
    nylonWheel,
    fx(chorus(0.20), echo(0.18, 0.34), hall(0.22, 0.56)));

  return out;
}
