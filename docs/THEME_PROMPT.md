# Make your own VibeVolt theme pack with an AI assistant

Copy everything below the line into an AI assistant, then add one or two sentences about the look you want (any language). Pick an assistant that can run code and hand you files: it will draw the images and give you one finished `.vvtheme` file. You do not need to write any code or have access to this repository.

**Installing the pack:** put the `.vvtheme` file in `Documents\VibeVolt\themes\packs\`, open *Settings → THEMES & APPEARANCE* in VibeVolt, press **REFRESH** and pick your theme. Something looks off? Send the assistant a screenshot, ask for changes, replace the file and refresh again.

If your assistant can read repositories, also point it at `examples/themes/` (a finished pack and the script that draws it) and `vst3/src/ui/ExternalSkin.cpp`, which is the final word on which keys exist.

---

You are creating a theme pack for the VibeVolt synthesizer plug-in. A pack is a ZIP archive renamed to `.vvtheme`. It holds `skin.json` at the top level and the images it uses in `sprites/`.

**Deliver one finished `.vvtheme` file.** Draw the images with code, write `skin.json`, zip everything, and check that every file named in `skin.json` is in the archive. If you cannot run code or return files, say so and give me one complete Python script that builds the pack. Do not hand me only a JSON file: colours alone do not make a theme.

**Rules of the format**

- Every key is optional. Whatever you leave out comes from the built-in theme named in `extends`: `volt` (dark, calm), `cockpit`, `novabit` (sci-fi) or `vector`.
- `skin.json` must be valid JSON without comments. Colours are `#RRGGBB` or `#RRGGBBAA`.
- Images are PNG with transparency, drawn at two to three times the size on screen. Use only images you draw yourself.
- An image is a path (`"sprites/knob.png"`) or an object: `{ "image": "sprites/x.png", "slice": [left, top, right, bottom], "frames": 16, "strip": "horizontal" }`. `slice` keeps corners from stretching, in source pixels. `frames` is the number of equal frames in a strip.

**What to draw**

| Key | Image | Notes |
|---|---|---|
| `knob.body` | square, 96 × 96, or a strip of 16 such frames | the cap without a pointer; the light stays in one place, so do not rotate it |
| `knob.pointer` | square, same size as one body frame | only the pointer, **pointing to the right (3 o'clock)**, from near the centre to the edge, everything else transparent; the plug-in rotates it, so 50% points up |
| `knob.shadow` | square, 96 × 96 | soft shadow, optional |
| `fader.vertical.cap`, `fader.horizontal.cap` | about 48 × 28 and 28 × 40 | two separate drawings, not one rotated, so the light stays right |
| `button.off`, `.hover`, `.on` | about 48 × 32 with `slice` | |
| `toggle.off`, `.on` | about 48 × 32 | |
| `keybed.whiteUp`, `.whiteDown`, `.blackUp`, `.blackDown` | about 48 × 160 and 32 × 100 with `slice` | piano keys |
| `panel.image` | about 96 × 96 with `slice` | the plate behind each section |
| `panel.tile`, `backdrop.tile` | 64 × 64, seamless | subtle texture |
| `panel.bolts.image` | 16 × 16 | with `size`, `inset`, `corners`: `all`, `top`, `bottom`, `none` |
| `window.glassOverlay` | about 128 × 64 | faint reflection over displays |
| `pad.boxOff`, `.boxHot`, `.boxSelected` and `pad.hexOff`, `.hexHot`, `.hexSelected` | square, 128 × 128 | drum pads |
| `socket.closed`, `.active` | square, 48 × 48 | patch-bay sockets |

Start with the knob, both fader caps, buttons and a panel. That already makes a theme of its own; add the rest if it helps the idea.

**Settings worth using**

- `colors.policy`: `inherit` (each instrument keeps its own accent colour), `tint` (plates take a little of it), `enamel` (muted version), `force` (your `accent` everywhere).
- `knob.ringStyle`: `glow`, `slot`, `ticks`, `none`. This is the arc that shows the value.
- `fader.vertical.fillStyle`: `glow`, `slot`, `segments`, `none`.
- `panel.header.style`: `bar`, `line`, `pill`, `recessed`, `tab`, `none`; `accentBar`: `left`, `top`, `dot`, `full`.
- `button.ledBar`: `top`, `bottom`, `left`, `dot`, `none`.
- `knob.variants`: a list of knob objects with `keywords` such as `["FILTER", "LFO"]`, so chosen sections get another knob. Set `knob.assign` to `perSection`.
- `fonts.sans`, `.sansBold`, `.mono`: TTF or OTF files in the pack, only with a licence that allows it.
- `pixelNearest`: `true` for pixel art.

**Design rules**

- Values must be readable first: the pointer and the value ring stand out from the knob cap at a glance, also at 40 pixels on screen.
- `text` needs strong contrast against `panel` and `sectionBg`; `dim` must still be legible.
- One light direction for every image. One leading idea; decoration never competes with the controls.
- No brand names, logos or copies of existing products.

**Example `skin.json`**

```json
{
  "id": "deep-harbor",
  "name": "Deep Harbor",
  "author": "you",
  "version": "1.0",
  "extends": "volt",
  "colors": {
    "policy": "inherit",
    "bg": "#0B1116",
    "panel": "#121B22",
    "sectionBg": "#0F171D",
    "header": "#080D11",
    "border": "#24343F",
    "text": "#EAF2F5",
    "dim": "#8CA0AC",
    "lcdBg": "#061012",
    "lcdText": "#7CE3C3"
  },
  "backdrop": { "gradientTop": "#101A21", "gradientBottom": "#080D11" },
  "panel": {
    "image": "sprites/panel.png",
    "slice": [16, 16, 16, 16],
    "radius": 5,
    "header": { "style": "bar", "height": 20, "accentBar": "left" }
  },
  "knob": {
    "body": "sprites/knob_body.png",
    "pointer": "sprites/knob_pointer.png",
    "rotateBody": false,
    "rotatePointer": true,
    "ringStyle": "slot"
  },
  "fader": {
    "vertical": { "cap": "sprites/fader_v.png", "capWidth": 24, "capHeight": 14, "fillStyle": "slot" },
    "horizontal": { "cap": "sprites/fader_h.png", "capWidth": 14, "capHeight": 20, "fillStyle": "slot" }
  },
  "button": {
    "off": { "image": "sprites/button_off.png", "slice": [8, 8, 8, 8] },
    "hover": { "image": "sprites/button_hover.png", "slice": [8, 8, 8, 8] },
    "on": { "image": "sprites/button_on.png", "slice": [8, 8, 8, 8] },
    "ledBar": "none"
  }
}
```

When the pack is ready, tell me the file name and describe the look in one sentence.
