#include "MasterFxRack.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>
#include <unordered_map>

namespace VibeVolt::Dsp {

namespace {

// Matches JavaScript Math.round (ties toward +infinity) for finite values.
inline double jsRound(double x) noexcept {
  return std::floor(x + 0.5);
}

inline int jsRoundToInt(double x) noexcept {
  return static_cast<int>(std::floor(x + 0.5));
}

inline int64_t jsRoundToInt64(double x) noexcept {
  return static_cast<int64_t>(std::floor(x + 0.5));
}

inline int clampInt(int x, int lo, int hi) noexcept {
  return x >= lo ? (x <= hi ? x : hi) : lo;
}

inline double signOf(double x) noexcept {
  return x > 0.0 ? 1.0 : (x < 0.0 ? -1.0 : 0.0);
}

// C1-continuous hard-knee Shockley diode clipper (symmetric 1N914 Si, asymmetric DS-V, or soft Ge).
// Never flips sign and preserves unity slope below knee while clamping crisply above Vf.
inline double hardDiodeClip(double x, double posKnee, double negKnee, double soft) noexcept {
  if (x > posKnee) {
    return posKnee + soft * fastTanh((x - posKnee) / soft);
  }
  if (x < -negKnee) {
    return -negKnee - soft * fastTanh((-x - negKnee) / soft);
  }
  return x;
}

inline double ratClip(double x) noexcept {
  // Authentic TAR anti-parallel 1N914 silicon diodes to ground (Vf ≈ 0.65-0.70V hard knee)
  return hardDiodeClip(x, 0.56, 0.58, 0.14);
}

inline double ventaurGeCurve(double x, double drvGain, double rail) noexcept {
  // Clown Ventaur 1N34A Germanium diode clipping with 18V charge-pump headroom scaling
  const double g = x * drvGain;
  const double clipped = hardDiodeClip(g, 0.28 * rail, 0.34 * rail, 0.32 * rail);
  return clipped / std::max(0.5, rail * 0.68);
}

enum class FxParamKey : uint8_t {
  DriveEnabled,
  DriveModel,
  DriveAmount,
  DriveTone,
  DriveBias,
  DriveBoost,
  DriveMix,
  ModEnabled,
  ModMode,
  SyncBpm,
  ModRate,
  ModRateSync,
  ModRateHzOverride,
  ModDepth,
  ModFeedback,
  ModMix,
  DelayEnabled,
  DelayModel,
  DelayTimeL,
  DelayTimeLSync,
  DelayTimeR,
  DelayTimeRSync,
  DelayLink,
  DelayPingPong,
  DelayFeedback,
  DelayDamp,
  DelayFlutter,
  DelayMix,
  ReverbEnabled,
  ReverbModel,
  ReverbPreDelay,
  ReverbSize,
  ReverbDecay,
  ReverbDamp,
  ReverbWidth,
  ReverbMix,
  EqModel,
  EqLowDb,
  EqMidDb,
  EqHighDb,
  ModWave,
  ShimLevel,
  ShimBloom,
  ShimTone,
  ShimPitch1,
  ShimPitch2,
  ShimBlend,
  CompModel,
  CompThreshold,
  CompRatio,
  CompMakeup,
  MasterGain,
};

const std::unordered_map<std::string_view, FxParamKey>& paramKeyMap() {
  static const std::unordered_map<std::string_view, FxParamKey> kMap = {
      {"driveEnabled", FxParamKey::DriveEnabled},
      {"driveModel", FxParamKey::DriveModel},
      {"driveAmount", FxParamKey::DriveAmount},
      {"driveTone", FxParamKey::DriveTone},
      {"driveBias", FxParamKey::DriveBias},
      {"driveBoost", FxParamKey::DriveBoost},
      {"driveMix", FxParamKey::DriveMix},
      {"modEnabled", FxParamKey::ModEnabled},
      {"modMode", FxParamKey::ModMode},
      {"syncBpm", FxParamKey::SyncBpm},
      {"modRate", FxParamKey::ModRate},
      {"modRateSync", FxParamKey::ModRateSync},
      {"modRateHzOverride", FxParamKey::ModRateHzOverride},
      {"modDepth", FxParamKey::ModDepth},
      {"modFeedback", FxParamKey::ModFeedback},
      {"modMix", FxParamKey::ModMix},
      {"delayEnabled", FxParamKey::DelayEnabled},
      {"delayModel", FxParamKey::DelayModel},
      {"delayTimeL", FxParamKey::DelayTimeL},
      {"delayTimeLSync", FxParamKey::DelayTimeLSync},
      {"delayTimeR", FxParamKey::DelayTimeR},
      {"delayTimeRSync", FxParamKey::DelayTimeRSync},
      {"delayLink", FxParamKey::DelayLink},
      {"delayPingPong", FxParamKey::DelayPingPong},
      {"delayFeedback", FxParamKey::DelayFeedback},
      {"delayDamp", FxParamKey::DelayDamp},
      {"delayFlutter", FxParamKey::DelayFlutter},
      {"delayMix", FxParamKey::DelayMix},
      {"reverbEnabled", FxParamKey::ReverbEnabled},
      {"reverbModel", FxParamKey::ReverbModel},
      {"reverbPreDelay", FxParamKey::ReverbPreDelay},
      {"reverbSize", FxParamKey::ReverbSize},
      {"reverbDecay", FxParamKey::ReverbDecay},
      {"reverbDamp", FxParamKey::ReverbDamp},
      {"reverbWidth", FxParamKey::ReverbWidth},
      {"reverbMix", FxParamKey::ReverbMix},
      {"eqModel", FxParamKey::EqModel},
      {"eqLowDb", FxParamKey::EqLowDb},
      {"eqMidDb", FxParamKey::EqMidDb},
      {"eqHighDb", FxParamKey::EqHighDb},
      {"modWave", FxParamKey::ModWave},
      {"shimLevel", FxParamKey::ShimLevel},
      {"shimBloom", FxParamKey::ShimBloom},
      {"shimTone", FxParamKey::ShimTone},
      {"shimPitch1", FxParamKey::ShimPitch1},
      {"shimPitch2", FxParamKey::ShimPitch2},
      {"shimBlend", FxParamKey::ShimBlend},
      {"compModel", FxParamKey::CompModel},
      {"compThreshold", FxParamKey::CompThreshold},
      {"compRatio", FxParamKey::CompRatio},
      {"compMakeup", FxParamKey::CompMakeup},
      {"masterGain", FxParamKey::MasterGain},
  };
  return kMap;
}

DriveModelId parseDriveModel(std::string_view s) noexcept {
  if (s == "tar_dist") return DriveModelId::TarDist;
  if (s == "ivanez_808") return DriveModelId::Ivanez808;
  if (s == "big_muv") return DriveModelId::BigMuv;
  if (s == "gross_dsv") return DriveModelId::GrossDsv;
  if (s == "alone_ventaur") return DriveModelId::AloneVentaur;
  if (s == "vuzz_face") return DriveModelId::VuzzFace;
  if (s == "gross_hmv") return DriveModelId::GrossHmv;
  if (s == "tube_amp") return DriveModelId::TubeAmp;
  if (s == "west_fold") return DriveModelId::WestFold;
  if (s == "vpc60_12") return DriveModelId::Vpc60;
  if (s == "bitcrusher") return DriveModelId::Bitcrusher;
  return DriveModelId::Tape1073;
}

ModModelId parseModModel(std::string_view s) noexcept {
  if (s == "phaser" || s == "vutron_2phase") return ModModelId::Vutron2Phase;
  if (s == "dimension_v") return ModModelId::DimensionV;
  if (s == "ensemble") return ModModelId::Ensemble;
  if (s == "small_stone_vaser") return ModModelId::SmallStoneVaser;
  if (s == "flanger") return ModModelId::Flanger;
  if (s == "tremolo") return ModModelId::Tremolo;
  if (s == "auto_wah") return ModModelId::AutoWah;
  if (s == "rotary") return ModModelId::Rotary;
  return ModModelId::Chorus;
}

DelayModelId parseDelayModel(std::string_view s) noexcept {
  if (s == "memory_van_vvd") return DelayModelId::MemoryVanVvd;
  if (s == "p3_evoplex") return DelayModelId::P3Evoplex;
  if (s == "duck_2290") return DelayModelId::Duck2290;
  if (s == "digital") return DelayModelId::Digital;
  if (s == "oil_container") return DelayModelId::OilContainer;
  return DelayModelId::SpaceVibe201;
}

ReverbModelId parseReverbModel(std::string_view s) noexcept {
  if (s == "plate_140") return ReverbModelId::Plate140;
  if (s == "spring_tank_3") return ReverbModelId::SpringTank3;
  if (s == "vrs_room") return ReverbModelId::VrsRoom;
  if (s == "shimmer_verb") return ReverbModelId::ShimmerVerb;
  if (s == "ambient_space") return ReverbModelId::AmbientSpace;
  if (s == "gated_80s") return ReverbModelId::Gated80s;
  return ReverbModelId::Hall224;
}

EqModelId parseEqModel(std::string_view s) noexcept {
  if (s == "vqp1a_tube") return EqModelId::Vqp1aTube;
  if (s == "eq_550v") return EqModelId::Eq550v;
  if (s == "clean_eq") return EqModelId::CleanDigital;
  return EqModelId::Console4000v;
}

CompModelId parseCompModel(std::string_view s) noexcept {
  if (s == "lava_opto") return CompModelId::LaVaOpto;
  if (s == "v176_fet") return CompModelId::V176Fet;
  if (s == "smooth") return CompModelId::Smooth;
  if (s == "punch") return CompModelId::Punch;
  if (s == "pump") return CompModelId::Pump;
  if (s == "crush") return CompModelId::Crush;
  if (s == "limit") return CompModelId::Limit;
  return CompModelId::VBusVca;
}

} // namespace

void MasterFxRack::ensureModBufs() {
  if (modBufL_.empty()) {
    modBufL_.assign(static_cast<size_t>(kModLen), 0.0f);
    modBufR_.assign(static_cast<size_t>(kModLen), 0.0f);
  }
}

void MasterFxRack::ensureDelayBufs() {
  if (dlyBufL_.empty()) {
    dlyBufL_.assign(static_cast<size_t>(kDlyLen), 0.0f);
    dlyBufR_.assign(static_cast<size_t>(kDlyLen), 0.0f);
  }
}

void MasterFxRack::ensureReverbBufs() {
  if (preDelayBufL_.empty()) {
    preDelayBufL_.assign(static_cast<size_t>(kPreLen), 0.0f);
    preDelayBufR_.assign(static_cast<size_t>(kPreLen), 0.0f);
    for (auto& b : fdnBufs_) b.assign(static_cast<size_t>(kFdnLen), 0.0f);
    for (auto& b : datDiffL_) b.assign(static_cast<size_t>(kDatDiffLen), 0.0f);
    for (auto& b : datDiffR_) b.assign(static_cast<size_t>(kDatDiffLen), 0.0f);
    datTankApA1_.assign(static_cast<size_t>(kDatAp1Len), 0.0f);
    datTankApA2_.assign(static_cast<size_t>(kDatAp2Len), 0.0f);
    datTankApB1_.assign(static_cast<size_t>(kDatAp1Len), 0.0f);
    datTankApB2_.assign(static_cast<size_t>(kDatAp2Len), 0.0f);
    datTankDelA1_.assign(static_cast<size_t>(kDatLen), 0.0f);
    datTankDelA2_.assign(static_cast<size_t>(kDatLen), 0.0f);
    datTankDelB1_.assign(static_cast<size_t>(kDatLen), 0.0f);
    datTankDelB2_.assign(static_cast<size_t>(kDatLen), 0.0f);
    shimBufL_.assign(static_cast<size_t>(kShimLen), 0.0f);
    shimBufR_.assign(static_cast<size_t>(kShimLen), 0.0f);
    for (auto& b : springBufs_) b.assign(static_cast<size_t>(kSpringLen), 0.0f);
  }
}

std::array<MasterFxRack::FxStageId, 6> MasterFxRack::parseChainOrder(std::string_view csv) noexcept {
  std::array<FxStageId, 6> out = {
      FxStageId::Drive, FxStageId::Mod, FxStageId::Delay,
      FxStageId::Reverb, FxStageId::Eq, FxStageId::Comp};
  if (csv.empty()) return out;
  std::array<bool, 6> used{};
  int count = 0;
  size_t pos = 0;
  while (pos < csv.size() && count < 6) {
    size_t comma = csv.find(',', pos);
    std::string_view tok = (comma == std::string_view::npos) ? csv.substr(pos) : csv.substr(pos, comma - pos);
    pos = (comma == std::string_view::npos) ? csv.size() : (comma + 1);
    while (!tok.empty() && tok.front() == ' ') tok.remove_prefix(1);
    while (!tok.empty() && tok.back() == ' ') tok.remove_suffix(1);
    int id = -1;
    if (tok == "drive") id = 0;
    else if (tok == "mod") id = 1;
    else if (tok == "delay") id = 2;
    else if (tok == "reverb") id = 3;
    else if (tok == "eq") id = 4;
    else if (tok == "comp") id = 5;
    if (id >= 0 && !used[static_cast<size_t>(id)]) {
      used[static_cast<size_t>(id)] = true;
      out[static_cast<size_t>(count++)] = static_cast<FxStageId>(id);
    }
  }
  for (int id = 0; id < 6 && count < 6; ++id) {
    if (!used[static_cast<size_t>(id)]) {
      out[static_cast<size_t>(count++)] = static_cast<FxStageId>(id);
    }
  }
  return out;
}

std::string MasterFxRack::formatChainOrder(const std::array<FxStageId, 6>& order) {
  static constexpr const char* kNames[6] = {"drive", "mod", "delay", "reverb", "eq", "comp"};
  std::string s;
  s.reserve(40);
  for (size_t i = 0; i < 6; ++i) {
    if (i > 0) s.push_back(',');
    s += kNames[static_cast<size_t>(order[i]) % 6];
  }
  return s;
}

void MasterFxRack::setParams(const ParamMap& params) {
  for (const auto& [k, v] : params) {
    if (k == "modRateHzOverride") continue;
    setParam(k, v);
  }
  if (auto it = params.find("modRateHzOverride"); it != params.end()) {
    setParam(it->first, it->second);
  }
}

void MasterFxRack::setParam(const std::string& key, const ParamVal& value) {
  if (key == "chainOrder") {
    chainOrder = parseChainOrder(value.asString());
    return;
  }
  if (key == "fxBypass") {
    fxBypass = value.asBool();
    return;
  }
  if (key == "eqEnabled") {
    const bool next = value.asBool();
    if (next != eqEnabled) {
      eqEnabled = next;
      eqLowL_ = eqLowR_ = eqMidHpL_ = eqMidHpR_ = 0.0;
      eqMidLpL_ = eqMidLpR_ = eqHighL_ = eqHighR_ = 0.0;
      eqVqp1aDipL_ = eqVqp1aDipR_ = 0.0;
    }
    return;
  }
  if (key == "compEnabled") {
    const bool next = value.asBool();
    if (next != compEnabled) {
      compEnabled = next;
      compEnv_ = compOptoSlowEnv_ = 0.0;
      compExtras_.reset();
    }
    return;
  }
  const auto& kMap = paramKeyMap();
  const auto it = kMap.find(std::string_view(key));
  if (it == kMap.end()) return;

  const double num = value.asNumber(std::numeric_limits<double>::quiet_NaN());

  auto getStringVal = [&value]() -> std::string {
    return value.asString();
  };

  switch (it->second) {
    case FxParamKey::DriveEnabled: {
      const bool next = value.asBool();
      if (next != driveEnabled) {
        driveEnabled = next;
        resetDriveState();
      }
      break;
    }
    case FxParamKey::DriveModel: {
      const DriveModelId prev = driveModel;
      const std::string owned = value.kind == ParamVal::Kind::String ? std::string() : getStringVal();
      const std::string_view sv = value.kind == ParamVal::Kind::String ? std::string_view(value.str) : std::string_view(owned);
      driveModel = parseDriveModel(sv);
      if (driveModel != prev) resetDriveState();
      break;
    }
    case FxParamKey::DriveAmount:
      if (std::isfinite(num)) driveAmount = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::DriveTone:
      if (std::isfinite(num)) driveTone = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::DriveBias:
      if (std::isfinite(num)) driveBias = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::DriveBoost:
      if (std::isfinite(num)) driveBoost = clamp(num, 0.0, 24.0);
      break;
    case FxParamKey::DriveMix:
      if (std::isfinite(num)) driveMix = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::ModEnabled: {
      const bool next = value.asBool();
      if (next != modEnabled) {
        modEnabled = next;
        if (next) ensureModBufs();
        resetModState();
      }
      break;
    }
    case FxParamKey::ModMode: {
      const ModModelId prev = modMode;
      const std::string owned = value.kind == ParamVal::Kind::String ? std::string() : getStringVal();
      const std::string_view sv = value.kind == ParamVal::Kind::String ? std::string_view(value.str) : std::string_view(owned);
      modMode = parseModModel(sv);
      if (modMode != prev) resetModState();
      break;
    }
    case FxParamKey::SyncBpm:
      if (std::isfinite(num)) syncBpm = clampBpm(num);
      break;
    case FxParamKey::ModRate:
      if (std::isfinite(num)) {
        modRate = clamp(num, 0.0, 1.0);
        modRateHzOverride = 0.0;
      }
      break;
    case FxParamKey::ModRateSync:
      modRateSync = value.asBool();
      break;
    case FxParamKey::ModRateHzOverride:
      if (std::isfinite(num)) {
        modRateHzOverride = (num > 0.0) ? clamp(num, 0.01, 500.0) : 0.0;
      }
      break;
    case FxParamKey::ModDepth:
      if (std::isfinite(num)) modDepth = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::ModFeedback:
      if (std::isfinite(num)) modFeedback = clamp(num, 0.0, 0.95);
      break;
    case FxParamKey::ModMix:
      if (std::isfinite(num)) modMix = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::DelayEnabled: {
      const bool next = value.asBool();
      if (next != delayEnabled) {
        delayEnabled = next;
        if (next) ensureDelayBufs();
        resetDelayState();
      }
      break;
    }
    case FxParamKey::DelayModel: {
      const DelayModelId prev = delayModel;
      const std::string owned = value.kind == ParamVal::Kind::String ? std::string() : getStringVal();
      const std::string_view sv = value.kind == ParamVal::Kind::String ? std::string_view(value.str) : std::string_view(owned);
      delayModel = parseDelayModel(sv);
      if (delayModel != prev) resetDelayState();
      break;
    }
    case FxParamKey::DelayTimeL:
      if (std::isfinite(num)) delayTimeL = clamp(num, 0.01, 1.5);
      break;
    case FxParamKey::DelayTimeLSync:
      delayTimeLSync = value.asBool();
      break;
    case FxParamKey::DelayTimeR:
      if (std::isfinite(num)) delayTimeR = clamp(num, 0.01, 1.5);
      break;
    case FxParamKey::DelayTimeRSync:
      delayTimeRSync = value.asBool();
      break;
    case FxParamKey::DelayLink:
      delayLink = value.asBool();
      break;
    case FxParamKey::DelayPingPong:
      delayPingPong = value.asBool();
      break;
    case FxParamKey::DelayFeedback:
      if (std::isfinite(num)) delayFeedback = clamp(num, 0.0, 1.05);
      break;
    case FxParamKey::DelayDamp:
      if (std::isfinite(num)) delayDamp = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::DelayFlutter:
      if (std::isfinite(num)) delayFlutter = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::DelayMix:
      if (std::isfinite(num)) delayMix = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::ReverbEnabled: {
      const bool next = value.asBool();
      if (next != reverbEnabled) {
        reverbEnabled = next;
        if (next) ensureReverbBufs();
        resetReverbState();
        if (!next && !delayEnabled && !modEnabled) {
          tailFramesRemaining_ = 0;
          lastTailPeak_ = 0.0;
          quietTailSamples_ = 0;
        }
      }
      break;
    }
    case FxParamKey::ReverbModel: {
      const ReverbModelId prev = reverbModel;
      const std::string owned = value.kind == ParamVal::Kind::String ? std::string() : getStringVal();
      const std::string_view sv = value.kind == ParamVal::Kind::String ? std::string_view(value.str) : std::string_view(owned);
      reverbModel = parseReverbModel(sv);
      if (reverbModel != prev) resetReverbState();
      break;
    }
    case FxParamKey::ReverbPreDelay:
      if (std::isfinite(num)) reverbPreDelay = clamp(num, 0.0, 0.25);
      break;
    case FxParamKey::ReverbSize:
      if (std::isfinite(num)) reverbSize = clamp(num, 0.1, 1.0);
      break;
    case FxParamKey::ReverbDecay:
      if (std::isfinite(num)) reverbDecay = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::ReverbDamp:
      if (std::isfinite(num)) reverbDamp = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::ReverbWidth:
      if (std::isfinite(num)) reverbWidth = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::ReverbMix:
      if (std::isfinite(num)) reverbMix = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::EqModel: {
      const std::string owned = value.kind == ParamVal::Kind::String ? std::string() : getStringVal();
      const std::string_view sv = value.kind == ParamVal::Kind::String ? std::string_view(value.str) : std::string_view(owned);
      eqModel = parseEqModel(sv);
      break;
    }
    case FxParamKey::EqLowDb:
      if (std::isfinite(num)) eqLowDb = clamp(num, -12.0, 12.0);
      break;
    case FxParamKey::EqMidDb:
      if (std::isfinite(num)) eqMidDb = clamp(num, -12.0, 12.0);
      break;
    case FxParamKey::EqHighDb:
      if (std::isfinite(num)) eqHighDb = clamp(num, -12.0, 12.0);
      break;
    case FxParamKey::ModWave: {
      const std::string owned = getStringVal();
      modWave.set(owned);
      break;
    }
    case FxParamKey::ShimLevel:
      if (std::isfinite(num)) shimLevel = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::ShimBloom:
      if (std::isfinite(num)) shimBloom = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::ShimTone:
      if (std::isfinite(num)) shimTone = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::ShimPitch1:
      if (std::isfinite(num)) shimPitch1 = clamp(num, -12.0, 24.0);
      break;
    case FxParamKey::ShimPitch2:
      if (std::isfinite(num)) shimPitch2 = clamp(num, -12.0, 24.0);
      break;
    case FxParamKey::ShimBlend:
      if (std::isfinite(num)) shimBlend = clamp(num, 0.0, 1.0);
      break;
    case FxParamKey::CompModel: {
      const std::string owned = value.kind == ParamVal::Kind::String ? std::string() : getStringVal();
      const std::string_view sv = value.kind == ParamVal::Kind::String ? std::string_view(value.str) : std::string_view(owned);
      const CompModelId prev = compModel;
      compModel = parseCompModel(sv);
      if (compModel != prev) compExtras_.reset();
      break;
    }
    case FxParamKey::CompThreshold:
      // Negative values are decibels (written by older presets and projects).
      if (std::isfinite(num))
        compThreshold = clamp(num < 0.0 ? std::sqrt(dbToGain(num) / 0.85) : num, 0.15, 1.0);
      break;
    case FxParamKey::CompRatio:
      if (std::isfinite(num)) compRatio = clamp(num, 1.0, 16.0);
      break;
    case FxParamKey::CompMakeup:
      if (std::isfinite(num)) compMakeup = clamp(num, 0.5, 2.5);
      break;
    case FxParamKey::MasterGain:
      if (std::isfinite(num)) masterGain = clamp(num, 0.0, 1.5);
      break;
  }
}

void MasterFxRack::resetDriveState() noexcept {
  driveLpL_ = 0.0;
  driveLpR_ = 0.0;
  driveHpL_ = 0.0;
  driveHpR_ = 0.0;
  driveMidHpL_ = 0.0;
  driveMidHpR_ = 0.0;
  driveToneLpL_ = 0.0;
  driveToneLpR_ = 0.0;
  driveDcL_ = 0.0;
  driveDcR_ = 0.0;
  driveSlewL_ = 0.0;
  driveSlewR_ = 0.0;
  driveHmLpL_ = 0.0;
  driveHmLpR_ = 0.0;
  driveHmBpL_ = 0.0;
  driveHmBpR_ = 0.0;
  driveHmLowIc1L_ = 0.0;
  driveHmLowIc2L_ = 0.0;
  driveHmLowIc1R_ = 0.0;
  driveHmLowIc2R_ = 0.0;
  driveHmPkIc1L_ = 0.0;
  driveHmPkIc2L_ = 0.0;
  driveHmPkIc1R_ = 0.0;
  driveHmPkIc2R_ = 0.0;
  drivePrevInL_ = 0.0;
  drivePrevInR_ = 0.0;
  driveFuzzEnvL_ = 0.0;
  driveFuzzEnvR_ = 0.0;
  driveAutoInEnv_ = 0.0;
  driveAutoOutEnv_ = 0.0;
  driveAutoGain_ = 1.0;
  lofiHoldL_ = 0.0;
  lofiHoldR_ = 0.0;
  lofiCounter_ = 0;
  crushPhase_ = 0.0;
}

void MasterFxRack::resetModState() noexcept {
  std::fill(modBufL_.begin(), modBufL_.end(), 0.0f);
  std::fill(modBufR_.begin(), modBufR_.end(), 0.0f);
  modWrite_ = 0;
  modLfo_ = 0.0;
  modLfo2_ = 0.0;
  phaserL_.fill(0.0);
  phaserR_.fill(0.0);
  phaserGL_ = -0.7;
  phaserGR_ = -0.7;
  modFbL_ = 0.0;
  modFbR_ = 0.0;
  modBbdLpL_ = 0.0;
  modBbdLpR_ = 0.0;
  modExtras_.reset();
  modWave.reset();
}

void MasterFxRack::resetDelayState() noexcept {
  std::fill(dlyBufL_.begin(), dlyBufL_.end(), 0.0f);
  std::fill(dlyBufR_.begin(), dlyBufR_.end(), 0.0f);
  dlyWrite_ = 0;
  dlyWowPhase_ = 0.0;
  dlyFlutterPhase_ = 0.0;
  dlyLpL_ = 0.0;
  dlyLpR_ = 0.0;
  dlyHpL_ = 0.0;
  dlyHpR_ = 0.0;
  dlyBumpL_ = 0.0;
  dlyBumpR_ = 0.0;
  dlyDuckEnv_ = 0.0;
  dlyCurSampL_ = 0.0;
  dlyCurSampR_ = 0.0;
  dlySlewInit_ = false;
  dlyMixCur_ = dlyFbCur_ = -1.0;
}

void MasterFxRack::resetReverbState() noexcept {
  revMixCur_ = revSizeCur_ = revPreCur_ = -1.0;
  std::fill(preDelayBufL_.begin(), preDelayBufL_.end(), 0.0f);
  std::fill(preDelayBufR_.begin(), preDelayBufR_.end(), 0.0f);
  preWrite_ = 0;
  for (auto& b : fdnBufs_) std::fill(b.begin(), b.end(), 0.0f);
  fdnDampStates_.fill(0.0);
  fdnWrites_.fill(0);
  fdnTaps_.fill(0.0);
  for (auto& b : datDiffL_) std::fill(b.begin(), b.end(), 0.0f);
  for (auto& b : datDiffR_) std::fill(b.begin(), b.end(), 0.0f);
  datDiffWL_.fill(0);
  datDiffWR_.fill(0);
  std::fill(datTankApA1_.begin(), datTankApA1_.end(), 0.0f);
  std::fill(datTankApA2_.begin(), datTankApA2_.end(), 0.0f);
  std::fill(datTankApB1_.begin(), datTankApB1_.end(), 0.0f);
  std::fill(datTankApB2_.begin(), datTankApB2_.end(), 0.0f);
  std::fill(datTankDelA1_.begin(), datTankDelA1_.end(), 0.0f);
  std::fill(datTankDelA2_.begin(), datTankDelA2_.end(), 0.0f);
  std::fill(datTankDelB1_.begin(), datTankDelB1_.end(), 0.0f);
  std::fill(datTankDelB2_.begin(), datTankDelB2_.end(), 0.0f);
  datLpA_ = 0.0;
  datLpB_ = 0.0;
  datDcA_ = 0.0;
  datDcB_ = 0.0;
  datWrite_ = 0;
  std::fill(shimBufL_.begin(), shimBufL_.end(), 0.0f);
  std::fill(shimBufR_.begin(), shimBufR_.end(), 0.0f);
  shimWrite_ = 0;
  shimPhase_ = 0.0;
  shimPhase2_ = 0.0;
  shimLpL_ = 0.0;
  shimLpR_ = 0.0;
  revGateEnv_ = 0.0;
  revGateHold_ = 0;
  revLfo_ = 0.0;
  for (auto& b : springBufs_) std::fill(b.begin(), b.end(), 0.0f);
  springApZ_.fill(0.0);
  springApZ2_.fill(0.0);
  springLp_.fill(0.0);
  springHp_.fill(0.0);
  springWrite_ = 0;
}

void MasterFxRack::reset() {
  resetDriveState();
  resetModState();
  resetDelayState();
  resetReverbState();
  eqLowL_ = 0.0;
  eqLowR_ = 0.0;
  eqMidLpL_ = 0.0;
  eqMidLpR_ = 0.0;
  eqMidHpL_ = 0.0;
  eqMidHpR_ = 0.0;
  eqHighL_ = 0.0;
  eqHighR_ = 0.0;
  eqVqp1aDipL_ = 0.0;
  eqVqp1aDipR_ = 0.0;
  compEnv_ = 0.0;
  compExtras_.reset();
  compOptoSlowEnv_ = 0.0;
  tailFramesRemaining_ = 0;
  lastTailPeak_ = 0.0;
  quietTailSamples_ = 0;
}

void MasterFxRack::releaseMemory() {
  reset();
  auto freeVec = [](std::vector<float>& v) { std::vector<float>().swap(v); };
  freeVec(modBufL_);
  freeVec(modBufR_);
  freeVec(dlyBufL_);
  freeVec(dlyBufR_);
  freeVec(preDelayBufL_);
  freeVec(preDelayBufR_);
  for (auto& b : fdnBufs_) freeVec(b);
  for (auto& b : datDiffL_) freeVec(b);
  for (auto& b : datDiffR_) freeVec(b);
  freeVec(datTankApA1_);
  freeVec(datTankApA2_);
  freeVec(datTankApB1_);
  freeVec(datTankApB2_);
  freeVec(datTankDelA1_);
  freeVec(datTankDelA2_);
  freeVec(datTankDelB1_);
  freeVec(datTankDelB2_);
  freeVec(shimBufL_);
  freeVec(shimBufR_);
  for (auto& b : springBufs_) freeVec(b);
}

namespace {
inline double tapAt(const float* buf, int write, double len, int mask) noexcept {
  const int i = static_cast<int>(len);
  const double f = len - static_cast<double>(i);
  const double a = static_cast<double>(buf[static_cast<size_t>((write - i) & mask)]);
  if (f <= 0.0) return a;
  return a + (static_cast<double>(buf[static_cast<size_t>((write - i - 1) & mask)]) - a) * f;
}

// Every reverb length that depends on SIZE or PRE-DELAY, so they can glide together.
enum RevLen : size_t {
  kErL0, kErL1, kErL2, kErL3, kErR0, kErR1, kErR2, kErR3,
  kApA1, kApB1, kApA2, kApB2, kDelA1, kDelB1, kDelA2, kDelB2,
  kOutLB1a, kOutLB1b, kOutLApB2, kOutLB2, kOutLA1, kOutLApA2,
  kOutRA1a, kOutRA1b, kOutRApA2, kOutRA2, kOutRB1, kOutRApB2,
  kSpr0, kSpr1, kSpr2,
  kFdn0, kPreSamps = kFdn0 + 8, kRevLenCount
};
}  // namespace

double MasterFxRack::readModLinear(const std::vector<float>& buf, double delaySamples) const noexcept {
  const double pos = static_cast<double>(modWrite_) - delaySamples;
  const double fl = std::floor(pos);
  const int i0 = static_cast<int>(fl) & kModMask;
  const int i1 = (i0 + 1) & kModMask;
  const double frac = pos - fl;
  const double s0 = static_cast<double>(buf[static_cast<size_t>(i0)]);
  const double s1 = static_cast<double>(buf[static_cast<size_t>(i1)]);
  return s0 + (s1 - s0) * frac;
}

double MasterFxRack::readDlyLinear(const std::vector<float>& buf, double delaySamples) const noexcept {
  const double pos = static_cast<double>(dlyWrite_) - delaySamples;
  const double fl = std::floor(pos);
  const int i0 = static_cast<int>(fl) & kDlyMask;
  const int i1 = (i0 + 1) & kDlyMask;
  const double frac = pos - fl;
  const double s0 = static_cast<double>(buf[static_cast<size_t>(i0)]);
  const double s1 = static_cast<double>(buf[static_cast<size_t>(i1)]);
  return s0 + (s1 - s0) * frac;
}

bool MasterFxRack::isCleanBypass() const noexcept {
  if (fxBypass) return std::abs(outputGain() - 1.0) < 0.002;
  const bool eqActive = eqEnabled && (std::abs(eqLowDb) > 0.02 || std::abs(eqMidDb) > 0.02 || std::abs(eqHighDb) > 0.02);
  const bool compActive = compWorks();
  return !driveEnabled &&
         !modEnabled &&
         !delayEnabled &&
         !reverbEnabled &&
         !eqActive &&
         !compActive &&
         std::abs(outputGain() - 1.0) < 0.002;
}

bool MasterFxRack::hasTailActivity() const noexcept {
  if (fxBypass) return false;
  const bool hasTimeBasedFx =
      (delayEnabled && delayMix > 0.001) ||
      (reverbEnabled && reverbMix > 0.001) ||
      (modEnabled && modMix > 0.001);
  if (!hasTimeBasedFx) return false;
  return tailFramesRemaining_ > 0 || lastTailPeak_ > 1e-6;
}

double MasterFxRack::computeMaxTailSec() const noexcept {
  double tailSec = 0.0;
  if (delayEnabled && delayMix > 0.001) {
    const double fb = clamp(delayFeedback, 0.0, 0.985);
    const double effL = delayTimeLSync
        ? syncedDelaySec(syncBpm, (clamp(delayTimeL, 0.01, 1.5) - 0.01) / 1.49, 4.2)
        : delayTimeL;
    const double effR = delayLink
        ? effL
        : (delayTimeRSync
               ? syncedDelaySec(syncBpm, (clamp(delayTimeR, 0.01, 1.5) - 0.01) / 1.49, 4.2)
               : delayTimeR);
    const double t = std::max(effL, effR);
    const double repeats = delayModel == DelayModelId::Digital && fb > 0.0
        ? 1.0 + std::ceil(std::log(1e-6) / std::log(std::min(fb, 0.95)))
        : std::min(48.0, 4.5 / std::max(0.025, 1.0 - fb));
    tailSec = std::max(tailSec, t * repeats + 1.5);
  }
  if (reverbEnabled && reverbMix > 0.001) {
    const double decSec = 0.8 + std::pow(clamp(reverbDecay, 0.0, 1.0), 2.15) * 32.0;
    const double mult = (reverbModel == ReverbModelId::ShimmerVerb || reverbModel == ReverbModelId::AmbientSpace)
                            ? 1.75
                            : (reverbModel == ReverbModelId::SpringTank3 ? 0.85 : 1.25);
    tailSec = std::max(tailSec, reverbPreDelay + decSec * mult);
  }
  if (modEnabled && modMix > 0.001) {
    tailSec = std::max(tailSec, 0.65);
  }
  return tailSec;
}

void MasterFxRack::process(float* bufL, float* bufR, int numSamples, double sampleRate) {
  if (numSamples <= 0 || bufL == nullptr || bufR == nullptr || !(sampleRate > 0.0) || !std::isfinite(sampleRate)) {
    return;
  }
  ScopedNoDenormals noDenormals;
  const bool loopValid = (loop.sendL != nullptr && loop.sendR != nullptr &&
                          loop.retL != nullptr && loop.retR != nullptr);
  const int loopPos = (loopValid && !fxBypass) ? std::clamp(loop.pos, 0, 6) : -1;
  if (loopPos < 0 && isCleanBypass()) {
    return;
  }

  double inPeak = 0.0;
  for (int i = 0; i < numSamples; ++i) {
    const double a = std::abs(static_cast<double>(bufL[i])) + std::abs(static_cast<double>(bufR[i]));
    if (a > inPeak) inPeak = a;
  }

  // === 1. DRIVE / SATURATION PARAMETERS (12 SCHEMATIC CIRCUITS + 2x OVERSAMPLING + PRE-BOOST) ===
  const double osRate = sampleRate * 2.0;
  const double boostGain = dbToGain(clamp(driveBoost, 0.0, 24.0));
  double drvGain = 1.3 + driveAmount * 14.0;
  switch (driveModel) {
    case DriveModelId::BigMuv:
      // 4-stage 2N5088/1N914 cascaded violin sustain (up to ~220x)
      drvGain = 6.0 + std::pow(driveAmount, 1.45) * 165.0;
      break;
    case DriveModelId::GrossHmv:
      // Extreme dual op-amp hard-clipping Swedish Chainsaw core (up to ~240x)
      drvGain = 10.0 + std::pow(driveAmount, 1.45) * 230.0;
      break;
    case DriveModelId::TarDist:
      // Authentic 1978 LM308N non-inverting gain stage (4x..185x, up to +69 dB with Boost)
      drvGain = 4.0 + std::pow(driveAmount, 1.55) * 181.0;
      break;
    case DriveModelId::GrossDsv:
      // Toshiba TA7136AP + 1N4148/LED asymmetric hard clipper (4x..150x)
      drvGain = 4.0 + std::pow(driveAmount, 1.5) * 146.0;
      break;
    case DriveModelId::VuzzFace:
      // Dual AC128 Germanium Q1->Q2 high-gain fuzz (8x..180x)
      drvGain = 8.0 + std::pow(driveAmount, 1.35) * 172.0;
      break;
    case DriveModelId::Ivanez808:
      // JRC4558D 720Hz mid-hump overdrive (3.5x..95x)
      drvGain = 3.5 + std::pow(driveAmount, 1.45) * 91.5;
      break;
    case DriveModelId::AloneVentaur:
      // Dual-gang clean/overdrive + 1N34A Ge clippers (3x..70x)
      drvGain = 3.0 + std::pow(driveAmount, 1.45) * 67.0;
      break;
    case DriveModelId::TubeAmp:
      // Dual 12AX7 triode preamp + EL34 sag (3x..65x)
      drvGain = 3.0 + std::pow(driveAmount, 1.4) * 62.0;
      break;
    case DriveModelId::WestFold:
      // Multi-stage wavefolder (1.5x..12x folds)
      drvGain = 1.5 + std::pow(driveAmount, 1.15) * 10.5;
      break;
    case DriveModelId::Tape1073:
      // 1073 Vape Marinair inductor + Reel A800 tape (1.3x..18x)
      drvGain = 1.3 + std::pow(driveAmount, 1.3) * 16.7;
      break;
    case DriveModelId::Vpc60:
    case DriveModelId::Bitcrusher:
      drvGain = 1.0 + driveAmount * 6.0;
      break;
  }

  // Note: genuine TAR FILTER control sweeps CW -> lower cutoff (inverse RC filter: 16kHz -> 480Hz)
  double drvToneHz = 2600.0 + driveTone * 13500.0;
  switch (driveModel) {
    case DriveModelId::TarDist:
      drvToneHz = 480.0 + std::pow(1.0 - driveTone, 1.7) * 15520.0;
      break;
    case DriveModelId::Ivanez808:
    case DriveModelId::AloneVentaur:
      drvToneHz = 1400.0 + driveTone * 9600.0;
      break;
    case DriveModelId::VuzzFace:
    case DriveModelId::TubeAmp:
    case DriveModelId::WestFold:
      drvToneHz = 1200.0 + driveTone * 12800.0;
      break;
    default:
      drvToneHz = 2400.0 + driveTone * 14000.0;
      break;
  }

  // 2x oversampled RC & SVF coefficients for analog distortion stages
  const double drvToneCoeff = 1.0 - std::exp((-TWO_PI * clamp(drvToneHz, 200.0, osRate * 0.44)) / osRate);
  const double ratSubHpCoeff = 1.0 - std::exp((-TWO_PI * 62.0) / osRate);     // 560R + 4.7uF leg (~60Hz)
  const double ratMidHpCoeff = 1.0 - std::exp((-TWO_PI * 1540.0) / osRate);   // 47R + 2.2uF leg (~1.54kHz)
  const double ts720Coeff = 1.0 - std::exp((-TWO_PI * 720.0) / osRate);       // 4.7k + 0.047uF (~720Hz)
  const double ds1HpCoeff = 1.0 - std::exp((-TWO_PI * 580.0) / osRate);       // DS-V pre-emphasis
  const double muffLpCoeff = 1.0 - std::exp((-TWO_PI * 460.0) / osRate);      // Large Muffin bass leg
  const double muffHpCoeff = 1.0 - std::exp((-TWO_PI * 1920.0) / osRate);     // Large Muffin treble leg
  const double tape1073BumpCoeff = 1.0 - std::exp((-TWO_PI * 105.0) / osRate);    // 1073 Vape head bump
  // Authentic GROSS HM-V 2nd-order TPT SVF resonant gyrators (87 Hz & 1.24 kHz)
  const double hmLowG = std::tan(PI * 87.0 / osRate);
  const double hmLowK = 1.0 / 2.2;
  const double hmLowA1 = 1.0 / (1.0 + hmLowG * (hmLowG + hmLowK));
  const double hmLowA2 = hmLowG * hmLowA1;
  const double hmLowA3 = hmLowG * hmLowA2;
  const double hmPkG = std::tan(PI * 1240.0 / osRate);
  const double hmPkK = 1.0 / 2.4;
  const double hmPkA1 = 1.0 / (1.0 + hmPkG * (hmPkG + hmPkK));
  const double hmPkA2 = hmPkG * hmPkA1;
  const double hmPkA3 = hmPkG * hmPkA2;

  // LM308N 30pF compensation slew limit (scaled for 2x oversampled rate)
  const double ratSlewMax = (0.16 + (1.0 - driveAmount) * 0.85) * (88200.0 / std::max(44100.0, osRate));
  const int lofiHoldSamples = std::max(1, jsRoundToInt(1.0 + (1.0 - driveTone) * 13.0 * (sampleRate / 44100.0)));
  const double lofiSteps = static_cast<double>(std::max(16, jsRoundToInt(2048.0 * std::pow(1.0 / 64.0, driveAmount * 0.85))));
  // Bitcrusher (12-bit -> 1-bit + clockwise 48kHz -> 300Hz zero-order hold SRR)
  const double crushBits = 12.0 * std::pow(1.0 / 12.0, driveAmount);
  const double crushLevels = std::pow(2.0, std::max(0.0, crushBits - 1.0));
  const double crushRateHz = clamp(48000.0 * std::pow(300.0 / 48000.0, driveTone), 300.0, sampleRate);
  const double crushPhaseInc = crushRateHz / sampleRate;
  const double envAtk = 1.0 - std::exp(-1.0 / (0.004 * osRate));
  const double envRel = 1.0 - std::exp(-1.0 / (0.095 * osRate));
  const double driveAutoAtk = 1.0 - std::exp(-1.0 / (0.004 * sampleRate));
  const double driveAutoRel = 1.0 - std::exp(-1.0 / (0.095 * sampleRate));
  const double driveDcCoeff = 1.0 - std::exp((-TWO_PI * 15.0) / sampleRate);

  // Precomputed loop-invariant drive terms
  const double westSym = (driveBias - 0.5) * 1.45;
  const double westNormC = std::sin(westSym * PI * 0.5);
  const double tape1073DrvNorm = 1.0 / std::tanh(std::max(0.7, drvGain * 0.45));

  // === 2. MODULATION PARAMETERS ===
  const bool modOn = modEnabled && modMix > 0.001;
  if (modOn) ensureModBufs();
  const bool isPhaser = (modMode == ModModelId::Vutron2Phase || modMode == ModModelId::SmallStoneVaser);
  // 0.05..20.0 Hz exponential knob range (50% = 1.00 Hz), plus manual typed override up to 500 Hz (audio-rate)
  const double modHz = modRateSync
      ? syncedRateHz(syncBpm, modRate)
      : (modRateHzOverride > 0.0
             ? clamp(modRateHzOverride, 0.01, 500.0)
             : modMode == ModModelId::Rotary ? ModSlotExtras::rotorHz(modRate)
                                             : (0.05 * std::pow(400.0, clamp(modRate, 0.0, 1.0))));
  modWave.prepare(sampleRate);
  const bool ownWave = !modWave.classic && modMode != ModModelId::Rotary;
  const bool modExtra = modMode == ModModelId::Tremolo || modMode == ModModelId::AutoWah || modMode == ModModelId::Rotary;
  const double bbdLpCoeff = 1.0 - std::exp((-TWO_PI * 6200.0) / sampleRate);

  // === 3. DELAY PARAMETERS ===
  const bool dlyOn = delayEnabled && (delayMix > 0.001 || dlyMixCur_ > 0.001);
  if (!delayEnabled) dlyMixCur_ = dlyFbCur_ = -1.0;
  if (dlyOn) ensureDelayBufs();
  const double maxDlySec = static_cast<double>(kDlyLen - 64) / sampleRate;
  const double effDelaySecL = delayTimeLSync
      ? syncedDelaySec(syncBpm, (clamp(delayTimeL, 0.01, 1.5) - 0.01) / 1.49, maxDlySec)
      : delayTimeL;
  const double effDelaySecR = delayLink
      ? effDelaySecL
      : (delayTimeRSync
             ? syncedDelaySec(syncBpm, (clamp(delayTimeR, 0.01, 1.5) - 0.01) / 1.49, maxDlySec)
             : delayTimeR);
  const double targetDlySampL = clamp(effDelaySecL * sampleRate, 64.0, static_cast<double>(kDlyLen - 64));
  const double targetDlySampR = delayLink
      ? targetDlySampL
      : clamp(effDelaySecR * sampleRate, 64.0, static_cast<double>(kDlyLen - 64));
  if (!dlySlewInit_) {
    dlyCurSampL_ = targetDlySampL;
    dlyCurSampR_ = targetDlySampR;
    dlySlewInit_ = true;
  }
  // Delay TIME glides like a tape head: at most an octave up (-1 sample/sample) or down (+0.5).
  const double dlySlewCoeff = 1.0 - std::exp(-1.0 / (0.12 * sampleRate));
  const double knobCoeff = 1.0 - std::exp(-1.0 / (0.015 * sampleRate));
  if (dlyOn && dlyMixCur_ < 0.0) { dlyMixCur_ = delayMix; dlyFbCur_ = delayFeedback; }
  double dlyCutHz = 1200.0 + (1.0 - delayDamp) * 11500.0;
  switch (delayModel) {
    case DelayModelId::Digital: break; // unfiltered taps
    case DelayModelId::MemoryVanVvd:
      dlyCutHz = 680.0 + (1.0 - delayDamp) * 4200.0;
      break;
    case DelayModelId::Duck2290:
      dlyCutHz = 3800.0 + (1.0 - delayDamp) * 15500.0;
      break;
    case DelayModelId::OilContainer:
      dlyCutHz = 850.0 + (1.0 - delayDamp) * 5200.0;
      break;
    case DelayModelId::SpaceVibe201:
    case DelayModelId::P3Evoplex:
      dlyCutHz = 1200.0 + (1.0 - delayDamp) * 11500.0;
      break;
  }
  const double dlyLpCoeff = 1.0 - std::exp((-TWO_PI * clamp(dlyCutHz, 200.0, sampleRate * 0.44)) / sampleRate);
  const double dlyHpCoeff = 1.0 - std::exp((-TWO_PI * (delayModel == DelayModelId::P3Evoplex ? 145.0 : 42.0)) / sampleRate);
  const double dlyBumpCoeff = 1.0 - std::exp((-TWO_PI * 105.0) / sampleRate);
  const double dlyDuckAtk = 1.0 - std::exp(-1.0 / (0.005 * sampleRate));
  const double dlyDuckRel = 1.0 - std::exp(-1.0 / (0.18 * sampleRate));

  // === 4. REVERB PARAMETERS ===
  const bool revOn = reverbEnabled && (reverbMix > 0.001 || revMixCur_ > 0.001);
  if (!reverbEnabled) revMixCur_ = revSizeCur_ = revPreCur_ = -1.0;
  if (revOn && revMixCur_ < 0.0) revMixCur_ = reverbMix;
  if (revOn) ensureReverbBufs();
  if (!std::isfinite(modLfo_)) modLfo_ = 0.0;
  if (!std::isfinite(modLfo2_)) modLfo2_ = 0.0;
  if (!std::isfinite(dlyWowPhase_)) dlyWowPhase_ = 0.0;
  if (!std::isfinite(dlyFlutterPhase_)) dlyFlutterPhase_ = 0.0;
  if (!std::isfinite(revLfo_)) revLfo_ = 0.0;
  if (!std::isfinite(shimPhase_)) shimPhase_ = 0.0;
  if (!std::isfinite(shimPhase2_)) shimPhase2_ = 0.0;

  const double srScale = sampleRate / 29761.0;
  const double revDecSec = 0.35 + std::pow(reverbDecay, 2.1) * 18.0;

  const double dDiffG1 = (reverbModel == ReverbModelId::Plate140 || reverbModel == ReverbModelId::AmbientSpace) ? 0.79 : 0.75;
  const double dDiffG2 = (reverbModel == ReverbModelId::Plate140 || reverbModel == ReverbModelId::AmbientSpace) ? 0.67 : 0.625;
  const std::array<int, 4> dDiffLensScaled = {
      clampInt(jsRoundToInt(static_cast<double>(kDatDiffLens[0]) * srScale), 16, kDatDiffLen - 64),
      clampInt(jsRoundToInt(static_cast<double>(kDatDiffLens[1]) * srScale), 16, kDatDiffLen - 64),
      clampInt(jsRoundToInt(static_cast<double>(kDatDiffLens[2]) * srScale), 16, kDatDiffLen - 64),
      clampInt(jsRoundToInt(static_cast<double>(kDatDiffLens[3]) * srScale), 16, kDatDiffLen - 64),
  };
  using Lens = std::array<double, kRevLenCount>;
  auto computeLens = [&](double size, double preSec, Lens& L) {
    auto set = [&](size_t k, int v) { L[k] = static_cast<double>(v); };
    // Early reflection prime taps (scaled to room size)
    const double erScale = (0.4 + size * 1.15) * (sampleRate / 44100.0);
    static constexpr double kEr[8] = {137.0, 311.0, 541.0, 823.0, 179.0, 379.0, 631.0, 919.0};
    for (size_t k = 0; k < 8; ++k) set(kErL0 + k, clampInt(jsRoundToInt(kEr[k] * erScale), 16, 12000));
    const int maxErSamp = static_cast<int>(std::max(L[kErL3], L[kErR3]));
    set(kPreSamps, clampInt(static_cast<int>(std::floor(preSec * sampleRate)), 0, kPreLen - maxErSamp - 64));
    // Dattorro Figure-8 tank delay lengths (classic 224 / Plate / Shimmer / Ambient Space / Gated 80s geometry)
    const double tankGeom =
        (reverbModel == ReverbModelId::Plate140)
            ? 0.68 * (0.62 + size * 0.52)
            : (reverbModel == ReverbModelId::ShimmerVerb
                   ? 1.25 * (0.72 + size * 0.62)
                   : (reverbModel == ReverbModelId::AmbientSpace
                          ? (0.38 + size * 1.45)
                          : (reverbModel == ReverbModelId::Gated80s
                                 ? 0.56 * (0.50 + size * 0.45)
                                 : 0.92 * (0.55 + size * 0.68))));
    auto tank = [&](size_t k, double base, int lo, int hi) { set(k, clampInt(jsRoundToInt(base * srScale * tankGeom), lo, hi)); };
    tank(kApA1, 672.0, 48, kDatAp1Len - 256);
    tank(kApB1, 908.0, 48, kDatAp1Len - 256);
    tank(kApA2, 1800.0, 64, kDatAp2Len - 128);
    tank(kApB2, 2656.0, 64, kDatAp2Len - 128);
    tank(kDelA1, 4453.0, 128, kDatLen - 256);
    tank(kDelB1, 4217.0, 128, kDatLen - 256);
    tank(kDelA2, 3720.0, 128, kDatLen - 256);
    tank(kDelB2, 3163.0, 128, kDatLen - 256);
    // Dattorro output tap offsets
    auto out = [&](size_t k, size_t from, double frac) { set(k, jsRoundToInt(L[from] * frac)); };
    out(kOutLB1a, kDelB1, 0.14); out(kOutLB1b, kDelB1, 0.67); out(kOutLApB2, kApB2, 0.62);
    out(kOutLB2, kDelB2, 0.54);  out(kOutLA1, kDelA1, 0.45);  out(kOutLApA2, kApA2, 0.19);
    out(kOutRA1a, kDelA1, 0.16); out(kOutRA1b, kDelA1, 0.72); out(kOutRApA2, kApA2, 0.58);
    out(kOutRA2, kDelA2, 0.52);  out(kOutRB1, kDelB1, 0.48);  out(kOutRApB2, kApB2, 0.24);
    // 3-Spring Tank
    const double sprScale = (0.65 + size * 0.75) * (sampleRate / 44100.0);
    set(kSpr0, clampInt(jsRoundToInt(1293.0 * sprScale), 120, kSpringLen - 128));
    set(kSpr1, clampInt(jsRoundToInt(1637.0 * sprScale), 120, kSpringLen - 128));
    set(kSpr2, clampInt(jsRoundToInt(1973.0 * sprScale), 120, kSpringLen - 128));
    // VRS FDN
    const double sizeScale = 0.45 + size * 0.85;
    for (size_t ch = 0; ch < 8; ++ch)
      set(kFdn0 + ch, clampInt(static_cast<int>(std::floor(static_cast<double>(kFdnBaseLens[ch]) * sizeScale * srScale)), 128, kFdnLen - 128));
  };

  // Where SIZE and PRE-DELAY are at the start and the end of this block (rate-limited, so the glide bends pitch).
  Lens lensFrom{}, lensTo{}, lens{};
  bool revGliding = false;
  if (revOn) {
    if (revSizeCur_ < 0.0) { revSizeCur_ = reverbSize; revPreCur_ = reverbPreDelay; }
    const double size0 = revSizeCur_, pre0 = revPreCur_;
    auto approach = [&](double& cur, double target, double maxPerSec) {
      const double diff = target - cur;
      const double maxStep = maxPerSec * numSamples / sampleRate;
      cur += clamp(diff * (1.0 - std::exp(-numSamples / (0.1 * sampleRate))), -maxStep, maxStep);
      if (std::abs(target - cur) < 1.0e-4) cur = target;
    };
    approach(revSizeCur_, reverbSize, 1.4);
    approach(revPreCur_, reverbPreDelay, 0.4);
    revGliding = (revSizeCur_ != size0 || revPreCur_ != pre0);
    computeLens(revSizeCur_, revPreCur_, lensTo);
    if (revGliding) computeLens(size0, pre0, lensFrom);
    lens = lensTo;
  }

  // datDecay is applied twice per half-tank (tankIn and damped), so use 0.5 * half-tank length for accurate RT60.
  const double datDecay = clamp(
      std::pow(0.001, (0.5 * (lensTo[kDelA1] + lensTo[kDelA2])) / (revDecSec * sampleRate)),
      0.12,
      0.975);
  const double datDampHz = 900.0 + (1.0 - reverbDamp) * 14500.0;
  const double datDampAlpha = 1.0 - std::exp((-TWO_PI * clamp(datDampHz, 400.0, sampleRate * 0.44)) / sampleRate);
  const double datDcCoeff = 1.0 - std::exp((-TWO_PI * 19.0) / sampleRate);
  const double gateAtkCoeff = 1.0 - std::exp(-1.0 / std::max(1.0, 0.002 * sampleRate));
  const double gateRelCoeff = 1.0 - std::exp(-1.0 / std::max(1.0, 0.018 * sampleRate));

  // 3-Spring Tank delays + chirp dispersion coefficient
  const double sprFb = clamp(0.28 + std::pow(reverbDecay, 0.65) * 0.56, 0.25, 0.87);
  const double sprLpCoeff = 1.0 - std::exp((-TWO_PI * (1400.0 + (1.0 - reverbDamp) * 3400.0)) / sampleRate);
  const double sprHpCoeff = 1.0 - std::exp((-TWO_PI * 165.0) / sampleRate);

  // VRS FDN precompute (compute avgLen from actual clamped lengths so RT60 stays exact at 44.1..192 kHz)
  double fdnLenSum = 0.0;
  for (size_t ch = 0; ch < 8; ++ch) fdnLenSum += lensTo[kFdn0 + ch];
  const double avgLen = revOn ? fdnLenSum * 0.125 : 1.0;
  const double fdnFbGain = clamp(std::pow(0.001, avgLen / (revDecSec * sampleRate)), 0.25, 0.992);
  const double fdnDampHz = 1100.0 + (1.0 - reverbDamp) * 14000.0;
  const double fdnDampAlpha = 1.0 - std::exp((-TWO_PI * clamp(fdnDampHz, 400.0, sampleRate * 0.44)) / sampleRate);

  // Shimmer +1/+2 octave pitch shifter (SR-scaled ~42.7 ms grain window)
  const double shimGrain = clamp(2048.0 * (sampleRate / 48000.0), 1024.0, static_cast<double>(kShimLen / 2));
  // A voice shifted by ratio r reads with a delay that moves by 1 - r samples per sample.
  const double shimRatio1 = std::pow(2.0, shimPitch1 / 12.0) - 1.0;
  const double shimRatio2 = std::pow(2.0, shimPitch2 / 12.0) - 1.0;
  const double shimInc1 = std::abs(shimRatio1) / shimGrain;
  const double shimInc2 = std::abs(shimRatio2) / shimGrain;
  const bool shimUp1 = shimRatio1 >= 0.0, shimUp2 = shimRatio2 >= 0.0;
  const double shimToneCoeff = shimTone > 0.995 ? 1.0
      : 1.0 - std::exp((-TWO_PI * std::min(400.0 * std::pow(40.0, shimTone), sampleRate * 0.44)) / sampleRate);
  // A shifted voice lands on other frequencies and cannot build up on itself. A unison one can, so there
  // BLOOM above half way takes the plain feedback down by as much as it adds.
  const double shimUnison = (std::abs(shimPitch1) < 0.5 ? 1.0 - shimBlend : 0.0) + (std::abs(shimPitch2) < 0.5 ? shimBlend : 0.0);
  const double shimReturn = 0.34 * (shimBloom <= 0.5 ? shimBloom * 2.0 : 0.5 + shimBloom);
  const double shimTank = 0.72 - std::max(0.0, shimBloom - 0.5) * 0.36 * shimUnison;

  // === 5. CONSOLE EQ & COMP COEFFICIENTS ===
  const double eqLowCoeff = 1.0 - std::exp((-TWO_PI * (eqModel == EqModelId::Vqp1aTube ? 75.0 : 110.0)) / sampleRate);
  const double eqVqp1aDipCoeff = 1.0 - std::exp((-TWO_PI * 240.0) / sampleRate);
  // 550 Proportion V: proportional-Q tightens mid band edges with |eqMidDb| instead of overshooting gain delta (prevents cut phase inversion)
  const double propNarrow = (eqModel == EqModelId::Eq550v) ? (1.0 + std::abs(eqMidDb) * 0.045) : 1.0;
  const double eqMidHpCoeff = 1.0 - std::exp((-TWO_PI * (420.0 * propNarrow)) / sampleRate);
  const double eqMidLpCoeff = 1.0 - std::exp((-TWO_PI * (2600.0 / propNarrow)) / sampleRate);
  const double eqHighCoeff = 1.0 - std::exp((-TWO_PI * (eqModel == EqModelId::Vqp1aTube ? 9200.0 : 4800.0)) / sampleRate);

  const double gLow = dbToGain(eqLowDb) - 1.0;
  const double gMid = dbToGain(eqMidDb) - 1.0;
  const double gHigh = dbToGain(eqHighDb) - 1.0;
  const bool runEq =
      eqEnabled &&
      (std::abs(eqLowDb) > 0.02 ||
       std::abs(eqMidDb) > 0.02 ||
       std::abs(eqHighDb) > 0.02);

  const bool compActive = compWorks();
  const double compAtk = 1.0 - std::exp(-1.0 / ((compModel == CompModelId::V176Fet ? 0.0005 : 0.010) * sampleRate));
  const double compRelFast = 1.0 - std::exp(
      -1.0 / ((compModel == CompModelId::V176Fet ? 0.065 : (compModel == CompModelId::LaVaOpto ? 0.06 : 0.14)) * sampleRate));
  const double compRelSlow = 1.0 - std::exp(-1.0 / (0.68 * sampleRate));
  const double compSlope = 1.0 - 1.0 / compRatio;
  const auto extraComp = compKind();
  if (compActive && extraComp != CompExtras::Kind::None)
    compExtras_.prepare(extraComp, sampleRate, compThreshold * compThreshold * 0.85, clamp((compRatio - 1.0) / 11.0, 0.0, 1.0), compMakeup);

  const bool drvEnabled = driveEnabled && driveMix > 0.001;
  const bool modReady = modOn && !modBufL_.empty() && !modBufR_.empty();
  const bool dlyReady = dlyOn && !dlyBufL_.empty() && !dlyBufR_.empty();
  const bool revReady = revOn && !preDelayBufL_.empty() && !preDelayBufR_.empty();
  const double midGain = 1.0;
  const double sideGain = reverbWidth * 1.15;
  const double loopMixCoeff = 1.0 - std::exp(-1.0 / (0.007 * sampleRate));

  double maxOutPeak = 0.0;

  for (int i = 0; i < numSamples; ++i) {
    double l = static_cast<double>(bufL[i]);
    double r = static_cast<double>(bufR[i]);
    if (!std::isfinite(l)) l = 0.0;
    if (!std::isfinite(r)) r = 0.0;

    auto exchangeLoop = [&] {
      loop.sendL[i] = static_cast<float>(l);
      loop.sendR[i] = static_cast<float>(r);
      loopMix_ += (loop.mix - loopMix_) * loopMixCoeff;
      double retL = static_cast<double>(loop.retL[i]);
      double retR = static_cast<double>(loop.retR[i]);
      if (!std::isfinite(retL)) retL = 0.0;
      if (!std::isfinite(retR)) retR = 0.0;
      l += (retL - l) * loopMix_;
      r += (retR - r) * loopMix_;
    };

    if (!fxBypass) {
    for (int stagePos = 0; stagePos < 6; ++stagePos) {
      if (stagePos == loopPos) exchangeLoop();
      switch (chainOrder[static_cast<size_t>(stagePos)]) {
        case FxStageId::Drive: {
    // ================================================================
    // 1. MULTI-CIRCUIT DRIVE / SATURATION / FUZZ / BITCRUSHER (12 CIRCUITS)
    // ================================================================
    if (drvEnabled) {
      const double dryL = l;
      const double dryR = r;
      const double inBoostL = l * boostGain;
      const double inBoostR = r * boostGain;
      double wL = inBoostL;
      double wR = inBoostR;

      if (driveModel == DriveModelId::Vpc60) {
        const int wL7 = jsRoundToInt(clamp(wL, -1e6, 1e6) * 7.0);
        const int jitter = (driveBias > 0.05 && ((lofiCounter_ + wL7) & 3) == 0) ? 1 : 0;
        if (lofiCounter_ == 0) {
          lofiHoldL_ = jsRound(clamp(wL * 1.2, -1.0, 1.0) * lofiSteps) / lofiSteps;
          lofiHoldR_ = jsRound(clamp(wR * 1.2, -1.0, 1.0) * lofiSteps) / lofiSteps;
        }
        lofiCounter_ = (lofiCounter_ + 1 + (jitter != 0 && lofiCounter_ > 0 ? 1 : 0)) % lofiHoldSamples;
        const double vpcCutHz = 1200.0 + (1.0 - driveBias * 0.38) * (1600.0 + driveTone * 11000.0);
        const double postCoeff = 1.0 - std::exp((-TWO_PI * clamp(vpcCutHz, 600.0, sampleRate * 0.44)) / sampleRate);
        driveToneLpL_ += (lofiHoldL_ - driveToneLpL_) * postCoeff;
        driveToneLpR_ += (lofiHoldR_ - driveToneLpR_) * postCoeff;
        wL = driveToneLpL_;
        wR = driveToneLpR_;
      } else if (driveModel == DriveModelId::Bitcrusher) {
        // Dedicated 1–12 Bit Hard Quantizer + Zero-Order Hold Sample-Rate Reducer (48 kHz -> 300 Hz)
        const double preDrv = 1.4 + driveBias * 10.6;
        const double dcAsym = driveBias * 0.12;
        const double jitt = (driveBias > 0.02)
                                ? (1.0 + 0.24 * driveBias * std::sin(crushPhase_ * 19.7 + wL * 11.0))
                                : 1.0;
        crushPhase_ += crushPhaseInc * jitt;
        if (crushPhase_ >= 1.0) {
          crushPhase_ -= std::floor(crushPhase_);
          const double dL = clamp(wL * preDrv + (std::abs(wL) > 1e-4 ? dcAsym : 0.0), -1.0, 1.0);
          const double dR = clamp(wR * preDrv + (std::abs(wR) > 1e-4 ? dcAsym : 0.0), -1.0, 1.0);
          // Blend hard digital ceiling clip (70%) + tanh punch (30%) so staircase steps stay razor-sharp
          const double sL = dL * 0.72 + fastTanh(wL * preDrv) * 0.28;
          const double sR = dR * 0.72 + fastTanh(wR * preDrv) * 0.28;
          if (crushBits <= 1.15) {
            // Brutal 1-bit comparator crunch with clean silence gate (zero DC hum when idle)
            lofiHoldL_ = (std::abs(wL) < 1e-4) ? 0.0 : (sL >= 0.0 ? 0.85 : -0.85);
            lofiHoldR_ = (std::abs(wR) < 1e-4) ? 0.0 : (sR >= 0.0 ? 0.85 : -0.85);
          } else {
            lofiHoldL_ = jsRound(clamp(sL, -1.0, 1.0) * crushLevels) / crushLevels;
            lofiHoldR_ = jsRound(clamp(sR, -1.0, 1.0) * crushLevels) / crushLevels;
          }
        }
        wL = lofiHoldL_;
        wR = lofiHoldR_;
      } else {
        // 2x Internal Oversampling for all 10 analog clipping/folding schematics (eliminates harsh aliasing!)
        double accL = 0.0;
        double accR = 0.0;
        for (int os = 0; os < 2; ++os) {
          double sL = (os == 0) ? 0.5 * (drivePrevInL_ + inBoostL) : inBoostL;
          double sR = (os == 0) ? 0.5 * (drivePrevInR_ + inBoostR) : inBoostR;

          switch (driveModel) {
            case DriveModelId::TarDist: {
              // Genuine 1978 TAR schematic:
              // 1) Dual feedback HPF legs: 60Hz (560R+4.7uF) tightens sub + 1.54kHz (47R+2.2uF) squelch peak!
              // 2) Ruetz mod (driveBias) opens the 47R leg, reducing upper-mid gain & restoring thick low-end.
              driveHpL_ += (sL - driveHpL_) * ratSubHpCoeff;
              driveHpR_ += (sR - driveHpR_) * ratSubHpCoeff;
              const double tightL = sL - driveHpL_ * (1.0 - driveBias * 0.55);
              const double tightR = sR - driveHpR_ * (1.0 - driveBias * 0.55);

              driveMidHpL_ += (tightL - driveMidHpL_) * ratMidHpCoeff;
              driveMidHpR_ += (tightR - driveMidHpR_) * ratMidHpCoeff;
              const double hiMidL = tightL - driveMidHpL_;
              const double hiMidR = tightR - driveMidHpR_;

              const double ruetzCut = 1.0 - driveBias * 0.62;
              const double baseG = 1.0 + drvGain * (0.28 + driveBias * 0.14);
              const double midG = drvGain * 1.15 * ruetzCut;
              const double lmInL = tightL * baseG + hiMidL * midG;
              const double lmInR = tightR * baseG + hiMidR * midG;

              // 3) LM308N 30pF op-amp slew limiting + ±11V supply rail saturation
              const double dL = clamp(lmInL - driveSlewL_, -ratSlewMax * 6.0, ratSlewMax * 6.0);
              const double dR = clamp(lmInR - driveSlewR_, -ratSlewMax * 6.0, ratSlewMax * 6.0);
              driveSlewL_ = clamp(driveSlewL_ + dL, -18.0, 18.0);
              driveSlewR_ = clamp(driveSlewR_ + dR, -18.0, 18.0);

              // 4) Anti-parallel 1N914 hard silicon diode clippers to ground (fixed sign & C1-continuous!)
              const double clL = ratClip(driveSlewL_);
              const double clR = ratClip(driveSlewR_);

              // 5) Passive inverse RC FILTER (100kA + 1.5k + 3.3nF) + 2N5458 JFET output recovery
              driveToneLpL_ += (clL - driveToneLpL_) * drvToneCoeff;
              driveToneLpR_ += (clR - driveToneLpR_) * drvToneCoeff;
              sL = driveToneLpL_ * 1.24;
              sR = driveToneLpR_ * 1.24;
              break;
            }
            case DriveModelId::Ivanez808: {
              // JRC4558D 720Hz HPF in feedback loop: clean unity lows + screaming diode-clipped mids/highs
              driveHpL_ += (sL - driveHpL_) * ts720Coeff;
              driveHpR_ += (sR - driveHpR_) * ts720Coeff;
              const double lowL = driveHpL_;
              const double lowR = driveHpR_;
              const double midHiL = (sL - lowL) * drvGain;
              const double midHiR = (sR - lowR) * drvGain;
              // 1S1588 soft-feedback silicon diodes (asinh compression + slight asymmetry)
              const double clipL = hardDiodeClip(std::asinh(midHiL * 1.15) * 0.52, 0.58, 0.52, 0.28);
              const double clipR = hardDiodeClip(std::asinh(midHiR * 1.15) * 0.52, 0.58, 0.52, 0.28);
              const double cleanLow = 0.45 + driveBias * 0.65;
              const double sumL = lowL * cleanLow + clipL * 1.08;
              const double sumR = lowR * cleanLow + clipR * 1.08;
              driveToneLpL_ += (sumL - driveToneLpL_) * drvToneCoeff;
              driveToneLpR_ += (sumR - driveToneLpR_) * drvToneCoeff;
              sL = driveToneLpL_ * 1.05;
              sR = driveToneLpR_ * 1.05;
              break;
            }
            case DriveModelId::BigMuv: {
              // OTA Large Muffin: Q1 boost -> Q2 1N914 clipper -> Q3 1N914 clipper -> Passive Mid-Scoop Tone
              const double q1L = hardDiodeClip(sL * drvGain * 0.42, 0.52, 0.52, 0.22);
              const double q1R = hardDiodeClip(sR * drvGain * 0.42, 0.52, 0.52, 0.22);
              const double q2L = hardDiodeClip((q1L + 0.12 * q1L * q1L) * 4.8, 0.56, 0.54, 0.18);
              const double q2R = hardDiodeClip((q1R + 0.12 * q1R * q1R) * 4.8, 0.56, 0.54, 0.18);
              driveLpL_ += (q2L - driveLpL_) * muffLpCoeff;
              driveLpR_ += (q2R - driveLpR_) * muffLpCoeff;
              driveHpL_ += (q2L - driveHpL_) * muffHpCoeff;
              driveHpR_ += (q2R - driveHpR_) * muffHpCoeff;
              const double bassW = 1.0 - driveTone;
              const double trebW = driveTone;
              const double midLift = driveBias * 0.68;
              sL = (driveLpL_ * bassW * 1.45 + (q2L - driveHpL_) * trebW * 1.75 + q2L * midLift) * 1.08;
              sR = (driveLpR_ * bassW * 1.45 + (q2R - driveHpR_) * trebW * 1.75 + q2R * midLift) * 1.08;
              break;
            }
            case DriveModelId::GrossDsv: {
              // GROSS DS-V: pre-emphasis -> hard asymmetric 1N4148/LED clipping -> passive mid-scoop tone
              driveHpL_ += (sL - driveHpL_) * ds1HpCoeff;
              driveHpR_ += (sR - driveHpR_) * ds1HpCoeff;
              const double emphL = (sL + (sL - driveHpL_) * 0.85) * drvGain;
              const double emphR = (sR + (sR - driveHpR_) * 0.85) * drvGain;
              const double negKnee = 0.26 + driveBias * 0.30;
              const double clL = hardDiodeClip(emphL, 0.56, negKnee, 0.14);
              const double clR = hardDiodeClip(emphR, 0.56, negKnee, 0.14);
              driveToneLpL_ += (clL - driveToneLpL_) * drvToneCoeff;
              driveToneLpR_ += (clR - driveToneLpR_) * drvToneCoeff;
              sL = (driveToneLpL_ * (1.15 - driveTone * 0.55) + (clL - driveToneLpL_) * (0.45 + driveTone * 1.35)) * 1.15;
              sR = (driveToneLpR_ * (1.15 - driveTone * 0.55) + (clR - driveToneLpR_) * (0.45 + driveTone * 1.35)) * 1.15;
              break;
            }
            case DriveModelId::AloneVentaur: {
              // Clown Ventaur: dual-gang clean/overdrive + 1kHz mid push + 1N34A Ge clippers (18V headroom)
              driveHpL_ += (sL - driveHpL_) * ts720Coeff;
              driveHpR_ += (sR - driveHpR_) * ts720Coeff;
              const double odInL = sL + (sL - driveHpL_) * 0.65;
              const double odInR = sR + (sR - driveHpR_) * 0.65;
              const double cleanGain = std::max(0.0, 1.0 - driveAmount * 0.82);
              const double rail = 0.72 + driveBias * 0.68;
              const double blendL = sL * cleanGain * 0.85 + ventaurGeCurve(odInL, drvGain, rail) * (0.55 + driveAmount * 0.65);
              const double blendR = sR * cleanGain * 0.85 + ventaurGeCurve(odInR, drvGain, rail) * (0.55 + driveAmount * 0.65);
              driveToneLpL_ += (blendL - driveToneLpL_) * drvToneCoeff;
              driveToneLpR_ += (blendR - driveToneLpR_) * drvToneCoeff;
              sL = (driveToneLpL_ * 0.68 + blendL * (0.38 + driveTone * 0.35)) * 1.05;
              sR = (driveToneLpR_ * 0.68 + blendR * (0.38 + driveTone * 0.35)) * 1.05;
              break;
            }
            case DriveModelId::VuzzFace: {
              // Dual AC128 Germanium Q1->Q2 fuzz with authentic voltage-starve sputter gate
              const double absL = std::abs(sL);
              const double absR = std::abs(sR);
              driveFuzzEnvL_ += (absL - driveFuzzEnvL_) * (absL > driveFuzzEnvL_ ? envAtk : envRel);
              driveFuzzEnvR_ += (absR - driveFuzzEnvR_) * (absR > driveFuzzEnvR_ ? envAtk : envRel);
              const double sagThresh = (1.0 - driveBias) * 0.085;
              const double gateL = clamp((driveFuzzEnvL_ - sagThresh) * 22.0, 0.01, 1.0);
              const double gateR = clamp((driveFuzzEnvR_ - sagThresh) * 22.0, 0.01, 1.0);
              const double dcBias = (1.0 - driveBias) * 0.55;
              const double f1L = fastTanh((sL * drvGain * 0.55 + dcBias) * gateL) - fastTanh(dcBias * gateL);
              const double f1R = fastTanh((sR * drvGain * 0.55 + dcBias) * gateR) - fastTanh(dcBias * gateR);
              const double f2L = hardDiodeClip(f1L * 3.8, 0.68, 0.52, 0.22);
              const double f2R = hardDiodeClip(f1R * 3.8, 0.68, 0.52, 0.22);
              driveToneLpL_ += (f2L - driveToneLpL_) * drvToneCoeff;
              driveToneLpR_ += (f2R - driveToneLpR_) * drvToneCoeff;
              sL = driveToneLpL_ * 1.12;
              sR = driveToneLpR_ * 1.12;
              break;
            }
            case DriveModelId::GrossHmv: {
              // GROSS HM-V: Extreme cascaded hard-clipping + TRUE 2nd-order SVF gyrators at 87Hz & 1.24kHz!
              const double c1L = hardDiodeClip(sL * drvGain * 0.45, 0.50, 0.50, 0.14);
              const double c1R = hardDiodeClip(sR * drvGain * 0.45, 0.50, 0.50, 0.14);
              const double satL = hardDiodeClip(c1L * 4.5, 0.62, 0.60, 0.12);
              const double satR = hardDiodeClip(c1R * 4.5, 0.62, 0.60, 0.12);

              // 87 Hz resonant low gyrator (TPT SVF Bandpass)
              const double v3LL = satL - driveHmLowIc2L_;
              const double v1LL = hmLowA1 * driveHmLowIc1L_ + hmLowA2 * v3LL;
              const double v2LL = driveHmLowIc2L_ + hmLowA2 * driveHmLowIc1L_ + hmLowA3 * v3LL;
              driveHmLowIc1L_ = 2.0 * v1LL - driveHmLowIc1L_;
              driveHmLowIc2L_ = 2.0 * v2LL - driveHmLowIc2L_;

              const double v3LR = satR - driveHmLowIc2R_;
              const double v1LR = hmLowA1 * driveHmLowIc1R_ + hmLowA2 * v3LR;
              const double v2LR = driveHmLowIc2R_ + hmLowA2 * driveHmLowIc1R_ + hmLowA3 * v3LR;
              driveHmLowIc1R_ = 2.0 * v1LR - driveHmLowIc1R_;
              driveHmLowIc2R_ = 2.0 * v2LR - driveHmLowIc2R_;

              // 1.24 kHz Swedish Chainsaw resonant gyrator (TPT SVF Bandpass)
              const double v3PL = satL - driveHmPkIc2L_;
              const double v1PL = hmPkA1 * driveHmPkIc1L_ + hmPkA2 * v3PL;
              const double v2PL = driveHmPkIc2L_ + hmPkA2 * driveHmPkIc1L_ + hmPkA3 * v3PL;
              driveHmPkIc1L_ = 2.0 * v1PL - driveHmPkIc1L_;
              driveHmPkIc2L_ = 2.0 * v2PL - driveHmPkIc2L_;

              const double v3PR = satR - driveHmPkIc2R_;
              const double v1PR = hmPkA1 * driveHmPkIc1R_ + hmPkA2 * v3PR;
              const double v2PR = driveHmPkIc2R_ + hmPkA2 * driveHmPkIc1R_ + hmPkA3 * v3PR;
              driveHmPkIc1R_ = 2.0 * v1PR - driveHmPkIc1R_;
              driveHmPkIc2R_ = 2.0 * v2PR - driveHmPkIc2R_;

              const double lowAmt = driveBias * 2.2;
              const double sawAmt = 0.25 + driveTone * 2.6;
              sL = softLimit(satL * 0.72 + v1LL * lowAmt + v1PL * sawAmt);
              sR = softLimit(satR * 0.72 + v1LR * lowAmt + v1PR * sawAmt);
              break;
            }
            case DriveModelId::TubeAmp: {
              // Dual 12AX7 Triode preamp + asymmetric grid conduction + B+ supply sag
              const double absM = 0.5 * (std::abs(sL) + std::abs(sR));
              driveFuzzEnvL_ += (absM - driveFuzzEnvL_) * (absM > driveFuzzEnvL_ ? envAtk : envRel);
              const double sag = 1.0 / (1.0 + driveFuzzEnvL_ * 0.75);
              const double gridBias = (driveBias - 0.5) * 0.58;
              const double gridBiasOffset = fastTanh(gridBias);
              const double t1L = fastTanh(sL * drvGain * 0.45 * sag + gridBias) - gridBiasOffset;
              const double t1R = fastTanh(sR * drvGain * 0.45 * sag + gridBias) - gridBiasOffset;
              const double t2L = fastTanh((t1L * 2.4 + 0.18 * t1L * t1L)) * 0.96;
              const double t2R = fastTanh((t1R * 2.4 + 0.18 * t1R * t1R)) * 0.96;
              driveToneLpL_ += (t2L - driveToneLpL_) * drvToneCoeff;
              driveToneLpR_ += (t2R - driveToneLpR_) * drvToneCoeff;
              sL = driveToneLpL_;
              sR = driveToneLpR_;
              break;
            }
            case DriveModelId::WestFold: {
              // Cascaded multi-stage West-Coast Wavefolder
              const double stage1L = std::sin((sL * drvGain + westSym) * PI * 0.5) - westNormC;
              const double stage1R = std::sin((sR * drvGain + westSym) * PI * 0.5) - westNormC;
              const double fL = std::sin(stage1L * (1.0 + driveAmount * 1.8) * PI * 0.5);
              const double fR = std::sin(stage1R * (1.0 + driveAmount * 1.8) * PI * 0.5);
              driveToneLpL_ += (fastTanh(fL * 0.95) - driveToneLpL_) * drvToneCoeff;
              driveToneLpR_ += (fastTanh(fR * 0.95) - driveToneLpR_) * drvToneCoeff;
              sL = driveToneLpL_ * 0.96;
              sR = driveToneLpR_ * 0.96;
              break;
            }
            case DriveModelId::Tape1073:
            default: {
              // 1073 Vape Marinair iron-core bump + Reel A800 magnetic tape hysteresis saturation
              driveLpL_ += (sL - driveLpL_) * tape1073BumpCoeff;
              driveLpR_ += (sR - driveLpR_) * tape1073BumpCoeff;
              const double bump = (0.06 + driveBias * 0.48) * (0.4 + driveAmount * 0.6);
              const double inL = sL + driveLpL_ * bump;
              const double inR = sR + driveLpR_ * bump;
              const double satL = fastTanh((inL + 0.14 * driveAmount * inL * inL) * drvGain) * tape1073DrvNorm;
              const double satR = fastTanh((inR + 0.14 * driveAmount * inR * inR) * drvGain) * tape1073DrvNorm;
              driveToneLpL_ += (satL - driveToneLpL_) * drvToneCoeff;
              driveToneLpR_ += (satR - driveToneLpR_) * drvToneCoeff;
              sL = driveToneLpL_ * 0.96;
              sR = driveToneLpR_ * 0.96;
              break;
            }
          }
          accL += sL;
          accR += sR;
        }
        drivePrevInL_ = inBoostL;
        drivePrevInR_ = inBoostR;
        wL = accL * 0.5;
        wR = accR * 0.5;
      }

      // 15 Hz post-shaper DC blocker prevents asymmetric stages (even harmonics/bias) from injecting DC or starving auto-gain.
      driveDcL_ += (wL - driveDcL_) * driveDcCoeff;
      driveDcR_ += (wR - driveDcR_) * driveDcCoeff;
      wL -= driveDcL_;
      wR -= driveDcR_;

      // Smooth RMS-matched auto-gain compensation so high-gain Drive models (Large Muffin, Clown Ventaur, etc.)
      // match dry synth loudness instead of jumping +12 dB and clipping downstream.
      const double inMag = 0.5 * (std::abs(dryL) + std::abs(dryR));
      const double outMag = 0.5 * (std::abs(wL) + std::abs(wR));
      driveAutoInEnv_ += (inMag - driveAutoInEnv_) * (inMag > driveAutoInEnv_ ? driveAutoAtk : driveAutoRel);
      driveAutoOutEnv_ += (outMag - driveAutoOutEnv_) * (outMag > driveAutoOutEnv_ ? driveAutoAtk : driveAutoRel);
      const double targetAutoGain = clamp((driveAutoInEnv_ + 0.025) / (driveAutoOutEnv_ + 0.025), 0.16, 1.15);
      driveAutoGain_ += (targetAutoGain - driveAutoGain_) * driveAutoAtk;
      wL = safeFeedbackLimit(wL * driveAutoGain_, 2.0, 3.0);
      wR = safeFeedbackLimit(wR * driveAutoGain_, 2.0, 3.0);

      l = dryL * (1.0 - driveMix) + wL * driveMix;
      r = dryR * (1.0 - driveMix) + wR * driveMix;
    }
        } break;
        case FxStageId::Mod: {
    // ================================================================
    // 2. ICONIC MODULATION (CE-V / Dim V / Volina / 2Phase / Pebble Vaser / Flanger)
    // ================================================================
    if (modReady) {
      modLfo_ += modHz / sampleRate;
      if (modLfo_ >= 1.0) {
        modLfo_ -= 1.0;
        ++modWave.cycle;
      }

      double mWetL = 0.0;
      double mWetR = 0.0;

      if (modExtra) {
        if (modMode == ModModelId::Tremolo) {
          if (ownWave) {
            mWetL = l * (1.0 - modDepth * (1.0 - modWave.at(0, modLfo_)));
            mWetR = r * (1.0 - modDepth * (1.0 - modWave.at(1, modLfo_ + modFeedback / 0.95 * 0.5)));
          } else {
            ModSlotExtras::tremolo(modLfo_, modDepth, modFeedback / 0.95, l, r, mWetL, mWetR);
          }
        } else if (modMode == ModModelId::AutoWah) {
          modExtras_.wah(l, r, sampleRate, modRate, modDepth, modFeedback,
                         !modRateSync ? -1.0 : ownWave ? modWave.at(0, modLfo_) : 0.5 - 0.5 * std::cos(modLfo_ * TWO_PI), mWetL, mWetR);
        } else {
          modBufL_[static_cast<size_t>(modWrite_)] = static_cast<float>(l);
          modBufR_[static_cast<size_t>(modWrite_)] = static_cast<float>(r);
          modExtras_.turnRotors(modHz, sampleRate);
          modExtras_.rotary(sampleRate, modDepth, modFeedback / 0.95,
                            [this](int ch, double d) { return readModLinear(ch == 0 ? modBufL_ : modBufR_, d); }, mWetL, mWetR);
          modWrite_ = (modWrite_ + 1) & kModMask;
        }
      } else if (isPhaser) {
        const size_t stages = (modMode == ModModelId::Vutron2Phase) ? 6 : 4;
        const double sinP = std::sin(modLfo_ * TWO_PI);
        const double cosP = std::cos(modLfo_ * TWO_PI);
        const double lfoL = ownWave ? modWave.at(0, modLfo_) : std::max(0.0, 0.5 + 0.5 * sinP);
        const double lfoR = ownWave ? modWave.at(1, modLfo_ + (modMode == ModModelId::Vutron2Phase ? 0.25 : 0.5))
                                    : std::max(0.0, 0.5 + 0.5 * (modMode == ModModelId::Vutron2Phase ? cosP : -sinP));

        if ((i & 3) == 0) {
          const double phFreqL = clamp(180.0 + std::pow(lfoL, 1.4) * (2400.0 + modDepth * 3600.0), 60.0, sampleRate * 0.42);
          const double phFreqR = clamp(180.0 + std::pow(lfoR, 1.4) * (2400.0 + modDepth * 3600.0), 60.0, sampleRate * 0.42);
          const double tL = std::tan((PI * phFreqL) / sampleRate);
          const double tR = std::tan((PI * phFreqR) / sampleRate);
          const double gL = clamp((tL - 1.0) / (tL + 1.0), -0.985, 0.985);
          const double gR = clamp((tR - 1.0) / (tR + 1.0), -0.985, 0.985);
          phaserGL_ += (gL - phaserGL_) * 0.25;
          phaserGR_ += (gR - phaserGR_) * 0.25;
        }
        const double cL = phaserGL_;
        const double cR = phaserGR_;
        const double colorFb = (modMode == ModModelId::SmallStoneVaser)
                                   ? std::max(0.28, modFeedback * 0.88)
                                   : modFeedback * 0.85;

        double sL = l + modFbL_ * colorFb;
        double sR = r + modFbR_ * colorFb;
        for (size_t st = 0; st < stages; ++st) {
          const double zL = phaserL_[st];
          const double yL = cL * sL + zL;
          phaserL_[st] = sL - cL * yL;
          sL = yL;

          const double zR = phaserR_[st];
          const double yR = cR * sR + zR;
          phaserR_[st] = sR - cR * yR;
          sR = yR;
        }
        if (!std::isfinite(sL) || !std::isfinite(sR)) {
          phaserL_.fill(0.0);
          phaserR_.fill(0.0);
          modFbL_ = 0.0;
          modFbR_ = 0.0;
          mWetL = 0.0;
          mWetR = 0.0;
        } else {
          const double wetSatL = safeFeedbackLimit(sL);
          const double wetSatR = safeFeedbackLimit(sR);
          modFbL_ = wetSatL;
          modFbR_ = wetSatR;
          mWetL = wetSatL;
          mWetR = wetSatR;
        }
      } else {
        modBufL_[static_cast<size_t>(modWrite_)] = static_cast<float>(safeFeedbackLimit(l + modFbR_ * modFeedback * 0.52));
        modBufR_[static_cast<size_t>(modWrite_)] = static_cast<float>(safeFeedbackLimit(r + modFbL_ * modFeedback * 0.52));

        switch (modMode) {
          case ModModelId::Ensemble: {
            modLfo2_ += 5.7 / sampleRate;
            if (modLfo2_ >= 1.0) modLfo2_ -= 1.0;
            const double p0 = modLfo_ * TWO_PI;
            const double f0 = modLfo2_ * TWO_PI;
            const double s0 = ownWave ? modWave.at(0, modLfo_) * 2.0 - 1.0 : std::sin(p0);
            const double s1 = ownWave ? modWave.at(1, modLfo_ + 1.0 / 3.0) * 2.0 - 1.0 : std::sin(p0 + 2.0944);
            const double s2 = ownWave ? modWave.at(2, modLfo_ + 2.0 / 3.0) * 2.0 - 1.0 : std::sin(p0 + 4.1888);
            const double dA = (0.0052 + (s0 * 0.0018 + std::sin(f0) * 0.00045) * modDepth) * sampleRate;
            const double dB = (0.0052 + (s1 * 0.0018 + std::sin(f0 + 2.0944) * 0.00045) * modDepth) * sampleRate;
            const double dC = (0.0052 + (s2 * 0.0018 + std::sin(f0 + 4.1888) * 0.00045) * modDepth) * sampleRate;
            const double dBC = clamp(dB, 4.0, static_cast<double>(kModMask - 4));
            const double tA = readModLinear(modBufL_, clamp(dA, 4.0, static_cast<double>(kModMask - 4)));
            const double tB = 0.5 * (readModLinear(modBufL_, dBC) + readModLinear(modBufR_, dBC));
            const double tC = readModLinear(modBufR_, clamp(dC, 4.0, static_cast<double>(kModMask - 4)));
            mWetL = tA * 0.58 + tB * 0.42;
            mWetR = tB * 0.42 + tC * 0.58;
            modFbL_ = mWetL;
            modFbR_ = mWetR;
            break;
          }
          case ModModelId::DimensionV: {
            const double tri = ownWave ? modWave.at(0, modLfo_) * 2.0 - 1.0 : 1.0 - 4.0 * std::abs(jsRound(modLfo_ - 0.25) - (modLfo_ - 0.25));
            const double sweep = (0.0016 + modDepth * 0.0022) * sampleRate;
            const double tapL = readModLinear(modBufL_, clamp(0.0052 * sampleRate + tri * sweep, 1.0, static_cast<double>(kModMask - 4)));
            const double tapR = readModLinear(modBufR_, clamp(0.0091 * sampleRate - tri * sweep, 1.0, static_cast<double>(kModMask - 4)));
            mWetL = tapL - tapR * 0.52;
            mWetR = tapR - tapL * 0.52;
            modFbL_ = mWetL;
            modFbR_ = mWetR;
            break;
          }
          case ModModelId::Flanger: {
            const double expLfo = std::pow(ownWave ? modWave.at(0, modLfo_) : std::max(0.0, 0.5 + 0.5 * std::sin(modLfo_ * TWO_PI)), 1.8);
            const double dSamps = clamp((0.00035 + expLfo * (0.001 + modDepth * 0.0068)) * sampleRate, 1.0, static_cast<double>(kModMask - 4));
            const double tapL = readModLinear(modBufL_, dSamps);
            const double tapR = readModLinear(modBufR_, clamp(dSamps * 1.07, 1.0, static_cast<double>(kModMask - 4)));
            mWetL = safeFeedbackLimit(tapL);
            mWetR = safeFeedbackLimit(tapR);
            modFbL_ = mWetL;
            modFbR_ = mWetR;
            break;
          }
          case ModModelId::Tremolo:
          case ModModelId::AutoWah:
          case ModModelId::Rotary: break; // handled above
          case ModModelId::Chorus:
          case ModModelId::Vutron2Phase:
          case ModModelId::SmallStoneVaser: {
            const double lfoSin = ownWave ? modWave.at(0, modLfo_) * 2.0 - 1.0 : std::sin(modLfo_ * TWO_PI);
            const double tapL = readModLinear(modBufL_, clamp((0.0058 + lfoSin * modDepth * 0.0038) * sampleRate, 4.0, static_cast<double>(kModMask - 4)));
            const double tapR = readModLinear(modBufR_, clamp((0.0074 - lfoSin * modDepth * 0.0038) * sampleRate, 4.0, static_cast<double>(kModMask - 4)));
            modBbdLpL_ += (tapL - modBbdLpL_) * bbdLpCoeff;
            modBbdLpR_ += (tapR - modBbdLpR_) * bbdLpCoeff;
            mWetL = modBbdLpL_;
            mWetR = modBbdLpR_;
            modFbL_ = mWetL;
            modFbR_ = mWetR;
            break;
          }
        }
        modWrite_ = (modWrite_ + 1) & kModMask;
      }

      if (modExtra) { // these replace the dry signal, so MIX is a plain crossfade
        l += (mWetL - l) * modMix;
        r += (mWetR - r) * modMix;
      } else {
        l = l * (1.0 - modMix * 0.45) + mWetL * modMix * 0.72;
        r = r * (1.0 - modMix * 0.45) + mWetR * modMix * 0.72;
      }
    }
        } break;
        case FxStageId::Delay: {
    // ================================================================
    // 3. ICONIC DELAYS (Space Vibe 201 3-Head / DMM / P3 / 2290 / Oil Container)
    // ================================================================
    if (dlyReady) {
      dlyCurSampL_ += clamp((targetDlySampL - dlyCurSampL_) * dlySlewCoeff, -1.0, 0.5);
      dlyCurSampR_ += clamp((targetDlySampR - dlyCurSampR_) * dlySlewCoeff, -1.0, 0.5);
      if (std::abs(targetDlySampL - dlyCurSampL_) < 0.01) dlyCurSampL_ = targetDlySampL;
      if (std::abs(targetDlySampR - dlyCurSampR_) < 0.01) dlyCurSampR_ = targetDlySampR;
      dlyMixCur_ += (delayMix - dlyMixCur_) * knobCoeff;
      dlyFbCur_ += (delayFeedback - dlyFbCur_) * knobCoeff;
      const double dlySamplesL = dlyCurSampL_;
      const double dlySamplesR = dlyCurSampR_;

      dlyWowPhase_ += 0.58 / sampleRate;
      if (dlyWowPhase_ >= 1.0) dlyWowPhase_ -= 1.0;
      dlyFlutterPhase_ += (delayModel == DelayModelId::OilContainer ? 2.15 : 5.3) / sampleRate;
      if (dlyFlutterPhase_ >= 1.0) dlyFlutterPhase_ -= 1.0;

      const double wowDepth = (delayModel == DelayModelId::Duck2290) ? 0.0001 : 0.0018 * delayFlutter;
      const double flutterDepth = (delayModel == DelayModelId::Duck2290) ? 0.0 : 0.00075 * delayFlutter;
      const double modSec =
          std::sin(dlyWowPhase_ * TWO_PI) * wowDepth +
          std::sin(dlyFlutterPhase_ * TWO_PI) * flutterDepth;
      const bool digital = delayModel == DelayModelId::Digital;
      const double modSamps = digital ? 0.0 : modSec * sampleRate;

      double rdL = 0.0;
      double rdR = 0.0;
      constexpr double kMaxTap = static_cast<double>(kDlyLen - 64);

      if (delayModel == DelayModelId::SpaceVibe201) {
        const double h1L = readDlyLinear(dlyBufL_, clamp(dlySamplesL * 0.333 + modSamps * 0.5, 48.0, kMaxTap));
        const double h1R = readDlyLinear(dlyBufR_, clamp(dlySamplesR * 0.333 - modSamps * 0.5, 48.0, kMaxTap));
        const double h2L = readDlyLinear(delayPingPong ? dlyBufR_ : dlyBufL_, clamp((delayPingPong ? dlySamplesR : dlySamplesL) * 0.666 + modSamps * 0.8, 48.0, kMaxTap));
        const double h2R = readDlyLinear(delayPingPong ? dlyBufL_ : dlyBufR_, clamp((delayPingPong ? dlySamplesL : dlySamplesR) * 0.666 - modSamps * 0.8, 48.0, kMaxTap));
        const double h3L = readDlyLinear(dlyBufL_, clamp(dlySamplesL + modSamps, 48.0, kMaxTap));
        const double h3R = readDlyLinear(dlyBufR_, clamp(dlySamplesR - modSamps, 48.0, kMaxTap));
        // Normalized 3-head sum (= 1.0) prevents premature self-oscillation and keeps Ping-Pong OFF channels strictly isolated.
        rdL = h3L * 0.62 + h1L * 0.24 + h2L * 0.14;
        rdR = h3R * 0.62 + h1R * 0.24 + h2R * 0.14;
      } else if (delayModel == DelayModelId::OilContainer) {
        const double wob = std::sin(dlyFlutterPhase_ * TWO_PI) * (0.0032 * delayFlutter * sampleRate);
        const double priL = readDlyLinear(dlyBufL_, clamp(dlySamplesL + wob, 48.0, kMaxTap));
        const double priR = readDlyLinear(dlyBufR_, clamp(dlySamplesR - wob, 48.0, kMaxTap));
        const double secL = readDlyLinear(delayPingPong ? dlyBufR_ : dlyBufL_, clamp(dlySamplesL * 0.47 + modSamps, 48.0, kMaxTap));
        const double secR = readDlyLinear(delayPingPong ? dlyBufL_ : dlyBufR_, clamp(dlySamplesR * 0.47 - modSamps, 48.0, kMaxTap));
        rdL = priL * 0.65 + secL * 0.35;
        rdR = priR * 0.65 + secR * 0.35;
      } else {
        rdL = readDlyLinear(dlyBufL_, clamp(dlySamplesL + modSamps, 48.0, kMaxTap));
        rdR = readDlyLinear(dlyBufR_, clamp(dlySamplesR - modSamps, 48.0, kMaxTap));
      }

      double tapL = rdL;
      double tapR = rdR;
      if (delayModel == DelayModelId::P3Evoplex) {
        // Apply tape asymmetric saturation BEFORE HPF so the even-harmonic DC term is cleanly stripped.
        tapL = fastTanh((tapL + 0.12 * tapL * tapL) * 1.15);
        tapR = fastTanh((tapR + 0.12 * tapR * tapR) * 1.15);
      }

      dlyLpL_ += (tapL - dlyLpL_) * dlyLpCoeff;
      dlyLpR_ += (tapR - dlyLpR_) * dlyLpCoeff;
      dlyHpL_ += (dlyLpL_ - dlyHpL_) * dlyHpCoeff;
      dlyHpR_ += (dlyLpR_ - dlyHpR_) * dlyHpCoeff;
      double fL = digital ? rdL : dlyLpL_ - dlyHpL_;
      double fR = digital ? rdR : dlyLpR_ - dlyHpR_;

      if (delayModel == DelayModelId::SpaceVibe201 || delayModel == DelayModelId::P3Evoplex) {
        dlyBumpL_ += (fL - dlyBumpL_) * dlyBumpCoeff;
        dlyBumpR_ += (fR - dlyBumpR_) * dlyBumpCoeff;
        fL += dlyBumpL_ * 0.10;
        fR += dlyBumpR_ * 0.10;
      }

      const double fb = digital ? std::min(0.95, dlyFbCur_) : dlyFbCur_;
      double fbL = fb;
      double fbR = fb;
      if (!delayPingPong && fb > 1e-6 && fb < 1.0) {
        // Equalize wall-clock RT60 across asymmetric stereo delay times (e.g. 1/8 L vs 1/4 R)
        const double maxSamp = std::max(dlySamplesL, dlySamplesR);
        if (maxSamp > 1.0) {
          if (dlySamplesL < maxSamp - 0.5) fbL = std::pow(fb, dlySamplesL / maxSamp);
          if (dlySamplesR < maxSamp - 0.5) fbR = std::pow(fb, dlySamplesR / maxSamp);
        }
      }
      const double ppMono = (l + r) * 0.5;
      const double nextL = delayPingPong ? ppMono + fR * fb : l + fL * fbL;
      const double nextR = delayPingPong ? fL * fb : r + fR * fbR;

      // Linear-headroom feedback rail prevents clean echoes from distorting while bounding runaway fb
      dlyBufL_[static_cast<size_t>(dlyWrite_)] = static_cast<float>(safeFeedbackLimit(nextL));
      dlyBufR_[static_cast<size_t>(dlyWrite_)] = static_cast<float>(safeFeedbackLimit(nextR));
      dlyWrite_ = (dlyWrite_ + 1) & kDlyMask;

      // True studio dry/wet crossfade: unity dry up to 50%, fading smoothly to 0% dry / 100% unity wet at 100% MIX
      const double dryScale = (dlyMixCur_ <= 0.5) ? 1.0 : (1.0 - (dlyMixCur_ - 0.5) * 2.0);
      double wetScale = (dlyMixCur_ <= 0.5) ? (dlyMixCur_ * 2.0) : 1.0;
      if (delayModel == DelayModelId::Duck2290 && delayFlutter > 0.01) {
        const double dryLvl = std::max(std::abs(l), std::abs(r));
        dlyDuckEnv_ += (dryLvl - dlyDuckEnv_) * (dryLvl > dlyDuckEnv_ ? dlyDuckAtk : dlyDuckRel);
        const double duckAtten = clamp(1.0 - dlyDuckEnv_ * delayFlutter * 4.2, 0.12, 1.0);
        wetScale *= duckAtten;
      }

      l = l * dryScale + fL * wetScale;
      r = r * dryScale + fR * wetScale;
    }
        } break;
        case FxStageId::Reverb: {
    // ================================================================
    // 4. SCHEMATIC-ACCURATE REVERBS (Hall / Plate / 3-Spring / VRS / Shimmer)
    // ================================================================
    if (revReady) {
      if (revGliding) {
        const double t = static_cast<double>(i + 1) / static_cast<double>(numSamples);
        for (size_t k = 0; k < kRevLenCount; ++k) lens[k] = lensFrom[k] + (lensTo[k] - lensFrom[k]) * t;
      }
      preDelayBufL_[static_cast<size_t>(preWrite_)] = static_cast<float>(l);
      preDelayBufR_[static_cast<size_t>(preWrite_)] = static_cast<float>(r);
      const double preLen = lens[kPreSamps];
      const double preOutL = tapAt(preDelayBufL_.data(), preWrite_, preLen, kPreMask);
      const double preOutR = tapAt(preDelayBufR_.data(), preWrite_, preLen, kPreMask);

      // Offset early reflections by the pre-delay length so reverbPreDelay delays the full wet image cleanly
      const double erSumL =
          (tapAt(preDelayBufL_.data(), preWrite_, preLen + lens[kErL0], kPreMask) * 0.45 +
           tapAt(preDelayBufL_.data(), preWrite_, preLen + lens[kErL1], kPreMask) * 0.34 +
           tapAt(preDelayBufR_.data(), preWrite_, preLen + lens[kErL2], kPreMask) * 0.28 +
           tapAt(preDelayBufL_.data(), preWrite_, preLen + lens[kErL3], kPreMask) * 0.21) * 0.42;
      const double erSumR =
          (tapAt(preDelayBufR_.data(), preWrite_, preLen + lens[kErR0], kPreMask) * 0.45 +
           tapAt(preDelayBufR_.data(), preWrite_, preLen + lens[kErR1], kPreMask) * 0.34 +
           tapAt(preDelayBufL_.data(), preWrite_, preLen + lens[kErR2], kPreMask) * 0.28 +
           tapAt(preDelayBufR_.data(), preWrite_, preLen + lens[kErR3], kPreMask) * 0.21) * 0.42;
      preWrite_ = (preWrite_ + 1) & kPreMask;

      double wetL = 0.0;
      double wetR = 0.0;

      if (reverbModel == ReverbModelId::SpringTank3) {
        constexpr double gChirp = 0.64;
        double dL = preOutL * 0.8 + preOutR * 0.2;
        double dR = preOutR * 0.8 + preOutL * 0.2;
        for (size_t ap = 0; ap < 12; ++ap) {
          const double vL = dL - gChirp * springApZ_[ap];
          dL = gChirp * vL + springApZ_[ap];
          springApZ_[ap] = vL;

          const double vR = dR - gChirp * springApZ2_[ap];
          dR = gChirp * vR + springApZ2_[ap];
          springApZ2_[ap] = vR;
        }

        const double s0 = tapAt(springBufs_[0].data(), springWrite_, lens[kSpr0], kSpringMask);
        const double s1 = tapAt(springBufs_[1].data(), springWrite_, lens[kSpr1], kSpringMask);
        const double s2 = tapAt(springBufs_[2].data(), springWrite_, lens[kSpr2], kSpringMask);

        const double mixIn[3] = {
            dL * 0.65 + s1 * 0.14,
            (dL + dR) * 0.45 + (s0 + s2) * 0.1,
            dR * 0.65 + s1 * 0.14,
        };
        const double sRaw[3] = {s0, s1, s2};
        for (size_t sp = 0; sp < 3; ++sp) {
          springLp_[sp] += (sRaw[sp] - springLp_[sp]) * sprLpCoeff;
          springHp_[sp] += (springLp_[sp] - springHp_[sp]) * sprHpCoeff;
          const double springFiltered = safeFeedbackLimit((springLp_[sp] - springHp_[sp]) * sprFb + mixIn[sp]);
          springBufs_[sp][static_cast<size_t>(springWrite_)] = static_cast<float>(springFiltered);
        }
        springWrite_ = (springWrite_ + 1) & kSpringMask;
        wetL = (s0 * 0.75 + s1 * 0.55 - s2 * 0.25) * 0.78;
        wetR = (s2 * 0.75 + s1 * 0.55 - s0 * 0.25) * 0.78;
      } else if (reverbModel == ReverbModelId::VrsRoom) {
        const double revInMono = (preOutL + preOutR) * 0.36;
        double sum = 0.0;
        for (size_t ch = 0; ch < 8; ++ch) {
          const double dSample = tapAt(fdnBufs_[ch].data(), fdnWrites_[ch], lens[kFdn0 + ch], kFdnMask);
          fdnDampStates_[ch] += (dSample - fdnDampStates_[ch]) * fdnDampAlpha;
          const double v = fdnDampStates_[ch];
          fdnTaps_[ch] = v;
          sum += v;
        }
        const double hhScale = -0.25 * sum;
        double accL = 0.0;
        double accR = 0.0;
        for (size_t ch = 0; ch < 8; ++ch) {
          const double t = fdnTaps_[ch];
          const double fbVal = safeFeedbackLimit((t + hhScale) * fdnFbGain + revInMono);
          fdnBufs_[ch][static_cast<size_t>(fdnWrites_[ch])] = static_cast<float>(fbVal);
          fdnWrites_[ch] = (fdnWrites_[ch] + 1) & kFdnMask;
          if ((ch & 1u) == 0u) accL += t;
          else accR += t;
        }
        wetL = accL * 0.32 + erSumL * 0.62;
        wetR = accR * 0.32 + erSumR * 0.62;
      } else {
        const bool isPlate = (reverbModel == ReverbModelId::Plate140);
        const bool isShimmerVerb = (reverbModel == ReverbModelId::ShimmerVerb);
        const bool isAmbient = (reverbModel == ReverbModelId::AmbientSpace);
        const bool isGated = (reverbModel == ReverbModelId::Gated80s);
        const double erInScale = isPlate ? 0.15 : (isGated ? 0.72 : (isAmbient ? 0.55 : 0.45));
        double xL = preOutL * 0.5 + preOutR * 0.15 + erSumL * erInScale;
        double xR = preOutR * 0.5 + preOutL * 0.15 + erSumR * erInScale;

        for (size_t d = 0; d < 4; ++d) {
          const double g = d < 2 ? dDiffG1 : dDiffG2;
          auto& dBufL = datDiffL_[d];
          auto& dBufR = datDiffR_[d];
          const int wL = datDiffWL_[d];
          const int wR = datDiffWR_[d];
          const int dLen = dDiffLensScaled[d];

          const double tapL = static_cast<double>(dBufL[static_cast<size_t>((wL - dLen) & kDatDiffMask)]);
          const double vL = xL - g * tapL;
          dBufL[static_cast<size_t>(wL)] = static_cast<float>(vL);
          xL = tapL + g * vL;
          datDiffWL_[d] = (wL + 1) & kDatDiffMask;

          const double tapR = static_cast<double>(dBufR[static_cast<size_t>((wR - dLen) & kDatDiffMask)]);
          const double vR = xR - g * tapR;
          dBufR[static_cast<size_t>(wR)] = static_cast<float>(vR);
          xR = tapR + g * vR;
          datDiffWR_[d] = (wR + 1) & kDatDiffMask;
        }

        const double modRateHz = isAmbient ? 0.36 : (isPlate ? 0.55 : 0.92);
        const double modDepthSamp = isAmbient ? 16.0 : 10.0;
        revLfo_ += modRateHz / sampleRate;
        if (revLfo_ >= 1.0) revLfo_ -= 1.0;
        const double modExF = std::sin(revLfo_ * TWO_PI) * (modDepthSamp * srScale);

        const int dw = datWrite_;
        const double delB2Tap = tapAt(datTankDelB2_.data(), dw, lens[kDelB2], kDatMask);
        const double delA2Tap = tapAt(datTankDelA2_.data(), dw, lens[kDelA2], kDatMask);

        double shimFeedA = 0.0;
        double shimFeedB = 0.0;
        if (isShimmerVerb) {
          const double earlyTapA = static_cast<double>(datTankDelA1_[static_cast<size_t>((dw - static_cast<int>(lens[kDelA1] * 0.25)) & kDatMask)]);
          const double earlyTapB = static_cast<double>(datTankDelB1_[static_cast<size_t>((dw - static_cast<int>(lens[kDelB1] * 0.25)) & kDatMask)]);
          shimBufL_[static_cast<size_t>(shimWrite_)] = static_cast<float>(xL * 0.42 + earlyTapA * 0.42 + delA2Tap * 0.48);
          shimBufR_[static_cast<size_t>(shimWrite_)] = static_cast<float>(xR * 0.42 + earlyTapB * 0.42 + delB2Tap * 0.48);

          // Voice 1 (+12st by default)
          shimPhase_ = wrap01(shimPhase_ + shimInc1);
          const double pA = shimPhase_;
          const double pB = wrap01(pA + 0.5);
          const double dA1 = (shimUp1 ? 1.0 - pA : pA) * shimGrain;
          const double dB1 = (shimUp1 ? 1.0 - pB : pB) * shimGrain;
          const int iA0 = static_cast<int>(std::floor(dA1));
          const double fA = dA1 - static_cast<double>(iA0);
          const int iB0 = static_cast<int>(std::floor(dB1));
          const double fB = dB1 - static_cast<double>(iB0);
          const double wA = 0.5 - 0.5 * std::cos(TWO_PI * pA);
          const double wB = 1.0 - wA;
          const size_t sA0 = static_cast<size_t>((shimWrite_ - iA0) & kShimMask);
          const size_t sA1 = static_cast<size_t>((shimWrite_ - iA0 - 1) & kShimMask);
          const size_t sB0 = static_cast<size_t>((shimWrite_ - iB0) & kShimMask);
          const size_t sB1 = static_cast<size_t>((shimWrite_ - iB0 - 1) & kShimMask);
          const double oct1L =
              (static_cast<double>(shimBufL_[sA0]) * (1.0 - fA) + static_cast<double>(shimBufL_[sA1]) * fA) * wA +
              (static_cast<double>(shimBufL_[sB0]) * (1.0 - fB) + static_cast<double>(shimBufL_[sB1]) * fB) * wB;
          const double oct1R =
              (static_cast<double>(shimBufR_[sA0]) * (1.0 - fA) + static_cast<double>(shimBufR_[sA1]) * fA) * wA +
              (static_cast<double>(shimBufR_[sB0]) * (1.0 - fB) + static_cast<double>(shimBufR_[sB1]) * fB) * wB;

          // Voice 2 (+24st by default)
          shimPhase2_ = wrap01(shimPhase2_ + shimInc2);
          const double p2A = shimPhase2_;
          const double p2B = wrap01(p2A + 0.5);
          const double d2A = (shimUp2 ? 1.0 - p2A : p2A) * shimGrain;
          const double d2B = (shimUp2 ? 1.0 - p2B : p2B) * shimGrain;
          const int jA0 = static_cast<int>(std::floor(d2A));
          const double gA = d2A - static_cast<double>(jA0);
          const int jB0 = static_cast<int>(std::floor(d2B));
          const double gB = d2B - static_cast<double>(jB0);
          const double w2A = 0.5 - 0.5 * std::cos(TWO_PI * p2A);
          const double w2B = 1.0 - w2A;
          const size_t tA0 = static_cast<size_t>((shimWrite_ - jA0) & kShimMask);
          const size_t tA1 = static_cast<size_t>((shimWrite_ - jA0 - 1) & kShimMask);
          const size_t tB0 = static_cast<size_t>((shimWrite_ - jB0) & kShimMask);
          const size_t tB1 = static_cast<size_t>((shimWrite_ - jB0 - 1) & kShimMask);
          const double oct2L =
              (static_cast<double>(shimBufL_[tA0]) * (1.0 - gA) + static_cast<double>(shimBufL_[tA1]) * gA) * w2A +
              (static_cast<double>(shimBufL_[tB0]) * (1.0 - gB) + static_cast<double>(shimBufL_[tB1]) * gB) * w2B;
          const double oct2R =
              (static_cast<double>(shimBufR_[tA0]) * (1.0 - gA) + static_cast<double>(shimBufR_[tA1]) * gA) * w2A +
              (static_cast<double>(shimBufR_[tB0]) * (1.0 - gB) + static_cast<double>(shimBufR_[tB1]) * gB) * w2B;

          shimWrite_ = (shimWrite_ + 1) & kShimMask;
          // Bounded shimmer feedback gain keeps total tank loop gain < 1.0 even at decay=1.0, damp=0.0
          const double shimAmt = 0.52 + (1.0 - reverbDamp) * 0.24;
          shimLpL_ += (oct1L * (1.0 - shimBlend) + oct2L * shimBlend - shimLpL_) * shimToneCoeff;
          shimLpR_ += (oct1R * (1.0 - shimBlend) + oct2R * shimBlend - shimLpR_) * shimToneCoeff;
          const double rawA = shimLpL_ * shimAmt;
          const double rawB = shimLpR_ * shimAmt;
          shimFeedA = rawA + std::tanh(rawA * 1.4) * 0.14;
          shimFeedB = rawB + std::tanh(rawB * 1.4) * 0.14;
        }

        const double tankInA = safeFeedbackLimit(
            xL + (isShimmerVerb ? delB2Tap * shimTank + shimFeedB * shimReturn : delB2Tap) * datDecay);
        const double tankInB = safeFeedbackLimit(
            xR + (isShimmerVerb ? delA2Tap * shimTank + shimFeedA * shimReturn : delA2Tap) * datDecay);

        // Linearly interpolated modulated AP1 delay taps eliminate integer-stepping clicks
        const double tapLenApA1F = clamp(lens[kApA1] + modExF, 16.0, static_cast<double>(kDatAp1Len - 32));
        const int tapA1I = static_cast<int>(std::floor(tapLenApA1F));
        const double tapA1Frac = tapLenApA1F - static_cast<double>(tapA1I);
        const double apA1Tap =
            static_cast<double>(datTankApA1_[static_cast<size_t>((dw - tapA1I) & kDatAp1Mask)]) * (1.0 - tapA1Frac) +
            static_cast<double>(datTankApA1_[static_cast<size_t>((dw - tapA1I - 1) & kDatAp1Mask)]) * tapA1Frac;
        const double apA1V = tankInA + 0.7 * apA1Tap;
        datTankApA1_[static_cast<size_t>(dw & kDatAp1Mask)] = static_cast<float>(apA1V);
        const double apA1Out = apA1Tap - 0.7 * apA1V;
        datTankDelA1_[static_cast<size_t>(dw)] = static_cast<float>(apA1Out);

        const double delA1Tap = tapAt(datTankDelA1_.data(), dw, lens[kDelA1], kDatMask);
        datLpA_ += (delA1Tap - datLpA_) * datDampAlpha;
        datDcA_ += (datLpA_ - datDcA_) * datDcCoeff;
        const double dampedA = (datLpA_ - datDcA_) * datDecay;

        const double apA2Tap = tapAt(datTankApA2_.data(), dw, lens[kApA2], kDatAp2Mask);
        const double apA2V = dampedA - 0.5 * apA2Tap;
        datTankApA2_[static_cast<size_t>(dw & kDatAp2Mask)] = static_cast<float>(apA2V);
        datTankDelA2_[static_cast<size_t>(dw)] = static_cast<float>(apA2Tap + 0.5 * apA2V);

        const double tapLenApB1F = clamp(lens[kApB1] - modExF, 16.0, static_cast<double>(kDatAp1Len - 32));
        const int tapB1I = static_cast<int>(std::floor(tapLenApB1F));
        const double tapB1Frac = tapLenApB1F - static_cast<double>(tapB1I);
        const double apB1Tap =
            static_cast<double>(datTankApB1_[static_cast<size_t>((dw - tapB1I) & kDatAp1Mask)]) * (1.0 - tapB1Frac) +
            static_cast<double>(datTankApB1_[static_cast<size_t>((dw - tapB1I - 1) & kDatAp1Mask)]) * tapB1Frac;
        const double apB1V = tankInB + 0.7 * apB1Tap;
        datTankApB1_[static_cast<size_t>(dw & kDatAp1Mask)] = static_cast<float>(apB1V);
        const double apB1Out = apB1Tap - 0.7 * apB1V;
        datTankDelB1_[static_cast<size_t>(dw)] = static_cast<float>(apB1Out);

        const double delB1Tap = tapAt(datTankDelB1_.data(), dw, lens[kDelB1], kDatMask);
        datLpB_ += (delB1Tap - datLpB_) * datDampAlpha;
        datDcB_ += (datLpB_ - datDcB_) * datDcCoeff;
        const double dampedB = (datLpB_ - datDcB_) * datDecay;

        const double apB2Tap = tapAt(datTankApB2_.data(), dw, lens[kApB2], kDatAp2Mask);
        const double apB2V = dampedB - 0.5 * apB2Tap;
        datTankApB2_[static_cast<size_t>(dw & kDatAp2Mask)] = static_cast<float>(apB2V);
        datTankDelB2_[static_cast<size_t>(dw)] = static_cast<float>(apB2Tap + 0.5 * apB2V);

        const double outL =
            0.55 * tapAt(datTankDelB1_.data(), dw, lens[kOutLB1a], kDatMask) +
            0.45 * tapAt(datTankDelB1_.data(), dw, lens[kOutLB1b], kDatMask) -
            0.45 * tapAt(datTankApB2_.data(), dw, lens[kOutLApB2], kDatAp2Mask) +
            0.40 * tapAt(datTankDelB2_.data(), dw, lens[kOutLB2], kDatMask) -
            0.40 * tapAt(datTankDelA1_.data(), dw, lens[kOutLA1], kDatMask) -
            0.32 * tapAt(datTankApA2_.data(), dw, lens[kOutLApA2], kDatAp2Mask) +
            shimFeedA * (0.78 * 2.0 * shimLevel);

        const double outR =
            0.55 * tapAt(datTankDelA1_.data(), dw, lens[kOutRA1a], kDatMask) +
            0.45 * tapAt(datTankDelA1_.data(), dw, lens[kOutRA1b], kDatMask) -
            0.45 * tapAt(datTankApA2_.data(), dw, lens[kOutRApA2], kDatAp2Mask) +
            0.40 * tapAt(datTankDelA2_.data(), dw, lens[kOutRA2], kDatMask) -
            0.40 * tapAt(datTankDelB1_.data(), dw, lens[kOutRB1], kDatMask) -
            0.32 * tapAt(datTankApB2_.data(), dw, lens[kOutRApB2], kDatAp2Mask) +
            shimFeedB * (0.78 * 2.0 * shimLevel);

        datWrite_ = (dw + 1) & kDatMask;

        const double erMix = isPlate ? 0.16 : (isGated ? 0.88 : (isAmbient ? 0.44 : 0.48));
        const double wetScale = isShimmerVerb ? 0.98 : (isAmbient ? 0.88 : (isGated ? 0.92 : 0.62));
        wetL = safeAudioRail(outL * wetScale + erSumL * erMix);
        wetR = safeAudioRail(outR * wetScale + erSumR * erMix);

        if (isGated) {
          // Authentic 80s Gated Chamber envelope: triggers from post-predelay signal so pre-delay never starves the gate
          const double inMag = std::max(std::abs(preOutL), std::abs(preOutR));
          if (inMag > 0.006) {
            revGateHold_ = static_cast<int>((0.065 + reverbDecay * 0.335) * sampleRate);
          }
          const double targetGate = (revGateHold_ > 0) ? 1.0 : 0.0;
          if (revGateHold_ > 0) --revGateHold_;
          const double gateCoeff = (targetGate > revGateEnv_) ? gateAtkCoeff : gateRelCoeff;
          revGateEnv_ += (targetGate - revGateEnv_) * gateCoeff;
          wetL *= revGateEnv_;
          wetR *= revGateEnv_;
        }
      }

      const double revMid = 0.5 * (wetL + wetR) * midGain;
      const double revSide = 0.5 * (wetL - wetR) * sideGain;
      // True dry/wet crossfade: lush parallel blend up to 50%, smoothly fading dry to 0% at 100% wet
      revMixCur_ += (reverbMix - revMixCur_) * knobCoeff;
      const double dryGain = (revMixCur_ <= 0.5)
                                 ? (1.0 - revMixCur_ * 0.25)
                                 : (0.875 * (1.0 - (revMixCur_ - 0.5) * 2.0));
      const double wetMix = (revMixCur_ <= 0.5)
                                ? (revMixCur_ * 1.35)
                                : (0.675 + (revMixCur_ - 0.5) * 2.35);
      l = l * dryGain + (revMid + revSide) * wetMix;
      r = r * dryGain + (revMid - revSide) * wetMix;
    }
        } break;
        case FxStageId::Eq: {
    // ================================================================
    // 5. CONSOLE 3-BAND EQ (4000V / VQP1A Tube Trick / 550 Proportion V)
    // ================================================================
    if (runEq) {
      eqLowL_ += (l - eqLowL_) * eqLowCoeff;
      eqLowR_ += (r - eqLowR_) * eqLowCoeff;
      eqMidHpL_ += (l - eqMidHpL_) * eqMidHpCoeff;
      eqMidHpR_ += (r - eqMidHpR_) * eqMidHpCoeff;
      eqMidLpL_ += ((l - eqMidHpL_) - eqMidLpL_) * eqMidLpCoeff;
      eqMidLpR_ += ((r - eqMidHpR_) - eqMidLpR_) * eqMidLpCoeff;
      eqHighL_ += (l - eqHighL_) * eqHighCoeff;
      eqHighR_ += (r - eqHighR_) * eqHighCoeff;

      if (eqModel == EqModelId::Vqp1aTube) {
        eqVqp1aDipL_ += (l - eqVqp1aDipL_) * eqVqp1aDipCoeff;
        eqVqp1aDipR_ += (r - eqVqp1aDipR_) * eqVqp1aDipCoeff;
        const double vqp1aDip = eqLowDb > 0.1 ? -std::min(0.45, gLow * 0.36) : 0.0;
        l = safeAudioRail(l + eqLowL_ * gLow + eqVqp1aDipL_ * vqp1aDip + eqMidLpL_ * gMid + (l - eqHighL_) * gHigh);
        r = safeAudioRail(r + eqLowR_ * gLow + eqVqp1aDipR_ * vqp1aDip + eqMidLpR_ * gMid + (r - eqHighR_) * gHigh);
      } else {
        l += eqLowL_ * gLow + eqMidLpL_ * gMid + (l - eqHighL_) * gHigh;
        r += eqLowR_ * gLow + eqMidLpR_ * gMid + (r - eqHighR_) * gHigh;
      }
    }
        } break;
        case FxStageId::Comp: {
    // ================================================================
    // 6. BUS COMPRESSOR (Console G / LA-VA Opto Dual-Release / V176 FET)
    // ================================================================
    if (compActive && extraComp != CompExtras::Kind::None) {
      compExtras_.process(l, r);
    } else if (compActive) {
      const double absIn = std::max(std::abs(l), std::abs(r));
      const double rate = absIn > compEnv_ ? compAtk : compRelFast;
      compEnv_ += (absIn - compEnv_) * rate;
      double det = compEnv_;
      if (compModel == CompModelId::LaVaOpto) {
        compOptoSlowEnv_ += (absIn - compOptoSlowEnv_) * (absIn > compOptoSlowEnv_ ? compAtk * 0.45 : compRelSlow);
        det = compEnv_ * 0.55 + compOptoSlowEnv_ * 0.45;
      }
      // Map compThreshold (0.15..1.0) quadratically to -34 dB .. -1.4 dB so normal synth levels compress cleanly
      const double effThresh = std::max(0.015, compThreshold * compThreshold * 0.85);
      double gr = 1.0;
      if (det > effThresh) {
        const double over = det / effThresh;
        gr = std::pow(over, -compSlope);
      }
      const double gain = gr * compMakeup;
      l = safeAudioRail(l * gain);
      r = safeAudioRail(r * gain);
    }
        } break;
      } // switch (chainOrder)
    } // for (stagePos)
    if (loopPos == 6) exchangeLoop();
    } // if (!fxBypass)

    if (!std::isfinite(l) || !std::isfinite(r)) {
      reset();
      std::fill(bufL, bufL + numSamples, 0.0f);
      std::fill(bufR, bufR + numSamples, 0.0f);
      tailFramesRemaining_ = 0;
      lastTailPeak_ = 0.0;
      return;
    }
    const double rackGain = outputGain();
    const double effMasterGain = (rackGain <= 0.001) ? 0.0 : rackGain;
    // Full floating-point headroom (zero <0 dBFS soft-clipping inside Channel or Master FX)
    const double outL = safeAudioRail(l * effMasterGain);
    const double outR = safeAudioRail(r * effMasterGain);
    if (!std::isfinite(outL) || !std::isfinite(outR)) {
      reset();
      std::fill(bufL, bufL + numSamples, 0.0f);
      std::fill(bufR, bufR + numSamples, 0.0f);
      tailFramesRemaining_ = 0;
      lastTailPeak_ = 0.0;
      return;
    }
    bufL[i] = static_cast<float>(outL);
    bufR[i] = static_cast<float>(outR);
    const double ao = std::abs(outL) + std::abs(outR);
    if (ao > maxOutPeak) maxOutPeak = ao;
  }

  lastTailPeak_ = maxOutPeak;
  if (inPeak > 1e-6) {
    const double tailSec = computeMaxTailSec();
    tailFramesRemaining_ = tailSec > 0.0 ? jsRoundToInt64(sampleRate * tailSec) : 0;
    quietTailSamples_ = 0;
  } else if (tailFramesRemaining_ > 0) {
    tailFramesRemaining_ = std::max<int64_t>(0, tailFramesRemaining_ - static_cast<int64_t>(numSamples));
    if (maxOutPeak < 3e-7) {
      quietTailSamples_ += static_cast<int64_t>(numSamples);
      const double singleTapGapSec = std::max(
          std::max(delayEnabled ? std::max(targetDlySampL, targetDlySampR) / sampleRate : 0.0,
                   reverbEnabled ? reverbPreDelay : 0.0),
          2.15);
      if (quietTailSamples_ > jsRoundToInt64(sampleRate * (singleTapGapSec + 0.35))) {
        tailFramesRemaining_ = 0;
        lastTailPeak_ = 0.0;
      }
    } else {
      quietTailSamples_ = 0;
    }
  }
}

} // namespace VibeVolt::Dsp
