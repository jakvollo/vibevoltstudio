// Moves each factory preset's VOLUME by the measured correction so presets sit at a similar loudness.
import type { SynthPreset } from './presets.ts';
import { PRESET_LEVEL_DB } from './presetLevelsData.ts';

// The VOLUME knob's taper, same as masterVolNormToDb in vst3/src/dsp/DspCommon.h.
export const volumeToDb = (n: number) => (n >= 0.65 ? ((n - 0.65) / 0.35) * 6 : 60 * (Math.pow(n / 0.65, 0.55) - 1));
export const dbToVolume = (db: number) => (db >= 0 ? 0.65 + (Math.min(db, 6) / 6) * 0.35 : 0.65 * Math.pow(db / 60 + 1, 1 / 0.55));

export function applyPresetLevels(bank: Record<string, SynthPreset[]>): void {
  for (const [inst, list] of Object.entries(bank)) {
    const key = inst === 'vuno106' ? 'vcaLevel' : 'masterVol';
    const scale = inst === 'vdsv' ? 1.5 : 1;
    for (const preset of list) {
      const db = PRESET_LEVEL_DB[inst]?.[preset.name];
      if (db === undefined) continue;
      const now = Number(preset.params[key] ?? 0.65 * scale) / scale;
      preset.params[key] = Math.round(dbToVolume(volumeToDb(now) + db) * scale * 1000) / 1000;
    }
  }
}
