# VibeVolt: short manual

[Polski](MANUAL.pl.md)

## Install (Windows 10/11, 64-bit)

1. Close your DAW.
2. Unzip the package and run `install-vst3.bat`, or copy `VibeVolt.vst3` and `VibeVoltBridge.vst3` to `C:\Program Files\Common Files\VST3` yourself.
3. Start the DAW and rescan plug-ins. The file is in `C:\Program Files\Common Files\VST3`.

Windows may show "Windows protected your PC", because the files have no paid code signature. Choose **More info**, then **Run anyway**. If you would rather not, build it yourself from the source in this repository.

To remove it, use *Settings → Apps → VibeVolt*. If you installed with the `.bat`, delete `VibeVolt.vst3` from the folder above.

## First sound

1. Put VibeVolt on an instrument track. Pick an instrument at the top left and a preset next to it.
2. Play from your keyboard or the on-screen keys.
3. Hover any control to read what it does. `?` in the top bar turns these hints on and off.

## Controls

| Do this | To |
|---|---|
| Drag, `Shift` + drag | change a value, change it finely |
| Double-click | go back to the default |
| Right-click | type an exact value, add modulation, randomize |
| `Ctrl+Z`, `Ctrl+Y` | undo, redo |

Type values the way the knob shows them: `250 ms`, `1.2 s`, `440 Hz`, `-6 dB`, `1/8` or `50%`. On a time knob a bare number means milliseconds.

## Presets

- Hover a preset to see what the **mod wheel** and **macros** do in it. Some presets also have a description.
- The search box looks through every instrument with `ALL` on. `bass; lead` finds either word.
- Nearly every factory preset has two macros. The middle position is the original sound.
- Your own presets are saved in `Documents\VibeVolt\presets`.

## Modulation (`MOD`)

Right-click a knob and choose a source, or open `MOD` and pick a destination there. Sources are the mod wheel, velocity, macros, LFOs and envelopes. A macro or the mod wheel can also be a destination, so one LFO can move several knobs through a macro.

Each route has a curve button. `LIN` moves evenly. `LOG` does most of the change at the start, `EXP` at the end. If a knob seems to jump only at the end of the mod wheel, try `LOG`.

## Mixer and effects

- Every instrument has its own strip. `SYNTH` is the level going into its effects, the fader is the level after them.
- Every strip and the master have six effect blocks in `FX RACK`: drive, modulation, delay, reverb, EQ and compressor. Drag the names in the signal chain to change the order.
- `MOD` holds nine models. **Tremolo / Auto-Pan** turns into auto-pan with `SPREAD`. **Auto-Wah** follows your playing, or the tempo with `BPM` on. **Rotary Speaker** speeds up and slows down gradually when you move `SPEED`.
- The dropdown next to the `MOD` model picks the wave that moves the effect. `CLASSIC` is the circuit's own motion, the rest are the waves you know from `MOD → LFO`. Rotary Speaker has no wave, and Auto-Wah uses it only with `BPM` on.
- Compressors by goal: **V-Bus VCA** glues a mix, **LA-VA Opto** is gentle for vocals and pads, **V176 FET** is fast and gritty. The easy ones have a single `AMOUNT` knob and restore the level themselves: **Smooth Leveler** evens notes out, **Punch** adds hit, **Dance Pump** breathes with the beat, **Dust Crusher** flattens everything. **Brickwall Limiter** never lets sound above `CEILING`.
- **Shimmer** has a `ROOM / VOICES` button. `VOICES` sets the pitch of both voices, their balance, level, brightness and `BLOOM`, which makes the tail climb.
- Each instrument can go to its own DAW track: [output map](VST_MULTI_OUT.md).

## External sound

Send a track to VibeVolt's sidechain input. It appears as `EXT IN`, with its own effects. In `MOD → EXT MOD` the same signal can modulate the oscillators (AM, ring, FM). Type `EXT` in the preset search for ready examples.

<a id="links"></a>

## `QoL LINKS`: control VibeVolt from your DAW

1. Open *Settings → MIDI / DAW LINKS*.
2. Move the control you want there, for example `PRESET`.
3. In the DAW, link the last tweaked parameter to a knob on your controller. In FL Studio: *Tools → Last tweaked → Link to controller*, then turn the knob.

| Control | Does |
|---|---|
| `PRESET` | a knob through every preset of the current synth, in the order of the browser |
| `PRESET +1`, `PRESET -1` | one press, one preset; for a button or pad |
| `SYNTH` | changes the instrument |
| `SLOT A-D`, `CHAIN` | pattern slot, pattern chain on or off |
| `THEME +1`, `THEME -1` | next or previous look |

They work with the plugin window closed, except for the themes. You can also draw them as automation, so one track can change presets during a song.

## Pitch bend

The range comes from your DAW, there is nothing to set in VibeVolt. *Settings* shows what the DAW has sent. Without that information the range is ±2 semitones.

In FL Studio: click the gear in the plugin window, open *Settings → MIDI*, turn on **Send pitch bend range** and enter the same number as the channel's `RANGE`.

<a id="standalone"></a>

## Without a DAW

Run `VibeVolt.exe`. Everything the plug-in has is there, plus three menus:

- **File** — new, open and save a session. The last one comes back by itself when you start the program.
- **Audio** — output, buffer and an input for `EXT IN`, for example a guitar. A smaller buffer means less delay between key and sound. If it still feels slow, try **Exclusive mode**: the lowest delay, but other programs go silent.
- **MIDI** — which keyboards play. To link a knob on your controller, move a control in VibeVolt, choose **Link a controller to…**, then turn the knob. This works for the `QoL LINKS` too.

The program uses standard Windows audio, not ASIO. There is no transport, so tempo is set in the top bar. The instruments share one stereo output.

If **File** shows *Windows blocks saving presets*, ransomware protection is keeping the program out of your Documents folder. The entry explains how to allow it. Sessions are saved either way, in `%LOCALAPPDATA%\VibeVolt`.

## If something is wrong

| Problem | Try |
|---|---|
| No sound | `VOLUME`, `SYNTH` and the mute or solo buttons in the mixer |
| Notes hang | `PANIC` next to the keyboard |
| Crackling | a larger audio buffer in the DAW, or in the **Audio** menu of the standalone |
| Pitch bend stops early or jumps | the range in the DAW, see *Pitch bend* above |
| Listed twice in the DAW | an old copy in `%LOCALAPPDATA%\Programs\Common\VST3`, delete it |

Report problems on the repository's *Issues* page. Give your DAW, the VibeVolt version (*Settings*, bottom) and the steps that lead to the problem.
