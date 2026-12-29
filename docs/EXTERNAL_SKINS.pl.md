# Zewnętrzne paczki motywów VibeVolt (`ExternalSkin v2` — folder lub archiwum `.vvtheme` / `.zip`)

Zewnętrzny silnik motywów (`ExternalSkin.h/.cpp` + `ZipReader.h`) implementuje **pełny interfejs `VibeVolt::Ui::Skin`**, dając paczkom zewnętrznym te same możliwości co wbudowanym motywom (`VOLT`, `Cockpit`, `Novabit`, `Vector`, `Forgebit`) — bez rekompilacji C++ i bez powiększania binarki VST3.

## 1. Jak instalować paczki
Wrzuć do folderu `Documents/VibeVolt/themes/` (lub `Documents/VibeVolt/themes/packs/`):
- **folder** zawierający plik `skin.json` (plus obrazy PNG/JPG i czcionki TTF/OTF), **ALBO**
- **pojedyncze archiwum `.vvtheme` lub `.zip`** (obsługiwane zarówno bez kompresji *Stored*, jak i ze standardową kompresją *DEFLATE* z Eksploratora Windows / 7-Zip / Python `zipfile`).

Następnie w VibeVolt otwórz **Settings → Themes Library** i kliknij **REFRESH / ODŚWIEŻ** (hot-reload bez restartu DAW!).

---

## 2. Architektura modularna (łatwe wycofanie)
Całość jest zamknięta w 3 nowych plikach:
- `vst3/src/ui/ZipReader.h` — czytnik archiwów `.vvtheme` / `.zip` (Stored + RFC 1951 Inflate, zero zewnętrznych bibliotek) oraz `PackAssetSource`.
- `vst3/src/ui/ExternalSkin.h` i `vst3/src/ui/ExternalSkin.cpp` — implementacja `Skin`.
- Minimalne wpięcie (~40 linii łącznie) w `ThemeEngine.h/.cpp`, `UiApp.cpp` (`tickExternalSkin`) i `vst3/CMakeLists.txt`.

---

## 3. Pełna specyfikacja `skin.json`

Każdy obiekt sprite'a można zapisać krótko jako `"sprites/knob.png"` albo rozbudować o **9-slice** (skalowanie bez rozciągania rogów) i **filmstrip** (animacja lub wieloklatkowe obracanie ze stałym kierunkiem światła!):

```json
{
  "image": "sprites/panel.png",
  "slice": [12, 28, 12, 12],
  "frames": 1,
  "strip": "horizontal"
}
```
- `slice`: `[left, top, right, bottom]` w pikselach źródłowego obrazu (lub jedna liczba dla równej ramki).
- `frames`: liczba klatek w pasku (`strip`: `"horizontal"` lub `"vertical"`).

### Kompletny przykład `skin.json`

