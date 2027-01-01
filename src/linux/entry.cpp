#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <thread>

#include "game/image.h"
#include "game/mod.h"
#include "linux/host.h"
#include "phone/phone.h"
#include "plugin/log.h"

namespace {

struct ConfigIds {
  pengvin_config_id_t units = 0;
  pengvin_config_id_t limit = 0;
  pengvin_config_id_t simple = 0;
  pengvin_config_id_t updateRate = 0;
  pengvin_config_id_t marginRight = 0;
  pengvin_config_id_t marginBottom = 0;
  pengvin_config_id_t numberPoints = 0;
  pengvin_config_id_t wideNumberPoints = 0;
} gConfigIds;

std::atomic<std::uint32_t> gUnits{0};
std::atomic<std::uint32_t> gLimit{0};
std::atomic<bool> gSimple{false};
std::atomic<std::uint32_t> gUpdateRate{0};
std::atomic<std::int64_t> gMarginRight{-1};
std::atomic<std::int64_t> gMarginBottom{-1};
std::atomic<std::int64_t> gNumberPoints{gauge::kNumberPoints};
std::atomic<std::int64_t> gWideNumberPoints{gauge::kWideNumberPoints};
std::thread gPhoneThread;

const pengvin_utf8_t kUnits[]{PENGVIN_UTF8_LIT("mph"), PENGVIN_UTF8_LIT("km/h")};
const pengvin_utf8_t kLimits[]{PENGVIN_UTF8_LIT("Near/over limit"), PENGVIN_UTF8_LIT("Always"),
                               PENGVIN_UTF8_LIT("Off")};
const pengvin_utf8_t kUpdateRates[]{PENGVIN_UTF8_LIT("Every frame"), PENGVIN_UTF8_LIT("1 second"),
                                    PENGVIN_UTF8_LIT("2 seconds")};

Settings currentSettings() {
  Settings settings;
  settings.units = gUnits.load() == 1 ? Units::kmh : Units::mph;
  switch (gLimit.load()) {
    case 1: settings.limitShow = LimitShow::always; break;
    case 2: settings.limitShow = LimitShow::off; break;
    default: settings.limitShow = LimitShow::dynamic; break;
  }
  settings.simple = gSimple.load();
  switch (gUpdateRate.load()) {
    case 1: settings.updateMs = 1000; break;
    case 2: settings.updateMs = 2000; break;
    default: settings.updateMs = 0; break;
  }
  settings.margins = {static_cast<int>(std::clamp<std::int64_t>(gMarginRight.load(), -1, 4000)),
                      static_cast<int>(std::clamp<std::int64_t>(gMarginBottom.load(), -1, 4000))};
  settings.numberPoints = static_cast<int>(std::clamp<std::int64_t>(
      gNumberPoints.load(), gauge::kMinNumberPoints, gauge::kMaxNumberPoints));
  settings.wideNumberPoints = static_cast<int>(std::clamp<std::int64_t>(
      gWideNumberPoints.load(), gauge::kMinNumberPoints, gauge::kMaxNumberPoints));
  return settings;
}

void applySettings() { modSetSettings(currentSettings()); }

void changedUnits(std::uintptr_t, pengvin_config_id_t, std::uint32_t value) {
  gUnits = std::min<std::uint32_t>(value, 1);
  applySettings();
}
void changedLimit(std::uintptr_t, pengvin_config_id_t, std::uint32_t value) {
  gLimit = std::min<std::uint32_t>(value, 2);
  applySettings();
}
void changedSimple(std::uintptr_t, pengvin_config_id_t, bool value) {
  gSimple = value;
  applySettings();
}
void changedUpdateRate(std::uintptr_t, pengvin_config_id_t, std::uint32_t value) {
  gUpdateRate = std::min<std::uint32_t>(value, 2);
  applySettings();
}
void changedMarginRight(std::uintptr_t, pengvin_config_id_t, std::int64_t value) {
  gMarginRight = std::clamp<std::int64_t>(value, -1, 4000);
  applySettings();
}
void changedMarginBottom(std::uintptr_t, pengvin_config_id_t, std::int64_t value) {
  gMarginBottom = std::clamp<std::int64_t>(value, -1, 4000);
  applySettings();
}
void changedNumberPoints(std::uintptr_t, pengvin_config_id_t, std::int64_t value) {
  gNumberPoints = std::clamp<std::int64_t>(value, gauge::kMinNumberPoints, gauge::kMaxNumberPoints);
  applySettings();
}
void changedWideNumberPoints(std::uintptr_t, pengvin_config_id_t, std::int64_t value) {
  gWideNumberPoints =
      std::clamp<std::int64_t>(value, gauge::kMinNumberPoints, gauge::kMaxNumberPoints);
  applySettings();
}

void registerSettings(const pengvin_config_api_t& config) {
  gConfigIds.units = config.register_choice(
      config.ctx, PENGVIN_UTF8_LIT("units"), PENGVIN_UTF8_LIT("Units"),
      PENGVIN_UTF8_LIT("Speed and road-limit units."), kUnits, std::size(kUnits), 0, changedUnits, 0);
  if (gConfigIds.units && config.get_choice) gUnits = config.get_choice(config.ctx, gConfigIds.units);

  gConfigIds.limit = config.register_choice(
      config.ctx, PENGVIN_UTF8_LIT("limit_popup"), PENGVIN_UTF8_LIT("Speed-limit sign"),
      PENGVIN_UTF8_LIT("When the road's speed-limit sign appears."), kLimits, std::size(kLimits), 0,
      changedLimit, 0);
  if (gConfigIds.limit && config.get_choice) gLimit = config.get_choice(config.ctx, gConfigIds.limit);

  gConfigIds.simple = config.register_bool(
      config.ctx, PENGVIN_UTF8_LIT("simple"), PENGVIN_UTF8_LIT("Simple speed display"),
      PENGVIN_UTF8_LIT("Show only the speed as text."), false, changedSimple, 0);
  if (gConfigIds.simple && config.get_bool) gSimple = config.get_bool(config.ctx, gConfigIds.simple);

  gConfigIds.updateRate = config.register_choice(
      config.ctx, PENGVIN_UTF8_LIT("update_rate"), PENGVIN_UTF8_LIT("Speed update rate"),
      PENGVIN_UTF8_LIT("How often the displayed speed changes."), kUpdateRates,
      std::size(kUpdateRates), 0, changedUpdateRate, 0);
  if (gConfigIds.updateRate && config.get_choice)
    gUpdateRate = config.get_choice(config.ctx, gConfigIds.updateRate);

  gConfigIds.marginRight = config.register_int(
      config.ctx, PENGVIN_UTF8_LIT("margin_right"), PENGVIN_UTF8_LIT("Right margin"),
      PENGVIN_UTF8_LIT("Distance from the minimap's right edge; -1 uses the default."), -1, -1, 4000, 1,
      changedMarginRight, 0);
  if (gConfigIds.marginRight && config.get_int)
    gMarginRight = config.get_int(config.ctx, gConfigIds.marginRight);

  gConfigIds.marginBottom = config.register_int(
      config.ctx, PENGVIN_UTF8_LIT("margin_bottom"), PENGVIN_UTF8_LIT("Bottom margin"),
      PENGVIN_UTF8_LIT("Distance from the minimap's bottom edge; -1 uses the default."), -1, -1, 4000, 1,
      changedMarginBottom, 0);
  if (gConfigIds.marginBottom && config.get_int)
    gMarginBottom = config.get_int(config.ctx, gConfigIds.marginBottom);

  gConfigIds.numberPoints = config.register_int(
      config.ctx, PENGVIN_UTF8_LIT("number_points"), PENGVIN_UTF8_LIT("2-digit number size"),
      PENGVIN_UTF8_LIT("Text size for speeds up to 99; measured in UI points."),
      gauge::kNumberPoints, gauge::kMinNumberPoints, gauge::kMaxNumberPoints, 1, changedNumberPoints,
      0);
  if (gConfigIds.numberPoints && config.get_int)
    gNumberPoints = config.get_int(config.ctx, gConfigIds.numberPoints);

  gConfigIds.wideNumberPoints = config.register_int(
      config.ctx, PENGVIN_UTF8_LIT("wide_number_points"), PENGVIN_UTF8_LIT("3-digit number size"),
      PENGVIN_UTF8_LIT("Text size for speeds of 100 or more; measured in UI points."),
      gauge::kWideNumberPoints, gauge::kMinNumberPoints, gauge::kMaxNumberPoints, 1,
      changedWideNumberPoints, 0);
  if (gConfigIds.wideNumberPoints && config.get_int)
    gWideNumberPoints = config.get_int(config.ctx, gConfigIds.wideNumberPoints);

  applySettings();
}

// From the phone app, which has no margins or number sizes to change. The host calls changed...()
// only at its next tick, and the app reads currentSettings() before that: keep the new values here
// first, or the app would go back to the old ones for a moment.
void changeSettings(const Settings& settings) {
  const std::uint32_t units = settings.units == Units::kmh ? 1 : 0;
  const std::uint32_t limit = settings.limitShow == LimitShow::always ? 1
                              : settings.limitShow == LimitShow::off  ? 2
                                                                      : 0;
  const std::uint32_t updateRate = settings.updateMs >= 2000 ? 2 : settings.updateMs >= 1000 ? 1 : 0;
  gUnits = units;
  gLimit = limit;
  gSimple = settings.simple;
  gUpdateRate = updateRate;
  applySettings();

  const HostUse host;
  if (!host) return;
  const auto& config = host->config;
  if (gConfigIds.units && config.set_choice) config.set_choice(config.ctx, gConfigIds.units, units);
  if (gConfigIds.limit && config.set_choice) config.set_choice(config.ctx, gConfigIds.limit, limit);
  if (gConfigIds.simple && config.set_bool)
    config.set_bool(config.ctx, gConfigIds.simple, settings.simple);
  if (gConfigIds.updateRate && config.set_choice)
    config.set_choice(config.ctx, gConfigIds.updateRate, updateRate);
}

void shutdown(std::uintptr_t) {
  phoneStop();
  if (gPhoneThread.joinable()) gPhoneThread.join();
  modStop();
  hostClose();
}

}  // namespace

