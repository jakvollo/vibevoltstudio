// Sounds built on modulators that move other modulators: LFOs that change each other's speed, envelopes that
// listen to the sound itself, rhythms of different lengths. One held key or chord is enough for all of them.
import type { PresetCategory, SynthPreset } from './presets.ts';
import { exportParamMapForVst } from './paramRegistry.ts';

type Params = Record<string, number | string | boolean>;
interface Lfo { shape: string; rate: number; sync?: boolean; audioRate?: boolean; depth?: number; phaseOffset?: number; retrigger?: boolean; name: string }
interface Env { name: string; trigger?: string; attack: number; decay: number; sustain: number; release: number; depth?: number; sensitivity?: number; smoothing?: number }
// [source, target, amount in the target's own units, curve]. The preset's value is where the move starts; macros move both ways from it.
// Targets: a knob, `fx.<knob>` of the channel rack, `lfo2.rate`, `env1.depth`.
type Route = [source: string, target: string, amount: number, curve?: 'log' | 'exp'];
interface Patch {
  about: [string, string];
  params: Params;
  fx?: Params;
  lfos: Lfo[];
  envs?: Env[];
  macros: string[];
  routes: Route[];
  extra?: Partial<SynthPreset>;
}

// Position of the RATE knob for one LFO cycle of that many beats.
const BEATS = [16, 8, 4, 2, 1.5, 1, 0.75, 0.5, 0.375, 0.25, 0.125, 0.0625];
const beats = (n: number) => ({ sync: true, rate: Math.round((BEATS.indexOf(n) / 11) * 1000) / 1000 });
// The same knob in hertz, for free-running LFOs.
const hz = (f: number) => ({ rate: Math.round((Math.log(f / 0.05) / Math.log(400)) * 1000) / 1000 });
const audioHz = (f: number) => ({ audioRate: true, rate: Math.round((Math.log(f / 0.5) / Math.log(480)) * 1000) / 1000 });
const lfo = (name: string, shape: string, speed: Partial<Lfo>, more: Partial<Lfo> = {}): Lfo => ({ name, shape, rate: 0.3, ...speed, ...more });
const hall = (mix: number, decay = 0.7, model = 'hall_224'): Params => ({ reverbEnabled: true, reverbModel: model, reverbMix: mix, reverbDecay: decay });
const echo = (mix: number, feedback: number, time = 0.8082, model = 'memory_van_vvd'): Params =>
  ({ delayEnabled: true, delayModel: model, delayTimeLSync: true, delayTimeRSync: true, delayTimeL: time, delayTimeR: time, delayMix: mix, delayFeedback: feedback });

function build(ranges: Map<string, [number, number]>, inst: string, name: string, category: PresetCategory, p: Patch): SynthPreset {
  const params: Params = { masterVol: 0.68, ...p.params };
  if (inst === 'vuno106') delete params.masterVol;
  const start = (target: string): { id: string; base: number; lo: number; hi: number } => {
    const m = /^(lfo|env)(\d+)\.(\w+)$/.exec(target);
    if (m) {
      const slot = (m[1] === 'lfo' ? p.lfos : p.envs)?.[Number(m[2]) - 1] as unknown as Record<string, number> | undefined;
      if (!slot) throw new Error(`${name}: ${target} does not exist`);
      return { id: `mod.${target}`, base: slot[m[3]] ?? 1, lo: 0, hi: 1 };
    }
    const fx = target.startsWith('fx.');
    const key = fx ? target.slice(3) : target;
    const id = fx ? `fx.${inst}.${key}` : `${inst}.${key}`;
    const range = ranges.get(id);
    const base = (fx ? p.fx : params)?.[key];
    if (!range || typeof base !== 'number') throw new Error(`${name}: ${target} has no range or start value`);
    return { id, base, lo: range[0], hi: range[1] };
  };
  // All routes to one knob share a window, so their moves add up instead of being cut by the narrowest one.
  const windows = new Map<string, { lo: number; hi: number }>();
  for (const [source, target, amount] of p.routes) {
    const w = windows.get(target) ?? { lo: 0, hi: 0 };
    if (source.startsWith('macro') || amount < 0) w.lo -= Math.abs(amount);
    if (source.startsWith('macro') || amount > 0) w.hi += Math.abs(amount);
    windows.set(target, w);
  }
  const r4 = (n: number) => Math.round(n * 10000) / 10000;
  const modRoutes = p.routes.map(([source, target, amount, curve]) => {
    const t = start(target), w = windows.get(target)!, full = t.hi - t.lo;
    const min = Math.max(0, (t.base + w.lo - t.lo) / full), max = Math.min(1, (t.base + w.hi - t.lo) / full);
    const both = source.startsWith('macro');
    const depth = Math.max(-1, Math.min(1, ((both ? 2 : 1) * amount) / ((max - min) * full)));
    return { source: source as never, target: t.id, min: r4(min), max: r4(max), depth: r4(depth), ...(both ? { bipolar: true } : {}), ...(curve ? { curve } : {}) };
  });
  return {
    name, category, params, description: p.about[0], descriptionPl: p.about[1],
    ...(p.fx ? { channelFx: p.fx } : {}),
    macros: p.macros.map((label, i) => ({ id: i + 1, name: label, value: 0.5, visible: true, enabled: true })),
    modLfos: p.lfos.map((l, i) => ({ id: i + 1, visible: true, enabled: true, audioRate: false, sync: false, depth: 1, phaseOffset: 0, retrigger: false, bipolar: false, ...l })),
    ...(p.envs ? { modEnvs: p.envs.map((e, i) => ({ id: i + 1, visible: true, enabled: true, trigger: 'midi', depth: 1, sensitivity: 0.55, smoothing: 0, ...e })) } : {}),
    modRoutes,
    ...p.extra,
  };
}

const steps = (s: string) => [...s].map((c) => c === 'x');

