// Modular preset post-processing:
// 1) Normalizes orphan categories ('Brass' -> 'Brass & Poly') and populates 'Strings & Choir' & 'Pluck & Arp' cleanly.
// 2) Assigns musical, zero-regression ModWheel routes to all non-Init presets that lack one (sound at MW=0 is 100% preserved).
import { exportParamMapForVst } from './paramRegistry.ts';
import type { PresetCategory, PresetModRouteSpec, SynthPreset } from './presets.ts';

interface ParamRange {
  min: number;
  max: number;
  defaultNorm: number;
}

let cachedRanges: Map<string, ParamRange> | null = null;

export function getParamRanges(): Map<string, ParamRange> {
  if (cachedRanges) return cachedRanges;
  const map = new Map<string, ParamRange>();
  const exported = exportParamMapForVst();
  for (const p of exported.params) {
    if (p.scope !== 'instrument') continue;
    if (typeof p.min === 'number' && typeof p.max === 'number' && p.max > p.min) {
      map.set(p.canonicalId, {
        min: p.min,
        max: p.max,
        defaultNorm: typeof p.defaultNormalized === 'number' ? p.defaultNormalized : 0.5,
      });
    }
  }
  cachedRanges = map;
  return map;
}

const round3 = (n: number) => Math.round(n * 1000) / 1000;
const clamp01 = (n: number) => Math.max(0, Math.min(1, n));

interface MwCandidate {
  key: string;
  /** Positive delta in normalized [0..1] units (swaps to downward sweep if baseNorm > 0.80). */
  delta: number;
  /** If true, only sweep upward (e.g. vibrato / LFO / FM depth where base=0 should always rise). */
  upOnly?: boolean;
}

function buildMwRoute(
  instId: string,
  preset: SynthPreset,
  cand: MwCandidate,
  ranges: Map<string, ParamRange>,
): PresetModRouteSpec | null {
  const target = `${instId}.${cand.key}`;
  const range = ranges.get(target);
  if (!range) return null;

  const raw = preset.params?.[cand.key];
  let baseNorm: number;
  if (typeof raw === 'number' && Number.isFinite(raw)) {
    baseNorm = clamp01((raw - range.min) / (range.max - range.min));
  } else {
    baseNorm = clamp01(range.defaultNorm);
  }

  let sweepDown = false;
  if (!cand.upOnly && baseNorm > 0.78) {
    sweepDown = true;
  }

  const delta = Math.abs(cand.delta);
  let rMin: number;
  let rMax: number;
  let depth: number;

  if (sweepDown) {
    rMax = baseNorm;
    rMin = clamp01(baseNorm - delta);
    depth = -1;
  } else {
    rMin = baseNorm;
    rMax = clamp01(baseNorm + delta);
    depth = 1;
  }

  if (rMax - rMin < 0.04) {
    // Fallback: flip direction so ModWheel always produces a noticeable musical sweep
    if (!cand.upOnly && baseNorm >= 0.35) {
      rMax = baseNorm;
      rMin = clamp01(baseNorm - Math.max(0.20, delta));
      depth = -1;
    } else {
      rMin = baseNorm;
      rMax = clamp01(baseNorm + Math.max(0.20, delta));
      depth = 1;
    }
  }
  if (rMax - rMin < 0.03) return null;

  return {
    source: 'modWheel',
    target,
    min: round3(rMin),
    max: round3(rMax),
    depth,
  };
}

