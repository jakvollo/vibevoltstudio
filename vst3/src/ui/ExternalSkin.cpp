#include "ExternalSkin.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

namespace VibeVolt::Ui {
namespace {

using json = nlohmann::json;
using namespace SkinKit;

std::string lowerCopy(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

uint32_t jColor(const json& j, const char* key, uint32_t fallback) {
  if (!j.is_object() || !j.contains(key)) return fallback;
  const auto& v = j[key];
  if (v.is_string()) return ThemeEngine::parseColor(v.get<std::string>(), fallback);
  if (v.is_number_unsigned()) return v.get<uint32_t>();
  return fallback;
}

bool jColorOpt(const json& j, const char* key, std::optional<uint32_t>& out) {
  if (!j.is_object() || !j.contains(key)) return false;
  const uint32_t c = jColor(j, key, 0u);
  if (c != 0u) { out = c; return true; }
  return false;
}

std::string jStr(const json& j, const char* key, const std::string& fb = {}) {
  if (!j.is_object() || !j.contains(key) || !j[key].is_string()) return fb;
  return j[key].get<std::string>();
}

double jNum(const json& j, const char* key, double fb) {
  if (!j.is_object() || !j.contains(key) || !j[key].is_number()) return fb;
  return j[key].get<double>();
}

int jInt(const json& j, const char* key, int fb) {
  if (!j.is_object() || !j.contains(key) || !j[key].is_number()) return fb;
  return j[key].get<int>();
}

bool jBool(const json& j, const char* key, bool fb) {
  if (!j.is_object() || !j.contains(key) || !j[key].is_boolean()) return fb;
  return j[key].get<bool>();
}

std::array<double, 4> jSlice(const json& j, const char* key, std::array<double, 4> fb = {0, 0, 0, 0}) {
  if (!j.is_object() || !j.contains(key)) return fb;
  const auto& v = j[key];
  if (v.is_number()) {
    const double d = std::max(0.0, v.get<double>());
    return {d, d, d, d};
  }
  if (v.is_array()) {
    if (v.size() == 2 && v[0].is_number() && v[1].is_number()) {
      const double h = std::max(0.0, v[0].get<double>());
      const double vv = std::max(0.0, v[1].get<double>());
      return {h, vv, h, vv};
    }
    if (v.size() >= 4) {
      return {std::max(0.0, v[0].get<double>()), std::max(0.0, v[1].get<double>()),
              std::max(0.0, v[2].get<double>()), std::max(0.0, v[3].get<double>())};
    }
  }
  return fb;
}

const Skin* resolveBaseSkin(const std::string& name) {
  const std::string l = lowerCopy(name);
  if (l == "volt" || l == "builtin-volt") return voltSkin();
  if (l == "cockpit" || l == "builtin-cockpit") return cockpitSkin();
  if (l == "novabit" || l == "nova" || l == "builtin-novabit") return novaSkin();
  if (l == "vector" || l == "builtin-cyber-matrix") return vectorSkin();
  return nullptr;
}

struct SpriteRef {
  int imgIdx = -1;
  std::array<double, 4> slice{0, 0, 0, 0}; // left, top, right, bottom in source pixels
  int frames = 1;
  bool verticalStrip = false;
  bool valid() const noexcept { return imgIdx >= 0; }
};

struct KnobVariantCfg {
  std::string name;
  std::vector<std::string> keywords;
  SpriteRef shadow;
  SpriteRef base;
  SpriteRef body;
  SpriteRef lightOverlay;
  SpriteRef pointer;
  bool rotateBody = false; // true = rotate single body image; false = static or filmstrip frames
  bool rotatePointer = true;
  double startDeg = 135.0;
  double sweepDeg = 270.0;
  double bodyScale = 1.0;
  double shadowScale = 1.16;
  double shadowOffX = 0.0;
  double shadowOffY = 1.5;
  std::string ringStyle = "glow"; // glow | slot | solid | ticks | none
  double ringRadius = 1.18;
  double ringWidth = 2.6;
  std::string modStyle = "slot";  // slot | arc | dot | none
  uint32_t pointerColor = 0xFFF8FAFCu;
  double pointerWidth = 2.2;
  double pointerStart = 0.24;
  double pointerEnd = 0.84;
  bool idlePulse = false;
};

struct FaderAxisCfg {
  SpriteRef track;
  SpriteRef capShadow;
  SpriteRef cap;
  SpriteRef capHover;
  SpriteRef capActive;
  double capWidth = 0.0;  // 0 = auto
  double capHeight = 0.0; // 0 = auto
  double trackWidth = 8.0;
  double trackInset = 10.0;
  double animFps = 0.0;   // > 0 loops track.frames smoothly
  std::string fillStyle = "glow"; // glow | slot | bar | segments | none
  std::string modStyle = "slot";  // slot | bar | none
  bool capCoversLight = true;
};

struct FaderVariantCfg {
  std::string name;
  std::vector<std::string> keywords;
  FaderAxisCfg vert;
  FaderAxisCfg horiz;
};

struct PlateCfg {
  SpriteRef image;
  double opacity = 1.0;
  bool stretch = true;
  std::optional<uint32_t> accentOverride;
};

} // namespace

struct ExternalSkin::Impl {
  const Skin* base = nullptr;

  // Color & palette configuration
  std::string colorPolicy = "inherit"; // inherit | force | enamel | tint
  std::optional<uint32_t> bg, panel, sectionBg, header, border, cheek;
  std::optional<uint32_t> accent, accent2, text, dim, lcdBg, lcdText;
  std::optional<uint32_t> lightPanel, lightSectionBg, lightBorder, lightText, lightDim;
  std::optional<uint32_t> noteInkPlaying, noteInkRest, noteInkNormal;
  float plateTintStrength = 0.24f;

  // Global animation state
  double animFps = 14.0;
  double animPhaseSec = 0.0;
  double animAccum = 0.0;
  double mouseX = -9999.0;
  double mouseY = -9999.0;
  bool motionOn = true;

  // Live hit-wave pulses for HEX-V / drum pads (keyed by pad id)
  struct PadPulse {
    std::array<uint32_t, 3> lastHits{0, 0, 0};
    double age = 10.0;
    uint32_t color = 0;
  };
  mutable std::unordered_map<std::string, PadPulse> padPulses;
  mutable bool anyPadPulseActive = false;

  // Live iris opening progress for patchbay sockets (keyed by rounded coord)
  mutable std::unordered_map<uint64_t, double> socketOpen;
  mutable bool anySocketMoving = false;

  // Per-frame section tracking (for perSection variant diversity like Novabit!)
  mutable std::string curSectionTitle;
  mutable int curSectionIndex = 0;
  mutable std::unordered_map<std::string, int> sectionVariantCache;

  // Loaded sprite images (owned per ExternalSkin instance — NEVER static!)
  std::vector<BLImage> images;
  std::unordered_map<std::string, int> imageIndexByPath;

  // Backdrop & Stage / Plates
  SpriteRef backdropImage;
  SpriteRef backdropTile;
  uint32_t backdropGradTop = 0;
  uint32_t backdropGradBot = 0;
  double footerHeight = 26.0;
  std::unordered_map<std::string, PlateCfg> plates;

  // Section Panel
  SpriteRef panelSprite;
  SpriteRef panelTile;
  double panelRadius = 5.0;
  double panelBorderWidth = 1.0;
  double panelTileOpacity = 0.25;
  bool panelShadow = true;
  // Corner Bolts
  SpriteRef boltSprite;
  double boltSize = 8.0;
  double boltInset = 5.0;
  std::string boltCorners = "none"; // all | bottom | top | none
  // Section Header
  std::string headerStyle = "bar"; // bar | line | tab | pill | recessed | volt | none
  SpriteRef headerSprite;
  double headerHeight = 20.0;
  bool headerGlyph = true;
  std::string headerAccentBar = "left"; // left | top | full | dot | none
  bool headerUppercase = true;
  std::optional<uint32_t> headerBgOverride;
  std::optional<uint32_t> headerTextOverride;
  std::optional<uint32_t> headerLineOverride;

  // Insets (Bar, Well, Pill, Strip, Stage)
  struct InsetCfg {
    SpriteRef sprite;
    std::optional<uint32_t> fill;
    std::optional<uint32_t> border;
    double radius = 4.0;
    bool enabled = false;
  };
  std::array<InsetCfg, 5> insets{};

  // Tooltip & OLED Window
  SpriteRef tipSprite;
  SpriteRef windowSprite;
  SpriteRef windowGlassOverlay;
  double windowGlassOpacity = 1.0;

  // Knobs
  std::vector<KnobVariantCfg> knobVariants;
  std::string knobAssign = "single"; // single | perSection | byRow

  // Faders
  std::vector<FaderVariantCfg> faderVariants;
  std::string faderAssign = "single"; // single | perSection

  // Performance Wheels
  SpriteRef wheelTrack;
  SpriteRef wheelThumb;

  // Buttons / Caps
  SpriteRef btnOff;
  SpriteRef btnHover;
  SpriteRef btnOn;
  SpriteRef btnShadow;
  bool btnLitTint = true;
  std::string btnLedBar = "none"; // top | bottom | left | dot | none
  double btnRadius = 3.5;

  // Toggles / Switches
  SpriteRef toggleOff;
  SpriteRef toggleHover;
  SpriteRef toggleOn;
  SpriteRef toggleShadow;
  bool toggleUseGlyph = true;

  // Selector & Dropdown
  SpriteRef selectorBg;
  SpriteRef dropdownBg;
  SpriteRef dropdownOpen;

  // Keybed
  SpriteRef keyWhiteUp;
  SpriteRef keyWhiteDown;
  SpriteRef keyBlackUp;
  SpriteRef keyBlackDown;
  SpriteRef keyBlackShadow;
  std::optional<uint32_t> keyPressTint;

  // Scrollbar
  SpriteRef sbTrack;
  SpriteRef sbLeft;
  SpriteRef sbLeftHover;
  SpriteRef sbRight;
  SpriteRef sbRightHover;
  SpriteRef sbThumbLeft;
  SpriteRef sbThumbMid;
  SpriteRef sbThumbRight;
  bool sbAccentBar = true;

  // Sequencer Steps, Note Fields, Channel Keys
  SpriteRef stepOff;
  SpriteRef stepOn;
  SpriteRef stepPlaying;
  SpriteRef noteNormal;
  SpriteRef notePlaying;
  SpriteRef noteRest;
  SpriteRef noteStrong;
  SpriteRef chanKeyOff;
  SpriteRef chanKeyOn;

  // Pads & HEX-V
  SpriteRef padBoxOff;
  SpriteRef padBoxHot;
  SpriteRef padBoxSel;
  SpriteRef padHexOff;
  SpriteRef padHexHot;
  SpriteRef padHexSel;
  bool padHitWave = true;

  // Patchbay Sockets & Field
  SpriteRef socketClosed;
  SpriteRef socketActive;
  SpriteRef socketIris; // multi-frame iris filmstrip (frames >= 2)
  double socketRadius = 11.0;
  SpriteRef patchFieldImg;

  int loadImage(const PackAssetSource& src, const std::string& relPath) {
    if (relPath.empty()) return -1;
    const std::string key = ZipArchive::normalizePath(relPath);
    if (auto it = imageIndexByPath.find(key); it != imageIndexByPath.end()) return it->second;
    std::vector<uint8_t> bytes;
    if (!src.readBytes(relPath, bytes) || bytes.empty()) return -1;
    BLImage img;
    if (img.read_from_data(bytes.data(), bytes.size()) != BL_SUCCESS || img.is_empty()) return -1;
    const int idx = static_cast<int>(images.size());
    images.push_back(std::move(img));
    imageIndexByPath[key] = idx;
    return idx;
  }

  SpriteRef parseSprite(const PackAssetSource& src, const json& node) {
    SpriteRef out;
    if (node.is_string()) {
      out.imgIdx = loadImage(src, node.get<std::string>());
      return out;
    }
    if (!node.is_object()) return out;
    const std::string path = jStr(node, "image", jStr(node, "path", jStr(node, "file")));
    out.imgIdx = loadImage(src, path);
    out.slice = jSlice(node, "slice", {0, 0, 0, 0});
    out.frames = std::max(1, jInt(node, "frames", 1));
    out.verticalStrip = (lowerCopy(jStr(node, "strip", "horizontal")) == "vertical");
    return out;
  }

  SpriteRef parseSpriteKey(const PackAssetSource& src, const json& obj, const char* key) {
    if (!obj.is_object() || !obj.contains(key)) return {};
    return parseSprite(src, obj[key]);
  }

