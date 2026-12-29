// Two playable macros for every factory preset that ships with fewer. The middle of a macro is the preset as it was;
// down and up move away from it by the same amount. Hand-made macros are left alone.
import type { PresetModRouteSpec, SynthPreset } from './presets.ts';
import { getParamRanges } from './presetsPolish.ts';

type Move = [key: string, reach: number]; // reach: how far each side goes, as a share of the knob's travel
type MacroSet = [name: string, ...moves: Move[]];
interface Kit { tone: MacroSet; length: MacroSet; swell?: MacroSet; bite?: MacroSet }

const KITS: Record<string, Kit> = {
  modelv: {
    tone: ['TONE', ['cutoff', 0.22]],
    length: ['LENGTH', ['fltDecay', 0.25], ['ampDecay', 0.28]],
    swell: ['SWELL', ['ampAttack', 0.3], ['fltAttack', 0.25]],
    bite: ['BITE', ['emphasis', 0.3], ['contourAmt', 0.25]],
  },
  vp8000: {
    tone: ['TONE', ['cutoff', 0.24]],
    length: ['LENGTH', ['fltDecay', 0.22], ['ampDecay', 0.25], ['ampRelease', 0.2]],
    swell: ['SWELL', ['ampAttack', 0.3], ['ampRelease', 0.2]],
    bite: ['BITE', ['resonance', 0.3], ['fltEnvAmt', 0.12]],
  },
  mvs20: {
    tone: ['TONE', ['lpfCutoff', 0.22]],
    length: ['LENGTH', ['eg2Decay', 0.28], ['eg2Release', 0.2]],
    swell: ['SWELL', ['eg2Attack', 0.3], ['eg2Release', 0.2]],
    bite: ['BITE', ['lpfPeak', 0.3], ['eg2FilterAmt', 0.2]],
  },
  profit5: {
    tone: ['TONE', ['cutoff', 0.24]],
    length: ['LENGTH', ['fltDecay', 0.22], ['ampDecay', 0.25], ['ampRelease', 0.2]],
    swell: ['SWELL', ['ampAttack', 0.3], ['ampRelease', 0.2]],
    bite: ['BITE', ['resonance', 0.3], ['fltEnvAmt', 0.22]],
  },
  vuno106: {
    tone: ['TONE', ['cutoff', 0.22]],
    length: ['LENGTH', ['decay', 0.28], ['release', 0.2]],
    swell: ['SWELL', ['attack', 0.3], ['release', 0.2]],
    bite: ['BITE', ['resonance', 0.3], ['envAmt', 0.22]],
  },
  ovxa: {
    tone: ['TONE', ['cutoff', 0.24]],
    length: ['LENGTH', ['fltDecay', 0.22], ['ampDecay', 0.25], ['ampRelease', 0.2]],
    swell: ['SWELL', ['ampAttack', 0.3], ['ampRelease', 0.2]],
    bite: ['BITE', ['resonance', 0.3], ['fltEnvAmt', 0.22]],
  },
  shlol: {
    tone: ['TONE', ['cutoff', 0.22]],
    length: ['LENGTH', ['decay', 0.28], ['release', 0.2]],
    swell: ['SWELL', ['attack', 0.3], ['release', 0.2]],
    bite: ['BITE', ['resonance', 0.3], ['envAmt', 0.22]],
  },
  carp2600: {
    tone: ['TONE', ['cutoff', 0.24]],
    length: ['LENGTH', ['adsrDecay', 0.28], ['adsrRelease', 0.2], ['arRelease', 0.2]],
    swell: ['SWELL', ['adsrAttack', 0.3], ['arAttack', 0.3], ['adsrRelease', 0.2]],
    bite: ['BITE', ['resonance', 0.3], ['vcfAdsrAmt', 0.22]],
  },
  xpanda: {
    tone: ['TONE', ['cutoff', 0.24]],
    length: ['LENGTH', ['env1Decay', 0.22], ['env2Decay', 0.25], ['env2Release', 0.2]],
    swell: ['SWELL', ['env2Attack', 0.3], ['env2Release', 0.2]],
    bite: ['BITE', ['resonance', 0.3], ['fltEnvAmt', 0.2]],
  },
  strina: {
    tone: ['TONE', ['brilliance', 0.3]],
    length: ['LENGTH', ['sustain', 0.35]],
    swell: ['SWELL', ['crescendo', 0.35], ['sustain', 0.25]],
    bite: ['ENSEMBLE', ['ensDepth', 0.4], ['vibDepth', 0.2]],
  },
  wc259: {
    tone: ['TIMBRE', ['foldTimbre', 0.25]],
    length: ['LENGTH', ['lpgDecay', 0.28], ['f1Decay', 0.2]],
    swell: ['SWELL', ['f1Attack', 0.3], ['f1Decay', 0.2]],
    bite: ['METAL', ['fmIndex', 0.25], ['foldSymmetry', 0.2]],
  },
  v303: {
    tone: ['TONE', ['cutoff', 0.24]],
    length: ['ACID', ['resonance', 0.25], ['envMod', 0.3], ['accent', 0.25]],
  },
  d808: {
    tone: ['SNAP', ['sdSnappy', 0.35], ['bdTone', 0.35], ['sdTone', 0.3]],
    length: ['LENGTH', ['bdDecay', 0.3], ['ohDecay', 0.3], ['ltDecay', 0.25], ['mtDecay', 0.25], ['htDecay', 0.25]],
  },
  d909: {
    tone: ['SNAP', ['bdAttack', 0.35], ['sdSnappy', 0.35], ['sdTone', 0.3]],
    length: ['LENGTH', ['bdDecay', 0.3], ['chDecay', 0.25], ['ohDecay', 0.3], ['ltDecay', 0.25], ['mtDecay', 0.25], ['htDecay', 0.25]],
  },
  leandrum: {
    tone: ['TUNE', ['tuneBass', 0.3], ['tuneSnare', 0.3], ['tuneTom', 0.3], ['tuneConga', 0.3]],
    length: ['HATS', ['hiHatDecay', 0.4]],
  },
  vdsv: {
    tone: ['SNAP', ['bdClick', 0.35], ['sdClick', 0.35], ['sdTone', 0.3], ['sdBalance', 0.25]],
    length: ['LENGTH', ['bdDecay', 0.25], ['sdDecay', 0.25], ['ltDecay', 0.25], ['mtDecay', 0.25], ['htDecay', 0.25]],
  },
};