function pickMwCandidates(instId: string, preset: SynthPreset): MwCandidate[] {
  const cat = preset.category;
  const isLead = cat === 'Lead';
  const isPadOrStr = cat === 'Pad' || cat === 'Strings & Choir';
  const isBass = cat === 'Bass';

  switch (instId) {
    case 'modelv':
      return isLead
        ? [{ key: 'modMix', delta: 0.34, upOnly: true }, { key: 'cutoff', delta: 0.30 }]
        : [{ key: 'cutoff', delta: 0.36 }, { key: 'emphasis', delta: 0.22 }];
    case 'vp8000':
      return isLead
        ? [{ key: 'lfo1PitchAmt', delta: 0.24, upOnly: true }, { key: 'cutoff', delta: 0.32 }]
        : isPadOrStr
          ? [{ key: 'cutoff', delta: 0.34 }, { key: 'fltLfoAmt', delta: 0.26, upOnly: true }]
          : [{ key: 'cutoff', delta: 0.36 }, { key: 'resonance', delta: 0.22 }];
    case 'mvs20':
      return isLead
        ? [{ key: 'mgPitchAmt', delta: 0.24, upOnly: true }, { key: 'lpfCutoff', delta: 0.34 }]
        : [{ key: 'lpfCutoff', delta: 0.38 }, { key: 'mgFilterAmt', delta: 0.28, upOnly: true }];
    case 'profit5':
      return isLead
        ? [{ key: 'lfoInitialAmt', delta: 0.28, upOnly: true }, { key: 'cutoff', delta: 0.32 }]
        : [{ key: 'cutoff', delta: 0.36 }, { key: 'resonance', delta: 0.22 }];
    case 'vuno106':
      return isLead
        ? [{ key: 'lfoPitchAmt', delta: 0.22, upOnly: true }, { key: 'cutoff', delta: 0.32 }]
        : isPadOrStr
          ? [{ key: 'cutoff', delta: 0.34 }, { key: 'lfoFilterAmt', delta: 0.28, upOnly: true }]
          : [{ key: 'cutoff', delta: 0.36 }, { key: 'pwmAmt', delta: 0.28 }];
    case 'ovxa':
      return isLead
        ? [{ key: 'lfoOscAmt', delta: 0.22, upOnly: true }, { key: 'cutoff', delta: 0.32 }]
        : [{ key: 'cutoff', delta: 0.36 }, { key: 'lfoFltAmt', delta: 0.26, upOnly: true }];
    case 'shlol':
      return isLead
        ? [{ key: 'vcoMod', delta: 0.22, upOnly: true }, { key: 'cutoff', delta: 0.34 }]
        : isBass
          ? [{ key: 'cutoff', delta: 0.38 }, { key: 'resonance', delta: 0.22 }]
          : [{ key: 'cutoff', delta: 0.36 }, { key: 'modAmt', delta: 0.26, upOnly: true }];
    case 'xd7':
      if (isPadOrStr || /organ|accordion|choir|string|flute/i.test(preset.name)) {
        return [{ key: 'lfoPmd', delta: 0.28, upOnly: true }, { key: 'lfoAmd', delta: 0.24, upOnly: true }];
      }
      return [{ key: 'lfoPmd', delta: 0.26, upOnly: true }, { key: 'op2.level', delta: 0.22 }];
    case 'carp2600':
      return isLead
        ? [{ key: 'vco2FmAmt', delta: 0.26, upOnly: true }, { key: 'cutoff', delta: 0.34 }]
        : [{ key: 'cutoff', delta: 0.38 }, { key: 'shFilterMod', delta: 0.24, upOnly: true }];
    case 'xpanda':
      return isPadOrStr
        ? [{ key: 'cutoff', delta: 0.32 }, { key: 'fmAmt', delta: 0.20, upOnly: true }]
        : [{ key: 'cutoff', delta: 0.36 }, { key: 'resonance', delta: 0.22 }];
    case 'strina':
      return preset.params?.phaserOn
        ? [{ key: 'brilliance', delta: 0.34 }, { key: 'phaserDepth', delta: 0.30 }]
        : [{ key: 'brilliance', delta: 0.34 }, { key: 'vibDepth', delta: 0.28, upOnly: true }];
    case 'v303':
      return [{ key: 'cutoff', delta: 0.42 }, { key: 'resonance', delta: 0.24 }];
    case 'wc259':
      // FM INDEX only keeps the pitch while the modulator follows the key; otherwise it bends the note.
      return [{ key: 'foldTimbre', delta: 0.36 }, { key: (preset.params?.modMode ?? 'track') === 'track' ? 'fmIndex' : 'modToFold', delta: 0.24, upOnly: true }];
    case 'd808':
      return [{ key: 'sdSnappy', delta: 0.36 }, { key: 'ohDecay', delta: 0.34 }];
    case 'd909':
      return [{ key: 'ohDecay', delta: 0.36 }, { key: 'sdTone', delta: 0.32 }];
    case 'leandrum':
      return [{ key: 'hiHatDecay', delta: 0.38 }, { key: 'tuneSnare', delta: 0.24 }];
    case 'vdsv':
      return [{ key: 'sdTone', delta: 0.34 }, { key: 'bdTone', delta: 0.30 }];
    default:
      return [];
  }
}

