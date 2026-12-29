// The tall EXT MOD tile at the left end of the MOD drawer. Every theme draws the same idea, a signal plugged into the
// synth, in its own way. The picture moves only while a signal arrives. Three lamps show which modulation types are up.
#include "UiApp.h"
#include "Widgets.h"
#include "Bios.h"
#include "NovaBank.h"
#include "Orbit.h"
#include "Plotter.h"
#include "Skin.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace VibeVolt::Ui {
namespace {
constexpr double kW = 76.0, kH = 122.0, kCx = 38.0, kWaveY = 42.0, kPi = 3.14159265358979323846;

struct Scene {
  BLContext& ctx;
  const ResolvedTheme& rt;
  uint32_t accent;
  double phase;  // radians
  bool lit;      // tab open or pointer over the tile
};
uint32_t mix(uint32_t a, uint32_t b, double t) { return ThemeEngine::blendColor(a, b, static_cast<float>(std::clamp(t, 0.0, 1.0))); }
uint32_t fade(uint32_t c, double a) { return ThemeEngine::withAlpha(c, static_cast<uint8_t>(std::clamp(a, 0.0, 255.0))); }

// A carrier with two swells and a rest in the middle, where the plug stands.
double wave(double x, double amp, double cycles, double phase) {
  const double t = std::clamp(x / kW, 0.0, 1.0);
  return amp * std::pow(std::abs(std::sin(2.0 * kPi * t)), 0.8) * std::sin(2.0 * kPi * cycles * t + phase);
}
BLPath wavePath(double y, double amp, double cycles, double phase) {
  BLPath p;
  p.move_to(0.0, y - wave(0.0, amp, cycles, phase));
  for (double x = 0.5; x <= kW; x += 0.5) p.line_to(x, y - wave(x, amp, cycles, phase));
  return p;
}
void neon(BLContext& ctx, const BLPath& p, uint32_t c, double core, double glow) {
  ctx.set_stroke_join(BL_STROKE_JOIN_ROUND);
  constexpr double layers[3][2] = {{7.0, 0.13}, {4.0, 0.26}, {2.2, 0.5}};
  for (const auto& l : layers) {
    ctx.set_stroke_width(core * l[0] * 0.8);
    ctx.stroke_path(p, BLRgba32(fade(c, 255.0 * l[1] * glow)));
  }
  ctx.set_stroke_width(core);
  ctx.stroke_path(p, BLRgba32(mix(c, 0xffffffffu, 0.35)));
}
void light(BLContext& ctx, double x, double y, double r, uint32_t c, double a) {
  BLGradient g(BLRadialGradientValues(x, y, x, y, r));
  g.add_stop(0.0, BLRgba32(fade(c, a)));
  g.add_stop(1.0, BLRgba32(fade(c, 0.0)));
  ctx.fill_circle(x, y, r, g);
}

// The plug, tip up. One outline shared by the smooth and the pixel themes.
enum class Mat { None, Metal, Gap, Collar, Grip, Cable };
struct Slice { double half; Mat mat; };
Slice plugAt(double y) {
  if (y < 8.0) return {0.0, Mat::None};
  if (y < 14.0) return {5.0 * std::sqrt(std::clamp(1.0 - (14.0 - y) * (14.0 - y) / 36.0, 0.0, 1.0)), Mat::Metal};
  if (y < 20.0) return {5.0 - (y - 14.0) / 3.0, Mat::Metal};
  if (y < 22.0) return {3.2, Mat::Gap};
  if (y < 30.0) return {5.0, Mat::Metal};
  if (y < 32.0) return {4.4, Mat::Gap};
  if (y < 58.0) return {5.0, Mat::Metal};
  if (y < 64.0) return {11.0, Mat::Collar};
  if (y < 100.0) return {9.0, Mat::Grip};
  if (y < 107.0) return {9.0 - (y - 100.0) * 0.7, Mat::Grip};
  return {2.6, Mat::Cable};
}
BLPath plugOutline(double from, double to) {
  BLPath p;
  for (double y = from; y <= to; y += 0.5) y == from ? p.move_to(kCx - plugAt(y).half, y) : p.line_to(kCx - plugAt(y).half, y);
  for (double y = to; y >= from; y -= 0.5) p.line_to(kCx + plugAt(y).half, y);
  p.close();
  return p;
}
struct PlugLook { uint32_t metal, collar, grip, gap, cable; double shine; };
void plug(BLContext& ctx, const PlugLook& k) {
  constexpr double cuts[] = {8, 20, 22, 30, 32, 58, 64, 107, kH};
  for (int i = 0; i < 8; ++i) {
    const double a = cuts[i], b = cuts[i + 1];
    const Slice s = plugAt((a + b) * 0.5);
    const uint32_t base = s.mat == Mat::Metal ? k.metal : s.mat == Mat::Collar ? k.collar : s.mat == Mat::Grip ? k.grip : s.mat == Mat::Gap ? k.gap : k.cable;
    const double w = s.mat == Mat::Metal ? 5.0 : s.half;
    const double shine = s.mat == Mat::Metal || s.mat == Mat::Collar ? k.shine : k.shine * 0.35;
    BLGradient g(BLLinearGradientValues(kCx - w, 0, kCx + w, 0));
    g.add_stop(0.0, BLRgba32(mix(base, 0xff000000u, 0.62)));
    g.add_stop(0.28, BLRgba32(mix(base, 0xffffffffu, shine)));
    g.add_stop(0.45, BLRgba32(base));
    g.add_stop(0.8, BLRgba32(mix(base, 0xff000000u, 0.45)));
    g.add_stop(0.92, BLRgba32(mix(base, 0xffffffffu, shine * 0.3)));
    g.add_stop(1.0, BLRgba32(mix(base, 0xff000000u, 0.7)));
    ctx.fill_path(plugOutline(a, b), g);
  }
}
void ribs(BLContext& ctx, uint32_t dark, uint32_t bright) {
  ctx.set_stroke_width(1.0);
  for (double y = 70.5; y < 98.0; y += 4.0) {
    ctx.stroke_line(kCx - 8.0, y, kCx + 8.0, y, BLRgba32(dark));
    ctx.stroke_line(kCx - 7.0, y + 1.0, kCx + 7.0, y + 1.0, BLRgba32(bright));
  }
}
void shadow(BLContext& ctx) {
  ctx.save();
  ctx.translate(2.0, 3.0);
  ctx.fill_path(plugOutline(8.0, kH), BLRgba32(0x70000000u));
  ctx.restore();
}

void drawVolt(const Scene& s) {  // soft light in rubber
  light(s.ctx, kCx, kWaveY, 44.0, s.accent, s.lit ? 90 : 48);
  neon(s.ctx, wavePath(kWaveY, 27.0, 7.0, s.phase), s.accent, 1.5, s.lit ? 1.25 : 0.9);
  shadow(s.ctx);
  plug(s.ctx, {0xff9aa2aeu, 0xff4a4d55u, 0xff2a2c31u, 0xff0b0c0eu, 0xff1a1b1fu, 0.75});
  ribs(s.ctx, 0xff141518u, 0x26ffffffu);
  s.ctx.fill_round_rect(BLRoundRect(kCx - 7.0, 60.0, 14.0, 2.0, 1.0), BLRgba32(mix(s.accent, 0xffffffffu, 0.4)));
}

void drawCockpit(const Scene& s) {  // a panel instrument with the lead plugged in below
  constexpr uint32_t ivory = 0xffefe6d2u, amber = 0xffffcf8au;
  auto& ctx = s.ctx;
  const double cy = 42.0, r = 36.0;
  BLGradient bezel(BLLinearGradientValues(0, cy - r, 0, cy + r));
  bezel.add_stop(0.0, BLRgba32(0xff6d7278u));
  bezel.add_stop(0.5, BLRgba32(0xff2c2f33u));
  bezel.add_stop(1.0, BLRgba32(0xff121315u));
  ctx.fill_circle(kCx, cy + 2.0, r + 1.0, BLRgba32(0x66000000u));
  ctx.fill_circle(kCx, cy, r, bezel);
  ctx.fill_circle(kCx, cy, r - 3.5, BLRgba32(0xff0d0f11u));
  for (int i = 0; i <= 20; ++i) {
    const double a = (135.0 + i * 13.5) * kPi / 180.0, len = i % 5 ? 3.0 : 6.0;
    SkinKit::line(ctx, kCx + std::cos(a) * (r - 5.5), cy + std::sin(a) * (r - 5.5), kCx + std::cos(a) * (r - 5.5 - len),
                  cy + std::sin(a) * (r - 5.5 - len), i > 15 ? 0xffe2563bu : ivory, i % 5 ? 0.9 : 1.6);
  }
  ctx.save();
  ctx.translate(kCx - 19.0, cy - kWaveY * 0.5);
  ctx.scale(0.5);
  neon(ctx, wavePath(kWaveY, 26.0, 5.0, s.phase), s.accent, 2.8, s.lit ? 1.0 : 0.7);
  ctx.restore();
  const double a = (135.0 + 270.0 * (s.lit ? 0.72 : 0.38) + 12.0 * std::sin(s.phase)) * kPi / 180.0;
  SkinKit::line(ctx, kCx - std::cos(a) * 7.0, cy - std::sin(a) * 7.0, kCx + std::cos(a) * 27.0, cy + std::sin(a) * 27.0, amber, 2.0);
  ctx.fill_circle(kCx, cy, 4.0, BLRgba32(ivory));
  ctx.fill_circle(kCx, cy, 1.6, BLRgba32(0xff1b1917u));
  ctx.fill_circle(kCx, 90.0, 13.0, BLRgba32(0xff0b0c0eu));
  ctx.set_stroke_width(2.0);
  ctx.stroke_circle(kCx, 90.0, 12.0, BLRgba32(0xff8a8f96u));
  ctx.save();
  ctx.translate(0.0, 44.0);
  ctx.scale(1.0, 0.69);
  ctx.clip_to_rect(BLRect(0, 60, kW, kH));
  plug(ctx, {ivory, 0xffb9b2a2u, 0xffd9cfb8u, 0xff1b1917u, 0xff2a2c30u, 0.7});
  ribs(ctx, 0x90807660u, 0x60ffffffu);
  ctx.restore();
}

void drawGunmetal(const Scene& s) {  // machined parts
  auto& ctx = s.ctx;
  light(ctx, kCx, kWaveY, 40.0, s.accent, s.lit ? 70 : 34);
  neon(ctx, wavePath(kWaveY, 27.0, 7.0, s.phase), s.accent, 1.4, s.lit ? 1.0 : 0.6);
  shadow(ctx);
  plug(ctx, {0xffc9a45cu, 0xffa9b2bdu, 0xff76808cu, 0xff14171bu, 0xff20242au, 0.85});
  ctx.save();  // knurled grip
  ctx.clip_to_rect(BLRect(kCx - 9.0, 68.0, 18.0, 28.0));
  ctx.set_stroke_width(0.8);
  for (double k = -40.0; k < 40.0; k += 3.4) {
    ctx.stroke_line(kCx + k, 66.0, kCx + k + 32.0, 98.0, BLRgba32(0x80101418u));
    ctx.stroke_line(kCx + k, 98.0, kCx + k + 32.0, 66.0, BLRgba32(0x55e8eef5u));
  }
  ctx.restore();
}

void drawCryo(const Scene& s) {  // frost and glass
  auto& ctx = s.ctx;
  light(ctx, kCx, kWaveY, 46.0, 0xff67d8ffu, s.lit ? 95 : 50);
  ctx.set_stroke_width(1.0);
  const BLRgba32 frost(s.lit ? 0x80cdf2ffu : 0x48a9dcf5u);
  for (int i = 0; i < 6; ++i) {
    const double a = i * kPi / 3.0 + kPi / 6.0, c = std::cos(a), n = std::sin(a);
    ctx.stroke_line(kCx, kWaveY, kCx + c * 36.0, kWaveY + n * 36.0, frost);
    for (const double d : {15.0, 23.0, 30.0})
      for (const double t : {a - kPi / 3.0, a + kPi / 3.0})
        ctx.stroke_line(kCx + c * d, kWaveY + n * d, kCx + c * d + std::cos(t) * (d * 0.12 + 5.0), kWaveY + n * d + std::sin(t) * (d * 0.12 + 5.0), frost);
  }
  neon(ctx, wavePath(kWaveY, 25.0, 7.0, s.phase), s.accent, 1.3, s.lit ? 1.1 : 0.7);
  plug(ctx, {0xffbfe9fbu, 0xff7cc4e8u, 0xe04a90c0u, 0xff0c2238u, 0xff2c5f86u, 0.9});
  // Cut faces of the grip, each catching the light differently.
  struct Face { BLPoint a, b, c; uint32_t color; };
  const Face faces[] = {
      {{kCx - 9.0, 64.0}, {kCx + 2.0, 64.0}, {kCx - 3.0, 82.0}, 0x90ffffffu}, {{kCx + 2.0, 64.0}, {kCx + 9.0, 64.0}, {kCx + 9.0, 84.0}, 0x50103a5cu},
      {{kCx + 2.0, 64.0}, {kCx + 9.0, 84.0}, {kCx - 3.0, 82.0}, 0x48d8f4ffu}, {{kCx - 9.0, 64.0}, {kCx - 3.0, 82.0}, {kCx - 9.0, 98.0}, 0x30ffffffu},
      {{kCx - 3.0, 82.0}, {kCx + 9.0, 84.0}, {kCx + 3.0, 104.0}, 0x60103a5cu}, {{kCx - 3.0, 82.0}, {kCx + 3.0, 104.0}, {kCx - 7.0, 101.0}, 0x70e6f8ffu}};
  for (const auto& f : faces) ctx.fill_triangle(BLTriangle(f.a.x, f.a.y, f.b.x, f.b.y, f.c.x, f.c.y), BLRgba32(f.color));
}

void drawPlotter(const Scene& s) {  // pen on paper
  auto& ctx = s.ctx;
  const BLRgba32 thin(0x90f2e8cfu), pen(Plotter::paper);
  ctx.set_stroke_width(1.0);
  ctx.stroke_line(0, kWaveY + 0.5, kW, kWaveY + 0.5, BLRgba32(0x5093b3a5u));
  for (double x = 2.5; x < kW; x += 6.0) ctx.stroke_line(x, kWaveY - 2.0, x, kWaveY + 3.0, BLRgba32(0x7093b3a5u));
  for (const auto& c : {BLPoint(6.5, 6.5), BLPoint(69.5, 6.5), BLPoint(6.5, 112.5), BLPoint(69.5, 112.5)}) {
    ctx.stroke_line(c.x - 4.0, c.y, c.x + 4.0, c.y, thin);
    ctx.stroke_line(c.x, c.y - 4.0, c.x, c.y + 4.0, thin);
  }
  ctx.set_stroke_join(BL_STROKE_JOIN_ROUND);
  ctx.set_stroke_width(1.1);
  ctx.stroke_path(wavePath(kWaveY + 1.5, 24.0, 7.0, s.phase - 0.5), BLRgba32(s.accent));
  ctx.set_stroke_width(1.5);
  ctx.stroke_path(wavePath(kWaveY, 27.0, 7.0, s.phase), BLRgba32(0xffff633eu));
  const BLPath outline = plugOutline(8.0, kH + 4.0);
  ctx.fill_path(outline, BLRgba32(0xff102d30u));
  ctx.save();
  ctx.clip_to_rect(BLRect(kCx - 9.0, 64.0, 18.0, 36.0));
  ctx.set_stroke_width(1.0);
  for (double k = -20.0; k < 40.0; k += s.lit ? 3.0 : 4.5) ctx.stroke_line(kCx - 9.0, 64.0 + k + 18.0, kCx + 9.0, 64.0 + k, pen);
  ctx.restore();
  ctx.set_stroke_width(1.4);
  ctx.stroke_path(outline, pen);
  for (const double y : {21.0, 31.0, 58.0, 64.0}) ctx.stroke_line(kCx - plugAt(y - 0.6).half, y, kCx + plugAt(y - 0.6).half, y, pen);
}

void drawVector(const Scene& s) {  // stacked traces
  auto& ctx = s.ctx;
  ctx.set_stroke_join(BL_STROKE_JOIN_ROUND);
  const uint32_t back = 0xff1b1b1fu;
  ctx.fill_round_rect(BLRoundRect(0.0, 0.0, kW, kH, 4.0), BLRgba32(back));
  for (int i = 0; i < 13; ++i) {
    const double y = 27.0 + i * 7.2, near = 1.0 - std::abs(i - 6) / 7.5;
    BLPath p;
    for (double x = 2.0; x <= kW - 2.0; x += 1.0) {
      const double d = (x - kCx) / 15.0, bell = std::exp(-d * d * 0.9);
      const double h = near * bell * (10.0 + 7.0 * std::sin(x * 0.42 + i * 1.7 + s.phase) + 4.0 * std::sin(x * 0.9 - i * 2.3));
      x == 2.0 ? p.move_to(x, y - h) : p.line_to(x, y - h);
    }
    BLPath body = p;
    body.line_to(kW - 2.0, y + 1.0);
    body.line_to(2.0, y + 1.0);
    body.close();
    ctx.fill_path(body, BLRgba32(back));
    const bool hot = i == 6 || (s.lit && i % 2 == 0);
    ctx.set_stroke_width(hot ? 1.8 : 1.1);
    ctx.stroke_path(p, BLRgba32(hot ? s.accent : fade(0xffffffffu, 90.0 + 120.0 * near)));
  }
}

void drawOrbit(const Scene& s) {  // a planet with a modulated ring and a signal coming up to it
  auto& ctx = s.ctx;
  Orbit::stars(ctx, {0, 0, kW, kH}, 77, 26, 170);
  const double cy = 46.0, r = 17.0, tilt = -0.33;
  light(ctx, kCx, cy, 40.0, s.accent, s.lit ? 105 : 60);
  auto ring = [&](double from, double to, double grow) {
    BLPath p;
    for (double a = from; a <= to + 1e-6; a += 0.02) {
      const double k = 1.0 + grow + 0.085 * std::sin(a * 16.0 + s.phase) * (0.4 + 0.6 * std::abs(std::cos(a)));
      const double x = std::cos(a) * 34.0 * k, y = std::sin(a) * 10.5 * k;
      const BLPoint q(kCx + x * std::cos(tilt) - y * std::sin(tilt), cy + x * std::sin(tilt) + y * std::cos(tilt));
      a == from ? p.move_to(q) : p.line_to(q);
    }
    return p;
  };
  ctx.set_stroke_width(1.2);
  ctx.stroke_path(ring(kPi, 2.0 * kPi, 0.0), BLRgba32(fade(s.accent, 150)));
  BLGradient body(BLRadialGradientValues(kCx - 6.0, cy - 7.0, kCx, cy, r * 1.35));
  body.add_stop(0.0, BLRgba32(mix(s.accent, 0xffffffffu, 0.7)));
  body.add_stop(0.45, BLRgba32(s.accent));
  body.add_stop(1.0, BLRgba32(mix(s.accent, 0xff05060fu, 0.88)));
  ctx.fill_circle(kCx, cy, r, body);
  neon(ctx, ring(0.0, kPi, 0.0), s.accent, 1.4, s.lit ? 1.0 : 0.7);
  const double m = 0.9 + s.phase * 0.25, mx = std::cos(m) * 34.0, my = std::sin(m) * 10.5;
  const double sx = kCx + mx * std::cos(tilt) - my * std::sin(tilt), sy = cy + mx * std::sin(tilt) + my * std::cos(tilt);
  light(ctx, sx, sy, 8.0, 0xffffffffu, 160);
  ctx.fill_circle(sx, sy, 2.4, BLRgba32(0xffffffffu));
  for (int i = 0; i < 4; ++i) Orbit::arc(ctx, kCx, 122.0, 9.0 + i * 8.0, -kPi * 0.72, kPi * 0.44, 1.8, fade(mix(s.accent, 0xffffffffu, 0.3), 230.0 - i * 50.0));
  ctx.fill_circle(kCx, 119.0, 3.0, BLRgba32(0xffffffffu));
}

// Pixel themes: `cell` design pixels per dot, neighbours of one colour merge into one rectangle.
template <class Dot> void dots(BLContext& ctx, int cell, Dot dot) {
  const int w = static_cast<int>(kW) / cell, h = static_cast<int>(kH) / cell;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w;) {
      const uint32_t c = dot((x + 0.5) * cell, (y + 0.5) * cell, x, y);
      int run = 1;
      while (x + run < w && dot((x + run + 0.5) * cell, (y + 0.5) * cell, x + run, y) == c) ++run;
      if (c) ctx.fill_rect(BLRect(x * cell, y * cell, run * cell, cell), BLRgba32(c));
      x += run;
    }
}