```json
{
  "id": "my-custom-skin",
  "name": "Cyber Brass",
  "author": "Autor",
  "version": "1.0",

  "extends": "volt",
  "frameless": false,
  "sheet": false,
  "plugOpens": true,
  "pixelNearest": false,
  "bitmapFont": false,
  "singleFace": false,
  "tone": 2,

  "animation": { "enabled": true, "fps": 14 },

  "fonts": {
    "sans": "fonts/Main.ttf",
    "sansBold": "fonts/MainBold.ttf",
    "mono": "fonts/Mono.ttf",
    "scale": 1.0,
    "useMono": false
  },

  "colors": {
    "policy": "inherit",
    "plateTint": 0.24,
    "bg": "#0D1016",
    "panel": "#141922",
    "sectionBg": "#181E28",
    "header": "#10141C",
    "border": "#334155",
    "text": "#E8EEF5",
    "dim": "#8A99AE",
    "lcdBg": "#06090F",
    "lcdText": "#5EEAD4",
    "ink": "#F1F5F9",
    "glass": "#080C12",
    "tip": "#161B24",
    "keyInk": "#334155"
  },

  "lightPlate": {
    "panel": "#C9C1B0",
    "sectionBg": "#D7D0C0",
    "border": "#8F8776",
    "text": "#18181B",
    "dim": "#3F3F46"
  },

  "backdrop": {
    "tile": "sprites/chassis_tile.png",
    "gradientTop": "#10141D",
    "gradientBottom": "#080A0F"
  },

  "stage": { "footerHeight": 26 },
  "plates": {
    "shlol": { "image": "plates/shlol.png", "opacity": 0.9 },
    "xd7": { "image": "plates/xd7.png", "opacity": 0.9 },
    "default": { "image": "plates/default.png", "opacity": 0.5 }
  },

  "panel": {
    "image": "sprites/panel_9slice.png",
    "slice": [10, 26, 10, 10],
    "tile": "sprites/brushed_tile.png",
    "tileOpacity": 0.22,
    "radius": 5,
    "borderWidth": 1.0,
    "shadow": true,
    "bolts": {
      "image": "sprites/hex_bolt.png",
      "size": 8,
      "inset": 5,
      "corners": "all"
    },
    "header": {
      "style": "bar",
      "height": 20,
      "glyph": true,
      "accentBar": "left",
      "bg": "#111620",
      "text": "#F1F5F9"
    }
  },

  "window": {
    "image": "sprites/oled_frame.png",
    "slice": [6, 6, 6, 6],
    "glassOverlay": "sprites/oled_glass.png",
    "glassOpacity": 0.85
  },

  "knob": {
    "assign": "perSection",
    "variants": [
      {
        "name": "fluted",
        "keywords": ["FILTER", "OSC", "VCO"],
        "shadow": "sprites/knob_shadow.png",
        "base": "sprites/knob_well.png",
        "body": { "image": "sprites/knob_gear_16f.png", "frames": 16, "strip": "horizontal" },
        "lightOverlay": "sprites/knob_light.png",
        "pointer": "sprites/knob_pointer.png",
        "rotateBody": false,
        "rotatePointer": true,
        "ringStyle": "slot",
        "ringRadius": 1.18,
        "ringWidth": 2.6,
        "idlePulse": false
      }
    ]
  },

  "fader": {
    "assign": "perSection",
    "variants": [
      {
        "name": "console",
        "vertical": {
          "track": { "image": "sprites/fader_v_track_12f.png", "frames": 12, "strip": "horizontal" },
          "animFps": 12,
          "capShadow": "sprites/fader_v_shadow.png",
          "cap": "sprites/fader_v_cap.png",
          "capHover": "sprites/fader_v_cap_hover.png",
          "capWidth": 24,
          "capHeight": 14,
          "fillStyle": "slot",
          "capCoversLight": true
        },
        "horizontal": {
          "track": "sprites/fader_h_track.png",
          "capShadow": "sprites/fader_h_shadow.png",
          "cap": "sprites/fader_h_cap.png",
          "capWidth": 14,
          "capHeight": 20,
          "fillStyle": "slot",
          "capCoversLight": true
        }
      }
    ]
  },

  "button": {
    "off": { "image": "sprites/btn_off.png", "slice": [4, 4, 4, 4] },
    "hover": { "image": "sprites/btn_hover.png", "slice": [4, 4, 4, 4] },
    "on": { "image": "sprites/btn_on.png", "slice": [4, 4, 4, 4] },
    "litTint": true,
    "ledBar": "top"
  },

  "toggle": {
    "off": "sprites/sw_off.png",
    "on": "sprites/sw_on.png",
    "glyph": true
  },

  "keybed": {
    "whiteUp": { "image": "sprites/key_w_up.png", "slice": [3, 6, 3, 8] },
    "whiteDown": { "image": "sprites/key_w_dn.png", "slice": [3, 6, 3, 8] },
    "blackUp": { "image": "sprites/key_b_up.png", "slice": [2, 4, 2, 6] },
    "blackDown": { "image": "sprites/key_b_dn.png", "slice": [2, 4, 2, 6] },
    "blackShadow": "sprites/key_b_shadow.png"
  },

  "scrollbar": {
    "track": { "image": "sprites/sb_track.png", "slice": [4, 4, 4, 4] },
    "left": "sprites/sb_left.png",
    "right": "sprites/sb_right.png",
    "thumbLeft": "sprites/sb_thumb_l.png",
    "thumbMid": "sprites/sb_thumb_m.png",
    "thumbRight": "sprites/sb_thumb_r.png",
    "accentBar": true
  },

  "pad": {
    "boxOff": "sprites/pad_box_off.png",
    "boxHot": "sprites/pad_box_hot.png",
    "boxSelected": "sprites/pad_box_sel.png",
    "hexOff": "sprites/pad_hex_off.png",
    "hexHot": "sprites/pad_hex_hot.png",
    "hexSelected": "sprites/pad_hex_sel.png",
    "hitWave": true
  },

  "socket": {
    "iris": { "image": "sprites/socket_iris_8f.png", "frames": 8, "strip": "horizontal" },
    "radius": 11
  },
  "patchField": "sprites/patch_grid.png"
}
```

### Kluczowe opcje
- **`extends`**: `"volt"` | `"cockpit"` | `"novabit"` | `"vector"` | `"none"` — dziedziczy wszystkie niepodane kontrolki po wybranym wbudowanym motywie.
- **`colors.policy`**:
  - `"inherit"` — każdy instrument zachowuje swój kolor akcentu,
  - `"enamel"` — harmonizuje kolor instrumentu do industrialnej emalii (jak Forgebit),
  - `"tint"` — delikatnie barwi płyty sekcji kolorem instrumentu (jak Cockpit),
  - `"force"` — narzuca stały akcent motywu na wszystkie instrumenty.
- **`knob.variants` + `assign`**: `"single"` | `"perSection"` | `"byRow"` + opcjonalne `keywords` (np. inne pokrętło w sekcji `FILTER`, inne w `LFO` — bez powtórek w sąsiednich sekcjach jak w `Novabit`).
- **`fader.vertical` vs `fader.horizontal`**: zawsze osobne sprite'y (zero obracania o 90°, poprawny kierunek światła!).
- **`socket.iris`**: wieloklatkowy filmstrip przysłony otwierającej się płynnie przy zbliżeniu kursora lub wpięciu kabla.
- **`pad.hitWave`**: animowana fala światła przy każdym uderzeniu kroku sekwencera / MIDI / kliknięcia.
