#include "plugin/config.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <fstream>
#include <span>
#include <string>
#include <system_error>

namespace {

constexpr const wchar_t* kSection = L"Speedometer";

// Lower case and without spaces. `missing` if the key is not in the file.
std::wstring read(const std::filesystem::path& ini, const wchar_t* key,
                  const wchar_t* missing = L"") {
  wchar_t buf[64]{};
  GetPrivateProfileStringW(kSection, key, missing, buf, static_cast<DWORD>(std::size(buf)),
                           ini.c_str());
  std::wstring s;
  for (const wchar_t* c = buf; *c; ++c)
    if (!std::iswspace(*c)) s += static_cast<wchar_t>(std::towlower(*c));
  return s;
}

bool isOneOf(const std::wstring& s, std::initializer_list<const wchar_t*> words) {
  return std::any_of(words.begin(), words.end(), [&](const wchar_t* w) { return s == w; });
}

bool readSwitch(const std::filesystem::path& ini, const wchar_t* key, bool normal) {
  const std::wstring s = read(ini, key);
  if (isOneOf(s, {L"1", L"on", L"yes", L"true"})) return true;
  if (isOneOf(s, {L"0", L"off", L"no", L"false"})) return false;
  return normal;
}

int readNumberPoints(const std::filesystem::path& ini, const wchar_t* key, int fallback) {
  const std::wstring s = read(ini, key);
  if (s.empty()) return fallback;
  wchar_t* end = nullptr;
  const long value = std::wcstol(s.c_str(), &end, 10);
  if (end == s.c_str() || *end) return fallback;
  return std::clamp(static_cast<int>(value), gauge::kMinNumberPoints, gauge::kMaxNumberPoints);
}

void addMissing(const std::filesystem::path& ini, bool withUnits) {
  constexpr const wchar_t* kNew[][2]{
      {L"Units", L"mph"}, {L"LimitPopup", L"dynamic"}, {L"Simple", L"0"},
      {L"UpdateRate", L"instant"}, {L"NumberPoints", L"40"}, {L"WideNumberPoints", L"32"}};
  for (const auto& [key, value] : std::span(kNew).subspan(withUnits ? 0 : 1))
    if (read(ini, key, L"?") == L"?") WritePrivateProfileStringW(kSection, key, value, ini.c_str());
}

}  // namespace

void writeDefaultConfig(const std::filesystem::path& ini, bool withUnits) {
  std::error_code ec;
  const bool exists = std::filesystem::exists(ini, ec);
  if (ec) return;
  if (exists) return addMissing(ini, withUnits);
  std::filesystem::create_directories(ini.parent_path(), ec);
  std::ofstream f(ini, std::ios::binary);
  f << "; Speedometer settings. Saving this file changes them while you play.\r\n"
       "[Speedometer]\r\n"
    << (withUnits ? "; mph or kmh\r\nUnits=mph\r\n" : "")
    << "; The speed limit sign: dynamic = slides out near the limit, always, or off.\r\n"
       "; The version without the sign ignores this.\r\n"
       "LimitPopup=dynamic\r\n"
       "; 1 = only the speed as text, without the ring and the sign.\r\n"
       "Simple=0\r\n"
       "; How often the speed changes: instant, 1s or 2s.\r\n"
       "UpdateRate=instant\r\n"
       "; Text size in UI points (8 to 100).\r\n"
       "NumberPoints=40\r\n"
       "WideNumberPoints=32\r\n"
       "; Distance from the right and bottom edges of the minimap, in the game's own UI units\r\n"
       "; (0 to 4000). -1 is the normal place.\r\n"
       "MarginRight=-1\r\n"
       "MarginBottom=-1\r\n";
}

Settings loadConfig(const std::filesystem::path& ini) {
  auto margin = [&](const wchar_t* key) {
    const int v = static_cast<int>(GetPrivateProfileIntW(kSection, key, -1, ini.c_str()));
    return std::clamp(v, -1, 4000);
  };
  Settings s;
  s.margins = {margin(L"MarginRight"), margin(L"MarginBottom")};
  s.numberPoints = readNumberPoints(ini, L"NumberPoints", s.numberPoints);
  s.wideNumberPoints = readNumberPoints(ini, L"WideNumberPoints", s.wideNumberPoints);
  if (isOneOf(read(ini, L"Units"), {L"kmh", L"km/h", L"kph"})) s.units = Units::kmh;
  // Before 0.6.0 this was a switch, which is still understood.
  if (read(ini, L"LimitPopup") == L"always") s.limitShow = LimitShow::always;
  else if (!readSwitch(ini, L"LimitPopup", true)) s.limitShow = LimitShow::off;
  s.simple = readSwitch(ini, L"Simple", s.simple);
  const std::wstring rate = read(ini, L"UpdateRate");
  if (isOneOf(rate, {L"1s", L"1"})) s.updateMs = 1000;
  if (isOneOf(rate, {L"2s", L"2"})) s.updateMs = 2000;
  return s;
}

void saveConfig(const std::filesystem::path& ini, const Settings& s) {
  const auto write = [&](const wchar_t* key, const wchar_t* value) {
    WritePrivateProfileStringW(kSection, key, value, ini.c_str());
  };
  write(L"Units", s.units == Units::kmh ? L"kmh" : L"mph");
  write(L"LimitPopup", s.limitShow == LimitShow::always ? L"always"
                       : s.limitShow == LimitShow::off  ? L"off"
                                                        : L"dynamic");
  write(L"Simple", s.simple ? L"1" : L"0");
  write(L"UpdateRate", !s.updateMs ? L"instant" : s.updateMs == 1000 ? L"1s" : L"2s");
  const auto numberPoints = std::to_wstring(std::clamp(s.numberPoints, gauge::kMinNumberPoints,
                                                       gauge::kMaxNumberPoints));
  const auto wideNumberPoints = std::to_wstring(std::clamp(
      s.wideNumberPoints, gauge::kMinNumberPoints, gauge::kMaxNumberPoints));
  write(L"NumberPoints", numberPoints.c_str());
  write(L"WideNumberPoints", wideNumberPoints.c_str());
}