void drawRawbit(const Scene& s) {  // terminal blocks: a level graph and a plug in two shades
  const uint32_t dim = mix(s.accent, 0xff0a0e16u, 0.62), pale = 0xffc6cfdeu, grey = 0xff5b6a86u;
  dots(s.ctx, 3, [&](double x, double y, int cx, int cy) -> uint32_t {
    const Slice p = plugAt(y);
    const double d = std::abs(x - kCx + 0.5);
    if (p.mat != Mat::None && d < std::max(p.half, 2.0)) {
      if (p.mat == Mat::Gap) return 0xff04060au;
      if (p.mat == Mat::Grip) return cy % 3 == 0 ? 0xff04060au : s.accent;
      if (p.mat == Mat::Cable) return grey;
      return x < kCx + 1.0 ? pale : grey;
    }
    if (d < p.half + 3.0) return 0;
    const double level = 30.0 * std::pow(std::abs(std::sin(2.0 * kPi * x / kW)), 0.7) * (0.55 + 0.45 * std::sin(cx * 1.9 + s.phase));
    const double off = std::abs(y - kWaveY);
    if (cx % 2 == 0 && off < std::max(level, 2.0)) return off > level * 0.6 && !s.lit ? dim : s.accent;
    return cy % 6 == 2 && cx % 2 ? 0xff1a2436u : 0u;
  });
}

