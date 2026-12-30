#include <windows.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

#include "game/image.h"
#include "game/mod.h"
#ifdef SPEEDOMETER_PHONE
#include "phone/phone.h"
#endif
#include "plugin/config.h"
#include "plugin/log.h"

namespace {

// Five builds of the same mod; see CMakeLists.txt.
#ifdef SPEEDOMETER_PHONE
constexpr bool kPhone = true;
#else
constexpr bool kPhone = false;
#endif
#if defined(SPEEDOMETER_PHONE) || defined(SPEEDOMETER_LIMIT_SIGN)
constexpr Style kStyle = Style::ringWithLimitSign;
#else
constexpr Style kStyle = Style::ring;
#endif
#ifdef SPEEDOMETER_KMH
constexpr Units kUnits = Units::kmh;
#else
constexpr Units kUnits = Units::mph;
#endif

// Without the phone app the units are the version's own, whatever the ini says.
Settings load(const std::filesystem::path& ini) {
  Settings s = loadConfig(ini);
  if (!kPhone) s.units = kUnits;
  return s;
}

std::string versionName() {
  const std::string sign = kStyle == Style::ring ? "without" : "with";
  return kPhone ? "phone app" : (kUnits == Units::kmh ? "km/h, " : "mph, ") + sign + " speed limit";
}

// Two versions in one game would both change the minimap: the first one wins.
bool onlyOne() {
  const std::wstring name = L"Local\\SpeedometerMod-" + std::to_wstring(GetCurrentProcessId());
  return CreateMutexW(nullptr, FALSE, name.c_str()) && GetLastError() != ERROR_ALREADY_EXISTS;
}

std::filesystem::path iniPath() {
  HMODULE self = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&iniPath), &self);
  wchar_t buf[MAX_PATH * 4]{};
  const DWORD n = GetModuleFileNameW(self, buf, static_cast<DWORD>(std::size(buf)));
  return std::filesystem::path(std::wstring(buf, n)).parent_path() / "Speedometer" /
         "Speedometer.ini";
}

std::atomic<bool> gSave{false};  // the phone app changed the settings

#ifdef SPEEDOMETER_PHONE
void changeSettings(const Settings& s) {
  modSetSettings(s);
  gSave = true;
}

void startPhone(const ImageInfo& image) {
  std::thread([image] { phoneStart(image, {&modSettings, &changeSettings}); }).detach();
}
#else
void startPhone(const ImageInfo&) {}
#endif

DWORD WINAPI worker(LPVOID) {
  using namespace std::chrono_literals;
  logLine("Speedometer " SPEEDOMETER_VERSION " loaded: " + versionName());
  if (!onlyOne()) {
    logLine("another version of Speedometer is installed too: this one does nothing. Keep one .asi");
    return 0;
  }
  const auto img = findTitleImage(120s);
  if (!img) {
    logLine("GTA VI 1.0.2.1 not found: mod idle");
    return 0;
  }
  // The runner may still be relocating or patching the image: settle, then look again.
  std::this_thread::sleep_for(2s);
  if (!imageMatches({reinterpret_cast<const std::byte*>(img->base), 0x400}, img->base)) {
    logLine("game image changed while loading: mod idle");
    return 0;
  }
  const std::filesystem::path ini = iniPath();
  writeDefaultConfig(ini, kPhone);
  if (!modStart(*img, kStyle, load(ini))) return 0;

  startPhone(*img);

  // Pick up edits to the ini while the game runs, and write what the phone app changed.
  std::error_code ec;
  auto seen = std::filesystem::last_write_time(ini, ec);
  for (;;) {
    std::this_thread::sleep_for(1s);
    if (gSave.exchange(false)) {
      saveConfig(ini, modSettings());
      seen = std::filesystem::last_write_time(ini, ec);
      continue;
    }
    const auto now = std::filesystem::last_write_time(ini, ec);
    if (ec || now == seen) continue;
    seen = now;
    modSetSettings(load(ini));
    logLine("ini reloaded");
  }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    // No loader-lock work: just start the worker and return.
    if (HANDLE h = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr)) CloseHandle(h);
  }
  return TRUE;
}