const MIND = [
  {
    drumPattern: {
      bd: steps('x..x....x.x.....'), sd: steps('....x.......x..x'), hh: steps('x.xxx.x.x.xxx.x.'),
      ht: steps('..x....x......x.'), mt: steps('.....x...x...x..'), lt: steps('......x....x....'), cy: steps('x...............'),
    },
    drumAccents: steps('x...x...x...x..x'),
  },
  {
    drumPattern: {
      bd: steps('x.....x...x..x..'), sd: steps('....x..x....x...'), hh: steps('xx.xx.xxx.xx.xx.'),
      ht: steps('...x......x.....'), mt: steps('.x.......x.....x'), lt: steps('.....x........x.'),
    },
    drumAccents: steps('x...x..x..x.x...'),
  },
  {
    drumPattern: {
      bd: steps('x......x..x.....'), sd: steps('........x.......'), hh: steps('x...x...x...x.x.'),
      ht: steps('.....x.......x..'), mt: steps('..x.........x...'), lt: steps('...x.......x...x'), cy: steps('........x.......'),
    },
    drumAccents: steps('x.......x......x'),
  },
  {
    drumPattern: {
      bd: steps('x..x..x...x.x...'), sd: steps('....x....x..x.xx'), hh: steps('xxxxx.xxx.xx....'),
      ht: steps('..x....x....x...'), mt: steps('.....x....x..x..'), lt: steps('......x....x..xx'), cy: steps('x...............'),
    },
    drumAccents: steps('x..x..x..x..xxxx'),
  },
];