  // Draw a sprite (single frame or specific filmstrip frame) with optional 9-slice & nearest/bilinear quality.
  void drawSprite(BLContext& ctx, const SpriteRef& ref, const RectF& dst, bool nearest, int frameIdx = 0, double alphaScale = 1.0) const {
    if (!ref.valid() || dst.w <= 0.5 || dst.h <= 0.5) return;
    const BLImage& img = images[static_cast<size_t>(ref.imgIdx)];
    const int fullW = img.width();
    const int fullH = img.height();
    if (fullW <= 0 || fullH <= 0) return;

    const int nFrames = std::max(1, ref.frames);
    const int fi = std::clamp(frameIdx, 0, nFrames - 1);
    int sx = 0, sy = 0, sw = fullW, sh = fullH;
    if (nFrames > 1) {
      if (ref.verticalStrip) {
        sh = std::max(1, fullH / nFrames);
        sy = fi * sh;
      } else {
        sw = std::max(1, fullW / nFrames);
        sx = fi * sw;
      }
    }

    ctx.save();
    if (alphaScale < 0.999) ctx.set_global_alpha(std::clamp(alphaScale, 0.0, 1.0));
    if (nearest) {
      ctx.set_pattern_quality(BL_PATTERN_QUALITY_NEAREST);
    }

    const double sl = ref.slice[0], st = ref.slice[1], sr = ref.slice[2], sb = ref.slice[3];
    const bool hasSlice = (sl > 0.0 || st > 0.0 || sr > 0.0 || sb > 0.0) &&
                          (sl + sr < sw) && (st + sb < sh);

    if (!hasSlice) {
      ctx.blit_image(BLRect(dst.x, dst.y, dst.w, dst.h), img, BLRectI(sx, sy, sw, sh));
    } else {
      // Scale down slice borders gracefully if destination box is smaller than border sum
      const double scaleX = (dst.w < sl + sr) ? (dst.w / std::max(1.0, sl + sr)) : 1.0;
      const double scaleY = (dst.h < st + sb) ? (dst.h / std::max(1.0, st + sb)) : 1.0;
      const double dl = sl * scaleX, dr = sr * scaleX;
      const double dt = st * scaleY, db = sb * scaleY;
      const double dwMid = std::max(0.0, dst.w - dl - dr);
      const double dhMid = std::max(0.0, dst.h - dt - db);

      const int isl = static_cast<int>(std::round(sl));
      const int ist = static_cast<int>(std::round(st));
      const int isr = static_cast<int>(std::round(sr));
      const int isb = static_cast<int>(std::round(sb));
      const int iswMid = std::max(1, sw - isl - isr);
      const int ishMid = std::max(1, sh - ist - isb);

      const double dx[3] = {dst.x, dst.x + dl, dst.x + dl + dwMid};
      const double dw[3] = {dl, dwMid, dr};
      const double dy[3] = {dst.y, dst.y + dt, dst.y + dt + dhMid};
      const double dh[3] = {dt, dhMid, db};

      const int isx[3] = {sx, sx + isl, sx + sw - isr};
      const int isw[3] = {isl, iswMid, isr};
      const int isy[3] = {sy, sy + ist, sy + sh - isb};
      const int ish[3] = {ist, ishMid, isb};

      for (int r = 0; r < 3; ++r) {
        if (dh[r] <= 0.1 || ish[r] <= 0) continue;
        for (int c = 0; c < 3; ++c) {
          if (dw[c] <= 0.1 || isw[c] <= 0) continue;
          ctx.blit_image(BLRect(dx[c], dy[r], dw[c], dh[r]), img, BLRectI(isx[c], isy[r], isw[c], ish[r]));
        }
      }
    }
    ctx.restore();
  }

  void drawTiled(BLContext& ctx, const SpriteRef& ref, const RectF& dst, double alphaScale = 1.0) const {
    if (!ref.valid() || dst.w <= 0.5 || dst.h <= 0.5) return;
    const BLImage& img = images[static_cast<size_t>(ref.imgIdx)];
    if (img.is_empty()) return;
    BLPattern pat(img, BL_EXTEND_MODE_REPEAT);
    pat.translate(dst.x, dst.y);
    ctx.save();
    if (alphaScale < 0.999) ctx.set_global_alpha(std::clamp(alphaScale, 0.0, 1.0));
    ctx.fill_rect(BLRect(dst.x, dst.y, dst.w, dst.h), pat);
    ctx.restore();
  }

  void drawRotatedSprite(BLContext& ctx, const SpriteRef& ref, double cx, double cy, double w, double h,
                         double angleRad, bool nearest, int frameIdx = 0) const {
    if (!ref.valid() || w <= 0.5 || h <= 0.5) return;
    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(angleRad);
    drawSprite(ctx, ref, {-w * 0.5, -h * 0.5, w, h}, nearest, frameIdx, 1.0);
    ctx.restore();
  }

  const KnobVariantCfg* pickKnobVariant(const std::string& labelStr, const RectF& rect) const {
    if (knobVariants.empty()) return nullptr;
    if (knobVariants.size() == 1 || knobAssign == "single") return &knobVariants[0];

    const std::string upperLbl = lowerCopy(labelStr);
    const std::string upperSec = lowerCopy(curSectionTitle);
    for (const auto& kv : knobVariants) {
      for (const auto& kw : kv.keywords) {
        const std::string lkw = lowerCopy(kw);
        if (!lkw.empty() && (upperSec.find(lkw) != std::string::npos || upperLbl.find(lkw) != std::string::npos)) {
          return &kv;
        }
      }
    }
    if (knobAssign == "byRow") {
      const int row = std::max(0, static_cast<int>(std::floor(rect.y / 88.0)));
      return &knobVariants[static_cast<size_t>(row) % knobVariants.size()];
    }
    // perSection: deterministic non-repeating index per section title
    const std::string key = curSectionTitle.empty() ? std::to_string(curSectionIndex) : curSectionTitle;
    auto it = sectionVariantCache.find(key);
    if (it == sectionVariantCache.end()) {
      const int idx = static_cast<int>(sectionVariantCache.size()) % static_cast<int>(knobVariants.size());
      it = sectionVariantCache.emplace(key, idx).first;
    }
    return &knobVariants[static_cast<size_t>(it->second) % knobVariants.size()];
  }

