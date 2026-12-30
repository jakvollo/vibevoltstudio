# VibeVolt

> **Language / Język:** **English** · [Polski (`README.pl.md`)](README.pl.md)

**17 instruments · 700+ presets · VibeVolt Bridge FX · Native C++20 + Blend2D · Zero web runtime**

Play a screaming `3003` bassline, layer a `SH-LOL` melody, drop in `HEX-V` drums, **and run your guitar or vocal straight through VibeVolt's FX rack** — all inside one ultra-fast native studio. Send every instrument to its own DAW track, or loop external audio straight back onto your mixer insert with `VibeVolt Bridge`.

[Why VibeVolt](#highlights) · [Themes](#themes) · [Listen](#songs) · [Sound & Physics](#sound) · [Bridge & FX](#bridge) · [Modulation](#mod) · [Get started](#start) · [Technical blabber](#tech)

![HEX-V · Forgebit · Signal Through Fog](docs/images/forgebit-vdsv.png)

<a id="highlights"></a>

## Why VibeVolt stands apart

### 100% transparency and 0% pretending

AI wrote all of the source code, under the author's direction and verification. The concept, the features, the sonic critique, the UX decisions and the roadmap come from a human: a musician, not a programmer. If I were a programmer good enough to write this, I'd never have come up with it. Oh, and this text was written by AI too, but the thoughts are mine and so was the order to write it.

### What's still missing

- **`West 259` folds its wave too gently.** The real circuit gets much sharper as you turn `TIMBRE`. The fix will come as a new revision, so your projects won't change.
- **A few synths still need corrections.** Most of the synths are built from circuit diagrams and the bulk of that work is done. We are polishing the rest one by one.
- **Known bug:** with `CHN` on, clicking another `A–D` slot jumps back to the previous one. For now, turn `CHN` off to switch slots.

### We found no other synth that does this

We searched the web in December 2026. If you know one that does, open an issue and we will correct the list.

- **Humidity, not just temperature (`REAL ENV`)** — set both **per instrument** and hear pitch drift, oscillator stability and filter response shift between a cold studio and a hot stage.
- **Named rhythms inside every modulation effect** — chorus, ensemble, phasers, flanger, tremolo and auto-wah can move on `3+3+2`, `5 IN 8`, `STEP 8` or `BOUNCE` instead of a sine. Twelve waves, no drawing needed.
- **`QoL LINKS`: four DAW knobs that run the whole studio** — one walks through the presets, the others switch synths, pattern slots `A–D` and chains. Link them once in your DAW to knobs on your MIDI controller, or draw them as automation; after that they work even with the plugin window closed. Next and previous buttons exist elsewhere; this full set we have not seen. [How to set it up](docs/MANUAL.md#links).
- **A theme from a sentence** — paste the [ready-made prompt](docs/THEME_PROMPT.md) into any AI assistant, describe the look, tune it to your liking and drop the finished theme pack (`.vvtheme`, with its own knobs, faders and panels) into a folder. Pick an assistant that can run code and hand you files; with Blender installed the result looks far better.

### Rare elsewhere, together here

<a id="loop"></a>

**Your own plugins inside the chain** — any effect you own can sit between VibeVolt's own effects, on an instrument, on `MASTER` or on `EXT IN`. One loop per VibeVolt, with its own wet/dry. The trip through the DAW adds one or two audio buffers of delay.

![Signal chain: synth, FX, LOOP, FX, out. The loop goes through Bridge LOOP SEND, your own VSTs and Bridge LOOP RET](docs/images/signal-chain.png)

- **External audio loop with `VibeVolt Bridge`** — drop the tiny companion FX plugin onto any DAW mixer track (guitar, vocals, hardware synth), route it into VibeVolt's own saved **`EXT IN` FX rack**, blend it with your synths, drive modulators with **`EXT FLW`**, and return the full mix directly in-place.
- **Your guitar inside the oscillators (`EXT MOD`)** — a guitar, voice or drum track can AM, ring or thru-zero FM the synth's own oscillators, sample by sample. With the `TONE` card the synth holds its patch by itself, or plucks it again each time you pick a note.
- **Six independent sequencers locked with one click** — `SYNC STEP` aligns running playheads once while preserving each part's local swing and `A–D` pattern chains. Hold `REP` for live stutters that always resume right after the last audible step.
- **Macros that never collide** — 128 slots, each owned by its instrument, so two synths can both have a `"CHARACTER"` macro. An LFO can move a macro, and the macro moves everything else.
- **Any knob, any source, its own curve** — the mod wheel, velocity, channel aftertouch, macros, LFOs and envelopes reach every knob on every instrument along a `LIN`, `LOG` or `EXP` curve. Envelopes can also follow or react to hits in the synths or in external sound.
- **Compressors named by what they do** — even out, punch, pump, crush, or a wall that nothing passes. One main knob each.

### And a full studio around it

- **17 instruments in one free, open-source plugin** — 13 circuit-modeled synths and 4 drum machines, each with its own panel, sequencer or arpeggiator, 6-stage FX rack and stereo output.
- **700+ presets you can play** — levelled against each other by measurement, nearly all with two macros and a mod wheel move. Hover one to read what they do.
- **Game-era sounds** — presets in the spirit of video games: 8-bit, 16-bit and console menus (`Super Dario Horse`, `Underwater Level`, `Wee Shop Bossa Keys`) plus a slow `Station Two Startup`. All synthesized, no samples.

<a id="themes"></a>

## New themes

![West 259 · Novabit](docs/images/novabit-west259.png)

- **`Novabit`** — detailed science fiction: living faders, iris patch sockets and hexagonal pads that send a wave of light on every hit.
- **`VOLT`** (default) — dark and legible, with knob rings lit in the colour of their section.

![MS-XX · VOLT](docs/images/volt-msxx.png)

- **`Forgebit`** — the pixel classic, now also in an optional **NEW** version behind a single toggle.
- **`Orbit`** — deep space, faders as ships holding a beam of light.
- **`Vector`, `Plotter`, `Cockpit`, `Rawbit`** — from a drafting table to lacquered panels with lit keys.

Several instruments also have their own light and dark panel variants.

**Want your own theme?** Paste the [ready-made prompt](docs/THEME_PROMPT.md) into any AI assistant, describe the look, and you get a theme pack (`.vvtheme`) with its own graphics to drop into your themes folder. No coding. Taste not included.

<a id="songs"></a>

## Three presets, one instant track

Load the same preset name on **3003**, **SH-LOL**, and the drum machine listed below. Hit **PLAY** on each part, then press **SYNC STEP** just left of tempo sync. Three independent sequencers lock together and arrange an eight-bar song automatically. Feel free to take the credit.

| Listen · MP3 | Drums | BPM | Bar order |
|---|---|---:|---|
| [Midnight Relay](docs/audio/midnight-relay.mp3) | 9009 | 120 | A A B B C C C D |
| [Signal Through Fog](docs/audio/signal-through-fog.mp3) | HEX-V | 96 | A A B B C C D D |
| [Velvet Circuit](docs/audio/velvet-circuit.mp3) | LM‑V | 112 | A A A B C C D D |

![SH-LOL · Matrix LED · Signal Through Fog](docs/images/matrix-shlol.png)

- **Perform live with `REP`.** Hold `REP` to loop 1, 2, 4, or 8 steps. Release it and playback continues cleanly from the step after the last one you heard. `SYNC BPM` copies tempo alone; `SYNC STEP` aligns running playheads while keeping local swing. DAW sync takes priority.
- **Build custom drum kits.** Clone any `HEX-V` pad, swap its voice engine, and expand up to **16 dynamic pads**. Drag pads into playing order without shifting MIDI note assignments, and link voices with choke groups.

<a id="sound"></a>

## Shape the hardware itself

![MS-XX · Forgebit · S&H Patchbay Droid](docs/images/forgebit-mvs20.png)

- **Switchable circuit revisions.** Flip between two `MS-XX` filter characters or drop the `LM-V` converter from 35 kHz to a gritty 28 kHz. On `MS-XX`, `MOD AMT` scales patchbay cables cleanly — unplug the cables and the cutoff stays put.
- **Instant MIDI layering (`MIDI PIN`).** Pin an instrument to live MIDI input, switch to another synth, and play rich stacked layers immediately — releasing notes cleanly even after unpinning.
- **`RND 2.0` smart patch design.** Randomize a single instrument within musical ranges tuned to its DSP engine while keeping tempo, volume, and circuit revision intact.
- **`VU106 Extended`.** Unlock an independent filter envelope, second sub-oscillator, voice spread, and wide BBD chorus — flip `EXT` off for the pure classic circuit.
- **`3003` built for live acid.** Pair classic 60 ms step `SLIDE` (even wrapping from slot A to slot B) with independent keyboard `MIDI GLIDE` (0–500 ms) and dual light/graphite faceplates.

<details>
<summary>All 17 instruments (yes, seventeen, it got out of hand)</summary>

- **13 Synthesizers:** `MOO-D`, `CARP 26`, `Strina`, `West 259`, `MS-XX`, `Prompt-5`, `V-Xa`, `SH-LOL`, `3003`, `XD7`, `VU106`, `X-Panda`, `HS8000`
- **4 Drum Machines:** `8008`, `9009`, `LM-V`, `HEX-V`

[Presets](presets/) · [DSP Schematics](docs/SCHEMATICS.md)

</details>

<a id="mod"></a>

## Play rhythms with the filter

![West 259 · Cockpit](docs/images/cockpit-west259.png)

1. Route a **`3+3+2`** LFO to filter cutoff, switch to **`5 IN 8`**, and sweep `PHASE`. One cycle drives the full rhythmic contour.
2. Point an ENV in **`TRANSIENT`** or **`FOLLOW`** mode at LFO depth — drive movement from live synth hits, MIDI notes, sequencer steps, **`AUDIO FLW`** (pre-master mix), or **`EXT FLW`** (isolated external input). Independent `SENS` and `SMOOTH` controls dial in anything from snappy percussion locks to liquid swells.
3. Color-coded rings and markers on knobs and faders show every active source and exact `MIN–MAX` range in real time.

![3003 · Rawbit · Signal Through Fog](docs/images/vibevos-303.png)

<a id="bridge"></a>

## One rack for your synths — and your outside gear

Every channel, the **`EXT IN` bus**, and the **Master bus** each get their own draggable **6-stage FX rack**. Drop `DRIVE` after `DELAY` to crunch your echoes. Open the **`L/R`** menu on any of the **6 delay models** (including the new clean **`Digital Delay`**) for instant synced stereo pairs like `1/8` left + `1/8D` right.

![17 + MAIN · Forgebit](docs/images/forgebit-mixer.png)

Drop **`VibeVolt Bridge`** onto any DAW mixer track and pair it with **`BRIDGE 1–8`** in VibeVolt's mixer:
- **`IN`** — send guitar, vocals, or hardware into VibeVolt's dedicated **`EXT IN` FX rack** and **`EXT FLW`** modulator.
- **`OUT`** — return the full VibeVolt mix (synths + processed `EXT IN`) onto any DAW channel.
- **`IN+OUT`** — run a complete send/return loop right in place on your source insert.

See also: [your own plugins inside the chain](#loop).

Use **`MIXER → ALL / 1–9 / 10–17`** to widen strips without renumbering outputs, and mute duplicate main output when mixing individual Multi-Out stems. [Output map](docs/VST_MULTI_OUT.md) · [Bridge guide (PL)](docs/BRIDGE.pl.md)

<a id="start"></a>

## Get started & shortcuts

- **Windows x64 VST3 + Bridge** — download the `Windows-x64-VST3-Host` package from [Releases](https://github.com/jakvollo/vibevoltstudio/releases/latest), extract it, close your DAW, run `install-vst3.bat` (stages and verifies both `VibeVolt.vst3` and `VibeVoltBridge.vst3` together), and rescan plugins. Windows may frown at an unknown publisher: a signing certificate costs money and this plugin doesn't. *More info → Run anyway.*
- **Standalone (Windows x64)** — run `VibeVolt.exe`, no DAW needed. Play from a MIDI keyboard or your computer keyboard (**Z–M** and **Q–P**), plug a guitar into `EXT IN`, and link knobs on your controller. It opens where you left off. [How it works](docs/MANUAL.md#standalone).
- **[Short manual](docs/MANUAL.md)** — first sound, modulation, mixer, DAW links and troubleshooting.
- **Shortcuts:** `Shift + drag` fine adjust · `Double-click` reset · `Right-click` exact value or MOD bind · `MULTI` multi-control editing · `Ctrl+Z / Ctrl+Y` undo/redo · Global `[?]` tooltip toggle · English & Polish UI in Settings.

---

<a id="tech"></a>

## Technical blabber

None of this is needed to make noise. The author himself understands only part of it, and it works anyway.

### 1. What it is made of
- **100% Native C++20 + Blend2D** — single ~13 MB `VibeVolt.vst3` binary plus lightweight headless `VibeVoltBridge.vst3` companion plugin (no Blend2D, no WebView2, no JS runtime, zero external runtime dependencies).
- **Linear internal headroom (`+18 dBFS`)** — internal bus summing, instruments, BBD chorus, Channel/Master FX, and `XD7` DAC paths stay linear past `0 dBFS` with smooth anti-NaN/Inf rails (`safeAudioRail` / `safeFeedbackLimit`), preventing premature internal clipping before faders.
- **Signal flow:** `17 Instruments (+ EXT IN sidechain / Bridge IN) → Per-Channel / EXT IN 6-Stage FX Rack → Mixer (17 Stereo Stems + Main Sum) → AUDIO FLW Detector → Master 6-Stage FX Rack → Main Out / Bridge RETURN`.
- **6 delay models:** `Space Vibe 201` (three-head tape), `Memory Van VVD` (analog BBD), `V3 Evoplex` (tape with a JFET preamp), `2290 Duck Delay` (ducks under your playing), `Oil Container` (yes, a rotating container of oil) and the clean `Digital Delay`, with bounded feedback and sample-accurate synced repeats.

### 2. 128 macros that don't fight each other
- **Deterministic macro ownership (`MacroSlots.h`, `MacroState.h`):** each instance provides **128 physical macro slots**, **64 LFOs**, and **64 ENVs**. Slots `1–8` expose stable DAW VST3 automation IDs; slots `9–128` run internally without shifting any legacy `vstId`. Owners are persisted across presets, undo/redo, and DAW state — importing a preset plans the full remap transactionally before touching parameters.
- **Dual envelope followers:** `EXT FLW` measures pre-FX, pre-SOLO external input RMS; `AUDIO FLW` measures the pre-Master summed mix. Both support `FOLLOW` / `TRANSIENT` modes with independent `SENS` and `SMOOTH` (`0–250 ms`).
- **Rhythmic LFO waveform math (`0` phase, 8 equal steps per cycle):**
  - **`3+3+2`:** pulses on steps `1, 4, 7` (`X..X..X.`), gaps `3, 3, 2`.
  - **`5 IN 8`:** pulses on steps `1, 3, 4, 6, 7` (`X.XX.XX.`), gaps `2, 1, 2, 1, 2`.
  - Each active pulse starts at `1` and decays as `(1 − u)²` (`u` = elapsed fraction of the step); inactive steps output `0`. `RATE`/`SYNC` sets the full 8-step cycle and `PHASE` rotates the pattern.
- **Extended note range:** on-screen keyboard and `3003` support MIDI `0–127`; `SH-LOL` steps support `1–127` (`0` = rest, `-1` = tie). Existing VST3 automation scales (`24–96`) remain intact.

### 3. How `VibeVolt Bridge` talks to the synth
- **Shared-memory transport (`vst3/src/bridge/`):** 8 pairing slots (`BRIDGE 1–8`) backed by lock-free ring buffers (`8192` stereo `float32` frames per direction). Active `OUT`/`IN+OUT` connections automatically display `RETURN` and mute the main output for handed-off blocks while keeping individual Multi-Out stems active.
- **Host requirements & limits:** both plugins must run in the **same DAW process**, at the **same sample rate** with stereo `float32` buffers. Latency depends on host scheduling order (typically 1–2 audio buffers round-trip in `IN+OUT`). Avoid routing `RETURN` back into `IN`: it feeds back, and not in the artistic way. Disable silent-track sleep for both plugins when using live monitoring.
- **Companion UI:** lightweight Win32 editor on Windows that dynamically inherits the active VibeVolt theme palette; parameter-driven host UI on Linux. Standalone builds do not load Bridge plugins.

### 4. Where things live, and how to build it yourself

[C++20 Source](vst3/src/) · [Preset Format](docs/PRESET_FILES.md) · [Multi-Out Map](docs/VST_MULTI_OUT.md) · [Build Workflow](.github/workflows/build-vst3.yml)

- **Settings:** `%APPDATA%\VibeVolt\userconfig.json`
- **User Presets:** `Documents\VibeVolt\presets\<instrument>\`
- **Theme Packs:** `Documents\VibeVolt\themes\packs\`

*(Note: `sync-presets.mjs` rebuilds `presets/`. Move personal files out of that directory first.)*

```bash
# 1. Regenerate embedded assets (optional after editing src/state/)
node --experimental-strip-types scripts/generate-native-assets.mjs
node --experimental-strip-types scripts/sync-presets.mjs
```

```powershell
# 2. Build Windows x64 VST3 (VibeVolt + VibeVoltBridge)
cmake -S vst3 -B vst3/build -G "Visual Studio 17 2022" -A x64 -DVIBEVOLT_BUILD_SNAPSHOT_TOOL=OFF
cmake --build vst3/build --config Release --target VibeVolt VibeVoltBridge -j
```

```bash
# 3. Headless Linux/macOS UI Snapshot CLI & CTest
cmake -S vst3 -B build-ui -DCMAKE_BUILD_TYPE=Release -DVIBEVOLT_BUILD_VST3=OFF
cmake --build build-ui -j
./build-ui/vibevolt-ui-snapshot ./ui-snapshots
```

---

Licensed under [GNU GPLv3](LICENSE). Music you create with VibeVolt can be released and sold royalty-free. If it becomes a hit, I'd love to hear it.
