// Ready-made EXT IN patches: EXT MOD (audio rate) and EXT FLW (the input's loudness moves knobs). Each one only needs a signal on EXT IN (DAW sidechain or VibeVolt Bridge);
// most play as a plain sound without it, the pedal patches stay silent. The name says what to feed in.
import type { PresetCategory, SynthPreset } from './presets.ts';

// [English, Polish], shown when hovering the preset.
const ABOUT: Record<string, [string, string]> = {
  'EXT Drum Pump Pad (feed drums)': ['Hold a chord while drums play on EXT IN: every hit pushes the pad up.', 'Trzymaj akord, gdy na EXT IN gra perkusja: każde uderzenie podbija pad.'],
  'EXT FLW Auto Wah Pad (feed drums)': ['The loudness of the drums opens the filter of a held chord.', 'Głośność perkusji otwiera filtr trzymanego akordu.'],
  'EXT Guitar Triggered Fifths (pick the strings)': ['Each pluck starts a fifth on C3 by itself. Set the pitch in EXT MOD, NOTE.', 'Każde szarpnięcie struny samo odpala kwintę od C3. Wysokość ustawisz w EXT MOD, NOTE.'],
  'EXT Ring Robot (feed voice)': ['Speak and hold a note: ring modulation makes the voice robotic.', 'Mów i trzymaj dźwięk: modulacja pierścieniowa robi z głosu robota.'],
  'EXT Metal Bass (feed guitar)': ['Guitar rings and bends the bass while you hold a key.', 'Gitara dzwoni i wygina bas, gdy trzymasz klawisz.'],
  'EXT FLW Playing Filter Bass (feed guitar)': ['The harder the guitar plays, the wider the bass filter opens.', 'Im mocniej gra gitara, tym szerzej otwiera się filtr basu.'],
  'EXT FM Modulators (feed anything)': ['The input bends the modulating operators, so the keys turn metallic with it.', 'Wejście wygina operatory modulujące, więc klawisze stają się metaliczne razem z nim.'],
  'EXT Thru-Zero Growl (feed bass)': ['Bass on EXT IN bends the main oscillator: a deep growl on a held note.', 'Bas na EXT IN wygina główny oscylator: głębokie warczenie na trzymanym dźwięku.'],
  'EXT Guitar Growl Pedal (no keys needed)': ['Works as a pedal: play the guitar, the synth tone plays by itself.', 'Działa jak kostka: grasz na gitarze, dźwięk syntezatora gra sam.'],
  'EXT Talking Lead (feed voice)': ['Voice shapes the loudness and colour of a held lead note.', 'Głos kształtuje głośność i barwę trzymanego dźwięku.'],
  'EXT Guitar Ring Pedal (no keys needed)': ['Ring modulator pedal for guitar. Silent until the strings sound.', 'Kostka z modulacją pierścieniową do gitary. Milczy, dopóki struny nie zagrają.'],
  'EXT FLW Guitar Swell Strings (no keys needed)': ['A string chord plays by itself and brightens as you dig in.', 'Akord smyczków gra sam i jaśnieje, gdy grasz mocniej.'],
  'EXT FLW Guitar Touch Brass (no keys needed)': ['A brass chord plays by itself, your picking opens it.', 'Akord dęciaków gra sam, a siła kostkowania go otwiera.'],
  'EXT Ringed Kit (feed synth or pad)': ['The input rings through every drum hit.', 'Wejście dzwoni przez każde uderzenie zestawu.'],
};

