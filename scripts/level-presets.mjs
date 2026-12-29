// Evens out factory preset loudness from a measurement. Run it again on a fresh measurement to refine; corrections add up.
//   vibevolt-preset-levels presets > levels.csv
//   node --experimental-strip-types scripts/level-presets.mjs levels.csv
//   then regenerate the presets (generate-native-assets.mjs, sync-presets.mjs)
import { readFileSync, writeFileSync } from 'node:fs';
import { SYNTH_PRESETS } from '../src/state/presets.ts';
import { toVoltPresetFile } from '../src/state/presetFiles.ts';
import { PRESET_LEVEL_DB } from '../src/state/presetLevelsData.ts';

const MIDDLE = -25; // LUFS of one C3, loudest 100 ms; every synth moves half way towards it
const DRUMS = new Set(['d808', 'd909', 'leandrum', 'vdsv']);
const measured = new Map();
for (const line of readFileSync(process.argv[2], 'utf8').trim().split(/\r?\n/)) {
  const [inst, file, , , peak, lufs] = line.split(',');
  measured.set(file, { inst, peak: Number(peak), lufs: Number(lufs) });
}
const out = {};
let changed = 0;
for (const [inst, list] of Object.entries(SYNTH_PRESETS)) {
  const rows = list.map((preset, index) => {
    const name = toVoltPresetFile(inst, preset, { index }).filename;
    return { preset, m: measured.get(name.startsWith(`${inst}_`) ? name : `${inst}_${name}`) };
  });
  const usable = rows.filter(({ preset, m }) => m && m.lufs > -70 && preset.category !== 'Init' && !preset.name.startsWith('EXT '));
  const sorted = usable.map(({ m }) => m.lufs).sort((a, b) => a - b);
  // Corrections already applied must not drag the target along with them.
  const before = usable.map(({ preset, m }) => m.lufs - (PRESET_LEVEL_DB[inst]?.[preset.name] ?? 0)).sort((a, b) => a - b);
  const median = before[before.length >> 1] ?? sorted[sorted.length >> 1];
  const target = DRUMS.has(inst) ? median : (median + MIDDLE) / 2;
  out[inst] = { ...(PRESET_LEVEL_DB[inst] ?? {}) };
  for (const { preset, m } of usable) {
    const goal = target - (preset.category === 'Pad' || preset.category === 'Strings & Choir' ? 1.5 : 0); // played as chords
    const miss = goal - m.lufs;
    if (Math.abs(miss) < 1.5) continue;
    let step = Math.sign(miss) * (Math.abs(miss) - 1) * 0.9;
    if (preset.channelFx?.driveEnabled || preset.channelFx?.compEnabled) step *= 0.6; // VOLUME feeds the channel effects
    step = Math.min(step, Math.max(0, -7 - m.peak));
    const total = Math.min(6, Math.max(-9, (out[inst][preset.name] ?? 0) + step));
    out[inst][preset.name] = Math.round(total * 10) / 10;
    changed++;
  }
}
const text = Object.entries(out).filter(([, v]) => Object.keys(v).length)
  .map(([inst, v]) => `  ${inst}: {\n${Object.entries(v).map(([n, db]) => `    ${JSON.stringify(n)}: ${db},`).join('\n')}\n  },`).join('\n');
writeFileSync('src/state/presetLevelsData.ts',
  `// Written by scripts/level-presets.mjs: loudness correction in dB for each factory preset.\nexport const PRESET_LEVEL_DB: Record<string, Record<string, number>> = {\n${text}\n};\n`);
console.log(`${changed} corrections`);