extern "C" __attribute__((visibility("default"))) bool pengvin_mod_entry(
    const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks) try {
  constexpr std::size_t kNeedsDetours = offsetof(pengvin_host_api_t, detours) + sizeof(pengvin_detours_api_t);
  if (!host || !callbacks || host->abi_version != PENGVIN_MOD_ABI_VERSION ||
      host->size < kNeedsDetours || callbacks->size < sizeof(*callbacks) ||
      !host->title_base || !host->config.register_bool || !host->config.register_int ||
      !host->config.register_choice || !host->detours.install || !host->detours.remove || !host->log)
    return false;

  const auto* header = reinterpret_cast<const std::byte*>(host->title_base);
  if (!imageMatches(std::span<const std::byte>(header, 0x400), host->title_base)) {
    host->log(host->ctx, PENGVIN_LOG_ERROR, PENGVIN_UTF8_LIT("GTA VI 1.0.2.1 not found: mod idle"));
    return false;
  }
  hostOpen(host);
  logLine("Speedometer 0.6.0 loaded: original phone-app edition");
  registerSettings(host->config);
  const ImageInfo image{host->title_base,
                        host->title_image_size ? host->title_image_size : kTitleSizeOfImage};
  if (!modStart(image, Style::ringWithLimitSign, currentSettings())) {
    modStop();
    hostClose();
    return false;
  }

  callbacks->shutdown = shutdown;
  gPhoneThread = std::thread([image] {
    if (!phoneStart(image, {&currentSettings, &changeSettings}))
      logLine("phone settings app unavailable; speedometer remains active");
  });
  logLine("speedometer hooks installed");
  return true;
} catch (...) {
  phoneStop();
  if (gPhoneThread.joinable()) gPhoneThread.join();
  modStop();
  hostClose();
  return false;
}
