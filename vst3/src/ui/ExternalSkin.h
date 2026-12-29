#pragma once

// External Skin Pack Engine ("skin.json" in folder or .vvtheme / .zip archive).
// Implements the full VibeVolt::Ui::Skin interface so external themes have 1:1 parity
// with built-in compiled skins (VOLT, Cockpit, Novabit, Vector, Forgebit) with zero C++ edits.
//
// Modular boundary: removing this feature only requires removing ZipReader.h, ExternalSkin.h/.cpp
// and the small hook in ThemeEngine / UiApp.

#include "Skin.h"
#include "ZipReader.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace VibeVolt::Ui {

struct ExternalSkinManifestSummary {
  std::string id;
  std::string name;
  std::string author;
  std::string version;
  std::filesystem::path sourcePath; // folder path or .vvtheme/.zip path
  bool isArchive = false;
  bool animated = false;
  bool pixelNearest = false;
  bool useBitmapFont = false;
  bool useMonoUiFont = false;
  bool singleFace = false;
  std::optional<float> uiScale;
  std::optional<float> fontScale;
};

// Lightweight scanner: reads ONLY skin.json metadata without decoding sprites.
bool probeExternalSkinManifest(const std::filesystem::path& path,
                               bool isArchive,
                               ExternalSkinManifestSummary& out);

class ExternalSkin final : public Skin {
public:
  ExternalSkin();
  ~ExternalSkin() override;

  bool load(const std::filesystem::path& sourcePath, bool isArchive, const std::string& packId);
  void unload();

  bool isLoaded() const noexcept { return loaded_; }
  bool activeFor(const std::string& packId) const noexcept { return loaded_ && packId_ == packId; }
  const std::string& packId() const noexcept { return packId_; }
  const std::string& lastError() const noexcept { return lastError_; }

  // Optional custom fonts bundled inside the folder or .vvtheme/.zip archive
  bool hasSansFont() const noexcept { return hasSansFont_; }
  bool hasSansBoldFont() const noexcept { return hasSansBoldFont_; }
  bool hasMonoFont() const noexcept { return hasMonoFont_; }
  const BLFontFace& sansFace() const noexcept { return sansFace_; }
  const BLFontFace& sansBoldFace() const noexcept { return sansBoldFace_; }
  const BLFontFace& monoFace() const noexcept { return monoFace_; }
  float fontScale() const noexcept { return fontScale_; }
  bool useSingleFace() const noexcept { return singleFace_; }
  bool useBitmapFont() const noexcept { return bitmapFont_; }
  bool usePixelNearest() const noexcept { return pixelNearest_; }
  bool hasAnimation() const noexcept { return animated_; }

  // Called from UiApp::tick() when this external skin is active; returns true when repaint needed.
  bool tick(double dtSec, double mouseX, double mouseY, bool motionEnabled) noexcept;

  // Full Skin interface implementation
  void palette(Palette& c) const override;
  void lightPlate(Palette& c) const override;
  uint32_t capInk(const ResolvedTheme& rt, bool lit) const override;
  Track faderTrack(const FaderDrawSpec& s) const override;

  void backdrop(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, double w, double h) const override;
  RectF stage(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r, const std::string& name) const override;
  void panel(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r, const std::string& title, uint32_t accent) const override;
  void inset(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, Spot spot, bool hot = false, uint32_t accent = 0) const override;
  void tipPlate(BLContext& ctx, const ResolvedTheme& rt, const RectF& r) const override;
  void window(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, double radius = 3.0) const override;
  void knob(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const KnobDrawSpec& s, uint32_t accent) const override;
  void fader(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const FaderDrawSpec& s, uint32_t accent) const override;
  void wheel(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, double norm, bool sprung, bool hot) const override;
  uint32_t cap(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, bool lit, bool hovered, uint32_t accent, bool quiet = false) const override;
  void button(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const ButtonDrawSpec& s, uint32_t accent) const override;
  void toggle(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const SwitchDrawSpec& s, const RectF& b, uint32_t accent) const override;
  void selector(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const SelectorDrawSpec& s, const RectF& box) const override;
  void dropdown(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r, const std::string& text, bool open, bool hovered) const override;
  void whiteKey(BLContext& ctx, const ResolvedTheme& rt, const RectF& k, bool lit, uint32_t press) const override;
  void blackKey(BLContext& ctx, const ResolvedTheme& rt, const RectF& k, bool lit, uint32_t press) const override;
  void scrollbar(BLContext& ctx, const ResolvedTheme& rt, const RectF& leftBtn, const RectF& rightBtn, const RectF& track,
                 const RectF& thumb, bool hovLeft, bool hovRight, bool hovTrack) const override;
  void step(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r, const std::string& number, bool on, bool playing, uint32_t accent) const override;
  bool channelKey(BLContext& ctx, const ThemeEngine& themes, const ResolvedTheme& rt, const RectF& r, const std::string& text, uint32_t color, bool selected, bool hovered) const override;
  uint32_t noteInk(const ResolvedTheme& rt, bool playing, bool rest) const override;
  void patchField(BLContext& ctx, const RectF& r) const override;
  void noteField(BLContext& ctx, const ResolvedTheme& rt, const RectF& r, bool playing, bool rest, bool strong, uint32_t accent, uint32_t mark) const override;
  void pad(BLContext& ctx, const BLPath& shape, double cx, double cy, double rad, uint32_t color, bool selected, bool hot) const override;
  bool padAt(BLContext& ctx, const ResolvedTheme& rt, const PadSpec& spec) const override;
  void socket(BLContext& ctx, double cx, double cy, uint32_t ring, bool active) const override;
  void socketAt(BLContext& ctx, const ResolvedTheme& rt, double cx, double cy, uint32_t ring, bool active) const override;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;

  bool loaded_ = false;
  std::string packId_;
  std::string lastError_;

  BLFontFace sansFace_;
  BLFontFace sansBoldFace_;
  BLFontFace monoFace_;
  bool hasSansFont_ = false;
  bool hasSansBoldFont_ = false;
  bool hasMonoFont_ = false;
  float fontScale_ = 1.0f;
  bool singleFace_ = false;
  bool bitmapFont_ = false;
  bool pixelNearest_ = false;
  bool animated_ = false;
};

} // namespace VibeVolt::Ui
