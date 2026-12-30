# Make your own VibeVolt theme pack with an AI assistant

Copy everything below the line into an AI assistant, then add one or two sentences about the look you want (any language). Pick an assistant that can run code and hand you files: it will draw the images and give you one finished `.vvtheme` file. You do not need to write any code or have access to this repository.

**Installing the pack:** put the `.vvtheme` file in `Documents\VibeVolt\themes\packs\`, open *Settings → THEMES & APPEARANCE* in VibeVolt, press **REFRESH** and pick your theme. Something looks off? Send the assistant a screenshot, ask for changes, replace the file and refresh again.

**Getting a better result**

- **Best setup: an AI coding agent working on your computer, with [Blender](https://www.blender.org) installed.** Blender is free, and the agent can run it without opening a window. Rendered 3D knobs and faders with real light and materials look far better than shapes drawn with code. A chat assistant that runs code also works, but expect a flatter look.
- **Describe a thing, not a mood.** "Brushed aluminium, black fluted knobs, one orange light, a 1970s lab" beats "make it cool and modern". Attach two or three reference pictures if you have them.
- **Start with one knob.** Ask to see it large and at real size before the rest is made. Once the knob is right, everything else follows its material and light.
- **Go in rounds.** Send a screenshot from VibeVolt and name one or two things to fix: "the pointer disappears on the dark cap", "the panel is too busy".
- **Check more than one instrument**: a synth with knobs, `SH-LOL` for the faders and `8008` for the buttons and steps.

**Words that work**

Pick one or two from each row and paste them into your description. More is not better: one material, one light and one detail make a stronger theme than ten of each.

| | Words | What they do |
|---|---|---|
| Metal | `brushed aluminium`, `anodised black`, `machined steel`, `aged brass`, `gunmetal` | streaks, sharp highlights, a heavy and expensive feel |
| Plastic and others | `bakelite`, `ivory plastic`, `soft-touch rubber`, `smoked glass`, `walnut`, `cast resin` | warmer, softer, more vintage |
| Finish | `satin`, `matte`, `glossy lacquer`, `powder-coated`, `hammered enamel` | how sharp the reflections are |
| Knob shape | `fluted`, `knurled`, `domed cap`, `flat top with bevelled edge`, `pointer skirt`, `spun-metal insert` | the outline you see at small size |
| Light | `soft key light from the upper left`, `rim light`, `ambient occlusion`, `contact shadow`, `studio softbox` | depth; the last three stop controls from looking pasted on |
| Glow | `LED ring`, `backlit legends`, `phosphor green display`, `amber glow`, `light leaking from the slot` | small bright accents on a dark base |
| Wear | `worn edges`, `patina`, `micro scratches`, `dust in the corners`, `sun-faded` | age; ask for it "subtle" |
| Details | `hex bolts`, `engraved labels`, `silkscreened lines`, `rubber gasket`, `ventilation slots`, `panel seams` | makes panels look built, not drawn |
| Style | `1970s laboratory`, `Cold War control room`, `submarine console`, `deep-space cockpit`, `Art Deco radio`, `brutalist concrete`, `16-bit pixel art`, `paper cut-out`, `blueprint`, `hand-painted` | the one idea that ties it together |
| Restraint | `low-contrast background`, `one accent colour`, `clear silhouettes`, `readable at 40 pixels` | keeps it usable; always worth adding |

Ready to paste:

> A submarine console. Hammered enamel panels in dark green with hex bolts and subtle worn edges, black fluted knobs with a spun-metal insert, amber glow in the displays. Soft key light from the upper left, contact shadows, low-contrast background, readable at 40 pixels.

> Paper cut-out. Flat layered card in cream, coral and navy, soft contact shadows between the layers, knobs as simple discs with one bold pointer, no metal and no glow. One accent colour, clear silhouettes.

> 16-bit pixel art. Deep-space cockpit, chunky bevelled buttons, segmented LED faders, cyan and magenta accents on near-black. Sharp pixels, no blur, no gradients.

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

**Tools, best first**

1. **Blender**, if it is installed or you can install it with my permission. Run it in the background with a Python script (`blender -b -P render.py`). Orthographic camera straight above the control, transparent film, one soft key light from the upper left plus a weak fill, bevels on every edge, real roughness and metal values, a little fine surface noise. Use the same scene and light for every control.
2. **SVG** rendered to PNG, for flat, graphic or pixel-clean looks.
3. **Python with Pillow and NumPy**, when nothing else is available. Draw at four times the size and scale down, and build shading from several soft layers instead of one gradient.

**How to make it look good**

- A fluted or textured cap should turn under a fixed light: rotate the model, not the picture. Render `knob.body` as a strip of 16 frames (32 is smoother) going evenly from 135° left of the top to 135° right of it, first frame = lowest value. A smooth round cap needs one frame only.
- Keep shadows out of the cap image and put them in `knob.shadow`. Leave a few transparent pixels around every object so nothing is cut off.
- `hover` is slightly brighter than `off`; `on` is clearly different in colour as well as brightness.
- Seamless tiles must stay faint, or text on top becomes hard to read.
- Before you finish, make one preview picture with every image at the size it has on screen, on the panel colour, and look at it. Fix what is blurry, cut off, unreadable or lit from a different side. Show me that preview together with the pack.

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