export function extModPresets(): Record<string, SynthPreset[]> {
  const p = (name: string, category: PresetCategory, params: Record<string, number | string | boolean>): SynthPreset =>
    ({ name, category, params });
  // EXT FLW: envelope 1 follows the input level and opens the target between min and max.
  const follow = (name: string, category: PresetCategory, params: Record<string, number | string | boolean>,
                  target: string, min: number, max: number): SynthPreset => ({
    name, category, params,
    modEnvs: [{ id: 1, name: 'EXT FLW', trigger: 'extFollow', attack: 0.02, decay: 0.2, sustain: 1.0, release: 0.25,
                depth: 1.0, sensitivity: 0.75, smoothing: 0.2 }],
    modRoutes: [{ source: 'env1' as never, target, min, max, depth: 1.0 }],
  });
  // Oscillator masks: bit 0 is the first oscillator.
  const out: Record<string, SynthPreset[]> = {
    vuno106: [
      p('EXT Drum Pump Pad (feed drums)', 'Pad', { extAm: 1.0, extModGain: 1.3, extModTone: 0.5, attack: 0.3, release: 0.6, sustain: 1.0 }),
      follow('EXT FLW Auto Wah Pad (feed drums)', 'Pad', { cutoff: 0.35, resonance: 0.65, sustain: 1.0, release: 0.5 }, 'vuno106.cutoff', 0.28, 0.9),
      p('EXT Guitar Triggered Fifths (pick the strings)', 'Pluck & Arp', { extTone: 2, extToneNote: 48, extToneChord: 2, sawOn: true, pulseOn: true, subLevel: 0.3, cutoff: 0.3, resonance: 0.35, envAmt: 0.6, attack: 0.0, decay: 0.4, sustain: 0.0, release: 0.3, chorusMode: 1, extRm: 0.3, extModGain: 1.0 }),
    ],
    modelv: [p('EXT Ring Robot (feed voice)', 'SFX & Perc', { extRm: 1.0, extRmOsc: 7, extModGain: 1.3 })],
    mvs20: [
      p('EXT Metal Bass (feed guitar)', 'Bass', { extRm: 0.6, extFm: 0.18, extFmOsc: 2, extModGain: 1.2, extModTone: 0.7 }),
      follow('EXT FLW Playing Filter Bass (feed guitar)', 'Bass', { lpfCutoff: 0.3 }, 'mvs20.lpfCutoff', 0.22, 0.85),
    ],
    xd7: [p('EXT FM Modulators (feed anything)', 'Keys & Bells', { extFm: 0.3, extFmOsc: 42, extModGain: 1.0, extModTone: 0.65 })],
    wc259: [
      p('EXT Thru-Zero Growl (feed bass)', 'Lead', { extFm: 0.45, extFmOsc: 2, extModGain: 1.0, extModTone: 0.6 }),
      p('EXT Guitar Growl Pedal (no keys needed)', 'SFX & Perc', { extTone: 1, extToneNote: 36, lpgOffset: 0.55, subLevel: 0, extRm: 1.0, extRmOsc: 3, extFm: 0.2, extFmOsc: 2, extModGain: 1.3, extModKeep: true }),
    ],
    carp2600: [
      p('EXT Talking Lead (feed voice)', 'Lead', { extAm: 0.7, extRm: 0.35, extFm: 0.12, extAmOsc: 7, extRmOsc: 1, extFmOsc: 2, extModGain: 1.3 }),
      p('EXT Guitar Ring Pedal (no keys needed)', 'SFX & Perc', { extTone: 1, extToneNote: 43, vco1Level: 0.7, vco2Level: 0.55, vco2Wave: 3, vco2Coarse: 0, vco2Fine: 0.08, vco3Level: 0.5, vco3Wave: 2, vco3Coarse: -12, vco3Fine: 0.0, vco3LfMode: false, cutoff: 0.64, resonance: 0.25, vcfAdsrAmt: 0.15, adsrAttack: 0.02, adsrDecay: 0.3, adsrSustain: 1.0, adsrRelease: 0.2, vcaSource: 'adsr', springMix: 0.12, masterVol: 0.95, extRm: 1.0, extRmOsc: 7, extModGain: 1.3, extModKeep: true }),
    ],
    // Guitar without free hands: a droning oscillator that only speaks when the strings do.
    vp8000: [follow('EXT FLW Guitar Swell Strings (no keys needed)', 'Strings & Choir', { extTone: 1, extToneNote: 45, extToneChord: 3, cutoff: 0.3 }, 'vp8000.cutoff', 0.25, 0.85)],
    ovxa: [follow('EXT FLW Guitar Touch Brass (no keys needed)', 'Brass & Poly', { extTone: 1, extToneNote: 48, extToneChord: 4, cutoff: 0.3 }, 'ovxa.cutoff', 0.2, 0.8)],
    d808: [p('EXT Ringed Kit (feed synth or pad)', 'Drum Kits', { extRm: 0.85, extModGain: 1.3 })],
  };
  for (const list of Object.values(out))
    for (const preset of list) [preset.description, preset.descriptionPl] = ABOUT[preset.name];
  return out;
}