const PATCHES: [string, string, PresetCategory, Patch][] = [
  ['xpanda', 'Self-Playing Lattice', 'Arp & Seq', {
    about: ['Hold one key or a chord. Three square LFOs of different lengths write a melody that takes a long time to repeat.',
      'Przytrzymaj klawisz albo akord. Trzy prostokątne LFO o różnej długości układają melodię, która długo się nie powtarza.'],
    params: {
      revision: 'xpanda_1984', vco1Pitch: 0, vco1Saw: true, vco1Tri: false, vco1Pulse: false, vco1Pw: 0.5, vco1Level: 0.75,
      vco2Pitch: 0, vco2Fine: 0.07, vco2Saw: false, vco2Tri: false, vco2Pulse: true, vco2Pw: 0.3, vco2Sync: false, vco2Level: 0.6,
      fmAmt: 0.12, fmDest: 'vco1', noiseLevel: 0, filterMode: 'lp4', cutoff: 0.3, resonance: 0.32, fltEnvAmt: 0.1, kbdTrack: 0.5,
      env1Attack: 0, env1Decay: 0.4, env1Sustain: 0.4, env1Release: 0.35, env2Attack: 0.01, env2Decay: 0.4, env2Sustain: 0.9, env2Release: 0.4,
      polyMode: 'poly', panSpread: 0.6,
    },
    fx: { ...echo(0.24, 0.42), ...hall(0.2, 0.55) },
    lfos: [
      lfo('OCTAVE', 'square', beats(0.5)), lfo('FIFTH', 'square', beats(1.5)), lfo('ROOT', 'square', beats(8)),
      lfo('PLUCK', 'euclid5', beats(2), { depth: 0.75 }), lfo('WEATHER', 'smoothRnd', hz(0.3)), lfo('BREATH', 'sine', hz(0.09)),
    ],
    macros: ['PLUCK', 'METAL'],
    routes: [
      ['lfo1', 'vco1Pitch', 12], ['lfo1', 'vco2Pitch', 12], ['lfo2', 'vco1Pitch', 7], ['lfo2', 'vco2Pitch', 7], ['lfo3', 'vco1Pitch', -5], ['lfo3', 'vco2Pitch', -5],
      ['lfo4', 'cutoff', 0.42], ['lfo5', 'lfo4.depth', -0.45], ['lfo5', 'resonance', 0.3], ['lfo6', 'vco2Pw', 0.5], ['lfo6', 'fx.delayFeedback', 0.25],
      ['macro1', 'cutoff', 0.14], ['macro1', 'lfo4.depth', 0.25], ['macro2', 'fmAmt', 0.12], ['macro2', 'resonance', 0.15], ['modWheel', 'fmAmt', 0.5], ['modWheel', 'cutoff', 0.15],
    ],
  }],
  ['xpanda', 'Insects In The Machine', 'SFX & Perc', {
    about: ['A swarm of buzzing creatures that call and answer. Hold low notes for beetles, high ones for crickets.',
      'Rój brzęczących stworzeń, które nawołują się i odpowiadają. Niskie nuty to żuki, wysokie to świerszcze.'],
    params: {
      revision: 'xpanda_1984', vco1Pitch: 0, vco1Saw: false, vco1Tri: true, vco1Pulse: false, vco1Pw: 0.5, vco1Level: 0.8,
      vco2Pitch: 7, vco2Fine: 0.18, vco2Saw: false, vco2Tri: true, vco2Pulse: false, vco2Pw: 0.4, vco2Sync: false, vco2Level: 0.6,
      fmAmt: 0.22, fmDest: 'vcf', noiseLevel: 0.06, filterMode: 'bp4', cutoff: 0.36, resonance: 0.55, fltEnvAmt: 0, kbdTrack: 0.7,
      env2Attack: 0.2, env2Decay: 0.5, env2Sustain: 0.9, env2Release: 0.5, polyMode: 'poly', panSpread: 0.9,
    },
    fx: { ...echo(0.2, 0.45, 0.5954), ...hall(0.32, 0.7, 'ambient_space') },
    lfos: [
      lfo('WINGS', 'tri', audioHz(26), { depth: 0.15 }), lfo('CALL', 'euclid5', beats(4)), lfo('ANSWER', 'tresillo', beats(1.5), { phaseOffset: 0.3 }),
      lfo('SPECIES', 'sh', beats(1)), lfo('NIGHT', 'smoothRnd', hz(0.16)),
    ],
    macros: ['WINGS', 'HEAT'],
    routes: [
      ['lfo1', 'cutoff', 0.32], ['lfo2', 'lfo1.depth', 0.8], ['lfo3', 'fmAmt', 0.5], ['lfo4', 'lfo1.rate', 0.3], ['lfo5', 'lfo1.rate', -0.15],
      ['lfo5', 'cutoff', 0.24], ['lfo4', 'vco2Pitch', 9], ['lfo3', 'noiseLevel', 0.3], ['lfo5', 'fx.delayMix', 0.25],
      ['macro1', 'lfo1.rate', 0.2], ['macro2', 'cutoff', 0.15], ['macro2', 'resonance', 0.2], ['modWheel', 'fmAmt', 0.4],
    ],
  }],
  ['wc259', 'Living Reef', 'Arp & Seq', {
    about: ['Every key is a stream of bubbles that speeds up and slows down with the tide. Play the notes of a chord one after another and they weave.',
      'Każdy klawisz to strumień bąbli, który przyspiesza i zwalnia razem z przypływem. Dodawaj nuty akordu po kolei, a zaczną się przeplatać.'],
    params: {
      revision: 'wc259_1975', polyMode: 'poly', waveMorph: 0.05, foldTimbre: 0.1, foldSymmetry: 0.1, subLevel: 0.3, modMode: 'track', modWave: 'sine',
      modCoarse: 12, modFine: 0.02, fmIndex: 0.05, amAmt: 0, modToFold: 0, lpgMode: 'both', lpgSpeed: 'med', lpgOffset: 0.06, lpgRes: 0.6, lpgDecay: 0.24,
      strikeAmt: 0.35, f1Attack: 0.06, f1Decay: 0.42, f1Curve: 0.6, f1Loop: true, f1Sync: false, f2Attack: 0.1, f2Decay: 0.5, f2Loop: true, f2Sync: false, f2ToFold: 0.18, f2ToFm: 0.08, f2ToPitch: 0,
      rndRate: 0.2, rndSmooth: 0.7, rndToFold: 0.08, rndToPitch: 0, glide: 0,
    },
    fx: { ...echo(0.26, 0.42, 0.5954), ...hall(0.34, 0.8, 'ambient_space') },
    lfos: [
      lfo('TIDE', 'tri', hz(0.1)), lfo('CURRENT', 'smoothRnd', hz(0.4)), lfo('SHOAL', 'sh', beats(0.5)), lfo('SURFACE', 'sine', hz(0.07)), lfo('SURGE', 'bounce', beats(4), { depth: 0.1 }),
    ],
    envs: [{ name: 'SUNRISE', attack: 0.9, decay: 0.9, sustain: 1, release: 0.6 }],
    macros: ['TIDE', 'SUNLIGHT'],
    routes: [
      ['lfo1', 'f1Decay', -0.2], ['lfo1', 'lpgDecay', -0.08], ['lfo2', 'lfo1.rate', 0.3], ['lfo4', 'lfo2.rate', 0.25], ['lfo2', 'f1Attack', 0.14], ['lfo3', 'lpgRes', 0.25], ['lfo3', 'strikeAmt', 0.4],
      ['lfo4', 'f2Decay', -0.2], ['lfo5', 'foldTimbre', 0.35], ['lfo2', 'lfo5.depth', 0.6], ['lfo5', 'lpgOffset', 0.14], ['env1', 'foldTimbre', 0.16], ['env1', 'waveMorph', 0.25], ['lfo4', 'fx.delayFeedback', 0.22],
      ['macro1', 'f1Decay', -0.16], ['macro1', 'lfo1.rate', 0.2], ['macro2', 'foldTimbre', 0.1], ['macro2', 'lpgOffset', 0.05], ['modWheel', 'fmIndex', 0.35], ['modWheel', 'foldTimbre', 0.2],
    ],
  }],
  ['wc259', 'Gamelan From Orbit', 'Arp & Seq', {
    about: ['Hold a chord: it opens with a few dark wooden strikes, then slowly fills with metal, speed and light over ten seconds, and drifts back.',
      'Przytrzymaj akord: zaczyna się od kilku ciemnych, drewnianych uderzeń, przez dziesięć sekund wypełnia się metalem, pędem i światłem, po czym odpływa.'],
    params: {
      revision: 'wc259_1975', polyMode: 'poly', waveMorph: 0.02, foldTimbre: 0.06, foldSymmetry: 0.08, subLevel: 0.25, modMode: 'track', modWave: 'sine',
      modCoarse: 12, modFine: 0.02, fmIndex: 0.03, amAmt: 0, modToFold: 0, lpgMode: 'both', lpgSpeed: 'fast', lpgOffset: 0.02, lpgRes: 0.3, lpgDecay: 0.22,
      strikeAmt: 0.6, f1Attack: 0, f1Decay: 0.82, f1Curve: 0.6, f1Loop: true, f1Sync: true, f2Attack: 0, f2Decay: 0.54, f2Loop: true, f2Sync: true, f2ToFold: 0.12, f2ToFm: 0.08, f2ToPitch: 0,
      rndRate: 0.2, rndSmooth: 0.5, rndToFold: 0, rndToPitch: 0, glide: 0,
    },
    fx: { ...echo(0.12, 0.3, 0.5954), ...hall(0.2, 0.74) },
    lfos: [
      lfo('JOURNEY', 'tri', hz(0.05), { retrigger: true }), lfo('BELLS', 'euclid5', beats(2), { depth: 0.1 }), lfo('DRUM', 'tresillo', beats(2)), lfo('HANDS', 'sh', beats(0.5)), lfo('ORBIT', 'smoothRnd', hz(0.12)), lfo('CONDUCTOR', 'sh', beats(4)),
    ],
    macros: ['RING', 'DAMP'],
    routes: [
      ['lfo1', 'f1Decay', -0.52], ['lfo1', 'lpgDecay', 0.42], ['lfo1', 'amAmt', 0.42], ['lfo1', 'foldTimbre', 0.5], ['lfo1', 'fmIndex', 0.3], ['lfo1', 'waveMorph', 0.45], ['lfo1', 'subLevel', -0.2], ['lfo1', 'lfo2.depth', 0.85],
      ['lfo1', 'masterVol', 0.3, 'exp'], ['lfo1', 'fx.reverbMix', 0.22], ['lfo1', 'fx.delayMix', 0.16], ['lfo4', 'f1Decay', -0.12], ['lfo4', 'lpgDecay', 0.2], ['lfo4', 'strikeAmt', -0.4], ['lfo2', 'amAmt', 0.25], ['lfo2', 'lpgOffset', 0.14], ['lfo3', 'foldTimbre', 0.16],
      ['lfo5', 'foldSymmetry', 0.35], ['lfo5', 'lfo3.depth', -0.6], ['lfo5', 'modFine', 0.03], ['lfo6', 'lfo2.rate', 0.1818], ['lfo6', 'lfo3.rate', 0.1818], ['lfo6', 'lfo4.rate', 0.1818],
      ['macro1', 'lpgDecay', 0.16], ['macro1', 'amAmt', 0.12], ['macro2', 'lpgOffset', -0.02], ['macro2', 'foldTimbre', -0.06], ['modWheel', 'amAmt', 0.35], ['modWheel', 'fmIndex', 0.35],
    ],
  }],
  ['xd7', 'Never The Same Sky', 'Pad', {
    about: ['Three FM voices drift on LFOs that speed each other up and slow each other down. Hold a chord for a minute.',
      'Trzy głosy FM dryfują na LFO, które nawzajem się rozpędzają i hamują. Trzymaj akord przez minutę.'],
    params: {
      revision: 'mk2_16bit', algorithm: 5, feedback: 3, transpose: 0, lfoSpeed: 22, lfoWave: 'sine', lfoPmd: 5, lfoAmd: 0,
      'op1.on': true, 'op1.ratio': 1, 'op1.detune': -3, 'op1.level': 92, 'op1.velSens': 1, 'op1.r1': 34, 'op1.r2': 30, 'op1.r3': 20, 'op1.r4': 32, 'op1.l1': 99, 'op1.l2': 96, 'op1.l3': 92, 'op1.l4': 0,
      'op2.on': true, 'op2.ratio': 1, 'op2.detune': 3, 'op2.level': 48, 'op2.velSens': 1, 'op2.r1': 40, 'op2.r2': 30, 'op2.r3': 20, 'op2.r4': 32, 'op2.l1': 99, 'op2.l2': 97, 'op2.l3': 95, 'op2.l4': 0,
      'op3.on': true, 'op3.ratio': 2, 'op3.detune': 4, 'op3.level': 70, 'op3.velSens': 1, 'op3.r1': 28, 'op3.r2': 30, 'op3.r3': 20, 'op3.r4': 30, 'op3.l1': 99, 'op3.l2': 96, 'op3.l3': 92, 'op3.l4': 0,
      'op4.on': true, 'op4.ratio': 3, 'op4.detune': -2, 'op4.level': 40, 'op4.velSens': 1, 'op4.r1': 40, 'op4.r2': 30, 'op4.r3': 20, 'op4.r4': 32, 'op4.l1': 99, 'op4.l2': 97, 'op4.l3': 95, 'op4.l4': 0,
      'op5.on': true, 'op5.ratio': 1, 'op5.detune': 6, 'op5.level': 70, 'op5.velSens': 1, 'op5.r1': 26, 'op5.r2': 30, 'op5.r3': 20, 'op5.r4': 30, 'op5.l1': 99, 'op5.l2': 96, 'op5.l3': 92, 'op5.l4': 0,
      'op6.on': true, 'op6.ratio': 7, 'op6.detune': 1, 'op6.level': 30, 'op6.velSens': 1, 'op6.r1': 40, 'op6.r2': 30, 'op6.r3': 20, 'op6.r4': 32, 'op6.l1': 99, 'op6.l2': 97, 'op6.l3': 95, 'op6.l4': 0,
    },
    fx: { modEnabled: true, modMode: 'dimension_v', modMix: 0.35, ...hall(0.4, 0.85) },
    lfos: [
      lfo('CLOUD', 'smoothRnd', hz(0.2)), lfo('SUN', 'sine', hz(0.13)), lfo('WIND', 'tri', hz(0.28)),
      lfo('SPARKS', 'euclid5', beats(4), { depth: 0 }), lfo('DAY', 'sine', hz(0.06)),
    ],
    envs: [{ name: 'PATIENCE', attack: 1, decay: 0.8, sustain: 1, release: 0.8 }],
    macros: ['LIGHT', 'RESTLESS'],
    routes: [
      ['lfo1', 'lfo2.rate', 0.35], ['lfo2', 'lfo3.rate', 0.4], ['lfo3', 'lfo1.rate', 0.35], ['lfo1', 'op2.level', 32], ['lfo2', 'op4.level', 40], ['lfo3', 'op6.level', 34],
      ['lfo2', 'op3.level', 20], ['lfo5', 'op5.level', 22], ['lfo5', 'op1.level', -14], ['env1', 'lfo4.depth', 0.7, 'exp'], ['lfo4', 'op6.level', 22], ['lfo4', 'op3.level', 8],
      ['macro1', 'op2.level', 14], ['macro1', 'op4.level', 14], ['macro2', 'lfo1.rate', 0.2], ['macro2', 'lfo2.rate', 0.2], ['macro2', 'lfo3.rate', 0.2], ['modWheel', 'op4.level', 25], ['modWheel', 'op6.level', 20],
    ],
  }],
  ['vp8000', 'Slow Supernova', 'Pad', {
    about: ['It flares up, then keeps speeding up for as long as you hold it. Two pulses take turns: one always rises while the other slips away unheard.',
      'Rozbłyska, a potem przyspiesza tak długo, jak trzymasz akord. Dwa pulsy się zmieniają: jeden zawsze się rozpędza, a drugi niepostrzeżenie znika.'],
    params: {
      revision: 'vp8000_1997', oscBalance: 0.55, xmod: 0, osc1Wave: 'hypersaw', osc1Ctrl1: 0.68, osc1Ctrl2: 0.6, osc2Wave: 'square', osc2Range: 12, osc2Fine: 0.05, osc2Pw: 0.5,
      osc2Sync: false, ringMod: false, lfo1PitchAmt: 0, lfo2CtrlAmt: 0, filterType: 'lpf', slope24: true, cutoff: 0.42, resonance: 0.24, fltEnvAmt: 0.05, keyFollow: 0.4, fltLfoAmt: 0,
      ampAttack: 0.25, ampDecay: 0.5, ampSustain: 0.95, ampRelease: 0.6, unison: false, portamento: 0, toneBass: 0.55, toneTreble: 0.6, chorusMix: 0.3, delayMix: 0.06, delaySync: true,
    },
    fx: { ...echo(0.14, 0.38, 0.5954), ...hall(0.36, 0.84) },
    // Both risers wrap around while their own pulse is silent, so the climb never seems to start over.
    lfos: [
      lfo('CLIMB A', 'sawUp', beats(16), { retrigger: true }), lfo('CLIMB B', 'sawUp', beats(16), { retrigger: true, phaseOffset: 0.5 }), lfo('HAND OVER', 'tri', beats(16), { retrigger: true }),
      lfo('PULSE A', 'sawDown', beats(2), { depth: 0 }), lfo('PULSE B', 'sawDown', beats(2), { depth: 0.95 }),
    ],
    envs: [{ name: 'IGNITION', attack: 1, decay: 1, sustain: 1, release: 0.7 }, { name: 'DARKNESS', attack: 0, decay: 1, sustain: 0, release: 0.5 }],
    macros: ['MASS', 'HEAT'],
    routes: [
      ['lfo1', 'lfo4.rate', 0.3636], ['lfo2', 'lfo5.rate', 0.3636], ['lfo3', 'lfo4.depth', 0.95], ['lfo3', 'lfo5.depth', -0.95], ['lfo4', 'cutoff', 0.3], ['lfo5', 'cutoff', 0.3], ['lfo4', 'osc2Pw', 0.25], ['lfo5', 'osc1Ctrl2', 0.25],
      ['env2', 'cutoff', -0.16], ['env2', 'osc1Ctrl1', -0.6], ['env2', 'oscBalance', -0.3], ['env2', 'toneTreble', -0.2], ['env2', 'fx.reverbMix', -0.2], ['env1', 'resonance', 0.14],
      ['macro1', 'osc1Ctrl1', 0.15], ['macro1', 'oscBalance', 0.2], ['macro2', 'cutoff', 0.12], ['macro2', 'resonance', 0.15], ['modWheel', 'cutoff', 0.2], ['modWheel', 'xmod', 0.15],
    ],
  }],
  ['carp2600', 'Broken Radio Telescope', 'Arp & Seq', {
    about: ['Glassy pings bounce off a dish somewhere far away, over a soft low hum. The mod wheel sets the rhythm, from single calls to a dense dialogue.',
      'Szklane sygnały odbijają się od czaszy gdzieś daleko, nad miękkim niskim pomrukiem. Mod wheel ustawia rytm: od pojedynczych wezwań do gęstego dialogu.'],
    params: {
      revision: 'rev2_4072', vco1Coarse: 0, vco1Fine: 0, vco1Wave: 1, vco1LfMode: false, vco2Coarse: 12, vco2Fine: 0.02, vco2Pw: 0.5, vco2FmAmt: 0, vco2Wave: 1, vco2Sync: false,
      vco3Coarse: 0, vco3Fine: -0.02, vco3Wave: 2, vco3LfMode: false, shRate: 0.4, shVcoMod: 0, shFilterMod: 0, noiseColor: 'pink', vco1Level: 0.06, vco2Level: 0.75, vco3Level: 0.5,
      ringModLevel: 0.12, noiseLevel: 0.01, cutoff: 0.2, resonance: 0.62, vcfAdsrAmt: 0, vcfVco2Fm: 0, kbdTrack: 0.8, adsrAttack: 0.02, adsrDecay: 0.5, adsrSustain: 1, adsrRelease: 0.45,
      arAttack: 0.05, arRelease: 0.5, vcaSource: 'adsr', portamento: 0, springMix: 0.3,
    },
    fx: { ...echo(0.3, 0.48, 0.5954, 'space_vibe_201'), delayFlutter: 0.05, ...hall(0.3, 0.8, 'ambient_space') },
    lfos: [
      lfo('CALL', 'expDecay', beats(2)), lfo('ANSWER', 'expDecay', beats(1.5), { depth: 0.5 }), lfo('DRIFT', 'smoothRnd', hz(0.18)), lfo('OPERATOR', 'sh', beats(4)), lfo('DISH', 'square', beats(8)),
    ],
    macros: ['SIGNAL', 'STATIC'],
    routes: [
      ['lfo1', 'cutoff', 0.42], ['lfo2', 'cutoff', 0.3], ['lfo2', 'ringModLevel', 0.5], ['lfo5', 'vco2Coarse', 12], ['lfo3', 'resonance', 0.18], ['lfo3', 'noiseLevel', 0.06, 'exp'], ['lfo3', 'fx.delayFlutter', 0.25],
      ['lfo4', 'lfo2.rate', 0.1818], ['lfo4', 'lfo1.depth', -0.4], ['lfo4', 'lfo5.rate', 0.1818], ['lfo3', 'fx.delayFeedback', 0.2],
      ['modWheel', 'lfo1.rate', 0.4545], ['modWheel', 'lfo2.rate', 0.3636], ['modWheel', 'lfo5.rate', 0.2727], ['modWheel', 'lfo2.depth', 0.45],
      ['macro1', 'cutoff', 0.1], ['macro1', 'resonance', 0.12], ['macro2', 'noiseLevel', 0.01], ['macro2', 'ringModLevel', 0.12],
    ],
  }],
  ['mvs20', 'Two Filters Arguing', 'Lead', {
    about: ['A low voice says something, a high voice answers. Two peaking filters shape the vowels, the mod wheel decides how fast they talk over each other.',
      'Niski głos coś mówi, wysoki odpowiada. Dwa rezonujące filtry układają samogłoski, a mod wheel decyduje, jak szybko wchodzą sobie w słowo.'],
    params: {
      revision: 'ota_1981', vco1Wave: 2, vco1Pw: 0.22, vco1Scale: '16', vco2Wave: 0, vco2Scale: '8', vco2Pitch: 0, vco1Level: 0.8, vco2Level: 0.15, portamento: 0.08,
      hpfCutoff: 0.3, hpfPeak: 0.5, hpfEg2Amt: 0, lpfCutoff: 0.36, lpfPeak: 0.55, eg2FilterAmt: 0.05, mgFilterAmt: 0, mgPitchAmt: 0, modAmt: 1,
      eg2Attack: 0.08, eg2Decay: 0.4, eg2Sustain: 0.95, eg2Release: 0.3,
    },
    fx: { ...echo(0.16, 0.35, 0.5954), ...hall(0.14, 0.45, 'plate_140'), modEnabled: true, modMode: 'dimension_v', modMix: 0.3 },
    lfos: [
      lfo('SYLLABLE', 'sine', beats(1)), lfo('VOWEL', 'smoothRnd', hz(1.6)), lfo('TURN', 'square', beats(8)), lfo('TEMPER', 'sh', beats(4)), lfo('LIPS', 'smoothRnd', hz(2.6)),
    ],
    macros: ['VOICE', 'ANGER'],
    routes: [
      ['lfo1', 'lpfCutoff', 0.2], ['lfo5', 'lpfCutoff', 0.18], ['lfo2', 'hpfCutoff', 0.2], ['lfo5', 'lpfPeak', 0.2], ['lfo2', 'vco1Pw', 0.3],
      ['lfo3', 'vco1Level', -0.65], ['lfo3', 'vco2Level', 0.6], ['lfo3', 'lpfCutoff', 0.14], ['lfo3', 'hpfCutoff', 0.1],
      ['lfo4', 'lfo1.rate', 0.1818], ['lfo4', 'lfo3.rate', 0.0909], ['lfo4', 'lfo1.depth', -0.4], ['lfo4', 'hpfPeak', 0.2],
      ['modWheel', 'lfo1.rate', 0.2727], ['modWheel', 'lfo3.rate', 0.3636], ['modWheel', 'lfo2.rate', 0.25], ['modWheel', 'lfo5.rate', 0.25],
      ['macro1', 'lpfCutoff', 0.1], ['macro1', 'hpfCutoff', 0.1], ['macro2', 'lpfPeak', 0.1], ['macro2', 'hpfPeak', 0.12],
    ],
  }],
  ['ovxa', 'Glass Staircase', 'Pad', {
    about: ['The filter climbs eight steps while its character melts from dark to thin glass. Works best with wide, open chords.',
      'Filtr wspina się po ośmiu schodach, a jego charakter przechodzi od ciemnego do cienkiego szkła. Najlepiej na szerokich akordach.'],
    params: {
      revision: 'svf_12', panSpread: 0.35, unison: false, lfoOscAmt: 0, lfoFltAmt: 0, lfoPwmAmt: 0, osc1Pitch: 0, osc1Saw: true, osc1Pulse: false, osc2Pitch: 0, osc2Detune: 0.08,
      osc2Saw: false, osc2Pulse: true, pw: 0.35, osc2Sync: false, xmod: 0, noiseLevel: 0.02, cutoff: 0.3, resonance: 0.42, fltEnvAmt: 0.08, svfMorph: 0.05, svfBandpass: false, kbdTrack: true,
      fltAttack: 0.3, fltDecay: 0.6, fltSustain: 0.7, fltRelease: 0.6, ampAttack: 0.3, ampDecay: 0.5, ampSustain: 0.95, ampRelease: 0.6,
    },
    fx: { ...echo(0.26, 0.46), ...hall(0.32, 0.8) },
    lfos: [
      lfo('STAIRS', 'step8', beats(4)), lfo('MELT', 'tri', hz(0.08)), lfo('FOOTSTEP', 'expDecay', beats(0.5), { depth: 0.2 }), lfo('LANDING', 'square', beats(8)), lfo('GLINT', 'smoothRnd', hz(0.9)),
    ],
    macros: ['HEIGHT', 'GLASS'],
    routes: [
      ['lfo1', 'cutoff', 0.32], ['lfo1', 'lfo3.depth', 0.6], ['lfo2', 'svfMorph', 0.6], ['lfo2', 'lfo5.rate', 0.35], ['lfo3', 'cutoff', 0.18],
      ['lfo4', 'osc2Pitch', 7], ['lfo5', 'pw', 0.4], ['lfo5', 'panSpread', 0.6], ['lfo5', 'resonance', 0.3], ['lfo2', 'fx.delayFeedback', 0.25],
      ['macro1', 'cutoff', 0.14], ['macro2', 'svfMorph', 0.05], ['macro2', 'resonance', 0.2], ['modWheel', 'xmod', 0.3], ['modWheel', 'cutoff', 0.2],
    ],
  }],
  ['modelv', 'Bouncing Ball Bass', 'Bass', {
    about: ['Every note drops a rubber ball on the filter: big slow bounces that get shorter and faster until it rests.',
      'Każda nuta upuszcza na filtr gumową piłkę: duże, wolne odbicia, potem coraz krótsze i szybsze, aż stanie.'],
    params: {
      revision: 'rev1_discrete', osc1Range: '16', osc1Wave: 2, osc1On: true, osc1Vol: 0.85, osc2Range: '16', osc2Detune: 0.07, osc2Wave: 2, osc2On: true, osc2Vol: 0.6,
      osc3Range: '32', osc3Detune: -0.05, osc3Wave: 4, osc3On: true, osc3Vol: 0.6, osc3Control: true, oscModOn: false, filterModOn: false, noiseOn: false, cutoff: 0.2, emphasis: 0.35, contourAmt: 0.1,
      kbdCtrl1: true, kbdCtrl2: false, fltAttack: 0, fltDecay: 0.3, fltSustain: 0.3, ampAttack: 0.005, ampDecay: 0.5, ampSustain: 0.9, decaySwitch: true, glideOn: true, glide: 0.08,
    },
    fx: { ...echo(0.1, 0.25, 0.5954) },
    lfos: [lfo('BALL', 'tri', hz(1.6), { retrigger: true, depth: 0.08 }), lfo('FLOOR', 'smoothRnd', hz(0.5)), lfo('ROLL', 'sine', hz(0.2))],
    envs: [
      { name: 'ENERGY', attack: 0, decay: 0.93, sustain: 0, release: 0.4 },
      { name: 'GRAVITY', attack: 0.97, decay: 0.8, sustain: 1, release: 0.05 },
    ],
    macros: ['RUBBER', 'DROP'],
    routes: [
      ['env1', 'lfo1.depth', 0.9], ['env2', 'lfo1.rate', 0.4, 'exp'], ['lfo1', 'cutoff', 0.42], ['lfo1', 'emphasis', 0.25], ['lfo2', 'osc2Detune', 0.12], ['env1', 'osc3Vol', 0.3], ['lfo3', 'contourAmt', 0.2],
      ['lfo2', 'lfo1.rate', 0.08], ['velocity', 'lfo1.depth', 0.1], ['lfo1', 'fx.delayMix', 0.18],
      ['macro1', 'emphasis', 0.2], ['macro1', 'cutoff', 0.08], ['macro2', 'lfo1.rate', 0.15], ['macro2', 'env1.decay', 0.07], ['modWheel', 'cutoff', 0.35],
    ],
  }],
  ['strina', 'Orchestra On A Carousel', 'Strings & Choir', {
    about: ['Violins, horns, choir and cellos ride past you one after another while the carousel changes speed. Hold a wide chord.',
      'Skrzypce, rogi, chór i wiolonczele mijają Cię po kolei, a karuzela zmienia prędkość. Trzymaj szeroki akord.'],
    params: {
      contraLevel: 0.2, celloLevel: 0.12, violaLevel: 0.15, violinLevel: 0.08, trumpetLevel: 0, hornLevel: 0.05, choirLevel: 0.08, choirVowel: 0.15, bassLevel: 0.1, paraphonic: false,
      crescendo: 0.35, sustain: 0.7, brilliance: 0.42, vibRate: 0.4, vibDepth: 0.12, vibDelay: 0.3, ensembleMode: 'stereo', ensDepth: 0.6, ensRate: 0.35, stereoWidth: 0.7, phaserOn: true, phaserRate: 0.12, phaserDepth: 0.2,
    },
    fx: hall(0.34, 0.8),
    lfos: [
      lfo('VIOLINS', 'tri', hz(0.12)), lfo('HORNS', 'tri', hz(0.12), { phaseOffset: 0.25 }), lfo('CHOIR', 'tri', hz(0.12), { phaseOffset: 0.5 }), lfo('CELLOS', 'tri', hz(0.12), { phaseOffset: 0.75 }),
      lfo('MOTOR', 'sine', hz(0.05)), lfo('VOWEL', 'smoothRnd', hz(0.5)),
    ],
    macros: ['SPEED', 'LIGHTS'],
    routes: [
      ['lfo1', 'violinLevel', 0.75, 'exp'], ['lfo2', 'hornLevel', 0.7, 'exp'], ['lfo3', 'choirLevel', 0.85, 'exp'], ['lfo4', 'celloLevel', 0.75, 'exp'], ['lfo2', 'trumpetLevel', 0.3, 'exp'],
      ['lfo5', 'lfo1.rate', 0.25], ['lfo5', 'lfo2.rate', 0.25], ['lfo5', 'lfo3.rate', 0.25], ['lfo5', 'lfo4.rate', 0.25], ['lfo6', 'choirVowel', 0.75], ['lfo3', 'phaserDepth', 0.5], ['lfo1', 'brilliance', 0.25], ['lfo5', 'ensRate', 0.4],
      ['macro1', 'lfo1.rate', 0.12], ['macro1', 'lfo2.rate', 0.12], ['macro1', 'lfo3.rate', 0.12], ['macro1', 'lfo4.rate', 0.12], ['macro2', 'brilliance', 0.25], ['modWheel', 'phaserDepth', 0.5], ['modWheel', 'brilliance', 0.25],
    ],
  }],
  ['vuno106', 'Paper Lanterns', 'Pad', {
    about: ['A warm chorus pad with small lights inside: the filter picks out overtones of the chord like a hidden arpeggio, in a new rhythm every bar.',
      'Ciepły pad z chorusem i światełkami w środku: filtr wyławia alikwoty akordu jak ukryte arpeggio, co takt w innym rytmie.'],
    params: {
      revision: 'vuno106', range: '8', sawOn: true, pulseOn: true, subLevel: 0.35, noiseLevel: 0, pwmMode: 'man', pwmAmt: 0.2, lfoRate: 0.3, lfoDelay: 0, lfoPitchAmt: 0, lfoFilterAmt: 0, hpfMode: 1,
      cutoff: 0.3, resonance: 0.5, envAmt: 0.08, kbdTrack: 1, vcaMode: 'env', vcaLevel: 0.65, attack: 0.28, decay: 0.7, sustain: 0.9, release: 0.58, chorusMode: 2,
    },
    fx: { ...echo(0.24, 0.42, 0.5954), ...hall(0.3, 0.76) },
    lfos: [
      lfo('LANTERNS', 'sh', beats(0.5), { depth: 0.35 }), lfo('BAR', 'sh', beats(4)), lfo('WIND', 'smoothRnd', hz(0.3)), lfo('STEPS', 'step8', beats(4), { depth: 0.2 }),
    ],
    envs: [{ name: 'DUSK', attack: 0.75, decay: 0.9, sustain: 1, release: 0.6 }],
    macros: ['LIGHTS', 'RHYTHM'],
    routes: [
      ['lfo1', 'cutoff', 0.3], ['lfo4', 'cutoff', 0.22], ['lfo2', 'lfo1.rate', 0.1818], ['lfo2', 'lfo4.rate', 0.1818], ['lfo3', 'lfo1.depth', 0.45], ['lfo2', 'lfo4.depth', 0.6], ['env1', 'resonance', 0.18],
      ['lfo3', 'pwmAmt', 0.6], ['lfo3', 'subLevel', 0.25], ['lfo3', 'fx.delayFeedback', 0.2], ['lfo3', 'fx.reverbMix', 0.12],
      ['macro1', 'resonance', 0.12], ['macro1', 'lfo1.depth', 0.3], ['macro2', 'lfo1.rate', 0.1818], ['macro2', 'lfo4.rate', 0.2727], ['modWheel', 'cutoff', 0.3], ['modWheel', 'resonance', 0.08],
    ],
  }],
  ['shlol', 'Robot Learns To Speak', 'Lead', {
    about: ['Syllables of random length and vowel, like a machine trying out its first words. Slide between notes.',
      'Sylaby o losowej długości i samogłosce, jakby maszyna próbowała pierwszych słów. Ślizgaj się między nutami.'],
    params: {
      revision: 'stock_gray', range: '8', vcoMod: 0, pwmSource: 'man', pwmAmt: 0.2, tune: 0, portamento: 0.25, pulseLevel: 0.7, sawLevel: 0.6, subLevel: 0.25, subMode: '1oct', noiseLevel: 0,
      cutoff: 0.28, resonance: 0.62, envAmt: 0.12, modAmt: 0, kbdTrack: 0.4, vcaMode: 'env', attack: 0.02, decay: 0.4, sustain: 0.9, release: 0.25,
    },
    fx: { ...echo(0.18, 0.35), ...hall(0.16, 0.5, 'vrs_room') },
    lfos: [
      lfo('VOWEL', 'sh', beats(0.5)), lfo('JAW', 'euclid5', beats(2)), lfo('STUTTER', 'sh', beats(2)), lfo('TONGUE', 'smoothRnd', hz(3)), lfo('CONFIDENCE', 'sine', hz(0.08)),
    ],
    macros: ['ACCENT', 'THROAT'],
    routes: [
      ['lfo1', 'cutoff', 0.3], ['lfo2', 'cutoff', 0.2], ['lfo3', 'lfo1.rate', 0.1818], ['lfo3', 'lfo2.depth', -0.7], ['lfo4', 'pwmAmt', 0.6], ['lfo4', 'cutoff', 0.1], ['lfo5', 'resonance', 0.2], ['lfo5', 'lfo4.rate', 0.25],
      ['lfo3', 'tune', 0.12], ['lfo2', 'noiseLevel', 0.12], ['lfo1', 'subLevel', 0.35],
      ['macro1', 'resonance', 0.14], ['macro2', 'cutoff', 0.12], ['macro2', 'pwmAmt', 0.2], ['modWheel', 'cutoff', 0.3], ['modWheel', 'lfo4.rate', 0.2],
    ],
  }],
  ['vdsv', 'Kit With A Mind Of Its Own', 'Drum Kits', {
    about: ['Press PLAY. Four patterns follow each other while the drums keep changing size, material and place. No two bars match.',
      'Wciśnij PLAY. Cztery wzory grają po kolei, a bębny ciągle zmieniają rozmiar, materiał i miejsce. Żadne dwa takty nie są takie same.'],
    params: {
      revision: 'vdsv_1981', bpm: 118, shuffle: 0.08, masterVol: 0.75, bdPitch: 0.28, bdBend: 0.4, bdDecay: 0.36, bdTone: 0.5, bdBalance: 0.12, bdClick: 0.6,
      sdPitch: 0.4, sdBend: 0.1, sdDecay: 0.2, sdTone: 0.6, sdBalance: 0.55, sdClick: 0.5, ltPitch: 0.15, ltBend: 0.1, ltDecay: 0.35, ltTone: 0.5, ltBalance: 0.12, ltClick: 0.5,
      mtPitch: 0.3, mtBend: 0.1, mtDecay: 0.3, mtTone: 0.55, mtBalance: 0.12, mtClick: 0.5, htPitch: 0.45, htBend: 0.1, htDecay: 0.25, htTone: 0.6, htBalance: 0.15, htClick: 0.5,
      hhPitch: 0.5, hhBend: 0, hhDecay: 0.1, hhTone: 0.7, hhBalance: 0.45, hhClick: 0.35, cyPitch: 0.45, cyBend: 0, cyDecay: 0.5, cyTone: 0.75, cyBalance: 0.4, cyClick: 0.4,
    },
    fx: { ...echo(0.08, 0.3, 0.5954), ...hall(0.12, 0.4, 'vrs_room') },
    lfos: [
      lfo('SIZE', 'sh', beats(0.25)), lfo('STAIRS', 'step8', beats(1.5)), lfo('MATERIAL', 'smoothRnd', hz(0.7)), lfo('ROOM', 'euclid5', beats(4)), lfo('WHIM', 'sh', beats(4)), lfo('HATS', 'tri', beats(0.75)),
    ],
    macros: ['BEND', 'SPACE'],
    routes: [
      ['lfo2', 'ltPitch', 0.5], ['lfo2', 'mtPitch', 0.45], ['lfo1', 'htPitch', 0.5], ['lfo5', 'ltBend', 0.8], ['lfo5', 'htBend', -0.9], ['lfo3', 'sdBalance', 0.35], ['lfo3', 'sdPitch', 0.35], ['lfo1', 'sdDecay', 0.3, 'exp'],
      ['lfo6', 'hhDecay', 0.35, 'exp'], ['lfo3', 'hhPitch', 0.4], ['lfo5', 'lfo2.rate', 0.1818], ['lfo5', 'bdBend', 0.4], ['lfo4', 'fx.delayMix', 0.3], ['lfo4', 'fx.reverbMix', 0.25], ['lfo3', 'mtBalance', 0.5],
      ['macro1', 'ltBend', 0.4], ['macro1', 'mtBend', 0.6], ['macro1', 'sdBend', 0.5], ['macro2', 'fx.reverbMix', 0.12], ['macro2', 'fx.delayMix', 0.08], ['modWheel', 'fx.delayFeedback', 0.5], ['modWheel', 'htDecay', 0.4],
    ],
    // A is the groove, B moves the kick, C drops to half time, D is busy and ends in a tom run.
    extra: {
      drumPattern: MIND[0].drumPattern, drumAccents: MIND[0].drumAccents, patternChainEnabled: true,
      patternSlots: MIND.map((slot, i) => ({ label: 'ABCD'[i], populated: true, ...slot })),
    },
  }],
];

export function deepModPresets(): Record<string, SynthPreset[]> {
  const ranges = new Map<string, [number, number]>();
  for (const p of exportParamMapForVst().params)
    if (typeof p.min === 'number' && typeof p.max === 'number' && p.max > p.min) ranges.set(p.canonicalId, [p.min, p.max]);
  const out: Record<string, SynthPreset[]> = {};
  for (const [inst, name, category, patch] of PATCHES) (out[inst] ??= []).push(build(ranges, inst, name, category, patch));
  return out;
}
