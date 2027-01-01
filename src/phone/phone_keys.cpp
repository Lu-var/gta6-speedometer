#include "phone/phone_keys.h"

#ifdef _WIN32
#include <windows.h>
#include <xinput.h>
#else
#include "linux/host.h"
#endif

#include <array>
#include <utility>

#ifdef _WIN32
namespace {

constexpr std::uint32_t bit(Button b) { return 1u << static_cast<unsigned>(b); }

constexpr std::pair<int, Button> kKeys[]{{VK_UP, Button::up},       {VK_DOWN, Button::down},
                                         {VK_LEFT, Button::left},   {VK_RIGHT, Button::right},
                                         {VK_SPACE, Button::select}, {VK_RETURN, Button::select},
                                         {VK_LBUTTON, Button::select}, {VK_ESCAPE, Button::back},
                                         {VK_BACK, Button::back},   {VK_LCONTROL, Button::back},
                                         {VK_RBUTTON, Button::back}};
constexpr std::pair<int, Button> kPad[]{{XINPUT_GAMEPAD_DPAD_UP, Button::up},
                                        {XINPUT_GAMEPAD_DPAD_DOWN, Button::down},
                                        {XINPUT_GAMEPAD_DPAD_LEFT, Button::left},
                                        {XINPUT_GAMEPAD_DPAD_RIGHT, Button::right},
                                        {XINPUT_GAMEPAD_A, Button::select},
                                        {XINPUT_GAMEPAD_B, Button::back}};

std::uint32_t controllers(std::uint64_t nowMs) {
  using GetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
  static const auto getState = [] {
    const HMODULE x = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return x ? reinterpret_cast<GetState>(GetProcAddress(x, "XInputGetState")) : nullptr;
  }();
  constexpr std::uint64_t kLookAgainMs = 3000;
  static std::array<bool, 4> there{};
  static std::uint64_t lookAt = 0;
  if (!getState) return 0;
  const bool look = nowMs >= lookAt;
  if (look) lookAt = nowMs + kLookAgainMs;
  std::uint32_t down = 0;
  for (DWORD i = 0; i < there.size(); ++i) {
    if (!there[i] && !look) continue;
    XINPUT_STATE st{};
    there[i] = getState(i, &st) == ERROR_SUCCESS;
    if (!there[i]) continue;
    for (const auto& [button, b] : kPad)
      if (st.Gamepad.wButtons & button) down |= bit(b);
  }
  return down;
}

}  // namespace
#endif

std::uint32_t phoneButtonsDown(std::uint64_t nowMs) {
#ifdef _WIN32
  DWORD process = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &process);
  if (process != GetCurrentProcessId()) return 0;
  std::uint32_t down = controllers(nowMs);
  for (const auto& [key, b] : kKeys)
    if (GetAsyncKeyState(key) < 0) down |= bit(b);
  return down;
#else
  (void)nowMs;
  return hostPhoneButtonsDown();
#endif
}

std::vector<Button> PhoneKeys::pressed(std::uint32_t down) {
  constexpr auto bit = [](Button b) { return 1u << static_cast<unsigned>(b); };
  const std::uint32_t fresh = down & ~held_;
  held_ = down;
  std::vector<Button> out;
  for (const Button b : {Button::up, Button::down, Button::left, Button::right, Button::select,
                         Button::back})
    if (fresh & bit(b)) out.push_back(b);
  return out;
}

bool PhoneKeys::quiet(std::uint32_t down, std::uint64_t nowMs) {
  constexpr std::uint64_t kMomentMs = 100;
  if (down) {
    quietSince_ = 0;
    return false;
  }
  if (!quietSince_) quietSince_ = nowMs;
  return nowMs - quietSince_ >= kMomentMs;
}