void drawForge(const Scene& s) {  // hot steel, sparks at the tip, hazard stripes on the grip
  constexpr uint32_t steel[6] = {0xff14171bu, 0xff2b3037u, 0xff4c545eu, 0xff7d8793u, 0xffb4bdc7u, 0xffeef2f6u};
  const uint32_t deep = mix(s.accent, 0xff000000u, 0.55);
  dots(s.ctx, 2, [&](double x, double y, int cx, int cy) -> uint32_t {
    const Slice p = plugAt(y);
    const double nx = (x - kCx) / std::max(p.half, 1.0);
    if (p.mat != Mat::None && std::abs(nx) < 1.0) {
      if (p.mat == Mat::Gap) return steel[0];
      const double lit = 1.0 - std::abs(nx + 0.35) * 0.95 + ((cx + cy) & 1 ? 0.07 : -0.07);
      const int tone = std::clamp(static_cast<int>(lit * 6.0), 0, 5);
      if (p.mat == Mat::Grip) {
        const bool stripe = ((cx + cy) / 3) % 2 == 0;
        return stripe ? mix(0xfff0a020u, 0xff000000u, 0.62 - tone * 0.12) : steel[std::clamp(tone - 3, 0, 2)];
      }
      if (p.mat == Mat::Cable) return steel[std::clamp(tone - 2, 0, 3)];
      return y < 24.0 && tone > 1 ? mix(steel[tone], 0xffff8a2au, 0.45) : steel[tone];
    }
    if (std::abs(x - kCx) < p.half + 2.0 && p.mat != Mat::None) return steel[0];
    double gap = 99.0;
    for (double q = -2.0; q <= 2.0; q += 0.5) gap = std::min(gap, std::hypot(q, kWaveY - wave(x + q, 27.0, 5.0, s.phase) - y));
    if (gap < 1.3) return mix(s.accent, 0xffffffffu, 0.45);
    if (gap < 2.8) return s.accent;
    if (gap < (s.lit ? 6.0 : 4.2) && ((cx + cy) & 1)) return deep;
    const double a = std::atan2(y - 12.0, x - kCx), far = std::hypot(y - 12.0, x - kCx);
    if (y < 24.0 && far > 9.0 && far < 19.0 && (cx * 7 + cy * 13 + static_cast<int>(a * 3.0)) % 11 == 0) return cx % 2 ? 0xffffc04au : 0xffff7a1au;
    return 0;
  });
}

