// Sounds in the spirit of well-known records: a second, closer pass over the older ones and a few new ones.
// Names are playful on purpose. The patches contain no melodies.
import type { PresetCategory, SynthPreset } from './presets.ts';

type Params = Record<string, number | string | boolean>;

interface Rework {
  params: Params;
  fx?: Params;
  about: [string, string];
}

const room = (model: string, mix: number, decay: number, size = 0.6): Params =>
  ({ reverbEnabled: true, reverbModel: model, reverbMix: mix, reverbDecay: decay, reverbSize: size });
// `time` is the knob position of a synced division.
const echo = (model: string, time: number, mix: number, feedback: number): Params =>
  ({ delayEnabled: true, delayModel: model, delayLink: true, delayTimeLSync: true, delayTimeRSync: true,
    delayTimeL: time, delayTimeR: time, delayMix: mix, delayFeedback: feedback });
const NOTE = { d16: 0.2761, d8: 0.5954, d8dot: 0.8082, d4: 0.9146 };
const mod = (mode: string, mix: number, depth: number, rate = 0.28): Params =>
  ({ modEnabled: true, modMode: mode, modMix: mix, modDepth: depth, modRate: rate });

const REWORKS: Record<string, Record<string, Rework>> = {
  ovxa: {
    // Two almost equal saws, filter nearly open and an instant organ-like envelope. The width comes from the
    // spread of the voices and a trace of chorus, not from a wide detune.
    'Vump! 1984 OV Brass': {
      params: {
        osc2Detune: 0.055, cutoff: 0.84, resonance: 0.14, fltEnvAmt: 0.07, panSpread: 0.42, lfoOscAmt: 0,
        fltAttack: 0, fltDecay: 0.3, fltSustain: 0.7, fltRelease: 0.24,
        ampAttack: 0.02, ampDecay: 0.3, ampSustain: 0.94, ampRelease: 0.22,
      },
      fx: { ...mod('dimension_v', 0.22, 0.4), ...room('hall_224', 0.2, 0.26, 0.55) },
      about: ['Bright eighties arena brass. Play full triads over a held bass note.', 'Jasne areny lat 80. Graj pełne trójdźwięki nad trzymanym basem.'],
    },
  },
  profit5: {
    'Blade Brass Lead': {
      params: {
        oscBFreq: 0, oscBFine: 0.045, cutoff: 0.33, resonance: 0.2, fltEnvAmt: 0.52, kbdTrack: true,
        fltAttack: 0.3, fltDecay: 0.52, fltSustain: 0.46, fltRelease: 0.5,
        ampAttack: 0.16, ampDecay: 0.45, ampSustain: 0.85, ampRelease: 0.46, glide: 0.1,
      },
      fx: { ...mod('dimension_v', 0.3, 0.45), reverbEnabled: true, reverbModel: 'hall_224', reverbSize: 0.88, reverbDecay: 0.62, reverbMix: 0.42 },
      about: ['Slow swelling brass over a rainy city. Long single notes, mod wheel for more light.', 'Powoli wzbierający dęciak nad deszczowym miastem. Długie pojedyncze nuty, mod wheel rozjaśnia.'],
    },
    '80s Cinema Noir Arpeggio': {
      params: { oscBFine: 0.035, resonance: 0.4, cutoff: 0.3, ampRelease: 0.26 },
      fx: { ...mod('chorus', 0.3, 0.4, 0.2), ...echo('space_vibe_201', NOTE.d8dot, 0.2, 0.34) },
      about: ['Dark plucked sequence. Run eighth notes up and down a major seventh chord.', 'Ciemna, szarpana sekwencja. Graj ósemki w górę i w dół akordu z wielką septymą.'],
    },
  },
  modelv: {
    'G-Funk Worm Whistle': {
      params: { osc1Wave: 2, osc2Wave: 0, osc2Detune: 0.02, osc2Vol: 0.6, cutoff: 0.5, emphasis: 0.2, contourAmt: 0.1, glide: 0.36 },
      fx: { ...echo('digital', NOTE.d8, 0.12, 0.2), ...room('plate_140', 0.12, 0.25) },
      about: ['High gliding west coast whine. Play legato in the top octaves.', 'Wysoki, ślizgający się lead z zachodniego wybrzeża. Graj legato w górnych oktawach.'],
    },
  },
  strina: {
    'Oxygene Space Phaser Strings': {
      params: { phaserRate: 0.14, phaserDepth: 0.9, crescendo: 0.42, sustain: 0.72 },
      fx: { ...echo('space_vibe_201', NOTE.d4, 0.18, 0.42), ...room('hall_224', 0.2, 0.45, 0.75) },
      about: ['Phased string machine drifting in space. Hold wide minor chords.', 'Smyczki przez phaser, dryfujące w kosmosie. Trzymaj szerokie akordy molowe.'],
    },
    // Their bass fader sat a hair above the two raised stops, which now would add a trace of 16'.
    'Ethereal Vocal Ooh Pad': { params: { bassLevel: 0.18 }, about: ['', ''] },
    'Disco Octave Violin Section': { params: { bassLevel: 0.18 }, about: ['', ''] },
  },
};