function recategorizePreset(instId: string, preset: SynthPreset): PresetCategory {
  const cat = preset.category;
  if (cat === 'Init' || cat === 'Drum Kits' || cat === 'Workshop' || cat === 'User') {
    return cat;
  }

  // 1. Merge redundant single-item 'Brass' into 'Brass & Poly'
  if (cat === 'Brass') {
    return 'Brass & Poly';
  }

  // 2. Promote genuine Strings & Choir pads (and Strina string/choir presets) into 'Strings & Choir'
  const isStringsOrChoirName =
    /string|choir|cello|violin|viola|strina|vocal|vox|orchestr/i.test(preset.name);
  if (
    cat === 'Pad' &&
    (instId === 'strina' || isStringsOrChoirName) &&
    !/brass|horn|stab/i.test(preset.name)
  ) {
    return 'Strings & Choir';
  }

  // 3. Promote pure Pluck / Harp / Koto / Kalimba patches (excluding sequenced/arped patterns and basses) into 'Pluck & Arp'
  const isPurePluckName =
    /pluck|harp|koto|kalimba|pizz|sitar|zither/i.test(preset.name) &&
    !/arp|seq|sequence|bass|lead|solo|guitar|harpsichord/i.test(preset.name);
  if (isPurePluckName && (cat === 'Keys & Bells' || cat === 'Arp & Seq' || cat === 'Pluck & Arp')) {
    return 'Pluck & Arp';
  }

  return cat;
}

export function applyPresetPolish(bank: Record<string, SynthPreset[]>): void {
  const ranges = getParamRanges();

  for (const [instId, list] of Object.entries(bank)) {
    for (const preset of list) {
      // 1. Sort & normalize categories
      preset.category = recategorizePreset(instId, preset);

      // 2. Sanitize any pre-existing modRoutes with inverted min/max or out-of-[0,1] bounds
      if (Array.isArray(preset.modRoutes)) {
        for (const r of preset.modRoutes) {
          if (typeof r.min === 'number' && typeof r.max === 'number') {
            if (r.min > r.max) {
              const tmp = r.min;
              r.min = r.max;
              r.max = tmp;
              if (!r.bipolar && r.depth > 0) r.depth = -r.depth;
            }
            r.min = round3(clamp01(r.min));
            r.max = round3(clamp01(r.max));
          }
        }
      }

      // 3. Ensure non-Init presets respond expressively to ModWheel
      if (preset.name === 'INIT' || preset.category === 'Init') continue;
      const existing = preset.modRoutes ?? [];
      if (existing.some((r) => r.source === 'modWheel')) continue;

      const candidates = pickMwCandidates(instId, preset);
      const added: PresetModRouteSpec[] = [];
      for (const cand of candidates) {
        const route = buildMwRoute(instId, preset, cand, ranges);
        if (route) added.push(route);
      }
      if (added.length > 0) {
        preset.modRoutes = [...existing, ...added];
      }
    }
  }
}