void drawNova(const Scene& s) {  // dithered energy around a sealed connector
  constexpr int w = static_cast<int>(kW), h = static_cast<int>(kH);
  const Nova::Tone tone = Nova::toneOf(s.accent);
  BLImageData d = s.rt.nova->scratch(w, h);
  for (int y = 0; y < h; ++y) {
    auto* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(d.pixel_data) + intptr_t(y) * d.stride);
    const Slice p = plugAt(y + 0.5);
    for (int x = 0; x < w; ++x) {
      const float th = Nova::bayer(x, y);
      const double dx = x + 0.5 - kCx, nx = dx / std::max(p.half, 1.0);
      if (p.mat != Mat::None && std::abs(nx) < 1.0) {
        const int shade = static_cast<int>((1.0 - std::abs(nx + 0.4) * 0.8) * 9.0 + th * 1.4 - 0.7);
        const bool port = p.mat == Mat::Grip && std::abs(dx) < 3.6 && y >= 68 && y < 98;
        if (port) row[x] = Nova::emit(tone, static_cast<float>((y / 4) % 2 ? 0.25 : 0.62 + 0.25 * std::sin(y * 0.35 - s.phase) + (s.lit ? 0.12 : 0.0)), th);
        else if (p.mat == Mat::Gap || std::abs(dx) > p.half - 1.0) row[x] = 0xff05080eu;
        else if (p.mat == Mat::Cable) row[x] = Nova::steel(shade / 2);
        else row[x] = Nova::steel(p.mat == Mat::Grip ? shade * 2 / 3 : shade);
        continue;
      }
      double gap = 99.0;
      for (double q = -3.0; q <= 3.0; q += 0.5) gap = std::min(gap, std::hypot(q, kWaveY - wave(x + 0.5 + q, 27.0, 5.0, s.phase) - y - 0.5));
      const double e = gap < 1.0 ? 1.0 : 0.62 * std::exp(-(gap - 1.0) / (s.lit ? 4.6 : 3.0));
      if (e > 0.14) row[x] = Nova::emit(tone, static_cast<float>(e), th);
    }
  }
}

