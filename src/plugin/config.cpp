#include "plugin/config.h"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <system_error>

void writeDefaultConfig(const std::filesystem::path& ini) {
  std::error_code ec;
  if (std::filesystem::exists(ini, ec) || ec) return;
  std::filesystem::create_directories(ini.parent_path(), ec);
  std::ofstream f(ini, std::ios::binary);
  f << "; Speedometer position, in the game's own UI units (0 to 4000).\r\n"
       "; -1 is the normal place. Saving this file moves the speedometer while you play.\r\n"
       "[Speedometer]\r\n"
       "; Distance from the right edge of the minimap.\r\n"
       "MarginRight=-1\r\n"
       "; Distance from the bottom edge of the minimap.\r\n"
       "MarginBottom=-1\r\n";
}

Margins loadConfig(const std::filesystem::path& ini) {
  auto get = [&](const wchar_t* key) {
    const int v = static_cast<int>(GetPrivateProfileIntW(L"Speedometer", key, -1, ini.c_str()));
    return std::clamp(v, -1, 4000);
  };
  return {get(L"MarginRight"), get(L"MarginBottom")};
}
