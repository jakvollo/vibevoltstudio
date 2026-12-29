#!/usr/bin/env python3
"""Generates a real DEFLATE-compressed test .vvtheme archive exercising ExternalSkin v2 features."""
import json, math, os, struct, zipfile, zlib

def write_png_rgba(w, h, rgba_bytes):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw.extend(rgba_bytes[y * stride:(y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")

def make_canvas(w, h):
    return bytearray(w * h * 4)

def put_px(buf, w, h, x, y, r, g, b, a=255):
    if 0 <= x < w and 0 <= y < h:
        i = (y * w + x) * 4
        buf[i] = max(0, min(255, int(r)))
        buf[i+1] = max(0, min(255, int(g)))
        buf[i+2] = max(0, min(255, int(b)))
        buf[i+3] = max(0, min(255, int(a)))

def gen_bolt(size=16):
    buf = make_canvas(size, size)
    cx = cy = (size - 1) * 0.5
    R = size * 0.44
    for y in range(size):
        for x in range(size):
            dx, dy = x - cx, y - cy
            d = math.hypot(dx, dy)
            if d > R + 0.6: continue
            a = int(max(0.0, min(1.0, (R + 0.6 - d))) * 255)
            # Hex socket center
            ang = math.atan2(dy, dx)
            hex_r = R * 0.46 / max(0.5, math.cos(((ang + math.pi) % (math.pi / 3)) - math.pi / 6))
            if d < hex_r * 0.85:
                put_px(buf, size, size, x, y, 16, 20, 26, a)
            else:
                lit = max(0.0, min(1.0, 0.55 - 0.35 * (dx + dy) / R))
                v = 95 + 115 * lit
                put_px(buf, size, size, x, y, v * 0.94, v * 0.98, v * 1.04, a)
    return write_png_rgba(size, size, buf)

def gen_knob_filmstrip(frames=16, size=48, brass=False):
    W, H = size * frames, size
    buf = make_canvas(W, H)
    R = size * 0.45
    for f in range(frames):
        phase = (f / frames) * (2.0 * math.pi / 16.0)
        ox = f * size
        cx = cy = (size - 1) * 0.5
        for y in range(size):
            for x in range(size):
                dx, dy = x - cx, y - cy
                d = math.hypot(dx, dy)
                if d > R + 0.7: continue
                ang = math.atan2(dy, dx)
                cov = max(0.0, min(1.0, R + 0.7 - d))
                # Light-locked fluted outer skirt (light ALWAYS from top-left!)
                if d > R * 0.76:
                    flute = 0.5 + 0.5 * math.cos(16.0 * (ang + phase))
                    lit = max(0.0, min(1.0, 0.45 - 0.42 * (dx * 0.6 + dy * 0.8) / R))
                    base = (42 + 48 * lit) * (0.78 + 0.30 * flute)
                    if brass:
                        put_px(buf, W, H, ox + x, y, base * 1.25, base * 0.96, base * 0.55, cov * 255)
                    else:
                        put_px(buf, W, H, ox + x, y, base * 0.92, base * 0.97, base * 1.06, cov * 255)
                else:
                    # Bright satin-machined cap with lathe rings
                    rn = d / (R * 0.76)
                    ring = 0.94 + 0.06 * math.sin(rn * 22.0)
                    lit = max(0.0, min(1.0, 0.58 - 0.36 * (dx * 0.6 + dy * 0.8) / R))
                    v = (135 + 88 * lit) * ring
                    if brass:
                        put_px(buf, W, H, ox + x, y, v * 1.08, v * 0.95, v * 0.72, cov * 255)
                    else:
                        put_px(buf, W, H, ox + x, y, v * 0.96, v * 0.99, v * 1.04, cov * 255)
    return write_png_rgba(W, H, buf)

def gen_knob_pointer(size=48):
    buf = make_canvas(size, size)
    cx = cy = (size - 1) * 0.5
    R = size * 0.45
    # Pointing along +X (angle = 0)
    for y in range(size):
        for x in range(size):
            dx, dy = x - cx, y - cy
            if dx >= R * 0.16 and dx <= R * 0.74 and abs(dy) <= 1.9:
                put_px(buf, size, size, x, y, 18, 22, 30, 255)
            elif dx >= R * 0.60 and dx <= R * 0.72 and abs(dy) <= 0.9:
                put_px(buf, size, size, x, y, 235, 240, 248, 255)
    return write_png_rgba(size, size, buf)

def gen_fader_cap(w, h, vertical=True):
    buf = make_canvas(w, h)
    for y in range(h):
        for x in range(w):
            if x == 0 or y == 0 or x == w - 1 or y == h - 1:
                put_px(buf, w, h, x, y, 14, 18, 24, 255)
                continue
            # Fixed top-left studio lighting (independently shaded for vertical vs horizontal!)
            lit = 0.72 - 0.34 * (y / max(1, h - 1)) - 0.12 * (x / max(1, w - 1))
            # Concave scoop along slide axis
            t = abs((y / max(1, h - 1)) - 0.5) * 2.0 if vertical else abs((x / max(1, w - 1)) - 0.5) * 2.0
            v = (125 + 95 * lit) * (0.82 + 0.22 * t * t)
            center = (abs(y - h // 2) <= 1) if vertical else (abs(x - w // 2) <= 1)
            if center and (2 <= x < w - 2) and (2 <= y < h - 2):
                put_px(buf, w, h, x, y, 24, 30, 38, 255)
            else:
                put_px(buf, w, h, x, y, v * 0.96, v * 0.99, v * 1.04, 255)
    return write_png_rgba(w, h, buf)

def gen_animated_track(frames=8, w=10, h=64):
    W, H = w * frames, h
    buf = make_canvas(W, H)
    for f in range(frames):
        ox = f * w
        for y in range(h):
            wave = 0.5 + 0.5 * math.sin((y / h) * math.pi * 6.0 - (f / frames) * math.pi * 2.0)
            for x in range(w):
                if x == 0 or x == w - 1:
                    put_px(buf, W, H, ox + x, y, 36, 46, 62, 255)
                elif abs(x - w * 0.5) < 1.8:
                    put_px(buf, W, H, ox + x, y, 14 + 28 * wave, 26 + 44 * wave, 42 + 64 * wave, 255)
                else:
                    put_px(buf, W, H, ox + x, y, 8, 12, 18, 255)
    return write_png_rgba(W, H, buf)

def gen_glass_overlay(w=128, h=64):
    buf = make_canvas(w, h)
    for y in range(h):
        for x in range(w):
            u, v = x / (w - 1), y / (h - 1)
            diag = u * 0.55 + v * 1.05
            sheen = max(0.0, min(1.0, (0.85 - diag) / 0.65)) * 0.14
            edge = 0.0
            if x < 2 or y < 2 or x >= w - 2 or y >= h - 2:
                edge = 0.25
            a = int(min(1.0, sheen + edge) * 255)
            if a > 0:
                put_px(buf, w, h, x, y, 165, 225, 245, a)
    return write_png_rgba(w, h, buf)

def gen_iris_socket(frames=8, size=24):
    W, H = size * frames, size
    buf = make_canvas(W, H)
    R = size * 0.45
    for f in range(frames):
        open_f = f / max(1, frames - 1)
        ox = f * size
        cx = cy = (size - 1) * 0.5
        for y in range(size):
            for x in range(size):
                dx, dy = x - cx, y - cy
                d = math.hypot(dx, dy)
                if d > R + 0.5: continue
                cov = max(0.0, min(1.0, R + 0.5 - d))
                bore = R * (0.18 + 0.42 * open_f)
                if d < bore:
                    put_px(buf, W, H, ox + x, y, 10 + 40 * open_f, 18 + 165 * open_f, 24 + 190 * open_f, cov * 255)
                elif d < R * 0.78:
                    ang = math.atan2(dy, dx) + open_f * 0.8
                    blade = (int((ang + math.pi) / (math.pi / 3)) % 2)
                    v = 54 + 28 * blade
                    put_px(buf, W, H, ox + x, y, v, v + 8, v + 18, cov * 255)
                else:
                    lit = max(0.0, min(1.0, 0.55 - 0.35 * (dx + dy) / R))
                    v = 78 + 90 * lit
                    put_px(buf, W, H, ox + x, y, v, v + 5, v + 12, cov * 255)
    return write_png_rgba(W, H, buf)

def gen_brushed_tile(w=64, h=64):
    buf = make_canvas(w, h)
    for y in range(h):
        base = 22 + ((y * 17) % 11)
        for x in range(w):
            v = base + ((x * 7 + y * 3) % 7)
            put_px(buf, w, h, x, y, v, v + 2, v + 5, 255)
    return write_png_rgba(w, h, buf)

def main():
    out_dir = os.path.dirname(os.path.abspath(__file__))
    os.makedirs(out_dir, exist_ok=True)
    vvtheme_path = os.path.join(out_dir, "TitaniumLab.vvtheme")

    manifest = {
        "id": "ext-titanium-lab",
        "name": "Titanium Studio (External .vvtheme)",
        "author": "VibeVolt External Skin Test",
        "version": "2.0",
        "extends": "volt",
        "frameless": False,
        "sheet": False,
        "plugOpens": True,
        "animation": {"enabled": True, "fps": 14},
        "colors": {
            "policy": "inherit",
            "bg": "#0B0E14",
            "panel": "#11161F",
            "sectionBg": "#161C27",
            "header": "#0F141D",
            "border": "#334155",
            "text": "#EDF2F7",
            "dim": "#8FA1B8",
            "lcdBg": "#060A10",
            "lcdText": "#67E8F9",
            "ink": "#EDF2F7",
            "glass": "#070B12"
        },
        "backdrop": {
            "gradientTop": "#101520",
            "gradientBottom": "#090C12"
        },
        "panel": {
            "tile": "sprites/brushed.png",
            "tileOpacity": 0.25,
            "radius": 5,
            "borderWidth": 1.0,
            "shadow": True,
            "bolts": {
                "image": "sprites/bolt.png",
                "size": 8,
                "inset": 4,
                "corners": "all"
            },
            "header": {
                "style": "bar",
                "height": 20,
                "glyph": True,
                "accentBar": "left"
            }
        },
        "window": {
            "glassOverlay": "sprites/glass.png",
            "glassOpacity": 0.9
        },
        "knob": {
            "assign": "perSection",
            "variants": [
                {
                    "name": "satin_steel",
                    "body": {"image": "sprites/knob_steel_16f.png", "frames": 16, "strip": "horizontal"},
                    "pointer": "sprites/knob_pointer.png",
                    "rotateBody": False,
                    "rotatePointer": True,
                    "ringStyle": "slot",
                    "ringRadius": 1.18,
                    "ringWidth": 2.4
                },
                {
                    "name": "satin_brass",
                    "keywords": ["FILTER", "LFO", "OUTPUT"],
                    "body": {"image": "sprites/knob_brass_16f.png", "frames": 16, "strip": "horizontal"},
                    "pointer": "sprites/knob_pointer.png",
                    "rotateBody": False,
                    "rotatePointer": True,
                    "ringStyle": "ticks",
                    "ringRadius": 1.18,
                    "ringWidth": 2.2
                }
            ]
        },
        "fader": {
            "vertical": {
                "track": {"image": "sprites/fader_track_8f.png", "frames": 8, "strip": "horizontal"},
                "animFps": 12,
                "cap": "sprites/fader_cap_v.png",
                "capWidth": 24,
                "capHeight": 14,
                "fillStyle": "slot",
                "capCoversLight": True
            },
            "horizontal": {
                "cap": "sprites/fader_cap_h.png",
                "capWidth": 14,
                "capHeight": 18,
                "fillStyle": "slot",
                "capCoversLight": True
            }
        },
        "socket": {
            "iris": {"image": "sprites/iris_8f.png", "frames": 8, "strip": "horizontal"},
            "radius": 11
        }
    }

    with zipfile.ZipFile(vvtheme_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("skin.json", json.dumps(manifest, indent=2))
        zf.writestr("sprites/bolt.png", gen_bolt(16))
        zf.writestr("sprites/brushed.png", gen_brushed_tile(64, 64))
        zf.writestr("sprites/knob_steel_16f.png", gen_knob_filmstrip(16, 48, brass=False))
        zf.writestr("sprites/knob_brass_16f.png", gen_knob_filmstrip(16, 48, brass=True))
        zf.writestr("sprites/knob_pointer.png", gen_knob_pointer(48))
        zf.writestr("sprites/fader_cap_v.png", gen_fader_cap(26, 15, vertical=True))
        zf.writestr("sprites/fader_cap_h.png", gen_fader_cap(15, 22, vertical=False))
        zf.writestr("sprites/fader_track_8f.png", gen_animated_track(8, 10, 64))
        zf.writestr("sprites/glass.png", gen_glass_overlay(128, 64))
        zf.writestr("sprites/iris_8f.png", gen_iris_socket(8, 24))

    print(f"Created compressed .vvtheme archive: {vvtheme_path} ({os.path.getsize(vvtheme_path)} bytes)")

if __name__ == "__main__":
    main()