export function reworkIconicPresets(bank: Record<string, SynthPreset[]>): void {
  for (const [inst, list] of Object.entries(REWORKS))
    for (const [name, r] of Object.entries(list)) {
      const p = bank[inst]?.find((x) => x.name === name);
      if (!p) throw new Error(`iconic preset not found: ${inst} / ${name}`);
      p.params = { ...p.params, ...r.params };
      if (r.fx) p.channelFx = { ...p.channelFx, ...r.fx };
      if (r.about[0]) [p.description, p.descriptionPl] = r.about;
      // A hand-made macro keeps its reach, centred on the new value.
      if (name.startsWith('Vump!')) {
        p.modRoutes = [
          { source: 'macro1', target: 'ovxa.cutoff', min: 0.68, max: 1, depth: 1, bipolar: true },
          { source: 'macro1', target: 'ovxa.osc2Detune', min: 0.5, max: 0.6, depth: 1, bipolar: true },
        ];
      }
    }
}

const one = (name: string, category: PresetCategory, about: [string, string], params: Params, channelFx: Params): SynthPreset =>
  ({ name, category, description: about[0], descriptionPl: about[1], params, channelFx });

export const ICONIC_PRESETS: Record<string, SynthPreset[]> = {
  ovxa: [
    one('Tom Lawyer Growl', 'Lead',
      ['One low note: the filter opens wide and slowly growls shut.', 'Jedna niska nuta: filtr otwiera się szeroko i powoli, z warczeniem, się zamyka.'],
      {
        revision: 'ovxa_24', osc1Pitch: -12, osc1Saw: true, osc1Pulse: false, osc2Pitch: -12, osc2Saw: true, osc2Pulse: false, osc2Detune: 0.06,
        cutoff: 0.26, resonance: 0.62, fltEnvAmt: 0.86, kbdTrack: false, panSpread: 0.3,
        fltAttack: 0.05, fltDecay: 0.72, fltSustain: 0.04, fltRelease: 0.6,
        ampAttack: 0.01, ampDecay: 0.5, ampSustain: 0.95, ampRelease: 0.42,
        unison: true, unisonMode: 'mono', unisonDetune: 0.18, masterVol: 0.65,
      },
      room('hall_224', 0.16, 0.3)),
    one('Axle Off Lead', 'Lead',
      ['Clean, cheeky eighties cop-movie lead. Short staccato notes.', 'Czysty, zaczepny lead z policyjnej komedii lat 80. Krótkie staccato.'],
      {
        revision: 'ovxa_12', osc1Pitch: 0, osc1Saw: true, osc1Pulse: false, osc2Pitch: 0, osc2Saw: true, osc2Pulse: false, osc2Detune: 0.07,
        cutoff: 0.72, resonance: 0.12, fltEnvAmt: 0.22, kbdTrack: true, panSpread: 0.2,
        fltAttack: 0, fltDecay: 0.34, fltSustain: 0.4, fltRelease: 0.24,
        ampAttack: 0.01, ampDecay: 0.36, ampSustain: 0.72, ampRelease: 0.2, unison: false, masterVol: 0.65,
      },
      { ...echo('digital', NOTE.d8, 0.16, 0.22), ...room('plate_140', 0.14, 0.24) }),
  ],
  modelv: [
    one('Glue Monday Bass', 'Bass',
      ['Dry sequenced dance bass. Straight sixteenths in octaves.', 'Suchy, sekwencjonowany bas taneczny. Równe szesnastki w oktawach.'],
      {
        revision: 'rev2_ua726', osc1Range: '16', osc1Wave: 3, osc1On: true, osc1Vol: 0.9,
        osc2Range: '8', osc2Detune: 0.05, osc2Wave: 2, osc2On: true, osc2Vol: 0.5, osc3On: false,
        cutoff: 0.34, emphasis: 0.3, contourAmt: 0.52, glideOn: false,
        fltAttack: 0, fltDecay: 0.29, fltSustain: 0.04, ampAttack: 0, ampDecay: 0.3, ampSustain: 0.05, decaySwitch: false, masterVol: 0.65,
      },
      mod('chorus', 0.2, 0.3, 0.2)),
    one('Filler Bass', 'Bass',
      ['Round walking bass from a horror dance video. Play it low and even.', 'Okrągły, kroczący bas z tanecznego horroru. Graj nisko i równo.'],
      {
        revision: 'rev2_ua726', osc1Range: '16', osc1Wave: 2, osc1On: true, osc1Vol: 0.88,
        osc2Range: '16', osc2Detune: 0.06, osc2Wave: 3, osc2On: true, osc2Vol: 0.72, osc3On: false,
        cutoff: 0.3, emphasis: 0.22, contourAmt: 0.42, glideOn: false,
        fltAttack: 0, fltDecay: 0.33, fltSustain: 0.22, ampAttack: 0, ampDecay: 0.4, ampSustain: 0.62, decaySwitch: false, masterVol: 0.65,
      },
      {}),
  ],
  profit5: [
    one('In the Hair Tonight Pad', 'Pad',
      ['Dark, slow pad for a lonely night. Minor chords, long and quiet.', 'Ciemny, powolny pad na samotną noc. Akordy molowe, długo i cicho.'],
      {
        revision: 'rev3_cem3320', oscAFreq: 0, oscASaw: true, oscAPulse: false, oscBFreq: 0, oscBFine: 0.04, oscBSaw: true, oscBTri: false,
        oscALevel: 0.72, oscBLevel: 0.7, cutoff: 0.4, resonance: 0.12, fltEnvAmt: 0.2, kbdTrack: true,
        fltAttack: 0.34, fltDecay: 0.6, fltSustain: 0.6, fltRelease: 0.55,
        ampAttack: 0.26, ampDecay: 0.5, ampSustain: 0.88, ampRelease: 0.52, masterVol: 0.65,
      },
      { ...mod('chorus', 0.4, 0.5, 0.16), ...echo('digital', NOTE.d16, 0.18, 0.3), ...room('hall_224', 0.26, 0.45, 0.72) }),
  ],
  vuno106: [
    one('Vinyl Countdown Brass', 'Brass & Poly',
      ['Stadium fanfare brass. Tight chords with short gaps.', 'Stadionowe fanfary. Zwarte akordy z krótkimi przerwami.'],
      {
        revision: 'vuno106', range: '8', sawOn: true, pulseOn: true, pwmMode: 'man', pwmAmt: 0.12, subLevel: 0.22, noiseLevel: 0,
        hpfMode: 1, cutoff: 0.6, resonance: 0.12, envAmt: 0.3, kbdTrack: 0.6, attack: 0.06, decay: 0.42, sustain: 0.68, release: 0.26,
        chorusMode: 1, bbdNoise: false, unison: true, unisonMode: 'poly', unisonDetune: 0.2,
      },
      room('hall_224', 0.24, 0.32, 0.65)),
  ],
  carp2600: [
    one('Karma Chamelot Bass', 'Bass',
      ['Rubbery jazz-funk bass. Leave space between the notes.', 'Gumowy bas jazz-funkowy. Zostaw miejsce między nutami.'],
      {
        vco1Coarse: -12, vco1Wave: 0, vco2Coarse: -12, vco2Fine: 0.04, vco2Wave: 2, vco2Pw: 0.4, vco3Level: 0,
        vco1Level: 0.82, vco2Level: 0.5, cutoff: 0.3, resonance: 0.46, vcfAdsrAmt: 0.5, kbdTrack: 0.6,
        adsrAttack: 0, adsrDecay: 0.32, adsrSustain: 0.16, adsrRelease: 0.2, arAttack: 0, arRelease: 0.18,
        vcaSource: 'ar', portamento: 0.03, springMix: 0, masterVol: 0.65,
      },
      {}),
  ],
  vp8000: [
    one('Dust Storm Lead', 'Lead',
      ['Raw rave lead for fast repeated notes with an octave drop.', 'Surowy rave’owy lead do szybkich powtórzeń ze skokiem o oktawę.'],
      {
        revision: 'vp8080_1998', osc1Wave: 'saw', osc1Ctrl1: 0.3, osc1Ctrl2: 0.5, osc2Wave: 'square', osc2Range: 0, osc2Fine: 0.05, osc2Pw: 0.4,
        oscBalance: 0.4, filterType: 'lpf', slope24: true, cutoff: 0.72, resonance: 0.3, keyFollow: 0.5, fltEnvAmt: 0.3,
        fltAttack: 0, fltDecay: 0.3, fltSustain: 0.4, fltRelease: 0.18, ampAttack: 0, ampDecay: 0.3, ampSustain: 0.8, ampRelease: 0.14,
        unison: true, unisonMode: 'mono', unisonDetune: 0.24, toneBass: 0.5, toneTreble: 0.64, chorusMix: 0.1, delayMix: 0, masterVol: 0.65,
      },
      { ...echo('digital', NOTE.d8dot, 0.16, 0.3), ...room('hall_224', 0.18, 0.34) }),
  ],
};