void drawPicture(const Scene& s, PanelStyle style, double x, double y) {
  if (style == PanelStyle::Nova && s.rt.nova) {
    drawNova(s);
    s.rt.nova->blitScratch(s.ctx, static_cast<int>(x), static_cast<int>(y), static_cast<int>(kW), static_cast<int>(kH));
    return;
  }
  s.ctx.save();
  s.ctx.translate(x, y);
  s.ctx.clip_to_rect(BLRect(0, 0, kW, kH));
  switch (style) {
    case PanelStyle::Volt: drawVolt(s); break;
    case PanelStyle::Cockpit: drawCockpit(s); break;
    case PanelStyle::Plotter: drawPlotter(s); break;
    case PanelStyle::Vector: drawVector(s); break;
    case PanelStyle::Orbit: drawOrbit(s); break;
    case PanelStyle::PixelBios: drawRawbit(s); break;
    case PanelStyle::HardpixelPlate: drawForge(s); break;
    default: s.rt.pbrFinish == PbrFinish::CryoGlassLab ? drawCryo(s) : drawGunmetal(s); break;
  }
  s.ctx.restore();
}
}  // namespace

void UiApp::renderExtModTile(BLContext& ctx, const ResolvedTheme& rt, const RectF& r) {
  const std::string inst = model_.activeInstrumentId();
  const bool open = modSectionTab_ == ModSectionTab::ExtMod, hot = hoveredId_ == "mod.ext";
  bool signal = false;
  if (const auto tel = bridge_ ? bridge_->getTelemetry() : nullptr)
    signal = tel->extPeakL.load(std::memory_order_relaxed) > 0.002f || tel->extPeakR.load(std::memory_order_relaxed) > 0.002f;

  ButtonDrawSpec base;
  base.rect = r;
  base.hovered = hot;
  base.accent = rt.colors.accent;
  drawButton(ctx, themes_, rt, base);
  const double x = std::round(r.cx() - kW * 0.5), y = std::round(r.y + 7.0);
  drawPicture({ctx, rt, rt.colors.accent, signal ? std::fmod(totalTimeSec_ * 5.0, 8.0 * kPi) : 0.6, open || hot}, rt.panelStyle, x, y);

  const uint32_t ink = open ? mix(rt.colors.accent, 0xffffffffu, 0.45) : rt.colors.text;
  drawText(ctx, themes_.makeSansFont(12.0f, true), "EXT MOD", r.cx(), y + kH + 15.0, r.w - 8.0, ink, TextAlign::Center);
  struct Lamp { const char* key; const char* name; uint32_t color; };
  constexpr Lamp lamps[3] = {{"extAm", "AM", 0xFF38BDF8u}, {"extRm", "RM", 0xFFFBBF24u}, {"extFm", "FM", 0xFFA855F7u}};
  const double step = std::round((r.w - 16.0) / 3.0), ly = std::round(r.bottom() - 32.0);
  for (int i = 0; i < 3; ++i) {
    const bool on = model_.getNum(inst, lamps[i].key, 0.0) > 0.0;
    const double lx = std::round(r.cx() + (i - 1) * step);
    ctx.fill_rect(BLRect(lx - 9.0, ly, 18.0, 3.0), BLRgba32(on ? lamps[i].color : fade(rt.colors.dim, 90)));
    drawText(ctx, themes_.makeMonoFont(8.0f, true), lamps[i].name, lx, ly + 13.0, step, on ? rt.colors.text : rt.colors.dim, TextAlign::Center);
  }
  if (open) {  // a frame in the instrument colour: this section is the one on screen
    ctx.set_stroke_width(2.0);
    if (rt.panelStyle == PanelStyle::Orbit) {  // cut corners, like the tile itself
      const double a = r.x + 1.0, b = r.y + 1.0, c = r.right() - 1.0, d = r.bottom() - 1.0, k = 6.0;
      const BLPoint cut[] = {{a + k, b}, {c, b}, {c, d - k}, {c - k, d}, {a, d}, {a, b + k}};
      ctx.stroke_polygon(BLArrayView<BLPoint>{cut, 6}, BLRgba32(rt.colors.accent));
    } else if (rt.panelStyle == PanelStyle::Nova) ctx.stroke_round_rect(BLRoundRect(r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0, 7.0), BLRgba32(rt.colors.accent));
    else if (rt.pixelNearestFilter) ctx.stroke_rect(BLRect(r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0), BLRgba32(rt.colors.accent));
    else ctx.stroke_round_rect(BLRoundRect(r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0, 4.0), BLRgba32(rt.colors.accent));
  }
  registerCustomHit(r, "mod.ext", tr("EXT MOD: play the synth with another sound", "EXT MOD: steruj syntezatorem innym dźwiękiem"),
                    tr("Use an external signal (guitar, voice, drums) to modulate the synth with AM, ring mod and FM, sample by sample. Click again to go back.",
                       "Sygnał z zewnątrz (gitara, głos, bębny) moduluje syntezator przez AM, ring mod i FM, próbka po próbce. Drugie kliknięcie wraca."),
                    [this, open](double, double, int btn, Modifiers) {
                      if (btn != 0) return;
                      modSectionTab_ = open ? ModSectionTab::All : ModSectionTab::ExtMod;
                      macroScrollX_ = 0.0;
                      modScrollY_ = 0.0;
                      dirty_ = true;
                    });
}
}  // namespace VibeVolt::Ui
