#include <windows.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>

#include "game/image.h"
#include "game/mod.h"
#include "phone/phone.h"
#include "plugin/config.h"
#include "plugin/log.h"

namespace {

// Two builds of the same mod; see CMakeLists.txt.
#ifdef SPEEDOMETER_LIMIT_SIGN
constexpr Style kStyle = Style::ringWithLimitSign;
#else
constexpr Style kStyle = Style::ring;
#endif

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

void changeSettings(const Settings& s) {
  modSetSettings(s);
  gSave = true;
}

DWORD WINAPI worker(LPVOID) {
  using namespace std::chrono_literals;
  logLine(kStyle == Style::ring ? "Speedometer 0.5.0 loaded: ring"
                                : "Speedometer 0.5.0 loaded: ring with speed limit sign");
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
  writeDefaultConfig(ini);
  if (!modStart(*img, kStyle, loadConfig(ini))) return 0;

  std::thread([image = *img] {
    phoneStart(image, {kStyle == Style::ringWithLimitSign, &modSettings, &changeSettings});
  }).detach();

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
    modSetSettings(loadConfig(ini));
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