// Operators heard directly in each FM algorithm (bit 0 = operator 1); the others shape the timbre.
const XD7_CARRIERS = [
  0x05, 0x05, 0x09, 0x09, 0x15, 0x15, 0x05, 0x05, 0x05, 0x09, 0x09, 0x05, 0x05, 0x05, 0x05, 0x01,
  0x01, 0x01, 0x19, 0x0b, 0x1b, 0x1d, 0x1b, 0x1f, 0x1f, 0x0b, 0x0b, 0x25, 0x17, 0x27, 0x1f, 0x3f,
];

function xd7Kit(preset: SynthPreset): Kit {
  const carriers = XD7_CARRIERS[Math.min(31, Math.max(0, Number(preset.params.algorithm ?? 5) - 1))];
  const ops = [1, 2, 3, 4, 5, 6].filter((n) => preset.params[`op${n}.on`] !== false && Number(preset.params[`op${n}.level`] ?? 99) > 0);
  const heard = ops.filter((n) => carriers & (1 << (n - 1)));
  const shaping = ops.filter((n) => !heard.includes(n));
  const slower = (reach: number): Move[] => heard.flatMap((n): Move[] => [[`op${n}.r2`, -reach], [`op${n}.r3`, -reach], [`op${n}.r4`, -reach * 0.7]]);
  return {
    // An algorithm of carriers only has no modulators: tilt the upper operators instead.
    tone: ['TONE', ...(shaping.length ? shaping : heard.slice(1)).map((n): Move => [`op${n}.level`, shaping.length ? 0.16 : 0.08])],
    length: ['LENGTH', ...slower(0.12)],
    swell: ['MOTION', ['lfoAmd', 0.2], ['lfoPmd', 0.05]],
    bite: ['BITE', ...shaping.flatMap((n): Move[] => [[`op${n}.l2`, 0.2], [`op${n}.l3`, 0.25]])],
  };
}

const strinaVoices: MacroSet = ['VOWEL', ['choirVowel', 0.35], ['brilliance', 0.25]];

function pick(preset: SynthPreset, kit: Kit): MacroSet[] {
  const cat = preset.category;
  const second = cat === 'Pad' || cat === 'Strings & Choir' ? kit.swell
    : cat === 'Lead' || cat === 'Brass & Poly' ? kit.bite
    : kit.length;
  return [kit.tone, second ?? kit.length, kit.length, kit.bite ?? kit.length];
}

export function applyPresetMacros(bank: Record<string, SynthPreset[]>): void {
  const ranges = getParamRanges();
  const round3 = (n: number) => Math.round(n * 1000) / 1000;
  for (const [inst, list] of Object.entries(bank)) {
    for (const preset of list) {
      if (preset.category === 'Init' || preset.category === 'Workshop') continue;
      const base = inst === 'xd7' ? xd7Kit(preset) : KITS[inst];
      if (!base) continue;
      const kit = inst === 'strina' && Number(preset.params.choirLevel ?? 0) > 0.3 ? { ...base, tone: strinaVoices } : base;
      const routes: PresetModRouteSpec[] = [...(preset.modRoutes ?? [])];
      const used = new Set(routes.map((r) => /^macro(\d+)$/.exec(r.source)?.[1]).filter(Boolean).map(Number));
      const macros = (preset.macros ?? []).filter((m) => used.has(m.id));
      for (const [name, ...moves] of pick(preset, kit)) {
        if (used.size >= 2) break;
        const live = moves.filter(([key, reach]) => reach !== 0 && ranges.has(`${inst}.${key}`));
        const taken = routes.some((r) => r.source.startsWith('macro') && r.target === `${inst}.${live[0]?.[0]}`);
        if (!live.length || taken || macros.some((m) => m.name === name)) continue;
        const id = used.has(1) ? 2 : 1;
        used.add(id);
        macros.push({ id, name, value: 0.5, visible: true, enabled: true });
        for (const [key, reach] of live) {
          const target = `${inst}.${key}`;
          const range = ranges.get(target)!;
          const raw = preset.params[key];
          const base = typeof raw === 'number' ? (raw - range.min) / (range.max - range.min) : range.defaultNorm;
          // Stay clear of zero: a decay or cutoff at its very bottom would silence the preset.
          const width = Math.min(Math.abs(reach), /attack/i.test(key) ? 1 : Math.max(0.06, base * 0.6)) * 2; // the move is always width / 2 each way, so keep it whole near the ends
          const from = Math.min(Math.max(0, base - width / 2), 1 - width);
          routes.push({ source: `macro${id}` as PresetModRouteSpec['source'], target,
            min: round3(from), max: round3(from + width), depth: Math.sign(reach), bipolar: true });
        }
      }
      if (!macros.length) continue;
      preset.macros = macros.sort((a, b) => a.id - b.id);
      preset.modRoutes = routes;
    }
  }
}