  const FaderVariantCfg* pickFaderVariant(const std::string& labelStr) const {
    if (faderVariants.empty()) return nullptr;
    if (faderVariants.size() == 1 || faderAssign == "single") return &faderVariants[0];

    const std::string upperLbl = lowerCopy(labelStr);
    const std::string upperSec = lowerCopy(curSectionTitle);
    for (const auto& fv : faderVariants) {
      for (const auto& kw : fv.keywords) {
        const std::string lkw = lowerCopy(kw);
        if (!lkw.empty() && (upperSec.find(lkw) != std::string::npos || upperLbl.find(lkw) != std::string::npos)) {
          return &fv;
        }
      }
    }
    const std::string key = "f:" + (curSectionTitle.empty() ? std::to_string(curSectionIndex) : curSectionTitle);
    auto it = sectionVariantCache.find(key);
    if (it == sectionVariantCache.end()) {
      const int idx = static_cast<int>(sectionVariantCache.size()) % static_cast<int>(faderVariants.size());
      it = sectionVariantCache.emplace(key, idx).first;
    }
    return &faderVariants[static_cast<size_t>(it->second) % faderVariants.size()];
  }
};

bool probeExternalSkinManifest(const std::filesystem::path& path,
                               bool isArchive,
                               ExternalSkinManifestSummary& out) {
  PackAssetSource src;
  if (isArchive ? !src.openArchive(path) : !src.openFolder(path)) return false;
  std::string raw;
  if (!src.readText("skin.json", raw)) return false;
  try {
    json j = json::parse(raw);
    if (!j.is_object()) return false;
    out = ExternalSkinManifestSummary{};
    out.sourcePath = path;
    out.isArchive = isArchive;
    const std::string stem = isArchive ? path.stem().string() : path.filename().string();
    out.id = jStr(j, "id", "ext-" + stem);
    out.name = jStr(j, "name", stem);
    out.author = jStr(j, "author", isArchive ? "External .vvtheme" : "External Skin");
    out.version = jStr(j, "version", "1.0");
    out.pixelNearest = jBool(j, "pixelNearest", false);
    out.useBitmapFont = jBool(j, "bitmapFont", false);
    out.singleFace = jBool(j, "singleFace", false);
    if (j.contains("fonts") && j["fonts"].is_object()) {
      const auto& fj = j["fonts"];
      out.useMonoUiFont = jBool(fj, "useMono", false);
      if (fj.contains("scale") && fj["scale"].is_number()) {
        out.fontScale = std::clamp(fj["scale"].get<float>(), 0.80f, 1.25f);
      }
    }
    if (j.contains("uiScale") && j["uiScale"].is_number()) {
      out.uiScale = std::clamp(j["uiScale"].get<float>(), 0.75f, 1.50f);
    }
    out.animated = jBool(j, "animated", false) ||
                   (j.contains("animation") && j["animation"].is_object() && jBool(j["animation"], "enabled", true));
    return true;
  } catch (...) {
    return false;
  }
}

ExternalSkin::ExternalSkin()
    : Skin(0xFFF1F5F9u, 0xFF0A0D12u, 0xFF1A1F28u, 0xFF94A3B8u, 0xFF334155u, 2, false),
      impl_(std::make_unique<Impl>()) {}

ExternalSkin::~ExternalSkin() = default;

void ExternalSkin::unload() {
  loaded_ = false;
  packId_.clear();
  lastError_.clear();
  hasSansFont_ = false;
  hasSansBoldFont_ = false;
  hasMonoFont_ = false;
  sansFace_.reset();
  sansBoldFace_.reset();
  monoFace_.reset();
  fontScale_ = 1.0f;
  singleFace_ = false;
  bitmapFont_ = false;
  pixelNearest_ = false;
  animated_ = false;
  impl_ = std::make_unique<Impl>();
}

bool ExternalSkin::load(const std::filesystem::path& sourcePath, bool isArchive, const std::string& packId) {
  unload();
  PackAssetSource src;
  if (isArchive ? !src.openArchive(sourcePath) : !src.openFolder(sourcePath)) {
    lastError_ = "Cannot open external skin source";
    return false;
  }
  std::string raw;
  if (!src.readText("skin.json", raw)) {
    lastError_ = "Missing skin.json";
    return false;
  }

  try {
    json j = json::parse(raw);
    if (!j.is_object()) {
      lastError_ = "skin.json root must be an object";
      return false;
    }

    auto& d = *impl_;
    d.base = resolveBaseSkin(jStr(j, "extends", "volt"));

    // Copy base Skin metrics/flags first, then apply manifest overrides
    if (d.base) {
      ink = d.base->ink;
      glass = d.base->glass;
      tip = d.base->tip;
      idle = d.base->idle;
      off = d.base->off;
      tone = d.base->tone;
      frameless = d.base->frameless;
      plugOpens = d.base->plugOpens;
      keyInk = d.base->keyInk;
      sheet = d.base->sheet;
    }

    frameless = jBool(j, "frameless", frameless);
    sheet = jBool(j, "sheet", sheet);
    plugOpens = jBool(j, "plugOpens", plugOpens);
    tone = jInt(j, "tone", tone);
    pixelNearest_ = jBool(j, "pixelNearest", false);
    bitmapFont_ = jBool(j, "bitmapFont", false);
    singleFace_ = jBool(j, "singleFace", false);

    // Colors / Palette
    if (j.contains("colors") && j["colors"].is_object()) {
      const auto& cj = j["colors"];
      d.colorPolicy = lowerCopy(jStr(cj, "policy", jStr(j, "colorPolicy", "inherit")));
      d.plateTintStrength = static_cast<float>(std::clamp(jNum(cj, "plateTint", 0.24), 0.0, 1.0));
      jColorOpt(cj, "bg", d.bg);
      jColorOpt(cj, "panel", d.panel);
      jColorOpt(cj, "sectionBg", d.sectionBg);
      jColorOpt(cj, "header", d.header);
      jColorOpt(cj, "border", d.border);
      jColorOpt(cj, "cheek", d.cheek);
      jColorOpt(cj, "accent", d.accent);
      jColorOpt(cj, "accent2", d.accent2);
      jColorOpt(cj, "text", d.text);
      jColorOpt(cj, "dim", d.dim);
      jColorOpt(cj, "lcdBg", d.lcdBg);
      jColorOpt(cj, "lcdText", d.lcdText);
      ink = jColor(cj, "ink", d.text.value_or(ink));
      glass = jColor(cj, "glass", d.lcdBg.value_or(glass));
      tip = jColor(cj, "tip", tip);
      idle = jColor(cj, "idle", idle);
      off = jColor(cj, "off", off);
      keyInk = jColor(cj, "keyInk", keyInk);
      jColorOpt(cj, "noteInk", d.noteInkNormal);
      jColorOpt(cj, "noteInkPlaying", d.noteInkPlaying);
      jColorOpt(cj, "noteInkRest", d.noteInkRest);
    }
    if (j.contains("lightPlate") && j["lightPlate"].is_object()) {
      const auto& lj = j["lightPlate"];
      jColorOpt(lj, "panel", d.lightPanel);
      jColorOpt(lj, "sectionBg", d.lightSectionBg);
      jColorOpt(lj, "border", d.lightBorder);
      jColorOpt(lj, "text", d.lightText);
      jColorOpt(lj, "dim", d.lightDim);
    }

    // Fonts (loaded straight from folder or .vvtheme/.zip memory!)
    auto loadFont = [&](const std::string& rel, BLFontFace& face, bool& flag) {
      if (rel.empty()) return;
      std::vector<uint8_t> bytes;
      if (!src.readBytes(rel, bytes) || bytes.empty()) return;
      BLFontData fd;
      if (fd.create_from_data(bytes.data(), bytes.size()) != BL_SUCCESS) return;
      flag = (face.create_from_data(fd, 0) == BL_SUCCESS);
    };
    if (j.contains("fonts") && j["fonts"].is_object()) {
      const auto& fj = j["fonts"];
      loadFont(jStr(fj, "sans"), sansFace_, hasSansFont_);
      loadFont(jStr(fj, "sansBold"), sansBoldFace_, hasSansBoldFont_);
      loadFont(jStr(fj, "mono"), monoFace_, hasMonoFont_);
      fontScale_ = static_cast<float>(std::clamp(jNum(fj, "scale", 1.0), 0.75, 1.30));
    }

    // Animation
    if (j.contains("animation") && j["animation"].is_object()) {
      const auto& aj = j["animation"];
      animated_ = jBool(aj, "enabled", true);
      d.animFps = std::clamp(jNum(aj, "fps", 14.0), 1.0, 60.0);
    } else if (jBool(j, "animated", false)) {
      animated_ = true;
    }

    // Backdrop & Stage / Plates
    if (j.contains("backdrop") && j["backdrop"].is_object()) {
      const auto& bj = j["backdrop"];
      d.backdropImage = d.parseSpriteKey(src, bj, "image");
      d.backdropTile = d.parseSpriteKey(src, bj, "tile");
      d.backdropGradTop = jColor(bj, "gradientTop", 0u);
      d.backdropGradBot = jColor(bj, "gradientBottom", 0u);
    }
    if (j.contains("stage") && j["stage"].is_object()) {
      d.footerHeight = std::clamp(jNum(j["stage"], "footerHeight", 26.0), 0.0, 40.0);
    }
    if (j.contains("plates") && j["plates"].is_object()) {
      for (auto it = j["plates"].begin(); it != j["plates"].end(); ++it) {
        PlateCfg pc;
        if (it.value().is_string()) {
          pc.image = d.parseSprite(src, it.value());
        } else if (it.value().is_object()) {
          pc.image = d.parseSprite(src, it.value());
          pc.opacity = std::clamp(jNum(it.value(), "opacity", 1.0), 0.0, 1.0);
          pc.stretch = jBool(it.value(), "stretch", true);
          jColorOpt(it.value(), "accent", pc.accentOverride);
        }
        if (pc.image.valid() || pc.accentOverride.has_value()) {
          d.plates[lowerCopy(it.key())] = std::move(pc);
        }
      }
    }

    // Section Panel, Bolts, and Header
    if (j.contains("panel") && j["panel"].is_object()) {
      const auto& pj = j["panel"];
      d.panelSprite = d.parseSprite(src, pj);
      d.panelTile = d.parseSpriteKey(src, pj, "tile");
      d.panelTileOpacity = std::clamp(jNum(pj, "tileOpacity", 0.25), 0.0, 1.0);
      d.panelRadius = std::clamp(jNum(pj, "radius", 5.0), 0.0, 24.0);
      d.panelBorderWidth = std::clamp(jNum(pj, "borderWidth", 1.0), 0.0, 4.0);
      d.panelShadow = jBool(pj, "shadow", true);
      if (pj.contains("bolts") && pj["bolts"].is_object()) {
        const auto& bj = pj["bolts"];
        d.boltSprite = d.parseSprite(src, bj);
        d.boltSize = std::clamp(jNum(bj, "size", 8.0), 4.0, 20.0);
        d.boltInset = std::clamp(jNum(bj, "inset", 5.0), 1.0, 16.0);
        d.boltCorners = lowerCopy(jStr(bj, "corners", d.boltSprite.valid() ? "all" : "none"));
      }
      if (pj.contains("header") && pj["header"].is_object()) {
        const auto& hj = pj["header"];
        d.headerStyle = lowerCopy(jStr(hj, "style", "bar"));
        d.headerSprite = d.parseSprite(src, hj);
        d.headerHeight = std::clamp(jNum(hj, "height", 20.0), 12.0, 32.0);
        d.headerGlyph = jBool(hj, "glyph", true);
        d.headerAccentBar = lowerCopy(jStr(hj, "accentBar", "left"));
        d.headerUppercase = jBool(hj, "uppercase", true);
        jColorOpt(hj, "bg", d.headerBgOverride);
        jColorOpt(hj, "text", d.headerTextOverride);
        jColorOpt(hj, "lineColor", d.headerLineOverride);
      }
    }

    // Insets
    if (j.contains("insets") && j["insets"].is_object()) {
      static constexpr const char* kSpotNames[5] = {"bar", "well", "pill", "strip", "stage"};
      for (int i = 0; i < 5; ++i) {
        if (!j["insets"].contains(kSpotNames[i]) || !j["insets"][kSpotNames[i]].is_object()) continue;
        const auto& ij = j["insets"][kSpotNames[i]];
        auto& ic = d.insets[static_cast<size_t>(i)];
        ic.enabled = true;
        ic.sprite = d.parseSprite(src, ij);
        jColorOpt(ij, "fill", ic.fill);
        jColorOpt(ij, "border", ic.border);
        ic.radius = std::clamp(jNum(ij, "radius", 4.0), 0.0, 16.0);
      }
    }

    // Tooltip & Window / OLED Glass
    if (j.contains("tooltip")) d.tipSprite = d.parseSprite(src, j["tooltip"]);
    if (j.contains("window") && j["window"].is_object()) {
      const auto& wj = j["window"];
      d.windowSprite = d.parseSprite(src, wj);
      d.windowGlassOverlay = d.parseSpriteKey(src, wj, "glassOverlay");
      d.windowGlassOpacity = std::clamp(jNum(wj, "glassOpacity", 1.0), 0.0, 1.0);
    }

    // Knobs (single or multi-variant like Novabit!)
    auto parseKnobVariant = [&](const json& kj) -> KnobVariantCfg {
      KnobVariantCfg kv;
      kv.name = jStr(kj, "name", "default");
      if (kj.contains("keywords") && kj["keywords"].is_array()) {
        for (const auto& kw : kj["keywords"]) if (kw.is_string()) kv.keywords.push_back(kw.get<std::string>());
      }
      kv.shadow = d.parseSpriteKey(src, kj, "shadow");
      kv.base = d.parseSpriteKey(src, kj, "base");
      if (!kv.base.valid()) kv.base = d.parseSpriteKey(src, kj, "housing");
      kv.body = d.parseSpriteKey(src, kj, "body");
      if (!kv.body.valid()) kv.body = d.parseSpriteKey(src, kj, "cap");
      kv.lightOverlay = d.parseSpriteKey(src, kj, "lightOverlay");
      kv.pointer = d.parseSpriteKey(src, kj, "pointer");
      kv.rotateBody = jBool(kj, "rotateBody", kv.body.valid() && kv.body.frames == 1 && !kv.pointer.valid());
      kv.rotatePointer = jBool(kj, "rotatePointer", true);
      kv.startDeg = jNum(kj, "startDeg", 135.0);
      kv.sweepDeg = jNum(kj, "sweepDeg", 270.0);
      kv.bodyScale = std::clamp(jNum(kj, "bodyScale", 1.0), 0.5, 1.6);
      kv.shadowScale = std::clamp(jNum(kj, "shadowScale", 1.16), 0.8, 2.0);
      kv.shadowOffX = jNum(kj, "shadowOffsetX", 0.0);
      kv.shadowOffY = jNum(kj, "shadowOffsetY", 1.5);
      kv.ringStyle = lowerCopy(jStr(kj, "ringStyle", "glow"));
      kv.ringRadius = std::clamp(jNum(kj, "ringRadius", 1.18), 0.8, 1.5);
      kv.ringWidth = std::clamp(jNum(kj, "ringWidth", 2.6), 0.8, 8.0);
      kv.modStyle = lowerCopy(jStr(kj, "modStyle", "slot"));
      kv.pointerColor = jColor(kj, "pointerColor", 0xFFF8FAFCu);
      kv.pointerWidth = std::clamp(jNum(kj, "pointerWidth", 2.2), 0.8, 6.0);
      kv.pointerStart = std::clamp(jNum(kj, "pointerStart", 0.24), 0.0, 0.9);
      kv.pointerEnd = std::clamp(jNum(kj, "pointerEnd", 0.84), 0.1, 1.15);
      kv.idlePulse = jBool(kj, "idlePulse", false);
      if (kv.idlePulse) animated_ = true;
      return kv;
    };
    if (j.contains("knob") && j["knob"].is_object()) {
      const auto& kj = j["knob"];
      d.knobAssign = lowerCopy(jStr(kj, "assign", "single"));
      if (kj.contains("variants") && kj["variants"].is_array() && !kj["variants"].empty()) {
        for (const auto& vj : kj["variants"]) {
          if (vj.is_object()) d.knobVariants.push_back(parseKnobVariant(vj));
        }
      } else {
        d.knobVariants.push_back(parseKnobVariant(kj));
      }
    }

    // Faders (strictly separate vertical & horizontal definitions + optional animated track filmstrips!)
    auto parseAxis = [&](const json& aj, bool vertical) -> FaderAxisCfg {
      FaderAxisCfg fa;
      fa.track = d.parseSpriteKey(src, aj, "track");
      fa.capShadow = d.parseSpriteKey(src, aj, "capShadow");
      fa.cap = d.parseSpriteKey(src, aj, "cap");
      fa.capHover = d.parseSpriteKey(src, aj, "capHover");
      fa.capActive = d.parseSpriteKey(src, aj, "capActive");
      fa.capWidth = jNum(aj, "capWidth", 0.0);
      fa.capHeight = jNum(aj, "capHeight", 0.0);
      fa.trackWidth = std::clamp(jNum(aj, "trackWidth", vertical ? 8.0 : 8.0), 2.0, 26.0);
      fa.trackInset = std::clamp(jNum(aj, "trackInset", vertical ? 10.0 : 10.0), 2.0, 28.0);
      fa.animFps = std::clamp(jNum(aj, "animFps", fa.track.frames > 1 ? d.animFps : 0.0), 0.0, 60.0);
      if (fa.animFps > 0.0 && fa.track.frames > 1) animated_ = true;
      fa.fillStyle = lowerCopy(jStr(aj, "fillStyle", "glow"));
      fa.modStyle = lowerCopy(jStr(aj, "modStyle", "slot"));
      fa.capCoversLight = jBool(aj, "capCoversLight", true);
      return fa;
    };
    auto parseFaderVariant = [&](const json& fj) -> FaderVariantCfg {
      FaderVariantCfg fv;
      fv.name = jStr(fj, "name", "default");
      if (fj.contains("keywords") && fj["keywords"].is_array()) {
        for (const auto& kw : fj["keywords"]) if (kw.is_string()) fv.keywords.push_back(kw.get<std::string>());
      }
      if (fj.contains("vertical") && fj["vertical"].is_object()) fv.vert = parseAxis(fj["vertical"], true);
      else fv.vert = parseAxis(fj, true);
      if (fj.contains("horizontal") && fj["horizontal"].is_object()) fv.horiz = parseAxis(fj["horizontal"], false);
      return fv;
    };
    if (j.contains("fader") && j["fader"].is_object()) {
      const auto& fj = j["fader"];
      d.faderAssign = lowerCopy(jStr(fj, "assign", "single"));
      if (fj.contains("variants") && fj["variants"].is_array() && !fj["variants"].empty()) {
        for (const auto& vj : fj["variants"]) {
          if (vj.is_object()) d.faderVariants.push_back(parseFaderVariant(vj));
        }
      } else {
        d.faderVariants.push_back(parseFaderVariant(fj));
      }
    }

    // Wheels
    if (j.contains("wheel") && j["wheel"].is_object()) {
      d.wheelTrack = d.parseSpriteKey(src, j["wheel"], "track");
      d.wheelThumb = d.parseSpriteKey(src, j["wheel"], "thumb");
    }

    // Buttons / Caps
    if (j.contains("button") && j["button"].is_object()) {
      const auto& bj = j["button"];
      d.btnOff = d.parseSpriteKey(src, bj, "off");
      d.btnHover = d.parseSpriteKey(src, bj, "hover");
      d.btnOn = d.parseSpriteKey(src, bj, "on");
      d.btnShadow = d.parseSpriteKey(src, bj, "shadow");
      d.btnLitTint = jBool(bj, "litTint", true);
      d.btnLedBar = lowerCopy(jStr(bj, "ledBar", "none"));
      d.btnRadius = std::clamp(jNum(bj, "radius", 3.5), 0.0, 14.0);
    }

    // Toggles
    if (j.contains("toggle") && j["toggle"].is_object()) {
      const auto& tj = j["toggle"];
      d.toggleOff = d.parseSpriteKey(src, tj, "off");
      d.toggleHover = d.parseSpriteKey(src, tj, "hover");
      d.toggleOn = d.parseSpriteKey(src, tj, "on");
      d.toggleShadow = d.parseSpriteKey(src, tj, "shadow");
      d.toggleUseGlyph = jBool(tj, "glyph", true);
    }

    // Selector & Dropdown
    if (j.contains("selector")) d.selectorBg = d.parseSprite(src, j["selector"]);
    if (j.contains("dropdown") && j["dropdown"].is_object()) {
      d.dropdownBg = d.parseSprite(src, j["dropdown"]);
      d.dropdownOpen = d.parseSpriteKey(src, j["dropdown"], "open");
    }

    // Keybed
    if (j.contains("keybed") && j["keybed"].is_object()) {
      const auto& kj = j["keybed"];
      d.keyWhiteUp = d.parseSpriteKey(src, kj, "whiteUp");
      d.keyWhiteDown = d.parseSpriteKey(src, kj, "whiteDown");
      d.keyBlackUp = d.parseSpriteKey(src, kj, "blackUp");
      d.keyBlackDown = d.parseSpriteKey(src, kj, "blackDown");
      d.keyBlackShadow = d.parseSpriteKey(src, kj, "blackShadow");
      jColorOpt(kj, "pressTint", d.keyPressTint);
    }

    // Scrollbar
    if (j.contains("scrollbar") && j["scrollbar"].is_object()) {
      const auto& sj = j["scrollbar"];
      d.sbTrack = d.parseSpriteKey(src, sj, "track");
      d.sbLeft = d.parseSpriteKey(src, sj, "left");
      d.sbLeftHover = d.parseSpriteKey(src, sj, "leftHover");
      d.sbRight = d.parseSpriteKey(src, sj, "right");
      d.sbRightHover = d.parseSpriteKey(src, sj, "rightHover");
      d.sbThumbLeft = d.parseSpriteKey(src, sj, "thumbLeft");
      d.sbThumbMid = d.parseSpriteKey(src, sj, "thumbMid");
      d.sbThumbRight = d.parseSpriteKey(src, sj, "thumbRight");
      d.sbAccentBar = jBool(sj, "accentBar", true);
    }

    // Steps, Note Fields, Channel Keys
    if (j.contains("step") && j["step"].is_object()) {
      d.stepOff = d.parseSpriteKey(src, j["step"], "off");
      d.stepOn = d.parseSpriteKey(src, j["step"], "on");
      d.stepPlaying = d.parseSpriteKey(src, j["step"], "playing");
    }
    if (j.contains("noteField") && j["noteField"].is_object()) {
      d.noteNormal = d.parseSpriteKey(src, j["noteField"], "normal");
      d.notePlaying = d.parseSpriteKey(src, j["noteField"], "playing");
      d.noteRest = d.parseSpriteKey(src, j["noteField"], "rest");
      d.noteStrong = d.parseSpriteKey(src, j["noteField"], "strong");
    }
    if (j.contains("channelKey") && j["channelKey"].is_object()) {
      d.chanKeyOff = d.parseSpriteKey(src, j["channelKey"], "off");
      d.chanKeyOn = d.parseSpriteKey(src, j["channelKey"], "on");
    }

    // Pads & HEX-V
    if (j.contains("pad") && j["pad"].is_object()) {
      const auto& pj = j["pad"];
      d.padBoxOff = d.parseSpriteKey(src, pj, "boxOff");
      d.padBoxHot = d.parseSpriteKey(src, pj, "boxHot");
      d.padBoxSel = d.parseSpriteKey(src, pj, "boxSelected");
      d.padHexOff = d.parseSpriteKey(src, pj, "hexOff");
      d.padHexHot = d.parseSpriteKey(src, pj, "hexHot");
      d.padHexSel = d.parseSpriteKey(src, pj, "hexSelected");
      d.padHitWave = jBool(pj, "hitWave", true);
    }

    // Patchbay Sockets & Field
    if (j.contains("socket") && j["socket"].is_object()) {
      const auto& sj = j["socket"];
      d.socketClosed = d.parseSpriteKey(src, sj, "closed");
      d.socketActive = d.parseSpriteKey(src, sj, "active");
      d.socketIris = d.parseSpriteKey(src, sj, "iris");
      d.socketRadius = std::clamp(jNum(sj, "radius", 11.0), 6.0, 22.0);
    }
    if (j.contains("patchField")) {
      d.patchFieldImg = d.parseSprite(src, j["patchField"]);
    }

    packId_ = packId;
    loaded_ = true;
    return true;
  } catch (const std::exception& e) {
    lastError_ = e.what();
    unload();
    return false;
  } catch (...) {
    lastError_ = "Unknown error parsing skin.json";
    unload();
    return false;
  }
}

bool ExternalSkin::tick(double dtSec, double mouseX, double mouseY, bool motionEnabled) noexcept {
  if (!loaded_ || !impl_) return false;
  auto& d = *impl_;
  d.mouseX = mouseX;
  d.mouseY = mouseY;
  d.motionOn = motionEnabled;

  bool dirty = false;
  if (d.anyPadPulseActive) {
    bool still = false;
    for (auto& [_, p] : d.padPulses) {
      if (p.age < 0.45) {
        p.age += dtSec;
        still = true;
        dirty = true;
      }
    }
    d.anyPadPulseActive = still;
  }
  if (d.anySocketMoving) {
    dirty = true;
    d.anySocketMoving = false;
  }
  if (animated_ && motionEnabled) {
    d.animPhaseSec += dtSec;
    d.animAccum += dtSec;
    const double step = 1.0 / std::max(1.0, d.animFps);
    if (d.animAccum >= step) {
      d.animAccum = std::fmod(d.animAccum, step);
      dirty = true;
    }
  }
  return dirty;
}

void ExternalSkin::palette(Palette& c) const {
  auto& d = *impl_;
  if (d.base) d.base->palette(c);

  if (d.colorPolicy == "enamel") {
    const EnamelRamp e = makeIndustrialEnamelRamp(c.accent);
    c.accent = e.base;
    c.accent2 = e.hi;
  } else if (d.colorPolicy == "tint") {
    Hsv h = toHsv(c.accent);
    const uint32_t tinted = fromHsv({h.h, std::min(0.45, h.s * 0.6), 0.16});
    c.sectionBg = mix(c.sectionBg, tinted, d.plateTintStrength);
    c.panel = mix(c.panel, tinted, d.plateTintStrength * 0.7f);
  }

  if (d.bg) c.bg = *d.bg;
  if (d.panel) c.panel = *d.panel;
  if (d.sectionBg) c.sectionBg = *d.sectionBg;
  if (d.header) c.header = *d.header;
  if (d.border) c.border = *d.border;
  if (d.cheek) c.cheek = *d.cheek;
  if (d.colorPolicy == "force") {
    if (d.accent) c.accent = *d.accent;
    if (d.accent2) c.accent2 = *d.accent2;
  } else {
    if (d.accent && c.accent == 0) c.accent = *d.accent;
    if (d.accent2 && c.accent2 == 0) c.accent2 = *d.accent2;
  }
  if (d.text) c.text = *d.text;
  if (d.dim) c.dim = *d.dim;
  if (d.lcdBg) c.lcdBg = *d.lcdBg;
  if (d.lcdText) c.lcdText = *d.lcdText;
}

void ExternalSkin::lightPlate(Palette& c) const {
  auto& d = *impl_;
  if (d.base) d.base->lightPlate(c);
  if (d.lightPanel) c.panel = *d.lightPanel;
  if (d.lightSectionBg) c.sectionBg = *d.lightSectionBg;
  if (d.lightBorder) c.border = *d.lightBorder;
  if (d.lightText) c.text = *d.lightText;
  if (d.lightDim) c.dim = *d.lightDim;
}

uint32_t ExternalSkin::capInk(const ResolvedTheme& rt, bool lit) const {
  if (lit) return lum(rt.colors.accent) > 0.56 ? 0xFF0E1117u : 0xFFF8FAFCu;
  return rt.colors.text;
}

Skin::Track ExternalSkin::faderTrack(const FaderDrawSpec& s) const {
  auto& d = *impl_;
  const auto* fv = d.pickFaderVariant(s.label);
  if (!fv && d.base) return d.base->faderTrack(s);
  const double inset = fv ? (s.vertical ? fv->vert.trackInset : fv->horiz.trackInset) : 10.0;
  if (!s.vertical) {
    return {s.rect.x + inset, std::max(s.rect.x + inset + 10.0, s.rect.right() - inset)};
  }
  const double top = s.rect.y + (s.showValueAbove ? 18.0 : 3.0);
  const double bot = s.rect.bottom() - (s.showLabelBelow && !s.label.empty() ? 17.0 : 3.0);
  const double half = std::min(inset, std::max(5.0, (bot - top) * 0.16));
  return {top + half, std::max(top + half + 12.0, bot - half)};
}

void ExternalSkin::backdrop(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, double w, double h) const {
  auto& d = *impl_;
  d.sectionVariantCache.clear();
  d.curSectionIndex = 0;
  d.curSectionTitle.clear();

  if (d.backdropImage.valid()) {
    d.drawSprite(ctx, d.backdropImage, {0, 0, w, h}, pixelNearest_);
    return;
  }
  if (d.backdropTile.valid()) {
    d.drawTiled(ctx, d.backdropTile, {0, 0, w, h});
    return;
  }
  if (d.backdropGradTop && d.backdropGradBot) {
    BLGradient g(BLLinearGradientValues(0, 0, 0, h));
    g.add_stop(0.0, BLRgba32(d.backdropGradTop));
    g.add_stop(1.0, BLRgba32(d.backdropGradBot));
    ctx.fill_rect(BLRect(0, 0, w, h), g);
    return;
  }
  if (d.base) {
    d.base->backdrop(ctx, themes, rt, w, h);
    return;
  }
  ctx.fill_rect(BLRect(0, 0, w, h), BLRgba32(rt.colors.bg));
}

RectF ExternalSkin::stage(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r, const std::string& name) const {
  auto& d = *impl_;
  const std::string plateKey = rt.plate ? lowerCopy(rt.plate) : std::string("default");
  const PlateCfg* pcfg = nullptr;
  if (auto it = d.plates.find(plateKey); it != d.plates.end()) pcfg = &it->second;
  else if (auto dit = d.plates.find("default"); dit != d.plates.end()) pcfg = &dit->second;

  if (pcfg && pcfg->image.valid()) {
    d.drawSprite(ctx, pcfg->image, r, pixelNearest_, 0, pcfg->opacity);
    if (sheet && d.footerHeight > 1.0 && !name.empty()) {
      const RectF foot{r.x, r.bottom() - d.footerHeight, r.w, d.footerHeight};
      ctx.fill_rect(box(foot), BLRgba32(alpha(rt.colors.header, 220)));
      line(ctx, foot.x, foot.y, foot.right(), foot.y, alpha(rt.colors.accent, 140), 1.0);
      label(ctx, themes, name, foot.x + 14.0, foot.cy(), foot.w - 28.0, 12.0f, rt.colors.text, TextAlign::Left);
      return {r.x, r.y, r.w, std::max(60.0, r.h - d.footerHeight)};
    }
    return r;
  }

  if (d.base) return d.base->stage(ctx, themes, rt, r, name);
  return r;
}

void ExternalSkin::panel(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r, const std::string& title, uint32_t accent) const {
  auto& d = *impl_;
  d.curSectionTitle = title;
  ++d.curSectionIndex;

  const uint32_t ac = accent ? accent : rt.colors.accent;
  const bool hasCustomPanel = d.panelSprite.valid() || d.panelTile.valid() || d.boltSprite.valid() || d.headerSprite.valid() || d.headerStyle != "inherit";
  if (!hasCustomPanel && d.base) {
    d.base->panel(ctx, themes, rt, r, title, ac);
    return;
  }

  if (!frameless) {
    if (d.panelSprite.valid()) {
      d.drawSprite(ctx, d.panelSprite, r, pixelNearest_);
    } else {
      if (d.panelShadow) {
        ctx.fill_round_rect(BLRoundRect(r.x + 1.5, r.y + 2.5, r.w, r.h, d.panelRadius), BLRgba32(0x55000000u));
      }
      ctx.fill_round_rect(BLRoundRect(r.x, r.y, r.w, r.h, d.panelRadius), BLRgba32(rt.colors.sectionBg));
      if (d.panelTile.valid()) {
        ctx.save();
        ctx.clip_to_rect(box(r));
        d.drawTiled(ctx, d.panelTile, r, d.panelTileOpacity);
        ctx.restore();
      }
      if (d.panelBorderWidth > 0.05) {
        frame(ctx, r, d.panelRadius, rt.colors.border, d.panelBorderWidth);
      }
    }
  }

  // Section header
  if (!title.empty() && r.w >= 30.0 && d.headerStyle != "none") {
    const double hh = d.headerHeight;
    const RectF hr{r.x + 2.0, r.y + 2.0, std::max(4.0, r.w - 4.0), hh};
    const uint32_t hBg = d.headerBgOverride.value_or(rt.colors.header);
    const uint32_t hTxt = d.headerTextOverride.value_or(rt.colors.text);
    const uint32_t hLine = d.headerLineOverride.value_or(alpha(ac, 165));

    if (d.headerSprite.valid()) {
      d.drawSprite(ctx, d.headerSprite, hr, pixelNearest_);
    } else if (d.headerStyle == "bar" || d.headerStyle == "recessed") {
      ctx.fill_round_rect(BLRoundRect(hr.x, hr.y, hr.w, hr.h, std::max(0.0, d.panelRadius - 2.0)), BLRgba32(hBg));
      line(ctx, hr.x + 2.0, hr.bottom(), hr.right() - 2.0, hr.bottom(), hLine, 1.0);
    } else if (d.headerStyle == "line" || frameless) {
      line(ctx, r.x + 4.0, r.y + hh, r.right() - 4.0, r.y + hh, hLine, 1.2);
    } else if (d.headerStyle == "pill" || d.headerStyle == "tab") {
      const BLFont tf = themes.makeSansFont(9.5f, true);
      const double tw = std::min(hr.w - 12.0, measureTextWidth(tf, title) + (d.headerGlyph ? 32.0 : 18.0));
      const RectF pill{r.x + 6.0, r.y + 3.0, tw, hh - 3.0};
      ctx.fill_round_rect(BLRoundRect(pill.x, pill.y, pill.w, pill.h, d.headerStyle == "pill" ? pill.h * 0.5 : 3.0), BLRgba32(hBg));
      frame(ctx, pill, d.headerStyle == "pill" ? pill.h * 0.5 : 3.0, hLine, 1.0);
    }

    // Accent bar / dot indicator
    double tx = r.x + ((d.boltSprite.valid() && (d.boltCorners == "all" || d.boltCorners == "top")) ? (d.boltInset + d.boltSize + 6.0) : 9.0);
    if (d.headerAccentBar == "left") {
      ctx.fill_round_rect(BLRoundRect(tx - 4.0, hr.y + 3.0, 2.5, hr.h - 6.0, 1.2), BLRgba32(ac));
      tx += 4.0;
    } else if (d.headerAccentBar == "top") {
      ctx.fill_rect(BLRect(hr.x + 3.0, hr.y, hr.w - 6.0, 2.0), BLRgba32(ac));
    } else if (d.headerAccentBar == "dot") {
      ctx.fill_circle(tx + 2.0, hr.cy(), 2.8, BLRgba32(ac));
      tx += 9.0;
    } else if (d.headerAccentBar == "full") {
      ctx.fill_rect(BLRect(hr.x, hr.bottom() - 1.5, hr.w, 1.5), BLRgba32(ac));
    }

    if (d.headerGlyph && r.w > 96.0) {
      glyph(ctx, sectionGlyph(title), tx + 6.5, hr.cy(), 11.0, 7.0, ac, 1.4);
      tx += 17.0;
    }
    const double rightMargin = (d.boltSprite.valid() && (d.boltCorners == "all" || d.boltCorners == "top")) ? (d.boltInset + d.boltSize + 6.0) : 8.0;
    label(ctx, themes, title, tx, hr.cy(), std::max(16.0, r.right() - tx - rightMargin), 10.2f, hTxt, TextAlign::Left);
  }

  // Optional 3D/pixel corner bolt sprites (drawn on top of plate & header bar)
  if (d.boltSprite.valid() && d.boltCorners != "none" && r.w >= 72.0 && r.h >= 54.0) {
    const double bs = d.boltSize, ins = d.boltInset;
    const bool drawTop = (d.boltCorners == "all" || d.boltCorners == "top");
    const bool drawBot = (d.boltCorners == "all" || d.boltCorners == "bottom");
    if (drawTop) {
      d.drawSprite(ctx, d.boltSprite, {r.x + ins, r.y + ins, bs, bs}, pixelNearest_);
      d.drawSprite(ctx, d.boltSprite, {r.right() - ins - bs, r.y + ins, bs, bs}, pixelNearest_);
    }
    if (drawBot) {
      d.drawSprite(ctx, d.boltSprite, {r.x + ins, r.bottom() - ins - bs, bs, bs}, pixelNearest_);
      d.drawSprite(ctx, d.boltSprite, {r.right() - ins - bs, r.bottom() - ins - bs, bs, bs}, pixelNearest_);
    }
  }
}

void ExternalSkin::inset(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, Spot spot, bool hot, uint32_t accent) const {
  auto& d = *impl_;
  const size_t idx = static_cast<size_t>(spot);
  if (idx < d.insets.size() && d.insets[idx].enabled) {
    const auto& ic = d.insets[idx];
    if (ic.sprite.valid()) {
      d.drawSprite(ctx, ic.sprite, r, pixelNearest_);
      return;
    }
    const uint32_t fillC = ic.fill.value_or(spot == Spot::Well ? glass : rt.colors.sectionBg);
    const uint32_t bordC = hot ? (accent ? accent : rt.colors.accent) : ic.border.value_or(rt.colors.border);
    ctx.fill_round_rect(BLRoundRect(r.x, r.y, r.w, r.h, ic.radius), BLRgba32(fillC));
    frame(ctx, r, ic.radius, bordC, 1.0);
    return;
  }
  if (d.base) d.base->inset(ctx, rt, r, spot, hot, accent);
}

void ExternalSkin::tipPlate(BLContext& ctx, const ResolvedTheme& rt, const RectF& r) const {
  auto& d = *impl_;
  if (d.tipSprite.valid()) {
    d.drawSprite(ctx, d.tipSprite, r, pixelNearest_);
    return;
  }
  if (d.base) {
    d.base->tipPlate(ctx, rt, r);
    return;
  }
  ctx.fill_round_rect(BLRoundRect(r.x, r.y, r.w, r.h, 4.0), BLRgba32(tip));
  frame(ctx, r, 4.0, rt.colors.border, 1.0);
}

void ExternalSkin::window(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, double radius) const {
  auto& d = *impl_;
  if (d.windowSprite.valid()) {
    d.drawSprite(ctx, d.windowSprite, r, pixelNearest_);
  } else if (d.base) {
    d.base->window(ctx, rt, r, radius);
  } else {
    ctx.fill_round_rect(BLRoundRect(r.x, r.y, r.w, r.h, radius), BLRgba32(glass));
    frame(ctx, r, radius, rt.colors.border, 1.0);
  }
  if (d.windowGlassOverlay.valid()) {
    d.drawSprite(ctx, d.windowGlassOverlay, r, pixelNearest_, 0, d.windowGlassOpacity);
  }
}

void ExternalSkin::knob(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const KnobDrawSpec& s, uint32_t accent) const {
  auto& d = *impl_;
  const uint32_t ac = accent ? accent : rt.colors.accent;
  const auto* kv = d.pickKnobVariant(s.label, s.rect);
  if (!kv && d.base) {
    d.base->knob(ctx, themes, rt, s, ac);
    return;
  }

  const KnobVariantCfg defKv{};
  const KnobVariantCfg& k = kv ? *kv : defKv;
  const bool compact = (s.rect.h < 56.0);
  const double textBotH = s.label.empty() ? 0.0 : (compact ? 11.0 : 13.0);
  const double valH = s.valueText.empty() ? 0.0 : (compact ? 10.0 : 13.0);
  const double availH = std::max(18.0, s.rect.h - textBotH - valH - 4.0);
  const double r = std::clamp(std::min(s.rect.w * 0.36, availH * 0.44), 9.0, 26.0);
  const double cx = s.rect.cx();
  const double cy = s.rect.y + availH * 0.5 + 1.0;

  const double startRad = k.startDeg * (kPi / 180.0);
  const double sweepRad = k.sweepDeg * (kPi / 180.0);
  const double norm = std::clamp(s.norm, 0.0, 1.0);
  const double angle = startRad + norm * sweepRad;

  // 1. Value / Modulation Ring
  const double rr = r * k.ringRadius;
  const bool hasMod = s.mod.active && s.mod.maxNorm > s.mod.minNorm + 1e-4;
  if (k.ringStyle != "none") {
    if ((k.ringStyle == "slot" || k.ringStyle == "glow") && rt.surfaces) {
      SkinSurfaces::Light l{};
      l.path = SkinSurfaces::Light::Path::Ring;
      l.x = cx;
      l.y = cy;
      l.radius = rr;
      l.half = k.ringWidth * 0.85;
      l.lo = startRad * rr;
      l.hi = (startRad + sweepRad) * rr;
      if (hasMod) {
        const ModTint mt = modTint(themes, s.mod, ac);
        l.from = (startRad + std::clamp(s.mod.minNorm, 0.0, 1.0) * sweepRad) * rr;
        l.to = (startRad + std::clamp(s.mod.maxNorm, 0.0, 1.0) * sweepRad) * rr;
        l.now = (startRad + std::clamp(s.mod.currentNorm, 0.0, 1.0) * sweepRad) * rr;
        l.level = 0.85;
        l.peak = 1.0;
        l.colors = mt.n;
        for (int i = 0; i < mt.n; ++i) l.color[i] = mt.c[i];
      } else {
        const double f0 = s.bipolar ? std::min(0.5, norm) : 0.0;
        const double f1 = s.bipolar ? std::max(0.5, norm) : norm;
        l.from = (startRad + f0 * sweepRad) * rr;
        l.to = (startRad + f1 * sweepRad) * rr;
        l.now = angle * rr;
        const double pulse = (k.idlePulse && d.motionOn) ? (0.82 + 0.18 * std::sin(d.animPhaseSec * 3.0)) : 1.0;
        l.level = 0.65 * pulse;
        l.peak = (s.hovered || s.dragging) ? 0.85 : -1.0;
        l.colors = 1;
        l.color[0] = ac;
      }
      l.spill = true;
      l.diffuse = false;
      rt.surfaces->light(ctx, l);
    } else if (k.ringStyle == "ticks") {
      constexpr int kTicks = 13;
      for (int ti = 0; ti < kTicks; ++ti) {
        const double f = static_cast<double>(ti) / (kTicks - 1);
        const double ta = startRad + f * sweepRad;
        const bool lit = s.bipolar ? (f >= std::min(0.5, norm) - 0.02 && f <= std::max(0.5, norm) + 0.02) : (f <= norm + 0.02);
        const double r0 = rr - 1.5, r1 = rr + 2.0;
        line(ctx, cx + std::cos(ta) * r0, cy + std::sin(ta) * r0,
             cx + std::cos(ta) * r1, cy + std::sin(ta) * r1,
             lit ? ac : alpha(rt.colors.border, 150), lit ? 1.7 : 1.0);
      }
    } else {
      arc(ctx, cx, cy, rr, startRad, sweepRad, k.ringWidth, alpha(rt.colors.border, 110));
      if (hasMod) {
        const ModTint mt = modTint(themes, s.mod, ac);
        const double a0 = startRad + std::clamp(s.mod.minNorm, 0.0, 1.0) * sweepRad;
        const double a1 = startRad + std::clamp(s.mod.maxNorm, 0.0, 1.0) * sweepRad;
        arc(ctx, cx, cy, rr, a0, std::max(0.02, a1 - a0), k.ringWidth + 0.6, mt.c[0]);
      } else {
        const double f0 = s.bipolar ? std::min(0.5, norm) : 0.0;
        const double f1 = s.bipolar ? std::max(0.5, norm) : norm;
        arc(ctx, cx, cy, rr, startRad + f0 * sweepRad, std::max(0.01, (f1 - f0) * sweepRad), k.ringWidth, ac);
      }
    }
  }

  // 2. Layer 0: Cast Shadow
  const double dBody = 2.0 * r * k.bodyScale;
  if (k.shadow.valid()) {
    const double dSh = 2.0 * r * k.shadowScale;
    d.drawSprite(ctx, k.shadow, {cx - dSh * 0.5 + k.shadowOffX, cy - dSh * 0.5 + k.shadowOffY, dSh, dSh}, pixelNearest_);
  }

  // 3. Layer 1: Stationary Base / Housing
  if (k.base.valid()) {
    d.drawSprite(ctx, k.base, {cx - dBody * 0.5, cy - dBody * 0.5, dBody, dBody}, pixelNearest_);
  }

  // 4. Layer 2: Knob Body (static cap, rotated image, or N-frame light-locked filmstrip!)
  if (k.body.valid()) {
    if (k.body.frames > 1) {
      const int fi = std::clamp(static_cast<int>(std::llround(norm * (k.body.frames - 1))), 0, k.body.frames - 1);
      d.drawSprite(ctx, k.body, {cx - dBody * 0.5, cy - dBody * 0.5, dBody, dBody}, pixelNearest_, fi);
    } else if (k.rotateBody) {
      d.drawRotatedSprite(ctx, k.body, cx, cy, dBody, dBody, angle, pixelNearest_);
    } else {
      d.drawSprite(ctx, k.body, {cx - dBody * 0.5, cy - dBody * 0.5, dBody, dBody}, pixelNearest_);
    }
  } else {
    ctx.fill_circle(cx, cy, r, BLRgba32(0xFF222731u));
    ctx.stroke_circle(cx, cy, r - 0.6, BLRgba32(s.hovered || s.dragging ? ac : rt.colors.border));
  }

  // 5. Layer 3: Stationary Light Overlay (fixed global studio light!)
  if (k.lightOverlay.valid()) {
    d.drawSprite(ctx, k.lightOverlay, {cx - dBody * 0.5, cy - dBody * 0.5, dBody, dBody}, pixelNearest_);
  }

  // 6. Layer 4: Dedicated Pointer Sprite (filmstrip or rotated PNG) OR vector pointer
  if (k.pointer.valid()) {
    if (k.pointer.frames > 1) {
      const int fi = std::clamp(static_cast<int>(std::llround(norm * (k.pointer.frames - 1))), 0, k.pointer.frames - 1);
      d.drawSprite(ctx, k.pointer, {cx - dBody * 0.5, cy - dBody * 0.5, dBody, dBody}, pixelNearest_, fi);
    } else if (k.rotatePointer) {
      d.drawRotatedSprite(ctx, k.pointer, cx, cy, dBody, dBody, angle, pixelNearest_);
    } else {
      d.drawSprite(ctx, k.pointer, {cx - dBody * 0.5, cy - dBody * 0.5, dBody, dBody}, pixelNearest_);
    }
  } else if (!k.rotateBody && k.body.frames <= 1) {
    const double u = std::cos(angle), v = std::sin(angle);
    line(ctx, cx + u * r * k.pointerStart, cy + v * r * k.pointerStart,
         cx + u * r * k.pointerEnd, cy + v * r * k.pointerEnd, k.pointerColor, k.pointerWidth);
  }

  if (s.multiSelected) frame(ctx, s.rect.inset(1.0), 4.0, kSelect, 1.5);

  // Value & Label
  if (!s.valueText.empty()) {
    const double vy = s.rect.bottom() - textBotH - valH * 0.5 - 1.0;
    label(ctx, themes, s.valueText, cx, vy, s.rect.w - 2.0, compact ? 8.2f : 9.0f,
          (s.hovered || s.dragging) ? 0xFFFFFFFFu : rt.colors.lcdText);
  }
  if (!s.label.empty()) {
    const double ly = s.rect.bottom() - textBotH * 0.5;
    label(ctx, themes, s.label, cx, ly, s.rect.w - 2.0, compact ? 7.8f : 8.5f, rt.colors.text);
  }
}

void ExternalSkin::fader(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const FaderDrawSpec& s, uint32_t accent) const {
  auto& d = *impl_;
  const uint32_t ac = accent ? accent : rt.colors.accent;
  const auto* fv = d.pickFaderVariant(s.label);
  if (!fv && d.base) {
    d.base->fader(ctx, themes, rt, s, ac);
    return;
  }

  const FaderAxisCfg defAxis{};
  const FaderAxisCfg& ax = fv ? (s.vertical ? fv->vert : fv->horiz) : defAxis;
  const Track trk = faderTrack(s);
  const double norm = std::clamp(s.norm, 0.0, 1.0);
  const double pos = s.vertical ? (trk.b - norm * (trk.b - trk.a)) : (trk.a + norm * (trk.b - trk.a));

  const RectF trackRect = s.vertical
                              ? RectF{s.rect.cx() - ax.trackWidth * 0.5, trk.a - 4.0, ax.trackWidth, (trk.b - trk.a) + 8.0}
                              : RectF{trk.a - 4.0, s.rect.cy() - ax.trackWidth * 0.5, (trk.b - trk.a) + 8.0, ax.trackWidth};

  // 1. Track (static, 9-slice, or animated living filmstrip!)
  if (ax.track.valid()) {
    int fi = 0;
    if (ax.track.frames > 1 && ax.animFps > 0.0 && d.motionOn) {
      fi = static_cast<int>(std::floor(d.animPhaseSec * ax.animFps)) % ax.track.frames;
    }
    d.drawSprite(ctx, ax.track, trackRect, pixelNearest_, fi);
  } else {
    ctx.fill_round_rect(BLRoundRect(trackRect.x, trackRect.y, trackRect.w, trackRect.h, ax.trackWidth * 0.35), BLRgba32(0xFF090C11u));
    frame(ctx, trackRect, ax.trackWidth * 0.35, alpha(rt.colors.border, 130), 0.9);
  }

  // 2. Value fill & Modulation range light
  const bool hasMod = s.mod.active && s.mod.maxNorm > s.mod.minNorm + 1e-4;
  auto drawLight = [&]() {
    if (ax.fillStyle == "none" && !hasMod) return;
    if ((ax.fillStyle == "glow" || ax.fillStyle == "slot") && rt.surfaces) {
      SkinSurfaces::Light l{};
      l.path = s.vertical ? SkinSurfaces::Light::Path::Vertical : SkinSurfaces::Light::Path::Horizontal;
      l.x = s.rect.cx();
      l.y = s.rect.cy();
      l.half = std::max(2.2, ax.trackWidth * 0.42);
      l.lo = trk.a;
      l.hi = trk.b;
      if (hasMod) {
        const ModTint mt = modTint(themes, s.mod, ac);
        const double pMin = s.vertical ? (trk.b - std::clamp(s.mod.maxNorm, 0.0, 1.0) * (trk.b - trk.a))
                                       : (trk.a + std::clamp(s.mod.minNorm, 0.0, 1.0) * (trk.b - trk.a));
        const double pMax = s.vertical ? (trk.b - std::clamp(s.mod.minNorm, 0.0, 1.0) * (trk.b - trk.a))
                                       : (trk.a + std::clamp(s.mod.maxNorm, 0.0, 1.0) * (trk.b - trk.a));
        const double pNow = s.vertical ? (trk.b - std::clamp(s.mod.currentNorm, 0.0, 1.0) * (trk.b - trk.a))
                                       : (trk.a + std::clamp(s.mod.currentNorm, 0.0, 1.0) * (trk.b - trk.a));
        l.from = std::min(pMin, pMax);
        l.to = std::max(pMin, pMax);
        l.now = pNow;
        l.level = 0.9;
        l.peak = 1.0;
        l.colors = mt.n;
        for (int i = 0; i < mt.n; ++i) l.color[i] = mt.c[i];
      } else {
        l.from = s.vertical ? pos : trk.a;
        l.to = s.vertical ? trk.b : pos;
        l.now = pos;
        l.level = 0.72;
        l.peak = -1.0;
        l.colors = 1;
        l.color[0] = ac;
      }
      l.spill = true;
      l.diffuse = false;
      rt.surfaces->light(ctx, l);
    } else if (ax.fillStyle == "segments") {
      constexpr int kSegs = 18;
      for (int i = 0; i < kSegs; ++i) {
        const double f = static_cast<double>(i) / (kSegs - 1);
        const bool lit = f <= norm + 0.02;
        if (!lit) continue;
        if (s.vertical) {
          const double sy = trk.b - f * (trk.b - trk.a);
          ctx.fill_rect(BLRect(s.rect.cx() - ax.trackWidth * 0.35, sy - 1.5, ax.trackWidth * 0.7, 2.5), BLRgba32(ac));
        } else {
          const double sx = trk.a + f * (trk.b - trk.a);
          ctx.fill_rect(BLRect(sx - 1.5, s.rect.cy() - ax.trackWidth * 0.35, 2.5, ax.trackWidth * 0.7), BLRgba32(ac));
        }
      }
    } else {
      if (s.vertical) {
        ctx.fill_round_rect(BLRoundRect(s.rect.cx() - 2.0, pos, 4.0, std::max(1.0, trk.b - pos), 1.5), BLRgba32(ac));
      } else {
        ctx.fill_round_rect(BLRoundRect(trk.a, s.rect.cy() - 2.0, std::max(1.0, pos - trk.a), 4.0, 1.5), BLRgba32(ac));
      }
    }
  };

  if (ax.capCoversLight) drawLight();

  // 3. Independently shaded vertical or horizontal Fader Cap!
  const double cw = ax.capWidth > 1.0 ? ax.capWidth : (s.vertical ? std::clamp(s.rect.w * 0.68, 16.0, 28.0) : 14.0);
  const double ch = ax.capHeight > 1.0 ? ax.capHeight : (s.vertical ? 14.0 : std::clamp(s.rect.h * 0.72, 14.0, 24.0));
  const RectF capR = s.vertical ? RectF{s.rect.cx() - cw * 0.5, pos - ch * 0.5, cw, ch}
                                : RectF{pos - cw * 0.5, s.rect.cy() - ch * 0.5, cw, ch};

  if (ax.capShadow.valid()) {
    d.drawSprite(ctx, ax.capShadow, {capR.x - 2.0, capR.y - 1.0, capR.w + 5.0, capR.h + 5.0}, pixelNearest_);
  }
  const SpriteRef& capSpr = (s.dragging && ax.capActive.valid()) ? ax.capActive
                            : (s.hovered && ax.capHover.valid()) ? ax.capHover
                                                                 : ax.cap;
  if (capSpr.valid()) {
    d.drawSprite(ctx, capSpr, capR, pixelNearest_);
  } else {
    ctx.fill_round_rect(BLRoundRect(capR.x, capR.y, capR.w, capR.h, 2.5), BLRgba32(0xFF475569u));
    frame(ctx, capR, 2.5, (s.hovered || s.dragging) ? ac : 0xFF94A3B8u, 1.0);
    if (s.vertical) line(ctx, capR.x + 3.0, capR.cy(), capR.right() - 3.0, capR.cy(), ac, 1.8);
    else line(ctx, capR.cx(), capR.y + 3.0, capR.cx(), capR.bottom() - 3.0, ac, 1.8);
  }

  if (!ax.capCoversLight) drawLight();
  if (s.multiSelected) frame(ctx, s.rect.inset(1.0), 4.0, kSelect, 1.5);

  if (s.vertical && s.showValueAbove && !s.valueText.empty()) {
    label(ctx, themes, s.valueText, s.rect.cx(), s.rect.y + 7.5, s.rect.w - 2.0, 8.6f,
          (s.hovered || s.dragging) ? 0xFFFFFFFFu : rt.colors.lcdText);
  }
  if (s.vertical && s.showLabelBelow && !s.label.empty()) {
    label(ctx, themes, s.label, s.rect.cx(), s.rect.bottom() - 6.5, s.rect.w - 2.0, 8.2f, rt.colors.text);
  }
}

void ExternalSkin::wheel(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, double norm, bool sprung, bool hot) const {
  auto& d = *impl_;
  if (!d.wheelTrack.valid() && !d.wheelThumb.valid() && d.base) {
    d.base->wheel(ctx, rt, r, norm, sprung, hot);
    return;
  }
  if (d.wheelTrack.valid()) {
    d.drawSprite(ctx, d.wheelTrack, r, pixelNearest_);
  } else {
    ctx.fill_round_rect(BLRoundRect(r.x, r.y, r.w, r.h, 4.0), BLRgba32(0xFF090C12u));
    frame(ctx, r, 4.0, rt.colors.border, 1.0);
  }
  const double tH = std::clamp(r.h * 0.24, 10.0, 18.0);
  const double y = r.y + 3.0 + (1.0 - std::clamp(norm, 0.0, 1.0)) * std::max(1.0, r.h - tH - 6.0);
  const RectF tr{r.x + 2.0, y, r.w - 4.0, tH};
  if (d.wheelThumb.valid()) {
    d.drawSprite(ctx, d.wheelThumb, tr, pixelNearest_);
  } else {
    ctx.fill_round_rect(BLRoundRect(tr.x, tr.y, tr.w, tr.h, 2.5), BLRgba32(hot ? rt.colors.accent : 0xFF334155u));
    line(ctx, tr.x + 3.0, tr.cy(), tr.right() - 3.0, tr.cy(), sprung ? rt.colors.accent : 0xFFF8FAFCu, 1.8);
  }
}

uint32_t ExternalSkin::cap(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, bool lit, bool hovered, uint32_t accent, bool quiet) const {
  auto& d = *impl_;
  const uint32_t ac = accent ? accent : rt.colors.accent;
  const bool hasAny = d.btnOff.valid() || d.btnOn.valid() || d.btnHover.valid();
  if (!hasAny && d.base) {
    return d.base->cap(ctx, rt, r, lit, hovered, ac, quiet);
  }

  if (d.btnShadow.valid()) {
    d.drawSprite(ctx, d.btnShadow, {r.x - 1.0, r.y, r.w + 3.0, r.h + 3.0}, pixelNearest_);
  }
  const SpriteRef& spr = (lit && d.btnOn.valid()) ? d.btnOn
                         : (hovered && d.btnHover.valid()) ? d.btnHover
                                                           : d.btnOff;
  if (spr.valid()) {
    d.drawSprite(ctx, spr, r, pixelNearest_);
    if (lit && d.btnLitTint && !d.btnOn.valid()) {
      ctx.fill_round_rect(BLRoundRect(r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0, d.btnRadius), BLRgba32(alpha(ac, 105)));
    }
  } else {
    const uint32_t bgC = lit ? (quiet ? mix(rt.colors.sectionBg, ac, 0.35f) : ac)
                             : (hovered ? ThemeEngine::brighten(rt.colors.sectionBg, 1.25f) : rt.colors.header);
    ctx.fill_round_rect(BLRoundRect(r.x, r.y, r.w, r.h, d.btnRadius), BLRgba32(bgC));
    frame(ctx, r, d.btnRadius, lit ? ac : rt.colors.border, 1.0);
  }

  if (lit && d.btnLedBar != "none") {
    if (d.btnLedBar == "top") ctx.fill_rect(BLRect(r.x + 4.0, r.y + 1.5, std::max(2.0, r.w - 8.0), 2.0), BLRgba32(ac));
    else if (d.btnLedBar == "bottom") ctx.fill_rect(BLRect(r.x + 4.0, r.bottom() - 3.5, std::max(2.0, r.w - 8.0), 2.0), BLRgba32(ac));
    else if (d.btnLedBar == "left") ctx.fill_rect(BLRect(r.x + 2.0, r.y + 3.0, 2.5, std::max(2.0, r.h - 6.0)), BLRgba32(ac));
    else if (d.btnLedBar == "dot") ctx.fill_circle(r.x + 5.5, r.y + 5.5, 2.0, BLRgba32(ac));
  }
  return capInk(rt, lit && !quiet);
}

void ExternalSkin::button(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const ButtonDrawSpec& s, uint32_t accent) const {
  auto& d = *impl_;
  const uint32_t ac = accent ? accent : rt.colors.accent;
  const bool hasAny = d.btnOff.valid() || d.btnOn.valid() || d.btnHover.valid();
  if (!hasAny && d.base) {
    d.base->button(ctx, themes, rt, s, ac);
    return;
  }
  const uint32_t txtC = cap(ctx, rt, s.rect, s.active, s.hovered, ac, s.subtle);
  if (!s.text.empty()) {
    const BLFont f = s.mono ? themes.makeMonoFont(s.fontSize, true) : themes.makeSansFont(s.fontSize, true);
    drawText(ctx, f, s.text, s.rect.cx(), s.rect.cy(), std::max(4.0, s.rect.w - 6.0), txtC, TextAlign::Center);
  }
}

void ExternalSkin::toggle(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const SwitchDrawSpec& s, const RectF& b, uint32_t accent) const {
  auto& d = *impl_;
  const uint32_t ac = accent ? accent : rt.colors.accent;
  const bool hasAny = d.toggleOff.valid() || d.toggleOn.valid();
  if (!hasAny && d.base) {
    d.base->toggle(ctx, themes, rt, s, b, ac);
    return;
  }
  if (d.toggleShadow.valid()) {
    d.drawSprite(ctx, d.toggleShadow, {b.x - 1.0, b.y, b.w + 3.0, b.h + 3.0}, pixelNearest_);
  }
  const SpriteRef& spr = (s.on && d.toggleOn.valid()) ? d.toggleOn
                         : (s.hovered && d.toggleHover.valid()) ? d.toggleHover
                                                                : d.toggleOff;
  if (spr.valid()) {
    d.drawSprite(ctx, spr, b, pixelNearest_);
  } else {
    cap(ctx, rt, b, s.on, s.hovered, ac);
  }
  const std::string& st = s.on ? s.onText : s.offText;
  if (!st.empty()) {
    std::string nm = st;
    const Glyph g = d.toggleUseGlyph ? switchGlyph(st, nm) : Glyph::None;
    const uint32_t tc = capInk(rt, s.on);
    if (g != Glyph::None) {
      glyph(ctx, g, b.cx(), b.cy(), std::min(14.0, b.w * 0.55), std::min(9.0, b.h * 0.52), tc, 1.5);
    } else if (!spr.valid()) {
      label(ctx, themes, st, b.cx(), b.cy(), b.w - 6.0, 8.6f, tc);
    }
  }
}

void ExternalSkin::selector(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const SelectorDrawSpec& s, const RectF& boxR) const {
  auto& d = *impl_;
  const uint32_t ac = s.accent ? s.accent : rt.colors.accent;
  if (!d.selectorBg.valid() && !d.btnOff.valid() && d.base) {
    d.base->selector(ctx, themes, rt, s, boxR);
    return;
  }
  if (d.selectorBg.valid()) {
    d.drawSprite(ctx, d.selectorBg, boxR, pixelNearest_);
  } else {
    ctx.fill_round_rect(BLRoundRect(boxR.x, boxR.y, boxR.w, boxR.h, 3.5), BLRgba32(glass));
    frame(ctx, boxR, 3.5, rt.colors.border, 0.9);
  }
  const int n = static_cast<int>(s.options.size());
  if (n <= 0) return;
  const int cols = s.vertical ? std::max(1, s.columns) : n;
  const int rows = (n + cols - 1) / cols;
  const double cw = (boxR.w - 4.0) / cols;
  const double ch = (boxR.h - 4.0) / rows;
  for (int i = 0; i < n; ++i) {
    const int c = i % cols, rr = i / cols;
    const RectF cell{boxR.x + 2.0 + c * cw + 1.0, boxR.y + 2.0 + rr * ch + 1.0, std::max(4.0, cw - 2.0), std::max(4.0, ch - 2.0)};
    const bool sel = (i == s.selectedIndex);
    const uint32_t tc = cap(ctx, rt, cell, sel, i == s.hoveredIndex, ac, !sel);
    const Glyph g = waveOf(s.options[static_cast<size_t>(i)]);
    if (g != Glyph::None) {
      glyph(ctx, g, cell.cx(), cell.cy(), std::min(14.0, cell.w * 0.6), std::min(8.5, cell.h * 0.56), tc, 1.5);
    } else {
      label(ctx, themes, s.options[static_cast<size_t>(i)], cell.cx(), cell.cy(), cell.w - 4.0, 8.4f, tc);
    }
  }
}

void ExternalSkin::dropdown(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r, const std::string& text, bool open, bool hovered) const {
  auto& d = *impl_;
  if (!d.dropdownBg.valid() && d.base) {
    d.base->dropdown(ctx, themes, rt, r, text, open, hovered);
    return;
  }
  const SpriteRef& spr = (open && d.dropdownOpen.valid()) ? d.dropdownOpen : d.dropdownBg;
  if (spr.valid()) d.drawSprite(ctx, spr, r, pixelNearest_);
  else {
    ctx.fill_round_rect(BLRoundRect(r.x, r.y, r.w, r.h, 3.5), BLRgba32(glass));
    frame(ctx, r, 3.5, (open || hovered) ? rt.colors.accent : rt.colors.border, 1.0);
  }
  label(ctx, themes, text, r.x + 8.0, r.cy(), std::max(12.0, r.w - 24.0), 9.6f, rt.colors.text, TextAlign::Left);
  drawIcon(ctx, IconKind::ChevDown, r.right() - 11.0, r.cy(), 8.0, open ? rt.colors.accent : rt.colors.dim);
}

void ExternalSkin::whiteKey(BLContext& ctx, const ResolvedTheme& rt, const RectF& k, bool lit, uint32_t press) const {
  auto& d = *impl_;
  if (!d.keyWhiteUp.valid() && !d.keyWhiteDown.valid() && d.base) {
    d.base->whiteKey(ctx, rt, k, lit, press);
    return;
  }
  const SpriteRef& spr = (lit && d.keyWhiteDown.valid()) ? d.keyWhiteDown : d.keyWhiteUp;
  if (spr.valid()) {
    d.drawSprite(ctx, spr, k, pixelNearest_);
    if (lit && !d.keyWhiteDown.valid()) {
      ctx.fill_rect(box(k), BLRgba32(alpha(d.keyPressTint.value_or(press ? press : rt.colors.accent), 90)));
    }
  } else {
    ctx.fill_round_rect(BLRoundRect(k.x, k.y, k.w, k.h, 2.0), BLRgba32(lit ? mix(0xFFE8ECEFu, press ? press : rt.colors.accent, 0.35f) : 0xFFE8ECEFu));
    frame(ctx, k, 2.0, 0xFF1E293Bu, 0.8);
  }
}

void ExternalSkin::blackKey(BLContext& ctx, const ResolvedTheme& rt, const RectF& k, bool lit, uint32_t press) const {
  auto& d = *impl_;
  if (!d.keyBlackUp.valid() && !d.keyBlackDown.valid() && d.base) {
    d.base->blackKey(ctx, rt, k, lit, press);
    return;
  }
  if (d.keyBlackShadow.valid()) {
    d.drawSprite(ctx, d.keyBlackShadow, {k.x - 1.0, k.y, k.w + 4.0, k.h + 4.0}, pixelNearest_);
  }
  const SpriteRef& spr = (lit && d.keyBlackDown.valid()) ? d.keyBlackDown : d.keyBlackUp;
  if (spr.valid()) {
    d.drawSprite(ctx, spr, k, pixelNearest_);
    if (lit && !d.keyBlackDown.valid()) {
      ctx.fill_rect(box(k), BLRgba32(alpha(d.keyPressTint.value_or(press ? press : rt.colors.accent), 115)));
    }
  } else {
    ctx.fill_round_rect(BLRoundRect(k.x, k.y, k.w, k.h, 2.0), BLRgba32(lit ? mix(0xFF141820u, press ? press : rt.colors.accent, 0.45f) : 0xFF141820u));
    frame(ctx, k, 2.0, 0xFF06080Cu, 0.8);
  }
}

void ExternalSkin::scrollbar(BLContext& ctx, const ResolvedTheme& rt, const RectF& leftBtn, const RectF& rightBtn,
                             const RectF& track, const RectF& thumb, bool hovLeft, bool hovRight, bool hovTrack) const {
  auto& d = *impl_;
  const bool hasAny = d.sbTrack.valid() || d.sbThumbMid.valid() || d.sbLeft.valid();
  if (!hasAny && d.base) {
    d.base->scrollbar(ctx, rt, leftBtn, rightBtn, track, thumb, hovLeft, hovRight, hovTrack);
    return;
  }

  if (d.sbTrack.valid()) {
    d.drawSprite(ctx, d.sbTrack, track, pixelNearest_);
  } else {
    ctx.fill_round_rect(BLRoundRect(track.x, track.y, track.w, track.h, 3.0), BLRgba32(glass));
    frame(ctx, track, 3.0, rt.colors.border, 0.9);
  }

  const SpriteRef& lSpr = (hovLeft && d.sbLeftHover.valid()) ? d.sbLeftHover : d.sbLeft;
  if (lSpr.valid()) d.drawSprite(ctx, lSpr, leftBtn, pixelNearest_);
  else {
    cap(ctx, rt, leftBtn, false, hovLeft, rt.colors.accent);
    drawIcon(ctx, IconKind::ChevLeft, leftBtn.cx(), leftBtn.cy(), 8.0, hovLeft ? 0xFFFFFFFFu : rt.colors.text);
  }

  const SpriteRef& rSpr = (hovRight && d.sbRightHover.valid()) ? d.sbRightHover : d.sbRight;
  if (rSpr.valid()) d.drawSprite(ctx, rSpr, rightBtn, pixelNearest_);
  else {
    cap(ctx, rt, rightBtn, false, hovRight, rt.colors.accent);
    drawIcon(ctx, IconKind::ChevRight, rightBtn.cx(), rightBtn.cy(), 8.0, hovRight ? 0xFFFFFFFFu : rt.colors.text);
  }

  if (d.sbThumbLeft.valid() && d.sbThumbMid.valid() && d.sbThumbRight.valid()) {
    const double capW = std::min(12.0, thumb.w * 0.25);
    const double midW = std::max(2.0, thumb.w - 2.0 * capW);
    d.drawSprite(ctx, d.sbThumbLeft, {thumb.x, thumb.y, capW, thumb.h}, pixelNearest_);
    d.drawSprite(ctx, d.sbThumbMid, {thumb.x + capW, thumb.y, midW, thumb.h}, pixelNearest_);
    d.drawSprite(ctx, d.sbThumbRight, {thumb.x + capW + midW, thumb.y, capW, thumb.h}, pixelNearest_);
  } else if (d.sbThumbMid.valid()) {
    d.drawSprite(ctx, d.sbThumbMid, thumb, pixelNearest_);
  } else {
    cap(ctx, rt, thumb, hovTrack, hovTrack, rt.colors.accent);
  }
  if (d.sbAccentBar) {
    ctx.fill_rect(BLRect(thumb.x + 6.0, thumb.y + 2.0, std::max(4.0, thumb.w - 12.0), 1.8), BLRgba32(rt.colors.accent));
  }
}

void ExternalSkin::step(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r,
                        const std::string& number, bool on, bool playing, uint32_t accent) const {
  auto& d = *impl_;
  const uint32_t ac = accent ? accent : rt.colors.accent;
  const bool hasAny = d.stepOff.valid() || d.stepOn.valid() || d.stepPlaying.valid();
  if (!hasAny && d.base) {
    d.base->step(ctx, themes, rt, r, number, on, playing, ac);
    return;
  }
  const SpriteRef& spr = (playing && d.stepPlaying.valid()) ? d.stepPlaying
                         : (on && d.stepOn.valid()) ? d.stepOn
                                                    : d.stepOff;
  if (spr.valid()) {
    d.drawSprite(ctx, spr, r, pixelNearest_);
    if (playing) frame(ctx, r, 3.0, 0xFFFFFFFFu, 1.3);
  } else {
    cap(ctx, rt, r, on || playing, playing, playing ? 0xFFFDE047u : ac);
  }
  if (!number.empty()) {
    label(ctx, themes, number, r.cx(), r.cy(), r.w - 4.0, 9.0f, capInk(rt, on || playing));
  }
}

bool ExternalSkin::channelKey(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r,
                              const std::string& text, uint32_t color, bool selected, bool hovered) const {
  auto& d = *impl_;
  if (!d.chanKeyOff.valid() && !d.chanKeyOn.valid()) {
    return d.base ? d.base->channelKey(ctx, themes, rt, r, text, color, selected, hovered) : false;
  }
  const SpriteRef& spr = (selected && d.chanKeyOn.valid()) ? d.chanKeyOn : d.chanKeyOff;
  if (spr.valid()) d.drawSprite(ctx, spr, r, pixelNearest_);
  else cap(ctx, rt, r, selected, hovered, color);
  label(ctx, themes, text, r.cx(), r.cy(), r.w - 4.0, 8.6f, selected ? capInk(rt, true) : rt.colors.text);
  return true;
}

uint32_t ExternalSkin::noteInk(const ResolvedTheme& rt, bool playing, bool rest) const {
  auto& d = *impl_;
  if (playing && d.noteInkPlaying) return *d.noteInkPlaying;
  if (rest && d.noteInkRest) return *d.noteInkRest;
  if (!playing && !rest && d.noteInkNormal) return *d.noteInkNormal;
  return d.base ? d.base->noteInk(rt, playing, rest) : 0u;
}

void ExternalSkin::patchField(BLContext& ctx, const RectF& r) const {
  auto& d = *impl_;
  if (d.patchFieldImg.valid()) {
    d.drawSprite(ctx, d.patchFieldImg, r, pixelNearest_);
    return;
  }
  if (d.base) d.base->patchField(ctx, r);
}

void ExternalSkin::noteField(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, bool playing, bool rest,
                             bool strong, uint32_t accent, uint32_t mark) const {
  auto& d = *impl_;
  const bool hasAny = d.noteNormal.valid() || d.notePlaying.valid() || d.noteRest.valid() || d.noteStrong.valid();
  if (!hasAny && d.base) {
    d.base->noteField(ctx, rt, r, playing, rest, strong, accent, mark);
    return;
  }
  const SpriteRef& spr = (playing && d.notePlaying.valid()) ? d.notePlaying
                         : (rest && d.noteRest.valid()) ? d.noteRest
                         : (strong && d.noteStrong.valid()) ? d.noteStrong
                                                            : d.noteNormal;
  if (spr.valid()) {
    d.drawSprite(ctx, spr, r, pixelNearest_);
  } else {
    const uint32_t bgC = playing ? mix(rt.colors.sectionBg, accent, 0.32f)
                                 : (rest ? alpha(rt.colors.header, 180)
                                         : (strong ? ThemeEngine::brighten(rt.colors.sectionBg, 1.15f) : rt.colors.sectionBg));
    ctx.fill_round_rect(BLRoundRect(r.x, r.y, r.w, r.h, 3.0), BLRgba32(bgC));
  }
  if (mark) frame(ctx, r, 3.0, mark, 1.4);
}

void ExternalSkin::pad(BLContext& ctx, const BLPath& shape, double cx, double cy, double rad,
                       uint32_t color, bool selected, bool hot) const {
  auto& d = *impl_;
  const SpriteRef& spr = (selected && d.padHexSel.valid()) ? d.padHexSel
                         : (hot && d.padHexHot.valid()) ? d.padHexHot
                                                        : d.padHexOff;
  if (spr.valid()) {
    d.drawSprite(ctx, spr, {cx - rad, cy - rad, rad * 2.0, rad * 2.0}, pixelNearest_);
    return;
  }
  if (d.base) {
    d.base->pad(ctx, shape, cx, cy, rad, color, selected, hot);
    return;
  }
  ctx.fill_path(shape, BLRgba32(selected ? mix(0xFF1A202Cu, color, 0.45f) : 0xFF161C26u));
  ctx.set_stroke_width(selected ? 2.0 : 1.1);
  ctx.stroke_path(shape, BLRgba32(selected || hot ? color : 0xFF334155u));
}

bool ExternalSkin::padAt(BLContext& ctx, const ResolvedTheme& rt, const PadSpec& s) const {
  auto& d = *impl_;
  const bool hasSprites = s.box ? (d.padBoxOff.valid() || d.padBoxHot.valid() || d.padBoxSel.valid())
                                : (d.padHexOff.valid() || d.padHexHot.valid() || d.padHexSel.valid());
  if (!hasSprites) {
    return d.base ? d.base->padAt(ctx, rt, s) : false;
  }

  // Track hit waves triggered by sequencer / MIDI / click
  if (d.padHitWave) {
    auto& pulse = d.padPulses[s.id];
    bool triggered = false;
    for (int i = 0; i < 3; ++i) {
      if (s.hits[i] != 0 && s.hits[i] != pulse.lastHits[i]) {
        triggered = true;
      }
      pulse.lastHits[i] = s.hits[i];
    }
    if (triggered) {
      pulse.age = 0.0;
      pulse.color = s.color ? s.color : rt.colors.accent;
      d.anyPadPulseActive = true;
    }
  }

  const SpriteRef& spr = s.box
                             ? ((s.selected && d.padBoxSel.valid()) ? d.padBoxSel
                                : (s.hot && d.padBoxHot.valid()) ? d.padBoxHot
                                                                 : d.padBoxOff)
                             : ((s.selected && d.padHexSel.valid()) ? d.padHexSel
                                : (s.hot && d.padHexHot.valid()) ? d.padHexHot
                                                                 : d.padHexOff);
  const RectF dst{s.cx - s.radX, s.cy - s.radY, s.radX * 2.0, s.radY * 2.0};
  if (spr.valid()) {
    d.drawSprite(ctx, spr, dst, pixelNearest_);
  }

  if (d.padHitWave) {
    auto it = d.padPulses.find(s.id);
    if (it != d.padPulses.end() && it->second.age < 0.42) {
      const double t = it->second.age / 0.42;
      const double waveR = std::min(s.radX, s.radY) * (0.25 + 0.85 * t);
      const int a = static_cast<int>(std::lround((1.0 - t) * (1.0 - t) * 210.0));
      ctx.set_stroke_width(2.2 * (1.0 - 0.5 * t));
      ctx.stroke_circle(s.cx, s.cy, waveR, BLRgba32(alpha(it->second.color, a)));
    }
  }
  return true;
}

void ExternalSkin::socket(BLContext& ctx, double cx, double cy, uint32_t ring, bool active) const {
  auto& d = *impl_;
  const double r = d.socketRadius;
  if (d.socketIris.valid() && d.socketIris.frames > 1) {
    const int fi = active ? (d.socketIris.frames - 1) : 0;
    d.drawSprite(ctx, d.socketIris, {cx - r, cy - r, r * 2.0, r * 2.0}, pixelNearest_, fi);
    return;
  }
  const SpriteRef& spr = (active && d.socketActive.valid()) ? d.socketActive : d.socketClosed;
  if (spr.valid()) {
    d.drawSprite(ctx, spr, {cx - r, cy - r, r * 2.0, r * 2.0}, pixelNearest_);
    return;
  }
  if (d.base) {
    d.base->socket(ctx, cx, cy, ring, active);
    return;
  }
  ctx.fill_circle(cx, cy, r, BLRgba32(0xFF1F2632u));
  ctx.stroke_circle(cx, cy, r - 1.5, BLRgba32(ring));
  ctx.fill_circle(cx, cy, r * 0.42, BLRgba32(active ? ring : 0xFF06080Cu));
}

void ExternalSkin::socketAt(BLContext& ctx, const ResolvedTheme& rt, double cx, double cy, uint32_t ring, bool active) const {
  auto& d = *impl_;
  if (d.socketIris.valid() && d.socketIris.frames > 1) {
    const uint64_t key = (static_cast<uint64_t>(std::lround(cx)) << 20) ^ static_cast<uint64_t>(std::lround(cy));
    const double dist = std::hypot(d.mouseX - cx, d.mouseY - cy);
    const double target = (active || dist < d.socketRadius * 2.4) ? 1.0 : 0.0;
    double& cur = d.socketOpen[key];
    if (std::abs(target - cur) > 0.02) {
      cur += (target - cur) * 0.35;
      d.anySocketMoving = true;
    } else {
      cur = target;
    }
    const int fi = std::clamp(static_cast<int>(std::llround(cur * (d.socketIris.frames - 1))), 0, d.socketIris.frames - 1);
    const double r = d.socketRadius;
    d.drawSprite(ctx, d.socketIris, {cx - r, cy - r, r * 2.0, r * 2.0}, pixelNearest_, fi);
    return;
  }
  if (d.socketClosed.valid() || d.socketActive.valid()) {
    socket(ctx, cx, cy, ring, active);
    return;
  }
  if (d.base) {
    d.base->socketAt(ctx, rt, cx, cy, ring, active);
    return;
  }
  socket(ctx, cx, cy, ring, active);
}

} // namespace VibeVolt::Ui
